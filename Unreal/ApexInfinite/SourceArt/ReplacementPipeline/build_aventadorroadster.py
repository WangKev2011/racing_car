"""Rebuild the supplied Aventador Roadster GLB for ApexInfinite.
Blender 5.3 --background --factory-startup --disable-autoexec -t 3 --python-exit-code 4 --python build_aventadorroadster.py
"""
from pathlib import Path
from collections import defaultdict
from mathutils import Matrix, Vector
import bpy
import numpy as np
import OpenImageIO as oiio
import json
import struct
import os

ART = Path(__file__).resolve().parents[1]
ROOT = ART.parents[2]
ID = "aventadorroadster"
SOURCE = next((ART / "External/ReplacementVehicles/lamborghini-aventador-roadster-wwwvecarzcom/source").glob("*.glb"))
OUT = ART / "Models/vehicles" / (ID + ".glb")
META = Path(__file__).with_name(ID + "_metadata.json")
QA = ROOT / "qa"
QA.mkdir(exist_ok=True)
OUT.parent.mkdir(exist_ok=True, parents=True)


def temp(suffix):
    return QA / ("eight-" + ID + "-" + suffix)


def read_glb(path):
    raw = path.read_bytes()
    assert raw[:4] == b"glTF"
    n = struct.unpack_from("<I", raw, 12)[0]
    return json.loads(raw[20:20 + n]), bytearray(raw[28 + n:])


def pad(blob):
    blob.extend(b"\0" * (-len(blob) % 4))


def write_glb(path, doc, blob):
    pad(blob)
    doc["buffers"] = [{"byteLength": len(blob)}]
    data = json.dumps(doc, separators=(",", ":")).encode("utf8")
    data += b" " * (-len(data) % 4)
    header = struct.pack("<4sIIII", b"glTF", 2, len(data) + len(blob) + 28, len(data), 0x4E4F534A)
    path.write_bytes(header + data + struct.pack("<II", len(blob), 0x004E4942) + blob)


def bounds(objects):
    low = np.full(3, np.inf)
    high = -low
    for ob in objects:
        vertices = ob.data.vertices
        p = np.empty(len(vertices) * 3, np.float32)
        vertices.foreach_get("co", p)
        coords = p.reshape(-1, 3)
        transform = np.array(ob.matrix_world)
        coords = coords @ transform[:3, :3].T + transform[:3, 3]
        low = np.minimum(low, coords.min(axis=0))
        high = np.maximum(high, coords.max(axis=0))
    return Vector(low), Vector(high)


def rounded(p):
    return [round(v, 6) for v in p]


def gltf(p):
    return rounded((p[0], p[2], -p[1]))


def group_name(ob):
    parent = ob.parent
    mat = ob.material_slots[0].material.name
    while parent:
        name = parent.name
        if name == "STEER_HR":
            return "SteeringWheel"
        if name.startswith(("SUSP_", "WHEEL_")):
            corner = name.split("_")[1][::-1]
            if name.startswith("SUSP_"):
                part = "BrakeCaliper"
            elif mat.startswith("disc_"):
                part = "BrakeRotor"
            elif mat.startswith("tyre_"):
                part = "Tire"
            else:
                part = "Rim"
            return part + "_" + corner
        parent = parent.parent
    return "Body"


def import_glb(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path))
    bpy.context.view_layer.update()
    return [ob for ob in bpy.context.scene.objects if ob.type == "MESH"]


