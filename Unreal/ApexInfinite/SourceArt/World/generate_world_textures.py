"""Generate original near-field PBR helper textures for the road world.

Run with Blender's bundled Python (numpy + bpy image reader):
  D:\\blender\\blender.exe -b --factory-startup -P Unreal/ApexInfinite/SourceArt/World/generate_world_textures.py

Outputs (written next to this script, imported by build_world_assets.py):
  T_Galvanized.png / T_GalvanizedN.png  - zinc spangle for W-beam rail + posts
  T_AsphaltN.png                        - normal map derived from T_Asphalt.jpg grain
  T_TerrainN.png                        - normal map derived from T_TerrainDetail.png
  T_Rock.png / T_RockN.png              - weathered boulder albedo + normal (tinted per instance)
  T_Signs.png                           - 3-cell crisp sign face atlas (right arrow, left arrow, viewpoint)
All generated procedurally here except the luminance-derived normal maps, which
are computed from the repository's existing credited CC0 textures.
"""
from pathlib import Path
import struct
import zlib

import numpy as np

OUT = Path(__file__).resolve().parent


def write_png(path, arr):
    arr = np.ascontiguousarray(arr.astype(np.uint8))
    h, w, c = arr.shape
    color_type = 2 if c == 3 else 6
    raw = b"".join(b"\x00" + arr[y].tobytes() for y in range(h))
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, color_type, 0, 0, 0)) + \
          chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    path.write_bytes(png)
    print("TEX", path.name, f"{w}x{h}", len(png))


def tile_fbm(size, seed, freqs=(2, 4, 8, 16), weights=(0.5, 0.25, 0.15, 0.1), aniso=1.0):
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    out = np.zeros((size, size), np.float32)
    for f, w in zip(freqs, weights):
        for _ in range(5):
            kx = int(rng.integers(-f, f + 1))
            ky = int(rng.integers(-f, f + 1)) if aniso == 1.0 else int(round(rng.integers(-f, f + 1) * aniso))
            if kx == 0 and ky == 0:
                continue
            ph = rng.uniform(0, 2 * np.pi)
            out += w * np.sin(2 * np.pi * (kx * x + ky * y) + ph) / 5.0
    out -= out.min()
    out /= max(1e-6, out.max())
    return out


def height_to_normal(height, strength=2.0):
    dx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5
    dy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 0.5
    nx = -dx * strength
    ny = dy * strength
    nz = np.ones_like(nx)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    n = np.stack([nx / ln, ny / ln, nz / ln], axis=-1)
    return np.clip((n * 0.5 + 0.5) * 255.0, 0, 255)


def lerp(a, b, t):
    return a + (b - a) * t


