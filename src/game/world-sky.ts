import * as THREE from 'three';
import type { LookRuntime, WeatherKind } from './world-look';
import { type WorldTextures } from './world-geo';
import { mulberry32 } from './world-road';

/* ------------------------------------------------------------------ */
/*  Sky dome                                                           */
/* ------------------------------------------------------------------ */

const SKY_VERT = /* glsl */ `
varying vec3 vDir;
void main() {
  vDir = position;
  gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
}
`;

const SKY_FRAG = /* glsl */ `
uniform sampler2D dawn, mountain, clouds, desert;
uniform vec3 weights;
uniform vec3 uTop;
uniform vec3 uHorizon;
uniform vec3 uGround;
uniform vec3 uSunColor;
uniform vec3 uSunDir;
uniform vec3 uCloudColor;
uniform vec3 uCloudShade;
uniform float uCloudAmount;
uniform float uCloudDrift;
uniform float uTime;
varying vec3 vDir;

float hash21(vec2 p) {
  p = fract(p * vec2(123.34, 456.21));
  p += dot(p, p + 45.32);
  return fract(p.x * p.y);
}
float vnoise2(vec2 p) {
  vec2 i = floor(p);
  vec2 f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  float a = hash21(i);
  float b = hash21(i + vec2(1.0, 0.0));
  float c = hash21(i + vec2(0.0, 1.0));
  float d = hash21(i + vec2(1.0, 1.0));
  return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
float fbm4(vec2 p) {
  float s = 0.0;
  float a = 0.5;
  for (int i = 0; i < 4; i++) {
    s += a * vnoise2(p);
    p = p * 2.03 + vec2(17.1, 9.7);
    a *= 0.5;
  }
  return s / 0.9375;
}

void main() {
  vec3 d = normalize(vDir);
  float h = d.y;
  vec3 col = mix(uHorizon, uTop, pow(clamp(h, 0.0, 1.0), 0.38));
  col = mix(col, uGround, smoothstep(0.0, -0.14, h));

  vec3 sd = normalize(uSunDir);
  float c = max(dot(d, sd), 0.0);
  float disc = smoothstep(0.99935, 0.99972, c);
  float halo = pow(c, 220.0) * 0.6 + pow(c, 22.0) * 0.28 + pow(c, 4.0) * 0.12;
  col += uSunColor * (disc * 7.0 + halo);
  // warm glow hugging the horizon on the sun side
  float horizonBand = 1.0 - smoothstep(0.0, 0.42, max(h, 0.0));
  col += uSunColor * pow(c, 3.0) * 0.2 * horizonBand;

  if (h > -0.03) {
    vec2 p = d.xz / (max(h, 0.0) + 0.2) * 1.3;
    vec2 wind = vec2(uTime * 0.0055 + uCloudDrift, uTime * 0.0022);
    float n = fbm4(p + wind);
    float n2 = fbm4(p * 2.6 + wind * 1.5 + 4.1);
    float mixn = n * 0.72 + n2 * 0.28;
    float cov = smoothstep(1.0 - uCloudAmount, 1.0 - uCloudAmount + 0.34, mixn);
    float fade = smoothstep(0.015, 0.17, h);
    float dens = smoothstep(0.35, 0.8, mixn);
    vec3 ccol = mix(uCloudColor, uCloudShade, dens * 0.55);
    ccol += uSunColor * pow(c, 5.0) * 0.35;
    col = mix(col, ccol, cov * fade * 0.94);
  }

  float a=atan(d.x,-d.z)/6.2831853;
  float v=asin(clamp(h,-1.,1.))/3.14159265;
  if(weights.z>.5){
    vec3 scene=texture2D(dawn,vec2(a+.93,.504+v*.95)).rgb;
    col=scene*vec3(1.13,.97,1.03);
  }else{
    vec3 peak=texture2D(mountain,vec2(a+.49,.51+v*1.43)).rgb;
    vec3 summer=texture2D(desert,vec2(a+.52,.506+v*.85)).rgb;
    vec3 autumn=texture2D(dawn,vec2(a+.55,.51+v*.63)).rgb;
    vec3 sky=texture2D(clouds,vec2(a+.5+uTime*.00025,.505+v*1.23)).rgb;
    vec3 day=mix(peak,sky,smoothstep(.274,.355,h));
    vec3 photo=mix(day,summer,weights.x);
    photo=mix(photo,autumn,weights.y);
    col=mix(photo*1.05,col,.09);
    float hazeBand = 1.0 - smoothstep(-.018, .115, h);
    col=mix(col, uHorizon*.84, .76*hazeBand);
  }
  gl_FragColor = vec4(col, 1.0);
  #include <tonemapping_fragment>
  #include <colorspace_fragment>
}
`;

