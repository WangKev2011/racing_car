import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { chromium } from 'playwright-core';

const DIST = path.resolve(process.env.DIST || 'dist');
const OUT = path.resolve(process.env.OUT || 'qa/shots');
const W = Number(process.env.W || 1280);
const H = Number(process.env.H || 720);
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

const results = [];
let failures = 0;
function check(name, cond, info = '') {
  const ok = !!cond;
  if (!ok) failures += 1;
  results.push({ ok, name, info });
  console.log(`${ok ? 'PASS' : 'FAIL'}  ${name}${info ? '  — ' + info : ''}`);
}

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
const snap = () => page.evaluate(() => window.__APEX__.snapshot());
const ev = (fn, arg) => page.evaluate(fn, arg);
const wait = (ms) => page.waitForTimeout(ms);
const shot = async (name) => { await page.screenshot({ path: path.join(OUT, name + '.png') }); };
const until = (pred, arg = null, timeout = 12000) => page.waitForFunction(pred, arg, { timeout, polling: 50 });
const advanceSim = async (seconds, timeout = 25000) => {
  const t0 = (await snap()).sessionTimeSec;
  return until(({ t0, seconds }) => window.__APEX__.snapshot().sessionTimeSec >= t0 + seconds, { t0, seconds }, timeout).then(() => true).catch(() => false);
};
const glassMetrics = () => ev(() => {
  const models = document.querySelector('.models');
  const glass = document.querySelector('.selection-glass');
  const active = document.querySelector('.models [aria-pressed="true"]');
  const gr = glass.getBoundingClientRect();
  const ar = active.getBoundingClientRect();
  const cs = getComputedStyle(glass);
  return {
    slot: models.style.getPropertyValue('--slot'),
    diff: Math.abs((gr.x + gr.width / 2) - (ar.x + ar.width / 2)),
    transform: cs.transform,
    transition: cs.transitionProperty,
    duration: parseFloat(cs.transitionDuration) || 0,
  };
});
const waitGlassAligned = (slot, timeout = 8000) => until((slot) => {
  const models = document.querySelector('.models');
  if (models.style.getPropertyValue('--slot') !== slot) return false;
  const glass = document.querySelector('.selection-glass').getBoundingClientRect();
  const active = document.querySelector('.models [aria-pressed="true"]').getBoundingClientRect();
  return Math.abs((glass.x + glass.width / 2) - (active.x + active.width / 2)) < 12;
}, slot, timeout).then(() => true).catch(() => false);

await page.goto(base + '?quality=low', { waitUntil: 'load' });
await until(() => !!window.__APEX__, null, 60000);
await until(() => { const b = document.getElementById('boot-screen'); return !b || b.classList.contains('is-hidden'); }, null, 60000);
await wait(1400);

/* =============================== MENU =============================== */
console.log('\n--- Menu / garage ---');
let s = await snap();
check('boots into garage (menu) with default Aventador', s.phase === 'menu' && s.carId === 'aventador' && s.paintHex === '#0099dc', `${s.phase}/${s.carId}/${s.paintHex}`);
check('garage start button visible', await page.locator('.launch .start').isVisible());
check('9 zones / 9000 m cycle exposed by world', await ev(() => { const w = window.__APEX__.world; return w.zones.length === 9 && w.road.cycleLength === 9000; }));
const schedule = await ev(() => {
  const r = window.__APEX__.world.road;
  const zones = [];
  for (let i = 0; i < 9; i++) { const e = r.environmentAt(i * 1000 + 500); zones.push({ i: e.zoneIndex, season: e.season, biome: e.biome, name: e.zoneName }); }
  const samples = [0, 500, 4500, 8999, 9000, 13500, 18000].map((s) => {
    const e = r.environmentAt(s);
    return { s, season: e.season, biome: e.biome, zoneIndex: e.zoneIndex, cycleIndex: e.cycleIndex };
  });
  return { zones, samples, wrap: r.environmentAt(9000 + 500), start: r.environmentAt(160) };
});
const expectedBiomes = ['plains', 'mountain', 'plains', 'plains', 'mountain', 'desert', 'plains', 'mountain', 'desert'];
check('9-zone route schedule keeps biomes cycling in a manual spring season', schedule.zones.every((z, i) => z.i === i && z.season === 'spring' && z.biome === expectedBiomes[i]) && new Set(schedule.zones.map((z) => z.biome)).size === 3, schedule.zones.map((z) => `${z.season}/${z.biome}/${z.name}`).join(' | '));
check('route wraps infinitely to zone 1 after 9000 m', schedule.wrap.zoneIndex === 0 && schedule.wrap.cycleIndex === 1 && schedule.wrap.season === 'spring' && schedule.wrap.biome === 'plains', `cycleIndex=${schedule.wrap.cycleIndex} zone=${schedule.wrap.zoneName}`);
check('season stays constant across mileage including the 9 km wrap', schedule.samples.every((z) => z.season === 'spring') && schedule.samples.find((z) => z.s === 9000).cycleIndex === 1 && schedule.samples.find((z) => z.s === 18000).cycleIndex === 2, schedule.samples.map((z) => `${z.s}:${z.season}/${z.biome}#${z.zoneIndex}c${z.cycleIndex}`).join(' | '));
check('start position reports spring plains & sensible progress', schedule.start.zoneIndex === 0 && schedule.start.season === 'spring' && schedule.start.progress > 0.14 && schedule.start.progress < 0.18, `progress=${schedule.start.progress.toFixed(2)} next=${schedule.start.nextZoneIn}`);

