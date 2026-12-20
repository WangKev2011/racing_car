import { roadFinish } from './surface';
import * as THREE from 'three';
import { HDRLoader } from 'three/addons/loaders/HDRLoader.js';
import type { EnvironmentInfo, QualityLevel, Road, RoadSample, World, WorldOptions } from './types';
import { SEASONS } from './types';
import { RoadPath, ZONE_DEFS, blendAt, computeBlend, hashInts, mulberry32, type RoadBlend } from './world-road';
import { blendLook, createLookRuntime, weatherAt, type LookRuntime, type WeatherKind } from './world-look';
import { canopyTexture, buildPropGeometries, buildTextures, type PropGeometries, type WorldTextures } from './world-geo';
import {
  TerrainSampler,
  buildArchGeometry,
  buildRoadChunk,
  buildTerrainGeometry,
  buildWaterGeometry,
} from './world-terrain';
import { buildChunkProps, type PropMaterials } from './world-props';
import {
  createEnvBuilder,
  createSky,
  createWeather,
  type EnvHandle,
  type SkyHandle,
  type WeatherHandle,
} from './world-sky';

/* ------------------------------------------------------------------ */
/*  Streaming / quality profiles                                       */
/* ------------------------------------------------------------------ */

const CHUNK_LEN = 200;
const START_GATE_S = 44;
const TAU = Math.PI * 2;

interface QualityProfile {
  ahead: number;
  behind: number;
  terrainDs: number;
  lateral: number[];
  density: number;
  shadowMapSize: number;
  shadowRadius: number;
  particleScale: number;
  envInterval: number;
}

const QUALITY_PROFILES: Record<QualityLevel, QualityProfile> = {
  high: {
    ahead: 1050,
    behind: 155,
    terrainDs: 5,
    lateral: [
      0, 2.8, 5.6, 6.4, 7.4, 8.6, 10.2, 12.5, 15.5, 19.5, 24.5, 31, 39, 49, 61, 75, 91, 108, 127, 148, 170,
      192, 213, 232, 249, 265,
    ],
    density: 1,
    shadowMapSize: 2048,
    shadowRadius: 62,
    particleScale: 1,
    envInterval: 1.5,
  },
  medium: {
    ahead: 950,
    behind: 135,
    terrainDs: 10,
    lateral: [0, 5.6, 6.8, 8.2, 10, 12.5, 16.5, 22, 29, 38, 50, 66, 86, 112, 145, 190, 255],
    density: 0.62,
    shadowMapSize: 1024,
    shadowRadius: 48,
    particleScale: 0.62,
    envInterval: 2.2,
  },
  low: {
    ahead: 820,
    behind: 115,
    terrainDs: 12.5,
    lateral: [0, 5.6, 7.2, 9.2, 12.5, 18, 26, 38, 56, 82, 118, 165, 235],
    density: 0.28,
    shadowMapSize: 1024,
    shadowRadius: 36,
    particleScale: 0.36,
    envInterval: 3,
  },
};

interface Chunk {
  season: string;
  distant: boolean;
  key: number;
  group: THREE.Group;
  uniqueGeos: THREE.BufferGeometry[];
  instanced: THREE.InstancedMesh[];
}

/* ------------------------------------------------------------------ */
/*  createWorld                                                        */
/* ------------------------------------------------------------------ */

