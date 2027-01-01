mod auth;
mod db;
mod error;
mod handlers_auth;
mod handlers_inventory;
mod handlers_rooms;
mod handlers_social;
mod handlers_ws;
mod helpers;
mod logic;
mod models;
mod openapi;
mod state;

use axum::{
    extract::State,
    middleware::{self, Next},
    routing::{delete, get, patch, post},
    http::{Method, Request},
    response::{IntoResponse, Response},
    Json, Router,
};
use serde_json::json;
use state::AppState;
use std::time::Duration;
use tower_http::cors::{Any, CorsLayer};

async fn health() -> Json<serde_json::Value> {
    Json(json!({"ok":true,"service":"photon-backend","version":"1.0.0","status":"healthy"}))
}

/// Fixed-window HTTP rate limiting middleware.
/// Auth endpoints get a tighter bucket; everything else a generous one.
/// Key = client IP header (x-real-ip / x-forwarded-for) when present, else the
/// Authorization prefix when present, else "global" (local curl smoke tests).
async fn rate_limit(State(state): State<AppState>, req: Request<axum::body::Body>, next: Next) -> Response {
    let path = req.uri().path().to_string();
    let auth_path = path.starts_with("/api/v1/auth/");
    let (limit, bucket) = if auth_path { (60u32, "auth") } else { (600u32, "api") };
    let ip = req
        .headers()
        .get("x-real-ip")
        .or_else(|| req.headers().get("x-forwarded-for"))
        .and_then(|v| v.to_str().ok())
        .map(|s| s.split(',').next().unwrap_or(s).trim().to_string())
        .unwrap_or_else(|| "global".to_string());
    let key = format!("{bucket}:{ip}:{path}");
    if !state.check_http_rate(&key, limit) {
        return (
            axum::http::StatusCode::TOO_MANY_REQUESTS,
            Json(json!({"code":"rate_limited","message":"too many requests, slow down"})),
        )
            .into_response();
    }
    next.run(req).await
}

fn app_router(state: AppState) -> Router {
    let api = Router::new()
        .route("/auth/guest", post(handlers_auth::guest_login))
        .route("/auth/register", post(handlers_auth::register))
        .route("/auth/login", post(handlers_auth::login))
        .route("/auth/refresh", post(handlers_auth::refresh))
        .route("/auth/logout", post(handlers_auth::logout))
        .route("/me", get(handlers_auth::me).delete(handlers_auth::delete_me))
        .route("/me/profile", patch(handlers_auth::update_profile))
        .route("/me/stats", get(handlers_auth::my_stats))
        .route("/users/:id", get(handlers_auth::public_profile))
        .route("/me/inventory", get(handlers_inventory::my_inventory).post(handlers_inventory::purchase))
        .route("/me/loadout", get(handlers_inventory::get_loadout).put(handlers_inventory::put_loadout))
        .route("/rooms", get(handlers_rooms::list_rooms).post(handlers_rooms::create_room))
        .route("/rooms/join", post(handlers_rooms::join_room))
        .route("/rooms/:code", get(handlers_rooms::get_room))
        .route("/rooms/:code/ready", post(handlers_rooms::set_ready))
        .route("/rooms/:code/leave", post(handlers_rooms::leave_room))
        .route("/rooms/:code/start", post(handlers_rooms::start_room))
        .route("/rooms/:code/shots", post(handlers_rooms::shoot_rest))
        .route("/matchmaking", post(handlers_rooms::matchmaking))
        .route("/matches", get(handlers_social::match_history))
        .route("/matches/:id", get(handlers_social::get_match))
        .route("/leaderboard", get(handlers_social::leaderboard))
        .route("/friends", get(handlers_social::list_friends).post(handlers_social::add_friend))
        .route("/friends/:id/accept", post(handlers_social::accept_friend))
        .route("/friends/:id", delete(handlers_social::remove_friend))
        .route("/notifications", get(handlers_social::list_notifications))
        .route("/notifications/:id/read", post(handlers_social::mark_notification_read))
        .route("/achievements", get(handlers_social::list_achievements))
        .route("/achievements/:key/claim", post(handlers_social::claim_achievement))
        .route("/challenges", get(handlers_social::list_challenges))
        // also expose as /challenges/today alias semantics via same handler
        .route("/challenges/today", get(handlers_social::list_challenges))
        .route("/challenges/:key/claim", post(handlers_social::claim_challenge))
        .route("/health", get(health))
        .route("/ws", get(handlers_ws::ws_handler));

    Router::new()
        .route("/health", get(health))
        .route("/openapi.json", get(openapi::openapi_json))
        .route("/api/v1/openapi.json", get(openapi::openapi_json))
        .nest("/api/v1", api)
        .layer(middleware::from_fn_with_state(state.clone(), rate_limit))
        .layer(
            CorsLayer::new()
                .allow_origin(Any)
                .allow_methods([Method::GET, Method::POST, Method::PUT, Method::PATCH, Method::DELETE, Method::OPTIONS])
                .allow_headers(Any),
        )
        .with_state(state)
}

