"""Build one of the two supplied cars and verify the staged GLB before publishing.

blender -b --disable-autoexec --python-exit-code 1 -P convert_vehicle.py -- --kind divo --check
blender -b --disable-autoexec --python-exit-code 1 -P convert_vehicle.py -- --kind legacy

--check compares the rebuild against the published files without replacing them.
The per-car scripts open the original .blend themselves.
"""
import argparse
from importlib import import_module
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

PIPELINE = Path(__file__).resolve().parent
sys.path.insert(0, str(PIPELINE))
from inspect_glb_bounds import inspect


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--kind", choices=("divo", "legacy"), required=True)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--meta", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    builder = import_module("build_" + args.kind)
    glb = (args.out or builder.OUTPUT_GLB).resolve()
    meta = (args.meta or builder.METADATA_JSON).resolve()
    if glb.suffix.lower() != ".glb" or meta.suffix.lower() != ".json":
        parser.error("Supply a .glb asset and a .json metadata path")
    if not args.check:
        glb.parent.mkdir(parents=True, exist_ok=True)
        meta.parent.mkdir(parents=True, exist_ok=True)

    # Keep staging on the project volume for atomic rename. The builders record
    # the path relative to the repo, so put the final path back before comparison.
    with TemporaryDirectory(dir=PIPELINE, prefix=".build-") as stage:
        asset = Path(stage) / glb.name
        manifest = Path(stage) / meta.name
        builder.OUTPUT_GLB = asset
        builder.METADATA_JSON = manifest
        builder.main()
        data = json.loads(manifest.read_text(encoding="utf-8"))
        data["output_glb"] = (glb.relative_to(builder.REPO_ROOT)
                              if glb.is_relative_to(builder.REPO_ROOT) else glb).as_posix()
        result = inspect(asset, data)
        manifest.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
        if args.check:
            if asset.read_bytes() != glb.read_bytes():
                raise ValueError(f"Rebuilt asset differs from {glb}")
            if data != json.loads(meta.read_text(encoding="utf-8")):
                raise ValueError(f"Rebuilt metadata differs from {meta}")
            print(f"Verified identical GLB and matching metadata for {args.kind}")
        else:
            asset.replace(glb)
            manifest.replace(meta)
            print(f"Published {glb} and {meta}")
        print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
