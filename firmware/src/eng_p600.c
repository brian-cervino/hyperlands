/* FM-1 SK (Dec 3, 2026): the Prophet-600 engine of Guru-600 (https://github.com/MarcGoudy/guru-600, by Marc Masse,
 * GPL-3.0-only, on Felucca; commit 5d5c507), taken for Off World's synth swap trial: its sound engine (this file's
 * first part, unchanged), its factory programs (p600_bank.h, unchanged), a program's loading (p600_preset, without
 * Guru-600's IMPORT places) and the engine. Guru-600's own pages, MORPH, IMPORT and store are not taken. */
/* SPDX-License-Identifier: GPL-3.0-only */
/* P600: a Prophet-600 voice. Two oscillators per voice, each a sum of saw, triangle and pulse (any of the three),
 * OSC A hard-synced to OSC B, a mixer between them, a four-pole (24 dB/oct) resonant low-pass ladder with its own
 * ADSR, keyboard tracking (OFF / HALF / FULL, from the lowest C of the original's keyboard) and POLY-MOD: the filter
 * envelope and OSC B, each with its amount, to OSC A's frequency and / or the cutoff (OSC B at audio rate).
 * The amplitude is the host's ADSR, the LFO the host's (its PIT / FLT / SHP destinations: SHP is the pulse widths),
 * GLIDE and UNISON the host's VOICE page.
 *
 * Parameters: EDIT 1 (OSC) A WAV, A FRQ, B WAV, B FRQ; EDIT 2 (FILTER) CUT, RES, MIX, FENV. The rest of the original's
 * panel in the track parameters that only the retired DIGITAL used (P_FM1_ATK .. P_FM4_LEVEL, params.c P600_XDESC):
 *   FLT ENV   P_FM1_ATK DEC SUS REL      the filter envelope
 *   OSC 2     P_FM2_ATK DEC SUS REL      A PW, B PW, B FINE, SYNC
 *   POLY MOD  P_FM3_ATK DEC SUS          PM ENV (amount), PM B (amount), PM DST (OFF FRQ A, FILT, BOTH)
 *   FILTER    P_E4 E5 E7, P_FM3_REL      CUTOFF, RESONANCE, ENV AMOUNT and KBD tracking, as the panel's section
 *   MIXER     P_E6, P_GLIDE, P_VOICE     MIXER, GLIDE, UNISON (the host's voice modes)
 *   EXTRAS    P_FM4_ATK, P_M4AMT, P_M3AMT, P_DETUNE: not on the Prophet-600: VINTAGE, the mod wheel's vibrato (matrix
 *             slot 4, MODW -> VIB), velocity to the cutoff (slot 3, VEL -> CUT), the unison's detune (ui.c sets the
 *             slots with a factory program)
 * Voice state: s[0] s[1] s[6] s[7] the ladder's four stages, s[4] the filter envelope (Q24), s[5] its stage
 * (1 attack, 2 decay / sustain, 3 release, 0 idle), s[2] a per-voice drift seed, s[3] its hiss. ph[0] OSC A, ph[1] OSC B. */

enum { P6_A_WAV, P6_A_FRQ, P6_B_WAV, P6_B_FRQ, P6_CUT, P6_RES, P6_MIX, P6_FENV };
#define P6_FATK P_FM1_ATK
#define P6_FDEC P_FM1_DEC
#define P6_FSUS P_FM1_SUS
#define P6_FREL P_FM1_REL
#define P6_APW P_FM2_ATK
#define P6_BPW P_FM2_DEC
#define P6_BFIN P_FM2_SUS
#define P6_SYNC P_FM2_REL
#define P6_PMENV P_FM3_ATK
#define P6_PMB P_FM3_DEC
#define P6_PMDST P_FM3_SUS
#define P6_KBD P_FM3_REL
#define P6_VINT P_FM4_ATK        /* EXTRAS: VINTAGE, the analog instability: each voice's own detune and cutoff */
/* Guru-600 1.4.0 (24/11/2026, Marc: all the Prophet-600 did, plus what 1982 could not), EXTRAS 2: each 0 = off, the
 * sound exactly as before (every factory program has them at 0) */
