import * as THREE from 'three';
import { ZONE_DEFS, hashInts, mulberry32 } from './world-road';

/* ------------------------------------------------------------------ */
/*  Deterministic noise                                                */
/* ------------------------------------------------------------------ */

export function hash2(x: number, y: number, seed: number): number {
  return hashInts(x, y, seed) / 4294967296;
}

/** Smooth 2D value noise in [0, 1]. */
export function vnoise(x: number, y: number, seed: number): number {
  const ix = Math.floor(x);
  const iy = Math.floor(y);
  const fx = x - ix;
  const fy = y - iy;
  const ux = fx * fx * (3 - 2 * fx);
  const uy = fy * fy * (3 - 2 * fy);
  const a = hash2(ix, iy, seed);
  const b = hash2(ix + 1, iy, seed);
  const c = hash2(ix, iy + 1, seed);
  const d = hash2(ix + 1, iy + 1, seed);
  return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
}

/** Fractal value noise in [0, 1]. */
export function fbm(x: number, y: number, seed: number, octaves: number): number {
  let amp = 0.5;
  let sum = 0;
  let norm = 0;
  let fx = x;
  let fy = y;
  let s = seed;
  for (let i = 0; i < octaves; i++) {
    sum += amp * vnoise(fx, fy, s);
    norm += amp;
    fx = fx * 2.03 + 17.1;
    fy = fy * 2.03 + 9.7;
    s += 131;
    amp *= 0.5;
  }
  return sum / norm;
}

/* ------------------------------------------------------------------ */
/*  Geometry accumulator                                               */
/* ------------------------------------------------------------------ */

export type ShadeFn = (lx: number, ly: number, lz: number, base: THREE.Color, out: THREE.Color) => void;

const _v = new THREE.Vector3();
const _n = new THREE.Vector3();
const _nm = new THREE.Matrix3();
const _mat = new THREE.Matrix4();
const _quat = new THREE.Quaternion();
const _euler = new THREE.Euler();
const _scale = new THREE.Vector3();
const _baseCol = new THREE.Color();
const _tmpCol = new THREE.Color();

export function trs(
  x: number,
  y: number,
  z: number,
  rx = 0,
  ry = 0,
  rz = 0,
  sx = 1,
  sy = sx,
  sz = sx,
): THREE.Matrix4 {
  _euler.set(rx, ry, rz);
  _quat.setFromEuler(_euler);
  _scale.set(sx, sy, sz);
  _v.set(x, y, z);
  return new THREE.Matrix4().compose(_v, _quat, _scale);
}

/** Accumulates transformed primitives into one indexed, vertex-coloured geometry. */
export class GeoBuilder {
  readonly pos: number[] = [];
  readonly nor: number[] = [];
  readonly col: number[] = [];
  readonly uv: number[] = [];
  readonly idx: number[] = [];

  addGeometry(
    geo: THREE.BufferGeometry,
    matrix: THREE.Matrix4,
    color: THREE.Color | number,
    shade?: ShadeFn,
  ): void {
    const pos = geo.getAttribute('position') as THREE.BufferAttribute;
    const nor = geo.getAttribute('normal') as THREE.BufferAttribute | undefined;
    const uv = geo.getAttribute('uv') as THREE.BufferAttribute | undefined;
    const index = geo.getIndex();
    if (color instanceof THREE.Color) _baseCol.copy(color);
    else _baseCol.set(color);
    _nm.getNormalMatrix(matrix);
    const base = this.pos.length / 3;
    const count = index ? index.count : pos.count;
    for (let k = 0; k < count; k++) {
      const vi = index ? index.getX(k) : k;
      const lx = pos.getX(vi);
      const ly = pos.getY(vi);
      const lz = pos.getZ(vi);
      _v.set(lx, ly, lz).applyMatrix4(matrix);
      this.pos.push(_v.x, _v.y, _v.z);
      if (nor) {
        _n.set(nor.getX(vi), nor.getY(vi), nor.getZ(vi)).applyMatrix3(_nm).normalize();
        this.nor.push(_n.x, _n.y, _n.z);
      } else {
        this.nor.push(0, 1, 0);
      }
      if (shade) {
        shade(lx, ly, lz, _baseCol, _tmpCol);
        this.col.push(_tmpCol.r, _tmpCol.g, _tmpCol.b);
      } else {
        this.col.push(_baseCol.r, _baseCol.g, _baseCol.b);
      }
      if (uv) this.uv.push(uv.getX(vi), uv.getY(vi));
      else this.uv.push(0, 0);
      this.idx.push(base + k);
    }
  }

