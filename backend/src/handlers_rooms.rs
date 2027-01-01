use crate::auth::AuthUser;
use crate::db;
use crate::error::{ApiError, ApiResult};
use crate::logic::{self, ShotContext, ShotDecision};
use crate::models::{CreateRoomRequest, JoinRoomRequest, MatchmakingRequest, ReadyRequest, ShotRequest};
use crate::state::AppState;
use axum::{
    extract::{Path, State},
    Json,
};
use chrono::Utc;
use serde_json::{json, Value};
use uuid::Uuid;

pub fn room_base(row: &tokio_postgres::Row) -> Value {
    json!({
        "id": row.get::<_, Uuid>("id"),
        "code": row.get::<_, String>("code"),
        "host_id": row.get::<_, Uuid>("host_id"),
        "mode": row.get::<_, String>("mode"),
        "status": row.get::<_, String>("status"),
        "max_players": row.get::<_, i32>("max_players"),
        "countdown_ends_at": row.try_get::<_, Option<chrono::DateTime<Utc>>>("countdown_ends_at").unwrap_or(None),
        "started_at": row.try_get::<_, Option<chrono::DateTime<Utc>>>("started_at").unwrap_or(None),
        "ends_at": row.try_get::<_, Option<chrono::DateTime<Utc>>>("ends_at").unwrap_or(None),
        "created_at": row.get::<_, chrono::DateTime<Utc>>("created_at"),
    })
}

pub async fn room_by_code(
    client: &tokio_postgres::Client,
    code: &str,
) -> ApiResult<tokio_postgres::Row> {
    client
        .query_opt("SELECT * FROM rooms WHERE code=$1", &[&code])
        .await?
        .ok_or_else(|| ApiError::not_found("room not found"))
}

pub async fn room_full(
    client: &tokio_postgres::Client,
    room_id: Uuid,
) -> ApiResult<Value> {
    let room = client
        .query_one("SELECT * FROM rooms WHERE id=$1", &[&room_id])
        .await?;
    let mut v = room_base(&room);
    let members = client
        .query(
            "SELECT rm.user_id, rm.team, rm.ready, u.username, u.display_name \
             FROM room_members rm JOIN users u ON u.id=rm.user_id \
             WHERE rm.room_id=$1 ORDER BY rm.joined_at",
            &[&room_id],
        )
        .await?;
    let mut arr = Vec::new();
    for m in &members {
        arr.push(json!({
            "user_id": m.get::<_, Uuid>("user_id"),
            "username": m.get::<_, String>("username"),
            "display_name": m.get::<_, String>("display_name"),
            "team": m.get::<_, i32>("team"),
            "ready": m.get::<_, bool>("ready"),
        }));
    }
    // Include match scores when a match exists.
    if let Ok(mrows) = client
        .query(
            "SELECT mp.user_id,mp.team,mp.score,mp.kills,mp.deaths,mp.hits,mp.shots \
             FROM match_players mp JOIN matches mt ON mt.id=mp.match_id \
             WHERE mt.room_id=$1 ORDER BY mp.score DESC",
            &[&room_id],
        )
        .await
    {
        let scores: Vec<Value> = mrows
            .iter()
            .map(|r| {
                json!({
                    "user_id": r.get::<_, Uuid>("user_id"),
                    "team": r.get::<_, i32>("team"),
                    "score": r.get::<_, i32>("score"),
                    "kills": r.get::<_, i32>("kills"),
                    "deaths": r.get::<_, i32>("deaths"),
                    "hits": r.get::<_, i32>("hits"),
                    "shots": r.get::<_, i32>("shots"),
                })
            })
            .collect();
        v["scores"] = json!(scores);
    }
    v["members"] = json!(arr);
    v["member_count"] = json!(v["members"].as_array().map(|a| a.len()).unwrap_or(0));
    Ok(v)
}