#define P6_HPF P_FM4_DEC         /* a 12 dB/oct high-pass after the ladder: 1..127 = about 30 Hz .. 3.5 kHz */
#define P6_SUB P_FM4_SUS         /* a square one octave under OSC A, its level in the mixer, stored as 127 - level
                                  * (DIGITAL's OP4 SUS, whose 127 every stored sound holds, reads as no SUB) */
#ifndef STYLE_P600_QUIET
#define STYLE_P600_QUIET 0       /* (a style's: the circuit's hiss lower by this many times 6 dB) */
#endif
#define P6_NOIS P_FM4_REL        /* white noise, its level in the mixer */
/* LFO B (Guru-600 1.4.0): a second LFO, one for the part (its voices in step, as a Prophet's), a triangle. Stored so that
 * DIGITAL's OP LEVELs, 127 in every stored sound, read as none: DEST 127 = OFF (past the names), AMOUNT 127 - depth */
#define P6_L2RATE P_FM1_LEVEL    /* the LFO's RATE scale (F_LFOHZ) */
#define P6_L2AMT P_FM2_LEVEL     /* 127 - depth */
#define P6_L2DST P_FM3_LEVEL     /* 0 PITCH, 1 PW A, 2 PW B, 3 FILT, 4 AMP, 5.. OFF */
enum { P6L2_PITCH, P6L2_PWA, P6L2_PWB, P6L2_FILT, P6L2_AMP, P6L2_OFF };
#define P6_POLY P_FM4_LEVEL      /* MIXER's POLY: 0 = eight voices, anything else six (DIGITAL's OP4 LEVEL, 127 in every
                                  * stored sound: six, as the original; voice.c trk_nvoice) */

/* the waves an oscillator sums: bit 0 saw, 1 triangle, 2 pulse */
static const char *const N_P6_WAVE[] = {"OFF", "SAW", "TRI", "SAW+T", "PLS", "SAW+P", "TRI+P", "ALL"};
/* Guru-600 1.4.0: bit 2, PW A (as the Prophet-5's and the Prophet-6's POLY MOD): OFF..BOTH as the original's */
static const char *const N_P6_PMDST[] = {"OFF", "FRQ A", "FILT", "BOTH", "PW A", "FRQ+PW", "FLT+PW", "ALL"};
static const char *const N_P6_KBD[] = {"OFF", "HALF", "FULL"};


/* G = g / (1 + g) of the one-pole stages for the cutoff values 0..127 (Q15), from the SVF's g (Q12): made once */
static uint16_t p6_gt[128];
static void p6_tables(void)
{
    uint32_t i;
    if (p6_gt[127])
        return;
    for (i = 0; i < 128u; i++)
        p6_gt[i] = (uint16_t)(((uint32_t)SVF_G[i] << 15) / (4096u + SVF_G[i]));
}
static inline int32_t p6_g(int32_t cut)                /* cut 0..127 << 8 */
{
    int32_t i, g;
    cut = clamp(cut, 0, 127 << 8);
    i = cut >> 8;
    g = p6_gt[i];
    if (i < 127)
        g += ((p6_gt[i + 1] - g) * (cut & 255)) >> 8;
    return g;
}

/* the ladder's coefficients: G, 1 - G, G^4 and 1 / (1 + k G^4) (Q15); k 0..4.3 (Q12) */
typedef struct { int32_t g, b, g4, inv, k; } p6lad_t;
static inline void p6_coef(p6lad_t *c, int32_t cut, int32_t k)
{
    int32_t g2;
    c->g = p6_g(cut);
    c->b = 32768 - c->g;
    g2 = mulq15(c->g, c->g);
    c->g4 = mulq15(g2, g2);
    c->k = k;
    c->inv = (int32_t)((1u << 30) / (uint32_t)(32768 + ((k * c->g4) >> 12)));
}

/* a * q (q Q15, at most 1.0) for a up to 2^20: a's three low bits go (32 bits, no overflow) */
static inline int32_t p6_mul(int32_t q, int32_t a) { return (q * (a >> 3) + 2048) >> 12; }
/* a * q rounded (not floored: the floor's dead zone would stop the faint signal a self-oscillation grows from) */
static inline int32_t p6_mq(int32_t q, int32_t a) { return (q * a + 16384) >> 15; }

/* one sample of the ladder (Zavalishin's zero-delay form, the input through tanh): in about +-16384, the stages
 * within +-65535 (b * 65535 fits 32 bits) */
