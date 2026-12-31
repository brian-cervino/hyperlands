/* SPDX-License-Identifier: GPL-3.0-only */
/* The character effect's slot: one stage per track, on its mono signal, before DIST (fx.c mix_part /
 * mix_spread). A style names its pack, STYLE_EFFECT_PACK (styles/<STYLE>/style.h); Hyperlands' is the circuit bends,
 * bend.c. This file includes the pack at its end and checks its count against the style's names.
 *
 * The track's settings: P_SLCR the effect, 0 .. CE_COUNT - 1 (ALGORITHM; 0 CLEAN: the signal is not touched),
 * P_SLDEPTH its amount, 0..127 (HOME, KNOB 3), P_SLRATE the dry share (MIX = 127 - it; 0: all effect). Always take
 * P_SLCR modulo CE_COUNT: a song made with a bigger pack may hold a higher number.
 * Read them through PERFORM's key for the effect (voice.c): the effect is bend_id(t) (0 while the key has them all off),
 * its amount and dry share are bend_src(t)'s (while the key is held, the selected track's, for all four).
 *
 * A pack defines:
 *   CE_COUNT                      its effects, CLEAN counted: 2..24
 *   CE_INFO[CE_COUNT]             what each does, a few words (shown when ALGORITHM turns)
 *   CE_SHUFFLE                    the effect that scrambles the sequencer's beats (seq.c shuf_beat; its sound passes),
 *                                 or CE_NONE
 *   ce_track(t, b, sd, n)         n (<= CTL) samples of the track, in place; sd: WIDTH's side signal or 0 (fade it out as
 *                                 the effect fades in). In RAM: OW_RA, noinline
 *   ce_idle(t, n)                 the track is silent and not rendered: keep the clock running, make no sound
 *   ce_busy(t)                    1 while a silent track must still be rendered (a fade, a tail); 0 once its input and
 *                                 output have been silent a while, or every resting track costs CPU
 *   ce_block()                    a new block starts (every track, before any of them)
 *   ce_start()                    PLAY: every track's next block is its first 16th
 *   ce_step(k)                    track k's 16th, 0..15 (the CIRCUIT page's light)
 *   ce_reset(k)                   forget track k's captured sound (panic)
 *   ce_drop()                     PERFORM took the buffer or gave it back: what it held is gone
 *                                 (while sl_lent is set, write nothing into it, a change of effect included)
 *
 * The rules: a change of effect fades out and in (~10 ms), no clicks; no divides or calls into the flash in the loop;
 * about 4.4 % of the CPU for four busy tracks at most (what the bends cost). tests/effect_test.c checks any pack:
 * CLEAN bit for bit, the changes' fades, silence, the range. */
#define CE_NONE 0xFFu
#define SL_LEN 4096u                    /* int16 a track: 8 KB (perform.c borrows NTRK of them as one stereo loop) */
#define SL_RAMP_LOG2 7                   /* (perform.c's ramps, as the SLICER had them: 128 samples, 2.9 ms) */
#define SL_RAMP (1 << SL_RAMP_LOG2)
#define SL_SLOPE (32768 / SL_RAMP)
static const uint8_t SL_DEN[6] __attribute__((unused)) = {2, 4, 8, 3, 6, 12};   /* (P_SLRATE's names, kept: unused) */
static int16_t sl_buf[NTRK][SL_LEN] __attribute__((section(".pool")));   /* a pack's history: 8 KB a track */
static uint8_t sl_lent;                 /* perform.c has borrowed sl_buf: do not read or write it (pass the sound) */

#include STYLE_EFFECT_PACK
_Static_assert(CE_COUNT >= 2 && CE_COUNT <= 24 && sizeof N_SLCR / sizeof N_SLCR[0] == CE_COUNT,
               "STYLE_EFFECT_NAMES: one name per effect of the pack");
