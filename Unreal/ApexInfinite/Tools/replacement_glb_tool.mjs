#!/usr/bin/env node
// Read-only inspection of supplied vehicle GLBs.
// Usage:
//   node replacement_glb_tool.mjs inspect Unreal/ApexInfinite/SourceArt/Models/vehicles/divo.glb
//   node replacement_glb_tool.mjs inspect utopia
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const project = path.resolve(here, '..');
const vehiclesDir = path.join(project, 'SourceArt', 'Models', 'vehicles');
const IDS = JSON.parse(fs.readFileSync(path.join(here, 'vehicle_ids.json'), 'utf8'));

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
    if (type === 0x004e4942) bin = new DataView(chunk.buffer, chunk.byteOffset, chunk.byteLength);
    offset += 8 + len;
  }
  return { json, bin };
}

function readAccessor(glb, index) {
  const acc = glb.json.accessors[index];
  const view = glb.json.bufferViews[acc.bufferView];
  const comp = COMPONENT[acc.componentType];
  const count = TYPE_COUNT[acc.type];
  const stride = view.byteStride || comp.size * count;
  const base = (view.byteOffset || 0) + (acc.byteOffset || 0);
  const out = new Array(acc.count);
  for (let i = 0; i < acc.count; ++i) {
    const row = new Array(count);
    for (let c = 0; c < count; ++c) {
      const raw = comp.get(glb.bin, base + i * stride + c * comp.size);
      row[c] = acc.normalized ? raw / (acc.componentType === 5121 ? 255 : 65535) : raw;
    }
    out[i] = count === 1 ? row[0] : row;
  }
  return out;
}

const matIdentity = () => [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1];
function mul(a, b) {
  const o = new Array(16).fill(0);
  for (let c = 0; c < 4; ++c) for (let r = 0; r < 4; ++r)
    for (let k = 0; k < 4; ++k) o[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
  return o;
}
function transformPoint(m, p) {
  const [x, y, z] = p;
  return [
    m[0] * x + m[4] * y + m[8] * z + m[12],
    m[1] * x + m[5] * y + m[9] * z + m[13],
    m[2] * x + m[6] * y + m[10] * z + m[14],
  ];
}
function nodeMatrix(node) {
  if (node.matrix) return node.matrix;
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

function loadVehicle(file) {
  const glb = readGlb(file);
  const meshes = [];
  const scene = glb.json.scenes?.[glb.json.scene ?? 0];
  const walk = (nodeIndex, parent) => {
    const node = glb.json.nodes[nodeIndex];
    const world = mul(parent, nodeMatrix(node));
    if (node.mesh !== undefined) {
      const mesh = glb.json.meshes[node.mesh];
      const primitives = [];
      for (let pi = 0; pi < (mesh.primitives || []).length; ++pi) {
        const prim = mesh.primitives[pi];
        if ((prim.mode ?? 4) !== 4) continue;
        const rawPos = readAccessor(glb, prim.attributes.POSITION);
        const positions = rawPos.map((p) => transformPoint(world, p));
        let indices;
        if (prim.indices !== undefined) indices = readAccessor(glb, prim.indices);
        else indices = Array.from({ length: positions.length }, (_, i) => i);
        const matIndex = prim.material;
        const material = matIndex !== undefined ? glb.json.materials?.[matIndex]?.name : undefined;
        primitives.push({ positions, indices, material, matIndex });
      }
      meshes.push({
        nodeIndex, name: node.name || mesh.name || `mesh_${nodeIndex}`,
        translation: [world[12], world[13], world[14]], world, primitives,
      });
    }
    for (const child of node.children || []) walk(child, world);
  };
  for (const root of scene?.nodes || []) walk(root, matIdentity());
  return { glb, meshes };
}

function bounds(points) {
  const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
  for (const p of points) for (let i = 0; i < 3; ++i) { lo[i] = Math.min(lo[i], p[i]); hi[i] = Math.max(hi[i], p[i]); }
  return { min: lo, max: hi, size: hi.map((v, i) => v - lo[i]), center: hi.map((v, i) => (v + lo[i]) / 2) };
}

function inspect(file) {
  const { glb, meshes } = loadVehicle(file);
  const summary = {
    file, nodes: glb.json.nodes?.map((n) => ({ name: n.name, mesh: n.mesh, translation: n.translation, rotation: n.rotation, scale: n.scale })),
    materials: glb.json.materials?.map((m) => ({
      name: m.name, alphaMode: m.alphaMode, doubleSided: m.doubleSided,
      baseColorFactor: m.pbrMetallicRoughness?.baseColorFactor,
      baseColorTexture: m.pbrMetallicRoughness?.baseColorTexture?.index,
      metallicRoughnessTexture: m.pbrMetallicRoughness?.metallicRoughnessTexture?.index,
      normalTexture: m.normalTexture?.index, emissiveTexture: m.emissiveTexture?.index,
      emissiveFactor: m.emissiveFactor, extensions: Object.keys(m.extensions || {}),
    })),
    images: glb.json.images?.length || 0,
    meshes: meshes.map((m) => {
      const all = m.primitives.flatMap((p) => p.positions);
      return {
        name: m.name, translation: m.translation.map((v) => +v.toFixed(4)),
        bbox: bounds(all),
        primitives: m.primitives.map((p) => ({
          material: p.material, triangles: p.indices.length / 3,
          bounds: bounds(p.positions),
        })),
      };
    }),
  };
  console.log(JSON.stringify(summary, null, 2));
}

const [, , command, arg] = process.argv;
if (command === 'inspect' && arg) {
  inspect(IDS.includes(arg) ? path.join(vehiclesDir, arg + '.glb') : path.resolve(arg));
} else {
  console.log('usage: replacement_glb_tool.mjs inspect <id|glb>');
}
