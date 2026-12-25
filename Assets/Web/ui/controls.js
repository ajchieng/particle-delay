// Parameter state and the control bindings (sliders, segmented choices,
// selects, toggles). Values travel as JUCE-normalised 0..1; display text always
// comes from the parameter itself on the C++ side.
import { call } from "./bridge.js";

export const params = new Map();
const subscribers = new Map();

export function subscribe(id, fn) {
  if (!subscribers.has(id)) subscribers.set(id, []);
  subscribers.get(id).push(fn);
  if (params.has(id)) fn(params.get(id));
}

export function applyParam(update) {
  const merged = { ...(params.get(update.id) || {}), ...update };
  params.set(update.id, merged);
  (subscribers.get(update.id) || []).forEach((fn) => fn(merged));
}

const clamp01 = (v) => Math.min(1, Math.max(0, v));

function stepsOf(p) {
  return p && p.steps > 1 && p.steps < 1000 ? p.steps : 0;
}

function snap(p, norm) {
  const steps = stepsOf(p);
  return steps ? Math.round(norm * (steps - 1)) / (steps - 1) : norm;
}

// ---- slider ------------------------------------------------------------------
// The whole row is the drag surface: press on the track to jump there, drag
// anywhere for relative moves, hold Shift for 10x finer control (re-anchored
// when Shift changes mid-drag). Double-click the value to type; Alt/Cmd/Ctrl-
// click resets to default. Arrow keys step; Shift+arrow steps finer.
export function bindSlider(row, id, { format, meter } = {}) {
  const track = row.querySelector(".track");
  const valueEl = row.querySelector(".value");
  let norm = 0;
  let dragging = false;
  let pending = null;
  let raf = 0;

  const render = () => {
    row.style.setProperty("--v", norm);
    track.setAttribute("aria-valuenow", String(Math.round(norm * 100)));
  };

  subscribe(id, (p) => {
    if (!dragging) { norm = p.value; render(); }
    const text = format ? format(p) : p.text;
    if (!valueEl.querySelector("input")) valueEl.textContent = text;
    track.setAttribute("aria-valuetext", text);
  });

  const flush = () => {
    raf = 0;
    if (pending !== null) { call("setValue", id, pending); pending = null; }
  };
  const queue = () => {
    pending = norm;
    render();
    if (!raf) raf = requestAnimationFrame(flush);
  };

  row.addEventListener("pointerdown", (e) => {
    if (e.button !== 0 || e.target.closest("input, select, button")) return;
    if (row.classList.contains("synced")) return; // the note value is set by its select
    if (e.altKey || e.metaKey || e.ctrlKey) { call("resetParam", id); return; }
    if (e.detail > 1) return; // second click of a double-click: let dblclick edit

    e.preventDefault();
    track.focus({ preventScroll: true });
    row.setPointerCapture(e.pointerId);
    row.classList.add("active");
    dragging = true;
    call("beginGesture", id);

    const p = params.get(id);
    const rect = track.getBoundingClientRect();
    let anchorX = e.clientX;
    let anchorNorm = norm;
    let fine = e.shiftKey;

    if (e.target.closest(".track") && !fine) {
      norm = snap(p, clamp01((e.clientX - rect.left) / rect.width));
      anchorNorm = norm;
      queue();
    }

    const move = (ev) => {
      if (ev.shiftKey !== fine) { fine = ev.shiftKey; anchorX = ev.clientX; anchorNorm = norm; }
      const scale = fine ? 0.1 : 1;
      norm = snap(p, clamp01(anchorNorm + ((ev.clientX - anchorX) / rect.width) * scale));
      queue();
    };
    const up = () => {
      row.removeEventListener("pointermove", move);
      row.removeEventListener("pointerup", up);
      row.removeEventListener("pointercancel", up);
      if (raf) { cancelAnimationFrame(raf); flush(); }
      dragging = false;
      row.classList.remove("active");
      call("endGesture", id);
    };
    row.addEventListener("pointermove", move);
    row.addEventListener("pointerup", up);
    row.addEventListener("pointercancel", up);
  });

  valueEl.addEventListener("dblclick", () => editValue(valueEl, id));

  track.addEventListener("keydown", (e) => {
    const p = params.get(id);
    const steps = stepsOf(p);
    const step = steps ? 1 / (steps - 1) : e.shiftKey ? 0.001 : 0.01;
    let next = null;
    if (e.key === "ArrowRight" || e.key === "ArrowUp") next = norm + step;
    else if (e.key === "ArrowLeft" || e.key === "ArrowDown") next = norm - step;
    else if (e.key === "Home") next = 0;
    else if (e.key === "End") next = 1;
    else if (e.key === "Enter") { editValue(valueEl, id); e.preventDefault(); return; }
    else if (e.key === "Backspace" || e.key === "Delete") { call("resetParam", id); e.preventDefault(); return; }
    if (next === null) return;
    e.preventDefault();
    norm = snap(p, clamp01(next));
    render();
    call("setValueOnce", id, norm);
  });

  if (meter) {
    const meterEl = row.querySelector(".meter");
    meter((level01, hot) => {
      meterEl.style.setProperty("--level", level01);
      meterEl.classList.toggle("hot", hot);
    });
  }
}

