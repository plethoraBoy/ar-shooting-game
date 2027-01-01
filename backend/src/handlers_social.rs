use crate::auth::AuthUser;
use crate::db;
use crate::error::{ApiError, ApiResult};
use crate::helpers::fetch_user;
use crate::models::FriendRequestBody;
use crate::state::AppState;
use axum::{
    extract::{Path, Query, State},
    Json,
};
use serde::Deserialize;
use serde_json::{json, Value};
use std::collections::HashMap;
use uuid::Uuid;

#[derive(Debug, Deserialize)]
pub struct LeaderboardQuery {
    pub metric: Option<String>,
    pub limit: Option<i64>,
}

pub async fn leaderboard(
    State(state): State<AppState>,
    Query(q): Query<LeaderboardQuery>,
) -> ApiResult<Json<Value>> {
    let metric = q.metric.unwrap_or_else(|| "xp".into());
    let col = match metric.as_str() {
        "xp" => "xp",
        "wins" => "wins",
        "kills" => "kills",
        "level" => "level",
        _ => return Err(ApiError::bad_request("metric must be xp|wins|kills|level")),
    };
    let limit = q.limit.unwrap_or(50).clamp(1, 100);
    let client = state.db.get().await?;
    // Optional Redis cache (best effort; Postgres is source of truth).
    if let Some(redis_client) = &state.redis {
        if let Ok(mut conn) = redis_client.get_multiplexed_async_connection().await {
            use redis::AsyncCommands;
            let key = format!("photon:leaderboard:{col}:{limit}");
            if let Ok(cached) = conn.get::<_, String>(&key).await {
                if let Ok(v) = serde_json::from_str::<Value>(&cached) {
                    return Ok(Json(v));
                }
            }
        }
    }
    let sql = format!(
        "SELECT id,username,display_name,xp,level,wins,kills,credits FROM users ORDER BY {col} DESC, xp DESC LIMIT $1"
    );
    let rows = client.query(&sql, &[&limit]).await?;
    let entries: Vec<Value> = rows
        .iter()
        .enumerate()
        .map(|(i, r)| {
            json!({
                "rank": (i+1) as i64,
                "user_id": r.get::<_, Uuid>("id"),
                "username": r.get::<_, String>("username"),
                "display_name": r.get::<_, String>("display_name"),
                "xp": r.get::<_, i32>("xp"),
                "level": r.get::<_, i32>("level"),
                "wins": r.get::<_, i32>("wins"),
                "kills": r.get::<_, i32>("kills"),
                "credits": r.get::<_, i32>("credits"),
            })
        })
        .collect();
    let out = json!({"metric": metric, "leaders": entries});
    if let Some(redis_client) = &state.redis {
        if let Ok(mut conn) = redis_client.get_multiplexed_async_connection().await {
            use redis::AsyncCommands;
            let key = format!("photon:leaderboard:{col}:{limit}");
            let _ = conn.set_ex::<_, _, ()>(&key, out.to_string(), 15).await;
        }
    }
    Ok(Json(out))
}

pub async fn list_friends(
    State(state): State<AppState>,
    user: AuthUser,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    let rows = client
        .query(
            "SELECT f.friend_id,u.username,u.display_name,f.status,f.created_at \
             FROM friendships f JOIN users u ON u.id=f.friend_id \
             WHERE f.user_id=$1 ORDER BY f.created_at DESC",
            &[&user.0],
        )
        .await?;
    let incoming = client
        .query(
            "SELECT f.user_id,u.username,u.display_name,f.status,f.created_at \
             FROM friendships f JOIN users u ON u.id=f.user_id \
             WHERE f.friend_id=$1 AND f.status='Pending' ORDER BY f.created_at DESC",
            &[&user.0],
        )
        .await?;
    let map = |rows: &[tokio_postgres::Row], id_col: &str| -> Vec<Value> {
        rows.iter()
            .map(|r| {
                json!({
                    "user_id": r.get::<_, Uuid>(id_col),
                    "username": r.get::<_, String>("username"),
                    "display_name": r.get::<_, String>("display_name"),
                    "status": r.get::<_, String>("status"),
                    "created_at": r.get::<_, chrono::DateTime<chrono::Utc>>("created_at"),
                })
            })
            .collect()
    };
    Ok(Json(json!({
        "friends": map(&rows, "friend_id"),
        "incoming_requests": map(&incoming, "user_id"),
    })))
}

