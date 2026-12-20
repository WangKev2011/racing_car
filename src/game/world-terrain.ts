import * as THREE from 'three';
import {
  CYCLE_LENGTH,
  ZONE_DEFS,
  computeBlend,
  positiveMod,
  smoothstep,
  type RoadBlend,
  type RoadPath,
} from './world-road';
import { ZONE_COLORS, ZONE_LOOKS } from './world-look';
import { GeoBuilder, fbm, trs, vnoise, type ShadeFn } from './world-geo';

const ZONE_SNOW_AMOUNT: number[] = ZONE_LOOKS.map((l) => l.snowAmount);

/* ------------------------------------------------------------------ */
/*  Lake constants (zone 2, right-hand side)                           */
/* ------------------------------------------------------------------ */

export const WATER_DROP = 1.2;
const SHORE_SAND = new THREE.Color(0xe4d7ae);
const LAKE_BED = new THREE.Color(0x1f6b7c);

/** Longitudinal lake weight inside zone 2 (0 outside). */
export function lakeSurfaceWeight(s: number): number {
  const local = positiveMod(s, CYCLE_LENGTH);
  if (local < 2050 || local > 2960) return 0;
  return smoothstep(2150, 2330, local) * (1 - smoothstep(2800, 2950, local));
}

/** Lateral lake mask (zone 2, right-hand side only): 0 = dry land, 1 = deep lake bed. */
function lakeMask(s: number, lateral: number): number {
  if (lateral <= 18) return 0;
  const w = lakeSurfaceWeight(s);
  if (w <= 0) return 0;
  return w * smoothstep(18, 44, lateral) * (1 - smoothstep(205, 250, lateral));
}

/* ------------------------------------------------------------------ */
/*  Terrain height + colour sampler (pure functions of s, lateral)     */
/* ------------------------------------------------------------------ */

export class TerrainSampler {
  readonly road: RoadPath;
  readonly seed: number;
  private readonly rbl: RoadBlend = { a: 0, b: 0, t: 0, zone: 0, cycle: 0, local: 0 };
  private readonly tmpColor = new THREE.Color();

  constructor(road: RoadPath, seed: number) {
    this.road = road;
    this.seed = seed | 0;
  }

  /* ---------------- heights ---------------- */

  private zoneRel(zone: number, s: number, lateral: number): number {
    const def = ZONE_DEFS[zone];
    const sd = this.seed;
    const d = Math.abs(lateral);
    const side = lateral >= 0 ? 1 : -1;

    // Shoulder: tucked under the road, rising to a flat verge just below the asphalt edge.
    let h = -0.19 + 0.14 * smoothstep(5.0, 8.4, d);

    if (def.biome === 'plains') {
      const lead = smoothstep(10, 36, d);
      const hill = smoothstep(16, 80, d);
      const roll = fbm(s * 0.0048 + 3.7, lateral * 0.0048 + 11.3, sd + 101, 2) * 2 - 1;
      const fine = vnoise(s * 0.022 + 1.1, lateral * 0.022 + 5.7, sd + 102) * 2 - 1;
      const broad = smoothstep(40, 255, d);
      const broadH = fbm(s * 0.0017 + 20.3, lateral * 0.0017 + 7.9, sd + 103, 2) - 0.38;
      h += lead * 1.15 + hill * (2.4 * roll + 0.45 * fine) + broad * (15 * broadH);

      if (def.lake && lateral > 18) {
        const w = lakeMask(s, lateral);
        if (w > 0) {
          const bed = -4.2 - 1.3 * smoothstep(44, 110, lateral);
          h = h * (1 - w) + bed * w;
        }
      }
    } else if (def.biome === 'mountain') {
      const up = side * def.upSide;
      if (up > 0) {
        // Uphill cut slope rising into a forested, ridge-crested mountain flank.
        const t = Math.max(0, d - 8.4);
        const rise = 68 * Math.pow(smoothstep(0, 258, t), 0.82);
        const ridge = (fbm(s * 0.0105 + 41.2, d * 0.0105 + 8.8, sd + 111, 3) - 0.5) * 30 * smoothstep(16, 170, d);
        const fine = (vnoise(s * 0.036 + 2.4, d * 0.036 + 6.2, sd + 112) - 0.5) * 4.2 * smoothstep(10, 55, d);
        const cliffMask = smoothstep(0.42, 0.72, vnoise(s * 0.0052 + 9.1, 3.3, sd + 113));
        const cliff =
          smoothstep(20, 36, d) *
          (1 - smoothstep(46, 80, d)) *
          (8 + 13 * cliffMask) *
          (0.55 + 0.45 * vnoise(s * 0.03 + 1.7, d * 0.03 + 4.4, sd + 114));
        h += rise + ridge + fine + cliff;
      } else {
        // Downhill side: embankment drop into a valley, then the far ridge across it.
        const drop = smoothstep(8.4, 68, d) * (17 + 11 * fbm(s * 0.008 + 5.5, 1.3, sd + 121, 2));
        const ridge =
          smoothstep(78, 258, d) * (44 + 46 * (fbm(s * 0.0085 + 31.7, d * 0.006 + 4.4, sd + 122, 3) - 0.1));
        const fine = (vnoise(s * 0.03 + 7.7, d * 0.03 + 1.9, sd + 123) - 0.5) * 5.5 * smoothstep(14, 80, d);
        h += -drop + ridge + fine;
      }
    } else {
      // Desert: dunes, gravel pans and flat-topped mesas.
      const dunePhase =
        s * 0.043 +
        lateral * 0.031 +
        1.25 * Math.sin(s * 0.0085 + 0.8) +
        0.75 * Math.sin(lateral * 0.013 + 2.1);
      const dune = Math.pow(0.5 + 0.5 * Math.sin(dunePhase), 1.35);
      const ampMod = 0.62 + 0.38 * vnoise(s * 0.006 + 5.1, lateral * 0.004 + 2.3, sd + 131);
      const duneH = smoothstep(8.4, 58, d) * (2.6 + 8.2 * dune) * ampMod;
      const pan = smoothstep(50, 250, d) * (fbm(s * 0.0026 + 11.7, lateral * 0.0026 + 3.9, sd + 132, 2) - 0.42) * 13;
      h += duneH + pan + this.mesaField(s, lateral, sd);
    }
    return h;
  }

