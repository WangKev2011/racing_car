"""Convert the supplied Lamborghini V12 Vision Gran Turismo Blender scene into a canonical game-ready GLB.

Source:
  Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/future-is-our-legacy/source/FUTUR IS LEGACY.blend
  Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/future-is-our-legacy/textures/

Outputs:
  Unreal/ApexInfinite/SourceArt/Models/vehicles/legacy.glb
  Unreal/ApexInfinite/SourceArt/ReplacementPipeline/legacy_metadata.json

Canonical conventions:
  - Metric scale (meters; uniformly scaled to real Lambo V12 Vision GT length 4.80 m),
    ground at glTF y = 0, centered on glTF x / z
  - glTF orientation: -Z front, +Y up, +X passenger/right (-X driver/left)
  - Blender pre-export orientation (export_yup=True): +Y front, +Z up, +X right
  - Separate wheel pivot parents Wheel_FL, Wheel_FR, Wheel_RL, Wheel_RR centered at axles
    with child Tire, Rim, BrakeRotor, BrakeCaliper meshes
  - Primary body geometry named Body
  - Primary body paint material named BodyPaint
  - Resolved external textures from textures/ embedded in GLB, standard glTF 2.0 PBR

Scene isolation notes:
  - The source .blend contains an artistic mirror composition with an upside-down reflected
    Terzo Millennio car below Z = 0 (chassis_carpaint02_LOD2), a 27.4 m studio mirror disc
    (Circle.005), a trophy/emblem object with a +17 m origin offset (Gran_Turismo_trophy.001),
    empty 0-tri placeholders (Cube.001, wheelFR_tire_tires_LOD2), and animation empties.
  - This builder isolates strictly the upright Lamborghini V12 Vision Gran Turismo mesh
    islands in evaluated world space, fixes inverted open-sheet face normals, separates the
    4 real wheel assemblies (including stationary brake calipers), resolves all available
    external textures, and normalizes scale/orientation/grounding.

Run with:
  blender -b --disable-autoexec -P Unreal/ApexInfinite/SourceArt/ReplacementPipeline/build_legacy.py
"""
from __future__ import annotations

import json
import math
import tempfile
from collections import defaultdict, deque
from pathlib import Path
from typing import Any

import bmesh
import bpy
from mathutils import Matrix, Vector

REPO_ROOT = Path(__file__).resolve().parents[4]
SOURCE_DIR = (
    REPO_ROOT
    / "Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/future-is-our-legacy"
)
SOURCE_BLEND = SOURCE_DIR / "source/FUTUR IS LEGACY.blend"
TEXTURES_DIR = SOURCE_DIR / "textures"
OUTPUT_GLB = REPO_ROOT / "Unreal/ApexInfinite/SourceArt/Models/vehicles/legacy.glb"
METADATA_JSON = Path(__file__).resolve().parent / "legacy_metadata.json"

# Real-world Lamborghini Lambo V12 Vision Gran Turismo overall length in meters
# (built on the Aventador/Sian 2.70 m wheelbase architecture -> ~4.80 m L x 2.10 m W x 0.97 m H).
TARGET_LENGTH_M = 4.80

# Non-vehicle / reflection / studio / trophy / empty placeholder objects to exclude.
EXCLUDE_OBJECTS = {
    "chassis_carpaint02_LOD2",   # Upside-down reflected Terzo Millennio below Z = 0
    "Circle.005",                # 27.4 m studio mirror ground disc
    "Gran_Turismo_trophy.001",   # Trophy/endplate object with +17.06 m origin offset
    "Cube.001",                  # 0-tri empty mesh
    "wheelFR_tire_tires_LOD2",   # 0-tri placeholder mesh
}

# Tight evaluated world-space envelope of the upright V12 Vision GT in source coordinates
# (used to guarantee no detached or reflected islands ever survive into the output).
SOURCE_UPRIGHT_MIN = Vector((-1.05, -1.15, -0.05))
SOURCE_UPRIGHT_MAX = Vector((1.05, 3.40, 0.98))

# Gentle UV/material-delimited COLLAPSE decimation for the 585k-tri source wheels.
# Tires (~2k tris/wheel) and Body (~68k tris total) stay at full detail (1.0).
WHEEL_RIM_DECIMATE = 0.20
WHEEL_ROTOR_DECIMATE = 0.30
WHEEL_CALIPER_DECIMATE = 0.35

# Objects whose source normals are already consistently outward-facing manifold/folded shells
# (skipping open-sheet flip avoids flipping thin folded fenders based on wheel-arch backing area).
SKIP_OPEN_SHEET_FLIP = {"Cube.003"}


def blender_to_gltf_vec(v: Vector) -> list[float]:
    """Convert Blender (+Y front, +Z up, +X right) to glTF (-Z front, +Y up, +X right)."""
    return [round(float(v.x), 5), round(float(v.z), 5), round(float(-v.y), 5)]


def mesh_world_bounds(objs: list[bpy.types.Object]) -> tuple[Vector, Vector]:
    """Compute exact world-space AABB from transformed vertex positions (not local bound_box)."""
    mn = Vector((1e18, 1e18, 1e18))
    mx = Vector((-1e18, -1e18, -1e18))
    for o in objs:
        if o.type != "MESH" or not o.data or not o.data.vertices:
            continue
        mw = o.matrix_world
        for v in o.data.vertices:
            p = mw @ v.co
            if p.x < mn.x:
                mn.x = p.x
            if p.y < mn.y:
                mn.y = p.y
            if p.z < mn.z:
                mn.z = p.z
            if p.x > mx.x:
                mx.x = p.x
            if p.y > mx.y:
                mx.y = p.y
            if p.z > mx.z:
                mx.z = p.z
    return mn, mx


def count_tris(objs: list[bpy.types.Object]) -> int:
    total = 0
    for o in objs:
        if o.type == "MESH" and o.data:
            total += sum(max(0, len(p.vertices) - 2) for p in o.data.polygons)
    return total


