/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): the prototype's analog voice (v5_template.html, class AVoice / avVoice), integer only, as
 * the SYNTH engine (engine 13, in SLICE's place). Per note:
 *   oscillator A, stacked up to 7 times across the stereo field (detune spread, a few random cents each: analog
 *   life), optionally hard-synced to B; oscillator B; a sub square an octave below; noise. Waves: polyBLEP saw,
 *   pulse (PWM), triangle, sine. Poly-Mod: the filter envelope bends A (semitones), B's wave modulates A's pitch.
 *   A Moog-style ladder (four one-pole stages, the feedback through tanh) for left and right, twice the sample rate,
 *   its cutoff from the base, the filter envelope (octaves), key follow. ADSR for the level and the filter (linear
 *   attack, exponential decay and release), a scoop, delayed vibrato, slow analog drift, tape wobble, a tempo gate,
 *   a clean sine body.
 * Nov 30: in float on the FM-1's FPU, after the prototype's AVoice line by line (the integer version's 64-bit
 * multiplies beside 16-bit loads trip the chip's fault, felucca-bsp docs/CPU.md: clicks; float code has none).
 * The oscillators and ladders at the sample rate (the prototype's twice it: EDIT 2 "2X"; no difference heard, Nov 29).
 * The prototype computes pitch and envelopes every sample, its cutoff every 8; here all three every SY_CT (8)
 * samples (the level ramps between). The float math (coefficients, the unison's pans, the cutoff table) is done
 * by tools/gen_sy_tables.py. Left and right are both computed (the cost is real); the part gets their mid for now
 * (the stereo side through SPREAD: to do). Phase 5 first step: two sounds for the CPU test. */
#define SY_CT 8
#define SY_CT 8
#define SY_POLY NVOICE
#define SY_U 7
typedef struct {
    int uni, aw, bw, sync;
    float ana;                           /* random tuning, cents */
    float apw, alvl, bpw, blvl, bct;     /* B's offset, cents */
    float pmenv, pmb;                    /* Poly-Mod: filter env -> A (semitones), B -> A */
    float sub, nz, pwmhz, pwmd;
    float cut, fenv, key, k, drive, sc; /* Hz, Hz; key follow; ladder feedback; drive; 1 / (2 drive) */
    float atk, dk, sus, fatk, fdk, fsus, relk;   /* per sample: attack step, decay and release coefficients */
    float vibhz, vibct, vibdel, wob, scoop, scoopk, gate_beats, gated, body, amp;
    float spread, det, asemi;            /* the stack: its pan spread, detune (cents), A's offset (cents); sy_note_on builds it */
} sy_patch_t;
/* .. as stored (tools/gen_sy_tables.py SY_HF, Dec 1): half floats, times in seconds; sy_patch_get makes the floats */
enum { SH_ANA, SH_APW, SH_ALVL, SH_BPW, SH_BLVL, SH_BCT, SH_PMENV, SH_PMB, SH_SUB, SH_NZ, SH_PWMHZ, SH_PWMD, SH_CUT,
       SH_FENV, SH_KEY, SH_K, SH_DRIVE, SH_A, SH_D, SH_SUS, SH_FA, SH_FD, SH_FSUS, SH_R, SH_VIBHZ, SH_VIBCT, SH_VIBDEL,
       SH_WOB, SH_SCOOP, SH_SCOOPT, SH_GATEB, SH_GATED, SH_BODY, SH_AMP, SH_SPREAD, SH_DET, SH_ASEMI, SH_N };
typedef struct { uint8_t uni, aw, bw, sync; uint16_t h[SH_N]; } sy_hpatch_t;
/* the general voice's sounds (gv_voice.c; tools/gen_sy_tables.py gv_patch: units as v5_template.html voice()). Every
 * number a half float (gv_h): the table stays small (Nov 30, the app slot) */
#define GV_OSC 9
#define GV_CP 16                         /* its copies (oscillators x the stack) at most */
typedef uint16_t gv_h16;
typedef struct {
    uint8_t nosc, nfm, npart, nreso;     /* its oscillators, FM layers, partials, resonators (the last three in GV_X) */
    uint16_t x, xo;                      /* .. where its lists start in GV_X; its oscillators (wave, cents, semitones, level) */
    uint8_t uni, vibsq, ntrack, ncol, f24, tremsq, impburst, bloomw;
    gv_h16 us, spread, ana, drift, vibhz, vibct, vibdel, wob, pdrop, pdtau, glide, sub, nlvl, nfreq, nq;
    gv_h16 dist, crush, growl, cut, res, fenv, fA, fD, fS, flfohz, flfod, A, D, S, R, amp, body, tremhz, tremd;
    gv_h16 gatebeats, gated, rmul, ring0, ringmix, imprate, implvl, bloomsemi, bloomlvl, bloomsec, ksdec, ksbr, tr;
    uint8_t nfb, nseq, fvox, ftrack, morphed, drone;   /* formants: bands a vowel, vowels; sung (FMT5); .. ; a drone */
    gv_h16 fsh, mtau, vstep, fbody, breath, evo, edrift;   /* the shift, the morph's tau, vowels / s; body; breath; evolve */
} gv_patch_t;
#include "felucca_sy.h"                  /* tools/gen_sy_tables.py */

typedef struct {
    uint8_t kind;                        /* 0 the analog voice (sy_note_t), 1 the general voice (gv_note_t): first in both */
    float pa[SY_U], ra[SY_U], ga[SY_U], gb[SY_U];   /* A's phases (0..1), ratios, the stack's pans x A's level */
    float pb, rb, psub, ppw, pv, pg, pw1, pw2, pbody;
    float drift, dtgt, ae, fe, scp, a0;  /* drift (cents); the envelopes; the scoop now (cents); the level last tick */
    float sL[4], sR[4], yL, yR;          /* the ladders */
    float lcut, fo, keyoct, vg, scoopk8; /* log2 Hz; env depth (octaves); key follow (octaves); level; scoop per tick */
    float inc[SY_U], incb, incsub, incbody, G, pwa, pwb, gate;   /* this tick's */
    uint32_t t, rs;
    uint8_t ast, fst, snd, dead, fast, os, uni;
    sy_patch_t P;                        /* its sound (sy_patch_get; the note slot has the room: gv_note_t is larger) */
} sy_note_t;
#define GV_FM 3
#define GV_PART 6
#define GV_RESO 4
#define GV_FB 10                         /* formant bands (2 singers x 5) */
#define GV_KS 320                        /* a plucked string's line (int16): longer ones run at 1/2, 1/3 .. of the rate */
typedef struct {                         /* a general-voice note (gv_voice.c) */
    uint8_t kind, snd, dead, ast, fst, ncp, nfm, kst;
    uint8_t w[GV_CP];
    float ph[GV_CP], rt[GV_CP], g[GV_CP], inc[GV_CP], dph[GV_CP], dinc[GV_CP];
    float psub, pbody, pdr, drinc, pv, pw1, pw2, w1inc, w2inc, ptr, pfl, incsub, incb, f0;
    float ae, fe, fc, fcs, cut0, top, tv, pe, pek, vg, vb;   /* (fcs: where the cutoff's attack starts) */
    float b[2][5], z[2][2], nc[5], nz[2], nb0, nb1, nb2, nl, tl1, tl2;
    float pp[GV_PART], pe2[GV_PART];     /* partials: phases, levels */
    float rc[GV_RESO][5], rz[GV_RESO][2], rg[GV_RESO];   /* resonators */
    float ileft, ia, ik, igap, bph, bg, rph;   /* impulses; bloom; ring */
    union {
        struct { float cph, mph, dep, cr, sg; } fm[GV_FM];   /* FM: phases, depth (Hz), carrier ratio, its level */
        struct { int16_t line[GV_KS]; uint16_t n, idx, d, c; float g, br, norm, prev, cur, left; } ks;
        struct {                         /* batch 3: the sung voices' formants and breath, the drones' evolution */
            float fc[GV_FB][5], fz[GV_FB][2], fg[GV_FB], bc[5], bz[2], hc[5], hz[2], lc[5], lz[2], sh;
            float wd[GV_CP], lv[GV_CP], lt[GV_CP], g0[GV_CP];   /* the walks: detune (cents), level (now, target) */
            float evleft, ct, nb, nl, nlc, nfc, nf0, bl, rr, rrc, fv, fvc, wa;
            uint16_t fx;                 /* the formant data in GV_X */
            uint8_t k0, step, evon, evamp;
        } vx;
    } u;
    uint32_t t, rs;
} gv_note_t;
typedef union { sy_note_t a; gv_note_t g; } sy_slot_t;   /* a voice's state: either */
#if FM1SK_SY                             /* (Dec 16: left out, its tables kept for the reverb: no state to fit) */
ENG_MEM_FITS("SYNTH", sizeof(sy_slot_t) * SY_POLY);
#endif
static uint8_t sy_os2;                   /* (tests: the prototype's 2x rate; the FM-1 runs 1x: Nov 29, no difference heard) */
static uint32_t sy_rs = 0x5EED1234u;     /* the analog life's random numbers (all parts: only feel) */
static inline uint32_t sy_rnd(void) { return sy_rs = sy_rs * 1664525u + 1013904223u; }
static inline float sy_frnd(void) { return (float)(int32_t)sy_rnd() * (1.0f / 2147483648.0f); }   /* -1 .. 1 */

static sy_note_t *sy_note_of(track_t *t, voice_t *v)
{
    uint32_t i;
    if (t < &trk[0] || t >= &trk[NPART])
        return 0;
    i = (uint32_t)(v - t->v);
    return i < SY_POLY ? &((sy_slot_t *)ENG_MEM(t - trk) + i)->a : 0;
}

/* integer helpers (the reverb's settings use them, ow_reverb.c); out of line: a 64-bit multiply in a helper of its
 * own is clear of the chip's fault (felucca-bsp docs/CPU.md) */
static __attribute__((noinline)) uint32_t sy_exp2(int32_t x)
{
    int32_t i = x >> 16;
    uint32_t f = (uint32_t)x & 0xFFFFu, j = f >> 8, r = f & 255u;
    uint32_t a = SY_EXP2[j], b = SY_EXP2[j + 1u], v = (a + (uint32_t)(((uint64_t)(b - a) * r) >> 8)) >> 14;   /* Q16 */
    return i >= 0 ? v << i : v >> -i;
}
/* log2(x), x > 0: Q16 */
static int32_t sy_log2(uint32_t x)
{
    int32_t e = 0;
    uint32_t m;
    if (!x)
        return -(32 << 16);
    while (x >= 512u) {
        x >>= 1;
        e++;
    }
    while (x < 256u) {
        x <<= 1;
        e--;
    }
    m = x - 256u;                        /* x = 256 .. 511: 2^8 (1 + m / 256) */
    return ((e + 8) << 16) + (int32_t)SY_LOG2[m];
}

/* float helpers (no libm): 2^x, log2, tanh, the sine table */
static inline __attribute__((always_inline)) float sy_fexp2(float x)
{
    union { float f; uint32_t u; } e;
    int32_t i = (int32_t)(x >= 0.0f ? x : x - 1.0f);    /* floor */
    float f = x - (float)i;
    if (i < -126)
        return 0.0f;
    e.u = (uint32_t)(i + 127) << 23;
    return e.f * (1.0f + f * (0.693147182f + f * (0.240226507f + f * (0.0555041087f + f * (0.00961812911f + f * 0.00133335581f)))));
}
static inline __attribute__((always_inline)) float sy_flog2(float x)                    /* x > 0 */
{
    union { float f; uint32_t u; } m;
    float e, y;
    m.f = x;
    e = (float)((int32_t)((m.u >> 23) & 255u) - 127);
    m.u = (m.u & 0x007FFFFFu) | 0x3F800000u;             /* 1 .. 2 */
    y = m.f - 1.0f;
    return e + y * (1.44269502f + y * (-0.721347511f + y * (0.479381156f + y * (-0.347381472f + y * (0.240330398f + y * (-0.130412988f + y * 0.0369070284f))))));
}
static float sy_fsqrt(float x)                            /* x >= 0 (note-on only): a bit guess, three Newton steps */
{
    union { float f; uint32_t u; } c = {x};
    float y;
    if (x <= 0.0f)
        return 0.0f;
    c.u = (c.u >> 1) + 0x1FC00000u;
    y = c.f;
    y = .5f * (y + x / y);
    y = .5f * (y + x / y);
    return .5f * (y + x / y);
}
static inline __attribute__((always_inline)) float sy_ftanh(float x)                    /* Pade (7, 6), clamped past 4.97 */
{
    float x2;
    if (x > 4.97f)
        return 1.0f;
    if (x < -4.97f)
        return -1.0f;
    x2 = x * x;
    return x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2))) / (135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f)));
}
static inline __attribute__((always_inline)) float sy_fsin(float p)                     /* sin(2 pi p), p in 0 .. 1 */
{
    return (float)sine_i((uint32_t)(p * 4294967040.0f)) * (1.0f / 32768.0f);
}
static inline __attribute__((always_inline)) float sy_blep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
static inline __attribute__((always_inline)) float sy_wave(int w, float p, float dt, float pw)   /* the prototype's wave() */
{
    if (w == 0)
        return 2.0f * p - 1.0f - sy_blep(p, dt);
    if (w == 1) {
        float v = p < pw ? 1.0f : -1.0f, q = p + 1.0f - pw;
        if (q >= 1.0f)
            q -= 1.0f;
        v += sy_blep(p, dt);
        v -= sy_blep(q, dt);
        return v - (2.0f * pw - 1.0f);
    }
    if (w == 2)
        return p < .5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
    return sy_fsin(p);
}

