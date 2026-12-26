"""Build the three non-colliding distant mountain meshes for AApexRoad.

Run via UnrealEditor-Cmd ApexInfinite.uproject -ExecutePythonScript=<this file>
-unattended -nullrhi -nosound. Inputs and license.txt files stay unmodified.

Derived from Mount Fuji Volcano Wide Area Model - Japan by Nate Loper
https://sketchfab.com/3d-models/mount-fuji-volcano-wide-area-model-japan-2bc48894d5c0496eb83d7b0eaf529499
and Snow Mountain Pack 01 by perryfactor6177258
https://sketchfab.com/3d-models/snow-mountain-pack-01-8860df71b32e47eaa20d239b91aad940
Both CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/).
Changes: center on summit, increase relief, taper outer ground, relight with haze.
"""
import json
import math
from pathlib import Path
import struct
import sys

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from apex_import import import_file, import_named_mesh

PROJECT = Path(unreal.Paths.project_dir()).resolve()
SOURCE = PROJECT / "SourceArt/External/FourRegions"
STAGE = PROJECT / "Intermediate/SnowPeaks"
FOLDER = "/Game/World/SnowPeaks"
FUJI = "mount_fuji_volcano_wide_area_model_-_japan"
PACK = "snow_mountain_pack_01"
editor = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary


def convert(folder, index, name, height):
    """Use the original triangle indices and UVs. Bake only the mesh transform."""
    src = SOURCE / folder
    doc = json.loads((src / "scene.gltf").read_bytes())
    data = (src / "scene.bin").read_bytes()
    prim = doc["meshes"][index]["primitives"][0]
    base = doc["materials"][prim["material"]]["pbrMetallicRoughness"]["baseColorTexture"]
    texture = src / doc["images"][doc["textures"][base["index"]]["source"]]["uri"]

    def read(i):
        a = doc["accessors"][i]
        view = doc["bufferViews"][a["bufferView"]]
        fmt = {("VEC3", 5126): "<3f", ("VEC2", 5126): "<2f", ("SCALAR", 5125): "<I"}
        item = struct.Struct(fmt[a["type"], a["componentType"]])
        start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = view.get("byteStride", item.size)
        return [item.unpack_from(data, start + n * stride) for n in range(a["count"])]

    vertices = read(prim["attributes"]["POSITION"])
    if folder == FUJI:
        # Original terrain is Z-up. Its snowiest slope is east of the summit.
        vertices = [(-x, z, y) for x, y, z in vertices]
    lo = list(map(min, zip(*vertices)))
    hi = list(map(max, zip(*vertices)))
    cx, cy, cz = max(vertices, key=lambda v: v[1])
    scale = 100.0 / (hi[0] - lo[0])
    positions = []
    for x, y, z in vertices:
        edge = min(x - lo[0], hi[0] - x, z - lo[2], hi[2] - z) * scale
        t = max(0., min(1., edge / 16.))
        h = height * (y - lo[1]) / (cy - lo[1])
        # Push the outer rectangle under the skyline, even on steep slopes.
        positions.append(((x - cx) * scale, (h + 6.) * t * t * (3. - 2. * t) - 6., (z - cz) * scale))
    indices = read(prim["indices"])
    sums = [[0., 0., 0.] for _ in positions]
    for j in range(0, len(indices), 3):
        a, b, c = (indices[j + k][0] for k in range(3))
        u, v, w = positions[a], positions[b], positions[c]
        x, y, z = (v[k] - u[k] for k in range(3))
        i, s, r = (w[k] - u[k] for k in range(3))
        normal = (y * r - z * s, z * i - x * r, x * s - y * i)
        for idx in (a, b, c):
            for k in range(3):
                sums[idx][k] += normal[k]
    normals = []
    for n in sums:
        l = math.hypot(*n)
        normals.append(tuple(a / l for a in n) if l else (0., 1., 0.))
    assert sum(n[1] for n in normals) > 0 and min(v[1] for v in positions) < 0
    raw = bytearray()
    views, accessors = [], []
    for values, kind, fmt in [(positions, "VEC3", "<3f"), (normals, "VEC3", "<3f"),
                              (read(prim["attributes"]["TEXCOORD_0"]), "VEC2", "<2f"),
                              (indices, "SCALAR", "<I")]:
        offset = len(raw)
        raw.extend(b"".join(struct.pack(fmt, *v) for v in values))
        accessors.append(dict(bufferView=len(views), count=len(values), type=kind,
                              componentType=5125 if kind == "SCALAR" else 5126,
                              min=list(map(min, zip(*values))), max=list(map(max, zip(*values)))))
        views.append(dict(buffer=0, byteOffset=offset, byteLength=len(raw) - offset))
    mesh = dict(name=name, primitives=[dict(attributes=dict(POSITION=0, NORMAL=1, TEXCOORD_0=2), indices=3)])
    result = dict(asset=dict(version="2.0"), scenes=[dict(nodes=[0])], scene=0,
                  nodes=[dict(name=name, mesh=0)], meshes=[mesh], accessors=accessors,
                  buffers=[dict(byteLength=len(raw))], bufferViews=views)
    meta = json.dumps(result).encode("utf8")
    meta += b" " * (-len(meta) % 4)
    header = struct.pack("<4sIIII", b"glTF", 2, 28 + len(meta) + len(raw), len(meta), 0x4E4F534A)
    (STAGE / (name + ".glb")).write_bytes(header + meta + struct.pack("<II", len(raw), 0x004E4942) + raw)
    return texture


