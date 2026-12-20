import * as THREE from 'three';

export interface EffectsFrame {
  /** Driving and not paused. */
  active: boolean;
  dt: number;
  carPos: THREE.Vector3;
  /** Unit world-forward vector of the car. */
  forward: THREE.Vector3;
  speed: number;
  boosting: boolean;
  wheelSlip: number;
  offRoad: boolean;
  handbrake: boolean;
  /** World positions of the two rear tyre contact patches. */
  rearWheels: THREE.Vector3[];
}

interface SmokeParticle {
  sprite: THREE.Sprite;
  material: THREE.SpriteMaterial;
  velocity: THREE.Vector3;
  age: number;
  life: number;
  size0: number;
  size1: number;
  spin: number;
  rotation: number;
  baseOpacity: number;
  alive: boolean;
}

const MAX_PARTICLES = 72;
const STREAK_COUNT = 56;

function makeSmokeTexture(): THREE.CanvasTexture {
  const size = 96;
  const canvas = document.createElement('canvas');
  canvas.width = size;
  canvas.height = size;
  const ctx = canvas.getContext('2d');
  if (ctx) {
    const g = ctx.createRadialGradient(size / 2, size / 2, 2, size / 2, size / 2, size / 2);
    g.addColorStop(0, 'rgba(255,255,255,0.95)');
    g.addColorStop(0.35, 'rgba(255,255,255,0.55)');
    g.addColorStop(0.7, 'rgba(255,255,255,0.18)');
    g.addColorStop(1, 'rgba(255,255,255,0)');
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, size, size);
  }
  const tex = new THREE.CanvasTexture(canvas);
  tex.colorSpace = THREE.SRGBColorSpace;
  return tex;
}

/**
 * Lightweight, purely visual driving effects:
 *  - tyre smoke and off-road dust (pooled sprites)
 *  - additive speed streaks parented to the active camera
 */
export class DriveEffects {
  private readonly scene: THREE.Scene;
  private readonly camera: THREE.PerspectiveCamera;
  private readonly smokeTexture: THREE.CanvasTexture;
  private readonly particles: SmokeParticle[] = [];
  private smokeTimer = 0;
  private dustTimer = 0;

  private readonly streakGroup: THREE.Group;
  private readonly streakGeometry: THREE.BufferGeometry;
  private readonly streakMaterial: THREE.LineBasicMaterial;
  private readonly streakPositions: Float32Array;
  private readonly streakData: { x: number; y: number; z: number; len: number; speed: number }[] = [];
  private readonly streakColor = new THREE.Color(0xcfe6ff);
  private readonly boostColor = new THREE.Color(0xffd9a0);
  private readonly tmp = new THREE.Vector3();

  constructor(scene: THREE.Scene, camera: THREE.PerspectiveCamera) {
    this.scene = scene;
    this.camera = camera;
    this.smokeTexture = makeSmokeTexture();

    // ---- Smoke / dust sprite pool -------------------------------------
    for (let i = 0; i < MAX_PARTICLES; i++) {
      const material = new THREE.SpriteMaterial({
        map: this.smokeTexture,
        transparent: true,
        opacity: 0,
        depthWrite: false,
        depthTest: true,
        color: 0xffffff,
        sizeAttenuation: true,
      });
      const sprite = new THREE.Sprite(material);
      sprite.visible = false;
      sprite.frustumCulled = false;
      sprite.renderOrder = 4;
      scene.add(sprite);
      this.particles.push({
        sprite,
        material,
        velocity: new THREE.Vector3(),
        age: 0,
        life: 1,
        size0: 0.4,
        size1: 1.6,
        spin: 0,
        rotation: 0,
        baseOpacity: 0.5,
        alive: false,
      });
    }

    // ---- Speed streaks, parented to the camera -----------------------
    this.streakGroup = new THREE.Group();
    this.streakGroup.name = 'speed-streaks';
    this.streakGroup.frustumCulled = false;
    camera.add(this.streakGroup);

    this.streakPositions = new Float32Array(STREAK_COUNT * 2 * 3);
    const geo = new THREE.BufferGeometry();
    const attr = new THREE.BufferAttribute(this.streakPositions, 3);
    attr.setUsage(THREE.DynamicDrawUsage);
    geo.setAttribute('position', attr);
    this.streakGeometry = geo;

    this.streakMaterial = new THREE.LineBasicMaterial({
      color: 0xcfe6ff,
      transparent: true,
      opacity: 0,
      blending: THREE.AdditiveBlending,
      depthWrite: false,
      depthTest: true,
      toneMapped: false,
    });
    const lines = new THREE.LineSegments(geo, this.streakMaterial);
    lines.frustumCulled = false;
    lines.renderOrder = 9;
    this.streakGroup.add(lines);

    for (let i = 0; i < STREAK_COUNT; i++) {
      this.streakData.push({
        x: 0,
        y: 0,
        z: 0,
        len: 1,
        speed: 1,
      });
      this.resetStreak(i, true);
    }
  }

