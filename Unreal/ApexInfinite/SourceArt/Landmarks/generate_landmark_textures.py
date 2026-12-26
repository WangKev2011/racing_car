"""Generate original procedural PBR helper textures for the ApexInfinite landmark pack.

Run with Blender's bundled Python (ships numpy):
  D:\\blender\\blender.exe -b --factory-startup -P Unreal/ApexInfinite/SourceArt/Landmarks/generate_landmark_textures.py

All textures are authored procedurally here (no external imagery) and written as
PNG into SourceArt/Landmarks. They are imported by Content/Python/build_landmarks_assets.py.
"""
from pathlib import Path
import struct
import zlib
import numpy as np

OUT = Path(__file__).resolve().parent
OUT.mkdir(parents=True, exist_ok=True)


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


def tile_fbm(size, seed, freqs=(2, 4, 8, 16, 32), weights=(0.40, 0.25, 0.17, 0.11, 0.07), aniso=1.0, phase_shift=0.0):
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    out = np.zeros((size, size), np.float32)
    for f, w in zip(freqs, weights):
        for _ in range(4):
            kx = int(rng.integers(-f, f + 1))
            ky = int(round(rng.integers(-f, f + 1) * aniso))
            if kx == 0 and ky == 0:
                continue
            ph = rng.uniform(0, 2 * np.pi) + phase_shift
            out += w * np.sin(2 * np.pi * (kx * x + ky * y) + ph) / 4.0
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
    nx /= ln; ny /= ln; nz /= ln
    # DirectX green-down convention used by UE.
    return np.stack([(nx * 0.5 + 0.5), (ny * 0.5 + 0.5), (nz * 0.5 + 0.5)], axis=-1)


def clamp01(a):
    return np.clip(a, 0.0, 1.0)


def colorize(base, shade):
    return clamp01(base[None, None, :] * shade[..., None]) * 255.0


# ---------------------------------------------------------------------------
# Tiled material textures
# ---------------------------------------------------------------------------
def gen_vermilion():
    s = 512
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) / s
    grain = tile_fbm(s, 101, freqs=(2, 6, 18, 48, 96), weights=(0.15, 0.15, 0.25, 0.25, 0.20), aniso=0.18)
    fine = tile_fbm(s, 102, freqs=(8, 26, 64, 128), weights=(0.3, 0.3, 0.25, 0.15), aniso=0.25)
    wear = tile_fbm(s, 103, freqs=(3, 7, 15, 31), weights=(0.4, 0.3, 0.2, 0.1))
    shade = 0.70 + 0.32 * (grain * 0.55 + fine * 0.25 + wear * 0.20)
    # Darker old lacquer patches and sun-bleached top streaks.
    blot = clamp01((tile_fbm(s, 104, freqs=(2, 5, 11, 23), weights=(0.45, 0.3, 0.15, 0.1)) - 0.58) * 3.4)
    shade *= 1.0 - 0.32 * blot
    base = np.array([0.78, 0.105, 0.045], np.float32)
    rgb = colorize(base, shade)
    write_png(OUT / "T_LandmarkVermilion.png", rgb)
    height = (grain * 0.55 + fine * 0.45)
    write_png(OUT / "T_LandmarkVermilionN.png", height_to_normal(height, 1.35) * 255.0)


def gen_plaster():
    s = 512
    coarse = tile_fbm(s, 201, freqs=(2, 5, 11, 23), weights=(0.45, 0.28, 0.17, 0.10))
    fine = tile_fbm(s, 202, freqs=(12, 32, 72, 128), weights=(0.35, 0.3, 0.2, 0.15))
    stains = clamp01((tile_fbm(s, 203, freqs=(2, 4, 9), weights=(0.5, 0.3, 0.2)) - 0.45) * 2.2)
    shade = 0.82 + 0.16 * coarse + 0.07 * fine - 0.16 * stains
    base = np.array([0.78, 0.745, 0.655], np.float32)
    write_png(OUT / "T_LandmarkPlaster.png", colorize(base, shade))
    height = 0.55 * fine + 0.45 * coarse - 0.20 * stains
    write_png(OUT / "T_LandmarkPlasterN.png", height_to_normal(height, 1.15) * 255.0)


