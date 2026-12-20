import type { CarId, CarSpec, DriveInput, Road, RoadSample, VehicleState } from './types';
import { MAX_CURVATURE } from './world-road';

/* ================================================================== */
/*  Tuning constants                                                   */
/* ================================================================== */

const G = 9.81;
const RHO = 1.225; // air density kg/m³
const TWO_PI = Math.PI * 2;
const RADS_TO_RPM = 60 / TWO_PI;
const DRIVETRAIN_EFF = 0.9;
const HP_TO_W = 745.7;

/* --- longitudinal grip / brakes ----------------------------------- */
const MU_LONG = 1.3; // effective longitudinal traction coefficient (launch control included)
const MU_BRAKE = 1.38; // service brake grip (≈1.38 g at low speed, + downforce)
const HANDBRAKE_MU = 0.26; // extra rear braking while handbrake is held
const ROLLING_CRR = 0.011;
const ENG_BRAKE_BASE = 0.032; // engine braking torque fraction of peak torque at idle
const ENG_BRAKE_RANGE = 0.05; // extra fraction at redline

/* --- lateral dynamics --------------------------------------------- */
const MU_LAT = 1.14; // lateral tyre grip (g units, + downforce)
const A_LAT_LOW = 5.9; // keyboard-friendly steering lateral-accel cap at low speed (m/s²)
const A_LAT_DF = 0.55; // extra steering authority unlocked by downforce
const MAX_STEER_KAPPA = 0.2; // max kinematic path curvature at crawling speed (1/m)
const CURV_PUSH = 0.64; // fraction of κ·v² pushing the car to the outside of a bend
const LAT_DAMP = 1.8; // lateral velocity self-centring rate (1/s)
const MAX_YAW_OFFSET = 0.18; // rad, visual slip bound

const STEER_TAU = 0.14; // s, steering smoothing
const PEDAL_TAU = 0.055; // s, driver pedal smoothing
const AI_PEDAL_TAU = 0.095; // s, smart-drive pedal smoothing
const RPM_TAU = 0.035; // s
const SLIP_TAU = 0.09; // s
const G_TAU = 0.12; // s
const ACCEL_TAU = 0.07; // s

/* --- shoulder / off-road ------------------------------------------ */
const RUNOFF_WIDTH = 60; // drivable terrain beyond each asphalt edge, in metres
const OFFROAD_MARGIN = 0.55; // m inside the edge where rumble starts
const OFFROAD_GRIP = 0.72;
const OFFROAD_MAX_SPEED = 26.5; // m/s soft cap (~95 km/h)
const OFFROAD_DRAG_G = 0.05; // extra constant drag as a fraction of m·g
const OFFROAD_DRAG_LIN = 0.035; // extra linear drag coefficient (1/s)
const OFFROAD_CAP_GAIN = 2.2; // 1/s, strength of the soft speed cap

/* --- boost / nitro ------------------------------------------------ */
const BOOST_TORQUE_MUL = 1.28; // +28 % engine torque while boosting
const BOOST_DRAIN_TIME = 6.0; // s, full reserve lasts 6 s
const BOOST_REGEN_TIME = 25.0; // s, full reserve regenerates in 25 s

/* --- gearbox ------------------------------------------------------- */
const LAUNCH_RPM_FRAC = 0.44; // launch clutch hold speed (fraction of redline at WOT)
const AUTO_SHIFT_TIME = 0.18; // s
const AUTO_UP_BASE = 0.82; // upshift rpm fraction at zero throttle
const AUTO_UP_THROTTLE = 0.08; // + 0.08 × throttle → 0.90 at WOT
const AUTO_DOWN_BASE = 0.34; // downshift rpm fraction at zero throttle
const AUTO_DOWN_THROTTLE = 0.07; // + 0.07 × throttle → 0.41 at WOT-1
const AUTO_KICKDOWN_RPM = 0.7; // full throttle kickdown picks lowest gear ≤ 0.70 × redline
const AUTO_SHIFT_COOLDOWN = 0.26; // s after a shift before the next auto shift
const AUTO_UP_PULL_THROTTLE = 0.72; // above this throttle, hold gear if next gear cannot pull
const SHIFT_BLIP_TIME = 0.08; // s decay for downshift rev blip

/* --- smart drive (AI) ---------------------------------------------- */
const AI_LOOK_T = [0.4, 0.85, 1.4, 2.2, 3.2]; // look-ahead horizon in seconds of travel
const AI_LOOK_MIN = [14, 28, 48, 82, 130]; // minimum look-ahead distances (m)
const AI_FRAC = 0.82; // fraction of available steering grip the AI plans with
const AI_GRIP_MARGIN = 0.88; // fraction of raw tyre grip the AI plans with
const AI_BRAKE_PLAN = 4.4; // m/s² comfortable braking used for corner planning
const AI_KP = 0.85; // lateral position gain (1/s²)
const AI_KD = 1.6; // lateral velocity gain (1/s)
const AI_STATUS_HOLD = 0.3; // s a new status must persist before it is shown

