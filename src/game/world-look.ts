import * as THREE from 'three';
import { WINTER_PALETTE, ZONE_DEFS } from './world-road';

/* ------------------------------------------------------------------ */
/*  Palette definitions (one look per zone)                            */
/* ------------------------------------------------------------------ */

export type WeatherKind = 'petals' | 'motes' | 'leaves' | 'dust' | 'snow';

export interface ZoneLook {
  /* sky & atmosphere */
  skyTop: number;
  skyHorizon: number;
  skyGround: number;
  sunColor: number;
  sunIntensity: number;
  /** Degrees, 0 = straight ahead (-Z), positive toward +X (right). */
  sunAzimuth: number;
  sunElevation: number;
  hemiSky: number;
  hemiGround: number;
  hemiIntensity: number;
  ambientColor: number;
  ambientIntensity: number;
  fogColor: number;
  fogDensity: number;
  exposure: number;
  cloudColor: number;
  cloudShade: number;
  cloudAmount: number;
  /* terrain */
  groundA: number;
  groundB: number;
  groundC: number;
  fieldColor: number;
  rock: number;
  snow: number;
  snowAmount: number;
  shoulder: number;
  /* vegetation & props */
  leafA: number;
  leafB: number;
  leafC: number;
  coniferA: number;
  coniferB: number;
  coniferC: number;
  grass: number;
  flowerA: number;
  flowerB: number;
  cactus: number;
  bush: number;
  /* weather */
  weather: WeatherKind;
  particleA: number;
  particleB: number;
  /* far backdrop */
  haze: number;
  hazePeak: number;
  relief: number;
}