static inline int32_t p6_ladder(const p6lad_t *c, int32_t in, int32_t *st)
{
    int32_t g = c->g, b = c->b, y, x, sig;
    sig = p6_mul(b, st[3] + p6_mul(g, st[2] + p6_mul(g, st[1] + p6_mul(g, st[0]))));
    y = p6_mul(c->inv, p6_mul(c->g4, in) + sig);
    x = softclip(in - ((c->k * y) >> 12));             /* the feedback, softly limited as the CEM3320's input */
    y = p6_mq(g, x) + p6_mq(b, st[0]);
    st[0] = clamp(2 * y - st[0], -65535, 65535);
    y = p6_mq(g, y) + p6_mq(b, st[1]);
    st[1] = clamp(2 * y - st[1], -65535, 65535);
    y = p6_mq(g, y) + p6_mq(b, st[2]);
    st[2] = clamp(2 * y - st[2], -65535, 65535);
    y = p6_mq(g, y) + p6_mq(b, st[3]);
    st[3] = clamp(2 * y - st[3], -65535, 65535);
    return y;
}

/* an oscillator's waves summed, at half scale each: w bit 0 saw, 1 triangle, 2 pulse of width pw */
static inline __attribute__((always_inline)) int32_t p6_osc(uint32_t w, uint32_t ph, uint32_t inc, uint32_t pw)   /* (always
                                                                    * inlined: p600_render runs from RAM, calling nothing) */
{
    int32_t s = 0;
    if (w & 1u)
        s += osc_saw(ph, inc);
    if (w & 2u)
        s += osc_tri(ph);
    if (w & 4u)
        s += osc_pulse(ph, inc, pw) << 1;
    return s >> 1;
}

/* Guru-600, EDIT > MORPH (ui.c mph_set): what a parameter cannot hold half way, the engine fades: each oscillator's
 * waves (A's sum and B's, k), SYNC (a soft sync, k of the way), POLY-MOD's destinations and KEYBOARD (their weights),
 * on track t while its parameters are still those the morph wrote (s[]: A WAV, B WAV, SYNC, PM DS, KBD) */
static volatile struct { const track_t *t; uint8_t a[5], b[5], s[5]; uint16_t k; } p6m;
static inline __attribute__((always_inline)) int32_t p6_osc_m(uint32_t w0, uint32_t w1, int32_t k, uint32_t ph, uint32_t inc, uint32_t pw)
{
    int32_t s = p6_osc(w0, ph, inc, pw);
    return w0 == w1 || !k ? s : s + (((p6_osc(w1, ph, inc, pw) - s) * k) >> 8);
}

/* a pulse width 0..127 (the original's knob: 64 square) as a phase offset, 2 % .. 98 %, plus the shape modulation */
static inline uint32_t p6_pw(int32_t v, int32_t shape)
{
    int32_t w = (v << 9) + ((shape - (64 << 8)) << 1);  /* Q16 of the cycle */
    return (uint32_t)clamp(w, 1311, 64225) << 16;
}


static void p600_note_on(track_t *t, voice_t *v)
{
    p6_tables();                                      /* (Dec 27: here, before either core plays it; the first render made it) */
    (void)t;
    v->ph[1] = v->ph[0] + 0x40000000u;
    if (!v->s[2])
        v->s[2] = (int32_t)(0x2468ACEu + v->age * 2654435761u);   /* the voice's drift */
    v->s[5] = 1;                                      /* the filter envelope attacks (from where it is) */
#if STYLE_FRESH_NOTES
    v->s[4] = 0;                                      /* (from rest: it stood where the voice's last note had left it) */
#endif
}

/* one control tick of the filter envelope (the host's curves: ENV_LIN, ENV_EXP); returns Q15 */
static int32_t p6_fenv(const int16_t *p, voice_t *v)
{
    int32_t e = v->s[4];
    if (!v->gate && v->s[5] && v->s[5] < 3)
        v->s[5] = 3;
    switch (v->s[5]) {
    case 1:
        e += (int32_t)ENV_LIN[p[P6_FATK] & 127];
        if (e >= (1 << 24)) {
            e = 1 << 24;
            v->s[5] = 2;
        }
        break;
    case 2:
        e += mulq16(((int32_t)p[P6_FSUS] << 17) - e, ENV_EXP[p[P6_FDEC] & 127]);
        break;
    case 3:
        e -= mulq16(e, ENV_EXP[p[P6_FREL] & 127]);
        if (e < (1 << 12)) {
            e = 0;
            v->s[5] = 0;
        }
        break;
    default:
        e = 0;
        break;
    }
    v->s[4] = e;
    return e >> 9;
}

