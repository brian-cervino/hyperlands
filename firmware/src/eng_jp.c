/* FM-1 SK (Dec 3): SUPERSAW, the JP-8000 of M-vance / JT-80x0 (bk40-home/M-vance, GPL-3.0): its Super Saw (Szabo's
 * law: seven saws, the detune table, the centre / side gains, the pitch-tracking high-pass), its filter (the JP's
 * state-variable filter as the JT-8000 fitted it to the JE-8086: g per cutoff code, damping and trims per resonance,
 * -12 / -24, LP HP BP) and its envelopes (the JP stage law, a control block of 16 frames), from M-vance's fixed-point
 * code (mv_osc.c, mv_filter.c, mv_env.c) in floating point: the FPU, and no 64-bit multiplies (the chip's fault,
 * Phase 5). The tables are M-vance's own (tools/gen_jp_bank.py -> jp_bank.h).
 * Not taken: TRI MOD, FEEDBACK and NOISE on OSC1 (their patches play the Super Saw / SAW), JvSAW and JvTRI (OSC1's
 * SAW / TRI and OSC2 are polyBLEP saw, pulse and triangle), X-MOD, RING, sync, the LFOs (the host's), morph, the
 * effects (the track's).
 *
 * Parameters: EDIT 1 (OSC) WAVE (SSAW SQR SAW TRI), DETUNE (SSAW; SQR: the width), MIX (SSAW), BAL (OSC1 .. OSC2);
 * EDIT 2 (FILTER) CUT, RES, ENV (64 = none), TYPE (LP24 LP12 HP BP). The amp envelope is the JP's A-ENV on the ENV
 * page's ATK DEC SUS REL; the rest in the track parameters only the retired DIGITAL used: F-ENV P_FM1_ATK DEC SUS
 * REL, OSC2 WAVE P_FM2_ATK (SQR SAW TRI NOISE), its SEMI P_FM2_DEC (+-24), FINE P_FM2_REL (cents), KEY P_FM3_ATK
 * (-64..63), LEVEL P_FM3_DEC (stored 127 - level), OSC2 WIDTH P_FM3_REL. */
/* SPDX-License-Identifier: GPL-3.0-only */

#include STYLE_LIB_JP                  /* (the library's programs: tools/trim_banks.py from jp_bank.h) */

enum { JP_WAVE, JP_DET, JP_MIX, JP_BAL, JP_CUT, JP_RES, JP_ENV, JP_TYPE };
#define JP_FA P_FM1_ATK
#define JP_FD P_FM1_DEC
#define JP_FS P_FM1_SUS
#define JP_FR P_FM1_REL
#define JP_O2 P_FM2_ATK
#define JP_SEMI P_FM2_DEC
#define JP_FINE P_FM2_REL
#define JP_KEY P_FM3_ATK
#define JP_LVL P_FM3_DEC
#define JP_O2W P_FM3_REL
#define JP_SHIFT P_FM4_ATK        /* (Dec 6) OSC SHIFT, octaves -2..+2 (the patch's byte 73) */
#define JP_PGAIN P_FM4_DEC        /* .. PATCH GAIN 0 / +6 / +12 dB (byte 245) */
#define JP_BASS P_FM4_SUS         /* .. TONE BASS, TREBLE (bytes 59, 60), -64..63: shelves after the voices (jp_post) */
#define JP_TREB P_FM4_REL

static const char *const N_JP_WAVE[] = {"SSAW", "SQR", "SAW", "TRI"};
static const char *const N_JP_TYPE[] = {"LP24", "LP12", "HP", "BP"};

typedef struct {
    uint32_t ph[7], inc[7], p2;           /* the Super Saw's seven phases and steps; OSC2's phase */
    float gc, gs, hpa, hx, hy;            /* centre / side gains, the high-pass (mv_ssaw_t) */
    float s[4];                           /* the filter: two sections' states */
    float ae, fe, amp;                    /* A-ENV, F-ENV (0..1), the last block's amplitude */
    uint32_t rng, key_inc;
    uint8_t as, fs, gate, key_det, key_mix, key_ok;
} jpv_t;
typedef struct { jpv_t v[NVOICE]; float tl, th; } jpmem_t;   /* (and TONE's two one-poles) */
ENG_MEM_FITS("JP", sizeof(jpmem_t));
static jpv_t *jpv_of(const track_t *t, const voice_t *v)
{
    return &((jpmem_t *)ENG_MEM((uint32_t)(t - trk) % NPART))->v[(uint32_t)(v - t->v) % NVOICE];
}

