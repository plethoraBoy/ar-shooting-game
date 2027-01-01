use crate::error::{ApiError, ApiResult};
use crate::state::AppState;
use argon2::{
    password_hash::{PasswordHash, PasswordHasher, PasswordVerifier, SaltString},
    Argon2,
};
use axum::{
    extract::FromRequestParts,
    http::{request::Parts, StatusCode},
};
use chrono::{Duration, Utc};
use jsonwebtoken::{DecodingKey, EncodingKey, Header, Validation};
use rand::Rng;
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use uuid::Uuid;

#[derive(Debug, Serialize, Deserialize, Clone)]
pub struct Claims {
    pub sub: String,
    pub username: String,
    pub is_guest: bool,
    pub exp: i64,
    pub iat: i64,
    pub typ: String, // "access" | "refresh"
    #[serde(default)]
    pub jti: String,
}

pub fn hash_password(plain: &str) -> ApiResult<String> {
    let salt = SaltString::generate(&mut rand::thread_rng());
    Argon2::default()
        .hash_password(plain.as_bytes(), &salt)
        .map(|h| h.to_string())
        .map_err(|_| ApiError::internal("password hashing failed"))
}

pub fn verify_password(plain: &str, stored: &str) -> bool {
    if let Ok(parsed) = PasswordHash::new(stored) {
        Argon2::default()
            .verify_password(plain.as_bytes(), &parsed)
            .is_ok()
    } else {
        false
    }
}

pub fn hash_token(token: &str) -> String {
    hex::encode(Sha256::digest(token.as_bytes()))
}

fn issue_token(
    secret: &str,
    user_id: Uuid,
    username: &str,
    is_guest: bool,
    typ: &str,
    ttl_days: i64,
) -> ApiResult<String> {
    let now = Utc::now();
    let claims = Claims {
        sub: user_id.to_string(),
        username: username.to_string(),
        is_guest,
        exp: (now + Duration::days(ttl_days)).timestamp(),
        iat: now.timestamp(),
        typ: typ.to_string(),
        jti: Uuid::new_v4().to_string(),
    };
    jsonwebtoken::encode(
        &Header::default(),
        &claims,
        &EncodingKey::from_secret(secret.as_bytes()),
    )
    .map_err(|_| ApiError::internal("token issue failed"))
}

pub fn issue_access(state: &AppState, user_id: Uuid, username: &str, is_guest: bool) -> ApiResult<String> {
    let now = Utc::now();
    let claims = Claims {
        sub: user_id.to_string(),
        username: username.to_string(),
        is_guest,
        exp: (now + Duration::hours(2)).timestamp(),
        iat: now.timestamp(),
        typ: "access".into(),
        jti: Uuid::new_v4().to_string(),
    };
    jsonwebtoken::encode(
        &Header::default(),
        &claims,
        &EncodingKey::from_secret(state.jwt_secret.as_bytes()),
    )
    .map_err(|_| ApiError::internal("token issue failed"))
}

pub fn issue_refresh(state: &AppState, user_id: Uuid, username: &str, is_guest: bool) -> ApiResult<String> {
    issue_token(&state.jwt_secret, user_id, username, is_guest, "refresh", 30)
}

pub fn verify_token(secret: &str, token: &str, expected_typ: &str) -> ApiResult<Claims> {
    let mut v = Validation::default();
    v.validate_exp = true;
    let data = jsonwebtoken::decode::<Claims>(
        token,
        &DecodingKey::from_secret(secret.as_bytes()),
        &v,
    )
    .map_err(|_| ApiError::unauthorized("invalid or expired token"))?;
    if data.claims.typ != expected_typ {
        return Err(ApiError::unauthorized("wrong token type"));
    }
    Ok(data.claims)
}

/// Authenticated user extracted from `Authorization: Bearer <access-jwt>`.
pub struct AuthUser(pub Uuid);

#[axum::async_trait]
impl FromRequestParts<AppState> for AuthUser {
    type Rejection = ApiError;

