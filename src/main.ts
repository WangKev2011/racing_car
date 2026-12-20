import './style.css';
import * as THREE from 'three';
import { EffectComposer } from 'three/addons/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/addons/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/addons/postprocessing/UnrealBloomPass.js';
import { ShaderPass } from 'three/addons/postprocessing/ShaderPass.js';
import { FXAAShader } from 'three/addons/shaders/FXAAShader.js';
import { OutputPass } from 'three/addons/postprocessing/OutputPass.js';

import {
  CAMERA_LABELS,
  CAMERA_MODES,
  CAR_LIST,
  CAR_BY_ID,
  DEFAULT_CAR_ID,
  SEASON_LABELS,
} from './game/catalog';
import type {
  AudioEngine,
  CameraMode,
  CarId,
  CarSpec,
  CarVisual,
  CarVisualState,
  DriveInput,
  EnvironmentInfo,
  GamePhase,
  HudState,
  QualityLevel,
  TouchControl,
  UIActions,
  UIHandle,
  VehicleState,
  World,
} from './game/types';
import { createWorld } from './game/world';
import { createCarVisual } from './game/cars';
import { VehiclePhysics } from './game/physics';
import { createAudioEngine } from './game/audio';
import { createUI } from './game/ui';
import { CameraRig, type CameraFrame } from './game/camera';
import { InputManager, type DiscreteAction } from './game/input';
import { DriveEffects, type EffectsFrame } from './game/effects';

/* ------------------------------------------------------------------ */
/*  Constants                                                          */
/* ------------------------------------------------------------------ */

/**
 * The showcase and every fresh drive begin 160 m along the road: far enough
 * past the start gate for a clean garage backdrop, just onto the opening
 * gentle sweep. The first 120 m of road are perfectly straight and flat.
 */
const embedded = document.getElementById('local-textures');
if (embedded) {
  const images: Record<string,string> = JSON.parse(embedded.textContent!);
  THREE.DefaultLoadingManager.setURLModifier(url => images[url] ?? url);
  embedded.remove();
}

const START_S = 160;
const FIXED_DT = 1 / 120;
const MAX_FRAME_DT = 0.05;
const QUALITY_LABELS: Record<QualityLevel, string> = { low: '流畅', medium: '均衡', high: '极致' };
const STORAGE_QUALITY = 'apex-infinite:quality';
const STORAGE_MUTED = 'apex-infinite:muted';

/* ------------------------------------------------------------------ */
/*  Small helpers                                                      */
/* ------------------------------------------------------------------ */

function readStored(key: string): string | null {
  try {
    return window.localStorage.getItem(key);
  } catch {
    return null;
  }
}

function writeStored(key: string, value: string): void {
  try {
    window.localStorage.setItem(key, value);
  } catch {
    /* storage may be unavailable (private mode / sandbox) */
  }
}

function isCarId(value: unknown): value is CarId {
  return typeof value === 'string' && value in CAR_BY_ID;
}

function isQuality(value: unknown): value is QualityLevel {
  return value === 'low' || value === 'medium' || value === 'high';
}

function isCameraMode(value: unknown): value is CameraMode {
  return value === 'chase' || value === 'hood' || value === 'cockpit' || value === 'cinematic';
}

function resolvePaint(carId: CarId, hex?: string | null): string {
  const spec = CAR_BY_ID[carId];
  if (hex) {
    const raw = hex.trim();
    const normalized = raw.startsWith('#') ? raw : `#${raw}`;
    if (/^#[0-9a-fA-F]{6}$/.test(normalized)) {
      const lower = normalized.toLowerCase();
      const listed = spec.paints.find((p) => p.hex.toLowerCase() === lower);
      return listed ? listed.hex : normalized;
    }
  }
  return spec.paints[0].hex;
}

function showFatalError(message: string, detail?: string): void {
  const boot = document.getElementById('boot-screen');
  if (boot) boot.classList.add('is-hidden');
  let el = document.querySelector<HTMLElement>('.webgl-fallback');
  if (!el) {
    el = document.createElement('div');
    el.className = 'webgl-fallback';
    document.body.appendChild(el);
  }
  el.innerHTML = '';
  const h1 = document.createElement('h1');
  h1.textContent = '无法启动 3D 场景';
  const p = document.createElement('p');
  p.textContent = message;
  el.appendChild(h1);
  el.appendChild(p);
  if (detail) {
    const small = document.createElement('p');
    small.style.opacity = '0.45';
    small.style.fontSize = '12px';
    small.textContent = detail;
    el.appendChild(small);
  }
}

/* ------------------------------------------------------------------ */
/*  Game                                                               */
/* ------------------------------------------------------------------ */

class ApexInfiniteGame {
  private readonly canvas: HTMLCanvasElement;
  private readonly uiRoot: HTMLElement;
  private readonly renderer: THREE.WebGLRenderer;
  private readonly scene: THREE.Scene;
  private readonly camera: THREE.PerspectiveCamera;
  private readonly composer: EffectComposer;
  private readonly renderPass: RenderPass;
  private readonly bloomPass: UnrealBloomPass;
  private readonly outputPass: OutputPass;
  private readonly edgeAntialias = new ShaderPass(FXAAShader);

  private readonly world: World;
  private readonly rig: CameraRig;
  private readonly effects: DriveEffects;
  private readonly audio: AudioEngine;
  private readonly input: InputManager;
  private readonly ui: UIHandle;

  private showcaseSlide?: { previous: CarVisual; axis: THREE.Vector3; origin: THREE.Vector3; start: number };
  private finishShowcaseSlide(): void {
    if (!this.showcaseSlide) return;
    this.showcaseSlide.previous.dispose();
    this.carVisual.group.position.set(0,0,0);
    this.showcaseSlide = undefined;
  }

