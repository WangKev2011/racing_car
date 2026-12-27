#!/usr/bin/env node
// Convert the supplied replacement GLBs into UE-ready rig GLBs and generate
// ApexPartOffsets.inl / ApexReplacementHoods.inl.
//
// The supplied GLBs use glTF canonical axes: +X right, +Y up, -Z forward, ground y=0,
// meter units, named Wheel_FL/FR/RL/RR pivots and BodyPaint material. UE Interchange
// imports glTF as (X=gltf X, Y=gltf Z, Z=gltf Y), so this tool rotates every part to the
// project's UE canonical pose (nose +X, right +Y, up +Z in UE), centers each wheel mesh
// on its own pivot, and keeps the supplied PBR materials/textures byte-for-byte.
//
// Usage:
//   node prepare_replacement_cars.mjs [--only id,id]
import fs from 'node:fs';
import { weatherPoints } from './weather_points.mjs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const project = path.resolve(here, '..');
const vehiclesDir = path.join(project, 'SourceArt', 'Models', 'vehicles');
const outDir = path.join(project, 'Intermediate', 'ReplacementCars');
const sourceDir = path.join(project, 'Source', 'ApexInfinite');
const IDS = JSON.parse(fs.readFileSync(path.join(here, 'vehicle_ids.json'), 'utf8'));
const CORNER = { FL: 'FrontLeft', FR: 'FrontRight', RL: 'RearLeft', RR: 'RearRight' };
const WHEEL_NAME = {
  FL: 'WheelFrontLeft', FR: 'WheelFrontRight', RL: 'WheelRearLeft', RR: 'WheelRearRight',
};
const CALIPER_NAME = {
  FL: 'CaliperFrontLeft', FR: 'CaliperFrontRight', RL: 'CaliperRearLeft', RR: 'CaliperRearRight',
};

const COMPONENT = {
  5120: { size: 1, get: (v, o) => v.getInt8(o) },
  5121: { size: 1, get: (v, o) => v.getUint8(o) },
  5122: { size: 2, get: (v, o) => v.getInt16(o, true) },
  5123: { size: 2, get: (v, o) => v.getUint16(o, true) },
  5125: { size: 4, get: (v, o) => v.getUint32(o, true) },
  5126: { size: 4, get: (v, o) => v.getFloat32(o, true) },
};
const TYPE_COUNT = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4, MAT4: 16 };

function readGlb(file) {
  const data = fs.readFileSync(file);
  if (data.readUInt32LE(0) !== 0x46546c67) throw new Error('Not a GLB: ' + file);
  let offset = 12, json = null, bin = null;
  while (offset < data.length) {
    const len = data.readUInt32LE(offset);
    const type = data.readUInt32LE(offset + 4);
    const chunk = data.subarray(offset + 8, offset + 8 + len);
    if (type === 0x4e4f534a) json = JSON.parse(chunk.toString('utf8'));
    if (type === 0x004e4942) bin = Buffer.from(chunk);
    offset += 8 + len;
  }
  if (!json || !bin) throw new Error('Invalid GLB chunks: ' + file);
  return { json, bin };
}

function writeGlb(file, json, bin) {
  let jsonBuf = Buffer.from(JSON.stringify(json), 'utf8');
  while (jsonBuf.length % 4) jsonBuf = Buffer.concat([jsonBuf, Buffer.from(' ')]);
  let binBuf = bin;
  while (binBuf.length % 4) binBuf = Buffer.concat([binBuf, Buffer.from([0])]);
  const total = 12 + 8 + jsonBuf.length + 8 + binBuf.length;
  const out = Buffer.alloc(total);
  out.writeUInt32LE(0x46546c67, 0);
  out.writeUInt32LE(2, 4);
  out.writeUInt32LE(total, 8);
  out.writeUInt32LE(jsonBuf.length, 12);
  out.writeUInt32LE(0x4e4f534a, 16);
  jsonBuf.copy(out, 20);
  const bo = 20 + jsonBuf.length;
  out.writeUInt32LE(binBuf.length, bo);
  out.writeUInt32LE(0x004e4942, bo + 4);
  binBuf.copy(out, bo + 8);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, out);
}

function readAccessor(glb, index) {
  const acc = glb.json.accessors[index];
  if (acc.bufferView === undefined) throw new Error('Sparse accessor unsupported');
  const view = glb.json.bufferViews[acc.bufferView];
  const comp = COMPONENT[acc.componentType];
  const count = TYPE_COUNT[acc.type];
  const stride = view.byteStride || comp.size * count;
  const dv = new DataView(glb.bin.buffer, glb.bin.byteOffset, glb.bin.byteLength);
  const base = (view.byteOffset || 0) + (acc.byteOffset || 0);
  const out = new Array(acc.count);
  for (let i = 0; i < acc.count; ++i) {
    if (count === 1) {
      const raw = comp.get(dv, base + i * stride);
      out[i] = acc.normalized ? raw / (acc.componentType === 5121 ? 255 : 65535) : raw;
    } else {
      const row = new Array(count);
      for (let c = 0; c < count; ++c) {
        const raw = comp.get(dv, base + i * stride + c * comp.size);
        row[c] = acc.normalized ? raw / (acc.componentType === 5121 ? 255 : 65535) : raw;
      }
      out[i] = row;
    }
  }
  return out;
}

