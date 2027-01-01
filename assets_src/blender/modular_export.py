# Modular blaster export: split each assembled blaster GLB into a receiver
# body + category parts (optic/emitter/grip/cell), each exported in the SAME
# coordinate frame so UE components at identity align perfectly.
# Also recenters standalone attachment GLBs for socket placement.
import bpy
import os
import json

ROOT = r"F:\freelance projects\freelance projects\ar_shooting"
SRC = os.path.join(ROOT, "assets_out", "glb")
OUT = os.path.join(ROOT, "assets_out", "glb_mod")
os.makedirs(OUT, exist_ok=True)

BLASTERS = ["blaster_main", "blaster_compact", "blaster_long"]

CATEGORIES = {
    "optic": ["optic", "rear_sight"],
    "emitter": ["barrel", "emitter"],
    "grip": ["grip", "foregrip"],
    "cell": ["energy_cell"],
}

def clear_scene():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    for block in (bpy.data.meshes, bpy.data.materials, bpy.data.cameras, bpy.data.lights):
        for item in list(block):
            block.remove(item)

def is_category(obj, keys):
    n = obj.name.lower()
    return any(k in n for k in keys)

def export_selected(path):
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True)

def socket_center_cm(obj):
    # World-space bounding box center of joined object, converted m -> cm.
    corners = [obj.matrix_world @ __import__("mathutils").Vector(c) for c in obj.bound_box]
    mn = [min(c[i] for c in corners) for i in range(3)]
    mx = [max(c[i] for c in corners) for i in range(3)]
    return [round((mn[i] + mx[i]) * 50.0, 1) for i in range(3)]  # midpoint*100/2

SOCKETS = {}

for blaster in BLASTERS:
    clear_scene()
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, blaster + ".glb"))
    def current_meshes():
        return [o for o in bpy.context.scene.objects if o.type == "MESH"]

    for o in current_meshes():
        if o.data.users > 1:
            o.data = o.data.copy()

    # Category parts first. Each join removes the member objects, so the
    # next category re-queries the live scene.
    for cat, keys in CATEGORIES.items():
        members = [o for o in current_meshes() if is_category(o, keys)]
        if not members:
            print("MOD_WARN no parts for", blaster, cat)
            continue
        bpy.ops.object.select_all(action="DESELECT")
        for o in members:
            o.select_set(True)
        bpy.context.view_layer.objects.active = members[0]
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        if len(members) > 1:
            bpy.ops.object.join()
        joined = bpy.context.view_layer.objects.active
        center = socket_center_cm(joined)
        SOCKETS[f"{blaster}_{cat}"] = center
        out = os.path.join(OUT, f"{blaster}_{cat}.glb")
        export_selected(out)
        print(f"MOD_PART {blaster}_{cat} parts={len(members)} socket_cm={center} bytes={os.path.getsize(out)}")

    # Body = every mesh object left after category extraction.
    body_members = current_meshes()
    bpy.ops.object.select_all(action="DESELECT")
    for o in body_members:
        o.select_set(True)
    bpy.context.view_layer.objects.active = body_members[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if len(body_members) > 1:
        bpy.ops.object.join()
    body = bpy.context.view_layer.objects.active
    out = os.path.join(OUT, f"{blaster}_body.glb")
    export_selected(out)
    print(f"MOD_BODY {blaster} parts={len(body_members)} bytes={os.path.getsize(out)}")

# Recenter standalone alternative attachments so UE can place them at sockets.
ALT = ["attach_optic", "attach_emitter_barrel", "attach_grip", "attach_energy_cell_xl", "attach_charm"]
for name in ALT:
    clear_scene()
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, name + ".glb"))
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
    bpy.ops.object.origin_set(type="ORIGIN_GEOMETRY", center="BOUNDS")
    out = os.path.join(OUT, name + "_centered.glb")
    export_selected(out)
    print(f"MOD_ALT {name} bytes={os.path.getsize(out)}")

with open(os.path.join(OUT, "sockets.json"), "w") as f:
    json.dump(SOCKETS, f, indent=2)
print("MODULAR_DONE")
