"""Convert the user-provided RacingBlenderAssets vehicle GLBs into ApexInfinite rigs.

Source convention (exports/glb/vehicles/Car_*.glb):
  forward -Z, up +Y, right +X (glTF), bottom-centre pivot.
Project convention:
  forward +X, up +Z, right +Y (UE cm); rig parts are centred at their own pivot and
  ApexPartOffsets.inl stores those pivots in the full-car frame.

For each car this script:
  1. imports the source GLB in Blender 5.2 (forward +Y, up +Z, right +X),
  2. bakes a -90 degree Z rotation so forward becomes +X,
  3. renames every material to <car>_<n>_<project suffix>,
  4. builds Body / Wing / Wheel* / Caliper* rig parts and exports <car>_rig.glb,
  5. exports the combined SM_<car>.glb used for bounds/scaling,
  6. bevels paint creases on Body, exports SM_<car>_shell.glb and saves <car>.blend,
  7. samples the paint hood height map for the workshop livery pad,
  8. writes external_car_parts.json and ApexExternalHoods.inl.

Run from SourceArt/Blender:
  blender -b -P build_external_cars.py
"""
from pathlib import Path
import json
import math
import re
import sys

import bpy
import bmesh
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, str(Path(__file__).resolve().parent))
from apex_blender import export_glb, save_library, select_only, welded_mesh

PROJECT = Path(__file__).resolve().parents[2]          # Unreal/ApexInfinite
SOURCE = PROJECT / "SourceArt/External/RacingBlenderAssets/exports/glb/vehicles"
RIG_OUT = PROJECT / "SourceArt/Rig"
SHELL_OUT = PROJECT / "Intermediate/BlenderCars"
SOURCE_OUT = PROJECT / "SourceArt"
BLEND_OUT = Path(__file__).resolve().parent
PARTS_JSON = PROJECT / "SourceArt/Cars/external_car_parts.json"
HOODS_INL = PROJECT / "Source/ApexInfinite/ApexExternalHoods.inl"
RIG_OUT.mkdir(parents=True, exist_ok=True)
SHELL_OUT.mkdir(parents=True, exist_ok=True)

Rz = Matrix.Rotation(math.radians(-90.0), 4, "Z")

# source material name -> project car material suffix (see build_car_materials.py)
MATERIAL_SUFFIX = {
    "CarPaint_SilverMetallic": "body",
    "CarPaint_GunmetalMetallic": "body",
    "CarPaint_PearlWhite": "body",
    "CarPaint_RacingRed": "secondaryPaint",
    "Car_CarbonFiber": "aero",
    "Car_TintedGlass": "glass",
    "Car_ClearLensGlass": "lampLens",
    "Car_HeadlightLED": "headLamp",
    "Car_TaillightLED": "tailLamp",
    "Car_AmberTurnLED": "turnSignal",
    "Car_GlossBlackTrim": "satinDark",
    "Car_MatteBlackPlastic": "blackPlastic",
    "Car_TireRubber": "tyre",
    "Car_AlloySilver": "rim",
    "Car_AlloyMatteBlack": "rim",
    "Car_AlloyGunmetal": "rim",
    "Car_Chrome": "chrome",
    "Car_BrakeRotorSteel": "brakeDisc",
    "Car_CaliperRed": "caliper",
    "Car_CaliperYellow": "caliper",
    "Car_PlateYellow": "plate",
    "Car_PlateWhite": "plate",
    "Car_InteriorLeather": "leather",
    "Car_SeatAlcantaraGrey": "alcantara",
    "Car_GaugeDisplayGlow": "clusterDisplay",
}

