"""Build the player's Ferrari LaFerrari from its Sketchfab GLB.

Run from the repository with a Python containing NumPy (e.g. Blender's bundled
python.exe), Node.js and meshoptimizer 1.1.1 (npm). No texture re-encoding,
network requests or destructive source edits. Use --stage-only to test in qa/.
"""
import collections
import copy
import hashlib
import io
import sys
import json
from pathlib import Path
import struct
import subprocess

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
SOURCE = HERE.parent / 'External/ReplacementVehicles/ferrari-laferrari-wwwvecarzcom/source/ferrari_laferrari.glb'
OUT = HERE.parent / 'Models/vehicles/laferrari.glb'
STAGING = ROOT / 'qa/eight-laferrari'
LENGTH = 4.702
STEERING = np.array([-.3234, .695, -.355])
TIRES = {'FL': 64, 'FR': 57, 'RL': 78, 'RR': 71}
BRAKES = {'FL': 55, 'FR': 54, 'RL': 56, 'RR': 53}

def decode(path):
    with path.open('rb') as f:
        magic, version, size, n, kind = struct.unpack('<4sIII4s', f.read(20))
        assert magic == b'glTF' and version == 2 and path.stat().st_size == size and kind == b'JSON'
        g = json.loads(f.read(n))
        n, kind = struct.unpack('<I4s', f.read(8))
        assert kind == b'BIN\0'
        return g, f.read(n)


def array(g, binary, index):
    a = g['accessors'][index]
    view = g['bufferViews'][a['bufferView']]
    dims = {'VEC2': 2, 'VEC3': 3, 'SCALAR': 1}[a['type']]
    dtype = np.dtype({5123: '<u2', 5125: '<u4', 5126: '<f4'}[a['componentType']])
    return np.ndarray((a['count'], dims), dtype, binary,
                      offset=view.get('byteOffset', 0) + a.get('byteOffset', 0),
                      strides=(view.get('byteStride', dims * dtype.itemsize), dtype.itemsize))


def source_parts(g, binary, n=2, parent=np.eye(4)):
    # Skip the viewer's centimeter wrapper and the turntable's pitch and roll.
    # The underlying RootNode already faces -Z with Y up.
    node = g['nodes'][n]
    matrix = parent @ np.array(node.get('matrix', np.eye(4))).reshape(4, 4).T
    if 'mesh' in node:
        for p in g['meshes'][node['mesh']]['primitives']:
            attrs = p['attributes']
            pos = array(g, binary, attrs['POSITION']) @ matrix[:3, :3].T + matrix[:3, 3]
            norm = array(g, binary, attrs['NORMAL']) @ np.linalg.inv(matrix[:3, :3])
            norm /= np.maximum(1.e-12, np.linalg.norm(norm, axis=1, keepdims=True))
            uv = array(g, binary, attrs['TEXCOORD_0'])
            tri = array(g, binary, p['indices']).reshape(-1, 3)
            yield p['material'], (pos, norm, uv, tri)
    for child in node.get('children', []):
        yield from source_parts(g, binary, child, matrix)


def wheel_frames(parts):
    bounds = {}
    for tag, mat in TIRES.items():
        x = parts[mat][0]
        bounds[tag] = (x.min(0), x.max(0))
    pivots, offsets, widths = {}, {}, {}
    for axle in ('F', 'R'):
        # The pair has ~3 mm of lateral authoring asymmetry. Preserve each
        # wheel assembly rigidly, level it, then center it on a common axle.
        avg = np.mean([np.abs(sum(bounds[axle + side]) * .5) for side in 'LR'], axis=0)
        for side in 'LR':
            tag = axle + side
            lo, hi = bounds[tag]
            pivots[tag] = np.array([(-1 if side == 'L' else 1) * avg[0],
                                     (hi[1] - lo[1]) * .5, (-1 if axle == 'F' else 1) * avg[2]])
            offsets[tag] = (lo + hi) * .5
            widths[tag] = (hi - lo)[0]
    return pivots, offsets, widths


