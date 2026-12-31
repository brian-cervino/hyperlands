/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Effects: per-track DIST and INSERT (1.5), then sends into three
 * shared buses (chorus, tempo delay, reverb). Mono buses, stereo dry mix. */
#ifndef OW_DLY_HALF
#define OW_DLY_HALF FM1SK_UI      /* (Hyperlands, Dec 16, for song mode's 64 bars: the delay line at half
                                   * the sample rate: the same 1.49 s in half the memory, the repeats darker above ~10 kHz) */
#endif
#define DLY_SPAN 65536u          /* the longest delay, in samples at 44.1 kHz: 1.49 s: 1/4 from 41 BPM, 1/4D from 61, 1/2 from 81 */
#define DLY_LEN (OW_DLY_HALF ? 32768u : 65536u)   /* the line, in its own samples (half rate: 22.05 kHz) */
#define CHO_LEN 2048u
static int16_t dly_buf[DLY_LEN] __attribute__((section(".pool")));
static int16_t cho_buf[CHO_LEN] __attribute__((section(".pool")));
#if !FM1SK_REVERB
static const uint16_t REV_COMB[4] = {1116, 1188, 1277, 1356};
static const uint16_t REV_AP[2] = {556, 441};
static int16_t rev_comb[1116 + 1188 + 1277 + 1356] __attribute__((section(".pool")));
static union {                          /* ROOM's allpasses; SPRING's allpass chain (int32: no clamps) */
    int16_t ap[556 + 441];
    int32_t sp[(556 + 441) / 2];
} rev_u __attribute__((section(".pool")));
#define rev_ap (rev_u.ap)
#endif
static struct {
    uint32_t dly_w, cho_w, cho_ph;
    int32_t dly_lp;
    uint16_t comb_i[4], ap_i[2];
    int32_t comb_lp[4];
    uint8_t rtype;                       /* the reverb model running (G_RTYPE: 0 ROOM, 1 SPRING, 2 HALL) */
    uint16_t sp_w;                       /* SPRING: the loop's write index (SP_MASK) */
    int32_t sp_lp, sp_hp, sp_he, sp_size;   /* .. its loop low-pass, low cut (and its remainder), the loop
                                             * length (Q8, glides) */
    uint32_t sp_ph;                      /* .. the output tap's wobble */
    int32_t dly_lp2, dub_lp;             /* FM-1 SK: PING-PONG's second line's low-pass, DUB's thinning */
    uint32_t tp_ph, tp_ph2;              /* .. TAPE's wow and flutter */
    int32_t dly_ip, dly_xa, dly_xb;      /* (Dec 16, half rate) the last input; the line's last outputs (left, right) */
    uint8_t dly_par;                     /* .. 0: a new sample of the line this time, 1: between two */
} fx;
/* FM-1 SK (Nov 30): the delay's and the chorus's TYPE (FX SETUP, ow_ui.c), in the two inert
 * globals (G_DRLVL: DELAY TYPE MONO PING-PONG TAPE DUB; G_DRREV: CHORUS TYPE CHORUS WIDE FLANGE; 0 = as before). The
 * stereo ones leave their left - right in fx_side, which mix_block adds to the left and takes from the right */
#define G_DTYPE G_DRLVL
#define G_CTYPE G_DRREV
#define DLY_HALF (DLY_LEN / 2u)          /* PING-PONG: the line split in two (0.74 s each) */
static int32_t fx_side[CTL];
static uint8_t fx_side_on;

#if !FM1SK_REVERB
/* SPRING (G_RTYPE 1): one spring of a spring tank, mono like the other buses, in the ROOM's own buffers (no
 * RAM of its own): the input and the loop's return -> a low cut (~110 Hz: a spring carries little bass) ->
 * SP_N stretched first-order allpasses, (a + z^-4) / (1 + a z^-4) (after Valimaki, Parker and Abel: below
 * fs / 8 = 5.5 kHz the group delay rises with frequency, the chirp; each pass round the loop adds more of
 * it: the "boing", the drips) -> the loop's delay line (rev_comb, SP_LEN) -> back through a one-pole
 * low-pass (DAMP) and the decay gain (SIZE). The output: the spring's far end, half way along the loop
 * (the first sound 15 .. 30 ms after the send: the tank's own pre-delay; a slow wobble of a sample or two
 * on it), plus a second, quieter pickup at three quarters (a shorter spring beside it: denser). SIZE sets
 * the loop's length (30 .. 60 ms) and its decay; DAMP the loop's low-pass. The allpasses' states: 4
 * samples each (int32), in rev_ap's memory. Changing the model fades the old one's block out and clears both buffers. */
#define SP_LEN 4096u                     /* the loop's line in rev_comb (4937 samples) */
#define SP_MASK (SP_LEN - 1u)
#define SP_N 10u                         /* allpass stages */
#define SP_A 2867                        /* their coefficient, Q12 (0.7: Q12 keeps (x - o) * a in 32 bits up to
                                          * |x - o| < 749000, far past any peak the chain reaches) */
_Static_assert(sizeof rev_comb / 2u >= SP_LEN && sizeof rev_u.sp / 4u >= 4u * (SP_N + 1u), "SPRING in ROOM's buffers");

/* HALL (G_RTYPE 2, 1.2): a smooth, dense, stereo reverb, again in ROOM's buffers (its few states and one block
 * of work in the pool, no .bss). ROOM's 4 combs each ring on their own (the metallic tone); here every echo
 * goes round 8 lines that all feed each other, and they run at half the rate (22.05 kHz: the same memory holds
 * twice the time, so twice the resonances, at half the work; the tail stops near 10 kHz, as a hall's air
 * does). The send (every other sample of it, low-passed 1 2 1; ROOM's level) -> a low cut (~110 Hz: no boom
 * in a long tail) -> 2 allpass diffusers (rev_ap: a drum's click smeared into a burst) -> into the 8 lines
 * (rev_comb, mutually prime lengths, 21 .. 34 ms). Lines 1, 2, 4, 7 are read through slow sines (+-HL_MOD
 * samples, between samples; 0.37 or 0.74 Hz, each in its own phase): the resonances drift instead of ringing.
 * Lines 0, 3, 5, 6, read at their ends, go through a one-pole low-pass (DAMP: the mixing takes every echo
 * through them); every
 * line through its gain (from its length: all decay alike; RT60 below the damping 0.5 s at SIZE 0, 4 s at
 * 90, 9 s at 127; ~2.4 s heard at 90 with DAMP 60); then the 8 x 8 mixing: a conference matrix (Paley,
 * order 8: every line feeds the 7 others, +-1 each, none itself: no flutter at a line's own length), with
 * the send added. Stereo: left lines 0 3 4 -7, right 1 2 5 6 (sums spread over the matrix's rows); the wet
 * bus (mono) gets left + right, rev_side left - right, which mix_block adds to the left and takes from the
 * right (rev_side_mix). Back to 44.1 kHz between samples. Rounding: a loud line's gain rounds to the nearest
 * (the tail decays as it should), a quiet one's towards zero (it ends in exact silence: no limit cycle), and
 * the low-passes keep their steps' remainders (no offset). */
#define HL_NL 8u                         /* lines */
#define HL_NAP 2u                        /* diffusers */
#define HL_NC (CTL / 2u)                 /* a block at half the rate */
#define HL_MOD 8                         /* the taps' swing, samples (read 2 .. 18 samples short of the end) */
#define HL_LPM 0x69u                     /* the lines with a low-pass */
#define HL_KD(d) (32767 - (d) * 180)     /* its coefficient (Q15) for DAMP d: none at 0 .. ~1 kHz at 127 */
#define HL_LOUD 32                       /* a line this loud (two samples' sum) rounds its gain to the nearest */
#define HL_OUT 4                         /* the outputs' gain: the level of ROOM's tail */
static const uint16_t HL_LEN[HL_NL] = {467, 509, 547, 593, 631, 673, 709, 743};   /* (+1 each: the mirror) */
static const uint16_t HL_AP[HL_NAP] = {131, 307};
static const int16_t HL_APG[HL_NAP] = {11469, 10240};               /* Q14: 0.7, 0.625 */
_Static_assert(467 + 509 + 547 + 593 + 631 + 673 + 709 + 743 + HL_NL <= sizeof rev_comb / 2u &&
               131 + 307 <= sizeof rev_u.ap / 2u, "HALL in ROOM's buffers");
_Static_assert(CTL % 2u == 0u && HL_NC + 2u * HL_MOD + 2u < 467u && HL_NC <= 131u, "HALL: one wrap a block at most");
static struct {                          /* HALL's state (in the pool: no .bss) */
    uint16_t i[HL_NL], d[HL_NAP];        /* the lines' write indices, the diffusers' */
    int32_t lp[HL_NL], le[HL_NL];        /* the low-passes and their steps' remainders */
    int32_t x, m, s, hp, he;             /* the send's last sample, its low cut and that step's remainder; the
                                          * last mid and side out (half rate) */
    int16_t g[HL_NL], sz;                /* the lines' gains / sqrt(7) (Q14), for SIZE sz - 1 (0: none yet) */
    uint32_t ph;                         /* the taps' drift */
    uint8_t side;                        /* sd holds this block's stereo difference (HALL running) */
    int32_t sd[CTL];                     /* the block's left minus right (mix_block: rev_side_mix) */
    int32_t bx[HL_NC], l[HL_NC], r[HL_NC];   /* the block at half the rate: the diffused send, left, right */
    int16_t y[HL_NL][HL_NC];             /* the lines' ends, then what goes back into them */
} hl __attribute__((section(".pool")));
#define rev_side (hl.sd)
#define REV_SIDE_ON (hl.side)
#else
#include "ow_reverb.c"            /* FM-1 SK: the prototype's reverb (in ROOM / SPRING / HALL's place) */
#endif

/* DIST: low cut -> drive (1x..8x, exponential) -> asymmetric soft clip
 * (a little bias = even harmonics) -> tone low-pass that closes with drive ->
 * make-up gain (straight into tanh over the full band, it would sound like a
 * broken digital fuzz). State per part (track_t dist_*). */
OW_RA static void track_dist(track_t *t, int32_t *b, uint32_t n)
{
    int32_t d = t->p[P_DIST], i, g, k, mk, bias = 2400, b0;
    if (!d)
        return;                                         /* states kept: switching on does not click */
    g = 4096 + d * d * 2;                                /* Q12: 1x .. ~9x, gentle at first */
    k = 32000 - d * 95;                                  /* tone: transparent at low drive .. ~3 kHz, Q15 */
    mk = 30000 - d * 120;                                /* make-up */
    b0 = softclip(bias);
    for (i = 0; i < (int32_t)n; i++) {
        int32_t x = b[i], y;
        t->dist_hp += (x - t->dist_hp + 64) >> 7;           /* ~55 Hz low cut: keep the bass out of the clipper */
        x = clamp(x - t->dist_hp, -230000, 230000);         /* (x >> 2) * g fits 32 bits; the clip is flat out there */
        y = softclip((((x >> 2) * g) >> 10) + bias) - b0;   /* >> 2 first: no overflow for loud poly */
        t->dist_lp1 += mulq15(y - t->dist_lp1, k);         /* two poles: tames the fizz */
        t->dist_lp2 += mulq15(t->dist_lp1 - t->dist_lp2, k);
        b[i] = mulq15(t->dist_lp2, mk);
    }
}

/* master: peak limiter in front of the soft clipper. Fast attack (~0.1 ms),
 * ~150 ms release, threshold where tanh is still nearly linear, so chords
 * get quieter instead of crushed. */
#ifndef LIM_T
#define LIM_T 18000                    /* (host renders may try another) */
#endif
static int32_t lim_env = LIM_T;
#ifndef OW_HEAD_Q12
#define OW_HEAD_Q12 2900                        /* FM-1 SK: the master's -3 dB of headroom (host renders may try another) */
#endif
/* MENU > USB LEVEL FIXED (for #42: record over USB with the speaker turned down): the mix goes to master_out at the
 * full MASTER level, USB audio takes that (audio.c uac_tap), and only then does MASTER scale what the DAC gets
 * (usb_fixed_dac). MASTER (0, the default): MASTER before master_out, as always (USB follows the knob) */
static volatile uint8_t fx_usb_fixed;
#define MASTER_FULL 4096                /* main.c: the MASTER knob's top, Q12 */
/* the MASTER pot (ADC 0..1023, smoothed in main.c) to its level, square law: 0 .. 4088 (Q12) */
static inline uint32_t master_of_pot(uint32_t k10) { return (k10 * k10) >> 8; }
static __attribute__((noinline)) void usb_fixed_dac(int32_t *out, uint32_t n)   /* audio ISR, after uac_tap */
{
    uint32_t i;
    int32_t m = (int32_t)song.master_q12;
    for (i = 0; i < 2u * n; i++)
        out[i] = (out[i] * m) >> 12;                /* (|out| <= 32767 after the soft clip: fits) */
}
static volatile uint8_t fx_lowcut;     /* settings: 1 LOWCUT 12 dB/oct ~110 Hz, 2 BASS+ (the small speaker):
                                        * 12 dB/oct ~220 Hz plus the harmonics of the bass (spk_bass) */
static int32_t lc_l1, lc_l2, lc_r1, lc_r2, dc_l, dc_r, dce_l, dce_r;

/* DC blocker (~2 Hz), always on: a leaky integrator of the input (Q6 state) subtracted from it.
 * The >> 12 step keeps its remainder (error feedback, 0..4095) and adds it to the next one, so no
 * part of the step is lost: the state follows the input exactly, down to 0 after the sound stops.
 * (A rounded step of (x - dc) / 4096 would stop moving at |x - dc| < 2048 and leave an offset of up
 * to +-31 at the output after silence.) */
static inline int32_t dc_block(int32_t x, int32_t *dc, int32_t *err)
{
    int32_t e = x * 64 - *dc + *err, d = e >> 12;
    *err = e - d * 4096;
    *dc += d;
    return x - ((*dc + 32) >> 6);
}

static int32_t lce[4];
static inline int32_t lowcut1(int32_t x, int32_t *lc, int32_t *err, uint32_t sh)   /* x minus its one-pole low-pass */
{
    int32_t e = x - *lc + *err, d = e >> sh;
    *err = e - d * (int32_t)(1u << sh);
    *lc += d;
    return x - *lc;
}

/* BASS+: what the speaker cannot play, heard through its harmonics. The bass below ~150 Hz is clipped at its
 * own envelope (a level-following trapezoid: odd harmonics), then band-passed ~220 Hz..1 kHz and added.
 * The low-pass has 4 poles (#42: with 2, the trapezoid rebuilt the 300 .. 600 Hz of the mix itself, late,
 * and cancelled up to 6 dB of it; now under 0.5 dB) */
static int32_t sb_lp1, sb_lp2, sb_lp3, sb_lp4, sb_env, sb_h1, sb_h2, sb_hl;
static inline int32_t spk_bass(int32_t m)
{
    int32_t a, t, u;
    sb_lp1 += ((m - sb_lp1) * 692) >> 15;
    sb_lp2 += ((sb_lp1 - sb_lp2) * 692) >> 15;
    sb_lp3 += ((sb_lp2 - sb_lp3) * 692) >> 15;
    sb_lp4 += ((sb_lp3 - sb_lp4) * 692) >> 15;
    a = sb_lp4 < 0 ? -sb_lp4 : sb_lp4;
    if (a > sb_env)
        sb_env += (a - sb_env) >> 2;
    else if (sb_env > 0)
        sb_env -= (sb_env >> 11) + 1;
    t = clamp(sb_lp4 * 8, -sb_env, sb_env);
    sb_h1 += (t - sb_h1) >> 5;
    u = t - sb_h1;
    sb_h2 += (u - sb_h2) >> 5;
    u -= sb_h2;
    sb_hl += (u - sb_hl) >> 3;
    return sb_hl + (sb_hl >> 1);      /* x1.5 (#180: x3 peaked at 1.5 .. 3.5 x a full-scale kick, the limiter */
}                                     /* pulled the mix down up to 16 dB on each hit and the buzz took over) */

