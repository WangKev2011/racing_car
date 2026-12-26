"""Generate PBR/sign textures for the upgraded environment assets originally sourced from
the user-provided RacingBlenderAssets library (re-materialed with project CC0 photo maps).

Run with Blender's bundled Python:
  D:\\blender\\5.2\\python\\bin\\python.exe Unreal/ApexInfinite/SourceArt/ExternalIntegrated/generate_ext_textures.py
"""
from pathlib import Path
import sys
import numpy as np
import OpenImageIO as oiio

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parents[1]                       # Unreal/ApexInfinite
NAT = PROJECT / "SourceArt" / "Natural" / "Textures"
OUT = PROJECT / "SourceArt" / "Landmarks"       # shared landmark texture folder (T_Landmark*)
sys.path.insert(0, str(PROJECT / "SourceArt" / "Landmarks"))
import generate_landmark_textures as G  # noqa: E402  (reuse draw_text / write_png / fbm helpers)


def read_rgb(path):
    inp = oiio.ImageInput.open(str(path))
    spec = inp.spec()
    px = inp.read_image("float")
    inp.close()
    return np.asarray(px, dtype=np.float32).reshape(spec.height, spec.width, spec.nchannels)[:, :, :3]


def read_gray(path):
    inp = oiio.ImageInput.open(str(path))
    spec = inp.spec()
    px = inp.read_image("float")
    inp.close()
    arr = np.asarray(px, dtype=np.float32).reshape(spec.height, spec.width, spec.nchannels)
    return arr[:, :, 0]


def resize(arr, w, h):
    h0, w0 = arr.shape[:2]
    if (w0, h0) == (w, h):
        return arr.astype(np.float32)
    c = 1 if arr.ndim == 2 else arr.shape[2]
    a = arr if arr.ndim == 3 else arr[:, :, None]
    buf = oiio.ImageBuf(oiio.ImageSpec(w0, h0, c, "float"))
    buf.set_pixels(oiio.ROI(0, w0, 0, h0, 0, 1, 0, c), a.astype(np.float32))
    roi = oiio.ROI(0, w, 0, h, 0, 1, 0, c)
    out = np.asarray(oiio.ImageBufAlgo.resize(buf, "", 0.0, roi).get_pixels(oiio.FLOAT), dtype=np.float32).reshape(h, w, c)
    return out[:, :, 0] if arr.ndim == 2 else out


def write_png_rgba(path, arr):
    arr = np.clip(arr, 0.0, 1.0).astype(np.float32)
    h, w, c = arr.shape
    spec = oiio.ImageSpec(w, h, c, "uint8")
    spec.attribute("png:compressionLevel", 6)
    out = oiio.ImageOutput.create(str(path))
    if not out.open(str(path), spec):
        raise RuntimeError(out.geterror())
    out.write_image(arr)
    out.close()
    print("TEX", path.name, f"{w}x{h}x{c}", flush=True)


def tex(tid, m):
    return read_rgb(NAT / tid / f"{tid}_{m}_2k.jpg")


def grade(rgb, tint=(1, 1, 1), gain=1.0, contrast=1.0, sat=1.0):
    x = rgb * np.array(tint, dtype=np.float32)[None, None, :] * gain
    if contrast != 1.0:
        x = (x - 0.5) * contrast + 0.5
    if sat != 1.0:
        lum = (x * np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)).sum(axis=2, keepdims=True)
        x = lum + (x - lum) * sat
    return np.clip(x, 0.0, 1.0)


def gen_red_steel():
    base = resize(tex("corrugated_iron", "diffuse"), 1024, 1024)
    rust = resize(tex("rusty_corrugated_iron", "diffuse"), 1024, 1024)
    base_n = resize(tex("corrugated_iron", "nor_dx"), 1024, 1024)
    red = grade(base, tint=(0.98, 0.19, 0.11), gain=1.14, contrast=1.06, sat=0.95)
    rl = (rust * np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)).sum(axis=2, keepdims=True)
    mask = np.clip((rl - 0.22) * 2.6, 0.0, 1.0) * 0.34
    col = red * (1.0 - mask) + grade(rust, tint=(0.85, 0.62, 0.48), gain=0.85, contrast=1.05) * mask
    G.write_png(OUT / "T_LandmarkExtRedSteel.png", np.clip(col, 0, 1) * 255.0)
    G.write_png(OUT / "T_LandmarkExtRedSteelN.png", np.clip(base_n, 0, 1) * 255.0)