  private updateShowcaseSlide(now:number): void {
    const slide = this.showcaseSlide;
    if (!slide) return;
    if (slide.start === 0) slide.start = now;
    const t = THREE.MathUtils.clamp((now-slide.start)/610,0,1);
    const progress = t*t*(3-2*t);
    slide.previous.group.position.copy(slide.origin).addScaledVector(slide.axis,-progress);
    this.carVisual.group.position.copy(slide.axis).multiplyScalar(1-progress);
    if (t === 1) this.finishShowcaseSlide();
  }

  private readonly carRoot = new THREE.Group();
  private carVisual!: CarVisual;
  private physics!: VehiclePhysics;

  private phase: GamePhase = 'menu';
  private selectedCarId: CarId;
  private selectedPaintHex: string;
  private cameraMode: CameraMode = 'chase';
  private quality: QualityLevel;
  private muted: boolean;
  private pixelRatio = 1;

  private lastZoneIndex = 0;
  private lastGear = 0;
  private sessionTimeSec = 0;
  private topSpeedKmh = 0;
  private elapsed = 0;
  private fpsSmooth = 60;
  private accumulator = 0;
  private lastTimestamp = 0;
  private rafId = 0;
  private bootDismissed = false;
  private debugFrozen = false;
  private welcomeTimer: number | null = null;

  // Reusable scratch objects.
  private readonly tmpSamplePos = new THREE.Vector3();
  private readonly tmpForward = new THREE.Vector3();
  private readonly tmpQuat = new THREE.Quaternion();
  private readonly rearWheelPos = [new THREE.Vector3(), new THREE.Vector3()];
  private readonly tmpLocal = new THREE.Vector3();

  constructor(private readonly params: URLSearchParams) {
    this.canvas = document.getElementById('scene-canvas') as HTMLCanvasElement;
    this.uiRoot = document.getElementById('ui-root') as HTMLElement;
    if (!this.canvas || !this.uiRoot) throw new Error('Missing #scene-canvas or #ui-root');

    /* ---- Renderer -------------------------------------------------- */
    this.renderer = new THREE.WebGLRenderer({
      canvas: this.canvas,
      antialias: true,
      alpha: false,
      stencil: false,
      powerPreference: 'high-performance',
    });
    this.renderer.outputColorSpace = THREE.SRGBColorSpace;
    this.renderer.toneMapping = THREE.ACESFilmicToneMapping;
    this.renderer.toneMappingExposure = 1.0;
    this.renderer.shadowMap.enabled = true;
    this.renderer.shadowMap.type = THREE.PCFShadowMap;

    /* ---- Scene / camera -------------------------------------------- */
    this.scene = new THREE.Scene();
    this.scene.name = 'apex-infinite-scene';
    this.camera = new THREE.PerspectiveCamera(50, window.innerWidth / Math.max(1, window.innerHeight), 0.06, 2600);
    // The camera carries speed-streak children, so it must live in the scene graph.
    this.scene.add(this.camera);
    this.rig = new CameraRig(this.camera);

    /* ---- Quality / selection / flags -------------------------------- */
    const coarse = typeof window.matchMedia === 'function' && window.matchMedia('(pointer: coarse)').matches;
    const urlQuality = this.params.get('quality');
    const storedQuality = readStored(STORAGE_QUALITY);
    this.quality = isQuality(urlQuality)
      ? urlQuality
      : isQuality(storedQuality)
        ? storedQuality
        : coarse
          ? 'medium'
          : 'high';
    this.muted = readStored(STORAGE_MUTED) === '1';

    const urlCar = this.params.get('car');
    this.selectedCarId = isCarId(urlCar) ? urlCar : DEFAULT_CAR_ID;
    this.selectedPaintHex = resolvePaint(this.selectedCarId, this.params.get('paint'));
    const initialSpec = CAR_BY_ID[this.selectedCarId];

    /* ---- World ------------------------------------------------------ */
    let seed: number | undefined;
    const seedParam = Number(this.params.get('seed'));
    if (Number.isFinite(seedParam) && seedParam !== 0) seed = seedParam;
    this.world = createWorld(this.scene, this.renderer, { seed, quality: this.quality });
    if (!this.world.group.parent) this.scene.add(this.world.group);

    /* ---- Post-processing ------------------------------------------- */
    this.renderer.setPixelRatio(1);
    this.renderer.setSize(window.innerWidth, window.innerHeight, false);
    this.composer = new EffectComposer(this.renderer);
    this.renderPass = new RenderPass(this.scene, this.camera);
    this.bloomPass = new UnrealBloomPass(
      new THREE.Vector2(window.innerWidth, window.innerHeight),
      0.27,
      0.52,
      0.9,
    );
    this.outputPass = new OutputPass();
    this.composer.addPass(this.renderPass);
    this.composer.addPass(this.bloomPass);
    this.composer.addPass(this.outputPass);
    this.composer.addPass(this.edgeAntialias);

    /* ---- Car root + car visual + physics ---------------------------- */
    this.carRoot.name = 'hero-car-root';
    this.carRoot.rotation.order = 'YXZ';
    this.scene.add(this.carRoot);
    this.loadCar(this.selectedCarId, this.selectedPaintHex);

    /* ---- Effects / audio -------------------------------------------- */
    this.effects = new DriveEffects(this.scene, this.camera);
    this.audio = createAudioEngine();
    this.audio.setMuted(this.muted);

    /* ---- UI ---------------------------------------------------------- */
    const actions: UIActions = {
      onSelectCar: (carId, paintHex) => this.selectCar(carId, paintHex),
      onStart: (carId, paintHex) => this.beginDrive(carId, paintHex),
      onResume: () => this.resumeGame(),
      onRestart: () => this.beginDrive(this.selectedCarId, this.selectedPaintHex),
      onExitToMenu: () => this.exitToMenu(),
      onTogglePause: () => {
        if (this.phase === 'driving') this.pauseGame();
        else if (this.phase === 'paused') this.resumeGame();
      },
      onSeason: (direction) => this.changeSeason(direction),
      onToggleSmartDrive: () => this.toggleSmartDrive(),
      onCycleCamera: () => this.cycleCamera(),
      onSetCamera: (mode) => this.setCamera(mode),
      onToggleMute: () => this.toggleMute(),
      onSetQuality: (q) => this.setQuality(q, true),
      onTouchControl: (control, pressed) => this.input.setTouch(control, pressed),
    };
    this.ui = createUI(this.uiRoot, actions, {
      phase: 'menu',
      carId: this.selectedCarId,
      paintHex: this.selectedPaintHex,
      quality: this.quality,
      muted: this.muted,
      environment: this.world.road.environmentAt(START_S),
      gearCount: initialSpec.gearRatios.length,
      redline: initialSpec.redline,
    });

    /* ---- Input ------------------------------------------------------- */
    this.input = new InputManager(
      (action) => this.handleDiscreteAction(action),
      () => {
        // Warm the audio graph inside a real user gesture whenever possible.
        void this.audio.init().catch(() => {});
      },
    );
    this.input.attach();

    /* ---- Global listeners ------------------------------------------- */
    window.addEventListener('resize', this.handleResize);
    window.addEventListener('orientationchange', this.handleResize);
    document.addEventListener('visibilitychange', this.handleVisibility);
    this.canvas.addEventListener('contextmenu', (e) => e.preventDefault());

    /* ---- Apply initial quality / sizes ------------------------------- */
    this.applyQualityInternal(this.quality);
    this.lastZoneIndex = this.world.road.environmentAt(START_S).zoneIndex;

    /* ---- Debug / QA bridge ------------------------------------------ */
    this.exposeDebugApi();

    /* ---- Autostart (for QA / deep links) ----------------------------- */
    if (this.params.get('autostart') === '1') {
      const startCamera = this.params.get('cam');
      window.setTimeout(() => {
        if (this.phase === 'menu') {
          this.beginDrive(this.selectedCarId, this.selectedPaintHex);
          if (isCameraMode(startCamera)) this.setCamera(startCamera);
        }
      }, 120);
    }
  }

