#!/usr/bin/env python3
"""FM-1 SK (Dec 3): the library's banks. From the full factory banks of PROPHET (firmware/src/p600_bank.h), JUNO
(juno_bank.h) and SUPERSAW (jp_bank.h), keep only the programs tools/library.py names, in its order, under its
names, with the category's sends (the originals are dry: our sound gets its space from the track's effects, Sound
Brief). Writes firmware/src/p600_lib.h, juno_lib.h, jp_lib.h (the engines include these) and returns, for
gen_sy_tables.py, each pick's index in its trimmed bank.

usage: trim_banks.py   (from the repository's root)
"""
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
}


def entries(text, arr):
    """the one-line entries of a C array (each '    {...},')"""
    body = re.search(r"\b" + arr + r"\[[^\]]*\] = \{\n(.*?)\n\};", text, re.S).group(1)
    return [ln.strip().rstrip(",") for ln in body.split("\n") if ln.strip().startswith("{")]


def trim():
    picks = {k: [] for k in BANKS}
    index = {}
    for cat, sounds in LIBRARY:
        for s in sounds:
            if isinstance(s, tuple):
                e, i, name = s
                index[(e, i, name)] = len(picks[e])
                picks[e].append((i, name, cat))
    for e, (src, parr, xarr, ndef, out, pre) in BANKS.items():
        text = open(os.path.join(SRC, src)).read()
        P, X = entries(text, parr), entries(text, xarr)
        head = text.split("static const preset_t")[0]
        L = [head.rstrip().replace("do not edit", "do not edit; trimmed to the library by tools/trim_banks.py"), ""]
        L.append(f"static const preset_t {parr}[] = {{")
        for i, name, cat in picks[e]:
            p = re.sub(r'^\{"[^"]*"', '{"' + name + '"', P[i])
            d, c, dl, r = SENDS[cat]
            m = re.search(r"FX\((\d+), (\d+), (\d+), (\d+)\)|\{(\d+), (\d+), (\d+), (\d+)\}, (\d+)\}$", p)
            if m and m.group(1) is not None:
                c = max(c, int(m.group(2)))
                p = p[:m.start()] + f"FX({d}, {c}, {dl}, {r})" + p[m.end():]
            elif m:
                c = max(c, int(m.group(6)) - 1)
                p = p[:m.start()] + f"{{{d + 1}, {c + 1}, {dl + 1}, {r + 1}}}, {m.group(9)}}}" + p[m.end():]
            L.append(f"    {p},   /* {cat}: factory {i} */")
        L += ["};", f"#define {pre}_NLIB {len(picks[e])}u", "", f"static const {X_TYPE[e]} {xarr}[] = {{"]
        L += [f"    {X[i]}," for i, _, _ in picks[e]]
        L += ["};", ""]
        open(os.path.join(SRC, out), "w").write("\n".join(L))
        print(out, len(picks[e]))
    return index


X_TYPE = {"P6": "p600_ext_t", "JU": "juno_ext_t", "JP": "jp_ext_t"}

if __name__ == "__main__":
    trim()
