import * as THREE from 'three';
import type { CameraAnchors, CameraMode, GamePhase } from './types';

export interface CameraFrame {
  phase: GamePhase;
  dt: number;
  time: number;
  /** Car root world position (ground origin under the car). */
  carPos: THREE.Vector3;
  /** Car root world orientation (includes yaw, slip, slope, body lean). */
  carQuat: THREE.Quaternion;
  anchors: CameraAnchors;
  /** Forward speed in m/s. */
  speed: number;
  boosting: boolean;
  /** Smoothed steering input, -1…+1. */
  steer: number;
  offRoad: boolean;
}

/**
 * Handles the garage showcase orbit plus four driving cameras.
 * Smoothed chase / drone cameras, rigid hood / cockpit cameras.
 */
export class CameraRig {
  readonly camera: THREE.PerspectiveCamera;
  mode: CameraMode = 'chase';

  private curPos = new THREE.Vector3();
  private curLook = new THREE.Vector3();
  private prevCarPos = new THREE.Vector3();
  private curFov = 50;
  private initialized = false;
  private hasPrevCarPos = false;
  private snapNext = true;

  // Reusable temporaries (no per-frame allocations).
  private readonly _off = new THREE.Vector3();
  private readonly _carDelta = new THREE.Vector3();
  private readonly _targetPos = new THREE.Vector3();
  private readonly _targetLook = new THREE.Vector3();
  private readonly _forward = new THREE.Vector3();
  private readonly _right = new THREE.Vector3();
  private readonly _viewDir = new THREE.Vector3();
  private readonly _up = new THREE.Vector3(0, 1, 0);
  private readonly _targetQuat = new THREE.Quaternion();

  constructor(camera: THREE.PerspectiveCamera) {
    this.camera = camera;
    camera.near = 0.06;
    camera.far = 2600;
  }

  /** Switch driving camera. Pass immediate=true for a hard cut (recommended mid-drive). */
  setMode(mode: CameraMode, immediate = true): void {
    if (this.mode === mode && !immediate) return;
    this.mode = mode;
    if (immediate) this.snapNext = true;
  }

  /** Snap the next update to its ideal pose (used when entering / leaving the garage). */
  snap(): void {
    this.snapNext = true;
  }

