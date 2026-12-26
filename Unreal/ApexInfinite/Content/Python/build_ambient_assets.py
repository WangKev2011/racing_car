"""Builds the new ambient-scenery meshes and materials under /Game/World/Ambient.

Run from the project root:
  UnrealEditor-Cmd.exe Unreal/ApexInfinite/ApexInfinite.uproject -run=pythonscript ^
    -script=Unreal/ApexInfinite/Content/Python/build_ambient_assets.py -unattended -nullrhi -nosound -NoSplash -NoP4 -stdout

Materials are saved without precompiled shader maps and compile on first load.
"""
from pathlib import Path
import unreal

from apex_import import import_named_mesh, material_slot_names
from apex_material import fresh_material

source = Path(unreal.Paths.project_dir()) / "SourceArt" / "Ambient"
lib = unreal.MaterialEditingLibrary
editor = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("APEX_AMBIENT " + str(msg))


def wire_property_any(src, outs, mat, prop):
    for out in outs:
        if lib.connect_material_property(src, out, prop):
            return out
    raise RuntimeError("connect property failed for any output of %s -> %s" % (src.get_name(), prop))


def make_particle_material(name, dust=False):
    folder = "/Game/World/Ambient/Materials"
    mat = fresh_material(name, folder, replace=True)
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
        mesh = import_named_mesh(source, folder, name, prefer_existing=True)
        log("mesh %s slots=%s bounds=%s" % (folder + "/" + name, material_slot_names(mesh), mesh.get_bounding_box()))
    editor.save_directory("/Game/World/Ambient/Meshes", only_if_is_dirty=True)


make_particle_material("M_ApexAmbientParticle", dust=False)
make_particle_material("M_ApexAmbientDust", dust=True)
editor.save_directory("/Game/World/Ambient/Materials", only_if_is_dirty=True)
import_meshes()
editor.save_directory("/Game/World/Ambient", only_if_is_dirty=True)
log("DONE")