const keys = page.locator('.shortcuts .guide');
check('key guide initially folded',!(await keys.isVisible()));
await page.mouse.move(W/2,H-3);
await keys.waitFor({state:'visible'});
check('bottom edge reveals key guide',await keys.isVisible());
await page.mouse.move(W/2,H/2);
await keys.waitFor({state:'hidden'});
check('guide retracts after pointer leaves',!(await keys.isVisible()));
const glassInit = await glassMetrics();
check('garage selection glass starts on Aventador with a sliding transform transition', glassInit.slot === '0' && glassInit.diff < 12 && /transform/.test(glassInit.transition) && glassInit.duration > 0.1, `slot=${glassInit.slot} diff=${glassInit.diff.toFixed(1)}px transition=${glassInit.transition} ${glassInit.duration}s`);
await page.click('.models .huayra');
await until(() => window.__APEX__.snapshot().carId === 'huayra');
const huayraSlideOk = await waitGlassAligned('1');
await wait(250);
s = await snap();
const huayraSlide = await glassMetrics();
check('selecting Huayra updates preview + state', s.carId === 'huayra' && s.paintHex === '#202e40' && (await page.locator('.garage h1').textContent()) === 'HUAYRA R', `${s.carId}/${s.paintHex}`);
check('garage selection glass slides to Huayra', huayraSlideOk && huayraSlide.slot === '1' && huayraSlide.diff < 12 && /transform/.test(huayraSlide.transition), `slot=${huayraSlide.slot} diff=${huayraSlide.diff.toFixed(1)}px ${huayraSlide.transform}`);
await page.click('.paints .paint2');
await until(() => window.__APEX__.snapshot().paintHex === '#6a2bd8');
s = await snap();
check('paint swatch updates Huayra to Viola', s.carId === 'huayra' && s.paintHex === '#6a2bd8', s.paintHex);
const accent = await ev(() => getComputedStyle(document.getElementById('ui-root')).getPropertyValue('--accent').trim());
check('CSS accent follows selected car', accent.toLowerCase() === '#59d8ff', accent);
await shot('func-01-menu-huayra');

await page.click('.models .veyron');
await until(() => window.__APEX__.snapshot().carId === 'veyron');
const veyronSlideOk = await waitGlassAligned('2');
await wait(250);
s = await snap();
const veyronSlide = await glassMetrics();
check('selecting Veyron updates preview + state', s.carId === 'veyron' && s.paintHex === '#006ad7', `${s.carId}/${s.paintHex}`);
check('garage selection glass slides from Huayra to Veyron', veyronSlideOk && veyronSlide.slot === '2' && veyronSlide.diff < 12, `slot=${veyronSlide.slot} diff=${veyronSlide.diff.toFixed(1)}px ${veyronSlide.transform}`);
await shot('func-02-menu-veyron');

await page.click('.help');
await until(() => document.getElementById('ui-root').classList.contains('help-open'));
check('help sheet opens with guide', await ev(() => document.getElementById('ui-root').classList.contains('help-open') && document.querySelector('.sheet h2').textContent === '驾驶指南'));
await page.keyboard.press('Escape');
await until(() => !document.getElementById('ui-root').classList.contains('help-open'));
check('Escape closes help sheet', await ev(() => !document.getElementById('ui-root').classList.contains('help-open')));

await page.click('.models .aventador');
await until(() => window.__APEX__.snapshot().carId === 'aventador');
await page.click('.paints .paint0');
await until(() => window.__APEX__.snapshot().paintHex === '#0099dc');
const backSlideOk = await waitGlassAligned('0');
const backSlide = await glassMetrics();
check('garage selection glass returns to Aventador', backSlideOk && backSlide.slot === '0' && backSlide.diff < 12, `slot=${backSlide.slot} diff=${backSlide.diff.toFixed(1)}px ${backSlide.transform}`);
await wait(250);