/* --- engine character / traction per car --------------------------- */
interface EngineShape {
  /** rpm of peak torque as a fraction of redline */
  torquePeakFrac: number;
  /** rpm of peak power as a fraction of redline */
  powerPeakFrac: number;
  /** torque at idle as a fraction of peak torque */
  idleTorqueFrac: number;
  /** torque at redline as a fraction of the torque at peak power */
  endTorqueFrac: number;
}
const ENGINE_SHAPE: Record<CarId, EngineShape> = {
  aventador: { torquePeakFrac: 0.72, powerPeakFrac: 0.95, idleTorqueFrac: 0.55, endTorqueFrac: 0.62 },
  huayra: { torquePeakFrac: 0.7, powerPeakFrac: 0.95, idleTorqueFrac: 0.52, endTorqueFrac: 0.62 },
  veyron: { torquePeakFrac: 0.62, powerPeakFrac: 0.9, idleTorqueFrac: 0.7, endTorqueFrac: 0.56 },
};
/** Traction share: AWD cars put almost all of their weight to work, RWD is rear-axle limited. */
const TRACTION_GRIP: Record<CarId, number> = { aventador: 1.0, huayra: 0.76, veyron: 1.08 };
/** How much of an engine-force surplus over traction turns into visible wheelspin. */
const LAUNCH_SLIP: Record<CarId, number> = { aventador: 0.5, huayra: 1.0, veyron: 0.22 };

/* --- small math helpers -------------------------------------------- */
function clamp(v: number, lo: number, hi: number): number {
  return v < lo ? lo : v > hi ? hi : v;
}
function clamp01(v: number): number {
  return v < 0 ? 0 : v > 1 ? 1 : v;
}
function safeNum(v: number, fallback: number): number {
  return typeof v === 'number' && Number.isFinite(v) ? v : fallback;
}
function smoothstep(t: number): number {
  const x = clamp01(t);
  return x * x * (3 - 2 * x);
}

/* ================================================================== */
/*  VehiclePhysics                                                     */
/* ================================================================== */

export class VehiclePhysics {
  readonly state: VehicleState;

  private readonly spec: CarSpec;

  /* drivetrain (static per car) */
  private readonly gearCount: number;
  private readonly rpmPerMs: number[] = [];
  private readonly gearFactor: number[] = [];
  private readonly torqueNm: number;
  private readonly idleRpm: number;
  private readonly redline: number;
  private readonly rpmTorquePeak: number;
  private readonly rpmPowerPeak: number;
  private readonly qPower: number;
  private readonly qEnd: number;
  private readonly fIdle: number;
  private readonly tractionGrip: number;
  private readonly launchSlip: number;
  private readonly aeroK: number;
  private readonly kDown: number;
  private readonly vCruiseAI: number;
  private dragScale = 1;
  private dragK = 0;

  /* dynamic state */
  private steerSm = 0;
  private throttleSm = 0;
  private brakeSm = 0;
  private handbrakeSm = 0;
  private boostReserve = 1;
  private boostDepleted = false;
  private shiftTimer = 0;
  private shiftCooldown = 0;
  private shiftTotal = AUTO_SHIFT_TIME;
  private rpmBlip = 0;
  private limiterCut = false;
  private drift = 0;
  private yawOffsetSm = 0;
  private wheelSlipSm = 0;
  private gForceSm = 0;
  private accelSm = 0;

  /* smart drive state */
  private aiThrottle = 0;
  private aiBrake = 0;
  private aiSteer = 0;
  private aiStatus = '';
  private aiCandidate = '';
  private aiCandidateTime = 0;
  private aiBendExitTimer = 0;

  constructor(spec: CarSpec) {
    this.spec = spec;

    const shape = ENGINE_SHAPE[spec.id] ?? {
      torquePeakFrac: 0.7,
      powerPeakFrac: 0.95,
      idleTorqueFrac: 0.55,
      endTorqueFrac: 0.62,
    };
    this.torqueNm = Math.max(1, spec.torqueNm);
    this.idleRpm = Math.max(300, spec.idleRpm);
    this.redline = Math.max(this.idleRpm + 500, spec.redline);
    this.rpmTorquePeak = this.redline * shape.torquePeakFrac;
    this.rpmPowerPeak = this.redline * shape.powerPeakFrac;
    this.fIdle = shape.idleTorqueFrac;

    // Torque at peak power is fixed by the advertised peak power: P = T·ω.
    const pMaxW = spec.powerHp * HP_TO_W;
    const omegaPeak = this.rpmPowerPeak * (TWO_PI / 60);
    this.qPower = clamp(pMaxW / Math.max(1, omegaPeak * this.torqueNm), 0.45, 1.0);
    this.qEnd = this.qPower * shape.endTorqueFrac;

    this.gearCount = Math.max(1, spec.gearRatios.length);
    for (let g = 0; g < this.gearCount; g++) {
      const ratio = Math.max(0.05, spec.gearRatios[g] * spec.finalDrive);
      this.rpmPerMs.push((ratio / spec.wheelRadius) * RADS_TO_RPM);
      this.gearFactor.push((ratio * DRIVETRAIN_EFF) / spec.wheelRadius);
    }

    this.tractionGrip = TRACTION_GRIP[spec.id] ?? 0.95;
    this.launchSlip = LAUNCH_SLIP[spec.id] ?? 0.4;
    this.aeroK = 0.5 * RHO * Math.max(0.05, spec.dragCdA);
    this.kDown = (0.5 * RHO * Math.max(0, spec.downforce)) / Math.max(1, spec.weightKg);
    this.vCruiseAI = clamp(spec.topSpeedKmh * 0.55, 150, 210) / 3.6;

    // Calibrate the effective aero drag so the flat-out top speed matches the spec.
    this.dragScale = this.calibrateDragScale();
    this.dragK = this.aeroK * this.dragScale;

    this.state = {
      specId: spec.id,
      s: 0,
      lateral: 0,
      lateralVel: 0,
      speed: 0,
      yawOffset: 0,
      travelYawOffset: 0,
      gear: 0,
      rpm: this.idleRpm,
      throttle: 0,
      brake: 0,
      steer: 0,
      boost: 1,
      boosting: false,
      shiftTimer: 0,
      shifting: false,
      limiter: false,
      offRoad: false,
      wheelSlip: 0,
      gForce: 0,
      acceleration: 0,
      transmission: 'auto',
      smartDrive: false,
      smartStatus: '',
      odometer: 0,
    };
    this.reset(0);
  }