export const ZONE_LOOKS: ZoneLook[] = [
  /* 0 — 春 · 花海平原 */
  {
    skyTop: 0x2f80e0,
    skyHorizon: 0xd8e9f6,
    skyGround: 0xd3e1ee,
    sunColor: 0xfff1d6,
    sunIntensity: 3.05,
    sunAzimuth: 32,
    sunElevation: 47,
    hemiSky: 0xcfe4ff,
    hemiGround: 0x6f9c62,
    hemiIntensity: 0.58,
    ambientColor: 0xffe8f0,
    ambientIntensity: 0.12,
    fogColor: 0xd8e9f6,
    fogDensity: 0.0019,
    exposure: 0.98,
    cloudColor: 0xffffff,
    cloudShade: 0xc6d5e8,
    cloudAmount: 0.42,
    groundA: 0x6b913e,
    groundB: 0x9ab458,
    groundC: 0xb2b667,
    fieldColor: 0xc5b278,
    rock: 0x8f8882,
    snow: 0xf2f6fb,
    snowAmount: 0.3,
    shoulder: 0x93836f,
    leafA: 0xff9cc6,
    leafB: 0xffd0e2,
    leafC: 0x729844,
    coniferA: 0x2f8060,
    coniferB: 0x3f9670,
    coniferC: 0x58a880,
    grass: 0x5fb84e,
    flowerA: 0xff78ae,
    flowerB: 0xffe98a,
    cactus: 0x4f9a5c,
    bush: 0x52ab52,
    weather: 'petals',
    particleA: 0xff9cc8,
    particleB: 0xffdcea,
    haze: 0xd6e4f2,
    hazePeak: 0xbdb4d6,
    relief: 0.72,
  },
  /* 1 — 春 · 云岭翠谷 */
  {
    skyTop: 0x2474da,
    skyHorizon: 0xcfe6ef,
    skyGround: 0xc6dcea,
    sunColor: 0xfff4e0,
    sunIntensity: 2.85,
    sunAzimuth: 52,
    sunElevation: 41,
    hemiSky: 0xc6e0f8,
    hemiGround: 0x4f8256,
    hemiIntensity: 0.62,
    ambientColor: 0xe4f2ee,
    ambientIntensity: 0.11,
    fogColor: 0xcfe6ef,
    fogDensity: 0.0026,
    exposure: 0.97,
    cloudColor: 0xf8fcff,
    cloudShade: 0xbfd0de,
    cloudAmount: 0.55,
    groundA: 0x35853f,
    groundB: 0x61ad50,
    groundC: 0x22623a,
    fieldColor: 0xa6dd82,
    rock: 0x8a8682,
    snow: 0xf2f6fb,
    snowAmount: 0.95,
    shoulder: 0x857f75,
    leafA: 0x6cc65e,
    leafB: 0x3f9e52,
    leafC: 0xb4e784,
    coniferA: 0x186a4a,
    coniferB: 0x268858,
    coniferC: 0x40a070,
    grass: 0x4fae60,
    flowerA: 0xfff0a8,
    flowerB: 0xffb6d2,
    cactus: 0x4f9a5c,
    bush: 0x4fa65c,
    weather: 'petals',
    particleA: 0xffc6dc,
    particleB: 0xfff0f6,
    haze: 0xc4dce8,
    hazePeak: 0x93aec2,
    relief: 1.0,
  },
  /* 2 — 春 · 湖岸微风 */
  {
    skyTop: 0x1e8ee2,
    skyHorizon: 0xd0edf0,
    skyGround: 0xc9e4ea,
    sunColor: 0xfff9e4,
    sunIntensity: 3.15,
    sunAzimuth: 24,
    sunElevation: 53,
    hemiSky: 0xd0eeff,
    hemiGround: 0x5f9f8c,
    hemiIntensity: 0.6,
    ambientColor: 0xe2faf4,
    ambientIntensity: 0.12,
    fogColor: 0xd0edf0,
    fogDensity: 0.0017,
    exposure: 0.99,
    cloudColor: 0xffffff,
    cloudShade: 0xc4d9e6,
    cloudAmount: 0.44,
    groundA: 0x46a75c,
    groundB: 0x78c572,
    groundC: 0xf286b0,
    fieldColor: 0xffbcdc,
    rock: 0x8f9894,
    snow: 0xf2f7fb,
    snowAmount: 0.2,
    shoulder: 0x929786,
    leafA: 0x7fd274,
    leafB: 0xffc2dc,
    leafC: 0x4bb37e,
    coniferA: 0x2f8872,
    coniferB: 0x3f9e82,
    coniferC: 0x58b294,
    grass: 0x5cba72,
    flowerA: 0xff8cbc,
    flowerB: 0xfff2b0,
    cactus: 0x4f9a5c,
    bush: 0x62b884,
    weather: 'petals',
    particleA: 0xffb6d6,
    particleB: 0xd8fff2,
    haze: 0xc8e4ee,
    hazePeak: 0xa6c1d8,
    relief: 0.7,
  },
  /* 3 — 夏 · 金色麦浪 */
  {
    skyTop: 0x0f60d4,
    skyHorizon: 0xc2e0f8,
    skyGround: 0xb6d4ec,
    sunColor: 0xfff3cc,
    sunIntensity: 3.4,
    sunAzimuth: 38,
    sunElevation: 60,
    hemiSky: 0xc8e2ff,
    hemiGround: 0xa88f44,
    hemiIntensity: 0.6,
    ambientColor: 0xfff2d0,
    ambientIntensity: 0.1,
    fogColor: 0xcde4f6,
    fogDensity: 0.0019,
    exposure: 1.0,
    cloudColor: 0xffffff,
    cloudShade: 0xbdd0e4,
    cloudAmount: 0.4,
    groundA: 0xb98f26,
    groundB: 0xd4a934,
    groundC: 0x6aa845,
    fieldColor: 0xe3b944,
    rock: 0x9a917e,
    snow: 0xf2f6fb,
    snowAmount: 0.2,
    shoulder: 0xa78f60,
    leafA: 0x4f9e3e,
    leafB: 0x74bd4c,
    leafC: 0x348a3e,
    coniferA: 0x2f7f52,
    coniferB: 0x1f6e44,
    coniferC: 0x4a9460,
    grass: 0xc9a83a,
    flowerA: 0xffd24a,
    flowerB: 0xffe38a,
    cactus: 0x5f9c50,
    bush: 0x7a9a42,
    weather: 'motes',
    particleA: 0xfff0a0,
    particleB: 0xffd860,
    haze: 0xc2daf0,
    hazePeak: 0xa4bcda,
    relief: 0.72,
  },
  /* 4 — 夏 · 苍翠山岳 */
  {
    skyTop: 0x0b59d0,
    skyHorizon: 0xb4daf6,
    skyGround: 0xa8cdee,
    sunColor: 0xfff6dc,
    sunIntensity: 3.35,
    sunAzimuth: 48,
    sunElevation: 56,
    hemiSky: 0xbfdcff,
    hemiGround: 0x447a58,
    hemiIntensity: 0.62,
    ambientColor: 0xe6f4ff,
    ambientIntensity: 0.1,
    fogColor: 0xc4e2f4,
    fogDensity: 0.0025,
    exposure: 1.0,
    cloudColor: 0xffffff,
    cloudShade: 0xb6c9e0,
    cloudAmount: 0.46,
    groundA: 0x2f7c3f,
    groundB: 0x5aa84f,
    groundC: 0x1d5c34,
    fieldColor: 0x98d47e,
    rock: 0x807d7a,
    snow: 0xf2f7fc,
    snowAmount: 1.0,
    shoulder: 0x7f7a70,
    leafA: 0x2f9c50,
    leafB: 0x5cc25c,
    leafC: 0x1f864c,
    coniferA: 0x12603f,
    coniferB: 0x217c4f,
    coniferC: 0x38925f,
    grass: 0x49a852,
    flowerA: 0xffd24a,
    flowerB: 0xff8a5a,
    cactus: 0x4f9a5c,
    bush: 0x3f9550,
    weather: 'motes',
    particleA: 0xfff6a0,
    particleB: 0xb8ff8a,
    haze: 0xb6d4ec,
    hazePeak: 0x7f9fc4,
    relief: 1.0,
  },
  /* 5 — 夏 · 赤焰沙海 */
  {
    skyTop: 0x1f80e0,
    skyHorizon: 0xf7d08f,
    skyGround: 0xeec98c,
    sunColor: 0xffefc2,
    sunIntensity: 3.5,
    sunAzimuth: 28,
    sunElevation: 58,
    hemiSky: 0xffdfae,
    hemiGround: 0xc08a48,
    hemiIntensity: 0.64,
    ambientColor: 0xffe6c2,
    ambientIntensity: 0.11,
    fogColor: 0xf5cf94,
    fogDensity: 0.003,
    exposure: 0.99,
    cloudColor: 0xffeccb,
    cloudShade: 0xe8c193,
    cloudAmount: 0.1,
    groundA: 0xd9a049,
    groundB: 0xe9b65e,
    groundC: 0xb37b42,
    fieldColor: 0xf0c070,
    rock: 0xa9683f,
    snow: 0xe0aa6a,
    snowAmount: 0.0,
    shoulder: 0xbb8a55,
    leafA: 0x8a9a4a,
    leafB: 0xa08a48,
    leafC: 0x6f8c42,
    coniferA: 0x5a7a45,
    coniferB: 0x4a6a3a,
    coniferC: 0x708a50,
    grass: 0xbb9645,
    flowerA: 0xff7f3a,
    flowerB: 0xffb84a,
    cactus: 0x3f8f4e,
    bush: 0x998a48,
    weather: 'dust',
    particleA: 0xeec78a,
    particleB: 0xdfa860,
    haze: 0xf2cd96,
    hazePeak: 0xc99258,
    relief: 0.88,
  },
  /* 6 — 秋 · 枫语原野 */
  {
    skyTop: 0x3368c0,
    skyHorizon: 0xffd4a2,
    skyGround: 0xf0c896,
    sunColor: 0xffd28e,
    sunIntensity: 2.95,
    sunAzimuth: 40,
    sunElevation: 29,
    hemiSky: 0xd6d6ec,
    hemiGround: 0xa87a48,
    hemiIntensity: 0.6,
    ambientColor: 0xffdcb4,
    ambientIntensity: 0.1,
    fogColor: 0xf0d0aa,
    fogDensity: 0.0024,
    exposure: 1.0,
    cloudColor: 0xffecd2,
    cloudShade: 0xd9b696,
    cloudAmount: 0.42,
    groundA: 0xab7c36,
    groundB: 0xcf9a46,
    groundC: 0xc45e2c,
    fieldColor: 0xdea44a,
    rock: 0x90806e,
    snow: 0xf4efe8,
    snowAmount: 0.25,
    shoulder: 0x99825f,
    leafA: 0xff7f2c,
    leafB: 0xd93a24,
    leafC: 0xffb837,
    coniferA: 0x536c40,
    coniferB: 0x3f5c32,
    coniferC: 0x6f7e42,
    grass: 0xbd944a,
    flowerA: 0xff6e2e,
    flowerB: 0xffc65a,
    cactus: 0x7f7c40,
    bush: 0xa36c32,
    weather: 'leaves',
    particleA: 0xff8428,
    particleB: 0xe0401f,
    haze: 0xecc8a4,
    hazePeak: 0xd2a17e,
    relief: 0.72,
  },
  /* 7 — 秋 · 暮色枫岭 */
  {
    skyTop: 0x22438c,
    skyHorizon: 0xffb880,
    skyGround: 0xecab7c,
    sunColor: 0xffbe78,
    sunIntensity: 2.8,
    sunAzimuth: 46,
    sunElevation: 22,
    hemiSky: 0xdbc6d2,
    hemiGround: 0x865a44,
    hemiIntensity: 0.58,
    ambientColor: 0xffd2ae,
    ambientIntensity: 0.1,
    fogColor: 0xe9bf9a,
    fogDensity: 0.003,
    exposure: 1.02,
    cloudColor: 0xffdcbe,
    cloudShade: 0xcf9f86,
    cloudAmount: 0.5,
    groundA: 0x99522e,
    groundB: 0xbd7c3e,
    groundC: 0x6c3f28,
    fieldColor: 0xd0944c,
    rock: 0x82705f,
    snow: 0xf0e6dc,
    snowAmount: 0.8,
    shoulder: 0x876f5e,
    leafA: 0xd9371f,
    leafB: 0xff7d2c,
    leafC: 0xffb83f,
    coniferA: 0x3f5432,
    coniferB: 0x5c5c32,
    coniferC: 0xc07a2c,
    grass: 0xab743c,
    flowerA: 0xff8a48,
    flowerB: 0xffc866,
    cactus: 0x7a6c3a,
    bush: 0x8a5230,
    weather: 'leaves',
    particleA: 0xff6c38,
    particleB: 0xffa23a,
    haze: 0xe6bc9c,
    hazePeak: 0xb98468,
    relief: 1.0,
  },
  /* 8 — 秋 · 流金戈壁 */
  {
    skyTop: 0x3874c0,
    skyHorizon: 0xffd194,
    skyGround: 0xecc38a,
    sunColor: 0xffcc80,
    sunIntensity: 3.05,
    sunAzimuth: 36,
    sunElevation: 27,
    hemiSky: 0xf0d6b6,
    hemiGround: 0xb88852,
    hemiIntensity: 0.6,
    ambientColor: 0xffdeb6,
    ambientIntensity: 0.11,
    fogColor: 0xeecb98,
    fogDensity: 0.0028,
    exposure: 1.0,
    cloudColor: 0xffe4c2,
    cloudShade: 0xd6b18c,
    cloudAmount: 0.3,
    groundA: 0xcc923e,
    groundB: 0xe0ae60,
    groundC: 0xa3663a,
    fieldColor: 0xecbc6e,
    rock: 0xb56a3c,
    snow: 0xe8b878,
    snowAmount: 0.0,
    shoulder: 0xac8252,
    leafA: 0xc9923c,
    leafB: 0xb87a32,
    leafC: 0xdcaa48,
    coniferA: 0x7a7a40,
    coniferB: 0x6a6a38,
    coniferC: 0x8f8a48,
    grass: 0xb98a45,
    flowerA: 0xffa44a,
    flowerB: 0xffcc78,
    cactus: 0x7a8c4c,
    bush: 0xa67c3e,
    weather: 'dust',
    particleA: 0xeec888,
    particleB: 0xdea962,
    haze: 0xe9c696,
    hazePeak: 0xbe8c5a,
    relief: 0.88,
  },
];