/* Szabo's offsets at full detune (mv_osc.c SSAW_OFF_Q31), as fractions */
static const float JP_SSAW_OFF[7] = {-0.11002313f, -0.06288439f, -0.01952356f, 0.0f, 0.01991221f, 0.06216538f, 0.10745242f};

enum { JE_IDLE, JE_ATK, JE_DEC, JE_SUS, JE_REL };
static float jp_coef(int32_t b) { return (float)JP_ENV_COEF[clamp(b, 0, 127)] * (1.0f / 2147483648.0f); }
/* one control block (16 frames) of a JP envelope (mv_env_tick) */
static float jp_env_tick(float l, uint8_t *st, int32_t a, int32_t d, int32_t s, int32_t r)
{
    float sus = (float)clamp(s, 0, 127) * (1.0f / 127.0f), gap;
    switch (*st) {
    case JE_SUS: l = sus; break;
    case JE_ATK:
        l = 1.25f - (1.25f - l) * jp_coef(a);
        if (l >= 1.0f) { l = 1.0f; *st = JE_DEC; }
        break;
    case JE_DEC:
        gap = (l - sus) * jp_coef(d);
        if (gap < 1e-4f && gap > -1e-4f) { l = sus; *st = JE_SUS; }
        else l = sus + gap;
        break;
    case JE_REL:
        l *= jp_coef(r);
        if (l < 0.001f) { l = 0.0f; *st = JE_IDLE; }
        break;
    default: l = 0.0f; break;
    }
    return l;
}

static void jp_note_on(track_t *t, voice_t *v)
{
    jpv_t *j = jpv_of(t, v);
    uint32_t i, x;
    if (j->as == JE_IDLE || !v->active) {
        x = j->rng ? j->rng : 0xA5A5A5A5u ^ (v->age * 2654435761u);
        for (i = 0; i < 7u; i++) {                         /* every key: seven random phases (mv_ssaw_key) */
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            j->ph[i] = (x >> 8) << 8;
        }
        j->rng = x;
        j->p2 = x;
        j->hx = j->hy = 0.0f;
        j->s[0] = j->s[1] = j->s[2] = j->s[3] = 0.0f;
        j->ae = j->fe = j->amp = 0.0f;
    }
    j->as = j->fs = JE_ATK;
    j->gate = 1;
}

static int jp_done(track_t *t, voice_t *v)
{
    jpv_t *j = jpv_of(t, v);
    return j->as == JE_IDLE && !v->gate && j->amp < 1e-5f;
}

/* the Super Saw's steps and gains for a base step (mv_ssaw_set): only when one of them moved */
static void jp_ssaw_set(jpv_t *j, uint32_t inc, uint32_t det, uint32_t mix)
{
    float pos, depth, m, c, sd, w;
    uint32_t i;
    if (j->key_ok && j->key_inc == inc && j->key_det == det && j->key_mix == mix)
        return;
    j->key_inc = inc; j->key_det = (uint8_t)det; j->key_mix = (uint8_t)mix; j->key_ok = 1;
    pos = (float)det * (255.0f / 127.0f);
    i = (uint32_t)pos;
    depth = i >= 255u ? (float)JP_SSAW_DETUNE_Q24[255]
                      : (float)JP_SSAW_DETUNE_Q24[i] + ((float)JP_SSAW_DETUNE_Q24[i + 1] - (float)JP_SSAW_DETUNE_Q24[i]) * (pos - (float)i);
    depth *= 1.0f / 16777216.0f;
    for (i = 0; i < 7u; i++)
        j->inc[i] = (uint32_t)((float)inc * (1.0f + JP_SSAW_OFF[i] * depth));
    m = (float)mix * (1.0f / 127.0f);
    c = 0.99785f - 0.55366f * m;
    sd = -0.73764f * m * m + 1.2841f * m + 0.044372f;
    j->gc = c < 0.0f ? 0.0f : c > 1.0f ? 1.0f : c;
    j->gs = sd < 0.0f ? 0.0f : sd > 1.0f ? 1.0f : sd;
    w = (float)(inc < 97392u ? 97392u : inc) * (6.2831853f / 4294967296.0f);   /* the high-pass at the pitch */
    j->hpa = 1.0f / (1.0f + w);
}

