import type { AudioDriveState, AudioEngine } from './types';

/* ================================================================== */
/*  APEX INFINITE — procedural supercar audio (pure Web Audio)         */
/*                                                                     */
/*  Graph (built once in init(), updated per frame via AudioParams):   */
/*                                                                     */
/*   oscSaw  f        ─┐                                                */
/*   oscSub  f/2      ─┤                                               */
/*   oscSq   f        ─┼─► engineSum ─► shaper ─► lowpass ─► engineOut ─┐
/*   oscTri  2f (gain)─┤     ▲ LFO (f/4 → gain)      └► growl bp ──────┤
/*   oscFifth 1.5f    ─┘                                               │
/*   wind noise ─► bandpass ─► windGain ───────────────────────────────┤
/*   tyre noise ─► bandpass ─► tyreGain ───────────────────────────────┤
/*   offroad noise ─► lowpass ─► VCA(LFO 16 Hz) ─► offGain ────────────┤► driveBus ─┐
/*   boost noise ─► bandpass (whoosh) ─► boostWhooshGain ─┐            │           │
/*               └► highpass (hiss)   ─► boostHissGain ───┼► boostBus ─┘           │
/*   boostOsc 1.5f ─► highpass ─► boostToneGain ──────────┘                        │
/*   one-shots (click / backfire pop / start flourish) ──► sfxBus ─────────────────┤
/*                                                                                 ▼
/*                              master (volume × mute) ─► compressor ─► destination */
/* ================================================================== */

const CYLINDERS = 10; // V10-style firing frequency character
const MASTER_DEFAULT = 0.7;

/* ---------------------------- helpers ----------------------------- */
function clamp(v: number, lo: number, hi: number): number {
  return v < lo ? lo : v > hi ? hi : v;
}
function clamp01(v: number): number {
  return v < 0 ? 0 : v > 1 ? 1 : v;
}
function safeNum(v: unknown, fallback: number): number {
  return typeof v === 'number' && Number.isFinite(v) ? v : fallback;
}

interface Graph {
  ctx: AudioContext;
  master: GainNode;
  driveBus: GainNode;
  sfxBus: GainNode;
  noise: AudioBuffer;
  /* engine */
  oscSaw: OscillatorNode;
  oscSub: OscillatorNode;
  oscSq: OscillatorNode;
  oscTri: OscillatorNode;
  oscFifth: OscillatorNode;
  triGain: GainNode;
  fifthGain: GainNode;
  engineSum: GainNode;
  lfo: OscillatorNode;
  lfoDepth: GainNode;
  shaper: WaveShaperNode;
  lowpass: BiquadFilterNode;
  growl: BiquadFilterNode;
  growlGain: GainNode;
  engineOut: GainNode;
  /* ambience */
  windSrc: AudioBufferSourceNode;
  windFilter: BiquadFilterNode;
  windGain: GainNode;
  tyreSrc: AudioBufferSourceNode;
  tyreFilter: BiquadFilterNode;
  tyreGain: GainNode;
  offSrc: AudioBufferSourceNode;
  offFilter: BiquadFilterNode;
  offVca: GainNode;
  offLfo: OscillatorNode;
  offLfoDepth: GainNode;
  offGain: GainNode;
  /* boost */
  boostSrc: AudioBufferSourceNode;
  boostWhoosh: BiquadFilterNode;
  boostWhooshGain: GainNode;
  boostHiss: BiquadFilterNode;
  boostHissGain: GainNode;
  boostOsc: OscillatorNode;
  boostOscFilter: BiquadFilterNode;
  boostToneGain: GainNode;
  boostBus: GainNode;
}

function makeSaturationCurve(amount: number): Float32Array<ArrayBuffer> {
  const n = 2048;
  const curve = new Float32Array(new ArrayBuffer(n * 4));
  const norm = Math.tanh(amount * 1.35) || 1;
  for (let i = 0; i < n; i++) {
    const x = (i / (n - 1)) * 2 - 1;
    // asymmetric tanh → adds warm even harmonics on top of the odd ones
    curve[i] = Math.tanh(amount * x + 0.35 * amount * x * x) / norm;
  }
  return curve;
}

