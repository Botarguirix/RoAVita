#!/bin/bash
# Arnes de PC (H2), paso 1 en WSL: genera en work/h2 todo lo que deriva del juego.
# Requisitos en ~/rv: roa.exe, zdis_all.txt, funciones.tsv (TRADUCTOR.md, 1.3/1.4).
# Uso (WSL, desde la raiz del repo): bash tools/h2/gen.sh
# Se traduce en el disco de WSL (~/rv/h2c_nuevo), se compara con la copia de la vez anterior
# (~/rv/h2c, tambien en WSL: rapido) y solo se copian a work/h2/c los archivos que cambian, asi
# build.sh recompila solo esos (por fecha). Comparar directamente en /mnt/c tardaba 13 min.
set -eu
REPO=$(cd "$(dirname "$0")/../.." && pwd)
RV=~/rv; OUT=$REPO/work/h2; NEW=$RV/h2c_nuevo; MIR=$RV/h2c
mkdir -p "$OUT/c" "$MIR"
t0=$(date +%s)
rm -rf "$NEW"
[ -s "$RV/ebp_in.txt" ] || python3 "$REPO/tools/ebp_in.py" "$RV/zdis_all.txt" "$RV/funciones.tsv" "$RV/ebp_in.txt"
[ -s "$RV/abi.txt" ] && [ ! "$REPO/tools/abi.py" -nt "$RV/abi.txt" ] || python3 "$REPO/tools/abi.py" "$RV/roa.exe" "$RV/zdis_all.txt" "$RV/funciones.tsv" "$RV/abi.txt"
export X86C_ABI=$RV/abi.txt X86C_EBP_IN=$RV/ebp_in.txt X86C_CONT=$RV/funciones.tsv.cont X86C_LOGRET=${X86C_LOGRET:-}
python3 "$REPO/tools/x86all.py" "$RV/roa.exe" "$RV/zdis_all.txt" "$RV/funciones.tsv" "$NEW" gml,rt 8 2>&1 | grep -v "^  sin traducir"
nc=0
for f in "$NEW"/*; do
  b=$(basename "$f")
  if ! cmp -s "$f" "$MIR/$b" || [ ! -e "$OUT/c/$b" ]; then cp "$f" "$OUT/c/$b"; cp "$f" "$MIR/$b"; nc=$((nc+1)); fi
done
for f in "$MIR"/*; do b=$(basename "$f"); [ -e "$NEW/$b" ] || rm -f "$f" "$OUT/c/$b"; done
rm -rf "$NEW"
echo "== archivos de C que cambian: $nc"
python3 "$REPO/tools/dispatch.py" "$RV/roa.exe" "$RV/funciones.tsv" "$OUT/c/externas.txt" "$OUT/dispatch.c"
python3 "$REPO/tools/h2/gen_h2.py" "$RV/roa.exe" "$RV/funciones.tsv" "$OUT"
echo "== generado en $(( $(date +%s) - t0 )) s: $(ls "$OUT"/c/*.c | wc -l) archivos de C"
