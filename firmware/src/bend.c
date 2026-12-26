/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments; FM-1 SK (Off World) changes */
/* FM-1 SK (Off World): the CIRCUIT BENDS, a per-track stage in the place of Felucca's SLICER (it replaces it; the
 * SLICER's parameters hold the bend: P_SLCR the bend 0..15, P_SLDEPTH its AMOUNT; P_SLPAT / P_SLRATE are unused).
 * It works on the track's mono signal before DIST (fx.c mix_part / mix_spread), as the prototype's bend runs before
 * its drive; ALGORITHM picks it for the selected track (ui_input.c), the BEND page has BEND and AMT.
 * The prototype's bends (v5_template.html class BendCore, tools/bend_ref.py) in fixed point:
 *   ADDRESS   the sound replays from the last window (8192 samples), its address lines shorted together
 *   DATA      8-bit samples with stuck and flipped bits, DC blocked
 *   CLOCK     sample and hold at a jittered, slower clock
 *   LATCH     now and then a slice (1..1/4 of a 16th) repeats for 2..4 16ths
 *   REVERSE   chunks (a 1/8, or the longest that fits the history) played backwards, mixed by AMOUNT
 *   STUTTER   now and then a slice (1, 1/2, 1/4 of a 16th) retriggers for two 16ths
 *   WOBBLE    a slowly wandering delay of 6 .. ~50 ms: the pitch sags and drifts
 *   DROPOUT   short random cut-outs with the odd crackle
 *   SHUFFLE   the sequencer's (it plays a beat's 16ths in a scrambled order): the audio passes
 *   CROSSTALK ring modulation by a tone that jumps every 16th
 *   OCTAVE    some 16ths replay at twice (more often) or half the speed
 *   HOWL      a soft-limited feedback ring, its delay (2 .. 12 ms) changing every 16th
 *   BIT ROT   each new note (an onset) starts clean and decays into fewer bits and noise
 *   LOCKUP    a new note sometimes keeps the last note's 23 ms snippet, looped, at the new note's level
 *   BLEED     the next track's sound leaks in, high-passed (1 <- 2, 2 <- 3, 3 <- 4, 4 <- 1), a block late
 * The history: the SLICER's buffer (sl_buf, 8 KB a track), in the format the bend needs: ADDRESS, LATCH, REVERSE,
 * STUTTER, OCTAVE keep 8192 mu-law bytes at 22.05 kHz (371 ms; reads reach 0.36 s back: BH_LIM); WOBBLE 4096 samples
 * at 44.1 kHz, HOWL its 2048-sample loop, LOCKUP a 2048-sample ring and its snippet. While PERFORM has borrowed the
 * buffer (perform.c, sl_lent) those bends pass the sound; their history is cleared when it comes back.
 * The step clock: per track, the sequencer's 16th (its BPM and swing, as the SLICER had it), restarted with the
 * transport (seq_start -> slicer_start) so the bends' 16ths are the sequencer's. A change of bend fades the stage out and in
 * (10 ms each way); CLEAN and no fade left: the signal is not touched. */
#define SL_LEN 4096u                    /* int16 a track: 8 KB (perform.c borrows NTRK of them as one stereo loop) */
#define SL_RAMP_LOG2 7                   /* (perform.c's ramps, as the SLICER had them: 128 samples, 2.9 ms) */
#define SL_RAMP (1 << SL_RAMP_LOG2)
#define SL_SLOPE (32768 / SL_RAMP)
static const uint8_t SL_DEN[6] __attribute__((unused)) = {2, 4, 8, 3, 6, 12};   /* (P_SLRATE's names, kept: unused) */
#define BH_N 8192u                      /* mu-law bytes a track, 22.05 kHz: 371 ms */
#define BH_M (BH_N - 1u)
#define BH_LIM 15876u                   /* the furthest back a bend reads, 44.1 kHz samples: 0.36 s (prototype HL) */
#define BH_MAXD 16380u                  /* .. ADDRESS's (its window and the one before) */
#define BF_N 4096u                      /* WOBBLE: int16 samples at 44.1 kHz */
#define BL_N 2048u                      /* HOWL's loop, LOCKUP's ring (the snippet after it) */
#define BK_SNIP 1014u                   /* LOCKUP: 23 ms */
#define BK_CAP 1323u                    /* .. taken 30 ms after the note */
#define B_FADE 75                       /* the stage's fade, Q15 a sample: 10 ms */
#define B_HOLD (FS * 3u / 2u)           /* a silent track runs on this long while bent (its tails, loops) */
enum { B_CLEAN, B_ADDR, B_DATA, B_CLOCK, B_LATCH, B_REV, B_STUT, B_WOB, B_DROP, B_SHUF, B_XTALK, B_OCT, B_HOWL, B_ROT,
       B_LOCK, B_BLEED, B_COUNT };
