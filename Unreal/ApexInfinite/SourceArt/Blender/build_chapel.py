"""Builds the detailed British-countryside Gothic parish church (SM_ApexChapel).

Run headless with Blender 5.2 LTS:
  D:\\blender\\blender.exe -b --factory-startup -P Unreal/ApexInfinite/SourceArt/Blender/build_chapel.py

Outputs:
  SourceArt/Chapel/SM_ApexChapel.glb  (imported by Content/Python/build_chapel_assets.py)
  SourceArt/Chapel/Chapel.blend       (editable source)

Orientation: local +X is the direction of travel (nave/chancel run east along
+X, tower sits at the west/approach end), local Y is the road-right vector and
local Z is up. Units are metres; UE imports at centimetres. The asset origin is
z=0 at the churchyard paving level; foundations extend below so the building
never floats on sloping terrain.
"""
from math import atan2, cos, pi, radians, sin, sqrt
from pathlib import Path
import random

import bpy

HERE = Path(__file__).resolve().parent
OUT_DIR = HERE.parent / "Chapel"
OUT_DIR.mkdir(parents=True, exist_ok=True)

MATERIALS = [
    "stone", "trim", "slate", "copper", "timber", "iron", "gold", "glass",
    "lantern", "gravel", "ivy", "shadow",
]
MID = {name: i for i, name in enumerate(MATERIALS)}
TILE = {
    "stone": 2.4, "trim": 1.6, "slate": 2.2, "copper": 1.1, "timber": 1.1,
    "iron": 0.8, "gold": 0.6, "glass": 0.62, "lantern": 0.5, "gravel": 1.6,
    "ivy": 1.0, "shadow": 2.0,
}


class Builder:
    def __init__(self):
        self.verts = []
        self.faces = []
        self.uvs = []
        self.mats = []
        self.smooth = []
        self.tri_count = 0

    def _add(self, pts, uvs, mat, smooth=False):
        base = len(self.verts)
        self.verts.extend(tuple(p) for p in pts)
        self.faces.append(tuple(range(base, base + len(pts))))
        self.uvs.append(tuple(uvs))
        self.mats.append(MID[mat])
        self.smooth.append(smooth)
        self.tri_count += len(pts) - 2

    @staticmethod
    def _newell(pts):
        nx = ny = nz = 0.0
        n = len(pts)
        for i in range(n):
            x0, y0, z0 = pts[i]
            x1, y1, z1 = pts[(i + 1) % n]
            nx += (y0 - y1) * (z0 + z1)
            ny += (z0 - z1) * (x0 + x1)
            nz += (x0 - x1) * (y0 + y1)
        return nx, ny, nz

    @staticmethod
    def _planar_uv(p, n, tile):
        ax, ay, az = abs(n[0]), abs(n[1]), abs(n[2])
        if az >= ax and az >= ay:
            return (p[0] / tile, p[1] / tile)
        if ax >= ay:
            return (p[1] / tile, p[2] / tile)
        return (p[0] / tile, p[2] / tile)

    def poly(self, pts, mat, tile=None, uvs=None, outward=None, smooth=False):
        """Add a planar polygon. An outward hint keeps winding consistent."""
        pts = [tuple(float(c) for c in p) for p in pts]
        n = self._newell(pts)
        if outward is not None:
            if n[0] * outward[0] + n[1] * outward[1] + n[2] * outward[2] < 0.0:
                pts.reverse()
                if uvs is not None:
                    uvs = list(uvs)[::-1]
                n = (-n[0], -n[1], -n[2])
        if tile is None:
            tile = TILE[mat]
        if uvs is None:
            uvs = [self._planar_uv(p, n, tile) for p in pts]
        self._add(pts, uvs, mat, smooth)

    def quad(self, a, b, c, d, mat, tile=None, uvs=None, outward=None, smooth=False):
        self.poly([a, b, c, d], mat, tile, uvs, outward, smooth)

    def tri(self, a, b, c, mat, tile=None, uvs=None, outward=None, smooth=False):
        self.poly([a, b, c], mat, tile, uvs, outward, smooth)

    def fan(self, pts, mat, uvs=None, outward=None, tile=None):
        """Convex polygon as a triangle fan around its centroid."""
        n = len(pts)
        cx = sum(p[0] for p in pts) / n
        cy = sum(p[1] for p in pts) / n
        cz = sum(p[2] for p in pts) / n
        # Ensure the outline is oriented towards the hint.
        nn = self._newell(pts)
        order = list(range(n))
        if outward is not None and (nn[0] * outward[0] + nn[1] * outward[1] + nn[2] * outward[2] < 0.0):
            order.reverse()
        uvs_ok = uvs is not None
        for i in range(n):
            a = pts[order[i]]
            b = pts[order[(i + 1) % n]]
            if uvs_ok:
                ua = uvs[order[i]]
                ub = uvs[order[(i + 1) % n]]
                self.tri((cx, cy, cz), a, b, mat, tile, [None, ua, ub] if False else None) if False else None
                # Explicit UV triangle
                pts3 = [(cx, cy, cz), a, b]
                # Centroid UV approximated by tile projection unless caller handles it.
                self._tri_with_uv(pts3, mat, [None, ua, ub], outward)
            else:
                self.tri((cx, cy, cz), a, b, mat, tile, None, outward)

    def _tri_with_uv(self, pts, mat, uvs, outward):
        # Fill any None UV from planar projection.
        n = self._newell(pts)
        if outward is not None and (n[0] * outward[0] + n[1] * outward[1] + n[2] * outward[2] < 0.0):
            pts = pts[::-1]
            uvs = uvs[::-1]
            n = (-n[0], -n[1], -n[2])
        tile = TILE[mat]
        U = [(u if u is not None else self._planar_uv(p, n, tile)) for u, p in zip(uvs, pts)]
        self._add(pts, U, mat)

    # ------------------------------------------------------------------
    def box(self, x0, x1, y0, y1, z0, z1, mat, tile=None):
        if tile is None:
            tile = TILE[mat]
        def ux(y, z): return (y / tile, z / tile)
        def uy(x, z): return (x / tile, z / tile)
        def uz(x, y): return (x / tile, y / tile)
        self.quad((x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0), mat, tile,
                  [ux(y0, z0), ux(y0, z1), ux(y1, z1), ux(y1, z0)], (-1, 0, 0))
        self.quad((x1, y0, z0), (x1, y0, z1), (x1, y1, z1), (x1, y1, z0), mat, tile,
                  [ux(y0, z0), ux(y0, z1), ux(y1, z1), ux(y1, z0)], (1, 0, 0))
        self.quad((x0, y0, z0), (x0, y0, z1), (x1, y0, z1), (x1, y0, z0), mat, tile,
                  [uy(x0, z0), uy(x0, z1), uy(x1, z1), uy(x1, z0)], (0, -1, 0))
        self.quad((x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0), mat, tile,
                  [uy(x0, z0), uy(x0, z1), uy(x1, z1), uy(x1, z0)], (0, 1, 0))
        self.quad((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1), mat, tile,
                  [uz(x0, y0), uz(x1, y0), uz(x1, y1), uz(x0, y1)], (0, 0, 1))
        self.quad((x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), mat, tile,
                  [uz(x0, y0), uz(x1, y0), uz(x1, y1), uz(x0, y1)], (0, 0, -1))

    def prism(self, ring0, ring1, mat, tile=None, caps=(True, True)):
        """Extrude a planar convex polygon ring0 -> ring1 with auto-oriented faces."""
        if tile is None:
            tile = TILE[mat]
        all_pts = list(ring0) + list(ring1)
        c = [sum(p[i] for p in all_pts) / len(all_pts) for i in range(3)]
        n = len(ring0)
        for i in range(n):
            j = (i + 1) % n
            pts = [ring0[i], ring0[j], ring1[j], ring1[i]]
            mid = [sum(p[k] for p in pts) / 4.0 - c[k] for k in range(3)]
            self.poly(pts, mat, tile, None, mid)
        if caps[0]:
            cc = [sum(p[i] for p in ring0) / n for i in range(3)]
            self.poly(ring0, mat, tile, None, [cc[k] - c[k] for k in range(3)])
        if caps[1]:
            cc = [sum(p[i] for p in ring1) / n for i in range(3)]
            self.poly(list(reversed(ring1)), mat, tile, None, [c[k] - cc[k] for k in range(3)])

    def cone(self, cx, cy, z0, z1, r0, r1, sides, mat, phase=0.0, tile=None, caps=(False, True), smooth=False):
        if tile is None:
            tile = TILE[mat]
        r_avg = max(0.05, 0.5 * (r0 + r1))
        circ = 2.0 * pi * r_avg
        for i in range(sides):
            a0 = phase + 2.0 * pi * i / sides
            a1 = phase + 2.0 * pi * (i + 1) / sides
            p0 = (cx + r0 * cos(a0), cy + r0 * sin(a0), z0)
            p1 = (cx + r0 * cos(a1), cy + r0 * sin(a1), z0)
            if r1 > 1e-4:
                q0 = (cx + r1 * cos(a0), cy + r1 * sin(a0), z1)
                q1 = (cx + r1 * cos(a1), cy + r1 * sin(a1), z1)
                v = [(z0 - z0) / tile, (z1 - z0) / tile]
                u0 = circ * i / sides / tile
                u1 = circ * (i + 1) / sides / tile
                self.quad(p0, p1, q1, q0, mat, tile, [(u0, 0), (u1, 0), (u1, v[1]), (u0, v[1])], None, smooth)
            else:
                apex = (cx, cy, z1)
                u0 = circ * i / sides / tile
                u1 = circ * (i + 1) / sides / tile
                self.tri(p0, p1, apex, mat, tile, [(u0, 0), (u1, 0), ((u0 + u1) * 0.5, (z1 - z0) / tile)], None, smooth)
        if caps[1] and r1 > 1e-4:
            ring = [(cx + r1 * cos(phase + 2 * pi * i / sides), cy + r1 * sin(phase + 2 * pi * i / sides), z1) for i in range(sides)]
            self.poly(ring, mat, tile, None, (0, 0, 1))
        if caps[0] and r0 > 1e-4:
            ring = [(cx + r0 * cos(phase + 2 * pi * i / sides), cy + r0 * sin(phase + 2 * pi * i / sides), z0) for i in range(sides)]
            self.poly(ring, mat, tile, None, (0, 0, -1))

    def rod(self, a, b, r, sides, mat, tile=None):
        """Cylindrical rod between two 3D points."""
        if tile is None:
            tile = TILE[mat]
        ax = [b[i] - a[i] for i in range(3)]
        ln = sqrt(sum(c * c for c in ax))
        if ln < 1e-6:
            return
        u = [c / ln for c in ax]
        ref = (0.0, 0.0, 1.0) if abs(u[2]) < 0.9 else (1.0, 0.0, 0.0)
        t = [u[1] * ref[2] - u[2] * ref[1], u[2] * ref[0] - u[0] * ref[2], u[0] * ref[1] - u[1] * ref[0]]
        tl = sqrt(sum(c * c for c in t))
        t = [c / tl for c in t]
        n = [u[1] * t[2] - u[2] * t[1], u[2] * t[0] - u[0] * t[2], u[0] * t[1] - u[1] * t[0]]
        for i in range(sides):
            a0 = 2 * pi * i / sides
            a1 = 2 * pi * (i + 1) / sides
            def pt(base, ang):
                return tuple(base[k] + r * (cos(ang) * t[k] + sin(ang) * n[k]) for k in range(3))
            p0, p1 = pt(a, a0), pt(a, a1)
            q0, q1 = pt(b, a0), pt(b, a1)
            # outward hint from rod axis
            mid = [0.25 * (p0[k] + p1[k] + q0[k] + q1[k]) - 0.5 * (a[k] + b[k]) for k in range(3)]
            self.quad(p0, p1, q1, q0, mat, tile, None, mid)


