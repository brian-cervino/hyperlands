#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK (Off World): the firmware's circuit bends (tests/bend_test.c's renders, bend_c_<mode>.f32) measured
against the prototype's (tools/bend_ref.py's, bend_ref_<mode>.f32), each over the same test loop:
  level      RMS, dB from the prototype
  bands      energy per 2 kHz band (0..10 kHz; the replaying bends keep 22.05 kHz audio, as decided), averaged over
             8 frames of 4096: the mean gap weighted by energy
  envelope   RMS in 50 ms frames: the 90th percentile of the gaps among the frames within 30 dB of the loudest (the
             bends that decide at random land their events a sample or so apart from the prototype's)
  steps      the largest sample-to-sample step against the prototype's (a click the prototype does not have)

  tools/bend_compare.py DIR
"""
import cmath
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bend_ref  # noqa: E402

TOL_LEVEL, TOL_BAND, TOL_ENV, TOL_STEP = 1.5, 2.0, 4.0, 1.3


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
    N, F = 4096, 8
    e = [0.0] * 5
    for f in range(F):
        o = (len(x) - N) * f // (F - 1)
        w = [x[o + i] * (0.5 - 0.5 * math.cos(2 * math.pi * i / N)) for i in range(N)]
        X = fft(w)
        for k in range(1, N // 2):
            b = int(k * bend_ref.SR / N // 2000)
            if b < 5:
                e[b] += abs(X[k]) ** 2
    return e


def db(a, b):
    return 10 * math.log10((a + 1e-20) / (b + 1e-20))


def env(x):
    n = int(bend_ref.SR * .05)
    return [sum(v * v for v in x[i:i + n]) / n for i in range(0, len(x) - n, n)]


def main():
    d = Path(sys.argv[1])
    bad = 0
    print(f"{'bend':10} {'level':>7} {'bands':>7} {'env90':>7} {'step':>12}")
    for m in bend_ref.MODES:
        r, c = load(d / f"bend_ref_{m}.f32"), load(d / f"bend_c_{m}.f32")
        n = min(len(r), len(c))
        r, c = r[:n], c[:n]
        lv = db(sum(v * v for v in c), sum(v * v for v in r))
        br, bc = bands(r), bands(c)
        tot = sum(br)
        bg = sum(abs(db(bc[i], br[i])) * br[i] for i in range(5)) / tot
        er, ec = env(r), env(c)
        top = max(er)
        gaps = sorted(abs(db(ec[i], er[i])) for i in range(len(er)) if er[i] > top * 1e-3)
        e90 = gaps[int(len(gaps) * .9)] if gaps else 0
        sr = max(abs(r[i] - r[i - 1]) for i in range(1, n))
        sc = max(abs(c[i] - c[i - 1]) for i in range(1, n))
        ok = abs(lv) <= TOL_LEVEL and bg <= TOL_BAND and e90 <= TOL_ENV and sc <= sr * TOL_STEP + .05
        bad += not ok
        print(f"{bend_ref.NAMES[m]:10} {lv:+6.2f}  {bg:6.2f}  {e90:6.2f}  {sc:5.2f}/{sr:5.2f}" + ("" if ok else "  OFF"))
    print(f"bend_compare: every bend within {TOL_LEVEL} dB (RMS), {TOL_BAND} dB (bands), {TOL_ENV} dB (envelope, 90 %) "
          f"of the prototype, no step past {TOL_STEP}x its own: " + ("ok" if not bad else f"{bad} OFF"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
