"""Import the Blender scenery exports with seasonal materials and three screen-size LODs."""
from pathlib import Path
import unreal

source = Path(unreal.Paths.project_dir()) / "Intermediate/BlenderScenery"
destination = "/Game/World/Blender"
editor = unreal.EditorAssetLibrary
static = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)
foliage = "/Game/World/Foliage/Materials/M_Foliage"
prop = "/Game/World/Materials/M_ApexProp"
particle = "/Game/World/Ambient/Materials/M_ApexAmbientParticle"
specs = {
    "FoliageBroadleaf": [("bark",foliage+"Bark"),("foliage",foliage+"Broadleaf")],
    "FoliageConifer": [("bark",foliage+"Bark"),("foliage",foliage+"Conifer")],
    "FoliageGrass": [("foliage",foliage+"Grass")],
    "FoliageBush": [("bark",foliage+"Bark"),("foliage",foliage+"Broadleaf")],
    "ApexFlower": [("stem",prop+"Fixed"),("bloom",prop)],
    "ApexRock": [("rock",prop)],
    "ApexCactus": [("cactus",prop)],
    "ApexBalloon": [(k,prop+"Fixed") for k in ("banda","bandb","basket")],
    "ApexPetal": [("petal",particle)],
    "ApexLeaf": [("leaf",particle)],
    "RoadsideBeam": [("metal",prop)],
}

for key, slots in specs.items():
    name = "SM_" + key
    staging = destination + "/Import_" + key
    target = destination + "/" + name
    task = unreal.AssetImportTask()
    task.filename = str((source/(name+".glb")).resolve())
    task.destination_path = staging
    task.automated = task.save = task.replace_existing = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    meshes = [obj for obj in task.get_objects() if isinstance(obj, unreal.StaticMesh)]
    if len(meshes) != 1:
        raise RuntimeError(f"{key} import produced {len(meshes)} meshes")
    mesh = meshes[0]
    if len(mesh.static_materials) != len(slots):
        raise RuntimeError(f"Unexpected slots on {key}")
    for i,(token,path) in enumerate(slots):
        slot = str(mesh.static_materials[i].material_slot_name).lower()
        if token not in slot:
            raise RuntimeError(f"{key} slot {i} expected {token}, got {slot}")
        material = unreal.load_asset(path)
        if not material:
            raise RuntimeError(path)
        mesh.set_material(i,material)
    if editor.does_asset_exist(target):
        previous = unreal.load_asset(target)
        if static.set_lod_from_static_mesh(previous,0,mesh,0,True) != 0:
            raise RuntimeError("Cannot refresh "+target)
        mesh = previous
    elif not editor.rename_asset(mesh.get_path_name(),target):
        raise RuntimeError("Cannot save "+target)
    options = unreal.StaticMeshReductionOptions()
    options.auto_compute_lod_screen_size = False
    options.reduction_settings = [unreal.StaticMeshReductionSettings(percent_triangles=p,screen_size=s)
                                  for p,s in [(1.,1.),(.55,.15),(.28,.045)]]
    static.set_lods_with_notification(mesh,options,True)
    vertices = [static.get_number_verts(mesh,i) for i in range(static.get_lod_count(mesh))]
    if len(vertices)!=3 or min(vertices)<=0:
        raise RuntimeError(f"{key} invalid LODs {vertices}")
    editor.save_loaded_asset(mesh,False)
    if editor.does_directory_exist(staging):
        editor.delete_directory(staging)
    unreal.log(f"BLENDER_SCENERY {key} LOD verts {vertices} bounds {mesh.get_bounding_box()}")
