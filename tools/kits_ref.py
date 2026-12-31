#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK: the other kits' reference sound, a line-for-line port of the browser prototype's kits (its
kits.js: the drum functions and the kits made of them) at 44.1 kHz,
float64 arithmetic with the prototype's float32 storage. The firmware's kit voices are measured against what this renders.

  tools/kits_ref.py [OUTDIR]     writes OUTDIR/kit_<kit>_<lane>.f32 (raw float32) and prints each drum's checksums,
                                 compared with the prototype's (CHECK, from Chrome)
"""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sk_ref  # noqa: E402

SR, TAU, f32, biquad = sk_ref.SR, sk_ref.TAU, sk_ref.f32, sk_ref.biquad


def N(length):
    return [0.0] * math.floor(SR * length)


def rng(seed):
    s = [seed & 0xFFFFFFFF]

    def r():
        s[0] = (s[0] * 1664525 + 1013904223) & 0xFFFFFFFF
        return s[0] / 2147483648 - 1
    return r


def norm(x, peak):
    p = max(abs(v) for v in x)
    if p > 0:
        k = peak / p
        x = [f32(v * k) for v in x]
    f = min(len(x), math.floor(len(x) * .02) + 8)
    for i in range(f):
        x[len(x) - 1 - i] = f32(x[len(x) - 1 - i] * (i / f))
    return x


def kick(f=50, f0=150, k=35, dec=6, length=.6, click=.2, drive=1, swell=0):
    x, r, ph = N(length), rng(7), 0.0
    for i in range(len(x)):
        t = i / SR
        fr = f + (f0 - f) * math.exp(-t * k)
        ph += TAU * fr / SR
        v = math.sin(ph) * math.exp(-t * dec)
        if swell:
            v *= min(1, t / swell)
        if t < .004:
            v += r() * click * (1 - t / .004)
        x[i] = f32(math.tanh(v * drive) / math.tanh(drive) if drive > 1 else v)
    return x


def tone(f=200, f0=0, k=20, dec=8, length=.5, noise=0, ndec=40):
    x, r, ph = N(length), rng(11), 0.0
    f0 = f0 or f
    for i in range(len(x)):
        t = i / SR
        fr = f + (f0 - f) * math.exp(-t * k)
        ph += TAU * fr / SR
        x[i] = f32(math.sin(ph) * math.exp(-t * dec) + (r() * noise * math.exp(-t * ndec) if noise else 0))
    return x


def snare(f1=185, f2=330, tdec=20, ndec=12, nmix=.6, hp=1200, length=.35, bp=0, gate=0):
    n, r = N(length), rng(23)
    for i in range(len(n)):
        n[i] = f32(r())
    nz = biquad(n, "bp", bp, 1.2) if bp else biquad(n, "hp", hp, .7)
    x = N(length)
    for i in range(len(x)):
        t = i / SR
        ne = math.exp(-t * ndec)
        if gate:
            ne = max(ne, .55) if t < gate else (.55 * (1 - (t - gate) / .012) if t < gate + .012 else 0)
        x[i] = f32((math.sin(TAU * f1 * t) * .6 + math.sin(TAU * f2 * t) * .4) * math.exp(-t * tdec) * (1 - nmix)
                   + nz[i] * ne * nmix * 2)
    return x


METAL_FR = [205, 304, 370, 523, 540, 800]


def metal(fr=None, hp=7000, dec=50, length=.12, noise=0, bp=0, q=1):
    fr = fr or METAL_FR
    x, r = N(length), rng(31)
    for i in range(len(x)):
        t = i / SR
        v = 0
        for f in fr:
            v += 1 if math.sin(TAU * f * t * 2.7) >= 0 else -1
        x[i] = f32(v / len(fr) + (r() * noise if noise else 0))
    y = biquad(x, "bp", bp, q) if bp else biquad(biquad(x, "hp", hp, .7), "hp", hp, .7)
    return [f32(y[i] * math.exp(-(i / SR) * dec)) for i in range(len(y))]


def noise_hit(bp=8000, q=4, hp=0, dec=40, length=.15):
    x, r = N(length), rng(41)
    for i in range(len(x)):
        x[i] = f32(r())
    y = biquad(x, "hp", hp, .7) if hp else biquad(x, "bp", bp, q)
    return [f32(y[i] * math.exp(-(i / SR) * dec)) for i in range(len(y))]


def clap(bp=1100, q=2, bursts=3, gap=.011, tail=16, length=.35, gate=0):
    x, r = N(length), rng(53)
    for i in range(len(x)):
        x[i] = f32(r())
    y = biquad(x, "bp", bp, q)
    for i in range(len(y)):
        t = i / SR
        e = 0
        for b in range(bursts):
            tb = b * gap
            if t >= tb:
                e = max(e, math.exp(-(t - tb) * 170))
        t0 = bursts * gap
        if t >= t0:
            e = max(e, (.5 if t < t0 + gate else max(0, .5 * (1 - (t - t0 - gate) / .012))) if gate
                    else .6 * math.exp(-(t - t0) * tail))
        y[i] = f32(y[i] * e)
    return y


def room(x, mix=.18, lp=5000):
    taps = [[.007, .5], [.013, .38], [.021, .3], [.034, .22], [.047, .16], [.063, .1]]
    extra = math.floor(SR * .09)
    y = [0.0] * (len(x) + extra)
    for i in range(len(x)):
        y[i] = x[i]
    w = biquad(x, "lp", lp, .7)
    for d, gn in taps:
        o = math.floor(d * SR)
        for i in range(len(w)):
            y[i + o] = f32(y[i + o] + w[i] * gn * mix)
    return y


def shaker(bp=6500, att=.015, dec=25, length=.14):
    x, r = N(length), rng(83)
    for i in range(len(x)):
        x[i] = f32(r())
    y = biquad(x, "bp", bp, 1.5)
    return [f32(y[i] * min(1, (i / SR) / att) * math.exp(-(i / SR) * dec)) for i in range(len(y))]


def drive(x, amt):
    """kits.js drive (Nov 26): tanh saturation, its level kept at full scale"""
    k = math.tanh(amt)
    return [f32(math.tanh(v * amt) / k) for v in x]


def mix(a, b, gb=1):
    n = max(len(a), len(b))
    return [f32((a[i] if i < len(a) else 0) + (b[i] if i < len(b) else 0) * gb) for i in range(n)]


def brush(lp=5500, att=.004, dec=9, length=.3, tf=210, tmix=.2):
    x, r = N(length), rng(71)
    for i in range(len(x)):
        x[i] = f32(r())
    y = biquad(biquad(x, "lp", lp, .7), "hp", 400, .7)
    for i in range(len(y)):
        t = i / SR
        e = min(1, t / att) * math.exp(-t * dec)
        y[i] = f32(y[i] * e * (1 - tmix) * 1.5 + math.sin(TAU * tf * t) * math.exp(-t * 30) * tmix)
    return y


def click(hp=4000, length=.02, dec=300, noise=.3):
    x, r = N(length), rng(61)
    x[0], x[1], x[2] = 1.0, f32(-.8), f32(.5)
    for i in range(len(x)):
        x[i] = f32(x[i] + r() * noise * math.exp(-(i / SR) * dec))
    y = biquad(x, "hp", hp, .7)
    return [f32(y[i] * math.exp(-(i / SR) * dec * .6)) for i in range(len(y))]


def crackle(length=.45, density=180, lp=7000):
    x, r = N(length), rng(97)
    for i in range(len(x)):
        t = i / SR
        if (r() + 1) / 2 < density / SR * math.exp(-t * 4):
            x[i] = 1.0 if r() > 0 else -1.0
    y = biquad(x, "lp", lp, .7)
    return [f32(y[i] * math.exp(-(i / SR) * 3)) for i in range(len(y))]


def sweep(f0=2600, f1=180, k=90, dec=25, length=.08, sq=False):
    x, ph = N(length), 0.0
    for i in range(len(x)):
        t = i / SR
        f = f1 + (f0 - f1) * math.exp(-t * k)
        ph += TAU * f / SR
        s = math.sin(ph)
        x[i] = f32(((.6 if s >= 0 else -.6) if sq else s) * math.exp(-t * dec))
    return x


def stutter(x, n=3, gate=.012, gap=.018):
    y = [0.0] * math.floor(SR * (n * gap + gate))
    for k in range(n):
        o = math.floor(k * gap * SR)
        i = 0
        while i < gate * SR and i < len(x):
            if o + i < len(y):
                y[o + i] = f32(y[o + i] + x[i] * (1 - k * .18) * (1 if i < gate * SR * .9 else .3))
            i += 1
    return y


def crush(x, bits, rate):
    st, q = max(1, SR / rate), 2 ** (bits - 1)
    h, c, y = 0.0, 0.0, [0.0] * len(x)
    for i in range(len(x)):
        if c <= 0:
            h = sk_ref.js_round(max(-1, min(1, x[i])) * q) / q
            c += st
        c -= 1
        y[i] = f32(h)
    return y


def partials(lst, length, noise=0, nbp=0, nq=1, ndec=40, att=0):
    x, r = N(length), rng(101)
    for i in range(len(x)):
        t = i / SR
        v = 0
        for p in lst:
            f, a, d = p[0], p[1], p[2]
            f0 = p[3] if len(p) > 3 else 0
            k = p[4] if len(p) > 4 else 0
            fr = f + (f0 - f) * math.exp(-t * (k or 30)) if f0 else f
            v += a * math.sin(TAU * fr * t + 0) * math.exp(-t * d)
        x[i] = f32(v * (min(1, t / att) if att else 1))
    if noise:
        n = N(length)
        for i in range(len(n)):
            n[i] = f32(r())
        nb = biquad(n, "bp", nbp, nq) if nbp else n
        for i in range(len(x)):
            x[i] = f32(x[i] + nb[i] * noise * math.exp(-(i / SR) * ndec))
    return x


def cymbal(fr, dec, length, hp=5000, bps=(7500, 10000, 12500), noise=.6, ping=0):
    x, r = N(length), rng(113)
    n = N(length)
    for i in range(len(n)):
        n[i] = f32(r())
    nb = [0.0] * math.floor(length * SR)
    for b in bps:
        f = biquad(n, "bp", b, 3)
        for i in range(len(nb)):
            nb[i] = f32(nb[i] + f[i])
    for i in range(len(x)):
        t = i / SR
        v = 0
        for j in range(len(fr)):
            v += math.sin(TAU * fr[j] * t + j * 1.7) * math.exp(-t * dec * (1 + j * .12)) / len(fr)
        x[i] = f32(v * .9 + nb[i] * noise * math.exp(-t * dec) + (math.sin(TAU * ping * t) * math.exp(-t * 25) * .3 if ping else 0))
    return biquad(x, "hp", hp, .7)


def scrape(length=1.3, fr=(1870, 2930, 4410, 6120), noise=.5, bp=3200):
    x, r, w = N(length), rng(131), 0.0
    n = N(length)
    for i in range(len(n)):
        n[i] = f32(r())
    nb = biquad(biquad(n, "bp", bp, 4), "hp", 1200, .7)
    for i in range(len(x)):
        t = i / SR
        if i % 64 == 0:
            w += (r() * .5 - w) * .3
        v = 0
        for j in range(len(fr)):
            v += math.sin(TAU * fr[j] * (1 + w * .01) * t + j) / len(fr)
        e = min(1, t / .05) * math.exp(-t * 2.2) * (.55 + .45 * abs(w) * 2)
        x[i] = f32((v * .8 + nb[i] * noise) * e)
    return x


# the kits of the style being built: styles/<STYLE>/kits.py (tools/style.py)
sys.path.insert(0, str(Path(__file__).resolve().parent))
import style  # noqa: E402
_KITS = style.load("kits")
KIT_DEFS, EXTRA_DEFS, PIECES, EXTRA_KITS, CHECK = _KITS.KIT_DEFS, _KITS.EXTRA_DEFS, _KITS.PIECES, _KITS.EXTRA_KITS, _KITS.CHECK


def all_extras():
    return {k: [norm(render(r), pk) for _, _, pk, r in EXTRA_DEFS[k]] for k in EXTRA_KITS}


BLOCKS = {"kick": kick, "tone": tone, "snare": snare, "metal": metal, "noise_hit": noise_hit, "clap": clap, "shaker": shaker,
          "brush": brush, "cymbal": cymbal, "click": click, "crackle": crackle, "sweep": sweep, "partials": partials, "scrape": scrape}


def render(rec):
    """a recipe, before its kit's level (norm)"""
    if rec[0] == "room":
        return room(render(rec[1]), **rec[2])
    if rec[0] == "mix":
        return mix(render(rec[1]), render(rec[2]), rec[3])
    if rec[0] == "stutter":
        return stutter(render(rec[1]), **rec[2])
    if rec[0] == "crush":
        return crush(render(rec[1]), rec[2], rec[3])
    if rec[0] == "drive":
        return drive(render(rec[1]), rec[2])
    return BLOCKS[rec[0]](**rec[1])


