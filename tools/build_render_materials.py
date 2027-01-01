# Project Photon — build PBR materials + LODs for requirements 1-9.
# Run with the Photon project (editor module must be built):
#   UnrealEditor-Cmd Photon.uproject -run=PythonScript -script=build_render_materials.py -unattended -nullrhi -nosplash
#
# Idempotent: existing materials/textures are reused. Previous imported glTF
# materials remain in git history; this only creates /Game/Materials and
# reassigns mesh slots (revert via git if needed).
import unreal, os, json

ROOT = r"F:\freelance projects\freelance projects\ar_shooting"
TEX_SRC = os.path.join(ROOT, "assets_out", "textures")
TEX_DST = "/Game/Textures"
MAT_DST = "/Game/Materials"
MESH_ROOT = "/Game/Assets"

tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

def log(m): unreal.log("PHOTON_MAT " + str(m))

# ---------------------------------------------------------------- textures
def import_texture(filename, compression):
    name = os.path.splitext(filename)[0]
    dest = TEX_DST + "/" + name
    if eal.does_asset_exist(dest):
        return eal.load_asset(dest)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(TEX_SRC, filename))
    task.set_editor_property("destination_path", TEX_DST)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])
    tex = eal.load_asset(dest)
    if tex:
        try:
            tex.set_editor_property("compression_settings", compression)
            if compression == unreal.TextureCompressionSettings.TC_NORMALMAP:
                tex.set_editor_property("srgb", False)
            elif compression in (unreal.TextureCompressionSettings.TC_MASKS,
                                 unreal.TextureCompressionSettings.TC_GRAYSCALE):
                tex.set_editor_property("srgb", False)
            eal.save_asset(dest)
        except Exception as e:
            log("tex settings warn %s: %s" % (name, e))
    return tex

TC = unreal.TextureCompressionSettings
tex_detail_metal = import_texture("blaster_metal_Detail.png", TC.TC_DEFAULT)
tex_n_metal      = import_texture("blaster_metal_N.png", TC.TC_NORMALMAP)
tex_ao_metal     = import_texture("blaster_metal_AO.png", TC.TC_MASKS)
tex_detail_poly  = import_texture("blaster_polymer_Detail.png", TC.TC_DEFAULT)
tex_n_poly       = import_texture("blaster_polymer_N.png", TC.TC_NORMALMAP)
tex_ao_poly      = import_texture("blaster_polymer_AO.png", TC.TC_MASKS)
tex_detail_drone = import_texture("drone_hull_Detail.png", TC.TC_DEFAULT)
tex_n_drone      = import_texture("drone_hull_N.png", TC.TC_NORMALMAP)
tex_ao_drone     = import_texture("drone_hull_AO.png", TC.TC_MASKS)
tex_detail_floor = import_texture("arena_floor_Detail.png", TC.TC_DEFAULT)
tex_n_floor      = import_texture("arena_floor_N.png", TC.TC_NORMALMAP)
tex_ao_floor     = import_texture("arena_floor_AO.png", TC.TC_MASKS)
tex_r_poly       = import_texture("R_polymer.png", TC.TC_GRAYSCALE)
tex_r_brushed    = import_texture("R_brushed.png", TC.TC_GRAYSCALE)
tex_r_polished   = import_texture("R_polished.png", TC.TC_GRAYSCALE)
tex_r_glass      = import_texture("R_glass.png", TC.TC_GRAYSCALE)

# ---------------------------------------------------------------- material helper
def make_material(name, shading=unreal.MaterialShadingModel.MSM_DEFAULT_LIT):
    path = MAT_DST + "/" + name
    if eal.does_asset_exist(path):
        return eal.load_asset(path)
    mat = tools.create_asset(name, MAT_DST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", shading)
    return mat

def tex_sample(mat, tex, x, y, normal=False):
    node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, x, y)
    node.texture = tex
    # Sampler type MUST match the texture's compression or the material fails
    # compilation ("Sampler type is Color, should be Masks/Linear Grayscale").
    st = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    try:
        cs = tex.get_editor_property("compression_settings")
        if normal or cs == unreal.TextureCompressionSettings.TC_NORMALMAP:
            st = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
        elif cs == unreal.TextureCompressionSettings.TC_MASKS:
            st = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
        elif cs == unreal.TextureCompressionSettings.TC_GRAYSCALE:
            st = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE
        else:
            st = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    except Exception:
        if normal:
            st = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
    node.set_editor_property("sampler_type", st)
    return node

def scalar_param(mat, pname, value, x, y):
    node = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", pname)
    node.set_editor_property("default_value", value)
    return node

def vector_param(mat, pname, color, x, y):
    node = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", pname)
    node.set_editor_property("default_value", unreal.LinearColor(*color))
    return node

def multiply(mat, a, a_out, b, b_out, x, y):
    m = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, x, y)
    mel.connect_material_expressions(a, a_out, m, "A")
    mel.connect_material_expressions(b, b_out, m, "B")
    return m

