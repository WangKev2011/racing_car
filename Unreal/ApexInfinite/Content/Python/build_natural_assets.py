"""Builds the CC0 photographic scenery layer under /Game/World/Natural and
rebuilds the world materials (/Game/World/Materials, /Game/World/Horizon).

Sources: Poly Haven (CC0) textures, HDRIs, leaf atlases and plant/rock models
downloaded by SourceArt/Natural/fetch_cc0_assets.py; card atlases are composed
by SourceArt/Natural/build_atlases.py from CC0 leaf sprites; the tree meshes are
the repo-original branching skeletons from SourceArt/Foliage re-skinned with the
photographic card atlases.

Run from the repository root:
  UnrealEditor-Cmd.exe Unreal/ApexInfinite/ApexInfinite.uproject ^
    -ExecutePythonScript=Unreal/ApexInfinite/Content/Python/build_natural_assets.py ^
    -unattended -nullrhi -nosound -NoSplash -NoP4 -stdout
"""
from pathlib import Path
import json
import os
import unreal

from apex_import import import_file, import_task, static_mesh_paths, material_slot_names, set_mesh_lods
from apex_material import const, fresh_material, mul, tex_sample, wire_any

PROJECT = Path(unreal.Paths.project_dir())
NAT = PROJECT / "SourceArt" / "Natural"
FOL = PROJECT / "SourceArt" / "Foliage"
TEX_DIR = "/Game/World/Natural/Textures"
HDRI_DIR = "/Game/World/Natural/HDRI"
MAT_DIR = "/Game/World/Natural/Materials"
MESH_DIR = "/Game/World/Natural/Meshes"

lib = unreal.MaterialEditingLibrary
editor = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
static = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)
SKIP_TEX = bool(os.environ.get("APEX_NAT_SKIP_TEXTURES"))
ONLY_MATS = bool(os.environ.get("APEX_NAT_ONLY_MATERIALS"))


def log(msg):
    unreal.log("APEX_NAT " + str(msg))


# ---------------------------------------------------------------------------
# Texture import helpers
# ---------------------------------------------------------------------------
def texture_kind(name):
    low = name.lower()
    if "nor_dx" in low or low.endswith("_nor_2k") or low.endswith("n"):
        if low.endswith("_n"):
            return "normal"
        if "nor_dx" in low or "_nor_" in low:
            return "normal"
    if low.endswith("_arm_2k") or "_arm_" in low:
        return "arm"
    if "_alpha_" in low or low.endswith("_alpha"):
        return "alpha"
    return "color"


def configure_texture(tex, name, kind, wrap=True, card=False):
    try:
        if kind == "normal":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
        elif kind == "arm":
            try:
                tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            except Exception:
                pass
            tex.set_editor_property("srgb", False)
        elif kind == "alpha":
            tex.set_editor_property("srgb", False)
        else:
            tex.set_editor_property("srgb", True)
        tex.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP if wrap else unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("address_y", unreal.TextureAddress.TA_WRAP if wrap else unreal.TextureAddress.TA_CLAMP)
        if card:
            try:
                tex.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.34))
            except Exception as exc:
                log("alpha thresholds skipped " + name + ": " + str(exc))
    except Exception as exc:
        log("texture cfg skipped %s: %s" % (name, exc))
    editor.save_loaded_asset(tex)


def collect_texture_jobs():
    jobs = []  # (path, kind, wrap, card)
    # PBR ground / surface sets: use diffuse, normal (dx), arm only.
    tex_root = NAT / "Textures"
    for d in sorted(tex_root.iterdir()):
        if not d.is_dir():
            continue
        for f in sorted(d.glob("*.jpg")):
            low = f.name.lower()
            if "_diffuse_" in low:
                jobs.append((f, "color", True, False))
            elif "_nor_dx_" in low:
                jobs.append((f, "normal", True, False))
            elif "_arm_" in low:
                jobs.append((f, "arm", True, False))
    # Card atlases (RGBA png) from our composition script.
    for f in sorted((NAT / "CardAtlases").glob("*.png")):
        stem = f.stem
        if stem.endswith("N"):
            jobs.append((f, "normal", True, False))
        elif stem in ("T_Nat_GrassBlade", "T_Nat_Petal"):
            jobs.append((f, "color", True, False))
        else:
            jobs.append((f, "color", False, True))
    # Source leaf/twig/bark atlases from Poly Haven (bark maps are used by tree materials).
    atl = NAT / "Atlases"
    if atl.exists():
        for d in sorted(atl.iterdir()):
            if not d.is_dir():
                continue
            for f in sorted(d.glob("*.jpg")):
                low = f.name.lower()
                if "_nor_dx_" in low:
                    jobs.append((f, "normal", True, False))
                elif "_arm_" in low:
                    jobs.append((f, "arm", True, False))
                else:
                    jobs.append((f, "color", True, False))
    # Poly Haven plant / rock model maps.
    for d in sorted((NAT / "Vegetation").iterdir()):
        if not d.is_dir():
            continue
        for f in sorted((d / "tex").glob("*")):
            low = f.name.lower()
            if "_diff_" in low:
                jobs.append((f, "color", True, False))
            elif "_nor_" in low:
                jobs.append((f, "normal", True, False))
            elif "_arm_" in low:
                jobs.append((f, "arm", True, False))
            elif "_alpha_" in low:
                jobs.append((f, "alpha", False, False))
    return jobs


def import_textures():
    if SKIP_TEX:
        log("skipping texture import")
        return
    jobs = collect_texture_jobs()
    tasks = []
    for path, _kind, _wrap, _card in jobs:
        tasks.append(import_task(path.resolve(), TEX_DIR))
    log("importing %d natural textures" % len(tasks))
    tools.import_asset_tasks(tasks)
    by_name = {}
    for path, kind, wrap, card in jobs:
        name = path.stem
        tex = unreal.load_asset(TEX_DIR + "/" + name)
        if not isinstance(tex, unreal.Texture2D):
            raise RuntimeError("Natural texture import failed: " + name)
        configure_texture(tex, name, kind, wrap=wrap, card=card)
        by_name[name] = tex
    log("textures ready: %d" % len(by_name))
    # HDRIs (4k .hdr -> Texture2D)
    hdri_files = {
        "SkyA": "kloofendal_48d_partly_cloudy_puresky_4k.hdr",
        "SkyB": "kloofendal_38d_partly_cloudy_puresky_4k.hdr",
        "SkyC": "evening_road_01_puresky_4k.hdr",
        "SkyD": "kloofendal_overcast_puresky_4k.hdr",
        "SkyE": "belfast_sunset_puresky_4k.hdr",
    }
    ht = []
    for _key, fn in hdri_files.items():
        fp = NAT / "HDRI" / fn
        if fp.exists():
            ht.append(import_task(fp.resolve(), HDRI_DIR))
    if ht:
        tools.import_asset_tasks(ht)
        for _key, fn in hdri_files.items():
            tex = unreal.load_asset(HDRI_DIR + "/" + Path(fn).stem)
            if isinstance(tex, unreal.Texture2D):
                try:
                    tex.set_editor_property("srgb", False)
                    tex.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
                    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
                    editor.save_loaded_asset(tex)
                except Exception as exc:
                    log("hdri cfg skipped %s: %s" % (fn, exc))
                log("hdri %s %dx%d" % (fn, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
    save_asset_registry()


def T(name):
    tex = unreal.load_asset(TEX_DIR + "/" + name)
    if not isinstance(tex, unreal.Texture2D):
        raise RuntimeError("Missing natural texture: " + name)
    return tex


def save_asset_registry():
    # Nothing persisted; assets are saved individually.
    pass


# ---------------------------------------------------------------------------
# Material graph helpers
# ---------------------------------------------------------------------------
def scalar_param(mat, x, y, name, default):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", float(default))
    return node


def vector_param(mat, x, y, name, rgba):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(rgba[0], rgba[1], rgba[2], rgba[3] if len(rgba) > 3 else 1.0))
    return node


def const3(mat, x, y, r, g, b):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    node.constant = unreal.LinearColor(float(r), float(g), float(b), 1.0)
    return node


def tex_obj(mat, x, y, texture):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureObject, x, y)
    node.set_editor_property("texture", texture)
    return node


