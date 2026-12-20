"""Import centered rigid parts exported by node scripts/export-ue.mjs --rigged."""
from pathlib import Path
import unreal

tools = unreal.AssetToolsHelpers.get_asset_tools()
source = Path(unreal.Paths.project_dir()).resolve() / "SourceArt" / "Rig"
for car in ("aventador", "huayra", "veyron"):
    task = unreal.AssetImportTask()
    task.filename = str(source / (car + "_rig.glb"))
    task.destination_path = "/Game/Cars/Rig/" + car
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    assets = unreal.EditorAssetLibrary.list_assets(task.destination_path)
    meshes = [p for p in assets if unreal.EditorAssetLibrary.find_asset_data(p).asset_class_path.asset_name == "StaticMesh"]
    unreal.log("APEX_RIG_MESHES " + repr(meshes))
    expected = {"Body", "Wing", "Steering", "Needle", "Flame0", "Flame1"}
    expected.update(kind + axle + side for kind in ("Caliper", "Wheel") for axle in ("Front", "Rear") for side in ("Left", "Right"))
    if car != "aventador":
        expected.update(("Flame2", "Flame3"))
    by_name = {p.split(".")[-1]: p for p in meshes}
    if set(by_name) != expected:
        raise RuntimeError("Unexpected mesh layout " + repr(meshes))
    for name, asset in by_name.items():
        dest = task.destination_path + "/" + name
        if asset.split(".")[0] != dest and not unreal.EditorAssetLibrary.rename_asset(asset, dest):
            raise RuntimeError("Could not move " + asset)
unreal.EditorAssetLibrary.save_directory("/Game/Cars/Rig", only_if_is_dirty=True)
