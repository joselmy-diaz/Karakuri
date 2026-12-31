#!/bin/sh
# worm con redes de otras formas (shapes.pz). uso: shapes.sh <kintsugictl> <esta carpeta> <Karakuri/examples>
CTL=$1; SRC=$2; GAMES=$3
TMP=$(mktemp -d "${TMPDIR:-/tmp}/karakuri.XXXXXX")
trap 'rm -rf "$TMP"' EXIT INT TERM
sed "s#EXAMPLES#$GAMES#" "$SRC/shapes.pz" > "$TMP/shapes.pz"
out=$("$CTL" "$TMP/shapes.pz" 2>&1)
echo "$out"
echo "$out" | grep -qx "fits true true false" && echo "$out" | grep -qx "mutated true true true true" && echo "$out" | grep -qx "played true true true"
