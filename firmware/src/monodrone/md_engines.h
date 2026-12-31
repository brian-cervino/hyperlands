/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Michael (MONODRONE) */
/* MONODRONE's drone engines (monoeater/FM-1_Monodrone c1c96a2, app/drone_dsp.c, MPL-2.0), for
 * Off World's MONO engine (eng_mono.c, GPL-3.0, uses this file as a Larger Work: MPL-2.0 section 3.3; this file stays
 * MPL-2.0). Taken from drone_dsp.c as they are: the helpers (u7 psin wrap1 sat flush clampf, the TPT state-variable
 * filter, wander), the voice's state, polyBLEP and the saw, and eleven engines: HIVE SWARM ROT WIND HOWL GEIGER HUM
 * SCRAPE CHOIR STATIC CHAOS. Changes (MPL-2.0 3.2: this file is their source):
 *  - voice_t renamed md_voice_t (the host has a voice_t); dr_events (its screen's sparks) md_events;
 *  - HOWL_N 2048 -> 1024 (a track's engine memory holds four voices' loops: down to 43 Hz, not 21.5);
 *  - SMEAR (grains of the four layers' recording), the layers, the effects, the punches and the macros left out;
 *  - fm1-base's fastmath (fm_floorf fm_tanf fm_exp2f fm_sqrtf fm_fabsf FM_PI) is the host's (eng_mono.c). */
#define SR 44100.0f
#define ISR (1.0f / 44100.0f)
#define HOWL_N 1024u                    /* a voice's feedback loop: 23 ms, down to 43 Hz (MONODRONE's: 2048) */
static uint32_t md_events;
/* ------------------------------------------------------------------------------------------------- helpers --- */
static inline uint32_t rnd32(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}
static inline float rndf(uint32_t *s) { return (float)(int32_t)rnd32(s) * (1.0f / 2147483648.0f); }   /* -1..1 */
static inline float rndu(uint32_t *s) { return (float)(rnd32(s) >> 8) * (1.0f / 16777216.0f); }      /* 0..1 */
static inline float u7(uint8_t v) { return (float)(v > 127u ? 127u : v) * (1.0f / 127.0f); }

/* sin(2 pi ph) for ph in [0, 1): a parabola, refined (error ~0.1 %) */
static inline float psin(float ph)
{
    float t = ph - 0.5f, a = t < 0.0f ? -t : t, y = 8.0f * t - 16.0f * t * a;
    float b = y < 0.0f ? -y : y;
    return -(y + 0.225f * (y * b - y));
}
static inline float wrap1(float p) { return p - fm_floorf(p); }
/* a soft clip to +-1: a cubic, flat from +-1.5 (no divide) */
static inline float sat(float x)
{
    x = x > 1.5f ? 1.5f : x < -1.5f ? -1.5f : x;
    return x - 0.148148148f * x * x * x;
}
static inline float flush(float x) { return (x > -1e-15f && x < 1e-15f) ? 0.0f : x; }
#define FL(v) ((v) = flush(v))                  /* once a block on a decaying state: no denormals, cheaply */
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

/* the TPT state-variable filter (Zavalishin): g = tan(pi fc / SR), k = 1 / Q */
typedef struct { float ic1, ic2; } svf_t;
typedef struct { float g, k, a1; } svfc_t;
static inline void svf_coef(svfc_t *c, float fc, float k)
{
    fc = clampf(fc, 10.0f, 18000.0f);
    c->g = fm_tanf(FM_PI * fc * ISR);
    c->k = k;
    c->a1 = 1.0f / (1.0f + c->g * (c->g + k));
}
/* one sample: low, band and high */
static inline void svf_run(svf_t *s, const svfc_t *c, float x, float *lp, float *bp, float *hp)
{
    float h = (x - (c->g + c->k) * s->ic1 - s->ic2) * c->a1;
    float v1 = c->g * h, b = v1 + s->ic1;
    float v2 = c->g * b, l = v2 + s->ic2;
    s->ic1 = b + v1;
    s->ic2 = l + v2;
    *lp = l; *bp = b; *hp = h;
}

/* a slow smooth random: a new target every 1/rate s, glided to */
typedef struct { float v, t, ph; } wander_t;
static inline float wander(wander_t *w, float rate, float dt, uint32_t *r)
{
    w->ph += rate * dt;
    if (w->ph >= 1.0f) { w->ph -= fm_floorf(w->ph); w->t = rndf(r); }
    w->v += (w->t - w->v) * clampf(rate * dt * 3.0f, 0.0f, 1.0f);
    return w->v;
}