/* AMP / FILTER ENV (hold EDIT, core.h DP_*): a time x2^(v / 16), a level + v / 64 (0..1) */
static float sy_dtime(const track_t *t, uint32_t id) { return t ? sy_fexp2((float)t->p[id] * (1.0f / 16.0f)) : 1.0f; }
static float sy_dlvl(const track_t *t, uint32_t id, float v)
{
    v += t ? (float)t->p[id] * (1.0f / 64.0f) : 0.0f;
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}
#include "gv_voice.c"                    /* the general voice (SYNTH 2, engine 14) */

/* SYNTH's sound s as floats (SY_HP: half floats; the per-sample coefficients from their times, as
 * tools/gen_sy_tables.py patch() computed them) */
static void sy_patch_get(uint32_t s, sy_patch_t *p, const track_t *t)   /* (t: AMP / FILTER ENV's offsets, 0 none) */
{
    const sy_hpatch_t *hp = &SY_HP[s % SY_NSOUND];
    const uint16_t *h = hp->h;
    float A = gv_h(h[SH_A]), D = gv_h(h[SH_D]) * sy_dtime(t, DP_ADEC), fA = gv_h(h[SH_FA]) * sy_dtime(t, DP_FATK);
    float fD = gv_h(h[SH_FD]) * sy_dtime(t, DP_FDEC), R = gv_h(h[SH_R]);
    float st = gv_h(h[SH_SCOOPT]);
    const float SR = 44100.0f;
    p->uni = hp->uni; p->aw = hp->aw; p->bw = hp->bw; p->sync = hp->sync;
    p->ana = gv_h(h[SH_ANA]); p->apw = gv_h(h[SH_APW]); p->alvl = gv_h(h[SH_ALVL]);
    p->bpw = gv_h(h[SH_BPW]); p->blvl = gv_h(h[SH_BLVL]); p->bct = gv_h(h[SH_BCT]);
    p->pmenv = gv_h(h[SH_PMENV]); p->pmb = gv_h(h[SH_PMB]); p->sub = gv_h(h[SH_SUB]); p->nz = gv_h(h[SH_NZ]);
    p->pwmhz = gv_h(h[SH_PWMHZ]); p->pwmd = gv_h(h[SH_PWMD]); p->cut = gv_h(h[SH_CUT]);
    p->fenv = gv_h(h[SH_FENV]) * sy_dtime(t, DP_FAMT);
    p->key = gv_h(h[SH_KEY]); p->k = gv_h(h[SH_K]); p->drive = gv_h(h[SH_DRIVE]); p->sc = .5f / p->drive;
    p->atk = 1.0f / (A * SR > 1.0f ? A * SR : 1.0f);
    p->dk = gv_omexp(4.0f / ((D > .002f ? D : .002f) * SR));
    p->sus = sy_dlvl(t, DP_ASUS, gv_h(h[SH_SUS]));
    p->fatk = 1.0f / (fA * SR > 1.0f ? fA * SR : 1.0f);
    p->fdk = gv_omexp(4.0f / ((fD > .002f ? fD : .002f) * SR));
    p->fsus = sy_dlvl(t, DP_FSUS, gv_h(h[SH_FSUS]));
    p->relk = gv_expn(5.0f / ((R > .005f ? R : .005f) * SR));
    p->vibhz = gv_h(h[SH_VIBHZ]); p->vibct = gv_h(h[SH_VIBCT]); p->vibdel = gv_h(h[SH_VIBDEL]) * SR;
    p->wob = gv_h(h[SH_WOB]); p->scoop = gv_h(h[SH_SCOOP]); p->scoopk = st > 0.0f ? gv_expn(3.0f / (st * SR)) : 0.0f;
    p->gate_beats = gv_h(h[SH_GATEB]); p->gated = gv_h(h[SH_GATED]); p->body = gv_h(h[SH_BODY]);
    p->amp = gv_h(h[SH_AMP]); p->spread = gv_h(h[SH_SPREAD]); p->det = gv_h(h[SH_DET]); p->asemi = gv_h(h[SH_ASEMI]);
}

