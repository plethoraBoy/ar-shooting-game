# Generate single-mesh LOD1 (~35%) and LOD2 (~12%) GLBs from the joined assets.
import bpy, os

ROOT = r"F:\freelance projects\freelance projects\ar_shooting"
SRC = os.path.join(ROOT, "assets_out", "glb_joined")
OUT = os.path.join(ROOT, "assets_out", "lods")
os.makedirs(OUT, exist_ok=True)

ASSETS = [
    "blaster_main", "blaster_compact", "blaster_long",
    "attach_optic", "attach_emitter_barrel", "attach_grip",
    "attach_energy_cell_xl", "attach_charm",
    "drone_scout", "drone_striker", "drone_bulwark", "drone_warden",
]
RATIOS = {"LOD1": 0.35, "LOD2": 0.12}

def clear():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)

for name in ASSETS:
    src = os.path.join(SRC, name + ".glb")
    if not os.path.exists(src):
        print("LOD_MISSING", src); continue
    for lod, ratio in RATIOS.items():
        clear()
        bpy.ops.import_scene.gltf(filepath=src)
        meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
        for o in meshes:
            if o.data.users > 1:
                o.data = o.data.copy()
        bpy.ops.object.select_all(action="DESELECT")
        for o in meshes:
            o.select_set(True)
        bpy.context.view_layer.objects.active = meshes[0]
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        if len(meshes) > 1:
            bpy.ops.object.join()
        obj = bpy.context.view_layer.objects.active
        before = len(obj.data.polygons)
        mod = obj.modifiers.new("LOD", "DECIMATE")
        mod.ratio = ratio
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.modifier_apply(modifier=mod.name)
        after = len(obj.data.polygons)
        out = os.path.join(OUT, f"{name}_{lod}.glb")
        bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=False)
        print(f"LOD_GEN {name}_{lod}: {before}->{after} tris ({ratio})")
print("LODS_DONE")
