"""Build Pagani Utopia directly from zirodesign's supplied glTF.

Run blender --background --factory-startup --disable-autoexec -t 3
    --python-exit-code 1 -P Unreal/ApexInfinite/SourceArt/ReplacementPipeline/build_utopia.py
Install meshoptimizer 1.1.1 with npm ci in Unreal/ApexInfinite.
No .blend is written.
"""
import json
from pathlib import Path
import struct
import subprocess
import tempfile

import bpy
import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
SRC = HERE.parent / "External/ReplacementVehicles/pagani-utopia-2023/source/Pagani Utopia 2023.gltf"
OUT = HERE.parent / "Models/vehicles/utopia.glb"
META = HERE / "utopia_metadata.json"
QA = ROOT / "qa"
# First object of the rim/rotor/tire/carbon fan set and first caliper mesh.
WHEELS = {"FL": (83, 115), "FR": (99, 127), "RL": (91, 121), "RR": (107, 133)}
STEERING = (301, 304, 307, 308, 312, 315, 318, 321)


def load_source(g):
    """Read original strip indices and authored split normals, without round-tripping PBR."""
    blob = SRC.with_suffix(".bin").read_bytes()

    def read(i):
        a = g["accessors"][i]
        v = g["bufferViews"][a["bufferView"]]
        dtype = {5123: "<u2", 5126: "<f4"}[a["componentType"]]
        size = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
        offset = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        assert v.get("byteStride", size * np.dtype(dtype).itemsize) == size * np.dtype(dtype).itemsize
        return np.frombuffer(blob, dtype, size * a["count"], offset).reshape(-1, size)

    parts = {}

    def walk(i, parent):
        node = g["nodes"][i]
        transform = parent
        if "matrix" in node:
            transform = parent @ np.array(node["matrix"]).reshape(4, 4).T
        for j in node.get("children", []):
            walk(j, transform)
        if "mesh" not in node or i == 330:  # one zero-size authoring marker
            return
        p, = g["meshes"][node["mesh"]]["primitives"]
        assert p["mode"] == 5
        strip = read(p["indices"]).ravel()
        tri = np.lib.stride_tricks.sliding_window_view(strip, 3).copy()
        tri[1::2, :2] = tri[1::2, 1::-1]
        tri = tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])]
        a = p["attributes"]
        pos = read(a["POSITION"]) @ transform[:3, :3].T + transform[:3, 3]
        normal = read(a["NORMAL"]) @ np.linalg.inv(transform[:3, :3])
        normal /= np.linalg.norm(normal, axis=1, keepdims=True)
        uv = read(a["TEXCOORD_0"]) if "TEXCOORD_0" in a else np.zeros((len(pos), 2))
        parts[i] = (p["material"], np.column_stack((pos, normal, uv)), tri)

    # Bypass Sketchfab's staged turntable placement. The enclosed scene is Y-up, +Z nose.
    assert g["nodes"][2]["name"] == "GLTF_SceneRootNode"
    for child in g["nodes"][2]["children"]:
        walk(child, np.diag([-1., 1., -1., 1.]))
    assert len(parts) == 129
    xyz = np.vstack([v[:, :3] for _, v, _ in parts.values()])
    lo, hi = xyz.min(axis=0), xyz.max(axis=0)
    origin = (lo + hi) / 2
    origin[1] = lo[1]
    for _, v, _ in parts.values():
        v[:, :3] = (v[:, :3] - origin) * (4.67 / (hi[2] - lo[2]))
    return parts

