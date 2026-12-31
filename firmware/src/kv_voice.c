/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK: the kit voices, the drums of the prototype's synthesized kits (ANALOG 80 RHYTHM 78 ELECTRO 09 NEON 84 COLD
 * MACHINE GLITCH POP MICRO CUTS INDUSTRIAL ACOUSTIC), played live from their recipe (the browser prototype's kits.js; its port and
 * reference: tools/kits_ref.py; the tables: tools/gen_kv_tables.py -> kv_tables.h).
 *
 * A drum is one or two layers, each one of kits.js's drum functions as data, summed (the second at its gain), then the
 * kit's level with kits.js's short fade at the end. A layer:
 *   oscillator  a sine (or a square) swept down from f0 to f (kick, tone, sweep), one or two sines (snare, brush), six
 *               square waves (metal), up to seven decaying partials (the first may sweep; the cymbal's and its ping), or the scrape's four sines that wobble (a random
 *               walk every 64 samples), each from phase 0 at the hit, as kits.js computes them
 *   noise       kits.js's own LCG from its seed (the same values every hit), at a level, a ramp (the kick's click), an
 *               exponential (the tone's, the click's, with its three impulses), or the crackle's sparse dust
 *   filters     up to two of kits.js's biquads as trapezoidal SVFs, on the noise (or, fall: on everything, metal, the
 *               cymbal); the cymbal's noise first through a bank of up to three bands, summed
 *   envelopes   the tone's exponential (and its sweep), then one on the filtered part: an exponential, the snare's
 *               gate, the clap's bursts and tail, the shaker's rise, the scrape's; the kick's swell and its drive (tanh)
 *   wrappers    a bit crush (held at its rate, its bits from full scale), a stutter (copies of its first gate, each
 *               quieter: the first recorded into the part's line and played again), a room (six early reflections of its
 *               low-passed sound, in the same line)
 * Each part runs as a loop of its own over the block (as drum_voice.c's runs). Slow exponentials step per 32-sample
 * block and ramp linearly inside (as dv_slow); DECAY scales their taus and the layers' lengths (rate, Q16: 65536 as
 * designed), TUNE every oscillator (pitch, Q16). Signals Q14 inside, Q15 out (the loudest at -3 dBFS:
 * tools/gen_sk_tables.py HEADROOM). */
#include "kv_tables.h"

typedef struct { int32_t q, a, d; } kv_env_t;            /* q Q30 (per block); a d Q20 (per sample) */

typedef struct {
    uint32_t rng, rng2;                                  /* the noise's LCG; the scrape's wobble (its later values) */
    int32_t fs[2][2], rs[2], bs[3][2];                   /* the filters', the room's low-pass's, the noise bank's states */
    kv_env_t et, esw, en, ep, etl;                       /* tone, sweep, noise, post, the clap's tail */
    uint32_t kt, ksw, kn, kp, ktl;                       /* their decays per block, Q16 (DECAY applied) */
    uint32_t n, nout;                                    /* the source's length, the layer's (DECAY applied) */
    uint32_t pinc[8], pspan;                             /* the oscillators' increments at TUNE (the first partial's sweep) */
    int32_t rsw, rramp, rgf, ratt;                       /* 1 / the swell, the click's ramp, the gate's fade, the rise (Q16) */
    int32_t eb, cc, ch;                                  /* the clap's burst (Q15); the crush's count (Q16) and hold */
    uint16_t widx, pad;                                  /* the line's write index (room); the rise's shift */
    union {                                              /* (a layer has one oscillator: its state only) */
        uint32_t ph[8];                                  /* sines, squares */
        struct {
            uint32_t ph[7];
            kv_env_t pe[7];                              /* each partial's exponential */
            uint32_t kpe[7];
        } p;
        struct {
            uint32_t winc[4];                            /* the wobbled increments */
            int32_t w;                                   /* the wobble (Q16) */
        } sc;
    };
} kv_lstate_t;

