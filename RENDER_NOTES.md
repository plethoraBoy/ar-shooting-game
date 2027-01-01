# RENDER_NOTES — Project Photon AR Look-Dev (Requirements 1–12)

Last updated: 2027-01-01.

## 0. Verification honesty (read first)

The task requires an on-device frame (`req_01_noise.png` … `req_12_aces.png`) and
measured values per requirement. **No Android device was connected to this
machine during the work** (`adb devices -l` → empty, checked twice). Therefore:

- No `req_*.png` exist yet and **none were fabricated**.
- On-device frame times, shadow-direction error, bloom-mask coverage, and
  camera-feed color delta are **not measured**; the capture + analysis tooling to
  produce them is provided (`Scripts/device_render_checks.ps1`,
  `Scripts/analyze_render_captures.py`).
- What IS verified here: texture generation + CPU-side texel measurements
  (`assets_out/textures/metrics.json`), C++ compilation (see build logs), and the
  Android package pipeline (`PACKAGE_REPORT.md`). Material graph construction is
  scripted (`tools/build_render_materials.py`) and must be run + log-checked; its
  visual result is device/editor-pending.

Status legend: **AUTHORED** = files/code written · **BUILT** = compiles/packages ·
**DEVICE** = needs phone capture · **BLOCKED** = cannot complete without device/decision.

---

## 1. Highest-risk item: camera feed vs post-processing (req 11 & 12)

Engine-source evidence (UE 5.9.0, `E:\Unreal\UE_5.9`):

- `GoogleARCoreXRCamera::PostRenderBasePassMobile_RenderThread`
  (`Engine/Plugins/Runtime/AR/Google/GoogleARCore/Source/GoogleARCoreBase/Private/GoogleARCoreXRCamera.cpp:88`)
  calls `PassthroughRenderer->RenderVideoOverlay_RenderThread(...)`.
- The overlay is a full-screen material draw
  (`GoogleARCorePassthroughCameraRenderer.cpp:343`, `RenderVideoOverlayWithMaterial:248`)
  executed **right after the mobile base pass — before the mobile post chain
  (bloom/tonemap)**. It writes `CW_RGB` with depth test `CF_DepthNearOrEqual`
  (`:294-295`), so the camera is the background of the same HDR/LDR scene color.

Consequences and chosen approach:

- **Bloom (req 11) — solvable correctly without a custom pass.** The camera
  texture is LDR (≤1). Setting the bloom threshold **above 1.0**
  (`BloomThreshold=1.2` in the RenderDirector post component +
  `r.BloomQuality=3`) means camera/bright-real-world pixels can never cross the
  threshold; only virtual HDR emissives (laser/muzzle/core set to intensity 3+)
  do. Mobile bloom is half-resolution (`r.Mobile.BloomScale=0.5`).
  *Device check still required for the bloom-mask coverage number.*
- **ACES (req 12) — true camera bypass NOT achieved by config.** Because the
  camera is in scene color before tonemapping, the default ACES filmic pass
  grades the camera too. The task's accepted alternative is "composite the
  tonemapped virtual layer over the camera after tonemapping, or tag the camera
  to bypass." That requires either (a) an engine/renderer RDG change to draw the
  passthrough overlay **after** tonemap, or (b) a virtual-only layer + composite
  SceneViewExtension. Both are renderer-level, cannot be safely validated
  without a device + GPU capture, and shipping them blind risks breaking the AR
  feed (explicitly forbidden). **Decision: keep the proven engine overlay path
  (do not modify engine), accept a mild shared ACES grade for this build, and
  record true bypass as BLOCKED/device+renderer work.** Do not claim the
  camera color-delta tolerance is met. The analysis script computes a PROXY
  center-crop delta from `req_12_aces.png` vs `camera_ref.png`; the authoritative
  proof is an AGI/RenderDoc layer capture or the custom pass readback.

---

## 2. Requirement-by-requirement status

