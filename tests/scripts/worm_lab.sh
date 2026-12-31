#!/bin/sh
# worm.pz con un laboratorio como el de partinIde (worm_lab.pz). uso: worm_lab.sh <kintsugictl> <esta carpeta> <Karakuri/examples>
CTL=$1; SRC=$2; GAMES=$3
export ASAN_OPTIONS="${ASAN_OPTIONS:-}:detect_leaks=0" TSAN_OPTIONS="${TSAN_OPTIONS:-} atexit_sleep_ms=50" VM_LOG_LEVEL=ERROR
unset TRAMA_RENDERER TRAMA_VSYNC TRAMA_CAPTURE TRAMA_SCALE
TMP=$(mktemp -d "${TMPDIR:-/tmp}/karakuri.XXXXXX")
trap 'kill "$game" 2>/dev/null; wait 2>/dev/null; rm -rf "$TMP"' EXIT INT TERM
# Aparte de lo que tenga abierto quien prueba, y sin tocar sus redes.
export XDG_RUNTIME_DIR=$TMP/run
mkdir "$XDG_RUNTIME_DIR"; cp -r "$GAMES" "$TMP/examples"
# Partidas de un segundo, con una red guardada (no las de quien prueba) y sin aprender. La cambiada no entra en las que
# aprenden: así, si sigue en la partida siguiente, es porque el juego la guarda (kept).
rm -rf "$TMP/examples/networks"; mkdir "$TMP/examples/networks"
cat > "$TMP/net.pz" <<END
!# import "neural" in neural
!# import "neural/onnx" in onnx
if (!onnx.save(neural.create([12, 6, 4, 3]), "$TMP/examples/networks/winner.onnx")) { console.log(onnx.error()); }
END
"$CTL" "$TMP/net.pz"
sed -i.old 's/^var limit = 0;/var limit = 1;/; s/after = 3;/after = 0.5;/; s/^var LEARNING = [^;]*;/var LEARNING = 0;/; s/left: 1.5}/left: 1000}/' "$TMP/examples/worm.pz"
[ "$(grep -cE '^var limit = 1;|^var LEARNING = 0;|left: 1000}|after = 0.5;' "$TMP/examples/worm.pz")" = 4 ] || { echo "worm.pz has changed"; exit 1; }
SDL_VIDEODRIVER=dummy TRAMA_FRAMES=100000 "$CTL" "$TMP/examples/worm.pz" > "$TMP/game.txt" 2>&1 & game=$!
out=$("$CTL" "$SRC/worm_lab.pz" 2>&1)
echo "$out"; cat "$TMP/game.txt"
[ "$out" = "seen true
changed true
kept true" ] && [ ! -s "$TMP/game.txt" ]