# ----------------------------------------------------------------------
# Galvanized zinc (rail beams, posts, sign backs)
# ----------------------------------------------------------------------
def make_galvanized():
    S = 512
    rng = np.random.default_rng(9001)
    y, x = np.mgrid[0:S, 0:S].astype(np.float32) / S
    # Spangle: jittered Voronoi cells (tileable using wrapped distances).
    cells = 9
    pts = []
    for j in range(cells):
        for i in range(cells):
            pts.append(((i + rng.uniform(0.15, 0.85)) / cells, (j + rng.uniform(0.15, 0.85)) / cells, rng.uniform(0.0, 1.0)))
    pts = np.array(pts, np.float32)
    best = np.full((S, S), 9.0, np.float32)
    second = np.full((S, S), 9.0, np.float32)
    cell_id = np.zeros((S, S), np.int32)
    for k, (px, py, _t) in enumerate(pts):
        dx = np.abs(x - px)
        dx = np.minimum(dx, 1.0 - dx)
        dy = np.abs(y - py)
        dy = np.minimum(dy, 1.0 - dy)
        d = np.sqrt(dx * dx + dy * dy)
        closer = d < best
        second = np.where(closer, best, np.minimum(second, d))
        cell_id = np.where(closer, k, cell_id)
        best = np.where(closer, d, best)
    edge = np.clip((second - best) * cells * 7.0, 0.0, 1.0)  # 0 at cell boundary
    cell_tone = np.array([pts[k][2] for k in range(len(pts))], np.float32)[cell_id]
    brushed = tile_fbm(S, 9002, freqs=(3, 8, 20, 48), weights=(0.3, 0.3, 0.25, 0.15), aniso=0.08)
    cloudy = tile_fbm(S, 9003, freqs=(2, 5, 11), weights=(0.5, 0.3, 0.2))
    base = 0.66 + 0.13 * (cell_tone - 0.5) + 0.10 * (cloudy - 0.5) + 0.08 * (brushed - 0.5) - 0.10 * (1.0 - edge)
    base = np.clip(base, 0.0, 1.0)
    zinc = np.stack([base * 213, base * 219, base * 224], axis=-1)
    # Subtle brownish weathering streaks near the bottom edge of the texture tile.
    streak = tile_fbm(S, 9004, freqs=(2, 6, 14), weights=(0.5, 0.3, 0.2), aniso=0.15)
    rust = np.clip((streak - 0.70) * 4.0, 0.0, 1.0) * np.clip((cloudy - 0.45) * 2.2, 0.0, 1.0)
    zinc = lerp(zinc, np.array([146, 104, 70], np.float32)[None, None, :], (rust * 0.42)[..., None])
    write_png(OUT / "T_Galvanized.png", np.clip(zinc, 0, 255))
    h = 0.45 + 0.35 * edge + 0.12 * (brushed - 0.5) + 0.06 * (cloudy - 0.5)
    write_png(OUT / "T_GalvanizedN.png", height_to_normal(h, 3.5))


# ----------------------------------------------------------------------
# Normal maps from the existing credited CC0 photos
# ----------------------------------------------------------------------
def load_image_luma(path, size=512):
    import bpy
    img = bpy.data.images.load(str(path))
    img.scale(size, size)
    w, h = img.size
    px = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(px)
    px = px.reshape(h, w, 4)
    luma = 0.2126 * px[..., 0] + 0.7152 * px[..., 1] + 0.0722 * px[..., 2]
    return luma


def make_photo_normals():
    try:
        asphalt = load_image_luma(OUT / "T_Asphalt.jpg", 512)
        # High-pass the photo luminance so only the aggregate grain survives.
        blur = sum(np.roll(np.roll(asphalt, dy, 0), dx, 1) for dy in (-1, 0, 1) for dx in (-1, 0, 1)) / 9.0
        detail = (asphalt - blur) * 3.2
        grain = tile_fbm(512, 9101, freqs=(20, 44, 90), weights=(0.4, 0.35, 0.25))
        h = 0.5 + detail * 0.5 + 0.6 * (grain - 0.5)
        h = (h - h.min()) / max(1e-5, h.max() - h.min())
        write_png(OUT / "T_AsphaltN.png", height_to_normal(h, 3.2))
    except Exception as exc:
        print("asphalt normal skipped:", exc)
    try:
        terrain = load_image_luma(OUT / "T_TerrainDetail.png", 512)
        h = (terrain - terrain.min()) / max(1e-5, terrain.max() - terrain.min())
        h = h * 0.75 + 0.25 * tile_fbm(512, 9102, freqs=(8, 20, 44), weights=(0.4, 0.35, 0.25))
        write_png(OUT / "T_TerrainN.png", height_to_normal(h, 4.5))
    except Exception as exc:
        print("terrain normal skipped:", exc)


