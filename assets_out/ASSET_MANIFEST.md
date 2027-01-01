# Project Photon — Asset Manifest (Agent 6: 3D / Blender / Sculta)

All assets below are **original** (built from primitives in `.sculta` sources; no reference-game assets).
Every number in this file comes from a command that was actually run:

- Sculta: `npx -y sculta-3d eval --strict --scene --out <name>.glb --render <name>.png --json <name>.sculta`
  and `npx -y sculta-3d lint --strict --scene --json <name>.sculta` for every asset.
- Blender 5.3 headless: `blender.exe --background --python assets_src/blender/refine_assets.py`
  (full log: `assets_out/blender_log.txt`, exit 0, `REFINE_DONE`).
  Poly counts + bounding boxes below are the Blender log values (metres, Z-up as modelled).

## Strict / lint results

- **sculta eval --strict: PASS (exit 0, `ok:true`, all parts watertight) for all 12 assets.**
- sculta lint: exit 0 for all 12, but `clean:false` — the only finding type is
  "parts volumetrically interpenetrate (add clearance or boolean-union)". That is by design:
  named parts are separate meshes intentionally seated into each other (grip into receiver,
  cells into receiver sides, rotors on hubs, …) instead of boolean-unioning into one mesh,
  which would lose the named-part structure. Finding counts: blaster_main 28, blaster_compact 20,
  blaster_long 29, attach_optic 8, attach_emitter_barrel 8, attach_grip 7, attach_energy_cell_xl 8,
  attach_charm 1, drone_scout 21, drone_striker 27, drone_bulwark 37, drone_warden 40.
- Known cosmetic issue: `drone_warden.glb` contains two material slots both named
  `AccentEmissive` (identical cyan emissive definition, kept separate by the exporter).

## Assets

| Asset | Parts (sculta) | Polys (Blender) | LOD1 polys (Decimate 0.35) | BBox size m (X×Y×Z) | GLB bytes | Materials |
|---|---|---|---|---|---|---|
| blaster_main | 23 | 1476 | 525 | 0.468×0.076×0.213 | 160948 | gunmetal, polymer, vent_dark, optic_glass, AccentEmissive |
| blaster_compact | 18 | 1128 | 401 | 0.305×0.081×0.215 | 136492 | gunmetal, polymer, vent_dark, optic_glass, AccentEmissive |
| blaster_long | 26 | 1608 | 562 | 0.682×0.088×0.212 | 169756 | gunmetal, polymer, vent_dark, optic_glass, AccentEmissive |
| attach_optic | 9 | 556 | 196 | 0.109×0.052×0.093 | 42508 | gunmetal, polymer, optic_glass, AccentEmissive |
| attach_emitter_barrel | 7 | 500 | 176 | 0.261×0.050×0.060 | 35396 | gunmetal, polymer, optic_glass, AccentEmissive |
| attach_grip | 6 | 312 | 111 | 0.070×0.044×0.114 | 49816 | gunmetal, polymer, vent_dark, AccentEmissive |
| attach_energy_cell_xl | 7 | 564 | 196 | 0.165×0.060×0.067 | 23900 | gunmetal, polymer, AccentEmissive |
| attach_charm | 4 | 968 | 338 | 0.057×0.054×0.047 | 31100 | gunmetal, charm_gold, AccentEmissive |
| drone_scout | 24 | 3468 | 1209 | 0.282×0.282×0.145 | 85272 | gunmetal, polymer, rotor_disc (α), EyeEmissive |
| drone_striker | 29 | 2268 | 786 | 0.378×0.358×0.168 | 109956 | gunmetal, polymer, armor_light, rotor_disc (α), EyeEmissive, AccentEmissive |
| drone_bulwark | 33 | 4928 | 1710 | 0.498×0.492×0.173 | 139056 | gunmetal, polymer, armor_light, rotor_disc (α), EyeEmissive, AccentEmissive |
| drone_warden | 38 | 9028 | 3141 | 0.644×0.636×0.391 | 193544 | gunmetal, polymer, armor_light, rotor_disc (α), EyeEmissive, AccentEmissive (×2 slots) |

Blasters: `AccentEmissive` = cyan emissive (UE team-tintable), `optic_glass` = emissive lens,
`gunmetal` = metallic receiver/barrel, `polymer` = matte furniture, `vent_dark` = vent bands.
Drones: `EyeEmissive` = amber/red emissive eye & barrel tips, `AccentEmissive` = cyan core/ring nodes,
`rotor_disc` = translucent (alpha 0.45) rotor discs, `armor_light` = light armor plates.

## Files per asset

For every asset `<name>` in the table above:

- Source: `assets_src/sculta/<name>.sculta`
- GLB (strict): `assets_out/glb/<name>.glb`
- LOD1 GLB (Blender Decimate 0.35): `assets_out/glb/<name>_LOD1.glb`
- FBX (full-res, Blender): `assets_out/fbx/<name>.fbx`
- Preview PNG (sculta `--render`, quad view): `assets_out/preview/<name>.png`

LOD1 bytes: blaster_main 47852, blaster_compact 36612, blaster_long 50268, attach_optic 15856,
attach_emitter_barrel 13112, attach_grip 12236, attach_energy_cell_xl 12356, attach_charm 12136,
drone_scout 47148, drone_striker 50376, drone_bulwark 70812, drone_warden 97792.
FBX bytes: blaster_main 104620, blaster_compact 84988, blaster_long 113372, attach_optic 45580,
attach_emitter_barrel 40396, attach_grip 37308, attach_energy_cell_xl 39788, attach_charm 41372,
drone_scout 128444, drone_striker 124956, drone_bulwark 178220, drone_warden 260524.

## Pipeline notes

- Axis convention in sources: X forward (muzzle +X), Y width, Z up, metres.
  Blaster pivots are near receiver centre; drone pivots at body centre, Z=0 near lowest part.
- `assets_src/blender/refine_assets.py` imports each GLB, bakes world transforms into mesh data
  (per-object mesh copies — Sculta dedupes identical parts into shared mesh data, so this matters),
  recalculates normals, prints bbox/poly counts, exports FBX, then Decimate (0.35) LOD1 GLB per asset.
  Run headless; log captured to `assets_out/blender_log.txt` (exit 0).
- Nothing unfinished: all 12 requested assets (3 blasters, 5 attachments, 3 drones + Warden boss)
  passed strict eval and have GLB + LOD1 + FBX + preview on disk.
