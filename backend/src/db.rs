use crate::error::{ApiError, ApiResult};
use crate::state::AppState;
use serde_json::{json, Value};
use std::path::{Path, PathBuf};
use uuid::Uuid;

pub async fn make_pool(database_url: &str) -> anyhow::Result<deadpool_postgres::Pool> {
    use deadpool_postgres::{Manager, ManagerConfig, Pool};
    use tokio_postgres::NoTls;
    let pg_config: tokio_postgres::Config = database_url.parse()?;
    let mgr_config = ManagerConfig {
        recycling_method: deadpool_postgres::RecyclingMethod::Fast,
    };
    let manager = Manager::from_config(pg_config, NoTls, mgr_config);
    let pool = Pool::builder(manager)
        .max_size(16)
        .build()
        .map_err(|e| anyhow::anyhow!("pool build failed: {e}"))?;
    Ok(pool)
}

pub fn migrations_dir() -> PathBuf {
    if let Ok(d) = std::env::var("MIGRATIONS_DIR") {
        if !d.is_empty() {
            return PathBuf::from(d);
        }
    }
    for cand in ["migrations", "backend/migrations", "/app/migrations"] {
        let p = Path::new(cand);
        if p.is_dir() {
            return p.to_path_buf();
        }
    }
    PathBuf::from("migrations")
}

/// Apply numbered SQL files in lexical order. Files are idempotent
/// (IF NOT EXISTS / ON CONFLICT), so re-applying at startup is safe.
pub async fn run_migrations(pool: &deadpool_postgres::Pool) -> anyhow::Result<()> {
    let dir = migrations_dir();
    let mut files: Vec<PathBuf> = Vec::new();
    if dir.is_dir() {
        for e in std::fs::read_dir(&dir)? {
            let e = e?;
            let p = e.path();
            if p.extension().map(|x| x == "sql").unwrap_or(false) {
                files.push(p);
            }
        }
    }
    files.sort();
    let client = pool.get().await?;
    for f in &files {
        let sql = std::fs::read_to_string(f)?;
        tracing::info!(file = %f.display(), "applying migration");
        client.batch_execute(&sql).await?;
    }
    tracing::info!("{} migration file(s) applied from {}", files.len(), dir.display());
    Ok(())
}

pub async fn audit(
    state: &AppState,
    actor: Option<Uuid>,
    action: &str,
    target_type: Option<&str>,
    target_id: Option<String>,
    metadata: Value,
) -> ApiResult<()> {
    let client = state.db.get().await?;
    client
        .execute(
            "INSERT INTO audit_events(actor_id,action,target_type,target_id,metadata) VALUES($1,$2,$3,$4,$5)",
            &[&actor, &action, &target_type, &target_id, &metadata],
        )
        .await?;
    Ok(())
}

pub async fn notify(
    state: &AppState,
    user_id: Uuid,
    kind: &str,
    title: &str,
    body: &str,
    payload: Value,
) -> ApiResult<()> {
    let client = state.db.get().await?;
    client
        .execute(
            "INSERT INTO notifications(user_id,kind,title,body,payload) VALUES($1,$2,$3,$4,$5)",
            &[&user_id, &kind, &title, &body, &payload],
        )
        .await?;
    state.push_to_user(
        user_id,
        json!({"type":"notification","kind":kind,"title":title,"body":body,"payload":payload}),
    );
    Ok(())
}

/// Grant XP and recompute level; returns new level.
pub async fn grant_xp(
    client: &tokio_postgres::Client,
    user_id: Uuid,
    amount: i32,
) -> ApiResult<i32> {
    let row = client
        .query_one(
            "UPDATE users SET xp=xp+$1, updated_at=now() WHERE id=$2 RETURNING xp",
            &[&amount, &user_id],
        )
        .await?;
    let xp: i32 = row.get(0);
    let level = crate::logic::level_from_xp(xp);
    client
        .execute(
            "UPDATE users SET level=$1 WHERE id=$2",
            &[&level, &user_id],
        )
        .await?;
    Ok(level)
}