  private resetStreak(i: number, initial: boolean): void {
    const d = this.streakData[i];
    const angle = Math.random() * Math.PI * 2;
    const radius = 1.5 + Math.pow(Math.random(), 0.7) * 4.6;
    d.x = Math.cos(angle) * radius;
    d.y = Math.sin(angle) * radius * 0.62;
    d.z = initial ? -2 - Math.random() * 20 : -22 - Math.random() * 8;
    d.len = 0.5 + Math.random() * 1.4;
    d.speed = 26 + Math.random() * 26;
  }

  private emitParticle(x: number, y: number, z: number, vx: number, vy: number, vz: number, dust: boolean): void {
    let chosen: SmokeParticle | null = null;
    // Prefer the oldest dead particle; fall back to the oldest live one.
    let oldestLive = this.particles[0];
    for (const p of this.particles) {
      if (!p.alive) {
        chosen = p;
        break;
      }
      if (p.age / p.life > oldestLive.age / oldestLive.life) oldestLive = p;
    }
    const p = chosen ?? oldestLive;
    p.alive = true;
    p.age = 0;
    p.life = dust ? 0.9 + Math.random() * 0.9 : 0.75 + Math.random() * 0.85;
    p.size0 = dust ? 0.35 + Math.random() * 0.25 : 0.28 + Math.random() * 0.2;
    p.size1 = dust ? 1.8 + Math.random() * 1.4 : 1.3 + Math.random() * 1.1;
    p.baseOpacity = dust ? 0.42 : 0.34;
    p.spin = (Math.random() - 0.5) * 1.6;
    p.rotation = Math.random() * Math.PI * 2;
    p.velocity.set(vx, vy, vz);
    p.sprite.position.set(x, y, z);
    p.sprite.scale.setScalar(p.size0);
    p.material.opacity = 0;
    p.material.rotation = p.rotation;
    if (dust) {
      p.material.color.setHex(0xcaa876);
    } else {
      p.material.color.setHex(0xe2e6ec);
    }
    p.sprite.visible = true;
  }