pub async fn add_friend(
    State(state): State<AppState>,
    user: AuthUser,
    Json(body): Json<FriendRequestBody>,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    let friend_id: Uuid = if let Some(id) = body.user_id {
        id
    } else if let Some(name) = body.username.as_deref().map(|s| s.trim()).filter(|s| !s.is_empty()) {
        let r = client
            .query_opt("SELECT id FROM users WHERE username=$1", &[&name])
            .await?
            .ok_or_else(|| ApiError::not_found("user not found"))?;
        r.get(0)
    } else {
        return Err(ApiError::bad_request("provide username or user_id"));
    };
    if friend_id == user.0 {
        return Err(ApiError::bad_request("cannot friend yourself"));
    }
    let _ = fetch_user(&client, friend_id).await?;
    // If they already sent us a pending request, auto-accept.
    let reverse = client
        .query_opt(
            "SELECT status FROM friendships WHERE user_id=$1 AND friend_id=$2",
            &[&friend_id, &user.0],
        )
        .await?;
    if let Some(r) = reverse {
        if r.get::<_, String>(0) == "Pending" {
            client
                .execute(
                    "UPDATE friendships SET status='Accepted' WHERE user_id=$1 AND friend_id=$2",
                    &[&friend_id, &user.0],
                )
                .await?;
            client
                .execute(
                    "INSERT INTO friendships(user_id,friend_id,status) VALUES($1,$2,'Accepted') ON CONFLICT(user_id,friend_id) DO UPDATE SET status='Accepted'",
                    &[&user.0, &friend_id],
                )
                .await?;
            db::sync_achievements(&client, user.0).await?;
            db::sync_achievements(&client, friend_id).await?;
            return Ok(Json(json!({"ok":true,"status":"Accepted","friend_id":friend_id})));
        }
    }
    let n = client
        .execute(
            "INSERT INTO friendships(user_id,friend_id,status) VALUES($1,$2,'Pending') ON CONFLICT DO NOTHING",
            &[&user.0, &friend_id],
        )
        .await?;
    if n == 0 {
        return Err(ApiError::conflict("friend request already exists"));
    }
    let me = fetch_user(&client, user.0).await?;
    db::notify(&state, friend_id, "friend_request", "New friend request", &format!("{} wants to be friends", me.username), json!({"from": user.0})).await?;
    db::audit(&state, Some(user.0), "friend.request", Some("user"), Some(friend_id.to_string()), json!({})).await?;
    Ok(Json(json!({"ok":true,"status":"Pending","friend_id":friend_id})))
}

pub async fn accept_friend(
    State(state): State<AppState>,
    user: AuthUser,
    Path(other): Path<Uuid>,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    let n = client
        .execute(
            "UPDATE friendships SET status='Accepted' WHERE user_id=$1 AND friend_id=$2 AND status='Pending'",
            &[&other, &user.0],
        )
        .await?;
    if n == 0 {
        return Err(ApiError::not_found("no pending request from this user"));
    }
    client
        .execute(
            "INSERT INTO friendships(user_id,friend_id,status) VALUES($1,$2,'Accepted') ON CONFLICT(user_id,friend_id) DO UPDATE SET status='Accepted'",
            &[&user.0, &other],
        )
        .await?;
    db::sync_achievements(&client, user.0).await?;
    db::sync_achievements(&client, other).await?;
    db::notify(&state, other, "friend_accepted", "Friend request accepted", "Your friend request was accepted", json!({"user_id": user.0})).await?;
    Ok(Json(json!({"ok":true,"status":"Accepted"})))
}

