#!/bin/bash
# Compilacion completa del juego traducido para ARM (roadmap 1.8). Corre en WSL, sobre el disco de WSL.
# Requisitos en ~/rv: roa.exe, zdis_all.txt, funciones.tsv (ver docs/TRADUCTOR.md, 1.3/1.4).
# Uso (WSL): bash tools/build_all.sh [procesos=4]   (-O1: medido el 03-12 en la Vita, no es mas lento que -O2)
# El C y los .o derivan del juego: se quedan en ~/rv, nunca en el repo.
set -u
REPO=$(cd "$(dirname "$0")/.." && pwd)
RV=~/rv; C=$RV/all_c; O=$RV/all_o; LOG=$RV/build_all.log
NP=${1:-4}
VS=${VITASDK:-$HOME/vitasdk}; export PATH="$VS/bin:$PATH"
command -v arm-vita-eabi-gcc >/dev/null || { echo "falta arm-vita-eabi-gcc (VITASDK=$VS)"; exit 1; }
mkdir -p "$O"; : > "$LOG"
echo "== inicio $(date '+%F %T'), $NP procesos, $(free -m | awk '/Mem/{print $7}') MB libres" | tee -a "$LOG"

if [ ! -f "$C/protos.h" ]; then
  t0=$(date +%s)
  python3 "$REPO/tools/x86all.py" "$RV/roa.exe" "$RV/zdis_all.txt" "$RV/funciones.tsv" "$C" gml,rt 8 2>&1 | grep -v "^  sin traducir" | tee -a "$LOG"
  echo "== traduccion: $(( $(date +%s) - t0 )) s, $(du -sh "$C" | cut -f1) de C, $(ls "$C"/*.c | wc -l) archivos" | tee -a "$LOG"
fi

CF="-O1 -mcpu=cortex-a9 -mthumb -mfpu=neon -mfloat-abi=hard -fno-strict-aliasing -w -I $REPO/tools -I $C"
export CF O LOG
one() {
  f=$1; b=$(basename "$f" .c)
  [ -s "$O/$b.o" ] && return 0
  s=$(date +%s.%N)
  if out=$(arm-vita-eabi-gcc $CF -c "$f" -o "$O/$b.o.tmp" 2>&1); then
    mv "$O/$b.o.tmp" "$O/$b.o"
    printf "ok %s %.1f\n" "$b" "$(echo "$(date +%s.%N) - $s" | bc)" >> "$LOG"
  else
    rm -f "$O/$b.o.tmp"; echo "FALLO $b: $(echo "$out" | grep -m2 -E 'error|Killed')" >> "$LOG"
  fi
}
export -f one
t0=$(date +%s)
ls "$C"/*.c | xargs -P "$NP" -I{} bash -c 'one {}'
T=$(( $(date +%s) - t0 ))
TEXT=$(arm-vita-eabi-size "$O"/*.o | awk 'NR>1{t+=$1;d+=$2;b+=$3} END{printf "%d %d %d", t, d, b}')
read tx dt bs <<< "$TEXT"
echo "== fin $(date '+%F %T'): pared ${T} s; .o $(ls "$O"/*.o | wc -l); fallos $(grep -c ^FALLO "$LOG")" | tee -a "$LOG"
awk -v t="$tx" -v d="$dt" -v b="$bs" 'BEGIN{printf "== ARM .text %.2f MiB, .data %.2f MiB, .bss %.2f MiB\n", t/2^20, d/2^20, b/2^20}' | tee -a "$LOG"
awk '/^ok/{s+=$3; if($3>m){m=$3;f=$2}} END{printf "== CPU %.0f s (%.2f h); mas lento %s %.0f s\n", s, s/3600, f, m}' "$LOG" | tee -a "$LOG"