class Plane:
    """A vertical facade plane: origin O, horizontal tangent T, outward normal N."""
    def __init__(self, b, origin, tangent, normal):
        self.b = b
        self.o = tuple(origin)
        self.t = tuple(tangent)
        self.n = tuple(normal)

    def pt(self, u, z, out):
        return tuple(self.o[k] + self.t[k] * u + self.n[k] * out + (z if k == 2 else 0.0) for k in range(3))

    def uv(self, u, z, tile):
        return (u / tile, z / tile)

    def box(self, u0, u1, z0, z1, out0, out1, mat, tile=None):
        """Axis-aligned box in facade coordinates (u, z, out)."""
        if tile is None:
            tile = TILE[mat]
        P = self.pt
        O = self.o
        T = self.t
        N = self.n
        # +u / -u faces
        self.b.quad(P(u0, z0, out0), P(u0, z1, out0), P(u0, z1, out1), P(u0, z0, out1), mat, tile,
                    [(out0 / tile, z0 / tile), (out0 / tile, z1 / tile), (out1 / tile, z1 / tile), (out1 / tile, z0 / tile)],
                    tuple(-c for c in T))
        self.b.quad(P(u1, z0, out0), P(u1, z1, out0), P(u1, z1, out1), P(u1, z0, out1), mat, tile,
                    [(out0 / tile, z0 / tile), (out0 / tile, z1 / tile), (out1 / tile, z1 / tile), (out1 / tile, z0 / tile)],
                    T)
        # -out (against wall) / +out (front)
        self.b.quad(P(u0, z0, out0), P(u1, z0, out0), P(u1, z1, out0), P(u0, z1, out0), mat, tile,
                    [(u0 / tile, z0 / tile), (u1 / tile, z0 / tile), (u1 / tile, z1 / tile), (u0 / tile, z1 / tile)],
                    tuple(-c for c in N))
        self.b.quad(P(u0, z0, out1), P(u1, z0, out1), P(u1, z1, out1), P(u0, z1, out1), mat, tile,
                    [(u0 / tile, z0 / tile), (u1 / tile, z0 / tile), (u1 / tile, z1 / tile), (u0 / tile, z1 / tile)],
                    N)
        # top / bottom
        self.b.quad(P(u0, z1, out0), P(u1, z1, out0), P(u1, z1, out1), P(u0, z1, out1), mat, tile,
                    [(u0 / tile, out0 / tile), (u1 / tile, out0 / tile), (u1 / tile, out1 / tile), (u0 / tile, out1 / tile)],
                    (0, 0, 1))
        self.b.quad(P(u0, z0, out0), P(u1, z0, out0), P(u1, z0, out1), P(u0, z0, out1), mat, tile,
                    [(u0 / tile, out0 / tile), (u1 / tile, out0 / tile), (u1 / tile, out1 / tile), (u0 / tile, out1 / tile)],
                    (0, 0, -1))

    def flat(self, pts2d, out, mat, uvs=None, tile=None):
        pts = [self.pt(u, z, out) for u, z in pts2d]
        self.b.poly(pts, mat, tile, uvs, self.n)

    def ring(self, inner, outer, out, mat, tile=None):
        """Annular strip between two same-length 2D outlines on the facade."""
        n = len(inner)
        for i in range(n):
            j = (i + 1) % n
            a = self.pt(inner[i][0], inner[i][1], out)
            b = self.pt(inner[j][0], inner[j][1], out)
            c = self.pt(outer[j][0], outer[j][1], out)
            d = self.pt(outer[i][0], outer[i][1], out)
            self.b.quad(a, b, c, d, mat, tile, None, self.n)


def arch_outline(a, z_sill, z_spring, n=6):
    """Equilateral pointed-arch outline in (u, z): CCW, flat sill and straight jambs."""
    pts = [(-a, z_sill), (a, z_sill)]
    for k in range(1, n + 1):
        th = radians(60.0 * k / n)
        pts.append((-a + 2.0 * a * cos(th), z_spring + 2.0 * a * sin(th)))
    for k in range(1, n + 1):
        th = radians(120.0 + 60.0 * k / n)
        pts.append((a + 2.0 * a * cos(th), z_spring + 2.0 * a * sin(th)))
    return pts


def offset_outline(pts, cx, cz, du, dv):
    return [(cx + (u - cx) * (1.0 + du / max(1e-3, max(abs(p[0] - cx) for p in pts))),
             cz + (z - cz) * (1.0 + dv / max(1e-3, max(abs(p[1] - cz) for p in pts)))) for u, z in pts]


def arch_width_at(z, a, z_spring):
    if z <= z_spring:
        return a
    dz = min(z - z_spring, a * sqrt(3.0) - 0.05)
    return -a + sqrt(max(0.0, (2.0 * a) ** 2 - dz * dz))


def add_window(plane, cx, a, z_sill, z_spring, lights=2, glass_mat="glass"):
    """Pointed-arch window with glazing, projecting stone surround, sill and tracery."""
    b = plane.b
    outline = arch_outline(a, z_sill, z_spring, 6)
    z_apex = z_spring + a * sqrt(3.0)
    # Glass: triangle fan with world-space UV so the lead lattice tiles across windows.
    c2 = (0.0, 0.5 * (z_sill + z_apex) + 0.12)
    gtile = 0.62
    for i in range(len(outline)):
        p0 = outline[i]
        p1 = outline[(i + 1) % len(outline)]
        pts = [plane.pt(c2[0], c2[1], 0.025), plane.pt(p0[0], p0[1], 0.025), plane.pt(p1[0], p1[1], 0.025)]
        uvs = [((cx + c2[0]) / gtile, c2[1] / gtile), ((cx + p0[0]) / gtile, p0[1] / gtile), ((cx + p1[0]) / gtile, p1[1] / gtile)]
        b.poly(pts, glass_mat, gtile, uvs, plane.n)
    # Stone surround: front ring from outline to offset outline, plus inner reveal
    # and outer edge back to the wall so the frame reads as real relief.
    fw = 0.16
    outer = [(u + (fw if u > 0 else -fw) * (0.55 + 0.45 * abs(u) / a), z + (fw if z > z_apex - 0.02 else (-fw if z < z_sill + 0.02 else fw * 0.2)))
             for u, z in outline]
    # Smooth offset for jamb points
    outer = []
    for u, z in outline:
        if z == z_sill:
            outer.append((u, z - fw * 0.85))
        elif abs(u) >= a - 1e-6:
            outer.append((u + (fw if u > 0 else -fw), z))
        else:
            outer.append((u * (1.0 + fw / a) + 0.0, z + fw * 0.75))
    plane.ring(outline, outer, 0.085, "trim", 1.6)
    # Inner reveal (from glass plane out to the frame face)
    for i in range(len(outline)):
        j = (i + 1) % len(outline)
        p_in0 = plane.pt(outline[i][0], outline[i][1], 0.028)
        p_in1 = plane.pt(outline[j][0], outline[j][1], 0.028)
        p_out0 = plane.pt(outline[i][0], outline[i][1], 0.085)
        p_out1 = plane.pt(outline[j][0], outline[j][1], 0.085)
        mid_u = 0.5 * (outline[i][0] + outline[j][0])
        mid_z = 0.5 * (outline[i][1] + outline[j][1])
        hint = tuple(-plane.t[k] * mid_u - plane.n[k] * 0.05 + (0.0 if k == 2 else 0.0) for k in range(3))
        hint = (hint[0], hint[1], mid_z - 0.5 * (z_sill + z_apex))
        b.quad(p_in0, p_in1, p_out1, p_out0, "trim", 1.6, None, hint)
    # Outer edge from wall to frame face
    for i in range(len(outer)):
        j = (i + 1) % len(outer)
        a0 = plane.pt(outer[i][0], outer[i][1], 0.0)
        a1 = plane.pt(outer[j][0], outer[j][1], 0.0)
        b0 = plane.pt(outer[i][0], outer[i][1], 0.085)
        b1 = plane.pt(outer[j][0], outer[j][1], 0.085)
        mu = 0.5 * (outer[i][0] + outer[j][0])
        mz = 0.5 * (outer[i][1] + outer[j][1])
        hint = tuple(plane.t[k] * (mu / max(0.01, a)) + (mz - 0.5 * (z_sill + z_apex)) * 0.2 * (1.0 if k == 2 else 0.0) for k in range(3))
        b.quad(a0, a1, b1, b0, "trim", 1.6, None, hint)
    # Projecting sill
    plane.box(-a - fw - 0.10, a + fw + 0.10, z_sill - fw * 0.85 - 0.13, z_sill - fw * 0.85, 0.0, 0.19, "trim", 1.6)
    # Hood mould over the arch
    hood = [(u * (1.0 + (fw + 0.16) / a), z + (fw + 0.16) * 0.75) for u, z in outline if z > z_spring + 0.01]
    for i in range(len(hood) - 1):
        p0 = plane.pt(hood[i][0], hood[i][1], 0.125)
        p1 = plane.pt(hood[i + 1][0], hood[i + 1][1], 0.125)
        q0 = plane.pt(hood[i][0], hood[i][1] - 0.11, 0.125)
        q1 = plane.pt(hood[i + 1][0], hood[i + 1][1] - 0.11, 0.125)
        b.quad(p0, p1, q1, q0, "trim", 1.6, None, plane.n)
    # Tracery: stone mullions and head rings.
    if lights >= 2:
        mullion_positions = [0.0] if lights == 2 else [-a / 3.0, a / 3.0]
        for mu in mullion_positions:
            plane.box(mu - 0.045, mu + 0.045, z_sill + 0.02, z_spring + 0.02, 0.03, 0.105, "trim", 1.6)
        ring_cz = z_spring + a * 0.42
        ring_r = min(0.24, a * 0.34)
        if lights == 2:
            ring_centers = [(0.0, ring_cz)]
        else:
            ring_centers = [(-a / 3.0, ring_cz - 0.04), (a / 3.0, ring_cz - 0.04), (0.0, z_spring + a * 0.82)]
            ring_r = min(0.19, a * 0.26)
        for ru, rz in ring_centers:
            add_ring_2d(plane, ru, rz, ring_r * 0.56, ring_r, 0.03, 0.115, "trim")
        if lights == 3:
            # Central mullion stem up into the head rose.
            plane.box(-0.04, 0.04, z_spring + 0.02, z_spring + a * 0.68, 0.03, 0.105, "trim", 1.6)
    elif lights == 1:
        add_ring_2d(plane, 0.0, z_spring + a * 0.78, 0.085, 0.15, 0.03, 0.11, "trim")