/* =============================== START =============================== */
console.log('\n--- Start driving ---');
await page.evaluate(() => {
  const label=document.querySelector('.toast');
  window.zoneEntrySeen=false;
  const observer=new MutationObserver(()=>{
    if(label.classList.contains('visible') && label.textContent.includes('花海平原')){
      window.zoneEntrySeen=true;
      observer.disconnect();
    }
  });
  observer.observe(label,{attributes:true,childList:true,subtree:true});
});
await page.click('.launch .start');
await until(() => window.__APEX__.snapshot().phase === 'driving');
await until(() => { const cs = getComputedStyle(document.querySelector('.hud')); return cs.visibility === 'visible' && parseFloat(cs.opacity) > 0.85; });
await wait(500);
s = await snap();
check('start button begins driving', s.phase === 'driving' && s.cameraMode === 'chase' && s.carId === 'aventador' && s.speedKmh < 0.5, `${s.phase}/${s.carId}/${s.cameraMode}/v=${s.speedKmh.toFixed(2)}`);
check('transparent right-hand instrument and no telemetry panel', await ev(()=>{
  const dial=document.querySelector('.instruments');
  return dial.getBoundingClientRect().left>innerWidth/2 && getComputedStyle(dial).backgroundColor==='rgba(0, 0, 0, 0)' && !document.querySelector('.telemetry');
}));
check('HUD visible after start', await page.locator('.hud .instruments').isVisible());
check('temporary zone label shows first zone', (await page.locator('.journey b').textContent()).includes('花海平原'), await page.locator('.journey b').textContent());
check('zone entry toast shown on start', await ev(() => window.zoneEntrySeen), await page.locator('.toast b').textContent());

/* =============================== KEYBOARD =============================== */
console.log('\n--- Keyboard driving, nitro, steering, brake ---');
await page.keyboard.down('w');
await until(() => window.__APEX__.snapshot().speedKmh > 45, null, 25000);
s = await snap();
check('W accelerates the car', s.speedKmh > 45 && s.throttle > 0.3 && s.rpm > 950, `speed=${s.speedKmh.toFixed(1)} km/h gear=${s.gear} rpm=${s.rpm.toFixed(0)} throttle=${s.throttle.toFixed(2)}`);
const live = await ev(() => ({
  physics:window.__APEX__.snapshot(),
  speed:document.querySelector('.speed b').textContent,
  gear:document.querySelector('.gear b').textContent
}));
check('HUD speed + gear mirror physics',live.speed===String(Math.round(live.physics.speedKmh)) && live.gear===String(live.physics.gear), 'HUD '+live.speed+' km/h / gear '+live.gear);
const speedBeforeBoost = s.speedKmh;
await page.keyboard.down('Shift');
const boosted = await until(() => window.__APEX__.snapshot().boosting === true, null, 6000).then(() => true).catch(() => false);
s = await snap();
check('Shift engages nitro boost', boosted && s.boosting && s.boost < 0.995, `boosting=${s.boosting} reserve=${s.boost.toFixed(2)} speed=${s.speedKmh.toFixed(1)} (was ${speedBeforeBoost.toFixed(1)})`);
await wait(600);
await shot('func-03-driving-boost');
await page.keyboard.up('Shift');
await wait(200);

// Steering right — hold until measurable lateral movement
const latA = (await snap()).lateral;
await page.keyboard.down('d');
const steeredRight = await until(({ latA }) => { const q = window.__APEX__.snapshot(); return q.steer > 0.3 && q.lateral > latA + 0.45; }, { latA }, 15000).then(() => true).catch(() => false);
s = await snap();
await page.keyboard.up('d');
check('D steers right (positive lateral)', steeredRight && s.steer > 0.2 && s.lateral > latA + 0.4, `steer=${s.steer.toFixed(2)} lateral=${latA.toFixed(2)}→${s.lateral.toFixed(2)}`);
// Sticky steering: releasing the key keeps the steering angle held until neutralised or countered.
const steerRelease = s.steer;
const latRelease = s.lateral;
const heldAfterRelease = await advanceSim(0.35, 20000);
const heldSnap = await snap();
check('releasing D keeps steering held', heldAfterRelease && heldSnap.steer > Math.max(0.25, steerRelease - 0.05) && heldSnap.lateral > latRelease - 0.05, `steer=${steerRelease.toFixed(2)}→${heldSnap.steer.toFixed(2)} lateral=${latRelease.toFixed(2)}→${heldSnap.lateral.toFixed(2)}`);
// Both A+D together recentre steering to neutral.
await page.keyboard.down('a');
await page.keyboard.down('d');
const neutralOk = await until(() => Math.abs(window.__APEX__.snapshot().steer) < 0.05, null, 15000).then(() => true).catch(() => false);
s = await snap();
await page.keyboard.up('a');
await page.keyboard.up('d');
check('holding A+D recenters steering to neutral', neutralOk && Math.abs(s.steer) < 0.08, `steer=${s.steer.toFixed(3)}`);
const neutralHeld = await advanceSim(0.3, 20000);
const neutralSnap = await snap();
check('releasing A+D leaves steering neutral', neutralHeld && Math.abs(neutralSnap.steer) < 0.08, `steer=${neutralSnap.steer.toFixed(3)}`);
// Steering left from neutral
const latB = neutralSnap.lateral;
await page.keyboard.down('a');
const steeredLeft = await until(({ latB }) => { const q = window.__APEX__.snapshot(); return q.steer < -0.3 && q.lateral < latB - 0.35; }, { latB }, 15000).then(() => true).catch(() => false);
s = await snap();
await page.keyboard.up('a');
check('A steers left (negative lateral direction)', steeredLeft && s.steer < -0.2 && s.lateral < latB - 0.25, `steer=${s.steer.toFixed(2)} lateral=${latB.toFixed(2)}→${s.lateral.toFixed(2)}`);
// Recenter again so the car is stable for the brake and slide checks.
await page.keyboard.down('a');
await page.keyboard.down('d');
await until(() => Math.abs(window.__APEX__.snapshot().steer) < 0.05, null, 15000).catch(() => {});
await page.keyboard.up('a');
await page.keyboard.up('d');

