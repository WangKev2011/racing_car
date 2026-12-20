/**
 * Visual tour: builds beauty screenshots of the garage, all nine zones and every
 * camera using the production build. Requires a Chromium-based browser and a
 * built `dist/` (run `npm run build` first).
 *
 *   node tests/visual-tour.mjs
 *
 * Env: DIST, OUT, PREFIX, W, H, Q, ZONES=0,1,2..., SKIP_MENU=1, SKIP_CAMS=1,
 *      CAM_ZONE=4, CAM_PAINT=#ff6a12, CHROME_PATH.
 */
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { chromium } from 'playwright-core';

const DIST = path.resolve(process.env.DIST || 'dist');
const OUT = path.resolve(process.env.OUT || 'qa/shots');
const W = Number(process.env.W || 1600);
const H = Number(process.env.H || 900);
const QUALITY = process.env.Q || 'high';
const PREFIX = process.env.PREFIX || 'final';
const MIME = {
  '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8',
  '.svg': 'image/svg+xml', '.png': 'image/png', '.jpg': 'image/jpeg', '.json': 'application/json',
  '.woff': 'font/woff', '.woff2': 'font/woff2', '.ttf': 'font/ttf',
};
function findBrowser() {
  const candidates = [
    process.env.CHROME_PATH,
    'C:/Program Files/Google/Chrome/Application/chrome.exe',
    'C:/Program Files (x86)/Google/Chrome/Application/chrome.exe',
    'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe',
    'C:/Program Files/Microsoft/Edge/Application/msedge.exe',
    '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
    '/usr/bin/google-chrome',
    '/usr/bin/chromium',
    '/usr/bin/chromium-browser',
  ].filter(Boolean);
  for (const p of candidates) if (fs.existsSync(p)) return p;
  throw new Error('No Chrome/Edge browser found. Set CHROME_PATH to a Chromium-based browser executable.');
}
const srv = http.createServer((req, res) => {
  let p = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  if (p === '/') p = '/index.html';
  const file = path.join(DIST, p);
  if (!file.startsWith(DIST) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) { res.writeHead(404); res.end('nf'); return; }
  res.writeHead(200, { 'content-type': MIME[path.extname(file)] || 'application/octet-stream' });
  fs.createReadStream(file).pipe(res);
});
await new Promise((r) => srv.listen(0, '127.0.0.1', r));
const base = `http://127.0.0.1:${srv.address().port}/`;
fs.mkdirSync(OUT, { recursive: true });

const browser = await chromium.launch({
  executablePath: findBrowser(),
  headless: true,
  args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--disable-gpu-sandbox', '--autoplay-policy=no-user-gesture-required'],
});
const page = await browser.newPage({ viewport: { width: W, height: H }, deviceScaleFactor: 1 });
const logs = [];
page.on('console', (m) => {
  if (m.type() === 'error') logs.push('[error] ' + m.text());
  else if (m.type() === 'warning' && !/ReadPixels|GPU stall|GL Driver/.test(m.text())) logs.push('[warn] ' + m.text());
});
page.on('pageerror', (e) => logs.push('[pageerror] ' + e.message));

await page.goto(base + `?quality=${QUALITY}`, { waitUntil: 'load' });
await page.waitForFunction(() => !!window.__APEX__, null, { timeout: 60000 });
await page.waitForFunction(() => { const b = document.getElementById('boot-screen'); return !b || b.classList.contains('is-hidden'); }, null, { timeout: 60000 });
await page.waitForTimeout(Number(process.env.WAIT || 4500));

const hideTransients = async () => {
  // The tour only takes clean beauty shots; transient toasts/notices would
  // otherwise sit on top of the scene (timers differ under slow software GL).
  await page.evaluate(() => document.querySelectorAll('.toast,.notice').forEach((el) => { el.classList.remove('visible'); el.style.display = 'none'; }));
  await page.waitForTimeout(80);
};
const shot = async (name) => {
  await page.screenshot({ path: path.join(OUT, `${PREFIX}-${name}.png`) });
  console.log('SHOT', `${PREFIX}-${name}.png`);
};

