# PROJECT PHOTON — AR Laser Tag (UE 5.9 + Rust)

An original mobile AR laser-tag game: your phone is the blaster. Solo drone survival,
Free-For-All (up to 4), and Teams 3v3 (up to 6), with a Rust/Axum/Postgres/Redis backend,
original Sculta + Blender + UE assets, and a fully C++ UMG interface.

> Status: **Milestones 0–7 substantially implemented.** The Win64 editor module and the Android
> arm64 target compile, the backend passes 20 tests + a live Docker smoke test, and original 3D
> assets are imported. **Physical-device AR testing and the final cooked APK verification are the
> remaining gates** — see `KNOWN_LIMITATIONS.md` and `TEST_REPORT.md` for exact evidence.

## Repository layout
```
ar_shooting/
  Photon/                    Unreal Engine 5.9 C++ project (Photon.uproject)
    Source/Photon/           Game code (GameMode, AR pawn, blaster, drones, UMG root, backend client)
    Content/Assets/          Imported original meshes/materials (from assets_out)
    Content/Maps/PhotonArena.umap
    Content/HandheldAR/      Official Handheld AR feature pack (config/AR assets)
    Config/                  Engine/Game/Android config
  backend/                   Rust Axum backend + migrations + docker-compose
  assets_src/sculta/         .sculta procedural sources (12 assets)
  assets_src/blender/        refine/join/modular export scripts
  assets_out/                GLB / joined / modular / FBX / previews + ASSET_MANIFEST.md
  tools/jdk21/               Local Temurin JDK 21 (downloaded, git-ignored)
  docs at root:              ENVIRONMENT_AUDIT, ARCHITECTURE, specs, reports, tracker
```

## 1. Prerequisites (this machine — already installed)
- Unreal Engine **5.9.0** at `E:\Unreal\UE_5.9`
- Visual Studio 2022 BuildTools (MSVC 14.44) + Windows SDK 10.0.26100
- Blender 5.3 at `C:\Program Files\Blender Foundation\Blender 5.3`
- Sculta via `npx sculta-3d` (0.6.0)
- Rust 1.100+, Node 24, Git, Docker
- Android SDK: platform android-36, build-tools 36.1.0, NDK **r27c (27.2.12479018)**, CMake 3.22.1
- JDK **21** — a portable Temurin 21.0.13 is in `tools/jdk21/jdk-21.0.13.1+2`

For a fresh machine, see `ENVIRONMENT_AUDIT.md` and `INSTALLATION_LOG.md`.

## 2. Backend (run first for online features)
```powershell
cd backend
docker compose up --build -d      # Postgres :15432, Redis :16379, API :18080
cargo test                        # 20 tests
./smoke_test.ps1                  # end-to-end REST/WS smoke (expect SMOKE_OK)
```
- Health: http://127.0.0.1:18080/health
- OpenAPI: http://127.0.0.1:18080/openapi.json
- Config via `backend/.env` (copy `.env.example`). **Set a strong JWT secret outside dev.**

### Pointing the phone at the backend
The UE client default is `http://127.0.0.1:18080/api/v1`, which only works in PIE on the same PC.
For a physical phone over LAN, set the Base URL in
`Photon/Source/Photon/PhotonBackendClient.cpp` (`BaseURL = ...`) to
`http://<PC-LAN-IP>:18080/api/v1`, rebuild/cook, and allow port 18080 through the firewall.
For production use HTTPS behind a domain. Offline Solo + local practice lobbies work with no backend.

## 3. Unreal editor / Win64
```powershell
$env:JAVA_HOME = "$PWD\tools\jdk21\jdk-21.0.13.1+2"
& 'E:\Unreal\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe' "$PWD\Photon\Photon.uproject"
```
Or build the editor module:
```powershell
& 'E:\Unreal\UE_5.9\Engine\Build\BatchFiles\Build.bat' PhotonEditor Win64 Development `
  -Project="$PWD\Photon\Photon.uproject" -WaitMutex
```
In editor: open `Content/Maps/PhotonArena`, press Play. On a machine without AR, the game uses
mouse-drag-with-RMB look fallback; click FIRE or press Space/LMB.

## 4. Android package
```powershell
$env:JAVA_HOME = "$PWD\tools\jdk21\jdk-21.0.13.1+2"
$env:ANDROID_HOME = "$env:LOCALAPPDATA\Android\Sdk"
$env:NDKROOT = "$env:ANDROID_HOME\ndk\27.2.12479018"
& 'E:\Unreal\UE_5.9\Engine\Build\BatchFiles\RunUAT.bat' BuildCookRun `
  -project="$PWD\Photon\Photon.uproject" -noP4 -platform=Android -cookflavor=ASTC `
  -clientconfig=Development -cook -build -stage -pak -package `
  -archive -archivedirectory="$PWD\dist" -nodebuginfo
```
Install:
```powershell
& "$env:LOCALAPPDATA\Android\Sdk\platform-tools\adb.exe" install -r dist\Android_ASTC\*.apk
```
The phone must be ARCore-certified with Google Play Services for AR installed.

## 5. Asset pipeline (regenerate)
```powershell
# Sculta -> GLB + preview (strict watertight)
npx -y sculta-3d eval --strict --scene --out assets_out/glb/blaster_main.glb --render assets_out/preview/blaster_main.png assets_src/sculta/blaster_main.sculta
# Blender refinement (LOD/FBX), joining, modular split
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" --background --python assets_src/blender/refine_assets.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" --background --python assets_src/blender/join_export.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" --background --python assets_src/blender/modular_export.py
```
UE import scripts used in this build are in `tools/import_assets.py` and were run against a
temporary BP-only helper project; the resulting `Content/Assets` are already copied into `Photon`.

## 6. Documentation map
- `ENVIRONMENT_AUDIT.md` / `INSTALLATION_LOG.md` — machine truth and installs
- `REFERENCE_ANALYSIS.md` — what the reference game publicly does (and what we did not copy)
- `GAMEPLAY_SPECIFICATION.md` — implemented rules and tuning values
- `UI_DESIGN_SPECIFICATION.md` / `SCREEN_INVENTORY.md` — UI system and every screen
- `ARCHITECTURE.md` — client/backend/data/network/AR design
- `IMPLEMENTATION_TRACKER.md` — milestone status + next actions
- `TEST_REPORT.md` / `PERFORMANCE_REPORT.md` / `KNOWN_LIMITATIONS.md` — evidence and gaps
- `PACKAGE_REPORT.md` — actual APK packaging result (generated from the UAT log)

## 7. Safety
Play only in a clear, well-lit private space; pivot in place; respect camera permission and
bystanders; heed the flashing-effects warning. This is a fictional laser-tag game with no real
weapons or projectiles.
