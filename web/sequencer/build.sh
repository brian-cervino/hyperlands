#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Hyperlands: the song page's FM-1 (web/sequencer/seq.c) to WebAssembly -> build/sequencer/seq.wasm
# Run after one ./build.sh (build/gen), in the emscripten/emsdk image, as web/emu/build.sh. web/make_site.py puts the
# page itself together.
set -e
cd "$(dirname "$0")/../.."
[ -f build/gen/felucca_tables.h ] || { echo "sequencer: run ./build.sh once first (build/gen)"; exit 1; }
mkdir -p build/sequencer
# shellcheck disable=SC2086
emcc ${EMU_OPT:--O2} -ffp-contract=off -std=gnu99 -w -DFM1SK_UI=1 -DFM1SK_SONG=1 ${EMU_CFLAGS:-} '-DFELUCCA_VERSION="SEQ"' \
    -Ibuild/gen -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 \
    --no-entry -sSTANDALONE_WASM -sSTACK_SIZE=1048576 -sINITIAL_MEMORY=33554432 -sFILESYSTEM=0 \
    -o build/sequencer/seq.wasm web/sequencer/seq.c
echo "sequencer: build/sequencer/seq.wasm ($(wc -c < build/sequencer/seq.wasm | tr -d ' ') B)"
