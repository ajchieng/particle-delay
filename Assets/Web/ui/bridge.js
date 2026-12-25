// Bridge to the C++ WebEditor (see Source/WebEditor.h for the protocol).
//
// In the plugin, window.__JUCE__.backend exists and calls go to native
// functions. Opened in a normal browser (for layout work), a small mock backend
// stands in: approximate parameter formatting and a toy particle simulation.

const backend = window.__JUCE__ && window.__JUCE__.backend;
export const isMock = !backend;

// ---- native calls -----------------------------------------------------------
let nextPromiseId = 0;
const pending = new Map();

if (backend) {
  backend.addEventListener("__juce__complete", ({ promiseId, result }) => {
    const resolve = pending.get(promiseId);
    if (resolve) { pending.delete(promiseId); resolve(result); }
  });
}

export function call(name, ...params) {
  if (!backend) return Promise.resolve(mock.call(name, params));
  const resultId = nextPromiseId++;
  return new Promise((resolve) => {
    pending.set(resultId, resolve);
    backend.emitEvent("__juce__invoke", { name, params, resultId });
  });
}

export function on(eventId, fn) {
  if (backend) backend.addEventListener(eventId, fn);
  else mock.listen(eventId, fn);
}

// ---- normalisable ranges (mirrors juce::NormalisableRange with skew) ---------
export function toNormalised(param, plain) {
  const { start, end, skew } = param;
  const p = Math.min(1, Math.max(0, (plain - start) / (end - start)));
  return skew === 1 ? p : Math.pow(p, skew);
}

export function fromNormalised(param, norm) {
  const { start, end, skew } = param;
  const p = skew === 1 ? norm : Math.pow(Math.min(1, Math.max(0, norm)), 1 / skew);
  return start + (end - start) * p;
}

