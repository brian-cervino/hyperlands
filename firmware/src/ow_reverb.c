/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): the reverb bus, after the prototype's (v5_template.html genIR + its convolver, tone filter and
 * output level; a track's send at x .6), in the place of Felucca's ROOM / SPRING / HALL (fx.c, FM1SK_REVERB).
 * The prototype convolves with decaying stereo noise: lows fading in T, highs in T x DAMP(type), a pre-delay, six
 * early reflections (other times and signs on the right), its loudness the same for every type and size. A
 * convolution that long does not fit the chip; this is the usual stand-in, tuned to measure like it
 * (tools/rv_compare.py, tests/rv_test.c):
 *   the send -> a pre-delay line (int16, the send x .6 / 2: 186 ms) -> the early reflections (taps on it, both sides)
 *            -> 4 allpass diffusers -> 8 delay lines (int32, mutually prime, 7 .. 16 ms) mixed by a Householder
 *            matrix, each through a one-pole low-pass and a gain: the decay to -60 dB in T at DC and T x DAMP at
 *            the top (Jot) -> two sums of the lines (other signs: left and right uncorrelated)
 *   SPRING: a comb on each side (27 / 31 ms) for the prototype's flutter; CLOUD: no reflections, the send spread
 *   over the first 130 ms of the line (its swell).
 *   The tone low-pass (2 poles at 1500 x 12^TONE Hz, the prototype's biquad after its convolver) works on the send
 *   (the whole is linear: the same, once instead of twice); the lines' input gets the prototype's split (its noise's
 *   lows x 1.6, highs x .6); the diffused send goes out at once a little (the prototype's noise starts at its
 *   pre-delay). -> the level (a table over type and size: the prototype's measured loudness) -> mid into the wet bus,
 *   side into rev_side (the dry mix's L and R).
 * Settings: TYPE (G_RTYPE: ROOM SPRING HALL CLOUD), SIZE (G_RSIZE / 127: the prototype's 0..1), DAMP (G_RDAMP: the
 * tone, 127 the darkest: TONE = 1 - DAMP / 127). The settings worked out in integers (no libm), the sound in float on
 * the FPU (Nov 30: the fixed-point version's 64-bit multiplies beside 16-bit loads trip the chip's fault, felucca-bsp
 * docs/CPU.md: a register a bit off now and then, heard as hiss; float code has none of them, and is cheaper). */
#define OR_NL 8u
#ifndef OR_OUT_X
#define OR_OUT_X 0                      /* (tests/rv_test.c: 8, its output 256 x finer, to measure the tail below the mix's step) */
#endif
#define OR_PRE 8192u                    /* the pre-delay line, int16 (the send x .6 / 2): 186 ms */
#define OR_PM (OR_PRE - 1u)
#define OR_SP0 595u                     /* SPRING's combs (on the late part, at the half rate): 27 ms */
#define OR_SP1 683u                     /* .. 31 ms */
/* the late part runs at half the rate (22.05 kHz, OR_HC samples a block): its lines (28 .. 48 ms, 0.31 s in all: the
 * modes a third as far apart as at the full rate in the memory they take) and diffusers, in half-rate samples */
#define OR_HC (CTL / 2u)
static const uint16_t OR_LEN[OR_NL] = {563, 619, 683, 743, 797, 859, 919, 983};
static const uint16_t OR_AP[4] = {71, 53, 189, 139};
#define OR_LSUM (563 + 619 + 683 + 743 + 797 + 859 + 919 + 983)
#define OR_APSUM (71 + 53 + 189 + 139)
#define OR_MOD 6                        /* lines 1 3 5 7: their taps drift +-6 half-rate samples (the modes smeared) */
/* the half-band filter down to the half rate and back: 31 taps (Kaiser 8), the odd ones beside the centre's .5:
 * flat to 8 kHz (-0.05 dB), what would fold down from above 14 kHz 43 dB under */
static const float OR_HB[8] = {0.313045527f, -0.091224808f, 0.041536705f, -0.019227638f,
                               0.008020324f, -0.002734441f, 0.000642254f, -0.000049630f};
static struct {
    int16_t pre[OR_PRE];
    float line[OR_LSUM];
    float ap[OR_APSUM];
    int16_t sp[OR_SP0 + OR_SP1];
} orb __attribute__((section(".pool")));
static struct {
    uint16_t pw, li[OR_NL], ai[4], si[2];
    float lp[OR_NL];                    /* the lines' low-passes */
    float xh[30 + CTL];                 /* the late input's last 30 full-rate samples (the half-band's), then this block */
    float yh[2][15 + OR_HC];            /* the late outputs' last 15 half-rate samples (left, right), then this block */
    uint32_t mph;                       /* the taps' drift */
    float mlast[OR_NL];                 /* .. each drifting tap's place at the end of the last block (it glides) */
    float tl[2];                        /* the tone's one-poles (on the send: the whole is linear) */
    float sl[2];                        /* the split's low-pass (the prototype's two poles at 2.5 kHz) */
    /* the settings as the sound uses them (float, from the integers below) */
    float fg[OR_NL], fa[OR_NL], ferg[2][6], ft, fgain;
    /* the settings, worked out when they change */
    int32_t key;                        /* type << 14 | size << 7 | damp, + 1 (0: none yet) */
    uint8_t type;
    uint16_t pre;                       /* samples */
    uint16_t er[2][6];                  /* the reflections' delays from the send, samples */
    int32_t erg[2][6];                  /* .. gains, Q15 */
    int32_t g[OR_NL], a[OR_NL];         /* the lines' gains, their low-passes' coefficients (Q14) */
    int32_t t1;                         /* the tone's one-poles' G (Q15) */
    int32_t gain;                       /* the output level, Q15 */
    int32_t tgdb;                       /* .. in dB x 100 (tests/rv_test.c --cal reads it) */
    int32_t side[CTL];                  /* left - right, halved: mix_block adds it to the left, takes it from the right */
    uint8_t on;
} orv;
#define rev_side (orv.side)
#define REV_SIDE_ON (orv.on)

/* the prototype's loudness (its impulse's energy a side, dB) at SIZE 0, .25, .5, .75, 1, tone .6 (Chrome, Nov 29), and
 * how much the tone moves it (b 0 .. 1 at HALL .55): the output gain is set so ours measures the same (OR_CAL: ours
 * at the same points, tests/rv_test.c) */
static const int16_t OR_TGT[4][5] = {{-2583, -2348, -2186, -2067, -1982}, {-2112, -1932, -1807, -1719, -1632},
                                     {-1901, -1707, -1570, -1468, -1386}, {-1533, -1351, -1228, -1140, -1060}};
                                     /* (CLOUD .75 and 1: the prototype's convolver goes nearly silent there, -48 and
                                      * -54 dB, a bug of the page; its trend instead) */
/* .. less what makes held notes as loud in it as in the prototype's (Nov 30, tests/rv_test.c's held chord: ours at the
 * prototype's impulse energy came out this much louder, dB x 100; its click then a little quieter, by as much) */
static const int16_t OR_HELD[4] = {-340, -360, -420, 380};
#include "ow_reverb_cal.h"              /* OR_CAL[4][5]: ours with gain 1, the same points (tests/rv_test.c --cal) */

/* 10^(dB / 20) for dB x 100 in -60 .. +40 dB: Q15 x 2^shift as a Q15 gain (via sy_exp2: 2^(dB / 6.0206)) */
static int32_t or_db(int32_t db100)     /* (|db100| < 32768; 32-bit divides only: the chip has no 64-bit one) */
{
    int32_t x = db100 * 65536 / 602;                         /* log2, Q16 */
    return (int32_t)(sy_exp2(x) >> 1);
}

static void or_setup(void)
{
    uint32_t t = (uint32_t)song.g[G_RTYPE] & 3u, sz = (uint32_t)song.g[G_RSIZE], dm = (uint32_t)song.g[G_RDAMP], k, c;
    int32_t key = (int32_t)((t << 14) | (sz << 7) | dm) + 1, T, Th, s100 = (int32_t)(sz * 100u / 127u), tone, fc, j, f;
    static const uint16_t TB[4] = {400, 1200, 1800, 3500}, TS[4] = {1200, 2400, 4200, 8000};   /* T = TB + TS x size, ms */
    static const uint8_t DMP[4] = {55, 56, 51, 57};      /* the highs' T, %: the prototype's 45 50 35 30, raised so ours
                                                          * measures as it does (its split's highs keep some of the lows'
                                                          * decay; ours fade through every pass's low-pass) */
    static const uint8_t PRE[4] = {4, 8, 22, 35};        /* ms */
    static const uint8_t ERT[6] = {7, 13, 19, 29, 37, 48};   /* ms */
    static const int16_t ERG[6] = {16384, 12452, 9830, 7209, 5243, 3932};   /* .5 .38 .3 .22 .16 .12 */
    if (key == orv.key)
        return;
    orv.key = key;
    orv.type = (uint8_t)t;
    T = TB[t] + (TS[t] * s100) / 100;
    Th = T * DMP[t] / 100;
    orv.pre = (uint16_t)(PRE[t] * 441u / 10u);
    for (c = 0; c < 2u; c++)
        for (k = 0; k < 6u; k++) {
            uint32_t ms100 = ERT[k] * (100u + (uint32_t)s100) + (c ? 310u : 0u);   /* (1 + size), the right 3.1 ms on */
            orv.er[c][k] = (uint16_t)(orv.pre + ms100 * 441u / 1000u);
            orv.erg[c][k] = t == 3u ? 0 : (c ? -1 : 1) * ((t == 2u ? (ERG[k] * 3) / 5 : ERG[k]) >> 1);   /* (Q14) */
        }
    for (k = 0; k < OR_NL; k++) {       /* the decay: -60 dB in T at DC, in Th at the top */
        int32_t gdc = or_db(-(int32_t)(120000u * OR_LEN[k] / ((uint32_t)T * 441u))),   /* -60 dB x L / (T x sr / 2) */
                ghi = or_db(-(int32_t)(120000u * OR_LEN[k] / ((uint32_t)Th * 441u))),
                r = (int32_t)(((uint32_t)ghi << 15) / (uint32_t)(gdc ? gdc : 1));
        orv.g[k] = (gdc + 1) >> 1;                                                           /* (Q14) */
        orv.a[k] = (int32_t)(((uint32_t)(32768 - r) << 14) / (uint32_t)(32768 + r));   /* the pole: (1 - r) / (1 + r), Q14 */
    }
    /* the tone: 1500 x 12^b Hz, b = 1 - DAMP / 127: the prototype's biquad (Q 1 dB) as two one-poles, each at 1.6 x
     * the frequency (their -3 dB together near the biquad's); G = g / (1 + g) from SYNTH's table (sy_voice.c) */
    tone = 127 - (int32_t)dm;
    fc = sy_log2(1500u) + 235008 * tone / 127 + 44438;      /* + b log2(12) (3.585, Q16), + log2(1.6) */
    j = (fc - (SY_G_LO << 16)) * 32;
    f = j & 0xFFFF;
    j >>= 16;
    j = clamp(j, 0, SY_G_N - 2);
    orv.t1 = SY_G1[j] + (((SY_G1[j + 1] - SY_G1[j]) * f) >> 16);
    {   /* the level: the prototype's at this type and size (between the table's points), less ours */
        int32_t p = s100 * 4, i = p / 100, fr = p % 100, tg, us;
        if (i >= 4) {
            i = 3;
            fr = 100;
        }
        tg = OR_TGT[t][i] + ((OR_TGT[t][i + 1] - OR_TGT[t][i]) * fr) / 100 + OR_HELD[t];
        us = OR_CAL[t][i] + ((OR_CAL[t][i + 1] - OR_CAL[t][i]) * fr) / 100;
        {   /* the tone's share: the prototype's level over TONE 0 .. 1 (HALL .55), less ours, both from TONE .6 */
            static const int16_t TT[5] = {-1682, -1594, -1561, -1521, -1464};   /* (Chrome, Nov 29) */
            int32_t b4 = tone * 400 / 127, bi = b4 / 100, bf = b4 % 100;
            if (bi >= 4) {
                bi = 3;
                bf = 100;
            }
            tg += TT[bi] + ((TT[bi + 1] - TT[bi]) * bf) / 100 - (TT[2] + (TT[3] - TT[2]) * 40 / 100);
            us += OR_TCAL[bi] + ((OR_TCAL[bi + 1] - OR_TCAL[bi]) * bf) / 100 - (OR_TCAL[2] + (OR_TCAL[3] - OR_TCAL[2]) * 40 / 100);
        }
        orv.tgdb = tg - us;
        orv.gain = or_db(tg - us);
    }
    {   /* .. for the float sound */
        uint32_t k2, c2;
        for (k2 = 0; k2 < OR_NL; k2++) {
            orv.fg[k2] = (float)orv.g[k2] * (1.0f / 16384.0f);
            orv.fa[k2] = (float)(16384 - orv.a[k2]) * (1.0f / 16384.0f);   /* (1 - the pole) */
        }
        for (c2 = 0; c2 < 2u; c2++)
            for (k2 = 0; k2 < 6u; k2++)
                orv.ferg[c2][k2] = (float)orv.erg[c2][k2] * (1.0f / 8192.0f);   /* (Q14, the line held x / 2) */
        orv.ft = (float)orv.t1 * (1.0f / 32768.0f);
        orv.fgain = (float)orv.gain * (1.0f / 32768.0f);
    }
}

/* a block of the send (CTL samples) -> the mid added to out, the side into rev_side; float, at the mix's scale. Every
 * line is longer than a block: what it gives in this one was written before it (Felucca's HALL's way). Values below
 * OR_TINY are flushed to 0 (the tail ends in silence; no denormal slows the FPU) */
#define OR_TINY 1e-6f
static SK_HOT void ow_reverb(const int32_t *rev_in, int32_t *out, uint32_t n)
{
    float u[CTL], L[CTL], R[CTL], f[OR_NL][CTL];
    float *ln = orb.line, *ap = orb.ap;
    uint32_t i, k, pw = orv.pw;
    float t0 = orv.tl[0], t1 = orv.tl[1], ft = orv.ft;
    (void)n;                                              /* (or_setup: the caller's, fx_buses: RAM code calls nothing) */
    orv.on = 1;
    for (i = 0; i < CTL; i++) {                           /* the send x .6 (the prototype's FXSCALE), halved (int16), */
        float x = (float)clamp(rev_in[i], -2097152, 2097152) * .3f;   /* .. through the tone: two one-poles (TPT) */
        float w = (x - t0) * ft, y = w + t0;
        t0 = y + w;
        w = (y - t1) * ft;
        y = w + t1;
        t1 = y + w;
        orb.pre[(pw + i) & OR_PM] = (int16_t)clamp((int32_t)y, -32767, 32767);
    }
    orv.tl[0] = t0 > OR_TINY || t0 < -OR_TINY ? t0 : 0.0f;
    orv.tl[1] = t1 > OR_TINY || t1 < -OR_TINY ? t1 : 0.0f;
    for (i = 0; i < CTL; i++)
        L[i] = R[i] = 0.0f;
    if (orv.type != 3u)                                   /* the early reflections */
        for (k = 0; k < 6u; k++) {
            uint32_t a = pw - orv.er[0][k], b = pw - orv.er[1][k];
            float ga = orv.ferg[0][k], gb = orv.ferg[1][k];
            for (i = 0; i < CTL; i++) {
                L[i] += (float)orb.pre[(a + i) & OR_PM] * ga;
                R[i] += (float)orb.pre[(b + i) & OR_PM] * gb;
            }
        }
    if (orv.type == 3u) {                                 /* CLOUD: the send spread over 130 ms, rising */
        for (i = 0; i < CTL; i++)
            u[i] = 0.0f;
        for (k = 0; k < 6u; k++) {
            uint32_t a = pw - orv.pre - k * 1146u;
            float g = (float)(k + 1u) * (2.0f / 21.0f);
            for (i = 0; i < CTL; i++)
                u[i] += (float)orb.pre[(a + i) & OR_PM] * g;
        }
    } else {
        uint32_t a = pw - orv.pre;
        for (i = 0; i < CTL; i++)
            u[i] = (float)orb.pre[(a + i) & OR_PM] * 2.0f;
    }
    orv.pw = (uint16_t)(pw + CTL);
    {   /* the prototype's noise: its lows (two poles at 2.5 kHz) x 1.6, the rest x .6 */
        float l1 = orv.sl[0], l2 = orv.sl[1];
        for (i = 0; i < CTL; i++) {
            l1 += (u[i] - l1) * .28894f;                  /* (1 - exp(-2 pi 2500 / 44100)) */
            l2 += (l1 - l2) * .28894f;
            u[i] = l2 * 1.6f + (u[i] - l2) * .6f;
        }
        orv.sl[0] = l1 > OR_TINY || l1 < -OR_TINY ? l1 : 0.0f;
        orv.sl[1] = l2 > OR_TINY || l2 < -OR_TINY ? l2 : 0.0f;
    }
    {   /* down to the half rate: the half-band over the last 30 samples and this block */
        float *xh = orv.xh, h[OR_HC];
        for (i = 0; i < CTL; i++)
            xh[30 + i] = u[i];
        for (i = 0; i < OR_HC; i++) {
            const float *c = xh + 2u * i + 15u;           /* (the centre) */
            float y = .5f * c[0];
            for (k = 0; k < 8u; k++)
                y += OR_HB[k] * (c[-(int32_t)(2u * k + 1u)] + c[2u * k + 1u]);
            h[i] = y;
        }
        for (i = 0; i < 30u; i++)
            xh[i] = xh[CTL + i];
        for (i = 0; i < OR_HC; i++)
            u[i] = h[i];
    }
    for (k = 0; k < 4u; k++) {                            /* the diffusers: allpasses at .6 (each longer than a block) */
        uint32_t d = orv.ai[k];
        for (i = 0; i < OR_HC; i++) {
            float o = ap[d], v = u[i] - o * .6f;
            ap[d] = v > OR_TINY || v < -OR_TINY ? v : 0.0f;
            u[i] = o + v * .6f;
            if (++d >= OR_AP[k])
                d = 0;
        }
        orv.ai[k] = (uint16_t)d;
        ap += OR_AP[k];
    }
    {
        float *hl = orv.yh[0] + 15, *hr = orv.yh[1] + 15;
        uint32_t ph = orv.mph += 1558000u;                /* (the drift: 0.5 Hz; lines 3 and 7 twice that) */
        for (i = 0; i < OR_HC; i++) {                     /* the onset: the diffused send out at once, a little */
            hl[i] = u[i] * .25f;
            hr[i] = -u[i] * .25f;
        }
        for (k = 0; k < OR_NL; k++) {                     /* the lines' ends (the odd ones' taps drifting), low-passed,
                                                           * scaled */
            uint32_t d = orv.li[k], L = OR_LEN[k];
            float lp = orv.lp[k], a = orv.fa[k], g = orv.fg[k];
            if (k & 1u) {                                 /* read OR_MOD + 1 +- OR_MOD samples short of the line's end,
                                                           * gliding sample by sample from the last block's place (a step
                                                           * a block would add tones at the block rate) */
                float m1 = (float)OR_MOD * (1.0f + (float)sine_i(ph * (1u + ((k >> 1) & 1u)) + k * 0x2C000000u) * (1.0f / 32768.0f));
                float m = orv.mlast[k], dm = (m1 - m) * (1.0f / (float)OR_HC);
                for (i = 0; i < OR_HC; i++) {
                    uint32_t mi = (uint32_t)m, q0 = d + 1u + mi, q1;
                    float fr = m - (float)mi, o;
                    q0 = q0 >= L ? q0 - L : q0;
                    q1 = q0 + 1u >= L ? 0u : q0 + 1u;
                    o = ln[q0] + (ln[q1] - ln[q0]) * fr;
                    lp += (o - lp) * a;
                    f[k][i] = lp * g;
                    m += dm;
                    if (++d >= L)
                        d = 0;
                }
                orv.mlast[k] = m1;
            } else {
                for (i = 0; i < OR_HC; i++) {
                    lp += (ln[d] - lp) * a;
                    f[k][i] = lp * g;
                    if (++d >= L)
                        d = 0;
                }
            }
            orv.lp[k] = lp > OR_TINY || lp < -OR_TINY ? lp : 0.0f;
            ln += L;
        }
        for (i = 0; i < OR_HC; i++) {                     /* the outputs; the Householder matrix (f - 2 / N sum) + the send */
            float f0 = f[0][i], f1 = f[1][i], f2 = f[2][i], f3 = f[3][i], f4 = f[4][i], f5 = f[5][i], f6 = f[6][i],
                  f7 = f[7][i];
            float sm = (f0 + f1 + f2 + f3 + f4 + f5 + f6 + f7) * .25f, x = u[i];
            hl[i] += f0 + f1 - f2 - f3 + f4 + f5 - f6 - f7;
            hr[i] += f0 - f1 + f2 - f3 - f4 + f5 - f6 + f7;
            f[0][i] = f0 - sm + x;
            f[1][i] = f1 - sm - x;
            f[2][i] = f2 - sm + x;
            f[3][i] = f3 - sm - x;
            f[4][i] = f4 - sm + x;
            f[5][i] = f5 - sm - x;
            f[6][i] = f6 - sm + x;
            f[7][i] = f7 - sm - x;
        }
        ln = orb.line;
        for (k = 0; k < OR_NL; k++) {                     /* back into the lines (tiny values flushed) */
            uint32_t d = orv.li[k];
            for (i = 0; i < OR_HC; i++) {
                float v = f[k][i];
                ln[d] = v > OR_TINY || v < -OR_TINY ? v : 0.0f;
                if (++d >= OR_LEN[k])
                    d = 0;
            }
            orv.li[k] = (uint16_t)d;
            ln += OR_LEN[k];
        }
        if (orv.type == 1u) {                             /* SPRING: the flutter, a comb each side (.45 back) */
            static const uint16_t SPL[2] = {OR_SP0, OR_SP1};
            int16_t *sp = orb.sp;
            uint32_t c;
            for (c = 0; c < 2u; c++) {
                uint32_t d = orv.si[c];
                float *v = c ? hr : hl;
                for (i = 0; i < OR_HC; i++) {
                    float y = v[i] + (float)sp[d] * .9f;      /* (sp holds y / 2) */
                    sp[d] = (int16_t)clamp((int32_t)(y * .5f), -32767, 32767);
                    v[i] = y;
                    if (++d >= SPL[c])
                        d = 0;
                }
                orv.si[c] = (uint16_t)d;
                sp += SPL[c];
            }
        }
        /* back to the full rate: z[2m + 1] = y[m - 7], z[2m] = 2 sum o_k (y[m - (15 + k) / 2] + y[m - (15 - k) / 2]) */
        for (k = 0; k < 2u; k++) {
            float *y = orv.yh[k] + 15, *z = k ? R : L;
            for (i = 0; i < OR_HC; i++) {
                float e = 0.0f;
                uint32_t j;
                for (j = 0; j < 8u; j++)
                    e += OR_HB[j] * (y[(int32_t)i - 8 - (int32_t)j] + y[(int32_t)i - 7 + (int32_t)j]);
                z[2u * i] += 2.0f * e;
                z[2u * i + 1u] += y[(int32_t)i - 7];
            }
            for (i = 0; i < 15u; i++)
                orv.yh[k][i] = orv.yh[k][OR_HC + i];
        }
    }
    {
        float gain = orv.fgain * (float)(1 << OR_OUT_X);
        for (i = 0; i < CTL; i++) {                       /* the level, to the mix's integers */
            int32_t l = (int32_t)(L[i] * gain), r = (int32_t)(R[i] * gain);
            out[i] += (l + r) >> 1;
            orv.side[i] = (l - r) >> 1;
        }
    }
}
