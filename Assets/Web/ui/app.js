// Particle Delay editor: builds the control grid, wires presets / compare /
// bypass / help, and feeds live frames to the figure.
import { call, on, toNormalised, fromNormalised } from "./bridge.js";
import { params, subscribe, applyParam, bindSlider, bindSegmented, bindSelect, bindCheckbox, bindToggleButton } from "./controls.js";
import { Field, Strip, decodeParticles, nearestDivision } from "./field.js";

const $ = (sel) => document.querySelector(sel);

// Surface page errors in the host's stderr (printed when PD_UI_LOG is set).
window.addEventListener("error", (e) => call("log", "error: " + e.message + " at " + e.filename + ":" + e.lineno));
window.addEventListener("unhandledrejection", (e) => call("log", "unhandled rejection: " + String(e.reason)));

// ---- control layout ---------------------------------------------------------------
const TIPS = {
  PARTICLES: "Particles launched per detected hit (1–32).",
  GRAVITY: "Fall speed and first-impact time; the offset amount in Hybrid timing.",
  BOUNCE: "Energy and speed a particle keeps after each floor hit.",
  SCATTER: "Stereo spread and release-time variation of each burst.",
  DECAY: "How quickly particle energy, and so echo level, fades. Shown as a half-life.",
  TIMING_MODE: "Free follows Gravity. Tempo locks the first bounce to the note value. Hybrid locks it, then lets Gravity push or pull.",
  THRESHOLD: "Level a hit must reach to launch particles. The bar under it is the input; it turns blue when a hit would trigger.",
  CAPTURE_MAX_MS: "Maximum stereo audio captured per hit (80–500 ms).",
  SMOOTHNESS: "Attack and release fades applied to each replayed hit.",
  MIX: "Balance between the dry input and the echoes.",
  OUTPUT: "Final output level.",
  DELAY_MIN_MS: "Start of the echo window: bounces earlier than this are silent. Sync to tempo with 'sync'.",
  DELAY_MAX_MS: "End of the echo window: bounces later than this are silent. Drag either end on the strip above.",
  FEEDBACK: "Extends the echo train past the Bounce and Decay limits.",
  WET_HP: "High-pass filter on the echoes only.",
  WET_LP: "Low-pass filter on the echoes for a darker tail.",
  DIFFUSE: "Smears sharp echoes into a softer, reverberant wash.",
  DIFFUSE_SIZE: "Length and spread of the diffusion (when Diffuse is up).",
  WET_WIDTH: "Stereo width of the echoes (0 % mono, 200 % wide).",
};

const slider = (id, label, extra = {}) => ({ kind: "slider", id, label, ...extra });
const GROUPS = [
  { title: "Motion", rows: [slider("PARTICLES", "Particles"), slider("GRAVITY", "Gravity"), slider("BOUNCE", "Bounce"),
    slider("SCATTER", "Scatter"), slider("DECAY", "Decay"), { kind: "timing", id: "TIMING_MODE", label: "Timing" }] },
  { title: "Capture", rows: [slider("THRESHOLD", "Threshold", { meter: true }), slider("CAPTURE_MAX_MS", "Length"), slider("SMOOTHNESS", "Smoothness")] },
  { title: "Output", rows: [slider("MIX", "Mix"), slider("OUTPUT", "Output"),
    slider("DELAY_MIN_MS", "Window start", { sync: "DELAY_MIN_SYNC", div: "DELAY_MIN_DIV" }),
    slider("DELAY_MAX_MS", "Window end", { sync: "DELAY_MAX_SYNC", div: "DELAY_MAX_DIV" })] },
  { title: "Space", rows: [slider("FEEDBACK", "Feedback"), slider("WET_HP", "High pass"), slider("WET_LP", "Low pass"),
    slider("DIFFUSE", "Diffuse"), slider("DIFFUSE_SIZE", "Size"), slider("WET_WIDTH", "Width")] },
];

function el(tag, attrs = {}, children = []) {
  const node = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k === "class") node.className = v;
    else if (k === "text") node.textContent = v;
    else node.setAttribute(k, v);
  }
  for (const c of [].concat(children)) if (c) node.appendChild(c);
  return node;
}

const meterListeners = [];
const syncedValueEls = {};