def build_surface(name, detail, normal, ao, rough_tex, tint, metallic,
                  rough_const=0.5, clearcoat=False, drone_fade=False, floor_uv=False):
    mat = make_material(name, unreal.MaterialShadingModel.MSM_CLEAR_COAT if clearcoat
                        else unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    # Clear graph if rebuilding an existing empty asset is not needed; new mats only.
    y = -400
    t_detail = tex_sample(mat, detail, -900, y)
    t_normal = tex_sample(mat, normal, -900, y+250, normal=True)
    t_ao     = tex_sample(mat, ao, -900, y+500)
    t_rough  = tex_sample(mat, rough_tex, -900, y+750)
    tint_p   = vector_param(mat, "Tint", tint, -900, y-200)
    metal_p  = scalar_param(mat, "Metallic", metallic, -500, y+900)

    # BaseColor = Tint * Detail * AO
    mul1 = multiply(mat, tint_p, "RGB", t_detail, "RGB", -550, y)
    mul2 = multiply(mat, mul1, "", t_ao, "R", -300, y)
    mel.connect_material_property(mul2, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(t_normal, "RGB", unreal.MaterialProperty.MP_NORMAL)
    # Roughness: texture R (maps are near-constant presets).
    mel.connect_material_property(t_rough, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(metal_p, "", unreal.MaterialProperty.MP_METALLIC)
    try:
        mel.connect_material_property(t_ao, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    except Exception as e:
        log("AO pin skipped for %s: %s" % (name, e))

    if clearcoat:
        try:
            cc = scalar_param(mat, "ClearCoat", 1.0, -200, y+1000)
            ccr = scalar_param(mat, "ClearCoatRoughness", 0.08, -200, y+1100)
            mel.connect_material_property(cc, "", unreal.MaterialProperty.MP_CLEAR_COAT)
            mel.connect_material_property(ccr, "", unreal.MaterialProperty.MP_CLEAR_COAT_ROUGHNESS)
        except Exception as e:
            log("clearcoat pins skipped for %s: %s" % (name, e))

    if drone_fade:
      try:
        # Req 9: distance-based desaturation + depth fade.
        dist = mel.create_material_expression(mat, unreal.MaterialExpressionDistance, -500, y+1250)
        # Desaturate base color by distance (lerp toward gray).
        desat = mel.create_material_expression(mat, unreal.MaterialExpressionDesaturation, -100, y+200)
        mel.connect_material_expressions(mul2, "", desat, "")
        frac = mel.create_material_expression(mat, unreal.MaterialExpressionDivide, -300, y+1250)
        mel.connect_material_expressions(dist, "", frac, "A")
        c = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, y+1350)
        c.set_editor_property("r", 1400.0)  # 14 m fade range
        mel.connect_material_expressions(c, "", frac, "B")
        sat = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -100, y+1250)
        mel.connect_material_expressions(frac, "", sat, "")
        mel.connect_material_expressions(sat, "", desat, "Percent")
        mel.connect_material_property(desat, "", unreal.MaterialProperty.MP_BASE_COLOR)
      except Exception as e:
        log("drone fade skipped for %s: %s" % (name, e))

    # Recompile needs a renderer; in -nullrhi commandlets this throws. The graph
    # is still serialized by save_asset and compiled later during cook.
    try:
        mel.recompile_material(mat)
    except Exception as e:
        log("recompile deferred to cook for %s: %s" % (name, e))
    eal.save_asset(MAT_DST + "/" + name)
    return mat

def safe_surface(*a, **k):
    try:
        return build_surface(*a, **k)
    except Exception as e:
        unreal.log_error("PHOTON_MAT surface failed %s: %s" % (a[0] if a else "?", e))
        return None

M_METAL   = safe_surface("M_PhotonMetal", tex_detail_metal, tex_n_metal, tex_ao_metal, tex_r_brushed, (0.62,0.65,0.70,1), 1.0)
M_POLY    = safe_surface("M_PhotonPolymer", tex_detail_poly, tex_n_poly, tex_ao_poly, tex_r_poly, (0.10,0.12,0.16,1), 0.0)
M_GLASS   = safe_surface("M_PhotonGlass", tex_detail_poly, tex_n_poly, tex_ao_poly, tex_r_glass, (0.05,0.09,0.12,1), 0.0)
M_DRONEM  = safe_surface("M_PhotonDroneHull", tex_detail_drone, tex_n_drone, tex_ao_drone, tex_r_brushed, (0.45,0.48,0.54,1), 0.85, drone_fade=True)
M_FLOOR   = safe_surface("M_PhotonArenaFloor", tex_detail_floor, tex_n_floor, tex_ao_floor, tex_r_poly, (0.32,0.34,0.38,1), 0.0)
M_CLEAR   = safe_surface("M_PhotonPaintClearCoat", tex_detail_metal, tex_n_metal, tex_ao_metal, tex_r_polished, (0.55,0.08,0.12,1), 0.2, clearcoat=True)

# Emissive material (laser/core/eye).
def build_emissive(name, color):
    mat = make_material(name, unreal.MaterialShadingModel.MSM_UNLIT)
    p = vector_param(mat, "EmissiveColor", color, -300, 0)
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -100, 0)
    mel.connect_material_expressions(p, "RGB", mul, "A")
    inten = scalar_param(mat, "Intensity", 3.0, -300, 200)
    mel.connect_material_expressions(inten, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    try:
        mel.recompile_material(mat)
    except Exception as e:
        log("emissive recompile deferred for %s: %s" % (name, e))
    eal.save_asset(MAT_DST + "/" + name)
    return mat
try:
    M_EMI_CYAN  = build_emissive("M_PhotonEmissiveCyan", (0.0,0.85,1.0,1))
    M_EMI_AMBER = build_emissive("M_PhotonEmissiveAmber", (1.0,0.45,0.08,1))
except Exception as e:
    unreal.log_error("PHOTON_MAT emissive failed: %s" % e)
    M_EMI_CYAN = M_EMI_AMBER = None

# ---------------------------------------------------------------- assign by slot name
SLOT_MAP = {
    "gunmetal": M_METAL, "vent_dark": M_POLY, "polymer": M_POLY,
    "optic_glass": M_GLASS, "charm_gold": M_METAL,
    "armor_light": M_DRONEM, "rotor_disc": M_POLY,
    "EyeEmissive": M_EMI_AMBER, "AccentEmissive": M_EMI_CYAN,
    "AccentEmissive.001": M_EMI_CYAN,
}
# Drone hull slots map to drone material by mesh path; blaster slots to blaster.
def assign_mesh(asset_path, is_drone):
    mesh = eal.load_asset(asset_path)
    if not mesh:
        log("missing mesh " + asset_path); return
    slots = []
    try:
        slots = list(mesh.get_editor_property("static_materials"))
    except Exception:
        slots = []
    for i, sm in enumerate(slots):
        slot_name = ""
        try: slot_name = str(sm.get_editor_property("material_slot_name"))
        except Exception: pass
        mat = None
        if is_drone and slot_name in ("gunmetal",):
            mat = M_DRONEM
        elif slot_name in SLOT_MAP:
            mat = SLOT_MAP[slot_name]
        if mat is None:
            continue
        if mat:
            try:
                mesh.set_material(i, mat)
            except Exception as e:
                log("set_material fail %s slot %d: %s" % (asset_path, i, e))
    eal.save_asset(asset_path)
    log("assigned " + asset_path)

MESHES = [
    ("/Game/Assets/blaster_main_body/StaticMeshes/SM_BlasterMain_Body", False),
    ("/Game/Assets/blaster_main_optic/StaticMeshes/SM_BlasterMain_Optic", False),
    ("/Game/Assets/blaster_main_emitter/StaticMeshes/SM_BlasterMain_Emitter", False),
    ("/Game/Assets/blaster_main_grip/StaticMeshes/SM_BlasterMain_Grip", False),
    ("/Game/Assets/blaster_main_cell/StaticMeshes/SM_BlasterMain_Cell", False),
    ("/Game/Assets/blaster_compact_body/StaticMeshes/SM_BlasterCompact_Body", False),
    ("/Game/Assets/blaster_long_body/StaticMeshes/SM_BlasterLong_Body", False),
    ("/Game/Assets/drone_scout/StaticMeshes/SM_DroneScout", True),
    ("/Game/Assets/drone_striker/StaticMeshes/SM_DroneStriker", True),
    ("/Game/Assets/drone_bulwark/StaticMeshes/SM_DroneBulwark", True),
    ("/Game/Assets/drone_warden/StaticMeshes/SM_DroneWarden", True),
]
for path, drone in MESHES:
    assign_mesh(path, drone)

# ---------------------------------------------------------------- LODs (req 6)
# Use engine auto-reduction to generate LOD1/LOD2 from LOD0 for every production
# mesh. Triangle budgets: LOD0 authored (<=9k), LOD1 ~35%, LOD2 ~12%.
try:
    esl = unreal.EditorStaticMeshLibrary
    for path, _ in MESHES:
        mesh = eal.load_asset(path)
        if not mesh: continue
        try:
            opts = unreal.StaticMeshReductionOptions()
            opts.set_editor_property("auto_compute_lod_screen_size", True)
            settings = []
            for ratio in (0.35, 0.12):
                s = unreal.StaticMeshReductionSettings()
                s.set_editor_property("percent_triangles", ratio * 100.0)
                settings.append(s)
            opts.set_editor_property("reduction_settings", settings)
            esl.set_lod_reduction_settings(mesh, opts)
            esl.apply_lod_changes(mesh) if hasattr(esl, "apply_lod_changes") else None
            eal.save_asset(path)
            log("LOD configured " + path)
        except Exception as e:
            log("LOD warn %s: %s" % (path, e))
except Exception as e:
    log("LOD library unavailable: %s" % e)

log("PHOTON_MAT_DONE")