  /* ================================================================ */
  /*  Initialisation helpers                                           */
  /* ================================================================ */

  private loadCar(carId: CarId, paintHex: string, slideDirection = 0): void {
    const spec = CAR_BY_ID[carId];
    const hex = resolvePaint(carId, paintHex);
    this.selectedCarId = carId;
    this.selectedPaintHex = hex;

    const origin = this.carVisual?.group.position.clone();
    this.finishShowcaseSlide();
    const previous = this.carVisual;
    if (previous && (!slideDirection || matchMedia('(prefers-reduced-motion: reduce)').matches)) {
      previous.dispose();
    } else if (previous) {
      const axis = new THREE.Vector3(1,0,0).applyQuaternion(this.camera.quaternion);
      axis.y = 0;
      axis.normalize().applyQuaternion(this.carRoot.quaternion.clone().invert()).multiplyScalar(slideDirection*11);
      this.showcaseSlide = {previous, axis, origin:origin!, start:0};
    }
    this.carVisual = createCarVisual(carId, hex);
    this.carVisual.setHeadlights(true);
    this.carRoot.add(this.carVisual.group);
    if (this.showcaseSlide) this.carVisual.group.position.copy(this.showcaseSlide.axis);

    this.physics = new VehiclePhysics(spec);
    this.physics.reset(START_S);
    this.physics.setSmartDrive(false);
    this.lastGear = 0;

    // Place the car immediately so the first rendered frame is correct.
    this.updateCarPose(0);
  }

  private startLoop(): void {
    this.lastTimestamp = performance.now();
    this.rafId = requestAnimationFrame(this.tick);
  }

  /* ================================================================ */
  /*  Actions                                                          */
  /* ================================================================ */

  private selectCar(carId: CarId, paintHex: string): void {
    if (!isCarId(carId)) return;
    const hex = resolvePaint(carId, paintHex);
    this.audio.playClick();
    // Garage selection only. Mid-drive changes are intentionally ignored.
    if (this.phase !== 'menu' && this.phase !== 'paused') return;
    if (this.phase === 'paused') return;

    if (carId !== this.selectedCarId || !this.carVisual) {
      const slot = (id:CarId) => CAR_LIST.findIndex(car => car.id === id);
      this.loadCar(carId, hex, Math.sign(slot(carId)-slot(this.selectedCarId)));
    } else {
      this.selectedPaintHex = hex;
      this.carVisual.setPaint(hex);
    }
    this.updateCarPose(0);
  }

