import type * as THREE from 'three';
import type { TouchControl } from './catalog';
export type { TouchControl };

/* ------------------------------------------------------------------ */
/*  Core enums                                                         */
/* ------------------------------------------------------------------ */

export type CarId = 'aventador' | 'huayra' | 'veyron';
export const SEASONS = ['spring', 'summer', 'autumn', 'winter'] as const;
export type SeasonId = (typeof SEASONS)[number];
export type BiomeId = 'plains' | 'mountain' | 'desert';
export type TransmissionMode = 'auto';
export type CameraMode = 'chase' | 'hood' | 'cockpit' | 'cinematic';
export type GamePhase = 'menu' | 'driving' | 'paused';
export type QualityLevel = 'low' | 'medium' | 'high';

/* ------------------------------------------------------------------ */
/*  Car catalogue                                                      */
/* ------------------------------------------------------------------ */

export interface PaintOption {
  name: string;
  nameZh: string;
  hex: string;
}

export interface CarStats {
  /** 0–100 display bars */
  power: number;
  handling: number;
  speed: number;
}

export interface CarSpec {
  id: CarId;
  brand: string;
  brandZh: string;
  model: string;
  modelZh: string;
  tagline: string;
  description: string;
  engine: string;
  engineZh: string;
  drivetrainZh: string;
  powerHp: number;
  torqueNm: number;
  weightKg: number;
  zeroTo100: number;
  topSpeedKmh: number;
  /** Engine redline in rpm */
  redline: number;
  idleRpm: number;
  /** 1st → top gear. Index 0 is 1st gear. */
  gearRatios: number[];
  finalDrive: number;
  /** Effective rolling radius in metres */
  wheelRadius: number;
  /** Drag area Cd·A in m² */
  dragCdA: number;
  /** Downforce coefficient (used for high-speed stability) */
  downforce: number;
  lengthM: number;
  widthM: number;
  heightM: number;
  wheelbaseM: number;
  accent: string;
  paints: PaintOption[];
  stats: CarStats;
}

/* ------------------------------------------------------------------ */
/*  Car visuals (src/game/cars.ts)                                     */
/* ------------------------------------------------------------------ */

export type PaintSet = string | { primary: string; secondary?: string; accent?: string };

export interface CarVisualState {
  dt: number;
  /** Forward speed in m/s */
  speed: number;
  rpm: number;
  /** 0-based gear index */
  gear: number;
  /** Steering input, -1 (full left) … +1 (full right) */
  steer: number;
  /** 0…1 */
  throttle: number;
  /** 0…1 (service brake) */
  brake: number;
  handbrake: boolean;
  boosting: boolean;
  shifting: boolean;
  smartDrive: boolean;
  /** Rear/front brake lights are brighter when true */
  braking: boolean;
  /** Wheel-slip amount 0…1 */
  wheelSlip: number;
}

export interface CameraAnchors {
  /** Chase camera offset in car-local space (rear is +Z, up is +Y). */
  chase: THREE.Vector3;
  /** Hood camera position in car-local space. */
  hood: THREE.Vector3;
  /** Driver eye position in car-local space. */
  cockpit: THREE.Vector3;
  /** Elevated cinematic/drone offset in car-local space. */
  cinematicOffset: THREE.Vector3;
  /** World-space target height above the car origin that cameras look at. */
  lookHeight: number;
}

export interface CarVisual {
  /** Root group. Origin is on the ground at the centre of the car. Forward is -Z. */
  readonly group: THREE.Group;
  readonly anchors: CameraAnchors;
  /** World-space exhaust tips (for flames / backfire particles). */
  readonly exhaustPoints: THREE.Object3D[];
  /** Optional wheel contact positions for smoke / dust effects. */
  readonly rearWheelPoints: THREE.Object3D[];
  setPaint(paint: PaintSet): void;
  setHeadlights(on: boolean): void;
  /** Called every frame. Owns wheel spin/steer, lights, flames and small aero animations. */
  update(state: CarVisualState): void;
  dispose(): void;
}