/* EXTRAS 2's state, a voice's own (the part's engine memory, engines.c ENG_MEM): the high-pass's two stages, the
 * sub-oscillator's sign (flips each time OSC A wraps) */
typedef struct { int32_t h1, h2, sub; } p6x_t;
typedef struct { p6x_t v[NVOICE]; uint32_t l2ph; int32_t l2; } p6mem_t;   /* (and the part's LFO B: phase, value Q15) */
ENG_MEM_FITS("P600", sizeof(p6mem_t));
static p6mem_t *p6mem_of(const track_t *t) { return (p6mem_t *)ENG_MEM((uint32_t)(t - trk) % NPART); }
static p6x_t *p6x_of(const track_t *t, const voice_t *v)
{
    return &p6mem_of(t)->v[(uint32_t)(v - t->v) % NVOICE];
}
/* once a block and part (engine_t.block): LFO B on, its triangle; nothing when it is OFF */
static void p600_block(track_t *t)
{
    p6mem_t *m = p6mem_of(t);
    int32_t s;
    if (t->p[P6_L2DST] >= P6L2_OFF || t->p[P6_L2AMT] >= 127) {
        m->l2 = 0;
        return;
    }
    m->l2ph += LFO_INC[t->p[P6_L2RATE] & 127];
    s = (int32_t)(m->l2ph >> 15);                      /* 0..131071 */
    m->l2 = s < 65536 ? s - 32768 : 98303 - s;
}

/* (Hyperlands, Dec 9, a busy loop: one PROPHET bass voice ~20 % of the CPU) in RAM, as JUNO's and SUPERSAW's:
 * run from the flash, every cache miss stalled it */