  /* ---------------------------------------------------------------- */
  /*  Public API                                                       */
  /* ---------------------------------------------------------------- */

  reset(s = 0): void {
    const st = this.state;
    st.s = Math.max(0, safeNum(s, 0));
    st.lateral = 0;
    st.lateralVel = 0;
    st.speed = 0;
    st.yawOffset = 0;
    st.travelYawOffset = 0;
    st.gear = 0;
    st.rpm = this.idleRpm;
    st.throttle = 0;
    st.brake = 0;
    st.steer = 0;
    st.boost = 1;
    st.boosting = false;
    st.shiftTimer = 0;
    st.shifting = false;
    st.limiter = false;
    st.offRoad = false;
    st.wheelSlip = 0;
    st.gForce = 0;
    st.acceleration = 0;
    st.smartStatus = st.smartDrive ? '智能巡航' : '';
    st.odometer = 0;

    this.steerSm = 0;
    this.throttleSm = 0;
    this.brakeSm = 0;
    this.handbrakeSm = 0;
    this.boostReserve = 1;
    this.boostDepleted = false;
    this.shiftTimer = 0;
    this.shiftCooldown = 0;
    this.shiftTotal = AUTO_SHIFT_TIME;
    this.rpmBlip = 0;
    this.limiterCut = false;
    this.drift = 0;
    this.yawOffsetSm = 0;
    this.wheelSlipSm = 0;
    this.gForceSm = 0;
    this.accelSm = 0;
    this.aiThrottle = 0;
    this.aiBrake = 0;
    this.aiSteer = 0;
    this.aiStatus = st.smartDrive ? '智能巡航' : '';
    this.aiCandidate = '';
    this.aiCandidateTime = 0;
    this.aiBendExitTimer = 0;
  }

  setSmartDrive(on: boolean): void {
    const st = this.state;
    const want = !!on;
    if (want === st.smartDrive) return;
    st.smartDrive = want;
    this.aiThrottle = 0;
    this.aiBrake = 0;
    this.aiSteer = 0;
    this.aiCandidate = '';
    this.aiCandidateTime = 0;
    this.aiBendExitTimer = 0;
    if (want) {
      this.aiStatus = '智能巡航';
      st.smartStatus = this.aiStatus;
    } else {
      this.aiStatus = '';
      st.smartStatus = '';
    }
  }

  toggleSmartDrive(): boolean {
    this.setSmartDrive(!this.state.smartDrive);
    return this.state.smartDrive;
  }

