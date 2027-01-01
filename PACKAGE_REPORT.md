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

## Package #2 — candidate (pending)
Will be recorded here from `package_android2.log` after the rebuild:
- Editor/Android compile result
- Cook result
- Final APK path/size and whether OBB is gone
- `aapt` package name / badging check
- Install result if a device is connected (`adb devices`)

No device was connected at report time, so installation/launch is NOT verified.
