// The figure: a live particle field drawn like a physics diagram, and the echo
// window strip below it (a log time axis from 1 ms to 20 s).
//
// Particles arrive ~60 Hz as packed float32 quads { x, y, energy, elapsedMs };
// x = pan (0 left .. 1 right), y = height (0 top .. 1 floor), elapsedMs = time
// since the hit that spawned the particle (the clock the echo window uses).
// Ink for motion, blue only for what is heard: floor contacts whose elapsedMs
// falls inside the window, and the window itself.

const reducedMotion = window.matchMedia("(prefers-reduced-motion: reduce)");

// Canvas colours come from the stylesheet's variables, so the figure follows
// the light/dark appearance with the rest of the page. Re-read when the
// appearance changes; each canvas registers a redraw for that moment.
const darkScheme = window.matchMedia("(prefers-color-scheme: dark)");
const theme = {};
const themeListeners = [];
function readTheme() {
  const css = getComputedStyle(document.documentElement);
  for (const name of ["paper", "ink", "muted", "faint", "grid", "blue", "blue-wash", "mono"])
    theme[name] = css.getPropertyValue("--" + name).trim();
}
readTheme();
darkScheme.addEventListener("change", () => {
  readTheme();
  for (const redraw of themeListeners) redraw();
});

function setupCanvas(canvas, cssW, cssH) {
  const dpr = window.devicePixelRatio || 1;
  canvas.width = Math.round(cssW * dpr);
  canvas.height = Math.round(cssH * dpr);
  const ctx = canvas.getContext("2d");
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  return ctx;
}

export function decodeParticles(b64) {
  const bin = atob(b64 || "");
  const bytes = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
  return new Float32Array(bytes.buffer, 0, bytes.length >> 2);
}

// ---- particle field ------------------------------------------------------------
export class Field {
  constructor(canvas, emptyNote) {
    this.W = 904; this.H = 240;
    this.top = 10; this.floorY = this.H - 22;
    // Particles are dropped from this height and never bounce above it, so it
    // maps to the top of the canvas (the plugin sends the real value).
    this.dropHeight = 0.5;
    this.ctx = setupCanvas(canvas, this.W, this.H);
    this.emptyNote = emptyNote;

    // Offscreen trail buffer: faded each frame, particles stamped into it.
    this.trail = document.createElement("canvas");
    this.trailCtx = setupCanvas(this.trail, this.W, this.H);

    this.particles = new Float32Array(0);
    this.count = 0;
    this.window = [60, 6000];
    this.rings = [];
    this.lastActive = 0;
    this.raf = 0;
    themeListeners.push(() => {
      // Old trail stamps carry the previous ink colour: drop them.
      this.trailCtx.clearRect(0, 0, this.W, this.H);
      this.request();
    });
    this.draw();
  }

  setDropHeight(height) {
    const next = Math.min(0.95, Math.max(0, Number(height) || 0));
    if (next === this.dropHeight) return;
    this.dropHeight = next;
    this.trailCtx.clearRect(0, 0, this.W, this.H);   // old stamps used the old scale
    this.request();
  }

  update(particles, count, windowMs) {
    this.particles = particles;
    this.count = count;
    this.window = windowMs;
    if (count > 0) this.lastActive = performance.now();
    this.detectContacts();
    this.request();
  }

  request() { if (!this.raf) this.raf = requestAnimationFrame(() => { this.raf = 0; this.draw(); }); }

  px(x) { return 4 + x * (this.W - 8); }
  py(y) { return this.top + ((y - this.dropHeight) / (1 - this.dropHeight)) * (this.floorY - this.top); }

  // Floor contacts: no particle ids, so a particle at the floor spawns a ring
  // unless one was just spawned within a few pixels.
  detectContacts() {
    const now = performance.now();
    const [wmin, wmax] = this.window;
    for (let i = 0; i < this.count; i++) {
      const y = this.particles[i * 4 + 1];
      if (y < 0.985) continue;
      const x = this.px(this.particles[i * 4]);
      const energy = this.particles[i * 4 + 2];
      const elapsed = this.particles[i * 4 + 3];
      if (this.rings.some((r) => Math.abs(r.x - x) < 6 && now - r.t0 < 140)) continue;
      this.rings.push({ x, t0: now, energy, heard: elapsed >= Math.min(wmin, wmax) && elapsed <= Math.max(wmin, wmax) });
    }
    if (this.rings.length > 200) this.rings.splice(0, this.rings.length - 200);
  }

