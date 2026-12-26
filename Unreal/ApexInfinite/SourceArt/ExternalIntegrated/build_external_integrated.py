"""Upgrade selected assets from the user-provided RacingBlenderAssets library for ApexInfinite.

The external GLBs are low-poly / flat-shaded and have no UVs. Each chosen asset is imported
read-only from SourceArt/External/RacingBlenderAssets/exports/glb, re-proportioned/oriented to
the game's landmark convention (+X along traffic, +Y road-right, -Y building front, bottom-centre
pivot), given bevels, extra structural detail geometry, box-projected UVs and target material
slot names that Content/Python/build_landmarks_assets.py maps to the project's CC0 photo PBR
materials. Export GLBs go to this folder.

Run:
  D:\\blender\\blender.exe -b --factory-startup -P Unreal/ApexInfinite/SourceArt/ExternalIntegrated/build_external_integrated.py
"""
from pathlib import Path
import math
import bpy
import bmesh
from mathutils import Vector, Matrix

HERE = Path(__file__).resolve().parent
EXT = HERE.parent / "External" / "RacingBlenderAssets" / "exports" / "glb"

TILES = {
    "extredsteel": 1.25, "extgalvsteel": 0.85, "extconcrete": 1.5, "extsolar": 1.0,
    "extchainlink": 2.5, "extsigngantry": 1.0, "extsigncurve": 1.0, "extsignspeed": 1.0,
    "extsignwhite": 1.0, "extbanner": 1.0, "exttimber": 0.9, "extkawara": 1.0,
    "extplaster": 1.8, "extstone": 1.5, "extwindow": 1.0, "extwood": 1.1, "extceramic": 0.4,
    "extcable": 1.0, "extbooth": 1.2, "extglass": 1.0,
}
SKIP_BOX_UV = {"extsigngantry", "extsigncurve", "extsignspeed", "extsignwhite", "extbanner", "extglass"}


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def import_parts(sub, name):
    bpy.ops.import_scene.gltf(filepath=str((EXT / sub / (name + ".glb")).resolve()))
    parts = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return parts


def scale_part(o, sx, sy, sz):
    obj = o
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    obj.scale = (sx, sy, sz)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)


def rotate_part(o, axis, deg):
    obj = o
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    obj.rotation_mode = "XYZ"
    obj.rotation_euler = [math.radians(deg) if i == "XYZ".index(axis) else 0.0 for i in range(3)]
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)


def translate_part(o, vec):
    obj = o
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    obj.location = vec
    bpy.ops.object.transform_apply(location=True, rotation=False, scale=False)


def delete_parts(parts):
    for o in parts:
        bpy.data.objects.remove(o, do_unlink=True)


def bevel(o, width=0.025, segments=2, angle=35.0, weighted=True):
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    mod = o.modifiers.new("Bevel", "BEVEL")
    mod.width = width
    mod.segments = segments
    mod.limit_method = "ANGLE"
    mod.angle_limit = math.radians(angle)
    bpy.ops.object.modifier_apply(modifier=mod.name)
    if weighted:
        wn = o.modifiers.new("WeightedNormal", "WEIGHTED_NORMAL")
        wn.keep_sharp = True
        wn.weight = 50
        bpy.ops.object.modifier_apply(modifier=wn.name)


def remap_materials(parts, slot_names, mapping):
    for o in parts:
        old = [m.name if m else "" for m in o.data.materials]
        mapped = []
        for n in old:
            tgt = None
            for k in sorted(mapping, key=len, reverse=True):
                if k.lower() in n.lower():
                    tgt = mapping[k]
                    break
            if tgt is None:
                raise RuntimeError("Unmapped source material %s on %s" % (n, o.name))
            mapped.append(tgt)
        old_indices = [p.material_index for p in o.data.polygons]
        o.data.materials.clear()
        for sn in slot_names:
            mat = bpy.data.materials.get(sn) or bpy.data.materials.new(sn)
            o.data.materials.append(mat)
        idx = {sn: i for i, sn in enumerate(slot_names)}
        for p, oi in zip(o.data.polygons, old_indices):
            p.material_index = idx[mapped[min(oi, len(mapped) - 1)]]


def join_parts(parts, name, slot_names):
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = parts[0]
    obj.name = name
    obj.data.name = name
    me = obj.data
    existing = {m.name for m in me.materials}
    for sn in slot_names:
        if sn not in existing:
            mat = bpy.data.materials.get(sn) or bpy.data.materials.new(sn)
            me.materials.append(mat)
    if not me.uv_layers:
        me.uv_layers.new(name="UVMap")
    return obj


def box_uv(obj, slot_names):
    me = obj.data
    if not me.uv_layers:
        me.uv_layers.new(name="UVMap")
    uv = me.uv_layers[0].data
    for poly in me.polygons:
        mat = slot_names[poly.material_index] if poly.material_index < len(slot_names) else ""
        if mat in SKIP_BOX_UV:
            continue
        tile = TILES.get(mat, 1.0)
        n = poly.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            if az >= ax and az >= ay:
                u, v = co.x / tile, co.y / tile
            elif ax >= ay:
                u, v = co.y / tile, co.z / tile
            else:
                u, v = co.x / tile, co.z / tile
            uv[li].uv = (u, v)


