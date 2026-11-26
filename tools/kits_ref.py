#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK: the other kits' reference sound, a line-for-line port of the browser prototype's kits (fm1-sk/prototype/
kits.js: its drum functions and the kits made of them; SK-ONE CRUNCH: v5_template.html's crunch and KITLP) at 44.1 kHz,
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


def mix(a, b, gb=1):
    n = max(len(a), len(b))
    return [f32((a[i] if i < len(a) else 0) + (b[i] if i < len(b) else 0) * gb) for i in range(n)]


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
    "NEON 84": [
        (1, ("kick", dict(f=52, f0=170, k=32, dec=4.5, length=.6, click=.35, drive=1.6))),
        (.85, ("snare", dict(f1=200, f2=340, tdec=18, ndec=30, nmix=.65, bp=2600, gate=.22, length=.3))),
        (.5, ("metal", dict(dec=60, length=.08, noise=.4, hp=9500))), (.45, ("metal", dict(dec=7, length=.45, noise=.4, hp=8000))),
        (.4, ("noise_hit", dict(hp=5000, dec=1.8, length=1.4))),
        (.85, ("tone", dict(f=110, f0=240, k=6, dec=3.6, length=.8, noise=.35, ndec=90))),
        (.8, ("tone", dict(f=170, f0=360, k=6, dec=4, length=.7, noise=.35, ndec=90))),
        (.8, ("clap", dict(bursts=4, gate=.2, length=.3)))],
    "COLD MACHINE": [
        (1, ("kick", dict(f=60, f0=150, k=48, dec=10, length=.3, click=.4, drive=1.3))),
        (.85, ("room", ("snare", dict(f1=195, f2=325, tdec=22, ndec=30, nmix=.7, bp=3000, gate=.13, length=.2)), dict(mix=.3, lp=6000))),
        (.45, ("metal", dict(dec=75, length=.06, noise=.3, hp=9500))), (.42, ("metal", dict(dec=11, length=.32, noise=.3, hp=8500))),
        (.5, ("mix", ("metal", dict(bp=8200, q=2.5, dec=13, length=.32, noise=.5)), ("shaker", dict(bp=7000, att=.003, dec=28, length=.16)), .7)),
        (.85, ("tone", dict(f=98, f0=190, k=10, dec=9, length=.4, noise=.3, ndec=80))),
        (.8, ("tone", dict(f=150, f0=280, k=10, dec=10, length=.35, noise=.3, ndec=80))),
        (.8, ("clap", dict(bursts=4, gate=.12, length=.22, bp=1300, q=1.8)))],
}
BLOCKS = {"kick": kick, "tone": tone, "snare": snare, "metal": metal, "noise_hit": noise_hit, "clap": clap, "shaker": shaker}


def render(rec):
    """a recipe, before its kit's level (norm)"""
    if rec[0] == "room":
        return room(render(rec[1]), **rec[2])
    if rec[0] == "mix":
        return mix(render(rec[1]), render(rec[2]), rec[3])
    return BLOCKS[rec[0]](**rec[1])


KITS = {k: (lambda d=d: [norm(render(r), pk) for pk, r in d]) for k, d in KIT_DEFS.items()}


def kitlp(x, f):
    """v5_template.html KITLP: two passes of a Butterworth low-pass (RBJ, Q .7071), coefficients over a0"""
    y = x
    for _ in range(2):
        w = 2 * math.pi * f / SR
        c, al = math.cos(w), math.sin(w) / (2 * .7071)
        a0 = 1 + al
        b0, b1, a1, a2 = (1 - c) / 2 / a0, (1 - c) / a0, -2 * c / a0, (1 - al) / a0
        o = [0.0] * len(y)
        x1 = x2 = y1 = y2 = 0.0
        for i, yi in enumerate(y):
            v = b0 * yi + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2
            x2, x1, y2, y1 = x1, yi, y1, v
            o[i] = f32(v)
        y = o
    return y


def crunch(x):
    """v5_template.html crunch at 44.1 kHz: the SK-1's sampler, 9380 Hz and 8 bits (from the drum's own peak)"""
    R = 9380
    n = math.floor(len(x) * R / SR)
    pk = max(abs(v) for v in x)
    lp = kitlp(x, R * .45)
    q = [0.0] * n
    for i in range(n):
        p = i * SR / R
        k = math.floor(p)
        fr = p - k
        a = lp[k] if k < len(lp) else 0
        b = lp[k + 1] if k + 1 < len(lp) else 0
        v = a + (b - a) * fr
        q[i] = f32(sk_ref.js_round(max(-1, min(1, v / pk)) * 127) / 127 * pk)
    return [q[min(n - 1, math.floor(i * R / SR))] for i in range(math.floor(n * SR / R))]


def all_kits():
    out = {k: f() for k, f in KITS.items()}
    out["SK-ONE CRUNCH"] = [crunch(x) for x in sk_ref.sk_style()[0]]
    return out


