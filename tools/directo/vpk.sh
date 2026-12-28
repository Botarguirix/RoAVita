#!/bin/bash
# VPK que se convierte sola (roadmap 8.2b, fase 3) -> work/directo/f3/solo.vpk. En la PC de trabajo, desde Git Bash:
#   bash tools/directo/vpk.sh          todo (enlaza la plantilla y la de referencia)
#   bash tools/directo/vpk.sh app      solo el conversor y la VPK
# Necesita la capa ya compilada (build.sh) y work/directo/todo.{bin,S} de directo.c. Todo sale a work/. Se puede publicar solo.vpk (sin codigo ni datos del juego: audita con work/directo/audita.py); nunca todo.self ni todo.bin.
# EXP=-DFOTO VPK=foto: version de prueba que vuelca su pantalla.
set -eu
cd "$(dirname "$0")/../.."
case "${PASO:-}" in
"") [ "${1:-}" = app ] || { PASO=1 bash work/venv.sh env PASO=1 bash tools/directo/vpk.sh
      python tools/directo/prepara.py work/roa.exe work/home/rv/funciones.tsv work/directo/todo.bin work/directo/f3/fun.bin work/directo/f3/cero.self work/directo/f3/todo.self; }
    exec bash work/venv.sh env PASO=2 bash tools/directo/vpk.sh ;;
esac
R=$(pwd); O=$R/work/home/rv/vita_run; W=$R/work/directo/f3; V=$R/work/home/rv/vitaGL; D=$R/work/directo; mkdir -p $W; Y=$R/work/livearea; t0=$(date +%s)
A="-mcpu=cortex-a9 -mthumb -mfpu=neon -mfloat-abi=hard"; S=$VITASDK/share/gcc-arm-vita-eabi/samples/common
if [ $PASO = 1 ]; then
arm-vita-eabi-gcc $A -c tools/directo/dasm.S -o $W/dasm.o
arm-vita-eabi-gcc $A -O2 -fno-strict-aliasing -w -Itools -Itools/directo -c tools/directo/dslow.c -o $W/dslow.o
arm-vita-eabi-gcc $A -O2 -fno-strict-aliasing -w -Itools -c tools/directo/rtn_dir.c -o $W/rtn_dir.o
cp $D/vita/mal.o $W/mal.o
head -c $(stat -c %s $D/todo.bin) /dev/zero > $W/cero.bin
IM=$(ls $O/*.o | grep -vE "/(over|.*_hot)" | tr '\n' ' ')
L=$(sed -n '/^arm-vita-eabi-gcc -L/,/2>&1/p' tools/vita_run/build.sh | grep -oE "\-l[A-Za-z0-9_+]+" | tr '\n' ' ')
for v in cero todo; do b=$W/cero.bin; [ $v = todo ] && b=$D/todo.bin
  arm-vita-eabi-gcc $A "-DDIRECTO_BIN=\"$(cygpath -m $b)\"" -x assembler-with-cpp -c $D/todo.S -o $W/codigo.o
  arm-vita-eabi-gcc -L$V -Wl,-q,--wrap=sceGxmBeginScene,--wrap=sceGxmCreateRenderTarget -o $W/j.elf $IM $W/dasm.o $W/codigo.o $W/dslow.o $W/mal.o $W/rtn_dir.o $L
  vita-elf-create $W/j.elf $W/j.velf > $W/velf.log 2>&1; vita-make-fself -a 0x2808000000000000 $W/j.velf $W/$v.self; echo "$v $(( $(date +%s)-t0 )) s"
done
exit 0; fi
arm-vita-eabi-gcc $A ${EXP:-} -O2 -fno-strict-aliasing -w -Wl,-q -Itools -Itools/directo -I$S -o $W/c.elf tools/directo/vita_main.c tools/directo/datos.c tools/directo/convierte.c tools/directo/emit.c tools/directo/x86dec.c $S/debugScreen.c -lSceDisplay_stub -lSceCtrl_stub -lScePower_stub -lSceAppMgr_stub -lz -lm
vita-elf-create $W/c.elf $W/c.velf > $W/velf2.log 2>&1; vita-make-fself -c -a 0x2808000000000000 $W/c.velf $W/eboot.bin
vita-mksfoex -s APP_VER=$(sed -n 's/.*RV_VERSION "0\.\([0-9]*\)\.\([0-9]*\)".*/00.\1\2/p' tools/version.h) -s TITLE_ID=RIVRUN001 -d ATTRIBUTE2=12 "Rivals of Aether" $W/param.sfo
F=(); for f in "$R"/tools/vita_run/fuentes/*; do F+=(-a "$f=fuentes/$(basename "$f")"); done
# LiveArea con el arte del juego: permitido en el VPK publico por decision del usuario (27-12-2026)
[ -f $Y/template.xml ] && F+=(-a $Y/icon0.png=sce_sys/icon0.png -a $Y/pic0.png=sce_sys/pic0.png -a $Y/bg.png=sce_sys/livearea/contents/bg.png -a $Y/startup.png=sce_sys/livearea/contents/startup.png -a $Y/template.xml=sce_sys/livearea/contents/template.xml)
vita-pack-vpk -s $W/param.sfo -b $W/eboot.bin -a $W/cero.self=plantilla.bin -a $W/fun.bin=fun.bin -a $D/nat.txt=nat.txt "${F[@]}" $W/${VPK:-solo}.vpk; ls -l $W/${VPK:-solo}.vpk $W/eboot.bin; echo "$(( $(date +%s)-t0 )) s"