class Detail:
    def __init__(self, obj, slot_names):
        self.obj = obj
        self.slots = slot_names
        self.idx = {n: i for i, n in enumerate(slot_names)}
        self.bm = bmesh.new()
        self.bm.from_mesh(obj.data)
        self.uv = self.bm.loops.layers.uv.verify()

    def box(self, center, size, mat, yaw=0.0, rot=None):
        res = bmesh.ops.create_cube(self.bm, size=1.0, calc_uvs=False)
        verts = res["verts"]
        if rot is None:
            rot = Matrix.Rotation(yaw, 4, "Z")
        m = Matrix.Translation(Vector(center)) @ rot @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
        bmesh.ops.transform(self.bm, matrix=m, verts=verts)
        faces = set()
        for v in verts:
            for f in v.link_faces:
                faces.add(f)
        mi = self.idx[mat]
        for f in faces:
            f.material_index = mi
            f.smooth = False
        return faces

    def cyl(self, p0, p1, r0, r1, mat, sides=8, caps=True, smooth=True):
        p0 = Vector(p0)
        p1 = Vector(p1)
        axis = p1 - p0
        ln = axis.length
        if ln < 1e-5:
            return []
        d = axis / ln
        ref = Vector((0, 0, 1)) if abs(d.z) < 0.9 else Vector((1, 0, 0))
        u = d.cross(ref).normalized()
        v = d.cross(u).normalized()
        ring0, ring1 = [], []
        for i in range(sides):
            a = 2 * math.pi * i / sides
            off = u * math.cos(a) + v * math.sin(a)
            ring0.append(self.bm.verts.new(p0 + off * r0))
            ring1.append(self.bm.verts.new(p1 + off * r1))
        faces = []
        for i in range(sides):
            j = (i + 1) % sides
            faces.append(self.bm.faces.new((ring0[i], ring0[j], ring1[j], ring1[i])))
        if caps:
            if r0 > 1e-4:
                faces.append(self.bm.faces.new(list(reversed(ring0))))
            if r1 > 1e-4:
                faces.append(self.bm.faces.new(ring1))
        mi = self.idx[mat]
        for f in faces:
            f.material_index = mi
            f.smooth = smooth
        return faces

    def quad(self, pts, mat, uvs=None, smooth=False):
        vs = [self.bm.verts.new(Vector(p)) for p in pts]
        f = self.bm.faces.new(vs)
        f.material_index = self.idx[mat]
        f.smooth = smooth
        if uvs:
            for loop, uv in zip(f.loops, uvs):
                loop[self.uv].uv = uv
        return f

    def disk(self, x, cy, cz, r, mat, sides=24):
        verts = []
        for i in range(sides):
            a = 2 * math.pi * i / sides
            verts.append(self.bm.verts.new((x, cy + r * math.cos(a), cz + r * math.sin(a))))
        f = self.bm.faces.new(verts)
        f.material_index = self.idx[mat]
        f.smooth = False
        for loop in f.loops:
            y, z = loop.vert.co.y, loop.vert.co.z
            loop[self.uv].uv = ((cy + r - y) / (2 * r), (z - (cz - r)) / (2 * r))
        return f

    def finish(self):
        bmesh.ops.recalc_face_normals(self.bm, faces=list(self.bm.faces))
        self.bm.to_mesh(self.obj.data)
        self.bm.free()
        self.obj.data.update()


def export(obj, name, slot_names):
    box_uv(obj, slot_names)
    for p in obj.data.polygons:
        pass
    obj.data.update()
    path = HERE / (name + ".glb")
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=str(path), export_format="GLB", use_selection=True,
        export_image_format="NONE", export_yup=True, export_apply=True,
        export_texcoords=True, export_normals=True, export_materials="EXPORT",
        export_extras=False, export_animations=False)
    tris = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    bb = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    mn = [round(min(p[k] for p in bb), 2) for k in range(3)]
    mx = [round(max(p[k] for p in bb), 2) for k in range(3)]
    print("EXTMESH %s tris=%d verts=%d bounds=%s..%s" % (name, tris, len(obj.data.vertices), mn, mx), flush=True)


def rotate_180(obj):
    """Turn the asset so its authored front (-Y in this script) becomes Blender +Y,
    matching the existing landmark convention (Blender +Y -> UE -Y = road-facing)."""
    obj.data.transform(Matrix.Rotation(math.pi, 4, "Z"))
    obj.data.update()


def finish_export(parts, name, slot_names, mapping, detail_fn=None, box=True):
    remap_materials(parts, slot_names, mapping)
    obj = join_parts(parts, name, slot_names)
    if detail_fn:
        d = Detail(obj, slot_names)
        detail_fn(d)
        d.finish()
    if box:
        box_uv(obj, slot_names)
    export(obj, name, slot_names)
    return obj