const identity = () => [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
function mul(a, b) {
  const o = new Array(16).fill(0);
  for (let c = 0; c < 4; ++c) for (let r = 0; r < 4; ++r)
    for (let k = 0; k < 4; ++k) o[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
  return o;
}
function nodeMatrix(node) {
  if (node.matrix) return node.matrix.slice();
  const t = node.translation || [0, 0, 0];
  const q = node.rotation || [0, 0, 0, 1];
  const s = node.scale || [1, 1, 1];
  const [x, y, z, w] = q;
  const x2 = x + x, y2 = y + y, z2 = z + z;
  const xx = x * x2, xy = x * y2, xz = x * z2;
  const yy = y * y2, yz = y * z2, zz = z * z2;
  const wx = w * x2, wy = w * y2, wz = w * z2;
  return [
    (1 - (yy + zz)) * s[0], (xy + wz) * s[0], (xz - wy) * s[0], 0,
    (xy - wz) * s[1], (1 - (xx + zz)) * s[1], (yz + wx) * s[1], 0,
    (xz + wy) * s[2], (yz - wx) * s[2], (1 - (xx + yy)) * s[2], 0,
    t[0], t[1], t[2], 1,
  ];
}
function transformPoint(m, p) {
  return [
    m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12],
    m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
    m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14],
  ];
}
function normalMatrix(m) {
  const a = m[0], b = m[4], c = m[8];
  const d = m[1], e = m[5], f = m[9];
  const g = m[2], h = m[6], i = m[10];
  const A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
  const det = a * A + b * B + c * C;
  if (Math.abs(det) < 1e-12) return [1, 0, 0, 0, 1, 0, 0, 0, 1];
  // inverse transpose = cofactor matrix / det
  return [
    A / det, B / det, C / det,
    -(b * i - c * h) / det, (a * i - c * g) / det, -(a * h - b * g) / det,
    (b * f - c * e) / det, -(a * f - c * d) / det, (a * e - b * d) / det,
  ];
}
function applyNormal(nm, n) {
  const x = nm[0] * n[0] + nm[1] * n[1] + nm[2] * n[2];
  const y = nm[3] * n[0] + nm[4] * n[1] + nm[5] * n[2];
  const z = nm[6] * n[0] + nm[7] * n[1] + nm[8] * n[2];
  const l = Math.hypot(x, y, z) || 1;
  return [x / l, y / l, z / l];
}

// Source glTF (-Z forward, +Y up, +X right) -> project glTF (+X forward, +Y up, +Z right).
// After UE Interchange's (X, Z, Y) import this becomes UE local (X forward, Y right, Z up).
const toProjectAxes = (p) => [-p[2], p[1], p[0]];
const toUeCm = (p) => [-p[2] * 100, p[0] * 100, p[1] * 100];

function bbox(points) {
  const min = [Infinity, Infinity, Infinity], max = [-Infinity, -Infinity, -Infinity];
  for (const p of points) for (let i = 0; i < 3; ++i) {
    if (p[i] < min[i]) min[i] = p[i];
    if (p[i] > max[i]) max[i] = p[i];
  }
  return { min, max };
}

function cornerFromName(name) {
  if (!name) return null;
  const m = String(name).toLowerCase().match(/wheel_(fl|fr|rl|rr|lf|rf|lr)(?=$|_)/);
  if (!m) return null;
  const map = { fl: 'FL', fr: 'FR', rl: 'RL', rr: 'RR', lf: 'FL', rf: 'FR', lr: 'RL' };
  return map[m[1]] || null;
}

function loadSource(file) {
  const glb = readGlb(file);
  const j = glb.json;
  const scene = j.scenes?.[j.scene ?? 0];
  const nodes = j.nodes || [];
  const pivots = {};
  const steeringOrigins = [];
  const primitives = [];
  const walk = (idx, parent, pathNames) => {
    const node = nodes[idx];
    const name = node.name || '';
    const world = mul(parent, nodeMatrix(node));
    const path2 = [...pathNames, name];
    const corner = cornerFromName(name);
    if (corner && /^wheel_(fl|fr|rl|rr)$/i.test(name)) {
      pivots[corner.toUpperCase()] = { world, p: [world[12], world[13], world[14]], name };
    }
    if (node.mesh !== undefined) {
      const mesh = j.meshes[node.mesh];
      const nm = normalMatrix(world);
      for (const prim of mesh.primitives || []) {
        if ((prim.mode ?? 4) !== 4) continue;
        const srcPos = readAccessor(glb, prim.attributes.POSITION);
        const positions = srcPos.map((p) => transformPoint(world, p));
        const normals = prim.attributes.NORMAL !== undefined
          ? readAccessor(glb, prim.attributes.NORMAL).map((n) => applyNormal(nm, n)) : null;
        const uv0 = prim.attributes.TEXCOORD_0 !== undefined ? readAccessor(glb, prim.attributes.TEXCOORD_0) : null;
        const uv1 = prim.attributes.TEXCOORD_1 !== undefined ? readAccessor(glb, prim.attributes.TEXCOORD_1) : null;
        const color0 = prim.attributes.COLOR_0 !== undefined ? readAccessor(glb, prim.attributes.COLOR_0) : null;
        let tangents = null;
        if (prim.attributes.TANGENT !== undefined) {
          tangents = readAccessor(glb, prim.attributes.TANGENT).map((t) => {
            const r = toProjectAxes(applyNormal(nm, t.slice(0, 3)));
            return [r[0], r[1], r[2], t[3]];
          });
        }
        const indices = prim.indices !== undefined
          ? readAccessor(glb, prim.indices)
          : Array.from({ length: positions.length }, (_, i) => i);
        primitives.push({
          nodeIndex: idx, nodeName: name, pathNames: path2, world,
          positions, normals, uv0, uv1, color0, tangents, indices,
          material: prim.material, materialName: j.materials?.[prim.material]?.name,
          srcPos,
        });
      }
    }
    for (const child of node.children || []) walk(child, world, path2);
  };
  for (const root of scene?.nodes || []) walk(root, identity(), []);
  return { glb, pivots, primitives };
}

