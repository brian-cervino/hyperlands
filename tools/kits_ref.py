#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK: the other kits' reference sound, a line-for-line port of the browser prototype's kits (fm1-sk/prototype/
kits.js: its drum functions and the kits made of them) at 44.1 kHz,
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


# the kits as data: per drum (its peak, its recipe); a recipe is (block, {args}), ("room", recipe, {args}) or
# ("mix", recipe, recipe, gain). The firmware's tables (tools/gen_kv_tables.py) are made from the same data.
KIT_DEFS = {
    "ANALOG 80": [
        (1, ("kick", dict(f=49, f0=120, k=30, dec=2.6, length=1.0, click=.1))),
        (.8, ("snare", dict(f1=180, f2=330, tdec=16, ndec=14, nmix=.55, hp=1500))),
        (.55, ("metal", dict(dec=55, length=.1))), (.5, ("metal", dict(dec=6, length=.5))),
        (.45, ("metal", dict(hp=5000, dec=2.2, length=1.3, noise=.3))),
        (.85, ("tone", dict(f=95, f0=120, k=25, dec=6, length=.6))), (.8, ("tone", dict(f=150, f0=185, k=25, dec=7, length=.5))),
        (.75, ("clap", dict()))],
    "RHYTHM 78": [
        (.95, ("kick", dict(f=62, f0=80, k=30, dec=9, length=.35, click=0, swell=.004))),
        (.75, ("snare", dict(f1=220, f2=400, tdec=35, ndec=22, nmix=.7, bp=3200))),
        (.5, ("noise_hit", dict(bp=8200, q=6, dec=55, length=.09))), (.45, ("noise_hit", dict(bp=8200, q=6, dec=9, length=.4))),
        (.4, ("noise_hit", dict(hp=6000, dec=3, length=1))),
        (.8, ("tone", dict(f=196, f0=230, k=60, dec=14, length=.3))), (.75, ("tone", dict(f=310, f0=360, k=60, dec=16, length=.25))),
        (.6, ("tone", dict(f=2500, dec=45, length=.1)))],
    "ELECTRO 09": [
        (.9, ("kick", dict(f=54, f0=220, k=34, dec=6.5, length=.5, click=.22, drive=1.3))),
        (.85, ("snare", dict(f1=195, f2=345, tdec=22, ndec=9, nmix=.7, hp=2200))),
        (.55, ("metal", dict(dec=45, length=.1, noise=.6, hp=9000))), (.5, ("metal", dict(dec=5, length=.55, noise=.6, hp=8000))),
        (.45, ("metal", dict(hp=6000, dec=1.6, length=1.6, noise=1))),
        (.85, ("tone", dict(f=105, f0=150, k=14, dec=7, length=.5, noise=.15, ndec=60))),
        (.8, ("tone", dict(f=165, f0=230, k=14, dec=8, length=.45, noise=.15, ndec=60))),
        (.8, ("clap", dict(bursts=4, bp=1250, q=1.6)))],
    "NEON 84": [   # Dec 17 (round 2, the Sound Brief: "a huge gated 80s kit"; the user's clips: bright snares in big rooms)
        (1, ("mix", ("kick", dict(f=50, f0=165, k=24, dec=3.2, length=.75, click=.4, drive=1.9)),
             ("noise_hit", dict(bp=3500, q=.8, dec=90, length=.02)), .35)),
        (.9, ("mix", ("snare", dict(f1=192, f2=330, tdec=17, ndec=16, nmix=.55, bp=2600, length=.2)),
              ("room", ("snare", dict(f1=190, f2=330, tdec=60, ndec=3, nmix=.95, bp=2100, gate=.27, length=.3)), dict(mix=.65, lp=7000)),
              .8)),
        (.5, ("metal", dict(dec=60, length=.08, noise=.5, hp=9500))), (.45, ("metal", dict(dec=6, length=.5, noise=.5, hp=8200))),
        (.42, ("cymbal", dict(fr=[3100, 4250, 5500, 6900, 8400, 10000], dec=1.3, length=1.8, hp=4500, bps=(6500, 9000, 11500),
                              noise=.85))),
        (.9, ("tone", dict(f=96, f0=235, k=6, dec=3.0, length=.95, noise=.45, ndec=45))),
        (.85, ("tone", dict(f=150, f0=350, k=6, dec=3.4, length=.8, noise=.45, ndec=50))),
        (.8, ("clap", dict(bursts=4, gate=.24, length=.32, bp=1250, q=1.6)))],
    "COLD MACHINE": [   # Dec 17 (round 2, the Sound Brief: "a driving EBM / synthpop 4/4 kit": tight, punchy, crisp)
        (1, ("mix", ("kick", dict(f=55, f0=175, k=40, dec=7, length=.38, click=.55, drive=2.4)),
             ("noise_hit", dict(bp=4000, q=1, dec=140, length=.015)), .3)),
        (.88, ("room", ("snare", dict(f1=205, f2=345, tdec=24, ndec=22, nmix=.75, bp=3100, gate=.11, length=.18)), dict(mix=.25, lp=6500))),
        (.48, ("metal", dict(dec=85, length=.05, noise=.35, hp=9800))), (.44, ("metal", dict(dec=10, length=.34, noise=.35, hp=8800))),
        (.5, ("mix", ("metal", dict(bp=8200, q=2.5, dec=13, length=.32, noise=.5)), ("shaker", dict(bp=7000, att=.003, dec=28, length=.16)), .7)),
        (.85, ("tone", dict(f=98, f0=210, k=12, dec=8.5, length=.4, noise=.3, ndec=80))),
        (.8, ("tone", dict(f=150, f0=300, k=12, dec=9.5, length=.35, noise=.3, ndec=80))),
        (.8, ("clap", dict(bursts=3, gate=.09, length=.17, bp=1400, q=2)))],
    "ACOUSTIC": [   # Nov 26 (v2): dry, and a lighter ride (six partials over three noise bands)
        (1, ("partials", dict(lst=[[50, 1, 5.5, 64, 25], [86, .3, 10], [140, .1, 20], [260, .04, 35]], length=.7, noise=.4, nbp=2200,
                              nq=.7, ndec=140))),   # (Dec 17, round 2: heavier, longer)
        (.95, ("room", ("partials", dict(lst=[[180, .55, 20], [282, .32, 26], [332, .25, 28], [440, .1, 34]], length=.42, noise=1.15,
                                         nbp=3800, nq=.55, ndec=10)), dict(mix=.32, lp=6000))),   # (round 2: fuller, in the room)
        (.5, ("cymbal", dict(fr=[3200, 4150, 5340, 6890, 8300], dec=38, length=.14, hp=6000, noise=.8))),
        (.45, ("cymbal", dict(fr=[3200, 4150, 5340, 6890, 8300], dec=5.5, length=.7, hp=5500, noise=.8))),
        (.45, ("cymbal", dict(fr=[2290, 3210, 4430, 5960, 7780, 9870], dec=3.4, length=1.5, hp=2500, bps=(4200, 6800, 10200),
                              noise=.55, ping=3150))),
        (.85, ("partials", dict(lst=[[96, 1, 5, 104, 40], [158, .3, 8], [245, .12, 14]], length=.8, noise=.25, nbp=900, nq=.8, ndec=60))),
        (.8, ("partials", dict(lst=[[158, 1, 6, 170, 40], [262, .3, 10], [392, .1, 16]], length=.6, noise=.25, nbp=1300, nq=.8, ndec=60))),
        (.6, ("partials", dict(lst=[[1650, .8, 70], [520, .6, 45], [2600, .3, 90], [980, .3, 60]], length=.12, noise=.4, nbp=3000,
                               nq=1.5, ndec=200)))],
    "GLITCH POP": [
        (1, ("kick", dict(f=56, f0=115, k=28, dec=6, length=.45, click=.18, drive=1.4))),
        (.75, ("brush", dict())), (.5, ("click", dict())), (.45, ("shaker", dict())), (.65, ("crackle", dict())),
        (.55, ("sweep", dict(f0=720, f1=640, k=60, dec=55, length=.06))), (.55, ("sweep", dict())),
        (.55, ("stutter", ("crush", ("noise_hit", dict(bp=2500, q=1, dec=30, length=.05)), 4, 3000), dict(n=2, gate=.02, gap=.03)))],
    "MICRO CUTS": [
        (1, ("kick", dict(f=52, f0=180, k=40, dec=8, length=.35, click=.3, drive=1.8))),
        (.75, ("crush", ("snare", dict(f1=200, f2=350, tdec=24, ndec=16, nmix=.65, hp=1500, length=.25)), 5, 8000)),
        (.5, ("click", dict(hp=6000, length=.012, dec=600, noise=.15))),
        (.45, ("stutter", ("noise_hit", dict(hp=7000, dec=20, length=.05)), dict(n=3, gate=.012, gap=.02))),
        (.4, ("crush", ("noise_hit", dict(hp=3000, dec=9, length=.3)), 6, 11000)),
        (.7, ("sweep", dict(f0=140, f1=110, k=30, dec=28, length=.1, sq=True))),
        (.45, ("sweep", dict(f0=1760, f1=1760, k=1, dec=60, length=.03, sq=True))),
        (.5, ("sweep", dict(f0=5000, f1=500, k=400, dec=120, length=.025)))],
    "INDUSTRIAL": [   # Nov 26 (v2): harsh and driven on purpose
        (1, ("mix", ("kick", dict(f=46, f0=190, k=30, dec=4.4, length=.62, click=.6, drive=4.2)),
             ("drive", ("noise_hit", dict(bp=2200, q=.7, dec=60, length=.05)), 2), .45)),   # (Dec 17, round 2: heavier, longer)
        (.92, ("mix", ("drive", ("snare", dict(f1=175, f2=290, tdec=11, ndec=7, nmix=.55, hp=600, length=.5)), 2.6),
               ("drive", ("noise_hit", dict(bp=1900, q=.6, dec=6, length=.45)), 2.2), .6)),   # (no room: SLAM has the kit's line)
        (.5, ("crush", ("drive", ("noise_hit", dict(hp=5000, dec=70, length=.06)), 2), 5, 12000)),
        (.45, ("drive", ("metal", dict(dec=9, length=.4, noise=.8, hp=6000)), 2.5)),
        (.6, ("mix", ("drive", ("metal", dict(fr=[310, 477, 605, 912, 1210, 1530], bp=3000, q=.9, dec=8, length=.6, noise=.3)), 3),
              ("drive", ("noise_hit", dict(bp=1500, q=.6, dec=25, length=.2)), 2), .6)),
        (.85, ("drive", ("tone", dict(f=70, f0=180, k=25, dec=9, length=.5, noise=.5, ndec=40)), 3.5)),
        (.7, ("mix", ("drive", ("tone", dict(f=160, f0=420, k=40, dec=14, length=.35, noise=.4, ndec=60)), 3),
              ("drive", ("metal", dict(dec=20, length=.3, noise=.2, hp=3000)), 3), .5)),
        (1, ("mix", ("kick", dict(f=40, f0=120, k=22, dec=5, length=.7, click=.5, drive=3)),
             ("room", ("drive", ("noise_hit", dict(bp=600, q=.6, dec=9, length=.45)), 2.5), dict(mix=.6, lp=2500)), .9))],
    # Dec 22 (the user: "a few more drum kits in our genres"): three kits of this file's own, firmware first (as the signature hits)
    "BODY": [   # hard, dry, driving EBM: a short kick with its weight in the low mids, driven low toms made for tom lines
        (1, ("mix", ("kick", dict(f=57, f0=245, k=52, dec=7.6, length=.36, click=.7, drive=3.2)),
             ("noise_hit", dict(bp=2600, q=.8, dec=110, length=.025)), .42)),
        (.9, ("mix", ("drive", ("snare", dict(f1=208, f2=352, tdec=24, ndec=16, nmix=.62, hp=1000, length=.27)), 2.4),
              ("metal", dict(fr=[420, 640, 910, 1240, 1570, 1980], bp=3400, q=1, dec=36, length=.11)), .4)),
        (.5, ("drive", ("metal", dict(dec=92, length=.055, noise=.7, hp=7600)), 1.7)),
        (.46, ("drive", ("metal", dict(dec=12.5, length=.28, noise=.7, hp=6800)), 1.7)),
        (.55, ("mix", ("drive", ("metal", dict(fr=[365, 548, 731, 1004, 1370, 1735], bp=2700, q=.8, dec=6.5, length=.55, noise=.35)), 2.2),
               ("noise_hit", dict(bp=6200, q=.7, dec=16, length=.3)), .5)),
        (.92, ("drive", ("tone", dict(f=80, f0=208, k=22, dec=8, length=.44, noise=.25, ndec=90)), 2.8)),
        (.86, ("drive", ("tone", dict(f=134, f0=330, k=22, dec=9, length=.38, noise=.25, ndec=90)), 2.8)),
        (.78, ("drive", ("clap", dict(bursts=2, gap=.009, gate=.075, length=.12, bp=1750, q=1.2)), 1.8))],
    "ITALO": [   # bright and polished: a round disco kick, a big snare with a clap on it, long falling electronic toms
        (1, ("mix", ("kick", dict(f=53, f0=150, k=30, dec=5.2, length=.5, click=.3, drive=1.6)),
             ("noise_hit", dict(bp=4600, q=1, dec=150, length=.018)), .3)),
        (.88, ("mix", ("snare", dict(f1=186, f2=318, tdec=15, ndec=11, nmix=.68, hp=1700, length=.34)),
               ("clap", dict(bursts=3, gap=.008, bp=1900, q=1, tail=20, length=.3)), .55)),
        (.5, ("mix", ("metal", dict(dec=62, length=.075, noise=.3, hp=8600)), ("noise_hit", dict(bp=11000, q=1.4, dec=80, length=.06)), .7)),
        (.48, ("mix", ("metal", dict(dec=5.2, length=.55, noise=.3, hp=8000)), ("noise_hit", dict(bp=10500, q=1.2, dec=6.5, length=.5)), .6)),
        (.45, ("cymbal", dict(fr=[3450, 4620, 5870, 7240, 8800, 10400], dec=1.5, length=1.7, hp=5000, bps=(7200, 9800, 12500),
                              noise=.7))),
        (.88, ("tone", dict(f=92, f0=300, k=7.5, dec=4.2, length=.75, noise=.3, ndec=70))),
        (.84, ("tone", dict(f=158, f0=470, k=7.5, dec=4.8, length=.65, noise=.3, ndec=70))),
        (.82, ("room", ("clap", dict(bursts=4, gap=.0105, bp=1450, q=1.1, tail=11, length=.4)), dict(mix=.35, lp=8000)))],
    "WITCH": [   # slow and heavy: a long driven sub kick, a low cavernous snare, thin chopped hats
        (1, ("mix", ("kick", dict(f=38, f0=132, k=26, dec=1.7, length=1.5, click=.35, drive=2.6)),
             ("noise_hit", dict(bp=1500, q=.8, dec=70, length=.04)), .22)),
        (.9, ("mix", ("snare", dict(f1=132, f2=236, tdec=12, ndec=9, nmix=.55, hp=700, length=.45)),
              ("room", ("snare", dict(f1=128, f2=230, tdec=40, ndec=5, nmix=.95, bp=1500, length=.5)), dict(mix=.6, lp=3600)), .7)),
        (.46, ("metal", dict(fr=[310, 456, 558, 789, 815, 1208], dec=110, length=.04, noise=.2, hp=10000))),
        (.42, ("stutter", ("metal", dict(fr=[310, 456, 558, 789, 815, 1208], dec=14, length=.05, noise=.4, hp=9000)),
               dict(n=3, gate=.034, gap=.062))),
        (.45, ("crush", ("cymbal", dict(fr=[1900, 2660, 3480, 4560, 5900], dec=1.6, length=1.6, hp=1800, bps=(3000, 4700, 7000),
                                        noise=.8)), 7, 15000)),
        (.9, ("tone", dict(f=62, f0=118, k=9, dec=3.6, length=.95, noise=.2, ndec=50))),
        (.85, ("tone", dict(f=98, f0=176, k=9, dec=4.0, length=.85, noise=.2, ndec=50))),
        (.8, ("mix", ("clap", dict(bursts=3, gap=.014, bp=950, q=1, tail=7, length=.55)),
              ("noise_hit", dict(bp=2400, q=.8, dec=11, length=.4)), .35))],
}
# Hyperlands (Dec 15, the user: "unique drums on keys 9-24 matched to each genre kit"): each kit's six signature hits,
# keys 18-23 of the drum keyboard (eng_drum.c OW_XNOTE: the notes of TAMBOURINE SHAKER CONGA CRASH 2 BONGO RIDE 2),
# made of the same blocks. Per hit (its name, 4-letter name, peak, recipe). Firmware first (the user's call: a device
# test); not yet in the prototype's kits.js.
EXTRA_DEFS = {   # (Dec 16, the user: "a little sterile ... Anvil sounds like an anvil for a mouse": v2, fuller: lower, longer,
                 # more overtones and strike noise, driven where it suits; no rooms: a part's room line is shared with its
                 # kit's own drums)
    "SK-ONE": [   # the toy keyboard: everything through the SK-1's 8 bits at ~9 kHz
        ("TOY BLIP", "BLIP", .55, ("crush", ("sweep", dict(f0=1500, f1=950, k=30, dec=18, length=.14, sq=True)), 6, 9000)),
        ("POLY PING", "PING", .55, ("crush", ("partials", dict(lst=[[1320, 1, 9], [1326, .7, 10], [2640, .35, 16], [3960, .15, 24],
                                                                   [660, .25, 8]], length=.6)), 7, 9000)),
        ("TOY BELL", "TBEL", .55, ("crush", ("partials", dict(lst=[[880, 1, 4], [884, .6, 4.5], [2420, .5, 8], [4100, .25, 12],
                                                                  [1320, .3, 6]], length=1.1)), 7, 9000)),
        ("LASER DROP", "DROP", .55, ("crush", ("sweep", dict(f0=2600, f1=70, k=12, dec=5, length=.5, sq=True)), 5, 9000)),
        ("VOX HUH", "HUH", .65, ("crush", ("partials", dict(lst=[[160, 1, 9, 200, 25], [480, .55, 11], [640, .6, 12], [960, .35, 14],
                                                               [1280, .2, 16]], length=.32, noise=.55, nbp=800, nq=1.1, ndec=14,
                                                          att=.012)), 7, 9000)),
        ("DETUNE CLICK", "DCLK", .5, ("mix", ("crush", ("click", dict(hp=1200, length=.05, dec=120, noise=.5)), 6, 9000),
                                      ("crush", ("sweep", dict(f0=1000, f1=940, k=8, dec=40, length=.07, sq=True)), 6, 9000), .6))],
    "ANALOG 80": [
        ("COWBELL", "COWB", .55, ("drive", ("partials", dict(lst=[[540, 1, 7], [800, .85, 7.5], [1620, .32, 11], [2400, .25, 11],
                                                                  [2700, .1, 14], [4000, .08, 16]], length=.6, noise=.15, nbp=2600,
                                                             nq=1.2, ndec=90)), 1.6)),
        ("HI CONGA", "HCNG", .75, ("partials", dict(lst=[[360, 1, 10, 430, 60], [610, .25, 16], [880, .12, 22]], length=.4, noise=.35,
                                                    nbp=1800, nq=1, ndec=90))),
        ("MARACAS", "MARA", .45, ("shaker", dict(bp=8500, att=.003, dec=40, length=.1))),
        ("LONG BOOM", "BOOM", 1, ("kick", dict(f=40, f0=110, k=16, dec=1, length=2.4, click=.12, drive=2))),
        ("CLAVES", "CLAV", .6, ("partials", dict(lst=[[2450, 1, 28], [6500, .15, 60], [1225, .08, 40]], length=.15, noise=.2, nbp=3000,
                                                 nq=1.5, ndec=300))),
        ("ZAP", "ZAP", .55, ("drive", ("sweep", dict(f0=2600, f1=90, k=30, dec=8, length=.35)), 1.8))],
    "RHYTHM 78": [
        ("GUIRO", "GUIR", .5, ("stutter", ("noise_hit", dict(bp=3000, q=1.6, dec=16, length=.05)), dict(n=3, gate=.022, gap=.032))),
        ("TAMBOURINE", "TAMB", .5, ("mix", ("metal", dict(fr=[1100, 1300, 1520, 1740, 1960, 2210], hp=4500, dec=9, length=.4, noise=.5)),
                                    ("shaker", dict(bp=7500, att=.002, dec=14, length=.35)), .7)),
        ("METAL BEAT", "MBT", .5, ("metal", dict(bp=4200, q=1.4, dec=14, length=.25, noise=.2))),
        ("BONGO", "BONG", .75, ("partials", dict(lst=[[440, 1, 16, 520, 70], [700, .2, 24], [1020, .1, 30]], length=.25, noise=.3,
                                                 nbp=2400, nq=1, ndec=120))),
        ("MARACAS", "MARA", .45, ("shaker", dict(bp=9500, att=.004, dec=35, length=.11))),
        ("COWBELL", "COWB", .55, ("drive", ("partials", dict(lst=[[800, 1, 10], [1100, .85, 10], [2400, .3, 14], [3300, .2, 14],
                                                                  [4000, .08, 18]], length=.4)), 1.5))],
    "ELECTRO 09": [
        ("RIDE", "RIDE", .45, ("metal", dict(fr=[260, 340, 410, 530, 620, 790], dec=2.2, length=1.8, noise=.5, hp=6000))),
        ("LONG CRASH", "LCRS", .45, ("metal", dict(hp=4000, dec=.8, length=3, noise=1))),
        ("RIMSHOT", "RIM", .65, ("drive", ("partials", dict(lst=[[1720, .7, 70], [480, .7, 45], [1080, .35, 60], [2900, .2, 90]],
                                                            length=.1, noise=.45, nbp=3200, nq=1, ndec=110)), 1.8)),
        ("CLAP STACK", "CLPS", .8, ("room", ("clap", dict(bursts=4, gap=.009, bp=1400, q=1.1, tail=7, length=.55)),
                                    dict(mix=.35, lp=7000))),
        ("NOISE RISE", "RISE", .5, ("shaker", dict(bp=4500, att=.45, dec=3, length=.55))),
        ("LONG OPEN HAT", "LOH", .45, ("metal", dict(dec=1.8, length=1.4, noise=.7, hp=7500)))],
    "NEON 84": [
        ("SYN TOM SWEEP", "SWP", .85, ("drive", ("tone", dict(f=80, f0=480, k=7, dec=3, length=1.1, noise=.35, ndec=60)), 1.6)),
        ("ORCH HIT", "ORCH", .85, ("room", ("drive", ("partials", dict(lst=[[262, 1, 4, 300, 60], [330, .8, 5], [392, .8, 5], [523, .6, 6],
                                                                          [659, .4, 7], [784, .35, 8], [131, .5, 4]],
                                                                     length=.9, noise=.6, nbp=2200, nq=.6, ndec=20)), 2.4),
                                    dict(mix=.3, lp=6000))),
        ("GATED TOM", "GTOM", .8, ("snare", dict(f1=100, f2=160, tdec=6, ndec=22, nmix=.4, bp=700, gate=.2, length=.27))),
        ("SNAP", "SNAP", .65, ("mix", ("click", dict(hp=1200, length=.04, dec=200, noise=.6)),
                               ("noise_hit", dict(bp=2300, q=1.6, dec=32, length=.14)), .9)),
        ("CABASA", "CABS", .45, ("shaker", dict(bp=8000, att=.008, dec=28, length=.15))),
        ("REVERSE CYMBAL", "REV", .45, ("shaker", dict(bp=6000, att=1.1, dec=2.5, length=1.2)))],
    "COLD MACHINE": [
        ("METAL CLANK", "CLNK", .6, ("drive", ("metal", dict(fr=[230, 351, 446, 672, 891, 1127], bp=1900, q=.9, dec=9, length=.5,
                                                             noise=.3)), 2.5)),
        ("STEAM HISS", "HISS", .45, ("shaker", dict(bp=6000, att=.03, dec=4.5, length=.8))),
        ("CHAIN", "CHN", .5, ("stutter", ("drive", ("metal", dict(fr=[300, 450, 600, 770, 960, 1220], hp=3000, dec=22, length=.06,
                                                                 noise=.5)), 2), dict(n=3, gate=.035, gap=.05))),
        ("DRIVEN RIM", "DRIM", .6, ("drive", ("tone", dict(f=700, f0=1100, k=160, dec=32, length=.12, noise=.5, ndec=90)), 3.5)),
        ("SUB DROP", "SUB", 1, ("sweep", dict(f0=200, f1=34, k=3.5, dec=1.8, length=1.6))),
        ("NOISE BURST", "NBST", .55, ("crush", ("drive", ("noise_hit", dict(bp=1500, q=.5, dec=14, length=.25)), 2), 6, 14000))],
    "GLITCH POP": [
        ("VINYL POP", "VPOP", .5, ("click", dict(hp=200, length=.04, dec=140, noise=.15))),
        ("TAPE STOP", "TAPE", .6, ("drive", ("sweep", dict(f0=440, f1=30, k=4, dec=2.2, length=.8, sq=True)), 1.5)),
        ("CHIRP", "CHRP", .5, ("sweep", dict(f0=900, f1=3600, k=28, dec=22, length=.16))),
        ("BIT VOX", "BVOX", .6, ("crush", ("partials", dict(lst=[[240, 1, 8, 320, 22], [720, .6, 10], [960, .5, 12], [1920, .25, 15],
                                                                 [2640, .15, 18]], length=.28, noise=.35, nbp=1000, nq=1.3, ndec=12,
                                                            att=.01)), 4, 6000)),
        ("BUBBLE", "BUBL", .55, ("sweep", dict(f0=220, f1=1200, k=20, dec=12, length=.2))),
        ("CLICK ROLL", "ROLL", .5, ("stutter", ("click", dict(hp=2000, length=.016, dec=300, noise=.4)), dict(n=3, gate=.01, gap=.024)))],
    "MICRO CUTS": [
        ("SINE PIP", "PIP", .45, ("sweep", dict(f0=3520, f1=3520, k=1, dec=45, length=.06))),
        ("BIT ZAP", "BZAP", .5, ("crush", ("sweep", dict(f0=3500, f1=120, k=50, dec=16, length=.15, sq=True)), 4, 8000)),
        ("DIGI CRUNCH", "CRN", .55, ("crush", ("drive", ("noise_hit", dict(bp=1000, q=.5, dec=18, length=.2)), 2.5), 3, 4000)),
        ("DC THUMP", "THMP", .9, ("kick", dict(f=32, f0=70, k=18, dec=10, length=.28, click=.1, drive=3))),
        ("HISS BURST", "HBST", .4, ("noise_hit", dict(hp=8000, dec=25, length=.14))),
        ("RING CLICK", "RING", .5, ("mix", ("click", dict(hp=4000, length=.015, dec=400, noise=.3)),
                                    ("partials", dict(lst=[[2400, 1, 40], [3610, .6, 50], [5230, .4, 70], [1200, .2, 30]], length=.1)), .7))],
    "INDUSTRIAL": [
        ("ANVIL", "ANVL", .85, ("mix", ("drive", ("partials", dict(lst=[[612, 1, 2.6], [1088, .85, 3], [1705, .7, 3.6], [2390, .5, 4.4],
                                                                       [3310, .35, 5.5], [406, .55, 2.4], [4460, .2, 7]],
                                                                  length=1.8, noise=.7, nbp=2600, nq=.7, ndec=30)), 2),
                                ("kick", dict(f=70, f0=220, k=45, dec=14, length=.35, click=1, drive=4)), .8)),
        ("PIPE", "PIPE", .75, ("mix", ("drive", ("partials", dict(lst=[[300, 1, 4], [828, .6, 6], [1623, .4, 8], [2680, .25, 10],
                                                                      [302, .5, 4.2]], length=1.2, noise=.4, nbp=1500, nq=.8,
                                                                 ndec=50)), 2.2),
                               ("noise_hit", dict(bp=900, q=.7, dec=40, length=.08)), .6)),
        ("SHEET METAL", "SHT", .6, ("drive", ("metal", dict(fr=[140, 203, 261, 352, 447, 560], bp=1300, q=.5, dec=2.6, length=1.6,
                                                            noise=.6)), 3)),
        ("PISTON", "PIST", .9, ("mix", ("kick", dict(f=55, f0=130, k=35, dec=12, length=.2, click=.8, drive=4)),
                                ("drive", ("noise_hit", dict(bp=800, q=.7, dec=18, length=.25)), 3), .8)),
        ("FEEDBACK STAB", "FDBK", .6, ("drive", ("partials", dict(lst=[[1480, 1, 3], [1495, .8, 3], [2960, .35, 5], [740, .3, 3]],
                                                                  length=.6, att=.012)), 5)),
        ("AIR BRAKE", "AIR", .55, ("drive", ("shaker", dict(bp=4200, att=.008, dec=2.6, length=1.2)), 2.2))],
    "ACOUSTIC": [
        ("TAMBOURINE", "TAMB", .5, ("mix", ("metal", dict(fr=[1100, 1300, 1520, 1740, 1960, 2210], hp=4500, dec=9, length=.4, noise=.35)),
                                    ("shaker", dict(bp=7000, att=.003, dec=14, length=.35)), .7)),
        ("SHAKER", "SHKR", .45, ("shaker", dict(bp=5500, att=.025, dec=18, length=.2))),
        ("COWBELL", "COWB", .5, ("partials", dict(lst=[[562, 1, 7], [845, .8, 8], [1690, .25, 14], [2530, .15, 18], [3380, .08, 22]],
                                                  length=.6, noise=.3, nbp=2000, nq=1.5, ndec=100))),
        ("BRUSH SWEEP", "BRSW", .5, ("brush", dict(lp=6500, att=.15, dec=2.8, length=.8, tf=170, tmix=.05))),
        ("CONGA", "CNGA", .75, ("partials", dict(lst=[[300, 1, 7, 340, 40], [500, .3, 11], [720, .18, 14], [1050, .08, 20]], length=.55,
                                                 noise=.4, nbp=1400, nq=.9, ndec=70))),
        ("CHINA", "CHNA", .45, ("cymbal", dict(fr=[1780, 2490, 3270, 4280, 5380, 6660], dec=1.9, length=2, hp=2000,
                                               bps=(3400, 5600, 8200), noise=1)))],
    "BODY": [
        ("DRILL SHOUT", "SHOT", .7, ("drive", ("partials", dict(lst=[[185, 1, 9, 240, 28], [555, .7, 10], [740, .75, 11], [1110, .5, 13],
                                                                    [1665, .3, 15], [2590, .2, 18]], length=.3, noise=.5, nbp=1500,
                                                               nq=.9, ndec=16, att=.008)), 3)),
        ("WRENCH", "WRNC", .6, ("drive", ("partials", dict(lst=[[815, 1, 9], [1290, .8, 10], [2140, .6, 12], [3380, .4, 15],
                                                                [4720, .2, 20]], length=.5, noise=.6, nbp=3600, nq=.8, ndec=60)), 2.4)),
        ("TIGHT TOM", "TTOM", .82, ("drive", ("tone", dict(f=205, f0=460, k=26, dec=12, length=.28, noise=.3, ndec=100)), 2.8)),
        ("BOOT STOMP", "STMP", .95, ("mix", ("kick", dict(f=66, f0=150, k=60, dec=13, length=.24, click=1, drive=4)),
                                     ("drive", ("noise_hit", dict(bp=950, q=.6, dec=26, length=.18)), 2.6), .75)),
        ("VALVE", "VALV", .48, ("shaker", dict(bp=5200, att=.004, dec=11, length=.34))),
        ("SEQ BLIP", "SBLP", .55, ("drive", ("sweep", dict(f0=620, f1=208, k=70, dec=20, length=.16, sq=True)), 1.6))],
    "ITALO": [
        ("DISCO TOM", "DTOM", .85, ("drive", ("tone", dict(f=120, f0=880, k=5.5, dec=3.2, length=.95, noise=.2, ndec=60)), 1.4)),
        ("LASER", "LASR", .55, ("sweep", dict(f0=5200, f1=160, k=14, dec=7, length=.42))),
        ("CONGA", "CNGA", .72, ("partials", dict(lst=[[330, 1, 9, 372, 50], [560, .28, 14], [815, .14, 20]], length=.42, noise=.35,
                                                 nbp=1700, nq=1, ndec=85))),
        ("COWBELL", "COWB", .55, ("drive", ("partials", dict(lst=[[587, 1, 9], [880, .9, 9.5], [1760, .35, 13], [2640, .25, 14],
                                                                  [3520, .1, 18]], length=.45, noise=.2, nbp=3000, nq=1.2, ndec=110)), 1.5)),
        ("TAMBOURINE", "TAMB", .5, ("mix", ("metal", dict(fr=[1350, 1580, 1810, 2060, 2330, 2610], hp=6000, dec=11, length=.34, noise=.4)),
                                    ("shaker", dict(bp=9000, att=.002, dec=20, length=.26)), .8)),
        ("STAR CHIME", "CHIM", .5, ("partials", dict(lst=[[1760, 1, 3.4], [2637, .7, 3.8], [3520, .55, 4.4], [5274, .35, 6],
                                                          [7040, .18, 8]], length=1.3)))],
    "WITCH": [
        ("SLOWED VOX", "VOX", .7, ("crush", ("partials", dict(lst=[[92, 1, 3.4, 128, 6], [276, .8, 4], [460, .7, 4.6], [644, .5, 5.4],
                                                                   [1150, .3, 7]], length=.8, noise=.35, nbp=620, nq=1, ndec=6,
                                                              att=.03)), 7, 11000)),
        ("HAT ROLL", "ROLL", .45, ("stutter", ("metal", dict(fr=[310, 456, 558, 789, 815, 1208], dec=70, length=.03, noise=.3, hp=9500)),
                                   dict(n=3, gate=.026, gap=.036))),
        ("SUB FALL", "FALL", 1, ("drive", ("sweep", dict(f0=98, f1=33, k=3.2, dec=1.9, length=1.6)), 2)),
        ("GLASS", "GLAS", .5, ("mix", ("partials", dict(lst=[[2110, 1, 11], [3470, .8, 13], [4930, .6, 16], [6780, .4, 20],
                                                             [8900, .2, 26]], length=.5)),
                               ("crackle", dict(length=.4, density=420, lp=11000)), .7)),
        ("LOW COWBELL", "LCOW", .55, ("drive", ("partials", dict(lst=[[352, 1, 5], [521, .85, 5.5], [1056, .35, 8], [1563, .25, 9],
                                                                      [2110, .12, 12]], length=.8, noise=.15, nbp=1900, nq=1.2,
                                                                 ndec=80)), 2)),
        ("BREATH", "BRTH", .45, ("shaker", dict(bp=2600, att=.32, dec=2.8, length=.95)))],
}
# (Dec 17, the user: "hi hats and cymbals all sound very much the same ... literally the same exact thing when I hit two
# different keys") each kit's own PEDAL HAT, CRASH, RIDE, RIDE BELL, SPLASH and SNARE 2: keys 4, 9, 11, 14, 16, 13, designed
# for the kit (before: its closed hat, its one cymbal and its snare at other pitches). Classic kits after their machines
# (808: the six square oscillators through other filters and envelopes; 909: bright noise-rich cymbals, a pinging ride;
# CR-78: filtered noise); the genre kits opinionated. Each piece in its own register so no two keys sound alike
PIECES = {
    "ANALOG 80": [
        ("PEDAL HAT", "PH", .5, ("mix", ("metal", dict(dec=24, length=.22, hp=6500)),
                                 ("noise_hit", dict(bp=1100, q=1.2, dec=90, length=.04)), .5)),
        ("CRASH", "CRSH", .5, ("mix", ("metal", dict(hp=6000, dec=1.3, length=2.2, noise=.5)),
                               ("noise_hit", dict(hp=8000, dec=2.6, length=1.8)), .6)),
        ("RIDE", "RIDE", .45, ("mix", ("metal", dict(fr=[263, 400, 523, 587, 845, 1100], bp=4200, q=1.4, dec=2.4, length=1.7, noise=.08)),
                               ("partials", dict(lst=[[3150, .5, 9], [4720, .25, 12]], length=.4)), .5)),
        ("RIDE BELL", "BELL", .5, ("partials", dict(lst=[[1046, 1, 5], [1570, .75, 6], [2490, .45, 8], [3620, .3, 11], [5210, .15, 14]],
                                                    length=1.2, noise=.12, nbp=5000, nq=1, ndec=60))),
        ("SPLASH", "SPLS", .45, ("metal", dict(hp=7500, dec=7, length=.6, noise=.5))),
        ("SNARE 2", "SNR2", .8, ("snare", dict(f1=205, f2=365, tdec=18, ndec=9, nmix=.8, hp=1900)))],
    "RHYTHM 78": [
        ("PEDAL HAT", "PH", .45, ("noise_hit", dict(bp=7400, q=5, dec=26, length=.18))),
        ("CRASH", "CRSH", .42, ("mix", ("noise_hit", dict(hp=5200, dec=1.7, length=1.7)), ("metal", dict(hp=7000, dec=2.2, length=1.4,
                                                                                                         noise=.2)), .35)),
        ("RIDE", "RIDE", .4, ("mix", ("noise_hit", dict(bp=6200, q=2, dec=3.6, length=1.2)),
                              ("partials", dict(lst=[[2860, .5, 10], [4300, .25, 14]], length=.35)), .45)),
        ("RIDE BELL", "BELL", .5, ("partials", dict(lst=[[1450, 1, 8], [2175, .5, 10], [3480, .3, 13], [4930, .12, 16]], length=.8))),
        ("SPLASH", "SPLS", .4, ("noise_hit", dict(hp=7000, dec=6, length=.55))),
        ("SNARE 2", "SNR2", .7, ("snare", dict(f1=265, f2=480, tdec=40, ndec=26, nmix=.6, bp=4300, length=.25)))],
    "ELECTRO 09": [
        ("PEDAL HAT", "PH", .5, ("mix", ("metal", dict(dec=22, length=.2, noise=.6, hp=8500)),
                                 ("noise_hit", dict(bp=900, q=1, dec=80, length=.04)), .45)),
        ("CRASH", "CRSH", .48, ("mix", ("cymbal", dict(fr=[3720, 4980, 6200, 7450, 8900, 10600], dec=1.0, length=2.4, hp=4200,
                                                       bps=(6500, 9000, 12000), noise=1)), ("noise_hit", dict(hp=6500, dec=1.6,
                                                                                                         length=2.0)), .5)),
        ("RIDE", "RIDE", .45, ("mix", ("cymbal", dict(fr=[2950, 3810, 4620, 5530, 6640, 7980], dec=2.6, length=1.9, hp=3500,
                                                      bps=(5200, 7600, 10400), noise=.18, ping=3400)),
                               ("partials", dict(lst=[[3400, .6, 14], [5100, .3, 18]], length=.3)), .55)),
        ("RIDE BELL", "BELL", .5, ("partials", dict(lst=[[1240, 1, 6], [1860, .6, 7], [2920, .45, 9], [4170, .3, 12], [6050, .15, 16]],
                                                    length=1.1, noise=.1, nbp=6000, nq=1, ndec=70))),
        ("SPLASH", "SPLS", .45, ("cymbal", dict(fr=[4200, 5600, 7100, 8800], dec=5, length=.65, hp=6000, noise=.8))),
        ("SNARE 2", "SNR2", .85, ("snare", dict(f1=232, f2=390, tdec=26, ndec=12, nmix=.8, hp=2600)))],
    "NEON 84": [
        ("PEDAL HAT", "PH", .45, ("metal", dict(dec=26, length=.18, noise=.4, hp=8800))),
        ("CRASH", "CRSH", .48, ("cymbal", dict(fr=[3300, 4400, 5600, 7000, 8500, 10100], dec=1.0, length=2.5, hp=4500,
                                               bps=(6500, 9000, 11500), noise=.9))),
        ("RIDE", "RIDE", .42, ("cymbal", dict(fr=[2600, 3500, 4300, 5200, 6400], dec=1.9, length=1.9, hp=3000,
                                              bps=(4800, 7000, 9600), noise=.4, ping=3300))),
        ("RIDE BELL", "BELL", .5, ("partials", dict(lst=[[1320, 1, 6], [1990, .6, 7], [3110, .4, 9], [4400, .25, 12]], length=1.0,
                                                    noise=.1, nbp=5500, nq=1, ndec=70))),
        ("SPLASH", "SPLS", .42, ("cymbal", dict(fr=[4600, 6100, 7600, 9300], dec=5.5, length=.6, hp=6500, noise=.85))),
        ("SNARE 2", "SNR2", .85, ("room", ("snare", dict(f1=190, f2=320, tdec=14, ndec=22, nmix=.7, bp=2200, gate=.32, length=.4)),
                                  dict(mix=.45, lp=5000)))],
    "COLD MACHINE": [
        ("PEDAL HAT", "PH", .42, ("metal", dict(dec=30, length=.16, noise=.3, hp=9000))),
        ("CRASH", "CRSH", .42, ("mix", ("metal", dict(bp=8200, q=2.5, dec=2.4, length=1.5, noise=.5)),
                                ("noise_hit", dict(hp=7500, dec=2.8, length=1.4)), .5)),
        ("RIDE", "RIDE", .4, ("metal", dict(fr=[421, 579, 733, 1004, 1290, 1650], bp=6200, q=3, dec=3.6, length=1.1, noise=.15))),
        ("RIDE BELL", "BELL", .45, ("partials", dict(lst=[[2100, 1, 8], [3150, .5, 10], [5040, .3, 14], [7220, .12, 18]], length=.8))),
        ("SPLASH", "SPLS", .4, ("noise_hit", dict(hp=7500, dec=7, length=.45))),
        ("SNARE 2", "SNR2", .7, ("drive", ("tone", dict(f=820, f0=1100, k=80, dec=45, length=.08, noise=.6, ndec=60)), 1.6))],
    "GLITCH POP": [
        ("PEDAL HAT", "PH", .4, ("click", dict(hp=5000, length=.05, dec=140, noise=.5))),
        ("CRASH", "CRSH", .4, ("mix", ("crackle", dict(length=1.2, density=260, lp=9000)), ("noise_hit", dict(hp=6000, dec=2.4,
                                                                                                          length=1.2)), .6)),
        ("RIDE", "RIDE", .4, ("stutter", ("partials", dict(lst=[[3600, 1, 30], [5400, .4, 40]], length=.06, noise=.3, nbp=7000,
                                                           nq=2, ndec=60)), dict(n=3, gate=.03, gap=.09))),
        ("RIDE BELL", "BELL", .45, ("sweep", dict(f0=1980, f1=1960, k=5, dec=9, length=.5))),
        ("SPLASH", "SPLS", .4, ("crush", ("noise_hit", dict(hp=4000, dec=8, length=.4)), 5, 6000)),
        ("SNARE 2", "SNR2", .65, ("brush", dict(lp=7000, att=.002, dec=14, length=.22, tf=260, tmix=.3)))],
    "MICRO CUTS": [
        ("PEDAL HAT", "PH", .4, ("stutter", ("click", dict(hp=7000, length=.01, dec=700, noise=.4)), dict(n=2, gate=.008, gap=.012))),
        ("CRASH", "CRSH", .38, ("crush", ("noise_hit", dict(hp=3500, dec=2.2, length=1.2)), 6, 9000)),
        ("RIDE", "RIDE", .38, ("sweep", dict(f0=3520, f1=3520, k=1, dec=12, length=.25, sq=True))),
        ("RIDE BELL", "BELL", .4, ("sweep", dict(f0=2640, f1=2640, k=1, dec=6, length=.4))),
        ("SPLASH", "SPLS", .38, ("crush", ("noise_hit", dict(hp=6000, dec=9, length=.3)), 4, 7000)),
        ("SNARE 2", "SNR2", .65, ("crush", ("snare", dict(f1=240, f2=420, tdec=40, ndec=30, nmix=.75, hp=2500, length=.12)), 4, 6000))],
    "INDUSTRIAL": [
        ("PEDAL HAT", "PH", .45, ("crush", ("drive", ("metal", dict(dec=28, length=.18, noise=.5, hp=5500)), 2.5), 5, 11000)),
        ("CRASH", "CRSH", .5, ("mix", ("drive", ("metal", dict(fr=[310, 477, 605, 912, 1210, 1530], hp=3500, dec=1.6, length=2.0,
                                                              noise=.6)), 2.2), ("drive", ("noise_hit", dict(hp=4500, dec=2.2, length=1.8)),
                                                                                1.8), .7)),
        ("RIDE", "RIDE", .45, ("drive", ("partials", dict(lst=[[1190, .7, 4], [1730, .6, 4.5], [2630, .5, 5], [3920, .4, 6],
                                                              [5410, .3, 7]], length=1.6, noise=.35, nbp=4500, nq=1.2, ndec=5)), 2)),
        ("RIDE BELL", "BELL", .5, ("drive", ("partials", dict(lst=[[880, 1, 5], [1430, .7, 6], [2210, .5, 7], [3370, .3, 9]],
                                                             length=1.0)), 2.5)),
        ("SPLASH", "SPLS", .45, ("crush", ("drive", ("noise_hit", dict(hp=3500, dec=6, length=.5)), 2.5), 5, 10000)),
        ("SNARE 2", "SNR2", .85, ("mix", ("drive", ("snare", dict(f1=230, f2=410, tdec=20, ndec=11, nmix=.6, hp=1200, length=.3)), 3),
                                  ("drive", ("click", dict(hp=2000, length=.02, dec=200, noise=.8)), 2), .7))],
    "ACOUSTIC": [
        ("PEDAL HAT", "PH", .45, ("mix", ("cymbal", dict(fr=[3200, 4150, 5340, 6890, 8300], dec=20, length=.22, hp=5500, noise=.7)),
                                  ("noise_hit", dict(bp=700, q=1, dec=70, length=.05)), .5)),
        ("CRASH", "CRSH", .5, ("mix", ("cymbal", dict(fr=[2150, 2930, 3870, 4980, 6250, 7700], dec=.85, length=2.6, hp=1800,
                                                      bps=(3800, 6200, 9400), noise=1)), ("noise_hit", dict(hp=3500, dec=1.3,
                                                                                                        length=2.2)), .45)),
        ("RIDE", "RIDE", .42, ("mix", ("cymbal", dict(fr=[2420, 3380, 4610, 6020, 7650], dec=2.8, length=1.9, hp=3000,
                                                      bps=(4500, 7200, 10800), noise=.15, ping=2900)),
                               ("partials", dict(lst=[[2900, .6, 16], [4350, .3, 20]], length=.25)), .5)),
        ("RIDE BELL", "BELL", .5, ("partials", dict(lst=[[910, 1, 4.5], [1460, .7, 5], [2380, .5, 7], [3510, .3, 9], [4860, .15, 12]],
                                                    length=1.4, noise=.15, nbp=5000, nq=1, ndec=40))),
        ("SPLASH", "SPLS", .45, ("cymbal", dict(fr=[3400, 4700, 6100, 7900], dec=5, length=.7, hp=4000, noise=.8))),
        ("SNARE 2", "SNR2", .75, ("partials", dict(lst=[[1100, .6, 60], [420, .5, 40], [2300, .3, 80]], length=.1, noise=.5, nbp=2800,
                                                   nq=1.2, ndec=90)))],
    "SK-ONE": [   # the toy keyboard: through the SK-1's 8 bits at ~9 kHz
        ("PEDAL HAT", "PH", .5, ("crush", ("noise_hit", dict(bp=5200, q=2, dec=30, length=.15)), 6, 9000)),
        ("CRASH", "CRSH", .45, ("crush", ("noise_hit", dict(hp=3000, dec=2.4, length=1.3)), 6, 9000)),
        ("RIDE", "RIDE", .45, ("mix", ("crush", ("noise_hit", dict(bp=4000, q=2.5, dec=4, length=1.0)), 6, 9000),
                               ("crush", ("partials", dict(lst=[[2200, .6, 10], [3300, .3, 14]], length=.3)), 6, 9000), .5)),
        ("RIDE BELL", "BELL", .5, ("crush", ("partials", dict(lst=[[1175, 1, 6], [1765, .6, 7], [2790, .35, 9]], length=.8)), 6, 9000)),
        ("SPLASH", "SPLS", .45, ("crush", ("noise_hit", dict(hp=3600, dec=8, length=.45)), 6, 9000)),
        ("SNARE 2", "SNR2", .7, ("crush", ("snare", dict(f1=240, f2=400, tdec=30, ndec=18, nmix=.7, hp=1500, length=.2)), 6, 9000))],
    "BODY": [
        ("PEDAL HAT", "PH", .45, ("drive", ("metal", dict(dec=34, length=.15, noise=.6, hp=7200)), 1.8)),
        ("CRASH", "CRSH", .46, ("mix", ("drive", ("metal", dict(fr=[365, 548, 731, 1004, 1370, 1735], hp=4200, dec=2.4, length=1.3,
                                                                noise=.6)), 1.8), ("noise_hit", dict(hp=6500, dec=3.2, length=1.1)), .6)),
        ("RIDE", "RIDE", .42, ("drive", ("metal", dict(fr=[488, 671, 850, 1163, 1495, 1912], bp=5200, q=2.4, dec=4.6, length=.9,
                                                       noise=.12)), 1.6)),
        ("RIDE BELL", "BELL", .5, ("drive", ("partials", dict(lst=[[1620, 1, 8], [2430, .6, 10], [3920, .4, 13], [5860, .2, 17]],
                                                             length=.75)), 1.8)),
        ("SPLASH", "SPLS", .43, ("drive", ("noise_hit", dict(hp=5800, dec=8.5, length=.38)), 1.8)),
        ("SNARE 2", "SNR2", .86, ("mix", ("drive", ("snare", dict(f1=262, f2=440, tdec=34, ndec=24, nmix=.5, hp=1800, length=.18)), 2.6),
                                  ("click", dict(hp=2600, length=.02, dec=240, noise=.7)), .6))],
    "ITALO": [
        ("PEDAL HAT", "PH", .44, ("mix", ("metal", dict(dec=27, length=.18, noise=.3, hp=8200)),
                                  ("noise_hit", dict(bp=1200, q=1.2, dec=90, length=.035)), .3)),
        ("CRASH", "CRSH", .48, ("cymbal", dict(fr=[3050, 4080, 5210, 6480, 7950, 9600], dec=1.05, length=2.4, hp=4200,
                                               bps=(6000, 8700, 11800), noise=.95))),
        ("RIDE", "RIDE", .43, ("cymbal", dict(fr=[2780, 3640, 4490, 5620, 6890], dec=2.3, length=1.7, hp=3200, bps=(5000, 7400, 10200),
                                              noise=.22, ping=3750))),
        ("RIDE BELL", "BELL", .5, ("partials", dict(lst=[[1175, 1, 5.5], [1762, .65, 6.5], [2790, .45, 8.5], [3990, .28, 11],
                                                         [5880, .14, 15]], length=1.1, noise=.1, nbp=6000, nq=1, ndec=70))),
        ("SPLASH", "SPLS", .43, ("cymbal", dict(fr=[4400, 5850, 7300, 9100], dec=5.2, length=.6, hp=6200, noise=.8))),
        ("SNARE 2", "SNR2", .85, ("snare", dict(f1=222, f2=372, tdec=22, ndec=8, nmix=.82, hp=2500, length=.4)))],
    "WITCH": [
        ("PEDAL HAT", "PH", .4, ("metal", dict(fr=[310, 456, 558, 789, 815, 1208], dec=38, length=.12, noise=.2, hp=8200))),
        ("CRASH", "CRSH", .46, ("mix", ("cymbal", dict(fr=[1450, 2040, 2760, 3620, 4700, 6050], dec=1.0, length=2.4, hp=1400,
                                                       bps=(2600, 4200, 6400), noise=1)), ("noise_hit", dict(hp=2600, dec=1.6,
                                                                                                          length=2.0)), .4)),
        ("RIDE", "RIDE", .4, ("crush", ("partials", dict(lst=[[1330, .7, 3.4], [1985, .6, 3.8], [2870, .5, 4.4], [4120, .35, 5.2]],
                                                         length=1.3, noise=.2, nbp=3600, nq=1.2, ndec=5)), 7, 15000)),
        ("RIDE BELL", "BELL", .5, ("partials", dict(lst=[[392, 1, 2.6], [622, .7, 3], [932, .5, 3.6], [1480, .35, 4.8], [2350, .2, 7]],
                                                    length=1.7))),
        ("SPLASH", "SPLS", .42, ("crush", ("noise_hit", dict(hp=3200, dec=6, length=.5)), 6, 11000)),
        ("SNARE 2", "SNR2", .85, ("drive", ("snare", dict(f1=172, f2=290, tdec=20, ndec=17, nmix=.7, bp=2100, length=.26)), 2.2))],
}
for _k in PIECES:
    EXTRA_DEFS[_k] = EXTRA_DEFS[_k] + PIECES[_k]
