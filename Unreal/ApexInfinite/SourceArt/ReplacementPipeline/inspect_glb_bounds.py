"""Round-trip a Divo or V12 GLB through Blender and measure actual glTF-space vertices.

blender -b --disable-autoexec --python-exit-code 1 -P inspect_glb_bounds.py -- divo.glb [report.json]
"""
import argparse
import json
from pathlib import Path
import struct
import sys

import bpy
import numpy as np


def require(condition, message):
    if not condition:
        raise ValueError(message)


def inspect(path, metadata):
    with path.open("rb") as stream:
        magic, version, size, length, chunk = struct.unpack("<4sIII4s", stream.read(20))
        require((magic, version, size, chunk) == (b"glTF", 2, path.stat().st_size, b"JSON"),
                "Malformed GLB header")
        doc = json.loads(stream.read(length))
    images = doc.get("images", [])
    require(images and all("bufferView" in image and "uri" not in image for image in images)
            and all("uri" not in buf for buf in doc["buffers"]), "Expected self-contained GLB")
    require(len(images) == metadata["geometry_stats"]["embedded_images"], "Missing textures")

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path.resolve()))
    bpy.context.view_layer.update()
    objects = bpy.context.scene.objects
    require("Body" in objects and objects["Body"].type == "MESH", "Missing Body mesh")
    for image in bpy.data.images:
        if image.source == "FILE":
            require(image.packed_file and min(image.size) > 0, f"Cannot decode {image.name}")

    # Blender has converted Y-up to Z-up on import. Apply the full parent chain,
    # then convert (x, y, z) back to (x, z, -y) exactly once.
    bounds = {}
    triangles = 0
    for obj in objects:
        if obj.type != "MESH":
            continue
        mesh = obj.data
        require(len(mesh.polygons), f"Empty mesh {obj.name}")
        triangles += len(mesh.loop_triangles)
        xyz = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
        mesh.vertices.foreach_get("co", xyz)
        matrix = np.asarray(obj.matrix_world)
        world = xyz.reshape(-1, 3) @ matrix[:3, :3].T + matrix[:3, 3]
        gltf = world[:, [0, 2, 1]] * (1, 1, -1)
        bounds[obj.name] = np.array([gltf.min(axis=0), gltf.max(axis=0)])

    lo = np.min([b[0] for b in bounds.values()], axis=0)
    hi = np.max([b[1] for b in bounds.values()], axis=0)
    expected = metadata["bounds_gltf"]
    require(np.allclose([lo, hi], [expected["min"], expected["max"]], atol=0.0001, rtol=0),
            f"Bounds disagree with metadata: {lo}, {hi}")
    require(abs(lo[1]) < 0.0001 and max(abs((lo + hi)[[0, 2]])) < 0.0001,
            "Car must be grounded and centered")
    require(triangles == metadata["geometry_stats"]["exported_tris"], "Incorrect triangle count")
    body = objects["Body"]
    materials = [m.name for m in body.data.materials]
    require("BodyPaint" in materials and set(metadata["materials"]["glass"]) <= set(materials),
            "Paint or glass missing from Body")
    for lamp, sign in (("HeadlightEmissive", -1), ("TaillightEmissive", 1)):
        slot = materials.index(lamp)
        z = [-(body.matrix_world @ p.center).y for p in body.data.polygons if p.material_index == slot]
        require(z and sign * np.mean(z) > 1, f"Incorrect orientation at {lamp}")

    wheels = {}
    expected_meshes = {"Body"}
    for corner in ("FL", "FR", "RL", "RR"):
        name = "Wheel_" + corner
        hub = objects[name]
        parts = {name + "_" + part for part in ("Tire", "Rim", "BrakeCaliper", "BrakeRotor")}
        require({child.name for child in hub.children} == parts and parts <= bounds.keys(),
                f"{name} must own all four wheel components")
        expected_meshes.update(parts)
        x, y, z = hub.matrix_world.translation
        center = np.array([x, z, -y])
        tire = bounds[name + "_Tire"]
        require(np.allclose(center, tire.mean(axis=0), atol=0.0005, rtol=0),
                f"{name} pivot does not coincide with tire center")
        require((center[0] < 0) == (corner[1] == "L") and (center[2] < 0) == (corner[0] == "F"),
                f"{name} on wrong side or axle")
        require(abs(tire[0, 1]) < 0.001, f"{name} tire contact at {tire[0, 1]} m")
        require(np.allclose(center, metadata["wheels"][corner]["center_gltf"], atol=1e-5, rtol=0),
                f"Incorrect metadata for {name}")
        wheels[name] = {"center_gltf": center.tolist(), "ground_y": float(tire[0, 1])}
    require(bounds.keys() == expected_meshes, "Unexpected geometry in scene")
    return {"min": lo.tolist(), "max": hi.tolist(), "size": (hi - lo).tolist(),
            "wheels": wheels, "triangles": triangles, "embedded_images": len(images)}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("path", type=Path)
    parser.add_argument("report", type=Path, nargs="?")
    parser.add_argument("--meta", type=Path)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    meta = args.meta or Path(__file__).with_name(args.path.stem + "_metadata.json")
    result = inspect(args.path, json.loads(meta.read_text(encoding="utf-8")))
    print(json.dumps(result, indent=2))
    if args.report:
        if args.report.suffix.lower() != ".json" or args.report.resolve() == meta.resolve():
            parser.error("Use a separate JSON report path")
        args.report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
