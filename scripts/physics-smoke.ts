/**
 * physics-smoke.ts — validation for VehiclePhysics (src/game/physics.ts)
 *
 * Run: node node_modules/tsx/dist/cli.mjs scripts/physics-smoke.ts
 */
import { CAR_BY_ID, CAR_LIST } from '../src/game/catalog';
import { InputManager } from '../src/game/input';
import { RoadPath } from '../src/game/world-road';
import { VehiclePhysics } from '../src/game/physics';
import type { CarSpec, DriveInput, EnvironmentInfo, Road, RoadSample, VehicleState } from '../src/game/types';

/* ------------------------------------------------------------------ */
/*  Harness                                                            */
/* ------------------------------------------------------------------ */

class Results {
  rows: { name: string; pass: boolean; detail: string }[] = [];
  add(name: string, pass: boolean, detail: string): void {
    this.rows.push({ name, pass, detail });
    // console.log(`${pass ? 'PASS' : 'FAIL'}  ${name}  ${detail}`);
  }
  section(title: string): void {
    console.log(`\n=== ${title} ===`);
  }
  summary(): boolean {
    let fails = 0;
    for (const r of this.rows) {
      if (!r.pass) fails++;
      console.log(`  ${r.pass ? 'PASS' : 'FAIL'}  ${r.name}${r.detail ? '  — ' + r.detail : ''}`);
    }
    return fails === 0;
  }
}
const R = new Results();

const DT = 1 / 120;
const KMH = 3.6;

function makeInput(): DriveInput {
  return { throttle: 0, brake: 0, steer: 0, handbrake: false, boost: false, dt: DT };
}

function stateIsFinite(st: VehicleState): boolean {
  return (
    Number.isFinite(st.s) &&
    Number.isFinite(st.lateral) &&
    Number.isFinite(st.lateralVel) &&
    Number.isFinite(st.speed) &&
    Number.isFinite(st.yawOffset) &&
    Number.isFinite(st.rpm) &&
    Number.isFinite(st.boost) &&
    Number.isFinite(st.wheelSlip) &&
    Number.isFinite(st.gForce) &&
    Number.isFinite(st.acceleration) &&
    Number.isFinite(st.odometer) &&
    Number.isFinite(st.throttle) &&
    Number.isFinite(st.brake) &&
    Number.isFinite(st.steer)
  );
}

function fmt(n: number, digits = 1): string {
  return Number.isFinite(n) ? n.toFixed(digits) : String(n);
}

/* ------------------------------------------------------------------ */
/*  Synthetic roads                                                    */
/* ------------------------------------------------------------------ */

/** Smooth trapezoid: 0 → amp over `ramp`, hold `len`, amp → 0 over `ramp`. */
function trapezoid(s: number, start: number, ramp: number, len: number, amp: number): number {
  const x = s - start;
  if (x <= 0) return 0;
  if (x < ramp) {
    const t = x / ramp;
    return amp * t * t * (3 - 2 * t);
  }
  if (x < ramp + len) return amp;
  if (x < 2 * ramp + len) {
    const t = 1 - (x - ramp - len) / ramp;
    return amp * t * t * (3 - 2 * t);
  }
  return 0;
}

/** 2.4 km periodic road: straights, sweeping bends, tight bends, an S-bend and hill slopes. */
const CURVED_PERIOD = 2400;
function curvedKappa(s: number): number {
  const x = ((s % CURVED_PERIOD) + CURVED_PERIOD) % CURVED_PERIOD;
  let k = 0;
  k += trapezoid(x, 160, 70, 180, 0.0032); // long left
  k += trapezoid(x, 520, 50, 120, -0.0045); // tight right
  k += trapezoid(x, 800, 60, 100, 0.0042); // tight left
  k += trapezoid(x, 1060, 55, 80, -0.0038); // S-bend: right ...
  k += trapezoid(x, 1205, 55, 80, 0.0038); // ... then left
  k += trapezoid(x, 1460, 45, 85, -0.0048); // very tight right
  k += trapezoid(x, 1730, 90, 230, 0.0026); // long sweeping left
  k += trapezoid(x, 2110, 60, 110, -0.0034); // right
  return k;
}
function curvedSlope(s: number): number {
  return 0.05 * Math.sin(s / 260) + 0.02 * Math.sin(s / 95);
}

function makeRoad(kappaAt: (s: number) => number, slopeAt: (s: number) => number, halfWidth = 5.5): Road {
  const sample = (s: number): RoadSample => ({
    s,
    x: 0,
    y: 0,
    z: -s,
    yaw: 0,
    tx: 0,
    tz: -1,
    rx: 1,
    rz: 0,
    curvature: kappaAt(s),
    slope: slopeAt(s),
    halfWidth,
  });
  const env: EnvironmentInfo = {
    season: 'spring',
    seasonZh: '春',
    biome: 'plains',
    biomeZh: '平原',
    zoneIndex: 0,
    zoneName: 'test',
    zoneNameEn: 'TEST',
    zoneSubtitle: '',
    zoneAccent: '#ffffff',
    progress: 0,
    zoneLength: 1000,
    nextZoneIn: 1000,
    cycleLength: 9000,
    cycleIndex: 0,
  };
  return { sample, environmentAt: () => env, zones: [], cycleLength: 9000 };
}

const straight = makeRoad(() => 0, () => 0);
const hillyStraight = makeRoad(() => 0, curvedSlope);
const curved = makeRoad(curvedKappa, curvedSlope);

/* ------------------------------------------------------------------ */
/*  1. Full-throttle auto from rest                                    */
/* ------------------------------------------------------------------ */

