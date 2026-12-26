"""Build the shared ApexInfinite car paint/contact-shadow masters and adapt BodyPaint.

The supplied replacement vehicles keep their imported glTF PBR materials and
embedded textures (BaseColor/Normal/MetallicRoughness/Emissive, alpha blend modes).
This script only:
  * builds the shared /Game/Cars/Materials masters (clear-coat paint with optional
    supplied livery BaseColorTexture, plus carbon/glass/lamp/standard/contact shadow),
  * re-parents each vehicle's BodyPaint material instance to M_ApexCarPaint while
    preserving its supplied BaseColorFactor, BaseColorTexture and metallic/roughness
    factors so recolouring and the gloss/matte finish control work without losing
    the supplied livery/PBR look,
  * leaves every other supplied material instance untouched and saved.

Run after import_replacement_cars.py:
  UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript=<this file> -unattended -nullrhi -nosound
"""
from pathlib import Path
import json
import os
import sys
import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from apex_material import fresh_material  # noqa: E402

ROOT = "/Game/Cars/Materials"
TEX_DIR = ROOT + "/Textures"
SRC_DIR = Path(unreal.Paths.project_dir()).resolve() / "SourceArt" / "Cars"
ALL_CARS = tuple(json.loads((Path(unreal.Paths.project_dir()).resolve() / "Tools/vehicle_ids.json").read_text(encoding="utf-8")))
CARS = tuple(c for c in os.environ.get("APEX_REPLACEMENT_CARS", "").split(",") if c) or ALL_CARS
if not set(CARS).issubset(ALL_CARS) or len(set(CARS)) != len(CARS):
    raise ValueError("Invalid APEX_REPLACEMENT_CARS selection: " + repr(CARS))
WHITE_TEX = "/InterchangeAssets/gltf/Textures/T_White_srgb"

lib = unreal.MaterialEditingLibrary
editor = unreal.EditorAssetLibrary
static = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)


def log(msg):
    unreal.log("APEX_CAR_MATERIAL " + str(msg))


def wire(src, src_out, dst, dst_in):
    if not lib.connect_material_expressions(src, src_out, dst, dst_in):
        raise RuntimeError("connect failed: %s.%s -> %s.%s" % (src.get_name(), src_out, dst.get_name(), dst_in))
    return dst


def connect_prop(mat, src, prop, outs=("",)):
    for out in outs:
        if lib.connect_material_property(src, out, prop):
            return
    raise RuntimeError("connect property failed: %s -> %s" % (src.get_name(), prop))


def sparam(mat, x, y, name, default):
    n = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", float(default))
    return n


def vparam(mat, x, y, name, r, g, b, a=1.0):
    n = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", unreal.LinearColor(float(r), float(g), float(b), float(a)))
    return n


def const(mat, x, y, value):
    n = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
    n.r = float(value)
    return n


def const3(mat, x, y, r, g, b):
    n = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    n.constant = unreal.LinearColor(float(r), float(g), float(b), 1.0)
    return n


def tparam(mat, x, y, name, texture, sampler=None):
    n = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("texture", texture)
    n.set_editor_property("sampler_type", sampler or unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    return n


def mul(mat, x, y, a, a_out, b, b_out):
    n = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, x, y)
    wire(a, a_out, n, "A")
    wire(b, b_out, n, "B")
    return n


def add(mat, x, y, a, a_out, b, b_out):
    n = lib.create_material_expression(mat, unreal.MaterialExpressionAdd, x, y)
    wire(a, a_out, n, "A")
    wire(b, b_out, n, "B")
    return n


def lerp(mat, x, y, a, a_out, b, b_out, alpha, alpha_out):
    n = lib.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, x, y)
    wire(a, a_out, n, "A")
    wire(b, b_out, n, "B")
    wire(alpha, alpha_out, n, "Alpha")
    return n