/// Lazy Countdown -> InProgress transition (creates match + match_players once).
pub async fn ensure_started(
    client: &tokio_postgres::Client,
    room_id: Uuid,
) -> ApiResult<()> {
    let updated = client
        .query_opt(
            "UPDATE rooms SET status='InProgress', started_at=COALESCE(started_at,now()), \
             ends_at=COALESCE(ends_at, now()+interval '3 minutes') \
             WHERE id=$1 AND status='Countdown' AND countdown_ends_at<=now() RETURNING id",
            &[&room_id],
        )
        .await?;
    if updated.is_none() {
        return Ok(());
    }
    let room = client
        .query_one("SELECT mode FROM rooms WHERE id=$1", &[&room_id])
        .await?;
    let mode: String = room.get(0);
    client
        .execute(
            "INSERT INTO matches(room_id,mode) \
             SELECT $1,$2 WHERE NOT EXISTS (SELECT 1 FROM matches WHERE room_id=$1)",
            &[&room_id, &mode],
        )
        .await?;
    let m = client
        .query_one(
            "SELECT id FROM matches WHERE room_id=$1 ORDER BY started_at DESC LIMIT 1",
            &[&room_id],
        )
        .await?;
    let match_id: Uuid = m.get(0);
    client
        .execute(
            "INSERT INTO match_players(match_id,user_id,team) \
             SELECT $1,user_id,team FROM room_members WHERE room_id=$2 \
             ON CONFLICT(match_id,user_id) DO NOTHING",
            &[&match_id, &room_id],
        )
        .await?;
    Ok(())
}

/// Finish an expired match exactly once: compute winner from server scores,
/// award XP/credits, notify players. Client-reported scores are never used.
pub async fn maybe_finish(state: &AppState, client: &tokio_postgres::Client, room_id: Uuid) -> ApiResult<()> {
    let room = client
        .query_one(
            "SELECT status,ends_at,mode FROM rooms WHERE id=$1",
            &[&room_id],
        )
        .await?;
    let status: String = room.get(0);
    let ends: Option<chrono::DateTime<Utc>> = room.get(1);
    let mode: String = room.get(2);
    if status != "InProgress" {
        return Ok(());
    }
    if let Some(e) = ends {
        if Utc::now() < e {
            return Ok(());
        }
    } else {
        return Ok(());
    }
    finish_match(state, client, room_id, &mode).await
}