  private mesaField(s: number, lateral: number, sd: number): number {
    const d = Math.abs(lateral);
    if (d < 30) return 0;
    const cs = 190;
    const cl = 170;
    const i0 = Math.floor(s / cs);
    const j0 = Math.floor(lateral / cl);
    let best = 0;
    for (let i = i0 - 1; i <= i0 + 1; i++) {
      for (let j = j0 - 1; j <= j0 + 1; j++) {
        if (hashCell(i, j, sd + 1401) > 0.42) continue;
        const rs = 38 + 34 * hashCell(i, j, sd + 1402);
        const rd = 26 + 20 * hashCell(i, j, sd + 1403);
        const cS = (i + 0.2 + 0.6 * hashCell(i, j, sd + 1404)) * cs;
        if (cS < 40) continue;
        let cL = (j + 0.2 + 0.6 * hashCell(i, j, sd + 1405)) * cl;
        const minAbs = rd + 46;
        if (Math.abs(cL) < minAbs) cL = (cL < 0 ? -1 : 1) * (minAbs + 16 * hashCell(i, j, sd + 1406));
        if (Math.abs(cL) > 256) continue;
        const ds = (s - cS) / rs;
        const dl = (lateral - cL) / rd;
        const dist = Math.sqrt(ds * ds + dl * dl);
        if (dist > 1.4) continue;
        const edgeNoise = (vnoise(s * 0.045 + i * 7.3, lateral * 0.045 + j * 3.1, sd + 1407) - 0.5) * 0.34;
        const shape = 1 - smoothstep(0.72, 1.08, dist + edgeNoise);
        if (shape <= 0) continue;
        const height = 14 + 18 * hashCell(i, j, sd + 1408);
        const m = height * shape * smoothstep(34, 64, d);
        if (m > best) best = m;
      }
    }
    return best;
  }

  /** Terrain height relative to the road surface at s. */
  relHeight(s: number, lateral: number): number {
    const b = computeBlend(s, this.rbl);
    const ha = this.zoneRel(b.a, s, lateral);
    if (b.b === b.a || b.t <= 0) return ha;
    const hb = this.zoneRel(b.b, s, lateral);
    return ha + (hb - ha) * b.t;
  }

  /** Absolute world Y of the terrain surface. */
  absHeight(s: number, lateral: number): number {
    return this.road.sample(s).y + this.relHeight(s, lateral);
  }

  /* ---------------- colours ---------------- */