/* the sound a part plays, in one numbering: SYNTH's (engine 13) 0 .. SY_NSOUND - 1, SYNTH 2's (engine 14, the general
 * voice) after them */
static uint32_t sy_snd(uint32_t engine, int32_t e0)
{
    return engine == ENGI_GV ? SY_NSOUND + (uint32_t)e0 % GV_N : (uint32_t)e0 % SY_NSOUND;
}

/* what a restarted analog-voice note keeps (sy_note_on) */
typedef struct { float ae, a0, pa[SY_U], pb, psub, pbody, sL[4], sR[4], yL, yR; uint32_t uni; } sy_carry_t;
static void sy_carry_save(const sy_note_t *n, sy_carry_t *c)
{
    c->ae = n->ae;
    c->a0 = n->a0;
    memcpy(c->pa, n->pa, sizeof c->pa);
    c->pb = n->pb;
    c->psub = n->psub;
    c->pbody = n->pbody;
    memcpy(c->sL, n->sL, sizeof c->sL);
    memcpy(c->sR, n->sR, sizeof c->sR);
    c->yL = n->yL;
    c->yR = n->yR;
    c->uni = n->uni;
}
static void sy_carry_load(sy_note_t *n, const sy_carry_t *c)
{
    uint32_t u;
    n->ae = c->ae;
    n->a0 = c->a0;
    for (u = 0; u < n->uni && u < c->uni; u++)
        n->pa[u] = c->pa[u];
    n->pb = c->pb;
    n->psub = c->psub;
    n->pbody = c->pbody;
    memcpy(n->sL, c->sL, sizeof c->sL);
    memcpy(n->sR, c->sR, sizeof c->sR);
    n->yL = c->yL;
    n->yR = c->yR;
}
static void sy_note_start(track_t *t, voice_t *v, sy_note_t *n, uint32_t s);

