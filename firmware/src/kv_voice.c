/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK: the kit voices, the drums of the prototype's synthesized kits (ANALOG 80 RHYTHM 78 ELECTRO 09 NEON 84 COLD
 * MACHINE), played live from their recipe (the browser prototype's kits.js; its port and reference: tools/kits_ref.py;
 * the tables: tools/gen_kv_tables.py -> kv_tables.h).
 *
 * A drum is one or two layers, each one of kits.js's drum functions as data, summed (the second at its gain), then a
 * room (six early reflections of its low-passed sound, COLD MACHINE's snare) and the kit's level with kits.js's short
 * fade at the end. A layer:
 *   oscillator  a sine swept down from f0 to f (kick, tone), two sines (snare), or six square waves (metal), each from
 *               phase 0 at the hit, as kits.js computes them
 *   noise       kits.js's own LCG from its seed (the same values every hit), at a level, a ramp (the kick's click) or
 *               an exponential (the tone's)
 *   filters     up to two of kits.js's biquads as trapezoidal SVFs, on the noise (or, fall: on everything, metal)
 *   envelopes   the tone's exponential (and its sweep), then one on the filtered part: an exponential, the snare's
 *               gate, the clap's bursts and tail, or the shaker's rise; the kick's swell and its drive (tanh)
 * Slow exponentials step per 32-sample block and ramp linearly inside (as drum_voice.c dv_slow); DECAY scales their
 * taus and the drum's length (rate, Q16: 65536 as designed), TUNE every oscillator (pitch, Q16).
 * Signals Q14 inside, Q15 out (the loudest at -3 dBFS: tools/gen_sk_tables.py HEADROOM). */
#include "kv_tables.h"

typedef struct { int32_t q, a, d; } kv_env_t;            /* q Q30 (per block); a d Q20 (per sample) */

typedef struct {
    uint32_t ph[6];
    uint32_t rng;
    int32_t fs[2][2];
    kv_env_t et, esw, en, ep, etl;                       /* tone, sweep, noise, post, the clap's tail */
    uint32_t kt, ksw, kn, kp, ktl;                       /* their decays per block, Q16 (DECAY applied) */
    uint32_t n;                                          /* the layer's length (DECAY applied) */
    uint32_t pinc[6];                                    /* the oscillators' increments at TUNE (per block) */
    int32_t rsw, rramp, rgf, ratt;                       /* 1 / the swell, the click's ramp, the gate's fade, the rise (Q16) */
    int32_t eb;                                          /* the clap's burst, Q15 */
} kv_lstate_t;

typedef struct {
    uint32_t i, n;                                       /* the sample (0 at the hit), the drum's length (DECAY) */
    uint8_t kit, drum, live, pad;
    uint16_t fade, widx;                                 /* the fade's length, the room's write index */
    int32_t rfade;                                       /* 1 / the fade (Q16) */
    int32_t rs[2];                                       /* the room's low-pass */
    kv_lstate_t l[2];
} kv_voice_t;

/* tau (us) -> per-block decay, Q16 (drum_voice.c dv_kb) */
static uint32_t kv_kb(uint32_t us)
{
    uint32_t x, x2, x3, x4, k;
    if (!us)
        return 65536u;
    x = 47554467u / us;
    if (x > 46000u)
        x = 46000u;
    x2 = (x * x) >> 16;
    x3 = (x2 * x) >> 16;
    x4 = (x3 * x) >> 16;
    k = 65536u - x + (x2 >> 1) - x3 / 6u + x4 / 24u;
    return k > 65535u ? 65535u : k;
}

/* a tau or a length stretched by DECAY (rate Q16: 65536 as designed, more: shorter), in 32 bits (no 64-bit divide on
 * the chip): x 256 over rate / 256 (taus up to 16 s, rates 0.5 .. 2: within 0.4 %) */
static uint32_t kv_tau(uint32_t tau, uint32_t rate)
{
    uint32_t r = rate >> 8;
    return tau ? tau * 256u / (r ? r : 1u) : 0u;
}

static __attribute__((noinline)) void kv_strike(kv_voice_t *v, uint32_t kit, uint32_t drum, uint32_t rate)
{
    const kv_drum_t *d;
    uint32_t i;
    for (i = 0; i < sizeof *v / 4u; i++)
        ((uint32_t *)v)[i] = 0;
    v->kit = (uint8_t)(kit < KV_NKIT ? kit : 0u);
    v->drum = (uint8_t)(drum & 7u);
    d = &KV_DRUM[v->kit][v->drum];
    v->n = kv_tau(d->n, rate);
    v->fade = (uint16_t)(v->n < d->fade ? v->n : d->fade);
    v->rfade = v->fade ? (int32_t)(65536u / v->fade) : 0;
    v->live = 1;
    for (i = 0; i < d->nl; i++) {
        const kv_layer_t *L = &KV_LAYER[d->layer + i];
        kv_lstate_t *s = &v->l[i];
        s->rng = L->seed;
        s->n = kv_tau(L->n, rate);
        s->et.q = s->esw.q = s->en.q = s->ep.q = 1 << 30;
        s->etl.q = 1 << 30;
        s->kt = kv_kb(kv_tau(L->tau_t, rate));
        s->ksw = kv_kb(L->tau_sw);                       /* (the sweep: not stretched) */
        s->kn = kv_kb(kv_tau(L->tau_n, rate));
        s->kp = kv_kb(kv_tau(L->tau_p, rate));
        s->ktl = kv_kb(kv_tau(L->tau_tail, rate));
        s->rsw = L->swell ? (int32_t)(65536u / L->swell) : 0;
        s->rramp = L->ramp ? (int32_t)(655360u / (L->ramp * 10u - 6u)) : 0;   /* (176.4 samples: 4 ms) */
        s->rgf = L->gfade ? (int32_t)(65536u / L->gfade) : 0;
        s->ratt = L->att ? (int32_t)(65536u / L->att) : 0;
    }
}

static inline void kv_block(kv_env_t *e, uint32_t kb)
{
    e->a = e->q >> 10;
    e->q = mulq16(e->q, kb);
    e->d = ((e->q >> 10) - e->a) >> CTL_LOG2;
}

/* a filter step (sk_voice.c sk_svf) */
static inline int32_t kv_svf(const kv_filt_t *f, int32_t in, int32_t *st)
{
    int32_t v3 = in - st[1];
    int32_t v1 = (f->a1 * st[0] + f->a2 * v3) >> 13;
    int32_t v2 = st[1] + ((f->a2 * st[0] + f->a3 * v3) >> 13);
    int32_t b = (f->k * v1) >> 12;
    st[0] = clamp(2 * v1 - st[0], -150000, 150000);
    st[1] = clamp(2 * v2 - st[1], -150000, 150000);
    return f->kind == 0 ? v2 : f->kind == 1 ? b : in - b - v2;
}

/* one block of layer L from sample i0, n samples, added into out at its gain lg (Q12). Each part in a loop of its own
 * (the oscillator, the noise, the filters, the envelope), as drum_voice.c's runs: no decisions per sample */
static void kv_layer_run(const kv_layer_t *L, kv_lstate_t *s, uint32_t i0, uint32_t n, int32_t lg, int32_t *out)
{
    int32_t t[CTL], y[CTL];
    uint32_t k, m, j, hasn;
    if (i0 >= s->n)
        return;
    m = s->n - i0 < n ? s->n - i0 : n;
    switch (L->osc) {
    case 1: {                                            /* the swept sine: the pitch, then the wave (kits.js) */
        uint32_t ph = s->ph[0], p0 = s->pinc[0], p1 = s->pinc[1];
        int32_t e = s->esw.a, de = s->esw.d, g = L->g[0];
        for (k = 0; k < m; k++) {
            ph += p0 + (uint32_t)mulq16((int32_t)p1, (uint32_t)(e >> 4));
            e += de;
            t[k] = (sine_i(ph) * g) >> 13;
        }
        s->ph[0] = ph;
        s->esw.a = e;
        break;
    }
    case 2: {                                            /* two sines at t, from phase 0 */
        uint32_t a = s->ph[0], b = s->ph[1], pa = s->pinc[0], pb = s->pinc[1];
        int32_t ga = L->g[0], gb = L->g[1];
        for (k = 0; k < m; k++) {
            t[k] = (sine_i(a) * ga + sine_i(b) * gb) >> 13;
            a += pa;
            b += pb;
        }
        s->ph[0] = a;
        s->ph[1] = b;
        break;
    }
    case 3: {                                            /* six squares: + while sin >= 0 (a phase's top bit clear) */
        uint32_t p0 = s->ph[0], p1 = s->ph[1], p2 = s->ph[2], p3 = s->ph[3], p4 = s->ph[4], p5 = s->ph[5];
        uint32_t i0c = s->pinc[0], i1 = s->pinc[1], i2 = s->pinc[2], i3 = s->pinc[3], i4 = s->pinc[4], i5 = s->pinc[5];
        int32_t g = L->g[0];
        for (k = 0; k < m; k++) {
            int32_t c = 3 - (int32_t)((p0 >> 31) + (p1 >> 31) + (p2 >> 31) + (p3 >> 31) + (p4 >> 31) + (p5 >> 31));
            t[k] = c * 2 * g;                            /* (6 - 2 x the negatives) x g, as six +-g */
            p0 += i0c, p1 += i1, p2 += i2, p3 += i3, p4 += i4, p5 += i5;
        }
        s->ph[0] = p0, s->ph[1] = p1, s->ph[2] = p2, s->ph[3] = p3, s->ph[4] = p4, s->ph[5] = p5;
        break;
    }
    default:
        for (k = 0; k < m; k++)
            t[k] = 0;
        break;
    }
    if (L->osc && L->tau_t) {                            /* the tone's exponential (Q20 -> Q14) */
        int32_t e = s->et.a, de = s->et.d;
        for (k = 0; k < m; k++) {
            t[k] = (t[k] * (e >> 6)) >> 14;
            e += de;
        }
        s->et.a = e;
    }
    if (L->swell && i0 < L->swell)
        for (k = 0; k < m && i0 + k < L->swell; k++)
            t[k] = (t[k] * (((int32_t)(i0 + k) * s->rsw) >> 4)) >> 12;
    hasn = L->nenv && (L->nenv != 3 || i0 < L->ramp);
    if (hasn) {                                          /* kits.js's LCG: s / 2^31 - 1, at its level */
        uint32_t r = s->rng, mm = L->nenv == 3 && L->ramp - i0 < m ? L->ramp - i0 : m;
        int32_t ng = L->ng;
        for (k = 0; k < mm; k++) {
            r = r * 1664525u + 1013904223u;
            y[k] = (((int32_t)(r - 0x80000000u) >> 17) * ng) >> 12;
        }
        for (; k < m; k++)
            y[k] = 0;
        s->rng = r;
        if (L->nenv == 2) {                              /* .. under its exponential */
            int32_t e = s->en.a, de = s->en.d;
            for (k = 0; k < m; k++) {
                y[k] = (y[k] * (e >> 6)) >> 14;
                e += de;
            }
            s->en.a = e;
        } else if (L->nenv == 3)                         /* .. the click: 1 - t / 4 ms (176.4 samples) */
            for (k = 0; k < mm; k++)
                y[k] = (y[k] * (65536 - (int32_t)(i0 + k) * s->rramp)) >> 16;
    } else
        for (k = 0; k < m; k++)
            y[k] = 0;
    if (L->fall)
        for (k = 0; k < m; k++)
            y[k] += t[k];
    for (j = 0; j < L->nf; j++) {                        /* the filters, a loop each */
        const kv_filt_t *f = &L->f[j];
        int32_t a1 = f->a1, a2 = f->a2, a3 = f->a3, kk = f->k, s0 = s->fs[j][0], s1 = s->fs[j][1];
        uint32_t kind = f->kind;
        for (k = 0; k < m; k++) {
            int32_t in = y[k], v3 = in - s1;
            int32_t v1 = (a1 * s0 + a2 * v3) >> 13;
            int32_t v2 = s1 + ((a2 * s0 + a3 * v3) >> 13);
            int32_t b = (kk * v1) >> 12;
            s0 = clamp(2 * v1 - s0, -150000, 150000);
            s1 = clamp(2 * v2 - s1, -150000, 150000);
            y[k] = kind == 0 ? v2 : kind == 1 ? b : in - b - v2;
        }
        s->fs[j][0] = s0;
        s->fs[j][1] = s1;
    }
    switch (L->post) {
    case 1: {                                            /* an exponential */
        int32_t e = s->ep.a, de = s->ep.d;
        for (k = 0; k < m; k++) {
            y[k] = (y[k] * (e >> 6)) >> 14;
            e += de;
        }
        s->ep.a = e;
        break;
    }
    case 2: {                                            /* the snare's gate: at least .55 until it, then a 12 ms fade */
        int32_t e = s->ep.a, de = s->ep.d, gl = L->glvl >> 1;
        for (k = 0; k < m; k++) {
            uint32_t i = i0 + k;
            int32_t g = e >> 6;
            e += de;
            if (i < L->gate)
                g = g > gl ? g : gl;
            else if (i < (uint32_t)L->gate + L->gfade)
                g = gl - ((gl * (((int32_t)(i - L->gate) * s->rgf) >> 4)) >> 12);
            else
                g = 0;
            y[k] = (y[k] * g) >> 14;
        }
        s->ep.a = e;
        break;
    }
    case 3: {                                            /* the clap: its bursts (restarted at each), then the tail */
        int32_t eb = s->eb, gl = L->glvl >> 1, tl = L->tlvl >> 1, et = s->etl.a, det = s->etl.d;
        for (k = 0; k < m; k++) {
            uint32_t i = i0 + k, b;
            int32_t e;
            for (b = 0; b < L->bursts; b++)
                if (i == L->bstart[b])
                    eb = 32767;
            e = eb >> 1;
            eb = (eb * 32642) >> 15;                     /* exp(-170 t) */
            if (i >= L->t0) {
                int32_t tt;
                if (L->gate) {
                    uint32_t q = i - L->t0;
                    tt = q < L->gate ? gl : q < (uint32_t)L->gate + L->gfade ?
                         gl - ((gl * (((int32_t)(q - L->gate) * s->rgf) >> 4)) >> 12) : 0;
                } else {
                    tt = (tl * (et >> 6)) >> 14;
                    et += det;
                }
                e = e > tt ? e : tt;
            }
            y[k] = (y[k] * e) >> 14;
        }
        s->eb = eb;
        s->etl.a = et;
        break;
    }
    case 4: {                                            /* the shaker: its rise, then the exponential */
        int32_t e = s->ep.a, de = s->ep.d;
        for (k = 0; k < m; k++) {
            uint32_t i = i0 + k;
            int32_t g = e >> 6;
            e += de;
            if (i < L->att)
                g = (g * (((int32_t)i * s->ratt) >> 4)) >> 12;
            y[k] = (y[k] * g) >> 14;
        }
        s->ep.a = e;
        break;
    }
    }
    if (!L->fall && L->osc)
        for (k = 0; k < m; k++)
            y[k] += t[k];
    if (L->drive) {                                      /* tanh(v drive) / tanh(drive) */
        int32_t dg = L->drive, di = L->dinv;
        for (k = 0; k < m; k++)
            y[k] = (softclip((y[k] * dg) >> 11) * di) >> 13;
    }
    for (k = 0; k < m; k++)
        out[k] += (y[k] * lg) >> 12;
}

/* n samples (a block) of the voice into y (Q15); room: the part's room line (KV_ROOMN), or 0 */
static __attribute__((noinline)) void kv_run(kv_voice_t *v, int32_t *y, uint32_t n, uint32_t pitch, int16_t *room)
{
    const kv_drum_t *d = &KV_DRUM[v->kit][v->drum];
    uint32_t k, l, i0 = v->i, m;
    int32_t gain = d->gain;
    if (n > CTL)
        n = CTL;
    for (k = 0; k < n; k++)
        y[k] = 0;
    if (!v->live || i0 >= v->n) {
        v->live = 0;
        return;
    }
    for (l = 0; l < d->nl; l++) {                        /* the slow envelopes: this block's ramps; TUNE; the layer */
        kv_lstate_t *s = &v->l[l];
        const kv_layer_t *L = &KV_LAYER[d->layer + l];
        uint32_t j;
        for (j = 0; j < 6u; j++)
            s->pinc[j] = (uint32_t)mulq16((int32_t)L->inc[j], pitch);
        kv_block(&s->et, s->kt);
        kv_block(&s->esw, s->ksw);
        kv_block(&s->en, s->kn);
        kv_block(&s->ep, s->kp);
        if (i0 >= L->t0)
            kv_block(&s->etl, s->ktl);
        kv_layer_run(L, s, i0, n, d->lg[l], y);
    }
    m = v->n - i0 < n ? v->n - i0 : n;
    if (d->room && room)                                 /* six reflections of the low-passed sound */
        for (k = 0; k < m; k++) {
            int32_t w = kv_svf(&d->rlp, y[k], v->rs), r = 0, tp;
            room[v->widx] = (int16_t)clamp(w, -32768, 32767);
            for (tp = 0; tp < KV_TAPS; tp++) {
                int32_t at = (int32_t)v->widx - (int32_t)KV_TAP_N[tp];
                if (at < 0)
                    at += KV_ROOMN;
                if (i0 + k >= KV_TAP_N[tp])
                    r += room[at] * KV_TAP_G[tp];
            }
            y[k] += ((r >> 12) * d->rmix) >> 12;
            if (++v->widx >= KV_ROOMN)
                v->widx = 0;
        }
    for (k = 0; k < m; k++) {                            /* the kit's level; kits.js norm: a short fade to the end */
        int32_t x = (y[k] * gain) >> 12;
        if (i0 + k + v->fade >= v->n)
            x = (x * (((int32_t)(v->n - 1u - i0 - k) * v->rfade) >> 4)) >> 12;
        y[k] = clamp(x, -32767, 32767);
    }
    v->i = i0 + n;
    if (v->i >= v->n)
        v->live = 0;
}
