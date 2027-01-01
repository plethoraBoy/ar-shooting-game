# Project Photon — Rust Backend

Original AR laser-tag game backend for **Project Photon** (UE5.9 mobile client lives in `../Photon/`).
One Axum binary: auth, profiles/stats, inventory + loadouts (Postgres-persisted), rooms & matchmaking,
server-validated multiplayer shots over REST + WebSockets, XP/levels, match rewards, achievements,
daily challenges, leaderboards, friends, notifications (inbox + WS push), match history, audit log.

## Quick start (Docker — recommended)

```powershell
cd backend
docker compose up -d --build
curl http://localhost:18080/health
```

Compose project name is `photon`. Host ports avoid other projects on this machine:

| Service  | Container       | Host port | Inside compose      |
|----------|-----------------|-----------|---------------------|
| Postgres | `photon-postgres` | 15432   | `postgres:5432`     |
| Redis    | `photon-redis`    | 16379   | `redis:6379`        |
| API      | `photon-api`      | 18080     | `api:8080`          |

Migrations in `migrations/*.sql` (lexical order, idempotent) are applied automatically on every API startup.
Redis is used for presence + a 15 s leaderboard cache only; **Postgres is the source of truth** and the API
still starts if Redis is briefly unavailable.

Smoke test the whole flow (register ×2 → room → join → ready → start → countdown → validated shot →
rate-limited shot → inventory/loadout/stats/leaderboard/achievements/challenges/friends/notifications):

```powershell
./smoke_test.ps1
```

## Quick start (local cargo)

Requires PostgreSQL + Redis reachable (e.g. only the compose data services):

```powershell
docker compose up -d postgres redis
$env:DATABASE_URL="postgres://photon:photon@localhost:15432/photon"
$env:REDIS_URL="redis://localhost:16379"
$env:JWT_SECRET="change-me"
cargo run --release        # or: cargo test
```

`.env.example` lists all variables. The binary itself reads env vars directly (no dotenv parsing).

## Tests

```powershell
cargo test
```

Unit tests (no DB needed) cover: room-code generation/validation, the XP curve, team balancing,
shot validation (membership, match window, self-shot, friendly fire, 250 ms rate limit),
input validation, Argon2 password hashing, JWT issue/verify round-trips, the shop catalog, and
OpenAPI document validity.

## API summary (`/api/v1`, errors are `{"code": "...", "message": "..."}`)

Full, real OpenAPI 3 document: `GET /openapi.json` (also `/api/v1/openapi.json`).

- Auth: `POST /auth/guest` (optional `device_id` ⇒ same guest account), `POST /auth/register`,
  `POST /auth/login`, `POST /auth/refresh` (rotating, hashed at rest), `POST /auth/logout`
- Me: `GET/DELETE /me`, `PATCH /me/profile`, `GET /me/stats`, `GET /users/{id}`
- Inventory/loadouts: `GET/POST /me/inventory`, `GET/PUT /me/loadout` (items must be owned)
- Rooms: `POST /rooms` (FreeForAll ≤4 / Teams ≤6, 4-letter code), `POST /rooms/join {code}`,
  `GET /rooms`, `GET /rooms/{code}`, `POST /rooms/{code}/ready|leave|start`
  (host-only start; requires everyone ready; 3 s Countdown → 3 min InProgress, transitioned lazily)
- Matchmaking: `POST /matchmaking {mode}` — joins oldest open room of that mode, else creates one
- Shots: `POST /rooms/{code}/shots {target_id, weapon?}` and WS `shot` messages.
  The server validates membership, match window, self-targets, Teams friendly fire and a 250 ms
  per-shooter rate limit, then computes score itself (100 pts/hit, +10 XP/hit). Rejected shots
  return `validated:false` with a reason; client-reported scores are never accepted.
- Matches: `GET /matches`, `GET /matches/{id}` — expired matches are finished exactly once:
  winner computed from server scores, XP/credits rewards granted once per player.
- Social/meta: `GET /leaderboard?metric=xp|wins|kills|level`, friends
  (`GET/POST /friends`, `POST /friends/{id}/accept`, `DELETE /friends/{id}`),
  notifications inbox (`GET /notifications`, `POST /notifications/{id}/read`),
  achievements (`GET /achievements`, `POST /achievements/{key}/claim`),
  daily challenges (`GET /challenges`, `POST /challenges/{key}/claim`)
- WebSocket: `GET /ws?token=<access JWT>` — JSON messages `ping`, `presence`,
  `ready {room_code, ready}`, `shot {room_code, target_id, weapon}`; server pushes
  `pong`, `presence`, `room_update`, `shot_result`, `shot_hit`, `notification`, `error`.
