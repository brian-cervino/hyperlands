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

/* Web Audio's biquads (the Audio EQ Cookbook) at fc Hz: b0 b1 b2 a1 a2 (a0 = 1). The low-pass's Q in dB; the band-pass's
 * (constant 0 dB peak) linear */
static inline __attribute__((always_inline)) void gv_lp(float *c, float fc, float qdb)
{
    float w = fc * (1.0f / 44100.0f), s, co, al, a0;
    w = w < .0002f ? .0002f : w > .49f ? .49f : w;
    s = sy_fsin(w);
    co = sy_fsin(w + .25f);
    al = s * .5f * sy_fexp2(qdb * (-1.0f / 6.0206f));     /* sin w / (2 x 10^(Q / 20)) */
    a0 = 1.0f / (1.0f + al);
    c[0] = (1.0f - co) * .5f * a0;
    c[1] = (1.0f - co) * a0;
    c[2] = c[0];
    c[3] = -2.0f * co * a0;
    c[4] = (1.0f - al) * a0;
}
static void gv_bp(float *c, float fc, float q)
{
    float w = fc * (1.0f / 44100.0f), s, co, al, a0;
    w = w < .0002f ? .0002f : w > .49f ? .49f : w;
    s = sy_fsin(w);
    co = sy_fsin(w + .25f);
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

static void gv_note_on(track_t *t, voice_t *v, uint32_t s)
{
    gv_note_t *n = gv_note_of(t, v);
    const gv_patch_t *p = &GV_PATCH[s % GV_N];
    const uint16_t *x;
    uint32_t o, u, k = 0, U, tr = (uint32_t)(t - trk) % NPART;
    float us, sp, fe, f0, ana;
    if (!n)
        return;
    memset(n, 0, sizeof *n);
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
            float xx = U > 1u ? (float)u / (float)(U - 1u) * 2.0f - 1.0f : 0.0f, th, c;
            c = gv_h(p->det[o]) + xx * us + gv_h(p->semi[o]) * 100.0f + sy_frnd() * ana;
            n->w[k] = p->w[o];
            n->rt[k] = sy_fexp2(c * (1.0f / 1200.0f));
            n->ph[k] = gv_start(p->w[o]);
            n->g[k] = gv_h(p->lvl[o]) / sy_fsqrt((float)U);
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
        n->u.fm[o].dep = f0 * gv_h(x[1]) * gv_h(x[2]) * n->vb;
        n->u.fm[o].sg = (gv_h(x[5]) != 0.0f ? (sy_fsin(th) + sy_fsin(th + .25f)) * .5f : 1.0f) / (float)p->nfm;
    }
    for (o = 0; o < p->npart && o < GV_PART; o++, x += 3)  /* partials: their phases at 0, levels from 0 */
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
    fe = GH(fenv) * n->vb;
    n->cut0 = GH(cut) * sy_fexp2(sy_frnd() * .06f * (ana * (1.0f / 3.0f)));
    n->cut0 = n->cut0 < 18000.0f ? n->cut0 : 18000.0f;
    n->top = n->cut0 + fe < 18000.0f ? n->cut0 + fe : 18000.0f;
    n->tv = n->cut0 + fe * GH(fS);
    n->fc = n->cut0;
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
    n->bph = gv_start(p->bloomw);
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
    float amp = GH(amp) * n->vg, S = GH(S), dist = GH(dist), growl = GH(growl), body = GH(body), nlvl = GH(nlvl);
    float pdk[GV_PART], plv[GV_PART], pin = 1.0f / (.002f * 44100.0f), fdep[GV_FM], fdk2[GV_FM], ring = GH(ringmix);
    float bloom = GH(bloomlvl), bstep = GH(bloomsec) > 0.0f ? 1.0f / (GH(bloomsec) * 44100.0f) : 1.0f;
    float binc = n->f0 * sy_fexp2(GH(bloomsemi) * (1.0f / 12.0f)) * (1.0f / 44100.0f);
    float rinc = n->f0 * GH(ring0) * (1.0f / 44100.0f), irate = GH(imprate), ilvl = GH(implvl);
    /* ENV and EDIT, read every block: CUTOFF (P_E2 +-4 octaves), RESO (P_E3: +-16 dB), ATTACK / RELEASE (P_E4 / P_E5:
     * x1/16 .. x16), SUB (P_ED_FX: +-1), DRIVE (P_E1: the dist's amount +-1) */
    cofs = !t->p[P_E2] ? 1.0f : sy_fexp2((float)t->p[P_E2] * (1.0f / 16.0f));
    res = GH(res) + (float)t->p[P_E3] * .25f;
    res = res < -20.0f ? -20.0f : res > 30.0f ? 30.0f : res;
    qdb2 = res < 1.2f ? res : 1.2f;
    atk = GH(A) * (!t->p[P_E4] ? 1.0f : sy_fexp2((float)t->p[P_E4] * (1.0f / 16.0f)));
    atk = atk > .0005f ? 1.0f / (atk * 44100.0f) : 1.0f;
    dk = GH(D) * (1.0f / 3.0f);
    dk = gv_omexp(1.0f / ((dk > .01f ? dk : .01f) * 44100.0f));
    relk = GH(R) * .25f;
    relk = (relk > .005f ? relk : .005f) * (!t->p[P_E5] ? 1.0f : sy_fexp2((float)t->p[P_E5] * (1.0f / 16.0f)));
    relk = gv_expn(1.0f / (relk * 44100.0f));
    sub = GH(sub) + (float)t->p[P_ED_FX] * (1.0f / 64.0f);
    sub = sub < 0.0f ? 0.0f : sub > 1.0f ? 1.0f : sub;
    dist += (float)t->p[P_E1] * (1.0f / 64.0f);
    dist = dist < 0.0f ? 0.0f : dist > 1.0f ? 1.0f : dist;
    dist_k = 1.0f + dist * 24.0f;
    crq = GH(crush) != 0.0f ? sy_fexp2(GH(crush) - 1.0f) : 0.0f;
    fca = GH(fA) > .0005f ? (float)SY_CT / (GH(fA) * 44100.0f) : 1.0f;
    fdk = GH(fD) * (1.0f / 3.0f);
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
        for (k = 0; k < n->ncp; k++) {
            float r = n->rt[k];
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
        if (!n->fst) {
            n->fe += fca;
            if (n->fe >= 1.0f) {
                n->fe = 1.0f;
                n->fst = 1;
            }
            n->fc = n->cut0 + (n->top - n->cut0) * n->fe;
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
            if (p->f24)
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
                    n->bg = n->bg + bloom * bstep < bloom ? n->bg + bloom * bstep : bloom;
                }
                if (nres) {                                /* resonators: the sum through band-passes */
                    float r = 0.0f;
                    for (k = 0; k < nres; k++)
                        r += gv_bq(n->rc[k], n->rz[k], xs) * n->rg[k];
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
                if (p->f24)
                    y = gv_bq(n->b[1], n->z[1], y);
                if (growl != 0.0f)
                    y = gv_shape(y, grow_k) * (1.0f / (1.0f + growl * .7f));
                if (ring != 0.0f) {                        /* ring modulation: dry (1 - .6 mix) + mix x a sine at f x r */
                    y *= 1.0f - ring * .6f + ring * sy_fsin(n->rph);
                    n->rph += rinc;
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