pub async fn remove_friend(
    State(state): State<AppState>,
    user: AuthUser,
    Path(other): Path<Uuid>,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    client
        .execute("DELETE FROM friendships WHERE (user_id=$1 AND friend_id=$2) OR (user_id=$2 AND friend_id=$1)", &[&user.0, &other])
        .await?;
    Ok(Json(json!({"ok":true})))
}

pub async fn list_notifications(
    State(state): State<AppState>,
    user: AuthUser,
    Query(q): Query<HashMap<String, String>>,
) -> ApiResult<Json<Value>> {
    let limit: i64 = q.get("limit").and_then(|s| s.parse().ok()).unwrap_or(50).clamp(1, 100);
    let client = state.db.get().await?;
    let rows = client
        .query(
            "SELECT id,kind,title,body,payload,is_read,created_at FROM notifications WHERE user_id=$1 ORDER BY created_at DESC LIMIT $2",
            &[&user.0, &limit],
        )
        .await?;
    let notes: Vec<Value> = rows
        .iter()
        .map(|r| {
            json!({
                "id": r.get::<_, Uuid>("id"),
                "kind": r.get::<_, String>("kind"),
                "title": r.get::<_, String>("title"),
                "body": r.get::<_, String>("body"),
                "payload": r.get::<_, serde_json::Value>("payload"),
                "is_read": r.get::<_, bool>("is_read"),
                "created_at": r.get::<_, chrono::DateTime<chrono::Utc>>("created_at"),
            })
        })
        .collect();
    Ok(Json(json!({"notifications": notes})))
}

pub async fn mark_notification_read(
    State(state): State<AppState>,
    user: AuthUser,
    Path(id): Path<Uuid>,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    let n = client
        .execute("UPDATE notifications SET is_read=TRUE WHERE id=$1 AND user_id=$2", &[&id, &user.0])
        .await?;
    if n == 0 {
        return Err(ApiError::not_found("notification not found"));
    }
    Ok(Json(json!({"ok":true})))
}

pub async fn list_achievements(
    State(state): State<AppState>,
    user: AuthUser,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    db::sync_achievements(&client, user.0).await?;
    let rows = client
        .query(
            "SELECT a.achievement_key,a.name,a.description,a.xp_reward,a.credits_reward,a.metric,a.threshold, \
                    ua.progress,ua.claimed,ua.unlocked_at \
             FROM achievements a LEFT JOIN user_achievements ua \
               ON ua.achievement_key=a.achievement_key AND ua.user_id=$1 \
             ORDER BY a.threshold",
            &[&user.0],
        )
        .await?;
    let items: Vec<Value> = rows
        .iter()
        .map(|r| {
            json!({
                "key": r.get::<_, String>("achievement_key"),
                "name": r.get::<_, String>("name"),
                "description": r.get::<_, String>("description"),
                "xp_reward": r.get::<_, i32>("xp_reward"),
                "credits_reward": r.get::<_, i32>("credits_reward"),
                "metric": r.get::<_, String>("metric"),
                "threshold": r.get::<_, i32>("threshold"),
                "progress": r.get::<_, Option<i32>>("progress").unwrap_or(0),
                "claimed": r.get::<_, Option<bool>>("claimed").unwrap_or(false),
                "unlocked": r.get::<_, Option<chrono::DateTime<chrono::Utc>>>("unlocked_at").is_some(),
                "unlocked_at": r.get::<_, Option<chrono::DateTime<chrono::Utc>>>("unlocked_at"),
            })
        })
        .collect();
    Ok(Json(json!({"achievements": items})))
}

