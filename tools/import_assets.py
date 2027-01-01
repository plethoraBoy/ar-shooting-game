# Import joined single-mesh GLBs into /Game/Assets with stable SM_* names.
# Run inside a throwaway BP-only project (no C++ module) via:
#   UnrealEditor-Cmd PhotonImport.uproject -run=PythonScript -script=import_assets.py -unattended -nullrhi -nosplash
# The resulting Content/Assets/*.uasset are then copied into Photon/Content/Assets.
import unreal
import os

SRC_DIR = r"F:\freelance projects\freelance projects\ar_shooting\assets_out\glb_joined"

MAPPING = {
    "blaster_main": "SM_BlasterMain",
    "blaster_compact": "SM_BlasterCompact",
    "blaster_long": "SM_BlasterLong",
    "attach_optic": "SM_AttachOptic",
    "attach_emitter_barrel": "SM_AttachEmitterBarrel",
    "attach_grip": "SM_AttachGrip",
    "attach_energy_cell_xl": "SM_AttachCellXL",
    "attach_charm": "SM_AttachCharm",
    "drone_scout": "SM_DroneScout",
    "drone_striker": "SM_DroneStriker",
    "drone_bulwark": "SM_DroneBulwark",
    "drone_warden": "SM_DroneWarden",
}

tools = unreal.AssetToolsHelpers.get_asset_tools()

for src_name, dest_name in MAPPING.items():
    filename = os.path.join(SRC_DIR, src_name + ".glb")
    if not os.path.exists(filename):
        unreal.log_error("PHOTON_IMPORT missing " + filename)
        continue
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", filename)
    task.set_editor_property("destination_path", "/Game/Assets")
    task.set_editor_property("destination_name", dest_name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])
    paths = []
    try:
        paths = task.get_imported_object_paths()
    except Exception:
        try:
            paths = task.get_editor_property("imported_object_paths")
        except Exception as exc:
            unreal.log_warning("PHOTON_IMPORT no paths for %s: %s" % (dest_name, exc))
    unreal.log("PHOTON_IMPORT %s -> %s" % (dest_name, paths))

assets = unreal.EditorAssetLibrary.list_assets("/Game/Assets", recursive=True)
unreal.log("PHOTON_IMPORT_DONE assets=%d" % len(assets))
for a in assets:
    unreal.log("PHOTON_IMPORT_ASSET " + a)
