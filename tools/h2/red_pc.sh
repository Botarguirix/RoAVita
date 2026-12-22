#!/bin/bash
# Partida en red de prueba: dos copias del arnes de PC en este equipo (127.0.0.1), cada una con su carpeta de partidas vacia.
# Uso: bash tools/h2/red_pc.sh <nombre> <segundos> "<pads del 1>" "<pads del 2>" [%perdida] [retardo]
#   pads: "paso:botones hex[:duracion],..." (1000 = A, 2000 = B, 0010 = start, 1 2 4 8 = cruceta)
set -u; cd "$(dirname "$0")/../.."; R=$PWD/work/$1; S=$2; EXE="C:/Program Files (x86)/Steam/steamapps/common/Rivals of Aether/RivalsofAether.exe"
[ -e "$R" ] && { echo "ya existe $R: usar otro nombre (no se borra nada)"; exit 1; }
for k in 1 2; do
  D=$R/c$k; mkdir -p "$D/home" "$D/frames"; B=${PUERTO:-27990}; P=$((B + k)); O=$((B + 3 - k)); [ $k = 1 ] && A="$3" || A="$4"; X=EXTRA$k  # EXTRA1/EXTRA2: variables de una sola copia
  ( cd "$D"; env ${EXTRA:-} ${!X:-} H2_HOME="$(cygpath -w "$D/home")" H2_NOSTEAM=1 H2_TURNOS=${TURNOS:-1} H2_DUMP=${DUMP:-300} H2_PADS="$A" H2_RED="$P:$O:${5:-0}${6:+:$6}" timeout "$S" ../../h2/rivals_h2.exe "$EXE" > run.txt 2>&1 ) &
done; wait
for k in 1 2; do echo "== $k"; grep -a "red:\|EXCEP" "$R/c$k/h2_log.txt" | cut -c1-200 | tail -12; ls "$R/c$k/frames" | wc -l; done
