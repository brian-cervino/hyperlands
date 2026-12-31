/* SPDX-License-Identifier: GPL-3.0-only
 * FM-1 SK (Dec 7): OBERVAVE, the Oberheim-style voice of OberVave (zvenson/obervave, GPL-3.0, commit 9310ae5): its
 * voice card as a Felucca engine, the way JUNO came in. Taken: obv_dsp.h's oscillators (saw, pulse and both, with
 * polyBLEP corrections as discontinuity events, hard sync and OSC 2 -> OSC 1 cross-mod: copied, renamed), the mixer
 * and its DRIVE input stage, the 12 dB state-variable filter (LP, HP, BP, NOTCH, the SEM's LP-notch-HP MORPH) and the
 * 24 dB ladder with the tanh in its loop, the soft knee after it, the filter envelope (analog RC curves) and VINTAGE
 * (each voice card's own tuning, cutoff and envelope offsets, and a slow random walk) from obv_engine.h.
 * Changed for this chip: the filters, the saturation and the envelope run in floating point (the FPU: OberVave's 64-bit
 * multiplies beside 16-bit loads trip the chip's fault, felucca-bsp docs/CPU.md; the laws are the same: tanh by a
 * rational fit for its table). Not taken: OberVave's voice allocation, arpeggiator, sequencer, effects, its LFO and
 * amplitude envelope (the host's: tools/gen_obv_lib.py moves a program's into the host's parameters).
 *
 * A program (E7, OBV_PATCH in obv_lib.h) is the patch; EDIT 1 (FILTER) CUT RES ENV TYPE, EDIT 2 (TONE) SEMI (OSC 2)
 * DETUNE (OSC 2's fine) DRIVE PROG play over it. The filter envelope's A D S R: P_FM1_ATK .. P_FM1_REL (the track
 * parameters only the retired DIGITAL used, as P600 / SUPERSAW), OberVave's law (0.5 ms .. 10 s). The host's LFO: PIT
 * (both oscillators), FLT, SHP (the pulse widths, as the program's PWM> says). */

enum { OB_CUT, OB_RES, OB_ENV, OB_TYPE, OB_SEMI, OB_DET, OB_DRV, OB_PROG };
enum {                                   /* the patch's bytes: OberVave's PDEF order (obv_params.h) */
    OBP_O1_WAVE, OBP_O1_PW, OBP_O1_LVL, OBP_NOISE, OBP_O2_WAVE, OBP_O2_PW, OBP_O2_LVL, OBP_O2_SEMI, OBP_SYNC, OBP_XMOD,
    OBP_ENV_O2, OBP_O2_FINE, OBP_CUTOFF, OBP_RESO, OBP_FENV_AMT, OBP_KEYTRK, OBP_FTYPE, OBP_DRIVE, OBP_VEL_FLT,
    OBP_VEL_AMP, OBP_FA, OBP_FD, OBP_FS, OBP_FR, OBP_AA, OBP_AD, OBP_AS, OBP_AR, OBP_LFO_SHAPE, OBP_LFO_RATE,
    OBP_LFO_DELAY, OBP_LFO_PHASE, OBP_LFO_PITCH, OBP_LFO_PWM, OBP_LFO_FLT, OBP_LFO_AMP, OBP_LFO_PITCH_TO,
    OBP_LFO_PWM_TO, OBP_MODE, OBP_UNI_N, OBP_UNI_DET, OBP_GLIDE, OBP_VINTAGE, OBP_SPREAD, OBP_BEND, OBP_VOLUME,
    OBP_MOD_DEPTH, OBP_ARP_MODE, OBP_ARP_DIV, OBP_ARP_OCT, OBP_ARP_GATE, OBP_FMORPH
};
enum { OBF_LP12, OBF_HP12, OBF_BP12, OBF_NOTCH, OBF_LP24, OBF_SEM };
enum { OBT_O1, OBT_O2, OBT_BOTH };
#define OB_FA P_FM1_ATK
#define OB_FD P_FM1_DEC
#define OB_FS P_FM1_SUS
#define OB_FR P_FM1_REL
#define OB_POLY 4
#define OB_ISR (1.0f / (float)FS)