/* g (tan pi fc / fs) for a cutoff code in Q8 (mv_flt_cutoff, linear between the quarter codes) */
static float jp_g(int32_t code, int lp)
{
    int32_t ceil = lp ? JP_FLT_CEIL_LP_Q8 : JP_FLT_CEIL_HB_Q8, k;
    float g, fr;
    uint32_t i;
    code = clamp(code, JP_FLT_FLOOR_Q8, ceil) - JP_FLT_G_CODE0_Q8;
    i = (uint32_t)code >> 6;
    if (i >= 581u)
        i = 581u;
    k = code - (int32_t)(i << 6);
    fr = (float)k * (1.0f / 64.0f);
    g = ((float)JP_FLT_G_Q26[i] + ((float)JP_FLT_G_Q26[i + 1] - (float)JP_FLT_G_Q26[i]) * fr) * (1.0f / 67108864.0f);
    if (!lp && g > (float)JP_FLT_G_CEIL_HB_Q26 * (1.0f / 67108864.0f))
        g = (float)JP_FLT_G_CEIL_HB_Q26 * (1.0f / 67108864.0f);
    return g;
}

/* 2^x for x <= 0 (the -24 modes' level compensation): whole octaves as halvings, the rest a cubic (0.1 % off) */
static float jp_exp2(float x)
{
    float r = 1.0f, f;
    while (x < -1.0f && r > 1e-6f) {
        r *= 0.5f;
        x += 1.0f;
    }
    f = x + 1.0f;                                      /* 2^x = 2^(f - 1), f in 0..1 */
    return r * 0.5f * (1.0f + f * (0.6960f + f * (0.2244f + f * 0.0794f)));
}

/* a polyBLEP residual (a jump of 2) at phase ph since the edge, step inc */
static inline float jp_blep(uint32_t ph, uint32_t inc, float inv)
{
    if (ph < inc) {
        float t = (float)ph * inv;
        return t + t - t * t - 1.0f;
    }
    if (ph > 0xFFFFFFFFu - inc) {                      /* (FM-106's form: fm106_poly_blep_f) */
        float om = 1.0f - (float)(0xFFFFFFFFu - ph) * inv;
        return om * om;
    }
    return 0.0f;
}
/* SAW / SQR / TRI (waves 0 1 2 of OSC2's order: SQR SAW TRI): the sample at ph, width pw (Q32) */
static inline float jp_osc(uint32_t w, uint32_t ph, uint32_t inc, float inv, uint32_t pw)
{
    float s;
    if (w == 1u)                                       /* SAW */
        return (float)(int32_t)(ph - 0x80000000u) * (1.0f / 2147483648.0f) - jp_blep(ph, inc, inv);
    if (w == 2u) {                                     /* TRI (naive: its corners are soft enough) */
        int32_t x = (int32_t)ph;
        x = x < 0 ? -x - 1 : x;
        return (float)(x - 0x40000000) * (1.0f / 1073741824.0f);
    }
    s = ph < pw ? 1.0f : -1.0f;                        /* SQR */
    s += jp_blep(ph, inc, inv) - jp_blep(ph - pw, inc, inv);
    return s;
}

