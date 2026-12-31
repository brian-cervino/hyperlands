#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
"""FM6 factory patches (src/eng_fm6.c) -> a C header of packed 128-byte voices.

  tools/gen_fm6_patches.py OUT.h

Felucca's own patches, made for it (no factory ROM data of any instrument): written here as readable
operator settings, packed in the generic 128-byte 6-operator voice layout (the 32-voice bank's record).
Operators are listed as OP1..OP6; the packed record starts with OP6, as the format does.
"""
import sys
from pathlib import Path


def op(r=(99, 99, 99, 99), l=(99, 99, 99, 0), ol=0, fc=1, ff=0, det=7, mode=0, kvs=0, ams=0, rs=0,
       bp=39, ld=0, rd=0, lc=0, rc=0):
    return dict(r=r, l=l, ol=ol, fc=fc, ff=ff, det=det, mode=mode, kvs=kvs, ams=ams, rs=rs, bp=bp, ld=ld, rd=rd,
                lc=lc, rc=rc)


def voice(name, alg, ops, fb=0, oks=1, pr=(99, 99, 99, 99), pl=(50, 50, 50, 50), lfs=35, lfd=0, lpmd=0, lamd=0,
          lks=1, lfw=0, lpms=3, trnsp=24):
    """the 155-byte single-voice layout (OP6 first); alg 1..32"""
    assert len(ops) == 6 and 1 <= alg <= 32 and len(name) <= 10
    v = []
    for o in reversed(ops):                        # OP6 .. OP1
        v += list(o["r"]) + list(o["l"]) + [o["bp"], o["ld"], o["rd"], o["lc"], o["rc"], o["rs"], o["ams"],
                                            o["kvs"], o["ol"], o["mode"], o["fc"], o["ff"], o["det"]]
    v += list(pr) + list(pl) + [alg - 1, fb, oks, lfs, lfd, lpmd, lamd, lks, lfw, lpms, trnsp]
    v += [ord(c) for c in name.ljust(10)]
    assert len(v) == 155
    return v


def pack(v):
    """155 -> the 128-byte record (the C side: eng_fm6.c fm6_pack)"""
    b = []
    for k in range(6):
        o = v[k * 21:k * 21 + 21]
        b += o[0:11]
        b += [(o[11] & 3) | (o[12] & 3) << 2, (o[13] & 7) | (o[20] & 15) << 3, (o[14] & 3) | (o[15] & 7) << 2,
              o[16], (o[17] & 1) | (o[18] & 31) << 1, o[19]]
    b += v[126:135]
    b += [(v[135] & 7) | (v[136] & 1) << 3]
    b += v[137:141]
    b += [(v[141] & 1) | (v[142] & 7) << 1 | (v[143] & 7) << 4, v[144]]
    b += v[145:155]
    assert len(b) == 128 and all(0 <= x < 128 for x in b)
    return b


INIT = voice("INIT VOICE", 1, [op(ol=99)] + [op() for _ in range(5)], lpms=3)

