import { mergeGeometries } from 'three/examples/jsm/utils/BufferGeometryUtils.js';
import { exportMeshes } from '../Shared/mesh.mjs';
import { makeRng } from '../Shared/texture.mjs';
import { makeCurvedCard, makeLimb } from './botanical_geometry.mjs';
import { genBarkTexture, genBroadleafTexture, genConiferTexture, genGrassTexture } from './atlases.mjs';

const TAU = Math.PI * 2;

// ------------------------------------------------------------------
// Mesh 1: SM_FoliageBroadleaf (~8.8m tall, slot 0 = bark, slot 1 = foliage)
// Branching gnarled trunk + primary/secondary boughs + 54 curved crossed leaf cards
// ------------------------------------------------------------------
function buildBroadleaf() {
  const rng = makeRng(77101);
  const barkParts = [];
  const leafParts = [];

  // Flared root buttress + gently curving main trunk
  const p0 = [0, 0, 0];
  const p1 = [0.06, 1.35, -0.04];
  const p2 = [-0.04, 2.85, 0.05];
  const p3 = [0.03, 4.15, 0.02];
  barkParts.push(makeLimb([0, -0.15, 0], p1, 0.42, 0.28, 7));
  barkParts.push(makeLimb(p1, p2, 0.28, 0.21, 7));
  barkParts.push(makeLimb(p2, p3, 0.21, 0.15, 6));

  // Root flares
  for (let r = 0; r < 4; r++) {
    const a = (r / 4) * TAU + rng.range(-0.25, 0.25);
    barkParts.push(makeLimb([Math.cos(a) * 0.48, -0.12, Math.sin(a) * 0.48], [Math.cos(a) * 0.12, 0.85, Math.sin(a) * 0.12], 0.15, 0.09, 5));
  }

  const branchTips = [];
  const canopyCenter = [0, 5.9, 0];

  // Two heavy scaffold limbs fork low from the upper trunk so the crown is
  // broad and irregular rather than a lollipop.
  for (const [sx, sy, sz, ex, ey, ez] of [
    [0.05, 3.5, 0.02, 1.55, 5.05, 0.55],
    [-0.02, 3.8, 0.0, -1.35, 5.45, -0.75],
  ]) {
    barkParts.push(makeLimb([sx, sy, sz], [ex, ey, ez], 0.17, 0.085, 6));
    branchTips.push({ pos: [ex, ey, ez], dir: Math.atan2(ez, ex), size: 2.4 });
  }

  // 6 primary ascending boughs splitting into secondary and tertiary twigs
  for (let i = 0; i < 6; i++) {
    const a = (i / 6) * TAU + rng.range(-0.22, 0.22);
    const startY = i < 2 ? rng.range(2.4, 3.0) : rng.range(3.1, 4.0);
    const start = [0, startY, 0];
    const midR = rng.range(1.05, 1.65);
    const midY = startY + rng.range(1.2, 1.9);
    const mid = [Math.cos(a) * midR, midY, Math.sin(a) * midR];
    barkParts.push(makeLimb(start, mid, 0.135, 0.085, 5));
    branchTips.push({ pos: mid, dir: a, size: rng.range(1.95, 2.4) });

    // 3 secondary twigs per primary bough, each with a hanging tertiary twig.
    for (let j = 0; j < 3; j++) {
      const sa = a + (j - 1) * rng.range(0.36, 0.62) + rng.range(-0.12, 0.12);
      const endR = midR + rng.range(0.75, 1.42);
      const endY = midY + rng.range(0.45, 1.55);
      const tip = [Math.cos(sa) * endR, endY, Math.sin(sa) * endR];
      barkParts.push(makeLimb(mid, tip, 0.072, 0.03, 4));
      branchTips.push({ pos: tip, dir: sa, size: rng.range(1.85, 2.3) });

      const ta = sa + (j % 2 === 0 ? -1 : 1) * rng.range(0.45, 0.8);
      const tr = endR + rng.range(0.55, 1.05);
      const ty = endY + rng.range(0.15, 0.85);
      const ttip = [Math.cos(ta) * tr, ty, Math.sin(ta) * tr];
      barkParts.push(makeLimb(tip, ttip, 0.038, 0.016, 4));
      branchTips.push({ pos: ttip, dir: ta, size: rng.range(1.6, 2.05) });
    }
  }

  // Upper crown leader branches
  for (let i = 0; i < 4; i++) {
    const a = (i / 4) * TAU + 0.5;
    const tip = [Math.cos(a) * rng.range(0.5, 1.0), rng.range(6.3, 7.6), Math.sin(a) * rng.range(0.5, 1.0)];
    barkParts.push(makeLimb(p3, tip, 0.10, 0.04, 5));
    branchTips.push({ pos: tip, dir: a, size: rng.range(2.05, 2.5) });
  }
  branchTips.push({ pos: [0, 7.75, 0], dir: 0, size: 2.5 });

  // Populate crossed curved botanical leaf cards around every branch tip
  for (const bt of branchTips) {
    const cardCount = 3;
    for (let k = 0; k < cardCount; k++) {
      const yaw = bt.dir + (k * TAU) / cardCount + rng.range(-0.4, 0.4);
      const pitch = rng.range(-0.62, 0.48);
      const roll = rng.range(-0.45, 0.45);
      const w = bt.size * rng.range(0.88, 1.16);
      const h = bt.size * rng.range(0.86, 1.14);
      const off = [
        bt.pos[0] + rng.range(-0.35, 0.35),
        bt.pos[1] + rng.range(-0.22, 0.38),
        bt.pos[2] + rng.range(-0.35, 0.35),
      ];
      leafParts.push(
        makeCurvedCard({
          width: w,
          height: h,
          bendY: rng.range(0.10, 0.20),
          cupX: rng.range(0.10, 0.18),
          pos: off,
          rot: [pitch, yaw, roll],
          pivotBottom: false,
          canopyCenter,
          upBias: 0.34,
          uFlip: rng.next() < 0.5,
        }),
      );
    }
  }

  return {
    parts: [mergeGeometries(barkParts.filter(Boolean), false), mergeGeometries(leafParts, false)],
    materials: ['bark', 'foliage'],
  };
}