def add_ring_2d(plane, cu, cz, r_in, r_out, out0, out1, mat, seg=14):
    """Projecting stone ring (quatrefoil/tracery/clock rim) on a facade."""
    b = plane.b
    for i in range(seg):
        a0 = 2 * pi * i / seg
        a1 = 2 * pi * (i + 1) / seg
        p_in0 = plane.pt(cu + r_in * cos(a0), cz + r_in * sin(a0), out1)
        p_in1 = plane.pt(cu + r_in * cos(a1), cz + r_in * sin(a1), out1)
        p_out0 = plane.pt(cu + r_out * cos(a0), cz + r_out * sin(a0), out1)
        p_out1 = plane.pt(cu + r_out * cos(a1), cz + r_out * sin(a1), out1)
        b.quad(p_in0, p_in1, p_out1, p_out0, mat, None, None, plane.n)
        # Outer rim and inner reveal for depth.
        q_out0 = plane.pt(cu + r_out * cos(a0), cz + r_out * sin(a0), out0)
        q_out1 = plane.pt(cu + r_out * cos(a1), cz + r_out * sin(a1), out0)
        hint = (cos(0.5 * (a0 + a1)), sin(0.5 * (a0 + a1)), 0.0)
        wh = tuple(plane.t[k] * hint[0] + (hint[1] if k == 2 else 0.0) for k in range(3))
        wh = (plane.t[0] * hint[0], plane.t[1] * hint[0], hint[1])
        b.quad(q_out0, q_out1, p_out1, p_out0, mat, None, None, wh)
        q_in0 = plane.pt(cu + r_in * cos(a0), cz + r_in * sin(a0), out0)
        q_in1 = plane.pt(cu + r_in * cos(a1), cz + r_in * sin(a1), out0)
        b.quad(q_in0, q_in1, p_in1, p_in0, mat, None, None, (-wh[0], -wh[1], -wh[2]))


def add_disc(plane, cu, cz, r, out, mat, seg=20):
    pts = [plane.pt(cu, cz, out)]
    for i in range(seg):
        a = 2 * pi * i / seg
        pts.append(plane.pt(cu + r * cos(a), cz + r * sin(a), out))
    # fan from center already ordered CCW in facade coords
    center = pts[0]
    for i in range(seg):
        plane.b.tri(center, pts[1 + i], pts[1 + (i + 1) % seg], mat, None, None, plane.n)


def add_plane_quad(plane, pts2d, out, mat):
    plane.b.poly([plane.pt(u, z, out) for u, z in pts2d], mat, None, None, plane.n)


def add_rot_rect(plane, cu, cz, half_w, length, angle_from_up, out, mat):
    """Rotated rectangle (clock hand / marker): angle 0 points to +Z."""
    dx, dz = sin(angle_from_up), cos(angle_from_up)
    px, pz = cos(angle_from_up), -sin(angle_from_up)
    pts = [
        (cu - px * half_w, cz - pz * half_w),
        (cu + px * half_w, cz + pz * half_w),
        (cu + px * half_w + dx * length, cz + pz * half_w + dz * length),
        (cu - px * half_w + dx * length, cz - pz * half_w + dz * length),
    ]
    add_plane_quad(plane, pts, out, mat)


def add_louver_window(plane, cx, a, z_sill, z_spring):
    """Tall pointed belfry opening with dark recess, stone surround, mullion and timber louvers."""
    b = plane.b
    outline = arch_outline(a, z_sill, z_spring, 6)
    # Dark recessed interior.
    z_apex = z_spring + a * sqrt(3.0)
    c2 = (0.0, 0.5 * (z_sill + z_apex) + 0.1)
    for i in range(len(outline)):
        p0, p1 = outline[i], outline[(i + 1) % len(outline)]
        b.tri(plane.pt(c2[0], c2[1], 0.015), plane.pt(p0[0], p0[1], 0.015), plane.pt(p1[0], p1[1], 0.015), "shadow", None, None, plane.n)
    # Stone surround ring.
    fw = 0.15
    outer = []
    for u, z in outline:
        if z == z_sill:
            outer.append((u, z - fw))
        elif abs(u) >= a - 1e-6:
            outer.append((u + (fw if u > 0 else -fw), z))
        else:
            outer.append((u * (1.0 + fw / a), z + fw * 0.75))
    plane.ring(outline, outer, 0.10, "trim", 1.6)
    for i in range(len(outline)):
        j = (i + 1) % len(outline)
        b.quad(plane.pt(outline[i][0], outline[i][1], 0.02), plane.pt(outline[j][0], outline[j][1], 0.02),
               plane.pt(outline[j][0], outline[j][1], 0.10), plane.pt(outline[i][0], outline[i][1], 0.10),
               "trim", 1.6, None, plane.n)
    # Timber louver slats spanning the opening (width follows the arch head).
    z = z_sill + 0.10
    while z < z_apex - 0.12:
        half = arch_width_at(z, a, z_spring) - 0.07
        if half > 0.10:
            plane.box(-half, half, z, z + 0.055, 0.045, 0.115, "timber", 1.1)
        z += 0.155
    # Stone mullion splitting the opening.
    plane.box(-0.055, 0.055, z_sill, z_spring + 0.05, 0.035, 0.115, "trim", 1.6)
    plane.box(-a - fw - 0.07, a + fw + 0.07, z_sill - fw - 0.10, z_sill - fw, 0.0, 0.20, "trim", 1.6)


def add_quoins(b, x, y, z0, z1, sx, sy, long_x=0.42, long_y=0.42, short=0.24, course=0.27, mat="trim"):
    """Alternating corner stones wrapping a building corner. sx/sy = outward sign."""
    z = z0
    i = 0
    while z + course <= z1 + 1e-6:
        lx = long_x if i % 2 == 0 else short
        ly = short if i % 2 == 0 else long_y
        x0, x1 = (x - 0.045, x + lx) if sx < 0 else (x - lx, x + 0.045)
        y0, y1 = (y - 0.045, y + ly) if sy < 0 else (y - ly, y + 0.045)
        b.box(x0, x1, y0, y1, z, z + course - 0.015, mat, 1.6)
        z += course
        i += 1


def add_buttress(b, xc, y_wall, side, z_top, height=3.9):
    """Two-stage stepped buttress with a weathered sloping cap."""
    proj1, half1 = 0.48, 0.27
    proj2, half2 = 0.30, 0.21
    y_out = y_wall + side * proj1
    y0, y1 = sorted((y_wall - side * 0.05, y_out))
    b.box(xc - half1, xc + half1, y0, y1, -2.4, height * 0.62, "stone", 2.4)
    # weathering shelf
    y_cap0, y_cap1 = sorted((y_wall - side * 0.05, y_wall + side * (proj1 + 0.05)))
    b.box(xc - half1 - 0.04, xc + half1 + 0.04, y_cap0, y_cap1, height * 0.62, height * 0.62 + 0.13, "trim", 1.6)
    y2a, y2b = sorted((y_wall - side * 0.05, y_wall + side * proj2))
    b.box(xc - half2, xc + half2, y2a, y2b, height * 0.62 + 0.13, height * 0.86, "stone", 2.4)
    # sloped cap: prism from front low edge up to the wall
    zc0, zc1 = height * 0.86, height
    ring0 = [(xc - half2 - 0.03, y2a, zc0), (xc + half2 + 0.03, y2a, zc0), (xc + half2 + 0.03, y2b, zc0), (xc - half2 - 0.03, y2b, zc0)]
    ring1 = [(xc - half2 - 0.03, y2a, zc0 + 0.02), (xc + half2 + 0.03, y2a, zc0 + 0.02), (xc + half2 + 0.03, y2b, zc1 + 0.13), (xc - half2 - 0.03, y2b, zc1 + 0.13)]
    if side < 0:
        # keep the low edge on the outward (road) side
        ring1 = [(xc - half2 - 0.03, y2b, zc0 + 0.02), (xc + half2 + 0.03, y2b, zc0 + 0.02), (xc + half2 + 0.03, y2a, zc1 + 0.13), (xc - half2 - 0.03, y2a, zc1 + 0.13)]
        ring0 = [(xc - half2 - 0.03, y2b, zc0), (xc + half2 + 0.03, y2b, zc0), (xc + half2 + 0.03, y2a, zc0), (xc - half2 - 0.03, y2a, zc0)]
    b.prism(ring0, ring1, "trim", 1.6)


def add_gable_roof(b, x0, x1, y0, y1, ze, zr, mat="slate", tile=2.2, thick=0.18, over_ridge=0.16, ridge_axis="x", ridge_center=None, edge_over=0.0):
    """Sloped gable roof slab with slate top, fascia and timber soffit.

    For ridge_axis='x' the ridge runs along X at the Y centre of [y0,y1]; for
    'y' it runs along Y at the X centre of [x0,x1]. [x0,x1]/[y0,y1] are the wall
    lines at eave height ze; the slab overhangs by edge_over.
    """
    def to_world(u, v, z):
        return (u, v, z) if ridge_axis == "x" else (v, u, z)

    def hint(u, v, z):
        return (u, v, z) if ridge_axis == "x" else (v, u, z)

    if ridge_axis == "x":
        u0, u1 = x0, x1
        vc = 0.5 * (y0 + y1) if ridge_center is None else ridge_center
        hw = 0.5 * (y1 - y0)
    else:
        u0, u1 = y0, y1
        vc = 0.5 * (x0 + x1) if ridge_center is None else ridge_center
        hw = 0.5 * (x1 - x0)
    hw_e = hw + edge_over
    slope = (zr - ze) / hw
    ze_e = ze - slope * edge_over
    ua, ub = u0 - edge_over, u1 + edge_over
    slope_len = sqrt(hw_e * hw_e + (zr - ze_e) ** 2)
    zr_top = zr + 0.02
    for sgn in (1.0, -1.0):
        def P(u, v, z):
            return to_world(u, vc + sgn * v, z)
        ridge = (ua, 0.0, zr_top)
        eave = (ua, hw_e, ze_e)
        ridge2 = (ub, 0.0, zr_top)
        eave2 = (ub, hw_e, ze_e)
        # Top slate surface.
        uv_top = [(ua / tile, 0.0), (ua / tile, slope_len / tile), (ub / tile, slope_len / tile), (ub / tile, 0.0)]
        b.quad(P(*ridge), P(*eave), P(*eave2), P(*ridge2), mat, tile, uv_top, hint(0.0, sgn * 0.7, 0.7))
        # Soffit under the eaves.
        r_low = (ua, 0.0, zr_top - thick)
        e_low = (ua, hw_e, ze_e - thick)
        r2_low = (ub, 0.0, zr_top - thick)
        e2_low = (ub, hw_e, ze_e - thick)
        uv_under = [(ua / tile, 0.0), (ua / tile, slope_len / tile), (ub / tile, slope_len / tile), (ub / tile, 0.0)]
        b.quad(P(*r_low), P(*e_low), P(*e_low2 if False else e2_low), P(*r2_low), "timber", 1.1, uv_under, hint(0.0, sgn * 0.5, -0.8))
        # Eave fascia.
        b.quad(P(*eave), P(*e_low), P(*e2_low), P(*eave2), mat, tile, None, hint(0.0, sgn, -0.2))
        # Gable end thickness caps.
        b.quad(P(*ridge), P(*r_low), P(*e_low), P(*eave), mat, tile, None, hint(-1.0, 0.0, 0.2))
        b.quad(P(*ridge2), P(*r2_low), P(*e2_low), P(*eave2), mat, tile, None, hint(1.0, 0.0, 0.2))
    # Ridge cap tiles.
    rv = 0.20
    rz0, rz1 = zr_top - 0.02, zr_top + 0.13
    if ridge_axis == "x":
        b.box(ua - 0.02, ub + 0.02, vc - rv, vc + rv, rz0, rz1, mat, tile)
    else:
        b.box(vc - rv, vc + rv, ua - 0.02, ub + 0.02, rz0, rz1, mat, tile)


