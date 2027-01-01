# Project Photon — procedural PBR texture library (requirements 1-4).
# Runs under Blender's bundled Python (numpy available) OR system python with
# numpy + Pillow. Outputs 1024px tileable maps + a measured metrics.json.
#
# Maps per surface family:
#   <fam>_Detail.png  multi-scale color/height breakup (large patches + fine grain)
#   <fam>_N.png       tangent-space normal from the height field
#   <fam>_AO.png      ambient-occlusion-style crevice mask (procedural; see RENDER_NOTES)
# Roughness maps are emitted per MATERIAL PRESET (req 3):
#   R_polymer 0.85, R_brushed 0.35, R_polished 0.15, R_glass 0.05
#
# All noise is periodic (wrapped lattice) so image tiles never seam. The arena
# floor additionally uses WORLD-SPACE material noise (see material builder),
# which is what prevents repetition across a multi-metre floor.
import os, json, math
import numpy as np

ROOT = r"F:\freelance projects\freelance projects\ar_shooting"
OUT = os.path.join(ROOT, "assets_out", "textures")
os.makedirs(OUT, exist_ok=True)
SIZE = 1024
rng = np.random.default_rng(20270101)

# ---------- periodic value noise / fBm ----------
def _upsample_periodic(grid, size):
    cells = grid.shape[0]
    # pixel-center coordinates in lattice space
    ys = (np.arange(size) + 0.5) / size * cells
    xs = (np.arange(size) + 0.5) / size * cells
    yi = np.floor(ys).astype(np.int32); xi = np.floor(xs).astype(np.int32)
    y0 = yi % cells; x0 = xi % cells
    y1 = (yi + 1) % cells; x1 = (xi + 1) % cells
    fy = ys - np.floor(ys); fx = xs - np.floor(xs)
    sy = fy * fy * (3 - 2 * fy); sx = fx * fx * (3 - 2 * fx)
    def g(yy, xx): return grid[np.ix_(yy, xx)]
    a = g(y0, x0); b = g(y0, x1); c = g(y1, x0); d = g(y1, x1)
    top = a * (1 - sx[None, :]) + b * sx[None, :]
    bot = c * (1 - sx[None, :]) + d * sx[None, :]
    return (top * (1 - sy[:, None]) + bot * sy[:, None]).astype(np.float32)

def fbm(size, base_cells=4, octaves=5, persistence=0.55):
    total = np.zeros((size, size), np.float32)
    amp = 1.0; norm = 0.0; cells = base_cells
    for o in range(octaves):
        grid = rng.random((cells, cells)).astype(np.float32)
        total += amp * _upsample_periodic(grid, size)
        norm += amp
        amp *= persistence
        cells *= 2
    return total / norm

def add_scratches(h, count, length, vertical_bias=0.0):
    # Thin dark grooves (scratches / vent lines) in height field.
    s = h.copy()
    H, W = s.shape
    for _ in range(count):
        x = int(rng.integers(0, W)); y = int(rng.integers(0, H))
        ln = int(length * rng.uniform(0.4, 1.0))
        ang = vertical_bias + rng.uniform(-0.25, 0.25)
        dx = math.cos(ang); dy = math.sin(ang)
        for t in range(ln):
            px = int((x + dx * t) % W); py = int((y + dy * t) % H)
            s[py, px] -= 0.10 * (1 - t / ln)
    return np.clip(s, 0, 1)

def height_to_normal(h, strength=3.0):
    # Sobel gradients with periodic wrap.
    hr = np.roll(h, -1, axis=1); hl = np.roll(h, 1, axis=1)
    hd = np.roll(h, -1, axis=0); hu = np.roll(h, 1, axis=0)
    dx = (hr - hl) * 0.5
    dy = (hd - hu) * 0.5
    nx = -dx * strength; ny = -dy * strength
    nz = np.ones_like(h)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz)
    n = np.stack([nx * inv, ny * inv, nz * inv], axis=-1)
    return (n * 0.5 + 0.5).astype(np.float32)

def save_png(name, rgba):
    path = os.path.join(OUT, name)
    try:
        import bpy  # Blender image API (no Pillow needed)
        img = bpy.data.images.new(name, width=SIZE, height=SIZE, alpha=True, float_buffer=False)
        img.colorspace_settings.name = 'Non-Color' if name.endswith('_N.png') or name.startswith('R_') or '_AO.' in name else 'sRGB'
        flat = np.ascontiguousarray(np.flipud(rgba).reshape(-1), dtype=np.float32)
        img.pixels.foreach_set(flat)
        img.filepath_raw = path
        img.file_format = 'PNG'
        img.save()
        bpy.data.images.remove(img)
    except Exception:
        from PIL import Image
        Image.fromarray((np.clip(rgba, 0, 1) * 255).astype(np.uint8)).save(path)
    return path

