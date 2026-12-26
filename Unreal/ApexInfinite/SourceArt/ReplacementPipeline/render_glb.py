"""Blender -b --disable-autoexec --python-exit-code 1 -P render_glb.py -- car.glb preview.png [front|rear|wheel|side]."""
import argparse
from pathlib import Path
import sys

import bpy
from mathutils import Vector


def render(path, output, view):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path.resolve()))
    scene = bpy.context.scene
    scene.world = bpy.data.worlds.new("Studio")
    scene.world.color = (0.29, 0.32, 0.38)
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 1200
    scene.render.resolution_y = 800
    scene.render.resolution_percentage = 100
    scene.render.filepath = str(output.resolve())
    scene.render.image_settings.file_format = "PNG"

    # glTF -Z front imports as Blender +Y. Use the actual front hub for the detail shot.
    target = Vector((0, 0, 0.55))
    locations = {"front": (-4.4, 6.2, 2.55), "rear": (4.4, -6.2, 2.35),
                 "side": (-8.2, 0, 1.1)}
    if view == "wheel":
        target = scene.objects["Wheel_FL"].matrix_world.translation
        position = target + Vector((-1.92, 0.5, 0.26))
    else:
        position = Vector(locations[view])
    bpy.ops.object.camera_add(location=position)
    scene.camera = bpy.context.object
    scene.camera.rotation_euler = (target - position).to_track_quat("-Z", "Y").to_euler()
    scene.camera.data.lens = 50

    # Lighting and neutral floor exist only in the preview scene.
    bpy.ops.mesh.primitive_plane_add(size=100, location=(0, 0, -0.002))
    floor = bpy.data.materials.new("Studio floor")
    floor.diffuse_color = (0.15, 0.17, 0.2, 1)
    bpy.context.object.data.materials.append(floor)
    for loc, power, size in [((-4, 2, 5), 600, 4), ((4, 1, 4), 750, 3),
                             ((1, -4, 4), 550, 3), ((0, 5, 2), 200, 2)]:
        bpy.ops.object.light_add(type="AREA", location=loc)
        light = bpy.context.object
        light.data.energy = power
        light.data.size = size
        light.rotation_euler = (-light.location).to_track_quat("-Z", "Y").to_euler()
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("path", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("view", nargs="?", default="front", choices=["front", "rear", "side", "wheel"])
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    if args.output.suffix.lower() != ".png":
        parser.error("Specify a .png output path")
    render(args.path, args.output, args.view)
