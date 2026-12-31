#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The stand-in FM-1 for web/test_editor.mjs (web/editor/sim.c) to WebAssembly -> build/editor/sim.wasm
# Run after one ./build.sh (build/gen), in the emscripten/emsdk image, as web/emu/build.sh.
# SIM_OUT its name (sim), SIM_GEN the made tables (build/gen; another style's: build/own/gen, tests/own_test.sh),
# SIM_CFLAGS more flags: web/test_own.mjs has an FM-1 with each of two firmwares
set -e
cd "$(dirname "$0")/../.."
mkdir -p build/editor
SIM_OUT="build/editor/${SIM_OUT:-sim}.wasm"
emcc -O2 -ffp-contract=off -std=gnu99 -w -DFM1SK_UI=1 -DFM1SK_SONG=1 $SIM_CFLAGS '-DFELUCCA_VERSION="TEST"' \
    ${STYLE:+-DSTYLE_H="\"../../styles/$STYLE/style.h\""} "-I${SIM_GEN:-build/gen}" -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 \
    --no-entry -sSTANDALONE_WASM -sSTACK_SIZE=1048576 -sINITIAL_MEMORY=33554432 -sFILESYSTEM=0 \
    -o "$SIM_OUT" web/editor/sim.c
echo "editor: $SIM_OUT ($(wc -c < "$SIM_OUT" | tr -d ' ') B)"