// Weld vertices by world position for connected-component wheel splitting.
function splitEmbeddedWheels(primitives, pivots) {
  const parent = new Map();
  const find = (x) => {
    let r = x;
    while (parent.get(r) !== r) r = parent.get(r);
    while (parent.get(x) !== r) { const n = parent.get(x); parent.set(x, r); x = n; }
    return r;
  };
  const union = (a, b) => {
    const ra = find(a), rb = find(b);
    if (ra !== rb) parent.set(ra, rb);
  };
  const keyOf = (p) => `${Math.round(p[0] * 1e4)},${Math.round(p[1] * 1e4)},${Math.round(p[2] * 1e4)}`;
  const triangles = [];
  for (let pi = 0; pi < primitives.length; ++pi) {
    const prim = primitives[pi];
    for (let t = 0; t < prim.indices.length; t += 3) {
      const a = prim.indices[t], b = prim.indices[t + 1], c = prim.indices[t + 2];
      const ka = keyOf(prim.positions[a]), kb = keyOf(prim.positions[b]), kc = keyOf(prim.positions[c]);
      for (const k of [ka, kb, kc]) if (!parent.has(k)) parent.set(k, k);
      union(ka, kb); union(ka, kc);
      triangles.push({ pi, tri: t / 3, a, b, c, root: ka });
    }
  }
  // Resolve root keys after all unions.
  const comps = new Map();
  for (const tr of triangles) {
    const root = find(tr.root);
    if (!comps.has(root)) comps.set(root, []);
    comps.get(root).push(tr);
  }
  const cornerNames = Object.keys(pivots);
  const assignment = new Map(); // `${pi}:${tri}` -> corner
  for (const [root, tris] of comps) {
    let best = null;
    for (const corner of cornerNames) {
      const pivot = pivots[corner].p;
      const R = Math.max(pivot[1], 0.18);
      const tolX = 0.72 * R;
      const rad = 1.10 * R;
      let inside = true;
      for (const tr of tris) {
        const prim = primitives[tr.pi];
        for (const vi of [tr.a, tr.b, tr.c]) {
          const p = prim.positions[vi];
          const r = Math.hypot(p[1] - pivot[1], p[2] - pivot[2]);
          if (Math.abs(p[0] - pivot[0]) > tolX || r > rad) { inside = false; break; }
        }
        if (!inside) break;
      }
      if (inside) {
        const d = Math.hypot(pivot[0], pivot[2]);
        if (!best || d < best.d) best = { corner, d };
      }
    }
    if (best) {
      for (const tr of tris) assignment.set(`${tr.pi}:${tr.tri}`, best.corner);
    }
  }
  return assignment;
}