#if FM1SK_UI
/* (Dec 10) the master's states (master_out, spk_bass): settled when a silent block leaves them all as they were (mix_block) */
#define MS_NST 21
static struct { uint8_t ok, lc; } ms_set __attribute__((section(".pool")));
static void ms_state(int32_t *s)
{
    s[0] = dc_l; s[1] = dc_r; s[2] = dce_l; s[3] = dce_r; s[4] = lc_l1; s[5] = lc_l2; s[6] = lc_r1; s[7] = lc_r2;
    s[8] = lce[0]; s[9] = lce[1]; s[10] = lce[2]; s[11] = lce[3]; s[12] = sb_lp1; s[13] = sb_lp2; s[14] = sb_lp3;
    s[15] = sb_lp4; s[16] = sb_env; s[17] = sb_h1; s[18] = sb_h2; s[19] = sb_hl; s[20] = lim_env;
}
#endif
/* FM-1 SK (Dec 6): a track's level: its LEVEL (the mix) x its sound's own (P_SGAIN, dB: the library's balance) */
static const uint16_t SGAIN_Q12[34] = {258, 290, 325, 365, 410, 460, 516, 579, 649, 728, 817, 917, 1029, 1154, 1295, 1453,
                                       1631, 1830, 2053, 2303, 2584, 2900, 3254, 3651, 4096, 4596, 5157, 5786, 6492, 7284,
                                       8173, 9170, 10289, 11544};   /* -24 .. +9 dB */
static inline __attribute__((always_inline)) int32_t trk_lvl(const track_t *t)
{
    int32_t l = LEVEL_Q12[t->p[P_LEVEL] & 127], g = t->p[P_SGAIN];
    if (g) {
        l = (l * SGAIN_Q12[clamp(g, -24, 9) + 24]) >> 12;
        l = l > 14000 ? 14000 : l;                      /* (mix_part's pre-shift has room for this, 8 loud voices) */
    }
    return l;
}

static inline void master_out(int32_t *l, int32_t *r)
{
    int32_t al, ar, a;
    *l = dc_block(*l, &dc_l, &dce_l);
    *r = dc_block(*r, &dc_r, &dce_r);
    if (fx_lowcut) {                  /* two one-pole high-passes, error feedback as dc_block (the */
        uint32_t sh = fx_lowcut == 2u ? 5u : 6u;    /* rounded step stopped at |x - lc| < 32: an offset) */
        int32_t b = fx_lowcut == 2u ? spk_bass((*l + *r) >> 1) : 0;
        *l = lowcut1(*l, &lc_l1, &lce[0], sh);
        *l = lowcut1(*l, &lc_l2, &lce[1], sh) + b;
        *r = lowcut1(*r, &lc_r1, &lce[2], sh);
        *r = lowcut1(*r, &lc_r2, &lce[3], sh) + b;
    }
    al = *l < 0 ? -*l : *l;
    ar = *r < 0 ? -*r : *r;
    a = al > ar ? al : ar;
    if (a > lim_env)
        lim_env += (a - lim_env) >> 2;
    else if (lim_env > LIM_T)
        lim_env -= ((lim_env - LIM_T) >> 12) + 1;
    if (lim_env > LIM_T) {
        int32_t g = (int32_t)(((uint32_t)LIM_T << 15) / (uint32_t)lim_env);   /* < 32768 */
#if FM1SK_MIX
        g = (32768 + 2 * g) / 3;                        /* FM-1 SK: about 3:1 above the threshold (the clamp's gain to the
                                                         * 2/3, to first order): gentler, the soft clip after it takes the
                                                         * rare peak (2:1 let loud presets reach full scale) */
#endif
        *l = ((*l >> 4) * g) >> 11;                      /* >> 4 first: |l| may be far above Q15 */
        *r = ((*r >> 4) * g) >> 11;
    }
    *l = softclip(*l);
    *r = softclip(*r);
}

/* length of one division (N_DIV order) in samples at the song tempo */
static const uint8_t DIV_DEN[6] = {1, 2, 4, 8, 3, 6};    /* original IDs stay fixed; slow rates append */
static uint32_t midi_beat_samples;                    /* zero until an external clock has a measured tempo */
static volatile uint8_t ow_half;                      /* FM-1 SK: hold HOME's HALF held: half time (ow_ui.c) */
static volatile uint8_t ow_mout;                      /* FM-1 SK: GLO's MIDI out (ow_ui.c, from the settings each pass):
                                                       * 1 CLOCK OUT, 2 NOTES OUT off, 4 SYNC START */
static uint32_t ow_clk_acc;
static void midi_out_event(uint32_t pkt);             /* (bsp/chip/usb.c; the host tests: hostsim.c) */
static void ow_rt(uint32_t b) { midi_out_event(0x0Fu | b << 8); }   /* a system real-time byte (USB-MIDI CIN F) */
static uint32_t beat_samples(void)
{
    uint32_t bpm = song.g[G_BPM] >= 40 ? (uint32_t)song.g[G_BPM] : 120u;   /* (BPM 0 for a moment, #282: no divide by 0) */
    return (song.g[G_CLOCK] && midi_beat_samples ? midi_beat_samples : (uint32_t)FS * 60u / bpm) << (ow_half ? 1 : 0);
}
static uint32_t div_samples(uint32_t div)
{
    uint32_t quarter = beat_samples();
    return div < 6u ? quarter / DIV_DEN[div] : div < 10u ? quarter << (div - 5u) : quarter / DIV_DEN[div % 6u];
}

#include "perform.c"                                 /* the FX hold layer's effects (the master) */
#include "click.c"                                   /* the metronome's click (after the master: audio.c) */

/* the delay's TIME (params.c N_DTIME): N_DIV's ten (div_samples), then 1.5.1's dotted 1/8D 1/16D 1/4D (10, 11, 12: 3/4,
 * 3/8, 3/2 of a quarter); at most DLY_LEN - 1 samples (1.486 s): 1/4D clamps at 60 BPM and below (1/2 below 81) */
static const uint8_t DIV_DOT[3] = {2, 3, 1};           /* 3 quarters >> this */
static uint32_t delay_samples(void)
{
    uint32_t d = (uint32_t)song.g[G_DTIME];
    uint32_t s = d - 10u < 3u ? (beat_samples() * 3u) >> DIV_DOT[d - 10u] : div_samples(d);
    return s < 16u ? 16u : s >= DLY_SPAN ? DLY_SPAN - 1u : s;
}

#if !FM1SK_REVERB
/* ROOM (G_RTYPE 0): 4 damped combs + 2 allpasses (Freeverb-like, mono), added to out */
static __attribute__((noinline)) void rev_room(const int32_t *rev_in, int32_t *out, uint32_t n)
{
    uint32_t i, k;
    int32_t size = 25000 + song.g[G_RSIZE] * 50, damp = 32767 - song.g[G_RDAMP] * 200;
    for (i = 0; i < n; i++) {
        int32_t a = 0;
        int16_t *c = rev_comb;
        int32_t in = mulq15(rev_in[i], 2580);           /* 1/8 at -4 dB: level as before the allpass fix */
        for (k = 0; k < 4u; k++) {
            int32_t o = c[fx.comb_i[k]];
            fx.comb_lp[k] = o + mulq15(fx.comb_lp[k] - o, 32767 - damp);
            c[fx.comb_i[k]] = (int16_t)clamp(in + mulq15(fx.comb_lp[k], size), -32768, 32767);
            if (++fx.comb_i[k] >= REV_COMB[k])
                fx.comb_i[k] = 0;
            a += o;
            c += REV_COMB[k];
        }
        c = rev_ap;
        for (k = 0; k < 2u; k++) {
            int32_t o = c[fx.ap_i[k]];
            int32_t v = a + (o >> 1);
            c[fx.ap_i[k]] = (int16_t)clamp(v, -32768, 32767);
            a = o - a;                                  /* Freeverb: out = buf - in (o - v is a notch comb) */
            if (++fx.ap_i[k] >= REV_AP[k])
                fx.ap_i[k] = 0;
            c += REV_AP[k];
        }
        out[i] += a;
    }
}

/* SPRING (see the top), added to out */
static __attribute__((noinline)) void rev_spring(const int32_t *rev_in, int32_t *out, uint32_t n)
{
    uint32_t i, k, s = (uint32_t)song.g[G_RSIZE];
    int32_t g = 19661 + (int32_t)s * 85;                /* the loop's gain: 0.6 .. 0.93 */
    int32_t kl = 26000 - song.g[G_RDAMP] * 160;         /* its low-pass: ~9 kHz .. ~1.3 kHz */
    int32_t len = (int32_t)(1323u + ((s * 1323u) >> 7)) << 8, L, L2, L3, f, w;
    int16_t *ln = rev_comb;
    int32_t *ap = rev_u.sp;
    if (!fx.sp_size)
        fx.sp_size = len;
    fx.sp_size += clamp(len - fx.sp_size, -256, 256);   /* SIZE glides (a sample a block at most) */
    L = fx.sp_size >> 8;
    fx.sp_ph += 2u * LFO_INC[24];                       /* the wobble: a slow sine, 1.5 samples deep */
    w = (fx.sp_size >> 1) + ((osc_sine(fx.sp_ph) * 3) >> 8);   /* the far end, Q8 */
    L2 = w >> 8;
    f = w & 255;
    L3 = (L * 3) >> 2;
    for (i = 0; i < n; i++) {
        uint32_t wp = fx.sp_w, j = (wp & 3u) * (SP_N + 1u);
        int32_t x = mulq15(rev_in[i], 2580), r = ln[(wp - (uint32_t)L) & SP_MASK], p, o;
        int32_t t0 = ln[(wp - (uint32_t)L2) & SP_MASK], t1 = ln[(wp - (uint32_t)L2 - 1u) & SP_MASK];
        fx.sp_lp += mulq15(r - fx.sp_lp, kl);
        o = fx.sp_lp * g;
        x += (o + ((o >> 31) & 32767)) >> 15;           /* towards 0: a loop of floors would hold an offset */
        o = x - fx.sp_hp + fx.sp_he;                    /* the low cut, its step's remainder kept (as */
        fx.sp_he = o & 63;                              /* dc_block): no dead band to hold an offset in the loop */
        fx.sp_hp += o >> 6;
        x -= fx.sp_hp;
        p = ap[j];                                      /* the chain: ap[j + k], stage k's output 4 samples ago */
        ap[j] = x;
        for (k = 1; k <= SP_N; k++) {                   /* (lossless: bounded by the loop's input, no clamp) */
            int32_t v = (x - ap[j + k]) * SP_A;         /* towards 0, as the loop's gain: floors would feed */
            o = ap[j + k];                              /* the loop a little offset and noise for ever */
            x = ((v + ((v >> 31) & 4095)) >> 12) + p;
            p = o;
            ap[j + k] = x;
        }
        ln[wp & SP_MASK] = (int16_t)clamp(x, -32768, 32767);
        fx.sp_w = (uint16_t)(wp + 1u);
        out[i] += (t0 + (((t1 - t0) * f) >> 8)) * 4 + ln[(wp - (uint32_t)L3) & SP_MASK] * 2;
    }
}

/* HALL's helpers: m / 2^sh rounded towards zero (a product that feeds back must not floor: a loop of floors
 * holds an offset and a little noise for ever) */
static inline int32_t sh_tz(int32_t m, uint32_t sh) { return (m + ((m >> 31) & ((1 << sh) - 1))) >> sh; }
/* 2^-x, x Q16 (0 .. 16): Q15 (32768 at x = 0). 2^-x = 2^u / 2^(i + 1), u = 1 - frac(x); 2^u by a cubic (1e-4) */
static uint32_t exp2_neg(uint32_t x)
{
    uint32_t i = x >> 16, u = 32768u - ((x & 0xFFFFu) >> 1), p = 2579u;
    p = ((p * u) >> 15) + 7409u;
    p = ((p * u) >> 15) + 22780u;
    p = ((p * u) >> 15) + 32768u;
    return i < 15u ? p >> (i + 1u) : 0u;
}
/* the lines' gains for SIZE s: RT60 = 0.5 s * 2^(s / 30); a line of D samples (22.05 kHz) loses 60 dB in
 * RT60 * 22050 / D passes: g = 2^(-D * 3 log2(10) / (22050 * RT60)) = 2^(-D * 59.2 / 65536 * 2^(-s / 30)),
 * at most 0.99, over sqrt(7) (the matrix's rows have 7 entries of +-1: / sqrt(7) makes it orthogonal) */
static __attribute__((noinline)) void hall_gains(int32_t s)
{
    uint32_t q = exp2_neg((uint32_t)s * 65536u / 30u), k, g;
    for (k = 0; k < HL_NL; k++) {
        g = exp2_neg((HL_LEN[k] * 59u * q) >> 15);
        hl.g[k] = (int16_t)(((g > 32440u ? 32440u : g) * 6193u) >> 15);
    }
    hl.sz = (int16_t)(s + 1);
}

/* an allpass diffuser over x[0 .. n) from q (its next samples, no wrap): its state rounded towards zero */
static inline void hall_ap(int16_t *q, int32_t g, int32_t *x, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        int32_t y = q[i], v = x[i] + sh_tz(y * g, 14);
        q[i] = (int16_t)clamp(v, -32768, 32767);
        x[i] = y - ((v * g + 8192) >> 14);
    }
}
/* a line's end over y[0 .. n) from b (no wrap; b[n] is still the line's: its mirror at the end): between b[i]
 * and b[i + 1], f / 256 of the way (rounded to the nearest: it stays between the two), times its gain g (Q14).
 * The gain's product: rounded to the nearest while the line is loud (lo 0: the tail decays as it should; a
 * truncation would make it die early, the sooner the quieter), towards zero once it is quiet (lo 1: the last
 * steps of the tail, which then ends in exact silence) */
static inline void hall_end(const int16_t *b, int32_t f, int16_t *y, uint32_t n, int32_t g, int lo)
{
    uint32_t i;
    if (lo)
        for (i = 0; i < n; i++)
            y[i] = (int16_t)sh_tz((b[i] + (((b[i + 1u] - b[i]) * f + 128) >> 8)) * g, 14);
    else
        for (i = 0; i < n; i++)
            y[i] = (int16_t)(((b[i] + (((b[i + 1u] - b[i]) * f + 128) >> 8)) * g + 8192) >> 14);
}
/* a line's end over y[0 .. n) from b (no wrap), through the low-pass (kd, Q15; the state *lp and its step's
 * remainder *le), times its gain g (rounded as hall_end's) */
static inline void hall_end_lp(const int16_t *b, int16_t *y, uint32_t n, int32_t g, int lo, int32_t *lp, int32_t *le,
                               int32_t kd)
{
    uint32_t i;
    int32_t l = *lp, r = *le, e;
    if (lo)
        for (i = 0; i < n; i++) {
            e = (b[i] - l) * kd + r, r = e & 32767, l += e >> 15;
            y[i] = (int16_t)sh_tz(l * g, 14);
        }
    else
        for (i = 0; i < n; i++) {
            e = (b[i] - l) * kd + r, r = e & 32767, l += e >> 15;
            y[i] = (int16_t)((l * g + 8192) >> 14);
        }
    *lp = l;
    *le = r;
}
/* the block's HL_NC samples of a circular buffer of len from index d in at most two runs, no wrap inside them:
 * body with s (the run's start in the block) and k (its length); d moves on */