function buildSliderRow(spec) {
  const value = el("span", { class: "value", text: "–" });
  const label = el("span", { class: "label", text: spec.label });
  const track = el("div", { class: "track", role: "slider", tabindex: "0", "aria-label": spec.label,
    "aria-valuemin": "0", "aria-valuemax": "100" },
    [el("div", { class: "rail" }), spec.meter ? el("div", { class: "meter" }) : null, el("div", { class: "fill" }), el("div", { class: "thumb" })]);
  const head = el("div", { class: "row-head" }, [label, value]);
  const row = el("div", { class: "row", "data-param": spec.id, title: TIPS[spec.id] || "" }, [head, track]);

  if (spec.sync) {
    const syncButton = el("button", { class: "sync", "aria-pressed": "false", "aria-label": spec.label + " tempo sync", text: "sync" });
    label.appendChild(syncButton);
    const select = el("select", { class: "division", "aria-label": spec.label + " note value" });
    row.appendChild(el("div", { class: "division-slot" }, [select]));
    bindSelect(select, spec.div);
    bindToggleButton(syncButton, spec.sync, (on) => { row.classList.toggle("synced", on); strip && strip.request(); });
    syncedValueEls[spec.id] = { value, sync: spec.sync, div: spec.div };
  }

  bindSlider(row, spec.id, spec.meter ? { meter: (fn) => meterListeners.push(fn) } : {});
  return row;
}

function buildTimingRow() {
  const modes = el("div", { class: "segmented", role: "group", "aria-label": "Timing mode" },
    ["Free", "Tempo", "Hybrid"].map((m) => el("button", { "aria-pressed": "false", text: m })));
  const select = el("select", { class: "division", "aria-label": "Timing note value" });
  const row = el("div", { class: "row static", title: TIPS.TIMING_MODE }, [
    el("div", { class: "row-head" }, [el("span", { class: "label", text: "Timing" })]),
    el("div", { class: "inline" }, [modes, select]),
  ]);
  bindSegmented(modes, "TIMING_MODE");
  bindSelect(select, "TIMING_DIV");
  subscribe("TIMING_MODE", (p) => { select.disabled = p.value < 0.25; });
  return row;
}

function buildControls() {
  const root = $("#controls");
  for (const group of GROUPS) {
    const g = el("div", { class: "group" }, [el("h2", { text: group.title })]);
    for (const spec of group.rows) g.appendChild(spec.kind === "timing" ? buildTimingRow() : buildSliderRow(spec));
    root.appendChild(g);
  }

  const help = $("#helpList");
  for (const group of GROUPS)
    for (const spec of group.rows)
      if (TIPS[spec.id]) { help.appendChild(el("dt", { text: spec.label })); help.appendChild(el("dd", { text: TIPS[spec.id] })); }
}

// ---- echo window ------------------------------------------------------------------
const DIVISION_QUARTERS = [1 / 24, 1 / 16, 1 / 12, 1 / 8, 1 / 6, 1 / 4, 1 / 3, 1 / 2, 2 / 3, 1, 2, 3, 4];
let bpm = 120;

function effectiveWindowMs(which) {
  const id = which === "min" ? "DELAY_MIN" : "DELAY_MAX";
  const ms = params.get(id + "_MS"), sync = params.get(id + "_SYNC"), div = params.get(id + "_DIV");
  if (!ms) return which === "min" ? 60 : 6000;
  if (sync && sync.value >= 0.5 && div) {
    const index = Math.round(div.value * (DIVISION_QUARTERS.length - 1));
    return (DIVISION_QUARTERS[index] * 60000) / bpm;
  }
  return fromNormalised(ms, ms.value);
}

function formatMs(ms) {
  return ms < 1000 ? Math.round(ms) + " ms" : (ms / 1000).toFixed(ms < 10000 ? 2 : 1) + " s";
}

let strip = null;
let lastDragDivision = -1;

function onStripDrag(which, ms, phase) {
  const base = which === "min" ? "DELAY_MIN" : "DELAY_MAX";
  const sync = params.get(base + "_SYNC");
  if (sync && sync.value >= 0.5) {
    const index = nearestDivision(ms, bpm);
    if (phase === "start") lastDragDivision = -1;
    if (index !== lastDragDivision) {
      lastDragDivision = index;
      call("setValueOnce", base + "_DIV", index / (DIVISION_QUARTERS.length - 1));
    }
    return;
  }
  const id = base + "_MS";
  const p = params.get(id);
  if (!p) return;
  if (phase === "start") call("beginGesture", id);
  const norm = toNormalised(p, ms);
  applyParam({ id, value: norm });   // move the handle now; text follows from C++
  call("setValue", id, norm);
  if (phase === "end") call("endGesture", id);
}

function refreshSyncedValues() {
  for (const [id, info] of Object.entries(syncedValueEls)) {
    const sync = params.get(info.sync), div = params.get(info.div);
    if (!sync || sync.value < 0.5 || !div) continue;
    const which = id === "DELAY_MIN_MS" ? "min" : "max";
    info.value.textContent = div.text + " · " + formatMs(effectiveWindowMs(which));
  }
}

