# Particle Delay

A physics-inspired delay plugin (JUCE / AU + Standalone). Every detected input
transient is captured in stereo and launches a burst of virtual **particles**.
Each floor bounce replays that particle's own captured hit:

| Particle property | Controls |
|-------------------|----------|
| x position        | stereo **pan** (0 = left, 1 = right) |
| time since hit    | whether the bounce is inside the audible **delay window** |
| energy            | echo **gain** (decays over time) |
| speed             | **brightness** (low-pass cutoff of the echo) |

Gravity can run freely, lock the first bounce to a tempo division, or offset a
tempo-locked fall in Hybrid mode. Bounce, scatter and decay shape the later
motion so the echo train accelerates and evolves instead of repeating on a
fixed grid.

## Controls

See [PARAMETER_GUIDE.md](PARAMETER_GUIDE.md) for a detailed explanation of
every control and how the parameters interact.

| Param | Range | Default | Meaning |
|-------|-------|---------|---------|
| Mix       | 0–100 %        | 35 %     | Dry/wet blend |
| Particles | 1–32           | 8        | Particles launched per transient |
| Gravity   | 0.0625x–16x    | 1.0x     | Free timing speed or Hybrid offset |
| Timing Mode | Free / Tempo / Hybrid | Free | How particle fall timing is calculated |
| Timing Division | note values | 1/4 | Note value for Tempo and Hybrid timing |
| Bounce    | 10–99 %        | 72 %     | Velocity/energy kept after a floor hit |
| Scatter   | 0–100 %        | 50 %     | Randomness of launch positions/velocities |
| Decay     | 26 ms–28 s     | 553 ms   | Particle energy half-life (how long particles live) |
| Capture Length | 80–500 ms | 250 ms | Maximum captured body of each detected hit |
| Smoothness | 0–100 % | 50 % | Replay attack/release fade length |
| Delay Min | 1–20000 ms / sync | 60 ms | Start of the audible bounce window |
| Delay Max | 1–20000 ms / sync | 6000 ms | End of the audible bounce window |
| Threshold | -60–0 dB       | -16.5 dB | Minimum hit level needed to spawn particles |
| Output    | -24–+12 dB     | 0 dB     | Output gain |

The editor shows a live view of the particle box so you can watch the echoes
being scattered.

## How it works

- **TransientDetector** — a fast peak envelope is compared with a slow
  running-level envelope; an onset fires when the fast one jumps ~6 dB above the
  running level and clears Threshold, with a 50 ms cooldown. Hits are detected
  over sustained beds, and one drum hit spawns particles once.
- **ParticleSystem** — advances particle physics at a fixed **250 Hz control
  rate** (independent of the host sample rate). The timing mode determines the
  first fall time; bounce/scatter/decay shape later motion. Floor contacts emit
  `EchoEvent`s. Each contact's time is interpolated inside its tick and measured
  from the hit's own sample, so echoes keep a fixed distance from the hit
  instead of snapping to the 4 ms tick grid (Tempo mode lands on the note value).
- **CapturedHitBank** — adaptively records 80 ms up to the selected maximum,
  trims a decayed tail after 20 ms of silence, and keeps up to 16 hits separate.
- **Delay sync** — independent buttons for Delay Min and Delay Max convert
  musical note divisions to milliseconds using the host BPM.
- **Replay voices** — each audible bounce starts, on its exact sample, at the
  beginning of its own captured stereo hit. Adjustable fades, overlap normalization, and a linked
  -1 dB limiter keep dense clouds controlled.

The audio thread does no allocation, locking, or I/O: capture, particle, and replay stores
are pre-reserved and capped, and full slots are recycled in place.

## Building

Requires CMake ≥ 3.25, git, and a C++17 toolchain (Xcode on macOS, Visual Studio
2022 or later on Windows). JUCE 8.0.13 is fetched automatically at configure time (a
shallow clone of the pinned tag into the build tree), so no separate checkout is
needed:

```sh
cmake -B build -G Xcode          # Windows: cmake -B build (uses the newest Visual Studio)
cmake --build build --config Release
```

On Windows the editor is a WebView2 page, and the build links the WebView2
loader statically from the `Microsoft.Web.WebView2` NuGet package. Install it
once from PowerShell (this is the version JUCE 8.0.13 asks for):

```powershell
Register-PackageSource -provider NuGet -name nugetRepository -location https://www.nuget.org/api/v2
Install-Package Microsoft.Web.WebView2 -Scope CurrentUser -RequiredVersion 1.0.3485.44 -Source nugetRepository
```

Or unpack the package anywhere and pass its parent folder with
`-DJUCE_WEBVIEW2_PACKAGE_LOCATION=...`, which is what CI does. Users only need
the WebView2 Runtime, which ships with Windows 11 and current Windows 10. Where it is
missing, the plugin opens its native editor instead.

To use a JUCE checkout you already have (offline builds, or sharing one clone
between projects), point `JUCE_PATH` at it. It must be JUCE 8.0.13:

```sh
cmake -B build -G Xcode -DJUCE_PATH=/path/to/JUCE
```

Build settings worth knowing:

| Option | Default | Effect |
|--------|---------|--------|
| `PARTICLEDELAY_COPY_AFTER_BUILD` | `ON` | Copies the plugins into the system plug-in folders after each build (`~/Library/Audio/Plug-Ins/…` on macOS; `C:\Program Files\Common Files\VST3` on Windows, which needs an elevated shell). CI sets it `OFF`. |
| `PARTICLEDELAY_BUILD_TESTS` | `OFF` | Adds the `ParticleDelayTests` console app (see below). |
| `CMAKE_OSX_ARCHITECTURES` | `arm64;x86_64` | Universal binary. Pass `arm64` for a faster local build. |
| `CMAKE_OSX_DEPLOYMENT_TARGET` | `10.15` | Minimum macOS version. |

On Windows the MSVC runtime is linked statically, so users don't need the VC++
redistributable.

Artefacts land in `build/ParticleDelay_artefacts/Release/`. Validate the AU
with:

```sh
auval -v aufx Ptd1 Chng
```

### Tests

An offline DSP test harness (no DAW needed) checks hit capture, replay shaping,
limiting, transient detection, and particle/source ownership:

```sh
cmake -B build -G Xcode -DPARTICLEDELAY_BUILD_TESTS=ON
cmake --build build --config Release --target ParticleDelayTests
./build/ParticleDelayTests_artefacts/Release/ParticleDelayTests
```

### Continuous integration

[`.github/workflows/build.yml`](.github/workflows/build.yml) runs on every push
to `main` and on pull requests, on macOS and Windows. It configures with the
tests enabled, builds Release, runs `ParticleDelayTests`, runs
[pluginval](https://github.com/Tracktion/pluginval) at strictness 10 on the VST3
(and on the AU on macOS), runs `auval` on macOS, and builds unsigned installers
with the packaging scripts below. The plugins and installers are uploaded as
workflow artifacts. CI artifacts are unsigned and only for testing.

### Release packaging

Both scripts package an existing Release build in `build/` (configure with
`-DPARTICLEDELAY_COPY_AFTER_BUILD=OFF` for release builds) and write the
installer to `dist/`. The version comes from `project(... VERSION)` in
`CMakeLists.txt`.

**macOS** — [`scripts/package_mac.sh`](scripts/package_mac.sh) builds
`dist/ParticleDelay-<version>-macOS.pkg`, which installs the AU into
`/Library/Audio/Plug-Ins/Components` and the VST3 into
`/Library/Audio/Plug-Ins/VST3` (each can be deselected in the installer).
Signing and notarization are driven by environment variables. Each step is
skipped, with a message, when its variable is unset, which gives an unsigned
test package:

| Variable | Used for |
|----------|----------|
| `DEVELOPER_ID_APP` | `codesign` of the AU and VST3 with hardened runtime, e.g. `"Developer ID Application: Name (TEAMID)"` |
| `DEVELOPER_ID_INSTALLER` | Signing the `.pkg`, e.g. `"Developer ID Installer: Name (TEAMID)"` |
| `NOTARY_PROFILE` | `xcrun notarytool submit --wait` then `xcrun stapler staple`. Create the profile once with `xcrun notarytool store-credentials`. Needs both identities. |

```sh
DEVELOPER_ID_APP="Developer ID Application: …" \
DEVELOPER_ID_INSTALLER="Developer ID Installer: …" \
NOTARY_PROFILE=particle-delay-notary \
  scripts/package_mac.sh
```

`BUILD_DIR`, `BUILD_CONFIG`, `VERSION` and `OUT_DIR` override the defaults.

**Windows** — [`scripts/package_win.iss`](scripts/package_win.iss) is an
[Inno Setup 6](https://jrsoftware.org/isinfo.php) script that installs
`Particle Delay.vst3` into `C:\Program Files\Common Files\VST3`
(`{commoncf64}\VST3`):

```bat
iscc /DAppVersion=0.1.0 scripts\package_win.iss
```

Code signing with Azure Trusted Signing is stubbed out in comments at the top of
the script: sign the plugin DLL with `signtool` before running ISCC, then enable
the `SignTool` lines so the installer and uninstaller are signed too.

## Starting points / presets

The factory preset menu includes practical starting points for common sources.
The current preset (marked "edited" once a control moves off it) and both A/B
compare slots are saved with the host session, so they survive closing the
plugin window and reopening the project. User presets can be replaced (after a
confirmation) or deleted (to the trash) from the same menu.

| Preset | Use |
|--------|-----|
| Subtle Scatter | Low-mix insert effect for gentle movement |
| Bouncing Ball | The core bouncing-delay sound |
| Chaos Cloud | Dense, dramatic particle scatter |
| Lush | Diffused SPACE-panel echo cloud |
| Drum Tight Slap | Short, controlled drum echo |
| Drum Room Scatter | Wider drum-loop movement |
| Snare Ghosts | Snare repeats without a huge tail |
| Vocal Doubler Cloud | Subtle vocal width and motion |
| Vocal Throw | More obvious delay throw for sends or automation |
| Piano Sparkle | Bright, light repeats for chords |
| Guitar Halo | Mid-width ambience for guitar or synth plucks |
| Dub Send | Darker, feedback-forward return effect |
| Ambient Wash | Long, diffuse, softened tail |
| Bass Safe Space | High-passed wet signal so lows stay clean |
| Wide Micro Scatter | Subtle stereo texture at low mix |

## Sound design targets

Snare → scattered rhythmic taps · drum loop → bouncing ghost echoes · piano
chord → sparkling fragments · vocal → stereo ghost repeats · synth stab →
glitchy spatial delay.