#[tokio::main]
async fn main() -> anyhow::Result<()> {
    tracing_subscriber::fmt()
        .with_env_filter(
            tracing_subscriber::EnvFilter::try_from_default_env()
                .unwrap_or_else(|_| tracing_subscriber::EnvFilter::new("info")),
        )
        .init();

    let database_url = std::env::var("DATABASE_URL")
        .unwrap_or_else(|_| "postgres://photon:photon@localhost:15432/photon".to_string());
    let redis_url = std::env::var("REDIS_URL")
        .unwrap_or_else(|_| "redis://localhost:16379".to_string());
    let jwt_secret = std::env::var("JWT_SECRET")
        .unwrap_or_else(|_| "dev-only-change-me-in-production-photon-secret".to_string());
    if jwt_secret.contains("dev-only") {
        tracing::warn!("JWT_SECRET is the dev default — set a strong secret in production");
    }
    let bind = std::env::var("BIND_ADDR")
        .unwrap_or_else(|_| {
            let port = std::env::var("PORT").unwrap_or_else(|_| "8080".into());
            format!("0.0.0.0:{port}")
        });

    let pool = db::make_pool(&database_url).await?;
    // Verify connectivity with retries (compose db may still be warming up).
    let mut ready = false;
    for attempt in 0..15 {
        match pool.get().await {
            Ok(c) => {
                if c.query_one("SELECT 1", &[]).await.is_ok() {
                    // simple_query via query_one with no params may need care; SELECT 1 works.
                    ready = true;
                    break;
                }
            }
            Err(e) => tracing::warn!("db not ready (attempt {}): {e}", attempt + 1),
        }
        tokio::time::sleep(Duration::from_secs(2)).await;
    }
    if !ready {
        anyhow::bail!("could not connect to PostgreSQL at startup (DATABASE_URL set? db up?)");
    }
    db::run_migrations(&pool).await?;

    // Redis is optional cache/presence: never fail startup if it is down.
    let redis_client = match redis::Client::open(redis_url.as_str()) {
        Ok(c) => {
            let ok = tokio::time::timeout(Duration::from_secs(3), async {
                let mut conn = c.get_multiplexed_async_connection().await.ok()?;
                redis::cmd("PING").query_async::<String>(&mut conn).await.ok()
            })
            .await;
            match ok {
                Ok(Some(_)) => {
                    tracing::info!("redis connected");
                    Some(c)
                }
                _ => {
                    tracing::warn!("redis unavailable at startup; continuing without cache (Postgres is source of truth)");
                    Some(c)
                }
            }
        }
        Err(e) => {
            tracing::warn!("redis client open failed ({e}); continuing without redis");
            None
        }
    };

    let state = AppState::new(pool, redis_client, jwt_secret);
    let app = app_router(state);
    let listener = tokio::net::TcpListener::bind(&bind).await?;
    tracing::info!("photon-backend listening on {bind}");
    axum::serve(listener, app).await?;
    Ok(())
}
