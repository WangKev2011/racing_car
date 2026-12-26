"""Rebuild the UE McLaren 600LT with Blender 5.3's Python and NumPy.

Input: Ddiaz Design's 2019 McLaren 600LT, CC BY-NC-SA 4.0. The source attribution
is retained verbatim in the derived GLB. Run via blender -b --factory-startup
--disable-autoexec -t 3 --python-exit-code 5 --python build_mclaren600lt.py.
No Blender scene roundtrip is necessary: keep the texture bytes and tangent data.
"""
import collections
import copy
import json
import os
from pathlib import Path
import struct

import numpy as np

ART = Path(__file__).resolve().parents[1]
ROOT = ART.parents[2]
SOURCE = ART / 'External/ReplacementVehicles/mclaren-600lt/source/2019_mclaren_600lt.glb'
OUT = ART / 'Models/vehicles/mclaren600lt.glb'
META = Path(__file__).with_name('mclaren600lt_metadata.json')
STAGE = ROOT / 'qa/eight-mclaren600lt-stage.glb'
AXES = np.diag([-1., 1., -1.])
STEERING = np.array([-.32040, .687, -.421])
CORNERS = ['FL', 'FR', 'RL', 'RR']
LENGTH = 4.604


def read_glb(path):
    raw = path.read_bytes()
    magic, version, size, n, kind = struct.unpack_from('<4sIIII', raw)
    assert magic == b'glTF' and version == 2 and size == len(raw) and kind == 0x4e4f534a
    return json.loads(raw[20:20+n]), raw[28+n:]


def accessor(doc, data, index):
    a = doc['accessors'][index]
    view = doc['bufferViews'][a['bufferView']]
    dim = {'SCALAR': 1, 'VEC3': 3, 'VEC4': 4, 'VEC2': 2}[a['type']]
    dt = np.dtype({5126: '<f4', 5121: 'u1', 5123: '<u2', 5125: '<u4'}[a['componentType']])
    return np.ndarray((a['count'], dim), dt, buffer=data,
                      offset=view.get('byteOffset', 0) + a.get('byteOffset', 0),
                      strides=(view.get('byteStride', dim*dt.itemsize), dt.itemsize))


def image(doc, data, i):
    view = doc['bufferViews'][doc['images'][i]['bufferView']]
    start = view.get('byteOffset', 0)
    return data[start:start+view['byteLength']]


def collect(doc, data):
    geo = []

    def visit(i, x):
        node = doc['nodes'][i]
        assert not any(k in node for k in ('translation', 'rotation', 'scale'))
        if 'matrix' in node:
            x = x @ np.array(node['matrix']).reshape(4, 4).T
        if 'mesh' in node:
            for p in doc['meshes'][node['mesh']]['primitives']:
                pos = accessor(doc, data, p['attributes']['POSITION']) @ x[:3, :3].T + x[:3, 3]
                geo.append((node['name'].split('_')[0], p['material'], pos, p, AXES @ x[:3, :3]))
        for child in node.get('children', []):
            visit(child, x)

    for i in doc['scenes'][doc['scene']]['nodes']:
        visit(i, np.eye(4))
    verts = np.vstack([part[2] for part in geo])
    low, high = verts.min(axis=0), verts.max(axis=0)
    origin = .5 * (low + high)
    origin[1] = low[1]
    for _, _, pos, _, _ in geo:
        pos[:] = (pos - origin) @ AXES * (LENGTH / (high[2]-low[2]))
    return geo