interface AccelRun {
  t100: number;
  speed40: number;
  speed60: number;
  speed90: number;
  topSpeed: number;
  settleTime: number;
  rpmMin: number;
  rpmMax: number;
  nan: boolean;
  gearAtTop: number;
  accelPeak: number;
}
function fullThrottleAuto(spec: CarSpec, road: Road, boost = false, maxTime = 170): AccelRun {
  const phys = new VehiclePhysics(spec);
  const inp = makeInput();
  inp.throttle = 1;
  inp.boost = boost;
  let t100 = NaN;
  let speed40 = 0;
  let speed60 = 0;
  let speed90 = 0;
  let prevKmh = 0;
  let rpmMin = Infinity;
  let rpmMax = -Infinity;
  let nan = false;
  let accelPeak = 0;
  let settleTime = -1;
  const speeds: number[] = [];
  const steps = Math.round(maxTime / DT);
  let i = 0;
  for (; i < steps; i++) {
    inp.dt = DT;
    const st = phys.step(inp, road);
    const t = (i + 1) * DT;
    if (!stateIsFinite(st)) nan = true;
    const kmh = st.speed * KMH;
    if (Number.isNaN(t100) && kmh >= 100) t100 = t - DT + ((100 - prevKmh) / Math.max(1e-6, kmh - prevKmh)) * DT;
    if (t >= 40 && speed40 === 0) speed40 = kmh;
    if (t >= 60 && speed60 === 0) speed60 = kmh;
    if (t >= 90 && speed90 === 0) speed90 = kmh;
    rpmMin = Math.min(rpmMin, st.rpm);
    rpmMax = Math.max(rpmMax, st.rpm);
    accelPeak = Math.max(accelPeak, st.acceleration);
    speeds.push(st.speed);
    prevKmh = kmh;
    // "settled" = speed changed < 0.1 km/h over the last 3 s while already at speed
    if (t > 15 && kmh > 150) {
      const back = Math.round(3 / DT);
      if (speeds.length > back && (speeds[speeds.length - 1] - speeds[speeds.length - 1 - back]) * KMH < 0.1) {
        settleTime = t;
        break;
      }
    }
  }
  return {
    t100,
    speed40,
    speed60,
    speed90,
    topSpeed: phys.state.speed * KMH,
    settleTime: settleTime > 0 ? settleTime : maxTime,
    rpmMin,
    rpmMax,
    nan,
    gearAtTop: phys.state.gear + 1,
    accelPeak,
  };
}

R.section('1. Full-throttle auto from rest (straight)');
const accelRuns: Record<string, AccelRun> = {};
const accelTable: string[] = [];
for (const spec of CAR_LIST) {
  const r = fullThrottleAuto(spec, straight);
  accelRuns[spec.id] = r;
  const pass =
    Math.abs(r.t100 - spec.zeroTo100) <= 0.5 &&
    Math.abs(r.topSpeed - spec.topSpeedKmh) <= 5 &&
    !r.nan &&
    r.rpmMin >= spec.idleRpm * 0.85 - 1e-6 &&
    r.rpmMax <= spec.redline + 250 + 1e-6;
  R.add(
    `${spec.id} 0-100 / top speed`,
    pass,
    `0-100 ${fmt(r.t100, 2)} s (spec ${spec.zeroTo100}) | 40 s ${fmt(r.speed40, 1)} / 60 s ${fmt(r.speed60, 1)} km/h | top ${fmt(r.topSpeed, 1)} km/h (spec ${spec.topSpeedKmh}, settled ${fmt(r.settleTime, 1)} s) | rpm ${fmt(r.rpmMin, 0)}–${fmt(r.rpmMax, 0)} | gear ${r.gearAtTop} | peak a ${fmt(r.accelPeak, 2)} m/s²`,
  );
  accelTable.push(
    `  ${spec.model.padEnd(16)} 0-100: ${fmt(r.t100, 2)} s (spec ${spec.zeroTo100})   40 s: ${fmt(r.speed40, 1)} km/h   top: ${fmt(r.topSpeed, 1)} km/h (spec ${spec.topSpeedKmh})   settle: ${fmt(r.settleTime, 0)} s`,
  );
}
console.log(accelTable.join('\n'));

// Veyron must be quickest off the line, Huayra slowest
{
  const va = accelRuns['aventador'];
  const vh = accelRuns['huayra'];
  const vv = accelRuns['veyron'];
  R.add('Veyron fastest off the line / Huayra slowest', vv.t100 < va.t100 && va.t100 < vh.t100, `100 km/h: aventador ${fmt(va.t100, 2)} s, huayra ${fmt(vh.t100, 2)} s, veyron ${fmt(vv.t100, 2)} s`);
}

/* ------------------------------------------------------------------ */
/*  2. Controlled drift                                                  */
/* ------------------------------------------------------------------ */

R.section('2. Controlled drift');

for (const side of [-1, 1]) {
  const samples = [0.0006, 0.0018, 0.0032].map(curvature => {
    const kappa = -side * curvature; // positive curvature is left, positive steer is right
    const road = makeRoad(() => kappa, () => 0);
    const phys = new VehiclePhysics(CAR_BY_ID.aventador);
    phys.state.speed = 75 / KMH;
    const input = { ...makeInput(), throttle: 1, steer: side, handbrake: true };
    for (let frame = 0; frame < 120; frame++) phys.step(input, road);
    const st = phys.state;
    return {
      slip: -side * (st.yawOffset - st.travelYawOffset),
      turn: -side * (kappa * st.s + st.travelYawOffset),
      nose: -side * (kappa * st.s + st.yawOffset),
      inward: side * st.lateral,
      onRoad: !st.offRoad,
    };
  });
  const gentle = samples[0];
  R.add('Gentle drift displacement and nose angle, side ' + side,
    gentle.inward > 1.75 && gentle.inward < 2.3 && gentle.nose > 0 && gentle.nose < 24 * Math.PI / 180,
    fmt(gentle.inward, 2) + ' m toward inside lane, nose ' + fmt(gentle.nose * 180 / Math.PI) + ' deg');
  R.add('Drifting into a ' + (side < 0 ? 'left' : 'right') + ' bend scales tail angle and travel turn',
    samples.every((s, i) => s.onRoad && s.slip > 0 && s.turn > 0 &&
      (i === 0 || (s.slip > samples[i-1].slip + 0.05 && s.turn > samples[i-1].turn))),
    samples.map(s => fmt(s.slip * 180 / Math.PI) + ' deg').join(' / '));
}