#define B_GATE ((1u << B_DATA) | (1u << B_CLOCK) | (1u << B_DROP) | (1u << B_XTALK) | (1u << B_ROT))   /* silent in, */
#define B_HOWL_GATE (FS / 2u)           /* .. silent out (their bits, crackle, noise); HOWL's ring after 0.5 s */
#define B_HIST ((1u << B_ADDR) | (1u << B_LATCH) | (1u << B_REV) | (1u << B_STUT) | (1u << B_OCT) | (1u << B_WOB) | \
                (1u << B_HOWL) | (1u << B_LOCK))   /* the bends that use the buffer */

static int16_t sl_buf[NTRK][SL_LEN] __attribute__((section(".pool")));
static uint8_t sl_lent;                 /* perform.c has borrowed sl_buf: the history bends pass the sound */

typedef struct {
    uint32_t pos, len, base;            /* the step clock: samples into the 16th, its length (swung), unswung */
    uint8_t idx;                        /* the 16th, 0..15 */
    uint8_t mode;                       /* the bend the state belongs to */
    uint8_t armed, lock;                /* the onset detector; LOCKUP locked */
    int32_t g;                          /* the stage's level, Q15 */
    uint32_t w;                         /* samples run */
    uint32_t hw;                        /* history: positions written (44.1 kHz) */
    int32_t hprev;                      /* .. the first of a pair */
    uint32_t rs;                        /* the prototype's random numbers */
    uint32_t quiet;                     /* samples since the input last sounded */
    int32_t hold, cnt, dc;              /* CLOCK; DATA's DC */
    uint32_t ls, llen, lleft, lp, sc;   /* LATCH / STUTTER: start, length, samples left, loop position, since start */
    int32_t wt, wv;                     /* WOBBLE, Q24 */
    uint32_t dleft, d97;                /* DROPOUT */
    uint32_t ph, inc;                   /* CROSSTALK */
    int32_t rd, rr, orr;                /* OCTAVE: distance behind, Q16; the 16th's rate (0 off, 1 up, 2 down), the one read */
    uint32_t os;                        /* .. samples since its read jumped */
    int32_t le, oe;                     /* the replay's share (LATCH / STUTTER, OCTAVE), Q15: fades in and out */
    uint32_t rph;                       /* REVERSE: the chunk's sample */
    uint32_t hd;                        /* HOWL's delay */
    int32_t ef, es;                     /* onsets: fast and slow level, Q23 */
    uint32_t rot;                       /* BIT ROT, Q30 */
    uint32_t cap, snl, sp;              /* LOCKUP: when to take the snippet, its length, the loop position */
    int32_t hp1, hp2;                   /* BLEED's high-pass, Q8 */
    uint32_t hit, rbase, hage;          /* (Dec 7) the latest hit's place in the history (hw then); REVERSE's chunk end;
                                         * its age in samples (real time: LATCH's history waits while it holds) */
    int32_t hpk;                        /* .. its peak level (ef in its first 50 ms) */
    uint8_t hit_ok, rhit;               /* a hit is known; REVERSE plays the hit's chunk */
} bend_t;
static bend_t bd[NTRK];
/* Hyperlands (Dec 10, the device at rest: a track with a bend set ran its whole chain on silence, ~3.5 points each, FM-1
 * CPU Audit.md): samples since the bend's output last sounded (the pool: RAM's headroom). bend_busy lets the track go
 * idle once its input and its output have both been silent a second: the history (~0.74 s) then holds silence only */
static uint32_t bd_oq[NTRK] __attribute__((section(".pool")));
static int32_t bend_raw[2][NTRK][CTL] __attribute__((section(".pool")));   /* each track's input, for BLEED */
static volatile uint8_t bend_par;       /* the block's half of bend_raw (the other: the last block's) */

static const char *const BEND_INFO[B_COUNT] = {
    "the sound as it is", "loops and jumps", "crunch and fuzz", "aliasing grit", "freezes a slice",
    "reversed chunks", "glitchy retriggers", "drifting pitch", "random cut-outs", "scrambles each beat",
    "ring-mod bleed", "octave jumps", "resonant howl", "decays into noise", "keeps the old note",
    "the next track leaks in"};

static const uint8_t MU_EXP[256] = {
    0, 0, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7};

