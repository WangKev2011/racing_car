"""Builds the scenic landmark asset pack under /Game/World/Landmarks.

Imports the original procedural PBR textures authored by
SourceArt/Landmarks/generate_landmark_textures.py and the Blender-built GLBs
from SourceArt/Landmarks, wires one opaque/emissive material per slot and
generates three LODs for every landmark mesh.

Run from the repository root:
  "%UE_ROOT%\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe" ^
    "Unreal/ApexInfinite/ApexInfinite.uproject" -ExecutePythonScript="Unreal/ApexInfinite/Content/Python/build_landmarks_assets.py" ^
    -unattended -nullrhi -nosound -NoSplash -NoP4 -stdout
"""
from pathlib import Path
import os
import unreal

from apex_import import import_single_mesh, set_mesh_lods
from apex_material import const, fresh_material, mul, tex_sample

ROOT = "/Game/World/Landmarks"
TEX_DIR = ROOT + "/Textures"
MAT_DIR = ROOT + "/Materials"
MESH_DIR = ROOT + "/Meshes"
source = Path(unreal.Paths.project_dir()) / "SourceArt" / "Landmarks"
ext_source = Path(unreal.Paths.project_dir()) / "SourceArt" / "ExternalIntegrated"
lib = unreal.MaterialEditingLibrary
editor = unreal.EditorAssetLibrary
static = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)

MESH_NAMES = [
    "SM_ApexTorii", "SM_ApexShrine", "SM_ApexTougeStop", "SM_ApexCastleRuin",
    "SM_ApexForestLodge", "SM_ApexMarshalPost", "SM_ApexGasStation",
    "SM_ApexRockArch", "SM_ApexMesa", "SM_ApexWindpump",
    "SM_ApexMirror", "SM_ApexHairpinBoard", "SM_ApexUtilityPole",
    "SM_ApexOasis", "SM_ApexBoathouse", "SM_ApexMotel",
    "SM_ApexExtWaterTower", "SM_ApexExtMountainHouse", "SM_ApexExtGantry",
    "SM_ApexExtRoadSign", "SM_ApexExtMarshalBooth", "SM_ApexExtGrandstand",
    "SM_ApexExtCatchFence",
]
EXT_MESH_NAMES = {
    "SM_ApexUtilityPole", "SM_ApexExtWaterTower", "SM_ApexExtMountainHouse",
    "SM_ApexExtGantry", "SM_ApexExtRoadSign", "SM_ApexExtMarshalBooth",
    "SM_ApexExtGrandstand", "SM_ApexExtCatchFence",
}


def log(msg):
    unreal.log("APEX_LANDMARK " + str(msg))


def const3(mat, x, y, r, g, b):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    node.constant = unreal.LinearColor(float(r), float(g), float(b), 1.0)
    return node


def connect(src, outs, mat, prop):
    for out in outs:
        if lib.connect_material_property(src, out, prop):
            return
    raise RuntimeError("connect property failed for %s -> %s" % (src.get_name(), prop))


def connect_rgb(src, mat, prop):
    for out in ("RGB", "RGBR", ""):
        if lib.connect_material_property(src, out, prop):
            return
    raise RuntimeError("connect_rgb failed for %s -> %s" % (src.get_name(), prop))


