#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK: the firmware's SK voices (tests/sk_test.c's renders) measured against the prototype's sound
(tools/sk_ref.py's), each drum:
  level      peak and RMS, dB from the reference (the voice runs 6 dB under the reference, HEADROOM: taken out)
  bands      energy per 2 kHz band (0..20 kHz), dB from the reference: the largest gap among the bands within 30 dB
             of the loudest, and the mean gap weighted by energy (the measure SK-ONE was matched with)
  envelope   RMS in 10 ms frames, the largest gap in dB among the frames within 30 dB of the loudest
  waveform   correlation (for the drums without noise it should be near 1; with noise it cannot be)

  tools/sk_compare.py DIR      (DIR holds sk_ref_<n>.f32 and sk_c_<n>.f32)
"""
import cmath
import math
import struct
import sys
from pathlib import Path

NAMES = ["KICK", "SNARE", "CL HAT", "OP HAT", "CYMBAL", "LOW TOM", "HI TOM", "CLAVE"]
SR, HEADROOM = 44100, 0.7071   # (tools/gen_sk_tables.py HEADROOM)
NOISY = {1, 2, 3, 4}


def load(p):
    b = Path(p).read_bytes()
    return list(struct.unpack(f"<{len(b) // 4}f", b))


def fft(x):
    n = len(x)
    if n == 1:
        return x
    ev, od = fft(x[0::2]), fft(x[1::2])
    t = [cmath.exp(-2j * math.pi * k / n) * od[k] for k in range(n // 2)]
    return [ev[k] + t[k] for k in range(n // 2)] + [ev[k] - t[k] for k in range(n // 2)]


def bands(x):
    n = 1
    while n < len(x):
        n *= 2
    X = fft([complex(v) for v in x] + [0j] * (n - len(x)))
    e = [0.0] * 10
    for k in range(1, n // 2):
        f = k * SR / n
        if f < 20000:
            e[int(f // 2000)] += abs(X[k]) ** 2
    return e


def db(a, b):
    return 10 * math.log10(max(a, 1e-30) / max(b, 1e-30))


def frames(x, w=441):
    return [sum(v * v for v in x[i:i + w]) / w for i in range(0, len(x) - w + 1, w)]


def measure(r, c):
    """(peak, RMS, band max, band mean, envelope max, correlation) of c against r, in dB"""
    n = min(len(r), len(c))
    r, c = r[:n], c[:n]
    pk = db(max(abs(v) for v in c) ** 2, max(abs(v) for v in r) ** 2)
    rms = db(sum(v * v for v in c), sum(v * v for v in r))
    br, bc = bands(r), bands(c)
    top = max(br)
    gaps = [(abs(db(bc[k], br[k])), br[k]) for k in range(10) if br[k] > top * 1e-3]
    bmax = max(g for g, _ in gaps)
    bmean = sum(g * e for g, e in gaps) / sum(e for _, e in gaps)
    fr, fc = frames(r), frames(c)
    ftop = max(fr)
    emax = max(abs(db(fc[k], fr[k])) for k in range(len(fr)) if fr[k] > ftop * 1e-3)
    num = sum(a * b for a, b in zip(r, c))
    corr = num / math.sqrt(sum(a * a for a in r) * sum(b * b for b in c))
    return pk, rms, bmax, bmean, emax, corr


def kits(d):
    """the other kits (tests/sk_test.c kv_c_*, tools/kits_ref.py kit_*): looser, every drum within 1 dB (RMS, mean band
    gap) and 3 dB (envelope)"""
    import kits_ref
    bad = []
    print(f"{'kit drum':22} {'peak dB':>8} {'RMS dB':>7} {'band max':>9} {'band mean':>10} {'env max':>8} {'corr':>6}")
    todo = [(kit, lane, f"kit_{kits_ref.slug(kit)}_{lane}", f"kv_c_{kits_ref.slug(kit)}_{lane}")
            for kit in kits_ref.KIT_DEFS for lane in range(8)]
    todo += [(kit, f"x{j}", f"kitx_{kits_ref.slug(kit)}_{j}", f"kvx_c_{kits_ref.slug(kit)}_{j}")   # (Dec 15: the signature hits)
             for kit in kits_ref.EXTRA_KITS for j in range(len(kits_ref.EXTRA_DEFS[kit]))]
    for kit, lane, rf, cf in todo:
        if True:
            r = [v * HEADROOM for v in load(d / f"{rf}.f32")]
            c = load(d / f"{cf}.f32")
            pk, rms, bmax, bmean, emax, corr = measure(r, c)
            # glitches (Nov 26: a sweep's envelope crossed below 0 and crackled; levels and bands did not show it): no
            # jump from one sample to the next much bigger than the prototype's own biggest
            jr = max(abs(r[i] - r[i - 1]) for i in range(1, len(r)))
            jc = max(abs(c[i] - c[i - 1]) for i in range(1, min(len(c), len(r))))
            if abs(rms) > 1 or bmean > 1 or emax > 3 or jc > jr * 1.5 + .02:
                bad.append(f"{kit} {lane}" + (f" (a jump {jc:.3f}, the prototype's {jr:.3f})" if jc > jr * 1.5 + .02 else ""))
            print(f"{kit[:14] + ' ' + str(lane):22} {pk:+8.2f} {rms:+7.2f} {bmax:9.2f} {bmean:10.2f} {emax:8.2f} {corr:6.3f}")
    if bad:
        print("sk_compare kits: FAIL: " + ", ".join(bad))
        sys.exit(1)
    print("sk_compare kits: every drum within 1 dB (RMS, mean band gap) and 3 dB (envelope) of the prototype, no glitch: ok")


def main():
    if len(sys.argv) > 2 and sys.argv[1] == "--kits":
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        return kits(Path(sys.argv[2]))
    d = Path(sys.argv[1])
    worst, bad = 0.0, []
    print(f"{'drum':8} {'peak dB':>8} {'RMS dB':>7} {'band max':>9} {'band mean':>10} {'env max':>8} {'corr':>6}")
    for i, name in enumerate(NAMES):
        r = [v * HEADROOM for v in load(d / f"sk_ref_{i}.f32")]
        c = load(d / f"sk_c_{i}.f32")
        n = min(len(r), len(c))
        r, c = r[:n], c[:n]
        pk = db(max(abs(v) for v in c) ** 2, max(abs(v) for v in r) ** 2)
        rms = db(sum(v * v for v in c), sum(v * v for v in r))
        br, bc = bands(r), bands(c)
        top = max(br)
        gaps = [(abs(db(bc[k], br[k])), br[k]) for k in range(10) if br[k] > top * 1e-3]
        bmax = max(g for g, _ in gaps)
        bmean = sum(g * e for g, e in gaps) / sum(e for _, e in gaps)
        fr, fc = frames(r), frames(c)
        ftop = max(fr)
        emax = max(abs(db(fc[k], fr[k])) for k in range(len(fr)) if fr[k] > ftop * 1e-3)
        num = sum(a * b for a, b in zip(r, c))
        corr = num / math.sqrt(sum(a * a for a in r) * sum(b * b for b in c))
        worst = max(worst, bmean)
        if abs(rms) > .5 or bmean > .5 or emax > 1.5:
            bad.append(name)
        print(f"{name:8} {pk:+8.2f} {rms:+7.2f} {bmax:9.2f} {bmean:10.2f} {emax:8.2f} {corr:6.3f}"
              + ("  (noise)" if i in NOISY else ""))
    print(f"largest mean band gap: {worst:.2f} dB")
    if bad:
        print("sk_compare: FAIL: " + ", ".join(bad))
        sys.exit(1)
    print("sk_compare: every drum within 0.5 dB (RMS, mean band gap) and 1.5 dB (envelope) of the prototype: ok")


if __name__ == "__main__":
    main()
