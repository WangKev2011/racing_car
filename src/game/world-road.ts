import type { BiomeId, EnvironmentInfo, Road, RoadSample, SeasonId, ZoneInfo } from './types';

/* ------------------------------------------------------------------ */
/*  Constants                                                          */
/* ------------------------------------------------------------------ */

export const ZONE_LENGTH = 1000;
export const ZONE_COUNT = 9;
export const CYCLE_LENGTH = 9000;
/** Integration step of the road spine, metres. */
export const ROAD_STEP = 2;
/** Hard curvature limit, 1/m (radius >= ~278 m, also keeps the ±265 m ribbon fold-free). */
export const MAX_CURVATURE = 0.0036;
/** Hard grade limit. */
export const MAX_GRADE = 0.07;
/** The road stays perfectly straight and flat up to here. */
export const START_STRAIGHT = 120;
/** Length of the smooth ramp that eases curvature/grade in after the start straight. */
export const START_RAMP = 170;
/** Half-width of the palette/terrain blend window around each zone boundary. */
export const BLEND_HALF = 90;

const TAU = Math.PI * 2;

/* ------------------------------------------------------------------ */
/*  Small math helpers                                                 */
/* ------------------------------------------------------------------ */

export function clamp(x: number, a: number, b: number): number {
  return x < a ? a : x > b ? b : x;
}

export function lerp(a: number, b: number, t: number): number {
  return a + (b - a) * t;
}

export function smoothstep(e0: number, e1: number, x: number): number {
  if (e0 === e1) return x < e0 ? 0 : 1;
  let t = (x - e0) / (e1 - e0);
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  return t * t * (3 - 2 * t);
}

export function positiveMod(x: number, m: number): number {
  const r = x % m;
  return r < 0 ? r + m : r;
}

