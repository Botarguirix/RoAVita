#!/bin/bash
# Copia privada de vitaGL para el port (WSL): superficies sin memoria de profundidad (DEPTH_STENCIL_HACK: el juego
# es 2D y cada superficie gastaba el doble), y sin pantalla de inicio. Con HAVE_CUSTOM_HEAP, las etiquetas del
# gestor van en RAM y no entre las imagenes (algo las pisaba al empezar una partida de Practica).
# HAVE_SHADER_CACHE: los shaders compilados se guardan en ux0:data/rivals/shaders.
# La libreria comun de vitasdk no se toca. Uso: bash tools/vita_run/vitagl.sh [fuente=~/vitadeps/vitaGL]
set -eu
SRC=${1:-$HOME/vitadeps/vitaGL}; D=$HOME/rv/vitaGL; export VITASDK=${VITASDK:-$HOME/vitasdk}; export PATH="$VITASDK/bin:$PATH"
mkdir -p "$D"; tar -C "$SRC" --exclude=.git -cf - . | tar -C "$D" -xf -; cd "$D"; make clean >/dev/null 2>&1 || true
# margen bajo cada superficie (texturas creadas sin datos): 32 filas de mas, ver SURF_PAD en gfx.c
n=$(grep -n 'texture_data = gpu_alloc_mapped_for_gpu(tex_size);' source/utils/gpu_utils.c | head -1 | cut -d: -f1)  # la primera: gpu_alloc_texture
sed -i "${n}s/(tex_size)/(tex_size + (data ? 0 : aligned_w * 32 * bpp))/" source/utils/gpu_utils.c
grep -q "aligned_w \* 32 \* bpp" source/utils/gpu_utils.c || { echo "error: no se pudo aplicar el margen de las superficies"; exit 1; }
# al soltar una textura, esperar siempre a que la GPU acabe: vitaGL la liberaba al momento si hacia rato que no se leia, aunque
# fuera una superficie donde aun se estaba dibujando, y la GPU pisaba las etiquetas del gestor (cierres al empezar partida)
sed -i 's/if (vgl_framecount - tex->last_frame > FRAME_PURGE_FREQ) {/if (0) {/' source/utils/gpu_utils.h
[ "$(grep -c 'if (0) {' source/utils/gpu_utils.h)" -ge 2 ] || { echo "error: no se pudo aplicar la espera al soltar texturas"; exit 1; }
make -j3 DEPTH_STENCIL_HACK=1 NO_SPLASHSCREEN=1 HAVE_CUSTOM_HEAP=1 HAVE_SHADER_CACHE=1 > make.log 2>&1 || { tail -5 make.log; exit 1; }
ls -la libvitaGL.a