#define NGRAIN 8
typedef struct { float pos, inc, age, len, amp; } grain_t;
typedef struct {                        /* a voice: one note of the layer's chord */
    float ph[6], z[10];
    svf_t f[4];
    uint32_t r, burst, cnt;
    uint32_t hw;                        /* HOWL's write index */
    float lp2;                          /* log2 of its pitch / 440 Hz, glided */
    float vf;                           /* in / out of the chord, 0..1 */
    float det;                          /* its own place in DETUNE, -1..1 */
    wander_t wd, wu;                    /* its drift; its unrest */
} md_voice_t;
static const float ROT_RATIO[16] = {0.25f, 0.5f, 0.707f, 1.0f, 1.414f, 1.5f, 2.0f, 2.76f,
                                    3.0f, 3.5f, 4.2f, 5.4f, 6.0f, 7.13f, 8.5f, 11.3f};

/* polyBLEP: a saw's step smoothed (t: the phase, dt: the step) */
static inline float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
static inline float saw(float *ph, float dt)
{
    float t = *ph + dt;
    if (t >= 1.0f) t -= 1.0f;
    *ph = t;
    return 2.0f * t - 1.0f - blep(t, dt);
}

/* Each engine fills out[n] (mono) for one voice, its frequency glided f0..f1 across the block, with K1..K3 a, b, c
 * (0..1) and ew, the layer's slow wander (-1..1). */
typedef struct { float a, b, c, ew, nvf; } ek_t;   /* the knobs, the wander, 1 / voices */

/* HIVE: a Lyra-like pair, two sines detuned, each modulating the other, through a sharpening clip. a DETUNE (up to
 * 3 %), b CROSS (cross-FM), c SHARP (drive into the clip). A third sine an octave down holds the floor. */
static void eng_hive(md_voice_t *v, float *out, uint32_t n, float f0, float f1, const ek_t *k)
{
    float d = 1.0f + k->a * k->a * 0.03f, x = k->b * k->b * 0.9f, drive = 1.0f + k->c * k->c * 14.0f;
    float inc = f0 * ISR, dinc = (f1 - f0) * ISR / (float)n, norm = 0.55f / sat(drive * 0.8f);
    float ya = v->z[0], yb = v->z[1];
    for (uint32_t i = 0; i < n; i++, inc += dinc) {
        v->ph[0] = wrap1(v->ph[0] + inc);
        v->ph[1] = wrap1(v->ph[1] + inc * d);
        v->ph[2] = wrap1(v->ph[2] + inc * 0.5f);
        float na = psin(wrap1(v->ph[0] + x * yb));
        float nb = psin(wrap1(v->ph[1] + x * ya));
        ya = na; yb = nb;
        float y = sat(drive * (0.4f * (ya + yb) + 0.25f * psin(v->ph[2]))) * norm;
        v->z[2] += (y - v->z[2]) * 0.55f;                        /* (the edges a little rounder: ~6 kHz) */
        out[i] = v->z[2];
    }
    v->z[0] = ya; v->z[1] = yb;
}

/* SWARM: five saws spread apart into a resonant low-pass. a SPREAD (up to 70 cents), b BRIGHT (the cutoff, 1..90x
 * the pitch), c GRIT (resonance and drive) */
static const float SPREAD[5] = {-1.0f, -0.45f, 0.0f, 0.5f, 1.0f};
static void eng_swarm(md_voice_t *v, float *out, uint32_t n, float f0, float f1, const ek_t *k)
{
    float sp = k->a * k->a * 0.04f, ratio[5], inc = f0 * ISR, dinc = (f1 - f0) * ISR / (float)n;
    svfc_t fc;
    svf_coef(&fc, f1 * fm_exp2f(k->b * 6.5f) + 30.0f, 2.0f - 1.85f * k->c);
    float drive = 1.0f + k->c * k->c * 10.0f, dmk = 0.6f / sat(0.3f * drive);
    for (uint32_t j = 0; j < 5; j++) ratio[j] = 1.0f + SPREAD[j] * sp;
    for (uint32_t i = 0; i < n; i++, inc += dinc) {
        float s = 0.0f, lo, bp, hp;
        for (uint32_t j = 0; j < 5; j++) s += saw(&v->ph[j], inc * ratio[j]);
        svf_run(&v->f[0], &fc, s * 0.22f, &lo, &bp, &hp);
        out[i] = sat(lo * drive) * dmk * 0.65f;
    }
}

