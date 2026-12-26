import * as T from 'three';
import { tube, xf } from '../Shared/mesh.mjs';

const V = T.Vector3;

export function makeLimb(a, b, rBot, rTop, sides = 6, vScale = 1) {
  return tube(a, b, rTop, rBot, sides, vScale);
}

// Curved botanical card (2x2 subdivided plane with subtle natural cup & arch)
// Normals are blended toward spherical outward from `canopyCenter` for volumetric shading!
export function makeCurvedCard({
  width,
  height,
  bendY = 0.22,
  cupX = 0.14,
  pos = [0, 0, 0],
  rot = [0, 0, 0],
  pivotBottom = false,
  canopyCenter = null,
  upBias = 0.28,
  uFlip = false,
}) {
  const g = new T.PlaneGeometry(width, height, 2, 2);
  const p = g.attributes.position;
  const uv = g.attributes.uv;
  for (let i = 0; i < p.count; i++) {
    let x = p.getX(i);
    let y = p.getY(i);
    if (pivotBottom) y += height * 0.5;
    const nx = (x / (width * 0.5)); // -1..1
    const ny = pivotBottom ? (y / height) : ((y + height * 0.5) / height); // 0..1
    // Gentle cup across width and arch along length
    const z = -cupX * width * (nx * nx - 0.35) - bendY * height * (ny * ny);
    p.setXYZ(i, x, y, z);
    if (uFlip) uv.setX(i, 1.0 - uv.getX(i));
  }
  g.computeVertexNormals();
  const clean = xf(g, { p: pos, r: rot });

  // Override normals with smooth volumetric canopy/grass normals
  if (canopyCenter) {
    const posAttr = clean.attributes.position;
    const nAttr = clean.attributes.normal;
    const center = new V(...canopyCenter);
    const tmp = new V();
    for (let i = 0; i < posAttr.count; i++) {
      tmp.set(posAttr.getX(i), posAttr.getY(i), posAttr.getZ(i)).sub(center);
      if (tmp.lengthSq() < 1e-5) tmp.set(0, 1, 0);
      else tmp.normalize();
      tmp.y += upBias;
      tmp.normalize();
      nAttr.setXYZ(i, tmp.x, tmp.y, tmp.z);
    }
  }
  return clean;
}
