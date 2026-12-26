"""Compose original photographic leaf-card atlases (RGBA PNG) from CC0 leaf/twig
textures (Poly Haven island_tree_01/02, jacaranda_tree, fir_tree_01, pine_tree_01).

Run with Blender's bundled Python:
  D:\\blender\\5.2\\python\\bin\\python.exe Unreal/ApexInfinite/SourceArt/Natural/build_atlases.py
"""
from pathlib import Path
import math
import random
import numpy as np
import OpenImageIO as oiio

ROOT = Path(__file__).resolve().parent
ATLAS_SRC = ROOT / "Atlases"
OUT = ROOT / "CardAtlases"
OUT.mkdir(parents=True, exist_ok=True)


def read_rgb(path):
    inp = oiio.ImageInput.open(str(path))
    if inp is None:
        raise RuntimeError(oiio.geterror())
    spec = inp.spec()
    px = inp.read_image("float")
    inp.close()
    arr = np.asarray(px, dtype=np.float32).reshape(spec.height, spec.width, spec.nchannels)[:, :, :3]
    return arr


def read_gray(path):
    inp = oiio.ImageInput.open(str(path))
    if inp is None:
        raise RuntimeError(oiio.geterror())
    spec = inp.spec()
    px = inp.read_image("float")
    inp.close()
    arr = np.asarray(px, dtype=np.float32).reshape(spec.height, spec.width, spec.nchannels)[:, :, 0]
    return arr


def write_png(path, arr):
    arr = np.clip(arr, 0.0, 1.0).astype(np.float32)
    h, w, c = arr.shape
    spec = oiio.ImageSpec(w, h, c, "uint8")
    spec.attribute("png:compressionLevel", 6)
    out = oiio.ImageOutput.create(str(path))
    if not out.open(str(path), spec):
        raise RuntimeError(out.geterror())
    out.write_image(arr)
    out.close()


def resize(arr, w, h):
    h0, w0 = arr.shape[:2]
    if (w0, h0) == (w, h):
        return arr.astype(np.float32)
    c = 1 if arr.ndim == 2 else arr.shape[2]
    a = arr if arr.ndim == 3 else arr[:, :, None]
    buf = oiio.ImageBuf(oiio.ImageSpec(w0, h0, c, "float"))
    buf.set_pixels(oiio.ROI(0, w0, 0, h0, 0, 1, 0, c), a.astype(np.float32))
    roi = oiio.ROI(0, w, 0, h, 0, 1, 0, c)
    resized = oiio.ImageBufAlgo.resize(buf, "", 0.0, roi)
    out = resized.get_pixels(oiio.FLOAT)
    out = np.asarray(out, dtype=np.float32).reshape(h, w, c)
    return out[:, :, 0] if arr.ndim == 2 else out


def components(mask, min_frac=0.002):
    """Connected component bounding boxes on a downscaled binary mask."""
    small = resize(mask.astype(np.float32), 256, 256) > 0.35
    h, w = small.shape
    seen = np.zeros_like(small, dtype=bool)
    boxes = []
    for y in range(h):
        for x in range(w):
            if not small[y, x] or seen[y, x]:
                continue
            stack = [(y, x)]
            seen[y, x] = True
            x0 = x1 = x
            y0 = y1 = y
            area = 0
            while stack:
                cy, cx = stack.pop()
                area += 1
                x0 = min(x0, cx); x1 = max(x1, cx)
                y0 = min(y0, cy); y1 = max(y1, cy)
                for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    ny, nx = cy + dy, cx + dx
                    if 0 <= ny < h and 0 <= nx < w and small[ny, nx] and not seen[ny, nx]:
                        seen[ny, nx] = True
                        stack.append((ny, nx))
            if area >= min_frac * 256 * 256:
                boxes.append((x0 / w, y0 / h, (x1 + 1) / w, (y1 + 1) / h))
    return boxes


