#!/bin/bash
# Arnes de PC (H2), paso 1 en WSL: genera en work/h2 todo lo que deriva del juego.
# Requisitos en ~/rv: roa.exe, zdis_all.txt, funciones.tsv (TRADUCTOR.md, 1.3/1.4).
# Uso (WSL, desde la raiz del repo): bash tools/h2/gen.sh
set -eu
REPO=$(cd "$(dirname "$0")/../.." && pwd)
RV=~/rv; OUT=$REPO/work/h2
mkdir -p "$OUT"
rm -rf "$OUT/c"
t0=$(date +%s)
python3 "$REPO/tools/x86all.py" "$RV/roa.exe" "$RV/zdis_all.txt" "$RV/funciones.tsv" "$OUT/c" gml,rt 8 2>&1 | grep -v "^  sin traducir"
python3 "$REPO/tools/dispatch.py" "$RV/roa.exe" "$RV/funciones.tsv" "$OUT/c/externas.txt" "$OUT/dispatch.c"
python3 "$REPO/tools/h2/gen_h2.py" "$RV/roa.exe" "$RV/funciones.tsv" "$OUT"
echo "== generado en $(( $(date +%s) - t0 )) s: $(ls "$OUT"/c/*.c | wc -l) archivos de C, $(du -sh "$OUT/c" | cut -f1)"
