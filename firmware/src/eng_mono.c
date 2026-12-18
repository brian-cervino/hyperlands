/* SPDX-License-Identifier: GPL-3.0-only
 * FM-1 SK (Dec 7): MONO, the drone engines of MONODRONE (monoeater/FM-1_Monodrone, MPL-2.0: monodrone/md_engines.h,
 * their code as it is, in this firmware as MPL-2.0 section 3.3's Larger Work). MONODRONE plays four layers of held
 * chords into one effects chain; here a track is a layer: a chord held (SEL: HOLD) on one of eleven engines, the
 * track's DIST, CHORUS, DELAY and REVERB its chain. Not taken: SMEAR (grains of the layers' recording), the scenes,
 * the punches, the macros (ideas for PERFORM: fm1-sk/docs/FM-1 Next Session Notes.md 8).
 *
 * EDIT 1 (ENGINE): TYPE, K1, K2, K3 (each engine's three: md_engines.h names them). EDIT 2 (MOTION): DRIFT (each
 * voice's pitch and K1 wander, MONODRONE's), MOTION (how fast the engine's own slow wander moves: sweeps, sag,
 * fading), SUB (a sine an octave under each voice), DIRT (a soft drive in the voice). The swell is the host's ADSR
 * (a slow ATTACK and RELEASE, as MONODRONE's SWELL). Up to four voices: a chord.
 *
 * Per voice: md_voice_t and HOWL's loop in the part's engine memory (slot = the voice's place % 4), the pitch glided
 * from the last block's (f0 -> f1, as MONODRONE's), floats on the FPU (no 64-bit integer multiply). */

/* fm1-base's fastmath, the few the engines use (ours: md_engines.h's header says so) */
#define FM_PI 3.14159265f
static inline float fm_floorf(float x) { int32_t i = (int32_t)x; return (float)(i - (x < (float)i)); }
static inline float fm_fabsf(float x) { return x < 0.0f ? -x : x; }
static inline float fm_exp2f(float x) { return sy_fexp2(x); }
static inline float fm_sqrtf(float x)
{
    union { float f; uint32_t u; } c = {x > 0.0f ? x : 0.0f};
    float y;
    if (c.f <= 0.0f)
        return 0.0f;
    c.u = 0x1FBD1DF5u + (c.u >> 1);                    /* a first guess, then two Newton steps (~1e-6) */
    y = c.f;
    y = 0.5f * (y + x / y);
    return 0.5f * (y + x / y);
}
static inline float fm_tanf(float x)                   /* 0 .. ~1.3 (the filters' pi fc / SR up to 18 kHz) */
{
    float x2 = x * x;
    float s = x * (1.0f - x2 * (1.0f / 6.0f - x2 * (1.0f / 120.0f - x2 * (1.0f / 5040.0f - x2 * (1.0f / 362880.0f)))));
    float c = 1.0f - x2 * (0.5f - x2 * (1.0f / 24.0f - x2 * (1.0f / 720.0f - x2 * (1.0f / 40320.0f))));
    return s / c;
}

/* (MONODRONE's names, in a unity build with the host's: md_ before each, here, its file as it is) */
#define u7 md_u7
#define psin md_psin
#define wrap1 md_wrap1
#define sat md_sat
#define flush md_flush
#define clampf md_clampf
#define svf_t md_svf_t
#define svfc_t md_svfc_t
#define svf_coef md_svf_coef
#define svf_run md_svf_run
#define wander_t md_wander_t
#define wander md_wander
#define blep md_blep
#define saw md_saw
#define ek_t md_ek_t
#define rnd32 md_rnd32
#define rndf md_rndf
#define rndu md_rndu
#define NGRAIN md_NGRAIN
#define grain_t md_grain_t
#define ROT_RATIO md_ROT_RATIO
#define SPREAD md_SPREAD
#define PLATE md_PLATE
#define PLATE_G md_PLATE_G
#define VOWEL md_VOWEL
#define eng_hive md_eng_hive
#define eng_swarm md_eng_swarm
#define eng_rot md_eng_rot
#define eng_wind md_eng_wind
#define eng_howl md_eng_howl
#define eng_geiger md_eng_geiger
#define eng_hum md_eng_hum
#define eng_scrape md_eng_scrape
#define eng_choir md_eng_choir
#define eng_static md_eng_static
#define eng_chaos md_eng_chaos
#define SR md_SR
#define ISR md_ISR
#define FL md_FL
#include "monodrone/md_engines.h"

