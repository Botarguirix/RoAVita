#!/bin/bash
# Deja que tools/rt_engine.c sustituya funciones ya compiladas: en el .o que define cada f_XXXX se cambia su nombre
# a orig_XXXX (copia en <salida>; los objetos originales no se tocan) y se actualiza la lista de objetos.
# Uso: engine_over.sh <objcopy> <prefijo de simbolo> <carpeta de .c> <lista de .o> <salida> [funciones que se saltan] [otras]
set -eu
OC=$1; U=$2; C=$3; L=$4; OUT=$5; SKIP=" ${6:-} "; mkdir -p "$OUT"; rm -f "$OUT"/*.o "$OUT"/*.txt
for a in $(sed -n 's/^FN(\([0-9a-f]*\)).*/\1/p' "$(dirname "$0")/rt_engine.c" | sort -u) ${7:-}; do
  case "$SKIP" in *" $a "*) continue;; esac
  c=$(grep -lE "^uint64_t f_$a\(uint32_t esp.*\{" "$C"/*.c | head -1); [ -n "$c" ] || { echo "error: no encuentro f_$a"; exit 1; }
  echo "${U}f_$a ${U}orig_$a" >> "$OUT/$(basename "$c" .c).txt"
done
for t in "$OUT"/*.txt; do
  b=$(basename "$t" .txt); o=$(grep "/$b\.o\$" "$L"); "$OC" --redefine-syms="$t" "$o" "$OUT/$b.o"; sed -i "s#^.*/$b\.o\$#$OUT/$b.o#" "$L"
done
echo "funciones del motor sustituidas: $(cat "$OUT"/*.txt | wc -l) en $(ls "$OUT"/*.o | wc -l) objetos"
