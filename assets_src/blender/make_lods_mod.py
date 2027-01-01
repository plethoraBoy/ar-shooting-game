# LOD1/LOD2 for every modular part GLB (glb_mod), single joined mesh each.
import bpy, os
ROOT = r"F:\freelance projects\freelance projects\ar_shooting"
SRC = os.path.join(ROOT, "assets_out", "glb_mod")
OUT = os.path.join(ROOT, "assets_out", "lods")
os.makedirs(OUT, exist_ok=True)
RATIOS = {"LOD1": 0.35, "LOD2": 0.12}

def clear():
    bpy.ops.object.select_all(action="SELECT"); bpy.ops.object.delete(use_global=False)

files = [f for f in os.listdir(SRC) if f.endswith(".glb")]
for fn in files:
    base = fn[:-4]
    for lod, ratio in RATIOS.items():
        clear()
        bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, fn))
        meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
        if not meshes:
            continue
        for o in meshes:
            if o.data.users > 1: o.data = o.data.copy()
        bpy.ops.object.select_all(action="DESELECT")
        for o in meshes: o.select_set(True)
        bpy.context.view_layer.objects.active = meshes[0]
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        if len(meshes) > 1: bpy.ops.object.join()
        obj = bpy.context.view_layer.objects.active
        mod = obj.modifiers.new("LOD", "DECIMATE"); mod.ratio = ratio
        bpy.ops.object.modifier_apply(modifier=mod.name)
        out = os.path.join(OUT, f"{base}_{lod}.glb")
        bpy.ops.export_scene.gltf(filepath=out, export_format="GLB")
        print(f"MOD_LOD {base}_{lod} tris={len(obj.data.polygons)}")
print("MOD_LODS_DONE", len(files))
