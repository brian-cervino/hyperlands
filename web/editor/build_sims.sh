#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# the FM-1s of web/test_editor.mjs and web/test_own.mjs, side by side: hlnext (this firmware; sim is the same one), sim107
# (STYLE_GUARD 0, as 1.0.7: it says nothing of marks) and blank (another firmware: this code with a mark of its own).
# After one plain build, in the emscripten/emsdk image.
set -e
cd "$(dirname "$0")/../.."
SIM_OUT=hlnext sh web/editor/build_sim.sh & A=$!
SIM_OUT=sim107 SIM_CFLAGS=-DSTYLE_GUARD=0 sh web/editor/build_sim.sh & B=$!
SIM_OUT=blank SIM_CFLAGS='-DSTYLE_MARK=0x4B4C42u -DSTYLE_NAME="BLANK"' sh web/editor/build_sim.sh & C=$!
wait $A; wait $B; wait $C
cp build/editor/hlnext.wasm build/editor/sim.wasm