#include STYLE_LIB_OBV                     /* OBV_PRESETS, OBV_PATCH, OBV_X: tools/gen_obv_lib.py */

static const char *const N_OB_TYPE[] = {"LP12", "HP12", "BP12", "NOTCH", "LP24", "SEM"};

/* ---- obv_dsp.h's oscillators (OberVave's, as they are: integer, no 64-bit arithmetic) */
#define OSC_SAW 1u
#define OSC_PLS 2u
typedef struct { uint32_t ph; int32_t prev; } ob_osc_t;

static inline __attribute__((always_inline)) int32_t ob_osc_naive(uint32_t ph, uint32_t pw, uint32_t wave)   /* -98304 .. 98303 */
{
    int32_t v = 0;
    if (wave & OSC_SAW)
        v = (int32_t)(ph >> 16) - 32768;
    if (wave & OSC_PLS)                         /* saw(ph) - saw(ph + pw): a pulse with mean 0 */
        v += (int32_t)(ph >> 16) - (int32_t)((ph + pw) >> 16);
    return v;
}

/* the event: a jump of H (any size up to +-200000) at t (0..32767) before the current sample */
static inline __attribute__((always_inline)) void ob_osc_event(int32_t *prev, int32_t *cur, int32_t h, int32_t t)
{
    int32_t u = 32767 - t, h16 = h >> 4;
    *prev += (h16 * ((t * t) >> 15)) >> 12;     /* H/2 * t^2: h16 = H/16, t^2 in Q15, so >> 12 */
    *cur -= (h16 * ((u * u) >> 15)) >> 12;
}

/* one sample: advance by inc (d = inc >> 15, hw = the height of a wrap of ph), return the delayed output; o->prev then
 * holds this sample's naive value (the X-MOD source). reset_t >= 0: a hard-sync reset reset_t before this sample */
static inline __attribute__((always_inline)) int32_t ob_osc_step(ob_osc_t *o, uint32_t inc, uint32_t d, uint32_t pw,
                                                                 uint32_t wave, int32_t hw, int32_t reset_t)
{
    uint32_t old = o->ph, ph = old + inc;
    int32_t cur, out = o->prev;
    if (reset_t < 0 || !d) {
        cur = ob_osc_naive(ph, pw, wave);
        if (ph < inc && d)                      /* wrapped: the saw(s) drop */
            ob_osc_event(&out, &cur, hw, (int32_t)(ph / d));
        if ((wave & OSC_PLS) && ph + pw < inc && d)   /* the subtracted saw wraps: the pulse rises */
            ob_osc_event(&out, &cur, 65536, (int32_t)((ph + pw) / d));
    } else {
        uint32_t at = ph - d * (uint32_t)reset_t;   /* the phase at the reset instant */
        int32_t t;
        ph = d * (uint32_t)reset_t;             /* reset, then reset_t on */
        cur = ob_osc_naive(ph, pw, wave);
        if (at < old) {                         /* ph wrapped on the way to the reset */
            t = (int32_t)(at / d) + reset_t;
            ob_osc_event(&out, &cur, hw, t > 32767 ? 32767 : t);
        }
        if ((wave & OSC_PLS) && at + pw < old + pw) {   /* ph + pw wrapped on the way to the reset */
            t = (int32_t)((at + pw) / d) + reset_t;
            ob_osc_event(&out, &cur, 65536, t > 32767 ? 32767 : t);
        }
        ob_osc_event(&out, &cur, ob_osc_naive(0, pw, wave) - ob_osc_naive(at, pw, wave), reset_t);
    }
    o->ph = ph;
    o->prev = cur;
    return out;
}

/* ---- the saturation stages in floating point (1.0 = OberVave's 32768): tanh(x) by a rational fit (within 2 %, exact
 * at 0 and in the limit) for its TANH_Q15 table */
