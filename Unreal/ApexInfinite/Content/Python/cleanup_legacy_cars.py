"""Remove the six previous UE vehicle assets and update the standalone Garage map.

Source archives under SourceArt stay untouched; only imported /Game/Cars content for
the removed vehicles is deleted so no old car can be loaded through any normal entry.
Run after import_replacement_cars.py so the Garage map can point at the new Divo.
"""
import unreal

editor = unreal.EditorAssetLibrary
OLD_IDS = ("aventador", "huayra", "veyron", "ridgeline", "widebody", "gt3")

def is_retired_car_mesh(mesh_path, label):
    # Match asset boundaries. "aventadorroadster" and "amggt3" are current IDs.
    path = mesh_path.split(".")[0].lower()
    if not path:
        return label.lower() in ("aventador", "aventador svj", "lamborghini aventador svj")
    return any(path.startswith(("/game/cars/" + old + "/", "/game/cars/rig/" + old + "/"))
               or path == "/game/cars/blender/sm_" + old + "_shell" for old in OLD_IDS)


for car in OLD_IDS:
    for folder in ("/Game/Cars/" + car, "/Game/Cars/Rig/" + car):
        if editor.does_directory_exist(folder):
            if not editor.delete_directory(folder):
                raise RuntimeError("Could not delete legacy vehicle folder " + folder)
    shell = "/Game/Cars/Blender/SM_" + car + "_shell"
    if editor.does_asset_exist(shell):
        if not editor.delete_asset(shell):
            raise RuntimeError("Could not delete legacy shell " + shell)
    unreal.log("APEX_LEGACY_CAR_DELETED " + car)

# The standalone /Game/Maps/Garage viewer used to hold the Aventador SVJ static mesh.
garage = "/Game/Maps/Garage"
if editor.does_asset_exist(garage):
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.load_level(garage):
        raise RuntimeError("Could not open Garage map")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    replacement = unreal.load_asset("/Game/Cars/divo/SM_divo")
    if not replacement:
        replacement = unreal.load_asset("/Game/Cars/Blender/SM_divo_shell")
    if not replacement:
        raise RuntimeError("Import the Divo before updating the Garage map")
    updated = 0
    for actor in actors.get_all_level_actors():
        if not isinstance(actor, unreal.StaticMeshActor):
            continue
        component = actor.static_mesh_component
        mesh = component.static_mesh if component else None
        mesh_path = mesh.get_path_name().lower() if mesh else ""
        label = actor.get_actor_label()
        if is_retired_car_mesh(mesh_path, label):
            component.set_static_mesh(replacement)
            actor.set_actor_label("Bugatti Divo")
            updated += 1
    if not levels.save_current_level():
        raise RuntimeError("Could not save Garage map")
    unreal.log("APEX_GARAGE_MAP_VIEWER_ACTORS " + str(updated))

editor.save_directory("/Game/Cars", only_if_is_dirty=True)
unreal.log("APEX_LEGACY_CAR_CLEANUP_DONE")
