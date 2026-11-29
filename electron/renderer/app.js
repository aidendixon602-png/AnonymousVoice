/**
 * Anonymous Voice — Electron renderer
 * Mic → Web Audio graph → speakers / VB-Cable
 */

const PRESETS = [
  {
    id: 'anonymous',
    name: 'Anonymous',
    desc: 'Pitch -5 · Formant -3 · grit',
    params: { pitch: -5, formant: -3, mix: 100, outputGain: 0, eqLow: 4, eqMid: 1, eqHigh: -5, gate: true, comp: true, dist: true, chorus: true, reverb: true }
  },
  {
    id: 'robot',
    name: 'Robot',
    desc: 'Hard EQ · chorus · no reverb',
    params: { pitch: 0, formant: -2, mix: 100, outputGain: -1, eqLow: -6, eqMid: 8, eqHigh: -4, gate: true, comp: true, dist: true, chorus: true, reverb: false }
  },
  {
    id: 'demon',
    name: 'Demon',
    desc: 'Pitch -8 · Formant -6 · heavy',
    params: { pitch: -8, formant: -6, mix: 100, outputGain: -2, eqLow: 6, eqMid: -2, eqHigh: -6, gate: true, comp: true, dist: true, chorus: false, reverb: true }
  },
  {
    id: 'alien',
    name: 'Alien',
    desc: 'Pitch +4 · Formant +5 · airy',
    params: { pitch: 4, formant: 5, mix: 100, outputGain: 0, eqLow: -4, eqMid: 3, eqHigh: 5, gate: false, comp: true, dist: false, chorus: true, reverb: true }
  },
  {
    id: 'helium',
    name: 'Helium',
    desc: 'Pitch +7 · Formant +4',
    params: { pitch: 7, formant: 4, mix: 100, outputGain: -1, eqLow: -3, eqMid: 2, eqHigh: 3, gate: true, comp: true, dist: false, chorus: false, reverb: false }
  },
  {
    id: 'deep',
    name: 'Deep',
    desc: 'Pitch -6 · Formant -4 · warm',
    params: { pitch: -6, formant: -4, mix: 100, outputGain: -1, eqLow: 5, eqMid: 0, eqHigh: -3, gate: true, comp: true, dist: false, chorus: false, reverb: true }
  },
  {
    id: 'whisper',
    name: 'Whisper',
    desc: 'Soft · high-passed · airy',
    params: { pitch: 1, formant: 2, mix: 90, outputGain: 1, eqLow: -8, eqMid: 2, eqHigh: 6, gate: true, comp: true, dist: false, chorus: true, reverb: true }
  },
  {
    id: 'chipmunk',
    name: 'Chipmunk',
    desc: 'Pitch +12 · Formant +8',
    params: { pitch: 12, formant: 8, mix: 100, outputGain: -2, eqLow: -6, eqMid: 4, eqHigh: 4, gate: false, comp: true, dist: false, chorus: false, reverb: false }
  },
  {
    id: 'radio',
    name: 'Radio',
    desc: 'Band-limited · compressed',
    params: { pitch: -1, formant: -1, mix: 100, outputGain: 0, eqLow: -10, eqMid: 6, eqHigh: -8, gate: true, comp: true, dist: true, chorus: false, reverb: false }
  }
];

// ---------------------------------------------------------------------------
// DOM
// ---------------------------------------------------------------------------
const $ = (id) => document.getElementById(id);