def build_geometry():
    meshes = import_glb(SOURCE)
    groups = defaultdict(list)
    source_tris = sum(len(ob.data.polygons) for ob in meshes)
    for ob in meshes:
        groups[group_name(ob)].append(ob)
    # The source car faces +Z in glTF. Bake the full parent hierarchy once.
    for ob in meshes:
        matrix = Matrix.Diagonal((-1., -1., 1., 1.)) @ ob.matrix_world
        if ob.data.users > 1:
            ob.data = ob.data.copy()
        ob.parent = None
        ob.data.transform(matrix)
        ob.matrix_world = Matrix.Identity(4)
    for ob in list(bpy.data.objects):
        if ob.type == "EMPTY":
            bpy.data.objects.remove(ob, do_unlink=True)
    bpy.context.view_layer.update()
    lo, hi = bounds(meshes)
    scale = 4.78 / (hi.y - lo.y)
    offset = Vector((-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -lo.z))
    align = Matrix.Scale(scale, 4) @ Matrix.Translation(offset)
    for ob in meshes:
        ob.data.transform(align)
    pivots = {}
    wheels = {}
    hubs = {}
    for suffix in ("FL", "FR", "RL", "RR"):
        low, high = bounds(groups["Tire_" + suffix])
        ctr = (low + high) / 2
        hub = bpy.data.objects.new("Wheel_" + suffix, None)
        bpy.context.collection.objects.link(hub)
        hub.location = ctr - Vector((0, 0, low.z))
        hubs[suffix] = hub
        wheels[suffix] = dict(center_gltf=gltf(hub.location), center_blender=rounded(hub.location),
                              radius_m=round(hub.location.z, 6), width_m=round(high.x - low.x, 6),
                              ground_contact_y_gltf=0.0)
        for part in ("Tire", "Rim", "BrakeRotor", "BrakeCaliper"):
            pivots[part + "_" + suffix] = ctr
    grips = [o for o in groups["SteeringWheel"] if o.material_slots[0].material.name == "steer_circle_leather"]
    low, high = bounds(grips or groups["SteeringWheel"])
    pivots["SteeringWheel"] = (low + high) / 2
    print("Wheel hubs", wheels, "grip", gltf(pivots["SteeringWheel"]), flush=True)
    # Rebind original texture maps after geometry export instead of converting
    # every source alpha channel twice through the Principled shader.
    for m in bpy.data.materials:
        if m.node_tree:
            m.node_tree.nodes.clear()
    for name, items in groups.items():
        bpy.ops.object.select_all(action="DESELECT")
        for ob in items:
            count = len(ob.data.polygons)
            mat_name = ob.material_slots[0].material.name
            if count > 750 and not name.startswith("Tire_"):
                ratio = {"rim": .20, "car_paint": .78, "int_plastic1": .27}.get(mat_name, .37 if count > 2000 else .59)
                if name == "SteeringWheel":
                    ratio = .70
                mod = ob.modifiers.new("LOD0", "DECIMATE")
                mod.ratio = ratio
                mod.use_collapse_triangulate = True
                bpy.context.view_layer.objects.active = ob
                bpy.ops.object.modifier_apply(modifier=mod.name)
            ob.select_set(True)
        ob = items[0]
        bpy.context.view_layer.objects.active = ob
        if len(items) > 1:
            bpy.ops.object.join()
        ob.name = name
        ob.data.name = name
        if name in pivots:
            ob.data.transform(Matrix.Translation(-pivots[name]))
            if name == "SteeringWheel":
                ob.location = pivots[name]
            else:
                ob.parent = hubs[name[-2:]]
                ob.location = (0, 0, 0)
    bpy.context.view_layer.update()
    raw = temp("raw.glb")
    bpy.ops.export_scene.gltf(filepath=str(raw), export_format="GLB", export_yup=True,
                              export_image_format="NONE", export_normals=True, export_texcoords=True,
                              export_materials="EXPORT", export_cameras=False, export_lights=False)
    doc, blob = read_glb(raw)
    raw.unlink()
    return doc, blob, wheels, gltf(pivots["SteeringWheel"]), source_tris

# Material names are also read by the vehicle paint, glass and light systems.
WINDOWS = {"glass", "wind_int", "glass_engine", "light_glass", "f_turn_glass", "r_light_reverse", "wing_glass"}
MATERIAL_NAMES = {"car_paint": "BodyPaint", "r_red_glass": "TaillightEmissive",
                  "f_light_out": "HeadlightEmissive", "glass": "EXT_Windows", "wind_int": "INT_Windows"}


