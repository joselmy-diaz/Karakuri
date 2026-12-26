#!/bin/sh
# Karakuri: la lógica sin pantalla y los píxeles con la GPU (sin ventana, con
# el driver "offscreen" de SDL; si no hay OpenGL 3.3, esa parte se salta).
# uso: run.sh <kintsugictl> <esta carpeta> <Karakuri/examples>
set -u
CTL=$1; SRC=$2; GAMES=$3
export ASAN_OPTIONS="${ASAN_OPTIONS:-}:detect_leaks=0" VM_LOG_LEVEL=ERROR KARAKURI_FRAME_TIME=0.0166666667
unset TRAMA_RENDERER TRAMA_VSYNC TRAMA_CAPTURE TRAMA_SCALE
TMP=$(mktemp -d "${TMPDIR:-/tmp}/karakuri.XXXXXX")
trap 'rm -rf "$TMP"' EXIT INT TERM
fails=0
check() { if eval "$2"; then printf '  ok   %s\n' "$1"; else printf '  MAL  %s\n' "$1"; fails=$((fails + 1)); fi; }

game() { TRAMA_INPUT="$SRC/keys.txt" TRAMA_FRAMES=60 "$CTL" "$SRC/game.pz" 2>&1; }
logic() {
    check "$1: pasos fijos y teclas" \
        'echo "$out" | grep -qx "ok true steps 120 seconds 1 right 20 taps 1 up 1 clicks 1"'
    check "$1: sprites" 'echo "$out" | grep -qx "drawn 9 3 200 200 120"'
}
out=$(SDL_VIDEODRIVER=dummy game)
echo "$out"
logic "sin pantalla"
check "sprites y trozos" 'echo "$out" | grep -qE "^ids 1 2 2 1 *$"'
check "errores con su motivo" 'echo "$out" | grep -q "could not open .*nothing.png" &&
    echo "$out" | grep -q "outside the 2x2 image" && echo "$out" | grep -q "only inside the draw function" &&
    echo "$out" | grep -q "rate must be between" && echo "$out" | grep -q "must be functions"'
out=$(SDL_VIDEODRIVER=offscreen TRAMA_RENDERER=cpu TRAMA_FRAMES=3 "$CTL" "$SRC/game.pz" 2>&1)
check "sin GPU lo dice y no abre" 'echo "$out" | grep -q "a game needs the GPU"'

out=$(SDL_VIDEODRIVER=offscreen TRAMA_CAPTURE="$TMP/game.png" game)
if echo "$out" | grep -qE "OpenGL 3.3 is not available|needs the GPU"; then
    echo "  --   sin OpenGL 3.3: no se comprueban los píxeles"
else
    logic "con la GPU"
    check "píxeles" 'python3 "$SRC/pixels.py" "$TMP/game.png" game'
    out=$("$CTL" "$SRC/image.pz" -- "$TMP/game.png" 2>&1)
    check "carga un PNG" 'echo "$out" | grep -qE "^image [0-9]+ [0-9]+$"'
fi
echo "1 move 100 100" > "$TMP/mouse.txt"
out=$(SDL_VIDEODRIVER=dummy TRAMA_INPUT="$TMP/mouse.txt" TRAMA_FRAMES=5 "$CTL" "$SRC/fit.pz" 2>&1)
echo "$out"
check "el mundo se ajusta a la ventana" 'echo "$out" | grep -qx "contain 100x50 mouse 50,25" &&
    echo "$out" | grep -qx "expand 100x100 mouse 50,50" && echo "$out" | grep -qx "none 200x200 mouse 100,100" &&
    echo "$out" | grep -qx "bad false false"'
if [ -f "$TMP/game.png" ]; then
    for fit in contain expand; do
        SDL_VIDEODRIVER=offscreen TRAMA_FRAMES=3 TRAMA_CAPTURE="$TMP/$fit.png" "$CTL" "$SRC/fit.pz" -- $fit >/dev/null 2>&1
        check "píxeles de $fit" 'python3 "$SRC/pixels.py" "$TMP/$fit.png" $fit'
    done
fi
for f in "$GAMES"/*.pz; do
    grep -q "^!# module$" "$f" && continue   # lo usa otro ejemplo
    out=$(SDL_VIDEODRIVER=dummy TRAMA_FRAMES=5 "$CTL" "$f" 2>&1)
    check "ejemplo $(basename "$f")" 'case "$out" in *❌*|*⚠*) echo "$out"; false;; esac'
done
# worm: la maestra, sin el plugin learn (lo dice y se apaga) y, si está, una lección entera.
teach() { sed "s#EXAMPLES#$GAMES#" "$SRC/teacher.pz" > "$TMP/teacher.pz"; "$CTL" "$TMP/teacher.pz" 2>&1; }
out=$(teach)
case "$out" in
    *"needs the plugin learn"*) check "worm sin el plugin learn" 'echo "$out" | grep -qx "off true"';;
    *) check "worm aprende con learn" 'echo "$out" | grep -qE "^on true lessons 1 (gpu|cpu)" || { echo "$out"; false; }';;
esac
[ "$fails" = 0 ]
