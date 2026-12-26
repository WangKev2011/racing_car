"""Convert the supplied Bugatti Divo Blender file into a canonical shared game-ready GLB.

Source:
  Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/bugati-divo/source/divo.blend
  Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/bugati-divo/textures/

Outputs:
  Unreal/ApexInfinite/SourceArt/Models/vehicles/divo.glb
  Unreal/ApexInfinite/SourceArt/ReplacementPipeline/divo_metadata.json

Canonical conventions:
  - Metric scale (meters; scaled to real Bugatti Divo length 4.641 m), ground at glTF y = 0, centered on glTF x / z
  - glTF orientation: -Z front, +Y up, +X passenger/right (-X driver/left)
  - Blender pre-export orientation (export_yup=True): +Y front, +Z up, +X right
  - Separate wheel pivot parents Wheel_FL, Wheel_FR, Wheel_RL, Wheel_RR centered at axles
    with child Tire, Rim, BrakeRotor, and BrakeCaliper meshes
  - Primary body geometry named Body
  - Primary body paint material named BodyPaint
  - Resolved external textures from textures/ embedded in GLB

Run with:
  blender -b --disable-autoexec -P Unreal/ApexInfinite/SourceArt/ReplacementPipeline/build_divo.py
"""
from __future__ import annotations

import json
import math
import tempfile
from pathlib import Path
from typing import Any

import bmesh
import bpy
from mathutils import Matrix, Vector

REPO_ROOT = Path(__file__).resolve().parents[4]
SOURCE_DIR = (
    REPO_ROOT
    / "Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/bugati-divo"
)
SOURCE_BLEND = SOURCE_DIR / "source/divo.blend"
TEXTURES_DIR = SOURCE_DIR / "textures"
OUTPUT_GLB = REPO_ROOT / "Unreal/ApexInfinite/SourceArt/Models/vehicles/divo.glb"
METADATA_JSON = Path(__file__).resolve().parent / "divo_metadata.json"

# Real-world 2019 Bugatti Divo overall length in meters
TARGET_LENGTH_M = 4.641

# Source wheel and brake caliper object names in divo.blend:
#   Rear axle  (+Y in source -> -Y in canonical Blender / +Z in glTF): "4" (wheels), "8" + "10" (calipers)
#   Front axle (-Y in source -> +Y in canonical Blender / -Z in glTF): "5" (wheels), "9" + "11" (calipers)
REAR_WHEEL_OBJ = "4"
FRONT_WHEEL_OBJ = "5"
REAR_CALIPER_OBJS = ("8", "10")
FRONT_CALIPER_OBJS = ("9", "11")
WHEEL_SOURCE_OBJS = {REAR_WHEEL_OBJ, FRONT_WHEEL_OBJ, *REAR_CALIPER_OBJS, *FRONT_CALIPER_OBJS}

# Targeted collapse decimation ratios to keep a lean UE geometry budget
# while leaving BodyPaint ("17"), Carbon ("16"), badges ("2"), lamps ("1"), glass ("20"), and tires untouched.
WHEEL_RIM_DECIMATE = 0.55
BODY_DECIMATE_BY_OBJ = {
    "3": 0.62,   # Dark honeycomb grilles / underbody / aero ducts
    "18": 0.52,  # Cabin interior
}


def blender_to_gltf_vec(v: Vector) -> list[float]:
    """Convert Blender (+Y front, +Z up, +X right) to glTF (-Z front, +Y up, +X right)."""
    return [round(float(v.x), 5), round(float(v.z), 5), round(float(-v.y), 5)]


def mesh_world_bounds(objs: list[bpy.types.Object]) -> tuple[Vector, Vector]:
    """Compute exact world bounds from transformed vertex positions (not local bounding boxes)."""
    mn = Vector((1e9, 1e9, 1e9))
    mx = Vector((-1e9, -1e9, -1e9))
    for o in objs:
        if o is None or o.type != "MESH" or not o.data or not o.data.vertices:
            continue
        mw = o.matrix_world
        for v in o.data.vertices:
            p = mw @ v.co
            mn.x = min(mn.x, p.x)
            mn.y = min(mn.y, p.y)
            mn.z = min(mn.z, p.z)
            mx.x = max(mx.x, p.x)
            mx.y = max(mx.y, p.y)
            mx.z = max(mx.z, p.z)
    return mn, mx


def count_tris(objs: list[bpy.types.Object]) -> int:
    total = 0
    for o in objs:
        if o is not None and o.type == "MESH" and o.data:
            total += sum(max(0, len(p.vertices) - 2) for p in o.data.polygons)
    return total


def load_and_optimize_image(
    filename: str,
    tmp_dir: Path,
    max_dim: int,
    as_jpeg: bool,
    jpeg_quality: int = 90,
    colorspace: str = "sRGB",
    channel_to_roughness: tuple[int, float, float, bool] | None = None,
) -> bpy.types.Image:
    """Load a supplied texture from textures/, optionally resize or derive a roughness map, and pack."""
    src = TEXTURES_DIR / filename
    if not src.exists():
        raise FileNotFoundError(f"Missing expected Divo texture: {src}")
    img = bpy.data.images.load(str(src), check_existing=False)
    w, h = img.size[0], img.size[1]
    if max(w, h) > max_dim:
        scale = max_dim / float(max(w, h))
        w = max(16, int(round(w * scale)))
        h = max(16, int(round(h * scale)))
        img.scale(w, h)

    suffix = ""
    if channel_to_roughness is not None:
        ch, r_min, r_max, invert = channel_to_roughness
        px = list(img.pixels[:])
        out_px = [1.0] * len(px)
        for i in range(0, len(px), 4):
            val = px[i + ch]
            t = (1.0 - val) if invert else val
            rough = r_min + t * (r_max - r_min)
            # glTF metallicRoughnessTexture samples Roughness from Green channel
            out_px[i] = 1.0
            out_px[i + 1] = max(0.04, min(1.0, rough))
            out_px[i + 2] = 0.0
            out_px[i + 3] = 1.0
        img.pixels.foreach_set(out_px)
        img.update()
        suffix = "_roughness"

    stem = Path(filename).stem + suffix
    safe_name = "".join(c if c.isalnum() or c in "_-" else "_" for c in stem)
    ext = ".jpg" if as_jpeg else ".png"
    out_path = tmp_dir / f"{safe_name}{ext}"

    img.filepath_raw = str(out_path)
    img.file_format = "JPEG" if as_jpeg else "PNG"
    if as_jpeg:
        img.save(filepath=str(out_path), quality=jpeg_quality)
    else:
        img.save(filepath=str(out_path))

    bpy.data.images.remove(img)
    packed = bpy.data.images.load(str(out_path), check_existing=False)
    packed.name = safe_name
    try:
        packed.colorspace_settings.name = colorspace
    except Exception:
        pass
    packed.pack()
    return packed