  private zoneColor(zone: number, s: number, lateral: number, hRel: number, ny: number, out: THREE.Color): void {
    const def = ZONE_DEFS[zone];
    const palette = this.road.palette(zone);
    const C = ZONE_COLORS[palette];
    const sd = this.seed + zone * 97;
    const d = Math.abs(lateral);

    const n1 = fbm(s * 0.0065 + 3.1, lateral * 0.0065 + 7.7, sd + 201, 2);
    out.copy(C.groundA).lerp(C.groundB, smoothstep(0.3, 0.72, n1));

    if (def.biome === 'plains') {
      const n2 = fbm(s * 0.0024 + 13.9, lateral * 0.0021 + 4.2, sd + 202, 2);
      const fine = vnoise(s * 0.055 + 1.2, lateral * 0.055 + 8.4, sd + 203);
      // grass stays lusher right beside the road; fields take over further out
      const verge = 0.3 + 0.7 * smoothstep(10, 40, d);
      if (this.road.season === 'summer') {
        // golden wheat with faint combine rows and occasional green fallow
        const rows = 0.5 + 0.5 * Math.sin(lateral * 0.33 + 1.8 * Math.sin(s * 0.0055 + 0.4));
        out.lerp(C.fieldColor, 0.16 + 0.2 * rows);
        const greenPatch = smoothstep(0.62, 0.74, n2 + (fine - 0.5) * 0.12) * 0.62;
        out.lerp(C.groundC, greenPatch);
      } else if (this.road.season === 'spring') {
        // drifting carpets of blossom
        const patch = smoothstep(0.56, 0.7, n2 + (fine - 0.5) * 0.22) * verge;
        out.lerp(C.groundC, patch * 0.5);
        out.lerp(C.fieldColor, patch * 0.32);
      } else {
        // autumn russet & golden patches
        const patch = smoothstep(0.55, 0.7, n2 + (fine - 0.5) * 0.16) * verge;
        out.lerp(C.groundC, patch * 0.6);
        const gold = smoothstep(0.58, 0.74, fbm(s * 0.004 + 31.3, lateral * 0.004 + 8.1, sd + 204, 2)) * verge;
        out.lerp(C.fieldColor, gold * 0.45);
      }
      const m = vnoise(s * 0.045 + 5.2, lateral * 0.045 + 2.6, sd + 205);
      out.multiplyScalar(0.88 + 0.22 * m);
    } else if (def.biome === 'mountain') {
      const n2 = fbm(s * 0.008 + 9.3, lateral * 0.008 + 2.9, sd + 206, 2);
      out.lerp(C.groundC, smoothstep(0.42, 0.66, n2) * 0.62 * smoothstep(12, 42, d));
      const rockF = smoothstep(0.86, 0.64, ny);
      const cliffBand =
        smoothstep(22, 34, d) *
        (1 - smoothstep(52, 86, d)) *
        smoothstep(0.35, 0.7, vnoise(s * 0.0052 + 9.1, 3.3, sd + 213));
      const rockMix = Math.min(1, rockF + cliffBand * 0.6);
      if (rockMix > 0.001) out.lerp(C.rock, rockMix);
      const snowLine = 64 + 14 * vnoise(s * 0.01 + 4.4, lateral * 0.01 + 1.1, sd + 207);
      const snowF = smoothstep(snowLine, snowLine + 14, hRel) * smoothstep(0.55, 0.8, ny) * ZONE_SNOW_AMOUNT[palette];
      if (snowF > 0.001) out.lerp(C.snow, snowF);
      const m = vnoise(s * 0.04 + 7.2, lateral * 0.04 + 3.6, sd + 208);
      out.multiplyScalar(0.88 + 0.22 * m);
    } else {
      // desert
      const n2 = fbm(s * 0.0032 + 17.3, lateral * 0.0032 + 6.1, sd + 209, 2);
      out.lerp(C.groundC, smoothstep(0.55, 0.75, n2) * 0.55 * smoothstep(18, 70, d));
      const ripple =
        0.5 +
        0.5 * Math.sin(s * 0.11 + lateral * 0.085 + 3.0 * vnoise(s * 0.012, lateral * 0.012, sd + 210));
      out.lerp(C.groundB, ripple * 0.24 * smoothstep(9, 30, d));
      const high = smoothstep(9, 20, hRel);
      if (high > 0.001) out.lerp(C.rock, high * (0.55 + 0.35 * smoothstep(0.92, 0.7, ny)));
      const m = vnoise(s * 0.05 + 2.2, lateral * 0.05 + 6.9, sd + 211);
      out.multiplyScalar(0.92 + 0.16 * m);
    }

    // gravel shoulder
    const jitter = (vnoise(s * 0.2, lateral * 0.2, sd + 212) - 0.5) * 1.2;
    const sh = 1 - smoothstep(6.6, 9.6, d + jitter);
    if (sh > 0.001) out.lerp(C.shoulder, sh * 0.9);

    // lake shore and bed
    if (def.lake && lateral > 18) {
      const w = lakeMask(s, lateral);
      if (w > 0.02) {
        const sandF = w * (1 - smoothstep(0.4, 2.2, -hRel));
        if (sandF > 0.001) out.lerp(SHORE_SAND, Math.min(1, sandF) * 0.88);
        const under = smoothstep(-1.0, -2.6, hRel) * w;
        if (under > 0.001) out.lerp(LAKE_BED, under * 0.78);
      }
    }

    // distance haze so the ribbon edge melts into the horizon
    const far = smoothstep(150, 252, d);
    if (far > 0.001) out.lerp(C.fogColor, far * 0.8);
  }

  /** Blended terrain colour at (s, lateral). `ny` is the normal's Y component. */
  color(s: number, lateral: number, hRel: number, ny: number, out: THREE.Color): void {
    const b = computeBlend(s, this.rbl);
    this.zoneColor(b.a, s, lateral, hRel, ny, out);
    if (b.b !== b.a && b.t > 0) {
      this.zoneColor(b.b, s, lateral, hRel, ny, this.tmpColor);
      out.lerp(this.tmpColor, b.t);
    }
  }
}