def try_saturate(mat, x, y, src, src_out):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionSaturate, x, y)
    for pin in ("", "Input"):
        try:
            if lib.connect_material_expressions(src, src_out, node, pin):
                return node
        except Exception:
            pass
    raise RuntimeError("Saturate input connection failed")


def import_textures():
    specs = [("T_CarCarbon", "T_CarCarbon.png", "color"),
             ("T_CarCarbonN", "T_CarCarbonN.png", "normal"),
             ("T_CarFlakeN", "T_CarFlakeN.png", "normal")]
    tasks = []
    for _name, filename, _kind in specs:
        path = (SRC_DIR / filename).resolve()
        if not path.exists():
            raise RuntimeError("Missing car texture: " + str(path))
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(path))
        task.set_editor_property("destination_path", TEX_DIR)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    textures = {}
    for name, _filename, kind in specs:
        tex = unreal.load_asset(TEX_DIR + "/" + name)
        if not isinstance(tex, unreal.Texture2D):
            raise RuntimeError("Texture import failed: " + name)
        try:
            if kind == "normal":
                tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                tex.set_editor_property("srgb", False)
            else:
                tex.set_editor_property("srgb", True)
            tex.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
            tex.set_editor_property("address_y", unreal.TextureAddress.TA_WRAP)
        except Exception as exc:
            log("texture property skipped %s: %s" % (name, exc))
        editor.save_loaded_asset(tex)
        textures[name] = tex
        log("texture %s %dx%d" % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
    textures["white"] = unreal.load_asset(WHITE_TEX)
    return textures


def build_paint(textures):
    mat = fresh_material("M_ApexCarPaint", ROOT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_CLEAR_COAT)
    mat.set_editor_property("two_sided", False)

    # BaseColorFactor tints the optional supplied BaseColorTexture (livery/paint map).
    base_tex = tparam(mat, -1500, -360, "BaseColorTexture", textures["white"])
    base = vparam(mat, -1280, -220, "BaseColorFactor", 1.0, 1.0, 1.0, 1.0)
    base_mix = mul(mat, -700, -280, base_tex, "RGB", base, "RGB")
    connect_prop(mat, base_mix, unreal.MaterialProperty.MP_BASE_COLOR, ("",))

    metal = sparam(mat, -1280, -60, "MetallicFactor", 0.4)
    connect_prop(mat, metal, unreal.MaterialProperty.MP_METALLIC)

    rough = sparam(mat, -1280, 60, "RoughnessFactor", 0.22)
    finish = sparam(mat, -1280, 180, "Finish", 0.0)
    matte_rough = const(mat, -1000, 240, 0.62)
    rough_mix = lerp(mat, -720, 120, rough, "", matte_rough, "", finish, "")
    connect_prop(mat, rough_mix, unreal.MaterialProperty.MP_ROUGHNESS)

    cc = sparam(mat, -1280, 320, "ClearCoatFactor", 1.0)
    cc_off = const(mat, -1000, 380, 0.0)
    cc_mix = lerp(mat, -720, 320, cc, "", cc_off, "", finish, "")
    connect_prop(mat, cc_mix, unreal.MaterialProperty.MP_CUSTOM_DATA0)

    cc_rough = sparam(mat, -1280, 480, "ClearCoatRoughnessFactor", 0.045)
    matte_cc = const(mat, -1000, 540, 0.38)
    cc_rough_mix = lerp(mat, -720, 460, cc_rough, "", matte_cc, "", finish, "")
    connect_prop(mat, cc_rough_mix, unreal.MaterialProperty.MP_CUSTOM_DATA1)

    spec = const(mat, -720, 580, 0.5)
    connect_prop(mat, spec, unreal.MaterialProperty.MP_SPECULAR)

    coord = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1600, 720)
    uv = sparam(mat, -1600, 860, "UVTiling", 12.0)
    uv_scaled = mul(mat, -1360, 760, coord, "", uv, "")
    flake = tparam(mat, -1120, 700, "FlakeNormal", textures["T_CarFlakeN"],
                   unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    wire(uv_scaled, "", flake, "Coordinates")
    connect_prop(mat, flake, unreal.MaterialProperty.MP_NORMAL, ("RGB",))
    try:
        cc_out = lib.create_material_expression(mat, unreal.MaterialExpressionClearCoatNormalCustomOutput, -900, 920)
        flake_cc = tparam(mat, -1200, 920, "FlakeNormalCoat", textures["T_CarFlakeN"],
                          unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        wire(uv_scaled, "", flake_cc, "Coordinates")
        wire(flake_cc, "RGB", cc_out, "Input")
    except Exception as exc:
        log("clear coat normal skipped: %s" % exc)
    editor.save_loaded_asset(mat)
    log("master M_ApexCarPaint built")
    return mat


def build_carbon(textures):
    mat = fresh_material("M_ApexCarCarbon", ROOT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_CLEAR_COAT)
    mat.set_editor_property("two_sided", False)
    coord = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1500, -240)
    uv = sparam(mat, -1500, -100, "UVTiling", 18.0)
    uv_scaled = mul(mat, -1260, -180, coord, "", uv, "")
    weave = tparam(mat, -1000, -280, "BaseColorTexture", textures["T_CarCarbon"])
    wire(uv_scaled, "", weave, "Coordinates")
    base = vparam(mat, -1000, -60, "BaseColorFactor", 1.0, 1.0, 1.0, 1.0)
    base_mix = mul(mat, -680, -200, weave, "RGB", base, "RGB")
    connect_prop(mat, base_mix, unreal.MaterialProperty.MP_BASE_COLOR, ("",))
    normal = tparam(mat, -1000, 180, "NormalTexture", textures["T_CarCarbonN"],
                    unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    wire(uv_scaled, "", normal, "Coordinates")
    connect_prop(mat, normal, unreal.MaterialProperty.MP_NORMAL, ("RGB",))
    connect_prop(mat, sparam(mat, -1000, 380, "MetallicFactor", 0.38), unreal.MaterialProperty.MP_METALLIC)
    connect_prop(mat, sparam(mat, -1000, 480, "RoughnessFactor", 0.32), unreal.MaterialProperty.MP_ROUGHNESS)
    connect_prop(mat, sparam(mat, -1000, 580, "ClearCoatFactor", 1.0), unreal.MaterialProperty.MP_CUSTOM_DATA0)
    connect_prop(mat, sparam(mat, -1000, 680, "ClearCoatRoughnessFactor", 0.055),
                 unreal.MaterialProperty.MP_CUSTOM_DATA1)
    connect_prop(mat, const(mat, -700, 560, 0.5), unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("master M_ApexCarCarbon built")
    return mat


def build_standard(textures):
    mat = fresh_material("M_ApexCarStandard", ROOT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("two_sided", False)
    coord = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1500, -360)
    uv = sparam(mat, -1500, -220, "UVTiling", 1.0)
    uv_scaled = mul(mat, -1260, -300, coord, "", uv, "")
    tex = tparam(mat, -1000, -400, "BaseColorTexture", textures["white"])
    wire(uv_scaled, "", tex, "Coordinates")
    base = vparam(mat, -1000, -180, "BaseColorFactor", 1.0, 1.0, 1.0, 1.0)
    base_mix = mul(mat, -680, -320, tex, "RGB", base, "RGB")
    connect_prop(mat, base_mix, unreal.MaterialProperty.MP_BASE_COLOR, ("",))
    connect_prop(mat, sparam(mat, -1000, 20, "MetallicFactor", 0.0), unreal.MaterialProperty.MP_METALLIC)
    connect_prop(mat, sparam(mat, -1000, 120, "RoughnessFactor", 0.5), unreal.MaterialProperty.MP_ROUGHNESS)
    connect_prop(mat, sparam(mat, -1000, 220, "SpecularFactor", 0.5), unreal.MaterialProperty.MP_SPECULAR)
    em_tex = tparam(mat, -1000, 340, "EmissiveTexture", textures["white"])
    wire(uv_scaled, "", em_tex, "Coordinates")
    em_col = vparam(mat, -1000, 560, "EmissiveFactor", 0.0, 0.0, 0.0, 1.0)
    em_str = sparam(mat, -1000, 780, "EmissiveStrength", 1.0)
    em_boost = sparam(mat, -1000, 880, "EmissiveBoost", 1.0)
    em_a = mul(mat, -700, 640, em_tex, "RGB", em_col, "RGB")
    em_b = mul(mat, -480, 720, em_a, "", em_str, "")
    em_c = mul(mat, -260, 780, em_b, "", em_boost, "")
    connect_prop(mat, em_c, unreal.MaterialProperty.MP_EMISSIVE_COLOR, ("",))
    editor.save_loaded_asset(mat)
    log("master M_ApexCarStandard built")
    return mat


def build_lamp(textures):
    mat = fresh_material("M_ApexCarLamp", ROOT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("two_sided", False)
    base = vparam(mat, -1000, -160, "BaseColorFactor", 1.0, 1.0, 1.0, 1.0)
    base_dark = mul(mat, -680, -100, base, "RGB", const(mat, -1000, 20, 0.35), "")
    connect_prop(mat, base_dark, unreal.MaterialProperty.MP_BASE_COLOR, ("",))
    em_col = vparam(mat, -1000, 160, "EmissiveFactor", 1.0, 1.0, 1.0, 1.0)
    em_str = sparam(mat, -1000, 380, "EmissiveStrength", 1.0)
    em_boost = sparam(mat, -1000, 480, "EmissiveBoost", 3.4)
    em_a = mul(mat, -700, 240, em_col, "RGB", em_str, "")
    em_b = mul(mat, -460, 320, em_a, "", em_boost, "")
    connect_prop(mat, em_b, unreal.MaterialProperty.MP_EMISSIVE_COLOR, ("",))
    connect_prop(mat, sparam(mat, -700, 460, "RoughnessFactor", 0.18), unreal.MaterialProperty.MP_ROUGHNESS)
    connect_prop(mat, sparam(mat, -700, 560, "MetallicFactor", 0.1), unreal.MaterialProperty.MP_METALLIC)
    connect_prop(mat, const(mat, -700, 660, 0.6), unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("master M_ApexCarLamp built")
    return mat


def build_glass(textures):
    mat = fresh_material("M_ApexCarGlass", ROOT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    mat.set_editor_property("two_sided", True)
    tex = tparam(mat, -1500, -360, "BaseColorTexture", textures["white"])
    base = vparam(mat, -1500, -140, "BaseColorFactor", 0.04, 0.06, 0.08, 0.7)
    base_rgb = mul(mat, -1160, -280, tex, "RGB", base, "RGB")
    base_dim = mul(mat, -900, -200, base_rgb, "", const(mat, -1500, 60, 0.35), "")
    connect_prop(mat, base_dim, unreal.MaterialProperty.MP_BASE_COLOR, ("",))
    fresnel = lib.create_material_expression(mat, unreal.MaterialExpressionFresnel, -1500, 260)
    fresnel.set_editor_property("exponent", 4.2)
    fresnel.set_editor_property("base_reflect_fraction", 0.05)
    refl_vec = lib.create_material_expression(mat, unreal.MaterialExpressionReflectionVectorWS, -1500, 420)
    cube = unreal.load_asset("/Game/Studio/modern_buildings_2_1k")
    if cube:
        cube_sample = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -1180, 380)
        cube_sample.set_editor_property("texture", cube)
        cube_sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        wire(refl_vec, "", cube_sample, "UVs")
        refl_strength = sparam(mat, -1180, 580, "ReflectionStrength", 0.85)
        refl_tint = vparam(mat, -1180, 700, "ReflectionTint", 0.86, 0.94, 1.0, 1.0)
        refl_fres = mul(mat, -880, 360, fresnel, "", refl_strength, "")
        refl_mix = add(mat, -660, 420, refl_fres, "", const(mat, -880, 520, 0.02), "")
        refl_c = mul(mat, -440, 420, cube_sample, "RGB", refl_mix, "")
        refl_t = mul(mat, -220, 460, refl_c, "", refl_tint, "RGB")
        connect_prop(mat, refl_t, unreal.MaterialProperty.MP_EMISSIVE_COLOR, ("",))
    opacity_factor = sparam(mat, -1500, 900, "OpacityFactor", 1.0)
    fresnel_opacity = sparam(mat, -1500, 1000, "FresnelOpacity", 0.45)
    a0 = mul(mat, -1160, 860, tex, "A", base, "A")
    a1 = mul(mat, -920, 900, a0, "", opacity_factor, "")
    fres_amt = mul(mat, -1160, 1020, fresnel, "", fresnel_opacity, "")
    opacity = try_saturate(mat, -420, 920, add(mat, -660, 920, a1, "", fres_amt, ""), "")
    connect_prop(mat, opacity, unreal.MaterialProperty.MP_OPACITY, ("",))
    connect_prop(mat, sparam(mat, -700, 60, "RoughnessFactor", 0.045), unreal.MaterialProperty.MP_ROUGHNESS)
    connect_prop(mat, sparam(mat, -700, 160, "MetallicFactor", 0.5), unreal.MaterialProperty.MP_METALLIC)
    connect_prop(mat, const(mat, -700, 260, 1.0), unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("master M_ApexCarGlass built")
    return mat


def build_contact_shadow():
    """Soft unlit radial ground shadow under the car (no external texture needed)."""
    mat = fresh_material("M_ApexCarContactShadow", ROOT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", False)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1200, 0)
    center = lib.create_material_expression(mat, unreal.MaterialExpressionConstant2Vector, -1200, 120)
    center.set_editor_property("r", 0.5)
    center.set_editor_property("g", 0.5)
    dist = lib.create_material_expression(mat, unreal.MaterialExpressionDistance, -1000, 40)
    wire(uv, "", dist, "A")
    wire(center, "", dist, "B")
    radius = mul(mat, -800, 40, dist, "", const(mat, -820, 120, 2.0), "")
    invert = lib.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -620, 40)
    wire(radius, "", invert, "")
    sphere = try_saturate(mat, -450, 40, invert, "")
    strength = sparam(mat, -280, 200, "OpacityFactor", 0.58)
    opacity = mul(mat, -80, 80, sphere, "", strength, "")
    connect_prop(mat, opacity, unreal.MaterialProperty.MP_OPACITY, ("",))
    connect_prop(mat, const3(mat, -280, -160, 0.0, 0.0, 0.0), unreal.MaterialProperty.MP_EMISSIVE_COLOR, ("",))
    editor.save_loaded_asset(mat)
    log("master M_ApexCarContactShadow built")
    return mat


def get_vec(mic, name, default):
    try:
        v = lib.get_material_instance_vector_parameter_value(mic, name)
        return unreal.LinearColor(v.r, v.g, v.b, v.a)
    except Exception:
        return default


def get_float(mic, name, default):
    try:
        return float(lib.get_material_instance_scalar_parameter_value(mic, name))
    except Exception:
        return default


def get_tex(mic, name, white):
    try:
        t = lib.get_material_instance_texture_parameter_value(mic, name)
        if isinstance(t, unreal.Texture2D) and "T_White" not in t.get_path_name() and "White" not in t.get_path_name():
            return t
    except Exception:
        pass
    return white


def material_instances(folder):
    out = []
    for path in editor.list_assets(folder, recursive=True, include_folder=False):
        data = editor.find_asset_data(path)
        if str(data.asset_class_path.asset_name) in ("MaterialInstanceConstant", "MaterialInstance"):
            asset = unreal.load_asset(path)
            if asset:
                out.append((path, asset))
    return out


def process_cars(masters, textures):
    white = textures["white"]
    totals = {"paint": 0, "preserved": 0}
    for car in CARS:
        rig_folder = "/Game/Cars/Rig/" + car
        body = unreal.load_asset(rig_folder + "/Body")
        if not body:
            raise RuntimeError("Missing imported rig Body for " + car)
        stats = {"paint": 0, "preserved": 0}
        for path, mic in material_instances(rig_folder):
            name = mic.get_name()
            if "bodypaint" in name.lower():
                bc = get_vec(mic, "BaseColorFactor", unreal.LinearColor(1, 1, 1, 1))
                metal = get_float(mic, "MetallicFactor", 0.55)
                rough = get_float(mic, "RoughnessFactor", 0.18)
                cc = get_float(mic, "ClearCoatFactor", 1.0)
                ccr = get_float(mic, "ClearCoatRoughnessFactor", 0.05)
                bctex = get_tex(mic, "BaseColorTexture", white)
                lib.set_material_instance_parent(mic, masters["paint"])
                lib.clear_all_material_instance_parameters(mic)
                lib.set_material_instance_vector_parameter_value(mic, "BaseColorFactor", bc)
                lib.set_material_instance_texture_parameter_value(mic, "BaseColorTexture", bctex)
                lib.set_material_instance_scalar_parameter_value(
                    mic, "MetallicFactor", min(max(metal, 0.32), 0.85))
                lib.set_material_instance_scalar_parameter_value(
                    mic, "RoughnessFactor", min(max(rough, 0.14), 0.30))
                lib.set_material_instance_scalar_parameter_value(mic, "ClearCoatFactor", max(cc, 0.8))
                lib.set_material_instance_scalar_parameter_value(
                    mic, "ClearCoatRoughnessFactor", min(max(ccr, 0.035), 0.07))
                lib.set_material_instance_scalar_parameter_value(mic, "Finish", 0.0)
                lib.set_material_instance_scalar_parameter_value(mic, "UVTiling", 40.0)
                try:
                    lib.update_material_instance(mic)
                except Exception:
                    pass
                editor.save_loaded_asset(mic)
                log("%s BodyPaint -> M_ApexCarPaint baseTex=%s baseColor=(%.3f,%.3f,%.3f)" % (
                    car, bctex.get_name() if bctex else None, bc.r, bc.g, bc.b))
                stats["paint"] += 1
            else:
                # Keep every other supplied material instance and its textures intact.
                editor.save_loaded_asset(mic)
                stats["preserved"] += 1
        for key, value in stats.items():
            totals[key] += value
        log("%s materials: %s" % (car, stats))
        editor.save_directory(rig_folder, only_if_is_dirty=True)
        shell = unreal.load_asset("/Game/Cars/Blender/SM_" + car + "_shell")
        if shell:
            editor.save_loaded_asset(shell)
    log("TOTAL " + str(totals))


log("start")
if os.environ.get("APEX_REBIND_ONLY") == "1":
    # Geometry-only reimports must keep shared masters and other vehicles intact.
    textures = {"white": unreal.load_asset(WHITE_TEX)}
    masters = {"paint": unreal.load_asset(ROOT + "/M_ApexCarPaint")}
    if not masters["paint"] or not textures["white"]:
        raise RuntimeError("Build the shared car materials before a partial rebind")
else:
    textures = import_textures()
    masters = {
        "paint": build_paint(textures),
        "carbon": build_carbon(textures),
        "standard": build_standard(textures),
        "lamp": build_lamp(textures),
        "glass": build_glass(textures),
    }
    build_contact_shadow()
process_cars(masters, textures)
editor.save_directory(ROOT, only_if_is_dirty=True)
log("DONE")