function stepOnce(phys: VehiclePhysics, inp: DriveInput, road: Road): VehicleState {
  inp.dt = DT;
  return phys.step(inp, road);
}

for (const spec of CAR_LIST) {
  const phys = new VehiclePhysics(spec);
  const input = makeInput();
  phys.state.speed = 28;
  input.steer = .86;
  input.handbrake = true;
  for (let frame=0; frame<48; frame++) stepOnce(phys,input,straight);
  const slideYaw = phys.state.yawOffset;
  R.add(spec.id+' controlled slide',slideYaw < -.19 && slideYaw > -.5 && phys.state.wheelSlip > .45,
    'yaw '+slideYaw.toFixed(2)+' rad, slip '+phys.state.wheelSlip.toFixed(2));
  input.handbrake = false;
  input.steer = -.35;
  for (let frame=0; frame<36; frame++) stepOnce(phys,input,straight);
  input.steer = 0;
  for (let frame=0; frame<120; frame++) stepOnce(phys,input,straight);
  R.add(spec.id+' countersteer recovery',Math.abs(phys.state.yawOffset-phys.state.travelYawOffset)<.035 && phys.state.speed>19,
    'yaw '+phys.state.yawOffset.toFixed(3)+' rad, speed '+(phys.state.speed*3.6).toFixed(1)+' km/h');
}

/* ------------------------------------------------------------------ */
/*  3 & 4. Braking from 150 km/h                                       */
/* ------------------------------------------------------------------ */

R.section('3/4. Braking from 150 km/h (auto)');
const brakeTable: string[] = [];
for (const spec of CAR_LIST) {
  const phys = new VehiclePhysics(spec);
  const inp = makeInput();
  inp.throttle = 1;
  // accelerate to 150 km/h
  let guard = 0;
  while (phys.state.speed * KMH < 150 && guard++ < 120 * 30) stepOnce(phys, inp, straight);
  inp.throttle = 0;
  inp.brake = 1;
  const s0 = phys.state.s;
  let stopTime = 0;
  let minSpeed = Infinity;
  let minAccel = 0;
  let nan = false;
  let steps = 0;
  for (let i = 0; i < Math.round(15 / DT); i++) {
    const st = stepOnce(phys, inp, straight);
    steps++;
    if (!stateIsFinite(st)) nan = true;
    minSpeed = Math.min(minSpeed, st.speed);
    minAccel = Math.min(minAccel, st.acceleration);
    if (st.speed <= 0) {
      stopTime = (i + 1) * DT;
      break;
    }
  }
  const dist = phys.state.s - s0;
  // hold the brake for 2 more seconds: car must stay perfectly still
  const sStop = phys.state.s;
  let jitter = 0;
  let maxAbsAccel = 0;
  for (let i = 0; i < Math.round(2 / DT); i++) {
    const st = stepOnce(phys, inp, straight);
    jitter = Math.max(jitter, Math.abs(st.speed), Math.abs(st.lateral), Math.abs(st.speed));
    maxAbsAccel = Math.max(maxAbsAccel, Math.abs(st.acceleration));
    if (!stateIsFinite(st)) nan = true;
  }
  const afterStopMove = Math.abs(phys.state.s - sStop);
  const pass =
    !nan &&
    minSpeed >= 0 &&
    stopTime > 0 &&
    stopTime < 6 &&
    dist < 70 &&
    jitter < 1e-9 &&
    afterStopMove < 1e-9 &&
    minAccel > -1.75 * 9.81;
  R.add(
    `${spec.id}: braking 150→0 clean, < 70 m`,
    pass,
    `distance ${fmt(dist, 1)} m, time ${fmt(stopTime, 2)} s, peak decel ${fmt(-minAccel / 9.81, 2)} g, after-stop speed ${fmt(jitter, 6)} m/s, drift ${fmt(afterStopMove, 6)} m`,
  );
  brakeTable.push(`  ${spec.model.padEnd(16)} 150→0: ${fmt(dist, 1)} m in ${fmt(stopTime, 2)} s (peak ${fmt(-minAccel / 9.81, 2)} g)`);
}
console.log(brakeTable.join('\n'));

/* ------------------------------------------------------------------ */
/*  5. Smart drive                                                     */
/* ------------------------------------------------------------------ */