def extract_sprites(diff, alpha, min_frac=0.002, alpha_thresh=0.5):
    sprites = []
    H, W = alpha.shape
    for (u0, v0, u1, v1) in components(alpha, min_frac):
        x0 = max(0, int(u0 * W) - 4); x1 = min(W, int(u1 * W) + 5)
        y0 = max(0, int(v0 * H) - 4); y1 = min(H, int(v1 * H) + 5)
        rgb = diff[y0:y1, x0:x1].copy()
        a = np.clip((alpha[y0:y1, x0:x1] - 0.2) / 0.5, 0.0, 1.0)
        # fill transparent surroundings with nearest average color so mipmaps don't bleed black
        if a.max() > 0.01:
            mean = rgb[a > 0.5].mean(axis=0) if np.any(a > 0.5) else rgb.mean(axis=0)
            rgb = rgb * a[:, :, None] + mean[None, None, :] * (1.0 - a[:, :, None])
        sprites.append({"rgb": rgb, "a": a, "aspect": (x1 - x0) / max(1, (y1 - y0))})
    return sprites


def blit(dst_rgb, dst_a, sprite, cx, cy, height_px, angle_deg, flip=False, tint=(1, 1, 1), alpha_mul=1.0):
    """Draw sprite centered at (cx, cy), scaled to height_px, rotated by angle (deg)."""
    H, W = dst_a.shape
    sh, sw = sprite["a"].shape
    scale = height_px / float(sh)
    out_w = sw * scale
    out_h = sh * scale
    rad = math.radians(angle_deg)
    ca, sa = math.cos(rad), math.sin(rad)
    # bounding box in destination
    ext = abs(ca) * out_w * 0.5 + abs(sa) * out_h * 0.5 + 2
    exty = abs(sa) * out_w * 0.5 + abs(ca) * out_h * 0.5 + 2
    x0 = max(0, int(cx - ext)); x1 = min(W, int(cx + ext) + 1)
    y0 = max(0, int(cy - exty)); y1 = min(H, int(cy + exty) + 1)
    if x1 <= x0 or y1 <= y0:
        return
    ys, xs = np.mgrid[y0:y1, x0:x1].astype(np.float32)
    dx = xs - cx; dy = ys - cy
    # inverse rotate into sprite local coords (local +y down)
    lx = dx * ca + dy * sa
    ly = -dx * sa + dy * ca
    sx = (lx / scale) + sw * 0.5
    sy = (ly / scale) + sh * 0.5
    if flip:
        sx = sw - sx
    valid = (sx >= 0) & (sx <= sw - 1) & (sy >= 0) & (sy <= sh - 1)
    if not np.any(valid):
        return
    sx_c = np.clip(sx, 0, sw - 1); sy_c = np.clip(sy, 0, sh - 1)
    ix = sx_c.astype(np.int32); iy = sy_c.astype(np.int32)
    fx = (sx_c - ix)[:, :, None]; fy = (sy_c - iy)[:, :, None]
    src = sprite["rgb"]; sa_map = sprite["a"]
    def samp(arr):
        if arr.ndim == 2:
            v = (arr[iy, ix] * (1 - fx[:, :, 0]) * (1 - fy[:, :, 0]) + arr[iy, np.minimum(ix + 1, sw - 1)] * fx[:, :, 0] * (1 - fy[:, :, 0])
                 + arr[np.minimum(iy + 1, sh - 1), ix] * (1 - fx[:, :, 0]) * fy[:, :, 0] + arr[np.minimum(iy + 1, sh - 1), np.minimum(ix + 1, sw - 1)] * fx[:, :, 0] * fy[:, :, 0])
            return v
        x1i = np.minimum(ix + 1, sw - 1); y1i = np.minimum(iy + 1, sh - 1)
        return (arr[iy, ix] * (1 - fx) * (1 - fy) + arr[iy, x1i] * fx * (1 - fy)
                + arr[y1i, ix] * (1 - fx) * fy + arr[y1i, x1i] * fx * fy)
    col = samp(src) * np.array(tint, dtype=np.float32)[None, None, :]
    al = samp(sa_map) * alpha_mul * valid.astype(np.float32)
    dst = dst_rgb[y0:y1, x0:x1]
    da = dst_a[y0:y1, x0:x1]
    # straight alpha "over"
    out_a = al + da * (1 - al)
    safe = np.maximum(out_a, 1e-4)
    dst[:] = (col * al[:, :, None] + dst * (da * (1 - al))[:, :, None]) / safe[:, :, None]
    da[:] = out_a