const els = {
  presetList: $('presetList'),
  pitch: $('pitch'), pitchVal: $('pitchVal'),
  formant: $('formant'), formantVal: $('formantVal'),
  mix: $('mix'), mixVal: $('mixVal'),
  outputGain: $('outputGain'), outputGainVal: $('outputGainVal'),
  eqLow: $('eqLow'), eqLowVal: $('eqLowVal'),
  eqMid: $('eqMid'), eqMidVal: $('eqMidVal'),
  eqHigh: $('eqHigh'), eqHighVal: $('eqHighVal'),
  gate: $('gate'), comp: $('comp'), dist: $('dist'),
  chorus: $('chorus'), reverb: $('reverb'),
  bypassAll: $('bypassAll'),
  inputDevice: $('inputDevice'), outputDevice: $('outputDevice'),
  startBtn: $('startBtn'), stopBtn: $('stopBtn'),
  testVoiceBtn: $('testVoiceBtn'),
  enginePill: $('enginePill'), devicePill: $('devicePill'),
  inLevel: $('inLevel'), outLevel: $('outLevel'),
  latencyLabel: $('latencyLabel'), cpuLabel: $('cpuLabel'),
  savePresetBtn: $('savePresetBtn')
};

// ---------------------------------------------------------------------------
// Audio graph state
// ---------------------------------------------------------------------------
/** @type {AudioContext|null} */
let ctx = null;
/** @type {MediaStreamAudioSourceNode|null} */
let micSource = null;
/** @type {MediaStream|null} */
let micStream = null;
/** @type {GainNode|null} */
let dryGain = null;
/** @type {GainNode|null} */
let wetGain = null;
/** @type {GainNode|null} */
let masterGain = null;
/** @type {AnalyserNode|null} */
let inAnalyser = null;
/** @type {AnalyserNode|null} */
let outAnalyser = null;

const nodes = {
  pitchDelay: null,
  pitchFeedback: null,
  formantLow: null,
  formantMid: null,
  formantHigh: null,
  eqLow: null,
  eqMid: null,
  eqHigh: null,
  gate: null,
  comp: null,
  shaper: null,
  chorusDelay: null,
  chorusLfo: null,
  chorusDepth: null,
  convolver: null,
  reverbSend: null,
  reverbReturn: null
};

let activePresetId = 'anonymous';
let engineRunning = false;
let meterRaf = 0;
let testOsc = null;
let testGain = null;

const state = {
  pitch: 0,
  formant: 0,
  mix: 100,
  outputGain: 0,
  eqLow: 0,
  eqMid: 0,
  eqHigh: -0,
  gate: false,
  comp: false,
  dist: false,
  chorus: false,
  reverb: false,
  bypassAll: false
};

// ---------------------------------------------------------------------------
// Presets UI
// ---------------------------------------------------------------------------
function renderPresets() {
  els.presetList.innerHTML = '';
  for (const p of PRESETS) {
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'preset' + (p.id === activePresetId ? ' active' : '');
    btn.setAttribute('role', 'option');
    btn.setAttribute('aria-selected', p.id === activePresetId ? 'true' : 'false');
    btn.innerHTML = `<strong>${p.name}</strong><span>${p.desc}</span>`;
    btn.addEventListener('click', () => applyPreset(p));
    els.presetList.appendChild(btn);
  }
}

function applyPreset(p) {
  activePresetId = p.id;
  const { params } = p;
  els.pitch.value = String(params.pitch);
  els.formant.value = String(params.formant);
  els.mix.value = String(params.mix);
  els.outputGain.value = String(params.outputGain);
  els.eqLow.value = String(params.eqLow);
  els.eqMid.value = String(params.eqMid);
  els.eqHigh.value = String(params.eqHigh);
  els.gate.checked = !!params.gate;
  els.comp.checked = !!params.comp;
  els.dist.checked = !!params.dist;
  els.chorus.checked = !!params.chorus;
  els.reverb.checked = !!params.reverb;
  syncStateFromDom();
  pushParamsToGraph();
  renderPresets();
}

