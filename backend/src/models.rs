use serde::{Deserialize, Serialize};
use uuid::Uuid;

#[derive(Debug, Deserialize)]
pub struct GuestRequest {
    pub display_name: Option<String>,
    pub device_id: Option<String>,
}

#[derive(Debug, Deserialize)]
pub struct RegisterRequest {
    pub username: String,
    pub email: String,
    pub password: String,
    pub display_name: Option<String>,
}

#[derive(Debug, Deserialize)]
pub struct LoginRequest {
    pub username: String,
    pub password: String,
}

#[derive(Debug, Deserialize)]
pub struct RefreshRequest {
    pub refresh_token: String,
}

#[derive(Debug, Deserialize)]
pub struct UpdateProfileRequest {
    pub display_name: Option<String>,
}

#[derive(Debug, Serialize)]
pub struct UserPublic {
    pub id: Uuid,
    pub username: String,
    pub display_name: String,
    pub is_guest: bool,
    pub xp: i32,
    pub level: i32,
    pub credits: i32,
    pub wins: i32,
    pub losses: i32,
    pub kills: i32,
    pub deaths: i32,
    pub shots_fired: i32,
    pub shots_hit: i32,
    pub created_at: chrono::DateTime<chrono::Utc>,
}

#[derive(Debug, Serialize)]
pub struct AuthResponse {
    pub user: UserPublic,
    pub access_token: String,
    pub refresh_token: String,
    pub token_type: String,
}

#[derive(Debug, Deserialize)]
pub struct PurchaseRequest {
    pub item_key: String,
}

#[derive(Debug, Deserialize)]
pub struct LoadoutRequest {
    pub slot: Option<i32>,
    pub name: Option<String>,
    pub primary_item: String,
    pub secondary_item: Option<String>,
    pub color_hex: Option<String>,
}

#[derive(Debug, Deserialize)]
pub struct CreateRoomRequest {
    pub mode: String,
}

#[derive(Debug, Deserialize)]
pub struct JoinRoomRequest {
    pub code: String,
}

#[derive(Debug, Deserialize)]
pub struct ReadyRequest {
    pub ready: bool,
}

#[derive(Debug, Deserialize)]
pub struct MatchmakingRequest {
    pub mode: String,
}

#[derive(Debug, Deserialize)]
pub struct ShotRequest {
    pub target_id: Uuid,
    pub weapon: Option<String>,
}

#[derive(Debug, Deserialize)]
pub struct FriendRequestBody {
    pub username: Option<String>,
    pub user_id: Option<Uuid>,
}
