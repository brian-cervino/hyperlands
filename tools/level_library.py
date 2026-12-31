#!/usr/bin/env python3
"""FM-1 SK (Dec 6): the library's balance. Reads a render of every library sound (a folder of NNN_CATEGORY_NAME.wav
and levels.tsv: number, category, name, engine, ...; rendered with the levels library_gain.json holds) and writes
tools/library_gain.json: each sound's level, dB, so that all sound equally loud (Dec 6: balanced,
not louder), the basses a little above (their weight), pads and drones a little below.

Loudness: K-weighted (ITU-R BS.1770: the head's high shelf and the low cut, as the ear weighs it), the loudest 400 ms
of the sound (a pluck is judged by its hit, a pad by its body). The target is the median of every sound, so the whole
stays as loud as it was. The result is clamped to P_SGAIN's -24..+9.

usage: level_library.py <render folder> [--check | --fresh]   (--check: print the spread, write nothing; --fresh: the
render was made at 0 dB for every sound, not with the levels in library_gain.json)
"""
import array
import csv
import glob
import json
import math
import os
import statistics
import sys
import wave

BIAS = {"DRIVE": 1.5, "DIRTY": 1.5, "MELODIC": 1.5, "SUB": 2.0, "PAD": -1.0, "DRONE": -1.5, "CHOIR": -0.5}


def biquad(x, b, a):
    y, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
    for v in x:
        o = b[0] * v + b[1] * x1 + b[2] * x2 - a[1] * y1 - a[2] * y2
        x2, x1, y2, y1 = x1, v, y1, o
        y.append(o)
    return y


def kweight(x):
    """BS.1770's two stages (its 48 kHz coefficients: at 44.1 kHz the corners move a few %)"""
    x = biquad(x, (1.53512485958697, -2.69169618940638, 1.19839281085285), (1.0, -1.69065929318241, 0.73248077421585))
    return biquad(x, (1.0, -2.0, 1.0), (1.0, -1.99004745483398, 0.99007225036621))


def loudness(path):
    w = wave.open(path)
    d = array.array("h", w.readframes(w.getnframes()))
    x = [v / 32768.0 for v in d[::2]][::2]          # left, every other sample (22 kHz: enough for the weighting's
    k = kweight(x)                                  # shapes, a quarter of the work)
    win, hop, best = 4410, 1102, 1e-12
    for s in range(0, max(1, len(k) - win), hop):
        seg = k[s:s + win]
        best = max(best, sum(v * v for v in seg) / len(seg))
    return 10 * math.log10(best)


def main():
    d = sys.argv[1]
    rows = {int(r[0]): r for r in csv.reader(open(os.path.join(d, "levels.tsv")), delimiter="\t")}
    L = {}
    for f in sorted(glob.glob(os.path.join(d, "*.wav"))):
        q = int(os.path.basename(f)[:3])
        r = rows[q]
        L[r[2]] = (r[1], loudness(f))
    target = statistics.median(v for _, v in L.values())
    if "--check" in sys.argv:
        dev = [v - target - BIAS.get(c, 0) for c, v in L.values()]
        print(f"target {target:.1f} dB; off target: median {statistics.median(map(abs, dev)):.1f}, worst "
              f"{max(map(abs, dev)):.1f} dB")
        for n, (c, v) in sorted(L.items(), key=lambda kv: kv[1][1] - target - BIAS.get(kv[1][0], 0)):
            off = v - target - BIAS.get(c, 0)
            if abs(off) > 1.5:
                print(f"  {c:10s} {n:16s} {off:+5.1f}")
        return
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import style
    out = str(style.own("library_gain.json"))   # (the style's: styles/<STYLE>/)
    old = json.load(open(out)) if os.path.exists(out) and "--fresh" not in sys.argv else {}   # (rendered with these:
    G = {n: max(-24, min(9, round(old.get(n, 0) + target + BIAS.get(c, 0) - v))) for n, (c, v) in L.items()}   # on them)
    json.dump(G, open(out, "w"), indent=1, sort_keys=True)
    print(out, len(G), "target", round(target, 1), "dB; range", min(G.values()), "..", max(G.values()))


if __name__ == "__main__":
    main()
