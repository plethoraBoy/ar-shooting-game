use crate::auth::{
    hash_password, hash_token, issue_access, issue_refresh, random_password, verify_password,
    verify_token, AuthUser,
};
use crate::db;
use crate::error::{ApiError, ApiResult};
use crate::helpers::{fetch_user, row_to_user, USER_COLS};
use crate::models::*;
use crate::state::AppState;
use axum::{extract::State, Json};
use chrono::{Duration, Utc};
use serde_json::{json, Value};
use uuid::Uuid;

async fn finish_auth(
    state: &AppState,
    user: UserPublic,
) -> ApiResult<Json<AuthResponse>> {
    let access = issue_access(state, user.id, &user.username, user.is_guest)?;
    let refresh = issue_refresh(state, user.id, &user.username, user.is_guest)?;
    let client = state.db.get().await?;
    client
        .execute(
            "INSERT INTO refresh_tokens(user_id,token_hash,expires_at) VALUES($1,$2,$3)",
            &[
                &user.id,
                &hash_token(&refresh),
                &(Utc::now() + Duration::days(30)),
            ],
        )
        .await?;
    Ok(Json(AuthResponse {
        user,
        access_token: access,
        refresh_token: refresh,
        token_type: "Bearer".into(),
    }))
}

pub async fn guest_login(
    State(state): State<AppState>,
    Json(body): Json<GuestRequest>,
) -> ApiResult<Json<AuthResponse>> {
    if !state.check_http_rate("auth:guest", 60) {
        return Err(ApiError::too_many("too many guest logins"));
    }
    let client = state.db.get().await?;
    // Same device_id => same guest account (idempotent guest login from a device).
    if let Some(dev) = body.device_id.as_deref().filter(|s| !s.is_empty()) {
        if dev.len() > 128 {
            return Err(ApiError::bad_request("device_id too long"));
        }
        let sql = format!("SELECT {USER_COLS} FROM users WHERE device_id=$1");
        if let Some(row) = client.query_opt(&sql, &[&dev]).await? {
            let user = row_to_user(&row);
            drop(client);
            return finish_auth(&state, user).await;
        }
    }
    let display = body
        .display_name
        .clone()
        .filter(|s| !s.trim().is_empty())
        .unwrap_or_else(|| "Guest".to_string());
    if display.len() > 48 {
        return Err(ApiError::bad_request("display_name too long"));
    }
    let username = format!("guest_{}", crate::logic::random_suffix(8));
    let hash = hash_password(&random_password())?;
    let sql = format!(
        "INSERT INTO users(username,display_name,email,password_hash,device_id,is_guest) \
         VALUES($1,$2,NULL,$3,$4,TRUE) RETURNING {USER_COLS}"
    );
    let row = client
        .query_one(
            &sql,
            &[&username, &display, &hash, &body.device_id],
        )
        .await?;
    let user = row_to_user(&row);
    db::seed_new_user(&client, user.id).await?;
    db::audit(
        &state,
        Some(user.id),
        "auth.guest_login",
        Some("user"),
        Some(user.id.to_string()),
        json!({}),
    )
    .await?;
    drop(client);
    finish_auth(&state, user).await
}

