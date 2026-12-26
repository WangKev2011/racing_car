"""Builds the detailed parish church asset under /Game/World/Chapel.

Imports the original procedural PBR textures authored by
SourceArt/Chapel/generate_chapel_textures.py and the Blender-built mesh
SourceArt/Chapel/SM_ApexChapel.glb, wires one opaque/masked material per
architectural slot and generates three LODs.

Run from the repository root:
  "%UE_ROOT%\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe" ^
    "Unreal/ApexInfinite/ApexInfinite.uproject" -ExecutePythonScript="Unreal/ApexInfinite/Content/Python/build_chapel_assets.py" ^
    -unattended -nullrhi -nosound -NoSplash -NoP4 -stdout
"""
from pathlib import Path
import os
import unreal

from apex_import import import_file, import_single_mesh, material_slot_names, set_mesh_lods
from apex_material import const, fresh_material, mul, tex_sample

ROOT = "/Game/World/Chapel"
TEX_DIR = ROOT + "/Textures"
MAT_DIR = ROOT + "/Materials"
MESH_DIR = ROOT + "/Meshes"
source = Path(unreal.Paths.project_dir()) / "SourceArt" / "Chapel"
lib = unreal.MaterialEditingLibrary
editor = unreal.EditorAssetLibrary
static = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)


def log(msg):
    unreal.log("APEX_CHAPEL " + str(msg))


def const3(mat, x, y, r, g, b):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    node.constant = unreal.LinearColor(float(r), float(g), float(b), 1.0)
    return node


def connect(src, outs, mat, prop):
    for out in outs:
        if lib.connect_material_property(src, out, prop):
            return
    raise RuntimeError("connect property failed for %s -> %s" % (src.get_name(), prop))


def import_textures():
    specs = [
        ("T_ChapelStone", "T_ChapelStone.png", "color"),
        ("T_ChapelStoneN", "T_ChapelStoneN.png", "normal"),
        ("T_ChapelTrim", "T_ChapelTrim.png", "color"),
        ("T_ChapelTrimN", "T_ChapelTrimN.png", "normal"),
        ("T_ChapelSlate", "T_ChapelSlate.png", "color"),
        ("T_ChapelSlateN", "T_ChapelSlateN.png", "normal"),
        ("T_ChapelTimber", "T_ChapelTimber.png", "color"),
        ("T_ChapelTimberN", "T_ChapelTimberN.png", "normal"),
        ("T_ChapelGlass", "T_ChapelGlass.png", "color"),
        ("T_ChapelGlassE", "T_ChapelGlassE.png", "color"),
        ("T_ChapelGravel", "T_ChapelGravel.png", "color"),
        ("T_ChapelGravelN", "T_ChapelGravelN.png", "normal"),
        ("T_ChapelIvy", "T_ChapelIvy.png", "card"),
    ]
    tasks = []
    for _name, filename, _kind in specs:
        fp = (source / filename).resolve()
        if not fp.exists():
            raise RuntimeError("Missing chapel texture: " + str(fp))
        tasks.append(unreal.AssetImportTask())
        task = tasks[-1]
        task.set_editor_property("filename", str(fp))
        task.set_editor_property("destination_path", TEX_DIR)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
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
            elif kind in ("card", "color"):
                tex.set_editor_property("srgb", True)
            tex.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
            tex.set_editor_property("address_y", unreal.TextureAddress.TA_WRAP)
            if kind == "card":
                tex.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.36))
        except Exception as exc:
            log("texture property skipped for %s: %s" % (name, exc))
        editor.save_loaded_asset(tex)
        textures[name] = tex
        log("texture %s %dx%d kind=%s" % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y(), kind))
    return textures


def make_pbr(name, textures, albedo=None, normal=None, rough=0.85, spec=0.25, metallic=0.0,
             albedo_tint=(1.0, 1.0, 1.0), uv_scale=1.0):
    mat = fresh_material(name, MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    if albedo:
        sample = tex_sample(mat, -900, -160, textures[albedo])
        if uv_scale != 1.0:
            coord = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1180, -160)
            coord.set_editor_property("u_tiling", float(uv_scale))
            coord.set_editor_property("v_tiling", float(uv_scale))
            lib.connect_material_expressions(coord, "", sample, "Coordinates")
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
    editor.save_loaded_asset(mat)
    log("material %s built" % name)
    return mat


