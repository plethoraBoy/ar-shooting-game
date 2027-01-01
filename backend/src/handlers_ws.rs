use crate::auth::AuthUser;
use crate::error::ApiResult;
use crate::handlers_rooms::{apply_shot, ensure_started, maybe_finish, room_by_code};
use crate::logic;
use crate::state::AppState;
use axum::{
    extract::{
        ws::{Message, WebSocket, WebSocketUpgrade},
        Query, State,
    },
    response::IntoResponse,
};
use futures::{SinkExt, StreamExt};
use serde_json::{json, Value};
use std::collections::HashMap;
use uuid::Uuid;

/// WebSocket multiplayer endpoint: GET /api/v1/ws?token=<access-jwt>
/// Client messages (JSON):
///   {"type":"ping"}
///   {"type":"presence"}                       -> server replies presence list for user's room(s)
///   {"type":"ready","room_code":"ABCD","ready":true}
///   {"type":"shot","room_code":"ABCD","target_id":"<uuid>","weapon":"blaster_basic"}
/// Server messages: pong, presence, room_update, shot_result, shot_hit, notification, error.
pub async fn ws_handler(
    State(state): State<AppState>,
    Query(_q): Query<HashMap<String, String>>,
    user: AuthUser,
    ws: WebSocketUpgrade,
) -> ApiResult<impl IntoResponse> {
    let user_id = user.0;
    Ok(ws.on_upgrade(move |socket| handle_socket(socket, state, user_id)))
}

async fn handle_socket(socket: WebSocket, state: AppState, user_id: Uuid) {
    let (mut sender, mut receiver) = socket.split();
    let mut rx = state.register_ws(user_id);
    // Redis presence (best effort).
    if let Some(rc) = &state.redis {
        if let Ok(mut conn) = rc.get_multiplexed_async_connection().await {
            use redis::AsyncCommands;
            let discovered: Result<Vec<String>, _> = conn
                .smembers(&format!("photon:presence:user:{user_id}:rooms"))
                .await;
            let _ = discovered;
            let _: redis::RedisResult<()> = conn
                .set_ex(&format!("photon:presence:{user_id}"), "online", 120)
                .await;
        }
    }
    let _ = sender
        .send(Message::Text(
            json!({"type":"ready","user_id":user_id,"message":"connected"}).to_string(),
        ))
        .await;

    loop {
        tokio::select! {
            incoming = receiver.next() => {
                match incoming {
                    Some(Ok(Message::Text(text))) => {
                        match handle_client_message(&state, user_id, &text).await {
                            Ok(Some(reply)) => {
                                if sender.send(Message::Text(reply.to_string())).await.is_err() { break; }
                            }
                            Ok(None) => {}
                            Err(e) => {
                                let msg = json!({"type":"error","code":e.code,"message":e.message});
                                if sender.send(Message::Text(msg.to_string())).await.is_err() { break; }
                            }
                        }
                    }
                    Some(Ok(Message::Ping(p))) => {
                        if sender.send(Message::Pong(p)).await.is_err() { break; }
                    }
                    Some(Ok(Message::Close(_))) | None => break,
                    Some(Err(_)) => break,
                    _ => {}
                }
            }
            pushed = rx.recv() => {
                match pushed {
                    Ok(v) => {
                        if sender.send(Message::Text(v.to_string())).await.is_err() { break; }
                    }
                    Err(tokio::sync::broadcast::error::RecvError::Lagged(_)) => continue,
                    Err(tokio::sync::broadcast::error::RecvError::Closed) => break,
                }
            }
        }
    }
    state.unregister_ws(user_id);
    if let Some(rc) = &state.redis {
        if let Ok(mut conn) = rc.get_multiplexed_async_connection().await {
            use redis::AsyncCommands;
            let _: redis::RedisResult<i64> = conn.del(&format!("photon:presence:{user_id}")).await;
        }
    }
}

async fn handle_client_message(
    state: &AppState,
    user_id: Uuid,
    text: &str,
) -> ApiResult<Option<Value>> {
    let v: Value = serde_json::from_str(text)
        .map_err(|_| crate::error::ApiError::bad_request("message must be JSON"))?;
    let typ = v.get("type").and_then(|t| t.as_str()).unwrap_or("");
    match typ {
        "ping" => Ok(Some(json!({"type":"pong"}))),
        "presence" => {
            let client = state.db.get().await?;
            let rows = client
                .query(
                    "SELECT rm.room_id,r.code FROM room_members rm JOIN rooms r ON r.id=rm.room_id WHERE rm.user_id=$1",
                    &[&user_id],
                )
                .await?;
            let rooms: Vec<Value> = rows
                .iter()
                .map(|r| json!({"room_id": r.get::<_, Uuid>("room_id"), "room_code": r.get::<_, String>("code")}))
                .collect();
            // Presence fan-out: notify other members we are online (best effort via hub).
            Ok(Some(json!({"type":"presence","user_id":user_id,"rooms":rooms})))
        }
        "ready" => {
            let code_raw = v.get("room_code").and_then(|s| s.as_str()).unwrap_or("");
            let code = logic::normalize_room_code(code_raw);
            if !logic::is_valid_room_code(&code) {
                return Err(crate::error::ApiError::bad_request("room_code must be 4 letters"));
            }
            let ready = v.get("ready").and_then(|b| b.as_bool()).unwrap_or(true);
            let client = state.db.get().await?;
            let room = room_by_code(&client, &code).await?;
            let rid: Uuid = room.get("id");
            let n = client
                .execute("UPDATE room_members SET ready=$1 WHERE room_id=$2 AND user_id=$3", &[&ready, &rid, &user_id])
                .await?;
            if n == 0 {
                return Err(crate::error::ApiError::forbidden("not a member of this room"));
            }
            let members = client
                .query("SELECT user_id FROM room_members WHERE room_id=$1 AND user_id<>$2", &[&rid, &user_id])
                .await?;
            for m in &members {
                state.push_to_user(m.get::<_, Uuid>(0), json!({"type":"room_update","room_code":code,"user_id":user_id,"ready":ready}));
            }
            Ok(Some(json!({"type":"room_update","room_code":code,"ready":ready})))
        }
        "shot" => {
            let code_raw = v.get("room_code").and_then(|s| s.as_str()).unwrap_or("");
            let code = logic::normalize_room_code(code_raw);
            if !logic::is_valid_room_code(&code) {
                return Err(crate::error::ApiError::bad_request("room_code must be 4 letters"));
            }
            let target_str = v.get("target_id").and_then(|s| s.as_str()).unwrap_or("");
            let target_id = Uuid::parse_str(target_str)
                .map_err(|_| crate::error::ApiError::bad_request("target_id must be a uuid"))?;
            let weapon = v.get("weapon").and_then(|s| s.as_str()).unwrap_or("blaster_basic").to_string();
            let client = state.db.get().await?;
            let room = room_by_code(&client, &code).await?;
            let rid: Uuid = room.get("id");
            ensure_started(&client, rid).await?;
            maybe_finish(state, &client, rid).await?;
            let out = apply_shot(state, &client, rid, user_id, target_id, &weapon).await?;
            Ok(Some(out))
        }
        _ => Err(crate::error::ApiError::bad_request(
            "unknown message type; use ping|presence|ready|shot",
        )),
    }
}