CARS = [
    {
        "id": "ridgeline",
        "source": "Car_Ridgeline_Coupe.glb",
        "prefix": "RidgelineCoupe",
        "hood": (104.0, 206.0, 40.0, 0.12),
    },
    {
        "id": "widebody",
        "source": "Car_Nordschleife_Widebody_GT.glb",
        "prefix": "WidebodyGT",
        "hood": (88.0, 210.0, 40.0, 0.12),
    },
    {
        "id": "gt3",
        "source": "Car_Nordschleife_Track_GT3.glb",
        "prefix": "TrackGT3",
        "hood": (94.0, 218.0, 40.0, 0.12),
    },
]

WHEEL_CODES = {
    "FL": ("FrontLeft", "WheelFrontLeft", "CaliperFrontLeft"),
    "FR": ("FrontRight", "WheelFrontRight", "CaliperFrontRight"),
    "RL": ("RearLeft", "WheelRearLeft", "CaliperRearLeft"),
    "RR": ("RearRight", "WheelRearRight", "CaliperRearRight"),
}


def join_objects(objs, name):
    objs = [o for o in objs if o is not None]
    if not objs:
        raise RuntimeError("No objects to join for " + name)
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    out = bpy.context.view_layer.objects.active
    out.name = name
    out.data.name = name
    out.location = (0, 0, 0)
    out.rotation_euler = (0, 0, 0)
    out.scale = (1, 1, 1)
    return out


def add_box_uv(obj):
    """Give each final part a 0..1 box-projected UV layer for procedural car textures."""
    data = obj.data
    while data.uv_layers:
        data.uv_layers.remove(data.uv_layers[0])
    layer = data.uv_layers.new(name="UVMap")
    if not data.vertices:
        return
    mins = Vector((min(v.co.x for v in data.vertices), min(v.co.y for v in data.vertices), min(v.co.z for v in data.vertices)))
    maxs = Vector((max(v.co.x for v in data.vertices), max(v.co.y for v in data.vertices), max(v.co.z for v in data.vertices)))
    span = Vector((max(maxs.x - mins.x, 1e-6), max(maxs.y - mins.y, 1e-6), max(maxs.z - mins.z, 1e-6)))
    for poly in data.polygons:
        n = poly.normal
        ax = (abs(n.x), abs(n.y), abs(n.z))
        for li in poly.loop_indices:
            co = data.vertices[data.loops[li].vertex_index].co
            if ax[0] >= ax[1] and ax[0] >= ax[2]:
                u, v = (co.y - mins.y) / span.y, (co.z - mins.z) / span.z
            elif ax[1] >= ax[2]:
                u, v = (co.x - mins.x) / span.x, (co.z - mins.z) / span.z
            else:
                u, v = (co.x - mins.x) / span.x, (co.y - mins.y) / span.y
            layer.data[li].uv = (u, v)


def finish_panels(body):
    """Same paint-crease bevel as build_cars.py (keeps authored normals on other slots)."""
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


def sample_hood(body, hood):
    rear, front, half_width, _bias = hood
    mats = [m.name for m in body.data.materials]
    verts = [v.co.copy() for v in body.data.vertices]
    polys = [tuple(p.vertices) for p in body.data.polygons
             if mats[p.material_index].endswith(("_body", "_secondaryPaint"))]
    if not polys:
        raise RuntimeError("No paint polygons for hood sampling")
    bvh = BVHTree.FromPolygons(verts, polys)
    rows = []
    misses = 0
    for k in range(17):
        x = (rear + (front - rear) * k / 16.0) / 100.0
        row = []
        for j in range(9):
            ue_y = half_width * j / 8.0
            by = -ue_y / 100.0
            hit = bvh.ray_cast(Vector((x, by, 5.0)), Vector((0, 0, -1)))
            if hit[0] is None:
                misses += 1
                print("HOOD_MISS", body.name, "station", k, "x", round(x, 3), "y", round(by, 3))
                row.append(None)
            else:
                row.append(int(round(hit[0].z * 10000.0)))
        rows.append(row)
    if misses:
        raise RuntimeError("Hood sampling missed %d points on %s" % (misses, body.name))
    return rows


parts_data = {}
hood_chunks = []