static SK_HOT void p600_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t wa = (uint32_t)p[P_E0 + P6_A_WAV] & 7u, wb = (uint32_t)p[P_E0 + P6_B_WAV] & 7u, i;
    uint32_t sync = p[P6_SYNC] != 0, dst = (uint32_t)p[P6_PMDST] & 7u;
    uint32_t wa1 = wa, wb1 = wb;
    int32_t mk = 0, ks = sync ? 256 : 0, wf = dst & 1u ? 256 : 0, wt = dst & 2u ? 256 : 0, kq = p[P6_KBD] * 256;
    int32_t wp = dst & 4u ? 256 : 0;                  /* (PW A's weight; MORPH fades it as FRQ A's and FILT's) */
    int32_t fenv = p6_fenv(p, v);
    if (p6m.t == t && p6m.s[0] == (uint8_t)p[P_E0 + P6_A_WAV] && p6m.s[1] == (uint8_t)p[P_E0 + P6_B_WAV] &&
        p6m.s[2] == (uint8_t)p[P6_SYNC] && p6m.s[3] == (uint8_t)p[P6_PMDST] && p6m.s[4] == (uint8_t)p[P6_KBD]) {
        mk = p6m.k;                                   /* (Guru-600: MORPH, its fades) */
        wa = p6m.a[0] & 7u, wa1 = p6m.b[0] & 7u, wb = p6m.a[1] & 7u, wb1 = p6m.b[1] & 7u;
        ks = (p6m.a[2] ? 256 - mk : 0) + (p6m.b[2] ? mk : 0);
        wf = (p6m.a[3] & 1u ? 256 - mk : 0) + (p6m.b[3] & 1u ? mk : 0);
        wt = (p6m.a[3] & 2u ? 256 - mk : 0) + (p6m.b[3] & 2u ? mk : 0);
        wp = (p6m.a[3] & 4u ? 256 - mk : 0) + (p6m.b[3] & 4u ? mk : 0);
        kq = p6m.a[4] * (256 - mk) + p6m.b[4] * mk;
        sync = ks != 0;
        dst = (wf ? 1u : 0u) | (wt ? 2u : 0u) | (wp ? 4u : 0u);
    }
    int32_t vint = p[P6_VINT];                         /* VINTAGE 0..127: each voice off by up to +-20 cents, its */
    int32_t drift = (((int32_t)((uint32_t)v->s[2] >> 24) - 128) * vint * 3) >> 10;   /* cutoff by up to +-6 steps */
    int32_t cdrift = (((int32_t)(((uint32_t)v->s[2] >> 16) & 255u) - 128) * vint * 6) >> 6;
    int32_t pa = m->pitch16 + (p[P_E0 + P6_A_FRQ] - 24) * 16;
    int32_t pb = m->pitch16 + (p[P_E0 + P6_B_FRQ] - 24) * 16;
    int32_t pmenv = (fenv * p[P6_PMENV]) >> 7;        /* Q15 */
    int32_t pmb = p[P6_PMB] * (dst ? 1 : 0);
    int32_t kbd = ((kq >> 4) * (v->pitch16 - 36 * 16) * 150) >> 8;   /* FULL: 1.17 cutoff steps a semitone */
    int32_t cut = (p[P_E0 + P6_CUT] << 8) + m->cutoff + kbd + ((fenv * p[P_E0 + P6_FENV]) >> 7) + cdrift;
    int32_t k = p[P_E0 + P6_RES] * 23406 / 127;      /* 0 .. 5.7 (Q12): self-oscillation past 7 of 10 (k 4), as the
                                                        * original's manual says (CM600A 7-5) */
    int32_t comp = 4096 + (k >> 2);                   /* the ladder's passband loss, half made up */
    int32_t mb = p[P_E0 + P6_MIX] * 258, ma = 32767 - mb;
    uint32_t pwa = p6_pw(p[P6_APW], m->shape), pwb = p6_pw(p[P6_BPW], m->shape);
    uint32_t inca, incb, ph0 = v->ph[0], ph1 = v->ph[1];
    int32_t nz = v->s[3] ? v->s[3] : 0x13579BDF ^ (int32_t)(v->age * 2654435761u);   /* the voice's own hiss (s[3]):
                                                       * no state shared between the cores (2ND CORE) */
    int32_t st[4] = {v->s[0], v->s[1], v->s[6], v->s[7]};
    p6lad_t c;
    p6x_t *x = p6x_of(t, v);
    int32_t hg = p[P6_HPF] ? p6_g(p[P6_HPF] * 96 / 127 << 8) : 0;   /* (Q15; 0: no high-pass, nothing computed) */
    int32_t sub = (127 - clamp(p[P6_SUB], 0, 127)) * 129, nzl = p[P6_NOIS] * 129;   /* 0..16383 */
    if (dst & 1u)
        pa += (((pmenv * 960) >> 15) * wf) >> 8;      /* PM ENV -> FRQ A: up to 5 octaves */
    if (dst & 2u)
        cut += (pmenv * wt) >> 8;                     /* PM ENV -> FILT */
    int32_t pwq = (int32_t)(pwa >> 16);               /* PW A, Q16 of the cycle */
    int32_t l2d = t->p[P6_L2DST] < P6L2_OFF ? t->p[P6_L2DST] : P6L2_OFF;
    int32_t l2 = l2d < P6L2_OFF ? (p6mem_of(t)->l2 * (127 - clamp(t->p[P6_L2AMT], 0, 127))) >> 7 : 0;   /* +-32767 */
    int32_t l2amp = 32767;
    if (l2) {                                         /* LFO B to its destination */
        switch (l2d) {
        case P6L2_PITCH: pa += (l2 * 192) >> 15; pb += (l2 * 192) >> 15; break;   /* +-1 octave */
        case P6L2_PWA: pwq = clamp(pwq + ((l2 * 29491) >> 15), 1311, 64225); pwa = (uint32_t)pwq << 16; break;
        case P6L2_PWB: pwb = (uint32_t)clamp((int32_t)(pwb >> 16) + ((l2 * 29491) >> 15), 1311, 64225) << 16; break;
        case P6L2_FILT: cut += (l2 * 48) >> 7; break;  /* +-48 cutoff steps */
        default: {                                    /* AMP: down by the depth at the LFO's top, none at its foot */
            int32_t dp = (127 - clamp(t->p[P6_L2AMT], 0, 127)) * 258;
            l2amp = 32767 - ((dp * ((p6mem_of(t)->l2 + 32768) >> 1)) >> 15);
            break;
        }
        }
    }
    if (dst & 4u) {                                   /* PM ENV -> PW A: up to 45 % of the cycle wider */
        pwq = clamp(pwq + ((((pmenv * 29491) >> 15) * wp) >> 8), 1311, 64225);
        pwa = (uint32_t)pwq << 16;
    }
    inca = pitch_inc(clamp(pa, 0, 2047));
    incb = cents_inc(clamp(pb, 0, 2047), p[P6_BFIN] * 100 / 127, 0);   /* B FINE: up to a semitone up */

    inca += (uint32_t)((int32_t)(inca >> 12) * (m->fine + drift));
    incb += (uint32_t)((int32_t)(incb >> 12) * (m->fine - drift));
    p6_coef(&c, cut, k);
    for (i = 0; i < n; i++) {
        int32_t b = p6_osc_m(wb, wb1, mk, ph1, incb, pwb), a, s;
        uint32_t ia = inca;
        if (pmb) {                                    /* POLY-MOD from OSC B at audio rate */
            int32_t src = wb ? b : osc_tri(ph1);
            int32_t d = (src * pmb) >> 7;             /* +-32767 at full */
            if (dst & 1u)
                ia = pitch_inc(clamp(pa + ((((d * 768) >> 15) * wf) >> 8), 0, 2047));   /* up to +-4 octaves */
            if ((dst & 2u) && !(i & 3u))              /* the cutoff every 4 samples (11 kHz): a divide less */
                p6_coef(&c, cut + (((d >> 1) * wt) >> 8), k);
            if (dst & 4u)                             /* PW A from OSC B: +-45 % of the cycle */
                pwa = (uint32_t)clamp(pwq + ((((d * 29491) >> 15) * wp) >> 8), 1311, 64225) << 16;
        }
        a = p6_osc_m(wa, wa1, mk, ph0, ia, pwa);
        ph0 += ia;
        if (ph0 < ia)                                 /* (OSC A wrapped: the sub-oscillator's half period ends) */
            x->sub = !x->sub;
        ph1 += incb;
        if (sync && ph1 < incb) {                     /* OSC B wrapped: OSC A restarts with it */
            uint32_t to = (ph1 / ((incb >> 16) | 1u)) * (ia >> 16);
            ph0 = ks >= 256 ? to : ph0 + (uint32_t)((((int32_t)(to - ph0)) >> 8) * ks);   /* (MORPH: part way) */
        }
        {
            uint32_t r = noise32(&nz);
            s = mulq15(a, ma) + mulq15(b, mb) + (((int32_t)(r >> 24) - 128) >> STYLE_P600_QUIET);   /* the circuit's hiss:
                                                                     * what a self-oscillating filter starts from */
            if (sub)                                  /* EXTRAS 2: SUB and NOISE into the mixer */
                s += x->sub ? sub : -sub;
            if (nzl)
                s += ((int32_t)r >> 16) * nzl >> 15;
        }
        s = (p6_ladder(&c, s >> 1, st) * comp) >> 11;   /* (x2: the level of the other engines) */
        if (l2amp < 32767)                            /* LFO B > AMP */
            s = mulq15(s, l2amp);
        if (hg) {                                     /* EXTRAS 2: HPF, two one-pole high-passes (zero-delay form) */
            int32_t u = mulq15((s - x->h1) >> 1, hg) << 1, l = u + x->h1;   /* (>> 1: no overflow) */
            x->h1 = l + u;
            s -= l;
            u = mulq15((s - x->h2) >> 1, hg) << 1, l = u + x->h2;
            x->h2 = l + u;
            s -= l;
        }
        out[i] += (voice_amp(soft_knee(s, 16000), m, i) * 19) >> 4;   /* (FM-1 SK, Dec 3: x 1.19, Guru-600's x 4 less
                                                             * 10.5 dB: the library's level, SYNTH 2's, measured) */
    }
    v->ph[0] = ph0;
    v->ph[1] = ph1;
    v->s[3] = nz;
    v->s[0] = st[0];
    v->s[1] = st[1];
    v->s[6] = st[2];
    v->s[7] = st[3];
}