/* At most SY_STARTS notes start in one block (a block: mix_block, sy_blk_now); the rest the next (a 5-note chord over
 * ~2 ms): a note's start costs ~10-20 blocks' worth of its playing, and a chord's starts in one block passed the
 * audio's deadline on the FM-1 (the user, Dec 1: clicks on chords and fast playing, none in SEQ where one note starts).
 * A note waiting (sy_pend) lets the voice's old note play on meanwhile (no cut) */
#define SY_STARTS 2u
static volatile uint32_t sy_blk_now;                     /* (fx.c mix_block: +1 a block) */
static uint32_t sy_blk_seen, sy_starts;
static uint8_t sy_pend[NPART][SY_POLY];
static int sy_may_start(void)
{
    if (sy_blk_seen != sy_blk_now) {
        sy_blk_seen = sy_blk_now;
        sy_starts = 0;
    }
    if (sy_starts >= SY_STARTS)
        return 0;
    sy_starts++;
    return 1;
}
static void sy_note_now(track_t *t, voice_t *v);
static void sy_note_on(track_t *t, voice_t *v)
{
    uint32_t i = (uint32_t)(v - t->v), k = (uint32_t)(t - trk);
    if (k >= NPART || i >= SY_POLY)
        return;
    if (sy_may_start()) {
        sy_pend[k][i] = 0;
        sy_note_now(t, v);
    } else {
        sy_pend[k][i] = 1;                              /* (sy_render_any starts it when there is room) */
    }
}
static void sy_note_now(track_t *t, voice_t *v)
{
    sy_note_t *n = sy_note_of(t, v);
    uint32_t s = sy_snd(t->engine, t->p[P_E0]);
    if (!n)
        return;
    if (s >= SY_NSOUND) {
        gv_note_on(t, v, s - SY_NSOUND);
        ((gv_note_t *)(void *)n)->kind = 1;
        return;
    }
    /* a voice still sounding, started again (a key pressed during its release, the part's oldest voice taken for a new
     * note: voice.c restarts it in place): the new note goes on from its level, phases and filters (Felucca's engines
     * do: resetting them clicked, the user Dec 1); the attack rises from there */
#ifndef SY_NOCARRY                                       /* (tests: the old way, for comparison) */
    if (!n->kind && !n->dead && n->ae > 0.0f) {
        sy_carry_t c;
        sy_carry_save(n, &c);
        sy_note_start(t, v, n, s);
        sy_carry_load(n, &c);
        return;
    }
#endif
    sy_note_start(t, v, n, s);
}