  step(input: DriveInput, road: Road): VehicleState {
    const st = this.state;
    const spec = this.spec;
    const m = spec.weightKg;

    /* ---------------- sanitize inputs ---------------- */
    let dt = safeNum(input.dt, 1 / 120);
    if (dt <= 0) dt = 1 / 120;
    dt = Math.min(dt, 0.05); // never integrate more than 50 ms at once

    const inThrottle = clamp01(safeNum(input.throttle, 0));
    const inBrake = clamp01(safeNum(input.brake, 0));
    const inSteer = clamp(safeNum(input.steer, 0), -1, 1);
    const inHandbrake = !!input.handbrake;
    const inBoost = !!input.boost;

    // Effective gearbox mode (auto while smart drive is engaged).

    /* ---------------- road at the car ---------------- */
    let rs: RoadSample;
    try {
      rs = road.sample(st.s);
    } catch {
      rs = {
        s: st.s,
        x: 0,
        y: 0,
        z: -st.s,
        yaw: 0,
        tx: 0,
        tz: -1,
        rx: 1,
        rz: 0,
        curvature: 0,
        slope: 0,
        halfWidth: 5.5,
      };
    }
    const halfWidth = clamp(safeNum(rs.halfWidth, 5.5), 2.5, 40);
    const kappa = clamp(safeNum(rs.curvature, 0), -0.05, 0.05);
    const slope = clamp(safeNum(rs.slope, 0), -0.35, 0.35);

    /* ---------------- controls: driver or smart drive ---------------- */
    let wantThrottle = inThrottle;
    let wantBrake = inBrake;
    let wantSteer = inSteer;
    let wantHandbrake = inHandbrake;
    let wantBoost = inBoost;
    let pedalTau = PEDAL_TAU;

    if (st.smartDrive) {
      this.runAI(dt, rs, road);
      wantThrottle = this.aiThrottle;
      wantBrake = this.aiBrake;
      wantSteer = this.aiSteer;
      wantHandbrake = false;
      wantBoost = false;
      pedalTau = AI_PEDAL_TAU;
      st.smartStatus = this.aiStatus;
    }

    // Smooth pedals / steering.
    const kPedal = 1 - Math.exp(-dt / pedalTau);
    this.throttleSm += (wantThrottle - this.throttleSm) * kPedal;
    this.brakeSm += (wantBrake - this.brakeSm) * kPedal;
    this.handbrakeSm += ((wantHandbrake ? 1 : 0) - this.handbrakeSm) * kPedal;
    const kSteer = 1 - Math.exp(-dt / STEER_TAU);
    this.steerSm = st.smartDrive ? this.steerSm + (wantSteer - this.steerSm) * kSteer : wantSteer;
    this.throttleSm = clamp01(this.throttleSm);
    this.brakeSm = clamp01(this.brakeSm);
    this.handbrakeSm = clamp01(this.handbrakeSm);
    this.steerSm = clamp(this.steerSm, -1, 1);

    st.throttle = this.throttleSm;
    st.brake = this.brakeSm;
    st.steer = this.steerSm;

    /* ---------------- boost / nitro ---------------- */
    if (!inBoost) this.boostDepleted = false;
    const throttle = this.throttleSm;
    let boosting =
      inBoost &&
      !st.smartDrive &&
      !this.boostDepleted &&
      this.boostReserve > 0 &&
      throttle > 0.05 &&
      this.shiftTimer <= 0;
    if (boosting) {
      this.boostReserve -= dt / BOOST_DRAIN_TIME;
      if (this.boostReserve <= 0) {
        this.boostReserve = 0;
        boosting = false;
        this.boostDepleted = true;
      }
    } else {
      this.boostReserve += dt / BOOST_REGEN_TIME;
      if (this.boostReserve > 1) this.boostReserve = 1;
    }
    st.boost = clamp01(this.boostReserve);
    st.boosting = boosting;
    const boostMul = boosting ? BOOST_TORQUE_MUL : 1;

    /* ---------------- gearbox ---------------- */
    const v0 = Math.max(0, safeNum(st.speed, 0));
    if (this.shiftTimer > 0) this.shiftTimer = Math.max(0, this.shiftTimer - dt);
    if (this.shiftCooldown > 0) this.shiftCooldown = Math.max(0, this.shiftCooldown - dt);

    if (this.shiftTimer <= 0 && this.shiftCooldown <= 0) {
      this.autoShift(v0, throttle, slope, boostMul);
    }
    const shifting = this.shiftTimer > 0;
    const g = clamp(st.gear, 0, this.gearCount - 1);
    st.gear = g;
    st.shiftTimer = this.shiftTimer;
    st.shifting = shifting;
    if (this.rpmBlip > 0) this.rpmBlip = Math.max(0, this.rpmBlip - this.rpmBlip * Math.min(1, dt / SHIFT_BLIP_TIME));

    /* ---------------- engine rpm & torque ---------------- */
    const wheelRpmRaw = v0 * this.rpmPerMs[g];
    const launchHold = this.idleRpm + (this.redline * LAUNCH_RPM_FRAC - this.idleRpm) * throttle;
    const clutchSlip = g === 0 && wheelRpmRaw < launchHold;
    // Rev limiter with hysteresis: cut just below redline, restore once rpm has dropped a little.
    if (!shifting && wheelRpmRaw >= this.redline - 10) this.limiterCut = true;
    else if (shifting || wheelRpmRaw < this.redline - 70) this.limiterCut = false;
    const limiterOn = !shifting && this.limiterCut;
    let rpmTarget: number;
    if (shifting) {
      rpmTarget = wheelRpmRaw + this.rpmBlip;
    } else if (clutchSlip) {
      rpmTarget = launchHold;
    } else {
      rpmTarget = wheelRpmRaw;
    }

    const torqueBase = this.torqueAt(Math.max(rpmTarget, this.idleRpm));
    const revFrac = clamp((rpmTarget - this.idleRpm) / (this.redline - this.idleRpm), 0, 1.2);
    const engBrake = this.torqueNm * (ENG_BRAKE_BASE + ENG_BRAKE_RANGE * revFrac);

    let tNet = 0;
    if (shifting) {
      tNet = 0; // torque cut while the clutch is open
    } else if (limiterOn) {
      tNet = -engBrake * 0.6; // fuel cut + engine braking at the limiter
    } else {
      tNet = torqueBase * throttle * boostMul - engBrake * (1 - throttle) * (clutchSlip ? 0 : 1);
    }
    const K = this.gearFactor[g];
    const driveForceRaw = Math.max(0, tNet * K);

    /* ---------------- longitudinal forces ---------------- */
    const downAccel0 = this.kDown * v0 * v0;
    const F_trac = MU_LONG * this.tractionGrip * m * (G + downAccel0);
    let F_drive = tNet * K;
    let slipDrive = 0;
    if (F_drive > 0 && F_drive > F_trac) {
      const excess = F_drive / F_trac - 1;
      slipDrive = clamp01(excess * this.launchSlip);
      F_drive = F_trac;
    }

    // Wheelspin flares the engine rpm during a launch.
    const excessRatio = driveForceRaw > F_trac ? driveForceRaw / F_trac - 1 : 0;
    const rpmFlare = clutchSlip ? clamp(excessRatio * 1100 * this.launchSlip, 0, 900) : 0;
    const rpmShown = clamp(rpmTarget + rpmFlare, this.idleRpm * 0.85, this.redline + 250);
    const kRpm = 1 - Math.exp(-dt / RPM_TAU);
    st.rpm += (rpmShown - st.rpm) * kRpm;
    st.rpm = clamp(safeNum(st.rpm, this.idleRpm), this.idleRpm * 0.85, this.redline + 250);
    st.limiter = limiterOn;

    const moving = v0 > 0.001 || F_drive > 0;
    const brakeF = moving ? this.brakeSm * MU_BRAKE * m * (G + downAccel0) : 0;
    const handF = moving && this.handbrakeSm > 0.001 ? this.handbrakeSm * HANDBRAKE_MU * m * (G + 0.5 * downAccel0) : 0;
    const dragF = this.dragK * v0 * v0;
    const rollF = v0 > 0.001 ? ROLLING_CRR * m * (G + downAccel0) : 0;
    const offRoadNow = Math.abs(st.lateral) > halfWidth - OFFROAD_MARGIN;
    let offF = 0;
    if (v0 > 0.001 && offRoadNow) {
      offF = m * (OFFROAD_DRAG_G * G + OFFROAD_DRAG_LIN * v0);
      if (v0 > OFFROAD_MAX_SPEED) offF += m * OFFROAD_CAP_GAIN * (v0 - OFFROAD_MAX_SPEED);
    }
    const slopeF = -m * G * slope;

    let F = F_drive - brakeF - handF - dragF - rollF - offF + slopeF;
    if (v0 <= 0.001 && F < 0) F = 0; // never reverse / creep backwards on a slope
    let vNew = v0 + (F / m) * dt;
    if (vNew < 0) vNew = 0;
    if (!Number.isFinite(vNew)) vNew = 0;
    const aActual = dt > 0 ? (vNew - v0) / dt : 0;

    /* ---------------- lateral dynamics ---------------- */
    const vLat = vNew;
    const downAccel = this.kDown * vLat * vLat;
    const aLatGrip = MU_LAT * (G + downAccel);
    // A 280 m bend at 180 km/h needs 9 m/s² of lateral acceleration.
    // Open up the manual steering range within the tyres' existing grip.
    const highwayGrip = st.smartDrive || offRoadNow || wantHandbrake ? 0 :
      smoothstep((vLat * 3.6 - 120) / 60) * (1 - this.handbrakeSm) * (1 - Math.abs(this.drift));
    const steerCap = A_LAT_LOW + A_LAT_DF * downAccel + 4 * highwayGrip;
    const kinCap = vLat * vLat * MAX_STEER_KAPPA + 0.4;
    let gripMul = 1;
    if (offRoadNow) gripMul *= OFFROAD_GRIP;
    if (this.handbrakeSm > 0.001) gripMul *= 1 - 0.45 * this.handbrakeSm;
    const driftTarget = st.smartDrive ? 0 : this.handbrakeSm * this.steerSm * clamp01((vLat - 5) / 10);
    const counterSteer = this.drift * this.steerSm < -.02;
    const driftRate = counterSteer || st.smartDrive ? 8 : Math.abs(driftTarget) > Math.abs(this.drift) ? 5 : 2.8;
    this.drift += (driftTarget - this.drift) * (1 - Math.exp(-dt * driftRate));
    const bendSharpness = smoothstep(Math.abs(kappa) / MAX_CURVATURE);
    const driftScale = 0.74 + 0.78 * bendSharpness;
    const steerSide = Math.sign(this.steerSm);
    const gentleSweep = offRoadNow ? 0 : smoothstep(-kappa * steerSide / .00045) *
      (1 - smoothstep((Math.abs(kappa) - .0012) / .0013));
    const insideRoom = 1 - smoothstep((st.lateral * steerSide / halfWidth - .15) / .55);
    const aSteerMax = Math.min(aLatGrip, steerCap, kinCap) * gripMul;
    const driftTurnScale = st.smartDrive ? 1 : 1 + Math.abs(this.drift) *
      (driftScale - 1 + .26 * gentleSweep * insideRoom);
    const aSteer = this.steerSm * aSteerMax * driftTurnScale;
    let u = safeNum(st.lateralVel, 0);
    let aLat: number;
    const maxLat = halfWidth + RUNOFF_WIDTH;
    let course = st.travelYawOffset;
    let courseScale = 1;
    if (st.smartDrive) {
      const curveForce = CURV_PUSH * kappa * vLat * vLat;
      const damping = LAT_DAMP * (offRoadNow ? 1.15 : 1);
      aLat = aSteer + curveForce - damping * u;
      const maxSideSpeed = vLat * .5 + 1.1;
      u = clamp(u + aLat * dt, -maxSideSpeed, maxSideSpeed);
    } else {
      // Manual steering rotates the travel heading. Road coordinates only
      // locate the vehicle; their changing tangent cannot steer the driver.
      const side = Math.sign(st.lateral);
      const atBarrier = Math.abs(st.lateral) >= maxLat - .001;
      const pushingBarrier = atBarrier && side * wantSteer > 0 && -side * Math.sin(course) > .20;
      const steeringAway = atBarrier && side * wantSteer < 0;
      const turnRate = pushingBarrier ? 0 : clamp(aSteer * (steeringAway ? 2.4 : 1) / Math.max(vLat, 2), -.62, .62) * Math.min(1, vLat);
      aLat = turnRate * vLat;
      // A deliberate countersteer rapidly catches outward lateral momentum.
      // With neutral wheels the driver keeps exactly the selected heading.
      if (wantSteer * course > 0 && vLat > .1) {
        course *= Math.exp(-9 * dt * Math.min(1, Math.abs(wantSteer) * 3));
      }
      const recoveryRate = steeringAway && vLat < 1 ? side * Math.abs(wantSteer) * .8 : 0;
      course += (recoveryRate - turnRate) * dt;
      courseScale = Math.cos(course) / Math.max(.5, 1 + kappa * st.lateral);
      u = -vLat * Math.sin(course);
    }
    let lat = safeNum(st.lateral, 0) + u * dt;
    let hitEdge = false;
    if (lat > maxLat) {
      lat = maxLat;
      if (u > 0) u = 0;
      hitEdge = true;
    } else if (lat < -maxLat) {
      lat = -maxLat;
      if (u < 0) u = 0;
      hitEdge = true;
    }
    if (hitEdge) vNew = 0;

    /* ---------------- integrate along the road ---------------- */
    const ds = hitEdge ? 0 : 0.5 * (v0 + vNew) * dt;
    if (ds > 0) {
      const nextS = Math.max(0, st.s + ds * courseScale);
      if (!st.smartDrive) course -= kappa * (nextS - st.s);
      st.s = nextS;
      st.odometer += ds;
    }
    st.speed = vNew;
    st.lateral = lat;
    st.lateralVel = u;
    st.travelYawOffset = st.smartDrive ? -Math.atan2(u, Math.max(vNew, .1)) :
      Math.atan2(Math.sin(course),Math.cos(course));
    st.offRoad = Math.abs(lat) > halfWidth - OFFROAD_MARGIN;

    /* ---------------- smoothed telemetry / visuals ---------------- */
    const kAccel = 1 - Math.exp(-dt / ACCEL_TAU);
    this.accelSm += (clamp(aActual, -40, 40) - this.accelSm) * kAccel;
    st.acceleration = this.accelSm;

    const kG = 1 - Math.exp(-dt / G_TAU);
    this.gForceSm += (clamp(aLat / G, -2.5, 2.5) - this.gForceSm) * kG;
    st.gForce = this.gForceSm;

    // Visual slip: nose direction relative to the travel direction (+ = nose left).
    const velAngle = Math.atan2(u, Math.max(vNew, 5));
    const bodyYaw = -this.steerSm * (0.075 + 0.075 * this.handbrakeSm);
    const scaledDrift = this.drift * (driftScale - .25 * gentleSweep);
    const yawLimit = MAX_YAW_OFFSET + .30 * Math.abs(scaledDrift);
    const yawT = st.smartDrive ? clamp(bodyYaw - velAngle * .55, -yawLimit, yawLimit) : -.44 * scaledDrift;
    const kYaw = 1 - Math.exp(-dt / SLIP_TAU);
    this.yawOffsetSm += (yawT - this.yawOffsetSm) * kYaw;
    st.yawOffset = (st.smartDrive ? 0 : st.travelYawOffset) + clamp(this.yawOffsetSm, -yawLimit, yawLimit);

    let slipT = slipDrive * 0.9;
    if (st.smartDrive) slipT += clamp((Math.abs(u) - 0.6) * 0.09, 0, 0.45);
    slipT += .36 * Math.abs(this.drift);
    slipT += this.handbrakeSm * (vNew > 2 ? 0.55 : 0.0);
    if (boosting && vNew < 12) slipT += 0.3;
    if (offRoadNow && vNew > 4) slipT += 0.08;
    slipT = clamp01(slipT);
    this.wheelSlipSm += (slipT - this.wheelSlipSm) * kYaw;
    st.wheelSlip = clamp01(this.wheelSlipSm);

    return st;
  }