#include STYLE_LIB_P600                /* (the library's programs: tools/trim_banks.py from p600_bank.h) */
                         /* P600_PRESETS[]: the original's 100 factory programs, the free v2022 collection's 100,
                          * then Guru-600's own 55 (all shown, Dec 3) */
#define P600_NSHOW P600_NLIB

/* a Prophet-600 program's rest into p (Guru-600's p600_preset, without its IMPORT places) */
static void p600_preset(int16_t *p, uint32_t pi)
{
    const p600_ext_t *x = &P600_EXT[pi < P600_NLIB ? pi : 0u];
    p[P6_FATK] = x->fenv[0];
    p[P6_FDEC] = x->fenv[1];
    p[P6_FSUS] = x->fenv[2];
    p[P6_FREL] = x->fenv[3];
    p[P6_APW] = x->pw[0];
    p[P6_BPW] = x->pw[1];
    p[P6_BFIN] = x->fine;
    p[P6_SYNC] = x->sync;
    p[P6_PMENV] = x->pm[0];
    p[P6_PMB] = x->pm[1];
    p[P6_PMDST] = x->pm[2];
    p[P6_KBD] = x->kbd;
    p[P6_VINT] = 24;                                  /* a little: the original's six voices never quite agree */
    p[P6_HPF] = 0;                                    /* EXTRAS 2 off (SUB stored inverted: 127 = none) */
    p[P6_SUB] = (int16_t)(127 - (pi < P600_NLIB ? P600_LIBSUB[pi] : 0u));   /* (FM-1 SK: the library's basses' sub) */
    p[P_SGAIN] = pi < P600_NLIB ? P600_LIBGAIN[pi] : 0;                     /* (.. its level in the balance) */
    p[P_SPRD] = pi < P600_NLIB ? P600_LIBSPRD[pi] : 0;                      /* (.. its stereo spread, Dec 20) */
    p[P6_NOIS] = 0;
    p[P6_L2RATE] = 60;                                /* LFO B: OFF, no depth */
    p[P6_L2AMT] = 127;
    p[P6_L2DST] = P6L2_OFF;
    p[P6_POLY] = 1;                                   /* six voices, as the original */
    p[P_LRATE] = x->lfo[0];
    p[P_LWAVE] = x->lfo[1];
    p[P_LD_PIT] = x->lfod[0];
    p[P_LD_SHP] = x->lfod[1];
    p[P_LD_FLT] = x->lfod[2];
    p[P_LD_AMP] = x->lfoamp;
    p[P_M3AMT] = x->vel;
    p[P_M4AMT] = (int16_t)x->wheel;
    p[P_GLIDE] = x->glide;
    if (x->unison) {
        p[P_VOICE] = V_UNISON;
        p[P_DETUNE] = x->detune;
    }
    p[P_ED_FLT] = 0;                                  /* the filter has its own envelope */
}

