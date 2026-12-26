"""Convert the supplied Porsche 911 Carrera 4S Blender file into a canonical shared game-ready GLB.

Source:
  Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/free-porsche-911-carrera-4s/source/9e528d02fb594880b6f241f668d63bc0.blend
  Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/free-porsche-911-carrera-4s/textures/

Outputs:
  Unreal/ApexInfinite/SourceArt/Models/vehicles/carrera4s.glb
  Unreal/ApexInfinite/SourceArt/ReplacementPipeline/carrera4s_metadata.json

Canonical conventions:
  - Metric scale (meters; scaled to real 991.1 Carrera 4S length 4.491 m), ground at glTF y = 0, centered on glTF x / z
  - glTF orientation: -Z front, +Y up, +X passenger/right (-X driver/left)
  - Blender pre-export orientation (export_yup=True): +Y front, +Z up, +X right
  - Separate wheel pivot parents Wheel_FL, Wheel_FR, Wheel_RL, Wheel_RR centered at axles
    with child Tire, Rim, BrakeCaliper meshes (source front wheels un-steered by +20 deg to straight ahead)
  - Primary body geometry named Body
  - Primary body paint material named BodyPaint
  - Resolved external textures from textures/ (including suffixed duplicate basenames) embedded in GLB

Run with:
  blender -b --disable-autoexec -P Unreal/ApexInfinite/SourceArt/ReplacementPipeline/build_carrera4s.py
"""
from __future__ import annotations

import json
import math
import tempfile
from pathlib import Path
from typing import Any

import bpy
from mathutils import Matrix, Vector

REPO_ROOT = Path(__file__).resolve().parents[4]
SOURCE_DIR = (
    REPO_ROOT
    / "Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/free-porsche-911-carrera-4s"
)
SOURCE_BLEND = SOURCE_DIR / "source/9e528d02fb594880b6f241f668d63bc0.blend"
TEXTURES_DIR = SOURCE_DIR / "textures"
OUTPUT_GLB = REPO_ROOT / "Unreal/ApexInfinite/SourceArt/Models/vehicles/carrera4s.glb"
METADATA_JSON = Path(__file__).resolve().parent / "carrera4s_metadata.json"

# Real-world 2013 Porsche 911 (991.1) Carrera 4S overall length in meters
TARGET_LENGTH_M = 4.491

# Non-vehicle or legacy clearcoat-duplicate objects to exclude:
# - Plane: ground baked shadow plane (uses shadow.png)
# - boot.011: 177k-tri inflated Blender-Internal fake clearcoat shell over paint panels
# - Cube, Cylinder.002, Sphere: studio/backup objects on layers 2 and 12
EXCLUDE_OBJECTS = {
    "Plane",
    "boot.011",
    "Cube",
    "Cylinder.002",
    "Sphere",
    "Hemi",
    "Hemi.001",
}

# Source front wheels (Cylinder.001) are posed at -20 deg steering angle in the .blend
FRONT_WHEEL_UNSTEER_DEG = 20.0

# Decimation ratios applied after capping Subsurf at level 1
WHEEL_RIM_DECIMATE = 0.38
WHEEL_CALIPER_DECIMATE = 0.40
WHEEL_TIRE_DECIMATE = 0.70
BODY_DECIMATE_BY_OBJ = {
    "bumper_front.004": 0.48,
    "boot.005": 0.62,
    "boot.008": 0.70,
    "boot.002": 0.70,
    "boot.010": 0.65,
    "boot.009": 0.70,
}


def blender_to_gltf_vec(v: Vector) -> list[float]:
    """Convert Blender (+Y front, +Z up, +X right) to glTF (-Z front, +Y up, +X right)."""
    return [round(float(v.x), 5), round(float(v.z), 5), round(float(-v.y), 5)]


def mesh_world_bounds(objs: list[bpy.types.Object]) -> tuple[Vector, Vector]:
    mn = Vector((1e9, 1e9, 1e9))
    mx = Vector((-1e9, -1e9, -1e9))
    for o in objs:
        if o.type != "MESH" or not o.data or not o.data.vertices:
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
        if o.type == "MESH" and o.data:
            total += sum(max(0, len(p.vertices) - 2) for p in o.data.polygons)
    return total