pub async fn register(
    State(state): State<AppState>,
    Json(body): Json<RegisterRequest>,
) -> ApiResult<Json<AuthResponse>> {
    if !state.check_http_rate("auth:register", 30) {
        return Err(ApiError::too_many("too many registrations"));
    }
    let username = body.username.trim().to_string();
    let email = body.email.trim().to_ascii_lowercase();
    if !crate::logic::valid_username(&username) {
        return Err(ApiError::bad_request(
            "username must be 3-24 chars [A-Za-z0-9_-]",
        ));
    }
    if !crate::logic::valid_email(&email) {
        return Err(ApiError::bad_request("invalid email"));
    }
    if !crate::logic::valid_password(&body.password) {
        return Err(ApiError::bad_request("password must be 8-128 chars"));
    }
    let display = body
        .display_name
        .clone()
        .filter(|s| !s.trim().is_empty())
        .unwrap_or_else(|| username.clone());
    if display.len() > 48 {
        return Err(ApiError::bad_request("display_name too long"));
    }
    let hash = hash_password(&body.password)?;
    let client = state.db.get().await?;
    let existing = client
        .query_opt(
            "SELECT id FROM users WHERE username=$1 OR email=$2",
            &[&username, &email],
        )
        .await?;
    if existing.is_some() {
        return Err(ApiError::conflict("username or email already exists"));
    }
    let sql = format!(
        "INSERT INTO users(username,display_name,email,password_hash,is_guest) \
         VALUES($1,$2,$3,$4,FALSE) RETURNING {USER_COLS}"
    );
    let row = client
        .query_one(&sql, &[&username, &display, &email, &hash])
        .await?;
    let user = row_to_user(&row);
    db::seed_new_user(&client, user.id).await?;
    db::audit(
        &state,
        Some(user.id),
        "auth.register",
        Some("user"),
        Some(user.id.to_string()),
        json!({"username": username}),
    )
    .await?;
    drop(client);
    finish_auth(&state, user).await
}

pub async fn login(
    State(state): State<AppState>,
    Json(body): Json<LoginRequest>,
) -> ApiResult<Json<AuthResponse>> {
    if !state.check_http_rate("auth:login", 60) {
        return Err(ApiError::too_many("too many login attempts"));
    }
    let client = state.db.get().await?;
    let sql = format!("SELECT {USER_COLS}, password_hash FROM users WHERE username=$1");
    let row = client
        .query_opt(&sql, &[&body.username.trim()])
        .await?
        .ok_or_else(|| ApiError::unauthorized("invalid credentials"))?;
    let stored: Option<String> = row.try_get("password_hash").unwrap_or(None);
    let stored = stored.ok_or_else(|| ApiError::unauthorized("invalid credentials"))?;
    if !verify_password(&body.password, &stored) {
        return Err(ApiError::unauthorized("invalid credentials"));
    }
    let user = row_to_user(&row);
    db::audit(
        &state,
        Some(user.id),
        "auth.login",
        Some("user"),
        Some(user.id.to_string()),
        json!({}),
    )
    .await?;
    drop(client);
    finish_auth(&state, user).await
}

pub async fn refresh(
    State(state): State<AppState>,
    Json(body): Json<RefreshRequest>,
) -> ApiResult<Json<AuthResponse>> {
    let claims = verify_token(&state.jwt_secret, &body.refresh_token, "refresh")?;
    let uid = Uuid::parse_str(&claims.sub)
        .map_err(|_| ApiError::unauthorized("bad token subject"))?;
    let client = state.db.get().await?;
    let row = client
        .query_opt(
            "SELECT id FROM refresh_tokens WHERE user_id=$1 AND token_hash=$2 AND NOT revoked AND expires_at>now()",
            &[&uid, &hash_token(&body.refresh_token)],
        )
        .await?
        .ok_or_else(|| ApiError::unauthorized("refresh token revoked or unknown"))?;
    let _ = row;
    // Rotate: revoke presented token, issue a fresh pair.
    client
        .execute(
            "UPDATE refresh_tokens SET revoked=TRUE WHERE user_id=$1 AND token_hash=$2",
            &[&uid, &hash_token(&body.refresh_token)],
        )
        .await?;
    let user = fetch_user(&client, uid).await?;
    drop(client);
    finish_auth(&state, user).await
}