def pbr(materials):
    names = ('BlackTrim CarbonWeave Badge Grille Chassis BodyPaint Glass LampReflector '
             'Glass_Emissive_Rear PianoBlack Exhaust Interior WindowSurround Headlight_GlassInner '
             'Mirror Chrome TrimGloss TrimMatte Engine SteeringLeather Rim RimBadge Tire '
             'CaliperHardware BrakeCaliper').split()
    assert len(names) == len(materials)
    for m, name in zip(materials, names):
        m['name'] = name
    materials[5]['pbrMetallicRoughness'].update(metallicFactor=.34, roughnessFactor=.24)
    materials[5]['extensions']['KHR_materials_clearcoat'] = {
        'clearcoatFactor': .95, 'clearcoatRoughnessFactor': .12}
    # UE's GLB importer does not consistently import transmission or UV transforms.
    for i, rgba in [(6, [.035, .060, .09, .22]), (8, [.9, .003, .001, .26]),
                    (13, [.10, .15, .17, .17])]:
        m = materials[i]
        m['pbrMetallicRoughness'].update(baseColorFactor=rgba, roughnessFactor=.09)
        m['doubleSided'] = False
        m['extensions'].pop('KHR_materials_transmission', None)
        if not m['extensions']:
            del m['extensions']
    for i in [2, 11, 21]:
        materials[i].update(alphaMode='MASK', alphaCutoff=.40)
    del materials[1]['normalTexture']['extensions']
    del materials[1]['pbrMetallicRoughness']['baseColorTexture']['extensions']
    del materials[19]['normalTexture']['extensions']
    materials[19]['normalTexture']['texCoord'] = 1
    for src, name, emit in [(22, 'BrakeRotor', None), (6, 'Headlight_Glass', None),
                            (7, 'HeadlightEmissive', [.42, .49, .58]),
                            (7, 'TaillightEmissive', [.70, .012, .006])]:
        m = copy.deepcopy(materials[src])
        m['name'] = name
        if emit:
            m.update(emissiveTexture=m['pbrMetallicRoughness']['baseColorTexture'],
                     emissiveFactor=emit)
        materials.append(m)


def part(name, m, pos):
    if m >= 20:
        x, _, z = pos.mean(axis=0)
        corner = ('F' if z < 0 else 'R') + ('L' if x < 0 else 'R')
        if m == 22:
            # Each original tire is two sidewalls and 16 tread wedges. The 12
            # remaining objects on the same atlas are the corresponding rotor.
            idx = int(name.removeprefix('polySurface'))
            rubber = any(0 <= idx-start < 18 for start in (112, 253, 406, 559))
            label, m = ('Tire', 22) if rubber else ('BrakeRotor', 25)
        else:
            label = 'Rim' if m in (20, 21) else 'BrakeCaliper'
        return label + '_' + corner, m
    if m == 6 and not name.startswith(('m:Glass', 'm:Fender')):
        m = 26
    if m == 7:
        if name.startswith('m:HeadLight'):
            m = 27
        elif name.startswith(('m:TailLight', 'm:Spoiler')):
            m = 28
    return ('SteeringWheel' if name == 'm:SteeringWheel5' else 'Body'), m


def wheel_frames(geo):
    frames = {}
    for corner in CORNERS:
        t = np.vstack([v for name, m, v, _, _ in geo if part(name, m, v)[0] == 'Tire_' + corner])
        hub = (t.min(axis=0) + t.max(axis=0)) * .5
        # Remove the static display camber so that the runtime X-axis spin
        # remains coaxial. Move the contact patches back to the ground.
        a = np.radians(1.5 if corner.endswith('L') else -1.5)
        c, s = np.cos(a), np.sin(a)
        rot = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])
        local = (t - hub) @ rot.T
        center = hub.copy()
        center[1] = -local[:, 1].min()
        frames[corner] = (hub, rot, center)
    return frames


def unit(v):
    lengths = np.linalg.norm(v, axis=1)[:, None]
    return v / np.maximum(lengths, 1.e-12)


def batch(doc, data, geo, frames):
    groups = collections.defaultdict(lambda: collections.defaultdict(list))
    for name, m, pos, primitive, linear in geo:
        label, slot = part(name, m, pos)
        if '_' in label:
            hub, rot, _ = frames[label[-2:]]
            pos = (pos - hub) @ rot.T
            linear = rot @ linear
        elif label == 'SteeringWheel':
            pos = pos - STEERING
        attrs = {k: accessor(doc, data, a) for k, a in primitive['attributes'].items()
                 if k not in ('TEXCOORD_1', 'TEXCOORD_2')}
        attrs['POSITION'] = pos
        attrs['NORMAL'] = unit(attrs['NORMAL'] @ np.linalg.inv(linear))
        idx = accessor(doc, data, primitive['indices']).reshape(-1, 3)
        sign = np.sign(np.linalg.det(linear))
        if sign < 0:
            idx = idx[:, [0, 2, 1]]
        if 'TANGENT' in attrs:
            t = attrs['TANGENT']
            attrs['TANGENT'] = np.column_stack([unit(t[:, :3] @ linear.T), sign*t[:, 3]])
        if m in (1, 19):
            attrs['TEXCOORD_0' if m == 1 else 'TEXCOORD_1'] = attrs['TEXCOORD_0'] * -128.
        groups[label][slot].append((attrs, idx))
    return groups


