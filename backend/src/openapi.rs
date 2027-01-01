use axum::{extract::State, Json};
use serde_json::{json, Value};
use crate::state::AppState;

fn op(summary: &str, security: bool) -> Value {
    let mut o = json!({"summary": summary, "responses": {"200": {"description":"ok"}, "400": {"description":"{code,message}"}, "401": {"description":"{code,message}"}, "404": {"description":"{code,message}"}, "409": {"description":"{code,message}"}, "429": {"description":"{code,message}"}}});
    if security {
        o["security"] = json!([{"BearerAuth": []}]);
    }
    o
}

pub fn spec() -> Value {
    json!({
        "openapi": "3.0.3",
        "info": {"title": "Project Photon API", "version": "1.0.0", "description": "Original UE5.9 mobile AR laser-tag backend. REST under /api/v1, errors are {code,message}. Shots are server-validated (membership, match window, 250ms rate limit, Teams friendly-fire); scores are computed server-side."},
        "servers": [{"url": "/"}],
        "components": {
            "securitySchemes": {"BearerAuth": {"type":"http","scheme":"bearer","bearerFormat":"JWT"}},
            "schemas": {
                "Error": {"type":"object","required":["code","message"],"properties":{"code":{"type":"string"},"message":{"type":"string"}}},
                "AuthResponse": {"type":"object","properties":{"user":{"$ref":"#/components/schemas/User"},"access_token":{"type":"string"},"refresh_token":{"type":"string"},"token_type":{"type":"string","example":"Bearer"}}},
                "User": {"type":"object","properties":{"id":{"type":"string","format":"uuid"},"username":{"type":"string"},"display_name":{"type":"string"},"is_guest":{"type":"boolean"},"xp":{"type":"integer"},"level":{"type":"integer"},"credits":{"type":"integer"},"wins":{"type":"integer"},"losses":{"type":"integer"},"kills":{"type":"integer"},"deaths":{"type":"integer"},"shots_fired":{"type":"integer"},"shots_hit":{"type":"integer"},"created_at":{"type":"string","format":"date-time"}}},
                "Room": {"type":"object","properties":{"id":{"type":"string","format":"uuid"},"code":{"type":"string","example":"ABCD"},"host_id":{"type":"string","format":"uuid"},"mode":{"type":"string","enum":["FreeForAll","Teams"]},"status":{"type":"string","enum":["Waiting","Countdown","InProgress","Finished","Cancelled"]},"max_players":{"type":"integer"},"members":{"type":"array","items":{"type":"object"}},"scores":{"type":"array","items":{"type":"object"}}}},
                "ShotResult": {"type":"object","properties":{"type":{"type":"string","example":"shot_result"},"room_id":{"type":"string","format":"uuid"},"validated":{"type":"boolean"},"reason":{"type":["string","null"]},"points":{"type":"integer"},"shooter_score":{"type":"integer"}}}
            }
        },
        "paths": {
            "/health": {"get": op("Health check (also /api/v1/health)", false)},
            "/openapi.json": {"get": op("This OpenAPI document", false)},
            "/api/v1/auth/guest": {"post": op("Guest login (idempotent per device_id when supplied)", false)},
            "/api/v1/auth/register": {"post": op("Register username+email+password (Argon2 hashed)", false)},
            "/api/v1/auth/login": {"post": op("Login username+password", false)},
            "/api/v1/auth/refresh": {"post": op("Rotate refresh token, returns new access+refresh pair", false)},
            "/api/v1/auth/logout": {"post": op("Revoke refresh token", true)},
            "/api/v1/me": {"get": op("My profile", true), "delete": op("Delete my account (cascades user data, writes audit)", true)},
            "/api/v1/me/profile": {"patch": op("Update display_name", true)},
            "/api/v1/me/stats": {"get": op("My stats incl. XP progress, accuracy, KD", true)},
            "/api/v1/users/{id}": {"get": op("Public profile by id", false)},
            "/api/v1/me/inventory": {"get": op("My persisted inventory (Postgres)", true), "post": op("Purchase item with credits (catalog: blaster_rapid 300, blaster_heavy 500, suit_void 200, suit_gold 800; starters free)", true)},
            "/api/v1/me/loadout": {"get": op("My loadouts", true), "put": op("Set loadout (items must be owned)", true)},
            "/api/v1/rooms": {"get": op("List open Waiting rooms", true), "post": op("Create room {mode:FreeForAll|Teams} -> 4-letter code", true)},
            "/api/v1/rooms/join": {"post": op("Join room by code {code}", true)},
            "/api/v1/rooms/{code}": {"get": op("Room detail incl. members/scores (lazily starts countdown/finishes expired matches)", true)},
            "/api/v1/rooms/{code}/ready": {"post": op("Set ready state {ready:boolean}", true)},
            "/api/v1/rooms/{code}/leave": {"post": op("Leave room (host transfers or room deleted when empty)", true)},
            "/api/v1/rooms/{code}/start": {"post": op("Host starts match: Waiting->Countdown(3s)->InProgress(3m) when all ready", true)},
            "/api/v1/rooms/{code}/shots": {"post": op("REST shot event {target_id,weapon?} -> server-validated ShotResult; rejected shots return 200 with validated=false and reason", true)},
            "/api/v1/matchmaking": {"post": op("Join oldest open room of mode else create one -> {matched:boolean,...room}", true)},
            "/api/v1/matches": {"get": op("My match history with rewards", true)},
            "/api/v1/matches/{id}": {"get": op("Match detail with server scores", true)},
            "/api/v1/leaderboard": {"get": op("Leaderboard ?metric=xp|wins|kills|level&limit=50 (Redis-cached 15s, Postgres is source of truth)", false)},
            "/api/v1/friends": {"get": op("My friends + incoming requests", true), "post": op("Send friend request {username} or {user_id}", true)},
            "/api/v1/friends/{id}/accept": {"post": op("Accept friend request", true)},
            "/api/v1/friends/{id}": {"delete": op("Remove/decline friend", true)},
            "/api/v1/notifications": {"get": op("My notification inbox", true)},
            "/api/v1/notifications/{id}/read": {"post": op("Mark notification read", true)},
            "/api/v1/achievements": {"get": op("Achievements with progress/unlocked/claimed", true)},
            "/api/v1/achievements/{key}/claim": {"post": op("Claim unlocked achievement (grants XP+credits once)", true)},
            "/api/v1/challenges": {"get": op("Today's daily challenges with progress", true)},
            "/api/v1/challenges/{key}/claim": {"post": op("Claim completed daily challenge (once per day)", true)},
            "/api/v1/ws": {"get": op("WebSocket multiplayer: ?token=<access JWT>. Client JSON: ping|presence|ready{room_code,ready}|shot{room_code,target_id,weapon}. Server: pong/presence/room_update/shot_result/shot_hit/notification/error", true)}
        }
    })
}

pub async fn openapi_json(State(_s): State<AppState>) -> Json<Value> {
    Json(spec())
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn spec_is_valid_and_covers_core_paths() {
        let v = spec();
        assert_eq!(v["openapi"], "3.0.3");
        let paths = v["paths"].as_object().unwrap();
        for p in ["/health", "/api/v1/auth/register", "/api/v1/rooms", "/api/v1/ws", "/api/v1/leaderboard"] {
            assert!(paths.contains_key(p), "missing {p}");
        }
        assert!(v["components"]["securitySchemes"]["BearerAuth"].is_object());
    }
}