  private beginDrive(carId: CarId, paintHex: string): void {
    if (!isCarId(carId)) return;
    const hex = resolvePaint(carId, paintHex);
    if (carId !== this.selectedCarId || !this.carVisual) {
      this.loadCar(carId, hex);
    } else {
      this.selectedPaintHex = hex;
      this.carVisual.setPaint(hex);
    }

    this.finishShowcaseSlide();
    this.clearWelcomeTimer();
    this.phase = 'driving';
    this.debugFrozen = false;
    this.physics.setSmartDrive(false);
    this.physics.reset(START_S);
    this.lastGear = 0;
    this.cameraMode = 'chase';
    this.rig.setMode('chase', true);
    this.cameraMode = 'chase';
    this.accumulator = 0;
    this.sessionTimeSec = 0;
    this.topSpeedKmh = 0;
    this.effects.clear();
    this.input.clear();
    this.lastZoneIndex = this.world.road.environmentAt(START_S).zoneIndex;
    this.blurActiveElement();

    const env = this.world.road.environmentAt(START_S);
    this.updateHud();
    this.ui.showToast({
      kicker: 'JOURNEY START · 旅程开始',
      title: env.zoneName,
      subtitle: `${env.zoneNameEn} · ${env.zoneSubtitle}`,
      glyph: SEASON_LABELS[env.season].glyph,
      accent: env.zoneAccent,
      durationMs: 3600,
    });
    this.audio.playClick();
    void this.audio
      .init()
      .then(() => {
        if (this.phase === 'driving') this.audio.playStart();
      })
      .catch(() => {});

    this.welcomeTimer = window.setTimeout(() => {
      this.welcomeTimer = null;
      if (this.phase === 'driving' && this.sessionTimeSec < 8) {
        this.ui.notify('提示：按 F 开启智能驾驶 · C 切换视角 · Q/E 切换季节', 'info');
      }
    }, 5200);
  }

  private pauseGame(): void {
    if (this.phase !== 'driving') return;
    this.phase = 'paused';
    this.accumulator = 0;
    this.input.clear();
    this.audio.playClick();
    this.updateHud();
  }

  private resumeGame(): void {
    if (this.phase !== 'paused') return;
    this.phase = 'driving';
    this.accumulator = 0;
    this.lastTimestamp = performance.now();
    this.input.clear();
    this.blurActiveElement();
    this.audio.playClick();
    this.updateHud();
  }

  private exitToMenu(): void {
    if (this.phase === 'menu') return;
    this.phase = 'menu';
    this.clearWelcomeTimer();
    this.accumulator = 0;
    this.input.clear();
    this.effects.clear();
    this.audio.playClick();
    this.physics.setSmartDrive(false);
    this.physics.reset(START_S);
    this.cameraMode = 'chase';
    this.rig.setMode('chase', true);
    this.rig.snap();
    this.lastGear = 0;
    this.sessionTimeSec = 0;
    this.topSpeedKmh = 0;
    this.lastZoneIndex = this.world.road.environmentAt(START_S).zoneIndex;
    this.blurActiveElement();
    this.updateCarPose(0);
    this.updateHud();
  }

  private changeSeason(direction: 1 | -1): void {
    if (this.phase !== 'driving') return;
    const season = this.world.changeSeason(direction);
    this.audio.playClick();
    this.ui.notify(SEASON_LABELS[season].zh + '季', 'info');
    this.updateHud();
  }

  private toggleSmartDrive(): void {
    if (this.phase !== 'driving') return;
    this.input.clear();
    const on = this.physics.toggleSmartDrive();
    this.audio.playClick();
    if (on) {
      this.ui.notify('智能驾驶已接管 · 自动循迹、弯道减速 · 按 F 退出', 'success');
    } else {
      this.ui.notify('已退出智能驾驶 · 操控权交还给你', 'info');
    }
    this.updateHud();
  }

  private cycleCamera(): void {
    if (this.phase !== 'driving') return;
    const index = CAMERA_MODES.indexOf(this.cameraMode);
    const next = CAMERA_MODES[(index + 1) % CAMERA_MODES.length];
    this.setCamera(next);
  }

  private setCamera(mode: CameraMode): void {
    if (!isCameraMode(mode) || this.phase !== 'driving') return;
    this.cameraMode = mode;
    this.rig.setMode(mode, true);
    this.audio.playClick();
    this.updateHud();
  }

  private toggleMute(): void {
    this.muted = !this.muted;
    this.audio.setMuted(this.muted);
    writeStored(STORAGE_MUTED, this.muted ? '1' : '0');
    if (!this.muted) {
      void this.audio.init().then(() => this.audio.playClick()).catch(() => {});
    }
    this.updateHud();
  }

  private setQuality(quality: QualityLevel, persist: boolean): void {
    if (!isQuality(quality)) return;
    if (quality === this.quality) return;
    this.applyQualityInternal(quality);
    if (persist) writeStored(STORAGE_QUALITY, quality);
    this.audio.playClick();
    if (this.phase !== 'menu') this.ui.notify(`画质已切换为「${QUALITY_LABELS[quality]}」`, 'info');
    this.updateHud();
  }

  private applyQualityInternal(quality: QualityLevel): void {
    this.quality = quality;
    const dpr = window.devicePixelRatio || 1;
    this.pixelRatio = quality === 'low' ? 1 : quality === 'medium' ? Math.min(dpr, 1.5) : Math.min(dpr, 2);

    this.renderer.setPixelRatio(this.pixelRatio);
    this.composer.setPixelRatio(this.pixelRatio);
    this.bloomPass.enabled = quality !== 'low';
    this.bloomPass.strength = quality === 'high' ? 0.13 : 0.08;
    this.bloomPass.radius = quality === 'high' ? 0.52 : 0.4;
    this.outputPass.enabled = true;
    this.edgeAntialias.enabled = quality === 'high';
    try {
      this.world.setQuality(quality);
    } catch (err) {
      console.warn('[APEX] world.setQuality failed', err);
    }
    this.handleResize();
  }

  private resetCarToRoad(): void {
    if (this.phase !== 'driving') return;
    const st = this.physics.state;
    this.input.clear();
    st.lateral = 0;
    st.lateralVel = 0;
    st.steer = 0;
    st.yawOffset = 0;
    st.travelYawOffset = 0;
    st.wheelSlip = 0;
    st.speed = Math.min(st.speed, 24);
    this.effects.clear();
    this.rig.snap();
    this.ui.notify('已复位到路面', 'info');
  }