def gen_concrete():
    diff = resize(tex("white_plaster_rough_01", "diffuse"), 1024, 1024)
    nor = resize(tex("white_plaster_rough_01", "nor_dx"), 1024, 1024)
    col = grade(diff, tint=(0.88, 0.87, 0.84), gain=1.44, contrast=1.04, sat=0.8)
    # Water stains, vertical damp streaks and faint board-form lines.
    y, x = np.mgrid[0:1024, 0:1024].astype(np.float32) / 1024.0
    streak = G.tile_fbm(1024, 501, freqs=(3, 8, 20, 44), weights=(0.4, 0.3, 0.2, 0.1), aniso=0.15)
    blot = G.tile_fbm(1024, 502, freqs=(2, 5, 11, 23), weights=(0.45, 0.3, 0.15, 0.1))
    col *= (0.80 + 0.28 * streak[:, :, None]) * (0.88 + 0.20 * blot[:, :, None])
    band = 0.93 + 0.07 * np.sin(y * 2 * np.pi * 8.0)
    col *= band[:, :, None]
    G.write_png(OUT / "T_LandmarkExtConcrete.png", np.clip(col, 0, 1) * 255.0)
    G.write_png(OUT / "T_LandmarkExtConcreteN.png", np.clip(nor, 0, 1) * 255.0)


def gen_solar():
    s = 512
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) / s
    cols, rows = 6, 4
    gx = (x * cols) % 1.0
    gy = (y * rows) % 1.0
    cell = np.array([0.024, 0.040, 0.085], dtype=np.float32)
    gap = np.minimum(np.minimum(gx, 1 - gx), np.minimum(gy, 1 - gy))
    grid = np.clip(1.0 - gap / 0.045, 0.0, 1.0)
    # thin silver busbars within each cell
    bus = np.clip(1.0 - np.abs(((x * cols * 2.0) % 1.0) - 0.5) / 0.035, 0.0, 1.0)
    var = 0.82 + 0.30 * G.tile_fbm(s, 601, freqs=(2, 5, 11, 23), weights=(0.4, 0.3, 0.2, 0.1))
    col = cell[None, None, :] * var[:, :, None]
    col = col * (1.0 - grid[:, :, None]) + np.array([0.62, 0.66, 0.72], dtype=np.float32)[None, None, :] * grid[:, :, None]
    col = col * (1.0 - 0.55 * bus[:, :, None] * (1 - grid[:, :, None])) + np.array([0.70, 0.74, 0.80], dtype=np.float32)[None, None, :] * 0.55 * bus[:, :, None] * (1 - grid[:, :, None])
    G.write_png(OUT / "T_LandmarkExtSolar.png", np.clip(col, 0, 1) * 255.0)
    # simple raised grid normal
    hmap = 1.0 - grid * 0.8 - bus * 0.15 * (1 - grid)
    G.write_png(OUT / "T_LandmarkExtSolarN.png", G.height_to_normal(hmap, 2.2) * 255.0)


def gen_chainlink():
    s = 512
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) / s
    period = 1.0 / 16.0
    a = np.abs(((x + y) / period) % 1.0 - 0.5)
    b = np.abs(((x - y) / period) % 1.0 - 0.5)
    d = np.minimum(a, b) * period
    wire = np.clip(1.0 - d / 0.0060, 0.0, 1.0)
    # keep a slightly irregular galvanized highlight
    n = G.tile_fbm(s, 611, freqs=(4, 12, 30), weights=(0.5, 0.3, 0.2))
    col = np.zeros((s, s, 4), dtype=np.float32)
    shade = 0.62 + 0.30 * n
    col[:, :, 0] = shade * 0.92 * wire
    col[:, :, 1] = shade * 0.96 * wire
    col[:, :, 2] = shade * 1.0 * wire
    col[:, :, 3] = np.clip(wire * 1.45, 0.0, 1.0)
    write_png_rgba(OUT / "T_LandmarkExtChainlink.png", col)


def draw_arrow(img, pts, width, color):
    h, w, _ = img.shape
    for i in range(len(pts) - 1):
        x0, y0 = pts[i]
        x1, y1 = pts[i + 1]
        steps = int(max(abs(x1 - x0), abs(y1 - y0)) * 1.5) + 2
        for s in range(steps):
            t = s / max(1, steps - 1)
            cx = x0 + (x1 - x0) * t
            cy = y0 + (y1 - y0) * t
            xa, xb = max(0, int(cx - width)), min(w, int(cx + width + 1))
            ya, yb = max(0, int(cy - width)), min(h, int(cy + width + 1))
            if xb <= xa or yb <= ya:
                continue
            yy, xx = np.mgrid[ya:yb, xa:xb].astype(np.float32)
            mask = ((xx - cx) ** 2 + (yy - cy) ** 2) <= width * width
            img[ya:yb, xa:xb][mask] = color