def load_and_optimize_image(
    filename: str,
    tmp_dir: Path,
    max_dim: int,
    as_jpeg: bool,
    jpeg_quality: int = 88,
    colorspace: str = "sRGB",
    invert_to_roughness: tuple[float, float] | None = None,
) -> bpy.types.Image:
    """Load an external texture from textures/, optionally resize/invert, and pack as JPEG or PNG."""
    src = TEXTURES_DIR / filename
    if not src.exists():
        raise FileNotFoundError(f"Missing expected Porsche texture: {src}")
    img = bpy.data.images.load(str(src), check_existing=False)
    w, h = img.size[0], img.size[1]
    if max(w, h) > max_dim:
        scale = max_dim / float(max(w, h))
        w = max(16, int(round(w * scale)))
        h = max(16, int(round(h * scale)))
        img.scale(w, h)

    if invert_to_roughness is not None:
        r_min, r_max = invert_to_roughness
        px = list(img.pixels[:])
        out_px = [1.0] * len(px)
        for i in range(0, len(px), 4):
            # Convert bright specular value -> lower roughness; dark -> higher roughness
            lum = 0.299 * px[i] + 0.587 * px[i + 1] + 0.114 * px[i + 2]
            rough = r_max - lum * (r_max - r_min)
            # glTF metallicRoughnessTexture reads Roughness from Green channel (B=Metallic=0)
            out_px[i] = 1.0
            out_px[i + 1] = rough
            out_px[i + 2] = 0.0
            out_px[i + 3] = 1.0
        img.pixels.foreach_set(out_px)
        img.update()

    stem = Path(filename).stem
    if invert_to_roughness is not None:
        stem += "_roughness"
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
    normal_image: bpy.types.Image | None = None,
    normal_strength: float = 0.7,
    roughness_image: bpy.types.Image | None = None,
    metallic: float = 0.0,
    roughness: float = 0.5,
    coat_weight: float = 0.0,
    coat_roughness: float = 0.04,
    alpha: float = 1.0,
    use_image_alpha: bool = False,
    emission_image: bpy.types.Image | None = None,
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
        nt.links.new(tex_node.outputs["Color"], bsdf.inputs["Base Color"])
    elif base_color is not None:
        bsdf.inputs["Base Color"].default_value = base_color

    if use_image_alpha and tex_node is not None:
        nt.links.new(tex_node.outputs["Alpha"], bsdf.inputs["Alpha"])
    else:
        bsdf.inputs["Alpha"].default_value = alpha

    if roughness_image is not None:
        rtex = nt.nodes.new("ShaderNodeTexImage")
        rtex.location = (-360, -40)
        rtex.image = roughness_image
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        sep.location = (-120, -40)
        nt.links.new(rtex.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])

    if normal_image is not None:
        ntex = nt.nodes.new("ShaderNodeTexImage")
        ntex.location = (-360, -260)
        ntex.image = normal_image
        nmap = nt.nodes.new("ShaderNodeNormalMap")
        nmap.location = (-120, -260)
        nmap.inputs["Strength"].default_value = normal_strength
        nt.links.new(ntex.outputs["Color"], nmap.inputs["Color"])
        nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])

    if emission_strength > 0.0:
        if emission_image is not None:
            etex = nt.nodes.new("ShaderNodeTexImage")
            etex.location = (-360, -460)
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
    mat_remap: dict[str, bpy.types.Material],
) -> bpy.types.Object | None:
    """Build a new mesh object from polygons matching poly_predicate on src_obj."""
    src_mesh = src_obj.data
    mw = src_obj.matrix_world
    has_uv = len(src_mesh.uv_layers) > 0
    src_uv = src_mesh.uv_layers[0].data if has_uv else None

    selected_polys = []
    for p in src_mesh.polygons:
        m = src_mesh.materials[p.material_index] if p.material_index < len(src_mesh.materials) else None
        mname = m.name if m else ""
        world_center = mw @ p.center
        if poly_predicate(world_center, mname):
            selected_polys.append((p, mname))

    if not selected_polys:
        return None

    # Compact vertex buffer
    vert_map: dict[int, int] = {}
    new_verts: list[Vector] = []
    new_faces: list[tuple[int, ...]] = []
    face_mats: list[str] = []
    loop_uvs: list[tuple[float, float]] = []

    for p, mname in selected_polys:
        f_indices = []
        for vi, li in zip(p.vertices, p.loop_indices):
            if vi not in vert_map:
                vert_map[vi] = len(new_verts)
                new_verts.append(mw @ src_mesh.vertices[vi].co)
            f_indices.append(vert_map[vi])
            if src_uv is not None:
                uv = src_uv[li].uv
                loop_uvs.append((uv.x, uv.y))
        new_faces.append(tuple(f_indices))
        face_mats.append(mname)

    me = bpy.data.meshes.new(new_name)
    me.from_pydata([tuple(v) for v in new_verts], [], new_faces)
    if has_uv:
        uv_layer = me.uv_layers.new(name="UVMap")
        for idx, uv in enumerate(loop_uvs):
            uv_layer.data[idx].uv = uv

    # Assign mapped materials
    used_mat_names = sorted(set(face_mats))
    name_to_slot: dict[str, int] = {}
    for mname in used_mat_names:
        target_mat = mat_remap[mname]
        me.materials.append(target_mat)
        name_to_slot[mname] = len(me.materials) - 1

    for pi, mname in enumerate(face_mats):
        me.polygons[pi].material_index = name_to_slot[mname]
        me.polygons[pi].use_smooth = True

    me.update()
    obj = bpy.data.objects.new(new_name, me)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def main() -> None:
    print("=== Building Porsche 911 Carrera 4S canonical GLB ===")
    bpy.ops.wm.open_mainfile(filepath=str(SOURCE_BLEND))

    # 1. Keep only Collection 1 vehicle meshes (drop layers 2/12, lights, shadow Plane, legacy coat boot.011)
    col1 = bpy.data.collections.get("集合 1") or bpy.data.collections[0]
    keep_set = {
        o.name
        for o in col1.objects
        if o.type == "MESH" and o.name not in EXCLUDE_OBJECTS
    }

    # Ensure every kept object is directly in the main scene collection and remove everything else
    for o in list(bpy.data.objects):
        if o.name not in keep_set:
            bpy.data.objects.remove(o, do_unlink=True)
        else:
            if o.name not in bpy.context.scene.collection.objects:
                bpy.context.scene.collection.objects.link(o)

    # Remove unused collections
    for c in list(bpy.data.collections):
        bpy.data.collections.remove(c)

    # Record raw evaluated tri count before optimization
    depsgraph = bpy.context.evaluated_depsgraph_get()
    source_tris_eval = 0
    for o in bpy.data.objects:
        if o.type == "MESH":
            eo = o.evaluated_get(depsgraph)
            me = eo.to_mesh()
            source_tris_eval += sum(max(0, len(p.vertices) - 2) for p in me.polygons)
            eo.to_mesh_clear()

    # 2. Cap Subsurf modifiers at level 1 (smooth Catmull-Clark with 4x fewer tris than level 2)
    #    and apply all modifiers cleanly (Mirror, EdgeSplit, Subsurf).
    for o in list(bpy.data.objects):
        if o.type != "MESH":
            continue
        for mod in o.modifiers:
            if mod.type == "SUBSURF":
                mod.levels = min(mod.levels, 1)
                mod.render_levels = min(mod.render_levels, 1)
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        for mod in list(o.modifiers):
            bpy.ops.object.modifier_apply(modifier=mod.name)
        # Ensure smooth shading on curved car surfaces (EdgeSplit already preserved sharp creases)
        for poly in o.data.polygons:
            poly.use_smooth = True

    bpy.context.view_layer.update()

    # 3. Straighten front wheels (Cylinder.001) BEFORE scaling/centering!
    #    In source coordinates (-Y forward, +Z up):
    #      Rear wheels (Cylinder.000) sit at y = +2.1266, x = +/-1.3147, z = -0.5102.
    #      Front wheels (Cylinder.001) were rotated -20 deg around each wheel's inner knuckle,
    #      ending up at X<0: (-1.3085, -2.0257) and X>0: (+1.2946, -2.1613).
    #      Un-rotating each side by +20 deg around its rubber center and restoring symmetric
    #      pre-steer axle position (x = +/-1.3016, y = -2.0935) aligns both straight ahead
    #      dead-center in the front wheel arches.
    front_wheel_src = bpy.data.objects["Cylinder.001"]
    rear_wheel_src = bpy.data.objects["Cylinder.000"]

    with tempfile.TemporaryDirectory(prefix="carrera4s_tex_") as tmp_str:
        tmp_dir = Path(tmp_str)

        # 4. Load & optimize external textures (resolving duplicate-basename suffixed files)
        #    - 2000px-German_license_plate.svg_1CC2.png: embossed German license plate (preferred over flat svg.png)
        #    - NormalMap.png: matching embossed plate normal map
        #    - cc0c064f1d5a40b488c273e823c6950e.png: taillights, C4S rear badge, side markers (was shiny_tex.png)
        #    - ems.png: emissive LED taillight mask matching cc0c064f...
        #    - porsche_logo_PNG1.png: hood Porsche crest with alpha
        #    - 677a43f68e274010962bb5d4d5b5e1ca.png: BFGoodrich tire tread + sidewall normal map (was tire_nor.PNG)
        #    - cc3819ca8dde4b94a3a4510926ff7187.png: tire tread specular map (was tire_spec.PNG) -> inverted to roughness
        plate_color_img = load_and_optimize_image(
            "2000px-German_license_plate.svg_1CC2.png", tmp_dir, max_dim=1024, as_jpeg=True, jpeg_quality=90
        )
        plate_nm_img = load_and_optimize_image(
            "NormalMap.png", tmp_dir, max_dim=1024, as_jpeg=False, colorspace="Non-Color"
        )
        shiny_tex_alpha_img = load_and_optimize_image(
            "cc0c064f1d5a40b488c273e823c6950e.png", tmp_dir, max_dim=1024, as_jpeg=False
        )
        shiny_tex_opaque_img = load_and_optimize_image(
            "cc0c064f1d5a40b488c273e823c6950e.png", tmp_dir, max_dim=1024, as_jpeg=True, jpeg_quality=90
        )
        ems_img = load_and_optimize_image(
            "ems.png", tmp_dir, max_dim=512, as_jpeg=True, jpeg_quality=90
        )
        crest_img = load_and_optimize_image(
            "porsche_logo_PNG1.png", tmp_dir, max_dim=512, as_jpeg=False
        )
        tire_nm_img = load_and_optimize_image(
            "677a43f68e274010962bb5d4d5b5e1ca.png", tmp_dir, max_dim=512, as_jpeg=False, colorspace="Non-Color"
        )
        tire_rough_img = load_and_optimize_image(
            "cc3819ca8dde4b94a3a4510926ff7187.png",
            tmp_dir,
            max_dim=512,
            as_jpeg=True,
            jpeg_quality=85,
            colorspace="Non-Color",
            invert_to_roughness=(0.68, 0.90),
        )

        # 5. Create clean canonical PBR materials
        mat_body_paint = make_pbr_material(
            "BodyPaint",
            base_color=(0.14, 0.155, 0.175, 1.0),  # Porsche Agate/Basalt Metallic Grey
            metallic=0.72,
            roughness=0.17,
            coat_weight=1.0,
            coat_roughness=0.035,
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
        mat_headlight = make_pbr_material(
            "HeadlightEmissive",
            base_color=(0.95, 0.97, 1.0, 1.0),
            metallic=0.1,
            roughness=0.12,
            emission_color=(0.95, 0.98, 1.0, 1.0),
            emission_strength=1.8,
        )
        mat_taillight = make_pbr_material(
            "TaillightEmissive",
            base_image=shiny_tex_opaque_img,
            metallic=0.10,
            roughness=0.12,
            coat_weight=1.0,
            coat_roughness=0.03,
            emission_image=ems_img,
            emission_strength=2.0,
        )
        mat_rear_badge = make_pbr_material(
            "Badge_RearScript",
            base_image=shiny_tex_alpha_img,
            use_image_alpha=True,
            metallic=0.82,
            roughness=0.20,
            blend_mode="BLEND",
            double_sided=True,
        )
        mat_side_marker = make_pbr_material(
            "SideMarker",
            base_image=shiny_tex_opaque_img,
            metallic=0.15,
            roughness=0.14,
            coat_weight=0.85,
            coat_roughness=0.04,
        )
        mat_crest = make_pbr_material(
            "Logo_PorscheCrest",
            base_image=crest_img,
            use_image_alpha=True,
            metallic=0.45,
            roughness=0.22,
            coat_weight=0.9,
            coat_roughness=0.04,
            blend_mode="BLEND",
            double_sided=True,
        )
        mat_plate = make_pbr_material(
            "LicensePlate",
            base_image=plate_color_img,
            normal_image=plate_nm_img,
            normal_strength=0.65,
            metallic=0.12,
            roughness=0.35,
            coat_weight=0.25,
            coat_roughness=0.12,
        )
        mat_trim_silver = make_pbr_material(
            "TrimSilver",
            base_color=(0.76, 0.78, 0.81, 1.0),
            metallic=0.92,
            roughness=0.18,
        )
        mat_trim_plastic = make_pbr_material(
            "TrimPlastic",
            base_color=(0.025, 0.027, 0.032, 1.0),
            metallic=0.06,
            roughness=0.62,
        )
        mat_underbody = make_pbr_material(
            "UnderbodyBlack",
            base_color=(0.018, 0.020, 0.024, 1.0),
            metallic=0.04,
            roughness=0.88,
        )
        mat_alloy_rim = make_pbr_material(
            "AlloyRim",
            base_color=(0.74, 0.76, 0.79, 1.0),
            metallic=0.92,
            roughness=0.18,
        )
        mat_wheel_inner = make_pbr_material(
            "BrakeRotor_Hub",
            base_color=(0.24, 0.25, 0.27, 1.0),
            metallic=0.82,
            roughness=0.34,
        )
        mat_tire = make_pbr_material(
            "TireRubber",
            base_color=(0.032, 0.034, 0.038, 1.0),
            normal_image=tire_nm_img,
            normal_strength=0.75,
            roughness_image=tire_rough_img,
            metallic=0.0,
            roughness=0.80,
        )
        mat_caliper = make_pbr_material(
            "BrakeCaliper",
            base_color=(0.68, 0.032, 0.030, 1.0),
            metallic=0.38,
            roughness=0.20,
            coat_weight=1.0,
            coat_roughness=0.05,
        )

        body_mat_map = {
            "paint": mat_body_paint,
            "window": mat_window_glass,
            "glass": mat_lamp_glass,
            "lights": mat_headlight,
            "logo": mat_crest,
            "license": mat_plate,
            "silver": mat_trim_silver,
            "plastic": mat_trim_plastic,
            "full_black": mat_underbody,
            "Material.001": mat_caliper,
        }
        wheel_mat_map = {
            "rubber": mat_tire,
            "silver": mat_alloy_rim,
            "plastic": mat_wheel_inner,
            "Material.001": mat_caliper,
        }

        # 6. Extract 4 separate wheel corners & subparts in source coordinates, un-steering front wheels
        wheel_parts: dict[str, dict[str, bpy.types.Object]] = {}
        # In source space (-Y front, +X left, -X right):
        #   After 180 deg Z rotation (+Y front, -X left, +X right):
        #     source (X>0, Y<0) -> FL (-X, +Y)
        #     source (X<0, Y<0) -> FR (+X, +Y)
        #     source (X>0, Y>0) -> RL (-X, -Y)
        #     source (X<0, Y>0) -> RR (+X, -Y)
        wheel_specs = [
            ("FL", front_wheel_src, lambda c: c.x > 0.0, True),
            ("FR", front_wheel_src, lambda c: c.x < 0.0, True),
            ("RL", rear_wheel_src, lambda c: c.x > 0.0, False),
            ("RR", rear_wheel_src, lambda c: c.x < 0.0, False),
        ]

        # Compute symmetric pre-steer front axle X/Y from Cylinder.001 rubber bounds
        front_centers = {}
        for code, src_o, x_pred, is_front in wheel_specs:
            tire_o = extract_submesh_by_predicate(
                src_o, f"_tmp_{code}_Tire", lambda c, m, xp=x_pred: xp(c) and m == "rubber", wheel_mat_map
            )
            rim_o = extract_submesh_by_predicate(
                src_o, f"_tmp_{code}_Rim", lambda c, m, xp=x_pred: xp(c) and m in ("silver", "plastic"), wheel_mat_map
            )
            cal_o = extract_submesh_by_predicate(
                src_o, f"_tmp_{code}_Caliper", lambda c, m, xp=x_pred: xp(c) and m == "Material.001", wheel_mat_map
            )
            wheel_parts[code] = {"Tire": tire_o, "Rim": rim_o, "BrakeCaliper": cal_o}
            if is_front:
                t_min, t_max = mesh_world_bounds([tire_o])
                front_centers[code] = (t_min + t_max) * 0.5

        # Symmetric front axle Y and |X| in source space
        sym_front_y = 0.5 * (front_centers["FL"].y + front_centers["FR"].y)
        sym_front_x_abs = 0.5 * (abs(front_centers["FL"].x) + abs(front_centers["FR"].x))
        for code in ("FL", "FR"):
            cur_ctr = front_centers[code]
            target_x = sym_front_x_abs if code == "FL" else -sym_front_x_abs
            target_ctr = Vector((target_x, sym_front_y, cur_ctr.z))
            unsteer = (
                Matrix.Translation(target_ctr)
                @ Matrix.Rotation(math.radians(FRONT_WHEEL_UNSTEER_DEG), 4, "Z")
                @ Matrix.Translation(-cur_ctr)
            )
            for part_obj in wheel_parts[code].values():
                if part_obj is not None:
                    part_obj.data.transform(unsteer)

        # Remove original combined wheel objects
        bpy.data.objects.remove(front_wheel_src, do_unlink=True)
        bpy.data.objects.remove(rear_wheel_src, do_unlink=True)

        # 7. Remap materials on all remaining body objects
        body_objs: list[bpy.types.Object] = []
        wheel_obj_set = {o for d in wheel_parts.values() for o in d.values() if o is not None}
        for o in list(bpy.data.objects):
            if o.type != "MESH" or o in wheel_obj_set:
                continue
            for idx, m in enumerate(o.data.materials):
                if m is None:
                    continue
                if m.name == "tex_shiny":
                    if o.name == "Plane.001":
                        o.data.materials[idx] = mat_taillight
                    elif o.name == "boot.003":
                        o.data.materials[idx] = mat_rear_badge
                    else:
                        o.data.materials[idx] = mat_side_marker
                elif m.name in body_mat_map:
                    o.data.materials[idx] = body_mat_map[m.name]
            body_objs.append(o)

        # 8. Transform all meshes into canonical Blender pre-export space:
        #    Rotate 180 deg Z (-Y front -> +Y front, +X left -> -X left, -X right -> +X right),
        #    scale uniformly to real metric length TARGET_LENGTH_M (4.491 m),
        #    center X and Y on overall vehicle bounds, and ground lowest tire Z at 0.0.
        all_meshes = body_objs + list(wheel_obj_set)
        rot_z_180 = Matrix.Rotation(math.radians(180.0), 4, "Z")
        for o in all_meshes:
            world = rot_z_180 @ o.matrix_world.copy()
            o.parent = None
            o.matrix_world = world
        bpy.context.view_layer.update()

        bpy.ops.object.select_all(action="DESELECT")
        for o in all_meshes:
            o.select_set(True)
        bpy.context.view_layer.objects.active = all_meshes[0]
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        bpy.context.view_layer.update()

        raw_min, raw_max = mesh_world_bounds(all_meshes)
        raw_len = raw_max.y - raw_min.y
        scale_factor = TARGET_LENGTH_M / raw_len
        scale_mat = Matrix.Scale(scale_factor, 4)
        for o in all_meshes:
            o.data.transform(scale_mat)
        bpy.context.view_layer.update()

        # Ground lowest tire point to Z = 0 and center X/Y
        tire_objs = [wheel_parts[c]["Tire"] for c in ("FL", "FR", "RL", "RR")]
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

        # 9. Compute exact symmetric axle pivots BEFORE decimation so FL/FR and RL/RR align perfectly
        pre_pivots: dict[str, tuple[Vector, float, float, float]] = {}
        for code in ("FL", "FR", "RL", "RR"):
            t_min, t_max = mesh_world_bounds([wheel_parts[code]["Tire"]])
            pre_pivots[code] = (
                (t_min + t_max) * 0.5,
                (t_max.z - t_min.z) * 0.5,
                t_max.x - t_min.x,
                t_min.z,
            )
        # Enforce exact left/right axle symmetry (sub-millimeter precision)
        for left_c, right_c in (("FL", "FR"), ("RL", "RR")):
            lp, lr, lw, lz = pre_pivots[left_c]
            rp, rr, rw, rz = pre_pivots[right_c]
            ax_x = 0.5 * (abs(lp.x) + abs(rp.x))
            ax_y = 0.5 * (lp.y + rp.y)
            ax_z = 0.5 * (lp.z + rp.z)
            pre_pivots[left_c] = (Vector((-ax_x, ax_y, ax_z)), 0.5 * (lr + rr), 0.5 * (lw + rw), min(lz, rz))
            pre_pivots[right_c] = (Vector((ax_x, ax_y, ax_z)), 0.5 * (lr + rr), 0.5 * (lw + rw), min(lz, rz))

        # Apply gentle targeted decimation for the runtime mesh budget
        for o in body_objs:
            ratio = BODY_DECIMATE_BY_OBJ.get(o.name, 1.0)
            if ratio < 0.99:
                decimate_object(o, ratio)
        for code in ("FL", "FR", "RL", "RR"):
            decimate_object(wheel_parts[code]["Rim"], WHEEL_RIM_DECIMATE)
            decimate_object(wheel_parts[code]["BrakeCaliper"], WHEEL_CALIPER_DECIMATE)
            decimate_object(wheel_parts[code]["Tire"], WHEEL_TIRE_DECIMATE)

        # 10. Assemble canonical hierarchy: Body + Wheel_FL/FR/RL/RR pivot parents
        body_mesh = join_objects(body_objs, "Body")

        wheel_meta: dict[str, Any] = {}
        for code in ("FL", "FR", "RL", "RR"):
            pivot, radius, width, ground_z = pre_pivots[code]

            hub = bpy.data.objects.new(f"Wheel_{code}", None)
            hub.empty_display_type = "PLAIN_AXES"
            hub.empty_display_size = 0.25
            bpy.context.scene.collection.objects.link(hub)
            hub.location = pivot

            for sub_kind in ("Tire", "Rim", "BrakeCaliper"):
                so = wheel_parts[code][sub_kind]
                if so is None:
                    continue
                so.data.transform(Matrix.Translation(-pivot))
                so.name = f"Wheel_{code}_{sub_kind}"
                so.data.name = so.name
                ensure_active_uv(so)
                so.parent = hub
                so.location = (0.0, 0.0, 0.0)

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
            "id": "carrera4s",
            "display_name": "Porsche 911 Carrera 4S (991.1)",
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
                "wheel_children": ["Tire", "Rim", "BrakeCaliper"],
            },
            "materials": {
                "body_paint": "BodyPaint",
                "glass": ["Glass_Windows", "Glass_LampLens"],
                "headlights": ["HeadlightEmissive"],
                "taillights": ["TaillightEmissive"],
                "all_materials": sorted(m.name for m in bpy.data.materials if m.users > 0),
            },
            "wheels": wheel_meta,
            "camera_anchors_gltf": {
                "chase": [0.0, 2.30, 6.05],
                "hood": [0.0, 0.92, -0.95],
                "cockpit": [-0.38, 1.02, 0.08],
                "cinematic_offset": [5.0, 3.1, 5.0],
                "look_height": 0.76,
            },
            "exhaust_tips_gltf": [
                [-0.56, 0.24, 2.18, 0.042],
                [-0.44, 0.24, 2.18, 0.042],
                [0.44, 0.24, 2.18, 0.042],
                [0.56, 0.24, 2.18, 0.042],
            ],
            "geometry_stats": {
                "source_tris_evaluated": source_tris_eval,
                "exported_tris": final_tris,
                "exported_verts": final_verts,
                "glb_size_bytes": glb_bytes,
                "glb_size_mb": round(glb_bytes / (1024 * 1024), 3),
                "embedded_images": len([i for i in bpy.data.images if i.users > 0]),
            },
            "textures_resolved": {
                "LicensePlate": "textures/2000px-German_license_plate.svg_1CC2.png (embossed suffixed duplicate, 1024px JPEG) + textures/NormalMap.png (1024px PNG normal)",
                "TaillightEmissive": "textures/cc0c064f1d5a40b488c273e823c6950e.png (resolved from stale //shiny_tex.png, 1024px JPEG) + textures/ems.png (512px JPEG emissive)",
                "Badge_RearScript": "textures/cc0c064f1d5a40b488c273e823c6950e.png (1024px PNG alpha)",
                "SideMarker": "textures/cc0c064f1d5a40b488c273e823c6950e.png (1024px JPEG)",
                "Logo_PorscheCrest": "textures/porsche_logo_PNG1.png (resolved from stale //porsche_logo_PNG1.png, 512px PNG alpha)",
                "TireRubber": "textures/677a43f68e274010962bb5d4d5b5e1ca.png (resolved from stale //tire_nor.PNG, 512px PNG normal) + textures/cc3819ca8dde4b94a3a4510926ff7187.png (resolved from stale //tire_spec.PNG, inverted to 512px roughness)",
            },
            "limitations": [
                "Source Blender 2.79 file stored non-metric scale (~7.57 units long) and -Y forward; scaled uniformly by ~0.5932 to 4.491 m metric length and rotated 180 deg Z to match glTF -Z forward.",
                "Excluded non-vehicle objects: ground shadow plane (Plane, shadow.png/shadow_5700.png), scene lamps (Hemi/Hemi.001), studio backdrop/spare objects on layers 2 and 12 (Cube, Cylinder.002, Sphere), and the 177k-tri legacy Blender-Internal inflated clearcoat duplicate shell (boot.011).",
                "Source front wheels (Cylinder.001) were statically posed at a 20 deg steering angle; both front wheels were un-rotated +20 deg Z and recentered symmetrically on the front axle so wheel spin and runtime steering behave cleanly.",
                "Source model has a simplified silhouette interior (dashboard Cube.001, basic seat shells Cube.002, dark cabin tub) without a separate steering wheel or gauge cluster; cockpit camera views will see minimal interior detail.",
                "Brake rotors are combined with the inner wheel hub/barrel mesh (BrakeRotor_Hub) inside Wheel_*_Rim, while red BrakeCaliper meshes are separated under each Wheel_* hub.",
            ],
        }
        METADATA_JSON.parent.mkdir(parents=True, exist_ok=True)
        METADATA_JSON.write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")

        print(f"EXPORTED: {OUTPUT_GLB} ({metadata['geometry_stats']['glb_size_mb']} MB, {final_tris} tris)")
        print(f"WROTE: {METADATA_JSON}")


if __name__ == "__main__":
    main()
