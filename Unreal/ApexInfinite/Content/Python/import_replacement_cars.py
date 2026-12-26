"""Import the supplied replacement vehicles from prepared UE-ready GLBs.

Run Unreal/ApexInfinite/Tools/prepare_replacement_cars.mjs first; it converts
Unreal/ApexInfinite/SourceArt/Models/vehicles/<id>.glb into Intermediate/ReplacementCars/<id>_rig.glb with
UE-canonical axes (nose +X), wheel meshes centered on their supplied pivots, BodyPaint
and all supplied PBR materials/textures preserved.

This script imports each rig into /Game/Cars/Rig/<id>/<Part>, duplicates the Body mesh
into /Game/Cars/Blender/SM_<id>_shell (3 LODs) and /Game/Cars/<id>/SM_<id>.
Run the replacement material pass (build_car_materials.py) afterwards.
"""
import json
import os
from pathlib import Path
import unreal

from apex_import import import_file, set_mesh_lods, static_mesh_paths

root = Path(unreal.Paths.project_dir()).resolve()
prepared = root / "Intermediate" / "ReplacementCars"
editor = unreal.EditorAssetLibrary
static = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)
ALL_CARS = tuple(json.loads((Path(unreal.Paths.project_dir()).resolve() / "Tools/vehicle_ids.json").read_text(encoding="utf-8")))
CARS = tuple(c for c in os.environ.get("APEX_REPLACEMENT_CARS", "").split(",") if c) or ALL_CARS
if not set(CARS).issubset(ALL_CARS) or len(set(CARS)) != len(CARS):
    raise ValueError("Invalid APEX_REPLACEMENT_CARS selection: " + repr(CARS))
REQUIRED = {"Body", "WheelFrontLeft", "WheelFrontRight", "WheelRearLeft", "WheelRearRight"}

for car in CARS:
    source = prepared / (car + "_rig.glb")
    meta_path = prepared / (car + "_parts.json")
    if not source.exists() or not meta_path.exists():
        raise RuntimeError("Missing prepared replacement vehicle " + str(source) +
                           "; run Tools/prepare_replacement_cars.mjs first")
    meta = json.loads(meta_path.read_text(encoding="utf-8"))
    expected = {part["name"] for part in meta["parts"] if part.get("role", "rig") == "rig"}
    combined_name = "SM_" + car
    if not REQUIRED.issubset(expected):
        raise RuntimeError("Prepared layout for %s is incomplete: %s" % (car, sorted(expected)))

    rig_folder = "/Game/Cars/Rig/" + car
    if editor.does_directory_exist(rig_folder):
        if not editor.delete_directory(rig_folder):
            raise RuntimeError("Could not clear " + rig_folder)
    import_file(source, rig_folder, replace=True)
    staging = rig_folder + "/" + car + "_rig"
    meshes = static_mesh_paths(rig_folder)
    by_name = {}
    for path in meshes:
        clean = path.split(".")[0]
        leaf = clean.rsplit("/", 1)[-1]
        if staging + "/" in clean:
            by_name[leaf] = clean
        elif leaf not in by_name:
            by_name[leaf] = clean
    missing = (expected | {combined_name}) - set(by_name)
    if missing:
        raise RuntimeError("%s import missing meshes %s (got %s)" % (car, sorted(missing), sorted(by_name)))
    if set(by_name) - expected - {combined_name}:
        unreal.log_warning("REPLACEMENT_CAR extra meshes for %s: %s" % (
            car, sorted(set(by_name) - expected - {combined_name})))
    for name in sorted(expected):
        path = by_name[name]
        dest = rig_folder + "/" + name
        if path != dest:
            if editor.does_asset_exist(dest) and not editor.delete_asset(dest):
                raise RuntimeError("Could not replace " + dest)
            if not editor.rename_asset(path, dest):
                raise RuntimeError("Could not move %s -> %s" % (path, dest))
    combined_folder = "/Game/Cars/" + car
    if not editor.does_directory_exist(combined_folder):
        editor.make_directory(combined_folder)
    combined_target = combined_folder + "/" + combined_name
    if editor.does_asset_exist(combined_target):
        if not editor.delete_asset(combined_target):
            raise RuntimeError("Could not replace " + combined_target)
    if not editor.rename_asset(by_name[combined_name], combined_target):
        raise RuntimeError("Could not move combined mesh %s -> %s" % (by_name[combined_name], combined_target))
    combined = unreal.load_asset(combined_target)
    # Drop any duplicate meshes left in the staging subfolder.
    for path in static_mesh_paths(rig_folder):
        if "/" + car + "_rig/" in path:
            editor.delete_asset(path.split(".")[0])

    body_path = rig_folder + "/Body"
    shell_target = "/Game/Cars/Blender/SM_" + car + "_shell"
    if editor.does_asset_exist(shell_target):
        if not editor.delete_asset(shell_target):
            raise RuntimeError("Could not replace " + shell_target)
    shell = editor.duplicate_asset(body_path, shell_target)
    if not shell:
        raise RuntimeError("Could not duplicate shell " + shell_target)
    settings = shell.get_editor_property("nanite_settings")
    settings.enabled = False
    settings.fallback_relative_error = 0.
    shell.set_editor_property("nanite_settings", settings)
    vertices = set_mesh_lods(shell, [(1., 1.), (.60, .20), (.32, .09)], static)
    editor.save_loaded_asset(shell)

    editor.save_loaded_asset(combined)

    bounds = shell.get_bounding_box()
    extent = bounds.max - bounds.min
    if extent.x < 380 or extent.x > 560 or extent.y < 150 or extent.y > 260 or extent.z < 85 or extent.z > 190:
        raise RuntimeError("%s unexpected UE bounds %s" % (car, extent))
    if len(shell.static_materials) < 2:
        raise RuntimeError("%s lost authored material slots" % car)
    unreal.log("REPLACEMENT_CAR %s imported parts=%s LOD verts=%s slots=%d bounds=%.1fx%.1fx%.1f" % (
        car, sorted(expected), vertices, len(shell.static_materials), extent.x, extent.y, extent.z))

editor.save_directory("/Game/Cars", only_if_is_dirty=True)
unreal.log("REPLACEMENT_CAR_IMPORT_DONE")
