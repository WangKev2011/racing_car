"""Stage all 28 micro-props from SourceArt/MicroProps as UE assets.

Reads the verified kit manifest (source kit is never modified), builds one
instanced-static-mesh compatible PBR material per referenced manifest material
(vertex-color weathering multiplier + manifest roughness/metallic/emissive),
imports all 28 GLBs into /Game/World/MicroProps/Meshes with 3 LODs, imports the
two original sign/map textures (sRGB, clamp U/V) and binds them to slot 1
(Micro_SignBlank) of Sm_Micro_ShrineSign / SM_Micro_RouteMapBoard through a
textured master material and two distinct material instances.

Run from the repository root:
  UnrealEditor-Cmd.exe Unreal/ApexInfinite/ApexInfinite.uproject
    -ExecutePythonScript=Unreal/ApexInfinite/Content/Python/build_microprops_assets.py
    -unattended -nullrhi -nosound -NoSplash -NoP4
"""
from pathlib import Path
import json
import unreal

from apex_import import import_single_mesh, set_mesh_lods
from apex_material import fresh_material, wire_any

ROOT = "/Game/World/MicroProps"
MAT_DIR = ROOT + "/Materials"
MESH_DIR = ROOT + "/Meshes"
TEX_DIR = ROOT + "/Textures"
PROJECT = Path(unreal.Paths.project_dir()).resolve()
SOURCE = PROJECT / "SourceArt" / "MicroProps"
SIGN_TEXTURE_DIR = SOURCE / "SignTextures"
MANIFEST = json.loads((SOURCE / "manifest.json").read_text(encoding="utf-8"))
ALL_PROPS = sorted(MANIFEST["props"].keys())
# mesh -> (texture asset/file, material instance name, roughness, slot index)
SIGN_BINDINGS = {
    "SM_Micro_ShrineSign": ("T_Micro_ShrineSign", "MI_Micro_ShrineSign", 0.74, 1),
    "SM_Micro_RouteMapBoard": ("T_Micro_RouteMapBoard", "MI_Micro_RouteMapBoard", 0.52, 1),
}
lib = unreal.MaterialEditingLibrary
editor = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
static = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)


def log(msg):
    unreal.log("APEX_MICROPROP " + str(msg))


def const3(mat, x, y, rgb):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    node.set_editor_property("constant", unreal.LinearColor(float(rgb[0]), float(rgb[1]), float(rgb[2]), 1.0))
    return node


def const(mat, x, y, value):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
    node.set_editor_property("r", float(value))
    return node


def sparam(mat, x, y, name, value):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", float(value))
    return node


def tex_param(mat, x, y, name, texture):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("texture", texture)
    node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    return node


def connect_prop(node, mat, prop):
    for out in ("RGB", "", "RGBA"):
        if lib.connect_material_property(node, out, prop):
            return
    raise RuntimeError("connect failed %s -> %s" % (node.get_name(), prop))


def import_sign_textures():
    tasks = []
    for _mesh, (tex_name, _mi, _rough, _slot) in SIGN_BINDINGS.items():
        path = (SIGN_TEXTURE_DIR / (tex_name + ".png")).resolve()
        if not path.exists():
            raise RuntimeError("Missing sign texture: " + str(path))
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(path))
        task.set_editor_property("destination_path", TEX_DIR)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)
    tools.import_asset_tasks(tasks)
    textures = {}
    for _mesh, (tex_name, _mi, _rough, _slot) in SIGN_BINDINGS.items():
        tex = unreal.load_asset(TEX_DIR + "/" + tex_name)
        if not isinstance(tex, unreal.Texture2D):
            raise RuntimeError("Sign texture import failed: " + tex_name)
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        editor.save_loaded_asset(tex)
        textures[tex_name] = tex
        log("texture %s %dx%d sRGB clamp" % (tex_name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
    return textures


def build_materials():
    needed = []
    for name in ALL_PROPS:
        for slot in MANIFEST["props"][name]["materials"]:
            if slot not in needed:
                needed.append(slot)
    materials = {}
    for slot in needed:
        info = MANIFEST["materials"][slot]
        asset_name = "M_" + slot
        mat = fresh_material(asset_name, MAT_DIR)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
        mat.set_editor_property("used_with_instanced_static_meshes", True)
        mat.set_editor_property("two_sided", bool(info.get("double_sided", False)))

        base = const3(mat, -900, -140, info["base_color_linear"])
        vc = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, 60)
        grime = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -560, -60)
        wire_any(base, ("RGB", ""), grime, "A")
        wire_any(vc, ("RGB", ""), grime, "B")
        connect_prop(grime, mat, unreal.MaterialProperty.MP_BASE_COLOR)

        rough = float(info.get("roughness", 0.8))
        connect_prop(const(mat, -560, 140, rough), mat, unreal.MaterialProperty.MP_ROUGHNESS)
        connect_prop(const(mat, -560, 240, 0.45 if rough < 0.4 else 0.28), mat, unreal.MaterialProperty.MP_SPECULAR)
        connect_prop(const(mat, -560, 340, float(info.get("metallic", 0.0))), mat, unreal.MaterialProperty.MP_METALLIC)

        emission = info.get("emission")
        strength = float(info.get("emission_strength", 0.0))
        if emission and strength > 0.0:
            em = const3(mat, -900, 460, emission)
            gain = const(mat, -900, 640, strength)
            em_mul = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -560, 520)
            wire_any(em, ("RGB", ""), em_mul, "A")
            wire_any(gain, ("",), em_mul, "B")
            connect_prop(em_mul, mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)

        editor.save_loaded_asset(mat)
        materials[slot.lower()] = mat
        log("material %s -> %s (rough=%.2f metallic=%.2f emissive=%s two_sided=%s)" % (
            slot, mat.get_name(), rough, float(info.get("metallic", 0.0)),
            bool(emission and strength > 0.0), bool(info.get("double_sided", False))))
    return materials