// Brake
await page.keyboard.up('w');
const speedBeforeBrake = (await snap()).speedKmh;
await page.keyboard.down('s');
const braked = await until(({ sp }) => { const q = window.__APEX__.snapshot(); return q.brake > 0.3 && q.speedKmh < sp - 12; }, { sp: speedBeforeBrake }, 9000).then(() => true).catch(() => false);
s = await snap();
await page.keyboard.up('s');
check('S brakes the car', braked && s.brake > 0.25 && s.speedKmh < speedBeforeBrake - 10, `speed ${speedBeforeBrake.toFixed(1)}→${s.speedKmh.toFixed(1)} brake=${s.brake.toFixed(2)}`);

/* =============================== HANDBRAKE SLIDE =============================== */
console.log('\n--- Handbrake slide effect & recovery ---');
await ev(() => { const A = window.__APEX__; A.setFrozen(false); A.teleport(160, 110); });
await page.keyboard.down('w');
await page.keyboard.down('d');
const steerReady = await until(() => window.__APEX__.snapshot().steer > 0.35, null, 15000).then(() => true).catch(() => false);
const preSlide = await snap();
await page.keyboard.down('Space');
const slideOk = await until((pre) => {
  const q = window.__APEX__.snapshot();
  return q.wheelSlip > pre.wheelSlip + 0.3 && Math.abs(q.yawOffset) > Math.abs(pre.yawOffset) + 0.12;
}, preSlide, 20000).then(() => true).catch(() => false);
const slid = await snap();
check('Space handbrake with steering produces slide effect (slip + yaw)', steerReady && slideOk && slid.wheelSlip > preSlide.wheelSlip + 0.25 && Math.abs(slid.yawOffset) > Math.abs(preSlide.yawOffset) + 0.1 && !slid.offRoad, `slip ${preSlide.wheelSlip.toFixed(2)}→${slid.wheelSlip.toFixed(2)} yaw ${preSlide.yawOffset.toFixed(3)}→${slid.yawOffset.toFixed(3)} steer=${slid.steer.toFixed(2)} lateral=${slid.lateral.toFixed(2)} offRoad=${slid.offRoad}`);
await page.keyboard.up('Space');
await page.keyboard.up('d');
await page.keyboard.down('a');
await page.keyboard.down('d');
const slideNeutral = await until(() => Math.abs(window.__APEX__.snapshot().steer) < 0.05, null, 15000).then(() => true).catch(() => false);
const recoveredOk = await until((slid) => {
  const q = window.__APEX__.snapshot();
  return q.wheelSlip < Math.min(0.3, slid.wheelSlip * 0.45) && Math.abs(q.slipAngle) < Math.max(0.08, Math.abs(slid.slipAngle) * 0.5);
}, slid, 20000).then(() => true).catch(() => false);
const recovered = await snap();
await page.keyboard.up('a');
await page.keyboard.up('d');
await page.keyboard.up('w');
check('releasing handbrake recovers slip and yaw', slideNeutral && recoveredOk && recovered.wheelSlip < slid.wheelSlip * 0.6 && Math.abs(recovered.slipAngle) < Math.max(0.1, Math.abs(slid.slipAngle) * 0.6), `slip ${slid.wheelSlip.toFixed(2)}→${recovered.wheelSlip.toFixed(2)} yaw ${slid.yawOffset.toFixed(3)}→${recovered.yawOffset.toFixed(3)} steer=${recovered.steer.toFixed(3)}`);

/* =============================== CAMERAS =============================== */
console.log('\n--- Camera switching ---');
const camSeq = [];
for (const expected of ['hood', 'cockpit', 'cinematic', 'chase']) {
  await page.keyboard.press('c');
  const ok = await until((m) => window.__APEX__.snapshot().cameraMode === m, expected, 4000).then(() => true).catch(() => false);
  camSeq.push(ok ? expected : (await snap()).cameraMode);
}
check('C cycles chase→hood→cockpit→cinematic→chase', camSeq.join(',') === 'hood,cockpit,cinematic,chase', camSeq.join(' → '));
await page.keyboard.press('3');
await until(() => window.__APEX__.snapshot().cameraMode === 'cockpit');
await until(() => document.querySelector('.cycle b').textContent === '座舱视角');
await wait(700);
s = await snap();
check('key 3 jumps to cockpit view + HUD chip', s.cameraMode === 'cockpit' && (await page.locator('.cycle b').textContent()) === '座舱视角', `${s.cameraMode}/${await page.locator('.cycle b').textContent()}`);
await shot('func-04-cockpit');
await page.keyboard.press('4');
await until(() => window.__APEX__.snapshot().cameraMode === 'cinematic');
await until(() => document.querySelector('.cycle b').textContent === '航拍视角');
check('key 4 selects drone/cinematic view', (await snap()).cameraMode === 'cinematic');
await page.keyboard.press('2');
await until(() => window.__APEX__.snapshot().cameraMode === 'hood');
check('key 2 selects hood view', (await snap()).cameraMode === 'hood');
await page.keyboard.press('1');
await until(() => window.__APEX__.snapshot().cameraMode === 'chase');
check('key 1 returns to chase view', (await snap()).cameraMode === 'chase');

