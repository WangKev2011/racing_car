// Offline botanical foliage atlas (PNG) and branching 3D mesh (GLB) generator.
// Outputs into Unreal/ApexInfinite/SourceArt/Foliage/ for UE5 import under /Game/World/Foliage.
// Run from repository root:
//   node Unreal/ApexInfinite/SourceArt/Foliage/generate_foliage_art.mjs
import fs from 'node:fs';
import path from 'node:path';
import { chromium } from 'playwright-core';
import { createServer } from 'vite';

const outDir = path.resolve('Unreal/ApexInfinite/SourceArt/Foliage');
fs.mkdirSync(outDir, { recursive: true });

const server = await createServer({ server: { host: '127.0.0.1', port: 0 }, logLevel: 'error' });
server.middlewares.use('/export-foliage-view', (_req, res) => {
  res.setHeader('Content-Type', 'text/html');
  res.end('<html><body></body></html>');
});
await server.listen();

const chromePath =
  process.env.CHROME_PATH ||
  [
    'C:/Program Files/Google/Chrome/Application/chrome.exe',
    'C:/Program Files (x86)/Google/Chrome/Application/chrome.exe',
    'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe',
    'C:/Program Files/Microsoft/Edge/Application/msedge.exe',
  ].find(fs.existsSync);

if (!chromePath) {
  await server.close();
  throw new Error('No Chrome/Edge executable found for offline foliage generation.');
}

const browser = await chromium.launch({ executablePath: chromePath, headless: true });