R.section('5. Smart drive (120 s, curved road, from rest)');
interface AiRun {
  maxLat: number;
  maxLatVel: number;
  minSpeed: number;
  maxSpeed: number;
  avgSpeed: number;
  offRoad: boolean;
  anyNaN: boolean;
  statuses: Set<string>;
  statusChanges: number;
  minRpm: number;
  maxRpm: number;
  launchPeakAccel: number;
  maxYaw: number;
  endS: number;
}
function runSmart(spec: CarSpec, road: Road, seconds: number, dt = DT): AiRun {
  const phys = new VehiclePhysics(spec);
  phys.setSmartDrive(true);
  const inp = makeInput();
  // driver input is deliberately ignored while smart drive is on
  inp.throttle = 0;
  inp.brake = 0;
  inp.steer = 0;
  let maxLat = 0;
  let maxLatVel = 0;
  let minSpeed = Infinity;
  let maxSpeed = 0;
  let sumSpeed = 0;
  let sumSteps = 0;
  let offRoad = false;
  let anyNaN = false;
  const statuses = new Set<string>();
  let statusChanges = 0;
  let lastStatus = phys.state.smartStatus;
  let minRpm = Infinity;
  let maxRpm = -Infinity;
  let launchPeakAccel = 0;
  let maxYaw = 0;
  const steps = Math.round(seconds / dt);
  for (let i = 0; i < steps; i++) {
    inp.dt = dt;
    const st = phys.step(inp, road);
    const t = (i + 1) * dt;
    if (!stateIsFinite(st)) anyNaN = true;
    maxLat = Math.max(maxLat, Math.abs(st.lateral));
    maxLatVel = Math.max(maxLatVel, Math.abs(st.lateralVel));
    if (t > 8) {
      minSpeed = Math.min(minSpeed, st.speed);
      sumSpeed += st.speed;
      sumSteps++;
    }
    maxSpeed = Math.max(maxSpeed, st.speed);
    if (st.offRoad) offRoad = true;
    statuses.add(st.smartStatus);
    if (st.smartStatus !== lastStatus) {
      statusChanges++;
      lastStatus = st.smartStatus;
    }
    minRpm = Math.min(minRpm, st.rpm);
    maxRpm = Math.max(maxRpm, st.rpm);
    if (t < 3) launchPeakAccel = Math.max(launchPeakAccel, st.acceleration);
    maxYaw = Math.max(maxYaw, Math.abs(st.yawOffset));
  }
  return {
    maxLat,
    maxLatVel,
    minSpeed,
    maxSpeed,
    avgSpeed: sumSpeed / Math.max(1, sumSteps),
    offRoad,
    anyNaN,
    statuses,
    statusChanges,
    minRpm,
    maxRpm,
    launchPeakAccel,
    maxYaw,
    endS: phys.state.s,
  };
}

const aiTable: string[] = [];
for (const spec of CAR_LIST) {
  const r = runSmart(spec, curved, 120, DT);
  const pass = r.maxLat < 3.0 && !r.offRoad && !r.anyNaN && r.avgSpeed * KMH > 95 && r.maxSpeed * KMH <= 235 && r.maxSpeed * KMH >= 150;
  R.add(
    `${spec.id}: smart drive curved 120 s`,
    pass,
    `max|lateral| ${fmt(r.maxLat, 2)} m | offRoad ${r.offRoad} | speed min/avg/max ${fmt(r.minSpeed * KMH, 0)}/${fmt(r.avgSpeed * KMH, 0)}/${fmt(r.maxSpeed * KMH, 0)} km/h | rpm ${fmt(r.minRpm, 0)}–${fmt(r.maxRpm, 0)} | status changes ${r.statusChanges} | launch peak a ${fmt(r.launchPeakAccel, 1)} m/s²`,
  );
  aiTable.push(
    `  ${spec.model.padEnd(16)} |lateral| max ${fmt(r.maxLat, 2)} m   speed min/avg/max ${fmt(r.minSpeed * KMH, 0)}/${fmt(r.avgSpeed * KMH, 0)}/${fmt(r.maxSpeed * KMH, 0)} km/h   statuses: ${[...r.statuses].join(' ')}`,
  );
}
console.log(aiTable.join('\n'));

// straight hilly road
{
  const spec = CAR_BY_ID.aventador;
  const r = runSmart(spec, hillyStraight, 120);
  R.add('aventador: smart drive straight+slopes 120 s', r.maxLat < 2.0 && !r.offRoad && !r.anyNaN && r.avgSpeed * KMH > 150, `max|lateral| ${fmt(r.maxLat, 2)} m | avg ${fmt(r.avgSpeed * KMH, 0)} km/h | max ${fmt(r.maxSpeed * KMH, 0)} km/h | statuses: ${[...r.statuses].join(' ')}`);
}

// abrupt limit-curvature bends (|κ| = 0.005 /m, alternating) for every car
{
  const tightKappa = (s: number): number => {
    const x = ((s % 1500) + 1500) % 1500;
    if (x >= 180 && x < 520) return 0.005;
    if (x >= 620 && x < 980) return -0.005;
    if (x >= 1080 && x < 1380) return 0.005;
    return 0;
  };
  const tight = makeRoad(tightKappa, curvedSlope);
  for (const spec of CAR_LIST) {
    const r = runSmart(spec, tight, 120);
    const pass = r.maxLat < 3.0 && !r.offRoad && !r.anyNaN && r.minSpeed * KMH > 90;
    R.add(`${spec.id}: smart drive abrupt |κ|=0.005 bends 120 s`, pass, `max|lateral| ${fmt(r.maxLat, 2)} m | speed min/avg/max ${fmt(r.minSpeed * KMH, 0)}/${fmt(r.avgSpeed * KMH, 0)}/${fmt(r.maxSpeed * KMH, 0)} km/h | offRoad ${r.offRoad}`);
  }
}

// status hysteresis: status must change rarely
for (const spec of CAR_LIST) {
  const r = runSmart(spec, curved, 120);
  R.add(`${spec.id}: smart status stable (no flicker)`, r.statusChanges <= 60, `${r.statusChanges} changes in 120 s; seen: ${[...r.statuses].join(' / ')}`);
}