def make_pbr_material(
    name: str,
    base_color: tuple[float, float, float, float] | None = None,
    base_image: bpy.types.Image | None = None,
    roughness_image: bpy.types.Image | None = None,
    metallic: float = 0.0,
    roughness: float = 0.5,
    coat_weight: float = 0.0,
    coat_roughness: float = 0.04,
    alpha: float = 1.0,
    emission_color: tuple[float, float, float, float] | None = None,
    emission_image: bpy.types.Image | None = None,
    emission_strength: float = 0.0,
    blend_mode: str = "OPAQUE",
    double_sided: bool = False,
) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=name)
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (420, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (120, 0)
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Alpha"].default_value = alpha
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = coat_weight
        bsdf.inputs["Coat Roughness"].default_value = coat_roughness

    if base_image is not None:
        tex_node = nt.nodes.new("ShaderNodeTexImage")
        tex_node.location = (-360, 160)
        tex_node.image = base_image
        nt.links.new(tex_node.outputs["Color"], bsdf.inputs["Base Color"])
    elif base_color is not None:
        bsdf.inputs["Base Color"].default_value = base_color

    if roughness_image is not None:
        rtex = nt.nodes.new("ShaderNodeTexImage")
        rtex.location = (-360, -60)
        rtex.image = roughness_image
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        sep.location = (-120, -60)
        nt.links.new(rtex.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])

    if emission_strength > 0.0:
        if emission_image is not None:
            etex = nt.nodes.new("ShaderNodeTexImage")
            etex.location = (-360, -280)
            etex.image = emission_image
            nt.links.new(etex.outputs["Color"], bsdf.inputs["Emission Color"])
        elif emission_color is not None:
            bsdf.inputs["Emission Color"].default_value = emission_color
        bsdf.inputs["Emission Strength"].default_value = emission_strength

    if hasattr(mat, "blend_method"):
        mat.blend_method = "BLEND" if blend_mode == "BLEND" else ("CLIP" if blend_mode == "CLIP" else "OPAQUE")
    if hasattr(mat, "surface_render_method"):
        mat.surface_render_method = "BLENDED" if blend_mode == "BLEND" else "DITHERED"
    mat.use_backface_culling = not double_sided
    return mat


def ensure_active_uv(obj: bpy.types.Object) -> None:
    """Guarantee a single active/active_render UVMap so glTF never emits texCoord=-1."""
    if obj.type != "MESH" or not obj.data:
        return
    uvs = obj.data.uv_layers
    if len(uvs) == 0:
        uvs.new(name="UVMap")
    while len(uvs) > 1:
        uvs.remove(uvs[-1])
    uvs[0].name = "UVMap"
    uvs.active_index = 0
    uvs[0].active = True
    uvs[0].active_render = True


def deduplicate_faces(obj: bpy.types.Object, drop_opposite_dups: bool = False) -> int:
    """Remove exact duplicate triangles (and optionally opposite-winding coplanar duplicates)."""
    me = obj.data
    has_uv = len(me.uv_layers) > 0
    uv_data = me.uv_layers[0].data if has_uv else None

    seen_exact: set[tuple] = set()
    seen_unordered: set[frozenset] = set()
    keep_polys = []
    removed = 0

    for p in me.polygons:
        if len(p.vertices) != 3:
            keep_polys.append(p)
            continue
        pts = tuple(
            (
                round(me.vertices[vi].co.x, 4),
                round(me.vertices[vi].co.y, 4),
                round(me.vertices[vi].co.z, 4),
            )
            for vi in p.vertices
        )
        # Canonicalize cyclic rotations to detect identical-winding duplicates
        rotations = (pts, (pts[1], pts[2], pts[0]), (pts[2], pts[0], pts[1]))
        canon = min(rotations)
        if canon in seen_exact:
            removed += 1
            continue
        if drop_opposite_dups:
            ukey = frozenset(pts)
            if ukey in seen_unordered:
                removed += 1
                continue
            seen_unordered.add(ukey)
        seen_exact.add(canon)
        keep_polys.append(p)

    if removed == 0:
        return 0

    vert_map: dict[int, int] = {}
    new_verts: list[tuple[float, float, float]] = []
    new_faces: list[tuple[int, ...]] = []
    face_mat_idx: list[int] = []
    loop_uvs: list[tuple[float, float]] = []

    for p in keep_polys:
        f_idx = []
        for vi, li in zip(p.vertices, p.loop_indices):
            if vi not in vert_map:
                vert_map[vi] = len(new_verts)
                co = me.vertices[vi].co
                new_verts.append((co.x, co.y, co.z))
            f_idx.append(vert_map[vi])
            if uv_data is not None:
                uv = uv_data[li].uv
                loop_uvs.append((uv.x, uv.y))
        new_faces.append(tuple(f_idx))
        face_mat_idx.append(p.material_index)

    old_mats = list(me.materials)
    new_me = bpy.data.meshes.new(me.name + "_dedup")
    new_me.from_pydata(new_verts, [], new_faces)
    if has_uv:
        uv_layer = new_me.uv_layers.new(name="UVMap")
        for idx, uv in enumerate(loop_uvs):
            uv_layer.data[idx].uv = uv
    for m in old_mats:
        new_me.materials.append(m)
    for pi, mi in enumerate(face_mat_idx):
        new_me.polygons[pi].material_index = mi
        new_me.polygons[pi].use_smooth = True
    new_me.update()

    old_name = me.name
    obj.data = new_me
    bpy.data.meshes.remove(me)
    new_me.name = old_name
    return removed


