# ARCHITECTURE — Project Photon

## 1. Overview
```
┌──────────────────────────── Android / Win64 client (UE 5.9, C++ + UMG) ───────────────────────────┐
│ PhotonGameInstance (save profile, backend client)                                                  │
│   ├─ UPhotonSaveGame (local persistence: profile, loadout, inventory, stats, dailies, settings)  │
│   ├─ UPhotonBackendClient (HTTP/JSON: auth, rooms, shots, results, leaderboard, friends, ...)     │
│ APhotonGameMode (match director: lobby/countdown/play/results, waves, scoring, validation)        │
│   ├─ APhotonARPawn (camera + AR session start + fallback look)                                    │
│   │    └─ APhotonBlaster (modular mesh slots, pooled beam/flash/impact FX, recoil)                │
│   ├─ APhotonDrone ×N (Solo enemies: AI hover/attack, health/shield, death FX)                     │
│   └─ UPhotonRootWidget (all 14 UMG screens in C++)                                                │
│ APhotonPlayerController (Enhanced Input actions created in code; FIRE/pause/look)                 │
└───────────────────────────────────┬───────────────────────────────────────────────────────────────┘
                                     │ HTTPS/JSON (dev: http://127.0.0.1:18080)
┌────────────────────────────────────▼──────────────────────────────────────────────────────────────┐
│ Rust backend (Axum + Tokio), one binary, modules by domain                                        │
│  auth · profiles · inventory/loadouts · rooms/matchmaking · match state + shot validation ·        │
│  XP/rewards · achievements/dailies · leaderboards · friends · notifications · WS · OpenAPI         │
│         │                                      │                                                  │
│   PostgreSQL 17 (authoritative)          Redis 7 (presence, leaderboard cache, rate counters)     │
└───────────────────────────────────────────────────────────────────────────────────────────────────┘
```

## 2. Unreal module layout
`Photon/Source/Photon/`
- `PhotonTypes.h` — enums (`EPhotonMatchMode/State/DroneType`), `FPhotonLoadout`, `FPhotonLobbyPlayer`.
- `PhotonGameInstance.{h,cpp}` — save load/create, XP curve, unlock table, daily reset/claims, backend client ownership, silent guest login.
- `PhotonSaveGame.h` — all persisted fields.
- `PhotonBackendClient.{h,cpp}` — thin HTTP client; delegate `FOnBackendResponse(bool,const FString&)`; captures JWT/player/room from responses.
- `PhotonGameMode.{h,cpp}` — state machine + all gameplay rules (see GAMEPLAY_SPECIFICATION).
- `PhotonARPawn.{h,cpp}` — camera, AR session lifecycle, blaster spawn/attach, fallback look, preview pose.
- `PhotonBlaster.{h,cpp}` — modular mesh assembly, production asset loading with primitive fallback, FX.
- `PhotonDrone.{h,cpp}` — drone stats/AI/damage/death.
- `PhotonPlayerController.{h,cpp}` — code-built Enhanced Input actions/mapping context, root widget creation, pause.
- `PhotonRootWidget.{h,cpp}` — entire UI (14 panels) and all button handlers.
- `PhotonHUD.h` — thin HUD (UI owned by root widget).

### Content
- `Content/Maps/PhotonArena.umap` — clean empty level + PlayerStart; uses C++ GameMode (no BP override).
- `Content/Assets/<asset>/StaticMeshes/SM_*` — imported original GLBs (12 full + 15 modular blaster parts + 5 alt attachments), with imported material folders.
- `Content/HandheldAR/...` — copied official Handheld AR feature pack (AR session config, plane/placeable BPs) retained for reference/future use; the shipped map does not depend on its BP GameMode.

