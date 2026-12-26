// High-resolution procedural vehicle textures for the ApexInfinite car material set.
// Writes 512x512 tileable PNGs consumed by Content/Python/build_car_materials.py.
// Refined micro-flake clearcoat normal removes coarse grain while preserving realistic sparkle.
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));

function crc32(buf) {
  let c, crc = 0xffffffff;
  for (let n = 0; n < buf.length; n++) {
    c = (crc ^ buf[n]) & 0xff;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    crc = (crc >>> 8) ^ c;
  }
  return (crc ^ 0xffffffff) >>> 0;
}
function chunk(type, data) {
  const len = Buffer.alloc(4); len.writeUInt32BE(data.length, 0);
  const body = Buffer.concat([Buffer.from(type, 'ascii'), data]);
  const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(body), 0);
  return Buffer.concat([len, body, crc]);
}
function writePng(name, w, h, rgba) {
  const raw = Buffer.alloc((w * 4 + 1) * h);
  for (let y = 0; y < h; y++) {
    raw[y * (w * 4 + 1)] = 0;
    rgba.copy(raw, y * (w * 4 + 1) + 1, y * w * 4, (y + 1) * w * 4);
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
  const png = Buffer.concat([
    Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
    chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0)),
  ]);
  fs.writeFileSync(path.join(here, name), png);
  console.log('wrote', name, w + 'x' + h);
}
const clamp = (v, a = 0, b = 1) => Math.max(a, Math.min(b, v));
const hash = (x, y) => {
  let h = Math.imul(x, 374761393) ^ Math.imul(y, 668265263);
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967295;
};

// High-detail 2x2 twill carbon fibre weave (512x512 tileable colour + crisp height-derived normal).
function carbonWeave() {
  const S = 512, color = Buffer.alloc(S * S * 4), normal = Buffer.alloc(S * S * 4);
  const height = new Float32Array(S * S);
  const cell = 16; // 32 fine carbon tow bundles across 512px tile
  for (let y = 0; y < S; y++) for (let x = 0; x < S; x++) {
    const cx = Math.floor(x / cell), cy = Math.floor(y / cell);
    const fx = (x % cell) / cell, fy = (y % cell) / cell;
    const warp = ((cx + cy) >> 1) % 2 === 0;
    const across = warp ? fx : fy;
    const along = warp ? fy : fx;
    const bundle = Math.sin(Math.PI * across);
    const strand = 0.5 + 0.5 * Math.cos(2 * Math.PI * (along * 6 + (warp ? 0 : 0.5)));
    const edgeGap = Math.min(1, Math.min(across, 1 - across) * 8.5);
    const h = clamp(0.14 + 0.66 * Math.pow(edgeGap, 0.5) * (0.74 + 0.26 * bundle) + 0.05 * strand);
    height[y * S + x] = h;
    const base = warp ? 54 : 30;
    const micro = (hash(x, y) - 0.5) * 6 + strand * 8;
    const v = clamp(base + micro + h * 30, 8, 138);
    const i = (y * S + x) * 4;
    color[i] = Math.round(v * 0.96);
    color[i + 1] = Math.round(v * 0.99);
    color[i + 2] = Math.round(v * 1.04);
    color[i + 3] = 255;
  }
  for (let y = 0; y < S; y++) for (let x = 0; x < S; x++) {
    const hL = height[y * S + ((x - 1 + S) % S)], hR = height[y * S + ((x + 1) % S)];
    const hU = height[((y - 1 + S) % S) * S + x], hD = height[((y + 1) % S) * S + x];
    const strength = 2.2;
    let nx = (hL - hR) * strength, ny = (hU - hD) * strength, nz = 1;
    const len = Math.hypot(nx, ny, nz); nx /= len; ny /= len; nz /= len;
    const i = (y * S + x) * 4;
    normal[i] = Math.round((nx * 0.5 + 0.5) * 255);
    normal[i + 1] = Math.round((ny * 0.5 + 0.5) * 255);
    normal[i + 2] = Math.round((nz * 0.5 + 0.5) * 255);
    normal[i + 3] = 255;
  }
  writePng('T_CarCarbon.png', S, S, color);
  writePng('T_CarCarbonN.png', S, S, normal);
}

// Showroom-grade ultra-fine automotive metallic micro-flake normal map (512x512).
// Subtle amplitude (0.048) eliminates blotchy orange-peel grain while preserving clearcoat depth.
function flakeNormal() {
  const S = 512, normal = Buffer.alloc(S * S * 4);
  const G = 256;
  const gx = new Float32Array(G * G), gy = new Float32Array(G * G);
  for (let y = 0; y < G; y++) for (let x = 0; x < G; x++) {
    const k = y * G + x;
    const a = hash(x * 3 + 11, y * 5 + 7) * Math.PI * 2;
    const r = Math.pow(hash(x * 7 + 3, y * 11 + 1), 2.0) * 0.048;
    gx[k] = Math.cos(a) * r;
    gy[k] = Math.sin(a) * r;
  }
  const sample = (arr, x, y) => arr[(((y % G) + G) % G) * G + (((x % G) + G) % G)];
  for (let y = 0; y < S; y++) for (let x = 0; x < S; x++) {
    const sx = x / 2, sy = y / 2, ix = Math.floor(sx), iy = Math.floor(sy);
    const tx = sx - ix, ty = sy - iy;
    const interp = (arr) => (sample(arr, ix, iy) * (1 - tx) + sample(arr, ix + 1, iy) * tx) * (1 - ty) +
      (sample(arr, ix, iy + 1) * (1 - tx) + sample(arr, ix + 1, iy + 1) * tx) * ty;
    let nx = interp(gx), ny = interp(gy), nz = 1;
    const len = Math.hypot(nx, ny, nz); nx /= len; ny /= len; nz /= len;
    const i = (y * S + x) * 4;
    normal[i] = Math.round((nx * 0.5 + 0.5) * 255);
    normal[i + 1] = Math.round((ny * 0.5 + 0.5) * 255);
    normal[i + 2] = Math.round((nz * 0.5 + 0.5) * 255);
    normal[i + 3] = 255;
  }
  writePng('T_CarFlakeN.png', S, S, normal);
}

carbonWeave();
flakeNormal();