static OW_RF void p600_render_far(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    SK_FAR(p600_render)(t, v, out, n, m);
}

static const engine_t ENG_P600 = {
    .name = "P600",
    .page_title = {"OSC", "FILTER"},
    .edit = {
        {"A WAV", F_ENUM, 0, 7, 1, N_P6_WAVE, 0},
        {"A FRQ", F_INT, 0, 63, 24, 0, "st"},
        {"B WAV", F_ENUM, 0, 7, 1, N_P6_WAVE, 0},
        {"B FRQ", F_INT, 0, 63, 24, 0, "st"},
        {"CUT", F_CUTOFF, 0, 127, 90, 0, 0},
        {"RES", F_PCT, 0, 127, 0, 0, 0},
        {"MIX", F_PCT, 0, 127, 64, 0, 0},
        {"FENV", F_PCT, 0, 127, 40, 0, 0},
    },
    .presets = P600_PRESETS,
    .npresets = P600_NSHOW,
    .note_on = p600_note_on,
    .render = p600_render_far,
    .knob = {P_E0 + P6_CUT, P_E0 + P6_RES, P_E0 + P6_FENV, P_E0 + P6_MIX},
    .poly = 4,                   /* (FM-1 SK, Dec 7: 4, the CPU: 272 .. 461 host instructions a sample a voice, the
                                    * heaviest engine; its unison programs stacked six) */                   /* (the original's six: Off World's four tracks share the CPU) */
    .mem = sizeof(p6mem_t),
    .block = p600_block,
    .keep = 0xD3,
};