def steering_faces(x, tri):
    # Combine co-located vertices across split normals and UV seams. Select
    # complete rigid islands, never a cut through the instrument cowl or shaft.
    _, ids = np.unique(x.round(5), axis=0, return_inverse=True)
    a, b, c = ids.ravel()[tri].T
    root = np.arange(len(x))
    while True:
        step = root.copy()
        shared = np.minimum(np.minimum(root[a], root[b]), root[c])
        for i in (a, b, c):
            np.minimum.at(step, i, shared)
        step = step[step]
        if np.array_equal(step, root):
            break
        root = step
    mask = np.zeros(len(tri), dtype=bool)
    for k in np.unique(root[a]):
        island = root[a] == k
        pts = x[tri[island].ravel()]
        if np.all(pts.min(0) > [-.51, .53, -.452]) and np.all(pts.max(0) < [-.135, .855, -.275]):
            mask |= island
    return mask


# Reduce submillimeter fasteners and tread grooves first. The body, transparent
# surfaces, lettering, cockpit, UV islands and all brake lighting stay untouched.
# Meshoptimizer returns indices into the supplied vertex data, preserving normals.
REDUCE = """
import {MeshoptSimplifier as ms} from 'meshoptimizer';
import fs from 'node:fs';
await ms.ready;
const input=fs.readFileSync(0);
let cursor=0;
const read=()=>{const x=input.readUInt32LE(cursor); cursor+=4; return x;};
while(cursor<input.length) {
    const vc=read(), ic=read(), target=read(), microns=read();
    const v=new Float32Array(input.buffer,input.byteOffset+cursor,vc*3);cursor+=v.byteLength;
    const indices=new Uint32Array(input.buffer,input.byteOffset+cursor,ic);cursor+=indices.byteLength;
    const [result] = ms.simplify(indices, v, 3, target, microns/1e6, ['Permissive','ErrorAbsolute']);
    const count=Buffer.alloc(4);
    count.writeUInt32LE(result.length,0);
    process.stdout.write(count);
    process.stdout.write(Buffer.from(result.buffer,result.byteOffset,result.byteLength));
}
"""


def simplify(parts):
    stream = io.BytesIO()
    selected = {}
    for mat, (x, norm, uv, tri) in parts.items():
        if mat in BRAKES.values():
            target, limit = 3300, 650
        elif mat >= 57:
            rule = {0: (10500, 720), 1: (2700, 480), 2: (2800, 700)}.get((mat - 57) % 7)
            if not rule:
                continue
            target, limit = rule
        else:
            continue
        stream.write(struct.pack('<4I', len(x), tri.size, target * 3, limit))
        stream.write(x.astype('<f4').tobytes())
        stream.write(tri.astype('<u4').tobytes())
        selected[mat] = True
    result = subprocess.run(['node', '--input-type=module', '-e', REDUCE],
                            input=stream.getvalue(), cwd=HERE.parents[1], stdout=subprocess.PIPE, check=True)
    out = io.BytesIO(result.stdout)
    for mat in selected:
        count, = struct.unpack('<I', out.read(4))
        tri = np.frombuffer(out.read(4*count), dtype='<u4').reshape(-1, 3)
        assert len(tri)
        parts[mat] = (*parts[mat][:3], tri)


