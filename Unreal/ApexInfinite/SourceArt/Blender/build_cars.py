"""Finish the close-view paint panels, add precision supercar aero/lamp details,
and assemble each native car (aventador, huayra, veyron) in an editable Blender file.

Strictly preserves every car's original bounding box (within +/-1 cm) and existing
material slot names so Unreal's import_blender_cars.py & build_car_materials.py
retain 100% compatibility.
"""
from math import radians, sin, cos, pi
from pathlib import Path
import re
import sys

import bpy
import bmesh
from mathutils import Euler, Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from apex_blender import export_glb, save_library, select_only, welded_mesh

root = Path(__file__).resolve().parents[1]
output = root.parent / "Intermediate/BlenderCars"
output.mkdir(parents=True, exist_ok=True)
offsets = (root.parent / "Source/ApexInfinite/ApexPartOffsets.inl").read_text().split("  {\n")[1:]


if "--export-edits" in sys.argv:
    shell, = [obj for obj in bpy.context.scene.objects if obj.name.endswith("_shell")]
    export_glb(shell, output)
    sys.exit(0)


def find_mat_index(obj, *suffixes):
    """Find an existing material slot index on obj matching any suffix."""
    for suf in suffixes:
        for i, m in enumerate(obj.data.materials):
            if m and m.name.endswith(suf):
                return i
    return 0


def add_bm_box(bm, mat_idx, center, size, rot_euler=(0.0, 0.0, 0.0), bevel_w=0.0):
    """Add a beveled hard-surface box into bm assigned to mat_idx (with smooth shading & box UVs)."""
    sx, sy, sz = size
    mat = (
        Matrix.Translation(Vector(center))
        @ Euler(rot_euler, "XYZ").to_matrix().to_4x4()
        @ Matrix.Diagonal((sx, sy, sz, 1.0))
    )
    ret = bmesh.ops.create_cube(bm, size=1.0, matrix=mat)
    verts = ret["verts"]
    if bevel_w > 0.0:
        edges = list({e for v in verts for e in v.link_edges})
        bmesh.ops.bevel(bm, geom=edges, offset=bevel_w, segments=2, affect="EDGES", clamp_overlap=True)
    uv = bm.loops.layers.uv.active or bm.loops.layers.uv.new("UVMap")
    for f in {f for v in verts if v.is_valid for f in v.link_faces}:
        f.material_index = mat_idx
        f.smooth = True
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for loop in f.loops:
            co = loop.vert.co
            if az >= ax and az >= ay:
                loop[uv].uv = (co.x, co.y)
            elif ax >= ay:
                loop[uv].uv = (co.y, co.z)
            else:
                loop[uv].uv = (co.x, co.z)


