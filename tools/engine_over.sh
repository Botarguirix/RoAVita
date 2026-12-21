#!/bin/bash
# Deja que tools/rt_engine.c sustituya funciones ya compiladas: en el .o que define cada f_XXXX se cambia su nombre
# a orig_XXXX (copia en <salida>; los objetos originales no se tocan) y se actualiza la lista de objetos.
# Uso: engine_over.sh <objcopy> <prefijo de simbolo> <carpeta de .c> <lista de .o> <salida> [funciones que se saltan] [otras]
set -eu
OC=$1; U=$2; C=$3; L=$4; OUT=$5; SKIP=" ${6:-} "; mkdir -p "$OUT"; rm -f "$OUT"/*.o "$OUT"/*.txt
# indice funcion -> archivo, de una sola pasada (buscar cada funcion en los 4500 archivos tardaba 3 min por funcion en Windows)
I="$(dirname "$OUT")/defs.txt"
[ -s "$I" ] && [ ! "$C" -nt "$I" ] || { (cd "$C" && find . -name '*.c' -print0 | xargs -0 grep -oE "^uint64_t f_[0-9a-f]+\(uint32_t esp[^;]*[{]") | sed 's#^\./\([^:]*\)\.c:uint64_t f_\([0-9a-f]*\).*#\2 \1#' > "$I.n"; mv "$I.n" "$I"; }
for a in $(sed -n 's/^FN(\([0-9a-f]*\)).*/\1/p' "$(dirname "$0")/rt_engine.c" | sort -u) $([ -n "${MARCAS:-}" ] && grep -oE 'PASAH?\([0-9a-f]{6,}\)' "$(dirname "$0")/rt_engine.c" | grep -oE '[0-9a-f]{6,}') ${7:-}; do
  case "$SKIP" in *" $a "*) continue;; esac
  c=$(sed -n "s/^$a //p" "$I" | head -1); [ -n "$c" ] || { echo "error: no encuentro f_$a"; exit 1; }
  echo "${U}f_$a ${U}orig_$a" >> "$OUT/$c.txt"
done
for t in "$OUT"/*.txt; do
  b=$(basename "$t" .txt); o=$(grep "/$b\.o\$" "$L"); in=
  # objcopy cambia tambien las llamadas hechas en el mismo archivo, que irian a la original: si las hay, se recompila (OVER_CC) con solo
  # la definicion renombrada. No vale retocar el .o: al ver la funcion, gcc ya ha contado con lo que hace.
  c="${OVER_SRC:-$C}/$b.c"; [ -f "$c" ] || c="$C/$b.c"; F=$(sed "s/ .*//; s/^${U}f_//" "$t")
  for a in $F; do ! grep -v "^uint64_t f_$a(" "$c" | grep -qE "\bf_$a[,(]" || in=1; done
  if [ -n "$in" ] && [ -n "${OVER_CC:-}" ]; then
    S="$OUT.src"; mkdir -p "$S"; e=; for a in $F; do e="$e;s/^uint64_t f_$a(\(.*{\)/uint64_t orig_$a(\1/"; done
    sed "$e" "$c" > "$S/$b.n"; [ -f "$S/$b.c" ] && [ "$(md5sum < "$S/$b.n")" = "$(md5sum < "$S/$b.c")" ] || cp "$S/$b.n" "$S/$b.c"
    [ "$S/$b.o" -nt "$S/$b.c" ] || { $OVER_CC -c "$S/$b.c" -o "$S/$b.t" && mv "$S/$b.t" "$S/$b.o"; }
    cp "$S/$b.o" "$OUT/$b.o"; echo "  $b recompilado: llama a funciones sustituidas"
  else "$OC" --redefine-syms="$t" "$o" "$OUT/$b.o"; fi
  sed -i "s#^.*/$b\.o\$#$OUT/$b.o#" "$L"
done
echo "funciones del motor sustituidas: $(cat "$OUT"/*.txt | wc -l) en $(ls "$OUT"/*.o | wc -l) objetos"