  private handleDiscreteAction(action: DiscreteAction): void {
    switch (action) {
      case 'start':
        if (this.phase === 'menu') {
          const sel = this.ui.getSelected();
          this.beginDrive(sel.carId, sel.paintHex);
        }
        break;
      case 'pause':
        if (this.phase === 'driving') this.pauseGame();
        else if (this.phase === 'paused') this.resumeGame();
        break;
      case 'smart':
        if (this.phase === 'driving') this.toggleSmartDrive();
        break;
      case 'cameraNext':
        this.cycleCamera();
        break;
      case 'camera1':
        this.setCamera('chase');
        break;
      case 'camera2':
        this.setCamera('hood');
        break;
      case 'camera3':
        this.setCamera('cockpit');
        break;
      case 'camera4':
        this.setCamera('cinematic');
        break;
      case 'seasonNext':
        this.changeSeason(1);
        break;
      case 'seasonPrevious':
        this.changeSeason(-1);
        break;
      case 'reset':
        this.resetCarToRoad();
        break;
      default:
        break;
    }
  }

  /* ================================================================ */
  /*  Frame update                                                     */
  /* ================================================================ */

  private readonly tick = (now: number): void => {
    this.rafId = requestAnimationFrame(this.tick);
    const rawDt = (now - this.lastTimestamp) / 1000;
    this.lastTimestamp = now;
    const dt = THREE.MathUtils.clamp(Number.isFinite(rawDt) ? rawDt : 0, 0, MAX_FRAME_DT);
    this.elapsed += dt;

    if (rawDt > 0.0005 && rawDt < 0.5) {
      const inst = THREE.MathUtils.clamp(1 / rawDt, 1, 240);
      this.fpsSmooth += (inst - this.fpsSmooth) * 0.06;
    }

    /* ---- Simulation ------------------------------------------------ */
    if (this.phase === 'driving') {
      this.sessionTimeSec += dt;

      if (!this.debugFrozen) {
        this.accumulator += dt;
        let guard = 0;
        while (this.accumulator >= FIXED_DT && guard < 8) {
          const input = this.input.buildInput(FIXED_DT);
          this.physics.step(input, this.world.road);
          this.accumulator -= FIXED_DT;
          guard += 1;
        }
        if (this.accumulator > FIXED_DT * 3) this.accumulator = 0;

        const st = this.physics.state;
        const kmh = st.speed * 3.6;
        if (kmh > this.topSpeedKmh) this.topSpeedKmh = kmh;

        if (st.gear !== this.lastGear) {
          const dir: 1 | -1 = st.gear > this.lastGear ? 1 : -1;
          this.lastGear = st.gear;
          this.audio.shift(dir, st.throttle);
        }

        this.checkZoneTransition();
      }
    } else {
      this.accumulator = 0;
    }

    /* ---- Car pose + visuals ---------------------------------------- */
    this.updateShowcaseSlide(now);
    this.updateCarPose(dt);

    /* ---- Camera (frozen while paused for a clean freeze-frame) ------ */
    if (this.phase !== 'paused') {
      const st = this.physics.state;
      const frame: CameraFrame = {
        phase: this.phase,
        dt,
        time: this.elapsed,
        carPos: this.carRoot.position,
        carQuat: this.carRoot.quaternion,
        anchors: this.carVisual.anchors,
        speed: this.phase === 'driving' ? st.speed : 0,
        boosting: this.phase === 'driving' && st.boosting,
        steer: this.phase === 'driving' ? st.steer : 0,
        offRoad: this.phase === 'driving' && st.offRoad,
      };
      this.rig.update(frame);
    }

    /* ---- World streaming + atmosphere ------------------------------- */
    const focusS = this.phase === 'menu' ? START_S : this.physics.state.s;
    this.camera.userData.showcase = this.phase === 'menu';
    this.camera.userData.speed = this.physics.state.speed;
    this.world.update(dt, focusS, this.camera);

    /* ---- Visual FX + audio ----------------------------------------- */
    this.updateEffects(dt);
    this.updateAudio(dt);

    /* ---- HUD -------------------------------------------------------- */
    this.updateHud();

    /* ---- Render ----------------------------------------------------- */
    this.render();

    if (!this.bootDismissed) {
      this.bootDismissed = true;
      const boot = document.getElementById('boot-screen');
      if (boot) {
        requestAnimationFrame(() => {
          boot.classList.add('is-hidden');
          window.setTimeout(() => boot.remove(), 950);
        });
      }
    }
  };