function syncStateFromDom() {
  state.pitch = Number(els.pitch.value);
  state.formant = Number(els.formant.value);
  state.mix = Number(els.mix.value);
  state.outputGain = Number(els.outputGain.value);
  state.eqLow = Number(els.eqLow.value);
  state.eqMid = Number(els.eqMid.value);
  state.eqHigh = Number(els.eqHigh.value);
  state.gate = els.gate.checked;
  state.comp = els.comp.checked;
  state.dist = els.dist.checked;
  state.chorus = els.chorus.checked;
  state.reverb = els.reverb.checked;
  state.bypassAll = els.bypassAll.checked;

  els.pitchVal.textContent = `${state.pitch} st`;
  els.formantVal.textContent = `${state.formant} st`;
  els.mixVal.textContent = `${state.mix}%`;
  els.outputGainVal.textContent = `${state.outputGain} dB`;
  els.eqLowVal.textContent = `${state.eqLow} dB`;
  els.eqMidVal.textContent = `${state.eqMid} dB`;
  els.eqHighVal.textContent = `${state.eqHigh} dB`;
}

function dbToGain(db) {
  return Math.pow(10, db / 20);
}

function semitoneRatio(st) {
  return Math.pow(2, st / 12);
}

// ---------------------------------------------------------------------------
// Graph construction
// ---------------------------------------------------------------------------
function makeImpulse(context, seconds = 1.8, decay = 2.8) {
  const rate = context.sampleRate;
  const len = Math.floor(rate * seconds);
  const impulse = context.createBuffer(2, len, rate);
  for (let ch = 0; ch < 2; ch++) {
    const data = impulse.getChannelData(ch);
    for (let i = 0; i < len; i++) {
      data[i] = (Math.random() * 2 - 1) * Math.pow(1 - i / len, decay);
    }
  }
  return impulse;
}

function makeDistCurve(amount = 0.4) {
  const n = 1024;
  const curve = new Float32Array(n);
  const k = amount * 100;
  for (let i = 0; i < n; i++) {
    const x = (i * 2) / n - 1;
    curve[i] = ((1 + k) * x) / (1 + k * Math.abs(x));
  }
  return curve;
}