  /* ---------------------------------------------------------------- */
  /*  Engine torque curve                                              */
  /* ---------------------------------------------------------------- */

  /** Engine torque (Nm) at the given rpm: rises to peak torque, falls to peak power, then drops toward redline. */
  private torqueAt(rpm: number): number {
    const r = safeNum(rpm, this.idleRpm);
    const lowRpm = this.idleRpm * 0.8;
    if (r <= this.rpmTorquePeak) {
      const t = smoothstep((r - lowRpm) / Math.max(1, this.rpmTorquePeak - lowRpm));
      return this.torqueNm * (this.fIdle + (1 - this.fIdle) * t);
    }
    if (r <= this.rpmPowerPeak) {
      const t = (r - this.rpmTorquePeak) / Math.max(1, this.rpmPowerPeak - this.rpmTorquePeak);
      return this.torqueNm * (1 - (1 - this.qPower) * t);
    }
    const t = (r - this.rpmPowerPeak) / Math.max(1, this.redline - this.rpmPowerPeak);
    return Math.max(0.2 * this.torqueNm, this.torqueNm * (this.qPower + (this.qEnd - this.qPower) * t));
  }

  /** Highest steady-state speed (m/s) at WOT for a given aero drag scale. */
  private topSpeedAt(scale: number): number {
    const m = this.spec.weightKg;
    let best = 0;
    for (let g = 0; g < this.gearCount; g++) {
      const rpmPerMs = this.rpmPerMs[g];
      const K = this.gearFactor[g];
      const vLim = (this.redline - 20) / rpmPerMs;
      const forceAt = (v: number): number =>
        this.torqueAt(v * rpmPerMs) * K - scale * this.aeroK * v * v - ROLLING_CRR * m * (G + this.kDown * v * v);
      if (forceAt(vLim) >= 0) {
        if (vLim > best) best = vLim; // rev-limiter limited in this gear
        continue;
      }
      if (forceAt(0) <= 0) continue;
      let lo = 0;
      let hi = vLim;
      for (let i = 0; i < 36; i++) {
        const mid = 0.5 * (lo + hi);
        if (forceAt(mid) > 0) lo = mid;
        else hi = mid;
      }
      if (lo > best) best = lo;
    }
    return best;
  }