#define HL_RUNS(d, len, k, s, body)                                                         \
    for (s = 0; s < HL_NC; s += k) {                                                        \
        k = (len) - (d) < HL_NC - s ? (len) - (d) : HL_NC - s;                              \
        body;                                                                               \
        d = (d) + k >= (len) ? 0u : (d) + k;                                                \
    }

/* HALL (see the top): a block of the send (n = CTL samples: audio.c) -> the mid added to out, the side into
 * rev_side. At half the rate (HL_NC samples) in passes over the block, each with few states (every line is
 * longer than a block: what the lines give in this block was written before it): the send, every other
 * sample, low cut, diffusers (hl.bx); the lines' ends at their drifting taps, low-passed, scaled (hl.y); the
 * outputs and the matrix; back into the lines; the outputs back to 44.1 kHz. */
#define HL_LFO ((uint32_t)(0.37 * CTL / FS * 4294967296.0))   /* the drift: 0.37 Hz (even lines), 0.74 Hz (odd) */
static __attribute__((noinline)) void rev_hall(const int32_t *rev_in, int32_t *out, uint32_t n)
{
    int16_t *b = rev_comb, *a = rev_ap;
    uint32_t i, k, s, m, d;
    int32_t kd = HL_KD(song.g[G_RDAMP]);
    int32_t xp = hl.x, hp = hl.hp, he = hl.he, mp = hl.m, sp = hl.s;
    (void)n;
    if (hl.sz != song.g[G_RSIZE] + 1)
        hall_gains(song.g[G_RSIZE]);
    for (i = 0; i < HL_NC; i++) {
        int32_t x = (xp + 2 * rev_in[2u * i] + rev_in[2u * i + 1u]) >> 2, v;   /* every other sample, 1 2 1 */
        xp = rev_in[2u * i + 1u];
        x = mulq15(clamp(x, -262143, 262143), 2580);    /* (ROOM's level) */
        v = x - hp + he;                                /* the low cut, its step's remainder kept */
        he = v & 31;
        hp += v >> 5;
        hl.bx[i] = x - hp;
    }
    hl.x = xp, hl.hp = hp, hl.he = he;
    for (k = 0; k < HL_NAP; k++) {                      /* the diffusers */
        d = hl.d[k];
        HL_RUNS(d, HL_AP[k], m, s, hall_ap(a + d, HL_APG[k], hl.bx + s, m));
        hl.d[k] = (uint16_t)d;
        a += HL_AP[k];
    }
    hl.ph += HL_LFO;
    for (k = 0; k < HL_NL; k++) {                       /* the lines' ends */
        int32_t g = hl.g[k], f = 0, lo;
        if ((HL_LPM >> k) & 1u)
            d = hl.i[k];                                /* (low-passed: the line's end) */
        else {                                          /* (drifting: HL_MOD + 2 +- HL_MOD samples short of it) */
            uint32_t r = (uint32_t)(((HL_MOD + 2) << 8) +
                                    ((osc_sine(hl.ph * (1u + (k & 1u)) + k * 0x2C000000u) * HL_MOD) >> 7));
            f = (int32_t)(r & 255u);
            d = hl.i[k] + (r >> 8);
            d = d >= HL_LEN[k] ? d - HL_LEN[k] : d;
        }
        s = d + HL_LEN[k] / 2u;                         /* quiet? (two samples half a line apart) */
        s = s >= HL_LEN[k] ? s - HL_LEN[k] : s;
        lo = (b[d] < 0 ? -b[d] : b[d]) + (b[s] < 0 ? -b[s] : b[s]) < HL_LOUD;
        if ((HL_LPM >> k) & 1u) {
            HL_RUNS(d, HL_LEN[k], m, s, hall_end_lp(b + d, hl.y[k] + s, m, g, lo, &hl.lp[k], &hl.le[k], kd));
        } else {
            HL_RUNS(d, HL_LEN[k], m, s, hall_end(b + d, f, hl.y[k] + s, m, g, lo));
        }
        b += HL_LEN[k] + 1u;
    }
    for (i = 0; i < HL_NC; i++) {
        int32_t y0 = hl.y[0][i], y1 = hl.y[1][i], y2 = hl.y[2][i], y3 = hl.y[3][i];
        int32_t y4 = hl.y[4][i], y5 = hl.y[5][i], y6 = hl.y[6][i], y7 = hl.y[7][i], x = hl.bx[i];
        int32_t t, p0, p1, p2, p3, p4, p5, p6;
        hl.l[i] = y0 + y3 + y4 - y7;                    /* the outputs */
        hl.r[i] = y1 + y2 + y5 + y6;
        /* the matrix: C = [0 1; -1 Q], Q (7 x 7) = chi(j - i), the quadratic character mod 7 (+1 at distances
         * 1 2 4, -1 at 3 5 6): row 1 + i of Q y = 2 (the three at +1) - (the sum of the 7) + y_1+i */
        t = y1 + y2 + y3 + y4 + y5 + y6 + y7;
        p0 = y2 + y3 + y5, p1 = y3 + y4 + y6, p2 = y4 + y5 + y7, p3 = y5 + y6 + y1;
        p4 = y6 + y7 + y2, p5 = y7 + y1 + y3, p6 = y1 + y2 + y4;
        y0 += t;
        hl.y[0][i] = (int16_t)clamp(t + x, -32768, 32767);   /* (+ the send: signs spread over the rows) */
        hl.y[1][i] = (int16_t)clamp(2 * p0 + y1 - y0 + x, -32768, 32767);
        hl.y[2][i] = (int16_t)clamp(2 * p1 + y2 - y0 + x, -32768, 32767);
        hl.y[3][i] = (int16_t)clamp(2 * p2 + y3 - y0 + x, -32768, 32767);
        hl.y[4][i] = (int16_t)clamp(2 * p3 + y4 - y0 + x, -32768, 32767);
        hl.y[5][i] = (int16_t)clamp(2 * p4 + y5 - y0 + x, -32768, 32767);
        hl.y[6][i] = (int16_t)clamp(2 * p5 + y6 - y0 + x, -32768, 32767);
        hl.y[7][i] = (int16_t)clamp(2 * p6 + y7 - y0 - x, -32768, 32767);
    }
    b = rev_comb;
    for (k = 0; k < HL_NL; k++) {                       /* back into the lines (and the mirror after a wrap) */
        d = hl.i[k];
        HL_RUNS(d, HL_LEN[k], m, s, for (i = 0; i < m; i++) b[d + i] = hl.y[k][s + i]; if (!d) b[HL_LEN[k]] = b[0]);
        hl.i[k] = (uint16_t)d;
        b += HL_LEN[k] + 1u;
    }
    for (i = 0; i < HL_NC; i++) {                       /* back to 44.1 kHz, between samples */
        int32_t mm = (hl.l[i] + hl.r[i]) * HL_OUT, ss = (hl.l[i] - hl.r[i]) * HL_OUT;
        out[2u * i] += (mp + mm) >> 1;
        out[2u * i + 1u] += mm;
        rev_side[2u * i] = (sp + ss) >> 1;
        rev_side[2u * i + 1u] = ss;
        mp = mm;
        sp = ss;
    }
    hl.m = mp, hl.s = sp;
    hl.side = 1;
}

/* the reverb's buffers and states to silence (the model changed) */
static void rev_clear(void)
{
    uint32_t i;
    for (i = 0; i < sizeof rev_comb / 2u; i++)
        rev_comb[i] = 0;
    for (i = 0; i < sizeof rev_u.ap / 2u; i++)          /* (int16: 997 of them, an odd count the int32 view misses one of) */
        rev_u.ap[i] = 0;
    for (i = 0; i < 4u; i++)
        fx.comb_lp[i] = 0;
    for (i = 0; i < HL_NL; i++)
        hl.lp[i] = hl.le[i] = 0;
    fx.sp_lp = fx.sp_hp = fx.sp_he = 0;
    hl.x = hl.m = hl.s = hl.hp = hl.he = 0;
}
#endif

#if FELUCCA_CPU2
/* the dry mix and the sends, as each core adds its parts into them (after Jangada: mx[1] is the second core's,
 * mix_block), and a part's own block (b; mx[0].b also the fade of a reverb model change, after the parts) */
typedef struct { int32_t l[CTL], r[CTL], c[CTL], d[CTL], v[CTL], b[CTL]; } mixsum_t;
static mixsum_t mx[2];
#define mix_l (mx[0].l)
#define mix_r (mx[0].r)
#define send_c (mx[0].c)
#define send_d (mx[0].d)
#define send_r (mx[0].v)
#define part_buf (mx[0].b)
#define SM_DECL , mixsum_t *sm                          /* mix_part / mix_spread: the sums they add into */
#define SM_ARG(x) , (x)
#define SM(f) (sm->f)
#else
/* one core: the arrays of 1.6, the same code (SM(l) = mix_l, ...; send_c .. mix_r are declared below) */
static int32_t part_buf[CTL];                            /* a part's block (mix_part); the fade of a model change */
#define SM_DECL
#define SM_ARG(x)
#define SM(f) SM1_##f
#define SM1_l mix_l
#define SM1_r mix_r
#define SM1_c send_c
#define SM1_d send_d
#define SM1_v send_r
#define SM1_b part_buf
#endif

#if !FM1SK_REVERB
/* the model changed (to rt): the old one's block fades out (HALL's stereo difference with it), its buffers are
 * cleared, the new one starts from silence */
static __attribute__((noinline)) void rev_switch(const int32_t *rev_in, int32_t *wet, uint32_t n, int32_t rt)
{
    int32_t *t = part_buf, g = 65536, d = 65536 / (int32_t)n;
    uint32_t i;
    for (i = 0; i < n; i++)
        t[i] = 0;
    if (fx.rtype == 2u)
        rev_hall(rev_in, t, n);
    else if (fx.rtype)
        rev_spring(rev_in, t, n);
    else
        rev_room(rev_in, t, n);
    for (i = 0; i < n; i++, g -= d) {
        wet[i] += mulq16(t[i], (uint32_t)g);
        rev_side[i] = mulq16(rev_side[i], (uint32_t)g);   /* (HALL only: hl.side set) */
    }
    rev_clear();
    fx.rtype = (uint8_t)rt;
}

#endif

/* the reverb's buffers and state to silence (the host tests, between renders) */
static void __attribute__((unused)) rev_test_reset(void)
{
#if FM1SK_REVERB
    uint32_t i;
    for (i = 0; i < sizeof orb / 4u; i++)
        ((uint32_t *)(void *)&orb)[i] = 0;
    for (i = 0; i < sizeof orv / 4u; i++)
        ((uint32_t *)(void *)&orv)[i] = 0;
#else
    rev_clear();
#endif
}

/* FM-1 SK: the buses with a TYPE other than the first (fx_buses' own loop is MONO and CHORUS, as before) */
static OW_RF void fx_types(const int32_t *cho_in, const int32_t *dly_in, int32_t *wet, uint32_t n,
                                               uint32_t dl, int32_t fb, int32_t col, int32_t dmix, int32_t cdepth,
                                               uint32_t cinc, uint32_t dt, uint32_t ct)
{
    uint32_t i;
    fx_side_on = dt == 1u || ct == 1u;
#if OW_DLY_HALF
    dl = dl >> 1 > 8u ? dl >> 1 : 8u;                   /* (in the line's own samples) */
#endif
    if (dt == 1u && dl > DLY_HALF - 1u)
        dl = DLY_HALF - 1u;                             /* (PING-PONG: half the line each) */
    if (dt == 2u)
        col = col * 3 / 5;                              /* TAPE: darker */
    if (dt == 3u) {
        col >>= 1;                                      /* DUB: dark, */
        fb = fb + 6000 < 27000 ? fb + 6000 : 27000;     /* .. longer (0.82 at most) */
    }
    for (i = 0; i < n; i++) {
        int32_t y = 0, side = 0, x, r, c0, c1, f;
        uint32_t ri;
        /* the chorus: CHORUS (5..15 ms), WIDE (a second tap half a cycle apart: left and right), FLANGE (0.7..5 ms, fed back) */
        if (ct == 2u) {
            fx.cho_ph += cinc;
            r = (30 << 8) + ((osc_sine(fx.cho_ph) + 32768) * cdepth >> 10);
            ri = (uint32_t)r >> 8;
            f = r & 255;
            c0 = cho_buf[(fx.cho_w - ri) & (CHO_LEN - 1u)];
            c1 = cho_buf[(fx.cho_w - ri - 1u) & (CHO_LEN - 1u)];
            x = c0 + (((c1 - c0) * f) >> 8);
            cho_buf[fx.cho_w & (CHO_LEN - 1u)] = (int16_t)clamp((cho_in[i] >> 1) + mulq15(x, 18000), -32768, 32767);
            y += x << 1;
        } else {
            cho_buf[fx.cho_w & (CHO_LEN - 1u)] = (int16_t)clamp(cho_in[i] >> 1, -32768, 32767);
            fx.cho_ph += cinc;
            r = (400 << 8) + ((osc_sine(fx.cho_ph) + 32768) * cdepth >> 8);
            ri = (uint32_t)r >> 8;
            f = r & 255;
            c0 = cho_buf[(fx.cho_w - ri) & (CHO_LEN - 1u)];
            c1 = cho_buf[(fx.cho_w - ri - 1u) & (CHO_LEN - 1u)];
            x = c0 + (((c1 - c0) * f) >> 8);
            if (ct == 1u) {
                int32_t r2 = (400 << 8) + ((osc_sine(fx.cho_ph + 0x80000000u) + 32768) * cdepth >> 8), x2;
                uint32_t r2i = (uint32_t)r2 >> 8;
                int32_t g = r2 & 255, d0 = cho_buf[(fx.cho_w - r2i) & (CHO_LEN - 1u)];
                x2 = d0 + (((cho_buf[(fx.cho_w - r2i - 1u) & (CHO_LEN - 1u)] - d0) * g) >> 8);
                y += x + x2;
                side += x - x2;
            } else {
                y += x << 1;
            }
        }
        fx.cho_w++;
        /* the delay */
#if OW_DLY_HALF
        {   /* (Dec 16) at half the sample rate: every other sample the line takes the mean of two inputs and gives a new
             * output; between, the output is the mean of its last two (linear, half a sample late) */
            int32_t in2 = (dly_in[i] + fx.dly_ip) >> 1, oa, ob;
            fx.dly_ip = dly_in[i];
            if (!fx.dly_par) {
                if (dt == 1u) {                         /* PING-PONG: in to the left line, each line feeds the other */
                    uint32_t w = fx.dly_w & (DLY_HALF - 1u), rd = (fx.dly_w - dl) & (DLY_HALF - 1u);
                    int32_t a = dly_buf[rd], b = dly_buf[DLY_HALF + rd];
                    fx.dly_lp += mulq15(a - fx.dly_lp, col);
                    fx.dly_lp2 += mulq15(b - fx.dly_lp2, col);
                    dly_buf[w] = (int16_t)clamp((in2 >> 1) + mulq15(fx.dly_lp2, fb), -32768, 32767);
                    dly_buf[DLY_HALF + w] = (int16_t)clamp(mulq15(fx.dly_lp, fb), -32768, 32767);
                    oa = (fx.dly_xa + a) >> 1;
                    ob = (fx.dly_xb + b) >> 1;
                    fx.dly_xa = a;
                    fx.dly_xb = b;
                } else {
                    if (dt == 2u) {                     /* TAPE: the read point wanders (wow ~0.6 Hz, flutter ~7 Hz) */
                        int32_t q;
                        fx.tp_ph += 116872u;
                        fx.tp_ph2 += 1362000u;
                        q = (int32_t)(dl << 8) + ((osc_sine(fx.tp_ph) * 20 + osc_sine(fx.tp_ph2) * 5 / 2) >> 7);
                        ri = (uint32_t)q >> 8;
                        f = q & 255;
                        c0 = dly_buf[(fx.dly_w - ri) & (DLY_LEN - 1u)];
                        x = c0 + (((dly_buf[(fx.dly_w - ri - 1u) & (DLY_LEN - 1u)] - c0) * f) >> 8);
                    } else {
                        x = dly_buf[(fx.dly_w - dl) & (DLY_LEN - 1u)];
                    }
                    fx.dly_lp += mulq15(x - fx.dly_lp, col);
                    r = fx.dly_lp;
                    if (dt == 3u) {                     /* DUB: the repeats thinned (a low cut ~300 Hz) */
                        fx.dub_lp += mulq15(r - fx.dub_lp, 2740);
                        r -= fx.dub_lp;
                    }
                    dly_buf[fx.dly_w & (DLY_LEN - 1u)] = (int16_t)clamp((in2 >> 1) + mulq15(r, fb), -32768, 32767);
                    oa = (fx.dly_xa + x) >> 1;
                    ob = 0;
                    fx.dly_xa = x;
                }
                fx.dly_w++;
            } else {
                oa = fx.dly_xa;
                ob = fx.dly_xb;
            }
            fx.dly_par ^= 1u;
            if (dt == 1u) {
                y += mulq15(oa + ob, dmix);
                side += mulq15(oa - ob, dmix);
            } else {
                y += mulq15(oa << 1, dmix);
            }
        }
        wet[i] = y;
        fx_side[i] = side;
    }
}
#else   /* (the full-rate delay, as before: OW_DLY_HALF 0) */
        /* the delay */
        if (dt == 1u) {                                 /* PING-PONG: in to the left line, each line feeds the other */
            uint32_t w = fx.dly_w & (DLY_HALF - 1u), rd = (fx.dly_w - dl) & (DLY_HALF - 1u);
            int32_t a = dly_buf[rd], b = dly_buf[DLY_HALF + rd];
            fx.dly_lp += mulq15(a - fx.dly_lp, col);
            fx.dly_lp2 += mulq15(b - fx.dly_lp2, col);
            dly_buf[w] = (int16_t)clamp((dly_in[i] >> 1) + mulq15(fx.dly_lp2, fb), -32768, 32767);
            dly_buf[DLY_HALF + w] = (int16_t)clamp(mulq15(fx.dly_lp, fb), -32768, 32767);
            y += mulq15(a + b, dmix);
            side += mulq15(a - b, dmix);
        } else {
            if (dt == 2u) {                             /* TAPE: the read point wanders (wow ~0.6 Hz, flutter ~7 Hz) */
                int32_t q;
                fx.tp_ph += 58436u;
                fx.tp_ph2 += 681000u;
                q = (int32_t)(dl << 8) + ((osc_sine(fx.tp_ph) * 40 + osc_sine(fx.tp_ph2) * 5) >> 7);
                ri = (uint32_t)q >> 8;
                f = q & 255;
                c0 = dly_buf[(fx.dly_w - ri) & (DLY_LEN - 1u)];
                x = c0 + (((dly_buf[(fx.dly_w - ri - 1u) & (DLY_LEN - 1u)] - c0) * f) >> 8);
            } else {
                x = dly_buf[(fx.dly_w - dl) & (DLY_LEN - 1u)];
            }
            fx.dly_lp += mulq15(x - fx.dly_lp, col);
            r = fx.dly_lp;
            if (dt == 3u) {                             /* DUB: the repeats thinned (a low cut ~300 Hz) */
                fx.dub_lp += mulq15(r - fx.dub_lp, 1370);
                r -= fx.dub_lp;
            }
            dly_buf[fx.dly_w & (DLY_LEN - 1u)] = (int16_t)clamp((dly_in[i] >> 1) + mulq15(r, fb), -32768, 32767);
            y += mulq15(x << 1, dmix);
        }
        fx.dly_w++;
        wet[i] = y;
        fx_side[i] = side;
    }
}
#endif