function hashCell(i: number, j: number, seed: number): number {
  let h = (Math.imul(i | 0, 0x27d4eb2d) ^ Math.imul(j | 0, 0x165667b1) ^ Math.imul(seed | 0, 0x9e3779b1)) >>> 0;
  h = Math.imul(h ^ (h >>> 15), 0x85ebca6b) >>> 0;
  h = Math.imul(h ^ (h >>> 13), 0xc2b2ae35) >>> 0;
  return (h ^ (h >>> 16)) >>> 0;
}

/* ------------------------------------------------------------------ */
/*  Terrain mesh builder                                               */
/* ------------------------------------------------------------------ */

export function buildTerrainGeometry(
  sampler: TerrainSampler,
  s0: number,
  s1: number,
  ds: number,
  latOffsets: number[],
): THREE.BufferGeometry {
  const road = sampler.road;
  const nHalf = latOffsets.length - 1;
  const nCols = nHalf * 2 + 1;
  const lat = new Float64Array(nCols);
  for (let k = 0; k < nHalf; k++) lat[k] = -latOffsets[nHalf - k];
  lat[nHalf] = 0;
  for (let k = 1; k <= nHalf; k++) lat[nHalf + k] = latOffsets[k];

  const nSeg = Math.round((s1 - s0) / ds);
  const extRows = nSeg + 3;
  const rowX = new Float64Array(extRows);
  const rowY = new Float64Array(extRows);
  const rowZ = new Float64Array(extRows);
  const rowRx = new Float64Array(extRows);
  const rowRz = new Float64Array(extRows);
  const rowTx = new Float64Array(extRows);
  const rowTz = new Float64Array(extRows);
  const rowSlope = new Float64Array(extRows);
  const rowKappa = new Float64Array(extRows);
  const H = new Float64Array(extRows * nCols);

  for (let er = 0; er < extRows; er++) {
    const ss = s0 + (er - 1) * ds;
    const smp = road.sample(ss);
    rowX[er] = smp.x;
    rowY[er] = smp.y;
    rowZ[er] = smp.z;
    rowRx[er] = smp.rx;
    rowRz[er] = smp.rz;
    rowTx[er] = smp.tx;
    rowTz[er] = smp.tz;
    rowSlope[er] = smp.slope;
    rowKappa[er] = smp.curvature;
    const off = er * nCols;
    for (let ci = 0; ci < nCols; ci++) H[off + ci] = sampler.relHeight(ss, lat[ci]);
  }

  const nRows = nSeg + 1;
  const nVerts = nRows * nCols;
  const positions = new Float32Array(nVerts * 3);
  const normals = new Float32Array(nVerts * 3);
  const colors = new Float32Array(nVerts * 3);
  const uvs = new Float32Array(nVerts * 2);
  const tmpColor = new THREE.Color();

  for (let ri = 0; ri < nRows; ri++) {
    const er = ri + 1;
    const ss = s0 + ri * ds;
    const sx = rowX[er];
    const sy = rowY[er];
    const sz = rowZ[er];
    const rx = rowRx[er];
    const rz = rowRz[er];
    const tx = rowTx[er];
    const tz = rowTz[er];
    const slope = rowSlope[er];
    const kappa = rowKappa[er];
    const off = er * nCols;
    const offUp = (er + 1) * nCols;
    const offDn = (er - 1) * nCols;

    for (let ci = 0; ci < nCols; ci++) {
      const d = lat[ci];
      const h = H[off + ci];
      const hs = (H[offUp + ci] - H[offDn + ci]) / (2 * ds);
      let hd: number;
      if (ci === 0) hd = (H[off + 1] - H[off]) / (lat[1] - lat[0]);
      else if (ci === nCols - 1) hd = (H[off + ci] - H[off + ci - 1]) / (lat[ci] - lat[ci - 1]);
      else hd = (H[off + ci + 1] - H[off + ci - 1]) / (lat[ci + 1] - lat[ci - 1]);

      const onePlus = 1 + d * kappa;
      const tComp = slope + hs;
      let nx = -onePlus * hd * rx - tComp * tx;
      const ny = onePlus;
      let nz = -onePlus * hd * rz - tComp * tz;
      const inv = 1 / Math.sqrt(nx * nx + ny * ny + nz * nz);
      nx *= inv;
      nz *= inv;
      const nyN = ny * inv;

      const vi = ri * nCols + ci;
      positions[vi * 3] = sx + rx * d;
      positions[vi * 3 + 1] = sy + h;
      positions[vi * 3 + 2] = sz + rz * d;
      normals[vi * 3] = nx;
      normals[vi * 3 + 1] = nyN;
      normals[vi * 3 + 2] = nz;
      uvs[vi * 2] = d * 0.075;
      uvs[vi * 2 + 1] = ss * 0.075;

      sampler.color(ss, d, h, nyN, tmpColor);
      colors[vi * 3] = tmpColor.r;
      colors[vi * 3 + 1] = tmpColor.g;
      colors[vi * 3 + 2] = tmpColor.b;
    }
  }

  const indices: number[] = [];
  for (let ri = 0; ri < nSeg; ri++) {
    for (let ci = 0; ci < nCols - 1; ci++) {
      const a = ri * nCols + ci;
      const b = (ri + 1) * nCols + ci;
      const c = ri * nCols + ci + 1;
      const dd = (ri + 1) * nCols + ci + 1;
      indices.push(a, c, b, c, dd, b);
    }
  }

  const geo = new THREE.BufferGeometry();
  geo.setAttribute('position', new THREE.BufferAttribute(positions, 3));
  geo.setAttribute('normal', new THREE.BufferAttribute(normals, 3));
  geo.setAttribute('color', new THREE.BufferAttribute(colors, 3));
  geo.setAttribute('uv', new THREE.BufferAttribute(uvs, 2));
  geo.setIndex(nVerts > 65535 ? new THREE.Uint32BufferAttribute(indices, 1) : new THREE.Uint16BufferAttribute(indices, 1));
  geo.computeBoundingSphere();
  geo.computeBoundingBox();
  return geo;
}