def encode(doc, data, groups, frames):
    result = {k: copy.deepcopy(doc[k]) for k in ('asset', 'images', 'materials', 'samplers', 'textures')}
    result.update(extensionsUsed=['KHR_materials_clearcoat', 'KHR_materials_specular'],
                  accessors=[], bufferViews=[], meshes=[], nodes=[], scenes=[{'nodes': []}], scene=0)
    result['asset']['generator'] = 'ApexInfinite/build_mclaren600lt.py'
    pbr(result['materials'])
    out = bytearray()

    def view(payload, **kwargs):
        result['bufferViews'].append(dict(buffer=0, byteOffset=len(out), byteLength=len(payload), **kwargs))
        out.extend(payload)
        out.extend(b'\0' * (-len(out) % 4))
        return len(result['bufferViews'])-1

    def add(key, arr):
        is_idx = key == 'indices'
        dtype, fmt = (('<u2', 5123) if arr.max() < 65536 else ('<u4', 5125)) if is_idx else ('<f4', 5126)
        arr = np.asarray(arr, dtype)
        assert np.isfinite(arr).all()
        desc = dict(bufferView=view(arr.tobytes(), target=34963 if is_idx else 34962),
                    componentType=fmt, count=len(arr), type='SCALAR' if is_idx else 'VEC'+str(arr.shape[1]))
        if key == 'POSITION':
            desc.update(min=arr.min(axis=0).tolist(), max=arr.max(axis=0).tolist())
        result['accessors'].append(desc)
        return len(result['accessors'])-1

    for i, im in enumerate(result['images']):
        im['bufferView'] = view(image(doc, data, i))
    roots = result['scenes'][0]['nodes']
    nodes = result['nodes']
    for corner, (_, _, center) in frames.items():
        roots.append(len(nodes))
        nodes.append(dict(name='Wheel_'+corner, translation=center.tolist(), children=[]))
    for label, mats in groups.items():
        obj = dict(name=label, mesh=len(result['meshes']))
        if '_' in label:
            nodes[CORNERS.index(label[-2:])]['children'].append(len(nodes))
        else:
            roots.append(len(nodes))
            if label == 'SteeringWheel':
                obj.update(translation=STEERING.tolist())
        nodes.append(obj)
        prims = []
        for slot, chunks in mats.items():
            offsets = np.cumsum([0] + [len(a['POSITION']) for a, _ in chunks[:-1]])
            idx = np.concatenate([i.ravel() + off for off, (_, i) in zip(offsets, chunks)])
            attrs = {key: add(key, np.vstack([a[key] for a, _ in chunks])) for key in chunks[0][0]}
            prims.append(dict(material=slot, indices=add('indices', idx), attributes=attrs))
        result['meshes'].append(dict(name=label, primitives=prims))
    result['buffers'] = [dict(byteLength=len(out))]
    j = json.dumps(result, separators=(',', ':'), ensure_ascii=False, allow_nan=False).encode()
    j += b' ' * (-len(j) % 4)
    return (struct.pack('<4sIIII', b'glTF', 2, 28 + len(j) + len(out), len(j), 0x4e4f534a)
            + j + struct.pack('<II', len(out), 0x004e4942) + out)


