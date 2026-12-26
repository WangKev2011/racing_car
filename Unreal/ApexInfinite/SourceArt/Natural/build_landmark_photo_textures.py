"""Replaces the procedural chapel/landmark surface PNGs with CC0 photographic PBR
maps (Poly Haven: stone_wall_04, white_plaster_rough_01, roof_slates_02,
wood_planks, gravel_ground_01, red_sandstone_wall, roof_tiles_14,
rusty_corrugated_iron). Original files are backed up under
qa/realism-backup-original-textures/<folder>/.

Run with Blender's bundled Python.
"""
from pathlib import Path
import shutil
import numpy as np
import OpenImageIO as oiio

ROOT = Path(__file__).resolve().parent
NAT = ROOT / "Textures"
PROJECT = ROOT.parents[1]
CHAPEL = PROJECT / "SourceArt" / "Chapel"
LANDMARKS = PROJECT / "SourceArt" / "Landmarks"
BACKUP = PROJECT.parents[1] / "qa" / "realism-backup-original-textures"


def read_rgb(path):
    inp = oiio.ImageInput.open(str(path))
    if inp is None:
        raise RuntimeError(oiio.geterror())
    spec = inp.spec()
    px = inp.read_image("float")
    inp.close()
    return np.asarray(px, dtype=np.float32).reshape(spec.height, spec.width, spec.nchannels)[:, :, :3]


def read_tex(tid, mapname, res):
    return read_rgb(NAT / tid / ("%s_%s_%s.jpg" % (tid, mapname, res)))


def resize(arr, w, h):
    h0, w0 = arr.shape[:2]
    if (w0, h0) == (w, h):
        return arr
    buf = oiio.ImageBuf(oiio.ImageSpec(w0, h0, 3, "float"))
    buf.set_pixels(oiio.ROI(0, w0, 0, h0, 0, 1, 0, 3), arr.astype(np.float32))
    roi = oiio.ROI(0, w, 0, h, 0, 1, 0, 3)
    out = oiio.ImageBufAlgo.resize(buf, "", 0.0, roi).get_pixels(oiio.FLOAT)
    return np.asarray(out, dtype=np.float32).reshape(h, w, 3)


def grade(rgb, tint=(1, 1, 1), gain=1.0, contrast=1.0, sat=1.0):
    x = rgb * np.array(tint, dtype=np.float32)[None, None, :] * gain
    if contrast != 1.0:
        x = (x - 0.5) * contrast + 0.5
    if sat != 1.0:
        lum = (x * np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)).sum(axis=2, keepdims=True)
        x = lum + (x - lum) * sat
    return np.clip(x, 0.0, 1.0)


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


def backup(path: Path):
    rel = path.parent.name
    dst = BACKUP / rel / path.name
    dst.parent.mkdir(parents=True, exist_ok=True)
    if not dst.exists() and path.exists():
        shutil.copy2(path, dst)


def emit(path: Path, arr):
    backup(path)
    write_png(path, arr)
    print("wrote", path.name, arr.shape, flush=True)