def gen_gantry_sign():
    w, h = 1024, 384
    img = np.zeros((h, w, 3), dtype=np.float32)
    blue = np.array([0.045, 0.20, 0.48], dtype=np.float32)
    white = np.array([0.95, 0.96, 0.97], dtype=np.float32)
    img[:] = blue
    # subtle panel weathering
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    yy = y / h
    xx = x / w
    noise = 0.94 + 0.10 * np.sin(xx * 23.0 + yy * 7.0) * np.sin(yy * 17.0 + xx * 5.0)
    img *= noise[:, :, None]
    # white rounded border
    m = 12
    img[m:m + 6, m:w - m] = white
    img[h - m - 6:h - m, m:w - m] = white
    img[m:h - m, m:m + 6] = white
    img[m:h - m, w - m - 6:w - m] = white
    # fork arrow: vertical stem splitting to up-left and up-right
    cx = int(w * 0.25)
    draw_arrow(img, [(cx, int(h * 0.86)), (cx, int(h * 0.46))], 13, white)
    draw_arrow(img, [(cx, int(h * 0.46)), (cx - 72, int(h * 0.22))], 11, white)
    draw_arrow(img, [(cx, int(h * 0.46)), (cx + 72, int(h * 0.22))], 11, white)
    for ax, ay, dx, dy in [(cx, int(h * 0.46), 0, -1), (cx - 72, int(h * 0.22), -1, -1), (cx + 72, int(h * 0.22), 1, -1)]:
        tip = (ax + dx * 34, ay + dy * 30)
        draw_arrow(img, [(ax + dx * 6, ay - dy * 10 if dy > 0 else ay + 12), tip], 10, white)
        draw_arrow(img, [(ax - dx * 12 if dx != 0 else ax - 14, ay + (8 if dx != 0 else 12)), tip], 10, white)
    # route shield
    sx, sy = int(w * 0.405), int(h * 0.30)
    img[sy:sy + 88, sx:sx + 76] = white
    img[sy + 8:sy + 80, sx + 8:sx + 68] = blue
    G.draw_text(img, "9", sx + 24, sy + 18, 6, white, 1)
    # destination text
    G.draw_text(img, "AONE PASS", int(w * 0.55), int(h * 0.16), 8, white, 1)
    G.draw_text(img, "AKINA TOUGE", int(w * 0.55), int(h * 0.42), 5, white, 1)
    G.draw_text(img, "ROUTE 9  NORTH", int(w * 0.55), int(h * 0.66), 4, white, 1)
    G.write_png(OUT / "T_LandmarkExtGantrySign.png", np.clip(img, 0, 1) * 255.0)


def gen_warning_signs():
    s = 512
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) / s
    # Yellow diamond-ish warning background with black curve arrow
    img = np.zeros((s, s, 3), dtype=np.float32)
    img[:] = np.array([0.93, 0.74, 0.08], dtype=np.float32)
    dark = np.array([0.07, 0.07, 0.07], dtype=np.float32)
    # black border band near diamond inscribed circle
    r = np.maximum(np.abs(x - 0.5), np.abs(y - 0.5))
    border = (r > 0.455) & (r < 0.492)
    img[border] = dark
    draw_arrow(img, [(int(s * 0.42), int(s * 0.78)), (int(s * 0.42), int(s * 0.52))], 17, dark)
    draw_arrow(img, [(int(s * 0.42), int(s * 0.52)), (int(s * 0.50), int(s * 0.42))], 16, dark)
    draw_arrow(img, [(int(s * 0.50), int(s * 0.42)), (int(s * 0.56), int(s * 0.50))], 16, dark)
    draw_arrow(img, [(int(s * 0.56), int(s * 0.50)), (int(s * 0.56), int(s * 0.72))], 15, dark)
    G.write_png(OUT / "T_LandmarkExtSignCurve.png", np.clip(img, 0, 1) * 255.0)
    # Speed limit 40: white face with red annulus and black numerals
    img2 = np.zeros((s, s, 3), dtype=np.float32)
    img2[:] = np.array([0.94, 0.94, 0.93], dtype=np.float32)
    rr = np.sqrt((x - 0.5) ** 2 + (y - 0.5) ** 2)
    img2[(rr > 0.405) & (rr < 0.492)] = np.array([0.82, 0.09, 0.08], dtype=np.float32)
    G.draw_text(img2, "40", 136, 176, 22, np.array([0.06, 0.06, 0.06], dtype=np.float32), 1)
    G.write_png(OUT / "T_LandmarkExtSignSpeed.png", np.clip(img2, 0, 1) * 255.0)
    # Plain white sign face for the small sub-plate / arrow marks
    img3 = np.zeros((s, s, 3), dtype=np.float32)
    img3[:] = np.array([0.93, 0.93, 0.92], dtype=np.float32)
    G.write_png(OUT / "T_LandmarkExtSignWhite.png", img3 * 255.0)


