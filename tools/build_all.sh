#!/bin/bash
# Compilacion completa del juego traducido para ARM (roadmap 1.8). Corre en WSL, sobre el disco de WSL.
# Requisitos en ~/rv: roa.exe, zdis_all.txt, funciones.tsv (ver docs/TRADUCTOR.md, 1.3/1.4).
# Uso (WSL): bash tools/build_all.sh [procesos=4]   (GML con -Os, motor con -O2)
# El C y los .o derivan del juego: se quedan en ~/rv, nunca en el repo.
set -u
REPO=$(cd "$(dirname "$0")/.." && pwd)
RV=~/rv; C=$RV/all_c; O=${O_DIR:-$RV/all_o3}; LOG=$RV/build_all.log
NP=${1:-4}
VS=${VITASDK:-$HOME/vitasdk}; export PATH="$VS/bin:$PATH"
command -v arm-vita-eabi-gcc >/dev/null || { echo "falta arm-vita-eabi-gcc (VITASDK=$VS)"; exit 1; }
mkdir -p "$O"; : > "$LOG"
echo "== inicio $(date '+%F %T'), $NP procesos, $(free -m | awk '/Mem/{print $7}') MB libres" | tee -a "$LOG"

# Traduccion con los mismos analisis que el arnes de PC (H2): registros que reciben/devuelven las
# funciones (ebp_in.py) y continuaciones (funcs.py). Sin ellos el C es el de antes de H2 y falla.
[ -s "$RV/ebp_in.txt" ] || python3 "$REPO/tools/ebp_in.py" "$RV/zdis_all.txt" "$RV/funciones.tsv" "$RV/ebp_in.txt"
[ -s "$RV/abi.txt" ] && [ ! "$REPO/tools/abi.py" -nt "$RV/abi.txt" ] || python3 "$REPO/tools/abi.py" "$RV/roa.exe" "$RV/zdis_all.txt" "$RV/funciones.tsv" "$RV/abi.txt"
export X86C_ABI=$RV/abi.txt X86C_EBP_IN=$RV/ebp_in.txt X86C_CONT=$RV/funciones.tsv.cont X86C_LOGRET=${X86C_LOGRET:-}
t0=$(date +%s)
NEW=$RV/all_c_nuevo; rm -rf "$NEW"
python3 "$REPO/tools/x86all.py" "$RV/roa.exe" "$RV/zdis_all.txt" "$RV/funciones.tsv" "$NEW" gml,rt 8 2>&1 | grep -v "^  sin traducir" | tee -a "$LOG"
# solo cambia lo que cambia: archivo de C distinto => su .o se borra y se recompila
mkdir -p "$C"; nc=0
for f in "$NEW"/*; do
  b=$(basename "$f")
  if ! cmp -s "$f" "$C/$b"; then cp "$f" "$C/$b"; rm -f "$O/${b%.c}.o"; nc=$((nc+1)); fi
done
for f in "$C"/*; do b=$(basename "$f"); [ -e "$NEW/$b" ] || rm -f "$f" "$O/${b%.c}.o"; done
rm -rf "$NEW"
# protos.h / cabeceras cambiadas: todo se recompila
[ "$(find "$REPO/tools/x86rt.h" -newer "$O/.stamp" 2>/dev/null)" ] && rm -f "$O"/*.o
echo "== traduccion: $(( $(date +%s) - t0 )) s, $(ls "$C"/*.c | wc -l) archivos, $nc cambian" | tee -a "$LOG"

CF="-mcpu=cortex-a9 -mthumb -mfpu=neon -mfloat-abi=hard -fno-strict-aliasing -w -I $REPO/tools -I $C"
export CF O LOG
one() {
  f=$1; b=$(basename "$f" .c)
  [ -s "$O/$b.o" ] && return 0
  s=$(date +%s.%N)
  # GML: por tamano (manda la cache de instrucciones); motor y CRT (desde 0x5520000): por velocidad
  a=$(grep -oEm1 '^uint64_t f_[0-9a-f]+\(uint32_t esp' "$f" | sed 's/.*f_//; s/(.*//'); OPT=-Os; case $b in t*) [ -n "$a" ] && [ $((16#$a)) -ge $((0x5520000)) ] && OPT=-O2;; esac
  if out=$(arm-vita-eabi-gcc $OPT $CF -c "$f" -o "$O/$b.o.tmp" 2>&1); then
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
touch "$O/.stamp"
TEXT=$(arm-vita-eabi-size "$O"/*.o | awk 'NR>1{t+=$1;d+=$2;b+=$3} END{printf "%d %d %d", t, d, b}')
read tx dt bs <<< "$TEXT"
echo "== fin $(date '+%F %T'): pared ${T} s; .o $(ls "$O"/*.o | wc -l); fallos $(grep -c ^FALLO "$LOG")" | tee -a "$LOG"
awk -v t="$tx" -v d="$dt" -v b="$bs" 'BEGIN{printf "== ARM .text %.2f MiB, .data %.2f MiB, .bss %.2f MiB\n", t/2^20, d/2^20, b/2^20}' | tee -a "$LOG"
awk '/^ok/{s+=$3; if($3>m){m=$3;f=$2}} END{printf "== CPU %.0f s (%.2f h); mas lento %s %.0f s\n", s, s/3600, f, m}' "$LOG" | tee -a "$LOG"
