import os
from pathlib import Path
import unreal

source = Path(os.environ.get("APEX_SOURCE_ART", Path(unreal.Paths.project_dir()) / "SourceArt"))
tools = unreal.AssetToolsHelpers.get_asset_tools()
for car in ("aventador", "huayra", "veyron"):
    folder = "/Game/Cars/" + car
    if unreal.EditorAssetLibrary.does_asset_exist(folder + "/SM_" + car):
        raise RuntimeError("Asset already exists. Use Reimport on " + folder + "/SM_" + car)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str((source / ("SM_" + car + ".glb")).resolve()))
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])
    expected = folder + "/SM_" + car
    paths = unreal.EditorAssetLibrary.list_assets(folder, recursive=True)
    meshes = [p for p in paths if unreal.EditorAssetLibrary.find_asset_data(p).asset_class_path.asset_name == "StaticMesh"]
    if len(meshes) != 1:
        raise RuntimeError("Expected one combined mesh: " + repr(meshes))
    mesh = unreal.load_asset(meshes[0])
    if mesh.get_path_name().split(".")[0] != expected:
        if not unreal.EditorAssetLibrary.rename_asset(meshes[0], expected):
            raise RuntimeError("Mesh rename failed")
    bounds = mesh.get_bounding_box()
    extent = bounds.max - bounds.min
    if extent.x < 400 or extent.y > 300 or extent.z < 90:
        raise RuntimeError("Unexpected vehicle dimensions in centimeters: " + str(extent))
    unreal.log("APEX_IMPORT " + str(mesh.get_path_name()) + " " + str(extent) + " slots=" + str(len(mesh.static_materials)))
unreal.EditorAssetLibrary.save_directory("/Game/Cars", only_if_is_dirty=True)
