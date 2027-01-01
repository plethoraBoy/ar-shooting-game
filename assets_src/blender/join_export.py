# Join each multi-part GLB into ONE mesh (materials kept as slots) so UE
# Interchange imports a single StaticMesh per asset. Run:
#   blender.exe --background --python assets_src/blender/join_export.py
import bpy
import os
import sys

ROOT = r"F:\freelance projects\freelance projects\ar_shooting"
SRC_DIR = os.path.join(ROOT, "assets_out", "glb")
OUT_DIR = os.path.join(ROOT, "assets_out", "glb_joined")
os.makedirs(OUT_DIR, exist_ok=True)

ASSETS = [
    "blaster_main", "blaster_compact", "blaster_long",
    "attach_optic", "attach_emitter_barrel", "attach_grip",
    "attach_energy_cell_xl", "attach_charm",
    "drone_scout", "drone_striker", "drone_bulwark", "drone_warden",
]

def clear_scene():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    for block in (bpy.data.meshes, bpy.data.materials, bpy.data.cameras, bpy.data.lights):
        for item in list(block):
            block.remove(item)

for name in ASSETS:
    src = os.path.join(SRC_DIR, name + ".glb")
    if not os.path.exists(src):
        print(f"JOIN_SKIP missing {src}")
        continue
    clear_scene()
    bpy.ops.import_scene.gltf(filepath=src)
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not meshes:
        print(f"JOIN_FAIL {name}: no mesh objects after import")
        continue
    # Apply world transforms, then join into one mesh object.
    bpy.ops.object.select_all(action="DESELECT")
    for obj in meshes:
        # Sculta reuses mesh data across parts (multi-user); copy so
        # transform-apply/join operate per-object.
        if obj.data.users > 1:
            obj.data = obj.data.copy()
        obj.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if len(meshes) > 1:
        bpy.ops.object.join()
    joined = bpy.context.view_layer.objects.active
    mats = [m.name if m else "None" for m in joined.data.materials]
    polys = len(joined.data.polygons)
    verts = len(joined.data.vertices)
    out = os.path.join(OUT_DIR, name + ".glb")
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=False)
    size = os.path.getsize(out)
    print(f"JOINED {name}: objects={len(meshes)} verts={verts} polys={polys} mats={mats} bytes={size}")

print("JOIN_DONE")