# Run meshoptimizer once on contiguous arrays. Retain original vertices, authored
# normals, UVs, and positions at extrema. No compressed mesh extension at runtime.
SIMPLIFIER = """
import fs from 'node:fs';
import { MeshoptSimplifier as opt } from 'meshoptimizer';
await opt.ready;
const input = fs.readFileSync(0);
const chunks = [];
for (let p = 0; p < input.length;) {
    const count = input.readUInt32LE(p), n = input.readUInt32LE(p+4);
    const goal = input.readUInt32LE(p+8);
    p += 12;
    const v = new Float32Array(input.buffer, input.byteOffset+p, count*8);
    p += count*32;
    const f = new Uint32Array(input.buffer, input.byteOffset+p, n);
    p += n*4;
    const locked = new Uint8Array(count);
    for (let k = 0; k < 3; ++k) {
        let lo = 0, hi = 0;
        for (let i=1; i<count; ++i) {
            if (v[i*8+k] < v[lo*8+k]) lo=i;
            if (v[i*8+k] > v[hi*8+k]) hi=i;
        }
        locked[lo]=locked[hi]=1;
    }
    const attributes = new Float32Array(count*5);
    for (let i=0; i<count; ++i) attributes.set(v.subarray(i*8+3,i*8+8), i*5);
    const [idx] = opt.simplifyWithAttributes(f, v, 8, attributes, 5,
        [.003,.003,.003,.01,.01], locked, goal, .014, ['Permissive']);
    const header=Buffer.alloc(4);
    header.writeUInt32LE(idx.length);
    chunks.push(header, Buffer.from(idx.buffer, idx.byteOffset, idx.byteLength));
}
process.stdout.write(Buffer.concat(chunks));
"""


def simplify(parts):
    batch, keys = bytearray(), []
    for i, (m, v, t) in parts.items():
        if i in STEERING or m in (0, 1, 2, 7, 21, 28) or len(t) < 350:
            continue
        ratio = {4: .61, 6: .33, 8: .52, 16: .25, 26: .43, 29: .27, 30: .29}.get(m, .43)
        keys.append(i)
        batch.extend(struct.pack("<III", len(v), t.size, 3 * int(len(t) * ratio)))
        batch.extend(v.astype("<f4").tobytes())
        batch.extend(t.astype("<u4").tobytes())
    data = subprocess.run(["node", "--input-type=module", "-e", SIMPLIFIER],
                          cwd=HERE.parents[1]/"Tools", input=batch, stdout=subprocess.PIPE, check=True).stdout
    offset = 0
    for i in keys:
        m, v, _ = parts[i]
        n, = struct.unpack_from("<I", data, offset)
        t = np.frombuffer(data, "<u4", n, offset + 4).reshape(-1, 3)
        offset += 4 + n * 4
        assert len(t) and t.max() < len(v)
        parts[i] = m, v, t
    assert offset == len(data)


def materials(g, parts):
    mats = g["materials"][:-1]
    for index, name in {
        0: "WindowGlass", 1: "LampLensGlassRed", 2: "LampLensGlassClear",
        4: "BodyPaint", 5: "LicensePlate", 7: "TaillightEmissive", 24: "GaugeDisplay",
        25: "ConsoleDisplay", 27: "BrakeRotor", 29: "CaliperColor", 30: "CaliperZone",
        31: "CaliperBadge",
    }.items():
        mats[index]["name"] = name
    paint = mats[4]
    paint["pbrMetallicRoughness"].update(metallicFactor=.72, roughnessFactor=.2)
    paint["extensions"]["KHR_materials_clearcoat"]["clearcoatRoughnessFactor"] = .06
    for index, color in [(0, [.036, .055, .076, .32]), (1, [.54, .003, .002, .56]),
                         (2, [.78, .85, .92, .12])]:
        glass = mats[index]
        glass["pbrMetallicRoughness"].update(baseColorFactor=color, roughnessFactor=.09)
        glass["extensions"]["KHR_materials_clearcoat"]["clearcoatRoughnessFactor"] = .1
    # The source's four rear LED rings have strength but no emissive factor.
    tail = mats[7]
    tail.pop("extensions")
    tail["emissiveFactor"] = [1, .012, .003]
    tail["pbrMetallicRoughness"]["baseColorFactor"] = [.48, .007, .002, 1]
    for i in [24, 25]:
        pbr = mats[i]["pbrMetallicRoughness"]
        pbr.update(metallicFactor=.08, roughnessFactor=.32)
        mats[i].update(emissiveTexture=pbr["baseColorTexture"], emissiveFactor=[.65]*3)
    # Only light the projector lenses, not the full headlamp housing or front fog lights.
    m, v, t = parts[159]
    c = v[t, :3].mean(axis=1)
    lens = np.zeros(len(t), dtype=bool)
    for x, y, z in [(0.656, .6273, -1.8847), (.7934, .6371, -1.8368)]:
        lens |= ((abs(c[:, 0]) - x)**2 + (c[:, 1] - y)**2 < .0315**2) & (abs(c[:, 2]-z)<.011)
    assert lens.sum() > 900
    parts[159] = m, v, t[~lens]
    parts[1000] = len(mats), v, t[lens]
    mats.append(dict(mats[m], name="HeadlightEmissive", emissiveFactor=[.86, .935, 1]))
    return mats


