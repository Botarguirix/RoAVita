#!/bin/bash
# VPK del banco del runtime nativo (roadmap 9.4). Lleva codigo y datos derivados del juego
# (rt_orig.c traducido, 2 paginas de .rdata, casos): SOLO en work/, VPK privado para tu consola.
# Requisitos: work/vita_rtn/rt_orig.c (x86c.py sobre zranges_rt.txt, ver docs/RUNTIME_NATIVO.md)
#             work/test_rtn/{vita_casos.bin,rdata.bin} (ref.py gen + vitaprep)
# Uso (Git Bash, desde la raiz del repo): tools/test_rtn/vita/build.sh
set -e
export PATH="/c/vitasdk/bin:/c/msys64/usr/bin:$PATH"
O=work/vita_rtn; mkdir -p $O/tmp; export TMP=$(cygpath -w $O/tmp) TEMP=$(cygpath -w $O/tmp)
CF="-pipe -O2 -mcpu=cortex-a9 -mthumb -mfpu=neon -mfloat-abi=hard -Wl,-q -I tools -w"
arm-vita-eabi-gcc $CF -o $O/banco.elf tools/test_rtn/vita/main.c tools/rt_native.c $O/rt_orig.c \
    -lScePower_stub -lSceIofilemgr_stub -lSceLibKernel_stub -lm
vita-elf-create $O/banco.elf $O/banco.velf >/dev/null
vita-make-fself -s $O/banco.velf $O/eboot.bin
vita-mksfoex -s TITLE_ID=RIVRTN001 "Rivals banco runtime" $O/param.sfo
vita-pack-vpk -s $O/param.sfo -b $O/eboot.bin \
    -a work/test_rtn/vita_casos.bin=vita_casos.bin -a work/test_rtn/rdata.bin=rdata.bin $O/banco.vpk
ls -la $O/eboot.bin $O/banco.vpk