async fn finish_match(
    state: &AppState,
    client: &tokio_postgres::Client,
    room_id: Uuid,
    mode: &str,
) -> ApiResult<()> {
    let mrow = client
        .query_opt(
            "SELECT id FROM matches WHERE room_id=$1 AND status='InProgress' ORDER BY started_at DESC LIMIT 1",
            &[&room_id],
        )
        .await?;
    let Some(mrow) = mrow else { return Ok(()) };
    let match_id: Uuid = mrow.get(0);
    let players = client
        .query(
            "SELECT user_id,team,score,kills FROM match_players WHERE match_id=$1",
            &[&match_id],
        )
        .await?;
    if players.is_empty() {
        return Ok(());
    }
    let mut winner_user: Option<Uuid> = None;
    let mut winner_team: Option<i32> = None;
    if mode == "Teams" {
        let mut s0 = 0i32;
        let mut s1 = 0i32;
        for p in &players {
            if p.get::<_, i32>("team") == 0 { s0 += p.get::<_, i32>("score"); } else { s1 += p.get::<_, i32>("score"); }
        }
        winner_team = Some(if s0 >= s1 { 0 } else { 1 });
    } else {
        let mut best: Option<(i32, i32, Uuid)> = None;
        for p in &players {
            let cand = (p.get::<_, i32>("score"), p.get::<_, i32>("kills"), p.get::<_, Uuid>("user_id"));
            if best.map(|b| cand.0 > b.0 || (cand.0 == b.0 && cand.1 > b.1)).unwrap_or(true) {
                best = Some(cand);
            }
        }
        if let Some((_, _, uid)) = best { winner_user = Some(uid); }
    }
    // Claim the finish transition exactly once.
    let claimed = client
        .query_opt(
            "UPDATE matches SET status='Finished', ended_at=now(), winner_user_id=$2, winner_team=$3 \
             WHERE id=$1 AND status='InProgress' RETURNING id",
            &[&match_id, &winner_user, &winner_team],
        )
        .await?;
    if claimed.is_none() {
        return Ok(());
    }
    client
        .execute(
            "UPDATE rooms SET status='Finished' WHERE id=$1 AND status='InProgress'",
            &[&room_id],
        )
        .await?;

    for p in &players {
        let uid: Uuid = p.get("user_id");
        let team: i32 = p.get("team");
        let score: i32 = p.get("score");
        let kills: i32 = p.get("kills");
        let is_winner = if mode == "Teams" {
            winner_team == Some(team)
        } else {
            winner_user == Some(uid)
        };
        if is_winner {
            client.execute("UPDATE users SET wins=wins+1, updated_at=now() WHERE id=$1", &[&uid]).await?;
        } else {
            client.execute("UPDATE users SET losses=losses+1, updated_at=now() WHERE id=$1", &[&uid]).await?;
        }
        let xp_award = 50 + score / 10 + kills * 2;
        let credits_award = 20 + kills * 5 + if is_winner { 50 } else { 10 };
        let inserted = client
            .execute(
                "INSERT INTO match_rewards(match_id,user_id,xp_awarded,credits_awarded) VALUES($1,$2,$3,$4) ON CONFLICT(match_id,user_id) DO NOTHING",
                &[&match_id, &uid, &xp_award, &credits_award],
            )
            .await?;
        if inserted == 1 {
            db::grant_xp(client, uid, xp_award).await?;
            client.execute("UPDATE users SET credits=credits+$1 WHERE id=$2", &[&credits_award, &uid]).await?;
            if is_winner {
                db::bump_challenge(client, uid, "wins", 1).await?;
            }
            db::sync_achievements(client, uid).await?;
            let title = if is_winner { "Match won!" } else { "Match finished" };
            db::notify(
                state,
                uid,
                "match_result",
                title,
                &format!("Score {score}. You earned {xp_award} XP and {credits_award} credits."),
                json!({"match_id": match_id, "score": score, "xp": xp_award, "credits": credits_award, "winner": is_winner}),
            )
            .await?;
        }
    }
    db::audit(
        state,
        None,
        "match.finish",
        Some("match"),
        Some(match_id.to_string()),
        json!({"room_id": room_id, "mode": mode, "winner_user_id": winner_user, "winner_team": winner_team}),
    )
    .await?;
    Ok(())
}

pub async fn create_room(
    State(state): State<AppState>,
    user: AuthUser,
    Json(body): Json<CreateRoomRequest>,
) -> ApiResult<Json<Value>> {
    let mode = body.mode.trim().to_string();
    let max = logic::max_players(&mode)
        .ok_or_else(|| ApiError::bad_request("mode must be FreeForAll or Teams"))?;
    let client = state.db.get().await?;
    let mut last_err = None;
    for _ in 0..16 {
        let code = logic::generate_room_code();
        let room = client
            .query_opt(
                "INSERT INTO rooms(code,host_id,mode,max_players) VALUES($1,$2,$3,$4) \
                 ON CONFLICT(code) DO NOTHING RETURNING id",
                &[&code, &user.0, &mode, &max],
            )
            .await?;
        if let Some(r) = room {
            let room_id: Uuid = r.get(0);
            client
                .execute(
                    "INSERT INTO room_members(room_id,user_id,team,ready) VALUES($1,$2,0,TRUE) ON CONFLICT DO NOTHING",
                    &[&room_id, &user.0],
                )
                .await?;
            db::audit(&state, Some(user.0), "room.create", Some("room"), Some(code.clone()), json!({"mode":mode})).await?;
            let full = room_full(&client, room_id).await?;
            return Ok(Json(full));
        }
        last_err = Some(code);
    }
    let _ = last_err;
    Err(ApiError::internal("could not allocate a free room code"))
}