pub async fn claim_achievement(
    State(state): State<AppState>,
    user: AuthUser,
    Path(key): Path<String>,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    db::sync_achievements(&client, user.0).await?;
    let row = client
        .query_opt(
            "SELECT a.xp_reward,a.credits_reward,ua.progress,a.threshold,ua.claimed,ua.unlocked_at \
             FROM achievements a JOIN user_achievements ua ON ua.achievement_key=a.achievement_key \
             WHERE a.achievement_key=$1 AND ua.user_id=$2",
            &[&key, &user.0],
        )
        .await?
        .ok_or_else(|| ApiError::not_found("achievement not found"))?;
    if row.get::<_, Option<chrono::DateTime<chrono::Utc>>>(5).is_none() {
        return Err(ApiError::conflict("achievement not unlocked yet"));
    }
    if row.get::<_, bool>(4) {
        return Err(ApiError::conflict("already claimed"));
    }
    let xp: i32 = row.get(0);
    let credits: i32 = row.get(1);
    let n = client
        .execute("UPDATE user_achievements SET claimed=TRUE WHERE user_id=$1 AND achievement_key=$2 AND NOT claimed", &[&user.0, &key])
        .await?;
    if n == 0 {
        return Err(ApiError::conflict("already claimed"));
    }
    db::grant_xp(&client, user.0, xp).await?;
    client.execute("UPDATE users SET credits=credits+$1 WHERE id=$2", &[&credits, &user.0]).await?;
    db::audit(&state, Some(user.0), "achievement.claim", Some("achievement"), Some(key.clone()), json!({"xp":xp,"credits":credits})).await?;
    Ok(Json(json!({"ok":true,"key":key,"xp_awarded":xp,"credits_awarded":credits})))
}

pub async fn list_challenges(
    State(state): State<AppState>,
    user: AuthUser,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    db::ensure_daily_challenges(&client, user.0).await?;
    let today = chrono::Utc::now().date_naive();
    let rows = client
        .query(
            "SELECT dc.challenge_key,dc.title,dc.description,dc.target,dc.xp_reward,dc.credits_reward,dc.metric, \
                    udc.progress,udc.claimed \
             FROM daily_challenges dc \
             LEFT JOIN user_daily_challenges udc ON udc.challenge_key=dc.challenge_key AND udc.user_id=$1 AND udc.challenge_date=$2 \
             ORDER BY dc.target",
            &[&user.0, &today],
        )
        .await?;
    let items: Vec<Value> = rows
        .iter()
        .map(|r| {
            json!({
                "key": r.get::<_, String>("challenge_key"),
                "title": r.get::<_, String>("title"),
                "description": r.get::<_, String>("description"),
                "target": r.get::<_, i32>("target"),
                "xp_reward": r.get::<_, i32>("xp_reward"),
                "credits_reward": r.get::<_, i32>("credits_reward"),
                "metric": r.get::<_, String>("metric"),
                "progress": r.get::<_, Option<i32>>("progress").unwrap_or(0),
                "claimed": r.get::<_, Option<bool>>("claimed").unwrap_or(false),
                "date": today.to_string(),
            })
        })
        .collect();
    Ok(Json(json!({"challenges": items, "date": today.to_string()})))
}

pub async fn claim_challenge(
    State(state): State<AppState>,
    user: AuthUser,
    Path(key): Path<String>,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    db::ensure_daily_challenges(&client, user.0).await?;
    let today = chrono::Utc::now().date_naive();
    let row = client
        .query_opt(
            "SELECT dc.xp_reward,dc.credits_reward,udc.progress,dc.target,udc.claimed \
             FROM daily_challenges dc JOIN user_daily_challenges udc ON udc.challenge_key=dc.challenge_key \
             WHERE dc.challenge_key=$1 AND udc.user_id=$2 AND udc.challenge_date=$3",
            &[&key, &user.0, &today],
        )
        .await?
        .ok_or_else(|| ApiError::not_found("challenge not found"))?;
    if row.get::<_, bool>(4) {
        return Err(ApiError::conflict("already claimed"));
    }
    if row.get::<_, i32>(2) < row.get::<_, i32>(3) {
        return Err(ApiError::conflict("challenge not complete yet"));
    }
    let xp: i32 = row.get(0);
    let credits: i32 = row.get(1);
    let n = client
        .execute("UPDATE user_daily_challenges SET claimed=TRUE WHERE user_id=$1 AND challenge_key=$2 AND challenge_date=$3 AND NOT claimed", &[&user.0, &key, &today])
        .await?;
    if n == 0 {
        return Err(ApiError::conflict("already claimed"));
    }
    db::grant_xp(&client, user.0, xp).await?;
    client.execute("UPDATE users SET credits=credits+$1 WHERE id=$2", &[&credits, &user.0]).await?;
    db::audit(&state, Some(user.0), "challenge.claim", Some("achievement"), Some(key.clone()), json!({"xp":xp,"credits":credits})).await?;
    Ok(Json(json!({"ok":true,"key":key,"xp_awarded":xp,"credits_awarded":credits})))
}