# ----------------------------------------------------------------------
# Weathered boulder albedo + normal (tinted by instance custom data)
# ----------------------------------------------------------------------
def make_rock():
    S = 512
    y, x = np.mgrid[0:S, 0:S].astype(np.float32) / S
    n1 = tile_fbm(S, 9201, freqs=(2, 5, 11, 24), weights=(0.4, 0.3, 0.18, 0.12))
    n2 = tile_fbm(S, 9202, freqs=(6, 14, 32, 70), weights=(0.35, 0.3, 0.2, 0.15))
    # Cracks: ridged noise bands.
    ridge = np.abs(tile_fbm(S, 9203, freqs=(3, 7, 15), weights=(0.5, 0.3, 0.2)) - 0.5) * 2.0
    crack = np.clip(1.0 - ridge / 0.06, 0.0, 1.0)
    base = 0.62 + 0.22 * (n1 - 0.5) + 0.14 * (n2 - 0.5) - 0.30 * crack
    base = np.clip(base, 0.0, 1.0)
    col = np.stack([base * 232, base * 226, base * 214], axis=-1)
    # Lichen / moss patches.
    moss = np.clip((tile_fbm(S, 9204, freqs=(2, 4, 9), weights=(0.5, 0.3, 0.2)) - 0.62) * 3.5, 0.0, 1.0)
    col = lerp(col, np.array([126, 138, 104], np.float32)[None, None, :], (moss * 0.42)[..., None])
    write_png(OUT / "T_Rock.png", np.clip(col, 0, 255))
    h = 0.5 + 0.36 * (n1 - 0.5) + 0.2 * (n2 - 0.5) - 0.35 * crack
    h = (h - h.min()) / max(1e-5, h.max() - h.min())
    write_png(OUT / "T_RockN.png", height_to_normal(h, 6.5))


# ----------------------------------------------------------------------
# Crisp sign face atlas: 3 cells of 512x512 (right arrow, left arrow, viewpoint)
# ----------------------------------------------------------------------
def sd_round_rect(u, v, cx, cy, hw, hh, r):
    qu = np.abs(u - cx) - (hw - r)
    qv = np.abs(v - cy) - (hh - r)
    outside = np.sqrt(np.maximum(qu, 0.0) ** 2 + np.maximum(qv, 0.0) ** 2)
    inside = np.minimum(np.maximum(qu, qv), 0.0)
    return outside + inside - r


def sd_polygon(u, v, poly):
    """Signed distance-ish coverage test for a convex/concave polygon via even-odd + edge distance."""
    inside = np.zeros(u.shape, bool)
    min_d = np.full(u.shape, 1e9, np.float32)
    n = len(poly)
    for i in range(n):
        ax, ay = poly[i]
        bx, by = poly[(i + 1) % n]
        # winding / crossing
        cond = ((ay > v) != (by > v)) & (u < (bx - ax) * (v - ay) / (by - ay + 1e-12) + ax)
        inside ^= cond
        ex, ey = bx - ax, by - ay
        t = np.clip(((u - ax) * ex + (v - ay) * ey) / (ex * ex + ey * ey + 1e-12), 0.0, 1.0)
        d = np.hypot(u - (ax + t * ex), v - (ay + t * ey))
        min_d = np.minimum(min_d, d)
    return inside, min_d


