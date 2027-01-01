# KNOWN LIMITATIONS & HONEST GAPS

Last updated: 2027-01-01. This file separates **verified working**, **implemented but unverified
on device**, and **not implemented**. Nothing here should be read as "tested on a phone" unless
explicitly stated.

## A. Device / QA blockers
1. **No Android device was connected** during this build (`adb devices` empty). AR session,
   camera permission, plane detection, touch controls, install/launch, thermal/FPS/battery are
   therefore **not device-verified**. The Android native target compiles and a code APK exists;
   the cooked APK packaging result is in `PACKAGE_REPORT.md`.
2. **No Win64 PIE/standalone runtime smoke was automated.** C++ compiles and UMG is built in
   code, but a runtime widget/construction error would only surface on launch. First action after
   packaging: launch Win64 standalone or PIE, click through Menu → Solo, and fix any runtime error.
3. iOS is architecture-ready (ARKit plugin enabled, cross-platform code) but **not built** on this
   Windows machine (requires macOS/Xcode).

## B. Multiplayer / AR spatial
4. **Remote player actors are not replicated in the UE client.** The backend has real rooms,
   presence, shot validation, scoring, and WebSocket; the UE client currently uses REST polling
   and offline bot fill. You can create/join rooms and see server room JSON applied to the lobby
   list, but in-match opponent avatars and PvP hit rays across phones are not yet rendered.
5. **Shared AR coordinate alignment is not implemented.** Different phones have independent AR
   origins. Planned: ARCore Cloud Anchors (plugin present) with a marker/manual-origin fallback.
   Until then, same-room players see their own AR world; game score syncs, spatial positions do not.
6. **"Nearby" discovery is not implemented** (no BLE/Wi-Fi Direct/NSD). Players connect via the
   4-letter room code or host-created room. The reference's nearby list is a deferred feature.
7. Backend match transitions (countdown/finish) are **lazy on read**, not driven by a background
   scheduler; fixed 3-minute matches; matchmaking is join-oldest-or-create (no skill buckets).

## C. Gameplay / content depth
8. Solo has 3 drone classes + one boss (Warden). The reference lists ~11 named bosses and 5 drone
   types; additional bosses/attack patterns are content work, not architecture blockers.
9. No audio (SFX/music/voice) yet; no haptics device call yet (the setting persists and gates
   flash FX; `APlayerController::PlayHapticEffect` is the intended hook).
10. No replay system, no Tag Cards, no podium 3D scene (podium is text), no kill-cam.
11. No season/battle-pass track UI; progression currently = levels + deterministic unlocks + dailies.
12. No IAP / shop checkout / rewarded ads. The backend has a small catalog; payments were
    intentionally not built (spec requires transparent, validated purchases — deferred rather than faked).
13. No loot boxes; Supply Drops from the reference are not implemented (avoids undisclosed odds).
14. No map-based no-play zones / speed lock; safety is handled via onboarding + settings + text.

## D. Assets / presentation
15. Assets are original Sculta hard-surface geometry with vertex/PBR-factor materials — clean and
    low-poly, but not high-fidelity sculpted/animated characters. No skeletal rigs; rotors/recoil
    are code-animated. Blender sculpt/retopo/bake pipeline was set up and used for optimization,
    but no high-poly sculpt pass was required for these mechanical assets.
16. LOD1 GLBs exist but are **not wired as UE LODs**; UE currently uses LOD0 only.
17. Materials are imported per asset folder (duplicate `gunmetal`/`polymer` assets across folders);
    a shared master-material/MI library is a cleanup task. Team tint currently changes the beam and
    loadout accent value; the imported `AccentEmissive` material is not yet parameterized for
    runtime color (needs a Material Parameter Collection or MID on the imported material).
18. No custom font, no custom icons (text/shape UI), no safe-zone widget, no screen-reader labels.
19. Niagara VFX not authored; current effects are engine mesh + dynamic material + light.

