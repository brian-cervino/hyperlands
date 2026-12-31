/* SPDX-License-Identifier: GPL-3.0-only */
/* The SMK-37's keys as notes (seq.c keyboard_block's place; the audio interrupt, once a block). All 37 play on every page and
 * with any button held: no page takes a key away. Key 0..26 are the FM-1's, played as there; 27..31 are the five to the left
 * of them, 32..36 the five to the right.
 * The pedal: a synth key let go while it is down sounds on until it comes up (for the ARP the key is still held). */
static uint32_t kb_prev_o, hold_out[NTRK];               /* (as kb_prev, hold_keys: the outer ten) */
static volatile uint8_t smk_dhit;                        /* the drum struck last on a drum track, its lane + 1 (the pages choose it) */
/* the outer keys on drums: white keys KICK SNARE CLAP from the left, black ones CLOSED HAT, OPEN HAT, on both sides
 * (C C# D D# E; G# A A# B C). Lanes: eng_drum.c OW_DKEY */
static const uint8_t SMK_OUT_LANE[10] = {0, 1, 2, 5, 4, 1, 0, 5, 2, 4};

static uint32_t smk_key_note(const track_t *t, uint32_t k)
{
    if (k < 27u)
        return kb_map(t, k);
    if (drum_track(t))
        return OW_DKEY[SMK_OUT_LANE[k - 27u]];
    return kb_pitch(t, k < 32u ? k - 32u : k - 5u, song.octave);   /* (-5 .. -1, 27 .. 31) */
}
/* The pedal's jack, once a block. What it reads at rest is learned after the start-up, so a pedal that closes and one that
 * opens both work; down is far from there, for two blocks. */
#define SMK_PED_DOWN 350
#define SMK_PED_UP 200
static uint8_t smk_ped;                                  /* it is down */
static uint32_t ped_lo, ped_hi;                          /* the keys let go since that sound on (ped_hi: the outer ten) */
static void smk_pedal_block(void)
{
    static int32_t rest = -1, was;
    static uint32_t still, flip;
    int32_t v = fm1_in.pedal_raw, d;
    if (rest < 0) {
        if (v > was + 24 || v < was - 24 || !still) {
            was = v;
            still = fm1_ms | 1u;
        }
        if (!kb_boot_hold && (int32_t)(fm1_ms - still) > 300)
            rest = v;
        return;
    }
    d = v > rest ? v - rest : rest - v;
    flip = (smk_ped ? d < SMK_PED_UP : d > SMK_PED_DOWN) ? flip + 1u : 0u;
    if (flip >= 2u) {
        smk_ped ^= 1u;
        flip = 0;
    }
}
static int smk_ped_has(uint32_t k) { return (int)((k < 27u ? ped_lo >> k : ped_hi >> (k - 27u)) & 1u); }
static void smk_ped_off(uint32_t k)                      /* key k's note, kept by the pedal, ends */
{
    if (k < 27u)
        ped_lo &= ~(1u << k);
    else
        ped_hi &= ~(1u << (k - 27u));
    key_off(k, &trk[kb_trk[k] % NTRK]);
}
/* key_on asks: does note x sound already? One that only the pedal keeps is ended first, so it is struck again */
static int smk_sounds(track_t *t, uint32_t x)
{
    uint32_t k, i;
    if (drum_track(t))
        return 0;                                        /* (a drum struck on another key: again) */
    if (ped_lo | ped_hi) {
        for (k = 0; k < KB_N; k++)
            if (smk_ped_has(k) && kb_trk[k] == trk_index(t))
                for (i = 0; i < kb_chn[k]; i++)
                    if (kb_chord[k][i] == x) {
                        kb_chord[k][i] = kb_chord[k][--kb_chn[k]];   /* (the pedal's key gives up this note only) */
                        if (!midi_local_held(t, x)) {
                            input_off(t, x);
                            if (!(ow_mout & 2u))
                                midi_out_event(0x08u | (0x80u | trk_midi_ch(trk_index(t))) << 8 | x << 16);
                        }
                        break;
                    }
    }
    return midi_local_held(t, x);
}

static uint32_t *smk_hold_of(uint32_t t, uint32_t k, uint32_t *m)  /* the word and the bit of key k in track t's held ones */
{
    *m = 1u << (k < 27u ? k : k - 27u);
    return k < 27u ? &hold_keys[t] : &hold_out[t];
}

static void keyboard_block(void)
{
    uint32_t out, cur = smk_notes(&out), ch = cur ^ kb_prev, cho = out ^ kb_prev_o, k, m, h, *w;
    if (ow_hold_off) {                                   /* HOLD off: the track's held notes end */
        for (h = 0; h < NTRK; h++)
            if ((ow_hold_off >> h) & 1u) {
                for (k = 0; k < KB_N; k++)
                    if (*(w = smk_hold_of(h, k, &m)) & m) {
                        key_off(k, &trk[h]);
                        kb_note[k] = KB_SILENT;          /* (a key still down: its release ends nothing) */
                    }
                hold_keys[h] = hold_out[h] = 0;
            }
        ow_hold_off = 0;
    }
    smk_pedal_block();
    if (!smk_ped && (ped_lo | ped_hi))                   /* it came up */
        for (k = 0; k < KB_N; k++)
            if (smk_ped_has(k))
                smk_ped_off(k);
    if (!(ch | cho))
        return;
    for (k = 0; k < KB_N; k++) {
        int down;
        if (!((k < 27u ? ch >> k : cho >> (k - 27u)) & 1u))
            continue;
        down = (int)((k < 27u ? cur >> k : out >> (k - 27u)) & 1u);
        if (!down) {
            if (kb_note[k] != KB_SILENT && !(*(w = smk_hold_of(kb_trk[k] % NTRK, k, &m)) & m)) {   /* (HOLD: latched) */
                if (!smk_ped || drum_track(&trk[kb_trk[k] % NTRK]))
                    key_off(k, &trk[kb_trk[k] % NTRK]);
                else if (k < 27u)
                    ped_lo |= m;
                else
                    ped_hi |= m;
            }
            continue;
        }
        if (smk_ped_has(k))                              /* struck again under the pedal */
            smk_ped_off(k);
        kb_trk[k] = song.sel;                            /* the selected track; the key-up goes to the same one */
        kb_note[k] = KB_SILENT;
        if (kb_boot_hold || kb_asleep || song.grid)      /* the start-up; SCREEN OFF: it only wakes the screen */
            continue;
        for (h = 0; h < NTRK && !(*(w = smk_hold_of(h, k, &m)) & m); h++)
            ;
        if (h < NTRK) {                                  /* HOLD: a key that holds a note (on any track) lets it go */
            key_off(k, &trk[h]);
            *w &= ~m;
            continue;
        }
        kb_note[k] = (uint8_t)smk_key_note(&trk[song.sel % NTRK], k);
        if (kb_note[k] == KB_SILENT)
            continue;
        key_on(k, &trk[kb_trk[k] % NTRK]);
        if (drum_track(&trk[kb_trk[k] % NTRK]))
            smk_dhit = (uint8_t)(1u + (k < 27u ? k : SMK_OUT_LANE[k - 27u]));
        if (((ow_hold >> kb_trk[k]) & 1u) &&
            __builtin_popcount(hold_keys[kb_trk[k] % NTRK]) + __builtin_popcount(hold_out[kb_trk[k] % NTRK]) < 4) {
            w = smk_hold_of(kb_trk[k] % NTRK, k, &m);
            *w |= m;                                     /* HOLD: it latches */
        }
    }
    kb_prev = cur;
    kb_prev_o = out;
}