def add_ivy_card(b, cx, cy, z0, w, h, yaw, tilt=0.0):
    """Double-sided alpha card using the ivy atlas (UV 0..1)."""
    ca, sa = cos(yaw), sin(yaw)
    # Card plane spans local X (width) and Z; outward normal along local Y.
    def P(u, z, l=0.0):
        # optional lean along local Y
        yy = l + tilt * z
        return (cx + u * ca - yy * sa, cy + u * sa + yy * ca, z0 + z)
    pts = [P(-w * 0.5, 0.0), P(w * 0.5, 0.0), P(w * 0.5, h), P(-w * 0.5, h)]
    b.quad(pts[0], pts[1], pts[2], pts[3], "ivy", 1.0, [(0, 1), (1, 1), (1, 0), (0, 0)], None)


def add_shrub(b, cx, cy, z0, size, rng):
    """A small yew/ivy shrub made from crossed alpha cards."""
    cards = 4 + int(rng.random() * 2)
    for i in range(cards):
        yaw = i * pi / cards + rng.uniform(-0.22, 0.22)
        w = size * rng.uniform(0.85, 1.18)
        h = size * rng.uniform(0.8, 1.12)
        ox = rng.uniform(-0.18, 0.18) * size
        oy = rng.uniform(-0.18, 0.18) * size
        add_ivy_card(b, cx + ox, cy + oy, z0 - 0.12, w, h, yaw, tilt=rng.uniform(-0.16, 0.16))


def add_lantern_post(b, x, y, z0, height=2.15, arm_side=0.0):
    """Iron post light with a warm emissive lantern head."""
    b.box(x - 0.24, x + 0.24, y - 0.24, y + 0.24, -1.2, z0 + 0.18, "stone", 2.4)
    b.box(x - 0.12, x + 0.12, y - 0.12, y + 0.12, z0 + 0.18, z0 + 0.42, "iron", 0.8)
    b.rod((x, y, z0 + 0.42), (x, y, z0 + height), 0.045, 8, "iron")
    hz = z0 + height
    # Lantern cage
    cage = 0.20
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.box(x + sx * cage - 0.035, x + sx * cage + 0.035, y + sy * cage - 0.035, y + sy * cage + 0.035,
                  hz - 0.04, hz + 0.42, "iron", 0.8)
    b.box(x - cage, x + cage, y - cage, y + cage, hz - 0.07, hz + 0.0, "iron", 0.8)
    b.box(x - cage, x + cage, y - cage, y + cage, hz + 0.40, hz + 0.47, "iron", 0.8)
    b.box(x - cage * 0.82, x + cage * 0.82, y - cage * 0.82, y + cage * 0.82, hz + 0.0, hz + 0.40, "lantern", 0.5)
    b.cone(x, y, hz + 0.47, hz + 0.82, cage * 1.28, 0.02, 4, "copper", phase=pi / 4, tile=1.1)
    b.box(x - 0.03, x + 0.03, y - 0.03, y + 0.03, hz + 0.80, hz + 0.96, "iron", 0.8)


def add_headstone(b, x, y, z0, w, h, t, yaw, top, rng, mat="trim"):
    """Weathered headstone with a rounded/pointed/gabled top, sunk into the ground."""
    ca, sa = cos(yaw), sin(yaw)
    rx, ry = ca, sa     # along width
    nx, ny = -sa, ca    # thickness normal
    def P(u, z, o):
        return (x + rx * u + nx * o, y + ry * u + ny * o, z0 + z)
    hw = w * 0.5
    base_z = -1.05
    if top == "round":
        prof = [(-hw, base_z), (hw, base_z), (hw, h)] + [
            (hw * cos(radians(a)), h + hw * 0.85 * sin(radians(a))) for a in range(30, 181, 30)
        ]
    elif top == "pointed":
        prof = [(-hw, base_z), (hw, base_z), (hw, h * 0.72), (0.0, h), (-hw, h * 0.72)]
    elif top == "gabled":
        prof = [(-hw, base_z), (hw, base_z), (hw, h * 0.84), (-hw * 0.55, h * 0.84), (0.0, h), (-hw, h * 0.84)]
    else:
        prof = [(-hw, base_z), (hw, base_z), (hw, h), (-hw, h)]
    ring0 = [P(u, z, -t * 0.5) for u, z in prof]
    ring1 = [P(u, z, t * 0.5) for u, z in prof]
    b.prism(ring0, ring1, mat, 1.6)
    # Small plinth / foot stone.
    b.box(x - hw * 1.18, x + hw * 1.18, y - hw * 1.18, y + hw * 1.18, z0 - 1.0, z0 + 0.10, "stone", 2.4)


def add_cross_grave(b, x, y, z0, h, rng):
    b.box(x - 0.30, x + 0.30, y - 0.30, y + 0.30, z0 - 1.0, z0 + 0.28, "stone", 2.4)
    b.box(x - 0.26, x + 0.26, y - 0.26, y + 0.26, z0 + 0.28, z0 + 0.46, "trim", 1.6)
    b.box(x - 0.085, x + 0.085, y - 0.085, y + 0.085, z0 + 0.46, z0 + h, "trim", 1.6)
    b.box(x - 0.42, x + 0.42, y - 0.075, y + 0.075, z0 + h * 0.68, z0 + h * 0.68 + 0.16, "trim", 1.6)


def add_table_tomb(b, x, y, z0, w, l, yaw, rng):
    ca, sa = cos(yaw), sin(yaw)
    def boxr(u0, u1, v0, v1, za, zb, mat):
        pts = [(x + u * ca - v * sa, y + u * sa + v * ca) for u, v in
               ((u0, v0), (u1, v0), (u1, v1), (u0, v1))]
        ring0 = [(p[0], p[1], za) for p in pts]
        ring1 = [(p[0], p[1], zb) for p in pts]
        b.prism(ring0, ring1, mat, 2.4)
    boxr(-w * 0.5 - 0.06, w * 0.5 + 0.06, -l * 0.5 - 0.06, l * 0.5 + 0.06, z0 - 1.1, z0 + 0.18, "stone")
    boxr(-w * 0.5, w * 0.5, -l * 0.5, l * 0.5, z0 + 0.18, z0 + 0.78, "stone")
    boxr(-w * 0.5 - 0.08, w * 0.5 + 0.08, -l * 0.5 - 0.08, l * 0.5 + 0.08, z0 + 0.78, z0 + 0.96, "trim")