# (Dec 27, the user: "are we missing rim shots, cowbells, and claves on all the kits?") every kit's CLAVE, RIM and COWBELL:
# keys 24, 25, 26 (the notes 75, 76, 67). A kit that has one already (a signature hit, one of its 8) gets its partner at
# another pitch, named so. No rooms or stutters (those need the track's echo line); each in its kit's character
PERC = {
    "ANALOG 80": [   # the 808's: its clave and cowbell are signature hits, so their low partners
        ("LOW CLAVE", "LCLV", .6, ("partials", dict(lst=[[1840, 1, 24], [4880, .14, 55]], length=.17, noise=.2, nbp=2300, nq=1.5,
                                                    ndec=300))),
        ("RIMSHOT", "RIM", .62, ("drive", ("partials", dict(lst=[[1667, .9, 75], [455, .8, 60], [3330, .15, 95]], length=.09,
                                                            noise=.3, nbp=2800, nq=1, ndec=160)), 2.2)),
        ("LOW COWBELL", "LCOW", .55, ("drive", ("partials", dict(lst=[[405, 1, 6.5], [600, .85, 7], [1215, .32, 10], [1800, .25, 10.5],
                                                                      [2025, .1, 13]], length=.65, noise=.15, nbp=2000, nq=1.2,
                                                                 ndec=90)), 1.6))],
    "RHYTHM 78": [
        ("LOW CLAVE", "LCLV", .55, ("partials", dict(lst=[[1750, 1, 32], [3520, .12, 60]], length=.13))),
        ("RIMSHOT", "RIM", .55, ("partials", dict(lst=[[1900, 1, 85], [760, .55, 70], [3150, .2, 110]], length=.07, noise=.35,
                                                  nbp=3600, nq=1.4, ndec=200))),
        ("LOW COWBELL", "LCOW", .5, ("drive", ("partials", dict(lst=[[560, 1, 11], [770, .85, 11], [1680, .3, 15], [2310, .18, 16]],
                                                                length=.36)), 1.5))],
    "ELECTRO 09": [   # RIMSHOT is a signature hit
        ("CLAVE", "CLAV", .58, ("partials", dict(lst=[[2600, 1, 34], [5230, .2, 60]], length=.12, noise=.25, nbp=5000, nq=1.2,
                                                 ndec=320))),
        ("CROSS STICK", "XSTK", .6, ("partials", dict(lst=[[410, 1, 52], [980, .7, 60], [2150, .4, 80]], length=.11, noise=.5,
                                                      nbp=1900, nq=1, ndec=120))),
        ("COWBELL", "COWB", .55, ("drive", ("partials", dict(lst=[[587, 1, 12], [845, .9, 12], [1761, .35, 17], [2535, .25, 18]],
                                                             length=.34, noise=.2, nbp=3400, nq=1.2, ndec=130)), 1.9))],
    "NEON 84": [   # a LinnDrum / Simmons shine
        ("CLAVE", "CLAV", .58, ("partials", dict(lst=[[2280, 1, 26], [4570, .22, 42], [1140, .1, 40]], length=.16, noise=.25, nbp=4200,
                                                 nq=1.2, ndec=240))),
        ("RIMSHOT", "RIM", .7, ("drive", ("partials", dict(lst=[[345, .9, 26], [1020, .8, 45], [1780, .6, 60], [2890, .3, 80]],
                                                           length=.17, noise=.6, nbp=2700, nq=.8, ndec=70)), 2)),
        ("COWBELL", "COWB", .55, ("drive", ("partials", dict(lst=[[652, 1, 8], [979, .9, 8.5], [1956, .4, 12], [2937, .3, 13],
                                                                  [3912, .15, 16]], length=.5, noise=.3, nbp=3600, nq=1.1, ndec=100)),
                                  1.8))],
    "COLD MACHINE": [   # DRIVEN RIM is a signature hit
        ("CLAVE", "CLAV", .55, ("drive", ("partials", dict(lst=[[1980, 1, 40], [2093, .7, 42], [5270, .25, 70]], length=.11)), 2.6)),
        ("TIGHT RIM", "TRIM", .55, ("drive", ("partials", dict(lst=[[1310, 1, 110], [2470, .7, 130], [530, .5, 90]], length=.055,
                                                               noise=.6, nbp=3800, nq=.9, ndec=220)), 2.8)),
        ("COWBELL", "COWB", .55, ("drive", ("partials", dict(lst=[[468, 1, 10], [713, .9, 10.5], [1404, .45, 14], [2191, .35, 16],
                                                                  [3307, .2, 20]], length=.4, noise=.25, nbp=2500, nq=1, ndec=90)),
                                  3.2))],
    "GLITCH POP": [
        ("CLAVE", "CLAV", .5, ("crush", ("partials", dict(lst=[[2960, 1, 42], [5930, .25, 70]], length=.09)), 6, 16000)),
        ("RIM", "RIM", .5, ("mix", ("click", dict(hp=2600, length=.02, dec=260, noise=.4)),
                            ("partials", dict(lst=[[890, 1, 90], [1720, .6, 110]], length=.07)), .9)),
        ("COWBELL", "COWB", .5, ("crush", ("partials", dict(lst=[[740, 1, 15], [1110, .85, 16], [2220, .35, 22]], length=.24)), 5,
                                 11000))],
    "MICRO CUTS": [
        ("CLAVE", "CLAV", .45, ("partials", dict(lst=[[3300, 1, 75], [4950, .3, 100]], length=.055))),
        ("RIM", "RIM", .5, ("partials", dict(lst=[[1480, 1, 170], [620, .7, 130]], length=.04, noise=.7, nbp=5200, nq=1, ndec=420))),
        ("COWBELL", "COWB", .48, ("crush", ("partials", dict(lst=[[880, 1, 26], [1318, .85, 28], [2640, .3, 40]], length=.13)), 6,
                                  14000))],
    "INDUSTRIAL": [
        ("CLAVE", "CLAV", .6, ("drive", ("partials", dict(lst=[[1420, 1, 26], [2310, .7, 32], [3790, .4, 45]], length=.16, noise=.4,
                                                          nbp=3000, nq=.9, ndec=160)), 3)),
        ("RIMSHOT", "RIM", .75, ("mix", ("drive", ("partials", dict(lst=[[395, 1, 34], [1130, .8, 48], [1870, .6, 60]], length=.15,
                                                                    noise=.7, nbp=2100, nq=.7, ndec=80)), 4),
                                 ("click", dict(hp=1500, length=.02, dec=250, noise=.6)), .5)),
        ("COWBELL", "COWB", .65, ("drive", ("partials", dict(lst=[[331, 1, 6], [507, .9, 6.5], [1013, .55, 9], [1689, .4, 11],
                                                                  [2740, .25, 14]], length=.6, noise=.5, nbp=1800, nq=.8, ndec=60)),
                                  4))],
    "ACOUSTIC": [   # wood and steel; the cross stick is one of its 8, the cowbell a signature hit
        ("CLAVE", "CLAV", .58, ("partials", dict(lst=[[2520, 1, 30], [2536, .3, 26], [6900, .12, 75]], length=.16, noise=.3, nbp=3400,
                                                 nq=1.2, ndec=380))),
        ("RIMSHOT", "RIM", .78, ("drive", ("partials", dict(lst=[[212, .9, 20], [436, .7, 26], [905, .7, 34], [1640, .55, 44],
                                                                 [2780, .3, 60]], length=.24, noise=.8, nbp=3300, nq=.6, ndec=34)),
                                 1.6)),
        ("LOW COWBELL", "LCOW", .5, ("partials", dict(lst=[[388, 1, 8], [586, .8, 9], [1170, .3, 14], [1760, .18, 18]], length=.55,
                                                      noise=.35, nbp=1500, nq=1.4, ndec=100)))],
    "BODY": [
        ("CLAVE", "CLAV", .58, ("drive", ("partials", dict(lst=[[2120, 1, 34], [3180, .4, 46]], length=.12, noise=.3, nbp=4000, nq=1,
                                                           ndec=260)), 2)),
        ("RIMSHOT", "RIM", .72, ("drive", ("partials", dict(lst=[[520, 1, 48], [1240, .8, 60], [2360, .5, 80]], length=.12, noise=.6,
                                                            nbp=2600, nq=.8, ndec=110)), 3)),
        ("COWBELL", "COWB", .6, ("drive", ("partials", dict(lst=[[523, 1, 13], [784, .9, 13.5], [1568, .45, 18], [2352, .3, 20]],
                                                            length=.3, noise=.3, nbp=2700, nq=1, ndec=110)), 2.8))],
    "ITALO": [   # its COWBELL (587) is a signature hit: this one a fourth up, for the two-note riffs
        ("CLAVE", "CLAV", .56, ("partials", dict(lst=[[2490, 1, 28], [4980, .18, 48]], length=.15, noise=.2, nbp=4500, nq=1.2,
                                                 ndec=300))),
        ("RIMSHOT", "RIM", .65, ("drive", ("partials", dict(lst=[[620, .9, 52], [1690, .8, 68], [2980, .3, 90]], length=.11,
                                                            noise=.4, nbp=3300, nq=1, ndec=130)), 1.8)),
        ("HI COWBELL", "HCOW", .52, ("drive", ("partials", dict(lst=[[783, 1, 9.5], [1174, .9, 10], [2348, .35, 14], [3521, .22, 16]],
                                                                length=.42, noise=.2, nbp=3900, nq=1.2, ndec=110)), 1.5))],
    "WITCH": [   # slowed down; LOW COWBELL is a signature hit
        ("CLAVE", "CLAV", .55, ("crush", ("partials", dict(lst=[[1190, 1, 14], [2390, .25, 24]], length=.28)), 7, 11000)),
        ("RIMSHOT", "RIM", .7, ("drive", ("partials", dict(lst=[[262, 1, 22], [830, .7, 34], [1390, .45, 46]], length=.2, noise=.5,
                                                           nbp=1700, nq=.8, ndec=60)), 2.6)),
        ("COWBELL", "COWB", .55, ("crush", ("drive", ("partials", dict(lst=[[545, 1, 6], [808, .85, 6.5], [1616, .35, 9]], length=.7,
                                                                       noise=.15, nbp=2400, nq=1.2, ndec=80)), 2), 7, 12000))],
    "SK-ONE": [   # the SK-1's 8 bits at ~9 kHz; its CLAVE is one of its 8
        ("LOW CLAVE", "LCLV", .55, ("crush", ("partials", dict(lst=[[1500, 1, 26], [3000, .2, 45]], length=.16)), 7, 9000)),
        ("RIM", "RIM", .55, ("crush", ("partials", dict(lst=[[480, 1, 60], [1650, .7, 80]], length=.1, noise=.5, nbp=2500, nq=1,
                                                        ndec=150)), 6, 9000)),
        ("COWBELL", "COWB", .55, ("crush", ("partials", dict(lst=[[560, 1, 10], [835, .85, 11], [1680, .3, 15]], length=.4)), 6, 9000))],
}
for _k in PERC:
    assert len(PERC[_k]) == 3
    EXTRA_DEFS[_k] = EXTRA_DEFS[_k] + PERC[_k]
