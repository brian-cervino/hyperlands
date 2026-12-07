#!/usr/bin/env python3
"""FM-1 SK (Dec 3): the library's banks. From the full factory banks of PROPHET (firmware/src/p600_bank.h), JUNO
(juno_bank.h) and SUPERSAW (jp_bank.h), keep only the programs tools/library.py names, in its order, under its
names, with the category's sends (the originals are dry: our sound gets its space from the track's effects, Sound
Brief). Writes firmware/src/p600_lib.h, juno_lib.h, jp_lib.h (the engines include these) and returns, for
gen_sy_tables.py, each pick's index in its trimmed bank.

usage: trim_banks.py   (from the repository's root)
"""
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from library import LIBRARY  # noqa: E402

SRC = "firmware/src"
# the category's sends: DIST, CHORUS, DELAY, REVERB (0..127)
SENDS = {
    "DRIVE": (0, 0, 0, 8), "DIRTY": (20, 0, 0, 10), "MELODIC": (0, 40, 10, 15), "SUB": (0, 0, 0, 0),
    "LEAD": (0, 20, 25, 25), "ANTHEM": (0, 30, 30, 40), "HARD LEAD": (15, 0, 20, 20), "PAD": (0, 40, 15, 45),
    "STABS": (0, 20, 25, 25), "PLUCKS": (0, 15, 35, 30), "CHOIR": (0, 30, 10, 50), "DREAM": (0, 50, 15, 45),
    "HARSH": (25, 0, 15, 25), "DRONE": (0, 20, 20, 60),
}
BANKS = {  # engine: (full bank file, presets array, ext array, count define, out file, out prefix)
    "P6": ("p600_bank.h", "P600_PRESETS", "P600_EXT", "P600_NFIX", "p600_lib.h", "P600"),
    "JU": ("juno_bank.h", "JUNO_PRESETS", "JUNO_EXT", "JUNO_N", "juno_lib.h", "JUNO"),
    "JP": ("jp_bank.h", "JP_PRESETS", "JP_EXT", "JP_N", "jp_lib.h", "JP"),
    "FM": ("fmini_bank.h", "FMINI_PRESETS", "FMINI_X", "FMINI_NFACTORY", "fmini_lib.h", "FMINI"),   # (Dec 6) FMini-1
}


def entries(text, arr):
    """the one-line entries of a C array (each '    {...},')"""
    body = re.search(r"\b" + arr + r"\[[^\]]*\] = \{\n(.*?)\n\};", text, re.S).group(1)
    return [re.sub(r",\s*(/\*.*\*/)?$", "", ln.strip()) for ln in body.split("\n")
            if ln.strip().startswith("{") or ln.strip().startswith("FGP(")]


def _nums(line):
    """the numbers of a flat C initializer '{a, b, ...}'"""
    return [int(x) for x in re.findall(r"-?\d+", line)]


def gains():
    """the measured balance (tools/level_library.py writes it): name -> dB"""
    p = os.path.join(os.path.dirname(os.path.abspath(__file__)), "library_gain.json")
    return json.load(open(p)) if os.path.exists(p) else {}