/// Ensure starter inventory + default loadout + achievement/challenge rows exist.
pub async fn seed_new_user(
    client: &tokio_postgres::Client,
    user_id: Uuid,
) -> ApiResult<()> {
    for (item, typ) in [
        ("blaster_basic", "blaster"),
        ("blaster_sidearm", "blaster"),
        ("suit_crimson", "cosmetic"),
    ] {
        client
            .execute(
                "INSERT INTO player_inventory(user_id,item_key,item_type,equipped) VALUES($1,$2,$3,$4) ON CONFLICT DO NOTHING",
                &[&user_id, &item, &typ, &(item == "blaster_basic")],
            )
            .await?;
    }
    client
        .execute(
            "INSERT INTO loadouts(user_id,slot,name,primary_item,secondary_item,color_hex) VALUES($1,1,'Primary','blaster_basic','blaster_sidearm','#22d3ee') ON CONFLICT DO NOTHING",
            &[&user_id],
        )
        .await?;
    client
        .execute(
            "INSERT INTO user_achievements(user_id,achievement_key) SELECT $1,achievement_key FROM achievements ON CONFLICT DO NOTHING",
            &[&user_id],
        )
        .await?;
    ensure_daily_challenges(client, user_id).await?;
    Ok(())
}

pub async fn ensure_daily_challenges(
    client: &tokio_postgres::Client,
    user_id: Uuid,
) -> ApiResult<()> {
    let today = chrono::Utc::now().date_naive();
    client
        .execute(
            "INSERT INTO user_daily_challenges(user_id,challenge_key,challenge_date) SELECT $1,challenge_key,$2 FROM daily_challenges ON CONFLICT DO NOTHING",
            &[&user_id, &today],
        )
        .await?;
    Ok(())
}

/// Sync achievement progress from current user stats (+friend count).
pub async fn sync_achievements(
    client: &tokio_postgres::Client,
    user_id: Uuid,
) -> ApiResult<()> {
    let row = client
        .query_one(
            "SELECT wins, losses, kills, xp FROM users WHERE id=$1",
            &[&user_id],
        )
        .await?;
    let (wins, losses, kills, xp): (i32, i32, i32, i32) =
        (row.get(0), row.get(1), row.get(2), row.get(3));
    let friends: i64 = client
        .query_one(
            "SELECT COUNT(*) FROM friendships WHERE user_id=$1 AND status='Accepted'",
            &[&user_id],
        )
        .await?
        .get(0);
    client
        .execute(
            "UPDATE user_achievements ua SET \
               progress = CASE a.metric \
                 WHEN 'wins' THEN $2 WHEN 'kills' THEN $3 WHEN 'xp' THEN $4 \
                 WHEN 'matches' THEN $5 WHEN 'friends' THEN $6 ELSE ua.progress END, \
               unlocked_at = COALESCE(ua.unlocked_at, CASE WHEN \
                 (CASE a.metric WHEN 'wins' THEN $2 WHEN 'kills' THEN $3 WHEN 'xp' THEN $4 \
                                 WHEN 'matches' THEN $5 WHEN 'friends' THEN $6 ELSE 0 END) >= a.threshold \
                 THEN now() ELSE NULL END) \
             FROM achievements a WHERE ua.achievement_key=a.achievement_key AND ua.user_id=$1",
            &[&user_id, &wins, &kills, &xp, &(wins + losses), &(friends as i32)],
        )
        .await?;
    Ok(())
}

pub async fn bump_challenge(
    client: &tokio_postgres::Client,
    user_id: Uuid,
    metric: &str,
    delta: i32,
) -> ApiResult<()> {
    ensure_daily_challenges(client, user_id).await?;
    let today = chrono::Utc::now().date_naive();
    client
        .execute(
            "UPDATE user_daily_challenges udc SET progress=progress+$1 \
             FROM daily_challenges dc \
             WHERE udc.challenge_key=dc.challenge_key AND udc.user_id=$2 AND udc.challenge_date=$3 AND dc.metric=$4",
            &[&delta, &user_id, &today, &metric],
        )
        .await?;
    Ok(())
}

pub fn db_err<T>(e: impl std::fmt::Display) -> ApiResult<T> {
    Err(ApiError::internal(e.to_string()))
}