## E. Backend / ops
20. Dev JWT secret default if env unset — must be overridden in production (`.env`).
21. In-process rate limiting (single instance); for horizontal scale move to Redis-backed limits.
22. No CI/CD pipeline, no automated UE tests, no `cargo audit`/dependency scan run yet.
23. Docker Compose is for development; production needs managed Postgres/Redis, TLS, and a
    deployed API endpoint reachable from phones (the UE default points at `127.0.0.1:18080`,
    which on a phone means the phone itself — set `PhotonBackendClient.BaseURL` to the LAN/public
    host for device testing; see README).

## F. Environment notes
24. Sculta is used through `npx sculta-3d` (0.6.0); there is no `sculta` binary on PATH despite
    the brief assuming one.
25. The machine's existing Postgres/Redis containers use host ports 5433/6379; Photon uses
    15432/16379 to avoid conflict.
26. C: drive had ~75 GB free; JDK was installed into the project `tools/` folder (excluded from git).

## G. Rendering / look-dev (requirements 1–12) — added 2027-01-01
27. **No on-device render verification**: no ARCore phone connected, so `req_01..12_*.png`, bloom-mask coverage, camera color delta, shadow-direction error and GPU/frame timings are NOT measured. Tooling to capture/analyze is in `Scripts/device_render_checks.ps1` + `analyze_render_captures.py`.
28. **Camera-feed ACES bypass not implemented** (req 12 strict): the ARCore camera overlay is drawn pre-post on mobile (`GoogleARCoreXRCamera.cpp:88` → `GoogleARCorePassthroughCameraRenderer.cpp:248`), so the default ACES grade touches the camera. Bloom exclusion IS handled by threshold 1.2 > LDR camera. True tonemap bypass needs an after-tonemap composite/custom RDG pass + GPU-capture verification; not shipped blind to avoid breaking the AR feed.
29. **AO is procedural** (`*_AO.png` valley/crevice masks), not a true geometric bake of panel gaps; the req-4 "gap darker than panel in unlit AO render" acceptance needs a Blender AO/vertex-color bake or low-quality mobile SSAO verification.
30. **AR sun direction is the fixed 14° fallback**; the cross-platform `UARBasicLightEstimate` provides ambient color/intensity/kelvin but no directional vector. Color/intensity/temperature ARE estimate-driven and smoothed.
31. **Reflection capture not placed/built** in the empty arena map yet; materials are reflection-ready. No planar reflection and no mirrored-floor fake (optional in req 8).
32. **Clear-coat material exists** (`M_PhotonPaintClearCoat`, Clear-Coat shading model) but the scalar ClearCoat/Roughness pins were not auto-wired: UE 5.9 Python exposes no `MP_CLEAR_COAT` `EMaterialProperty`. Set the two defaults in the material editor and swap the material onto the blaster in the Armory viewer; AR gameplay uses the cheap two-lobe default-lit masters.
33. **LODs not yet wired into uassets.** 64 real LOD files (32× LOD1/LOD2, GLB+FBX) are in `assets_out/lods/` with measured tri counts, but `EditorStaticMeshLibrary.import_lod` returned `-1` for all 32 in a `-nullrhi` commandlet (FBX custom-LOD import needs existing LOD slots / interactive import). The 11 gameplay meshes currently render LOD0 only (≤9 028 tris). Wire via the editor LOD Import dialog (FBX paths in `assets_out/lods/<SourceFolder>_LOD1/2.fbx`) or the Static Mesh Editor Subsystem after creating LOD slots.
36. **Material assignment coverage:** the builder reassigned the 3 blaster bodies + the main-variant 4 parts + 4 drones (11 meshes). Compact/Long variant part meshes keep their imported glTF PBR materials (already valid). All 8 `M_Photon*` materials are saved with graphs; shaders compile at cook (in-commandlet compile is unavailable under `-nullrhi`).
34. **Sun-shaft sprite and volumetric-fog viewer pass** deferred; fog is disabled in AR (`r.Fog=0`, `r.VolumetricFog=0`).
35. Enabling `r.MobileHDR=True` (required for HDR emissive bloom) has a bandwidth cost; the 60/45 FPS target must be re-baselined on the target device (see PERFORMANCE_REPORT.md §Render).