def compress_texture(payload, name, original_type, normal, keep_alpha):
    # Decode the original compressed image directly. Several diffuse maps use
    # alpha=0 as an unused channel, so ignore it before any premultiplication.
    if len(payload) < 18000 and keep_alpha:
        return payload, original_type
    src_file = temp("input.png" if original_type == "image/png" else "input.jpg")
    src_file.write_bytes(payload)
    config = oiio.ImageSpec()
    config.attribute("oiio:UnassociatedAlpha", 1)
    inp = oiio.ImageInput.open(str(src_file), config)
    if not inp:
        raise ValueError(oiio.geterror())
    arr = inp.read_image(format=oiio.UINT8)
    inp.close()
    src_file.unlink()
    if arr.shape[2] < 3:
        arr = np.repeat(arr[:, :, :1], 3, axis=2)
    keep_alpha = keep_alpha and arr.shape[2] == 4
    arr = arr[:, :, :(4 if keep_alpha else 3)]
    h, w, c = arr.shape
    max_size = 1024 if any(k in name for k in ("paint_", "wheel_", "tyre", "leather", "_dash.", "020.", "disc_", "int_ao", "logo")) else 512
    if normal:
        max_size = min(1024, max_size)
    # Exact area filtering for power-of-two source maps.
    while max(h, w) > max_size and h % 2 == 0 and w % 2 == 0:
        h //= 2
        w //= 2
        data = arr.reshape(h, 2, w, 2, c)
        arr = ((data.sum(axis=(1, 3), dtype=np.uint16) + 2) // 4).astype(np.uint8)
    use_png = keep_alpha or max(h, w) <= 128
    output = temp("compressed.png" if use_png else "compressed.jpg")
    writer = oiio.ImageOutput.create(str(output))
    spec = oiio.ImageSpec(w, h, c, oiio.UINT8)
    spec.attribute("CompressionQuality", 94 if normal else 89)
    spec.attribute("oiio:UnassociatedAlpha", 1)
    assert writer.open(str(output), spec)
    assert writer.write_image(np.ascontiguousarray(arr))
    writer.close()
    payload = output.read_bytes()
    output.unlink()
    return payload, "image/png" if use_png else "image/jpeg"


def bind_materials(doc, blob):
    src, original = read_glb(SOURCE)
    originals = {m["name"]: m for m in src["materials"]}
    doc["textures"], doc["images"] = [], []
    packed = {}

    def embed(ref, normal=False, keep_alpha=False):
        i = src["textures"][ref["index"]]["source"]
        if i not in packed:
            img = src["images"][i]
            view = src["bufferViews"][img["bufferView"]]
            begin = view.get("byteOffset", 0)
            payload = original[begin:begin + view["byteLength"]]
            payload, mime = compress_texture(payload, img["name"], img["mimeType"], normal, keep_alpha)
            pad(blob)
            doc["images"].append(dict(bufferView=len(doc["bufferViews"]), mimeType=mime, name=Path(img["name"]).stem))
            doc["bufferViews"].append(dict(buffer=0, byteLength=len(payload), byteOffset=len(blob)))
            blob.extend(payload)
            packed[i] = len(doc["textures"])
            doc["textures"].append(dict(source=len(doc["images"]) - 1))
        ref["index"] = packed[i]

    for index, stub in enumerate(doc["materials"]):
        name = stub["name"]
        m = originals[name]
        doc["materials"][index] = m
        m["name"] = MATERIAL_NAMES.get(name, name)
        p = m["pbrMetallicRoughness"]
        metal, rough = .03, .52
        if name in WINDOWS:
            p.pop("baseColorTexture", None)
            p["baseColorFactor"] = [.32, .47, .57, .13 if name == "glass" else .08]
            m["alphaMode"] = "BLEND"
            metal, rough = .12, .095
        elif name in ("f_light_out", "f_bulb", "shikuodeng", "f_turn_bulb", "f_turn_light", "r_turn_light", "r_light_fog", "r_red_glass"):
            p.pop("baseColorTexture", None)
            m.pop("alphaMode", None)
            metal, rough = .12, .15
            if name.startswith("r_"):
                p["baseColorFactor"] = [.58, .003, .001, .64]
                m["emissiveFactor"] = [.53, .003, .001]
                m["alphaMode"] = "BLEND"
            else:
                p["baseColorFactor"] = [.72, .83, .91, 1.]
                m["emissiveFactor"] = [.68, .83, 1.] if name in ("f_light_out", "f_bulb") else [.18, .085, .02]
        elif name == "car_paint":
            metal, rough = .52, .195
            p["baseColorFactor"] = [1., .435, .045, 1.]
        elif name == "caliper_color":
            p["baseColorFactor"] = [1., .15, .014, 1.]
            metal, rough = .22, .245
        elif name in ("tyre_main", "tyre_side"):
            metal, rough = .0, .81
        elif name == "rim":
            metal, rough = .74, .24
        elif name == "mirror":
            metal, rough = .95, .06
        elif any(t in name for t in ("metal", "chrome", "disc_", "_light_int")):
            metal, rough = .72, .28
        elif any(t in name for t in ("leather", "alcantara", "plastic")):
            metal, rough = .0, .68
        if m.get("alphaMode") == "BLEND" and name not in WINDOWS and name not in ("r_red_glass", "r_turn_light", "r_light_fog"):
            m.update(alphaMode="MASK", alphaCutoff=.25)
        p.update(metallicFactor=metal, roughnessFactor=rough)
        if "baseColorTexture" in p:
            embed(p["baseColorTexture"], keep_alpha=m.get("alphaMode") == "MASK")
        if "normalTexture" in m:
            embed(m["normalTexture"], normal=True)


def build():
    doc, blob, wheels, steering, source_tris = build_geometry()
    bind_materials(doc, blob)
    staged = temp("staged.glb")
    write_glb(staged, doc, blob)
    # Validate geometry, hierarchy and each ground contact after a clean import.
    assert all("bufferView" in im and "uri" not in im for im in doc["images"])
    assert any(m["name"] == "BodyPaint" for m in doc["materials"])
    assert all("TEXCOORD_0" in p["attributes"] for m in doc["meshes"] for p in m["primitives"])
    imported = import_glb(staged)
    lo, hi = bounds(imported)
    print("Bounds", lo, hi)
    assert abs(hi.y + lo.y) < .003 and abs(hi.x + lo.x) < .003 and abs(lo.z) < .001
    assert 4.77 < hi.y - lo.y < 4.79 and 1.05 < hi.z < 1.22 and 2.1 < hi.x - lo.x < 2.35
    assert bpy.data.objects["Body"].type == bpy.data.objects["SteeringWheel"].type == "MESH"
    for suffix, meta in wheels.items():
        hub = bpy.data.objects["Wheel_" + suffix]
        assert len(hub.children) == 4 and all(len(child.data.polygons) for child in hub.children)
        assert (Vector(gltf(hub.location)) - Vector(meta["center_gltf"])).length < .00002
        tire = bpy.data.objects["Tire_" + suffix]
        assert tire.parent == hub and abs(bounds([tire])[0].z) < .0001
    tris = sum(len(ob.data.polygons) for ob in imported)
    metadata = {
        "id": ID, "display_name": "Lamborghini Aventador Roadster",
        "source": SOURCE.relative_to(ROOT).as_posix(), "glb": OUT.relative_to(ROOT).as_posix(),
        "coordinate_system": "glTF metres, +Y up, -Z front, +X right, grounded, centered XZ",
        "dimensions_m": dict(width_x=round(hi.x - lo.x, 6), length_z=round(hi.y - lo.y, 6),
                             height_y_roof=round(hi.z, 6), wheelbase_m=round(wheels["RL"]["center_gltf"][2] - wheels["FL"]["center_gltf"][2], 6)),
        "bounds_gltf": {"min": rounded((lo.x, lo.z, -hi.y)), "max": rounded((hi.x, hi.z, -lo.y))},
        "wheels": wheels, "has_interior": True, "needs_cockpit_proxy": False,
        "steering_wheel_center_gltf": steering, "steering_axis_towards_driver_gltf": [0, .265, .964],
        "display_gltf": {"center": [-.376, .761, -.58], "width": .31, "height": .12},
        "camera_anchors_gltf": {"chase": [0, 2.38, 6.35], "hood": [0, .96, -.95], "cockpit": [-.376, .966, .116],
                                "cinematic_offset": [5.4, 3.2, 5.4], "look_height": .78},
        "exhaust_tips_gltf": [[x, .292, 2.363, .043] for x in (-.128, -.045, .045, .128)],
        "headlights_gltf": [[x, .56, -1.92] for x in (-.68, .68)],
        "taillights_gltf": [[x, .752, 2.166] for x in (-.678, .678)],
        "materials": [m["name"] for m in doc["materials"]],
        "geometry_stats": dict(source_tris=source_tris, exported_tris=tris, glb_size_bytes=staged.stat().st_size, embedded_images=len(doc["images"])),
        "notes": ["Factory hardtop installed as supplied. Full original cockpit. Calipers steer without spinning.",
                  "Baked texture maps resized for runtime. Flat transparent light and glass colours use PBR factors."],
    }
    print("READY", metadata["geometry_stats"], metadata["bounds_gltf"])
    candidate = temp("metadata.json")
    candidate.write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf8")
    os.replace(staged, OUT)
    os.replace(candidate, META)


if __name__ == "__main__":
    build()
