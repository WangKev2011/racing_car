"""Build the original ApexInfinite roadside / landmark micro-prop kit.

Run headless with Blender 5.2 LTS (wrap in qa/opus-microprops/run_blender_locked.ps1 to hold qa/.ue-lock):
  D:\\blender\\blender.exe -b --factory-startup -P Unreal/ApexInfinite/SourceArt/Blender/build_microprops.py -- [--groups A,B,C,D] [--no-render] [--no-thumbs]

Outputs:
  SourceArt/MicroProps/SM_Micro_*.glb   one GLB per prop, exported at origin
  SourceArt/MicroProps/MicroProps.blend editable library (props laid out on a grid)
  SourceArt/MicroProps/manifest.json    metadata (also copied to qa/opus-microprops/manifest.json)
  qa/opus-microprops/sheet_*.png        preview sheets, qa/opus-microprops/thumbs/*.png per-prop renders

Conventions (all props):
  metres; +Z up; +Y forward / "into the scene"; the readable / front side of every prop faces -Y
  (towards a viewer or the road when the prop stands on the far side of it); stairs ascend along +Y.
  Pivot bottom-centre (footprint centre, z=0), except hanging props (rope, bunting, lantern string)
  whose attach points sit at z=0 with the geometry hanging below ("pivot": "hang_top").
  Tileable segments (walls, fence) repeat every tile_period_m along X.
  Material slots are named Micro_<Surface>. COLOR_0 vertex colour: RGB = weathering/grime multiplier
  (darker near the ground, per-part tone variation), A = up-facing mask for snow/moss/dust blending.
  All geometry is original, authored procedurally here; no external meshes or textures are used.
"""
from __future__ import annotations

import json
import math
import random
import sys
import zlib
from math import atan2, cos, pi, radians, sin, sqrt
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector, noise

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
OUT_DIR = HERE.parent / "MicroProps"
QA_DIR = REPO / "qa" / "opus-microprops"
THUMB_DIR = QA_DIR / "thumbs"

# ---------------------------------------------------------------------------------------------
# Materials: linear base colour, roughness, metallic, optional emission, double-sided, UV tile (m)
# ---------------------------------------------------------------------------------------------
MATS: dict[str, dict] = {
    "Micro_Stone":          dict(c=(0.34, 0.33, 0.30), r=0.88, m=0.0, tile=1.2),
    "Micro_StoneDark":      dict(c=(0.20, 0.20, 0.19), r=0.92, m=0.0, tile=1.2),
    "Micro_Moss":           dict(c=(0.10, 0.18, 0.05), r=0.95, m=0.0, tile=0.6),
    "Micro_Concrete":       dict(c=(0.48, 0.47, 0.44), r=0.92, m=0.0, tile=1.5),
    "Micro_Timber":         dict(c=(0.22, 0.13, 0.07), r=0.78, m=0.0, tile=1.0),
    "Micro_TimberWeathered": dict(c=(0.31, 0.27, 0.22), r=0.90, m=0.0, tile=1.0),
    "Micro_TimberLight":    dict(c=(0.56, 0.40, 0.24), r=0.70, m=0.0, tile=0.6),
    "Micro_Bark":           dict(c=(0.11, 0.08, 0.05), r=0.96, m=0.0, tile=0.5),
    "Micro_EndGrain":       dict(c=(0.58, 0.42, 0.26), r=0.85, m=0.0, tile=0.3),
    "Micro_SplitWood":      dict(c=(0.50, 0.36, 0.21), r=0.85, m=0.0, tile=0.5),
    "Micro_Bamboo":         dict(c=(0.42, 0.40, 0.17), r=0.55, m=0.0, tile=0.5),
    "Micro_Iron":           dict(c=(0.055, 0.055, 0.06), r=0.55, m=1.0, tile=0.5),
    "Micro_Rust":           dict(c=(0.24, 0.10, 0.04), r=0.85, m=0.3, tile=0.5),
    "Micro_Chrome":         dict(c=(0.80, 0.80, 0.80), r=0.15, m=1.0, tile=0.5),
    "Micro_Copper":         dict(c=(0.16, 0.34, 0.28), r=0.65, m=0.35, tile=1.0),
    "Micro_Rope":           dict(c=(0.55, 0.44, 0.24), r=0.95, m=0.0, tile=0.3),
    "Micro_Cord":           dict(c=(0.55, 0.06, 0.04), r=0.80, m=0.0, tile=0.3),
    "Micro_Paper":          dict(c=(0.86, 0.85, 0.80), r=0.70, m=0.0, ds=True, tile=0.3),
    "Micro_LanternGlow":    dict(c=(1.00, 0.80, 0.52), r=0.60, m=0.0, e=(1.0, 0.58, 0.28), es=3.0, tile=0.5),
    "Micro_BulbWarm":       dict(c=(1.00, 0.85, 0.60), r=0.10, m=0.0, e=(1.0, 0.62, 0.30), es=12.0, tile=0.2),
    "Micro_Glass":          dict(c=(0.03, 0.045, 0.05), r=0.05, m=0.0, tile=0.3),
    "Micro_Water":          dict(c=(0.025, 0.055, 0.055), r=0.03, m=0.0, tile=1.0),
    "Micro_SignBlank":      dict(c=(0.82, 0.80, 0.72), r=0.75, m=0.0, ds=True, tile=1.0),
    "Micro_PlasticWhite":   dict(c=(0.80, 0.80, 0.78), r=0.40, m=0.0, tile=0.5),
    "Micro_PlasticBlack":   dict(c=(0.02, 0.02, 0.022), r=0.50, m=0.0, tile=0.5),
    "Micro_ReflectorOrange": dict(c=(1.00, 0.30, 0.02), r=0.20, m=0.0, e=(1.0, 0.28, 0.02), es=0.4, tile=0.2),
    "Micro_Rubber":         dict(c=(0.022, 0.022, 0.024), r=0.86, m=0.0, tile=0.5),
    "Micro_PaintGreen":     dict(c=(0.05, 0.20, 0.11), r=0.40, m=0.25, tile=0.5),
    "Micro_DrumPaint":      dict(c=(0.33, 0.06, 0.035), r=0.55, m=0.4, tile=0.6),
    "Micro_FabricRed":      dict(c=(0.62, 0.05, 0.035), r=0.85, m=0.0, ds=True, tile=0.3),
    "Micro_FabricCream":    dict(c=(0.80, 0.74, 0.58), r=0.85, m=0.0, ds=True, tile=0.3),
    "Micro_FabricBlue":     dict(c=(0.04, 0.13, 0.42), r=0.85, m=0.0, ds=True, tile=0.3),
    "Micro_Bone":           dict(c=(0.78, 0.72, 0.60), r=0.70, m=0.0, tile=0.3),
    "Micro_Horn":           dict(c=(0.30, 0.25, 0.18), r=0.55, m=0.0, tile=0.3),
    "Micro_Shadow":         dict(c=(0.012, 0.011, 0.010), r=1.00, m=0.0, tile=1.0),
    "Micro_DryBrush":       dict(c=(0.43, 0.32, 0.17), r=0.95, m=0.0, tile=0.3),
}

STONE, MOSS, CONC = "Micro_Stone", "Micro_Moss", "Micro_Concrete"
TIMBER, WTIMBER, LTIMBER = "Micro_Timber", "Micro_TimberWeathered", "Micro_TimberLight"
IRON, RUST, ROPE, PAPER = "Micro_Iron", "Micro_Rust", "Micro_Rope", "Micro_Paper"
SIGN, SHADOW = "Micro_SignBlank", "Micro_Shadow"


def clamp01(x: float) -> float:
    return 0.0 if x < 0.0 else 1.0 if x > 1.0 else x


def smoothstep(a: float, b: float, x: float) -> float:
    t = clamp01((x - a) / (b - a))
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------------------------------------
# Primitive builders. Each returns a fresh bmesh in local space with outward normals.
# ---------------------------------------------------------------------------------------------
def cube(sx: float, sy: float, sz: float, bevel: float = 0.0, seg: int = 1, base: bool = True):
    """Box of size sx*sy*sz; bottom at z=0 when base, optional chamfer/round bevel."""
    t = bmesh.new()
    bmesh.ops.create_cube(t, size=1.0)
    for v in t.verts:
        v.co = Vector((v.co.x * sx, v.co.y * sy, v.co.z * sz + (sz / 2 if base else 0.0)))
    if bevel > 0:
        b = min(bevel, 0.45 * min(sx, sy, sz))
        bmesh.ops.bevel(t, geom=list(t.verts) + list(t.edges), offset=b, offset_type='OFFSET',
                        profile_type='SUPERELLIPSE', segments=seg, profile=0.5, affect='EDGES',
                        clamp_overlap=True)
    return t


def lathe(profile, seg: int = 12, phase: float = 0.0, caps: bool = True, closed: bool = False,
          angles=None):
    """Revolve a bottom-to-top (r, z) profile around Z. r=0 entries become poles."""
    t = bmesh.new()
    angs = list(angles) if angles else [phase + 2 * pi * j / seg for j in range(seg)]
    m = len(angs)
    rings = []
    for r, z in profile:
        if r <= 1e-6:
            rings.append([t.verts.new((0.0, 0.0, z))])
        else:
            rings.append([t.verts.new((r * cos(a), r * sin(a), z)) for a in angs])
    cnt = len(rings)
    pairs = list(range(cnt - 1)) + ([cnt - 1] if closed else [])
    for i in pairs:
        A, B = rings[i], rings[(i + 1) % cnt]
        if len(A) == 1 and len(B) == 1:
            continue
        for j in range(m):
            j1 = (j + 1) % m
            if len(A) == 1:
                vs = (A[0], B[j1], B[j])
            elif len(B) == 1:
                vs = (A[j], A[j1], B[0])
            else:
                vs = (A[j], A[j1], B[j1], B[j])
            t.faces.new(vs)
    if caps and not closed:
        if len(rings[0]) > 1:
            t.faces.new(list(reversed(rings[0])))
        if len(rings[-1]) > 1:
            t.faces.new(rings[-1])
    return t


def cyl(r: float, h: float, seg: int = 10, r2: float | None = None):
    return lathe([(r, 0.0), (r if r2 is None else r2, h)], seg)


def frames(pts):
    """Parallel-transport frames (T, N, B) along a polyline."""
    n = len(pts)
    T = []
    for i in range(n):
        a, b = pts[max(i - 1, 0)], pts[min(i + 1, n - 1)]
        T.append((b - a).normalized())
    ref = Vector((0, 0, 1)) if abs(T[0].z) < 0.9 else Vector((1, 0, 0))
    N = [(ref - T[0] * ref.dot(T[0])).normalized()]
    for i in range(1, n):
        nv = N[-1].copy()
        ax = T[i - 1].cross(T[i])
        if ax.length > 1e-9:
            nv = Matrix.Rotation(T[i - 1].angle(T[i]), 3, ax.normalized()) @ nv
        nv = (nv - T[i] * nv.dot(T[i])).normalized()
        N.append(nv)
    B = [T[i].cross(N[i]) for i in range(n)]
    return T, N, B