# OP1..OP6. Algorithm 5 = three pairs (1<-2, 3<-4, 5<-6 with the feedback), 32 = six carriers.
PATCHES = [
    ("TINE EP", voice("TINE EP", 5, [
        op(r=(96, 25, 25, 67), l=(99, 75, 0, 0), ol=98, kvs=2, rs=3),
        op(r=(95, 50, 35, 78), l=(99, 75, 0, 0), ol=58, kvs=7, rs=3),
        op(r=(95, 20, 20, 50), l=(99, 95, 0, 0), ol=90, kvs=2, det=8, rs=2),
        op(r=(97, 62, 40, 60), l=(99, 60, 0, 0), ol=68, fc=14, kvs=6, rs=3),
        op(r=(95, 30, 20, 60), l=(99, 90, 0, 0), ol=78, det=6, kvs=1),
        op(r=(95, 40, 30, 60), l=(99, 80, 0, 0), ol=52, kvs=3)],
        fb=3, lfs=34, lfd=33, lfw=4, lpms=2)),
    ("BELL", voice("GLASS BELL", 5, [
        op(r=(99, 40, 25, 35), l=(99, 80, 0, 0), ol=96, kvs=1),
        op(r=(99, 35, 25, 35), l=(99, 70, 0, 0), ol=78, fc=3, ff=50, kvs=3),
        op(r=(99, 45, 30, 40), l=(99, 70, 0, 0), ol=84, fc=2, ff=38, det=9, kvs=1),
        op(r=(99, 50, 30, 40), l=(99, 60, 0, 0), ol=70, fc=5, kvs=3),
        op(r=(99, 60, 40, 45), l=(99, 50, 0, 0), ol=78, fc=5, ff=40, det=5),
        op(r=(99, 60, 40, 45), l=(99, 50, 0, 0), ol=60)],
        fb=0, lpms=0)),
    ("FM BASS", voice("ROUND BASS", 5, [
        op(r=(99, 40, 30, 75), l=(99, 85, 70, 0), ol=99, kvs=2),
        op(r=(99, 60, 40, 75), l=(99, 72, 55, 0), ol=80, kvs=5),
        op(r=(99, 55, 40, 75), l=(99, 70, 50, 0), ol=80, det=8, kvs=1),
        op(r=(99, 72, 50, 75), l=(99, 65, 40, 0), ol=78, fc=2, kvs=6),
        op(ol=0),
        op(ol=0)],
        fb=0, lpms=0)),
    ("BRASS", voice("BRASS SECT", 5, [
        op(r=(65, 50, 40, 60), l=(99, 92, 90, 0), ol=98, kvs=1),
        op(r=(55, 50, 40, 60), l=(99, 88, 85, 0), ol=80, kvs=3),
        op(r=(62, 50, 40, 60), l=(99, 92, 90, 0), ol=92, det=9, kvs=1),
        op(r=(50, 50, 40, 60), l=(99, 88, 85, 0), ol=78, kvs=3),
        op(r=(62, 50, 40, 60), l=(99, 92, 90, 0), ol=88, det=5, kvs=1),
        op(r=(52, 50, 40, 60), l=(99, 85, 82, 0), ol=72, kvs=2)],
        fb=5, pr=(80, 60, 99, 60), pl=(46, 50, 50, 50), lfs=33, lfd=50, lpmd=6, lfw=4, lpms=3)),
    ("PAD", voice("SOFT PAD", 5, [
        op(r=(40, 30, 40, 40), l=(99, 95, 90, 0), ol=92, det=5),
        op(r=(35, 30, 40, 40), l=(85, 90, 80, 0), ol=60, kvs=1),
        op(r=(40, 30, 40, 40), l=(99, 95, 90, 0), ol=92, det=10),
        op(r=(30, 25, 40, 40), l=(80, 90, 85, 0), ol=55, fc=2, kvs=1),
        op(r=(38, 30, 40, 40), l=(99, 95, 90, 0), ol=80, fc=2),
        op(r=(35, 30, 40, 40), l=(85, 90, 85, 0), ol=50)],
        fb=2, lfs=30, lfd=60, lpmd=4, lfw=4, lpms=2)),
    ("MARIMBA", voice("WOOD BARS", 5, [
        op(r=(99, 52, 40, 55), l=(99, 0, 0, 0), ol=99, kvs=2, rs=2),
        op(r=(99, 75, 50, 60), l=(99, 0, 0, 0), ol=70, fc=4, kvs=5, rs=3),
        op(r=(99, 70, 50, 60), l=(99, 0, 0, 0), ol=72, fc=4, kvs=3, rs=3),
        op(r=(99, 80, 50, 60), l=(99, 0, 0, 0), ol=45, kvs=3, rs=3),
        op(ol=0),
        op(ol=0)],
        fb=0, lpms=0)),
    ("ORGAN", voice("DRAWBARS", 32, [
        op(r=(99, 99, 99, 85), l=(99, 99, 99, 0), ol=90),
        op(r=(99, 99, 99, 85), l=(99, 99, 99, 0), ol=84, fc=0),
        op(r=(99, 99, 99, 85), l=(99, 99, 99, 0), ol=86, fc=2),
        op(r=(99, 99, 99, 85), l=(99, 99, 99, 0), ol=76, fc=3),
        op(r=(99, 99, 99, 85), l=(99, 99, 99, 0), ol=78, fc=4),
        op(r=(99, 99, 99, 85), l=(99, 99, 99, 0), ol=72, fc=1, ff=50)],
        fb=0, lfs=60, lpmd=3, lfw=4, lpms=3)),
    ("PLUCK", voice("NYLON PICK", 5, [
        op(r=(99, 45, 30, 60), l=(99, 60, 0, 0), ol=98, kvs=2, rs=2),
        op(r=(99, 70, 40, 60), l=(99, 40, 0, 0), ol=76, fc=3, kvs=4, rs=2),
        op(r=(99, 60, 40, 60), l=(99, 30, 0, 0), ol=74, fc=2, det=8, kvs=2, rs=2),
        op(r=(99, 75, 40, 60), l=(99, 30, 0, 0), ol=68, kvs=3, rs=2),
        op(ol=0),
        op(ol=0)],
        fb=0, lpms=0)),
]


