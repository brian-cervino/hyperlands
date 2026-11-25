#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK: the SK-ONE kit's reference sound, a line-for-line port of the browser prototype's recipe
(fm1-sk/prototype/kits.js, skStyle) at 44.1 kHz, float64 arithmetic with the prototype's float32 storage.
The firmware's SK voices (firmware/src/sk_voice.c) are measured against what this renders.

  tools/sk_ref.py [OUTDIR]     writes OUTDIR/sk_ref_<n>.f32 (raw little-endian float32, 44.1 kHz), one per drum,
                               and prints each drum's checksums (compared with the prototype's, see CHECK)
"""
import math
import struct
import sys
from pathlib import Path

SR = 44100
TAU = math.pi * 2
NAMES = ["KICK", "SNARE", "CL HAT", "OP HAT", "CYMBAL", "LOW TOM", "HI TOM", "CLAVE"]
# the prototype's own numbers (Chrome, Nov 25 2026): samples, sum, sum of squares, sum of |x|, x[100]
CHECK = [
    (1808, 45.070525865, 48.533050818, 193.794016243, 0.4493706226348877),
    (2690, 99.397046622, 95.208292853, 352.316477563, 0.21497096121311188),
    (2469, 44.66399232, 38.273271912, 196.159840181, 0.14459079504013062),
    (8643, -0.205467411, 33.521510643, 353.873194822, 0.19037367403507233),
    (11510, 0.748915538, 22.871322861, 326.200524849, 0.06886503845453262),
    (4233, 11.457227313, 135.435909721, 479.880417284, -0.011719453148543835),
    (2910, 83.213826025, 55.364461297, 264.585908771, 0.41606053709983826),
    (3131, 1.458654499, 25.634118165, 190.787388795, 0.0800849124789238),
]


def f32(v):
    return struct.unpack("<f", struct.pack("<f", v))[0]


def N(length):
    return [0.0] * math.floor(SR * length)


def js_round(v):
    return math.floor(v + 0.5)


def biquad(x, kind, f, q):
    w = TAU * f / SR
    c, al = math.cos(w), math.sin(w) / (2 * q)
    a0, a1, a2 = 1 + al, -2 * c, 1 - al
    if kind == "lp":
        b0, b1 = (1 - c) / 2, 1 - c
        b2 = b0
    elif kind == "hp":
        b0, b1 = (1 + c) / 2, -(1 + c)
        b2 = b0
    else:
        b0, b1, b2 = al, 0.0, -al
    y = [0.0] * len(x)
    x1 = x2 = y1 = y2 = 0.0
    for i, xi in enumerate(x):
        o = (b0 * xi + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0
        x2, x1, y2, y1 = x1, xi, y1, o
        y[i] = f32(o)
    return y


def sk_style():
    seed = [1]

    def rnd():
        seed[0] = (seed[0] * 1664525 + 1013904223) & 0xFFFFFFFF
        return seed[0] / 2147483648 - 1

    def env_db(pts, end):
        def e(t):
            ms = t * 1000
            if ms >= end:
                return 0.0
            a, b = pts[0], pts[-1]
            for i in range(len(pts) - 1):
                if pts[i][0] <= ms <= pts[i + 1][0]:
                    a, b = pts[i], pts[i + 1]
                    break
            db = b[1] if ms > b[0] else a[1] + (b[1] - a[1]) * ((ms - a[0]) / max(1e-6, b[0] - a[0]))
            return math.pow(10, db / 20) * min(1, (end - ms) / 2.5)
        return e

    def pulse(fa, fb, k, duty):
        st = {"ph": 0.0}

        def o(t):
            f = fb + (fa - fb) * math.exp(-t * k)
            st["ph"] += TAU * f / SR
            ph, v, n = st["ph"], 0.0, 1
            while n * f < min(20000, SR / 2):
                a = math.sin(math.pi * n * duty) / n
                if abs(a) >= 1e-4:
                    v += a / math.sqrt(1 + (n * f / 3500) ** 2) * math.sin(n * ph)
                n += 1
            return v
        return o

    def loop_noise(hz, length):
        tab = [f32(rnd()) for _ in range(length)]
        st = {"ph": 0.0}

        def g():
            st["ph"] += hz * length / SR
            return tab[math.floor(st["ph"]) % length]
        return g, tab

    def thump(amp, f, dec):
        return lambda t: amp * math.sin(TAU * f * t) * math.exp(-t * dec)

    def render(ms, fn):
        x = N(ms / 1000)
        for i in range(len(x)):
            x[i] = f32(fn(i / SR))
        return x

    def at(arr, t):
        return arr[math.floor(t * SR)]

    def q8(x):
        pk = max(abs(v) for v in x)
        return [f32(js_round(v / pk * 127) / 127 * pk) for v in x]

    tabs = []
    e = env_db([[0, -2], [5, 0], [10, -3], [20, -8], [30, -12], [36, -15]], 40)
    o, th = pulse(125, 110.5, 150, .5), thump(.35, 31, 40)
    kick = render(41, lambda t: e(t) * (o(t) + th(t)))

    e = env_db([[0, 0], [2, -6], [5, -12], [10, -6], [20, -10], [40, -15], [55, -18]], 60)
    o, th = pulse(226, 226, 0, .5), thump(1.1, 32, 25)
    nz = biquad(biquad(render(61, lambda t: rnd()), "lp", 5800, .7), "hp", 600, .7)
    ne = env_db([[0, -6], [3, -6], [5, -9], [10, -4], [20, -9], [40, -14], [55, -18]], 60)
    snare = render(61, lambda t: e(t) * (.5 * o(t) + th(t)) + ne(t) * at(nz, t) * 1.1)

    ln, tab = loop_noise(888, 48)
    tabs.append(tab)
    nz = biquad(biquad(biquad(render(56, lambda t: ln()), "bp", 7100, 1.1), "lp", 12000, .7), "hp", 1200, .7)
    e, th = env_db([[0, 0], [5, 0], [10, 0], [20, -4], [40, -13], [52, -18]], 55), thump(1.7, 50, 45)
    chat = render(56, lambda t: e(t) * (at(nz, t) * 2.6 + th(t)))

    def hat_n(ms, pts, hp, lp):
        ln, tab = loop_noise(888, 48)
        tabs.append(tab)
        nz = biquad(biquad(render(ms + 1, lambda t: ln()), "hp", hp, .6), "lp", lp, .7)
        e = env_db(pts, ms)
        return render(ms + 1, lambda t: e(t) * at(nz, t))

    ohat = hat_n(195, [[0, 0], [5, -1], [10, -3], [20, -5], [40, -7], [80, -10], [120, -13], [160, -17], [190, -20]],
                 2300, 14000)
    cym = hat_n(260, [[0, 0], [5, -1], [10, -2], [20, -4], [40, -9], [80, -11], [120, -13], [160, -16], [240, -21],
                      [255, -23]], 1100, 11000)

    e, o = env_db([[0, 0], [5, 0], [10, -1], [20, -1.5], [40, -7.5], [80, -15.5], [92, -18]], 95), pulse(223, 223, 0, .5)
    ltom = render(96, lambda t: e(t) * o(t))
    e = env_db([[0, 0], [2, -5], [5, -9], [10, -8], [20, -12], [40, -16], [60, -19]], 65)
    o, th = pulse(990, 890, 250, .25), thump(1.2, 32, 35)
    htom = render(66, lambda t: e(t) * (o(t) + th(t)))
    e, o = env_db([[0, 0], [5, -6], [10, -9], [20, -12], [40, -16], [65, -19]], 70), pulse(1782, 1782, 0, .5)
    clave = render(71, lambda t: e(t) * o(t))

    out_lp = [15000, 19000, 19000, 19000, 19000, 15000, 15000, 15000]
    peak = [.89, .86, .56, .42, .41, .96, .84, .56]
    raw = [kick, snare, chat, ohat, cym, ltom, htom, clave]
    res, info = [], []
    for i, x in enumerate(raw):
        y = biquad(q8(x), "lp", min(out_lp[i], SR * .45), .6)
        pk = max(abs(v) for v in y)
        res.append([f32(v / pk * peak[i]) for v in y])
        info.append({"rawpk": max(abs(v) for v in x), "lpk": pk})
    return res, raw, info, tabs


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    res, raw, info, tabs = sk_style()
    bad = 0
    for i, y in enumerate(res):
        s, s2, a = sum(y), sum(v * v for v in y), sum(abs(v) for v in y)
        n, cs, cs2, ca, c100 = CHECK[i]
        ok = len(y) == n and abs(s - cs) < 1e-5 and abs(s2 - cs2) < 1e-5 and abs(a - ca) < 1e-5 and y[100] == f32(c100)
        bad += not ok
        print(f"{NAMES[i]:8} n {len(y):5}  sum {s:.9f}  sumsq {s2:.9f}  sumabs {a:.9f}  "
              f"raw peak {info[i]['rawpk']:.6f}  {'matches the prototype' if ok else 'DIFFERS from the prototype'}")
        if out:
            out.mkdir(parents=True, exist_ok=True)
            (out / f"sk_ref_{i}.f32").write_bytes(struct.pack(f"<{len(y)}f", *y))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
