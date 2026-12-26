"""Create single-variant, origin-centred glTF files from the multi-variant Poly Haven
plant/rock packs so Unreal imports one clean static mesh per species."""
from pathlib import Path
import json

ROOT = Path(__file__).resolve().parent / "Vegetation"

# model id -> preferred node name token
PICK = {
    "fern_02": "fern_02_a",
    "shrub_02": "shrub_02_b",
    "shrub_03": "shrub_03_b",
    "shrub_04": "shrub_04",
    "shrub_sorrel_01": "shrub_sorrel_01_a",
    "grass_medium_01": "grass_medium_01_mid_b_LOD0",
    "grass_medium_02": "grass_medium_02_b",
    "grass_bermuda_01": "grass_bermuda_01_medium_a",
    "flower_gazania": "flower_gazania_a_LOD0",
    "flower_ursinia": "flower_ursinia_b_LOD0",
    "periwinkle_plant": "periwinkle_plant_03_LOD0",
    "nettle_plant": "nettle_plant_medium_a_LOD0",
    "weed_plant_02": "weed_plant_02_a_LOD0",
    "rock_moss_set_01": "rock_moss_set_01_rock01",
    "rock_07": "rock_07",
    "rock_09": "rock_09_LOD0",
    "boulder_01": "boulder_01",
    "wild_rooibos_bush": "wild_rooibos_bush_a",
    "cheiridopsis_succulent": "cheiridopsis_succulent_a_LOD0",
    "dead_tree_trunk": "dead_tree_trunk",
    "tree_stump_01": "tree_stump_01",
    "dry_branches_medium_01": "dry_branches_medium_01_a",
}


def main():
    result = {}
    for mid, pref in PICK.items():
        d = ROOT / mid
        gltf = next(d.glob("*.gltf"))
        j = json.loads(gltf.read_text(encoding="utf-8"))
        nodes = j.get("nodes", [])
        idx = None
        for i, n in enumerate(nodes):
            if n.get("name") == pref and "mesh" in n:
                idx = i
                break
        if idx is None:
            for i, n in enumerate(nodes):
                if "mesh" in n and (n.get("name", "").startswith(pref) or pref in n.get("name", "")):
                    idx = i
                    break
        if idx is None:
            for i, n in enumerate(nodes):
                if "mesh" in n:
                    idx = i
                    break
        if idx is None:
            print("SKIP no mesh node", mid)
            continue
        node = dict(nodes[idx])
        for k in ("translation", "rotation", "scale"):
            node.pop(k, None)
        j["nodes"] = [node]
        j["scenes"] = [{"name": "Scene", "nodes": [0]}]
        if "scene" in j:
            j["scene"] = 0
        out = d / (mid + "_unit.gltf")
        out.write_text(json.dumps(j), encoding="utf-8")
        result[mid] = {"gltf": out.name, "node": node.get("name"), "mesh_index": node.get("mesh")}
        print("pruned", mid, "->", node.get("name"), "mesh", node.get("mesh"))
    (ROOT.parent / "pruned_models.json").write_text(json.dumps(result, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