function buildVehicle(id) {
  const srcFile = path.join(vehiclesDir, id + '.glb');
  if (!fs.existsSync(srcFile)) throw new Error('Missing ' + srcFile);
  const { glb, pivots, primitives } = loadSource(srcFile);
  for (const corner of ['FL', 'FR', 'RL', 'RR'])
    if (!pivots[corner]) throw new Error(`${id}: missing Wheel_${corner} pivot`);

  // Validate canonical source bounds: metric car sized, ground at y=0, centered.
  const allPts = primitives.flatMap((p) => p.positions);
  const sb = bbox(allPts);
  const size = sb.max.map((v, i) => v - sb.min[i]);
  if (size[2] < 3.4 || size[2] > 5.8 || size[0] < 1.4 || size[0] > 2.6 ||
      Math.abs(sb.min[1]) > 0.08 || size[1] < 0.9 || size[1] > 2.1) {
    throw new Error(`${id}: source bounds are not canonical metric ground-y=0 car: min=${sb.min.map(v=>v.toFixed(3))} size=${size.map(v=>v.toFixed(3))}`);
  }

  // Material selection: the supplied body paint material must be named BodyPaint.
  let bpIndex = glb.json.materials?.findIndex((m) => /^bodypaint$/i.test(m.name || '')) ?? -1;
  if (bpIndex < 0) {
    bpIndex = glb.json.materials?.findIndex((m) => /bodypaint|carrosserie|carosserie|carpaint/i.test(m.name || '')) ?? -1;
  }
  if (bpIndex < 0 && glb.json.materials?.length) bpIndex = 0;
  if (bpIndex < 0) throw new Error(id + ': no materials');
  const materials = (glb.json.materials || []).map((m) => ({ ...m }));
  materials[bpIndex] = { ...materials[bpIndex], name: 'BodyPaint' };

  const partTris = new Map(); // partName -> Map(primIndex -> Map(material -> triangle index list))
  const addTri = (part, primIndex, triIndex, materialIndex) => {
    if (!partTris.has(part)) partTris.set(part, new Map());
    const pm = partTris.get(part);
    if (!pm.has(primIndex)) pm.set(primIndex, new Map());
    const mats = pm.get(primIndex);
    if (!mats.has(materialIndex)) mats.set(materialIndex, []);
    mats.get(materialIndex).push(triIndex);
  };

  const unassigned = [];
  for (let pi = 0; pi < primitives.length; ++pi) {
    const prim = primitives[pi];
    const names = prim.pathNames.join('/').toLowerCase();
    const isSteering = /steeringwheel|steering_wheel|(?:^|\/)steering(?:\/|$)/.test(names);
    let corner = null;
    for (const n of prim.pathNames) {
      const c = cornerFromName(n);
      if (c) { corner = c; break; }
    }
    // Prefer a wheel corner suffix from the node name itself/parent chain.
    if (!corner) {
      const m = names.match(/wheel_(fl|fr|rl|rr)(?=$|[\/_])/i);
      if (m) corner = m[1].toUpperCase();
    }
    if (corner) {
      const isCaliper = /caliper/i.test(names);
      const part = isCaliper ? CALIPER_NAME[corner] : WHEEL_NAME[corner];
      for (let t = 0; t < prim.indices.length; t += 3)
        addTri(part, pi, t / 3, prim.material);
    } else if (isSteering) {
      for (let t = 0; t < prim.indices.length; t += 3)
        addTri('Steering', pi, t / 3, prim.material);
    } else {
      unassigned.push(pi);
    }
  }
  // Keep the authored hierarchy authoritative. A spatial search can otherwise
  // attach stationary wheel arches and painted panels to an already rigged tire.
  const completeRig = Object.values(WHEEL_NAME).every(name => partTris.has(name));
  const assignment = completeRig ? new Map() :
    splitEmbeddedWheels(unassigned.map(pi => primitives[pi]), pivots);
  for (let localPi = 0; localPi < unassigned.length; ++localPi) {
    const pi = unassigned[localPi];
    const prim = primitives[pi];
    for (let t = 0, tri = 0; t < prim.indices.length; t += 3, ++tri) {
      const corner = assignment.get(`${localPi}:${tri}`);
      addTri(corner ? WHEEL_NAME[corner] : 'Body', pi, tri, prim.material);
    }
  }
  // Combined full-car mesh (body + wheels + steering/calipers in car coordinates),
  // used by ApexCar for derived bounds/scale and as the legacy combined asset path.
  for (let pi = 0; pi < primitives.length; ++pi) {
    const prim = primitives[pi];
    for (let t = 0, tri = 0; t < prim.indices.length; t += 3, ++tri)
      addTri('Combined', pi, tri, prim.material);
  }

  // Part origin in source space.
  const findSteeringOrigin = () => {
    for (const prim of primitives) {
      const names = prim.pathNames.join('/').toLowerCase();
      if (/steeringwheel|steering_wheel|(?:^|\/)steering(?:\/|$)/.test(names))
        return [prim.world[12], prim.world[13], prim.world[14]];
    }
    return [0, 0, 0];
  };
  const steeringOrigin = findSteeringOrigin();
  const CORNER_BY_SIDE = {
    FrontLeft: 'FL', FrontRight: 'FR', RearLeft: 'RL', RearRight: 'RR',
  };
  const originFor = (part) => {
    if (part === 'Steering') return steeringOrigin;
    if (part.startsWith('Wheel')) {
      const corner = CORNER_BY_SIDE[part.slice('Wheel'.length)];
      if (corner) return pivots[corner].p;
    }
    if (part.startsWith('Caliper')) {
      const corner = CORNER_BY_SIDE[part.slice('Caliper'.length)];
      if (corner) return pivots[corner].p;
    }
    return [0, 0, 0];
  };

  const newBufferViews = [];
  const newAccessors = [];
  const extraChunks = [];
  let extraLen = 0;
  const align4 = () => { while (extraLen % 4) { extraChunks.push(Buffer.from([0])); ++extraLen; } };
  const appendView = (buf, target) => {
    align4();
    newBufferViews.push({ buffer: 0, byteOffset: glb.bin.length + extraLen, byteLength: buf.length, target });
    extraChunks.push(buf);
    extraLen += buf.length;
    return (glb.json.bufferViews || []).length + newBufferViews.length - 1;
  };
  const addFloatAccessor = (values, type, compCount, withBounds) => {
    const buf = Buffer.alloc(values.length * compCount * 4);
    const dv = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
    for (let i = 0; i < values.length; ++i)
      for (let c = 0; c < compCount; ++c) dv.setFloat32((i * compCount + c) * 4, values[i][c], true);
    const view = appendView(buf, 34962);
    const acc = { bufferView: view, componentType: 5126, count: values.length, type };
    if (withBounds) {
      const mn = [Infinity, Infinity, Infinity], mx = [-Infinity, -Infinity, -Infinity];
      for (const p of values) for (let c = 0; c < 3; ++c) {
        if (p[c] < mn[c]) mn[c] = p[c];
        if (p[c] > mx[c]) mx[c] = p[c];
      }
      acc.min = mn; acc.max = mx;
    }
    newAccessors.push(acc);
    return glb.json.accessors.length + newAccessors.length - 1;
  };
  const addIndexAccessor = (indices) => {
    const buf = Buffer.alloc(indices.length * 4);
    for (let i = 0; i < indices.length; ++i) buf.writeUInt32LE(indices[i], i * 4);
    const view = appendView(buf, 34963);
    newAccessors.push({ bufferView: view, componentType: 5125, count: indices.length, type: 'SCALAR' });
    return glb.json.accessors.length + newAccessors.length - 1;
  };

  // Output order: Body, Steering, wheels, calipers.
  const partOrder = ['Body', 'Steering', ...Object.values(WHEEL_NAME), ...Object.values(CALIPER_NAME), 'Combined']
    .filter((p) => partTris.has(p));
  const newMeshes = [], newNodes = [], partInfo = [];
  const bodyPaintTrisUe = [];
  for (const part of partOrder) {
    const pm = partTris.get(part);
    const origin = originFor(part);
    const originOld = toProjectAxes(origin);
    const byMaterial = new Map();
    for (const [pi, mats] of pm) {
      const prim = primitives[pi];
      for (const [mat, tris] of mats) {
        if (!byMaterial.has(mat)) byMaterial.set(mat, []);
        for (const tri of tris) byMaterial.get(mat).push({ prim, tri });
      }
    }
    const meshPrims = [];
    const partPts = [];
    let triCount = 0;
    const matNames = [];
    for (const [mat, list] of byMaterial) {
      const vertMap = new Map();
      const positions = [], normals = [], uv0 = [], uv1 = [], colors = [], tangents = [], indices = [];
      const hasN = list.every((e) => e.prim.normals);
      const hasUv = list.every((e) => e.prim.uv0);
      const hasUv1 = list.every((e) => e.prim.uv1);
      const hasCol = list.every((e) => e.prim.color0);
      const hasTan = list.every((e) => e.prim.tangents);
      for (const { prim, tri } of list) {
        if (part === 'Body' && mat === bpIndex) {
          for (let k = 0; k < 3; ++k)
            bodyPaintTrisUe.push(toUeCm(prim.positions[prim.indices[tri * 3 + k]]));
        }
        for (let k = 0; k < 3; ++k) {
          const vi = prim.indices[tri * 3 + k];
          const key = prim.nodeIndex + ':' + vi;
          let out = vertMap.get(key);
          if (out === undefined) {
            out = positions.length;
            vertMap.set(key, out);
            const src = prim.positions[vi];
            const ro = toProjectAxes(src);
            const pos = [ro[0] - originOld[0], ro[1] - originOld[1], ro[2] - originOld[2]];
            positions.push(pos);
            partPts.push(pos);
            if (hasN) normals.push(toProjectAxes(prim.normals[vi]));
            if (hasUv) uv0.push(prim.uv0[vi]);
            if (hasUv1) uv1.push(prim.uv1[vi]);
            if (hasCol) colors.push(prim.color0[vi]);
            if (hasTan) tangents.push(prim.tangents[vi]);
          }
          indices.push(out);
        }
      }
      triCount += list.length;
      const attrs = { POSITION: addFloatAccessor(positions, 'VEC3', 3, true) };
      if (hasN) attrs.NORMAL = addFloatAccessor(normals, 'VEC3', 3, false);
      if (hasUv) attrs.TEXCOORD_0 = addFloatAccessor(uv0, 'VEC2', 2, false);
      if (hasUv1) attrs.TEXCOORD_1 = addFloatAccessor(uv1, 'VEC2', 2, false);
      if (hasCol) attrs.COLOR_0 = addFloatAccessor(colors, 'VEC4', 4, false);
      if (hasTan) attrs.TANGENT = addFloatAccessor(tangents, 'VEC4', 4, false);
      meshPrims.push({
        attributes: attrs, indices: addIndexAccessor(indices), material: mat, mode: 4,
      });
      matNames.push(materials[mat]?.name || String(mat));
    }
    const nodeName = part === 'Combined' ? 'SM_' + id : part;
    const meshIndex = newMeshes.length;
    newMeshes.push({ name: nodeName, primitives: meshPrims });
    newNodes.push({ name: nodeName, mesh: meshIndex });
    const pivotUe = toUeCm(origin);
    partInfo.push({
      name: nodeName, role: part === 'Combined' ? 'combined' : 'rig',
      pivot_ue_cm: pivotUe.map((v) => +v.toFixed(5)),
      triangles: triCount, material_names: matNames,
      bounds_ue_cm: (() => { const pb = bbox(partPts); return [pb.min, pb.max]; })(),
    });
  }

  const totalBin = Buffer.concat([glb.bin, ...extraChunks]);
  const outJson = {
    asset: { version: '2.0', generator: 'ApexInfinite replacement_glb_tool' },
    scene: 0,
    scenes: [{ name: 'Scene', nodes: newNodes.map((_, i) => i) }],
    nodes: newNodes,
    meshes: newMeshes,
    materials,
    textures: glb.json.textures,
    images: glb.json.images,
    samplers: glb.json.samplers,
    buffers: [{ byteLength: totalBin.length }],
    bufferViews: [...(glb.json.bufferViews || []), ...newBufferViews],
    accessors: [...(glb.json.accessors || []), ...newAccessors],
  };
  if (glb.json.extensionsUsed) outJson.extensionsUsed = glb.json.extensionsUsed;
  if (glb.json.extensionsRequired) outJson.extensionsRequired = glb.json.extensionsRequired;
  if (outJson.textures === undefined) delete outJson.textures;
  if (outJson.images === undefined) delete outJson.images;
  if (outJson.samplers === undefined) delete outJson.samplers;
  const outGlb = path.join(outDir, id + '_rig.glb');
  writeGlb(outGlb, outJson, totalBin);
  const info = {
    id, source: srcFile, output: outGlb,
    source_bounds_m: { min: sb.min.map((v) => +v.toFixed(4)), size: size.map((v) => +v.toFixed(4)) },
    body_paint_material_index: bpIndex,
    parts: partInfo,
    wheel_pivots_ue_cm: Object.fromEntries(Object.entries(pivots).map(([k, v]) => [k, toUeCm(v.p).map((x) => +x.toFixed(5))])),
    body_paint_triangles_ue_cm: bodyPaintTrisUe,
  };
  return info;
}