// ------------------------------------------------------------------
// Mesh 2: SM_FoliageConifer (~11.4m tall, slot 0 = bark, slot 1 = foliage)
// Tapered trunk + 8 irregular tiered whorls of drooping feathered bough cards
// ------------------------------------------------------------------
function buildConifer() {
  const rng = makeRng(88202);
  const barkParts = [];
  const needleParts = [];
  const canopyCenter = [0, 5.6, 0];

  // Straight tapered conifer trunk with flared base
  barkParts.push(makeLimb([0, -0.15, 0], [0.02, 4.5, -0.02], 0.32, 0.18, 7));
  barkParts.push(makeLimb([0.02, 4.5, -0.02], [0, 9.8, 0], 0.18, 0.05, 6));

  // Lower woody branch stubs visible under lower skirt
  for (let i = 0; i < 6; i++) {
    const a = (i / 6) * TAU + rng.range(-0.2, 0.2);
    const y = rng.range(1.6, 3.2);
    barkParts.push(makeLimb([0, y, 0], [Math.cos(a) * rng.range(0.85, 1.35), y - rng.range(0.15, 0.35), Math.sin(a) * rng.range(0.85, 1.35)], 0.06, 0.02, 4));
  }

  // 8 organic tiered whorls of outward-sweeping curved conifer bough fronds
  const tiers = 9;
  for (let tIdx = 0; tIdx < tiers; tIdx++) {
    const frac = tIdx / (tiers - 1); // 0 = bottom skirt, 1 = top spire
    const baseY = 1.78 + frac * 7.92;
    const boughLen = (3.05 * Math.pow(1.0 - frac * 0.88, 0.88) + 0.5);
    const boughWid = boughLen * rng.range(0.74, 0.9);
    const frondsInTier = tIdx < 3 ? 7 : tIdx < 6 ? 6 : 5;
    const tierPhase = tIdx * 0.67 + rng.range(-0.2, 0.2);

    for (let k = 0; k < frondsInTier; k++) {
      const yaw = tierPhase + (k / frondsInTier) * TAU + rng.range(-0.24, 0.24);
      // Outward drooping bough plane (pivoted at trunk, extending radially outward)
      const droop = 1.18 + frac * 0.22 + rng.range(-0.14, 0.14); // tilted out ~70-80 deg from vertical
      const lenJit = boughLen * rng.range(0.82, 1.16);
      const widJit = boughWid * rng.range(0.84, 1.14);
      const yJit = baseY + rng.range(-0.26, 0.26);

      // Main horizontal-drooping frond
      needleParts.push(
        makeCurvedCard({
          width: widJit,
          height: lenJit,
          bendY: 0.18,
          cupX: 0.10,
          pos: [Math.sin(yaw) * 0.06, yJit, Math.cos(yaw) * 0.06],
          rot: [droop, yaw, rng.range(-0.22, 0.22)],
          pivotBottom: true,
          canopyCenter,
          upBias: 0.42,
          uFlip: (k & 1) === 0,
        }),
      );

      // Add pitched cross-fin on lower/mid tiers so boughs have rich 3D volume from low camera angles
      if (tIdx < 7 && (k % 2 === 0)) {
        needleParts.push(
          makeCurvedCard({
            width: widJit * 0.82,
            height: lenJit * 0.90,
            bendY: 0.14,
            cupX: 0.08,
            pos: [Math.sin(yaw) * 0.08, yJit + 0.12, Math.cos(yaw) * 0.08],
            rot: [droop - 0.34, yaw + rng.range(-0.16, 0.16), rng.range(0.45, 0.72) * (k % 4 === 0 ? 1 : -1)],
            pivotBottom: true,
            canopyCenter,
            upBias: 0.38,
            uFlip: (k & 1) !== 0,
          }),
        );
      }
    }
  }

  // Feathered irregular conifer spire apex (3 crossed vertical spire fronds)
  for (let i = 0; i < 3; i++) {
    const yaw = (i / 3) * Math.PI + rng.range(-0.15, 0.15);
    needleParts.push(
      makeCurvedCard({
        width: 1.35,
        height: 2.35,
        bendY: 0.05,
        cupX: 0.06,
        pos: [0, 9.15, 0],
        rot: [rng.range(-0.08, 0.08), yaw, rng.range(-0.08, 0.08)],
        pivotBottom: true,
        canopyCenter,
        upBias: 0.65,
        uFlip: i === 1,
      }),
    );
  }

  return {
    parts: [mergeGeometries(barkParts.filter(Boolean), false), mergeGeometries(needleParts, false)],
    materials: ['bark', 'foliage'],
  };
}

