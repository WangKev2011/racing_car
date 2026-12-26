"""Import the Blender scenery exports with seasonal materials and three screen-size LODs."""
from pathlib import Path
import unreal

from apex_import import import_single_mesh, set_mesh_lods, update_mesh

source = Path(unreal.Paths.project_dir()) / "Intermediate/BlenderScenery"
destination = "/Game/World/Blender"
editor = unreal.EditorAssetLibrary
static = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)
foliage = "/Game/World/Foliage/Materials/M_Foliage"
prop = "/Game/World/Materials/M_ApexProp"
particle = "/Game/World/Ambient/Materials/M_ApexAmbientParticle"
rail = "/Game/World/Materials/M_ApexRail"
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
    "RailPost": [("metal",rail)],
}

for key, slots in specs.items():
    name = "SM_" + key
    staging = destination + "/Import_" + key
    target = destination + "/" + name
    mesh = import_single_mesh((source / (name + ".glb")).resolve(), staging)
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
    mesh = update_mesh(mesh, target, static)
    vertices = set_mesh_lods(mesh, [(1., 1.), (.55, .15), (.28, .045)], static)
    editor.save_loaded_asset(mesh,False)
    if editor.does_directory_exist(staging):
        editor.delete_directory(staging)
    unreal.log(f"BLENDER_SCENERY {key} LOD verts {vertices} bounds {mesh.get_bounding_box()}")