  addTriangle(
    ax: number,
    ay: number,
    az: number,
    bx: number,
    by: number,
    bz: number,
    cx: number,
    cy: number,
    cz: number,
    nx: number,
    ny: number,
    nz: number,
    r0: number,
    g0: number,
    b0: number,
    r1: number,
    g1: number,
    b1: number,
    r2: number,
    g2: number,
    b2: number,
  ): void {
    const base = this.pos.length / 3;
    this.pos.push(ax, ay, az, bx, by, bz, cx, cy, cz);
    this.nor.push(nx, ny, nz, nx, ny, nz, nx, ny, nz);
    this.col.push(r0, g0, b0, r1, g1, b1, r2, g2, b2);
    this.uv.push(0, 0, 0, 0, 0, 0);
    this.idx.push(base, base + 1, base + 2);
  }

  /** Adds a quad (p0→p1→p2→p3). Pass `doubleSided` friendly materials when winding is not guaranteed. */
  addQuad(
    p0: number[],
    p1: number[],
    p2: number[],
    p3: number[],
    nx: number,
    ny: number,
    nz: number,
    c0: THREE.Color,
    c1: THREE.Color,
    c2: THREE.Color,
    c3: THREE.Color,
  ): void {
    const base = this.pos.length / 3;
    this.pos.push(p0[0], p0[1], p0[2], p1[0], p1[1], p1[2], p2[0], p2[1], p2[2], p3[0], p3[1], p3[2]);
    this.nor.push(nx, ny, nz, nx, ny, nz, nx, ny, nz, nx, ny, nz);
    this.col.push(c0.r, c0.g, c0.b, c1.r, c1.g, c1.b, c2.r, c2.g, c2.b, c3.r, c3.g, c3.b);
    this.uv.push(0, 0, 0, 0, 0, 0, 0, 0);
    this.idx.push(base, base + 1, base + 2, base, base + 2, base + 3);
  }

  build(): THREE.BufferGeometry {
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute(this.pos, 3));
    g.setAttribute('normal', new THREE.Float32BufferAttribute(this.nor, 3));
    g.setAttribute('color', new THREE.Float32BufferAttribute(this.col, 3));
    g.setAttribute('uv', new THREE.Float32BufferAttribute(this.uv, 2));
    g.setIndex(this.idx);
    g.computeBoundingSphere();
    g.computeBoundingBox();
    return g;
  }
}

/* ------------------------------------------------------------------ */
/*  Shared prop geometries                                             */
/* ------------------------------------------------------------------ */

export interface PropGeometries {
  tree: THREE.BufferGeometry;
  conifer: THREE.BufferGeometry;
  cactus: THREE.BufferGeometry;
  rock: THREE.BufferGeometry;
  bush: THREE.BufferGeometry;
  tuft: THREE.BufferGeometry;
  balloon: THREE.BufferGeometry;
}

const WHITE = new THREE.Color(1, 1, 1);