EXTRA_KITS = ["ANALOG 80", "RHYTHM 78", "ELECTRO 09", "NEON 84", "COLD MACHINE", "GLITCH POP", "MICRO CUTS", "INDUSTRIAL",
              "ACOUSTIC", "BODY", "ITALO", "WITCH", "SK-ONE"]   # (gen_kv_tables.py's kit order, SK-ONE last)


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


# the prototype's checksums (Chrome, Nov 25 2026): per drum samples, sum, sum of squares, sum of |x|, x[100]. (Dec 17, drums
# round 2: NEON 84 and COLD MACHINE whole, ACOUSTIC's and INDUSTRIAL's kick and snare are this file's own, designed here first;
# ported to the prototype's kits.js the same day: 72 of 72 drums match it)
CHECK = {
    "ANALOG 80": [[44100, 56.954795639, 3974.085607117, 9684.807936354, 0.9243652820587158], [15434, 6.776126656, 149.955666552, 794.978114764, -0.4202367067337036], [4410, 0.000002421, 7.603339321, 83.460100856, -0.00952208787202835], [22050, -0.000014849, 56.078142528, 653.116417571, -0.009662997908890247], [57330, 0.000021092, 213.383080818, 2224.78936085, -0.11388160288333893], [26460, 50.13594586, 1360.131107142, 3913.318885678, 0.8399430513381958], [22050, 30.477365461, 1026.362344327, 3137.925442818, 0.3764747083187103], [15434, -6.456962158, 119.444164581, 686.095923561, -0.3168109953403473]],
    "RHYTHM 78": [[15434, 37.886195731, 1256.030507641, 3039.113609829, 0.5234352946281433], [15434, 6.162100165, 71.010007036, 425.283984586, -0.24482446908950806], [3969, 0.000872735, 16.201207239, 126.168562775, 0.23005519807338715], [17640, 0.000615533, 64.223734684, 622.911215252, 0.20616908371448517], [44100, -0.0000033, 176.963682846, 1768.355715654, 0.21410565078258514], [13230, 24.797308053, 519.445729226, 1603.41464771, -0.10689425468444824], [11025, 14.725107198, 396.338748524, 1305.607936841, -0.6673450469970703], [4410, 1.691242379, 90.833168645, 375.470874856, -0.5428735017776489]],
    "ELECTRO 09": [[22050, 34.438522269, 2042.922842489, 4827.276474226, -0.01501564122736454], [15434, 3.976003681, 292.153199724, 1336.578325263, -0.5039269328117371], [4410, 0.000007913, 22.937953913, 169.713193945, 0.03002060204744339], [24255, -0.00001198, 131.45366527, 1162.99188694, -0.034801531583070755], [70560, -4.29e-7, 292.403673164, 3047.214733395, -0.12925221025943756], [22050, 36.607312566, 920.541718535, 2970.006997363, 0.6520736217498779], [19845, 22.914461603, 718.982320228, 2463.007524552, -0.08815161138772964], [15434, -4.560953755, 102.908436538, 643.044464053, -0.2303617298603058]],
    "NEON 84": [[33075,38.414992851,5544.20463634,11063.23639391,0.7102515697479248],[17199,9.134337851,327.666644312,1525.059702729,-0.1057126596570015],[3528,-6.848e-06,13.498292187,112.731058001,0.05010577663779259],[22050,2.601e-06,91.699109716,898.739343252,-0.021139947697520256],[79380,-1.578e-06,283.253776342,3161.928453682,0.04536622017621994],[41895,22.554717645,1591.76439254,5787.262826031,-0.08941148221492767],[35280,14.517738554,1200.068253102,4676.513105022,-0.5223200917243958],[14112,-4.607864446,315.773550104,1593.170850969,-0.2303617298603058]],
    "COLD MACHINE": [[16758,49.149410508,3345.402898711,6112.261878446,0.7011750936508179],[11907,9.119977801,188.485820003,806.310966899,-0.2897322475910187],[2205,3.5789e-05,7.338341827,69.199165535,0.05007351189851761],[14994,1.0051e-05,54.292486797,543.196669773,0.008900705724954605],[14112,-0.011748354,40.403596594,379.313962735,-0.10827047377824783],[17640,23.74443343,636.563071179,2230.320818282,0.13402654230594635],[15434,15.725508528,480.848383764,1829.540369244,-0.5388603806495667],[7497,-4.21271384,190.774275232,821.998139477,-0.21473360061645508]],
    "ACOUSTIC": [[30869,106.597899688,1217.211632563,3813.437630665,0.8169293999671936],[22491,29.482792252,164.825917528,868.475101563,-0.08238589763641357],[6174,-3.0105e-05,25.171814258,190.198236077,-0.1820492148399353],[30869,-4.476e-06,95.049709982,956.769536264,-0.17007870972156525],[66150,-8.05e-07,75.390533421,1046.793855224,-0.11183255910873413],[35280,53.462163109,937.529324449,3517.287495412,0.7323731184005737],[26460,31.307225364,729.945722217,2808.690438959,0.26038217544555664],[5292,5.785386503,35.069211633,195.680651227,-0.05174915865063667]],
    "GLITCH POP": [[19845,61.235034814,3063.292943461,5997.052801774,0.9557615518569946],[13230,4.356789428,131.342764175,849.745458897,0.26152461767196655],[882,0.000067278,0.831145884,7.714156072,-0.023106761276721954],[6174,0.007294887,42.075073127,313.967147383,-0.028059782460331917],[19845,3.758978631,12.334266082,35.625448135,0],[2646,5.458657717,62.917315927,275.267340501,-0.37502196431159973],[3528,-0.210276234,132.526679757,535.459214738,0.23485030233860016],[3528,72.021950737,59.948005418,247.046803869,0]],
    "MICRO CUTS": [[15434,42.90423938,2774.354464854,5100.971536552,0.7169613242149353],[11025,29.109375,407.498291016,1227.515625,-0.75],[529,0.000045682,0.451389236,2.532699389,-0.0033545182086527348],[3175,-0.005392488,27.963374464,166.416708008,0.21139125525951385],[13230,11.407903528,111.291282331,799.659747601,-0.36250001192092896],[4410,53.230115665,384.569701838,1033.677628385,0.6569370627403259],[1323,1.225501896,72.350901224,274.941994464,0.392757773399353],[1102,0.906798058,23.697043559,112.726035032,-0.17558062076568604]],
    "INDUSTRIAL": [[27342,21.077758528,6364.733858717,11404.987271497,0.5920630097389221],[22050,16.255178973,1448.585590396,4005.83471811,-0.5465767979621887],[2646,-19.03125,52.532226563,228.21875,0.4375],[17640,-2.306264173,298.694020689,1519.699251064,-0.30945298075675964],[26460,-14.115541096,295.120713272,1595.337703123,0.11838772892951965],[22050,51.391916774,3374.275383854,6163.15521623,0.8319535851478577],[15434,14.022082873,647.910500356,2108.728602012,-0.43733498454093933],[30869,49.470095176,2621.810164694,6822.537909583,0.6356802582740784]],
}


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