if (!process.env.SKIP_MENU) {
  await shot('menu-aventador');
  await page.click('.models .huayra');
  await page.waitForFunction(() => window.__APEX__.snapshot().carId === 'huayra');
  await page.waitForTimeout(900);
  await shot('menu-huayra');
  await page.click('.models .veyron');
  await page.waitForFunction(() => window.__APEX__.snapshot().carId === 'veyron');
  await page.waitForTimeout(900);
  await shot('menu-veyron');
  await page.click('.models .aventador');
  await page.waitForFunction(() => window.__APEX__.snapshot().carId === 'aventador');
  await page.waitForTimeout(500);
}

const zones = process.env.ZONES ? process.env.ZONES.split(',').map(Number) : [0, 1, 2, 3, 4, 5, 6, 7, 8];
if (!process.env.SKIP_TOUR) {
  for (const z of zones) {
    await page.evaluate(({ z }) => {
      const A = window.__APEX__;
      A.exitToMenu();
      A.start('aventador', '#0099dc', 'chase');
      const season = ['spring', 'summer', 'autumn'][Math.floor(z / 3)];
      while (A.snapshot().season !== season) A.world.changeSeason(1);
      if (z > 0) A.teleport(z * 1000 + 40, 0);
      A.setCamera('chase');
      A.setSmart(true);
      A.setFrozen(false);
      A.simulate(9.5, 'smart');
      A.setFrozen(true);
      A.setCamera('chase');
    }, { z });
    await page.waitForTimeout(Number(process.env.ZONE_WAIT || 2100));
    await page.evaluate(() => window.__APEX__.setCamera('chase'));
    await page.waitForTimeout(180);
    await hideTransients();
    const snap = await page.evaluate(() => window.__APEX__.snapshot());
    console.log('ZONE', z, JSON.stringify({ name: snap.zoneName, season: snap.season, biome: snap.biome, zoneIndex: snap.zoneIndex, speed: Math.round(snap.speedKmh), gear: snap.gear, rpm: Math.round(snap.rpm), fps: snap.fps }));
    await shot(`zone-${z + 1}`);
  }
}

if (!process.env.SKIP_CAMS) {
  const camZone = Number(process.env.CAM_ZONE || 4);
  const camPaint = process.env.CAM_PAINT || '#ff6a12';
  await page.evaluate(({ camZone, camPaint }) => {
    const A = window.__APEX__;
    A.exitToMenu();
    A.start('aventador', camPaint, 'chase');
    A.teleport(camZone * 1000 + 40, 0);
    A.setSmart(true);
    A.setFrozen(false);
    A.simulate(9.5, 'smart');
    A.setFrozen(true);
  }, { camZone, camPaint });
  await page.waitForTimeout(2100);
  for (const cam of ['chase', 'hood', 'cockpit', 'cinematic']) {
    await page.evaluate(({ cam }) => {
      const A = window.__APEX__;
      A.setFrozen(false);
      A.setCamera(cam);
      A.simulate(1.0, 'smart');
      A.setFrozen(true);
      A.setCamera(cam);
    }, { cam });
    await page.waitForTimeout(1500);
    await page.evaluate(({ cam }) => window.__APEX__.setCamera(cam), { cam });
    await page.waitForTimeout(150);
    await hideTransients();
    const snap = await page.evaluate(() => window.__APEX__.snapshot());
    console.log('CAM', cam, JSON.stringify({ mode: snap.cameraMode, speed: Math.round(snap.speedKmh), gear: snap.gear, zone: snap.zoneName }));
    await shot(`cam-${cam}`);
  }
}

console.log('LOGS', JSON.stringify(logs.slice(0, 30), null, 2));
await browser.close();
srv.close();