def custom_output(mat, x, y, inputs, code, out_type):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    pins = []
    for name, _src, _out in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    node.set_editor_property("inputs", pins)
    node.set_editor_property("output_type", out_type)
    node.set_editor_property("code", code)
    for name, src, out in inputs:
        ok = lib.connect_material_expressions(src, out, node, name)
        if not ok:
            raise RuntimeError("custom input connect failed: %s -> %s" % (src.get_name(), name))
    return node


F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3


def uv_node(mat, x, y, index=0, u=1.0, v=1.0):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, x, y)
    try:
        node.set_editor_property("coordinate_index", int(index))
    except Exception:
        pass
    node.set_editor_property("u_tiling", float(u))
    node.set_editor_property("v_tiling", float(v))
    return node


def flipped_uv(mat, x, y):
    uv = uv_node(mat, x, y, 0, 1.0, -1.0)
    off = lib.create_material_expression(mat, unreal.MaterialExpressionConstant2Vector, x, y + 110)
    off.set_editor_property("g", 1.0)
    add = lib.create_material_expression(mat, unreal.MaterialExpressionAdd, x + 200, y + 40)
    wire_any(uv, ("",), add, "A")
    wire_any(off, ("",), add, "B")
    return add


def inst_tint(mat, x, y, default_rgb=(1.0, 1.0, 1.0)):
    """PerInstanceCustomData3Vector RGB with fallback when custom data is zero."""
    inst = lib.create_material_expression(mat, unreal.MaterialExpressionPerInstanceCustomData3Vector, x, y)
    inst.set_editor_property("data_index", 0)
    inst.set_editor_property("const_default_value", unreal.LinearColor(default_rgb[0], default_rgb[1], default_rgb[2], 1.0))
    ones = const3(mat, x, y + 200, 1.0, 1.0, 1.0)
    dot = lib.create_material_expression(mat, unreal.MaterialExpressionDotProduct, x + 240, y + 120)
    wire_any(inst, ("",), dot, "A")
    wire_any(ones, ("",), dot, "B")
    thresh = const(mat, x + 240, y + 240, 0.001)
    fallback = const3(mat, x + 240, y + 340, default_rgb[0], default_rgb[1], default_rgb[2])
    choose = lib.create_material_expression(mat, unreal.MaterialExpressionIf, x + 480, y + 80)
    wire_any(dot, ("",), choose, "A")
    wire_any(thresh, ("",), choose, "B")
    wire_any(inst, ("",), choose, "AGreaterThanB")
    wire_any(fallback, ("",), choose, "AEqualsB")
    wire_any(fallback, ("",), choose, "ALessThanB")
    return choose


# ---------------------------------------------------------------------------
# World materials
# ---------------------------------------------------------------------------
TERRAIN_COLOR_CODE = """
float3 p = P;
float3 w = float3(W1.x, W1.y, W2.x);
float3 w2 = float3(W2.y, W3.x, W3.y);
float s = max(w.x + w.y + w.z + w2.x + w2.y + w2.z, 1e-4);
w /= s; w2 /= s;
float3 cG = Texture2DSample(Grass, GrassSampler, p.xy / 310.0).rgb;
float3 cD = Texture2DSample(Duff, DuffSampler, p.xy / 410.0).rgb;
float2 sandUV = float2(p.x * 0.866 - p.y * 0.5, p.x * 0.5 + p.y * 0.866) / 520.0;
float3 cSa = Texture2DSample(Sand, SandSampler, sandUV).rgb;
float3 cSn = Texture2DSample(Snow, SnowSampler, p.xy / 470.0).rgb;
float3 cGr = Texture2DSample(Gravel, GravelSampler, p.xy / 230.0).rgb;
float3 an = abs(normalize(N));
an /= max(an.x + an.y + an.z, 1e-4);
float3 cR = Texture2DSample(Rock, RockSampler, p.zy / 390.0).rgb * an.x
          + Texture2DSample(Rock, RockSampler, p.xz / 390.0).rgb * an.y
          + Texture2DSample(Rock, RockSampler, p.xy / 390.0).rgb * an.z;
// Strata banding & wind ripples break the tiling of rock cliffs and dunes.
float strataBand = 0.5 + 0.5 * sin(p.z * 0.052 + 0.7 * sin(p.x * 0.011 + p.y * 0.013));
cR *= 0.84 + 0.30 * strataBand;
float ripple = sin((p.x * 0.86 + p.y * 1.45) * 0.085 + 1.3 * sin(p.x * 0.021 + p.y * 0.017));
cSa *= 1.0 + 0.075 * ripple;
// Two-scale macro variation (large weather patches + medium mottling).
float macro = sin(p.x * 0.0029 + p.y * 0.0021) * 0.45 + sin(p.x * 0.0077 - p.y * 0.0063 + 1.7) * 0.30
            + sin(p.x * 0.021 + p.y * 0.017 + 0.4) * 0.15 + sin(p.x * 0.047 - p.y * 0.039 + 2.3) * 0.10;
float3 col = cG * w.x + cD * w.y + cR * w.z + cSa * w2.x + cSn * w2.y + cGr * w2.z;
col *= 1.0 + 0.17 * macro;
float lum = max(dot(VC, float3(0.2126, 0.7152, 0.0722)), 0.02);
float3 hue = clamp(VC / lum, 0.15, 2.6);
float3 tint = lerp(float3(1, 1, 1), hue, TintStrength);
float warmExtra = saturate(w2.x + w.z * 0.8);
tint = lerp(tint, hue, warmExtra * 0.45);
float gain = clamp(0.62 + 0.80 * lum, 0.62, 1.30);
float3 outc = col * tint * gain * Brightness;
// Leaf litter / forest duff overlay carried in vertex colour alpha.
float lt = saturate(VCA) * 0.94;
if (lt > 0.001)
{
    float3 cL = Texture2DSample(Litter, LitterSampler, p.xy / 285.0).rgb;
    outc = lerp(outc, cL * tint * 1.05 * Brightness, lt);
}
return outc;
"""