# ---------------------------------------------------------------------------
# 1. Akina red lattice water tower
# ---------------------------------------------------------------------------
def build_water_tower():
    reset_scene()
    slots = ["extredsteel", "extgalvsteel", "extconcrete"]
    parts = import_parts("akina", "Structure_Akina_WaterTower")
    for o in parts:
        bevel(o, 0.016, 2, 32)
    # map to slots first so we can inspect bounds? detail adds around the lattice.
    remap_materials(parts, slots, {"WaterTowerRed": "extredsteel"})
    obj = join_parts(parts, "SM_ApexExtWaterTower", slots)

    def details(d):
        # Concrete footings + steel base plates under the four legs.
        for lx in (-1.15, 1.15):
            for ly in (-1.15, 1.15):
                d.box((lx, ly, 0.16), (0.62, 0.62, 0.44), "extconcrete")
                d.box((lx, ly, 0.40), (0.34, 0.34, 0.05), "extgalvsteel")
        # Ladder on the road-facing -Y face.
        lx0, lx1, ly = -0.26, 0.26, -1.40
        for lx in (lx0, lx1):
            d.cyl((lx, ly, 0.15), (lx, ly, 9.55), 0.028, 0.028, "extgalvsteel", 6)
        for k in range(1, 29):
            z = 0.35 + k * 0.325
            d.cyl((lx0, ly, z), (lx1, ly, z), 0.018, 0.018, "extgalvsteel", 5)
        # Safety hoops around ladder at three heights.
        for z in (2.4, 5.0, 7.6):
            pts = [(lx1 + 0.03, ly, z), (lx1 + 0.20, ly + 0.18, z), (lx1 + 0.20, ly + 0.55, z),
                   (lx0 - 0.20, ly + 0.55, z), (lx0 - 0.20, ly + 0.18, z), (lx0 - 0.03, ly, z)]
            for a, b in zip(pts[:-1], pts[1:]):
                d.cyl(a, b, 0.016, 0.016, "extgalvsteel", 5)
        # Tank reinforcing bands and roof cone/finial.
        for z in (7.55, 8.55, 9.55, 10.18):
            d.cyl((0, 0, z), (0, 0, z + 0.09), 1.30, 1.30, "extredsteel", 28)
        d.cyl((0, 0, 10.32), (0, 0, 10.72), 1.42, 0.22, "extredsteel", 24, caps=(True, True))
        d.cyl((0, 0, 10.70), (0, 0, 11.05), 0.075, 0.03, "extgalvsteel", 8)
        d.box((0, 0, 11.07), (0.18, 0.18, 0.05), "extgalvsteel")
        # Overflow / downpipe on +X side with brackets.
        px, py = 1.36, 0.28
        d.cyl((px, py, 9.95), (px, py, 0.35), 0.055, 0.055, "extgalvsteel", 8)
        d.cyl((px, py, 0.35), (px, py - 0.55, 0.35), 0.06, 0.07, "extgalvsteel", 8)
        for z in (1.2, 3.6, 6.0, 8.4):
            d.box((px - 0.09, py, z), (0.22, 0.05, 0.05), "extgalvsteel")
        # Maintenance platform rail around tank base (14-sided ring).
        import math as _m
        r_ring, zr = 1.40, 7.05
        n = 16
        for i in range(n):
            a0 = 2 * _m.pi * i / n
            a1 = 2 * _m.pi * (i + 1) / n
            p0 = (r_ring * _m.cos(a0), r_ring * _m.sin(a0), zr + 1.0)
            p1 = (r_ring * _m.cos(a1), r_ring * _m.sin(a1), zr + 1.0)
            d.cyl(p0, p1, 0.022, 0.022, "extgalvsteel", 5)
            if i % 4 == 0:
                d.cyl((r_ring * _m.cos(a0), r_ring * _m.sin(a0), zr),
                      (r_ring * _m.cos(a0), r_ring * _m.sin(a0), zr + 1.0), 0.025, 0.025, "extgalvsteel", 6)
        d.cyl((0, 0, zr - 0.04), (0, 0, zr), 1.42, 1.42, "extgalvsteel", 24)

    d = Detail(obj, slots)
    details(d)
    d.finish()
    rotate_180(obj)
    export(obj, "SM_ApexExtWaterTower", slots)