static void sy_note_start(track_t *t, voice_t *v, sy_note_t *n, uint32_t s)
{
    const sy_patch_t *p;
    uint32_t u, k;
    float fe;
    memset(n, 0, sizeof *n);
    sy_patch_get(s, &n->P, t);
    p = &n->P;
    n->snd = (uint8_t)s;
    n->os = sy_os2 ? 2u : 1u;
    /* EDIT's VOICES (P_E6: 0 = the sound's own, 1..7) and DETUNE (P_E7: 0 = its own, +-1/2 cent a step; ow_ui.c shows
     * 0..100 = 0..50 cents): the stack
     * built again as the prototype builds it (avVoice: x across -1..1, pan x spread, levels sqrt(2 / U)) */
    n->uni = (uint8_t)(t->p[P_E6] > 0 && t->p[P_E6] <= SY_U ? t->p[P_E6] : p->uni);
    for (u = 0; u < n->uni; u++) {
        float x, gl, gr, xs;
        {
            float pan, nu = (float)n->uni;
            x = n->uni > 1u ? (float)u / (nu - 1.0f) * 2.0f - 1.0f : 0.0f;
            pan = x * p->spread;
            gl = sy_fsqrt((1.0f - pan) * (1.0f / nu));
            gr = sy_fsqrt((1.0f + pan) * (1.0f / nu));
            float dd = p->det + (float)t->p[P_E7] * .5f;
            xs = p->asemi + x * (dd > 0.0f ? dd : 0.0f);
        }
        n->pa[u] = (float)(sy_rnd() >> 8) * (1.0f / 16777216.0f);
        n->ra[u] = sy_fexp2((xs + sy_frnd() * p->ana) * (1.0f / 1200.0f));
        n->ga[u] = gl * p->alvl;
        n->gb[u] = gr * p->alvl;
    }
    n->fast = p->aw == 0 && p->pmb == 0.0f && !p->sync;
    n->pb = (float)(sy_rnd() >> 8) * (1.0f / 16777216.0f);
    n->rb = sy_fexp2((p->bct + sy_frnd() * p->ana) * (1.0f / 1200.0f));
    n->ppw = (float)(sy_rnd() >> 8) * (1.0f / 16777216.0f);
    n->pw1 = (float)(sy_rnd() >> 8) * (1.0f / 16777216.0f);
    n->pw2 = (float)(sy_rnd() >> 8) * (1.0f / 16777216.0f);
    n->scp = p->scoop;
    n->scoopk8 = p->scoopk;
    for (k = 0; k < 3u; k++)
        n->scoopk8 *= n->scoopk8;                         /* (per SY_CT = 8 samples) */
    n->vg = SY_VG[v->vel & 127];
    fe = p->fenv * SY_VB[v->vel & 127];
    n->lcut = sy_flog2(p->cut);
    n->fo = sy_flog2((p->cut + (fe > 0.0f ? fe : 0.0f)) / p->cut);
    n->keyoct = p->key * (float)((int32_t)v->note - 60) * (1.0f / 12.0f);
    n->rs = sy_rnd();
}