def material(source, i):
    mat = copy.deepcopy(source)
    pbr = mat['pbrMetallicRoughness']
    names = {
        0:'BlackTrim', 1:'CarbonFiber', 2:'BodyPaint', 3:'Steel', 4:'TaillightBand',
        5:'Logos', 6:'FenderBadgeA', 7:'FenderBadgeB', 8:'TailTrim',
        9:'Wiper', 10:'StopLampChrome', 11:'BrakeTrim', 12:'FrontUndertray',
        13:'Undertray', 14:'RearLogo', 15:'GlassLampLens', 16:'TaillightCenter',
        17:'Diffuser', 18:'TailFins', 19:'TaillightLens', 20:'Chrome',
        21:'ExhaustLeft', 22:'ExhaustRight', 23:'RearScreen', 24:'EngineCover',
        25:'WindshieldGlass', 26:'StopLampHousing', 27:'TaillightStop',
        28:'TailRunning', 29:'TaillightEmissive', 30:'EngineVent', 31:'EngineTrim',
        32:'LowerTrim', 33:'DashBlack', 34:'WindowTrim', 35:'LampTrimLeft',
        36:'HeadlightEmissive', 37:'LampTrimRight', 38:'OpticChrome', 39:'HoodVent',
        40:'InteriorBadges', 41:'CabinLeather', 42:'CabinSuede', 43:'RearviewMirror',
        44:'RoofTrim', 45:'SideMirrors', 46:'SeatLogo', 47:'SeatHardware',
        48:'BeltLeft', 49:'SeatBacking', 50:'BeltRight', 51:'ShiftLamps', 52:'WheelButtons',
    }
    if i < 53:
        mat['name'] = names[i]
    elif i < 57:
        mat['name'] = 'BrakeCaliper'
    else:
        mat['name'] = ('TireRubber','BrakeRotor','HubBolts','RimInner',
                       'RimAlloy','RimOuter','RimBadge')[(i-57)%7]
    if i == 2:
        # The game tint is multiplicative. A white base keeps all garage colours available.
        pbr.update(baseColorFactor=[1,1,1,1], metallicFactor=.42, roughnessFactor=.225)
    elif i == 1:
        pbr.update(metallicFactor=.16, roughnessFactor=.35)
    elif i == 15:
        pbr.update(baseColorFactor=[.68,.76,.82,.085], metallicFactor=.02,roughnessFactor=.08)
    elif i == 25:
        pbr.update(baseColorFactor=[.035,.053,.068,.35], metallicFactor=.12,roughnessFactor=.055)
    elif i in (41,42,52):
        base = .019 if i==41 else .009
        pbr.update(baseColorFactor=[base,base,base*1.08,1], metallicFactor=.02,
                   roughnessFactor=.53 if i==41 else .72)
    elif i in (4,16,19,27,29,36):
        mat.pop('extensions',None)
        mat['emissiveFactor'] = [.88,.94,1] if i==36 else [.38,.004,.001]
        pbr.update(metallicFactor=.05,roughnessFactor=.19)
        if i!=36:
            pbr.update(baseColorFactor=[.60,.004,.002,1.])
    elif 53 <= i < 57:
        pbr.update(metallicFactor=.33, roughnessFactor=.32,baseColorFactor=[.6,.005,.003,1])
    elif i>=57 and (i-57)%7==4:
        pbr.update(metallicFactor=.81,roughnessFactor=.32)
    elif i>=57 and (i-57)%7==1:
        pbr.update(metallicFactor=.66,roughnessFactor=.61)
    return mat


