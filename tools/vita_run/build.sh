#!/bin/bash
# Enlaza el juego traducido con el lanzador de la Vita y hace la VPK privada RIVRUN001 (WSL).
# Requisitos: ~/rv/all_c y los .o de tools/build_hot.py (O_DIR, por defecto ~/rv/all_o4; sin ellos, O_DIR=~/rv/all_o3 de build_all.sh), vitasdk.
# Uso (WSL, desde la raiz del repo): bash tools/vita_run/build.sh
# Todo lo que sale (dispatch.c, elf, vpk) deriva del juego: se queda en ~/rv/vita_run, nunca en el repo.
set -eu
REPO=$(cd "$(dirname "$0")/../.." && pwd)
RV=~/rv; C=$RV/all_c; O=${O_DIR:-$RV/all_o4}; W=$RV/vita_run
VS=${VITASDK:-$HOME/vitasdk}; export PATH="$VS/bin:$PATH"
mkdir -p "$W"
[ -f "$RV/vitaGL/libvitaGL.a" ] || { echo "error: falta ~/rv/vitaGL (bash tools/vita_run/vitagl.sh)"; exit 1; }
t0=$(date +%s)
python3 "$REPO/tools/dispatch.py" "$RV/roa.exe" "$RV/funciones.tsv" "$C/externas.txt" "$W/dispatch.c"
CF="${EXP:+-DGFX_EXP} ${DEFS:-} -O1 -mcpu=cortex-a9 -mthumb -mfpu=neon -mfloat-abi=hard -fno-strict-aliasing -I $REPO/tools -I $C"
arm-vita-eabi-gcc $CF -w -c "$W/dispatch.c" -o "$W/dispatch.o"
arm-vita-eabi-gcc $CF -w -c "$REPO/tools/rt_native.c" -o "$W/rt_native.o"
arm-vita-eabi-gcc $CF -w -c "$REPO/tools/rt_text.c" -o "$W/rt_text.o"
arm-vita-eabi-gcc $CF -O2 -Wall -c "$REPO/tools/rt_engine.c" -o "$W/rt_engine.o"
arm-vita-eabi-gcc $CF -Wall -c "$REPO/tools/imgload.c" -o "$W/imgload.o"
arm-vita-eabi-gcc $CF -Wall -c "$REPO/tools/vita_run/main.c" -o "$W/main.o"
# capa nativa: tools/vita_run/imports_*.c sustituyen a los stubs debiles de dispatch.c
# Direct3D 11 / DXGI nulo: tablas de tools/vita_run/gen_com.py (en Windows: python tools/vita_run/gen_com.py work/vita_com)
[ -f "$REPO/work/vita_com/com_tables.c" ] || { echo "falta work/vita_com/com_tables.c: ejecutar gen_com.py en Windows"; exit 1; }
arm-vita-eabi-gcc $CF -Wall -I "$REPO/tools/vita_run" -c "$REPO/work/vita_com/com_tables.c" -o "$W/com_tables.o"
IMPS="$W/com_tables.o"
for f in "$REPO"/tools/red.c "$REPO"/tools/vita_run/red_vita.c "$REPO"/tools/vita_run/com.c "$REPO"/tools/vita_run/pool.c "$REPO"/tools/vita_run/trace.c "$REPO"/tools/vita_run/rtn_sym.c "$REPO"/tools/vita_run/prof.c "$REPO"/tools/vita_run/gfx.c "$REPO"/tools/vita_run/gfxq.c "$REPO"/tools/vita_run/port_opts.c "$REPO"/tools/vita_run/mods_ui.c "$REPO"/tools/vita_run/fontmod.c "$REPO"/tools/vita_run/audio.c "$REPO"/tools/vita_run/imports_*.c; do
  b=$(basename "$f" .c); arm-vita-eabi-gcc $CF -Wall -c "$f" -o "$W/$b.o"; IMPS="$IMPS $W/$b.o"
