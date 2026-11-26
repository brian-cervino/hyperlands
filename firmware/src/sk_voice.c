/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK: the SK voices, the drums of the SK-ONE kit, played live from their recipe (the browser prototype's
 * kits.js skStyle; its port and reference: tools/sk_ref.py; the tables: tools/gen_sk_tables.py -> sk_tables.h).
 *
 * A drum is built from a few blocks, each the prototype's own, at 44.1 kHz:
 *   tone    one cycle of its pulse wave (every overtone n at sin(pi n duty) / n, weighted as through a 3.5 kHz
 *           low-pass) read by a phase accumulator, its pitch swept down from f0 to f1 (an exponential, SK_DRUM kq)
 *   thump   a low sine (about 30 Hz) under an exponential decay, from the hit's start
 *   noise   white (kits.js's own LCG, the same values every hit) or one of three looped noise cycles (48 values read at 888 Hz without smoothing: the
 *           hats' metallic sizzle) through up to 3 filters (the prototype's biquads as trapezoidal SVFs, dsp.c)
 *   envelope  the prototype's dB points with a 2.5 ms cut at the end, as amplitudes at every 32-sample block,
 *           interpolated linearly between (the noise may have its own: SNARE)
 * then 8-bit levels (the step from the drum's own peak: the SK-1's grit), the output low-pass (15 or 19 kHz) and
 * the drum's level in the kit, the loudest at -3.4 dBFS (HEADROOM). TUNE moves the tone, the thump and the looped noise's rate
 * (pitch, Q16: 65536 as designed); DECAY reads the envelopes faster or slower (rate, Q16), and the drum ends with
 * them. At 65536 each, every sample is as the prototype's.
 * All products in 32 bits; signals Q14 inside (the drums reach about 3 before their level), Q15 out. */
#include "sk_tables.h"
#include "kv_tables.h"                                   /* (SK-ONE CRUNCH's numbers) */

typedef struct {
    uint16_t i;                  /* the sample, 0 at the hit */
    uint8_t drum, live;          /* the drum (0..SK_NDRUM-1); 0 once it has ended */
    uint32_t ph, thph, lph;      /* tone, thump and loop phases */
    uint32_t tpos;               /* the envelopes' time, Q16 samples (DECAY reads them faster or slower) */
    int32_t sw, thd;             /* the sweep and the thump's decay, Q16 */
    int32_t rng, nlast;          /* the noise's state, its last filtered sample */
    int32_t s[4][2];             /* filter states: the noise's 3, the output's */
    /* SK-ONE CRUNCH (crunch 1): the prototype's crunch, live: two low-passes at 4.2 kHz, read at 9380 Hz (linearly between
     * two samples), 8 bits from the drum's own peak, held until the next */
    uint8_t crunch, pad2[3];
    int32_t cs[2][2], clp, chold;
    uint32_t cacc, ck, crem;
} sk_voice_t;

static __attribute__((noinline)) void sk_strike(sk_voice_t *v, uint32_t drum, uint32_t crunch)
{
    uint32_t i;
    for (i = 0; i < sizeof *v / 4u; i++)
        ((uint32_t *)v)[i] = 0;
    v->drum = (uint8_t)(drum < SK_NDRUM ? drum : 0u);
    v->live = 1;
    v->sw = v->thd = 65536;
    v->rng = 1;                                          /* (only SNARE has white noise: kits.js's first values) */
    v->crunch = (uint8_t)(crunch != 0);
    v->ck = 0xFFFFFFFFu;                                 /* (no sample read yet) */
}

/* SK-ONE CRUNCH: sample i of the crunched drum from x, its sample i (Q15). The 9380 Hz sample q[h] is read at
 * p = h x 44100 / 9380 (k + rem / 938, k <= i), linearly between the low-passed samples k and k + 1, then held */
static inline int32_t sk_crunch(sk_voice_t *v, int32_t x, uint32_t i)
{
    const kv_filt_t *f = &SK_CRUNCH_LP;
    int32_t lp = x, j;
    for (j = 0; j < 2; j++) {                            /* kits KITLP: two passes */
        int32_t v3 = lp - v->cs[j][1];
        int32_t v1 = (f->a1 * v->cs[j][0] + f->a2 * v3) >> 13;
        int32_t v2 = v->cs[j][1] + ((f->a2 * v->cs[j][0] + f->a3 * v3) >> 13);
        v->cs[j][0] = clamp(2 * v1 - v->cs[j][0], -150000, 150000);
        v->cs[j][1] = clamp(2 * v2 - v->cs[j][1], -150000, 150000);
        lp = v2;
    }
    if (i == 0u || (v->cacc += 9380u) >= 44100u) {     /* a new 9380 Hz sample */
        int32_t s, q;
        if (i) {
            v->cacc -= 44100u;
            v->ck += 4u;                                 /* 44100 / 9380 = 4 + 658 / 938 */
            v->crem += 658u;
            if (v->crem >= 938u) {
                v->crem -= 938u;
                v->ck++;
            }
        } else
            v->ck = 0;
        s = v->ck + 1u == i ? v->clp + (((lp - v->clp) * (int32_t)((v->crem * 35773u) >> 10)) >> 15) : lp;
        q = (s * (int32_t)SK_CRUNCH_INV[v->drum] + (1 << 19)) >> 20;
        q = clamp(q, -127, 127);
        v->chold = (q * (int32_t)SK_CRUNCH_STEP[v->drum]) >> 8;
    }
    v->clp = lp;
    return v->chold;
}