def make_glass(textures):
    mat = fresh_material("M_ChapelGlass", MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    sample = tex_sample(mat, -900, -160, textures["T_ChapelGlass"])
    connect(sample, ("RGB",), mat, unreal.MaterialProperty.MP_BASE_COLOR)
    em = tex_sample(mat, -900, 160, textures["T_ChapelGlassE"])
    strength = const(mat, -900, 320, 0.62)
    emissive = mul(mat, -600, 200, em, ("RGB",), strength, ("",))
    connect(emissive, ("",), mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    connect(const(mat, -600, 360, 0.26), ("",), mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect(const(mat, -600, 440, 0.55), ("",), mat, unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("material M_ChapelGlass built")
    return mat


def make_lantern():
    mat = fresh_material("M_ChapelLantern", MAT_DIR)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    col = const3(mat, -600, -80, 1.0, 0.80, 0.46)
    connect(col, ("",), mat, unreal.MaterialProperty.MP_BASE_COLOR)
    em = const3(mat, -600, 120, 1.0, 0.62, 0.24)
    gain = const(mat, -600, 300, 5.5)
    emissive = mul(mat, -360, 180, em, ("",), gain, ("",))
    connect(emissive, ("",), mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    connect(const(mat, -360, 340, 0.4), ("",), mat, unreal.MaterialProperty.MP_ROUGHNESS)
    editor.save_loaded_asset(mat)
    log("material M_ChapelLantern built")
    return mat


def make_ivy(textures):
    mat = fresh_material("M_ChapelIvy", MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("opacity_mask_clip_value", 0.36)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    sample = tex_sample(mat, -900, -180, textures["T_ChapelIvy"])
    tinted = mul(mat, -620, -120, sample, ("RGB",), const3(mat, -900, 60, 1.05, 1.12, 0.92), ("",))
    connect(tinted, ("",), mat, unreal.MaterialProperty.MP_BASE_COLOR)
    sub = mul(mat, -360, 80, tinted, ("",), const(mat, -360, 220, 0.45), ("",))
    connect(sub, ("",), mat, unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    lib.connect_material_property(sample, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    connect(const(mat, -360, 300, 0.6), ("",), mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect(const(mat, -360, 380, 0.3), ("",), mat, unreal.MaterialProperty.MP_SPECULAR)
    editor.save_loaded_asset(mat)
    log("material M_ChapelIvy built")
    return mat


def build_materials(textures):
    mats = {}
    mats["stone"] = make_pbr("M_ChapelStone", textures, albedo="T_ChapelStone", normal="T_ChapelStoneN",
                             rough=0.88, spec=0.26, albedo_tint=(1.10, 1.00, 0.88))
    mats["trim"] = make_pbr("M_ChapelTrim", textures, albedo="T_ChapelTrim", normal="T_ChapelTrimN",
                            rough=0.82, spec=0.28, albedo_tint=(1.07, 1.00, 0.89))
    mats["slate"] = make_pbr("M_ChapelSlate", textures, albedo="T_ChapelSlate", normal="T_ChapelSlateN",
                             rough=0.56, spec=0.36, albedo_tint=(1.0, 1.0, 1.06))
    mats["copper"] = make_pbr("M_ChapelCopper", textures, albedo="T_ChapelSlate", normal="T_ChapelSlateN",
                              rough=0.60, spec=0.34, metallic=0.05, albedo_tint=(0.34, 0.72, 0.64))
    mats["timber"] = make_pbr("M_ChapelTimber", textures, albedo="T_ChapelTimber", normal="T_ChapelTimberN",
                              rough=0.78, spec=0.22, albedo_tint=(1.75, 1.56, 1.34))
    mats["iron"] = make_pbr("M_ChapelIron", textures, albedo=None, normal=None,
                            rough=0.50, spec=0.34, metallic=0.10, albedo_tint=(0.075, 0.08, 0.09))
    mats["gold"] = make_pbr("M_ChapelGold", textures, albedo=None, normal=None,
                            rough=0.36, spec=0.45, metallic=0.08, albedo_tint=(0.95, 0.72, 0.24))
    mats["gravel"] = make_pbr("M_ChapelGravel", textures, albedo="T_ChapelGravel", normal="T_ChapelGravelN",
                              rough=0.92, spec=0.2, albedo_tint=(1.0, 0.98, 0.94))
    mats["shadow"] = make_pbr("M_ChapelShadow", textures, albedo=None, normal=None,
                              rough=0.95, spec=0.08, albedo_tint=(0.012, 0.012, 0.011))
    mats["glass"] = make_glass(textures)
    mats["lantern"] = make_lantern()
    mats["ivy"] = make_ivy(textures)
    return mats


def import_mesh(materials):
    glb_path = (source / "SM_ApexChapel.glb").resolve()
    if not glb_path.exists():
        raise RuntimeError("Missing chapel mesh: " + str(glb_path))
    staging = MESH_DIR + "/_tmp_chapel"
    if editor.does_directory_exist(staging):
        editor.delete_directory(staging)
    mesh = import_single_mesh(glb_path, staging)
    target = MESH_DIR + "/SM_ApexChapel"
    if editor.does_asset_exist(target):
        editor.delete_asset(target)
    if not editor.rename_asset(mesh.get_path_name(), target):
        raise RuntimeError("Failed to move chapel mesh to " + target)
    mesh = unreal.load_asset(target)
    static_mats = list(mesh.get_editor_property("static_materials"))
    assigned = []
    for idx, sm in enumerate(static_mats):
        slot = str(sm.material_slot_name).lower()
        key = None
        for token in materials:
            if token in slot:
                key = token
                break
        if key is None:
            raise RuntimeError("Unmapped chapel slot: " + slot)
        mesh.set_material(idx, materials[key])
        assigned.append("%d:%s->%s" % (idx, slot, materials[key].get_name()))
    vertices = []
    try:
        vertices = set_mesh_lods(mesh, [(1.0, 1.0), (0.5, 0.14), (0.25, 0.04)], static)
    except Exception as exc:
        log("LOD generation skipped: %s" % exc)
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
if not os.environ.get("APEX_CHAPEL_MATERIALS_ONLY"):
    import_mesh(materials)
editor.save_directory(ROOT, only_if_is_dirty=True)
log("DONE")