done
ls "$C"/*.c | sed "s#^$C/#$O/#; s#\.c\$#.o#" > "$W/objs.txt"
# HOT=lista de .c usados (uno por linea): se enlazan primero, juntos
[ -n "${HOT:-}" ] && awk -v C="$O/" 'NR==FNR{sub(/[.]c$/,".o"); h[C $0]=1; next} {if($0 in h) print; else r[++k]=$0} END{for(i=1;i<=k;i++) print r[i]}' "$HOT" "$W/objs.txt" > "$W/objs2.txt" && mv "$W/objs2.txt" "$W/objs.txt"
n=$(wc -l < "$W/objs.txt"); m=$(xargs ls 2>/dev/null < "$W/objs.txt" | wc -l)
[ "$n" = "$m" ] || { echo "faltan .o: $m de $n (tools/build_all.sh sin terminar?)"; exit 1; }
OVER_SRC="$REPO/work/h2/ccold" OVER_CC="arm-vita-eabi-gcc -O2 -mcpu=cortex-a9 -mthumb -mfpu=neon -mfloat-abi=hard -fno-strict-aliasing -w -I $REPO/tools -I $C" bash "$REPO/tools/engine_over.sh" arm-vita-eabi-objcopy "" "$C" "$W/objs.txt" "$W/over" "578ee3e 5780fca 5604e40"
arm-vita-eabi-gcc -L"$RV/vitaGL" -Wl,-q${EXP:+,--wrap=sceGxmEndScene},--wrap=sceGxmBeginScene,--wrap=sceGxmCreateRenderTarget -o "$W/rivals.elf" "$W/main.o" $IMPS "$W/imgload.o" "$W/rt_native.o" "$W/rt_text.o" "$W/rt_engine.o" "$W/dispatch.o" @"$W/objs.txt" \
    -lvorbisfile -lvorbis -logg -lSceAudio_stub -lvitaGL -lvitashark -lSceShaccCgExt -lmathneon -ltaihen_stub -lSceShaccCg_stub -lSceKernelDmacMgr_stub \
    -lSceNet_stub -lSceNetCtl_stub -lScePspnetAdhoc_stub -lSceRtc_stub -lSceGxm_stub -lSceDisplay_stub -lSceCommonDialog_stub -lSceAppMgr_stub -lSceSysmodule_stub -lSceCtrl_stub -lScePower_stub \
    -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lSceSysmem_stub -lSceIofilemgr_stub -lstdc++ -lm 2>&1 | grep -v "^$" | head -20
arm-vita-eabi-size "$W/rivals.elf" | tail -1
vita-elf-create "$W/rivals.elf" "$W/rivals.velf" > "$W/velf.log"
vita-make-fself -c -a 0x2808000000000000 "$W/rivals.velf" "$W/eboot.bin"
vita-mksfoex -s APP_VER=${APP_VER:-01.01} -s TITLE_ID=RIVRUN001 -d ATTRIBUTE2=12 "Rivals (traducido)" "$W/param.sfo"
LA=(); L="$REPO/work/livearea"  # imagenes del usuario (livearea.py); sin ellas, las de vitasdk
[ -f "$L/template.xml" ] && LA=(-a "$L/icon0.png=sce_sys/icon0.png" -a "$L/pic0.png=sce_sys/pic0.png" -a "$L/bg.png=sce_sys/livearea/contents/bg.png"     -a "$L/startup.png=sce_sys/livearea/contents/startup.png" -a "$L/template.xml=sce_sys/livearea/contents/template.xml")
FU=(); for f in "$REPO"/tools/vita_run/fuentes/*.ttf; do b=$(basename "$f" .ttf); FU+=(-a "$f=fuentes/$b.ttf" -a "$REPO/tools/vita_run/fuentes/$b - OFL.txt=fuentes/$b-OFL.txt"); done  # las 15 de MODS (OFL 1.1, con su licencia)
vita-pack-vpk -s "$W/param.sfo" -b "$W/eboot.bin" "${LA[@]}" "${FU[@]}" "$W/rivals_run.vpk"
echo "== vpk $(du -h "$W/rivals_run.vpk" | cut -f1) en $(( $(date +%s) - t0 )) s: $W/rivals_run.vpk"
echo "   en la Vita: copiar RivalsofAether.exe a ux0:data/rivals/; el registro sale en ux0:data/rivals/run.txt"
