"""Upgrade and rebuild the six RacingBlenderAssets library trees and the
Prop_Akina_WildflowerVerge_4m grass/blossom sub-parts into the game's tree and
grass/flower meshes.

Trees keep the library trunk branching and canopy blob layout as an inner core,
plus dense CC0-atlas foliage cards scattered on the canopy shells, photo-bark
box UVs and three material slots (bark / core / foliage).
Grass tufts and wildflower clumps are built directly from the library
WildflowerVerge_Grass / WildflowerVerge_Blossoms objects, compressed into compact
tufts, with vertical photo-grass blade UVs, petal UVs, stems and material slots
(grass / petals).

Output: SourceArt/ExternalIntegrated/Library/*.glb (read by build_natural_assets.py).

Run:
  D:\\blender\\blender.exe -b --factory-startup -P Unreal/ApexInfinite/SourceArt/ExternalIntegrated/build_library_vegetation.py
"""
from pathlib import Path
import math
import random
import bpy
import bmesh
from mathutils import Vector, Matrix

HERE = Path(__file__).resolve().parent
EXT = HERE.parent / "External" / "RacingBlenderAssets" / "exports" / "glb"
OUT = HERE / "Library"
OUT.mkdir(parents=True, exist_ok=True)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def import_objects(sub, name):
    reset()
    bpy.ops.import_scene.gltf(filepath=str((EXT / sub / (name + ".glb")).resolve()))
    objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return objs


def mesh_data(obj):
    me = obj.data
    me.calc_loop_triangles()
    M = obj.matrix_world
    verts = [M @ v.co for v in me.vertices]
    tris = [tuple(lt.vertices) for lt in me.loop_triangles]
    return verts, tris


def islands_of(nverts, tris):
    parent = list(range(nverts))

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    def union(a, b):
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[rb] = ra

    for t in tris:
        union(t[0], t[1])
        union(t[0], t[2])
    groups = {}
    for i, t in enumerate(tris):
        r = find(t[0])
        groups.setdefault(r, []).append(i)
    return list(groups.values())


def rnd_vec(rng, s=1.0):
    return Vector((rng.uniform(-s, s), rng.uniform(-s, s), rng.uniform(-s, s)))


def append_shared(bm, verts, tris, mat_idx, smooth=True, shrink=None):
    vmap = {}
    for t in tris:
        vs = []
        for vi in t:
            p = verts[vi]
            if shrink is not None:
                if len(shrink) == 3:
                    cen, k, newcen = shrink
                    p = newcen + (p - cen) * k
                else:
                    cen, k = shrink
                    p = cen + (p - cen) * k
            if vi not in vmap:
                vmap[vi] = bm.verts.new(p)
            vs.append(vmap[vi])
        try:
            f = bm.faces.new(vs)
        except ValueError:
            continue
        f.material_index = mat_idx
        f.smooth = smooth
    return vmap


def add_tri_with_uv(bm, uv_layer, p0, p1, p2, uv0, uv1, uv2, mat_idx, smooth=True):
    vs = [bm.verts.new(p0), bm.verts.new(p1), bm.verts.new(p2)]
    try:
        f = bm.faces.new(vs)
    except ValueError:
        return None
    f.material_index = mat_idx
    f.smooth = smooth
    for loop, uvc in zip(f.loops, (uv0, uv1, uv2)):
        loop[uv_layer].uv = uvc
    return f


def add_card(bm, uv_layer, anchor, direction, width, length, mat_idx, flip_u=False, roll=0.0):
    d = direction.normalized()
    ref = Vector((0, 0, 1)) if abs(d.z) < 0.9 else Vector((1, 0, 0))
    side = d.cross(ref).normalized()
    if roll:
        side = (Matrix.Rotation(roll, 4, d) @ side).normalized()
    A = anchor - side * width * 0.5
    B = anchor + side * width * 0.5
    C = B + d * length
    D = A + d * length
    u0, u1 = (1.0, 0.0) if flip_u else (0.0, 1.0)
    add_tri_with_uv(bm, uv_layer, A, B, C, (u0, 0.0), (u1, 0.0), (u1, 1.0), mat_idx, smooth=False)
    add_tri_with_uv(bm, uv_layer, A, C, D, (u0, 0.0), (u1, 1.0), (u0, 1.0), mat_idx, smooth=False)