/* G.711 mu-law of x / 4 (two bits of headroom above full scale), and back */
static inline __attribute__((always_inline)) uint8_t mu_enc(int32_t x)
{
    int32_t s = clamp(x >> 2, -32635, 32635), sign = s < 0 ? 0x80 : 0, e, m;
    if (s < 0)
        s = -s;
    s += 0x84;
    e = MU_EXP[(s >> 7) & 0xFF];
    m = (s >> (e + 3)) & 0x0F;
    return (uint8_t)~(sign | (e << 4) | m);
}
static inline __attribute__((always_inline)) int32_t mu_dec(uint32_t c)
{
    uint32_t u = ~c & 0xFFu, e = (u >> 4) & 7u;
    int32_t mag = (int32_t)((((u & 15u) << 3) + 0x84u) << e) - 0x84;
    return (u & 0x80u ? -mag : mag) * 4;
}
static inline __attribute__((always_inline)) uint32_t b_rnd(bend_t *s) { return s->rs = s->rs * 1664525u + 1013904223u; }
static inline __attribute__((always_inline)) int32_t b_mul(int32_t x, int32_t k) { return ((x >> 2) * k) >> 13; }   /* x * k / 32768, |x| < 2^17 */
static inline __attribute__((always_inline)) int32_t b_mix(int32_t x, int32_t r, int32_t e) { return x + ((((r - x) >> 3) * e) >> 12); }   /* x .. r */
/* the replay's fades (Nov 29, the prototype's F): ~1.5 ms each side of a jump, Q15; a loop of L: its fade L / 4 at most */
#define B_F 64
static inline __attribute__((always_inline)) int32_t b_ramp(int32_t e, int on) { e += on ? 32768 / B_F : -32768 / B_F; return clamp(e, 0, 32768); }
static inline __attribute__((always_inline)) int32_t b_win(uint32_t p, uint32_t L, int32_t rf, int head)
{
    int32_t a = head ? (int32_t)p * rf : 32768, b = (int32_t)(L - p) * rf;
    return a < b ? (a < 32768 ? a : 32768) : (b < 32768 ? b : 32768);
}
static inline __attribute__((always_inline)) int32_t b_rf(uint32_t L) { uint32_t f = L >> 2; return 32768 / (int32_t)(f < B_F ? (f ? f : 1u) : B_F); }

/* the mu-law history: a 44.1 kHz sample in (pairs averaged), a position out (at least 3 behind what is written) */
static inline __attribute__((always_inline)) void h_put(bend_t *s, uint8_t *H, int32_t x)
{
    if (s->hw & 1u)
        H[(s->hw >> 1) & BH_M] = mu_enc((s->hprev + x) >> 1);
    else
        s->hprev = x;
    s->hw++;
}
static inline __attribute__((always_inline)) int32_t h_get(const uint8_t *H, uint32_t p)
{
    uint32_t k = p >> 1;
    int32_t v = mu_dec(H[k & BH_M]);
    return p & 1u ? (v + mu_dec(H[(k + 1u) & BH_M])) >> 1 : v;
}
static inline __attribute__((always_inline)) int32_t h_back(const bend_t *s, const uint8_t *H, uint32_t d) { return h_get(H, s->hw - (d < 3u ? 3u : d)); }

/* the bend's state from scratch (a new bend, the buffer back from PERFORM) */
OW_RA static void bend_reset(bend_t *s, uint32_t k)
{
    uint32_t i, *p = (uint32_t *)(void *)sl_buf[k];
    for (i = 0; i < SL_LEN / 2u && !sl_lent; i++)       /* (lent: PERFORM's loop is in it) */
        p[i] = (s->mode == B_ADDR || s->mode == B_LATCH || s->mode == B_REV || s->mode == B_STUT || s->mode == B_OCT)
                   ? 0xFFFFFFFFu : 0u;    /* (mu-law 0xFF is silence) */
    s->hw = 0;
    s->hprev = 0;
    s->rs = 12345u;
    s->hold = s->cnt = s->dc = 0;
    s->llen = 1;
    s->ls = s->lleft = s->lp = s->sc = 0;
    s->wt = s->wv = 0;
    s->dleft = s->d97 = 0;
    s->ph = 0;
    s->inc = 440u * 97392u;
    s->rd = 0;
    s->rr = s->orr = 0;
    s->os = 0;
    s->le = s->oe = 0;
    s->rph = 0;
    s->hd = 200;
    s->ef = s->es = 0;
    s->armed = 1;
    s->lock = 0;
    s->rot = 0;
    s->cap = 0xFFFFFFFFu;
    s->snl = s->sp = 0;
    s->hp1 = s->hp2 = 0;
    s->hit = s->rbase = s->hage = 0;
    s->hpk = 0;
    s->hit_ok = s->rhit = 0;
}

static void perf_drop_slicer(void)       /* perform.c: the buffer was borrowed or is back: the history is gone */
{
    uint32_t k;
    for (k = 0; k < NTRK; k++)
        SK_FAR(bend_reset)(&bd[k], k);          /* (from the flash into RAM: a pointer, core.h OW_RA) */
}