static inline __attribute__((always_inline)) float ob_tanh(float x)
{
    float x2;
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
static inline __attribute__((always_inline)) float ob_sat_in(float x) { return 3.0f * ob_tanh(x * 0.33203f); }   /* the filter's input stage */
static inline __attribute__((always_inline)) float ob_sat_knee(float x)   /* linear to +-1, tanh above, +-2 at most */
{
    if (x > 1.0f) return 1.0f + ob_tanh(x - 1.0f);
    if (x < -1.0f) return -1.0f - ob_tanh(-x - 1.0f);
    return x;
}

static inline float ob_tanf(float x)            /* tan, 0 .. 1.42 (the cutoff capped at 0.45 FS) */
{
    float x2 = x * x;
    float s = x * (1.0f - x2 * (1.0f / 6.0f - x2 * (1.0f / 120.0f - x2 * (1.0f / 5040.0f - x2 * (1.0f / 362880.0f)))));
    float c = 1.0f - x2 * (0.5f - x2 * (1.0f / 24.0f - x2 * (1.0f / 720.0f - x2 * (1.0f / 40320.0f))));
    return s / c;
}

/* ---- the voice */
enum { OBE_IDLE, OBE_ATT, OBE_DEC, OBE_SUS, OBE_REL };
typedef struct {
    ob_osc_t o1, o2;
    uint32_t noise;
    float ic1, ic2;                             /* the state-variable filter (A. Simper's) */
    float l[4];                                 /* the ladder's four one-poles */
    float fe;                                   /* the filter envelope, 1.0 full */
    int32_t drift;                              /* VINTAGE's random walk */
    uint8_t fst, gate;
} obv_v_t;
typedef struct {
    obv_v_t v[NVOICE];
    float cut, res;                             /* CUT and RES slewed (OberVave's ~23 ms) */
    float ka, kd, kr, sus;                      /* this block's filter envelope coefficients */
    uint8_t ok;
    int32_t ekey;                               /* (Dec 10) the ATTACK DECAY RELEASE ka kd kr were made for, + 1 (0: none):
                                                 * six exp2 a block and part, silent or not, only when they change */
} obmem_t;
ENG_MEM_FITS("OBERVAVE", sizeof(obmem_t));
static obmem_t *obmem_of(const track_t *t) { return (obmem_t *)ENG_MEM((uint32_t)(t - trk) % NPART); }
static const uint8_t *ob_patch(const track_t *t) { return OBV_PATCH[clamp(t->p[P_E0 + OB_PROG], 0, (int32_t)OBV_NLIB - 1)]; }

/* VINTAGE: each voice card's own small offsets (OberVave's eight), scaled by the knob */
static const int16_t OB_VTUNE8[8] = {-20, 12, 7, -15, 18, -9, 3, -17};          /* +-8 cents */
static const int16_t OB_VCUT8[8] = {-300, 250, 120, -380, 60, 330, -180, 220};  /* +-1.5 semitones */
static const int8_t OB_VENV[8] = {10, -6, 14, -12, 3, -16, 8, -4};              /* /128: +-12 % on the times */

static void ob_note_on(track_t *t, voice_t *v)
{
    uint32_t k = (uint32_t)(v - t->v) % NVOICE;
    obv_v_t *o = &obmem_of(t)->v[k];
    if (!v->active || o->fst == OBE_IDLE) {     /* a fresh voice: its filters, envelope and walk from zero */
        o->ic1 = o->ic2 = 0.0f;
        o->l[0] = o->l[1] = o->l[2] = o->l[3] = 0.0f;
        o->fe = 0.0f;
        o->drift = 0;
        o->o1.prev = o->o2.prev = 0;
        o->o1.ph = v->age * 0x9E3779B9u;        /* (free-running cards: a different phase each note) */
        o->o2.ph = v->age * 0x7F4A7C15u + k * 0x2545F491u;
        if (!o->noise)
            o->noise = 0x9E3779B9u ^ (k * 0x85EBCA6Bu) ^ ((uint32_t)(t - trk) << 24);
    }
    o->fst = OBE_ATT;                           /* (a retrigger starts the attack from where the envelope is) */
    o->gate = 1;
}

/* once a block and part: the knobs' slews, the filter envelope's coefficients (OberVave's RC laws at this block) */
static OW_RF void ob_block(track_t *t)
{
    obmem_t *m = obmem_of(t);
    const int16_t *p = t->p;
    float c = (float)clamp(p[P_E0 + OB_CUT], 0, 127), r = (float)clamp(p[P_E0 + OB_RES], 0, 127);
    uint32_t i;
    for (i = 0; i < NVOICE && !t->v[i].active; i++)
        ;
    if (!m->ok || i == NVOICE) {                /* silent: snap to the knobs */
        m->cut = c;
        m->res = r;
        m->ok = 1;
    } else {
        m->cut += (c - m->cut) * (1.0f / 32.0f); /* (OberVave: 1/64 per 16 frames) */
        m->res += (r - m->res) * (1.0f / 32.0f);
    }
    {   /* attack: aims at 1.3, stops at 1.0 (t = 1.466 tau); decay, release: 95 % of the way in t (3 tau); 0.5 ms .. 10 s.
         * k = 1 - e^(-CTL / (tau FS)) = 1 - 2^(-CTL / (tau FS ln 2)) */
        static const float LN = 1.0f / 0.693147f;
        int32_t key = (clamp(p[OB_FA], 0, 127) | clamp(p[OB_FD], 0, 127) << 7 | clamp(p[OB_FR], 0, 127) << 14) + 1;
        if (m->ekey != key) {
            float ta = 0.0005f * sy_fexp2((float)clamp(p[OB_FA], 0, 127) * (14.2877f / 127.0f)) / 1.466f;   /* (log2 20000) */
            float td = 0.0005f * sy_fexp2((float)clamp(p[OB_FD], 0, 127) * (14.2877f / 127.0f)) / 3.0f;
            float tr = 0.0005f * sy_fexp2((float)clamp(p[OB_FR], 0, 127) * (14.2877f / 127.0f)) / 3.0f;
            m->ka = 1.0f - sy_fexp2(-(float)CTL * OB_ISR / ta * LN);
            m->kd = 1.0f - sy_fexp2(-(float)CTL * OB_ISR / td * LN);
            m->kr = 1.0f - sy_fexp2(-(float)CTL * OB_ISR / tr * LN);
            m->ekey = key;
        }
        m->sus = (float)clamp(p[OB_FS], 0, 127) * (1.0f / 127.0f);
    }
}

static inline void ob_env(obv_v_t *o, const obmem_t *m, float vt)   /* the filter envelope, a block (OberVave's env_tick) */
{
    float k;
    if (o->gate && o->fst >= OBE_REL) o->fst = OBE_ATT;
    if (!o->gate && o->fst && o->fst < OBE_REL) o->fst = OBE_REL;
    switch (o->fst) {
    case OBE_ATT:
        k = m->ka * vt;
        o->fe += (1.375f - o->fe) * (k > 1.0f ? 1.0f : k);
        if (o->fe >= 1.0f) { o->fe = 1.0f; o->fst = OBE_DEC; }
        break;
    case OBE_DEC:
        k = m->kd * vt;
        o->fe += (m->sus - o->fe) * (k > 1.0f ? 1.0f : k) - 1.9e-6f;
        if (o->fe <= m->sus + 4e-6f) { o->fe = m->sus; o->fst = OBE_SUS; }
        break;
    case OBE_SUS:
        o->fe = m->sus;                         /* the knob moves it */
        break;
    case OBE_REL:
        k = m->kr * vt;
        o->fe += -o->fe * (k > 1.0f ? 1.0f : k) - 3.8e-6f;
        if (o->fe < 1.2e-4f) { o->fe = 0.0f; o->fst = OBE_IDLE; }
        break;
    default:
        o->fe = 0.0f;
    }
}

static inline uint32_t ob_inc(float f)          /* a phase step from a float, below Nyquist */
{
    return f < 0.0f ? 0u : f > 2.1e9f ? 2100000000u : (uint32_t)(int32_t)f;
}

static inline uint32_t ob_pw(uint32_t base, int32_t mod)   /* OberVave's pw_mod, in 32 bits */
{
    int32_t lo = 1 << 26;
    uint32_t hi = 0xFFFFFFFFu - (1u << 26);
    if (mod < 0) {
        uint32_t d = (uint32_t)(-mod);
        return base < d || base - d < (uint32_t)lo ? (uint32_t)lo : base - d;
    }
    return base > hi - (uint32_t)mod ? hi : base + (uint32_t)mod;
}

static SK_HOT void ob_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    obmem_t *mm = obmem_of(t);
    const int16_t *p = t->p;
    const uint8_t *g = ob_patch(t);
    uint32_t card = (uint32_t)(v - t->v) % NVOICE, i;
    obv_v_t *o = &mm->v[card];
    uint32_t w1 = g[OBP_O1_WAVE] & 3u, w2 = g[OBP_O2_WAVE] & 3u, ft = (uint32_t)clamp(p[P_E0 + OB_TYPE], 0, 5);
    uint32_t sy = g[OBP_SYNC], xq, inc1, inc2, d1, d2, pw1, pw2;
    int32_t vint = g[OBP_VINTAGE], dd, l1, l2, ln, hw1, hw2;
    float semis, cut, fc, gg, drv, vt, vol, morph = (float)g[OBP_FMORPH] * (1.0f / 128.0f);
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, ks = 0.0f, G = 0.0f, G2 = 0.0f, G3 = 0.0f, G4 = 0.0f, kl = 0.0f, inv = 0.0f, gin = 0.0f;
    o->gate = v->gate != 0;
    /* VINTAGE: the walk (twice OberVave's 16-frame step: a 32-frame block) and the card's envelope offset */
    for (i = 0; i < 2u; i++) {
        uint32_t s = o->noise;
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        o->noise = s;
        o->drift += (int32_t)(s & 31u) - 16;
        o->drift -= o->drift >> 11;
    }
    vt = 1.0f + (float)((vint * OB_VENV[card & 7u]) >> 7) * (1.0f / 128.0f);
    ob_env(o, mm, vt);
    /* pitch: the host's (glide, bend, LFO > PIT, unison) times the card's offset and the walk; OSC 2: SEMI, DETUNE and
     * ENV > O2 on top (OberVave: Q8 semitones) */
    semis = (float)((OB_VTUNE8[card & 7u] * vint) >> 7) * (1.0f / 256.0f) + (float)(o->drift * vint) * (1.0f / 262144.0f);
    inc1 = ob_inc((float)m->inc * sy_fexp2(semis * (1.0f / 12.0f)));
    semis = (float)clamp(p[P_E0 + OB_SEMI], -24, 24) + (float)clamp(p[P_E0 + OB_DET], -64, 63) * (1.0f / 128.0f)
          + o->fe * (float)((int32_t)g[OBP_ENV_O2] - 64) * (97.0f / 256.0f);
    inc2 = ob_inc((float)inc1 * sy_fexp2(semis * (1.0f / 12.0f)));
    d1 = inc1 >> 15;
    d2 = inc2 >> 15;
    /* the pulse widths: the patch's, the host's SHP (+-1/4 of a cycle at full) where PWM> sends it */
    dd = (m->shape - (64 << 8)) * 65536;
    pw1 = ob_pw(((uint32_t)g[OBP_O1_PW] << 25) + (1u << 24), g[OBP_LFO_PWM_TO] != OBT_O2 ? dd : 0);
    pw2 = ob_pw(((uint32_t)g[OBP_O2_PW] << 25) + (1u << 24), g[OBP_LFO_PWM_TO] != OBT_O1 ? dd : 0);
    /* the cutoff in semitones (MIDI numbers): CUT + 8, the envelope (ENV: +-63 -> +-96 semitones), the key (the
     * played pitch), velocity, the host's LFO > FLT and matrix (its cutoff units: 0.856 semitones), VINTAGE */
    cut = mm->cut + 8.0f + o->fe * (float)clamp(p[P_E0 + OB_ENV], -64, 63) * (390.0f / 256.0f)
        + ((float)m->pitch16 * (1.0f / 16.0f) - 60.0f) * (float)g[OBP_KEYTRK] * (1.0f / 128.0f)
        + ((float)v->vel - 64.0f) * (float)g[OBP_VEL_FLT] * (1.0f / 512.0f)
        + (float)m->cutoff * (0.856f / 256.0f)
        + (float)((OB_VCUT8[card & 7u] * vint) >> 7) * (1.0f / 256.0f) + (float)(o->drift * vint) * (1.0f / 32768.0f);
    if (cut > 135.0f) cut = 135.0f;
    if (cut < 0.0f) cut = 0.0f;
    fc = 440.0f * sy_fexp2((cut - 69.0f) * (1.0f / 12.0f));
    if (fc > 0.45f * (float)FS) fc = 0.45f * (float)FS;
    gg = ob_tanf(3.14159265f * fc * OB_ISR);
    if (ft == OBF_LP24) {                       /* the ladder: G = g / (1 + g), the loop's gain k (RES: 0 .. 4.1), the
                                                 * zero-delay solution's 1 / (1 + k G^4), the input raised with k */
        G = gg / (1.0f + gg);
        G2 = G * G; G3 = G2 * G; G4 = G3 * G;
        kl = mm->res * (4.1016f / 127.0f);
        inv = 1.0f / (1.0f + kl * G4);
        gin = 1.0f + kl * 0.5f;
    } else {                                    /* the SVF: damping 2 .. -0.05 (RES full: it sings) */
        ks = 2.0f - mm->res * (2.0508f / 127.0f);
        a1 = 1.0f / (1.0f + gg * (gg + ks));
        a2 = gg * a1;
        a3 = gg * a2;
    }
    { int32_t d = g[OBP_O1_LVL]; l1 = (d * d) >> 7; }
    { int32_t d = g[OBP_O2_LVL]; l2 = (d * d) >> 7; }
    { int32_t d = g[OBP_NOISE]; ln = (d * d) >> 7; }
    { int32_t d = clamp(p[P_E0 + OB_DRV], 0, 127); drv = (1.0f + (float)(d * d) * (15.0f / 16129.0f)) * (1.0f / 32768.0f / 128.0f); }
    { int32_t d = g[OBP_XMOD]; xq = (uint32_t)((d * d) >> 7); }
    { float d = (float)g[OBP_VOLUME] * (1.0f / 128.0f); vol = d * d * (32768.0f * 0.5f * 2.5f); }   /* (VOLUME; the
                                                 * level JUNO's sounds sit at: the library balances the rest) */
    hw1 = (w1 & OSC_SAW ? -65536 : 0) + (w1 & OSC_PLS ? -65536 : 0);
    hw2 = (w2 & OSC_SAW ? -65536 : 0) + (w2 & OSC_PLS ? -65536 : 0);
    {
        int32_t o2n = o->o2.prev;
        float ic1 = o->ic1, ic2 = o->ic2, s0 = o->l[0], s1 = o->l[1], s2 = o->l[2], s3 = o->l[3];
        for (i = 0; i < n; i++) {
            int32_t a, b, mix, rt = -1;
            uint32_t ie = inc1;
            float x, y;
            if (xq) {                           /* OSC 2 -> OSC 1 linear FM, the step never below inc / 16 */
                int32_t q = (int32_t)(inc1 >> 8 > 0x200000u ? 0x200000u : inc1 >> 8) * (((o2n >> 8) * (int32_t)xq) >> 6);
                q += (int32_t)inc1;
                ie = q < (int32_t)(inc1 >> 4) ? inc1 >> 4 : (uint32_t)q;
                d1 = ie >> 15;
            }
            a = ob_osc_step(&o->o1, ie, d1, pw1, w1, hw1, -1);
            if (sy && o->o1.ph < ie && d1)
                rt = (int32_t)(o->o1.ph / d1);
            b = ob_osc_step(&o->o2, inc2, d2, pw2, w2, hw2, rt);
            o2n = o->o2.prev;
            mix = a * l1 + b * l2;
            if (ln) {
                uint32_t s = o->noise;
                s ^= s << 13; s ^= s >> 17; s ^= s << 5;
                o->noise = s;
                mix += ((int32_t)(s >> 16) - 32768) * ln;
            }
            x = ob_sat_in((float)mix * drv);    /* the input stage: DRIVE's gain, then a tanh */
            if (ft == OBF_LP24) {
                float S1 = s0 - G * s0, S2 = s1 - G * s1, S3 = s2 - G * s2, S4 = s3 - G * s3, y4, u, vv;
                float xi = x * gin;
                y4 = (G4 * xi + G3 * S1 + G2 * S2 + G * S3 + S4) * inv;   /* the loop's output, linear */
                y4 = y4 > 4.0f ? 4.0f : y4 < -4.0f ? -4.0f : y4;
                u = 2.0f * ob_tanh(0.5f * (xi - kl * y4));
                vv = (u - s0) * G; y = vv + s0; s0 = y + vv;
                vv = (y - s1) * G; y = vv + s1; s1 = y + vv;
                vv = (y - s2) * G; y = vv + s2; s2 = y + vv;
                vv = (y - s3) * G; y = vv + s3; s3 = y + vv;
            } else {
                float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3, n1 = 2.0f * v1 - ic1, hp;
                ic1 = n1 < 0.75f && n1 > -0.75f ? n1 : 2.0f * ob_tanh(0.5f * n1);   /* linear below +-0.75, then soft */
                ic2 = 2.0f * v2 - ic2;
                hp = x - ks * v1 - v2;
                switch (ft) {
                case OBF_HP12: y = hp; break;
                case OBF_BP12: y = v1; break;
                case OBF_NOTCH: y = hp + v2; break;
                case OBF_SEM: y = v2 + (hp - v2) * morph; break;   /* the SEM's LP .. notch .. HP pot */
                default: y = v2; break;
                }
            }
            y = ob_sat_knee(y);
            out[i] += voice_amp((int32_t)(y * vol), m, i);
        }
        if (!(ic1 < 1e9f && ic1 > -1e9f && ic2 < 1e9f && ic2 > -1e9f && s0 < 1e9f && s0 > -1e9f && s3 < 1e9f && s3 > -1e9f))
            ic1 = ic2 = s0 = s1 = s2 = s3 = 0.0f;   /* (never: a bad number would stay) */
        o->ic1 = ic1; o->ic2 = ic2;
        o->l[0] = s0; o->l[1] = s1; o->l[2] = s2; o->l[3] = s3;
    }
}