static SK_HOT void jp_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    jpv_t *j = jpv_of(t, v);
    uint32_t i, w1 = (uint32_t)p[P_E0 + JP_WAVE] & 3u, w2 = (uint32_t)clamp(p[JP_O2], 0, 3);
    uint32_t type = (uint32_t)p[P_E0 + JP_TYPE] & 3u, cas = type == 0u, lp = type <= 1u;
    int32_t res = clamp(p[P_E0 + JP_RES], 0, 127), cutk = clamp(p[P_E0 + JP_CUT], 0, 127);
    int32_t bal = clamp(p[P_E0 + JP_BAL], 0, 127) - 64, code, kb = clamp(p[JP_KEY], -64, 63);
    float g1 = bal > 0 ? (float)(63 - bal) * (1.0f / 63.0f) : 1.0f, g2 = bal < 0 ? (float)(64 + bal) * (1.0f / 64.0f) : 1.0f;
    float a0 = j->amp, a1, da, g, R, d, ad, mid, outg, vel = 1.0f, inv1, inv2;
    int32_t sh16 = clamp(p[JP_SHIFT], -2, 2) * 192;      /* (OSC SHIFT: both oscillators) */
    uint32_t inc1 = sh16 ? pitch_inc(clamp(m->pitch16 + sh16, 0, 2047)) : m->inc, inc2, pw1, pw2;
    float s0 = j->s[0], s1 = j->s[1], s2 = j->s[2], s3 = j->s[3];
    if (!v->gate && j->gate) {
        j->gate = 0;
        if (j->as != JE_IDLE) j->as = JE_REL;
        if (j->fs != JE_IDLE) j->fs = JE_REL;
    }
    for (i = 0; i < n; i += 16u) {                     /* the JP's control blocks */
        j->ae = jp_env_tick(j->ae, &j->as, p[P_ATK], p[P_DEC], p[P_SUS], p[P_REL]);
        j->fe = jp_env_tick(j->fe, &j->fs, p[JP_FA], p[JP_FD], p[JP_FS], p[JP_FR]);
    }
    if (v->vel < 96u)
        vel = 0.25f + 0.75f * (float)v->vel * (1.0f / 96.0f);
    else if (v->vel > 100u)
        vel = 1.0f + 0.16f * (float)(v->vel - 100u) * (1.0f / 27.0f);
    a1 = j->ae * vel * (float)(127 - clamp(p[JP_LVL], 0, 127)) * (1.0f / 127.0f) * (float)(1 << clamp(p[JP_PGAIN], 0, 2));
    j->amp = a1;
    da = (a1 - a0) / (float)n;
    /* the cutoff code: knob + F-ENV (JP_FENV_Q8: +63 = 124 codes) + key follow + the host's LFO > FLT (as codes) */
    code = cutk * 256 + (int32_t)((float)JP_FENV_Q8[clamp(p[P_E0 + JP_ENV], 0, 127)] * j->fe)
         + m->cutoff                                   /* (a host cutoff step ~ a JP code: ~13 / 12 an octave) */
         + (int32_t)((float)kb * (float)(m->pitch16 - 60 * 16) * (1.0f / 16.0f) *
                     ((float)JP_FLT_CODE_PER_OCT_Q16 * (kb >= 0 ? 256.0f / 384.0f : 256.0f / 768.0f) * (1.0f / 65536.0f)));
    if (v->vel > 100u)
        code += (int32_t)(v->vel - 100u) * 64;         /* (an accent opens it a little) */
    g = jp_g(code, lp);
    R = (float)JP_FLT_R_Q31[res] * (1.0f / 2147483648.0f);
    d = 1.0f / (1.0f + 2.0f * R * g + g * g);
    ad = (2.0f * R + g) * d;
    if (cas) {
        mid = (float)JP_FLT_T24_Q30[res] * (1.0f / 1073741824.0f);
        outg = (cutk > 64 && JP_FLT_LC_Q16[res] < 0) ? jp_exp2((float)JP_FLT_LC_Q16[res] * (1.0f / 65536.0f) * (float)(cutk - 64)) : 1.0f;
    } else {
        mid = 1.0f;
        outg = (float)JP_FLT_T12_Q30[res] * (1.0f / 1073741824.0f);
    }
    if (sh16)                                          /* (before the Super Saw's steps: with OSC SHIFT its seven saws missed
                                                        * the fine part of TUNE, a bend, a vibrato) */
        inc1 += (uint32_t)((int32_t)(inc1 >> 12) * m->fine);
    jp_ssaw_set(j, inc1, (uint32_t)clamp(p[P_E0 + JP_DET], 0, 127), (uint32_t)clamp(p[P_E0 + JP_MIX], 0, 127));
    inc2 = pitch_inc(clamp(m->pitch16 + sh16 + clamp(p[JP_SEMI], -24, 24) * 16 + clamp(p[JP_FINE], -50, 50) * 16 / 100, 0, 2047));
    inc2 += (uint32_t)((int32_t)(inc2 >> 12) * m->fine);
    inv1 = inc1 > 1u ? 1.0f / (float)inc1 : 0.0f;
    inv2 = inc2 > 1u ? 1.0f / (float)inc2 : 0.0f;
    pw1 = 0x80000000u + (uint32_t)clamp(p[P_E0 + JP_DET] + (m->shape >> 8) - 64, 0, 120) * 15000000u;
    pw2 = 0x80000000u + (uint32_t)clamp(p[JP_O2W] + (m->shape >> 8) - 64, 0, 120) * 15000000u;
    {
        uint32_t q0 = j->ph[0], q1 = j->ph[1], q2 = j->ph[2], q3 = j->ph[3], q4 = j->ph[4], q5 = j->ph[5], q6 = j->ph[6];
        uint32_t ph2 = j->p2, rn = j->rng;
        float hx = j->hx, hy = j->hy, a = a0;
        for (i = 0; i < n; i++) {
            float x = 0.0f, hp, bp, lpo, y;
            if (g1 > 0.0f) {
                float o;
                if (w1 == 0u) {                        /* SUPER SAW (mv_ssaw_render) */
                    float c = (float)(int32_t)(q3 - 0x80000000u);
                    float sd = (float)(int32_t)(q0 - 0x80000000u) + (float)(int32_t)(q1 - 0x80000000u)
                             + (float)(int32_t)(q2 - 0x80000000u) + (float)(int32_t)(q4 - 0x80000000u)
                             + (float)(int32_t)(q5 - 0x80000000u) + (float)(int32_t)(q6 - 0x80000000u);
                    float sum = (c * j->gc + sd * j->gs) * (1.0f / 2147483648.0f);
                    q0 += j->inc[0]; q1 += j->inc[1]; q2 += j->inc[2]; q3 += j->inc[3];
                    q4 += j->inc[4]; q5 += j->inc[5]; q6 += j->inc[6];
                    hy = j->hpa * (hy + sum - hx);
                    hx = sum;
                    o = hy * 0.71f;
                } else {
                    o = jp_osc(w1 == 1u ? 0u : w1 == 2u ? 1u : 2u, q3, inc1, inv1, pw1);
                    q3 += inc1;
                }
                x += o * g1;
            }
            if (g2 > 0.0f) {
                float o;
                if (w2 == 3u) {                        /* NOISE */
                    rn ^= rn << 13; rn ^= rn >> 17; rn ^= rn << 5;
                    o = (float)(int32_t)rn * (1.0f / 2147483648.0f);
                } else {
                    o = jp_osc(w2, ph2, inc2, inv2, pw2);
                    ph2 += inc2;
                }
                x += o * g2;
            }
            /* the filter: one TPT state-variable section, two for -24 with the trim between (mv_filter.c) */
            hp = d * (x - s1) - ad * s0;
            bp = g * hp + s0;
            lpo = g * bp + s1;
            s0 = 2.0f * bp - s0;
            s1 = 2.0f * lpo - s1;
            y = type <= 1u ? lpo : type == 2u ? hp : bp;
            if (cas) {
                x = y * mid;
                hp = d * (x - s3) - ad * s2;
                bp = g * hp + s2;
                lpo = g * bp + s3;
                s2 = 2.0f * bp - s2;
                s3 = 2.0f * lpo - s3;
                y = lpo;
            }
            a += da;
            out[i] += voice_amp(soft_knee((int32_t)(y * outg * a * 8700.0f), 24000), m, i);
        }
        j->ph[0] = q0; j->ph[1] = q1; j->ph[2] = q2; j->ph[3] = q3; j->ph[4] = q4; j->ph[5] = q5; j->ph[6] = q6;
        j->p2 = ph2; j->rng = rn; j->hx = hx; j->hy = hy;
    }
    if (!(s0 == s0) || !(s2 == s2))                    /* (a NaN never sticks) */
        s0 = s1 = s2 = s3 = 0.0f;
    j->s[0] = s0; j->s[1] = s1; j->s[2] = s2; j->s[3] = s3;
}