#if FM1SK_UI
/* Hyperlands (Dec 9, a busy loop: the shared effects ~18 % of the time, all of it running whether a track
 * sends or not): each part sleeps while nothing is sent and its own sound has died away, and wakes at the first send.
 * Chorus and delay (one loop): asleep once their sends are 0 and their output has stayed under FX_QUIET for longer
 * than the delay's time (all the line holds would have come out by then). The reverb: once its send is 0 and its
 * output has stayed under FX_QUIET for longer than its pre-delay (186 ms) and a little: OR_QUIET blocks. Asleep: no
 * work, its output 0; its lines keep what little they hold (under FX_QUIET), so a wake sounds as if it never slept */
#define FX_QUIET 16
#define OR_QUIET 384u
static uint32_t fx_cd_q, fx_rv_q;                       /* blocks of quiet so far */
#endif
/* process the three buses for one block; sends in, wet stereo-equal out */
static OW_RF void fx_buses(const int32_t *cho_in, const int32_t *dly_in, const int32_t *rev_in, int32_t *wet,
                     uint32_t n)
{
    uint32_t i, dl = SK_FAR(delay_samples)();   /* (Dec 16: fx_buses in RAM, this in the flash) */
    int32_t fb = song.g[G_DFDBK] * 230, col = 2000 + song.g[G_DCOLOR] * 240;
    int32_t dmix = song.g[G_DMIX] * 258;
    int32_t cdepth = song.g[G_CDEPTH] * 6, rt;
    uint32_t cinc = LFO_INC[song.g[G_CRATE] & 127] / CTL;
    if (pf.ew1 && fb < THR_FB)
        fb += mulq16(THR_FB - fb, (uint32_t)pf.ew1 << 1);   /* ECHO THROW (perform.c): more feedback while held, 0.7
                                                             * at most (the loop's gain below 1: it never runs away) */
#if FM1SK_UI
    int32_t cd_in = 0;
    for (i = 0; i < n; i++)
        cd_in |= cho_in[i] | dly_in[i];
    {
        if (cd_in)
            fx_cd_q = 0;
        else if (fx_cd_q > dl / n + 4u) {               /* asleep: nothing in, its tail long gone */
            for (i = 0; i < n; i++)
                wet[i] = 0;
            fx_side_on = 0;
            goto reverb;
        }
    }
#endif
    {
        uint32_t dt = (uint32_t)song.g[G_DTYPE], ct = (uint32_t)song.g[G_CTYPE];
        dt = dt < 4u ? dt : 0u;                         /* (an old project's drum level / send there: MONO, CHORUS) */
        ct = ct < 3u ? ct : 0u;
        if (dt || ct) {
            fx_types(cho_in, dly_in, wet, n, dl, fb, col, dmix, cdepth, cinc, dt, ct);
            goto reverb;
        }
        fx_side_on = 0;
    }
    for (i = 0; i < n; i++) {
        int32_t y = 0, x, r;
        /* chorus: modulated short delay, 5..15 ms */
        cho_buf[fx.cho_w & (CHO_LEN - 1u)] = (int16_t)clamp(cho_in[i] >> 1, -32768, 32767);
        fx.cho_ph += cinc;
        r = (400 << 8) + ((osc_sine(fx.cho_ph) + 32768) * cdepth >> 8);   /* Q8 delay: read between samples */
        {
            uint32_t ri = (uint32_t)r >> 8;
            int32_t f = r & 255, c0 = cho_buf[(fx.cho_w - ri) & (CHO_LEN - 1u)];
            int32_t c1 = cho_buf[(fx.cho_w - ri - 1u) & (CHO_LEN - 1u)];
            y += (c0 + (((c1 - c0) * f) >> 8)) << 1;
        }
        fx.cho_w++;
        /* delay with a low-passed feedback */
#if OW_DLY_HALF
        {   /* (Dec 16) at half the sample rate, as fx_types' */
            int32_t in2 = (dly_in[i] + fx.dly_ip) >> 1, o;
            uint32_t dlh = dl >> 1 > 8u ? dl >> 1 : 8u;
            fx.dly_ip = dly_in[i];
            if (!fx.dly_par) {
                x = dly_buf[(fx.dly_w - dlh) & (DLY_LEN - 1u)];
                fx.dly_lp += mulq15(x - fx.dly_lp, col);
                dly_buf[fx.dly_w & (DLY_LEN - 1u)] = (int16_t)clamp((in2 >> 1) + mulq15(fx.dly_lp, fb), -32768, 32767);
                fx.dly_w++;
                o = (fx.dly_xa + x) >> 1;
                fx.dly_xa = x;
            } else
                o = fx.dly_xa;
            fx.dly_par ^= 1u;
            y += mulq15(o << 1, dmix);
        }
#else
        x = dly_buf[(fx.dly_w - dl) & (DLY_LEN - 1u)];
        fx.dly_lp += mulq15(x - fx.dly_lp, col);
        dly_buf[fx.dly_w & (DLY_LEN - 1u)] =
            (int16_t)clamp((dly_in[i] >> 1) + mulq15(fx.dly_lp, fb), -32768, 32767);
        fx.dly_w++;
        y += mulq15(x << 1, dmix);
#endif
        wet[i] = y;
    }
reverb:
#if FM1SK_UI
    {                                                   /* (chorus and delay: their output this block, for their sleep) */
        int32_t pk = cd_in;                             /* (a send this block: no quiet yet) */
        if (fx_cd_q <= dl / n + 4u) {
            for (i = 0; i < n; i++)
                pk |= wet[i] > FX_QUIET || wet[i] < -FX_QUIET;
            fx_cd_q = pk ? 0u : fx_cd_q + 1u;
        }
    }
#endif
#if FM1SK_REVERB
    (void)rt;
#if FM1SK_UI
    {
        int32_t in = 0;
        for (i = 0; i < n; i++)
            in |= rev_in[i];
        if (in)
            fx_rv_q = 0;
        if (fx_rv_q > OR_QUIET) {                       /* asleep: no send, its tail gone */
            REV_SIDE_ON = 0;
            return;
        }
        {
            int32_t before[CTL], pk = 0;
            if (!in)
                for (i = 0; i < n; i++)
                    before[i] = wet[i];
            SK_FAR(or_setup)();
            SK_FAR(ow_reverb)(rev_in, wet, n);
            if (!in) {
                for (i = 0; i < n; i++)
                    pk |= wet[i] - before[i] > FX_QUIET || wet[i] - before[i] < -FX_QUIET;
                fx_rv_q = pk ? 0u : fx_rv_q + 1u;
            }
            return;
        }
    }
#endif
    SK_FAR(or_setup)();                                 /* FM-1 SK: the reverb's settings (when they changed) */
    SK_FAR(ow_reverb)(rev_in, wet, n);                  /* .. the prototype's reverb (ow_reverb.c, in RAM) */
#else
    rt = song.g[G_RTYPE];
    rt = rt == 1 || rt == 2 ? rt : 0;
    hl.side = 0;
    if (rt != fx.rtype)
        rev_switch(rev_in, wet, n, rt);
    else if (rt == 2)
        rev_hall(rev_in, wet, n);
    else if (rt)
        rev_spring(rev_in, wet, n);
    else
        rev_room(rev_in, wet, n);
#endif
}

/* after the buses: HALL's stereo difference to the left and from the right of the dry mix (the wet bus adds the
 * same to both) */
static __attribute__((noinline)) void rev_side_mix(int32_t *l, int32_t *r, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        l[i] += rev_side[i];
        r[i] -= rev_side[i];
    }
}

/* INSERT (1.5, Discussions #78 and #177): one effect per track, after DIST and before the SLICER, with a dry / wet
 * MIX. TYPE (P_ITYPE, N_ITYPE; stored, append-only) and its three values A B C (P_IA .. P_IC, what they mean: params.c
 * ins_desc):
 *   SOFT HARD FOLD FUZZ  DRIVE (1x .. ~13x, squared), TONE (two one-pole low-passes at F_CUTOFF), LEVEL (F_DB, as the
 *                        track's LEVEL: 112 is 0 dB). A slow low cut in front (~27 Hz), a DC blocker after (FUZZ is
 *                        lopsided). SOFT tanh, HARD a flat clip at a voice's level, FOLD a triangle folder (the wave
 *                        reflected at +-16384: every fold more harmonics), FUZZ a hard top and a soft, halved bottom;
 *   CRUSH                BITS (1 .. 16, of a voice's full scale), RATE (a held sample, 689 Hz .. 44.1 kHz, INS_HOLD:
 *                        aliasing as the old samplers), LPF (two one-pole low-passes at F_CUTOFF after them, #177);
 *   PHASR                RATE (F_LFOHZ), DEPTH (the sweep around ~850 Hz: 0 still .. the whole 150 Hz .. 4.8 kHz),
 *                        FDBK (0 .. 0.7): the FX layer's four all-pass stages (perform.c PH_A), mono, per track;
 *   FLANG CHOR           RATE, DEPTH, FDBK: a 256-sample line per track (5.8 ms); FLANG swept 0.25 .. 5 ms (the FX
 *                        layer's squared triangle), feedback 0 .. 0.85; CHOR a sine around 3.2 ms (+-2.3 ms at DEPTH
 *                        127), feedback 0 .. 0.4. A DC blocker on the swept copy (a clipped loud input is lopsided).
 * The swept ones are the pedals': their wet is (dry + swept) / 2, the notches need both, so MIX 100 % is the whole
 * effect and less a lighter one. MIX (P_IMIX) blends dry and wet linearly; MIX 0 or TYPE OFF: the track bit for bit
 * as before (nothing runs). MIX glides (2.9 ms, SL_SLOPE); a TYPE change fades the old one out, clears the state,
 * fades the new one in; so does a start from MIX 0 (no stale line or filter). With SPREAD (mix_spread) the insert
 * takes the mono sum b, as DIST does; the side passes it by.
 * Order: DIST -> INSERT -> SLICER: the insert colours the sound as DIST does; the SLICER's gate (and its STUT
 * recordings) comes after, so its edges stay sharp (no flanger feedback or phaser ringing smears them) and a STUT
 * repeats the processed sound. State in the pool, per track (ins[], 580 B each); noinline, its own loops: the audio
 * ISR's inlined path gains one test per part (track_t ins_run) */
#if FM1SK_UI
enum { IT_OFF, IT_SOFT, IT_HARD, IT_FOLD, IT_FUZZ, IT_CRUSH, IT_PHASER, IT_FLANGER, IT_CHORUS, IT_RING, IT_TREM, IT_APAN, IT_DUCK,
       IT_N };
#else
enum { IT_OFF, IT_SOFT, IT_HARD, IT_FOLD, IT_FUZZ, IT_CRUSH, IT_PHASER, IT_FLANGER, IT_CHORUS, IT_N };
#endif
#define IL_LEN 256u                     /* FLANG / CHOR: the line, samples (a power of 2: masked) */
static const uint8_t INS_HOLD[16] = {64, 48, 40, 32, 24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 1};   /* CRUSH RATE */
typedef struct {
    int32_t w;                          /* the wet share now, Q15 */
    uint8_t type;                       /* the type running */
    uint8_t cnt;                        /* CRUSH: samples left of the held one */
    uint16_t wp;                        /* FLANG / CHOR: the line's next write */
    uint32_t ph;                        /* the sweep's phase */
    int32_t hp, lp1, lp2, dc, hold;     /* low cut (Q8), the two low-passes, DC blocker (Q8), CRUSH's held sample */
    int32_t px[PH_ST], py[PH_ST], fb;   /* PHASR: each stage's last input and output, the fed back */
    int16_t line[IL_LEN];               /* FLANG / CHOR, at a quarter (headroom) */
} ins_t;
static ins_t ins[NTRK] __attribute__((section(".pool")));

