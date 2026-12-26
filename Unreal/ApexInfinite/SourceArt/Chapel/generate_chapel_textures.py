"""Generate original CC0 procedural PBR textures for the ApexInfinite parish church.

Run with Blender's bundled Python (ships numpy):
  D:\\blender\\blender.exe -b --factory-startup -P Unreal/ApexInfinite/SourceArt/Chapel/generate_chapel_textures.py

All textures are authored procedurally here (no external imagery) and written as
PNG into SourceArt/Chapel. They are imported by Content/Python/build_chapel_assets.py.
"""
from pathlib import Path
import struct
import zlib

import numpy as np

OUT = Path(__file__).resolve().parent
OUT.mkdir(parents=True, exist_ok=True)


def write_png(path, arr):
    """Write an HxWx3 or HxWx4 uint8 array as PNG."""
    arr = np.ascontiguousarray(arr.astype(np.uint8))
    h, w, c = arr.shape
    color_type = 2 if c == 3 else 6
    raw = b"".join(b"\x00" + arr[y].tobytes() for y in range(h))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, color_type, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 6))
    png += chunk(b"IEND", b"")
    path.write_bytes(png)
    print("TEX", path.name, f"{w}x{h}", len(png))


def tile_fbm(size, seed, freqs=(2, 4, 8, 16), weights=(0.5, 0.25, 0.15, 0.1), aniso=1.0, phase_shift=0.0):
    """Smooth, exactly tileable noise made from integer-frequency harmonics."""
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
    """Tileable tangent-space normal map (DirectX green convention used by UE)."""
    dx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5
    dy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 0.5
    nx = -dx * strength
    ny = dy * strength  # image rows run downward; UE expects +Y down
    nz = np.ones_like(nx)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    n = np.stack([nx / ln, ny / ln, nz / ln], axis=-1)
    return np.clip((n * 0.5 + 0.5) * 255.0, 0, 255)


def lerp(a, b, t):
    return a + (b - a) * t


def colorize(gray, color_a, color_b):
    """Blend two RGB colours (0..255 tuples) using scalar gray 0..1."""
    a = np.array(color_a, np.float32)
    b = np.array(color_b, np.float32)
    return gray[..., None] * a + (1.0 - gray[..., None]) * b


def ashlar(size, rows, cols, seed, mortar=0.035, stagger=0.5, joint_jitter=0.0):
    """Return (block_id_variation, mortar_mask, edge_height) for a coursed stone wall."""
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    row = np.floor(y * rows).astype(np.int32)
    # Per-row horizontal shift with running bond offset on odd courses.
    shift = np.where(row % 2 == 1, stagger, 0.0)
    xoff = (x * cols + shift) % cols
    col = np.floor(xoff).astype(np.int32) % cols
    fy = y * rows - row
    fx = xoff - np.floor(xoff)
    # Distance to nearest block edge in tile units.
    ey = np.minimum(fy, 1.0 - fy) / rows
    ex = np.minimum(fx, 1.0 - fx) / cols
    edge = np.minimum(ey, ex)
    mortar_mask = np.clip(1.0 - edge / mortar, 0.0, 1.0)
    block_var = rng.uniform(0.0, 1.0, size=(rows, cols)).astype(np.float32)
    block_h = rng.uniform(0.0, 1.0, size=(rows, cols)).astype(np.float32)
    var_map = block_var[row % rows, col % cols]
    h_map = block_h[row % rows, col % cols]
    # Rounded bevel near joints.
    bevel = np.clip(edge / (mortar * 2.6), 0.0, 1.0)
    return var_map, mortar_mask, bevel, h_map