def build(path):
    g, binary = decode(SOURCE)
    parts = dict(source_parts(g, binary))
    assert sorted(parts) == list(range(85))
    xyz = np.concatenate([p[0] for p in parts.values()])
    lo, hi = xyz.min(0), xyz.max(0)
    center = (lo + hi) * .5
    center[1] = lo[1]
    scale = LENGTH / (hi[2] - lo[2])
    for x, norm, uv, tri in parts.values():
        x[:] = (x - center) * scale
    pivots, offsets, widths = wheel_frames(parts)
    source_tris = sum(len(p[-1]) for p in parts.values())
    simplify(parts)
    doc = {k:copy.deepcopy(g[k]) for k in ('asset','textures','samplers','images')}
    doc.update(scene=0, scenes=[{'nodes':[]}], nodes=[], meshes=[], materials=[],
               bufferViews=[], accessors=[])
    doc['asset']['generator'] = 'Apex Infinite | build_laferrari.py'
    doc['asset']['extras']['changes'] = 'Metric scale, rigging, material calibration and wheel LOD.'
    buf = bytearray()

    def view(data, target=0):
        buf.extend(b'\0'*(-len(buf) % 4))
        v = dict(buffer=0, byteOffset=len(buf), byteLength=len(data))
        if target:
            v['target'] = target
        doc['bufferViews'].append(v)
        buf.extend(data)
        return len(doc['bufferViews']) - 1

    def acc(a, attr, component=5126):
        index = attr == 'indices'
        v = view(a.astype({5126:'<f4',5123:'<u2',5125:'<u4'}[component]).tobytes(),
                 34963 if index else 34962)
        item = dict(bufferView=v, componentType=component, count=len(a),
                    type='SCALAR' if index else ('VEC2' if attr == 'TEXCOORD_0' else 'VEC3'))
        if attr == 'POSITION':
            item.update(min=a.min(0).astype('<f4').tolist(), max=a.max(0).astype('<f4').tolist())
        doc['accessors'].append(item)
        return len(doc['accessors']) - 1

    for image in doc['images']:
        v = g['bufferViews'][image['bufferView']]
        off = v.get('byteOffset', 0)
        image['bufferView'] = view(binary[off:off+v['byteLength']])
    groups = collections.defaultdict(list)
    names = {}

    def emit(name, origin, idx):
        if not len(idx):
            return
        used, order = np.unique(idx.ravel(), return_inverse=True)
        local = x[used]-origin
        if name.startswith('Tire_'):
            # A collapsed groove can discard the old contact point by ~0.2 mm.
            # Keep the source diameter and the original axle center.
            radius = pivots[name[-2:]][1]
            local[:,1] *= radius / -local[:,1].min()
        groups[name].append(dict(
            attributes=dict(POSITION=acc(local,'POSITION'), NORMAL=acc(norm[used],'NORMAL'),
                            TEXCOORD_0=acc(uv[used],'TEXCOORD_0')),
            indices=acc(order.ravel(), 'indices', 5123 if len(used)<65535 else 5125),
            material=names[mat['name']]))

    for i,(x,norm,uv,tri) in sorted(parts.items()):
        mat = material(g['materials'][i],i)
        if mat['name'] not in names:
            names[mat['name']] = len(doc['materials'])
            doc['materials'].append(mat)
        if i < 53:
            if i in (40,41,42,51,52):
                mask = steering_faces(x,tri)
                emit('SteeringWheel',STEERING,tri[mask])
                tri = tri[~mask]
            emit('Body',0,tri)
        else:
            if i < 57:
                tag = next(k for k,v in BRAKES.items() if v == i)
                role = 'BrakeCaliper'
            else:
                tag = next(k for k,v in TIRES.items() if v <= i < v+7)
                role = {0:'Tire',1:'BrakeRotor'}.get(i-TIRES[tag],'Rim')
            emit(role+'_'+tag,offsets[tag],tri)
    doc['extensionsUsed'] = sorted({k for m in doc['materials'] for k in m.get('extensions',{})})

    def mesh(name, origin=None):
        p = groups[name]
        assert p, name
        node = dict(name=name, mesh=len(doc['meshes']))
        if origin is not None:
            node['translation'] = origin.tolist()
        doc['meshes'].append(dict(name=name,primitives=p))
        doc['nodes'].append(node)
        return len(doc['nodes']) - 1

    roots = doc['scenes'][0]['nodes']
    roots.extend([mesh('Body'),mesh('SteeringWheel',STEERING)])
    for tag, pos in pivots.items():
        children = [mesh(key+'_'+tag) for key in ('Tire','Rim','BrakeRotor','BrakeCaliper')]
        roots.append(len(doc['nodes']))
        doc['nodes'].append(dict(name='Wheel_'+tag,children=children,translation=pos.tolist()))
    buf.extend(b'\0'*(-len(buf)%4))
    doc['buffers'] = [dict(byteLength=len(buf))]
    data = json.dumps(doc, separators=(',',':'), allow_nan=False).encode()
    data += b' '*(-len(data)%4)
    with path.open('wb') as f:
        f.write(struct.pack('<4sIII4s',b'glTF',2,28+len(data)+len(buf),len(data),b'JSON'))
        f.write(data)
        f.write(struct.pack('<I4s',len(buf),b'BIN\0'))
        f.write(buf)
    return pivots, widths, source_tris


def validate(path):
    g, binary = decode(path)
    boxes = {}
    counts = collections.Counter()
    points = []
    for image in g['images']:
        assert 'uri' not in image and g['bufferViews'][image['bufferView']]['byteLength'] > 16
    assert len(g['images']) == 4 and any(m['name']=='BodyPaint' for m in g['materials'])

    def walk(i, parent):
        node = g['nodes'][i]
        offset = np.asarray(node.get('translation',[0,0,0])) + parent
        for child in node.get('children',[]):
            walk(child,offset)
        if 'mesh' not in node:
            assert len(node['children']) == 4
            return
        group = []
        for p in g['meshes'][node['mesh']]['primitives']:
            a = p['attributes']
            x = array(g,binary,a['POSITION']) + offset
            idx = array(g,binary,p['indices']).ravel()
            assert len(idx) and len(idx)%3==0 and idx.max() < len(x)
            for attr in ('NORMAL','TEXCOORD_0'):
                values = array(g,binary,a[attr])
                assert np.isfinite(values).all() and len(values)==len(x)
            counts[node['name']] += len(idx)//3
            group.append(x)
        xyz = np.concatenate(group)
        boxes[node['name']] = xyz.min(0),xyz.max(0)
        points.append(xyz)

    for i in g['scenes'][0]['nodes']:
        walk(i,np.zeros(3))
    xyz = np.concatenate(points)
    assert np.isfinite(xyz).all()
    lo, hi = xyz.min(0), xyz.max(0)
    print(lo,hi,hi-lo,counts)
    assert abs((hi-lo)[2] - LENGTH)<.0001 and abs(lo[1])<.0005
    assert np.allclose(lo[[0,2]],-hi[[0,2]],atol=.0001)
    assert counts['Body']>10000 and counts['SteeringWheel']>100
    for tag in TIRES:
        assert abs(boxes['Tire_'+tag][0][1])<1e-6
        for name in ('Rim','Tire','BrakeRotor','BrakeCaliper'):
            assert counts[name+'_'+tag]>0
    stats = dict(exported_tris=sum(counts.values()), exported_verts=len(xyz),
                 by_node=counts,glb_size_bytes=path.stat().st_size,embedded_images=len(g['images']))
    return lo,hi,stats,g