def add_root_flare(bm, uv_layer, verts, mat_idx):
    base_r = 0.0
    for p in verts:
        if p.z < 0.32:
            r = math.hypot(p.x, p.y)
            if 0.05 < r < 0.8:
                base_r = max(base_r, r)
    base_r = min(0.62, max(0.20, base_r * 1.04))
    sides = 12
    ring0, ring1 = [], []
    z0, z1 = -0.14, 0.52
    r0, r1 = base_r * 1.34, base_r * 0.94
    for i in range(sides):
        a = 2 * math.pi * i / sides
        wob = 1.0 + 0.10 * math.sin(a * 3.0 + 1.7)
        ring0.append(bm.verts.new((math.cos(a) * r0 * wob, math.sin(a) * r0 * wob, z0)))
        ring1.append(bm.verts.new((math.cos(a) * r1, math.sin(a) * r1, z1)))
    faces = []
    for i in range(sides):
        j = (i + 1) % sides
        f = bm.faces.new((ring0[i], ring0[j], ring1[j], ring1[i]))
        f.material_index = mat_idx
        f.smooth = True
        faces.append(f)
    for f in faces:
        for loop in f.loops:
            co = loop.vert.co
            loop[uv_layer].uv = (math.atan2(co.y, co.x) / (2 * math.pi) * 3.0 + 0.5, co.z / 0.85)
    return faces


def box_uv_face(f, uv_layer, tile=0.85, offset=(0.0, 0.0)):
    n = f.normal
    ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
    for loop in f.loops:
        co = loop.vert.co
        if az >= ax and az >= ay:
            u, v = co.x / tile, co.y / tile
        elif ax >= ay:
            u, v = co.y / tile, co.z / tile
        else:
            u, v = co.x / tile, co.z / tile
        loop[uv_layer].uv = (u + offset[0], v + offset[1])


def core_uv_faces(bm, uv_layer, faces, rng):
    for f in faces:
        f.normal_update()
        n = f.normal.copy()
        if n.length < 1e-5:
            n = Vector((0, 0, 1))
        n.normalize()
        pts = [l.vert.co for l in f.loops]
        cen = sum(pts, Vector()) / max(1, len(pts))
        # tangent basis from the face itself
        t = Vector((0, 0, 1)).cross(n)
        if t.length < 1e-4:
            t = Vector((1, 0, 0)).cross(n)
        t.normalize()
        b = n.cross(t).normalized()
        ext = max(0.15, max((p - cen).length for p in pts))
        cu = rng.uniform(0.38, 0.62)
        cv = rng.uniform(0.34, 0.66)
        span = 0.27
        for loop in f.loops:
            d = loop.vert.co - cen
            u = cu + (d.dot(t) / ext) * span
            v = cv + (d.dot(b) / ext) * span
            loop[uv_layer].uv = (max(0.06, min(0.94, u)), max(0.06, min(0.94, v)))


def sample_surface(verts, tris, rng, count):
    items = []
    total = 0.0
    for t in tris:
        a, b, c = verts[t[0]], verts[t[1]], verts[t[2]]
        n = (b - a).cross(c - a)
        area = n.length * 0.5
        if area > 1e-6:
            total += area
            items.append((total, t, normal := (n.normalized() if n.length > 1e-9 else Vector((0, 0, 1)))))
    if not items:
        return []
    out = []
    for _ in range(count):
        r = rng.random() * total
        lo, hi = 0, len(items) - 1
        while lo < hi:
            mid = (lo + hi) // 2
            if items[mid][0] < r:
                lo = mid + 1
            else:
                hi = mid
        _, t, n = items[lo]
        a, b, c = verts[t[0]], verts[t[1]], verts[t[2]]
        u = rng.random()
        v = rng.random()
        if u + v > 1.0:
            u, v = 1.0 - u, 1.0 - v
        p = a + (b - a) * u + (c - a) * v
        out.append((p, n))
    return out