def make_stone():
    S = 512
    # Fine coursed rubble/ashlar limestone: small irregular courses with subtle
    # lime mortar joints rather than bold brick-like lines.
    var, mortar, bevel, blockh = ashlar(S, rows=5, cols=4, seed=11, mortar=0.017, stagger=0.5)
    # Break up the regular coursing with a second, larger-scale irregularity.
    var2, mortar2, _, _ = ashlar(S, rows=7, cols=3, seed=17, mortar=0.010, stagger=0.33)
    var = var * 0.65 + var2 * 0.35
    mortar = np.maximum(mortar * 0.72, mortar2 * 0.45)
    grain = tile_fbm(S, 101, freqs=(4, 10, 24, 48), weights=(0.35, 0.3, 0.2, 0.15))
    stain = tile_fbm(S, 102, freqs=(2, 5, 9), weights=(0.5, 0.3, 0.2), aniso=2.2)
    pits = tile_fbm(S, 103, freqs=(18, 32, 60), weights=(0.4, 0.35, 0.25))
    base = 0.63 + 0.13 * var + 0.10 * (blockh - 0.5) + 0.14 * (grain - 0.5) + 0.15 * (stain - 0.5)
    base -= 0.14 * np.clip((pits - 0.72) * 5.0, 0.0, 1.0)
    base = np.clip(base, 0.0, 1.0)
    # Warm limestone palette: pale buff sunlit stone to cool grey shadowed stone.
    warm = colorize(base, (238, 226, 200), (156, 141, 116))
    cool = colorize(base, (216, 208, 190), (134, 126, 112))
    mix = np.clip(0.35 + 0.5 * (stain - 0.5) + 0.3 * (var - 0.5), 0.0, 1.0)
    rgb = warm * mix[..., None] + cool * (1.0 - mix[..., None])
    # Subtle green-grey weathering streaks running down the wall.
    moss = np.clip((stain - 0.60) * 3.0, 0.0, 1.0) * np.clip((grain - 0.35) * 2.0, 0.0, 1.0)
    rgb = lerp(rgb, np.array([112, 122, 92], np.float32)[None, None, :], (moss * 0.30)[..., None])
    # Recessed lime mortar, only modestly darker than the stone.
    mortar_col = np.array([116, 108, 94], np.float32)[None, None, :]
    rgb = lerp(rgb, mortar_col, (mortar * 0.62)[..., None])
    rgb = np.clip(rgb, 0, 255)
    write_png(OUT / "T_ChapelStone.png", rgb)

    height = 0.50 * bevel + 0.18 * blockh + 0.18 * grain + 0.10 * pits - 0.22 * mortar
    height = (height - height.min()) / (height.max() - height.min())
    write_png(OUT / "T_ChapelStoneN.png", height_to_normal(height, 5.0))


def make_trim():
    S = 256
    grain = tile_fbm(S, 201, freqs=(3, 7, 16, 40), weights=(0.35, 0.3, 0.2, 0.15))
    stain = tile_fbm(S, 202, freqs=(2, 4, 8), weights=(0.5, 0.3, 0.2))
    base = np.clip(0.66 + 0.16 * (grain - 0.5) + 0.12 * (stain - 0.5), 0.0, 1.0)
    rgb = colorize(base, (244, 236, 216), (164, 152, 130))
    write_png(OUT / "T_ChapelTrim.png", rgb)
    height = 0.5 + 0.35 * (grain - 0.5) + 0.2 * (stain - 0.5)
    write_png(OUT / "T_ChapelTrimN.png", height_to_normal(height, 3.0))