def ensure_single_uv(obj: bpy.types.Object) -> None:
    """Keep only the primary active UV layer, renamed to 'UVMap', so joining never drops UVs."""
    if obj.type != "MESH" or not obj.data:
        return
    uvs = obj.data.uv_layers
    if len(uvs) == 0:
        uvs.new(name="UVMap")
    else:
        active_idx = uvs.active_index if 0 <= uvs.active_index < len(uvs) else 0
        keep_name = uvs[active_idx].name
        for u in list(uvs):
            if u.name != keep_name:
                uvs.remove(u)
    uvs[0].name = "UVMap"
    uvs.active_index = 0
    uvs[0].active = True
    uvs[0].active_render = True


def load_and_optimize_image(
    filename: str,
    tmp_dir: Path,
    max_dim: int,
    as_jpeg: bool,
    jpeg_quality: int = 88,
    colorspace: str = "sRGB",
) -> bpy.types.Image:
    """Load a supplied texture from textures/, resize if needed, and pack cleanly."""
    src = TEXTURES_DIR / filename
    if not src.exists():
        raise FileNotFoundError(f"Missing expected Lamborghini texture: {src}")
    img = bpy.data.images.load(str(src), check_existing=False)
    w, h = img.size[0], img.size[1]
    if max(w, h) > max_dim:
        scale = max_dim / float(max(w, h))
        w = max(16, int(round(w * scale)))
        h = max(16, int(round(h * scale)))
        img.scale(w, h)

    safe_name = "".join(c if c.isalnum() or c in "_-" else "_" for c in Path(filename).stem)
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
    base_tint: tuple[float, float, float, float] | None = None,
    metallic: float = 0.0,
    roughness: float = 0.5,
    coat_weight: float = 0.0,
    coat_roughness: float = 0.04,
    alpha: float = 1.0,
    use_image_alpha: bool = False,
    emission_color: tuple[float, float, float, float] | None = None,
    emission_strength: float = 0.0,
    blend_mode: str = "OPAQUE",
    double_sided: bool = False,
) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (420, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (120, 0)
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = coat_weight
        bsdf.inputs["Coat Roughness"].default_value = coat_roughness

    tex_node = None
    if base_image is not None:
        tex_node = nt.nodes.new("ShaderNodeTexImage")
        tex_node.location = (-360, 160)
        tex_node.image = base_image
        if base_tint is not None:
            mix = nt.nodes.new("ShaderNodeMix")
            mix.data_type = "RGBA"
            mix.blend_type = "MULTIPLY"
            mix.location = (-120, 160)
            mix.inputs["Factor"].default_value = 1.0
            mix.inputs["B"].default_value = base_tint
            nt.links.new(tex_node.outputs["Color"], mix.inputs["A"])
            nt.links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])
        else:
            nt.links.new(tex_node.outputs["Color"], bsdf.inputs["Base Color"])
    elif base_color is not None:
        bsdf.inputs["Base Color"].default_value = base_color

    if use_image_alpha and tex_node is not None:
        nt.links.new(tex_node.outputs["Alpha"], bsdf.inputs["Alpha"])
    else:
        bsdf.inputs["Alpha"].default_value = alpha

    if emission_strength > 0.0 and emission_color is not None:
        bsdf.inputs["Emission Color"].default_value = emission_color
        bsdf.inputs["Emission Strength"].default_value = emission_strength

    if hasattr(mat, "blend_method"):
        mat.blend_method = (
            "BLEND" if blend_mode == "BLEND" else ("CLIP" if blend_mode == "CLIP" else "OPAQUE")
        )
    if hasattr(mat, "surface_render_method"):
        mat.surface_render_method = "BLENDED" if blend_mode == "BLEND" else "DITHERED"
    mat.use_backface_culling = not double_sided
    return mat


def fix_object_normals_world(obj: bpy.types.Object, is_wheel: bool = False) -> None:
    """Fix inverted face winding per connected island on an object whose transform is already applied.

    For closed manifold islands, bmesh.ops.recalc_face_normals orients all faces outward.
    For open-sheet islands (common in the artist's Plane*/Circle/rim-accent geometry), we
    make normals mutually consistent and orient the sheet outward relative to the car spine
    (or wheel outward X axis for rim face accents).
    """
    me = obj.data
    if not me or len(me.polygons) == 0:
        return
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    bm.edges.ensure_lookup_table()

    visited = [False] * len(bm.faces)
    for idx, f in enumerate(bm.faces):
        f.index = idx

    def outward_ref(p: Vector, mat_name: str) -> Vector:
        if is_wheel:
            if mat_name == "Material.031":
                return Vector((1.0 if p.x >= 0.0 else -1.0, 0.0, 0.0))
            # Wheel radial + outward X
            wy = -0.006 if p.y < 1.2 else 2.4333
            wz = 0.3035 if p.y < 1.2 else 0.3292
            wx = (0.734 if p.y < 1.2 else 0.782) * (1.0 if p.x >= 0.0 else -1.0)
            d = p - Vector((wx, wy, wz))
            return d.normalized() if d.length > 1e-4 else Vector((1.0 if p.x >= 0.0 else -1.0, 0.0, 0.0))
        # Upper horizontal aero wing / roof panels face +Z
        if p.z > 0.78 and p.y > 2.4:
            return Vector((0.0, 0.0, 1.0))
        # Car interior spine in source coordinates: X=0, Y in [-0.55, 2.75], Z=0.30
        sy = max(-0.55, min(2.75, p.y))
        d = p - Vector((0.0, sy, 0.30))
        return d.normalized() if d.length > 1e-4 else Vector((0.0, 0.0, 1.0))

    mat_names = [m.name if m else "" for m in me.materials]
    allow_open_flip = obj.name not in SKIP_OPEN_SHEET_FLIP

    for start_f in bm.faces:
        if visited[start_f.index]:
            continue
        comp: list[bmesh.types.BMFace] = []
        q = deque([start_f])
        visited[start_f.index] = True
        while q:
            cf = q.popleft()
            comp.append(cf)
            for e in cf.edges:
                for nf in e.link_faces:
                    if not visited[nf.index]:
                        visited[nf.index] = True
                        q.append(nf)

        bmesh.ops.recalc_face_normals(bm, faces=comp)

        # Check if component is an open sheet (has boundary edges)
        is_open = any(e.is_boundary for f in comp for e in f.edges)
        if is_open and allow_open_flip:
            mname = mat_names[comp[0].material_index] if comp[0].material_index < len(mat_names) else ""
            dot_sum = 0.0
            for f in comp:
                area = f.calc_area()
                ref = outward_ref(f.calc_center_median(), mname)
                dot_sum += area * f.normal.dot(ref)
            if dot_sum < 0.0:
                bmesh.ops.reverse_faces(bm, faces=comp)
        elif not is_open and obj.name == "Cube":
            # Thin rear-wing flap blades on Cube can occasionally invert during recalc;
            # verify the highest face on the blade points +Z.
            top_f = max(comp, key=lambda f: f.calc_center_median().z)
            if top_f.calc_center_median().z > 0.80 and top_f.normal.z < -0.3:
                bmesh.ops.reverse_faces(bm, faces=comp)

    bm.normal_update()
    # For wheel outer machined face strips (Material.031) and flat outer gold face inlays,
    # ensure every face pointing inward along X is flipped outward (single-sided UE compatibility).
    if is_wheel:
        to_flip = []
        for f in bm.faces:
            mname = mat_names[f.material_index] if f.material_index < len(mat_names) else ""
            c = f.calc_center_median()
            out_x = 1.0 if c.x >= 0.0 else -1.0
            if mname == "Material.031" and f.normal.x * out_x < -0.15:
                to_flip.append(f)
        if to_flip:
            bmesh.ops.reverse_faces(bm, faces=to_flip)
            bm.normal_update()

    bm.to_mesh(me)
    bm.free()
    me.update()


