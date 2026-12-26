"""Scene operations shared by the headless Blender art builders."""
from contextlib import contextmanager
from math import cos, pi, sin

import bmesh
import bpy
from mathutils import Vector


def select_only(obj):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj


def export_glb(obj, directory, *, at_origin=False):
    select_only(obj)
    location = obj.location.copy()
    try:
        if at_origin:
            obj.location = (0, 0, 0)
            bpy.context.view_layer.update()
        bpy.ops.export_scene.gltf(
            filepath=str(directory / (obj.name + ".glb")),
            use_selection=True,
            export_format="GLB",
            export_image_format="NONE",
            export_yup=True,
        )
    finally:
        if at_origin:
            obj.location = location


def save_library(path):
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True)


@contextmanager
def welded_mesh(data, distance):
    bm = bmesh.new()
    try:
        bm.from_mesh(data)
        bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=distance)
        yield bm
        bm.normal_update()
        bm.to_mesh(data)
    finally:
        bm.free()


def mesh(name, vertices, faces, materials, slots=None):
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    data.update()
    obj = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(obj)
    for mat in materials:
        data.materials.append(bpy.data.materials.get(mat) or bpy.data.materials.new(mat))
    for index, poly in enumerate(data.polygons):
        poly.use_smooth = True
        poly.material_index = slots[index] if slots else 0
    return obj


def tube(vertices, faces, stations, ribs, segments):
    # Sweep a fluted cross section around a curved centreline, including its two caps.
    base = len(vertices)
    for j, (center, radius) in enumerate(stations):
        axis = (Vector(stations[min(j+1,len(stations)-1)][0]) -
                Vector(stations[max(j-1,0)][0])).normalized()
        tangent = Vector((0,1,0)).cross(axis).normalized()
        normal = axis.cross(tangent)
        for i in range(segments):
            a = 2*pi*i/segments
            r = radius * (1+.09*cos(ribs*a))
            vertices.append(Vector(center) + r*(cos(a)*tangent+sin(a)*normal))
            if j:
                idx = base+j*segments+i
                nxt = base+j*segments+(i+1)%segments
                faces.append((idx-segments,nxt-segments,nxt,idx))
    faces.append(tuple(base+i for i in reversed(range(segments))))
    faces.append(tuple(len(vertices)-segments+i for i in range(segments)))
