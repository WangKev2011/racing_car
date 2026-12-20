"""Builds the new ambient-scenery meshes and materials under /Game/World/Ambient.

Run from the project root:
  UnrealEditor-Cmd.exe Unreal/ApexInfinite/ApexInfinite.uproject -run=pythonscript ^
    -script=Unreal/ApexInfinite/Content/Python/build_ambient_assets.py -unattended -nullrhi -nosound -NoSplash -NoP4 -stdout

Materials are saved without precompiled shader maps and compile on first load.
"""
from pathlib import Path
import unreal

source = Path(unreal.Paths.project_dir()) / "SourceArt" / "Ambient"
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
editor = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("APEX_AMBIENT " + str(msg))


def fresh_asset(name, folder, cls, factory):
    path = folder + "/" + name
    if editor.does_asset_exist(path):
        editor.delete_asset(path)
    asset = tools.create_asset(name, folder, cls, factory)
    if not asset:
        raise RuntimeError("create_asset failed: " + path)
    return asset


def wire_any(src, outs, dst, dst_in):
    for out in outs:
        if lib.connect_material_expressions(src, out, dst, dst_in):
            return out
    raise RuntimeError("connect failed for any output of %s -> %s.%s" % (src.get_name(), dst.get_name(), dst_in))


def wire_property_any(src, outs, mat, prop):
    for out in outs:
        if lib.connect_material_property(src, out, prop):
            return out
    raise RuntimeError("connect property failed for any output of %s -> %s" % (src.get_name(), prop))


def make_particle_material(name, dust=False):
    folder = "/Game/World/Ambient/Materials"
    mat = fresh_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    inst = lib.create_material_expression(mat, unreal.MaterialExpressionPerInstanceCustomData3Vector, -650, -40)
    inst.set_editor_property("data_index", 0)
    inst.set_editor_property("const_default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    wire_property_any(inst, ("", "RGB", "RGBA"), mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if dust:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        opacity = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -650, 180)
        opacity.r = 0.28
        wire_property_any(opacity, ("",), mat, unreal.MaterialProperty.MP_OPACITY)
    return mat


def import_meshes():
    folder = "/Game/World/Ambient/Meshes"
    for name in ("SM_ApexPetal", "SM_ApexLeaf", "SM_ApexBalloon"):
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str((source / (name + ".glb")).resolve()))
        task.set_editor_property("destination_path", folder)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tools.import_asset_tasks([task])
        path = folder + "/" + name
        if not editor.does_asset_exist(path):
            matches = []
            for p in editor.list_assets(folder, recursive=True):
                data = editor.find_asset_data(p)
                if data.asset_class_path.asset_name == "StaticMesh" and p.split("/")[-1].split(".")[0].startswith(name):
                    matches.append(p)
            if not matches:
                raise RuntimeError("Mesh import failed: " + name)
            if matches[0].split(".")[0] != path and not editor.rename_asset(matches[0], path):
                raise RuntimeError("Mesh rename failed: " + matches[0])
        mesh = unreal.load_asset(path)
        slots = []
        try:
            for sm in mesh.static_materials:
                try:
                    slots.append(str(sm.material_slot_name))
                except Exception:
                    slots.append(str(sm.imported_material_slot_name))
        except Exception as exc:
            slots.append("slot-log-failed:%s" % exc)
        log("mesh %s slots=%s bounds=%s" % (path, slots, mesh.get_bounding_box()))
    editor.save_directory("/Game/World/Ambient/Meshes", only_if_is_dirty=True)


make_particle_material("M_ApexAmbientParticle", dust=False)
make_particle_material("M_ApexAmbientDust", dust=True)
editor.save_directory("/Game/World/Ambient/Materials", only_if_is_dirty=True)
import_meshes()
editor.save_directory("/Game/World/Ambient", only_if_is_dirty=True)
log("DONE")