async fn join_room_inner(
    client: &tokio_postgres::Client,
    user_id: Uuid,
    room_id: Uuid,
    mode: &str,
    max: i32,
    status: &str,
) -> ApiResult<Value> {
    if status != "Waiting" {
        return Err(ApiError::conflict("room is not accepting players"));
    }
    let existing = client
        .query_opt(
            "SELECT team FROM room_members WHERE room_id=$1 AND user_id=$2",
            &[&room_id, &user_id],
        )
        .await?;
    if existing.is_none() {
        let count: i64 = client
            .query_one("SELECT COUNT(*) FROM room_members WHERE room_id=$1", &[&room_id])
            .await?
            .get(0);
        if count >= max as i64 {
            return Err(ApiError::conflict("room is full"));
        }
        let team = if mode == "Teams" {
            let c0: i64 = client.query_one("SELECT COUNT(*) FROM room_members WHERE room_id=$1 AND team=0", &[&room_id]).await?.get(0);
            let c1: i64 = client.query_one("SELECT COUNT(*) FROM room_members WHERE room_id=$1 AND team=1", &[&room_id]).await?.get(0);
            logic::pick_team(c0, c1)
        } else {
            0
        };
        client
            .execute(
                "INSERT INTO room_members(room_id,user_id,team) VALUES($1,$2,$3) ON CONFLICT DO NOTHING",
                &[&room_id, &user_id, &team],
            )
            .await?;
    }
    room_full(client, room_id).await
}

pub async fn join_room(
    State(state): State<AppState>,
    user: AuthUser,
    Json(body): Json<JoinRoomRequest>,
) -> ApiResult<Json<Value>> {
    let code = logic::normalize_room_code(&body.code);
    if !logic::is_valid_room_code(&code) {
        return Err(ApiError::bad_request("room code must be 4 letters A-Z"));
    }
    let client = state.db.get().await?;
    let room = room_by_code(&client, &code).await?;
    ensure_started(&client, room.get("id")).await?;
    let room = room_by_code(&client, &code).await?;
    let full = join_room_inner(
        &client,
        user.0,
        room.get("id"),
        &room.get::<_, String>("mode"),
        room.get::<_, i32>("max_players"),
        &room.get::<_, String>("status"),
    )
    .await?;
    // Notify host
    let host: Uuid = room.get("host_id");
    if host != user.0 {
        db::notify(&state, host, "room", "Player joined", "A player joined your room", json!({"code": code})).await?;
    }
    db::audit(&state, Some(user.0), "room.join", Some("room"), Some(code), json!({})).await?;
    Ok(Json(full))
}

pub async fn get_room(
    State(state): State<AppState>,
    user: AuthUser,
    Path(code): Path<String>,
) -> ApiResult<Json<Value>> {
    let _ = user;
    let code = logic::normalize_room_code(&code);
    let client = state.db.get().await?;
    let room = room_by_code(&client, &code).await?;
    let rid: Uuid = room.get("id");
    ensure_started(&client, rid).await?;
    maybe_finish(&state, &client, rid).await?;
    Ok(Json(room_full(&client, rid).await?))
}

pub async fn list_rooms(
    State(state): State<AppState>,
    _user: AuthUser,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    let rows = client
        .query(
            "SELECT r.code,r.mode,r.status,r.max_players,(SELECT COUNT(*) FROM room_members rm WHERE rm.room_id=r.id) AS members \
             FROM rooms r WHERE r.status='Waiting' ORDER BY r.created_at DESC LIMIT 50",
            &[],
        )
        .await?;
    let rooms: Vec<Value> = rows
        .iter()
        .map(|r| {
            json!({
                "code": r.get::<_, String>("code"),
                "mode": r.get::<_, String>("mode"),
                "status": r.get::<_, String>("status"),
                "max_players": r.get::<_, i32>("max_players"),
                "member_count": r.get::<_, i64>("members"),
            })
        })
        .collect();
    Ok(Json(json!({"rooms": rooms})))
}