def tube(pts, radii, seg: int = 6, caps: bool = True):
    """Sweep a circle along pts with per-point radii. UVs: u around, v along (square texels)."""
    pts = [Vector(p) for p in pts]
    n = len(pts)
    if not isinstance(radii, (list, tuple)):
        radii = [radii] * n
    T, N, B = frames(pts)
    t = bmesh.new()
    uvl = t.loops.layers.uv.new("UVMap")
    s = [0.0]
    for i in range(1, n):
        s.append(s[-1] + (pts[i] - pts[i - 1]).length)
    circ = 2 * pi * max(sum(radii) / n, 1e-4)
    rings = []
    for i in range(n):
        rings.append([t.verts.new(pts[i] + radii[i] * (cos(2 * pi * j / seg) * N[i] +
                                                       sin(2 * pi * j / seg) * B[i]))
                      for j in range(seg)])
    for i in range(n - 1):
        for j in range(seg):
            j1 = (j + 1) % seg
            f = t.faces.new((rings[i][j], rings[i][j1], rings[i + 1][j1], rings[i + 1][j]))
            uvs = ((j / seg, s[i] / circ), ((j + 1) / seg, s[i] / circ),
                   ((j + 1) / seg, s[i + 1] / circ), (j / seg, s[i + 1] / circ))
            for lo, uv in zip(f.loops, uvs):
                lo[uvl].uv = uv
    if caps:
        for ring, rev in ((rings[0], True), (rings[-1], False)):
            order = list(range(seg))[::-1] if rev else list(range(seg))
            f = t.faces.new([ring[j] for j in order])
            for lo, j in zip(f.loops, order):
                a = 2 * pi * j / seg
                lo[uvl].uv = (0.5 + 0.5 * cos(a), 0.5 + 0.5 * sin(a))
    return t


def prism(poly, depth: float, cap_idx: int = 0, side_idx=None):
    """Extrude an (x, z) polygon along Y (front cap at y=-depth/2). Per-face material indices."""
    t = bmesh.new()
    F = [t.verts.new((x, -depth / 2, z)) for x, z in poly]
    Bk = [t.verts.new((x, depth / 2, z)) for x, z in poly]
    caps = [t.faces.new(F), t.faces.new(list(reversed(Bk)))]
    n = len(poly)
    sides = []
    for i in range(n):
        j = (i + 1) % n
        sides.append(t.faces.new((F[i], Bk[i], Bk[j], F[j])))
    bmesh.ops.recalc_face_normals(t, faces=t.faces[:])
    for f in caps:
        f.material_index = cap_idx
    for i, f in enumerate(sides):
        f.material_index = side_idx[i] if side_idx else 0
    return t


def flat_panel(poly, y: float = 0.0, facing: float = -1.0):
    """Single-sided ngon in the XZ plane at depth y facing -Y (facing=-1) or +Y, UV 0..1 by bbox."""
    t = bmesh.new()
    uvl = t.loops.layers.uv.new("UVMap")
    xs = [p[0] for p in poly]
    zs = [p[1] for p in poly]
    x0, x1, z0, z1 = min(xs), max(xs), min(zs), max(zs)
    vs = [t.verts.new((x, y, z)) for x, z in poly]
    f = t.faces.new(vs)
    t.normal_update()
    if f.normal.y * facing < 0:
        f.normal_flip()
    for lo in f.loops:
        u = (lo.vert.co.x - x0) / max(x1 - x0, 1e-6)
        if facing > 0:
            u = 1.0 - u
        lo[uvl].uv = (u, (lo.vert.co.z - z0) / max(z1 - z0, 1e-6))
    return t


def rect(w: float, h: float):
    return [(-w / 2, 0.0), (w / 2, 0.0), (w / 2, h), (-w / 2, h)]


def lump(rx: float, ry: float, rz: float, seed: float = 0.0, sub: int = 1):
    """Flattened noisy icosphere (moss cushion / pebble), bottom near z=0."""
    t = bmesh.new()
    bmesh.ops.create_icosphere(t, subdivisions=sub, radius=1.0)
    for v in t.verts:
        z = v.co.z if v.co.z > 0 else v.co.z * 0.25
        v.co = Vector((v.co.x * rx, v.co.y * ry, z * rz))
    noisify(t, min(rx, ry, rz) * 0.35, 6.0 / max(rx, 0.05), seed)
    return t


def noisify(t, amp: float, freq: float = 3.0, seed: float = 0.0, floor_lock: bool = False):
    off = Vector((seed * 1.37 + 3.1, seed * 2.11 + 7.7, seed * 0.73 + 1.9))
    for v in t.verts:
        d = noise.noise_vector(v.co * freq + off) * amp
        if floor_lock and v.co.z < 1e-4:
            d.z = 0.0
        v.co += d
    return t


def xf(t, loc=(0, 0, 0), rot=(0, 0, 0), scale=None, mat: Matrix | None = None):
    """Transform a temp bmesh in place (euler degrees XYZ, or explicit 4x4 matrix)."""
    R = mat if mat is not None else Euler([radians(a) for a in rot], 'XYZ').to_matrix().to_4x4()
    M = Matrix.Translation(Vector(loc)) @ R
    if scale is not None:
        if isinstance(scale, (int, float)):
            scale = (scale, scale, scale)
        M = M @ Matrix.Diagonal(Vector((*scale, 1.0)))
    bmesh.ops.transform(t, matrix=M, verts=t.verts[:])
    if M.to_3x3().determinant() < 0:
        bmesh.ops.reverse_faces(t, faces=t.faces[:])
    return t


def align_z(direction) -> Matrix:
    return Vector((0, 0, 1)).rotation_difference(Vector(direction).normalized()).to_matrix().to_4x4()


def rod(p0, p1, r: float, seg: int = 8, r1: float | None = None):
    """Cylinder from p0 to p1."""
    p0, p1 = Vector(p0), Vector(p1)
    d = p1 - p0
    return xf(cyl(r, d.length, seg, r1), loc=p0, mat=align_z(d))


def sag_line(p0, p1, sag: float, n: int):
    p0, p1 = Vector(p0), Vector(p1)
    out = []
    for i in range(n):
        u = i / (n - 1)
        p = p0.lerp(p1, u)
        p.z -= sag * 4 * u * (1 - u)
        out.append(p)
    return out


# ---------------------------------------------------------------------------------------------
# Prop accumulator
# ---------------------------------------------------------------------------------------------
class Prop:
    """Accumulates parts into one bmesh with material slots, UVs and weathering vertex colour."""

    def __init__(self, name: str, group: str, desc: str, place: str, hang: bool = False,
                 tile: float | None = None):
        self.short = name
        self.name = "SM_Micro_" + name
        self.group = group
        self.desc = desc
        self.place = place
        self.hang = hang
        self.tile = tile
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UVMap")
        self.col = self.bm.loops.layers.color.new("Col")
        self.mats: list[str] = []
        self.rng = random.Random(zlib.crc32(name.encode()))

    def mi(self, m: str) -> int:
        if m not in MATS:
            raise KeyError(m)
        if m not in self.mats:
            self.mats.append(m)
        return self.mats.index(m)

    def add(self, t, mat, loc=(0, 0, 0), rot=(0, 0, 0), scale=None, sharp: float = 40.0,
            tint=None, var: float = 0.05, mat4: Matrix | None = None):
        """Transform temp bmesh t, split edges sharper than `sharp` degrees, append it."""
        xf(t, loc, rot, scale, mat4)
        t.normal_update()
        if sharp is not None and sharp < 180:
            th = radians(sharp)
            edges = [e for e in t.edges if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > th]
            if edges:
                bmesh.ops.split_edges(t, edges=edges)
        mats = [mat] if isinstance(mat, str) else list(mat)
        idx = [self.mi(m) for m in mats]
        own = t.loops.layers.uv.get("UVMap")
        base = tint or (1.0, 1.0, 1.0)
        k = 1.0 + self.rng.uniform(-var, var)
        hue = self.rng.uniform(-var, var) * 0.5
        col = (clamp01(base[0] * k * (1 + hue)), clamp01(base[1] * k), clamp01(base[2] * k * (1 - hue)), 1.0)
        off = Vector((self.rng.random(), self.rng.random()))
        vmap = {v: self.bm.verts.new(v.co) for v in t.verts}
        for f in t.faces:
            try:
                nf = self.bm.faces.new([vmap[v] for v in f.verts])
            except ValueError:
                continue
            slot = min(f.material_index, len(idx) - 1)
            nf.material_index = idx[slot]
            nf.smooth = True
            tile = MATS[mats[slot]].get("tile", 1.0)
            n = f.normal
            ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
            for lo_new, lo_old in zip(nf.loops, f.loops):
                if own is not None:
                    uv = Vector(lo_old[own].uv)
                else:
                    p = lo_old.vert.co
                    if ax >= ay and ax >= az:
                        uv = Vector((p.y * (1 if n.x > 0 else -1), p.z)) / tile + off
                    elif ay >= az:
                        uv = Vector((p.x * (-1 if n.y > 0 else 1), p.z)) / tile + off
                    else:
                        uv = Vector((p.x, p.y * (1 if n.z > 0 else -1))) / tile + off
                lo_new[self.uv].uv = uv
                lo_new[self.col] = col
        t.free()

    def finalize(self):
        """Triangulate, drop to z=0 (ground props), bake grime + up-mask into vertex colour."""
        bm = self.bm
        bmesh.ops.triangulate(bm, faces=bm.faces[:], quad_method='BEAUTY', ngon_method='BEAUTY')
        bm.normal_update()
        zmin = min(v.co.z for v in bm.verts)
        if not self.hang and abs(zmin) > 1e-6:
            for v in bm.verts:
                v.co.z -= zmin
            zmin = 0.0
        for f in bm.faces:
            up = max(0.0, f.normal.z) ** 2
            for lo in f.loops:
                c = lo[self.col]
                g = 1.0 if self.hang else 0.62 + 0.38 * smoothstep(0.0, 0.45, lo.vert.co.z - zmin)
                lo[self.col] = (c[0] * g, c[1] * g, c[2] * g, up)

    def to_object(self):
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me)
        self.bm.free()
        for m in self.mats:
            me.materials.append(get_mat(m))
        ca = me.color_attributes.get("Col")
        if ca is not None:
            me.color_attributes.active_color = ca
            try:
                me.color_attributes.render_color_index = list(me.color_attributes).index(ca)
            except Exception:
                pass
        obj = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(obj)
        return obj