/* ------------------------------------------------------------------ */
/*  Road surface, markings, guardrails                                 */
/* ------------------------------------------------------------------ */

const ASPHALT_BASE = new THREE.Color(0x3f424a);
// Linear-space paint albedo: kept below the bloom threshold (0.86) so lines stay crisp instead of glowing.
const EDGE_LINE_COL = new THREE.Color(0.8, 0.79, 0.74);
const CENTRE_LINE_COL = new THREE.Color(0.88, 0.72, 0.4);

export interface RoadChunkData {
  road: THREE.BufferGeometry;
  markings: THREE.BufferGeometry;
  guardrail: THREE.BufferGeometry | null;
}

export function buildRoadChunk(sampler: TerrainSampler, s0: number, s1: number, withGuardrail: boolean): RoadChunkData {
  const road = sampler.road;
  const seed = sampler.seed;
  /* ---------------- asphalt + shoulders ---------------- */
  const nSeg = Math.max(1, Math.round((s1 - s0) / 4));
  const nRows = nSeg + 1;
  const nCols = 9;
  const positions = new Float32Array(nRows * nCols * 3);
  const normals = new Float32Array(nRows * nCols * 3);
  const colors = new Float32Array(nRows * nCols * 3);
  const uvs = new Float32Array(nRows * nCols * 2);
  const shoulder = new THREE.Color();
  const colA = new THREE.Color();
  const colB = new THREE.Color();
  const blend = { a: 0, b: 0, t: 0, zone: 0, cycle: 0, local: 0 };

  for (let ri = 0; ri < nRows; ri++) {
    const s = s0 + (ri * (s1 - s0)) / nSeg;
    const smp = road.sample(s);
    const hW = smp.halfWidth;
    computeBlend(s, blend);
    shoulder.copy(ZONE_COLORS[road.palette(blend.a)].shoulder);
    if (blend.b !== blend.a && blend.t > 0) {
      colB.copy(ZONE_COLORS[road.palette(blend.b)].shoulder);
      shoulder.lerp(colB, blend.t);
    }
    const ds = [-hW - 1.3, -hW, -hW * 0.62, -hW * 0.3, 0, hW * 0.3, hW * 0.62, hW, hW + 1.3];
    for (let ci = 0; ci < nCols; ci++) {
      const d = ds[ci];
      const isShoulder = ci === 0 || ci === nCols - 1;
      const frac = d / hW;
      let y: number;
      let g: number; // dy/dd
      if (isShoulder) {
        y = smp.y - 0.07;
        g = ci === 0 ? 0.07 / 1.3 : -0.07 / 1.3;
      } else {
        y = smp.y + 0.032 * (1 - frac * frac);
        g = (-0.064 * frac) / hW;
      }
      const vi = ri * nCols + ci;
      positions[vi * 3] = smp.x + smp.rx * d;
      positions[vi * 3 + 1] = y;
      positions[vi * 3 + 2] = smp.z + smp.rz * d;
      let nx = -g * smp.rx - smp.slope * smp.tx;
      const ny = 1;
      let nz = -g * smp.rz - smp.slope * smp.tz;
      const inv = 1 / Math.sqrt(nx * nx + 1 + nz * nz);
      nx *= inv;
      nz *= inv;
      normals[vi * 3] = nx;
      normals[vi * 3 + 1] = ny * inv;
      normals[vi * 3 + 2] = nz;
      uvs[vi * 2] = d * 0.12;
      uvs[vi * 2 + 1] = s * 0.12;

      if (isShoulder) {
        const n = 0.8 + 0.28 * vnoise(s * 0.3, d * 0.5, seed + 511);
        colA.copy(shoulder).multiplyScalar(n);
      } else {
        const af = Math.abs(frac);
        const track = af > 0.32 && af < 0.72 ? 0.88 : 1.0;
        const n = 0.9 + 0.2 * vnoise(s * 0.12, d * 0.35, seed + 501);
        // slightly lighter crown between the wheel tracks
        const centre = af < 0.16 ? 1.05 : 1.0;
        colA.copy(ASPHALT_BASE).multiplyScalar(track * n * centre);
      }
      colors[vi * 3] = colA.r;
      colors[vi * 3 + 1] = colA.g;
      colors[vi * 3 + 2] = colA.b;
    }
  }
  const roadIdx: number[] = [];
  for (let ri = 0; ri < nSeg; ri++) {
    for (let ci = 0; ci < nCols - 1; ci++) {
      const a = ri * nCols + ci;
      const b = (ri + 1) * nCols + ci;
      const c = ri * nCols + ci + 1;
      const dd = (ri + 1) * nCols + ci + 1;
      roadIdx.push(a, c, b, c, dd, b);
    }
  }
  const roadGeo = new THREE.BufferGeometry();
  roadGeo.setAttribute('position', new THREE.BufferAttribute(positions, 3));
  roadGeo.setAttribute('normal', new THREE.BufferAttribute(normals, 3));
  roadGeo.setAttribute('color', new THREE.BufferAttribute(colors, 3));
  roadGeo.setAttribute('uv', new THREE.BufferAttribute(uvs, 2));
  roadGeo.setIndex(new THREE.Uint16BufferAttribute(roadIdx, 1));
  roadGeo.computeBoundingSphere();

  /* ---------------- markings ---------------- */
  const mPos: number[] = [];
  const mNor: number[] = [];
  const mCol: number[] = [];
  const mUv: number[] = [];
  const mIdx: number[] = [];
  let mBase = 0;
  const tmpC = new THREE.Color();

  const addLine = (
    latCenter: (hW: number) => number,
    halfW: number,
    a: number,
    b: number,
    step: number,
    yOff: number,
    color: THREE.Color,
  ): void => {
    if (b - a < 0.05) return;
    const n = Math.max(1, Math.ceil((b - a) / step));
    for (let i = 0; i <= n; i++) {
      const s = a + ((b - a) * i) / n;
      const smp = road.sample(s);
      const hW = smp.halfWidth;
      const lc = latCenter(hW);
      for (let c = 0; c < 2; c++) {
        const d = lc + (c === 0 ? -halfW : halfW);
        const f = d / hW;
        const y = smp.y + 0.032 * (1 - f * f) + yOff;
        mPos.push(smp.x + smp.rx * d, y, smp.z + smp.rz * d);
        mNor.push(0, 1, 0);
        const wear = 0.76 + 0.2 * vnoise(s * 0.25, d * 2.0, seed + 733);
        tmpC.copy(color).multiplyScalar(wear);
        mCol.push(tmpC.r, tmpC.g, tmpC.b);
        mUv.push(0, 0);
      }
    }
    for (let i = 0; i < n; i++) {
      const r0 = mBase + i * 2;
      const r1 = r0 + 2;
      mIdx.push(r0, r0 + 1, r1, r0 + 1, r1 + 1, r1);
    }
    mBase += (n + 1) * 2;
  };

  // solid edge lines
  addLine((hW) => -(hW - 0.5), 0.085, s0, s1, 4, 0.024, EDGE_LINE_COL);
  addLine((hW) => hW - 0.5, 0.085, s0, s1, 4, 0.024, EDGE_LINE_COL);
  // dashed centre line: 5 m dash / 7 m gap (12 m period)
  const k0 = Math.floor(s0 / 12);
  const k1 = Math.floor(s1 / 12);
  for (let k = k0; k <= k1; k++) {
    const a = Math.max(s0, k * 12);
    const b = Math.min(s1, k * 12 + 5);
    if (b - a < 0.2) continue;
    addLine(() => 0, 0.085, a, b, 2.5, 0.026, CENTRE_LINE_COL);
  }
  // subtle short shoulder ticks every 24 m
  for (let k = Math.floor(s0 / 24); k <= k1; k++) {
    const base = k * 24 + 14;
    const a = Math.max(s0, base);
    const b = Math.min(s1, base + 1.6);
    if (b - a < 0.2) continue;
    addLine((hW) => -(hW - 0.22), 0.045, a, b, 1.6, 0.02, EDGE_LINE_COL);
    addLine((hW) => hW - 0.22, 0.045, a, b, 1.6, 0.02, EDGE_LINE_COL);
  }

  const markGeo = new THREE.BufferGeometry();
  markGeo.setAttribute('position', new THREE.Float32BufferAttribute(mPos, 3));
  markGeo.setAttribute('normal', new THREE.Float32BufferAttribute(mNor, 3));
  markGeo.setAttribute('color', new THREE.Float32BufferAttribute(mCol, 3));
  markGeo.setAttribute('uv', new THREE.Float32BufferAttribute(mUv, 2));
  markGeo.setIndex(mIdx);
  markGeo.computeBoundingSphere();

  /* ---------------- guardrail ---------------- */
  const guardrail = withGuardrail ? buildGuardrailGeometry(sampler, s0, s1) : null;

  return { road: roadGeo, markings: markGeo, guardrail };
}