  drawBackground(ctx) {
    const { W, floorY } = this;
    ctx.fillStyle = theme.paper;
    ctx.fillRect(0, 0, W, this.H);
    ctx.strokeStyle = theme.grid;
    ctx.lineWidth = 1;
    ctx.beginPath();
    for (let i = 1; i < 12; i++) { const x = Math.round((W * i) / 12) + 0.5; ctx.moveTo(x, 0); ctx.lineTo(x, floorY); }
    for (let i = 1; i < 5; i++) { const y = Math.round((floorY * i) / 5) + 0.5; ctx.moveTo(0, y); ctx.lineTo(W, y); }
    ctx.stroke();

    ctx.strokeStyle = theme.ink;
    ctx.globalAlpha = 0.25;
    ctx.beginPath();
    for (let x = 4; x < W; x += 10) { ctx.moveTo(x, floorY + 2); ctx.lineTo(x - 7, floorY + 9); }
    ctx.stroke();
    ctx.globalAlpha = 1;
    ctx.lineWidth = 1.5;
    ctx.beginPath(); ctx.moveTo(0, floorY + 0.75); ctx.lineTo(W, floorY + 0.75); ctx.stroke();

    ctx.fillStyle = theme.muted;
    ctx.font = "10px " + theme.mono;
    ctx.textBaseline = "alphabetic";
    ctx.textAlign = "left"; ctx.fillText("pan L", 0, this.H - 1);
    ctx.textAlign = "right"; ctx.fillText("pan R", W, this.H - 1);
    ctx.textAlign = "center"; ctx.fillText("floor", W / 2, this.H - 1);
  }

  draw() {
    const { ctx, trailCtx, W, H } = this;
    const now = performance.now();

    // Fade the trail toward transparent, then stamp the current positions: at
    // 60 fps the stamps form dotted paths, like a long-exposure diagram.
    trailCtx.globalCompositeOperation = "destination-out";
    trailCtx.fillStyle = "rgba(0,0,0,0.09)";
    trailCtx.fillRect(0, 0, W, H);
    trailCtx.globalCompositeOperation = "source-over";
    trailCtx.fillStyle = theme.ink;
    trailCtx.globalAlpha = 0.55;
    for (let i = 0; i < this.count; i++) {
      const x = this.px(this.particles[i * 4]), y = this.py(this.particles[i * 4 + 1]);
      trailCtx.fillRect(x - 0.6, y - 0.6, 1.2, 1.2);
    }
    trailCtx.globalAlpha = 1;

    this.drawBackground(ctx);
    ctx.drawImage(this.trail, 0, 0, W, H);

    // Floor contacts.
    const life = 650;
    this.rings = this.rings.filter((r) => now - r.t0 < life);
    for (const r of this.rings) {
      const t = (now - r.t0) / life;
      const radius = reducedMotion.matches ? 6 : 3 + t * 12 * (0.5 + r.energy * 0.5);
      ctx.globalAlpha = (1 - t) * (r.heard ? 1 : 0.6);
      ctx.strokeStyle = r.heard ? theme.blue : theme.faint;
      ctx.lineWidth = r.heard ? 1.4 : 1;
      ctx.beginPath(); ctx.arc(r.x, this.floorY, radius, 0, Math.PI * 2); ctx.stroke();
    }
    ctx.globalAlpha = 1;

    // Particles: ink dots sized by energy.
    ctx.fillStyle = theme.ink;
    for (let i = 0; i < this.count; i++) {
      const e = Math.min(1, Math.max(0, this.particles[i * 4 + 2]));
      const x = this.px(this.particles[i * 4]), y = this.py(this.particles[i * 4 + 1]);
      ctx.beginPath(); ctx.arc(x, y, 1.6 + e * 3.2, 0, Math.PI * 2); ctx.fill();
    }

    const idleFor = now - this.lastActive;
    this.emptyNote.classList.toggle("hidden", this.count > 0 || idleFor < 1500);

    // Keep animating while anything is visible: particles, rings or trails.
    if (this.count > 0 || this.rings.length > 0 || idleFor < 1500) this.request();
  }
}

// ---- echo window strip -----------------------------------------------------------
const DIVISION_QUARTERS = [1 / 24, 1 / 16, 1 / 12, 1 / 8, 1 / 6, 1 / 4, 1 / 3, 1 / 2, 2 / 3, 1, 2, 3, 4];

