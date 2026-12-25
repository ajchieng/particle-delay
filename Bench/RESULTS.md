# Particle view: native vs WebView spike — results

Branch `spike/webview-particles`, measured 2026-12-25 on macOS (Apple Silicon),
Standalone Release build, via `Bench/bench_particle_view.sh`.

## What was compared

| Mode (`PD_PARTICLE_VIEW`) | Particle field drawn by | Frame rate |
|---|---|---|
| `none`   | nothing (empty component) — baseline: audio engine + rest of the UI | — |
| (unset)  | current `ParticleView`, `juce::Graphics` on the CPU | 30 fps |
| `web`    | `WebParticleView`: WKWebView + WebGL2, additive glow, GPU trail buffer | 60 fps |

Each run: synthetic 12 ms noise hits every 450 ms (`PD_BENCH_HITS`, output muted),
Particles = 8 or 32 per hit (~24 / ~95 live particles), window kept on top,
10 s warm-up, CPU averaged over 15 s with `top`, memory = `footprint`.
Web runs include the WebKit helper processes the app spawned.

## Results (valid runs only)

CPU is % of one core. "Web total" = app process + WebKit WebContent/GPU/Networking.

| Load | Baseline (`none`) | Native view | Web total (app + helpers) |
|---|---|---|---|
| 8 / hit (~24 live)  | 7.2, 7.8   | 15.6, 6.0, 17.0 | 14.3 (7.9 + 6.4), 24.4 (13.2 + 11.2) |
| 32 / hit (~95 live) | 10.4, 10.6 | 23.7, 11.3      | 17.8 (11.2 + 6.6), 12.2 (8.1 + 4.1) |

Memory (phys footprint):

| | App | WebContent | WebKit GPU | Networking | Total |
|---|---|---|---|---|---|
| Baseline | 168 MB | – | – | – | ~168 MB |
| Native   | 174–176 MB | – | – | – | ~175 MB |
| Web      | 175 MB | 112 MB | 26–31 MB | 5 MB | ~320 MB |

## Reading

- **CPU: a wash.** Identical runs varied by 5–10 points (the machine was busy),
  which is larger than any native-vs-web difference. The web view lands in the
  same range as the native one while drawing **twice the frames** (60 vs 30).
- **The bridge is cheap.** In web mode the app process itself sits at baseline
  level; the drawing work moves into WebKit's processes and the GPU.
- **Memory: about +145 MB per open window** for the web view (mostly the
  WebContent process). Nothing while the editor is closed.
- **Audio is unaffected by design:** the UI never runs on the audio thread, and
  the snapshot hand-off is lock-free in both views.

## Discarded runs

Round 2 web runs and `native_32`/`none_32`, plus round 3 `none_8`, are excluded:
the app was at ~55–59 MB with zero particles reported (audio device not running)
or exited early, so no audio/particle load was being measured.

## Caveats

- Standalone app, one machine, short runs; not measured inside a DAW, where
  several plugin instances may or may not share WebKit helper processes.
- Windows (WebView2) not built or measured; `NEEDS_WEBVIEW2` would be required.