/* a trapezoidal SVF step (dsp.c tsvf_lp, with its band and high outputs): kind 0 low, 1 band (k x band: 0 dB at the
 * centre, as the RBJ band-pass), 2 high */
static inline int32_t sk_svf(const sk_filt_t *f, int32_t in, int32_t *st)
{
    int32_t v3 = in - st[1];
    int32_t v1 = (f->a1 * st[0] + f->a2 * v3) >> 13;
    int32_t v2 = st[1] + ((f->a2 * st[0] + f->a3 * v3) >> 13);
    int32_t b = (f->k * v1) >> 12;
    st[0] = clamp(2 * v1 - st[0], -150000, 150000);
    st[1] = clamp(2 * v2 - st[1], -150000, 150000);
    return f->kind == 0 ? v2 : f->kind == 1 ? b : in - b - v2;
}

static inline int32_t sk_env(const int16_t *e, uint32_t i)
{
    int32_t a = e[i >> 5], b = e[(i >> 5) + 1u];
    return a + (((b - a) * (int32_t)(i & 31u)) >> 5);
}

/* n samples of the voice into y (Q15); a voice that has ended writes zeros */
static __attribute__((noinline)) void sk_run(sk_voice_t *v, int32_t *y, uint32_t n, uint32_t pitch, uint32_t rate)
{
    const sk_drum_t *d = &SK_DRUM[v->drum];
    const int16_t *env = SK_ENV + d->env, *nenv = d->nenv != 0xFFFFu ? SK_ENV + d->nenv : 0;
    const int16_t *tone = d->tone >= 0 ? SK_TONE[d->tone] : 0;
    const int16_t *loop = d->nsrc >= 0 ? SK_LOOP[d->nsrc] : 0;
    uint32_t k, i = v->i;
    for (k = 0; k < n; k++, i++) {
        int32_t main = 0, x, nz = 0, q, j;
        uint32_t te = v->tpos >> 16;                     /* the envelopes' sample */
        if (!v->live || te >= d->n || (v->crunch && te >= SK_CRUNCH_N[v->drum])) {
            v->live = 0;
            y[k] = 0;
            continue;
        }
        if (tone) {                                      /* the pitch first, then the wave (as kits.js) */
            uint32_t p, fr;
            int32_t a, b;
            v->ph += (uint32_t)mulq16((int32_t)(d->inc1 + (d->span >> 8) * (uint32_t)(v->sw >> 8)), pitch);
            v->sw = (v->sw * d->kq) >> 15;
            p = v->ph >> 22;
            fr = (v->ph >> 7) & 0x7FFFu;
            a = tone[p];
            b = tone[(p + 1u) & (SK_TABN - 1u)];
            main = ((a + (((b - a) * (int32_t)fr) >> 15)) * d->tg) >> 13;
        }
        if (d->thamp) {                                  /* the thump at t, then on */
            main += (((sine_i(v->thph) * d->thamp) >> 13) * (v->thd >> 1)) >> 15;
            v->thph += (uint32_t)mulq16((int32_t)d->thinc, pitch);
            v->thd = (v->thd * d->thk) >> 15;
        }
        if (d->nsrc > -2) {
            if (loop) {
                v->lph += (uint32_t)mulq16(63340, pitch);   /* 888 Hz x 48 / 44.1 kHz, Q16 */
                if (v->lph >= (48u << 16))
                    v->lph -= 48u << 16;
                nz = loop[v->lph >> 16] >> 1;
            } else {                                     /* kits.js's own noise: its LCG from seed 1, as the hit's */
                v->rng = (int32_t)((uint32_t)v->rng * 1664525u + 1013904223u);
                nz = (int32_t)((uint32_t)v->rng - 0x80000000u) >> 17;
            }
            for (j = 0; j < (int32_t)d->nf; j++)
                nz = sk_svf(&d->f[j], nz, v->s[j]);
            j = nz;                                      /* kits.js reads the previous sample again here and there */
            if (i < SK_HOLDN && (SK_HOLD[i >> 3] >> (i & 7u)) & 1u)
                nz = v->nlast;
            v->nlast = j;
            nz = (nz * d->ng) >> 12;
            if (!nenv)
                main += nz;
        }
        x = (main * (sk_env(env, te) >> 1)) >> 14;
        if (nenv)
            x += (nz * (sk_env(nenv, te) >> 1)) >> 14;
        v->tpos += rate;
        q = (x * (int32_t)d->qinv + (1 << 19)) >> 20;   /* 8-bit levels: rounded as kits.js (half up) */
        x = (q * (int32_t)d->qstep) >> 8;
        x = sk_svf(&d->out, x, v->s[3]);
        y[k] = clamp((x * (int32_t)d->gain) >> 12, -32767, 32767);
        if (v->crunch)
            y[k] = sk_crunch(v, y[k], i);
    }
    v->i = (uint16_t)(i < 65535u ? i : 65535u);
}
