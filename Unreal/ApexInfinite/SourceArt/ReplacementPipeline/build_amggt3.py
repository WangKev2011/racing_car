"""Convert the supplied Mercedes-AMG GT3 Evo GLB into a canonical shared game-ready GLB.

Source:
  Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/mercedes-amg-gt3-wwwvecarzcom/source/amg_evo_3.glb
  Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/mercedes-amg-gt3-wwwvecarzcom/textures/

Outputs:
  Unreal/ApexInfinite/SourceArt/Models/vehicles/amggt3.glb
  Unreal/ApexInfinite/SourceArt/ReplacementPipeline/amggt3_metadata.json

Canonical conventions:
  - Metric scale (meters), ground at glTF y = 0, centered on glTF x / z
  - glTF orientation: -Z front, +Y up, +X passenger/right (-X driver/left)
  - Blender pre-export orientation (export_yup=True): +Y front, +Z up, +X right
  - Separate wheel pivot parents Wheel_FL, Wheel_FR, Wheel_RL, Wheel_RR centered at axles
    with child Tire, Rim, BrakeRotor, BrakeCaliper meshes
  - Primary body geometry named Body (plus optional SteeringWheel pivot)
  - Primary body paint material named BodyPaint with supplied livery texture
  - All textures embedded (JPEG for opaque, PNG for alpha/normal maps), standard glTF 2.0

Run with:
  blender -b --disable-autoexec -P Unreal/ApexInfinite/SourceArt/ReplacementPipeline/build_amggt3.py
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
    / "Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/mercedes-amg-gt3-wwwvecarzcom"
)
SOURCE_GLB = SOURCE_DIR / "source/amg_evo_3.glb"
TEXTURES_DIR = SOURCE_DIR / "textures"
OUTPUT_GLB = REPO_ROOT / "Unreal/ApexInfinite/SourceArt/Models/vehicles/amggt3.glb"
METADATA_JSON = Path(__file__).resolve().parent / "amggt3_metadata.json"

# Overlapping / variant / motion-blur meshes in the ACC-derived source asset that
# cause z-fighting or obscure the 3D wheels / cockpit if left enabled.
DROP_EXACT_OR_SUBSTR = (
    "_BLUR_MESH_",
    "RIM_BLUR_",
    "belt_static_on",       # Floating driver-buckled harness; keep unbuckled belt_static_off
    "EXT_Banner002",        # Alternate windshield banner overlapping EXT_Banner001
    "MOTEC2_RL_PIT",        # Coplanar overlay on MOTEC display
    "LED_RPM_LIMITER_1",    # Coplanar overlay on LED_RPM_LIMITER_OFF
    "LED_RPM_TC",           # Coplanar overlay on LED_RPM_LIMITER_OFF
    "DISPALY_MESH2",        # 9 coplanar warning-light overlays stacked on Material_350 dash
    "DISPALY_MESH3",
    "DISPALY_MESH4",
    "DISPALY_MESH5",
    "DISPALY_MESH7",
    "DISPALY_MESH8",
    "DISPALY_MESH9",
    "DISPALY_MESH10",
    "DISPALY_MESH11",
    "numberplate_b_",       # Coplanar duplicate of numberplate_a on doors
    "numberplate_c_",       # Alternate front-fender numberplate adjacent to door numberplate_a
    "numberplate_d_",       # Coplanar duplicate of numberplate_a on doors
    "numberplate_e_",       # Alternate hood numberplate obscuring hood livery decals
    "INT_Windshield001",    # Inner duplicate windshield layer (keep single-sided EXT_Windows)
    "INT_Windows001",       # Inner duplicate rear/quarter glass layer
    "INT_Window_Door_",     # Inner duplicate door glass layer
)

WHEEL_SIDE_MAP = {
    "LF": "FL",
    "RF": "FR",
    "LR": "RL",
    "RR": "RR",
}

# Per-material decimation targets (ratio < 1.0 applies COLLAPSE decimate preserving UVs).
# Exterior paint/glass/lights stay high quality; dense hidden/interior meshes are simplified.
DECIMATE_BY_MAT = {
    "BodyPaint": 0.65,
    "EXT_Carbon": 0.55,
    "EXT_Mechanics": 0.35,
    "EXT_Wing_Metal": 0.55,
    "EXT_Exhaust": 0.45,
    "EXT_Lighthouse": 0.55,
    "EXT_Chrome": 0.55,
    "EXT_Grille_Chrome": 0.55,
    "EXT_Calipers": 0.45,
    "amg_gt3_rims": 0.36,
    "INT_Occlusion_Inst": 0.20,
    "INT_ELECTRONICS": 0.20,
    "INT_Carbon": 0.25,
    "INT_Cage": 0.30,
    "INT_NET": 0.30,
    "INT_Steer": 0.35,
    "INT_Steer_Buttons": 0.35,
    "INT_Dash_Alcantara": 0.35,
    "INT_Seat": 0.35,
    "INT_DECALS": 0.35,
}


def should_drop_object(name: str) -> bool:
    return any(tok in name for tok in DROP_EXACT_OR_SUBSTR)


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


def strip_extra_uv_layers(obj: bpy.types.Object) -> None:
    """Keep only the primary UVMap layer (removes 3-4 redundant empty/duplicate UV sets)."""
    if obj.type != "MESH" or not obj.data:
        return
    uvs = obj.data.uv_layers
    while len(uvs) > 1:
        uvs.remove(uvs[-1])
    if len(uvs) == 1:
        uvs[0].name = "UVMap"
        uvs.active_index = 0


def optimize_image(
    img: bpy.types.Image,
    tmp_dir: Path,
    max_dim: int,
    as_jpeg: bool,
    jpeg_quality: int = 88,
    colorspace: str = "sRGB",
) -> bpy.types.Image:
    """Resize an image in-place if larger than max_dim and repack as JPEG or PNG."""
    w, h = img.size[0], img.size[1]
    if w == 0 or h == 0:
        return img
    if max(w, h) > max_dim:
        scale = max_dim / float(max(w, h))
        nw = max(16, int(round(w * scale)))
        nh = max(16, int(round(h * scale)))
        img.scale(nw, nh)

    safe_name = "".join(c if c.isalnum() or c in "_-" else "_" for c in img.name)
    ext = ".jpg" if as_jpeg else ".png"
    out_path = tmp_dir / f"{safe_name}{ext}"

    scene = bpy.context.scene
    scene.render.image_settings.file_format = "JPEG" if as_jpeg else "PNG"
    scene.render.image_settings.color_mode = "RGB" if as_jpeg else "RGBA"
    if as_jpeg:
        scene.render.image_settings.quality = jpeg_quality
    else:
        scene.render.image_settings.compression = 90

    # Save via save_render or direct image save
    img.filepath_raw = str(out_path)
    img.file_format = "JPEG" if as_jpeg else "PNG"
    if as_jpeg:
        # Use Blender's image.save with JPEG settings via scene render settings
        img.save(filepath=str(out_path), quality=jpeg_quality)
    else:
        img.save(filepath=str(out_path))

    # Reload from disk so glTF exporter sees the clean JPEG/PNG bytes and packs cleanly
    new_img = bpy.data.images.load(str(out_path), check_existing=False)
    new_img.name = safe_name
    try:
        new_img.colorspace_settings.name = colorspace
    except Exception:
        pass
    new_img.pack()
    return new_img


def load_external_image(
    filename: str,
    tmp_dir: Path,
    max_dim: int,
    as_jpeg: bool,
    jpeg_quality: int = 88,
    colorspace: str = "sRGB",
    flip_y: bool = False,
) -> bpy.types.Image:
    src = TEXTURES_DIR / filename
    if not src.exists():
        raise FileNotFoundError(f"Missing expected Mercedes texture: {src}")
    img = bpy.data.images.load(str(src), check_existing=False)
    img.name = Path(filename).stem
    if flip_y and img.size[0] > 0 and img.size[1] > 0:
        w, h = img.size[0], img.size[1]
        if max(w, h) > max_dim:
            scale = max_dim / float(max(w, h))
            w = max(16, int(round(w * scale)))
            h = max(16, int(round(h * scale)))
            img.scale(w, h)
        row_stride = w * 4
        px = list(img.pixels[:])
        flipped = [0.0] * len(px)
        for y in range(h):
            s0 = y * row_stride
            d0 = (h - 1 - y) * row_stride
            flipped[d0:d0 + row_stride] = px[s0:s0 + row_stride]
        img.pixels.foreach_set(flipped)
        img.update()
    opt = optimize_image(img, tmp_dir, max_dim=max_dim, as_jpeg=as_jpeg, jpeg_quality=jpeg_quality, colorspace=colorspace)
    if opt != img:
        bpy.data.images.remove(img)
    return opt


def build_pbr_material(
    mat: bpy.types.Material,
    base_color: tuple[float, float, float, float] | None = None,
    base_image: bpy.types.Image | None = None,
    base_tint: tuple[float, float, float, float] | None = None,
    normal_image: bpy.types.Image | None = None,
    normal_strength: float = 0.7,
    metallic: float = 0.0,
    roughness: float = 0.5,
    coat_weight: float = 0.0,
    coat_roughness: float = 0.05,
    alpha: float = 1.0,
    use_image_alpha: bool = False,
    emission_image: bpy.types.Image | None = None,
    emission_color: tuple[float, float, float, float] | None = None,
    emission_strength: float = 0.0,
    blend_mode: str = "OPAQUE",
    double_sided: bool = False,
) -> None:
    """Rebuild a clean glTF-compatible Principled BSDF node tree."""
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (400, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (100, 0)
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = coat_weight
        bsdf.inputs["Coat Roughness"].default_value = coat_roughness

    tex_node = None
    if base_image is not None:
        tex_node = nt.nodes.new("ShaderNodeTexImage")
        tex_node.location = (-350, 150)
        tex_node.image = base_image
        if base_tint is not None:
            mix = nt.nodes.new("ShaderNodeMix")
            mix.data_type = "RGBA"
            mix.blend_type = "MULTIPLY"
            mix.location = (-120, 150)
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

    if normal_image is not None:
        ntex = nt.nodes.new("ShaderNodeTexImage")
        ntex.location = (-350, -180)
        ntex.image = normal_image
        nmap = nt.nodes.new("ShaderNodeNormalMap")
        nmap.location = (-120, -180)
        nmap.inputs["Strength"].default_value = normal_strength
        nt.links.new(ntex.outputs["Color"], nmap.inputs["Color"])
        nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])

    if emission_strength > 0.0:
        if emission_image is not None:
            if emission_image == base_image and tex_node is not None:
                nt.links.new(tex_node.outputs["Color"], bsdf.inputs["Emission Color"])
            else:
                etex = nt.nodes.new("ShaderNodeTexImage")
                etex.location = (-350, -400)
                etex.image = emission_image
                nt.links.new(etex.outputs["Color"], bsdf.inputs["Emission Color"])
        elif emission_color is not None:
            bsdf.inputs["Emission Color"].default_value = emission_color
        bsdf.inputs["Emission Strength"].default_value = emission_strength

    # Blend & culling settings
    if hasattr(mat, "blend_method"):
        mat.blend_method = "BLEND" if blend_mode == "BLEND" else ("CLIP" if blend_mode == "CLIP" else "OPAQUE")
    if hasattr(mat, "surface_render_method"):
        mat.surface_render_method = "BLENDED" if blend_mode == "BLEND" else "DITHERED"
    mat.use_backface_culling = not double_sided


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
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    out = bpy.context.view_layer.objects.active
    out.name = name
    out.data.name = name
    return out


def main() -> None:
    print("=== Building Mercedes-AMG GT3 canonical GLB ===")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(SOURCE_GLB))

    source_meshes_all = [o for o in bpy.data.objects if o.type == "MESH"]
    source_tris_raw = count_tris(source_meshes_all)
    print(f"Imported {len(source_meshes_all)} meshes, {source_tris_raw} tris")

    # 1. Drop overlapping / motion-blur / variant meshes
    dropped_names: list[str] = []
    for o in list(bpy.data.objects):
        if o.type == "MESH" and should_drop_object(o.name):
            dropped_names.append(o.name)
            bpy.data.objects.remove(o, do_unlink=True)
    print(f"Dropped {len(dropped_names)} overlapping/blur meshes")

    # 2. Detach all kept meshes, scale x100 to meters, rotate 180 deg around Z
    #    so Blender space becomes: +Y front, +Z up, +X right (-X left/driver).
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    xform = Matrix.Rotation(math.radians(180.0), 4, "Z") @ Matrix.Scale(100.0, 4)

    for o in meshes:
        world = xform @ o.matrix_world.copy()
        o.parent = None
        o.matrix_world = world
    bpy.context.view_layer.update()

    # Remove all source empties
    for o in list(bpy.data.objects):
        if o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)

    # Apply transforms so all vertex coordinates are in world meters
    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.context.view_layer.update()

    # 3. Compute ground alignment (lowest tire Z = 0) and horizontal centering (X/Y center = 0)
    tire_objs = [o for o in meshes if o.name.startswith("TYRE_")]
    tire_min, _ = mesh_world_bounds(tire_objs)
    # Center X/Y using exterior body/carbon bounds (exclude tall thin antenna bias)
    body_ref_objs = [o for o in meshes if not o.name.startswith("Antenna")]
    body_min, body_max = mesh_world_bounds(body_ref_objs)
    offset = Vector((
        -(body_min.x + body_max.x) * 0.5,
        -(body_min.y + body_max.y) * 0.5,
        -tire_min.z,
    ))
    offset_mat = Matrix.Translation(offset)
    for o in meshes:
        o.data.transform(offset_mat)
        strip_extra_uv_layers(o)
    bpy.context.view_layer.update()

    # 4. Optimize embedded & external textures and rebuild PBR materials
    with tempfile.TemporaryDirectory(prefix="amggt3_tex_") as tmp_str:
        tmp_dir = Path(tmp_str)

        # Grab original embedded image references by material before rebuilding
        orig_mat_img: dict[str, bpy.types.Image] = {}
        orig_mat_norm: dict[str, bpy.types.Image] = {}
        for m in bpy.data.materials:
            if not m.node_tree:
                continue
            for n in m.node_tree.nodes:
                if n.type == "TEX_IMAGE" and n.image:
                    # Check if linked to Normal Map
                    is_norm = any(
                        l.to_node.type == "NORMAL_MAP"
                        for out_s in n.outputs
                        for l in out_s.links
                    )
                    if is_norm:
                        orig_mat_norm[m.name] = n.image
                    else:
                        orig_mat_img[m.name] = n.image

        # Optimize reused embedded images once
        opt_cache: dict[str, bpy.types.Image] = {}

        def get_opt_embedded(
            img: bpy.types.Image | None,
            max_dim: int = 512,
            as_jpeg: bool = True,
            colorspace: str = "sRGB",
        ) -> bpy.types.Image | None:
            if img is None:
                return None
            key = f"{img.name}_{max_dim}_{as_jpeg}_{colorspace}"
            if key not in opt_cache:
                opt_cache[key] = optimize_image(
                    img, tmp_dir, max_dim=max_dim, as_jpeg=as_jpeg, jpeg_quality=88, colorspace=colorspace
                )
            return opt_cache[key]

        # Load resolved external textures from source textures/ folder
        skin_img = load_external_image("EXT_Skin_Colour.png", tmp_dir, max_dim=2048, as_jpeg=True, jpeg_quality=90)
        banner_img = load_external_image("EXT_Banner_Colour.png", tmp_dir, max_dim=1024, as_jpeg=False)
        carbon_nm_img = load_external_image("carbon_n_vecarz.png", tmp_dir, max_dim=256, as_jpeg=False, colorspace="Non-Color")
        alcantara_img = load_external_image("intgrigiooctans1_diff.png", tmp_dir, max_dim=512, as_jpeg=True, jpeg_quality=82)
        alcantara_nm_img = load_external_image("intgrigiooctans1_diff_nm.png", tmp_dir, max_dim=256, as_jpeg=False, colorspace="Non-Color")
        tyre_nm_img = load_external_image("Merc_AMG_exterior_tyre_NM.png", tmp_dir, max_dim=512, as_jpeg=False, colorspace="Non-Color", flip_y=True)

        # Consolidate duplicate materials first
        merge_map = {
            "EXT_Carpaint_Inst": "BodyPaint",
            "EXT_Carpaint_Inst_0": "BodyPaint",
            "EXT_Carpaint_Inst_1": "BodyPaint",
            "EXT_Calipers_0": "EXT_Calipers",
            "EXT_Emissive_Light_Front": "HeadlightEmissive",
            "EXT_Emissive_Light_Front_0": "HeadlightEmissive",
            "EXT_Emissive_Light_Rear": "TaillightEmissive",
            "EXT_Mechanics_Carbon": "EXT_Carbon",
            "MI_INT_Glass_0": "MI_INT_Glass",
            "Details_door": "EXT_Details",
            "EXT_Detail_Screws": "EXT_Details",
            "EXT_Caliperdetails": "EXT_Details",
            "INT_Auxlight": "AUX_LIGHT",
        }

        canonical_mats: dict[str, bpy.types.Material] = {}
        for old_name, new_name in merge_map.items():
            if new_name not in canonical_mats:
                existing = bpy.data.materials.get(new_name) or bpy.data.materials.get(old_name)
                if existing is not None:
                    existing.name = new_name
                    canonical_mats[new_name] = existing

        # Reassign merged materials on all meshes and unflip V for external textures
        # (source GLB stored DirectX-style negative V in [-1, 0] for meshes whose external
        #  PNGs were not pre-flipped like the embedded glTF images).
        for o in meshes:
            needs_v_unflip = False
            for idx, m in enumerate(o.data.materials):
                if m and m.name in merge_map:
                    target = canonical_mats.get(merge_map[m.name])
                    if target:
                        o.data.materials[idx] = target
                cur = o.data.materials[idx]
                if cur and cur.name in ("BodyPaint", "EXT_Banner"):
                    needs_v_unflip = True
            if needs_v_unflip and o.data.uv_layers:
                uv_data = o.data.uv_layers[0].data
                for loop_uv in uv_data:
                    loop_uv.uv.y = -loop_uv.uv.y

        # Ensure BodyPaint exists
        body_paint_mat = bpy.data.materials.get("BodyPaint")
        if body_paint_mat is None:
            raise RuntimeError("Failed to locate/create BodyPaint material")

        # Configure every active material
        active_mats = {m for o in meshes for m in o.data.materials if m}
        for m in active_mats:
            mn = m.name
            if mn == "BodyPaint":
                build_pbr_material(
                    m,
                    base_image=skin_img,
                    metallic=0.18,
                    roughness=0.18,
                    coat_weight=1.0,
                    coat_roughness=0.04,
                )
            elif mn == "EXT_Banner":
                build_pbr_material(
                    m,
                    base_image=banner_img,
                    use_image_alpha=True,
                    metallic=0.0,
                    roughness=0.25,
                    blend_mode="BLEND",
                    double_sided=True,
                )
            elif mn == "EXT_Windows":
                build_pbr_material(
                    m,
                    base_color=(0.04, 0.055, 0.075, 1.0),
                    metallic=0.15,
                    roughness=0.05,
                    coat_weight=1.0,
                    coat_roughness=0.03,
                    alpha=0.38,
                    blend_mode="BLEND",
                    double_sided=False,
                )
            elif mn == "MI_INT_Glass":
                build_pbr_material(
                    m,
                    base_color=(0.05, 0.06, 0.075, 1.0),
                    metallic=0.08,
                    roughness=0.18,
                    alpha=0.45,
                    blend_mode="BLEND",
                    double_sided=True,
                )
            elif mn in ("EXT_Headlight_Glass", "EXT_Glass_Emissive_Rear"):
                build_pbr_material(
                    m,
                    base_color=(0.82, 0.86, 0.90, 1.0) if "Headlight" in mn else (0.35, 0.04, 0.04, 1.0),
                    metallic=0.08,
                    roughness=0.05,
                    coat_weight=1.0,
                    coat_roughness=0.02,
                    alpha=0.26 if "Headlight" in mn else 0.42,
                    blend_mode="BLEND",
                    double_sided=False,
                )
            elif mn == "HeadlightEmissive":
                img = get_opt_embedded(orig_mat_img.get("EXT_Emissive_Light_Front") or orig_mat_img.get("EXT_Emissive_Light_Front_0"), max_dim=1024, as_jpeg=True)
                build_pbr_material(
                    m,
                    base_image=img,
                    metallic=0.15,
                    roughness=0.18,
                    emission_image=img,
                    emission_strength=1.4,
                )
            elif mn == "TaillightEmissive":
                img = get_opt_embedded(orig_mat_img.get("EXT_Emissive_Light_Rear"), max_dim=1024, as_jpeg=True)
                build_pbr_material(
                    m,
                    base_image=img,
                    metallic=0.12,
                    roughness=0.18,
                    emission_image=img,
                    emission_strength=1.3,
                )
            elif mn == "EXT_Carbon":
                build_pbr_material(
                    m,
                    base_color=(0.032, 0.035, 0.040, 1.0),
                    normal_image=carbon_nm_img,
                    normal_strength=0.65,
                    metallic=0.22,
                    roughness=0.26,
                    coat_weight=0.75,
                    coat_roughness=0.08,
                )
            elif mn in ("INT_Carbon", "INT_Steer_Carbon"):
                build_pbr_material(
                    m,
                    base_color=(0.036, 0.039, 0.044, 1.0),
                    normal_image=carbon_nm_img,
                    normal_strength=0.55,
                    metallic=0.15,
                    roughness=0.40,
                )
            elif mn in ("EXT_Chrome", "EXT_Grille_Chrome", "EXT_Logo", "INT_Steer_Logo"):
                build_pbr_material(
                    m,
                    base_color=(0.82, 0.84, 0.87, 1.0),
                    metallic=0.95,
                    roughness=0.14,
                )
            elif mn == "MIRROR":
                build_pbr_material(
                    m,
                    base_color=(0.88, 0.90, 0.92, 1.0),
                    metallic=0.98,
                    roughness=0.04,
                )
            elif mn == "EXT_Wing_Metal":
                build_pbr_material(
                    m,
                    base_color=(0.055, 0.06, 0.068, 1.0),
                    metallic=0.85,
                    roughness=0.28,
                )
            elif mn == "EXT_Calipers":
                build_pbr_material(
                    m,
                    base_color=(0.64, 0.055, 0.045, 1.0),
                    metallic=0.55,
                    roughness=0.22,
                    coat_weight=0.85,
                    coat_roughness=0.06,
                )
            elif mn == "EXT_Disc":
                img = get_opt_embedded(orig_mat_img.get(mn), max_dim=512, as_jpeg=True)
                build_pbr_material(m, base_image=img, metallic=0.88, roughness=0.30)
            elif mn == "amg_gt3_rims":
                img = get_opt_embedded(orig_mat_img.get(mn), max_dim=512, as_jpeg=True)
                # Image_31 is bright AO map; multiply by satin gunmetal tint so rims look metallic alloy
                build_pbr_material(
                    m,
                    base_image=img,
                    base_tint=(0.24, 0.25, 0.27, 1.0),
                    metallic=0.86,
                    roughness=0.24,
                )
            elif mn == "amg_gt3_tyres":
                img = get_opt_embedded(orig_mat_img.get(mn), max_dim=1024, as_jpeg=True)
                build_pbr_material(
                    m,
                    base_image=img,
                    normal_image=tyre_nm_img,
                    normal_strength=0.65,
                    metallic=0.0,
                    roughness=0.78,
                )
            elif mn == "EXT_Exhaust":
                build_pbr_material(m, base_color=(0.45, 0.42, 0.38, 1.0), metallic=0.90, roughness=0.30)
            elif mn == "EXT_Exhaust_Internal":
                build_pbr_material(m, base_color=(0.03, 0.03, 0.03, 1.0), metallic=0.40, roughness=0.75)
            elif mn == "EXT_Exhaust_Fabric":
                build_pbr_material(m, base_color=(0.14, 0.13, 0.11, 1.0), metallic=0.0, roughness=0.88)
            elif mn == "EXT_Hooks":
                build_pbr_material(m, base_color=(0.72, 0.04, 0.04, 1.0), metallic=0.35, roughness=0.32)
            elif mn == "EXT_Wheelhouse":
                build_pbr_material(m, base_color=(0.02, 0.02, 0.025, 1.0), metallic=0.05, roughness=0.88)
            elif mn in ("EXT_Grid", "Radiators", "EXT_Mechanics_detail"):
                build_pbr_material(m, base_color=(0.05, 0.055, 0.06, 1.0), metallic=0.65, roughness=0.42)
            elif mn == "EXT_Lighthouse":
                build_pbr_material(m, base_color=(0.04, 0.045, 0.055, 1.0), metallic=0.45, roughness=0.22)
            elif mn in ("INT_Dash_Alcantara", "INT_Steer_Alcantara", "INT_Seat"):
                build_pbr_material(
                    m,
                    base_image=alcantara_img,
                    base_tint=(0.18, 0.18, 0.19, 1.0),
                    normal_image=alcantara_nm_img,
                    normal_strength=0.45,
                    metallic=0.0,
                    roughness=0.90,
                )
            elif mn == "INT_Occlusion_Inst":
                build_pbr_material(m, base_color=(0.045, 0.048, 0.052, 1.0), metallic=0.18, roughness=0.68)
            elif mn == "INT_Cage":
                build_pbr_material(m, base_color=(0.075, 0.08, 0.088, 1.0), metallic=0.72, roughness=0.35)
            elif mn in ("INT_Steer", "INT_Steer_Shaft"):
                build_pbr_material(m, base_color=(0.05, 0.052, 0.058, 1.0), metallic=0.55, roughness=0.35)
            elif mn == "MOTEC":
                build_pbr_material(m, base_color=(0.03, 0.035, 0.04, 1.0), metallic=0.1, roughness=0.20)
            elif mn in ("Material_350", "Lumirank"):
                img = get_opt_embedded(orig_mat_img.get(mn), max_dim=512, as_jpeg=True)
                build_pbr_material(
                    m,
                    base_image=img,
                    metallic=0.0,
                    roughness=0.22,
                    emission_image=img,
                    emission_strength=1.1,
                )
            elif mn == "AUX_LIGHT":
                img = get_opt_embedded(orig_mat_img.get(mn), max_dim=256, as_jpeg=True)
                build_pbr_material(m, base_image=img, metallic=0.1, roughness=0.25, emission_image=img, emission_strength=0.6)
            elif mn == "INT_LED":
                img = get_opt_embedded(orig_mat_img.get(mn), max_dim=256, as_jpeg=False)
                build_pbr_material(m, base_image=img, use_image_alpha=True, roughness=0.25, emission_image=img, emission_strength=0.8, blend_mode="BLEND")
            elif mn == "INT_LED_0":
                img = get_opt_embedded(orig_mat_img.get(mn), max_dim=256, as_jpeg=True)
                build_pbr_material(m, base_image=img, roughness=0.25, emission_image=img, emission_strength=0.5)
            elif mn == "INT_NET":
                img = get_opt_embedded(orig_mat_img.get(mn), max_dim=256, as_jpeg=True)
                nimg = get_opt_embedded(orig_mat_norm.get(mn), max_dim=256, as_jpeg=False, colorspace="Non-Color")
                build_pbr_material(m, base_image=img, normal_image=nimg, normal_strength=0.7, metallic=0.0, roughness=0.85, double_sided=True)
            elif mn == "NUMBERPLATE_2018_EMISSIVE_PRO":
                img = get_opt_embedded(orig_mat_img.get(mn), max_dim=512, as_jpeg=True)
                build_pbr_material(m, base_image=img, metallic=0.05, roughness=0.28)
            elif mn in ("EXT_Mechanics", "EXT_Details", "INT_DECALS", "INT_ELECTRONICS", "INT_Steer_Buttons", "BELT_Schroth", "PISTON"):
                max_d = 1024 if mn in ("EXT_Details", "INT_DECALS") else 512
                img = get_opt_embedded(orig_mat_img.get(mn), max_dim=max_d, as_jpeg=True)
                met = 0.45 if mn in ("EXT_Mechanics", "PISTON") else (0.25 if mn == "EXT_Details" else 0.1)
                rgh = 0.45 if mn in ("EXT_Mechanics", "EXT_Details", "PISTON") else 0.65
                build_pbr_material(m, base_image=img, metallic=met, roughness=rgh)
            else:
                img = get_opt_embedded(orig_mat_img.get(mn), max_dim=512, as_jpeg=True)
                build_pbr_material(m, base_image=img, base_color=(0.12, 0.12, 0.13, 1.0) if img is None else None, metallic=0.2, roughness=0.5)

        # 5. Partition meshes into Body, SteeringWheel, and 4 Wheel hubs (Tire/Rim/BrakeRotor/BrakeCaliper)
        wheel_parts: dict[str, dict[str, list[bpy.types.Object]]] = {
            c: {"Tire": [], "Rim": [], "BrakeRotor": [], "BrakeCaliper": []}
            for c in ("FL", "FR", "RL", "RR")
        }
        steer_objs: list[bpy.types.Object] = []
        body_objs: list[bpy.types.Object] = []

        for o in meshes:
            n = o.name
            matched_wheel = False
            for src_code, dst_code in WHEEL_SIDE_MAP.items():
                if n.startswith(f"TYRE_{src_code}_"):
                    wheel_parts[dst_code]["Tire"].append(o)
                    matched_wheel = True
                    break
                if n.startswith(f"RIM_{src_code}_"):
                    wheel_parts[dst_code]["Rim"].append(o)
                    matched_wheel = True
                    break
                if n.startswith(f"Disc_{src_code}_"):
                    wheel_parts[dst_code]["BrakeRotor"].append(o)
                    matched_wheel = True
                    break
                if n.startswith(f"Caliper_{src_code}_"):
                    wheel_parts[dst_code]["BrakeCaliper"].append(o)
                    matched_wheel = True
                    break
            if matched_wheel:
                continue
            if n.startswith("INT_Steer") or n.startswith("INT_DECALS002"):
                steer_objs.append(o)
            else:
                body_objs.append(o)

        # 6. Apply targeted per-material geometry optimization before joining
        for o in meshes:
            mat_name = o.data.materials[0].name if o.data.materials and o.data.materials[0] else ""
            ratio = DECIMATE_BY_MAT.get(mat_name, 1.0)
            if ratio < 0.99:
                decimate_object(o, ratio)

        # 7. Assemble canonical hierarchy
        body_mesh = join_objects(body_objs, "Body")

        # Steering wheel pivot (centered on steering wheel mesh bounds)
        steer_mesh = None
        steer_center_blender = None
        if steer_objs:
            s_min, s_max = mesh_world_bounds(steer_objs)
            steer_center_blender = (s_min + s_max) * 0.5
            for o in steer_objs:
                o.data.transform(Matrix.Translation(-steer_center_blender))
            steer_mesh = join_objects(steer_objs, "SteeringWheel")
            steer_mesh.location = steer_center_blender

        wheel_meta: dict[str, Any] = {}
        wheel_empties: list[bpy.types.Object] = []
        for code in ("FL", "FR", "RL", "RR"):
            t_min, t_max = mesh_world_bounds(wheel_parts[code]["Tire"])
            pivot = (t_min + t_max) * 0.5
            radius = (t_max.z - t_min.z) * 0.5
            width = t_max.x - t_min.x

            hub = bpy.data.objects.new(f"Wheel_{code}", None)
            hub.empty_display_type = "PLAIN_AXES"
            hub.empty_display_size = 0.25
            bpy.context.scene.collection.objects.link(hub)
            hub.location = pivot
            wheel_empties.append(hub)

            for sub_kind in ("Tire", "Rim", "BrakeRotor", "BrakeCaliper"):
                sub_list = wheel_parts[code][sub_kind]
                if not sub_list:
                    continue
                for so in sub_list:
                    so.data.transform(Matrix.Translation(-pivot))
                joined = join_objects(sub_list, f"Wheel_{code}_{sub_kind}")
                joined.parent = hub
                joined.location = (0.0, 0.0, 0.0)

            wheel_meta[code] = {
                "center_gltf": blender_to_gltf_vec(pivot),
                "center_blender": [round(float(pivot.x), 5), round(float(pivot.y), 5), round(float(pivot.z), 5)],
                "radius_m": round(float(radius), 5),
                "width_m": round(float(width), 5),
                "ground_contact_y_gltf": round(float(t_min.z), 5),
            }

        bpy.context.view_layer.update()

        # Purge orphaned data blocks (images, materials, meshes) so GLB stays lean
        bpy.ops.outliner.orphans_purge(do_local_ids=True, do_linked_ids=True, do_recursive=True)

        # Compute final bounds & stats
        final_meshes = [o for o in bpy.data.objects if o.type == "MESH"]
        f_min, f_max = mesh_world_bounds(final_meshes)
        # Roof height excluding whip antenna
        body_no_ant_zmax = max(
            p.z for v in body_mesh.data.vertices
            for p in [body_mesh.matrix_world @ v.co]
            if not (abs(p.x) < 0.06 and p.z > 1.29)
        )
        final_tris = count_tris(final_meshes)
        final_verts = sum(len(o.data.vertices) for o in final_meshes)

        # 8. Export canonical GLB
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

        # 9. Compute recommended camera anchors (glTF space: -Z front, +Y up, +X right)
        driver_x = float(steer_center_blender.x) if steer_center_blender else -0.40
        hood_y = 0.96
        hood_z = -0.95
        cockpit_y = 1.03
        cockpit_z = 0.24
        metadata = {
            "id": "amggt3",
            "display_name": "Mercedes-AMG GT3 Evo",
            "source_asset": str(SOURCE_GLB.relative_to(REPO_ROOT)).replace("\\", "/"),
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
                "height_y_total_with_antenna": round(float(f_max.z - f_min.z), 4),
                "height_y_roof": round(float(body_no_ant_zmax - f_min.z), 4),
                "wheelbase_m": round(float(wheel_meta["FL"]["center_blender"][1] - wheel_meta["RL"]["center_blender"][1]), 4),
                "front_track_m": round(float(wheel_meta["FR"]["center_blender"][0] - wheel_meta["FL"]["center_blender"][0]), 4),
                "rear_track_m": round(float(wheel_meta["RR"]["center_blender"][0] - wheel_meta["RL"]["center_blender"][0]), 4),
            },
            "bounds_gltf": {
                "min": [round(float(f_min.x), 4), round(float(f_min.z), 4), round(float(-f_max.y), 4)],
                "max": [round(float(f_max.x), 4), round(float(f_max.z), 4), round(float(-f_min.y), 4)],
            },
            "nodes": {
                "body": "Body",
                "steering_wheel": "SteeringWheel" if steer_mesh else None,
                "wheels": ["Wheel_FL", "Wheel_FR", "Wheel_RL", "Wheel_RR"],
                "wheel_children": ["Tire", "Rim", "BrakeRotor", "BrakeCaliper"],
            },
            "materials": {
                "body_paint": "BodyPaint",
                "glass": ["EXT_Windows", "MI_INT_Glass", "EXT_Headlight_Glass", "EXT_Glass_Emissive_Rear"],
                "headlights": ["HeadlightEmissive"],
                "taillights": ["TaillightEmissive"],
                "all_materials": sorted(m.name for m in bpy.data.materials if m.users > 0),
            },
            "wheels": wheel_meta,
            "camera_anchors_gltf": {
                "chase": [0.0, 2.38, 6.35],
                "hood": [0.0, hood_y, hood_z],
                "cockpit": [round(driver_x, 4), cockpit_y, cockpit_z],
                "cinematic_offset": [5.4, 3.2, 5.4],
                "look_height": 0.78,
            },
            "steering_wheel_center_gltf": blender_to_gltf_vec(steer_center_blender) if steer_center_blender else None,
            "exhaust_tips_gltf": [
                [-0.99, 0.20, 0.16, 0.045],
                [0.99, 0.20, 0.16, 0.045],
            ],
            "geometry_stats": {
                "source_tris": source_tris_raw,
                "exported_tris": final_tris,
                "exported_verts": final_verts,
                "glb_size_bytes": glb_bytes,
                "glb_size_mb": round(glb_bytes / (1024 * 1024), 3),
                "embedded_images": len([i for i in bpy.data.images if i.users > 0]),
            },
            "textures_resolved": {
                "BodyPaint": "textures/EXT_Skin_Colour.png (2048px JPEG embedded, V-unflipped to match upright PNG)",
                "EXT_Banner": "textures/EXT_Banner_Colour.png (1024x256 PNG alpha embedded, V-unflipped)",
                "EXT_Carbon/INT_Carbon": "textures/carbon_n_vecarz.png (256px PNG normal embedded)",
                "INT_Dash_Alcantara/INT_Seat": "textures/intgrigiooctans1_diff.png (512px JPEG) + intgrigiooctans1_diff_nm.png (256px PNG normal embedded)",
                "amg_gt3_tyres": "embedded Image_30 (1024px JPEG) + textures/Merc_AMG_exterior_tyre_NM.png (512px PNG normal, V-flipped to match embedded diffuse)",
            },
            "limitations": [
                "Source GLB was exported at 0.01x scale (centimeter-to-meter mismatch) and -Y forward; scaled 100x and rotated 180 deg Z to match metric glTF -Z forward.",
                "Dropped Assetto Corsa motion-blur rim discs (RIM_*_BLUR_MESH_*), coplanar dash warning-light overlays, duplicate door numberplate layers, duplicate inner glass layer, alternate windshield banner, and driver-buckled harness to prevent z-fighting and visual artifacts.",
                "BodyPaint carries the supplied full-car racing livery (EXT_Skin_Colour.png); tinting BodyPaint baseColorFactor in runtime will tint white livery areas while preserving black/carbon graphics.",
                "Exhaust exits on the Mercedes-AMG GT3 Evo are side-exit pipes beneath the doors (left/right side sills) rather than rear bumper tips.",
                "Roof whip antenna extends total bounding-box height to ~1.68 m while the cabin roof height is ~1.27 m; camera framing and collision should reference roof height.",
            ],
        }
        METADATA_JSON.parent.mkdir(parents=True, exist_ok=True)
        METADATA_JSON.write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")

        print(f"EXPORTED: {OUTPUT_GLB} ({metadata['geometry_stats']['glb_size_mb']} MB, {final_tris} tris)")
        print(f"WROTE: {METADATA_JSON}")


if __name__ == "__main__":
    main()