export class Strip {
  constructor(canvas, { getWindow, onDrag }) {
    this.canvas = canvas;
    this.W = 800; this.H = 36; this.pad = 16;
    this.ctx = setupCanvas(canvas, this.W, this.H);
    this.getWindow = getWindow; // -> { min, max } in ms (effective, after sync)
    this.onDrag = onDrag;       // (which: "min"|"max", ms, phase: "start"|"move"|"end")
    this.particles = new Float32Array(0);
    this.count = 0;
    this.raf = 0;
    themeListeners.push(() => this.request());
    this.bindPointer();
    this.request();
  }

  x(ms) { const t = Math.log10(Math.min(20000, Math.max(1, ms))) / Math.log10(20000); return this.pad + t * (this.W - 2 * this.pad); }
  ms(x) { const t = Math.min(1, Math.max(0, (x - this.pad) / (this.W - 2 * this.pad))); return Math.pow(10, t * Math.log10(20000)); }

  update(particles, count) { this.particles = particles; this.count = count; this.request(); }
  request() { if (!this.raf) this.raf = requestAnimationFrame(() => { this.raf = 0; this.draw(); }); }

  draw() {
    const { ctx, W, H } = this;
    const { min, max } = this.getWindow();
    const a = this.x(Math.min(min, max)), b = this.x(Math.max(min, max));
    const axisY = 14;
    ctx.clearRect(0, 0, W, H);

    ctx.fillStyle = theme["blue-wash"];
    ctx.fillRect(a, axisY - 8, b - a, 16);

    ctx.strokeStyle = theme.ink; ctx.lineWidth = 1;
    ctx.beginPath(); ctx.moveTo(0, axisY + 0.5); ctx.lineTo(W, axisY + 0.5); ctx.stroke();

    ctx.font = "10px " + theme.mono;
    ctx.fillStyle = theme.muted; ctx.textAlign = "center"; ctx.textBaseline = "alphabetic";
    for (const [ms, label] of [[1, "1 ms"], [10, "10 ms"], [100, "100 ms"], [1000, "1 s"], [10000, "10 s"]]) {
      const x = Math.round(this.x(ms)) + 0.5;
      ctx.beginPath(); ctx.moveTo(x, axisY - 3); ctx.lineTo(x, axisY + 4); ctx.stroke();
      ctx.fillText(label, x, H - 1);
    }

    // Each live particle at its time since the hit.
    for (let i = 0; i < this.count; i++) {
      const elapsed = this.particles[i * 4 + 3];
      const e = Math.min(1, Math.max(0, this.particles[i * 4 + 2]));
      if (elapsed < 1) continue;
      const x = Math.round(this.x(elapsed)) + 0.5;
      const heard = elapsed >= Math.min(min, max) && elapsed <= Math.max(min, max);
      ctx.globalAlpha = 0.25 + e * 0.75;
      ctx.strokeStyle = heard ? theme.blue : theme.faint;
      ctx.beginPath(); ctx.moveTo(x, axisY - 6); ctx.lineTo(x, axisY + 6); ctx.stroke();
    }
    ctx.globalAlpha = 1;

    ctx.fillStyle = theme.blue;
    ctx.fillRect(Math.round(a) - 3, axisY - 11, 6, 22);
    ctx.fillRect(Math.round(b) - 3, axisY - 11, 6, 22);

    if (this.count > 0) this.request();
  }

  bindPointer() {
    const c = this.canvas;
    c.addEventListener("pointerdown", (e) => {
      if (e.button !== 0) return;
      e.preventDefault();
      c.setPointerCapture(e.pointerId);
      const localX = (ev) => ev.clientX - c.getBoundingClientRect().left;
      const { min, max } = this.getWindow();
      const x0 = localX(e);
      const which = Math.abs(x0 - this.x(min)) <= Math.abs(x0 - this.x(max)) ? "min" : "max";
      this.onDrag(which, this.ms(x0), "start");
      const move = (ev) => this.onDrag(which, this.ms(localX(ev)), "move");
      const up = (ev) => {
        c.removeEventListener("pointermove", move);
        c.removeEventListener("pointerup", up);
        c.removeEventListener("pointercancel", up);
        this.onDrag(which, this.ms(localX(ev)), "end");
      };
      c.addEventListener("pointermove", move);
      c.addEventListener("pointerup", up);
      c.addEventListener("pointercancel", up);
    });
  }
}

// Nearest tempo division (index into DelaySync::divisions) for a time in ms.
export function nearestDivision(ms, bpm) {
  let best = 0, bestErr = Infinity;
  DIVISION_QUARTERS.forEach((q, i) => {
    const err = Math.abs(Math.log((q * 60000) / bpm) - Math.log(ms));
    if (err < bestErr) { bestErr = err; best = i; }
  });
  return best;
}