/* ------------------------------------------------------------------ */
/*  Pre-converted linear colour tables                                 */
/* ------------------------------------------------------------------ */

// All nine road sections keep their geometry while winter coats their terrain.
ZONE_LOOKS[WINTER_PALETTE] = {
  ...ZONE_LOOKS[1],
  skyTop: 0x7195bc, skyHorizon: 0xdde7ee, fogColor: 0xd4dfe8,
  sunColor: 0xfff4df, sunElevation: 26, sunIntensity: 2.3,
  hemiGround: 0xb9c8d4, cloudAmount: .72,
  groundA: 0xc2d3df, groundB: 0xeff3f4, groundC: 0xa6bac7, fieldColor: 0xdfe7eb,
  rock: 0x78838e, snow: 0xf4f7fb, snowAmount: 1, shoulder: 0xbdcbd1,
  leafA: 0xc2cfd6, leafB: 0x99acb4, leafC: 0x83969e,
  coniferA: 0x536d65, coniferB: 0x879e99, coniferC: 0xc1d1d2,
  grass: 0xb8bbac, bush: 0xb0bdbb, cactus: 0x8a9e94,
  haze: 0xe0e8ee, hazePeak: 0xa3b4c4,
  weather: 'snow', particleA: 0xffffff, particleB: 0xe0efff,
};