def build_chapel(b):
    rng = random.Random(20261223)
    # ==================================================================
    # Dimensions (metres)
    # ==================================================================
    # Nave: west end at tower (x=-3.4), east end x=5.0, half width 2.75, eaves 5.5, ridge 9.3.
    NX0, NX1, NHW, NZE, NZR = -3.40, 5.00, 2.75, 5.50, 9.30
    # Chancel: x 5.0..7.6, half width 2.05, eaves 4.65, ridge 7.05.
    CX0, CX1, CHW, CZE, CZR = 5.00, 7.60, 2.05, 4.65, 7.05
    # West tower: 3.6 x 3.6 centred x=-5.2, y=0; parapet 12.4, belfry opens above.
    TX0, TX1, THW = -7.00, -3.40, 1.80
    TCX = 0.5 * (TX0 + TX1)
    TPARA = 12.40
    PZ0, PZ1 = -2.4, 0.65  # plinth / foundation skirt

    # ==================================================================
    # Sunken foundation skirts (no floating gaps on sloping churchyard)
    # ==================================================================
    b.box(TX0 - 0.14, TX1 + 0.02, -THW - 0.14, THW + 0.14, -2.4, 0.35, "stone", 2.4)
    b.box(NX0, NX1, -NHW - 0.12, NHW + 0.12, -2.4, 0.0, "stone", 2.4)
    b.box(CX0, CX1, -CHW - 0.12, CHW + 0.12, -2.4, 0.0, "stone", 2.4)
    # Raised plinth courses.
    b.box(TX0 - 0.16, TX1, -THW - 0.16, THW + 0.16, 0.35, 0.72, "trim", 1.6)
    b.box(NX0, NX1, -NHW - 0.14, NHW + 0.14, 0.0, 0.62, "trim", 1.6)
    b.box(CX0, CX1, -CHW - 0.12, CHW + 0.12, 0.0, 0.55, "trim", 1.6)

    # ==================================================================
    # Building shells
    # ==================================================================
    b.box(TX0, TX1, -THW, THW, -2.4, TPARA, "stone", 2.4)
    b.box(NX0, NX1, -NHW, NHW, -2.4, NZE, "stone", 2.4)
    b.box(CX0, CX1, -CHW, CHW, -2.4, CZE, "stone", 2.4)

    # Gable walls above the eaves.
    # Nave east gable (visible above the lower chancel roof).
    b.tri((NX1, -NHW, NZE), (NX1, NHW, NZE), (NX1, 0.0, NZR), "stone", 2.4, None, (1, 0, 0))
    # Chancel east gable.
    b.tri((CX1, -CHW, CZE), (CX1, CHW, CZE), (CX1, 0.0, CZR), "stone", 2.4, None, (1, 0, 0))

    # ==================================================================
    # Roofs
    # ==================================================================
    add_gable_roof(b, NX0, NX1, -NHW, NHW, NZE, NZR, mat="slate", tile=2.2, thick=0.20, edge_over=0.28)
    add_gable_roof(b, CX0, CX1, -CHW, CHW, CZE, CZR, mat="slate", tile=2.2, thick=0.17, edge_over=0.22)
    # Stone gable copings on the two east gables.
    for (gx, hw, ze, zr) in ((NX1 + 0.02, NHW, NZE, NZR), (CX1 + 0.02, CHW, CZE, CZR)):
        slope = (zr - ze) / hw
        for sgn in (-1, 1):
            pts = [
                (gx, 0.0, zr + 0.20), (gx, sgn * hw, ze + 0.10),
                (gx, sgn * (hw + 0.03), ze - 0.02), (gx, 0.0, zr + 0.06),
            ]
            b.poly(pts, "trim", 1.6, None, (1, 0, 0.2))
    # Stone crosses on the chancel gable apex.
    b.box(CX1 + 0.05, CX1 + 0.24, -0.10, 0.10, CZR + 0.05, CZR + 1.15, "trim", 1.6)
    b.box(CX1 + 0.05, CX1 + 0.24, -0.36, 0.36, CZR + 0.72, CZR + 0.90, "trim", 1.6)

    # ==================================================================
    # Nave walls: windows, buttresses, quoins
    # ==================================================================
    nave_buttress_x = [-3.15, -0.42, 2.02, 4.72]
    for side in (-1, 1):
        yw = side * NHW
        plane = Plane(b, (0.0, yw, 0.0), (1.0, 0.0, 0.0), (0.0, float(side), 0.0))
        if side < 0:
            # South side: porch occupies the middle bay.
            window_x = [-1.60, 3.20]
        else:
            window_x = [-1.60, 0.80, 3.20]
        for wx in window_x:
            add_window_in_plane(plane, wx, 0.62, 1.75, 3.05, lights=2)
        for bx in nave_buttress_x:
            add_buttress(b, bx, yw, side, 4.55)
        # Corner quoins at the east nave corners.
        add_quoins(b, NX1, yw, 0.62, NZE - 0.1, 1, side)

    # ==================================================================
    # Chancel windows, buttresses, quoins
    # ==================================================================
    for side in (-1, 1):
        yw = side * CHW
        plane = Plane(b, (0.0, yw, 0.0), (1.0, 0.0, 0.0), (0.0, float(side), 0.0))
        add_window_in_plane(plane, 6.30, 0.32, 1.85, 3.15, lights=1)
        add_buttress(b, 5.42, yw, side, 3.55)
        add_buttress(b, 7.18, yw, side, 3.55)
    # East chancel window (3 lights) and quoins.
    east = Plane(b, (CX1, 0.0, 0.0), (0.0, 1.0, 0.0), (1.0, 0.0, 0.0))
    add_window_in_plane(east, 0.0, 0.78, 1.95, 3.45, lights=3)
    add_quoins(b, CX1, -CHW, 0.55, CZE - 0.15, 1, -1)
    add_quoins(b, CX1, CHW, 0.55, CZE - 0.15, 1, 1)

    # ==================================================================
    # West tower: buttresses, string courses, door, window, clock, belfry
    # ==================================================================
    # Corner buttresses on the tower (two stages, set on the diagonals).
    for sx, sy in ((-1, -1), (-1, 1), (1, -1), (1, 1)):
        cx = TX0 if sx < 0 else TX1
        cy = sy * THW
        # Stage 1 (z -2.4 .. 3.4)
        x0, x1 = (cx - 0.46, cx + 0.34) if sx < 0 else (cx - 0.34, cx + 0.46)
        y0, y1 = (cy - 0.46, cy + 0.34) if sy < 0 else (cy - 0.34, cy + 0.46)
        b.box(x0, x1, y0, y1, -2.4, 3.4, "stone", 2.4)
        b.box(x0 - 0.04, x1 + 0.04, y0 - 0.04, y1 + 0.04, 3.4, 3.56, "trim", 1.6)
        # Stage 2 (z 3.56 .. 7.4)
        x0b, x1b = (cx - 0.30, cx + 0.26) if sx < 0 else (cx - 0.26, cx + 0.30)
        y0b, y1b = (cy - 0.30, cy + 0.26) if sy < 0 else (cy - 0.26, cy + 0.30)
        b.box(x0b, x1b, y0b, y1b, 3.56, 7.4, "stone", 2.4)
        b.box(x0b - 0.03, x1b + 0.03, y0b - 0.03, y1b + 0.03, 7.4, 7.54, "trim", 1.6)
        # Stage 3 (z 7.54 .. 11.4)
        x0c, x1c = (cx - 0.20, cx + 0.18) if sx < 0 else (cx - 0.18, cx + 0.20)
        y0c, y1c = (cy - 0.20, cy + 0.18) if sy < 0 else (cy - 0.18, cy + 0.20)
        b.box(x0c, x1c, y0c, y1c, 7.54, 11.4, "stone", 2.4)
        # Sloped weathering stones on top of stage 3.
        b.box(x0c - 0.03, x1c + 0.03, y0c - 0.03, y1c + 0.03, 11.4, 11.56, "trim", 1.6)

    # String courses wrapping the tower.
    for (zs, h, out) in ((4.40, 0.20, 0.10), (8.05, 0.18, 0.09), (11.95, 0.22, 0.12), (12.24, 0.26, 0.24)):
        b.box(TX0 - out, TX1 + out, -THW - out, THW + out, zs, zs + h, "trim", 1.6)

    # Towers faces: (origin, tangent, normal) for west, south, north, east.
    west = Plane(b, (TX0, 0.0, 0.0), (0.0, -1.0, 0.0), (-1.0, 0.0, 0.0))   # local +u = -Y (so +u is south/right when facing west? fine)
    north = Plane(b, (TCX, THW, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0))
    south = Plane(b, (TCX, -THW, 0.0), (1.0, 0.0, 0.0), (0.0, -1.0, 0.0))
    east = Plane(b, (TX1, 0.0, 0.0), (0.0, 1.0, 0.0), (1.0, 0.0, 0.0))

    # Belfry louvered openings on all four faces.
    for plane in (west, south, north, east):
        add_louver_window(plane, 0.0, 0.66, 8.72, 10.16)

    # West tower door (facing the approach) and west window above it.
    add_arched_door(west, 0.0, 0.78, 0.24, 2.18, "timber")
    # West window between door and belfry.
    add_window_in_plane(west, 0.0, 0.58, 4.60, 5.92, lights=2)

    # South face: ground lancet and a gilded clock.
    add_window_in_plane(south, 0.0, 0.30, 2.62, 3.55, lights=1)
    add_clock(south, 0.0, 6.58, 0.64)
    # North face: ground lancet.
    add_window_in_plane(north, 0.0, 0.30, 2.62, 3.55, lights=1)

    # Tower steps.
    b.box(TX0 - 0.70, TX0, -1.05, 1.05, 0.0, 0.24, "trim", 1.6)
    b.box(TX0 - 1.25, TX0 - 0.70, -0.95, 0.95, 0.0, 0.12, "trim", 1.6)

    # ==================================================================
    # Tower parapet, battlements, pinnacles, copper spirelet, weather vane
    # ==================================================================
    pw = 0.28  # parapet thickness
    top_wall = 13.08
    # Four parapet walls.
    b.box(TX0 - 0.24, TX0 - 0.24 + pw, -THW - 0.24, THW + 0.24, 12.50, top_wall, "stone", 2.4)
    b.box(TX1 + 0.24 - pw, TX1 + 0.24, -THW - 0.24, THW + 0.24, 12.50, top_wall, "stone", 2.4)
    b.box(TX0 - 0.24, TX1 + 0.24, -THW - 0.24, -THW - 0.24 + pw, 12.50, top_wall, "stone", 2.4)
    b.box(TX0 - 0.24, TX1 + 0.24, THW + 0.24 - pw, THW + 0.24, 12.50, top_wall, "stone", 2.4)
    # Crenellation merlons along each side (3 per side between corner pinnacles).
    merlon_w, merlon_h = 0.56, 0.56
    for pos in (-0.95, 0.0, 0.95):
        # North/south merlon centres use tower-local X so they stay on the parapet.
        mx = TCX + pos
        b.box(TX0 - 0.26, TX0 + 0.06, pos - merlon_w * 0.5, pos + merlon_w * 0.5, top_wall, top_wall + merlon_h, "stone", 2.4)
        b.box(TX1 - 0.06, TX1 + 0.26, pos - merlon_w * 0.5, pos + merlon_w * 0.5, top_wall, top_wall + merlon_h, "stone", 2.4)
        b.box(mx - merlon_w * 0.5, mx + merlon_w * 0.5, -THW - 0.26, -THW + 0.06, top_wall, top_wall + merlon_h, "stone", 2.4)
        b.box(mx - merlon_w * 0.5, mx + merlon_w * 0.5, THW - 0.06, THW + 0.26, top_wall, top_wall + merlon_h, "stone", 2.4)
    # Trim coping capping the merlons.
    for pos in (-0.95, 0.0, 0.95):
        mx = TCX + pos
        for (ax0, ax1, ay0, ay1) in (
            (TX0 - 0.30, TX0 + 0.10, pos - merlon_w * 0.5 - 0.04, pos + merlon_w * 0.5 + 0.04),
            (TX1 - 0.10, TX1 + 0.30, pos - merlon_w * 0.5 - 0.04, pos + merlon_w * 0.5 + 0.04),
            (mx - merlon_w * 0.5 - 0.04, mx + merlon_w * 0.5 + 0.04, -THW - 0.30, -THW + 0.10),
            (mx - merlon_w * 0.5 - 0.04, mx + merlon_w * 0.5 + 0.04, THW - 0.10, THW + 0.30),
        ):
            b.box(ax0, ax1, ay0, ay1, top_wall + merlon_h, top_wall + merlon_h + 0.09, "trim", 1.6)
    # Corner pinnacles.
    for sx in (-1, 1):
        for sy in (-1, 1):
            px = TCX + sx * (THW + 0.10)
            py = sy * (THW + 0.10)
            b.box(px - 0.24, px + 0.24, py - 0.24, py + 0.24, 11.70, 14.30, "stone", 2.4)
            b.box(px - 0.29, px + 0.29, py - 0.29, py + 0.29, 14.30, 14.46, "trim", 1.6)
            b.box(px - 0.20, px + 0.20, py - 0.20, py + 0.20, 14.46, 14.62, "trim", 1.6)
            b.cone(px, py, 14.62, 15.45, 0.27, 0.015, 4, "trim", phase=pi / 4, tile=1.6)
    # Copper spirelet (verdigris) rising from inside the parapet.
    b.box(TX0 + 0.22, TX1 - 0.22, -THW + 0.22, THW - 0.22, 12.30, 12.62, "copper", 1.1)
    b.cone(TCX, 0.0, 12.62, 18.70, 1.50, 0.03, 8, "copper", phase=pi / 8, tile=1.1, caps=(False, False), smooth=True)
    # Iron bands around the spirelet base and a gold finial ball.
    b.cone(TCX, 0.0, 12.66, 13.02, 1.50, 1.36, 8, "iron", phase=pi / 8, tile=0.8, caps=(False, False), smooth=True)
    b.box(TCX - 0.18, TCX + 0.18, -0.18, 0.18, 18.60, 18.92, "gold", 0.6)
    # Weather vane: rod, cardinal cross, arrow and pennant.
    b.rod((TCX, 0.0, 18.85), (TCX, 0.0, 20.95), 0.028, 6, "iron")
    b.box(TCX - 0.46, TCX + 0.46, -0.028, 0.028, 20.02, 20.10, "iron", 0.8)
    b.box(TCX - 0.028, TCX + 0.028, -0.46, 0.46, 20.14, 20.22, "iron", 0.8)
    # Arrow shaft and head (pointing east).
    b.box(TCX - 0.62, TCX + 0.66, -0.028, 0.028, 20.46, 20.54, "gold", 0.6)
    b.prism([(TCX + 0.96, -0.10, 20.50), (TCX + 0.96, 0.10, 20.50), (TCX + 0.62, 0.17, 20.50), (TCX + 0.62, -0.17, 20.50)],
            [(TCX + 0.96, -0.10, 20.54), (TCX + 0.96, 0.10, 20.54), (TCX + 0.62, 0.17, 20.54), (TCX + 0.62, -0.17, 20.54)], "gold", 0.6)
    # Tail pennant.
    b.box(TCX - 0.92, TCX - 0.58, -0.02, 0.02, 20.24, 20.76, "gold", 0.6)

    # ==================================================================
    # South porch (faces the road at right-hand chapel sites)
    # ==================================================================
    PX0, PX1 = -0.38, 1.98          # porch outer walls
    PY0, PY1 = -4.62, -NHW          # front and back (back is the nave wall)
    PZ_PORTAL_TOP = 3.30
    # Side walls.
    b.box(PX0, PX0 + 0.28, PY0, PY1, -1.8, 3.05, "stone", 2.4)
    b.box(PX1 - 0.28, PX1, PY0, PY1, -1.8, 3.05, "stone", 2.4)
    # Front wall with a pointed arch.
    CY_PORCH = 0.5 * (PX0 + PX1)
    add_porch_front(b, PX0, PX1, PY0, 0.30, PZ_PORTAL_TOP, CY_PORCH)
    # Porch gable roof (ridge along Y) and front gable wall.
    add_gable_roof(b, PX0, PX1, PY0, PY1, 3.05, 4.35, mat="slate", tile=2.2, thick=0.16, edge_over=0.26, ridge_axis="y")
    front_gable_y = PY0 - 0.01
    b.tri((PX0, front_gable_y, 3.05), (PX1, front_gable_y, 3.05), (CY_PORCH, front_gable_y, 4.35), "stone", 2.4, None, (0, -1, 0))
    # Porch gable cross and copings.
    b.box(CY_PORCH - 0.07, CY_PORCH + 0.07, front_gable_y - 0.10, front_gable_y + 0.02, 4.30, 5.05, "trim", 1.6)
    b.box(CY_PORCH - 0.26, CY_PORCH + 0.26, front_gable_y - 0.10, front_gable_y + 0.02, 4.68, 4.82, "trim", 1.6)
    # Porch buttresses / corner quoins.
    add_quoins(b, PX0, PY0, 0.0, 3.0, -1, -1)
    add_quoins(b, PX1, PY0, 0.0, 3.0, 1, -1)
    # Porch steps.
    b.box(PX0 - 0.05, PX1 + 0.05, PY0 - 0.78, PY0, 0.0, 0.22, "trim", 1.6)
    b.box(PX0 - 0.15, PX1 + 0.15, PY0 - 1.32, PY0 - 0.78, 0.0, 0.11, "trim", 1.6)
    # Inner timber doors on the nave south wall behind the porch arch.
    south_nave = Plane(b, (0.0, -NHW, 0.0), (1.0, 0.0, 0.0), (0.0, -1.0, 0.0))
    add_arched_door(south_nave, 0.80, 0.66, 0.22, 1.95, "timber", shallow=True)

    # ==================================================================
    # Churchyard: boundary wall, piers, lychgate, gravel paths, lanterns
    # ==================================================================
    YX0, YX1, YY0, YY1 = -10.45, 8.55, -6.15, 5.75
    WZ_TOP = 0.70
    gate_y_half = 1.02          # lychgate opening on the west wall
    south_gate_half = 0.72      # south gate opening centred at x=0.80
    SGX = 0.80

    def wall_x(x, y_a, y_b):
        if y_b <= y_a:
            return
        b.box(x - 0.19, x + 0.19, y_a, y_b, -2.2, 0.24, "stone", 2.4)   # footing
        b.box(x - 0.16, x + 0.16, y_a, y_b, 0.24, 0.58, "stone", 2.4)
        b.box(x - 0.22, x + 0.22, y_a, y_b, 0.58, WZ_TOP, "trim", 1.6)

    def wall_y(y, x_a, x_b):
        if x_b <= x_a:
            return
        b.box(x_a, x_b, y - 0.19, y + 0.19, -2.2, 0.24, "stone", 2.4)
        b.box(x_a, x_b, y - 0.16, y + 0.16, 0.24, 0.58, "stone", 2.4)
        b.box(x_a, x_b, y - 0.22, y + 0.22, 0.58, WZ_TOP, "trim", 1.6)

    # West wall (gap for the lychgate centred on the west door, y=0).
    wall_x(YX0, YY0, -gate_y_half)
    wall_x(YX0, gate_y_half, YY1)
    # East wall.
    wall_x(YX1, YY0, YY1)
    # South wall (gap for the porch gate at x=SGX).
    wall_y(YY0, YX0, SGX - south_gate_half)
    wall_y(YY0, SGX + south_gate_half, YX1)
    # North wall.
    wall_y(YY1, YX0, YX1)

    def pier(x, y, h=1.45):
        b.box(x - 0.32, x + 0.32, y - 0.32, y + 0.32, -2.2, 0.94, "stone", 2.4)
        b.box(x - 0.38, x + 0.38, y - 0.38, y + 0.38, 0.94, 1.07, "trim", 1.6)
        b.cone(x, y, 1.07, 1.42, 0.40, 0.02, 4, "trim", phase=pi / 4, tile=1.6)

    for cx, cy in ((YX0, YY0), (YX0, YY1), (YX1, YY0), (YX1, YY1), (YAB := YX0, -gate_y_half), (YX0, gate_y_half),
                   (SGX - south_gate_half, YY0), (SGX + south_gate_half, YY0)):
        pier(cx, cy)

    # Lychgate straddling the west wall opening.
    LGX0, LGX1 = YX0 - 0.55, YX0 + 0.55
    post_h = 2.35
    for px in (LGX0, LGX1):
        for py in (-gate_y_half, gate_y_half):
            b.box(px - 0.24, px + 0.24, py - 0.24, py + 0.24, -1.4, 0.42, "stone", 2.4)
            b.box(px - 0.10, px + 0.10, py - 0.10, py + 0.10, 0.42, post_h, "timber", 1.1)
            # curved-ish braces
            b.rod((px, py, post_h - 0.75), (px + (-0.42 if px > YX0 else 0.42), py, post_h - 0.10), 0.055, 6, "timber")
            b.rod((px, py, post_h - 0.75), (px, py + (-0.42 if py > 0 else 0.42), post_h - 0.10), 0.055, 6, "timber")
    # Tie beams, ridge beam and roof.
    for px in (LGX0, LGX1):
        b.box(px - 0.09, px + 0.09, -gate_y_half - 0.42, gate_y_half + 0.42, post_h - 0.10, post_h + 0.12, "timber", 1.1)
    b.box(LGX0 - 0.16, LGX1 + 0.16, -0.08, 0.08, post_h + 0.12, post_h + 0.30, "timber", 1.1)
    add_gable_roof(b, LGX0, LGX1, -gate_y_half - 0.10, gate_y_half + 0.10, post_h + 0.22, post_h + 1.05,
                   mat="slate", tile=2.2, thick=0.14, edge_over=0.30, ridge_axis="y")
    # Open timber gate leaves swung inward.
    for sy in (-1, 1):
        hinge_x, hinge_y = LGX1 + 0.10, sy * (gate_y_half - 0.10)
        gw = 0.82
        sw = 0.28
        gx = hinge_x + cos(sw) * gw
        gy = hinge_y - sy * sin(sw) * gw
        # Simple vertical-board gate between hinge and free end.
        n = 4
        for k in range(n):
            t0 = k / n
            t1 = (k + 1) / n - 0.04
            x0 = hinge_x + (gx - hinge_x) * t0
            x1 = hinge_x + (gx - hinge_x) * t1
            y0 = hinge_y + (gy - hinge_y) * t0
            y1 = hinge_y + (gy - hinge_y) * t1
            b.box(min(x0, x1) - 0.02, max(x0, x1) + 0.02, min(y0, y1) - 0.02, max(y0, y1) + 0.02, 0.55, 1.55, "timber", 1.1)
        b.rod((hinge_x, hinge_y, 0.70), (gx, gy, 0.70), 0.03, 5, "iron")
        b.rod((hinge_x, hinge_y, 1.40), (gx, gy, 1.40), 0.03, 5, "iron")

    # South porch gate: low timber gate set between the gate piers.
    sgy0, sgy1 = YY0 - 0.02, YY0 + 0.02
    for k in range(7):
        x = SGX - south_gate_half + 0.12 + k * 0.19
        b.box(x - 0.05, x + 0.05, sgy0 - 0.03, sgy0 + 0.03, 0.30, 1.05 + (0.08 if k in (2, 3, 4) else 0.0), "timber", 1.1)
    b.box(SGX - south_gate_half + 0.05, SGX + south_gate_half - 0.05, sgy0 - 0.045, sgy0 + 0.045, 0.42, 0.52, "iron", 0.8)
    b.box(SGX - south_gate_half + 0.05, SGX + south_gate_half - 0.05, sgy0 - 0.045, sgy0 + 0.045, 0.88, 0.98, "iron", 0.8)

    # Gravel paths: west lychgate -> tower door, porch -> south gate, and a
    # short link along the south side of the building.
    b.box(YX0 - 0.25, TX0 - 0.72, -0.78, 0.78, -0.55, 0.035, "gravel", 1.6)
    b.box(YX0 - 0.25, LGX0 + 0.1, -0.78, 0.78, -0.55, 0.035, "gravel", 1.6)
    b.box(CY_PORCH - 0.72, CY_PORCH + 0.72, YY0 - 0.30, PY0 - 1.28, -0.55, 0.035, "gravel", 1.6)
    # Flagstone apron around the tower door and porch.
    b.box(TX0 - 2.0, TX0 - 1.25, -1.6, 1.6, -0.4, 0.04, "gravel", 1.6)
    b.box(PX0 - 0.2, PX1 + 0.2, PY0 - 1.75, PY0 - 1.32, -0.4, 0.04, "gravel", 1.6)

    # Lantern posts: flanking the lychgate, the porch path and near the chapel corner.
    add_lantern_post(b, LGX0, 1.55, 0.02, height=2.05)
    add_lantern_post(b, SGX - south_gate_half - 0.45, YY0 + 0.55, 0.02, height=1.95)
    add_lantern_post(b, PX1 + 0.55, PY0 + 0.25, 0.02, height=2.15)

    # ==================================================================
    # Gravestones and churchyard furniture
    # ==================================================================
    def clear_of_building(x, y, margin=0.65):
        # Building footprint incl. porch, tower steps and paths.
        if TX0 - 0.6 <= x <= TX1 + 0.1 and abs(y) <= THW + 0.6:
            return False
        if NX0 - 0.1 <= x <= NX1 + 0.1 and abs(y) <= NHW + 0.75:
            return False
        if CX0 <= x <= CX1 + 0.2 and abs(y) <= CHW + 0.65:
            return False
        if PX0 - 0.5 <= x <= PX1 + 0.5 and y <= NHW and y >= PY0 - 0.8:
            return False
        if abs(y) < 1.05 and x < TX0 - 0.6:
            return False
        if abs(x - SGX) < 1.0 and y < PY0 - 0.5:
            return False
        return True

    top_styles = ["round", "round", "pointed", "gabled", "round", "flat"]
    placed = []
    def try_grave(x, y):
        if not clear_of_building(x, y):
            return
        if abs(x) > abs(YX1) - 0.55 or abs(x) < abs(YX0) + 0.55:
            return
        if not (YY0 + 0.55 < y < YY1 - 0.55):
            return
        if any((x - px) ** 2 + (y - py) ** 2 < 0.65 ** 2 for px, py in placed):
            return
        placed.append((x, y))
        kind = rng.random()
        if kind < 0.10:
            add_cross_grave(b, x, y, 0.02, rng.uniform(1.25, 1.65), rng)
        elif kind < 0.20:
            add_table_tomb(b, x, y, 0.02, rng.uniform(0.9, 1.15), rng.uniform(1.7, 2.1), rng.uniform(-0.15, 0.15), rng)
        else:
            add_headstone(b, x, y, 0.02, rng.uniform(0.54, 0.8), rng.uniform(1.25, 1.80), rng.uniform(0.12, 0.16),
                          rng.uniform(-0.35, 0.35) + (0.0 if rng.random() < 0.6 else pi * 0.5), rng.choice(top_styles), rng)

    # Hand-placed rows framing the building and paths.
    grave_slots = [
        # south side between porch and west range
        (-2.9, -3.6), (-2.0, -3.7), (-2.9, -4.7), (-1.9, -4.8), (-0.9, -4.5),
        (2.9, -3.6), (3.4, -4.6), (2.6, -5.1), (4.1, -4.2),
        # west of tower, flanking the lychgate path
        (-9.0, -2.6), (-8.6, -3.6), (-9.1, -4.5), (-8.3, -1.9),
        (-9.0, 2.5), (-8.5, 3.5), (-9.1, 4.5), (-8.2, 1.8),
        # north side
        (-2.6, 3.6), (-1.5, 3.7), (-0.3, 3.6), (1.0, 3.7), (2.3, 3.6), (3.6, 3.7), (4.7, 3.9),
        (-2.7, 4.7), (-1.2, 4.8), (0.3, 4.7), (1.8, 4.8), (3.3, 4.7), (4.8, 4.8), (6.2, 4.6),
        # near chancel and east end
        (6.6, 3.4), (6.3, 2.4), (7.2, 1.2), (6.5, -2.8), (7.2, -3.9), (6.1, -4.6),
        (-5.6, 4.7), (-4.2, 4.8), (-6.8, 4.6),
        (-6.2, -4.8), (-5.0, -4.9),
    ]
    for gx, gy in grave_slots:
        jx = gx + rng.uniform(-0.12, 0.12)
        jy = gy + rng.uniform(-0.12, 0.12)
        try_grave(jx, jy)
    # A few extra scattered stones to fill gaps deterministically.
    for _ in range(40):
        try_grave(rng.uniform(YX0 + 0.7, YX1 - 0.7), rng.uniform(YY0 + 0.7, YY1 - 0.7))

    # Yew / ivy shrubs and climbing ivy.
    yew_spots = [
        (YX0 + 0.9, -gate_y_half - 0.7, 1.15), (YX0 + 0.9, gate_y_half + 0.7, 1.05),
        (YX1 - 0.95, YY0 + 0.9, 1.2), (YX1 - 0.9, YY1 - 0.9, 1.15),
        (CX0 + 0.2, CHW + 0.95, 0.95), (6.6, -CHW - 0.85, 0.9),
        (NX0 + 1.0, NHW + 0.85, 0.95), (NX1 - 0.6, NHW + 0.85, 0.9),
        (NX0 + 0.7, -NHW - 0.8, 0.9),
        (YX0 + 1.1, YY0 + 1.1, 1.05), (YX0 + 1.2, YY1 - 1.2, 1.1),
        (SGX - 1.9, YY0 + 0.75, 0.95), (SGX + 1.9, YY0 + 0.75, 0.95),
        (PX0 - 0.75, PY0 + 0.9, 0.75),
        (YX1 - 0.85, -1.2, 1.0), (YX1 - 0.85, 1.6, 0.95),
        (-9.3, 2.2, 0.9), (-9.2, -2.3, 0.9),
    ]
    for sx, sy, ss in yew_spots:
        add_shrub(b, sx, sy, 0.0, ss, rng)

    # Ivy climbing the tower west/south faces, the nave south wall and porch
    # (authored in Blender coordinates: south/road-facing wall sits at -Y).
    # Wall plane Y cards (span X): (x_center, y_plane, z0, w, h)
    for xc, yp, z0, w, h in (
        (TX0 + 0.35, -THW - 0.09, 0.35, 1.15, 1.45),
        (TX1 - 0.35, -THW - 0.09, 0.60, 0.95, 1.35),
        (-2.90, -NHW - 0.08, 0.20, 0.90, 1.05),
        (4.35, -NHW - 0.08, 0.20, 0.90, 1.00),
        (TX0 + 0.40, THW + 0.09, 0.90, 1.00, 1.30),
        (0.30, NHW + 0.08, 0.30, 0.85, 0.95),
    ):
        add_ivy_card(b, xc, yp, z0, w, h, 0.0)
    # Wall plane X cards (span Y, facing -X/+X): (x_plane, y_center, z0, w, h)
    for xp, yc, z0, w, h in (
        (TX0 - 0.09, 1.15, 1.30, 1.10, 1.55),
        (CX1 + 0.09, 0.35, 0.45, 0.80, 1.05),
    ):
        add_ivy_card(b, xp, yc, z0, w, h, pi * 0.5)
    # Porch front gable ivy.
    add_ivy_card(b, PX0 + 0.85, PY0 - 0.09, 0.25, 0.85, 1.2, 0.0)

    # ==================================================================
    print(f"CHAPEL BUILD faces={len(b.faces)} tris={b.tri_count} verts={len(b.verts)}")
    return b


