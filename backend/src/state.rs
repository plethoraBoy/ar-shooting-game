use deadpool_postgres::Pool;
use std::collections::HashMap;
use std::sync::{Arc, Mutex};
use tokio::sync::broadcast;
use uuid::Uuid;

#[derive(Clone)]
pub struct AppState {
    pub db: Pool,
    pub redis: Option<redis::Client>,
    pub jwt_secret: String,
    /// WS hub: user_id -> broadcast sender (fan-out per user; replaced on reconnect).
    pub ws_hub: Arc<Mutex<HashMap<Uuid, broadcast::Sender<serde_json::Value>>>>,
    /// In-memory shot rate tracking fallback is DB-backed; this mirrors last-shot per (room,shooter) for speed.
    pub last_shot: Arc<Mutex<HashMap<(Uuid, Uuid), std::time::Instant>>>,
    /// Fixed-window HTTP rate limiter: key -> (window_start_unix_minute, count)
    pub http_rate: Arc<Mutex<HashMap<String, (i64, u32)>>>,
}

impl AppState {
    pub fn new(db: Pool, redis: Option<redis::Client>, jwt_secret: String) -> Self {
        Self {
            db,
            redis,
            jwt_secret,
            ws_hub: Arc::new(Mutex::new(HashMap::new())),
            last_shot: Arc::new(Mutex::new(HashMap::new())),
            http_rate: Arc::new(Mutex::new(HashMap::new())),
        }
    }

    /// Push a JSON message to a connected user over WS (best-effort).
    pub fn push_to_user(&self, user_id: Uuid, payload: serde_json::Value) {
        let sender = {
            let hub = self.ws_hub.lock().unwrap();
            hub.get(&user_id).cloned()
        };
        if let Some(tx) = sender {
            let _ = tx.send(payload);
        }
    }

    pub fn register_ws(&self, user_id: Uuid) -> broadcast::Receiver<serde_json::Value> {
        let mut hub = self.ws_hub.lock().unwrap();
        let tx = hub
            .entry(user_id)
            .or_insert_with(|| broadcast::channel(256).0);
        tx.subscribe()
    }

    pub fn unregister_ws(&self, user_id: Uuid) {
        let mut hub = self.ws_hub.lock().unwrap();
        hub.remove(&user_id);
    }

    /// Returns true if allowed under `limit` per minute for `key`.
    pub fn check_http_rate(&self, key: &str, limit: u32) -> bool {
        let minute = chrono::Utc::now().timestamp() / 60;
        let mut map = self.http_rate.lock().unwrap();
        // opportunistic prune
        if map.len() > 10_000 {
            map.retain(|_, (m, _)| *m == minute);
        }
        let e = map.entry(key.to_string()).or_insert((minute, 0));
        if e.0 != minute {
            *e = (minute, 1);
            return true;
        }
        e.1 += 1;
        e.1 <= limit
    }
}