def image_bytes(path, idx, temp):
    # Preserve PNG alpha and high-frequency normals. Reduce oversized photos,
    # secondary interior maps and the engine bay's 1K map.
    raw = path.read_bytes()
    if idx not in (1, 3, 4, 6, 7, 17, 19, 26, 28, 29, 31, 32, 33, 36):
        return raw
    image = bpy.data.images.load(str(path), check_existing=False)
    image.alpha_mode = "NONE"
    if idx in (4, 6, 7, 19, 26, 29):
        image.colorspace_settings.name = "Non-Color"
    limit = {3: 1024, 32: 1024, 31: 512, 33: 384, 36: 384}.get(idx, 512)
    w, h = image.size
    if max(w, h) > limit:
        image.scale(round(w*limit/max(w,h)), round(h*limit/max(w,h)))
    output = temp / (str(idx) + (".png" if idx == 26 else ".jpg"))
    image.file_format = "PNG" if idx == 26 else "JPEG"
    image.save(filepath=str(output), quality=93)
    bpy.data.images.remove(image)
    return min(raw, output.read_bytes(), key=len)


class Glb:
    def __init__(self, g, mats, temp):
        self.bin = bytearray()
        self.doc = dict(asset=g["asset"], materials=mats, samplers=g["samplers"],
                        textures=g["textures"], images=[], bufferViews=[], accessors=[],
                        nodes=[], meshes=[], scenes=[{"nodes": []}], scene=0,
                        extensionsUsed=["KHR_materials_clearcoat", "KHR_texture_transform"])
        self.doc["asset"]["generator"] = "ApexInfinite build_utopia.py"
        self.tris = self.verts = 0
        for i, image in enumerate(g["images"]):
            path = SRC.parent / image["uri"]
            payload = image_bytes(path, i, temp)
            mime = "image/png" if payload.startswith(b"\x89PNG") else "image/jpeg"
            self.doc["images"].append(dict(name=path.stem, mimeType=mime, bufferView=self.view(payload)))

    def view(self, payload, **props):
        views = self.doc["bufferViews"]
        views.append(dict(buffer=0, byteOffset=len(self.bin), byteLength=len(payload), **props))
        self.bin.extend(payload)
        self.bin.extend(bytes(-len(self.bin) % 4))
        return len(views)-1

    def accessor(self, data, kind, position=False):
        component = {"f": 5126, "H": 5123, "I": 5125}[data.dtype.char]
        view = self.view(data.tobytes(), target=34963 if kind == "SCALAR" else 34962)
        a = dict(type=kind, count=len(data), componentType=component, bufferView=view)
        if position:
            a.update(min=data.min(0).tolist(), max=data.max(0).tolist())
        self.doc["accessors"].append(a)
        return len(self.doc["accessors"])-1

    def node(self, name, parts, ids, origin, parent=None):
        nodes = self.doc["nodes"]
        node = dict(name=name)
        if parent is None:
            self.doc["scenes"][0]["nodes"].append(len(nodes))
            node["translation"] = origin.tolist()
        else:
            nodes[parent].setdefault("children", []).append(len(nodes))
        nodes.append(node)
        if not ids:
            return len(nodes)-1
        primitives = []
        for mat in sorted({parts[i][0] for i in ids}):
            vertices, faces, offset = [], [], 0
            for i in ids:
                m, v, t = parts[i]
                if m == mat:
                    index, remap = np.unique(t.ravel(), return_inverse=True)
                    vertices.append(v[index])
                    faces.append(remap + offset)
                    offset += len(index)
            v = np.vstack(vertices)
            v[:, :3] -= origin
            v = v.astype("<f4")
            idx = np.concatenate(faces).astype("<u2" if len(v)<65535 else "<u4")
            self.tris += len(idx)//3
            self.verts += len(v)
            attr = dict(POSITION=self.accessor(v[:, :3], "VEC3", True),
                        NORMAL=self.accessor(v[:, 3:6], "VEC3"),
                        TEXCOORD_0=self.accessor(v[:, 6:], "VEC2"))
            primitives.append(dict(attributes=attr, indices=self.accessor(idx, "SCALAR"), material=mat))
        node["mesh"] = len(self.doc["meshes"])
        self.doc["meshes"].append(dict(name=name, primitives=primitives))

    def save(self, path):
        self.doc["buffers"] = [dict(byteLength=len(self.bin))]
        data = json.dumps(self.doc, separators=(",", ":"), allow_nan=False).encode()
        data += b" " * (-len(data) % 4)
        with path.open("wb") as f:
            f.write(struct.pack("<4sIII4s", b"glTF", 2, 28 + len(data) + len(self.bin), len(data), b"JSON"))
            f.write(data)
            f.write(struct.pack("<I4s", len(self.bin), b"BIN\0"))
            f.write(self.bin)