def material(label, texture):
    name = "M_Peak" + label
    target = FOLDER + "/" + name
    mat = (unreal.load_asset(target) if editor.does_asset_exist(target)
           else tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew()))
    lib.delete_all_material_expressions(mat)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("is_sky", False)
    mat.set_editor_property("two_sided", True)
    sample = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -640, 0)
    sample.set_editor_property("texture", texture)
    inputs = {"Albedo": sample,
              "FaceN": lib.create_material_expression(mat, unreal.MaterialExpressionPixelNormalWS, -640, 280),
              "ToEye": lib.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -640, 440)}
    shade = lib.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    plugs = []
    for key in inputs:
        plug = unreal.CustomInput()
        plug.set_editor_property("input_name", key)
        plugs.append(plug)
    shade.set_editor_property("inputs", plugs)
    shade.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    # Ordinary opaque depth is necessary for the three-dimensional ridges.
    # SkyPass disables depth writes and the panoramic sky can overwrite a peak.
    # Use the original snow streaks and terrain normals. Cool aerial perspective
    # fades out foothills before they meet the nearby three-dimensional terrain.
    shade.set_editor_property("code", """
float3 n = normalize(FaceN);
n = (n.z < 0) ? -n : n;
float slopeLight = smoothstep(-0.10,0.95,dot(n,normalize(float3(-0.28,-0.84,0.50))));
float alt = saturate(-ToEye.z);
float value = dot(Albedo,float3(0.2126,0.7152,0.0722));
float snow = smoothstep(0.10,0.56,value);
float3 stone = (float3(0.020,0.042,0.082) + Albedo * 0.64) * (0.65 + slopeLight*0.75);
float3 ice = lerp(float3(0.28,0.41,0.60),float3(1.30,1.34,1.40),slopeLight);
float3 surface = lerp(stone,ice * (0.28 + 0.76*value),snow);
float haze = 0.14 + 0.54 * (1.0 - smoothstep(0.01,0.17,alt));
return lerp(surface,float3(0.46,0.58,0.73),haze);
""")
    for key, node in inputs.items():
        assert lib.connect_material_expressions(node, "RGB" if key == "Albedo" else "", shade, key)
    assert lib.connect_material_property(shade, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    editor.save_loaded_asset(mat)
    return mat


STAGE.mkdir(parents=True, exist_ok=True)
static = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)
for folder, idx, label, height in ((FUJI, 0, "Fuji", 26.), (PACK, 0, "West", 27.), (PACK, 1, "East", 27.)):
    name = "SM_Peak" + label
    if "-ApexPeakMaterialsOnly" in unreal.SystemLibrary.get_command_line():
        current = unreal.load_asset(FOLDER + "/M_Peak" + label)
        current.set_editor_property("is_sky", False)
        editor.save_loaded_asset(current)
        unreal.log(f"APEX_PEAK {label} is_sky={current.get_editor_property('is_sky')}")
        continue
    path = convert(folder, idx, name, height)
    images = [obj for obj in import_file(path, FOLDER).get_objects() if isinstance(obj, unreal.Texture2D)]
    if len(images) != 1:
        raise RuntimeError("Expected one peak texture: " + str(path))
    tex = images[0]
    tex.set_editor_property("max_texture_size", 2048 if folder == FUJI else 1024)
    tex.set_editor_property("srgb", True)
    editor.save_loaded_asset(tex)
    mesh = import_named_mesh(STAGE, FOLDER, name, prefer_existing=True)
    mesh.set_material(0, material(label, tex))
    static.remove_collisions(mesh)
    editor.save_loaded_asset(mesh)
    unreal.log(f"APEX_PEAK {mesh.get_path_name()} bounds={mesh.get_bounding_box()} material={mesh.get_material(0).get_name()}")
unreal.log("APEX_PEAK_IMPORT_DONE")
