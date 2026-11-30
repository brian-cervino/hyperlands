#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK (Off World): the prototype's analog voice (v5_template.html avVoice / class AVoice) as tables for
firmware/src/sy_voice.c: each sound's settings worked out the way avVoice builds its processor options (P), with
the coefficients worked out here as the page does (levels, the unison's pans), and the shared tables (the ladder's cutoff
gain over pitch, 2^x; the reverb uses them too). The C voice runs in float on the FM-1's FPU (Nov 30).

Phase 5 first step (Nov 29): two sounds, the heaviest of the bank, for the CPU test on the FM-1: SUPERSAW PAD
(7-voice saw stack) and ANTHEM SAW (7-voice stack, tempo gate). The rest of the bank follows from the prototype's
own data (a dump of PATCHES), batch by batch.

  tools/gen_sy_tables.py OUT.h
"""
import json
import math
import sys
from pathlib import Path

SR = 44100
SR2 = SR * 2
CT = 8                                   # control rate: every 8 samples (sy_voice.c SY_CT)
AVW = {"saw": 0, "pulse": 1, "tri": 2, "sine": 3}

# the prototype's sound bank (its PATCHES as the page builds them: defaults, level trims), exported from the page:
# tools/sy_bank.json. The analog voice's sounds (av) built here, in this order (the engine's presets)
BANK = json.load(open(Path(__file__).resolve().parent / "sy_bank.json"))
# every analog-voice sound of the bank (Nov 30): SUPERSAW PAD and ANTHEM SAW first (the first install's, so a saved
# SND 0 / 1 stays the same sound), then the bank's order
FIRST = ["SUPERSAW PAD", "ANTHEM SAW"]
SOUNDS = [next(p for p in BANK if p["name"] == n) for n in FIRST] + \
         [p for p in BANK if p.get("av") and p["name"] not in FIRST]
# the prototype's categories as Felucca's PRESETS letters (category.c: B L P U K D F O) and the pattern each suggests
# (engines.c PATTERNS: 4 LEAD, 5 PAD, 6 KEYS, 13 ARP)
CAT = {"LEAD": ("L", 4), "HARD LEAD": ("L", 4), "ANTHEM": ("L", 4), "PAD": ("P", 5), "DREAM": ("P", 5),
       "CHORD": ("K", 6), "ARP": ("U", 13)}


def q(v, bits=15):
    return int(round(v * (1 << bits)))


def patch(p):
    """avVoice's P (v5_template.html: the parts that do not depend on the note or velocity), as floats: the C voice
    (sy_voice.c, on the FPU) follows the prototype's AVoice line by line"""
    A, B = p.get("oA") or {}, p.get("oB") or {}
    U = max(1, min(7, int(p["uni"][0]) if p.get("uni") else 1))
    det = (p["uni"][1] if p.get("uni") else 0) * p.get("detM", 1)
    spread = .8 if p.get("spread") is None else p["spread"]
    gl, gr, xs = [], [], []
    for i in range(7):
        if i < U:
            x = i / (U - 1) * 2 - 1 if U > 1 else 0
            pan = x * spread
            gl.append(math.sqrt((1 - pan) / 2) * math.sqrt(2) / math.sqrt(U))
            gr.append(math.sqrt((1 + pan) / 2) * math.sqrt(2) / math.sqrt(U))
            xs.append((A.get("semi") or 0) * 100 + x * det)        # cents (the random part: the C voice's)
        else:
            gl.append(0.0)
            gr.append(0.0)
            xs.append(0.0)
    res = p["res"]
    pwm = p.get("pwm") or [0, 0]
    vib = p.get("vib") or [0, 0, 0]
    scoop = p.get("pdrop")
    gate = p.get("gate") or [0, 0]
    drive = p.get("drive") if p.get("drive") is not None else .6
    return dict(
        name=p["name"], uni=U, gl=gl, gr=gr, xs=xs,
        ana=p.get("ana") if p.get("ana") is not None else 3,
        aw=AVW[A.get("w", "saw")], apw=A.get("pw", .5), alvl=A.get("lvl", .7),
        bw=AVW[B.get("w", "saw")], bpw=B.get("pw", .5), blvl=B.get("lvl", 0),
        bct=(B.get("semi") or 0) * 100 + (B.get("fine") or 0),
        sync=1 if p.get("sync") else 0,
        pmenv=(p.get("pm") or {}).get("env", 0), pmb=(p.get("pm") or {}).get("b", 0),
        sub=p.get("sub") or 0, nz=p.get("nz") or 0, pwmhz=pwm[0], pwmd=pwm[1],
        cut=max(20, p["cut"]), fenv=p["fenv"] * p.get("fenvM", 1),
        key=p.get("key") if p.get("key") is not None else .5, k=4 * min(.96, max(0, (res - .7) / 12)),
        drive=drive, sc=1 / (2 * drive),
        atk=1 / max(1, p["A"] * SR), dk=1 - math.exp(-1 / (max(.002, p["D"]) * SR / 4)), sus=p["S"],
        fatk=1 / max(1, p["fA"] * SR), fdk=1 - math.exp(-1 / (max(.002, p["fD"]) * SR / 4)), fsus=p["fS"],
        relk=math.exp(-1 / (max(.005, p["R"]) * SR / 5)),
        vibhz=vib[0], vibct=vib[1], vibdel=vib[2] * SR,
        wob=p.get("wob") or 0,
        scoop=scoop[0] * 100 if scoop else 0, scoopk=math.exp(-1 / (scoop[1] * SR / 3)) if scoop else 0,
        gate_beats=gate[0], gated=gate[1], body=p.get("body") or 0, amp=.32 * p.get("gain", 1),
        glide=p.get("glide") or 0,
        spread=spread, det=det, asemi=(A.get("semi") or 0) * 100,
    )