def add_window_in_plane(plane, wx, a, z_sill, z_spring, lights=2):
    """Adapter: add_window expects facade coordinates around u=0."""
    # Shift the facade plane origin along its tangent by wx.
    shifted = Plane(plane.b, (plane.o[0] + plane.t[0] * wx, plane.o[1] + plane.t[1] * wx, plane.o[2]),
                    plane.t, plane.n)
    # Pass the absolute u for coherent glass UVs.
    add_window(shifted, 0.0, a, z_sill, z_spring, lights)
    return shifted


def add_arched_door(plane, cu, a, z_sill, z_spring, mat="timber", shallow=False):
    """Pointed-arch timber double door with stone surround, iron hinges and ring handles."""
    b = plane.b
    outline = arch_outline(a, z_sill, z_spring, 6)
    z_apex = z_spring + a * sqrt(3.0)
    c2 = (0.0, 0.5 * (z_sill + z_apex) + 0.1)
    # Door leaf polygon in timber (UV vertical planks).
    ttile = 1.1
    for i in range(len(outline)):
        p0 = outline[i]
        p1 = outline[(i + 1) % len(outline)]
        pts = [plane.pt(c2[0], c2[1], 0.035), plane.pt(p0[0], p0[1], 0.035), plane.pt(p1[0], p1[1], 0.035)]
        uvs = [((cu + c2[0]) / ttile, c2[1] / ttile), ((cu + p0[0]) / ttile, p0[1] / ttile), ((cu + p1[0]) / ttile, p1[1] / ttile)]
        b.poly(pts, mat, ttile, uvs, plane.n)
    # Center seam and iron strap hinges with scroll ends.
    frame_out = 0.14
    outer = []
    for u, z in outline:
        if z == z_sill:
            outer.append((u, z - 0.02))
        elif abs(u) >= a - 1e-6:
            outer.append((u + (frame_out if u > 0 else -frame_out), z))
        else:
            outer.append((u * (1.0 + frame_out / a), z + frame_out * 0.7))
    if not shallow:
        plane.ring(outline, outer, 0.10, "trim", 1.6)
        # Outer archivolt (second order) for a richer Gothic surround.
        outer2 = []
        for u, z in outline:
            if z == z_sill:
                outer2.append((u, z - 0.02))
            elif abs(u) >= a - 1e-6:
                outer2.append((u + (frame_out + 0.16 if u > 0 else -(frame_out + 0.16)), z))
            else:
                outer2.append((u * (1.0 + (frame_out + 0.16) / a), z + (frame_out + 0.16) * 0.7))
        plane.ring(outer, outer2, 0.065, "trim", 1.6)
        for i in range(len(outline)):
            j = (i + 1) % len(outline)
            b.quad(plane.pt(outline[i][0], outline[i][1], 0.04), plane.pt(outline[j][0], outline[j][1], 0.04),
                   plane.pt(outline[j][0], outline[j][1], 0.10), plane.pt(outline[i][0], outline[i][1], 0.10),
                   "trim", 1.6, None, plane.n)
            b.quad(plane.pt(outer[i][0], outer[i][1], 0.0), plane.pt(outer[j][0], outer[j][1], 0.0),
                   plane.pt(outer[j][0], outer[j][1], 0.065), plane.pt(outer[i][0], outer[i][1], 0.065),
                   "trim", 1.6, None, plane.n)
    # Vertical center seam iron strip and studs.
    plane.box(-0.028, 0.028, z_sill, z_spring - 0.05, 0.045, 0.075, "iron", 0.8)
    # Hinged strap hinges on both leaves.
    for side in (-1, 1):
        for hz in (0.38, 1.05, 1.68):
            u0 = side * a
            u1 = side * 0.10
            lo, hi = sorted((u0, u1))
            plane.box(lo, hi, z_sill + hz, z_sill + hz + 0.075, 0.055, 0.085, "iron", 0.8)
            add_ring_2d(plane, u1, z_sill + hz + 0.037, 0.025, 0.085, 0.055, 0.088, "iron", seg=10)
        # Ring handle.
        add_ring_2d(plane, side * 0.17, z_sill + 1.12, 0.04, 0.085, 0.06, 0.095, "iron", seg=10)
        add_disc(plane, side * 0.17, z_sill + 1.20, 0.045, 0.10, "gold", seg=10)
    # Door studs.
    for r in range(5):
        for c in range(-2, 3):
            if abs(c) == 2 and r > 3:
                continue
            uz = z_sill + 0.22 + r * 0.36
            uu = c * 0.27 + (0.14 if c < 0 else -0.14 if c > 0 else 0.0)
            if abs(uu) < a - 0.12 and uz < z_spring - 0.06:
                add_disc(plane, uu, uz, 0.028, 0.078, "iron", seg=6)
    # Stone threshold.
    if not shallow:
        plane.box(-a - frame_out - 0.12, a + frame_out + 0.12, z_sill - 0.03, z_sill + 0.0, 0.0, 0.32, "trim", 1.6)


