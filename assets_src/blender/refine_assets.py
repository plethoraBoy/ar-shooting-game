"""Project Photon asset refinement (headless Blender).

For every GLB in assets_out/glb/ (excluding *_LOD1.glb):
  - import via glTF importer
  - bake world transforms into mesh data, recalc normals (bmesh)
  - print bbox (world, metres) + polygon counts
  - export FBX copy to assets_out/fbx/<name>.fbx
  - duplicate, apply Decimate modifier ratio 0.35, export
    assets_out/glb/<name>_LOD1.glb

Run: blender.exe --background --python refine_assets.py
"""
import bpy
import bmesh
import sys
from pathlib import Path
from mathutils import Matrix, Vector

try:
    SCRIPT = Path(__file__).resolve()
except NameError:
    SCRIPT = Path.cwd() / "assets_src" / "blender" / "refine_assets.py"
ROOT = SCRIPT.parents[2]
GLB_DIR = ROOT / "assets_out" / "glb"
FBX_DIR = ROOT / "assets_out" / "fbx"
FBX_DIR.mkdir(parents=True, exist_ok=True)
DECIMATE_RATIO = 0.35


def mesh_objects():
    return [o for o in bpy.context.scene.objects if o.type == "MESH"]


def bake_transforms(objs):
    """Bake each object's world matrix into its mesh data, reset transforms.

    Sculta GLB deduplicates identical parts into shared mesh data with
    per-node compensating transforms (incl. matrix_parent_inverse), so:
    capture world matrices first, give every object its own mesh copy,
    only then unparent and bake.
    """
    bpy.context.view_layer.update()
    worlds = {o.name: o.matrix_world.copy() for o in objs}
    for obj in objs:
        obj.data = obj.data.copy()
        obj.parent = None
        obj.matrix_parent_inverse = Matrix.Identity(4)
        obj.data.transform(worlds[obj.name])
        obj.matrix_world = Matrix.Identity(4)
        obj.data.update()
    bpy.context.view_layer.update()


def recalc_normals(objs):
    for obj in objs:
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bm.to_mesh(obj.data)
        bm.free()
        obj.data.update()


def world_bbox(objs):
    # Vertex-based (obj.bound_box is cached and stale after baking transforms).
    mins = Vector((1e9, 1e9, 1e9))
    maxs = Vector((-1e9, -1e9, -1e9))
    for obj in objs:
        mw = obj.matrix_world
        for v in obj.data.vertices:
            w = mw @ v.co
            mins = Vector(map(min, mins, w))
            maxs = Vector(map(max, maxs, w))
    return mins, maxs


def poly_count(objs):
    return sum(len(o.data.polygons) for o in objs)


def select(objs):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    if objs:
        bpy.context.view_layer.objects.active = objs[0]


def main():
    glbs = sorted(p for p in GLB_DIR.glob("*.glb") if not p.name.endswith("_LOD1.glb"))
    print(f"REFINE_START root={ROOT} assets={len(glbs)} decimate_ratio={DECIMATE_RATIO}")
    for glb_path in glbs:
        name = glb_path.stem
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=str(glb_path))
        objs = mesh_objects()
        if not objs:
            print(f"ASSET {name} ERROR no mesh objects imported")
            continue
        bake_transforms(objs)
        recalc_normals(objs)
        mins, maxs = world_bbox(objs)
        size = maxs - mins
        print(f"ASSET {name} objects={len(objs)} polys={poly_count(objs)} "
              f"bbox_min=({mins.x:.4f},{mins.y:.4f},{mins.z:.4f}) "
              f"bbox_max=({maxs.x:.4f},{maxs.y:.4f},{maxs.z:.4f}) "
              f"bbox_size=({size.x:.4f},{size.y:.4f},{size.z:.4f})")
        # FBX copy (full-res)
        select(objs)
        fbx_path = FBX_DIR / f"{name}.fbx"
        bpy.ops.export_scene.fbx(filepath=str(fbx_path), use_selection=True,
                                 apply_unit_scale=True, bake_anim=False)
        print(f"EXPORTED_FBX {fbx_path} bytes={fbx_path.stat().st_size}")
        # LOD1 duplicate + decimate
        dupes = []
        for obj in objs:
            new_data = obj.data.copy()
            new_obj = obj.copy()
            new_obj.data = new_data
            bpy.context.collection.objects.link(new_obj)
            dupes.append(new_obj)
        for obj in objs:
            bpy.data.objects.remove(obj, do_unlink=True)
        for obj in dupes:
            mod = obj.modifiers.new(name="LOD1_Decimate", type="DECIMATE")
            mod.decimate_type = "COLLAPSE"
            mod.ratio = DECIMATE_RATIO
            bpy.context.view_layer.objects.active = obj
            try:
                bpy.ops.object.modifier_apply(modifier=mod.name)
            except RuntimeError as exc:
                print(f"LOD1_APPLY_WARN {name} {obj.name}: {exc}")
        lod_path = GLB_DIR / f"{name}_LOD1.glb"
        select(dupes)
        bpy.ops.export_scene.gltf(filepath=str(lod_path), export_format="GLB",
                                  use_selection=True)
        print(f"ASSET {name} lod1_polys={poly_count(dupes)}")
        print(f"EXPORTED_LOD1 {lod_path} bytes={lod_path.stat().st_size}")
    print("REFINE_DONE")


main()