// Generate the 17 x 9 hood height table from the BodyPaint mesh (UE local cm).
function generateHood(info) {
  const tris = info.body_paint_triangles_ue_cm;
  if (!tris.length) throw new Error(info.id + ': no BodyPaint triangles for hood');
  const bb = bbox(tris);
  const frontAxle = info.wheel_pivots_ue_cm.FL[0];
  // RearX/FrontX are forward distances (UE cm) along the car.
  const noseX = bb.max[0];
  let FrontX = Math.round(noseX - 38);
  let RearX = Math.round(frontAxle - 22);
  if (FrontX - RearX < 45) RearX = Math.round(FrontX - 55);
  let halfWidth = Math.round(Math.min(40, 0.36 * Math.max(Math.abs(bb.min[1]), Math.abs(bb.max[1]))));
  // 2D spatial grid for triangle lookup.
  const cell = 8; // cm
  const grid = new Map();
  const cellKey = (x, y) => `${Math.floor(x / cell)},${Math.floor(y / cell)}`;
  for (let ti = 0; ti < tris.length; ti += 3) {
    const a = tris[ti], b = tris[ti + 1], c = tris[ti + 2];
    const xs = [a[0], b[0], c[0]], ys = [a[1], b[1], c[1]];
    const x0 = Math.floor((Math.min(...xs) - 4) / cell), x1 = Math.floor((Math.max(...xs) + 4) / cell);
    const y0 = Math.floor((Math.min(...ys) - 4) / cell), y1 = Math.floor((Math.max(...ys) + 4) / cell);
    for (let gx = x0; gx <= x1; ++gx) for (let gy = y0; gy <= y1; ++gy) {
      const k = gx + ',' + gy;
      if (!grid.has(k)) grid.set(k, []);
      grid.get(k).push(ti);
    }
  }
  // Closest-point Z on triangle in XY plane.
  const triClosest = (a, b, c, x, y) => {
    const ax = a[0], ay = a[1], bx = b[0], by = b[1], cx = c[0], cy = c[1];
    const v0x = bx - ax, v0y = by - ay, v1x = cx - ax, v1y = cy - ay;
    const v2x = x - ax, v2y = y - ay;
    const den = v0x * v1y - v1x * v0y;
    if (Math.abs(den) < 1e-9) return null;
    const u = (v2x * v1y - v1x * v2y) / den;
    const v = (v0x * v2y - v2x * v0y) / den;
    const inside = u >= 0 && v >= 0 && u + v <= 1;
    if (inside) {
      return { dist: 0, z: a[2] + (b[2] - a[2]) * u + (c[2] - a[2]) * v };
    }
    let bestD = Infinity, bestZ = 0;
    const edges = [[a, b], [b, c], [c, a]];
    for (const [p, q] of edges) {
      const ex = q[0] - p[0], ey = q[1] - p[1];
      const ll = ex * ex + ey * ey;
      let t = ll > 0 ? ((x - p[0]) * ex + (y - p[1]) * ey) / ll : 0;
      t = Math.max(0, Math.min(1, t));
      const px = p[0] + ex * t, py = p[1] + ey * t;
      const d = Math.hypot(x - px, y - py);
      if (d < bestD) { bestD = d; bestZ = p[2] + (q[2] - p[2]) * t; }
    }
    return { dist: bestD, z: bestZ };
  };
  const sample = (x, y, radius) => {
    let best = -Infinity;
    const x0 = Math.floor((x - radius) / cell), x1 = Math.floor((x + radius) / cell);
    const y0 = Math.floor((y - radius) / cell), y1 = Math.floor((y + radius) / cell);
    const seen = new Set();
    for (let gx = x0; gx <= x1; ++gx) for (let gy = y0; gy <= y1; ++gy) {
      const list = grid.get(gx + ',' + gy);
      if (!list) continue;
      for (const ti of list) {
        if (seen.has(ti)) continue;
        seen.add(ti);
        const r = triClosest(tris[ti], tris[ti + 1], tris[ti + 2], x, y);
        if (r && r.dist <= radius && r.z > best) best = r.z;
      }
    }
    return best;
  };
  const sampleMaybe = (x, y) => {
    let best = -Infinity;
    for (const radius of [1.5, 3, 6, 12, 22, 32]) {
      const s = sample(x, y, radius);
      if (s > -Infinity) { best = Math.max(best, s); break; }
    }
    return best > -Infinity ? best : null;
  };
  // The generic region works for the AMG/Porsche hoods. For low supercars the
  // windshield base can sit ahead of the front axle or the paint material can
  // include inner/lower panels, so detect the frontmost contiguous outer panel
  // and shrink the half width until the painted surface is fully covered.
  const regionStats = (rx, fx, hw, radius) => {
    let total = 0, hit = 0, minZ = Infinity, maxZ = -Infinity;
    for (let row = 0; row < 17; ++row) {
      const t = row / 16, x = rx + (fx - rx) * t;
      for (const y of [0, hw * 0.5, hw, -hw * 0.5, -hw]) {
        total++;
        const z = sample(x, y, radius);
        if (z > -Infinity) {
          hit++;
          if (Math.abs(y) < 0.01) { minZ = Math.min(minZ, z); maxZ = Math.max(maxZ, z); }
        }
      }
    }
    return { ratio: total ? hit / total : 0, spread: maxZ - minZ };
  };
  const initial = regionStats(RearX, FrontX, halfWidth, 8);
  if (initial.ratio < 0.85 || initial.spread > 38 || initial.spread < 0) {
    // Frontmost contiguous centerline paint run, scanning back from the nose.
    let runFront = null, runRear = null, lastX = null, prevZ = null;
    for (let x = Math.floor(noseX - 2); x >= Math.floor(frontAxle - 70); x -= 2) {
      const z = sample(x, 0, 4);
      if (z > -Infinity) {
        if (runFront !== null && prevZ !== null && Math.abs(z - prevZ) > 8) break;
        if (runFront === null) runFront = x;
        runRear = x;
        lastX = x;
        prevZ = z;
      } else if (runFront !== null && lastX !== null && lastX - x > 6) {
        break;
      }
    }
    if (runFront !== null && runFront - runRear >= 22) {
      FrontX = Math.round(runFront - 4);
      RearX = Math.round(runRear + 2);
      let chosenHw = null;
      for (const hw of [halfWidth, halfWidth - 4, halfWidth - 8, halfWidth - 12, 28, 24, 20, 16]) {
        if (hw < 14) break;
        const st = regionStats(RearX, FrontX, hw, 8);
        if (st.ratio >= 0.85 && st.spread <= 38) { chosenHw = hw; break; }
      }
      halfWidth = chosenHw ?? Math.min(halfWidth, 20);
    }
  }
  // Trim any low leading stations (inner floor/splitter panels in the paint list).
  for (let iter = 0; iter < 8; ++iter) {
    const vals = [];
    for (let row = 0; row < 17; ++row) {
      const t = row / 16, x = RearX + (FrontX - RearX) * t;
      vals.push(sampleMaybe(x, 0));
    }
    const valid = vals.filter((v) => v !== null);
    if (!valid.length) break;
    const ref = Math.max(...valid);
    let start = 0;
    while (start < 15 && (vals[start] === null || vals[start] < ref * 0.45)) start++;
    if (start === 0) break;
    const nextRear = Math.round(RearX + (FrontX - RearX) * start / 16);
    if (FrontX - nextRear < 25) break;
    RearX = nextRear;
  }
  const gridHeights = [];
  for (let row = 0; row < 17; ++row) {
    const t = row / 16, x = RearX + (FrontX - RearX) * t;
    const line = [];
    for (let col = 0; col < 9; ++col) {
      const y = halfWidth * (col / 8);
      const zr = sampleMaybe(x, y);
      const zl = y > 0.01 ? sampleMaybe(x, -y) : zr;
      if (zr === null && zl === null) line.push(null);
      else line.push(Math.max(zr ?? -Infinity, zl ?? -Infinity));
    }
    gridHeights.push(line);
  }
  // Fill rare cutout/vent misses from the nearest sampled cell in the grid.
  for (let pass = 0; pass < 4; ++pass) {
    for (let row = 0; row < 17; ++row) for (let col = 0; col < 9; ++col) {
      if (gridHeights[row][col] !== null) continue;
      let best = null, bestDist = Infinity;
      for (let r = 0; r < 17; ++r) for (let c = 0; c < 9; ++c) {
        const v = gridHeights[r][c];
        if (v === null) continue;
        const d = Math.hypot((r - row) * (FrontX - RearX) / 16, (c - col) * halfWidth / 8);
        if (d < bestDist) { bestDist = d; best = v; }
      }
      if (best !== null) gridHeights[row][col] = best;
    }
  }
  const rows = [];
  for (let row = 0; row < 17; ++row)
    rows.push(gridHeights[row].map((z) => Math.round((z ?? 0) * 100)));
  return {
    id: info.id, shell: `SM_${info.id}_shell`, rear_x: RearX, front_x: FrontX,
    half_width: halfWidth, depth_bias: 0.12, rows,
    source_bb: bb,
  };
}