for entry in CARS:
    car = entry["id"]
    prefix = entry["prefix"]
    print("=== EXTERNAL_CAR", car, entry["source"])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(SOURCE / entry["source"]))

    # Record wheel axle pivots in source Blender coordinates before flattening.
    wheel_pivots = {}
    for o in bpy.context.scene.objects:
        if o.type != "EMPTY":
            continue
        match = re.search(r"_Wheel_([A-Z]{2})$", o.name)
        if match:
            wheel_pivots[match.group(1)] = Rz @ o.matrix_world.translation.copy()
    if set(wheel_pivots) != set(WHEEL_CODES):
        raise RuntimeError("Missing wheel pivots on " + car + ": " + repr(wheel_pivots))

    # Detach every mesh, rotate into project orientation, then bake transforms.
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    for o in meshes:
        world = Rz @ o.matrix_world.copy()
        o.parent = None
        o.matrix_world = world
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.context.view_layer.update()

    for o in list(bpy.context.scene.objects):
        if o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)

    # Rename materials to <car>_<index>_<suffix> so UE creates predictable MICs.
    unique_mats = sorted({m for o in meshes for m in o.data.materials if m}, key=lambda m: m.name)
    for index, mat in enumerate(unique_mats):
        source_name = mat.name
        if source_name not in MATERIAL_SUFFIX:
            raise RuntimeError("Unmapped source material %s on %s" % (source_name, car))
        mat.name = "%s_%d_%s" % (car, index, MATERIAL_SUFFIX[source_name])
        print("MATERIAL", source_name, "->", mat.name)

    wheel_groups = {code: {"wheel": [], "caliper": []} for code in WHEEL_CODES}
    body_objs = []
    wing_objs = []
    for o in meshes:
        name = o.name
        match = re.search(r"_Wheel_([A-Z]{2})_(.+)$", name)
        if match:
            code, comp = match.group(1), match.group(2)
            if comp == "BrakeCaliper":
                wheel_groups[code]["caliper"].append(o)
            elif comp in ("Rim", "Tire", "BrakeRotor"):
                wheel_groups[code]["wheel"].append(o)
            else:
                raise RuntimeError("Unexpected wheel component " + name)
            continue
        if name.endswith("_RearWing") or name.endswith("_SwanNeckWing"):
            wing_objs.append(o)
        else:
            body_objs.append(o)

    # Wing pivot: blade bounding-box centre.
    wing_pivot = None
    if wing_objs:
        coords = [v.co for o in wing_objs for v in o.data.vertices]
        wing_pivot = Vector((sum(c.x for c in coords) / len(coords),
                             sum(c.y for c in coords) / len(coords),
                             sum(c.z for c in coords) / len(coords)))

    # Center wheel/caliper geometry on each axle pivot.
    for code, group in wheel_groups.items():
        pivot = wheel_pivots[code]
        for o in group["wheel"] + group["caliper"]:
            o.data.transform(Matrix.Translation(-pivot))
    if wing_objs:
        for o in wing_objs:
            o.data.transform(Matrix.Translation(-wing_pivot))

    body = join_objects(body_objs, "Body")
    add_box_uv(body)
    parts = [body]
    offsets = []
    if wing_objs:
        wing = join_objects(wing_objs, "Wing")
        add_box_uv(wing)
        parts.append(wing)
        offsets.append(("Wing", wing_pivot))
    for code in ("FL", "FR", "RL", "RR"):
        _axle, wheel_name, caliper_name = WHEEL_CODES[code]
        wheel = join_objects(wheel_groups[code]["wheel"], wheel_name)
        add_box_uv(wheel)
        caliper = join_objects(wheel_groups[code]["caliper"], caliper_name)
        add_box_uv(caliper)
        parts.extend((wheel, caliper))
        offsets.append((wheel_name, wheel_pivots[code]))
        offsets.append((caliper_name, wheel_pivots[code]))
    faces = sum(len(o.data.polygons) for o in parts)
    verts = sum(len(o.data.vertices) for o in parts)
    print("RIG", car, "parts", [o.name for o in parts], "faces", faces, "verts", verts)

    # Export rig GLB (all parts centred at their own pivot, node transforms identity).
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = body
    bpy.ops.export_scene.gltf(
        filepath=str(RIG_OUT / (car + "_rig.glb")),
        use_selection=True,
        export_format="GLB",
        export_image_format="NONE",
        export_yup=True,
    )

    # Combined SM_<car>.glb used by ApexCar for bounds/scaling and fallback.
    combined_parts = []
    for o in parts:
        dup = o.copy()
        dup.data = o.data.copy()
        bpy.context.scene.collection.objects.link(dup)
        pivot = next((p for n, p in offsets if n == o.name), Vector((0, 0, 0)))
        if o.name == "Body":
            pivot = Vector((0, 0, 0))
        dup.data.transform(Matrix.Translation(pivot))
        combined_parts.append(dup)
    combined = join_objects(combined_parts, "SM_" + car)
    bbox_min = Vector((min(v.co.x for v in combined.data.vertices), min(v.co.y for v in combined.data.vertices), min(v.co.z for v in combined.data.vertices)))
    bbox_max = Vector((max(v.co.x for v in combined.data.vertices), max(v.co.y for v in combined.data.vertices), max(v.co.z for v in combined.data.vertices)))
    print("COMBINED", car, "length_cm", round((bbox_max.x - bbox_min.x) * 100.0, 2),
          "width_cm", round((bbox_max.y - bbox_min.y) * 100.0, 2),
          "height_cm", round((bbox_max.z - bbox_min.z) * 100.0, 2),
          "min", [round(v, 3) for v in bbox_min], "max", [round(v, 3) for v in bbox_max])
    export_glb(combined, SOURCE_OUT)
    bpy.data.objects.remove(combined, do_unlink=True)

    # Convert pivot lists to UE centimetres: UE X = forward, UE Y = right (-Blender Y), UE Z = up.
    parts_data[car] = [[name, round(p.x * 100.0, 5), round(-p.y * 100.0, 5), round(p.z * 100.0, 5)]
                       for name, p in offsets]

    # Finish paint creases on Body and export the close-view shell.
    crease_count = finish_panels(body)
    body.name = "SM_" + car + "_shell"
    body.data.name = body.name
    export_glb(body, SHELL_OUT)
    hood = sample_hood(body, entry["hood"])
    rear, front, half_width, bias = entry["hood"]
    lines = ["    {TEXT(\"SM_%s_shell\"), %s, %s, %s, %s," % (
        car, ("%g" % rear), ("%g" % front), ("%g" % half_width), ("%g" % bias)), "        {"]
    for row in hood:
        lines.append("            {" + ", ".join(str(v) for v in row) + "},")
    lines.append("        }")
    lines.append("    },")
    hood_chunks.append("\n".join(lines))

    # Restore an editable assembled scene in the saved .blend file.
    body.name = "SM_" + car + "_shell"
    pivotal = {"Body": Vector((0, 0, 0)), "Wing": wing_pivot}
    for code in ("FL", "FR", "RL", "RR"):
        _axle, wheel_name, caliper_name = WHEEL_CODES[code]
        pivotal[wheel_name] = wheel_pivots[code]
        pivotal[caliper_name] = wheel_pivots[code]
    for o in bpy.context.scene.objects:
        if o.name in pivotal and pivotal[o.name] is not None:
            o.location = pivotal[o.name]
    save_library(BLEND_OUT / (car + ".blend"))
    print("BLENDER_EXTERNAL_CAR", car, crease_count, "creases finished")

PARTS_JSON.write_text(json.dumps(parts_data, indent=2) + "\n", encoding="utf-8")
HOODS_INL.write_text("\n".join(hood_chunks) + "\n", encoding="utf-8")
print("WROTE", PARTS_JSON)
print("WROTE", HOODS_INL)