// robustness with different dt
{
  let ok = true;
  const detail: string[] = [];
  for (const dt of [1 / 30, 1 / 60, 1 / 144]) {
    const r = runSmart(CAR_BY_ID.aventador, curved, 90, dt);
    const pass = r.maxLat < 3.0 && !r.offRoad && !r.anyNaN;
    if (!pass) ok = false;
    detail.push(`dt=1/${Math.round(1 / dt)}: max|l| ${fmt(r.maxLat, 2)} m, avg ${fmt(r.avgSpeed * KMH, 0)} km/h`);
  }
  R.add('smart drive robust to dt 1/30, 1/60, 1/144', ok, detail.join(' | '));
}

// toggling smart off restores manual input + transmission
{
  const spec = CAR_BY_ID.huayra;
  const phys = new VehiclePhysics(spec);
  const inp = makeInput();
  inp.throttle = 1;
  inp.steer = 0;
  // user drives manually in 1st for 2 s
  for (let i = 0; i < Math.round(2 / DT); i++) stepOnce(phys, inp, straight);
  const vManual = phys.state.speed * KMH;
  phys.setSmartDrive(true);
  const transOn = phys.state.transmission;
  // user input ignored while smart drives: hold brake + steer right, AI should keep cruising on the road
  inp.brake = 1;
  inp.throttle = 0;
  inp.steer = 1;
  let maxLat = 0;
  let stillDriving = true;
  for (let i = 0; i < Math.round(14 / DT); i++) {
    const st = stepOnce(phys, inp, curved);
    maxLat = Math.max(maxLat, Math.abs(st.lateral));
    if (st.brake > 0.3 || st.speed < 10) stillDriving = false;
  }
  const vSmart = phys.state.speed * KMH;
  // hand control back to the (braking, steering right) driver input
  phys.setSmartDrive(false);
  const transOff = phys.state.transmission;
  const sBefore = phys.state.speed;
  const latBefore = phys.state.lateral;
  for (let i = 0; i < Math.round(1.5 / DT); i++) stepOnce(phys, inp, straight);
  const brakeApplied = phys.state.brake > 0.8 && phys.state.speed < sBefore - 8;
  const steerApplied = phys.state.lateral > latBefore + 0.5 && phys.state.steer > 0.8;
  R.add(
    'smart toggle: auto while engaged, automatic shifting retained, driver regains control',
    transOn === 'auto' && transOff === 'auto' && stillDriving && maxLat < 3.0 && brakeApplied && steerApplied && phys.state.smartStatus === '' && vManual > 50 && vSmart > 50,
    `manual ${fmt(vManual, 0)} km/h → smart ${fmt(vSmart, 0)} km/h (max|l| ${fmt(maxLat, 2)} m, brake ignored=${stillDriving}) → off: trans=${transOff}, brake=${fmt(phys.state.brake, 2)}, Δv=${fmt(phys.state.speed - sBefore, 1)} m/s, Δlateral=${fmt(phys.state.lateral - latBefore, 2)} m, status='${phys.state.smartStatus}'`,
  );
  R.add('toggleSmartDrive returns new state', phys.toggleSmartDrive() === true && phys.toggleSmartDrive() === false && phys.state.smartDrive === false, 'true → false → false');
}

/* ------------------------------------------------------------------ */
/*  6. Boost                                                           */
/* ------------------------------------------------------------------ */

R.section('6. Boost (nitro)');
const boostTable: string[] = [];
for (const spec of CAR_LIST) {
  // acceleration comparison over 14 s
  const noB = new VehiclePhysics(spec);
  const inA = makeInput();
  inA.throttle = 1;
  for (let i = 0; i < Math.round(14 / DT); i++) stepOnce(noB, inA, straight);
  const vNoBoost = noB.state.speed * KMH;

  let vBoost = 0;
  let boostedTime = 0;
  let restartedWhileHeld = false;
  let tEmpty = 0;
  let reserveAtEmpty = 1;
  const physB = new VehiclePhysics(spec);
  const inB = makeInput();
  inB.throttle = 1;
  inB.boost = true;
  {
    let emptyAt = -1;
    for (let i = 0; i < Math.round(16 / DT); i++) {
      const st = stepOnce(physB, inB, straight);
      const t = (i + 1) * DT;
      if (st.boosting) {
        boostedTime += DT;
        if (emptyAt > 0) restartedWhileHeld = true;
      }
      if (t >= 14 && vBoost === 0) vBoost = st.speed * KMH;
      if (emptyAt < 0 && st.boost <= 0) {
        emptyAt = t;
        tEmpty = t;
        reserveAtEmpty = st.boost;
      }
    }
  }
  // release boost, regenerate for 5 s at a light cruise
  inB.boost = false;
  inB.throttle = 0.2;
  const reserveBeforeRegen = physB.state.boost;
  for (let i = 0; i < Math.round(5 / DT); i++) stepOnce(physB, inB, straight);
  const reserveAfterRegen = physB.state.boost;
  const regenGain = reserveAfterRegen - reserveBeforeRegen;

  // re-press boost after releasing: it must work again
  inB.boost = true;
  inB.throttle = 1;
  let reBoosted = false;
  for (let i = 0; i < Math.round(0.5 / DT); i++) {
    const st = stepOnce(physB, inB, straight);
    if (st.boosting) reBoosted = true;
  }

  // boost on top of steady top speed (top gear at WOT: no gear shifts, so the drain rate is clean)
  const steady = new VehiclePhysics(spec);
  const inS = makeInput();
  inS.throttle = 1;
  for (let i = 0; i < Math.round(110 / DT); i++) stepOnce(steady, inS, straight);
  const vTopBefore = steady.state.speed * KMH;
  const resStart = steady.state.boost;
  let vBoostTop = vTopBefore;
  let resAfter1s = resStart;
  inS.boost = true;
  const boostSteps = Math.round(5.7 / DT);
  for (let i = 0; i < boostSteps; i++) {
    const st = stepOnce(steady, inS, straight);
    vBoostTop = Math.max(vBoostTop, st.speed * KMH);
    if (i === Math.round(1 / DT) - 1) resAfter1s = st.boost;
  }
  const boostTopGain = vBoostTop - vTopBefore;
  const drainRate = resStart - resAfter1s;

  const drainOk = Math.abs(drainRate - 1 / 6) < 0.01 && boostedTime >= 6.0 && boostedTime <= 6.35 && tEmpty > 5.9 && tEmpty < 7.2 && reserveAtEmpty === 0;
  const regenOk = Math.abs(regenGain - 5 / 25) < 0.02;
  const pass = drainOk && regenOk && !restartedWhileHeld && reBoosted && vBoost > vNoBoost + 5 && boostTopGain > 5;
  R.add(
    `${spec.id}: boost accelerates harder, drains ≈6 s, regens 1/25 s⁻¹, raises top speed`,
    pass,
    `14 s: ${fmt(vBoost, 1)} vs ${fmt(vNoBoost, 1)} km/h (+${fmt(vBoost - vNoBoost, 1)}) | drain ${fmt(drainRate, 3)}/s (target 0.167), boosted time ${fmt(boostedTime, 2)} s, reserve empty at t=${fmt(tEmpty, 2)} s, restarts while held=${restartedWhileHeld}, re-press works=${reBoosted} | regen 5 s: +${fmt(regenGain, 3)} | top speed ${fmt(vTopBefore, 1)} → ${fmt(vBoostTop, 1)} km/h (+${fmt(boostTopGain, 1)})`,
  );
  boostTable.push(`  ${spec.model.padEnd(16)} 14 s WOT: boost ${fmt(vBoost, 1)} vs normal ${fmt(vNoBoost, 1)} km/h   reserve empty @ ${fmt(tEmpty, 2)} s   regen +${fmt(regenGain, 3)}/5 s   top ${fmt(vTopBefore, 1)} → ${fmt(vBoostTop, 1)} km/h`);
}
console.log(boostTable.join('\n'));