static OW_RF void ob_render_far(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    SK_FAR(ob_render)(t, v, out, n, m);
}

/* a program's rest into p: the filter envelope, the host's LFO, VOICE, DETUNE, GLIDE, SPREAD (tools/gen_obv_lib.py) */
static void obv_preset(int16_t *p, uint32_t pi)
{
    const uint8_t *x = OBV_X[pi < OBV_NLIB ? pi : 0u];
    p[P_E0 + OB_PROG] = (int16_t)(pi < OBV_NLIB ? pi : 0u);
    p[OB_FA] = x[0];
    p[OB_FD] = x[1];
    p[OB_FS] = x[2];
    p[OB_FR] = x[3];
    p[P_LRATE] = x[4];
    p[P_LWAVE] = x[5];
    p[P_LFADE] = x[6];
    p[P_LD_PIT] = x[7];
    p[P_LD_FLT] = x[8];
    p[P_LD_SHP] = x[9];
    p[P_LD_AMP] = x[10];
    p[P_VOICE] = x[11];
    p[P_DETUNE] = x[12];
    p[P_GLIDE] = x[13];
    p[P_SPRD] = x[14];
    p[P_ED_FLT] = 0;                                   /* (the filter has its own envelope) */
    p[P_SGAIN] = pi < OBV_NLIB ? OBV_LIBGAIN[pi] : 0;  /* (its level in the library's balance: lib_gains.h) */
}

static const engine_t ENG_OBV = {
    .name = "OBERVAVE",
    .page_title = {"FILTER", "TONE"},
    .edit = {
        {"CUT", F_PCT, 0, 127, 80, 0, 0},
        {"RES", F_PCT, 0, 127, 20, 0, 0},
        {"ENV", F_BIPCT, -64, 63, 26, 0, 0},
        {"TYPE", F_ENUM, 0, 5, OBF_LP24, N_OB_TYPE, 0},
        {"SEMI", F_SEMI, -24, 24, 0, 0, 0},
        {"DETUNE", F_BIPCT, -64, 63, 6, 0, 0},
        {"DRIVE", F_PCT, 0, 127, 0, 0, 0},
        {"PROG", F_INT, 0, OBV_NLIB - 1, 0, 0, 0},
    },
    .presets = OBV_PRESETS,
    .npresets = OBV_NLIB,
    .note_on = ob_note_on,
    .render = ob_render_far,
    .knob = {P_E0 + OB_CUT, P_E0 + OB_RES, P_E0 + OB_ENV, P_E0 + OB_DRV},
    .poly = OB_POLY,
    .block = ob_block,
    .mem = sizeof(obmem_t),
};

#undef OSC_SAW
#undef OSC_PLS
