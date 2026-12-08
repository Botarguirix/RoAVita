#!/bin/bash
# Deja que tools/rt_engine.c sustituya funciones ya compiladas: en el .o que define cada f_XXXX se cambia su nombre
# a orig_XXXX (copia en <salida>; los objetos originales no se tocan) y se actualiza la lista de objetos.
# Uso: engine_over.sh <objcopy> <prefijo de simbolo> <carpeta de .c> <lista de .o> <salida> [funciones que se saltan] [otras]
set -eu
OC=$1; U=$2; C=$3; L=$4; OUT=$5; SKIP=" ${6:-} "; mkdir -p "$OUT"; rm -f "$OUT"/*.o "$OUT"/*.txt
# indice funcion -> archivo, de una sola pasada (buscar cada funcion en los 4500 archivos tardaba 3 min por funcion en Windows)
I="$(dirname "$OUT")/defs.txt"
[ -s "$I" ] && [ ! "$C" -nt "$I" ] || { (cd "$C" && find . -name '*.c' -print0 | xargs -0 grep -oE "^uint64_t f_[0-9a-f]+\(uint32_t esp[^;]*[{]") | sed 's#^\./\([^:]*\)\.c:uint64_t f_\([0-9a-f]*\).*#\2 \1#' > "$I.n"; mv "$I.n" "$I"; }
for a in $(sed -n 's/^FN(\([0-9a-f]*\)).*/\1/p' "$(dirname "$0")/rt_engine.c" | sort -u) ${7:-}; do
  case "$SKIP" in *" $a "*) continue;; esac
  c=$(sed -n "s/^$a //p" "$I" | head -1); [ -n "$c" ] || { echo "error: no encuentro f_$a"; exit 1; }
  echo "${U}f_$a ${U}orig_$a" >> "$OUT/$c.txt"
done
for t in "$OUT"/*.txt; do
  b=$(basename "$t" .txt); o=$(grep "/$b\.o\$" "$L"); "$OC" --redefine-syms="$t" "$o" "$OUT/$b.o"; sed -i "s#^.*/$b\.o\$#$OUT/$b.o#" "$L"
done
echo "funciones del motor sustituidas: $(cat "$OUT"/*.txt | wc -l) en $(ls "$OUT"/*.o | wc -l) objetos"