# ---------------------------------------------------------------------------
# 2. Akina traditional mountain house (minka)
# ---------------------------------------------------------------------------
def build_mountain_house():
    reset_scene()
    slots = ["extplaster", "extkawara", "exttimber", "extwindow", "extstone", "extwood"]
    parts = import_parts("akina", "Structure_Akina_MountainHouse")
    mapping = {"HouseCreamPlaster": "extplaster", "HouseDarkTimber": "exttimber",
               "ShojiWindowWarm": "extwindow", "DarkRoofTile": "extkawara"}
    remap_materials(parts, slots, mapping)
    for o in parts:
        mats = [o.data.materials[p.material_index].name for p in o.data.polygons[:1]] or [""]
        if "extwindow" in mats:
            bevel(o, 0.01, 1, 40)
        elif "extkawara" in mats:
            bevel(o, 0.022, 2, 32)
        elif "exttimber" in mats:
            bevel(o, 0.016, 2, 35)
        else:
            bevel(o, 0.05, 2, 35)
    obj = join_parts(parts, "SM_ApexExtMountainHouse", slots)

    def details(d):
        # Stone plinth and entrance steps under the house (front is -Y).
        d.box((0, 0, 0.24), (7.55, 5.75, 0.48), "extstone")
        d.box((0, -3.05, 0.12), (2.1, 0.55, 0.24), "extstone")
        d.box((0, -3.40, 0.09), (1.6, 0.42, 0.18), "extstone")
        # Wooden engawa veranda along the front with support posts.
        d.box((0, -3.07, 0.47), (6.9, 1.05, 0.09), "extwood")
        d.box((0, -2.55, 0.44), (6.9, 0.10, 0.12), "exttimber")
        for px in (-3.25, -1.65, 0.0, 1.65, 3.25):
            d.box((px, -3.42, 0.22), (0.14, 0.14, 0.48), "exttimber")
            d.cyl((px, -3.42, 0.48), (px, -3.42, 2.98), 0.055, 0.05, "exttimber", 8)
        d.box((0, -3.42, 2.98), (6.9, 0.12, 0.14), "exttimber")
        # Roof ridge, end caps and raised tile courses on both slopes.
        d.box((0, 0, 5.57), (8.55, 0.34, 0.30), "extkawara")
        for sx in (-4.26, 4.26):
            d.box((sx, 0, 5.62), (0.24, 0.44, 0.42), "extkawara")
        for sgn in (-1, 1):
            # Wooden eave soffits hide the dark underside of the tiled roof overhang.
            d.box((0, sgn * 2.95, 3.40), (8.2, 0.78, 0.055), "extwood")
            # Eave rafters under the overhang.
            for k in range(13):
                x = -3.9 + k * 0.65
                d.box((x, sgn * 3.12, 3.42), (0.09, 0.72, 0.12), "exttimber")
        # Exposed corner posts and horizontal timber bands (proud of the plaster).
        for sx in (-3.62, 3.62):
            for sy in (-2.62, 2.62):
                d.box((sx, sy, 2.08), (0.20, 0.20, 3.28), "exttimber")
        for sy in (-2.63, 2.63):
            d.box((0, sy, 3.62), (7.35, 0.14, 0.18), "exttimber")
            d.box((0, sy, 1.00), (7.35, 0.12, 0.14), "exttimber")
        for sx in (-3.63, 3.63):
            d.box((sx, 0, 3.62), (0.14, 5.25, 0.18), "exttimber")
            d.box((sx, 0, 1.00), (0.12, 5.25, 0.14), "exttimber")
        # Front shoji lattice / sliding door frame.
        yl = -2.66
        for z in (1.04, 1.76, 2.48):
            d.box((0, yl, z), (6.6, 0.075, 0.075), "exttimber")
        for k in range(-5, 6):
            d.box((k * 0.60, yl, 1.76), (0.055, 0.075, 1.46), "exttimber")
        # Small eave lantern by the door.
        d.box((-1.95, -2.90, 2.28), (0.34, 0.34, 0.42), "extwindow")
        d.box((-1.95, -2.90, 2.53), (0.46, 0.46, 0.08), "exttimber")
        d.box((-1.95, -2.90, 2.02), (0.40, 0.40, 0.07), "exttimber")
        # Stone garden lantern at the left of the steps.
        d.box((2.85, -3.30, 0.18), (0.46, 0.46, 0.36), "extstone")
        d.cyl((2.85, -3.30, 0.36), (2.85, -3.30, 1.12), 0.12, 0.10, "extstone", 6)
        d.box((2.85, -3.30, 1.30), (0.48, 0.48, 0.34), "extwindow")
        d.cyl((2.85, -3.30, 1.46), (2.85, -3.30, 1.78), 0.42, 0.06, "extstone", 6)
        # Firewood stack against the +X gable wall.
        for row in range(4):
            for col in range(6):
                yy = -1.6 + col * 0.26 + (0.12 if row % 2 else 0.0)
                zz = 0.62 + row * 0.22
                d.cyl((3.95, yy, zz), (3.95 + 0.55, yy, zz), 0.095, 0.085, "extwood", 7)

    d = Detail(obj, slots)
    details(d)
    d.finish()
    rotate_180(obj)
    export(obj, "SM_ApexExtMountainHouse", slots)


# ---------------------------------------------------------------------------
# 3. Overhead route gantry (Aone Pass)
# ---------------------------------------------------------------------------
def build_gantry():
    reset_scene()
    slots = ["extgalvsteel", "extconcrete", "extsigngantry"]
    parts = import_parts("akina", "Sign_JP_Gantry_Overhead")
    keep = []
    drop = []
    for o in parts:
        if "SteelFrame" in o.name:
            scale_part(o, 1.52, 1.0, 1.22)
            rotate_part(o, "Z", -90.0)
            bevel(o, 0.018, 2, 32)
            keep.append(o)
        else:
            drop.append(o)
    delete_parts(drop)
    obj = finish_join(keep, "SM_ApexExtGantry", slots, {"GalvanizedSteel": "extgalvsteel"})

    def details(d):
        # Board body and sign face on the approaching-traffic side (-X).
        d.box((-0.43, 0, 7.02), (0.16, 6.72, 2.72), "extgalvsteel")
        # frame stiffeners around board
        for zz in (5.62, 8.42):
            d.box((-0.50, 0, zz), (0.07, 6.86, 0.12), "extgalvsteel")
        for yy in (-3.39, 3.39):
            d.box((-0.50, yy, 7.02), (0.07, 0.12, 2.72), "extgalvsteel")
        xf = -0.535
        y0, y1, z0, z1 = -3.30, 3.30, 5.72, 8.32
        d.quad([(xf, y1, z0), (xf, y0, z0), (xf, y0, z1), (xf, y1, z1)], "extsigngantry",
               [(0, 0), (1, 0), (1, 1), (0, 1)])
        # Catwalk under the board with hand rails.
        d.box((-0.28, 0, 5.46), (0.56, 7.3, 0.06), "extgalvsteel")
        for yy in (-3.5, -1.17, 1.17, 3.5):
            d.box((-0.28, yy, 5.86), (0.05, 0.05, 0.78), "extgalvsteel")
            d.cyl((-0.28, yy, 6.25), (-0.28, yy, 5.46), 0.025, 0.025, "extgalvsteel", 5)
        for yy in (-3.5, 3.5):
            d.cyl((-0.28, yy - 0.0, 6.25), (-0.28, yy, 6.25), 0.03, 0.03, "extgalvsteel", 5)
        d.cyl((-0.28, -3.5, 6.25), (-0.28, 3.5, 6.25), 0.026, 0.026, "extgalvsteel", 5)
        # Board bracket arms into truss.
        for yy in (-2.9, -1.0, 1.0, 2.9):
            d.box((-0.20, yy, 7.95), (0.46, 0.09, 0.12), "extgalvsteel")
            d.box((-0.20, yy, 6.15), (0.46, 0.09, 0.12), "extgalvsteel")
        # Concrete footings and base plates at the two posts (scaled frame half-span 7.62).
        for yy in (-7.62, 7.62):
            d.box((0, yy, 0.16), (0.95, 0.95, 0.52), "extconcrete")
            d.box((0, yy, 0.44), (0.62, 0.62, 0.05), "extgalvsteel")
        # Top maintenance lamps and small route marker plates on the posts.
        for yy in (-7.62, 7.62):
            d.box((0, yy, 2.55), (0.07, 0.42, 0.55), "extgalvsteel")
        d.box((-0.46, 0, 8.56), (0.16, 0.6, 0.10), "extgalvsteel")

    d = Detail(obj, slots)
    details(d)
    d.finish()
    export(obj, "SM_ApexExtGantry", slots)


