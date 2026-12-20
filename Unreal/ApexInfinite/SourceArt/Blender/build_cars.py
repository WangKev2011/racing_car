"""Finish the close-view paint panels and assemble each car in an editable Blender file."""
from pathlib import Path
import re
import sys
import bpy
import bmesh

root=Path(__file__).resolve().parents[1]
output=root.parent/"Intermediate/BlenderCars"
output.mkdir(parents=True,exist_ok=True)
offsets=(root.parent/"Source/ApexInfinite/ApexPartOffsets.inl").read_text().split("  {\n")[1:]


def export_shell(body):
    bpy.ops.object.select_all(action="DESELECT")
    body.select_set(True)
    bpy.context.view_layer.objects.active=body
    bpy.ops.export_scene.gltf(filepath=str(output/(body.name+".glb")),use_selection=True,
                              export_format="GLB",export_image_format="NONE")


if "--export-edits" in sys.argv:
    shell,=[obj for obj in bpy.context.scene.objects if obj.name.endswith("_shell")]
    export_shell(shell)
    sys.exit(0)


def finish_panels(body):
    # Isolate the painted shell to retain authored split normals on glass, lights and trim.
    bpy.ops.object.select_all(action="DESELECT")
    body.select_set(True)
    bpy.context.view_layer.objects.active=body
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_mode(type="FACE")
    bpy.ops.mesh.select_all(action="DESELECT")
    bm=bmesh.from_edit_mesh(body.data)
    for face in bm.faces:
        if body.data.materials[face.material_index].name.endswith(("_body","_secondaryPaint")):
            face.select_set(True)
    bmesh.update_edit_mesh(body.data)
    bpy.ops.mesh.separate(type="SELECTED")
    bpy.ops.object.mode_set(mode="OBJECT")
    paint=next(o for o in bpy.context.selected_objects if o!=body)
    bm=bmesh.new()
    bm.from_mesh(paint.data)
    bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.000015)
    edges=[e for e in bm.edges if e.is_manifold and e.calc_length()>.022
           and .42<e.calc_face_angle(0)<2.25]
    if not edges:
        raise RuntimeError("No paint creases on "+body.name)
    bmesh.ops.bevel(bm,geom=edges,offset=.0016,segments=3,affect="EDGES",clamp_overlap=True)
    bm.normal_update()
    bm.to_mesh(paint.data)
    bm.free()
    bpy.context.view_layer.objects.active=body
    bpy.ops.object.join()
    return len(edges)


for index,car in enumerate(("aventador","huayra","veyron")):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(root/"Rig"/(car+"_rig.glb")))
    body=bpy.data.objects["Body"]
    count=finish_panels(body)
    body.name="SM_"+car+"_shell"
    export_shell(body)
    for name,xyz in re.findall(r'TEXT\("([^"]+)"\), FVector\(([^)]+)\)',offsets[index]):
        x,y,z=(float(n)/100 for n in xyz.split(","))
        part=bpy.data.objects[name]
        part.location=(x,-y,z)
        if name.startswith("Flame"):
            part.hide_viewport=part.hide_render=True
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(Path(__file__).with_name(car+".blend")),compress=True)
    print(f"BLENDER_CAR {car}: {count} creases finished")
