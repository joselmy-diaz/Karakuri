#!/bin/sh
# Los juegos de examples/ se abren sin errores.
# uso: examples.sh <kintsugictl> <esta carpeta> <Karakuri/examples>
set -u
CTL=$1; GAMES=$3
export ASAN_OPTIONS="${ASAN_OPTIONS:-}:detect_leaks=0" VM_LOG_LEVEL=ERROR KARAKURI_FRAME_TIME=0.0166666667
# TSan espera 1 s al acabar cada proceso, y aquí hay muchos: 50 ms.
export TSAN_OPTIONS="${TSAN_OPTIONS:-} atexit_sleep_ms=50"
unset TRAMA_RENDERER TRAMA_VSYNC TRAMA_CAPTURE TRAMA_SCALE
fails=0
check() { if eval "$2"; then printf '  ok   %s\n' "$1"; else printf '  MAL  %s\n' "$1"; fails=$((fails + 1)); fi; }

for f in "$GAMES"/*.pz; do
    grep -q "^!# module$" "$f" && continue   # lo usa otro ejemplo
    out=$(SDL_VIDEODRIVER=dummy TRAMA_FRAMES=5 "$CTL" "$f" 2>&1)
    check "ejemplo $(basename "$f")" 'case "$out" in *❌*|*⚠*) echo "$out"; false;; esac'
done
[ "$fails" = 0 ]
