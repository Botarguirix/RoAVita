#!/bin/bash
# Copia privada de vitaGL para el port (WSL): superficies sin memoria de profundidad (DEPTH_STENCIL_HACK: el juego
# es 2D y cada superficie gastaba el doble), y sin pantalla de inicio. Con HAVE_CUSTOM_HEAP, las etiquetas del
# gestor van en RAM y no entre las imagenes (algo las pisaba al empezar una partida de Practica).
# La libreria comun de vitasdk no se toca. Uso: bash tools/vita_run/vitagl.sh [fuente=~/vitadeps/vitaGL]
set -eu
SRC=${1:-$HOME/vitadeps/vitaGL}; D=$HOME/rv/vitaGL; export VITASDK=${VITASDK:-$HOME/vitasdk}; export PATH="$VITASDK/bin:$PATH"
mkdir -p "$D"; tar -C "$SRC" --exclude=.git -cf - . | tar -C "$D" -xf -; cd "$D"; make clean >/dev/null 2>&1 || true
make -j3 DEPTH_STENCIL_HACK=1 NO_SPLASHSCREEN=1 HAVE_CUSTOM_HEAP=1 > make.log 2>&1 || { tail -5 make.log; exit 1; }
ls -la libvitaGL.a