function makeNoiseBuffer(c: AudioContext): AudioBuffer {
  const length = Math.max(1, Math.floor(c.sampleRate * 2));
  const buf = c.createBuffer(1, length, c.sampleRate);
  const data = buf.getChannelData(0);
  for (let i = 0; i < length; i++) data[i] = Math.random() * 2 - 1;
  return buf;
}

/* ================================================================== */
/*  Factory                                                            */
/* ================================================================== */

export function createAudioEngine(): AudioEngine {
  let ctx: AudioContext | null = null;
  let g: Graph | null = null;
  let initPromise: Promise<void> | null = null;
  let disposed = false;
  let muted = false;
  let volume = MASTER_DEFAULT;

  /* smoothed JS-side values */
  let freqSm = 70;
  let flutterPhase = 0;

  /* ---------------------------------------------------------------- */
  /*  Graph construction                                              */
  /* ---------------------------------------------------------------- */

  function applyMaster(): void {
    if (!ctx || !g) return;
    try {
      const target = muted || disposed ? 0 : volume;
      g.master.gain.setTargetAtTime(target, ctx.currentTime, 0.035);
    } catch {
      /* ignore */
    }
  }

  function buildGraph(c: AudioContext): Graph {
    const now = c.currentTime;

    /* ---- master chain ---- */
    const master = c.createGain();
    master.gain.value = muted ? 0 : volume;
    const comp = c.createDynamicsCompressor();
    comp.threshold.value = -14;
    comp.knee.value = 16;
    comp.ratio.value = 5;
    comp.attack.value = 0.004;
    comp.release.value = 0.18;
    master.connect(comp);
    comp.connect(c.destination);

    const driveBus = c.createGain();
    driveBus.gain.value = 1;
    driveBus.connect(master);

    const sfxBus = c.createGain();
    sfxBus.gain.value = 0.9;
    sfxBus.connect(master);

    const noise = makeNoiseBuffer(c);

    /* ---- engine: layered oscillators ---- */
    const engineSum = c.createGain();
    engineSum.gain.value = 0.58;

    const oscSaw = c.createOscillator();
    oscSaw.type = 'sawtooth';
    oscSaw.frequency.value = 70;
    const sawGain = c.createGain();
    sawGain.gain.value = 0.4;
    oscSaw.connect(sawGain);
    sawGain.connect(engineSum);

    const oscSub = c.createOscillator();
    oscSub.type = 'sawtooth';
    oscSub.frequency.value = 35;
    const subGain = c.createGain();
    subGain.gain.value = 0.3;
    oscSub.connect(subGain);
    subGain.connect(engineSum);

    const oscSq = c.createOscillator();
    oscSq.type = 'square';
    oscSq.frequency.value = 70.6;
    oscSq.detune.value = 7;
    const sqGain = c.createGain();
    sqGain.gain.value = 0.2;
    oscSq.connect(sqGain);
    sqGain.connect(engineSum);

    const oscTri = c.createOscillator();
    oscTri.type = 'triangle';
    oscTri.frequency.value = 140;
    const triGain = c.createGain();
    triGain.gain.value = 0.12;
    oscTri.connect(triGain);
    triGain.connect(engineSum);

    const oscFifth = c.createOscillator();
    oscFifth.type = 'sawtooth';
    oscFifth.frequency.value = 105;
    const fifthGain = c.createGain();
    fifthGain.gain.value = 0.07;
    oscFifth.connect(fifthGain);
    fifthGain.connect(engineSum);

    // Low-frequency lumpiness (half/quarter-order throb)
    const lfo = c.createOscillator();
    lfo.type = 'sine';
    lfo.frequency.value = 17;
    const lfoDepth = c.createGain();
    lfoDepth.gain.value = 0.13;
    lfo.connect(lfoDepth);
    lfoDepth.connect(engineSum.gain);

    // Saturation → resonant low-pass → exhaust growl
    const shaper = c.createWaveShaper();
    shaper.curve = makeSaturationCurve(2.3);
    shaper.oversample = '2x';

    const lowpass = c.createBiquadFilter();
    lowpass.type = 'lowpass';
    lowpass.frequency.value = 320;
    lowpass.Q.value = 3.4;

    const engineOut = c.createGain();
    engineOut.gain.value = 0.0001;

    const growl = c.createBiquadFilter();
    growl.type = 'bandpass';
    growl.frequency.value = 220;
    growl.Q.value = 1.1;
    const growlGain = c.createGain();
    growlGain.gain.value = 0.25;

    engineSum.connect(shaper);
    shaper.connect(lowpass);
    lowpass.connect(engineOut);
    shaper.connect(growl);
    growl.connect(growlGain);
    growlGain.connect(engineOut);
    engineOut.connect(driveBus);

    /* ---- speed ambience: wind / tyre / off-road ---- */
    const windSrc = c.createBufferSource();
    windSrc.buffer = noise;
    windSrc.loop = true;
    const windFilter = c.createBiquadFilter();
    windFilter.type = 'bandpass';
    windFilter.frequency.value = 420;
    windFilter.Q.value = 0.6;
    const windGain = c.createGain();
    windGain.gain.value = 0.0001;
    windSrc.connect(windFilter);
    windFilter.connect(windGain);
    windGain.connect(driveBus);

    const tyreSrc = c.createBufferSource();
    tyreSrc.buffer = noise;
    tyreSrc.loop = true;
    tyreSrc.playbackRate.value = 0.83;
    const tyreFilter = c.createBiquadFilter();
    tyreFilter.type = 'bandpass';
    tyreFilter.frequency.value = 130;
    tyreFilter.Q.value = 1.05;
    const tyreGain = c.createGain();
    tyreGain.gain.value = 0.0001;
    tyreSrc.connect(tyreFilter);
    tyreFilter.connect(tyreGain);
    tyreGain.connect(driveBus);

    const offSrc = c.createBufferSource();
    offSrc.buffer = noise;
    offSrc.loop = true;
    offSrc.playbackRate.value = 0.37;
    const offFilter = c.createBiquadFilter();
    offFilter.type = 'lowpass';
    offFilter.frequency.value = 135;
    offFilter.Q.value = 1.2;
    const offVca = c.createGain();
    offVca.gain.value = 0.5;
    const offLfo = c.createOscillator();
    offLfo.type = 'sine';
    offLfo.frequency.value = 16;
    const offLfoDepth = c.createGain();
    offLfoDepth.gain.value = 0.42;
    offLfo.connect(offLfoDepth);
    offLfoDepth.connect(offVca.gain);
    const offGain = c.createGain();
    offGain.gain.value = 0.0001;
    offSrc.connect(offFilter);
    offFilter.connect(offVca);
    offVca.connect(offGain);
    offGain.connect(driveBus);

    /* ---- boost / nitro layer ---- */
    const boostBus = c.createGain();
    boostBus.gain.value = 0.0001;
    boostBus.connect(driveBus);

    const boostSrc = c.createBufferSource();
    boostSrc.buffer = noise;
    boostSrc.loop = true;
    boostSrc.playbackRate.value = 1.12;
    const boostWhoosh = c.createBiquadFilter();
    boostWhoosh.type = 'bandpass';
    boostWhoosh.frequency.value = 900;
    boostWhoosh.Q.value = 1.5;
    const boostWhooshGain = c.createGain();
    boostWhooshGain.gain.value = 0.55;
    boostSrc.connect(boostWhoosh);
    boostWhoosh.connect(boostWhooshGain);
    boostWhooshGain.connect(boostBus);

    const boostHiss = c.createBiquadFilter();
    boostHiss.type = 'highpass';
    boostHiss.frequency.value = 3400;
    boostHiss.Q.value = 0.7;
    const boostHissGain = c.createGain();
    boostHissGain.gain.value = 0.24;
    boostSrc.connect(boostHiss);
    boostHiss.connect(boostHissGain);
    boostHissGain.connect(boostBus);

    const boostOsc = c.createOscillator();
    boostOsc.type = 'sawtooth';
    boostOsc.frequency.value = 120;
    const boostOscFilter = c.createBiquadFilter();
    boostOscFilter.type = 'highpass';
    boostOscFilter.frequency.value = 420;
    const boostToneGain = c.createGain();
    boostToneGain.gain.value = 0.11;
    boostOsc.connect(boostOscFilter);
    boostOscFilter.connect(boostToneGain);
    boostToneGain.connect(boostBus);

    /* ---- start every continuous source ---- */
    oscSaw.start(now);
    oscSub.start(now);
    oscSq.start(now);
    oscTri.start(now);
    oscFifth.start(now);
    lfo.start(now);
    offLfo.start(now);
    boostOsc.start(now);
    windSrc.start(now);
    tyreSrc.start(now);
    offSrc.start(now);
    boostSrc.start(now);

    return {
      ctx: c,
      master,
      driveBus,
      sfxBus,
      noise,
      oscSaw,
      oscSub,
      oscSq,
      oscTri,
      oscFifth,
      triGain,
      fifthGain,
      engineSum,
      lfo,
      lfoDepth,
      shaper,
      lowpass,
      growl,
      growlGain,
      engineOut,
      windSrc,
      windFilter,
      windGain,
      tyreSrc,
      tyreFilter,
      tyreGain,
      offSrc,
      offFilter,
      offVca,
      offLfo,
      offLfoDepth,
      offGain,
      boostSrc,
      boostWhoosh,
      boostWhooshGain,
      boostHiss,
      boostHissGain,
      boostOsc,
      boostOscFilter,
      boostToneGain,
      boostBus,
    };
  }

  async function buildAndResume(): Promise<void> {
    if (disposed || ctx || g) return;
    try {
      const host = (typeof window !== 'undefined' ? window : globalThis) as unknown as {
        AudioContext?: new (options?: AudioContextOptions) => AudioContext;
        webkitAudioContext?: new (options?: AudioContextOptions) => AudioContext;
      };
      const Ctor = host.AudioContext || host.webkitAudioContext;
      if (typeof Ctor !== 'function') return;
      let c: AudioContext;
      try {
        c = new Ctor({ latencyHint: 'interactive' });
      } catch {
        c = new Ctor();
      }
      if (disposed) {
        try {
          void c.close();
        } catch {
          /* ignore */
        }
        return;
      }
      ctx = c;
      g = buildGraph(c);
      freqSm = 70;
      applyMaster();
      if (c.state === 'suspended') {
        try {
          await c.resume();
        } catch {
          /* blocked — update() keeps scheduling silently until it resumes */
        }
      }
    } catch {
      // Web Audio unavailable / blocked: stay silent, never throw.
      ctx = null;
      g = null;
    }
  }

  /* ---------------------------------------------------------------- */
  /*  One-shot SFX                                                    */
  /* ---------------------------------------------------------------- */

  function playPop(strength: number, delay: number): void {
    if (disposed || !ctx || !g) return;
    const c = ctx;
    const graph = g;
    const s = clamp(safeNum(strength, 0.6), 0, 1.2);
    if (s <= 0.01) return;
    const t0 = c.currentTime + 0.006 + Math.max(0, delay);
    try {
      // crackling exhaust burst
      const src = c.createBufferSource();
      src.buffer = graph.noise;
      src.loop = true;
      const bp = c.createBiquadFilter();
      bp.type = 'bandpass';
      bp.frequency.value = 230 + Math.random() * 420;
      bp.Q.value = 0.85;
      const env = c.createGain();
      env.gain.setValueAtTime(0.0001, t0);
      env.gain.linearRampToValueAtTime(0.55 * s, t0 + 0.007);
      env.gain.exponentialRampToValueAtTime(0.0008, t0 + 0.11 + Math.random() * 0.06);
      src.connect(bp);
      bp.connect(env);
      env.connect(graph.sfxBus);
      src.start(t0, Math.random() * 1.5);
      src.stop(t0 + 0.24);
      src.onended = () => {
        try {
          src.disconnect();
          bp.disconnect();
          env.disconnect();
        } catch {
          /* ignore */
        }
      };

      // low thump
      const osc = c.createOscillator();
      osc.type = 'sine';
      osc.frequency.setValueAtTime(108, t0);
      osc.frequency.exponentialRampToValueAtTime(40, t0 + 0.12);
      const oenv = c.createGain();
      oenv.gain.setValueAtTime(0.0001, t0);
      oenv.gain.linearRampToValueAtTime(0.36 * s, t0 + 0.008);
      oenv.gain.exponentialRampToValueAtTime(0.0008, t0 + 0.17);
      osc.connect(oenv);
      oenv.connect(graph.sfxBus);
      osc.start(t0);
      osc.stop(t0 + 0.2);
      osc.onended = () => {
        try {
          osc.disconnect();
          oenv.disconnect();
        } catch {
          /* ignore */
        }
      };
    } catch {
      /* ignore */
    }
  }

  function playStartFlourish(): void {
    if (disposed || !ctx || !g) return;
    const c = ctx;
    const graph = g;
    const t0 = c.currentTime + 0.02;
    try {
      // starter whirr
      const n = c.createBufferSource();
      n.buffer = graph.noise;
      const nf = c.createBiquadFilter();
      nf.type = 'bandpass';
      nf.frequency.value = 430;
      nf.Q.value = 0.7;
      const ng = c.createGain();
      ng.gain.setValueAtTime(0.0001, t0);
      ng.gain.linearRampToValueAtTime(0.15, t0 + 0.04);
      ng.gain.exponentialRampToValueAtTime(0.0008, t0 + 0.5);
      n.connect(nf);
      nf.connect(ng);
      ng.connect(graph.sfxBus);
      n.start(t0);
      n.stop(t0 + 0.55);
      n.onended = () => {
        try {
          n.disconnect();
          nf.disconnect();
          ng.disconnect();
        } catch {
          /* ignore */
        }
      };

      // rev-up flourish: catch → wail → settle to idle
      const osc = c.createOscillator();
      osc.type = 'sawtooth';
      const osc2 = c.createOscillator();
      osc2.type = 'square';
      const sub = c.createGain();
      sub.gain.value = 0.42;
      const lp = c.createBiquadFilter();
      lp.type = 'lowpass';
      lp.Q.value = 2.6;
      const env = c.createGain();

      osc.frequency.setValueAtTime(46, t0);
      osc.frequency.linearRampToValueAtTime(118, t0 + 0.18);
      osc.frequency.exponentialRampToValueAtTime(540, t0 + 0.62);
      osc.frequency.exponentialRampToValueAtTime(165, t0 + 1.06);
      osc.frequency.exponentialRampToValueAtTime(86, t0 + 1.45);
      osc2.frequency.setValueAtTime(23, t0);
      osc2.frequency.exponentialRampToValueAtTime(43, t0 + 1.45);

      lp.frequency.setValueAtTime(240, t0);
      lp.frequency.linearRampToValueAtTime(1600, t0 + 0.62);
      lp.frequency.linearRampToValueAtTime(380, t0 + 1.45);

      env.gain.setValueAtTime(0.0001, t0);
      env.gain.linearRampToValueAtTime(0.3, t0 + 0.07);
      env.gain.linearRampToValueAtTime(0.42, t0 + 0.56);
      env.gain.linearRampToValueAtTime(0.2, t0 + 1.06);
      env.gain.exponentialRampToValueAtTime(0.0008, t0 + 1.62);

      osc.connect(lp);
      osc2.connect(sub);
      sub.connect(lp);
      lp.connect(env);
      env.connect(graph.sfxBus);
      osc.start(t0);
      osc2.start(t0);
      osc.stop(t0 + 1.68);
      osc2.stop(t0 + 1.68);
      osc.onended = () => {
        try {
          osc.disconnect();
          osc2.disconnect();
          sub.disconnect();
          lp.disconnect();
          env.disconnect();
        } catch {
          /* ignore */
        }
      };
    } catch {
      /* ignore */
    }
  }

  function playUiClick(): void {
    if (disposed || !ctx || !g) return;
    const c = ctx;
    const graph = g;
    const t0 = c.currentTime + 0.004;
    try {
      const osc = c.createOscillator();
      osc.type = 'triangle';
      osc.frequency.setValueAtTime(1150, t0);
      osc.frequency.exponentialRampToValueAtTime(680, t0 + 0.05);
      const env = c.createGain();
      env.gain.setValueAtTime(0.0001, t0);
      env.gain.linearRampToValueAtTime(0.16, t0 + 0.006);
      env.gain.exponentialRampToValueAtTime(0.0008, t0 + 0.07);
      osc.connect(env);
      env.connect(graph.sfxBus);
      osc.start(t0);
      osc.stop(t0 + 0.09);
      osc.onended = () => {
        try {
          osc.disconnect();
          env.disconnect();
        } catch {
          /* ignore */
        }
      };
    } catch {
      /* ignore */
    }
  }

  /* ---------------------------------------------------------------- */
  /*  Public API                                                      */
  /* ---------------------------------------------------------------- */

  const engine: AudioEngine = {
    init(): Promise<void> {
      if (disposed) return Promise.resolve();
      if (ctx && g) {
        // Already built: just try to resume if the browser suspended us.
        if (ctx.state === 'suspended') {
          return ctx.resume().catch(() => undefined);
        }
        return Promise.resolve();
      }
      if (!initPromise) {
        initPromise = buildAndResume().catch(() => undefined);
      }
      return initPromise;
    },

    update(state: AudioDriveState): void {
      if (disposed || !ctx || !g) return;
      const c = ctx;
      const graph = g;
      try {
        const now = c.currentTime;
        let dt = safeNum(state.dt, 1 / 60);
        if (dt <= 0) dt = 1 / 60;
        dt = clamp(dt, 0.001, 0.1);

        const redline = clamp(safeNum(state.redline, 8500), 1500, 20000);
        const rpm = clamp(safeNum(state.rpm, 900), 0, 20000);
        const throttle = clamp01(safeNum(state.throttle, 0));
        const speed = clamp(safeNum(state.speed, 0), 0, 200);
        const boosting = !!state.boosting;
        const offRoad = !!state.offRoad;
        const shifting = !!state.shifting;
        const paused = !!state.paused;

        const rev = clamp(rpm / redline, 0, 1.15);
        const effThr = shifting ? throttle * 0.2 : throttle;
        const load = clamp01(effThr);

        /* ---- engine frequency ---- */
        const firing = clamp((Math.max(rpm, 250) / 60) * (CYLINDERS / 2), 20, 3200);
        const kFreq = 1 - Math.exp(-dt / 0.032);
        freqSm += (firing - freqSm) * kFreq;
        if (!Number.isFinite(freqSm)) freqSm = firing;

        graph.oscSaw.frequency.setTargetAtTime(freqSm, now, 0.03);
        graph.oscSub.frequency.setTargetAtTime(freqSm * 0.5, now, 0.03);
        graph.oscSq.frequency.setTargetAtTime(freqSm * 1.004, now, 0.03);
        graph.oscTri.frequency.setTargetAtTime(freqSm * 2, now, 0.03);
        graph.oscFifth.frequency.setTargetAtTime(freqSm * 1.5, now, 0.03);
        graph.lfo.frequency.setTargetAtTime(clamp(freqSm * 0.25, 5, 220), now, 0.05);
        graph.boostOsc.frequency.setTargetAtTime(clamp(freqSm * 1.5, 70, 3000), now, 0.06);

        /* ---- engine tone ---- */
        const cutoff = clamp(220 + 2500 * Math.pow(rev, 0.85) + 1900 * load + 380 * load * rev, 120, 7000);
        graph.lowpass.frequency.setTargetAtTime(cutoff, now, 0.045);
        graph.lowpass.Q.setTargetAtTime(3.2 + 1.6 * load, now, 0.08);
        graph.growl.frequency.setTargetAtTime(clamp(110 + freqSm * 1.9, 90, 1600), now, 0.05);
        graph.growlGain.gain.setTargetAtTime(0.2 + 0.24 * load + 0.08 * rev, now, 0.06);
        graph.triGain.gain.setTargetAtTime(0.05 + 0.2 * rev * (0.35 + 0.65 * load), now, 0.06);
        graph.fifthGain.gain.setTargetAtTime(0.03 + 0.09 * rev * load, now, 0.06);
        graph.lfoDepth.gain.setTargetAtTime(0.07 + 0.1 * (1 - load), now, 0.1);

        /* ---- engine volume (throttle + rpm, drops to a low idle when coasting) ---- */
        const flutter = clamp((rpm / redline - 0.975) / 0.025, 0, 1);
        flutterPhase += dt * Math.PI * 2 * 27;
        if (flutterPhase > Math.PI * 2) flutterPhase -= Math.PI * 2;
        const flutterMod = 1 - 0.24 * flutter * (0.5 + 0.5 * Math.sin(flutterPhase));
        const engineLevel = (0.15 + 0.24 * load + 0.11 * rev * rev + 0.05 * rev) * flutterMod * (shifting ? 0.8 : 1);
        graph.engineOut.gain.setTargetAtTime(clamp(engineLevel, 0.0001, 1), now, 0.045);

        /* ---- speed ambience ---- */
        const sf = clamp(speed / 110, 0, 1.35);
        const windLevel = 0.03 + 0.21 * Math.pow(sf, 1.45);
        graph.windGain.gain.setTargetAtTime(clamp(windLevel, 0.0001, 1), now, 0.1);
        graph.windFilter.frequency.setTargetAtTime(clamp(340 + 2150 * sf, 120, 6000), now, 0.12);

        const tyreLevel = (0.02 + 0.11 * sf) * (offRoad ? 1.2 : 0.85);
        graph.tyreGain.gain.setTargetAtTime(clamp(tyreLevel, 0.0001, 1), now, 0.1);
        graph.tyreFilter.frequency.setTargetAtTime(clamp(110 + 320 * sf, 60, 1600), now, 0.12);

        const offLevel = offRoad ? 0.08 + 0.34 * clamp(speed / 24, 0, 1) : 0;
        graph.offGain.gain.setTargetAtTime(clamp(offLevel, 0.0001, 1), now, 0.08);

        /* ---- boost layer ---- */
        graph.boostBus.gain.setTargetAtTime(boosting ? 0.62 : 0.0001, now, boosting ? 0.07 : 0.16);
        graph.boostWhoosh.frequency.setTargetAtTime(clamp(620 + 700 * sf + 500 * rev, 200, 4000), now, 0.12);

        /* ---- paused fade ---- */
        graph.driveBus.gain.setTargetAtTime(paused ? 0.17 : 1, now, 0.07);
      } catch {
        /* never let audio break the frame loop */
      }
    },

    setMuted(m: boolean): void {
      muted = !!m;
      applyMaster();
    },

    isMuted(): boolean {
      return muted;
    },

    setVolume(v: number): void {
      volume = clamp01(safeNum(v, MASTER_DEFAULT));
      applyMaster();
    },

    shift(direction: 1 | -1, throttle?: number): void {
      if (disposed || !ctx || !g) return;
      const t = clamp01(safeNum(throttle, 1));
      if (direction > 0) {
        // Backfire on upshifts under load (turbo crackle: main pop + short after-pop).
        if (t > 0.5) {
          const s = 0.35 + 0.65 * t;
          playPop(s, 0);
          playPop(s * 0.68, 0.045 + Math.random() * 0.02);
        }
      } else if (t > 0.6) {
        // Lighter overrun burble on downshifts.
        playPop(0.28 + 0.32 * t, 0.015);
      }
    },

    playClick(): void {
      playUiClick();
    },

    playStart(): void {
      playStartFlourish();
    },

    dispose(): void {
      if (disposed) return;
      disposed = true;
      const graph = g;
      g = null;
      ctx = null;
      initPromise = null;
      if (!graph) return;
      try {
        graph.oscSaw.stop();
        graph.oscSub.stop();
        graph.oscSq.stop();
        graph.oscTri.stop();
        graph.oscFifth.stop();
        graph.lfo.stop();
        graph.offLfo.stop();
        graph.boostOsc.stop();
        graph.windSrc.stop();
        graph.tyreSrc.stop();
        graph.offSrc.stop();
        graph.boostSrc.stop();
      } catch {
        /* already stopped */
      }
      try {
        graph.master.disconnect();
        graph.driveBus.disconnect();
        graph.sfxBus.disconnect();
        graph.master.gain.value = 0;
      } catch {
        /* ignore */
      }
      try {
        const closing = graph.ctx.close();
        if (closing && typeof closing.catch === 'function') closing.catch(() => undefined);
      } catch {
        /* ignore */
      }
    },
  };

  return engine;
}
