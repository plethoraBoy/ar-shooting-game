use crate::auth::AuthUser;
use crate::db;
use crate::error::{ApiError, ApiResult};
use crate::models::{LoadoutRequest, PurchaseRequest};
use crate::state::AppState;
use axum::{extract::State, Json};
use serde_json::{json, Value};

/// Starter-shop catalog: item_key -> (type, price in credits).
pub fn catalog(item_key: &str) -> Option<(&'static str, i32)> {
    match item_key {
        "blaster_basic" => Some(("blaster", 0)),
        "blaster_sidearm" => Some(("blaster", 0)),
        "blaster_rapid" => Some(("blaster", 300)),
        "blaster_heavy" => Some(("blaster", 500)),
        "suit_crimson" => Some(("cosmetic", 0)),
        "suit_void" => Some(("cosmetic", 200)),
        "suit_gold" => Some(("cosmetic", 800)),
        _ => None,
    }
}

pub async fn my_inventory(
    State(state): State<AppState>,
    user: AuthUser,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    let rows = client
        .query(
            "SELECT item_key,item_type,equipped,owned_at FROM player_inventory WHERE user_id=$1 ORDER BY owned_at",
            &[&user.0],
        )
        .await?;
    let items: Vec<Value> = rows
        .iter()
        .map(|r| {
            json!({
                "item_key": r.get::<_, String>("item_key"),
                "item_type": r.get::<_, String>("item_type"),
                "equipped": r.get::<_, bool>("equipped"),
                "owned_at": r.get::<_, chrono::DateTime<chrono::Utc>>("owned_at"),
            })
        })
        .collect();
    Ok(Json(json!({"items": items})))
}

pub async fn purchase(
    State(state): State<AppState>,
    user: AuthUser,
    Json(body): Json<PurchaseRequest>,
) -> ApiResult<Json<Value>> {
    let key = body.item_key.trim().to_string();
    let (typ, price) = catalog(&key)
        .ok_or_else(|| ApiError::bad_request("unknown item_key"))?;
    let client = state.db.get().await?;
    let owned = client
        .query_one(
            "SELECT EXISTS(SELECT 1 FROM player_inventory WHERE user_id=$1 AND item_key=$2)",
            &[&user.0, &key],
        )
        .await?
        .get::<_, bool>(0);
    if owned {
        return Err(ApiError::conflict("item already owned"));
    }
    if price > 0 {
        let n = client
            .execute(
                "UPDATE users SET credits=credits-$1, updated_at=now() WHERE id=$2 AND credits>=$1",
                &[&price, &user.0],
            )
            .await?;
        if n == 0 {
            return Err(ApiError::bad_request("insufficient credits"));
        }
    }
    client
        .execute(
            "INSERT INTO player_inventory(user_id,item_key,item_type) VALUES($1,$2,$3)",
            &[&user.0, &key, &typ],
        )
        .await?;
    db::audit(
        &state,
        Some(user.0),
        "inventory.purchase",
        Some("inventory"),
        Some(key.clone()),
        json!({"price": price}),
    )
    .await?;
    Ok(Json(json!({"item_key": key, "price": price, "ok": true})))
}

pub async fn get_loadout(
    State(state): State<AppState>,
    user: AuthUser,
) -> ApiResult<Json<Value>> {
    let client = state.db.get().await?;
    db::seed_new_user(&client, user.0).await.ok();
    let rows = client
        .query(
            "SELECT slot,name,primary_item,secondary_item,color_hex FROM loadouts WHERE user_id=$1 ORDER BY slot",
            &[&user.0],
        )
        .await?;
    let loadouts: Vec<Value> = rows
        .iter()
        .map(|r| {
            json!({
                "slot": r.get::<_, i32>("slot"),
                "name": r.get::<_, String>("name"),
                "primary_item": r.get::<_, String>("primary_item"),
                "secondary_item": r.get::<_, String>("secondary_item"),
                "color_hex": r.get::<_, String>("color_hex"),
            })
        })
        .collect();
    Ok(Json(json!({"loadouts": loadouts})))
}

pub async fn put_loadout(
    State(state): State<AppState>,
    user: AuthUser,
    Json(body): Json<LoadoutRequest>,
) -> ApiResult<Json<Value>> {
    let slot = body.slot.unwrap_or(1);
    if !(1..=3).contains(&slot) {
        return Err(ApiError::bad_request("slot must be 1..3"));
    }
    let primary = body.primary_item.trim().to_string();
    let secondary = body
        .secondary_item
        .clone()
        .unwrap_or_else(|| "blaster_sidearm".into());
    let color = body
        .color_hex
        .clone()
        .unwrap_or_else(|| "#22d3ee".into());
    let name = body
        .name
        .clone()
        .filter(|s| !s.trim().is_empty())
        .unwrap_or_else(|| "Primary".into());
    if primary.is_empty() || secondary.is_empty() || color.len() > 16 || name.len() > 48 {
        return Err(ApiError::bad_request("invalid loadout fields"));
    }
    let client = state.db.get().await?;
    // Loadout items must be owned (persisted inventory in Postgres).
    for item in [&primary, &secondary] {
        let owned = client
            .query_one(
                "SELECT EXISTS(SELECT 1 FROM player_inventory WHERE user_id=$1 AND item_key=$2)",
                &[&user.0, item],
            )
            .await?
            .get::<_, bool>(0);
        if !owned {
            return Err(ApiError::bad_request(format!("item not owned: {item}")));
        }
    }
    client
        .execute(
            "INSERT INTO loadouts(user_id,slot,name,primary_item,secondary_item,color_hex) \
             VALUES($1,$2,$3,$4,$5,$6) \
             ON CONFLICT(user_id,slot) DO UPDATE SET name=EXCLUDED.name,primary_item=EXCLUDED.primary_item,secondary_item=EXCLUDED.secondary_item,color_hex=EXCLUDED.color_hex,updated_at=now()",
            &[&user.0, &slot, &name, &primary, &secondary, &color],
        )
        .await?;
    db::audit(
        &state,
        Some(user.0),
        "loadout.update",
        Some("loadout"),
        Some(slot.to_string()),
        json!({"primary_item": primary}),
    )
    .await?;
    Ok(Json(json!({"ok":true,"slot":slot,"primary_item":primary,"secondary_item":secondary,"color_hex":color,"name":name})))
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn catalog_prices() {
        assert_eq!(catalog("blaster_basic"), Some(("blaster", 0)));
        assert_eq!(catalog("nope"), None);
        assert!(catalog("blaster_rapid").unwrap().1 > 0);
    }
}
