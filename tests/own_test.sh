#!/bin/sh
# Two firmwares taking turns on one FM-1 (tests/own_test.c): neither opens the other's songs and sounds, neither erases
# them unasked, and what comes back is what was left. The other one is this code with a mark of its own ("BLK").
# Hyperlands twice: as 1.0.7 (STYLE_GUARD 0: it knows nothing of marks) and as it is. After one plain build (build/gen).
#   OWN_SHOTS=dir   the other firmware's SAVE pages as pictures (.ppm)
set -e
cd "$(dirname "$0")/.."
O=build/own; mkdir -p "$O"
F="-O1 -w -std=gnu99 -ffp-contract=off -DFM1SK_UI=1 -DFM1SK_SONG=1 -Ibuild/gen -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1"
# shellcheck disable=SC2086
${CC:-cc} $F -DSTYLE_GUARD=0 -o "$O/hl107" tests/own_test.c -lm & A=$!
# shellcheck disable=SC2086
${CC:-cc} $F -o "$O/hlnext" tests/own_test.c -lm & B=$!
# shellcheck disable=SC2086
${CC:-cc} $F -DSTYLE_MARK=0x4B4C42u '-DSTYLE_NAME="BLANK"' -o "$O/blank" tests/own_test.c -lm & C=$!
wait $A; wait $B; wait $C
"$O/hl107" fill "$O/a.nor"
( cp "$O/a.nor" "$O/b.nor" && "$O/blank" visit "$O/b.nor" &&         # a visit, then back: to 1.0.7 and to this one
  "$O/hl107" back "$O/b.nor" "$O/a.nor" && "$O/hlnext" back "$O/b.nor" "$O/a.nor" ) > "$O/1.txt" 2>&1 & A=$!
"$O/hlnext" back "$O/a.nor" "$O/a.nor" > "$O/2.txt" 2>&1 & B=$!      # this one over 1.0.7: nothing asked
( cp "$O/a.nor" "$O/c.nor" && "$O/blank" replace "$O/c.nor" &&       # the other's music given up for the blank one's
  "$O/blank" again "$O/c.nor" && cp "$O/c.nor" "$O/d.nor" &&
  "$O/blank" third "$O/d.nor" && "$O/hlnext" returned "$O/c.nor" ) > "$O/3.txt" 2>&1 & C=$!
ok=0; wait $A || ok=1; wait $B || ok=1; wait $C || ok=1
cat "$O/1.txt" "$O/2.txt" "$O/3.txt"; [ $ok = 0 ]
echo "two firmwares on one FM-1: passed"