def main():
    size = 1024
    # ---- Chapel ----
    stone = read_tex("stone_wall_04", "diffuse", "2k")
    stone_n = read_tex("stone_wall_04", "nor_dx", "2k")
    emit(CHAPEL / "T_ChapelStone.png", grade(resize(stone, size, size), tint=(1.04, 0.99, 0.90), gain=0.94, contrast=1.04))
    emit(CHAPEL / "T_ChapelStoneN.png", resize(stone_n, size, size))
    plaster = read_tex("white_plaster_rough_01", "diffuse", "2k")
    plaster_n = read_tex("white_plaster_rough_01", "nor_dx", "2k")
    emit(CHAPEL / "T_ChapelTrim.png", grade(resize(plaster, size, size), tint=(0.93, 0.90, 0.83), gain=0.98, contrast=1.03))
    emit(CHAPEL / "T_ChapelTrimN.png", resize(plaster_n, size, size))
    slate = read_tex("roof_slates_02", "diffuse", "2k")
    slate_n = read_tex("roof_slates_02", "nor_dx", "2k")
    emit(CHAPEL / "T_ChapelSlate.png", grade(resize(slate, size, size), tint=(0.66, 0.72, 0.80), gain=0.82, contrast=1.05))
    emit(CHAPEL / "T_ChapelSlateN.png", resize(slate_n, size, size))
    timber = read_tex("wood_planks", "diffuse", "2k")
    timber_n = read_tex("wood_planks", "nor_dx", "2k")
    emit(CHAPEL / "T_ChapelTimber.png", grade(resize(timber, size, size), tint=(0.86, 0.78, 0.68), gain=0.86, contrast=1.04))
    emit(CHAPEL / "T_ChapelTimberN.png", resize(timber_n, size, size))
    gravel = read_tex("gravel_ground_01", "diffuse", "2k")
    gravel_n = read_tex("gravel_ground_01", "nor_dx", "2k")
    emit(CHAPEL / "T_ChapelGravel.png", grade(resize(gravel, size, size), tint=(1.0, 0.98, 0.94), gain=1.0, contrast=1.02))
    emit(CHAPEL / "T_ChapelGravelN.png", resize(gravel_n, size, size))

    # ---- Landmarks ----
    # Sandstone cliffs/arches: natural rock face graded to warm red strata (no block seams).
    sand = read_tex("rock_face_03", "diffuse", "2k")
    sand_n = read_tex("rock_face_03", "nor_dx", "2k")
    emit(LANDMARKS / "T_LandmarkSandstone.png", grade(resize(sand, 1024, 1024), tint=(1.08, 0.88, 0.76), gain=1.02, contrast=1.04, sat=0.92))
    emit(LANDMARKS / "T_LandmarkSandstoneN.png", resize(sand_n, 1024, 1024))
    tiles = read_tex("roof_tiles_14", "diffuse", "2k")
    tiles_n = read_tex("roof_tiles_14", "nor_dx", "2k")
    emit(LANDMARKS / "T_LandmarkKawara.png", grade(resize(tiles, 1024, 1024), tint=(0.46, 0.51, 0.60), gain=0.78, contrast=1.08))
    emit(LANDMARKS / "T_LandmarkKawaraN.png", resize(tiles_n, 1024, 1024))
    emit(LANDMARKS / "T_LandmarkPlaster.png", grade(resize(plaster, 1024, 1024), tint=(1.0, 0.95, 0.86), gain=0.96, contrast=1.04))
    emit(LANDMARKS / "T_LandmarkPlasterN.png", resize(plaster_n, 1024, 1024))
    corr = read_tex("rusty_corrugated_iron", "diffuse", "2k")
    corr_n = read_tex("rusty_corrugated_iron", "nor_dx", "2k")
    emit(LANDMARKS / "T_LandmarkCorrugated.png", grade(resize(corr, 1024, 1024), tint=(1.02, 1.0, 0.98), gain=0.95, contrast=1.05))
    emit(LANDMARKS / "T_LandmarkCorrugatedN.png", resize(corr_n, 1024, 1024))
    # Vermilion torii paint over photo wood grain.
    wood = resize(timber, 1024, 1024)
    lum = (wood * np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)).sum(axis=2, keepdims=True)
    lum = lum / max(float(lum.mean()), 1e-4)
    paint_a = np.array([0.82, 0.20, 0.09], dtype=np.float32) * 0.72
    verm = paint_a[None, None, :] * np.clip(0.55 + 0.45 * lum, 0.0, 1.6)
    emit(LANDMARKS / "T_LandmarkVermilion.png", np.clip(verm, 0.0, 1.0))
    emit(LANDMARKS / "T_LandmarkVermilionN.png", resize(timber_n, 1024, 1024))

    # Palm trunk (photo bark) and a generated palm-leaflet gradient/vein texture for the
    # date-palm crowns built by build_landmarks.py.
    pb = read_tex("palm_bark", "diffuse", "2k")
    pb_n = read_tex("palm_bark", "nor_dx", "2k")
    emit(LANDMARKS / "T_LandmarkPalmBark.png", grade(resize(pb, 1024, 1024), tint=(0.92, 0.85, 0.76), gain=0.96, contrast=1.05))
    emit(LANDMARKS / "T_LandmarkPalmBarkN.png", resize(pb_n, 1024, 1024))
    w = h = 512
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u = xx / (w - 1.0)
    v = yy / (h - 1.0)
    n = np.sin(u * 23.0 + v * 17.0) * 0.5 + np.sin(u * 51.0 - v * 37.0 + 1.3) * 0.3 + np.sin(v * 97.0 + u * 13.0) * 0.2
    base = np.array([0.46, 0.58, 0.22], dtype=np.float32)
    tip = np.array([0.19, 0.36, 0.15], dtype=np.float32)
    grad = base[None, None, :] * (1.0 - v[:, :, None] ** 0.8) + tip[None, None, :] * (v[:, :, None] ** 0.8)
    rib = np.exp(-((u - 0.5) / 0.055) ** 2)
    veins = 0.5 + 0.5 * np.sin((v * 34.0 - np.abs(u - 0.5) * 15.0) * 2.0)
    leaf = (grad * (0.80 + 0.26 * n[:, :, None])
            + rib[:, :, None] * np.array([0.16, 0.14, 0.02], dtype=np.float32)[None, None, :]
            + veins[:, :, None] * np.array([0.035, 0.04, 0.015], dtype=np.float32)[None, None, :])
    emit(LANDMARKS / "T_LandmarkPalmLeaf.png", np.clip(leaf, 0.0, 1.0))
    print("DONE")


if __name__ == "__main__":
    main()
