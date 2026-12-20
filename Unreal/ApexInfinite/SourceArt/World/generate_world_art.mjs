// Generates the custom native-world prop meshes (GLB) and detail textures
// (PNG) from the same procedural style used by the web world. Run from the
// repository root: node Unreal/ApexInfinite/SourceArt/World/generate_world_art.mjs
import fs from 'node:fs';
import path from 'node:path';
import { chromium } from 'playwright-core';
import { createServer } from 'vite';

const outDir = path.resolve('Unreal/ApexInfinite/SourceArt/World');
fs.mkdirSync(outDir, { recursive: true });

const server = await createServer({ server: { host: '127.0.0.1', port: 0 }, logLevel: 'error' });
server.middlewares.use('/export-world-view', (_req, res) => { res.setHeader('Content-Type', 'text/html'); res.end('<html><body></body></html>'); });
await server.listen();
const browser = await chromium.launch({
  executablePath: process.env.CHROME_PATH || ['C:/Program Files/Google/Chrome/Application/chrome.exe', 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync),
});
try {
  const page = await browser.newPage();
  await page.goto(server.resolvedUrls.local[0] + 'export-world-view');
  const data = await page.evaluate(async () => {
    const T = await import('/node_modules/three/build/three.module.js');
    const { GLTFExporter } = await import('/node_modules/three/examples/jsm/exporters/GLTFExporter.js');
    const { mergeGeometries } = await import('/node_modules/three/examples/jsm/utils/BufferGeometryUtils.js');
    const V = T.Vector3;
    const UP = new V(0, 1, 0);
    const TAU = Math.PI * 2;
    let seed = 12345;
    const rnd = () => { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 4294967296; };
    const rr = (a, b) => a + (b - a) * rnd();
    const noise = (x, y, z) => Math.sin(x * 1.7 + y * 2.3 + z * 1.1) * 0.5 + Math.sin(x * 3.1 - y * 1.3 + z * 2.7) * 0.3 + Math.sin(x * 5.3 + y * 4.1 - z * 3.3) * 0.2;

    function finish(geo) {
      const g = geo.index ? geo.toNonIndexed() : geo;
      if (!g.attributes.uv) {
        const n = g.attributes.position.count;
        g.setAttribute('uv', new T.BufferAttribute(new Float32Array(n * 2), 2));
      }
      if (!g.attributes.normal) g.computeVertexNormals();
      return g;
    }
    function xf(geo, { p = [0, 0, 0], r = [0, 0, 0], s = [1, 1, 1] } = {}) {
      const m = new T.Matrix4().compose(
        new V(p[0], p[1], p[2]),
        new T.Quaternion().setFromEuler(new T.Euler(r[0], r[1], r[2], 'YXZ')),
        new V(s[0], s[1], s[2]),
      );
      const g = finish(geo.clone());
      g.applyMatrix4(m);
      return g;
    }
    function blob(radius, detail, pos, scale, rot = [0, 0, 0]) {
      const g = new T.IcosahedronGeometry(radius, detail);
      const p = g.attributes.position;
      for (let i = 0; i < p.count; i++) {
        const x = p.getX(i), y = p.getY(i), z = p.getZ(i);
        const k = 1 + noise(x * 0.9 + pos[0], y * 0.9 + pos[1], z * 0.9 + pos[2]) * 0.22;
        p.setXYZ(i, x * k, y * k, z * k);
      }
      g.computeVertexNormals();
      return xf(g, { p: pos, r: rot, s: scale });
    }
    function tube(a, b, rTop, rBot, sides = 6) {
      const av = new V(...a), bv = new V(...b);
      const dir = bv.clone().sub(av);
      const len = dir.length();
      const g = new T.CylinderGeometry(rTop, rBot, len, sides, 1);
      const q = new T.Quaternion().setFromUnitVectors(UP, dir.clone().normalize());
      const m = new T.Matrix4().compose(av.clone().lerp(bv, 0.5), q, new V(1, 1, 1));
      const gg = finish(g);
      gg.applyMatrix4(m);
      return gg;
    }
    function merge(parts) {
      const flat = parts.flat();
      for (const g of flat) {
        if (!g.attributes.uv) {
          const n = g.attributes.position.count;
          g.setAttribute('uv', new T.BufferAttribute(new Float32Array(n * 2), 2));
        }
      }
      return mergeGeometries(flat, false);
    }

    function buildBroadleaf() {
      const trunkParts = [];
      trunkParts.push(xf(new T.CylinderGeometry(0.16, 0.32, 4.8, 8, 1), { p: [0, 2.4, 0] }));
      for (let i = 0; i < 4; i++) {
        const a = i * TAU / 4 + 0.4;
        const top = [Math.cos(a) * rr(1.0, 1.7), rr(4.4, 5.4), Math.sin(a) * rr(1.0, 1.7)];
        trunkParts.push(tube([0, rr(2.2, 3.0), 0], top, 0.06, 0.14, 5));
      }
      const leafParts = [];
      const clusters = 10;
      for (let i = 0; i < clusters; i++) {
        const a = (i / clusters) * TAU + rr(-0.35, 0.35);
        const rad = i === 0 ? 0 : rr(0.9, 2.1);
        const y = rr(5.1, 7.6);
        const r = rr(1.15, 1.85);
        leafParts.push(blob(r, 1, [Math.cos(a) * rad, y, Math.sin(a) * rad], [1, rr(0.7, 0.95), 1], [rr(-.3, .3), rr(0, TAU), rr(-.3, .3)]));
      }
      leafParts.push(blob(1.45, 1, [0, 7.8, 0], [1, 0.82, 1]));
      return { parts: [merge(trunkParts), merge(leafParts)], materials: ['trunk', 'leaves'], colors: ['#6b4a32', '#4d9b47'] };
    }

    function buildConifer() {
      const trunkParts = [xf(new T.CylinderGeometry(0.11, 0.26, 9.4, 7, 1), { p: [0, 4.7, 0] })];
      const needleParts = [];
      const tiers = 7;
      for (let k = 0; k < tiers; k++) {
        const t = k / (tiers - 1);
        const baseY = 2.2 + t * 7.4;
        const rad = 3.1 * Math.pow(1 - t, 0.82) + 0.35;
        const hgt = 2.3 - t * 0.55;
        let g = new T.ConeGeometry(rad, hgt, 13, 2, false);
        const p = g.attributes.position;
        for (let i = 0; i < p.count; i++) {
          const x = p.getX(i), y = p.getY(i), z = p.getZ(i);
          const a = Math.atan2(z, x);
          const rr2 = Math.sqrt(x * x + z * z);
          const jitter = 1 + Math.sin(a * 3 + k * 1.7) * 0.12 + Math.sin(a * 7 - k * 0.9) * 0.06;
          p.setXYZ(i, x * jitter, y + Math.sin(a * 4 + k) * 0.09 * (rr2 > 0.01 ? 1 : 0), z * jitter);
        }
        g.computeVertexNormals();
        needleParts.push(xf(g, { p: [0, baseY + hgt * 0.5, 0], r: [0, k * 0.7, 0] }));
      }
      return { parts: [merge(trunkParts), merge(needleParts)], materials: ['trunk', 'leaves'], colors: ['#5a3f2b', '#2f7d55'] };
    }

    function buildBush() {
      const parts = [];
      for (let i = 0; i < 7; i++) {
        const a = (i / 7) * TAU + 0.3;
        parts.push(blob(rr(0.34, 0.56), 1, [Math.cos(a) * rr(0.15, 0.55), rr(0.32, 0.62), Math.sin(a) * rr(0.15, 0.55)], [1, rr(0.7, 0.95), 1], [0, rr(0, TAU), 0]));
      }
      return { parts: [merge(parts)], materials: ['leaves'], colors: ['#4b9950'] };
    }

    function buildCactus() {
      const parts = [];
      parts.push(xf(new T.CylinderGeometry(0.26, 0.34, 3.1, 9, 1), { p: [0, 1.55, 0] }));
      parts.push(xf(new T.SphereGeometry(0.26, 8, 6), { p: [0, 3.1, 0] }));
      // left arm
      parts.push(tube([-0.24, 1.15, 0], [-0.75, 1.15, 0], 0.16, 0.17, 7));
      parts.push(tube([-0.75, 1.15, 0], [-0.75, 2.05, 0], 0.15, 0.16, 7));
      parts.push(xf(new T.SphereGeometry(0.15, 7, 5), { p: [-0.75, 2.05, 0] }));
      // right arm
      parts.push(tube([0.25, 1.5, 0], [0.72, 1.5, 0], 0.14, 0.15, 7));
      parts.push(tube([0.72, 1.5, 0], [0.72, 2.62, 0], 0.13, 0.14, 7));
      parts.push(xf(new T.SphereGeometry(0.13, 7, 5), { p: [0.72, 2.62, 0] }));
      return { parts: [merge(parts)], materials: ['cactus'], colors: ['#4f9256'] };
    }

    function buildRock() {
      const g = new T.IcosahedronGeometry(1.0, 2);
      const p = g.attributes.position;
      for (let i = 0; i < p.count; i++) {
        let x = p.getX(i), y = p.getY(i), z = p.getZ(i);
        const k = 1 + noise(x * 2.1, y * 2.4, z * 2.2) * 0.24;
        p.setXYZ(i, x * k * 1.15, y * k * 0.78, z * k * 0.98);
      }
      g.computeVertexNormals();
      const gg = finish(g);
      gg.computeBoundingBox();
      const minY = gg.boundingBox.min.y;
      const m = new T.Matrix4().makeTranslation(0, -minY, 0);
      gg.applyMatrix4(m);
      return { parts: [gg], materials: ['rock'], colors: ['#8a8278'] };
    }

    function buildGrass() {
      const parts = [];
      for (let i = 0; i < 8; i++) {
        const a = (i / 8) * TAU + 0.2;
        const h = rr(0.45, 0.95);
        const g = new T.ConeGeometry(0.055, h, 4, 1);
        parts.push(xf(g, { p: [Math.cos(a) * 0.16, h * 0.5, Math.sin(a) * 0.16], r: [rr(-.28, .28), a, rr(-.28, .28)] }));
      }
      return { parts: [merge(parts)], materials: ['grass'], colors: ['#65b052'] };
    }

    function buildFlower() {
      const stems = [];
      const blooms = [];
      for (let i = 0; i < 3; i++) {
        const a = i * TAU / 3 + 0.4;
        const x = Math.cos(a) * 0.16, z = Math.sin(a) * 0.16;
        const h = rr(0.34, 0.55);
        stems.push(xf(new T.CylinderGeometry(0.018, 0.026, h, 5, 1), { p: [x, h * 0.5, z], r: [rr(-.14, .14), 0, rr(-.14, .14)] }));
        const bx = x + Math.sin(a) * 0.04, bz = z + Math.cos(a) * 0.04;
        blooms.push(xf(new T.SphereGeometry(0.1, 7, 4), { p: [bx, h, bz], s: [1, 0.36, 1], r: [0, rr(0, TAU), 0] }));
        blooms.push(xf(new T.SphereGeometry(0.045, 6, 4), { p: [bx, h + 0.025, bz] }));
      }
      return { parts: [merge(stems), merge(blooms)], materials: ['stem', 'bloom'], colors: ['#4f8e44', '#ff9cc0'] };
    }

    const defs = {
      SM_ApexBroadleaf: buildBroadleaf,
      SM_ApexConifer: buildConifer,
      SM_ApexBush: buildBush,
      SM_ApexCactus: buildCactus,
      SM_ApexRock: buildRock,
      SM_ApexGrass: buildGrass,
      SM_ApexFlower: buildFlower,
    };
    const out = { meshes: {}, textures: {} };
    const exporter = new GLTFExporter();
    async function glb(mesh) {
      const raw = await exporter.parseAsync(mesh, { binary: true });
      const fr = new FileReader();
      return await new Promise((resolve) => { fr.onload = () => resolve(fr.result.split(',')[1]); fr.readAsDataURL(new Blob([raw])); });
    }
    for (const [name, fn] of Object.entries(defs)) {
      const def = fn();
      const merged = def.parts.length > 1 ? mergeGeometries(def.parts, true) : def.parts[0];
      const mats = def.materials.map((m, i) => new T.MeshStandardMaterial({ name: m, color: def.colors[i], roughness: 0.88, metalness: 0 }));
      const mesh = new T.Mesh(merged, def.parts.length > 1 ? mats : mats[0]);
      mesh.name = name;
      out.meshes[name] = await glb(mesh);
    }

    // Grayscale detail derived from the real rocky_terrain_02 texture.
    async function imageToDetail(url, size) {
      const img = new Image();
      img.src = url;
      await img.decode();
      const canvas = document.createElement('canvas');
      canvas.width = size; canvas.height = size;
      const ctx = canvas.getContext('2d');
      ctx.drawImage(img, 0, 0, size, size);
      const d = ctx.getImageData(0, 0, size, size);
      for (let i = 0; i < d.data.length; i += 4) {
        const l = (0.2126 * d.data[i] + 0.7152 * d.data[i + 1] + 0.0722 * d.data[i + 2]) / 255;
        const t = Math.max(0, Math.min(1, (l - 0.15) / 0.62));
        const v = Math.max(0, Math.min(1, 0.38 + 0.62 * t)) * 255;
        d.data[i] = d.data[i + 1] = d.data[i + 2] = v; d.data[i + 3] = 255;
      }
      ctx.putImageData(d, 0, 0);
      return canvas.toDataURL('image/png').split(',')[1];
    }
    out.textures['T_TerrainDetail'] = await imageToDetail('/scenery/rocky_terrain_02.jpg', 512);

    // Procedural leafy / mottled detail tile for props.
    {
      const size = 256;
      const canvas = document.createElement('canvas');
      canvas.width = size; canvas.height = size;
      const ctx = canvas.getContext('2d');
      ctx.fillStyle = '#9b9b9b'; ctx.fillRect(0, 0, size, size);
      let s = 98765;
      const r = () => { s = (s * 1664525 + 1013904223) >>> 0; return s / 4294967296; };
      for (let i = 0; i < 2400; i++) {
        const x = r() * size, y = r() * size, rad = 1.5 + r() * 7, g = Math.round(95 + r() * 150);
        ctx.fillStyle = `rgba(${g},${g},${g},0.38)`;
        for (const ox of [-size, 0, size]) for (const oy of [-size, 0, size]) {
          if (x + ox < -12 || x + ox > size + 12 || y + oy < -12 || y + oy > size + 12) continue;
          ctx.beginPath(); ctx.ellipse(x + ox, y + oy, rad, rad * (0.55 + r() * 0.55), r() * TAU, 0, TAU); ctx.fill();
        }
      }
      out.textures['T_FoliageDetail'] = canvas.toDataURL('image/png').split(',')[1];
    }
    return out;
  });

  for (const [name, b64] of Object.entries(data.meshes)) {
    const buf = Buffer.from(b64, 'base64');
    fs.writeFileSync(path.join(outDir, name + '.glb'), buf);
    console.log(name, buf.length);
  }
  for (const [name, b64] of Object.entries(data.textures)) {
    const buf = Buffer.from(b64, 'base64');
    fs.writeFileSync(path.join(outDir, name + '.png'), buf);
    console.log(name, buf.length);
  }
} finally {
  await browser.close();
  await server.close();
}