pub async fn set_ready(
    State(state): State<AppState>,
    user: AuthUser,
    Path(code): Path<String>,
    Json(body): Json<ReadyRequest>,
) -> ApiResult<Json<Value>> {
    let code = logic::normalize_room_code(&code);
    let client = state.db.get().await?;
    let room = room_by_code(&client, &code).await?;
    let rid: Uuid = room.get("id");
    let n = client
        .execute(
            "UPDATE room_members SET ready=$1 WHERE room_id=$2 AND user_id=$3",
            &[&body.ready, &rid, &user.0],
        )
        .await?;
    if n == 0 {
        return Err(ApiError::forbidden("not a member of this room"));
    }
    Ok(Json(room_full(&client, rid).await?))
}

pub async fn leave_room(
    State(state): State<AppState>,
    user: AuthUser,
    Path(code): Path<String>,
) -> ApiResult<Json<Value>> {
    let code = logic::normalize_room_code(&code);
    let client = state.db.get().await?;
    let room = room_by_code(&client, &code).await?;
    let rid: Uuid = room.get("id");
    let host: Uuid = room.get("host_id");
    client
        .execute("DELETE FROM room_members WHERE room_id=$1 AND user_id=$2", &[&rid, &user.0])
        .await?;
    let remaining: i64 = client.query_one("SELECT COUNT(*) FROM room_members WHERE room_id=$1", &[&rid]).await?.get(0);
    if remaining == 0 {
        client.execute("DELETE FROM rooms WHERE id=$1", &[&rid]).await?;
    } else if host == user.0 {
        let next = client
            .query_one("SELECT user_id FROM room_members WHERE room_id=$1 ORDER BY joined_at LIMIT 1", &[&rid])
            .await?;
        let nid: Uuid = next.get(0);
        client.execute("UPDATE rooms SET host_id=$1 WHERE id=$2", &[&nid, &rid]).await?;
    }
    Ok(Json(json!({"ok":true,"left":code})))
}

pub async fn start_room(
    State(state): State<AppState>,
    user: AuthUser,
    Path(code): Path<String>,
) -> ApiResult<Json<Value>> {
    let code = logic::normalize_room_code(&code);
    let client = state.db.get().await?;
    let room = room_by_code(&client, &code).await?;
    let rid: Uuid = room.get("id");
    if room.get::<_, Uuid>("host_id") != user.0 {
        return Err(ApiError::forbidden("only the host can start the match"));
    }
    if room.get::<_, String>("status") != "Waiting" {
        return Err(ApiError::conflict("room cannot be started now"));
    }
    let unready: i64 = client
        .query_one("SELECT COUNT(*) FROM room_members WHERE room_id=$1 AND NOT ready", &[&rid])
        .await?
        .get(0);
    let members: i64 = client
        .query_one("SELECT COUNT(*) FROM room_members WHERE room_id=$1", &[&rid])
        .await?
        .get(0);
    if members == 0 {
        return Err(ApiError::conflict("no players in room"));
    }
    if unready > 0 {
        return Err(ApiError::conflict("all players must be ready before start"));
    }
    client
        .execute(
            "UPDATE rooms SET status='Countdown', countdown_ends_at=now()+interval '3 seconds' WHERE id=$1",
            &[&rid],
        )
        .await?;
    db::audit(&state, Some(user.0), "room.start", Some("room"), Some(code.clone()), json!({"members": members})).await?;
    Ok(Json(room_full(&client, rid).await?))
}