export interface ZoneColors {
  skyTop: THREE.Color;
  skyHorizon: THREE.Color;
  skyGround: THREE.Color;
  sunColor: THREE.Color;
  hemiSky: THREE.Color;
  hemiGround: THREE.Color;
  ambientColor: THREE.Color;
  fogColor: THREE.Color;
  cloudColor: THREE.Color;
  cloudShade: THREE.Color;
  groundA: THREE.Color;
  groundB: THREE.Color;
  groundC: THREE.Color;
  fieldColor: THREE.Color;
  rock: THREE.Color;
  snow: THREE.Color;
  shoulder: THREE.Color;
  leafA: THREE.Color;
  leafB: THREE.Color;
  leafC: THREE.Color;
  coniferA: THREE.Color;
  coniferB: THREE.Color;
  coniferC: THREE.Color;
  grass: THREE.Color;
  flowerA: THREE.Color;
  flowerB: THREE.Color;
  cactus: THREE.Color;
  bush: THREE.Color;
  particleA: THREE.Color;
  particleB: THREE.Color;
  haze: THREE.Color;
  hazePeak: THREE.Color;
  accent: THREE.Color;
}

function buildZoneColors(i: number): ZoneColors {
  const L = ZONE_LOOKS[i];
  return {
    skyTop: new THREE.Color(L.skyTop),
    skyHorizon: new THREE.Color(L.skyHorizon),
    skyGround: new THREE.Color(L.skyGround),
    sunColor: new THREE.Color(L.sunColor),
    hemiSky: new THREE.Color(L.hemiSky),
    hemiGround: new THREE.Color(L.hemiGround),
    ambientColor: new THREE.Color(L.ambientColor),
    fogColor: new THREE.Color(L.fogColor),
    cloudColor: new THREE.Color(L.cloudColor),
    cloudShade: new THREE.Color(L.cloudShade),
    groundA: new THREE.Color(L.groundA),
    groundB: new THREE.Color(L.groundB),
    groundC: new THREE.Color(L.groundC),
    fieldColor: new THREE.Color(L.fieldColor),
    rock: new THREE.Color(L.rock),
    snow: new THREE.Color(L.snow),
    shoulder: new THREE.Color(L.shoulder),
    leafA: new THREE.Color(L.leafA),
    leafB: new THREE.Color(L.leafB),
    leafC: new THREE.Color(L.leafC),
    coniferA: new THREE.Color(L.coniferA),
    coniferB: new THREE.Color(L.coniferB),
    coniferC: new THREE.Color(L.coniferC),
    grass: new THREE.Color(L.grass),
    flowerA: new THREE.Color(L.flowerA),
    flowerB: new THREE.Color(L.flowerB),
    cactus: new THREE.Color(L.cactus),
    bush: new THREE.Color(L.bush),
    particleA: new THREE.Color(L.particleA),
    particleB: new THREE.Color(L.particleB),
    haze: new THREE.Color(L.haze),
    hazePeak: new THREE.Color(L.hazePeak),
    accent: new THREE.Color(i === WINTER_PALETTE ? '#c1def2' : ZONE_DEFS[i].accent),
  };
}