try {
  const page = await browser.newPage();
  await page.goto(server.resolvedUrls.local[0] + 'export-foliage-view');

  const data = await page.evaluate(async () => {
    const T = await import('/node_modules/three/build/three.module.js');
    const { GLTFExporter } = await import('/node_modules/three/examples/jsm/exporters/GLTFExporter.js');
    const { mergeGeometries } = await import('/node_modules/three/examples/jsm/utils/BufferGeometryUtils.js');

    const V = T.Vector3;
    const UP = new V(0, 1, 0);
    const TAU = Math.PI * 2;

    function makeRng(seedInit) {
      let s = seedInit >>> 0;
      return {
        next() {
          s = (s * 1664525 + 1013904223) >>> 0;
          return s / 4294967296;
        },
        range(a, b) {
          return a + (b - a) * this.next();
        },
      };
    }

    // Dilate RGB outward into transparent pixels so mipmaps never bleed dark halos.
    function bleedAlphaEdges(ctx, w, h, passes = 10) {
      const img = ctx.getImageData(0, 0, w, h);
      const src = new Uint8ClampedArray(img.data);
      const dst = new Uint8ClampedArray(img.data);
      const alphaOrig = new Uint8ClampedArray(w * h);
      for (let i = 0; i < w * h; i++) alphaOrig[i] = src[i * 4 + 3];

      let cur = src;
      let nxt = dst;
      for (let p = 0; p < passes; p++) {
        nxt.set(cur);
        for (let y = 0; y < h; y++) {
          for (let x = 0; x < w; x++) {
            const idx = (y * w + x) * 4;
            if (cur[idx + 3] > 20) continue;
            let r = 0, g = 0, b = 0, cnt = 0;
            for (let dy = -1; dy <= 1; dy++) {
              const ny = y + dy;
              if (ny < 0 || ny >= h) continue;
              for (let dx = -1; dx <= 1; dx++) {
                const nx = x + dx;
                if (nx < 0 || nx >= w || (dx === 0 && dy === 0)) continue;
                const nIdx = (ny * w + nx) * 4;
                if (cur[nIdx + 3] > 20) {
                  r += cur[nIdx];
                  g += cur[nIdx + 1];
                  b += cur[nIdx + 2];
                  cnt++;
                }
              }
            }
            if (cnt > 0) {
              nxt[idx] = Math.round(r / cnt);
              nxt[idx + 1] = Math.round(g / cnt);
              nxt[idx + 2] = Math.round(b / cnt);
              nxt[idx + 3] = 255;
            }
          }
        }
        const tmp = cur;
        cur = nxt;
        nxt = tmp;
      }
      // Restore crisp original alpha while keeping dilated RGB
      for (let i = 0; i < w * h; i++) {
        cur[i * 4 + 3] = alphaOrig[i];
      }
      img.data.set(cur);
      ctx.putImageData(img, 0, 0);
    }

    // ------------------------------------------------------------------
    // 1. Botanical Broadleaf Branch / Leaf Cluster Atlas (512x512 RGBA)
    // Neutral-bright luminance (0.55..1.0) so PerInstanceCustomData tints
    // cleanly into spring blossoms, summer greens, or autumn crimson/gold.
    // ------------------------------------------------------------------
    function genBroadleafTexture() {
      const S = 512;
      const canvas = document.createElement('canvas');
      canvas.width = S;
      canvas.height = S;
      const ctx = canvas.getContext('2d');
      ctx.clearRect(0, 0, S, S);
      const rng = makeRng(202611);

      // Draw fine woody twigs radiating from bottom-center stem
      const drawTwig = (x0, y0, x1, y1, w0, w1) => {
        ctx.save();
        ctx.strokeStyle = 'rgb(112, 102, 92)';
        ctx.lineCap = 'round';
        ctx.lineWidth = (w0 + w1) * 0.5;
        ctx.beginPath();
        ctx.moveTo(x0, y0);
        const mx = (x0 + x1) * 0.5 + rng.range(-10, 10);
        const my = (y0 + y1) * 0.5 + rng.range(-8, 8);
        ctx.quadraticCurveTo(mx, my, x1, y1);
        ctx.stroke();
        ctx.restore();
      };

      const stems = [
        [256, 488, 256, 76, 8, 2.5],
        [256, 412, 128, 286, 5.5, 2],
        [256, 396, 386, 272, 5.5, 2],
        [256, 316, 104, 188, 4.5, 1.8],
        [256, 302, 410, 178, 4.5, 1.8],
        [256, 212, 158, 104, 3.8, 1.5],
        [256, 204, 356, 98, 3.8, 1.5],
      ];
      for (const st of stems) drawTwig(...st);

      // Draw a single botanical veined ovate/serrated leaf
      function drawLeaf(cx, cy, angle, len, wid, lumBase) {
        ctx.save();
        ctx.translate(cx, cy);
        ctx.rotate(angle);

        const grad = ctx.createLinearGradient(0, 0, 0, -len);
        const l0 = Math.round(lumBase * 0.72);
        const l1 = Math.round(lumBase * 0.96);
        const l2 = Math.min(255, Math.round(lumBase * 1.08));
        grad.addColorStop(0, `rgb(${l0},${l0 + 2},${l0 - 2})`);
        grad.addColorStop(0.55, `rgb(${l1},${l1 + 3},${l1 - 2})`);
        grad.addColorStop(1, `rgb(${l2},${l2},${Math.max(0, l2 - 3)})`);

        ctx.fillStyle = grad;
        ctx.beginPath();
        ctx.moveTo(0, 0);
        // Subtle organic scalloped / toothed leaf contour
        ctx.bezierCurveTo(-wid * 0.95, -len * 0.24, -wid * 0.88, -len * 0.72, 0, -len);
        ctx.bezierCurveTo(wid * 0.88, -len * 0.72, wid * 0.95, -len * 0.24, 0, 0);
        ctx.closePath();
        ctx.fill();

        // Crisp midrib & lateral veins
        ctx.strokeStyle = `rgba(${Math.round(lumBase * 0.52)}, ${Math.round(lumBase * 0.54)}, ${Math.round(lumBase * 0.48)}, 0.55)`;
        ctx.lineWidth = Math.max(1.2, wid * 0.045);
        ctx.beginPath();
        ctx.moveTo(0, -len * 0.04);
        ctx.lineTo(0, -len * 0.90);
        for (let k = 1; k <= 4; k++) {
          const vy = -len * (0.18 + k * 0.16);
          const vw = wid * (0.58 - k * 0.09);
          ctx.moveTo(0, vy);
          ctx.lineTo(-vw, vy - len * 0.11);
          ctx.moveTo(0, vy);
          ctx.lineTo(vw, vy - len * 0.11);
        }
        ctx.stroke();
        ctx.restore();
      }

      // Layer 1: deeper interior leaves (slightly darker for volumetric depth)
      // Layer 2: outer sunlit leaves forming a rich irregular botanical silhouette
      const leafSpecs = [];
      for (const [x0, y0, x1, y1] of stems) {
        const count = 9;
        for (let i = 1; i <= count; i++) {
          const t = i / (count + 0.4);
          const bx = x0 + (x1 - x0) * t;
          const by = y0 + (y1 - y0) * t;
          const dir = Math.atan2(y1 - y0, x1 - x0) + Math.PI * 0.5;
          for (const side of [-1, 1]) {
            const jitter = rng.range(-0.32, 0.32);
            const ang = dir + side * rng.range(0.45, 1.05) + jitter;
            const len = rng.range(52, 86) * (1.08 - t * 0.28);
            const wid = len * rng.range(0.42, 0.56);
            const distFromCenter = Math.hypot(bx - 256, by - 256) / 240;
            const lum = Math.min(248, Math.round(162 + distFromCenter * 52 + rng.range(-18, 28)));
            leafSpecs.push({ x: bx + rng.range(-6, 6), y: by + rng.range(-6, 6), ang, len, wid, lum });
          }
        }
        // Terminal tip leaf on each shoot
        const tipDir = Math.atan2(y1 - y0, x1 - x0) + Math.PI * 0.5;
        leafSpecs.push({
          x: x1,
          y: y1,
          ang: tipDir + rng.range(-0.18, 0.18),
          len: rng.range(56, 76),
          wid: rng.range(26, 36),
          lum: Math.round(rng.range(215, 246)),
        });
      }

      // Sort back-to-front by luminance so brighter sunlit leaves sit cleanly on top
      leafSpecs.sort((a, b) => a.lum - b.lum);
      for (const l of leafSpecs) {
        drawLeaf(l.x, l.y, l.ang, l.len, l.wid, l.lum);
      }

      bleedAlphaEdges(ctx, S, S, 12);
      return canvas.toDataURL('image/png').split(',')[1];
    }

    // ------------------------------------------------------------------
    // 2. Botanical Conifer / Spruce Bough Atlas (512x512 RGBA)
    // Feathery radiating shoots with fine needles & jagged organic edges.
    // ------------------------------------------------------------------
    function genConiferTexture() {
      const S = 512;
      const canvas = document.createElement('canvas');
      canvas.width = S;
      canvas.height = S;
      const ctx = canvas.getContext('2d');
      ctx.clearRect(0, 0, S, S);
      const rng = makeRng(303771);

      function drawNeedledShoot(x0, y0, x1, y1, needleLen, density, lumBase) {
        const dx = x1 - x0;
        const dy = y1 - y0;
        const dist = Math.hypot(dx, dy);
        const angle = Math.atan2(dy, dx);

        // Central woody shoot stem
        ctx.save();
        ctx.strokeStyle = `rgb(${Math.round(lumBase * 0.54)}, ${Math.round(lumBase * 0.48)}, ${Math.round(lumBase * 0.42)})`;
        ctx.lineWidth = Math.max(2.2, needleLen * 0.11);
        ctx.lineCap = 'round';
        ctx.beginPath();
        ctx.moveTo(x0, y0);
        ctx.lineTo(x1, y1);
        ctx.stroke();

        // Radiating pine / spruce needles along both sides of the shoot
        for (let i = 0; i <= density; i++) {
          const t = i / density;
          const px = x0 + dx * t;
          const py = y0 + dy * t;
          const taper = 0.45 + 0.72 * Math.sin(Math.min(1, t * 1.05) * Math.PI * 0.85);
          for (const side of [-1, 1]) {
            const nAng = angle + side * rng.range(0.42, 0.92) + rng.range(-0.14, 0.14);
            const nLen = needleLen * taper * rng.range(0.75, 1.24);
            const ex = px + Math.cos(nAng) * nLen;
            const ey = py + Math.sin(nAng) * nLen;
            const lum = Math.min(248, Math.round(lumBase * (0.76 + 0.34 * t) + rng.range(-18, 22)));
            ctx.strokeStyle = `rgb(${lum}, ${Math.min(255, lum + 5)}, ${Math.max(0, lum - 3)})`;
            ctx.lineWidth = rng.range(3.2, 5.4);
            ctx.beginPath();
            ctx.moveTo(px, py);
            ctx.lineTo(ex, ey);
            ctx.stroke();
          }
        }
        ctx.restore();
      }

      // Main bough spine from base (bottom center) to irregular tip (top)
      drawNeedledShoot(256, 492, 256, 42, 46, 56, 178);

      // Pairs of swept side shoots creating classic spruce/pine bough silhouette
      const sideBranches = [
        [256, 446, 84, 342, 42, 34, 174],
        [256, 442, 428, 336, 42, 34, 178],
        [256, 384, 64, 248, 40, 34, 186],
        [256, 378, 448, 242, 40, 34, 190],
        [256, 310, 96, 168, 36, 30, 198],
        [256, 304, 418, 162, 36, 30, 202],
        [256, 232, 134, 108, 32, 24, 210],
        [256, 228, 382, 102, 32, 24, 214],
        [256, 152, 178, 64, 26, 18, 222],
        [256, 148, 334, 62, 26, 18, 224],
      ];
      for (const b of sideBranches) {
        drawNeedledShoot(...b);
        // Secondary sub-twiglets off larger shoots for irregular feathery silhouette
        const mx = (b[0] + b[2]) * 0.55;
        const my = (b[1] + b[3]) * 0.55;
        const sideSign = b[2] < 256 ? -1 : 1;
        drawNeedledShoot(mx, my, mx + sideSign * rng.range(36, 62), my - rng.range(48, 76), 24, 16, b[6] + 10);
      }

      bleedAlphaEdges(ctx, S, S, 12);
      return canvas.toDataURL('image/png').split(',')[1];
    }

    // ------------------------------------------------------------------
    // 3. Botanical Grass Clump Atlas (512x512 RGBA)
    // Natural arched grass blades of varied heights, grounded roots & sunlit tips.
    // ------------------------------------------------------------------
    function genGrassTexture() {
      const S = 512;
      const canvas = document.createElement('canvas');
      canvas.width = S;
      canvas.height = S;
      const ctx = canvas.getContext('2d');
      ctx.clearRect(0, 0, S, S);
      const rng = makeRng(404991);

      const bladeCount = 34;
      const blades = [];
      for (let i = 0; i < bladeCount; i++) {
        const frac = (i + rng.range(0.15, 0.85)) / bladeCount;
        const baseX = 56 + frac * 400;
        const spread = (frac - 0.5) * 2.0; // -1..+1
        const height = rng.range(220, 445) * (1.0 - Math.abs(spread) * 0.24);
        const lean = spread * rng.range(60, 145) + rng.range(-35, 35);
        const width = rng.range(10, 20);
        const lum = rng.range(172, 232);
        blades.push({ baseX, height, lean, width, lum });
      }

      // Draw darker back blades first, brighter foreground blades on top
      blades.sort((a, b) => a.lum - b.lum);
      for (const b of blades) {
        const y0 = 510;
        const x1 = b.baseX + b.lean;
        const y1 = y0 - b.height;
        const cpx = b.baseX + b.lean * 0.36;
        const cpy = y0 - b.height * 0.62;

        const grad = ctx.createLinearGradient(b.baseX, y0, x1, y1);
        const bot = Math.round(b.lum * 0.58);
        const mid = Math.round(b.lum * 0.92);
        const top = Math.min(255, Math.round(b.lum * 1.12));
        grad.addColorStop(0.0, `rgb(${bot},${bot + 3},${bot - 3})`);
        grad.addColorStop(0.55, `rgb(${mid},${mid + 4},${mid - 2})`);
        grad.addColorStop(1.0, `rgb(${top},${top},${Math.max(0, top - 6)})`);

        ctx.fillStyle = grad;
        ctx.beginPath();
        ctx.moveTo(b.baseX - b.width * 0.5, y0);
        ctx.quadraticCurveTo(cpx - b.width * 0.28, cpy, x1, y1);
        ctx.quadraticCurveTo(cpx + b.width * 0.28, cpy, b.baseX + b.width * 0.5, y0);
        ctx.closePath();
        ctx.fill();
      }

      bleedAlphaEdges(ctx, S, S, 12);
      return canvas.toDataURL('image/png').split(',')[1];
    }

    // ------------------------------------------------------------------
    // 4. Seamless Furrowed Tree Bark Texture (512x512 RGB)
    // ------------------------------------------------------------------
    function genBarkTexture() {
      const S = 512;
      const canvas = document.createElement('canvas');
      canvas.width = S;
      canvas.height = S;
      const ctx = canvas.getContext('2d');
      const rng = makeRng(505123);

      ctx.fillStyle = '#5e4636';
      ctx.fillRect(0, 0, S, S);

      // Vertical bark fissures & plates wrapped seamlessly
      for (let i = 0; i < 420; i++) {
        const x = rng.next() * S;
        const y = rng.next() * S;
        const h = rng.range(48, 170);
        const w = rng.range(3, 14);
        const dark = rng.next() < 0.45;
        const r = Math.round(dark ? rng.range(46, 74) : rng.range(92, 134));
        const g = Math.round(r * rng.range(0.74, 0.84));
        const b = Math.round(r * rng.range(0.56, 0.68));
        ctx.fillStyle = `rgba(${r},${g},${b},${rng.range(0.28, 0.62)})`;
        for (const ox of [-S, 0, S]) {
          for (const oy of [-S, 0, S]) {
            if (x + ox + w < 0 || x + ox - w > S || y + oy + h < 0 || y + oy - h > S) continue;
            ctx.beginPath();
            ctx.ellipse(x + ox, y + oy, w * 0.5, h * 0.5, rng.range(-0.08, 0.08), 0, TAU);
            ctx.fill();
          }
        }
      }
      return canvas.toDataURL('image/png').split(',')[1];
    }

    // ------------------------------------------------------------------
    // Geometry helpers
    // ------------------------------------------------------------------
    function toNonIndexedClean(geo) {
      const g = geo.index ? geo.toNonIndexed() : geo.clone();
      if (!g.attributes.uv) {
        g.setAttribute('uv', new T.BufferAttribute(new Float32Array(g.attributes.position.count * 2), 2));
      }
      if (!g.attributes.normal) g.computeVertexNormals();
      return g;
    }

    function makeLimb(a, b, rBot, rTop, sides = 6, vScale = 1.0) {
      const av = new V(...a), bv = new V(...b);
      const dir = bv.clone().sub(av);
      const len = dir.length();
      if (len < 1e-4) return null;
      const g = new T.CylinderGeometry(rTop, rBot, len, sides, 2, false);
      const uv = g.attributes.uv;
      for (let i = 0; i < uv.count; i++) {
        uv.setY(i, uv.getY(i) * len * 0.5 * vScale);
      }
      const q = new T.Quaternion().setFromUnitVectors(UP, dir.clone().normalize());
      const m = new T.Matrix4().compose(av.clone().lerp(bv, 0.5), q, new V(1, 1, 1));
      const clean = toNonIndexedClean(g);
      clean.applyMatrix4(m);
      return clean;
    }

    // Curved botanical card (2x2 subdivided plane with subtle natural cup & arch)
    // Normals are blended toward spherical outward from `canopyCenter` for volumetric shading!
    function makeCurvedCard({
      width,
      height,
      bendY = 0.22,
      cupX = 0.14,
      pos = [0, 0, 0],
      rot = [0, 0, 0],
      pivotBottom = false,
      canopyCenter = null,
      upBias = 0.28,
      uFlip = false,
    }) {
      const g = new T.PlaneGeometry(width, height, 2, 2);
      const p = g.attributes.position;
      const uv = g.attributes.uv;
      for (let i = 0; i < p.count; i++) {
        let x = p.getX(i);
        let y = p.getY(i);
        if (pivotBottom) y += height * 0.5;
        const nx = (x / (width * 0.5)); // -1..1
        const ny = pivotBottom ? (y / height) : ((y + height * 0.5) / height); // 0..1
        // Gentle cup across width and arch along length
        const z = -cupX * width * (nx * nx - 0.35) - bendY * height * (ny * ny);
        p.setXYZ(i, x, y, z);
        if (uFlip) uv.setX(i, 1.0 - uv.getX(i));
      }
      g.computeVertexNormals();
      const m = new T.Matrix4().compose(
        new V(pos[0], pos[1], pos[2]),
        new T.Quaternion().setFromEuler(new T.Euler(rot[0], rot[1], rot[2], 'YXZ')),
        new V(1, 1, 1),
      );
      const clean = toNonIndexedClean(g);
      clean.applyMatrix4(m);

      // Override normals with smooth volumetric canopy/grass normals
      if (canopyCenter) {
        const posAttr = clean.attributes.position;
        const nAttr = clean.attributes.normal;
        const center = new V(...canopyCenter);
        const tmp = new V();
        for (let i = 0; i < posAttr.count; i++) {
          tmp.set(posAttr.getX(i), posAttr.getY(i), posAttr.getZ(i)).sub(center);
          if (tmp.lengthSq() < 1e-5) tmp.set(0, 1, 0);
          else tmp.normalize();
          tmp.y += upBias;
          tmp.normalize();
          nAttr.setXYZ(i, tmp.x, tmp.y, tmp.z);
        }
      }
      return clean;
    }

    // ------------------------------------------------------------------
    // Mesh 1: SM_FoliageBroadleaf (~8.8m tall, slot 0 = bark, slot 1 = foliage)
    // Branching gnarled trunk + primary/secondary boughs + 54 curved crossed leaf cards
    // ------------------------------------------------------------------
    function buildBroadleaf() {
      const rng = makeRng(77101);
      const barkParts = [];
      const leafParts = [];

      // Flared root buttress + gently curving main trunk
      const p0 = [0, 0, 0];
      const p1 = [0.06, 1.35, -0.04];
      const p2 = [-0.04, 2.85, 0.05];
      const p3 = [0.03, 4.15, 0.02];
      barkParts.push(makeLimb([0, -0.15, 0], p1, 0.42, 0.28, 7));
      barkParts.push(makeLimb(p1, p2, 0.28, 0.21, 7));
      barkParts.push(makeLimb(p2, p3, 0.21, 0.15, 6));

      // Root flares
      for (let r = 0; r < 4; r++) {
        const a = (r / 4) * TAU + rng.range(-0.25, 0.25);
        barkParts.push(makeLimb([Math.cos(a) * 0.48, -0.12, Math.sin(a) * 0.48], [Math.cos(a) * 0.12, 0.85, Math.sin(a) * 0.12], 0.15, 0.09, 5));
      }

      const branchTips = [];
      const canopyCenter = [0, 5.9, 0];

      // 6 primary ascending boughs splitting into secondary forked limbs
      for (let i = 0; i < 6; i++) {
        const a = (i / 6) * TAU + rng.range(-0.22, 0.22);
        const startY = i < 2 ? rng.range(2.6, 3.1) : rng.range(3.2, 4.0);
        const start = [0, startY, 0];
        const midR = rng.range(1.15, 1.75);
        const midY = startY + rng.range(1.25, 1.95);
        const mid = [Math.cos(a) * midR, midY, Math.sin(a) * midR];
        barkParts.push(makeLimb(start, mid, 0.135, 0.085, 5));
        branchTips.push({ pos: mid, dir: a, size: rng.range(2.3, 2.8) });

        // 2-3 secondary twigs per primary bough
        for (let j = 0; j < 2; j++) {
          const sa = a + (j === 0 ? -1 : 1) * rng.range(0.32, 0.62);
          const endR = midR + rng.range(0.85, 1.45);
          const endY = midY + rng.range(0.65, 1.65);
          const tip = [Math.cos(sa) * endR, endY, Math.sin(sa) * endR];
          barkParts.push(makeLimb(mid, tip, 0.075, 0.032, 4));
          branchTips.push({ pos: tip, dir: sa, size: rng.range(2.1, 2.7) });
        }
      }

      // Upper crown leader branches
      for (let i = 0; i < 3; i++) {
        const a = (i / 3) * TAU + 0.5;
        const tip = [Math.cos(a) * rng.range(0.55, 1.05), rng.range(6.4, 7.6), Math.sin(a) * rng.range(0.55, 1.05)];
        barkParts.push(makeLimb(p3, tip, 0.10, 0.04, 5));
        branchTips.push({ pos: tip, dir: a, size: rng.range(2.4, 2.95) });
      }
      branchTips.push({ pos: [0, 7.75, 0], dir: 0, size: 2.85 });

      // Populate crossed curved botanical leaf cards around every branch tip
      for (const bt of branchTips) {
        const cardCount = 3;
        for (let k = 0; k < cardCount; k++) {
          const yaw = bt.dir + (k * TAU) / cardCount + rng.range(-0.4, 0.4);
          const pitch = rng.range(-0.62, 0.48);
          const roll = rng.range(-0.45, 0.45);
          const w = bt.size * rng.range(0.88, 1.16);
          const h = bt.size * rng.range(0.86, 1.14);
          const off = [
            bt.pos[0] + rng.range(-0.35, 0.35),
            bt.pos[1] + rng.range(-0.22, 0.38),
            bt.pos[2] + rng.range(-0.35, 0.35),
          ];
          leafParts.push(
            makeCurvedCard({
              width: w,
              height: h,
              bendY: rng.range(0.10, 0.20),
              cupX: rng.range(0.10, 0.18),
              pos: off,
              rot: [pitch, yaw, roll],
              pivotBottom: false,
              canopyCenter,
              upBias: 0.34,
              uFlip: rng.next() < 0.5,
            }),
          );
        }
      }

      return {
        parts: [mergeGeometries(barkParts.filter(Boolean), false), mergeGeometries(leafParts, false)],
        materials: ['bark', 'foliage'],
      };
    }

    // ------------------------------------------------------------------
    // Mesh 2: SM_FoliageConifer (~11.4m tall, slot 0 = bark, slot 1 = foliage)
    // Tapered trunk + 8 irregular tiered whorls of drooping feathered bough cards
    // ------------------------------------------------------------------
    function buildConifer() {
      const rng = makeRng(88202);
      const barkParts = [];
      const needleParts = [];
      const canopyCenter = [0, 5.6, 0];

      // Straight tapered conifer trunk with flared base
      barkParts.push(makeLimb([0, -0.15, 0], [0.02, 4.5, -0.02], 0.32, 0.18, 7));
      barkParts.push(makeLimb([0.02, 4.5, -0.02], [0, 9.8, 0], 0.18, 0.05, 6));

      // Lower woody branch stubs visible under lower skirt
      for (let i = 0; i < 6; i++) {
        const a = (i / 6) * TAU + rng.range(-0.2, 0.2);
        const y = rng.range(1.6, 3.2);
        barkParts.push(makeLimb([0, y, 0], [Math.cos(a) * rng.range(0.85, 1.35), y - rng.range(0.15, 0.35), Math.sin(a) * rng.range(0.85, 1.35)], 0.06, 0.02, 4));
      }

      // 8 organic tiered whorls of outward-sweeping curved conifer bough fronds
      const tiers = 8;
      for (let tIdx = 0; tIdx < tiers; tIdx++) {
        const frac = tIdx / (tiers - 1); // 0 = bottom skirt, 1 = top spire
        const baseY = 1.85 + frac * 7.85;
        const boughLen = (3.35 * Math.pow(1.0 - frac * 0.86, 0.85) + 0.55);
        const boughWid = boughLen * rng.range(0.72, 0.88);
        const frondsInTier = tIdx < 3 ? 7 : tIdx < 6 ? 6 : 5;
        const tierPhase = tIdx * 0.67 + rng.range(-0.2, 0.2);

        for (let k = 0; k < frondsInTier; k++) {
          const yaw = tierPhase + (k / frondsInTier) * TAU + rng.range(-0.24, 0.24);
          // Outward drooping bough plane (pivoted at trunk, extending radially outward)
          const droop = 1.18 + frac * 0.22 + rng.range(-0.14, 0.14); // tilted out ~70-80 deg from vertical
          const lenJit = boughLen * rng.range(0.82, 1.16);
          const widJit = boughWid * rng.range(0.84, 1.14);
          const yJit = baseY + rng.range(-0.26, 0.26);

          // Main horizontal-drooping frond
          needleParts.push(
            makeCurvedCard({
              width: widJit,
              height: lenJit,
              bendY: 0.18,
              cupX: 0.10,
              pos: [Math.sin(yaw) * 0.06, yJit, Math.cos(yaw) * 0.06],
              rot: [droop, yaw, rng.range(-0.22, 0.22)],
              pivotBottom: true,
              canopyCenter,
              upBias: 0.42,
              uFlip: (k & 1) === 0,
            }),
          );

          // Add pitched cross-fin on lower/mid tiers so boughs have rich 3D volume from low camera angles
          if (tIdx < 6 && (k % 2 === 0)) {
            needleParts.push(
              makeCurvedCard({
                width: widJit * 0.82,
                height: lenJit * 0.90,
                bendY: 0.14,
                cupX: 0.08,
                pos: [Math.sin(yaw) * 0.08, yJit + 0.12, Math.cos(yaw) * 0.08],
                rot: [droop - 0.34, yaw + rng.range(-0.16, 0.16), rng.range(0.45, 0.72) * (k % 4 === 0 ? 1 : -1)],
                pivotBottom: true,
                canopyCenter,
                upBias: 0.38,
                uFlip: (k & 1) !== 0,
              }),
            );
          }
        }
      }

      // Feathered irregular conifer spire apex (3 crossed vertical spire fronds)
      for (let i = 0; i < 3; i++) {
        const yaw = (i / 3) * Math.PI + rng.range(-0.15, 0.15);
        needleParts.push(
          makeCurvedCard({
            width: 1.35,
            height: 2.35,
            bendY: 0.05,
            cupX: 0.06,
            pos: [0, 9.15, 0],
            rot: [rng.range(-0.08, 0.08), yaw, rng.range(-0.08, 0.08)],
            pivotBottom: true,
            canopyCenter,
            upBias: 0.65,
            uFlip: i === 1,
          }),
        );
      }

      return {
        parts: [mergeGeometries(barkParts.filter(Boolean), false), mergeGeometries(needleParts, false)],
        materials: ['bark', 'foliage'],
      };
    }

    // ------------------------------------------------------------------
    // Mesh 3: SM_FoliageGrass (~0.72m tall, ~0.95m wide natural curved clump)
    // Slot 0 = foliage (soft upward normals so grass integrates naturally into ground!)
    // ------------------------------------------------------------------
    function buildGrass() {
      const rng = makeRng(99303);
      const parts = [];
      const tuftCenter = [0, 0.12, 0];

      // 4 central crossed arched blade fans + 4 offset outer micro-tufts = rich organic clump
      for (let i = 0; i < 4; i++) {
        const yaw = (i / 4) * Math.PI + rng.range(-0.22, 0.22);
        parts.push(
          makeCurvedCard({
            width: rng.range(0.68, 0.88),
            height: rng.range(0.54, 0.74),
            bendY: rng.range(0.12, 0.22),
            cupX: 0.08,
            pos: [rng.range(-0.08, 0.08), -0.02, rng.range(-0.08, 0.08)],
            rot: [rng.range(-0.16, 0.16), yaw, rng.range(-0.10, 0.10)],
            pivotBottom: true,
            canopyCenter: tuftCenter,
            upBias: 2.4, // Strong upward normal so blades blend seamlessly with meadow lighting
            uFlip: (i & 1) === 1,
          }),
        );
      }
      for (let i = 0; i < 4; i++) {
        const a = (i / 4) * TAU + rng.range(-0.3, 0.3);
        const r = rng.range(0.18, 0.30);
        parts.push(
          makeCurvedCard({
            width: rng.range(0.52, 0.68),
            height: rng.range(0.40, 0.58),
            bendY: rng.range(0.16, 0.26),
            cupX: 0.08,
            pos: [Math.cos(a) * r, -0.02, Math.sin(a) * r],
            rot: [rng.range(0.10, 0.26), a + Math.PI * 0.5, rng.range(-0.12, 0.12)],
            pivotBottom: true,
            canopyCenter: tuftCenter,
            upBias: 2.4,
            uFlip: rng.next() < 0.5,
          }),
        );
      }

      return { parts: [mergeGeometries(parts, false)], materials: ['foliage'] };
    }

    // ------------------------------------------------------------------
    // Mesh 4 (Bonus): SM_FoliageBush (~1.35m tall botanical shrub, slot 0 = bark, slot 1 = foliage)
    // ------------------------------------------------------------------
    function buildBush() {
      const rng = makeRng(66404);
      const barkParts = [];
      const leafParts = [];
      const center = [0, 0.55, 0];

      for (let i = 0; i < 5; i++) {
        const a = (i / 5) * TAU + rng.range(-0.25, 0.25);
        barkParts.push(makeLimb([0, -0.05, 0], [Math.cos(a) * rng.range(0.45, 0.72), rng.range(0.55, 0.85), Math.sin(a) * rng.range(0.45, 0.72)], 0.045, 0.018, 4));
      }
      for (let i = 0; i < 16; i++) {
        const a = (i / 16) * TAU + rng.range(-0.3, 0.3);
        const r = i < 4 ? rng.range(0.05, 0.22) : rng.range(0.28, 0.62);
        const y = i < 4 ? rng.range(0.68, 0.92) : rng.range(0.32, 0.72);
        leafParts.push(
          makeCurvedCard({
            width: rng.range(0.82, 1.12),
            height: rng.range(0.78, 1.06),
            bendY: 0.16,
            cupX: 0.14,
            pos: [Math.cos(a) * r, y, Math.sin(a) * r],
            rot: [rng.range(-0.65, 0.55), a + rng.range(-0.6, 0.6), rng.range(-0.4, 0.4)],
            pivotBottom: false,
            canopyCenter: center,
            upBias: 0.45,
            uFlip: (i & 1) === 1,
          }),
        );
      }

      return {
        parts: [mergeGeometries(barkParts.filter(Boolean), false), mergeGeometries(leafParts, false)],
        materials: ['bark', 'foliage'],
      };
    }

    const defs = {
      SM_FoliageBroadleaf: buildBroadleaf,
      SM_FoliageConifer: buildConifer,
      SM_FoliageGrass: buildGrass,
      SM_FoliageBush: buildBush,
    };

    const exporter = new GLTFExporter();
    async function exportGlb(mesh) {
      const raw = await exporter.parseAsync(mesh, { binary: true });
      const fr = new FileReader();
      return await new Promise((resolve) => {
        fr.onload = () => resolve(fr.result.split(',')[1]);
        fr.readAsDataURL(new Blob([raw]));
      });
    }

    const out = { meshes: {}, stats: {}, textures: {} };
    for (const [name, fn] of Object.entries(defs)) {
      const def = fn();
      const merged = def.parts.length > 1 ? mergeGeometries(def.parts, true) : def.parts[0];
      const mats = def.materials.map(
        (m) => new T.MeshStandardMaterial({ name: m, color: m === 'bark' ? '#634836' : '#6aa84f', roughness: 0.8, metalness: 0 }),
      );
      const mesh = new T.Mesh(merged, def.parts.length > 1 ? mats : mats[0]);
      mesh.name = name;
      merged.computeBoundingBox();
      const bb = merged.boundingBox;
      out.stats[name] = {
        tris: Math.round(merged.attributes.position.count / 3),
        slots: def.materials,
        sizeM: [+(bb.max.x - bb.min.x).toFixed(2), +(bb.max.y - bb.min.y).toFixed(2), +(bb.max.z - bb.min.z).toFixed(2)],
      };
      out.meshes[name] = await exportGlb(mesh);
    }

    out.textures['T_BroadleafBranch'] = genBroadleafTexture();
    out.textures['T_ConiferBough'] = genConiferTexture();
    out.textures['T_GrassClump'] = genGrassTexture();
    out.textures['T_TreeBark'] = genBarkTexture();
    return out;
  });

  for (const [name, b64] of Object.entries(data.meshes)) {
    const buf = Buffer.from(b64, 'base64');
    fs.writeFileSync(path.join(outDir, name + '.glb'), buf);
    console.log('MESH', name, buf.length, JSON.stringify(data.stats[name]));
  }
  for (const [name, b64] of Object.entries(data.textures)) {
    const buf = Buffer.from(b64, 'base64');
    fs.writeFileSync(path.join(outDir, name + '.png'), buf);
    console.log('TEX', name, buf.length);
  }
} finally {
  await browser.close();
  await server.close();
}