def make_slate():
    S = 512
    rng = np.random.default_rng(301)
    rows, cols = 9, 6
    y, x = np.mgrid[0:S, 0:S].astype(np.float32) / S
    row = np.floor(y * rows).astype(np.int32)
    shift = np.where(row % 2 == 1, 0.5, 0.0)
    xoff = (x * cols + shift) % cols
    col = np.floor(xoff).astype(np.int32) % cols
    fy = y * rows - row
    fx = xoff - np.floor(xoff)
    tile_var = rng.uniform(0.0, 1.0, size=(rows, cols)).astype(np.float32)
    tile_h = rng.uniform(0.0, 1.0, size=(rows, cols)).astype(np.float32)
    v = tile_var[row % rows, col % cols]
    th = tile_h[row % rows, col % cols]
    # Each course overlaps the one below: dark shadow line at the exposed
    # bottom edge, lighter rounded face above it.
    edge_x = np.minimum(fx, 1.0 - fx)
    joint = np.clip(1.0 - edge_x * cols / 0.022, 0.0, 1.0)
    lip = np.exp(-((1.0 - fy) / 0.10) ** 2)
    grain = tile_fbm(S, 302, freqs=(6, 14, 34, 70), weights=(0.35, 0.3, 0.2, 0.15), aniso=0.4)
    base = 0.46 + 0.22 * (v - 0.5) + 0.14 * (th - 0.5) + 0.16 * (grain - 0.5) - 0.20 * lip - 0.16 * joint
    base = np.clip(base, 0.0, 1.0)
    rgb = colorize(base, (150, 158, 168), (44, 49, 58))
    # Lichen patches.
    lichen = tile_fbm(S, 303, freqs=(4, 9, 18), weights=(0.45, 0.35, 0.2))
    lichen = np.clip((lichen - 0.66) * 4.0, 0.0, 1.0) * np.clip((grain - 0.3) * 2.0, 0.0, 1.0)
    rgb = lerp(rgb, np.array([146, 148, 118], np.float32)[None, None, :], (lichen * 0.38)[..., None])
    write_png(OUT / "T_ChapelSlate.png", np.clip(rgb, 0, 255))

    height = 0.55 + 0.5 * fy + 0.18 * th - 0.35 * joint + 0.08 * grain
    height = (height - height.min()) / (height.max() - height.min())
    write_png(OUT / "T_ChapelSlateN.png", height_to_normal(height, 5.0))


def make_timber():
    S = 256
    rng = np.random.default_rng(401)
    y, x = np.mgrid[0:S, 0:S].astype(np.float32) / S
    planks = 6
    xoff = x * planks
    pi = np.floor(xoff).astype(np.int32)
    fx = xoff - pi
    plank_var = rng.uniform(0.0, 1.0, size=planks).astype(np.float32)[pi % planks]
    seam = np.clip(1.0 - np.minimum(fx, 1.0 - fx) * planks / 0.035, 0.0, 1.0)
    # Long vertical grain: high frequency across X, low frequency along Y.
    grain = tile_fbm(S, 402, freqs=(2, 5, 12, 28), weights=(0.3, 0.3, 0.22, 0.18), aniso=0.12)
    rings = 0.5 + 0.5 * np.sin((x * planks * 5.0 + grain * 6.5) * 2.0 * np.pi * 0.5 + plank_var * 9.0)
    base = 0.40 + 0.16 * (plank_var - 0.5) + 0.22 * (grain - 0.5) + 0.13 * (rings - 0.5) - 0.28 * seam
    base = np.clip(base, 0.0, 1.0)
    rgb = colorize(base, (122, 88, 58), (32, 21, 13))
    write_png(OUT / "T_ChapelTimber.png", rgb)
    height = 0.55 + 0.22 * (grain - 0.5) + 0.12 * (rings - 0.5) - 0.35 * seam
    write_png(OUT / "T_ChapelTimberN.png", height_to_normal(height, 4.0))


