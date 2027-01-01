-- Project Photon schema (001). Idempotent: applied on every startup.
CREATE EXTENSION IF NOT EXISTS pgcrypto;

CREATE TABLE IF NOT EXISTS users (
    id            UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    username      TEXT NOT NULL UNIQUE,
    display_name  TEXT NOT NULL,
    email         TEXT UNIQUE,
    password_hash TEXT,
    device_id     TEXT UNIQUE,
    is_guest      BOOLEAN NOT NULL DEFAULT FALSE,
    xp            INTEGER NOT NULL DEFAULT 0,
    level         INTEGER NOT NULL DEFAULT 1,
    credits       INTEGER NOT NULL DEFAULT 100,
    wins          INTEGER NOT NULL DEFAULT 0,
    losses        INTEGER NOT NULL DEFAULT 0,
    kills         INTEGER NOT NULL DEFAULT 0,
    deaths        INTEGER NOT NULL DEFAULT 0,
    shots_fired   INTEGER NOT NULL DEFAULT 0,
    shots_hit     INTEGER NOT NULL DEFAULT 0,
    created_at    TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at    TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS idx_users_xp ON users (xp DESC);
CREATE INDEX IF NOT EXISTS idx_users_wins ON users (wins DESC);
CREATE INDEX IF NOT EXISTS idx_users_kills ON users (kills DESC);

CREATE TABLE IF NOT EXISTS refresh_tokens (
    id         UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id    UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    token_hash TEXT NOT NULL UNIQUE,
    expires_at TIMESTAMPTZ NOT NULL,
    revoked    BOOLEAN NOT NULL DEFAULT FALSE,
    created_at TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS idx_refresh_user ON refresh_tokens (user_id);
CREATE INDEX IF NOT EXISTS idx_refresh_hash ON refresh_tokens (token_hash);

CREATE TABLE IF NOT EXISTS player_inventory (
    id        UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id   UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    item_key  TEXT NOT NULL,
    item_type TEXT NOT NULL DEFAULT 'blaster',
    equipped  BOOLEAN NOT NULL DEFAULT FALSE,
    owned_at  TIMESTAMPTZ NOT NULL DEFAULT now(),
    UNIQUE (user_id, item_key)
);
CREATE INDEX IF NOT EXISTS idx_inventory_user ON player_inventory (user_id);

CREATE TABLE IF NOT EXISTS loadouts (
    id            UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id       UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    slot          INTEGER NOT NULL DEFAULT 1,
    name          TEXT NOT NULL DEFAULT 'Primary',
    primary_item  TEXT NOT NULL DEFAULT 'blaster_basic',
    secondary_item TEXT NOT NULL DEFAULT 'blaster_sidearm',
    color_hex     TEXT NOT NULL DEFAULT '#22d3ee',
    updated_at    TIMESTAMPTZ NOT NULL DEFAULT now(),
    UNIQUE (user_id, slot)
);

CREATE TABLE IF NOT EXISTS rooms (
    id               UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    code             TEXT NOT NULL UNIQUE CHECK (char_length(code) = 4),
    host_id          UUID NOT NULL REFERENCES users(id),
    mode             TEXT NOT NULL CHECK (mode IN ('FreeForAll','Teams')),
    status           TEXT NOT NULL DEFAULT 'Waiting'
                     CHECK (status IN ('Waiting','Countdown','InProgress','Finished','Cancelled')),
    max_players      INTEGER NOT NULL,
    countdown_ends_at TIMESTAMPTZ,
    started_at       TIMESTAMPTZ,
    ends_at          TIMESTAMPTZ,
    created_at       TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS idx_rooms_status ON rooms (status);
CREATE INDEX IF NOT EXISTS idx_rooms_code ON rooms (code);

CREATE TABLE IF NOT EXISTS room_members (
    room_id   UUID NOT NULL REFERENCES rooms(id) ON DELETE CASCADE,
    user_id   UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    team      INTEGER NOT NULL DEFAULT 0,
    ready     BOOLEAN NOT NULL DEFAULT FALSE,
    joined_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    PRIMARY KEY (room_id, user_id)
);
CREATE INDEX IF NOT EXISTS idx_room_members_user ON room_members (user_id);

CREATE TABLE IF NOT EXISTS matches (
    id             UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    room_id        UUID NOT NULL REFERENCES rooms(id) ON DELETE CASCADE,
    mode           TEXT NOT NULL,
    status         TEXT NOT NULL DEFAULT 'InProgress',
    winner_user_id UUID REFERENCES users(id),
    winner_team    INTEGER,
    started_at     TIMESTAMPTZ NOT NULL DEFAULT now(),
    ended_at       TIMESTAMPTZ
);
CREATE INDEX IF NOT EXISTS idx_matches_room ON matches (room_id);

CREATE TABLE IF NOT EXISTS match_players (
    match_id UUID NOT NULL REFERENCES matches(id) ON DELETE CASCADE,
    user_id  UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    team     INTEGER NOT NULL DEFAULT 0,
    score    INTEGER NOT NULL DEFAULT 0,
    kills    INTEGER NOT NULL DEFAULT 0,
    deaths   INTEGER NOT NULL DEFAULT 0,
    hits     INTEGER NOT NULL DEFAULT 0,
    shots    INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (match_id, user_id)
);

CREATE TABLE IF NOT EXISTS shot_events (
    id            UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    room_id       UUID NOT NULL REFERENCES rooms(id) ON DELETE CASCADE,
    match_id      UUID REFERENCES matches(id) ON DELETE SET NULL,
    shooter_id    UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    target_id     UUID REFERENCES users(id) ON DELETE CASCADE,
    weapon        TEXT NOT NULL DEFAULT 'blaster_basic',
    validated     BOOLEAN NOT NULL DEFAULT FALSE,
    reject_reason TEXT,
    points        INTEGER NOT NULL DEFAULT 0,
    created_at    TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS idx_shots_room_time ON shot_events (room_id, created_at DESC);
CREATE INDEX IF NOT EXISTS idx_shots_shooter_time ON shot_events (shooter_id, created_at DESC);

CREATE TABLE IF NOT EXISTS match_rewards (
    id             UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    match_id       UUID NOT NULL REFERENCES matches(id) ON DELETE CASCADE,
    user_id        UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    xp_awarded     INTEGER NOT NULL DEFAULT 0,
    credits_awarded INTEGER NOT NULL DEFAULT 0,
    created_at     TIMESTAMPTZ NOT NULL DEFAULT now(),
    UNIQUE (match_id, user_id)
);

CREATE TABLE IF NOT EXISTS achievements (
    achievement_key TEXT PRIMARY KEY,
    name            TEXT NOT NULL,
    description     TEXT NOT NULL,
    xp_reward       INTEGER NOT NULL DEFAULT 50,
    credits_reward  INTEGER NOT NULL DEFAULT 25,
    metric          TEXT NOT NULL,
    threshold       INTEGER NOT NULL
);
INSERT INTO achievements VALUES
 ('first_win','First Win','Win your first match',50,25,'wins',1),
 ('kills_10','Rookie Striker','Score 10 hits',50,25,'kills',10),
 ('kills_100','Sharpshooter','Score 100 hits',200,100,'kills',100),
 ('xp_1000','Veteran','Reach 1000 XP',150,75,'xp',1000),
 ('matches_10','Regular','Play 10 matches (wins+losses)',100,50,'matches',10),
 ('social','Squad Up','Add a friend',30,15,'friends',1)
ON CONFLICT (achievement_key) DO NOTHING;

CREATE TABLE IF NOT EXISTS user_achievements (
    user_id         UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    achievement_key TEXT NOT NULL REFERENCES achievements(achievement_key),
    progress        INTEGER NOT NULL DEFAULT 0,
    unlocked_at     TIMESTAMPTZ,
    claimed         BOOLEAN NOT NULL DEFAULT FALSE,
    PRIMARY KEY (user_id, achievement_key)
);

CREATE TABLE IF NOT EXISTS daily_challenges (
    challenge_key TEXT PRIMARY KEY,
    title         TEXT NOT NULL,
    description   TEXT NOT NULL,
    target        INTEGER NOT NULL,
    xp_reward     INTEGER NOT NULL DEFAULT 80,
    credits_reward INTEGER NOT NULL DEFAULT 40,
    metric        TEXT NOT NULL
);
INSERT INTO daily_challenges VALUES
 ('daily_hits_5','Warm-Up','Land 5 hits today',5,80,40,'hits'),
 ('daily_hits_20','Deadeye','Land 20 hits today',20,150,80,'hits'),
 ('daily_wins_2','Champion','Win 2 matches today',2,200,100,'wins')
ON CONFLICT (challenge_key) DO NOTHING;

CREATE TABLE IF NOT EXISTS user_daily_challenges (
    user_id       UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    challenge_key TEXT NOT NULL REFERENCES daily_challenges(challenge_key),
    challenge_date DATE NOT NULL,
    progress      INTEGER NOT NULL DEFAULT 0,
    claimed       BOOLEAN NOT NULL DEFAULT FALSE,
    PRIMARY KEY (user_id, challenge_key, challenge_date)
);

CREATE TABLE IF NOT EXISTS friendships (
    user_id    UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    friend_id  UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    status     TEXT NOT NULL DEFAULT 'Pending' CHECK (status IN ('Pending','Accepted','Blocked')),
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    PRIMARY KEY (user_id, friend_id),
    CHECK (user_id <> friend_id)
);
CREATE INDEX IF NOT EXISTS idx_friends_friend ON friendships (friend_id);

CREATE TABLE IF NOT EXISTS notifications (
    id         UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id    UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    kind       TEXT NOT NULL DEFAULT 'info',
    title      TEXT NOT NULL,
    body       TEXT NOT NULL,
    payload    JSONB NOT NULL DEFAULT '{}'::jsonb,
    is_read    BOOLEAN NOT NULL DEFAULT FALSE,
    created_at TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS idx_notifications_user ON notifications (user_id, created_at DESC);

CREATE TABLE IF NOT EXISTS audit_events (
    id          BIGSERIAL PRIMARY KEY,
    actor_id    UUID,
    action      TEXT NOT NULL,
    target_type TEXT,
    target_id   TEXT,
    metadata    JSONB NOT NULL DEFAULT '{}'::jsonb,
    created_at  TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS idx_audit_actor_time ON audit_events (actor_id, created_at DESC);