    async fn from_request_parts(
        parts: &mut Parts,
        state: &AppState,
    ) -> Result<Self, Self::Rejection> {
        // WS connections may pass ?token=
        let header = parts
            .headers
            .get(axum::http::header::AUTHORIZATION)
            .and_then(|v| v.to_str().ok())
            .map(|s| s.to_string());
        let token = match header {
            Some(h) if h.starts_with("Bearer ") => h[7..].to_string(),
            _ => {
                // query-string fallback (for WS handshake)
                let q = parts.uri.query().unwrap_or("");
                let mut found = None;
                for pair in q.split('&') {
                    if let Some(v) = pair.strip_prefix("token=") {
                        found = Some(percent_decode(v));
                    }
                }
                match found {
                    Some(t) => t,
                    None => {
                        return Err(ApiError::unauthorized(
                            "missing Authorization Bearer token",
                        ))
                    }
                }
            }
        };
        let claims = verify_token(&state.jwt_secret, &token, "access")?;
        let id = Uuid::parse_str(&claims.sub)
            .map_err(|_| ApiError::unauthorized("bad token subject"))?;
        Ok(AuthUser(id))
    }
}

fn percent_decode(s: &str) -> String {
    let bytes = s.as_bytes();
    let mut out = Vec::with_capacity(bytes.len());
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'%' && i + 2 < bytes.len() {
            let hex = std::str::from_utf8(&bytes[i + 1..i + 3]).unwrap_or("");
            if let Ok(v) = u8::from_str_radix(hex, 16) {
                out.push(v);
                i += 3;
                continue;
            }
        }
        out.push(if bytes[i] == b'+' { b' ' } else { bytes[i] });
        i += 1;
    }
    String::from_utf8_lossy(&out).to_string()
}

pub fn random_password() -> String {
    rand::thread_rng()
        .sample_iter(&rand::distributions::Alphanumeric)
        .take(24)
        .map(|c| c as char)
        .collect()
}

#[allow(dead_code)]
fn _status() -> StatusCode {
    StatusCode::OK
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn password_hash_roundtrip() {
        let h = hash_password("correct horse battery").unwrap();
        assert!(verify_password("correct horse battery", &h));
        assert!(!verify_password("wrong password", &h));
    }

    #[test]
    fn token_hash_stable() {
        assert_eq!(hash_token("abc"), hash_token("abc"));
        assert_ne!(hash_token("abc"), hash_token("abd"));
        assert_eq!(hash_token("abc").len(), 64);
    }

    #[test]
    fn jwt_roundtrip_and_type_check() {
        let secret = "test-secret-for-unit-tests-only";
        let uid = Uuid::new_v4();
        // access via low-level issue
        let now = Utc::now();
        let claims = Claims {
            sub: uid.to_string(),
            username: "p1".into(),
            is_guest: false,
            exp: (now + Duration::hours(1)).timestamp(),
            iat: now.timestamp(),
            typ: "access".into(),
            jti: Uuid::new_v4().to_string(),
        };
        let tok = jsonwebtoken::encode(
            &Header::default(),
            &claims,
            &EncodingKey::from_secret(secret.as_bytes()),
        )
        .unwrap();
        let decoded = verify_token(secret, &tok, "access").unwrap();
        assert_eq!(decoded.sub, uid.to_string());
        assert!(verify_token(secret, &tok, "refresh").is_err());
        assert!(verify_token("other-secret", &tok, "access").is_err());
    }

    #[test]
    fn successive_tokens_are_unique_even_same_second() {
        let a = issue_token("s3cret", Uuid::new_v4(), "p1", false, "refresh", 30).unwrap();
        let b = issue_token("s3cret", Uuid::parse_str(&verify_token("s3cret", &a, "refresh").unwrap().sub).unwrap(), "p1", false, "refresh", 30).unwrap();
        // Different users above aside, jti must make identical-claim tokens differ:
        let uid = Uuid::new_v4();
        let x = issue_token("s3cret", uid, "p1", false, "refresh", 30).unwrap();
        let y = issue_token("s3cret", uid, "p1", false, "refresh", 30).unwrap();
        assert_ne!(x, y);
        assert_ne!(a, b);
        assert_ne!(hash_token(&x), hash_token(&y));
    }
}