  /**
   * Pick the aero drag calibration so the flat-out top speed equals the catalogue figure.
   * The catalogue CdA values are nominal aero figures; the calibration (≈0.85–1.1×) keeps
   * every car's achievable top speed consistent with its advertised topSpeedKmh.
   */
  private calibrateDragScale(): number {
    const vTarget = (this.spec.topSpeedKmh + 0.8) / 3.6;
    let lo = 0.15;
    let hi = 3.5;
    for (let i = 0; i < 40; i++) {
      const mid = 0.5 * (lo + hi);
      if (this.topSpeedAt(mid) > vTarget) lo = mid;
      else hi = mid;
    }
    return 0.5 * (lo + hi);
  }

  /* ---------------------------------------------------------------- */
  /*  Gearbox logic                                                    */
  /* ---------------------------------------------------------------- */

  private startShift(newGear: number, time: number, v: number): void {
    const st = this.state;
    const old = st.gear;
    st.gear = clamp(newGear, 0, this.gearCount - 1);
    this.shiftTotal = time;
    this.shiftTimer = time;
    this.shiftCooldown = time + AUTO_SHIFT_COOLDOWN;
    if (st.gear < old) {
      // rev-match blip on downshift
      const after = v * this.rpmPerMs[st.gear];
      this.rpmBlip = clamp(after * 0.03 + 260, 0, this.redline + 60 - after);
    } else {
      this.rpmBlip = 0;
    }
  }