# the prototype's checksums (Chrome, Nov 25 2026): per drum samples, sum, sum of squares, sum of |x|, x[100]
CHECK = {
    "ANALOG 80": [[44100, 56.954795639, 3974.085607117, 9684.807936354, 0.9243652820587158], [15434, 6.776126656, 149.955666552, 794.978114764, -0.4202367067337036], [4410, 0.000002421, 7.603339321, 83.460100856, -0.00952208787202835], [22050, -0.000014849, 56.078142528, 653.116417571, -0.009662997908890247], [57330, 0.000021092, 213.383080818, 2224.78936085, -0.11388160288333893], [26460, 50.13594586, 1360.131107142, 3913.318885678, 0.8399430513381958], [22050, 30.477365461, 1026.362344327, 3137.925442818, 0.3764747083187103], [15434, -6.456962158, 119.444164581, 686.095923561, -0.3168109953403473]],
    "RHYTHM 78": [[15434, 37.886195731, 1256.030507641, 3039.113609829, 0.5234352946281433], [15434, 6.162100165, 71.010007036, 425.283984586, -0.24482446908950806], [3969, 0.000872735, 16.201207239, 126.168562775, 0.23005519807338715], [17640, 0.000615533, 64.223734684, 622.911215252, 0.20616908371448517], [44100, -0.0000033, 176.963682846, 1768.355715654, 0.21410565078258514], [13230, 24.797308053, 519.445729226, 1603.41464771, -0.10689425468444824], [11025, 14.725107198, 396.338748524, 1305.607936841, -0.6673450469970703], [4410, 1.691242379, 90.833168645, 375.470874856, -0.5428735017776489]],
    "ELECTRO 09": [[22050, 34.438522269, 2042.922842489, 4827.276474226, -0.01501564122736454], [15434, 3.976003681, 292.153199724, 1336.578325263, -0.5039269328117371], [4410, 0.000007913, 22.937953913, 169.713193945, 0.03002060204744339], [24255, -0.00001198, 131.45366527, 1162.99188694, -0.034801531583070755], [70560, -4.29e-7, 292.403673164, 3047.214733395, -0.12925221025943756], [22050, 36.607312566, 920.541718535, 2970.006997363, 0.6520736217498779], [19845, 22.914461603, 718.982320228, 2463.007524552, -0.08815161138772964], [15434, -4.560953755, 102.908436538, 643.044464053, -0.2303617298603058]],
    "NEON 84": [[26460, 53.324994485, 4359.992053153, 8363.812116082, 0.7461380958557129], [13230, 9.359898667, 232.824385186, 1222.927431706, -0.18331055343151093], [3528, -0.000006123, 12.059819622, 106.859249041, 0.04575107619166374], [19845, -0.000007589, 73.111391402, 747.274041235, -0.03221464902162552], [61739, 0.000037983, 300.500691575, 2880.773778842, 0.23690909147262573], [35280, 19.840878307, 1359.33704214, 4898.549143851, -0.15425661206245422], [30869, 12.358729587, 1050.029225428, 4064.764889168, -0.5130659341812134], [13230, -5.205801478, 236.315096538, 1268.995869513, -0.25360754132270813]],
    "COLD MACHINE": [[13230, 52.096562184, 1600.814963209, 3402.443535128, 0.7949936389923096], [12789, 12.086595358, 180.39058143, 859.942017008, -0.24491199851036072], [2646, -0.000016546, 6.953887842, 72.226342973, 0.03494343161582947], [14112, -0.000018427, 45.536588282, 475.433012607, -0.007799286395311356], [14112, -0.011748354, 40.403596594, 379.313962735, -0.10827047377824783], [17640, 25.78884427, 572.031154453, 2066.1269502, 0.3099914789199829], [15434, 17.00750243, 472.42986661, 1776.479035446, -0.45160868763923645], [9702, -4.000450913, 176.610765881, 904.025127699, -0.19577442109584808]],
    "SK-ONE CRUNCH": [[1805, 44.738267139, 47.986751344, 193.29117872, 0.6166929006576538], [2689, 99.353702656, 84.176930247, 329.386781899, 0.15574803948402405], [2468, 44.469291676, 20.386294485, 137.200000412, 0.19842520356178284], [8641, -0.026456741, 4.764013669, 130.074325598, -0.04629921168088913], [11509, 1.110551329, 4.034879295, 144.494328183, 0.09685039520263672], [4231, 11.467086918, 133.962489427, 479.508653032, 0.030236219987273216], [2905, 82.961571231, 53.45730021, 263.158100661, 0.43653541803359985], [3126, 1.415433149, 22.904504969, 192.423937673, -0.29543307423591614]],
}


def slug(name):
    return name.lower().replace(" ", "_").replace("-", "_")


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    bad = 0
    for kit, drums in all_kits().items():
        for lane, y in enumerate(drums):
            s, s2, a = sum(y), sum(v * v for v in y), sum(abs(v) for v in y)
            n, cs, cs2, ca, c100 = CHECK[kit][lane]
            ok = (len(y) == n and abs(s - cs) < 1e-4 and abs(s2 - cs2) < 1e-4 and abs(a - ca) < 1e-4
                  and y[100] == f32(c100))
            bad += not ok
            if not ok:
                print(f"{kit} {lane}: n {len(y)}/{n} sum {s:.9f}/{cs} sumsq {s2:.9f}/{cs2} sumabs {a:.9f}/{ca} "
                      f"x100 {y[100]}/{c100}: DIFFERS from the prototype")
            if out:
                out.mkdir(parents=True, exist_ok=True)
                (out / f"kit_{slug(kit)}_{lane}.f32").write_bytes(struct.pack(f"<{len(y)}f", *y))
    print(f"kits_ref: {sum(len(v) for v in CHECK.values()) - bad} of {sum(len(v) for v in CHECK.values())} drums "
          "match the prototype")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