// ------------------------------------------------------------------
// Mesh 3: SM_FoliageGrass (~0.72m tall, ~0.95m wide natural curved clump)
// Slot 0 = foliage (soft upward normals so grass integrates naturally into ground!)
// ------------------------------------------------------------------
function buildGrass() {
  const rng = makeRng(99303);
  const parts = [];
  const tuftCenter = [0, 0.12, 0];

  // 4 central crossed arched blade fans + 4 offset outer micro-tufts = rich organic clump
  for (let i = 0; i < 5; i++) {
    const yaw = (i / 5) * Math.PI + rng.range(-0.22, 0.22);
    parts.push(
      makeCurvedCard({
        width: rng.range(0.68, 0.9),
        height: rng.range(0.58, 0.8),
        bendY: rng.range(0.12, 0.22),
        cupX: 0.08,
        pos: [rng.range(-0.08, 0.08), -0.02, rng.range(-0.08, 0.08)],
        rot: [rng.range(-0.16, 0.16), yaw, rng.range(-0.10, 0.10)],
        pivotBottom: true,
        canopyCenter: tuftCenter,
        upBias: 2.4, // Strong upward normal so blades blend seamlessly with meadow lighting
        uFlip: (i & 1) === 1,
      }),
    );
  }
  for (let i = 0; i < 5; i++) {
    const a = (i / 5) * TAU + rng.range(-0.3, 0.3);
    const r = rng.range(0.18, 0.30);
    parts.push(
      makeCurvedCard({
        width: rng.range(0.54, 0.72),
        height: rng.range(0.44, 0.63),
        bendY: rng.range(0.16, 0.26),
        cupX: 0.08,
        pos: [Math.cos(a) * r, -0.02, Math.sin(a) * r],
        rot: [rng.range(0.10, 0.26), a + Math.PI * 0.5, rng.range(-0.12, 0.12)],
        pivotBottom: true,
        canopyCenter: tuftCenter,
        upBias: 2.4,
        uFlip: rng.next() < 0.5,
      }),
    );
  }

  return { parts: [mergeGeometries(parts, false)], materials: ['foliage'] };
}

// ------------------------------------------------------------------
// Mesh 4 (Bonus): SM_FoliageBush (~1.35m tall botanical shrub, slot 0 = bark, slot 1 = foliage)
// ------------------------------------------------------------------
function buildBush() {
  const rng = makeRng(66404);
  const barkParts = [];
  const leafParts = [];
  const center = [0, 0.55, 0];

  for (let i = 0; i < 5; i++) {
    const a = (i / 5) * TAU + rng.range(-0.25, 0.25);
    barkParts.push(makeLimb([0, -0.05, 0], [Math.cos(a) * rng.range(0.45, 0.72), rng.range(0.55, 0.85), Math.sin(a) * rng.range(0.45, 0.72)], 0.045, 0.018, 4));
  }
  for (let i = 0; i < 20; i++) {
    const a = (i / 20) * TAU + rng.range(-0.3, 0.3);
    const r = i < 4 ? rng.range(0.05, 0.22) : rng.range(0.28, 0.62);
    const y = i < 4 ? rng.range(0.68, 0.92) : rng.range(0.32, 0.72);
    leafParts.push(
      makeCurvedCard({
        width: rng.range(0.74, 1.04),
        height: rng.range(0.72, 1.0),
        bendY: 0.16,
        cupX: 0.14,
        pos: [Math.cos(a) * r, y, Math.sin(a) * r],
        rot: [rng.range(-0.65, 0.55), a + rng.range(-0.6, 0.6), rng.range(-0.4, 0.4)],
        pivotBottom: false,
        canopyCenter: center,
        upBias: 0.45,
        uFlip: (i & 1) === 1,
      }),
    );
  }

  return {
    parts: [mergeGeometries(barkParts.filter(Boolean), false), mergeGeometries(leafParts, false)],
    materials: ['bark', 'foliage'],
  };
}

const defs = {
  SM_FoliageBroadleaf: buildBroadleaf,
  SM_FoliageConifer: buildConifer,
  SM_FoliageGrass: buildGrass,
  SM_FoliageBush: buildBush,
};

export async function generate() {
  const stats = {};
  const palette = { bark: '#634836', foliage: '#6aa84f' };
  const meshes = await exportMeshes(defs, 0.8, { palette, stats });
  const textures = {
    T_BroadleafBranch: genBroadleafTexture(),
    T_ConiferBough: genConiferTexture(),
    T_GrassClump: genGrassTexture(),
    T_TreeBark: genBarkTexture(),
  };
  return { meshes, stats, textures };
}