def finish_join(parts, name, slot_names, mapping):
    remap_materials(parts, slot_names, mapping)
    return join_parts(parts, name, slot_names)


# ---------------------------------------------------------------------------
# 4. Japanese roadside warning + speed limit sign
# ---------------------------------------------------------------------------
def build_road_sign():
    reset_scene()
    slots = ["extgalvsteel", "extconcrete", "extsignspeed", "extsigncurve"]
    parts = import_parts("akina", "Sign_JP_Roadside_Warning")
    keep = []
    drop = []
    for o in parts:
        if "Post" in o.name:
            rotate_part(o, "Z", -90.0)
            bevel(o, 0.012, 2, 32)
            keep.append(o)
        else:
            drop.append(o)
    delete_parts(drop)
    obj = finish_join(keep, "SM_ApexExtRoadSign", slots, {"GalvanizedSteel": "extgalvsteel"})

    def details(d):
        # Sign post base pocket + flange bolts.
        d.box((0, 0.0, 0.12), (0.34, 0.34, 0.24), "extconcrete")
        d.box((0, 0.0, 0.26), (0.20, 0.20, 0.03), "extgalvsteel")
        for sx in (-0.075, 0.075):
            for sy in (-0.075, 0.075):
                d.cyl((sx, sy, 0.26), (sx, sy, 0.31), 0.018, 0.018, "extgalvsteel", 6)
        # Speed limit 40 disk (faces -X).
        xf = -0.085
        d.cyl((xf + 0.022, 0, 1.52), (xf, 0, 1.52), 0.34, 0.34, "extgalvsteel", 24)
        d.disk(xf - 0.004, 0.0, 1.52, 0.335, "extsignspeed")
        # Yellow curve warning diamond (square plate rotated 45 degrees in the YZ plane,
        # texture mapped upright over its bounding square).
        c = 0.43
        zc = 2.20
        pts = [(xf, -c, zc), (xf, 0.0, zc + c), (xf, c, zc), (xf, 0.0, zc - c)]
        # back plate slightly larger for depth
        cb = 0.46
        d.quad([(xf + 0.025, -cb, zc), (xf + 0.025, 0.0, zc + cb), (xf + 0.025, cb, zc), (xf + 0.025, 0.0, zc - cb)],
               "extgalvsteel", [(0, 0), (0, 1), (1, 1), (1, 0)])
        d.quad(pts, "extsigncurve", [(1, 0.5), (0.5, 1), (0, 0.5), (0.5, 0)])
        # Mounting brackets behind the plates and small sub-plate.
        for z in (1.30, 1.55, 1.95, 2.35):
            d.box((0.03, 0, z), (0.10, 0.10, 0.05), "extgalvsteel")
        d.box((0.03, 0, 1.15), (0.09, 0.12, 0.08), "extgalvsteel")

    d = Detail(obj, slots)
    details(d)
    d.finish()
    export(obj, "SM_ApexExtRoadSign", slots)