def get_mat(name: str):
    m = bpy.data.materials.get(name)
    if m is not None:
        return m
    d = MATS[name]
    m = bpy.data.materials.new(name)
    if m.node_tree is None:
        m.use_nodes = True
    nt = m.node_tree
    b = next((n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED'), None)
    if b is None:
        nt.nodes.clear()
        b = nt.nodes.new('ShaderNodeBsdfPrincipled')
        out = nt.nodes.new('ShaderNodeOutputMaterial')
        nt.links.new(b.outputs[0], out.inputs[0])
    b.inputs["Base Color"].default_value = (*d["c"], 1.0)
    b.inputs["Roughness"].default_value = d["r"]
    b.inputs["Metallic"].default_value = d["m"]
    if d.get("e"):
        b.inputs["Emission Color"].default_value = (*d["e"], 1.0)
        b.inputs["Emission Strength"].default_value = d["es"]
    m.diffuse_color = (*d["c"], 1.0)
    m.roughness = d["r"]
    m.metallic = d["m"]
    m.use_backface_culling = not d.get("ds", False)
    return m


# =============================================================================================
# A. Shrine / torii approach set
# =============================================================================================
def build_shrine_steps(P: Prop):
    N, rise, tread, W = 5, 0.16, 0.38, 2.4
    L = N * tread
    y0 = -L / 2
    rng = P.rng
    for i in range(N):
        parts = rng.choice([2, 3, 3])
        cuts = sorted(rng.uniform(-W / 2 + 0.45, W / 2 - 0.45) for _ in range(parts - 1))
        edges = [-W / 2] + cuts + [W / 2]
        d = tread + (0.06 if i < N - 1 else 0.0)
        for a, b in zip(edges, edges[1:]):
            t = cube(b - a - 0.012, d, (i + 1) * rise, bevel=0.035, seg=2)
            noisify(t, 0.010, 2.5, rng.random() * 100, floor_lock=True)
            # worn tread: soften the front top edge a little more in the middle of the flight
            for v in t.verts:
                if v.co.z > (i + 1) * rise - 0.02 and v.co.y < -d / 2 + 0.05:
                    v.co.z -= 0.012 * (1 - min(1.0, abs((a + b) / 2 + v.co.x) / (W / 2)))
            P.add(t, STONE, loc=((a + b) / 2, y0 + i * tread + d / 2, 0),
                  rot=(0, 0, rng.uniform(-0.6, 0.6)), sharp=50, var=0.08)
    # top landing slabs
    for sx, w in ((-0.62, 1.22), (0.62, 1.2)):
        t = cube(w - 0.012, 0.55, N * rise, bevel=0.03, seg=2)
        noisify(t, 0.01, 2.5, rng.random() * 100, floor_lock=True)
        P.add(t, STONE, loc=(sx, y0 + L + 0.275, 0), sharp=50, var=0.08)
    # sloped side stones (sode-ishi) and squat end posts
    side_len = L + 0.55 + 0.08
    for sgn in (-1, 1):
        x = sgn * (W / 2 + 0.17)
        t = cube(0.34, side_len, 1.0, bevel=0.03, seg=2)
        h0, h1 = rise + 0.20, N * rise + 0.20
        for v in t.verts:
            f = clamp01((v.co.y / side_len + 0.5 - 0.06) / 0.80)
            v.co.z *= h0 + (h1 - h0) * f
        noisify(t, 0.012, 2.0, rng.random() * 100, floor_lock=True)
        P.add(t, STONE, loc=(x, y0 - 0.08 + side_len / 2, 0), sharp=50, var=0.06)
        post = lathe([(0.25, 0.0), (0.25, 0.48), (0.235, 0.50), (0.12, 0.60), (0.0, 0.62)],
                     angles=[radians(a) for a in (45, 135, 225, 315)])
        noisify(post, 0.01, 3.0, rng.random() * 100, floor_lock=True)
        P.add(post, STONE, loc=(x, y0 - 0.22, 0), rot=(0, 0, rng.uniform(-4, 4)), sharp=40, var=0.06)
        # moss cushions on the side stones and step corners
        for _ in range(3):
            fy = rng.uniform(0.1, 0.85)
            yy = y0 - 0.08 + side_len * fy
            zz = h0 + (h1 - h0) * clamp01((fy - 0.06) / 0.80)
            P.add(lump(rng.uniform(0.08, 0.15), rng.uniform(0.06, 0.12), 0.022, rng.random() * 9),
                  MOSS, loc=(x + rng.uniform(-0.07, 0.07), yy, zz - 0.008), rot=(0, 0, rng.uniform(0, 360)),
                  sharp=70)
    for i in rng.sample(range(N), 3):
        sx = rng.choice((-1, 1)) * (W / 2 - rng.uniform(0.05, 0.25))
        P.add(lump(rng.uniform(0.06, 0.12), rng.uniform(0.05, 0.09), 0.018, rng.random() * 9),
              MOSS, loc=(sx, y0 + i * tread + tread * 0.75, (i + 1) * rise - 0.007), sharp=70)


def stone_lantern(P: Prop, ox: float = 0.0, oy: float = 0.0, yaw: float = 0.0, s: float = 0.93):
    """Original hexagonal stone lantern, ~1.8 m tall after scale s."""
    rng = P.rng

    def put(t, mat=STONE, amp=0.006, sharp=40):
        if amp:
            noisify(t, amp, 6.0, rng.random() * 50)
        P.add(t, mat, loc=(ox, oy, 0), rot=(0, 0, yaw), scale=s, sharp=sharp, var=0.04)

    put(lathe([(0.40, 0.0), (0.40, 0.09), (0.35, 0.15), (0.25, 0.20), (0.25, 0.22), (0.18, 0.24)], 6))
    put(lathe([(0.13, 0.22), (0.12, 0.32), (0.11, 0.56), (0.135, 0.58), (0.135, 0.63), (0.11, 0.65),
               (0.10, 0.90), (0.12, 0.92)], 12), sharp=50)
    put(lathe([(0.14, 0.90), (0.22, 0.94), (0.31, 1.00), (0.31, 1.07), (0.25, 1.09)], 6))
    # light chamber: glowing paper core, six corner posts, four solid side panels
    put(lathe([(0.165, 1.08), (0.165, 1.40)], 6), mat="Micro_LanternGlow", amp=0)
    for j in range(6):
        a = 2 * pi * j / 6
        put(xf(cube(0.06, 0.06, 0.32, bevel=0.008), loc=(0.19 * cos(a), 0.19 * sin(a), 1.08),
               rot=(0, 0, math.degrees(a))), amp=0.003)
    for k in (0, 2, 3, 5):
        a = radians(30 + 60 * k)
        put(xf(cube(0.17, 0.035, 0.30), loc=(0.168 * cos(a), 0.168 * sin(a), 1.09),
               rot=(0, 0, math.degrees(a) - 90)), amp=0.003)
        if k in (0, 3):  # moon / sun cut-outs read as small glowing discs
            put(xf(cyl(0.045, 0.006, 12), loc=(0.187 * cos(a), 0.187 * sin(a), 1.25),
                   mat=align_z((cos(a), sin(a), 0))), mat="Micro_LanternGlow", amp=0)
    put(lathe([(0.25, 1.39), (0.30, 1.40), (0.47, 1.43), (0.49, 1.47), (0.44, 1.50), (0.30, 1.56),
               (0.18, 1.63), (0.11, 1.67), (0.09, 1.69)], 6), sharp=35)
    for j in range(6):
        a = 2 * pi * j / 6
        put(xf(lathe([(0.035, 0.0), (0.045, 0.03), (0.03, 0.07), (0.0, 0.085)], 6),
               loc=(0.48 * cos(a), 0.48 * sin(a), 1.455), rot=(0, 0, 0)), amp=0.004)
    put(lathe([(0.09, 1.69), (0.10, 1.71), (0.065, 1.74), (0.09, 1.79), (0.085, 1.84), (0.055, 1.89),
               (0.02, 1.92), (0.0, 1.93)], 12), sharp=55)
    for _ in range(3):
        a = rng.uniform(0, 2 * pi)
        r = rng.uniform(0.22, 0.34)
        t = lump(rng.uniform(0.05, 0.09), rng.uniform(0.04, 0.07), 0.020, rng.random() * 9)
        xf(t, loc=(r * cos(a), r * sin(a), 1.61 - (r - 0.1) * 0.45 if r < 0.3 else 1.495),
           rot=(0, 0, math.degrees(a)))
        P.add(t, MOSS, loc=(ox, oy, 0), rot=(0, 0, yaw), scale=s, sharp=70)
    t = lump(0.10, 0.075, 0.022, rng.random() * 9)
    xf(t, loc=(0.21, -0.11, 0.155))
    P.add(t, MOSS, loc=(ox, oy, 0), rot=(0, 0, yaw), scale=s, sharp=70)


def build_stone_lantern(P: Prop):
    stone_lantern(P)


def build_stone_lantern_pair(P: Prop):
    stone_lantern(P, ox=-1.7, yaw=0.0)
    stone_lantern(P, ox=1.7, yaw=3.0, s=0.92)


def build_shimenawa(P: Prop):
    span, sag, n = 3.0, 0.16, 56
    c = sag_line((-span / 2, 0, 0), (span / 2, 0, 0), sag, n)
    us = [i / (n - 1) for i in range(n)]
    R = [0.035 + 0.075 * sin(pi * u) ** 0.7 for u in us]
    T, N, B = frames(c)
    s = [0.0]
    for i in range(1, n):
        s.append(s[-1] + (c[i] - c[i - 1]).length)
    for k in range(3):
        pts, rad = [], []
        for i in range(n):
            ph = 2 * pi * k / 3 + s[i] * 7.5
            pts.append(c[i] + R[i] * 0.48 * (cos(ph) * N[i] + sin(ph) * B[i]))
            rad.append(R[i] * 0.60)
        t = tube(pts, rad, seg=7)
        noisify(t, 0.003, 25.0, k * 3.3)
        P.add(t, ROPE, sharp=80, var=0.06)
    # straw tassels (hanging bundles) and zigzag paper streamers
    rng = P.rng
    for u in (0.25, 0.5, 0.75):
        i = round(u * (n - 1))
        top = c[i] - Vector((0, 0, R[i] * 0.7))
        t = lathe([(0.0, -0.42), (0.028, -0.415), (0.055, -0.37), (0.05, -0.25), (0.04, -0.12),
                   (0.028, -0.07), (0.034, -0.065), (0.034, -0.04), (0.026, -0.035), (0.014, 0.0)], 9)
        noisify(t, 0.006, 30.0, u * 10)
        P.add(t, ROPE, loc=top, rot=(rng.uniform(-5, 5), rng.uniform(-5, 5), rng.uniform(0, 60)),
              sharp=70, var=0.08)
    for u in (0.125, 0.375, 0.625, 0.875):
        i = round(u * (n - 1))
        top = c[i] + Vector((0, -R[i] * 0.85, -R[i] * 0.4))
        w, h = 0.055, 0.085
        yaw = rng.uniform(-10, 10)
        tab = cube(0.022, 0.004, 0.06)
        P.add(xf(tab, loc=(0, 0, -0.05)), PAPER, loc=top, rot=(0, 0, yaw), sharp=60)
        for q in range(4):
            dx = (w * 0.5 if q % 2 else 0.0) - w * 0.25
            seg_t = cube(w, 0.004, h - 0.004)
            xf(seg_t, loc=(dx, 0.0, -0.05 - (q + 1) * h))
            P.add(seg_t, PAPER, loc=top, rot=(rng.uniform(-3, 3), 0, yaw), sharp=60, var=0.02)


def build_offering_box(P: Prop):
    W, D, H = 1.0, 0.55, 0.52
    rng = P.rng
    for sx in (-1, 1):
        for sy in (-1, 1):
            P.add(cube(0.08, 0.08, 0.06, bevel=0.01), TIMBER, loc=(sx * (W / 2 - 0.05), sy * (D / 2 - 0.05), 0))
            P.add(cube(0.07, 0.07, H - 0.06, bevel=0.008), TIMBER,
                  loc=(sx * (W / 2 - 0.035), sy * (D / 2 - 0.035), 0.06))
    for sy in (-1, 1):
        P.add(cube(W - 0.10, 0.025, H - 0.14), TIMBER, loc=(0, sy * (D / 2 - 0.02), 0.08), var=0.03)
        for z in (0.14, 0.27):
            P.add(cube(W - 0.12, 0.018, 0.035, bevel=0.005), TIMBER, loc=(0, sy * (D / 2 - 0.004), z))
    for sx in (-1, 1):
        P.add(cube(0.025, D - 0.10, H - 0.14), TIMBER, loc=(sx * (W / 2 - 0.02), 0, 0.08), var=0.03)
    # top rim
    for sy in (-1, 1):
        P.add(cube(W + 0.02, 0.07, 0.05, bevel=0.01), TIMBER, loc=(0, sy * (D / 2 - 0.025), H - 0.05))
    for sx in (-1, 1):
        P.add(cube(0.07, D - 0.10, 0.05, bevel=0.01), TIMBER, loc=(sx * (W / 2 - 0.025), 0, H - 0.05))
    # diamond-section coin slats
    for k in range(6):
        y = -D / 2 + 0.09 + k * (D - 0.18) / 5
        P.add(cube(W - 0.10, 0.042, 0.042, base=False), LTIMBER, loc=(0, y, H - 0.035), rot=(45, 0, 0),
              sharp=40, var=0.06)
    P.add(cube(W - 0.10, D - 0.10, 0.01), SHADOW, loc=(0, 0, H - 0.16))
    # iron corner straps
    for sx in (-1, 1):
        for z in (0.07, H - 0.13):
            P.add(cube(0.11, 0.006, 0.07), IRON, loc=(sx * (W / 2 - 0.05), -D / 2 - 0.003, z))
            P.add(cube(0.006, 0.11, 0.07), IRON, loc=(sx * (W / 2 + 0.003), -D / 2 + 0.05, z))
            for bx in (0.025, 0.08):
                P.add(xf(cyl(0.006, 0.006, 6), mat=align_z((0, -1, 0))), IRON,
                      loc=(sx * (W / 2 - bx), -D / 2 - 0.006, z + 0.035))


def build_ema_rack(P: Prop):
    rng = P.rng
    for sx in (-0.8, 0.8):
        P.add(cube(0.28, 0.42, 0.12, bevel=0.02), STONE, loc=(sx, 0, 0), sharp=50, var=0.06)
        P.add(cube(0.09, 0.09, 1.66, bevel=0.01), TIMBER, loc=(sx, 0, 0.12))
    rails = (1.00, 1.36)
    for z in rails:
        P.add(cube(1.80, 0.05, 0.06, bevel=0.008), TIMBER, loc=(0, -0.05, z))
    P.add(cube(1.75, 0.07, 0.07, bevel=0.01), TIMBER, loc=(0, 0, 1.70))
    # small gable roof
    for sgn in (-1, 1):
        P.add(cube(1.96, 0.34, 0.025, base=False), "Micro_Copper", loc=(0, sgn * 0.15, 1.86),
              rot=(-sgn * 24, 0, 0), sharp=40)
    P.add(cube(1.98, 0.06, 0.05, bevel=0.01), "Micro_Copper", loc=(0, 0, 1.905))
    for sx in (-0.8, 0.8):
        P.add(cube(0.07, 0.30, 0.10, bevel=0.01), TIMBER, loc=(sx, 0, 1.74))
    # ema plaques: pentagonal boards hanging on cords
    ema = [(-0.075, 0.0), (0.075, 0.0), (0.075, 0.07), (0.0, 0.105), (-0.075, 0.07)]
    for z in rails:
        x = -0.78
        while x < 0.78:
            h = z - 0.03 - 0.115
            board = prism(ema, 0.009)
            rot = (rng.uniform(-6, 6), rng.uniform(-5, 5), rng.uniform(-10, 10))
            P.add(board, "Micro_TimberLight", loc=(x, -0.085, h), rot=rot, sharp=40, var=0.10)
            P.add(rod((x - 0.012, -0.08, h + 0.10), (x, -0.078, z + 0.03), 0.0025, 4), "Micro_Cord", sharp=80)
            x += rng.uniform(0.15, 0.19)
            if rng.random() < 0.15:
                x += 0.12


def build_chozuya(P: Prop):
    rng = P.rng
    P.add(cube(1.40, 0.86, 0.10, bevel=0.02), STONE, sharp=50, var=0.05)
    # rough-hewn basin: octagonal lathe with chamfered corners, scaled to a rectangle
    ch = 9
    angs = [radians(a) for c in (45, 135, 225, 315) for a in (c - ch, c + ch)]
    t = lathe([(0.75, 0.0), (0.76, 0.40), (0.74, 0.46), (0.70, 0.48), (0.60, 0.48), (0.57, 0.45),
               (0.55, 0.20)], angles=angs)
    noisify(t, 0.012, 3.0, rng.random() * 9)
    P.add(t, STONE, loc=(0, 0, 0.10), scale=(0.78, 0.43, 1.0), sharp=40, var=0.05)
    P.add(cube(0.68, 0.36, 0.006), "Micro_Water", loc=(0, 0, 0.10 + 0.40))
    # bamboo feed standpipe strapped to a stone post at the back-right, with sloped spout
    P.add(cube(0.12, 0.12, 1.04, bevel=0.015), STONE, loc=(0.48, 0.31, 0.10), sharp=50)

    def bamboo(p0, p1, r):
        d = Vector(p1) - Vector(p0)
        L = d.length
        prof = [(r, 0.0)]
        nodes = max(2, int(L / 0.28))
        for k in range(1, nodes):
            z = L * k / nodes
            prof += [(r, z - 0.01), (r * 1.12, z), (r, z + 0.01)]
        prof.append((r, L))
        return xf(lathe(prof, 10), loc=p0, mat=align_z(d))

    P.add(bamboo((0.48, 0.22, 0.10), (0.48, 0.22, 1.08), 0.026), "Micro_Bamboo", sharp=60)
    P.add(bamboo((0.48, 0.22, 1.00), (0.10, 0.02, 0.82), 0.021), "Micro_Bamboo", sharp=60)
    for bz in (0.46, 0.92):
        P.add(cube(0.142, 0.185, 0.022, bevel=0.004), ROPE, loc=(0.48, 0.278, bz), sharp=60)
    # ladle rack (two bamboo rods across the basin) and two ladles resting cup-down
    top = 0.10 + 0.48
    for x in (-0.18, 0.18):
        P.add(bamboo((x, -0.20, top + 0.012), (x, 0.20, top + 0.012), 0.012), "Micro_Bamboo", sharp=60)
    for k, y in enumerate((-0.07, 0.07)):
        hx0, hx1 = -0.34, 0.17
        P.add(rod((hx0, y, top + 0.045), (hx1, y, top + 0.045), 0.009, 6), LTIMBER, sharp=70)
        cup = lathe([(0.0, 0.0), (0.038, 0.0), (0.042, 0.075), (0.036, 0.075), (0.033, 0.006)], 12)
        P.add(cup, LTIMBER, loc=(hx1 + 0.035, y, top + 0.11), rot=(180, 0, 0), sharp=60)


def build_shrine_sign(P: Prop):
    for sx in (-0.5, 0.5):
        P.add(cube(0.08, 0.08, 1.77, bevel=0.01), TIMBER, loc=(sx, 0.0, 0.0))
        P.add(cube(0.08, 0.22, 0.06, bevel=0.008), TIMBER, loc=(sx, 0.0, 1.70))
    P.add(cube(0.98, 0.035, 0.70, bevel=0.006), TIMBER, loc=(0, 0.0, 0.92), var=0.03)
    for z in (0.90, 1.62):
        P.add(cube(1.08, 0.05, 0.05, bevel=0.008), TIMBER, loc=(0, -0.01, z))
    P.add(flat_panel(rect(0.90, 0.64), y=-0.0185), SIGN, loc=(0, 0, 0.95), sharp=None, var=0.0)
    for sgn in (-1, 1):
        P.add(cube(1.24, 0.22, 0.022, base=False), "Micro_Copper", loc=(0, sgn * 0.09, 1.78),
              rot=(-sgn * 26, 0, 0), sharp=40)
    P.add(cube(1.26, 0.045, 0.045, bevel=0.008), "Micro_Copper", loc=(0, 0, 1.805))


# =============================================================================================
# B. Roadside / hairpin kit
# =============================================================================================
def build_delineator(P: Prop):
    P.add(lathe([(0.075, 0.0), (0.075, 0.03), (0.053, 0.05)], 12), "Micro_PlasticBlack", sharp=50)
    P.add(lathe([(0.05, 0.0), (0.05, 1.02), (0.045, 1.06), (0.02, 1.085), (0.0, 1.09)], 12),
          "Micro_PlasticWhite", sharp=60)
    P.add(lathe([(0.0515, 0.80), (0.0515, 0.86)], 12, caps=False), "Micro_PlasticBlack", sharp=60)
    P.add(cube(0.03, 0.04, 0.06), IRON, loc=(0, -0.055, 0.92))
    P.add(lathe([(0.064, 0.0), (0.064, 0.016)], 16), "Micro_PlasticBlack", loc=(0, -0.075, 0.95),
          rot=(90, 0, 0), sharp=50)
    P.add(lathe([(0.053, 0.0), (0.051, 0.008), (0.03, 0.013), (0.0, 0.0145)], 16),
          "Micro_ReflectorOrange", loc=(0, -0.091, 0.95), rot=(90, 0, 0), sharp=60)


def build_km_marker(P: Prop):
    P.add(cube(0.34, 0.26, 0.08, bevel=0.012), CONC, sharp=50)
    t = cube(0.22, 0.14, 0.66, bevel=0.012)
    noisify(t, 0.003, 8.0, 1.0)
    P.add(t, CONC, loc=(0, 0, 0.08), sharp=50)
    cap = lathe([(0.1414, 0.0), (0.1414, 0.015), (0.03, 0.085), (0.0, 0.09)],
                angles=[radians(a) for a in (45, 135, 225, 315)])
    P.add(cap, CONC, loc=(0, 0, 0.74), scale=(1.1, 0.7, 1.0), sharp=30)
    P.add(cube(0.17, 0.008, 0.34), "Micro_PlasticWhite", loc=(0, -0.071, 0.34))
    P.add(flat_panel(rect(0.15, 0.32), y=-0.0755), SIGN, loc=(0, 0, 0.35), sharp=None, var=0.0)


def build_timber_retaining_wall(P: Prop):
    rng = P.rng
    rows, rh = 5, 0.235
    for i in range(rows):
        z = 0.02 + i * rh
        cuts = [-2.0, 2.0]
        if rng.random() < 0.6:
            cuts.insert(1, rng.uniform(-1.3, 1.3))
        for a, b in zip(cuts, cuts[1:]):
            t = cube(b - a - 0.008, 0.065, rh - 0.012, bevel=0.012)
            noisify(t, 0.006, 1.8, rng.random() * 50)
            P.add(t, WTIMBER, loc=((a + b) / 2, 0.033, z), rot=(rng.uniform(-0.8, 0.8), 0, rng.uniform(-0.3, 0.3)),
                  sharp=50, var=0.10)
    P.add(cube(4.0, 0.11, 0.06, bevel=0.02, seg=2), WTIMBER, loc=(0, 0.04, 0.02 + rows * rh), sharp=50)
    for x in (-1.0, 1.0):
        post = lathe([(0.085, 0.0), (0.08, 1.30), (0.06, 1.33), (0.0, 1.34)], 9)
        noisify(post, 0.006, 4.0, x * 3)
        P.add(post, TIMBER, loc=(x, -0.08, 0.0), rot=(0, 0, rng.uniform(0, 40)), sharp=60)
        for k in (1, 3):
            zc = 0.02 + k * rh + rh / 2
            P.add(xf(cyl(0.022, 0.006, 6), mat=align_z((0, -1, 0))), IRON, loc=(x, -0.16, zc))
            P.add(xf(cyl(0.014, 0.012, 6), mat=align_z((0, -1, 0))), IRON, loc=(x, -0.166, zc))


def build_drystone_wall(P: Prop):
    rng = P.rng
    H, D0, D1 = 0.85, 0.62, 0.46
    z = 0.0
    course = 0
    while z < H - 0.08:
        h = rng.uniform(0.14, 0.23) * (1.15 if course == 0 else 1.0)
        h = min(h, H - z)
        x = -2.0 + (rng.uniform(0.0, 0.2) if course % 2 else 0.0)
        if x > -2.0:
            w = x + 2.0
            d = D0 + (D1 - D0) * (z / H)
            t = cube(w - 0.012, d * rng.uniform(0.92, 1.0), h - 0.012, bevel=0.03)
            noisify(t, 0.018, 3.5, rng.random() * 99, floor_lock=(course == 0))
            P.add(t, STONE, loc=(-2.0 + w / 2, rng.uniform(-0.02, 0.02), z), sharp=45, var=0.12)
        while x < 2.0 - 0.05:
            w = min(rng.uniform(0.24, 0.58) * (1.2 if course == 0 else 1.0), 2.0 - x)
            if 2.0 - (x + w) < 0.15:
                w = 2.0 - x
            d = D0 + (D1 - D0) * (z / H)
            t = cube(w - 0.014, d * rng.uniform(0.9, 1.0), h - 0.012, bevel=0.03)
            noisify(t, 0.02, 3.5, rng.random() * 99, floor_lock=(course == 0))
            P.add(t, STONE, loc=(x + w / 2, rng.uniform(-0.025, 0.025), z),
                  rot=(rng.uniform(-2, 2), rng.uniform(-2.5, 2.5), rng.uniform(-2, 2)), sharp=45, var=0.12)
            x += w
        z += h
        course += 1
    # coping: stones set on edge along the top
    x = -2.0
    while x < 1.95:
        th = min(rng.uniform(0.08, 0.15), 2.0 - x)
        t = cube(th - 0.01, D1 * rng.uniform(0.85, 0.98), rng.uniform(0.18, 0.28), bevel=0.025)
        noisify(t, 0.015, 4.0, rng.random() * 99)
        P.add(t, STONE, loc=(x + th / 2, 0, z - 0.01), rot=(0, rng.uniform(-7, 7), rng.uniform(-3, 3)),
              sharp=45, var=0.12)
        x += th
    for _ in range(5):
        zz = rng.uniform(0.05, 0.6)
        yf = -(D0 + (D1 - D0) * zz / H) / 2 + 0.01
        P.add(lump(rng.uniform(0.07, 0.16), rng.uniform(0.06, 0.12), 0.035, rng.random() * 9), MOSS,
              loc=(rng.uniform(-1.8, 1.8), yf, zz), rot=(80, 0, rng.uniform(-30, 30)), sharp=70)


def build_drain_grate(P: Prop):
    for sy in (-1, 1):
        P.add(cube(1.0, 0.07, 0.12, bevel=0.01), CONC, loc=(0, sy * 0.215, 0), sharp=50)
    for sx in (-1, 1):
        P.add(cube(0.07, 0.36, 0.12, bevel=0.01), CONC, loc=(sx * 0.465, 0, 0), sharp=50)
    P.add(cube(0.86, 0.36, 0.01), SHADOW, loc=(0, 0, 0.0))
    for sy in (-1, 1):
        P.add(cube(0.86, 0.02, 0.03), IRON, loc=(0, sy * 0.17, 0.085))
    P.add(cube(0.86, 0.012, 0.03), IRON, loc=(0, 0, 0.085))
    for k in range(15):
        x = -0.40 + k * 0.80 / 14
        P.add(cube(0.014, 0.34, 0.034), IRON, loc=(x, 0, 0.083))
    for sy in (-1, 1):
        P.add(cube(0.86, 0.024, 0.026), RUST, loc=(0, sy * 0.168, 0.059))
    for sx in (-1, 1):
        P.add(cube(0.024, 0.36, 0.026), RUST, loc=(sx * 0.418, 0, 0.059))


def wall_with_hole(w: float, h: float, th: float, r: float, cz: float, seg: int = 24):
    """Rectangular slab (x in [-w/2,w/2], z in [0,h], y in [-th/2,th/2]) with a round bore along Y."""
    t = bmesh.new()
    corners = [(w / 2, 0.0), (w / 2, h), (-w / 2, h), (-w / 2, 0.0)]
    cang = [atan2(cz_ - cz, cx) % (2 * pi) for cx, cz_ in corners]

    def edge_point(a):
        dx, dz = cos(a), sin(a)
        ts = []
        if abs(dx) > 1e-9:
            ts += [(w / 2) / dx if dx > 0 else (-w / 2) / dx]
        if abs(dz) > 1e-9:
            ts += [(h - cz) / dz if dz > 0 else (0.0 - cz) / dz]
        tt = min(x for x in ts if x > 0)
        return (dx * tt, cz + dz * tt)

    angs = [2 * pi * j / seg for j in range(seg)]
    outer = []
    for j in range(seg):
        a0, a1 = angs[j], angs[(j + 1) % seg] if j + 1 < seg else 2 * pi
        outer.append(("p", j, edge_point(a0)))
        for ci, ca in sorted(enumerate(cang), key=lambda q: q[1]):
            if a0 < ca < a1:
                outer.append(("c", ci, corners[ci]))
    ys = (-th / 2, th / 2)
    inner = {y: [t.verts.new((r * cos(a), y, cz + r * sin(a))) for a in angs] for y in ys}
    ov = {y: [t.verts.new((p[0], y, p[1])) for _, _, p in outer] for y in ys}
    # map each outer point to its owning circle segment
    owner = []
    j = -1
    for kind, idx, _ in outer:
        if kind == "p":
            j = idx
        owner.append(j)
    for y in ys:
        for k in range(len(outer)):
            k1 = (k + 1) % len(outer)
            ja = owner[k]
            if outer[k1][0] == "p":
                jb = outer[k1][1]
                if jb != ja:
                    t.faces.new((inner[y][ja], inner[y][jb], ov[y][k1], ov[y][k]))
                else:
                    t.faces.new((inner[y][ja], ov[y][k1], ov[y][k]))
            else:
                t.faces.new((inner[y][ja], ov[y][k1], ov[y][k]))
    no = len(outer)
    for k in range(no):
        k1 = (k + 1) % no
        t.faces.new((ov[ys[0]][k], ov[ys[0]][k1], ov[ys[1]][k1], ov[ys[1]][k]))
    for j in range(seg):
        j1 = (j + 1) % seg
        t.faces.new((inner[ys[0]][j], inner[ys[1]][j], inner[ys[1]][j1], inner[ys[0]][j1]))
    bmesh.ops.remove_doubles(t, verts=t.verts[:], dist=1e-5)
    bmesh.ops.recalc_face_normals(t, faces=t.faces[:])
    return t


def build_culvert_head(P: Prop):
    rng = P.rng
    r, cz = 0.38, 0.50
    t = wall_with_hole(2.2, 1.1, 0.32, r + 0.04, cz)
    noisify(t, 0.004, 4.0, 2.0)
    P.add(t, CONC, sharp=40)
    P.add(cube(2.32, 0.44, 0.08, bevel=0.015), CONC, loc=(0, 0.0, 1.1), sharp=50)
    pipe = lathe([(r + 0.04, 0.0), (r + 0.04, 1.4), (r, 1.4), (r, 0.0)], 24, closed=True)
    P.add(pipe, CONC, loc=(0, 0.16, cz), rot=(-90, 0, 0), sharp=50)
    P.add(cyl(r + 0.01, 0.01, 24), SHADOW, loc=(0, 1.2, cz), rot=(-90, 0, 0))
    P.add(cube(0.28, 1.0, 0.03), "Micro_Water", loc=(0, 0.6, cz - r + 0.005))
    for sgn in (-1, 1):
        wing = cube(1.2, 0.25, 1.0, bevel=0.012)
        for v in wing.verts:
            f = clamp01(v.co.x / 1.2 + 0.5)
            v.co.z *= (1.0 - 0.62 * f) if sgn > 0 else (1.0 - 0.62 * (1 - f))
        P.add(wing, CONC, loc=(sgn * 1.59, -0.50, 0), rot=(0, 0, -sgn * 35), sharp=40)
    P.add(cube(1.8, 0.9, 0.06, bevel=0.01), CONC, loc=(0, -0.60, 0), sharp=50)
    for _ in range(6):
        P.add(lump(rng.uniform(0.08, 0.16), rng.uniform(0.07, 0.13), rng.uniform(0.05, 0.09), rng.random() * 9),
              STONE, loc=(rng.uniform(-0.8, 0.8), rng.uniform(-1.0, -0.75), 0.04), sharp=50, var=0.1)


def build_tyre_stack(P: Prop):
    rng = P.rng
    prof = [(0.29, 0.0), (0.312, 0.012), (0.322, 0.05), (0.325, 0.10), (0.322, 0.15), (0.312, 0.188),
            (0.29, 0.20), (0.235, 0.195), (0.212, 0.175), (0.212, 0.025), (0.235, 0.005)]
    z = 0.0
    for k in range(4):
        t = lathe(prof, 20, closed=True)
        noisify(t, 0.003, 6.0, k)
        tilt = (rng.uniform(-2, 2), rng.uniform(-2, 2), rng.uniform(0, 360)) if k < 3 else (6, -3, 10)
        P.add(t, "Micro_Rubber", loc=(rng.uniform(-0.03, 0.03), rng.uniform(-0.03, 0.03), z + (0.012 if k == 3 else 0)),
              rot=tilt, sharp=55, var=0.06)
        z += 0.198


# =============================================================================================
# C. Landmark framing / rest-area set
# =============================================================================================
def build_bench(P: Prop):
    L = 1.8
    t12 = math.tan(radians(12))
    for sx in (-0.72, 0.72):
        P.add(cube(0.05, 0.05, 0.44, bevel=0.008), IRON, loc=(sx, -0.20, 0))
        P.add(cube(0.05, 0.05, 0.88, bevel=0.008), IRON, loc=(sx, 0.17, 0), rot=(-12, 0, 0))
        P.add(cube(0.05, 0.46, 0.045, bevel=0.008), IRON, loc=(sx, -0.02, 0.395))
        P.add(cube(0.09, 0.09, 0.012, bevel=0.003), IRON, loc=(sx, -0.20, 0))
        P.add(cube(0.09, 0.09, 0.012, bevel=0.003), IRON, loc=(sx, 0.17, 0))
    for y in (-0.19, -0.065, 0.06):
        P.add(cube(L, 0.11, 0.035, bevel=0.007), TIMBER, loc=(0, y, 0.44), var=0.08)
        for sx in (-0.72, 0.72):
            P.add(cyl(0.009, 0.004, 6), IRON, loc=(sx, y, 0.475))
    for z in (0.60, 0.75):
        y = 0.17 + z * t12 - 0.04
        P.add(cube(L, 0.03, 0.10, bevel=0.007), TIMBER, loc=(0, y, z - 0.05), rot=(-12, 0, 0), var=0.08)


def build_picnic_table(P: Prop):
    for k in range(5):
        P.add(cube(1.8, 0.135, 0.04, bevel=0.007), TIMBER, loc=(0, -0.30 + k * 0.15, 0.72), var=0.08)
    for sgn in (-1, 1):
        for y in (0.58, 0.71):
            P.add(cube(1.8, 0.12, 0.04, bevel=0.007), TIMBER, loc=(0, sgn * y, 0.43), var=0.08)
    for sx in (-0.65, 0.65):
        for sgn in (-1, 1):
            P.add(cube(0.045, 0.11, 0.81, bevel=0.006), TIMBER, loc=(sx, sgn * 0.62, 0), rot=(sgn * 30, 0, 0))
        P.add(cube(0.05, 0.70, 0.06, bevel=0.006), TIMBER, loc=(sx, 0, 0.66))
        P.add(cube(0.05, 1.62, 0.07, bevel=0.006), TIMBER, loc=(sx, 0, 0.36))
        for sgn in (-1, 1):
            for z in (0.39, 0.69):
                P.add(xf(cyl(0.012, 0.008, 6), mat=align_z((1, 0, 0))), IRON,
                      loc=(sx + 0.028, sgn * (0.42 if z < 0.5 else 0.25), z))
    for sx in (-1, 1):
        P.add(cube(0.04, 0.06, 0.62, bevel=0.005), TIMBER, loc=(sx * 0.62, 0, 0.40), rot=(0, -sx * 62, 0))


def build_viewing_binoculars(P: Prop):
    PG = "Micro_PaintGreen"
    P.add(cube(0.6, 0.6, 0.10, bevel=0.015), CONC, sharp=50)
    P.add(lathe([(0.22, 0.10), (0.22, 0.13), (0.16, 0.15), (0.10, 0.19)], 16), PG, sharp=50)
    P.add(lathe([(0.075, 0.19), (0.07, 0.95), (0.085, 0.97), (0.085, 1.02), (0.06, 1.04)], 16), PG, sharp=55)
    P.add(cube(0.16, 0.12, 0.20, bevel=0.012), PG, loc=(0, -0.10, 0.70))
    P.add(cube(0.09, 0.006, 0.07), "Micro_Chrome", loc=(0, -0.162, 0.80))
    P.add(cube(0.04, 0.004, 0.007), SHADOW, loc=(0, -0.166, 0.83))
    P.add(cube(0.36, 0.06, 0.04, bevel=0.006), PG, loc=(0, 0, 1.03))
    for sx in (-1, 1):
        P.add(cube(0.035, 0.06, 0.18, bevel=0.006), PG, loc=(sx * 0.17, 0, 1.03))
    pivot = Vector((0, 0, 1.13))
    head = Matrix.Translation(pivot) @ Euler((radians(6), 0, 0)).to_matrix().to_4x4()

    def hp(t, mat, sharp=45):
        P.add(t, mat, mat4=head, sharp=sharp)

    hp(cube(0.30, 0.20, 0.18, bevel=0.035, seg=2, base=False), PG)
    for sx in (-1, 1):
        hp(xf(lathe([(0.06, 0.0), (0.06, 0.16), (0.068, 0.17), (0.068, 0.21), (0.058, 0.215)], 16),
              loc=(sx * 0.075, 0.03, 0.03), rot=(-90, 0, 0)), PG, sharp=55)
        hp(xf(cyl(0.056, 0.004, 16), loc=(sx * 0.075, 0.244, 0.03), rot=(-90, 0, 0)), "Micro_Glass")
        hp(xf(lathe([(0.03, 0.0), (0.034, 0.04), (0.03, 0.045)], 12), loc=(sx * 0.065, -0.14, 0.04),
              rot=(90, 0, 0)), "Micro_Rubber", sharp=55)
        hp(rod((sx * 0.15, 0.0, -0.02), (sx * 0.27, -0.04, -0.03), 0.012, 8), IRON, sharp=60)
        hp(rod((sx * 0.21, -0.025, -0.027), (sx * 0.29, -0.045, -0.03), 0.018, 8), "Micro_Rubber", sharp=60)
    hp(xf(cube(0.27, 0.06, 0.08, bevel=0.02, base=False), loc=(0, -0.12, 0.035)), "Micro_Rubber", sharp=45)
    hp(xf(cube(0.32, 0.15, 0.012, bevel=0.004), loc=(0, 0.02, 0.09)), PG)


def build_route_map_board(P: Prop):
    for sx in (-0.98, 0.98):
        P.add(cube(0.10, 0.10, 2.15, bevel=0.012), TIMBER, loc=(sx, 0, 0))
        P.add(cube(0.09, 0.34, 0.08, bevel=0.01), TIMBER, loc=(sx, 0, 2.06))
    P.add(cube(1.86, 0.04, 1.15, bevel=0.006), TIMBER, loc=(0, 0.01, 0.80), var=0.03)
    for z in (0.76, 1.95):
        P.add(cube(2.06, 0.07, 0.07, bevel=0.01), TIMBER, loc=(0, -0.005, z))
    P.add(flat_panel(rect(1.76, 1.07), y=-0.0105), SIGN, loc=(0, 0, 0.84), sharp=None, var=0.0)
    for sgn in (-1, 1):
        P.add(cube(2.24, 0.36, 0.025, base=False), TIMBER, loc=(0, sgn * 0.155, 2.15),
              rot=(-sgn * 28, 0, 0), sharp=40)
    P.add(cube(2.26, 0.06, 0.05, bevel=0.01), TIMBER, loc=(0, 0, 2.205))
    P.add(cube(1.9, 0.12, 0.03, bevel=0.006), TIMBER, loc=(0, -0.05, 0.74))


def build_rope_barrier(P: Prop):
    rng = P.rng
    tops = []
    for x in (-1.5, 0.0, 1.5):
        post = lathe([(0.065, 0.0), (0.06, 0.70), (0.068, 0.71), (0.068, 0.74), (0.05, 0.76), (0.055, 0.79),
                      (0.035, 0.83), (0.0, 0.845)], 10)
        noisify(post, 0.003, 6.0, x)
        P.add(post, TIMBER, loc=(x, 0, 0), rot=(0, 0, rng.uniform(0, 36)), sharp=55)
        P.add(rod((x, -0.06, 0.66), (x, -0.09, 0.66), 0.012, 6), IRON, sharp=70)
        tops.append(Vector((x, -0.09, 0.66)))
    for a, b in zip(tops, tops[1:]):
        c = sag_line(a, b, 0.13, 26)
        T, N, B = frames(c)
        for k in range(2):
            pts = [c[i] + 0.006 * (cos(2 * pi * k / 2 + i * 1.6) * N[i] + sin(2 * pi * k / 2 + i * 1.6) * B[i])
                   for i in range(len(c))]
            P.add(tube(pts, 0.009, 6), ROPE, sharp=80)


def build_bunting_line(P: Prop):
    rng = P.rng
    line = sag_line((-2.0, 0, 0), (2.0, 0, 0), 0.32, 33)
    P.add(tube(line, 0.004, 4), "Micro_Cord", sharp=80)
    fabrics = ["Micro_FabricRed", "Micro_FabricCream", "Micro_FabricBlue"]
    n = 14
    for k in range(n):
        x = -1.82 + 3.64 * k / (n - 1)
        u = (x + 2.0) / 4.0
        z = -0.32 * 4 * u * (1 - u)
        w, h = 0.10, 0.27
        t = bmesh.new()
        TL, TR = t.verts.new((-w, 0, 0)), t.verts.new((w, 0, 0))
        ML, MR = t.verts.new((-w / 2, 0.012, -h / 2)), t.verts.new((w / 2, 0.012, -h / 2))
        tip = t.verts.new((0, 0.028, -h))
        t.faces.new((TL, ML, MR, TR))
        t.faces.new((ML, tip, MR))
        slope = math.degrees(math.atan(-0.32 * 4 * (1 - 2 * u) / 4.0))
        P.add(t, fabrics[k % 3], loc=(x, 0, z - 0.003), rot=(rng.uniform(-6, 6), -slope, rng.uniform(-14, 14)),
              sharp=None, var=0.04)


def build_firewood_pile(P: Prop):
    rng = P.rng
    mats = ["Micro_Bark", "Micro_EndGrain", "Micro_SplitWood"]
    for y in (-0.13, 0.13):
        P.add(cube(1.70, 0.07, 0.06, bevel=0.01), WTIMBER, loc=(0, y, 0))
    for x in (-0.84, 0.84):
        stake = lathe([(0.04, 0.0), (0.038, 0.98), (0.0, 1.02)], 7)
        noisify(stake, 0.004, 5.0, x)
        P.add(stake, "Micro_Bark", loc=(x, 0.0, 0.0), sharp=60)

    def log_section(kind, r):
        if kind == "quarter":
            arc = [(r * cos(a), r * sin(a)) for a in (radians(d) for d in (0, 30, 60, 90))]
            poly = [(0.0, 0.0)] + arc
            sides = [2] + [0] * 3 + [2]
        elif kind == "half":
            arc = [(r * cos(a), r * sin(a)) for a in (radians(d) for d in range(0, 181, 30))]
            poly = arc
            sides = [0] * 6 + [2]
        else:
            poly = [(r * cos(2 * pi * j / 7), r * sin(2 * pi * j / 7)) for j in range(7)]
            sides = [0] * 7
        cx = sum(p[0] for p in poly) / len(poly)
        cz = sum(p[1] for p in poly) / len(poly)
        return [(p[0] - cx, p[1] - cz) for p in poly], sides

    rows = 6
    for r_i in range(rows):
        count = 11 - max(0, r_i - 3) * 2
        z = 0.06 + 0.075 + r_i * 0.118
        for k in range(count):
            x = (k - (count - 1) / 2) * 0.142 + rng.uniform(-0.012, 0.012)
            kind = rng.choice(["quarter", "quarter", "half", "round"])
            poly, sides = log_section(kind, rng.uniform(0.07, 0.085))
            t = prism(poly, rng.uniform(0.38, 0.45), cap_idx=1, side_idx=sides)
            P.add(t, mats, loc=(x, rng.uniform(-0.03, 0.03), z), rot=(0, rng.uniform(0, 360), rng.uniform(-3, 3)),
                  sharp=40, var=0.10)


def build_lantern_string(P: Prop):
    line = sag_line((-1.5, 0, 0), (1.5, 0, 0), 0.30, 31)
    P.add(tube(line, 0.005, 4), "Micro_PlasticBlack", sharp=80)
    for x in (-0.75, 0.0, 0.75):
        u = (x + 1.5) / 3.0
        z = -0.30 * 4 * u * (1 - u)
        P.add(rod((x, 0, z), (x, 0, z - 0.09), 0.003, 4), "Micro_PlasticBlack", sharp=80)
        P.add(lathe([(0.016, -0.14), (0.016, -0.10), (0.012, -0.09)], 10), IRON, loc=(x, 0, z), sharp=60)
        P.add(lathe([(0.075, -0.155), (0.073, -0.15), (0.03, -0.115), (0.018, -0.105), (0.0, -0.103)], 14),
              "Micro_Rust", loc=(x, 0, z), sharp=60)
        P.add(lathe([(0.0, -0.235), (0.012, -0.232), (0.03, -0.215), (0.034, -0.19), (0.022, -0.16),
                     (0.014, -0.14)], 12), "Micro_BulbWarm", loc=(x, 0, z), sharp=70)


# =============================================================================================
# D. Desert kit
# =============================================================================================
def build_signpost_cluster(P: Prop):
    rng = P.rng
    post = cube(0.11, 0.11, 2.8, bevel=0.012)
    noisify(post, 0.005, 2.0, 4.0, floor_lock=True)
    P.add(post, WTIMBER, rot=(0, 0, 4), sharp=50)
    for (yaw, z, L) in ((8, 2.50, 0.95), (-55, 2.26, 0.85), (140, 2.02, 0.90), (205, 1.78, 0.80)):
        h, th = 0.18, 0.026
        poly = [(-0.10, -h / 2), (L - 0.14, -h / 2), (L, 0.0), (L - 0.14, h / 2), (-0.10, h / 2)]
        Rz = Matrix.Translation((0, 0, z)) @ Euler((radians(rng.uniform(-2, 2)), 0, radians(yaw))).to_matrix().to_4x4()
        P.add(xf(prism(poly, th), loc=(0, -0.07, 0)), WTIMBER, mat4=Rz, sharp=40, var=0.12)
        P.add(xf(flat_panel(poly, y=-th / 2 - 0.0008, facing=-1), loc=(0, -0.07, 0)), SIGN, mat4=Rz, sharp=None, var=0.0)
        P.add(xf(flat_panel(poly, y=th / 2 + 0.0008, facing=1), loc=(0, -0.07, 0)), SIGN, mat4=Rz, sharp=None, var=0.0)
        P.add(xf(cyl(0.008, 0.004, 6), mat=align_z((0, -1, 0)), loc=(0.0, -0.07 - th / 2 - 0.001, 0.0)), IRON,
              mat4=Rz)
    for k in range(4):
        a = k * 1.7
        P.add(lump(rng.uniform(0.12, 0.2), rng.uniform(0.1, 0.16), rng.uniform(0.08, 0.14), rng.random() * 9),
              "Micro_Stone", loc=(0.2 * cos(a), 0.2 * sin(a), 0), sharp=50, var=0.1, tint=(1.25, 1.0, 0.78))


def build_cow_skull(P: Prop):
    B_, H_ = "Micro_Bone", "Micro_Horn"
    cr = bmesh.new()
    bmesh.ops.create_icosphere(cr, subdivisions=2, radius=1.0)
    for v in cr.verts:
        v.co = Vector((v.co.x * 0.12, v.co.y * 0.11, v.co.z * 0.095))
    noisify(cr, 0.008, 12.0, 1.0)
    P.add(cr, B_, loc=(0, 0.08, 0.10), sharp=70)
    brow = lump(0.125, 0.055, 0.04, 2.0)
    P.add(brow, B_, loc=(0, 0.015, 0.115), sharp=70)
    snout = lathe([(0.075, 0.0), (0.07, 0.10), (0.056, 0.20), (0.046, 0.26), (0.03, 0.285), (0.0, 0.29)], 10)
    noisify(snout, 0.005, 14.0, 3.0)
    P.add(snout, B_, loc=(0, 0.02, 0.085), rot=(90, 0, 0), scale=(1.1, 0.78, 1.0), sharp=70)
    for sx in (-1, 1):
        eye = lump(0.034, 0.03, 0.03, 4.0 + sx, sub=1)
        P.add(eye, SHADOW, loc=(sx * 0.085, 0.0, 0.105), sharp=80)
        P.add(lump(0.012, 0.02, 0.014, 6.0 + sx), SHADOW, loc=(sx * 0.018, -0.255, 0.085), sharp=80)
        p0 = Vector((sx * 0.065, 0.09, 0.12))
        p1 = Vector((sx * 0.29, 0.08, 0.165))
        p2 = Vector((sx * 0.34, -0.06, 0.33))
        pts = [(1 - u) ** 2 * p0 + 2 * (1 - u) * u * p1 + u * u * p2 for u in (i / 13 for i in range(14))]
        rad = [0.038 * (1 - i / 13) ** 0.9 + 0.003 for i in range(14)]
        P.add(tube(pts, rad, 8), H_, sharp=80)


def build_fence_post_wire(P: Prop):
    rng = P.rng
    post = lathe([(0.065, 0.0), (0.06, 0.9), (0.055, 1.22), (0.045, 1.25), (0.0, 1.26)], 7)
    noisify(post, 0.012, 4.0, 5.0)
    P.add(post, WTIMBER, rot=(2.0, 1.5, rng.uniform(0, 50)), sharp=60, var=0.1)
    for z in (0.62, 1.02):
        wire = sag_line((0.0, -0.07, z), (2.0, -0.07, z), 0.025, 25)
        P.add(tube(wire, 0.0028, 4), RUST, sharp=80)
        P.add(cube(0.012, 0.02, 0.025), IRON, loc=(0.0, -0.062, z - 0.012))
        x = 0.25
        while x < 1.9:
            u = x / 2.0
            zz = z - 0.025 * 4 * u * (1 - u)
            P.add(rod((x - 0.008, -0.07 - 0.012, zz - 0.012), (x + 0.008, -0.07 + 0.012, zz + 0.012), 0.0015, 3), RUST,
                  sharp=80)
            P.add(rod((x - 0.008, -0.07 + 0.012, zz - 0.012), (x + 0.008, -0.07 - 0.012, zz + 0.012), 0.0015, 3), RUST,
                  sharp=80)
            x += 0.3


def build_oil_drum(P: Prop):
    prof = [(0.27, 0.0), (0.286, 0.01), (0.286, 0.03), (0.28, 0.035), (0.28, 0.28), (0.29, 0.29), (0.29, 0.31),
            (0.28, 0.32), (0.28, 0.56), (0.29, 0.57), (0.29, 0.59), (0.28, 0.60), (0.28, 0.845), (0.286, 0.85),
            (0.286, 0.875), (0.275, 0.88), (0.265, 0.875), (0.262, 0.862)]
    t = lathe(prof, 24)
    noisify(t, 0.005, 5.0, 2.0)
    P.add(t, "Micro_DrumPaint", sharp=50, var=0.06)
    P.add(cyl(0.03, 0.012, 10), RUST, loc=(0.15, 0.0, 0.862), sharp=50)
    P.add(cyl(0.02, 0.012, 8), RUST, loc=(-0.17, 0.06, 0.862), sharp=50)
    P.add(lathe([(0.2626, 0.8622), (0.2626, 0.8635)], 24), RUST, sharp=50)


def build_tumbleweed(P: Prop):
    rng = P.rng
    c = Vector((0, 0, 0.30))
    for k in range(46):
        axis = Vector((rng.gauss(0, 1), rng.gauss(0, 1), rng.gauss(0, 1))).normalized()
        ref = Vector((1, 0, 0)) if abs(axis.x) < 0.9 else Vector((0, 1, 0))
        e1 = axis.cross(ref).normalized()
        e2 = axis.cross(e1)
        R = 0.32 * rng.uniform(0.55, 1.0)
        a0 = rng.uniform(0, 2 * pi)
        span = radians(rng.uniform(60, 160))
        pts = []
        for i in range(7):
            a = a0 + span * i / 6
            p = c + R * (cos(a) * e1 + sin(a) * e2)
            p.z = c.z + (p.z - c.z) * 0.85
            pts.append(p)
        P.add(tube(pts, [0.0055 - 0.0025 * i / 6 for i in range(7)], 3), "Micro_DryBrush", sharp=80, var=0.12)


# =============================================================================================
# Registry
# =============================================================================================
REGISTRY = [
    # group, short name, builder, hang, tile period, description, placement suggestion
    ("A", "ShrineSteps", build_shrine_steps, False, None,
     "5 worn granite steps (2.4 m wide, 0.16 m rise) split into irregular slabs, sloped side stones, end posts, moss.",
     "Torii approach: stairs ascend +Y; put the torii 1-2 m behind the top landing; bottom edge 0.2 m into terrain."),
    ("A", "StoneLantern", build_stone_lantern, False, None,
     "Original hexagonal stone lantern ~1.8 m with glowing paper chamber, moon cut-outs, curled roof corners, moss.",
     "Flank the approach every 6-8 m in mirrored pairs, 1.6-2 m off the path centre; emissive works at dusk."),
    ("A", "StoneLanternPair", build_stone_lantern_pair, False, None,
     "Two slightly different stone lanterns 3.4 m apart (pre-placed pair for quick dressing).",
     "Drop centred on the path in front of the torii or the steps."),
    ("A", "Shimenawa", build_shimenawa, True, None,
     "3 m three-strand twisted straw rope thickening to the centre, three straw tassels, four zigzag paper streamers.",
     "Hang between torii pillars just under the lower beam (attach points at z=0, x=+-1.5); scale X to pillar gap."),
    ("A", "OfferingBox", build_offering_box, False, None,
     "1 m ribbed wooden offering box with diamond coin slats, framed panels and iron corner straps.",
     "In front of the small shrine building / at the top of the steps, front facing the approach."),
    ("A", "EmaRack", build_ema_rack, False, None,
     "1.9 m wooden ema rack with copper-green gable roof on stone footings, ~18 hanging pentagonal plaques on red cords.",
     "Beside the shrine or under trees near the lanterns, parallel to the path."),
    ("A", "Chozuya", build_chozuya, False, None,
     "Rough-hewn stone water basin on a plinth with water surface, bamboo feed pipe on a stone post, ladle rack and two ladles.",
     "Left side of the approach before the steps, 2-3 m off the path."),
    ("A", "ShrineSign", build_shrine_sign, False, None,
     "Wooden shrine notice board on two posts with copper roof cap; blank UV 0..1 sign face (Micro_SignBlank).",
     "Next to the torii foot or the road entrance; apply an original text texture to Micro_SignBlank."),
    ("B", "Delineator", build_delineator, False, None,
     "1.09 m white round delineator post with black band and orange domed reflector facing -Y.",
     "Every 40-60 m on straights, every 8-15 m around hairpins, 0.5 m outside the edge line; reflector faces traffic."),
    ("B", "KmMarker", build_km_marker, False, None,
     "0.83 m concrete kilometre post with hip cap and blank front panel (UV 0..1) for numbers.",
     "Every 200-500 m on the road shoulder, front panel facing traffic; number texture applied later."),
    ("B", "TimberRetainingWall", build_timber_retaining_wall, False, 4.0,
     "4 m weathered horizontal-plank retaining wall with round posts, bolts and cap rail; tiles every 4 m along X.",
     "Inside of hairpins and cut slopes; face -Y toward the road, earth behind +Y; chain segments end to end."),
    ("B", "DryStoneWall", build_drystone_wall, False, 4.0,
     "4 m battered dry-stone wall (0.62 m base, ~1.05 m with coping) of irregular coursed blocks with edge-set coping.",
     "Field boundaries, outer verge of mountain roads, shrine grounds; tile along X, vary yaw/scale per segment."),
    ("B", "DrainGrate", build_drain_grate, False, None,
     "1.0 x 0.5 m concrete-framed iron storm drain grate with dark pit.",
     "Sink 0.10 m so the frame is flush with the road edge; every 30-50 m along kerbs / hairpin apexes."),
    ("B", "CulvertHead", build_culvert_head, False, None,
     "2.2 m concrete culvert headwall with bored pipe, coping, flared wing walls, apron, trickle of water and riprap.",
     "Where the road crosses a gully: bury the back (+Y) into the embankment, apron facing the ditch."),
    ("B", "TyreStack", build_tyre_stack, False, None,
     "Stack of four worn tyres (0.65 m dia) with the top one askew.",
     "Hairpin run-off areas, marshal posts, garages; cluster 2-4 stacks."),
    ("C", "Bench", build_bench, False, None,
     "1.8 m slatted timber bench on cast-iron frames with bolt heads.",
     "Viewpoints and rest areas, back to the road, facing the vista (+Y side open)."),
    ("C", "PicnicTable", build_picnic_table, False, None,
     "1.8 m picnic table with attached benches, A-frame legs and braces.",
     "Rest-area lawns, lake shore, near the touge stop."),
    ("C", "ViewingBinoculars", build_viewing_binoculars, False, None,
     "Coin-operated viewing binoculars on a green pedestal and concrete pad; objectives look +Y.",
     "Edge of viewpoints / observation decks, aimed at the landmark vista."),
    ("C", "RouteMapBoard", build_route_map_board, False, None,
     "2.2 m roofed wooden route-map board on posts with ledge; blank UV 0..1 map face.",
     "Rest-area entrances and trailheads; apply an original route map to Micro_SignBlank."),
    ("C", "RopeBarrier", build_rope_barrier, False, 3.0,
     "3 m low rope-and-post barrier, three turned posts with twin-strand sagging rope.",
     "Edge of viewpoints and shrine paths; chain by overlapping end posts (3 m period)."),
    ("C", "BuntingLine", build_bunting_line, True, None,
     "4 m sagging cord with 14 triangular double-sided pennants in red / cream / blue.",
     "Between lamp posts / trees at rest areas and the start area; attach points at z=0, x=+-2."),
    ("C", "FirewoodPile", build_firewood_pile, False, None,
     "1.7 m stacked split firewood (bark / split face / end grain slots) on rails between stakes.",
     "Against the forest lodge, cabins and rest huts."),
    ("C", "LanternString", build_lantern_string, True, None,
     "3 m sagging wire with three tin-shaded warm emissive bulbs.",
     "Under eaves and between posts at the touge stop / rest areas; attach points at z=0, x=+-1.5."),
    ("D", "SignpostCluster", build_signpost_cluster, False, None,
     "2.8 m weathered post with four arrow boards at different headings; blank UV 0..1 faces both sides; rock pile.",
     "Desert junctions and motel / gas station forecourts."),
    ("D", "CowSkull", build_cow_skull, False, None,
     "Stylised bleached cow skull with curved horns, lying on the ground.",
     "Desert verges, fence posts and the windpump area (sparingly, 1 per km)."),
    ("D", "FencePostWire", build_fence_post_wire, False, 2.0,
     "Weathered fence post with two rusty barbed-wire strands to the next post (2 m period).",
     "Desert ranch fences along the road, 6-15 m off the shoulder; tile along X."),
    ("D", "OilDrum", build_oil_drum, False, None,
     "200 L steel drum (0.58 m dia, 0.88 m) with rolling hoops, chimes, bungs, dented red paint.",
     "Gas station, windpump, motel yards; cluster with tyre stacks."),
    ("D", "Tumbleweed", build_tumbleweed, False, None,
     "0.6 m tumbleweed made of tangled tapering twig arcs.",
     "Scatter in desert ditches and against fences; good candidate for a rolling physics prop."),
]


# =============================================================================================
# Export, manifest, preview rendering
# =============================================================================================
def export_glb(obj):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    kw = dict(filepath=str(OUT_DIR / (obj.name + ".glb")), use_selection=True, export_format="GLB",
              export_image_format="NONE", export_yup=True, export_apply=True,
              export_vertex_color="ACTIVE")
    try:
        bpy.ops.export_scene.gltf(**kw)
    except TypeError:
        kw.pop("export_vertex_color")
        bpy.ops.export_scene.gltf(**kw)


def obj_bounds(obj):
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    return (min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))


def setup_render(scene, res):
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.render.resolution_x, scene.render.resolution_y = res
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = False
    sh = scene.display.shading
    sh.light = 'STUDIO'
    sh.color_type = 'MATERIAL'
    sh.show_cavity = True
    sh.cavity_type = 'BOTH'
    sh.show_shadows = True
    sh.shadow_intensity = 0.42
    sh.show_specular_highlight = True
    scene.display.light_direction = (0.45, -0.55, 0.7)
    scene.display.render_aa = '16'
    try:
        scene.view_settings.view_transform = 'Standard'
        scene.view_settings.exposure = 1.05
    except Exception:
        pass
    if scene.world is None:
        scene.world = bpy.data.worlds.new("PreviewWorld")
    scene.world.color = (0.72, 0.78, 0.84)


def fit_camera(cam, corners, aspect, dirv=(-0.55, -1.0, 0.62), margin=1.10):
    d = Vector(dirv).normalized()
    center = sum(corners, Vector()) / len(corners)
    cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
    R = cam.rotation_euler.to_matrix()
    right, up = R.col[0], R.col[1]
    xs = [(c - center).dot(right) for c in corners]
    ys = [(c - center).dot(up) for c in corners]
    w, h = max(xs) - min(xs), max(ys) - min(ys)
    cam.location = center + d * 60 + right * (max(xs) + min(xs)) / 2 + up * (max(ys) + min(ys)) / 2
    cam.data.ortho_scale = max(w, h * aspect) * margin if aspect >= 1 else max(h, w / aspect) * margin


def bbox_corners(obj):
    return [obj.matrix_world @ Vector(c) for c in obj.bound_box]


def render_previews(objs, thumbs=True):
    scene = bpy.context.scene
    QA_DIR.mkdir(parents=True, exist_ok=True)
    THUMB_DIR.mkdir(parents=True, exist_ok=True)
    # Workbench shows diffuse_color without a view transform: use display-referred colours
    # (viewport only; glTF export reads the Principled BSDF values).
    for m in bpy.data.materials:
        d = MATS.get(m.name)
        if d:
            c = d.get("e") or d["c"] if d.get("es", 0) > 1 else d["c"]
            m.diffuse_color = (*(min(1.0, x ** (1 / 2.2)) for x in c), 1.0)
    cam_data = bpy.data.cameras.new("PreviewCam")
    cam_data.type = 'ORTHO'
    cam_data.clip_end = 500
    cam = bpy.data.objects.new("PreviewCam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    gmesh = bpy.data.meshes.new("PreviewGround")
    gmesh.from_pydata([(-60, -60, 0), (60, -60, 0), (60, 60, 0), (-60, 60, 0)], [], [(0, 1, 2, 3)])
    gmat = bpy.data.materials.new("PreviewGround")
    gmat.diffuse_color = (0.58, 0.60, 0.56, 1.0)
    gmesh.materials.append(gmat)
    ground = bpy.data.objects.new("PreviewGround", gmesh)
    scene.collection.objects.link(ground)
    lmat = bpy.data.materials.new("PreviewLabel")
    lmat.diffuse_color = (0.02, 0.02, 0.02, 1.0)
    # per-prop thumbnails
    if thumbs:
        setup_render(scene, (512, 512))
        for o in objs:
            for p in objs:
                p.hide_render = p is not o
            (lo, hi) = obj_bounds(o)
            lift = (-lo[2] + 0.25) if o.get("hang") else 0.0
            o.location = (0, 0, lift)
            bpy.context.view_layer.update()
            ground.location = (0, 0, 0)
            fit_camera(cam, bbox_corners(o), 1.0, margin=1.15)
            scene.render.filepath = str(THUMB_DIR / (o.name + ".png"))
            bpy.ops.render.render(write_still=True)
            print(f"MICRO THUMB {o.name}")
        for p in objs:
            p.hide_render = False
    # group sheets
    groups = {}
    for o in objs:
        groups.setdefault(o["group"], []).append(o)
    titles = {"A": "shrine", "B": "roadside", "C": "restarea", "D": "desert"}
    setup_render(scene, (2000, 1150))
    for g, members in groups.items():
        for p in objs:
            p.hide_render = p not in members
        cols = len(members) if len(members) <= 5 else math.ceil(len(members) / 2)
        labels = []
        x_cursor, row, row_y, row_depth, row_height = 0.0, 0, 0.0, 0.0, 0.0
        placed = []
        for i, o in enumerate(members):
            if i and i % cols == 0:
                row += 1
                row_y += row_depth + row_height * 0.85 + 1.4
                x_cursor, row_depth, row_height = 0.0, 0.0, 0.0
            (lo, hi) = obj_bounds(o)
            w, dpt, hgt = hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]
            lift = (-lo[2] + 0.35) if o.get("hang") else 0.0
            o.location = (x_cursor - lo[0], row_y - lo[1], lift)
            placed.append((o, row))
            cu = bpy.data.curves.new(o.name + "_lbl", 'FONT')
            cu.body = o.name.replace("SM_Micro_", "")
            cu.size = 0.20
            cu.align_x = 'CENTER'
            lbl = bpy.data.objects.new(o.name + "_lbl", cu)
            lbl.data.materials.append(lmat)
            lbl.location = (x_cursor + w / 2, row_y - 0.45, 0.005)
            scene.collection.objects.link(lbl)
            labels.append(lbl)
            x_cursor += max(w, 1.0) + 0.95
            row_depth = max(row_depth, dpt)
            row_height = max(row_height, hgt + lift)
        # centre each row
        bpy.context.view_layer.update()
        corners = []
        for o, _ in placed:
            corners += bbox_corners(o)
        for lbl in labels:
            corners += bbox_corners(lbl)
        fit_camera(cam, corners, 2000 / 1150, margin=1.06)
        scene.render.filepath = str(QA_DIR / f"sheet_{g}_{titles.get(g, g)}.png")
        bpy.ops.render.render(write_still=True)
        print(f"MICRO SHEET {g} -> {scene.render.filepath}")
        for lbl in labels:
            bpy.data.objects.remove(lbl, do_unlink=True)
    for p in objs:
        p.hide_render = False
    bpy.data.objects.remove(ground, do_unlink=True)
    bpy.data.objects.remove(cam, do_unlink=True)


def write_manifest(entries):
    path = OUT_DIR / "manifest.json"
    data = {"kit": "ApexInfinite original micro-props", "props": {}}
    if path.exists():
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except Exception:
            pass
    data.update({
        "kit": "ApexInfinite original micro-props",
        "generator": "Unreal/ApexInfinite/SourceArt/Blender/build_microprops.py",
        "units": "metres",
        "axes": "Blender +Z up, +Y forward (into scene), front/readable side faces -Y; GLB exported Y-up (glTF standard)",
        "pivot": "bottom_center (footprint centre at z=0) unless entry pivot == hang_top (attach points at z=0)",
        "vertex_color": "COLOR_0 rgb = weathering/grime multiplier, a = up-facing mask (snow/moss/dust)",
        "uv": "UVMap: world-scale box projection (1 UV = material tile metres, random offset per part); "
              "ropes/tubes u-around v-along; Micro_SignBlank faces 0..1",
        "license": "Original procedural geometry authored for ApexInfinite; no third-party meshes or textures",
        "materials": {k: {"base_color_linear": v["c"], "roughness": v["r"], "metallic": v["m"],
                          "emission": v.get("e"), "emission_strength": v.get("es", 0.0),
                          "double_sided": bool(v.get("ds", False)), "tile_m": v.get("tile", 1.0)}
                      for k, v in MATS.items()},
    })
    data.setdefault("props", {}).update(entries)
    data["props"] = dict(sorted(data["props"].items(), key=lambda kv: (kv[1]["group"], kv[0])))
    text = json.dumps(data, indent=2)
    path.write_text(text, encoding="utf-8")
    QA_DIR.mkdir(parents=True, exist_ok=True)
    (QA_DIR / "manifest.json").write_text(text, encoding="utf-8")


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    groups = set("ABCD")
    only = None
    if "--groups" in argv:
        groups = set(argv[argv.index("--groups") + 1].split(","))
    if "--only" in argv:
        only = set(argv[argv.index("--only") + 1].split(","))
    do_render = "--no-render" not in argv
    thumbs = "--no-thumbs" not in argv
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    objs, entries = [], {}
    for g, short, fn, hang, tile, desc, place in REGISTRY:
        if g not in groups or (only and short not in only):
            continue
        P = Prop(short, g, desc, place, hang=hang, tile=tile)
        fn(P)
        P.finalize()
        mats = list(P.mats)
        obj = P.to_object()
        obj["group"] = g
        obj["hang"] = hang
        export_glb(obj)
        lo, hi = obj_bounds(obj)
        tris = len(obj.data.polygons)
        entries[obj.name] = {
            "group": g,
            "file": f"Unreal/ApexInfinite/SourceArt/MicroProps/{obj.name}.glb",
            "preview": f"qa/opus-microprops/thumbs/{obj.name}.png",
            "description": desc,
            "placement": place,
            "pivot": "hang_top" if hang else "bottom_center",
            "tile_period_m": tile,
            "bounds_min": [round(c, 3) for c in lo],
            "bounds_max": [round(c, 3) for c in hi],
            "size_m": [round(hi[i] - lo[i], 3) for i in range(3)],
            "tris": tris,
            "verts": len(obj.data.vertices),
            "materials": mats,
        }
        print(f"MICRO EXPORT {obj.name} tris={tris} size={entries[obj.name]['size_m']} mats={len(mats)}")
        objs.append(obj)
    write_manifest(entries)
    for i, o in enumerate(objs):
        o.location = ((i % 6) * 6.0, (i // 6) * 6.0, 0.0)
    if do_render and objs:
        render_previews(objs, thumbs=thumbs)
        for i, o in enumerate(objs):
            o.location = ((i % 6) * 6.0, (i // 6) * 6.0, 0.0)
    if groups == set("ABCD") and not only:
        bpy.context.preferences.filepaths.save_version = 0
        bpy.ops.wm.save_as_mainfile(filepath=str(OUT_DIR / "MicroProps.blend"), compress=True)
    print("MICRO DONE", len(objs))


if __name__ == "__main__":
    main()