enum { MDT_HIVE, MDT_SWARM, MDT_ROT, MDT_WIND, MDT_HOWL, MDT_GEIGER, MDT_HUM, MDT_SCRAPE, MDT_CHOIR, MDT_STATIC, MDT_CHAOS, MDT_N };
static const char *const N_MD_TYPE[MDT_N] = {"HIVE", "SWARM", "ROT", "WIND", "HOWL", "GEIGER", "HUM", "SCRAPE", "CHOIR",
                                            "STATIC", "CHAOS"};
enum { MDP_TYPE, MDP_K1, MDP_K2, MDP_K3, MDP_DRIFT, MDP_MOTION, MDP_SUB, MDP_DIRT };
#define MD_NV 4u

typedef struct {
    md_voice_t v[MD_NV];
    int16_t howl[MD_NV][HOWL_N];
    float f[MD_NV];                                    /* each voice's last frequency (Hz): the glide's start */
    float sub[MD_NV];                                  /* the sub's phase */
    wander_t ew;                                       /* the engine's slow wander (MOTION) */
    float ewv;                                         /* .. this block's, -1..1 */
    uint32_t r, live;                                  /* the part's random; bit k: voice k started */
} mdmem_t;
ENG_MEM_FITS("MONO", sizeof(mdmem_t));
static mdmem_t *mdmem_of(const track_t *t) { return (mdmem_t *)ENG_MEM((uint32_t)(t - trk) % NPART); }

static void md_note_on(track_t *t, voice_t *v)
{
    mdmem_t *m = mdmem_of(t);
    uint32_t k = (uint32_t)(v - t->v) % MD_NV, j;
    md_voice_t *d = &m->v[k];
    uint32_t r = d->r ? d->r : 0x1234567u + k * 0x9E3779B9u + v->age * 2654435761u;
    if (!((m->live >> k) & 1u) || !v->active) {        /* a fresh voice (MONODRONE's voice_reset) */
        for (j = 0; j < 6; j++) d->ph[j] = rndu(&r);
        for (j = 0; j < 10; j++) d->z[j] = 0.0f;
        for (j = 0; j < 4; j++) d->f[j].ic1 = d->f[j].ic2 = 0.0f;
        for (j = 0; j < HOWL_N; j++) m->howl[k][j] = 0;
        d->burst = d->cnt = d->hw = 0;
        d->z[1] = 0.3f + 0.4f * rndu(&r);
        d->wd.v = d->wd.t = d->wd.ph = 0.0f;
        m->f[k] = 0.0f;
        m->live |= 1u << k;
    }
    d->r = r;
}

/* once a block: the engine's slow wander (MOTION: 0.01 .. 0.6 Hz) */
static void md_block(track_t *t)
{
    mdmem_t *m = mdmem_of(t);
    float rate = 0.01f * fm_exp2f((float)clamp(t->p[P_E0 + MDP_MOTION], 0, 127) * (5.9f / 127.0f));
    if (!m->r)
        m->r = 0x2545F491u ^ (uint32_t)(t - trk) * 0x9E3779B9u;
    m->ewv = wander(&m->ew, rate, (float)CTL * ISR, &m->r);
}

