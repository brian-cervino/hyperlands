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
from gen_obv_lib import PROGRAMS as OB_PROGRAMS  # noqa: E402

NOB = len(OB_PROGRAMS)                                  # (Dec 17: OBERVAVE's programs, 17 -> 21)
NMD = len(re.findall(r'^    \{"', re.search(r"MD_PRESETS\[\] = \{\n(.*?)\n\};",   # (MONO's presets, from eng_mono.c)
                                            open(os.path.join("firmware/src", "eng_mono.c")).read(), re.S).group(1), re.M))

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
    body = re.search(r"\b" + arr + r"(?:\[[^\]]*\])+ = \{\n(.*?)\n\};", text, re.S).group(1)
    return [re.sub(r",\s*(/\*.*\*/)?$", "", ln.strip()) for ln in body.split("\n")
            if ln.strip().startswith("{") or ln.strip().startswith("FGP(")]


def _nums(line):
    """the numbers of a flat C initializer '{a, b, ...}'"""
    return [int(x) for x in re.findall(r"-?\d+", line)]


RES_AT = {"P6": 5, "JU": 5, "JP": 5, "FM": 1}           # each engine's RESONANCE (EMPH) EDIT value ..
RES_CAP = {"P6": 80, "JU": 90, "JP": 100, "FM": 100}    # .. and where it stays under self-oscillation (P600: k 4 at 89)
P6_IV = (-24, -12, 0, 7, 12, 19, 24)   # where a second oscillator may sit: unison, octaves, a 5th above (never under the
                                        # lead: the ear takes the lower note for the root)
P6_HARM = (0, 12, 19, 24, 28, 31, 36, 40, 43, 48)   # the harmonics' intervals (2nd .. 16th, the in-tune ones)
P6_X = "{{%d, %d, %d, %d}, {%d, %d}, %d, %d, {%d, %d, %d}, %d, {%d, %d}, {%d, %d, %d}, %d, %d, %d, %d, %d, %d}"


def p6_in_key(ev, x):
    """a Prophet-600 program on the key (Dec 6, the user: "out of tune from their key"; measured: 26 of the library off).
    Guru-600's semitones come from the original's continuous FREQUENCY knobs, and many factory programs sit a tone or a
    third off (YAZ BASS: OSC A 10 semitones down, a whole tone sharp in the key). The oscillator that sets the pitch (A;
    B when A is synced to it, or when the MIX favours B) goes to the nearest octave of the note, the other to the nearest
    of P6_IV from it; B's FINE to a chorus's few cents. And what moves the pitch away from the key: the LFO to the pitch
    (the original's mod wheel opened it; the FM-1 has none, and the matrix leaves part of it on), POLY-MOD's envelope to
    FRQ A unless A is synced (then it is the sync sweep, timbre), a wide unison detune. x: P600_EXT's line, flattened:
    fenv 0-3, pw 4-5, fine 6, sync 7, pm 8-10 (env, B, dest bits: 1 FRQ A, 2 FILT, 4 PW A), kbd 11, lfo 12-13,
    lfod 14-16 (PIT SHP FLT), glide 17, unison 18, lfoamp 19, vel 20, detune 21, wheel 22"""
    xn = _nums(x)
    sync, mix = xn[7], ev[6]
    a, b = ev[1] - 24, ev[3] - 24
    if sync or mix > 80:                               # B leads
        nb = round(b / 12) * 12
        na = a if sync else nb + min(P6_IV, key=lambda i: abs(nb + i - a))   # (synced A: its pitch is timbre ..
        if sync and not (xn[10] & 1 and xn[8]):        # .. while it sweeps; a still one rings as a formant: on a
            na = nb + min(P6_HARM, key=lambda i: abs(nb + i - a))   # harmonic of the note (KICK BASS: a minor 3rd off)
        b, a = nb, na
    else:
        na = round(a / 12) * 12
        b = na + min(P6_IV, key=lambda i: abs(na + i - b))
        a = na
    ev[1], ev[3] = max(0, min(63, a + 24)), max(0, min(63, b + 24))
    xn[6] = min(xn[6], 10)                             # B FINE: up to ~8 cents
    xn[14] = 0                                         # no LFO to the pitch
    if not sync:
        xn[10] &= ~1                                   # POLY-MOD to FRQ A: only as a sync sweep
    xn[21] = min(xn[21], 12)                           # unison detune: a few cents
    return ev, P6_X % tuple(xn)


def gains():
    """the measured balance (tools/level_library.py writes it): name -> dB"""
    p = os.path.join(os.path.dirname(os.path.abspath(__file__)), "library_gain.json")
    return json.load(open(p)) if os.path.exists(p) else {}