static void slicer_start(void)           /* seq_start: the next block starts the 16ths of every track at step 0 */
{
    uint32_t k;
    for (k = 0; k < NTRK; k++) {
        bd[k].idx = 15;
        bd[k].pos = bd[k].len = 0;
    }
}

static void bend_block(void) { bend_par ^= 1u; }   /* fx.c mix_block: a new block */

/* the 16th starts: its length, and what the bends decide on it (the prototype's w % step == 0) */
static inline __attribute__((always_inline)) int b_use_hit(const bend_t *s, uint32_t need);
OW_RA static void b_step(const track_t *t, bend_t *s, int32_t a)
{
    uint32_t step;
    s->idx = (uint8_t)((s->idx + 1u) & 15u);
    s->base = (uint32_t)FS * 60u / (uint32_t)song.g[G_BPM] / 4u;
    s->len = swing_step_len(t, s->base, s->idx);    /* core.h: the sequencer's 16th, swung as it is */
    s->pos = 0;
    step = s->base < 32u ? 32u : s->base;
    switch (s->mode) {
    case B_LATCH:
        if (!s->lleft && b_rnd(s) < (uint32_t)a * 78643u) {
            uint32_t l = step / (1u + (b_rnd(s) >> 30));
            s->llen = l < 64u ? 64u : l > BH_LIM ? BH_LIM : l;
            s->ls = b_use_hit(s, s->llen) ? s->hit : s->hw - s->llen;   /* (a hit: its slice) */
            s->lleft = step * (2u + (((b_rnd(s) >> 16) * 3u) >> 16));
            s->lp = 0;
        }
        break;
    case B_STUT:
        if (!s->lleft && b_rnd(s) < (uint32_t)a * 91750u) {
            uint32_t l = step >> (((b_rnd(s) >> 16) * 3u) >> 16);
            s->llen = l < 64u ? 64u : l > BH_LIM ? BH_LIM : l;
            s->ls = s->hw;
            s->lleft = step * 2u;
            s->lp = s->sc = 0;
            if (b_use_hit(s, s->llen)) {        /* (a hit: its start repeats at once, no first pass) */
                s->ls = s->hit;
                s->sc = s->llen;
            }
        }
        break;
    case B_REV: {
        uint32_t c = step * 2u;
        while (c * 2u > BH_LIM && c > 64u)
            c >>= 1;
        if (c < step || (c == step) || !(s->idx & 1u)) {
            s->rph = 0;             /* (a 1/8 chunk starts on the even 16ths) */
            s->rhit = (uint8_t)b_use_hit(s, c);   /* (a hit: its chunk, from its end back to it) */
            s->rbase = s->hit + c;
        }
        break;
    }
    case B_XTALK: {
        uint32_t rf = 200u + (b_rnd(s) >> 29) * (88u + (((uint32_t)a * 220u) >> 15));
        s->inc = rf * 97392u;       /* 2^32 / 44100 */
        break;
    }
    case B_OCT:
        if (b_rnd(s) < (uint32_t)a << 17)
            s->rr = b_rnd(s) < 2576980378u ? 1 : 2;     /* .6: up, else down */
        else
            s->rr = 0;
        if (s->rr) {                    /* (a 16th played straight keeps the last rate while it fades out) */
            s->orr = s->rr;
            s->rd = s->rr == 1 ? (int32_t)(step << 16) : 0;
            s->os = 0;
            if (b_use_hit(s, 64u) && s->hage + 2u < step * 2u)   /* (a hit: read from its start) */
                s->rd = (int32_t)((s->hw - s->hit) << 16);
        }
        break;
    case B_HOWL:
        s->hd = 88u + (((b_rnd(s) >> 16) * 441u) >> 16);
        break;
    }
}

/* the onset detector (BIT ROT, LOCKUP): 1 at a new note */
static inline __attribute__((always_inline)) int b_onset(bend_t *s, int32_t x)
{
    int32_t ax = (x < 0 ? -x : x) << 8;
    s->ef += ((ax - s->ef) >> 8) * 655 >> 8;
    s->es += ((ax - s->es) >> 8) * 33 >> 8;
    if (s->armed && s->ef > s->es + (s->es >> 1) + (s->es >> 4) + (s->es >> 5) + 83886) {
        s->armed = 0;
        return 1;
    }
    if (s->ef < s->es + (s->es >> 4) + (s->es >> 5))
        s->armed = 1;
    return 0;
}

/* (Dec 7, Next Session Notes 3; the user: "on plucks and stabs a lot of the algorithms don't do much") the replay bends
 * (LATCH, STUTTER, REVERSE, OCTAVE) catch the latest hit: a new note's place in the history and its peak are kept, and
 * when one of them fires after the sound has died to under a quarter of that peak, it replays the hit (from its start)
 * instead of the quiet tail. A sound still holding (a pad) is replayed as before */