/* ROT: two-operator FM, the modulator feeding back on itself. a RATIO (16 steps, most of them inharmonic),
 * b INDEX, c FEEDBACK (toward noise) */
static void eng_rot(md_voice_t *v, float *out, uint32_t n, float f0, float f1, const ek_t *k)
{
    float target = ROT_RATIO[(uint32_t)(k->a * 15.99f)];
    if (v->z[2] <= 0.0f) v->z[2] = target;
    v->z[2] += (target - v->z[2]) * 0.05f;                       /* the ratio glides (a few blocks) */
    float ratio = v->z[2], idx = k->b * k->b * 2.2f * (1.0f + 0.25f * k->ew), fb = k->c * k->c * 1.3f;
    float inc = f0 * ISR, dinc = (f1 - f0) * ISR / (float)n, ym = v->z[0], yp = v->z[1];
    for (uint32_t i = 0; i < n; i++, inc += dinc) {
        v->ph[0] = wrap1(v->ph[0] + inc);
        v->ph[1] = wrap1(v->ph[1] + inc * ratio);
        float m = psin(wrap1(v->ph[1] + fb * 0.5f * (ym + yp)));
        yp = ym; ym = m;
        out[i] = psin(wrap1(v->ph[0] + idx * m)) * 0.6f;
    }
    v->z[0] = ym; v->z[1] = yp;
}

/* WIND: noise through two resonant band-passes, one at the pitch, one a fifth up that the weather sweeps.
 * a FOCUS (hiss .. whistle), b SWEEP (how far the second wanders), c RUMBLE (brown noise underneath) */
static void eng_wind(md_voice_t *v, float *out, uint32_t n, float f0, float f1, const ek_t *k)
{
    (void)f0;
    float q = 0.6f * fm_exp2f(k->a * 6.0f), kq = 1.0f / q;
    svfc_t c1, c2;
    svf_coef(&c1, f1, kq);
    svf_coef(&c2, f1 * 1.5f * fm_exp2f(k->ew * k->b * 2.5f), kq);
    float g = 2.6f * fm_sqrtf(q) * kq, rum = k->c * k->c * 1.6f;
    for (uint32_t i = 0; i < n; i++) {
        float x = rndf(&v->r), lo, bp, hp, bp2;
        svf_run(&v->f[0], &c1, x, &lo, &bp, &hp);
        svf_run(&v->f[1], &c2, x, &lo, &bp2, &hp);
        v->z[0] += (x - v->z[0]) * 0.012f;                       /* brown-ish (noise: never denormal) */
        v->z[1] += (v->z[0] - v->z[1]) * 0.02f;
        out[i] = (bp + 0.7f * bp2) * g + v->z[1] * rum * 3.0f;
    }
}

/* HOWL: a feedback loop tuned to the pitch (a delay line, damped, saturated), excited by noise. a FEEDBACK (past 1:
 * it screams on its own), b DAMP (dark .. bright), c EXCITE (noise in, and the loop's flutter) */
static void eng_howl(md_voice_t *v, int16_t *buf, float *out, uint32_t n, float f0, float f1, const ek_t *k)
{
    (void)f0;
    float d = clampf(SR / f1, 4.0f, (float)(HOWL_N - 4u));
    d *= 1.0f + 0.004f * k->c * k->ew;                           /* the loop flutters */
    float fb = 0.75f + k->a * 0.42f, damp = 0.08f + k->b * k->b * 0.9f, exc = 0.004f + k->c * k->c * 0.35f;
    float z = v->z[0], dc = v->z[1];
    uint32_t w = v->hw;
    for (uint32_t i = 0; i < n; i++) {
        float rp = (float)w - d + (float)HOWL_N;
        uint32_t i0 = (uint32_t)rp;
        float fr = rp - (float)i0;
        float y0 = (float)buf[i0 & (HOWL_N - 1u)], y1 = (float)buf[(i0 + 1u) & (HOWL_N - 1u)];
        float y = (y0 + (y1 - y0) * fr) * (1.0f / 32767.0f);
        z += (y - z) * damp;
        dc += (z - dc) * 0.002f;                                 /* the loop's DC out */
        float s = sat(fb * (z - dc) * 1.2f + rndf(&v->r) * exc);
        buf[w & (HOWL_N - 1u)] = (int16_t)(s * 32767.0f);
        w++;
        out[i] = (z - dc) * 0.7f;
    }
    v->z[0] = z; v->z[1] = dc; v->hw = w & (HOWL_N - 1u);
}