typedef struct {
    uint32_t i, n;                                       /* the sample (0 at the hit), the drum's length (DECAY) */
    uint8_t kit, drum, live, pad;
    uint16_t fade, pad2;                                 /* the fade's length */
    int32_t rfade;                                       /* 1 / the fade (Q16) */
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

/* a kit's drum: 0..7 its lanes' (KV_DRUM), 8..13 its signature hits (KV_XDRUM, Hyperlands Dec 15; kit KV_NKIT: SK-ONE's) */
static inline const kv_drum_t *kv_def(uint32_t kit, uint32_t drum)
{
    return drum < 8u ? &KV_DRUM[kit < KV_NKIT ? kit : 0u][drum] : &KV_XDRUM[kit <= KV_NKIT ? kit : 0u][(drum - 8u) % KV_NX];
}

static __attribute__((noinline)) void kv_strike(kv_voice_t *v, uint32_t kit, uint32_t drum, uint32_t rate)
{
    const kv_drum_t *d;
    uint32_t i, j;
    for (i = 0; i < sizeof *v / 4u; i++)
        ((uint32_t *)v)[i] = 0;
    v->kit = (uint8_t)(kit <= KV_NKIT ? kit : 0u);
    v->drum = (uint8_t)(drum < 8u + KV_NX ? drum : 0u);
    if (v->kit == KV_NKIT && v->drum < 8u)
        v->kit = 0;
    d = kv_def(v->kit, v->drum);
    v->live = 1;
    v->n = 0;
    for (i = 0; i < KV_DL[d->l].nl; i++) {
        const kv_layer_t *L = &KV_LAYER[d->layer + i];
        const kv_la_t *A = &KV_LA[L->a];                /* (its shared rows: gen_kv_tables.py) */
        const kv_lb_t *B = &KV_LB[L->b];
        const kv_lc_t *C = &KV_LC[L->c];
        const kv_ld_t *D = &KV_LD[L->d];
        const kv_rare_t *X = &KV_RARE[L->x];
        const kv_rp_t *Xp = &KV_RP[X->p];
        const kv_rq_t *Xq = &KV_RQ[X->q];
        const kv_rs_t *Xs = &KV_RS[X->s];
        kv_lstate_t *s = &v->l[i];
        s->rng = B->seed;
        s->rng2 = Xs->seed2;
        if (C->stn) {                                    /* (a stutter keeps its times; its source: its first gate) */
            s->n = Xs->stgate;
            s->nout = KV_U[D->nout];
        } else {
            s->n = kv_tau(KV_U[D->n], rate);
            s->nout = kv_tau(KV_U[D->nout], rate);
        }
        if (s->nout > v->n)
            v->n = s->nout;
        s->et.q = s->esw.q = s->en.q = s->ep.q = s->etl.q = 1 << 30;
        s->kt = kv_kb(kv_tau(KV_U[C->tau_t], rate));
        s->ksw = kv_kb(KV_U[C->tau_sw]);                 /* (the sweep: not stretched) */
        s->kn = kv_kb(kv_tau(KV_U[B->tau_n], rate));
        s->kp = kv_kb(kv_tau(KV_U[L->tau_p], rate));
        s->ktl = kv_kb(kv_tau(Xs->tau_tail, rate));
        if (B->osc == 4)
            for (j = 0; j < A->np; j++) {
                s->p.ph[j] = KV_U[A->poff + j];         /* (sin(2 pi f t + its offset)) */
                s->p.pe[j].q = 1 << 30;
                s->p.kpe[j] = kv_kb(kv_tau(KV_U[L->ptau + j], rate));
            }
        s->rsw = Xp->swell ? (int32_t)(65536u / Xp->swell) : 0;
        s->rramp = Xs->ramp ? (int32_t)(655360u / (Xs->ramp * 10u - 6u)) : 0;   /* (176.4 samples: 4 ms) */
        s->rgf = Xp->gfade ? (int32_t)(65536u / Xp->gfade) : 0;
        s->ratt = Xq->att ? (int32_t)(Xq->att >= 4096u ? (1u << 20) / Xq->att : 65536u / Xq->att) : 0;
        s->pad = Xq->att >= 4096u ? 8u : 4u;              /* (Hyperlands, Dec 15: a rise over ~0.1 s in Q20, else 1 / its
                                                          * length lost up to half and the sound jumped at its end; the
                                                          * shorter ones as before, bit for bit) */
    }
    v->fade = (uint16_t)(v->n < KV_DN[d->n].fade ? v->n : KV_DN[d->n].fade);
    v->rfade = v->fade ? (int32_t)(65536u / v->fade) : 0;
}

/* a sine by plain lookup (the 1024-point table, no interpolation: about -55 dB of distortion, dsp.c sine_i's note),
 * for the partials, the scrape and every driven layer: metal, wood and saturation, where it is not heard and it costs
 * half */
#define KV_SIN(ph) ((int32_t)SINE[(ph) >> 22])
/* (Hyperlands, Dec 9, a busy loop: ACOUSTIC's kick and hats twice the other kits' cost) an exponential (Q20)
 * under -60 dB: its layer is not heard in a mix; not computed from then on (it only falls) */
#define KV_GONE 1048

static inline void kv_block(kv_env_t *e, uint32_t kb)
{
    int32_t diff;
    e->a = e->q >> 10;
    e->q = mulq16(e->q, kb);
    diff = (e->q >> 10) - e->a;
    e->d = (diff + (diff < 0 ? (1 << CTL_LOG2) - 1 : 0)) >> CTL_LOG2;   /* rounded toward 0: the ramp never passes its
                                                          * end, so a decay never crosses below 0 (Nov 26: it did, by a
                                                          * step, and a sweep read the negative as a huge pitch: crackle) */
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

/* the source of layer L (its oscillator, noise, filters, envelopes, drive, crush) for m samples from i0 into y, Q14 */
static void kv_source(const kv_layer_t *L, kv_lstate_t *s, uint32_t i0, uint32_t m, int32_t *y)
{
    const kv_la_t *A = &KV_LA[L->a];
    const kv_lb_t *B = &KV_LB[L->b];
    const kv_lc_t *C = &KV_LC[L->c];
    const kv_rare_t *X = &KV_RARE[L->x];                 /* (the settings few layers have) */
    const kv_rp_t *Xp = &KV_RP[X->p];
    const kv_rq_t *Xq = &KV_RQ[X->q];
    const kv_rs_t *Xs = &KV_RS[X->s];
    int32_t t[CTL], wf[CTL];
    uint32_t k, j, hasn;
    int gone = B->osc && B->osc != 5u && KV_U[C->tau_t] && s->et.a < KV_GONE && s->et.d <= 0;   /* (Dec 9: the tone faded under
                                                         * -60 dB: its oscillators not run any more) */
    if (gone) {
        for (k = 0; k < m; k++)
            t[k] = 0;
        s->et.a += s->et.d * (int32_t)m;
    } else
    switch (B->osc) {
    case 1: {                                            /* the swept sine (square): the pitch, then the wave */
        uint32_t ph = s->ph[0], p0 = s->pinc[0], p1 = s->pinc[1];
        int32_t e = s->esw.a, de = s->esw.d, g = A->g[0];
        for (k = 0; k < m; k++) {
            ph += p0 + (uint32_t)mulq16((int32_t)p1, (uint32_t)(e >> 4));
            e += de;
            t[k] = A->sq ? (ph < 0x80000000u ? g << 2 : -(g << 2)) : ((A->drive ? KV_SIN(ph) : sine_i(ph)) * g) >> 13;
        }
        s->ph[0] = ph;
        s->esw.a = e;
        break;
    }
    case 2: {                                            /* one or two sines at t, from phase 0 */
        uint32_t a = s->ph[0], b = s->ph[1], pa = s->pinc[0], pb = s->pinc[1];
        int32_t ga = A->g[0], gb = A->g[1];
        if (A->drive)                                    /* (driven: the plain lookup, as KV_SIN) */
            for (k = 0; k < m; k++) {
                t[k] = (KV_SIN(a) * ga + (gb ? KV_SIN(b) * gb : 0)) >> 13;
                a += pa;
                b += pb;
            }
        else
            for (k = 0; k < m; k++) {
                t[k] = (sine_i(a) * ga + (gb ? sine_i(b) * gb : 0)) >> 13;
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
        int32_t g = A->g[0];
        for (k = 0; k < m; k++) {
            int32_t c = 3 - (int32_t)((p0 >> 31) + (p1 >> 31) + (p2 >> 31) + (p3 >> 31) + (p4 >> 31) + (p5 >> 31));
            t[k] = c * 2 * g;                            /* (6 - 2 x the negatives) x g, as six +-g */
            p0 += i0c, p1 += i1, p2 += i2, p3 += i3, p4 += i4, p5 += i5;
        }
        s->ph[0] = p0, s->ph[1] = p1, s->ph[2] = p2, s->ph[3] = p3, s->ph[4] = p4, s->ph[5] = p5;
        break;
    }
    case 4:                                              /* partials, each at its level under its exponential */
        for (k = 0; k < m; k++)
            t[k] = 0;
        for (j = 0; j < A->np; j++) {
            uint32_t ph = s->p.ph[j], pi = s->pinc[j];
            int32_t e = s->p.pe[j].a, de = s->p.pe[j].d, a = KV_PA[L->pa + j];
            if (j == 0 && C->psw) {                      /* swept: sin(2 pi f(t) t), f(t) = f + (f0 - f) e(t), as kits.js */
                int32_t es = s->esw.a, des = s->esw.d;
                for (k = 0; k < m; k++) {
                    uint32_t fi = pi + (uint32_t)mulq16((int32_t)s->pspan, (uint32_t)(es >> 4));
                    t[k] += (((KV_SIN(fi * (i0 + k) + KV_U[A->poff]) * a) >> 13) * (e >> 6)) >> 14;
                    es += des;
                    e += de;
                }
                s->esw.a = es;
            } else if (e < KV_GONE && de <= 0) {        /* (Hyperlands, Dec 9: a partial faded under -60 dB: not
                                                         * computed any more; its exponential still counted down) */
                e += de * (int32_t)m;
                ph += pi * m;
            } else
                for (k = 0; k < m; k++) {
                    t[k] += (((KV_SIN(ph) * a) >> 13) * (e >> 6)) >> 14;
                    ph += pi;
                    e += de;
                }
            s->p.ph[j] = ph;
            s->p.pe[j].a = e;
        }
        break;
    case 5:                                              /* the scrape: four sines at f (1 + w / 100) t, w a walk */
        for (k = 0; k < m; k++) {
            uint32_t i = i0 + k;
            int32_t v = 0, aw;
            if ((i & 63u) == 0) {                        /* every 64 samples: w += (r / 2 - w) x 0.3 */
                int32_t r, f;
                s->rng2 = s->rng2 * 1664525u + 1013904223u;
                r = (int32_t)(s->rng2 - 0x80000000u) >> 15;   /* (Q16) */
                s->sc.w += (((r >> 1) - s->sc.w) * 19661) >> 16;
                f = (s->sc.w * 655) >> 16;               /* w / 100 (Q16), without a divide */
                for (j = 0; j < 4u; j++)
                    s->sc.winc[j] = s->pinc[j] + (uint32_t)(f < 0 ? -mulq16((int32_t)s->pinc[j], (uint32_t)-f)
                                                                  : mulq16((int32_t)s->pinc[j], (uint32_t)f));
            }
            for (j = 0; j < (uint32_t)A->g[1]; j++)
                v += KV_SIN(s->sc.winc[j] * i + KV_U[A->poff + j]);
            t[k] = (v * A->g[0]) >> 13;
            aw = s->sc.w < 0 ? -s->sc.w : s->sc.w;
            wf[k] = 9011 + ((aw * 14746) >> 16);         /* .55 + .45 |w| 2, Q14 */
        }
        break;
    default:
        for (k = 0; k < m; k++)
            t[k] = 0;
        break;
    }
    if (B->osc && KV_U[C->tau_t] && !gone) {             /* the tone's exponential (Q20 -> Q14) */
        int32_t e = s->et.a, de = s->et.d;
        for (k = 0; k < m; k++) {
            t[k] = (t[k] * (e >> 6)) >> 14;
            e += de;
        }
        s->et.a = e;
    }
    if (Xp->swell && i0 < Xp->swell)
        for (k = 0; k < m && i0 + k < Xp->swell; k++)
            t[k] = (t[k] * (((int32_t)(i0 + k) * s->rsw) >> 4)) >> 12;
    hasn = B->nenv && (B->nenv != 3 || i0 < Xs->ramp);
    if (hasn && B->nenv == 2 && s->en.a < KV_GONE && s->en.d <= 0) {   /* (Dec 9) the noise faded under -60 dB: its
                                                         * generator and bands (the cymbal's) not run any more */
        s->en.a += s->en.d * (int32_t)m;
        hasn = 0;
    }
    if (hasn && B->nenv == 4) {                          /* the crackle: a spark when the walk's die says so */
        uint32_t r = s->rng;
        int32_t e = s->en.a, de = s->en.d, dens = (int32_t)Xp->dens;
        for (k = 0; k < m; k++) {
            uint32_t thr = (uint32_t)mulq16(dens, (uint32_t)(e >> 4));
            e += de;
            r = r * 1664525u + 1013904223u;
            if (r < thr) {
                r = r * 1664525u + 1013904223u;
                y[k] = r > 0x80000000u ? 16384 : -16384;
            } else
                y[k] = 0;
        }
        s->rng = r;
        s->en.a = e;
    } else if (hasn) {                                   /* kits.js's LCG: s / 2^31 - 1, at its level */
        uint32_t r = s->rng, mm = B->nenv == 3 && Xs->ramp - i0 < m ? Xs->ramp - i0 : m;
        int32_t ng = C->ng;
        for (k = 0; k < mm; k++) {
            r = r * 1664525u + 1013904223u;
            y[k] = (((int32_t)(r - 0x80000000u) >> 17) * ng) >> 12;
        }
        for (; k < m; k++)
            y[k] = 0;
        s->rng = r;
        if (C->nbank) {                                  /* the cymbal: the noise through a bank of bands, summed */
            uint32_t b;
            for (k = 0; k < m; k++) {
                int32_t in = y[k], sum = 0;
                for (b = 0; b < C->nbank; b++)
                    sum += kv_svf(&KV_FILT[Xq->fb[b]], in, s->bs[b]);
                y[k] = sum;
            }
        }
        if (B->nenv == 2) {                              /* .. under its exponential */
            int32_t e = s->en.a, de = s->en.d;
            for (k = 0; k < m; k++) {
                y[k] = (y[k] * (e >> 6)) >> 14;
                e += de;
            }
            s->en.a = e;
        } else if (B->nenv == 3)                         /* .. the click: 1 - t / 4 ms (176.4 samples) */
            for (k = 0; k < mm; k++)
                y[k] = (y[k] * (65536 - (int32_t)(i0 + k) * s->rramp)) >> 16;
    } else
        for (k = 0; k < m; k++)
            y[k] = 0;
    if (A->imp && i0 < 3u) {                             /* the click's impulses: 1, -0.8, 0.5 */
        static const int16_t IMP[3] = {16384, -13107, 8192};
        for (k = 0; k < m && i0 + k < 3u; k++)
            y[k] += IMP[i0 + k];
    }
    if (A->fall)
        for (k = 0; k < m; k++)
            y[k] += t[k];
    for (j = 0; j < C->nf; j++) {                        /* the filters, a loop each */
        const kv_filt_t *f = &KV_FILT[j ? B->f1 : L->f0];
        int32_t a1 = f->a1, a2 = f->a2, a3 = f->a3, kk = f->k, s0 = s->fs[j][0], s1 = s->fs[j][1];
        uint32_t kind = f->kind;
#define KV_FRUN(OUT) for (k = 0; k < m; k++) { \
            int32_t in = y[k], v3 = in - s1; \
            int32_t v1 = (a1 * s0 + a2 * v3) >> 13; \
            int32_t v2 = s1 + ((a2 * s0 + a3 * v3) >> 13); \
            s0 = clamp(2 * v1 - s0, -150000, 150000); \
            s1 = clamp(2 * v2 - s1, -150000, 150000); \
            y[k] = OUT; \
        }
        if (kind == 0) KV_FRUN(v2)
        else if (kind == 1) KV_FRUN((kk * v1) >> 12)
        else KV_FRUN(in - ((kk * v1) >> 12) - v2)
#undef KV_FRUN
        s->fs[j][0] = s0;
        s->fs[j][1] = s1;
    }
    switch (B->post) {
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
        int32_t e = s->ep.a, de = s->ep.d, gl = Xp->glvl >> 1;
        for (k = 0; k < m; k++) {
            uint32_t i = i0 + k;
            int32_t g = e >> 6;
            e += de;
            if (i < Xp->gate)
                g = g > gl ? g : gl;
            else if (i < (uint32_t)Xp->gate + Xp->gfade)
                g = gl - ((gl * (((int32_t)(i - Xp->gate) * s->rgf) >> 4)) >> 12);
            else
                g = 0;
            y[k] = (y[k] * g) >> 14;
        }
        s->ep.a = e;
        break;
    }
    case 3: {                                            /* the clap: its bursts (restarted at each), then the tail */
        int32_t eb = s->eb, gl = Xp->glvl >> 1, tl = Xs->tlvl >> 1, et = s->etl.a, det = s->etl.d;
        for (k = 0; k < m; k++) {
            uint32_t i = i0 + k, b;
            int32_t e;
            for (b = 0; b < Xq->bursts; b++)
                if (i == Xs->bstart[b])
                    eb = 32767;
            e = eb >> 1;
            eb = (eb * 32642) >> 15;                     /* exp(-170 t) */
            if (i >= Xs->t0) {
                int32_t tt;
                if (Xp->gate) {
                    uint32_t q = i - Xs->t0;
                    tt = q < Xp->gate ? gl : q < (uint32_t)Xp->gate + Xp->gfade ?
                         gl - ((gl * (((int32_t)(q - Xp->gate) * s->rgf) >> 4)) >> 12) : 0;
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
    case 4:                                              /* the shaker, the brush: a rise, then the exponential */
    case 5: {                                            /* the scrape: the tone too, and its wobble */
        int32_t e = s->ep.a, de = s->ep.d;
        for (k = 0; k < m; k++) {
            uint32_t i = i0 + k;
            int32_t g = e >> 6;
            e += de;
            if (i < Xq->att)
                g = (g * (((int32_t)i * s->ratt) >> s->pad)) >> 12;
            if (B->post == 5)
                y[k] = ((((y[k] + t[k]) * g) >> 14) * wf[k]) >> 14;
            else
                y[k] = (y[k] * g) >> 14;
        }
        s->ep.a = e;
        break;
    }
    }
    if (!A->fall && B->osc && B->post != 5)
        for (k = 0; k < m; k++)
            y[k] += t[k];
    if (A->drive) {                                      /* tanh(v drive) / tanh(drive) */
        int32_t dg = A->drive, di = A->dinv;
        for (k = 0; k < m; k++)
            y[k] = (softclip((y[k] * dg) >> 11) * di) >> 13;
    }
    if (B->crsh) {                                       /* the crush: held at its rate, its bits from full scale */
        int32_t cc = s->cc, h = s->ch, sh = B->crsh, st = (int32_t)Xq->crst;
        for (k = 0; k < m; k++) {
            if (cc <= 0) {
                int32_t x = clamp(y[k], -16384, 16384);
                h = ((x + (1 << (sh - 1))) >> sh) << sh;
                cc += st;
            }
            cc -= 65536;
            y[k] = h;
        }
        s->cc = cc;
        s->ch = h;
    }
}

/* one block of layer L from sample i0, n samples, added into out at its gain lg (Q12); line: the part's line (its
 * stutter's copy, its room), or 0 */
static void kv_layer_run(const kv_layer_t *L, kv_lstate_t *s, uint32_t i0, uint32_t n, int32_t lg, int32_t *out,
                         int16_t *line)
{
    const kv_rare_t *X = &KV_RARE[L->x];
    const kv_rp_t *Xp = &KV_RP[X->p];
    const kv_rq_t *Xq = &KV_RQ[X->q];
    const kv_rs_t *Xs = &KV_RS[X->s];
    uint32_t stn = KV_LC[L->c].stn, room = KV_LA[L->a].room;
    int32_t y[CTL];
    uint32_t k, m;
    if (i0 >= s->nout)
        return;
    m = i0 < s->n ? (s->n - i0 < n ? s->n - i0 : n) : 0;
    if (m)
        kv_source(L, s, i0, m, y);
    for (k = m; k < n; k++)
        y[k] = 0;
    if (stn && line) {                                /* the stutter: copies of the first gate, each quieter */
        for (k = 0; k < n; k++) {
            uint32_t i = i0 + k, w = 0, loc;
            int32_t v = 0;
            while (w + 1u < stn && i >= Xs->stoff[w + 1u])
                w++;
            loc = i - Xs->stoff[w];
            if (loc < Xs->stgate) {
                if (w == 0) {                            /* (the first: the source, recorded) */
                    v = y[k];
                    line[loc] = (int16_t)clamp(v, -32768, 32767);
                } else
                    v = line[loc];
                v = (v * Xs->stg[w]) >> 12;
                if (loc >= Xs->st9)
                    v = (v * 1229) >> 12;                /* (x .3 at its end) */
            }
            y[k] = v;
        }
    }
    if (room && line) {                               /* six reflections of the low-passed sound. (Dec 22: a loop for each,
                                                          * before the block is written: the nearest is 308 samples back, the
                                                          * farthest the line's length less one; one still before the hit is
                                                          * silence, so the line needs no clearing) */
        const kv_filt_t *f = &KV_FILT[Xq->rlp];
        uint32_t tp, w = s->widx, e = s->nout - i0 < n ? s->nout - i0 : n;
        int32_t r[CTL];
        for (k = 0; k < e; k++)
            r[k] = 0;
        for (tp = 0; tp < KV_TAPS; tp++) {
            uint32_t d = KV_TAP_N[tp], at;
            int32_t g = KV_TAP_G[tp];
            if (i0 + e <= d)
                break;                                   /* (the nearest first) */
            k = d > i0 ? d - i0 : 0u;
            at = s->widx + k + KV_ROOMN - d;
            at -= at >= KV_ROOMN ? KV_ROOMN : 0u;
            while (k < e) {
                uint32_t z = KV_ROOMN - at < e - k ? k + KV_ROOMN - at : e;
                const int16_t *q = line + at;
                for (; k < z; k++)
                    r[k] += *q++ * g;
                at = 0;
            }
        }
        for (k = 0; k < e; k++) {
            line[w] = (int16_t)clamp(kv_svf(f, y[k], s->rs), -32768, 32767);
            w = w + 1u >= KV_ROOMN ? 0u : w + 1u;
            y[k] += ((r[k] >> 12) * Xp->rmix) >> 12;
        }
        s->widx = (uint16_t)w;
    }
    for (k = 0; k < n && i0 + k < s->nout; k++)
        out[k] += (y[k] * lg) >> 12;
}

/* n samples (a block) of the voice into y (Q15); line: the part's line (KV_ROOMN), or 0 */
static SK_HOT void kv_run(kv_voice_t *v, int32_t *y, uint32_t n, uint32_t pitch, int16_t *line)
{
    const kv_drum_t *d = kv_def(v->kit, v->drum);
    const kv_dl_t *lv = &KV_DL[d->l];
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
    for (l = 0; l < lv->nl; l++) {                        /* the slow envelopes: this block's ramps; TUNE; the layer */
        kv_lstate_t *s = &v->l[l];
        const kv_layer_t *L = &KV_LAYER[d->layer + l];
        const kv_la_t *A = &KV_LA[L->a];
        const kv_rare_t *X = &KV_RARE[L->x];
        uint32_t j;
        for (j = 0; j < A->ninc; j++)                    /* (the rest: 0 since the hit) */
            s->pinc[j] = (uint32_t)mulq16((int32_t)KV_U[L->inc + j], pitch);
        s->pspan = (uint32_t)mulq16((int32_t)KV_RP[X->p].pspan, pitch);
        kv_block(&s->et, s->kt);
        kv_block(&s->esw, s->ksw);
        kv_block(&s->en, s->kn);
        kv_block(&s->ep, s->kp);
        if (i0 >= KV_RS[X->s].t0)
            kv_block(&s->etl, s->ktl);
        if (KV_LB[L->b].osc == 4)
            for (j = 0; j < A->np; j++)
                kv_block(&s->p.pe[j], s->p.kpe[j]);
        kv_layer_run(L, s, i0, n, lv->lg[l], y, line);
    }
    m = v->n - i0 < n ? v->n - i0 : n;
    for (k = 0; k < m; k++) {                            /* the kit's level; kits.js norm: a short fade to the end */
        int32_t x = (y[k] * gain) >> 12;
        if (i0 + k + v->fade >= v->n)
            x = (x * (((int32_t)(v->n - 1u - i0 - k) * v->rfade) >> 4)) >> 12;
        y[k] = clamp(x, -32767, 32767);
    }
    for (; k < n; k++)
        y[k] = 0;
    v->i = i0 + n;
    if (v->i >= v->n)
        v->live = 0;
}
