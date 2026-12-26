"""Derive opaque grass-blade and neutral flower-petal textures for the library
WildflowerVerge grass/blossom meshes from the project's existing CC0 Poly Haven
foliage maps (grass_medium_01, flower_gazania).

Run:
  D:\\blender\\5.2\\python\\bin\\python.exe Unreal/ApexInfinite/SourceArt/ExternalIntegrated/generate_library_veg_textures.py
"""
from pathlib import Path
import numpy as np
import OpenImageIO as oiio

HERE = Path(__file__).resolve().parent
NAT = HERE.parent / "Natural"
VEG = NAT / "Vegetation"
OUT = NAT / "CardAtlases"   # imported automatically as /Game/World/Natural/Textures/T_Nat_*


def read(path):
    inp = oiio.ImageInput.open(str(path))
    spec = inp.spec()
    px = inp.read_image("float")
    inp.close()
    return np.asarray(px, dtype=np.float32).reshape(spec.height, spec.width, spec.nchannels)[:, :, :3]


def resize(arr, w, h):
    h0, w0 = arr.shape[:2]
    c = arr.shape[2]
    buf = oiio.ImageBuf(oiio.ImageSpec(w0, h0, c, "float"))
    buf.set_pixels(oiio.ROI(0, w0, 0, h0, 0, 1, 0, c), arr.astype(np.float32))
    roi = oiio.ROI(0, w, 0, h, 0, 1, 0, c)
    out = np.asarray(oiio.ImageBufAlgo.resize(buf, "", 0.0, roi).get_pixels(oiio.FLOAT), dtype=np.float32).reshape(h, w, c)
    return out


def write_png(path, arr):
    arr = np.clip(arr, 0.0, 1.0).astype(np.float32)
    h, w, c = arr.shape
    spec = oiio.ImageSpec(w, h, c, "uint8")
    spec.attribute("png:compressionLevel", 6)
    out = oiio.ImageOutput.create(str(path))
    out.open(str(path), spec)
    out.write_image(arr)
    out.close()
    print("VEGTEX", path.name, f"{w}x{h}", flush=True)


def fill_holes(rgb, mask, iters=60, fill=(0.22, 0.30, 0.10)):
    """Bleed bright foreground colours into the transparent/dark background so the
    derived texture can be sampled by opaque blade geometry without black gaps."""
    out = rgb.copy()
    known = mask.astype(np.float32)
    if known.sum() < 10:
        out[:] = fill
        return out
    mean_fill = out[mask].mean(axis=0)
    out[~mask] = mean_fill
    for _ in range(iters):
        if known.min() >= 0.999:
            break
        acc = np.zeros_like(out)
        wsum = np.zeros_like(known)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dx == 0 and dy == 0:
                    continue
                k = np.roll(np.roll(known, dy, 0), dx, 1)
                v = np.roll(np.roll(out, dy, 0), dx, 1)
                acc += v * k[:, :, None]
                wsum += k
        upd = (known < 0.5) & (wsum > 0.5)
        if not np.any(upd):
            break
        out[upd] = acc[upd] / wsum[upd, None]
        known[upd] = 1.0
    return out


def gen_grass_blade():
    diff = read(VEG / "grass_medium_01" / "tex" / "grass_medium_01_diff_2k.jpg")
    nor = read(VEG / "grass_medium_01" / "tex" / "grass_medium_01_nor_2k.jpg")
    H, W, _ = diff.shape
    # Large smooth unwrapped grass-blade surfaces in the upper-left of the atlas.
    x0, x1 = int(W * 0.02), int(W * 0.60)
    y0, y1 = int(H * 0.03), int(H * 0.76)
    crop = diff[y0:y1, x0:x1]
    cropn = nor[y0:y1, x0:x1]
    lum = crop.mean(axis=2)
    mask = lum > 0.065
    filled = fill_holes(crop, mask, 70)
    # Brighten to sunlit meadow green: the raw photogrammetry atlas is scanned dark.
    filled = np.clip(filled * np.array([2.05, 2.25, 1.65], dtype=np.float32) + np.array([0.015, 0.02, 0.008], dtype=np.float32), 0.0, 1.5)
    out = resize(filled, 256, 512)
    # Gentle normal from luminance detail (avoids arbitrary photogrammetry-atlas tangents).
    lum = (0.2126 * filled[:, :, 0] + 0.7152 * filled[:, :, 1] + 0.0722 * filled[:, :, 2])
    lum = resize(lum[:, :, None], 256, 512)[:, :, 0]
    dx = (np.roll(lum, -1, axis=1) - np.roll(lum, 1, axis=1)) * 0.5
    dy = (np.roll(lum, -1, axis=0) - np.roll(lum, 1, axis=0)) * 0.5
    nx, ny, nz = -dx * 1.1, dy * 1.1, np.ones_like(dx)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    outn = np.stack([nx / ln * 0.5 + 0.5, ny / ln * 0.5 + 0.5, nz / ln * 0.5 + 0.5], axis=-1)
    write_png(OUT / "T_Nat_GrassBlade.png", out)
    write_png(OUT / "T_Nat_GrassBladeN.png", outn)


def gen_petal():
    diff = read(VEG / "flower_gazania" / "tex" / "flower_gazania_diff_2k.jpg")
    H, W, _ = diff.shape
    # Outer petal ring of the large gazania flower head (bottom-left of atlas).
    x0, x1 = int(W * 0.02), int(W * 0.34)
    y0, y1 = int(H * 0.67), int(H * 0.87)
    crop = diff[y0:y1, x0:x1]
    lum = 0.2126 * crop[:, :, 0] + 0.7152 * crop[:, :, 1] + 0.0722 * crop[:, :, 2]
    lo, hi = np.percentile(lum, 4), np.percentile(lum, 96)
    v = np.clip((lum - lo) / max(1e-4, hi - lo), 0.0, 1.0)
    # Neutral cream petal with real photographic veins; per-instance tint adds hue.
    deep = np.array([0.52, 0.47, 0.38], dtype=np.float32)
    pale = np.array([1.02, 1.00, 0.94], dtype=np.float32)
    col = deep[None, None, :] + (pale - deep)[None, None, :] * v[:, :, None]
    out = resize(col, 256, 256)
    write_png(OUT / "T_Nat_Petal.png", out)
    # normal from luminance detail
    dx = (np.roll(v, -1, axis=1) - np.roll(v, 1, axis=1)) * 0.5
    dy = (np.roll(v, -1, axis=0) - np.roll(v, 1, axis=0)) * 0.5
    nx, ny, nz = -dx * 2.4, dy * 2.4, np.ones_like(dx)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    nrm = np.stack([nx / ln * 0.5 + 0.5, ny / ln * 0.5 + 0.5, nz / ln * 0.5 + 0.5], axis=-1)
    write_png(OUT / "T_Nat_PetalN.png", resize(nrm, 256, 256))


def main():
    gen_grass_blade()
    gen_petal()
    print("LIBRARY VEG TEXTURES DONE")


if __name__ == "__main__":
    main()