/* (from flash, as Felucca's engines: flattened into RAM the eleven engines are ~9 KB, past RAMTEXT) */
static __attribute__((noinline)) void md_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *mv)
{
    mdmem_t *m = mdmem_of(t);
    const int16_t *p = t->p;
    uint32_t k = (uint32_t)(v - t->v) % MD_NV, i, nv = 0, type = (uint32_t)clamp(p[P_E0 + MDP_TYPE], 0, MDT_N - 1);
    md_voice_t *d = &m->v[k];
    float buf[CTL], drift = u7((uint8_t)clamp(p[P_E0 + MDP_DRIFT], 0, 127)), sub = u7((uint8_t)clamp(p[P_E0 + MDP_SUB], 0, 127));
    float dirt = u7((uint8_t)clamp(p[P_E0 + MDP_DIRT], 0, 127)), f1, f0, wd, dg, sinc;
    ek_t ek;
    for (i = 0; i < NVOICE; i++)
        nv += t->v[i].active;
    n = n > CTL ? CTL : n;
    wd = wander(&d->wd, 0.07f + 0.25f * drift, (float)n * ISR, &d->r);   /* its own drift: pitch and K1 */
    f1 = (float)mv->inc * (44100.0f / 4294967296.0f) * fm_exp2f(wd * drift * (0.12f / 12.0f));
    f0 = m->f[k] > 0.0f ? m->f[k] : f1;
    m->f[k] = f1;
    ek.a = clampf(u7((uint8_t)clamp(p[P_E0 + MDP_K1], 0, 127)) + wd * drift * 0.15f, 0.0f, 1.0f);
    ek.b = u7((uint8_t)clamp(p[P_E0 + MDP_K2], 0, 127));
    ek.c = u7((uint8_t)clamp(p[P_E0 + MDP_K3], 0, 127));
    ek.ew = m->ewv;
    ek.nvf = 1.0f / (float)(nv ? nv : 1u);
    switch (type) {
    case MDT_HIVE: eng_hive(d, buf, n, f0, f1, &ek); break;
    case MDT_SWARM: eng_swarm(d, buf, n, f0, f1, &ek); break;
    case MDT_ROT: eng_rot(d, buf, n, f0, f1, &ek); break;
    case MDT_WIND: eng_wind(d, buf, n, f0, f1, &ek); break;
    case MDT_HOWL: {                                   /* (the loop's damping one-pole delays it (1 - damp) / damp samples at
                                                        * the pitch: the loop a little shorter, so it rings on the note, not
                                                        * 25 cents flat; MONODRONE's own sits flat the same way) */
        float damp = 0.08f + ek.b * ek.b * 0.9f, g = 0.6f * (1.0f - damp) / damp;   /* (0.6: measured, the loop's DC blocker leads a little) */
        float h0 = 44100.0f / (44100.0f / f0 - g), h1 = 44100.0f / (44100.0f / f1 - g);
        eng_howl(d, m->howl[k], buf, n, h0 > 0.0f ? h0 : f0, h1 > 0.0f ? h1 : f1, &ek);
        break;
    }
    case MDT_GEIGER: eng_geiger(d, buf, n, f0, f1, &ek); break;
    case MDT_HUM: eng_hum(d, buf, n, f0, f1, &ek); break;
    case MDT_SCRAPE: eng_scrape(d, buf, n, f0, f1, &ek); break;
    case MDT_CHOIR: eng_choir(d, buf, n, f0, f1, &ek); break;
    case MDT_STATIC: eng_static(d, buf, n, f0, f1, &ek); break;
    default: eng_chaos(d, buf, n, f0, f1, &ek); break;
    }
    FL(d->z[0]); FL(d->z[1]); FL(d->z[2]);
    for (i = 0; i < 4u; i++) { FL(d->f[i].ic1); FL(d->f[i].ic2); }
    dg = 1.0f + dirt * dirt * 6.0f;
    sinc = f1 * 0.5f * ISR;
    for (i = 0; i < n; i++) {
        float y = buf[i];
        if (sub > 0.0f) {                              /* SUB: a sine an octave under */
            m->sub[k] = wrap1(m->sub[k] + sinc);
            y += psin(m->sub[k]) * sub * 0.5f;
        }
        if (dirt > 0.0f)
            y = sat(y * dg) * (1.0f / (1.0f + dirt * 0.6f));
        out[i] += voice_amp((int32_t)(y * 22000.0f), mv, i);
    }
}


/* Off World's own (the Sound Brief's dark ambient, Coil, the "mood for other instruments"): {TYPE K1 K2 K3 DRIFT
 * MOTION SUB DIRT}, a slow swell (ATTACK ~1-2 s, RELEASE ~2-3 s), wide space. Tuned for the key (ROT on harmonic ratios) */