def validate(path):
    """Load the final bytes independently and check assembled metric bounds and parts."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path))
    scene = bpy.context.scene
    assert "Body" in scene.objects and "SteeringWheel" in scene.objects
    assert "BodyPaint" in scene.objects["Body"].data.materials
    for corner in WHEELS:
        name = "Wheel_" + corner
        hub = scene.objects[name]
        assert {o.name for o in hub.children} == {name+"_"+part for part in PARTS}
        tire = scene.objects[name+"_Tire"]
        assert max(abs(x) for x in np.mean(np.array(tire.bound_box), 0)) < .0001
        assert abs(hub.location.z - tire.dimensions.z / 2) < .0001
    assert all(min(im.size)>0 for im in bpy.data.images if im.type == "IMAGE")
    bounds = []
    for obj in scene.objects:
        if obj.type != "MESH":
            continue
        v = np.empty(len(obj.data.vertices)*3, np.float32)
        obj.data.vertices.foreach_get("co", v)
        transform = np.array(obj.matrix_world)
        pts = v.reshape(-1, 3) @ transform[:3, :3].T + transform[:3, 3]
        bounds.append(pts[:, [0, 2, 1]] * [1., 1., -1.])
    pts = np.vstack(bounds)
    lo, hi = pts.min(0), pts.max(0)
    print("Validated", lo, hi, "images", len(bpy.data.images))
    assert np.isfinite(pts).all() and abs(lo[1]) < .0001
    assert abs((hi-lo)[2] - 4.67) < .0001 and np.max(abs((hi+lo)[[0, 2]])) < .0001
    return lo, hi


PARTS = ["Rim", "BrakeRotor", "Tire", "BrakeCaliper"]


def main():
    g = json.loads(SRC.read_text(encoding="utf-8"))
    parts = load_source(g)
    source_count = sum(len(t) for m, v, t in parts.values())
    mats = materials(g, parts)
    simplify(parts)
    QA.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=QA, prefix="eight-utopia-") as tmp:
        temp = Path(tmp)
        glb = Glb(g, mats, temp)
        wheels = {}
        used = set(STEERING)
        for corner, (rim, caliper) in WHEELS.items():
            tire = parts[rim+2][1][:, :3]
            low, high = tire.min(0), tire.max(0)
            pivot = (low+high)/2
            name = "Wheel_" + corner
            hub = glb.node(name, parts, [], pivot)
            groups = [[rim, rim+3], [rim+1], [rim+2], [caliper, caliper+1, caliper+2]]
            for part, ids in zip(PARTS, groups):
                glb.node(name+"_"+part, parts, ids, pivot, hub)
                used.update(ids)
            wheels[corner] = dict(center_gltf=pivot.round(6).tolist(),
                                  radius_m=round(float((high[1]-low[1])/2), 6),
                                  width_m=round(float(high[0]-low[0]), 6),
                                  ground_contact_y_gltf=round(float(low[1]), 6))
        grip = parts[315][1][:, :3]
        center = (grip.min(0)+grip.max(0))/2
        glb.node("SteeringWheel", parts, STEERING, center)
        glb.node("Body", parts, sorted(set(parts)-used), np.zeros(3))
        candidate = temp / OUT.name
        glb.save(candidate)
        stats = dict(source_tris=source_count, exported_tris=glb.tris, exported_verts=glb.verts,
                     glb_size_bytes=candidate.stat().st_size, embedded_images=len(g["images"]))
        print(stats, flush=True)
        lo, hi = validate(candidate)
        x, y, z = (hi-lo).round(6).tolist()
        fl, fr, rl, rr = [w["center_gltf"] for w in wheels.values()]
        metadata = dict(
            id="utopia", display_name="Pagani Utopia", source_asset=SRC.relative_to(ROOT).as_posix(),
            source_credits=g["asset"]["extras"], output_glb=OUT.relative_to(ROOT).as_posix(),
            coordinate_system=dict(gltf_forward="-Z", gltf_up="+Y", gltf_right="+X",
                                   units="meters", ground_y=0, centered_xz=True),
            dimensions_m=dict(width_x=x, height_y_roof=y, length_z=z, wheelbase_m=round(rl[2]-fl[2],6),
                              front_track_m=round(fr[0]-fl[0],6), rear_track_m=round(rr[0]-rl[0],6)),
            bounds_gltf=dict(min=lo.round(6).tolist(), max=hi.round(6).tolist()),
            nodes=dict(body="Body", steering_wheel="SteeringWheel", wheels=["Wheel_"+c for c in WHEELS],
                       wheel_children=PARTS, non_spinning=["BrakeCaliper"]),
            materials=dict(body_paint="BodyPaint", glass=[m["name"] for m in mats[:3]],
                           headlights=["HeadlightEmissive"], taillights=["TaillightEmissive"],
                           all_materials=[m["name"] for m in mats]),
            wheels=wheels, camera_anchors_gltf=dict(cockpit=[-.334, .962, .035], hood=[0, .99, -1.10]),
            needs_supplemental_interior=False,
            steering_wheel_center_gltf=center.round(6).tolist(),
            steering_axis_gltf=[0, .2794, .9602],
            headlights_gltf=[[s*x, y, z] for s in [-1, 1] for x,y,z in
                             [(.65596,.62732,-1.88466),(.79338,.63712,-1.83677)]],
            taillights_gltf=[[s*x, y, z] for s in [-1, 1] for x,y,z in
                             [(.80938,.58335,2.19723),(.79934,.73085,2.15817)]],
            exhaust_tips_gltf=[[s*x, y, z, .035] for s in [-1, 1] for x,y,z in
                               [(.0434,.6382,2.311),(.0422,.7192,2.294)]],
            geometry_stats=stats)
        (temp/META.name).write_text(json.dumps(metadata, indent=2)+"\n", encoding="utf8")
        OUT.parent.mkdir(parents=True, exist_ok=True)
        (temp/META.name).replace(META)
        candidate.replace(OUT)
        print("Published", OUT)


if __name__ == "__main__":
    main()