export function mulberry32(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

export function hashInts(a: number, b: number, c = 0): number {
  let h = (Math.imul(a | 0, 0x27d4eb2d) ^ Math.imul(b | 0, 0x165667b1) ^ Math.imul(c | 0, 0x9e3779b1)) >>> 0;
  h = Math.imul(h ^ (h >>> 15), 0x85ebca6b) >>> 0;
  h = Math.imul(h ^ (h >>> 13), 0xc2b2ae35) >>> 0;
  return (h ^ (h >>> 16)) >>> 0;
}

/* ------------------------------------------------------------------ */
/*  Zone schedule                                                      */
/* ------------------------------------------------------------------ */

export interface ZoneDef {
  index: number;
  season: SeasonId;
  biome: BiomeId;
  seasonZh: string;
  biomeZh: string;
  name: string;
  nameEn: string;
  subtitle: string;
  accent: string;
  /** Curvature amplitude as a fraction of MAX_CURVATURE. */
  curveAmp: number;
  /** Grade amplitude as a fraction of MAX_GRADE. */
  gradeAmp: number;
  halfWidth: number;
  /** +1: uphill slope on the right side, -1: uphill on the left. */
  upSide: number;
  /** Zone 2 has a lake on the right-hand side. */
  lake: boolean;
}

interface ZoneSeedRow {
  season: SeasonId;
  biome: BiomeId;
  name: string;
  nameEn: string;
  subtitle: string;
  accent: string;
  curveAmp: number;
  gradeAmp: number;
  halfWidth: number;
  upSide: number;
  lake: boolean;
}

const SEASON_ZH: Record<SeasonId, string> = { spring: '春', summer: '夏', autumn: '秋', winter: '冬' };
export const WINTER_PALETTE = ZONE_COUNT;
const BIOME_ZH: Record<BiomeId, string> = { plains: '平原', mountain: '山地', desert: '沙漠' };

const ZONE_ROWS: ZoneSeedRow[] = [
  {
    season: 'spring',
    biome: 'plains',
    name: '春 · 花海平原',
    nameEn: 'SPRING BLOSSOM PLAINS',
    subtitle: '樱花与嫩绿草甸在风中起伏',
    accent: '#ffb7d5',
    curveAmp: 0.58,
    gradeAmp: 0.42,
    halfWidth: 5.65,
    upSide: 1,
    lake: false,
  },
  {
    season: 'spring',
    biome: 'mountain',
    name: '春 · 云岭翠谷',
    nameEn: 'SPRING EMERALD PASS',
    subtitle: '新绿山谷，云雾缠绕群峰',
    accent: '#9fe6a0',
    curveAmp: 1.0,
    gradeAmp: 0.94,
    halfWidth: 5.5,
    upSide: 1,
    lake: false,
  },
  {
    season: 'spring',
    biome: 'plains',
    name: '春 · 湖岸微风',
    nameEn: 'SPRING LAKESIDE BREEZE',
    subtitle: '碧水映花，湖风轻拂海岸公路',
    accent: '#7fe3d4',
    curveAmp: 0.55,
    gradeAmp: 0.36,
    halfWidth: 5.7,
    upSide: 1,
    lake: true,
  },
  {
    season: 'summer',
    biome: 'plains',
    name: '夏 · 金色麦浪',
    nameEn: 'SUMMER GOLDEN FIELDS',
    subtitle: '盛夏阳光洒满无垠麦田',
    accent: '#ffd35a',
    curveAmp: 0.62,
    gradeAmp: 0.44,
    halfWidth: 5.65,
    upSide: 1,
    lake: false,
  },
  {
    season: 'summer',
    biome: 'mountain',
    name: '夏 · 苍翠山岳',
    nameEn: 'SUMMER ALPINE RIDGE',
    subtitle: '苍翠群山与悬崖间的盘山公路',
    accent: '#5fe08a',
    curveAmp: 1.0,
    gradeAmp: 0.92,
    halfWidth: 5.5,
    upSide: -1,
    lake: false,
  },
  {
    season: 'summer',
    biome: 'desert',
    name: '夏 · 赤焰沙海',
    nameEn: 'SUMMER SCORCHED DUNES',
    subtitle: '烈日、沙丘与公路尽头的海市蜃楼',
    accent: '#ff9a4d',
    curveAmp: 0.42,
    gradeAmp: 0.55,
    halfWidth: 5.8,
    upSide: 1,
    lake: false,
  },
  {
    season: 'autumn',
    biome: 'plains',
    name: '秋 · 枫语原野',
    nameEn: 'AUTUMN MAPLE MEADOWS',
    subtitle: '枫红似火，金色原野一望无际',
    accent: '#ff8e4a',
    curveAmp: 0.56,
    gradeAmp: 0.4,
    halfWidth: 5.65,
    upSide: 1,
    lake: false,
  },
  {
    season: 'autumn',
    biome: 'mountain',
    name: '秋 · 暮色枫岭',
    nameEn: 'AUTUMN CRIMSON RIDGE',
    subtitle: '层林尽染的暮色山岭',
    accent: '#ff7a5c',
    curveAmp: 0.96,
    gradeAmp: 0.9,
    halfWidth: 5.5,
    upSide: 1,
    lake: false,
  },
  {
    season: 'autumn',
    biome: 'desert',
    name: '秋 · 流金戈壁',
    nameEn: 'AUTUMN GOLDEN GOBI',
    subtitle: '金色戈壁与雅丹地貌在夕阳下延展',
    accent: '#ffc46b',
    curveAmp: 0.46,
    gradeAmp: 0.6,
    halfWidth: 5.8,
    upSide: 1,
    lake: false,
  },
];

export const ZONE_DEFS: ZoneDef[] = ZONE_ROWS.map((row, index) => ({
  index,
  season: row.season,
  biome: row.biome,
  seasonZh: SEASON_ZH[row.season],
  biomeZh: BIOME_ZH[row.biome],
  name: row.name,
  nameEn: row.nameEn,
  subtitle: row.subtitle,
  accent: row.accent,
  curveAmp: row.curveAmp,
  gradeAmp: row.gradeAmp,
  halfWidth: row.halfWidth,
  upSide: row.upSide,
  lake: row.lake,
}));

export const ZONE_INFOS: ZoneInfo[] = ZONE_DEFS.map((def) => ({
  index: def.index,
  season: def.season,
  biome: def.biome,
  name: def.name,
  nameEn: def.nameEn,
  subtitle: def.subtitle,
  accent: def.accent,
  startS: def.index * ZONE_LENGTH,
  endS: (def.index + 1) * ZONE_LENGTH,
}));

/* ------------------------------------------------------------------ */
/*  Zone blending                                                      */
/* ------------------------------------------------------------------ */

export interface RoadBlend {
  /** Zone we are coming from (weight 1 - t). */
  a: number;
  /** Zone we are heading to (weight t). */
  b: number;
  /** 0..1 blend factor, centred on the zone boundary. */
  t: number;
  /** Discrete zone index (floor(s / 1000) % 9). */
  zone: number;
  /** Discrete cycle index (floor(s / 9000)). */
  cycle: number;
  /** Metres into the discrete zone, 0..1000. */
  local: number;
}

/**
 * Computes the smooth zone blend around `s`.
 * - fully inside zone k for local ∈ [90, 910)
 * - blends k → k+1 over the 90 m before the boundary (t: 0 → 0.5)
 * - blends k-1 → k over the 90 m after the boundary (t: 0.5 → 1)
 * The very first 90 m of the whole route (cycle 0, zone 0) stay pure zone 0.
 */
export function computeBlend(s: number, out: RoadBlend): RoadBlend {
  const sc = s < 0 ? 0 : s;
  const zIndex = Math.floor(sc / ZONE_LENGTH);
  const zone = zIndex % ZONE_COUNT;
  const local = sc - zIndex * ZONE_LENGTH;
  out.zone = zone;
  out.cycle = Math.floor(zIndex / ZONE_COUNT);
  out.local = local;
  if (local >= ZONE_LENGTH - BLEND_HALF) {
    out.a = zone;
    out.b = (zone + 1) % ZONE_COUNT;
    out.t = 0.5 * smoothstep(0, BLEND_HALF, local - (ZONE_LENGTH - BLEND_HALF));
  } else if (local < BLEND_HALF && zIndex > 0) {
    out.a = (zone + ZONE_COUNT - 1) % ZONE_COUNT;
    out.b = zone;
    out.t = 0.5 + 0.5 * smoothstep(0, BLEND_HALF, local);
  } else {
    out.a = zone;
    out.b = zone;
    out.t = 0;
  }
  return out;
}

export function blendAt(s: number): RoadBlend {
  return computeBlend(s, { a: 0, b: 0, t: 0, zone: 0, cycle: 0, local: 0 });
}

/** Discrete zone index and local offset for s. */
export function zoneIndexAt(s: number): number {
  const sc = s < 0 ? 0 : s;
  return Math.floor(sc / ZONE_LENGTH) % ZONE_COUNT;
}

/* ------------------------------------------------------------------ */
/*  Road spine                                                         */
/* ------------------------------------------------------------------ */

interface RoadPhases {
  k1: number;
  k2: number;
  k3: number;
  k4: number;
  g1: number;
  g2: number;
  g4: number;
}

export class RoadPath implements Road {
  season: SeasonId = 'spring';
  palette(zone: number): number {
    if (this.season === 'winter') return WINTER_PALETTE;
    const biome = ZONE_DEFS[zone].biome;
    if (biome === 'desert') return this.season === 'autumn' ? 8 : 5;
    if (this.season === 'spring' && zone === 2) return 2;
    const seasonBase = this.season === 'spring' ? 0 : this.season === 'summer' ? 3 : 6;
    return seasonBase + Number(biome === 'mountain');
  }
  get zones(): ZoneInfo[] {
    return ZONE_INFOS.map((zone) => ({...zone, season:this.season,
      name: SEASON_ZH[this.season]+' · '+zone.name.split(' · ')[1],
      nameEn: this.season.toUpperCase()+' '+zone.nameEn.split(' ').slice(1).join(' '),
      subtitle: SEASON_ZH[this.season]+'季 · '+BIOME_ZH[zone.biome]}));
  }
  readonly cycleLength = CYCLE_LENGTH;

  private readonly xs: number[] = [0];
  private readonly ys: number[] = [0];
  private readonly zs: number[] = [0];
  private readonly yaws: number[] = [0];

  private readonly phases: RoadPhases;
  private readonly rb: RoadBlend = { a: 0, b: 0, t: 0, zone: 0, cycle: 0, local: 0 };
  private readonly sb: RoadBlend = { a: 0, b: 0, t: 0, zone: 0, cycle: 0, local: 0 };

  constructor(seed: number) {
    const rnd = mulberry32((seed ^ 0x5eed1e5) >>> 0);
    this.phases = {
      k1: rnd() * TAU,
      k2: rnd() * TAU,
      k3: rnd() * TAU,
      k4: rnd() * TAU,
      g1: rnd() * TAU,
      g2: rnd() * TAU,
      g4: rnd() * TAU,
    };
  }

  /** Signed curvature d(yaw)/ds at s, 1/m. Positive = left-hand bend. */
  kappaAt(s: number): number {
    if (s <= START_STRAIGHT) return 0;
    const b = computeBlend(s, this.rb);
    const amp = lerp(ZONE_DEFS[b.a].curveAmp, ZONE_DEFS[b.b].curveAmp, b.t);
    const ph = this.phases;
    const shape =
      0.57 * Math.sin((TAU / 335) * s + ph.k1 + 0.9 * Math.sin((TAU / 790) * s + ph.k4)) +
      0.31 * Math.sin((TAU / 172) * s + ph.k2) +
      0.12 * Math.sin((TAU / 96) * s + ph.k3);
    return MAX_CURVATURE * amp * shape * smoothstep(START_STRAIGHT, START_STRAIGHT + START_RAMP, s);
  }

  /** dy/ds along the centreline. */
  slopeAt(s: number): number {
    if (s <= START_STRAIGHT) return 0;
    const b = computeBlend(s, this.sb);
    const amp = lerp(ZONE_DEFS[b.a].gradeAmp, ZONE_DEFS[b.b].gradeAmp, b.t);
    const ph = this.phases;
    const shape =
      0.6 * Math.sin((TAU / 640) * s + ph.g1 + 0.55 * Math.sin((TAU / 1300) * s + ph.g4)) +
      0.4 * Math.sin((TAU / 268) * s + ph.g2);
    return MAX_GRADE * amp * shape * smoothstep(START_STRAIGHT, START_STRAIGHT + START_RAMP, s);
  }

  halfWidthAt(s: number): number {
    const b = computeBlend(s, this.rb);
    return lerp(ZONE_DEFS[b.a].halfWidth, ZONE_DEFS[b.b].halfWidth, b.t);
  }

  /** Lazily integrate the spine so that nodes n-1 and n bracket s. */
  private ensure(s: number): void {
    const required = Math.floor(s / ROAD_STEP) + 2;
    while (this.xs.length < required) this.pushNode();
  }

  private pushNode(): void {
    const n = this.xs.length;
    const s0 = (n - 1) * ROAD_STEP;
    const x0 = this.xs[n - 1];
    const y0 = this.ys[n - 1];
    const z0 = this.zs[n - 1];
    const yaw0 = this.yaws[n - 1];
    const h = ROAD_STEP;

    // Classic RK4 on [x, y, z, yaw]; kappa & slope depend only on s.
    const k1y = this.kappaAt(s0);
    const k1s = this.slopeAt(s0);
    const k1x = -Math.sin(yaw0);
    const k1z = -Math.cos(yaw0);

    const sMid = s0 + 0.5 * h;
    const kyMid = this.kappaAt(sMid);
    const ksMid = this.slopeAt(sMid);

    const yaw2 = yaw0 + 0.5 * h * k1y;
    const k2x = -Math.sin(yaw2);
    const k2z = -Math.cos(yaw2);
    const yaw3 = yaw0 + 0.5 * h * kyMid;
    const k3x = -Math.sin(yaw3);
    const k3z = -Math.cos(yaw3);

    const k4y = this.kappaAt(s0 + h);
    const k4s = this.slopeAt(s0 + h);
    const yaw4 = yaw0 + h * kyMid;
    const k4x = -Math.sin(yaw4);
    const k4z = -Math.cos(yaw4);

    const h6 = h / 6;
    this.xs.push(x0 + h6 * (k1x + 2 * k2x + 2 * k3x + k4x));
    this.ys.push(y0 + h6 * (k1s + 4 * ksMid + k4s));
    this.zs.push(z0 + h6 * (k1z + 2 * k2z + 2 * k3z + k4z));
    this.yaws.push(yaw0 + h6 * (k1y + 4 * kyMid + k4y));
  }

  sample(s: number): RoadSample {
    const sc = s < 0 ? 0 : s;
    this.ensure(sc);
    const maxI = this.xs.length - 2;
    let i = Math.floor(sc / ROAD_STEP);
    if (i > maxI) i = maxI;
    if (i < 0) i = 0;
    const sA = i * ROAD_STEP;
    const h = ROAD_STEP;
    const u = (sc - sA) / h;
    const u2 = u * u;
    const u3 = u2 * u;
    const h00 = 2 * u3 - 3 * u2 + 1;
    const h10 = u3 - 2 * u2 + u;
    const h01 = -2 * u3 + 3 * u2;
    const h11 = u3 - u2;

    const ya = this.yaws[i];
    const yb = this.yaws[i + 1];
    const kA = this.kappaAt(sA);
    const kB = this.kappaAt(sA + h);
    const yaw = h00 * ya + h10 * h * kA + h01 * yb + h11 * h * kB;

    const txA = -Math.sin(ya);
    const tzA = -Math.cos(ya);
    const txB = -Math.sin(yb);
    const tzB = -Math.cos(yb);
    const x = h00 * this.xs[i] + h10 * h * txA + h01 * this.xs[i + 1] + h11 * h * txB;
    const z = h00 * this.zs[i] + h10 * h * tzA + h01 * this.zs[i + 1] + h11 * h * tzB;

    const slA = this.slopeAt(sA);
    const slB = this.slopeAt(sA + h);
    const y = h00 * this.ys[i] + h10 * h * slA + h01 * this.ys[i + 1] + h11 * h * slB;

    const tx = -Math.sin(yaw);
    const tz = -Math.cos(yaw);
    const curvature = this.kappaAt(sc);
    const slope = this.slopeAt(sc);
    const halfWidth = this.halfWidthAt(sc);

    return {
      s,
      x,
      y,
      z,
      yaw,
      tx,
      tz,
      rx: -tz,
      rz: tx,
      curvature,
      slope,
      halfWidth,
    };
  }

  environmentAt(s: number): EnvironmentInfo {
    const sc = s < 0 ? 0 : s;
    const zIndex = Math.floor(sc / ZONE_LENGTH);
    const zone = zIndex % ZONE_COUNT;
    const def = ZONE_DEFS[zone];
    const local = sc - zIndex * ZONE_LENGTH;
    return {
      season: this.season,
      seasonZh: SEASON_ZH[this.season],
      biome: def.biome,
      biomeZh: def.biomeZh,
      zoneIndex: zone,
      zoneName: SEASON_ZH[this.season]+' · '+def.name.split(' · ')[1],
      zoneNameEn: this.season.toUpperCase()+' '+def.nameEn.split(' ').slice(1).join(' '),
      zoneSubtitle: SEASON_ZH[this.season]+'季 · '+def.biomeZh,
      zoneAccent: def.accent,
      progress: local / ZONE_LENGTH,
      zoneLength: ZONE_LENGTH,
      nextZoneIn: ZONE_LENGTH - local,
      cycleLength: CYCLE_LENGTH,
      cycleIndex: Math.floor(zIndex / ZONE_COUNT),
    };
  }
}

export function createRoadPath(seed: number): RoadPath {
  return new RoadPath(seed);
}