/* ------------------------------------------------------------------ */
/*  7. Extra handling checks                                           */
/* ------------------------------------------------------------------ */

R.section('7. Handling, shoulder, handbrake, dt robustness, reset');
for (const side of [-1, 1]) {
  // 14 m transitions either side of the 210 m arc give about 45 degrees.
  const bend = makeRoad(s => trapezoid(s, 0, 14, 210, -side / 285), () => 0);
  const phys = new VehiclePhysics(CAR_BY_ID.aventador);
  const keys = new InputManager(() => {});
  phys.state.speed = 180 / KMH;
  let maxOffset = 0, maxSlip = 0, minSpeed = 180;
  for (let frame = 0; frame < 900 && phys.state.s < 260; frame++) {
    const center = phys.state.s >= 231;
    keys.setTouch('steerRight', center || (side > 0 && frame < 31));
    keys.setTouch('steerLeft', center || (side < 0 && frame < 31));
    keys.setTouch('throttle', phys.state.speed * KMH < 180.5);
    const st = phys.step(keys.buildInput(DT), bend);
    maxOffset = Math.max(maxOffset, Math.abs(st.lateral));
    maxSlip = Math.max(maxSlip, Math.abs(st.yawOffset - st.travelYawOffset));
    minSpeed = Math.min(minSpeed, st.speed * KMH);
  }
  R.add('180 km/h manual grip sweep ' + (side < 0 ? 'left' : 'right'),
    phys.state.s >= 260 && maxOffset < 1.5 && maxSlip < .01 && minSpeed > 179,
    'max offset ' + fmt(maxOffset, 2) + ' m, minimum speed ' + fmt(minSpeed) + ' km/h');
}
{
  const spec = CAR_BY_ID.aventador;
  const steering = new InputManager(() => {});
  steering.setTouch('steerRight',true);
  for (let i=0;i<60;i++) steering.buildInput(DT);
  steering.setTouch('steerRight',false);
  const held = steering.buildInput(DT).steer;
  steering.setTouch('steerLeft',true);
  R.add('opposite direction takes effect on first input step', held===1 && steering.buildInput(DT).steer<0, 'previous steering '+held);

  const realRoad=new RoadPath(20260417);
  const free=new VehiclePhysics(spec);
  free.reset(1250);
  free.state.speed=20;
  const heading=realRoad.sample(free.state.s).yaw;
  for(let i=0;i<90;i++) free.step(makeInput(),realRoad);
  const tangent=realRoad.sample(free.state.s).yaw;
  R.add('holds world heading on a real curved road', Math.abs(tangent-heading)>.0001 &&
    Math.abs(tangent+free.state.travelYawOffset-heading)<.0002,'world heading drift '+(tangent+free.state.travelYawOffset-heading).toFixed(6));

  // curvature pushes the car to the outside (left bend, κ>0 → drift right = +lateral)
  const leftBend = makeRoad(() => 0.003, () => 0);
  const phys = new VehiclePhysics(spec);
  const inp = makeInput();
  inp.throttle = 1;
  let nan = false;
  for (let i = 0; i < Math.round(5 / DT); i++) {
    const st = stepOnce(phys, inp, leftBend);
    if (!stateIsFinite(st)) nan = true;
  }
  R.add(
    'an unsteered car holds world heading through a left bend',
    !nan && phys.state.lateral > 0.3 && Math.abs(leftBend.sample(0).curvature * phys.state.s + phys.state.travelYawOffset) < .0001,
    `after 5 s at ${fmt(phys.state.speed * KMH, 0)} km/h: lateral ${fmt(phys.state.lateral, 2)} m, lateralVel ${fmt(phys.state.lateralVel, 2)} m/s`,
  );

  // steering right moves the car right (straight road, 100 km/h)
  const p2 = new VehiclePhysics(spec);
  const i2 = makeInput();
  i2.throttle = 1;
  while (p2.state.speed * KMH < 100) stepOnce(p2, i2, straight);
  i2.throttle = 0.3;
  i2.steer = 1;
  for (let i = 0; i < Math.round(0.7 / DT); i++) stepOnce(p2, i2, straight);
  const latAfterSteer = p2.state.lateral;
  i2.steer = -1;
  for (let i = 0; i < Math.round(1.8 / DT); i++) stepOnce(p2, i2, straight);
  const latAfterCounter = p2.state.lateral;
  R.add(
    'steering: right steer moves right, counter-steer brings it back',
    latAfterSteer > 0.5 && latAfterCounter < latAfterSteer - 0.5,
    `lateral after 0.7 s right steer: ${fmt(latAfterSteer, 2)} m → after 1.8 s left steer: ${fmt(latAfterCounter, 2)} m`,
  );

  const course = p2.state.travelYawOffset;
  i2.steer = 0;
  for(let i=0;i<60;i++) stepOnce(p2,i2,straight);
  R.add('neutral wheels preserve the last travel heading', Math.abs(course)>.02 &&
    Math.abs(p2.state.travelYawOffset-course)<1e-6 && p2.state.lateral < latAfterCounter,
    'heading '+course.toFixed(3)+' -> '+p2.state.travelYawOffset.toFixed(3));

  // off-road / shoulder: steer hard right at WOT, then come back
  const p3 = new VehiclePhysics(spec);
  const i3 = makeInput();
  i3.throttle = 1;
  p3.state.speed = 25;
  p3.state.travelYawOffset = -.62;
  let wentOff = false;
  let maxAbsLat = 0;
  let anyNaN = false;
  let vOff = 0;
  for (let i = 0; i < Math.round(8 / DT); i++) {
    const st = stepOnce(p3, i3, straight);
    if (!stateIsFinite(st)) anyNaN = true;
    maxAbsLat = Math.max(maxAbsLat, Math.abs(st.lateral));
    if (st.offRoad) {
      wentOff = true;
      vOff = Math.max(vOff, st.speed * KMH);
    }
  }
  const clampedLat = p3.state.lateral;
  const stopped = p3.state.speed === 0;
  const stopS = p3.state.s;
  for (let i=0;i<60;i++) stepOnce(p3,i3,straight);
  const noRail = stopped && p3.state.s === stopS;
  i3.steer = -1;
  let backOn = false;
  for (let i = 0; i < Math.round(14 / DT); i++) {
    if (p3.state.travelYawOffset > .56) i3.steer = 0;
    const st = stepOnce(p3, i3, straight);
    if (!st.offRoad && Math.abs(st.lateral) < 3) backOn = true;
  }
  R.add(
    '60 m of drivable runoff; outer boundary stops travel and countersteering returns to road',
    !anyNaN && wentOff && maxAbsLat <= 65.5 + 1e-6 && vOff < 115 && clampedLat > 65 && noRail && backOn,
    `max|lateral| ${fmt(maxAbsLat, 2)} m (clamp ${fmt(65.5, 2)}), off-road max speed ${fmt(vOff, 1)} km/h, back on road: ${backOn}`,
  );

  // handbrake drift
  const p4 = new VehiclePhysics(spec);
  const i4 = makeInput();
  i4.throttle = 1;
  while (p4.state.speed * KMH < 150) stepOnce(p4, i4, straight);
  i4.throttle = 0.2;
  i4.steer = 1;
  i4.handbrake = true;
  let maxSlip = 0;
  let maxYaw = 0;
  let vAfterHb = 0;
  nan = false;
  const vHbStart = p4.state.speed;
  for (let k = 0; k < Math.round(1.2 / DT); k++) {
    const st = stepOnce(p4, i4, straight);
    if (!stateIsFinite(st)) nan = true;
    maxSlip = Math.max(maxSlip, st.wheelSlip);
    maxYaw = Math.max(maxYaw, Math.abs(st.yawOffset));
    vAfterHb = st.speed;
  }
  i4.handbrake = false;
  i4.steer = 0;
  i4.throttle = 1;
  for (let k = 0; k < Math.round(2 / DT); k++) stepOnce(p4, i4, straight);
  const yawBounded = maxYaw <= 0.70 && Math.abs(p4.state.yawOffset-p4.state.travelYawOffset) < 0.08;
  R.add(
    'handbrake: controlled speed loss, bounded slide, stable after release',
    !nan && maxSlip > 0.5 && maxYaw > 0.2 && (vHbStart - vAfterHb) * KMH > 5 && (vHbStart - vAfterHb) * KMH < 30 && yawBounded && p4.state.wheelSlip < 0.25,
    `speed ${fmt(vHbStart * KMH, 0)}→${fmt(vAfterHb * KMH, 0)} km/h in 1.2 s, wheelSlip max ${fmt(maxSlip, 2)}, |yawOffset| max ${fmt(maxYaw, 3)} rad, after release slip ${fmt(p4.state.wheelSlip, 2)}, yaw ${fmt(p4.state.yawOffset, 3)}`,
  );

  // dt robustness for acceleration
  {
    const ref = fullThrottleAuto(spec, straight, false, 6);
    const t100Ref = ref.t100;
    let ok = true;
    const detail: string[] = [`1/120: ${fmt(t100Ref, 3)} s`];
    for (const dt of [1 / 30, 1 / 60, 1 / 144]) {
      const p = new VehiclePhysics(spec);
      const ii = makeInput();
      ii.throttle = 1;
      ii.dt = dt;
      let t100 = NaN;
      let prev = 0;
      let bad = false;
      for (let i = 0; i < Math.round(8 / dt); i++) {
        const st = p.step(ii, straight);
        if (!stateIsFinite(st)) bad = true;
        const kmh = st.speed * KMH;
        if (Number.isNaN(t100) && kmh >= 100) t100 = (i + 1) * dt - dt + ((100 - prev) / Math.max(1e-6, kmh - prev)) * dt;
        prev = kmh;
      }
      if (bad || !(Math.abs(t100 - t100Ref) < 0.2)) ok = false;
      detail.push(`1/${Math.round(1 / dt)}: ${fmt(t100, 3)} s`);
    }
    R.add('0-100 robust to dt (1/30 … 1/144)', ok, detail.join(' | '));
  }

  // reset(): back to rest, keeps transmission + smartDrive flags
  {
    const p = new VehiclePhysics(spec);
    const ii = makeInput();
    ii.throttle = 1;
    for (let i = 0; i < Math.round(3 / DT); i++) stepOnce(p, ii, straight);
    p.setSmartDrive(true);
    p.reset(1234);
    const st = p.state;
    const ok =
      st.s === 1234 &&
      st.speed === 0 &&
      st.lateral === 0 &&
      st.gear === 0 &&
      st.odometer === 0 &&
      st.boost === 1 &&
      st.boosting === false &&
      st.smartDrive === true &&
      st.transmission === 'auto' &&
      st.smartStatus.length > 0;
    p.setSmartDrive(false);
    const ok2 = p.state.transmission === 'auto' && p.state.smartDrive === false && p.state.smartStatus === '';
    R.add('reset(): rest at s, full boost, odometer 0, keeps transmission + smart flags', ok && ok2, `s=${st.s}, speed=${st.speed}, gear=${st.gear + 1}, boost=${st.boost}, smart=${st.smartDrive}, trans=${st.transmission}`);
  }

  // external speed set (teleport / debug API): auto gearbox resyncs instead of sitting on the limiter
  {
    const p = new VehiclePhysics(spec);
    const ii = makeInput();
    p.state.speed = 140 / 3.6; // set directly, like the lead's debug teleport
    ii.throttle = 0.4;
    let bad = false;
    let maxRpm = 0;
    for (let i = 0; i < Math.round(3 / DT); i++) {
      const st = stepOnce(p, ii, straight);
      if (!stateIsFinite(st)) bad = true;
      maxRpm = Math.max(maxRpm, st.rpm);
    }
    R.add(
      'external speed set: auto resyncs to a sensible gear, rpm stays in range',
      !bad && p.state.gear >= 2 && p.state.gear <= 4 && maxRpm <= spec.redline + 250 && p.state.speed * KMH > 110,
      `speed set 140 km/h in 1st → after 3 s: gear ${p.state.gear + 1}, rpm max ${fmt(maxRpm, 0)}, speed ${fmt(p.state.speed * KMH, 0)} km/h`,
    );
  }

  // NaN / garbage input resilience
  {
    const p = new VehiclePhysics(spec);
    const ii = makeInput();
    ii.throttle = NaN;
    ii.brake = -Infinity;
    ii.steer = 7;
    ii.dt = NaN;
    let bad = false;
    for (let i = 0; i < 200; i++) {
      ii.throttle = i % 3 === 0 ? NaN : i % 3 === 1 ? 5 : 0.5;
      ii.steer = i % 2 === 0 ? 99 : -99;
      if (!stateIsFinite(stepOnce(p, ii, straight))) bad = true;
    }
    R.add('NaN / out-of-range input resilience', !bad && stateIsFinite(p.state), `state finite=${stateIsFinite(p.state)}, lateral=${fmt(p.state.lateral, 2)} m`);
  }
}

