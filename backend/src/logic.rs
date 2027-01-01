//! Pure, DB-free logic: room codes, XP curve, team balancing, shot validation.
//! Unit-tested here; handlers call these so rules are identical over REST and WS.

use rand::{distributions::Alphanumeric, Rng};
use uuid::Uuid;

/// 4-letter room codes use A-Z only (no digits, per spec "4-letter").
pub fn room_code_from_bytes(bytes: [u8; 4]) -> String {
    bytes
        .iter()
        .map(|b| (b'A' + (b % 26)) as char)
        .collect()
}

pub fn generate_room_code() -> String {
    let mut rng = rand::thread_rng();
    (0..4).map(|_| (b'A' + rng.gen_range(0u8..26)) as char).collect()
}

/// Random suffix helper for guest usernames.
pub fn random_suffix(n: usize) -> String {
    rand::thread_rng()
        .sample_iter(&Alphanumeric)
        .take(n)
        .map(|c| (c as char).to_ascii_lowercase())
        .collect()
}

pub fn is_valid_room_code(code: &str) -> bool {
    code.len() == 4 && code.chars().all(|c| c.is_ascii_uppercase())
}

pub fn normalize_room_code(code: &str) -> String {
    code.trim().to_ascii_uppercase()
}

/// XP curve: level = 1 + floor(sqrt(xp / 100)).
/// 0->1, 100->2, 400->3, 900->4, 1600->5 ...
pub fn level_from_xp(xp: i32) -> i32 {
    if xp <= 0 {
        return 1;
    }
    1 + ((xp as f64 / 100.0).sqrt() as i32)
}

/// Minimum cumulative XP required to reach `level` (level>=1).
pub fn xp_for_level(level: i32) -> i32 {
    if level <= 1 {
        0
    } else {
        100 * (level - 1) * (level - 1)
    }
}

pub fn xp_progress(xp: i32) -> (i32, i32, i32) {
    // (level, xp_into_level, xp_needed_for_next_from_level_start)
    let level = level_from_xp(xp);
    let base = xp_for_level(level);
    let next = xp_for_level(level + 1) - base;
    (level, xp - base, next)
}

/// Pick the smaller team; ties go to team 0. Pure & deterministic.
pub fn pick_team(team0_count: i64, team1_count: i64) -> i32 {
    if team1_count < team0_count {
        1
    } else {
        0
    }
}

pub fn max_players(mode: &str) -> Option<i32> {
    match mode {
        "FreeForAll" => Some(4),
        "Teams" => Some(6),
        _ => None,
    }
}

pub fn valid_username(u: &str) -> bool {
    (3..=24).contains(&u.len())
        && u.chars()
            .all(|c| c.is_ascii_alphanumeric() || c == '_' || c == '-')
}

pub fn valid_email(e: &str) -> bool {
    // Deliberately small check: one '@', a dot after it, no spaces.
    if e.contains(' ') || e.len() > 254 {
        return false;
    }
    let mut parts = e.split('@');
    match (parts.next(), parts.next(), parts.next()) {
        (Some(local), Some(domain), None) => {
            !local.is_empty() && domain.contains('.') && !domain.starts_with('.')
        }
        _ => false,
    }
}

pub fn valid_password(p: &str) -> bool {
    (8..=128).contains(&p.len())
}

#[derive(Debug, Clone, PartialEq)]
pub enum ShotDecision {
    Accept { points: i32 },
    Reject { reason: String },
}

#[derive(Debug, Clone)]
pub struct ShotContext {
    pub mode: String, // FreeForAll | Teams
    pub room_status: String,
    pub shooter_is_member: bool,
    pub target_is_member: bool,
    pub target_id: Option<Uuid>,
    pub shooter_id: Uuid,
    pub shooter_team: i32,
    pub target_team: i32,
    pub ms_since_last_shot: Option<i64>, // None => first shot of match
    pub started: bool,
    pub ended: bool,
}

pub const SHOT_POINTS: i32 = 100;
pub const MIN_SHOT_INTERVAL_MS: i64 = 250;