static inline __attribute__((always_inline)) void b_hit(bend_t *s, int32_t x)
{
    int32_t ax;
    s->hage++;
    if (s->hw & 3u)                                     /* (every 4th sample: the onset filters at 4x their step) */
        return;
    ax = (x < 0 ? -x : x) << 8;
    s->ef += ((ax - s->ef) >> 8) * 2620 >> 8;
    s->es += ((ax - s->es) >> 8) * 132 >> 8;
    if (s->armed && s->ef > s->es + (s->es >> 1) + (s->es >> 4) + (s->es >> 5) + 83886) {
        s->armed = 0;
        s->hit = s->hw;
        s->hage = 0;
        s->hpk = 0;
        s->hit_ok = 1;
    } else if (s->ef < s->es + (s->es >> 4) + (s->es >> 5)) {
        s->armed = 1;
    }
    if (s->hit_ok && s->hage < 2205u && s->ef > s->hpk)
        s->hpk = s->ef;
}
/* the hit to replay need samples of (written already, still in the history), or 0 */
static inline __attribute__((always_inline)) int b_use_hit(const bend_t *s, uint32_t need)
{
    uint32_t age = s->hage;
    return s->hit_ok && age >= need && age + 4u <= BH_LIM && s->ef < (s->hpk >> 2);
}