export interface SkyHandle {
  weights: THREE.Vector3;
  reflections: THREE.Texture;
  mesh: THREE.Mesh;
  uniforms: {
    uTop: { value: THREE.Color };
    uHorizon: { value: THREE.Color };
    uGround: { value: THREE.Color };
    uSunColor: { value: THREE.Color };
    uSunDir: { value: THREE.Vector3 };
    uCloudColor: { value: THREE.Color };
    uCloudShade: { value: THREE.Color };
    uCloudAmount: { value: number };
    uCloudDrift: { value: number };
    uTime: { value: number };
  };
  dispose(): void;
}

export function createSky(): SkyHandle {
  const geo = new THREE.SphereGeometry(1, 32, 16);
  const weights=new THREE.Vector3();
  const reflections=new THREE.TextureLoader().load('./scenery/reflection.jpg');
  reflections.mapping=THREE.EquirectangularReflectionMapping;
  reflections.colorSpace=THREE.SRGBColorSpace;
  function pano(name:string){
    const tex=new THREE.TextureLoader().load('./scenery/'+name+'.jpg');
    tex.wrapS=THREE.RepeatWrapping;
    tex.colorSpace=THREE.SRGBColorSpace;
    return {value:tex};
  }
  const uniforms = {
    weights:{value:weights}, dawn:pano('kiara_1_dawn'), mountain:pano('alps_field'),
    clouds:pano('kloppenheim_06'),desert:pano('drakensberg_solitary_mountain'),
    uTop: { value: new THREE.Color() },
    uHorizon: { value: new THREE.Color() },
    uGround: { value: new THREE.Color() },
    uSunColor: { value: new THREE.Color() },
    uSunDir: { value: new THREE.Vector3(0, 1, 0) },
    uCloudColor: { value: new THREE.Color() },
    uCloudShade: { value: new THREE.Color() },
    uCloudAmount: { value: 0.5 },
    uCloudDrift: { value: 0 },
    uTime: { value: 0 },
  };
  const mat = new THREE.ShaderMaterial({
    uniforms,
    vertexShader: SKY_VERT,
    fragmentShader: SKY_FRAG,
    side: THREE.BackSide,
    depthWrite: false,
    depthTest: false,
    fog: false,
    toneMapped: true,
  });
  const mesh = new THREE.Mesh(geo, mat);
  mesh.name = 'sky';
  mesh.frustumCulled = false;
  mesh.renderOrder = -1000;
  mesh.matrixAutoUpdate = true;
  return {
    mesh, weights, reflections,
    uniforms,
    dispose() {
      reflections.dispose();
      for(const t of [uniforms.dawn,uniforms.mountain,uniforms.clouds,uniforms.desert]) t.value.dispose();
      geo.dispose();
      mat.dispose();
    },
  };
}

/* ------------------------------------------------------------------ */
/*  Procedural environment map (PMREM)                                 */
/* ------------------------------------------------------------------ */

export interface EnvHandle {
  build(look: LookRuntime): THREE.WebGLRenderTarget;
  dispose(): void;
}