function round5(v) { return Number(Number(v).toFixed(5)); }

function writeIncludes(vehicles) {
  const offsets = vehicles.map((info) => {
    const lines = [];
    for (const part of info.parts) {
      if (part.name === 'Body' || part.role === 'combined') continue;
      const [x, y, z] = part.pivot_ue_cm;
      lines.push(`    {TEXT("${part.name}"), FVector(${round5(x)}, ${round5(y)}, ${round5(z)})},`);
    }
    return '  {\n' + lines.join('\n') + '\n  },';
  });
  fs.writeFileSync(path.join(sourceDir, 'ApexPartOffsets.inl'),
    '// Generated by Unreal/ApexInfinite/Tools/prepare_replacement_cars.mjs from Unreal/ApexInfinite/SourceArt/Models/vehicles/*.glb.\n' +
    '// Coordinates are in body-local UE centimetres (X forward, Y right, Z up).\n' +
    offsets.join('\n') + '\n');
  const hoodBlocks = vehicles.map((info) => {
    const h = info.hood;
    const rows = h.rows.map((r) => '            {' + r.join(', ') + '},').join('\n');
    return `    {TEXT("${h.shell}"), ${h.rear_x}, ${h.front_x}, ${h.half_width}, ${h.depth_bias.toFixed(2)},\n        {\n${rows}\n        }\n    },`;
  });
  fs.writeFileSync(path.join(sourceDir, 'ApexReplacementHoods.inl'),
    '// Generated by Unreal/ApexInfinite/Tools/prepare_replacement_cars.mjs from Unreal/ApexInfinite/SourceArt/Models/vehicles/*.glb.\n' +
    '// Body-local centimetres: rear/front along +X, half width along +Y, heights in 0.01 cm.\n' +
    hoodBlocks.join('\n') + '\n');
  return hoodBlocks.length;
}