/* TONE (the JP's, after the voices): a first-order low shelf at 200 Hz and a high shelf at 3 kHz, +-12 dB over the
 * byte's range (the JT's law has moving outer corners; this keeps the shape, at a fixed pair of corners) */
static OW_RF uint32_t jp_post(track_t *t, int32_t *out, uint32_t n)
{
    jpmem_t *mm = (jpmem_t *)ENG_MEM((uint32_t)(t - trk) % NPART);
    int32_t b = clamp(t->p[JP_BASS], -64, 63), tr = clamp(t->p[JP_TREB], -64, 63);
    float gb, gt, lo = mm->tl, hi = mm->th;
    uint32_t i;
    if (!b && !tr)
        return 0;
    {   /* (Dec 7) silent and settled: nothing to shape (the idle mix's cost) */
        uint32_t v;
        for (v = 0; v < NVOICE && !t->v[v].active; v++)
            ;
        if (v == NVOICE && lo < 1.0f && lo > -1.0f && hi < 1.0f && hi > -1.0f) {
            mm->tl = mm->th = 0.0f;
            return 0;
        }
    }
    {   /* the shelves' gains, 2^(dB / 6.02) (jp_exp2 takes x <= 0: a boost as 1 / its cut) */
        float xb = (float)b * (12.0f / 64.0f / 6.0206f), xt = (float)tr * (12.0f / 64.0f / 6.0206f);
        gb = xb > 0.0f ? 1.0f / jp_exp2(-xb) : jp_exp2(xb);
        gt = xt > 0.0f ? 1.0f / jp_exp2(-xt) : jp_exp2(xt);
    }
    for (i = 0; i < n; i++) {
        float x = (float)out[i];
        lo += (x - lo) * 0.0281f;                      /* 200 Hz one-pole */
        hi += (x - hi) * 0.3477f;                      /* 3 kHz one-pole: x - hi is the high part */
        out[i] = (int32_t)(x + (gb - 1.0f) * lo + (gt - 1.0f) * (x - hi));
    }
    mm->tl = lo == lo ? lo : 0.0f;
    mm->th = hi == hi ? hi : 0.0f;
    return 0;
}