/* =============================== GEARBOX / M =============================== */
console.log('\n--- Automatic gearbox / removed manual UI ---');
check('manual gearbox UI and paddle controls are absent', await ev(() => !document.querySelector('.trans') && !document.querySelector('.dial .up') && !document.querySelector('.dial .down') && !document.getElementById('ui-root').classList.contains('manual')));
await ev(() => window.__APEX__.setFrozen(true));
const beforeM = await snap();
await page.keyboard.press('m');
await wait(350);
const afterM = await snap();
const gearModeHud = await ev(() => document.querySelector('.gear span').textContent);
check('M does nothing (stays automatic, gear and position unchanged)', beforeM.transmission === 'auto' && afterM.transmission === 'auto' && afterM.gear === beforeM.gear && Math.abs(afterM.s - beforeM.s) < 0.05 && gearModeHud === 'D', `trans ${beforeM.transmission}→${afterM.transmission} gear ${beforeM.gear}→${afterM.gear} hud=${gearModeHud}`);
await ev(() => { const A = window.__APEX__; A.setFrozen(false); A.teleport(160, 0); A.simulate(6, 'throttle', { throttle: 1 }); A.setFrozen(true); });
s = await snap();
check('automatic gearbox upshifts through gears at WOT', s.transmission === 'auto' && s.gear >= 3 && s.gear <= 7 && s.rpm > 950, `trans=${s.transmission} gear=${s.gear} speed=${s.speedKmh.toFixed(0)} rpm=${s.rpm.toFixed(0)}`);

/* =============================== SEASONS =============================== */
console.log('\n--- Seasons (Q/E) and route biomes ---');
const seasonSteps = [];
for (const [key, expected, expectedHud] of [['e', 'summer', '夏季'], ['e', 'autumn', '秋季'], ['e', 'winter', '冬季'], ['e', 'spring', '春季'], ['q', 'winter', '冬季'], ['q', 'autumn', '秋季'], ['q', 'summer', '夏季'], ['q', 'spring', '春季']]) {
  await page.keyboard.press(key);
  const ok = await until((m) => window.__APEX__.snapshot().season === m, expected, 4000).then(() => true).catch(() => false);
  const q = await snap();
  const hud = await page.locator('.season b').textContent();
  seasonSteps.push({ key, ok, expected, expectedHud, season: q.season, hud, zone: q.zoneName, gear: q.gear, transmission: q.transmission });
}
check('E cycles all four seasons and Q cycles back', seasonSteps.every((x) => x.ok && x.season === x.expected && x.hud === x.expectedHud && x.zone.startsWith(x.expectedHud[0])), seasonSteps.map((x) => `${x.key}:${x.season}/${x.hud}/${x.zone}`).join(' | '));
check('Q/E change season without changing gear or gearbox mode', seasonSteps.every((x) => x.gear === seasonSteps[0].gear && x.transmission === 'auto'), `gear=${seasonSteps[0].gear} trans=auto`);
await page.keyboard.press('e');
await until(() => window.__APEX__.snapshot().season === 'summer');
const mileageSeason = await ev(() => {
  const r = window.__APEX__.world.road;
  const samples = [0, 500, 4500, 8999, 9000, 13500, 18000].map((s) => { const e = r.environmentAt(s); return { s, season: e.season, biome: e.biome, zoneIndex: e.zoneIndex, cycleIndex: e.cycleIndex }; });
  const biomes = [0, 1, 2, 3, 4, 5, 6, 7, 8].map((i) => r.environmentAt(i * 1000 + 500).biome);
  return { samples, biomes, zoneSeasons: r.zones.map((z) => z.season) };
});
check('manual season persists across mileage and the 9 km wrap (no mileage-driven change)', mileageSeason.samples.every((x) => x.season === 'summer') && mileageSeason.samples.find((x) => x.s === 9000).cycleIndex === 1 && mileageSeason.samples.find((x) => x.s === 18000).cycleIndex === 2 && mileageSeason.zoneSeasons.every((x) => x === 'summer'), mileageSeason.samples.map((z) => `${z.s}:${z.season}/${z.biome}#${z.zoneIndex}c${z.cycleIndex}`).join(' | '));
check('all three biomes remain on the 9-zone route after a season change', ['plains', 'mountain', 'desert'].every((b) => mileageSeason.biomes.includes(b)) && mileageSeason.biomes.join(',') === expectedBiomes.join(','), mileageSeason.biomes.join(','));