// Each bough carries layered sprays of leaves. The same alpha-tested
// texture is used in the sun depth pass, so gaps cast broken shadows.
export function canopyTexture(grass=false) {
  const {canvas,ctx}=makeCanvas(512,512);
  const rnd=mulberry32(grass?789:450);
  const tint=(n:number)=>'rgb('+[n,n,n].join(',')+')';
  if(grass){
    for(let i=0;i<250;i++){
      const x=40+rnd()*432,y=512-rnd()*52,h=(.27+.73*rnd())*415*Math.sin(x*Math.PI/512)**1.3;
      const tip=x+(rnd()-.5)*86;
      ctx.beginPath();
      ctx.moveTo(x-3,y);ctx.quadraticCurveTo(x-2,y-h*.55,tip,y-h);
      ctx.quadraticCurveTo(x+6,y-h*.55,x+3,y);
      ctx.fillStyle=tint(130+rnd()*124);ctx.fill();
      if(i%17===0){
        ctx.fillStyle='#fff';ctx.beginPath();ctx.arc(tip,y-h,5,0,Math.PI*2);ctx.fill();
      }
    }
  }else{
    for(let j=0;j<165;j++){
      const theta=j*2.4,r=Math.sqrt(rnd())*201;
      const x=254+Math.cos(theta)*r,y=256+Math.sin(theta)*r;
      const light=130+75*rnd()-y*.1;
      ctx.strokeStyle='#524d46';ctx.lineWidth=1.7;
      ctx.beginPath();ctx.moveTo(256,364);ctx.lineTo(x,y);ctx.stroke();
      for(let i=0;i<73;i++){
        const a=rnd()*Math.PI*2,d=rnd()*48;
        ctx.fillStyle=tint(light+81*rnd()-d*.5);
        ctx.beginPath();ctx.ellipse(x+d*Math.cos(a),y+d*Math.sin(a),3+rnd()*5,2+rnd()*3,a,0,Math.PI*2);ctx.fill();
      }
    }
    ctx.fillStyle='#fff';ctx.fillRect(0,0,12,12);
  }
  return finishTexture(new THREE.CanvasTexture(canvas),2,false);
}

function buildTree(pine=false, shrub=false): THREE.BufferGeometry {
  const gb=new GeoBuilder(),rnd=mulberry32(pine?121:680);
  const trunk=new THREE.CylinderGeometry(.044,pine?.205:.258,pine?9:5.6,9);
  trunk.getAttribute('uv').array.forEach((_,i,a)=>a[i]=i%2?.991:.009);
  if(!shrub)gb.addGeometry(trunk,trs(0,pine?4.5:2.8,0),new THREE.Color(.18,.12,.09));
  trunk.dispose();
  const leaves=new THREE.PlaneGeometry(1,1);
  const count=pine?48:shrub?9:32;
  for(let i=0;i<count;i++){
    const k=i/count,a=i*2.4,dx=Math.cos(a),dz=Math.sin(a);
    const spread=pine?1.83*(1-k)+.16:shrub?.61*rnd():2.28*(1-.55*k)*(.52+rnd()*.57);
    const y=pine?1.44+k*8:shrub?.4+k*.35:3.26+k*4.2+rnd()*.78;
    const w=pine?.52+(1-k)*3.8:shrub?1.27:2.25+rnd()*1.42;
    const x=dx*spread,z=dz*spread;
    if(!pine&&!shrub&&i%3===0){
      const end=new THREE.Vector3(x,y,z),start=new THREE.Vector3(0,1.95+k*2.4,0);
      const m=new THREE.Matrix4().compose(start.clone().lerp(end,.5),new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0,1,0),end.clone().sub(start).normalize()),new THREE.Vector3(1,1,1));
      const branch=new THREE.CylinderGeometry(.032,.113,start.distanceTo(end),5);
      branch.getAttribute('uv').array.forEach((_,j,b)=>b[j]=j%2?.991:.009);
      gb.addGeometry(branch,m,new THREE.Color(.18,.15,.12));branch.dispose();
    }
    const light=(.38+.66*k)*(.66+rnd()*.45);
    gb.addGeometry(leaves,trs(x,y,z,(rnd()-.5)*1.45,-a+rnd(),rnd()*.9,w,w*(pine?.62:.86),1),new THREE.Color(light,light,light));
  }
  leaves.dispose();
  // Smooth the diffuse response across adjacent leaf sprays.
  for(let i=0;i<gb.pos.length;i+=3){
    if(gb.uv[i/3*2]===.009)continue;
    const n=new THREE.Vector3(gb.pos[i]*.31,1,gb.pos[i+2]*.31).normalize();
    n.toArray(gb.nor,i);
  }
  return gb.build();
}

