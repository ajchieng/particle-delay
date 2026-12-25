#!/bin/bash
# A/B benchmark: native juce::Graphics particle view vs WebView/WebGL view.
# Each run: launch silent with synthetic hits, warm up, sample CPU with top over
# ~15 s, read memory with footprint, then quit. For web runs, WebKit helper
# processes that appeared after launch are attributed to the app.
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP="$ROOT/build/ParticleDelay_artefacts/Release/Standalone/Particle Delay.app/Contents/MacOS/Particle Delay"
OUT="${OUT:-$ROOT/build/bench}"
mkdir -p "$OUT"

webkit_pids() { pgrep -f "com.apple.WebKit\.(WebContent|GPU|Networking)" | sort; }

mem_mb() { # phys footprint in MB
  footprint -p "$1" 2>/dev/null | awk '/Footprint:/ {for (i=1;i<=NF;i++) if ($i=="Footprint:") {v=$(i+1); u=$(i+2)}; if (u ~ /KB/) v/=1024; if (u ~ /GB/) v*=1024; print v; exit}'
}

run() {
  local mode=$1 particles=$2 tag="${1}_${2}"
  local before; before=$(webkit_pids)
  # web = the WebView editor (default); native = the previous JUCE editor;
  # none = the native editor with an empty particle view (baseline).
  local view=()
  case $mode in
    native) view=(PD_NATIVE_UI=1) ;;
    none)   view=(PD_NATIVE_UI=1 PD_PARTICLE_VIEW=none) ;;
  esac
  env "${view[@]}" PD_BENCH=1 PD_BENCH_HITS=1 PD_BENCH_PARTICLES=$particles \
    "$APP" > "$OUT/$tag.log" 2>&1 &
  local pid=$!
  sleep 10
  local helpers; helpers=$(comm -13 <(echo "$before") <(webkit_pids) | tr '\n' ' ')
  local pids="$pid $helpers"
  local args=""; for p in $pids; do args="$args -pid $p"; done
  # 4 samples, 5 s apart; the first top sample has no CPU delta, so skip it.
  top -l 4 -s 5 -stats pid,cpu $args > "$OUT/$tag.top"
  local cpu; cpu=$(awk -v n=0 '/^PID/ {n++; next} n>=2 && $1 ~ /^[0-9]+$/ {s[$1]+=$2; c[$1]++}
      END {for (p in s) printf "%s=%.1f ", p, s[p]/c[p]}' "$OUT/$tag.top")
  local mem=""; for p in $pids; do mem="$mem $p=$(mem_mb $p)"; done
  local fps; fps=$(grep -o "fps=[0-9.]* msgs/s=[0-9.]* particles=[0-9]*" "$OUT/$tag.log" | tail -2 | tr '\n' ' ')
  echo "$tag | app=$pid helpers=[$helpers] | cpu% $cpu| memMB$mem | $fps"
  kill "$pid"; wait "$pid" 2>/dev/null; sleep 4
}

# Three interleaved rounds so drift and background noise hit every view alike.
for round in 1 2 3; do
  for particles in 8 32; do
    for mode in none native web; do
      echo -n "r$round "; run $mode $particles
    done
  done
done