static inline __attribute__((always_inline)) int32_t ins_mixq(int32_t m) { return m >= 127 ? 32768 : m <= 0 ? 0 : m * 258; }   /* MIX -> Q15 */
/* the one-pole low-pass (topology-preserving) coefficient of cutoff index c, Q16: G = g / (1 + g), g = tan(pi fc / FS) */
OW_RA static int32_t ins_lpk(int32_t c)
{
    uint32_t g = SVF_G[clamp(c, 0, 127)];
    return (int32_t)((g << 16) / (4096u + g));
}
/* the drives' and CRUSH's shape of v (a voice's full scale 32768; v already through DRIVE): the curve the INSERT
 * graph draws too */
static inline __attribute__((always_inline)) int32_t ins_shape(uint32_t ty, int32_t v, uint32_t sh)
{
    switch (ty) {
    case IT_SOFT:
        return softclip(v);
    case IT_HARD:
        return clamp(v, -24000, 24000);
    case IT_FOLD: {
        int32_t u = (int32_t)((uint32_t)(v + 16384) & 0xFFFFu) - 32768;   /* a triangle of period 65536: +-16384 */
        u = 16384 - (u < 0 ? -u : u);
        return u + (u >> 1);                            /* x 1.5 (no divide) */
    }
    case IT_FUZZ:
        return v > 0 ? (v > 20000 ? 20000 : v) : softclip(v) >> 1;
    case IT_CRUSH:                                      /* sh: 16 - BITS; to the nearest step */
        return sh ? ((v + (1 << (sh - 1u))) >> sh) << sh : v;
    default:
        return v;
    }
}
static inline __attribute__((always_inline)) uint32_t ins_bits_sh(int32_t a) { return 15u - (uint32_t)(clamp(a, 0, 127) >> 3); }   /* BITS 1..16 */

#if FM1SK_UI
/* (Hyperlands, Dec 28) TONE and LEVEL are on
 * no page of ours, so every song has their defaults (96): two low-passes at 3.5 kHz and -8.5 dB. Now one low-pass,
 * INS_OPEN steps higher (96: ~11 kHz, only the fizz goes; FOLD, bright by itself, a third of
 * that), and LEVEL's place is taken by a gain for the TYPE and DRIVE that keeps the track as loud as it was without the effect (measured on drums, basses, pads and leads: tests/drive_test.c);
 * a LEVEL other than 96 still counts, from there. Songs saved before play as loud and as open as new ones */
#define INS_OPEN 24
static const uint16_t INS_MK[4][9] = {                   /* Q12, at DRIVE 0, 16 .. 128: SOFT HARD FOLD FUZZ */
    {5010, 4358, 3239, 2508, 2084, 1851, 1735, 1665, 1615},
    {4771, 4102, 3054, 2552, 2277, 2128, 2064, 2035, 2008},
    {3643, 3333, 2928, 2682, 2450, 2390, 2351, 2401, 2440},
    {6636, 5644, 4348, 3607, 3172, 2969, 2860, 2777, 2755},
};
static inline __attribute__((always_inline)) int32_t ins_level(uint32_t ty, int32_t a, int32_t lv)   /* Q12 */
{
    const uint16_t *m = INS_MK[(ty - IT_SOFT) & 3u];
    uint32_t i = (uint32_t)clamp(a, 0, 127), j = i >> 4;
    int32_t g = m[j] + (((m[j + 1u] - m[j]) * (int32_t)(i & 15u)) >> 4);
    return lv == 96 ? g : (int32_t)((uint32_t)g * LEVEL_Q12[lv & 127] / LEVEL_Q12[96]);
}
#endif
/* SOFT .. FUZZ: low cut -> DRIVE -> shape -> TONE -> LEVEL -> DC blocker; CRUSH: held sample -> bits -> LPF */
OW_RA static __attribute__((noinline)) void ins_drive(ins_t *s, const track_t *t, int32_t *b, uint32_t n, int32_t tw)
{
    uint32_t i, ty = s->type, crush = ty == IT_CRUSH, sh = ins_bits_sh(t->p[P_IA]);
    uint32_t hold = INS_HOLD[clamp(t->p[P_IB], 0, 127) >> 3];
    int32_t a = t->p[P_IA], g = 4096 + a * a * 3;       /* DRIVE, Q12: 1x .. 12.8x, gentle at first */
#if FM1SK_UI
    int32_t k = ins_lpk((crush ? t->p[P_IC] : t->p[P_IB]) + (ty == IT_FOLD ? INS_OPEN / 3 : INS_OPEN)), lvl = crush ? 4096 : ins_level(ty, a, t->p[P_IC]);
    if (ty == IT_FOLD)                                  /* (folded, it no longer adds up with the dry: more of it as MIX goes down) */
        lvl += (lvl * ((32768 - s->w) >> 8) * 3) >> 8;
#else
    int32_t k = ins_lpk(crush ? t->p[P_IC] : t->p[P_IB]), lvl = crush ? 4096 : LEVEL_Q12[t->p[P_IC] & 127];
#endif
    for (i = 0; i < n; i++) {
        int32_t x = b[i], y, v;
        s->w += clamp(tw - s->w, -SL_SLOPE, SL_SLOPE);
        if (crush) {
            if (!s->cnt) {
                s->hold = ins_shape(IT_CRUSH, clamp(x, -262144, 262143), sh);
                s->cnt = (uint8_t)hold;
            }
            s->cnt--;
            y = s->hold;
        } else {
            s->hp += ((x << 8) - s->hp) >> 8;            /* ~27 Hz low cut (Q8: no offset left by the rounding) */
            v = clamp(x - (s->hp >> 8), -230000, 230000);
            y = ins_shape(ty, ((v >> 3) * g) >> 9, 0);    /* (>> 3 first: 32 bits) */
        }
        y <<= 4;                                        /* (x16: the low cutoffs' rounding leaves no offset) */
        v = mulq16(y - s->lp1, (uint32_t)k);             /* TONE / LPF: two one-pole low-passes */
        y = v + s->lp1;
        s->lp1 = y + v;
#if !FM1SK_UI                                           /* (Hyperlands, Dec 28: one: INS_OPEN) */
        v = mulq16(y - s->lp2, (uint32_t)k);
        y = v + s->lp2;
        s->lp2 = y + v;
#endif
        y = (y + 8) >> 4;
        if (!crush) {
            y = (y * lvl) >> 12;                        /* LEVEL */
            s->dc += ((y << 8) - s->dc) >> 9;           /* DC blocker, ~14 Hz (FUZZ's lopsided halves) */
            y -= s->dc >> 8;
        }
        b[i] = pf_mix(x, y, s->w);
    }
}

/* PHASR, FLANG, CHOR: the sweep at RATE (one LFO per track), DEPTH, FDBK */
OW_RA static __attribute__((noinline)) void ins_swept(ins_t *s, const track_t *t, int32_t *b, uint32_t n, int32_t tw)
{
    uint32_t i, inc = LFO_INC[clamp(t->p[P_IA], 0, 127)] / CTL, dep = (uint32_t)clamp(t->p[P_IB], 0, 127);
    int32_t c = clamp(t->p[P_IC], 0, 127);
    if (s->type == IT_PHASER) {                         /* the coefficients a block at a time (at its middle) */
        uint32_t tr = pf_tri(s->ph + (n >> 1) * inc), q = 32768u + (uint32_t)(((int32_t)tr - 32768) * (int32_t)dep / 127);
        int32_t a = PH_A[q >> 11] + (((PH_A[(q >> 11) + 1u] - PH_A[q >> 11]) * (int32_t)(q & 2047u)) >> 11);
        int32_t fbk = c * 180;                          /* 0 .. 0.7, Q15 */
        for (i = 0; i < n; i++) {
            int32_t x = b[i], xs = clamp((x + 4) >> 3, -16383, 16383), u = xs + ((s->fb * fbk + 16384) >> 15), y = u;
            uint32_t st;
            s->w += clamp(tw - s->w, -SL_SLOPE, SL_SLOPE);
            for (st = 0; st < PH_ST; st++) {            /* y = a (u - y1) + u1 */
                y = clamp(s->px[st] + ((a * (u - s->py[st]) + 8192) >> 14), -65535, 65535);
                s->px[st] = u;
                s->py[st] = y;
                u = y;
            }
            s->fb = clamp(y, -32767, 32767);
            y <<= 2;                                    /* (y: at an eighth) */
            s->dc += ((y << 8) - s->dc) >> 9;           /* DC blocker, ~14 Hz (a clipped loud input is lopsided) */
            b[i] = pf_mix(x, (x >> 1) + y - (s->dc >> 8), s->w);   /* (dry + all-passed) / 2 */
        }
        s->ph += n * inc;
        return;
    }
    {
        int32_t chorus = s->type == IT_CHORUS, fbk = c * (chorus ? 103 : 219);   /* 0 .. 0.4 / 0 .. 0.85, Q15 */
        uint32_t dq = dep * 516u;                       /* DEPTH, Q16 */
        for (i = 0; i < n; i++, s->ph += inc) {
            int32_t x = b[i], r0, r1, v, fr;
            uint32_t d;                                 /* the delay, Q16 samples */
            s->w += clamp(tw - s->w, -SL_SLOPE, SL_SLOPE);
            if (chorus) {
                d = (uint32_t)((140 << 16) + ((osc_sine(s->ph) * (int32_t)dep * 50) >> 5));   /* 3.2 +- 2.3 ms */
            } else {
                uint32_t tr = pf_tri(s->ph), sw = (tr * tr) >> 16;   /* longer near the short end (perform.c) */
                d = (11u << 16) + 209u * (((sw >> 1) * dq) >> 15);  /* 0.25 .. 5 ms */
            }
            r0 = (int32_t)(s->wp - (d >> 16)) & (int32_t)(IL_LEN - 1u);
            r1 = (r0 - 1) & (int32_t)(IL_LEN - 1u);
            fr = (int32_t)((d >> 1) & 0x7FFFu);
            v = s->line[r0] + (((s->line[r1] - s->line[r0]) * fr) >> 15);
            s->line[s->wp] = (int16_t)clamp((x >> 2) + softclip(mulq15(v, fbk)), -32767, 32767);
            s->wp = (uint16_t)((s->wp + 1u) & (IL_LEN - 1u));
            v <<= 1;                                    /* (v: at a quarter) */
            s->dc += ((v << 8) - s->dc) >> 9;           /* DC blocker (the line's clip on a loud lopsided wave) */
            b[i] = pf_mix(x, (x >> 1) + v - (s->dc >> 8), s->w);   /* (dry + delayed) / 2 */
        }
    }
}

#if FM1SK_UI
/* Hyperlands (Dec 8): four more, each A its one value, MIX the
 * amount (the pedals' dry / wet as the others):
 *   RING  the sound times a sine at FREQ (30 Hz .. 5.3 kHz, 16 steps): metallic, bell-like, clangy;
 *   TREM  the level moved by a sine at a note value of the tempo (1/2 .. 1/32T): MIX 100 % from full to silent;
 *   APAN  the sound swept left and right at a note value (mix_part's pan, a block at a time; the sound itself as it is);
 *   DUCK  the level pulled down at every kick (any drum track's, ow_kick_gen) and let back up over RELEASE (30 .. 600
 *         ms), a sidechain pump; MIX 100 % to silence at the kick.
 * The phase: s->ph; APAN's sine for the mix: s->fb; DUCK's envelope (Q16): s->hold, the kick seen: s->cnt */
static const uint32_t INS_RING_INC[16] = {2920554, 4088776, 5841109, 8177552, 11584866, 16355105, 23072380, 32612857,
                                          46047408, 65031011, 91802760, 129575263, 182924057, 258274360, 364679892, 514796388};
static const uint16_t INS_DUCK_K[16] = {63970, 64251, 64482, 64671, 64827, 64955, 65059, 65145, 65216, 65274, 65321, 65360,
                                        65392, 65418, 65439, 65457};   /* the envelope's fall a block (32 samples), Q16 */
static const uint8_t INS_SYNC[8][2] = {{2, 1}, {1, 1}, {1, 2}, {1, 3}, {1, 4}, {1, 6}, {1, 8}, {1, 12}};   /* beats: num / den */
OW_RA static uint32_t ins_sync_inc(int32_t a)                 /* the phase step a sample for A's note value */
{
    const uint8_t *q = INS_SYNC[clamp(a, 0, 127) >> 4];
    uint32_t per = SK_FAR(beat_samples)() * q[0] / q[1];   /* (Dec 10: from RAM, through a pointer) */
    return per ? 0xFFFFFFFFu / per : 0u;
}
OW_RA static __attribute__((noinline)) void ins_mod(ins_t *s, const track_t *t, int32_t *b, uint32_t n, int32_t tw)
{
    uint32_t i, ty = s->type;
    int32_t a = clamp(t->p[P_IA], 0, 127);
    if (ty == IT_RING) {
        uint32_t inc = INS_RING_INC[a >> 3];
        for (i = 0; i < n; i++, s->ph += inc) {
            s->w += clamp(tw - s->w, -SL_SLOPE, SL_SLOPE);
            b[i] = pf_mix(b[i], ((b[i] >> 3) * osc_sine(s->ph)) >> 12, s->w);   /* (>> 3 first: 32 bits, no int64) */
        }
    } else if (ty == IT_TREM) {
        uint32_t inc = ins_sync_inc(a);
        for (i = 0; i < n; i++, s->ph += inc) {
            int32_t g = 16384 + (osc_sine(s->ph) >> 1);     /* 0 .. 1, Q15 */
            s->w += clamp(tw - s->w, -SL_SLOPE, SL_SLOPE);
            b[i] = pf_mix(b[i], ((b[i] >> 3) * g) >> 12, s->w);   /* (32 bits) */
        }
    } else if (ty == IT_APAN) {
        uint32_t inc = ins_sync_inc(a);
        for (i = 0; i < n; i++)
            s->w += clamp(tw - s->w, -SL_SLOPE, SL_SLOPE);
        s->ph += inc * n;
        s->fb = osc_sine(s->ph);                          /* (mix_part: the pan, this block) */
    } else {                                              /* DUCK */
        int32_t e0, e1;
        if (s->cnt != ow_kick_gen) {
            s->cnt = ow_kick_gen;
            s->hold = 65536;
        }
        e0 = s->hold;
        e1 = (int32_t)(((uint32_t)e0 * INS_DUCK_K[a >> 3]) >> 16);
        s->hold = e1;
        for (i = 0; i < n; i++) {
            int32_t e = e0 + (n == CTL ? (e1 - e0) * (int32_t)i / (int32_t)CTL : (e1 - e0) * (int32_t)i / (int32_t)n),
                    g = 32767 - (e >> 1);       /* 1 - env, Q15 (Dec 15: a block of CTL, the divide by a constant: a
                                                 * shift, the same result; any other n as before) */
            s->w += clamp(tw - s->w, -SL_SLOPE, SL_SLOPE);
            b[i] = pf_mix(b[i], ((b[i] >> 3) * g) >> 12, s->w);   /* (32 bits) */
        }
    }
}
#endif