function buildTuft(): THREE.BufferGeometry{
  const gb=new GeoBuilder(),plane=new THREE.PlaneGeometry(1.16,.48);
  for(let i=0;i<3;i++)gb.addGeometry(plane,trs(0,.17,0,.12,i*Math.PI/3,0),WHITE);
  for(let i=0;i<gb.nor.length;i+=3){gb.nor[i]=gb.nor[i+2]=0;gb.nor[i+1]=1;}
  plane.dispose();
  return gb.build();
}
function buildCactus(): THREE.BufferGeometry {
  const gb = new GeoBuilder();
  const shade: ShadeFn = (_lx, ly, _lz, base, out) => {
    out.copy(base).multiplyScalar(0.8 + 0.2 * Math.min(1, Math.max(0, ly / 2.4)));
  };
  const add = (geo: THREE.BufferGeometry, m: THREE.Matrix4) => gb.addGeometry(geo, m, WHITE, shade);
  add(new THREE.CylinderGeometry(0.21, 0.27, 2.35, 8), trs(0, 1.175, 0));
  add(new THREE.SphereGeometry(0.21, 8, 5), trs(0, 2.35, 0));
  // left arm
  const armL = new THREE.CylinderGeometry(0.14, 0.16, 0.92, 6);
  add(armL, trs(-0.55, 1.5, 0));
  add(new THREE.SphereGeometry(0.14, 6, 5), trs(-0.55, 1.96, 0));
  add(new THREE.CylinderGeometry(0.12, 0.12, 0.58, 6), trs(-0.31, 1.08, 0, 0, 0, Math.PI / 2));
  // right arm
  add(new THREE.CylinderGeometry(0.13, 0.15, 0.72, 6), trs(0.52, 1.72, 0));
  add(new THREE.SphereGeometry(0.13, 6, 5), trs(0.52, 2.08, 0));
  add(new THREE.CylinderGeometry(0.11, 0.11, 0.54, 6), trs(0.29, 1.4, 0, 0, 0, Math.PI / 2));
  return gb.build();
}

function buildRock(seed: number): THREE.BufferGeometry {
  const src = new THREE.IcosahedronGeometry(1, 3);
  const pos = src.getAttribute('position') as THREE.BufferAttribute;
  for (let i = 0; i < pos.count; i++) {
    const x = pos.getX(i);
    const y = pos.getY(i);
    const z = pos.getZ(i);
    const kx = Math.round(x * 37);
    const ky = Math.round(y * 37);
    const kz = Math.round(z * 37);
    const j = 0.78 + 0.42 * hash2(kx * 3 + kz, ky * 7 + kx, seed + 77);
    const j2 = 0.92 + 0.12 * hash2(kx, kz * 5 + ky, seed + 78);
    pos.setXYZ(i, x * j * j2, y * j * 0.72, z * j * 0.94);
  }
  src.computeVertexNormals();
  const gb = new GeoBuilder();
  gb.addGeometry(src, trs(0, 0.5, 0), WHITE, (_lx, ly, lz, base, out) => {
    const k = 0.82 + 0.18 * hash2(Math.round(lz * 41), Math.round(ly * 41 + _lx * 13), seed + 79);
    out.copy(base).multiplyScalar(k);
  });
  src.dispose();
  return gb.build();
}