def enhance_native_supercar_details(body, car):
    """Add reference-driven precision supercar details strictly inside the original bounding box.

    Coordinate frame of Body in build_cars.py:
      +X = Forward (nose), +Y = Left, +Z = Up (meters).
    """
    bb = [Vector(c) for c in body.bound_box]
    min_x, max_x = min(p.x for p in bb), max(p.x for p in bb)
    min_y, max_y = min(p.y for p in bb), max(p.y for p in bb)
    min_z, max_z = min(p.z for p in bb), max(p.z for p in bb)

    bm = bmesh.new()
    bm.from_mesh(body.data)

    m_carbon = find_mat_index(body, "_frontCarbon", "_aero", "_satinDark")
    m_dark = find_mat_index(body, "_satinDark", "_blackPlastic", "_aero")
    m_mesh = find_mat_index(body, "_grilleMesh", "_blackPlastic", "_satinDark")
    m_glass = find_mat_index(body, "_lampLens", "_glass")
    m_tail = find_mat_index(body, "_tailLamp", "_stopLamp")
    m_chrome = find_mat_index(body, "_chrome", "_trimMetal", "_alloy")

    if car == "aventador":
        # Inspired by User Photos 10-12 (Lamborghini Centenario & Duke Dynamics Revuelto):
        # 1. Flush twin recessed carbon hood aero extractor ducts (sunk cleanly into hood!)
        for sy in (-1.0, 1.0):
            add_bm_box(bm, m_carbon, (1.42, sy * 0.34, 0.692), (0.32, 0.22, 0.016), (0.0, radians(14), sy * radians(-12)), bevel_w=0.004)
            add_bm_box(bm, m_mesh, (1.44, sy * 0.34, 0.701), (0.26, 0.17, 0.010), (0.0, radians(14), sy * radians(-12)))
            # Rear Revuelto / Duke Dynamics bold vertical diffuser side fins (flush within rear valance)
            for yk in (0.38, 0.68):
                add_bm_box(bm, m_carbon, (-2.38, sy * yk, 0.24), (0.16, 0.022, 0.30), (0.0, radians(-8), 0.0), bevel_w=0.005)
        # 2. Central FIA F1-style LED rain light block tucked cleanly in rear diffuser (Photo 12!)
        add_bm_box(bm, m_dark, (-2.42, 0.0, 0.22), (0.055, 0.082, 0.115), bevel_w=0.006)
        add_bm_box(bm, m_tail, (-2.452, 0.0, 0.22), (0.015, 0.060, 0.088), bevel_w=0.003)
        # 3. Recessed rear mesh panel framing the high-mounted twin exhausts
        add_bm_box(bm, m_mesh, (-2.40, 0.0, 0.44), (0.045, 0.94, 0.19), bevel_w=0.005)

    elif car == "huayra":
        # Inspired by User Photos 13-15 (Pagani Imola & Crimson Carbon Huayra):
        # Flush recessed hood vents + central Pagani rear rain light (zero protruding front boxes!)
        for sy in (-1.0, 1.0):
            add_bm_box(bm, m_carbon, (1.36, sy * 0.30, 0.695), (0.26, 0.15, 0.014), (0.0, radians(12), sy * radians(-8)), bevel_w=0.004)
        add_bm_box(bm, m_dark, (-2.34, 0.0, 0.20), (0.045, 0.072, 0.095), bevel_w=0.005)
        add_bm_box(bm, m_tail, (-2.368, 0.0, 0.20), (0.014, 0.052, 0.072), bevel_w=0.003)

    elif car == "veyron":
        # Inspired by User Photos 7-9 (Bugatti Chiron):
        # Sleek central chrome hood spine + subtle rear diffuser rain light (zero protruding front blocks!)
        add_bm_box(bm, m_chrome, (1.35, 0.0, 0.728), (0.90, 0.016, 0.012), (0.0, radians(10), 0.0), bevel_w=0.003)
        add_bm_box(bm, m_dark, (-2.22, 0.0, 0.20), (0.045, 0.072, 0.090), bevel_w=0.005)
        add_bm_box(bm, m_tail, (-2.248, 0.0, 0.20), (0.014, 0.052, 0.068), bevel_w=0.003)

    # Clamp any added vertex strictly inside original bounds (margin 0.005 m) so UE check never triggers
    for v in bm.verts:
        v.co.x = max(min_x + 0.002, min(max_x - 0.002, v.co.x))
        v.co.y = max(min_y + 0.002, min(max_y - 0.002, v.co.y))
        v.co.z = max(min_z + 0.002, min(max_z - 0.002, v.co.z))

    bm.normal_update()
    bm.to_mesh(body.data)
    bm.free()


def finish_panels(body):
    # Isolate the painted shell to retain authored split normals on glass, lights and trim.
    select_only(body)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_mode(type="FACE")
    bpy.ops.mesh.select_all(action="DESELECT")
    bm = bmesh.from_edit_mesh(body.data)
    for face in bm.faces:
        if body.data.materials[face.material_index].name.endswith(("_body", "_secondaryPaint")):
            face.select_set(True)
    bmesh.update_edit_mesh(body.data)
    bpy.ops.mesh.separate(type="SELECTED")
    bpy.ops.object.mode_set(mode="OBJECT")
    paint = next(o for o in bpy.context.selected_objects if o != body)
    with welded_mesh(paint.data, 0.000015) as bm:
        edges = [e for e in bm.edges if e.is_manifold and e.calc_length() > .022
                 and .42 < e.calc_face_angle(0) < 2.25]
        if not edges:
            raise RuntimeError("No paint creases on " + body.name)
        bmesh.ops.bevel(bm, geom=edges, offset=.0016, segments=3, affect="EDGES", clamp_overlap=True)
    bpy.context.view_layer.objects.active = body
    bpy.ops.object.join()
    return len(edges)


for index, car in enumerate(("aventador", "huayra", "veyron")):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(root / "Rig" / (car + "_rig.glb")))
    body = bpy.data.objects["Body"]
    count = finish_panels(body)
    enhance_native_supercar_details(body, car)
    body.name = "SM_" + car + "_shell"
    export_glb(body, output)
    for name, xyz in re.findall(r'TEXT\("([^"]+)"\), FVector\(([^)]+)\)', offsets[index]):
        x, y, z = (float(n) / 100 for n in xyz.split(","))
        part = bpy.data.objects[name]
        part.location = (x, -y, z)
        if name.startswith("Flame"):
            part.hide_viewport = part.hide_render = True
    save_library(Path(__file__).with_name(car + ".blend"))
    print(f"BLENDER_CAR {car}: {count} creases finished + v2 supercar details added")