/* m samples of the bend into y (x the input, clamped); within one 16th */
OW_RA static void b_seg(bend_t *s, uint32_t k, const int32_t *x, int32_t *y, uint32_t m, int32_t a)
{
    uint8_t *H = (uint8_t *)(void *)sl_buf[k];
    int16_t *F = sl_buf[k];
    uint32_t j, step = s->base < 32u ? 32u : s->base;
    switch (s->mode) {
    case B_ADDR: {
        uint32_t nb = 1u + (((uint32_t)a * 6u) >> 15);
        for (j = 0; j < m; j++) {
            uint32_t w = s->hw, off = w & 8191u, o2 = off & (8191u >> nb), d;
            if (a > 18022)
                o2 ^= 1u << (4u + ((w >> 14) & 3u));
            d = 8192u + off - o2;
            h_put(s, H, x[j]);
            y[j] = h_back(s, H, (d > BH_MAXD ? BH_MAXD : d) + 1u);
        }
        break;
    }
    case B_DATA: {
        uint32_t nbits = 1u + (((uint32_t)a * 131u) >> 15), thr = (uint32_t)a * 1311u;
        for (j = 0; j < m; j++) {
            int32_t q = ((clamp(x[j], -32768, 32768) * 127 + 16384) >> 15) & 255, v;
            q |= 1 << 6;
            if (nbits > 1u)
                q &= ~(1 << 2);
            if (nbits > 2u)
                q |= 1 << 4;
            if (nbits > 3u)
                q &= ~(1 << 1);
            if (b_rnd(s) < thr)
                q ^= 32;
            if (q > 127)
                q -= 256;
            v = q << 8;
            s->dc += (((v << 8) - s->dc) >> 8) * 131 >> 8;
            y[j] = b_mul(v - (s->dc >> 8), 14746);
        }
        break;
    }
    case B_CLOCK: {
        int32_t f = 1 + (int32_t)((((uint32_t)a * (uint32_t)a >> 15) * 40u) >> 15);
        for (j = 0; j < m; j++) {
            if (s->cnt <= 0) {
                s->hold = x[j];
                s->cnt = f * (218 + (int32_t)(((b_rnd(s) >> 24) * 77u) >> 8));
            }
            s->cnt -= 256;
            y[j] = s->hold;
        }
        break;
    }
    case B_LATCH: {
        int32_t rf = b_rf(s->llen);
        for (j = 0; j < m; j++) {
            int on = s->lleft != 0;
            if (on)
                s->lleft--;
            s->le = b_ramp(s->le, on);
            if (s->le) {                        /* the frozen slice, windowed at its loop's ends, cross-faded in */
                s->hage++;                      /* (no hits while it holds: its history waits) */
                int32_t rep = h_back(s, H, s->hw - (s->ls + s->lp));
                y[j] = b_mix(x[j], b_mul(rep, b_win(s->lp, s->llen, rf, 1)), s->le);
                if (++s->lp >= s->llen)
                    s->lp = 0;
            } else {
                b_hit(s, x[j]);
                h_put(s, H, x[j]);
                y[j] = x[j];
            }
        }
        break;
    }
    case B_REV: {
        uint32_t c = step * 2u, mm = (uint32_t)a * 3u >> 1;
        int32_t mix = (int32_t)(mm > 32768u ? 32768u : mm);
        int32_t rf;
        while (c * 2u > BH_LIM && c > 64u)
            c >>= 1;
        rf = b_rf(c);
        for (j = 0; j < m; j++) {
            int32_t rv;
            b_hit(s, x[j]);
            h_put(s, H, x[j]);
            rv = b_mul(s->rhit && s->hw - (s->rbase - s->rph) + 4u <= BH_LIM ? h_back(s, H, s->hw - (s->rbase - s->rph))
                                                                               : h_back(s, H, 2u * s->rph + 2u),
                       b_win(s->rph, c, rf, 1));   /* (a chunk faded at its ends; a hit's: read back from its end) */
            if (++s->rph >= c)
                s->rph = 0;
            y[j] = x[j] + b_mul(rv - x[j], mix);
        }
        break;
    }
    case B_STUT: {
        int32_t rf = b_rf(s->llen);
        for (j = 0; j < m; j++) {
            int on = s->lleft != 0;
            if (on)
                s->lleft--;
            s->le = b_ramp(s->le, on);
            if (s->le && s->sc >= s->llen) {    /* the repeats: windowed at both ends */
                int32_t rep = h_back(s, H, s->hw - (s->ls + s->lp));
                y[j] = b_mix(x[j], b_mul(rep, b_win(s->lp, s->llen, rf, 1)), s->le);
            } else if (s->le) {                 /* the first pass: live, recorded, faded at its end */
                b_hit(s, x[j]);
                h_put(s, H, x[j]);
                y[j] = b_mix(x[j], b_mul(x[j], b_win(s->lp, s->llen, rf, 0)), s->le);
            } else {
                b_hit(s, x[j]);
                h_put(s, H, x[j]);
                y[j] = x[j];
            }
            if (s->le) {
                if (++s->lp >= s->llen)
                    s->lp = 0;
                s->sc++;
            }
        }
        break;
    }
    case B_WOB:
        for (j = 0; j < m; j++) {
            uint32_t w = s->w + j, di;
            int32_t wa, d, b0, b1;
            F[w & (BF_N - 1u)] = (int16_t)clamp(x[j] >> 1, -32767, 32767);
            if (!(w & 255u)) {
                s->wt += (int32_t)((((int32_t)(b_rnd(s) >> 16) - 32768) * 22938) >> 8);   /* (r - .5) * .35, Q24 */
                s->wt -= (s->wt >> 5) - (s->wt >> 10) + (s->wt >> 12);                   /* * .97 */
            }
            s->wv += ((s->wt - s->wv) >> 8) * 33 >> 8;
            wa = (((s->wv < 0 ? -s->wv : s->wv) >> 10) * (a >> 1)) >> 12;              /* |wv| * a, Q16 */
            d = 17340621 + wa * 1323;                                                   /* 44100 (.006 + .03 ..), Q16 */
            if (d > (4000 << 16))
                d = 4000 << 16;
            di = (uint32_t)d >> 16;
            b0 = F[(w - di) & (BF_N - 1u)];
            b1 = F[(w - di - 1u) & (BF_N - 1u)];
            y[j] = (b0 + ((((b1 - b0) >> 2) * (int32_t)((d & 0xFFFF) >> 1)) >> 13)) * 2;
        }
        break;
    case B_DROP: {
        uint32_t thr = (uint32_t)a * 1573u;
        for (j = 0; j < m; j++) {
            uint32_t w = s->w + j;
            if (!s->dleft && !(w & 63u) && b_rnd(s) < thr) {
                s->dleft = 264u + (((b_rnd(s) >> 16) * 3087u) >> 16);
                s->d97 = s->dleft;
                while (s->d97 >= 97u)
                    s->d97 -= 97u;
            }
            if (s->dleft) {
                s->dleft--;
                s->d97 = s->d97 ? s->d97 - 1u : 96u;
                y[j] = (!s->d97 && b_rnd(s) < 1288490189u) ? (((int32_t)(b_rnd(s) >> 16) - 32768) >> 3) : 0;
            } else {
                y[j] = x[j];
            }
        }
        break;
    }
    case B_XTALK: {
        int32_t dry = 32768 - a, wet = (a * 45875) >> 15;
        for (j = 0; j < m; j++) {
            s->ph += s->inc;
            y[j] = b_mul(x[j], dry) + b_mul(b_mul(x[j], SINE[s->ph >> 22]), wet);
        }
        break;
    }
    case B_OCT: {
        int32_t lim = (int32_t)((step * 2u < BH_LIM ? step * 2u : BH_LIM) << 16);
        int32_t rst = (int32_t)((step < BH_LIM / 2u ? step : BH_LIM / 2u) << 16);
        for (j = 0; j < m; j++) {
            b_hit(s, x[j]);
            h_put(s, H, x[j]);
            s->oe = b_ramp(s->oe, s->rr != 0);
            if (!s->oe) {
                y[j] = x[j];
                continue;
            }
            s->rd += s->orr == 1 ? -65536 : 32768;
            s->os++;
            if (s->rd < 65536 || s->rd > lim) {
                s->rd = rst;
                s->os = 0;
            }
            {
                uint32_t di = (uint32_t)s->rd >> 16;
                int32_t b0 = h_back(s, H, di), b1 = h_back(s, H, di + 1u), sh, rem, wn;
                sh = b0 + ((((b1 - b0) >> 3) * (int32_t)((s->rd & 0xFFFF) >> 1)) >> 12);
                rem = s->orr == 1 ? (s->rd >> 16) - 1 : ((lim - s->rd) >> 16) * 2;   /* to the next jump, */
                if ((int32_t)(s->len - s->pos - j) < rem)
                    rem = (int32_t)(s->len - s->pos - j);                         /* .. or the 16th's end */
                wn = clamp((int32_t)s->os * (32768 / B_F), 0, 32768);
                if (rem * (32768 / B_F) < wn)
                    wn = rem < 0 ? 0 : rem * (32768 / B_F);
                y[j] = b_mix(x[j], b_mul(sh, wn), s->oe);
            }
        }
        break;
    }
    case B_HOWL: {
        int32_t fbg = 22938 + ((a * 9175) >> 15);
        for (j = 0; j < m; j++) {
            uint32_t w = s->w + j;
            int32_t v = softclip(x[j] + b_mul(F[(w - s->hd) & (BL_N - 1u)], fbg));
            F[w & (BL_N - 1u)] = (int16_t)v;
            y[j] = (x[j] >> 1) + b_mul(v, 19661);
        }
        break;
    }
    case B_ROT: {
        uint32_t inc = (uint32_t)a * (uint32_t)a / 11025u + (((uint32_t)a * 8116u) >> 15);
        for (j = 0; j < m; j++) {
            int32_t v, sh;
            uint32_t r12, bits;
            if (b_onset(s, x[j]))
                s->rot = 0;
            s->rot += inc;
            if (s->rot > (1u << 30))
                s->rot = 1u << 30;
            r12 = (s->rot >> 15) * 12u;
            bits = 14u - ((r12 + 16384u) >> 15);
            if (bits < 2u)
                bits = 2u;
            sh = 16 - (int32_t)bits;
            v = ((x[j] + (1 << (sh - 1))) >> sh) << sh;
            if (b_rnd(s) < (s->rot >> 10) * 123u)
                v = -v;
            if (b_rnd(s) < ((s->rot >> 15) * (s->rot >> 15) >> 6))
                v += (((int32_t)(b_rnd(s) >> 16) - 32768) * 19661) >> 16;
            y[j] = v;
        }
        break;
    }
    case B_LOCK: {
        int16_t *snip = F + BL_N;
        for (j = 0; j < m; j++) {
            uint32_t w = s->w + j;
            F[w & (BL_N - 1u)] = (int16_t)clamp(x[j] >> 1, -32767, 32767);
            if (b_onset(s, x[j])) {
                if (s->snl && b_rnd(s) < (uint32_t)a << 17) {
                    s->lock = 1;
                } else {
                    s->lock = 0;
                    s->cap = w + BK_CAP;
                }
            }
            if (w == s->cap) {
                uint32_t i;
                s->snl = BK_SNIP;
                for (i = 0; i < BK_SNIP; i++)
                    snip[i] = F[(w - BK_SNIP + i) & (BL_N - 1u)];
            }
            if (s->lock && s->snl) {
                int32_t e = (s->ef >> 8) * 3;
                if (++s->sp >= s->snl)
                    s->sp = 0;
                y[j] = (snip[s->sp] * (e > 49152 ? 49152 : e)) >> 14;
            } else {
                y[j] = x[j];
            }
        }
        break;
    }
    case B_BLEED: {
        const int32_t *nx = bend_raw[bend_par ^ 1u][(k + 1u) % NTRK];
        int32_t amt = (a * 29491) >> 15;     /* .9 */
        for (j = 0; j < m; j++) {
            int32_t u = clamp(nx[j], -131071, 131071), h;      /* (two one-pole high-passes, ~600 Hz; Q8 states) */
            s->hp1 += ((((u << 8) - s->hp1) >> 7) * 2684) >> 8;
            h = u - ((s->hp1 + 128) >> 8);
            s->hp2 += ((((h << 8) - s->hp2) >> 7) * 2684) >> 8;
            y[j] = x[j] + b_mul(h - ((s->hp2 + 128) >> 8), amt);
        }
        break;
    }
    default:
        for (j = 0; j < m; j++)
            y[j] = x[j];
        break;
    }
    s->w += m;
}

