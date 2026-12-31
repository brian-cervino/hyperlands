/* SPDX-License-Identifier: GPL-3.0-only */
/* The SMK-37's panel in the FM-1's shape, so the pages, the sequencer and the keys' code run on it as they are. The
 * hardware itself is felucca-bsp's (bsp-smk37/boards/smk37/fm1_input.h); included right after it.
 *
 *   keys    all 37 play, on every page. The FM-1's 27 (F3..G5) are the middle ones: key 0..26 everywhere in the code. The
 *           five on either side are 27..31 and 32..36 here (KB_N in all): on a synth the notes further down and up, on drums
 *           the main drums again (smk_keys.c)
 *   pads    16, numbered as one reads, from the top left. What they are depends on the page (smk_mode; smk_pads.c): they play
 *           (on drums the first 16 drums, on a synth the FM-1's lower keys; both from the bottom left), or they do what the
 *           FM-1's keys do on its SEQ, PERFORM and ARRANGE pages, or they are the 16 effects
 *   velocity each key and pad as hard as it was hit
 *   knobs   K1..K4 KNOB 1..4, K5 SELECT, K6 PRESETS, K7 ALGORITHM, K8 the volume (this keyboard has no volume pot)
 *           KNOB BANK held: all eight set the four tracks (smk_pads.c)
 *   faders, wheels   smk_pads.c;   the pedal   smk_keys.c;   MIDI OUT   smk_midi.c
 *   lights  a button's id, then the keys' from LED_KEY0 on: a key has none of its own here, its pad shows it (smk_panel.c) */
#pragma once
#define PANEL_NBTN FM1_NBTN
#define PANEL_NENC FM1_NENC
#define LED_KEY0 24u                           /* the lights' ids: 0..17 the buttons, from here the 27 keys */
#define LED_IDS (LED_KEY0 + 27u)
#define LED_COLS ((LED_IDS + 7u) / 8u)
#define LED_PLAY_GREEN FM1_BTN_PLAY            /* PLAY's own light is the green one here */
#define SMK_OWN_BTN (1u << FM1_BTN_KBANK | 1u << FM1_BTN_FBANK | 1u << FM1_BTN_LEFT | 1u << FM1_BTN_RIGHT)   /* the FM-1 has none of these */
#define SMK_ENC_VOLUME 7u                      /* K8 */

static const uint8_t SMK_LOWER[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};   /* F3 G A B C .. G5 */
/* what the pads are: they play (KEYS); else the page's: 16 steps (STEPS), the selected step's tools (TOOLS, on drums
 * DTOOLS), the effects (FX), PERFORM's (PERF; SCALE held: PERF2), ARRANGE's (ARR) */
enum { SMK_KEYS, SMK_STEPS, SMK_TOOLS, SMK_DTOOLS, SMK_FX, SMK_PERF, SMK_PERF2, SMK_ARR };
static volatile uint8_t smk_mode;              /* (smk_pads.c smk_pads_are) */
static volatile uint8_t smk_drums;             /* the selected track is drums: how the pads play */
static uint8_t smk_pads_play;                  /* on PATCH and the sound pages: > the pads play, < they are the effects */
static uint8_t smk_pad_k[FM1_NPAD];            /* the key a held pad plays, + 1: letting go ends that one, whatever the page */
static volatile uint32_t smk_ui_down, smk_ui_hit;   /* pads pressed while they were the page's: held, and since the last pass */
static uint32_t smk_ui, smk_e, smk_oe;         /* what the pages read: the keys the held pads stand for, those pressed in this
                                                * pass (smk_pads.c), and the outer ten keys pressed in it */
#define SMK_DOWN (smk_out | fm1_in.pads)       /* something is held that fm1_in.notes may not show */
enum { SMK_L_OFF, SMK_L_DIM, SMK_L_DIM2, SMK_L_MID, SMK_L_ON, SMK_L_BREATHE, SMK_L_BLINK };   /* a pad's light, and its colour: */
static uint16_t smk_col[FM1_NPAD];             /* (smk_pads.c smk_lights) as the screen's */
/* the colours a job has, on its pads and in its place on the screen; from SMK_C_PART on: the eight parts A..H */
#define SMK_RGB(h) (uint16_t)(((h) >> 19 & 31u) << 11 | ((h) >> 10 & 63u) << 5 | ((h) >> 3 & 31u))
enum { SMK_C_CREAM, SMK_C_YELLOW, SMK_C_ORANGE, SMK_C_RED, SMK_C_PINK, SMK_C_VIOLET, SMK_C_TEAL, SMK_C_BLUE, SMK_C_PART };
static const uint16_t SMK_PAL[SMK_C_PART + 8u] = {
    SMK_RGB(0xfbf0dc), SMK_RGB(0xf7cc38), SMK_RGB(0xf4862c), SMK_RGB(0xf0592f), SMK_RGB(0xf291b2), SMK_RGB(0xb08cf0),
    SMK_RGB(0x3fc4b0), SMK_RGB(0x64a6f5),
    SMK_RGB(0xf0592f), SMK_RGB(0xf7cc38), SMK_RGB(0xfbf0dc), SMK_RGB(0xf291b2), SMK_RGB(0x3fc4b0), SMK_RGB(0x64a6f5),
    SMK_RGB(0xb08cf0), SMK_RGB(0x9ad15a)};