/* GEIGER: random clicks, from a few a minute to a storm, raw or ringing at the pitch, with fire's crackle (clusters
 * of them) and pops. a RATE, b RING (raw .. a ping at the pitch), c FIRE (bursts and pops). A chord shares the rate */
static void eng_geiger(md_voice_t *v, float *out, uint32_t n, float f0, float f1, const ek_t *k)
{
    (void)f0;
    float rate = 0.3f * fm_exp2f(k->a * 12.5f) * k->nvf, p = rate * ISR;
    svfc_t fc;
    svf_coef(&fc, f1 * 2.0f, 1.0f / (2.0f + k->b * k->b * 60.0f));
    float ring = k->b * k->b, raw = 1.0f - ring, c = k->c;
    for (uint32_t i = 0; i < n; i++) {
        float imp = 0.0f, lo, bp, hp;
        float pb = v->burst ? 0.04f : 0.0f;
        if (rndu(&v->r) < p + pb) {
            float amp = 0.25f + 0.75f * rndu(&v->r);
            if (rndu(&v->r) < 0.05f) amp *= 2.0f;                /* now and then a loud one */
            imp = rnd32(&v->r) & 1u ? amp : -amp;
            if (v->burst) v->burst--;
            else if (rndu(&v->r) < c) v->burst = 2u + (rnd32(&v->r) & 31u) * (uint32_t)(1.0f + c * 3.0f);
            md_events++;
        }
        svf_run(&v->f[0], &fc, imp, &lo, &bp, &hp);
        float click = imp - v->z[0];                             /* a sharp edge: the impulse less the last */
        v->z[0] = imp;
        v->z[1] += (imp * 6.0f - v->z[1]) * 0.03f;               /* fire's pops: the impulses low-passed */
        v->z[2] += (v->z[1] - v->z[2]) * 0.05f;
        out[i] = click * raw * 0.7f + bp * ring * 4.0f + v->z[2] * c * 0.9f;
    }
}

/* HUM: a transformer's hum: the mains tone, rectified into buzz, a loose lamination rattling, sagging under load.
 * a BUZZ (sine .. rectified, driven), b RATTLE (the buzzing bursts), c SAG (the load: droop, 100 Hz ripple) */
static void eng_hum(md_voice_t *v, float *out, uint32_t n, float f0, float f1, const ek_t *k)
{
    float sag = 1.0f + k->c * 0.012f * k->ew;
    float inc = f0 * ISR * sag, dinc = (f1 - f0) * ISR * sag / (float)n;
    float a = k->a, drive = 1.0f + a * a * 16.0f, dn = 1.0f / sat(drive * 0.7f), rp = k->b * k->b * 18.0f * ISR;
    for (uint32_t i = 0; i < n; i++, inc += dinc) {
        v->ph[0] = wrap1(v->ph[0] + inc);
        v->ph[1] = wrap1(v->ph[1] + 100.0f * ISR);               /* the ripple: 100 Hz, whatever the note */
        float s = psin(v->ph[0]), r = (fm_fabsf(s) - 0.6366f) * 2.2f;
        float y = s * (1.0f - a) + r * a + psin(wrap1(v->ph[0] * 3.0f)) * a * 0.25f;
        y = sat(y * drive * 0.7f) * dn;
        y *= 1.0f - k->c * 0.4f * (0.5f + 0.5f * psin(v->ph[1]));
        if (rndu(&v->r) < rp) v->z[0] = 0.4f + 0.6f * rndu(&v->r);   /* a rattle starts */
        v->z[0] *= 0.9993f;
        float nz = rndf(&v->r);
        v->z[1] += (nz - v->z[1]) * 0.5f;
        float rat = (nz - v->z[1]) * v->z[0] * (s > 0.0f ? 1.0f : 0.3f);   /* bright noise, gated by the wave */
        out[i] = (y * 0.5f + rat * 1.4f * k->b) * 0.8f;
    }
}