static const preset_t MD_PRESETS[] = {
    {"DRONE HIVE", {MDT_HIVE, 40, 45, 30, 45, 30, 55, 20}, {95, 90, 120, 108}, 0, 0, FX(10, 30, 25, 70), PAT(5)},
    {"SWARM WALL", {MDT_SWARM, 75, 40, 35, 40, 25, 60, 15}, {100, 90, 122, 108}, 0, 0, FX(0, 40, 20, 65), PAT(5)},
    {"ROT ORGAN", {MDT_ROT, 52, 40, 15, 35, 30, 40, 10}, {90, 90, 118, 104}, 0, 0, FX(0, 35, 25, 65), PAT(5)},
    {"NIGHT WIND", {MDT_WIND, 70, 55, 45, 30, 45, 0, 0}, {105, 95, 120, 110}, 0, 0, FX(0, 20, 30, 75), PAT(5)},
    {"HOWL", {MDT_HOWL, 70, 40, 35, 30, 40, 30, 25}, {100, 90, 120, 108}, 0, 0, FX(15, 0, 30, 65), PAT(5)},
    {"MAINS HUM", {MDT_HUM, 50, 25, 35, 25, 30, 50, 30}, {95, 90, 120, 104}, 0, 0, FX(20, 0, 15, 55), PAT(5)},
    {"BOWED IRON", {MDT_SCRAPE, 60, 45, 20, 30, 35, 35, 10}, {100, 95, 118, 110}, 0, 0, FX(0, 15, 30, 70), PAT(5)},
    {"DEAD CHOIR", {MDT_CHOIR, 35, 30, 45, 40, 30, 30, 5}, {100, 90, 122, 110}, 0, 0, FX(0, 30, 15, 72), PAT(5)},
    {"AH CHOIR", {MDT_CHOIR, 85, 20, 30, 35, 25, 20, 0}, {98, 90, 122, 108}, 0, 0, FX(0, 35, 15, 70), PAT(5)},
    {"SHORTWAVE", {MDT_STATIC, 50, 55, 60, 30, 50, 0, 15}, {90, 90, 120, 100}, 0, 0, FX(15, 0, 25, 50), PAT(5)},
    {"GEIGER", {MDT_GEIGER, 60, 45, 50, 0, 40, 0, 0}, {40, 90, 127, 90}, 0, 0, FX(0, 0, 35, 55), PAT(5)},
    {"CHAOS ENGINE", {MDT_CHAOS, 45, 35, 30, 30, 40, 40, 25}, {90, 90, 120, 100}, 0, 0, FX(20, 0, 25, 55), PAT(5)},
    /* (Dec 17, round 3: the user likes DEAD CHOIR / AH CHOIR and the drones; more on the engines that work) */
    {"OH CHOIR", {MDT_CHOIR, 42, 25, 40, 30, 25, 15, 0}, {90, 90, 122, 108}, 0, 0, FX(0, 45, 15, 75), PAT(5)},      /* Twin Shadow's airy "oh" */
    {"MONK CHANT", {MDT_CHOIR, 8, 10, 20, 25, 20, 60, 15}, {80, 90, 122, 105}, 0, 0, FX(0, 20, 10, 70), PAT(5)},    /* low, a Coil ritual */
    {"BREATH CHOIR", {MDT_CHOIR, 85, 90, 55, 40, 30, 0, 0}, {100, 90, 120, 110}, 0, 0, FX(0, 40, 20, 80), PAT(5)},  /* whispered */
    {"EH CHOIR", {MDT_CHOIR, 120, 30, 35, 30, 25, 10, 0}, {88, 90, 122, 106}, 0, 0, FX(0, 40, 15, 72), PAT(5)},     /* bright, for synthpop */
    {"DEEP HIVE", {MDT_HIVE, 20, 30, 20, 30, 20, 80, 10}, {100, 90, 120, 110}, 0, 0, FX(0, 20, 20, 70), PAT(5)},   /* a dark bed to play over */
    {"SLOW SWARM", {MDT_SWARM, 40, 25, 20, 35, 15, 50, 5}, {105, 90, 122, 110}, 0, 0, FX(0, 40, 25, 75), PAT(5)},
    {"RADIO STATIC", {MDT_STATIC, 70, 40, 75, 40, 60, 0, 40}, {80, 90, 120, 100}, 0, 0, FX(25, 0, 25, 45), PAT(5)},
    {"MACHINE RATTLE", {MDT_HUM, 70, 60, 70, 30, 50, 30, 70}, {60, 90, 120, 96}, 0, 0, FX(40, 0, 20, 40), PAT(5)},
    {"IRON SCRAPE", {MDT_SCRAPE, 80, 70, 60, 35, 45, 20, 60}, {70, 90, 118, 100}, 0, 0, FX(40, 0, 25, 50), PAT(5)},
};
#define MD_NPRESETS (sizeof MD_PRESETS / sizeof MD_PRESETS[0])

/* EDIT 1's K1..K3 as each engine names them (MONODRONE's: md_engines.h, each engine's comment); the user (Dec 7):
 * "I don't know what K1-K3 do" */