/* once every SY_CT samples: pitch, cutoff, widths, gate */
static inline void sy_tick(sy_note_t *n, const sy_patch_t *p, const vmod_t *m, float cofs)
{
    float c, fB, fA, lf, idx, fr, os = (float)n->os;
    uint32_t u, i;
    const uint16_t *G;
    n->scp *= n->scoopk8;                                 /* pitch: scoop, vibrato, drift, wobble (cents) */
    c = n->scp;
    if (p->vibct != 0.0f) {
        float ramp = ((float)n->t - p->vibdel) * (1.0f / 13230.0f);   /* (over .3 s) */
        ramp = ramp < 0.0f ? 0.0f : ramp > 1.0f ? 1.0f : ramp;
        n->pv += p->vibhz * ((float)SY_CT / 44100.0f);
        n->pv -= (float)(int32_t)n->pv;
        c += sy_fsin(n->pv) * p->vibct * ramp;
    }
    if (!(n->t & 511u)) {
        n->dtgt += sy_frnd() * .35f;
        n->dtgt *= .97f;
    }
    n->drift += (n->dtgt * p->ana - n->drift) * .003994f;   /* (.0005 a sample) */
    c += n->drift;
    if (p->wob != 0.0f) {
        n->pw1 += .6f * ((float)SY_CT / 44100.0f);
        n->pw2 += 7.0f * ((float)SY_CT / 44100.0f);
        n->pw1 -= (float)(int32_t)n->pw1;
        n->pw2 -= (float)(int32_t)n->pw2;
        c += sy_fsin(n->pw1) * p->wob * 14.0f + sy_fsin(n->pw2) * p->wob * 3.0f;
    }
    fB = (float)m->inc * (1.0f / 4294967296.0f) * sy_fexp2(c * (1.0f / 1200.0f));   /* cycles a sample */
    fA = p->pmenv != 0.0f ? fB * sy_fexp2(p->pmenv * n->fe * (1.0f / 12.0f)) : fB;
    n->incb = fB * n->rb / os;
    n->incsub = fB * .5f / os;
    n->incbody = fB;
    for (u = 0; u < n->uni; u++)
        n->inc[u] = fA * n->ra[u] / os;
    lf = n->lcut + n->fo * n->fe + n->keyoct + cofs;     /* the cutoff, into the ladder's gain (log2 Hz, a table) */
    idx = (lf - (float)SY_G_LO) * 32.0f;
    if (idx < 0.0f)
        idx = 0.0f;
    i = (uint32_t)idx;
    fr = idx - (float)i;
    G = n->os == 2u ? SY_G2 : SY_G1;
    n->G = i >= SY_G_N - 1 ? (float)G[SY_G_N - 1] * (1.0f / 32768.0f)
                           : ((float)G[i] + (float)(G[i + 1] - G[i]) * fr) * (1.0f / 32768.0f);
    n->pwa = p->apw;
    n->pwb = p->bpw;
    if (p->pwmhz != 0.0f) {
        float md;
        n->ppw += p->pwmhz * ((float)SY_CT / 44100.0f);
        n->ppw -= (float)(int32_t)n->ppw;
        md = sy_fsin(n->ppw) * p->pwmd;
        n->pwa = p->apw + md < .05f ? .05f : p->apw + md > .95f ? .95f : p->apw + md;
        n->pwb = p->bpw - md < .05f ? .05f : p->bpw - md > .95f ? .95f : p->bpw - md;
    }
    n->gate = 1.0f;
    if (p->gated != 0.0f) {                              /* the tempo gate: 1 - d/2 + d/2 tanh(4 sin) */
        n->pg += (float)song.g[G_BPM] * (1.0f / 60.0f) / p->gate_beats * ((float)SY_CT / 44100.0f);
        n->pg -= (float)(int32_t)n->pg;
        n->gate = 1.0f - p->gated * .5f + p->gated * .5f * sy_ftanh(4.0f * sy_fsin(n->pg));
    }
}

