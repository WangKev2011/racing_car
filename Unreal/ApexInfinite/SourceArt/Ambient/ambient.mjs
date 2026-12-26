import * as T from 'three';
import { mergeGeometries } from 'three/examples/jsm/utils/BufferGeometryUtils.js';
import { exportMeshes, finish, tube, xf } from '../Shared/mesh.mjs';

function flatShape(points, ridge, thickness = 0) {
  // Builds a thin double-surface 3D petal/leaf from an XZ outline. ridge is
  // the center lift (meters) that gives the piece a gentle curl.
  const verts = [];
  const uvs = [];
  const inds = [];
  const n = points.length;
  // center vertex
  verts.push(0, ridge, 0); uvs.push(0.5, 0.5);
  for (let i = 0; i < n; i++) {
    const [x, z] = points[i];
    verts.push(x, 0, z); uvs.push(0.5 + x * 3, 0.5 + z * 3);
  }
  const bottomCenter = verts.length / 3;
  verts.push(0, ridge - thickness, 0); uvs.push(0.5, 0.5);
  for (let i = 0; i < n; i++) {
    const [x, z] = points[i];
    verts.push(x, -thickness, z); uvs.push(0.5 + x * 3, 0.5 + z * 3);
  }
  for (let i = 0; i < n; i++) {
    const a = 1 + i, b = 1 + (i + 1) % n;
    inds.push(0, a, b);
    const a2 = bottomCenter + 1 + i, b2 = bottomCenter + 1 + (i + 1) % n;
    inds.push(bottomCenter, b2, a2);
  }
  const g = new T.BufferGeometry();
  g.setAttribute('position', new T.BufferAttribute(new Float32Array(verts), 3));
  g.setAttribute('uv', new T.BufferAttribute(new Float32Array(uvs), 2));
  g.setIndex(inds);
  g.computeVertexNormals();
  return finish(g);
}
function buildPetal() {
  // ~11 cm wide, ~16 cm long; XZ plane with a gentle curl in Y (meters).
  const outline = [
    [0.00, 0.080], [0.028, 0.055], [0.052, 0.018], [0.048, -0.024],
    [0.028, -0.058], [0.00, -0.082], [-0.028, -0.058], [-0.048, -0.024],
    [-0.052, 0.018], [-0.028, 0.055],
  ];
  return [flatShape(outline, 0.018, 0.003)];
}

function buildLeaf() {
  // Stylised maple/oak leaf silhouette, XZ plane, gentle curl.
  const outline = [
    [0.00, 0.095], [0.020, 0.048], [0.058, 0.060], [0.042, 0.012],
    [0.084, -0.006], [0.044, -0.034], [0.062, -0.088], [0.021, -0.060],
    [0.00, -0.105], [-0.021, -0.060], [-0.062, -0.088], [-0.044, -0.034],
    [-0.084, -0.006], [-0.042, 0.012], [-0.058, 0.060], [-0.020, 0.048],
  ];
  return [flatShape(outline, 0.024, 0.003)];
}

function buildBalloon() {
  // Envelope profile: top -> bottom, radius/y in metres, centre at y=0.
  const profile = [
    [0.00, 1.70], [0.42, 1.63], [0.82, 1.45], [1.16, 1.16],
    [1.42, 0.78], [1.58, 0.34], [1.63, -0.10], [1.55, -0.52],
    [1.34, -0.92], [1.05, -1.24], [0.74, -1.48], [0.55, -1.62],
  ];
  const lathe = new T.LatheGeometry(profile.map(([r, y]) => new T.Vector2(r, y)), 24);
  const src = finish(lathe);
  const pos = src.attributes.position;
  const uv = src.attributes.uv;
  const bandA = [], bandB = [];
  // Split the lathe triangles into alternating vertical gores by azimuth.
  for (let i = 0; i < pos.count; i += 3) {
    const cx = (pos.getX(i) + pos.getX(i + 1) + pos.getX(i + 2)) / 3;
    const cz = (pos.getZ(i) + pos.getZ(i + 1) + pos.getZ(i + 2)) / 3;
    const ang = Math.atan2(cz, cx) + Math.PI;
    const sector = Math.floor(ang / (Math.PI * 2) * 8) % 8;
    const dst = sector % 2 === 0 ? bandA : bandB;
    for (let k = 0; k < 3; k++) dst.push([pos.getX(i + k), pos.getY(i + k), pos.getZ(i + k), uv.getX(i + k), uv.getY(i + k)]);
  }
  const makeGeo = (arr) => {
    const g = new T.BufferGeometry();
    const v = [], u = [];
    for (const p of arr) { v.push(p[0], p[1], p[2]); u.push(p[3], p[4]); }
    g.setAttribute('position', new T.BufferAttribute(new Float32Array(v), 3));
    g.setAttribute('uv', new T.BufferAttribute(new Float32Array(u), 2));
    g.computeVertexNormals();
    return finish(g);
  };
  const gA = makeGeo(bandA);
  const gB = makeGeo(bandB);
  const basketParts = [];
  basketParts.push(xf(new T.BoxGeometry(0.86, 0.52, 0.86), { p: [0, -2.35, 0] }));
  basketParts.push(xf(new T.BoxGeometry(0.94, 0.08, 0.94), { p: [0, -2.07, 0] }));
  for (const sx of [-0.33, 0.33]) for (const sz of [-0.33, 0.33]) {
    basketParts.push(tube([sx, -2.14, sz], [sx * 2.1, -1.45, sz * 2.1], 0.016, 0.016, 4));
  }
  const gBasket = mergeGeometries(basketParts, false);
  return { parts: [gA, gB, gBasket], materials: ['bandA', 'bandB', 'basket'], colors: ['#f1ead8', '#bf4a32', '#4a3525'] };
}

const defs = {
  SM_ApexPetal: () => ({ parts: buildPetal(), materials: ['petal'], colors: ['#ffb9d6'] }),
  SM_ApexLeaf: () => ({ parts: buildLeaf(), materials: ['leaf'], colors: ['#e66a26'] }),
  SM_ApexBalloon: buildBalloon,
};

export async function generate() {
  return { meshes: await exportMeshes(defs, 0.85) };
}
