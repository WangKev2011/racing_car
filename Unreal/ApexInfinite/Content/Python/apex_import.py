"""Unreal editor import and static mesh operations shared by the art builders."""
import unreal


def import_task(filename, folder, *, replace=True):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(filename))
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", replace)
    task.set_editor_property("save", True)
    return task


def import_file(filename, folder, *, replace=True):
    task = import_task(filename, folder, replace=replace)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return task


def static_mesh_paths(folder):
    editor = unreal.EditorAssetLibrary
    return [path for path in editor.list_assets(folder, recursive=True)
            if editor.find_asset_data(path).asset_class_path.asset_name == "StaticMesh"]


def import_named_mesh(source, folder, name, *, prefer_existing=False):
    """Resolve the GLB importer's name suffix and return the mesh at its final path."""
    import_file((source / (name + ".glb")).resolve(), folder)
    editor = unreal.EditorAssetLibrary
    target = folder + "/" + name
    if prefer_existing and editor.does_asset_exist(target):
        return unreal.load_asset(target)
    for path in static_mesh_paths(folder):
        if path.rsplit("/", 1)[-1].split(".")[0].startswith(name):
            if path.split(".")[0] != target and not editor.rename_asset(path, target):
                raise RuntimeError("Mesh rename failed: " + path)
            return unreal.load_asset(target)
    raise RuntimeError("Mesh import failed: " + name)


def material_slot_names(mesh):
    names = []
    try:
        for slot in mesh.static_materials:
            try:
                names.append(str(slot.material_slot_name))
            except Exception:
                names.append(str(slot.imported_material_slot_name))
    except Exception as exc:
        names.append("slot-log-failed:%s" % exc)
    return names


def import_single_mesh(filename, staging):
    task = import_file(filename, staging)
    meshes = [obj for obj in task.get_objects() if isinstance(obj, unreal.StaticMesh)]
    if len(meshes) != 1:
        raise RuntimeError(f"{filename} import produced {len(meshes)} meshes")
    return meshes[0]


def update_mesh(mesh, target, static):
    """Refresh LOD 0 in place so existing references survive a reimport."""
    editor = unreal.EditorAssetLibrary
    if editor.does_asset_exist(target):
        previous = unreal.load_asset(target)
        if static.set_lod_from_static_mesh(previous, 0, mesh, 0, True) != 0:
            raise RuntimeError("Cannot refresh " + target)
        return previous
    if not editor.rename_asset(mesh.get_path_name(), target):
        raise RuntimeError("Cannot save " + target)
    return mesh


def set_mesh_lods(mesh, levels, static):
    options = unreal.StaticMeshReductionOptions()
    options.auto_compute_lod_screen_size = False
    options.reduction_settings = [
        unreal.StaticMeshReductionSettings(percent_triangles=percent, screen_size=size)
        for percent, size in levels
    ]
    static.set_lods_with_notification(mesh, options, True)
    vertices = [static.get_number_verts(mesh, i) for i in range(static.get_lod_count(mesh))]
    if len(vertices) != len(levels) or min(vertices) <= 0:
        raise RuntimeError(f"{mesh.get_name()} invalid LODs: {vertices}")
    return vertices
