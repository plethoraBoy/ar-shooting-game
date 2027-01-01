# IMPLEMENTATION TRACKER — Project Photon

Status legend: ✅ verified by build/run evidence · 🟡 implemented, not device-verified · ⬜ not started / deferred.

## Milestone 0 — Environment
- ✅ Machine audit (`ENVIRONMENT_AUDIT.md`): OS/CPU/RAM/GPU/drives/tool paths/versions.
- ✅ UE 5.9.0 located `E:\Unreal\UE_5.9`; Win64 VALID.
- ✅ Blender 5.3.0 verified by `--version`.
- ✅ Sculta 0.6.0 verified via `npx sculta-3d` (no native binary exists; documented).
- ✅ Rust 1.100.1, Git 2.52, Node 24, Docker 29.9.2 verified.
- ✅ Android SDK platforms 34/35/36, build-tools 35/36/**36.1.0**, NDK **r27c (27.2.12479018)**, CMake 3.22.1, platform-tools.
- ✅ JDK 21.0.13 Temurin installed locally under `tools/jdk21` (no admin), `JAVA_HOME` set at user scope; UE Android validation now **VALID**.
- ⬜ Physical ARCore phone not connected (`adb devices` empty) — on-device test pending user device.

## Milestone 1 — AR proof of concept
- ✅ UE 5.9 C++ project created from Handheld AR template + C++ module.
- ✅ AR session start via `UARBlueprintLibrary::StartARSession` with AR config; support/tracking status surfaced.
- ✅ Camera component + camera-attached 3D blaster.
- ✅ AR plane trace used for drone anchors (with camera-forward fallback).
- ✅ Basic shooting: center ray trace, damage, beam/flash/impact FX.
- ✅ Android native target compiles (`Photon Android Development` Succeeded; code APK emitted).
- 🟡 Full cooked/installable APK via BuildCookRun — in progress (cook/package step).
- ⬜ Install + run on physical ARCore device — blocked on device.

## Milestone 2 — Game foundation
- ✅ GameMode state machine (Menu/Lobby/Countdown/Playing/Paused/Results).
- ✅ GameInstance + SaveGame profile; XP/currency/unlocks/dailies.
- ✅ Main menu + full UMG design system (14 screens).
- ✅ Enhanced Input (code-defined actions/mapping context).
- ✅ Navigation across all screens with real handlers.

## Milestone 3 — Full AR gameplay
- ✅ Modular blaster (body + optic/emitter/grip/cell + charm slots), 3 variants, 6 skins, alt attachments.
- ✅ Target/drone system: 3 drone classes + Warden boss, waves, scaling, attacks, death FX.
- ✅ Shooting, hit feedback, shields/health/energy, respawn/lives.
- ✅ Score, wave, match timer, pause/resume, results + rewards.
- 🟡 Multiplayer player-vs-player spatial hits (server shot validation exists; client remote-player actors + shared AR alignment pending).

## Milestone 4 — 3D production
- ✅ 12 original Sculta assets (3 blasters, 5 attachments, 3 drones, Warden), strict watertight export.
- ✅ Blender refinement: normals/transforms, LOD1 decimation, FBX + GLB, joined + modular exports.
- ✅ Imported into UE as 32 StaticMeshes + materials (142 uassets incl. material instances).
- ✅ Modular blaster parts aligned in shared frame with socket table.
- ⬜ Custom UE materials/Niagara VFX polish (current FX use engine shapes + dynamic colors; Niagara not yet authored).
- ⬜ Skeletal animation (assets are hard-surface/mechanical; rotor spin/recoil animation currently code-driven; no rigged characters).

## Milestone 5 — Multiplayer + backend
- ✅ Rust/Axum/Tokio backend compiles; 20/20 unit tests pass.
- ✅ Postgres + Redis via Docker Compose (ports 15432/16379/18080); stack healthy.
- ✅ Auth (guest/register/login/refresh/logout), profiles, inventory/loadouts.
- ✅ Rooms: create/join 4-letter code, FFA≤4/Teams≤6, ready, team, host start, countdown.
- ✅ Server-validated shots (membership/window/rate/self/friendly), server score.
- ✅ XP/rewards, achievements/dailies, leaderboard, friends, notifications, match history, deletion, audit.
- ✅ WebSocket endpoint + OpenAPI 3.1 (34 paths).
- ✅ Live smoke test `SMOKE_OK` (room KOXM, validated shot 100, rate limit, friend accept, refresh rotation).
- 🟡 UE client uses REST polling; UE WebSocket transport not yet wired.
- ⬜ Shared AR alignment (Cloud Anchors / marker fallback) + remote player replication.

## Milestone 6 — Customization & progression
- ✅ 7-slot armory with live preview, persistence, backend sync.
- ✅ Inventory screen with ownership/equipped state.
- ✅ XP levels + deterministic unlocks; currency rewards; daily challenges + claims.
- ⬜ Season/battle-pass track UI + tables (design exists; not implemented).
- ⬜ Cosmetic shop/IAP (no payments in this build by design).

## Milestone 7 — Security & optimization
- ✅ Server authority for shots/scores/rewards; rate limiting; Argon2; JWT rotation; audit log.
- ✅ Mobile-oriented settings (MobileHDR off, MSAA 1, no shadows on blaster FX, LOD1 meshes, low poly counts).
- 🟡 Performance profiling on device — blocked on device; static budgets in PERFORMANCE_REPORT.md.
- ⬜ Dependency audit (`cargo audit`/`npm audit`) and dedicated security review pass.

## Milestone 8 — Final QA & delivery
- ✅ Win64 editor module compiles; Android target compiles; backend tests + smoke.
- 🟡 APK packaging (this session).
- ⬜ Physical device test, battery/thermal/frame-time profiling.
- ✅ Documentation set (audit, install, architecture, specs, tracker, test/perf/limitations, README).

## Immediate next actions (ordered)
1. Finish BuildCookRun APK; fix cook errors if any.
2. Connect ARCore phone → `adb install -r` APK → run Solo; capture logcat + screenshots.
3. Wire UE WebSocket client to backend `/ws`; add remote player proxy actors.
4. Implement Cloud Anchors host/resolve with marker fallback.
5. Niagara VFX + custom materials; safe-area + accessibility labels.