def main():
    STAGING.mkdir(parents=True, exist_ok=True)
    tmp = STAGING/'laferrari.glb'
    pivots,widths,tris = build(tmp)
    lo,hi,stats,g = validate(tmp)
    stats.update(source_tris=tris)
    dims = hi - lo
    data = dict(id='laferrari', display_name='Ferrari LaFerrari',source_asset=SOURCE.relative_to(ROOT).as_posix(),
                output_glb=OUT.relative_to(ROOT).as_posix(),attribution=g['asset']['extras'],
                coordinate_system=dict(gltf_forward='-Z',gltf_up='+Y',gltf_right='+X',units='meters',ground_y=0,centered_xz=True),
                dimensions_m=dict(width_x=dims[0],length_z=dims[2],height_y_roof=dims[1],height_y_total_with_antenna=dims[1],
                                  wheelbase_m=pivots['RL'][2]-pivots['FL'][2],front_track_m=2*pivots['FR'][0],
                                  rear_track_m=2*pivots['RR'][0]),
                bounds_gltf=dict(min=lo.tolist(),max=hi.tolist()),
                nodes=dict(body='Body',steering_wheel='SteeringWheel', wheels=['Wheel_'+tag for tag in TIRES],
                           wheel_children=['Tire','Rim','BrakeRotor','BrakeCaliper']),
                materials=dict(body_paint='BodyPaint',headlights=['HeadlightEmissive'],
                               taillights=[m['name'] for m in g['materials'] if m['name'].startswith('Taillight')],
                               glass=['WindshieldGlass','GlassLampLens'],all_materials=[m['name'] for m in g['materials']]),
                wheels={k:dict(center_gltf=v.tolist(),center_blender=[v[0],-v[2],v[1]],radius_m=v[1],
                               width_m=widths[k],ground_contact_y_gltf=0) for k,v in pivots.items()},
                camera_anchors_gltf=dict(chase=[0,2.25,6.28],hood=[0,.86,-1.04],cockpit=[-.3234,.935,.167],
                                         cinematic_offset=[5.4,3.2,5.4],look_height=.70),
                steering_wheel_center_gltf=STEERING.tolist(),interior_present=True,
                dashboard=dict(center_gltf=[-.3234,.730,-.569],width_m=.232,height_m=.088,tilt=.16),
                cockpit_clearance_option=dict(steering_wheel_scale=.83, steering_wheel_y_offset_m=-.078,
                                               steering_axis_slope=.30, display_center_gltf=[-.3234,.753,-.569],
                                               display_width_m=.246,display_height_m=.087, display_tilt=.16),
                lights_gltf=dict(headlamps=[[side*.792,.586,-1.68] for side in (-1,1)],
                                 taillights=[[side*.755,.6915,2.126] for side in (-1,1)],
                                 center_stop=[0,.254,2.351]),
                exhaust_tips_gltf=[[side*x,.3075,z,.048] for side in (-1,1) for x,z in ((.6395,2.222),(.7485,2.199))],
                geometry_stats=stats,sha256=hashlib.sha256(tmp.read_bytes()).hexdigest())
    meta = STAGING/'laferrari_metadata.json'
    meta.write_text(json.dumps(data,indent=2,allow_nan=False)+'\n',encoding='utf8')
    if '--stage-only' not in sys.argv:
        OUT.parent.mkdir(exist_ok=True,parents=True)
        tmp.replace(OUT)
        meta.replace(HERE/meta.name)
        print('Published', OUT)


if __name__=='__main__':
    main()

