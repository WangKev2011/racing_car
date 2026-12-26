// Fuller photo-skinned tree skeletons for the natural scenery layer.
// Run from repo root: node Unreal/ApexInfinite/SourceArt/Natural/generate_trees.mjs
import { mergeGeometries } from 'three/examples/jsm/utils/BufferGeometryUtils.js';
import { exportMeshes } from '../Shared/mesh.mjs';
import { makeRng } from '../Shared/texture.mjs';
import { makeCurvedCard, makeLimb } from '../Foliage/botanical_geometry.mjs';

const TAU = Math.PI * 2;

function buildBroadleaf(seed, { height = 9.4, spread = 1.0, trunkR = 0.44, boughs = 7, cardSize = [1.95, 2.55], cardsPerTip = 3 } = {}) {
  const rng = makeRng(seed);
  const barkParts = [];
  const leafParts = [];
  const canopyCenter = [0, height * 0.66, 0];
  const S = height / 9.4;

  // Flared root buttress + gently curving main trunk.
  const p0 = [0, 0, 0];
  const p1 = [0.08 * S, 1.45 * S, -0.05 * S];
  const p2 = [-0.06 * S, 3.0 * S, 0.06 * S];
  const p3 = [0.04 * S, 4.4 * S, 0.02 * S];
  barkParts.push(makeLimb([0, -0.25, 0], p1, trunkR * 1.12, trunkR * 0.72, 8));
  barkParts.push(makeLimb(p1, p2, trunkR * 0.72, trunkR * 0.52, 8));
  barkParts.push(makeLimb(p2, p3, trunkR * 0.52, trunkR * 0.36, 7));
  for (let r = 0; r < 5; r++) {
    const a = (r / 5) * TAU + rng.range(-0.25, 0.25);
    barkParts.push(makeLimb([Math.cos(a) * 0.52 * S, -0.18, Math.sin(a) * 0.52 * S],
      [Math.cos(a) * 0.12 * S, 0.95 * S, Math.sin(a) * 0.12 * S], 0.17 * S, 0.10 * S, 6));
  }

  const branchTips = [];
  const addTip = (pos, dir, sizeMul = 1.0) => branchTips.push({ pos, dir, size: rng.range(...cardSize) * S * sizeMul });

  // Two heavy low scaffold limbs so the crown reads broad and irregular from the road.
  for (const [sx, sy, sz, ex, ey, ez] of [
    [0.06, 3.2, 0.03, 1.9 * spread, 5.1 * S, 0.6],
    [-0.04, 3.5, 0.0, -1.75 * spread, 5.4 * S, -0.85],
  ]) {
    barkParts.push(makeLimb([sx * S, sy * S, sz * S], [ex, ey, ez], 0.19 * S, 0.10 * S, 6));
    addTip([ex, ey, ez], Math.atan2(ez, ex), 1.05);
    addTip([ex * 0.72, ey + 0.55, ez * 0.72], Math.atan2(ez, ex) + 0.5, 0.95);
  }

  // Primary ascending boughs with 3 secondary twigs and a hanging/rising tertiary twig each.
  for (let i = 0; i < boughs; i++) {
    const a = (i / boughs) * TAU + rng.range(-0.22, 0.22);
    const startY = (i < 2 ? rng.range(2.5, 3.2) : rng.range(3.2, 4.2)) * S;
    const midR = rng.range(1.05, 1.65) * spread;
    const midY = startY + rng.range(1.25, 1.95) * S;
    const mid = [Math.cos(a) * midR, midY, Math.sin(a) * midR];
    barkParts.push(makeLimb([0, startY, 0], mid, 0.145 * S, 0.09 * S, 6));
    addTip(mid, a, 1.0);
    for (let j = 0; j < 3; j++) {
      const sa = a + (j - 1) * rng.range(0.38, 0.64) + rng.range(-0.12, 0.12);
      const endR = midR + rng.range(0.78, 1.42) * spread;
      const endY = midY + rng.range(0.45, 1.5) * S;
      const tip = [Math.cos(sa) * endR, endY, Math.sin(sa) * endR];
      barkParts.push(makeLimb(mid, tip, 0.075 * S, 0.032 * S, 5));
      addTip(tip, sa, 1.0);
      addTip([tip[0] * 0.86 + mid[0] * 0.14, tip[1] + rng.range(-0.1, 0.35), tip[2] * 0.86 + mid[2] * 0.14], sa + 0.4, 0.86);
      // Lower hanging twig for an oak-like layered canopy.
      const ha = sa + (j % 2 === 0 ? -1 : 1) * rng.range(0.42, 0.78);
      const hr = endR + rng.range(0.35, 0.95) * spread;
      const hy = endY + rng.range(-0.55, 0.35) * S;
      const htip = [Math.cos(ha) * hr, hy, Math.sin(ha) * hr];
      barkParts.push(makeLimb(tip, htip, 0.040 * S, 0.017 * S, 4));
      addTip(htip, ha, 0.90);
    }
  }
  // Upper crown leader branches.
  for (let i = 0; i < 5; i++) {
    const a = (i / 5) * TAU + 0.45;
    const tip = [Math.cos(a) * rng.range(0.55, 1.15) * spread, rng.range(6.7, 7.9) * S, Math.sin(a) * rng.range(0.55, 1.15) * spread];
    barkParts.push(makeLimb(p3, tip, 0.10 * S, 0.04 * S, 5));
    addTip(tip, a, 1.05);
  }
  addTip([0, height * 0.90, 0], 0, 1.08);
  addTip([rng.range(-0.7, 0.7), height * 0.84, rng.range(-0.7, 0.7)], rng.range(0, TAU), 1.0);

  // Leaf cards around every branch tip (crossed cards, canopy-normal shading).
  for (const bt of branchTips) {
    for (let k = 0; k < cardsPerTip; k++) {
      const yaw = bt.dir + (k * TAU) / cardsPerTip + rng.range(-0.4, 0.4);
      const pitch = rng.range(-0.66, 0.50);
      const roll = rng.range(-0.45, 0.45);
      const w = bt.size * rng.range(0.88, 1.16);
      const h = bt.size * rng.range(0.86, 1.14);
      const off = [bt.pos[0] + rng.range(-0.38, 0.38), bt.pos[1] + rng.range(-0.25, 0.40), bt.pos[2] + rng.range(-0.38, 0.38)];
      leafParts.push(makeCurvedCard({
        width: w, height: h, bendY: rng.range(0.10, 0.20), cupX: rng.range(0.10, 0.18),
        pos: off, rot: [pitch, yaw, roll], pivotBottom: false, canopyCenter,
        upBias: 0.34, uFlip: rng.next() < 0.5,
      }));
    }
  }
  // Inner canopy core cards fill the silhouette from below/inside.
  for (let i = 0; i < 18; i++) {
    const a = rng.next() * TAU;
    const r = rng.range(0.4, 2.0) * spread;
    const y = height * rng.range(0.55, 0.76);
    leafParts.push(makeCurvedCard({
      width: rng.range(1.9, 2.6) * S, height: rng.range(1.8, 2.5) * S,
      bendY: 0.12, cupX: 0.14, pos: [Math.cos(a) * r, y, Math.sin(a) * r],
      rot: [rng.range(-0.8, 0.6), a + rng.range(-0.5, 0.5), rng.range(-0.4, 0.4)],
      pivotBottom: false, canopyCenter, upBias: 0.18, uFlip: i % 2 === 0,
    }));
  }
  return { parts: [mergeGeometries(barkParts.filter(Boolean), false), mergeGeometries(leafParts, false)], materials: ['bark', 'foliage'] };
}