def import_textures():
    specs = [
        ("T_LandmarkVermilion", "color"), ("T_LandmarkVermilionN", "normal"),
        ("T_LandmarkPlaster", "color"), ("T_LandmarkPlasterN", "normal"),
        ("T_LandmarkKawara", "color"), ("T_LandmarkKawaraN", "normal"),
        ("T_LandmarkSandstone", "color"), ("T_LandmarkSandstoneN", "normal"),
        ("T_LandmarkCorrugated", "color"), ("T_LandmarkCorrugatedN", "normal"),
        ("T_LandmarkWindow", "color"), ("T_LandmarkWindowE", "color"),
        ("T_LandmarkSigns", "color"),
        ("T_LandmarkPalmBark", "color"), ("T_LandmarkPalmBarkN", "normal"),
        ("T_LandmarkPalmLeaf", "color"),
        ("T_LandmarkExtRedSteel", "color"), ("T_LandmarkExtRedSteelN", "normal"),
        ("T_LandmarkExtConcrete", "color"), ("T_LandmarkExtConcreteN", "normal"),
        ("T_LandmarkExtPlaster", "color"), ("T_LandmarkExtPlasterN", "normal"),
        ("T_LandmarkExtSolar", "color"), ("T_LandmarkExtSolarN", "normal"),
        ("T_LandmarkExtTimber", "color"), ("T_LandmarkExtTimberN", "normal"),
        ("T_LandmarkExtChainlink", "color"),
        ("T_LandmarkExtGantrySign", "color"), ("T_LandmarkExtSignCurve", "color"),
        ("T_LandmarkExtSignSpeed", "color"), ("T_LandmarkExtSignWhite", "color"),
        ("T_LandmarkExtShoji", "color"),
        ("T_LandmarkExtBanner", "color"),
    ]
    tasks = []
    for name, kind in specs:
        fp = (source / (name + ".png")).resolve()
        if not fp.exists():
            raise RuntimeError("Missing landmark texture: " + str(fp))
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(fp))
        task.set_editor_property("destination_path", TEX_DIR)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    textures = {}
    for name, kind in specs:
        tex = unreal.load_asset(TEX_DIR + "/" + name)
        if not isinstance(tex, unreal.Texture2D):
            raise RuntimeError("Texture import failed: " + name)
        try:
            if kind == "normal":
                tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                tex.set_editor_property("srgb", False)
            else:
                tex.set_editor_property("srgb", True)
            wrap = name not in ("T_LandmarkWindow", "T_LandmarkWindowE", "T_LandmarkSigns")
            addr = unreal.TextureAddress.TA_WRAP if wrap else unreal.TextureAddress.TA_CLAMP
            tex.set_editor_property("address_x", addr)
            tex.set_editor_property("address_y", addr)
        except Exception as exc:
            log("texture property skipped for %s: %s" % (name, exc))
        editor.save_loaded_asset(tex)
        textures[name] = tex
        log("texture %s %dx%d kind=%s" % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y(), kind))
    return textures


