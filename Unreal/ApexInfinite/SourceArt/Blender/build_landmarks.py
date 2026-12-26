"""Build original scenic landmark assets for the ApexInfinite worlds.

Run headless with Blender 5.2 LTS:
  D:\\blender\\blender.exe -b --factory-startup -P Unreal/ApexInfinite/SourceArt/Blender/build_landmarks.py

Outputs:
  SourceArt/Landmarks/SM_Apex*.glb  (one GLB per landmark; imported by Content/Python/build_landmarks_assets.py)
  SourceArt/Landmarks/Landmarks.blend (editable source library)

Conventions: metres; local +X along traffic direction, local +Y = road-right, local Z up.
Buildings face local -Y (the road) when placed on right-hand roadside sites.
"""
from math import atan2, cos, pi, radians, sin, sqrt
from pathlib import Path
import random

import bpy

HERE = Path(__file__).resolve().parent
OUT_DIR = HERE.parent / "Landmarks"
OUT_DIR.mkdir(parents=True, exist_ok=True)

MATERIALS = [
    "stone", "trim", "slate", "copper", "timber", "iron", "gold", "glass",
    "lantern", "gravel", "ivy", "shadow",
    "vermilion", "plaster", "kawara", "sandstone", "corrugated", "window",
    "sign", "vending", "chrome", "cream", "teal", "rust", "glowblue", "glowred", "carglass",
    "mirror", "water", "palm", "palmleaf", "palmbark", "palmdead", "reed",
]
MID = {name: i for i, name in enumerate(MATERIALS)}
TILE = {
    "stone": 2.4, "trim": 1.6, "slate": 2.2, "copper": 1.1, "timber": 1.1,
    "iron": 0.8, "gold": 0.6, "glass": 0.62, "lantern": 0.5, "gravel": 1.6,
    "ivy": 1.0, "shadow": 2.0, "vermilion": 1.2, "plaster": 2.2, "kawara": 1.2,
    "sandstone": 4.0, "corrugated": 1.5, "window": 1.0, "sign": 1.0, "vending": 1.0,
    "chrome": 0.8, "cream": 1.2, "teal": 1.2, "rust": 1.5, "glowblue": 0.5,
    "glowred": 0.5, "carglass": 1.0,
    "mirror": 0.8, "water": 2.4, "palm": 1.0, "palmleaf": 1.0, "palmbark": 1.0,
    "palmdead": 1.0, "reed": 1.0,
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
        self.verts.extend(tuple(float(c) for c in p) for p in pts)
        self.faces.append(tuple(range(base, base + len(pts))))
        self.uvs.append(tuple((float(uv[0]), float(uv[1])) for uv in uvs))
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
        pts = [tuple(float(c) for c in p) for p in pts]
        n = self._newell(pts)
        if outward is not None:
            if n[0] * outward[0] + n[1] * outward[1] + n[2] * outward[2] < 0.0:
                pts.reverse()
                if uvs is not None:
                    uvs = list(uvs)[::-1]
                if smooth:
                    pass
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

    def prism(self, ring0, ring1, mat, tile=None, caps=(True, True), smooth=False):
        if tile is None:
            tile = TILE[mat]
        all_pts = list(ring0) + list(ring1)
        c = [sum(p[i] for p in all_pts) / len(all_pts) for i in range(3)]
        n = len(ring0)
        for i in range(n):
            j = (i + 1) % n
            pts = [ring0[i], ring0[j], ring1[j], ring1[i]]
            mid = [sum(p[k] for p in pts) / 4.0 - c[k] for k in range(3)]
            self.poly(pts, mat, tile, None, mid, smooth=smooth)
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
                uvs = [(i / sides * circ / tile, 0), ((i + 1) / sides * circ / tile, 0),
                       ((i + 1) / sides * circ / tile, (z1 - z0) / tile), (i / sides * circ / tile, (z1 - z0) / tile)]
                out = (cos((a0 + a1) * 0.5), sin((a0 + a1) * 0.5), 0.0)
                self.poly([p0, p1, q1, q0], mat, tile, uvs, out, smooth=smooth)
            else:
                apex = (cx, cy, z1)
                uvs = [(i / sides * circ / tile, 0), ((i + 1) / sides * circ / tile, 0),
                       ((i + 0.5) / sides * circ / tile, (z1 - z0) / tile)]
                out = (cos((a0 + a1) * 0.5), sin((a0 + a1) * 0.5), 0.4)
                self.poly([p0, p1, apex], mat, tile, uvs, out, smooth=smooth)
        if caps[1] and r1 > 1e-4:
            ring = [(cx + r1 * cos(phase + 2 * pi * i / sides), cy + r1 * sin(phase + 2 * pi * i / sides), z1)
                    for i in range(sides)]
            self.poly(ring, mat, tile, None, (0, 0, 1))
        if caps[0] and r0 > 1e-4:
            ring = [(cx + r0 * cos(phase + 2 * pi * i / sides), cy + r0 * sin(phase + 2 * pi * i / sides), z0)
                    for i in range(sides)]
            self.poly(list(reversed(ring)), mat, tile, None, (0, 0, -1))

    def rod(self, a, b, r, sides, mat, tile=None, caps=(True, True), smooth=True):
        if tile is None:
            tile = TILE[mat]
        ax, ay, az = a
        bx, by, bz = b
        dx, dy, dz = bx - ax, by - ay, bz - az
        length = sqrt(dx * dx + dy * dy + dz * dz)
        if length < 1e-6:
            return
        if abs(dx) < 1e-6 and abs(dy) < 1e-6:
            ux, uy = 1.0, 0.0
        else:
            l = sqrt(dx * dx + dy * dy)
            ux, uy = -dy / l, dx / l
        # Build an orthonormal basis around direction.
        d = (dx / length, dy / length, dz / length)
        ref = (ux, uy, 0.0)
        v = (d[1] * ref[2] - d[2] * ref[1], d[2] * ref[0] - d[0] * ref[2], d[0] * ref[1] - d[1] * ref[0])
        if abs(v[0]) + abs(v[1]) + abs(v[2]) < 1e-5:
            ref = (0.0, 1.0, 0.0)
            v = (d[1] * ref[2] - d[2] * ref[1], d[2] * ref[0] - d[0] * ref[2], d[0] * ref[1] - d[1] * ref[0])
        vl = max(1e-6, sqrt(v[0] ** 2 + v[1] ** 2 + v[2] ** 2))
        v = (v[0] / vl, v[1] / vl, v[2] / vl)
        w = (d[1] * v[2] - d[2] * v[1], d[2] * v[0] - d[0] * v[2], d[0] * v[1] - d[1] * v[0])
        ring0 = []
        ring1 = []
        for i in range(sides):
            ang = 2.0 * pi * i / sides
            cx = r * cos(ang) * v[0] + r * sin(ang) * w[0]
            cy = r * cos(ang) * v[1] + r * sin(ang) * w[1]
            cz = r * cos(ang) * v[2] + r * sin(ang) * w[2]
            ring0.append((ax + cx, ay + cy, az + cz))
            ring1.append((bx + cx, by + cy, bz + cz))
        circ = 2.0 * pi * r
        for i in range(sides):
            j = (i + 1) % sides
            pts = [ring0[i], ring0[j], ring1[j], ring1[i]]
            uvs = [(i / sides * circ / tile, 0.0), ((i + 1) / sides * circ / tile, 0.0),
                   ((i + 1) / sides * circ / tile, length / tile), (i / sides * circ / tile, length / tile)]
            mid = (pts[0][0] + pts[1][0] - ax - bx, pts[0][1] + pts[1][1] - ay - by, pts[0][2] + pts[1][2] - az - bz)
            self.poly(pts, mat, tile, uvs, mid, smooth=smooth)
        if caps[0]:
            self.poly(list(reversed(ring0)), mat, tile, None, (-d[0], -d[1], -d[2]))
        if caps[1]:
            self.poly(ring1, mat, tile, None, d)

    def sphere(self, cx, cy, cz, rx, ry, rz, mat, seg=10, rings=6, smooth=True):
        tile = TILE[mat]
        for r in range(rings):
            t0 = pi * r / rings
            t1 = pi * (r + 1) / rings
            for s in range(seg):
                a0 = 2 * pi * s / seg
                a1 = 2 * pi * (s + 1) / seg
                def P(t, a):
                    return (cx + rx * sin(t) * cos(a), cy + ry * sin(t) * sin(a), cz + rz * cos(t))
                p00, p01 = P(t0, a0), P(t0, a1)
                p10, p11 = P(t1, a0), P(t1, a1)
                pts = [p00, p01, p11, p10]
                # UV cell locally on sphere
                uvs = [(s / seg * 2.0, r / rings), ((s + 1) / seg * 2.0, r / rings),
                       ((s + 1) / seg * 2.0, (r + 1) / rings), (s / seg * 2.0, (r + 1) / rings)]
                mid = ((p00[0] + p11[0]) * 0.5 - cx, (p00[1] + p11[1]) * 0.5 - cy, (p00[2] + p11[2]) * 0.5 - cz)
                if r == 0:
                    self.poly([p00, p11, p10], mat, tile, [uvs[0], uvs[2], uvs[3]], mid, smooth=smooth)
                elif r == rings - 1:
                    self.poly([p00, p01, p11], mat, tile, [uvs[0], uvs[1], uvs[2]], mid, smooth=smooth)
                else:
                    self.poly(pts, mat, tile, uvs, mid, smooth=smooth)


# ---------------------------------------------------------------------------
# Generic helper functions
# ---------------------------------------------------------------------------
def merge_builder(dst, src, dx=0.0, dy=0.0, dz=0.0, yaw=0.0, scale=1.0, mirror_y=False):
    ca, sa = cos(yaw), sin(yaw)
    for pts, uvs, mat, sm in zip(src.verts, src.faces, src.uvs, src.smooth):
        # src.verts is flat; faces index into it
        pass
    # The loop above is replaced by face-level iteration below.
    for face, fuvs, mat_idx, sm in zip(src.faces, src.uvs, src.mats, src.smooth):
        out_pts = []
        for idx in face:
            x, y, z = src.verts[idx]
            if mirror_y:
                y = -y
            x *= scale; y *= scale; z *= scale
            rx = x * ca - y * sa
            ry = x * sa + y * ca
            out_pts.append((rx + dx, ry + dy, z + dz))
        out_uvs = list(fuvs)[::-1] if mirror_y else list(fuvs)
        out_pts = out_pts[::-1] if mirror_y else out_pts
        dst.poly(out_pts, MATERIALS[mat_idx], uvs=out_uvs, smooth=sm)


def sign_panel(b, bl, br, tr, tl, cell_x, cell_y, mat="sign"):
    """Quad with 0..1 atlas cell mapped top-up, facing viewer for CCW bl,br,tr,tl."""
    u0 = cell_x / 4.0
    u1 = (cell_x + 1) / 4.0
    v0 = cell_y / 4.0
    v1 = (cell_y + 1) / 4.0
    # Image top row maps to top edge (v0) following chapel ivy card convention.
    b.quad(bl, br, tr, tl, mat, 1.0,
           [(u0, v1), (u1, v1), (u1, v0), (u0, v0)], None)


def window_quad(b, bl, br, tr, tl):
    b.quad(bl, br, tr, tl, "window", 1.0,
           [(0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0)], None)


def sign_box_y(b, cx, y, width, z0, z1, cell_x, cell_y, thickness=0.10, back_mat="timber", emit_mat="sign"):
    """Signboard facing -Y at front face y (and optionally readable from -X side)."""
    u0, u1 = cell_x / 4.0, (cell_x + 1) / 4.0
    # Atlas rows run top-down; Blender UV v runs bottom-up.
    vb, vt = 1.0 - (cell_y + 1) / 4.0, 1.0 - cell_y / 4.0
    x0, x1 = cx - width * 0.5, cx + width * 0.5
    b.box(x0, x1, y, y + thickness, z0, z1, back_mat, 1.0)
    yf = y - 0.012
    # UE left-handed view from -Y: +X is the viewer's left edge.
    p_bl = (x0, yf, z0)
    p_br = (x1, yf, z0)
    p_tr = (x1, yf, z1)
    p_tl = (x0, yf, z1)
    b.quad(p_bl, p_br, p_tr, p_tl, emit_mat, 1.0,
           [(u1, vb), (u0, vb), (u0, vt), (u1, vt)], None)


def sign_box_x(b, x, cy, width, z0, z1, cell_x, cell_y, thickness=0.10, back_mat="iron", emit_mat="sign"):
    """Signboard facing -X (towards an approaching driver travelling +X)."""
    u0, u1 = cell_x / 4.0, (cell_x + 1) / 4.0
    vb, vt = 1.0 - (cell_y + 1) / 4.0, 1.0 - cell_y / 4.0
    y0, y1 = cy - width * 0.5, cy + width * 0.5
    b.box(x, x + thickness, y0, y1, z0, z1, back_mat, 1.0)
    xf = x - 0.012
    # UE left-handed view from -X: +Y is the viewer's right edge.
    p_bl = (xf, y1, z0)
    p_br = (xf, y0, z0)
    p_tr = (xf, y0, z1)
    p_tl = (xf, y1, z1)
    b.quad(p_bl, p_br, p_tr, p_tl, emit_mat, 1.0,
           [(u1, vb), (u0, vb), (u0, vt), (u1, vt)], None)


def gable_roof(b, x0, x1, y0, y1, ze, zr, mat="slate", overhang=0.5, thickness=0.18, ridge_axis="x"):
    """Gable roof with ridge along X or Y, overhang and thin fascia."""
    if ridge_axis == "x":
        xa, xb = x0 - overhang * 0.4, x1 + overhang * 0.4
        ya, yb = y0 - overhang, y1 + overhang
        # left slope (y0 side) and right slope (y1 side)
        for side, ye in ((-1, ya), (1, yb)):
            # top surface and underside
            ridge = ((x0 + x1) * 0.5, (y0 + y1) * 0.5, zr)
            e0 = (xa, ye, ze)
            e1 = (xb, ye, ze)
            r0 = (xa, (y0 + y1) * 0.5, zr)
            r1 = (xb, (y0 + y1) * 0.5, zr)
            if side < 0:
                b.quad(e0, e1, r1, r0, mat, outward=(0, -1, 1))
                b.quad((e0[0], e0[1], e0[2] - thickness), (e1[0], e1[1], e1[2] - thickness),
                       (r1[0], r1[1], r1[2] - thickness), (r0[0], r0[1], r0[2] - thickness), mat, outward=(0, 1, -1))
            else:
                b.quad(e1, e0, r0, r1, mat, outward=(0, 1, 1))
                b.quad((e1[0], e1[1], e1[2] - thickness), (e0[0], e0[1], e0[2] - thickness),
                       (r0[0], r0[1], r0[2] - thickness), (r1[0], r1[1], r1[2] - thickness), mat, outward=(0, -1, -1))
            # eave fascia
            b.box(min(e0[0], e1[0]), max(e0[0], e1[0]), ye - 0.06, ye + 0.06, ze - thickness, ze + 0.04, mat, 1.2)
        # gable end triangles
        for xg, out in ((x0, (-1, 0, 0)), (x1, (1, 0, 0))):
            b.tri((xg, y0, ze), (xg, y1, ze), (xg, (y0 + y1) * 0.5, zr), mat, outward=out)
        # ridge cap
        b.box(xa, xb, (y0 + y1) * 0.5 - 0.16, (y0 + y1) * 0.5 + 0.16, zr - 0.05, zr + 0.18, mat, 1.2)
    else:
        ya, yb = y0 - overhang * 0.4, y1 + overhang * 0.4
        xa, xb = x0 - overhang, x1 + overhang
        for side, xe in ((-1, xa), (1, xb)):
            e0 = (xe, ya, ze)
            e1 = (xe, yb, ze)
            r0 = ((x0 + x1) * 0.5, ya, zr)
            r1 = ((x0 + x1) * 0.5, yb, zr)
            if side < 0:
                b.quad(e1, e0, r0, r1, mat, outward=(-1, 0, 1))
                b.quad((e1[0], e1[1], e1[2] - thickness), (e0[0], e0[1], e0[2] - thickness),
                       (r0[0], r0[1], r0[2] - thickness), (r1[0], r1[1], r1[2] - thickness), mat, outward=(1, 0, -1))
            else:
                b.quad(e0, e1, r1, r0, mat, outward=(1, 0, 1))
                b.quad((e0[0], e0[1], e0[2] - thickness), (e1[0], e1[1], e1[2] - thickness),
                       (r1[0], r1[1], r1[2] - thickness), (r0[0], r0[1], r0[2] - thickness), mat, outward=(-1, 0, -1))
            b.box(xe - 0.06, xe + 0.06, min(e0[1], e1[1]), max(e0[1], e1[1]), ze - thickness, ze + 0.04, mat, 1.2)
        for yg, out in ((y0, (0, -1, 0)), (y1, (0, 1, 0))):
            b.tri((x0, yg, ze), (x1, yg, ze), ((x0 + x1) * 0.5, yg, zr), mat, outward=out)
        b.box((x0 + x1) * 0.5 - 0.16, (x0 + x1) * 0.5 + 0.16, ya, yb, zr - 0.05, zr + 0.18, mat, 1.2)


def lantern(b, x, y, z0, height=2.4, post_mat="iron", arm_x=0.0):
    b.box(x - 0.15, x + 0.15, y - 0.15, y + 0.15, z0 - 0.2, z0 + 0.25, post_mat, 0.8)
    b.rod((x, y, z0 + 0.25), (x + arm_x, y, z0 + height), 0.05, 8, post_mat)
    hx = x + arm_x
    hz = z0 + height
    b.box(hx - 0.20, hx + 0.20, y - 0.20, y + 0.20, hz - 0.06, hz + 0.02, post_mat, 0.8)
    b.box(hx - 0.16, hx + 0.16, y - 0.16, y + 0.16, hz + 0.0, hz + 0.36, "lantern", 0.5)
    b.box(hx - 0.20, hx + 0.20, y - 0.20, y + 0.20, hz + 0.34, hz + 0.42, post_mat, 0.8)
    b.cone(hx, y, hz + 0.42, hz + 0.72, 0.26, 0.02, 4, "copper", phase=pi / 4, tile=1.1)
    b.rod((hx, y, hz + 0.72), (hx, y, hz + 0.86), 0.025, 6, "iron")


def stone_lantern(b, x, y, z0, scale=1.0):
    s = scale
    b.box(x - 0.34 * s, x + 0.34 * s, y - 0.34 * s, y + 0.34 * s, z0 - 0.6 * s, z0 + 0.16 * s, "stone", 1.6)
    b.cone(x, y, z0 + 0.16 * s, z0 + 0.32 * s, 0.30 * s, 0.16 * s, 6, "trim", phase=pi / 6, caps=(False, True), tile=1.6)
    b.cone(x, y, z0 + 0.32 * s, z0 + 1.10 * s, 0.13 * s, 0.11 * s, 8, "trim", tile=1.6, caps=(False, False))
    b.box(x - 0.28 * s, x + 0.28 * s, y - 0.28 * s, y + 0.28 * s, z0 + 1.10 * s, z0 + 1.24 * s, "trim", 1.6)
    # glowing fire box
    b.box(x - 0.17 * s, x + 0.17 * s, y - 0.17 * s, y + 0.17 * s, z0 + 1.24 * s, z0 + 1.58 * s, "lantern", 0.5)
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.box(x + sx * 0.19 * s - 0.03 * s, x + sx * 0.19 * s + 0.03 * s,
                  y + sy * 0.19 * s - 0.03 * s, y + sy * 0.19 * s + 0.03 * s,
                  z0 + 1.20 * s, z0 + 1.62 * s, "stone", 1.6)
    # stone roof cap
    b.cone(x, y, z0 + 1.60 * s, z0 + 1.92 * s, 0.44 * s, 0.05 * s, 4, "stone", phase=pi / 4, tile=1.6, caps=(True, True))
    b.sphere(x, y, z0 + 1.98 * s, 0.10 * s, 0.10 * s, 0.10 * s, "trim", 8, 4)


def ivy_card(b, cx, cy, z0, w, h, yaw, tilt=0.0):
    ca, sa = cos(yaw), sin(yaw)
    def P(u, z, l=0.0):
        yy = l + tilt * z
        return (cx + u * ca - yy * sa, cy + u * sa + yy * ca, z0 + z)
    pts = [P(-w * 0.5, 0.0), P(w * 0.5, 0.0), P(w * 0.5, h), P(-w * 0.5, h)]
    b.quad(pts[0], pts[1], pts[2], pts[3], "ivy", 1.0, [(0, 1), (1, 1), (1, 0), (0, 0)], None)


def shrub(b, cx, cy, z0, size, rng):
    cards = 4 + int(rng.random() * 2)
    for i in range(cards):
        yaw = i * pi / cards + rng.uniform(-0.22, 0.22)
        w = size * rng.uniform(0.85, 1.18)
        h = size * rng.uniform(0.8, 1.12)
        ivy_card(b, cx + rng.uniform(-0.2, 0.2) * size, cy + rng.uniform(-0.2, 0.2) * size,
                 z0 - 0.15, w, h, yaw, tilt=rng.uniform(-0.16, 0.16))


def bench(b, cx, cy, z0, length=1.8, yaw=0.0, mat="timber"):
    ca, sa = cos(yaw), sin(yaw)
    def P(u, v, z):
        return (cx + u * ca - v * sa, cy + u * sa + v * ca, z0 + z)
    # seat slats
    for v in (-0.18, 0.0, 0.18):
        b.poly([P(-length * 0.5, v - 0.07, 0.46), P(length * 0.5, v - 0.07, 0.46),
                P(length * 0.5, v + 0.07, 0.46), P(-length * 0.5, v + 0.07, 0.46)], mat, outward=(0, 0, 1))
    for u in (-length * 0.42, length * 0.42):
        b.box(cx + u - 0.08, cx + u + 0.08, cy - 0.22, cy + 0.22, z0 - 0.1, z0 + 0.44, "iron", 0.8)
        b.box(cx + u - 0.06, cx + u + 0.06, cy + 0.20, cy + 0.30, z0 + 0.44, z0 + 0.98, "iron", 0.8)
    # backrest slats
    b.box(cx - length * 0.5, cx + length * 0.5, cy + 0.24, cy + 0.32, z0 + 0.62, z0 + 0.76, mat, 1.1)
    b.box(cx - length * 0.5, cx + length * 0.5, cy + 0.24, cy + 0.32, z0 + 0.88, z0 + 1.00, mat, 1.1)


def rock_blob(b, cx, cy, cz, rx, ry, rz, mat="sandstone", seed=1, seg=9, rings=5):
    rng = random.Random(seed)
    # Low-poly noisy sphere with smooth shading.
    grid = []
    for r in range(rings + 1):
        theta = pi * r / rings
        row = []
        for s in range(seg):
            phi = 2 * pi * s / seg
            jitter = 0.82 + 0.34 * rng.random()
            x = cx + rx * sin(theta) * cos(phi) * jitter
            y = cy + ry * sin(theta) * sin(phi) * jitter
            z = cz + rz * cos(theta) * (0.85 + 0.25 * rng.random())
            row.append((x, y, z))
        grid.append(row)
    tile = TILE[mat]
    def uv(p):
        return (p[0] / tile, p[2] / tile)
    for r in range(rings):
        for s in range(seg):
            s1 = (s + 1) % seg
            a, bb, c, d = grid[r][s], grid[r][s1], grid[r + 1][s1], grid[r + 1][s]
            if r == 0:
                b.poly([a, c, d], mat, tile, [uv(a), uv(c), uv(d)], outward=(a[0] - cx, a[1] - cy, a[2] - cz), smooth=True)
            elif r == rings - 1:
                b.poly([a, bb, c], mat, tile, [uv(a), uv(bb), uv(c)], outward=(a[0] - cx, a[1] - cy, a[2] - cz), smooth=True)
            else:
                mid = ((a[0] + c[0]) * 0.5 - cx, (a[1] + c[1]) * 0.5 - cy, (a[2] + c[2]) * 0.5 - cz)
                b.poly([a, bb, c, d], mat, tile, [uv(a), uv(bb), uv(c), uv(d)], outward=mid, smooth=True)


def _fbm2(x, y, seed=0.0):
    """Smooth deterministic pseudo-noise in roughly [-1, 1] used for eroded rock shapes."""
    return (sin(x * 1.7 + y * 0.9 + seed) * 0.42 + sin(x * 3.1 - y * 2.3 + seed * 1.7) * 0.27
            + sin(x * 6.2 + y * 4.7 + seed * 2.3) * 0.18 + sin(x * 11.3 - y * 8.9 + seed * 3.1) * 0.13)


def boulder(b, cx, cy, cz, rx, ry, rz, mat="sandstone", seed=1, seg=10, rings=6, rough=0.24, strata=0.0):
    """Coherent eroded boulder / talus slab (no per-vertex salt-and-pepper jitter)."""
    grid = []
    phase = seed * 0.731
    for r in range(rings + 1):
        theta = pi * r / rings
        row = []
        for s in range(seg):
            phi = 2 * pi * s / seg
            nx = sin(theta) * cos(phi)
            ny = sin(theta) * sin(phi)
            nz = cos(theta)
            n1 = _fbm2(phi * 2.1 + phase, theta * 2.5 + phase * 0.6, seed * 0.37)
            n2 = _fbm2(phi * 4.3 - phase, theta * 5.1, seed * 0.91)
            k = 1.0 + rough * (0.72 * n1 + 0.28 * n2)
            if strata > 0.0:
                k *= 1.0 + strata * sin((cz + rz * nz) * 1.8 + phi * 0.7 + phase)
            # flat-ish base so the boulder beds into the ground
            zz = nz if nz > 0.0 else nz * 0.72
            row.append((cx + rx * nx * k, cy + ry * ny * k, cz + rz * zz * k))
        grid.append(row)
    tile = TILE[mat]
    def uvp(p):
        return (p[0] / tile, p[2] / tile)
    for r in range(rings):
        for s in range(seg):
            s1 = (s + 1) % seg
            p00, p01, p10, p11 = grid[r][s], grid[r][s1], grid[r + 1][s], grid[r + 1][s1]
            mid = ((p00[0] + p11[0]) * 0.5 - cx, (p00[1] + p11[1]) * 0.5 - cy, (p00[2] + p11[2]) * 0.5 - cz)
            if r == 0:
                b.poly([p00, p10, p11], mat, tile, [uvp(p00), uvp(p10), uvp(p11)], outward=mid, smooth=True)
            elif r == rings - 1:
                b.poly([p00, p01, p11], mat, tile, [uvp(p00), uvp(p01), uvp(p11)], outward=mid, smooth=True)
            else:
                b.poly([p00, p01, p11, p10], mat, tile, [uvp(p00), uvp(p01), uvp(p11), uvp(p10)], outward=mid, smooth=True)


# ---------------------------------------------------------------------------
# Vehicle props (original designs inspired by classic touring coupes)
# ---------------------------------------------------------------------------
def add_retro_coupe(b, paint="cream", accent="vermilion"):
    """Original 1960s fastback touring coupe, front toward +X, about 4.2 m long."""
    stations = [
        (-2.08, 0.62, 0.36, 0.78), (-1.95, 0.72, 0.28, 0.90), (-1.65, 0.78, 0.24, 0.96),
        (-1.00, 0.80, 0.22, 0.98), (-0.10, 0.80, 0.22, 0.99), (0.75, 0.79, 0.23, 0.97),
        (1.45, 0.76, 0.25, 0.92), (1.90, 0.71, 0.28, 0.84), (2.10, 0.62, 0.33, 0.74),
    ]
    rings = []
    for x, w, zb, zt in stations:
        rings.append([
            (x, -w * 0.82, zb), (x, -w, zb + 0.08), (x, -w, zt - 0.10), (x, -w * 0.70, zt),
            (x, w * 0.70, zt), (x, w, zt - 0.10), (x, w, zb + 0.08), (x, w * 0.82, zb),
        ])
    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        for k in range(8):
            j = (k + 1) % 8
            pts = [r0[k], r0[j], r1[j], r1[k]]
            # outward using center of body
            cx = (pts[0][0] + pts[2][0]) * 0.5
            cy = (pts[0][1] + pts[2][1]) * 0.5
            cz = (pts[0][2] + pts[2][2]) * 0.5
            out = (0.0, cy, cz - 0.62)
            b.poly(pts, paint, 1.2, None, out, smooth=True)
    b.poly(list(reversed(rings[0])), paint, 1.2, None, (-1, 0, 0), smooth=False)
    b.poly(rings[-1], paint, 1.2, None, (1, 0, 0), smooth=False)
    # lower side chrome trim strip
    for side in (-1, 1):
        b.box(-1.78, 1.84, side * 0.795 - 0.025, side * 0.795 + 0.025, 0.58, 0.66, "chrome", 0.8)
    # cabin greenhouse and roof (fastback)
    cab = [
        (-1.22, 0.60, 0.96, 0.96), (-0.92, 0.63, 0.96, 1.34), (-0.25, 0.66, 0.96, 1.39),
        (0.35, 0.64, 0.96, 1.36), (0.72, 0.56, 0.96, 0.96),
    ]
    # build roof/paint shell
    for i in range(len(cab) - 1):
        x0, w0, zb0, zt0 = cab[i]; x1, w1, zb1, zt1 = cab[i + 1]
        b.poly([(x0, -w0, zt0), (x0, w0, zt0), (x1, w1, zt1), (x1, -w1, zt1)], paint, 1.2,
               None, (0, 0, 1), smooth=False)
        # side glass pillars/glass (dark glass) for side panes between beltline and roof
        for side in (-1, 1):
            pts = [(x0, side * w0, zb0), (x0, side * w0, zt0), (x1, side * w1, zt1), (x1, side * w1, zb1)]
            if i == 0:
                mat = "carglass"
            elif i == len(cab) - 2:
                mat = "carglass"
            else:
                mat = "carglass"
            b.poly(pts, mat, 1.0, None, (0, side, 0), smooth=False)
        # chrome window trim along roof edge
        for side in (-1, 1):
            b.rod((x0, side * w0, zt0 + 0.01), (x1, side * w1, zt1 + 0.01), 0.018, 6, "chrome")
    # windshield & rear glass (sloped planes) framed in chrome
    b.poly([(0.72, -0.56, 0.98), (0.72, 0.56, 0.98), (0.35, 0.63, 1.34), (0.35, -0.63, 1.34)],
           "carglass", 1.0, None, (1, 0, 0.6))
    b.poly([(-1.22, 0.60, 0.98), (-0.92, 0.62, 1.33), (-0.92, -0.62, 1.33), (-1.22, -0.60, 0.98)],
           "carglass", 1.0, None, (-1, 0, 0.6))
    for side in (-1, 1):
        b.rod((0.74, side * 0.57, 0.97), (0.36, side * 0.64, 1.35), 0.022, 6, "chrome")
        b.rod((-1.24, side * 0.61, 0.97), (-0.93, side * 0.63, 1.34), 0.022, 6, "chrome")
    # door seam lines / handles
    for side in (-1, 1):
        b.box(-0.28, 0.22, side * 0.805 - 0.018, side * 0.805 + 0.018, 0.72, 0.78, "chrome", 0.8)
        b.rod((0.20, side * 0.81, 0.95), (0.20, side * 0.81, 0.34), 0.014, 5, "shadow")
        b.rod((-0.72, side * 0.81, 0.95), (-0.72, side * 0.81, 0.34), 0.014, 5, "shadow")
    # front chrome bumper & grille
    b.box(2.02, 2.18, -0.80, 0.80, 0.36, 0.47, "chrome", 0.8)
    b.box(2.04, 2.15, -0.56, 0.56, 0.48, 0.70, "iron", 0.8)
    for y in (-0.40, -0.20, 0.0, 0.20, 0.40):
        b.box(2.135, 2.18, y - 0.028, y + 0.028, 0.49, 0.69, "chrome", 0.8)
    # round headlights in chrome bezels
    for side in (-1, 1):
        b.cone(2.06, side * 0.58, 0.78, 0.80, 0.17, 0.17, 12, "chrome", caps=(False, True))
        b.cone(2.075, side * 0.58, 0.78, 0.82, 0.13, 0.13, 12, "lantern", caps=(False, True))
        b.box(2.02, 2.15, side * 0.76 - 0.11, side * 0.76 + 0.11, 0.70, 0.84, "chrome", 0.8)
    # tail lights & rear bumper, exhaust
    b.box(-2.20, -2.05, -0.78, 0.78, 0.35, 0.46, "chrome", 0.8)
    for side in (-1, 1):
        b.box(-2.13, -2.07, side * 0.48 - 0.17, side * 0.48 + 0.17, 0.64, 0.76, "glowred", 0.5)
        b.box(-2.13, -2.06, side * 0.55 - 0.08, side * 0.55 + 0.08, 0.50, 0.58, "chrome", 0.8)
    b.rod((-2.05, -0.38, 0.27), (-2.35, -0.38, 0.25), 0.05, 8, "chrome")
    # racing stripe on hood/roof
    b.poly([(2.18, -0.14, 0.755), (2.18, 0.14, 0.755), (0.45, 0.13, 1.00), (0.45, -0.13, 1.00)],
           accent, 1.0, None, (0, 0, 1))
    # wheels (steel wheels, whitewall, chrome hubcap)
    for wx in (-1.28, 1.30):
        for side in (-1, 1):
            wy = side * 0.74
            # wheel arch shadow disc
            b.cone(wx, side * 0.795, 0.0, 0.02, 0.36, 0.36, 16, "shadow", caps=(False, True)) if False else None
            # tire outer cylinder along Y
            b.rod((wx, wy - side * 0.11, 0.34), (wx, wy + side * 0.11, 0.34), 0.35, 18, "shadow")
            # whitewall ring & chrome hubcap
            b.rod((wx, wy + side * 0.105, 0.34), (wx, wy + side * 0.125, 0.34), 0.25, 16, "cream")
            b.rod((wx, wy + side * 0.12, 0.34), (wx, wy + side * 0.155, 0.34), 0.13, 14, "chrome")
            b.rod((wx, wy + side * 0.145, 0.34), (wx, wy + side * 0.175, 0.34), 0.045, 8, "iron")
            # wheel arch trim arc (simple chrome strip above wheel)
            for k in range(5):
                ang = pi * (0.15 + 0.175 * k)
                yy = side * 0.806
                ax0 = wx + 0.42 * cos(ang)
                az0 = 0.34 + 0.42 * sin(ang)
                ax1 = wx + 0.42 * cos(ang + 0.17)
                az1 = 0.34 + 0.42 * sin(ang + 0.17)
                b.rod((ax0, yy, az0), (ax1, yy, az1), 0.026, 6, "chrome")
    # side mirrors
    for side in (-1, 1):
        b.rod((0.55, side * 0.72, 1.02), (0.50, side * 0.91, 1.10), 0.02, 6, "chrome")
        b.box(0.46, 0.58, side * 0.89 - 0.04, side * 0.89 + 0.04, 1.07, 1.17, "chrome", 0.8)
    # interior hint: seats, steering wheel, dashboard
    b.box(-0.55, 0.15, -0.45, 0.45, 0.95, 1.02, "shadow", 1.0)
    for side in (-1, 1):
        b.box(-0.34, 0.05, side * 0.31 - 0.22, side * 0.31 + 0.22, 1.0, 1.30, "timber", 0.8)
        b.box(-0.48, -0.30, side * 0.31 - 0.22, side * 0.31 + 0.22, 1.02, 1.36, "timber", 0.8)
    b.rod((0.62, 0.31, 1.03), (0.48, 0.31, 1.20), 0.03, 6, "shadow")
    b.rod((0.48, 0.31, 1.20), (0.52, 0.16, 1.20), 0.028, 6, "shadow")
    b.rod((0.48, 0.31, 1.20), (0.52, 0.46, 1.20), 0.028, 6, "shadow")
    # license plate
    b.box(-2.14, -2.12, -0.22, 0.22, 0.48, 0.60, "sign", 1.0)


def add_classic_roadster(b, paint="teal", accent="cream"):
    """Original 1960s American-style roadster with tail fins and chrome, front +X."""
    stations = [
        (-2.35, 0.68, 0.34, 0.82), (-2.15, 0.78, 0.26, 0.88), (-1.60, 0.84, 0.22, 0.90),
        (-0.90, 0.84, 0.20, 0.90), (0.10, 0.84, 0.20, 0.90), (0.95, 0.82, 0.21, 0.89),
        (1.65, 0.78, 0.23, 0.86), (2.15, 0.72, 0.26, 0.79), (2.35, 0.62, 0.31, 0.70),
    ]
    rings = []
    for x, w, zb, zt in stations:
        rings.append([
            (x, -w * 0.82, zb), (x, -w, zb + 0.07), (x, -w, zt - 0.08), (x, -w * 0.72, zt),
            (x, w * 0.72, zt), (x, w, zt - 0.08), (x, w, zb + 0.07), (x, w * 0.82, zb),
        ])
    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        for k in range(8):
            j = (k + 1) % 8
            pts = [r0[k], r0[j], r1[j], r1[k]]
            cy = (pts[0][1] + pts[2][1]) * 0.5
            cz = (pts[0][2] + pts[2][2]) * 0.5
            b.poly(pts, paint, 1.2, None, (0.0, cy, cz - 0.58), smooth=True)
    b.poly(list(reversed(rings[0])), paint, 1.2, None, (-1, 0, 0))
    b.poly(rings[-1], paint, 1.2, None, (1, 0, 0))
    # side two-tone cove panels
    for side in (-1, 1):
        b.poly([(-1.45, side * 0.845, 0.38), (1.30, side * 0.845, 0.38), (1.05, side * 0.845, 0.70), (-1.20, side * 0.845, 0.70)],
               accent, 1.2, None, (0, side, 0))
        b.rod((-1.55, side * 0.842, 0.77), (1.45, side * 0.842, 0.77), 0.022, 6, "chrome")
    # tail fins and rear deck
    for side in (-1, 1):
        b.poly([(-2.36, side * 0.68, 0.78), (-1.65, side * 0.84, 0.90), (-1.25, side * 0.38, 0.86), (-2.12, side * 0.38, 0.80)],
               paint, 1.2, None, (0, side, 1))
        b.poly([(-2.36, side * 0.68, 0.78), (-1.65, side * 0.84, 0.90), (-1.65, side * 0.84, 0.80), (-2.36, side * 0.68, 0.64)],
               paint, 1.2, None, (0, side, 0))
        b.box(-2.18, -2.08, side * 0.53 - 0.10, side * 0.53 + 0.10, 0.78, 0.88, "glowred", 0.5)
    # open cockpit with windscreen
    b.box(-1.05, 0.45, -0.68, 0.68, 0.86, 0.92, "shadow", 1.0)
    b.box(-1.10, 0.50, -0.73, -0.57, 0.86, 1.02, accent, 1.0)
    b.box(-1.10, 0.50, 0.57, 0.73, 0.86, 1.02, accent, 1.0)
    b.box(0.46, 0.55, -0.67, 0.67, 0.86, 0.98, accent, 1.0)
    # windshield frame & glass
    b.poly([(0.48, -0.62, 0.95), (0.48, 0.62, 0.95), (0.30, 0.58, 1.34), (0.30, -0.58, 1.34)],
           "carglass", 1.0, None, (1, 0, 0.6))
    for side in (-1, 1):
        b.rod((0.48, side * 0.62, 0.94), (0.30, side * 0.58, 1.35), 0.022, 6, "chrome")
    b.rod((0.30, -0.58, 1.35), (0.30, 0.58, 1.35), 0.022, 6, "chrome")
    # seats & steering wheel
    for side in (-1, 1):
        b.box(-0.62, -0.25, side * 0.30 - 0.24, side * 0.30 + 0.24, 0.92, 1.05, "cream", 1.0)
        b.box(-0.78, -0.60, side * 0.30 - 0.24, side * 0.30 + 0.24, 0.95, 1.32, "cream", 1.0)
    b.rod((0.34, 0.30, 0.94), (0.22, 0.30, 1.16), 0.03, 6, "shadow")
    b.rod((0.22, 0.30, 1.16), (0.25, 0.16, 1.16), 0.028, 6, "shadow")
    b.rod((0.22, 0.30, 1.16), (0.25, 0.44, 1.16), 0.028, 6, "shadow")
    # front chrome bumper with bullet tips, grille, quad headlights
    b.box(2.28, 2.46, -0.82, 0.82, 0.34, 0.46, "chrome", 0.8)
    for side in (-1, 1):
        b.sphere(2.44, side * 0.77, 0.40, 0.10, 0.15, 0.10, "chrome", 8, 4)
        b.cone(2.31, side * 0.55, 0.67, 0.70, 0.16, 0.16, 12, "chrome", caps=(False, True))
        b.cone(2.325, side * 0.55, 0.67, 0.72, 0.12, 0.12, 12, "lantern", caps=(False, True))
        b.cone(2.31, side * 0.23, 0.67, 0.70, 0.15, 0.15, 12, "chrome", caps=(False, True))
        b.cone(2.325, side * 0.23, 0.67, 0.72, 0.11, 0.11, 12, "lantern", caps=(False, True))
    b.box(2.30, 2.38, -0.48, 0.48, 0.47, 0.69, "iron", 0.8)
    for y in (-0.32, -0.16, 0.0, 0.16, 0.32):
        b.box(2.37, 2.40, y - 0.02, y + 0.02, 0.48, 0.68, "chrome", 0.8)
    # rear chrome bumper & exhaust
    b.box(-2.50, -2.33, -0.80, 0.80, 0.33, 0.45, "chrome", 0.8)
    for side in (-1, 1):
        b.sphere(-2.48, side * 0.75, 0.39, 0.10, 0.14, 0.10, "chrome", 8, 4)
    b.rod((-2.30, 0.40, 0.24), (-2.56, 0.40, 0.23), 0.05, 8, "chrome")
    # wheels
    for wx in (-1.48, 1.52):
        for side in (-1, 1):
            wy = side * 0.76
            b.rod((wx, wy - side * 0.115, 0.35), (wx, wy + side * 0.115, 0.35), 0.36, 18, "shadow")
            b.rod((wx, wy + side * 0.11, 0.35), (wx, wy + side * 0.13, 0.35), 0.26, 16, "cream")
            b.rod((wx, wy + side * 0.125, 0.35), (wx, wy + side * 0.16, 0.35), 0.13, 14, "chrome")
            for k in range(5):
                ang = 2 * pi * k / 5
                b.rod((wx, wy + side * 0.155, 0.35), (wx + 0.11 * cos(ang), wy + side * 0.155, 0.35 + 0.11 * sin(ang)),
                      0.018, 5, "chrome")
            for k in range(5):
                ang = pi * (0.15 + 0.175 * k)
                yy = side * 0.856
                ax0 = wx + 0.43 * cos(ang); az0 = 0.35 + 0.43 * sin(ang)
                ax1 = wx + 0.43 * cos(ang + 0.17); az1 = 0.35 + 0.43 * sin(ang + 0.17)
                b.rod((ax0, yy, az0), (ax1, yy, az1), 0.026, 6, "chrome")
    # side mirrors & antenna
    for side in (-1, 1):
        b.rod((0.70, side * 0.80, 0.90), (0.66, side * 0.96, 0.99), 0.018, 6, "chrome")
        b.sphere(0.64, side * 0.98, 1.00, 0.06, 0.04, 0.06, "chrome", 8, 4)
    b.rod((-1.15, -0.68, 0.90), (-1.35, -0.72, 1.75), 0.012, 5, "chrome")
    # hood ornament
    b.rod((2.02, 0.0, 0.80), (2.30, 0.0, 0.86), 0.022, 6, "chrome")
    b.sphere(2.31, 0.0, 0.87, 0.035, 0.035, 0.035, "chrome", 6, 4)


# ---------------------------------------------------------------------------
# 1. Torii gate over the road
# ---------------------------------------------------------------------------
def build_torii():
    b = Builder()
    # Asset origin at road centre, z=0 at road elevation. Pillars sit at y=+-7.6 m.
    pillar_y = 7.6
    base_z = -1.6
    for side in (-1, 1):
        y = side * pillar_y
        # Stone footing with a slight plinth
        b.box(-0.72, 0.72, y - 0.72, y + 0.72, base_z, 0.38, "stone", 1.8)
        b.box(-0.55, 0.55, y - 0.55, y + 0.55, 0.38, 0.72, "trim", 1.4)
        # Black lacquer base sleeve
        b.cone(0.0, y, 0.72, 1.42, 0.43, 0.39, 16, "shadow", tile=0.8, caps=(False, False))
        # Tapered vermilion pillar
        b.cone(0.0, y, 1.42, 6.15, 0.38, 0.31, 16, "vermilion", caps=(False, False))
        # Gold bands near top and bottom
        b.cone(0.0, y, 1.42, 1.54, 0.405, 0.40, 16, "gold", caps=(False, False))
        b.cone(0.0, y, 5.65, 5.82, 0.335, 0.325, 16, "gold", caps=(False, False))
        # Black top collar under tie beam
        b.cone(0.0, y, 6.15, 6.32, 0.33, 0.35, 16, "shadow", caps=(False, False))
    # Nuki tie beam (passes through pillars, extends past ends)
    b.box(-0.24, 0.24, -9.25, 9.25, 5.05, 5.55, "vermilion", 1.2)
    for side in (-1, 1):
        b.box(-0.28, 0.28, side * 9.25 - 0.12, side * 9.25 + 0.12, 4.98, 5.62, "shadow", 0.8)
        # Wedge struts (kusabi) locking nuki and shimaki
        b.prism([(-0.14, side * 6.55 - 0.12, 5.55), (0.14, side * 6.55 - 0.12, 5.55),
                 (0.14, side * 6.55 + 0.12, 5.55), (-0.14, side * 6.55 + 0.12, 5.55)],
                [(-0.10, side * 6.35 - 0.08, 6.30), (0.10, side * 6.35 - 0.08, 6.30),
                 (0.10, side * 6.35 + 0.08, 6.30), (-0.10, side * 6.35 + 0.08, 6.30)], "shadow", 0.8)
    # Shimaki (second beam) and curved kasagi (top lintel)
    b.box(-0.22, 0.22, -8.9, 8.9, 6.32, 6.66, "vermilion", 1.2)
    # Curved kasagi assembled from swept segments rising at ends.
    n_seg = 12
    hw = 9.7
    for i in range(n_seg):
        y0 = -hw + 2 * hw * i / n_seg
        y1 = -hw + 2 * hw * (i + 1) / n_seg
        def zc(y):
            t = abs(y) / hw
            return 6.78 + 0.58 * (t ** 3)
        z0 = zc(y0); z1 = zc(y1)
        for zz, col, half in ((0.0, "shadow", 0.30), (1.0, "shadow", 0.24)):
            pass
        # Main black roof-like kasagi: bottom vermilion band + black cap
        # Vermilion lower part
        b.poly([(-0.34, y0, z0 - 0.20), (-0.34, y1, z1 - 0.20), (-0.34, y1, z1 + 0.10), (-0.34, y0, z0 + 0.10)], "vermilion", 1.2,
               None, (-1, 0, 0))
        b.poly([(0.34, y0, z0 - 0.20), (0.34, y1, z1 - 0.20), (0.34, y1, z1 + 0.10), (0.34, y0, z0 + 0.10)], "vermilion", 1.2,
               None, (1, 0, 0))
        b.poly([(-0.34, y0, z0 - 0.20), (0.34, y0, z0 - 0.20), (0.34, y1, z1 - 0.20), (-0.34, y1, z1 - 0.20)], "vermilion", 1.2,
               None, (0, 0, -1))
        # Black upper cap (slightly wider and upturned)
        b.poly([(-0.44, y0, z0 + 0.10), (-0.44, y1, z1 + 0.10), (-0.44, y1, z1 + 0.42), (-0.44, y0, z0 + 0.42)], "shadow", 1.0,
               None, (-1, 0, 0))
        b.poly([(0.44, y0, z0 + 0.10), (0.44, y1, z1 + 0.10), (0.44, y1, z1 + 0.42), (0.44, y0, z0 + 0.42)], "shadow", 1.0,
               None, (1, 0, 0))
        b.poly([(-0.44, y0, z0 + 0.42), (0.44, y0, z0 + 0.42), (0.44, y1, z1 + 0.42), (-0.44, y1, z1 + 0.42)], "shadow", 1.0,
               None, (0, 0, 1))
        b.poly([(-0.46, y0, z0 + 0.10), (0.46, y0, z0 + 0.10), (0.46, y0, z0 + 0.42), (-0.46, y0, z0 + 0.42)], "shadow", 1.0,
               None, (0, -1, 0))
        b.poly([(-0.46, y1, z1 + 0.10), (0.46, y1, z1 + 0.10), (0.46, y1, z1 + 0.42), (-0.46, y1, z1 + 0.42)], "shadow", 1.0,
               None, (0, 1, 0))
    # End caps for kasagi
    for side in (-1, 1):
        y = side * hw
        z = 6.78 + 0.58
        b.box(-0.50, 0.50, y - 0.06, y + 0.06, z - 0.20, z + 0.46, "gold", 0.8)
    # Center plaque with frame (sign atlas cell 0,0)
    b.box(-0.36, 0.36, -0.62, 0.62, 5.62, 6.32, "shadow", 0.8)
    for sign_side in (-1, 1):
        xf = sign_side * 0.375
        u0, u1 = 0.0, 0.25
        vb, vt = 0.75, 1.0
        # plaque faces +-X; viewer at -X sees left = +Y, viewer at +X sees left = -Y
        if sign_side < 0:
            bl, br, tr, tl = (xf, 0.52, 5.72), (xf, -0.52, 5.72), (xf, -0.52, 6.22), (xf, 0.52, 6.22)
        else:
            bl, br, tr, tl = (xf, -0.52, 5.72), (xf, 0.52, 5.72), (xf, 0.52, 6.22), (xf, -0.52, 6.22)
        b.quad(bl, br, tr, tl, "sign", 1.0, [(u1, vb), (u0, vb), (u0, vt), (u1, vt)], None)
    # Shimenawa sacred rope with straw tassels and shide paper
    import math as _m
    rope_z = lambda t: 5.25 - 0.55 * (1.0 - t * t)
    prev = None
    for i in range(19):
        t = -1.0 + 2.0 * i / 18.0
        y = t * 5.6
        p = (0.0, y, rope_z(t))
        if prev is not None:
            b.rod(prev, p, 0.085, 8, "cream", tile=1.0)
            b.rod((prev[0], prev[1], prev[2] - 0.03), (p[0], p[1], p[2] - 0.03), 0.05, 6, "gold", tile=0.8)
        prev = p
    for k in range(-3, 4):
        y = k * 1.45
        t = y / 5.6
        z = rope_z(t)
        # hanging tassel
        b.rod((0.0, y, z - 0.05), (0.0, y, z - 0.48), 0.045, 6, "cream", tile=1.0)
        # folded paper shide zigzag
        zz = z - 0.15
        for j in range(3):
            xoff = -0.11 if j % 2 == 0 else 0.02
            b.box(xoff - 0.10, xoff + 0.10, y - 0.02, y + 0.02, zz - 0.16, zz, "plaster", 0.8)
            zz -= 0.15
    # Small stone lanterns at outer feet
    for side in (-1, 1):
        stone_lantern(b, 0.0, side * 9.4, 0.0, 0.72)
    return b


# ---------------------------------------------------------------------------
# 2. Roadside Shinto shrine
# ---------------------------------------------------------------------------
def build_shrine():
    b = Builder()
    rng = random.Random(41)
    # Raised stone platform and gravel forecourt, sunk foundation.
    b.box(-3.8, 3.8, -2.7, 2.6, -1.8, 0.22, "gravel", 1.6)
    b.box(-2.6, 2.6, -1.4, 2.2, 0.22, 0.52, "stone", 2.0)
    b.box(-2.35, 2.35, -1.45, -0.65, 0.30, 0.48, "trim", 1.4)
    # Steps to shrine
    for k in range(3):
        b.box(-1.1, 1.1, -2.15 + 0.30 * k, -1.65 + 0.30 * k, 0.05 + 0.14 * k, 0.22 + 0.14 * k, "stone", 1.6)
    # Shrine sanctuary body at y=+0.8
    cx, cy = 0.0, 0.75
    # Wooden base/veranda
    b.box(cx - 1.75, cx + 1.75, cy - 1.25, cy + 1.25, 0.52, 0.76, "timber", 1.1)
    # Plaster walls with vermilion corner posts
    x0, x1, y0, y1 = cx - 1.35, cx + 1.35, cy - 0.95, cy + 0.95
    b.box(x0, x1, y0, y1, 0.76, 2.72, "plaster", 2.0)
    for sx in (x0, x1):
        for sy in (y0, y1):
            b.box(sx - 0.12, sx + 0.12, sy - 0.12, sy + 0.12, 0.76, 2.92, "vermilion", 1.2)
    # front lattice doors and offering box
    b.box(-0.72, 0.72, y0 - 0.06, y0, 0.92, 2.46, "shadow", 1.0)
    for x in range(-5, 6):
        b.box(x * 0.12 - 0.025, x * 0.12 + 0.025, y0 - 0.085, y0 - 0.04, 0.92, 2.46, "vermilion", 1.2)
    for z in (1.24, 1.72, 2.20):
        b.box(-0.72, 0.72, y0 - 0.09, y0 - 0.04, z - 0.035, z + 0.035, "vermilion", 1.2)
    b.box(-0.62, 0.62, y0 - 0.52, y0 - 0.08, 0.52, 0.94, "timber", 1.1)
    for x in (-0.46, -0.24, 0.0, 0.24, 0.46):
        b.box(x - 0.06, x + 0.06, y0 - 0.55, y0 - 0.51, 0.92, 0.96, "gold", 0.8)
    # side lattice windows (dark with warm inner)
    for side_x, nrm in ((x0, -1), (x1, 1)):
        b.box(side_x - 0.05, side_x + 0.05, cy - 0.55, cy + 0.55, 1.25, 2.25, "window", 1.0)
        for yy in (cy - 0.55, cy, cy + 0.55):
            b.box(side_x - 0.07, side_x + 0.07, yy - 0.035, yy + 0.035, 1.18, 2.32, "vermilion", 1.2)
    # gable roof with deep eave and curved ridge ornaments (chigi)
    gable_roof(b, x0 - 0.25, x1 + 0.25, y0 - 0.35, y1 + 0.30, 2.92, 4.15, mat="kawara", overhang=0.75, thickness=0.16, ridge_axis="x")
    # Chigi crossed finials at both gable ends and katsuogi logs along ridge
    for sx in (x0 - 0.55, x1 + 0.55):
        for k in (-1, 1):
            b.rod((sx, cy - 0.55 * k, 4.05), (sx + 0.18, cy + 0.70 * k, 4.95), 0.07, 6, "timber")
        b.box(sx - 0.10, sx + 0.10, cy - 0.10, cy + 0.10, 4.32, 4.58, "gold", 0.8)
    for xx in (-0.95, -0.32, 0.32, 0.95):
        b.rod((xx, cy - 0.55, 4.20), (xx, cy + 0.55, 4.20), 0.11, 8, "timber")
        for yy in (cy - 0.50, cy + 0.50):
            b.cone(xx, yy, 4.20, 4.30, 0.14, 0.14, 8, "gold", caps=(False, True))
    # eaves support brackets and rafters
    for xx in (-1.5, -0.75, 0.0, 0.75, 1.5):
        b.box(xx - 0.07, xx + 0.07, y0 - 0.85, y0, 2.86, 2.96, "timber", 1.0)
        b.box(xx - 0.07, xx + 0.07, y1, y1 + 0.75, 2.86, 2.96, "timber", 1.0)
    # bell rope and bell under front gable
    b.rod((0.0, y0 - 0.55, 2.80), (0.0, y0 - 0.55, 1.55), 0.045, 7, "vermilion", tile=1.0)
    b.sphere(0.0, y0 - 0.55, 2.55, 0.20, 0.20, 0.20, "gold", 10, 5)
    b.rod((0.0, y0 - 0.55, 2.85), (0.0, y0 - 0.55, 2.72), 0.04, 6, "gold")
    # offering lanterns / stone lanterns flanking forecourt
    stone_lantern(b, -2.35, -1.55, 0.22, 1.0)
    stone_lantern(b, 2.35, -1.55, 0.22, 1.0)
    # hanging lanterns on front eaves
    for side in (-1, 1):
        lantern(b, side * 1.95, -0.35, 0.22, height=2.35, post_mat="vermilion")
    # low stone perimeter fence with posts
    for side in (-1, 1):
        for yy in (-2.25, -1.15, -0.05):
            b.box(side * 3.65 - 0.14, side * 3.65 + 0.14, yy - 0.14, yy + 0.14, 0.0, 0.92, "stone", 1.6)
            b.box(side * 3.65 - 0.18, side * 3.65 + 0.18, yy - 0.18, yy + 0.18, 0.92, 1.02, "trim", 1.3)
        for yy in (-1.7, -0.6):
            b.box(side * 3.65 - 0.07, side * 3.65 + 0.07, yy - 0.55, yy + 0.55, 0.48, 0.68, "stone", 1.6)
    # signboard on right forecourt
    b.box(2.85, 2.95, -2.35, -1.55, 0.20, 1.95, "timber", 1.1)
    b.box(2.72, 2.86, -2.25, -1.65, 1.35, 1.90, "timber", 1.1)
    sign_box_y(b, 2.88, -2.34, 0.72, 1.38, 1.88, 1, 0, thickness=0.04, back_mat="timber")
    shrub(b, -3.1, 1.9, 0.2, 0.75, rng)
    shrub(b, 3.15, 1.85, 0.2, 0.85, rng)
    return b


# ---------------------------------------------------------------------------
# 3. Touge tea house + vending machines + parked retro coupe
# ---------------------------------------------------------------------------
def build_touge_stop():
    b = Builder()
    rng = random.Random(52)
    # Concrete/gravel pad with deep skirt (slopes are hidden by the foundation).
    b.box(-6.6, 6.3, -5.0, 3.2, -2.4, 0.10, "gravel", 1.6)
    b.box(-6.4, 6.1, -4.8, -3.3, 0.02, 0.16, "stone", 2.0)
    # Main tea house: front wall near y=-0.9, building x from -4.6 to 1.8.
    x0, x1 = -4.6, 1.8
    y0, y1 = -0.9, 2.6
    b.box(x0 - 0.15, x1 + 0.15, y0 - 0.15, y1 + 0.15, 0.10, 0.55, "stone", 2.0)
    # walls
    b.box(x0, x1, y0, y1, 0.55, 3.10, "plaster", 2.2)
    # timber lower siding band
    b.box(x0 - 0.05, x1 + 0.05, y0 - 0.08, y0, 0.55, 1.28, "timber", 1.1)
    # timber posts
    for xx in (x0, x0 + 1.6, x0 + 3.2, x0 + 4.8, x1):
        b.box(xx - 0.12, xx + 0.12, y0 - 0.10, y0 + 0.10, 0.55, 3.10, "timber", 1.1)
        b.box(xx - 0.10, xx + 0.10, y1 - 0.08, y1 + 0.08, 0.55, 3.10, "timber", 1.1)
    for xx in (x0, x1):
        for yy in (y0, y1):
            b.box(xx - 0.12, xx + 0.12, yy - 0.12, yy + 0.12, 0.55, 3.16, "vermilion", 1.2)
    # top plate / beams
    b.box(x0 - 0.15, x1 + 0.15, y0 - 0.12, y0 + 0.12, 3.05, 3.24, "timber", 1.1)
    b.box(x0 - 0.15, x1 + 0.15, y1 - 0.12, y1 + 0.12, 3.05, 3.24, "timber", 1.1)
    # sliding warm windows and door along front
    for i, xx in enumerate((x0 + 0.35, x0 + 1.85, x0 + 3.35)):
        window_quad(b, (xx + 1.35, y0 - 0.10, 1.35), (xx, y0 - 0.10, 1.35),
                    (xx, y0 - 0.10, 2.85), (xx + 1.35, y0 - 0.10, 2.85))
        # window frame & mullions
        b.box(xx - 0.05, xx + 1.40, y0 - 0.14, y0 - 0.10, 1.30, 1.38, "timber", 1.0)
        b.box(xx - 0.05, xx + 1.40, y0 - 0.14, y0 - 0.10, 2.82, 2.90, "timber", 1.0)
        for mx in (xx, xx + 0.675, xx + 1.35):
            b.box(mx - 0.04, mx + 0.04, y0 - 0.145, y0 - 0.10, 1.32, 2.86, "timber", 1.0)
    # side windows
    for side_x, out in ((x0, -1), (x1, 1)):
        for yy in (0.15, 1.15):
            b.box(side_x + out * 0.01, side_x + out * 0.06, yy, yy + 0.72, 1.38, 2.70, "window", 1.0)
            b.box(side_x + out * 0.01, side_x + out * 0.09, yy - 0.05, yy + 0.77, 1.32, 1.40, "timber", 1.0)
            b.box(side_x + out * 0.01, side_x + out * 0.09, yy - 0.05, yy + 0.77, 2.68, 2.76, "timber", 1.0)
    # engawa veranda deck and roof
    b.box(x0 - 0.55, x1 + 0.55, y0 - 1.15, y0, 0.34, 0.52, "timber", 1.1)
    for xx in (x0 - 0.35, x0 + 1.6, x0 + 3.2, x1 + 0.35):
        b.box(xx - 0.09, xx + 0.09, y0 - 1.10, y0 - 0.92, 0.10, 0.36, "timber", 1.0)
        b.box(xx - 0.09, xx + 0.09, y0 - 1.10, y0 - 0.92, 3.05, 3.22, "timber", 1.0)
    gable_roof(b, x0 - 0.45, x1 + 0.45, y0 - 0.25, y1 + 0.15, 3.16, 5.05, mat="kawara", overhang=0.85, thickness=0.18, ridge_axis="x")
    # ridge ornaments (simple onigawara end caps)
    for sx in (x0 - 1.35, x1 + 1.35):
        b.box(sx - 0.14, sx + 0.14, 0.50, 1.30, 4.78, 5.28, "shadow", 1.0)
        b.box(sx - 0.18, sx + 0.18, 0.42, 0.62, 4.95, 5.35, "gold", 0.8)
    # roof sign board facing road
    b.box(x0 + 2.55, x0 + 5.55, y0 - 1.62, y0 - 1.50, 3.36, 4.16, "timber", 1.1)
    for xx in (x0 + 2.75, x0 + 5.35):
        b.rod((xx, y0 - 1.55, 3.36), (xx, y0 - 1.20, 3.08), 0.045, 6, "iron")
    sign_box_y(b, x0 + 4.05, y0 - 1.64, 2.90, 3.40, 4.12, 1, 0, thickness=0.05, back_mat="timber")
    # hanging lanterns under front eave
    for xx in (x0 + 0.35, x0 + 3.95, x1 - 0.35):
        b.rod((xx, y0 - 0.65, 3.18), (xx, y0 - 0.65, 2.86), 0.025, 5, "iron")
        b.box(xx - 0.15, xx + 0.15, y0 - 0.80, y0 - 0.50, 2.46, 2.86, "lantern", 0.5)
        b.box(xx - 0.17, xx + 0.17, y0 - 0.82, y0 - 0.48, 2.82, 2.88, "shadow", 0.8)
        b.box(xx - 0.17, xx + 0.17, y0 - 0.82, y0 - 0.48, 2.42, 2.48, "shadow", 0.8)
    # noren curtain over entrance (left bay)
    b.quad((x0 + 0.20, y0 - 0.16, 2.58), (x0 + 1.60, y0 - 0.16, 2.58),
           (x0 + 1.60, y0 - 0.16, 3.12), (x0 + 0.20, y0 - 0.16, 3.12),
           "sign", 1.0, [(0.75, 0.5), (0.5, 0.5), (0.5, 0.75), (0.75, 0.75)], None)
    # Vending machines against right front wall (two machines)
    for i, (vx, body_mat, cell) in enumerate(((2.35, "cream", (1, 1)), (3.55, "teal", (2, 1)))):
        cx = vx
        cy = y0 - 0.62
        b.box(cx - 0.55, cx + 0.55, cy - 0.38, cy + 0.38, 0.10, 1.96, body_mat, 1.2)
        b.box(cx - 0.58, cx + 0.58, cy - 0.42, cy + 0.42, 1.96, 2.06, "shadow", 0.8)
        # front panel (faces -Y)
        bl = (cx - 0.48, cy - 0.392, 0.20)
        br = (cx + 0.48, cy - 0.392, 0.20)
        tr = (cx + 0.48, cy - 0.392, 1.90)
        tl = (cx - 0.48, cy - 0.392, 1.90)
        u0, u1 = cell[0] / 4.0, (cell[0] + 1) / 4.0
        vb, vt = 1.0 - (cell[1] + 1) / 4.0, 1.0 - cell[1] / 4.0
        b.quad(bl, br, tr, tl, "vending", 1.0, [(u1, vb), (u0, vb), (u0, vt), (u1, vt)], None)
        # glowing top strip and side metal trim
        b.box(cx - 0.50, cx + 0.50, cy - 0.44, cy - 0.38, 1.78, 1.86, "glowblue", 0.5)
        b.box(cx - 0.53, cx + 0.53, cy - 0.41, cy - 0.38, 0.10, 0.16, "shadow", 0.8)
    # wooden menu board and bench near vending machines
    b.box(4.65, 4.80, -2.15, -1.25, 0.10, 1.95, "timber", 1.1)
    b.box(4.52, 4.68, -2.05, -1.35, 1.38, 1.88, "timber", 1.1)
    sign_box_y(b, 4.72, -2.13, 0.70, 1.45, 1.82, 0, 3, thickness=0.04, back_mat="timber")
    bench(b, -0.90, -2.55, 0.12, length=1.9, yaw=0.0)
    bench(b, 1.15, -3.35, 0.12, length=1.9, yaw=0.0)
    # potted plants / shrubs along facade
    shrub(b, -4.95, -0.15, 0.12, 0.72, rng)
    shrub(b, 1.55, 0.05, 0.12, 0.78, rng)
    # parked retro coupe on left side of pad, parallel to road
    car = Builder()
    add_retro_coupe(car, paint="cream", accent="vermilion")
    merge_builder(b, car, dx=-4.25, dy=-3.55, dz=0.12, yaw=0.0)
    # low stone wheel stops
    for wx in (-5.95, -2.55):
        b.box(wx - 0.12, wx + 0.12, -4.55, -2.55, 0.12, 0.27, "trim", 1.4)
    return b


# ---------------------------------------------------------------------------
# 4. Nordschleife-style castle ruin
# ---------------------------------------------------------------------------
def build_castle_ruin():
    b = Builder()
    rng = random.Random(77)
    # Rocky hill plinth with deep foundation.
    b.box(-9.5, 9.0, -7.5, 7.5, -3.0, 0.55, "gravel", 1.8)
    b.box(-8.2, 7.8, -6.0, 6.0, 0.40, 1.10, "stone", 2.4)
    # Craggy bedrock skirt dropping ~13 m below the plinth so the ruin can sit
    # on a ridge crest (origin at crest height) without any floating base.
    crag_def = [(0.40, 1.02, 0.03), (-2.4, 1.10, 0.12), (-6.0, 1.24, 0.18),
                (-9.6, 1.40, 0.22), (-13.2, 1.58, 0.26)]
    crag_rings = []
    cseg = 26
    for ci, (cz, cgrow, cjit) in enumerate(crag_def):
        ring = []
        for s in range(cseg):
            ang = 2 * pi * s / cseg
            rx = 9.35 * cgrow * (0.92 + 0.14 * sin(ang * 3 + ci * 1.3))
            ry = 7.55 * cgrow * (0.92 + 0.14 * cos(ang * 2 + ci * 0.9))
            jit = 1.0 + cjit * (rng.random() - 0.5)
            ring.append((rx * cos(ang) * jit - 0.22, ry * sin(ang) * jit, cz))
        crag_rings.append(ring)
    for ci in range(len(crag_rings) - 1):
        A, B = crag_rings[ci], crag_rings[ci + 1]
        for s in range(cseg):
            s1 = (s + 1) % cseg
            out = (A[s][0] + B[s][0], A[s][1] + B[s][1], 1.0)
            b.poly([A[s], A[s1], B[s1], B[s]], "stone", 3.2, None, out, smooth=False)
    for ci, (cz, cgrow, _j) in enumerate(crag_def[1:4]):
        for s in range(0, cseg, 3):
            ang = 2 * pi * (s + ci) / cseg
            rx = 9.5 * cgrow * cos(ang)
            ry = 7.7 * cgrow * sin(ang)
            rock_blob(b, rx - 0.2, ry, cz + 0.4, 1.1 + 0.5 * ((s + ci) % 3) * 0.3,
                      0.9 + 0.3 * (s % 2), 0.8 + 0.3 * (ci % 2), "stone",
                      seed=880 + ci * 20 + s, seg=6, rings=3)
    # Keep: square tower with slight batter, ~8.2m x 8.2m, 18m high.
    kx0, kx1 = -2.2, 5.8
    ky0, ky1 = -2.4, 5.2
    # Build tower in courses with slightly projecting string courses.
    z = 1.0
    course_h = 3.0
    for ci in range(6):
        inset = 0.12 * ci
        zt = z + course_h
        if ci == 5:
            zt = 19.2
        b.box(kx0 + inset, kx1 - inset, ky0 + inset, ky1 - inset, z, zt, "stone", 2.4)
        # string course trim at each floor
        if ci < 5:
            b.box(kx0 + inset - 0.10, kx1 - inset + 0.10, ky0 + inset - 0.10, ky1 - inset + 0.10, zt - 0.18, zt + 0.10, "trim", 1.6)
        z = zt
    # Corner buttresses / pilasters
    for xx in (kx0, kx1):
        for yy in (ky0, ky1):
            b.box(xx - 0.42, xx + 0.40, yy - 0.42, yy + 0.40, 0.6, 18.5, "trim", 1.7)
            b.cone(xx, yy, 18.5, 19.4, 0.55, 0.05, 4, "trim", phase=pi / 4, tile=1.6)
    # Crenellated parapet around top, partially ruined on one side.
    top = 19.2
    def merlons(x0, x1, y0, y1, broken=False):
        n = max(2, int(round((x1 - x0) / 1.25)))
        for i in range(n):
            t0 = i / n; t1 = (i + 1) / n
            mx0 = x0 + (x1 - x0) * t0 + 0.10
            mx1 = x0 + (x1 - x0) * t1 - 0.10
            h = 1.25
            if broken and (i == 1 or i == 2):
                h = 0.35 + 0.5 * rng.random()
            b.box(mx0, mx1, y0 - 0.35, y0 + 0.35, top, top + h, "stone", 2.2)
            b.box(mx0, mx1, y1 - 0.35, y1 + 0.35, top, top + h, "stone", 2.2)
            b.box(x0 - 0.35, x0 + 0.35, y0 + (y1 - y0) * t0 + 0.10, y0 + (y1 - y0) * t1 - 0.10, top, top + h, "stone", 2.2)
            b.box(x1 - 0.35, x1 + 0.35, y0 + (y1 - y0) * t0 + 0.10, y0 + (y1 - y0) * t1 - 0.10, top, top + h, "stone", 2.2)
    # Parapet walls
    b.box(kx0 - 0.25, kx0 + 0.35, ky0 - 0.25, ky1 + 0.25, top, top + 0.85, "stone", 2.2)
    b.box(kx1 - 0.35, kx1 + 0.25, ky0 - 0.25, ky1 + 0.25, top, top + 0.85, "stone", 2.2)
    b.box(kx0 - 0.25, kx1 + 0.25, ky0 - 0.25, ky0 + 0.35, top, top + 0.85, "stone", 2.2)
    b.box(kx0 - 0.25, kx1 - 1.6, ky1 - 0.35, ky1 + 0.25, top, top + 0.85, "stone", 2.2)
    merlons(kx0 + 0.2, kx1 - 0.2, ky0 + 0.2, ky1 - 0.2, broken=True)
    # Arched window openings on front (-Y) and right (+X) faces (dark recess + stone surround).
    def window_front(cx, zc, w=1.0, h=1.8):
        y = ky0 + 0.12
        b.box(cx - w * 0.5, cx + w * 0.5, y, y + 0.10, zc - h * 0.5, zc + h * 0.5, "shadow", 1.0)
        b.box(cx - w * 0.5 - 0.16, cx + w * 0.5 + 0.16, y - 0.08, y + 0.02, zc - h * 0.5 - 0.16, zc - h * 0.5, "trim", 1.5)
        for sx in (-1, 1):
            b.box(cx + sx * (w * 0.5 + 0.08) - 0.08, cx + sx * (w * 0.5 + 0.08) + 0.08, y - 0.08, y + 0.02, zc - h * 0.5, zc + h * 0.5, "trim", 1.5)
        for k in range(5):
            ang = pi * k / 4.0
            ax = cx + (w * 0.5 + 0.06) * cos(ang)
            az = zc + h * 0.5 + 0.32 * sin(ang)
            b.box(ax - 0.10, ax + 0.10, y - 0.08, y + 0.02, az - 0.10, az + 0.10, "trim", 1.5)
        b.box(cx - 0.035, cx + 0.035, y - 0.05, y + 0.02, zc - h * 0.5, zc + h * 0.5, "trim", 1.4)
    for cx, zc in ((0.0, 4.3), (-0.5, 9.2), (2.6, 13.8), (3.6, 7.4)):
        window_front(cx, zc)
    # Side arched windows (+X face)
    xf = kx1 - 0.16
    for cyy, zc in ((0.0, 9.0), (2.8, 13.5), (1.2, 4.6)):
        b.box(xf - 0.10, xf, cyy - 0.45, cyy + 0.45, zc - 0.9, zc + 0.9, "shadow", 1.0)
        b.box(xf - 0.02, xf + 0.12, cyy - 0.55, cyy + 0.55, zc - 1.05, zc - 0.90, "trim", 1.5)
        b.box(xf - 0.02, xf + 0.12, cyy - 0.55, cyy - 0.42, zc - 0.90, zc + 0.90, "trim", 1.5)
        b.box(xf - 0.02, xf + 0.12, cyy + 0.42, cyy + 0.55, zc - 0.90, zc + 0.90, "trim", 1.5)
        b.box(xf - 0.02, xf + 0.12, cyy - 0.55, cyy + 0.55, zc + 0.88, zc + 1.02, "trim", 1.5)
    # Arched doorway on front face with timber remnants and steps.
    dx, dz0, dw, dh = 1.7, 1.1, 1.75, 2.85
    yf = ky0 + 0.04
    b.box(dx - dw * 0.5, dx + dw * 0.5, yf, yf + 0.12, dz0, dz0 + dh, "shadow", 1.0)
    b.box(dx - dw * 0.5 - 0.20, dx + dw * 0.5 + 0.20, yf - 0.14, yf + 0.02, dz0 - 0.16, dz0, "trim", 1.5)
    for sx in (-1, 1):
        b.box(dx + sx * (dw * 0.5 + 0.10) - 0.10, dx + sx * (dw * 0.5 + 0.10) + 0.10, yf - 0.14, yf + 0.02, dz0, dz0 + dh, "trim", 1.5)
    # arch surround
    for k in range(7):
        ang0 = pi * k / 7.0 + 0.08
        ang1 = pi * (k + 1) / 7.0 + 0.08
        r_in = dw * 0.5
        ax0 = dx + (r_in + 0.10) * cos(ang0); az0 = dz0 + dh + (r_in + 0.10) * sin(ang0)
        ax1 = dx + (r_in + 0.10) * cos(ang1); az1 = dz0 + dh + (r_in + 0.10) * sin(ang1)
        b.rod((ax0, yf - 0.06, az0), (ax1, yf - 0.06, az1), 0.14, 6, "trim")
    # dark recess fill above door
    b.sphere(dx, yf + 0.06, dz0 + dh, dw * 0.5, 0.08, dw * 0.5, "shadow", 12, 6)
    # broken wooden door planks
    for i in range(4):
        b.box(dx - 0.62 + i * 0.33, dx - 0.46 + i * 0.33, yf - 0.06, yf + 0.01, dz0, dz0 + 1.55 + 0.15 * (i % 2), "timber", 1.1)
    b.box(dx - 0.78, dx + 0.72, yf - 0.10, yf - 0.05, dz0 + 0.62, dz0 + 0.75, "iron", 0.8)
    for k in range(2):
        b.box(dx - 1.45, dx + 1.45, ky0 - 0.9 - 0.3 * k, ky0 - 0.15, 0.55 + 0.26 * k, 0.70 + 0.26 * k, "stone", 2.0)
    # Curtain wall wing on the left (-X) with battlements and broken gap.
    wx0, wx1 = -8.0, kx0 + 0.1
    wy0, wy1 = -0.4, 1.4
    b.box(wx0, wx1, wy0, wy1, 0.60, 5.2, "stone", 2.4)
    for i in range(6):
        mx0 = wx0 + 0.20 + i * (wx1 - wx0 - 0.4) / 6.0
        mx1 = wx0 + 0.20 + (i + 1) * (wx1 - wx0 - 0.4) / 6.0 - 0.14
        h = 1.1 if i not in (2, 3) else 0.35 + 0.5 * rng.random()
        b.box(mx0, mx1, wy0 - 0.22, wy1 + 0.22, 5.2, 5.2 + h, "stone", 2.2)
    # side wing perpendicular on right (+Y) with lower roof ruin
    bx0, bx1 = 0.4, 2.0
    by0, by1 = ky1 - 0.2, 7.0
    b.box(bx0, bx1, by0, by1, 0.80, 4.2, "stone", 2.4)
    for i in range(4):
        my0 = by0 + 0.2 + i * (by1 - by0 - 0.4) / 4.0
        my1 = by0 + 0.2 + (i + 1) * (by1 - by0 - 0.4) / 4.0 - 0.14
        h = 0.95 if i != 1 else 0.45
        b.box(bx0 - 0.22, bx0 + 0.22, my0, my1, 4.2, 4.2 + h, "stone", 2.2)
        b.box(bx1 - 0.22, bx1 + 0.22, my0, my1, 4.2, 4.2 + (0.95 if i > 1 else 0.55), "stone", 2.2)
    # rubble blocks & rocky outcrops around base
    for i in range(12):
        ang = rng.uniform(0, 2 * pi)
        rad = rng.uniform(6.5, 9.0)
        rx, ry = rad * cos(ang), rad * sin(ang)
        rock_blob(b, rx, ry, 0.8, rng.uniform(0.5, 1.1), rng.uniform(0.5, 1.0), rng.uniform(0.4, 0.8),
                  "stone", seed=900 + i, seg=7, rings=4)
    # ivy cards on base and curtain wall
    for i in range(10):
        xx = rng.uniform(-7.2, 5.5)
        yy = ky0 - 0.25 if i % 2 == 0 else wy0 - 0.25
        z0 = rng.uniform(1.2, 5.0)
        ivy_card(b, xx, yy, z0, rng.uniform(1.0, 1.8), rng.uniform(1.2, 2.4), rng.uniform(-0.2, 0.2))
    return b


# ---------------------------------------------------------------------------
# 5. Eifel forest lodge / timber-framed inn
# ---------------------------------------------------------------------------
def build_forest_lodge():
    b = Builder()
    rng = random.Random(63)
    # Pad and foundation
    b.box(-6.6, 6.4, -5.2, 4.6, -2.4, 0.16, "gravel", 1.6)
    b.box(-5.9, 5.8, -3.7, 3.7, -2.0, 0.62, "stone", 2.2)
    # Main building: x -5.2..5.0, y -2.9..3.0
    x0, x1, y0, y1 = -5.2, 5.0, -2.9, 3.0
    # Stone ground floor
    b.box(x0, x1, y0, y1, 0.62, 2.95, "stone", 2.2)
    # Plaster upper floor
    b.box(x0 - 0.05, x1 + 0.05, y0 - 0.03, y1 + 0.03, 2.95, 5.25, "plaster", 2.0)
    # Stone base band and upper floor jetty beam
    b.box(x0 - 0.12, x1 + 0.12, y0 - 0.12, y1 + 0.12, 0.50, 0.80, "trim", 1.5)
    b.box(x0 - 0.22, x1 + 0.22, y0 - 0.20, y1 + 0.20, 2.88, 3.12, "timber", 1.1)
    # Timber framing on upper floor: posts, rails, diagonal braces
    posts = [x0 - 0.12, -3.6, -1.8, 0.0, 1.8, 3.6, x1 + 0.12]
    for xx in posts:
        b.box(xx - 0.11, xx + 0.11, y0 - 0.11, y0 + 0.04, 3.10, 5.25, "timber", 1.0)
        b.box(xx - 0.11, xx + 0.11, y1 - 0.04, y1 + 0.11, 3.10, 5.25, "timber", 1.0)
    for z in (3.10, 4.12, 5.12):
        b.box(x0 - 0.12, x1 + 0.12, y0 - 0.10, y0 + 0.02, z - 0.08, z + 0.08, "timber", 1.0)
        b.box(x0 - 0.12, x1 + 0.12, y1 - 0.02, y1 + 0.10, z - 0.08, z + 0.08, "timber", 1.0)
    # Diagonal braces on front
    for xx in (-4.4, -2.7, -0.9, 0.9, 2.7, 4.3):
        b.rod((xx - 0.55, y0 - 0.15, 3.20), (xx + 0.55, y0 - 0.15, 4.08), 0.06, 5, "timber")
        if abs(xx) < 4.0:
            b.rod((xx - 0.55, y0 - 0.15, 4.96), (xx + 0.55, y0 - 0.15, 4.18), 0.06, 5, "timber")
    # steep slate roof with dormer
    gable_roof(b, x0 - 0.30, x1 + 0.30, y0 - 0.35, y1 + 0.35, 5.12, 8.55, mat="slate", overhang=0.75, thickness=0.20, ridge_axis="x")
    # chimney
    b.box(2.6, 3.35, 1.5, 2.25, 7.3, 9.75, "stone", 2.0)
    b.box(2.48, 3.47, 1.38, 2.37, 9.75, 9.95, "trim", 1.5)
    b.box(2.68, 3.27, 1.58, 2.17, 9.95, 10.35, "rust", 1.2)
    # dormer on front roof
    dx0, dx1 = -1.45, 0.45
    b.box(dx0, dx1, -1.35, -0.35, 6.15, 7.25, "plaster", 2.0)
    window_quad(b, (dx1 - 0.22, -1.37, 6.35), (dx0 + 0.22, -1.37, 6.35),
                (dx0 + 0.22, -1.37, 7.02), (dx1 - 0.22, -1.37, 7.02))
    gable_roof(b, dx0 - 0.15, dx1 + 0.15, -1.65, -0.20, 7.18, 8.15, mat="slate", overhang=0.28, thickness=0.12, ridge_axis="x")
    # ground floor windows & arched door
    for xx in (-4.35, -2.65, 1.9, 3.65):
        window_quad(b, (xx + 1.15, y0 - 0.08, 1.15), (xx, y0 - 0.08, 1.15),
                    (xx, y0 - 0.08, 2.42), (xx + 1.15, y0 - 0.08, 2.42))
        # stone surround & mullions
        b.box(xx - 0.08, xx + 1.23, y0 - 0.12, y0 - 0.06, 1.07, 1.17, "trim", 1.4)
        b.box(xx - 0.08, xx + 1.23, y0 - 0.12, y0 - 0.06, 2.40, 2.50, "trim", 1.4)
        for mx in (xx, xx + 0.575, xx + 1.15):
            b.box(mx - 0.045, mx + 0.045, y0 - 0.13, y0 - 0.08, 1.15, 2.42, "timber", 1.0)
    # upper floor windows aligned above
    for xx in (-4.35, -2.65, -0.95, 0.85, 2.55, 4.25):
        if xx > x1 - 0.8:
            continue
        window_quad(b, (xx + 0.86, y0 - 0.08, 3.60), (xx, y0 - 0.08, 3.60),
                    (xx, y0 - 0.08, 4.78), (xx + 0.86, y0 - 0.08, 4.78))
        for mx in (xx, xx + 0.43, xx + 0.86):
            b.box(mx - 0.04, mx + 0.04, y0 - 0.13, y0 - 0.08, 3.60, 4.78, "timber", 1.0)
        b.box(xx - 0.12, xx + 0.98, y0 - 0.12, y0 - 0.06, 3.50, 3.60, "trim", 1.4)
        b.box(xx - 0.12, xx + 0.98, y0 - 0.12, y0 - 0.06, 4.78, 4.88, "trim", 1.4)
    # arched timber door with stone surround at center
    dx, dz0, dh = 0.95, 0.62, 2.15
    b.box(dx - 0.62, dx + 0.62, y0 - 0.09, y0, dz0, dz0 + dh, "timber", 1.1)
    for px in (dx - 0.62, dx - 0.20, dx + 0.20, dx + 0.62):
        b.box(px - 0.045, px + 0.045, y0 - 0.11, y0 - 0.06, dz0, dz0 + dh, "shadow", 0.8)
    b.box(dx - 0.60, dx + 0.60, y0 - 0.12, y0 - 0.07, dz0 + 0.72, dz0 + 0.82, "iron", 0.8)
    b.rod((dx + 0.42, y0 - 0.15, dz0 + 0.82), (dx + 0.42, y0 - 0.15, dz0 + 0.98), 0.035, 6, "gold")
    # stone arch / surround
    b.box(dx - 0.80, dx - 0.66, y0 - 0.16, y0 - 0.02, dz0, dz0 + dh, "trim", 1.4)
    b.box(dx + 0.66, dx + 0.80, y0 - 0.16, y0 - 0.02, dz0, dz0 + dh, "trim", 1.4)
    for k in range(6):
        ang0 = pi * k / 6; ang1 = pi * (k + 1) / 6
        b.rod((dx + 0.73 * cos(ang0), y0 - 0.10, dz0 + dh + 0.05 + 0.73 * sin(ang0)),
              (dx + 0.73 * cos(ang1), y0 - 0.10, dz0 + dh + 0.05 + 0.73 * sin(ang1)), 0.11, 6, "trim")
    # porch steps and small gabled porch roof
    for k in range(2):
        b.box(dx - 1.0, dx + 1.0, y0 - 0.9 - 0.28 * k, y0 - 0.05, 0.0 + 0.24 * k, 0.26 + 0.24 * k, "stone", 2.0)
    gable_roof(b, dx - 1.15, dx + 1.15, y0 - 1.15, y0 + 0.15, 2.74, 3.65, mat="slate", overhang=0.20, thickness=0.12, ridge_axis="y")
    # hanging inn sign on iron bracket
    b.rod((dx + 1.35, y0 - 0.10, 2.95), (dx + 1.35, y0 - 1.05, 2.95), 0.045, 6, "iron")
    b.rod((dx + 1.35, y0 - 0.10, 2.55), (dx + 1.35, y0 - 0.75, 2.95), 0.035, 6, "iron")
    b.box(dx + 1.22, dx + 1.48, y0 - 1.02, y0 - 0.98, 2.05, 2.88, "timber", 1.0)
    sign_box_y(b, dx + 1.35, y0 - 1.03, 0.86, 2.10, 2.82, 2, 2, thickness=0.05, back_mat="timber")
    # door lanterns
    lantern(b, dx - 1.15, y0 - 0.35, 0.06, height=2.55, post_mat="iron")
    lantern(b, dx + 1.15, y0 - 0.35, 0.06, height=2.55, post_mat="iron")
    # stacked firewood along right wall, bench, barrel, trough
    for row in range(4):
        for col in range(6):
            bx = 2.2 + col * 0.26 + (0.12 if row % 2 else 0.0)
            b.rod((bx, -3.65, 0.22 + row * 0.24), (bx + 0.10, -3.65, 0.34 + row * 0.24), 0.085, 7, "timber")
    b.box(1.9, 3.85, -3.78, -3.55, 0.12, 0.35, "timber", 1.1)
    bench(b, -3.4, -4.0, 0.12, length=1.9)
    b.cone(-5.6, -2.8, 0.12, 1.22, 0.42, 0.42, 14, "timber", caps=(True, True))
    for zz in (0.32, 0.85, 1.20):
        b.cone(-5.6, -2.8, zz, zz + 0.08, 0.44, 0.44, 14, "iron", caps=(False, False))
    # side windows (right/left)
    for side_x, out in ((x0, -1), (x1, 1)):
        for yy in (-1.15, 1.15):
            for zc0, zc1 in ((1.15, 2.42), (3.60, 4.78)):
                b.box(side_x + out * 0.01, side_x + out * 0.06, yy, yy + 0.86, zc0, zc1, "window", 1.0)
                b.box(side_x + out * 0.01, side_x + out * 0.09, yy - 0.08, yy + 0.94, zc0 - 0.10, zc0, "trim" if zc0 < 2 else "timber", 1.4)
                b.box(side_x + out * 0.01, side_x + out * 0.09, yy - 0.08, yy + 0.94, zc1, zc1 + 0.10, "trim" if zc0 < 2 else "timber", 1.4)
    # ivy on stone base and chimney
    for i in range(8):
        xx = rng.uniform(-4.8, 4.5)
        ivy_card(b, xx, y0 - 0.15, rng.uniform(0.5, 1.3), rng.uniform(0.9, 1.6), rng.uniform(1.0, 2.0), rng.uniform(-0.2, 0.2))
    for i in range(3):
        ivy_card(b, 2.4 + i * 0.25, 1.35, rng.uniform(2.2, 4.5), 0.9, 1.5, pi * 0.5)
    shrub(b, -5.95, -0.35, 0.16, 0.85, rng)
    shrub(b, 5.55, 0.9, 0.16, 0.80, rng)
    # wooden wayside cross sign near entrance
    b.box(4.55, 4.67, -4.35, -4.23, 0.14, 2.25, "timber", 1.0)
    b.box(4.05, 4.70, -4.34, -4.24, 1.72, 1.94, "timber", 1.0)
    return b


# ---------------------------------------------------------------------------
# 6. Nordschleife-style marshal post / corner board
# ---------------------------------------------------------------------------
def build_marshal_post():
    b = Builder()
    # Concrete pad with deep footing.
    b.box(-2.5, 2.4, -2.2, 2.2, -1.6, 0.12, "gravel", 1.5)
    # Striped shelter posts and small timber/stone hut behind
    b.box(-0.25, 2.0, 0.35, 2.0, 0.12, 0.44, "stone", 1.8)
    b.box(-0.20, 1.95, 0.40, 1.95, 0.44, 2.15, "corrugated", 1.5)
    # hut door and window facing -Y
    b.box(0.20, 1.05, 0.34, 0.42, 0.44, 1.90, "timber", 1.1)
    b.box(1.28, 1.82, 0.34, 0.41, 1.05, 1.72, "window", 1.0)
    # shed roof
    b.poly([(-0.45, 0.10, 2.15), (2.20, 0.10, 2.35), (2.20, 2.20, 2.72), (-0.45, 2.20, 2.52)], "slate", 1.8, None, (0, 0, 1))
    b.poly([(-0.45, 0.10, 2.05), (2.20, 0.10, 2.25), (2.20, 2.20, 2.62), (-0.45, 2.20, 2.42)], "slate", 1.8, None, (0, 0, -1))
    for x, z in ((-0.38, 2.15), (2.13, 2.35)):
        b.box(x - 0.05, x + 0.05, 0.10, 2.20, z - 0.10, z + 0.10, "slate", 1.2)
    # Marshal board on two posts facing -X (approach direction)
    for yy in (-1.15, 0.65):
        # red/white striped post
        for k in range(6):
            mat = "vermilion" if k % 2 == 0 else "cream"
            b.box(-1.52, -1.36, yy - 0.09, yy + 0.09, 0.12 + k * 0.32, 0.44 + k * 0.32, mat, 1.0)
    # Large yellow corner board (cell 0,1)
    sign_box_x(b, -1.55, -0.25, 2.35, 1.05, 2.65, 0, 1, thickness=0.12, back_mat="corrugated")
    # top/bottom corrugated brackets
    b.box(-1.66, -1.42, -1.48, 1.02, 2.65, 2.82, "corrugated", 1.4)
    b.box(-1.66, -1.42, -1.48, 1.02, 0.88, 1.05, "corrugated", 1.4)
    # small route number plaque on front of hut
    sign_box_x(b, -0.27, -0.35, 0.92, 1.12, 1.78, 0, 2, thickness=0.05, back_mat="timber", emit_mat="sign")
    # flag pole with orange-red flag near corner
    b.rod((-1.8, -1.85, 0.12), (-1.8, -1.85, 3.6), 0.04, 6, "chrome")
    b.quad((-1.80, -1.85, 3.55), (-1.80, -2.75, 3.48), (-1.80, -2.70, 3.08), (-1.80, -1.85, 3.15),
           "vermilion", 1.0, None, (-1, 0, 0))
    # track barrier blocks (red/white) and tire stack
    for i in range(3):
        mat = "cream" if i % 2 == 0 else "vermilion"
        b.box(-2.35 + i * 0.95, -1.55 + i * 0.95, -2.8, -2.1, 0.12, 0.55, mat, 1.0)
    for i in range(4):
        b.rod((1.15, -2.15 + i * 0.04, 0.22 + i * 0.24), (1.15, -2.45 + i * 0.04, 0.22 + i * 0.24), 0.25, 14, "shadow")
    # fire extinguisher & bucket
    b.rod((-0.05, -1.95, 0.12), (-0.05, -1.95, 0.72), 0.11, 10, "vermilion")
    b.box(-0.16, 0.06, -2.03, -1.87, 0.72, 0.86, "iron", 0.8)
    b.cone(0.45, -1.95, 0.12, 0.48, 0.16, 0.20, 12, "chrome", caps=(True, False))
    # bench
    bench(b, 1.4, -1.25, 0.12, length=1.25, yaw=0.0)
    return b


# ---------------------------------------------------------------------------
# 7. Retro desert gas station / diner + classic roadster
# ---------------------------------------------------------------------------
def build_gas_station():
    b = Builder()
    rng = random.Random(88)
    # Deep concrete pad with cracked apron.
    b.box(-8.2, 7.6, -5.7, 4.6, -2.4, 0.14, "gravel", 1.6)
    b.box(-6.8, 5.4, -4.7, -1.7, 0.10, 0.22, "trim", 2.0)
    # Shop building x=-5.6..1.8, y=1.1..4.1, flat roof with parapet.
    sx0, sx1, sy0, sy1 = -5.6, 1.8, 1.15, 4.15
    b.box(sx0, sx1, sy0, sy1, 0.14, 3.65, "plaster", 2.0)
    # teal lower band & red stripe
    b.box(sx0 - 0.04, sx1 + 0.04, sy0 - 0.04, sy0, 0.14, 0.95, "teal", 1.2)
    b.box(sx0 - 0.04, sx1 + 0.04, sy0 - 0.05, sy0, 3.05, 3.34, "vermilion", 1.2)
    # roof slab/parapet
    b.box(sx0 - 0.30, sx1 + 0.30, sy0 - 0.30, sy1 + 0.30, 3.65, 3.92, "trim", 1.6)
    b.box(sx0 - 0.30, sx1 + 0.30, sy0 - 0.30, sy0 - 0.06, 3.92, 4.30, "teal", 1.2)
    b.box(sx0 - 0.30, sx0 - 0.06, sy0 - 0.30, sy1 + 0.30, 3.92, 4.30, "teal", 1.2)
    b.box(sx1 + 0.06, sx1 + 0.30, sy0 - 0.30, sy1 + 0.30, 3.92, 4.30, "teal", 1.2)
    # roof sign frame & panel facing -Y and -X
    sign_box_y(b, -1.9, sy0 - 0.55, 4.4, 4.45, 5.65, 2, 0, thickness=0.12, back_mat="iron")
    for xx in (-3.9, 0.1):
        b.rod((xx, sy0 - 0.20, 3.92), (xx, sy0 - 0.50, 4.45), 0.04, 6, "iron")
    # shop storefront: windows + door
    for xx in (sx0 + 0.45, sx0 + 2.10, sx0 + 3.75):
        window_quad(b, (xx + 1.35, sy0 - 0.075, 1.10), (xx, sy0 - 0.075, 1.10),
                    (xx, sy0 - 0.075, 2.78), (xx + 1.35, sy0 - 0.075, 2.78))
        b.box(xx - 0.07, xx + 1.42, sy0 - 0.11, sy0 - 0.05, 1.02, 1.12, "chrome", 0.8)
        b.box(xx - 0.07, xx + 1.42, sy0 - 0.11, sy0 - 0.05, 2.76, 2.86, "chrome", 0.8)
        for mx in (xx, xx + 0.675, xx + 1.35):
            b.box(mx - 0.04, mx + 0.04, sy0 - 0.12, sy0 - 0.06, 1.12, 2.78, "chrome", 0.8)
    # glass entry door
    b.box(sx0 + 5.25, sx0 + 5.95, sy0 - 0.10, sy0 - 0.02, 0.14, 2.55, "carglass", 1.0)
    b.box(sx0 + 5.20, sx0 + 6.00, sy0 - 0.14, sy0 - 0.06, 2.55, 2.68, "chrome", 0.8)
    b.box(sx0 + 5.20, sx0 + 5.30, sy0 - 0.14, sy0 - 0.06, 0.14, 2.55, "chrome", 0.8)
    b.box(sx0 + 5.90, sx0 + 6.00, sy0 - 0.14, sy0 - 0.06, 0.14, 2.55, "chrome", 0.8)
    b.box(sx0 + 5.79, sx0 + 5.85, sy0 - 0.17, sy0 - 0.12, 1.10, 1.42, "chrome", 0.8)
    # open sign in window
    sign_box_y(b, sx0 + 2.78, sy0 - 0.10, 1.10, 1.95, 2.50, 1, 2, thickness=0.04, back_mat="shadow", emit_mat="sign")
    # striped awning over storefront
    for k in range(8):
        xa = sx0 + 0.25 + k * 0.80
        mat = "vermilion" if k % 2 == 0 else "cream"
        b.poly([(xa, sy0 - 0.30, 2.92), (xa + 0.80, sy0 - 0.30, 2.92),
                (xa + 0.80, sy0 - 1.15, 2.62), (xa, sy0 - 1.15, 2.62)], mat, 1.0, None, (0, 0, 1))
    b.box(sx0 + 0.15, sx1 - 0.15, sy0 - 1.24, sy0 - 1.14, 2.54, 2.66, "cream", 1.0)
    # Canopy over pumps: x=-1.2..5.4, y=-3.2..0.5
    cx0, cx1, cy0, cy1 = -1.2, 5.6, -3.3, 0.6
    for px, py in ((cx0 + 0.5, cy0 + 0.45), (cx1 - 0.5, cy0 + 0.45), (cx0 + 0.5, cy1 - 0.45), (cx1 - 0.5, cy1 - 0.45)):
        b.box(px - 0.16, px + 0.16, py - 0.16, py + 0.16, 0.14, 3.02, "chrome", 0.8)
        b.box(px - 0.22, px + 0.22, py - 0.22, py + 0.22, 0.14, 0.38, "stone", 1.8)
        b.box(px - 0.21, px + 0.21, py - 0.21, py + 0.21, 2.92, 3.08, "teal", 1.2)
    # canopy roof slab & teal fascia
    b.box(cx0 - 0.25, cx1 + 0.25, cy0 - 0.25, cy1 + 0.25, 3.04, 3.34, "cream", 1.6)
    b.box(cx0 - 0.25, cx1 + 0.25, cy0 - 0.25, cy0 - 0.06, 3.34, 3.92, "teal", 1.2)
    b.box(cx0 - 0.25, cx1 + 0.25, cy1 + 0.06, cy1 + 0.25, 3.34, 3.92, "teal", 1.2)
    b.box(cx0 - 0.25, cx0 - 0.06, cy0 - 0.25, cy1 + 0.25, 3.34, 3.92, "teal", 1.2)
    b.box(cx1 + 0.06, cx1 + 0.25, cy0 - 0.25, cy1 + 0.25, 3.34, 3.92, "teal", 1.2)
    # canopy fascia signs (front -Y and approach -X)
    sign_box_y(b, 2.2, cy0 - 0.26, 5.6, 3.38, 3.90, 2, 0, thickness=0.05, back_mat="teal")
    sign_box_x(b, cx0 - 0.26, -1.35, 2.4, 3.38, 3.90, 2, 0, thickness=0.05, back_mat="teal")
    # underside ceiling light strips
    for xx in (0.0, 1.8, 3.6):
        b.box(xx - 0.45, xx + 0.45, -1.6, -1.2, 3.0, 3.05, "lantern", 0.8)
    # Vintage gas pumps under canopy
    for px in (0.35, 2.65):
        py = -1.55
        b.box(px - 0.45, px + 0.45, py - 0.30, py + 0.30, 0.14, 0.34, "stone", 1.8)
        b.box(px - 0.36, px + 0.36, py - 0.25, py + 0.25, 0.34, 1.86, "cream", 1.2)
        b.box(px - 0.40, px + 0.40, py - 0.27, py + 0.27, 1.30, 1.50, "vermilion", 1.0)
        # dial face front (-Y)
        bl = (px - 0.28, py - 0.262, 1.52)
        br = (px + 0.28, py - 0.262, 1.52)
        tr = (px + 0.28, py - 0.262, 1.84)
        tl = (px - 0.28, py - 0.262, 1.84)
        # Dial face uses the cream gauge cell (atlas column 3, row 2).
        b.quad(bl, br, tr, tl, "sign", 1.0, [(1.0, 0.25), (0.75, 0.25), (0.75, 0.5), (1.0, 0.5)], None)
        # globe on top
        b.cone(px, py, 1.86, 2.02, 0.22, 0.16, 12, "chrome", caps=(False, False))
        b.sphere(px, py, 2.16, 0.20, 0.20, 0.20, "glowred", 12, 6)
        # hose loop & nozzle
        for k in range(5):
            ang = pi * k / 4
            hx0 = px + 0.44
            b.rod((hx0, py - 0.12 + 0.10 * sin(ang), 1.42 - k * 0.20),
                  (hx0 + 0.05, py - 0.12 + 0.10 * sin(ang + 0.6), 1.22 - k * 0.20), 0.025, 6, "shadow")
        b.box(px + 0.36, px + 0.46, py - 0.20, py - 0.08, 0.72, 1.10, "chrome", 0.8)
    # tall pole sign facing -X near approach corner
    spx, spy = -7.35, -4.35
    b.box(spx - 0.35, spx + 0.35, spy - 0.35, spy + 0.35, 0.14, 0.85, "stone", 1.8)
    b.rod((spx, spy, 0.85), (spx, spy, 8.7), 0.16, 8, "chrome")
    # starburst top: sphere + 8 spikes
    b.sphere(spx, spy, 8.55, 0.45, 0.45, 0.45, "glowred", 12, 6)
    for k in range(8):
        ang = 2 * pi * k / 8
        b.rod((spx, spy + 0.45 * cos(ang), 8.55 + 0.45 * sin(ang)),
              (spx, spy + 0.85 * cos(ang), 8.55 + 0.85 * sin(ang)), 0.06, 5, "glowred")
    sign_box_x(b, spx - 0.30, spy, 3.1, 5.45, 7.65, 2, 0, thickness=0.15, back_mat="teal")
    sign_box_x(b, spx - 0.30, spy, 2.9, 3.55, 5.35, 3, 0, thickness=0.12, back_mat="iron")
    # ice chest, oil rack, tire stack, bench, small cactus planters
    b.box(-7.1, -5.7, 0.8, 1.75, 0.14, 1.25, "cream", 1.2)
    b.box(-7.15, -5.65, 0.76, 1.79, 1.25, 1.38, "teal", 1.2)
    sign_box_y(b, -6.4, 0.76, 1.2, 0.45, 1.10, 3, 0, thickness=0.04, back_mat="cream", emit_mat="vending")
    for row in range(2):
        for col in range(4):
            b.rod((-7.2 + col * 0.26, 2.0, 0.14 + row * 0.42), (-7.2 + col * 0.26, 2.0, 0.56 + row * 0.42), 0.11, 10, "rust")
    for i in range(3):
        b.rod((6.0, 2.4, 0.36 + i * 0.30), (6.0, 2.98, 0.36 + i * 0.30), 0.38, 10, "shadow")
    bench(b, -3.9, -3.0, 0.14, length=1.6)
    # utility pole at rear corner
    b.rod((6.6, 3.9, 0.14), (6.6, 3.9, 8.4), 0.14, 8, "timber")
    b.box(5.8, 7.4, 3.82, 3.98, 7.55, 7.72, "timber", 1.1)
    # classic roadster parked at right under canopy edge, front +X
    car = Builder()
    add_classic_roadster(car, paint="teal", accent="cream")
    merge_builder(b, car, dx=4.05, dy=-4.25, dz=0.16, yaw=-0.12)
    # small desert shrubs in planters
    shrub(b, -5.35, 1.0, 0.14, 0.65, rng)
    shrub(b, 5.9, 0.8, 0.14, 0.72, rng)
    return b


# ---------------------------------------------------------------------------
# 8. Sandstone rock arch
# ---------------------------------------------------------------------------
def build_rock_arch():
    b = Builder()
    rng = random.Random(99)
    # Asymmetric weathered sandstone arch spanning the road; local +X is depth through the opening.
    # The legs are sunk below grade (z=-2.2) so terrain never reveals a floating edge.
    N = 26
    stations = []
    for i in range(N + 1):
        t = i / N
        ang = pi * (1.0 - t)
        y = -11.4 + 22.8 * t + 0.75 * sin(t * pi * 2.0)
        z = -2.2 + (12.2 + 2.2) * (max(0.0, sin(ang)) ** 0.62)
        rad = 2.15 + 0.95 * (1.0 - max(0.0, sin(ang))) ** 1.5 + 0.22 * sin(t * pi * 3.0 + 0.8)
        stations.append((y, z, rad, t))
    seg = 16
    rings = []
    for i, (y, z, rad, t) in enumerate(stations):
        y0, z0, _ = stations[max(0, i - 1)][:3]
        y1, z1, _ = stations[min(N, i + 1)][:3]
        ty, tz = y1 - y0, z1 - z0
        tl = max(1e-5, sqrt(ty * ty + tz * tz))
        ty /= tl; tz /= tl
        ny, nz = -tz, ty
        ring = []
        for s in range(seg):
            a = 2 * pi * s / seg
            flute = 1.0 + 0.11 * _fbm2(t * 4.6, sin(a) * 1.6 + cos(a) * 1.2, 11.0) + 0.055 * sin(3 * a + t * 8.0)
            strata = 1.0 + 0.065 * sin(z * 1.15 + 0.9 * sin(t * 5.5)) + 0.03 * sin(z * 3.1 + t * 3.0)
            dx = rad * 1.35 * cos(a) * flute * strata * (1.0 + 0.08 * max(0.0, sin(a)) * sin(t * 9.0))
            dx += 0.35 * _fbm2(t * 2.8, 0.3, 17.0)
            dr = rad * 0.92 * sin(a) * flute * strata
            ring.append((dx, y + ny * dr, z + nz * dr))
        rings.append(ring)
    tile = TILE["sandstone"]
    def uv(p):
        return (p[1] / tile, p[2] / tile)
    for i in range(N):
        cyc = 0.5 * (stations[i][0] + stations[i + 1][0])
        czc = 0.5 * (stations[i][1] + stations[i + 1][1])
        for s in range(seg):
            s1 = (s + 1) % seg
            a, bb, c, d = rings[i][s], rings[i][s1], rings[i + 1][s1], rings[i + 1][s]
            mid = ((a[0] + c[0]) * 0.5, (a[1] + c[1]) * 0.5, (a[2] + c[2]) * 0.5)
            out = (mid[0], mid[1] - cyc, mid[2] - czc)
            b.poly([a, bb, c, d], "sandstone", tile, [uv(a), uv(bb), uv(c), uv(d)], out, smooth=True)
    for ring_idx, flip in ((0, True), (N, False)):
        ring = rings[ring_idx]
        pts = list(reversed(ring)) if flip else ring
        b.poly(pts, "sandstone", tile, [uv(p) for p in pts], (0, 0, -1))
    # Eroded horizontal strata slabs / ledges hugging the shoulders and legs.
    for k, (yy, zz, xx, sx, sy, sz) in enumerate((
            (-11.0, 2.6, 0.1, 3.3, 2.0, 1.15), (-10.5, 5.6, -0.2, 2.6, 1.7, 0.9),
            (-8.7, 8.1, 0.2, 2.0, 1.7, 0.8), (8.9, 8.0, -0.15, 2.1, 1.7, 0.8),
            (10.5, 5.4, 0.2, 2.7, 1.8, 1.0), (11.0, 2.4, -0.1, 3.4, 2.1, 1.2))):
        boulder(b, xx, yy, zz, sx, sy, sz, "sandstone", seed=1200 + k, seg=12, rings=7, rough=0.20, strata=0.06)
    # Talus boulders and fallen slabs clustered at both feet.
    for i in range(34):
        side = -1 if i % 2 == 0 else 1
        yy = side * rng.uniform(8.4, 13.0)
        xx = rng.uniform(-4.6, 4.6)
        big = 1.0 if i % 5 else 1.55
        zz = rng.uniform(0.05, 0.55) * big
        boulder(b, xx, yy, zz, rng.uniform(0.55, 1.55) * big, rng.uniform(0.5, 1.35) * big,
                rng.uniform(0.38, 0.95) * big, "sandstone", seed=1300 + i, seg=10, rings=6, rough=0.26, strata=0.05)
    return b


# ---------------------------------------------------------------------------
# 9. Layered desert mesa / butte
# ---------------------------------------------------------------------------
def build_mesa():
    b = Builder()
    rng = random.Random(123)
    seg = 32
    levels = 24
    maxh = 14.4
    grids = []
    def profile(t):
        # talus apron -> vertical fluted cliffs -> slightly overhanging caprock
        talus = 1.0 - 0.30 * (t ** 0.55) if t < 0.20 else 1.0 - 0.30 * (0.20 ** 0.55)
        wall = 1.0 - 0.26 * max(0.0, min(1.0, (t - 0.20) / 0.64))
        cap = 1.0 + 0.055 * max(0.0, min(1.0, (t - 0.84) / 0.10))
        return talus * wall * cap
    for li in range(levels + 1):
        t = li / levels
        z = -1.4 + (maxh + 1.4) * t
        rr = profile(min(1.0, max(0.0, (z + 0.6) / maxh)))
        ledge = 1.0 + 0.045 * sin(z * 2.05 + 0.8) * (1.0 if 0.12 < t < 0.9 else 0.3)
        row = []
        for s in range(seg):
            ang = 2 * pi * s / seg
            ca, sa = cos(ang), sin(ang)
            flute = 1.0 + 0.09 * _fbm2(ang * 2.2, z * 0.30, 5.0) + 0.055 * sin(5 * ang + 0.7 * sin(z * 0.55 + 1.1)) + 0.03 * sin(11 * ang + 2.0)
            rx = 15.4 * rr * ledge * flute
            ry = 9.7 * rr * ledge * flute
            px = (abs(ca) ** 0.80) * (1 if ca >= 0 else -1) * rx
            py = (abs(sa) ** 0.80) * (1 if sa >= 0 else -1) * ry
            pz = z + 0.14 * _fbm2(ang * 1.6, z * 0.45, 19.0)
            row.append((px, py, pz))
        grids.append(row)
    tile = TILE["sandstone"]
    def uvz(p):
        return (p[0] / tile, p[2] / tile)
    for li in range(levels):
        for s in range(seg):
            s1 = (s + 1) % seg
            a, bb, c, d = grids[li][s], grids[li][s1], grids[li + 1][s1], grids[li + 1][s]
            mid = ((a[0] + c[0]) * 0.5, (a[1] + c[1]) * 0.5, (a[2] + c[2]) * 0.5)
            b.poly([a, bb, c, d], "sandstone", tile, [uvz(a), uvz(bb), uvz(c), uvz(d)], (mid[0], mid[1], 0.0), smooth=True)
    # Eroded domed caprock summit (inner ring + centre fan).
    top = grids[-1]
    ring_in = []
    for s in range(seg):
        a = 2 * pi * s / seg
        f = 1.0 + 0.08 * _fbm2(a * 2.4, 4.4, 7.0)
        ring_in.append((top[s][0] * 0.52 * f, top[s][1] * 0.52 * f, maxh + 0.42 + 0.10 * _fbm2(a * 1.9, 0.7, 9.0)))
    cx, cy, cz = 0.0, 0.0, maxh + 0.55
    for s in range(seg):
        s1 = (s + 1) % seg
        b.poly([top[s], top[s1], ring_in[s1], ring_in[s]], "sandstone", tile,
               [uvz(top[s]), uvz(top[s1]), uvz(ring_in[s1]), uvz(ring_in[s])], (top[s][0], top[s][1], 2.0), smooth=True)
        b.tri(ring_in[s], ring_in[s1], (cx, cy, cz), "sandstone", tile,
              [uvz(ring_in[s]), uvz(ring_in[s1]), uvz((cx, cy, cz))], (ring_in[s][0], ring_in[s][1], 1.0), smooth=True)

    def pillar(px, py, h, rad, seed):
        segs = 10
        prev = None
        for k in range(segs + 1):
            t = k / segs
            z = -0.6 + h * t
            rr = rad * (1.05 - 0.52 * t) * (1.0 + 0.10 * sin(z * 2.3 + seed)) * (1.0 + 0.18 * max(0.0, (t - 0.78) / 0.22))
            row = []
            for s in range(12):
                a = 2 * pi * s / 12
                f = 1.0 + 0.10 * _fbm2(a * 2.0 + seed, z * 0.5, seed)
                row.append((px + cos(a) * rr * f, py + sin(a) * rr * f, z))
            if prev is not None:
                for s in range(12):
                    s1 = (s + 1) % 12
                    mid = ((prev[s][0] + row[s1][0]) * 0.5 - px, (prev[s][1] + row[s1][1]) * 0.5 - py, 0.0)
                    b.poly([prev[s], prev[s1], row[s1], row[s]], "sandstone", tile,
                           [uvz(prev[s]), uvz(prev[s1]), uvz(row[s1]), uvz(row[s])], mid, smooth=True)
            prev = row
        b.poly(prev, "sandstone", tile, [uvz(p) for p in prev], (0, 0, 1), smooth=True)

    # Eroded hoodoo pillars attached to the talus apron (part of the same mesa cluster).
    pillar(11.8, 5.6, 5.8, 1.7, 3.1)
    pillar(-12.6, 4.2, 4.2, 1.45, 7.3)
    pillar(-4.8, 9.8, 3.4, 1.2, 11.7)
    # Talus apron boulders around the base.
    for i in range(38):
        ang = rng.uniform(0, 2 * pi)
        rad = rng.uniform(11.0, 17.2)
        px = rad * cos(ang)
        py = rad * 0.62 * sin(ang)
        big = 1.0 if i % 6 else 1.5
        boulder(b, px, py, rng.uniform(0.05, 0.85) * big, rng.uniform(0.8, 2.3) * big, rng.uniform(0.7, 1.9) * big,
                rng.uniform(0.45, 1.35) * big, "sandstone", seed=1400 + i, seg=10, rings=6, rough=0.25, strata=0.05)
    return b


# ---------------------------------------------------------------------------
# 10. Farm windpump / water pumper
# ---------------------------------------------------------------------------
def build_windpump():
    b = Builder()
    # Footings
    base_half = 1.55
    top_half = 0.38
    H = 10.8
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    def leg(t, c):
        h = base_half + (top_half - base_half) * t
        return (c[0] * h, c[1] * h, 0.15 + H * t)
    for ci, c in enumerate(corners):
        b.box(c[0] * base_half - 0.22, c[0] * base_half + 0.22, c[1] * base_half - 0.22, c[1] * base_half + 0.22,
              0.05, 0.55, "stone", 1.8)
        b.rod((c[0] * base_half, c[1] * base_half, 0.45), leg(1.0, c), 0.055, 6, "iron")
    # Horizontal & diagonal braces
    n_sections = 6
    for k in range(n_sections):
        t0 = k / n_sections
        t1 = (k + 1) / n_sections
        for i in range(4):
            c0 = corners[i]; c1 = corners[(i + 1) % 4]
            a0, b0 = leg(t0, c0), leg(t0, c1)
            a1, b1 = leg(t1, c0), leg(t1, c1)
            b.rod(a0, b0, 0.035, 5, "iron")
            # alternate diagonal direction for realistic lattice
            if k % 2 == 0:
                b.rod(a0, b1, 0.028, 4, "rust")
            else:
                b.rod(b0, a1, 0.028, 4, "rust")
        # girts
        for c in corners:
            b.rod(leg(t0, c), leg(t1, c), 0.038, 5, "iron") if False else None
    # Top platform and railing
    b.box(-0.52, 0.52, -0.52, 0.52, H + 0.10, H + 0.20, "timber", 1.1)
    for c in corners:
        px, py = c[0] * 0.48, c[1] * 0.48
        b.rod((px, py, H + 0.20), (px, py, H + 1.15), 0.03, 5, "iron")
    for i in range(4):
        c0 = corners[i]; c1 = corners[(i + 1) % 4]
        b.rod((c0[0] * 0.48, c0[1] * 0.48, H + 1.10), (c1[0] * 0.48, c1[1] * 0.48, H + 1.10), 0.03, 5, "iron")
    # Gearbox
    b.box(-0.40, 0.40, -0.34, 0.34, H + 0.20, H + 0.85, "rust", 1.0)
    b.cone(0.55, 0.0, H + 0.50, H + 0.58, 0.22, 0.22, 12, "iron", caps=(True, True))
    # Tail boom and vane
    b.rod((-0.30, 0.0, H + 0.55), (-3.4, 0.0, H + 0.55), 0.045, 6, "iron")
    # Tail vane fin (vertical plane X-Z, thin in Y)
    b.poly([(-2.5, 0.0, H + 0.42), (-4.3, 0.0, H + 0.35), (-4.5, 0.0, H + 1.55), (-2.8, 0.0, H + 1.35)],
           "teal", 1.2, None, (0, -1, 0))
    b.poly([(-2.5, 0.025, H + 0.42), (-4.3, 0.025, H + 0.35), (-4.5, 0.025, H + 1.55), (-2.8, 0.025, H + 1.35)],
           "teal", 1.2, None, (0, 1, 0))
    b.poly([(-2.5, 0.025, H + 0.42), (-4.3, 0.025, H + 0.35), (-4.3, 0.0, H + 0.35), (-2.5, 0.0, H + 0.42)],
           "teal", 1.2, None, (0, 0, -1))
    # emblem panel on vane (facing -Y and +Y)
    b.quad((-2.75, -0.03, H + 0.55), (-4.05, -0.03, H + 0.52), (-4.20, -0.03, H + 1.35), (-2.95, -0.03, H + 1.22),
           "cream", 1.0, None, (0, -1, 0))
    b.quad((-2.95, 0.03, H + 1.22), (-4.20, 0.03, H + 1.35), (-4.05, 0.03, H + 0.52), (-2.75, 0.03, H + 0.55),
           "cream", 1.0, None, (0, 1, 0))
    # Rotor hub shaft along X at x=0.6
    hub_x = 0.72
    hub_z = H + 0.54
    b.rod((0.35, 0.0, hub_z), (hub_x + 0.10, 0.0, hub_z), 0.11, 10, "iron")
    # Wheel rim (segmented ring in Y-Z plane at x=hub_x)
    R = 2.35
    n_rim = 28
    for i in range(n_rim):
        a0 = 2 * pi * i / n_rim
        a1 = 2 * pi * (i + 1) / n_rim
        p0 = (hub_x, R * cos(a0), hub_z + R * sin(a0))
        p1 = (hub_x, R * cos(a1), hub_z + R * sin(a1))
        b.rod(p0, p1, 0.032, 5, "trim")
    # Blades: 18 pitched sheet-metal blades
    n_blades = 18
    for i in range(n_blades):
        ang = 2 * pi * i / n_blades
        r0, r1 = 0.48, R - 0.04
        w0, w1 = 0.13, 0.27
        # Blade plane tangent to wheel with pitch around radial axis
        ca, sa = cos(ang), sin(ang)
        # radial unit in YZ: (0, ca, sa), tangent: (0, -sa, ca)
        # pitch rotates chord from tangent toward X
        pitch = radians(24.0)
        cx_dir, cy_dir, cz_dir = cos(pitch), 0.0, sin(pitch)
        def BP(r, side):
            # chord offset along combined tangent/X
            off = side * (w0 + (w1 - w0) * (r - r0) / (r1 - r0))
            y = r * ca + off * (-sa) * cos(pitch)
            z = hub_z + r * sa + off * ca * cos(pitch)
            x = hub_x + 0.02 + off * sin(pitch)
            return (x, y, z)
        # two faces (front & back) as thin quad with slight thickness via two surfaces
        p_a = BP(r0, -1); p_bb = BP(r1, -1); p_c = BP(r1, 1); p_d = BP(r0, 1)
        b.poly([p_a, p_bb, p_c, p_d], "corrugated", 1.2, None, (1, 0, 0), smooth=False)
        # thickness offset along X
        t = 0.025
        q_a = (p_a[0] + t, p_a[1], p_a[2]); q_bb = (p_bb[0] + t, p_bb[1], p_bb[2])
        q_c = (p_c[0] + t, p_c[1], p_c[2]); q_d = (p_d[0] + t, p_d[1], p_d[2])
        b.poly([q_a, q_d, q_c, q_bb], "corrugated", 1.2, None, (-1, 0, 0), smooth=False)
        for e0, e1 in ((p_a, p_bb), (p_bb, p_c), (p_c, p_d), (p_d, p_a)):
            pass
    # wheel spokes (thin rods hub to rim)
    for i in range(6):
        ang = 2 * pi * i / 6 + 0.2
        b.rod((hub_x + 0.06, 0.1 * cos(ang), hub_z + 0.1 * sin(ang)),
              (hub_x, (R - 0.05) * cos(ang), hub_z + (R - 0.05) * sin(ang)), 0.025, 4, "iron")
    # Water tank & trough at base
    b.cone(2.4, -1.7, 0.05, 1.65, 0.85, 0.85, 18, "corrugated", caps=(True, True), smooth=True)
    for zz in (0.15, 0.85, 1.58):
        b.cone(2.4, -1.7, zz, zz + 0.06, 0.88, 0.88, 18, "iron", caps=(False, False))
    b.box(3.5, 5.5, -2.2, -1.1, 0.10, 0.68, "timber", 1.1)
    b.box(3.42, 5.58, -2.28, -1.02, 0.58, 0.72, "corrugated", 1.2)
    b.rod((1.3, 1.3, 0.55), (2.1, -1.7, 0.65), 0.055, 7, "rust")
    b.rod((0.45, 0.45, 0.55), (1.2, 1.1, 0.55), 0.05, 7, "iron")
    # Ladder rungs up one leg
    for k in range(14):
        t = 0.08 + 0.062 * k
        h = base_half + (top_half - base_half) * t
        z = 0.15 + H * t
        b.rod((-h, -h, z), (h, -h, z), 0.022, 4, "iron")
    return b


# ---------------------------------------------------------------------------
# Export utilities
# ---------------------------------------------------------------------------
def add_palm_tree(b, x, y, z0, height, lean_x, lean_y, rng, frond_count=20):
    """Original date palm: ringed curved trunk with wrapped photo-bark UVs, dense multi-layer
    pinnate crown (arching, upright young and hanging dead-skirt fronds) plus date clusters."""
    segs = 12
    pts = []
    for k in range(segs + 1):
        t = k / segs
        sway = 0.10 * sin(t * pi * 1.1)
        pts.append((x + lean_x * (t ** 1.8) + sway * (-lean_y), y + lean_y * (t ** 1.8) + sway * lean_x, z0 + height * t))
    top = pts[-1]
    sides = 10
    prev_ring = None
    prev_v = 0.0
    for k in range(segs + 1):
        t = k / segs
        a = pts[k]
        if k == 0:
            axis = (pts[1][0] - a[0], pts[1][1] - a[1], pts[1][2] - a[2])
        elif k == segs:
            axis = (a[0] - pts[k - 1][0], a[1] - pts[k - 1][1], a[2] - pts[k - 1][2])
        else:
            axis = (pts[k + 1][0] - pts[k - 1][0], pts[k + 1][1] - pts[k - 1][1], pts[k + 1][2] - pts[k - 1][2])
        ln = max(1e-5, sqrt(sum(v * v for v in axis)))
        d = tuple(v / ln for v in axis)
        ux = (-d[1], d[0], 0.0)
        ul = sqrt(ux[0] ** 2 + ux[1] ** 2)
        ux = tuple(v / ul for v in ux) if ul > 1e-5 else (1.0, 0.0, 0.0)
        vx = (d[1] * ux[2] - d[2] * ux[1], d[2] * ux[0] - d[0] * ux[2], d[0] * ux[1] - d[1] * ux[0])
        # basal flare, gentle taper and ringed leaf-scar collars
        r = (0.34 * (1.0 - t) + 0.18 * t) * (1.0 + 0.26 * (1.0 - min(1.0, t * 7.0)) ** 2)
        if k % 2 == 1:
            r *= 1.055
        ring = [tuple(a[i] + r * (cos(2 * pi * s / sides) * ux[i] + sin(2 * pi * s / sides) * vx[i]) for i in range(3))
                for s in range(sides)]
        if prev_ring is not None:
            circum = 2 * pi * r
            for s in range(sides):
                s1 = (s + 1) % sides
                u0, u1 = s / sides * circum / 1.5, (s + 1) / sides * circum / 1.5
                v0, v1 = prev_v / 1.5, (prev_v + height / segs) / 1.5
                mid = (ring[s][0] + ring[s1][0] - a[0] - pts[k - 1][0],
                       ring[s][1] + ring[s1][1] - a[1] - pts[k - 1][1],
                       ring[s][2] + ring[s1][2] - a[2] - pts[k - 1][2])
                b.poly([prev_ring[s], prev_ring[s1], ring[s1], ring[s]], "palmbark", 1.5,
                       [(u0, v0), (u1, v0), (u1, v1), (u0, v1)], mid, smooth=True)
            prev_v += height / segs
        prev_ring = ring
    # Crown shaft bulge at the top of the trunk.
    b.sphere(top[0], top[1], top[2] - 0.10, 0.29, 0.29, 0.42, "palmbark", 10, 5)

    def frond(ang, L, up0, droop, steps, mat_a, mat_b, pairs, young=False):
        rach = []
        for k in range(steps + 1):
            t = k / steps
            reach = L * t * (1.0 - 0.15 * t)
            zz = top[2] + 0.08 + up0 * L * t - droop * L * t * t
            rach.append((top[0] + cos(ang) * reach, top[1] + sin(ang) * reach, zz))
        for k in range(steps):
            r0 = 0.060 * (1.0 - k / steps) + 0.016
            r1 = 0.060 * (1.0 - (k + 1) / steps) + 0.012
            b.rod(rach[k], rach[k + 1], 0.5 * (r0 + r1), 5, mat_a, tile=1.0, caps=(False, False), smooth=True)
        latx, laty = -sin(ang), cos(ang)

        def at(s):
            f = s * steps
            i0 = min(steps - 1, int(f))
            w = f - i0
            a0, a1 = rach[i0], rach[i0 + 1]
            p = tuple(a0[i] + (a1[i] - a0[i]) * w for i in range(3))
            tg = (a1[0] - a0[0], a1[1] - a0[1], a1[2] - a0[2])
            tl = max(1e-4, sqrt(sum(v * v for v in tg)))
            return p, tuple(v / tl for v in tg)

        for j in range(pairs):
            s = 0.12 + 0.86 * (j / max(1, pairs - 1))
            base, tg = at(s)
            tx, ty, tz = tg
            ll = (1.04 - 0.60 * s) * (L / 3.8) * rng.uniform(0.86, 1.12)
            for side in (-1, 1):
                sweep = 0.40 if not young else 0.22
                drop = 0.34 if not young else 0.16
                ex = base[0] + latx * side * ll * 0.82 + tx * ll * sweep
                ey = base[1] + laty * side * ll * 0.82 + ty * ll * sweep
                ez = base[2] + tz * ll * sweep - ll * drop + (0.06 if not young else 0.12)
                wb = 0.062 * (L / 3.8)
                p0 = (base[0] - tx * wb, base[1] - ty * wb, base[2] - tz * wb)
                p1 = (base[0] + tx * wb, base[1] + ty * wb, base[2] + tz * wb)
                mat = mat_b if (j + (0 if side < 0 else 1)) % 4 == 0 else mat_a
                b.tri(p0, p1, (ex, ey, ez), mat, 1.0, [(0.0, 0.04), (1.0, 0.04), (0.5, 0.98)], None)
        base, tg = at(1.0)
        tip = (base[0] + tg[0] * 0.55, base[1] + tg[1] * 0.55, base[2] + tg[2] * 0.55 - 0.24)
        p0 = (base[0] + latx * 0.035, base[1] + laty * 0.035, base[2])
        p1 = (base[0] - latx * 0.035, base[1] - laty * 0.035, base[2])
        b.tri(p0, p1, tip, mat_a, 1.0, [(0.0, 0.1), (1.0, 0.1), (0.5, 0.96)], None)

    # Main arching crown fronds (some lifted higher for a fuller rounded crown silhouette).
    for fi in range(frond_count):
        ang = 2 * pi * fi / frond_count + rng.uniform(-0.14, 0.14)
        L = rng.uniform(3.4, 4.5)
        up0 = rng.uniform(0.42, 0.80) + (0.20 if fi % 3 == 0 else 0.0)
        droop = rng.uniform(1.05, 1.44)
        frond(ang, L, up0, droop, 9, "palm", "palmleaf", 15, young=False)
    # Upright young fronds in the crown centre.
    for fi in range(4):
        ang = 2 * pi * fi / 4 + 0.55 + rng.uniform(-0.2, 0.2)
        frond(ang, rng.uniform(2.2, 2.9), rng.uniform(1.35, 1.80), rng.uniform(0.70, 1.00), 7, "palmleaf", "palmleaf", 11, young=True)
    # Hanging dead skirt fronds under the crown.
    for fi in range(5):
        ang = 2 * pi * fi / 5 + rng.uniform(-0.25, 0.25)
        frond(ang, rng.uniform(2.2, 2.9), rng.uniform(-0.42, -0.12), rng.uniform(1.55, 2.00), 7, "palmdead", "palmdead", 10, young=False)
    # Date bunch below the crown.
    for k in range(4):
        aa = 2 * pi * k / 4 + 0.3
        b.sphere(top[0] + 0.32 * cos(aa), top[1] + 0.32 * sin(aa), top[2] - 0.46,
                 0.16, 0.16, 0.22, "palmbark", 7, 4)


def build_mirror():
    """Striped-pole convex traffic mirror for hairpins, facing the approach (-X)."""
    b = Builder()
    b.box(-0.32, 0.32, -0.32, 0.32, -1.0, 0.22, "stone", 1.8)
    for k in range(7):
        mat = "vermilion" if k % 2 == 0 else "cream"
        z0 = 0.22 + k * 0.42
        b.cone(0.0, 0.0, z0, z0 + 0.42, 0.06, 0.06, 10, mat, caps=(False, False))
    b.rod((0.0, 0.0, 3.2), (-0.16, 0.0, 3.55), 0.045, 6, "iron")
    zc, R = 3.72, 0.64
    def ring(xr, rad, seg=20):
        return [(xr, rad * cos(2 * pi * s / seg), zc + rad * sin(2 * pi * s / seg)) for s in range(seg)]
    b.prism(ring(-0.06, R * 1.05), ring(-0.28, R), "vermilion", 1.0, caps=(True, True))
    b.prism(ring(-0.30, R * 1.08), ring(-0.34, R * 1.08), "vermilion", 1.0, caps=(True, True))
    b.prism(ring(-0.35, R * 0.86), ring(-0.37, R * 0.86), "mirror", 0.8, caps=(True, True))
    b.box(-0.11, -0.05, -0.07, 0.07, 1.55, 1.75, "glowred", 0.5)
    b.cone(0.0, 0.0, 0.34, 0.62, 0.075, 0.075, 10, "shadow", caps=(False, False))
    return b


def build_hairpin_board():
    """Blue numbered-radius hairpin warning board (atlas cell 1,3), facing -X."""
    b = Builder()
    b.box(-0.28, 0.28, -0.28, 0.28, -0.9, 0.20, "stone", 1.8)
    b.box(-0.055, 0.055, -0.055, 0.055, 0.18, 3.66, "corrugated", 0.9)
    sign_box_x(b, -0.12, 0.0, 1.62, 2.00, 3.62, 1, 3, thickness=0.08, back_mat="corrugated", emit_mat="sign")
    b.box(-0.14, 0.02, -0.86, 0.86, 1.96, 2.04, "corrugated", 0.9)
    b.box(-0.14, 0.02, -0.86, 0.86, 3.58, 3.66, "corrugated", 0.9)
    for yy in (-0.42, 0.0, 0.42):
        b.box(-0.08, -0.02, yy - 0.06, yy + 0.06, 1.70, 1.82, "glowred", 0.5)
    return b


def build_utility_pole():
    """Rural timber utility pole with cross-arm, insulators and a 12 m wire span to +X."""
    b = Builder()
    b.cone(0.0, 0.0, -1.3, 9.9, 0.20, 0.115, 9, "timber", caps=(False, True))
    zc, half = 8.95, 1.15
    b.box(-0.075, 0.075, -half, half, zc - 0.07, zc + 0.07, "timber", 1.0)
    b.rod((0.0, 0.0, zc - 0.55), (0.0, half * 0.72, zc - 0.05), 0.03, 5, "iron")
    b.rod((0.0, 0.0, zc - 0.55), (0.0, -half * 0.72, zc - 0.05), 0.03, 5, "iron")
    for yy in (-half * 0.86, 0.0, half * 0.86):
        b.cone(0.0, yy, zc + 0.07, zc + 0.22, 0.055, 0.035, 7, "cream", caps=(True, True))
    for yy in (-0.99, 0.0, 0.99):
        z0 = 9.16
        prev = (0.0, yy, z0)
        for k in range(1, 7):
            t = k / 6.0
            p = (12.0 * t, yy, z0 - 0.62 * 4.0 * t * (1.0 - t))
            b.rod(prev, p, 0.018, 4, "shadow", tile=1.0, caps=(False, False))
            prev = p
    return b


def build_oasis():
    """Original desert oasis pocket: irregular rock-rimmed pool with pebble shore, dense date
    palms, reed beds, lilies, footbridge, shelter and lanterns."""
    b = Builder()
    rng = random.Random(311)
    seg = 32
    def shore(ang):
        return 1.0 + 0.075 * _fbm2(cos(ang) * 1.3, sin(ang) * 1.3, 3.7) + 0.035 * sin(ang * 5.0 + 0.6)
    rings = []
    for s in range(seg):
        ang = 2 * pi * s / seg
        k = shore(ang)
        ca, sa = cos(ang), sin(ang)
        rim_z = 0.34 + 0.12 * _fbm2(ca * 1.9, sa * 1.9, 7.1)
        rings.append({
            "out_bot": (10.5 * k * ca, 7.9 * k * sa, -4.4),
            "rim_out": (8.9 * k * ca, 6.7 * k * sa, rim_z),
            "rim_in": (6.1 * k * ca, 4.35 * k * sa, rim_z - 0.10),
            "shore_in": (5.25 * k * ca, 3.65 * k * sa, 0.04),
            "bed": (4.3 * k * ca, 2.9 * k * sa, -0.75),
            "water": (5.02 * k * ca, 3.48 * k * sa, 0.16),
        })
    def vert(p):
        return p
    for s in range(seg):
        s1 = (s + 1) % seg
        a, c = rings[s], rings[s1]
        out = (a["rim_out"][0] + c["rim_out"][0], a["rim_out"][1] + c["rim_out"][1], 0.1)
        b.poly([a["out_bot"], c["out_bot"], c["rim_out"], a["rim_out"]], "sandstone", 4.0, None, out, smooth=True)
        b.poly([a["rim_out"], c["rim_out"], c["rim_in"], a["rim_in"]], "gravel", 2.2, None, (0, 0, 1), smooth=True)
        b.poly([a["rim_in"], c["rim_in"], c["shore_in"], a["shore_in"]], "sandstone", 3.0, None, (0, 0, 1), smooth=True)
        b.poly([a["shore_in"], c["shore_in"], c["bed"], a["bed"]], "sandstone", 3.0, None, (-a["shore_in"][0], -a["shore_in"][1], 0.5), smooth=True)
        b.poly([a["water"], c["water"], c["shore_in"], a["shore_in"]], "water", 2.4, None, (0, 0, 1), smooth=True)
        # shallow submerged pool bed (dark) beneath the water sheet
        b.poly([a["bed"], c["bed"], c["water"], a["water"]], "shadow", 2.0, None, (0, 0, 1), smooth=True)
    # Natural rock rim: layered slabs and rounded boulders of varied sizes.
    for i in range(30):
        ang = 2 * pi * i / 30 + rng.uniform(-0.12, 0.12)
        k = shore(ang)
        rr = rng.uniform(0.97, 1.10)
        big = 1.0 if i % 4 else 1.45
        boulder(b, 8.8 * k * rr * cos(ang), 6.55 * k * rr * sin(ang), rng.uniform(0.18, 0.52) * big,
                rng.uniform(0.62, 1.45) * big, rng.uniform(0.58, 1.35) * big, rng.uniform(0.32, 0.72) * big,
                "sandstone", seed=3100 + i, seg=11, rings=6, rough=0.25, strata=0.06)
    for i in range(18):
        ang = 2 * pi * i / 18 + rng.uniform(-0.2, 0.2)
        if -2.0 < (8.2 * sin(ang)) < -0.8 and abs(6.0 * cos(ang)) < 1.6:
            continue
        k = shore(ang)
        rr = rng.uniform(0.85, 0.95)
        boulder(b, 6.9 * k * rr * cos(ang), 4.95 * k * rr * sin(ang), rng.uniform(0.08, 0.22),
                rng.uniform(0.35, 0.72), rng.uniform(0.32, 0.68), rng.uniform(0.20, 0.42),
                "sandstone", seed=3200 + i, seg=9, rings=5, rough=0.28)
    # Pebble clusters along the inner beach.
    for i in range(26):
        ang = rng.uniform(0, 2 * pi)
        k = shore(ang)
        rr = rng.uniform(0.76, 0.84)
        boulder(b, 6.1 * k * rr * cos(ang), 4.35 * k * rr * sin(ang), rng.uniform(0.02, 0.10),
                rng.uniform(0.12, 0.30), rng.uniform(0.12, 0.26), rng.uniform(0.08, 0.16),
                "gravel", seed=3300 + i, seg=7, rings=4, rough=0.22)
    # Date palms: tall canopy palms plus two young palms, planted into the rim.
    palm_spots = [(-6.6, -3.2, 7.8, -0.8, -0.3, 22), (-6.9, 1.9, 8.8, -0.9, 0.5, 24),
                  (-2.0, -5.2, 7.0, -0.4, -0.8, 20), (3.4, -4.9, 8.2, 0.6, -0.7, 22),
                  (6.8, -1.6, 7.4, 0.9, -0.2, 22), (6.2, 3.0, 9.0, 0.8, 0.5, 24),
                  (0.8, 5.2, 7.6, 0.1, 0.9, 20), (-4.4, 4.8, 8.4, -0.6, 0.6, 22),
                  (-7.6, -0.6, 4.4, -0.5, 0.1, 16), (4.9, 4.9, 4.9, 0.5, 0.5, 16)]
    for px, py, ph, lx, ly, fc in palm_spots:
        add_palm_tree(b, px, py, -0.15, ph, lx, ly, rng, frond_count=fc)

    def reed_clump(cx, cy, zbase, height, blades, mat="reed"):
        for j in range(blades):
            a = rng.uniform(0, 2 * pi)
            lean = rng.uniform(0.18, 0.55)
            h = height * rng.uniform(0.75, 1.15)
            w = rng.uniform(0.022, 0.045)
            ox, oy = cx + rng.uniform(-0.18, 0.18), cy + rng.uniform(-0.18, 0.18)
            p0 = (ox - w * sin(a), oy + w * cos(a), zbase)
            p1 = (ox + w * sin(a), oy - w * cos(a), zbase)
            tip = (ox + cos(a) * h * lean, oy + sin(a) * h * lean, zbase + h)
            b.tri(p0, p1, tip, mat, 1.0, [(0.0, 0.05), (1.0, 0.05), (0.5, 0.95)], None)
        if height > 1.3:
            for j in range(2):
                ox, oy = cx + rng.uniform(-0.15, 0.15), cy + rng.uniform(-0.15, 0.15)
                hh = height * rng.uniform(0.95, 1.12)
                b.rod((ox, oy, zbase), (ox + rng.uniform(-0.08, 0.08), oy + rng.uniform(-0.08, 0.08), zbase + hh), 0.018, 4, "palmleaf", tile=1.0, caps=(False, False))
                b.rod((ox, oy, zbase + hh * 0.86), (ox, oy, zbase + hh * 1.02), 0.042, 5, "palmbark", tile=1.0, caps=(True, True))

    # Reed beds around the pool edge and tall grass tufts on the rim.
    for i in range(22):
        ang = 2 * pi * i / 22 + rng.uniform(-0.16, 0.16)
        if -3.0 < (3.7 * sin(ang)) < -1.5 and abs(5.3 * cos(ang)) < 1.45:
            continue
        k = shore(ang)
        rr = rng.uniform(0.86, 0.97)
        reed_clump(5.6 * k * rr * cos(ang), 4.0 * k * rr * sin(ang), 0.06, rng.uniform(1.15, 1.95), rng.randint(7, 11))
    for i in range(26):
        ang = rng.uniform(0, 2 * pi)
        k = shore(ang)
        rr = rng.uniform(0.74, 1.06)
        reed_clump(8.2 * k * rr * cos(ang), 6.0 * k * rr * sin(ang), 0.26, rng.uniform(0.35, 0.85), rng.randint(4, 7), mat="reed" if i % 3 else "palmdead")
    # Lily pads near the sheltered pool edge.
    for i in range(12):
        ang = rng.uniform(0.3, 2.8)
        k = shore(ang)
        rr = rng.uniform(0.62, 0.80)
        cx, cy = 5.0 * k * rr * cos(ang), 3.45 * k * rr * sin(ang)
        r = rng.uniform(0.16, 0.30)
        pad = [(cx + r * cos(2 * pi * t / 8), cy + r * sin(2 * pi * t / 8), 0.175) for t in range(8)]
        b.poly(pad, "palmleaf", 1.0, [(0.2 + 0.1 * cos(2 * pi * t / 8), 0.2 + 0.1 * sin(2 * pi * t / 8)) for t in range(8)], (0, 0, 1))
    # Arched timber footbridge across the narrow neck of the pool.
    for i in range(9):
        t = i / 8.0
        yy = -4.6 + t * 2.9
        zz = 0.38 + 0.22 * sin(pi * t)
        b.box(-1.25, 1.25, yy, yy + 0.34, zz, zz + 0.10, "timber", 1.1)
    for xx in (-1.22, 1.22):
        for i in range(5):
            t = i / 4.0
            yy = -4.55 + t * 2.8
            zz = 0.44 + 0.22 * sin(pi * t)
            b.box(xx - 0.07, xx + 0.07, yy - 0.07, yy + 0.07, zz - 0.4, zz + 0.95, "timber", 1.0)
        for i in range(4):
            t0, t1 = i / 4.0, (i + 1) / 4.0
            y0, y1 = -4.55 + t0 * 2.8, -4.55 + t1 * 2.8
            b.rod((xx, y0, 0.48 + 0.22 * sin(pi * t0) + 0.86), (xx, y1, 0.48 + 0.22 * sin(pi * t1) + 0.86), 0.035, 5, "timber")
    shx, shy = 7.3, -4.6
    for sx in (-1.15, 1.15):
        for sy in (-0.9, 0.9):
            b.box(shx + sx - 0.09, shx + sx + 0.09, shy + sy - 0.09, shy + sy + 0.09, -0.4, 2.5, "timber", 1.0)
    gable_roof(b, shx - 1.25, shx + 1.25, shy - 1.0, shy + 1.0, 2.5, 3.35, mat="corrugated", overhang=0.35, thickness=0.10, ridge_axis="x")
    bench(b, shx, shy - 0.35, 0.3, length=1.6)
    stone_lantern(b, -5.9, 0.5, 0.30, 0.85)
    stone_lantern(b, 4.9, -4.1, 0.30, 0.85)
    for sx in (-0.45, 0.45):
        b.box(-7.2 + sx - 0.06, -7.2 + sx + 0.06, -6.65, -6.53, -0.6, 2.2, "timber", 1.0)
    sign_box_y(b, -7.2, -6.68, 1.55, 1.55, 2.75, 3, 3, thickness=0.07, back_mat="timber")
    return b


def build_boathouse():
    """Original lakeside timber boathouse with veranda, long pier, piles, rowboat and lanterns."""
    b = Builder()
    rng = random.Random(223)
    b.box(-3.55, 3.55, -4.35, 0.85, -2.7, 0.12, "stone", 2.0)
    for i in range(9):
        y0 = -4.7 + i * 0.53
        b.box(-3.85, 3.85, y0, y0 + 0.47, 0.10, 0.23, "timber", 1.1)
    for i in range(19):
        y0 = 0.2 + i * 0.53
        b.box(-1.38, 1.38, y0, y0 + 0.47, 0.10, 0.23, "timber", 1.1)
    for yy in (-4.3, -2.1, 0.1, 2.0, 4.3, 6.6, 8.9, 10.2):
        xs = (-3.65, 3.65) if yy < 0.2 else ((-1.4, 1.4) if yy < 10 else (-1.4, 0.0, 1.4))
        for xx in xs:
            b.box(xx - 0.14, xx + 0.14, yy - 0.14, yy + 0.14, -2.9, 0.16, "timber", 1.0)
    post_y = (1.1, 3.3, 5.5, 7.7, 9.9)
    for yy in post_y:
        for xx in (-1.45, 1.45):
            b.box(xx - 0.075, xx + 0.075, yy - 0.075, yy + 0.075, 0.15, 1.10, "timber", 1.0)
    for xx in (-1.45, 1.45):
        for k in range(len(post_y) - 1):
            a = (xx, post_y[k], 0.92)
            c = (xx, post_y[k + 1], 0.92)
            mid = (xx, (a[1] + c[1]) * 0.5, 0.78)
            b.rod(a, mid, 0.028, 5, "cream")
            b.rod(mid, c, 0.028, 5, "cream")
    x0, x1, y0, y1 = -3.1, 3.1, -3.95, 0.55
    b.box(x0 - 0.10, x1 + 0.10, y0 - 0.10, y1 + 0.10, 0.15, 0.24, "stone", 2.0)
    b.box(x0, x1, y0, y1, 0.60, 2.85, "plaster", 2.0)
    b.box(x0 - 0.04, x1 + 0.04, y0 - 0.04, y1 + 0.04, 0.60, 1.42, "timber", 1.1)
    for xx in (x0, -1.05, 1.05, x1):
        b.box(xx - 0.095, xx + 0.095, y0 - 0.105, y0 + 0.03, 0.58, 2.9, "timber", 1.0)
        b.box(xx - 0.095, xx + 0.095, y1 - 0.03, y1 + 0.105, 0.58, 2.9, "timber", 1.0)
    for yy in (y0, (y0 + y1) * 0.5, y1):
        for xx in (x0, x1):
            b.box(xx - 0.1, xx + 0.1, yy - 0.1, yy + 0.1, 0.56, 2.95, "timber", 1.0)
    b.quad((1.05, y1 + 0.012, 0.62), (-1.05, y1 + 0.012, 0.62), (-1.05, y1 + 0.012, 2.72), (1.05, y1 + 0.012, 2.72),
           "shadow", 2.0, None, (0, 1, 0))
    b.box(-1.10, 1.10, y1 - 0.02, y1 + 0.08, 2.72, 2.90, "timber", 1.0)
    b.box(-1.16, -1.03, y1 - 0.02, y1 + 0.09, 0.6, 2.9, "timber", 1.0)
    b.box(1.03, 1.16, y1 - 0.02, y1 + 0.09, 0.6, 2.9, "timber", 1.0)
    b.box(-1.12, -0.12, y1 - 0.06, y1 + 0.02, 0.66, 2.68, "timber", 1.1)
    for xx in (-2.1, 0.1):
        window_quad(b, (xx + 1.25, y0 - 0.08, 1.55), (xx, y0 - 0.08, 1.55), (xx, y0 - 0.08, 2.62), (xx + 1.25, y0 - 0.08, 2.62))
        b.box(xx - 0.08, xx + 1.33, y0 - 0.12, y0 - 0.05, 1.44, 1.56, "timber", 1.0)
        b.box(xx - 0.08, xx + 1.33, y0 - 0.12, y0 - 0.05, 2.62, 2.74, "timber", 1.0)
        for mx in (xx, xx + 0.625, xx + 1.25):
            b.box(mx - 0.04, mx + 0.04, y0 - 0.11, y0 - 0.06, 1.54, 2.64, "timber", 1.0)
        b.box(xx - 0.12, xx + 1.37, y0 - 0.30, y0 - 0.04, 1.22, 1.42, "timber", 1.1)
        for k in range(5):
            shrub(b, xx + 0.1 + k * 0.26, y0 - 0.18, 1.36, 0.35, rng)
    b.box(1.55, 2.45, y0 - 0.09, y0, 0.62, 2.60, "timber", 1.1)
    for px in (1.55, 1.95, 2.35, 2.45):
        b.box(px - 0.035, px + 0.035, y0 - 0.12, y0 - 0.07, 0.62, 2.60, "shadow", 0.8)
    b.rod((2.42, y0 - 0.14, 1.25), (2.42, y0 - 0.14, 1.47), 0.035, 6, "gold")
    lantern(b, 2.85, y0 - 0.32, 0.2, height=2.45, post_mat="iron")
    gable_roof(b, x0 - 0.25, x1 + 0.25, y0 - 0.20, y1 + 0.20, 2.88, 4.85, mat="slate", overhang=0.55, thickness=0.16, ridge_axis="x")
    b.box(-0.55, 0.55, -0.75, -0.15, 4.55, 5.15, "timber", 1.0)
    gable_roof(b, -0.7, 0.7, -0.85, -0.05, 5.15, 5.78, mat="slate", overhang=0.2, thickness=0.10, ridge_axis="y")
    for side_x, out in ((x0, -1), (x1, 1)):
        b.box(side_x + out * 0.01, side_x + out * 0.07, -1.85, -0.75, 1.62, 2.56, "window", 1.0)
        b.box(side_x + out * 0.01, side_x + out * 0.10, -1.93, -0.67, 1.52, 1.63, "timber", 1.0)
        b.box(side_x + out * 0.01, side_x + out * 0.10, -1.93, -0.67, 2.56, 2.68, "timber", 1.0)
    for i in range(12):
        a0, a1 = 2 * pi * i / 12, 2 * pi * (i + 1) / 12
        b.rod((-2.55 + 0.26 * cos(a0), y0 - 0.16, 2.1 + 0.26 * sin(a0)),
              (-2.55 + 0.26 * cos(a1), y0 - 0.16, 2.1 + 0.26 * sin(a1)), 0.06, 6, "vermilion")
    bx = 2.75
    hull_stations = [(-1.55, 0.0), (-1.05, 0.42), (-0.25, 0.56), (0.65, 0.56), (1.35, 0.44), (1.85, 0.20), (2.15, 0.02), (2.3, 0.0)]
    def half_w(t):
        return 0.56 * (1.0 - (abs(t) ** 2.2)) if abs(t) < 1.0 else 0.0
    for i in range(len(hull_stations) - 1):
        xa = hull_stations[i][0]
        xb = hull_stations[i + 1][0]
        ya, yb = 4.1 + xa, 4.1 + xb
        for side in (-1, 1):
            p0 = (bx + side * half_w(xa), ya, 0.42)
            p1 = (bx + side * half_w(xb), yb, 0.42)
            q0 = (bx + side * half_w(xa) * 0.35, ya, 0.05)
            q1 = (bx + side * half_w(xb) * 0.35, yb, 0.05)
            b.poly([p0, p1, q1, q0], "teal", 1.2, None, (side, 0, 0.1))
            b.poly([p0, p1, (p1[0], p1[1], 0.52), (p0[0], p0[1], 0.52)], "cream", 1.0, None, (side, 0, 0.4))
        b.poly([(bx - half_w(xa) * 0.35, ya, 0.05), (bx + half_w(xa) * 0.35, ya, 0.05),
                (bx + half_w(xb) * 0.35, yb, 0.05), (bx - half_w(xb) * 0.35, yb, 0.05)],
               "timber", 1.1, None, (0, 0, -1))
        if i in (2, 4):
            b.box(bx - half_w(xa) * 0.92, bx + half_w(xa) * 0.92, ya - 0.09, ya + 0.09, 0.34, 0.40, "timber", 1.0)
    b.rod((bx - 0.5, 6.1, 0.5), (1.45, 5.5, 0.95), 0.03, 5, "cream")
    b.rod((bx + 0.3, 4.6, 0.5), (bx + 0.55, 6.9, 0.56), 0.03, 5, "timber")
    lantern(b, 1.25, 9.85, 0.18, height=1.75, post_mat="iron")
    bench(b, -2.05, -4.35, 0.23, length=1.7)
    b.box(2.75, 3.45, -2.75, -2.05, 0.24, 0.78, "timber", 1.0)
    b.box(2.85, 3.35, -2.65, -2.15, 0.78, 1.12, "timber", 1.0)
    for k in range(3):
        b.cone(2.1, -3.3, 0.24 + k * 0.13, 0.36 + k * 0.13, 0.32 - k * 0.03, 0.32 - k * 0.03, 14, "cream", caps=(True, True))
    for i in range(5):
        ivy_card(b, rng.uniform(-3.0, 3.0), y0 - 0.14, rng.uniform(0.2, 0.9), rng.uniform(0.8, 1.3), rng.uniform(0.9, 1.5), rng.uniform(-0.2, 0.2))
    return b


def build_motel():
    """Retro desert roadside motel with neon sign, warm windows and a parked coupe."""
    b = Builder()
    rng = random.Random(287)
    b.box(-8.4, 8.2, -5.4, 4.8, -2.4, 0.14, "gravel", 1.6)
    b.box(-7.2, 6.6, -3.6, -0.2, 0.10, 0.22, "trim", 2.0)
    x0, x1, y0, y1 = -6.8, 5.2, 1.5, 4.6
    b.box(x0, x1, y0, y1, 0.14, 3.15, "plaster", 2.0)
    b.box(x0 - 0.05, x1 + 0.05, y0 - 0.05, y0, 0.14, 0.98, "teal", 1.2)
    b.box(x0 - 0.05, x1 + 0.05, y0 - 0.06, y0, 2.80, 3.02, "vermilion", 1.2)
    b.box(x0 - 0.25, x1 + 0.25, y0 - 0.25, y1 + 0.25, 3.15, 3.38, "trim", 1.6)
    b.box(x0 - 0.25, x1 + 0.25, y0 - 0.25, y0 - 0.04, 3.38, 3.62, "teal", 1.2)
    b.box(x0 - 0.25, x0 - 0.04, y0 - 0.25, y1 + 0.25, 3.38, 3.62, "teal", 1.2)
    b.box(x1 + 0.04, x1 + 0.25, y0 - 0.25, y1 + 0.25, 3.38, 3.62, "teal", 1.2)
    wx0, wx1, wy0 = 2.6, 6.4, -1.4
    b.box(wx0, wx1, wy0, y0, 0.14, 3.05, "plaster", 2.0)
    b.box(wx0 - 0.05, wx1 + 0.05, wy0 - 0.05, wy0, 0.14, 0.9, "teal", 1.2)
    b.box(wx0 - 0.22, wx1 + 0.22, wy0 - 0.22, wy0 + 0.02, 3.05, 3.30, "trim", 1.6)
    b.box(wx0 - 0.22, wx1 + 0.22, wy0 - 0.22, wy0 - 0.04, 3.30, 3.52, "teal", 1.2)
    for i in range(5):
        dx = x0 + 1.05 + i * 2.25
        b.box(dx - 0.48, dx + 0.48, y0 - 0.09, y0, 0.20, 2.30, "teal" if i % 2 == 0 else "vermilion", 1.2)
        b.box(dx - 0.55, dx + 0.55, y0 - 0.12, y0 - 0.04, 2.30, 2.46, "trim", 1.4)
        for px in (dx - 0.09, dx + 0.09):
            b.box(px - 0.03, px + 0.03, y0 - 0.12, y0 - 0.08, 0.24, 2.26, "shadow", 0.8)
        b.rod((dx + 0.32, y0 - 0.13, 0.95), (dx + 0.32, y0 - 0.13, 1.18), 0.03, 6, "gold")
        wx = dx + 0.80
        window_quad(b, (wx + 0.9, y0 - 0.075, 1.05), (wx, y0 - 0.075, 1.05), (wx, y0 - 0.075, 2.32), (wx + 0.9, y0 - 0.075, 2.32))
        b.box(wx - 0.07, wx + 0.97, y0 - 0.11, y0 - 0.05, 0.96, 1.06, "chrome", 0.8)
        b.box(wx - 0.07, wx + 0.97, y0 - 0.11, y0 - 0.05, 2.31, 2.41, "chrome", 0.8)
        b.box(wx + 0.415, wx + 0.485, y0 - 0.11, y0 - 0.06, 1.06, 2.31, "chrome", 0.8)
        lx = dx - 0.86
        b.box(lx - 0.10, lx + 0.10, y0 - 0.20, y0, 2.20, 2.34, "iron", 0.8)
        b.box(lx - 0.08, lx + 0.08, y0 - 0.28, y0 - 0.04, 1.92, 2.22, "lantern", 0.5)
        b.box(lx - 0.10, lx + 0.10, y0 - 0.30, y0 - 0.02, 2.20, 2.28, "iron", 0.8)
        b.box(wx + 0.10, wx + 0.82, y0 - 0.36, y0 - 0.02, 0.30, 0.86, "cream", 1.0)
        for k in range(4):
            b.box(wx + 0.16, wx + 0.76, y0 - 0.38, y0 - 0.35, 0.42 + k * 0.10, 0.46 + k * 0.10, "iron", 0.8)
    b.box(x0 - 0.2, x1 + 0.2, y0 - 1.35, y0 - 0.02, 2.72, 2.88, "cream", 1.6)
    b.box(x0 - 0.2, x1 + 0.2, y0 - 1.39, y0 - 1.30, 2.62, 2.92, "vermilion", 1.2)
    for i in range(6):
        px = x0 + 0.25 + i * 2.28
        b.box(px - 0.06, px + 0.06, y0 - 1.30, y0 - 1.18, 0.16, 2.66, "chrome", 0.8)
        b.box(px - 0.10, px + 0.10, y0 - 1.34, y0 - 1.14, 0.14, 0.30, "stone", 1.6)
        b.rod((px, y0 - 0.6, 2.72), (px, y0 - 1.24, 2.72), 0.03, 5, "chrome")
    b.box(x0 - 1.25, x0, y0 - 1.55, y0 - 0.2, 0.14, 0.9, "cream", 1.2)
    b.box(x0 - 1.30, x0 + 0.05, y0 - 1.60, y0 - 0.15, 0.9, 1.04, "teal", 1.2)
    sign_box_y(b, x0 - 0.62, y0 - 1.60, 1.1, 0.38, 0.88, 3, 0, thickness=0.04, back_mat="cream", emit_mat="vending")
    b.box(x0 + 0.12, x0 + 0.90, y0 - 1.15, y0 - 0.05, 0.16, 1.96, "teal", 1.2)
    b.quad((x0 + 0.82, y0 - 1.162, 0.26), (x0 + 0.20, y0 - 1.162, 0.26), (x0 + 0.20, y0 - 1.162, 1.88), (x0 + 0.82, y0 - 1.162, 1.88),
           "vending", 1.0, [(0.25, 0.5), (0.5, 0.5), (0.5, 0.75), (0.25, 0.75)], None)
    b.rod((wx0 + 0.5, wy0 + 0.4, 3.5), (wx0 + 0.5, wy0 + 0.4, 4.15), 0.05, 6, "chrome")
    b.rod((wx1 - 0.5, wy0 + 0.4, 3.5), (wx1 - 0.5, wy0 + 0.4, 4.15), 0.05, 6, "chrome")
    sign_box_y(b, (wx0 + wx1) * 0.5, wy0 - 0.05, 3.3, 4.0, 6.0, 2, 3, thickness=0.14, back_mat="iron")
    b.box(wx0 + 0.4, wx1 - 0.4, wy0 - 0.16, wy0 - 0.08, 3.82, 3.98, "glowred", 0.5)
    spx, spy = -7.7, -4.4
    b.box(spx - 0.38, spx + 0.38, spy - 0.38, spy + 0.38, 0.14, 0.9, "stone", 1.8)
    b.rod((spx, spy, 0.9), (spx, spy, 7.9), 0.17, 8, "chrome")
    sign_box_x(b, spx - 0.34, spy + 0.2, 2.9, 4.55, 6.95, 2, 3, thickness=0.16, back_mat="teal")
    sign_box_y(b, spx + 0.7, spy - 0.20, 2.9, 4.55, 6.95, 2, 3, thickness=0.14, back_mat="teal")
    b.sphere(spx, spy, 7.55, 0.42, 0.42, 0.42, "glowred", 12, 6)
    for k in range(8):
        ang = 2 * pi * k / 8
        b.rod((spx + 0.42 * cos(ang), spy + 0.42 * sin(ang), 7.55), (spx + 0.82 * cos(ang), spy + 0.82 * sin(ang), 7.55), 0.055, 5, "glowred")
    b.box(spx - 0.05, spx - 0.02, spy - 1.5, spy - 0.6, 4.05, 4.35, "glowred", 0.5)
    car = Builder()
    add_retro_coupe(car, paint="teal", accent="cream")
    merge_builder(b, car, dx=0.9, dy=-1.65, dz=0.16, yaw=-0.08)
    bench(b, -4.7, 0.15, 0.2, length=1.6)
    for sx, sy in ((-7.4, 2.8), (6.9, -0.6), (6.6, 4.0)):
        b.box(sx - 0.45, sx + 0.45, sy - 0.45, sy + 0.45, 0.1, 0.62, "stone", 1.6)
        shrub(b, sx, sy, 0.62, 0.70, rng)
    for side_x, out in ((x0, -1), (x1, 1)):
        for yy in (2.25, 3.65):
            b.box(side_x + out * 0.01, side_x + out * 0.07, yy - 0.42, yy + 0.42, 1.20, 2.25, "window", 1.0)
    return b


BUILDERS = {
    "SM_ApexTorii": build_torii,
    "SM_ApexShrine": build_shrine,
    "SM_ApexTougeStop": build_touge_stop,
    "SM_ApexCastleRuin": build_castle_ruin,
    "SM_ApexForestLodge": build_forest_lodge,
    "SM_ApexMarshalPost": build_marshal_post,
    "SM_ApexGasStation": build_gas_station,
    "SM_ApexRockArch": build_rock_arch,
    "SM_ApexMesa": build_mesa,
    "SM_ApexWindpump": build_windpump,
    "SM_ApexMirror": build_mirror,
    "SM_ApexHairpinBoard": build_hairpin_board,
    "SM_ApexUtilityPole": build_utility_pole,
    "SM_ApexOasis": build_oasis,
    "SM_ApexBoathouse": build_boathouse,
    "SM_ApexMotel": build_motel,
}


def create_blender_mesh(name, b):
    # Weld shared positions; keep per-loop UVs so smooth faces share normals correctly.
    key_to_index = {}
    verts = []
    faces = []
    face_uvs = []
    face_mats = []
    face_smooth = []
    used = sorted(set(b.mats))
    remap = {m: i for i, m in enumerate(used)}
    for face, fuvs, mat_idx, sm in zip(b.faces, b.uvs, b.mats, b.smooth):
        out_face = []
        for idx in face:
            x, y, z = b.verts[idx]
            key = (round(x, 4), round(y, 4), round(z, 4))
            vi = key_to_index.get(key)
            if vi is None:
                vi = len(verts)
                key_to_index[key] = vi
                verts.append((x, -y, z))
            out_face.append(vi)
        # drop degenerate faces
        if len(set(out_face)) < 3:
            continue
        faces.append(tuple(reversed(out_face)))
        face_uvs.append(tuple(reversed(fuvs)))
        face_mats.append(remap[mat_idx])
        face_smooth.append(sm)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    for mi in used:
        mname = MATERIALS[mi]
        mat = bpy.data.materials.new(mname)
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            colors = {
                "stone": (0.42, 0.42, 0.40), "trim": (0.56, 0.53, 0.47), "slate": (0.12, 0.15, 0.19),
                "copper": (0.16, 0.38, 0.32), "timber": (0.22, 0.14, 0.08), "iron": (0.10, 0.10, 0.11),
                "gold": (0.78, 0.62, 0.25), "glass": (0.25, 0.36, 0.62), "lantern": (1.0, 0.74, 0.36),
                "gravel": (0.42, 0.38, 0.31), "ivy": (0.16, 0.33, 0.13), "shadow": (0.025, 0.025, 0.03),
                "vermilion": (0.72, 0.10, 0.045), "plaster": (0.76, 0.72, 0.62), "kawara": (0.14, 0.17, 0.22),
                "sandstone": (0.68, 0.44, 0.26), "corrugated": (0.44, 0.47, 0.50), "window": (0.95, 0.68, 0.34),
                "sign": (0.85, 0.80, 0.68), "vending": (0.85, 0.30, 0.25), "chrome": (0.78, 0.80, 0.82),
                "cream": (0.82, 0.78, 0.66), "teal": (0.10, 0.42, 0.48), "rust": (0.36, 0.18, 0.08),
                "glowblue": (0.45, 0.80, 1.0), "glowred": (1.0, 0.18, 0.12), "carglass": (0.03, 0.06, 0.08),
                "mirror": (0.62, 0.70, 0.76), "water": (0.08, 0.42, 0.46), "palm": (0.10, 0.32, 0.10),
                "palmleaf": (0.24, 0.46, 0.13), "palmbark": (0.30, 0.22, 0.14),
                "palmdead": (0.42, 0.32, 0.16), "reed": (0.46, 0.52, 0.22),
            }[mname]
            bsdf.inputs["Base Color"].default_value = (*colors, 1.0)
        mesh.materials.append(mat)
    uv = mesh.uv_layers.new(name="UVMap")
    flat_uv = []
    for fuvs in face_uvs:
        flat_uv.extend([c for uv_pair in fuvs for c in uv_pair])
    try:
        uv.data.foreach_set("uv", flat_uv)
    except Exception as exc:
        print("UV set error", name, exc)
    for poly, mat_idx, sm in zip(mesh.polygons, face_mats, face_smooth):
        poly.material_index = mat_idx
        poly.use_smooth = sm
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    objects = []
    for idx, (name, fn) in enumerate(BUILDERS.items()):
        b = fn()
        obj = create_blender_mesh(name, b)
        # Lay the library objects out on a grid for editing, but export each at origin.
        obj.location = ((idx % 4) * 42.0, (idx // 4) * 42.0, 0.0)
        objects.append((name, obj, b))
        print(f"LANDMARK {name} tris={b.tri_count} verts={len(b.verts)}")
    # Export each selected object at origin.
    for name, obj, b in objects:
        saved_loc = obj.location.copy()
        obj.location = (0, 0, 0)
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        glb_path = OUT_DIR / (name + ".glb")
        bpy.ops.export_scene.gltf(
            filepath=str(glb_path),
            use_selection=True,
            export_format="GLB",
            export_image_format="NONE",
            export_yup=True,
        )
        xs = [v.co.x for v in obj.data.vertices]
        ys = [v.co.y for v in obj.data.vertices]
        zs = [v.co.z for v in obj.data.vertices]
        print(f"LANDMARK EXPORT {name} {glb_path} bounds X[{min(xs):.2f},{max(xs):.2f}] Y[{min(ys):.2f},{max(ys):.2f}] Z[{min(zs):.2f},{max(zs):.2f}] tris={b.tri_count}")
        obj.location = saved_loc
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT_DIR / "Landmarks.blend"), compress=True)
    print("LANDMARKS DONE")


if __name__ == "__main__":
    main()