def write_asset(bm, uv_layer, name, slot_names):
    bm.normal_update()
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(obj)
    for sn in slot_names:
        mat = bpy.data.materials.get("lib_" + sn) or bpy.data.materials.new("lib_" + sn)
        mat.name = sn
        me.materials.append(mat)
    # material slot order must match the indices used while building (slot_names order)
    for i, sn in enumerate(slot_names):
        me.materials[i].name = sn
    path = OUT / (name + ".glb")
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=str(path), export_format="GLB", use_selection=True,
        export_image_format="NONE", export_yup=True, export_apply=True,
        export_texcoords=True, export_normals=True, export_materials="EXPORT",
        export_extras=False, export_animations=False)
    bb = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    mn = [round(min(p[k] for p in bb), 2) for k in range(3)]
    mx = [round(max(p[k] for p in bb), 2) for k in range(3)]
    tris = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    print("LIBVEG %s tris=%d verts=%d bounds=%s..%s" % (name, tris, len(obj.data.vertices), mn, mx), flush=True)


# ---------------------------------------------------------------------------
# Trees
# ---------------------------------------------------------------------------
TREE_SPECS = [
    # target, glb subdir, library name, kind, seed, card_points, card_size
    ("SM_Nat_Tree_Broadleaf_A", "nordschleife", "Tree_Nord_Eifel_Broadleaf", "broadleaf", 5101, 245, (1.25, 1.85)),
    ("SM_Nat_Tree_Broadleaf_B", "akina", "Tree_Akina_Autumn_Maple", "maple", 5202, 245, (1.25, 1.85)),
    ("SM_Nat_Tree_Blossom_A", "akina", "Tree_Akina_Sakura_Large", "blossom", 5303, 265, (1.20, 1.80)),
    ("SM_Nat_Tree_Blossom_B", "akina", "Tree_Akina_Sakura_Overhang", "blossom", 5404, 265, (1.20, 1.80)),
    ("SM_Nat_Tree_Conifer_A", "akina", "Tree_Akina_Japanese_Cedar", "conifer", 5505, 235, (0.95, 1.48)),
    ("SM_Nat_Tree_Conifer_B", "nordschleife", "Tree_Nord_Eifel_Pine", "conifer", 5606, 245, (1.00, 1.56)),
]