static uint32_t smk_was, smk_out_was, smk_pads_was;
static volatile uint32_t smk_again, smk_again_o;    /* a key's bit turns over when it is struck again before it was all the way up */
static volatile uint32_t smk_out, smk_out_hit; /* the outer ten: bits 0..4 the five on the left, 5..9 on the right */
#define KB_N 37u                               /* the keys that play (seq.c, chord.c) */
static uint8_t smk_v[KB_N];                    /* each one's last velocity */

static inline uint32_t smk_key_of_pad(uint32_t p)       /* the key a pad plays: pads 0..7 are the top row, 8..15 the bottom */
{
    return smk_drums ? p ^ 8u : SMK_LOWER[p ^ 8u];
}

/* the scan (TIMER5, in fm1_input_tick's place): the hardware's own, then its keys and pads as the keys that play */
static void smk_input_tick(void)
{
    uint32_t pads, now, out, p, k, again, m;
    fm1_input_tick();
    now = (fm1_in.keys37_lo >> FM1_KEY_FM1_FIRST) & 0x7FFFFFFu;
    out = (fm1_in.keys37_lo & 31u) | (fm1_in.keys37_hi & 31u) << 5;
    again = fm1_in.keys37_retrig_lo | fm1_in.keys37_retrig_hi;
    for (m = now & ~smk_was; m; m &= m - 1u) {
        k = (uint32_t)__builtin_ctz(m);
        smk_v[k] = fm1_in.key_vel[k + FM1_KEY_FM1_FIRST];
    }
    for (m = out & ~smk_out_was; m; m &= m - 1u) {
        k = (uint32_t)__builtin_ctz(m);
        smk_v[27u + k] = fm1_in.key_vel[k < 5u ? k : k + 27u];
    }
    if (again) {
        uint32_t a = (fm1_in.keys37_retrig_lo >> FM1_KEY_FM1_FIRST) & 0x7FFFFFFu;
        uint32_t o = (fm1_in.keys37_retrig_lo & 31u) | (fm1_in.keys37_retrig_hi & 31u) << 5;
        fm1_in.keys37_retrig_lo = fm1_in.keys37_retrig_hi = 0;
        smk_again ^= a;
        smk_again_o ^= o;
        for (; a; a &= a - 1u) {
            k = (uint32_t)__builtin_ctz(a);
            smk_v[k] = fm1_in.key_vel[k + FM1_KEY_FM1_FIRST];
        }
        for (; o; o &= o - 1u) {
            k = (uint32_t)__builtin_ctz(o);
            smk_v[27u + k] = fm1_in.key_vel[k < 5u ? k : k + 27u];
        }
    }
    pads = fm1_in.pads;
    if (pads != smk_pads_was) {
        for (p = 0; p < FM1_NPAD; p++) {
            m = 1u << p;
            if (pads & ~smk_pads_was & m) {
                if (smk_mode != SMK_KEYS) {
                    smk_ui_down |= m;
                    smk_ui_hit |= m;
                    continue;
                }
                k = smk_key_of_pad(p);
                smk_pad_k[p] = (uint8_t)(k + 1u);
                smk_v[k] = fm1_in.pad_vel[p];
                if ((smk_was >> k) & 1u)       /* (its key is down already: the note starts anew) */
                    smk_again ^= 1u << k;
            } else if (!(pads & m)) {
                smk_pad_k[p] = 0;
                smk_ui_down &= ~m;
            }
        }
        smk_pads_was = pads;
    }
    if (pads)
        for (p = 0; p < FM1_NPAD; p++)
            if (smk_pad_k[p])
                now |= 1u << (smk_pad_k[p] - 1u);
    fm1_in.notes = now;
    fm1_in.notes_pressed |= now & ~smk_was;
    smk_was = now;
    smk_out = out;
    smk_out_hit |= out & ~smk_out_was;
    smk_out_was = out;
}
#define fm1_input_tick smk_input_tick

/* the keys for the note code, once a block: one struck again before it was all the way up reads as up this once, so its
 * note ends and the next block starts it anew. *out: the outer ten */
static inline uint32_t smk_notes(uint32_t *out)
{
    static uint32_t seen, seen_o;              /* (each side writes its own words: the scan may come in between) */
    uint32_t now = smk_again, a = now ^ seen, no = smk_again_o, o = no ^ seen_o;
    seen = now;
    seen_o = no;
    *out = smk_out & ~o;
    return fm1_in.notes & ~a;
}
/* the main loop: what was pressed since it last asked */
static uint32_t smk_take(volatile uint32_t *hit)
{
    uint32_t l = fm1__lock(), h = *hit;
    *hit = 0;
    fm1__unlock(l);
    return h;
}

/* before the scan starts: the pads, faders, wheels and battery are read one a tick (the maker's firmware's own timing) */
static void smk_input_start(void) { fm1_an.con = (uint16_t)FM1_ADC_CON(5, 4); }

static int32_t smk_volume = 640;               /* 0..1023, as the FM-1's pot reads: K8 */