function buildGuardrailGeometry(sampler: TerrainSampler, s0: number, s1: number): THREE.BufferGeometry {
  const gb = new GeoBuilder();
  const road = sampler.road;
  const nSeg = Math.max(1, Math.round((s1 - s0) / 4));
  const railTop = new THREE.Color(0.62, 0.65, 0.69);
  const railSide = new THREE.Color(0.47, 0.5, 0.54);
  const postCol = new THREE.Color(0.34, 0.36, 0.4);
  const postGeo = new THREE.BoxGeometry(0.13, 0.98, 0.13);

  for (const side of [-1, 1]) {
    let prev: number[] | null = null; // ixT, iyT, izT, oxT, oyT, ozT, ixB, iyB, izB, oxB, oyB, ozB
    for (let i = 0; i <= nSeg; i++) {
      const s = s0 + (i * (s1 - s0)) / nSeg;
      const smp = road.sample(s);
      // sits at the outer edge of the drivable shoulder (physics clamps lateral to halfWidth + 1.6 m)
      const latR = side * (smp.halfWidth + 1.75);
      const cx = smp.x + smp.rx * latR;
      const cz = smp.z + smp.rz * latR;
      const topY = smp.y + 0.72;
      const botY = smp.y + 0.44;
      if(i%2===0){
        const reflector=new THREE.BoxGeometry(.05,.089,.144);
        gb.addGeometry(reflector,trs(cx-side*smp.rx*.086,smp.y+.605,cz-side*smp.rz*.086,0,smp.yaw,0),side<0?0xffc150:0xf25d23);
        reflector.dispose();
      }
      // post centered under the rail
      gb.addGeometry(postGeo, trs(cx, smp.y + 0.38, cz, 0, smp.yaw, 0), postCol);

      const inX = cx - side * smp.rx * 0.04;
      const inZ = cz - side * smp.rz * 0.04;
      const outX = cx + side * smp.rx * 0.04;
      const outZ = cz + side * smp.rz * 0.04;
      const cur = [inX, topY, inZ, outX, topY, outZ, inX, botY, inZ, outX, botY, outZ, smp.rx, smp.rz];
      if (prev) {
        const p = prev;
        const ninv = 1 / Math.sqrt(1 + 0.08 * 0.08);
        // top face
        gb.addQuad(
          [p[0], p[1], p[2]],
          [cur[0], cur[1], cur[2]],
          [cur[3], cur[4], cur[5]],
          [p[3], p[4], p[5]],
          0,
          1,
          0,
          railTop,
          railTop,
          railTop,
          railTop,
        );
        // Corrugated W-beam with alternating facets
        for(let band=0;band<6;band++){
          const offset=(k:number)=>[0,.034,.042,.006,.042,.034,0][k];
          const at=(a:number[],k:number)=>[a[0]-side*a[12]*offset(k),a[1]-.28*k/6,a[2]-side*a[13]*offset(k)];
          const slope=(offset(band+1)-offset(band))/.0467;
          const m=1/Math.sqrt(1+slope*slope);
          gb.addQuad(at(p,band+1),at(cur,band+1),at(cur,band),at(p,band),
            -side*p[12]*m,slope*m,-side*p[13]*m,railSide,railSide,railSide,railSide);
        }
        // far side
        gb.addQuad(
          [p[3], p[4], p[5]],
          [cur[3], cur[4], cur[5]],
          [cur[9], cur[10], cur[11]],
          [p[9], p[10], p[11]],
          side * p[12] * ninv,
          0.08 * ninv,
          side * p[13] * ninv,
          railSide,
          railSide,
          railSide,
          railSide,
        );
      }
      prev = cur;
    }
  }
  postGeo.dispose();
  return gb.build();
}

