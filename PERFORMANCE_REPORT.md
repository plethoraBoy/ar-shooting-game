# PERFORMANCE REPORT — Project Photon

Honesty note: no physical Android device was connected, so on-device frame times, thermals,
memory, and battery are **not measured**. This report records the static budgets, asset
complexity, and the profiling plan. Numbers from the asset pipeline are measured on disk/Blender.

## 1. Asset complexity (measured)
| Asset | Triangles (full) | LOD1 (~0.35 decimate) | Notes |
|---|---:|---:|---|
| blaster_main | 1,476 | 525 | 23 named parts, 5 materials |
| blaster_compact | 1,128 | 401 | 18 parts |
| blaster_long | 1,608 | 562 | 26 parts |
| attach_optic / emitter / grip / cell / charm | 556 / 500 / 312 / 564 / 968 | 196 / 176 / 111 / 196 / 338 | small props |
| drone_scout | 3,468 | 1,209 | 24 parts |
| drone_striker | 2,268 | 786 | 29 parts |
| drone_bulwark | 4,928 | 1,710 | 33 parts |
| drone_warden | 9,028 | 3,141 | 38 parts, boss |

Worst case on screen in a late Solo wave: ~1 boss (9k tris) + ~8 drones (avg ~3k) ≈ **33k tris**
plus blaster (~1.5k) — comfortably inside mobile budgets. Draw-call count is the bigger risk
because each named part imports as a separate material slot/section; the modular blaster draws
~5 components × few sections. LOD1 meshes exist but **UE LOD wiring is not yet configured**
(the `_LOD1.glb` files are not imported as LODs — recorded as follow-up).

Texture memory: Sculta/Blender exports are **vertex/color material only — no texture maps**, so
texture memory is near zero in this slice (a deliberate mobile-friendly choice; baked maps are a
later quality pass).

## 2. Rendering / project settings applied
- `r.MobileHDR=False` (forward mobile, lower bandwidth).
- `r.MobileMSAA=1` (rely on TAA/resolve; MSAA off for bandwidth).
- Auto-exposure off (template default).
- Blaster FX meshes cast no shadows; drone meshes are the only shadow casters and the scene has
  no explicit dynamic shadow-casting light (AR + unlit-ish materials), so shadow cost is minimal.
- Blaster beam/flash/impact reuse a small set of static mesh components (no spawn/destroy per shot).

## 3. CPU / gameplay budgets by construction
- No per-frame `GetAllActorsOfClass` in Tick (only on match start/quit).
- Backend room poll at 0.5 Hz (2 s); UI text refresh 0.35 s in lobby, 0.6 s menu; HUD updates every frame but only sets text/bar percent (cheap).
- Drones use simple hover math; no physics simulation (kinematic move + overlap-free traces).
- Shot trace is a single ray against visibility channel.
- Object pooling: FX components are pooled on the blaster; drones are spawned/destroyed per wave
  (wave sizes ≤ ~20; acceptable, but a drone pool is the planned optimization if profiling shows hitches).

## 4. Memory / package size
- Code-only Android APK from UBT: ~122 MB (contains unstripped-ish native lib; the cooked
  package size is recorded in `PACKAGE_REPORT.md`).
- Native `.so` 483 MB unstripped with symbols; `-nodebuginfo` was passed to packaging and
  `Photon_Symbols_v1` holds symbols separately. Shipping config + symbol upload would shrink
  the distributed lib substantially.
- Content is tiny (low-poly meshes, no textures/audio yet).

## 5. Profiling plan once a device is connected
1. `adb shell dumpsys gfxinfo com.photon.arlasertag` and UE `stat unit` / `stat gpu` via
   development console or `adb shell am broadcast` UE commands.
2. Record: frame time (target 16.7 ms / 60 FPS on capable ARCore devices; 33 ms fallback),
   GPU time, memory (`dumpsys meminfo`), PSS, thermal throttling, battery drain over 15 min.
3. Use AGI/RenderDoc or Snapdragon Profiler if available; check overdraw from AR background +
   transparent rotor discs.
4. Validate ARCore resolution/frame rate and thermal after 20-minute Solo runs.
5. Wire LOD1 into UE LOD groups; merge material sections / use a single atlas if draw calls exceed budget.

## 6. Known performance risks (not yet measured)
- First cook shader compile time (one-time, machine-bound).
- Many UMG text blocks updating via `SetText` every frame in HUD (only ~8 blocks; fine, but
  should move to property bindings if expanded).
- AR camera background composition cost is engine/ARCore-side.
- No audio yet (audio can add decode/voice cost later).