/* =============================== SMART DRIVE =============================== */
console.log('\n--- Smart drive (F) ---');
await ev(() => { const A = window.__APEX__; A.setFrozen(false); A.teleport(160, 0); });
await page.keyboard.press('f');
await until(() => window.__APEX__.snapshot().smartDrive === true);
await wait(450);
s = await snap();
check('F engages smart drive; gearbox effective AUTO', s.smartDrive === true && s.transmission === 'auto' && s.smartStatus.length > 0, `smart=${s.smartDrive} trans=${s.transmission} status=${s.smartStatus}`);
check('smart dial state and assist control active', await ev(() => { const root = document.getElementById('ui-root'); return root.classList.contains('smart-on') && document.querySelector('.assist').getAttribute('aria-pressed') === 'true'; }));
await until(() => window.__APEX__.snapshot().speedKmh > 25, null, 30000).catch(() => {});
await wait(600);
const smart1 = await snap();
check('smart drive accelerates from rest & holds lane', smart1.speedKmh > 25 && Math.abs(smart1.lateral) < 2.2, `speed=${smart1.speedKmh.toFixed(0)} lateral=${smart1.lateral.toFixed(2)} status=${smart1.smartStatus}`);
const sp0 = smart1.speedKmh;
await page.keyboard.down('s');
await wait(700);
await page.keyboard.up('s');
const smart2 = await snap();
check('holding brake while smart drive is on keeps AI in control', smart2.smartDrive && smart2.speedKmh > 20 && smart2.smartStatus.length > 0, `speed=${sp0.toFixed(0)}→${smart2.speedKmh.toFixed(0)} status=${smart2.smartStatus}`);
await shot('func-05-smart-drive');
const sim = await ev(() => { const A = window.__APEX__; A.setFrozen(false); const r = A.simulate(260, 'smart'); A.setFrozen(true); return r; });
check('smart drive covers a full 9-zone loop on the real road', sim.nan === false && sim.offRoadSteps === 0 && sim.zonesVisited.length === 9 && sim.cyclesCompleted >= 1 && sim.maxAbsLateral < 4.2, `s=${sim.s.toFixed(0)}m odo=${sim.odometerM.toFixed(0)}m zones=${sim.zonesVisited.length} maxLat=${sim.maxAbsLateral.toFixed(2)} offRoadSteps=${sim.offRoadSteps} cycles=${sim.cyclesCompleted} speed=${sim.minSpeedKmh.toFixed(0)}–${sim.maxSpeedKmh.toFixed(0)} status=${sim.smartStatus}`);
const loopSnap = await snap();
const loopBiomes = await ev((zones) => zones.map((z) => window.__APEX__.world.road.environmentAt(z * 1000 + 500).biome), sim.zonesVisited);
check('full-loop smart drive crosses 9 km with season unchanged and all biomes reached', sim.cyclesCompleted >= 1 && loopSnap.season === 'summer' && loopSnap.zoneIndex === sim.zoneIndex && ['plains', 'mountain', 'desert'].every((b) => loopBiomes.includes(b)), `cycle=${sim.cyclesCompleted} season=${loopSnap.season} biomes=${[...new Set(loopBiomes)].join(',')}`);
await page.keyboard.press('f');
await until(() => window.__APEX__.snapshot().smartDrive === false);
await until(() => document.getElementById('ui-root').classList.contains('smart-on') === false);
s = await snap();
check('F again disengages smart drive and keeps automatic gearbox', s.smartDrive === false && s.transmission === 'auto', `smart=${s.smartDrive} trans=${s.transmission}`);

/* =============================== RESET / OFFROAD =============================== */
console.log('\n--- Reset to road / off-road ---');
await ev(() => { const A = window.__APEX__; A.setFrozen(false); A.simulate(2.6, 'throttle', { throttle: 0.8, steer: 1 }); A.setFrozen(true); });
await wait(200);
s = await snap();
const latOff = s.lateral;
await page.keyboard.press('r');
const resetOk = await until(() => Math.abs(window.__APEX__.snapshot().lateral) < 0.35, null, 4000).then(() => true).catch(() => false);
await wait(150);
s = await snap();
check('R resets an off-line car back to the road surface', latOff > 0.6 && resetOk && Math.abs(s.lateral) < 0.35, `lateral ${latOff.toFixed(2)}→${s.lateral.toFixed(2)}`);
check('reset toast shown', (await page.locator('.notice').textContent()).includes('复位'), await page.locator('.notice').textContent());