function buildBalloon(): THREE.BufferGeometry {
  const gb = new GeoBuilder();
  const palette = [
    new THREE.Color(0.95, 0.28, 0.2),
    new THREE.Color(1.0, 0.78, 0.28),
    new THREE.Color(0.22, 0.58, 0.92),
    new THREE.Color(0.96, 0.95, 0.9),
    new THREE.Color(0.92, 0.42, 0.68),
    new THREE.Color(0.3, 0.76, 0.62),
  ];
  const sphere = new THREE.SphereGeometry(1, 14, 9);
  const stripe: ShadeFn = (lx, ly, lz, _base, out) => {
    const a = Math.atan2(lz, lx);
    const idx = Math.floor(((a / Math.PI + 1) * 0.5) * 6) % 6;
    out.copy(palette[idx]);
    // slight top-down shading
    const s = 0.82 + 0.18 * (ly * 0.5 + 0.5);
    out.multiplyScalar(s);
    if (ly < -0.82) out.copy(palette[3]).multiplyScalar(0.8);
  };
  gb.addGeometry(sphere, trs(0, 0, 0, 0, 0, 0, 1, 1.16, 1), WHITE, stripe);
  sphere.dispose();
  const basket = new THREE.Color(0.34, 0.22, 0.13);
  gb.addGeometry(new THREE.BoxGeometry(0.36, 0.26, 0.36), trs(0, -1.58, 0), basket);
  gb.addGeometry(new THREE.BoxGeometry(0.42, 0.05, 0.42), trs(0, -1.44, 0), new THREE.Color(0.5, 0.34, 0.2));
  return gb.build();
}

export function buildPropGeometries(seed: number): PropGeometries {
  return {
    tree: buildTree(),
    conifer: buildTree(true),
    cactus: buildCactus(),
    rock: buildRock(seed),
    bush: buildTree(false,true),
    tuft: buildTuft(),
    balloon: buildBalloon(),
  };
}

/* ------------------------------------------------------------------ */
/*  Canvas textures                                                    */
/* ------------------------------------------------------------------ */

export interface WorldTextures {
  water: THREE.CanvasTexture;
  petal: THREE.CanvasTexture;
  mote: THREE.CanvasTexture;
  leaf: THREE.CanvasTexture;
  dust: THREE.CanvasTexture;
  banners: THREE.CanvasTexture[];
  all: THREE.Texture[];
}

function makeCanvas(w: number, h: number): { canvas: HTMLCanvasElement; ctx: CanvasRenderingContext2D } {
  const canvas = document.createElement('canvas');
  canvas.width = w;
  canvas.height = h;
  const ctx = canvas.getContext('2d');
  if (!ctx) throw new Error('2D canvas context unavailable');
  return { canvas, ctx };
}

function finishTexture(tex: THREE.CanvasTexture, anisotropy: number, repeat: boolean): THREE.CanvasTexture {
  tex.colorSpace = THREE.SRGBColorSpace;
  if (repeat) {
    tex.wrapS = THREE.RepeatWrapping;
    tex.wrapT = THREE.RepeatWrapping;
  }
  tex.anisotropy = Math.max(1, anisotropy);
  tex.needsUpdate = true;
  return tex;
}

function makeWater(aniso: number): THREE.CanvasTexture {
  const size = 256;
  const { canvas, ctx } = makeCanvas(size, size);
  const img = ctx.createImageData(size, size);
  const data = img.data;
  const TAU = Math.PI * 2;
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const u = x / size;
      const v = y / size;
      const w1 = Math.sin((u * 3 + Math.sin(v * TAU * 2) * 0.16) * TAU * 2);
      const w2 = Math.sin((v * 4 - Math.sin(u * TAU * 2 + 1.1) * 0.14) * TAU * 2);
      const w3 = Math.sin((u * 5 + v * 3) * TAU + 1.3);
      let m = 0.82 + 0.11 * w1 + 0.07 * w2 + 0.04 * w3;
      m = m < 0.6 ? 0.6 : m > 1 ? 1 : m;
      const g = Math.round(m * 255);
      const o = (y * size + x) * 4;
      data[o] = g;
      data[o + 1] = g;
      data[o + 2] = g;
      data[o + 3] = 255;
    }
  }
  ctx.putImageData(img, 0, 0);
  return finishTexture(new THREE.CanvasTexture(canvas), aniso, true);
}