// ---- presets, compare, bypass, help -------------------------------------------------
// The preset selection, its "edited" state and the A/B slots live in the plugin
// (PresetManager); every preset call returns them and "presets" events push the
// changes the page didn't make.
let presets = { list: [], current: "", currentName: "", modified: false, compare: 0 };
let listSignature = "";

function renderPresets(next) {
  if (!next) return;
  presets = next;
  $("#presetName").textContent = presets.currentName || "Custom";
  $("#presetModified").hidden = !(presets.current && presets.modified);
  document.querySelectorAll(".ab button").forEach((b) =>
    b.setAttribute("aria-pressed", String(Number(b.dataset.slot) === presets.compare)));

  // Rebuild the menu only when its entries or selection change, so an open menu
  // keeps focus (and a pending delete) while the "edited" mark comes and goes.
  const signature = presets.current + "|" + presets.list.map((p) => p.key).join(",");
  if (signature === listSignature) return;
  listSignature = signature;

  const list = $("#presetList");
  list.innerHTML = "";
  const section = (title, items) => {
    if (!items.length) return;
    list.appendChild(el("div", { class: "group-label", text: title }));
    for (const item of items) {
      const b = el("button", { role: "option", "aria-selected": String(item.key === presets.current), text: item.name });
      b.addEventListener("click", () => { call("loadPreset", item.key).then(renderPresets); closeMenu(); });
      list.appendChild(item.user ? el("div", { class: "preset-row" }, [b, buildDeleteButton(item)]) : b);
    }
  };
  section("Factory", presets.list.filter((p) => !p.user));
  section("Yours", presets.list.filter((p) => p.user));
}

// Two clicks to delete: the first asks, the second moves the file to the trash.
function buildDeleteButton(item) {
  const button = el("button", { class: "delete", title: "Delete preset", "aria-label": "Delete " + item.name, text: "×" });
  const disarm = () => { button.classList.remove("confirm"); button.textContent = "×"; button.setAttribute("aria-label", "Delete " + item.name); };
  button.addEventListener("click", (e) => {
    e.stopPropagation();
    if (!button.classList.contains("confirm")) {
      button.classList.add("confirm");
      button.textContent = "Delete?";
      button.setAttribute("aria-label", "Confirm deleting " + item.name);
      return;
    }
    call("deletePreset", item.key).then((result) => {
      renderPresets(result);
      ($("#presetList [aria-selected='true']") || $("#presetList button") || $("#saveName")).focus();
    });
  });
  button.addEventListener("blur", disarm);
  return button;
}

// Saving over an existing preset takes a second Save, after the note says so.
let replaceName = null;
function setReplacePrompt(name) {
  replaceName = name;
  $("#saveButton").textContent = name ? "Replace" : "Save";
  $("#saveNote").hidden = !name;
  $("#saveNote").textContent = name ? "\u201c" + name + "\u201d already exists. Replace it?" : "";
}

function openMenu() {
  $("#presetMenu").hidden = false;
  $("#presetButton").setAttribute("aria-expanded", "true");
  const selected = $("#presetList [aria-selected='true']") || $("#presetList button");
  if (selected) selected.focus();
}
function closeMenu() {
  setReplacePrompt(null);
  $("#presetMenu").hidden = true;
  $("#presetButton").setAttribute("aria-expanded", "false");
}

function wireHeader() {
  $("#presetButton").addEventListener("click", () => ($("#presetMenu").hidden ? openMenu() : closeMenu()));
  $("#prevPreset").addEventListener("click", () => call("stepPreset", -1).then(renderPresets));
  $("#nextPreset").addEventListener("click", () => call("stepPreset", 1).then(renderPresets));
  $("#saveForm").addEventListener("submit", (e) => {
    e.preventDefault();
    const name = $("#saveName").value.trim();
    if (!name) { $("#saveName").focus(); return; }
    call("savePreset", name, replaceName === name).then((result) => {
      renderPresets(result);
      if (result && result.exists) { setReplacePrompt(name); return; }
      if (result && result.saved) { $("#saveName").value = ""; closeMenu(); }
    });
  });
  $("#saveName").addEventListener("input", () => setReplacePrompt(null));
  document.addEventListener("pointerdown", (e) => {
    if (!$("#presetMenu").hidden && !e.target.closest(".presets")) closeMenu();
  });

  document.querySelectorAll(".ab button").forEach((b) =>
    b.addEventListener("click", () => call("compare", Number(b.dataset.slot)).then(renderPresets)));

  bindCheckbox($("#bypass"), "BYPASS");
  subscribe("BYPASS", (p) => $("#app").classList.toggle("bypassed", p.value >= 0.5));

  $("#initButton").addEventListener("click", () => call("resetAll").then(renderPresets));

  $("#helpButton").addEventListener("click", () => { $("#help").hidden = false; $("#helpClose").focus(); });
  $("#helpClose").addEventListener("click", () => { $("#help").hidden = true; $("#helpButton").focus(); });

  document.addEventListener("keydown", (e) => {
    if (e.key === "Escape") { closeMenu(); $("#help").hidden = true; }
    if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === "r") { e.preventDefault(); location.reload(); }
  });
  document.addEventListener("contextmenu", (e) => { if (!e.target.closest("input")) e.preventDefault(); });
}

