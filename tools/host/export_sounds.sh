#!/bin/sh
# Export every game sound as a WAV stem: tools/host/export_sounds.sh out_dir
cd "$(dirname "$0")/../.." || exit 1
OUT=${1:-/tmp/pinmantis_stems}
mkdir -p "$OUT/testlab" "$OUT/shared" "$OUT/pixelprey" "$OUT/breakshot" "$OUT/backnine" "$OUT/strike" "$OUT/royal" "$OUT/twentyone" "$OUT/legend" "$OUT/tower"
g++ -std=gnu++17 -O2 -w -o /tmp/export_sounds tools/host/export_sounds.cpp src/engine/audio.cpp src/engine/tuning.cpp -lm && /tmp/export_sounds "$OUT"