/* ------------------------------------------------------------------ */
/*  Lake water surface                                                 */
/* ------------------------------------------------------------------ */

export function buildWaterGeometry(sampler: TerrainSampler, s0: number, s1: number): THREE.BufferGeometry | null {
  let maxW = 0;
  for (let s = s0; s <= s1; s += 20) {
    const w = lakeSurfaceWeight(s);
    if (w > maxW) maxW = w;
  }
  if (maxW < 0.01) return null;

  const road = sampler.road;
  const latCols = [16, 28, 42, 58, 76, 96, 118, 142, 168, 196, 224, 246];
  const nSeg = 10;
  const nRows = nSeg + 1;
  const nCols = latCols.length;
  const positions = new Float32Array(nRows * nCols * 3);
  const normals = new Float32Array(nRows * nCols * 3);
  const uvs = new Float32Array(nRows * nCols * 2);
  for (let ri = 0; ri < nRows; ri++) {
    const s = s0 + ((s1 - s0) * ri) / nSeg;
    const smp = road.sample(s);
    for (let ci = 0; ci < nCols; ci++) {
      const d = latCols[ci];
      const vi = ri * nCols + ci;
      positions[vi * 3] = smp.x + smp.rx * d;
      positions[vi * 3 + 1] = smp.y - WATER_DROP;
      positions[vi * 3 + 2] = smp.z + smp.rz * d;
      normals[vi * 3] = 0;
      normals[vi * 3 + 1] = 1;
      normals[vi * 3 + 2] = 0;
      uvs[vi * 2] = d / 24;
      uvs[vi * 2 + 1] = s / 24;
    }
  }
  const idx: number[] = [];
  for (let ri = 0; ri < nSeg; ri++) {
    for (let ci = 0; ci < nCols - 1; ci++) {
      const a = ri * nCols + ci;
      const b = (ri + 1) * nCols + ci;
      const c = ri * nCols + ci + 1;
      const dd = (ri + 1) * nCols + ci + 1;
      idx.push(a, c, b, c, dd, b);
    }
  }
  const geo = new THREE.BufferGeometry();
  geo.setAttribute('position', new THREE.BufferAttribute(positions, 3));
  geo.setAttribute('normal', new THREE.BufferAttribute(normals, 3));
  geo.setAttribute('uv', new THREE.BufferAttribute(uvs, 2));
  geo.setIndex(new THREE.Uint16BufferAttribute(idx, 1));
  geo.computeBoundingSphere();
  return geo;
}

