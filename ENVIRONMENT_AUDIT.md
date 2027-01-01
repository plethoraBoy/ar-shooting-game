# ENVIRONMENT AUDIT — Project Photon (verified 2027-01-01, this machine)

Method: executables actually launched / version output captured. Not folder-presence guesses.

## Hardware / OS
- OS: Windows 11 Pro 10.0.22631 (Build 22631)
- CPU: Intel Core i5-12400F, 6 cores / 12 logical
- RAM: 31.8 GB
- GPU: NVIDIA GeForce RTX 3070 Ti, 8192 MiB (nvidia-smi), driver 621.47
- Disk free: C: 75.4 GB (tight — do not install large SDKs on C:), D: 218.8 GB, E: 524.6 GB, F: 148.7 GB (project drive)

## Tools (verified by running them)
| Tool | Version (observed) | Path | Status |
|---|---|---|---|
| Unreal Engine | 5.9.0 (Changelist 61469031, ++UE5+Release-5.9) | `E:\Unreal\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe` | OK. Win64 VALID. **Android INVALID r27c** (see below) |
| Blender | 5.3.0 (build 2026-11-10) | `C:\Program Files\Blender Foundation\Blender 5.3\blender.exe` | OK, `--version` runs |
| Sculta | 0.6.0 via `npx sculta-3d` (WASM pure-Rust engine) | npm package `sculta-3d`; `sculta --help/spec/mcp` subcommands present | OK via npx. **No native `sculta` binary on PATH** (brief assumed installed binary — it is not) |
| Git | 2.52.0.windows.1 | `C:\Program Files\Git\cmd\git.exe` | OK |
| Rust / Cargo | rustc/cargo 1.100.1 | `C:\Users\Admin\.cargo\bin` | OK |
| Docker | 29.9.2, daemon running (other projects' postgres/redis up) | Docker Desktop | OK. Use non-clashing ports for Photon (15432/16379) |
| Node / npm | v24.22.1 | `C:\Program Files\nodejs` | OK |
| Visual Studio 2022 BuildTools | MSVC 14.44.35207 (`Hostx64/x86`) | `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools` | C++ tools present |
| Visual Studio 18 Community + Insiders | Installed shell only | `C:\Program Files\Microsoft Visual Studio\18\Community` | **No VC tools** (no `VC\Tools\MSVC`, no vcvars64) — do not rely on VS18 for UE C++ until C++ workload added |
| Windows SDK | 10.0.26100.0 | `C:\Program Files (x86)\Windows Kits\10\Include` | OK |
| Android SDK | platforms android-34/35/36 (+37.0), build-tools 35.0.0/36.0.0, cmake 3.22.1 | `C:\Users\Admin\AppData\Local\Android\Sdk` (`ANDROID_HOME` set) | Present |
| Android NDK | 27.2.12479018 = **r27c** ✓ (also 28.2 present) | `...\Sdk\ndk\27.2.12479018` | r27c present as required |
| ADB | 1.0.41 / 37.0.3 | `...\Sdk\platform-tools\adb.exe` | Works, **not on PATH**. `adb devices` = **empty — no phone connected** |
| Java | Only Android Studio JBR **25.0.4.1**, not on PATH; `JAVA_HOME` unset | `C:\Program Files\Android\Android Studio\jbr` | **BLOCKER**: UE 5.9 Android needs JDK 21 (21.0.3 per brief). JBR 25 ≠ 21. Explains UE `Android INVALID r27c` (SDK validation fails without correct JDK) |
| Android Studio | Installed | `C:\Program Files\Android\Android Studio` | OK (JBR only) |

## UE validation evidence
`UnrealEditor-Cmd -Version` → AutoSDKInfo.log:
```
##PlatformValidate: Win64 VALID 10.0.26100.0
##PlatformValidate: Android INVALID r27c
```
All SDK pieces for r27c exist on disk; validation failure correlates with missing/wrong JDK (JAVA_HOME empty, only JDK 25 JBR). Fix = install Temurin JDK 21 + set JAVA_HOME (user scope, no admin if winget user-install works; otherwise manual step for user).

## Handheld AR template
`E:\Unreal\UE_5.9\Templates\TP_HandheldARBP` exists, enables GoogleARCore (Android) + AppleARKit (iOS). Copied as project base to `Photon/` (renamed `Photon.uproject`). It is a Blueprint template — C++ source added by us (see ARCHITECTURE.md).

## Conflicts / required changes
1. **JDK 21 missing** → Android packaging blocked until installed. (Attempting user-scope winget install; see INSTALLATION_LOG.md.)
2. **No Android device connected** → on-device AR test impossible this session until user plugs in an ARCore-supported phone with USB debugging. Emulator ARCore is not a substitute for tracking QA.
3. **C: only 75 GB free** → keep UE projects/caches off C: where possible.
4. **VS18 has no C++ workload** → use VS2022 BuildTools MSVC 14.44 for UE Win64 compiles.
5. `adb`/`java` not on PATH → use full paths or fix in scripts; `Photon/Scripts/env.ps1` sets them per-session.

## Verdict
Milestone 0 (audit) complete. Win64 UE compile + Rust backend + asset generation are unblocked. Android APK packaging is blocked only by JDK 21; physical AR testing blocked only by absent device. Neither is faked.