def draw_stroke(dst_rgb, dst_a, pts, width0, width1, color=(0.28, 0.21, 0.14), alpha=1.0):
    H, W = dst_a.shape
    n = len(pts) - 1
    for i in range(n):
        x0, y0 = pts[i]; x1, y1 = pts[i + 1]
        w0 = width0 + (width1 - width0) * i / max(1, n)
        w1 = width0 + (width1 - width0) * (i + 1) / max(1, n)
        steps = int(max(abs(x1 - x0), abs(y1 - y0)) * 1.5) + 2
        for s in range(steps):
            t = s / max(1, steps - 1)
            x = x0 + (x1 - x0) * t; y = y0 + (y1 - y0) * t
            w = (w0 + (w1 - w0) * t) * 0.5 + 0.6
            xa = max(0, int(x - w)); xb = min(W, int(x + w) + 1)
            ya = max(0, int(y - w)); yb = min(H, int(y + w) + 1)
            if xb <= xa or yb <= ya:
                continue
            yy, xx = np.mgrid[ya:yb, xa:xb].astype(np.float32)
            d = np.sqrt((xx - x) ** 2 + (yy - y) ** 2)
            a = np.clip((w - d) / 1.2, 0, 1) * alpha
            dst = dst_rgb[ya:yb, xa:xb]
            da = dst_a[ya:yb, xa:xb]
            col = np.array(color, dtype=np.float32)[None, None, :]
            out_a = a + da * (1 - a)
            safe = np.maximum(out_a, 1e-4)
            dst[:] = (col * a[:, :, None] + dst * (da * (1 - a))[:, :, None]) / safe[:, :, None]
            da[:] = out_a