async function buildGraph() {
  ctx = new AudioContext({ latencyHint: 'interactive' });

  // Input analysis + mic
  micStream = await navigator.mediaDevices.getUserMedia({
    audio: {
      echoCancellation: false,
      noiseSuppression: false,
      autoGainControl: false
    },
    video: false
  });

  // Prefer selected input if set
  const selectedIn = els.inputDevice.value;
  if (selectedIn) {
    try {
      micStream.getTracks().forEach((t) => t.stop());
      micStream = await navigator.mediaDevices.getUserMedia({
        audio: {
          deviceId: { exact: selectedIn },
          echoCancellation: false,
          noiseSuppression: false,
          autoGainControl: false
        }
      });
    } catch {
      /* fall back to default */
    }
  }

  micSource = ctx.createMediaStreamSource(micStream);

  inAnalyser = ctx.createAnalyser();
  inAnalyser.fftSize = 1024;
  inAnalyser.smoothingTimeConstant = 0.7;

  outAnalyser = ctx.createAnalyser();
  outAnalyser.fftSize = 1024;
  outAnalyser.smoothingTimeConstant = 0.7;

  // Split dry / wet
  dryGain = ctx.createGain();
  wetGain = ctx.createGain();
  masterGain = ctx.createGain();
  masterGain.gain.value = 1;

  // Parallel wet chain start
  const wetIn = ctx.createGain();

  // --- Pitch: dual-delay (harmonizer-style) approximation ---
  // For a quick live shifter we modulate a delay line with LFO-free fractional
  // offset proportional to pitch ratio; good enough for ±12 st demo.
  nodes.pitchDelay = ctx.createDelay(0.05);
  nodes.pitchDelay.delayTime.value = 0.012;
  const pitchWet = ctx.createGain();
  pitchWet.gain.value = 1;

  // --- Formant: three peaking filters whose frequencies track formant shift ---
  nodes.formantLow = ctx.createBiquadFilter();
  nodes.formantLow.type = 'peaking';
  nodes.formantLow.frequency.value = 500;
  nodes.formantLow.Q.value = 1.2;
  nodes.formantLow.gain.value = 0;

  nodes.formantMid = ctx.createBiquadFilter();
  nodes.formantMid.type = 'peaking';
  nodes.formantMid.frequency.value = 1500;
  nodes.formantMid.Q.value = 1.4;
  nodes.formantMid.gain.value = 0;

  nodes.formantHigh = ctx.createBiquadFilter();
  nodes.formantHigh.type = 'peaking';
  nodes.formantHigh.frequency.value = 2500;
  nodes.formantHigh.Q.value = 1.2;
  nodes.formantHigh.gain.value = 0;

  // --- EQ ---
  nodes.eqLow = ctx.createBiquadFilter();
  nodes.eqLow.type = 'lowshelf';
  nodes.eqLow.frequency.value = 200;

  nodes.eqMid = ctx.createBiquadFilter();
  nodes.eqMid.type = 'peaking';
  nodes.eqMid.frequency.value = 1000;
  nodes.eqMid.Q.value = 0.9;

  nodes.eqHigh = ctx.createBiquadFilter();
  nodes.eqHigh.type = 'highshelf';
  nodes.eqHigh.frequency.value = 4000;

  // --- Dynamics ---
  nodes.gate = ctx.createDynamicsCompressor();
  nodes.gate.threshold.value = -50;
  nodes.gate.knee.value = 6;
  nodes.gate.ratio.value = 12;
  nodes.gate.attack.value = 0.003;
  nodes.gate.release.value = 0.15;

  nodes.comp = ctx.createDynamicsCompressor();
  nodes.comp.threshold.value = -24;
  nodes.comp.knee.value = 12;
  nodes.comp.ratio.value = 4;
  nodes.comp.attack.value = 0.01;
  nodes.comp.release.value = 0.22;

  // --- Distortion ---
  nodes.shaper = ctx.createWaveShaper();
  nodes.shaper.curve = makeDistCurve(0.35);
  nodes.shaper.oversample = '2x';
  const distBlend = ctx.createGain();
  distBlend.gain.value = 1;
  const distDry = ctx.createGain();
  distDry.gain.value = 0.5;

  // --- Chorus ---
  nodes.chorusDelay = ctx.createDelay(0.05);
  nodes.chorusDelay.delayTime.value = 0.025;
  nodes.chorusLfo = ctx.createOscillator();
  nodes.chorusLfo.frequency.value = 0.6;
  nodes.chorusDepth = ctx.createGain();
  nodes.chorusDepth.gain.value = 0.004;
  nodes.chorusLfo.connect(nodes.chorusDepth);
  nodes.chorusDepth.connect(nodes.chorusDelay.delayTime);
  nodes.chorusLfo.start();
  const chorusBlend = ctx.createGain();
  chorusBlend.gain.value = 0.5;
  const chorusDry = ctx.createGain();
  chorusDry.gain.value = 0.7;

  // --- Reverb ---
  nodes.convolver = ctx.createConvolver();
  nodes.convolver.buffer = makeImpulse(ctx, 1.6, 3.2);
  nodes.reverbSend = ctx.createGain();
  nodes.reverbSend.gain.value = 0.28;
  nodes.reverbReturn = ctx.createGain();
  nodes.reverbReturn.gain.value = 0.9;

  // --- Mic → analysis ---
  micSource.connect(inAnalyser);
  micSource.connect(dryGain);
  micSource.connect(wetIn);

  // Wet chain serial:
  // pitch → formant → eq → gate → comp → dist → chorus → reverb mix → wetGain
  let node = wetIn;
  node.connect(nodes.pitchDelay);
  nodes.pitchDelay.connect(pitchWet);
  node = pitchWet;

  node.connect(nodes.formantLow);
  nodes.formantLow.connect(nodes.formantMid);
  nodes.formantMid.connect(nodes.formantHigh);
  node = nodes.formantHigh;

  node.connect(nodes.eqLow);
  nodes.eqLow.connect(nodes.eqMid);
  nodes.eqMid.connect(nodes.eqHigh);
  node = nodes.eqHigh;

  node.connect(nodes.gate);
  node.connect(nodes.comp);
  // gate+comp parallel sum
  const dynSum = ctx.createGain();
  nodes.gate.connect(dynSum);
  nodes.comp.connect(dynSum);
  node = dynSum;

  // dist parallel
  const distSum = ctx.createGain();
  node.connect(nodes.shaper);
  node.connect(distDry);
  nodes.shaper.connect(distBlend);
  distBlend.connect(distSum);
  distDry.connect(distSum);
  node = distSum;

  // chorus parallel
  const chorusSum = ctx.createGain();
  node.connect(nodes.chorusDelay);
  node.connect(chorusDry);
  nodes.chorusDelay.connect(chorusBlend);
  chorusBlend.connect(chorusSum);
  chorusDry.connect(chorusSum);
  node = chorusSum;

  // reverb send
  node.connect(wetGain);
  node.connect(nodes.reverbSend);
  nodes.reverbSend.connect(nodes.convolver);
  nodes.convolver.connect(nodes.reverbReturn);
  nodes.reverbReturn.connect(wetGain);

  // dry + wet → master → out
  dryGain.connect(masterGain);
  wetGain.connect(masterGain);
  masterGain.connect(outAnalyser);
  masterGain.connect(ctx.destination);

  // Keep selected output (VB-Cable etc.) if we can switch later
  await applyOutputDevice();

  pushParamsToGraph();
}