def trim():
    G = gains()
    picks = {k: [] for k in BANKS}
    index = {}
    cav = {"DR": [0] * 16, "EN": [0] * 14, "F6": [0] * 8, "MD": [0] * NMD, "OB": [0] * NOB}
    for cat, sounds in LIBRARY:
        for s in sounds:
            e, i, name = s[:3]
            if e in cav:                                   # (Caravel's: whole banks, only their levels here)
                cav[e][i] = max(-24, min(9, round(G.get(name, 0) + (s[3].get("db", 0) if len(s) > 3 else 0))))
                continue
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
                if not opt.get("free"):                        # (Dec 6, the user: "out of tune from their key")
                    ev, x = p6_in_key(ev, x)
                if opt.get("x"):                               # (Dec 17) P600_EXT values of our own, flattened (p6_in_key's
                    xn = _nums(x)                              # order: fenv 0-3 .. unison 18 .. detune 21)
                    for k, v in opt["x"].items():
                        xn[int(k)] = v
                    x = P6_X % tuple(xn)
            elif e == "JU":
                xn = _nums(x)                                  # kbd pol gate range lrate lfade lpit lflt lshp mono
                rng = {1: -1, 0: 0, 2: 1}[xn[3]] + oct_       # (RANGE 1 = 16', 0 = 8', 2 = 4')
                xn[3] = {-1: 1, 0: 0, 1: 2}[max(-1, min(1, rng))]
                if sub:
                    ev[2] = sub
                for k, v in (opt.get("x") or {}).items():      # (Dec 17: JUNO_EXT values of our own)
                    xn[int(k)] = v
                x = "{" + ", ".join(map(str, xn)) + "}"
            elif e == "FM":                                    # FMini-1: its patch (FGP: r1 r2 r3 w1 w2 w3 f2 f3 l1 l2 l3 ln s1 ..)
                g = _nums(F[i])
                for k, v in (opt.get("g") or {}).items():      # (a patch byte of our own: FG_* order)
                    g[int(k)] = v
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
                if cat != "HARSH" and not opt.get("free"):   # (Dec 6) OSC2 FINE: a chorus's few cents, not 20 flat
                    xn[2] = max(-8, min(8, xn[2]))
                if sub:                                        # OSC2: a square an octave down, both at full
                    xn[0], xn[1], xn[2], xn[9] = 0, -12, 0, 0
                    ev[3] = 64
                for k, v in (opt.get("x") or {}).items():      # (Dec 17: JP_EXT values of our own)
                    xn[int(k)] = v
                x = "{" + ", ".join(map(str, xn)) + "}"
            if cat != "HARSH" and not opt.get("free"):       # (Dec 6) the filter not singing a pitch of its own: off
                ev[RES_AT[e]] = min(ev[RES_AT[e]], RES_CAP[e])   # the key (PSYCHO CHOIR, DIRTY HOLE: 124, 120)
            p = m.group(1) + ", ".join(map(str, ev)) + m.group(3)
            if opt.get("env"):                                 # ATK DEC SUS REL of our own
                p = re.sub(r'^(\{"[^"]*", \{[^}]*\}, \{)[^}]*(\})', lambda q: q.group(1) + ", ".join(map(str, opt["env"])) +
                           q.group(2), p)
            d, c, dl, r = SENDS[cat]
            m = re.search(r"FX\((\d+), (\d+), (\d+), (\d+)\)|\{(\d+), (\d+), (\d+), (\d+)\}, (\d+)\}$", p)
            if opt.get("fx"):                                  # DIST CHORUS DELAY REVERB of our own
                d, c, dl, r = opt["fx"]
            if m and m.group(1) is not None:
                if not opt.get("fx"):
                    d = max(d, int(m.group(1)))                # (a sound's own drive: FMini-1's FUZZ BASS sends 127)
                    c = max(c, int(m.group(2)))
                    dl = max(dl, int(m.group(3)))
                p = p[:m.start()] + f"FX({d}, {c}, {dl}, {r})" + p[m.end():]
            elif m:
                if not opt.get("fx"):
                    d = max(d, int(m.group(5)) - 1)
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
    open(os.path.join(SRC, "lib_gains.h"), "w").write("\n".join([
        "/* SPDX-License-Identifier: GPL-3.0-only */",
        "/* the library's levels, dB (P_SGAIN), by factory place, for the banks kept whole (FM6's eight; Caravel's DRONE and ENSEMB when built): tools/trim_banks.py */",
        "static const int8_t DRONE_LIBGAIN[16] = {" + ", ".join(map(str, cav["DR"])) + "};",
        "static const int8_t ENS_LIBGAIN[14] = {" + ", ".join(map(str, cav["EN"])) + "};",
        "static const int8_t FM6_LIBGAIN[8] = {" + ", ".join(map(str, cav["F6"])) + "};   /* (FM6's eight: OW_PATCHES) */",
        f"static const int8_t MD_LIBGAIN[{NMD}] = {{" + ", ".join(map(str, cav["MD"])) + "};   /* (MONO's: eng_mono.c MD_PRESETS) */",
        f"static const int8_t OBV_LIBGAIN[{NOB}] = {{" + ", ".join(map(str, cav["OB"])) + "};   /* (OBERVAVE's: obv_lib.h, tools/gen_obv_lib.py) */",
        ""]))
    return index


X_TYPE = {"P6": "p600_ext_t", "JU": "juno_ext_t", "JP": "jp_ext_t", "FM": "fmini_x_t"}

if __name__ == "__main__":
    trim()