def gen_kawara():
    s = 512
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) / s
    # Rounded vertical tile ribs and overlapping horizontal courses.
    ribs = np.abs(np.sin((x * 16.0) * np.pi))
    overlap = np.abs(np.sin((y * 12.0) * np.pi))
    height = np.power(1.0 - ribs, 0.75) * 0.65 + (1.0 - overlap) * 0.25
    height += 0.08 * tile_fbm(s, 301, freqs=(4, 9, 21, 47), weights=(0.35, 0.3, 0.2, 0.15))
    shade = 0.52 + 0.34 * height
    streak = clamp01((tile_fbm(s, 302, freqs=(2, 5, 13, 29), weights=(0.4, 0.3, 0.2, 0.1), aniso=0.25) - 0.55) * 2.4)
    shade *= 1.0 - 0.18 * streak
    base = np.array([0.155, 0.185, 0.235], np.float32)
    write_png(OUT / "T_LandmarkKawara.png", colorize(base, shade))
    write_png(OUT / "T_LandmarkKawaraN.png", height_to_normal(height, 2.4) * 255.0)


def gen_sandstone():
    s = 512
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) / s
    warp = tile_fbm(s, 401, freqs=(2, 4, 9, 17), weights=(0.4, 0.3, 0.2, 0.1))
    strata = np.sin(2 * np.pi * (y * 7.0 + 0.35 * warp)) * 0.5 + 0.5
    strata2 = np.sin(2 * np.pi * (y * 13.0 + 0.55 * warp + 0.3)) * 0.5 + 0.5
    grain = tile_fbm(s, 402, freqs=(4, 11, 27, 61, 128), weights=(0.3, 0.25, 0.2, 0.15, 0.1))
    height = 0.46 * strata + 0.2 * strata2 + 0.34 * grain
    bands = 0.5 + 0.5 * np.sin(2 * np.pi * (y * 5.0 + 0.25 * warp + 0.13))
    colA = np.array([0.62, 0.36, 0.20], np.float32)
    colB = np.array([0.78, 0.58, 0.36], np.float32)
    colC = np.array([0.50, 0.30, 0.22], np.float32)
    rgb = colA[None, None, :] * (1 - bands[..., None]) + colB[None, None, :] * bands[..., None]
    shade = 0.72 + 0.38 * grain + 0.18 * strata
    # Darker weathered cracks / iron bands.
    crack = clamp01((tile_fbm(s, 403, freqs=(5, 14, 32), weights=(0.45, 0.3, 0.25), aniso=0.35) - 0.60) * 4.5)
    rgb = clamp01(rgb * shade[..., None])
    rgb = rgb * (1 - 0.45 * crack[..., None]) + colC[None, None, :] * 0.45 * crack[..., None]
    write_png(OUT / "T_LandmarkSandstone.png", rgb * 255.0)
    write_png(OUT / "T_LandmarkSandstoneN.png", height_to_normal(height, 3.0) * 255.0)


def gen_corrugated():
    s = 512
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) / s
    ribs = np.sin(x * 2 * np.pi * 20.0) * 0.5 + 0.5
    height = ribs * 0.82 + 0.18 * tile_fbm(s, 501, freqs=(4, 12, 28, 64), weights=(0.3, 0.3, 0.2, 0.2))
    rust = clamp01((tile_fbm(s, 502, freqs=(3, 7, 16, 37), weights=(0.4, 0.3, 0.2, 0.1), aniso=0.35) - 0.52) * 2.8)
    rust *= 0.35 + 0.65 * (1.0 - y * 0.3)
    base = np.array([0.46, 0.50, 0.53], np.float32)
    rgb = base[None, None, :] * (0.68 + 0.44 * ribs[..., None]) * (0.86 + 0.28 * tile_fbm(s, 503, freqs=(3, 9, 21), weights=(0.4, 0.35, 0.25))[..., None])
    rust_col = np.array([0.42, 0.20, 0.08], np.float32)
    rgb = rgb * (1 - 0.62 * rust[..., None]) + rust_col[None, None, :] * 0.62 * rust[..., None]
    write_png(OUT / "T_LandmarkCorrugated.png", clamp01(rgb) * 255.0)
    write_png(OUT / "T_LandmarkCorrugatedN.png", height_to_normal(height + 0.25 * rust, 2.8) * 255.0)


