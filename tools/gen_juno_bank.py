#!/usr/bin/env python3
"""FM-1 SK (Dec 3): FM-106's 128 factory Juno-106 programs (fm106_presets.h) as JUNO's presets.

Writes firmware/src/juno_bank.h: JUNO_PRESETS (the part preset_t holds) and JUNO_EXT (the rest: eng_juno.c
juno_preset). The Juno's LFO goes to the host's LFO (rate, fade-in and the PIT / FLT / SHP depths, matched by
their laws); its chorus to the track's CHORUS send.

usage: gen_juno_bank.py <fm106_presets.h> [out.h]
"""
import math
import re
import sys

src = open(sys.argv[1]).read()
out = sys.argv[2] if len(sys.argv) > 2 else "firmware/src/juno_bank.h"
body = src.split("FM106_PRESETS[FM106_NUM_FACTORY_PRESETS] = {", 1)[1]
progs = re.findall(r'\{"([^"]*)",\s*\{([^}]*)\}\}', body)[:128]
assert len(progs) == 128, len(progs)


def host_lfo_rate(r):
    """the Juno's LFO (rate * 0.1232 Hz) on the host's law (0.05 * 800 ** (v / 127) Hz)"""
    if r <= 0:
        return 0
    hz = r * 12000 * 44100 / 2 ** 32
    return max(0, min(127, round(127 * math.log(hz / 0.05) / math.log(800))))


def host_fade(d):
    """the Juno's LFO delay (d * 520 samples, then a 250 ms ramp) on the host's fade law (10000 ** (v / 127) ms)"""
    if d <= 0:
        return 0
    ms = d * 520 / 44.1 + 250
    return max(1, min(127, round(127 * math.log10(ms) / 4)))


P, X = [], []
for name, vals in progs:
    p = [int(v) for v in vals.split(",")]
    p += [0] * (66 - len(p))
    saw, pulse = p[24], p[23]
    wave = 2 if saw and pulse else 0 if saw else 1 if pulse else 3
    lfo_pwm = p[33] == 0
    pwm = p[6] // 2 if lfo_pwm else p[6]
    sub = p[7] if p[25] else 0
    hpf = p[9] if p[9] <= 3 else 1
    e = [wave, min(pwm, 105), sub, p[8], p[10], p[11], p[12], hpf]
    env = p[16:20]
    ch = (1 if p[27] else 0) + (2 if p[28] else 0)
    cho = [0, 50, 75, 100][ch]
    mono = 1 if p[49] == 1 else 0
    nm = re.sub(r"\s+", " ", name.upper()).strip()[:15]
    fx = f"{{1, {cho + 1}, 1, 21}}"                     # DIST 0, CHORUS by the Juno's I / II, DELAY 0, REVERB 20
    P.append(f'    {{"{nm}", {{{", ".join(map(str, e))}}}, {{{", ".join(map(str, env))}}}, 0, {mono}, {fx}, 0}},')
    rng = {0: 1, 1: 0, 2: 2}.get(p[29], 0)            # the Juno's 16' 8' 4' as RANGE 1 0 2
    lpit = 0 if not p[5] else max(1, round(p[5] * 1.04 * 16 / (3 * 127)))
    lflt = round(p[13] / 4)
    lshp = (p[6] // 2) if lfo_pwm else 0
    X.append(f"    {{{p[14]}, {1 if p[34] else 0}, {1 if p[35] else 0}, {rng}, {host_lfo_rate(p[3])}, "
             f"{host_fade(p[4])}, {lpit}, {lflt}, {lshp}, {mono}}},")

L = ["/* SPDX-License-Identifier: GPL-3.0-only */",
     "/* FM-106's 128 factory Juno-106 programs (PatttF/fm-106 fm106_presets.h, GPL-3.0), converted by",
     " * tools/gen_juno_bank.py: do not edit. JUNO_PRESETS the part preset_t holds, JUNO_EXT the rest (eng_juno.c",
     " * juno_preset) */",
     "typedef struct { uint8_t kbd, pol, gate, range, lrate, lfade, lpit, lflt, lshp, mono; } juno_ext_t;",
     "",
     "static const preset_t JUNO_PRESETS[] = {"] + P + ["};", "#define JUNO_N 128u", "",
     "static const juno_ext_t JUNO_EXT[JUNO_N] = {"] + X + ["};", ""]
open(out, "w").write("\n".join(L))
print(out, len(P))
