#!/usr/bin/env python3
"""
Analyze REAL on-device captures from device_render_checks.ps1.

This never invents values: it computes image statistics from the PNGs in the
capture folder and parses gfxinfo.txt. If a required file is missing it records
null + "missing". The composite screenshot does not expose virtual-vs-camera
layers, so bloom/color numbers here are explicitly PROXY measurements; the
authoritative layer-exclusion proof needs a GPU frame capture (RenderDoc/AGI)
or the engine layer readback described in RENDER_NOTES.md.

Usage: python analyze_render_captures.py <capture_dir>
"""
import sys, os, json, re

def load_rgb(path):
    try:
        from PIL import Image
        import numpy as np
        im = Image.open(path).convert("RGB")
        return np.asarray(im, dtype="float32") / 255.0
    except Exception as e:
        print(f"  (cannot load {os.path.basename(path)}: {e})")
        return None

def bright_coverage(img, thresh=0.85):
    # HDR bloom appears on very bright / near-clipped emissive pixels.
    lum = 0.2126*img[...,0] + 0.7152*img[...,1] + 0.0722*img[...,2]
    return float((lum > thresh).mean())

def mean_color(img):
    return [round(float(x), 4) for x in img.reshape(-1,3).mean(0)]

def color_delta(a, b):
    # Center-crop comparison to reduce edge/UI influence; proxy for camera delta.
    import numpy as np
    h = min(a.shape[0], b.shape[0]); w = min(a.shape[1], b.shape[1])
    a = a[:h,:w]; b = b[:h,:w]
    ch, cw = h//4, w//4
    ac = a[ch:3*ch, cw:3*cw]; bc = b[ch:3*ch, cw:3*cw]
    mad = float(np.abs(ac-bc).mean())
    return {"center_mean_a": mean_color(ac), "center_mean_b": mean_color(bc),
            "mean_abs_delta_0_1": round(mad,4), "mean_abs_delta_0_255": round(mad*255,2)}

def parse_gfxinfo(path):
    out = {"available": os.path.exists(path)}
    if not out["available"]:
        return out
    txt = open(path, "r", errors="ignore").read()
    for key, pat in [
        ("frames_rendered", r"Total frames rendered:\s*(\d+)"),
        ("janky_frames", r"Janky frames:\s*(\d+)\s*\(([\d.]+)%\)"),
        ("p50_ms", r"50th percentile:\s*(\d+)ms"),
        ("p90_ms", r"90th percentile:\s*(\d+)ms"),
        ("p95_ms", r"95th percentile:\s*(\d+)ms"),
        ("p99_ms", r"99th percentile:\s*(\d+)ms"),
    ]:
        m = re.search(pat, txt)
        if m:
            out[key] = m.group(1) if key != "janky_frames" else {"count": m.group(1), "pct": m.group(2)}
    # Frame timeline percentile lines (newer devices).
    m = re.findall(r"(?:P50|50th).*?(\d+(?:\.\d+)?)\s*ms", txt)
    if m and "p50_ms" not in out:
        out["p50_ms_timeline"] = m[0]
    return out

def main():
    if len(sys.argv) < 2:
        print("usage: analyze_render_captures.py <capture_dir>"); sys.exit(1)
    d = sys.argv[1]
    report = {"capture_dir": d, "note": "Proxy image stats from composite screencaps; not layer-isolated."}

    def p(name): return os.path.join(d, name)

    bloom = p("req_11_bloom.png")
    if os.path.exists(bloom):
        img = load_rgb(bloom)
        if img is not None:
            report["req11_bloom"] = {"bright_pixel_coverage_thresh0.85": round(bright_coverage(img),5),
                                     "mean_color": mean_color(img)}
    else:
        report["req11_bloom"] = None

    aces = p("req_12_aces.png"); ref = p("camera_ref.png")
    if os.path.exists(aces) and os.path.exists(ref):
        a = load_rgb(aces); b = load_rgb(ref)
        if a is not None and b is not None:
            report["req12_camera_color_delta_PROXY"] = color_delta(a, b)
    else:
        report["req12_camera_color_delta_PROXY"] = None
        report["req12_note"] = "Need both req_12_aces.png and camera_ref.png from the same device."

    report["frame_timing_gfxinfo"] = parse_gfxinfo(p("gfxinfo.txt"))

    # Source-texture measured values (authoritative for req 3 and AO map stats).
    metrics = os.path.join(os.path.dirname(__file__), "..", "assets_out", "textures", "metrics.json")
    if os.path.exists(metrics):
        report["texture_metrics"] = json.load(open(metrics))

    out = os.path.join(d, "render_metrics.json")
    json.dump(report, open(out, "w"), indent=2)
    print(json.dumps(report, indent=2)[:4000])
    print("\nWrote", out)

if __name__ == "__main__":
    main()
