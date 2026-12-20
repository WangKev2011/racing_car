"""Import the three close-view shells, retaining the existing UE paint and cockpit materials."""
from pathlib import Path
import unreal

root=Path(unreal.Paths.project_dir()).resolve()
editor=unreal.EditorAssetLibrary
static=unreal.get_default_object(unreal.StaticMeshEditorSubsystem)
for car in ("aventador","huayra","veyron"):
    name="SM_"+car+"_shell"
    target="/Game/Cars/Blender/"+name
    stage="/Game/Cars/Blender/Import_"+car
    original=unreal.load_asset("/Game/Cars/Rig/"+car+"/Body")
    materials={str(slot.material_slot_name).lower():slot.material_interface for slot in original.static_materials}
    task=unreal.AssetImportTask()
    task.filename=str(root/"Intermediate/BlenderCars"/(name+".glb"))
    task.destination_path=stage
    task.automated=task.replace_existing=task.save=True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh,=[obj for obj in task.get_objects() if isinstance(obj,unreal.StaticMesh)]
    for i,slot in enumerate(mesh.static_materials):
        key=str(slot.material_slot_name).lower()
        mesh.set_material(i,materials[key])
    if not any(m and m.get_name().endswith("_body") for m in materials.values()):
        raise RuntimeError("Missing paint material on "+car)
    old=original.get_bounding_box()
    new=mesh.get_bounding_box()
    if (new.min-old.min).length()>2 or (new.max-old.max).length()>2:
        raise RuntimeError(f"Rig alignment mismatch on {car}: {old} vs {new}")
    if editor.does_asset_exist(target):
        existing=unreal.load_asset(target)
        if static.set_lod_from_static_mesh(existing,0,mesh,0,True)!=0:
            raise RuntimeError("Cannot update "+car)
        mesh=existing
    elif not editor.rename_asset(mesh.get_path_name(),target):
        raise RuntimeError("Cannot save "+car)
    # The shell mixes paint and transparent glass. Keep the real close-view mesh
    # on render paths that would otherwise substitute an aggressively reduced fallback.
    settings=original.get_editor_property("nanite_settings")
    settings.enabled=False
    settings.fallback_relative_error=0.
    mesh.set_editor_property("nanite_settings",settings)
    options=unreal.StaticMeshReductionOptions()
    options.auto_compute_lod_screen_size=False
    options.reduction_settings=[unreal.StaticMeshReductionSettings(percent_triangles=p,screen_size=s)
                                for p,s in [(1.,1.),(.60,.20),(.32,.09)]]
    static.set_lods_with_notification(mesh,options,True)
    vertices=[static.get_number_verts(mesh,i) for i in range(static.get_lod_count(mesh))]
    if len(vertices)!=3 or min(vertices)<=0:
        raise RuntimeError(f"{car} invalid LODs: {vertices}")
    editor.save_loaded_asset(mesh,False)
    editor.delete_directory(stage)
    unreal.log(f"BLENDER_CAR {car} LOD verts {vertices}, {len(mesh.static_materials)} material slots")
