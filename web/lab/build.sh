#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Hyperlands Sound Lab: web/lab/lab.c (the emulator + the lab's calls) to WebAssembly, with the page.
#   web/lab/build.sh  ->  build/lab/{index.html, worklet.js, lab.wasm}
# Run after one ./build.sh (build/gen). Emscripten (the emscripten/emsdk image), as web/emu/build.sh.
set -e
cd "$(dirname "$0")/../.."
[ -f build/gen/felucca_tables.h ] || { echo "lab: run ./build.sh once first (build/gen)"; exit 1; }
mkdir -p build/lab
emcc -O2 -ffp-contract=off -std=gnu99 -w -DFM1SK_UI=1 -DFM1SK_SONG=1 '-DFELUCCA_VERSION="LAB"' \
    -Ibuild/gen -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 \
    --no-entry -sSTANDALONE_WASM -sSTACK_SIZE=1048576 -sINITIAL_MEMORY=33554432 -sFILESYSTEM=0 \
    -o build/lab/lab.wasm web/lab/lab.c
cp web/lab/index.html web/lab/worklet.js build/lab/
echo "lab: build/lab ($(wc -c < build/lab/lab.wasm | tr -d ' ') B wasm)"