function pushParamsToGraph() {
  if (!ctx) return;
  const bypass = state.bypassAll;
  const t = ctx.currentTime;
  const smooth = (param, v) => param.setTargetAtTime(v, t, 0.02);

  // mix
  const wet = bypass ? 0 : state.mix / 100;
  smooth(dryGain.gain, 1 - wet * 0.85); // keep a little dry for naturalness when wet
  if (bypass) dryGain.gain.setTargetAtTime(1, t, 0.02);
  smooth(wetGain.gain, wet);
  smooth(masterGain.gain, dbToGain(state.outputGain));

  // pitch: delay time scales inversely with ratio (demo shifter)
  const ratio = semitoneRatio(state.pitch);
  const baseDelay = 0.012;
  smooth(nodes.pitchDelay.delayTime, Math.min(0.04, baseDelay / Math.max(0.5, ratio)));

  // formant: shift peaking frequencies + boost
  const fRatio = semitoneRatio(state.formant);
  smooth(nodes.formantLow.frequency, 500 * fRatio);
  smooth(nodes.formantMid.frequency, 1500 * fRatio);
  smooth(nodes.formantHigh.frequency, 2500 * fRatio);
  const fGain = bypass ? 0 : Math.min(8, Math.abs(state.formant) * 0.9);
  smooth(nodes.formantLow.gain, state.formant >= 0 ? fGain : fGain * 0.6);
  smooth(nodes.formantMid.gain, fGain * 0.5);
  smooth(nodes.formantHigh.gain, state.formant > 0 ? fGain * 0.7 : fGain * 0.3);

  // EQ
  smooth(nodes.eqLow.gain, bypass ? 0 : state.eqLow);
  smooth(nodes.eqMid.gain, bypass ? 0 : state.eqMid);
  smooth(nodes.eqHigh.gain, bypass ? 0 : state.eqHigh);

  // toggles via threshold/ratio
  nodes.gate.threshold.value = state.gate && !bypass ? -52 : -10;
  nodes.comp.threshold.value = state.comp && !bypass ? -26 : 0;
  nodes.comp.ratio.value = state.comp && !bypass ? 4 : 1;

  // chorus LFO depth on/off
  if (nodes.chorusDepth) {
    smooth(nodes.chorusDepth.gain, state.chorus && !bypass ? 0.004 : 0.0);
  }

  // reverb send/return
  if (nodes.reverbSend) {
    smooth(nodes.reverbSend.gain, state.reverb && !bypass ? 0.3 : 0.0);
  }
  if (nodes.reverbReturn) {
    smooth(nodes.reverbReturn.gain, state.reverb && !bypass ? 0.9 : 0.0);
  }
}

