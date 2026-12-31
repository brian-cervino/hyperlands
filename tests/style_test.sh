#!/bin/sh
# checks one style (styles/<STYLE>) against the core: its tables, its effect pack (tests/effect_test.c), its
# lists and patterns (tests/style_test.c), then random buttons, keys and knobs with memory checks (tests/zz_monkey.c).
# The whole of Hyperlands' tests run with the core's default style; this is what every other style gets. After one plain
# build (build/gen). If the blank style fails here and Hyperlands' tests pass, Hyperlands has crept into the core.
#   tests/style_test.sh STYLE [PICTURES]      PICTURES: a folder for HOME with each pattern (.ppm)
set -e
cd "$(dirname "$0")/.."
STYLE="$1"; export STYLE
OUT="build/style_$STYLE"
[ -f "styles/$STYLE/style.h" ] || { echo "no style $STYLE"; exit 1; }
mkdir -p "$OUT/gen" ${2:+"$2"}
rm -f "$OUT/effect_test" "$OUT/style_test" "$OUT/lfo_test" "$OUT/monkey" "$OUT/knob_late" "$OUT/rec_page" "$OUT/dset" "$OUT/link" "$OUT/keep"   # (one that does not compile must not run an older copy)
python3 tests/style_mark.py
cp build/gen/*.h "$OUT/gen/"
python3 tools/gen_kv_tables.py "$OUT/gen/kv_tables.h"
python3 tools/gen_sy_tables.py "$OUT/gen/felucca_sy.h"
python3 tools/gen_fm6_patches.py "$OUT/gen/felucca_fm6.h"
I="-Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -Ifirmware/src -I$OUT/gen"
D="-DSTYLE_H=\"../../styles/$STYLE/style.h\""
SAN="-g -fsanitize=address,undefined -fno-sanitize=shift"      # (shift: << of a negative number, everywhere in the core)
# shellcheck disable=SC2086
${CC:-cc} -O1 -w $I "$D" -o "$OUT/effect_test" tests/effect_test.c -lm &
# shellcheck disable=SC2086
${CC:-cc} -O1 -w $I "$D" -o "$OUT/style_test" tests/style_test.c -lm &
# shellcheck disable=SC2086
${CC:-cc} -O1 -w $I "$D" -o "$OUT/lfo_test" tests/style_lfo_test.c -lm &
# shellcheck disable=SC2086
${CC:-cc} -O1 -w $I "$D" -o "$OUT/knob_late" tests/knob_late_test.c -lm &
# shellcheck disable=SC2086
${CC:-cc} -O1 -w $SAN -fno-sanitize-recover=all $I "$D" -o "$OUT/rec_page" tests/rec_page_test.c -lm &
# shellcheck disable=SC2086
${CC:-cc} -O1 -w $SAN $I "$D" -o "$OUT/dset" tests/dset_test.c -lm &
# shellcheck disable=SC2086
${CC:-cc} -O1 -w $SAN $I "$D" -o "$OUT/link" tests/link_test.c -lm &
# shellcheck disable=SC2086
${CC:-cc} -O1 -w $SAN $I "$D" -o "$OUT/keep" tests/sound_keep_test.c -lm &
# shellcheck disable=SC2086
${CC:-cc} -O1 -w $SAN -fno-sanitize-recover=all $I "$D" -o "$OUT/monkey" tests/zz_monkey.c -lm &
HALF=$(sed -n 's/^#define STYLE_HALF_FRAMES \([0-9]*\).*/\1/p' "styles/$STYLE/style.h")
rm -f "$OUT/uac_test"                                           # (a style's longer pieces: the USB recording with its deep ring)
# shellcheck disable=SC2086
[ -z "$HALF" ] || ${CC:-cc} -O2 -w $I -DT_CDC=1 -DHALF_FRAMES="$HALF" -DFELUCCA_UAC_DEEP=1 -o "$OUT/uac_test" tests/uac_test.c -lm &
wait
[ -z "$HALF" ] || { "$OUT/uac_test" > "$OUT/uac.txt" || { grep FAIL "$OUT/uac.txt"; exit 1; }; echo "USB recording with $HALF-frame pieces: ok"; }
"$OUT/effect_test"
LIST=1 "$OUT/style_test" > "$OUT/presets.txt"
python3 tests/style_places.py "$OUT/presets.txt"
"$OUT/style_test" ${2:+"$2"}
"$OUT/knob_late" > "$OUT/knob_late.txt" & K=$!
"$OUT/rec_page" > "$OUT/rec_page.txt" & R=$!
"$OUT/dset" > "$OUT/dset.txt" & T=$!
"$OUT/link" > "$OUT/link.txt" & N=$!
"$OUT/keep" > "$OUT/keep.txt" & H=$!
"$OUT/lfo_test" > "$OUT/lfo.txt" & L=$!                      # (side by side)
"$OUT/monkey" 1 1500 > "$OUT/monkey1.txt" & M=$!
"$OUT/monkey" 2 1500 > "$OUT/monkey2.txt"
wait $M
wait $K || { cat "$OUT/knob_late.txt"; exit 1; }
tail -1 "$OUT/knob_late.txt"
wait $R || { cat "$OUT/rec_page.txt"; exit 1; }
echo "REC's page: ok"
wait $L || { cat "$OUT/lfo.txt"; exit 1; }
tail -1 "$OUT/lfo.txt"
wait $T || { cat "$OUT/dset.txt"; exit 1; }
tail -1 "$OUT/dset.txt"
wait $N || { cat "$OUT/link.txt"; exit 1; }
tail -1 "$OUT/link.txt"
wait $H || { cat "$OUT/keep.txt"; exit 1; }
tail -1 "$OUT/keep.txt"
echo "style $STYLE: passed"