function main() {
  if (process.argv.includes('--weather')) {
    const rows = IDS.map(id => {
      const {primitives} = loadSource(path.join(vehiclesDir, id + '.glb'));
      return weatherPoints(id, primitives, toUeCm);
    });
    fs.writeFileSync(path.join(sourceDir, 'ApexWeatherPoints.inl'),
      '// Generated by Tools/prepare_replacement_cars.mjs --weather. Body-local cm and surface normals.\n' +
      rows.join('\n') + '\n');
    return;
  }
  const onlyArg = process.argv.indexOf('--only');
  const only = onlyArg >= 0 ? process.argv[onlyArg + 1].split(',') : IDS;
  if (only.some(id => !IDS.includes(id)) || new Set(only).size !== only.length) throw new Error('Invalid or repeated vehicle ID');
  const results = [];
  for (const id of IDS) {
    if (!only.includes(id)) continue;
    const info = buildVehicle(id);
    const h = generateHood(info);
    if (process.argv.includes('--hood-debug')) {
      const flat = h.rows.flat();
      console.log(`${id}: hood rear=${h.rear_x} front=${h.front_x} half=${h.half_width} hmin=${Math.min(...flat)} hmax=${Math.max(...flat)} paintBB=${JSON.stringify(h.source_bb)}`);
      console.log(h.rows.map((r) => '  ' + r.join(',')).join('\n'));
    }
    delete info.body_paint_triangles_ue_cm;
    fs.writeFileSync(path.join(outDir, id + '_parts.json'), JSON.stringify(info, null, 2));
    console.log(`${id}: import-ready ${path.basename(info.output)} parts=${info.parts.map((p) => p.name + ':' + p.triangles).join(', ')}`);
    results.push({parts: info.parts, hood: h});
  }
  if (only.length === IDS.length && IDS.every((id) => only.includes(id))) {
    writeIncludes(results);
    console.log('Generated ApexPartOffsets.inl and ApexReplacementHoods.inl');
  }
}

main();