def filter_islands_in_envelope(
    obj: bpy.types.Object, mn_env: Vector, mx_env: Vector
) -> int:
    """Remove any connected mesh island lying outside [mn_env, mx_env] (world space, transform applied)."""
    me = obj.data
    if not me or len(me.polygons) == 0:
        return 0
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    for i, f in enumerate(bm.faces):
        f.index = i
    visited = [False] * len(bm.faces)
    to_delete: list[bmesh.types.BMFace] = []
    removed_islands = 0

    for sf in bm.faces:
        if visited[sf.index]:
            continue
        comp: list[bmesh.types.BMFace] = []
        q = deque([sf])
        visited[sf.index] = True
        while q:
            cf = q.popleft()
            comp.append(cf)
            for v in cf.verts:
                for nf in v.link_faces:
                    if not visited[nf.index]:
                        visited[nf.index] = True
                        q.append(nf)
        outside = False
        for f in comp:
            for v in f.verts:
                co = v.co
                if (
                    co.x < mn_env.x or co.x > mx_env.x
                    or co.y < mn_env.y or co.y > mx_env.y
                    or co.z < mn_env.z or co.z > mx_env.z
                ):
                    outside = True
                    break
            if outside:
                break
        if outside:
            removed_islands += 1
            to_delete.extend(comp)

    if to_delete:
        bmesh.ops.delete(bm, geom=to_delete, context="FACES")
        bm.to_mesh(me)
        me.update()
    bm.free()
    return removed_islands


def decimate_object(obj: bpy.types.Object, ratio: float) -> None:
    if ratio >= 0.99 or obj.type != "MESH" or not obj.data or len(obj.data.polygons) < 40:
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
        ensure_single_uv(o)
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    out = bpy.context.view_layer.objects.active
    out.name = name
    out.data.name = name
    ensure_single_uv(out)
    return out