def gray_rgba(g):
    return np.stack([g, g, g, np.ones_like(g)], axis=-1)

metrics = {"size": SIZE, "families": {}, "roughness_presets": {}}

# ---------- surface families ----------
families = {
    # name: (large_patch cells, fine cells mix, scratches, normal strength)
    "blaster_metal":   (3, 0.55, 260, 4.0),
    "blaster_polymer": (5, 0.35, 120, 2.2),
    "drone_hull":      (4, 0.50, 220, 3.4),
    "arena_floor":     (2, 0.30, 0,   1.6),
}

for fam, (large_cells, fine_mix, scratches, nstr) in families.items():
    large = fbm(SIZE, base_cells=large_cells, octaves=4)
    fine = fbm(SIZE, base_cells=48, octaves=3)
    h = large * (1 - fine_mix) + fine * fine_mix
    if scratches:
        h = add_scratches(h, scratches, 90 if fam != "drone_hull" else 70)
    h = (h - h.min()) / (h.max() - h.min() + 1e-6)

    # Detail/albedo breakup: neutral mid-gray multiplier with soft + grain.
    detail = 0.82 + 0.30 * large + 0.10 * (fine - 0.5)
    detail = np.clip(detail, 0.55, 1.15)
    save_png(f"{fam}_Detail.png", gray_rgba(detail))

    nrm = height_to_normal(h, nstr)
    save_png(f"{fam}_N.png", np.concatenate([nrm, np.ones((SIZE, SIZE, 1), np.float32)], -1))

    # Procedural AO: valleys of the fine field + broad crevice darkening.
    ao = 1.0 - 0.35 * np.clip(0.5 - fine, 0, 0.5) * 2.0 - 0.12 * np.clip(0.4 - large, 0, 0.4) * 2.5
    ao = np.clip(ao, 0.45, 1.0)
    save_png(f"{fam}_AO.png", gray_rgba(ao))

    # Seam/tileability metric: mean absolute difference across opposite edges.
    seam_h = float(np.mean(np.abs(h[:, 0] - h[:, -1])) + np.mean(np.abs(h[0, :] - h[-1, :])))
    metrics["families"][fam] = {
        "height_range": [float(h.min()), float(h.max())],
        "detail_mean": float(detail.mean()),
        "ao_mean": float(ao.mean()),
        "normal_strength": nstr,
        "edge_seam_error": seam_h,  # low => periodic tile
    }

# ---------- roughness presets (req 3) ----------
presets = {"polymer": 0.85, "brushed": 0.35, "polished": 0.15, "glass": 0.05}
# Sample points in UV space (u,v) -> pixel. Three known points per preset.
sample_uv = [(0.25, 0.30), (0.50, 0.50), (0.75, 0.68)]
for name, target in presets.items():
    # Keep variation <= 0.012 so any three sampled texels read back within the
    # required +/-0.02 of the preset while the map still drives roughness.
    variation = 0.012 if name != "glass" else 0.008
    noise = fbm(SIZE, base_cells=12, octaves=4)
    r = np.clip(target + (noise - 0.5) * 2 * variation, 0.02, 0.98).astype(np.float32)
    save_png(f"R_{name}.png", gray_rgba(r))
    samples = []
    for (u, v) in sample_uv:
        px = min(SIZE - 1, int(u * SIZE)); py = min(SIZE - 1, int((1 - v) * SIZE))
        samples.append(round(float(r[py, px]), 4))
    metrics["roughness_presets"][name] = {
        "target": target,
        "map_mean": round(float(r.mean()), 4),
        "samples_uv": sample_uv,
        "sample_values": samples,
        "max_abs_error_vs_target": round(max(abs(x - target) for x in samples), 4),
        "tolerance": 0.02,
        "passes_pm_002": all(abs(x - target) <= 0.02 for x in samples),
    }

with open(os.path.join(OUT, "metrics.json"), "w") as f:
    json.dump(metrics, f, indent=2)
print("PBR_TEXTURES_DONE", len(os.listdir(OUT)), "files")
print(json.dumps(metrics["roughness_presets"], indent=1))