export function createEnvBuilder(renderer: THREE.WebGLRenderer): EnvHandle {
  const pmrem = new THREE.PMREMGenerator(renderer);
  const envScene = new THREE.Scene();

  const sphereGeo = new THREE.SphereGeometry(60, 28, 18);
  const pos = sphereGeo.getAttribute('position') as THREE.BufferAttribute;
  const vcol = new Float32Array(pos.count * 3);
  sphereGeo.setAttribute('color', new THREE.BufferAttribute(vcol, 3));
  const domeMat = new THREE.MeshBasicMaterial({
    vertexColors: true,
    side: THREE.BackSide,
    toneMapped: false,
    fog: false,
  });
  const dome = new THREE.Mesh(sphereGeo, domeMat);
  envScene.add(dome);

  // ground bounce disc (brightens the lower hemisphere slightly)
  const floorGeo = new THREE.CircleGeometry(56, 24);
  const floorMat = new THREE.MeshBasicMaterial({ color: 0x444444, side: THREE.DoubleSide, toneMapped: false, fog: false });
  const floor = new THREE.Mesh(floorGeo, floorMat);
  floor.rotation.x = -Math.PI / 2;
  floor.position.y = -6;
  envScene.add(floor);

  const sunGeo = new THREE.SphereGeometry(4.6, 14, 10);
  const sunMat = new THREE.MeshBasicMaterial({ color: 0xffffff, toneMapped: false, fog: false });
  const sunMesh = new THREE.Mesh(sunGeo, sunMat);
  envScene.add(sunMesh);

  const tmp = new THREE.Color();

  return {
    build(look: LookRuntime): THREE.WebGLRenderTarget {
      for (let i = 0; i < pos.count; i++) {
        const x = pos.getX(i) / 60;
        const y = pos.getY(i) / 60;
        const z = pos.getZ(i) / 60;
        if (y >= 0) {
          const k = Math.pow(Math.min(1, y), 0.5);
          tmp.copy(look.skyHorizon).lerp(look.skyTop, k);
        } else {
          const k = Math.min(1, -y / 0.32);
          tmp.copy(look.skyHorizon).lerp(look.skyGround, k);
        }
        vcol[i * 3] = tmp.r;
        vcol[i * 3 + 1] = tmp.g;
        vcol[i * 3 + 2] = tmp.b;
      }
      const colAttr = sphereGeo.getAttribute('color') as THREE.BufferAttribute;
      colAttr.needsUpdate = true;

      floorMat.color.copy(look.hemiGround).multiplyScalar(0.55);
      sunMesh.position.copy(look.sunDir).multiplyScalar(44);
      sunMat.color.copy(look.sunColor).multiplyScalar(7.0);
      const rt = pmrem.fromScene(envScene, 0.035, 0.5, 200);
      return rt;
    },
    dispose() {
      pmrem.dispose();
      sphereGeo.dispose();
      domeMat.dispose();
      floorGeo.dispose();
      floorMat.dispose();
      sunGeo.dispose();
      sunMat.dispose();
    },
  };
}

/* ------------------------------------------------------------------ */
/*  Weather particle systems                                           */
/* ------------------------------------------------------------------ */

const PARTICLE_VERT = /* glsl */ `
attribute float aSize;
attribute float aMix;
attribute float aPhase;
uniform vec3 uColorA;
uniform vec3 uColorB;
uniform float uOpacity;
uniform float uScale;
uniform float uTime;
uniform float uNearStart;
uniform float uNearEnd;
uniform float uMaxSize;
varying vec3 vColor;
varying float vAlpha;
void main() {
  vec4 mv = modelViewMatrix * vec4(position, 1.0);
  gl_Position = projectionMatrix * mv;
  float dist = -mv.z;
  gl_PointSize = min(aSize * uScale / max(dist, 0.5), uMaxSize);
  vColor = mix(uColorA, uColorB, aMix);
  float twinkle = 0.84 + 0.16 * sin(uTime * 2.3 + aPhase * 6.2831);
  vAlpha = uOpacity * smoothstep(uNearStart, uNearEnd, dist) * (1.0 - smoothstep(52.0, 78.0, dist)) * twinkle;
}
`;