static SK_HOT void sy_render(track_t *t, voice_t *v, int32_t *out, uint32_t nn, const vmod_t *m)
{
    sy_note_t *n = sy_note_of(t, v);
    const sy_patch_t *p;
    uint32_t i, j, u, os;
    float cofs, kk, atk, relk, sc, os_n, drv, subv;
    if (!n || n->dead)
        return;
    p = &n->P;
    /* ENV's CUTOFF RESO ATTACK RELEASE (P_E2..P_E5): 0 = the sound's own; read every block, so CUTOFF and RESO move
     * notes already sounding. CUTOFF +-4 octaves, RESO +-2 of the ladder's feedback, ATTACK and RELEASE times x1/16 .. x16 */
    os_n = (float)n->os;
    cofs = !t->p[P_E2] ? 0.0f : (float)t->p[P_E2] * (1.0f / 16.0f);
    kk = p->k;
    if (t->p[P_E3]) {
        kk += (float)t->p[P_E3] * (1.0f / 32.0f);
        kk = kk < 0.0f ? 0.0f : kk > 3.9f ? 3.9f : kk;
    }
    atk = !t->p[P_E4] ? p->atk : p->atk * sy_fexp2((float)-t->p[P_E4] * (1.0f / 16.0f));
    /* the output: 1 / (2 drive), the ladder's resonance made up (the prototype's comp = 1 + .55 k; Nov 30: it was
     * missing, the resonant sounds came out up to 8 dB quiet), the oversampling's sum */
    /* EDIT's DRIVE (P_E1: 0 = the sound's own; x1/8 .. x8, its level kept: 1 / (2 drive)) and SUB (P_ED_FX: +-1 on its own) */
    drv = !t->p[P_E1] ? p->drive : p->drive * sy_fexp2((float)t->p[P_E1] * (3.0f / 64.0f));
    subv = !t->p[P_ED_FX] ? p->sub : p->sub + (float)t->p[P_ED_FX] * (1.0f / 64.0f);
    subv = subv < 0.0f ? 0.0f : subv > 1.0f ? 1.0f : subv;
    /* (DRIVE's level: x drive^-0.7, not ^-1: the ladder's tanh holds a driven sound back by itself, and ^-1 lost 5 dB at
     * x8; measured on SUPERSAW PAD, tests/sy_test.c) */
    sc = (!t->p[P_E1] ? p->sc : p->sc * sy_fexp2((float)t->p[P_E1] * (-0.7f * 3.0f / 64.0f))) * (1.0f + kk * .55f) *
         (2.0f / (float)os_n);
    relk = !t->p[P_E5] ? p->relk : 1.0f - (1.0f - p->relk) * sy_fexp2((float)-t->p[P_E5] * (1.0f / 16.0f));
    for (i = 0; i < nn; i += SY_CT) {
        float a1;
        sy_tick(n, p, m, cofs);
        for (j = 0; j < SY_CT && i + j < nn; j++) {
            float oL = 0.0f, oR = 0.0f, L, R, a;
            int32_t s;
            if (!v->gate) {                              /* the envelopes: linear attack, exponential decay, release */
                n->ae *= relk;
                n->fe *= relk;
                if (n->ae < 1e-4f)
                    n->dead = 1;
            } else {
                if (!n->ast) {
                    n->ae += atk;
                    if (n->ae >= 1.0f) {
                        n->ae = 1.0f;
                        n->ast = 1;
                    }
                } else
                    n->ae += (p->sus - n->ae) * p->dk;
                if (!n->fst) {
                    n->fe += p->fatk;
                    if (n->fe >= 1.0f) {
                        n->fe = 1.0f;
                        n->fst = 1;
                    }
                } else
                    n->fe += (p->fsus - n->fe) * p->fdk;
            }
            for (os = 0; os < n->os; os++) {
                float bv, aL = 0.0f, aR = 0.0f, ctr, xL, xR, uu, w, frac = 0.0f;
                int wrapped = 0;
                uint32_t st;
                n->pb += n->incb;
                if (n->pb >= 1.0f) {
                    n->pb -= 1.0f;
                    wrapped = 1;
                    frac = n->pb / n->incb;
                }
                bv = sy_wave(p->bw, n->pb, n->incb, n->pwb);
                if (n->fast) {                           /* (saws, no Poly-Mod from B, no sync: the common case) */
                    for (u = 0; u < n->uni; u++) {
                        float pa = n->pa[u] + n->inc[u], o;
                        if (pa >= 1.0f)
                            pa -= 1.0f;
                        n->pa[u] = pa;
                        o = 2.0f * pa - 1.0f - sy_blep(pa, n->inc[u]);
                        aL += o * n->ga[u];
                        aR += o * n->gb[u];
                    }
                } else
                    for (u = 0; u < n->uni; u++) {
                        float dA = n->inc[u] * (1.0f + p->pmb * bv), o;
                        if (p->sync && wrapped)
                            n->pa[u] = frac * dA;
                        else {
                            n->pa[u] += dA;
                            n->pa[u] -= (float)(int32_t)n->pa[u];
                            if (n->pa[u] < 0.0f)
                                n->pa[u] += 1.0f;
                        }
                        o = sy_wave(p->aw, n->pa[u], dA < 0.0f ? -dA : dA, n->pwa);
                        aL += o * n->ga[u];
                        aR += o * n->gb[u];
                    }
                ctr = bv * p->blvl;
                if (subv != 0.0f) {
                    n->psub += n->incsub;
                    if (n->psub >= 1.0f)
                        n->psub -= 1.0f;
                    ctr += n->psub < .5f ? subv : -subv;
                }
                if (p->nz != 0.0f)
                    ctr += sy_frnd() * p->nz;
                xL = (aL + ctr) * drv;                    /* the Moog-style ladders, the feedback through tanh */
                xR = (aR + ctr) * drv;
                uu = sy_ftanh(xL - kk * n->yL);
                for (st = 0; st < 4u; st++) {
                    w = (uu - n->sL[st]) * n->G;
                    uu = w + n->sL[st];
                    n->sL[st] = uu + w;
                }
                n->yL = uu;
                oL += uu;
                uu = sy_ftanh(xR - kk * n->yR);
                for (st = 0; st < 4u; st++) {
                    w = (uu - n->sR[st]) * n->G;
                    uu = w + n->sR[st];
                    n->sR[st] = uu + w;
                }
                n->yR = uu;
                oR += uu;
            }
            a = n->ae * p->amp * n->vg * n->gate;
            L = oL * sc;
            R = oR * sc;
            if (p->body != 0.0f) {
                float b;
                n->pbody += n->incbody;
                if (n->pbody >= 1.0f)
                    n->pbody -= 1.0f;
                b = sy_fsin(n->pbody) * p->body;
                L += b;
                R += b;
            }
            s = (int32_t)((L + R) * .5f * a * 32768.0f);   /* (the part gets the mid for now; the side: to do) */
            s = s > 65535 ? 65535 : s < -65535 ? -65535 : s;
            out[i + j] += voice_amp(s, m, i + j);
            n->t++;
        }
        (void)a1;
    }
}

