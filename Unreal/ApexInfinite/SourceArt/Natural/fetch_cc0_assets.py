"""Downloads CC0 scenery assets (Poly Haven / ambientCG) into SourceArt/Natural.

Run with Blender's bundled Python (has stdlib only, no external deps):
  D:\\blender\\5.2\\python\\bin\\python.exe Unreal/ApexInfinite/SourceArt/Natural/fetch_cc0_assets.py
"""
from __future__ import annotations
import json
import os
import sys
import time
import urllib.request
import urllib.error
from pathlib import Path

ROOT = Path(__file__).resolve().parent
UA = {"User-Agent": "ApexInfinite-CC0Fetcher/1.0 (offline game art build)"}

# Poly Haven texture sets: id -> resolution
PH_TEXTURES = {
    # terrain
    "leafy_grass": "2k",
    "forest_floor": "2k",
    "brown_mud_leaves_01": "2k",
    "rock_face": "2k",
    "rock_face_03": "2k",
    "sand_02": "2k",
    "red_sand": "2k",
    "snow_02": "2k",
    "gravel_ground_01": "2k",
    # road
    "asphalt_02": "4k",
    "asphalt_04": "4k",
    "worn_asphalt": "2k",
    # landmarks / chapel / clutter
    "stone_wall_04": "2k",
    "red_sandstone_wall": "2k",
    "wood_planks": "2k",
    "corrugated_iron": "2k",
    "roof_tiles_14": "2k",
    "white_plaster_rough_01": "2k",
    "roof_slates_02": "2k",
    "japanese_cedar_bark": "2k",
    "sakura_bark": "2k",
    "bark_brown_02": "2k",
    "rusty_corrugated_iron": "2k",
}
PH_TEX_MAPS = ("Diffuse", "nor_dx", "arm", "Rough", "AO")

# Poly Haven HDRIs (4K)
PH_HDRIS = [
    "kloofendal_48d_partly_cloudy_puresky",
    "kloppenheim_06_puresky",
    "belfast_sunset_puresky",
    "kloofendal_overcast_puresky",
    "autumn_field_puresky",
    "kloofendal_38d_partly_cloudy_puresky",
]

# Poly Haven plant models used directly (gltf + textures)
PH_MODELS = {
    "fern_02": "2k",
    "shrub_02": "2k",
    "shrub_03": "2k",
    "shrub_04": "2k",
    "shrub_sorrel_01": "2k",
    "grass_medium_01": "2k",
    "grass_medium_02": "2k",
    "grass_bermuda_01": "2k",
    "flower_gazania": "2k",
    "flower_ursinia": "2k",
    "periwinkle_plant": "2k",
    "nettle_plant": "2k",
    "weed_plant_02": "2k",
    "rock_moss_set_01": "2k",
    "rock_07": "2k",
    "rock_09": "2k",
    "boulder_01": "2k",
    "wild_rooibos_bush": "2k",
    "cheiridopsis_succulent": "2k",
    "dead_tree_trunk": "2k",
    "tree_stump_01": "2k",
    "dry_branches_medium_01": "2k",
}

# Photographic leaf/branch atlases + bark from Poly Haven tree asset files
PH_TREE_MAPS = {
    "island_tree_01": ("2k", ["leaves_diff", "leaves_alpha", "leaves_nor_dx", "leaves_arm", "branches_diff", "branches_nor_dx", "branches_arm"]),
    "island_tree_02": ("2k", ["leaves_diff", "leaves_alpha", "leaves_nor_dx", "leaves_arm"]),
    "island_tree_03": ("2k", ["leaves_diff", "leaves_alpha", "leaves_nor_dx", "leaves_arm"]),
    "tree_small_02": ("2k", ["leaves_diff", "leaves_alpha", "leaves_nor_dx", "leaves_arm", "branch_diff"]),
    "jacaranda_tree": ("2k", ["leaves_diff", "leaves_alpha", "leaves_nor_dx", "leaves_arm"]),
    "fir_tree_01": ("2k", ["twig_diff", "twig_alpha", "twig_nor_dx", "twig_arm", "bark_diff", "bark_nor_dx"]),
    "pine_tree_01": ("2k", ["twig_diff", "twig_alpha", "twig_nor_dx", "twig_arm", "bark_diff", "bark_nor_dx"]),
}

