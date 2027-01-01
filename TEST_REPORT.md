# TEST REPORT — Project Photon

Date: 2027-01-01. Evidence-based only. Items not executed are marked NOT RUN, never invented.

## 1. Environment verification (executed)
- `UnrealEditor-Cmd -Version` → UE 5.9.0, Build.version CL 61469031.
- `blender --version` → Blender 5.3.0.
- `npx sculta-3d --version` → sculta 0.6.0; `--help` lists eval/lint/inspect/spec/mcp.
- `cargo --version` → 1.100.1; `docker ps` → daemon reachable; `node --version` → v24.22.1.
- `adb devices` → daemon starts, **zero devices attached**.
- UE platform validation after JDK21 + build-tools 36.1.0 + NDK r27c:
  `##PlatformValidate: Android VALID` (and Win64 VALID).

## 2. Unreal C++ compilation (executed)
| Target | Command | Result |
|---|---|---|
| PhotonEditor Win64 (iterative) | `Build.bat PhotonEditor ... -LiveCoding` | Succeeded (after fixing compile errors) |
| PhotonEditor Win64 (full) | `Build.bat PhotonEditor Win64 Development` | **Succeeded**, `UnrealEditor-Photon.dll` 0.6 MB |
| Photon Android arm64 | `Build.bat Photon Android Development` | **Succeeded** in 232.65 s; produced `Photon-arm64.so` + code `Photon-arm64.apk` (121.9 MB, unstripped .so 483 MB) |

Compile errors found and fixed during the loop (real, not hidden):
1. `FAnchors(FVector2D,FVector2D)` ctor mismatch → set Minimum/Maximum fields explicitly.
2. `UWidget::AddChild` does not exist → cast to `UPanelWidget`.
3. `GetOwningPlayerController` not in scope → `GetWorld()->GetFirstPlayerController()`.
4. Dynamic delegate + `BindLambda` mismatch → changed `FOnBackendResponse` to non-dynamic `DECLARE_DELEGATE_TwoParams`.
5. Inline const accessors in GameInstance.h needed complete `UPhotonSaveGame` → moved to .cpp.
6. `TryGetObjectField` out-param signature → `HasField` + `GetObjectField`.
7. Missing `ConstructorHelpers.h` path / duplicate include → removed.
8. `UWorld::bPaused` removed → `UGameplayStatics::SetGamePaused`.
9. `GetPlayerViewPoint(FVector&, FRotator&)` call shape fixed.
10. `FDamageEvent` incomplete → include `Engine/DamageEvents.h`.
11. `EARTrackingQuality::Tracking` → actual enum `OrientationAndPosition`.
12. Lambda-bound UFUNCTION delegates failed UHT name parsing → replaced with explicit `AddDynamic` calls.

## 3. Asset pipeline (executed)
- Sculta strict eval: **12/12 exit 0, `ok:true`**, watertight (evidence: `assets_out/ASSET_MANIFEST.md`).
- Blender refine run: exit 0 `REFINE_DONE`; LOD1 decimation + FBX written (`assets_out/blender_log.txt`).
- Blender join pass: 12/12 joined single-mesh GLBs with materials preserved.
- Blender modular pass: 15 blaster part GLBs + 5 centered alt attachments + `sockets.json`, exit 0 `MODULAR_DONE`.
- UE Python import commandlets:
  - 12 full meshes + materials imported (`PHOTON_IMPORT_DONE`, 142 uassets after copy).
  - 20 modular/alt meshes imported (`MOD_IMPORT_DONE`).
  - `PhotonArena` empty map + PlayerStart created (`MAP_DONE`).
- Bounds inspection confirms correct metre→cm scale: blaster 46.8 cm, scout drone 28.2 cm, Warden 64.4 cm.