# FM-1 SK (Dec 6): Off World's own FM6 patches (FM1SK_UI builds: FM6_OW_FACTORY), the six FM sounds of v1's SYNTH 2 the
# user liked (STAR LEAD, FM SCREAM, SMOKE EP, COLD EP, MUSIC BOX, FROST PAD) rebuilt from their recipes (tools/sy_bank.json:
# "fm" = [carrier ratio, modulator ratio, modulation index, its decay s] a pair; A D S R), and Felucca's TINE EP and BELL.
# Algorithm 5: three pairs (OP1 <- OP2, OP3 <- OP4, OP5 <- OP6). An index i as a modulator's output level ~ 99 + 8 log2(i / 13);
# a time t s as an EG rate ~ 99 - 10 log2(t / 0.03) (rough DX laws; tuned against v1's renders).
import math


def _ol(i):
    return 0 if i <= 0 else max(0, min(99, round(99 + 8 * math.log2(i / 13.0))))


def _rate(t):
    return max(1, min(99, round(99 - 10 * math.log2(max(t, 0.03) / 0.03))))


def _lvl(s):
    return 0 if s <= 0 else max(0, min(99, round(99 + 20 * math.log10(s) / 0.75)))


def _pair(cr, mr, idx, dec, A, D, S, R, cl=96, det=7, mdrop=None):
    """a carrier (ratio cr: 0.5 as 0) and its modulator (ratio mr, index idx decaying over dec s, 30 levels; Dec 17:
    mdrop, to 99 - mdrop: a small one keeps the brightness held)"""
    hold = max(0, _ol(idx) - 30) if mdrop is None else max(0, 99 - mdrop)
    fc = lambda r: (0, 0) if r == 0.5 else (int(r), round((r - int(r)) * 100))
    cfc, cff = fc(cr)
    mfc, mff = fc(mr)
    car = op(r=(_rate(A), _rate(D), 99, _rate(R)), l=(99, _lvl(S), _lvl(S), 0), ol=cl, fc=cfc, ff=cff, det=det, kvs=2)
    mod = op(r=(_rate(min(A, 0.01)), _rate(dec), 99, _rate(R)), l=(99, hold, hold, 0),
             ol=_ol(idx), fc=mfc, ff=mff, kvs=3)
    return [car, mod]


OFF = [op(ol=0), op(ol=0)]


def ow_voice(name, pairs, lfo=None, fb=0):
    ops = []
    for p in pairs:
        ops += p
    while len(ops) < 6:
        ops += OFF
    kw = {}
    if lfo:                                       # (rate, pitch mod depth, amp mod depth)
        kw = dict(lfs=lfo[0], lpmd=lfo[1], lamd=lfo[2], lfw=4)
    return voice(name, 5, ops[:6], fb=fb, **kw)