const PARTICLE_FRAG = /* glsl */ `
uniform sampler2D uMap;
varying vec3 vColor;
varying float vAlpha;
void main() {
  vec4 t = texture2D(uMap, gl_PointCoord);
  float a = t.a * vAlpha;
  if (a < 0.004) discard;
  gl_FragColor = vec4(vColor * t.rgb, a);
  #include <tonemapping_fragment>
  #include <colorspace_fragment>
}
`;

interface FieldConfig {
  max: number;
  boxX: number;
  boxZ: number;
  boxY: number;
  yBase: number;
  sizeMin: number;
  sizeMax: number;
  additive: boolean;
  baseOpacity: number;
  windX: [number, number];
  windZ: [number, number];
  velY: [number, number];
  swirl: number;
  swirlFreq: number;
  nearStart: number;
  nearEnd: number;
  maxSize: number;
}

const FIELD_CONFIG: Record<WeatherKind, FieldConfig> = {
  snow: {
    max: 460, boxX: 24, boxZ: 24, boxY: 16, yBase: -1.5,
    sizeMin: .065, sizeMax: .18, additive: false, baseOpacity: .94,
    windX: [.25, .9], windZ: [-.25, .3], velY: [-2.4, -.95],
    swirl: .35, swirlFreq: .65, nearStart: 1.2, nearEnd: 3, maxSize: 16,
  },
  petals: {
    max: 340,
    boxX: 26,
    boxZ: 26,
    boxY: 13,
    yBase: -1.5,
    sizeMin: 0.15,
    sizeMax: 0.32,
    additive: false,
    baseOpacity: 0.95,
    windX: [1.4, 3.0],
    windZ: [-0.5, 0.8],
    velY: [-1.25, -0.55],
    swirl: 0.5,
    swirlFreq: 1.1,
    nearStart: 1.6,
    nearEnd: 5.0,
    maxSize: 48,
  },
  motes: {
    max: 300,
    boxX: 24,
    boxZ: 24,
    boxY: 10,
    yBase: -1.0,
    sizeMin: 0.07,
    sizeMax: 0.17,
    additive: true,
    baseOpacity: 0.95,
    windX: [0.1, 0.5],
    windZ: [-0.25, 0.35],
    velY: [0.06, 0.34],
    swirl: 0.35,
    swirlFreq: 0.8,
    nearStart: 1.0,
    nearEnd: 2.6,
    maxSize: 42,
  },
  leaves: {
    max: 320,
    boxX: 28,
    boxZ: 28,
    boxY: 14,
    yBase: -1.5,
    sizeMin: 0.22,
    sizeMax: 0.42,
    additive: false,
    baseOpacity: 0.95,
    windX: [1.1, 2.6],
    windZ: [-0.5, 0.9],
    velY: [-1.8, -0.85],
    swirl: 0.9,
    swirlFreq: 1.4,
    nearStart: 1.6,
    nearEnd: 4.4,
    maxSize: 54,
  },
  dust: {
    max: 150,
    boxX: 34,
    boxZ: 34,
    boxY: 11,
    yBase: -1.2,
    sizeMin: 1.5,
    sizeMax: 3.6,
    additive: false,
    baseOpacity: 0.4,
    windX: [6.5, 13],
    windZ: [-2.2, 2.2],
    velY: [-0.1, 0.4],
    swirl: 0.5,
    swirlFreq: 0.6,
    nearStart: 3.0,
    nearEnd: 8.0,
    maxSize: 130,
  },
};

function wrapSpan(d: number, span: number): number {
  const r = d % span;
  return r < 0 ? r + span : r;
}