#if FM1SK_UI
/* Hyperlands (Dec 9): a track's EQ, after its 4th effect, before its fader (as a
 * mixer's channel): two one-pole splits, ~150 Hz and ~5 kHz, cut the sound into LOW, MID (between them: wide, around
 * 1 kHz) and HIGH, which sum back to the sound exactly; each band's gain -12..+12 dB (P_EQL P_EQM P_EQH, core.h). All 0:
 * nothing runs. Two floats a track */
static float eq_s[NTRK][2];
static uint8_t eq_was[NTRK];                            /* (it ran for the track last block; a byte each, Dec 27: the two
                                                         * cores wrote one shared byte: a start takes the sound's level) */
static const float EQ_G[25] = {0.2512f, 0.2818f, 0.3162f, 0.3548f, 0.3981f, 0.4467f, 0.5012f, 0.5623f, 0.6310f, 0.7079f,
                               0.7943f, 0.8913f, 1.0f, 1.1220f, 1.2589f, 1.4125f, 1.5849f, 1.7783f, 1.9953f, 2.2387f,
                               2.5119f, 2.8184f, 3.1623f, 3.5481f, 3.9811f};   /* 10^(dB/20), -12..+12 */
OW_RA static __attribute__((noinline)) void track_eq(track_t *t, int32_t *b, uint32_t n)
{
    uint32_t k = (uint32_t)(t - trk) % NTRK, i;
    float *s = eq_s[k], gl = EQ_G[clamp(t->p[P_EQL], -12, 12) + 12], gm = EQ_G[clamp(t->p[P_EQM], -12, 12) + 12],
          gh = EQ_G[clamp(t->p[P_EQH], -12, 12) + 12];
    if (!eq_was[k])
        s[0] = s[1] = (float)b[0];                      /* (no step from a stale state) */
    eq_was[k] = 1;
    for (i = 0; i < n; i++) {
        float x = (float)b[i], lo, lp, y;
        s[0] += (x - s[0]) * 0.02114f;                  /* ~150 Hz */
        s[1] += (x - s[1]) * 0.5097f;                   /* ~5 kHz */
        lo = s[0];
        lp = s[1];
        y = gl * lo + gm * (lp - lo) + gh * (x - lp);
        b[i] = (int32_t)(y < -2.0e9f ? -2.0e9f : y > 2.0e9f ? 2.0e9f : y);
    }
}
#endif

#if BOARD_SMK37
/* a track's TONE (P_TONE), after its EQ. Dark: a lowpass that closes, two poles, 14 kHz .. 220 Hz. Bright: the highs above
 * 1.3 kHz up to 12 dB up, the lows under 220 Hz 5 dB down, all of it 2 dB down. 0: nothing runs. What it should be is worked
 * out by the main loop (smk_tone_poll); the sound goes there in about 20 ms, so a turn makes no steps */
static struct {
    float to[5], is[5], s1, s2;                          /* the two poles' speeds; the output's share of the sound, of pole 1, of 2 */
    uint32_t on, ms;                                     /* ms: when it last ran */
} smk_tn[NTRK];
static void smk_tone_poll(void)
{
    static const float POLE[9] = {.8640f, .7285f, .5470f, .3730f, .2380f, .1460f, .0874f, .0515f, .0308f};   /* 14 kHz down to 220 Hz */
    static int8_t was[NTRK];
    uint32_t k;
    for (k = 0; k < NTRK; k++) {
        int32_t v = clamp(trk[k].p[P_TONE], -64, 63);
        float *w = smk_tn[k].to, x;
        if (v == was[k])
            continue;
        was[k] = (int8_t)v;
        if (v < 0) {
            uint32_t i = (uint32_t)(-v) >> 3, j = (uint32_t)(-v) & 7u;
            x = i < 8u ? POLE[i] + (POLE[i + 1u] - POLE[i]) * (float)j * .125f : POLE[8];
            w[0] = w[1] = x;
            w[2] = w[3] = 0;
            w[4] = 1.f + (float)(v * v) * (.35f / 4096.f);
        } else {
            x = (float)v * (1.f / 63.f);
            w[0] = .1690f;
            w[1] = .0308f;
            w[2] = (1.f + 3.f * x) * (1.f - .2f * x);
            w[3] = -3.f * x * (1.f - .2f * x);
            w[4] = -.45f * x * (1.f - .2f * x);
        }
        smk_tn[k].on = 1;
    }
}
OW_RA static __attribute__((noinline)) void smk_tone_run(uint32_t k, int32_t *b, uint32_t n, uint32_t flat)
{
    float *c = smk_tn[k].is, s1 = smk_tn[k].s1, s2 = smk_tn[k].s2, far = 0, by = fm1_ms - smk_tn[k].ms > 60u ? 1.f : .25f;   /* (after a silence: there at once) */
    uint32_t i;
    smk_tn[k].ms = fm1_ms;
    for (i = 0; i < 5u; i++) {
        float d = smk_tn[k].to[i] - c[i];
        c[i] += d * by;
        far += d < 0 ? -d : d;
    }
    for (i = 0; i < n; i++) {
        float x = (float)b[i];
        s1 += (x - s1) * c[0];
        s2 += (s1 - s2) * c[1];
        b[i] = (int32_t)(c[2] * x + c[3] * s1 + c[4] * s2);
    }
    smk_tn[k].s1 = s1;
    smk_tn[k].s2 = s2;
    if (flat && far < .002f)
        smk_tn[k].on = 0;                                /* (there: the sound as it is) */
}
#endif

/* the INSERT at rest at once (mix_part: TYPE turned OFF while the part was silent, its fade never ran) */
OW_RA static __attribute__((noinline)) void ins_rest(track_t *t)
{
    {   /* (Dec 10: in RAM, no call out: memset by words) */
        uint32_t *w = (uint32_t *)(void *)&ins[(uint32_t)(t - trk) % NTRK], k;
        _Static_assert(sizeof(ins_t) % 4u == 0u, "ins_t in words");
        for (k = 0; k < sizeof(ins_t) / 4u; k++)
            w[k] = 0;
    }
    t->ins_run = 0;
}

/* the track's INSERT on its block b (mix_part, mix_spread): nothing while TYPE is OFF or MIX is 0 and faded */
OW_RA static __attribute__((noinline)) void track_insert(track_t *t, int32_t *b, uint32_t n, int32_t mix)
{
    ins_t *s = &ins[(uint32_t)(t - trk) % NTRK];
    int32_t ty = clamp(t->p[P_ITYPE], 0, IT_N - 1), tw;
    if (s->type != ty && !s->w)                         /* faded out: the new type from rest */
        s->type = (uint8_t)ty;
    tw = s->type == ty && ty ? ins_mixq(mix) : 0;
    if (!s->w) {
        if (!tw) {
            t->ins_run = 0;
            return;                                     /* dry: bit for bit */
        }
        {   /* starting: no stale line or filter (Dec 10: in RAM, no call out: by words) */
            uint32_t *w = (uint32_t *)(void *)s, k;
            for (k = 0; k < sizeof *s / 4u; k++)
                w[k] = 0;
        }
        s->type = (uint8_t)ty;
    }
#if FM1SK_UI
    if (s->type >= IT_RING)
        ins_mod(s, t, b, n, tw);
    else
#endif
    if (s->type >= IT_PHASER)
        ins_swept(s, t, b, n, tw);
    else
        ins_drive(s, t, b, n, tw);
    t->ins_run = s->w != 0;                             /* (mix_part calls again while it fades) */
}

#if FM1SK_UI
/* (Dec 26) DRUM FX, before a drum track's voices: what of its effects goes drum by drum this block (eng_drum.c ow_dfx), its
 * buses cleared. The effect: while it runs or fades; not AUTO-PAN (it moves the whole track) */
OW_RA static __attribute__((noinline)) uint32_t ow_dfx_begin(track_t *t)
{
    uint32_t k = (uint32_t)(t - trk) % NPART, i, on = 0;
    int32_t m = clamp(t->p[P_IMIX], 0, 127), *z = ow_dfx_bus[k][0];
    if (t->engine % NENGINES == ENGI_DRUM)
        for (i = 0; i < DV_NLANE; i++) {                /* (as ow_dfx_any, here in RAM) */
            const uint8_t *f = ow_dfx[k][i];
            on |= (f[DFX_CHO] | f[DFX_DLY] | f[DFX_REV] ? DFX_SENDS : 0u) | (f[DFX_INS] ? DFX_SPLIT : 0u);
            if (f[DFX_INS] > m + 1)
                m = f[DFX_INS] - 1;
        }
    if (!(t->p[P_ITYPE] | t->ins_run) || t->p[P_ITYPE] == IT_APAN || (t->ins_run && ins[k % NTRK].type == IT_APAN))
        on &= ~DFX_SPLIT;
    ow_dfx_on[k] = (uint8_t)on;
    if (!on)
        return 0;
    if (on & DFX_SPLIT) {
        ow_dfx_mix[k] = (uint8_t)m;
        ow_dfx_rq[k] = m ? 8388608 / m : 0;
    }
    for (i = 0; i < DFX_N * CTL; i++)                   /* (a loop: this runs from RAM, memset is in the flash) */
        z[i] = 0;
    return on;
}
/* .. after them: the effect on the drums' shares, and what went round it */
OW_RA static __attribute__((noinline)) void ow_dfx_join(track_t *t, int32_t *b, uint32_t n)
{
    uint32_t k = (uint32_t)(t - trk) % NPART, i;
    const int32_t *dry = ow_dfx_bus[k][DFX_INS];
    track_insert(t, b, n, ow_dfx_mix[k]);
    for (i = 0; i < n; i++)
        b[i] += dry[i];
}
#endif

/* one block of the whole mix (shared with hostsim.c): events -> each part (with its modulation matrix)
 * -> dist -> INSERT -> SLICER -> level / pan / sends -> buses -> master; out: stereo Q15 */
static void events_block(uint32_t n);                    /* seq.c */
#if FELUCCA_CPU2
static int32_t wet[CTL];                                 /* (the dry mix and the sends: mx[0], above) */
#else
static int32_t send_c[CTL], send_d[CTL], send_r[CTL], wet[CTL], mix_l[CTL], mix_r[CTL];
#endif

/* SPREAD (#148): a POLY or UNISON part whose SPRD is above 0. Its voices start left and right of PAN in turn (voice.c
 * voice_start; UNISON's detuned voices alternate), at PAN -/+ SPRD / 2 (SPRD 127: hard left and right), with the pan
 * law PAN has (the far side down, the near one as it is). track_render gives every voice (b, as always) and the left
 * ones (spread_buf); here d = left - right, the side signal, so for a pair of pans L = b (gla + glb) / 2 + d (gla - glb)
 * / 2 (R alike): the mono sum is b's, the level of a centre pan less by SPRD / 256 at most. b goes through DIST, the
 * SLICER and the FX layer's mute key as always; d gets the SLICER's gate and the mute's ramp (slicer_track_sd,
 * perf_mute_sd) and passes DIST by (the spread of a distorted chord is its voices' clean difference). The sends
 * take b, mono, as before. SPRD 0, MONO or LEGATO: mix_part's own loop, bit for bit as before. The cost: a block's
 * clear and sum of spread_buf, the side and a wider mix loop, per part; per voice none (it picks its buffer) */
OW_RA static __attribute__((noinline)) void mix_spread(track_t *t, int32_t *b, uint32_t n SM_DECL)
{
    int32_t *d = SPREAD_BUF(t);
    uint32_t i;
    int32_t lvl = trk_lvl(t), pan = t->p[P_PAN], s = (t->p[P_SPRD] + 1) >> 1;
    int32_t pa = clamp(pan - s, -64, 63), pb = clamp(pan + s, -64, 63);
    int32_t gla = 4096 - (pa > 0 ? pa * 64 : 0), gra = 4096 + (pa < 0 ? pa * 64 : 0);
    int32_t glb = 4096 - (pb > 0 ? pb * 64 : 0), grb = 4096 + (pb < 0 ? pb * 64 : 0);
    int32_t glm = (gla + glb) >> 1, grm = (gra + grb) >> 1, gld = (gla - glb) >> 1, grd = (gra - grb) >> 1;
    int32_t c = t->p[P_CHOR] * 258, dl = t->p[P_DLY] * 258, r = t->p[P_REV] * 258, pk = t->peak;
    int32_t xmax = c > dl ? c : dl;
    xmax = 0x7FFFFFFF / ((xmax > r ? xmax : r) | 1);
    for (i = 0; i < n; i++)
        d[i] = (d[i] << 1) - b[i];                      /* left - right */
    ce_track(t, b, d, n);                             /* FM-1 SK: the bend (bend.c), mono while bent */
    track_dist(t, b, n);
    if (t->p[P_ITYPE] | t->ins_run)
        track_insert(t, b, n, t->p[P_IMIX]);                          /* (the mono sum, as DIST) */
    if ((pf.mute >> (t - trk)) & 1u)
        perf_mute_sd((uint32_t)(t - trk), b, d, n);
    for (i = 0; i < n; i++) {
        int32_t x = ((b[i] >> 2) * lvl) >> 10, a = x < 0 ? -x : x, y = ((d[i] >> 2) * lvl) >> 10;
        int32_t xs = clamp(x, -xmax, xmax);
        if (a > pk)
            pk = a;
        if (c)
            SM(c)[i] += mulq15(xs, c);
        if (dl)
            SM(d)[i] += mulq15(xs, dl);
        if (r)
            SM(v)[i] += mulq15(xs, r);
        SM(l)[i] += ((x * glm) >> 12) + ((y * gld) >> 12);
        SM(r)[i] += ((x * grm) >> 12) + ((y * grd) >> 12);
    }
    t->peak = pk;
}

/* a part's cost for the second core's split (mix_split, after Jangada's): its voices x its engine's cost per
 * voice (ENG_VCOST: the host's instructions per sample, tests/regress.c CPU at 8 notes held less the idle mix, over the
 * engine's voices), and the DIST, INSERT and sends while it sounds or its tail runs. ENGINES[] order; DIGITAL as FM6
 * when built, nothing when retired. An estimate: it only steers the split, the sound does not depend on it */
#if FELUCCA_CPU2
static uint16_t part_cost[NTRK];                        /* the last block's, per part */
/* (FM-1 SK: DRUM 113 -> 200: our kits, sk_voice.c / kv_voice.c, cost more than Felucca's; tests/sk_test.c measures
 * 600 .. 1300 instructions a sample for a busy kit) */
static const uint16_t ENG_VCOST[NENGINES] = {163, FELUCCA_FM4 ? 181 : 0, 162, 67, 70, 174, 144, 143, 189, 309, 200, 134,
                                             181,
#if FELUCCA_SLICE
                                             129,
#else
                                             300,      /* FM-1 SK: SYNTH at 1x (tests/sy_test.c: ~370 for a 7-saw stack, less
                                                        * for the bank's lighter sounds) */
#endif
#if FM1SK_GV
                                             300,      /* FM-1 SK: SYNTH 2 (the general voice) */
#endif
#if FELUCCA_ADPCM
                                             168,      /* ADPCM (ORGAN, 1693 instructions / sample at 8 notes) */
#endif
#if FM1SK_P600
                                             280,      /* FM-1 SK (Dec 7, measured: host instructions per sample per voice,
                                                        * the library's sounds, 4 notes held; median): P600 272 (max 461) */
#endif
#if FM1SK_JUNO
                                             290,      /* FM-1 SK: JUNO 285 (max 323) */
#endif
#if FM1SK_JP
                                             125,      /* FM-1 SK: SUPERSAW 120 (max 142) */
#endif
#if FM1SK_FMINI
                                             80,       /* FM-1 SK: FMINI 76 (max 270) */
#endif
#if FM1SK_MONO
                                             170,      /* FM-1 SK: MONO 169 (max 233; from flash on the device: more) */
#endif
#if FM1SK_OBV
                                             200,      /* FM-1 SK: OBERVAVE 192 (max 279, SPACE DRONE) */
#endif
#if FM1SK_CARAVEL
                                             250, 200, /* FM-1 SK: DRONE, ENSEMB (first guesses) */
#endif
#if STYLE_ENGINES_N
                                             STYLE_ENGINES_VCOST
#endif
};
#endif