pub async fn logout(
    State(state): State<AppState>,
    user: AuthUser,
    body: Option<Json<RefreshRequest>>,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    match body {
        Some(Json(b)) if !b.refresh_token.is_empty() => {
            client
                .execute(
                    "UPDATE refresh_tokens SET revoked=TRUE WHERE user_id=$1 AND token_hash=$2",
                    &[&user.0, &hash_token(&b.refresh_token)],
                )
                .await?;
        }
        _ => {
            // No token supplied: revoke every refresh token for this user.
            client
                .execute(
                    "UPDATE refresh_tokens SET revoked=TRUE WHERE user_id=$1",
                    &[&user.0],
                )
                .await?;
        }
    }
    db::audit(
        &state,
        Some(user.0),
        "auth.logout",
        Some("user"),
        Some(user.0.to_string()),
        json!({}),
    )
    .await?;
    Ok(Json(json!({"ok":true})))
}

pub async fn me(
    State(state): State<AppState>,
    user: AuthUser,
) -> ApiResult<Json<UserPublic>> {
    let client = state.db.get().await?;
    Ok(Json(fetch_user(&client, user.0).await?))
}

pub async fn update_profile(
    State(state): State<AppState>,
    user: AuthUser,
    Json(body): Json<UpdateProfileRequest>,
) -> ApiResult<Json<UserPublic>> {
    let display = body
        .display_name
        .ok_or_else(|| ApiError::bad_request("display_name required"))?;
    let display = display.trim().to_string();
    if display.is_empty() || display.len() > 48 {
        return Err(ApiError::bad_request("display_name must be 1-48 chars"));
    }
    let client = state.db.get().await?;
    let sql = format!(
        "UPDATE users SET display_name=$1, updated_at=now() WHERE id=$2 RETURNING {USER_COLS}"
    );
    let row = client
        .query_one(&sql, &[&display, &user.0])
        .await
        .map_err(|_| ApiError::not_found("user not found"))?;
    db::audit(
        &state,
        Some(user.0),
        "user.update_profile",
        Some("user"),
        Some(user.0.to_string()),
        json!({"display_name": display}),
    )
    .await?;
    Ok(Json(row_to_user(&row)))
}

pub async fn delete_me(
    State(state): State<AppState>,
    user: AuthUser,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    let _ = fetch_user(&client, user.0).await?;
    // Audit BEFORE deletion (FK cascade would otherwise keep audit row;
    // actor_id is a plain UUID column without FK so it survives).
    db::audit(
        &state,
        Some(user.0),
        "user.delete",
        Some("user"),
        Some(user.0.to_string()),
        json!({}),
    )
    .await?;
    client
        .execute("DELETE FROM users WHERE id=$1", &[&user.0])
        .await?;
    state.unregister_ws(user.0);
    Ok(Json(json!({"ok":true,"deleted":true})))
}

pub async fn public_profile(
    State(state): State<AppState>,
    axum::extract::Path(id): axum::extract::Path<Uuid>,
) -> ApiResult<Json<UserPublic>> {
    let client = state.db.get().await?;
    Ok(Json(fetch_user(&client, id).await?))
}

pub async fn my_stats(
    State(state): State<AppState>,
    user: AuthUser,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    let u = fetch_user(&client, user.0).await?;
    let (level, into, needed) = crate::logic::xp_progress(u.xp);
    let matches_played: i64 = client
        .query_one(
            "SELECT COUNT(*) FROM match_players WHERE user_id=$1",
            &[&user.0],
        )
        .await?
        .get(0);
    Ok(Json(json!({
        "user_id": u.id,
        "xp": u.xp, "level": level,
        "xp_into_level": into, "xp_for_next_level_span": needed,
        "credits": u.credits,
        "wins": u.wins, "losses": u.losses,
        "kills": u.kills, "deaths": u.deaths,
        "shots_fired": u.shots_fired, "shots_hit": u.shots_hit,
        "accuracy": if u.shots_fired>0 { u.shots_hit as f64 / u.shots_fired as f64 } else { 0.0 },
        "matches_played": matches_played,
        "kd": if u.deaths>0 { u.kills as f64 / u.deaths as f64 } else { u.kills as f64 },
    })))
}
