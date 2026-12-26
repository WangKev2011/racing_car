"""Original cockpit inserts for the two supplied exterior-only cars.
Blender -X faces the driver, -Y is driver's right. Dimensions in metres.
Export the cockpit inserts for UE Interchange.
"""
import math
from pathlib import Path

import bpy
from mathutils import Matrix

bpy.ops.wm.read_factory_settings(use_empty=True)
out = Path(__file__).resolve().parents[1] / "Models" / "cockpit.glb"


def material(name, rgb, metal=0., rough=.45, glow=0.):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bs = m.node_tree.nodes.get("Principled BSDF")
    bs.inputs["Base Color"].default_value = (*rgb, 1.)
    bs.inputs["Metallic"].default_value = metal
    bs.inputs["Roughness"].default_value = rough
    if glow:
        bs.inputs["Emission Color"].default_value = (*rgb, 1.)
        bs.inputs["Emission Strength"].default_value = glow
    return m


leather = material("Nappa", (.034,.039,.049), .06,.46)
slate = material("SoftTouch", (.056,.066,.082), .14,.52)
black = material("SatinCarbon", (.013,.016,.022), .35,.29)
silver = material("MilledAlloy", (.36,.395,.45), .78,.24)
gun = material("Titanium", (.145,.16,.19), .68,.32)
ice = material("IceIndicator", (.038,.68,1.), .1,.22, 2.2)
amber = material("AmberIndicator", (1.,.33,.03), .15,.27, 1.9)
red = material("Ignition", (.65,.022,.016), .24,.26,.5)
items = []


def finish(mat, bevel=0.):
    obj = bpy.context.object
    obj.data.materials.append(mat)
    if bevel:
        b = obj.modifiers.new("Edge highlights","BEVEL")
        b.width = bevel
        b.segments = 3
        b.harden_normals = True
        bpy.ops.object.modifier_apply(modifier=b.name)
        obj.modifiers.new("Normals", "WEIGHTED_NORMAL")
        bpy.ops.object.modifier_apply(modifier="Normals")
    items.append(obj)
    return obj


def pad(d, x, z, depth, w, h, mat, bevel=.003, roll=0.):
    bpy.ops.mesh.primitive_cube_add(size=1, location=(d,-x,z))
    o = bpy.context.object
    o.dimensions=(depth,w,h)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    o.rotation_euler.x=roll
    return finish(mat,bevel)


def knob(d,x,z,r,h,mat):
    bpy.ops.mesh.primitive_cylinder_add(vertices=20, radius=r, depth=h,
        location=(d,-x,z),rotation=(0.,math.pi/2,0.))
    finish(mat,.0008)


def pipe(points,r,mat):
    data = bpy.data.curves.new("Grip", "CURVE")
    data.dimensions = "3D"
    data.resolution_u = 6
    data.bevel_depth = r
    data.bevel_resolution = 3
    data.use_fill_caps = True
    spline = data.splines.new("POLY")
    spline.points.add(len(points)-1)
    for p, (d,x,z) in zip(spline.points, points):
        p.co=(d,-x,z,1.)
    obj=bpy.data.objects.new("Contour",data)
    bpy.context.scene.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    bpy.ops.object.convert(target="MESH")
    for poly in obj.data.polygons:
        poly.use_smooth=True
    finish(mat)


def assemble(name, angle=0.):
    bpy.ops.object.select_all(action="DESELECT")
    for ob in items:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = items[0]
    bpy.ops.object.join()
    obj = bpy.context.object
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
    obj.data.transform(Matrix.Rotation(math.radians(angle),4,"Y"))
    obj.name = obj.data.name = name
    items.clear()