/* the bend on the track's block b (sd: SPREAD's side signal or 0, made mono while bent); fx.c */
OW_RA static __attribute__((noinline)) void bend_track(track_t *t, int32_t *b, int32_t *sd, uint32_t n)
{
    uint32_t k = (uint32_t)(t - trk) % NTRK, i = 0, j;
    bend_t *s = &bd[k];
    int32_t *raw = bend_raw[bend_par][k], x[CTL], y[CTL];
    const track_t *src = bend_src(t);   /* (PERFORM's CIRCUIT key held: another track's circuit) */
    uint32_t want = bend_id(t) % B_COUNT;
    int32_t a = src->p[P_SLDEPTH] * 258, tg;
    int on;
    for (j = 0; j < n; j++) {
        raw[j] = b[j];
        x[j] = clamp(b[j], -131071, 131071);
        if (b[j])
            s->quiet = 0;
    }
    s->quiet += n;
    if (want == B_SHUF)
        want = B_CLEAN;                 /* (the sequencer's) */
    if (want != s->mode && !s->g) {     /* faded out: the new bend from scratch */
        s->mode = (uint8_t)want;
        bend_reset(s, k);
    }
    on = s->mode != B_CLEAN && !(sl_lent && ((B_HIST >> s->mode) & 1u));
    /* MIX (ow_ui.c: P_SLRATE the dry share, 0 = fully bent): the stage's level glides to it (B_FADE, 10 ms) */
    tg = want == s->mode && on ? (src->p[P_SLRATE] > 0 ? (127 - clamp(src->p[P_SLRATE], 0, 127)) * 258 : 32768) : 0;
    if (!s->g && !tg) {                 /* nothing to do: the 16ths run on */
        while (i < n) {
            uint32_t m;
            if (s->pos >= s->len)
                b_step(t, s, a);
            m = s->len - s->pos;
            if (m > n - i)
                m = n - i;
            s->pos += m;
            s->w += m;
            i += m;
        }
        return;
    }
    while (i < n) {
        uint32_t m;
        if (s->pos >= s->len)
            b_step(t, s, a);
        m = s->len - s->pos;
        if (m > n - i)
            m = n - i;
        if (on && !(s->quiet > n && ((B_GATE >> s->mode) & 1u)) && !(s->mode == B_HOWL && s->quiet > B_HOWL_GATE))
            b_seg(s, k, x + i, y + i, m, a);    /* (a silent block in: these bends make none of their own noise) */
        else
            for (j = 0; j < m; j++)
                y[i + j] = x[i + j];
        s->pos += m;
        i += m;
    }
    {
        int32_t nz = 0;
        for (j = 0; j < n; j++) {
            s->g += s->g < tg ? B_FADE : s->g > tg ? -B_FADE : 0;
            s->g = clamp(s->g, 0, 32768);
            b[j] = x[j] + b_mul(y[j] - x[j], s->g);
            nz |= b[j];
            if (sd)
                sd[j] = b_mul(sd[j], 32768 - s->g);
        }
        bd_oq[k] = nz ? 0u : bd_oq[k] + n;
    }
}

