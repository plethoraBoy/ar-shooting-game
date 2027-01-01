use crate::error::{ApiError, ApiResult};
use crate::models::UserPublic;
use uuid::Uuid;

pub fn row_to_user(row: &tokio_postgres::Row) -> UserPublic {
    UserPublic {
        id: row.get("id"),
        username: row.get("username"),
        display_name: row.get("display_name"),
        is_guest: row.get("is_guest"),
        xp: row.get("xp"),
        level: row.get("level"),
        credits: row.get("credits"),
        wins: row.get("wins"),
        losses: row.get("losses"),
        kills: row.get("kills"),
        deaths: row.get("deaths"),
        shots_fired: row.get("shots_fired"),
        shots_hit: row.get("shots_hit"),
        created_at: row.get("created_at"),
    }
}

pub const USER_COLS: &str =
    "id,username,display_name,is_guest,xp,level,credits,wins,losses,kills,deaths,shots_fired,shots_hit,created_at";

pub async fn fetch_user(
    client: &tokio_postgres::Client,
    id: Uuid,
) -> ApiResult<UserPublic> {
    let sql = format!("SELECT {USER_COLS} FROM users WHERE id=$1");
    let row = client
        .query_opt(&sql, &[&id])
        .await?
        .ok_or_else(|| ApiError::not_found("user not found"))?;
    Ok(row_to_user(&row))
}

pub async fn user_exists(client: &tokio_postgres::Client, id: Uuid) -> ApiResult<bool> {
    let r = client
        .query_one("SELECT EXISTS(SELECT 1 FROM users WHERE id=$1)", &[&id])
        .await?;
    Ok(r.get(0))
}