pub async fn match_history(
    State(state): State<AppState>,
    user: AuthUser,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    let rows = client
        .query(
            "SELECT m.id,m.room_id,r.code,m.mode,m.status,m.winner_user_id,m.winner_team,m.started_at,m.ended_at, \
                    mp.team,mp.score,mp.kills,mp.deaths,mp.hits,mp.shots,mr.xp_awarded,mr.credits_awarded \
             FROM match_players mp \
             JOIN matches m ON m.id=mp.match_id \
             JOIN rooms r ON r.id=m.room_id \
             LEFT JOIN match_rewards mr ON mr.match_id=m.id AND mr.user_id=mp.user_id \
             WHERE mp.user_id=$1 ORDER BY m.started_at DESC LIMIT 50",
            &[&user.0],
        )
        .await?;
    let items: Vec<Value> = rows
        .iter()
        .map(|r| {
            let winner_team: Option<i32> = r.get("winner_team");
            let my_team: i32 = r.get("team");
            json!({
                "match_id": r.get::<_, Uuid>("id"),
                "room_id": r.get::<_, Uuid>("room_id"),
                "room_code": r.get::<_, String>("code"),
                "mode": r.get::<_, String>("mode"),
                "status": r.get::<_, String>("status"),
                "winner_user_id": r.get::<_, Option<Uuid>>("winner_user_id"),
                "winner_team": winner_team,
                "won": winner_team.map(|t| t==my_team).unwrap_or(false) || r.get::<_, Option<Uuid>>("winner_user_id")==Some(user.0),
                "started_at": r.get::<_, chrono::DateTime<chrono::Utc>>("started_at"),
                "ended_at": r.get::<_, Option<chrono::DateTime<chrono::Utc>>>("ended_at"),
                "team": my_team,
                "score": r.get::<_, i32>("score"),
                "kills": r.get::<_, i32>("kills"),
                "deaths": r.get::<_, i32>("deaths"),
                "hits": r.get::<_, i32>("hits"),
                "shots": r.get::<_, i32>("shots"),
                "xp_awarded": r.get::<_, Option<i32>>("xp_awarded"),
                "credits_awarded": r.get::<_, Option<i32>>("credits_awarded"),
            })
        })
        .collect();
    Ok(Json(json!({"matches": items})))
}

pub async fn get_match(
    State(state): State<AppState>,
    user: AuthUser,
    Path(id): Path<Uuid>,
) -> ApiResult<Json<Value>> {
    let _ = user;
    let client = state.db.get().await?;
    let m = client
        .query_opt("SELECT * FROM matches WHERE id=$1", &[&id])
        .await?
        .ok_or_else(|| ApiError::not_found("match not found"))?;
    let players = client
        .query("SELECT user_id,team,score,kills,deaths,hits,shots FROM match_players WHERE match_id=$1 ORDER BY score DESC", &[&id])
        .await?;
    let ps: Vec<Value> = players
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
    Ok(Json(json!({
        "id": m.get::<_, Uuid>("id"),
        "room_id": m.get::<_, Uuid>("room_id"),
        "mode": m.get::<_, String>("mode"),
        "status": m.get::<_, String>("status"),
        "winner_user_id": m.get::<_, Option<Uuid>>("winner_user_id"),
        "winner_team": m.get::<_, Option<i32>>("winner_team"),
        "started_at": m.get::<_, chrono::DateTime<chrono::Utc>>("started_at"),
        "ended_at": m.get::<_, Option<chrono::DateTime<chrono::Utc>>>("ended_at"),
        "players": ps,
    })))
}