/* one synth part into the dry mix and the sends of sm (mx[0]; mx[1] on the second core); a part with no voice sounding costs
 * the LFO tick and a cleared buffer only (after the DIST tail has run out) */
#if FM1SK_UI
/* FM-1 SK: what HOME's world listens to (ow_ui.c hw_world, the prototype's scopeOf): each track's output after its
 * LEVEL, every 8th sample (int8, 1/256 of full scale) in a ring, and its energy since HOME last read it */
#define OW_SCN 256u
static struct {
    int8_t w[NTRK][OW_SCN];
    uint16_t at[NTRK];
    uint8_t d[NTRK];
    uint32_t e[NTRK], c[NTRK];
} ow_sc;
/* (Hyperlands, Dec 16) SCOPE's view of the mix: its left and right, every other sample, after the master */
static struct { int16_t l[256], r[256]; uint32_t w; } ow_lr STYLE_LR_AT;
static inline __attribute__((always_inline)) void ow_lr_take(const int32_t *out, uint32_t n)   /* (both of mix_block's ends) */
{
    uint32_t i;
    for (i = 1; i < n; i += 2u) {
        ow_lr.l[ow_lr.w & 255u] = (int16_t)clamp(out[2u * i], -32767, 32767);
        ow_lr.r[ow_lr.w & 255u] = (int16_t)clamp(out[2u * i + 1u], -32767, 32767);
        ow_lr.w++;
    }
}
OW_RA static void ow_scope(uint32_t k, const int32_t *b, uint32_t n, int32_t lvl)
{
    uint32_t i, at = ow_sc.at[k], e = 0, c = 0;
    for (i = ow_sc.d[k]; i < n; i += 8u, c++) {
        int32_t x = ((b[i] >> 2) * lvl) >> 10, s = x >> 7;
        ow_sc.w[k][at] = (int8_t)(s > 127 ? 127 : s < -127 ? -127 : s);
        at = (at + 1u) % OW_SCN;
        x >>= 6;
        e += (uint32_t)(x * x);
    }
    ow_sc.d[k] = (uint8_t)(i - n);
    ow_sc.at[k] = (uint16_t)at;
    if (ow_sc.e[k] < 0x40000000u) {
        ow_sc.e[k] += e;
        ow_sc.c[k] += c;
    }
}
#endif
#if FM1SK_UI
#if FM1SK_RT && FM1SK_UI
/* Hyperlands (Dec 9: CUT and LATE in a busy loop): where the audio's time goes, measured on the device (TIMER4
 * ticks): each track's mix_part (its voices, bend, drive, effect, EQ; on this core), the shared effects (fx_buses), and
 * the whole block; summed over ~0.5 s, then handed to the main loop (prof_out, prof_out_n samples). GLO > INFO shows
 * each as a share of the time there is */
static struct { uint32_t acc[24], n; } prof __attribute__((section(".pool")));   /* (in the pool: RAM's headroom kept)
     * 0..3 the tracks, 4 the shared effects, 5 the whole block; (Dec 10, the 6-point rest load)
     * 8 events_block, 9 bend_block, 10 perf_begin, 11 the second core's split / wait / merge, 12 the LFOs' ends,
     * 13 the master (after the effects), 14 track_render (all parts), 15 the circuit bend (all parts); 16 DRIVE, 17 the
     * effect slot, 18 EQ, 19 the mix and sends loop (and the scope), 20 WIDTH (all parts); 21 core 1's parts (on core 1),
     * 22 this core waiting for core 1, 23 track_render on core 1 (14: on this core) */
static volatile uint32_t prof_out[24] __attribute__((section(".pool"))), prof_out_n, prof_gen;
#define prof_acc prof.acc
#define prof_n prof.n
#define PROF_T() SK_FAR(fm1_ticks)()             /* (through a pointer: RAM code reads it too, core.h OW_RA) */
#else
#define PROF_T() 0u
#endif
#if defined(STYLE_CUT_LOG)
static const char *cl_page_name(uint32_t p);     /* (ow_ui.c) */
#include "ow_cuts.c"
#endif
/* FM-1 SK (Dec 7):
 * WIDTH (P_SPRD) is a widener, not Felucca's voice SPREAD (its voices left and right in turn: a lead's notes hopped
 * between the speakers). (Dec 10: the Hilbert pair, 16 float all-passes a sample a track, measured 6.6
 * points in a busy loop; this one sounded better too, the Hilbert one retired) The light widener: a ~250 Hz
 * crossover in integers (the lows stay centred); the highs through three first-order all-passes (400, 1600, 6400 Hz:
 * each turns its band's phase over) as the side: L = x + w s, R = x - w s, so L + R is the sound itself (mono safe) and
 * the highs lean left or right band by band. w = WIDTH / 127 x 0.8; 32 bytes a track */
typedef struct { int32_t lp1, lp2, x1[3], y1[3]; } wn_t;
static wn_t wn[NTRK] __attribute__((section(".pool")));
static const int16_t WN_C[3] = {-30954, -26038, -11225};   /* (tan - 1) / (tan + 1), tan = tan(pi f / FS), Q15 */
#endif
OW_RA static void mix_part(track_t *t, uint32_t n SM_DECL)
{
    int32_t *b = SM(b);
    uint32_t i;
#if FELUCCA_CPU2
    uint32_t nr;
#endif
    mod_begin(t);                                       /* the matrix's per-block values into t->p (mod.c) */
#if FM1SK_UI
    uint32_t dfx = ow_dfx_begin(t);                     /* (Dec 26: the drums with their own effects) */
    T_SPREAD(t) = 0;                                    /* (FM-1 SK: WIDTH is the widener below; no voice SPREAD) */
#else
    T_SPREAD(t) = t->p[P_SPRD] > 0 && (trk_vmode(t) == V_POLY || trk_vmode(t) == V_UNISON);   /* (SPREAD, mix_spread) */
#endif
#if FELUCCA_CPU2
#if FM1SK_RT && FM1SK_UI
    {
        uint32_t tt = PROF_T();
        nr = track_render(t, b, n);
        prof_acc[sm == &mx[1] ? 23 : 14] += PROF_T() - tt;   /* (core 1's voices apart, Dec 10) */
    }
#else
    nr = track_render(t, b, n);
#endif
#if FM1SK_UI
    /* Hyperlands (Dec 21): the costs measured on the FM-1 (voice.c vb_cost, drums by kit) in ENG_VCOST's unit: a tenth of a
     * percent is ~4 host instructions a sample (PROPHET 92: 357, SUPERSAW 57: 226, JUNO 100: 381) */
    part_cost[(uint32_t)(t - trk) % NTRK] = (uint16_t)(nr * 4u * SK_FAR(vb_cost)(t) +
                                                          (nr || t->tail ? 60u + 4u * SK_FAR(vb_part_fx)(t) : 0u));   /* (Dec 27: and its effects) */
#else
    part_cost[(uint32_t)(t - trk) % NTRK] = (uint16_t)(nr * ENG_VCOST[t->engine % NENGINES] + (nr || t->tail ? 60u : 0u));
#endif
    if (nr)
#else
    if (track_render(t, b, n))
#endif
        t->tail = t->p[P_ITYPE] ? 64 : 16;              /* blocks of DIST / INSERT state to run out after the last
                                                         * voice (the INSERT's: 46 ms, a flanger's feedback) */
    else if ((!t->tail || !(t->p[P_DIST] | t->p[P_ITYPE]) || !--t->tail) && !ce_busy(t)) {
#if FM1SK_RT && FM1SK_UI
        {
            uint32_t tt = PROF_T();
            ce_idle(t, n);                            /* (the bend's 16ths run on) */
            prof_acc[15] += PROF_T() - tt;
        }
#else
        ce_idle(t, n);                                /* (the bend's 16ths run on) */
#endif
        if (t->ins_run && !t->p[P_ITYPE])
            ins_rest(t);                                /* TYPE OFF while silent: no fade-out left for the next note */
        if (MOD(t).on)
            mod_end(t);
        return;
    }
    if (T_SPREAD(t))
        mix_spread(t, b, n SM_ARG(sm));
    else {
#if FM1SK_UI
        if (dfx & DFX_SPLIT)
            ow_dfx_join(t, b, n);                       /* (Dec 26: the effect first, or the circuit would miss the drums
                                                         * that go round it) */
#endif
#if FM1SK_RT && FM1SK_UI
        {
            uint32_t tt = PROF_T();
            ce_track(t, b, 0, n);                     /* FM-1 SK: the circuit bend (bend.c), before DIST */
            prof_acc[15] += PROF_T() - tt;
        }
#else
        ce_track(t, b, 0, n);                         /* FM-1 SK: the circuit bend (bend.c), before DIST */
#endif
#if FM1SK_RT && FM1SK_UI
        uint32_t tq = PROF_T();
#endif
        track_dist(t, b, n);
#if FM1SK_RT && FM1SK_UI
        prof_acc[16] += PROF_T() - tq;
        tq = PROF_T();
#endif
#if FM1SK_UI
        if (!(dfx & DFX_SPLIT))
#endif
        if (t->p[P_ITYPE] | t->ins_run)
            track_insert(t, b, n, t->p[P_IMIX]);        /* the INSERT (1.5): off, nothing */
#if FM1SK_RT && FM1SK_UI
        prof_acc[17] += PROF_T() - tq;
        tq = PROF_T();
#endif
#if FM1SK_UI
        if (t->p[P_EQL] | t->p[P_EQM] | t->p[P_EQH])
            track_eq(t, b, n);                          /* (Dec 9) the track's EQ */
        else
            eq_was[(uint32_t)(t - trk) % NTRK] = 0;
#if BOARD_SMK37
        if (smk_tn[(uint32_t)(t - trk) % NTRK].on)
            smk_tone_run((uint32_t)(t - trk) % NTRK, b, n, !t->p[P_TONE]);
#endif
#endif
#if FM1SK_RT && FM1SK_UI
        prof_acc[18] += PROF_T() - tq;
#endif
        if ((pf.mute >> (t - trk)) & 1u) {
#if FM1SK_UI
            if (dfx & DFX_SENDS)
                perf_mute_dfx((uint32_t)(t - trk), ow_dfx_bus[(uint32_t)(t - trk) % NPART], n);
            if (ow_st[(uint32_t)(t - trk) % NTRK])      /* (Dec 17: STEREO VOICES' side fades with it) */
                perf_mute_sd((uint32_t)(t - trk), b, ow_side[(uint32_t)(t - trk) % NTRK], n);
            else
#endif
            perf_mute((uint32_t)(t - trk), b, n);       /* perform.c: a black key in the FX layer */
        }
    }
#if FM1SK_RT && FM1SK_UI
    uint32_t tm = PROF_T();
#endif
#if FM1SK_UI
    ow_scope((uint32_t)(t - trk) % NTRK, b, n, trk_lvl(t));
#endif
    if (!T_SPREAD(t)) {                                /* (the mix's values read after the calls: none is held over
                                                         * them, no spill in the loop: the ISR's cost as before 1.5) */
        int32_t lvl = trk_lvl(t), pan = t->p[P_PAN];
        int32_t gl, gr;
#if FM1SK_UI
        if (t->ins_run && ins[(uint32_t)(t - trk) % NTRK].type == IT_APAN) {   /* (AUTO-PAN: the sweep on PAN, by MIX) */
            const ins_t *s = &ins[(uint32_t)(t - trk) % NTRK];
            pan = clamp(pan + (((s->fb >> 7) * (s->w >> 7)) >> 10), -64, 63);
        }
#endif
        gl = 4096 - (pan > 0 ? pan * 64 : 0);
        gr = 4096 + (pan < 0 ? pan * 64 : 0);
        int32_t c = t->p[P_CHOR] * 258, d = t->p[P_DLY] * 258, r = t->p[P_REV] * 258, pk = t->peak;
#if FM1SK_UI
        if (dfx & DFX_SENDS) {
            const int32_t (*bs)[CTL] = (const int32_t (*)[CTL])ow_dfx_bus[(uint32_t)(t - trk) % NPART];
            for (i = 0; i < n; i++) {
                SM(c)[i] += ((bs[0][i] >> 2) * lvl) >> 10;
                SM(d)[i] += ((bs[1][i] >> 2) * lvl) >> 10;
                SM(v)[i] += ((bs[2][i] >> 2) * lvl) >> 10;
            }
            c = d = r = 0;
        }
#endif
        int32_t xmax = c > d ? c : d;
        xmax = 0x7FFFFFFF / ((xmax > r ? xmax : r) | 1);   /* sends: loud chords at a high LEVEL */
        for (i = 0; i < n; i++) {
            int32_t x = ((b[i] >> 2) * lvl) >> 10, a = x < 0 ? -x : x;   /* pre-shift: 8 loud voices */
            int32_t xs = clamp(x, -xmax, xmax);         /* sends: mulq15 would overflow */
            if (a > pk)
                pk = a;
            if (c)
                SM(c)[i] += mulq15(xs, c);
            if (d)
                SM(d)[i] += mulq15(xs, d);
            if (r)
                SM(v)[i] += mulq15(xs, r);
            SM(l)[i] += (x * gl) >> 12;
            SM(r)[i] += (x * gr) >> 12;
        }
        t->peak = pk;
#if FM1SK_RT && FM1SK_UI
        prof_acc[19] += PROF_T() - tm;
        tm = PROF_T();
#endif
#if FM1SK_UI
        if (ow_st[(uint32_t)(t - trk) % NTRK]) {        /* (Dec 17) STEREO VOICES: the side (voice.c), after the level
                                                         * and PAN, as the widener's: L + R is the sound itself */
            const int32_t *sd = ow_side[(uint32_t)(t - trk) % NTRK];
            for (i = 0; i < n; i++) {
                int32_t s = ((sd[i] >> 2) * lvl) >> 10;
                SM(l)[i] += (s * gl) >> 12;
                SM(r)[i] -= (s * gr) >> 12;
            }
        }
        if (t->p[P_SPRD] > 0) {                         /* WIDTH (wn_t above); x is in already */
            wn_t *w = &wn[(uint32_t)(t - trk) % NTRK];
            int32_t wq = clamp(t->p[P_SPRD], 0, 127) * 206;   /* Q15: WIDTH / 127 x 0.8 */
            int32_t l1 = w->lp1, l2 = w->lp2;
            for (i = 0; i < n; i++) {
                int32_t x = ((b[i] >> 2) * lvl) >> 10, h, s;
                uint32_t k;
                l1 += ((x - l1) >> 5) + ((x - l1) >> 8);     /* (~250 Hz: 0.035 = 1/32 + 1/256, two poles) */
                l2 += ((l1 - l2) >> 5) + ((l1 - l2) >> 8);
                h = clamp(x - l2, -262143, 262143);       /* (|h| < 2^18: c (h - y1) fits 32 bits) */
                for (k = 0; k < 3u; k++) {               /* y = c x + x1 - c y1 */
                    int32_t d = h - w->y1[k];           /* (in two halves: every bit of d counts. Dropping its low 4 was
                                                         * a hiss in the sides only, ~20 dB up) */
                    int32_t y = w->x1[k] + ((WN_C[k] * (d >> 8) + ((WN_C[k] * (d & 255)) >> 8) + 64) >> 7);
                    w->x1[k] = h;
                    w->y1[k] = y;
                    h = y;
                }
                s = ((h >> 4) * wq + (((h & 15) * wq) >> 4)) >> 11;   /* w s (32 bits: no 64-bit multiply on this chip) */
                SM(l)[i] += (s * gl) >> 12;
                SM(r)[i] -= (s * gr) >> 12;
            }
            w->lp1 = l1;
            w->lp2 = l2;
        }
#if FM1SK_RT
        prof_acc[20] += PROF_T() - tm;
#endif
#endif
    }
    if (STYLE_OLD_PERFORM && pf.thr)
        perf_throw(t, b, SM(d), SM(v), n);              /* perform.c: REV / ECHO THROW (1.5.1), the sends towards full */
    if (MOD(t).on)
        mod_end(t);                                     /* the stored values back */
}