OW_PATCHES = [
    ("STAR LEAD", ow_voice("STAR LEAD", [_pair(1, 1, 7, 1.6, .02, 1.5, .9, .7, det=4, mdrop=12),
                                         _pair(1, 1, 6, 1.6, .02, 1.5, .9, .7, cl=92, det=11, mdrop=12),
                                         _pair(0.5, 1, 4, 1.6, .02, 1.5, .9, .7, cl=86, mdrop=12)], lfo=(40, 9, 0), fb=5)),
    ("FM SCREAM", ow_voice("FM SCREAM", [_pair(1, 1, 24, 3, .004, .8, .9, .25, mdrop=4),
                                         _pair(1, 3.01, 7, 1.5, .004, .8, .9, .25, cl=90, det=9, mdrop=8),
                                         _pair(2, 1, 10, 2, .004, .8, .9, .25, cl=84, det=5, mdrop=6)], fb=7)),
    ("SMOKE EP", ow_voice("SMOKE EP", [_pair(1, 1, 1.3, 1.2, .002, 2.6, .25, .7),
                                       _pair(1, 7, .25, .08, .002, 2.6, .25, .7, cl=88, det=9)], lfo=(42, 0, 18))),
    ("COLD EP", ow_voice("COLD EP", [_pair(1, 1, .7, 1.0, .002, 2.0, .15, .9),
                                     _pair(2, 5, 1.2, .25, .002, 1.4, 0, .9, cl=82, det=10),
                                     _pair(4, 1, .3, .4, .002, .8, 0, .9, cl=70, det=4)])),
    ("MUSIC BOX", ow_voice("MUSIC BOX", [_pair(2, 7, .8, 1, .001, 2.5, 0, 1.3),
                                         _pair(4, 1, .3, .8, .001, 2.5, 0, 1.3, cl=84)])),
    ("FROST PAD", ow_voice("FROST PAD", [_pair(1, 2, .8, 4, 1.2, 3, .8, 2.4),
                                         _pair(2, 7, .15, 3, 1.2, 3, .8, 2.4, cl=86, det=9)])),
    PATCHES[0],                                   # TINE EP
    PATCHES[1],                                   # BELL
]


def ow_patches():
    """the patches of the UI builds: the style's own (FM6_PATCHES in its library.py), else Hyperlands' eight"""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import style
    own = getattr(style.load("library"), "FM6_PATCHES", None)
    return [(n, ow_voice(n[:10], *a, **k)) for n, a, k in own] if own else OW_PATCHES


def c_rows(b):
    return ",\n".join("     " + ", ".join(f"{x:3d}" for x in b[i:i + 16]) for i in range(0, len(b), 16))


def main(path):
    L = ["/* generated by tools/gen_fm6_patches.py: FM6's own factory patches, packed (128 bytes) */",
         "#pragma once", "#include <stdint.h>", f"#define FM6_NFACTORY {len(PATCHES)}",
         "static const uint8_t FM6_INIT[128] = {", c_rows(pack(INIT)), "};",
         f"static const uint8_t FM6_FACTORY[{len(PATCHES)}][128] = {{"]
    for name, v in PATCHES:
        L += [f"    {{/* {name} */", c_rows(pack(v)) + "},"]
    L += ["};"]
    OWP = ow_patches()
    assert OWP is not OW_PATCHES or len(OW_PATCHES) == len(PATCHES)   # (FM-1 SK: the same count, so the SLOT numbers stay)
    L += [f"#define FM6_OW_NFACTORY {len(OWP)}", f"static const uint8_t FM6_OW_FACTORY[{len(OWP)}][128] = {{"]
    for name, v in OWP:
        L += [f"    {{/* {name} */", c_rows(pack(v)) + "},"]
    L += ["};"]
    Path(path).write_text("\n".join(L) + "\n")
    print(f"fm6 patches: {len(PATCHES)} -> {path}")


def js():
    """the same patches as the web editor's mock device holds them (web/editor.html FM6 INIT_PK, FACTORY_PK)"""
    a = lambda b: "[" + ",".join(str(x) for x in b) + "]"
    print("  const INIT_PK = " + a(pack(INIT)) + ";")
    print("  const FACTORY_PK = [")
    for name, v in PATCHES:
        print("    " + a(pack(v)) + ",   /* " + name + " */")
    print("  ];")


if __name__ == "__main__":
    js() if sys.argv[1] == "--js" else main(sys.argv[1])
