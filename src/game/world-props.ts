import * as THREE from 'three';
import {
  ZONE_DEFS,
  blendAt,
  computeBlend,
  hashInts,
  mulberry32,
  type RoadBlend,
} from './world-road';
import { ZONE_COLORS } from './world-look';
import { lakeSurfaceWeight, type TerrainSampler } from './world-terrain';
import type { PropGeometries } from './world-geo';

const TAU = Math.PI * 2;
const Y_AXIS = new THREE.Vector3(0, 1, 0);

export interface PropMaterials {
  leaves: THREE.MeshStandardMaterial;
  solid: THREE.MeshStandardMaterial;
  tuft: THREE.MeshStandardMaterial;
}

type PropKind = 'tree' | 'conifer' | 'cactus' | 'rock' | 'bush' | 'tuft';

interface Collect {
  matrices: THREE.Matrix4[];
  colors: THREE.Color[];
}

/**
 * Deterministically populates one 100 m chunk with instanced props.
 * Placement depends only on (chunkKey, seed, density); counts scale with quality.
 */
export function buildChunkProps(
  sampler: TerrainSampler,
  s0: number,
  s1: number,
  chunkKey: number,
  density: number,
  geos: PropGeometries,
  mats: PropMaterials,
): THREE.InstancedMesh[] {
  const road = sampler.road;
  const seed = sampler.seed;
  // biome coverage across this chunk (chunks may straddle a zone boundary)
  let fracPlains = 0;
  let fracMountain = 0;
  let fracDesert = 0;
  const probes = 12;
  for (let i = 0; i < probes; i++) {
    const bl = blendAt(s0 + ((i + 0.5) * (s1 - s0)) / probes);
    const biome = ZONE_DEFS[bl.t < 0.5 ? bl.a : bl.b].biome;
    if (biome === 'plains') fracPlains += 1 / probes;
    else if (biome === 'mountain') fracMountain += 1 / probes;
    else fracDesert += 1 / probes;
  }
  /** Base counts are authored per 100 m; scale to the chunk length and biome coverage. */
  const perChunk = (s1 - s0) / 100;

  const tmpM = new THREE.Matrix4();
  const tmpP = new THREE.Vector3();
  const tmpQ = new THREE.Quaternion();
  const tmpS = new THREE.Vector3();
  const blendOut: RoadBlend = { a: 0, b: 0, t: 0, zone: 0, cycle: 0, local: 0 };

  const out: THREE.InstancedMesh[] = [];

  const emit = (
    geo: THREE.BufferGeometry,
    mat: THREE.MeshStandardMaterial,
    c: Collect,
    cast: boolean,
    receive: boolean,
  ): void => {
    const n = c.matrices.length;
    if (n === 0) return;
    const mesh = new THREE.InstancedMesh(geo, mat, n);
    for (let i = 0; i < n; i++) {
      mesh.setMatrixAt(i, c.matrices[i]);
      mesh.setColorAt(i, c.colors[i]);
    }
    mesh.instanceMatrix.needsUpdate = true;
    if (mesh.instanceColor) mesh.instanceColor.needsUpdate = true;
    mesh.castShadow = cast;
    mesh.receiveShadow = receive;
    mesh.frustumCulled = true;
    mesh.computeBoundingSphere();
    mesh.name = 'props';
    out.push(mesh);
  };

  /** Resolves the dominant zone at s and applies lake exclusion. Returns zone or -1 if blocked. */
  const zoneAt = (s: number, lateral: number): number => {
    computeBlend(s, blendOut);
    const zone = blendOut.t < 0.5 ? blendOut.a : blendOut.b;
    if (zone === 2 && lateral > 15 && lakeSurfaceWeight(s) > 0.02) return -1;
    return zone;
  };

  const place = (
    s: number,
    lateral: number,
    scaleX: number,
    scaleY: number,
    scaleZ: number,
    rot: number,
    sink: number,
    tiltX: number,
    tiltZ: number,
  ): boolean => {
    if (s < s0 || s >= s1) return false;
    const smp = road.sample(s);
    const wx = smp.x + smp.rx * lateral;
    const wz = smp.z + smp.rz * lateral;
    const wy = smp.y + sampler.relHeight(s, lateral) - sink;
    tmpP.set(wx, wy, wz);
    tmpQ.setFromAxisAngle(Y_AXIS, rot);
    if (tiltX !== 0 || tiltZ !== 0) {
      const q2 = new THREE.Quaternion().setFromEuler(new THREE.Euler(tiltX, 0, tiltZ));
      tmpQ.multiply(q2);
    }
    tmpS.set(scaleX, scaleY, scaleZ);
    tmpM.compose(tmpP, tmpQ, tmpS);
    return true;
  };

  /* ------------------------------ trees ------------------------------ */
  {
    const count = Math.round(perChunk * (fracPlains * 55 + fracMountain * 24));
    if (count > 0) {
      const rnd = mulberry32(hashInts(chunkKey, seed, 4101));
      const clusters: number[][] = [];
      const clusterCount = Math.max(6, Math.round((s1 - s0) / 16));
      for (let i = 0; i < clusterCount; i++) {
        const cs = s0 + rnd() * (s1 - s0);
        const side = rnd() < 0.5 ? -1 : 1;
        const cd = 16 + rnd() ** 1.55 * 115;
        clusters.push([cs, side * cd, rnd() * 2]);
      }
      const c: Collect = { matrices: [], colors: [] };
      for (let i = 0; i < count; i++) {
        const keep = rnd() < Math.min(1, density * 1.15);
        let s: number;
        let lateral: number;
        if (rnd() < 0.62) {
          const cl = clusters[Math.floor(rnd() * clusters.length) % clusters.length];
          s = cl[0] + (rnd() + rnd() - 1) * 17;
          lateral = cl[1] + (rnd() + rnd() - 1) * 12;
        } else {
          s = s0 + rnd() * (s1 - s0);
          const side = rnd() < 0.5 ? -1 : 1;
          lateral = side * (11.5 + Math.pow(rnd(), 1.3) * 158);
        }
        const scale = 0.72 + rnd() * 0.64;
        const rot = rnd() * TAU;
        const colPick = rnd();
        const jit = 0.86 + rnd() * 0.26;
        if (!keep) continue;
        const ad = Math.abs(lateral);
        if (ad < 11.2 || ad > 184) continue;
        if (s < s0 || s >= s1) continue;
        const zone = zoneAt(s, lateral);
        if (zone < 0) continue;
        if (ZONE_DEFS[zone].biome === 'desert') continue;
        if (!place(s, lateral, scale, scale * (0.92 + rnd() * 0.18), scale, rot, 0.42 * scale, 0, 0)) continue;
        const C = ZONE_COLORS[road.palette(zone)];
        const col =
          colPick < 0.19 ? C.leafA : colPick < 0.32 ? C.leafB : C.leafC;
        c.colors.push(new THREE.Color(col.r * jit, col.g * jit, col.b * jit));
        c.matrices.push(tmpM.clone());
      }
      emit(geos.tree, mats.leaves, c, true, true);
    }
  }

  /* ----------------------------- conifers ---------------------------- */
  {
    const count = Math.round(perChunk * fracMountain * 132);
    if (count > 0) {
      const rnd = mulberry32(hashInts(chunkKey, seed, 4102));
      const c: Collect = { matrices: [], colors: [] };
      for (let i = 0; i < count; i++) {
        const keep = rnd() < Math.min(1, density * 1.1);
        const s = s0 + rnd() * (s1 - s0);
        const side = rnd() < 0.5 ? -1 : 1;
        const lateral = side * (12 + Math.pow(rnd(), 1.15) * 186);
        const scale = 0.82 + rnd() * 0.78;
        const sy = scale * (0.95 + rnd() * 0.25);
        const rot = rnd() * TAU;
        const colPick = rnd();
        const jit = 0.85 + rnd() * 0.26;
        if (!keep) continue;
        const zone = zoneAt(s, lateral);
        if (zone < 0) continue;
        if (ZONE_DEFS[zone].biome !== 'mountain') continue;
        if (!place(s, lateral, scale, sy, scale, rot, 0.5 * scale, 0, 0)) continue;
        const C = ZONE_COLORS[road.palette(zone)];
        const col = colPick < 0.48 ? C.coniferA : colPick < 0.8 ? C.coniferB : C.coniferC;
        c.colors.push(new THREE.Color(col.r * jit, col.g * jit, col.b * jit));
        c.matrices.push(tmpM.clone());
      }
      emit(geos.conifer, mats.leaves, c, true, true);
    }
  }

  /* ------------------------------ cacti ------------------------------ */
  {
    const count = Math.round(perChunk * fracDesert * 17);
    if (count > 0) {
      const rnd = mulberry32(hashInts(chunkKey, seed, 4103));
      const c: Collect = { matrices: [], colors: [] };
      for (let i = 0; i < count; i++) {
        const keep = rnd() < Math.min(1, density * 1.1);
        const s = s0 + rnd() * (s1 - s0);
        const side = rnd() < 0.5 ? -1 : 1;
        const lateral = side * (11.5 + Math.pow(rnd(), 1.35) * 128);
        const scale = 0.78 + rnd() * 0.72;
        const rot = rnd() * TAU;
        const jit = 0.86 + rnd() * 0.26;
        if (!keep) continue;
        const zone = zoneAt(s, lateral);
        if (zone < 0) continue;
        if (ZONE_DEFS[zone].biome !== 'desert') continue;
        if (!place(s, lateral, scale, scale * (0.9 + rnd() * 0.3), scale, rot, 0.16 * scale, 0, 0)) continue;
        const C = ZONE_COLORS[road.palette(zone)];
        c.colors.push(new THREE.Color(C.cactus.r * jit, C.cactus.g * jit, C.cactus.b * jit));
        c.matrices.push(tmpM.clone());
      }
      emit(geos.cactus, mats.solid, c, true, true);
    }
  }

  /* ------------------------------ rocks ------------------------------ */
  {
    const count = Math.round(perChunk * (fracMountain * 22 + fracDesert * 18));
    const rnd = mulberry32(hashInts(chunkKey, seed, 4104));
    const c: Collect = { matrices: [], colors: [] };
    for (let i = 0; i < count; i++) {
      const keep = rnd() < density;
      const s = s0 + rnd() * (s1 - s0);
      const side = rnd() < 0.5 ? -1 : 1;
      const lateral = side * (10.5 + Math.pow(rnd(), 1.2) * 225);
      const big = rnd() > 0.88 ? 1.7 : 1.0;
      const base = (0.42 + rnd() * 1.25) * big;
      const sx = base * (0.85 + rnd() * 0.4);
      const sy = base * (0.7 + rnd() * 0.45);
      const sz = base * (0.85 + rnd() * 0.4);
      const rot = rnd() * TAU;
      const jit = 0.82 + rnd() * 0.3;
      if (!keep) continue;
      const zone = zoneAt(s, lateral);
      if (zone < 0) continue;
      if (!place(s, lateral, sx, sy, sz, rot, 0.24 * sy, 0, 0)) continue;
      const C = ZONE_COLORS[road.palette(zone)];
      c.colors.push(new THREE.Color(C.rock.r * jit, C.rock.g * jit, C.rock.b * jit));
      c.matrices.push(tmpM.clone());
    }
    emit(geos.rock, mats.solid, c, true, true);
  }

  /* ------------------------------ bushes ----------------------------- */
  {
    const count = Math.round(perChunk * (fracPlains * 30 + fracMountain * 12 + fracDesert * 24));
    const rnd = mulberry32(hashInts(chunkKey, seed, 4105));
    const c: Collect = { matrices: [], colors: [] };
    for (let i = 0; i < count; i++) {
      const keep = rnd() < density;
      const s = s0 + rnd() * (s1 - s0);
      const side = rnd() < 0.5 ? -1 : 1;
      const lateral = side * (9.6 + Math.pow(rnd(), 1.35) * 118);
      const scale = 0.62 + rnd() * 0.9;
      const rot = rnd() * TAU;
      const colPick = rnd();
      const jit = 0.86 + rnd() * 0.26;
      if (!keep) continue;
      const zone = zoneAt(s, lateral);
      if (zone < 0) continue;
      if (!place(s, lateral, scale * (0.9 + rnd() * 0.3), scale, scale * (0.9 + rnd() * 0.3), rot, 0.1 * scale, 0, 0)) continue;
      const C = ZONE_COLORS[road.palette(zone)];
      const col = colPick < 0.5 ? C.bush : colPick < 0.78 ? C.leafC : C.coniferB;
      c.colors.push(new THREE.Color(col.r * jit, col.g * jit, col.b * jit));
      c.matrices.push(tmpM.clone());
    }
    emit(geos.bush, mats.leaves, c, false, true);
  }

  /* ---------------------------- grass / flowers ---------------------- */
  {
    const count = Math.round(perChunk * (fracPlains * 1570 + fracMountain * 845 + fracDesert * 95));
    const rnd = mulberry32(hashInts(chunkKey, seed, 4106));
    const c: Collect = { matrices: [], colors: [] };
    for (let i = 0; i < count; i++) {
      const keep = rnd() < density;
      const s = s0 + rnd() * (s1 - s0);
      const side = rnd() < 0.5 ? -1 : 1;
      const lateral = side * (7.1 + Math.pow(rnd(), 2.4) * 29);
      const scale = 0.66 + rnd() * 0.94;
      const rot = rnd() * TAU;
      const colPick = rnd();
      const subPick = rnd();
      const jit = 0.86 + rnd() * 0.28;
      if (!keep) continue;
      const zone = zoneAt(s, lateral);
      if (zone < 0) continue;
      const def = ZONE_DEFS[zone];
      let flowerChance: number;
      if (road.season === 'winter') {
        flowerChance = 0;
      } else if (def.biome === 'plains') {
        flowerChance = road.season === 'spring' ? (def.lake ? 0.12 : 0.09) : road.season === 'summer' ? 0.12 : 0.18;
      } else if (def.biome === 'mountain') {
        flowerChance = 0.22;
      } else {
        flowerChance = 0.04;
      }
      if (!place(s, lateral, scale, scale * (0.85 + rnd() * 0.35), scale, rot, 0.04 * scale, 0, 0)) continue;
      const C = ZONE_COLORS[road.palette(zone)];
      let col: THREE.Color;
      if (colPick < flowerChance) {
        col = subPick < 0.55 ? C.flowerA : C.flowerB;
      } else {
        col = C.grass.clone().lerp(C.groundB,.58);
      }
      c.colors.push(new THREE.Color(col.r * jit, col.g * jit, col.b * jit));
      c.matrices.push(tmpM.clone());
    }
    emit(geos.tuft, mats.tuft, c, false, true);
  }

  return out;
}