TERRAIN_NORMAL_CODE = """
float3 p = P;
float s = max(W1.x + W1.y + W2.x + W2.y + W3.x + W3.y, 1e-4);
float wG = W1.x / s, wSa = W2.y / s, wSn = W3.x / s, wR = W2.x / s;
float3 ng = Texture2DSample(GrassN, GrassNSampler, p.xy / 310.0).rgb * 2.0 - 1.0;
float2 sandUV = float2(p.x * 0.866 - p.y * 0.5, p.x * 0.5 + p.y * 0.866) / 520.0;
float3 nsa = Texture2DSample(SandN, SandNSampler, sandUV).rgb * 2.0 - 1.0;
float3 nsn = Texture2DSample(SnowN, SnowNSampler, p.xy / 470.0).rgb * 2.0 - 1.0;
float3 an = abs(normalize(N));
an /= max(an.x + an.y + an.z, 1e-4);
float3 nrx = Texture2DSample(RockN, RockNSampler, p.zy / 390.0).rgb * 2.0 - 1.0;
float3 nry = Texture2DSample(RockN, RockNSampler, p.xz / 390.0).rgb * 2.0 - 1.0;
float3 nrz = Texture2DSample(RockN, RockNSampler, p.xy / 390.0).rgb * 2.0 - 1.0;
float3 nR = float3(nrx.x * an.x + nry.x * an.y + nrz.x * an.z,
                   nrx.y * an.x + nry.y * an.y + nrz.y * an.z,
                   nrz.z);
float3 nm = float3(0, 0, 1) * (1.0 - wG - wSa - wSn - wR) + ng * wG + nsa * wSa + nsn * wSn + nR * wR;
float lt = saturate(VCA);
float3 nL = Texture2DSample(LitterN, LitterNSampler, p.xy / 285.0).rgb * 2.0 - 1.0;
nm = lerp(nm, nL, lt * 0.9);
nm = normalize(float3(nm.x * NormalStrength, nm.y * NormalStrength, max(nm.z, 0.25)));
return nm;
"""

WET_MASK = """
float n = sin(P.x * 0.0135 + P.y * 0.0117) * 0.5 + sin(P.x * 0.031 - P.y * 0.027 + 1.7) * 0.32
        + sin(P.y * 0.083 + P.x * 0.067) * 0.18;
float patch = saturate((n - 0.38) * 2.4) * Wetness;
"""

ASPHALT_COLOR_CODE = """
float2 uv = UV * 1.65;
float3 d1 = Texture2DSample(ADiff, ADiffSampler, uv).rgb;
float3 d2 = Texture2DSample(ADiff, ADiffSampler, uv * 0.27 + 0.31).rgb;
float3 d = lerp(d1, d2, 0.35);
float3 col = d * VC * Brightness;
""" + WET_MASK + """
col *= lerp(1.0, 0.46, patch);
return col;
"""

ASPHALT_ROUGH_CODE = """
float2 uv = UV * 1.65;
float4 arm = Texture2DSample(AArm, AArmSampler, uv);
""" + WET_MASK + """
float r = clamp(arm.g * 1.05, 0.34, 1.0);
return lerp(r, 0.07, patch);
"""

ASPHALT_NORMAL_CODE = """
float2 uv = UV * 1.65;
float3 nn = Texture2DSample(ANorm, ANormSampler, uv).rgb * 2.0 - 1.0;
""" + WET_MASK + """
float strength = lerp(1.0, 0.30, patch) * NormalStrength;
return normalize(float3(nn.x * strength, nn.y * strength, max(nn.z, 0.1)));
"""

PAINT_COLOR_CODE = """
float2 uv = UV * 1.65;
float3 asph = Texture2DSample(ADiff, ADiffSampler, uv).rgb;
float lum = dot(asph, float3(0.2126, 0.7152, 0.0722));
float wear = saturate((lum - 0.03) * 4.5);
float2 mp = P.xy * 0.004;
float blot = 0.70 + 0.30 * (sin(mp.x * 3.1 + sin(mp.y * 2.3)) * 0.5 + 0.5);
float3 col = VC * lerp(0.48, 1.0, wear * blot);
return col * 1.05;
"""

PAINT_ROUGH_CODE = """
float2 uv = UV * 1.65;
float4 arm = Texture2DSample(AArm, AArmSampler, uv);
float2 mp = P.xy * 0.004;
float blot = 0.70 + 0.30 * (sin(mp.x * 3.1 + sin(mp.y * 2.3)) * 0.5 + 0.5);
return saturate(0.40 + (arm.g - 0.55) * 0.5 + (1.0 - blot) * 0.22);
"""

PAINT_NORMAL_CODE = """
float2 uv = UV * 1.65;
float3 nn = Texture2DSample(ANorm, ANormSampler, uv).rgb * 2.0 - 1.0;
nn.xy *= 0.45;
return normalize(float3(nn.x, nn.y, max(nn.z, 0.2)));
"""

DETAIL_COLOR_CODE = """
float3 d = Texture2DSample(ADiff, ADiffSampler, UV * 1.65).rgb;
float lum = dot(d, float3(0.3333, 0.3333, 0.3333));
return VC * (0.55 + 2.2 * lum) * 1.20;
"""

ROCK_COLOR_CODE = """
float3 n = normalize(N);
float3 an = abs(n);
an /= max(an.x + an.y + an.z, 1e-4);
float3 p = P * (0.0042 * Scale);
float3 c = Texture2DSample(RockD, RockDSampler, p.zy).rgb * an.x
         + Texture2DSample(RockD, RockDSampler, p.xz).rgb * an.y
         + Texture2DSample(RockD, RockDSampler, p.xy).rgb * an.z;
return c * Inst * 1.28;
"""

ROCK_NORMAL_CODE = """
float3 n = normalize(N);
float3 an = abs(n);
an /= max(an.x + an.y + an.z, 1e-4);
float3 p = P * (0.0042 * Scale);
float3 nx = Texture2DSample(RockN, RockNSampler, p.zy).rgb * 2.0 - 1.0;
float3 ny = Texture2DSample(RockN, RockNSampler, p.xz).rgb * 2.0 - 1.0;
float3 nz = Texture2DSample(RockN, RockNSampler, p.xy).rgb * 2.0 - 1.0;
float3 nm = float3(nx.x * an.x + ny.x * an.y + nz.x * an.z,
                   nx.y * an.x + ny.y * an.y + nz.y * an.z,
                   nx.z * an.x + ny.z * an.y + nz.z * an.z);
return normalize(lerp(float3(0, 0, 1), nm, 0.85));
"""

WATER_NORMAL_CODE = """
float2 q = P.xy * 0.0065;
float t = T * 0.80;
float wind = 0.65 + 0.35 * sin(P.x * 0.0009 + P.y * 0.0013 + 0.7);
float2 g = float2(
  0.040 * cos(q.x * 1.7 + q.y * 0.9 + t)
 + 0.018 * cos(q.y * 2.3 - q.x * 0.7 - t * 1.3)
 + 0.012 * cos(q.x * 4.1 + q.y * 3.3 + t * 1.9),
  0.022 * cos(q.x * 1.7 + q.y * 0.9 + t)
 - 0.028 * cos(q.y * 2.3 - q.x * 0.7 - t * 1.3)
 + 0.010 * cos(q.x * 4.1 + q.y * 3.3 + t * 1.9));
float2 q2 = P.xy * 0.022;
float t2 = T * 1.6;
g += float2(0.020 * cos(q2.x + q2.y * 1.3 + t2), 0.016 * cos(q2.y * 1.2 - q2.x * 0.8 - t2));
float2 q3 = P.xy * 0.065;
g += float2(0.010 * cos(q3.x * 1.1 + q3.y * 0.7 + T * 2.6), 0.008 * cos(q3.y * 1.4 - q3.x * 0.6 - T * 2.2));
g *= wind * lerp(1.0, 0.55, Winter);
return normalize(float3(g, 1.0));
"""

