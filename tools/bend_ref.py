#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK (Off World): the prototype's circuit bends (v5_template.html, class BendCore), ported line by line:
float64 arithmetic with the prototype's float32 storage, its random numbers in the same order. The firmware's
bend stage (firmware/src/bend.c) is measured against what this renders (tools/bend_compare.py).

The input is a test loop made the same way in the prototype and here (test_input): a kick on every beat, a noise
hat on every 16th, a two-tone chord from 0.75 s to 2.25 s, 3 s at 120 BPM. Each bend runs over it at AMT 0.7.

  tools/bend_ref.py [OUTDIR]     writes OUTDIR/bend_in.f32, OUTDIR/bend_ref_<mode>.f32 (raw float32) and checks
                                 each against the prototype's checksums (CHECK, from Chrome)
"""
import math
import struct
import sys
from pathlib import Path

SR, BPM, SECONDS, AMT = 44100, 120, 3, 0.7
NAMES = ["CLEAN", "ADDRESS", "DATA", "CLOCK", "LATCH", "REVERSE", "STUTTER", "WOBBLE", "DROPOUT", "SHUFFLE",
         "CROSSTALK", "OCTAVE", "HOWL", "BIT ROT", "LOCKUP", "BLEED"]
MODES = [1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14]   # SHUFFLE is the sequencer's on the FM-1, BLEED a routing
TAU = 6.283185307   # (the prototype's constant)


def f32(v):
    return struct.unpack("<f", struct.pack("<f", v))[0]


def js_round(v):
    return math.floor(v + 0.5)


def lcg(s):
    return (s * 1664525 + 1013904223) & 0xFFFFFFFF


def test_input():
    """the same in the prototype (Chrome's console, see CHECK)"""
    n, rs, x = SR * SECONDS, 777, []
    for i in range(n):
        t = i / SR
        tb, th = (i % 22050) / SR, (i % 5512) / SR
        rs = lcg(rs)
        v = math.sin(2 * math.pi * 60 * tb) * math.exp(-tb * 8) * .8 + (rs / 4294967296 * 2 - 1) * math.exp(-th * 60) * .25
        if .75 <= t < 2.25:
            v += .2 * math.sin(2 * math.pi * 220 * t) + .12 * math.sin(2 * math.pi * 330 * t)
        x.append(f32(v))
    return x


class BendCore:
    def __init__(self, sr):
        self.sr = sr
        self.N = 1 << 17
        self.buf = [0.0] * self.N
        self.w = 0
        self.mode = 0
        self.amt = .5
        self.bpm = 120
        self.hold = 0.0
        self.cnt = 0.0
        self.lS = 0
        self.lLen = 1
        self.lLeft = 0
        self.sS = 0
        self.sLen = 1
        self.sLeft = 0
        self.rs = 12345
        self.wv = 0.0
        self.wt = 0.0
        self.dLeft = 0
        self.ph = 0.0
        self.rf = 440
        self.dc = 0.0
        self.rp = 0.0
        self.rr = 1
        self.fb = [0.0] * 2048
        self.hd = 200
        self.ef = 0.0
        self.es = 0.0
        self.armed = True
        self.rot = 0.0
        self.snip = [0.0] * 2048
        self.sL = 0
        self.cap = -1
        self.lock = False
        self.sp = 0
        self.le = 0.0
        self.se = 0.0
        self.oe = 0.0
        self.orr = 1
        self.os = 0
        self.hitW, self.hpk, self.hok, self.rh, self.rb, self.lO = 0, 0.0, False, False, 0, 0   # (Dec 7) the latest hit

    def hitT(self, x):
        """(Dec 7, Next Session Notes 3) the replay bends catch the latest hit: its place and peak"""
        if self.onset(x):
            self.hitW, self.hpk, self.hok = self.w, 0.0, True
        if self.hok and self.w - self.hitW < 2205 and self.ef > self.hpk:
            self.hpk = self.ef

    def useHit(self, need, HL):
        age = self.w - self.hitW
        return self.hok and age >= need and age + 4 <= HL and self.ef < self.hpk / 4

    def onset(self, x):
        ax = abs(x)
        self.ef += (ax - self.ef) * .01
        self.es += (ax - self.es) * .0005
        if self.armed and self.ef > self.es * 1.6 + .01:
            self.armed = False
            return True
        if self.ef < self.es * 1.1:
            self.armed = True
        return False

    def r(self):
        self.rs = lcg(self.rs)
        return self.rs / 4294967296

    def run(self, inp):
        M, a, sr = self.N - 1, self.amt, self.sr
        step = max(32, js_round(sr * 15 / self.bpm))
        HL = math.floor(sr * .36)
        rc = step * 2
        while rc * 2 > HL and rc > 64:
            rc = math.floor(rc / 2)
        F = max(8, js_round(sr * .00145))   # (Nov 29) the replay bends' fades
        buf, out = self.buf, []
        for x in inp:
            w = self.w
            buf[w & M] = x
            y = x
            m = self.mode
            if m == 1:
                W = 1 << 13
                base, off, nb = w - (w & (W - 1)), w & (W - 1), 1 + math.floor(a * 6)
                o2 = off & ((W - 1) >> nb)
                if a > .55:
                    o2 ^= 1 << (4 + ((w >> 14) & 3))
                y = buf[(base - W + o2) & M]
            elif m == 2:
                q = js_round(max(-1, min(1, x)) * 127) & 255
                nbits, bits = 1 + math.floor(a * 3.99), [6, 2, 4, 1]
                for k in range(nbits):
                    if k % 2:
                        q &= ~(1 << bits[k])
                    else:
                        q |= 1 << bits[k]
                if self.r() < a * .01:
                    q ^= 32
                if q > 127:
                    q -= 256
                y = q / 128
                self.dc += (y - self.dc) * .002
                y = (y - self.dc) * .45
            elif m == 3:
                f = 1 + math.floor(a * a * 40)
                if self.cnt <= 0:
                    self.hold = x
                    self.cnt = f * (.85 + .3 * self.r())
                self.cnt -= 1
                y = self.hold
            elif m == 4:
                if w % step == 0 and self.lLeft <= 0 and self.r() < a * .6:
                    self.lLen = min(HL, max(64, math.floor(step / (1 + math.floor(self.r() * 4)))))
                    self.lS = w - self.lLen
                    self.lO = self.hitW if self.useHit(self.lLen, HL) else self.lS   # (where the replay reads)
                    self.lLeft = step * (2 + math.floor(self.r() * 3))
                on = self.lLeft > 0
                if on:
                    self.lLeft -= 1
                self.le = max(0, min(1, self.le + (1 if on else -1) / F))
                if self.le > 0:
                    L = self.lLen
                    lp = (w - self.lS) % L
                    Fw = min(F, L / 4)
                    wn = min(1, lp / Fw, (L - lp) / Fw)
                    y = x * (1 - self.le) + buf[(self.lO + lp) & M] * wn * self.le
                if self.le <= 0:                 # (no hits while a slice holds: the firmware's history waits)
                    self.hitT(x)
            elif m == 5:
                c = rc
                p = w % c
                b = w - p - c
                Fw = min(F, c / 4)
                wn = min(1, p / Fw, (c - p) / Fw)
                if p == 0:
                    self.rh, self.rb = self.useHit(c, HL), self.hitW + c
                rv = buf[(self.rb - 1 - p if self.rh and w - (self.rb - 1 - p) <= HL else b + c - 1 - p) & M] * wn
                mm = min(1, a * 1.5)
                y = rv * mm + x * (1 - mm)
                self.hitT(x)
            elif m == 6:
                if w % step == 0 and self.sLeft <= 0 and self.r() < a * .7:
                    self.sLen = min(HL, max(64, math.floor(step / [1, 2, 4][math.floor(self.r() * 3)])))
                    self.sS = self.hitW if self.useHit(self.sLen, HL) else w
                    self.sLeft = step * 2
                on = self.sLeft > 0
                if on:
                    self.sLeft -= 1
                self.se = max(0, min(1, self.se + (1 if on else -1) / F))
                if self.se > 0:
                    L = self.sLen
                    t = w - self.sS
                    lp = t % L
                    Fw = min(F, L / 4)
                    wn = min(1, (L - lp) / Fw) if t < L else min(1, lp / Fw, (L - lp) / Fw)
                    y = x * (1 - self.se) + buf[(self.sS + lp) & M] * wn * self.se
                self.hitT(x)
            elif m == 7:
                if w % 256 == 0:
                    self.wt += (self.r() - .5) * .35
                    self.wt *= .97
                self.wv += (self.wt - self.wv) * .0005
                d = sr * (.006 + abs(self.wv) * a * .03)
                p = w - d
                k = math.floor(p)
                f = p - k
                y = buf[k & M] * (1 - f) + buf[(k + 1) & M] * f
            elif m == 8:
                if self.dLeft <= 0 and w % 64 == 0 and self.r() < a * .012:
                    self.dLeft = math.floor(sr * (.006 + self.r() * .07))
                if self.dLeft > 0:
                    self.dLeft -= 1
                    y = .25 * (self.r() - .5) if (self.dLeft % 97 == 0 and self.r() < .3) else 0
            elif m == 11:
                if w % step == 0:
                    self.rr = (2 if self.r() < .6 else .5) if self.r() < a else 1
                    if self.rr != 1:
                        self.orr = self.rr
                        self.rp = w - (step if self.rr > 1 else 0)
                        self.os = 0
                        if self.useHit(64, HL) and w - self.hitW + 2 < step * 2:
                            self.rp = self.hitW
                self.hitT(x)
                self.oe = max(0, min(1, self.oe + (1 if self.rr != 1 else -1) / F))
                if self.oe > 0:
                    lim = min(step * 2, HL)
                    self.rp += self.orr
                    self.os += 1
                    if self.rp > w - 1 or w - self.rp > lim:
                        self.rp = w - min(step, HL >> 1)
                        self.os = 0
                    d = w - self.rp
                    rem = min(d - 1 if self.orr > 1 else (lim - d) * 2, step - w % step)
                    wn = max(0, min(1, self.os / F, rem / F))
                    k = math.floor(self.rp)
                    f = self.rp - k
                    y = x * (1 - self.oe) + (buf[k & M] * (1 - f) + buf[(k + 1) & M] * f) * wn * self.oe
            elif m == 12:
                if w % step == 0:
                    self.hd = math.floor(sr * (.002 + self.r() * .01))
                fbg = .7 + .28 * a
                v = math.tanh(x + fbg * self.fb[(w - self.hd) & 2047])
                self.fb[w & 2047] = f32(v)
                y = x * .5 + v * .6
            elif m == 13:
                if self.onset(x):
                    self.rot = 0
                self.rot = min(1, self.rot + a * a * 4 / sr + a / (sr * 3))
                bits = max(2, js_round(14 - self.rot * 12))
                q = 2 ** (bits - 1)
                v = js_round(x * q) / q
                if self.r() < self.rot * .03:
                    v = -v
                if self.r() < self.rot * self.rot * .004:
                    v += (self.r() - .5) * .6
                y = v
            elif m == 14:
                if self.onset(x):
                    if self.sL and self.r() < a:
                        self.lock = True
                    else:
                        self.lock = False
                        self.cap = w + math.floor(sr * .03)
                if w == self.cap:
                    self.sL = min(2048, math.floor(sr * .023))
                    for j in range(self.sL):
                        self.snip[j] = buf[(w - self.sL + j) & M]
                if self.lock and self.sL:
                    self.sp = (self.sp + 1) % self.sL
                    e = min(1.5, self.ef * 3)
                    y = self.snip[self.sp] * e
            elif m == 10:
                if w % step == 0:
                    self.rf = 200 + math.floor(self.r() * 8) * 220 * (.4 + a)
                self.ph += TAU * self.rf / sr
                if self.ph > TAU:
                    self.ph -= TAU
                y = x * (1 - a) + x * math.sin(self.ph) * a * 1.4
            out.append(f32(y))
            self.w += 1
        return out


def render(mode, x):
    c = BendCore(SR)
    c.mode, c.amt, c.bpm = mode, AMT, BPM
    return c.run(x)


def sums(y):
    return len(y), sum(y), sum(v * v for v in y), sum(abs(v) for v in y), y[30000]


# the prototype's checksums (Chrome, Nov 28 2026; LATCH REVERSE STUTTER OCTAVE Nov 29, with their fades; Dec 7, catching the latest hit): samples, sum, sum of squares, sum of |x|, x[30000]
CHECK = {
    1: (132300, 2218.373630572, 9188.236750825, 24390.429707685, 0.03781986981630325),
    2: (132300, 55.874965226, 4728.21427309, 23856.620223889, -0.13546031713485718),
    3: (132300, 546.01048581, 7209.052041148, 21836.732798129, -0.17502351105213165),
    4: (132300, 1010.008789947, 9786.567892674, 25855.830197613, 0.12675189971923828),
    5: (132300, 688.005092871, 9000.356046818, 25746.217125534, 0.4249345064163208),
    6: (132300, -675.327634648, 11073.009010575, 29497.850411242, -0.18067723512649536),
    7: (132300, 602.960706521, 7287.366436955, 21831.439824747, -0.19903519749641418),
    8: (132300, 598.342899208, 5700.382451858, 17317.901851558, -0.18067723512649536),
    10: (132300, 187.189232113, 4138.882098867, 14309.892093747, -0.16083326935768127),
    11: (132300, 867.254205443, 8094.315584028, 22980.588850916, -0.18067723512649536),
    12: (132300, 1333.039243463, 7306.045294698, 22421.18237721, -0.1770818531513214),
    13: (132300, 553.069542966, 7318.086344625, 21738.903419972, -0.181640625),
    14: (132300, -917.764172545, 7617.077376254, 22246.352676821, -0.18067723512649536),
}


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    x = test_input()
    if out:
        out.mkdir(parents=True, exist_ok=True)
        (out / "bend_in.f32").write_bytes(struct.pack(f"<{len(x)}f", *x))
    bad = 0
    print("input", sums(x))
    for m in MODES:
        y = render(m, x)
        s = sums(y)
        if m in CHECK:
            n, cs, cs2, ca, c3 = CHECK[m]
            ok = s[0] == n and abs(s[1] - cs) < 1e-4 and abs(s[2] - cs2) < 1e-4 and abs(s[3] - ca) < 1e-4 and s[4] == f32(c3)
        else:
            ok = False
        bad += not ok
        if not ok or not CHECK:
            print(f"{m} {NAMES[m]}: {s[0]} {s[1]:.9f} {s[2]:.9f} {s[3]:.9f} {s[4]!r}" + ("" if ok else "  DIFFERS from the prototype"))
        if out:
            (out / f"bend_ref_{m}.f32").write_bytes(struct.pack(f"<{len(y)}f", *y))
    print(f"bend_ref: {len(MODES) - bad} of {len(MODES)} bends match the prototype")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