def build_mesh_from_poly_indices(
    src_me: bpy.types.Mesh,
    poly_indices: list[int],
    new_name: str,
    mat_remap: dict[str, bpy.types.Material],
) -> bpy.types.Object | None:
    """Create a standalone mesh object from selected polygons of a world-applied mesh."""
    if not poly_indices:
        return None
    has_uv = len(src_me.uv_layers) > 0
    src_uv = src_me.uv_layers[0].data if has_uv else None

    vert_map: dict[int, int] = {}
    new_verts: list[tuple[float, float, float]] = []
    new_faces: list[tuple[int, ...]] = []
    face_mats: list[str] = []
    loop_uvs: list[tuple[float, float]] = []

    for pi in poly_indices:
        p = src_me.polygons[pi]
        m = src_me.materials[p.material_index] if p.material_index < len(src_me.materials) else None
        mname = m.name if m else ""
        f_idx = []
        for vi, li in zip(p.vertices, p.loop_indices):
            if vi not in vert_map:
                vert_map[vi] = len(new_verts)
                co = src_me.vertices[vi].co
                new_verts.append((float(co.x), float(co.y), float(co.z)))
            f_idx.append(vert_map[vi])
            if src_uv is not None:
                uv = src_uv[li].uv
                loop_uvs.append((float(uv.x), float(uv.y)))
        new_faces.append(tuple(f_idx))
        face_mats.append(mname)

    me = bpy.data.meshes.new(new_name)
    me.from_pydata(new_verts, [], new_faces)
    if has_uv:
        uvl = me.uv_layers.new(name="UVMap")
        for i, uv in enumerate(loop_uvs):
            uvl.data[i].uv = uv
        uvl.active = True
        uvl.active_render = True

    used_names = sorted(set(face_mats))
    slot_map: dict[str, int] = {}
    for mname in used_names:
        me.materials.append(mat_remap[mname])
        slot_map[mname] = len(me.materials) - 1

    for pi, mname in enumerate(face_mats):
        me.polygons[pi].material_index = slot_map[mname]
        me.polygons[pi].use_smooth = True

    me.update()
    obj = bpy.data.objects.new(new_name, me)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def classify_wheel_corner_polys(
    src_obj: bpy.types.Object,
    x_pred,
    scale_rel: float,
) -> dict[str, list[int]]:
    """Partition one wheel corner (X<0 or X>=0) into Tire, Rim, BrakeRotor, BrakeCaliper.

    In source coordinates (-Y forward), the brake caliper on both front (Circle.003) and rear
    (Circle.004) wheels sits on the -Y side of the brake disc (rel_y in [-0.24, -0.04] * scale_rel)
    inboard of the outer rim face. Connected-island classification captures the gold caliper
    housing, bracket, pins, and black 'Lamborghini' caliper lettering without touching any
    rim spokes, lip, or brake rotor polygons.
    """
    me = src_obj.data
    side_polys: list[int] = []
    tire_pts: list[Vector] = []
    for pi, p in enumerate(me.polygons):
        if x_pred(p.center.x):
            side_polys.append(pi)
            m = me.materials[p.material_index] if p.material_index < len(me.materials) else None
            if m and m.name in ("Material.036", "Material.037"):
                for vi in p.vertices:
                    tire_pts.append(me.vertices[vi].co)

    t_mn = Vector((min(v.x for v in tire_pts), min(v.y for v in tire_pts), min(v.z for v in tire_pts)))
    t_mx = Vector((max(v.x for v in tire_pts), max(v.y for v in tire_pts), max(v.z for v in tire_pts)))
    t_ctr = (t_mn + t_mx) * 0.5
    max_abs_x = max(abs(t_mn.x), abs(t_mx.x))

    # Build vertex->poly adjacency for connected-island caliper detection
    v_to_p: dict[int, list[int]] = defaultdict(list)
    for pi in side_polys:
        for vi in me.polygons[pi].vertices:
            v_to_p[vi].append(pi)

    visited: set[int] = set()
    buckets: dict[str, list[int]] = {
        "Tire": [],
        "BrakeRotor": [],
        "BrakeCaliper": [],
        "Rim": [],
    }

    for sp in side_polys:
        if sp in visited:
            continue
        q = deque([sp])
        visited.add(sp)
        comp_polys: list[int] = []
        comp_verts: set[int] = set()
        comp_mats: set[str] = set()
        while q:
            pi = q.popleft()
            comp_polys.append(pi)
            p = me.polygons[pi]
            m = me.materials[p.material_index] if p.material_index < len(me.materials) else None
            comp_mats.add(m.name if m else "")
            for vi in p.vertices:
                if vi not in comp_verts:
                    comp_verts.add(vi)
                    for np in v_to_p[vi]:
                        if np not in visited:
                            visited.add(np)
                            q.append(np)

        # Pure tire or rotor islands first
        if comp_mats.issubset({"Material.036", "Material.037"}):
            buckets["Tire"].extend(comp_polys)
            continue
        if comp_mats == {"Material.032"}:
            buckets["BrakeRotor"].extend(comp_polys)
            continue

        # Compute island bounds relative to wheel center
        ys = [me.vertices[vi].co.y - t_ctr.y for vi in comp_verts]
        xs = [abs(me.vertices[vi].co.x) for vi in comp_verts]
        rel_min_y, rel_max_y = min(ys), max(ys)
        isl_min_ax, isl_max_ax = min(xs), max(xs)

        # Caliper islands sit strictly on the -Y side of the disc, inboard of the outer rim vanes.
        # Gold caliper housing sits in abs_x <= max_abs_x - 0.050*scale_rel; caliper lettering
        # sits flush on the caliper face (abs_x <= max_abs_x - 0.048*scale_rel).
        is_caliper = (
            "Material.031" not in comp_mats
            and "Material.036" not in comp_mats
            and "Material.037" not in comp_mats
            and "Material.032" not in comp_mats
            and rel_max_y < -0.045 * scale_rel
            and rel_min_y > -0.240 * scale_rel
            and isl_min_ax > max_abs_x - 0.165 * scale_rel
            and isl_max_ax < max_abs_x - 0.048 * scale_rel
        )
        if is_caliper:
            buckets["BrakeCaliper"].extend(comp_polys)
        else:
            # Handle any rare mixed island by polygon material
            for pi in comp_polys:
                p = me.polygons[pi]
                m = me.materials[p.material_index] if p.material_index < len(me.materials) else None
                mn = m.name if m else ""
                if mn in ("Material.036", "Material.037"):
                    buckets["Tire"].append(pi)
                elif mn == "Material.032":
                    buckets["BrakeRotor"].append(pi)
                else:
                    buckets["Rim"].append(pi)

    return buckets