  private updateCarPose(_dt: number): void {
    if (!this.carVisual || !this.physics) return;
    const st = this.physics.state;
    const spec = CAR_BY_ID[this.selectedCarId];
    const menu = this.phase === 'menu';
    const sampleS = menu ? START_S : st.s;
    const sample = this.world.road.sample(sampleS);
    const lateral = menu ? 0 : st.lateral;

    this.tmpSamplePos.set(
      sample.x + sample.rx * lateral,
      menu ? sample.y : this.world.groundHeight(sampleS,lateral) + .03,
      sample.z + sample.rz * lateral,
    );
    this.carRoot.position.copy(this.tmpSamplePos);

    let pitch = menu ? 0 : Math.atan(sample.slope);
    let yaw = sample.yaw;
    let roll = 0;
    if (!menu) {
      const speedFactor = THREE.MathUtils.clamp(st.speed / 35, 0, 1);
      pitch += THREE.MathUtils.clamp(st.acceleration * 0.0019, -0.03, 0.024);
      roll = THREE.MathUtils.clamp(
        st.gForce * 0.02 * speedFactor + st.steer * 0.011 * speedFactor,
        -0.075,
        0.075,
      );
      yaw += st.yawOffset;
      if (Math.abs(lateral) > sample.halfWidth) {
        const ground = this.world.groundHeight;
        const along = (ground(sampleS+1,lateral)-ground(sampleS-1,lateral))*.5;
        const across = (ground(sampleS,lateral+1)-ground(sampleS,lateral-1))*.5;
        const cos = Math.cos(st.yawOffset), sin = Math.sin(st.yawOffset);
        pitch += Math.atan(along*cos-across*sin) - Math.atan(sample.slope);
        roll += Math.atan(along*sin+across*cos);
      }
    }
    this.carRoot.rotation.x = pitch;
    this.carRoot.rotation.y = yaw;
    this.carRoot.rotation.z = roll;

    // Visual state fed to the car model (wheels, brake lights, boost flames…).
    const rawHandbrake = this.input ? this.input.buildInput(0).handbrake : false;
    const paused = this.phase === 'paused';
    const visual: CarVisualState = menu
      ? {
          dt: 0,
          speed: 0,
          rpm: spec.idleRpm + 60,
          gear: 0,
          steer: 0,
          throttle: 0,
          brake: 0,
          handbrake: false,
          boosting: false,
          shifting: false,
          smartDrive: false,
          braking: false,
          wheelSlip: 0,
        }
      : {
          dt: paused ? 0 : _dt,
          speed: st.speed,
          rpm: st.rpm,
          gear: st.gear,
          steer: st.steer,
          throttle: st.throttle,
          brake: st.brake,
          handbrake: rawHandbrake && !st.smartDrive,
          boosting: !paused && st.boosting,
          shifting: !paused && st.shifting,
          smartDrive: st.smartDrive,
          braking: st.brake > 0.06 || (rawHandbrake && !st.smartDrive),
          wheelSlip: st.wheelSlip,
        };
    this.carRoot.updateMatrixWorld(true);
    this.carVisual.update(visual);
    this.carRoot.updateMatrixWorld(true);
  }

  private updateEffects(dt: number): void {
    // Rear wheel world positions (fall back to approximate local points if a
    // car model did not provide any).
    const pts = this.carVisual.rearWheelPoints;
    if (pts && pts.length >= 2) {
      pts[0].getWorldPosition(this.rearWheelPos[0]);
      pts[1].getWorldPosition(this.rearWheelPos[1]);
    } else {
      this.tmpLocal.set(-0.82, 0.12, 1.42).applyMatrix4(this.carRoot.matrixWorld);
      this.rearWheelPos[0].copy(this.tmpLocal);
      this.tmpLocal.set(0.82, 0.12, 1.42).applyMatrix4(this.carRoot.matrixWorld);
      this.rearWheelPos[1].copy(this.tmpLocal);
    }

    this.tmpForward.set(0, 0, -1).applyQuaternion(this.carRoot.quaternion);
    this.tmpForward.y = 0;
    if (this.tmpForward.lengthSq() < 1e-6) this.tmpForward.set(0, 0, -1);
    this.tmpForward.normalize();

    const st = this.physics.state;
    const driving = this.phase === 'driving';
    const raw = this.input.buildInput(0);
    const frame: EffectsFrame = {
      active: driving,
      dt,
      carPos: this.carRoot.position,
      forward: this.tmpForward,
      speed: driving ? st.speed : 0,
      boosting: driving && st.boosting,
      wheelSlip: driving ? st.wheelSlip : 0,
      offRoad: driving && st.offRoad,
      handbrake: driving && raw.handbrake && !st.smartDrive,
      rearWheels: this.rearWheelPos,
    };
    this.effects.update(frame);
  }

  private updateAudio(dt: number): void {
    const st = this.physics.state;
    const spec = CAR_BY_ID[this.selectedCarId];
    const driving = this.phase === 'driving';
    this.audio.update({
      dt,
      rpm: this.phase === 'menu' ? spec.idleRpm : st.rpm,
      redline: spec.redline,
      throttle: driving ? st.throttle : 0,
      speed: driving ? st.speed : 0,
      boosting: driving && st.boosting,
      smartDrive: st.smartDrive,
      offRoad: driving && st.offRoad,
      shifting: driving && st.shifting,
      paused: !driving,
    });
  }

  private checkZoneTransition(): void {
    const env = this.world.road.environmentAt(this.physics.state.s);
    if (env.zoneIndex === this.lastZoneIndex) return;
    this.lastZoneIndex = env.zoneIndex;
    const kicker =
      env.zoneIndex === 0 && env.cycleIndex > 0
        ? `NEW LOOP · 第 ${env.cycleIndex + 1} 圈`
        : `ENTERING ZONE ${String(env.zoneIndex + 1).padStart(2, '0')} / ${String(this.world.zones.length || 9).padStart(2, '0')}`;
    this.ui.showToast({
      kicker,
      title: env.zoneName,
      subtitle: `${env.zoneNameEn} · ${env.zoneSubtitle}`,
      glyph: SEASON_LABELS[env.season].glyph,
      accent: env.zoneAccent,
      durationMs: 4400,
    });
    this.audio.playClick();
  }

  /* ================================================================ */
  /*  State builders                                                   */
  /* ================================================================ */

