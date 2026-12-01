/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): the prototype's general voice (v5_template.html voice(): every sound that is not the analog
 * voice), in float on the FPU, part of the SYNTH engine (sy_voice.c: SND SY_NSOUND.. are these); it runs from flash
 * (sy_render_any), as Felucca's engines do. The prototype builds it from Web Audio nodes; this follows them:
 * Batch 1 (Nov 30), the subtractive sounds:
 *   the oscillators (saw, square, triangle, sine, the 25 % / 12.5 % pulses, the two PD spectra), each stacked `uni`
 *   times over +-us cents and spread left to right (the part gets the mid: an equal-power pan's (cos + sin) / 2), a few
 *   cents of random tuning each (ana), a slow shared drift (ana x .8 cents), their own drift, vibrato, tape wow and
 *   flutter (wob), a glide from the track's last note, a falling start (pdrop); the square sub an octave down, coloured
 *   noise through a band-pass (white, pink, brown; its centre can follow the note); a soft distortion (dist: tanh(k x) /
 *   tanh(k), k = 1 + 24 a, the level made up) and a bit crush before the filter; Web Audio's low-pass biquad (Q in dB), a
 *   second, rounder stage for 24 dB (f24), its envelope and an LFO in Hz (flfo); growl (the same distortion after it);
 *   a clean sine at the note (body) into the amp; the amp's envelope (a linear attack, decay and release as
 *   setTargetAtTime: D / 3, R / 4); a tremolo or a tempo gate (a square smoothed at 60 Hz).
 * Batch 2: FM (sine pairs: the carrier's frequency moved by the modulator in Hz, the depth falling to 8 % over dec / 3;
 *   no filter; a sine sub), struck partials (sines at ratios of the note: 2 ms in, then tau dc / 4), a plucked string
 *   (Karplus-Strong as ksBuf: its line one period long, its burst low-passed by the brightness, its peak at 1), band-pass
 *   resonators on the sum, random impulses (clicks or clusters), a bloom (an oscillator fading in), ring modulation. */

static inline __attribute__((always_inline)) float gv_h(uint16_t h)   /* a half float */
{
    union { uint32_t u; float f; } o;
    uint32_t e = (h >> 10) & 31u, m = h & 1023u;
    if (!e) {
        o.f = (float)m * (1.0f / 16777216.0f);
        return h & 0x8000u ? -o.f : o.f;
    }
    o.u = (uint32_t)(h & 0x8000u) << 16 | (e + 112u) << 23 | m << 13;
    return o.f;
}
#define GH(f) gv_h(p->f)

/* e^-a and 1 - e^-a for the envelopes' per-sample coefficients: near 1, where sy_fexp2's ~7e-5 error was larger than
 * 1 - e^-a itself (Nov 30: every decay ran 3..4x too fast); a series for small a */
static inline __attribute__((always_inline)) float gv_omexp(float a)   /* 1 - e^-a, a >= 0 */
{
    return a < .03f ? a * (1.0f - a * (.5f - a * (1.0f / 6.0f))) : 1.0f - sy_fexp2(-a * 1.44269502f);
}
static inline __attribute__((always_inline)) float gv_expn(float a) { return 1.0f - gv_omexp(a); }   /* e^-a */

static inline __attribute__((always_inline)) float gv_shape(float x, float k)   /* the WaveShaper's dist curve */
{
    return x >= 1.0f ? 1.0f : x <= -1.0f ? -1.0f : sy_ftanh(k * x) / sy_ftanh(k);
}

/* sin(2 pi p) for p in 0 .. .5, to ~1e-7 (a series): the filters' coefficients. sy_fsin (a 16-bit table, ~3e-5) moved a
 * narrow band-pass off its note (BOWED METAL's resonators, Q 150 at 220 Hz: 1.5 Hz wide), Dec 1 */
static float gv_sin2p(float p)
{
    float a, a2;
    p = p > .25f ? .5f - p : p;
    a = p * 6.28318531f;
    a2 = a * a;
    return a * (1.0f - a2 * (1.0f / 6.0f) * (1.0f - a2 * (1.0f / 20.0f) * (1.0f - a2 * (1.0f / 42.0f) *
                (1.0f - a2 * (1.0f / 72.0f) * (1.0f - a2 * (1.0f / 110.0f))))));
}
/* Web Audio's biquads (the Audio EQ Cookbook) at fc Hz: b0 b1 b2 a1 a2 (a0 = 1). The low-pass's Q in dB; the band-pass's
 * (constant 0 dB peak) linear */