/* ------------------------------------------------------------------ */
/*  World / road (src/game/world.ts)                                   */
/* ------------------------------------------------------------------ */

/**
 * Road convention: the car's local forward is -Z.
 * Tangent T = (tx, tz) points toward increasing s and is normalised.
 * Right vector R = (rx, rz) = (-tz, tx); positive `lateral` is to the right.
 * yaw is the car rotation.y so that its local -Z aligns with T:
 *   T = (-sin(yaw), -cos(yaw)),  R = (cos(yaw), -sin(yaw)).
 */
export interface RoadSample {
  s: number;
  /** Centreline world position at the road surface. */
  x: number;
  y: number;
  z: number;
  /** Heading for car.rotation.y (forward = -Z). */
  yaw: number;
  tx: number;
  tz: number;
  rx: number;
  rz: number;
  /** Signed curvature d(yaw)/ds in 1/m. Positive = left-hand bend. */
  curvature: number;
  /** dy/ds along the road. */
  slope: number;
  /** Half width of the asphalt in metres. */
  halfWidth: number;
}

export interface ZoneInfo {
  index: number;
  season: SeasonId;
  biome: BiomeId;
  /** Chinese display name, e.g. "春 · 花海平原" */
  name: string;
  nameEn: string;
  subtitle: string;
  accent: string;
  startS: number;
  endS: number;
}

export interface EnvironmentInfo {
  season: SeasonId;
  seasonZh: string;
  biome: BiomeId;
  biomeZh: string;
  zoneIndex: number;
  zoneName: string;
  zoneNameEn: string;
  zoneSubtitle: string;
  zoneAccent: string;
  /** 0…1 progress through the current zone. */
  progress: number;
  zoneLength: number;
  /** Metres until the next zone begins. */
  nextZoneIn: number;
  cycleLength: number;
  /** How many complete 9-zone cycles have been passed. */
  cycleIndex: number;
}

export interface Road {
  /** Must work for any s, extending the road lazily if needed. */
  sample(s: number): RoadSample;
  environmentAt(s: number): EnvironmentInfo;
  readonly zones: ZoneInfo[];
  readonly cycleLength: number;
}

export interface World {
  readonly group: THREE.Group;
  readonly road: Road;
  readonly zones: ZoneInfo[];
  /** Stream chunks, animate weather, sky, lights and particles around focusS. */
  update(dt: number, focusS: number, camera: THREE.PerspectiveCamera): void;
  groundHeight(s: number, lateral: number): number;
  changeSeason(direction: 1 | -1): SeasonId;
  setQuality(quality: QualityLevel): void;
  getQuality(): QualityLevel;
  dispose(): void;
}

export interface WorldOptions {
  seed?: number;
  quality?: QualityLevel;
}

/* ------------------------------------------------------------------ */
/*  Vehicle physics (src/game/physics.ts)                              */
/* ------------------------------------------------------------------ */

export interface DriveInput {
  throttle: number;
  brake: number;
  /** -1 (left) … +1 (right) */
  steer: number;
  handbrake: boolean;
  boost: boolean;
  dt: number;
}

export interface VehicleState {
  specId: CarId;
  /** Position along the road in metres. */
  s: number;
  /** Lateral offset from centreline, + = right, metres. */
  lateral: number;
  lateralVel: number;
  /** Forward speed in m/s (>= 0). */
  speed: number;
  /** Visual slip / drift yaw relative to road tangent in radians (+ = nose left). */
  yawOffset: number;
  /** Actual travel heading relative to the road tangent (+ = left). */
  travelYawOffset: number;
  /** 0-based gear index. */
  gear: number;
  rpm: number;
  throttle: number;
  brake: number;
  /** Smoothed steering, -1…+1 */
  steer: number;
  /** Nitro reserve 0…1 */
  boost: number;
  boosting: boolean;
  shiftTimer: number;
  shifting: boolean;
  limiter: boolean;
  offRoad: boolean;
  /** 0…1, for tyre smoke / audio */
  wheelSlip: number;
  /** Lateral acceleration in g (signed, + = to the right) */
  gForce: number;
  /** Longitudinal acceleration in m/s² */
  acceleration: number;
  /** Effective gearbox mode (auto while smartDrive is engaged). */
  transmission: TransmissionMode;
  smartDrive: boolean;
  /** Short human-readable status of the smart driver, e.g. "弯道减速". */
  smartStatus: string;
  /** Total forward distance driven in this session, metres. */
  odometer: number;
}