/* SCRAPE: metal scraped and bowed: four inharmonic resonances (a plate's) driven by friction noise and stick-slip
 * at the pitch. a PRESSURE (bow and noise in), b METAL (how far apart, how long they ring), c GRIND (bursts) */
static const float PLATE[4] = {1.0f, 2.32f, 4.25f, 6.63f}, PLATE_G[4] = {1.0f, 0.75f, 0.55f, 0.4f};
static void eng_scrape(md_voice_t *v, float *out, uint32_t n, float f0, float f1, const ek_t *k)
{
    (void)f0;
    svfc_t c[4];
    float q = 15.0f + k->b * k->b * 160.0f, kq = 1.0f / q, spread = 0.55f + k->b * 0.9f;
    for (uint32_t j = 0; j < 4; j++) svf_coef(&c[j], f1 * (1.0f + (PLATE[j] - 1.0f) * spread), kq);
    float inc = f1 * ISR, gp = (1.5f + k->c * k->c * 70.0f) * ISR, gain = 2.4f / fm_sqrtf(q);
    for (uint32_t i = 0; i < n; i++) {
        float imp = 0.0f;
        v->ph[0] += inc * (1.0f + 0.03f * k->c * rndf(&v->r));    /* stick-slip: a catch each period, unsteady */
        if (v->ph[0] >= 1.0f) { v->ph[0] -= 1.0f; imp = 0.4f + 0.6f * k->a; }
        if (rndu(&v->r) < gp) v->z[0] = 0.3f + 0.7f * rndu(&v->r);   /* a grinding burst */
        v->z[0] *= 0.9985f;
        float e = rndf(&v->r) * (k->a * 0.5f + v->z[0] * k->c * 1.2f) + imp;
        float y = 0.0f, lo, bp, hp;
        for (uint32_t j = 0; j < 4; j++) { svf_run(&v->f[j], &c[j], e, &lo, &bp, &hp); y += bp * PLATE_G[j]; }
        out[i] = sat(y * gain * 3.0f) * 0.6f;
    }
}

/* CHOIR: a dead choir: three voices a little apart, buzzing through three dark vowel formants, with breath.
 * a VOWEL (oo .. oh .. ah .. eh), b BREATH, c CROWD (how far apart the three, how unsteady) */
static const float VOWEL[4][3] = {{325.0f, 700.0f, 2530.0f}, {450.0f, 800.0f, 2830.0f}, {700.0f, 1150.0f, 2800.0f},
                                  {550.0f, 1650.0f, 2450.0f}};
static void eng_choir(md_voice_t *v, float *out, uint32_t n, float f0, float f1, const ek_t *k)
{
    float pos = k->a * 2.999f, fr = pos - (float)(uint32_t)pos, fq[3];
    uint32_t vi = (uint32_t)pos;
    svfc_t c[3];
    static const float FQ[3] = {9.0f, 11.0f, 13.0f}, FG[3] = {1.0f, 0.55f, 0.3f};
    for (uint32_t j = 0; j < 3; j++) {
        fq[j] = VOWEL[vi][j] + (VOWEL[vi + 1][j] - VOWEL[vi][j]) * fr;
        svf_coef(&c[j], fq[j] * (1.0f + 0.03f * k->ew), 1.0f / FQ[j]);
    }
    float d = k->c * 0.014f + 0.002f, inc = f0 * ISR, dinc = (f1 - f0) * ISR / (float)n, br = k->b;
    for (uint32_t i = 0; i < n; i++, inc += dinc) {
        v->ph[5] = wrap1(v->ph[5] + 5.1f * ISR);                 /* vibrato, a little unsteady */
        float vib = 1.0f + 0.004f * psin(v->ph[5]) * (0.5f + k->c);
        float s = saw(&v->ph[0], inc * vib) + saw(&v->ph[1], inc * vib * (1.0f + d)) + saw(&v->ph[2], inc * (1.0f - d));
        float x = s * 0.33f * (1.0f - br * 0.6f) + rndf(&v->r) * br * 0.9f;
        float y = 0.0f, lo, bp, hp;
        for (uint32_t j = 0; j < 3; j++) { svf_run(&v->f[j], &c[j], x, &lo, &bp, &hp); y += bp * c[j].k * FG[j]; }
        out[i] = sat(y * 9.0f) * 0.55f;
    }
}