static inline __attribute__((always_inline)) void gv_lp(float *c, float fc, float qdb)
{
    float w = fc * (1.0f / 44100.0f), s, co, al, a0;
    w = w < .0002f ? .0002f : w > .49f ? .49f : w;
    s = gv_sin2p(w);
    co = gv_sin2p(w * .5f);
    co = 1.0f - 2.0f * co * co;                           /* (cos w, exact near 0) */
    al = s * .5f * sy_fexp2(qdb * (-1.0f / 6.0206f));     /* sin w / (2 x 10^(Q / 20)) */
    a0 = 1.0f / (1.0f + al);
    c[0] = (1.0f - co) * .5f * a0;
    c[1] = (1.0f - co) * a0;
    c[2] = c[0];
    c[3] = -2.0f * co * a0;
    c[4] = (1.0f - al) * a0;
}
static void gv_hp(float *c, float fc, float qdb)          /* (the breath's) */
{
    float w = fc * (1.0f / 44100.0f), sn, co, al, a0;
    sn = gv_sin2p(w);
    co = gv_sin2p(w * .5f);
    co = 1.0f - 2.0f * co * co;
    al = sn * .5f * sy_fexp2(qdb * (-1.0f / 6.0206f));
    a0 = 1.0f / (1.0f + al);
    c[0] = (1.0f + co) * .5f * a0;
    c[1] = -(1.0f + co) * a0;
    c[2] = c[0];
    c[3] = -2.0f * co * a0;
    c[4] = (1.0f - al) * a0;
}
static void gv_bp(float *c, float fc, float q)
{
    float w = fc * (1.0f / 44100.0f), s, co, al, a0;
    w = w < .0002f ? .0002f : w > .49f ? .49f : w;
    s = gv_sin2p(w);
    co = gv_sin2p(w * .5f);
    co = 1.0f - 2.0f * co * co;                           /* (cos w, exact near 0) */
    al = s / (2.0f * (q > .01f ? q : .01f));
    a0 = 1.0f / (1.0f + al);
    c[0] = al * a0;
    c[1] = 0.0f;
    c[2] = -al * a0;
    c[3] = -2.0f * co * a0;
    c[4] = (1.0f - al) * a0;
}
static inline __attribute__((always_inline)) float gv_bq(const float *c, float *z, float x)   /* transposed DF II */
{
    float y = c[0] * x + z[0];
    z[0] = c[1] * x - c[3] * y + z[1];
    z[1] = c[2] * x - c[4] * y;
    return y;
}
static inline __attribute__((always_inline)) float gv_rnd(gv_note_t *n)   /* -1 .. 1 */
{
    n->rs = n->rs * 1664525u + 1013904223u;
    return (float)(int32_t)n->rs * (1.0f / 2147483648.0f);
}
static inline __attribute__((always_inline)) float gv_osc(uint32_t w, float ph, float dt)   /* a Web Audio wave */
{
    if (w <= 3u)
        return sy_wave((int)w, ph, dt, .5f);
    if (w <= 5u) {                                         /* the pulses: their peak at 1 (Web Audio's normalisation) */
        float pw = w == 4u ? .25f : .125f;
        return sy_wave(1, ph, dt, pw) * (.5f / (1.0f - pw));
    }
    {                                                      /* the PD spectra: the fullest table under 20 kHz */
        const int16_t *tb;
        float hz = dt * 44100.0f, q;
        uint32_t lv = hz * 63.0f < 20000.0f ? 0u : hz * 32.0f < 20000.0f ? 1u : hz * 16.0f < 20000.0f ? 2u :
                      hz * 8.0f < 20000.0f ? 3u : 4u, ix;
        tb = GV_PD[(w - 6u) & 1u][lv];
        q = ph * 256.0f;
        ix = (uint32_t)q;
        q -= (float)ix;
        return ((float)tb[ix & 255u] + ((float)tb[(ix + 1u) & 255u] - (float)tb[ix & 255u]) * q) * (1.0f / 16384.0f);
    }
}
static inline __attribute__((always_inline)) float gv_start(uint32_t w)   /* Web Audio's waves at their start */
{
    /* the saw and the triangle at 0 rising (sy_wave's are at -1: half and a quarter of a cycle on), the pulses centred on
     * 0 (their cosine series); the sine, the square, the PD spectra at 0. A body sine under a saw cancelled its
     * fundamental half a cycle off (Nov 30: the basses 3..5 dB low) */
    return w == 0u ? .5f : w == 2u ? .25f : w == 4u ? .125f : w == 5u ? .0625f : 0.0f;
}

static gv_note_t *gv_note_of(track_t *t, voice_t *v)
{
    uint32_t i;
    if (t < &trk[0] || t >= &trk[NPART])
        return 0;
    i = (uint32_t)(v - t->v);
    return i < SY_POLY ? &((sy_slot_t *)ENG_MEM(t - trk) + i)->g : 0;
}
static uint8_t gv_last[NPART];                            /* each track's last note (the glide's start), 0 = none */
static uint8_t gv_vcount[NPART];                          /* each track's notes (a sung sound's vowels go round per note) */
#define GV_EV 26460.0f                                    /* the drones' evolution: every 600 ms (the page's timer) */

/* the formants' band-passes (voice(): the note's vowel; ROBOT VOX's vowel steps; a morph from another vowel, tau mtau
 * from 30 ms; a drone's slow shift of the vowel), their Q the note's vowel's */
static void gv_fmt_coef(gv_note_t *n, const gv_patch_t *p)
{
    const uint16_t *fx = &GV_X[n->u.vx.fx];
    uint32_t nb = p->nfb < GV_FB ? p->nfb : GV_FB, ns = p->nseq ? p->nseq : 1u, k;
    uint32_t v0 = n->u.vx.k0 % ns, vf = GH(vstep) != 0.0f ? (n->u.vx.k0 + n->u.vx.step) % ns : v0;
    float ts = (float)n->t * (1.0f / 44100.0f), mk = 0.0f;
    if (p->morphed)
        mk = ts < .03f ? 1.0f : gv_expn((ts - .03f) / (GH(mtau) > .001f ? GH(mtau) : .001f));
    for (k = 0; k < nb; k++) {
        float f = gv_h(fx[3u * (vf * p->nfb + k)]);
        if (p->morphed)
            f += (gv_h(fx[3u * ns * p->nfb + k]) - f) * mk;
        f *= n->u.vx.sh;
        if (p->drone)
            f *= sy_fexp2(n->u.vx.fvc * (k ? 1.0f : .5f));
        gv_bp(n->u.vx.fc[k], f < 20000.0f ? f : 20000.0f, gv_h(fx[3u * (v0 * p->nfb + k) + 1u]));
    }
}

/* a drone's evolution (voice(): vo.ev every 600 ms while held): random walks of each copy's tuning and level, the
 * cutoff, the noise's band and level, the bloom's level, the ring's ratio, the vowel, the level */