# ---------------------------------------------------------------------------
# 5. Nordschleife solar marshal booth
# ---------------------------------------------------------------------------
def build_marshal_booth():
    reset_scene()
    slots = ["extbooth", "extgalvsteel", "extconcrete", "extsolar", "extglass", "extwindow"]
    parts = import_parts("nordschleife", "Structure_Nord_MarshalBooth")
    mapping = {"MarshalBoothWhite": "extbooth", "SolarPanelDarkBlue": "extsolar",
               "CatchfenceSteel": "extgalvsteel", "BoothWindowGlass": "extglass"}
    remap_materials(parts, slots, mapping)
    for o in parts:
        if "Solar" in o.name:
            bevel(o, 0.008, 1, 30)
        elif "Cabin" in o.name:
            bevel(o, 0.045, 2, 35)
        elif "Steel" in o.name:
            bevel(o, 0.02, 2, 35)
    obj = join_parts(parts, "SM_ApexExtMarshalBooth", slots)

    def details(d):
        # Concrete slab under the whole booth (skirt buried into slopes) + entrance steps.
        d.box((1.0, 0.0, -0.16), (9.6, 3.8, 0.62), "extconcrete")
        for k in range(3):
            d.box((-1.78, -1.42 - k * 0.28, 0.28 + (2 - k) * 0.0), (1.35, 0.30, 0.20), "extconcrete")
        d.box((-1.78, -1.38, 0.30), (1.35, 0.32, 0.16), "extconcrete")
        # Cabin roof fascia, window frames and door.
        d.box((-1.80, 0.0, 2.94), (3.42, 2.62, 0.13), "extgalvsteel")
        for wy in (-1.25, 1.25):
            pass
        yf = -1.26
        # window frames on the road-facing front (-Y)
        for x0, x1 in ((-3.25, -2.30), (-2.15, -1.20), (-1.05, -0.35)):
            for xx in (x0, x1):
                d.box((xx, yf, 1.78), (0.055, 0.06, 1.05), "extgalvsteel")
            for zz in (1.27, 2.29):
                d.box(((x0 + x1) * 0.5, yf, zz), (x1 - x0 + 0.08, 0.06, 0.055), "extgalvsteel")
        # Door on the -Y side at x=+1.25 of the cabin? Cabin spans -3.42..-0.17; put door at x=-0.75.
        d.box((-0.78, -1.265, 1.42), (0.78, 0.055, 2.02), "extbooth")
        for xx in (-1.19, -0.37):
            d.box((xx, -1.30, 1.42), (0.07, 0.06, 2.06), "extgalvsteel")
        d.box((-0.78, -1.30, 2.42), (0.88, 0.06, 0.07), "extgalvsteel")
        d.box((-0.52, -1.33, 1.38), (0.05, 0.05, 0.22), "extgalvsteel")
        # Side windows on +X wall of cabin.
        for zz in (1.30, 2.25):
            d.box((-0.15, 0.0, zz), (0.05, 1.15, 0.055), "extgalvsteel")
        for yy in (-0.58, 0.0, 0.58):
            d.box((-0.15, yy, 1.78), (0.05, 0.055, 1.0), "extgalvsteel")
        # Solar canopy frame: cross beams between frame and panels, inverter, conduit.
        for xx in (0.55, 1.7, 2.85, 4.0, 5.15):
            d.box((xx, 0.0, 2.28), (0.10, 2.74, 0.11), "extgalvsteel")
        for xx in (0.42, 5.42):
            d.box((xx, 0.0, 2.15), (0.14, 2.80, 0.14), "extgalvsteel")
        d.box((0.05, -1.34, 1.35), (0.52, 0.14, 0.74), "extgalvsteel")
        d.cyl((0.05, -1.36, 1.72), (0.05, -1.36, 2.22), 0.035, 0.035, "extgalvsteel", 6)
        d.cyl((0.05, -1.34, 2.22), (0.42, -1.34, 2.42), 0.035, 0.035, "extgalvsteel", 6)
        # Roof beacon, antenna mast and rain gutter.
        d.box((-3.15, 0.0, 3.10), (0.20, 0.20, 0.18), "extwindow")
        d.box((-3.15, 0.0, 3.20), (0.26, 0.26, 0.04), "extgalvsteel")
        d.cyl((-2.85, 0.65, 3.05), (-2.85, 0.65, 4.55), 0.022, 0.014, "extgalvsteel", 6)
        d.box((-2.85, 0.65, 4.25), (0.04, 0.42, 0.04), "extgalvsteel")
        d.box((-1.80, 1.36, 2.86), (3.55, 0.10, 0.10), "extgalvsteel")
        for xx in (-3.3, -1.8, -0.3):
            d.cyl((xx, 1.32, 2.82), (xx, 1.32, 0.28), 0.036, 0.036, "extgalvsteel", 6)
        # Vent louvres on the back wall.
        for k in range(5):
            d.box((-1.80, 1.25, 2.10 - k * 0.11), (0.9, 0.04, 0.055), "extgalvsteel")
        # Safety railing along the canopy left edge and a marshal sign plate.
        d.cyl((0.15, -1.36, 2.25), (0.15, -1.36, 3.15), 0.028, 0.028, "extgalvsteel", 6)
        d.cyl((0.15, 1.36, 2.25), (0.15, 1.36, 3.15), 0.028, 0.028, "extgalvsteel", 6)
        d.cyl((0.15, -1.36, 3.15), (0.15, 1.36, 3.15), 0.026, 0.026, "extgalvsteel", 6)
        d.box((-3.50, -0.55, 1.90), (0.06, 0.85, 0.42), "extgalvsteel")
        # Surface-mounted red/white hazard stripes at the bottom front.
        for k in range(6):
            d.box((-3.25 + k * 0.35, -1.29, 0.42), (0.22, 0.045, 0.20), "extbooth" if k % 2 else "extgalvsteel")

    d = Detail(obj, slots)
    details(d)
    d.finish()
    rotate_180(obj)
    export(obj, "SM_ApexExtMarshalBooth", slots)