def build_tree(target, sub, src, kind, seed, points, size_range):
    rng = random.Random(seed)
    objs = import_objects(sub, src)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    slots = ["bark", "core", "foliage"]
    idx = {n: i for i, n in enumerate(slots)}

    canopy_objs = []
    for o in objs:
        verts, tris = mesh_data(o)
        if "Trunk" in o.name:
            append_shared(bm, verts, tris, idx["bark"], smooth=True)
            add_root_flare(bm, uv, verts, idx["bark"])
            # box-project trunk faces
            trunk_faces = [f for f in bm.faces if f.material_index == idx["bark"]]
            off = (rng.uniform(0, 4), rng.uniform(0, 4))
            for f in trunk_faces:
                box_uv_face(f, uv, 0.85, off)
        else:
            canopy_objs.append((verts, tris))

    shrink_k = 0.66 if kind in ("broadleaf", "maple", "blossom") else 0.74
    pull_k = 0.72 if kind in ("broadleaf", "maple", "blossom") else 0.82
    # overall canopy centre first so island positions are pulled inward coherently
    canopy_center = Vector((0.0, 0.0, 0.0))
    cn = 0
    for verts, _ in canopy_objs:
        for p in verts:
            canopy_center += p
            cn += 1
    if cn:
        canopy_center /= cn
    all_pts = []
    for verts, tris in canopy_objs:
        isl = islands_of(len(verts), tris)
        for group in isl:
            ivs = set()
            for ti in group:
                ivs.update(tris[ti])
            cen = sum((verts[v] for v in ivs), Vector()) / max(1, len(ivs))
            newcen = canopy_center + (cen - canopy_center) * pull_k
            append_shared(bm, verts, [tris[ti] for ti in group], idx["core"], smooth=True,
                          shrink=(cen, shrink_k, newcen))
        all_pts.append((verts, tris))
    # canopy centre used to keep card normals outward
    allv = [p for verts, _ in all_pts for p in verts]
    center = sum(allv, Vector()) / max(1, len(allv))

    # core UVs into dense atlas centre
    core_faces = [f for f in bm.faces if f.material_index == idx["core"]]
    core_uv_faces(bm, uv, core_faces, rng)

    # leaf cards from CC0 atlases
    total_area = 0.0
    areas = []
    for verts, tris in all_pts:
        for t in tris:
            a, b, c = verts[t[0]], verts[t[1]], verts[t[2]]
            ar = ((b - a).cross(c - a)).length * 0.5
            if ar > 1e-5:
                total_area += ar
                areas.append((verts, tris, total_area))
    for k in range(points):
        # distribute points per canopy area
        r = rng.random() * total_area
        lo, hi = 0, len(areas) - 1
        while lo < hi:
            mid = (lo + hi) // 2
            if areas[mid][2] < r:
                lo = mid + 1
            else:
                hi = mid
        verts, tris = areas[lo][0], areas[lo][1]
        samp = sample_surface(verts, tris, rng, 1)
        if not samp:
            continue
        p, n = samp[0]
        if n.dot(p - center) < 0.0:
            n = -n
        if kind == "conifer":
            base = (n * 0.55 + Vector((0, 0, -0.16)) + rnd_vec(rng, 0.38)).normalized()
        else:
            base = (n * 0.62 + Vector((0, 0, 1)) * 0.40 + rnd_vec(rng, 0.32)).normalized()
        for c in range(2):
            if kind == "conifer":
                d = Matrix.Rotation(c * math.pi * 0.5 + rng.uniform(-0.45, 0.45), 4, n) @ base
                d.z -= 0.10
                d = (d + rnd_vec(rng, 0.12)).normalized()
                length = rng.uniform(*size_range)
                width = length * rng.uniform(0.62, 0.82)
            else:
                d = Matrix.Rotation(c * math.radians(78.0) + rng.uniform(-0.35, 0.35), 4, n) @ base
                d = (d + rnd_vec(rng, 0.16)).normalized()
                if d.z < -0.12:
                    d.z = abs(d.z) * 0.35
                    d.normalize()
                length = rng.uniform(*size_range)
                width = length * rng.uniform(0.82, 1.04)
            anchor = p - d * length * 0.10 + rnd_vec(rng, 0.10)
            add_card(bm, uv, anchor, d, width, length, idx["foliage"],
                     flip_u=(rng.random() < 0.5), roll=rng.uniform(-0.65, 0.65))
    write_asset(bm, uv, target, slots)


# ---------------------------------------------------------------------------
# Grass tufts and wildflower clumps from Prop_Akina_WildflowerVerge_4m
# ---------------------------------------------------------------------------
def load_wildflower():
    objs = import_objects("akina", "Prop_Akina_WildflowerVerge_4m")
    grass = None
    blossom = None
    for o in objs:
        if "Grass" in o.name:
            grass = mesh_data(o)
        if "Blossom" in o.name:
            blossom = mesh_data(o)
    return grass, blossom