/* STATIC: a shortwave set between stations: static and crackle, a heterodyne whistle drifting, and a signal (a
 * keyed tone) coming and going. a TUNE (the whistle, and how far it drifts), b SIGNAL, c FADE (how deep the fading) */
static void eng_static(md_voice_t *v, float *out, uint32_t n, float f0, float f1, const ek_t *k)
{
    (void)f0;
    svfc_t cs;
    svf_coef(&cs, 1600.0f + 900.0f * k->ew, 0.9f);
    float wf = f1 * 2.0f * fm_exp2f(k->a * k->ew * 1.5f), winc = wf * ISR, sinc = f1 * 4.0f * ISR;
    float fade = 1.0f - k->c * 0.95f * (0.5f + 0.5f * k->ew);    /* the station's level, fading */
    for (uint32_t i = 0; i < n; i++) {
        float nz = rndf(&v->r), lo, bp, hp, crk = 0.0f;
        svf_run(&v->f[0], &cs, nz, &lo, &bp, &hp);
        if (rndu(&v->r) < 25.0f * ISR) { crk = rndf(&v->r) * 0.9f; md_events++; }
        v->ph[0] = wrap1(v->ph[0] + winc);
        v->ph[1] = wrap1(v->ph[1] + sinc);
        if (!v->cnt) {                                           /* the key: dits and dahs, gaps between letters */
            uint32_t r = rnd32(&v->r);
            v->z[5] = v->z[5] > 0.5f ? 0.0f : 1.0f;
            v->cnt = (uint32_t)(SR * 0.07f) * (v->z[5] > 0.5f ? ((r & 3u) ? 1u : 3u) : ((r & 7u) ? 1u : 3u + (r & 4u)));
        }
        v->cnt--;
        v->z[6] += (v->z[5] - v->z[6]) * 0.01f;
        float sig = psin(v->ph[1]) * v->z[6] * k->b;
        float st = bp * 0.9f * (1.0f - k->b * 0.4f) + crk;
        float wh = psin(v->ph[0]) * k->a * 0.25f;
        out[i] = sat(((st + wh) * (0.4f + 0.6f * (1.0f - fade)) + sig * fade * 0.8f) * 2.0f) * 0.6f;
    }
}

/* CHAOS: the logistic map clocked at the pitch (order breaking into chaos), bending a sine; the clock now and then
 * fractures to another rate. a CHAOS (r 3.57 .. 4), b BREAK (how often it fractures), c GRIT (stepped and crushed) */
static void eng_chaos(md_voice_t *v, float *out, uint32_t n, float f0, float f1, const ek_t *k)
{
    static const float JUMP[5] = {0.5f, 0.75f, 1.5f, 2.0f, 0.25f};
    float r = 3.57f + 0.43f * k->a, inc = f0 * ISR, dinc = (f1 - f0) * ISR / (float)n;
    float pj = k->b * k->b * 3.0f * ISR, c = k->c, q = 48.0f - c * 40.0f;
    if (v->z[2] <= 0.0f) v->z[2] = 1.0f;
    for (uint32_t i = 0; i < n; i++, inc += dinc) {
        if (v->cnt) { if (--v->cnt == 0) v->z[2] = 1.0f; }
        else if (rndu(&v->r) < pj) { v->z[2] = JUMP[rnd32(&v->r) % 5u]; v->cnt = 2000u + (rnd32(&v->r) % 14000u); }
        v->ph[0] += inc * v->z[2];
        if (v->ph[0] >= 1.0f) {                                  /* the map steps */
            v->ph[0] -= 1.0f;
            float x = v->z[1];
            v->z[0] = x;
            x = r * x * (1.0f - x);
            if (x < 0.0001f || x > 0.9999f) x = 0.3f + 0.4f * rndu(&v->r);
            v->z[1] = x;
        }
        float m = v->z[0] + (v->z[1] - v->z[0]) * v->ph[0];      /* between its steps, or held (GRIT) */
        m += (v->z[1] - m) * c;
        v->ph[1] = wrap1(v->ph[1] + inc * v->z[2]);
        float s = psin(wrap1(v->ph[1] + k->a * 0.6f * (m - 0.5f)));
        float y = (m * 2.0f - 1.0f) * (0.25f + 0.45f * k->a) + s * (1.0f - k->a * 0.5f);
        if (c > 0.05f) y = fm_floorf(y * q + 0.5f) / q;
        out[i] = sat(y) * 0.5f;
    }
}