- Ops: `GET /health`, `GET /openapi.json`; fixed-window rate limiting on all routes
  (tighter bucket for `/auth/*`); `audit_events` rows written for register/login/logout,
  profile/inventory/loadout changes, room create/join/start, match finish, claims, account deletion.

XP curve: `level = 1 + floor(sqrt(xp/100))` (0→1, 100→2, 400→3, 900→4 …).

## Layout

```
Cargo.toml  Dockerfile  docker-compose.yml  .env.example  smoke_test.ps1
migrations/001_init.sql
src/main.rs          router, health, rate-limit middleware, startup (migrations, redis)
src/logic.rs         pure rules + unit tests (room codes, XP, shot validation, teams)
src/auth.rs          Argon2, JWT access/refresh, AuthUser extractor
src/db.rs            pool, migration runner, audit/notify/XP/achievement helpers
src/handlers_*.rs    auth/profile, inventory/loadouts, rooms/shots, social, WebSocket
src/openapi.rs       hand-written OpenAPI document served at /openapi.json
src/{state,error,helpers,models}.rs
```

## Evidence (real outputs from this machine, 2027-01-01)

`cargo test` (in `backend/`):

```
running 20 tests
test logic::tests::room_code_generation_charset_and_length ... ok
test logic::tests::xp_curve_table ... ok
test logic::tests::shot_rate_limit ... ok
test logic::tests::shot_friendly_fire_only_in_teams ... ok
test logic::tests::shot_rejects_outside_match_window ... ok
test auth::tests::password_hash_roundtrip ... ok
test auth::tests::successive_tokens_are_unique_even_same_second ... ok
test openapi::tests::spec_is_valid_and_covers_core_paths ... ok
test result: ok. 20 passed; 0 failed; 0 ignored; 0 measured; 0 filtered out; finished in 1.09s
```

`docker compose up -d --build` then `curl http://localhost:18080/health`:

```
api      Up (healthy) 0.0.0.0:18080->8080/tcp
postgres Up (healthy) 0.0.0.0:15432->5432/tcp
redis    Up (healthy) 0.0.0.0:16379->6379/tcp
{"ok":true,"service":"photon-backend","status":"healthy","version":"1.0.0"}
```

OpenAPI path count (`GET /openapi.json` parsed): `openapi 3.0.3 paths 34`.

`./smoke_test.ps1` — exit code 0, ends with `SMOKE_OK` (tokens omitted):

```
room_code=KOXM host=77fb3bab-1ece-4168-9b87-ee5e7ecd4ab1
status=InProgress
{"points":100,"reason":null,...,"shooter_score":100,...,"type":"shot_result","validated":true}
{"points":0,"reason":"rate_limited",...,"shooter_score":100,...,"validated":false}
friend_accept_status=Accepted
refresh_rotated_new_access_present=True
guest_same_user=True guest_id=e00ab1c1-97b2-4074-8718-4186b6756a42
matchmaking_mode=Teams code=IGLF matched=False
SMOKE_OK
```

Smoke also exercised `/me`, inventory starter items, loadout PUT, stats
(`xp:10, kills:1, shots_hit:1` after one validated hit), leaderboard,
achievements, daily challenges (hit progress incremented), friends list and
notifications inbox.

WebSocket check (Node 24 built-in client, `ws://localhost:18080/api/v1/ws?token=...`):

```
WS open
WS<<< {"message":"connected","type":"ready",...}
WS<<< {"type":"pong"}
WS<<< {"rooms":[],"type":"presence",...}
WS<<< {"code":"not_found","message":"room not found","type":"error"}   (shot to missing room)
WS_PING_OK
```

Two bugs were found by the first smoke runs and fixed before the final pass:
friendship reciprocal inserts used `ON CONFLICT DO UPDATE` without an
inference target (invalid in Postgres), and JWTs carried no `jti`, so tokens
minted in the same second collided on the refresh-token hash. Both regression
paths are covered by the final smoke above.

## Known limitations

- Matchmaking is "join oldest open room or create" rather than a timed Redis queue with skill rating.
- Countdown→InProgress and match expiry are applied lazily on room/shot access (no background sweeper);
  an abandoned expired room finishes the next time anyone fetches it or shoots in it.
- Match length is a fixed 3 minutes; there is no overtime/sudden-death and no reconnect grace period for WS drops.
- Presence/leaderboard caching in Redis is best-effort; there is no Redis-backed room store (Postgres-only, by design).
- The shop catalog is a small hard-coded list in `handlers_inventory.rs`; item stats/effects for exotic
  blasters are a client concern — the server validates ownership and shot cadence, not per-weapon damage.
- JWT secret defaults to a clearly-labelled dev value if `JWT_SECRET` is unset; set a real secret in production.
- Rate limiting is in-process fixed-window (per API instance), suitable for a single instance.
