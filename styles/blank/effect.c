/* SPDX-License-Identifier: GPL-3.0-only */
/* The blank style's effect pack: the smallest one that keeps every rule of firmware/src/effect_slot.h. Start a new pack
 * from this file: add a name (style.h STYLE_EFFECT_NAMES), its words (FX_INFO) and a case in fx_seg.
 *   PULSE   the level opens on every 16th and falls, AMOUNT how far
 *   CRUSH   fewer samples and fewer bits
 *   SLAP    one short echo, feeding back with AMOUNT (the slot's buffer: 4096 samples, 93 ms) */
enum { FX_CLEAN, FX_PULSE, FX_CRUSH, FX_SLAP, FX_COUNT };
#define FX_FADE 75                      /* the stage's fade, Q15 a sample: 10 ms */
typedef struct {
    uint32_t pos, len;                  /* the 16th: samples into it, its length (swung) */
    uint8_t idx, mode;                  /* the 16th, 0..15; the effect the state belongs to */
    int32_t g;                          /* the stage's level, Q15 */
    uint32_t quiet, oq;                 /* samples since the input, and the output, last sounded */
    uint32_t w;                         /* SLAP: the buffer's place */
    int32_t hold, cnt, env;             /* CRUSH; PULSE's level, Q15 */
} fx_t;
static fx_t fxs[NTRK] __attribute__((section(".pool")));
static const char *const FX_INFO[FX_COUNT] = {"the sound as it is", "pulses on the beat", "fewer bits", "a short echo"};

OW_RA static void fx_reset(uint32_t k)
{
    fx_t *s = &fxs[k];
    uint32_t i;
    if (!sl_lent)
        for (i = 0; i < SL_LEN; i++)
            sl_buf[k][i] = 0;
    s->w = 0;
    s->hold = s->cnt = 0;
    s->env = 32768;
}
static void fx_drop(void) { uint32_t k; for (k = 0; k < NTRK; k++) SK_FAR(fx_reset)(k); }
static void fx_start(void) { uint32_t k; for (k = 0; k < NTRK; k++) { fxs[k].idx = 15; fxs[k].pos = fxs[k].len = 0; } }

/* up to n samples, to the 16th's end; a new 16th begins when the last is over */
static inline __attribute__((always_inline)) uint32_t fx_clock(const track_t *t, fx_t *s, uint32_t n)
{
    uint32_t m;
    if (s->pos >= s->len) {
        s->idx = (uint8_t)((s->idx + 1u) & 15u);
        s->len = swing_step_len(t, (uint32_t)FS * 60u / (uint32_t)song.g[G_BPM] / 4u, s->idx);
        s->pos = 0;
    }
    m = s->len - s->pos < n ? s->len - s->pos : n;
    s->pos += m;
    return m;
}

/* m samples of the effect, x -> y, within one 16th that is p samples old; a: AMOUNT, Q15 */
OW_RA static void fx_seg(fx_t *s, uint32_t k, const int32_t *x, int32_t *y, uint32_t m, uint32_t p, int32_t a)
{
    uint32_t j;
    switch (s->mode) {
    case FX_PULSE:
        for (j = 0; j < m; j++) {
            int32_t tg = p + j < 1500u ? 32768 : 32768 - a;     /* (open 34 ms, then down) */
            s->env += (tg - s->env) >> (tg > s->env ? 6 : 10);
            y[j] = ((x[j] >> 2) * (s->env >> 2)) >> 11;
        }
        break;
    case FX_CRUSH: {
        int32_t every = 1 + (a * 15 >> 15), sh = 3 + (a * 8 >> 15);
        for (j = 0; j < m; j++) {
            if (--s->cnt <= 0) {
                s->cnt = every;
                s->hold = x[j] < 0 ? -(int32_t)(((uint32_t)-x[j] >> sh) << sh) : (int32_t)(((uint32_t)x[j] >> sh) << sh);
                                                                /* (toward 0: silence stays silence) */
            }
            y[j] = s->hold;
        }
        break;
    }
    case FX_SLAP:
        for (j = 0; j < m; j++) {
            int32_t d = sl_buf[k][s->w & (SL_LEN - 1u)] * 4;
            y[j] = x[j] + d / 8 * (a >> 2) / 1024;                   /* (toward 0, so the echo dies out) */
            d = x[j] / 2 + d / 8 * (a >> 2) / 2048;
            sl_buf[k][s->w++ & (SL_LEN - 1u)] = (int16_t)clamp(d / 4, -32767, 32767);
        }
        break;
    default:
        for (j = 0; j < m; j++)
            y[j] = x[j];
    }
}

