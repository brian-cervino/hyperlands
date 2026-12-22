#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The stand-in FM-1 for web/test_editor.mjs (web/editor/sim.c) to WebAssembly -> build/editor/sim.wasm
# Run after one ./build.sh (build/gen), in the emscripten/emsdk image, as web/emu/build.sh.
set -e
cd "$(dirname "$0")/../.."
mkdir -p build/editor
emcc -O2 -ffp-contract=off -std=gnu99 -w -DFM1SK_UI=1 -DFM1SK_SONG=1 '-DFELUCCA_VERSION="TEST"' \
    -Ibuild/gen -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 \
    --no-entry -sSTANDALONE_WASM -sSTACK_SIZE=1048576 -sINITIAL_MEMORY=33554432 -sFILESYSTEM=0 \
    -o build/editor/sim.wasm web/editor/sim.c
echo "editor: build/editor/sim.wasm ($(wc -c < build/editor/sim.wasm | tr -d ' ') B)"
