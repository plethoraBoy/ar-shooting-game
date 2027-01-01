# Convert every assets_out/lods/*.glb to a same-name .fbx for UE ImportLOD.
import bpy, os, glob
ROOT = r"F:\freelance projects\freelance projects\ar_shooting"
LOD = os.path.join(ROOT, "assets_out", "lods")
n = 0
for glb in glob.glob(os.path.join(LOD, "*.glb")):
    bpy.ops.object.select_all(action="SELECT"); bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.gltf(filepath=glb)
    for o in bpy.context.scene.objects:
        if o.type == "MESH" and o.data.users > 1:
            o.data = o.data.copy()
    fbx = glb[:-4] + ".fbx"
    bpy.ops.export_scene.fbx(filepath=fbx, use_selection=False,
                             object_types={"MESH"}, bake_anim=False,
                             mesh_smooth_type="FACE", add_leaf_bones=False)
    n += 1
print("FBX_CONVERTED", n)