def add_clock(plane, cu, cz, r):
    """Gilded tower clock: dark face, stone rim, gold chapter ring and hands."""
    def ring_pts(radius, seg=16):
        return [(cu + radius * cos(2 * pi * i / seg), cz + radius * sin(2 * pi * i / seg)) for i in range(seg)]

    def plate(pts2d, out0, out1, mat):
        ring0 = [plane.pt(u, z, out0) for u, z in pts2d]
        ring1 = [plane.pt(u, z, out1) for u, z in pts2d]
        plane.b.prism(ring0, ring1, mat)

    # Stone drum, proud dark face, gilded chapter ring, hour ticks and hands
    # are extruded relief pieces so they keep crisp depth at distance.
    plate(ring_pts(r, 16), 0.0, 0.10, "trim")
    plate(ring_pts(r * 0.86, 16), 0.10, 0.115, "iron")
    for i in range(12):
        ang = 2 * pi * i / 12
        ux, uz = cos(ang), sin(ang)
        tx, tz = -sin(ang), cos(ang)
        r0, r1 = r * 0.68, r * 0.80
        hw = 0.030 if i % 3 == 0 else 0.020
        pts2d = [
            (cu + ux * r0 - tx * hw, cz + uz * r0 - tz * hw),
            (cu + ux * r0 + tx * hw, cz + uz * r0 + tz * hw),
            (cu + ux * r1 + tx * hw, cz + uz * r1 + tz * hw),
            (cu + ux * r1 - tx * hw, cz + uz * r1 - tz * hw),
        ]
        plate(pts2d, 0.10, 0.135, "gold")

    def hand(length, half_w, angle, out0, out1):
        dx, dz = sin(angle), cos(angle)
        px, pz = cos(angle), -sin(angle)
        start = -0.07
        pts2d = [
            (cu - px * half_w + dx * start, cz - pz * half_w + dz * start),
            (cu + px * half_w + dx * start, cz + pz * half_w + dz * start),
            (cu + px * half_w + dx * length, cz + pz * half_w + dz * length),
            (cu - px * half_w + dx * length, cz - pz * half_w + dz * length),
        ]
        plate(pts2d, out0, out1, "gold")

    hand(r * 0.52, 0.042, radians(-55.0), 0.10, 0.150)
    hand(r * 0.76, 0.030, radians(58.0), 0.10, 0.165)
    plate(ring_pts(0.085, 10), 0.10, 0.18, "gold")
    plate(ring_pts(0.040, 8), 0.10, 0.19, "iron")