/* ------------------------------------------------------------------ */
/*  Zone gateway arch + banner                                         */
/* ------------------------------------------------------------------ */

export interface ArchData {
  posts: THREE.BufferGeometry;
  banner: THREE.BufferGeometry;
}

export function buildArchGeometry(sampler: TerrainSampler, sB: number, zoneIndex: number): ArchData {
  const smp = sampler.road.sample(sB);
  const hW = smp.halfWidth;
  const accent = ZONE_COLORS[zoneIndex].accent;
  const dark = new THREE.Color(0.045, 0.055, 0.075);
  const gb = new GeoBuilder();
  const hgt = 8.6;
  const latP = hW + 2.85;
  const pillarGeo = new THREE.BoxGeometry(0.62, hgt, 0.62);
  const pillarShade: ShadeFn = (_lx, ly, _lz, base, out) => {
    const t = smoothstep(-hgt * 0.5 + 0.45, -hgt * 0.5 + 1.4, ly);
    out.copy(dark).lerp(base, t);
    if (ly > hgt * 0.5 - 0.85) out.copy(base).multiplyScalar(1.35);
  };
  const baseY = smp.y - 1.0;
  for (const side of [-1, 1]) {
    const lat = side * latP;
    const px = smp.x + smp.rx * lat;
    const pz = smp.z + smp.rz * lat;
    gb.addGeometry(pillarGeo, trs(px, baseY + hgt * 0.5, pz, 0, smp.yaw, 0), accent, pillarShade);
  }
  pillarGeo.dispose();

  const beamLen = latP * 2 + 0.9;
  const beamY = smp.y + 7.2;
  const beamGeo = new THREE.BoxGeometry(beamLen, 0.78, 0.72);
  gb.addGeometry(beamGeo, trs(smp.x, beamY, smp.z, 0, smp.yaw, 0), accent);
  beamGeo.dispose();
  const trimCol = accent.clone().multiplyScalar(1.55);
  const trimGeo = new THREE.BoxGeometry(beamLen, 0.12, 0.86);
  gb.addGeometry(trimGeo, trs(smp.x, beamY - 0.47, smp.z, 0, smp.yaw, 0), trimCol);
  trimGeo.dispose();
  const posts = gb.build();

  // banner quad hanging under the beam, facing approaching traffic
  const y0 = smp.y + 4.3;
  const y1 = smp.y + 6.66;
  const halfW = ((y1 - y0) * (1024 / 192)) / 2;
  const nx = -smp.tx;
  const nz = -smp.tz;
  const blx = smp.x - smp.rx * halfW;
  const blz = smp.z - smp.rz * halfW;
  const brx = smp.x + smp.rx * halfW;
  const brz = smp.z + smp.rz * halfW;
  const bPos = new Float32Array([blx, y0, blz, brx, y0, brz, brx, y1, brz, blx, y1, blz]);
  const bNor = new Float32Array([nx, 0, nz, nx, 0, nz, nx, 0, nz, nx, 0, nz]);
  const bUv = new Float32Array([0, 0, 1, 0, 1, 1, 0, 1]);
  const banner = new THREE.BufferGeometry();
  banner.setAttribute('position', new THREE.BufferAttribute(bPos, 3));
  banner.setAttribute('normal', new THREE.BufferAttribute(bNor, 3));
  banner.setAttribute('uv', new THREE.BufferAttribute(bUv, 2));
  banner.setIndex([0, 1, 2, 0, 2, 3]);
  banner.computeBoundingSphere();
  return { posts, banner };
}
