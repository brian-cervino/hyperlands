#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The SMK-37's version on the computer: the panel, everything that is saved and where, the power lost at every write
# (tests/smk_test.c), its package beside the maker's layout (tests/smk_pkg_test.py), and felucca-bsp's own tests of the
# board's flash map, its updater and its loader. After BOARD=smk37 tools/build.py with the same STYLE.
#   sh tests/run_smk.sh STYLE [a keyboard's memory reading, 1 MiB [the maker's package [an FM-1's package]]]
# (those three are never in the repository; without them the made-up ones are used)
# MODEL=elite: the Elite's package, updater and loader only; the rest is the Pro's, the same code
set -e
cd "$(dirname "$0")/.."
ST=${1:?the style}; MEM=${2:-}; MAKER=${3:-}; FM1=${4:-}
NAME="SMK-37 Pro"; D=build/smk37; [ "${MODEL:-pro}" = pro ] || { NAME="SMK-37 Elite"; D=build/smk37-elite; }
O=$D/host; mkdir -p "$O"
F="-w -std=gnu99 -ffp-contract=off -DBOARD_SMK37=1 -DFM1SK_UI=1 -DFM1SK_SONG=1"
I="-Ibuild/smk37/gen -Ifirmware/src -Ifirmware/bsp-smk37/boards/smk37 -Ifirmware/bsp-smk37/chip -Ifirmware/hal"
B=firmware/bsp-smk37/tests
updates() {
    ok=0
    python3 tests/smk_pkg_test.py $D ${MAKER:+"$MAKER"} > "$O/pkg.txt" 2>&1 || ok=1
    # the update itself: the entry in the app and the loader, on this package
    ${CC:-cc} -O1 -w -std=gnu99 -DBOARD_SMK37=1 "-DSMK_MODEL=\"$NAME\"" -Ifirmware/bsp-smk37/boards/smk37 -Ifirmware/bsp-smk37/chip -o "$O/ota_test" tests/ota_test.c
    ${CC:-cc} -O1 -w -std=gnu99 -DBOARD_SMK37=1 "-DSMK_MODEL=\"$NAME\"" -Ifirmware/bsp-smk37/boards/smk37 -Ifirmware/bsp-smk37/chip -o "$O/ldr_test" tests/ldr_test.c
    PK=$(ls -t $D/*.fwsc | head -1)                      # (the last one built)
    head -c 200000 $D/felucca.bin > "$O/old_app.bin"
    python3 tools/fm1pkg_make.py "$O/old_app.bin" $D/loader/ota.bin "$O/old.fwsc" --board smk37 --product "${NAME}_900" > /dev/null
    "$O/ldr_test" "$O/old.fwsc" "$PK" > "$O/ldr.txt" 2>&1 || ok=1
    if [ -n "$MEM" ]; then "$O/ldr_test" "$O/old.fwsc" "$PK" "$MEM" >> "$O/ldr.txt" 2>&1 || ok=1; fi
    if [ -n "$FM1" ]; then "$O/ota_test" "$PK" "$MEM" "$MAKER" "$FM1" > "$O/ota.txt" 2>&1 || ok=1
    else "$O/ota_test" "$PK" > "$O/ota.txt" 2>&1 || ok=1; fi
    return $ok
}
if [ "${MODEL:-pro}" != pro ]; then
    ok=0; updates || ok=1
    cat "$O/pkg.txt" "$O/ota.txt" "$O/ldr.txt"
    [ $ok = 0 ] || { echo "$NAME: FAILED ($O)"; exit 1; }
    echo "$NAME: passed"; exit 0
fi
# shellcheck disable=SC2086
${CC:-cc} -O1 $F $I "-DSTYLE_H=\"../../styles/$ST/style.h\"" -o "$O/smk_test" tests/smk_test.c -lm & P1=$!
# shellcheck disable=SC2086
${CC:-cc} -O1 -g -fsanitize=address,undefined -fno-sanitize=shift,signed-integer-overflow,alignment $F $I "-DSTYLE_H=\"../../styles/$ST/style.h\"" \
    -o "$O/smk_test_san" tests/smk_test.c -lm & P2=$!
sh $B/run_flash_tests.sh > "$O/bsp_flash.txt" 2>&1 & P3=$!
# (its run_ldr_bounds_test.sh, its layouts side by side; 5 is the SMK-37's own loader)
bounds() {
    # shellcheck disable=SC2086
    (cd firmware/bsp-smk37 && ${CC:-cc} -std=c11 -O1 -w -fsanitize=address,undefined -fno-sanitize-recover=undefined -Ichip $2 \
        tests/ldr_bounds_test.c -o "../../$O/bounds$1" && "../../$O/bounds$1") > "$O/bsp_ldr$1.txt" 2>&1
}
bounds 1 "" & P4=$!
P10=; P11=; P12=; L=
if [ -n "${ALL:-}" ]; then                                   # ALL=1: the FM-1's bigger layouts too, about 5 minutes; nothing here uses them
bounds 2 "-DFL_APP_END=0xB0000u -DLDR_SLOT_SWITCH=1" & P10=$!
bounds 3 "-DFL_APP_END=0xB0000u -DLDR_SLOT_SWITCH=1 -DLDR_CLEAR_END=0xD0000u" & P11=$!
bounds 4 "-DFL_APP_END=0xC0000u -DLDR_SLOT_SWITCH=1" & P12=$!
L="bsp_ldr2 bsp_ldr3 bsp_ldr4"
fi
bounds 5 "-DLDR_SMK37" & P13=$!
sh $B/run_ota_test.sh > "$O/bsp_ota.txt" 2>&1 & P5=$!
wait $P1; wait $P2
"$O/smk_test" panel > "$O/panel.txt" 2>&1 & P1=$!
"$O/smk_test" hands > "$O/hands.txt" 2>&1 & P14=$!
"$O/smk_test" taps > "$O/taps.txt" 2>&1 & P16=$!
"$O/smk_test" jacks > "$O/jacks.txt" 2>&1 & P17=$!
ASAN_OPTIONS=detect_leaks=0 "$O/smk_test_san" jacks > "$O/san_jacks.txt" 2>&1 & P18=$!
"$O/smk_test" store > "$O/store.txt" 2>&1 & P2=$!
"$O/smk_test" cuts > "$O/cuts.txt" 2>&1 & P7=$!
ASAN_OPTIONS=detect_leaks=0 "$O/smk_test_san" panel > "$O/san_panel.txt" 2>&1 & P8=$!
ASAN_OPTIONS=detect_leaks=0 "$O/smk_test_san" hands > "$O/san_hands.txt" 2>&1 & P15=$!
ASAN_OPTIONS=detect_leaks=0 "$O/smk_test_san" store > "$O/san_store.txt" 2>&1 & P9=$!
ok=0
updates || ok=1
for p in $P1 $P2 $P3 $P4 $P5 $P7 $P8 $P9 $P10 $P11 $P12 $P13 $P14 $P15 $P16 $P17 $P18; do wait "$p" || ok=1; done
if [ -n "$MEM" ]; then "$O/smk_test" memory "$MEM" > "$O/memory.txt" 2>&1 || ok=1; cat "$O/memory.txt"; fi
cat "$O/panel.txt" "$O/hands.txt" "$O/jacks.txt" "$O/taps.txt" "$O/store.txt" "$O/cuts.txt" "$O/pkg.txt" "$O/ota.txt" "$O/ldr.txt"
grep -h "runtime error\|ERROR: AddressSanitizer" "$O/san_panel.txt" "$O/san_hands.txt" "$O/san_jacks.txt" "$O/san_store.txt" && ok=1
for f in bsp_flash bsp_ldr1 $L bsp_ldr5 bsp_ota san_panel san_hands san_jacks san_store; do
    if grep -q "FAIL" "$O/$f.txt"; then grep "FAIL" "$O/$f.txt"; ok=1; fi
    printf '  %-20s %s checks\n' "$f" "$(grep -c "ok\|in bounds" "$O/$f.txt")"
done
[ $ok = 0 ] || { echo "SMK-37: FAILED ($O)"; exit 1; }
echo "SMK-37: passed"
