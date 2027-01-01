import unreal
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
names = ["M_PhotonMetal","M_PhotonPolymer","M_PhotonGlass","M_PhotonDroneHull",
         "M_PhotonArenaFloor","M_PhotonPaintClearCoat","M_PhotonEmissiveCyan","M_PhotonEmissiveAmber"]
for n in names:
    p = "/Game/Materials/" + n
    m = eal.load_asset(p)
    if not m:
        unreal.log_error("DIAG missing " + n); continue
    try:
        exprs = []
        try:
            exprs = list(m.get_editor_property("expression_collection").expressions)
        except Exception:
            exprs = list(getattr(m, "expressions", []) or [])
        unreal.log_warning("DIAG %s expressions=%d" % (n, len(exprs)))
        mel.recompile_material(m)
        unreal.log_warning("DIAG %s RECOMPILE_OK" % n)
        eal.save_asset(p)
    except Exception as e:
        unreal.log_error("DIAG %s RECOMPILE_FAIL: %s" % (n, e))
unreal.log_warning("DIAG_DONE")
