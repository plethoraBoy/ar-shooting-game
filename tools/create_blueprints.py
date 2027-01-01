# Create thin Blueprint subclasses of the Photon C++ classes so designers have
# BP entry points and the project ships Photon-specific Blueprint assets.
# Run (after C++ module is built with Blueprintable classes):
#   UnrealEditor-Cmd Photon.uproject -run=PythonScript -script=create_blueprints.py -unattended -nullrhi -nosplash
import unreal

ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
LIB = unreal.EditorAssetLibrary

# (asset path, parent class path)
TARGETS = [
    ("/Game/Blueprints/Core/BP_PhotonGameMode",      "/Script/Photon.PhotonGameMode"),
    ("/Game/Blueprints/Core/BP_PhotonPlayerController","/Script/Photon.PhotonPlayerController"),
    ("/Game/Blueprints/AR/BP_PhotonARPawn",          "/Script/Photon.PhotonARPawn"),
    ("/Game/Blueprints/AR/BP_PhotonBlaster",         "/Script/Photon.PhotonBlaster"),
    ("/Game/Blueprints/AR/BP_PhotonDrone",           "/Script/Photon.PhotonDrone"),
    ("/Game/Blueprints/UI/WBP_PhotonRoot",           "/Script/Photon.PhotonRootWidget"),
]

def load_class(path):
    cls = unreal.load_class(None, path)
    if not cls:
        unreal.log_error("BP_GEN could not load class " + path)
    return cls

for asset_path, class_path in TARGETS:
    if LIB.does_asset_exist(asset_path):
        unreal.log("BP_GEN exists " + asset_path)
        continue
    parent = load_class(class_path)
    if not parent:
        continue
    folder, name = asset_path.rsplit("/", 1)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent)
    asset = ASSET_TOOLS.create_asset(name, folder, unreal.Blueprint, factory)
    if asset:
        # Compile + save the new Blueprint.
        try:
            unreal.BlueprintEditorLibrary.compile_blueprint(asset)
        except Exception as exc:
            unreal.log_warning("BP_GEN compile warning %s: %s" % (name, exc))
        LIB.save_asset(asset_path, only_if_is_dirty=False)
        unreal.log("BP_GEN created " + asset_path)
    else:
        unreal.log_error("BP_GEN create failed " + asset_path)

unreal.log("BP_GEN_DONE")