| Req | What was implemented | Status |
|---|---|---|
| 1 Noise breakup | 4 periodic fBm detail/height maps (large patches + fine grain), 1024²; floor uses a dedicated map + material UV tiling of stochastic noise (no obvious repeat). Edge-seam error measured 0.0014–0.0066 (low). | AUTHORED textures · material DEVICE |
| 2 Normal maps | Tangent-space normals from height (Sobel, strength 1.6–4.0) for metal/polymer/drone/floor; imported as TC_NORMALMAP; wired to MP_NORMAL. | AUTHORED · DEVICE |
| 3 Roughness presets | `R_polymer 0.85`, `R_brushed 0.35`, `R_polished 0.15`, `R_glass 0.05`; texture-driven. Three UV samples per preset measured within ±0.0061 (req ±0.02). | **MEASURED (source texels)** · material readback DEVICE |
| 4 AO | `*_AO.png` crevice maps wired to MP_AMBIENT_OCCLUSION and multiplied into base color. **Caveat:** these are procedural curvature/valley masks, not a true geometric bake of panel gaps. A real panel-gap AO bake (Blender AO/vertex-color) is the next step; the acceptance "gap darker than panel in unlit AO render" is therefore only partially addressed. | PARTIAL · DEVICE |
| 5 AR sun + shadows | `APhotonRenderDirector` drives sun color/intensity/temperature from `UARBasicLightEstimate` (real ARCore estimate), smoothed; **direction uses fixed 14° fallback** because the cross-platform estimate exposes no directional vector. 1 cascade, shadow distance **700 cm**, 1024 shadow map; blaster meshes cast no shadow; drones cast; floor receives. | CODE · BUILD pending · DEVICE shadow match |
| 6 Production meshes / LOD | All actors load `/Game/Assets/SM_*` (no engine primitives at runtime when cooked; primitives are only fallback if a cook is missing assets). LOD0 tris: blasters 1128–1608, drones 2268–9028. **LOD source files generated**: 32 bases × LOD1 (~35%) + LOD2 (~12%) as GLB **and FBX** in `assets_out/lods/` with measured tri counts (e.g. Warden 9028→3158→1082; Main blaster 1476→516→191). **Automated `EditorStaticMeshLibrary.import_lod` returned -1 for all 32 in the `-nullrhi` commandlet** (the FBX LOD slot path needs pre-existing LOD slots / interactive import), so the LODs are NOT yet wired into the uassets. Remaining: in editor, for each SM use LOD Import on LOD1/2 with these FBX, or run the reduction API with explicit LOD slots. Device LOD-switch capture pending. | MESHES+LOD FILES DONE · in-engine LOD WIRING BLOCKED · DEVICE |
| 7 Clear coat (viewer only) | `M_PhotonPaintClearCoat` created with shading model **Clear Coat** + flake detail. The Python `EMaterialProperty` enum in 5.9 exposes **no `MP_CLEAR_COAT` pin**, so the ClearCoat/Roughness scalar nodes were not auto-connected (logged "clearcoat pins skipped"); set Clear Coat=1 / Roughness=0.08 on the material node in the editor (2 clicks). AR gameplay uses `M_PhotonMetal/Polymer` (cheap two-lobe default-lit). Viewer scene = Armory preview pose; swap the clear-coat material onto the blaster there (follow-up). | MATERIAL+SHADING MODEL AUTHORED · scalar wiring + viewer swap PENDING · DEVICE |
| 8 Reflections | Materials are metallic/specular-ready; a `SphereReflectionCapture` should be placed around the arena and built (editor step; builder script does not create the capture yet). No planar reflection. Optional mirrored floor fake is deferred. | PARTIAL · DEVICE |
| 9 Atmospheric depth | Drone material graph includes Distance node → desaturation (14 m range) + depth fade hook; floor material separate. No volumetric fog in AR (`r.Fog=0`, `r.VolumetricFog=0`); fog allowed only in offline viewer. Sun-shaft sprite deferred (mobile cost). | MATERIAL AUTHORED · DEVICE |
| 10 Motion blur off | `MotionBlurAmount=0` + `MotionBlurMax=0` (post component), `r.MotionBlurQuality=0`, `r.DefaultFeature.MotionBlur=False`. No replay pass exists yet. | CONFIG+CODE · DEVICE confirm |
| 11 Emissive bloom virtual-only | Threshold 1.2 > camera LDR; emissive materials intensity 3; half-res mobile bloom. | CONFIG+CODE · mask coverage DEVICE |
| 12 ACES virtual-only | ACES remains the project tonemapper; **camera bypass NOT implemented** (see §1). Shared grade for now; delta tolerance not claimed. | BLOCKED for strict acceptance |

---

## 3. Files added/changed for rendering