def verify(source, source_data):
    doc, data = read_glb(STAGE)
    assert len(doc['images']) == 21 and all(image(doc, data, i) == image(source, source_data, i)
                                            for i in range(len(doc['images'])))
    nodes = doc['nodes']
    world, axles, labels = [], {}, set()
    triangles = 0
    for i in doc['scenes'][0]['nodes']:
        node = nodes[i]
        center = np.array(node.get('translation', [0., 0., 0.]))
        for k in node.get('children', [i]):
            child = nodes[k]
            name = child['name']
            labels.add(name)
            for prim in doc['meshes'][child['mesh']]['primitives']:
                verts = accessor(doc, data, prim['attributes']['POSITION'])
                indices = accessor(doc, data, prim['indices'])
                assert 0 <= indices.min() and indices.max() < len(verts)
                triangles += len(indices)//3
                world.append(verts + center)
                if name.startswith('Tire_'):
                    key = name[-2:]
                    assert node['name'] == 'Wheel_'+key
                    assert (center[0] < 0) == (key[1] == 'L') and (center[2] < 0) == (key[0] == 'F')
                    assert abs(verts[:, 1].min()+center[1]) < 1.e-6
                    assert abs(np.linalg.norm(verts[:, 1:], axis=1).max()-center[1]) < .002
                    axles[key] = dict(center_gltf=center.tolist(), radius_m=float(center[1]),
                                      width_m=float(np.ptp(verts[:, 0])), ground_contact_y_gltf=0.)
    assert {'Body', 'SteeringWheel'} <= labels
    for key in CORNERS:
        assert all(p+'_'+key in labels for p in ('Tire', 'Rim', 'BrakeRotor', 'BrakeCaliper'))
    assert triangles == 71554
    verts = np.vstack(world)
    lo, hi = verts.min(axis=0), verts.max(axis=0)
    assert abs(lo[1]) < 1.e-6 and abs(hi[2]-lo[2]-LENGTH) < 1.e-5
    assert np.max(np.abs((lo+hi)[[0, 2]])) < 1.e-5
    fl, fr, rl, rr = [np.array(axles[k]['center_gltf']) for k in CORNERS]
    assert np.allclose(fl * [-1, 1, 1], fr, atol=.001) and np.allclose(rl * [-1, 1, 1], rr, atol=.001)
    return dict(id='mclaren600lt', display_name='McLaren 600LT', source=SOURCE.relative_to(ROOT).as_posix(),
                output=OUT.relative_to(ROOT).as_posix(), attribution=doc['asset']['extras'],
                changes='Metric transform, wheel camber correction and rig, material batching and PBR adjustments.',
                axes='glTF meters, +Y up, -Z forward, +X right', bounds_gltf=dict(min=lo.tolist(), max=hi.tolist()),
                dimensions_m=dict(width_x=hi[0]-lo[0], height_y=hi[1]-lo[1], length_z=hi[2]-lo[2],
                                  wheelbase_m=rl[2]-fl[2], front_track_m=fr[0]-fl[0], rear_track_m=rr[0]-rl[0]),
                wheels=axles, steering_wheel_center_gltf=STEERING.tolist(),
                camera_anchors_gltf=dict(chase=[0, 2.30, 6.25], hood=[0, .90, -1.05],
                                         cockpit=[-.32040, 1., .085], cinematic_offset=[5.4, 3.2, 5.4], look_height=.66),
                has_interior=True, cockpit_notes='Original left-hand-drive interior and wheel. No proxy cabin needed.',
                exhaust_tips_gltf=[[s*.143, .932, 1.804, .064] for s in [-1, 1]],
                exhaust_direction_gltf=[0, .89, .46],
                headlights_gltf=[[s*.702, .558, -1.915] for s in [-1, 1]],
                taillights_gltf=[[s*.53, .775, 2.121] for s in [-1, 1]],
                materials=[m['name'] for m in doc['materials']],
                stats=dict(triangles=triangles, embedded_images=len(doc['images']), bytes=STAGE.stat().st_size,
                           primitives=sum(len(m['primitives']) for m in doc['meshes'])))


def main():
    doc, data = read_glb(SOURCE)
    geo = collect(doc, data)
    frames = wheel_frames(geo)
    groups = batch(doc, data, geo, frames)
    STAGE.parent.mkdir(exist_ok=True)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    STAGE.write_bytes(encode(doc, data, groups, frames))
    metadata = verify(doc, data)
    temp = STAGE.with_suffix('.json')
    temp.write_text(json.dumps(metadata, indent=2) + '\n', encoding='utf-8')
    os.replace(temp, META)
    os.replace(STAGE, OUT)
    print('Published McLaren 600LT', metadata['dimensions_m'], metadata['wheels'], metadata['stats'])


if __name__ == '__main__':
    main()