/// Server-side shot validation. Client-reported scores are never trusted;
/// points are awarded only on `Accept`.
pub fn validate_shot(ctx: &ShotContext) -> ShotDecision {
    let reject = |r: &str| ShotDecision::Reject {
        reason: r.to_string(),
    };
    if !ctx.shooter_is_member {
        return reject("shooter_not_in_room");
    }
    if !ctx.target_is_member {
        return reject("target_not_in_room");
    }
    if let Some(tid) = ctx.target_id {
        if tid == ctx.shooter_id {
            return reject("cannot_shoot_self");
        }
    } else {
        return reject("missing_target");
    }
    if ctx.room_status != "InProgress" || !ctx.started || ctx.ended {
        return reject("match_not_in_progress");
    }
    if let Some(ms) = ctx.ms_since_last_shot {
        if ms < MIN_SHOT_INTERVAL_MS {
            return reject("rate_limited");
        }
    }
    if ctx.mode == "Teams" && ctx.shooter_team == ctx.target_team {
        return reject("friendly_fire");
    }
    ShotDecision::Accept {
        points: SHOT_POINTS,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn room_code_deterministic() {
        assert_eq!(room_code_from_bytes([0, 1, 2, 25]), "ABCZ");
        assert_eq!(room_code_from_bytes([26, 27, 52, 255]), "ABAV"); // 255%26=21 -> V
    }

    #[test]
    fn room_code_generation_charset_and_length() {
        for _ in 0..200 {
            let c = generate_room_code();
            assert_eq!(c.len(), 4);
            assert!(is_valid_room_code(&c), "bad code {c}");
        }
    }

    #[test]
    fn room_code_validation() {
        assert!(is_valid_room_code("ABCD"));
        assert!(!is_valid_room_code("ABC"));
        assert!(!is_valid_room_code("ABCDE"));
        assert!(!is_valid_room_code("AB1D"));
        assert!(!is_valid_room_code("abcd"));
        assert_eq!(normalize_room_code(" abcd "), "ABCD");
        assert!(is_valid_room_code(&normalize_room_code("abcd")));
    }

    #[test]
    fn xp_curve_table() {
        assert_eq!(level_from_xp(0), 1);
        assert_eq!(level_from_xp(99), 1);
        assert_eq!(level_from_xp(100), 2);
        assert_eq!(level_from_xp(399), 2);
        assert_eq!(level_from_xp(400), 3);
        assert_eq!(level_from_xp(900), 4);
        assert_eq!(level_from_xp(1600), 5);
        assert_eq!(level_from_xp(-50), 1);
        assert_eq!(xp_for_level(1), 0);
        assert_eq!(xp_for_level(2), 100);
        assert_eq!(xp_for_level(3), 400);
        assert_eq!(xp_for_level(4), 900);
    }

    #[test]
    fn xp_progress_consistent() {
        assert_eq!(xp_progress(0), (1, 0, 100));
        assert_eq!(xp_progress(100), (2, 0, 300));
        assert_eq!(xp_progress(250), (2, 150, 300));
    }

    #[test]
    fn team_balancing_picks_smaller() {
        assert_eq!(pick_team(0, 0), 0);
        assert_eq!(pick_team(1, 0), 1);
        assert_eq!(pick_team(0, 1), 0);
        assert_eq!(pick_team(3, 1), 1);
        assert_eq!(pick_team(2, 2), 0);
    }

    #[test]
    fn capacity_rules() {
        assert_eq!(max_players("FreeForAll"), Some(4));
        assert_eq!(max_players("Teams"), Some(6));
        assert_eq!(max_players("BattleRoyale"), None);
    }

    fn base_ctx() -> ShotContext {
        ShotContext {
            mode: "FreeForAll".into(),
            room_status: "InProgress".into(),
            shooter_is_member: true,
            target_is_member: true,
            target_id: Some(Uuid::new_v4()),
            shooter_id: Uuid::new_v4(),
            shooter_team: 0,
            target_team: 0,
            ms_since_last_shot: Some(1000),
            started: true,
            ended: false,
        }
    }

    #[test]
    fn shot_valid_ffa() {
        // target != shooter by construction in base_ctx (different uuids)
        assert_eq!(
            validate_shot(&base_ctx()),
            ShotDecision::Accept { points: 100 }
        );
    }

    #[test]
    fn shot_rejects_self_and_missing_target() {
        let mut c = base_ctx();
        c.target_id = Some(c.shooter_id);
        assert!(matches!(validate_shot(&c), ShotDecision::Reject { .. }));
        let mut c2 = base_ctx();
        c2.target_id = None;
        assert!(matches!(validate_shot(&c2), ShotDecision::Reject { .. }));
    }

    #[test]
    fn shot_rejects_when_not_member() {
        let mut c = base_ctx();
        c.shooter_is_member = false;
        assert!(matches!(validate_shot(&c), ShotDecision::Reject { .. }));
        let mut c = base_ctx();
        c.target_is_member = false;
        assert!(matches!(validate_shot(&c), ShotDecision::Reject { .. }));
    }

    #[test]
    fn shot_rejects_outside_match_window() {
        for (status, started, ended) in [
            ("Waiting", false, false),
            ("Countdown", true, false),
            ("Finished", true, true),
            ("InProgress", false, false),
            ("InProgress", true, true),
        ] {
            let mut c = base_ctx();
            c.room_status = status.into();
            c.started = started;
            c.ended = ended;
            assert!(
                matches!(validate_shot(&c), ShotDecision::Reject { .. }),
                "{status} {started} {ended}"
            );
        }
    }

    #[test]
    fn shot_rate_limit() {
        let mut c = base_ctx();
        c.ms_since_last_shot = Some(249);
        assert_eq!(
            validate_shot(&c),
            ShotDecision::Reject {
                reason: "rate_limited".into()
            }
        );
        let mut c = base_ctx();
        c.ms_since_last_shot = Some(250);
        assert!(matches!(validate_shot(&c), ShotDecision::Accept { .. }));
        let mut c = base_ctx();
        c.ms_since_last_shot = None;
        assert!(matches!(validate_shot(&c), ShotDecision::Accept { .. }));
    }

    #[test]
    fn shot_friendly_fire_only_in_teams() {
        let mut c = base_ctx();
        c.mode = "Teams".into();
        c.shooter_team = 1;
        c.target_team = 1;
        assert_eq!(
            validate_shot(&c),
            ShotDecision::Reject {
                reason: "friendly_fire".into()
            }
        );
        let mut c = base_ctx();
        c.mode = "Teams".into();
        c.shooter_team = 0;
        c.target_team = 1;
        assert!(matches!(validate_shot(&c), ShotDecision::Accept { .. }));
        // FFA same-team-field is irrelevant
        let mut c = base_ctx();
        c.mode = "FreeForAll".into();
        c.shooter_team = 0;
        c.target_team = 0;
        assert!(matches!(validate_shot(&c), ShotDecision::Accept { .. }));
    }

    #[test]
    fn input_validation() {
        assert!(valid_username("player_1"));
        assert!(!valid_username("ab"));
        assert!(!valid_username("bad name!"));
        assert!(valid_email("a@b.co"));
        assert!(!valid_email("a@b"));
        assert!(!valid_email("a b@c.co"));
        assert!(!valid_password("short"));
        assert!(valid_password("longenough1"));
    }
}