static float gv_walk(gv_note_t *n, float v, float st, float lim, float evo)
{
    float l = lim * (evo > .3f ? evo : .3f);
    v += gv_rnd(n) * st * evo;
    return v < -l ? -l : v > l ? l : v;
}
static float gv_clip(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static void gv_evolve(gv_note_t *n, const gv_patch_t *p, const track_t *t)
{
    float evo = GH(evo) + (float)t->p[P_ED_FX] * (1.0f / 32.0f), dr = GH(edrift), ts = (float)n->t * (1.0f / 44100.0f);
    evo = evo < 0.0f ? 0.0f : evo > 2.0f ? 2.0f : evo;  /* (EDIT's EVOLVE on a drone: 0 .. 200 %, ow_ui.c) */
    uint32_t k;
    for (k = 0; k < n->ncp; k++) {
        n->u.vx.wd[k] = gv_walk(n, n->u.vx.wd[k], dr * .35f, dr * 1.6f, evo);
        n->u.vx.lt[k] = gv_clip(n->u.vx.lt[k] + gv_rnd(n) * .08f, .35f, 1.3f);
    }
    n->u.vx.ct = gv_walk(n, n->u.vx.ct, .12f, 1.3f, evo);
    if (GH(nlvl) != 0.0f) {
        n->u.vx.nb = gv_walk(n, n->u.vx.nb, .1f, .8f, evo);
        n->u.vx.nl = gv_clip(n->u.vx.nl + gv_rnd(n) * .1f, .3f, 1.6f);
    }
    if (GH(bloomlvl) != 0.0f && ts > GH(bloomsec))
        n->u.vx.bl = gv_clip(n->u.vx.bl + gv_rnd(n) * .12f, .2f, 1.5f);
    if (GH(ringmix) != 0.0f)
        n->u.vx.rr = gv_walk(n, n->u.vx.rr, .004f, .03f, evo);
    if (p->nfb)
        n->u.vx.fv = gv_walk(n, n->u.vx.fv, .06f, .25f, evo);
    if (ts > GH(A)) {
        n->u.vx.wa = gv_clip(n->u.vx.wa + gv_rnd(n) * .04f, .75f, 1.1f);
        n->u.vx.evamp = 1;
    }
    n->u.vx.evon = 1;
}

/* a general-voice note started again while it sounds (sy_note_on's note): the same sound goes on in place, its
 * phases, filters, partials, tremolo, bloom, a drone's walks all kept, only the envelopes (from where they are) and the
 * pitch start again (keep, gv_note_start); another sound keeps the level, the oscillators' phases and the filter */
typedef struct { float ae, ph[GV_CP], z[2][2], psub, pbody, rph; uint32_t ncp; } gv_carry_t;
static void gv_note_start(track_t *t, voice_t *v, uint32_t s, int keep);
static void gv_note_on(track_t *t, voice_t *v, uint32_t s)
{
    gv_note_t *n = gv_note_of(t, v);
    gv_carry_t c;
    uint32_t k;
    if (!n)
        return;
#ifndef SY_NOCARRY
    if (n->kind == 1u && !n->dead && n->ae > 0.0f) {
        if (n->snd == SY_NSOUND + s % GV_N) {
            gv_note_start(t, v, s, 1);
            return;
        }
        c.ae = n->ae;
        memcpy(c.ph, n->ph, sizeof c.ph);
        memcpy(c.z, n->z, sizeof c.z);
        c.psub = n->psub;
        c.pbody = n->pbody;
        c.rph = n->rph;
        c.ncp = n->ncp;
        gv_note_start(t, v, s, 0);
        n->ae = c.ae;
        for (k = 0; k < n->ncp && k < c.ncp; k++)
            n->ph[k] = c.ph[k];
        memcpy(n->z, c.z, sizeof c.z);
        n->psub = c.psub;
        n->pbody = c.pbody;
        n->rph = c.rph;
        return;
    }
#endif
    gv_note_start(t, v, s, 0);
}

static void gv_note_start(track_t *t, voice_t *v, uint32_t s, int keep)
{
    gv_note_t *n = gv_note_of(t, v);
    const gv_patch_t *p = &GV_PATCH[s % GV_N];
    const uint16_t *x;
    uint32_t o, u, k = 0, U, tr = (uint32_t)(t - trk) % NPART;
    float us, sp, fe, f0, ana;
    if (!n)
        return;
    if (keep) {                                           /* the same sound, sounding: its envelopes and pitch again */
        n->ast = n->fst = 0;
        n->fe = n->pe = n->pek = 0.0f;
        n->t = 0;
        n->u.vx.step = 0;
    } else {
        memset(n, 0, sizeof *n);
    }
    n->snd = (uint8_t)(SY_NSOUND + s % GV_N);
    n->rs = sy_rnd() | 1u;
    x = &GV_X[p->x];
    ana = GH(ana);
    /* the note's frequency (Hz), as the voice starts it */
    f0 = (float)pitch_inc((int32_t)v->note * 16) * (44100.0f / 4294967296.0f) * sy_fexp2(GH(tr) * (1.0f / 12.0f));   /* (tr: its
                                          * transposition, semitones: BELL TOLL an octave down) */
    n->f0 = f0;
    /* EDIT: VOICES (P_E6: 0 = the sound's own, 1..7) and DETUNE (P_E7: +-1/2 cent a step) rebuild the stack */
    U = (uint32_t)(t->p[P_E6] > 0 ? t->p[P_E6] : p->uni);
    us = GH(us) + (float)t->p[P_E7] * .5f;
    us = us > 0.0f ? us : 0.0f;
    if (p->nosc && U * (uint32_t)p->nosc > GV_CP)
        U = GV_CP / (uint32_t)p->nosc;
    sp = GH(spread);
    for (o = 0; o < (uint32_t)p->nosc; o++)
        for (u = 0; u < U; u++, k++) {
            float xx = U > 1u ? (float)u / (float)(U - 1u) * 2.0f - 1.0f : 0.0f, th, c, an = sy_frnd() * ana;
            const uint16_t *os = &GV_X[p->xo + 4u * o];   /* wave (saw square triangle sine pulse25 pulse12 pdreso
                                                           * pdhollow), cents, semitones, level */
            uint32_t w = (uint32_t)gv_h(os[0]);
            c = gv_h(os[1]) + xx * us + gv_h(os[2]) * 100.0f + (p->drone ? 0.0f : an);
            if (p->drone && !keep)
                n->dph[k] = an;                           /* (a drone: its random tuning walks away from here) */
            n->w[k] = (uint8_t)w;
            n->rt[k] = sy_fexp2(c * (1.0f / 1200.0f));
            if (!keep || k >= n->ncp)
                n->ph[k] = gv_start(w);
            n->g[k] = gv_h(os[3]) / sy_fsqrt((float)U);
            if (U > 1u) {                                 /* StereoPanner, mono in: L cos, R sin of (pan + 1) pi / 4 */
                th = (xx * sp + 1.0f) * .125f;
                n->g[k] *= (sy_fsin(th) + sy_fsin(th + .25f)) * .5f;
            }
            if (GH(drift) != 0.0f)
                n->dinc[k] = (.04f + (sy_frnd() * .5f + .5f) * .22f) * (1.0f / 44100.0f);
        }
    n->ncp = (uint8_t)k;
    n->drinc = (.07f + (sy_frnd() * .5f + .5f) * .25f) * (1.0f / 44100.0f);
    n->w1inc = (.5f + (sy_frnd() * .5f + .5f) * .5f) * (1.0f / 44100.0f);
    n->w2inc = (6.0f + (sy_frnd() * .5f + .5f) * 2.5f) * (1.0f / 44100.0f);
    /* the velocity (voice()): its level (v / 100)^1.6, its brightness .45 + .55 v / 127 */
    n->vg = SY_VG[v->vel & 127];
    n->vb = SY_VB[v->vel & 127];
    /* FM layers (x: cr, mr, idx, dec, the carrier's detune, its pan): the carriers' ratios and random tuning, the depth */
    n->nfm = p->nfm;
    for (o = 0; o < p->nfm && o < GV_FM; o++, x += 6) {
        float th = (gv_h(x[5]) + 1.0f) * .125f;
        n->u.fm[o].cr = gv_h(x[0]) * sy_fexp2((gv_h(x[4]) + sy_frnd() * ana) * (1.0f / 1200.0f));
        if (!keep || GH(A) < .05f)                        /* (kept, a slow attack: the brightness as it is; a
                                                           * fresh bright start at its level jumped: FROST PAD) */
            n->u.fm[o].dep = f0 * gv_h(x[1]) * gv_h(x[2]) * n->vb;
        n->u.fm[o].sg = (gv_h(x[5]) != 0.0f ? (sy_fsin(th) + sy_fsin(th + .25f)) * .5f : 1.0f) / (float)p->nfm;
    }
    for (o = 0; o < p->npart && o < GV_PART; o++, x += 3)  /* partials: their phases at 0, levels from 0 */
        if (!keep)
            n->pp[o] = 0.0f;
    for (o = 0; o < p->nreso && o < GV_RESO; o++, x += 3) {   /* resonators: at the note (x rmul), Q, level x sqrt(Q) / 2 */
        float fr = f0 * gv_h(x[0]) * GH(rmul);
        gv_bp(n->rc[o], fr < 16000.0f ? fr : 16000.0f, gv_h(x[1]));
        n->rg[o] = gv_h(x[2]) * sy_fsqrt(gv_h(x[1])) * .5f;
    }
    /* the plucked string (ksBuf): one period of low-passed noise, its peak the level's 1; run at 1/d of the rate when a
     * period is longer than the line */
    if (GH(ksdec) != 0.0f) {
        float lp = 0.0f, pk = 1e-6f, br = GH(ksbr), per = 44100.0f / (f0 > 20.0f ? f0 : 20.0f);
        uint32_t d = (uint32_t)(per / (float)GV_KS) + 1u, len = (uint32_t)(per / (float)d + .5f), i;
        len = len < 2u ? 2u : len > GV_KS ? GV_KS : len;
        for (i = 0; i < len; i++) {
            lp += (gv_rnd(n) - lp) * (.25f + .75f * br);
            n->u.ks.line[i] = (int16_t)(lp * 16384.0f);
            pk = lp > pk ? lp : -lp > pk ? -lp : pk;
        }
        n->u.ks.n = (uint16_t)len;
        n->u.ks.d = (uint16_t)d;
        n->u.ks.g = sy_fexp2(sy_flog2(.001f) / (GH(ksdec) * f0));
        n->u.ks.br = br;
        n->u.ks.norm = 1.0f / (pk * 16384.0f);
        n->u.ks.left = GH(ksdec) * 44100.0f;
        n->kst = 1;
    }
    /* impulses: the first after a gap */
    n->igap = GH(imprate) > 0.0f ? (sy_frnd() * .5f + .5f) * 44100.0f / GH(imprate) : 0.0f;
    /* the cutoff: a random offset (+-.06 octave x ana / 3), its envelope */
    fe = GH(fenv) * n->vb * sy_dtime(t, DP_FAMT);          /* (FILTER ENV's AMOUNT, SUSTAIN: hold EDIT) */
    n->cut0 = GH(cut) * sy_fexp2(sy_frnd() * .06f * (ana * (1.0f / 3.0f)));
    n->cut0 = n->cut0 < 18000.0f ? n->cut0 : 18000.0f;
    n->top = n->cut0 + fe < 18000.0f ? n->cut0 + fe : 18000.0f;
    n->tv = n->cut0 + fe * sy_dlvl(t, DP_FSUS, GH(fS));
    n->fcs = keep ? n->fc : n->cut0;                       /* (kept: the cutoff's attack from where it is) */
    n->fc = n->fcs;
    /* the glide from the track's last note and a falling start (cents, back to 0 with tau glide / 3, pdrop[1] / 3) */
    if (GH(glide) != 0.0f && gv_last[tr] && gv_last[tr] != v->note) {
        n->pe = ((float)gv_last[tr] - (float)v->note) * 100.0f;
        n->pek = gv_expn((float)SY_CT / (GH(glide) * (1.0f / 3.0f) * 44100.0f));
    } else if (GH(pdrop) != 0.0f) {
        n->pe = GH(pdrop);
        n->pek = gv_expn((float)SY_CT / (GH(pdtau) * 44100.0f));
    }
    gv_last[tr] = v->note;
    /* the noise's band-pass (Q linear): its centre, at the note (ntrack) */
    if (GH(nlvl) != 0.0f) {
        float nf = GH(nfreq) * (p->ntrack ? sy_fexp2(((float)v->note - 60.0f) * (1.0f / 12.0f)) : 1.0f);
        gv_bp(n->nc, nf < 16000.0f ? nf : 16000.0f, GH(nq));
    }
    if (!keep)
        n->bph = gv_start(p->bloomw);
    /* the sung voices: the note's vowel, the shift (fshift, at the note: ftrack), the gains; the body (a low-pass of the
     * sum under the vowels); the breath (white noise high-passed at 400 Hz, a sung voice's low-passed at 3.2 kHz) */
    if (p->nfb) {
        const uint16_t *fx = x;
        uint32_t nb = p->nfb < GV_FB ? p->nfb : GV_FB, ns = p->nseq ? p->nseq : 1u, v0;
        n->u.vx.fx = (uint16_t)(x - GV_X);
        n->u.vx.k0 = gv_vcount[tr]++;
        v0 = n->u.vx.k0 % ns;
        n->u.vx.sh = GH(fsh) * (p->ftrack ? sy_fexp2(((float)v->note + GH(tr) - 60.0f) * (1.0f / 24.0f)) : 1.0f);
        for (o = 0; o < nb; o++)
            n->u.vx.fg[o] = gv_h(fx[3u * (v0 * p->nfb + o) + 2u]);
        gv_fmt_coef(n, p);
        if (GH(fbody) != 0.0f)
            gv_lp(n->u.vx.bc, f0 * 2.4f < 900.0f ? f0 * 2.4f : 900.0f, .5f);
    }
    if (GH(breath) != 0.0f) {
        gv_hp(n->u.vx.hc, 400.0f, 1.0f);
        if (p->fvox)
            gv_lp(n->u.vx.lc, 3200.0f, 1.0f);
    }
    if (p->drone) {                                       /* the walks from where the note starts */
        for (o = 0; o < n->ncp; o++) {
            n->u.vx.g0[o] = n->g[o];
            if (keep)
                n->g[o] *= n->u.vx.lv[o];                 /* (kept: its walks go on) */
            else
                n->u.vx.lv[o] = n->u.vx.lt[o] = 1.0f;
        }
        if (!keep) {
            n->u.vx.evleft = (sy_frnd() * .5f + .5f) * GV_EV;
            n->u.vx.nl = n->u.vx.nlc = n->u.vx.bl = n->u.vx.wa = 1.0f;
        }
        n->u.vx.nf0 = GH(nfreq) * (p->ntrack ? sy_fexp2(((float)v->note - 60.0f) * (1.0f / 12.0f)) : 1.0f);
        if (!keep)
            n->u.vx.nfc = n->u.vx.nf0;
    }
}

/* a general-voice note's block into out (the part's mono sum, as sy_render's) */
static __attribute__((noinline)) void gv_render(track_t *t, voice_t *v, gv_note_t *n, int32_t *out, uint32_t nn,
                                                const vmod_t *m)
{
    const gv_patch_t *p = &GV_PATCH[(uint32_t)(n->snd - SY_NSOUND) % GV_N];
    const uint16_t *x = &GV_X[p->x];
    uint32_t i, j, k, nfm = n->nfm < GV_FM ? n->nfm : GV_FM, npart = p->npart < GV_PART ? p->npart : GV_PART;
    uint32_t nres = p->nreso < GV_RESO ? p->nreso : GV_RESO;
    float cofs, res, atk, dk, relk, dist_k, grow_k = 1.0f + GH(growl) * 24.0f, crq, sub, qdb2, fca, fdk;
    float amp = GH(amp) * n->vg, S = sy_dlvl(t, DP_ASUS, GH(S)), dist = GH(dist), growl = GH(growl), body = GH(body), nlvl = GH(nlvl);
    float pdk[GV_PART], plv[GV_PART], pin = 1.0f / (.002f * 44100.0f), fdep[GV_FM], fdk2[GV_FM], ring = GH(ringmix);
    float bloom = GH(bloomlvl), bstep = GH(bloomsec) > 0.0f ? 1.0f / (GH(bloomsec) * 44100.0f) : 1.0f;
    float binc = n->f0 * sy_fexp2(GH(bloomsemi) * (1.0f / 12.0f)) * (1.0f / 44100.0f);
    float rinc = n->f0 * GH(ring0) * (1.0f / 44100.0f), irate = GH(imprate), ilvl = GH(implvl);
    float breath = GH(breath), fbody = GH(fbody), nlv0 = nlvl, rincx = rinc, k15 = 0.0f, k2 = 0.0f, k25 = 0.0f, k3 = 0.0f;
    float k3s = 0.0f, bsec = GH(bloomsec) * 44100.0f;
    uint32_t nfb = p->nfb < GV_FB ? p->nfb : GV_FB;
    if (p->drone) {                                       /* the evolution's glides (setTargetAtTime: tau 1.5 .. 3 s) */
        k15 = gv_omexp((float)SY_CT / (1.5f * 44100.0f));
        k2 = gv_omexp((float)SY_CT / (2.0f * 44100.0f));
        k25 = gv_omexp((float)SY_CT / (2.5f * 44100.0f));
        k3 = gv_omexp((float)SY_CT / (3.0f * 44100.0f));
        k3s = gv_omexp(1.0f / (3.0f * 44100.0f));
    }
    /* ENV and EDIT, read every block: CUTOFF (P_E2 +-4 octaves), RESO (P_E3: +-16 dB), ATTACK / RELEASE (P_E4 / P_E5:
     * x1/16 .. x16), SUB (P_ED_FX: +-1), DRIVE (P_E1: the dist's amount +-1) */
    cofs = !t->p[P_E2] ? 1.0f : sy_fexp2((float)t->p[P_E2] * (1.0f / 16.0f));
    res = GH(res) + (float)t->p[P_E3] * .25f;
    res = res < -20.0f ? -20.0f : res > 30.0f ? 30.0f : res;
    qdb2 = res < 1.2f ? res : 1.2f;
    atk = GH(A) * (!t->p[P_E4] ? 1.0f : sy_fexp2((float)t->p[P_E4] * (1.0f / 16.0f)));
    atk = atk > .0005f ? 1.0f / (atk * 44100.0f) : 1.0f;
    dk = GH(D) * sy_dtime(t, DP_ADEC) * (1.0f / 3.0f);   /* (AMP's DECAY, FILTER ENV's ATTACK DECAY: hold EDIT) */
    dk = gv_omexp(1.0f / ((dk > .01f ? dk : .01f) * 44100.0f));
    relk = GH(R) * .25f;
    relk = (relk > .005f ? relk : .005f) * (!t->p[P_E5] ? 1.0f : sy_fexp2((float)t->p[P_E5] * (1.0f / 16.0f)));
    relk = gv_expn(1.0f / (relk * 44100.0f));
    sub = GH(sub) + (p->drone ? 0.0f : (float)t->p[P_ED_FX] * (1.0f / 64.0f));   /* (a drone: that knob is EVOLVE) */
    sub = sub < 0.0f ? 0.0f : sub > 1.0f ? 1.0f : sub;
    dist += (float)t->p[P_E1] * (1.0f / 64.0f);
    dist = dist < 0.0f ? 0.0f : dist > 1.0f ? 1.0f : dist;
    dist_k = 1.0f + dist * 24.0f;
    crq = GH(crush) != 0.0f ? sy_fexp2(GH(crush) - 1.0f) : 0.0f;
    fca = GH(fA) * sy_dtime(t, DP_FATK);
    fca = fca > .0005f ? (float)SY_CT / (fca * 44100.0f) : 1.0f;
    fdk = GH(fD) * sy_dtime(t, DP_FDEC) * (1.0f / 3.0f);
    fdk = gv_omexp((float)SY_CT / ((fdk > .01f ? fdk : .01f) * 44100.0f));
    for (k = 0; k < nfm; k++) {                            /* FM: the depth's fall to 8 % (tau dec / 3), a tick */
        float md = gv_h(x[6u * k + 3u]) * (1.0f / 3.0f);
        fdk2[k] = gv_omexp((float)SY_CT / ((md > .001f ? md : .001f) * 44100.0f));
        fdep[k] = n->f0 * gv_h(x[6u * k + 1u]) * gv_h(x[6u * k + 2u]) * n->vb * .08f;
    }
    for (k = 0; k < npart; k++) {                          /* partials: in over 2 ms, then tau dc / 4 */
        const uint16_t *q = x + 6u * nfm + 3u * k;
        plv[k] = gv_h(q[1]);
        pdk[k] = gv_expn(1.0f / (gv_h(q[2]) * .25f * 44100.0f));
    }
    for (i = 0; i < nn; i += SY_CT) {
        float c = 0.0f, fB, fc, tg;
        /* every SY_CT samples: the pitch (cents), the copies' rates, the cutoff and its coefficients */
        n->pdr += n->drinc * (float)SY_CT;
        n->pdr -= (float)(int32_t)n->pdr;
        c += sy_fsin(n->pdr) * GH(ana) * .8f;
        if (GH(vibct) != 0.0f) {
            float ramp = (float)n->t * (1.0f / 44100.0f) / (GH(vibdel) + .05f), lv;
            n->pv += GH(vibhz) * ((float)SY_CT / 44100.0f);
            n->pv -= (float)(int32_t)n->pv;
            lv = p->vibsq ? (n->pv < .5f ? 1.0f : -1.0f) : sy_fsin(n->pv);
            c += lv * GH(vibct) * (ramp < 1.0f ? ramp : 1.0f);
        }
        if (GH(wob) != 0.0f) {
            n->pw1 += n->w1inc * (float)SY_CT;
            n->pw2 += n->w2inc * (float)SY_CT;
            n->pw1 -= (float)(int32_t)n->pw1;
            n->pw2 -= (float)(int32_t)n->pw2;
            c += sy_fsin(n->pw1) * GH(wob) * 14.0f + sy_fsin(n->pw2) * GH(wob) * 3.0f;
        }
        c += n->pe;
        n->pe *= n->pek;
        fB = (float)m->inc * (1.0f / 4294967296.0f) * sy_fexp2(c * (1.0f / 1200.0f) + GH(tr) * (1.0f / 12.0f));
        if (p->drone) {                                   /* the evolution: its step every 600 ms while held, its glides */
            n->u.vx.evleft -= (float)SY_CT;
            if (n->u.vx.evleft <= 0.0f) {
                n->u.vx.evleft += GV_EV;
#ifndef GV_NOEVO                                          /* (tests: a drone as the page renders it offline, unevolved) */
                if (v->gate)
                    gv_evolve(n, p, t);
#endif
            }
            if (n->u.vx.evon) {
                for (k = 0; k < n->ncp; k++) {
                    n->dph[k] += (n->u.vx.wd[k] - n->dph[k]) * k15;
                    n->u.vx.lv[k] += (n->u.vx.lt[k] - n->u.vx.lv[k]) * k25;
                    n->g[k] = n->u.vx.g0[k] * n->u.vx.lv[k];
                }
                if (nlv0 != 0.0f) {
                    float nt = n->u.vx.nf0 * sy_fexp2(n->u.vx.nb);
                    n->u.vx.nlc += (n->u.vx.nl - n->u.vx.nlc) * k25;
                    n->u.vx.nfc += ((nt < 16000.0f ? nt : 16000.0f) - n->u.vx.nfc) * k2;
                    if (!((n->t >> 3) & 3u))
                        gv_bp(n->nc, n->u.vx.nfc, GH(nq));
                    nlvl = nlv0 * n->u.vx.nlc;
                }
                if (bloom != 0.0f && (float)n->t > bsec)
                    n->bg += (bloom * n->u.vx.bl - n->bg) * k3;
                n->u.vx.rrc += (n->u.vx.rr - n->u.vx.rrc) * k3;
                rincx = rinc * (1.0f + n->u.vx.rrc);
                n->u.vx.fvc += (n->u.vx.fv - n->u.vx.fvc) * k2;
            }
        }
        if (nfb) {                                        /* the formants move: a morph, ROBOT's steps, a drone's vowel */
            int upd = 0;
            if (GH(vstep) != 0.0f) {
                uint32_t nst = (uint32_t)(6.0f * GH(vstep) + .999f), st = (uint32_t)((float)n->t * GH(vstep) * (1.0f / 44100.0f));
                nst = nst > 64u ? 64u : nst;
                st = st + 1u > nst ? nst - 1u : st;
                if (st != n->u.vx.step) {
                    n->u.vx.step = (uint8_t)st;
                    upd = 1;
                }
            }
            if (((p->morphed && (float)n->t < (.03f + 6.0f * GH(mtau)) * 44100.0f) || (p->drone && n->u.vx.evon)) &&
                !((n->t >> 3) & 3u))
                upd = 1;
            if (upd)
                gv_fmt_coef(n, p);
        }
        for (k = 0; k < n->ncp; k++) {
            float r = n->rt[k];
            if (p->drone)
                r *= sy_fexp2(n->dph[k] * (1.0f / 1200.0f));
            if (GH(drift) != 0.0f) {
                n->dph[k] += n->dinc[k] * (float)SY_CT;
                n->dph[k] -= (float)(int32_t)n->dph[k];
                r *= sy_fexp2(sy_fsin(n->dph[k]) * GH(drift) * (1.0f / 1200.0f));
            }
            n->inc[k] = fB * r;
        }
        n->incsub = fB * .5f;
        n->incb = fB;
        for (k = 0; k < nfm; k++)                          /* FM: the depth falls */
            n->u.fm[k].dep += (fdep[k] - n->u.fm[k].dep) * fdk2[k];
        /* the cutoff's envelope (not released: the amp ends the note), its LFO, ENV's CUTOFF */
        if (p->drone && n->u.vx.evon && n->fst) {        /* (a drone, evolving: the cutoff glides to cut x 2^walk) */
            float ct = GH(cut) * sy_fexp2(n->u.vx.ct);
            n->fc += ((ct < 16000.0f ? ct : 16000.0f) - n->fc) * k2;
        } else if (!n->fst) {
            n->fe += fca;
            if (n->fe >= 1.0f) {
                n->fe = 1.0f;
                n->fst = 1;
            }
            n->fc = n->fcs + (n->top - n->fcs) * n->fe;
        } else {
            n->fc += (n->tv - n->fc) * fdk;
        }
        fc = n->fc;
        if (GH(flfod) != 0.0f) {
            n->pfl += GH(flfohz) * ((float)SY_CT / 44100.0f);
            n->pfl -= (float)(int32_t)n->pfl;
            fc += sy_fsin(n->pfl) * GH(flfod);
        }
        fc *= cofs;
        fc = fc < 10.0f ? 10.0f : fc > 20000.0f ? 20000.0f : fc;
        if (!nfm) {
            gv_lp(n->b[0], fc, res);
            if (t->p[DP_SLOPE] ? t->p[DP_SLOPE] == 2 : p->f24)   /* (AMP's SLOPE: 1 12 dB, 2 24 dB) */
                gv_lp(n->b[1], fc, qdb2);
        }
        /* the tremolo / the gate (1 - d / 2 + d / 2 x its LFO; a square smoothed at ~60 Hz) */
        tg = 1.0f;
        if (GH(tremd) != 0.0f || GH(gated) != 0.0f) {
            float hz = GH(gated) != 0.0f ? (float)song.g[G_BPM] * (1.0f / 60.0f) / GH(gatebeats) : GH(tremhz);
            float d = GH(gated) != 0.0f ? GH(gated) : GH(tremd), lv;
            n->ptr += hz * ((float)SY_CT / 44100.0f);
            n->ptr -= (float)(int32_t)n->ptr;
            if (GH(gated) != 0.0f || p->tremsq) {
                lv = n->ptr < .5f ? 1.0f : -1.0f;
                n->tl1 += (lv - n->tl1) * .0681f;         /* (two poles at ~60 Hz over SY_CT) */
                n->tl2 += (n->tl1 - n->tl2) * .0681f;
                lv = n->tl2;
            } else {
                lv = sy_fsin(n->ptr);
            }
            tg = 1.0f - d * .5f + d * .5f * lv;
        }
        for (j = 0; j < SY_CT && i + j < nn; j++) {
            float xs = 0.0f, y, a;
            int32_t s;
            /* the amp: a linear attack to 1, then towards S (tau D / 3); let go: towards 0 (tau R / 4) */
            if (!v->gate) {
                n->ae *= relk;
                if (n->ae < 1e-4f)
                    n->dead = 1;
            } else if (!n->ast) {
                n->ae += atk;
                if (n->ae >= 1.0f) {
                    n->ae = 1.0f;
                    n->ast = 1;
                }
            } else if (p->drone && n->u.vx.evamp) {
                n->ae += (S * n->u.vx.wa - n->ae) * k3s;
            } else {
                n->ae += (S - n->ae) * dk;
            }
            if (nfm) {                                     /* FM: no filter, a sine sub */
                for (k = 0; k < nfm; k++) {
                    float mo = sy_fsin(n->u.fm[k].mph);
                    xs += sy_fsin(n->u.fm[k].cph) * n->u.fm[k].sg;
                    n->u.fm[k].cph += fB * n->u.fm[k].cr + n->u.fm[k].dep * mo * (1.0f / 44100.0f);
                    n->u.fm[k].cph -= (float)(int32_t)n->u.fm[k].cph;
                    if (n->u.fm[k].cph < 0.0f)
                        n->u.fm[k].cph += 1.0f;
                    n->u.fm[k].mph += fB * gv_h(x[6u * k + 1u]);
                    n->u.fm[k].mph -= (float)(int32_t)n->u.fm[k].mph;
                }
                if (sub != 0.0f) {
                    xs += sy_fsin(n->psub) * sub * .6f;
                    n->psub += n->incsub;
                    if (n->psub >= 1.0f)
                        n->psub -= 1.0f;
                }
                y = dist != 0.0f ? gv_shape(xs, dist_k) * (1.0f / (1.0f + dist * .8f)) : xs;
            } else {
                for (k = 0; k < n->ncp; k++) {
                    float ph = n->ph[k], dt = n->inc[k];
                    xs += gv_osc(n->w[k], ph, dt) * n->g[k];
                    ph += dt;
                    n->ph[k] = ph >= 1.0f ? ph - 1.0f : ph;
                }
                for (k = 0; k < npart; k++) {              /* struck partials */
                    const uint16_t *q = x + 6u * nfm + 3u * k;
                    float e = n->pe2[k];
                    xs += sy_fsin(n->pp[k]) * e;
                    n->pp[k] += fB * gv_h(q[0]);
                    n->pp[k] -= (float)(int32_t)n->pp[k];
                    n->pe2[k] = n->t < 88u ? e + plv[k] * pin : e * pdk[k];
                }
                if (n->kst && n->u.ks.left > 0.0f) {       /* the plucked string, its last 20 ms faded */
                    float o, fr = (float)n->u.ks.c / (float)n->u.ks.d;
                    float fade = n->u.ks.left < 882.0f ? n->u.ks.left * (1.0f / 882.0f) : 1.0f;
                    if (!n->u.ks.c) {
                        uint32_t ix = n->u.ks.idx, nx = ix + 1u < n->u.ks.n ? ix + 1u : 0u;
                        float cur = (float)n->u.ks.line[ix], nxv = (float)n->u.ks.line[nx];
                        n->u.ks.prev = n->u.ks.cur;
                        n->u.ks.cur = cur;
                        n->u.ks.line[ix] = (int16_t)((n->u.ks.br * .5f * cur + (1.0f - n->u.ks.br * .5f) * (cur + nxv) * .5f) *
                                                     n->u.ks.g);
                        n->u.ks.idx = (uint16_t)nx;
                    }
                    o = n->u.ks.d > 1u ? n->u.ks.prev + (n->u.ks.cur - n->u.ks.prev) * fr : n->u.ks.cur;
                    xs += o * n->u.ks.norm * .9f * fade;
                    n->u.ks.c = (uint16_t)(n->u.ks.c + 1u >= n->u.ks.d ? 0u : n->u.ks.c + 1u);
                    n->u.ks.left -= 1.0f;
                }
                if (sub != 0.0f) {
                    xs += sy_wave(1, n->psub, n->incsub, .5f) * sub * .35f;
                    n->psub += n->incsub;
                    if (n->psub >= 1.0f)
                        n->psub -= 1.0f;
                }
                if (nlvl != 0.0f) {                        /* noise, its colour, its band */
                    float wn = gv_rnd(n), nz;
                    if (p->ncol == 1u) {
                        n->nb0 = .99765f * n->nb0 + wn * .099046f;
                        n->nb1 = .963f * n->nb1 + wn * .2965164f;
                        n->nb2 = .57f * n->nb2 + wn * 1.0526913f;
                        nz = (n->nb0 + n->nb1 + n->nb2 + wn * .1848f) * .18f;
                    } else if (p->ncol == 2u) {
                        n->nl = (n->nl + .02f * wn) * (1.0f / 1.02f);
                        nz = n->nl * 3.5f;
                    } else {
                        nz = wn;
                    }
                    xs += gv_bq(n->nc, n->nz, nz) * nlvl;
                }
                if (irate > 0.0f) {                        /* impulses: clicks of 1.5 .. 5.5 ms, decaying; gaps */
                    if (n->ileft > 0.0f) {
                        xs += gv_rnd(n) * n->ia * ilvl;
                        n->ia *= n->ik;
                        n->ileft -= 1.0f;
                    }
                    n->igap -= 1.0f;
                    if (n->igap <= 0.0f) {
                        float len = 44100.0f * (.0015f + (gv_rnd(n) * .5f + .5f) * .004f), gap;
                        n->ileft = len;
                        n->ia = .4f + (gv_rnd(n) * .5f + .5f) * .6f;
                        n->ik = gv_expn(4.0f / len);
                        gap = p->impburst && gv_rnd(n) < .2f
                                  ? 44100.0f * (.012f + (gv_rnd(n) * .5f + .5f) * .04f)
                                  : -sy_flog2(1.0f - (gv_rnd(n) * .5f + .5f) * .999f) * .693147f * 44100.0f / irate;
                        n->igap = gap > len ? gap : len;
                    }
                }
                if (bloom != 0.0f) {                       /* bloom: an oscillator fading in */
                    xs += gv_osc(p->bloomw, n->bph, binc) * n->bg;
                    n->bph += binc;
                    n->bph -= (float)(int32_t)n->bph;
                    if (!p->drone || (float)n->t <= bsec)
                        n->bg = n->bg + bloom * bstep < bloom ? n->bg + bloom * bstep : bloom;
                }
                if (breath != 0.0f) {                      /* breath: air under the voice */
                    float w = gv_bq(n->u.vx.hc, n->u.vx.hz, gv_rnd(n));
                    if (p->fvox)
                        w = gv_bq(n->u.vx.lc, n->u.vx.lz, w);
                    xs += w * breath;
                }
                if (nres) {                                /* resonators: the sum through band-passes */
                    float r = 0.0f;
                    for (k = 0; k < nres; k++)
                        r += gv_bq(n->rc[k], n->rz[k], xs) * n->rg[k];
                    xs = r;
                }
                if (nfb) {                                 /* formants: the sum through the vowel's bands, and the body */
                    float r = 0.0f;
                    for (k = 0; k < nfb; k++)
                        r += gv_bq(n->u.vx.fc[k], n->u.vx.fz[k], xs) * n->u.vx.fg[k];
                    if (fbody != 0.0f)
                        r += gv_bq(n->u.vx.bc, n->u.vx.bz, xs) * fbody;
                    xs = r;
                }
                if (dist != 0.0f)                          /* dist, its level made up; crush */
                    xs = gv_shape(xs, dist_k) * (1.0f / (1.0f + dist * .8f));
                if (crq != 0.0f) {
                    float q2 = xs >= 1.0f ? 1.0f : xs <= -1.0f ? -1.0f : xs;
                    q2 *= crq;
                    xs = (float)(int32_t)(q2 + (q2 >= 0.0f ? .5f : -.5f)) / crq;
                }
                y = gv_bq(n->b[0], n->z[0], xs);
                if (t->p[DP_SLOPE] ? t->p[DP_SLOPE] == 2 : p->f24)   /* (AMP's SLOPE: 1 12 dB, 2 24 dB) */
                    y = gv_bq(n->b[1], n->z[1], y);
                if (growl != 0.0f)
                    y = gv_shape(y, grow_k) * (1.0f / (1.0f + growl * .7f));
                if (ring != 0.0f) {                        /* ring modulation: dry (1 - .6 mix) + mix x a sine at f x r */
                    y *= 1.0f - ring * .6f + ring * sy_fsin(n->rph);
                    n->rph += rincx;
                    n->rph -= (float)(int32_t)n->rph;
                }
            }
            if (body != 0.0f) {
                y += sy_fsin(n->pbody) * body;
                n->pbody += n->incb;
                if (n->pbody >= 1.0f)
                    n->pbody -= 1.0f;
            }
            a = n->ae * amp * tg;
            s = (int32_t)(y * a * 32768.0f);
            s = s > 65535 ? 65535 : s < -65535 ? -65535 : s;
            out[i + j] += voice_amp(s, m, i + j);
            n->t++;
        }
    }
}
