#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK (Off World): the reverb (firmware/src/ow_reverb.c) against the prototype's (v5_template.html genIR, the
convolver, its tone filter and output level, fed from a track's send at x .6), by their impulse responses
(stereo float32 interleaved at 44.1 kHz):
  level      each side's energy, dB from the prototype's
  T60        the decay to -60 dB (from the Schroeder curve between -5 and -25 dB): broadband, lows (4 poles at 300 Hz), highs
             (a third difference: the top octaves); seconds
  pre        the pre-delay: the first sample above -60 dB of the peak, ms
  early      the energy in the first 80 ms after it, share of all, %
  corr       left / right correlation (0: fully wide)

  tools/rv_compare.py REF.f32 [OURS.f32]      (one: its numbers; two: both and the gaps)
  tools/rv_compare.py --check NAME OURS.f32   (against REF[NAME], the prototype's measured; within TOL)
"""
import math
import struct
import sys
from pathlib import Path

SR = 44100


def load(p):
    b = Path(p).read_bytes()
    v = struct.unpack(f"<{len(b) // 4}f", b)
    return list(v[0::2]), list(v[1::2])


def lp(x, fc):
    a = 1 - math.exp(-2 * math.pi * fc / SR)
    y, s1, s2 = [], 0.0, 0.0
    for v in x:
        s1 += (v - s1) * a
        s2 += (s1 - s2) * a
        y.append(s2)
    return y


def t60(x):
    e = [v * v for v in x]
    tot = sum(e)
    if tot <= 0:
        return 0
    edc, acc = [], tot
    for v in e:
        edc.append(10 * math.log10(max(acc, 1e-30) / tot))
        acc -= v
    i5 = next((i for i, d in enumerate(edc) if d <= -5), None)
    i25 = next((i for i, d in enumerate(edc) if d <= -25), None)
    if i5 is None or i25 is None or i25 <= i5:
        return 0
    return 60 * (i25 - i5) / SR / 20


def metrics(L, R):
    m = {}
    pk = max(max(abs(v) for v in L), max(abs(v) for v in R))
    on = next(i for i in range(len(L)) if abs(L[i]) > pk * 1e-3 or abs(R[i]) > pk * 1e-3)
    m["pre"] = on / SR * 1000
    m["eL"], m["eR"] = sum(v * v for v in L), sum(v * v for v in R)
    mid = [(a + b) / 2 for a, b in zip(L, R)]
    m["t60"] = t60(mid)
    lo = lp(lp(mid, 300), 300)                                  # (4 poles at 300 Hz)
    hi = mid
    for _ in range(3):                                          # (a third difference: +18 dB / octave, the highs)
        hi = [hi[i] - hi[i - 1] if i else hi[0] for i in range(len(hi))]
    m["t60lo"], m["t60hi"] = t60(lo), t60(hi)
    x = lp(lp(mid, 6000), 6000)                                 # (2 .. 6 kHz: 4 poles each side)
    y = lp(lp(x, 2000), 2000)
    m["t60mh"] = t60([a - b for a, b in zip(x, y)])
    n80 = on + int(.08 * SR)
    m["early"] = 100 * (sum(v * v for v in mid[on:n80]) / max(1e-30, sum(v * v for v in mid)))
    sab = sum(a * b for a, b in zip(L, R))
    m["corr"] = sab / math.sqrt(max(1e-30, m["eL"] * m["eR"]))
    return m


def show(name, m):
    print(f"{name:12} level L {10 * math.log10(m['eL']):6.1f} R {10 * math.log10(m['eR']):6.1f} dB  T60 {m['t60']:4.2f} s"
          f" (lows {m['t60lo']:4.2f}, highs {m['t60hi']:4.2f})  pre {m['pre']:5.1f} ms  early {m['early']:4.1f} %"
          f"  corr {m['corr']:+.2f}")


# the prototype's impulses measured by metrics() (Chrome, Nov 29: genIR at TYPE / SIZE / TONE, the convolver, its tone
# filter, .55, fed at x .6): the reference for --check (the impulses themselves are 3 MB each: not kept)
REF = {
    "room": {'pre': 4.0136, 'eL': 0.0071, 'eR': 0.0068, 't60': 1.0371, 't60lo': 0.9773, 't60hi': 0.7382, 'early': 68.4333, 'corr': 0.0026, 't60mh': 1.0514},
    "spring": {'pre': 8.0045, 'eL': 0.0168, 'eR': 0.0158, 't60': 2.4936, 't60lo': 2.5258, 't60hi': 1.7566, 'early': 40.042, 'corr': 0.0024, 't60mh': 2.4748},
    "hall": {'pre': 22.0181, 'eL': 0.0278, 'eR': 0.0285, 't60': 4.1184, 't60lo': 4.1075, 't60hi': 3.0527, 'early': 28.2487, 'corr': 0.0206, 't60mh': 4.1178},
    "cloud": {'pre': 35.4422, 'eL': 0.0607, 'eR': 0.0636, 't60': 7.868, 't60lo': 7.8493, 't60hi': 7.0522, 'early': 0.4246, 'corr': 0.0069, 't60mh': 7.8897},
    "hall_s0": {'pre': 22.0181, 'eL': 0.0132, 'eR': 0.012, 't60': 1.803, 't60lo': 1.7836, 't60hi': 1.3306, 'early': 51.7117, 'corr': 0.0272, 't60mh': 1.8192},
    "hall_s1": {'pre': 22.0181, 'eL': 0.0408, 'eR': 0.0418, 't60': 5.9866, 't60lo': 5.9764, 't60hi': 4.4476, 'early': 20.6243, 'corr': 0.0086, 't60mh': 6.0166},
    "hall_dark": {'pre': 22.0181, 'eL': 0.0209, 'eR': 0.0214, 't60': 4.1454, 't60lo': 4.1161, 't60hi': 3.7726, 'early': 26.3611, 'corr': 0.0148, 't60mh': 4.1448},
    "hall_bright": {'pre': 22.0181, 'eL': 0.0335, 'eR': 0.0352, 't60': 4.0432, 't60lo': 3.9674, 't60hi': 2.0368, 'early': 32.5776, 'corr': -0.0222, 't60mh': 4.0963},
}
TOL = dict(t60=.15, t60lo=.15, t60mh=.15, pre=2.0)   # share of the prototype's; ms
# (the impulse's level is shown, not held: ours is set so held notes are as loud in it as in the prototype's, Nov 30,
# tests/rv_test.c's held chord, and its impulse comes out a few dB from the prototype's for that)
# (the top octave's decay, t60hi, is shown but not held: the late part runs at half the rate, Nov 30, and stops near
# 9 kHz, where the prototype's keeps a little air; 2 .. 6 kHz, t60mh, is held)


def check(name, ours_path):
    r, o = REF[name], metrics(*load(ours_path))
    lv = 10 * math.log10((o["eL"] + o["eR"]) / (r["eL"] + r["eR"]))
    gaps = {"t60": abs(o["t60"] / r["t60"] - 1), "t60lo": abs(o["t60lo"] / r["t60lo"] - 1),
            "t60mh": abs(o["t60mh"] / r["t60mh"] - 1), "pre": abs(o["pre"] - r["pre"])}
    bad = [k for k in gaps if gaps[k] > TOL[k]]
    print(f"{name:12} level {lv:+.1f} dB  T60 {o['t60']:.2f} s ({o['t60'] / r['t60'] * 100 - 100:+.0f} %)  lows"
          f" {o['t60lo'] / r['t60lo'] * 100 - 100:+.0f} %  2-6 kHz {o['t60mh'] / r['t60mh'] * 100 - 100:+.0f} %  top octave"
          f" {o['t60hi'] / r['t60hi'] * 100 - 100:+.0f} %  pre"
          f" {o['pre'] - r['pre']:+.1f} ms  corr {o['corr']:+.2f}: " + ("ok" if not bad else "OFF (" + ", ".join(bad) + ")"))
    return not bad


def main():
    if sys.argv[1] == "--check":                      # --check NAME OURS.f32 (REF's numbers)
        sys.exit(0 if check(sys.argv[2], sys.argv[3]) else 1)
    ref = metrics(*load(sys.argv[1]))
    show("prototype", ref)
    if len(sys.argv) > 2:
        ours = metrics(*load(sys.argv[2]))
        show("firmware", ours)
        print(f"{'gap':12} level {10 * math.log10((ours['eL'] + ours['eR']) / (ref['eL'] + ref['eR'])):+.1f} dB  T60"
              f" {ours['t60'] / max(1e-9, ref['t60']) * 100 - 100:+.0f} % (lows {ours['t60lo'] / max(1e-9, ref['t60lo']) * 100 - 100:+.0f} %,"
              f" highs {ours['t60hi'] / max(1e-9, ref['t60hi']) * 100 - 100:+.0f} %)  pre {ours['pre'] - ref['pre']:+.1f} ms")


if __name__ == "__main__":
    main()