/* ------------------------------------------------------------------ */
/*  Summary                                                            */
/* ------------------------------------------------------------------ */

console.log('\n=== Validation summary ===');
const ok = R.summary();

// concise results table
console.log('\n=== Key results ===');
console.log('  car                dragScale  0-100 (spec)   40 s km/h   top km/h (spec)   settle s   brake 150→0   smart max|l|   smart avg km/h');
for (const spec of CAR_LIST) {
  const a = accelRuns[spec.id];
  const aiR = runSmart(spec, curved, 120);
  const p = new VehiclePhysics(spec);
  const dragScale = (p as unknown as { dragScale: number }).dragScale;
  const ii = makeInput();
  ii.throttle = 1;
  while (p.state.speed * KMH < 150) stepOnce(p, ii, straight);
  ii.throttle = 0;
  ii.brake = 1;
  const s0 = p.state.s;
  let dist = 0;
  for (let i = 0; i < Math.round(10 / DT); i++) {
    const st = stepOnce(p, ii, straight);
    if (st.speed <= 0) {
      dist = st.s - s0;
      break;
    }
  }
  console.log(
    `  ${spec.model.padEnd(16)}  ${fmt(dragScale, 3).padEnd(9)}  ${(fmt(a.t100, 2) + ' (' + spec.zeroTo100 + ')').padEnd(13)}  ${fmt(a.speed40, 1).padEnd(9)}  ${(fmt(a.topSpeed, 1) + ' (' + spec.topSpeedKmh + ')').padEnd(16)}  ${fmt(a.settleTime, 1).padEnd(8)}  ${(fmt(dist, 1) + ' m').padEnd(11)}  ${(fmt(aiR.maxLat, 2) + ' m').padEnd(12)}  ${fmt(aiR.avgSpeed * KMH, 0)} km/h`,
  );
}
console.log(`\n${ok ? 'ALL CHECKS PASSED' : 'SOME CHECKS FAILED'} (${R.rows.filter((r) => r.pass).length}/${R.rows.length})`);
process.exit(ok ? 0 : 1);