static OW_RF void jp_render_far(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    SK_FAR(jp_render)(t, v, out, n, m);
}

/* a JP program's rest into p */
static void jp_preset(int16_t *p, uint32_t pi)
{
    const jp_ext_t *x = &JP_EXT[pi < JP_NLIB ? pi : 0u];
    p[JP_FA] = x->fa;
    p[JP_FD] = x->fd;
    p[JP_FS] = x->fs;
    p[JP_FR] = x->fr;
    p[JP_O2] = x->o2;
    p[JP_SEMI] = x->semi;
    p[JP_FINE] = x->fine;
    p[JP_KEY] = x->key;
    p[JP_LVL] = x->lvl;
    p[JP_O2W] = x->o2c1;
    p[JP_SHIFT] = x->shift;
    p[JP_PGAIN] = x->gain;
    p[JP_BASS] = x->bass;
    p[JP_TREB] = x->treble;
    p[P_SPRD] = pi < JP_NLIB ? JP_LIBSPRD[pi] : 64;    /* (its chords across the stereo field: the JP's width; the library's) */
    p[P_SGAIN] = pi < JP_NLIB ? JP_LIBGAIN[pi] : 0;   /* (FM-1 SK: its level in the library's balance) */
    p[P_ED_FLT] = 0;
}

static const engine_t ENG_JP = {
    .name = "SUPERSAW",
    .page_title = {"OSC", "FILTER"},
    .edit = {
        {"WAVE", F_ENUM, 0, 3, 0, N_JP_WAVE, 0},
        {"DETUNE", F_PCT, 0, 127, 64, 0, 0},
        {"MIX", F_PCT, 0, 127, 100, 0, 0},
        {"BAL", F_INT, 0, 127, 0, 0, 0},
        {"CUT", F_PCT, 0, 127, 90, 0, 0},
        {"RES", F_PCT, 0, 127, 0, 0, 0},
        {"ENV", F_INT, 0, 127, 64, 0, 0},
        {"TYPE", F_ENUM, 0, 3, 0, N_JP_TYPE, 0},
    },
    .presets = JP_PRESETS,
    .npresets = JP_NLIB,
    .note_on = jp_note_on,
    .render = jp_render_far,
    .knob = {P_E0 + JP_CUT, P_E0 + JP_RES, P_E0 + JP_DET, P_E0 + JP_MIX},
    .poly = 8,
    .ownenv = 1,
    .done = jp_done,
    .mem = sizeof(jpmem_t),
    .post = jp_post,
};
