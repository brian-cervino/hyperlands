#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# the FM-1s of web/test_editor.mjs and web/test_own.mjs, side by side: hlnext (Hyperlands; sim is the
# same one), sim107 (STYLE_GUARD 0, as 1.0.7) and blank (the blank style). After one plain build, in the emscripten/emsdk image.
set -e
cd "$(dirname "$0")/../.."
G=build/editor/gen_blank; mkdir -p "$G"; cp build/gen/*.h "$G/"
STYLE=blank python3 tools/gen_kv_tables.py "$G/kv_tables.h" & A=$!
STYLE=blank python3 tools/gen_sy_tables.py "$G/felucca_sy.h" & B=$!
SIM_OUT=hlnext sh web/editor/build_sim.sh & C=$!
SIM_OUT=sim107 SIM_CFLAGS=-DSTYLE_GUARD=0 sh web/editor/build_sim.sh & D=$!
wait $A; wait $B
STYLE=blank SIM_OUT=blank SIM_GEN="$G" sh web/editor/build_sim.sh & E=$!
STYLE=blank SEQ_OUT=blank SEQ_GEN="$G" sh web/sequencer/build.sh            # (Dec 27: web/test_seq.mjs blank)
wait $E
wait $C; wait $D
cp build/editor/hlnext.wasm build/editor/sim.wasm