def blade_uv_for_vertex(local, minx, spanx, zmin, spanz, u0, du):
    fx = 0.0 if spanx < 1e-5 else (local.x - minx) / spanx
    fz = 0.0 if spanz < 1e-5 else (local.z - zmin) / spanz
    return (max(0.0, min(0.99, u0 + fx * du)), 0.06 + 0.88 * max(0.0, min(1.0, fz)))


def add_grass_blades(bm, uv, verts, tris, mat_idx, rng, xscale, yscale, zscale, y_center, count=None, size_filter=1.0):
    """Build natural arched 3-segment tapered meadow grass blades (replaces stiff straight spikes)."""
    isl = islands_of(len(verts), tris)
    if count is not None and count < len(isl):
        step = len(isl) / float(count)
        isl = [isl[int(i * step)] for i in range(count)]
    # Generate 2 arched tapered blades per sampled position for lush natural tufts
    for group in isl:
        ivs = set()
        for ti in group:
            ivs.update(tris[ti])
        cen = sum((verts[v] for v in ivs), Vector()) / max(1, len(ivs))
        if abs(cen.y - y_center) > 1.65 * size_filter:
            continue
        base_h = max(0.24, max(verts[v].z for v in ivs) - min(verts[v].z for v in ivs)) * zscale
        for sub in range(2):
            bx = cen.x * xscale + rng.uniform(-0.14, 0.14)
            by = (cen.y - y_center) * yscale + rng.uniform(-0.14, 0.14)
            yaw = rng.uniform(0.0, 2.0 * math.pi)
            h = base_h * rng.uniform(0.55, 1.18)
            arch = h * rng.uniform(0.22, 0.55)
            w_base = rng.uniform(0.022, 0.036)
            dx, dy = math.cos(yaw), math.sin(yaw)
            sx, sy = -dy, dx
            u0 = rng.uniform(0.0, 0.82)
            du = rng.uniform(0.10, 0.16)
            # 4 height rings tapering to a soft pointed tip with quadratic outward droop
            rings = []
            for k, (ft, fw) in enumerate(((0.0, 1.0), (0.35, 0.82), (0.72, 0.48), (1.0, 0.08))):
                dist = arch * (ft * ft)
                z = -0.02 + h * ft * (1.0 - 0.12 * ft * ft)
                cx = bx + dx * dist
                cy = by + dy * dist
                hw = w_base * 0.5 * fw
                vL = bm.verts.new((cx - sx * hw, cy - sy * hw, z))
                vR = bm.verts.new((cx + sx * hw, cy + sy * hw, z))
                rings.append((vL, vR, ft))
            for k in range(3):
                v0L, v0R, ft0 = rings[k]
                v1L, v1R, ft1 = rings[k + 1]
                try:
                    f = bm.faces.new((v0L, v0R, v1R, v1L))
                except ValueError:
                    continue
                f.material_index = mat_idx
                f.smooth = True
                uvs = ((u0, 0.05 + 0.88 * ft0), (u0 + du, 0.05 + 0.88 * ft0),
                       (u0 + du, 0.05 + 0.88 * ft1), (u0, 0.05 + 0.88 * ft1))
                for loop, uvc in zip(f.loops, uvs):
                    loop[uv].uv = uvc


