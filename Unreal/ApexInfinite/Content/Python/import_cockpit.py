"""Import the original cockpit inserts and build the live instrument display."""
from pathlib import Path
import unreal
from apex_import import import_file, static_mesh_paths
from apex_material import fresh_material

root = Path(unreal.Paths.project_dir()).resolve()
folder = "/Game/Cars/Cockpit"
editor = unreal.EditorAssetLibrary
if not all(editor.does_asset_exist(folder + "/" + name) for name in ("CabinDash", "RoadWheel", "TrackWheel")):
    import_file(root / "SourceArt/Models/cockpit.glb", folder)
for name in ("CabinDash", "RoadWheel", "TrackWheel"):
    dest = folder + "/" + name
    paths = [p.split(".")[0] for p in static_mesh_paths(folder)
             if p.split(".")[0].rsplit("/",1)[-1] == name]
    if not paths:
        raise RuntimeError("Missing cockpit part " + name)
    if not editor.does_asset_exist(dest) and not editor.rename_asset(paths[0], dest):
        raise RuntimeError("Cannot promote " + name)
    mesh = unreal.load_asset(dest)
    unreal.log(f"CABIN {name} {mesh.get_bounding_box()}")
    editor.save_loaded_asset(mesh)

lib = unreal.MaterialEditingLibrary
mat = fresh_material("M_Instrument", folder)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)
tex = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -500, 0)
tex.set_editor_property("parameter_name", "Screen")
tex.set_editor_property("texture", unreal.load_asset("/InterchangeAssets/gltf/Textures/T_White_srgb"))
tex.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
strength = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -500, 190)
strength.set_editor_property("parameter_name", "Light")
strength.set_editor_property("default_value", 2.8)
mul = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 0)
assert lib.connect_material_expressions(tex, "RGB", mul, "A")
assert lib.connect_material_expressions(strength, "", mul, "B")
assert lib.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
editor.save_loaded_asset(mat)
editor.save_directory(folder, only_if_is_dirty=True)
unreal.log("CABIN_IMPORT_DONE")