def main() -> None:
    print("=== Building Lamborghini V12 Vision Gran Turismo (legacy) canonical GLB ===")
    bpy.ops.wm.open_mainfile(filepath=str(SOURCE_BLEND))

    # 1. Detach all kept upright meshes from parent empties FIRST (preserving evaluated world
    #    matrices for chassis_details_LOD2.* and chassis_details_normal_LOD2), THEN remove
    #    excluded objects (reflection car, studio floor disc, trophy, empty meshes, empties).
    bpy.context.view_layer.update()
    kept_objs: list[bpy.types.Object] = []
    for o in list(bpy.data.objects):
        if o.type == "MESH" and o.name not in EXCLUDE_OBJECTS:
            mw = o.matrix_world.copy()
            o.parent = None
            o.matrix_world = mw
            if o.name not in bpy.context.scene.collection.objects:
                bpy.context.scene.collection.objects.link(o)
            kept_objs.append(o)

    for o in list(bpy.data.objects):
        if o not in kept_objs:
            bpy.data.objects.remove(o, do_unlink=True)
    bpy.context.view_layer.update()

    # Remove auxiliary collections so everything lives in scene root collection
    for c in list(bpy.data.collections):
        bpy.data.collections.remove(c)

    # Record raw evaluated tri count of the isolated upright V12 before optimization
    depsgraph = bpy.context.evaluated_depsgraph_get()
    source_tris_eval = 0
    for o in kept_objs:
        eo = o.evaluated_get(depsgraph)
        me = eo.to_mesh()
        source_tris_eval += sum(max(0, len(p.vertices) - 2) for p in me.polygons)
        eo.to_mesh_clear()
    print(f"Isolated {len(kept_objs)} upright V12 meshes, {source_tris_eval} raw evaluated tris")

    # 2. Bake world transforms and apply modifiers in two stages:
    #    Stage A: Apply SUBSURF (capped at 1) and MIRROR, detach parents preserving matrix_world,
    #             apply world transforms, filter stray islands, and fix outward face normals BEFORE
    #             applying EDGE_SPLIT (so closed/connected shells stay welded for normal calculation).
    #    Stage B: Apply remaining EDGE_SPLIT modifiers for crisp creases and enable smooth shading.
    total_removed_islands = 0
    for o in kept_objs:
        ensure_single_uv(o)
        # Apply non-EDGE_SPLIT modifiers first
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        for mod in list(o.modifiers):
            if mod.type == "EDGE_SPLIT":
                continue
            if mod.type == "SUBSURF":
                mod.levels = min(mod.levels, 1)
                mod.render_levels = min(mod.render_levels, 1)
            bpy.ops.object.modifier_apply(modifier=mod.name)

        # Detach from any parent (e.g. chassis / chassis.001) preserving evaluated world matrix
        mw = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = mw
        bpy.context.view_layer.update()

        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

        # Guarantee zero detached/reflected islands survive
        total_removed_islands += filter_islands_in_envelope(o, SOURCE_UPRIGHT_MIN, SOURCE_UPRIGHT_MAX)

        # Fix inverted normals while shells are still connected (pre-EdgeSplit)
        fix_object_normals_world(o, is_wheel=(o.name in ("Circle.003", "Circle.004")))

        # Now apply EDGE_SPLIT modifiers and set smooth shading
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        for mod in list(o.modifiers):
            bpy.ops.object.modifier_apply(modifier=mod.name)

        for p in o.data.polygons:
            p.use_smooth = True

    bpy.context.view_layer.update()
    print(f"Baked transforms & fixed normals (filtered {total_removed_islands} out-of-envelope islands)")

    # 3. Level rear wheels (Circle.004) in Z to match front wheels (Circle.003) ground contact
    #    (in source .blend, rear tires sat +0.0058 units higher than front tires).
    front_wheel_src = bpy.data.objects["Circle.003"]
    rear_wheel_src = bpy.data.objects["Circle.004"]
    fw_min, _ = mesh_world_bounds([front_wheel_src])
    rw_min, _ = mesh_world_bounds([rear_wheel_src])
    rear_z_delta = fw_min.z - rw_min.z
    if abs(rear_z_delta) > 1e-5:
        rear_wheel_src.data.transform(Matrix.Translation(Vector((0.0, 0.0, rear_z_delta))))
        bpy.context.view_layer.update()
        print(f"Leveled rear wheels by dz={rear_z_delta:.5f} source units for flush 4-wheel ground contact")

    with tempfile.TemporaryDirectory(prefix="legacy_tex_") as tmp_str:
        tmp_dir = Path(tmp_str)

        # 4. Load & optimize supplied external textures from future-is-our-legacy/textures/
        carbon_img = load_and_optimize_image(
            "Fabric004_4K_Colorcopie.jpeg", tmp_dir, max_dim=1024, as_jpeg=True, jpeg_quality=88
        )
        gold_img = load_and_optimize_image(
            "TexturesCom_Paint_GoldFake_512_albedo.jpeg", tmp_dir, max_dim=512, as_jpeg=True, jpeg_quality=90
        )
        crest_img = load_and_optimize_image(
            "lamborghini_PNG10709.png", tmp_dir, max_dim=512, as_jpeg=False
        )
        tire_tread_img = load_and_optimize_image(
            "tire1b_reflections2.jpeg", tmp_dir, max_dim=512, as_jpeg=True, jpeg_quality=86
        )
        tire_sidewall_img = load_and_optimize_image(
            "WheelsGT_texture.png", tmp_dir, max_dim=1024, as_jpeg=True, jpeg_quality=92
        )

        # 5. Build clean canonical glTF 2.0 PBR materials
        mat_body_paint = make_pbr_material(
            "BodyPaint",
            base_color=(0.295, 0.334, 0.102, 1.0),  # Signature Lamborghini V12 Vision GT olive-sage metallic
            metallic=0.72,
            roughness=0.19,
            coat_weight=1.0,
            coat_roughness=0.04,
            double_sided=False,
        )
        mat_glass = make_pbr_material(
            "Glass_Canopy",
            base_color=(0.010, 0.016, 0.028, 1.0),
            metallic=0.24,
            roughness=0.04,
            coat_weight=1.0,
            coat_roughness=0.02,
            alpha=0.88,
            blend_mode="BLEND",
            double_sided=True,
        )
        mat_headlight = make_pbr_material(
            "HeadlightEmissive",
            base_color=(0.72, 0.92, 1.0, 1.0),
            metallic=0.08,
            roughness=0.10,
            emission_color=(0.476, 0.819, 1.0, 1.0),
            emission_strength=2.2,
            double_sided=True,
        )
        mat_taillight = make_pbr_material(
            "TaillightEmissive",
            base_color=(0.88, 0.02, 0.02, 1.0),
            metallic=0.08,
            roughness=0.12,
            emission_color=(1.0, 0.02, 0.01, 1.0),
            emission_strength=2.2,
            double_sided=True,
        )
        mat_carbon = make_pbr_material(
            "CarbonWeave",
            base_image=carbon_img,
            base_tint=(0.45, 0.46, 0.48, 1.0),
            metallic=0.25,
            roughness=0.30,
            coat_weight=0.65,
            coat_roughness=0.08,
            double_sided=True,
        )
        mat_gold = make_pbr_material(
            "GoldAccent",
            base_image=gold_img,
            metallic=0.85,
            roughness=0.22,
            coat_weight=0.50,
            coat_roughness=0.08,
            double_sided=True,
        )
        mat_caliper = make_pbr_material(
            "BrakeCaliper",
            base_image=gold_img,
            metallic=0.72,
            roughness=0.22,
            coat_weight=0.90,
            coat_roughness=0.05,
            double_sided=False,
        )
        mat_crest = make_pbr_material(
            "Logo_LamborghiniCrest",
            base_image=crest_img,
            use_image_alpha=True,
            metallic=0.35,
            roughness=0.22,
            coat_weight=0.90,
            coat_roughness=0.04,
            blend_mode="BLEND",
            double_sided=True,
        )
        mat_sidepod = make_pbr_material(
            "SidePodGlossBlack",
            base_color=(0.018, 0.020, 0.024, 1.0),
            metallic=0.55,
            roughness=0.09,
            coat_weight=0.85,
            coat_roughness=0.04,
            double_sided=True,
        )
        mat_grille = make_pbr_material(
            "MeshGrille",
            base_color=(0.024, 0.026, 0.030, 1.0),
            metallic=0.75,
            roughness=0.24,
            double_sided=True,
        )
        mat_rim_dark = make_pbr_material(
            "RimDarkAlloy",
            base_color=(0.028, 0.030, 0.034, 1.0),
            metallic=0.82,
            roughness=0.24,
            double_sided=False,
        )
        mat_rim_silver = make_pbr_material(
            "RimMachinedSilver",
            base_color=(0.82, 0.84, 0.87, 1.0),
            metallic=0.94,
            roughness=0.15,
            double_sided=True,
        )
        mat_rotor = make_pbr_material(
            "BrakeRotor",
            base_color=(0.36, 0.37, 0.39, 1.0),
            metallic=0.86,
            roughness=0.29,
            double_sided=False,
        )
        mat_tire_tread = make_pbr_material(
            "TireTread",
            base_image=tire_tread_img,
            base_tint=(0.14, 0.14, 0.15, 1.0),
            metallic=0.0,
            roughness=0.82,
            double_sided=False,
        )
        mat_tire_sidewall = make_pbr_material(
            "TireSidewall",
            base_image=tire_sidewall_img,
            metallic=0.0,
            roughness=0.78,
            double_sided=False,
        )
        mat_cap_black = make_pbr_material(
            "WheelCenterCap_Black",
            base_color=(0.015, 0.015, 0.018, 1.0),
            metallic=0.10,
            roughness=0.16,
            coat_weight=0.80,
            coat_roughness=0.04,
        )
        mat_cap_gold = make_pbr_material(
            "WheelCenterCap_Gold",
            base_color=(0.85, 0.62, 0.08, 1.0),
            metallic=0.88,
            roughness=0.18,
        )
        mat_hub_detail = make_pbr_material(
            "WheelHubDetail",
            base_color=(0.10, 0.10, 0.11, 1.0),
            metallic=0.70,
            roughness=0.32,
        )
        mat_badge_white = make_pbr_material(
            "BadgeWhite",
            base_color=(0.92, 0.93, 0.95, 1.0),
            metallic=0.25,
            roughness=0.22,
            double_sided=True,
        )
        mat_flag_red = make_pbr_material(
            "TricoloreRed",
            base_color=(0.78, 0.02, 0.02, 1.0),
            metallic=0.15,
            roughness=0.25,
            double_sided=True,
        )
        mat_flag_green = make_pbr_material(
            "TricoloreGreen",
            base_color=(0.02, 0.42, 0.04, 1.0),
            metallic=0.15,
            roughness=0.25,
            double_sided=True,
        )
        mat_trim_black = make_pbr_material(
            "TrimBlack",
            base_color=(0.025, 0.027, 0.030, 1.0),
            metallic=0.18,
            roughness=0.52,
            double_sided=True,
        )

        body_mat_map = {
            "Material.001": mat_body_paint,
            "Material.004": mat_glass,
            "Material.010": mat_headlight,
            "Material.009": mat_taillight,
            "Material.005": mat_carbon,
            "GOLD": mat_gold,
            "Material": mat_crest,
            "Material.007": mat_sidepod,
            "Material.006": mat_grille,
            "Material.002": mat_rim_dark,
            "Blanc": mat_badge_white,
            "Material.008": mat_badge_white,
            "Material.012": mat_badge_white,
            "Material.011": mat_flag_red,
            "Rouge": mat_flag_red,
            "Material.013": mat_flag_green,
            "Vert": mat_flag_green,
            "Material.015": mat_trim_black,
            "Material.016": mat_trim_black,
            "Material.003": mat_trim_black,
            "Blanck": mat_trim_black,
            "Carosserie": mat_trim_black,
            "Siège": mat_trim_black,
            "Orange": mat_gold,
        }
        wheel_mat_map = {
            "Material.036": mat_tire_tread,
            "Material.037": mat_tire_sidewall,
            "Material.002": mat_rim_dark,
            "Material.031": mat_rim_silver,
            "Material.032": mat_rotor,
            "Material.033": mat_hub_detail,
            "Material.034": mat_cap_black,
            "Material.035": mat_cap_gold,
            "GOLD": mat_gold,
            "": mat_rim_dark,
        }
        caliper_mat_map = dict(wheel_mat_map)
        caliper_mat_map["GOLD"] = mat_caliper

        # 6. Extract 4 wheel corners & subparts in source coordinates (-Y forward, +X left, -X right):
        #    After 180 deg Z rotation (+Y forward, -X left, +X right):
        #      source (X > 0, front Circle.003) -> FL (-X, +Y)
        #      source (X < 0, front Circle.003) -> FR (+X, +Y)
        #      source (X > 0, rear  Circle.004) -> RL (-X, -Y)
        #      source (X < 0, rear  Circle.004) -> RR (+X, -Y)
        wheel_specs = [
            ("FL", front_wheel_src, lambda x: x > 0.0, 0.9385),
            ("FR", front_wheel_src, lambda x: x < 0.0, 0.9385),
            ("RL", rear_wheel_src, lambda x: x > 0.0, 1.0),
            ("RR", rear_wheel_src, lambda x: x < 0.0, 1.0),
        ]
        wheel_parts: dict[str, dict[str, bpy.types.Object | None]] = {}
        for code, src_o, x_pred, sc_rel in wheel_specs:
            buckets = classify_wheel_corner_polys(src_o, x_pred, sc_rel)
            parts: dict[str, bpy.types.Object | None] = {}
            for kind in ("Tire", "Rim", "BrakeRotor", "BrakeCaliper"):
                remap = caliper_mat_map if kind == "BrakeCaliper" else wheel_mat_map
                parts[kind] = build_mesh_from_poly_indices(
                    src_o.data, buckets[kind], f"_tmp_{code}_{kind}", remap
                )
            wheel_parts[code] = parts
            print(
                f"  Wheel_{code} source polys: "
                + ", ".join(f"{k}={len(buckets[k])}" for k in ("Tire", "Rim", "BrakeRotor", "BrakeCaliper"))
            )

        bpy.data.objects.remove(front_wheel_src, do_unlink=True)
        bpy.data.objects.remove(rear_wheel_src, do_unlink=True)

        # 7. Remap materials on all remaining body objects
        wheel_obj_set = {o for d in wheel_parts.values() for o in d.values() if o is not None}
        body_objs: list[bpy.types.Object] = []
        for o in list(bpy.data.objects):
            if o.type != "MESH" or o in wheel_obj_set:
                continue
            for idx, m in enumerate(o.data.materials):
                if m is None:
                    continue
                o.data.materials[idx] = body_mat_map.get(m.name, mat_trim_black)
            body_objs.append(o)

        # 8. Transform all meshes into canonical Blender pre-export space:
        #    - Rotate 180 deg Z (-Y front -> +Y front, +X left -> -X left, -X right -> +X right)
        #    - Scale uniformly to real metric length TARGET_LENGTH_M (4.80 m)
        #    - Center X and Y on overall vehicle bounds, ground lowest tire Z at 0.0
        all_meshes = body_objs + list(wheel_obj_set)
        rot_z_180 = Matrix.Rotation(math.radians(180.0), 4, "Z")
        for o in all_meshes:
            o.data.transform(rot_z_180)
        bpy.context.view_layer.update()

        raw_min, raw_max = mesh_world_bounds(all_meshes)
        raw_len = raw_max.y - raw_min.y
        scale_factor = TARGET_LENGTH_M / raw_len
        scale_mat = Matrix.Scale(scale_factor, 4)
        for o in all_meshes:
            o.data.transform(scale_mat)
        bpy.context.view_layer.update()

        tire_objs = [wheel_parts[c]["Tire"] for c in ("FL", "FR", "RL", "RR") if wheel_parts[c]["Tire"]]
        tire_min, _ = mesh_world_bounds(tire_objs)
        sc_min, sc_max = mesh_world_bounds(all_meshes)
        offset = Vector((
            -(sc_min.x + sc_max.x) * 0.5,
            -(sc_min.y + sc_max.y) * 0.5,
            -tire_min.z,
        ))
        offset_mat = Matrix.Translation(offset)
        for o in all_meshes:
            o.data.transform(offset_mat)
        bpy.context.view_layer.update()

        # 9. Compute exact symmetric axle pivots BEFORE decimation
        pre_pivots: dict[str, tuple[Vector, float, float, float]] = {}
        for code in ("FL", "FR", "RL", "RR"):
            t_obj = wheel_parts[code]["Tire"]
            assert t_obj is not None
            t_min, t_max = mesh_world_bounds([t_obj])
            pre_pivots[code] = (
                (t_min + t_max) * 0.5,
                (t_max.z - t_min.z) * 0.5,
                t_max.x - t_min.x,
                t_min.z,
            )
        # Enforce exact left/right axle symmetry
        for left_c, right_c in (("FL", "FR"), ("RL", "RR")):
            lp, lr, lw, lz = pre_pivots[left_c]
            rp, rr, rw, rz = pre_pivots[right_c]
            ax_x = 0.5 * (abs(lp.x) + abs(rp.x))
            ax_y = 0.5 * (lp.y + rp.y)
            ax_z = 0.5 * (lp.z + rp.z)
            pre_pivots[left_c] = (Vector((-ax_x, ax_y, ax_z)), 0.5 * (lr + rr), 0.5 * (lw + rw), min(lz, rz))
            pre_pivots[right_c] = (Vector((ax_x, ax_y, ax_z)), 0.5 * (lr + rr), 0.5 * (lw + rw), min(lz, rz))

        # Apply targeted decimation to ultra-dense wheel rims/rotors/calipers
        for code in ("FL", "FR", "RL", "RR"):
            if wheel_parts[code]["Rim"]:
                decimate_object(wheel_parts[code]["Rim"], WHEEL_RIM_DECIMATE)
            if wheel_parts[code]["BrakeRotor"]:
                decimate_object(wheel_parts[code]["BrakeRotor"], WHEEL_ROTOR_DECIMATE)
            if wheel_parts[code]["BrakeCaliper"]:
                decimate_object(wheel_parts[code]["BrakeCaliper"], WHEEL_CALIPER_DECIMATE)

        # 10. Assemble canonical hierarchy: Body + Wheel_FL/FR/RL/RR pivot parents
        body_mesh = join_objects(body_objs, "Body")

        wheel_meta: dict[str, Any] = {}
        for code in ("FL", "FR", "RL", "RR"):
            pivot, radius, width, _ = pre_pivots[code]

            hub = bpy.data.objects.new(f"Wheel_{code}", None)
            hub.empty_display_type = "PLAIN_AXES"
            hub.empty_display_size = 0.25
            bpy.context.scene.collection.objects.link(hub)
            hub.location = pivot

            for sub_kind in ("Tire", "Rim", "BrakeRotor", "BrakeCaliper"):
                so = wheel_parts[code][sub_kind]
                if so is None:
                    continue
                so.data.transform(Matrix.Translation(-pivot))
                so.name = f"Wheel_{code}_{sub_kind}"
                so.data.name = so.name
                ensure_single_uv(so)
                so.parent = hub
                so.location = (0.0, 0.0, 0.0)

            bpy.context.view_layer.update()
            t_min_after, _ = mesh_world_bounds([wheel_parts[code]["Tire"]])
            wheel_meta[code] = {
                "center_gltf": blender_to_gltf_vec(pivot),
                "center_blender": [round(float(pivot.x), 5), round(float(pivot.y), 5), round(float(pivot.z), 5)],
                "radius_m": round(float(radius), 5),
                "width_m": round(float(width), 5),
                "ground_contact_y_gltf": round(float(t_min_after.z), 5),
            }

        bpy.context.view_layer.update()

        # Purge all unused legacy materials, images, textures, meshes
        bpy.ops.outliner.orphans_purge(do_local_ids=True, do_linked_ids=True, do_recursive=True)

        final_meshes = [o for o in bpy.data.objects if o.type == "MESH"]
        f_min, f_max = mesh_world_bounds(final_meshes)
        final_tris = count_tris(final_meshes)
        final_verts = sum(len(o.data.vertices) for o in final_meshes)
        used_materials = sorted({m.name for o in final_meshes for m in o.data.materials if m})
        used_images = sorted({
            n.image.name
            for o in final_meshes
            for m in o.data.materials
            if m and m.node_tree
            for n in m.node_tree.nodes
            if n.type == "TEX_IMAGE" and n.image
        })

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
            export_jpeg_quality=88,
            export_cameras=False,
            export_lights=False,
        )

        glb_bytes = OUTPUT_GLB.stat().st_size

        # 12. Write metadata under ReplacementPipeline
        metadata = {
            "id": "legacy",
            "display_name": "Lamborghini V12 Vision Gran Turismo",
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
                "steering_wheel": None,
                "wheels": ["Wheel_FL", "Wheel_FR", "Wheel_RL", "Wheel_RR"],
                "wheel_children": ["Tire", "Rim", "BrakeRotor", "BrakeCaliper"],
            },
            "materials": {
                "body_paint": "BodyPaint",
                "glass": ["Glass_Canopy"],
                "headlights": ["HeadlightEmissive"],
                "taillights": ["TaillightEmissive"],
                "all_materials": used_materials,
            },
            "wheels": wheel_meta,
            "camera_anchors_gltf": {
                "chase": [0.0, 2.25, 6.25],
                "hood": [0.0, 0.78, -0.98],
                "cockpit": [0.0, 0.84, 0.05],
                "cinematic_offset": [5.2, 3.0, 5.2],
                "look_height": 0.62,
            },
            "exhaust_tips_gltf": [
                [-0.36, 0.35, 2.12, 0.045],
                [-0.12, 0.35, 2.12, 0.045],
                [0.12, 0.35, 2.12, 0.045],
                [0.36, 0.35, 2.12, 0.045],
            ],
            "geometry_stats": {
                "source_tris_evaluated": source_tris_eval,
                "exported_tris": final_tris,
                "exported_verts": final_verts,
                "glb_size_bytes": glb_bytes,
                "glb_size_mb": round(glb_bytes / (1024 * 1024), 3),
                "embedded_images": len(used_images),
            },
            "textures_resolved": {
                "CarbonWeave": "textures/Fabric004_4K_Colorcopie.jpeg (1024px JPEG embedded, darkened carbon tint)",
                "GoldAccent/BrakeCaliper": "textures/TexturesCom_Paint_GoldFake_512_albedo.jpeg (512px JPEG embedded)",
                "Logo_LamborghiniCrest": "textures/lamborghini_PNG10709.png (512px PNG with alpha embedded)",
                "TireTread": "textures/tire1b_reflections2.jpeg (512px JPEG embedded, darkened rubber tint)",
                "TireSidewall": "textures/WheelsGT_texture.png (1024px JPEG embedded, Pirelli P Zero sidewall)",
            },
            "limitations": [
                "Source .blend contained an upside-down reflected Terzo Millennio car below Z=0 (chassis_carpaint02_LOD2), a 27.4 m mirror studio disc (Circle.005), a trophy/emblem object with a +17.06 m origin offset (Gran_Turismo_trophy.001), and 0-tri placeholders (Cube.001, wheelFR_tire_tires_LOD2); all were excluded, isolating only the upright Lamborghini V12 Vision Gran Turismo.",
                "Source upright car measured ~4.265 units long (~0.863 units tall) facing -Y; rotated 180 deg Z to glTF -Z forward and uniformly scaled by ~1.1255 to real-world metric length 4.80 m (width 2.098 m, height 0.971 m, wheelbase 2.745 m).",
                "Rear wheels (Circle.004) sat ~6.5 mm higher than front wheels in the source file; leveled vertically so all four tires contact ground y = 0.0 cleanly.",
                "Source bare-metal brake rotor texture (TexturesCom_MetalBare0201_6_S.jpg) was not included in textures/; replaced with a clean brushed bare-metal PBR material (BrakeRotor).",
                "Source model is a single-seat concept exterior with heavily tinted canopy glass and no modeled interior cockpit or steering wheel; Glass_Canopy uses glossy dark smoked tint.",
            ],
        }
        METADATA_JSON.parent.mkdir(parents=True, exist_ok=True)
        METADATA_JSON.write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")

        print(f"EXPORTED: {OUTPUT_GLB} ({metadata['geometry_stats']['glb_size_mb']} MB, {final_tris} tris)")
        print(f"WROTE: {METADATA_JSON}")


if __name__ == "__main__":
    main()