OW_RA static __attribute__((noinline)) void fx_track(track_t *t, int32_t *b, int32_t *sd, uint32_t n)
{
    uint32_t k = (uint32_t)(t - trk) % NTRK, i, j;
    fx_t *s = &fxs[k];
    const track_t *src = bend_src(t);                           /* (PERFORM's key held: another track's effect) */
    uint32_t want = bend_id(t) % FX_COUNT;
    int32_t a = src->p[P_SLDEPTH] * 258, tg, nz = 0, x[CTL], y[CTL];
    for (j = 0; j < n; j++)
        if (b[j])
            s->quiet = 0;
    s->quiet += n;
    if (want != s->mode && !s->g) {                             /* faded out: the new effect from scratch */
        s->mode = (uint8_t)want;
        SK_FAR(fx_reset)(k);
    }
    tg = want == s->mode && want != FX_CLEAN && !(want == FX_SLAP && sl_lent) ? (127 - clamp(src->p[P_SLRATE], 0, 127)) * 258 : 0;
    if (!s->g && !tg) {                                         /* CLEAN: the signal is not touched */
        for (i = 0; i < n;)
            i += fx_clock(t, s, n - i);
        return;
    }
    for (i = 0; i < n;) {
        uint32_t m = fx_clock(t, s, n - i);
        for (j = i; j < i + m; j++)
            x[j] = clamp(b[j], -131071, 131071);
        if (s->mode == FX_SLAP && sl_lent)
            for (j = i; j < i + m; j++)
                y[j] = x[j];
        else
            fx_seg(s, k, x + i, y + i, m, s->pos - m, a);
        i += m;
    }
    for (j = 0; j < n; j++) {
        int32_t d = tg - s->g;
        s->g += clamp(d, -FX_FADE, FX_FADE);
        b[j] = x[j] + (((y[j] - x[j]) >> 3) * (s->g >> 3) >> 9);
        nz |= b[j];
        if (sd)
            sd[j] = ((sd[j] >> 3) * ((32768 - s->g) >> 3)) >> 9;
    }
    s->oq = nz ? 0u : s->oq + n;
}
OW_RA static void fx_idle(track_t *t, uint32_t n)
{
    fx_t *s = &fxs[(uint32_t)(t - trk) % NTRK];
    uint32_t i;
    s->quiet += n;
    for (i = 0; i < n;)
        i += fx_clock(t, s, n - i);
}
/* rendered on while it fades, or until its input and output have both been silent a second */
OW_RA static int fx_busy(const track_t *t)
{
    const fx_t *s = &fxs[(uint32_t)(t - trk) % NTRK];
    return s->g && (s->quiet < FS || s->oq < FS);
}

/* the pack (effect_slot.h): what the firmware calls */
#define CE_COUNT FX_COUNT
#define CE_INFO FX_INFO
#define CE_SHUFFLE CE_NONE
#define ce_track fx_track
#define ce_idle fx_idle
#define ce_busy fx_busy
#define ce_block() ((void)0)
#define ce_start fx_start
#define ce_drop fx_drop
#define ce_step(k) (fxs[k].idx)
#define ce_reset(k) SK_FAR(fx_reset)(k)   /* (in RAM: through a pointer) */