def compose_leaf_cluster(sprites, seed, n_leaves=38, size=1024, leaf_h=(150, 250), twig_color=(0.30, 0.22, 0.14), under_leaves=16):
    rng = random.Random(seed)
    rgb = np.zeros((size, size, 3), dtype=np.float32) + np.array(twig_color, dtype=np.float32)
    a = np.zeros((size, size), dtype=np.float32)
    # several curved twigs radiating from lower center
    twigs = []
    for k in range(6):
        ang = math.radians(-160 + k * 28 + rng.uniform(-8, 8))
        length = rng.uniform(0.72, 0.97) * size
        x, y = size * (0.5 + rng.uniform(-0.05, 0.05)), size * 0.97
        pts = [(x, y)]
        for s in range(1, 9):
            ang += rng.uniform(-0.22, 0.22)
            x += math.cos(ang) * length / 8.0
            y += math.sin(ang) * length / 8.0
            pts.append((max(20.0, min(size - 20.0, x)), max(20.0, min(size - 20.0, y))))
        twigs.append(pts)
        draw_stroke(rgb, a, pts, 10.0, 2.0, twig_color, 1.0)
    # leaves along twigs, drawn back-to-front
    placed = []
    for pts in twigs:
        n = max(3, n_leaves // len(twigs))
        for i in range(n):
            t = (i + rng.uniform(0.1, 0.9)) / n
            idx = min(len(pts) - 1, int(t * (len(pts) - 1)))
            px, py = pts[idx]
            nx, ny = pts[min(len(pts) - 1, idx + 1)]
            dir_deg = math.degrees(math.atan2(ny - py, nx - px))
            # sprite leaf points up (tip at top); align leaf axis to twig direction + spread
            for side in (-1, 1):
                if rng.random() < 0.12:
                    continue
                sp = rng.choice(sprites)
                hpx = rng.uniform(*leaf_h) * (1.0 - 0.25 * t)
                ang = dir_deg - 90 + side * rng.uniform(25, 70) + rng.uniform(-12, 12)
                cx = px + rng.uniform(-16, 16) + math.cos(math.radians(ang + 90)) * hpx * 0.32
                cy = py + rng.uniform(-16, 16) + math.sin(math.radians(ang + 90)) * hpx * 0.32
                placed.append((sp, cx, cy, hpx, ang, rng.random() < 0.5, rng.uniform(0.82, 1.12)))
    rng.shuffle(placed)
    # Darker inner/under-storey leaves first for canopy depth before twigs & sunlit leaves.
    for i in range(under_leaves):
        sp = rng.choice(sprites)
        ang_u = rng.uniform(-2.4, -0.7)
        t = rng.uniform(0.15, 0.8)
        cx = size * (0.5 + math.cos(ang_u) * 0.32 * t + rng.uniform(-0.06, 0.06))
        cy = size * (0.96 + math.sin(ang_u) * 0.60 * t + rng.uniform(-0.06, 0.06))
        blit(rgb, a, sp, cx, cy, rng.uniform(*leaf_h) * 0.9, rng.uniform(-60, 60), flip=rng.random() < 0.5, tint=(0.58, 0.64, 0.54))
    # draw base twigs again lightly on top of back leaves
    for pts in twigs:
        draw_stroke(rgb, a, pts, 6.0, 1.2, twig_color, 0.85)
    for (sp, cx, cy, hpx, ang, flip, bright) in placed:
        tint = (bright * rng.uniform(0.94, 1.06), bright, bright * rng.uniform(0.9, 1.05))
        blit(rgb, a, sp, cx, cy, hpx, ang, flip=flip, tint=tint)
    # premultiply-safe rgb fill where alpha is low
    return np.dstack([np.clip(rgb, 0, 1.5), np.clip(a, 0, 1)])


def compose_bough(sprites, seed, n_twigs=13, size=1024, twig_len=(220, 340), spread=115, tint_strength=0.12, under_twigs=8):
    rng = random.Random(seed)
    rgb = np.zeros((size, size, 3), dtype=np.float32) + np.array([0.22, 0.26, 0.14], dtype=np.float32)
    a = np.zeros((size, size), dtype=np.float32)
    base = (size * 0.5, size * 0.97)
    tip = (size * 0.5 + rng.uniform(-25, 25), size * 0.05)
    stem = [base]
    for s in range(1, 8):
        t = s / 7.0
        stem.append((base[0] + (tip[0] - base[0]) * t + math.sin(t * 9 + seed) * 12, base[1] + (tip[1] - base[1]) * t))
    draw_stroke(rgb, a, stem, 10, 3, (0.26, 0.20, 0.13), 1.0)
    items = []
    for i in range(n_twigs):
        t = (i + 0.5) / n_twigs
        idx = min(len(stem) - 2, int(t * (len(stem) - 1)))
        px, py = stem[idx]
        side = -1 if i % 2 == 0 else 1
        # angle from vertical (up is -90deg in image coords)
        if i == 0 or i == n_twigs - 1:
            ang = -90 + rng.uniform(-8, 8)
        else:
            ang = -90 + side * rng.uniform(spread * 0.45, spread) * (0.75 + 0.35 * (1 - t))
        length = rng.uniform(*twig_len) * (0.55 + 0.55 * math.sin(math.pi * min(1.0, t * 1.05 + 0.12)))
        sp = rng.choice(sprites)
        cx = px + math.cos(math.radians(ang)) * length * 0.46
        cy = py + math.sin(math.radians(ang)) * length * 0.46
        bright = rng.uniform(0.86, 1.12)
        tint = (bright * (1 - tint_strength + rng.uniform(0, 2 * tint_strength)), bright, bright * (1 - tint_strength + rng.uniform(0, 2 * tint_strength)))
        items.append((sp, cx, cy, length, ang + 90.0, rng.random() < 0.5, tint))
    rng.shuffle(items)
    # Darker inner twigs first to thicken the bough silhouette.
    for i in range(under_twigs):
        t = rng.uniform(0.05, 0.9)
        idx = min(len(stem) - 2, int(t * (len(stem) - 1)))
        px, py = stem[idx]
        ang = -90 + rng.uniform(-80, 80)
        length = rng.uniform(150, 250)
        sp = rng.choice(sprites)
        cx = px + math.cos(math.radians(ang)) * length * 0.42
        cy = py + math.sin(math.radians(ang)) * length * 0.42
        blit(rgb, a, sp, cx, cy, length, ang + 90.0, flip=rng.random() < 0.5, tint=(0.58, 0.68, 0.56))
    for (sp, cx, cy, hpx, ang, flip, tint) in items:
        blit(rgb, a, sp, cx, cy, hpx, ang, flip=flip, tint=tint)
    # re-draw upper stem over the twig bases
    draw_stroke(rgb, a, stem, 7, 2, (0.25, 0.19, 0.12), 0.9)
    return np.dstack([np.clip(rgb, 0, 1.5), np.clip(a, 0, 1)])


def compose_frond(sprites, size=1024):
    """Single large pinnate frond filling the card (used for jacaranda blossom trees)."""
    rgb = np.zeros((size, size, 3), dtype=np.float32) + np.array([0.25, 0.3, 0.15], dtype=np.float32)
    a = np.zeros((size, size), dtype=np.float32)
    # pick widest sprite (biggest horizontal compound leaf)
    sp = max(sprites, key=lambda s: s["aspect"])
    blit(rgb, a, sp, size * 0.5, size * 0.5, size * 0.94, 0.0, flip=False)
    return np.dstack([np.clip(rgb, 0, 1.5), np.clip(a, 0, 1)])


def green_sprites(sprites, min_green=0.95):
    keep = []
    for s in sprites:
        m = s["a"] > 0.5
        if not np.any(m):
            continue
        rgb = s["rgb"][m].mean(axis=0)
        if rgb[1] >= rgb[0] * min_green and rgb[1] >= rgb[2] * 1.0:
            keep.append(s)
    return keep


def main():
    # ---- Broadleaf leaf clusters from island_tree_01 / island_tree_02 ----
    for name, tree, seed in (("T_Nat_Broadleaf_A", "island_tree_01", 1101), ("T_Nat_Broadleaf_B", "island_tree_02", 1202)):
        d = read_rgb(ATLAS_SRC / tree / (tree + "_leaves_diff_2k.jpg"))
        al = read_gray(ATLAS_SRC / tree / (tree + "_leaves_alpha_2k.jpg"))
        sprites = extract_sprites(d, al, min_frac=0.0015)
        print(name, "sprites", len(sprites), [round(s["aspect"], 2) for s in sprites])
        out = compose_leaf_cluster(sprites, seed, n_leaves=64 if name.endswith("A") else 58, size=1024, leaf_h=(140, 245), under_leaves=18)
        write_png(OUT / (name + ".png"), out)
    # ---- Blossom frond (jacaranda_tree) ----
    d = read_rgb(ATLAS_SRC / "jacaranda_tree" / "jacaranda_tree_leaves_diff_2k.jpg")
    al = read_gray(ATLAS_SRC / "jacaranda_tree" / "jacaranda_tree_leaves_alpha_2k.jpg")
    sprites = extract_sprites(d, al, min_frac=0.004)
    print("blossom sprites", len(sprites), [round(s["aspect"], 2) for s in sprites])
    write_png(OUT / "T_Nat_Blossom_A.png", compose_frond(sprites))
    # ---- Conifer A (fir) ----
    d = read_rgb(ATLAS_SRC / "fir_tree_01" / "fir_tree_01_twig_diff_2k.jpg")
    al = read_gray(ATLAS_SRC / "fir_tree_01" / "fir_tree_01_twig_alpha_2k.jpg")
    sprites = extract_sprites(d, al, min_frac=0.0007)
    # drop bark strip sprites (very tall/narrow aspect)
    sprites = [s for s in sprites if 0.25 < s["aspect"] < 2.4]
    fir_sprites = green_sprites([s for s in sprites if 0.5 < s["aspect"] < 1.3], 0.96)
    print("fir twig sprites", len(sprites), "green", len(fir_sprites), [round(s["aspect"], 2) for s in fir_sprites])
    write_png(OUT / "T_Nat_Conifer_A.png", compose_bough(fir_sprites, 2101, n_twigs=21, twig_len=(200, 335), spread=122, under_twigs=10))
    # ---- Conifer B (pine) ----
    d = read_rgb(ATLAS_SRC / "pine_tree_01" / "pine_tree_01_twig_diff_2k.jpg")
    al = read_gray(ATLAS_SRC / "pine_tree_01" / "pine_tree_01_twig_alpha_2k.jpg")
    sprites = extract_sprites(d, al, min_frac=0.0008)
    sprites = [s for s in sprites if 0.2 < s["aspect"] < 2.6]
    pine_sprites = green_sprites(sprites, 0.98)
    print("pine twig sprites", len(sprites), "green", len(pine_sprites), [round(s["aspect"], 2) for s in pine_sprites])
    # The pine atlas is too fragmented for clean card sprites; use the clean fir
    # twig sprites in a denser, narrower cedar/pine arrangement instead.
    write_png(OUT / "T_Nat_Conifer_B.png", compose_bough(fir_sprites, 2202, n_twigs=22, twig_len=(175, 300), spread=96, tint_strength=0.16, under_twigs=10))
    # ---- Autumn maple leaf cluster (recoloured island_tree_02 leaves) ----
    rng = random.Random(1303)
    d = read_rgb(ATLAS_SRC / "island_tree_02" / "island_tree_02_leaves_diff_2k.jpg")
    al = read_gray(ATLAS_SRC / "island_tree_02" / "island_tree_02_leaves_alpha_2k.jpg")
    maple_sprites = []
    for s in extract_sprites(d, al, min_frac=0.0015):
        rgb = s["rgb"].copy()
        r, g, b = rgb[:, :, 0], rgb[:, :, 1], rgb[:, :, 2]
        lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
        leaf = np.clip((g - r * 0.92) * 4.0, 0.0, 1.0) * np.clip((g - b * 1.05) * 4.0, 0.0, 1.0)
        t = np.clip((lum - 0.04) / 0.30, 0.0, 1.0)[:, :, None]
        deep = np.array([0.36, 0.042, 0.018], dtype=np.float32)
        mid = np.array([0.78, 0.19, 0.032], dtype=np.float32)
        gold = np.array([1.02, 0.53, 0.10], dtype=np.float32)
        ramp = np.where(t < 0.5, deep[None, None, :] + (mid - deep)[None, None, :] * (t / 0.5),
                        mid[None, None, :] + (gold - mid)[None, None, :] * ((t - 0.5) / 0.5))
        newrgb = rgb * (1.0 - leaf[:, :, None]) + ramp * leaf[:, :, None]
        newrgb[:, :, 0] = np.clip(newrgb[:, :, 0] * 1.06, 0.0, 1.6)
        maple_sprites.append({"rgb": newrgb, "a": s["a"], "aspect": s["aspect"]})
    print("maple sprites", len(maple_sprites))
    write_png(OUT / "T_Nat_Maple_A.png",
              compose_leaf_cluster(maple_sprites, 1303, n_leaves=60, size=1024, leaf_h=(135, 240),
                                   twig_color=(0.24, 0.11, 0.06), under_leaves=14))
    print("DONE")


if __name__ == "__main__":
    main()