def add_flower_clumps(bm, uv, verts, tris, mat_petals, mat_stems, rng, xscale, yscale, zscale, y_center, count=None):
    isl = islands_of(len(verts), tris)
    if count is not None and count < len(isl):
        step = len(isl) / float(count)
        isl = [isl[int(i * step)] for i in range(count)]
    for group in isl:
        ivs = set()
        for ti in group:
            ivs.update(tris[ti])
        cen = sum((verts[v] for v in ivs), Vector()) / max(1, len(ivs))
        if abs(cen.y - y_center) > 1.70:
            continue
        rot = Matrix.Rotation(rng.uniform(0, 6.28), 4, "Z")
        newcen = Vector((cen.x * xscale + rng.uniform(-0.05, 0.05),
                         (cen.y - y_center) * yscale + rng.uniform(-0.06, 0.06),
                         cen.z * zscale + rng.uniform(-0.03, 0.03)))
        pts = {}
        for vi in ivs:
            lp = verts[vi] - cen
            pts[vi] = newcen + (rot @ Vector((lp.x * 0.95, lp.y * 0.95, lp.z * zscale)))
        # petals mapped planar into the neutral petal photo
        u_off = rng.uniform(-0.08, 0.08)
        v_off = rng.uniform(-0.08, 0.08)
        for ti in group:
            t = tris[ti]
            try:
                f = bm.faces.new([bm.verts.new(pts[vi]) for vi in t])
            except ValueError:
                continue
            f.material_index = mat_petals
            f.smooth = True
            for loop, vi in zip(f.loops, t):
                lp = pts[vi] - newcen
                u = 0.5 + max(-0.46, min(0.46, lp.x / 0.22)) + u_off
                v = 0.5 + max(-0.46, min(0.46, lp.y / 0.22)) + v_off
                loop[uv].uv = (u, v)
        # thin crossed stems from the ground up to the flower head
        foot = Vector((newcen.x, newcen.y, 0.0))
        top = Vector((newcen.x + rng.uniform(-0.03, 0.03), newcen.y + rng.uniform(-0.03, 0.03), max(0.12, newcen.z - 0.04)))
        for k in range(2):
            side = rot @ Vector((0.011, 0.0, 0.0)) if k == 0 else rot @ Vector((0.0, 0.011, 0.0))
            u0 = rng.uniform(0.1, 0.8)
            add_tri_with_uv(bm, uv, foot - side, foot + side, top + side,
                            (u0, 0.05), (u0 + 0.08, 0.05), (u0 + 0.08, 0.92), mat_stems, smooth=True)
            add_tri_with_uv(bm, uv, foot - side, top + side, top - side,
                            (u0, 0.05), (u0 + 0.08, 0.92), (u0, 0.92), mat_stems, smooth=True)


def build_grass(target, seed, xscale, yscale, zscale, blade_count=None, flowers=0, flower_count=None, flower_z=1.0):
    rng = random.Random(seed)
    (gverts, gtris), (bverts, btris) = load_wildflower()
    # geometry is in the imported scene; build in a fresh scene-independent bmesh
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    if flowers > 0:
        slots = ["grass", "petals"]
        idx = {"grass": 0, "petals": 1}
    else:
        slots = ["grass"]
        idx = {"grass": 0}
    # grass
    add_grass_blades(bm, uv, gverts, gtris, idx["grass"], rng, xscale, yscale, zscale, 0.11, count=blade_count)
    if flowers > 0:
        add_flower_clumps(bm, uv, bverts, btris, idx["petals"], idx["grass"], rng,
                          xscale * 0.95, yscale * 1.10, zscale * flower_z, 0.0, count=flower_count)
    write_asset(bm, uv, target, slots)


def main():
    for spec in TREE_SPECS:
        build_tree(*spec)
    # grass tufts: compact copies of the library grass strip
    build_grass("SM_Nat_Grass_A", 6101, 0.92, 0.20, 0.95, blade_count=None)
    build_grass("SM_Nat_Grass_B", 6202, 0.92, 0.25, 1.25, blade_count=None)
    # wildflower clumps: library blossoms + supporting grass blades + stems
    build_grass("SM_Nat_Flower_A", 6303, 0.90, 0.22, 0.95, blade_count=110, flowers=1, flower_count=14, flower_z=0.95)
    build_grass("SM_Nat_Flower_B", 6404, 0.92, 0.26, 1.15, blade_count=130, flowers=1, flower_count=18, flower_z=1.15)
    bpy.ops.wm.save_as_mainfile(filepath=str(HERE / "LibraryVegetation.blend"))
    print("LIBRARY VEGETATION BUILD DONE", flush=True)


if __name__ == "__main__":
    main()