## 4. Backend tests (executed by backend agent, independently re-verified here)
- `cargo test`: **20 passed; 0 failed** (room codes, XP curve, shot validation, team balancing, hashing, JWT, catalog, OpenAPI).
- Docker stack: `photon-postgres`, `photon-redis`, `photon-api` all **healthy**; `GET http://127.0.0.1:18080/health`
  returned `{"ok":true,...,"status":"healthy","version":"1.0.0"}` (re-verified by orchestrator).
- `backend/smoke_test.ps1`: **SMOKE_OK** — room `KOXM`, countdown→InProgress,
  shot `validated:true, shooter_score:100`, immediate repeat `rate_limited`, friend accept,
  refresh-token rotation, guest idempotence, Teams matchmaking.
- WebSocket check via Node: `pong` / `presence` / structured error frames observed.

## 5. Packaging (executed this session)
- Package #1 BuildCookRun Android ASTC Development: **UAT ExitCode=0**, Gradle BUILD SUCCESSFUL;
  `dist/Android_ASTC/Photon-arm64.apk` 121.9 MB + 41.3 MB OBB (pipeline proof; predates UI fix).
- Package #2: **UAT_EXIT=0**; self-contained `Photon-arm64.apk` **163.2 MB**
  (`bPackageDataInsideApk=True`; the stale `.obb` in dist is from #1). `aapt dump badging`:
  package `com.photon.arlasertag`, versionName 1.0, minSdk 26, targetSdk 36,
  permissions INTERNET + CAMERA, label "Photon", native-code arm64-v8a.
  Contains the UMG init-timing fix, backend API-contract alignment, and Android CAMERA
  runtime-permission request. **Predates the RenderDirector/material work → package #3 pending.**

## 5b. Win64 standalone startup smoke (executed, real log)
Command: `UnrealEditor.exe Photon.uproject -game -windowed -ResX=540 -ResY=960 -nosplash`,
left running 130 s then closed. Log `Photon/Saved/Logs/Photon.log`:
- `LogInit: Display: Game Engine Initialized.`
- `UEngine::Browse Started Browse: "/Game/Maps/PhotonArena?Name=Player"`
- `LogLoad: LoadMap: /Game/Maps/PhotonArena` → `Game class is 'PhotonGameMode'`
- `Bringing World /Game/Maps/PhotonArena.PhotonArena up for play`; `LoadMap ... took 1.085 s`
- Process alive after 130 s; **no Fatal/Unhandled Exception/Assert/Ensure**; no UMG/Widget errors.
- Non-fatal: two `LogEnhancedInput` "Null player input" tag warnings at PC BeginPlay
  (input subsystem init order). On mobile the primary FIRE control is the UMG button which
  calls `PlayerController::RequestFire()` directly, so gameplay does not depend on the
  EnhancedInput mapping being ready at that instant. Keyboard/mouse mapping may need a
  deferred AddMappingContext; recorded as a minor follow-up.
- Expected warning `Failed to find object MaterialInterface /Game/Materials/M_PhotonArenaFloor`
  before the material builder runs (floor uses the engine plane fallback until then).
- This verifies startup/map/GameMode/widget construction does not crash. It does NOT automate
  clicking through Solo gameplay; interactive/device verification remains.

## 6. Runtime / device testing — NOT RUN (honest gap)
- No ARCore phone connected to this machine (`adb devices` empty), so the following are **unverified**:
  - APK install/launch on Android, camera permission prompt, AR session + plane detection,
  - touch FIRE/drag look on glass, thermal/frame rate/battery,
  - real multiplayer between two devices, Cloud Anchor alignment,
  - the render requirements' `req_*.png` captures and on-device measurements.
- Win64 interactive click-through (Menu → Solo → fire → results) was not automated; the
  startup smoke covers construction/load only.

## 7. Known test debt
- No UE automation tests (Gauntlet/Functional Tests) yet.
- No Playwright/UI automation (UMG not web).
- Backend integration tests require Docker; they were run via smoke script rather than CI.