function makeSoftSprite(size: number, draw: (ctx: CanvasRenderingContext2D, s: number) => void): HTMLCanvasElement {
  const { canvas, ctx } = makeCanvas(size, size);
  ctx.clearRect(0, 0, size, size);
  draw(ctx, size);
  return canvas;
}

function makePetal(aniso: number): THREE.CanvasTexture {
  const canvas = makeSoftSprite(64, (ctx, s) => {
    ctx.save();
    ctx.translate(s * 0.5, s * 0.5);
    ctx.rotate(-0.55);
    const grad = ctx.createRadialGradient(0, 0, 1, 0, 0, s * 0.36);
    grad.addColorStop(0, 'rgba(255,255,255,1)');
    grad.addColorStop(0.55, 'rgba(255,255,255,0.88)');
    grad.addColorStop(1, 'rgba(255,255,255,0)');
    ctx.fillStyle = grad;
    ctx.beginPath();
    ctx.ellipse(0, 0, s * 0.34, s * 0.22, 0, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();
  });
  return finishTexture(new THREE.CanvasTexture(canvas), aniso, false);
}

function makeMote(aniso: number): THREE.CanvasTexture {
  const canvas = makeSoftSprite(64, (ctx, s) => {
    const grad = ctx.createRadialGradient(s / 2, s / 2, 0, s / 2, s / 2, s / 2);
    grad.addColorStop(0, 'rgba(255,255,255,1)');
    grad.addColorStop(0.25, 'rgba(255,255,255,0.75)');
    grad.addColorStop(0.6, 'rgba(255,255,255,0.18)');
    grad.addColorStop(1, 'rgba(255,255,255,0)');
    ctx.fillStyle = grad;
    ctx.fillRect(0, 0, s, s);
  });
  return finishTexture(new THREE.CanvasTexture(canvas), aniso, false);
}

function makeLeaf(aniso: number): THREE.CanvasTexture {
  const canvas = makeSoftSprite(64, (ctx, s) => {
    ctx.save();
    ctx.translate(s * 0.5, s * 0.48);
    ctx.fillStyle = 'rgba(255,255,255,0.96)';
    // three forward lobes + two side lobes
    const lobes: Array<[number, number, number, number, number]> = [
      [0, -s * 0.13, 0, s * 0.1, s * 0.24],
      [-0.62, -s * 0.08, -0.62, s * 0.09, s * 0.21],
      [0.62, -s * 0.08, 0.62, s * 0.09, s * 0.21],
      [-1.25, 0.02, -1.25, s * 0.07, s * 0.15],
      [1.25, 0.02, 1.25, s * 0.07, s * 0.15],
    ];
    for (const l of lobes) {
      ctx.save();
      ctx.translate(l[0] * s * 0.5, l[1] * s);
      ctx.rotate(l[2]);
      ctx.beginPath();
      ctx.ellipse(0, -s * 0.08, l[3], l[4], 0, 0, Math.PI * 2);
      ctx.fill();
      ctx.restore();
    }
    // stem
    ctx.strokeStyle = 'rgba(255,255,255,0.95)';
    ctx.lineWidth = s * 0.045;
    ctx.lineCap = 'round';
    ctx.beginPath();
    ctx.moveTo(0, s * 0.02);
    ctx.lineTo(0, s * 0.3);
    ctx.stroke();
    ctx.restore();
  });
  return finishTexture(new THREE.CanvasTexture(canvas), aniso, false);
}

function makeDust(aniso: number): THREE.CanvasTexture {
  const canvas = makeSoftSprite(64, (ctx, s) => {
    const grad = ctx.createRadialGradient(s / 2, s / 2, 0, s / 2, s / 2, s / 2);
    grad.addColorStop(0, 'rgba(255,255,255,0.62)');
    grad.addColorStop(0.45, 'rgba(255,255,255,0.32)');
    grad.addColorStop(1, 'rgba(255,255,255,0)');
    ctx.fillStyle = grad;
    ctx.fillRect(0, 0, s, s);
    // a couple of offset wisps to break the circle
    for (let k = 0; k < 3; k++) {
      const gx = s * (0.32 + 0.2 * k);
      const gy = s * (0.42 + 0.08 * ((k + 1) % 2));
      const g2 = ctx.createRadialGradient(gx, gy, 0, gx, gy, s * 0.26);
      g2.addColorStop(0, 'rgba(255,255,255,0.3)');
      g2.addColorStop(1, 'rgba(255,255,255,0)');
      ctx.fillStyle = g2;
      ctx.fillRect(0, 0, s, s);
    }
  });
  return finishTexture(new THREE.CanvasTexture(canvas), aniso, false);
}

function makeBanner(index: number, aniso: number): THREE.CanvasTexture {
  const W = 1024;
  const H = 192;
  const { canvas, ctx } = makeCanvas(W, H);
  const def = ZONE_DEFS[index];
  const accent = def.accent;

  const bg = ctx.createLinearGradient(0, 0, W, 0);
  bg.addColorStop(0, '#0a0e17');
  bg.addColorStop(0.5, '#151c2b');
  bg.addColorStop(1, '#0a0e17');
  ctx.fillStyle = bg;
  ctx.fillRect(0, 0, W, H);

  // accent frames
  ctx.fillStyle = accent;
  ctx.fillRect(0, 0, W, 8);
  ctx.fillRect(0, H - 8, W, 8);
  // left block
  ctx.fillStyle = accent;
  ctx.fillRect(0, 0, 12, H);
  ctx.globalAlpha = 0.16;
  ctx.fillRect(12, 0, 150, H);
  ctx.globalAlpha = 1;

  ctx.textBaseline = 'middle';
  ctx.textAlign = 'center';
  ctx.fillStyle = accent;
  ctx.font = '700 26px "Bahnschrift", "Segoe UI", Arial, sans-serif';
  ctx.fillText('ZONE', 86, 58);
  ctx.font = '800 86px "Bahnschrift", "Segoe UI", Arial, sans-serif';
  ctx.fillText(String(index + 1).padStart(2, '0'), 86, 122);

  // divider
  ctx.fillStyle = accent;
  ctx.fillRect(176, 34, 4, H - 68);

  ctx.textAlign = 'left';
  ctx.fillStyle = '#ffffff';
  ctx.font = '700 74px "Microsoft YaHei", "PingFang SC", "Noto Sans SC", "Segoe UI", sans-serif';
  ctx.fillText(def.name.split(' · ')[1], 210, 78);

  ctx.fillStyle = accent;
  ctx.font = '600 33px "Bahnschrift", "Segoe UI", Arial, sans-serif';
  ctx.fillText(def.nameEn.split(' ').slice(1).join(' '), 214, 146);

  const tex = finishTexture(new THREE.CanvasTexture(canvas), aniso, false);
  tex.generateMipmaps = true;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  return tex;
}

export function buildTextures(maxAnisotropy: number, seed: number): WorldTextures {
  const aniso = Math.min(8, Math.max(1, maxAnisotropy));
  const water = makeWater(aniso);
  const petal = makePetal(aniso);
  const mote = makeMote(aniso);
  const leaf = makeLeaf(aniso);
  const dust = makeDust(aniso);
  const banners: THREE.CanvasTexture[] = [];
  for (let i = 0; i < ZONE_DEFS.length; i++) banners.push(makeBanner(i, aniso));
  return {
    water,
    petal,
    mote,
    leaf,
    dust,
    banners,
    all: [water, petal, mote, leaf, dust, ...banners],
  };
}
