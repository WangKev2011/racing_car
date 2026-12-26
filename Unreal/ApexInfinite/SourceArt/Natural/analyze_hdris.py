"""Analyse downloaded CC0 HDRIs: sun azimuth/elevation and tone-mapped previews."""
from pathlib import Path
import json
import math
import numpy as np
import OpenImageIO as oiio

ROOT = Path(__file__).resolve().parent
HDRI = ROOT / "HDRI"
PREVIEW = ROOT.parents[3] / "qa" / "hdri-preview"
PREVIEW.mkdir(parents=True, exist_ok=True)


def read_hdr(path):
    inp = oiio.ImageInput.open(str(path))
    if inp is None:
        raise RuntimeError(oiio.geterror())
    spec = inp.spec()
    px = inp.read_image("float")
    inp.close()
    arr = np.asarray(px, dtype=np.float32).reshape(spec.height, spec.width, spec.nchannels)
    return arr[:, :, :3]


def write_img(path, arr):
    arr = np.clip(arr, 0.0, 1.0).astype(np.float32)
    h, w, c = arr.shape
    out = oiio.ImageOutput.create(str(path))
    spec = oiio.ImageSpec(w, h, c, "uint8")
    out.open(str(path), spec)
    out.write_image(arr)
    out.close()


def tonemap(arr, exposure):
    x = np.maximum(arr * exposure, 0.0)
    y = x / (1.0 + x)
    return np.power(np.clip(y, 0.0, 1.0), 1.0 / 2.2)


results = {}
for hdr in sorted(HDRI.glob("*.hdr")):
    aid = hdr.stem.replace("_4k", "")
    arr = read_hdr(hdr)
    h, w, _ = arr.shape
    lum = arr[:, :, 0] * 0.2126 + arr[:, :, 1] * 0.7152 + arr[:, :, 2] * 0.0722
    # Sun: top 0.02% brightest pixels, weighted centroid in longitude/latitude.
    thr = np.percentile(lum, 99.98)
    ys, xs = np.where(lum >= thr)
    weights = lum[ys, xs]
    # handle wrap around u seam by shifting relative to first hot pixel
    u0 = xs[0]
    dx = ((xs - u0 + w / 2) % w) - w / 2
    us = (u0 + np.sum(dx * weights) / np.sum(weights)) / w
    vs = float(np.sum(ys * weights) / np.sum(weights)) / h
    theta = (us - 0.5) * 2.0 * math.pi
    elev = (0.5 - vs) * math.pi
    # also brightest single pixel
    iy, ix = np.unravel_index(np.argmax(lum), lum.shape)
    u_b = ix / w
    v_b = iy / h
    # zenith / horizon averages
    zen = arr[: int(h * 0.18), :, :].reshape(-1, 3).mean(axis=0)
    hor = arr[int(h * 0.42): int(h * 0.52), :, :].reshape(-1, 3).mean(axis=0)
    total = arr.reshape(-1, 3).mean(axis=0)
    results[aid] = {
        "sun_u": round(float(us), 4), "sun_v": round(float(vs), 4),
        "sun_az_deg": round(math.degrees(theta), 1), "sun_el_deg": round(math.degrees(elev), 1),
        "bright_u": round(float(u_b), 4), "bright_v": round(float(v_b), 4),
        "bright_az_deg": round((u_b - 0.5) * 360.0, 1), "bright_el_deg": round((0.5 - v_b) * 180.0, 1),
        "zenith_rgb": [round(float(v), 3) for v in zen],
        "horizon_rgb": [round(float(v), 3) for v in hor],
        "mean_rgb": [round(float(v), 3) for v in total],
        "max_lum": round(float(lum.max()), 1),
    }
    print(aid, results[aid], flush=True)
    # preview 1024x512
    small = arr[:: max(1, h // 512), :: max(1, w // 1024), :]
    expo = 1.0 / max(float(np.median(lum[lum > 0])), 1e-4) * 0.35
    write_img(PREVIEW / (aid + ".jpg"), tonemap(small, expo))
    # preview at lower exposure to see sun position
    write_img(PREVIEW / (aid + "_low.jpg"), tonemap(small, expo * 0.12))

(ROOT / "hdri_analysis.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
print("DONE")