def build_sign_board_material(textures):
    """Textured master for the two original legible sign/map boards."""
    mat = fresh_material("M_Micro_SignBoard", MAT_DIR)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("two_sided", True)
    default_tex = textures[SIGN_BINDINGS["SM_Micro_ShrineSign"][0]]
    tex = tex_param(mat, -900, -160, "SignTexture", default_tex)
    vc = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, 100)
    grime = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -560, -40)
    wire_any(tex, ("RGB", ""), grime, "A")
    wire_any(vc, ("RGB", ""), grime, "B")
    connect_prop(grime, mat, unreal.MaterialProperty.MP_BASE_COLOR)
    connect_prop(sparam(mat, -560, 180, "Roughness", 0.68), mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect_prop(const(mat, -560, 280, 0.32), mat, unreal.MaterialProperty.MP_SPECULAR)
    connect_prop(const(mat, -560, 380, 0.0), mat, unreal.MaterialProperty.MP_METALLIC)
    editor.save_loaded_asset(mat)
    log("material M_Micro_SignBoard built (texture param SignTexture + vertex grime)")
    return mat


def build_sign_instances(master, textures):
    instances = {}
    for mesh_name, (tex_name, mi_name, rough, _slot) in SIGN_BINDINGS.items():
        path = MAT_DIR + "/" + mi_name
        if editor.does_asset_exist(path):
            if not editor.delete_asset(path):
                raise RuntimeError("Could not replace " + path)
        mi = tools.create_asset(mi_name, MAT_DIR, unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
        if not mi:
            raise RuntimeError("Could not create " + mi_name)
        lib.set_material_instance_parent(mi, master)
        lib.set_material_instance_texture_parameter_value(mi, "SignTexture", textures[tex_name])
        lib.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
        editor.save_loaded_asset(mi)
        instances[mesh_name] = mi
        log("instance %s -> %s texture=%s roughness=%.2f" % (mi_name, master.get_name(), tex_name, rough))
    return instances


def import_prop(name, materials, sign_instances):
    glb = (SOURCE / (name + ".glb")).resolve()
    if not glb.exists():
        raise RuntimeError("Missing micro-prop source GLB: " + str(glb))
    staging = MESH_DIR + "/_tmp_" + name
    if editor.does_directory_exist(staging):
        editor.delete_directory(staging)
    mesh = import_single_mesh(glb, staging)
    target = MESH_DIR + "/" + name
    if editor.does_asset_exist(target):
        if not editor.delete_asset(target):
            raise RuntimeError("Could not replace " + target)
    if not editor.rename_asset(mesh.get_path_name(), target):
        raise RuntimeError("Failed to move micro-prop mesh to " + target)
    mesh = unreal.load_asset(target)
    assigned = []
    override = sign_instances.get(name)
    override_slot = SIGN_BINDINGS[name][3] if name in SIGN_BINDINGS else -1
    for idx, slot in enumerate(mesh.static_materials):
        key = str(slot.material_slot_name).lower()
        mat = None
        if idx == override_slot and override is not None:
            mat = override
        else:
            mat = materials.get(key)
            if mat is None:
                for token in sorted(materials, key=len, reverse=True):
                    if token in key:
                        mat = materials[token]
                        break
        if mat is None:
            raise RuntimeError("Unmapped micro-prop slot on %s: %s" % (name, key))
        mesh.set_material(idx, mat)
        assigned.append("%d:%s->%s" % (idx, key, mat.get_name()))
    vertices = []
    try:
        vertices = set_mesh_lods(mesh, [(1.0, 1.0), (0.55, 0.16), (0.28, 0.05)], static)
    except Exception as exc:
        log("LOD generation skipped for %s: %s" % (name, exc))
    editor.save_loaded_asset(mesh)
    if editor.does_directory_exist(staging):
        editor.delete_directory(staging)
    bb = mesh.get_bounding_box()
    tris = mesh.get_num_triangles(0) if hasattr(mesh, "get_num_triangles") else -1
    log("mesh %s tris=%s LOD_verts=%s bounds min=(%.1f,%.1f,%.1f) max=(%.1f,%.1f,%.1f) slots=[%s]" % (
        mesh.get_path_name(), tris, vertices, bb.min.x, bb.min.y, bb.min.z,
        bb.max.x, bb.max.y, bb.max.z, ", ".join(assigned)))


log("start props=%d" % len(ALL_PROPS))
textures = import_sign_textures()
materials = build_materials()
sign_master = build_sign_board_material(textures)
sign_instances = build_sign_instances(sign_master, textures)
for prop_name in ALL_PROPS:
    import_prop(prop_name, materials, sign_instances)
editor.save_directory(ROOT, only_if_is_dirty=True)
log("DONE")