## 3. Backend layout (`backend/`)
- `main.rs` router + `/health` + rate-limit layer; `openapi.rs` hand-written OpenAPI 3.1 (`/openapi.json`, 34 paths).
- `auth.rs` Argon2 password hashing + JWT access/refresh (refresh rotation, `jti`).
- `db.rs` Postgres pool + startup migration runner + audit/notify/XP helpers.
- `logic.rs` **pure rules** (room codes, XP curve, shot validation, team balancing) with unit tests.
- `handlers_auth.rs`, `handlers_inventory.rs`, `handlers_rooms.rs`, `handlers_social.rs`, `handlers_ws.rs`.
- `migrations/001_init.sql` — users, refresh_tokens, inventory, loadouts, rooms, room_members, matches, match_players, shot_events, rewards, achievements, player_achievements, daily_challenges, player_daily, friendships, notifications, audit_events; FKs + indexes + seed catalog.
- `docker-compose.yml` — project `photon`: Postgres **15432**, Redis **16379**, API **18080** (host ports chosen to avoid the machine's existing 5433/6379 stacks).

### Key API surface (`/api/v1`)
- Auth: `POST /auth/guest`, `/auth/register`, `/auth/login`, `/auth/refresh`, `/auth/logout`
- Players: `GET /players/me`, `PUT /players/me/loadout`, inventory
- Rooms: `POST /rooms`, `POST /rooms/join`, `GET /rooms/{code}`, `POST /rooms/me/ready`, `POST /rooms/me/team`, `POST /rooms/start`, `POST /rooms/leave`
- Match: `POST /matches/shots` (validated), `POST /matches/result`, WS `/ws`
- Progression: challenges, claims, achievements, leaderboards
- Social: friends request/accept/list, notifications

### Authority model
- Client sends **shot intent** (`target_id`, `hit_confirmed`, client timestamp). Server validates: room membership, match InProgress + time window, target belongs to match, self/friendly-fire rules, **250 ms rate limit**, and computes score (100 per validated tag in the backend rules).
- Final match results are accepted but rewards are recomputed server-side from validated events where available.
- Inventory/progression are Postgres-authoritative; Redis only caches leaderboards/presence/rate counters.

## 4. Networking / spatial synchronization (AR)
Two distinct problems, deliberately separated:
1. **Game state sync** — room/members/score/events via REST polling today (2 s) + WebSocket endpoint implemented on the backend (`handlers_ws.rs`) for presence/push. The UE client currently uses REST; a UE WebSocket transport behind `UPhotonBackendClient` is the next integration step (the interface already funnels all calls through one class).
2. **Shared AR coordinates** — different phones do not share a world origin. Plan:
   - Primary: **ARCore Cloud Anchors** (host creates anchor, shares anchor ID via room; guests resolve and align). UE GoogleARCore plugin is enabled; cloud anchor calls are the next AR milestone.
   - Fallback (no cloud): **marker/visual reference alignment** — a printed/on-screen reference marker or a host-defined origin (e.g. center of detected floor plane) with manual alignment confirmation; host broadcasts its plane pose and guests apply a rigid transform.
   - Until alignment exists, multiplayer is lobby/score sync + local AR, and the UI says so rather than pretending opponents are spatially shared.

## 5. Data / persistence
- Local: `UPhotonSaveGame` slot `PhotonProfileV1` (offline-first).
- Server: Postgres schema above; audit events for auth, room, rewards, deletion.
- Account deletion endpoint removes/anonymizes user data (GDPR-style).

## 6. Build & packaging
- Editor/Win64: `Build.bat PhotonEditor Win64 Development -Project=...`
- Android native: `Build.bat Photon Android Development ...` (verified Succeeded with NDK r27c + JDK 21).
- APK: RunUAT `BuildCookRun` (cook PhotonArena + always-cook /Game/Assets and /Game/HandheldAR, package arm64). See README.
- Backend: `docker compose up --build` or `cargo run`.

## 7. Security notes
- Passwords Argon2; JWT bearer; refresh rotation; rate limiting; input validation via serde + explicit checks; structured errors; audit log; no secrets committed (`.env.example` only; dev JWT secret default documented as dev-only).
- Client-side anti-cheat is not authoritative; server validation is the trust boundary. Purchase validation is not applicable yet (no payments).