  private buildHudState(): HudState {
    const st: VehicleState = this.physics.state;
    const spec: CarSpec = CAR_BY_ID[this.selectedCarId];
    const focusS = this.phase === 'menu' ? START_S : st.s;
    const env: EnvironmentInfo = this.world.road.environmentAt(focusS);
    const menu = this.phase === 'menu';

    return {
      phase: this.phase,
      carId: this.selectedCarId,
      paintHex: this.selectedPaintHex,
      speedKmh: menu ? 0 : Math.max(0, st.speed * 3.6),
      rpm: menu ? spec.idleRpm : st.rpm,
      redline: spec.redline,
      gear: menu ? 0 : st.gear,
      gearCount: spec.gearRatios.length,
      transmission: menu ? 'auto' : st.transmission,
      smartDrive: menu ? false : st.smartDrive,
      boost: menu ? 1 : THREE.MathUtils.clamp(st.boost, 0, 1),
      boosting: !menu && st.boosting,
      throttle: menu ? 0 : THREE.MathUtils.clamp(st.throttle, 0, 1),
      brake: menu ? 0 : THREE.MathUtils.clamp(st.brake, 0, 1),
      steer: menu ? 0 : THREE.MathUtils.clamp(st.steer, -1, 1),
      cameraMode: this.cameraMode,
      environment: env,
      odometerM: menu ? 0 : Math.max(0, st.odometer),
      zoneProgressM: env.progress * env.zoneLength,
      offRoad: !menu && st.offRoad,
      shifting: !menu && st.shifting,
      limiter: !menu && st.limiter,
      gForce: menu ? 0 : st.gForce,
      quality: this.quality,
      muted: this.muted,
      fps: Math.round(this.fpsSmooth),
      sessionTimeSec: this.sessionTimeSec,
      topSpeedKmh: this.topSpeedKmh,
      smartStatus: !menu && st.smartDrive ? st.smartStatus || '智能巡航' : undefined,
    };
  }

  private updateHud(): void {
    this.ui.update(this.buildHudState());
  }

  /* ================================================================ */
  /*  Rendering / lifecycle                                            */
  /* ================================================================ */

  private render(): void {
    if (this.quality === 'low' || this.phase === 'menu') {
      this.renderer.render(this.scene, this.camera);
    } else {
      this.composer.render();
    }
  }

  private readonly handleResize = (): void => {
    const w = Math.max(1, window.innerWidth);
    const h = Math.max(1, window.innerHeight);
    this.camera.aspect = w / h;
    this.camera.updateProjectionMatrix();
    this.renderer.setPixelRatio(this.pixelRatio);
    this.renderer.setSize(w, h, false);
    this.composer.setPixelRatio(this.pixelRatio);
    this.composer.setSize(w, h);
    this.edgeAntialias.uniforms.resolution.value.set(1 / (w * this.pixelRatio), 1 / (h * this.pixelRatio));
  };

  private readonly handleVisibility = (): void => {
    if (document.hidden) {
      if (this.phase === 'driving') this.pauseGame();
      this.input.clear();
    }
  };

  private blurActiveElement(): void {
    const active = document.activeElement;
    if (active instanceof HTMLElement && active !== document.body) active.blur();
  }

  private clearWelcomeTimer(): void {
    if (this.welcomeTimer !== null) {
      window.clearTimeout(this.welcomeTimer);
      this.welcomeTimer = null;
    }
  }

  start(): void {
    this.startLoop();
  }

  /* ================================================================ */
  /*  Debug / QA API — window.__APEX__                                 */
  /* ================================================================ */

  private teleport(s: number, speedKmh = 0): void {
    if (!Number.isFinite(s)) return;
    const st = this.physics.state;
    st.s = Math.max(0, s);
    st.lateral = 0;
    st.lateralVel = 0;
    st.steer = 0;
    st.yawOffset = 0;
    st.travelYawOffset = 0;
    st.wheelSlip = 0;
    st.speed = THREE.MathUtils.clamp(speedKmh / 3.6, 0, 140);
    st.odometer = Math.max(st.odometer, st.s - START_S);
    this.accumulator = 0;
    this.lastZoneIndex = this.world.road.environmentAt(st.s).zoneIndex;
    this.effects.clear();
    this.rig.snap();
    this.updateCarPose(0);
  }

  private startDriveForDebug(): void {
    this.beginDrive(this.selectedCarId, this.selectedPaintHex);
  }