def gen_wood_dark():
    diff = resize(tex("wood_planks", "diffuse"), 1024, 1024)
    nor = resize(tex("wood_planks", "nor_dx"), 1024, 1024)
    col = grade(diff, tint=(0.86, 0.66, 0.48), gain=0.94, contrast=1.08, sat=0.9)
    G.write_png(OUT / "T_LandmarkExtTimber.png", np.clip(col, 0, 1) * 255.0)
    G.write_png(OUT / "T_LandmarkExtTimberN.png", np.clip(nor, 0, 1) * 255.0)


def gen_plaster():
    diff = resize(tex("white_plaster_rough_01", "diffuse"), 1024, 1024)
    nor = resize(tex("white_plaster_rough_01", "nor_dx"), 1024, 1024)
    col = grade(diff, tint=(1.30, 1.29, 1.24), gain=1.75, contrast=0.96, sat=0.45)
    y, x = np.mgrid[0:1024, 0:1024].astype(np.float32) / 1024.0
    streak = G.tile_fbm(1024, 511, freqs=(3, 8, 20, 44), weights=(0.4, 0.3, 0.2, 0.1), aniso=0.18)
    col *= (0.88 + 0.18 * streak[:, :, None])
    G.write_png(OUT / "T_LandmarkExtPlaster.png", np.clip(col, 0, 1) * 255.0)
    G.write_png(OUT / "T_LandmarkExtPlasterN.png", np.clip(nor, 0, 1) * 255.0)


def gen_shoji():
    s = 512
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) / s
    # Warm washi paper with slight fibre variation and a soft interior glow.
    fib = G.tile_fbm(s, 521, freqs=(4, 10, 24, 56), weights=(0.35, 0.3, 0.2, 0.15), aniso=0.35)
    paper = np.array([0.86, 0.80, 0.66], dtype=np.float32)[None, None, :] * (0.82 + 0.28 * fib[:, :, None])
    glow = 0.92 + 0.16 * np.exp(-(((x - 0.5) ** 2 + (y - 0.5) ** 2) / 0.16))
    paper *= glow[:, :, None]
    wood = np.array([0.075, 0.042, 0.022], dtype=np.float32)
    # Wooden lattice: 2 columns x 4 rows of panes, thicker perimeter rails.
    vx = np.minimum(np.abs(x - 0.5), np.minimum(x, 1.0 - x))
    hy = np.minimum(np.abs(((y * 4.0) % 1.0) - 0.5) * 0.25 + 0.0, np.minimum(y, 1.0 - y))
    cols = np.minimum(np.abs(x - 0.5), np.minimum(x, 1.0 - x))
    rows = np.abs(((y * 4.0 + 0.5) % 1.0) - 0.5) / 4.0
    edge = np.minimum(np.minimum(x, 1.0 - x), np.minimum(y, 1.0 - y))
    bar = (cols < 0.018) | (rows < 0.016) | (edge < 0.032)
    img = np.where(bar[:, :, None], wood[None, None, :], paper)
    G.write_png(OUT / "T_LandmarkExtShoji.png", np.clip(img, 0, 1) * 255.0)


def gen_banner():
    w, h = 1024, 128
    img = np.zeros((h, w, 3), dtype=np.float32)
    img[:] = np.array([0.62, 0.06, 0.05], dtype=np.float32)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    img *= (0.92 + 0.08 * np.sin(xx * 0.07) * np.sin(yy * 0.11))[:, :, None]
    white = np.array([0.95, 0.95, 0.94], dtype=np.float32)
    black = np.array([0.04, 0.04, 0.045], dtype=np.float32)
    # checker strips at both ends
    for sx in (0, w - 64):
        y0, x0 = np.mgrid[0:h, 0:64]
        img[:, sx:sx + 64] = np.where((((x0 // 16) + (y0 // 16)) % 2 == 0)[:, :, None], white, black)
    G.draw_text(img, "NORDSCHLEIFE", 92, 40, 8, white, 1)
    G.write_png(OUT / "T_LandmarkExtBanner.png", np.clip(img, 0, 1) * 255.0)


def main():
    gen_red_steel()
    gen_concrete()
    gen_solar()
    gen_chainlink()
    gen_gantry_sign()
    gen_warning_signs()
    gen_wood_dark()
    gen_plaster()
    gen_shoji()
    gen_banner()
    print("EXT TEXTURES DONE")


if __name__ == "__main__":
    main()
