# INSTALLATION LOG — Project Photon

Rule: missing-only installs, official sources only, no overwrites of working tools.

| Tool | Previous | Action | Source | Result | Verification |
|---|---|---|---|---|---|
| UE 5.9.0 | — | none (already at `E:\Unreal\UE_5.9`) | existing | OK | `UnrealEditor-Cmd -Version` runs; Build.version 5.9.0 CL61469031 |
| Blender 5.3.0 | — | none | existing | OK | `blender.exe --version` → 5.3.0 |
| Sculta | no native binary | use `npx -y sculta-3d` (official npm path used by prior project) | https://github.com/wrong-nebula/sculta (npm `sculta-3d`) | OK v0.6.0 | `sculta-3d --version` → 0.6.0; has `eval/lint/spec/mcp` |
| Temurin JDK 21 | none (only JBR 25) | install user-scope via winget | Eclipse Temurin official | **PENDING — see below** | must be `java -version` = 21.x after |
| Rust 1.100.1 | present | none | rustup | OK | `cargo --version` |
| Docker 29.9.2 | present, running | none | — | OK | `docker ps` shows daemon up |
| Git 2.52 | present | none | — | OK | `git --version` |

| Temurin JDK 21.0.13 | none (only Android Studio JBR 25) | 21.0.13.1+2 LTS | Official Adoptium API zip (`api.adoptium.net/v3/binary/latest/21/ga/windows/x64/jdk/hotspot/normal/eclipse`) | OK, no admin: extracted to `tools/jdk21/jdk-21.0.13.1+2`; `java -version` = 21.0.13.1 | Set user `JAVA_HOME` to this path; per-shell PATH prepend |
| Android build-tools 36.1.0 | 35.0.0 + 36.0.0 | 36.1.0 added | UE Turnkey `Engine/Extras/Android/SetupAndroid.bat android-36 36.1.0 3.22.1 27.2.12479018 -noninteractive` (JAVA_HOME preset to 21 so it did NOT fall back to JBR 25) | OK exit 0 "Success"; sdkmanager installed build-tools;36.1.0; set user NDKROOT/NDK_ROOT | UE validation changed Android INVALID→**VALID** |
| Photon UE project | — | 5.9 C++ | Copied TP_HandheldARBP + added Source module | Editor + Android targets compile | See TEST_REPORT.md |

## Notes / gotchas
- Do NOT point UE at Android Studio JBR 25 — with only that JDK, UE reports `Android INVALID r27c` even though NDK r27c is installed. JDK 21 + build-tools 36.1.0 were the missing pieces.
- `SetupAndroid.bat` appends platform-tools to the **user** PATH via registry; current shells still need `$env:PATH` prepended manually.
- The machine's existing Postgres/Redis containers use host ports 5433/6379; Photon's compose uses 15432/16379.