def clear_corrupt_normals_and_smooth(obj: bpy.types.Object, sharp_angle_deg: float = 42.0) -> None:
    """Clear broken NinjaRipper custom split normals and set angle-based smooth/sharp shading."""
    if obj.type != "MESH" or not obj.data:
        return
    me = obj.data
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    if me.has_custom_normals:
        bpy.ops.mesh.customdata_custom_splitnormals_clear()

    # Weld tiny split-vertex seams within each UV/material island ONLY? No: keep UV seams intact,
    # simply mark hard creases above sharp_angle_deg and smooth all faces cleanly.
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.normal_update()
    angle_rad = math.radians(sharp_angle_deg)
    for f in bm.faces:
        f.smooth = True
    for e in bm.edges:
        if len(e.link_faces) == 2:
            e.smooth = e.calc_face_angle(0.0) <= angle_rad
        else:
            e.smooth = True
    bm.to_mesh(me)
    bm.free()
    me.update()


def fix_caliper_normals(obj: bpy.types.Object) -> None:
    """Recalculate consistent outward normals on deduplicated brake caliper meshes."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.normal_update()
    angle_rad = math.radians(38.0)
    for f in bm.faces:
        f.smooth = True
    for e in bm.edges:
        if len(e.link_faces) == 2:
            e.smooth = e.calc_face_angle(0.0) <= angle_rad
        else:
            e.smooth = True
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


def decimate_object(obj: bpy.types.Object, ratio: float) -> None:
    if ratio >= 0.99 or obj.type != "MESH" or not obj.data or len(obj.data.polygons) < 80:
        return
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    mod = obj.modifiers.new(name="OptDecimate", type="DECIMATE")
    mod.decimate_type = "COLLAPSE"
    mod.ratio = ratio
    mod.use_collapse_triangulate = False
    mod.delimit = {"UV", "MATERIAL", "SEAM"}
    bpy.ops.object.modifier_apply(modifier=mod.name)


def join_objects(objs: list[bpy.types.Object], name: str) -> bpy.types.Object:
    objs = [o for o in objs if o is not None and o.type == "MESH" and o.data and len(o.data.polygons) > 0]
    if not objs:
        raise RuntimeError(f"No mesh objects to join for {name}")
    for o in objs:
        ensure_active_uv(o)
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    out = bpy.context.view_layer.objects.active
    out.name = name
    out.data.name = name
    ensure_active_uv(out)
    return out


def extract_submesh_by_predicate(
    src_obj: bpy.types.Object,
    new_name: str,
    poly_predicate,
    target_mat: bpy.types.Material,
) -> bpy.types.Object | None:
    """Build a new mesh object from polygons matching poly_predicate(world_center, avg_u, avg_v)."""
    src_mesh = src_obj.data
    mw = src_obj.matrix_world
    has_uv = len(src_mesh.uv_layers) > 0
    src_uv = src_mesh.uv_layers[0].data if has_uv else None

    selected_polys = []
    for p in src_mesh.polygons:
        world_center = mw @ p.center
        if src_uv is not None and len(p.loop_indices) > 0:
            avg_u = sum(src_uv[li].uv.x for li in p.loop_indices) / len(p.loop_indices)
            avg_v = sum(src_uv[li].uv.y for li in p.loop_indices) / len(p.loop_indices)
        else:
            avg_u, avg_v = 0.0, 0.0
        if poly_predicate(world_center, avg_u, avg_v):
            selected_polys.append(p)

    if not selected_polys:
        return None

    vert_map: dict[int, int] = {}
    new_verts: list[tuple[float, float, float]] = []
    new_faces: list[tuple[int, ...]] = []
    loop_uvs: list[tuple[float, float]] = []

    for p in selected_polys:
        f_indices = []
        for vi, li in zip(p.vertices, p.loop_indices):
            if vi not in vert_map:
                vert_map[vi] = len(new_verts)
                co = mw @ src_mesh.vertices[vi].co
                new_verts.append((co.x, co.y, co.z))
            f_indices.append(vert_map[vi])
            if src_uv is not None:
                uv = src_uv[li].uv
                loop_uvs.append((uv.x, uv.y))
        new_faces.append(tuple(f_indices))

    me = bpy.data.meshes.new(new_name)
    me.from_pydata(new_verts, [], new_faces)
    if has_uv:
        uv_layer = me.uv_layers.new(name="UVMap")
        for idx, uv in enumerate(loop_uvs):
            uv_layer.data[idx].uv = uv
    me.materials.append(target_mat)
    for poly in me.polygons:
        poly.material_index = 0
        poly.use_smooth = True
    me.update()

    obj = bpy.data.objects.new(new_name, me)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def classify_wheel_poly_uv(u: float, v: float) -> str:
    """Classify wheel polygons from 4+5.png UV layout into Tire, BrakeRotor, or Rim.

    In 4+5.png (1024x1024, Blender UV origin bottom-left):
      - Tire tread strip:           v < 0.12 and u > 0.38
      - Tire outer sidewall ring:   0.22 <= dist((u,v), (0.5,0.5)) <= 0.40
      - Tire inner sidewall ring:   u > 0.80 and v < 0.28
      - Drilled brake rotor disc:   dist((u,v), (0.5,0.5)) < 0.22
      - Brake rotor vent edge:      v < 0.10 and 0.25 < u <= 0.38
      - Alloy rim spokes + EB cap:  everything else (top-right swatches u>0.9,v>0.9 & top-left EB cap)
    """
    du = u - 0.5
    dv = v - 0.5
    ruv = math.hypot(du, dv)
    if (v < 0.12 and u > 0.38) or (u > 0.80 and v < 0.28) or (0.22 <= ruv <= 0.40):
        return "Tire"
    if ruv < 0.22 or (v < 0.10 and 0.25 < u <= 0.38):
        return "BrakeRotor"
    return "Rim"


def clusters(me):
    # Weld positions only to determine connectivity across UV/normal splits.
    from collections import defaultdict
    points=[tuple(round(a,5) for a in v.co) for v in me.vertices]
    vert_faces=defaultdict(list)
    for f in me.polygons:
        for vi in f.vertices:
            vert_faces[points[vi]].append(f.index)
    seen=set()
    for f in me.polygons:
        if f.index in seen: continue
        stack=[f.index]
        faces=set()
        island=set()
        while stack:
            fi=stack.pop()
            if fi in seen: continue
            seen.add(fi)
            faces.add(fi)
            for vi in me.polygons[fi].vertices:
                pos=points[vi]
                if pos in island: continue
                island.add(pos)
                stack.extend(vert_faces.pop(pos, ()))
        yield faces,island


def split_steering(body: bpy.types.Object) -> Vector:
    """Separate whole connected trim/button islands without cutting the dash or stalks."""
    me = body.data
    mw = body.matrix_world
    selected = set()
    for faces, island in clusters(me):
        # The supplied rim is tilted ~17 degrees. Include the carbon ring,
        # buttons, hub and both paddles. Fixed stalks start farther forward.
        x, y, z = zip(*(mw @ Vector(p) for p in island))
        if (min(x) > -.59 and max(x) < -.195 and min(y) > .45 and
                max(y) < .65 and min(z) > .655 and max(z) < 1.008):
            selected.update(faces)
    if not 2300 <= len(selected) <= 4200:
        raise ValueError(f"Unexpected Divo steering wheel selection ({len(selected)} faces)")
    print("Divo steering wheel:", len(selected), "faces")
    pivot = Vector((-.39115, .529, .812))
    steering = body.copy()
    steering.data = me.copy()
    bpy.context.scene.collection.objects.link(steering)
    steering.name = steering.data.name = "SteeringWheel"
    for obj in (steering, body):
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if (f.index in selected) != (obj == steering)],
                         context="FACES")
        bm.to_mesh(obj.data)
        bm.free()
        obj.data.update()
    steering.data.transform(Matrix.Translation(-pivot) @ mw)
    steering.matrix_world = Matrix.Translation(pivot)
    bpy.context.view_layer.objects.active = steering
    bpy.ops.object.material_slot_remove_unused()
    return pivot


def main() -> None:
    print("=== Building Bugatti Divo canonical GLB ===")
    bpy.ops.wm.open_mainfile(filepath=str(SOURCE_BLEND))

    # 1. Remove non-mesh scene items (point/area lights, cameras, etc.) and keep only vehicle meshes.
    for o in list(bpy.data.objects):
        if o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)
        elif o.name not in bpy.context.scene.collection.objects:
            bpy.context.scene.collection.objects.link(o)

    for c in list(bpy.data.collections):
        bpy.data.collections.remove(c)

    # Record raw source tri count before deduplication/optimization
    source_meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    source_tris_raw = count_tris(source_meshes)

    # Drop duplicate inner cabin glass ("19" cabin polygons) to avoid double-alpha z-fighting;
    # keep "19" front projector lens elements if desired (handled below).

    # 2. Rotate 180 deg around Z so source (-Y front, +Z up, +X left, -X right) becomes
    #    canonical Blender pre-export space (+Y front, +Z up, -X left, +X right), then apply
    #    location/rotation/scale. Because every source mesh has negative uniform scale (-10.15..-11.23),
    #    transform_apply(scale=True) automatically restores proper outward triangle winding.
    rot_z_180 = Matrix.Rotation(math.radians(180.0), 4, "Z")
    for o in source_meshes:
        world = rot_z_180 @ o.matrix_world.copy()
        o.parent = None
        o.matrix_world = world
    bpy.context.view_layer.update()

    for o in source_meshes:
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        clear_corrupt_normals_and_smooth(o, sharp_angle_deg=42.0)
    bpy.context.view_layer.update()

    # 3. Scale uniformly to real-world Bugatti Divo length (4.641 m) and normalize ground/center.
    #    Note: source meshes are at ~10.15 units per meter (~46.97 units long).
    raw_min, raw_max = mesh_world_bounds(source_meshes)
    raw_len = raw_max.y - raw_min.y
    scale_factor = TARGET_LENGTH_M / raw_len
    scale_mat = Matrix.Scale(scale_factor, 4)
    for o in source_meshes:
        o.data.transform(scale_mat)
    bpy.context.view_layer.update()

    # Ground lowest tire vertex (objects "4" and "5") at Z = 0.0 and center X / Y on full car bounds
    wheel_src_objs = [bpy.data.objects[FRONT_WHEEL_OBJ], bpy.data.objects[REAR_WHEEL_OBJ]]
    tire_min, _ = mesh_world_bounds(wheel_src_objs)
    sc_min, sc_max = mesh_world_bounds(source_meshes)
    offset = Vector((
        -(sc_min.x + sc_max.x) * 0.5,
        -(sc_min.y + sc_max.y) * 0.5,
        -tire_min.z,
    ))
    offset_mat = Matrix.Translation(offset)
    for o in source_meshes:
        o.data.transform(offset_mat)
    bpy.context.view_layer.update()

    # Deduplicate exact coplanar duplicate triangles on wheels ("4", "5") and double-sided calipers ("8", "9")
    dedup_removed = 0
    for wn in (FRONT_WHEEL_OBJ, REAR_WHEEL_OBJ):
        dedup_removed += deduplicate_faces(bpy.data.objects[wn], drop_opposite_dups=False)
    for cn in ("8", "9"):
        dedup_removed += deduplicate_faces(bpy.data.objects[cn], drop_opposite_dups=True)
    print(f"Removed {dedup_removed} duplicate wheel/caliper triangles")

    with tempfile.TemporaryDirectory(prefix="divo_tex_") as tmp_str:
        tmp_dir = Path(tmp_str)

        # 4. Resolve and pack supplied external textures from textures/
        #    Note: supplied NinjaRipper PNGs already match the Blend UV orientation without V-flip.
        tex_lamp_color = load_and_optimize_image("1.png", tmp_dir, max_dim=512, as_jpeg=True, jpeg_quality=92)
        tex_badges = load_and_optimize_image("2.png", tmp_dir, max_dim=512, as_jpeg=True, jpeg_quality=92)
        tex_trim_grille = load_and_optimize_image("3.png", tmp_dir, max_dim=128, as_jpeg=False)
        tex_wheel = load_and_optimize_image("4+5.png", tmp_dir, max_dim=1024, as_jpeg=True, jpeg_quality=90)
        tex_wheel_rough = load_and_optimize_image(
            "4+5.1.png",
            tmp_dir,
            max_dim=512,
            as_jpeg=True,
            jpeg_quality=85,
            colorspace="Non-Color",
            channel_to_roughness=(1, 0.52, 0.86, True),
        )
        tex_carbon = load_and_optimize_image("6+7+14+15+16.png", tmp_dir, max_dim=256, as_jpeg=False)
        tex_carbon_rough = load_and_optimize_image(
            "6+7+14+15+16.1.png",
            tmp_dir,
            max_dim=256,
            as_jpeg=True,
            jpeg_quality=88,
            colorspace="Non-Color",
            channel_to_roughness=(1, 0.20, 0.48, True),
        )
        tex_interior = load_and_optimize_image("18.png", tmp_dir, max_dim=512, as_jpeg=True, jpeg_quality=90)
        tex_interior_rough = load_and_optimize_image(
            "18.1.png",
            tmp_dir,
            max_dim=512,
            as_jpeg=True,
            jpeg_quality=85,
            colorspace="Non-Color",
            channel_to_roughness=(1, 0.42, 0.84, True),
        )

        # 5. Author clean canonical PBR materials
        mat_body_paint = make_pbr_material(
            "BodyPaint",
            base_color=(0.34, 0.40, 0.46, 1.0),  # Bugatti Divo Titanium Silver-Blue Metallic
            metallic=0.72,
            roughness=0.18,
            coat_weight=1.0,
            coat_roughness=0.04,
        )
        mat_carbon_ext = make_pbr_material(
            "CarbonWeave_Exterior",
            base_image=tex_carbon,
            roughness_image=tex_carbon_rough,
            metallic=0.18,
            roughness=0.32,
            coat_weight=0.85,
            coat_roughness=0.06,
        )
        mat_carbon_int = make_pbr_material(
            "CarbonWeave_Interior",
            base_image=tex_carbon,
            metallic=0.08,
            roughness=0.45,
            coat_weight=0.20,
            coat_roughness=0.12,
        )
        mat_trim_grille = make_pbr_material(
            "Divo_TrimGrille",
            base_image=tex_trim_grille,
            metallic=0.26,
            roughness=0.46,
        )
        mat_badges = make_pbr_material(
            "Divo_Badges",
            base_image=tex_badges,
            metallic=0.55,
            roughness=0.22,
            coat_weight=0.75,
            coat_roughness=0.05,
        )
        mat_interior = make_pbr_material(
            "Divo_Interior",
            base_image=tex_interior,
            roughness_image=tex_interior_rough,
            metallic=0.08,
            roughness=0.62,
        )
        mat_dark_trim = make_pbr_material(
            "Divo_DarkTrim",
            base_color=(0.032, 0.035, 0.042, 1.0),
            metallic=0.32,
            roughness=0.28,
            coat_weight=0.55,
            coat_roughness=0.08,
        )
        mat_plate = make_pbr_material(
            "LicensePlate",
            base_color=(0.86, 0.88, 0.90, 1.0),
            metallic=0.12,
            roughness=0.35,
            coat_weight=0.25,
            coat_roughness=0.12,
        )
        mat_lamp_chrome = make_pbr_material(
            "Divo_LampChrome",
            base_image=tex_lamp_color,
            metallic=0.75,
            roughness=0.22,
            coat_weight=0.40,
            coat_roughness=0.06,
        )
        mat_headlight = make_pbr_material(
            "HeadlightEmissive",
            base_image=tex_lamp_color,
            metallic=0.12,
            roughness=0.14,
            emission_color=(0.92, 0.97, 1.0, 1.0),
            emission_strength=1.6,
        )
        mat_taillight = make_pbr_material(
            "TaillightEmissive",
            base_color=(0.90, 0.04, 0.03, 1.0),
            metallic=0.12,
            roughness=0.16,
            coat_weight=0.80,
            coat_roughness=0.05,
            emission_color=(1.0, 0.06, 0.03, 1.0),
            emission_strength=2.4,
        )
        mat_window_glass = make_pbr_material(
            "Glass_Windows",
            base_color=(0.03, 0.045, 0.065, 1.0),
            metallic=0.18,
            roughness=0.04,
            coat_weight=1.0,
            coat_roughness=0.02,
            alpha=0.52,
            blend_mode="BLEND",
            double_sided=False,
        )
        mat_lamp_glass = make_pbr_material(
            "Glass_LampLens",
            base_color=(0.88, 0.92, 0.96, 1.0),
            metallic=0.05,
            roughness=0.04,
            coat_weight=1.0,
            coat_roughness=0.02,
            alpha=0.22,
            blend_mode="BLEND",
            double_sided=False,
        )
        mat_wheel_tire = make_pbr_material(
            "Divo_Tire",
            base_image=tex_wheel,
            roughness_image=tex_wheel_rough,
            metallic=0.02,
            roughness=0.78,
        )
        mat_wheel_rim = make_pbr_material(
            "Divo_AlloyRim",
            base_image=tex_wheel,
            metallic=0.88,
            roughness=0.20,
            coat_weight=0.35,
            coat_roughness=0.08,
        )
        mat_wheel_rotor = make_pbr_material(
            "Divo_BrakeDisc",
            base_image=tex_wheel,
            metallic=0.82,
            roughness=0.32,
        )
        mat_caliper = make_pbr_material(
            "BrakeCaliper",
            base_color=(0.76, 0.025, 0.025, 1.0),  # Retains supplied vivid red caliper color
            metallic=0.35,
            roughness=0.18,
            coat_weight=1.0,
            coat_roughness=0.04,
        )

        # 6. Extract 4 separate wheels (Wheel_FL, Wheel_FR, Wheel_RL, Wheel_RR) by axle & X side,
        #    splitting connected tire/rim/rotor geometry cleanly via UV layout and pairing calipers.
        #    In canonical Blender space (+Y front, +Z up, -X left, +X right):
        #      FL: front ("5", "9", "11") with X < 0
        #      FR: front ("5", "9", "11") with X > 0
        #      RL: rear  ("4", "8", "10") with X < 0
        #      RR: rear  ("4", "8", "10") with X > 0
        front_w = bpy.data.objects[FRONT_WHEEL_OBJ]
        rear_w = bpy.data.objects[REAR_WHEEL_OBJ]
        front_cals = [bpy.data.objects[n] for n in FRONT_CALIPER_OBJS]
        rear_cals = [bpy.data.objects[n] for n in REAR_CALIPER_OBJS]

        wheel_specs = [
            ("FL", front_w, front_cals, lambda c: c.x < 0.0),
            ("FR", front_w, front_cals, lambda c: c.x > 0.0),
            ("RL", rear_w, rear_cals, lambda c: c.x < 0.0),
            ("RR", rear_w, rear_cals, lambda c: c.x > 0.0),
        ]

        wheel_parts: dict[str, dict[str, bpy.types.Object | None]] = {}
        for code, src_w, src_cals, x_pred in wheel_specs:
            tire_o = extract_submesh_by_predicate(
                src_w,
                f"_tmp_{code}_Tire",
                lambda c, u, v, xp=x_pred: xp(c) and classify_wheel_poly_uv(u, v) == "Tire",
                mat_wheel_tire,
            )
            rim_o = extract_submesh_by_predicate(
                src_w,
                f"_tmp_{code}_Rim",
                lambda c, u, v, xp=x_pred: xp(c) and classify_wheel_poly_uv(u, v) == "Rim",
                mat_wheel_rim,
            )
            rotor_o = extract_submesh_by_predicate(
                src_w,
                f"_tmp_{code}_BrakeRotor",
                lambda c, u, v, xp=x_pred: xp(c) and classify_wheel_poly_uv(u, v) == "BrakeRotor",
                mat_wheel_rotor,
            )
            cal_pieces = []
            for ci, cal_src in enumerate(src_cals):
                piece = extract_submesh_by_predicate(
                    cal_src,
                    f"_tmp_{code}_Cal_{ci}",
                    lambda c, u, v, xp=x_pred: xp(c),
                    mat_caliper,
                )
                if piece is not None:
                    cal_pieces.append(piece)
            cal_o = join_objects(cal_pieces, f"_tmp_{code}_BrakeCaliper") if cal_pieces else None
            if cal_o is not None:
                fix_caliper_normals(cal_o)

            if tire_o is None or rim_o is None:
                raise RuntimeError(f"Failed to extract Tire/Rim geometry for Wheel_{code}")

            wheel_parts[code] = {
                "Tire": tire_o,
                "Rim": rim_o,
                "BrakeRotor": rotor_o,
                "BrakeCaliper": cal_o,
            }

        # Remove original combined axle wheel & caliper objects
        for name in WHEEL_SOURCE_OBJS:
            if name in bpy.data.objects:
                bpy.data.objects.remove(bpy.data.objects[name], do_unlink=True)

        # 7. Split lamp object "1" into HeadlightEmissive / TaillightEmissive / Divo_LampChrome,
        #    and split outer glass "20" into Glass_Windows / Glass_LampLens (dropping duplicate inner "19" cabin glass).
        body_objs: list[bpy.types.Object] = []

        obj1 = bpy.data.objects["1"]
        # In canonical Blender space (+Y front, -Y rear):
        #   Front headlights sit at Y > +1.30 m; Rear 3D OLED taillights sit at Y < -1.80 m.
        #   Bright LED emitter swatches in 1.png are at u > 0.80 & v > 0.90 (or bottom-right LED bar u > 0.80 & v < 0.45).
        def is_bright_led_uv(u: float, v: float) -> bool:
            return (u > 0.80 and v > 0.90 and not (0.87 <= u <= 0.935)) or (u > 0.80 and v < 0.45)

        o1_head = extract_submesh_by_predicate(
            obj1, "_tmp_Headlights", lambda c, u, v: c.y > 1.30 and is_bright_led_uv(u, v), mat_headlight
        )
        o1_tail = extract_submesh_by_predicate(
            obj1, "_tmp_Taillights", lambda c, u, v: c.y < -1.80 and is_bright_led_uv(u, v), mat_taillight
        )
        o1_chrome = extract_submesh_by_predicate(
            obj1,
            "_tmp_LampChrome",
            lambda c, u, v: not ((c.y > 1.30 or c.y < -1.80) and is_bright_led_uv(u, v)),
            mat_lamp_chrome,
        )
        bpy.data.objects.remove(obj1, do_unlink=True)
        for o in (o1_head, o1_tail, o1_chrome):
            if o is not None:
                body_objs.append(o)

        # Keep "19" front inner headlight lens emitters as HeadlightEmissive; drop inner cabin glass duplicate
        obj19 = bpy.data.objects["19"]
        o19_front_leds = extract_submesh_by_predicate(
            obj19, "_tmp_HeadlightProjectors", lambda c, u, v: c.y > 1.30, mat_headlight
        )
        bpy.data.objects.remove(obj19, do_unlink=True)
        if o19_front_leds is not None:
            body_objs.append(o19_front_leds)

        # Split outer glass "20" into cabin windows vs front/rear lamp lenses
        obj20 = bpy.data.objects["20"]
        o20_win = extract_submesh_by_predicate(
            obj20, "_tmp_WindowGlass", lambda c, u, v: -1.50 <= c.y <= 1.25, mat_window_glass
        )
        o20_lamp = extract_submesh_by_predicate(
            obj20, "_tmp_LampGlass", lambda c, u, v: c.y > 1.25 or c.y < -1.50, mat_lamp_glass
        )
        bpy.data.objects.remove(obj20, do_unlink=True)
        for o in (o20_win, o20_lamp):
            if o is not None:
                body_objs.append(o)

        # Assign clean canonical PBR materials to the remaining body meshes
        body_mat_by_obj = {
            "17": mat_body_paint,
            "16": mat_carbon_ext,
            "6": mat_carbon_ext,
            "7": mat_carbon_int,
            "14": mat_carbon_int,
            "15": mat_carbon_int,
            "3": mat_trim_grille,
            "2": mat_badges,
            "18": mat_interior,
            "12": mat_dark_trim,
            "13": mat_plate,
        }
        wheel_obj_set = {o for d in wheel_parts.values() for o in d.values() if o is not None}
        already_collected = set(body_objs) | wheel_obj_set
        for o in list(bpy.data.objects):
            if o.type != "MESH" or o in already_collected:
                continue
            mat = body_mat_by_obj.get(o.name)
            if mat is None:
                raise RuntimeError(f"Unexpected unhandled mesh object in divo.blend: {o.name}")
            o.data.materials.clear()
            o.data.materials.append(mat)
            for poly in o.data.polygons:
                poly.material_index = 0
                poly.use_smooth = True
            body_objs.append(o)

        # 8. Compute exact symmetric axle pivots from Tire vertex bounds BEFORE decimation
        pre_pivots: dict[str, tuple[Vector, float, float, float]] = {}
        for code in ("FL", "FR", "RL", "RR"):
            t_min, t_max = mesh_world_bounds([wheel_parts[code]["Tire"]])
            pre_pivots[code] = (
                (t_min + t_max) * 0.5,
                (t_max.z - t_min.z) * 0.5,
                t_max.x - t_min.x,
                t_min.z,
            )
        for left_c, right_c in (("FL", "FR"), ("RL", "RR")):
            lp, lr, lw, lz = pre_pivots[left_c]
            rp, rr, rw, rz = pre_pivots[right_c]
            ax_x = 0.5 * (abs(lp.x) + abs(rp.x))
            ax_y = 0.5 * (lp.y + rp.y)
            ax_z = 0.5 * (lp.z + rp.z)
            pre_pivots[left_c] = (Vector((-ax_x, ax_y, ax_z)), 0.5 * (lr + rr), 0.5 * (lw + rw), min(lz, rz))
            pre_pivots[right_c] = (Vector((ax_x, ax_y, ax_z)), 0.5 * (lr + rr), 0.5 * (lw + rw), min(lz, rz))

        # 9. Apply gentle targeted decimation to dense secondary geometry
        for o in body_objs:
            ratio = BODY_DECIMATE_BY_OBJ.get(o.name, 1.0)
            if ratio < 0.99:
                decimate_object(o, ratio)
            clear_corrupt_normals_and_smooth(o, sharp_angle_deg=42.0)
        for code in ("FL", "FR", "RL", "RR"):
            if wheel_parts[code]["Rim"] is not None:
                decimate_object(wheel_parts[code]["Rim"], WHEEL_RIM_DECIMATE)
            for sub_k in ("Tire", "Rim", "BrakeRotor"):
                so = wheel_parts[code][sub_k]
                if so is not None:
                    clear_corrupt_normals_and_smooth(so, sharp_angle_deg=38.0)

        # 10. Assemble canonical hierarchy: Body + Wheel_FL/FR/RL/RR pivot parents
        body_mesh = join_objects(body_objs, "Body")
        steering_pivot = split_steering(body_mesh)

        wheel_hubs: dict[str, bpy.types.Object] = {}
        for code in ("FL", "FR", "RL", "RR"):
            pivot, _, _, _ = pre_pivots[code]
            hub = bpy.data.objects.new(f"Wheel_{code}", None)
            hub.empty_display_type = "PLAIN_AXES"
            hub.empty_display_size = 0.25
            bpy.context.scene.collection.objects.link(hub)
            hub.location = pivot
            wheel_hubs[code] = hub

            for sub_kind in ("Tire", "Rim", "BrakeRotor", "BrakeCaliper"):
                so = wheel_parts[code][sub_kind]
                if so is None:
                    continue
                so.data.transform(Matrix.Translation(-pivot))
                so.name = f"Wheel_{code}_{sub_kind}"
                so.data.name = so.name
                ensure_active_uv(so)
                so.parent = hub
                so.location = (0.0, 0.0, 0.0)

        bpy.context.view_layer.update()

        wheel_meta: dict[str, Any] = {}
        for code in ("FL", "FR", "RL", "RR"):
            pivot, radius, width, _ = pre_pivots[code]
            t_min_after, _ = mesh_world_bounds([wheel_parts[code]["Tire"]])
            wheel_meta[code] = {
                "center_gltf": blender_to_gltf_vec(pivot),
                "center_blender": [round(float(pivot.x), 5), round(float(pivot.y), 5), round(float(pivot.z), 5)],
                "radius_m": round(float(radius), 5),
                "width_m": round(float(width), 5),
                "ground_contact_y_gltf": round(float(t_min_after.z), 5),
            }

        # Clear fake users on unused source materials (e.g. Grease Pencil "Dots Stroke") before purge
        used_mats = {
            m
            for o in bpy.data.objects
            if o.type == "MESH" and o.data
            for m in o.data.materials
            if m is not None
        }
        for m in list(bpy.data.materials):
            if m not in used_mats:
                m.use_fake_user = False

        # Purge all unused legacy materials, images, textures, meshes
        bpy.ops.outliner.orphans_purge(do_local_ids=True, do_linked_ids=True, do_recursive=True)

        final_meshes = [o for o in bpy.data.objects if o.type == "MESH"]
        f_min, f_max = mesh_world_bounds(final_meshes)
        final_tris = count_tris(final_meshes)
        final_verts = sum(len(o.data.vertices) for o in final_meshes)

        # 11. Export canonical GLB
        OUTPUT_GLB.parent.mkdir(parents=True, exist_ok=True)
        bpy.ops.export_scene.gltf(
            filepath=str(OUTPUT_GLB),
            export_format="GLB",
            export_yup=True,
            export_apply=True,
            export_texcoords=True,
            export_normals=True,
            export_tangents=False,
            export_materials="EXPORT",
            export_image_format="AUTO",
            export_jpeg_quality=90,
            export_cameras=False,
            export_lights=False,
        )

        glb_bytes = OUTPUT_GLB.stat().st_size

        # 12. Write divo_metadata.json matching amggt3/carrera4s schema
        metadata = {
            "id": "divo",
            "display_name": "Bugatti Divo",
            "source_asset": str(SOURCE_BLEND.relative_to(REPO_ROOT)).replace("\\", "/"),
            "output_glb": str(OUTPUT_GLB.relative_to(REPO_ROOT)).replace("\\", "/"),
            "coordinate_system": {
                "gltf_forward": "-Z",
                "gltf_up": "+Y",
                "gltf_right": "+X",
                "units": "meters",
                "ground_y": 0.0,
                "centered_xz": True,
            },
            "dimensions_m": {
                "width_x": round(float(f_max.x - f_min.x), 4),
                "length_z": round(float(f_max.y - f_min.y), 4),
                "height_y": round(float(f_max.z - f_min.z), 4),
                "wheelbase_m": round(float(wheel_meta["FL"]["center_blender"][1] - wheel_meta["RL"]["center_blender"][1]), 4),
                "front_track_m": round(float(wheel_meta["FR"]["center_blender"][0] - wheel_meta["FL"]["center_blender"][0]), 4),
                "rear_track_m": round(float(wheel_meta["RR"]["center_blender"][0] - wheel_meta["RL"]["center_blender"][0]), 4),
                "applied_uniform_scale_from_blend": round(float(scale_factor), 5),
            },
            "bounds_gltf": {
                "min": [round(float(f_min.x), 4), round(float(f_min.z), 4), round(float(-f_max.y), 4)],
                "max": [round(float(f_max.x), 4), round(float(f_max.z), 4), round(float(-f_min.y), 4)],
            },
            "nodes": {
                "body": "Body",
                "steering_wheel": "SteeringWheel",
                "steering_center_gltf": blender_to_gltf_vec(steering_pivot),
                "wheels": ["Wheel_FL", "Wheel_FR", "Wheel_RL", "Wheel_RR"],
                "wheel_children": ["Tire", "Rim", "BrakeRotor", "BrakeCaliper"],
            },
            "materials": {
                "body_paint": "BodyPaint",
                "glass": ["Glass_Windows", "Glass_LampLens"],
                "headlights": ["HeadlightEmissive"],
                "taillights": ["TaillightEmissive"],
                "all_materials": sorted(m.name for m in used_mats),
            },
            "wheels": wheel_meta,
            "camera_anchors_gltf": {
                "chase": [0.0, 2.38, 6.25],
                "hood": [0.0, 0.96, -1.05],
                "cockpit": [-0.39, 1.02, 0.08],
                "cinematic_offset": [5.2, 3.1, 5.2],
                "look_height": 0.78,
            },
            "exhaust_tips_gltf": [
                [-0.22, 0.27, 2.28, 0.042],
                [-0.08, 0.27, 2.28, 0.042],
                [0.08, 0.27, 2.28, 0.042],
                [0.22, 0.27, 2.28, 0.042],
            ],
            "geometry_stats": {
                "source_tris": source_tris_raw,
                "duplicate_wheel_caliper_tris_removed": dedup_removed,
                "exported_tris": final_tris,
                "exported_verts": final_verts,
                "glb_size_bytes": glb_bytes,
                "glb_size_mb": round(glb_bytes / (1024 * 1024), 3),
                "embedded_images": len([i for i in bpy.data.images if i.users > 0 and i.packed_file is not None]),
            },
            "textures_resolved": {
                "Divo_LampChrome/HeadlightEmissive": "textures/1.png (512px JPEG embedded)",
                "Divo_Badges": "textures/2.png (512px JPEG embedded)",
                "Divo_TrimGrille": "textures/3.png (64x32 PNG embedded)",
                "Divo_Tire/Divo_AlloyRim/Divo_BrakeDisc": "textures/4+5.png (1024px JPEG embedded) + textures/4+5.1.png (512px roughness derived)",
                "CarbonWeave_Exterior/Interior": "textures/6+7+14+15+16.png (128px PNG embedded) + textures/6+7+14+15+16.1.png (128px roughness derived)",
                "Divo_Interior": "textures/18.png (512px JPEG embedded) + textures/18.1.png (512px roughness derived)",
            },
            "limitations": [
                "Source divo.blend stored world coordinates at ~10.15 units per meter with negative uniform object scales (-10.15..-11.23), -Y forward, and corrupted NinjaRipper custom split normals; rotated 180 deg Z, applied transforms to restore outward triangle winding, cleared custom split normals with angle-based smooth/sharp shading, and scaled uniformly by ~0.09881 to real Bugatti Divo length 4.641 m.",
                "Excluded scene point/area lights and the duplicate inner cabin glass mesh (object '19' cabin layer) to prevent double-alpha sorting artifacts while keeping front projector lenses.",
                "Source combined axle wheel meshes ('4' rear, '5' front) and brake calipers ('8'+'10' rear, '9'+'11' front) were deduplicated and split by axle, left/right side, and UV region into Wheel_FL/FR/RL/RR pivot hubs with Tire, Rim, BrakeRotor, and BrakeCaliper children.",
                "The original steering wheel was extracted from the interior and carbon trim islands at the inclined column pivot.",
                "Supplied .1.png maps were converted to glTF roughness channels rather than raw normal maps because their RGB channels encode material/gloss masks rather than tangent-space normals.",
            ],
        }
        METADATA_JSON.parent.mkdir(parents=True, exist_ok=True)
        METADATA_JSON.write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")

        print(f"EXPORTED: {OUTPUT_GLB} ({metadata['geometry_stats']['glb_size_mb']} MB, {final_tris} tris)")
        print(f"WROTE: {METADATA_JSON}")


if __name__ == "__main__":
    main()