/// Simple matchmaking: join the oldest open room of the requested mode, else create one.
pub async fn matchmaking(
    State(state): State<AppState>,
    user: AuthUser,
    Json(body): Json<MatchmakingRequest>,
) -> ApiResult<Json<Value>> {
    let mode = body.mode.trim().to_string();
    let max = logic::max_players(&mode)
        .ok_or_else(|| ApiError::bad_request("mode must be FreeForAll or Teams"))?;
    let client = state.db.get().await?;
    let cand = client
        .query_opt(
            "SELECT r.id,r.mode,r.status,r.max_players FROM rooms r \
             WHERE r.mode=$1 AND r.status='Waiting' \
             AND (SELECT COUNT(*) FROM room_members rm WHERE rm.room_id=r.id) < r.max_players \
             ORDER BY r.created_at ASC LIMIT 1",
            &[&mode],
        )
        .await?;
    if let Some(r) = cand {
        let rid: Uuid = r.get("id");
        let mut full = join_room_inner(&client, user.0, rid, &mode, max, "Waiting").await?;
        full["matched"] = json!(true);
        return Ok(Json(full));
    }
    drop(client);
    // Create a fresh room as host (host auto-ready).
    let created = create_room(
        State(state.clone()),
        user,
        Json(CreateRoomRequest { mode }),
    )
    .await?;
    let mut v = created.0;
    v["matched"] = json!(false);
    Ok(Json(v))
}