// ---- mock backend -------------------------------------------------------------
const mock = (() => {
  const listeners = new Map();
  const emit = (id, payload) => (listeners.get(id) || []).forEach((fn) => fn(payload));
  const skewFor = (start, end, centre) => Math.log(0.5) / Math.log((centre - start) / (end - start));
  const pct = (v) => Math.round(v * 100) + " %";
  const ms = (v) => Math.round(v) + " ms";
  const hz = (v) => (v >= 1000 ? (v / 1000).toFixed(1) + " kHz" : Math.round(v) + " Hz");
  const db = (v) => v.toFixed(1) + " dB";
  const divisions = ["1/64T", "1/64", "1/32T", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2", "1/2D", "1/1"];

  const defs = [
    ["MIX", "Mix", "float", 0, 1, 0.35, 1, pct],
    ["PARTICLES", "Particles", "int", 1, 32, 8, 1, (v) => String(Math.round(v))],
    ["GRAVITY", "Gravity", "float", 0.0625, 16, 1, skewFor(0.0625, 16, 1), (v) => v.toFixed(1) + "x"],
    ["TIMING_MODE", "Timing Mode", "choice", 0, 2, 0, 1, null, ["Free", "Tempo", "Hybrid"]],
    ["TIMING_DIV", "Timing Division", "choice", 0, 12, 9, 1, null, divisions],
    ["BOUNCE", "Bounce", "float", 0.1, 0.99, 0.72, 1, pct],
    ["SCATTER", "Scatter", "float", 0, 1, 0.5, 1, pct],
    ["DECAY", "Decay", "float", 0.9, 0.9999, 0.995, skewFor(0.9, 0.9999, 0.995),
      (v) => { const s = Math.log(0.5) / Math.log(v) / 250; return s < 1 ? Math.round(s * 1000) + " ms" : s.toFixed(s < 10 ? 2 : 1) + " s"; }],
    ["CAPTURE_MAX_MS", "Capture Length", "float", 80, 500, 250, skewFor(80, 500, 250), ms],
    ["SMOOTHNESS", "Smoothness", "float", 0, 1, 0.5, 1, pct],
    ["DELAY_MIN_MS", "Delay Min", "float", 1, 20000, 60, skewFor(1, 20000, 250), ms],
    ["DELAY_MAX_MS", "Delay Max", "float", 1, 20000, 6000, skewFor(1, 20000, 3000), ms],
    ["DELAY_MIN_SYNC", "Delay Min Sync", "bool", 0, 1, 0, 1, null],
    ["DELAY_MIN_DIV", "Delay Min Division", "choice", 0, 12, 3, 1, null, divisions],
    ["DELAY_MAX_SYNC", "Delay Max Sync", "bool", 0, 1, 0, 1, null],
    ["DELAY_MAX_DIV", "Delay Max Division", "choice", 0, 12, 10, 1, null, divisions],
    ["THRESHOLD", "Threshold", "float", -60, 0, -16.5, 1, db],
    ["OUTPUT", "Output", "float", -24, 12, 0, 1, db],
    ["FEEDBACK", "Feedback", "float", 0, 1, 0, 1, pct],
    ["WET_HP", "High Pass", "float", 20, 2000, 20, skewFor(20, 2000, 200), hz],
    ["WET_LP", "Low Pass", "float", 500, 20000, 20000, skewFor(500, 20000, 3000), hz],
    ["DIFFUSE", "Diffuse", "float", 0, 1, 0, 1, pct],
    ["DIFFUSE_SIZE", "Size", "float", 0, 1, 0.5, 1, pct],
    ["WET_WIDTH", "Width", "float", 0, 2, 1, 1, pct],
    ["BYPASS", "Bypass", "bool", 0, 1, 0, 1, null],
  ];

  const params = new Map();
  for (const [id, name, type, start, end, def, skew, fmt, choices] of defs) {
    const p = { id, name, type, start, end, skew, fmt, choices: choices || [], steps: type === "choice" ? choices.length : type === "bool" ? 2 : type === "int" ? end - start + 1 : 0x7fffffff };
    p.def = toNormalised(p, def);
    p.value = p.def;
    params.set(id, p);
  }
  const textOf = (p) => {
    const plain = fromNormalised(p, p.value);
    if (p.type === "bool") return p.value >= 0.5 ? "On" : "Off";
    if (p.type === "choice") return p.choices[Math.round(p.value * (p.choices.length - 1))];
    return p.fmt(plain);
  };
  const asVar = (p) => ({ id: p.id, name: p.name, type: p.type, value: p.value, text: textOf(p), def: p.def, steps: p.steps, start: p.start, end: p.end, skew: p.skew, choices: p.choices });
  const snap = (p, v) => (p.type === "float" ? v : Math.round(v * (p.steps - 1)) / (p.steps - 1));
  const set = (id, v) => { const p = params.get(id); if (!p) return; p.value = snap(p, Math.min(1, Math.max(0, v))); emit("param", asVar(p)); };

  // Presets: names only (loading one changes no values); "edited" compares the
  // controls with what they were when the preset was picked, as the plugin does.
  const presetNames = ["Default", "Ping-pong rain", "Snare scatter", "Long settle"];
  const userNames = ["My cloud"];
  let current = "f:0";
  let reference = null;
  let compareSlot = 0;
  const snapshot = () => new Map([...params.values()].map((p) => [p.id, p.value]));
  const isModified = () => !!current && !!reference && [...params.values()].some((p) => p.id !== "BYPASS" && Math.abs(p.value - reference.get(p.id)) > 1e-4);
  const choose = (key) => { current = key; reference = key ? snapshot() : null; };
  const nameOf = (key) => (key.startsWith("u:") ? key.slice(2) : presetNames[+key.slice(2)] || "");
  const presets = () => ({
    list: [...presetNames.map((name, i) => ({ key: "f:" + i, name, user: false })), ...userNames.map((name) => ({ key: "u:" + name, name, user: true }))],
    current, currentName: current ? nameOf(current) : "", modified: isModified(), compare: compareSlot,
  });
  let lastModified = false;
  listeners.set("param", [() => { const m = isModified(); if (m !== lastModified) { lastModified = m; emit("presets", presets()); } }]);
  const keys = () => presets().list.map((p) => p.key);

  const handlers = {
    getState: () => { if (current && !reference) choose(current); return { params: [...params.values()].map(asVar), presets: presets(), dropHeight: 0.5 }; },
    beginGesture: () => null, endGesture: () => null,
    setValue: ([id, v]) => set(id, v),
    setValueOnce: ([id, v]) => set(id, v),
    setText: ([id, text]) => { const p = params.get(id); const n = parseFloat(String(text).replace(/[^0-9.\-]/g, "")); if (!p || isNaN(n)) return false; set(id, toNormalised(p, /%/.test(textOf(p)) ? n / 100 : n)); return true; },
    resetParam: ([id]) => { const p = params.get(id); if (p) set(id, p.def); },
    loadPreset: ([key]) => { choose(key); return presets(); },
    stepPreset: ([d]) => { const k = keys(); const i = k.indexOf(current); choose(k[Math.max(0, Math.min(k.length - 1, (i < 0 ? (d > 0 ? -1 : 0) : i) + d))]); return presets(); },
    savePreset: ([name, overwrite]) => {
      if (userNames.includes(name) && !overwrite) return { ...presets(), saved: false, exists: true };
      if (!userNames.includes(name)) userNames.push(name);
      userNames.sort();
      choose("u:" + name);
      return { ...presets(), saved: true, exists: false };
    },
    deletePreset: ([key]) => {
      const i = userNames.indexOf(key.slice(2));
      if (!key.startsWith("u:") || i < 0) return { ...presets(), deleted: false };
      userNames.splice(i, 1);
      if (current === key) choose("");
      return { ...presets(), deleted: true };
    },
    resetAll: () => { for (const p of params.values()) set(p.id, p.def); choose(""); return presets(); },
    compare: ([slot]) => { compareSlot = slot; return presets(); },
  };

  // Toy simulation so the field has something to draw: hits every 700 ms.
  const sim = [];
  let t = 0;
  setInterval(() => {
    t += 1000 / 60;
    if (Math.round(t) % 700 < 17)
      for (let i = 0; i < 8; i++) sim.push({ x: 0.5 + (Math.random() - 0.5) * 0.04, y: 0.5, vx: (Math.random() - 0.5) * 0.006, vy: 0, e: 1, age: 0 });
    for (const p of sim) {
      p.vy += 0.0011; p.x += p.vx; p.y += p.vy; p.e *= 0.995; p.age += 1000 / 60;
      if (p.y >= 1) { p.y = 1; p.vy *= -0.72; if (Math.abs(p.vy) < 0.004) p.e = 0; }
    }
    for (let i = sim.length - 1; i >= 0; i--) if (sim[i].e < 0.05) sim.splice(i, 1);
    const f = new Float32Array(sim.length * 4);
    sim.forEach((p, i) => f.set([p.x, p.y, p.e, p.age], i * 4));
    const bytes = new Uint8Array(f.buffer);
    let bin = ""; for (const b of bytes) bin += String.fromCharCode(b);
    const level = sim.length && sim[sim.length - 1].age < 60 ? -6 : -48 + Math.random() * 4;
    const wmin = fromNormalised(params.get("DELAY_MIN_MS"), params.get("DELAY_MIN_MS").value);
    const wmax = fromNormalised(params.get("DELAY_MAX_MS"), params.get("DELAY_MAX_MS").value);
    emit("frame", { p: btoa(bin), n: sim.length, level, wmin, wmax, bpm: 120 });
  }, 1000 / 60);

  return {
    call: (name, args) => (handlers[name] ? handlers[name](args) : null),
    listen: (id, fn) => { if (!listeners.has(id)) listeners.set(id, []); listeners.get(id).push(fn); },
  };
})();