# ambientCG zip downloads (CC0)
AMBIENTCG = [
    "ScatteredLeaves008_1K-JPG",
    "Ground077_1K-JPG",
    "Grass004_2K-JPG",
]


def fetch(url: str, dest: Path, retries: int = 3) -> bool:
    if dest.exists() and dest.stat().st_size > 0:
        return True
    dest.parent.mkdir(parents=True, exist_ok=True)
    for attempt in range(retries):
        try:
            req = urllib.request.Request(url, headers=UA)
            with urllib.request.urlopen(req, timeout=120) as resp:
                data = resp.read()
            tmp = dest.with_suffix(dest.suffix + ".part")
            tmp.write_bytes(data)
            tmp.replace(dest)
            return True
        except Exception as exc:  # noqa: BLE001
            print("  retry %d for %s: %s" % (attempt + 1, url, exc), flush=True)
            time.sleep(2 + attempt * 2)
    print("FAILED " + url, flush=True)
    return False


def get_json(url: str):
    req = urllib.request.Request(url, headers=UA)
    with urllib.request.urlopen(req, timeout=60) as resp:
        return json.loads(resp.read().decode("utf-8"))


def save_json(path: Path, obj):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(obj, indent=2), encoding="utf-8")


def main():
    credits = {"source": "Poly Haven (https://polyhaven.com) and ambientCG (https://ambientcg.com), all CC0 1.0 Universal", "textures": {}, "hdris": {}, "models": {}, "tree_atlases": {}, "ambientcg": []}
    only = set(sys.argv[1:])
    want = lambda key: (not only) or (key in only)

    # ---- Poly Haven textures ----
    for tid, res in PH_TEXTURES.items():
        if not want(tid):
            continue
        files = get_json("https://api.polyhaven.com/files/" + tid)
        info = get_json("https://api.polyhaven.com/info/" + tid)
        out = ROOT / "Textures" / tid
        entry = {"id": tid, "name": info.get("name"), "authors": info.get("authors", {}), "license": "CC0", "url": "https://polyhaven.com/a/" + tid, "resolution": res, "maps": {}}
        for m in PH_TEX_MAPS:
            node = files.get(m, {}).get(res, {})
            f = node.get("jpg") or node.get("png")
            if not f:
                continue
            ext = f["url"].rsplit(".", 1)[-1].lower()
            dest = out / (tid + "_" + m.lower() + "_" + res + "." + ext)
            print("tex %s %s" % (tid, m), flush=True)
            if fetch(f["url"], dest):
                entry["maps"][m] = dest.name
        save_json(out / "credit.json", entry)
        credits["textures"][tid] = entry

    # ---- Poly Haven HDRIs ----
    for hid in PH_HDRIS:
        if not want(hid):
            continue
        files = get_json("https://api.polyhaven.com/files/" + hid)
        info = get_json("https://api.polyhaven.com/info/" + hid)
        out = ROOT / "HDRI"
        res = "4k"
        node = files.get("hdri", {}).get(res, {})
        f = node.get("hdr") or node.get("exr")
        if not f:
            print("no hdri for", hid)
            continue
        ext = "hdr" if "hdr" in node else "exr"
        dest = out / (hid + "_" + res + "." + ext)
        print("hdri %s" % hid, flush=True)
        if fetch(f["url"], dest):
            entry = {"id": hid, "name": info.get("name"), "authors": info.get("authors", {}), "license": "CC0", "url": "https://polyhaven.com/a/" + hid, "resolution": res, "file": dest.name}
            save_json(out / (hid + ".credit.json"), entry)
            credits["hdris"][hid] = entry

    # ---- Poly Haven models (gltf + includes) ----
    for mid, res in PH_MODELS.items():
        if not want(mid):
            continue
        files = get_json("https://api.polyhaven.com/files/" + mid)
        info = get_json("https://api.polyhaven.com/info/" + mid)
        out = ROOT / "Vegetation" / mid
        g = files.get("gltf", {}).get(res, {}).get("gltf")
        if not g:
            print("no gltf for", mid)
            continue
        print("model %s" % mid, flush=True)
        ok = fetch(g["url"], out / Path(g["url"]).name)
        inc_entry = {}
        for rel, meta in g.get("include", {}).items():
            if not fetch(meta["url"], out / rel):
                ok = False
            inc_entry[rel] = meta["url"]
        # Alpha/opacity cutout maps are published as separate top-level maps.
        for amap in ("Alpha", "opacity"):
            node = files.get(amap, {}).get(res, {})
            af = node.get("png") or node.get("jpg")
            if af:
                ext = af["url"].rsplit(".", 1)[-1].lower()
                dest = out / "textures" / (mid + "_alpha_" + res + "." + ext)
                print("  alpha %s %s" % (mid, amap), flush=True)
                if fetch(af["url"], dest):
                    inc_entry["textures/" + dest.name] = af["url"]
        entry = {"id": mid, "name": info.get("name"), "authors": info.get("authors", {}), "license": "CC0", "url": "https://polyhaven.com/a/" + mid, "resolution": res, "gltf": Path(g["url"]).name, "include_urls": inc_entry}
        # Top-level PBR maps for the unit-variant glTF pipeline (diffuse / DX normal / ARM).
        for pmap, short in (("Diffuse", "diff"), ("nor_dx", "nor"), ("arm", "arm")):
            node = files.get(pmap, {}).get(res, {})
            pf = node.get("jpg") or node.get("png")
            if not pf:
                continue
            pext = pf["url"].rsplit(".", 1)[-1].lower()
            pdest = out / "tex" / (mid + "_" + short + "_" + res + "." + pext)
            print("  map %s %s" % (mid, short), flush=True)
            if fetch(pf["url"], pdest):
                inc_entry["tex/" + pdest.name] = pf["url"]
        save_json(out / "credit.json", entry)
        credits["models"][mid] = entry

    # ---- Poly Haven tree atlases / bark ----
    for tid, (res, maps) in PH_TREE_MAPS.items():
        if not want(tid):
            continue
        files = get_json("https://api.polyhaven.com/files/" + tid)
        info = get_json("https://api.polyhaven.com/info/" + tid)
        out = ROOT / "Atlases" / tid
        entry = {"id": tid, "name": info.get("name"), "authors": info.get("authors", {}), "license": "CC0", "url": "https://polyhaven.com/a/" + tid, "resolution": res, "maps": {}}
        for m in maps:
            node = files.get(m, {}).get(res, {})
            f = node.get("png") or node.get("jpg")
            if not f:
                print("missing map", tid, m)
                continue
            ext = f["url"].rsplit(".", 1)[-1].lower()
            dest = out / (tid + "_" + m + "_" + res + "." + ext)
            print("atlas %s %s" % (tid, m), flush=True)
            if fetch(f["url"], dest):
                entry["maps"][m] = dest.name
        save_json(out / "credit.json", entry)
        credits["tree_atlases"][tid] = entry

    # ---- ambientCG ----
    for aid in AMBIENTCG:
        if not want(aid):
            continue
        out = ROOT / "AmbientCG"
        dest = out / (aid + ".zip")
        print("ambientcg %s" % aid, flush=True)
        if fetch("https://ambientcg.com/get?file=" + aid + ".zip", dest):
            entry = {"id": aid, "license": "CC0", "url": "https://ambientcg.com/view?id=" + aid.split("_")[0]}
            credits["ambientcg"].append(entry)

    save_json(ROOT / "credits.json", credits)
    print("DONE", flush=True)


if __name__ == "__main__":
    main()