  update(frame: EffectsFrame): void {
    const dt = Math.min(Math.max(frame.dt, 0), 0.05);

    // ---- Update smoke / dust ------------------------------------------
    const kmh = frame.speed * 3.6;
    for (const p of this.particles) {
      if (!p.alive) continue;
      p.age += dt;
      if (p.age >= p.life) {
        p.alive = false;
        p.sprite.visible = false;
        continue;
      }
      const t = p.age / p.life;
      p.sprite.position.addScaledVector(p.velocity, dt);
      p.velocity.multiplyScalar(1 - Math.min(0.9, 1.7 * dt));
      p.velocity.y += 0.32 * dt;
      const s = p.size0 + (p.size1 - p.size0) * (1 - Math.pow(1 - t, 2));
      p.sprite.scale.setScalar(s);
      p.material.rotation = p.rotation + p.spin * p.age;
      const fadeIn = Math.min(1, t * 7);
      const fadeOut = Math.pow(1 - t, 1.5);
      p.material.opacity = p.baseOpacity * fadeIn * fadeOut;
    }

    // ---- Emit smoke when the tyres slide / handbrake is pulled ---------
    if (frame.active && frame.rearWheels.length >= 2) {
      const slip = frame.wheelSlip;
      const smokeStrength =
        Math.max(0, (slip - 0.22) / 0.78) * Math.min(1, kmh / 55) +
        (frame.handbrake && kmh > 18 ? 0.55 * Math.min(1, kmh / 80) : 0);
      if (smokeStrength > 0.08) {
        this.smokeTimer += dt * (16 + smokeStrength * 46);
        while (this.smokeTimer >= 1) {
          this.smokeTimer -= 1;
          const w = frame.rearWheels[Math.random() < 0.5 ? 0 : 1];
          const backX = -frame.forward.x * (1.0 + Math.random() * 1.6);
          const backZ = -frame.forward.z * (1.0 + Math.random() * 1.6);
          this.emitParticle(
            w.x + (Math.random() - 0.5) * 0.35,
            w.y + 0.16,
            w.z + (Math.random() - 0.5) * 0.35,
            backX + (Math.random() - 0.5) * 1.2 + frame.forward.x * frame.speed * 0.1,
            0.5 + Math.random() * 0.9,
            backZ + (Math.random() - 0.5) * 1.2 + frame.forward.z * frame.speed * 0.1,
            false,
          );
        }
      } else {
        this.smokeTimer = 0;
      }

      // Off-road dust trails.
      const dustStrength = frame.offRoad && kmh > 10 ? Math.min(1, kmh / 85) : 0;
      if (dustStrength > 0.05) {
        this.dustTimer += dt * (10 + dustStrength * 34);
        while (this.dustTimer >= 1) {
          this.dustTimer -= 1;
          const w = frame.rearWheels[Math.random() < 0.5 ? 0 : 1];
          const backX = -frame.forward.x * (1.2 + Math.random() * 2.2);
          const backZ = -frame.forward.z * (1.2 + Math.random() * 2.2);
          this.emitParticle(
            w.x + (Math.random() - 0.5) * 0.5,
            w.y + 0.12,
            w.z + (Math.random() - 0.5) * 0.5,
            backX + (Math.random() - 0.5) * 1.6 + frame.forward.x * frame.speed * 0.12,
            0.35 + Math.random() * 0.7,
            backZ + (Math.random() - 0.5) * 1.6 + frame.forward.z * frame.speed * 0.12,
            true,
          );
        }
      } else {
        this.dustTimer = 0;
      }
    }

    // ---- Speed streaks --------------------------------------------------
    const speedFactor = THREE.MathUtils.clamp((kmh - 150) / 230, 0, 1);
    const targetOpacity = frame.active
      ? speedFactor * 0.16 + (frame.boosting ? 0.2 : 0)
      : 0;
    const cur = this.streakMaterial.opacity;
    this.streakMaterial.opacity = cur + (targetOpacity - cur) * (1 - Math.exp(-5 * dt));
    this.streakGroup.visible = this.streakMaterial.opacity > 0.01;
    if (!this.streakGroup.visible) return;

    const pos = this.streakPositions;
    const moving = frame.active && kmh > 120;
    for (let i = 0; i < STREAK_COUNT; i++) {
      const d = this.streakData[i];
      if (moving) {
        d.z += dt * (d.speed + frame.speed * 0.35 + (frame.boosting ? 14 : 0));
        if (d.z > -1.4) this.resetStreak(i, false);
      }
      const len = d.len * (1 + speedFactor * 2.2 + (frame.boosting ? 1.6 : 0));
      const o = i * 6;
      pos[o] = d.x;
      pos[o + 1] = d.y;
      pos[o + 2] = d.z;
      pos[o + 3] = d.x;
      pos[o + 4] = d.y;
      pos[o + 5] = d.z + len;
    }
    const attr = this.streakGeometry.getAttribute('position') as THREE.BufferAttribute;
    attr.needsUpdate = true;
    this.streakMaterial.color.copy(this.boostColor).lerp(this.streakColor, frame.boosting ? 0.35 : 1);
  }

  /** Clear all live effects immediately (e.g. on restart). */
  clear(): void {
    for (const p of this.particles) {
      p.alive = false;
      p.sprite.visible = false;
    }
    this.smokeTimer = 0;
    this.dustTimer = 0;
    this.streakMaterial.opacity = 0;
    this.streakGroup.visible = false;
  }

  dispose(): void {
    for (const p of this.particles) {
      this.scene.remove(p.sprite);
      p.material.dispose();
    }
    this.smokeTexture.dispose();
    this.camera.remove(this.streakGroup);
    this.streakGeometry.dispose();
    this.streakMaterial.dispose();
  }
}