static const param_desc_t MD_KDESC[MDT_N][3] = {
    {{"DETUNE", F_PCT, 0, 127, 50, 0, 0}, {"CROSS", F_PCT, 0, 127, 50, 0, 0}, {"SHARP", F_PCT, 0, 127, 30, 0, 0}},     /* HIVE */
    {{"SPREAD", F_PCT, 0, 127, 50, 0, 0}, {"BRIGHT", F_PCT, 0, 127, 50, 0, 0}, {"GRIT", F_PCT, 0, 127, 30, 0, 0}},     /* SWARM */
    {{"RATIO", F_PCT, 0, 127, 50, 0, 0}, {"INDEX", F_PCT, 0, 127, 50, 0, 0}, {"FEEDBK", F_PCT, 0, 127, 30, 0, 0}},     /* ROT */
    {{"FOCUS", F_PCT, 0, 127, 50, 0, 0}, {"SWEEP", F_PCT, 0, 127, 50, 0, 0}, {"RUMBLE", F_PCT, 0, 127, 30, 0, 0}},     /* WIND */
    {{"FEEDBK", F_PCT, 0, 127, 50, 0, 0}, {"DAMP", F_PCT, 0, 127, 50, 0, 0}, {"EXCITE", F_PCT, 0, 127, 30, 0, 0}},     /* HOWL */
    {{"RATE", F_PCT, 0, 127, 50, 0, 0}, {"RING", F_PCT, 0, 127, 50, 0, 0}, {"FIRE", F_PCT, 0, 127, 30, 0, 0}},         /* GEIGER */
    {{"BUZZ", F_PCT, 0, 127, 50, 0, 0}, {"RATTLE", F_PCT, 0, 127, 50, 0, 0}, {"SAG", F_PCT, 0, 127, 30, 0, 0}},        /* HUM */
    {{"PRESS", F_PCT, 0, 127, 50, 0, 0}, {"METAL", F_PCT, 0, 127, 50, 0, 0}, {"GRIND", F_PCT, 0, 127, 30, 0, 0}},      /* SCRAPE */
    {{"VOWEL", F_PCT, 0, 127, 50, 0, 0}, {"BREATH", F_PCT, 0, 127, 50, 0, 0}, {"CROWD", F_PCT, 0, 127, 30, 0, 0}},     /* CHOIR */
    {{"TUNE", F_PCT, 0, 127, 50, 0, 0}, {"SIGNAL", F_PCT, 0, 127, 50, 0, 0}, {"FADE", F_PCT, 0, 127, 30, 0, 0}},       /* STATIC */
    {{"CHAOS", F_PCT, 0, 127, 50, 0, 0}, {"BREAK", F_PCT, 0, 127, 50, 0, 0}, {"GRIT", F_PCT, 0, 127, 30, 0, 0}},       /* CHAOS */
};
static const param_desc_t *md_desc(const track_t *t, uint32_t k)
{
    if (k < MDP_K1 || k > MDP_K3)
        return 0;
    return &MD_KDESC[(uint32_t)clamp(t->p[P_E0 + MDP_TYPE], 0, MDT_N - 1)][k - MDP_K1];
}

static const engine_t ENG_MONO = {
    .name = "MONO",
    .page_title = {"ENGINE", "MOTION"},
    .edit = {
        {"TYPE", F_ENUM, 0, MDT_N - 1, 0, N_MD_TYPE, 0},
        {"K1", F_PCT, 0, 127, 50, 0, 0},
        {"K2", F_PCT, 0, 127, 50, 0, 0},
        {"K3", F_PCT, 0, 127, 30, 0, 0},
        {"DRIFT", F_PCT, 0, 127, 40, 0, 0},
        {"MOTION", F_PCT, 0, 127, 30, 0, 0},
        {"SUB", F_PCT, 0, 127, 30, 0, 0},
        {"DIRT", F_PCT, 0, 127, 10, 0, 0},
    },
    .presets = MD_PRESETS,
    .npresets = MD_NPRESETS,
    .note_on = md_note_on,
    .render = md_render,
    .knob = {P_E0 + MDP_K1, P_E0 + MDP_K2, P_E0 + MDP_K3, P_E0 + MDP_DRIFT},
    .poly = MD_NV,
    .mem = sizeof(mdmem_t),
    .block = md_block,
    .desc = md_desc,
};

/* (the host's own sat, clampf, blep .. after this file) */
#undef u7
#undef psin
#undef wrap1
#undef sat
#undef flush
#undef clampf
#undef svf_t
#undef svfc_t
#undef svf_coef
#undef svf_run
#undef wander_t
#undef wander
#undef blep
#undef saw
#undef ek_t
#undef rnd32
#undef rndf
#undef rndu
#undef NGRAIN
#undef grain_t
#undef ROT_RATIO
#undef SPREAD
#undef PLATE
#undef PLATE_G
#undef VOWEL
#undef eng_hive
#undef eng_swarm
#undef eng_rot
#undef eng_wind
#undef eng_howl
#undef eng_geiger
#undef eng_hum
#undef eng_scrape
#undef eng_choir
#undef eng_static
#undef eng_chaos
#undef SR
#undef ISR
#undef FL