def trim():
    G = gains()
    picks = {k: [] for k in BANKS}
    index = {}
    for cat, sounds in LIBRARY:
        for s in sounds:
            e, i, name = s[:3]
            opt = s[3] if len(s) > 3 else {}
            index[(e, i, name)] = len(picks[e])
            picks[e].append((i, name, cat, opt))
    for e, (src, parr, xarr, ndef, out, pre) in BANKS.items():
        text = open(os.path.join(SRC, src)).read()
        P, X = entries(text, parr), entries(text, xarr)
        head = text.split("static const preset_t")[0] if e != "FM" else text.split("static const uint8_t FMINI_FACTORY")[0]
        L = [head.rstrip().replace("do not edit", "do not edit; trimmed to the library by tools/trim_banks.py"), ""]
        L.append(f"static const preset_t {parr}[] = {{")
        xs, subs, gs, fg = [], [], [], []
        F = entries(text, "FMINI_FACTORY") if e == "FM" else None
        for i, name, cat, opt in picks[e]:
            p = re.sub(r'^\{"[^"]*"', '{"' + name + '"', P[i])
            m = re.match(r'(\{"[^"]*", \{)([^}]*)(\}.*)$', p)
            ev = _nums(m.group(2))
            for k, v in (opt.get("e") or {}).items():
                ev[int(k)] = v
            oct_ = opt.get("oct", 0)
            sub = opt.get("sub", 0)
            x = X[i]
            if e == "P6":
                ev[1] = max(0, min(63, ev[1] + 12 * oct_))   # A FRQ, B FRQ (24 = the note)
                ev[3] = max(0, min(63, ev[3] + 12 * oct_))
            elif e == "JU":
                xn = _nums(x)                                  # kbd pol gate range lrate lfade lpit lflt lshp mono
                rng = {1: -1, 0: 0, 2: 1}[xn[3]] + oct_       # (RANGE 1 = 16', 0 = 8', 2 = 4')
                xn[3] = {-1: 1, 0: 0, 1: 2}[max(-1, min(1, rng))]
                if sub:
                    ev[2] = sub
                x = "{" + ", ".join(map(str, xn)) + "}"
            elif e == "FM":                                    # FMini-1: its patch (FGP: r1 r2 r3 w1 w2 w3 f2 f3 l1 l2 l3 ln s1 ..)
                g = _nums(F[i])
                if oct_:
                    for k in range(3):
                        g[k] = max(0, min(5, g[k] + oct_))
                if sub:                                        # OSC 3: a square an octave under OSC 1, at the sub's level
                    g[2], g[5], g[10] = max(0, g[0] - 1), 3, sub
                    g[12] |= 4                                 # (FS_O3 on)
                fg.append("FGP(" + ", ".join(map(str, g)) + ")")
                ev[7] = len(fg) - 1                            # (E7: the program, its place in this bank)
            elif e == "JP":
                xn = _nums(x)                                  # o2 semi fine key fa fd fs fr lvl o2c1 gain shift bass treble
                xn[11] = max(-2, min(2, xn[11] + oct_))
                if sub:                                        # OSC2: a square an octave down, both at full
                    xn[0], xn[1], xn[2], xn[9] = 0, -12, 0, 0
                    ev[3] = 64
                x = "{" + ", ".join(map(str, xn)) + "}"
            p = m.group(1) + ", ".join(map(str, ev)) + m.group(3)
            d, c, dl, r = SENDS[cat]
            m = re.search(r"FX\((\d+), (\d+), (\d+), (\d+)\)|\{(\d+), (\d+), (\d+), (\d+)\}, (\d+)\}$", p)
            if m and m.group(1) is not None:
                c = max(c, int(m.group(2)))
                dl = max(dl, int(m.group(3)))
                p = p[:m.start()] + f"FX({d}, {c}, {dl}, {r})" + p[m.end():]
            elif m:
                c = max(c, int(m.group(6)) - 1)
                dl = max(dl, int(m.group(7)) - 1)
                p = p[:m.start()] + f"{{{d + 1}, {c + 1}, {dl + 1}, {r + 1}}}, {m.group(9)}}}" + p[m.end():]
            L.append(f"    {p},   /* {cat}: factory {i} */")
            xs.append(x)
            subs.append(sub)
            gs.append(max(-24, min(9, round(G.get(name, 0) + opt.get("db", 0)))))
        L += ["};", f"#define {pre}_NLIB {len(picks[e])}u", ""]
        if e == "FM":                                      # (the patches, after the presets: the engine reads both)
            L += [f"static const uint8_t FMINI_FACTORY[FMINI_NLIB][FG_SIZE] = {{"] + [f"    {x}," for x in fg] + ["};", ""]
        L += [f"static const {X_TYPE[e]} {xarr}[] = {{"]
        L += [f"    {x}," for x in xs]
        L += ["};", f"/* each program's level in the library's balance, dB (P_SGAIN: tools/level_library.py) */",
              f"static const int8_t {pre}_LIBGAIN[{pre}_NLIB] = {{{', '.join(map(str, gs))}}};"]
        if e == "P6":
            L += ["/* each program's sub-oscillator, 0..127 (EXTRAS 2 SUB: the library's basses) */",
                  f"static const uint8_t P600_LIBSUB[P600_NLIB] = {{{', '.join(map(str, subs))}}};"]
        L += [""]
        open(os.path.join(SRC, out), "w").write("\n".join(L))
        print(out, len(picks[e]))
    return index


X_TYPE = {"P6": "p600_ext_t", "JU": "juno_ext_t", "JP": "jp_ext_t", "FM": "fmini_x_t"}

if __name__ == "__main__":
    trim()