/* the HOME oscilloscope (ui_graph.c graph_scope): every other sample of the left channel. MENU > DISPLAY > SCOPE (1.2,
 * Discussion #165): OUT (0, the default) what goes out, after MASTER (audio.c audio_block, before the click); MIX the
 * mix before MASTER (and before the FX layer, SPEAKER EQ and the limiter), at the level MASTER at its top gives, so its
 * size does not follow the volume. The click is in neither */
#define SCOPE_N 512u
static int16_t scope_buf[SCOPE_N];
static uint32_t scope_w;
static volatile uint8_t scope_mix;
static __attribute__((noinline)) void scope_take_mix(uint32_t n)
{
    uint32_t i;
    for (i = 1; i < n; i += 2u)                         /* (((x >> 2) * MASTER_FULL) >> 10 is x) */
        scope_buf[scope_w++ & (SCOPE_N - 1u)] = (int16_t)clamp(mix_l[i] + wet[i], -32767, 32767);
}

/* the master with the FX layer's effects between its level and master_out (perform.c) */
static __attribute__((noinline)) void perf_master(int32_t *out, uint32_t n)
{
    uint32_t i;
    int32_t mg = fx_usb_fixed ? MASTER_FULL : (int32_t)song.master_q12;   /* (USB LEVEL FIXED: MASTER after) */
#if FM1SK_MIX
    mg = (mg * OW_HEAD_Q12) >> 12;                      /* FM-1 SK: -3 dB of headroom before master_out's limiter */
#endif
    for (i = 0; i < n; i++) {
        mix_l[i] = (((mix_l[i] + wet[i]) >> 2) * mg) >> 10;
        mix_r[i] = (((mix_r[i] + wet[i]) >> 2) * mg) >> 10;
    }
    SK_FAR(perf_block)(mix_l, mix_r, n);
    for (i = 0; i < n; i++) {
        int32_t l = mix_l[i], r = mix_r[i];
        master_out(&l, &r);
        out[2u * i] = l;
        out[2u * i + 1u] = r;
    }
}

/* ---- the second core (bsp/chip/fm1_cpu1.h; after Jangada's, github.com/zednaked/jangada, GPL-3.0) renders some of
 * the parts of each block into its own sums (mx[1]) while this core renders the others; then this core adds them in
 * and goes on (the LFOs' blocks, the FX layer, the buses, the master) as with one core. The sums are integers, so the
 * order they add up in changes nothing: the output is bit for bit one core's. A part's render touches its own state
 * only (its track_t with its SPREAD, ENV SYNC and LFO phase, its voices, its matrix: mod.c MOD, its SPREAD buffer,
 * its engine's memory) and what nobody writes meanwhile (song, the tables); what parts share is done before the
 * split (events_block: the notes, voice stealing; the FX layer's perf_begin) or after it (the LFOs' S&H draw from the
 * shared generator, part by part: voice.c track_lfo_end). tests/dualcore_test.c checks it, under ThreadSanitizer too.
 * Without a second core (the host, the browser, MENU > 2ND CORE OFF, one that did not answer or stopped) C1_RUN takes
 * nothing and this core renders them all */
#if FELUCCA_CPU2
#ifndef C1_RUN
#define C1_ON() 0                                       /* a second core is answering */
#define C1_RUN(fn, arg) 0                               /* hand it fn(arg): 1 = taken */
#define C1_WAIT() 0                                     /* wait for it: 0 = done */
#endif
#ifndef C1_SPLIT
#define C1_SPLIT() mix_split()
#endif
static uint32_t c1_blocks;                              /* blocks the second core took parts of (console) */
#if FM1SK_RT && FM1SK_UI
/* (Dec 22) the time each part really took, in the timer's ticks (24 a microsecond), on whichever core: up at once, down
 * by quarters. part_cost only estimates: with two heavy tape tracks it put both on one core, and the sound was cut */
static uint32_t part_tk[NTRK];
#define PART_TOOK(i, d) do { uint32_t d_ = (d), o_ = part_tk[i]; part_tk[i] = d_ > o_ ? d_ : o_ - ((o_ - d_) >> 2); PART_LOG(i, d_); } while (0)
#if defined(STYLE_CUT_LOG)
#define PART_LOG(i, d) cl_p[i] += (d)               /* (ow_cuts.c) */
#else
#define PART_LOG(i, d)
#endif
#endif

OW_RA static void c1_parts(uint32_t arg)                      /* arg: the parts (bit k = part k) | n << 8 */
{
    uint32_t i, n = arg >> 8;
    mixsum_t *sm = &mx[1];
#if FM1SK_RT && FM1SK_UI
    uint32_t t0 = PROF_T();
#endif
    for (i = 0; i < n; i++)
        sm->l[i] = sm->r[i] = sm->c[i] = sm->d[i] = sm->v[i] = 0;
    for (i = 0; i < NPART; i++)
        if (arg >> i & 1u) {
#if FM1SK_RT && FM1SK_UI
            uint32_t t1 = PROF_T();
            mix_part(&trk[i], n, sm);
            PART_TOOK(i, PROF_T() - t1);
#else
            mix_part(&trk[i], n, sm);
#endif
        }
#if FM1SK_RT && FM1SK_UI
    prof_acc[21] += PROF_T() - t0;                      /* (Dec 10: core 1's parts, on core 1) */
#endif
}
#if FM1SK_UI
/* Hyperlands (Dec 10): GLO > INFO KNOB 3: 0 AUTO (the split, as always), 1 ONE (the second core idle:
 * a one-core comparison without a power cycle). (The probes that found the two cores slowing each other through the
 * flash's code fetches, FLASH RAM CALC CODE FLOAT WRITE, are in the audit; retired.) Not saved */
static volatile uint8_t c1_mode __attribute__((section(".pool")));
#endif

/* which parts go to the second core: the split of the last blocks' costs that leaves the busier core the least; none
 * when that saves less than handing them over costs (C1_HAND) */
#define C1_HAND 40u
static uint32_t mix_split(void)
{
    uint32_t m, i, best = 0, all = 0, lo, cost[NPART];
    for (i = 0; i < NPART; i++) {
#if FM1SK_RT && FM1SK_UI
        cost[i] = part_tk[i] / 44u;                     /* (measured, in part_cost's unit: a quarter of 1 % of a block) */
#else
        cost[i] = part_cost[i];
#endif
        all += cost[i];
    }
    lo = all;
    for (m = 1; m < (1u << NPART) - 1u; m++) {
        uint32_t a = 0, w;
        for (i = 0; i < NPART; i++)
            if (m >> i & 1u)
                a += cost[i];
        w = (a > all - a ? a : all - a) + C1_HAND;
        if (w < lo) {
            lo = w;
            best = m;
        }
    }
    return best;
}
#endif

/* (Dec 16) the master, sample by sample, from RAM: the mix and the wet to out (stereo
 * pairs), any sound in it as the return */
static OW_RF int32_t mix_master(int32_t *out, uint32_t n, int32_t mg)
{
    uint32_t i;
    int32_t any = 0;
    for (i = 0; i < n; i++) {
        int32_t l = (((mix_l[i] + wet[i]) >> 2) * mg) >> 10;
        int32_t r = (((mix_r[i] + wet[i]) >> 2) * mg) >> 10;
        master_out(&l, &r);
        out[2u * i] = l;
        out[2u * i + 1u] = r;
        any |= l | r;
    }
    return any;
}
static void mix_block(int32_t *out, uint32_t n)
{
#if FM1SK_RT && FM1SK_UI
    uint32_t pt0 = PROF_T(), pt;
#endif
    uint32_t i;
    int perf;
#if !FELUCCA_SLICE
    sy_blk_now++;                                       /* (FM-1 SK: SYNTH's note starts a block, sy_voice.c) */
#endif
    if ((ow_mout & 1u) && song.playing && !song.g[G_CLOCK]) {   /* (FM-1 SK: CLOCK OUT, 24 a quarter; not following) */
        uint32_t pl = beat_samples() / 24u;
        ow_clk_acc += n;
        while (pl && ow_clk_acc >= pl) {
            ow_clk_acc -= pl;
            ow_rt(0xF8u);
        }
    }
    int32_t mg = fx_usb_fixed ? MASTER_FULL : (int32_t)song.master_q12;   /* (USB LEVEL FIXED: MASTER after) */
#if FM1SK_MIX
    mg = (mg * OW_HEAD_Q12) >> 12;                      /* FM-1 SK: -3 dB of headroom before master_out's limiter */
#endif
    for (i = 0; i < n; i++)
        send_c[i] = send_d[i] = send_r[i] = mix_l[i] = mix_r[i] = 0;
#if FM1SK_RT && FM1SK_UI
    pt = PROF_T();
    events_block(n);
    prof_acc[8] += PROF_T() - pt;
    pt = PROF_T();
    ce_block();                                       /* FM-1 SK: BLEED's half of the tracks' inputs */
    prof_acc[9] += PROF_T() - pt;
    pt = PROF_T();
    perf = perf_begin(n);                               /* the FX hold layer at work (perform.c) */
    if (perf && perf_fx_idle())                         /* (Dec 15: only mutes: the plain master, perform.c) */
        perf = 0;
    prof_acc[10] += PROF_T() - pt;
#else
    events_block(n);
    ce_block();                                       /* FM-1 SK: BLEED's half of the tracks' inputs */
    perf = perf_begin(n);                               /* the FX hold layer at work (perform.c) */
#if FM1SK_UI
    if (perf && perf_fx_idle())                         /* (Dec 15: only mutes: the plain master, perform.c) */
        perf = 0;
#endif
#endif
#if FELUCCA_CPU2
#if FM1SK_RT && FM1SK_UI
    pt = PROF_T();
#endif
    uint32_t m = C1_ON() ? C1_SPLIT() & ((1u << NPART) - 1u) : 0u;
#if FM1SK_UI
    if (c1_mode)                                        /* (ONE: every part here) */
        m = 0;
#endif
    if (m && !C1_RUN(c1_parts, m | n << 8))
        m = 0;
    c1_blocks += m != 0;
#if FM1SK_RT && FM1SK_UI
    prof_acc[11] += PROF_T() - pt;
#endif
    for (i = 0; i < NPART; i++)
        if (!(m >> i & 1u)) {
#if FM1SK_RT && FM1SK_UI
            pt = PROF_T();
            SK_FAR(mix_part)(&trk[i], n, &mx[0]);
            pt = PROF_T() - pt;
            prof_acc[i] += pt;
            PART_TOOK(i, pt);
#else
            SK_FAR(mix_part)(&trk[i], n, &mx[0]);
#endif
        }
    if (m) {
        const mixsum_t *sm = &mx[1];
#if FM1SK_RT && FM1SK_UI
        pt = PROF_T();
#endif
        if (C1_WAIT())                                  /* it stopped answering (held from now on): its parts here */
            SK_FAR(c1_parts)(m | n << 8);
#if FM1SK_RT && FM1SK_UI
        prof_acc[22] += PROF_T() - pt;                  /* (Dec 10: this core waiting for the second) */
#endif
        for (i = 0; i < n; i++) {
            mix_l[i] += sm->l[i];
            mix_r[i] += sm->r[i];
            send_c[i] += sm->c[i];
            send_d[i] += sm->d[i];
            send_r[i] += sm->v[i];
        }
    }
#if FM1SK_RT && FM1SK_UI
    pt = PROF_T();
#endif
    for (i = 0; i < NPART; i++)                         /* the LFOs' blocks, part by part (voice.c) */
        track_lfo_end(&trk[i]);
#if FM1SK_RT && FM1SK_UI
    prof_acc[12] += PROF_T() - pt;
#endif
#else
    for (i = 0; i < NPART; i++)                         /* (one core: as 1.6) */
        SK_FAR(mix_part)(&trk[i], n);
#endif
    if (perf)
        perf_pre(mix_l, mix_r, send_d, send_r, n);
#if FM1SK_RT && FM1SK_UI
    pt = PROF_T();
    SK_FAR(fx_buses)(send_c, send_d, send_r, wet, n);
    prof_acc[4] += PROF_T() - pt;
    pt = PROF_T();
#else
    SK_FAR(fx_buses)(send_c, send_d, send_r, wet, n);
#endif
    if (REV_SIDE_ON)
        rev_side_mix(mix_l, mix_r, n);                  /* HALL: stereo */
    if (fx_side_on)                                     /* FM-1 SK: PING-PONG, WIDE: stereo */
        for (i = 0; i < n; i++) {
            mix_l[i] += fx_side[i];
            mix_r[i] -= fx_side[i];
        }
    if (scope_mix)
        scope_take_mix(n);
    if (perf) {
        perf_master(out, n);
#if FM1SK_UI
        ow_lr_take(out, n);
#endif
        return;
    }
#if FM1SK_UI
    {   /* Hyperlands (Dec 10, the device at rest: ~5 points for the master on silence): a silent block once the master
         * has settled (a silent block before left every state as it was and gave silence) is silence, skipped; any sound
         * and it runs as always. The same output to the bit */
        int32_t any = 0, snap[MS_NST];
        for (i = 0; i < n; i++)
            any |= mix_l[i] | mix_r[i] | wet[i];
        if (!any && ms_set.ok && ms_set.lc == fx_lowcut) {
            for (i = 0; i < 2u * n; i++)
                out[i] = 0;
            goto master_done;
        }
        if (!any)
            ms_state(snap);
        any |= SK_FAR(mix_master)(out, n, mg);          /* (Dec 16: the master's loop in RAM) */
        ms_set.ok = 0;
        if (!any) {
            int32_t now[MS_NST];
            ms_state(now);
            ms_set.ok = !memcmp(snap, now, sizeof now);
            ms_set.lc = fx_lowcut;
        }
    }
master_done:;
#else
    for (i = 0; i < n; i++) {
        int32_t l = (((mix_l[i] + wet[i]) >> 2) * mg) >> 10;
        int32_t r = (((mix_r[i] + wet[i]) >> 2) * mg) >> 10;
        master_out(&l, &r);
        out[2u * i] = l;
        out[2u * i + 1u] = r;
    }
#endif
#if FM1SK_UI
    ow_lr_take(out, n);                                 /* (Dec 16) SCOPE's left and right */
#endif
#if FM1SK_RT && FM1SK_UI
    prof_acc[13] += PROF_T() - pt;                      /* (the master: from after the effects) */
    prof_acc[5] += PROF_T() - pt0;                      /* (the whole block) */
    prof_n += n;
    if (prof_n >= FS / 2u) {
        for (i = 0; i < 24u; i++) {
            prof_out[i] = prof_acc[i];
            prof_acc[i] = 0;
        }
        prof_out_n = prof_n;
        prof_n = 0;
        prof_gen++;
    }
#endif
}
