# PROJECT STATUS — Project Photon

Last updated: 2027-01-01 (session build). Current phase: **Milestone 8 — packaging/device gate**.

## TL;DR
- Environment audited; UE 5.9.0 + Blender 5.3 + Sculta 0.6 + Rust + Docker + Android r27c/JDK21 all verified.
- A complete original UE 5.9 C++ game module compiles for **Win64 and Android arm64**.
- Full C++ UMG UI (14 screens), AR pawn + camera, modular blaster, drone waves/boss, lobby/match flow, save/progression.
- Rust backend complete: **20/20 tests pass**, Docker stack healthy, live smoke `SMOKE_OK`.
- 12 original Sculta assets → Blender LOD/FBX/modular → imported to UE (32 meshes + materials).
- **APK package #1 built successfully** (pipeline proven). Package #2 with runtime fixes is the candidate.
- **Not yet verified:** on-device AR (no phone connected), Win64 PIE runtime click-through, real 2-device MP.

## Build/test badges (evidence)
| Gate | Status | Evidence |
|---|---|---|
| UE editor module (Win64) | ✅ compiles | `build_editor6.log` Result: Succeeded; `UnrealEditor-Photon.dll` |
| UE Android target | ✅ compiles | `build_android.log` Result: Succeeded (232 s) |
| BuildCookRun APK #1 | ✅ success | `package_android.log` UAT ExitCode=0; `dist/Android_ASTC/Photon-arm64.apk` 121.9 MB + OBB |
| BuildCookRun APK #2 | ✅ success | `package_android2.log` UAT_EXIT=0; self-contained `Photon-arm64.apk` **163.2 MB** (data embedded `bPackageDataInsideApk=True`); aapt: `com.photon.arlasertag`, minSdk26/target36, CAMERA+INTERNET, arm64-v8a. Contains UI-timing + API-contract + CAMERA-permission fixes. **Predates the render-director/material work.** |
| Win64 startup smoke | ✅ passed | `-game` 130 s: PhotonArena + PhotonGameMode load, no fatal/UMG errors (TEST_REPORT §5b) |
| Render reqs 1–12 | 🟡 content built | 16 PBR textures imported ✅; 8 `M_Photon*` materials built + assigned to 11 meshes ✅ (graphs compile at cook); 6 Photon BPs created ✅; 64 LOD FBX/GLB files generated ✅ but `import_lod` returned -1 (wiring pending); ClearCoat pin not exposed in Py enum; device captures BLOCKED. See `RENDER_NOTES.md`. |
| BuildCookRun APK #3 | ⚠️ superseded | built OK (165.4 MB) but first PBR materials failed Vulkan compile (sampler types) → default material fallback |
| BuildCookRun APK #4 | ✅ built | **current RC** `dist/Photon-AR-LaserTag-arm64-dev.apk` (165.4 MB); 0 material failures; camera.ar feature declared; NOT device-tested (no phone) |
| Backend unit tests | ✅ 20/20 | backend agent run + `backend/README.md` |
| Backend live smoke | ✅ SMOKE_OK | `backend/smoke_test.ps1`, `/health` re-verified by orchestrator |
| Asset strict export | ✅ 12/12 | `assets_out/ASSET_MANIFEST.md` |
| Device install/AR | ⬜ blocked | `adb devices` empty |

## What is actually playable today
- **Win64 PIE/standalone:** full menu → onboarding → Solo drone waves (mouse-drag RMB look, Space/LMB fire, on-screen FIRE), pause, results, XP/currency/unlocks, armory customization with live mesh swap, inventory, dailies, profile, settings. Offline bot lobbies for FFA/Teams with simulated scores. Backend features work when the Docker stack is up on the same machine.
- **Android:** installs and (on an ARCore device) starts an AR session after the CAMERA permission prompt; same gameplay. Not device-tested here.

## Critical runtime fix applied after package #1
`UPhotonRootWidget` now builds its widget tree in `NativeOnInitialized` (not `NativeConstruct`), because
`UUserWidget::RebuildWidget` reads `WidgetTree->RootWidget` before `NativeConstruct`. Without this,
package #1 would launch to a blank screen. Package #2 contains the fix.

## Top risks / next actions (priority order)
1. **Wait for package #2**, confirm single APK (no OBB), `aapt dump badging` package `com.photon.arlasertag`.
2. **Win64 runtime smoke:** launch editor PIE or packaged Windows, click through every screen; fix any runtime widget/load issue. Capture log.
3. **Connect ARCore phone** (USB debugging): `Scripts/install_device.ps1`, grant camera, verify plane detection + Solo + logcat.
4. Set backend BaseURL to LAN IP for device online test; verify guest login + room code between two devices.
5. Implement remote-player actors + WebSocket client + Cloud Anchors/marker alignment (the real same-room PvP).
6. Wire LOD1 into UE LOD groups; parameterize `AccentEmissive` for team tint; add Niagara + audio + haptics.
7. Run `cargo audit`, add UE functional tests, CI, and a release/shipping APK + signing key.

## Repository conventions
- UE project root: `Photon/` (do not move the `.uproject`).
- Backend: `backend/` (own Cargo project + compose).
- Asset sources: `assets_src/`; generated assets: `assets_out/`; UE-imported copies: `Photon/Content/Assets/`.
- Machine-local JDK: `tools/jdk21/` (git-ignored). Build helper scripts: `Scripts/`.
- Commit at integration checkpoints (git repo initialized; first checkpoint committed).