// ---- start ----------------------------------------------------------------------------
buildControls();
wireHeader();

const field = new Field($("#field"), $("#fieldEmpty"));
strip = new Strip($("#strip"), {
  getWindow: () => ({ min: effectiveWindowMs("min"), max: effectiveWindowMs("max") }),
  onDrag: onStripDrag,
});
for (const id of ["DELAY_MIN_MS", "DELAY_MAX_MS", "DELAY_MIN_SYNC", "DELAY_MAX_SYNC", "DELAY_MIN_DIV", "DELAY_MAX_DIV"])
  subscribe(id, () => { strip.request(); refreshSyncedValues(); });

on("param", applyParam);
on("presets", renderPresets);
on("frame", (frame) => {
  const particles = decodeParticles(frame.p);
  const count = Math.min(frame.n | 0, particles.length >> 2);
  if (frame.bpm && frame.bpm !== bpm) { bpm = frame.bpm; refreshSyncedValues(); }
  field.update(particles, count, [frame.wmin, frame.wmax]);
  strip.update(particles, count);

  const threshold = params.get("THRESHOLD");
  if (threshold) {
    const thresholdDb = fromNormalised(threshold, threshold.value);
    const level01 = Math.min(1, Math.max(0, (frame.level - threshold.start) / (threshold.end - threshold.start)));
    meterListeners.forEach((fn) => fn(level01, frame.level >= thresholdDb));
  }
});

call("getState").then((state) => {
  if (state.dropHeight !== undefined) field.setDropHeight(state.dropHeight);
  state.params.forEach(applyParam);
  renderPresets(state.presets);
  refreshSyncedValues();
  call("log", "ready: " + state.params.length + " params, " + state.presets.list.length + " presets, drop height " + state.dropHeight);
  const init = window.__JUCE__ && window.__JUCE__.initialisationData;
  if (init && [].concat(init.selftest)[0]) selfTest();
});

// PD_UI_SELFTEST=1: exercise the bridge end to end and log the results.
async function selfTest() {
  const log = (m) => call("log", "selftest: " + m);
  const wait = (ms) => new Promise((r) => setTimeout(r, ms));
  let frames = 0, maxParticles = 0;
  on("frame", (f) => { frames++; maxParticles = Math.max(maxParticles, f.n | 0); });

  const mixBefore = params.get("MIX").text;
  await call("setValueOnce", "MIX", 0.5);
  await wait(200);
  log("MIX " + mixBefore + " -> " + params.get("MIX").text);

  await call("setText", "DELAY_MAX_MS", "2.5 s");
  await wait(200);
  log("typed 2.5 s -> DELAY_MAX_MS " + params.get("DELAY_MAX_MS").text);

  await call("setText", "WET_LP", "8k");
  await wait(200);
  log("typed 8k -> WET_LP " + params.get("WET_LP").text);

  const p1 = await call("stepPreset", 1);
  log("next preset -> " + p1.currentName + " (" + p1.current + ")");
  const ab = await call("compare", 1);
  log("compare -> slot " + ab.compare);
  await call("compare", 0);
  const reset = await call("resetAll");
  await wait(200);
  log("init -> preset '" + reset.currentName + "', MIX " + params.get("MIX").text + ", DELAY_MAX_MS " + params.get("DELAY_MAX_MS").text);

  // User presets: save, refuse a silent overwrite, replace, the pushed "edited"
  // mark, then delete (the file goes to the trash).
  const name = "__pd_selftest__";
  const saved = await call("savePreset", name, false);
  const again = await call("savePreset", name, false);
  const replaced = await call("savePreset", name, true);
  log("save -> saved " + saved.saved + "; again -> exists " + again.exists + "; replace -> saved " + replaced.saved + ", current " + replaced.current);
  let pushed = null;
  on("presets", (p) => { pushed = p; });
  await call("setValueOnce", "MIX", 0.2);
  await wait(300);
  log("edit -> presets event " + (pushed ? "modified " + pushed.modified : "missing"));
  const removed = await call("deletePreset", "u:" + name);
  log("delete -> deleted " + removed.deleted + ", current '" + removed.current + "', still listed " + removed.list.some((p) => p.key === "u:" + name));

  await wait(2500);
  log("frames in 2.5 s: " + frames + ", max live particles: " + maxParticles);
}
