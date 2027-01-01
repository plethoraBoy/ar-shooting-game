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
- BuildCookRun Android ASTC Development launched; result and APK path recorded in
  `PACKAGE_REPORT.md` (written from the actual UAT log on completion). **Do not assume success before that file exists.**

## 6. Runtime / device testing — NOT RUN (honest gap)
- No ARCore phone connected to this machine, so the following are **unverified**:
  - APK install/launch on Android, camera permission prompt, AR session + plane detection,
  - touch FIRE/drag look on glass, thermal/frame rate/battery,
  - real multiplayer between two devices, Cloud Anchor alignment.
- Win64 PIE smoke (launching the editor and entering PIE) was not automated this session;
  the code compiles and the UI is constructed entirely in C++, but a runtime widget-construction
  error would only appear at launch. This is the top verification action once packaging finishes
  (run the Win64 build or editor PIE and capture the log).

## 7. Known test debt
- No UE automation tests (Gauntlet/Functional Tests) yet.
- No Playwright/UI automation (UMG not web).
- Backend integration tests require Docker; they were run via smoke script rather than CI.