- `assets_src/blender/generate_pbr_textures.py` → `assets_out/textures/*.png` + `metrics.json`
- `tools/build_render_materials.py` — import textures, build `M_Photon*`, assign slots, configure LODs
- `Photon/Source/Photon/PhotonRenderDirector.{h,cpp}` — sun/light-estimate, shadows, post, arena floor
- `Photon/Source/Photon/PhotonGameMode.cpp` — spawns the render director
- `Photon/Config/DefaultEngine.ini` — MobileHDR on, bloom/motion-blur/shadow/fog cvars
- `Scripts/device_render_checks.ps1`, `Scripts/analyze_render_captures.py`

## 4. Exact settings

- Shadow: `DynamicShadowCascades=1`, `DynamicShadowDistanceMovableLight=700 cm`,
  `ShadowDistanceFadeoutFraction=0.15`, `r.Shadow.MaxResolution=1024`.
- Sun fallback: elevation 14°, yaw −35°, intensity 3.0, warm-white; estimate maps
  lumens/900 clamped 0.8–6.0; warm tint lerp 0.35 below 4500 K; smoothing 3 s⁻¹.
- Bloom: threshold 1.2, intensity 0.85, size 0.35, `r.Mobile.BloomScale=0.5`.
- Floor: 420 cm plane, placed from screen point (0.5, 0.74) AR ray, +0.5 cm offset.
- Texture budget: 1024² per unique material family; normal maps TC_NORMALMAP (BC5/ASTC),
  roughness/AO TC_GRAYSCALE/MASKS; no texture exceeds 1024.

## 5. Measured source-texture values (real, from metrics.json)

Roughness three-point samples (target / max abs error):
- polymer 0.85 → samples 0.8541/0.8545/0.8484, max err **0.0045**
- brushed 0.35 → 0.3507/0.3502/0.3450, max err **0.0050**
- polished 0.15 → 0.1561/0.1439/0.1475, max err **0.0061**
- glass 0.05 → 0.0521/0.0470/0.0488, max err **0.0030**

Periodic-noise edge seam error (lower = less tile seam): metal 0.0066, polymer 0.0037,
drone 0.0027, floor 0.0014 (on a 0–1 height scale).

## 6. Device verification procedure (when a phone is connected)

```powershell
# 1) install latest package and run guided captures
powershell -ExecutionPolicy Bypass -File Scripts\device_render_checks.ps1 `
  -Install -ApkPath dist\Android_ASTC\Photon-arm64.apk
# 2) compute proxy metrics + gfxinfo frame times
python Scripts\analyze_render_captures.py artifacts\device_captures\<timestamp>
```
For authoritative req 11/12 layer proof, attach AGI (Android GPU Inspector) or
RenderDoc and capture one frame; inspect the camera overlay pass vs post passes.
Frame-time target: 60 FPS (16.7 ms), floor 45 FPS (22.2 ms); record per effect group
in `PERFORMANCE_REPORT.md` from `gfxinfo.txt` percentiles.

## 6b. Material compile fix (verified in editor)
First material build shipped with TextureSample nodes left at `SamplerType=Color` while the
imported textures use `TC_MASKS` (AO) and `TC_GRAYSCALE` (roughness). The cook/editor compiler
rejected every textured material:
```
(Node TextureSample) Sampler type is Color, should be Masks for ..._AO
(Node TextureSample) Sampler type is Color, should be Linear Grayscale for R_brushed
Failed to compile Material ... Default Material will be used in game.
```
Fix in `tools/build_render_materials.py::tex_sample`: set the node sampler type from the
texture compression (`TC_NORMALMAP→Normal`, `TC_MASKS→Masks`, `TC_GRAYSCALE→LinearGrayscale`,
else Color). Materials were deleted and rebuilt, then recompiled in a render-enabled
commandlet (`-AllowCommandletRendering`): **no "Failed to compile"/sampler errors**
(`diag2.log`, `DIAG_DONE`). Package #3 was built BEFORE this fix and its log shows the
fallback warnings — use package #4 (or later), which cooks the corrected materials.

## 7. Explicit non-claims

- No on-device frame or frame-time number in this document is measured.
- The camera feed is NOT proven to bypass ACES; req 12 strict acceptance is open.
- AO is procedural, not a geometric panel-gap bake.
- Reflection capture placement/build and the loadout clear-coat MI swap are not yet wired.
- LOD switching is configured but not visually confirmed on device.