export const ZONE_COLORS: ZoneColors[] = ZONE_LOOKS.map((_, i) => buildZoneColors(i));

/* ------------------------------------------------------------------ */
/*  Runtime blended look (mutable, no per-frame allocations)           */
/* ------------------------------------------------------------------ */

export interface LookRuntime {
  skyTop: THREE.Color;
  skyHorizon: THREE.Color;
  skyGround: THREE.Color;
  sunColor: THREE.Color;
  sunIntensity: number;
  /** Unit vector pointing from the ground toward the sun. */
  sunDir: THREE.Vector3;
  hemiSky: THREE.Color;
  hemiGround: THREE.Color;
  hemiIntensity: number;
  ambientColor: THREE.Color;
  ambientIntensity: number;
  fogColor: THREE.Color;
  fogDensity: number;
  exposure: number;
  cloudColor: THREE.Color;
  cloudShade: THREE.Color;
  cloudAmount: number;
  haze: THREE.Color;
  hazePeak: THREE.Color;
  snow: THREE.Color;
  snowAmount: number;
  relief: number;
  particleA: THREE.Color;
  particleB: THREE.Color;
  accent: THREE.Color;
  /* zone a / b info for derived logic */
  a: number;
  b: number;
  t: number;
}

export function createLookRuntime(): LookRuntime {
  return {
    skyTop: new THREE.Color(),
    skyHorizon: new THREE.Color(),
    skyGround: new THREE.Color(),
    sunColor: new THREE.Color(),
    sunIntensity: 1,
    sunDir: new THREE.Vector3(0, 1, 0),
    hemiSky: new THREE.Color(),
    hemiGround: new THREE.Color(),
    hemiIntensity: 1,
    ambientColor: new THREE.Color(),
    ambientIntensity: 1,
    fogColor: new THREE.Color(),
    fogDensity: 0.003,
    exposure: 1,
    cloudColor: new THREE.Color(),
    cloudShade: new THREE.Color(),
    cloudAmount: 0.5,
    haze: new THREE.Color(),
    hazePeak: new THREE.Color(),
    snow: new THREE.Color(),
    snowAmount: 0.5,
    relief: 0.6,
    particleA: new THREE.Color(),
    particleB: new THREE.Color(),
    accent: new THREE.Color(),
    a: 0,
    b: 0,
    t: 0,
  };
}