def add_porch_front(b, x0, x1, y_front, wall_t, top_z, cx):
    """Gabled porch front wall with a pointed opening (front facade faces -Y)."""
    # Facade plane: tangent +X, outward -Y.
    plane = Plane(b, (0.0, y_front, 0.0), (1.0, 0.0, 0.0), (0.0, -1.0, 0.0))
    opening_a = 0.66
    z_sill = 0.0
    z_spring = 1.86
    outline = arch_outline(opening_a, z_sill, z_spring, 6)
    z_apex = z_spring + opening_a * sqrt(3.0)
    # Wall slab with a genuine open portal: full-height jamb boxes either side
    # and arch-following masonry strips above the springing.
    b.box(x0, cx - opening_a, y_front, y_front + wall_t, -1.8, top_z, "stone", 2.4)
    b.box(cx + opening_a, x1, y_front, y_front + wall_t, -1.8, top_z, "stone", 2.4)
    # Masonry above the pointed arch: horizontal slices outside the arch curve.
    slices = 12
    top_fill = max(top_z, z_apex + 0.02)
    for k in range(slices):
        za = z_spring + (top_fill - z_spring) * k / slices
        zb = z_spring + (top_fill - z_spring) * (k + 1) / slices
        ua = arch_width_at(min(za, z_apex - 1e-4), opening_a, z_spring) if za < z_apex else 0.0
        ub = arch_width_at(min(zb, z_apex - 1e-4), opening_a, z_spring) if zb < z_apex else 0.0
        ua = max(0.0, ua)
        ub = max(0.0, ub)
        for sgn in (-1.0, 1.0):
            xi0 = sgn * opening_a
            xin0 = sgn * ua
            xin1 = sgn * ub
            if abs(xi0 - xin0) < 1e-4 and abs(xi0 - xin1) < 1e-4:
                continue
            b.quad(plane.pt(cx + xi0, za, 0.0), plane.pt(cx + xin0, za, 0.0),
                   plane.pt(cx + xin1, zb, 0.0), plane.pt(cx + xi0, zb, 0.0), "stone", 2.4, None, plane.n)
    # Inner reveal of the arch (from the facade back through the wall thickness).
    for i in range(1, len(outline) - 2):
        p0, p1 = outline[i], outline[i + 1]
        q0 = plane.pt(p0[0], p0[1], -wall_t)
        q1 = plane.pt(p1[0], p1[1], -wall_t)
        mid = (0.5 * (p0[0] + p1[0]), 0.5 * (p0[1] + p1[1]))
        hint = (plane.t[0] * -mid[0], plane.t[1] * -mid[0], -mid[1] + z_spring)
        b.quad(plane.pt(p0[0], p0[1], 0.0), plane.pt(p1[0], p1[1], 0.0), q1, q0, "trim", 1.6, None, hint)
    # Stone surround ring (voussoirs) and projecting hood mould.
    fw = 0.17
    outer = []
    for u, z in outline:
        if z == z_sill:
            outer.append((u, z - 0.02))
        elif abs(u) >= opening_a - 1e-6:
            outer.append((u + (fw if u > 0 else -fw), z))
        else:
            outer.append((u * (1.0 + fw / opening_a), z + fw * 0.72))
    shifted = Plane(b, (cx, y_front, 0.0), (1.0, 0.0, 0.0), (0.0, -1.0, 0.0))
    shifted.ring(outline, outer, 0.105, "trim", 1.6)
    for i in range(len(outline)):
        j = (i + 1) % len(outline)
        b.quad(shifted.pt(outline[i][0], outline[i][1], 0.015), shifted.pt(outline[j][0], outline[j][1], 0.015),
               shifted.pt(outline[j][0], outline[j][1], 0.105), shifted.pt(outline[i][0], outline[i][1], 0.105),
               "trim", 1.6, None, shifted.n)
        b.quad(shifted.pt(outer[i][0], outer[i][1], 0.0), shifted.pt(outer[j][0], outer[j][1], 0.0),
               shifted.pt(outer[j][0], outer[j][1], 0.105), shifted.pt(outer[i][0], outer[i][1], 0.105),
               "trim", 1.6, None, shifted.n)
    # Keystone / label.
    shifted.box(-0.11, 0.11, z_apex + 0.08, z_apex + 0.34, 0.0, 0.17, "trim", 1.6)
    # Porch interior floor slab.
    b.box(x0 + 0.01, x1 - 0.01, y_front + wall_t, y_front + wall_t + 0.02, -0.02, 0.05, "trim", 1.6)


def export_asset(b):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    # Blender's +Y maps to Unreal's -Y through the glTF Y-up conversion, so
    # mirror Y here (and reverse winding to keep normals outward) to put the
    # south porch and tower clock on Unreal local -Y, the road-facing side for
    # right-hand chapel sites.
    verts = [(x, -y, z) for (x, y, z) in b.verts]
    faces = [tuple(reversed(f)) for f in b.faces]
    uvs = [tuple(reversed(uv)) for uv in b.uvs]
    mesh = bpy.data.meshes.new("SM_ApexChapel")
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    for name in MATERIALS:
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            colors = {
                "stone": (0.62, 0.58, 0.50), "trim": (0.74, 0.70, 0.61), "slate": (0.22, 0.25, 0.29),
                "copper": (0.27, 0.45, 0.40), "timber": (0.20, 0.13, 0.08), "iron": (0.10, 0.10, 0.11),
                "gold": (0.78, 0.62, 0.25), "glass": (0.30, 0.40, 0.70), "lantern": (1.0, 0.78, 0.42),
                "gravel": (0.52, 0.48, 0.40), "ivy": (0.16, 0.34, 0.13), "shadow": (0.04, 0.04, 0.04),
            }[name]
            bsdf.inputs["Base Color"].default_value = (*colors, 1.0)
        mesh.materials.append(mat)
    uv = mesh.uv_layers.new(name="UVMap")
    for poly, mat_idx, smooth, face_uvs in zip(mesh.polygons, b.mats, b.smooth, uvs):
        poly.material_index = mat_idx
        poly.use_smooth = smooth
    flat_uv = [c for face_uvs in uvs for uv in face_uvs for c in uv]
    uv.data.foreach_set("uv", flat_uv)
    mesh.update()
    obj = bpy.data.objects.new("SM_ApexChapel", mesh)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    glb_path = OUT_DIR / "SM_ApexChapel.glb"
    bpy.ops.export_scene.gltf(
        filepath=str(glb_path),
        use_selection=True,
        export_format="GLB",
        export_image_format="NONE",
        export_yup=True,
    )
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT_DIR / "Chapel.blend"), compress=True)
    xs = [v[0] for v in verts]
    ys = [v[1] for v in verts]
    zs = [v[2] for v in verts]
    print(f"CHAPEL EXPORT {glb_path}")
    print(f"CHAPEL BOUNDS X[{min(xs):.2f},{max(xs):.2f}] Y[{min(ys):.2f},{max(ys):.2f}] Z[{min(zs):.2f},{max(zs):.2f}]")


if __name__ == "__main__":
    builder = Builder()
    build_chapel(builder)
    export_asset(builder)