/* a silent track: its 16ths run on, BLEED gets silence from it */
OW_RA static void bend_idle(track_t *t, uint32_t n)
{
    uint32_t k = (uint32_t)(t - trk) % NTRK, i;
    bend_t *s = &bd[k];
    int32_t *raw = bend_raw[bend_par][k];
    for (i = 0; i < n; i++)
        raw[i] = 0;
    s->quiet += n;
    s->hw += n;                                         /* (Dec 10: the history's clock and the hit's age run on, as if the
                                                         * silence were written: idle only after a second of it, so the
                                                         * history, 0.37 s, holds silence anyway; ADDRESS reads by hw) */
    s->hage += n;
    i = 0;
    while (i < n) {
        uint32_t m;
        if (s->pos >= s->len)
            b_step(t, s, bend_src(t)->p[P_SLDEPTH] * 258);
        m = s->len - s->pos;
        if (m > n - i)
            m = n - i;
        s->pos += m;
        s->w += m;
        i += m;
    }
}

/* a silent part must still be rendered: a bend is fading, or sounds on (its loops and tails; BLEED: the next track) */
OW_RA static int bend_busy(const track_t *t)
{
    const bend_t *s = &bd[(uint32_t)(t - trk) % NTRK];
    uint32_t want = bend_id(t) % B_COUNT;
    if (want == B_BLEED)
        return 1;
    if (s->g)                                           /* (Dec 10: a bend set, but silent in and out a second: idle) */
        return s->quiet < FS || (want != B_CLEAN && bd_oq[(uint32_t)(t - trk) % NTRK] < FS);
    return 0;
}