# ---------------------------------------------------------------------------
# Warm window texture (mapped 0..1 per window quad)
# ---------------------------------------------------------------------------
def gen_window():
    s = 512
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) / s
    # 2x2 panes inside a dark frame; warm interior light with curtains and mullions.
    glow = np.exp(-((x - 0.5) ** 2 * 2.4 + (y - 0.52) ** 2 * 1.7))
    curtain = 0.55 + 0.25 * np.sin(x * 2 * np.pi * 6.0) * np.exp(-((x - 0.28) ** 2) * 14.0)
    curtain += 0.55 * np.exp(-((x - 0.76) ** 2) * 10.0)
    interior = clamp01(0.30 + 0.55 * glow + 0.22 * curtain)
    warm = np.stack([interior * 1.00, interior * 0.72, interior * 0.34], axis=-1)
    frame = np.zeros((s, s), np.float32)
    border = (x < 0.055) | (x > 0.945) | (y < 0.055) | (y > 0.945)
    mull_v = np.abs(x - 0.5) < 0.022
    mull_h = np.abs(y - 0.5) < 0.026
    bars = border | mull_v | mull_h
    rgb = warm * (1 - bars[..., None]) + np.array([0.06, 0.045, 0.035], np.float32)[None, None, :] * bars[..., None]
    write_png(OUT / "T_LandmarkWindow.png", clamp01(rgb) * 255.0)
    em = warm * (1 - bars[..., None] * 0.94)
    write_png(OUT / "T_LandmarkWindowE.png", clamp01(em) * 255.0)


