#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# web/test_smk37.mjs with its programs (needs cc and node).   sh tests/run_smk_page.sh PRO.fwsc ELITE.fwsc FM-1.fwsc
set -e
cd "$(dirname "$0")/.."
O=${PIPES:-build/smk37/pipes}
F="-std=gnu99 -O1 -w -DBOARD_SMK37=1 -Ifirmware/bsp-smk37/boards/smk37 -Ifirmware/bsp-smk37/chip"
id() { python3 -c 'import sys; r = open(sys.argv[1], "rb").read(); print("".join(chr((r[i * 48 + 47] - i - 1) & 255) for i in range(20) if r[i * 48 + 47] != 0x7D))' "$1"; }
pipes() {                                # MODEL PACKAGE: the keyboard with another firmware, with this one, and its loader
    mkdir -p "$O/$1"
    # shellcheck disable=SC2086
    { ${CC:-cc} $F "-DSMK_MODEL=\"SMK-37 $1\"" "-DWHO=\"SMK-37 $1_920\"" -o "$O/$1/old" tests/smk_pipe.c
      ${CC:-cc} $F "-DSMK_MODEL=\"SMK-37 $1\"" "-DWHO=\"$(id "$2")\"" -o "$O/$1/new" tests/smk_pipe.c
      ${CC:-cc} $F "-DSMK_MODEL=\"SMK-37 $1\"" -DLOADER -o "$O/$1/loader" tests/smk_pipe.c; }
}
pipes Pro "$1"; pipes Elite "$2"
node web/test_smk37.mjs "$1" "$2" "$3" "$O"