def make_pbr(name, textures, albedo=None, normal=None, rough=0.85, spec=0.25, metallic=0.0,
             albedo_tint=(1.0, 1.0, 1.0), emissive_tex=None, emissive_gain=0.0, two_sided=False):
    mat = fresh_material(name, MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", two_sided)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    if albedo:
        sample = tex_sample(mat, -900, -160, textures[albedo])
        tint = const3(mat, -900, 60, *albedo_tint)
        base = mul(mat, -620, -80, sample, ("RGB",), tint, ("",))
        connect(base, ("",), mat, unreal.MaterialProperty.MP_BASE_COLOR)
    else:
        col = const3(mat, -620, -80, *albedo_tint)
        connect(col, ("",), mat, unreal.MaterialProperty.MP_BASE_COLOR)
    if normal:
        nrm = tex_sample(mat, -900, 260, textures[normal])
        try:
            nrm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        except Exception:
            pass
        lib.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    connect(const(mat, -620, 140, rough), ("",), mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect(const(mat, -620, 240, spec), ("",), mat, unreal.MaterialProperty.MP_SPECULAR)
    if metallic > 0.0:
        connect(const(mat, -620, 340, metallic), ("",), mat, unreal.MaterialProperty.MP_METALLIC)
    if emissive_tex and emissive_gain > 0.0:
        em = tex_sample(mat, -900, 460, textures[emissive_tex])
        gain = const(mat, -900, 640, emissive_gain)
        em_mul = mul(mat, -600, 520, em, ("RGB",), gain, ("",))
        connect(em_mul, ("",), mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    editor.save_loaded_asset(mat)
    log("material %s built" % name)
    return mat


def make_glow(name, base_rgb, emissive_rgb, gain, rough=0.4):
    mat = fresh_material(name, MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    connect(const3(mat, -600, -80, *base_rgb), ("",), mat, unreal.MaterialProperty.MP_BASE_COLOR)
    em = const3(mat, -600, 120, *emissive_rgb)
    gain_c = const(mat, -600, 320, gain)
    out = mul(mat, -360, 200, em, ("",), gain_c, ("",))
    connect(out, ("",), mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    connect(const(mat, -360, 380, rough), ("",), mat, unreal.MaterialProperty.MP_ROUGHNESS)
    editor.save_loaded_asset(mat)
    log("material %s built" % name)
    return mat


def make_masked(name, textures, albedo, rough=0.5, spec=0.4, metallic=0.6,
                albedo_tint=(1.0, 1.0, 1.0)):
    mat = fresh_material(name, MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    try:
        mat.set_editor_property("opacity_mask_clip_value", 0.06)
    except Exception as exc:
        log("opacity clip skipped: %s" % exc)
    sample = tex_sample(mat, -900, -160, textures[albedo])
    tint = const3(mat, -900, 60, *albedo_tint)
    base = mul(mat, -620, -80, sample, ("RGB",), tint, ("",))
    connect(base, ("",), mat, unreal.MaterialProperty.MP_BASE_COLOR)
    mask = lib.create_material_expression(mat, unreal.MaterialExpressionDesaturation, -900, 300)
    lib.connect_material_expressions(sample, "RGB", mask, "")
    connect(mask, ("", "RGB"), mat, unreal.MaterialProperty.MP_OPACITY_MASK)
    connect(const(mat, -620, 140, rough), ("",), mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect(const(mat, -620, 240, spec), ("",), mat, unreal.MaterialProperty.MP_SPECULAR)
    if metallic > 0.0:
        connect(const(mat, -620, 340, metallic), ("",), mat, unreal.MaterialProperty.MP_METALLIC)
    editor.save_loaded_asset(mat)
    log("material %s built" % name)
    return mat


def make_two_sided_tinted(name, rgb, rough=0.62, spec=0.28):
    mat = fresh_material(name, MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    connect(const3(mat, -600, -80, *rgb), ("",), mat, unreal.MaterialProperty.MP_BASE_COLOR)
    connect(const(mat, -600, 160, rough), ("",), mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect(const(mat, -600, 240, spec), ("",), mat, unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("material %s built" % name)
    return mat


def make_landmark_foliage(name, textures, tint, rough=0.6, spec=0.26):
    """Two-sided foliage-shaded opaque blades/leaflets sampling the palm-leaf texture."""
    mat = fresh_material(name, MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    sample = tex_sample(mat, -900, -160, textures["T_LandmarkPalmLeaf"])
    base = mul(mat, -620, -80, sample, ("RGB",), const3(mat, -900, 60, *tint), ("",))
    connect(base, ("",), mat, unreal.MaterialProperty.MP_BASE_COLOR)
    sub = mul(mat, -380, 80, base, ("",), const(mat, -380, 200, 0.38), ("",))
    connect(sub, ("",), mat, unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    connect(const(mat, -380, 300, rough), ("",), mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect(const(mat, -380, 380, spec), ("",), mat, unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("material %s built" % name)
    return mat


def make_landmark_water():
    """Oasis pool water: fresnel sky sheen over deep emerald body with multi-scale ripple normals."""
    mat = fresh_material("M_LandmarkWater", MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    connect(const(mat, -700, 120, 0.065), ("",), mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect(const(mat, -700, 200, 0.68), ("",), mat, unreal.MaterialProperty.MP_SPECULAR)
    connect(const(mat, -700, 280, 0.0), ("",), mat, unreal.MaterialProperty.MP_METALLIC)
    pos = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -700, 520)
    time = lib.create_material_expression(mat, unreal.MaterialExpressionTime, -700, 700)
    cam = lib.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -700, 380)
    custom = lib.create_material_expression(mat, unreal.MaterialExpressionCustom, -380, 560)
    pins = []
    for pname in ("P", "T"):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", pname)
        pins.append(pin)
    custom.set_editor_property("inputs", pins)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("code", """
float2 q = P.xy * .012;
float warp = sin(.21*q.y + .14*q.x + .18*T) + .5*cos(.27*q.x - .13*T);
float2 slope = float2(.016*sin(q.x + .55*q.y + warp + T) + .010*cos(1.4*q.y - .75*T),
                      .014*cos(q.y - .5*q.x + warp - .85*T));
return normalize(float3(slope, 1));
""")
    lib.connect_material_expressions(pos, "", custom, "P")
    lib.connect_material_expressions(time, "", custom, "T")
    lib.connect_material_property(custom, "", unreal.MaterialProperty.MP_NORMAL)
    col_node = lib.create_material_expression(mat, unreal.MaterialExpressionCustom, -380, 240)
    pins = []
    for pname in ("CamVec",):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", pname)
        pins.append(pin)
    col_node.set_editor_property("inputs", pins)
    col_node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    col_node.set_editor_property("code", """
float3 v = normalize(CamVec);
float fres = pow(1.0 - saturate(v.z), 3.8);
float3 deep = float3(0.012, 0.075, 0.07);
float3 mid = float3(0.025, 0.15, 0.13);
float3 sky = lerp(float3(0.08, 0.14, 0.20), float3(0.20, 0.29, 0.38), saturate(0.28 + 0.72 * v.z));
return lerp(lerp(deep, mid, saturate(1.0 - v.z)), sky, saturate(fres * 0.78 + 0.05));
""")
    lib.connect_material_expressions(cam, "", col_node, "CamVec")
    lib.connect_material_property(col_node, "", unreal.MaterialProperty.MP_BASE_COLOR)
    editor.save_loaded_asset(mat)
    log("material M_LandmarkWater built")
    return mat


def make_triplanar_sandstone(textures):
    """World-space triplanar sandstone: keeps strata crisp on large arches and mesas
    regardless of the UV unwrap density."""
    mat = fresh_material("M_LandmarkSandstone", MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    pos = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1200, -200)
    vn = lib.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1200, -80)
    albedo = lib.create_material_expression(mat, unreal.MaterialExpressionTextureObject, -1200, 60)
    albedo.set_editor_property("texture", textures["T_LandmarkSandstone"])
    normal = lib.create_material_expression(mat, unreal.MaterialExpressionTextureObject, -1200, 160)
    normal.set_editor_property("texture", textures["T_LandmarkSandstoneN"])
    scale = const(mat, -1200, 260, 0.0026)

    def combine(code, output_type, inputs):
        node = lib.create_material_expression(mat, unreal.MaterialExpressionCustom, -700, 0)
        pins = []
        for pname, _src, _out in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", pname)
            pins.append(pin)
        node.set_editor_property("inputs", pins)
        node.set_editor_property("output_type", output_type)
        node.set_editor_property("code", code)
        for pname, src, out in inputs:
            if not lib.connect_material_expressions(src, out, node, pname):
                raise RuntimeError("triplanar input failed: " + pname)
        return node

    col = combine("""
float3 n = normalize(N);
float3 an = abs(n);
an /= max(an.x + an.y + an.z, 1e-4);
float3 p = P * Scale;
float3 c = Texture2DSample(Tex, TexSampler, p.zy).rgb * an.x
         + Texture2DSample(Tex, TexSampler, p.xz).rgb * an.y
         + Texture2DSample(Tex, TexSampler, p.xy).rgb * an.z;
float strata = 0.88 + 0.24 * saturate(sin(p.z * 0.55 + sin(p.x * 0.04) * 1.4) * 0.5 + 0.5);
return c * float3(1.04, 0.98, 0.92) * strata;
""", unreal.CustomMaterialOutputType.CMOT_FLOAT3, [
        ("P", pos, ""), ("N", vn, ""), ("Tex", albedo, ""), ("Scale", scale, "")])
    lib.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    nrm = combine("""
float3 n = normalize(N);
float3 an = abs(n);
an /= max(an.x + an.y + an.z, 1e-4);
float3 p = P * Scale;
float3 nx = Texture2DSample(Tex, TexSampler, p.zy).rgb * 2.0 - 1.0;
float3 ny = Texture2DSample(Tex, TexSampler, p.xz).rgb * 2.0 - 1.0;
float3 nz = Texture2DSample(Tex, TexSampler, p.xy).rgb * 2.0 - 1.0;
float3 nm = float3(nx.x * an.x + ny.x * an.y + nz.x * an.z,
                   nx.y * an.x + ny.y * an.y + nz.y * an.z,
                   nx.z * an.x + ny.z * an.y + nz.z * an.z);
return normalize(lerp(float3(0, 0, 1), nm, 0.85));
""", unreal.CustomMaterialOutputType.CMOT_FLOAT3, [
        ("P", pos, ""), ("N", vn, ""), ("Tex", normal, ""), ("Scale", scale, "")])
    lib.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
    connect(const(mat, -700, 300, 0.90), ("",), mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect(const(mat, -700, 380, 0.20), ("",), mat, unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("material M_LandmarkSandstone triplanar built")
    return mat


def load_chapel_material(asset_name):
    mat = unreal.load_asset("/Game/World/Chapel/Materials/" + asset_name)
    if not mat:
        raise RuntimeError("Missing chapel material: " + asset_name)
    return mat


def build_materials(textures):
    mats = {
        "stone": load_chapel_material("M_ChapelStone"),
        "trim": load_chapel_material("M_ChapelTrim"),
        "slate": load_chapel_material("M_ChapelSlate"),
        "copper": load_chapel_material("M_ChapelCopper"),
        "timber": load_chapel_material("M_ChapelTimber"),
        "iron": load_chapel_material("M_ChapelIron"),
        "gold": load_chapel_material("M_ChapelGold"),
        "glass": load_chapel_material("M_ChapelGlass"),
        "lantern": load_chapel_material("M_ChapelLantern"),
        "gravel": load_chapel_material("M_ChapelGravel"),
        "ivy": load_chapel_material("M_ChapelIvy"),
        "shadow": load_chapel_material("M_ChapelShadow"),
    }
    mats["vermilion"] = make_pbr("M_LandmarkVermilion", textures, albedo="T_LandmarkVermilion",
                                normal="T_LandmarkVermilionN", rough=0.55, spec=0.32, albedo_tint=(1.05, 1.0, 1.0))
    mats["plaster"] = make_pbr("M_LandmarkPlaster", textures, albedo="T_LandmarkPlaster",
                               normal="T_LandmarkPlasterN", rough=0.9, spec=0.2)
    mats["kawara"] = make_pbr("M_LandmarkKawara", textures, albedo="T_LandmarkKawara",
                              normal="T_LandmarkKawaraN", rough=0.4, spec=0.4, albedo_tint=(1.0, 1.0, 1.05))
    mats["sandstone"] = make_triplanar_sandstone(textures)
    mats["corrugated"] = make_pbr("M_LandmarkCorrugated", textures, albedo="T_LandmarkCorrugated",
                                  normal="T_LandmarkCorrugatedN", rough=0.58, spec=0.3, metallic=0.22)
    mats["window"] = make_pbr("M_LandmarkWindow", textures, albedo="T_LandmarkWindow",
                              rough=0.28, spec=0.5, emissive_tex="T_LandmarkWindowE", emissive_gain=1.55)
    mats["sign"] = make_pbr("M_LandmarkSign", textures, albedo="T_LandmarkSigns",
                            rough=0.55, spec=0.3, emissive_tex="T_LandmarkSigns", emissive_gain=0.10)
    mats["vending"] = make_pbr("M_LandmarkVending", textures, albedo="T_LandmarkSigns",
                               rough=0.35, spec=0.42, emissive_tex="T_LandmarkSigns", emissive_gain=0.55)
    mats["chrome"] = make_pbr("M_LandmarkChrome", textures, rough=0.18, spec=0.62, metallic=0.72,
                              albedo_tint=(0.72, 0.75, 0.78))
    mats["cream"] = make_pbr("M_LandmarkCream", textures, rough=0.34, spec=0.45,
                             albedo_tint=(0.80, 0.76, 0.64))
    mats["teal"] = make_pbr("M_LandmarkTeal", textures, rough=0.34, spec=0.45,
                            albedo_tint=(0.055, 0.34, 0.40))
    mats["rust"] = make_pbr("M_LandmarkRust", textures, rough=0.86, spec=0.2,
                            albedo_tint=(0.28, 0.12, 0.055))
    mats["carglass"] = make_pbr("M_LandmarkCarGlass", textures, rough=0.08, spec=0.75,
                                albedo_tint=(0.015, 0.025, 0.04))
    mats["glowblue"] = make_glow("M_LandmarkGlowBlue", (0.2, 0.45, 0.7), (0.35, 0.72, 1.0), 3.0)
    mats["glowred"] = make_glow("M_LandmarkGlowRed", (0.75, 0.12, 0.08), (1.0, 0.18, 0.10), 2.8, rough=0.3)
    mats["mirror"] = make_pbr("M_LandmarkMirror", textures, rough=0.10, spec=0.82, metallic=0.08,
                              albedo_tint=(0.60, 0.68, 0.74))
    mats["water"] = make_landmark_water()
    mats["palm"] = make_landmark_foliage("M_LandmarkPalm", textures, (0.62, 0.86, 0.50), rough=0.62)
    mats["palmleaf"] = make_landmark_foliage("M_LandmarkPalmLeaf", textures, (1.05, 1.16, 0.80), rough=0.56, spec=0.30)
    mats["palmdead"] = make_landmark_foliage("M_LandmarkPalmDead", textures, (1.05, 0.74, 0.42), rough=0.82, spec=0.20)
    mats["reed"] = make_landmark_foliage("M_LandmarkReed", textures, (0.92, 1.02, 0.62), rough=0.64, spec=0.26)
    mats["palmbark"] = make_pbr("M_LandmarkPalmBark", textures, albedo="T_LandmarkPalmBark",
                                normal="T_LandmarkPalmBarkN", rough=0.88, spec=0.16,
                                albedo_tint=(0.98, 0.92, 0.84))
    for galv in ("T_Galvanized", "T_GalvanizedN"):
        tex = unreal.load_asset("/Game/World/Textures/" + galv)
        if isinstance(tex, unreal.Texture2D):
            textures[galv] = tex
        else:
            raise RuntimeError("Missing global galvanized texture: " + galv)
    mats["extredsteel"] = make_pbr("M_LandmarkExtRedSteel", textures, albedo="T_LandmarkExtRedSteel",
                                   normal="T_LandmarkExtRedSteelN", rough=0.60, spec=0.36, metallic=0.22)
    mats["extgalvsteel"] = make_pbr("M_LandmarkExtGalvSteel", textures, albedo="T_Galvanized",
                                    normal="T_GalvanizedN", rough=0.46, spec=0.46, metallic=0.38,
                                    albedo_tint=(1.15, 1.18, 1.22))
    mats["extconcrete"] = make_pbr("M_LandmarkExtConcrete", textures, albedo="T_LandmarkExtConcrete",
                                   normal="T_LandmarkExtConcreteN", rough=0.86, spec=0.22)
    mats["extplaster"] = make_pbr("M_LandmarkExtPlaster", textures, albedo="T_LandmarkExtPlaster",
                                  normal="T_LandmarkExtPlasterN", rough=0.88, spec=0.20)
    mats["extkawara"] = make_pbr("M_LandmarkExtKawara", textures, albedo="T_LandmarkKawara",
                                 normal="T_LandmarkKawaraN", rough=0.45, spec=0.38,
                                 albedo_tint=(1.90, 1.85, 1.90))
    mats["extsolar"] = make_pbr("M_LandmarkExtSolar", textures, albedo="T_LandmarkExtSolar",
                                normal="T_LandmarkExtSolarN", rough=0.10, spec=0.62, metallic=0.12,
                                albedo_tint=(0.90, 0.95, 1.05), two_sided=True)
    mats["extchainlink"] = make_masked("M_LandmarkExtChainlink", textures,
                                       albedo="T_LandmarkExtChainlink", rough=0.45, spec=0.48,
                                       metallic=0.62, albedo_tint=(0.78, 0.82, 0.86))
    mats["extsigngantry"] = make_pbr("M_LandmarkExtGantrySign", textures,
                                     albedo="T_LandmarkExtGantrySign", rough=0.36, spec=0.42,
                                     emissive_tex="T_LandmarkExtGantrySign", emissive_gain=0.05,
                                     two_sided=True)
    mats["extsigncurve"] = make_pbr("M_LandmarkExtSignCurve", textures,
                                    albedo="T_LandmarkExtSignCurve", rough=0.34, spec=0.42,
                                    emissive_tex="T_LandmarkExtSignCurve", emissive_gain=0.05,
                                    two_sided=True)
    mats["extsignspeed"] = make_pbr("M_LandmarkExtSignSpeed", textures,
                                    albedo="T_LandmarkExtSignSpeed", rough=0.34, spec=0.42,
                                    emissive_tex="T_LandmarkExtSignSpeed", emissive_gain=0.05,
                                    two_sided=True)
    mats["extsignwhite"] = make_pbr("M_LandmarkExtSignWhite", textures,
                                    albedo="T_LandmarkExtSignWhite", rough=0.40, spec=0.36,
                                    two_sided=True)
    mats["extbanner"] = make_pbr("M_LandmarkExtBanner", textures, albedo="T_LandmarkExtBanner",
                                 rough=0.62, spec=0.26, emissive_tex="T_LandmarkExtBanner",
                                 emissive_gain=0.03, two_sided=True)
    mats["exttimber"] = make_pbr("M_LandmarkExtTimber", textures, albedo="T_LandmarkExtTimber",
                                 normal="T_LandmarkExtTimberN", rough=0.72, spec=0.26)
    mats["extceramic"] = make_pbr("M_LandmarkExtCeramic", textures, rough=0.22, spec=0.55,
                                  albedo_tint=(0.86, 0.82, 0.70))
    mats["extcable"] = make_pbr("M_LandmarkExtCable", textures, rough=0.50, spec=0.34,
                                albedo_tint=(0.045, 0.045, 0.05))
    mats["extwindow"] = make_pbr("M_LandmarkExtShoji", textures, albedo="T_LandmarkExtShoji",
                                 rough=0.80, spec=0.15, albedo_tint=(1.12, 1.05, 0.90),
                                 emissive_tex="T_LandmarkExtShoji", emissive_gain=0.55)
    mats["extstone"] = mats["stone"]
    mats["extwood"] = mats["timber"]
    mats["extbooth"] = mats["extplaster"]
    mats["extglass"] = mats["carglass"]
    return mats


def import_mesh(name, materials):
    if name in EXT_MESH_NAMES and (ext_source / (name + ".glb")).exists():
        glb_path = (ext_source / (name + ".glb")).resolve()
    else:
        glb_path = (source / (name + ".glb")).resolve()
    if not glb_path.exists():
        raise RuntimeError("Missing landmark mesh: " + str(glb_path))
    staging = MESH_DIR + "/_tmp_" + name
    if editor.does_directory_exist(staging):
        editor.delete_directory(staging)
    mesh = import_single_mesh(glb_path, staging)
    target = MESH_DIR + "/" + name
    if editor.does_asset_exist(target):
        editor.delete_asset(target)
    if not editor.rename_asset(mesh.get_path_name(), target):
        raise RuntimeError("Failed to move landmark mesh to " + target)
    mesh = unreal.load_asset(target)
    static_mats = list(mesh.get_editor_property("static_materials"))
    assigned = []
    for idx, sm in enumerate(static_mats):
        slot = str(sm.material_slot_name).lower()
        key = None
        for token in sorted(materials, key=len, reverse=True):
            if token in slot:
                key = token
                break
        if key is None:
            raise RuntimeError("Unmapped landmark slot on %s: %s" % (name, slot))
        mesh.set_material(idx, materials[key])
        assigned.append("%d:%s->%s" % (idx, slot, materials[key].get_name()))
    vertices = []
    try:
        vertices = set_mesh_lods(mesh, [(1.0, 1.0), (0.55, 0.16), (0.28, 0.05)], static)
    except Exception as exc:
        log("LOD generation skipped for %s: %s" % (name, exc))
    editor.save_loaded_asset(mesh, False)
    if editor.does_directory_exist(staging):
        editor.delete_directory(staging)
    bb = mesh.get_bounding_box()
    tris = mesh.get_num_triangles(0) if hasattr(mesh, "get_num_triangles") else -1
    log("mesh %s tris=%s LOD_verts=%s bounds min=(%.1f,%.1f,%.1f) max=(%.1f,%.1f,%.1f) slots=[%s]" % (
        mesh.get_path_name(), tris, vertices, bb.min.x, bb.min.y, bb.min.z, bb.max.x, bb.max.y, bb.max.z,
        ", ".join(assigned)))
    return mesh


textures = import_textures()
materials = build_materials(textures)
if not os.environ.get("APEX_LANDMARK_MATERIALS_ONLY"):
    for mesh_name in MESH_NAMES:
        import_mesh(mesh_name, materials)
editor.save_directory(ROOT, only_if_is_dirty=True)
log("DONE")