/// Shared shot application for REST + WS. Returns the server-computed outcome;
/// rejected shots still return 200-style JSON with validated=false.
pub async fn apply_shot(
    state: &AppState,
    client: &tokio_postgres::Client,
    room_id: Uuid,
    shooter_id: Uuid,
    target_id: Uuid,
    weapon: &str,
) -> ApiResult<Value> {
    ensure_started(client, room_id).await?;
    maybe_finish(state, client, room_id).await?;
    let room = client
        .query_one("SELECT * FROM rooms WHERE id=$1", &[&room_id])
        .await?;
    let status: String = room.get("status");
    let mode: String = room.get("mode");
    let ends: Option<chrono::DateTime<Utc>> = room.get("ends_at");
    let started_flag = matches!(status.as_str(), "InProgress");
    let ended_flag = chrono::Utc::now() > ends.unwrap_or_else(|| Utc::now()) && ends.is_some()
        || status == "Finished";
    let shooter = client
        .query_opt("SELECT team FROM room_members WHERE room_id=$1 AND user_id=$2", &[&room_id, &shooter_id])
        .await?;
    let target = client
        .query_opt("SELECT team FROM room_members WHERE room_id=$1 AND user_id=$2", &[&room_id, &target_id])
        .await?;
    let last = client
        .query_opt(
            "SELECT created_at FROM shot_events WHERE room_id=$1 AND shooter_id=$2 ORDER BY created_at DESC LIMIT 1",
            &[&room_id, &shooter_id],
        )
        .await?;
    let ms_since: Option<i64> = last.map(|r| {
        let t: chrono::DateTime<Utc> = r.get(0);
        (Utc::now() - t).num_milliseconds()
    });
    // Also honour in-memory tracker (covers rapid duplicates within DB timestamp resolution).
    let mem_ms = {
        let map = state.last_shot.lock().unwrap();
        map.get(&(room_id, shooter_id))
            .map(|t| t.elapsed().as_millis() as i64)
    };
    let effective_ms = [ms_since, mem_ms].into_iter().flatten().min();
    state
        .last_shot
        .lock()
        .unwrap()
        .insert((room_id, shooter_id), std::time::Instant::now());

    let ctx = ShotContext {
        mode: mode.clone(),
        room_status: status.clone(),
        shooter_is_member: shooter.is_some(),
        target_is_member: target.is_some(),
        target_id: Some(target_id),
        shooter_id,
        shooter_team: shooter.as_ref().map(|r| r.get::<_, i32>("team")).unwrap_or(0),
        target_team: target.as_ref().map(|r| r.get::<_, i32>("team")).unwrap_or(0),
        ms_since_last_shot: effective_ms,
        started: started_flag,
        ended: ended_flag,
    };
    let decision = logic::validate_shot(&ctx);
    let (validated, points, reason) = match &decision {
        ShotDecision::Accept { points } => (true, *points, None),
        ShotDecision::Reject { reason } => (false, 0, Some(reason.clone())),
    };
    let match_row = client
        .query_opt("SELECT id FROM matches WHERE room_id=$1 ORDER BY started_at DESC LIMIT 1", &[&room_id])
        .await?;
    let match_id: Option<Uuid> = match_row.map(|r| r.get(0));
    client
        .execute(
            "INSERT INTO shot_events(room_id,match_id,shooter_id,target_id,weapon,validated,reject_reason,points) \
             VALUES($1,$2,$3,$4,$5,$6,$7,$8)",
            &[&room_id, &match_id, &shooter_id, &target_id, &weapon, &validated, &reason, &points],
        )
        .await?;
    if validated {
        if let Some(mid) = match_id {
            client
                .execute(
                    "UPDATE match_players SET score=score+$1,kills=kills+1,hits=hits+1,shots=shots+1 WHERE match_id=$2 AND user_id=$3",
                    &[&points, &mid, &shooter_id],
                )
                .await?;
            client
                .execute("UPDATE match_players SET deaths=deaths+1 WHERE match_id=$1 AND user_id=$2", &[&mid, &target_id])
                .await?;
        }
        client
            .execute(
                "UPDATE users SET kills=kills+1,shots_hit=shots_hit+1,shots_fired=shots_fired+1,updated_at=now() WHERE id=$1",
                &[&shooter_id],
            )
            .await?;
        client
            .execute("UPDATE users SET deaths=deaths+1,updated_at=now() WHERE id=$1", &[&target_id])
            .await?;
        db::grant_xp(client, shooter_id, 10).await?;
        db::bump_challenge(client, shooter_id, "hits", 1).await?;
        db::sync_achievements(client, shooter_id).await?;
        state.push_to_user(
            target_id,
            json!({"type":"shot_hit","room_id":room_id,"shooter_id":shooter_id,"points":points}),
        );
    }
    // Server-computed scores (never client-reported).
    let shooter_score: i32 = match_id
        .map(|mid| (mid, shooter_id))
        .map(|_| 0)
        .unwrap_or(0);
    let _ = shooter_score;
    let score_now = if let Some(mid) = match_id {
        let r = client
            .query_opt("SELECT score FROM match_players WHERE match_id=$1 AND user_id=$2", &[&mid, &shooter_id])
            .await?;
        r.map(|r| r.get::<_, i32>(0)).unwrap_or(0)
    } else {
        0
    };
    Ok(json!({
        "type":"shot_result",
        "room_id": room_id,
        "validated": validated,
        "reason": reason,
        "points": points,
        "shooter_id": shooter_id,
        "target_id": target_id,
        "shooter_score": score_now,
    }))
}

pub async fn shoot_rest(
    State(state): State<AppState>,
    user: AuthUser,
    Path(code): Path<String>,
    Json(body): Json<ShotRequest>,
) -> ApiResult<Json<Value>> {
    let code = logic::normalize_room_code(&code);
    let client = state.db.get().await?;
    let room = room_by_code(&client, &code).await?;
    let rid: Uuid = room.get("id");
    let weapon = body.weapon.clone().filter(|s| !s.is_empty()).unwrap_or_else(|| "blaster_basic".into());
    if weapon.len() > 64 {
        return Err(ApiError::bad_request("weapon too long"));
    }
    Ok(Json(apply_shot(&state, &client, rid, user.0, body.target_id, &weapon).await?))
}