  update(frame: CameraFrame): void {
    const { camera, _off: off, _carDelta: carDelta, _targetPos: targetPos, _targetLook: targetLook, _forward: forward } = this;
    const aspect = camera.aspect || 16 / 9;
    forward.set(0, 0, -1).applyQuaternion(frame.carQuat).normalize();
    const dt = Math.max(0, Math.min(frame.dt, 0.1));

    // Track vehicle translation between frames so smoothed chase / cinematic
    // cameras preserve spring lag on car rotation without falling tens of
    // metres behind at high speed, and snap cleanly on teleports.
    const hasDelta = this.hasPrevCarPos;
    if (hasDelta) {
      carDelta.subVectors(frame.carPos, this.prevCarPos);
      const maxStep = Math.max(12, Math.abs(frame.speed) * dt * 3 + 4);
      if (carDelta.lengthSq() > maxStep * maxStep) {
        this.snapNext = true;
      }
    } else {
      carDelta.set(0, 0, 0);
    }

    if (frame.phase === 'menu') {
      this.updateShowcase(frame, aspect, dt);
      this.prevCarPos.copy(frame.carPos);
      this.hasPrevCarPos = true;
      return;
    }

    let fovTarget: number;
    let lambdaPos = 6;
    let lambdaLook = 9;
    let cabin = false;

    switch (this.mode) {
      case 'hood': {
        cabin = true;
        // Nudge the eye forward and slightly up so the view clears the glossy
        // bonnet crown and reads like a proper hood/bonnet camera.
        off.copy(frame.anchors.hood);
        off.y += 0.09;
        off.z -= 0.62;
        off.applyQuaternion(frame.carQuat);
        targetPos.copy(frame.carPos).add(off);
        fovTarget = 65 + (frame.speed * 3.6 / 390) * 15 + (frame.boosting ? 4.5 : 0);
        break;
      }
      case 'cockpit': {
        cabin = true;
        // Natural seated driver viewpoint: frames the full steering rim, airbag
        // hub/controls, TFT cluster and sloping centre console in the lower
        // half while leaving the entire upper half open and clear for the road.
        off.copy(frame.anchors.cockpit);
        off.x += 0.075;
        off.y -= 0.015;
        off.z += 0.055;
        off.applyQuaternion(frame.carQuat);
        targetPos.copy(frame.carPos).add(off);
        fovTarget = 68 + (frame.speed * 3.6 / 390) * 10 + (frame.boosting ? 3.5 : 0);
        break;
      }
      case 'cinematic': {
        off.copy(frame.anchors.cinematicOffset).applyQuaternion(frame.carQuat);
        targetPos.copy(frame.carPos).add(off);
        const ahead = 3.2 + Math.min(11, frame.speed * 0.055);
        targetLook
          .copy(frame.carPos)
          .addScaledVector(this._up, frame.anchors.lookHeight + 0.25)
          .addScaledVector(forward, ahead);
        lambdaPos = 2.6;
        lambdaLook = 4.8;
        fovTarget = 47 + (frame.speed * 3.6 / 390) * 10 + (frame.boosting ? 2.5 : 0);
        break;
      }
      case 'chase':
      default: {
        off.copy(frame.anchors.chase).applyQuaternion(frame.carQuat);
        targetPos.copy(frame.carPos).add(off);
        const ahead = 4.0 + Math.min(14, frame.speed * 0.07);
        targetLook
          .copy(frame.carPos)
          .addScaledVector(this._up, frame.anchors.lookHeight)
          .addScaledVector(forward, ahead);
        lambdaPos = 5.6 + Math.min(2.6, frame.speed * 0.022);
        lambdaLook = 8.5;
        fovTarget = 57 + (frame.speed * 3.6 / 390) * 15 + (frame.boosting ? 5 : 0);
        break;
      }
    }

    fovTarget = THREE.MathUtils.clamp(fovTarget, 44, 86);

    if (cabin) {
      // Rigid first-person cameras: exact transform relative to the car body.
      camera.position.copy(targetPos);
      camera.quaternion.copy(frame.carQuat);
      // Slight seated downward gaze in cockpit so the full wheel/console stay
      // visible without obstructing the upper-half road corridor.
      if (this.mode === 'cockpit') {
        camera.rotateX(-0.085);
      }
      // Look a little into the turn like a real driver.
      const speedFactor = THREE.MathUtils.clamp(frame.speed / 45, 0, 1);
      camera.rotateY(-frame.steer * 0.055 * speedFactor);
      if (this.mode === 'cockpit') {
        camera.rotateZ(-frame.steer * 0.014 * speedFactor);
      }
      // Subtle speed / boost / surface vibration.
      const kmh = frame.speed * 3.6;
      const amp =
        Math.min(1, kmh / 340) ** 2 * 0.0045 +
        (frame.boosting ? 0.0035 : 0) +
        (frame.offRoad ? 0.013 : 0);
      if (amp > 0.0001) {
        camera.translateX(Math.sin(frame.time * 67.3) * amp);
        camera.translateY(Math.sin(frame.time * 51.7 + 1.1) * amp * 0.9);
      }
      this.curPos.copy(camera.position);
      this.curLook.copy(targetPos).addScaledVector(forward, 10);
      if (!this.initialized || this.snapNext) {
        this.curFov = fovTarget;
      } else {
        this.curFov += (fovTarget - this.curFov) * (1 - Math.exp(-10 * dt));
      }
      this.snapNext = false;
      this.initialized = true;
    } else {
      if (!this.initialized || this.snapNext) {
        this.curPos.copy(targetPos);
        this.curLook.copy(targetLook);
        this.curFov = fovTarget;
        this.snapNext = false;
        this.initialized = true;
      } else {
        // Carry smoothed world pose forward by this frame's car translation so
        // spring smoothing acts on rotation/offset relative to the car instead
        // of accumulating high-speed distance lag.
        if (hasDelta) {
          this.curPos.add(carDelta);
          this.curLook.add(carDelta);
        }
        const aPos = 1 - Math.exp(-lambdaPos * dt);
        const aLook = 1 - Math.exp(-lambdaLook * dt);
        this.curPos.lerp(targetPos, aPos);
        this.curLook.lerp(targetLook, aLook);
        this.curFov += (fovTarget - this.curFov) * (1 - Math.exp(-3.6 * dt));
      }

      camera.position.copy(this.curPos);
      camera.up.copy(this._up);
      camera.lookAt(this.curLook);

      // Gentle speed / boost / shoulder rumble. Deterministic and subtle.
      const kmh = frame.speed * 3.6;
      const sp = Math.min(1, kmh / 360);
      let amp =
        sp * sp * 0.008 +
        (frame.boosting ? sp * 0.012 : 0) +
        (frame.offRoad ? 0.026 * Math.min(1, kmh / 60) : 0);
      if (this.mode === 'cinematic') amp *= 0.45;
      if (amp > 0.0001) {
        camera.translateX(Math.sin(frame.time * 59.1) * amp);
        camera.translateY(Math.sin(frame.time * 47.3 + 0.7) * amp * 0.85);
      }
    }

    this.prevCarPos.copy(frame.carPos);
    this.hasPrevCarPos = true;

    if (camera.fov !== this.curFov) {
      camera.fov = this.curFov;
      camera.updateProjectionMatrix();
    }
  }

  private updateShowcase(frame: CameraFrame, aspect: number, dt: number): void {
    const { camera, _off: off, _targetPos: targetPos, _targetLook: targetLook } = this;
    const fovTarget = 25;
    const radius = Math.max(8.45, 14.4 / aspect);
    const height = 0.55 + radius * (0.108 + Math.sin(frame.time * .12) * .015);
    const angle = .83 + Math.sin(frame.time * .115) * .14;

    // Orbit in car-local space (front-right three-quarter, slowly breathing).
    off.set(Math.sin(angle) * radius, height, -Math.cos(angle) * radius);
    off.applyQuaternion(frame.carQuat);
    targetPos.copy(frame.carPos).add(off);

    targetLook.copy(frame.carPos).addScaledVector(this._up, .5);
    // Offset for the projected centre of the long front overhang.
    this._viewDir.copy(targetLook).sub(targetPos).normalize();
    this._right.crossVectors(this._viewDir, this._up).normalize();
    targetLook.addScaledVector(this._right, .17 * (8.45 / radius));

    if (!this.initialized || this.snapNext) {
      this.curPos.copy(targetPos);
      this.curLook.copy(targetLook);
      this.curFov = fovTarget;
      this.snapNext = false;
      this.initialized = true;
    } else {
      const aPos = 1 - Math.exp(-2.6 * dt);
      const aLook = 1 - Math.exp(-3.2 * dt);
      this.curPos.lerp(targetPos, aPos);
      this.curLook.lerp(targetLook, aLook);
      this.curFov += (fovTarget - this.curFov) * (1 - Math.exp(-3 * dt));
    }

    camera.position.copy(this.curPos);
    camera.up.copy(this._up);
    camera.lookAt(this.curLook);
    if (camera.fov !== this.curFov) {
      camera.fov = this.curFov;
      camera.updateProjectionMatrix();
    }
  }
}