  private canPull(gear: number, v: number, slope: number, boostMul: number): boolean {
    const K = this.gearFactor[gear];
    const drive = this.torqueAt(v * this.rpmPerMs[gear]) * boostMul * K;
    const m = this.spec.weightKg;
    const resist = this.dragK * v * v + ROLLING_CRR * m * (G + this.kDown * v * v) + m * G * slope;
    return drive > resist + 250;
  }

  private autoShift(v: number, throttle: number, slope: number, boostMul: number): void {
    const st = this.state;
    const g = st.gear;
    const rl = this.redline;
    if (v < 0.5) return;
    const rpmNow = v * this.rpmPerMs[g];

    // Resync the gear if the driveline rpm is far outside the window (e.g. speed was set externally).
    if (rpmNow > rl * 1.02 || rpmNow < this.idleRpm * 0.6) {
      let target = g;
      if (rpmNow > rl * 1.02) {
        while (target < this.gearCount - 1 && v * this.rpmPerMs[target] > rl * 0.86) target++;
      } else {
        while (target > 0 && v * this.rpmPerMs[target] < rl * 0.3) target--;
      }
      if (target !== g) {
        this.startShift(target, AUTO_SHIFT_TIME, v);
        return;
      }
    }

    // Upshift: earlier at low throttle, near redline at WOT.
    const upRpm = rl * (AUTO_UP_BASE + AUTO_UP_THROTTLE * throttle);
    if (g < this.gearCount - 1 && rpmNow >= upRpm) {
      let allow = true;
      if (throttle > AUTO_UP_PULL_THROTTLE) {
        // Under load, hold the current gear if the next one cannot pull at this speed.
        allow = this.canPull(g + 1, v, slope, boostMul);
      }
      if (allow) {
        this.startShift(g + 1, AUTO_SHIFT_TIME, v);
        return;
      }
    }

    if (g > 0) {
      if (throttle > 0.85) {
        // Full-throttle kickdown to the lowest gear that stays under the power rpm limit.
        let target = g;
        while (target > 0 && v * this.rpmPerMs[target - 1] <= rl * AUTO_KICKDOWN_RPM && v > 2) target--;
        if (target < g) {
          this.startShift(target, AUTO_SHIFT_TIME, v);
          return;
        }
      }
      const downRpm = rl * (AUTO_DOWN_BASE + AUTO_DOWN_THROTTLE * throttle);
      if (rpmNow < downRpm && v * this.rpmPerMs[g - 1] < rl * 0.9 && v > 1.0) {
        this.startShift(g - 1, AUTO_SHIFT_TIME, v);
      }
    }
  }