/* =============================== PAUSE / SETTINGS =============================== */
console.log('\n--- Pause / quality / sound / restart / exit ---');
await page.keyboard.press('Escape');
await until(() => window.__APEX__.snapshot().phase === 'paused');
await until(() => { const el = document.querySelector('.shade'); const cs = getComputedStyle(el); return cs.visibility === 'visible' && parseFloat(cs.opacity) > 0.8; });
await wait(250);
s = await snap();
check('Escape pauses the game', s.phase === 'paused');
const pauseInfo = await ev(() => ({ cls: document.getElementById('ui-root').className, active: document.activeElement?.className || '', tag: document.activeElement?.tagName || '' }));
check('pause sheet visible + focused resume', pauseInfo.cls.includes('phase-paused') && pauseInfo.active.includes('resume'), `${pauseInfo.tag}.${pauseInfo.active}`);
await shot('func-06-pause');
await page.keyboard.press('Escape');
await until(() => window.__APEX__.snapshot().phase === 'driving');
check('Escape resumes even with resume button focused', (await snap()).phase === 'driving');
await page.click('.hud .stop');
await until(() => window.__APEX__.snapshot().phase === 'paused');
check('HUD pause button pauses', (await snap()).phase === 'paused');
await page.click('.sheet .settings .medium');
await until(() => window.__APEX__.snapshot().quality === 'medium', null, 6000);
await wait(300);
check('pause quality selector switches quality', (await snap()).quality === 'medium' && await ev(() => document.querySelector('.sheet .settings .medium').getAttribute('aria-pressed') === 'true'), (await snap()).quality);
await page.click('.sheet .settings .low');
await until(() => window.__APEX__.snapshot().quality === 'low', null, 6000);
check('quality can be switched back to low', (await snap()).quality === 'low');
const muteBefore = (await snap()).muted;
await page.click('.sheet .volume');
await wait(700);
const muteAfter = (await snap()).muted;
if (muteAfter === muteBefore) {
  console.log('DEBUG mute click:', JSON.stringify(await ev(() => {
    const el = document.querySelector('.sheet .volume'); const r = el.getBoundingClientRect();
    const at = document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2);
    return { rect: r.toJSON(), at: at ? at.tagName + '.' + at.className : null, phase: window.__APEX__.snapshot().phase, active: document.activeElement?.className };
  })));
}
check('pause sound button toggles mute', muteAfter === !muteBefore, `muted=${muteAfter}`);
if (muteAfter !== muteBefore) {
  await page.click('.sheet .volume');
  await wait(500);
} else {
  await ev(() => document.querySelector('.sheet .volume').click());
  await wait(400);
}
await page.click('.sheet .restart');
await until(() => { const q = window.__APEX__.snapshot(); return q.phase === 'driving' && q.odometerM < 2; }, null, 6000);
await wait(250);
s = await snap();
check('restart resets the drive (speed 0, odometer 0, chase view)', s.phase === 'driving' && s.speedKmh < 0.5 && s.odometerM < 2 && s.cameraMode === 'chase' && s.smartDrive === false, `${s.phase} v=${s.speedKmh.toFixed(2)} odo=${s.odometerM.toFixed(1)} cam=${s.cameraMode}`);
await page.keyboard.press('Escape');
await until(() => window.__APEX__.snapshot().phase === 'paused');
await page.click('.sheet .exit');
await until(() => window.__APEX__.snapshot().phase === 'menu');
await until(() => { const cs = getComputedStyle(document.querySelector('.garage')); return cs.visibility === 'visible' && parseFloat(cs.opacity) > 0.85; });
await wait(300);
s = await snap();
check('exit returns to garage with selection preserved', s.phase === 'menu' && s.carId === 'aventador' && await page.locator('.launch .start').isVisible(), `${s.phase}/${s.carId}`);
await ev(() => { if (document.activeElement instanceof HTMLElement) document.activeElement.blur(); });
await page.keyboard.press('Enter');
await until(() => window.__APEX__.snapshot().phase === 'driving', null, 6000);
check('Enter starts a drive from the garage', (await snap()).phase === 'driving', (await snap()).phase);