WATER_COLOR_CODE = """
float3 v = normalize(CamVec);
float fres = pow(1.0 - saturate(v.z), 4.4);
float3 deep = WaterColor.rgb;
float3 mid = lerp(deep, float3(0.035, 0.135, 0.145), 0.55);
float tone = 0.88 + 0.12 * sin(P.x * 0.0017 + P.y * 0.0023 + 1.1) * sin(P.y * 0.0041 - P.x * 0.0031);
float3 sky = lerp(float3(0.09, 0.15, 0.23), float3(0.22, 0.32, 0.44), saturate(0.20 + 0.80 * v.z)) * tone;
sky = lerp(sky, sky * float3(0.86, 0.92, 1.0), Winter);
float3 body = lerp(deep, mid, saturate(1.0 - v.z));
return lerp(body, sky, saturate(fres * 0.78 + 0.04));
"""


def make_terrain():
    mat = fresh_material("M_ApexTerrain", "/Game/World/Materials")
    mat.set_editor_property("two_sided", False)
    pos = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1900, -200)
    vn = lib.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1900, -80)
    vc = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -1900, 40)
    w1 = uv_node(mat, -1900, 160, 1)
    w2 = uv_node(mat, -1900, 280, 2)
    w3 = uv_node(mat, -1900, 400, 3)
    bright = scalar_param(mat, -1900, 520, "Brightness", 1.18)
    tint = scalar_param(mat, -1900, 620, "TintStrength", 0.44)
    nstr = scalar_param(mat, -1900, 720, "NormalStrength", 0.85)
    inputs = [
        ("P", pos, ""), ("N", vn, ""), ("VC", vc, "RGB"), ("VCA", vc, "A"),
        ("W1", w1, ""), ("W2", w2, ""), ("W3", w3, ""),
        ("Grass", tex_obj(mat, -1900, -520, T("grass004_diffuse_2k")), ""),
        ("Duff", tex_obj(mat, -1900, -440, T("forest_floor_diffuse_2k")), ""),
        ("Rock", tex_obj(mat, -1900, -360, T("rock_face_diffuse_2k")), ""),
        ("Sand", tex_obj(mat, -1900, -280, T("sand_02_diffuse_2k")), ""),
        ("Snow", tex_obj(mat, -1900, -200, T("snow_02_diffuse_2k")), ""),
        ("Gravel", tex_obj(mat, -1900, -120, T("gravel_ground_01_diffuse_2k")), ""),
        ("Litter", tex_obj(mat, -1900, -40, T("leafy_grass_diffuse_2k")), ""),
        ("Brightness", bright, ""), ("TintStrength", tint, ""),
    ]
    col = custom_output(mat, -1300, -300, inputs, TERRAIN_COLOR_CODE, F3)
    lib.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    nin = [
        ("P", pos, ""), ("N", vn, ""), ("VCA", vc, "A"),
        ("W1", w1, ""), ("W2", w2, ""), ("W3", w3, ""),
        ("GrassN", tex_obj(mat, -1900, 830, T("grass004_nor_dx_2k")), ""),
        ("RockN", tex_obj(mat, -1900, 910, T("rock_face_nor_dx_2k")), ""),
        ("SandN", tex_obj(mat, -1900, 990, T("sand_02_nor_dx_2k")), ""),
        ("SnowN", tex_obj(mat, -1900, 1070, T("snow_02_nor_dx_2k")), ""),
        ("LitterN", tex_obj(mat, -1900, 1150, T("leafy_grass_nor_dx_2k")), ""),
        ("NormalStrength", nstr, ""),
    ]
    nrm = custom_output(mat, -1300, 900, nin, TERRAIN_NORMAL_CODE, F3)
    lib.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(scalar_param(mat, -1300, 1180, "Roughness", 0.87), "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(scalar_param(mat, -1300, 1270, "Specular", 0.24), "", unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("M_ApexTerrain built")


def make_asphalt():
    mat = fresh_material("M_ApexAsphalt", "/Game/World/Materials")
    uv = uv_node(mat, -1900, -300, 0)
    vc = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -1900, -180)
    pos = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1900, -60)
    wet = scalar_param(mat, -1900, 60, "Wetness", 0.22)
    bright = scalar_param(mat, -1900, 160, "Brightness", 0.68)
    nstr = scalar_param(mat, -1900, 260, "NormalStrength", 1.0)
    adiff = tex_obj(mat, -1900, -520, T("asphalt_04_diffuse_4k"))
    anorm = tex_obj(mat, -1900, -440, T("asphalt_04_nor_dx_4k"))
    aarm = tex_obj(mat, -1900, -360, T("asphalt_04_arm_4k"))
    col = custom_output(mat, -1250, -260, [
        ("UV", uv, ""), ("VC", vc, "RGB"), ("P", pos, ""), ("Wetness", wet, ""), ("Brightness", bright, ""),
        ("ADiff", adiff, ""), ("AArm", aarm, "")], ASPHALT_COLOR_CODE, F3)
    lib.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rgh = custom_output(mat, -1250, 220, [
        ("UV", uv, ""), ("P", pos, ""), ("Wetness", wet, ""), ("AArm", aarm, "")], ASPHALT_ROUGH_CODE, F1)
    lib.connect_material_property(rgh, "", unreal.MaterialProperty.MP_ROUGHNESS)
    nrm = custom_output(mat, -1250, 520, [
        ("UV", uv, ""), ("P", pos, ""), ("Wetness", wet, ""), ("NormalStrength", nstr, ""), ("ANorm", anorm, "")], ASPHALT_NORMAL_CODE, F3)
    lib.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(scalar_param(mat, -1250, 800, "Specular", 0.42), "", unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("M_ApexAsphalt built")


def make_road_paint():
    mat = fresh_material("M_ApexRoadPaint", MAT_DIR)
    uv = uv_node(mat, -1900, -300, 0)
    vc = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -1900, -180)
    pos = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1900, -60)
    adiff = tex_obj(mat, -1900, -520, T("asphalt_04_diffuse_4k"))
    anorm = tex_obj(mat, -1900, -440, T("asphalt_04_nor_dx_4k"))
    aarm = tex_obj(mat, -1900, -360, T("asphalt_04_arm_4k"))
    col = custom_output(mat, -1250, -260, [
        ("UV", uv, ""), ("VC", vc, "RGB"), ("P", pos, ""), ("ADiff", adiff, "")], PAINT_COLOR_CODE, F3)
    lib.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rgh = custom_output(mat, -1250, 200, [
        ("UV", uv, ""), ("P", pos, ""), ("AArm", aarm, "")], PAINT_ROUGH_CODE, F1)
    lib.connect_material_property(rgh, "", unreal.MaterialProperty.MP_ROUGHNESS)
    nrm = custom_output(mat, -1250, 480, [("UV", uv, ""), ("ANorm", anorm, "")], PAINT_NORMAL_CODE, F3)
    lib.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(scalar_param(mat, -1250, 760, "Specular", 0.36), "", unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("M_ApexRoadPaint built")


def make_road_detail():
    mat = fresh_material("M_ApexRoadDetail", "/Game/World/Materials")
    uv = uv_node(mat, -1900, -300, 0)
    vc = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -1900, -180)
    adiff = tex_obj(mat, -1900, -520, T("asphalt_04_diffuse_4k"))
    anorm = tex_obj(mat, -1900, -440, T("asphalt_04_nor_dx_4k"))
    col = custom_output(mat, -1250, -260, [("UV", uv, ""), ("VC", vc, "RGB"), ("ADiff", adiff, "")], DETAIL_COLOR_CODE, F3)
    lib.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(scalar_param(mat, -1250, 120, "Roughness", 0.78), "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(scalar_param(mat, -1250, 220, "Specular", 0.30), "", unreal.MaterialProperty.MP_SPECULAR)
    nrm_code = "float3 nn = Texture2DSample(ANorm, ANormSampler, UV * 1.65).rgb * 2.0 - 1.0; nn.xy *= 0.5; return normalize(float3(nn.x, nn.y, max(nn.z, 0.2)));"
    nrm = custom_output(mat, -1250, 420, [("UV", uv, ""), ("ANorm", anorm, "")], nrm_code, F3)
    lib.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
    editor.save_loaded_asset(mat)
    log("M_ApexRoadDetail built")


def make_rock():
    mat = fresh_material("M_ApexRock", "/Game/World/Materials")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("two_sided", False)
    pos = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1900, -200)
    vn = lib.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1900, -80)
    inst = inst_tint(mat, -1900, 40)
    scale = scalar_param(mat, -1900, 420, "Scale", 1.0)
    rock_d = tex_obj(mat, -1900, -520, T("rock_face_diffuse_2k"))
    rock_n = tex_obj(mat, -1900, -440, T("rock_face_nor_dx_2k"))
    col = custom_output(mat, -1250, -260, [("P", pos, ""), ("N", vn, ""), ("Inst", inst, ""), ("Scale", scale, ""), ("RockD", rock_d, "")], ROCK_COLOR_CODE, F3)
    lib.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    nrm = custom_output(mat, -1250, 220, [("P", pos, ""), ("N", vn, ""), ("Scale", scale, ""), ("RockN", rock_n, "")], ROCK_NORMAL_CODE, F3)
    lib.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(scalar_param(mat, -1250, 520, "Roughness", 0.86), "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(scalar_param(mat, -1250, 610, "Specular", 0.24), "", unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("M_ApexRock built")


def make_water():
    # The lighting pack ships an authored translucent water graph. Keep it on reimport.
    if editor.does_asset_exist("/Game/World/Materials/M_ApexWater"):
        return
    mat = fresh_material("M_ApexWater", "/Game/World/Materials")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)
    pos = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1500, -260)
    time = lib.create_material_expression(mat, unreal.MaterialExpressionTime, -1500, -160)
    cam = lib.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -1500, -60)
    wcol = vector_param(mat, -1500, 60, "WaterColor", (0.014, 0.085, 0.105, 1.0))
    winter = scalar_param(mat, -1500, 180, "Winter", 0.0)
    autumn = scalar_param(mat, -1500, 280, "Autumn", 0.0)
    col = custom_output(mat, -1000, -240, [("WaterColor", wcol, ""), ("CamVec", cam, ""), ("Winter", winter, ""), ("P", pos, "")], WATER_COLOR_CODE, F3)
    lib.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    nrm = custom_output(mat, -1000, 360, [("P", pos, ""), ("T", time, ""), ("Winter", winter, "")], WATER_NORMAL_CODE, F3)
    lib.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(scalar_param(mat, -1000, 640, "Roughness", 0.075), "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(scalar_param(mat, -1000, 730, "Specular", 0.58), "", unreal.MaterialProperty.MP_SPECULAR)
    lib.connect_material_property(scalar_param(mat, -1000, 820, "Metallic", 0.0), "", unreal.MaterialProperty.MP_METALLIC)
    editor.save_loaded_asset(mat)
    log("M_ApexWater built")


SKY_CODE = """
float3 d = normalize(-ViewDir);
float cy = cos(SkyYaw), sy = sin(SkyYaw);
float3 rr = float3(d.x * cy - d.y * sy, d.x * sy + d.y * cy, d.z);
float3 sky = TextureCubeSample(SkyA, SkyASampler, rr).rgb * W0
           + TextureCubeSample(SkyB, SkyBSampler, rr).rgb * (W1 * 1.12)
           + TextureCubeSample(SkyC, SkyCSampler, rr).rgb * (W2 * 0.82)
           + TextureCubeSample(SkyD, SkyDSampler, rr).rgb * (W3 * 0.74)
           + TextureCubeSample(SkyE, SkyESampler, rr).rgb * (W4 * 0.34);
float elev = saturate(rr.z);
float3 glow = lerp(float3(1.16, 0.72, 0.42), float3(0.84, 0.68, 0.90), smoothstep(0.0, 0.42, elev));
float3 sunsetSky = sky * glow * 0.98 + float3(0.04, 0.01, 0.0) * smoothstep(0.30, 0.0, elev);
sky = lerp(sky, sunsetSky, saturate(W4 * 0.88));
sky *= SkyBright;
float lu = atan2(d.y, d.x) / 6.2831853;
float3 mountain = Texture2DSample(Alps, AlpsSampler, float2(lu + .49, .49 - d.z * 1.43)).rgb;
float3 clouds = Texture2DSample(Clouds, CloudsSampler, float2(lu + .5, .495 - d.z * 1.23)).rgb;
float3 dry = Texture2DSample(Desert, DesertSampler, float2(lu + .52, .494 - d.z * .85)).rgb;
float3 gold = Texture2DSample(Dawn, DawnSampler, float2(lu + .55, .49 - d.z * .74)).rgb;
float3 photo = lerp(mountain, clouds, smoothstep(.27, .36, d.z));
photo = lerp(lerp(photo, gold, Autumn * .72), dry, Sand);
photo = lerp(photo, photo * float3(1.02, 0.82, 0.64) * 0.92, Sand);
float plum = dot(photo, float3(.2126, .7152, .0722));
float frost = (1.0 - smoothstep(.04, .25, d.z)) * (.29 + .42 * smoothstep(.10, .58, plum));
float3 cold = lerp(plum * float3(.81, .95, 1.10), float3(.73, .82, .89), frost * (1.0 - .60 * Sand));
photo = lerp(photo, cold, Winter);
photo *= 1.10;
float upMask = smoothstep(-0.005, 0.060, d.z);
float3 col = lerp(photo, sky, upMask);
float haze = 0.10 * (1.0 - smoothstep(-0.015, 0.05, abs(d.z)));
float3 hazeCol = lerp(photo, sky, 0.60);
col = lerp(col, hazeCol, haze);
// Hold the original HDR clouds and sun detail above a warm mountain horizon.
float blue = smoothstep(.055,.48,elev);
float peach = (1.-smoothstep(.00,.23,elev)) * smoothstep(-.06,.045,d.z);
float3 dusk = col*lerp(float3(1.12,.91,.78),float3(.37,.64,1.04),blue);
dusk += peach*float3(.155,.082,.059);
col = lerp(col,dusk,Autumn*.86);
return col;
"""


def make_sky():
    path = "/Game/World/Horizon/M_RoadHorizon"
    if editor.does_asset_exist(path):
        mat = unreal.load_asset(path)
        lib.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset("M_RoadHorizon", "/Game/World/Horizon", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("is_sky", True)
    view = lib.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -2200, -500)
    inputs = [("ViewDir", view, "")]
    worlds = [
        ("Alps", "alps_field"), ("Clouds", "kloppenheim_06"),
        ("Desert", "drakensberg_solitary_mountain"), ("Dawn", "kiara_1_dawn"),
    ]
    for key, name in worlds:
        tex = unreal.load_asset("/Game/World/Horizon/" + name)
        if not tex:
            raise RuntimeError("Missing horizon panorama: " + name)
        inputs.append((key, tex_obj(mat, -2200, -420 + len(inputs) * 90, tex), ""))
    skies = [
        ("SkyA", "kloofendal_48d_partly_cloudy_puresky_4k"),
        ("SkyB", "kloofendal_38d_partly_cloudy_puresky_4k"),
        ("SkyC", "evening_road_01_puresky_4k"),
        ("SkyD", "kloofendal_overcast_puresky_4k"),
        ("SkyE", "belfast_sunset_puresky_4k"),
    ]
    for key, name in skies:
        tex = unreal.load_asset(HDRI_DIR + "/" + name)
        if not tex:
            raise RuntimeError("Missing HDRI texture: " + name)
        log("sky texture %s class=%s" % (name, tex.get_class().get_name()))
        inputs.append((key, tex_obj(mat, -2200, -420 + len(inputs) * 90, tex), ""))
    for i in range(5):
        inputs.append(("W%d" % i, scalar_param(mat, -2200, -420 + len(inputs) * 70, "W%d" % i, 1.0 if i == 0 else 0.0), ""))
    inputs.append(("SkyYaw", scalar_param(mat, -2200, 500, "SkyYaw", 0.0), ""))
    inputs.append(("SkyBright", scalar_param(mat, -2200, 600, "SkyBright", 0.90), ""))
    inputs.append(("Sand", scalar_param(mat, -2200, 700, "Sand", 0.0), ""))
    inputs.append(("Autumn", scalar_param(mat, -2200, 800, "Autumn", 0.0), ""))
    inputs.append(("Winter", scalar_param(mat, -2200, 900, "Winter", 0.0), ""))
    node = custom_output(mat, -1500, -300, inputs, SKY_CODE, F3)
    lib.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    editor.save_loaded_asset(mat)
    log("M_RoadHorizon (HDRI sky) built")


# ---------------------------------------------------------------------------
# Foliage / bark / plant materials
# ---------------------------------------------------------------------------
FROST_CODE = """
float l = saturate(dot(C, float3(0.3333, 0.3333, 0.3333)) * 2.4);
float3 frosted = lerp(C, float3(0.78, 0.84, 0.90), saturate(Frost * (0.55 + 0.40 * l)));
return frosted;
"""


def make_card_foliage(name, card_tex_name, boost=1.12, rough=0.58, blossom=False):
    mat = fresh_material(name, MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("opacity_mask_clip_value", 0.34)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    uv = flipped_uv(mat, -1700, -260)
    sample = tex_sample(mat, -1250, -220, T(card_tex_name))
    wire_any(uv, ("",), sample, "Coordinates")
    tint = inst_tint(mat, -1500, 140)
    base_node = sample
    out = "RGB"
    if blossom:
        code = """
float3 c = C;
float lum = dot(c, float3(0.2126, 0.7152, 0.0722));
float l = saturate(lum * 3.4);
float3 deep = float3(0.55, 0.16, 0.28);
float3 mid = float3(0.92, 0.48, 0.62);
float3 pale = float3(1.06, 0.88, 0.93);
float3 pink = lerp(deep, mid, smoothstep(0.0, 0.55, l));
pink = lerp(pink, pale, smoothstep(0.45, 1.0, l));
float stem = saturate((c.r - c.g) * 3.5);
return lerp(pink, float3(0.36, 0.22, 0.18), stem * 0.65);
"""
        base_node = custom_output(mat, -980, -120, [("C", sample, "RGB")], code, F3)
        out = ""
    base = mul(mat, -700, -100, base_node, (out,), tint, ("",))
    boost_c = const(mat, -700, 120, boost)
    col = mul(mat, -480, -40, base, ("",), boost_c, ("",))
    frost = scalar_param(mat, -700, 220, "Frost", 0.0)
    col_f = custom_output(mat, -240, -80, [("C", col, ""), ("Frost", frost, "")], FROST_CODE, F3)
    lib.connect_material_property(col_f, "", unreal.MaterialProperty.MP_BASE_COLOR)
    sub = mul(mat, -60, 120, col_f, ("",), const(mat, -240, 160, 0.34), ("",))
    lib.connect_material_property(sub, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    if blossom:
        lib.connect_material_property(sample, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    else:
        lib.connect_material_property(sample, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    lib.connect_material_property(const(mat, -480, 260, rough), "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(const(mat, -480, 340, 0.22), "", unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("card material %s built" % name)
    return mat


def make_core_foliage(name, card_tex_name, boost=0.92, rough=0.70, blossom=False):
    """Opaque two-sided inner-canopy material sampling the dense centre of a CC0
    leaf atlas, used on the library tree canopy blobs behind the outer leaf cards."""
    mat = fresh_material(name, MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    uv = flipped_uv(mat, -1700, -260)
    sample = tex_sample(mat, -1250, -220, T(card_tex_name))
    wire_any(uv, ("",), sample, "Coordinates")
    tint = inst_tint(mat, -1500, 140)
    base_node = sample
    out = "RGB"
    if blossom:
        code = """
float3 c = C;
float lum = dot(c, float3(0.2126, 0.7152, 0.0722));
float l = saturate(lum * 3.4);
float3 deep = float3(0.55, 0.16, 0.28);
float3 mid = float3(0.92, 0.48, 0.62);
float3 pale = float3(1.06, 0.88, 0.93);
float3 pink = lerp(deep, mid, smoothstep(0.0, 0.55, l));
pink = lerp(pink, pale, smoothstep(0.45, 1.0, l));
float stem = saturate((c.r - c.g) * 3.5);
return lerp(pink, float3(0.36, 0.22, 0.18), stem * 0.65);
"""
        base_node = custom_output(mat, -980, -120, [("C", sample, "RGB")], code, F3)
        out = ""
    base = mul(mat, -700, -100, base_node, (out,), tint, ("",))
    boost_c = const(mat, -700, 120, boost)
    col = mul(mat, -480, -40, base, ("",), boost_c, ("",))
    frost = scalar_param(mat, -700, 220, "Frost", 0.0)
    col_f = custom_output(mat, -240, -80, [("C", col, ""), ("Frost", frost, "")], FROST_CODE, F3)
    lib.connect_material_property(col_f, "", unreal.MaterialProperty.MP_BASE_COLOR)
    sub = mul(mat, -60, 120, col_f, ("",), const(mat, -240, 160, 0.30), ("",))
    lib.connect_material_property(sub, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    lib.connect_material_property(const(mat, -480, 260, rough), "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(const(mat, -480, 340, 0.18), "", unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("core foliage material %s built" % name)
    return mat


def make_library_foliage(name, diff_tex, nor_tex, boost=1.04, rough=0.76, spec=0.20):
    """Opaque two-sided foliage material for solid library grass blades / petals,
    sampling a derived CC0 photo texture and carrying per-instance tint and Frost."""
    mat = fresh_material(name, MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    uv = uv_node(mat, -1700, -260, 0, 1.0, 1.0)
    diff = tex_sample(mat, -1250, -300, T(diff_tex))
    wire_any(uv, ("",), diff, "Coordinates")
    nor = tex_sample(mat, -1250, 20, T(nor_tex))
    wire_any(uv, ("",), nor, "Coordinates")
    try:
        nor.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    except Exception:
        pass
    tint = inst_tint(mat, -1500, 240)
    base = mul(mat, -800, -160, diff, ("RGB",), tint, ("",))
    col = mul(mat, -560, -100, base, ("",), const(mat, -800, 80, boost), ("",))
    frost = scalar_param(mat, -800, 700, "Frost", 0.0)
    col_f = custom_output(mat, -320, -120, [("C", col, ""), ("Frost", frost, "")], FROST_CODE, F3)
    lib.connect_material_property(col_f, "", unreal.MaterialProperty.MP_BASE_COLOR)
    sub = mul(mat, -140, 140, col_f, ("",), const(mat, -320, 180, 0.34), ("",))
    lib.connect_material_property(sub, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    lib.connect_material_property(nor, "RGB", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(const(mat, -560, 300, rough), "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(const(mat, -560, 380, spec), "", unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("library foliage material %s built" % name)
    return mat


def make_bark_simple(name, diff_tex, nor_tex, arm_tex=None, gain=1.0):
    mat = fresh_material(name, MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    sample = tex_sample(mat, -900, -160, T(diff_tex))
    base = mul(mat, -600, -80, sample, ("RGB",), const3(mat, -900, 60, gain, gain, gain), ("",))
    lib.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    nrm = tex_sample(mat, -900, 220, T(nor_tex))
    try:
        nrm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    except Exception:
        pass
    lib.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    if arm_tex:
        arm = tex_sample(mat, -900, 440, T(arm_tex))
        try:
            arm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        except Exception:
            pass
        rough_code = "return saturate(A.g);"
        r = custom_output(mat, -520, 420, [("A", arm, "RGB")], rough_code, F1)
        lib.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    else:
        lib.connect_material_property(const(mat, -600, 220, 0.90), "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(const(mat, -600, 320, 0.18), "", unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("bark material %s built" % name)
    return mat


def make_ph_foliage(name, mid):
    diff_name = mid + "_diff_2k"
    alpha_name = mid + "_alpha_2k"
    nor_name = mid + "_nor_2k"
    arm_name = mid + "_arm_2k"
    mat = fresh_material(name, MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("opacity_mask_clip_value", 0.36)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    uv = uv_node(mat, -1700, -260, 0, 1.0, 1.0)
    diff = tex_sample(mat, -1250, -300, T(diff_name))
    wire_any(uv, ("",), diff, "Coordinates")
    alpha = tex_sample(mat, -1250, 20, T(alpha_name))
    wire_any(uv, ("",), alpha, "Coordinates")
    try:
        alpha.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    except Exception:
        pass
    nor = tex_sample(mat, -1250, 280, T(nor_name))
    wire_any(uv, ("",), nor, "Coordinates")
    arm = tex_sample(mat, -1250, 540, T(arm_name))
    wire_any(uv, ("",), arm, "Coordinates")
    try:
        arm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    except Exception:
        pass
    tint = inst_tint(mat, -1500, 700)
    base = mul(mat, -800, -160, diff, ("RGB",), tint, ("",))
    col = mul(mat, -560, -100, base, ("",), const(mat, -800, 80, 1.18), ("",))
    frost = scalar_param(mat, -800, 700, "Frost", 0.0)
    col_f = custom_output(mat, -320, -120, [("C", col, ""), ("Frost", frost, "")], FROST_CODE, F3)
    lib.connect_material_property(col_f, "", unreal.MaterialProperty.MP_BASE_COLOR)
    sub = mul(mat, -140, 140, col_f, ("",), const(mat, -320, 180, 0.38), ("",))
    lib.connect_material_property(sub, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    # alpha PNGs are single-channel or RGB cutouts -> use R channel as mask.
    mask_code = "return saturate(A.r * 1.08);"
    mask = custom_output(mat, -800, 180, [("A", alpha, "RGB")], mask_code, F1)
    lib.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    try:
        nor.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    except Exception:
        pass
    lib.connect_material_property(nor, "RGB", unreal.MaterialProperty.MP_NORMAL)
    rcode = "return clamp(A.g * 1.0, 0.25, 1.0);"
    rgh = custom_output(mat, -800, 500, [("A", arm, "RGB")], rcode, F1)
    lib.connect_material_property(rgh, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(const(mat, -560, 380, 0.24), "", unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("ph foliage material %s built" % name)
    return mat


# ---------------------------------------------------------------------------
# Mesh imports
# ---------------------------------------------------------------------------
def import_target_glb(source_path, target_name, slot_map, temp_name=None):
    """Import one glb/gltf and move its static mesh to MESH_DIR/target_name."""
    staging = MESH_DIR + "/_tmp_" + (temp_name or target_name)
    if editor.does_directory_exist(staging):
        editor.delete_directory(staging)
    import_file(source_path.resolve(), staging)
    meshes = static_mesh_paths(staging)
    if not meshes:
        raise RuntimeError("Import produced no static mesh: " + str(source_path))
    # pick the first mesh if multiple
    src_asset = meshes[0]
    target = MESH_DIR + "/" + target_name
    if editor.does_asset_exist(target):
        editor.delete_asset(target)
    if not editor.rename_asset(src_asset, target):
        raise RuntimeError("Rename failed %s -> %s" % (src_asset, target))
    mesh = unreal.load_asset(target)
    static_mats = list(mesh.get_editor_property("static_materials"))
    assigned = []
    for idx, sm in enumerate(static_mats):
        slot = str(sm.material_slot_name).lower()
        chosen = None
        for key in sorted(slot_map, key=len, reverse=True):
            if key in slot:
                chosen = slot_map[key]
                break
        if chosen is None:
            chosen = list(slot_map.values())[-1] if len(slot_map) == 1 else list(slot_map.values())[0]
        mesh.set_material(idx, chosen)
        assigned.append("%s->%s" % (slot, chosen.get_name()))
    if target_name.startswith(("SM_Nat_Broadleaf", "SM_Nat_Blossom", "SM_Nat_Conifer")):
        try:
            lods = set_mesh_lods(mesh, [(1.0, 1.0), (0.55, 0.18), (0.28, 0.05)], static)
            log("tree LOD verts %s: %s" % (target_name, lods))
        except Exception as exc:
            log("tree LOD skipped %s: %s" % (target_name, exc))
    elif target_name.startswith(("SM_Nat_Grass", "SM_Nat_Flower")):
        try:
            lods = set_mesh_lods(mesh, [(1.0, 1.0), (0.52, 0.22), (0.24, 0.08)], static)
            log("tuft LOD verts %s: %s" % (target_name, lods))
        except Exception as exc:
            log("tuft LOD skipped %s: %s" % (target_name, exc))
    editor.save_loaded_asset(mesh, False)
    if editor.does_directory_exist(staging):
        editor.delete_directory(staging)
    bb = mesh.get_bounding_box()
    ext = bb.max - bb.min
    log("mesh %s slots=[%s] size_cm=(%.0f,%.0f,%.0f) minZ=%.1f" % (target_name, ", ".join(assigned), ext.x, ext.y, ext.z, bb.min.z))
    return mesh


def build_materials():
    make_terrain()
    make_asphalt()
    make_road_paint()
    make_road_detail()
    make_rock()
    make_water()
    make_sky()
    mats = {}
    mats["bark_broadleaf"] = make_bark_simple("M_NatBark_Broadleaf", "island_tree_01_branches_diff_2k", "island_tree_01_branches_nor_dx_2k", "island_tree_01_branches_arm_2k", gain=0.86)
    mats["bark_conifer"] = make_bark_simple("M_NatBark_Conifer", "fir_tree_01_bark_diff_2k", "fir_tree_01_bark_nor_dx_2k", None, gain=0.82)
    mats["bark_blossom"] = make_bark_simple("M_NatBark_Blossom", "sakura_bark_diffuse_2k", "sakura_bark_nor_dx_2k", "sakura_bark_arm_2k", gain=0.78)
    mats["leaf_broadleaf_a"] = make_card_foliage("M_NatLeaf_Broadleaf_A", "T_Nat_Broadleaf_A", boost=1.18)
    mats["leaf_broadleaf_b"] = make_card_foliage("M_NatLeaf_Broadleaf_B", "T_Nat_Broadleaf_B", boost=1.18)
    mats["leaf_conifer_a"] = make_card_foliage("M_NatLeaf_Conifer_A", "T_Nat_Conifer_A", boost=1.22, rough=0.66)
    mats["leaf_conifer_b"] = make_card_foliage("M_NatLeaf_Conifer_B", "T_Nat_Conifer_B", boost=1.18, rough=0.66)
    mats["leaf_blossom"] = make_card_foliage("M_NatLeaf_Blossom", "T_Nat_Blossom_A", boost=1.04, rough=0.60, blossom=True)
    mats["leaf_maple"] = make_card_foliage("M_NatLeaf_Maple", "T_Nat_Maple_A", boost=1.10, rough=0.62)
    mats["core_broadleaf_a"] = make_core_foliage("M_NatCore_Broadleaf_A", "T_Nat_Broadleaf_A", boost=0.92)
    mats["core_broadleaf_b"] = make_core_foliage("M_NatCore_Broadleaf_B", "T_Nat_Broadleaf_B", boost=0.92)
    mats["core_blossom"] = make_core_foliage("M_NatCore_Blossom", "T_Nat_Blossom_A", boost=0.98, blossom=True)
    mats["core_conifer_a"] = make_core_foliage("M_NatCore_Conifer_A", "T_Nat_Conifer_A", boost=0.96, rough=0.74)
    mats["core_conifer_b"] = make_core_foliage("M_NatCore_Conifer_B", "T_Nat_Conifer_B", boost=0.94, rough=0.74)
    mats["core_maple"] = make_core_foliage("M_NatCore_Maple", "T_Nat_Maple_A", boost=0.98, rough=0.66)
    mats["library_grass"] = make_library_foliage("M_NatLibraryGrass", "T_Nat_GrassBlade", "T_Nat_GrassBladeN",
                                                 boost=1.18, rough=0.74, spec=0.20)
    mats["library_petal"] = make_library_foliage("M_NatLibraryPetal", "T_Nat_Petal", "T_Nat_PetalN",
                                                 boost=1.06, rough=0.58, spec=0.24)
    for mid, key in (("shrub_02", "shrub_02"), ("fern_02", "fern_02"), ("grass_medium_01", "grass_medium_01"),
                     ("grass_medium_02", "grass_medium_02"), ("flower_gazania", "flower_gazania"),
                     ("flower_ursinia", "flower_ursinia"), ("cheiridopsis_succulent", "cactus"),
                     ("periwinkle_plant", "periwinkle"), ("shrub_03", "shrub_03")):
        mats[key] = make_ph_foliage("M_NatFoliage_" + key, mid)
    mats["rock"] = unreal.load_asset("/Game/World/Materials/M_ApexRock")
    editor.save_directory(MAT_DIR, only_if_is_dirty=True)
    return mats


def build_meshes(mats):
    fol = "SourceArt/Foliage"
    ext_lib = Path(unreal.Paths.project_dir()) / "SourceArt" / "ExternalIntegrated" / "Library"
    # Trees and grass/flower tufts are rebuilt from the user-provided RacingBlenderAssets
    # library modules (see SourceArt/ExternalIntegrated/build_library_vegetation.py).
    # Fallbacks keep the earlier natural / repo-original meshes usable if the library
    # GLBs are ever missing.
    def tree_glb(name, old_name):
        for cand in (ext_lib / (name + ".glb"), NAT / (name + ".glb")):
            if cand.exists():
                return cand
        return FOL / old_name
    tree_specs = [
        ("SM_Nat_Broadleaf_A", tree_glb("SM_Nat_Tree_Broadleaf_A", "SM_FoliageBroadleaf.glb"),
         {"bark": mats["bark_broadleaf"], "core": mats["core_broadleaf_a"], "foliage": mats["leaf_broadleaf_a"]}),
        ("SM_Nat_Broadleaf_B", tree_glb("SM_Nat_Tree_Broadleaf_B", "SM_FoliageBroadleaf.glb"),
         {"bark": mats["bark_broadleaf"], "core": mats["core_maple"], "foliage": mats["leaf_maple"]}),
        ("SM_Nat_Blossom_A", tree_glb("SM_Nat_Tree_Blossom_A", "SM_FoliageBroadleaf.glb"),
         {"bark": mats["bark_blossom"], "core": mats["core_blossom"], "foliage": mats["leaf_blossom"]}),
        ("SM_Nat_Blossom_B", tree_glb("SM_Nat_Tree_Blossom_B", "SM_FoliageBroadleaf.glb"),
         {"bark": mats["bark_blossom"], "core": mats["core_blossom"], "foliage": mats["leaf_blossom"]}),
        ("SM_Nat_Conifer_A", tree_glb("SM_Nat_Tree_Conifer_A", "SM_FoliageConifer.glb"),
         {"bark": mats["bark_conifer"], "core": mats["core_conifer_a"], "foliage": mats["leaf_conifer_a"]}),
        ("SM_Nat_Conifer_B", tree_glb("SM_Nat_Tree_Conifer_B", "SM_FoliageConifer.glb"),
         {"bark": mats["bark_conifer"], "core": mats["core_conifer_b"], "foliage": mats["leaf_conifer_b"]}),
    ]
    for name, glb, slots in tree_specs:
        import_target_glb(glb, name, slots, temp_name=name + "_src")
    veg = NAT / "Vegetation"
    model_specs = [
        ("SM_Nat_Shrub_A", "shrub_02", {"shrub_02": mats["shrub_02"]}),
        ("SM_Nat_Fern", "fern_02", {"fern_02": mats["fern_02"]}),
        ("SM_Nat_Grass_A", "grass_medium_01", {"grass": mats["library_grass"], "grass_medium_01": mats["grass_medium_01"]}),
        ("SM_Nat_Grass_B", "grass_medium_02", {"grass": mats["library_grass"], "grass_medium_02": mats["grass_medium_02"]}),
        ("SM_Nat_Flower_A", "flower_gazania", {"petals": mats["library_petal"], "grass": mats["library_grass"], "flower_gazania": mats["flower_gazania"]}),
        ("SM_Nat_Flower_B", "flower_ursinia", {"petals": mats["library_petal"], "grass": mats["library_grass"], "flower_ursinia": mats["flower_ursinia"]}),
        ("SM_Nat_Cactus", "cheiridopsis_succulent", {"flower": mats["cactus"], "succulent": mats["cactus"]}),
        ("SM_Nat_Rock_A", "boulder_01", {"boulder_01": mats["rock"]}),
        ("SM_Nat_Rock_B", "rock_07", {"rock_07": mats["rock"]}),
    ]
    for name, mid, slots in model_specs:
        lib_glb = ext_lib / (name + ".glb")
        gltf = lib_glb if lib_glb.exists() else (veg / mid / (mid + "_unit.gltf"))
        if not gltf.exists():
            raise RuntimeError("Missing pruned gltf: " + str(gltf))
        import_target_glb(gltf, name, slots, temp_name=name + "_src")
    editor.save_directory(MESH_DIR, only_if_is_dirty=True)


# ---------------------------------------------------------------------------
# Allow the regional importer to reuse the shader helpers without rebuilding the full library.
if __name__ != "build_natural_assets":
    importer = os.environ.get("APEX_NAT_IMPORTER")  # optional: textures | materials | meshes
    if importer in (None, "textures"):
        import_textures()
    materials = build_materials()
    if not ONLY_MATS and importer in (None, "meshes"):
        build_meshes(materials)
    editor.save_directory("/Game/World/Natural", only_if_is_dirty=True)
    log("DONE")
