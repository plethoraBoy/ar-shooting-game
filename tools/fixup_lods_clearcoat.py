# Import authored FBX LOD1/LOD2 into every /Game/Assets StaticMesh that has
# matching assets_out/lods/<SourceFolder>_LOD{1,2}.fbx, and wire ClearCoat.
import unreal, os

ROOT = r"F:\freelance projects\freelance projects\ar_shooting"
LOD_DIR = os.path.join(ROOT, "assets_out", "lods")
eal = unreal.EditorAssetLibrary
esl = unreal.EditorStaticMeshLibrary
mel = unreal.MaterialEditingLibrary

def log(m): unreal.log("PHOTON_FIXUP " + str(m))

# ---------------- LODs ----------------
assets = eal.list_assets("/Game/Assets", recursive=True)
log("asset packages found: %d" % len(assets))
lod_ok = 0; lod_skip = 0
for pkg in assets:
    mesh = eal.load_asset(pkg)
    if not isinstance(mesh, unreal.StaticMesh):
        continue
    parts = str(pkg).split("/")
    # /Game/Assets/<SourceFolder>/StaticMeshes/<SM_Name>
    folder = parts[3] if len(parts) > 3 else ""
    f1 = os.path.join(LOD_DIR, f"{folder}_LOD1.fbx")
    f2 = os.path.join(LOD_DIR, f"{folder}_LOD2.fbx")
    if not (os.path.exists(f1) and os.path.exists(f2)):
        lod_skip += 1
        continue
    try:
        r1 = esl.import_lod(mesh, 1, f1)
        r2 = esl.import_lod(mesh, 2, f2)
        eal.save_asset(str(pkg), only_if_is_dirty=False)
        lod_ok += 1
        log(f"LOD OK {folder}: idx1={r1} idx2={r2}")
    except Exception as e:
        log(f"LOD FAIL {folder}: {e}")
log(f"LOD summary imported={lod_ok} skipped(no files)={lod_skip}")

# ---------------- ClearCoat ----------------
coat_props = [n for n in dir(unreal.MaterialProperty) if "COAT" in n.upper() or "CLEAR" in n.upper()]
log("COAT_PROPS " + ",".join(coat_props))
try:
    cc_mat = eal.load_asset("/Game/Materials/M_PhotonPaintClearCoat")
    if cc_mat and coat_props:
        # Prefer exact names.
        def pick(*cands):
            for c in cands:
                if hasattr(unreal.MaterialProperty, c):
                    return getattr(unreal.MaterialProperty, c)
            for n in coat_props:
                if "ROUGH" in n: continue
                return getattr(unreal.MaterialProperty, n)
            return None
        coat_pin = pick("MP_CLEAR_COAT", "MP_ClearCoat")
        rough_pin = None
        for n in coat_props:
            if "ROUGH" in n.upper():
                rough_pin = getattr(unreal.MaterialProperty, n); break
        for expr in cc_mat.get_editor_property("expression_collection").expressions if hasattr(cc_mat, "expression_collection") else []:
            pname = ""
            try: pname = expr.get_editor_property("parameter_name")
            except Exception: pass
            if pname == "ClearCoat" and coat_pin is not None:
                mel.connect_material_property(expr, "", coat_pin)
                log("connected ClearCoat")
            if pname == "ClearCoatRoughness" and rough_pin is not None:
                mel.connect_material_property(expr, "", rough_pin)
                log("connected ClearCoatRoughness")
        try:
            mel.recompile_material(cc_mat)
        except Exception as e:
            log("clearcoat recompile deferred: %s" % e)
        eal.save_asset("/Game/Materials/M_PhotonPaintClearCoat")
except Exception as e:
    log("CLEARCOAT FAIL %s" % e)

log("FIXUP_DONE")