def make_glass():
    """Tileable leaded stained-glass quarries in jewel tones."""
    S = 256
    rng = np.random.default_rng(501)
    y, x = np.mgrid[0:S, 0:S].astype(np.float32) / S
    # Diamond quarry lattice.
    d1 = (x + y) * 4.0
    d2 = (x - y) * 4.0
    i1 = np.floor(d1).astype(np.int32)
    i2 = np.floor(d2).astype(np.int32)
    f1 = d1 - i1
    f2 = d2 - i2
    edge = np.minimum(np.minimum(f1, 1.0 - f1), np.minimum(f2, 1.0 - f2))
    lead = np.clip(1.0 - edge / 0.085, 0.0, 1.0)
    # Deterministic jewel colour per quarry cell.
    cell = (i1 * 73856093) ^ (i2 * 19349663)
    hue_sel = ((cell & 0xFFFF) / 65535.0)
    palette = [
        (156, 34, 26),    # ruby
        (26, 58, 138),    # cobalt
        (182, 122, 28),   # amber
        (28, 98, 66),     # emerald
        (104, 36, 112),   # amethyst
        (196, 156, 66),   # pale gold
        (34, 98, 146),    # sky blue
    ]
    rgb = np.zeros((S, S, 3), np.float32)
    for i, c in enumerate(palette):
        mask = (np.abs(hue_sel - i / len(palette)) < 0.5 / len(palette))
        rgb[mask] = np.array(c, np.float32)
    # Uneven hand-blown glass: brighten some cells, streak with low-freq noise.
    var = rng.uniform(0.75, 1.18, size=(32, 32)).astype(np.float32)
    sparkle = var[(i1 % 32), (i2 % 32)]
    mottle = tile_fbm(S, 502, freqs=(3, 7, 15), weights=(0.5, 0.3, 0.2))
    rgb *= (sparkle * (0.82 + 0.36 * mottle))[..., None]
    lead_col = np.array([20, 18, 16], np.float32)[None, None, :]
    rgb = lerp(rgb, lead_col, (lead * 0.92)[..., None])
    # Soft warm glow toward the centre of each quarry; lead stays dark.
    rgb = np.clip(rgb, 0, 255)
    write_png(OUT / "T_ChapelGlass.png", rgb)
    # Emissive map: same colours but strongly lifted, lead lines kept dark so
    # the tracery reads at driving distance.
    glow = np.clip(rgb * 1.12 + 8.0, 0, 255)
    glow = lerp(glow, lead_col, (lead * 0.85)[..., None])
    write_png(OUT / "T_ChapelGlassE.png", glow)


def make_gravel():
    S = 512
    rng = np.random.default_rng(601)
    rgb = np.zeros((S, S, 3), np.float32)
    height = np.zeros((S, S), np.float32)
    base = np.array([154, 142, 122], np.float32)
    rgb[:] = base
    # Scatter rounded pebbles and cobbles, wrapped across edges for tiling.
    for _ in range(2600):
        cx, cy = rng.uniform(0, S, 2)
        r = rng.uniform(2.5, 8.5) * (1.6 if rng.random() < 0.12 else 1.0)
        ry = r * rng.uniform(0.65, 1.0)
        ang = rng.uniform(0, np.pi)
        ca, sa = np.cos(ang), np.sin(ang)
        extent = int(r + 1)
        ys, xs = np.mgrid[-extent:extent + 1, -extent:extent + 1].astype(np.float32)
        ux = (xs * ca + ys * sa) / r
        uy = (-xs * sa + ys * ca) / ry
        d = np.sqrt(ux * ux + uy * uy)
        inside = d < 1.0
        if not inside.any():
            continue
        yy = (np.floor(cy).astype(int) + ys.astype(int)) % S
        xx = (np.floor(cx).astype(int) + xs.astype(int)) % S
        tone = rng.uniform(0.72, 1.16)
        tint = np.array([tone * rng.uniform(0.94, 1.06), tone, tone * rng.uniform(0.86, 1.0)], np.float32)
        c = base * tint
        dome = (1.0 - d * d)[..., None]
        sel = inside
        ys_i, xs_i = yy[sel], xx[sel]
        rgb[ys_i, xs_i] = lerp(rgb[ys_i, xs_i], c[None, :], 0.88 * np.clip(dome[sel] * 1.8, 0, 1))
        height[ys_i, xs_i] = np.maximum(height[ys_i, xs_i], np.clip(dome[sel][..., 0], 0, 1))
    grit = tile_fbm(S, 602, freqs=(8, 18, 40, 80), weights=(0.3, 0.3, 0.22, 0.18))
    rgb = rgb * (0.86 + 0.28 * grit[..., None])
    rgb = lerp(rgb, np.array([96, 90, 76], np.float32)[None, None, :], (0.25 * (1.0 - height))[..., None] * 0.4)
    write_png(OUT / "T_ChapelGravel.png", np.clip(rgb, 0, 255))
    h = np.clip(height * 0.85 + grit * 0.15, 0, 1)
    write_png(OUT / "T_ChapelGravelN.png", height_to_normal(h, 5.0))