export function createWorld(scene: THREE.Scene, renderer: THREE.WebGLRenderer, options?: WorldOptions): World {
  const seed = ((options?.seed ?? 20260417) | 0) >>> 0;
  let quality: QualityLevel = options?.quality ?? 'high';
  if (!QUALITY_PROFILES[quality]) quality = 'high';

  /* ---------------- renderer environment state ---------------- */
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.0;
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFShadowMap;

  /* ---------------- core objects ---------------- */
  const road = new RoadPath(seed);
  const sampler = new TerrainSampler(road, seed);

  const group = new THREE.Group();
  group.name = 'world';
  scene.add(group);

  const maxAniso = renderer.capabilities.getMaxAnisotropy();
  const textures: WorldTextures = buildTextures(maxAniso, seed);
  const propGeos: PropGeometries = buildPropGeometries(seed);

  /* ---------------- materials ---------------- */
  const terrainMat = new THREE.MeshStandardMaterial({
    vertexColors: true,
    roughness: 0.96,
    metalness: 0.0,
    envMapIntensity: 0.32,
    dithering: true,
  });
  const roadMat = new THREE.MeshStandardMaterial({
    vertexColors: true,
    roughness: 0.82,
    metalness: 0.04,
    envMapIntensity: 0.45,
    dithering: true,
  });
  const carInverse = new THREE.Matrix4();
  let carRoot: THREE.Object3D | undefined;
  function surface(name:string,repeat:number){
    const tex=new THREE.TextureLoader().load('./scenery/'+name+'.jpg');
    tex.wrapS=tex.wrapT=THREE.RepeatWrapping;
    tex.repeat.setScalar(repeat);
    tex.anisotropy=Math.min(8,maxAniso);
    textures.all.push(tex);
    return tex;
  }
  const aggregate=surface('asphalt_02',1.4);
  roadMat.map=aggregate;
  roadMat.color.setRGB(2.05,2.1,2.18);
  roadMat.bumpMap=aggregate;
  roadMat.bumpScale=.021;
  roadMat.roughness=.69;
  terrainMat.map=surface('rocky_terrain_02',1.13);
  terrainMat.color.setRGB(1.85,1.86,2.1);
  terrainMat.onBeforeCompile=shader=>{
    shader.fragmentShader=shader.fragmentShader.replace('#include <map_fragment>',
      'diffuseColor.rgb *= vec3(dot(texture2D(map,vMapUv).rgb,vec3(.33)));');
  };
  const plinthMat=new THREE.MeshStandardMaterial({map:aggregate,bumpMap:aggregate,bumpScale:.025,color:0x606372,roughness:.68});
  const plinth=new THREE.Mesh(new THREE.CircleGeometry(23,128).rotateX(-Math.PI/2),plinthMat);
  const uv=plinth.geometry.getAttribute('uv');
  for(let i=0;i<uv.count;i++)uv.setXY(i,uv.getX(i)*5,uv.getY(i)*5);
  plinth.receiveShadow=true;
  group.add(plinth);
  // Low parapet at the edge of the mountain turnout.
  const parapet=new THREE.Mesh(new THREE.CylinderGeometry(19,19,.52,128,1,true),new THREE.MeshStandardMaterial({
    color:0x545668,roughness:.83,side:THREE.DoubleSide,
  }));
  parapet.position.y=.24;
  const cap=new THREE.Mesh(new THREE.TorusGeometry(19,.046,8,160).rotateX(Math.PI/2),
    new THREE.MeshStandardMaterial({color:0x909094,roughness:.35,metalness:.69}));
  cap.position.y=.52;
  const inlay=new THREE.Mesh(new THREE.TorusGeometry(18.94,.017,6,160).rotateX(Math.PI/2),
    new THREE.MeshBasicMaterial({color:0xffd5ae}));
  inlay.position.y=.18;
  plinth.add(parapet,cap,inlay);
  roadFinish(plinthMat,carInverse,.39);
  roadFinish(roadMat,carInverse,.15);
  const markingMat = new THREE.MeshStandardMaterial({
    vertexColors: true,
    roughness: 0.68,
    metalness: 0.0,
    envMapIntensity: 0.2,
    polygonOffset: true,
    polygonOffsetFactor: -2,
    polygonOffsetUnits: -4,
  });
  const guardMat = new THREE.MeshStandardMaterial({
    vertexColors: true,
    roughness: 0.42,
    metalness: 0.55,
    side: THREE.DoubleSide,
    envMapIntensity: 0.9,
  });
  const waterMat = new THREE.MeshStandardMaterial({
    color: 0x1b8ab4,
    map: textures.water,
    roughness: 0.12,
    metalness: 0.08,
    transparent: true,
    opacity: 0.94,
    depthWrite: false,
    envMapIntensity: 0.8,
  });
  const leaves=canopyTexture(), meadow=canopyTexture(true);
  textures.all.push(leaves,meadow);
  const propMats: PropMaterials = {
    leaves: new THREE.MeshStandardMaterial({
      vertexColors:true,map:leaves,alphaTest:.39,side:THREE.DoubleSide,roughness:.91,envMapIntensity:.41,
    }),
    solid: new THREE.MeshStandardMaterial({
      vertexColors: true,
      roughness: 0.86,
      metalness: 0.0,
      envMapIntensity: 0.36,
    }),
    tuft: new THREE.MeshStandardMaterial({
      map:meadow,alphaTest:.27,
      vertexColors: true,
      roughness: 0.92,
      metalness: 0.0,
      side: THREE.DoubleSide,
      envMapIntensity: 0.28,
    }),
  };
  // Give thin foliage the same diffuse transmission on both sides.
  for(const mat of [propMats.leaves,propMats.tuft]){
    mat.onBeforeCompile=shader=>{
      shader.fragmentShader=shader.fragmentShader.replace('#include <normal_fragment_begin>',
        '#include <normal_fragment_begin>\n normal *= faceDirection;');
    };
  }
  const balloonMat = new THREE.MeshStandardMaterial({
    vertexColors: true,
    roughness: 0.72,
    metalness: 0.0,
    envMapIntensity: 0.4,
  });
  const archMat = new THREE.MeshStandardMaterial({
    vertexColors: true,
    roughness: 0.42,
    metalness: 0.35,
    envMapIntensity: 0.85,
  });
  const bannerMats: THREE.MeshBasicMaterial[] = textures.banners.map(
    (tex) =>
      new THREE.MeshBasicMaterial({
        map: tex,
        side: THREE.FrontSide,
        toneMapped: true,
        fog: true,
      }),
  );

  const uniqueMaterials: THREE.Material[] = [
    plinthMat, terrainMat,
    roadMat,
    markingMat,
    guardMat,
    waterMat,
    propMats.solid, propMats.leaves,
    propMats.tuft,
    balloonMat,
    archMat,
    ...bannerMats,
  ];
  /**
   * Ground/prop materials sample our PMREM map explicitly so their own
   * envMapIntensity applies (three r187 otherwise forces scene.environmentIntensity
   * for every material that relies on scene.environment). The car keeps using
   * scene.environment at full strength for glossy paint reflections.
   */
  const envMaterials: THREE.MeshStandardMaterial[] = [
    terrainMat,
    roadMat,
    markingMat,
    guardMat,
    waterMat,
    propMats.solid, propMats.leaves,
    propMats.tuft,
    balloonMat,
    archMat,
  ];

  /* ---------------- lights ---------------- */
  const hemi = new THREE.HemisphereLight(0xffffff, 0x888888, 0.9);
  hemi.name = 'world-hemi';
  group.add(hemi);

  const ambient = new THREE.AmbientLight(0xffffff, 0.15);
  ambient.name = 'world-ambient';
  group.add(ambient);

  const sun = new THREE.DirectionalLight(0xffffff, 2.6);
  sun.name = 'world-sun';
  sun.castShadow = true;
  sun.shadow.mapSize.set(QUALITY_PROFILES[quality].shadowMapSize, QUALITY_PROFILES[quality].shadowMapSize);
  sun.shadow.camera.near = 10;
  sun.shadow.camera.far = 340;
  sun.shadow.bias = -0.0004;
  sun.shadow.normalBias = 0.06;
  group.add(sun);
  group.add(sun.target);

  /* ---------------- sky, backdrop, fog, environment ---------------- */
  const sky: SkyHandle = createSky();
  group.add(sky.mesh);

  const envBuilder: EnvHandle = createEnvBuilder(renderer);
  let showroomReady = false;
  const studioReflection = new HDRLoader().load('./scenery/modern_buildings_2_1k.hdr', texture => {
    texture.mapping = THREE.EquirectangularReflectionMapping;
    showroomReady = true;
  });
  let envRT: THREE.WebGLRenderTarget | null = null;

  const fog = new THREE.FogExp2(0xf8dee8, 0.0028);
  scene.fog = fog;

  /* ---------------- weather ---------------- */
  const weather: WeatherHandle = createWeather(textures, seed);
  group.add(weather.group);

  /* ---------------- runtime look ---------------- */
  const look: LookRuntime = createLookRuntime();
  const blendOut: RoadBlend = { a: 0, b: 0, t: 0, zone: 0, cycle: 0, local: 0 };
  const sizeTmp = new THREE.Vector2();

  /* ---------------- chunk streaming ---------------- */
  const chunks = new Map<number, Chunk>();
  let lastFocusS = 0;
  let time = 0;
  let disposed = false;
  let envTimer = 0;
  let lastEnvA = -1;
  let lastEnvB = -1;
  let lastEnvT = -1;

  const applyShadowQuality = (): void => {
    const prof = QUALITY_PROFILES[quality];
    const size = prof.shadowMapSize;
    const rad = prof.shadowRadius;
    const cam = sun.shadow.camera;
    if (cam.right !== rad || cam.top !== rad) {
      cam.left = -rad;
      cam.right = rad;
      cam.top = rad;
      cam.bottom = -rad;
      cam.updateProjectionMatrix();
    }
    if (sun.shadow.mapSize.x !== size) {
      sun.shadow.mapSize.set(size, size);
      if (sun.shadow.map) {
        sun.shadow.map.dispose();
        sun.shadow.map = null;
      }
    }
    sun.shadow.needsUpdate = true;
  };

  const buildChunk = (key: number, distant: boolean): Chunk => {
    const prof = QUALITY_PROFILES[quality];
    const s0 = key * CHUNK_LEN;
    const s1 = s0 + CHUNK_LEN;
    const chunkGroup = new THREE.Group();
    chunkGroup.name = 'chunk-' + key;
    const uniqueGeos: THREE.BufferGeometry[] = [];
    const instanced: THREE.InstancedMesh[] = [];

    // biome coverage of this chunk (sampled across the span, handles chunks that straddle a boundary)
    let fracPlains = 0;
    let fracMountain = 0;
    let fracDesert = 0;
    const probes = 10;
    for (let i = 0; i < probes; i++) {
      const bl = blendAt(s0 + ((i + 0.5) * CHUNK_LEN) / probes);
      const biome = ZONE_DEFS[bl.t < 0.5 ? bl.a : bl.b].biome;
      if (biome === 'plains') fracPlains += 1 / probes;
      else if (biome === 'mountain') fracMountain += 1 / probes;
      else fracDesert += 1 / probes;
    }

    /* terrain */
    const terrainGeo = buildTerrainGeometry(sampler, s0, s1, distant ? 25 : prof.terrainDs, prof.lateral);
    uniqueGeos.push(terrainGeo);
    const terrainMesh = new THREE.Mesh(terrainGeo, terrainMat);
    terrainMesh.name = 'terrain';
    terrainMesh.receiveShadow = true;
    terrainMesh.matrixAutoUpdate = false;
    chunkGroup.add(terrainMesh);

    /* road + markings + guardrails */
    const withGuardrail = !distant && fracMountain + fracDesert >= 0.5;
    const roadData = buildRoadChunk(sampler, s0, s1, withGuardrail);
    uniqueGeos.push(roadData.road, roadData.markings);
    const roadMesh = new THREE.Mesh(roadData.road, roadMat);
    roadMesh.name = 'road';
    roadMesh.receiveShadow = true;
    roadMesh.matrixAutoUpdate = false;
    chunkGroup.add(roadMesh);

    const markMesh = new THREE.Mesh(roadData.markings, markingMat);
    markMesh.receiveShadow=true;
    markMesh.name = 'markings';
    markMesh.matrixAutoUpdate = false;
    chunkGroup.add(markMesh);

    if (roadData.guardrail) {
      uniqueGeos.push(roadData.guardrail);
      const guardMesh = new THREE.Mesh(roadData.guardrail, guardMat);
      guardMesh.castShadow=true;
      guardMesh.receiveShadow=true;
      guardMesh.name = 'guardrail';
      guardMesh.matrixAutoUpdate = false;
      chunkGroup.add(guardMesh);
    }

    /* lake water (zone 2) */
    const waterGeo = buildWaterGeometry(sampler, s0, s1);
    if (waterGeo) {
      uniqueGeos.push(waterGeo);
      const waterMesh = new THREE.Mesh(waterGeo, waterMat);
      waterMesh.name = 'water';
      waterMesh.matrixAutoUpdate = false;
      waterMesh.renderOrder = 2;
      chunkGroup.add(waterMesh);
    }

    const chunk = { key, group:chunkGroup, uniqueGeos, instanced, season:road.season, distant };
    if (distant) return chunk;
    /* props (instanced) */
    const propMeshes = buildChunkProps(sampler, s0, s1, key, prof.density, propGeos, propMats);
    for (const m of propMeshes) {
      instanced.push(m);
      chunkGroup.add(m);
    }

    /* zone gateway arches + start gate */
    const archEvents: Array<{ s: number; zone: number }> = [];
    if (s0 <= START_GATE_S && START_GATE_S < s1) archEvents.push({ s: START_GATE_S, zone: 0 });
    const firstBoundary = Math.max(1, Math.ceil(s0 / 1000));
    for (let k = firstBoundary; k * 1000 < s1; k++) {
      archEvents.push({ s: k * 1000, zone: k % 9 });
    }
    for (const ev of archEvents) {
      const ad = buildArchGeometry(sampler, ev.s, ev.zone);
      uniqueGeos.push(ad.posts, ad.banner);
      const postMesh = new THREE.Mesh(ad.posts, archMat);
      postMesh.name = 'gateway';
      postMesh.matrixAutoUpdate = false;
      chunkGroup.add(postMesh);
      const bannerMesh = new THREE.Mesh(ad.banner, bannerMats[ev.zone]);
      bannerMesh.name = 'gateway-banner';
      bannerMesh.matrixAutoUpdate = false;
      chunkGroup.add(bannerMesh);
    }

    /* hot-air balloons drifting over desert zones */
    if (fracDesert > 0.3) {
      const rnd = mulberry32(hashInts(key, seed, 7100));
      const roll = rnd();
      const count = roll < 0.38 ? 2 : roll < 0.78 ? 1 : 0;
      for (let i = 0; i < count; i++) {
        const bs = s0 + 8 + rnd() * (s1 - s0 - 16);
        const lat = (rnd() * 2 - 1) * 175;
        const smp = road.sample(bs);
        const terrainY = sampler.absHeight(bs, lat);
        const scale = 4.0 + rnd() * 2.4;
        const baseY = Math.max(smp.y + 42, terrainY + 11 * scale + 6);
        const balloon = new THREE.Mesh(propGeos.balloon, balloonMat);
        balloon.name = 'balloon';
        balloon.position.set(smp.x + smp.rx * lat, baseY + 14 + rnd() * 26, smp.z + smp.rz * lat);
        balloon.rotation.y = rnd() * TAU;
        balloon.scale.setScalar(scale);
        balloon.updateMatrix();
        balloon.matrixAutoUpdate = false;
        chunkGroup.add(balloon);
      }
    }

    return chunk;
  };

  const removeChunk = (chunk: Chunk): void => {
    group.remove(chunk.group);
    chunk.group.clear();
    for (const g of chunk.uniqueGeos) g.dispose();
    for (const m of chunk.instanced) m.dispose();
    chunk.uniqueGeos.length = 0;
    chunk.instanced.length = 0;
  };

  let speed = 0;
  const streamChunks = (focusS: number): void => {
    const prof = QUALITY_PROFILES[quality];
    const keyMin = Math.max(0, Math.floor((focusS - prof.behind) / CHUNK_LEN));
    const keyMax = Math.floor((focusS + prof.ahead + 600 + Math.min(speed,125) * 4) / CHUNK_LEN);
    for (const [key, chunk] of chunks) {
      if (key < keyMin || key > keyMax) {
        removeChunk(chunk);
        chunks.delete(key);
      }
    }
    let recolor: Chunk | undefined;
    const currentKey = Math.floor(focusS / CHUNK_LEN);
    for (let key = keyMin; key <= keyMax; key++) {
      const distant = key * CHUNK_LEN > focusS + prof.ahead;
      const old = chunks.get(key);
      if (!old || old.distant !== distant) {
        if (old) removeChunk(old);
        const chunk = buildChunk(key,distant);
        chunks.set(key, chunk);
        group.add(chunk.group);
      } else if (old.season !== road.season && (!recolor || Math.abs(key - currentKey) < Math.abs(recolor.key - currentKey))) {
        recolor = old;
      }
    }
    // Refresh the nearest seasonal foliage first while keeping the entire horizon visible.
    if (recolor) {
      const replacement = buildChunk(recolor.key, recolor.distant);
      removeChunk(recolor);
      chunks.set(replacement.key, replacement);
      group.add(replacement.group);
    }
  };

  const update = (dtRaw: number, focusS: number, camera: THREE.PerspectiveCamera): void => {
    if (disposed) return;
    const dt = Math.min(0.25, Math.max(0, dtRaw));
    time += dt;
    speed = Number(camera.userData.speed) || 0;
    lastFocusS = focusS;
    const prof = QUALITY_PROFILES[quality];

    /* 1. stream chunks */
    streamChunks(focusS);

    /* 2. blended palette */
    computeBlend(focusS, blendOut);
    const paletteA = road.palette(blendOut.a), paletteB = road.palette(blendOut.b);
    blendLook(paletteA, paletteB, blendOut.t, look);

    /* 3. sky + backdrop follow the camera */
    const cameraFar = Number.isFinite(camera.far) && camera.far > 100 ? camera.far : 2500;
    const skyRadius = Math.min(4500, Math.max(250, cameraFar * 0.82));

    sky.mesh.position.copy(camera.position);
    sky.mesh.scale.setScalar(skyRadius);
    const su = sky.uniforms;
    su.uTop.value.copy(look.skyTop);
    su.uHorizon.value.copy(look.fogColor);
    su.uGround.value.copy(look.skyGround);
    su.uSunColor.value.copy(look.sunColor);
    su.uSunDir.value.copy(look.sunDir);
    su.uCloudColor.value.copy(look.cloudColor);
    su.uCloudShade.value.copy(look.cloudShade);
    su.uCloudAmount.value = look.cloudAmount;
    su.uTime.value = time;

    /* 4. fog + exposure + lights */
    fog.color.copy(look.fogColor);
    fog.density = look.fogDensity * 0.82;
    renderer.toneMappingExposure = look.exposure;

    const focusSmp = road.sample(focusS);
    const fx = focusSmp.x + focusSmp.tx * 14;
    const fy = focusSmp.y + 0.5;
    const fz = focusSmp.z + focusSmp.tz * 14;
    sun.target.position.set(fx, fy, fz);
    sun.position.set(fx + look.sunDir.x * 150, fy + look.sunDir.y * 150, fz + look.sunDir.z * 150);
    sun.color.copy(look.sunColor);
    sun.intensity = look.sunIntensity;
    hemi.color.copy(look.hemiSky);
    hemi.groundColor.copy(look.hemiGround);
    hemi.intensity = look.hemiIntensity;
    ambient.color.copy(look.ambientColor);
    ambient.intensity = look.ambientIntensity;

    /* 5. procedural environment map (throttled) */
    envTimer -= dt;
    const envChanged = lastEnvA !== blendOut.a || lastEnvB !== blendOut.b || Math.abs(lastEnvT - blendOut.t) > 0.02;
    if (envRT === null || (envChanged && envTimer <= 0)) {
      const newRT = envBuilder.build(look);
      const oldRT = envRT;
      envRT = newRT;
      scene.environment = newRT.texture;
      for (let i = 0; i < envMaterials.length; i++) envMaterials[i].envMap = newRT.texture;
      if (oldRT) oldRT.dispose();
      lastEnvA = blendOut.a;
      lastEnvB = blendOut.b;
      lastEnvT = blendOut.t;
      envTimer = prof.envInterval;
    }

    const garage=!!camera.userData.showcase;
    carRoot ??= scene.getObjectByName('hero-car-root');
    if (carRoot) {
      // During garage slides, keep contact shading under the car nearest the display position.
      const visibleCar = carRoot.children.reduce<THREE.Object3D | undefined>((nearest, car) =>
        !nearest || car.position.lengthSq() < nearest.position.lengthSq() ? car : nearest, undefined);
      carInverse.copy((visibleCar ?? carRoot).matrixWorld).invert();
    }
    const weight=(fn:(i:number)=>boolean)=>Number(fn(blendOut.a))*(1-blendOut.t)+Number(fn(blendOut.b))*blendOut.t;
    sky.weights.set(weight(i=>i===5||i===8) * (road.season === 'spring' ? 0.68 : 1),Number(road.season === 'autumn')*.84,Number(garage));
    scene.environment = garage && showroomReady ? studioReflection : sky.reflections.image ? sky.reflections : envRT?.texture ?? null;
    scene.environmentRotation.y = garage ? .82 : 0;
    scene.environmentIntensity=garage ? .82 : .84;
    plinth.visible=garage;
    for(const c of chunks.values()) c.group.visible=!garage;
    if(garage){
      plinth.position.set(focusSmp.x,focusSmp.y,focusSmp.z);
      sun.target.position.copy(plinth.position);
      sun.position.set(fx+62,fy+93,fz-104);
      sun.color.setHex(0xffe6ce);
      sun.intensity=1.68;
      hemi.color.setHex(0xd2deff);
      hemi.groundColor.setHex(0x57484b);
      hemi.intensity=.72;
      renderer.toneMappingExposure=.94;
    }

    /* 6. water ripple scroll + weather particles */
    textures.water.offset.x = (time * 0.012) % 1;
    textures.water.offset.y = (time * 0.017) % 1;

    const activeWeather: WeatherKind = weatherAt(paletteA, paletteB, blendOut.t);
    renderer.getDrawingBufferSize(sizeTmp);
    const fovRad = (camera.fov * Math.PI) / 180;
    const pixelScale = sizeTmp.y / (2 * Math.tan(fovRad * 0.5));
    weather.group.visible=!garage;
    weather.update(dt, time, camera, activeWeather, pixelScale, look.particleA, look.particleB);
  };

  const setQuality = (q: QualityLevel): void => {
    if (disposed) return;
    if (!QUALITY_PROFILES[q] || q === quality) return;
    quality = q;
    applyShadowQuality();
    weather.setDensity(QUALITY_PROFILES[quality].particleScale);
    if (chunks.size > 0) {
      for (const chunk of chunks.values()) removeChunk(chunk);
      chunks.clear();
      streamChunks(lastFocusS);
    }
  };

  const dispose = (): void => {
    if (disposed) return;
    disposed = true;
    for (const chunk of chunks.values()) removeChunk(chunk);
    chunks.clear();

    plinth.geometry.dispose();
    for(const edge of [parapet,cap,inlay]) {edge.geometry.dispose();edge.material.dispose();}
    weather.dispose();
    sky.dispose();
    studioReflection.dispose();
    envBuilder.dispose();
    if (envRT) envRT.dispose();
    envRT = null;
    scene.environment = null;
    if (scene.fog === fog) scene.fog = null;

    for (const g of Object.values(propGeos)) g.dispose();
    for (const m of uniqueMaterials) m.dispose();
    for (const t of textures.all) t.dispose();

    if (sun.shadow.map) {
      sun.shadow.map.dispose();
      sun.shadow.map = null;
    }
    sun.dispose();
    hemi.dispose();
    ambient.dispose();

    group.removeFromParent();
    group.clear();
  };

  applyShadowQuality();

  return {
    group,
    road: road as Road,
    get zones(){ return road.zones; },
    groundHeight(s,lateral) {
      const sample = road.sample(s);
      const beyondAsphalt = Math.abs(lateral) - sample.halfWidth;
      if (beyondAsphalt <= 0) return sample.y;
      const blend = THREE.MathUtils.smoothstep(beyondAsphalt,0,1.4);
      return sample.y + sampler.relHeight(s,lateral)*blend;
    },
    changeSeason(direction) {
      road.season = SEASONS[(SEASONS.indexOf(road.season) + direction + SEASONS.length) % SEASONS.length];
      lastEnvA = -1;
      envTimer = 0;
      return road.season;
    },
    update,
    setQuality,
    getQuality: () => quality,
    dispose,
  };
}

/** Re-exported for convenience / typing in callers that only import world.ts. */
export type { EnvironmentInfo, RoadSample };