export class ParticleField {
  readonly kind: WeatherKind;
  readonly cfg: FieldConfig;
  readonly points: THREE.Points;
  readonly geometry: THREE.BufferGeometry;
  readonly material: THREE.ShaderMaterial;
  private readonly positions: Float32Array;
  private readonly vx: Float32Array;
  private readonly vy: Float32Array;
  private readonly vz: Float32Array;
  private readonly phase: Float32Array;
  count: number;
  targetOpacity = 0;
  opacity = 0;

  constructor(
    kind: WeatherKind,
    texture: THREE.Texture,
    sharedColors: { uColorA: { value: THREE.Color }; uColorB: { value: THREE.Color } },
    seed: number,
  ) {
    this.kind = kind;
    const cfg = FIELD_CONFIG[kind];
    this.cfg = cfg;
    const n = cfg.max;
    this.count = n;
    const rnd = mulberry32(seed);

    this.positions = new Float32Array(n * 3);
    this.vx = new Float32Array(n);
    this.vy = new Float32Array(n);
    this.vz = new Float32Array(n);
    this.phase = new Float32Array(n);
    const sizes = new Float32Array(n);
    const mix = new Float32Array(n);
    const phaseAttr = new Float32Array(n);

    for (let i = 0; i < n; i++) {
      this.positions[i * 3] = (rnd() * 2 - 1) * cfg.boxX;
      this.positions[i * 3 + 1] = cfg.yBase + rnd() * cfg.boxY;
      this.positions[i * 3 + 2] = (rnd() * 2 - 1) * cfg.boxZ;
      this.vx[i] = cfg.windX[0] + rnd() * (cfg.windX[1] - cfg.windX[0]);
      this.vy[i] = cfg.velY[0] + rnd() * (cfg.velY[1] - cfg.velY[0]);
      this.vz[i] = cfg.windZ[0] + rnd() * (cfg.windZ[1] - cfg.windZ[0]);
      this.phase[i] = rnd();
      phaseAttr[i] = this.phase[i];
      sizes[i] = cfg.sizeMin + rnd() * (cfg.sizeMax - cfg.sizeMin);
      mix[i] = rnd();
    }

    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.BufferAttribute(this.positions, 3).setUsage(THREE.DynamicDrawUsage));
    geo.setAttribute('aSize', new THREE.BufferAttribute(sizes, 1));
    geo.setAttribute('aMix', new THREE.BufferAttribute(mix, 1));
    geo.setAttribute('aPhase', new THREE.BufferAttribute(phaseAttr, 1));
    geo.boundingSphere = new THREE.Sphere(new THREE.Vector3(), 1e6);
    this.geometry = geo;

