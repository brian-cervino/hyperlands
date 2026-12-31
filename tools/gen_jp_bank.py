#!/usr/bin/env python3
"""FM-1 SK (Dec 3): SUPERSAW's tables and presets from M-vance / JT-80x0 (bk40-home/M-vance, GPL-3.0).

Reads its gen/mv_tables.h (the JP-8000 laws the JT-8000 measured: filter g per cutoff code, damping, trims, the
Super Saw detune, the envelope coefficients, the filter-env depth) and gen/mv_factory.h (64 JP-8080 patches) and
writes firmware/src/jp_bank.h: the tables as they are, JP_PRESETS (the part preset_t) and JP_EXT (the rest:
eng_jp.c jp_preset).

usage: gen_jp_bank.py <m-vance/firmware/gen> [out.h]
"""
import re
import sys

gen = sys.argv[1]
out = sys.argv[2] if len(sys.argv) > 2 else "firmware/src/jp_bank.h"
tab = open(gen + "/mv_tables.h").read()
fac = open(gen + "/mv_factory.h").read()

L = ["/* SPDX-License-Identifier: GPL-3.0-only */",
     "/* M-vance / JT-80x0's JP-8000 laws and its 64 factory programs (bk40-home/M-vance, GPL-3.0), taken by",
     " * tools/gen_jp_bank.py: do not edit (eng_jp.c) */", ""]
for name in ["MV_FLT_G_Q26", "MV_FLT_R_Q31", "MV_FLT_T24_Q30", "MV_FLT_T12_Q30", "MV_FLT_LC_Q16",
             "MV_SSAW_DETUNE_Q24", "MV_ENV_COEF", "MV_FENV_Q8"]:
    m = re.search(r"static const (\w+) " + name + r"\[(\d+)\] = \{(.*?)\};", tab, re.S)
    assert m, name
    L.append(f"static const {m.group(1)} JP_{name[3:]}[{m.group(2)}] = {{{m.group(3)}}};")
for name in ["MV_FLT_CODE_PER_OCT_Q16", "MV_FLT_G_CODE0_Q8", "MV_FLT_FLOOR_Q8", "MV_FLT_CEIL_LP_Q8",
             "MV_FLT_G_CEIL_LP_Q26", "MV_FLT_G_CEIL_HB_Q26", "MV_FLT_CEIL_HB_Q8", "MV_ENV_OFF_Q30"]:
    m = re.search(r"#define " + name + r" (-?\d+u?)", tab)
    assert m, name
    L.append(f"#define JP_{name[3:]} {m.group(1)}")
L.append("")

blocks = re.findall(r"/\*\s*(\d+) ([^*]*?)\s*\*/\s*([\d,\s]+)\}", fac)[:64]
assert len(blocks) == 64
P, X = [], []
OSC1 = {0: 0, 4: 1, 5: 2, 6: 3, 1: 0, 2: 2, 3: 0}     # SUPER SAW, SQR, SAW, TRI (TRI MOD / FEEDBACK: SUPER SAW, NOISE: SAW)
for n, name, b in blocks:
    v = [int(x) for x in b.replace("\n", " ").split(",") if x.strip()]
    o1 = OSC1[v[30]]
    c1, c2 = v[31], v[32]
    if v[30] != 0:                                    # (DETUNE / MIX only mean something on the Super Saw)
        c2 = 0
    ftype = {2: 0, 0: 2, 1: 3}[v[39]]                 # LPF HPF BPF -> LP24 / HP / BP; slope -12 -> LP12
    if ftype == 0 and v[40] == 0:
        ftype = 1
    e = [o1, c1, c2, v[23], v[41], v[42], v[46], ftype]
    env = v[54:58]
    mono = 1 if v[71] else 0
    nm = name.upper().strip()[:15]
    mfx, mlev = v[61], v[62]                          # (Dec 6) the JP's multi-FX: SUPER CHORUS (0..3) -> the track's
    cho = mlev if mfx <= 3 else (mlev * 3) // 5 if mfx <= 11 else 0   # CHORUS send; flanger / phaser a share; drive none
    dly = min(127, v[66]) if v[66] else 0             # DELAY LEVEL -> the DELAY send
    P.append(f'    {{"{nm}", {{{", ".join(map(str, e))}}}, {{{", ".join(map(str, env))}}}, 0, {mono}, '
             f'{{1, {1 + min(127, cho)}, {1 + dly}, 26}}, 0}},')
    rng = v[35]
    semi = 0 if rng in (0,) or rng >= 50 else rng - 25
    X.append(f"    {{{v[33]}, {semi}, {v[36] - 50}, {v[43] - 64}, {v[47]}, {v[48]}, {v[49]}, {v[50]}, "
             f"{127 - v[51]}, {v[37]}, {min(2, v[245]) if len(v) > 245 else 0}, {v[73] - 2}, {v[59] - 64}, {v[60] - 64}}},")   # (+ OSC SHIFT, TONE)

L += ["typedef struct { uint8_t o2; int8_t semi, fine, key; uint8_t fa, fd, fs, fr, lvl, o2c1, gain; int8_t shift, bass, treble; } jp_ext_t;",
      "", "static const preset_t JP_PRESETS[] = {"] + P + ["};", "#define JP_N 64u", "",
      "static const jp_ext_t JP_EXT[JP_N] = {"] + X + ["};", ""]
open(out, "w").write("\n".join(L))
print(out, len(P))