const DEG = Math.PI / 180;
const _sunA = new THREE.Vector3();
const _sunB = new THREE.Vector3();

function sunVector(azimuth: number, elevation: number, out: THREE.Vector3): THREE.Vector3 {
  const az = azimuth * DEG;
  const el = elevation * DEG;
  const ce = Math.cos(el);
  return out.set(Math.sin(az) * ce, Math.sin(el), -Math.cos(az) * ce);
}

/** Blend the palettes of zone a and zone b into `out`. */
export function blendLook(a: number, b: number, t: number, out: LookRuntime): void {
  const LA = ZONE_LOOKS[a];
  const LB = ZONE_LOOKS[b];
  const CA = ZONE_COLORS[a];
  const CB = ZONE_COLORS[b];
  out.a = a;
  out.b = b;
  out.t = t;

  out.skyTop.copy(CA.skyTop).lerp(CB.skyTop, t);
  out.skyHorizon.copy(CA.skyHorizon).lerp(CB.skyHorizon, t);
  out.skyGround.copy(CA.skyGround).lerp(CB.skyGround, t);
  out.sunColor.copy(CA.sunColor).lerp(CB.sunColor, t);
  out.sunIntensity = LA.sunIntensity + (LB.sunIntensity - LA.sunIntensity) * t;
  sunVector(LA.sunAzimuth, LA.sunElevation, _sunA);
  sunVector(LB.sunAzimuth, LB.sunElevation, _sunB);
  out.sunDir.copy(_sunA).lerp(_sunB, t);
  if (out.sunDir.lengthSq() < 1e-6) out.sunDir.set(0, 1, 0);
  out.sunDir.normalize();

  out.hemiSky.copy(CA.hemiSky).lerp(CB.hemiSky, t);
  out.hemiGround.copy(CA.hemiGround).lerp(CB.hemiGround, t);
  out.hemiIntensity = LA.hemiIntensity + (LB.hemiIntensity - LA.hemiIntensity) * t;
  out.ambientColor.copy(CA.ambientColor).lerp(CB.ambientColor, t);
  out.ambientIntensity = LA.ambientIntensity + (LB.ambientIntensity - LA.ambientIntensity) * t;

  out.fogColor.copy(CA.fogColor).lerp(CB.fogColor, t);
  out.fogDensity = LA.fogDensity + (LB.fogDensity - LA.fogDensity) * t;
  out.exposure = LA.exposure + (LB.exposure - LA.exposure) * t;

  out.cloudColor.copy(CA.cloudColor).lerp(CB.cloudColor, t);
  out.cloudShade.copy(CA.cloudShade).lerp(CB.cloudShade, t);
  out.cloudAmount = LA.cloudAmount + (LB.cloudAmount - LA.cloudAmount) * t;

  out.haze.copy(CA.haze).lerp(CB.haze, t);
  out.hazePeak.copy(CA.hazePeak).lerp(CB.hazePeak, t);
  out.snow.copy(CA.snow).lerp(CB.snow, t);
  out.snowAmount = LA.snowAmount + (LB.snowAmount - LA.snowAmount) * t;
  out.relief = LA.relief + (LB.relief - LA.relief) * t;

  out.particleA.copy(CA.particleA).lerp(CB.particleA, t);
  out.particleB.copy(CA.particleB).lerp(CB.particleB, t);
  out.accent.copy(CA.accent).lerp(CB.accent, t);
}

/** Dominant weather kind for a blended position. */
export function weatherAt(a: number, b: number, t: number): WeatherKind {
  return ZONE_LOOKS[t < 0.5 ? a : b].weather;
}