/* =============================== ALL CARS SMART LOOP =============================== */
console.log('\n--- All three cars: smart-drive full loop + automatic gearbox ---');
for (const [carId, paint, label] of [['aventador', '#ff6a12', 'Aventador'], ['huayra', '#1c4fd8', 'Huayra'], ['veyron', '#b3101a', 'Veyron']]) {
  const r = await ev(({ carId, paint }) => {
    const A = window.__APEX__;
    A.exitToMenu();
    A.start(carId, paint, 'chase');
    A.setFrozen(false);
    const sim = A.simulate(270, 'smart');
    A.setFrozen(true);
    return { sim, snap: A.snapshot() };
  }, { carId, paint });
  await wait(500);
  const hud = await snap();
  check(`${label}: smart drive completes ≥1 full loop without leaving asphalt`, r.sim.nan === false && r.sim.offRoadSteps === 0 && r.sim.zonesVisited.length === 9 && r.sim.cyclesCompleted >= 1 && r.sim.maxAbsLateral < 4.2, `odo=${r.sim.odometerM.toFixed(0)}m zones=${r.sim.zonesVisited.length} maxLat=${r.sim.maxAbsLateral.toFixed(2)}m offRoad=${r.sim.offRoadSteps} speed=${r.sim.minSpeedKmh.toFixed(0)}–${r.sim.maxSpeedKmh.toFixed(0)} status=${r.sim.smartStatus}`);
  check(`${label}: HUD reflects selected car & active smart mode`, hud.carId === carId && hud.smartDrive === true && hud.gear >= 3 && hud.gear <= 7 && hud.zoneName === r.snap.zoneName, `${hud.carId} gear=${hud.gear} speed=${hud.speedKmh.toFixed(0)} zone=${hud.zoneName}`);

  const auto = await ev(({ carId, paint }) => {
    const A = window.__APEX__;
    A.exitToMenu();
    A.start(carId, paint, 'chase');
    A.setFrozen(false);
    A.teleport(160, 0);
    const sim = A.simulate(6, 'throttle', { throttle: 1 });
    A.setFrozen(true);
    return { sim, snap: A.snapshot() };
  }, { carId, paint });
  await wait(400);
  check(`${label}: automatic gearbox upshifts through gears at WOT`, auto.sim.nan === false && auto.sim.transmission === 'auto' && auto.sim.gear >= 3 && auto.sim.gear <= 7 && auto.snap.transmission === 'auto' && auto.snap.gear >= 3 && auto.sim.rpm > 950, `gear=${auto.sim.gear} trans=${auto.sim.transmission} rpm=${auto.sim.rpm.toFixed(0)} speed=${auto.snap.speedKmh.toFixed(0)} km/h`);
}
await ev(() => window.__APEX__.exitToMenu());
await wait(700);

/* =============================== MOBILE / TOUCH =============================== */
console.log('\n--- Mobile landscape + touch controls ---');
await page.setViewportSize({ width: 844, height: 390 });
await wait(900);
check('narrow viewport switches UI into coarse/touch layout', await ev(() => document.getElementById('ui-root').classList.contains('coarse')));
await shot('func-07-mobile-menu');
await page.click('.launch .start');
await until(() => window.__APEX__.snapshot().phase === 'driving', null, 6000);
await ev(() => window.__APEX__.setFrozen(false));
await until(() => { const el = document.querySelector('.touch .throttle'); return el && getComputedStyle(el.parentElement).display !== 'none'; }, null, 4000);
await wait(400);
const touchLayout = await ev(() => {
  const vw = window.innerWidth, vh = window.innerHeight;
  const out = {};
  for (const c of ['steerLeft', 'steerRight', 'throttle', 'brake', 'boost']) {
    const el = document.querySelector('.touch .' + c);
    const r = el.getBoundingClientRect();
    out[c] = { x: r.x, y: r.y, w: r.width, h: r.height, inside: r.left >= 0 && r.top >= 0 && r.right <= vw && r.bottom <= vh };
  }
  return out;
});
const overlap = (a, b) => a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;
const tl = touchLayout;
check('all five touch controls visible inside the viewport', Object.values(tl).every((r) => r.inside && r.w >= 40 && r.h >= 36), JSON.stringify(tl));
check('touch controls do not overlap each other', !overlap(tl.brake, tl.boost) && !overlap(tl.brake, tl.throttle) && !overlap(tl.boost, tl.throttle) && !overlap(tl.steerLeft, tl.steerRight));
const throttleBox = await page.locator('.touch .throttle').boundingBox();
await page.mouse.move(throttleBox.x + throttleBox.width / 2, throttleBox.y + throttleBox.height / 2);
await page.mouse.down();
const touchAccel = await until(() => window.__APEX__.snapshot().speedKmh > 18, null, 15000).then(() => true).catch(() => false);
const heldClass = await ev(() => document.querySelector('.touch .throttle').classList.contains('held'));
await wait(500);
await shot('func-08-mobile-drive');
await page.mouse.up();
const speedAfterTouch = (await snap()).speedKmh;
check('holding on-screen throttle accelerates the car', touchAccel && heldClass && speedAfterTouch > 18, `speed=${speedAfterTouch.toFixed(1)} km/h held=${heldClass}`);
await wait(300);
check('releasing on-screen throttle clears held state', await ev(() => !document.querySelector('.touch .throttle').classList.contains('held')));

/* =============================== ERRORS =============================== */
console.log('\n--- Runtime errors / warnings ---');
const errorLogs = logs.filter((l) => l.startsWith('[error]') || l.startsWith('[pageerror]'));
check('no console errors or page errors during whole session', errorLogs.length === 0, errorLogs.slice(0, 6).join(' || '));
const warns = logs.filter((l) => l.startsWith('[warn]'));
if (warns.length) console.log('WARNINGS:\n' + warns.slice(0, 12).join('\n'));

console.log(`\n===== ${results.length - failures}/${results.length} checks passed =====`);
if (failures) console.log('FAILED: ' + results.filter((r) => !r.ok).map((r) => r.name).join(' | '));
await browser.close();
srv.close();
process.exit(failures ? 1 : 0);