def aa_coverage(mask, ss=2):
    """Upsample a boolean mask and box filter down for antialiasing."""
    m = np.repeat(np.repeat(mask.astype(np.float32), ss, axis=0), ss, axis=1)
    S2 = m.shape[0]
    m = m.reshape(S2 // ss, ss, S2 // ss, ss).mean(axis=(1, 3))
    return m


def draw_sign_cell(kind):
    """Return a 512x512 RGB uint8 cell rendered in world-centimetre coordinates."""
    S = 512
    ss = 2
    N = S * ss
    yy, xx = np.mgrid[0:N, 0:N].astype(np.float32) / N
    if kind in ("arrow_right", "arrow_left"):
        W, H = 206.0, 104.0
        u = (xx - 0.5) * W
        v = (0.5 - yy) * H
        img = np.zeros((N, N, 3), np.float32)
        img[:] = (24, 26, 28)
        # Reflective yellow field with a soft sheen and grime.
        field = sd_round_rect(u, v, 0.0, 0.0, W / 2 - 5.5, H / 2 - 5.5, 7.0) < 0.0
        sheen = 0.92 + 0.10 * (1.0 - yy) + 0.04 * np.sin(xx * 6.0)
        yellow = np.stack([255 * sheen, 196 * sheen, 56 * sheen], axis=-1)
        img[field] = yellow[field]
        # Thin black inset border line.
        line = (np.abs(sd_round_rect(u, v, 0.0, 0.0, W / 2 - 11.5, H / 2 - 11.5, 5.0)) < 1.1)
        img[line] = (22, 24, 26)
        # Directional arrow, mirrored for left.
        sgn = 1.0 if kind == "arrow_right" else -1.0
        shaft = [(-66 * sgn, -10), (34 * sgn, -10), (34 * sgn, 10), (-66 * sgn, 10)]
        head = [(32 * sgn, -30), (88 * sgn, 0), (32 * sgn, 30)]
        for poly in (shaft, head):
            inside, dist = sd_polygon(u, v, poly)
            cov = np.clip(0.5 - dist / 0.7, 0.0, 1.0)
            cov = np.where(inside, 1.0, cov)
            img = img * (1 - cov[..., None]) + np.array([20, 22, 24], np.float32)[None, None, :] * cov[..., None]
        # Four corner rivets.
        for ru, rv in ((-W / 2 + 9.5, H / 2 - 9.5), (W / 2 - 9.5, H / 2 - 9.5), (-W / 2 + 9.5, -H / 2 + 9.5), (W / 2 - 9.5, -H / 2 + 9.5)):
            d = np.hypot(u - ru, v - rv)
            ring = np.clip(2.6 - d, 0, 1)
            img = img * (1 - ring[..., None] * 0.8) + np.array([150, 156, 160], np.float32)[None, None, :] * ring[..., None] * 0.8
    else:
        # Scenic viewpoint plaque: cream border, petrol-blue enamel, white peaks, gold sun.
        W, H = 136.0, 118.0
        u = (xx - 0.5) * W
        v = (0.5 - yy) * H
        img = np.zeros((N, N, 3), np.float32)
        img[:] = (232, 226, 208)
        field = sd_round_rect(u, v, 0.0, 0.0, W / 2 - 6.0, H / 2 - 6.0, 7.0) < 0.0
        blue = np.stack([np.full_like(u, 36.0), np.full_like(u, 104.0), np.full_like(u, 132.0)], axis=-1)
        blue *= (0.92 + 0.12 * (1.0 - yy))[..., None]
        img[field] = blue[field]
        rim = np.abs(sd_round_rect(u, v, 0.0, 0.0, W / 2 - 6.0, H / 2 - 6.0, 7.0)) < 1.3
        img[rim] = (238, 234, 220)
        # Mountains.
        for poly, col in (
            ([(-52, -30), (-18, 22), (0, -2), (20, 28), (52, -28)], (240, 241, 233)),
            ([(-36, -30), (-10, 4), (8, -18), (28, 2), (44, -30)], (176, 204, 214)),
        ):
            inside, dist = sd_polygon(u, v, poly)
            cov = np.clip(0.5 - dist / 0.8, 0.0, 1.0)
            cov = np.where(inside, 1.0, cov)
            img = img * (1 - cov[..., None]) + np.array(col, np.float32)[None, None, :] * cov[..., None]
        # Sun.
        d = np.hypot(u - 33.0, v - 30.0)
        cov = np.clip(11.0 - d, 0.0, 1.0)
        img = img * (1 - cov[..., None]) + np.array([255, 208, 92], np.float32)[None, None, :] * cov[..., None]
        # Bottom rule.
        bar = (np.abs(v + 30) < 2.0) & (np.abs(u) < 46)
        img[bar] = (238, 234, 220)
    # Box-downsample by supersample factor.
    out = img.reshape(S, ss, S, ss, 3).mean(axis=(1, 3))
    return np.clip(out, 0, 255)


def make_signs():
    cells = [draw_sign_cell(k) for k in ("arrow_right", "arrow_left", "viewpoint")]
    atlas = np.concatenate(cells, axis=1)
    write_png(OUT / "T_Signs.png", atlas)


if __name__ == "__main__":
    make_galvanized()
    make_photo_normals()
    make_rock()
    make_signs()
    print("WORLD_TEXTURES DONE")