KITS = {k: (lambda d=d: [norm(render(r), pk) for pk, r in d]) for k, d in KIT_DEFS.items()}


def all_kits():
    return {k: f() for k, f in KITS.items()}


def slug(name):
    return name.lower().replace(" ", "_").replace("-", "_")


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    bad = 0
    for kit, drums in all_kits().items():
        for lane, y in enumerate(drums):
            s, s2, a = sum(y), sum(v * v for v in y), sum(abs(v) for v in y)
            if kit in CHECK:
                n, cs, cs2, ca, c100 = CHECK[kit][lane]
            else:                                        # (designed here: no prototype to match)
                n, cs, cs2, ca, c100 = len(y), s, s2, a, y[100]
            ok = (len(y) == n and abs(s - cs) < 1e-4 and abs(s2 - cs2) < 1e-4 and abs(a - ca) < 1e-4
                  and y[100] == f32(c100))
            bad += not ok
            if not ok:
                print(f"{kit} {lane}: n {len(y)}/{n} sum {s:.9f}/{cs} sumsq {s2:.9f}/{cs2} sumabs {a:.9f}/{ca} "
                      f"x100 {y[100]}/{c100}: DIFFERS from the prototype")
            if out:
                out.mkdir(parents=True, exist_ok=True)
                (out / f"kit_{slug(kit)}_{lane}.f32").write_bytes(struct.pack(f"<{len(y)}f", *y))
    if out:
        for kit, drums in all_extras().items():
            for j, y in enumerate(drums):
                (out / f"kitx_{slug(kit)}_{j}.f32").write_bytes(struct.pack(f"<{len(y)}f", *y))
    print(f"kits_ref: {sum(len(v) for v in CHECK.values()) - bad} of {sum(len(v) for v in CHECK.values())} drums "
          "match the prototype")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
