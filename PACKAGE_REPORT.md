# PACKAGE REPORT — Android

## Package #1 — pipeline validation (2027-01-01 15:35)
Command: `RunUAT BuildCookRun -platform=Android -cookflavor=ASTC -clientconfig=Development -cook -build -stage -pak -package -archive -nodebuginfo`

Result: **UAT ExitCode=0 (Success)**; Gradle `BUILD SUCCESSFUL in 25s`; `COMPLETED MAKE APK`.

Artifacts in `dist/Android_ASTC/`:
- `Photon-arm64.apk` — **121.9 MB** (arm64, includes native lib)
- `main.1.com.photon.arlasertag.obb` — **41.3 MB** (cooked content, because data was not embedded)
- `libUnreal.so` — 483 MB unstripped symbols (symbols also under `Photon/Binaries/Android/Photon_Symbols_v1`)
- `Install_Photon-arm64.bat`, `Uninstall_Photon-arm64.bat`, `UnrealAndroidFileTool.exe`

Cook evidence: 780 packages cooked, Android ASTC/Vulkan ES3_1 shaders compiled,
`LogCook` completed; full log at `package_android.log`.

### Known issue with package #1 (fixed after packaging)
Package #1 was built **before** two fixes made after the cook started:
1. **UMG root timing fix** — the UI tree was originally built in `NativeConstruct`, but
   `UUserWidget::RebuildWidget` snapshots `WidgetTree->RootWidget` before `NativeConstruct`,
   which would leave the screen blank. Moved tree construction to `NativeOnInitialized`.
2. **Backend API contract alignment** — client paths/fields corrected to the tested Rust routes
   (`/rooms/{code}/ready|start|shots`, `/leaderboard`, `/challenges/today`, `/me/loadout`,
   `/friends`, join field `code`, room `members`/`scores`/`code`, auth `user.id`).

Therefore package #1 proves the **build/cook/Gradle/APK pipeline works**, but is **not the
candidate build**. Package #2 is rebuilt with these fixes and `bPackageDataInsideApk=True`
(single installable APK, no OBB push).

## Package #2 — candidate (BUILT 2027-01-01 16:09)
`package_android2.log`: **UAT_EXIT=0**, cook `Done!` (0 errors, 1 warning, 217 s),
Gradle `BUILD SUCCESSFUL in 1m`, `COMPLETED MAKE APK`.

Artifact: `dist/Android_ASTC/Photon-arm64.apk` — **163.2 MB** (data embedded;
`bPackageDataInsideApk = True`, cooked data packed as `main.obb.png` inside assets).
The `main.1.com.photon.arlasertag.obb` in `dist/Android_ASTC/` is the **stale package #1
OBB (15:35)**; package #2 did not emit a new OBB.

`aapt dump badging` (build-tools 36.1.0):
```
package: name='com.photon.arlasertag' versionCode='1' versionName='1.0'
sdkVersion:'26'  targetSdkVersion:'36'
uses-permission: android.permission.INTERNET
uses-permission: android.permission.CAMERA
application-label:'Photon'
native-code: 'arm64-v8a'
```
Not installed/launched on a device (none connected).

## Package #3 — BUILT 2027-01-01 18:25 (code-good, materials-broken)
`package3_tracked.log`: **AutomationTool ExitCode=0**, Gradle BUILD SUCCESSFUL,
`COMPLETED MAKE APK`; `dist/Android_ASTC/Photon-arm64.apk` **165.4 MB**.
aapt: `com.photon.arlasertag`, minSdk26/target36, CAMERA, arm64-v8a.
Contains PhotonRenderDirector + 6 BPs + assigned materials. **BUT** the cook log shows
`Failed to compile Material ... SF_VULKAN_ES31_ANDROID, Default Material will be used`
for the 6 textured `M_Photon*` materials (sampler-type mismatch — see RENDER_NOTES §6b).
So package #3 installs and runs with the engine default material on those slots; it is
superseded by package #4.

## Package #4 — BUILT 2027-01-01 19:02 (current release candidate)
`package4_tracked.log`: **AutomationTool ExitCode=0**, Gradle BUILD SUCCESSFUL,
`COMPLETED MAKE APK`; cook 47.7 s / stage 32.1 s / package 21.9 s (incremental).
`dist/Android_ASTC/Photon-arm64.apk` **165.4 MB**.
- **`Failed to compile Material` count for `M_Photon*`: 0** (the sampler-type fix worked;
  all 8 PBR materials cook for SF_VULKAN_ES31_ANDROID).
- aapt: `com.photon.arlasertag`, minSdk26/target36, CAMERA permission,
  **`uses-feature android.hardware.camera.ar`** (ARCore), `android.hardware.camera`, arm64-v8a.
- Contains: full C++ game + UMG, PhotonRenderDirector (AR light/shadows/post/floor),
  8 PBR materials + 16 textures assigned to 11 meshes, 6 Blueprint subclasses.
- Still NOT installed/launched on a physical phone (none connected) → on-device AR,
  `req_*.png` captures, frame times and the LOD-switch visual are pending device.

## Reproduce content + package from scratch
`Scripts/finalize_content_and_package.ps1` runs the material builder + BP creator then
`package_android.ps1`. Note the material builder must set sampler types from texture
compression (current script does); LOD FBX import via `import_lod` still returns -1 in a
null-rhi commandlet (see KNOWN_LIMITATIONS #33).

## Win64 runtime smoke (post package #2 source)
See TEST_REPORT.md §5b: standalone `-game` launch loaded `PhotonArena` with
`PhotonGameMode`, no fatal/UMG errors over 130 s.

No device was connected at report time, so installation/launch is NOT verified.