# Dashboard brow, ventilation slats, strip lighting and the instrument surround.
pad(.67,0,-.39,.31,2.3,.40,leather,.065)
pad(.552,0,-.218,.047,2.20,.042,gun,.009)
pad(.535,0,-.219,.018,2.17,.007,ice,.002)
pad(.552,0,-.322,.09,2.22,.17,black,.025)
pad(.627,0,-.234,.16,.49,.247,slate,.062)
pad(.546,0,-.212,.04,.435,.168,gun,.019)
pad(.537,0,-.212,.034,.426,.159,black,.017)
for side in (-1,1):
    pad(.503,side*.392,-.304,.038,.182,.084,gun,.016)
    pad(.49,side*.392,-.304,.029,.172,.074,black,.013)
    for i in range(5):
        pad(.476,side*.392,-.328+i*.012,.012,.155,.004,slate,.001)
    pad(.467,side*.392,-.307,.015,.024,.009,silver)
    pad(.492,side*.585,-.248,.245,.102,.63,leather,.028,side*.31)
assemble("CabinDash")

for track in (False,True):
    accent=amber if track else ice
    if track:
        for side in (-1,1):
            pad(0,side*.163,.003,.046,.046,.197,leather,.022,side*.10)
            pad(.003,side*.142,.088,.032,.06,.036,leather,.013)
            pad(.003,side*.125,-.079,.031,.09,.033,slate,.012,-side*.22)
            pad(-.001,side*.164,.065,.0465,.0465,.005,accent,.002,side*.10)
        pad(.005,0,-.092,.035,.208,.029,black,.012)
    else:
        def ring(start,end):
            return [(0.,.178*math.sin(t),max(-.147,.176*math.cos(t)))
                    for t in (start+(end-start)*i/128 for i in range(129))]
        pipe(ring(0,2*math.pi),.019,leather)
        pipe(ring(-.04,.04),.0196,accent)
        for side in (-1,1):
            pad(-.001,side*.168,.024,.042,.042,.105,leather,.018,-side*.17)
            pad(.003,side*.042,-.097,.022,.024,.117,gun,.006,-side*.27)
            pad(-.005,side*.042,-.096,.011,.013,.113,black,.004,-side*.27)
    knob(.045,0,0,.048,.09,black)
    for side in (-1,1):
        pad(.039,side*.116,.023,.014,.035,.128,gun,.006,side*.15)
        pad(.030,side*.116,.067,.009,.025,.022,silver,.003,side*.15)
        pad(.023,side*.116,.067,.006,.014,.002,black,.0007)
        if side>0:
            pad(.023,side*.116,.067,.006,.002,.014,black,.0007)
        pad(.001,side*.105,0,.028,.13,.063,gun,.009,side*.15)
        pad(-.012,side*.106,.004,.025,.095,.061,black,.009,side*.13)
        for i in range(3):
            x=side*(.084+i*.022)
            knob(-.026,x,.016,.009,.007,slate)
            pad(-.030,x,.016,.001,.009,.002,accent,.00045)
        for i in range(2):
            knob(-.028,side*(.094+i*.028),-.009,.010,.009,gun)
            knob(-.033,side*(.094+i*.028),-.009,.007,.003,red if side>0 and i else black)
        knob(-.014,side*.081,-.053,.019,.023,gun)
        knob(-.026,side*.081,-.053,.015,.006,black)
        pad(-.030,side*.081,-.044,.002,.002,.009,accent,.0008)
    knob(-.012,0,0,.072,.041,gun)
    knob(-.023,0,0,.068,.039,leather)
    knob(-.044,0,0,.036,.007,black)
    knob(-.047,0,0,.031,.004,gun)
    knob(-.05,0,0,.028,.004,black)
    for i in (-1,0,1):
        pad(-.053,.010*i,.002,.002,.005,.021,accent,.001,-.42)
    for i in range(6):
        a=i*math.pi/3
        knob(-.043,.051*math.sin(a),.051*math.cos(a),.003,.003,silver)
    assemble("TrackWheel" if track else "RoadWheel", 12)

bpy.ops.export_scene.gltf(filepath=str(out),export_format="GLB",export_yup=True,
                          export_apply=True,export_materials="EXPORT")