/* the engine's render (from flash): an analog-voice note to sy_render (in RAM), a general-voice one to gv_render (from
 * flash, as Felucca's engines run: the RAM for code is nearly full, Nov 30) */
static __attribute__((noinline)) void sy_render_any(track_t *t, voice_t *v, int32_t *out, uint32_t nn, const vmod_t *m)
{
    sy_note_t *n = sy_note_of(t, v);
    uint32_t k = (uint32_t)(t - trk), i = (uint32_t)(v - t->v);
    if (!n)
        return;
    if (k < NPART && i < SY_POLY && sy_pend[k][i] && sy_may_start()) {   /* a note waiting: it starts now */
        sy_pend[k][i] = 0;
        sy_note_now(t, v);
    }
    if (n->kind) {
        gv_note_t *g = (gv_note_t *)(void *)n;
        if (!g->dead)
            gv_render(t, v, g, out, nn, m);
        return;
    }
    SK_FAR(sy_render)(t, v, out, nn, m);
}

/* a note's level now, Q24 (audio.c's overload guard picks the quietest tail) */
static int32_t sy_level(track_t *t, voice_t *v)
{
    sy_note_t *n = sy_note_of(t, v);
    float a;
    if (!n)
        return 0;
    a = n->kind ? ((gv_note_t *)(void *)n)->ae : n->ae;
    a = a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a;
    return (int32_t)(a * 16777216.0f);
}

static int sy_done(track_t *t, voice_t *v)
{
    sy_note_t *n = sy_note_of(t, v);
    uint32_t k = (uint32_t)(t - trk), i = (uint32_t)(v - t->v);
    if (n && k < NPART && i < SY_POLY && sy_pend[k][i])   /* (a note waiting to start: not done) */
        return 0;
    return !n || (n->kind ? ((gv_note_t *)(void *)n)->dead : n->dead);
}

/* the sounds (the prototype's sends: ch / dl / rv x 127) */
/* SY_PRESETS: generated with the sounds (tools/gen_sy_tables.py: every analog-voice sound of the prototype's bank) */

static const char *const SY_VOICE_NAMES[8] = {"OWN", "1", "2", "3", "4", "5", "6", "7"};
static const engine_t ENG_SYNTH = {
    .name = "SYNTH",
    .page_title = {"EDIT", "-"},
    .edit = {
        {"SND", F_INT, 0, SY_NSOUND - 1, 0, 0, 0},
        {"DRIVE", F_BIPCT, -64, 63, 0, 0, 0},
        {"CUTOFF", F_BIPCT, -64, 63, 0, 0, 0},
        {"RESO", F_BIPCT, -64, 63, 0, 0, 0},
        {"ATTACK", F_BIPCT, -64, 63, 0, 0, 0},
        {"RELEASE", F_BIPCT, -64, 63, 0, 0, 0},
        {"VOICES", F_ENUM, 0, 7, 0, SY_VOICE_NAMES, 0},
        {"DETUNE", F_BIPCT, -64, 63, 0, 0, 0},
    },
    .presets = SY_PRESETS,
    .npresets = NELEM(SY_PRESETS),
    .note_on = sy_note_on,
    .render = sy_render_any,
    .knob = {P_E2, P_E3, P_E4, P_E5},   /* (ENV: CUTOFF RESO ATTACK RELEASE; the sound is PRESETS') */
    .ownenv = 1,
    .poly = 4,                           /* four voices a part, as the prototype (voice(): a fifth note lets the oldest go):
                                          * release tails under a new chord doubled the cost (the user, Dec 1) */
    .done = sy_done,
    .mem = sizeof(sy_slot_t) * SY_POLY,
};
/* SYNTH 2: the general voice's sounds (the same voice slots, knobs and EDIT as SYNTH) */
static const engine_t ENG_GV = {
    .name = "SYNTH 2",
    .page_title = {"EDIT", "-"},
    .edit = {
        {"SND", F_INT, 0, GV_N - 1, 0, 0, 0},
        {"DRIVE", F_BIPCT, -64, 63, 0, 0, 0},
        {"CUTOFF", F_BIPCT, -64, 63, 0, 0, 0},
        {"RESO", F_BIPCT, -64, 63, 0, 0, 0},
        {"ATTACK", F_BIPCT, -64, 63, 0, 0, 0},
        {"RELEASE", F_BIPCT, -64, 63, 0, 0, 0},
        {"VOICES", F_ENUM, 0, 7, 0, SY_VOICE_NAMES, 0},
        {"DETUNE", F_BIPCT, -64, 63, 0, 0, 0},
    },
    .presets = GV_PRESETS,
    .npresets = NELEM(GV_PRESETS),
    .note_on = sy_note_on,
    .render = sy_render_any,
    .knob = {P_E2, P_E3, P_E4, P_E5},   /* (ENV: CUTOFF RESO ATTACK RELEASE; the sound is PRESETS') */
    .ownenv = 1,
    .poly = 4,                           /* four voices a part, as the prototype (voice(): a fifth note lets the oldest go):
                                          * release tails under a new chord doubled the cost (the user, Dec 1) */
    .done = sy_done,
    .mem = sizeof(sy_slot_t) * SY_POLY,
};
