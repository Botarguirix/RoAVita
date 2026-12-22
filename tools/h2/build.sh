#!/bin/bash
# Arnes de PC (H2), paso 2 en MSYS2 MINGW32 (gcc de 32 bits): compila work/h2/c y enlaza rivals_h2.exe.
# Uso (Git Bash, desde la raiz del repo):
#   MSYSTEM=MINGW32 CHERE_INVOKING=1 /c/msys64/usr/bin/bash -lc 'bash tools/h2/build.sh [procesos=6]'
# SOLO_ENLACE=1: sin mirar los 4471 .o (tras cambiar solo rt_engine.c, rt_native.c o tools/h2).
# Solo se recompila lo que cambia (el .c o x86rt.h son mas nuevos que el .o).
set -u
NP=${1:-6}
W=work/h2; O=$W/o; LOG=$W/build.log
mkdir -p "$O"; : > "$LOG"
CF="-O1 -fno-strict-aliasing -w -DX86_TLS=__thread -DX86_TRACE_ON ${DEFS:-} -I tools -I $W/c"
export CF O LOG
one() {
  b=$(basename "$1" .c)
  [ -s "$O/$b.o" ] && [ "$O/$b.o" -nt "$1" ] && [ "$O/$b.o" -nt tools/x86rt.h ] && return 0
  if gcc $CF -c "$1" -o "$O/$b.o.tmp" 2>"$O/$b.err"; then mv "$O/$b.o.tmp" "$O/$b.o"; rm -f "$O/$b.err"
  else echo "FALLO $b: $(head -c 300 "$O/$b.err")" >> "$LOG"; fi
}
export -f one
t0=$(date +%s)
[ -n "${SOLO_ENLACE:-}" ] || ls $W/c/*.c | xargs -P "$NP" -I{} bash -c 'one {}'
echo "== compilado en $(( $(date +%s) - t0 )) s; .o $(ls $O/*.o | wc -l); fallos $(grep -c ^FALLO "$LOG")" | tee -a "$LOG"
grep ^FALLO "$LOG" | head -5
H="-O1 -fno-strict-aliasing -Wall -Wno-unused-function -DX86_TLS=__thread -DX86_TRACE_ON ${DEFS:-} -I tools"
gcc $H -c tools/h2/h2.c -o $W/h2.o && gcc $H -c tools/h2/h2_present.c -o $W/h2_present.o && gcc $H -c tools/vita_run/pool.c -o $W/pool.o && gcc $H -c tools/red.c -o $W/red.o && gcc $H -c tools/h2/h2_d3dlog.c -o $W/h2_d3dlog.o && gcc -c tools/h2/h2_asm.S -o $W/h2_asm.o &&
gcc $H -c tools/imgload.c -o $W/imgload.o && gcc $H -w -c tools/rt_native.c -o $W/rt_native.o && gcc $H -w -c tools/rt_text.c -o $W/rt_text.o && gcc $H -w -c tools/rt_engine.c -o $W/rt_engine.o &&
gcc $H -w -DH2_IMPORTS -c $W/dispatch.c -o $W/dispatch.o &&
gcc $H -w -c $W/h2_imports.c -o $W/h2_imports.o && gcc $H -w -c $W/h2_entries.c -o $W/h2_entries.o || exit 1
# solo los objetos con su .c (al reorganizar funciones entre archivos quedan .o huerfanos)
[ -n "${SOLO_ENLACE:-}" ] || for o in $O/*.o; do [ -e "$W/c/$(basename "$o" .o).c" ] || rm -f "$o"; done
ls $W/c/*.c | sed "s#^$W/c/#$O/#; s#\.c\$#.o#" > $W/objs.txt
t0=$(date +%s)
OVER_CC="gcc $CF" bash tools/engine_over.sh objcopy _ $W/c $W/objs.txt $W/over "559c640 d75710 3122870 56ad2c0 56ad320 56ad3c0 56adae0 56adaa0 56ad140 56acc50 56ad900 56ada00 56ad060 56ad9d0 56ad090 56ad8b0 56aca60 56acb20 56aca30 56ad420 56ad570 56ad4c0 56ad700 56adff0 56ad000" || exit 1
gcc -o $W/rivals_h2.exe -Wl,-Map=$W/rivals_h2.map -Wl,--large-address-aware $W/h2.o $W/h2_present.o $W/pool.o $W/red.o $W/h2_d3dlog.o $W/h2_asm.o $W/imgload.o $W/rt_native.o $W/rt_text.o $W/rt_engine.o \
    $W/dispatch.o $W/h2_imports.o $W/h2_entries.o @$W/objs.txt -ld3d11 -ldxguid -lwinmm -lws2_32 2>&1 | head -30
echo "== enlace $(( $(date +%s) - t0 )) s: $(ls -la $W/rivals_h2.exe 2>/dev/null | awk '{print $5}') bytes" | tee -a "$LOG"