FIELDS = ["uni", "ana", "aw", "apw", "alvl", "bw", "bpw", "blvl", "bct", "sync", "pmenv", "pmb", "sub", "nz", "pwmhz",
          "pwmd", "cut", "fenv", "key", "k", "drive", "sc", "atk", "dk", "sus", "fatk", "fdk", "fsus", "relk", "vibhz",
          "vibct", "vibdel", "wob", "scoop", "scoopk", "gate_beats", "gated", "body", "amp", "spread", "det", "asemi"]


def cf(v):
    if isinstance(v, int):
        return str(v)
    t = f"{float(v):.9g}"
    return (t if any(c in t for c in ".e") else t + ".0") + "f"


def main():
    out = Path(sys.argv[1])
    L = ["/* generated by tools/gen_sy_tables.py: the prototype's analog voice (sy_voice.c) */", "#pragma once", ""]
    # the ladder's G = g / (1 + g), g = tan(pi fc / rate), over log2(fc) in 1/32 octaves from 16 Hz (Q15): at twice
    # the sample rate (the prototype's, SY_G2) and at the sample rate (SY_G1, the cheaper option; fc to .45 of it)
    lo, hi = 4.0, math.log2(SR2 * .45)
    n = int((hi - lo) * 32) + 2
    L.append(f"#define SY_G_LO 4  /* log2(16 Hz) */\n#define SY_G_N {n}")
    for name, rate in (("SY_G2", SR2), ("SY_G1", SR)):
        g = []
        for i in range(n):
            fc = min(rate * .45, 2 ** (lo + i / 32))
            t = math.tan(math.pi * fc / rate)
            g.append(q(t / (1 + t)))
        L.append(f"static const uint16_t {name}[SY_G_N] = {{" + ",".join(map(str, g)) + "};")
    # 2^(i / 256), i = 0..256, Q30
    L.append("static const uint32_t SY_EXP2[257] = {" + ",".join(str(q(2 ** (i / 256), 30)) for i in range(257)) + "};")
    # log2(1 + i / 256), i = 0..256, Q16
    L.append("static const uint32_t SY_LOG2[257] = {" + ",".join(str(q(math.log2(1 + i / 256), 16)) for i in range(257)) + "};")
    # velocity (avVoice's caller, voice()): the level (v / 100)^1.6, Q12; the filter envelope's brightness .45 + .55 v / 127, Q15
    L.append("static const float SY_VG[128] = {" + ",".join(cf((max(1, v) / 100) ** 1.6) for v in range(128)) + "};")
    L.append("static const float SY_VB[128] = {" + ",".join(cf(.45 + .55 * max(1, v) / 127) for v in range(128)) + "};")
    P = [patch(s) for s in SOUNDS]
    L.append(f"#define SY_NSOUND {len(P)}")
    L.append("static const char *const SY_NAME[SY_NSOUND] = {" + ",".join(f'"{p["name"]}"' for p in P) + "};")
    L.append("static const sy_patch_t SY_PATCH[SY_NSOUND] = {")
    for p in P:
        f = ", ".join(f".{k} = {cf(p[k])}" for k in FIELDS)
        L.append(f"    {{{f},\n     .gl = {{{','.join(map(cf, p['gl']))}}}, .gr = {{{','.join(map(cf, p['gr']))}}},"
                 f" .xs = {{{','.join(map(cf, p['xs']))}}}}},   /* {p['name']} */")
    L.append("};")
    # the presets (the engine's PRESETS list): SND = the sound, the sends as the prototype's (FX: DIST, CHORUS, DELAY,
    # REVERB, 0..1 x 127), MONO, the suggested pattern; and their PRESETS categories
    L.append("static const preset_t SY_PRESETS[SY_NSOUND] = {")
    for i, (snd, p) in enumerate(zip(SOUNDS, P)):
        ch, dl, rv = (round(127 * min(1, max(0, snd.get(k) or 0))) for k in ("ch", "dl", "rv"))
        cat, pat = CAT.get(snd.get("cat"), ("O", 0))
        L.append(f'    {{"{p["name"]}", {{{i}, 0, 0, 0, 0, 0, 0, 0}}, {{0, 0, 0, 0}}, 0, {1 if snd.get("mono") else 0}, '
                 f'FX(0, {ch}, {dl}, {rv}), PAT({pat})}},')
    L.append("};")
    L.append('#define SY_CATS "' + "".join(CAT.get(s.get("cat"), ("O", 0))[0] for s in SOUNDS) + '"')
    out.write_text("\n".join(L) + "\n")


if __name__ == "__main__":
    main()