# ---------------------------------------------------------------------------
# Sign / vending / emblem atlas 4x4 cells, each 256x256
# ---------------------------------------------------------------------------
FONT = {
    "A": ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    "B": ["11110", "10001", "10001", "11110", "10001", "10001", "11110"],
    "C": ["01111", "10000", "10000", "10000", "10000", "10000", "01111"],
    "D": ["11110", "10001", "10001", "10001", "10001", "10001", "11110"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "F": ["11111", "10000", "10000", "11110", "10000", "10000", "10000"],
    "G": ["01111", "10000", "10000", "10111", "10001", "10001", "01111"],
    "H": ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    "I": ["11111", "00100", "00100", "00100", "00100", "00100", "11111"],
    "K": ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
    "L": ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
    "M": ["10001", "11011", "10101", "10101", "10001", "10001", "10001"],
    "N": ["10001", "11001", "10101", "10011", "10001", "10001", "10001"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "P": ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "T": ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
    "V": ["10001", "10001", "10001", "10001", "10001", "01010", "00100"],
    "W": ["10001", "10001", "10001", "10101", "10101", "10101", "01010"],
    "X": ["10001", "10001", "01010", "00100", "01010", "10001", "10001"],
    "Y": ["10001", "10001", "01010", "00100", "00100", "00100", "00100"],
    "0": ["01110", "10001", "10011", "10101", "11001", "10001", "01110"],
    "1": ["00100", "01100", "00100", "00100", "00100", "00100", "01110"],
    "2": ["01110", "10001", "00001", "00110", "01000", "10000", "11111"],
    "3": ["11110", "00001", "00001", "01110", "00001", "00001", "11110"],
    "4": ["10001", "10001", "10001", "11111", "00001", "00001", "00001"],
    "5": ["11111", "10000", "11110", "00001", "00001", "10001", "01110"],
    "6": ["01110", "10000", "11110", "10001", "10001", "10001", "01110"],
    "7": ["11111", "00001", "00010", "00100", "01000", "01000", "01000"],
    "8": ["01110", "10001", "10001", "01110", "10001", "10001", "01110"],
    "9": ["01110", "10001", "10001", "01111", "00001", "00001", "01110"],
    " ": ["00000"] * 7,
    ".": ["00000", "00000", "00000", "00000", "00000", "00110", "00110"],
    "-": ["00000", "00000", "00000", "11111", "00000", "00000", "00000"],
    "|": ["00100"] * 7,
    "!": ["00100", "00100", "00100", "00100", "00100", "00000", "00100"],
    "=": ["00000", "11111", "00000", "11111", "00000", "00000", "00000"],
}


def draw_text(img, text, x, y, scale, color, spacing=1):
    h, w, _ = img.shape
    cx = x
    for ch in text.upper():
        glyph = FONT.get(ch, FONT[" "])
        for row, bits in enumerate(glyph):
            for col, bit in enumerate(bits):
                if bit == "1":
                    x0 = cx + col * scale
                    y0 = y + row * scale
                    x1 = min(w, x0 + scale)
                    y1 = min(h, y0 + scale)
                    if x0 < w and y0 < h and x1 > 0 and y1 > 0:
                        img[max(0, y0):y1, max(0, x0):x1] = color
        cx += (len(glyph[0]) + spacing) * scale


def fill_cell(atlas, ix, iy, rgb):
    cs = atlas.shape[0] // 4
    atlas[iy * cs:(iy + 1) * cs, ix * cs:(ix + 1) * cs] = rgb


def cell_slice(atlas, ix, iy):
    cs = atlas.shape[0] // 4
    return atlas[iy * cs:(iy + 1) * cs, ix * cs:(ix + 1) * cs]


def gen_signs():
    s = 1024
    atlas = np.zeros((s, s, 3), np.float32)
    cs = s // 4
    yy, xx = np.mgrid[0:cs, 0:cs].astype(np.float32) / cs

    # (0,0) Torii plaque: black lacquer with gold frame and stylised mountain crest.
    c = cell_slice(atlas, 0, 0)
    c[:] = np.array([0.055, 0.05, 0.045], np.float32)
    border = (xx < 0.06) | (xx > 0.94) | (yy < 0.06) | (yy > 0.94)
    c[border] = np.array([0.80, 0.62, 0.22], np.float32)
    c[int(.26 * cs):int(.30 * cs), int(.24 * cs):int(.76 * cs)] = np.array([0.80, 0.62, 0.22], np.float32)
    c[int(.68 * cs):int(.72 * cs), int(.24 * cs):int(.76 * cs)] = np.array([0.80, 0.62, 0.22], np.float32)
    for k in range(3):
        cx = int((0.32 + k * 0.18) * cs)
        c[int(.38 * cs):int(.64 * cs), cx - int(.035 * cs):cx + int(.035 * cs)] = np.array([0.86, 0.68, 0.25], np.float32)

    # (1,0) Tea house wooden signboard with cream disc and red seal.
    c = cell_slice(atlas, 1, 0)
    c[:] = np.array([0.30, 0.20, 0.11], np.float32)
    c += (tile_fbm(cs, 601, freqs=(3, 7, 15), weights=(0.4, 0.35, 0.25))[..., None] - 0.5) * 0.08
    center = (xx - 0.5) ** 2 + (yy - 0.5) ** 2
    c[center < 0.26 ** 2] = np.array([0.86, 0.80, 0.65], np.float32)
    c[(xx - 0.5) ** 2 + (yy - 0.5) ** 2 < 0.12 ** 2] = np.array([0.72, 0.12, 0.08], np.float32)
    c[int(.12 * cs):int(.16 * cs), int(.10 * cs):int(.90 * cs)] = np.array([0.14, 0.09, 0.05], np.float32)
    c[int(.84 * cs):int(.88 * cs), int(.10 * cs):int(.90 * cs)] = np.array([0.14, 0.09, 0.05], np.float32)

    # (2,0) Gas station main sign: cream panel, red/teal sunburst and APEX text.
    c = cell_slice(atlas, 2, 0)
    c[:] = np.array([0.88, 0.82, 0.66], np.float32)
    c[(xx < 0.04) | (xx > 0.96) | (yy < 0.04) | (yy > 0.96)] = np.array([0.22, 0.52, 0.52], np.float32)
    for a in range(12):
        ang = a * np.pi / 6.0
        dx = xx - 0.5; dy = yy - 0.38
        proj = dx * np.cos(ang) + dy * np.sin(ang)
        perp = -dx * np.sin(ang) + dy * np.cos(ang)
        ray = (proj > 0.05) & (proj < 0.23) & (np.abs(perp) < 0.012)
        c[ray] = np.array([0.78, 0.18, 0.10], np.float32)
    c[(xx - 0.5) ** 2 + (yy - 0.38) ** 2 < 0.085 ** 2] = np.array([0.80, 0.20, 0.11], np.float32)
    c[(xx - 0.5) ** 2 + (yy - 0.38) ** 2 < 0.045 ** 2] = np.array([0.92, 0.82, 0.45], np.float32)
    # Text drawn after slice is assigned back below.

    # (3,0) Price board: black panel with cream digits.
    c = cell_slice(atlas, 3, 0)
    c[:] = np.array([0.045, 0.047, 0.05], np.float32)
    c[(xx < 0.05) | (xx > 0.95) | (yy < 0.05) | (yy > 0.95)] = np.array([0.78, 0.68, 0.42], np.float32)

    # (0,1) Marshal / corner board: Nordschleife yellow with red diagonal bands and dark arrow.
    c = cell_slice(atlas, 0, 1)
    c[:] = np.array([0.92, 0.72, 0.10], np.float32)
    band = np.abs(((xx + yy) * 4.0) % 1.0 - 0.5) < 0.11
    c[band] = np.array([0.66, 0.09, 0.07], np.float32)
    c[(xx > 0.09) & (xx < 0.91) & (yy > 0.09) & (yy < 0.91) & (yy < 0.19)] = np.array([0.06, 0.06, 0.06], np.float32)
    c[(xx > 0.09) & (xx < 0.91) & (yy > 0.81) & (yy < 0.91)] = np.array([0.06, 0.06, 0.06], np.float32)

    # (1,1) Vending red; (2,1) vending blue; (3,1) vending coffee/white.
    vending_colors = [(1, 1, np.array([0.78, 0.16, 0.12], np.float32), np.array([0.95, 0.94, 0.90], np.float32)),
                      (2, 1, np.array([0.13, 0.39, 0.78], np.float32), np.array([0.93, 0.95, 0.98], np.float32)),
                      (3, 1, np.array([0.84, 0.80, 0.72], np.float32), np.array([0.20, 0.14, 0.10], np.float32))]
    for ix, iy, body, panel in vending_colors:
        c = cell_slice(atlas, ix, iy)
        c[:] = body
        c[(xx > 0.08) & (xx < 0.92) & (yy > 0.06) & (yy < 0.52)] = panel
        # Product cans/bottles grid in the display window.
        for row in range(3):
            for col in range(6):
                x0 = 0.12 + col * 0.13
                y0 = 0.10 + row * 0.13
                hue = [(0.82, 0.16, 0.10), (0.12, 0.45, 0.20), (0.90, 0.66, 0.12), (0.14, 0.30, 0.67), (0.85, 0.85, 0.85)][(row * 2 + col) % 5]
                col_mask = (xx > x0) & (xx < x0 + 0.085) & (yy > y0) & (yy < y0 + 0.10)
                c[col_mask] = np.array(hue, np.float32)
        # Buttons & dispenser slot.
        c[(yy > 0.60) & (yy < 0.66) & (xx > 0.15) & (xx < 0.85)] = np.array([0.08, 0.08, 0.09], np.float32)
        c[(yy > 0.76) & (yy < 0.88) & (xx > 0.18) & (xx < 0.82)] = np.array([0.035, 0.035, 0.04], np.float32)
        for col in range(5):
            x0 = 0.19 + col * 0.13
            c[(yy > 0.66) & (yy < 0.72) & (xx > x0) & (xx < x0 + 0.08)] = np.array([0.95, 0.78, 0.28], np.float32)

    # (0,2) Route 9 billboard: teal sky, cream winding road, orange sun.
    c = cell_slice(atlas, 0, 2)
    c[:] = np.array([0.10, 0.36, 0.42], np.float32)
    c[(xx - 0.74) ** 2 + (yy - 0.26) ** 2 < 0.11 ** 2] = np.array([0.90, 0.55, 0.20], np.float32)
    road = np.abs(xx - (0.30 + 0.18 * np.sin(yy * 9.0))) < 0.055
    c[road & (yy > 0.28)] = np.array([0.88, 0.82, 0.68], np.float32)
    c[(yy > 0.10) & (yy < 0.27) & (xx > 0.07) & (xx < 0.93) & (yy < 0.19)] = np.array([0.06, 0.08, 0.09], np.float32)

    # (1,2) Shop / open sign.
    c = cell_slice(atlas, 1, 2)
    c[:] = np.array([0.10, 0.12, 0.14], np.float32)
    c[(xx > 0.08) & (xx < 0.92) & (yy > 0.28) & (yy < 0.72)] = np.array([0.72, 0.15, 0.11], np.float32)
    c[(xx > 0.12) & (xx < 0.88) & (yy > 0.32) & (yy < 0.68) & ((xx < 0.16) | (xx > 0.84) | (yy < 0.36) | (yy > 0.64))] = np.array([0.92, 0.82, 0.55], np.float32)

    # (2,2) Indigo noren with white mountain crest.
    c = cell_slice(atlas, 2, 2)
    c[:] = np.array([0.10, 0.16, 0.34], np.float32)
    tri = (yy > 0.34 + np.abs(xx - 0.5) * 0.9) & (yy < 0.68) & (np.abs(xx - 0.5) < 0.28)
    c[tri] = np.array([0.86, 0.85, 0.80], np.float32)
    c[(np.abs(xx - 0.5) < 0.012) & (yy > 0.0) & (yy < 1.0)] = np.array([0.04, 0.06, 0.12], np.float32)

    # (3,2) Pump dial face.
    c = cell_slice(atlas, 3, 2)
    c[:] = np.array([0.86, 0.82, 0.72], np.float32)
    c[(xx - 0.5) ** 2 + (yy - 0.5) ** 2 < 0.36 ** 2] = np.array([0.10, 0.09, 0.08], np.float32)
    c[(xx - 0.5) ** 2 + (yy - 0.5) ** 2 < 0.31 ** 2] = np.array([0.88, 0.84, 0.71], np.float32)
    for a in range(12):
        ang = a * np.pi / 6.0
        rx, ry = 0.5 + 0.25 * np.cos(ang), 0.5 + 0.25 * np.sin(ang)
        c[(np.abs(xx - rx) < 0.015) & (np.abs(yy - ry) < 0.015)] = np.array([0.12, 0.10, 0.08], np.float32)
    c[(np.abs(xx - (0.5 + (yy - 0.5) * 0.65)) < 0.016) & (yy > 0.28) & (yy < 0.52)] = np.array([0.72, 0.10, 0.07], np.float32)

    # (0,3) Wooden roadside board / cafe menu with cream strip lines.
    c = cell_slice(atlas, 0, 3)
    c[:] = np.array([0.26, 0.17, 0.09], np.float32)
    for row in range(5):
        y0 = 0.15 + row * 0.15
        c[(yy > y0) & (yy < y0 + 0.055) & (xx > 0.12) & (xx < 0.88)] = np.array([0.84, 0.78, 0.64], np.float32)

    # (1,3) Blue touge hairpin board: white border, chevron-hairpin pictogram and R=15 callout.
    c = cell_slice(atlas, 1, 3)
    c[:] = np.array([0.06, 0.17, 0.42], np.float32)
    c[(xx < 0.055) | (xx > 0.945) | (yy < 0.055) | (yy > 0.945)] = np.array([0.90, 0.92, 0.95], np.float32)
    c[(xx < 0.085) | (xx > 0.915) | (yy < 0.085) | (yy > 0.915)] = np.array([0.06, 0.17, 0.42], np.float32)
    # White hairpin sweep arrow (U-turn) drawn as a thick sinusoidal band.
    band = (yy > 0.28) & (yy < 0.58) & (np.abs(xx - (0.50 + 0.20 * np.sin((yy - 0.28) / 0.30 * 2.4 * np.pi))) < 0.055)
    c[band] = np.array([0.92, 0.94, 0.96], np.float32)
    # Arrow head at the upper right end.
    head = (yy > 0.20) & (yy < 0.40) & (xx > 0.62) & (xx < 0.84) & (np.abs((yy - 0.30)) < (0.84 - xx) * 0.55)
    c[head] = np.array([0.92, 0.94, 0.96], np.float32)

    # (2,3) Retro desert motel neon panel: dark teal with cream MOTEL and red VACANCY.
    c = cell_slice(atlas, 2, 3)
    c[:] = np.array([0.045, 0.085, 0.095], np.float32)
    c[(xx < 0.04) | (xx > 0.96) | (yy < 0.035) | (yy > 0.965)] = np.array([0.90, 0.62, 0.22], np.float32)
    c[(yy > 0.62) & (yy < 0.655) & (xx > 0.10) & (xx < 0.90)] = np.array([0.72, 0.16, 0.12], np.float32)
    star = (xx - 0.84) ** 2 + (yy - 0.16) ** 2 < 0.055 ** 2
    c[star] = np.array([0.92, 0.72, 0.26], np.float32)

    # (3,3) Oasis / scenic route board: sand-cream panel with teal palm silhouette.
    c = cell_slice(atlas, 3, 3)
    c[:] = np.array([0.86, 0.78, 0.60], np.float32)
    c[(xx < 0.05) | (xx > 0.95) | (yy < 0.05) | (yy > 0.95)] = np.array([0.10, 0.34, 0.36], np.float32)
    c[(yy > 0.62) & (yy < 0.90) & (np.abs(xx - 0.5) < 0.035 + (yy - 0.62) * 0.25)] = np.array([0.12, 0.30, 0.20], np.float32)
    frond = ((np.abs(xx - 0.5) < 0.32) & (yy > 0.24) & (yy < 0.34)) | ((np.abs(xx - 0.5) < 0.22) & (yy > 0.17) & (yy < 0.24))
    c[frond] = np.array([0.11, 0.36, 0.26], np.float32)

    # Text: draw into the cells after filling.
    def draw_in_cell(ix, iy, text, x, y, scale, color, spacing=1):
        cell = cell_slice(atlas, ix, iy)
        draw_text(cell, text, x, y, scale, np.array(color, np.float32), spacing)

    draw_in_cell(2, 0, "APEX", 26, 142, 7, (0.10, 0.30, 0.31), 1)
    draw_in_cell(2, 0, "FUEL", 54, 206, 5, (0.72, 0.14, 0.09), 1)
    draw_in_cell(3, 0, "3.99", 26, 44, 8, (0.88, 0.80, 0.55), 1)
    draw_in_cell(3, 0, "4.59", 26, 142, 8, (0.88, 0.80, 0.55), 1)
    draw_in_cell(0, 1, "9", 92, 58, 14, (0.06, 0.06, 0.06), 1)
    draw_in_cell(1, 2, "OPEN", 50, 96, 7, (0.92, 0.82, 0.55), 1)
    draw_in_cell(0, 2, "ROUTE 9", 24, 24, 5, (0.90, 0.84, 0.68), 1)
    draw_in_cell(0, 3, "TOUGE", 38, 24, 5, (0.90, 0.84, 0.68), 1)
    draw_in_cell(0, 3, "CAFE", 54, 96, 5, (0.90, 0.84, 0.68), 1)
    draw_in_cell(0, 3, "24H", 68, 168, 5, (0.90, 0.84, 0.68), 1)
    draw_in_cell(1, 3, "R=15", 64, 190, 8, (0.92, 0.94, 0.96), 1)
    draw_in_cell(2, 3, "MOTEL", 22, 72, 7, (0.98, 0.86, 0.60), 1)
    draw_in_cell(2, 3, "VACANCY", 26, 148, 5, (0.95, 0.34, 0.22), 1)
    draw_in_cell(2, 3, "POOL", 78, 198, 4, (0.55, 0.85, 0.82), 1)
    draw_in_cell(3, 3, "OASIS", 44, 96, 6, (0.08, 0.28, 0.30), 1)

    write_png(OUT / "T_LandmarkSigns.png", clamp01(atlas) * 255.0)


if __name__ == "__main__":
    gen_vermilion()
    gen_plaster()
    gen_kawara()
    gen_sandstone()
    gen_corrugated()
    gen_window()
    gen_signs()
    print("LANDMARK TEXTURES DONE")