def make_ivy():
    """RGBA alpha card of overlapping glossy ivy leaves for wall climbers and shrubs."""
    S = 512
    rng = np.random.default_rng(701)
    img = np.zeros((S, S, 4), np.float32)
    # Draw leaves in luminance order (darker behind), concentrated around the card.
    leaves = []
    for _ in range(170):
        a = rng.uniform(0, 2 * np.pi)
        rad = (rng.random() ** 0.62) * 0.44
        cx = 0.5 + np.cos(a) * rad
        cy = 0.5 + np.sin(a) * rad * 0.94
        size = rng.uniform(0.055, 0.105) * (1.05 - rad * 0.5)
        ang = rng.uniform(0, 2 * np.pi)
        lum = rng.uniform(0.55, 1.0)
        leaves.append((lum, cx, cy, size, ang))
    leaves.sort()
    ys, xs = np.mgrid[0:S, 0:S].astype(np.float32) / S
    for lum, cx, cy, size, ang in leaves:
        dx = xs - cx
        dy = ys - cy
        ca, sa = np.cos(ang), np.sin(ang)
        u = (dx * ca + dy * sa) / size
        v = (-dx * sa + dy * ca) / (size * 1.08)
        # Heart-shaped ivy leaf in polar form: pointed tip toward -v, twin basal
        # lobes, shallow notch at the stem and three soft side lobes.
        r = np.sqrt(u * u + v * v)
        phi = np.arctan2(u, -v)  # 0 at the pointed tip, +-pi at the stem
        lobes = (0.80 + 0.20 * np.abs(np.cos(1.5 * phi))) * (0.88 + 0.12 * np.cos(phi))
        notch = 0.30 * np.exp(-((np.abs(phi) - np.pi) / 0.55) ** 2)
        radius = np.maximum(0.15, lobes - notch)
        d = r / radius
        alpha = np.clip((1.0 - d) / 0.075, 0, 1)
        # Leaf colour: deep ivy green with pale veins and a soft glossy highlight.
        vein = np.exp(-(u / 0.075) ** 2) * 0.55 + np.exp(-((np.abs(v) - 0.12) / 0.06) ** 2) * np.exp(-(u / 0.45) ** 2) * 0.22
        base_c = np.array([40 + rng.uniform(-8, 14), 82 + rng.uniform(-14, 22), 32 + rng.uniform(-8, 12)], np.float32)
        col = base_c * (0.60 + 0.40 * lum) * (0.84 + 0.26 * np.clip(v + 0.5, 0, 1))[..., None]
        col = col + vein[..., None] * np.array([62, 76, 32], np.float32)[None, None, :] * 0.7
        hl = np.exp(-(((u + 0.26) / 0.20) ** 2 + ((v - 0.05) / 0.26) ** 2)) * 24.0
        col = col + hl[..., None] * np.array([0.85, 1.0, 0.65], np.float32)[None, None, :]
        a = alpha[..., None]
        img[..., :3] = img[..., :3] * (1 - a) + np.clip(col, 0, 255) * a
        img[..., 3] = np.maximum(img[..., 3], alpha * 255.0)
    # Bleed RGB into transparent margins so mips avoid dark fringes.
    rgb = img[..., :3].copy()
    alpha = img[..., 3] > 24
    for _ in range(10):
        acc = np.zeros_like(rgb)
        cnt = np.zeros((S, S), np.float32)
        for oy, ox in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            m = np.roll(alpha, (oy, ox), axis=(0, 1)) & ~alpha
            acc += np.roll(rgb, (oy, ox), axis=(0, 1)) * m[..., None]
            cnt += m
        fill = cnt > 0
        rgb[fill] = acc[fill] / cnt[fill][:, None]
        alpha = alpha | fill
    out = np.concatenate([rgb, img[..., 3:4]], axis=-1)
    write_png(OUT / "T_ChapelIvy.png", np.clip(out, 0, 255))


if __name__ == "__main__":
    make_stone()
    make_trim()
    make_slate()
    make_timber()
    make_glass()
    make_gravel()
    make_ivy()
    print("CHAPEL_TEXTURES DONE")