# ---------------------------------------------------------------------------
# 6. Nordschleife grandstand
# ---------------------------------------------------------------------------
def build_grandstand():
    reset_scene()
    slots = ["extconcrete", "extgalvsteel", "extbooth", "extwood", "extbanner", "extglass"]
    parts = import_parts("nordschleife", "Structure_Nord_Grandstand")
    mapping = {"MarshalBoothWhite": "extbooth", "TrackConcrete": "extconcrete",
               "CatchfenceSteel": "extgalvsteel"}
    remap_materials(parts, slots, mapping)
    for o in parts:
        if "Concrete" in o.name:
            bevel(o, 0.06, 2, 35)
        elif "Canopy" in o.name:
            bevel(o, 0.03, 2, 35)
        else:
            bevel(o, 0.022, 2, 35)
    obj = join_parts(parts, "SM_ApexExtGrandstand", slots)

    def details(d):
        # Buried concrete foundation skirt (keeps the stand grounded on sloped shoulders).
        d.box((0.0, 0.0, -0.30), (14.2, 7.3, 0.60), "extconcrete")
        # Six seating rows sitting on the terrace steps (front -Y, each step 0.48 m up).
        for i in range(6):
            y = -2.50 + i * 1.0
            ztop = 1.59 + i * 0.48
            # wooden bench plank with steel stanchions
            d.box((0.0, y, ztop + 0.44), (12.5, 0.44, 0.085), "extwood")
            d.box((0.0, y + 0.30, ztop + 0.67), (12.5, 0.075, 0.42), "extwood")
            for k in range(7):
                xx = -6.0 + k * 2.0
                d.box((xx, y, ztop + 0.22), (0.09, 0.40, 0.44), "extgalvsteel")
                d.box((xx, y + 0.30, ztop + 0.36), (0.08, 0.07, 0.72), "extgalvsteel")
            # front edge nosing strip
            d.box((0.0, y - 0.50, ztop - 0.04), (12.7, 0.10, 0.09), "extgalvsteel")
        # Side staircase aisles on both ends following the terrace rise, with handrails.
        for sx in (-7.05, 7.05):
            for i in range(9):
                d.box((sx, -3.35 + i * 0.78, 0.45 + i * 0.47), (0.85, 0.80, 0.16), "extconcrete")
            for sy in (-3.8, 3.7):
                d.cyl((sx + 0.42 if sx > 0 else sx - 0.42, sy, 0.0),
                      (sx + 0.42 if sx > 0 else sx - 0.42, sy, 6.7), 0.04, 0.04, "extgalvsteel", 6)
            for i in range(4):
                xx = sx + (0.42 if sx > 0 else -0.42)
                z = 1.6 + i * 1.5
                d.cyl((xx, -3.8, z), (xx, 3.7, z), 0.032, 0.032, "extgalvsteel", 5)
        # Front safety parapet and railing along the track side (-Y).
        d.box((0.0, -3.78, 0.55), (14.4, 0.16, 1.10), "extconcrete")
        for k in range(13):
            xx = -7.0 + k * 1.1667
            d.cyl((xx, -3.84, 1.10), (xx, -3.84, 2.15), 0.032, 0.032, "extgalvsteel", 5)
        for z in (1.55, 2.12):
            d.cyl((-7.0, -3.84, z), (7.0, -3.84, z), 0.032, 0.032, "extgalvsteel", 5)
        # Canopy purlins, edge fascia, player columns and diagonal roof brackets.
        for yy in (-3.6, -2.2, -0.8, 0.6, 2.0, 3.2):
            d.box((0.0, yy, 6.98), (14.5, 0.11, 0.12), "extgalvsteel")
        d.box((0.0, -3.98, 6.62), (14.55, 0.12, 0.28), "extgalvsteel")
        d.box((0.0, -3.98, 7.45), (14.55, 0.10, 0.14), "extgalvsteel")
        # Roof rear edge fascia.
        d.box((0.0, 3.44, 7.04), (14.5, 0.10, 0.26), "extgalvsteel")
        # Sponsor banner over the front fascia facing the track.
        yb = -4.105
        d.quad([(-5.1, yb, 6.20), (5.1, yb, 6.20), (5.1, yb, 6.95), (-5.1, yb, 6.95)], "extbanner",
               [(0, 0), (1, 0), (1, 1), (0, 1)])
        d.box((0.0, -4.055, 6.575), (10.3, 0.05, 0.84), "extgalvsteel")

    d = Detail(obj, slots)
    details(d)
    d.finish()
    rotate_180(obj)
    export(obj, "SM_ApexExtGrandstand", slots)


# ---------------------------------------------------------------------------
# 7. FIA catchfence module (4 m, length along X)
# ---------------------------------------------------------------------------
def build_catchfence():
    reset_scene()
    slots = ["extgalvsteel", "extconcrete", "extchainlink"]
    obj = _single_mesh_obj("SM_ApexExtCatchFence", slots)

    def details(d):
        h_main, y_over = 2.75, -0.78
        h_top = 3.68
        # Main vertical steel posts at both ends and the centre, with back stays.
        for xx in (-1.95, 1.95):
            d.box((xx, 0.0, h_top * 0.50), (0.09, 0.10, h_top), "extgalvsteel")
            d.box((xx, 0.0, 0.14), (0.42, 0.42, 0.28), "extconcrete")
            d.cyl((xx, 0.10, h_top - 0.20), (xx, 1.30, 0.18), 0.026, 0.026, "extgalvsteel", 6)
            d.box((xx, 1.32, 0.12), (0.34, 0.34, 0.24), "extconcrete")
        # Horizontal rails: bottom, mid, top (vertical section) and overhang.
        for z in (0.20, 1.45, h_main):
            d.box((0.0, 0.0, z), (4.0, 0.055, 0.055), "extgalvsteel")
        # Angled overhang frame toward the track (-Y).
        d.box((0.0, y_over * 0.5, (h_main + h_top) * 0.5), (4.0, 0.055, 0.055), "extgalvsteel",
              rot=Matrix.Rotation(math.atan2(-y_over, h_top - h_main), 4, "X"))
        d.box((0.0, y_over, h_top), (4.0, 0.065, 0.065), "extgalvsteel")
        for xx in (-1.95, 1.95):
            d.cyl((xx, 0.0, h_main - 0.25), (xx, y_over, h_top - 0.04), 0.028, 0.028, "extgalvsteel", 6)
            d.cyl((xx, 0.0, h_main - 0.25), (xx, 0.72, h_main + 0.55), 0.024, 0.024, "extgalvsteel", 6)
        # Tension wires along top and bottom of the mesh.
        for z in (0.24, h_main - 0.05):
            d.cyl((-2.0, 0.0, z), (2.0, 0.0, z), 0.012, 0.012, "extgalvsteel", 5)
        # Chain-link mesh panels (main + overhang) as slightly offset quads.
        # Main panel: UV tiles 4 m x 2.6 m -> 2.5 x 1.7 repeats at 1.6 m per texture tile.
        yq = -0.032
        x0, x1 = -2.0, 2.0
        z0, z1 = 0.22, h_main - 0.02
        d.quad([(x0, yq, z0), (x1, yq, z0), (x1, yq, z1), (x0, yq, z1)], "extchainlink",
               [(0, 0), (2.6, 0), (2.6, 1.62), (0, 1.62)])
        # Overhang panel follows the angled top frame, leaning toward -Y.
        ta = 0.35
        y_top = y_over * (1.0 + (1.0 - ta) * 0.0)
        # interpolate from (y=0,z=h_main) to (y=y_over,z=h_top)
        d.quad([(x0, -0.034, z0 + 0.0), (x1, -0.034, z0 + 0.0), (x1, y_over, h_top), (x0, y_over, h_top)], "extchainlink",
               [(0, 0), (2.6, 0), (2.6, 1.5), (0, 1.5)]) if False else None
        # Build overhang quad in the sloped plane, offset slightly toward the track side.
        p0 = Vector((x0, 0.0, h_main))
        p1 = Vector((x1, 0.0, h_main))
        p2 = Vector((x1, y_over, h_top))
        p3 = Vector((x0, y_over, h_top))
        nrm = (p2 - p1).cross(p3 - p1).normalized()
        off = nrm * 0.025
        d.quad([p0 - off, p1 - off, p2 - off, p3 - off], "extchainlink",
               [(0, 0), (2.6, 0), (2.6, 0.6), (0, 0.6)])

    d = Detail(obj, slots)
    details(d)
    d.finish()
    rotate_180(obj)
    export(obj, "SM_ApexExtCatchFence", slots)