function editValue(valueEl, id) {
  if (valueEl.querySelector("input")) return;
  const previous = valueEl.textContent;
  const input = document.createElement("input");
  input.className = "value-edit";
  input.value = previous.replace(/\s+/g, " ").trim();
  input.setAttribute("aria-label", "Type a value");
  valueEl.textContent = "";
  valueEl.appendChild(input);
  input.focus();
  input.select();

  let done = false;
  const finish = (commit) => {
    if (done) return;
    done = true;
    const text = input.value;
    valueEl.textContent = (params.get(id) || {}).text || previous;
    if (commit && text.trim() && text.trim() !== previous.trim()) call("setText", id, text);
  };
  input.addEventListener("keydown", (e) => {
    if (e.key === "Enter") { e.preventDefault(); finish(true); }
    else if (e.key === "Escape") { e.preventDefault(); finish(false); }
    e.stopPropagation();
  });
  input.addEventListener("blur", () => finish(true));
}

// ---- choices -------------------------------------------------------------------
export function bindSegmented(container, id) {
  const buttons = [...container.querySelectorAll("button")];
  buttons.forEach((b, i) =>
    b.addEventListener("click", () => call("setValueOnce", id, i / Math.max(1, buttons.length - 1))));
  subscribe(id, (p) => {
    const index = Math.round(p.value * Math.max(1, buttons.length - 1));
    buttons.forEach((b, i) => b.setAttribute("aria-pressed", String(i === index)));
  });
}

export function bindSelect(select, id) {
  let built = false;
  subscribe(id, (p) => {
    if (!built && p.choices) {
      select.innerHTML = "";
      p.choices.forEach((c, i) => select.add(new Option(c, String(i))));
      built = true;
    }
    select.value = String(Math.round(p.value * Math.max(1, (p.choices || []).length - 1)));
  });
  select.addEventListener("change", () => {
    const n = (params.get(id).choices || []).length;
    call("setValueOnce", id, Number(select.value) / Math.max(1, n - 1));
  });
}

export function bindCheckbox(input, id) {
  subscribe(id, (p) => { input.checked = p.value >= 0.5; });
  input.addEventListener("change", () => call("setValueOnce", id, input.checked ? 1 : 0));
}

export function bindToggleButton(button, id, onChange) {
  subscribe(id, (p) => {
    const on = p.value >= 0.5;
    button.setAttribute("aria-pressed", String(on));
    if (onChange) onChange(on);
  });
  button.addEventListener("click", (e) => {
    e.stopPropagation();
    call("setValueOnce", id, (params.get(id) || {}).value >= 0.5 ? 0 : 1);
  });
}
