#!/bin/sh
# Hyperlands and the blank style taking turns on one FM-1 (tests/own_test.c): neither opens the other's songs
# and sounds, neither erases them unasked, and what comes back is what was left. Hyperlands twice: as 1.0.7
# (STYLE_GUARD 0: it knows nothing of marks) and as it is. After one plain build (build/gen).
#   OWN_SHOTS=dir   the blank firmware's SAVE pages as pictures (.ppm)
set -e
cd "$(dirname "$0")/.."
O=build/own; mkdir -p "$O/gen"
cp build/gen/*.h "$O/gen/"
STYLE=blank python3 tools/gen_kv_tables.py "$O/gen/kv_tables.h" & A=$!
STYLE=blank python3 tools/gen_sy_tables.py "$O/gen/felucca_sy.h" & B=$!
python3 tools/gen_kv_tables.py "$O/kv_tables.h" & C=$!
wait $A; wait $B; wait $C
cmp -s "$O/kv_tables.h" build/gen/kv_tables.h || { echo "build/gen is not Hyperlands'"; exit 1; }
I="-Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1"
F="-O1 -w -std=gnu99 -ffp-contract=off -DFM1SK_UI=1 -DFM1SK_SONG=1"
# shellcheck disable=SC2086
${CC:-cc} $F -Ibuild/gen $I -DSTYLE_GUARD=0 -o "$O/hl107" tests/own_test.c -lm & A=$!
# shellcheck disable=SC2086
${CC:-cc} $F -Ibuild/gen $I -o "$O/hlnext" tests/own_test.c -lm & B=$!
# shellcheck disable=SC2086
${CC:-cc} $F "-I$O/gen" $I '-DSTYLE_H="../../styles/blank/style.h"' -o "$O/blank" tests/own_test.c -lm & C=$!
wait $A; wait $B; wait $C
"$O/hl107" fill "$O/a.nor"
( cp "$O/a.nor" "$O/b.nor" && "$O/blank" visit "$O/b.nor" &&         # a visit, then back: to the released one and the next
  "$O/hl107" back "$O/b.nor" "$O/a.nor" && "$O/hlnext" back "$O/b.nor" "$O/a.nor" ) > "$O/1.txt" 2>&1 & A=$!
"$O/hlnext" back "$O/a.nor" "$O/a.nor" > "$O/2.txt" 2>&1 & B=$!      # the next Hyperlands over the released one: nothing asked
( cp "$O/a.nor" "$O/c.nor" && "$O/blank" replace "$O/c.nor" &&       # the other's music given up for the blank one's
  "$O/blank" again "$O/c.nor" && cp "$O/c.nor" "$O/d.nor" &&
  "$O/blank" third "$O/d.nor" && "$O/hlnext" returned "$O/c.nor" ) > "$O/3.txt" 2>&1 & C=$!
ok=0; wait $A || ok=1; wait $B || ok=1; wait $C || ok=1
cat "$O/1.txt" "$O/2.txt" "$O/3.txt"; [ $ok = 0 ]
echo "two firmwares on one FM-1: passed"