function buildConifer(seed, { height = 12.2, tiers = 11, widthMul = 1.0, droopBase = 1.16, frondsLow = 8, frondsHigh = 6 } = {}) {
  const rng = makeRng(seed);
  const barkParts = [];
  const needleParts = [];
  const canopyCenter = [0, height * 0.5, 0];
  const S = height / 11.4;
  barkParts.push(makeLimb([0, -0.2, 0], [0.02, 4.8 * S, -0.02], 0.34 * S, 0.19 * S, 8));
  barkParts.push(makeLimb([0.02, 4.8 * S, -0.02], [0, height - 1.2 * S, 0], 0.19 * S, 0.055 * S, 7));
  // Lower dead branch stubs.
  for (let i = 0; i < 8; i++) {
    const a = (i / 8) * TAU + rng.range(-0.2, 0.2);
    const y = rng.range(1.5, 3.4) * S;
    barkParts.push(makeLimb([0, y, 0], [Math.cos(a) * rng.range(0.8, 1.45) * S, y - rng.range(0.15, 0.4), Math.sin(a) * rng.range(0.8, 1.45) * S], 0.060 * S, 0.020 * S, 4));
  }
  // Tapered, slightly irregular whorls of curved drooping bough cards.
  for (let tIdx = 0; tIdx < tiers; tIdx++) {
    const frac = tIdx / (tiers - 1);
    const baseY = (1.55 + frac * (height - 3.1)) * S;
    const boughLen = (3.15 * Math.pow(1.0 - frac * 0.87, 0.86) + 0.42) * S * widthMul;
    const boughWid = boughLen * rng.range(0.76, 0.92);
    const count = frac < 0.42 ? frondsLow : frac < 0.78 ? frondsHigh : Math.max(4, frondsHigh - 1);
    const phase = tIdx * 0.67 + rng.range(-0.2, 0.2);
    for (let k = 0; k < count; k++) {
      const yaw = phase + (k / count) * TAU + rng.range(-0.22, 0.22);
      const droop = droopBase + frac * 0.24 + rng.range(-0.12, 0.12);
      const lenJit = boughLen * rng.range(0.84, 1.16);
      const widJit = boughWid * rng.range(0.86, 1.14);
      const yJit = baseY + rng.range(-0.26, 0.26);
      needleParts.push(makeCurvedCard({
        width: widJit, height: lenJit, bendY: 0.18, cupX: 0.10,
        pos: [Math.sin(yaw) * 0.06, yJit, Math.cos(yaw) * 0.06],
        rot: [droop, yaw, rng.range(-0.22, 0.22)], pivotBottom: true, canopyCenter,
        upBias: 0.42, uFlip: (k & 1) === 0,
      }));
      if (tIdx < tiers - 2 && k % 2 === 0) {
        needleParts.push(makeCurvedCard({
          width: widJit * 0.82, height: lenJit * 0.90, bendY: 0.14, cupX: 0.08,
          pos: [Math.sin(yaw) * 0.08, yJit + 0.12, Math.cos(yaw) * 0.08],
          rot: [droop - 0.34, yaw + rng.range(-0.16, 0.16), rng.range(0.45, 0.72) * (k % 4 === 0 ? 1 : -1)],
          pivotBottom: true, canopyCenter, upBias: 0.38, uFlip: (k & 1) !== 0,
        }));
      }
    }
  }
  // Feathered spire apex.
  for (let i = 0; i < 4; i++) {
    const yaw = (i / 4) * Math.PI + rng.range(-0.15, 0.15);
    needleParts.push(makeCurvedCard({
      width: 1.30 * S, height: 2.5 * S, bendY: 0.05, cupX: 0.06, pos: [0, (height - 2.5) * S, 0],
      rot: [rng.range(-0.08, 0.08), yaw, rng.range(-0.08, 0.08)], pivotBottom: true, canopyCenter,
      upBias: 0.65, uFlip: i === 1,
    }));
  }
  return { parts: [mergeGeometries(barkParts.filter(Boolean), false), mergeGeometries(needleParts.filter(Boolean), false)], materials: ['bark', 'foliage'] };
}

const defs = {
  SM_Nat_Tree_Broadleaf_A: () => buildBroadleaf(77101, { height: 9.6, spread: 1.02, trunkR: 0.45, boughs: 7, cardsPerTip: 3 }),
  SM_Nat_Tree_Broadleaf_B: () => buildBroadleaf(77202, { height: 8.6, spread: 1.18, trunkR: 0.40, boughs: 8, cardsPerTip: 3 }),
  SM_Nat_Tree_Conifer_A: () => buildConifer(88202, { height: 12.4, tiers: 11, widthMul: 1.0, droopBase: 1.16, frondsLow: 8, frondsHigh: 6 }),
  SM_Nat_Tree_Conifer_B: () => buildConifer(88303, { height: 11.4, tiers: 12, widthMul: 0.74, droopBase: 0.98, frondsLow: 7, frondsHigh: 5 }),
};

export async function generate() {
  const stats = {};
  const palette = { bark: '#634836', foliage: '#6aa84f' };
  const meshes = await exportMeshes(defs, 0.8, { palette, stats });
  return { meshes, stats, textures: {} };
}
