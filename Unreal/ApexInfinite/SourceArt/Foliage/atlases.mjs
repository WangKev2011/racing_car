import { makeRng, pngBase64, squareContext } from '../Shared/texture.mjs';

const TAU = Math.PI * 2;

function cardPng(ctx) {
  bleedAlphaEdges(ctx, ctx.canvas.width, ctx.canvas.height, 12);
  return pngBase64(ctx);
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
export function genBroadleafTexture() {
  const S = 512;
  const ctx = squareContext(S);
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
    const count = 11;
    for (let i = 1; i <= count; i++) {
      const t = i / (count + 0.4);
      const bx = x0 + (x1 - x0) * t;
      const by = y0 + (y1 - y0) * t;
      const dir = Math.atan2(y1 - y0, x1 - x0) + Math.PI * 0.5;
      for (const side of [-1, 1]) {
        const jitter = rng.range(-0.32, 0.32);
        const ang = dir + side * rng.range(0.45, 1.05) + jitter;
        const len = rng.range(48, 78) * (1.08 - t * 0.28);
        const wid = len * rng.range(0.40, 0.54);
        const distFromCenter = Math.hypot(bx - 256, by - 256) / 240;
        // Keep luminance in the mid band so per-instance seasonal tints stay
        // rich instead of bleaching to pale mint.
        const lum = Math.min(216, Math.round(136 + distFromCenter * 44 + rng.range(-16, 24)));
        leafSpecs.push({ x: bx + rng.range(-6, 6), y: by + rng.range(-6, 6), ang, len, wid, lum });
      }
    }
    // Terminal tip leaf on each shoot
    const tipDir = Math.atan2(y1 - y0, x1 - x0) + Math.PI * 0.5;
    leafSpecs.push({
      x: x1,
      y: y1,
      ang: tipDir + rng.range(-0.18, 0.18),
      len: rng.range(50, 70),
      wid: rng.range(22, 30),
      lum: Math.round(rng.range(180, 212)),
    });
  }
  // Filler leaves close gaps between shoots so the cluster stays dense at
  // driving distance while keeping a feathered outline.
  for (let i = 0; i < 110; i++) {
    const a = rng.range(0, TAU);
    const r = Math.sqrt(rng.next()) * 206;
    const x = 256 + Math.cos(a) * r;
    const y = 256 + Math.sin(a) * r * 0.96;
    const len = rng.range(34, 58);
    const wid = len * rng.range(0.40, 0.54);
    const lum = Math.min(212, Math.round(130 + (r / 206) * 46 + rng.range(-16, 22)));
    leafSpecs.push({ x, y, ang: rng.range(0, TAU), len, wid, lum });
  }

  // Sort back-to-front by luminance so brighter sunlit leaves sit cleanly on top
  leafSpecs.sort((a, b) => a.lum - b.lum);
  for (const l of leafSpecs) {
    drawLeaf(l.x, l.y, l.ang, l.len, l.wid, l.lum);
  }

  return cardPng(ctx);
}

// ------------------------------------------------------------------
// 2. Botanical Conifer / Spruce Bough Atlas (512x512 RGBA)
// Feathery radiating shoots with fine needles & jagged organic edges.
// ------------------------------------------------------------------
export function genConiferTexture() {
  const S = 512;
  const ctx = squareContext(S);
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
  drawNeedledShoot(256, 492, 256, 42, 42, 62, 158);

  // Pairs of swept side shoots creating classic spruce/pine bough silhouette
  const sideBranches = [
    [256, 468, 60, 396, 38, 32, 150],
    [256, 464, 452, 390, 38, 32, 154],
    [256, 446, 78, 332, 38, 34, 156],
    [256, 442, 434, 326, 38, 34, 160],
    [256, 394, 54, 264, 36, 34, 166],
    [256, 388, 458, 258, 36, 34, 170],
    [256, 330, 82, 190, 34, 32, 176],
    [256, 324, 430, 184, 34, 32, 180],
    [256, 260, 116, 118, 30, 26, 186],
    [256, 254, 396, 112, 30, 26, 190],
    [256, 184, 158, 68, 26, 20, 196],
    [256, 180, 354, 64, 26, 20, 200],
  ];
  for (const b of sideBranches) {
    drawNeedledShoot(...b);
    // Secondary sub-twiglets off larger shoots for irregular feathery silhouette
    const mx = (b[0] + b[2]) * 0.55;
    const my = (b[1] + b[3]) * 0.55;
    const sideSign = b[2] < 256 ? -1 : 1;
    drawNeedledShoot(mx, my, mx + sideSign * rng.range(34, 58), my - rng.range(44, 72), 22, 16, b[6] + 8);
    drawNeedledShoot(mx - 12, my + 6, mx - 12 + sideSign * rng.range(22, 40), my + 6 + rng.range(26, 44), 18, 12, b[6] + 14);
  }

  return cardPng(ctx);
}

// ------------------------------------------------------------------
// 3. Botanical Grass Clump Atlas (512x512 RGBA)
// Natural arched grass blades of varied heights, grounded roots & sunlit tips.
// ------------------------------------------------------------------
export function genGrassTexture() {
  const S = 512;
  const ctx = squareContext(S);
  ctx.clearRect(0, 0, S, S);
  const rng = makeRng(404991);

  const bladeCount = 46;
  const blades = [];
  for (let i = 0; i < bladeCount; i++) {
    const frac = (i + rng.range(0.15, 0.85)) / bladeCount;
    const baseX = 56 + frac * 400;
    const spread = (frac - 0.5) * 2.0; // -1..+1
    const height = rng.range(230, 470) * (1.0 - Math.abs(spread) * 0.22);
    const lean = spread * rng.range(60, 145) + rng.range(-35, 35);
    const width = rng.range(8, 17);
    const lum = rng.range(150, 214);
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

  return cardPng(ctx);
}

// ------------------------------------------------------------------
// 4. Seamless Furrowed Tree Bark Texture (512x512 RGB)
// ------------------------------------------------------------------
export function genBarkTexture() {
  const S = 512;
  const ctx = squareContext(S);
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
  return pngBase64(ctx);
}