// ---------------------------------------------------------------------------
// Devices
// ---------------------------------------------------------------------------
async function refreshDevices() {
  try {
    const list = await navigator.mediaDevices.enumerateDevices();
    const inputs = list.filter((d) => d.kind === 'audioinput');
    const outputs = list.filter((d) => d.kind === 'audiooutput');

    const prevIn = els.inputDevice.value;
    const prevOut = els.outputDevice.value;

    els.inputDevice.innerHTML = '';
    els.outputDevice.innerHTML = '';

    inputs.forEach((d, i) => {
      const opt = document.createElement('option');
      opt.value = d.deviceId;
      opt.textContent = d.label || `Input ${i + 1}`;
      els.inputDevice.appendChild(opt);
    });
    outputs.forEach((d, i) => {
      const opt = document.createElement('option');
      opt.value = d.deviceId;
      opt.textContent = d.label || `Output ${i + 1}`;
      els.outputDevice.appendChild(opt);
    });

    if (prevIn) els.inputDevice.value = prevIn;
    if (prevOut) els.outputDevice.value = prevOut;

    // Prefer CABLE Input / CABLE Output when present
    preferCable();

    els.devicePill.textContent = `${inputs.length} in · ${outputs.length} out`;
    els.devicePill.classList.toggle('live', inputs.length > 0);
  } catch (err) {
    console.warn('enumerateDevices failed', err);
    els.devicePill.textContent = 'Devices unavailable';
  }
}

function preferCable() {
  const ins = [...els.inputDevice.options];
  const outs = [...els.outputDevice.options];
  const cableIn = ins.find((o) => /cable input/i.test(o.textContent));
  const cableOut = outs.find((o) => /cable output/i.test(o.textContent));
  // Do not auto-switch input; only suggest output to CABLE when present
  if (cableOut && !els.outputDevice.dataset.userLocked) {
    // leave user choice; just highlight in hint
  }
  if (cableIn) {
    /* available for routing */
  }
}

async function applyOutputDevice() {
  if (!ctx) return;
  const id = els.outputDevice.value;
  if (!id) return;
  try {
    await ctx.setSinkId?.(id);
  } catch (err) {
    // setSinkId may not exist on all Electron/Chromium builds
    console.warn('setSinkId failed', err);
  }
}

// ---------------------------------------------------------------------------
// Engine start / stop
// ---------------------------------------------------------------------------
async function startEngine() {
  if (engineRunning) return;
  els.startBtn.disabled = true;
  try {
    await buildGraph();
    if (ctx.state === 'suspended') await ctx.resume();
    engineRunning = true;
    els.stopBtn.disabled = false;
    els.enginePill.textContent = 'Engine live';
    els.enginePill.classList.add('live');
    const lat = ((ctx.baseLatency || 0) + (ctx.outputLatency || 0)) * 1000;
    els.latencyLabel.textContent = lat ? `Latency ~${lat.toFixed(0)} ms` : 'Latency —';
    startMeters();
    await refreshDevices();
  } catch (err) {
    console.error(err);
    els.enginePill.textContent = 'Mic permission denied';
    els.enginePill.classList.remove('live');
    els.startBtn.disabled = false;
    alert('Could not open the microphone.\n\n' + (err && err.message ? err.message : err));
  }
}