/* ------------------------------------------------------------------ */
/*  UI / HUD contract (src/game/ui.ts)                                 */
/* ------------------------------------------------------------------ */

export interface HudState {
  phase: GamePhase;
  carId: CarId;
  paintHex: string;
  /** km/h, rounded for display */
  speedKmh: number;
  rpm: number;
  redline: number;
  /** 0-based gear index */
  gear: number;
  gearCount: number;
  transmission: TransmissionMode;
  smartDrive: boolean;
  /** 0…1 nitro reserve */
  boost: number;
  boosting: boolean;
  throttle: number;
  brake: number;
  /** -1…+1 */
  steer: number;
  cameraMode: CameraMode;
  environment: EnvironmentInfo;
  /** Distance driven this session in metres */
  odometerM: number;
  /** Metres driven inside the current zone */
  zoneProgressM: number;
  offRoad: boolean;
  shifting: boolean;
  limiter: boolean;
  /** Lateral acceleration in g */
  gForce: number;
  quality: QualityLevel;
  muted: boolean;
  fps: number;
  sessionTimeSec: number;
  topSpeedKmh: number;
  /** Optional short status line from the smart driver, e.g. "弯道减速" */
  smartStatus?: string;
}

export interface ZoneToastOptions {
  kicker?: string;
  title: string;
  subtitle?: string;
  glyph?: string;
  accent?: string;
  /** milliseconds, default 3800 */
  durationMs?: number;
}

export interface UIActions {
  /** Menu: a car card or paint swatch was selected (3D preview should change). */
  onSelectCar(carId: CarId, paintHex: string): void;
  /** Menu: start driving with the chosen car and paint. */
  onStart(carId: CarId, paintHex: string): void;
  onResume(): void;
  onRestart(): void;
  onExitToMenu(): void;
  onTogglePause(): void;
  onSeason(direction: 1 | -1): void;
  onToggleSmartDrive(): void;
  onCycleCamera(): void;
  onSetCamera(mode: CameraMode): void;
  onToggleMute(): void;
  onSetQuality(quality: QualityLevel): void;
  /** Mobile/touch on-screen controls pressed or released. */
  onTouchControl(control: TouchControl, pressed: boolean): void;
}

export interface UIHandle {
  /** Called every frame; must be cheap and idempotent. */
  update(state: HudState): void;
  /** Zone-entry banner. */
  showToast(options: ZoneToastOptions): void;
  /** Small transient notification, e.g. "已切换至秋季". */
  notify(text: string, tone?: 'info' | 'success' | 'warn'): void;
  getSelected(): { carId: CarId; paintHex: string };
  dispose(): void;
}

/* ------------------------------------------------------------------ */
/*  Audio contract (src/game/audio.ts)                                 */
/* ------------------------------------------------------------------ */

export interface AudioDriveState {
  dt: number;
  rpm: number;
  redline: number;
  throttle: number;
  speed: number;
  boosting: boolean;
  smartDrive: boolean;
  offRoad: boolean;
  shifting: boolean;
  paused: boolean;
}

export interface AudioEngine {
  /** Must be called from a user gesture. Safe to call repeatedly. */
  init(): Promise<void>;
  update(state: AudioDriveState): void;
  setMuted(muted: boolean): void;
  isMuted(): boolean;
  setVolume(volume: number): void;
  /** Short mechanical/backfire accent on gear change. */
  shift(direction: 1 | -1, throttle?: number): void;
  playClick(): void;
  playStart(): void;
  dispose(): void;
}