  private exposeDebugApi(): void {
    const game = this;
    const api = {
      start: (carId?: CarId, paintHex?: string, camera?: CameraMode) => {
        if (carId && isCarId(carId)) this.selectCar(carId, paintHex ?? resolvePaint(carId));
        const sel = { carId: this.selectedCarId, paintHex: this.selectedPaintHex };
        this.beginDrive(sel.carId, sel.paintHex);
        if (camera && isCameraMode(camera)) this.setCamera(camera);
      },
      selectCar: (carId: CarId, paintHex?: string) => {
        this.selectCar(carId, paintHex ?? resolvePaint(carId));
      },
      teleport: (s: number, speedKmh = 0) => this.teleport(s, speedKmh),
      setSpeed: (kmh: number) => {
        this.physics.state.speed = THREE.MathUtils.clamp(kmh / 3.6, 0, 140);
      },
      setCamera: (mode: CameraMode) => this.setCamera(mode),
      setSmart: (on: boolean) => {
        if (this.phase !== 'driving') return;
        if (this.physics.state.smartDrive !== on) this.toggleSmartDrive();
      },
      setFrozen: (frozen: boolean) => {
        this.debugFrozen = frozen;
      },
      pause: () => this.pauseGame(),
      resume: () => this.resumeGame(),
      restart: () => this.beginDrive(this.selectedCarId, this.selectedPaintHex),
      exitToMenu: () => this.exitToMenu(),
      setQuality: (q: QualityLevel) => this.setQuality(q, false),
      toggleMute: () => this.toggleMute(),
      ride: (control: TouchControl, pressed: boolean) => this.input.setTouch(control, pressed),
      /**
       * Fast-forward the real physics against the real generated road without
       * rendering. Used for automated QA of the smart driver / gearbox.
       */
      simulate: (
        seconds: number,
        mode: 'smart' | 'throttle' | 'coast' = 'smart',
        opts: { throttle?: number; brake?: number; steer?: number; boost?: boolean; handbrake?: boolean } = {},
      ) => {
        const steps = Math.min(120 * 600, Math.max(0, Math.round(seconds / FIXED_DT)));
        if (this.phase !== 'driving') this.startDriveForDebug();
        if (mode === 'smart') this.physics.setSmartDrive(true);
        else this.physics.setSmartDrive(false);
        let maxAbsLateral = 0;
        let maxSpeedKmh = 0;
        let minSpeedKmh = Infinity;
        let offRoadSteps = 0;
        let maxAbsRpmError = 0;
        let nan = false;
        const zonesVisited = new Set<number>();
        const spec = CAR_BY_ID[this.selectedCarId];
        for (let i = 0; i < steps; i++) {
          const input: DriveInput = {
            throttle: mode === 'throttle' ? (opts.throttle ?? 1) : 0,
            brake: mode === 'throttle' ? (opts.brake ?? 0) : 0,
            steer: mode === 'throttle' ? (opts.steer ?? 0) : 0,
            handbrake: mode === 'throttle' ? !!opts.handbrake : false,
            boost: mode === 'throttle' ? !!opts.boost : false,
            dt: FIXED_DT,
          };
          this.physics.step(input, this.world.road);
          const st = this.physics.state;
          zonesVisited.add(this.world.road.environmentAt(st.s).zoneIndex);
          maxAbsLateral = Math.max(maxAbsLateral, Math.abs(st.lateral));
          maxSpeedKmh = Math.max(maxSpeedKmh, st.speed * 3.6);
          minSpeedKmh = Math.min(minSpeedKmh, st.speed * 3.6);
          if (st.offRoad) offRoadSteps += 1;
          maxAbsRpmError = Math.max(maxAbsRpmError, Math.max(0, -st.rpm, st.rpm - spec.redline - 400));
          if (
            !Number.isFinite(st.s) ||
            !Number.isFinite(st.lateral) ||
            !Number.isFinite(st.speed) ||
            !Number.isFinite(st.rpm)
          ) {
            nan = true;
            break;
          }
        }
        const st = this.physics.state;
        const env = this.world.road.environmentAt(st.s);
        this.lastZoneIndex = env.zoneIndex;
        this.lastGear = st.gear;
        st.odometer = Math.max(st.odometer, st.s - START_S);
        this.accumulator = 0;
        this.effects.clear();
        this.rig.snap();
        this.updateCarPose(0);
        return {
          steps,
          s: st.s,
          lateral: st.lateral,
          maxAbsLateral,
          minSpeedKmh: Number.isFinite(minSpeedKmh) ? minSpeedKmh : 0,
          maxSpeedKmh,
          offRoadSteps,
          maxAbsRpmError,
          nan,
          rpm: st.rpm,
          gear: st.gear + 1,
          transmission: st.transmission,
          smartDrive: st.smartDrive,
          smartStatus: st.smartStatus,
          zoneIndex: env.zoneIndex,
          zoneName: env.zoneName,
          zonesVisited: [...zonesVisited].sort((a, b) => a - b),
          cyclesCompleted: Math.floor((st.s - START_S) / this.world.road.cycleLength),
          odometerM: st.odometer,
        };
      },
      snapshot: () => {
        const st = this.physics.state;
        const env = this.world.road.environmentAt(this.phase === 'menu' ? START_S : st.s);
        return {
          phase: this.phase,
          carId: this.selectedCarId,
          paintHex: this.selectedPaintHex,
          cameraMode: this.cameraMode,
          quality: this.quality,
          s: st.s,
          lateral: st.lateral,
          speedKmh: st.speed * 3.6,
          rpm: st.rpm,
          gear: st.gear + 1,
          transmission: st.transmission,
          smartDrive: st.smartDrive,
          smartStatus: st.smartStatus,
          muted: this.muted,
          sessionTimeSec: this.sessionTimeSec,
          topSpeedKmh: this.topSpeedKmh,
          boost: st.boost,
          boosting: st.boosting,
          throttle: st.throttle,
          brake: st.brake,
          steer: st.steer,
          yawOffset: st.yawOffset,
          travelYawOffset: st.travelYawOffset,
          slipAngle: st.yawOffset - st.travelYawOffset,
          lateralVel: st.lateralVel,
          wheelSlip: st.wheelSlip,
          gForce: st.gForce,
          shifting: st.shifting,
          limiter: st.limiter,
          offRoad: st.offRoad,
          zoneIndex: env.zoneIndex,
          zoneName: env.zoneName,
          season: env.season,
          biome: env.biome,
          fps: Math.round(this.fpsSmooth),
          odometerM: st.odometer,
          cameraPos: this.camera.position.toArray(),
          drawCalls: this.renderer.info.render.calls,
          triangles: this.renderer.info.render.triangles,
        };
      },
      get world() {
        return game.world;
      },
      get physics() {
        return game.physics;
      },
      get car() {
        return game.carVisual;
      },
      get rig() {
        return game.rig;
      },
      get renderer() {
        return game.renderer;
      },
    };
    (window as unknown as { __APEX__: typeof api }).__APEX__ = api;
  }
}

/* ------------------------------------------------------------------ */
/*  Bootstrap                                                          */
/* ------------------------------------------------------------------ */

function boot(): void {
  try {
    const params = new URLSearchParams(window.location.search);
    const game = new ApexInfiniteGame(params);
    game.start();
  } catch (err) {
    console.error('[APEX INFINITE] failed to start', err);
    const detail = err instanceof Error ? err.message : String(err);
    const webglIssue = /webgl|context/i.test(detail);
    showFatalError(
      webglIssue
        ? '当前浏览器或设备未能创建 WebGL 2 上下文。请开启硬件加速，或改用最新版 Chrome / Edge / Safari 打开。'
        : '启动过程中遇到了意外错误，请刷新页面重试。',
      detail,
    );
  }
}

if (document.readyState === 'loading') {
  document.addEventListener('DOMContentLoaded', boot, { once: true });
} else {
  boot();
}