    this.material = new THREE.ShaderMaterial({
      uniforms: {
        uMap: { value: texture },
        uColorA: sharedColors.uColorA,
        uColorB: sharedColors.uColorB,
        uOpacity: { value: 0 },
        uScale: { value: 700 },
        uTime: { value: 0 },
        uNearStart: { value: cfg.nearStart },
        uNearEnd: { value: cfg.nearEnd },
        uMaxSize: { value: cfg.maxSize },
      },
      vertexShader: PARTICLE_VERT,
      fragmentShader: PARTICLE_FRAG,
      transparent: true,
      depthWrite: false,
      depthTest: true,
      blending: cfg.additive ? THREE.AdditiveBlending : THREE.NormalBlending,
      fog: false,
      toneMapped: true,
    });
    this.points = new THREE.Points(geo, this.material);
    this.points.name = 'weather-' + kind;
    this.points.frustumCulled = false;
    this.points.renderOrder = 30;
    this.points.visible = false;
  }

  setDensity(scale: number): void {
    this.count = Math.max(12, Math.round(this.cfg.max * scale));
    this.geometry.setDrawRange(0, this.count);
  }

  update(dt: number, time: number, cx: number, cy: number, cz: number, pixelScale: number): void {
    this.material.uniforms.uTime.value = time;
    this.material.uniforms.uScale.value = pixelScale;
    this.material.uniforms.uOpacity.value = this.opacity * this.cfg.baseOpacity;
    if (this.opacity <= 0.01) {
      this.points.visible = false;
      return;
    }
    this.points.visible = true;
    const cfg = this.cfg;
    const p = this.positions;
    const phase = this.phase;
    const f = cfg.swirlFreq * 6.2831853;
    const amp = cfg.swirl;
    const yMin = cy + cfg.yBase;
    const xMin = cx - cfg.boxX;
    const zMin = cz - cfg.boxZ;
    const dtc = Math.min(dt, 0.1);
    const n = this.count;
    for (let i = 0; i < n; i++) {
      const i3 = i * 3;
      const ph = phase[i];
      const x = p[i3] + (this.vx[i] + Math.sin(time * f + ph * 6.2831) * amp) * dtc;
      const y = p[i3 + 1] + (this.vy[i] + Math.sin(time * f * 0.63 + ph * 11.0) * 0.16) * dtc;
      const z = p[i3 + 2] + (this.vz[i] + Math.cos(time * f * 0.81 + ph * 7.3) * amp) * dtc;
      p[i3] = xMin + wrapSpan(x - xMin, cfg.boxX * 2);
      p[i3 + 1] = yMin + wrapSpan(y - yMin, cfg.boxY);
      p[i3 + 2] = zMin + wrapSpan(z - zMin, cfg.boxZ * 2);
    }
    (this.geometry.getAttribute('position') as THREE.BufferAttribute).needsUpdate = true;
  }

  dispose(): void {
    this.geometry.dispose();
    this.material.dispose();
  }
}

export interface WeatherHandle {
  fields: Record<WeatherKind, ParticleField>;
  group: THREE.Group;
  setDensity(scale: number): void;
  update(
    dt: number,
    time: number,
    camera: THREE.PerspectiveCamera,
    active: WeatherKind,
    pixelScale: number,
    colorA: THREE.Color,
    colorB: THREE.Color,
  ): void;
  dispose(): void;
}

export function createWeather(textures: WorldTextures, seed: number): WeatherHandle {
  const texOf: Record<WeatherKind, THREE.Texture> = {
    snow: textures.mote,
    petals: textures.petal,
    motes: textures.mote,
    leaves: textures.leaf,
    dust: textures.dust,
  };
  const sharedColors = { uColorA: { value: new THREE.Color() }, uColorB: { value: new THREE.Color() } };
  const group = new THREE.Group();
  group.name = 'weather';
  const kinds: WeatherKind[] = ['petals', 'motes', 'leaves', 'dust', 'snow'];
  const fields = {} as Record<WeatherKind, ParticleField>;
  for (let i = 0; i < kinds.length; i++) {
    const k = kinds[i];
    const field = new ParticleField(k, texOf[k], sharedColors, (seed + 5000 + i * 97) >>> 0);
    fields[k] = field;
    group.add(field.points);
  }
  return {
    fields,
    group,
    setDensity(scale: number) {
      for (const k of kinds) fields[k].setDensity(scale);
    },
    update(dt, time, camera, active, pixelScale, colorA, colorB) {
      sharedColors.uColorA.value.copy(colorA);
      sharedColors.uColorB.value.copy(colorB);
      const pos = camera.position;
      const blend = Math.min(1, Math.max(0, dt) * 2.4);
      for (const k of kinds) {
        const f = fields[k];
        f.targetOpacity = k === active ? 1 : 0;
        f.opacity += (f.targetOpacity - f.opacity) * blend;
        if (f.targetOpacity === 0 && f.opacity < 0.01) {
          f.opacity = 0;
          f.points.visible = false;
          continue;
        }
        f.update(dt, time, pos.x, pos.y, pos.z, pixelScale);
      }
    },
    dispose() {
      for (const k of kinds) fields[k].dispose();
    },
  };
}