def _single_mesh_obj(name, slot_names):
    me = bpy.data.meshes.new(name)
    obj = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(obj)
    for sn in slot_names:
        mat = bpy.data.materials.get(sn) or bpy.data.materials.new(sn)
        me.materials.append(mat)
    me.uv_layers.new(name="UVMap")
    return obj


# ---------------------------------------------------------------------------
# 8. Upgraded rural utility pole (replaces SM_ApexUtilityPole)
# ---------------------------------------------------------------------------
def build_utility_pole():
    reset_scene()
    slots = ["exttimber", "extgalvsteel", "extceramic", "extcable"]
    parts = import_parts("akina", "UtilityPole_JP_Wooden_9m")
    mapping = {"GalvanizedSteel": "extgalvsteel",
               "CeramicInsulator": "extceramic",
               "UtilityPoleWood": "exttimber"}
    remap_materials(parts, slots, mapping)
    for o in parts:
        if "Shaft" in o.name:
            bevel(o, 0.02, 2, 35)
        else:
            bevel(o, 0.01, 2, 35)
        # Shift so the pole is sunk 1.15 m below ground (landmark convention bases are buried on slopes).
        translate_part(o, (0.0, 0.0, -1.15))
        # Rotate cross-arm from X to Y (perpendicular to the road) and wires toward +X.
        rotate_part(o, "Z", 90.0)
    obj = join_parts(parts, "SM_ApexUtilityPole", slots)

    def details(d):
        # Buried shaft extension and bottom cap.
        d.cyl((0, 0, -1.60), (0, 0, 0.25), 0.19, 0.17, "exttimber", 10)
        # Three-phase 12 m catenary wire span toward +X matching the 12 m pole spacing.
        # Insulator tops after shift sit near z ~ 7.58; wires start just above them.
        y_wire = (-0.86, 0.0, 0.86)
        z0 = 7.80
        for yy in y_wire:
            prev = (0.0, yy, z0)
            for k in range(1, 7):
                t = k / 6.0
                p = (12.0 * t, yy, z0 - 0.68 * 4.0 * t * (1.0 - t))
                d.cyl(prev, p, 0.018, 0.018, "extcable", 5, caps=False)
                prev = p
        # Wire ties / clamps at the insulators.
        for yy in y_wire:
            d.box((0.0, yy, z0 - 0.03), (0.10, 0.10, 0.10), "extgalvsteel")
        # Steel climbing steps and a small service tag plate on the pole.
        for k in range(7):
            z = 2.0 + k * 0.62
            side = 1.0 if k % 2 == 0 else -1.0
            d.box((0.0, side * 0.19, z), (0.035, 0.18, 0.035), "extgalvsteel")
        d.box((-0.34, 0.0, 3.10), (0.22, 0.02, 0.30), "extgalvsteel")

    d = Detail(obj, slots)
    details(d)
    d.finish()
    export(obj, "SM_ApexUtilityPole", slots)


def render_previews():
    """Quick Blender preview renders of a few integrated assets for QA records."""
    try:
        import os
        os.environ["BLENDER_EGL"] = "1"
        scene = bpy.context.scene
        scene.render.engine = "BLENDER_EEVEE_NEXT" if hasattr(bpy.types, "RenderSettings") else "BLENDER_WORKBENCH"
    except Exception:
        pass


def main():
    build_water_tower()
    build_mountain_house()
    build_gantry()
    build_road_sign()
    build_marshal_booth()
    build_grandstand()
    build_catchfence()
    build_utility_pole()
    bpy.ops.wm.save_as_mainfile(filepath=str(HERE / "ExternalIntegrated.blend"))
    print("EXTERNAL INTEGRATED BUILD DONE", flush=True)


if __name__ == "__main__":
    main()