function stopEngine() {
  if (!engineRunning) return;
  cancelAnimationFrame(meterRaf);
  try {
    testOsc?.stop();
  } catch { /* already stopped */ }
  testOsc = null;
  testGain = null;

  if (micStream) {
    micStream.getTracks().forEach((t) => t.stop());
    micStream = null;
  }
  if (ctx) {
    ctx.close();
    ctx = null;
  }
  micSource = null;
  dryGain = wetGain = masterGain = null;
  inAnalyser = outAnalyser = null;
  engineRunning = false;
  els.startBtn.disabled = false;
  els.stopBtn.disabled = true;
  els.enginePill.textContent = 'Engine idle';
  els.enginePill.classList.remove('live');
  els.inLevel.style.width = '0%';
  els.outLevel.style.width = '0%';
  els.latencyLabel.textContent = 'Latency —';
}

// ---------------------------------------------------------------------------
// Meters
// ---------------------------------------------------------------------------
function levelFrom(analyser) {
  if (!analyser) return 0;
  const buf = new Float32Array(analyser.fftSize);
  analyser.getFloatTimeDomainData(buf);
  let peak = 0;
  for (let i = 0; i < buf.length; i++) {
    const a = Math.abs(buf[i]);
    if (a > peak) peak = a;
  }
  return peak;
}

function startMeters() {
  const tick = () => {
    const inL = levelFrom(inAnalyser);
    const outL = levelFrom(outAnalyser);
    els.inLevel.style.width = `${Math.min(100, inL * 140)}%`;
    els.outLevel.style.width = `${Math.min(100, outL * 140)}%`;
    meterRaf = requestAnimationFrame(tick);
  };
  tick();
}

// ---------------------------------------------------------------------------
// Test tone
// ---------------------------------------------------------------------------
function toggleTestVoice() {
  if (!ctx || !engineRunning) {
    alert('Start the engine first.');
    return;
  }
  if (testOsc) {
    try { testOsc.stop(); } catch { /* noop */ }
    testOsc = null;
    testGain = null;
    els.testVoiceBtn.classList.remove('active');
    els.testVoiceBtn.textContent = 'TEST VOICE';
    return;
  }
  testOsc = ctx.createOscillator();
  testGain = ctx.createGain();
  testOsc.frequency.value = 440;
  testOsc.type = 'sine';
  testGain.gain.value = 0.15;
  testOsc.connect(testGain);
  testGain.connect(masterGain);
  testOsc.start();
  els.testVoiceBtn.textContent = 'STOP TONE';
}

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------
function bindControls() {
  const controlIds = [
    'pitch', 'formant', 'mix', 'outputGain',
    'eqLow', 'eqMid', 'eqHigh',
    'gate', 'comp', 'dist', 'chorus', 'reverb', 'bypassAll'
  ];
  for (const id of controlIds) {
    els[id].addEventListener('input', () => {
      syncStateFromDom();
      pushParamsToGraph();
      // manual tweak leaves preset highlight but doesn't clear it
    });
    els[id].addEventListener('change', () => {
      syncStateFromDom();
      pushParamsToGraph();
    });
  }

  els.startBtn.addEventListener('click', startEngine);
  els.stopBtn.addEventListener('click', stopEngine);
  els.testVoiceBtn.addEventListener('click', toggleTestVoice);

  els.outputDevice.addEventListener('change', () => {
    els.outputDevice.dataset.userLocked = '1';
    applyOutputDevice();
  });

  els.inputDevice.addEventListener('change', () => {
    if (engineRunning) {
      stopEngine();
      startEngine();
    }
  });

  els.savePresetBtn.addEventListener('click', () => {
    const name = prompt('Preset name:', 'My preset');
    if (!name) return;
    const params = { ...state, bypassAll: false };
    PRESETS.push({
      id: 'custom-' + Date.now(),
      name,
      desc: `Pitch ${state.pitch} · Formant ${state.formant}`,
      params
    });
    activePresetId = PRESETS[PRESETS.length - 1].id;
    renderPresets();
  });

  navigator.mediaDevices?.addEventListener?.('devicechange', refreshDevices);
}

// ---------------------------------------------------------------------------
// Boot
// ---------------------------------------------------------------------------
function boot() {
  renderPresets();
  applyPreset(PRESETS[0]);
  bindControls();
  refreshDevices();
}

boot();