  /* ---------------------------------------------------------------- */
  /*  Smart drive AI                                                   */
  /* ---------------------------------------------------------------- */

  private updateStatus(want: string, dt: number): void {
    if (want === this.aiStatus) {
      this.aiCandidate = want;
      this.aiCandidateTime = 0;
      return;
    }
    if (want !== this.aiCandidate) {
      this.aiCandidate = want;
      this.aiCandidateTime = 0;
      return;
    }
    this.aiCandidateTime += dt;
    if (this.aiCandidateTime >= AI_STATUS_HOLD) {
      this.aiStatus = want;
      this.aiCandidateTime = 0;
    }
  }

  private runAI(dt: number, rs: RoadSample, road: Road): void {
    const st = this.state;
    const v = Math.max(0, st.speed);
    const l = safeNum(st.lateral, 0);
    const u = safeNum(st.lateralVel, 0);
    const kappa = clamp(safeNum(rs.curvature, 0), -0.05, 0.05);
    const cruise = this.vCruiseAI;
    const kDown = this.kDown;

    // Cornering grip model (mirrors the steering capability, with safety margins).
    const a0 = AI_FRAC * AI_GRIP_MARGIN * MU_LAT * G;
    const a1 = AI_FRAC * AI_GRIP_MARGIN * MU_LAT * kDown;
    const b0 = AI_FRAC * A_LAT_LOW;
    const b1 = AI_FRAC * A_LAT_DF * kDown;

    let target2 = cruise * cruise;
    let bendLimited = false;
    let prevD = 0;
    for (let i = 0; i <= AI_LOOK_T.length; i++) {
      let k = 0;
      let d = 0;
      if (i === 0) {
        k = Math.abs(kappa);
      } else {
        d = Math.max(AI_LOOK_MIN[i - 1], v * AI_LOOK_T[i - 1]);
        try {
          k = Math.abs(safeNum(road.sample(st.s + d).curvature, 0));
        } catch {
          k = 0;
        }
      }
      if (k > 1e-6) {
        let vc2 = Infinity;
        const denA = k - a1;
        if (denA > 1e-6) {
          const q = a0 / denA;
          if (q < vc2) vc2 = q;
        }
        const denB = k - b1;
        if (denB > 1e-6) {
          const q = b0 / denB;
          if (q < vc2) vc2 = q;
        }
        if (!Number.isFinite(vc2)) vc2 = 8100; // downforce supports > 90 m/s
        // Conservative: a bend seen at sample i is assumed to begin at the previous sample
        // (for the current sample prevD = 0, so the corner speed applies immediately).
        const allow2 = vc2 + 2 * AI_BRAKE_PLAN * prevD;
        if (allow2 < target2) target2 = allow2;
        if (vc2 < cruise * cruise * 0.9025) bendLimited = true;
      }
      if (i >= 1) prevD = d;
    }
    const vTarget = Math.sqrt(Math.max(0, target2));

    // Longitudinal control.
    const vErr = vTarget - v;
    let thr = 0;
    let brk = 0;
    if (vErr >= 0) {
      thr = clamp(0.12 + vErr * 0.16, 0, 1);
    } else {
      brk = clamp((-vErr - 0.05) * 0.13, 0, 1);
    }
    if (v < 9) {
      // Ease off from a standstill so the launch is smooth.
      thr *= clamp(0.38 + v * 0.07, 0.38, 1);
      if (v < 1.2 && brk > 0) brk *= 0.5;
    }

    // Lateral control: curvature feed-forward + PD on (lateral offset, lateral velocity).
    const downAccel = kDown * v * v;
    const steerCap = Math.min(MU_LAT * (G + downAccel), A_LAT_LOW + A_LAT_DF * downAccel);
    const kinCap = v * v * MAX_STEER_KAPPA + 0.4;
    const aSteerMax = Math.max(0.6, Math.min(steerCap, kinCap));
    const aCurv = CURV_PUSH * kappa * v * v;
    const aCmd = -aCurv - (AI_KP * l + AI_KD * u);
    const steer = clamp(aCmd / aSteerMax, -0.9, 0.9);

    // Status text with hysteresis.
    if (bendLimited) this.aiBendExitTimer = 1.6;
    else if (this.aiBendExitTimer > 0) this.aiBendExitTimer = Math.max(0, this.aiBendExitTimer - dt);

    let want: string;
    if (bendLimited) {
      if (brk > 0.05 || vTarget < v - 0.4) want = '弯道减速';
      else if (Math.abs(kappa) > 0.0012) want = '车道保持';
      else want = '前方弯道';
    } else if (this.aiBendExitTimer > 0 && thr > 0.3) {
      want = '出弯加速';
    } else if (Math.abs(l) > 1.1 || Math.abs(steer) > 0.38) {
      want = '车道保持';
    } else {
      want = '智能巡航';
    }
    this.updateStatus(want, dt);

    this.aiThrottle = thr;
    this.aiBrake = brk;
    this.aiSteer = steer;
  }
}
