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

## Pending manual action (only if automated JDK install fails)
Install Eclipse Temurin **JDK 21 (21.0.3+)** x64 from adoptium.net, set user env `JAVA_HOME` to it and add `%JAVA_HOME%\bin` to user PATH. Do NOT point UE at Android Studio JBR 25 — that is what makes UE report `Android INVALID r27c`.
