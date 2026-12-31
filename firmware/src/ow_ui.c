/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): our SEQ page (the browser prototype is
 * the reference). It takes over the keys, KNOB 1..4, SEQ and REC while it is up, and draws the whole screen under
 * Felucca's top bar; underneath, Felucca's step engine plays (seq.c: a NOTE step + the TIE steps after it = a note and
 * its length, up to 4 notes a step, the step's velocity, accent, slide, ratchet, chance; drum hits per lane, their
 * accents). PRESETS, SELECT, ALGORITHM, PLAY, OCT and the other page buttons stay Felucca's (a page button leaves it).
 *
 *   SEQ tapped (any page): this page. White keys 1..16 = the steps of the bar shown.
 *   Synth track: tap an empty step = a note there (selected); a note's step = select it; the selected one again =
 *     delete it. KNOB 1 BAR, 2 LENGTH, 3 PITCH, 4 VELOCITY: of the selected note, or (none) what new notes get.
 *     Black keys on the selected step: 1-3 ratchet x2 x3 x4 (again: off), 4 / 5 octave down / up, 6 slide,
 *     7 accent, 8 chance 100 -> 75 -> 50 -> 25, 9 copy (held 0.5 s: the bar), 10 paste, 11 clear (held: the
 *     whole track, CLR again within 3 s).
 *   Drum track: black keys 1..8 pick the drum (and play it); a white key toggles it on the step (a hit held 0.4 s
 *     is selected, not removed); 9 roll x2 x3 x4, 10 accent, 11 chance, for the selected hit's step.
 *   REC, stopped, synth track: STEP REC: keys pressed together go into the cursor step; the last one let go moves
 *     the cursor on by the note length. REC playing: Felucca's live recording (the keys play and record).
 *   SEQ held: the song: KNOB 2 TEMPO, KNOB 3 LENGTH (1..4 bars, every track; longer copies what is there).
 * Not yet (later installs): 32 bars, per-hit drum length / pitch / velocity, the drum fill, the rhythms list. */

#include "ow_gfx.c"                     /* the vector drawing (h1's, MIT): HOME's world */
typedef char ow_frame_fits[sizeof cv_px >= FB_W * FB_H ? 1 : -1];

/* the prototype's colours (LC): each layer's colour, light, dark and background */
#define OW_RGB(r, g, b) ((uint16_t)(((r) >> 3) << 11 | ((g) >> 2) << 5 | ((b) >> 3)))
/* (Dec 16, later) each
 * family its colour, easy to remember: UNDER BASS amber, GROUND DRUMS cream, ATMO PAD teal, SKY LEAD ice blue, STORM TEXTURE violet, KEYS
 * rose (new: in the world's palette it takes the retired worlds' DAWN place) */
enum { LY_UNDER, LY_GROUND, LY_ATMO, LY_SKY, LY_STORM, LY_KEYS, LY_N };
/* the colours: Hyperlands' here, or a style's own look (STYLE_LOOK: a file that gives all these names, one set a
 * song if it likes; STYLE_LOOK_FOLLOW puts the song's in use before anything is drawn). OW_FULL: the strongest ink; OW_GR: a grey */
#ifdef STYLE_LOOK
#include STYLE_LOOK
#else
static const uint16_t LY_COL[LY_N] = {STYLE_COLOURS};
static const uint16_t LY_LIGHT[LY_N] = {STYLE_COLOURS_LIGHT};
#define OW_GREEN OW_RGB(0x5b, 0xe3, 0x8a)
#define OW_YELLOW OW_RGB(0xff, 0xd1, 0x66)
#define OW_MUTE OW_RGB(0xc8, 0x39, 0x2b)
#define OW_MUTED OW_MUTE                                   /* a muted track in an ARRANGE row, beside those that play */
/* the layers' darker and background colours (the prototype's LC .d / .bg) */
static const uint16_t LY_DIM[LY_N] = {STYLE_COLOURS_DIM};
static const uint16_t LY_BGC[LY_N] = {STYLE_COLOURS_BG};
static const uint16_t LY_BGK[LY_N] = {0, 0, 0, 0, 0, 0};
#define LY_BG (ow_bw ? LY_BGK : LY_BGC)                    /* (B & W: true black, this LCD shows a dark grey as murk) */
#define HW_BAR OW_RGB(0x05, 0x07, 0x0a)
#define HW_PHOS OW_RGB(0x7d, 0xff, 0xb0)
#define HW_WHITE OW_RGB(0xe8, 0xec, 0xf2)
#define HW_DIMT OW_RGB(0x6b, 0x76, 0x85)
#define OW_BLACK OW_RGB(0x01, 0x03, 0x02)                   /* (our pages' black) */
#define OW_FULL 0xFFFFu
#define OW_GR(r, g, b) OW_RGB(r, g, b)
#define OW_REC T_REC
#define OW_MID T_MID
#define OW_KNOB_W 58                                      /* a value wider than this: the smaller letters */
#define OW_SELBG(l) LY_BG[l]                                /* a chosen row */
#define OW_ROW_W OW_RGB(0x15, 0x1c, 0x26)                  /* (the prototype's piano roll: white-key rows .. */
#define OW_ROW_B OW_RGB(0x0d, 0x12, 0x19)                  /* .. black-key rows, the C rows and beats, the steps) */
#define OW_ROW_C OW_RGB(0x2c, 0x3a, 0x4d)
#define OW_ROW_S OW_RGB(0x19, 0x21, 0x2c)
#endif
/* (Dec 16) the song's sections' colours, A..H (round 2: six, KEYS's rose too) */
static const uint8_t OW_SEC_LY[ARR_NSEC] = {LY_SKY, LY_ATMO, LY_UNDER, LY_STORM, LY_KEYS, LY_GROUND, LY_SKY, LY_ATMO};
#define OW_BANK_X 16                                       /* (Dec 16) OCT's bank box (ow_bank_box) */
#define OW_BANK_Y 94
#define OW_BANK_W 208
#define OW_BANK_H 52
#define OW_TOP H_HEAD                    /* the content: under Felucca's top bar .. */
#define G_WORLD G_ENGGO                  /* the song's WORLD (params.c), 0 DESERT 1 FROST .. */
#ifndef OW_OLD_WORLDS2
#define OW_OLD_WORLDS2 0                 /* (Dec 16) DESERT FROST RIFT ORBIT TUNNEL PYLONS AURORA MERIDIAN CALDERA ASHFALL: retired, their code kept */
#endif
#define OW_NWORLD 28                     /* (the worlds: DESERT, FROST, GIANT, HORIZON, NEBULA, RIFT, ETHER, ORBIT, TUNNEL,
                                          * PULSAR, PYLONS) */
/* (Dec 7) the worlds offered, in KNOB 4's order;
 * GIANT, HORIZON, NEBULA retired (Dec 8: their code removed), a song saved with one shows ETHER */
#define OW_WOFF 15u                      /* (Dec 16) WORLD OFF: HOME
                                          * shows the tracks as rows (hw_home_off); saved with the song like any world */
#define OW_HOMEOFF() ((uint32_t)song.g[G_WORLD] == OW_WOFF)   /* (the song's WORLD OFF) */
#define OW_NWOFFER 6u
static const uint8_t OW_WORLDS[OW_NWOFFER] = {STYLE_WORLD_ORDER};   /* (Dec 16, later: DUST out) (Dec 16, final: OFF ETHER PULSAR CHROMA
                                                          * IRIS HALO DUST; GRID WIRE STREAM and the prototypes out) */   /* (Dec 16: ETHER and PULSAR
                                                          * kept, CHROMA GRID WIRE STREAM new, the ten scene worlds retired) */
static uint32_t ow_trk_cat(const track_t *t);                 /* (the song view's WORLD OFF preview: its rows' colours) */
static uint32_t ow_layer(uint32_t c);   /* (Dec 8, later: AURORA MERIDIAN CALDERA ASHFALL) */   /* ETHER, FROST, RIFT, DESERT; (Dec 8) ORBIT, TUNNEL,
                                                                       * PULSAR, PYLONS */
static uint32_t ow_world(void)
{
    uint32_t w = (uint32_t)song.g[G_ENGGO];
    return w == 9u || w == 16u || w == 24u || w == 25u ? w : 6u;   /* (DUST, 26, out: a song saved with it shows ETHER) */   /* (Dec 16, final: ETHER PULSAR CHROMA HALO
                                                          * IRIS DUST; any other stored value shows ETHER) */   /* (Dec 16: ETHER PULSAR CHROMA GRID WIRE STREAM; a song
                                                          * saved with a retired world shows ETHER) */
}
#define HW_Y0 18                         /* the prototype's top bar: 18 px; the world, the pages under it */
#define OW_BAR_Y 210                     /* .. down to the knob bar (30 px, the prototype's) */
#define OW_INFO_H 18                     /* the info line at the content's top */
#define OW_HOLD_MS 500u                  /* CPY / CLR held */
#define OW_DHOLD_MS 400u                 /* a drum hit held: selected, not removed */
/* (Dec 7: a firm tap of 0.3 s was a hold) every view held open: the HOLD setting,
 * as the layers (panel.c HOLD_MS, 0.5 s by default) */
static uint32_t ow_hold_ms(void) { return HOLD_MS[settings_hold % 4u]; }
#if BOARD_SMK37                             /* GLO's LONG PRESS sets every hold there; a press that is none is a tap */
#define OW_LONG(ms) ow_hold_ms()
#else
#define OW_LONG(ms) (ms)
#endif
#define OW_SEQ_MS ow_hold_ms()           /* SEQ held this long (or a knob turned): the song view */
#define OW_FOLLOW_MS 1000u               /* (Dec 15) SEQ follows the playing bar once the panel rests this long */

static const uint8_t OW_LEN[] = {1, 2, 3, 4, 6, 8, 12, 16, 32};
static const char *const OW_LEN_NAME[] = {"1/16", "1/8", "1/8.", "1/4", "1/4.", "1/2", "1/2.", "1 BAR", "2 BARS"};
#define OW_NLEN (sizeof OW_LEN / sizeof OW_LEN[0])

static struct {
    uint8_t on;
    uint8_t bar;                         /* the bar the keys and the screen show, 0.. */
    int16_t sel;                         /* the selected step (synth: a note's; drums: the selected hit's), -1 none */
    uint8_t sel_lane;                    /* drums: the selected hit's lane */
    uint8_t lane;                        /* drums: the chosen drum (its row in the bank: 0..7) */
    uint8_t bank;                        /* (Dec 7) drums: the bank KNOB 2 shows: 0 the upper keys' 8, 1 white keys 1-8,
                                          * 2 white keys 9-16 (24 lanes) */
    uint8_t def_len, def_pitch, def_vel; /* what new notes get (steps, MIDI note, 1..127) */
    uint8_t srec, cursor, srec_n;        /* STEP REC: on, the cursor step, notes put into it by the keys held */
    uint8_t wr, added, sel_combo;        /* (Dec 3) synth SEQ: WRITE (1) / PLAY; a note went in with the keys held
                                          * (let go: the cursor moves on); SEL held used for the step tools */
    uint8_t trk;                         /* the track the selection belongs to */
    uint8_t clip_kind;                   /* 0 nothing copied, 1 a step, 2 a bar */
    step_t clip[16];
    uint32_t bk_t0[11];                  /* black keys 9 and 11: when pressed (0 none), bit 0: acted */
    uint32_t clr_ms;                     /* CLR held: the whole-track clear armed until then (0 none) */
    uint32_t seq_t0;                     /* SEQ: pressed at (| 1), 0 up */
    uint8_t seq_view;                    /* the song view (SEQ held) */
    int16_t dpend;                       /* drums: a hit pressed on (step), -1 none */
    uint32_t dpend_t0;
    uint8_t pick;                        /* the song view's SEQUENCE: 0 the song as it is, 1 NEW SEQ, 2..OW_NRHY a rhythm
                                          * to load, then the saved songs */
    uint32_t song_clr_ms;                /* the song view: CLR armed until then (0 none) */
    /* hold HOME: mute and solo, the four volumes (a live state, not saved) */
    uint32_t home_t0;                    /* HOME pressed at (| 1), 0 up */
    uint8_t home_combo, mute_view, mute, solo;   /* solo: bit k, track k soloed (Dec 7: any number) */
    uint32_t thr;                        /* hold HOME: the white keys holding an effect (keys 9..16) */
    uint8_t thr_e[27];
    uint32_t fx_t0;                      /* hold FX: pressed at (| 1), 0 up */
    uint8_t fx_combo, fx_view, fx_sel;   /* .. its view, the effect KNOB 1 picked (chorus delay reverb drive) */
    uint32_t glo_t0;                     /* GLO: pressed at (| 1), 0 up */
    uint8_t glo, glo_pg, glo_combo;      /* GLO's page open, which (0..OW_GLO_N - 1); held: SELECT was the tempo */
    int8_t oct_free;                     /* the octave while no OCT is down (PRESETS with OCT held: no octave change) */
    uint32_t ed_t0;                      /* EDIT: pressed at (| 1; | 2: held, a deep page opened), 0 up */
    uint8_t deep;                        /* the deep page last used: 0 AMP, 1 FILTER ENV */
    /* the CPU readout: the peak of each half second */
    uint32_t cpu_t, cpu_pk, cpu_show, cut_n, cut_t;   /* (cpu_show + 1000: a voice cut by the guard lately; + 2000: */
    uint32_t late_n, late_t;             /* the audio late (a half rendered past its deadline: a click) */
    uint32_t sig_body, sig_bar, sig_cpu; /* what was drawn last */
    uint32_t bank_t;                     /* (Dec 16) OCT + PRESETS jumped a bank at (0 none): the bank box, ow_bank_box */
    uint8_t spg, ssel, arow;             /* (Dec 16) the song view's page (0 SONG, 1 SECTIONS, 2 ARRANGE), the section and
                                          * the row chosen there (arow == arr.nrow: the END line) */
    uint8_t bank_c;                      /* .. the category it landed on */
} ow = {.sel = -1, .dpend = -1, .def_len = 1, .def_pitch = 60, .def_vel = 100, .wr = 1};

enum { OP_NONE, OP_HOME, OP_ENV, OP_FX, OP_EDIT, OP_LFO, OP_ARP, OP_CHORD, OP_AMP, OP_FENV, OP_LFO2, OP_DFX, OP_NOTES, OP_N };   /* (AMP, FENV: hold
                                         * EDIT on SYNTH / SYNTH 2: offsets of the sound's own, core.h DP_*) */
#define OP_DEST 0xFEu                    /* LFO: virtual knobs (one destination, one depth) */
#define OP_DEPTH 0xFDu
#define OP_CMIX 0xFCu                    /* HOME, FX SETUP: the circuit's MIX (127 - P_SLRATE, its dry share) */
#define OP_INS 0xF8u                     /* FX: the INSERT's amount (MIX), named by its type; OFF: a turn starts SOFT */
#define OP_DCHO 0xF4u                    /* FX tapped again on a drum track (Dec 26): the picked drum's CHORUS DELAY REVERB and */
#define OP_DDLY 0xF5u                    /* .. the track's own effect (eng_drum.c ow_dfx, in its order) */
#define OP_DREV 0xF6u
#define OP_DINS 0xF7u
#define OP_NFROM 0xF0u                   /* NOTES (LFO's third page, Dec 27): what a note sends, where, how much, which of two */
#define OP_NTO 0xF1u
#define OP_NAMT 0xF2u
#define OP_NRTE 0xF3u
#define OP_DTUNE 0xFBu                   /* ENV on a drum track (Dec 8): the picked drum's TUNE DECAY TONE (eng_drum.c ow_dk) */
#define OP_DDEC 0xFAu
#define OP_DTONE 0xF9u
static uint8_t ow_dk_sel[NTRK];
static uint8_t ow_dk_key[NTRK];                          /* (Dec 27) the key that picked it: ENV and DRUM FX name the drum
                                                         * played, not the one whose settings it borrows */
static const char *ow_ins_name(int32_t ty);
static const char *ow_ins_family(int32_t ty);
static void ow_ins_type(track_t *t, int32_t s);          /* each drum track's picked drum (a kit lane, 0..7): the last key played or picked */
static const char *const OP_TITLE[OP_N] = {"", "HOME", "ENV", "FX", "EDIT", "LFO", "ARP", "CHORD", "AMP", "FILTER ENV", "LFO MOTION", "DRUM FX", "NOTES"};
static const uint8_t OP_ID[OP_N][4] = {
    [OP_HOME] = {P_LEVEL, P_PAN, OP_CMIX, P_SPRD},
    [OP_FX] = {P_CHOR, P_DLY, P_REV, OP_INS},   /* (Dec 8: KNOB 4 the INSERT's MIX, was DRIVE) */
    [OP_LFO] = {P_LWAVE, P_LSYNC, OP_DEST, OP_DEPTH},
    [OP_DFX] = {OP_DCHO, OP_DDLY, OP_DREV, OP_DINS},
    [OP_LFO2] = {P_LTRIG, P_LRATE, P_LFADE, P_LPOL},   /* (Dec 26: an LFO that flows on, with the tempo or at
                                                            * its own speed, instead of starting over with each note) */
    [OP_NOTES] = {OP_NFROM, OP_NTO, OP_NAMT, OP_NRTE},
    [OP_ARP] = {P_AMODE, P_ARATE, P_AOCT, P_AGATE},
    [OP_CHORD] = {P_ROOT, P_SCALE, P_CHRD, P_VOIC},
    [OP_AMP] = {DP_ADEC, DP_ASUS, P_GLIDE, DP_SLOPE},
    [OP_FENV] = {DP_FAMT, DP_FATK, DP_FDEC, DP_FSUS},
};
static const char *const OP_LBL[OP_N][4] = {
    [OP_HOME] = {"VOLUME", "PAN", STYLE_EFFECT_TITLE, "WIDTH"},
    [OP_FX] = {"CHORUS", "DELAY", "REVERB", "DRIVE"},
    [OP_LFO] = {"SHAPE", "RATE", "DEST", "DEPTH"},
    [OP_DFX] = {"CHORUS", "DELAY", "REVERB", "DRIVE"},
    [OP_LFO2] = {"START", "SPEED", "FADE IN", "RANGE"},
    [OP_NOTES] = {"FROM", "TO", "AMOUNT", "ROUTE"},
    [OP_ARP] = {"MODE", "RATE", "OCTAVES", "GATE"},
    [OP_CHORD] = {"KEY", "SCALE", "STYLE", "VOICING"},
    [OP_AMP] = {"DECAY", "SUSTAIN", "GLIDE", "SLOPE"},
    [OP_FENV] = {"AMOUNT", "ATTACK", "DECAY", "SUSTAIN"},
};
static const uint8_t OP_LD[3] = {P_LD_PIT, P_LD_FLT, P_LD_AMP};   /* the LFO's own three depths: PITCH FILTER VOLUME */

static struct {
    uint8_t pg, edit2;                   /* the page (OP_*), EDIT's second page */
    uint8_t ldest[NTRK];                 /* LFO: each track's destination (mod.c MD_*) when its depth is 0; 0: the first */
    uint8_t nrt;                         /* NOTES: the route shown (0, 1) */
    uint32_t sig_body, sig_bar;
} op;

static int ow_rec_on(void);                                /* (ow_rec.c: REC long-pressed; SEQ underneath waits) */
static int ow_seq_on(void) { return ow.on && !ow.glo && !ow_rec_on() && !UI_MENU && !ui.confirm && !name_on(); }
static uint32_t ow_cpu(void);
static void ow_theme(void);
static void ow_cpu_text(int32_t y, uint16_t bg);
static void ow_cpu_fmt(char *b);

/* the saved songs: FM-1 SK's 16 (ow_song.c, U01..U16), or Felucca's 4 projects (A..D) */
#if FM1SK_SONG
#define OW_NSONG 32u   /* (Dec 16: 16 before) */
#define ow_song_used(s) song_used(s)
#define ow_song_name(s, b) song_name((s), (b))
#define ow_song_load(s) song_load(s)
#define ow_song_save_as(s, n) song_save_as((s), (n))
#else
#define OW_NSONG 4u
#define ow_song_used(s) project_used((s) & 3u)
#define ow_song_name(s, b) project_name((s) & 3u, (b))
#define ow_song_load(s) project_load((s) & 3u)
#define ow_song_save_as(s, n) project_save_as((s) & 3u, (n))
#endif
static void ow_slot_label(char *b, uint32_t s)             /* "U05" (b: 4 bytes), or "A" */
{
#if FM1SK_SONG
    b[0] = 'U';
    b[1] = (char)('0' + (s % OW_NSONG + 1u) / 10u);
    b[2] = (char)('0' + (s % OW_NSONG + 1u) % 10u);
    b[3] = 0;
#else
    b[0] = (char)('A' + (s & 3u));
    b[1] = 0;
#endif
}
static uint32_t ow_len(void) { return (uint32_t)clamp(TSEL->p[P_SLEN], 1, TSTEP); }
static uint32_t ow_nbars(void) { return (ow_len() + 15u) / 16u; }

#if BOARD_SMK37                                            /* the pages' keys are the pads (smk_pads.c); the keys play, all 37 */
#define OW_HELD smk_ui
#define OW_NKEY KB_N
#define OW_HIT(n, k) ((k) < 27u ? ((n) >> (k)) & 1u : (smk_oe >> ((k) - 27u)) & 1u)
#define OW_KNOTE(t, k) smk_key_note(t, k)
#else
#define OW_HELD fm1_in.notes
#define OW_NKEY 27u
#define OW_HIT(n, k) (((n) >> (k)) & 1u)
#define OW_KNOTE(t, k) kb_map(t, k)
#endif
/* the key of white place p (0..15) / black place p (0..10) */
static uint32_t ow_key(uint32_t black, uint32_t p)
{
    uint32_t k;
    for (k = 0; k < 27u; k++)
        if ((uint32_t)key_black(k) == black && key_place(k) == p)
            return k;
    return 0;
}

static void ow_open(void)
{
    op.pg = 0;                           /* (a track page goes) */
    if (!ow.on) {
        ow.on = 1;
        ow.sel = -1;
        ow.srec = 0;
        ow.seq_view = 0;
        ow.dpend = -1;
        ow.trk = song.sel;
        ow.bar = (uint8_t)(song.playing ? TSEL->seq_idx / 16u : 0u);
        if (ow.bar >= ow_nbars())
            ow.bar = 0;
    }
    ui.home = 1;                         /* (Felucca's page underneath: HOME, so its SEQ keys stay out of the way) */
    ui.force = 1;
}
static void ow_close(void)
{
    ow.on = 0;
    ow.srec = 0;
    ow.seq_view = 0;
    ui.force = 1;
}

/* the keys while the page is up (seq.c song.grid): a live recording: they play; drums: the lane keys play; a synth
 * track (Dec 3): they play, WRITE and PLAY alike (WRITE puts them in too), silent only while SEL is held (the black
 * keys are the step tools then) */
static uint32_t ow_keys_mode(void)
{
#if BOARD_SMK37
    return 0;
#endif
    if (ow.srec || ((song.rec >> song.sel) & 1u) || ow.seq_view)   /* (Dec 26: the song view: they play, drums too) */
        return 0;
    if (drum_track(TSEL))                                  /* (Dec 28) PLAY: every key its drum (the lower ones were silent and
                                                            * put steps in: Felucca's grid had them) */
        return ow.wr ? 1u : 0u;
    return (ui_btn >> panel.btn[B_SCL]) & 1u ? 2u : 0u;
}


/* (Dec 28) a synth
 * track in WRITE: while the song plays its keys go in where they are played, as with REC; stopped, into the cursor step. (Drums
 * in WRITE: the keys are the steps, playing or not; REC plays and records them.) seq.c rec_notes */
static uint8_t ow_live_now(void)
{
    return ow_seq_on() && !ow.seq_view && ow.wr && !drum_track(TSEL) && !UI_LAYER && !ow_mute_on() ? (uint8_t)(1u << song.sel) : 0u;
}
/* notes go into the selected track now, as they are played */
static int ow_rec_live(void)
{
    return song.playing && ((((song.rec & ~step_record_mask) >> song.sel) & 1u) || ow_live_now());
}
static uint32_t ow_kn_ms;                                  /* KNOB 1..4 turned last on SEQ */

static void ow_audition(uint32_t i)
{
    if (!song.playing && !seq_counting())
        aud_req = (i << 8 | (song.sel + 1u));
}
/* PITCH turned (Dec 3): the step heard once the knob rests (120 ms), not at every detent (a fast turn started a note,
 * or a chord, each detent: the CPU's peak) */
static struct { uint16_t i; uint32_t t; } ow_aud_later;
static void ow_audition_later(uint32_t i)
{
    ow_aud_later.i = (uint16_t)(i + 1u);
    ow_aud_later.t = fm1_ms;
}
static void ow_audition_poll(void)
{
    if (ow_aud_later.i && fm1_ms - ow_aud_later.t >= 120u) {
        ow_audition(ow_aud_later.i - 1u);
        ow_aud_later.i = 0;
    }
}

/* a note of the default pitch, velocity and length onto step i (a TIE of another note there: that note ends before it) */
static void ow_add_note(track_t *t, uint32_t i)
{
    step_t *s = &t->step[i];
    uint32_t j;
    if (s->time == ST_TIE)               /* the TIEs after it were the other note's: they go */
        for (j = i + 1u; j < ow_len() && t->step[j].time == ST_TIE; j++)
            step_clear(&t->step[j]);
    step_clear(s);
    s->time = ST_NOTE;
    s->n = 1;
    s->note[0] = ow.def_pitch;
    s->vel = ow.def_vel;
    note_set_len(t, i, ow.def_len);
}

static void ow_del_note(track_t *t, uint32_t i)
{
    note_set_len(t, i, 1);
    step_clear(&t->step[i]);
}

static uint32_t ow_len_index(uint32_t n, int32_t dir)     /* the length table's entry n snaps to, turning dir */
{
    uint32_t i;
    for (i = 0; i < OW_NLEN; i++)
        if (OW_LEN[i] == n)
            return i;
    for (i = 0; i < OW_NLEN && OW_LEN[i] < n; i++)
        ;
    return dir > 0 ? i - 1u : i;                           /* (turned up from 5: 6 is the next; down: 4) */
}

static void ow_len_name(char *b, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < OW_NLEN; i++)
        if (OW_LEN[i] == n) {
            str_cpy(b, OW_LEN_NAME[i], 12);
            return;
        }
    fmt_int(b, (int32_t)n);
    str_cpy(b + str_len(b), " STEPS", 8);
}

static void ow_edit_begin(track_t *t) { step_undo_take(t, 0); }
static void ow_edit_end(track_t *t) { motion_undo_done(t); }

/* ------------------------------------------------------------ the keys --- */
static void ow_paste(track_t *t)
{
    uint32_t j;
    if (ow.clip_kind == 2u) {                              /* a bar: into the bar shown */
        ow_edit_begin(t);
        for (j = 0; j < 16u && ow.bar * 16u + j < ow_len(); j++)
            t->step[ow.bar * 16u + j] = ow.clip[j];
        ow_edit_end(t);
        ui_message("BAR PASTED");
    } else if (ow.clip_kind == 1u && ow.sel >= 0) {
        ow_edit_begin(t);
        note_set_len(t, (uint32_t)ow.sel, 1);
        t->step[ow.sel] = ow.clip[0];
        t->step[ow.sel].time = ST_NOTE;
        note_set_len(t, (uint32_t)ow.sel, ow.clip[1].vel ? ow.clip[1].vel : 1u);
        ow_edit_end(t);
        ui_message("STEP PASTED");
    }
}

/* a black key of a synth track (place p 0..10) pressed */
/* (Dec 20) a press's time, its low three bits clear: the buttons keep
 * their flags there (bit 1 held or a menu opened, bit 2 a view opened). Kept as fm1_ms | 1, the clock's own bits 1 and
 * 2 read as those flags: on the device (fm1_ms counts every millisecond) HOME ignored ~3 taps in 4, EDIT SEL GLO SAVE
 * ~1 in 2; the host's 16 ms frames hid it. */
#define OW_T0() ((fm1_ms & ~7u) | 1u)
static void ow_synth_black(uint32_t p)
{
    track_t *t = TSEL;
    step_t *s = ow.sel >= 0 ? &t->step[ow.sel] : 0;
    uint32_t i;
    if (p == 8u || p == 10u) {                             /* CPY, CLR: on release or when held (ow_black_holds) */
        ow.bk_t0[p] = OW_T0();
        ow.bk_t0[p] &= ~2u;
        return;
    }
    if (p == 9u) {
        ow_paste(t);
        return;
    }
    if (!s) {
        ui_message("SELECT A STEP");
        return;
    }
    ow_edit_begin(t);
    if (p <= 2u) {                                         /* x2 x3 x4, again off */
        step_set_ratchet(s, step_ratchet(s) == p + 2u ? 1u : p + 2u);
    } else if (p <= 4u) {                                  /* OC- OC+ */
        int32_t d = p == 3u ? -12 : 12;
        for (i = 0; i < s->n; i++)
            if ((int32_t)s->note[i] + d < 0 || (int32_t)s->note[i] + d > 127)
                d = 0;
        for (i = 0; i < s->n; i++)
            s->note[i] = (uint8_t)(s->note[i] + d);
        ow_audition((uint32_t)ow.sel);
    } else if (p == 5u) {
        s->flags ^= SF_SLIDE;
    } else if (p == 6u) {
        s->flags ^= SF_ACCENT;
    } else if (p == 7u) {                                  /* 100 -> 75 -> 50 -> 25 -> 100 */
        uint32_t c = step_chance(s);
        step_set_chance(s, c > 75u ? 75u : c > 50u ? 50u : c > 25u ? 25u : 100u);
    }
    ow_edit_end(t);
}

static uint32_t ow_lanes(const step_t *s);               /* (the drum lanes: below) */
static void ow_ledit(track_t *t, uint32_t i, uint32_t L, uint32_t what, int32_t v);
#define OW_DCHANCE 2                                       /* (ow_ledit's, below) */
/* CPY and CLR: a tap acts when let go, a hold when it has been held 0.5 s */
static void ow_black_holds(void)
{
    track_t *t = TSEL;
    uint32_t p, held;
    int drum = drum_track(t);
    for (p = drum ? 10u : 8u; p <= 10u; p += 2u) {
        uint32_t t0 = ow.bk_t0[p], k = ow_key(1, p);
        if (!t0)
            continue;
        held = (OW_HELD >> k) & 1u;
        if (held && !(t0 & 2u) && fm1_ms - (t0 & ~3u) >= OW_HOLD_MS) {
            ow.bk_t0[p] |= 2u;                             /* the hold acts once */
            if (p == 8u) {
                uint32_t j;
                for (j = 0; j < 16u; j++)
                    ow.clip[j] = ow.bar * 16u + j < ow_len() ? t->step[ow.bar * 16u + j] : (step_t){0};
                ow.clip_kind = 2;
                ui_message("BAR COPIED");
            } else {                                       /* (Dec 7, Notes 5: the track's clear is REC's page's: ow_rec.c) */
                ow.bk_t0[p] &= ~2u;                        /* .. a held CLR is a tap */
            }
        } else if (!held) {
            if (!(t0 & 2u)) {                              /* a tap */
                if (p == 8u && ow.sel >= 0) {
                    ow.clip[0] = t->step[ow.sel];
                    ow.clip[1].vel = (uint8_t)note_len(t, (uint32_t)ow.sel);   /* (its length) */
                    ow.clip_kind = 1;
                    ui_message("STEP COPIED");
                } else if (p == 10u && ow.clr_ms && fm1_ms < ow.clr_ms) {
                    ow_edit_begin(t);
                    track_defaults_steps(t);
                    ow_edit_end(t);
                    ow.clr_ms = 0;
                    if (drum)
                        ow.sel = -1;                       /* (a synth track: the cursor stays) */
                    ui_message("TRACK CLEARED");
                } else if (p == 10u && drum) {             /* drums: the selected hit's chance */
                    if (ow.sel >= 0 && ((ow_lanes(&t->step[ow.sel]) >> ow.sel_lane) & 1u)) {
                        ow_edit_begin(t);
                        ow_ledit(t, (uint32_t)ow.sel, ow.sel_lane, OW_DCHANCE, 0);
                        ow_edit_end(t);
                    } else {
                        ui_message("SELECT A HIT");
                    }
                } else if (p == 10u && ow.sel >= 0) {
                    ow_edit_begin(t);
                    ow_del_note(t, (uint32_t)ow.sel);
                    ow_edit_end(t);
                    if (drum)
                        ow.sel = -1;
                    ui_message("STEP CLEARED");
                } else if (p == 8u) {
                    ui_message("SELECT A STEP");
                }
            }
            ow.bk_t0[p] = 0;
        }
    }
    if (ow.clr_ms && fm1_ms >= ow.clr_ms)
        ow.clr_ms = 0;
}

/* (Dec 7) 24 drum lanes: the
 * drum keyboard's first 24 keys in order (eng_drum.c OW_DKEY: F KICK, F# CLOSED HAT, G SNARE ..), in 3 banks of 8 and one of 3 (Dec 27: 27) (KNOB
 * 2), the upper keys 1-8 the drum in the bank, the lower keys its 16 steps. A key whose note is one of the kit's 8 own
 * drums (DRUM_LANE_NOTE: kick, snare, clap, the hats, low tom, rim, cowbell) is that drum's hit; the others are the
 * step's notes (up to 4 a step: as live recording and the songs keep them) */
static uint8_t ow_ln_tab[OW_NDL], ow_hk_tab[NLANE];
static int8_t ow_la_tab[OW_NDL];
static void ow_ltab(void)                                  /* (once: each lane's note, its hit lane; each hit's lane) */
{
    uint32_t L, n, l;
    if (ow_ln_tab[0])
        return;
    for (L = 0; L < OW_NDL; L++) {
        n = OW_DKEY[L];
        l = drum_lane(n);
        ow_la_tab[L] = (int8_t)(n == DRUM_LANE_NOTE[l] ? (int32_t)l : -1);
        if (ow_la_tab[L] >= 0)
            ow_hk_tab[l] = (uint8_t)L;
        ow_ln_tab[L] = (uint8_t)n;
    }
}
static uint32_t ow_lnote(uint32_t L) { ow_ltab(); return ow_ln_tab[L % OW_NDL]; }   /* lane L's note */
static int32_t ow_lalias(uint32_t L) { ow_ltab(); return ow_la_tab[L % OW_NDL]; }   /* the hit it is, -1 a note */
static uint32_t ow_glane(void)                            /* the chosen drum's lane, 0..26 (the last bank has 3) */
{
    uint32_t L = ow.bank * 8u + ow.lane;
    return L < OW_NDL ? L : OW_NDL - 1u;
}
/* the lane a note shows on: its own key's, else (another map's note, MIDI's, a synth part's left from before the track
 * became drums) its drum's lane */
static uint32_t ow_note_lane(uint32_t note)
{
    uint32_t L;
    ow_ltab();
    for (L = 0; L < OW_NDL && (ow_ln_tab[L] != note || ow_la_tab[L] >= 0); L++)
        ;
    return L < OW_NDL ? L : ow_hk_tab[drum_lane(note) % NLANE];
}
/* the lanes step s plays (bit L); a note on no lane (another map's, MIDI's) shows on its drum's lane */
static uint32_t ow_lanes(const step_t *s)
{
    uint32_t m = 0, i, L;
    if (s->time != ST_NOTE)
        return 0;
    ow_ltab();
    for (i = 0; i < NLANE; i++)
        if ((s->hit >> i) & 1u)
            m |= 1u << ow_hk_tab[i];
    for (i = 0; i < s->n && i < 4u; i++)
        m |= 1u << ow_note_lane(s->note[i]);
    return m;
}
/* (Dec 28) the drum of lane L at step s, with its
 * own accent, roll, chance and velocity (ow_dset.c). 1: it plays there */
static int ow_lget(const step_t *s, uint32_t L, ds_hit_t *h)
{
    ds_step_t d;
    uint32_t i;
    *h = (ds_hit_t){0, 0, 0, 1, 96};
    if (s->time != ST_NOTE)
        return 0;
    ds_open(s, &d);
    for (i = 0; i < d.n && ow_note_lane(d.h[i].note) != L; i++)
        ;
    if (i == d.n)
        return 0;
    *h = d.h[i];
    return 1;
}
static uint32_t ow_hchance(const ds_hit_t *h)              /* its chance, % */
{
    step_t s = {{0}};
    s.probability = h->chance;
    return step_chance(&s);
}
static uint32_t ow_laccs(const step_t *s)                  /* .. and which are accented */
{
    ds_step_t d;
    uint32_t a = 0, i;
    if (s->time != ST_NOTE)
        return 0;
    ds_open(s, &d);
    for (i = 0; i < d.n; i++)
        if (d.h[i].acc)
            a |= 1u << ow_note_lane(d.h[i].note);
    return a;
}
static void ds_tidy(void);                                 /* (ow_song.c: room for more, from sets nothing uses) */
static int ow_dclose(step_t *s, const ds_step_t *d)
{
    int ok;
    ds_tidy();
    fm1_irq_off();                                         /* (the sequencer reads both) */
    ok = ds_close(s, d, 0);
    fm1_irq_on();
    return ok;
}
/* the drum of lane L at step i: its accent toggled, the next roll, the next chance, or its velocity v louder */
enum { OW_DACC, OW_DROLL, OW_DVEL = 3 };                 /* (OW_DCHANCE 2: above) */
static void ow_ledit(track_t *t, uint32_t i, uint32_t L, uint32_t what, int32_t v)
{
    step_t *s = &t->step[i % TSTEP];
    ds_step_t d;
    ds_hit_t h;
    uint32_t j, c;
    if (!ow_lget(s, L, &h))
        return;
    if (what == OW_DACC)
        h.acc = !h.acc;
    else if (what == OW_DROLL)
        h.roll = (uint8_t)(h.roll >= 4u ? 1u : h.roll + 1u);
    else if (what == OW_DCHANCE) {
        c = ow_hchance(&h);
        h.chance = (uint8_t)(c > 75u ? 75u : c > 50u ? 50u : c > 25u ? 25u : 0u);
    } else
        h.vel = (uint8_t)clamp(h.vel + v, 1, 127);
    ds_open(s, &d);
    for (j = 0; j < d.n; j++)
        if (ow_note_lane(d.h[j].note) == L) {
            h.note = d.h[j].note;
            d.h[j] = h;
        }
    if (!ow_dclose(s, &d))
        ui_message("TOO MANY DIFFERENT HITS");
}
/* (Dec 28) drum n put into step s, plain (no accent, x1, 100 %), at the step's velocity; the others as they are. 0: an
 * empty step, or no room for one more that differs (then as before: it takes the step's roll and chance) */
static int ow_ladd(step_t *s, uint32_t n)
{
    ds_step_t d;
    uint32_t k;
    if (!s->n && !s->hit)
        return 0;
    ds_open(s, &d);
    for (k = 0; k < d.n; k++)
        if (d.h[k].note == n)
            return 1;
    if (d.n >= 4u + NLANE)
        return 0;
    d.h[d.n++] = (ds_hit_t){(uint8_t)n, 0, 0, 1, (uint8_t)(s->vel ? s->vel : 96u)};
    return ow_dclose(s, &d);
}
/* .. every drum that shows on lane L out of it; 0: the last ones, or no room (then as before) */
static int ow_ldel(step_t *s, uint32_t L)
{
    ds_step_t d;
    uint32_t k, j = 0;
    ds_open(s, &d);
    for (k = 0; k < d.n; k++)
        if (ow_note_lane(d.h[k].note) != L)
            d.h[j++] = d.h[k];
    d.n = (uint8_t)j;
    return j && ow_dclose(s, &d);
}
/* lane L of step i on (1), off (0), toggled (2); the step's other lanes as they are */
static void ow_lset(track_t *t, uint32_t i, uint32_t L, uint32_t on)
{
    step_t *s = &t->step[i % TSTEP];
    int32_t a = ow_lalias(L);
    uint32_t k, n = ow_lnote(L);
    if (on == 2u)
        on = !((ow_lanes(s) >> L) & 1u);
    if (s->time != ST_NOTE) {                              /* a REST or a TIE: an empty step */
        if (!on)
            return;
        step_clear(s);
        s->time = ST_NOTE;
    }
    if (!on && ow_ldel(s, L))
        return;
    if (a >= 0) {                                          /* an upper drum: its hit */
        if (on && ow_ladd(s, n))
            return;
        if (on)
            s->hit |= (uint8_t)(1u << a);
        else {
            s->hit &= (uint8_t)~(1u << a);
            s->acc &= (uint8_t)~(1u << a);
        }
    } else {                                               /* a white key's sound: a note of the step */
        for (k = 0; k < s->n && s->note[k] != n; k++)
            ;
        if (on && k == s->n) {
            if (s->n >= 4u) {
                ui_message("4 OF THESE SOUNDS A STEP");
                return;
            }
            if (ow_ladd(s, n))
                return;
            s->note[s->n++] = (uint8_t)n;
        } else if (!on && k < s->n) {
            for (; k + 1u < s->n; k++)
                s->note[k] = s->note[k + 1u];
            s->note[--s->n] = 0;
        }
    }
    if (!on) {                                             /* (Dec 20: a synth part's notes left on a track
                                                            * made drums could not be removed) off: every note that
                                                            * shows on this lane goes, not only the lane's own */
        uint32_t j = 0;
        for (k = 0; k < s->n; k++)
            if (ow_note_lane(s->note[k]) != L)
                s->note[j++] = s->note[k];
        for (k = j; k < 4u; k++)
            s->note[k] = 0;
        s->n = (uint8_t)j;
    }
    if (!s->n && !s->hit)
        step_clear(s);
}
static void ow_lacc(track_t *t, uint32_t i, uint32_t L)   /* lane L's accent at step i, toggled (on: the hit too) */
{
    if (!((ow_lanes(&t->step[i % TSTEP]) >> L) & 1u))
        ow_lset(t, i, L, 1);
    ow_ledit(t, i, L, OW_DACC, 0);
}
/* lane L's name: the kit's own drum's (a kit names its 8), else the key's (CRASH, MID TOM ..); abbr: the grid's */
static void ow_lname(const track_t *t, uint32_t L, char *b, uint32_t n)
{
    const char *x = drum_xname(t, ow_lnote(L), 0);       /* (Hyperlands, Dec 15: the kit's signature hit's) */
    str_cpy(b, ow_lalias(L) >= 0 ? drum_lane_name(t, (uint32_t)ow_lalias(L)) : x ? x : OW_DKEY_NAME[L % OW_NDL], n);
}
static const char *ow_labbr(const track_t *t, uint32_t L)
{
    const char *x = drum_xname(t, ow_lnote(L), 1);
    return ow_lalias(L) >= 0 ? drum_lane_abbr(t, (uint32_t)ow_lalias(L)) : x ? x : OW_DKEY_ABBR[L % OW_NDL];
}
static uint32_t ow_llevel_id(uint32_t L) { return P_LN0 + drum_lane(ow_lnote(L)) % NLANE; }   /* its drum's LEVEL */

static void ow_drum_white(uint32_t p)
{
    track_t *t = TSEL;
    uint32_t i = ow.bar * 16u + p;
    if (i >= ow_len())
        return;
    if ((ow_lanes(&t->step[i]) >> ow_glane()) & 1u) {     /* on: let go soon = off, held = selected */
        ow.dpend = (int16_t)i;
        ow.dpend_t0 = fm1_ms;
        return;
    }
    step_undo_take(t, 0x1000u | ow_glane());
    ow_lset(t, i, ow_glane(), 1);
    motion_undo_done(t);
    ow.sel = (int16_t)i;
    ow.sel_lane = (uint8_t)ow_glane();
}

static void ow_drum_pend(void)
{
    track_t *t = TSEL;
    uint32_t k;
    if (ow.dpend < 0)
        return;
    k = ow_key(0, (uint32_t)ow.dpend % 16u);
    if ((OW_HELD >> k) & 1u) {
        if (fm1_ms - ow.dpend_t0 >= OW_DHOLD_MS) {         /* held: selected */
            ow.sel = ow.dpend;
            ow.sel_lane = (uint8_t)ow_glane();
            ow.dpend = -1;
        }
        return;
    }
    step_undo_take(t, 0x1000u | ow_glane());
    ow_lset(t, (uint32_t)ow.dpend, ow_glane(), 0);
    motion_undo_done(t);
    if (ow.sel == ow.dpend && ow.sel_lane == ow_glane())
        ow.sel = -1;
    ow.dpend = -1;
}

static void ow_drum_black(uint32_t p)
{
    track_t *t = TSEL;
    if (p < NLANE) {
        if (ow.bank * 8u + p >= OW_NDL)                    /* (the last bank's empty keys) */
            return;
        ow.lane = (uint8_t)p;
        ow_dk_key[song.sel % NTRK] = (uint8_t)ow_glane();
        ow_dk_sel[song.sel % NTRK] = (uint8_t)(drum_lane((uint8_t)ow_lnote(ow_glane())) % DV_NLANE);
        return;
    }
    if (p == 10u) {                                        /* %: when let go */
        ow.bk_t0[p] = OW_T0();
        return;
    }
    if (ow.sel < 0 || !((ow_lanes(&t->step[ow.sel]) >> ow.sel_lane) & 1u)) {
        ui_message("SELECT A HIT");
        return;
    }
    ow_edit_begin(t);
    if (p == 8u)                                           /* RL: x2 x3 x4 off */
        ow_ledit(t, (uint32_t)ow.sel, ow.sel_lane, OW_DROLL, 0);
    else
        ow_lacc(t, (uint32_t)ow.sel, ow.sel_lane);
    ow_edit_end(t);
}

/* (Dec 3) a synth track's SEQ, WRITE: a key puts its note into the cursor step (and sounds: the keys play through),
 * a note already there comes out; up to 4 a step (a chord: keys held together, or one after another); a new note
 * gets the length and velocity of the last (KNOB 3 / 4). The keys all let go after a note went in: the cursor moves on
 * by the step's length */
static void ow_write_keys(uint32_t notes)
{
    track_t *t = TSEL;
    uint32_t k, j, cur;
    if (ow.sel < 0)                                        /* (Dec 23: a knob made the song shorter in this very pass: the cursor went) */
        ow.sel = (int16_t)(ow.bar * 16u);
    cur = (uint32_t)ow.sel;
    for (k = 0; k < OW_NKEY; k++) {
        step_t *s = &t->step[cur];
        uint32_t n;
        if (!OW_HIT(notes, k))
            continue;
        n = OW_KNOTE(t, k);
        if (n > 127u)
            continue;
        if (s->time == ST_NOTE && s->n) {
            for (j = 0; j < s->n && s->note[j] != n; j++)
                ;
            if (j < s->n) {                                /* there: out */
                ow_edit_begin(t);
                if (s->n == 1u)
                    ow_del_note(t, cur);
                else {
                    for (; j + 1u < s->n; j++)
                        s->note[j] = s->note[j + 1u];
                    s->n--;
                }
                ow_edit_end(t);
                continue;
            }
            if (s->n >= 4u) {
                ui_message("4 NOTES A STEP");
                continue;
            }
            ow_edit_begin(t);
            s->note[s->n++] = (uint8_t)n;
            ow_edit_end(t);
        } else {
            ow.def_pitch = (uint8_t)n;
            ow_edit_begin(t);
            ow_add_note(t, cur);                           /* (in a TIE: the note before ends here) */
            ow_edit_end(t);
        }
        ow.def_pitch = (uint8_t)n;
        ow.added = 1;
    }
    if (ow.added && !KB_ANY()) {         /* all let go: on by the step's length */
        uint32_t len = ow_len(), l = t->step[cur].time == ST_NOTE ? note_len(t, cur) : ow.def_len;
        ow.sel = (int16_t)((cur + l) % len);
        ow.bar = (uint8_t)((uint32_t)ow.sel / 16u);
        ow.added = 0;
    }
}

/* ----------------------------------------------------------- the knobs --- */
/* (Dec 26: 4 bars made 2, then 4 again, had bars 3 and 4 written over) the bars past the
 * song's end that hold music of their own, a bit each: they come back as they were. A bar that only repeats what is
 * there (as lengthening writes them) is not kept: made again from the bars as they are then. Not in a saved song */
static uint32_t ow_past[(TSTEP / 16u + 31u) / 32u];
static void ow_past_clear(void) { memset(ow_past, 0, sizeof ow_past); }
static int ow_bar_same(uint32_t a, uint32_t b)             /* bars a and b hold the same, on every track */
{
    uint32_t k;
    for (k = 0; k < NTRK; k++)
        if (memcmp(&trk[k].step[a * 16u], &trk[k].step[b * 16u], 16u * sizeof(step_t)))
            return 0;
    return 1;
}
static void ow_lengthen(uint32_t bars)
{
    uint32_t i, k, b, old = 1;
    bars = (uint32_t)clamp((int32_t)bars, 1, TSTEP / 16);
    for (k = 0; k < NTRK; k++) {
        uint32_t o = ((uint32_t)clamp(trk[k].p[P_SLEN], 1, TSTEP) + 15u) / 16u;
        old = o > old ? o : old;
    }
    for (b = old; b < bars; b++)                           /* longer: a bar kept comes back, else a copy of what is there */
        if (!((ow_past[b / 32u] >> (b % 32u)) & 1u))
            for (k = 0; k < NTRK; k++) {
                track_t *t = &trk[k];
                uint32_t o = (uint32_t)clamp(t->p[P_SLEN], 1, TSTEP);
                for (i = b * 16u; i < (b + 1u) * 16u; i++)
                    t->step[i] = t->step[i % o];
            }
    for (b = bars; b < TSTEP / 16u; b++) {                 /* shorter: which of the bars that go have their own */
        uint32_t m = 1u << (b % 32u);
        if ((b < old || (ow_past[b / 32u] & m)) && !ow_bar_same(b, b % bars))
            ow_past[b / 32u] |= m;
        else
            ow_past[b / 32u] &= ~m;
    }
    for (b = 0; b < bars; b++)
        ow_past[b / 32u] &= ~(1u << (b % 32u));
    for (k = 0; k < NTRK; k++)
        trk[k].p[P_SLEN] = (int16_t)(bars * 16u);
    if (ow.bar >= bars)
        ow.bar = (uint8_t)(bars - 1u);
    if (ow.sel >= (int16_t)(bars * 16u))
        ow.sel = -1;
    if (ow.cursor >= bars * 16u)
        ow.cursor = 0;
}

/* the rhythms (engines.c GRIDS, SAVE > PHRASES 14..23): the kit each is written for and its tempo (the prototype's) */
static const struct { const char *kit; uint8_t bpm; } OW_RHY[] = {STYLE_PATTERN_KITS};   /* (Dec 8: COLDWAVE ITALO POSTPUNK WITCH) */
_Static_assert(sizeof OW_RHY / sizeof OW_RHY[0] == NGRIDS, "a kit and tempo for every rhythm");

/* (Dec 7) the song view's order of the rhythms: the genre beats first, the SK-1's four last, before the saved
 * songs; pick 1..NGRIDS -> GRIDS' index */
#define OW_NRHY (NGRIDS + 1u)                              /* (Dec 8) NEW SEQ, then the rhythms */
static uint32_t ow_rhy_of(uint32_t pick)                   /* pick 2..OW_NRHY -> GRIDS' index */
{
    static const uint8_t ORDER[] = {STYLE_PATTERN_ORDER};   /* (Dec 8: the four new genres
                                                                                    * after ECLASH) */
    _Static_assert(sizeof ORDER == NGRIDS, "STYLE_PATTERN_ORDER lists every pattern");
    return ORDER[(pick - 2u) % NGRIDS];
}
/* (Dec 8) each rhythm opens on a world of its own; the SK-1's on ETHER: GRIDS' index -> world */
static const uint8_t OW_RHY_WORLD[] = {STYLE_PATTERN_WORLDS};
_Static_assert(sizeof OW_RHY_WORLD == NGRIDS, "STYLE_PATTERN_WORLDS: a world for every pattern");   /* (DUST out: INDUSTRL IRIS, WITCH HALO) */   /* (Dec 16, final: EBM ECLASH IRIS,
 * GATED80S ITALO HALO, INDUSTRL WITCH DUST, SYNTHPOP POSTPUNK CHROMA, DARKWAVE COLDWAVE PULSAR, the SK beats ETHER) */   /* (Dec 16: EBM WIRE, DARKWAVE PULSAR,
 * SYNTHPOP CHROMA, INDUSTRL STREAM, GATED80S GRID, ECLASH WIRE, COLDWAVE PULSAR, ITALO GRID, POSTPUNK CHROMA, WITCH STREAM) */   /* (Dec 8: COLDWAVE AURORA,
                                                            * ITALO MERIDIAN, POSTPUNK CALDERA, WITCH ASHFALL) */   /* SK POP SK ROCK SK BOSSA SK DISCO: ETHER;
                                                            * EBM PYLONS, DARKWAVE PULSAR, SYNTHPOP ORBIT, INDUSTRL RIFT,
                                                            * GATED80S DESERT, ECLASH TUNNEL */
static const char *ow_pick_rhy_name(uint32_t pick) { return pick == 1u ? "NEW SEQ" : GRIDS[ow_rhy_of(pick)].name; }

/* rhythm r into the song: onto the first drum track (none: track 4), its kit and its tempo, one bar; that track
 * selected, the others' steps cleared (SAVE held undoes the steps, as a phrase load) */
/* (Dec 8)
 * each rhythm's three sounds (the library's names), onto the other tracks in order: bass, pad, lead. GRIDS' index */
static const char *const OW_RHY_SND[][3] = {STYLE_PATTERN_SOUNDS};
_Static_assert(sizeof OW_RHY_SND / sizeof OW_RHY_SND[0] == NGRIDS, "STYLE_PATTERN_SOUNDS: three sounds for every pattern");
static void ow_lib_sound(uint32_t t, const char *nm)       /* the library's sound named nm onto track t (absent: as it is) */
{
    uint32_t q;
    for (q = 0; q < OW_NLIST; q++)
        if (str_eq(ENGINES[OW_LIST[q][1] % NENGINES]->presets[OW_LIST[q][2]].name, nm)) {
            track_select(t);
            if (OW_LIST[q][1] != TSEL->eng_req)
                select_engine(OW_LIST[q][1]);
            apply_preset(OW_LIST[q][2]);
            return;
        }
}
/* (Dec 26) a beat or NEW SEQ: every
 * track's arpeggiator off, its settings as they start, and what it held let go (a sound's load leaves it: it is the
 * track's, ui.c param_kept); the bars kept past the old song's end go with it */
/* (Dec 26: what else carries over on a song change) another song: how the last one was being played goes: HOLD
 * (its latched notes end), PERFORM's mutes and solos, the circuits' off switch, OCT (ow_song.c song_load too) */
static void ow_quiet_apply(void);
static void ow_play_reset(void)
{
    ow_hold_off |= ow_hold;
    ow_hold = 0;
    ow.mute = ow.solo = 0;
    bend_off = 0;
    song.octave = ow.oct_free = 0;                         /* (.. and the keyboard's octave: a song does not hold it) */
    ar_forget();                                           /* (.. LOOP, and what was asked for next in the song before) */
    ow_quiet_apply();
}
/* (Dec 26)
 * all that a sound's load leaves alone (ui.c param_kept: VOLUME PAN MUTE EQ, ARP, KEY SCALE CHORD, LENGTH
 * DIVISION SWING GATE) and the song's shared effects, as a new song has them. Not the FM-1's own (TUNE, clock, MIDI) */
static void ow_part_reset(void)
{
    static const uint8_t SG[] = {G_SWING, G_DTIME, G_DFDBK, G_DCOLOR, G_DMIX, G_RSIZE, G_RDAMP, G_RTYPE, G_CRATE, G_CDEPTH,
                                 G_DTYPE, G_CTYPE};
    uint32_t i, k;
    for (i = 0; i < NTRK; i++)
        for (k = 0; k < P_COUNT; k++)
            if (param_kept(k))
                trk[i].p[k] = TP[k].def;
    for (k = 0; k < sizeof SG; k++)
        song.g[SG[k]] = GP[SG[k]].def;
    ow_play_reset();
    ow_past_clear();
}
static void ow_load_rhythm(uint32_t r)
{
    const engine_t *e = ENGINES[ENGI_DRUM];
    uint32_t i, k = NTRK - 1u;
    char b[24];
    /* (its drums on track 4, its bass, pad and lead on 1-3, whatever the last song had where: Dec 26) */
    arr_defaults();                                        /* (Dec 16) a beat: no arrangement */
    ow_part_reset();
    for (i = 0; i < NTRK; i++)                             /* a clean slate (Dec 1): the other tracks' steps
                                                            * cleared (their sounds stay; SAVE held undoes a track) */
        if (i != k) {
            step_undo_take(&trk[i], 0);
            track_defaults_steps(&trk[i]);
            motion_undo_done(&trk[i]);
        }
    {                                                      /* (Dec 8) its bass, pad, lead on the other tracks, in order */
        uint32_t j = 0;
        for (i = 0; i < NTRK && j < 3u; i++)
            if (i != k)
                ow_lib_sound(i, OW_RHY_SND[r % NGRIDS][j++]);
    }
    track_select(k);
    if (!drum_track(TSEL))
        select_engine(ENGI_DRUM);
    for (i = 0; i < e->npresets && !str_eq(e->presets[i].name, OW_RHY[r].kit); i++)
        ;
    if (i < e->npresets)
        apply_preset(i);
    pat_load(TSEL, NPATTERNS + r);
    TSEL->p[P_SLEN] = 16;
    song.g[G_BPM] = OW_RHY[r].bpm;
    ow.trk = song.sel;
    ow.sel = -1;
    ow.bar = 0;
    song.g[G_ENGGO] = OW_RHY_WORLD[r % NGRIDS];           /* (Dec 8) its world */
    str_cpy(b, GRIDS[r].name, sizeof b);
    project_new_named(b);                                  /* (Dec 7) the song is named after it (HOME's top bar) */
    proj_kept_now();                                       /* (Dec 26: nothing changed yet: no question at the next load) */
    ui_say("LOADED ", b);
}

/* (Dec 8) NEW SEQ: an empty song on ETHER: every track's steps cleared (their sounds stay; SAVE held undoes
 * a track), the tempo as it is, one bar, named NEW SEQ (not saved anywhere yet) */
static void ow_new_seq(void)
{
    uint32_t i;
    ow_part_reset();
    for (i = 0; i < NTRK; i++) {
        step_undo_take(&trk[i], 0);
        track_defaults_steps(&trk[i]);
        trk[i].p[P_SLEN] = 16;
        motion_undo_done(&trk[i]);
    }
    song.g[G_ENGGO] = 6;                                   /* ETHER */
    arr_defaults();                                        /* (Dec 16) no arrangement */
    project_new_named("NEW SEQ");
    proj_kept_now();
    ow.sel = -1;
    ow.bar = 0;
    ui_message("NEW SEQ");
}

/* (Dec 7, Notes 5) the song view: REC twice in 3 s clears every track's steps (REC is labelled; the keys are all one
 * colour and nameless on the FM-1); OCT- puts the song back: a packed copy (OWS1, ow_song.c: any song a slot holds fits)
 * taken before the clear */
static uint32_t ow_sclr_keep(void);             /* (Dec 27: ow_song.c, the copy) */
static int ow_sclr_back(uint32_t n);
static uint32_t ow_sclr_tail(const track_t *t); /* (REC's page: a full track's bars 5..) */
static int ow_sclr_tail_back(track_t *t, uint32_t n);
static uint16_t ow_sclr_len;
static void ow_song_clear_tap(void)
{
    uint32_t i;
    if (chain_busy()) {
        ui_message("STOP TO EDIT");
    } else if (ow.song_clr_ms && fm1_ms < ow.song_clr_ms) {
        ow_sclr_len = (uint16_t)ow_sclr_keep();
        for (i = 0; i < NTRK; i++) {
            step_undo_take(&trk[i], 0);
            track_defaults_steps(&trk[i]);
            motion_undo_done(&trk[i]);
        }
        ow.song_clr_ms = 0;
        ow_past_clear();
        ar_forget();
        arr_defaults();                                    /* (Dec 16: the arrangement goes with the song; its undo below
                                                            * brings it back: it is in the captured record) */
        ow.sel = -1;
        ui_message(ow_sclr_len ? "SONG CLEARED \xb7 OCT- UNDO" : "SONG CLEARED");
    } else {
        ow.song_clr_ms = fm1_ms + 3000u;
        ui_message("REC AGAIN: CLEAR SONG");
    }
}
static void ow_song_undo(void)
{
    if (!ow_sclr_len)
        return;
    if (chain_busy()) {
        ui_message("STOP TO EDIT");
        return;
    }
    ui_message(ow_sclr_back(ow_sclr_len) ? "NOTHING TO PUT BACK" : "SONG PUT BACK");   /* (0: done) */
    ow_sclr_len = 0;
    ow.sel = -1;
}
/* (Dec 16) SEQ + PLAY leaves you where you were: the page SEQ's press came from (it opens ours at once), and SEQ's
 * release then no tap */
static struct { uint8_t from, opened, combo; } ow_sq;
static void ow_seq_press_open(void)
{
    ow_sq.from = op.pg;                                    /* (a track page, or 0: HOME) */
    ow_sq.opened = 1;
    ow_sq.combo = 0;
    ow_open();
}
static void ow_seq_tap(void)
{
    if (ow_sq.combo) {
        ow_sq.combo = 0;
        return;
    }
    ow_open();
}
/* (Dec 16: PLAYS was lost among the row knobs) SEQ held, PLAY: what PLAY plays, SONG (the arrangement) or SEQ
 * (all the bars round); ui_input.c's PLAY asks first (layer_play). 1: taken */
static int ow_seq_play(void)
{
    uint32_t bseq = 1u << panel.btn[B_SEQ];
    if (!(ui_btn & bseq))
        return 0;
    arr.mode = arr.mode == ARR_SEQ ? ARR_SONG : ARR_SEQ;
    ui_message(arr.mode == ARR_SEQ ? "SEQ MODE" : arr_has() ? "SONG MODE" : "SONG MODE: NO ROWS");   /* (Dec 18: short) */
    ow.seq_t0 = 0;                                         /* (Dec 16: it opened the song view: now nothing opens;
                                                            * the page SEQ's press left comes back, SEQ's release is no tap) */
    ow_sq.combo = 1;
    if (ow.seq_view) {                                     /* (Dec 20: it moved you to the sequencer) the song
                                                            * view this hold opened closes: a view already open had closed
                                                            * at SEQ's press (it loads or closes on a button) */
        ow.seq_view = 0;
        ow.spg = 0;
        ow.pick = 0;
        ui.force = 1;
    }
    if (ow_sq.opened) {                                    /* .. and the page SEQ's press left comes back */
        ow_close();
        op.pg = ow_sq.from;
    }
    ow_sq.opened = 0;
    return 1;
}
/* the song view takes OCT (ui_input.c: OCT- its undo, no octave change while it is open) */
static int ow_oct_taken(void) { return (ow.seq_view && ow_seq_on()) || ow_rec_on(); }

static void ow_arr_knob(uint32_t k, int32_t s);
static void ow_arr_keys(uint32_t lkeys);
/* (Dec 26: KNOB 1 showed "-") the song playing's place in KNOB 1's list: its slot, else the rhythm it is named
 * after, NEW SEQ; 0: in neither (a name of its own, not saved yet): the list starts before NEW SEQ */
static uint32_t ow_pick_cur(void)
{
    char nm[24];
    uint32_t p;
    if (proj_cur_slot() < OW_NSONG)
        return OW_NRHY + 1u + proj_cur_slot();
    project_cur_name(nm);
    for (p = 1; p <= OW_NRHY; p++)
        if (str_eq(nm, ow_pick_rhy_name(p)))
            return p;
    return 0;
}
static void ow_cur_label(char *b, uint32_t max)            /* "U05 NAME", or "NAME" (not saved yet) */
{
    char nm[24];
    uint32_t n = 0;
    if (proj_cur_slot() < OW_NSONG) {
        ow_slot_label(b, proj_cur_slot());
        n = str_len(b);
        b[n++] = ' ';
    }
    project_cur_name(nm);
    str_cpy(b + n, nm[0] ? nm : "NEW SONG", max - n);
}
static void ow_song_knob(uint32_t k, int32_t s)
{
    if (ow.spg) {                                          /* (Dec 16) SECTIONS, ARRANGE */
        ow_arr_knob(k, s);
        return;
    }
    if (k == 0u) {                                         /* NEW SEQ, the rhythms, then the saved songs, from the one
                                                            * playing on (Dec 26); back on it: nothing to load */
        uint32_t c = ow_pick_cur();
        uint32_t p = (uint32_t)clamp((int32_t)(ow.pick ? ow.pick : c) + s, c ? 1 : 0, (int32_t)(OW_NRHY + OW_NSONG));
        ow.pick = (uint8_t)(p == c ? 0u : p);
    } else if (k == 1u) {
        song.g[G_BPM] = (int16_t)clamp(song.g[G_BPM] + s, GP[G_BPM].min, GP[G_BPM].max);
        ui.bpm_t = 40;
    } else if (k == 2u && !chain_busy()) {
        ow_lengthen((uint32_t)clamp((int32_t)ow_nbars() + s, 1, TSTEP / 16));
    } else if (k == 3u) {                                  /* WORLD: the song's (saved with it) */
    {
        uint32_t i, w = OW_HOMEOFF() ? OW_WOFF : ow_world();
        for (i = 0; i < OW_NWOFFER && OW_WORLDS[i] != w; i++)
            ;
        song.g[G_WORLD] = OW_WORLDS[clamp((int32_t)(i % OW_NWOFFER) + s, 0, (int32_t)OW_NWOFFER - 1)];
    }
    }
}

static void ow_knob(uint32_t k, int32_t s)
{
    track_t *t = TSEL;
    int drum = drum_track(t);
    step_t *st = ow.sel >= 0 ? &t->step[ow.sel] : 0;
    if (!drum) {                                           /* (Dec 3) BAR, STEP, LENGTH, VELOCITY at the cursor */
        uint32_t len = ow_len(), c = ow.sel >= 0 ? (uint32_t)ow.sel : 0u;
        if (k <= 1u) {
            int32_t d = k == 0u ? 16 * s : s, n = (int32_t)c + d;
            if (k == 0u)                                   /* (a bar: no wrap) */
                n = n < 0 ? (int32_t)c % 16 : n >= (int32_t)len ? (int32_t)c : n;
            else
                n = ((n % (int32_t)len) + (int32_t)len) % (int32_t)len;
            ow.sel = (int16_t)n;
            ow.bar = (uint8_t)((uint32_t)n / 16u);
            ow.added = 0;
            if (t->step[n].time == ST_NOTE && t->step[n].n && !song.playing)
                ow_audition_later((uint32_t)n);            /* (heard once the knob rests) */
            return;
        }
        if (chain_busy()) {
            ui_message("STOP TO EDIT");
            return;
        }
        if (st && !(st->time == ST_NOTE && st->n))
            st = 0;                                        /* (no notes there: what new notes get) */
        if (k == 2u) {                                     /* LENGTH */
            uint32_t cur = st ? note_len(t, (uint32_t)ow.sel) : ow.def_len;
            int32_t i = (int32_t)ow_len_index(cur, s) + s;
            uint32_t want = OW_LEN[clamp(i, 0, (int32_t)OW_NLEN - 1)];
            if (st) {
                ow_edit_begin(t);
                ow.def_len = (uint8_t)note_set_len(t, (uint32_t)ow.sel, want);
                ow_edit_end(t);
            } else {
                ow.def_len = (uint8_t)want;
            }
        } else if (st) {                                   /* VELOCITY, 5 a detent */
            ow_edit_begin(t);
            st->vel = (uint8_t)clamp((st->vel ? st->vel : 96) + 5 * s, 1, 127);
            ow_edit_end(t);
            ow.def_vel = st->vel;
        } else {
            ow.def_vel = (uint8_t)clamp((int32_t)ow.def_vel + 5 * s, 1, 127);
        }
        return;
    }
    if (k == 0u) {
        ow.bar = (uint8_t)clamp((int32_t)ow.bar + s, 0, (int32_t)ow_nbars() - 1);
        return;
    }
    if (k == 1u) {                                         /* (Dec 7) BANK */
        ow.bank = (uint8_t)clamp((int32_t)ow.bank + s, 0, (int32_t)(OW_NDL - 1u) / 8);
        if (ow.bank * 8u + ow.lane >= OW_NDL)              /* (Dec 27: the last bank has 3 drums) */
            ow.lane = (uint8_t)((OW_NDL - 1u) % 8u);
        return;
    }
    if (k == 2u) {                                         /* (Dec 7) LEVEL: the chosen drum's (P_LN, a white key's: its drum's) */
        uint32_t id = ow_llevel_id(ow_glane());
        t->p[id] = (int16_t)clamp(t->p[id] + 2 * s, 0, 127);
        return;
    }
    if (chain_busy()) {
        ui_message("STOP TO EDIT");
        return;
    }
    if (k == 3u && st) {                                   /* the hit's velocity */
        ow_edit_begin(t);
        ow_ledit(t, (uint32_t)ow.sel, ow.sel_lane, OW_DVEL, 5 * s);
        ow_edit_end(t);
    }
}

/* every pass of ui_input while the page is up, after the menu, NAME and dialogs (which come first) and before the
 * layers' taps and the buttons: the keys it took are cleared from *notes, REC's tap from *lytap; KNOB 1..4 are read
 * here (none left for the page underneath) */
/* (Dec 26: a beat loaded over a changed one lost the tracks added to it) what KNOB 1 picked, loaded; over
 * changes not saved, asked first: SAVE keeps them as a song, then loads; HOME loads and lets them go; any other button
 * stays. Playing: SAVE stops first (a save silences the sound), a beat plays on after */
static struct { uint8_t pick, play; } ow_svl;              /* a save, then this pick's load, once the song has stopped */
static void ow_pick_load(uint32_t p)
{
    if (p > OW_NRHY)
        ow_song_load(p - OW_NRHY - 1u);
    else if (p == 1u)
        ow_new_seq();
    else if (p)
        ow_load_rhythm(ow_rhy_of(p));
    ui.force = 1;
}
static void ow_pick_ask(uint32_t p)
{
    if (proj_changed())
        confirm_open(CF_LOAD_PROJ, p);
    else
        ow_pick_load(p);
}
static uint32_t ow_svl_slot(void)                          /* where SAVE puts the song: its slot, else the first free one */
{
    uint32_t s = proj_cur_slot();
    if (s >= OW_NSONG)
        for (s = 0; s < OW_NSONG && ow_song_used(s); s++)
            ;
    return s;
}
static void ow_svl_poll(void)                              /* every pass (ow_fill_poll) */
{
    uint32_t p = ow_svl.pick, s;
    char l[24];
    if (!p || transport_req == 2u || song.playing || seq_counting() || chain_busy())
        return;
    ow_svl.pick = 0;
    s = ow_svl_slot();
    if (ow_song_save_as(s, 0))                             /* (not saved: it said why, and nothing is loaded) */
        return;
    ow_cur_label(l, sizeof l);
    ow_pick_load(p);
    if (ow_svl.play && p <= OW_NRHY)
        transport_req = 1;
    ui_say("SAVED ", l);
}
static int own_other(void);
static void ow_sv_ask(void);
/* the dialog's buttons (ui_input.c): SAVE, HOME, any other but PLAY */
static void ow_svl_input(uint32_t pressed)
{
    uint32_t p = ui.confirm_trk;
    pressed &= ~(1u << panel.btn[B_PLAY]);
    if (!pressed)
        return;
    ui.force = 1;
    if ((pressed >> panel.btn[B_SAVE]) & 1u) {
#if STYLE_GUARD
        if (own_other()) {                                 /* (another firmware's songs here: SAVE's own question) */
            ui.confirm = 0;
            if (song.playing || seq_counting())
                ui_message("STOP TO SAVE");
            else
                ow_sv_ask();
            return;
        }
#endif
        if (ow_svl_slot() >= OW_NSONG) {
            ui_message("SONGS FULL");
            return;
        }
        ui.confirm = 0;
        ow_svl.pick = (uint8_t)p;
        ow_svl.play = (uint8_t)(song.playing || seq_counting());
        if (ow_svl.play)
            transport_req = 2;
        return;
    }
    ui.confirm = 0;
    if ((pressed >> panel.btn[B_HOME]) & 1u)
        ow_pick_load(p);
}
#if BOARD_SMK37
static int ow_save_on(void);
static int ow_fx_on(void);
#endif
static void ow_seq_input(uint32_t pressed, uint32_t *notes, uint32_t lkeys, uint32_t *lytap, uint32_t lay)
{
    uint32_t k, bseq = 1u << panel.btn[B_SEQ], others;
    int32_t s;
    int drum = drum_track(TSEL);
    ow_grid_bank = ow.bank;                                /* (seq.c grid_key_note: the upper keys play the bank's drums) */
    if (song.sel != ow.trk) {                              /* another track: its own selection */
        ow.trk = song.sel;
        ow.sel = -1;
        ow.dpend = -1;
        ow.srec = 0;
        if (ow.bar >= ow_nbars())
            ow.bar = 0;
    }
    if (drum && rec_dnote[song.sel % NTRK]) {             /* (Dec 21) recorded live: the chosen drum becomes the
                                                            * last one played, so its hits light, as when it is picked and
                                                            * its steps entered by hand */
        uint32_t L = ow_note_lane(rec_dnote[song.sel % NTRK] - 1u);
        rec_dnote[song.sel % NTRK] = 0;
        if (L < OW_NDL && L != ow_glane()) {
            ow.bank = (uint8_t)(L / 8u);
            ow.lane = (uint8_t)(L % 8u);
            ow_dk_key[song.sel % NTRK] = (uint8_t)L;
            ow_dk_sel[song.sel % NTRK] = (uint8_t)(drum_lane((uint8_t)ow_lnote(ow_glane())) % DV_NLANE);
            ui.force = 1;
        }
    }
    if (song.playing && !ow.seq_view && (fm1_ms - scrn.idle >= OW_FOLLOW_MS || (ow_rec_live() && fm1_ms - ow_kn_ms >= OW_FOLLOW_MS))) {   /* (Dec 28:
                                                            * recording, at once: the notes went into a bar not shown) (Dec 15)
                                                            * untouched a moment: the playing bar shown,
                                                            * a synth's cursor on the same column of it */
        uint32_t pb = TSEL->seq_idx / 16u;
        if (pb < ow_nbars() && pb != ow.bar) {
            if (!drum && ow.sel >= 0)
                ow.sel = (int16_t)(pb * 16u + (uint32_t)ow.sel % 16u);
            ow.bar = (uint8_t)pb;
            ui.force = 1;
        }
    }
    if (ow.sel >= (int16_t)ow_len())
        ow.sel = -1;
    if (!drum && ow.sel < 0)                               /* (Dec 3) a synth track: the cursor is always somewhere */
        ow.sel = (int16_t)(ow.bar * 16u);
    ow.srec = 0;                                           /* (STEP REC: now the synth SEQ itself) */
    /* a page button (not PLAY, REC, SEQ, OCT): this page goes, the button is Felucca's */
    others = pressed & ~(bseq | 1u << panel.btn[B_PLAY] | 1u << panel.btn[B_REC] | 1u << panel.btn[B_OCTDN] |
                         1u << panel.btn[B_OCTUP] | 1u << panel.btn[B_HOME] | 1u << panel.btn[B_FX] |
                         1u << panel.btn[B_SCL] | 1u << panel.btn[B_SAVE]);   /* (HOME, FX, SAVE: theirs; SEL: HOLD) */
    if (others) {
        ow_close();
        return;
    }
#if BOARD_SMK37
    if (smk_mode == SMK_PERF || smk_mode == SMK_PERF2 || ow_fx_on() || ow_save_on()) {   /* (over SEQ: the keys only play, and
                                                            * the pads are not its) */
        *notes = 0;
        lkeys = smk_e = smk_oe = 0;
    }
#endif
    if (lay)                                               /* a layer held (REC, FX ..): its keys and knobs */
        return;
    /* SEQ: held, the song view; let go, it stays open until a button is pressed (a rhythm picked loads then); REC and
     * OCT are the view's (REC twice: clear the song; OCT-: put it back) */
    if (ow.seq_view) {
        if (*lytap == LAYER_REC && !song.rec) {           /* (recording: REC stops it, ui_input.c rec_tap) */
            *lytap = 0;
            ow_song_clear_tap();
        }
        if ((pressed >> panel.btn[B_OCTDN]) & 1u)
            ow_song_undo();
        pressed &= ~(1u << panel.btn[B_REC] | 1u << panel.btn[B_OCTDN] | 1u << panel.btn[B_OCTUP]);
    }
    pressed &= ~(1u << panel.btn[B_PLAY]);                 /* (PLAY: the transport; the view stays) */
    if (ow.seq_view && !ow.seq_t0 && !ow.pick && pressed == bseq) {   /* (Dec 18, a button tapped again turns its
                                                            * pages) SEQ: SONG, SECTIONS, ARRANGE, then back to SEQ; a beat
                                                            * or song picked: SEQ loads it, as any button */
        pressed = 0;
        if (ow.spg < 2u) {
            ow.spg++;
            ui.force = 1;
        } else {
            ow.seq_view = 0;
            ow.spg = 0;
            ui.force = 1;
        }
    }
    if (ow.seq_view && (s = panel_enc(EN_SELECT)) != 0) {   /* (Dec 16) SELECT turns the song view's pages: SONG,
                                                            * SECTIONS, ARRANGE (as GLO's) */
        ow.spg = (uint8_t)clamp((int32_t)ow.spg + (s > 0 ? 1 : -1), 0, 2);
        ui.force = 1;
    }
    if (ow.seq_view && !ow.seq_t0 && pressed) {
        if (ow.pick > OW_NRHY && !chain_busy()) {          /* a saved song: loaded (unsaved changes: asked first) */
            uint32_t sl = ow.pick - OW_NRHY - 1u;
            if (!ow_song_used(sl))
                ui_message("EMPTY SLOT");
            else
                ow_pick_ask(ow.pick);
        } else if (ow.pick && !chain_busy())
            ow_pick_ask(ow.pick);
        ow.pick = 0;
        ow.seq_view = 0;
        ow.spg = 0;
        ui.force = 1;
        if (pressed & bseq) {                              /* (SEQ closed it: no new hold) */
            ow.seq_t0 = 0;
            pressed &= ~bseq;
        }
    } else if (pressed & bseq) {
        ow.seq_t0 = OW_T0();
        if (!ow_sq.opened)                                 /* (pressed on our page: a new gesture) */
            ow_sq.combo = 0;
    }
    if (!(ui_btn & bseq))
        ow_sq.opened = 0;                                  /* (Dec 16: SEQ up: the press's page no longer comes back) */
    if (ow.seq_t0 && !(ui_btn & bseq)) {
        ow.seq_t0 = 0;                                     /* (the view, if it opened, stays) */
    } else if (ow.seq_t0 && !ow.seq_view && fm1_ms - (ow.seq_t0 & ~1u) >= OW_SEQ_MS) {
        ow.seq_view = 1;
        ui.force = 1;
    }
    if ((ow.seq_t0 || ow.seq_view) && lkeys) {
        if (!ow.seq_view) {
            ow.seq_view = 1;
            ui.force = 1;
        }
        if (ow.spg == 2u)                                  /* (Dec 16) ARRANGE: mutes, insert, delete */
            ow_arr_keys(lkeys);
    }
    if (ow.seq_view)                                       /* (the song view: the keys play, none writes a step) */
        *notes = 0;
    for (k = 0; k < 4u; k++)
        if ((s = panel_enc(EN_K1 + k)) != 0) {
            if (ow.seq_t0 || ow.seq_view) {
                if (!ow.seq_view) {
                    ow.seq_view = 1;
                    ui.force = 1;
                }
                ow_song_knob(k, s);
            } else {
                ow_kn_ms = fm1_ms;
                ow_knob(k, s);
            }
            ui.hot_col = (uint8_t)k;
            ui.hot_t = 40;
        }
    if ((song.rec >> song.sel) & 1u)                       /* live recording: the keys play (and record) */
        return;
    if (!drum) {                                           /* (Dec 3) a synth track */
#if BOARD_SMK37
        for (k = 0; k < 27u; k++)                          /* SCALE held: the pads are the step tools */
            if (((smk_e >> k) & 1u) && key_black(k))
                ow_synth_black(key_place(k));
        if (0) {
#else
        if ((ui_btn >> panel.btn[B_SCL]) & 1u) {   /* SEL held: the black keys are the step tools */
#endif
            for (k = 0; k < 27u; k++)
                if (((*notes >> k) & 1u) && key_black(k)) {
                    ow_synth_black(key_place(k));
                    ow.sel_combo = 1;
                }
            *notes = 0;
            ow_black_holds();
            return;
        }
        if (ow.wr && song.playing)                         /* playing: where they are played (seq.c) */
            ow.added = 0;
        else if (ow.wr && !chain_busy())                   /* WRITE: into the cursor step (and they sound) */
            ow_write_keys(*notes);
        else if (ow.wr && *notes)
            ui_message("STOP TO EDIT");
        ow_black_holds();
        return;                                            /* (the keys play through: PLAY, and WRITE's sound) */
    }
    if (!ow.wr) {                                          /* (Dec 20) PLAY: the keys play the kit, the steps stay */
        ow_black_holds();
        return;
    }
#if BOARD_SMK37
    *notes = smk_e;                                        /* the pads: the steps, SCALE held their tools (a key: smk_drum_pick) */
#endif
    if (chain_busy() && *notes) {
        ui_message("STOP TO EDIT");
        *notes = 0;
    }
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k);
        if (!((*notes >> k) & 1u))
            continue;
        key_black(k) ? ow_drum_black(p) : ow_drum_white(p);
    }
    *notes = 0;
    if (drum)
        ow_drum_pend();
    ow_black_holds();
}

/* the key LEDs: lit the steps of the bar with notes (drums: the chosen drum's hits) and the playing step; a synth: the
 * cursor step's notes, playing the notes as they play (as HOME); the selected step breathes (STEP REC: the cursor); black keys lit for the selected step's flags (drums: the chosen drum) */
static uint32_t ow_arr_leds(void)
{
    uint32_t p, m = 0;
    if (ow_keys_own() && ow.arow < arr.nrow)
        for (p = 0; p < NTRK; p++)
            if (!((arr.row[ow.arow].mute >> p) & 1u))
                m |= 1u << ow_key(0, p);
    return m;
}
static uint32_t ow_key_leds(uint32_t *br)
{
    const track_t *t = TSEL;
    uint32_t p, m = 0, b = 0, len = ow_len();
    int drum = drum_track(t);
    if (br)
        *br = 0;
    if (ow_mute_on())
        return ow_mute_leds();
    if (ow.seq_view)                                       /* (Dec 26) the song view: the notes as they play, as HOME;
                                                            * ARRANGE: the row's tracks that play */
        return ((fm1_in.notes & ~kb_layer) | play_leds()) & ~ow_keys_own() | ow_arr_leds();
    if (ow.srec || ((((song.rec & ~step_record_mask) >> song.sel) & 1u) && (song.playing || seq_counting()))) {
                                                           /* recording live: the keys held, the cursor (Dec 21:
                                                            * stopped with PLAY, REC still armed, the steps' notes stayed
                                                            * dark: armed and stopped, the page's own lights) */
        if (ow.srec && ow.cursor / 16u == ow.bar)
            b |= 1u << ow_key(0, ow.cursor % 16u);
        if (br)
            *br = b;
        return (fm1_in.notes & ~kb_layer) | play_leds();   /* (Dec 21: as HOME, the notes as they play) */
    }
    if (drum && !ow.wr)                                    /* (Dec 28) drums, PLAY: the drums as they play */
        return (fm1_in.notes & ~kb_layer) | play_leds();
    if (!drum && ow.sel >= 0) {                            /* (Dec 3) a synth: the cursor step's notes on their keys;
                                                            * SEL held: the step tools' states on the black keys */
        const step_t *s = &t->step[ow.sel];
        if ((ui_btn >> panel.btn[B_SCL]) & 1u) {
            uint32_t r = step_ratchet(s);
            if (r > 1u)
                m |= 1u << ow_key(1, r - 2u);
            if (s->flags & SF_SLIDE)
                m |= 1u << ow_key(1, 5);
            if (s->flags & SF_ACCENT)
                m |= 1u << ow_key(1, 6);
            if (step_chance(s) < 100u)
                m |= 1u << ow_key(1, 7);
            if (ow.clip_kind)
                m |= 1u << ow_key(1, 9);
            return m;
        }
        if (song.playing)                                  /* (Dec 21) playing: the notes as they
                                                            * play, as HOME lights them; stopped: the cursor step's */
            m = play_leds();
        else if (s->time == ST_NOTE)
            for (p = 0; p < 27u; p++) {
                uint32_t n = kb_map(t, p), j;
                for (j = 0; j < s->n; j++)
                    if (s->note[j] == n)
                        m |= 1u << p;
            }
        return m | (fm1_in.notes & ~kb_layer);
    }
    for (p = 0; p < 16u; p++) {
        uint32_t i = ow.bar * 16u + p;
        const step_t *s = &t->step[i];
        if (i >= len)
            break;
        if (drum ? (ow_lanes(s) >> ow_glane()) & 1u : s->time == ST_NOTE && s->n)
            m |= 1u << ow_key(0, p);
        if (song.playing && t->seq_idx == i)
            m ^= 1u << ow_key(0, p);                       /* (the playhead: a lit step goes dark, a dark one lights) */
    }
    if (ow.sel >= 0 && (uint32_t)ow.sel / 16u == ow.bar)
        b |= 1u << ow_key(0, (uint32_t)ow.sel % 16u);
    if (drum) {
        m |= 1u << ow_key(1, ow.lane);
    } else if (ow.sel >= 0) {
        const step_t *s = &t->step[ow.sel];
        uint32_t r = step_ratchet(s);
        if (r > 1u)
            m |= 1u << ow_key(1, r - 2u);
        if (s->flags & SF_SLIDE)
            m |= 1u << ow_key(1, 5);
        if (s->flags & SF_ACCENT)
            m |= 1u << ow_key(1, 6);
        if (step_chance(s) < 100u)
            m |= 1u << ow_key(1, 7);
    }
    if (!drum && ow.clip_kind)
        m |= 1u << ow_key(1, 9);
    if (br)
        *br = b;
    return m & ~b;
}

/* ------------------------------------------------------------ drawing --- */
static uint32_t ow_hash(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

static uint16_t ow_vel_col(uint32_t vel, uint16_t c)       /* softer = dimmer (the prototype's .35 + .65 v) */
{
    return ux_mix(OW_BLACK, c, (int32_t)(35u + 65u * (vel ? vel : 96u) / 127u));
}
/* a knob turning (Dec 3): the knob bar answers at once, the picture above it waits until the knob rests (90 ms), or
 * ~3 times a second while it turns (sending a picture takes the main loop ~35 ms at 20 MHz: the knob read waits) */
static uint32_t ow_body_ms;
static int ow_defer(void)
{
    /* (Dec 26) PRESETS, ALGORITHM and SELECT have no place on the knob
     * bar: the sound's name waited for the knob to rest, or came 3 times a second. Theirs is drawn at once, then ~10 times
     * a second while they turn */
    if (ow_name_ms && fm1_ms - (ow_name_ms & ~1u) < 90u)
        return !ui.force && ow_body_ms - ow_turn_ms < 0x80000000u && fm1_ms - ow_body_ms < 90u;
    uint32_t since = ow_body_ms - ow_turn_ms < 0x80000000u ? ow_body_ms : ow_turn_ms;   /* (the later: drawn, or begun) */
    if (ui.force || !ow_knob_ms || fm1_ms - (ow_knob_ms & ~1u) >= 90u || fm1_ms - since >= 280u)
        return 0;
    return 1;
}
static uint32_t ow_ly_now(void);
static void ow_text_c(int32_t x0, int32_t w, int32_t y, const aafont_t *f, const char *s, uint16_t c);
static void ow_disk(int32_t cx, int32_t cy, int32_t r, uint16_t c);
/* the prototype's knob bar: the track's background, 12 px labels in its dark colour, 15 px values in its light (12 px
 * when long), white while turned; dim: bit k, a knob that does nothing here */
static void ow_kbar(const char *const lb[4], char v[4][14], uint32_t dim)
{
    uint32_t k, l = ow_ly_now();
    cv_begin(240, 240 - OW_BAR_Y, LY_BG[l]);
    for (k = 0; k < 4u; k++) {
        ow_text_c((int32_t)k * 60, 60, 0, &AF_S, lb[k], LY_DIM[l]);
        ow_text_c((int32_t)k * 60, 60, 11, text_w(&AF_M, v[k]) > OW_KNOB_W ? &AF_S : &AF_M, v[k],
                  (dim >> k) & 1u ? LY_DIM[l] : ui.hot_t && ui.hot_col == k ? OW_FULL : LY_LIGHT[l]);
    }
    cv_blit(0, OW_BAR_Y);
    ow.sig_bar = 0;
    op.sig_bar = 0;
}
static uint32_t ow_ly_now(void)                            /* the selected track's layer (ow_theme's colour) */
{
    uint32_t l;
    for (l = 0; l < LY_N && LY_COL[l] != ux.theme; l++)
        ;
    return l < LY_N ? l : LY_ATMO;
}

static void ow_vol(char *b, int32_t v)                     /* a track's VOLUME as 0 .. 100 % */
{
    int32_t mx = TP[P_LEVEL].max > 0 ? TP[P_LEVEL].max : 127;
    fmt_int(b, (clamp(v, 0, mx) * 100 + mx / 2) / mx);
    str_cpy(b + str_len(b), "%", 2);
}
/* text with extra room between the letters (badges: small capitals read better spaced) */
static void ow_text_sp_on(int32_t x, int32_t y, const aafont_t *f, const char *s, uint16_t c, uint16_t bg, int32_t sp)
{
    char ch[2] = {0, 0};
    for (; *s; s++) {
        ch[0] = *s;
        cv_text_on(x, y, f, ch, c, bg);
        x += text_w(f, ch) + sp;
    }
}
static void ow_text_sp(int32_t x, int32_t y, const aafont_t *f, const char *s, uint16_t c, int32_t sp)
{
    ow_text_sp_on(x, y, f, s, c, cv_bg, sp);
}
static int32_t ow_text_sp_w(const aafont_t *f, const char *s, int32_t sp)
{
    char ch[2] = {0, 0};
    int32_t w = 0;
    for (; *s; s++) {
        ch[0] = *s;
        w += text_w(f, ch) + (s[1] ? sp : 0);
    }
    return w;
}
static void ow_text_c(int32_t x0, int32_t w, int32_t y, const aafont_t *f, const char *s, uint16_t c)
{
    cv_text(x0 + (w - text_w(f, s)) / 2, y, f, s, c);
}
/* (Dec 27) letters on a filled label: their edges blend into its colour, not the page's (dark ones on a bright label looked frayed) */
#define OW_ON(bg, text) do { uint16_t was_ = cv_bg; cv_bg = (bg); text; cv_bg = was_; } while (0)

/* ------------------------------------------------------- the intro (Dec 8) --- */
/* Hyperlands' power-on intro (main.c, in Felucca's splash's place; the audio and MIDI start under it as before): four
 * ridgelines in the layer colours (the bass amber, the drums bone, the pads green, the leads blue) rise from flat, the
 * front one hiding the ones behind (as PULSAR), then HYPERLANDS fades in over them, a small credit to Felucca below.
 * t: ms since it began, ~1400 at the end; one 240 x 124 canvas at rows 58 .. 181 (the rest black) */
#ifdef STYLE_LOOK
#define OW_INTRO_MS 2000u                                  /* (real time: main.c) */
#else
#define OW_INTRO_MS 1400u
#endif
static void ow_intro_line(int32_t xa, int32_t ya, int32_t xb, int32_t yb, uint16_t c)   /* (a 1 px line, DDA) */
{
    int32_t dx = xb - xa, dy = yb - ya, n = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy), i;
    for (i = 0; i <= n; i++) {
        cv_pset(xa + (n ? dx * i / n : 0), ya + (n ? dy * i / n : 0), c);
        cv_pset(xa + (n ? dx * i / n : 0), ya + (n ? dy * i / n : 0) + 1, c);   /* (2 px: it reads at a glance) */
    }
}
/* (Dec 8: the intro came out grey on the FM-1): at power-on Felucca's GREY palette (the
 * stored setting) has ux.mono set, and ux_mix (the letters, the ridgelines) and the text ramps turn every colour grey;
 * our screens clear it (ow_theme), but the intro runs before them. It clears it first */
#ifdef STYLE_LOOK
static void in_frame(float t);
static void ow_intro_begin(void) { ux.mono = 0; ux.gen++; lcd_fill(0, 0, 240, 240, lk_c16(PC_C(PIC_DOTS, PG))); }
static void ow_intro_frame(uint32_t t) { in_frame((float)t); }
#else
static void ow_intro_begin(void)
{
    if (ux.mono) {
        ux.mono = 0;
        ux.gen++;
    }
    lcd_fill(0, 0, 240, 240, 0);
}
/* (Dec 8: the layers' pale tones read as white on the FM-1) its own
 * saturated amber, green, blue, violet */
/* (Dec 15) the ridgelines in bone, paler in front, the name one bone */
static const uint16_t OW_INTRO_C[4] = {OW_GR(0xe8, 0xe0, 0xcc), OW_GR(0xd0, 0xc7, 0xb2), OW_GR(0xb3, 0xaa, 0x95),
                                       OW_GR(0x95, 0x8d, 0x7a)};
#define OW_INTRO_NAME OW_GR(0xf1, 0xe6, 0xcf)
static void ow_intro_frame(uint32_t t)
{
    static const float CX[4] = {0.5f, 0.42f, 0.62f, 0.3f}, CW[4] = {0.22f, 0.05f, 0.3f, 0.04f}, CA[4] = {1.0f, 1.4f, 0.5f, 1.1f};
    float rise = sat((float)t / 900.0f), sky[60];
    int32_t i, r;
    cv_begin(240, 124, OW_BLACK);
    for (i = 0; i < 60; i++)
        sky[i] = 1e9f;
    for (r = 0; r < 4; r++) {                              /* front (the bass) to back, each above those in front */
        float base = 112.0f - (float)r * 9.0f, py = 0.0f;
        int32_t px = 0, pv = 0;
        rise = sat(((float)t - (float)r * 120.0f) / 900.0f);
        rise = rise * rise * (3.0f - 2.0f * rise);
        for (i = 0; i < 60; i++) {
            float x = (float)i / 59.0f, q = (x - CX[r]) / CW[r], b = 1.0f - q * q, y;
            b = b > 0.0f ? b * b : 0.0f;
            b += 0.08f * (0.5f + 0.5f * sin_turns(x * 3.0f + (float)t / 900.0f + (float)r));
            y = base - b * CA[r] * 22.0f * rise;
            if (i && y < sky[i] - 0.3f && pv)
                ow_intro_line(px, (int32_t)py, 24 + i * 192 / 59, (int32_t)y, ux_mix(0, OW_INTRO_C[r], 75 + 25 * (4 - r) / 4));
            pv = y < sky[i] - 0.3f;
            px = 24 + i * 192 / 59;
            py = y;
            if (y < sky[i])
                sky[i] = y;
        }
    }
    {                                                      /* the name, fading in, spaced */
        int32_t pct = (int32_t)(sat(((float)t - 500.0f) / 600.0f) * 100.0f), w = ow_text_sp_w(&AF_L, STYLE_NAME, STYLE_NAME_GAP);
        if (pct > 0) {                                     /* (Dec 15: one bone, Dec 8's rainbow retired) */
            static const char NM[] = STYLE_NAME;
            char ch[2] = {0, 0};
            int32_t x = (240 - w) / 2;
            for (i = 0; NM[i]; i++) {
                uint16_t c = OW_INTRO_NAME;
                ch[0] = NM[i];
                cv_text(x, 4, &AF_L, ch, ux_mix(0, c, pct));
                x += text_w(&AF_L, ch) + STYLE_NAME_GAP;
            }
            ow_text_c(0, 240, 40, &AF_S, STYLE_CREDIT, ux_mix(0, OW_GR(0x8a, 0x96, 0xa5), pct));
        }
    }
    cv_blit(0, 58);
}
#endif

/* the info line: the selected step's flags (synth) or the chosen drum and its hit's flags; STEP REC in red */
#define OW_SEC_XR 176                                    /* the section's right edge, before the CPU's number */
#define OW_INFO_W 96                                     /* from after WRITE (x 84) to the CPU's number */
/* brief (Dec 28), a chord's names: 0 C4 E4 G4 B4, 1 C4 E G B, 2 none (KNOB 2 has it) */
static void ow_info(char *b, uint32_t n, uint32_t brief)
{
    const track_t *t = TSEL;
    const step_t *s = ow.sel >= 0 ? &t->step[ow.sel] : 0;
    b[0] = 0;
    if (drum_track(t)) {
        ow_lname(t, ow_glane(), b, n);
        ds_hit_t h;
        if (s && ow_lget(s, ow.sel_lane, &h)) {
            if (h.roll > 1u) { str_cpy(b + str_len(b), " x", n - str_len(b)); fmt_int(b + str_len(b), (int32_t)h.roll); }
            if (h.acc) str_cpy(b + str_len(b), " ACC", n - str_len(b));
            if (ow_hchance(&h) < 100u) { str_cpy(b + str_len(b), " ", n - str_len(b)); fmt_int(b + str_len(b), (int32_t)ow_hchance(&h)); str_cpy(b + str_len(b), "%", n - str_len(b)); }
        }
        if (text_w(&AF_S, b) > OW_INFO_W) {                /* (Dec 28) HIGH COWBELL 50% ran into the CPU's number: the grid's short name */
            char c[24];
            ow_lname(t, ow_glane(), c, sizeof c);
            str_cpy(c, b + str_len(c), sizeof c);
            str_cpy(b, ow_labbr(t, ow_glane()), n);
            str_cpy(b + str_len(b), c, n - str_len(b));
        }
        return;
    }
    if (!s)
        return;
    if (s->time == ST_NOTE && s->n && brief < 2u) {        /* (Dec 3) the cursor step's notes: the chord, by name */
        uint32_t j;
        for (j = 0; j < s->n; j++) {
            if (j)
                str_cpy(b + str_len(b), " ", n - str_len(b));
            note_name(b + str_len(b), s->note[j]);
            while (j && brief && b[0] && (b[str_len(b) - 1u] == '-' || (b[str_len(b) - 1u] >= '0' && b[str_len(b) - 1u] <= '9')))
                b[str_len(b) - 1u] = 0;                    /* (its octave) */
        }
        str_cpy(b + str_len(b), " ", n - str_len(b));
    }
    if (step_ratchet(s) > 1u) { str_cpy(b + str_len(b), "x", n - str_len(b)); fmt_int(b + str_len(b), (int32_t)step_ratchet(s)); }
    if (s->flags & SF_SLIDE) str_cpy(b + str_len(b), b[0] ? " SLIDE" : "SLIDE", n - str_len(b));
    if (s->flags & SF_ACCENT) str_cpy(b + str_len(b), b[0] ? " ACC" : "ACC", n - str_len(b));
    if (step_chance(s) < 100u) {
        if (b[0]) str_cpy(b + str_len(b), " ", n - str_len(b));
        fmt_int(b + str_len(b), (int32_t)step_chance(s));
        str_cpy(b + str_len(b), "%", n - str_len(b));
    }
}

/* the piano roll of the bar shown: rows = semitones (the track's notes fitted, 18..36 rows), a small keyboard at the
 * left, beat lines, the notes as flat bars (softer dimmer; accent a white top edge, ratchet a split, chance fainter,
 * slide a tail), the selected one outlined, the playhead a thin line; nothing selected: the new note's row lit */
static void ow_draw_roll(int32_t y0, int32_t h)
{
    const track_t *t = TSEL;
    uint32_t len = ow_len(), i, j, lo = 127, hi = 0, rows, b0 = ow.bar * 16u;
    int32_t rh, x0 = 16, cw = 14, top, r;
#ifdef STYLE_LOOK
    uint16_t col = pg_trk(song.sel);
#else
    uint16_t col = T_THEME;
#endif
    for (i = 0; i < len; i++)
        if (t->step[i].time == ST_NOTE)
            for (j = 0; j < t->step[i].n; j++) {
                lo = t->step[i].note[j] < lo ? t->step[i].note[j] : lo;
                hi = t->step[i].note[j] > hi ? t->step[i].note[j] : hi;
            }
    if (ow.sel < 0 || lo > hi) {
        lo = ow.def_pitch < lo ? ow.def_pitch : lo;
        hi = ow.def_pitch > hi ? ow.def_pitch : hi;
    }
    rows = hi - lo + 1u;
    if (rows < 18u) {                                      /* at least 18 rows, centred on the notes */
        uint32_t pad = (18u - rows) / 2u;
        lo = lo >= pad ? lo - pad : 0u;
        rows = 18u;
    }
    if (rows > 36u) {                                      /* at most 36: around what is being edited */
        uint32_t c = ow.sel >= 0 && t->step[ow.sel].time == ST_NOTE && t->step[ow.sel].n ? t->step[ow.sel].note[0] : ow.def_pitch;
        lo = c > 18u ? c - 18u : 0u;
        rows = 36u;
    }
    if (lo + rows > 128u)
        lo = 128u - rows;
    rh = h / (int32_t)rows;
    top = y0 + (h - rh * (int32_t)rows) / 2;
    for (r = 0; r < (int32_t)rows; r++) {                  /* rows, the keyboard (the highest note on top) */
        uint32_t n = lo + rows - 1u - (uint32_t)r;
        int32_t y = top + r * rh, blk = (int32_t)((0x54Au >> (n % 12u)) & 1u);   /* (C# D# F# G# A#) */
        cv_rect(x0, y, cw * 16, rh, blk ? OW_ROW_B : OW_ROW_W);
        if (ow.sel < 0 && n == ow.def_pitch && !ow.srec) {   /* the new note's row (where a tap lands) */
            cv_rect(x0, y, cw * 16, rh, ux_mix(blk ? OW_ROW_B : OW_ROW_W, OW_YELLOW, 10));
            cv_rect(13, y, 3, rh > 2 ? rh : 2, OW_YELLOW);
        }
#ifdef STYLE_LOOK
        cv_rect(0, y, 13, rh - (rh > 3), blk ? OW_FULL : ux_mix(OW_BLACK, OW_FULL, 18));
#else
        cv_rect(0, y, 13, rh - (rh > 3), blk ? OW_RGB(0x2a, 0x33, 0x40) : OW_RGB(0xcf, 0xd6, 0xdf));
#endif
        if (n % 12u == 0u)
            cv_rect(x0, y + rh - 1, cw * 16, 1, OW_ROW_C);  /* the C rows */
    }
    for (i = 0; i <= 16u; i++)                             /* step lines, the beats brighter */
        cv_rect(x0 + (int32_t)i * cw - (i == 16u), top, 1, rh * (int32_t)rows, i % 4u ? OW_ROW_S : OW_ROW_C);
    if (ow.sel >= 0 && (uint32_t)ow.sel / 16u == ow.bar) {   /* (Dec 3) the cursor column: red WRITE, dim PLAY */
        int32_t cx = x0 + (ow.sel % 16) * cw, cw_on = ow.wr && !song.playing;   /* (Dec 28: playing, the keys do not go there) */
#ifdef STYLE_LOOK
        cv_rect(cx + 1, top, cw - 1, rh * (int32_t)rows, ux_mix(OW_BLACK, cw_on ? OW_REC : HW_DIMT, 20));
#else
        cv_rect(cx + 1, top, cw - 1, rh * (int32_t)rows, ux_mix(OW_BLACK, cw_on ? T_REC : HW_DIMT, 18));
#endif
        cv_frame(cx, top, cw + 1, rh * (int32_t)rows, cw_on ? OW_REC : HW_DIMT);
    }
    for (i = 0; i < len; i++) {                            /* the notes that sound in this bar */
        const step_t *s = &t->step[i];
        uint32_t nl, a, e;
        if (s->time != ST_NOTE || !s->n)
            continue;
        nl = note_len(t, i);
        if (i + nl <= b0 || i >= b0 + 16u)
            continue;
        a = i < b0 ? 0u : i - b0;
        e = i + nl > b0 + 16u ? 16u : i + nl - b0;
        for (j = 0; j < s->n; j++) {
            int32_t row = (int32_t)(lo + rows - 1u) - (int32_t)s->note[j], x = x0 + (int32_t)a * cw + 1,
                    w = (int32_t)(e - a) * cw - 1, y;
            uint16_t c = ow_vel_col((s->flags & SF_ACCENT) ? 127u : s->vel, col);
            if (row < 0 || row >= (int32_t)rows)
                continue;
            y = top + row * rh;
#ifndef STYLE_LOOK
            if (ow.sel == (int16_t)i)                      /* (the selected: the track's light) */
                c = ux.accent;
#endif
            if (step_chance(s) < 100u)
                c = ux_mix(OW_BLACK, c, 55);
#ifdef STYLE_LOOK
            pg_pill(x, y, w, rh - (rh > 3), c, (0x54Au >> (s->note[j] % 12u)) & 1u ? OW_ROW_B : OW_ROW_W);
#else
            cv_rect(x, y, w, rh - (rh > 3), c);
#endif
            if (i < b0)                                    /* carried over from the bar before */
#ifdef STYLE_LOOK
                cv_rect(x, y, 2, rh - (rh > 3), OW_FULL);
#else
                cv_rect(x, y, 2, rh - (rh > 3), OW_RGB(0xc8, 0xc8, 0xc8));
#endif
            if (s->flags & SF_ACCENT)
                cv_rect(x, y, w, 1, OW_FULL);
            if (step_ratchet(s) > 1u && i >= b0) {         /* a split per hit, in its first step */
                uint32_t q, rt = step_ratchet(s);
                for (q = 1; q < rt; q++)
                    cv_rect(x + (cw * (int32_t)q) / (int32_t)rt - 1, y, 1, rh - (rh > 3), OW_BLACK);
            }
            if ((s->flags & SF_SLIDE) && e < 16u)          /* slide: a tail into the next step */
                cv_rect(x + w, y + rh / 2 - 1, cw / 2, 2, c);
#ifdef STYLE_LOOK
            if (ow.sel == (int16_t)i) {
                pg_pill(x - 1, y - 1, w + 2, rh + 1, OW_FULL, OW_ROW_W);
                pg_pill(x + 1, y + 1, w - 2, rh - 3, c, OW_FULL);
            }
#else
            if (ow.sel == (int16_t)i)
                cv_frame(x - 1, y - 1, w + 2, rh + 1, 0xFFFFu);
#endif
        }
    }
    if (song.playing && t->seq_idx / 16u == ow.bar) {      /* the playhead: its column lit, a line of light */
        int32_t px = x0 + (int32_t)(t->seq_idx % 16u) * cw;
        cv_rect(px, top, 1, rh * (int32_t)rows, ux.accent);
    }
    for (i = 0; i < len && !(t->step[i].time == ST_NOTE && t->step[i].n); i++)
        ;
    if (i == len && !ow.srec) {                            /* empty: the prototype's box */
        cv_rect(x0 + 8, y0 + h / 2 - 28, cw * 16 - 16, 54, OW_GR(0x05, 0x07, 0x0a));
        ow_text_c(x0, cw * 16, y0 + h / 2 - 24, &AF_M, "No notes yet", HW_WHITE);
        ow_text_c(x0, cw * 16, y0 + h / 2 - 4, &AF_S, ow_rec_live() ? "Play keys: it records you" : ow.wr ? "Play keys: notes go in here" : "PLAY: the keys just play", HW_DIMT);
        ow_text_c(x0, cw * 16, y0 + h / 2 + 10, &AF_S, CN_K "2 moves, " CN_SEL ": WRITE / PLAY", HW_DIMT);
    }
}

/* the drum grid: 8 drums x the 16 steps of the bar, every cell visible; hits filled (accent brighter), the chosen
 * drum's row lit, the selected hit outlined, the playhead column faintly lit */
static void ow_draw_grid(int32_t y0, int32_t h)
{
    const track_t *t = TSEL;
    uint32_t l, p, len = ow_len();
    int32_t rh = h / NLANE, x0 = 42, cw = 12, top = y0 + (h - rh * NLANE) / 2;
    for (l = 0; l < NLANE; l++) {
        int32_t y = top + (int32_t)l * rh;
        uint32_t L = ow.bank * 8u + l;                     /* (Dec 7) the bank's lane */
        if (L >= OW_NDL)
            break;
        if (l == ow.lane)
            cv_rect(0, y, 240, rh, OW_SELBG(ow_ly_now()));
        cv_text(2, y + (rh - 15) / 2, &AF_S, ow_labbr(t, L), l == ow.lane ? ux.accent : HW_DIMT);
        for (p = 0; p < 16u; p++) {
            uint32_t i = ow.bar * 16u + p;
            const step_t *s = &t->step[i];
            int32_t x = x0 + (int32_t)p * cw;
            uint16_t c;
            if (i >= len)
                break;
#ifdef STYLE_LOOK
            uint16_t bg = song.playing && t->seq_idx == i ? ux_mix(OW_BLACK, OW_FULL, 14) : l == ow.lane ? HW_BAR : OW_BLACK;
            int32_t X = (x + cw / 2) * 16, Y = y * 16 + rh * 8;
#endif
            if (song.playing && t->seq_idx == i)
#ifdef STYLE_LOOK
                cv_rect(x, y, cw, rh, bg);
#else
                cv_rect(x, y, cw, rh, ux_mix(OW_BLACK, ux.theme, 12));
#endif
            ds_hit_t dh;
            if (ow_lget(s, L, &dh)) {
#ifdef STYLE_LOOK
                int acc = dh.acc;
                c = ow_hchance(&dh) < 100u ? ux_mix(bg, pg_trk(song.sel), 50) : pg_trk(song.sel);
                pg_dot(X, Y, acc ? 90 : 46 + (int32_t)(dh.vel ? dh.vel : 96u) * 34 / 127, c, bg);
#else
                c = dh.acc ? 0xFFFFu : ow_vel_col(dh.vel, l == ow.lane ? ux.accent : ux_mix(OW_BLACK, ux.theme, 70));
                if (ow_hchance(&dh) < 100u)
                    c = ux_mix(OW_BLACK, c, 55);
                cv_rect(x + 1, y + 2, cw - 2, rh - 4, c);
#endif
                if (dh.roll > 1u) {
                    uint32_t q, rt = dh.roll;
                    for (q = 1; q < rt; q++)
#ifdef STYLE_LOOK
                        cv_rect(x + 1 + ((cw - 2) * (int32_t)q) / (int32_t)rt, y + 2, 1, rh - 4, bg);
#else
                        cv_rect(x + 1 + ((cw - 2) * (int32_t)q) / (int32_t)rt, y + 2, 1, rh - 4, OW_BLACK);
#endif
                }
#ifdef STYLE_LOOK
            } else
                pg_dot(X, Y, p % 4u ? 14 : 24, ux_mix(bg, OW_FULL, p % 4u ? 45 : 60), bg);
#else
            } else {
                cv_rect(x + 1, y + 2, cw - 2, rh - 4, p % 4u ? OW_RGB(0x10, 0x15, 0x1c) : OW_RGB(0x1a, 0x1d, 0x24));
            }
#endif
            if (ow.sel == (int16_t)i && ow.sel_lane == L)
                cv_frame(x, y + 1, cw, rh - 2, OW_FULL);
        }
    }
}

/* the song view (SEQ held): TEMPO large, LENGTH as one block per bar (the playing bar lit) */
/* (Dec 16: no cue in the song view that you are on one of its three pages, as GLO has) the page's name, then
 * a dot a page, this one lit (GLO's), then "1 / 3" */
static void ow_spg_head(int32_t y0, const char *nm)
{
    uint32_t q, l = ow_ly_now();
    int32_t x = 8 + (int32_t)text_w(&AF_S, nm) + 8;
    cv_text(8, y0 + 4, &AF_S, nm, HW_WHITE);
    for (q = 0; q < 3u; q++)
        cv_rect(x + (int32_t)q * 10, y0 + 10, 6, 3, q == ow.spg ? LY_COL[l] : OW_GR(0x2a, 0x33, 0x3d));
}
/* "SAVE CHANGES?", the song, then what each button does (in the dialog's place: ui_draw.c) */
static void ow_svl_draw(void)
{
    char b[24], n[16];
    uint32_t p = ui.confirm_trk;
    ow_theme();
    lcd_fill(0, H_HEAD, 240, 240 - H_HEAD, OW_BLACK);
    ui.head_sig = ~0u;
    cv_begin(240, 124, OW_BLACK);
    ow_cur_label(b, sizeof b);
    ow_text_c(0, 240, 0, &AF_M, "SAVE YOUR CHANGES?", HW_WHITE);
    ow_text_c(0, 240, 20, &AF_M, b, LY_LIGHT[ow_ly_now()]);
    if (p > OW_NRHY) {
        ow_slot_label(n, p - OW_NRHY - 1u);
    } else
        str_cpy(n, ow_pick_rhy_name(p), sizeof n);
    str_cpy(b, "THEN LOADS ", sizeof b);
    str_cpy(b + str_len(b), n, sizeof b - str_len(b));
    cv_text(28, 52, &AF_M, CN_SAVE, HW_WHITE);
    if (ow_svl_slot() < OW_NSONG) {
        str_cpy(n, "SAVES IT AS ", sizeof n);              /* (where it goes: its own slot, or the first free one) */
        ow_slot_label(n + 12, ow_svl_slot());
    } else
        str_cpy(n, "SONGS FULL", sizeof n);
    cv_text(92, 54, &AF_S, n, HW_DIMT);
    cv_text(92, 68, &AF_S, b, HW_DIMT);
    cv_text(28, 90, &AF_M, CN_HOME, HW_WHITE);
    cv_text(92, 92, &AF_S, "LOADS, LOSES CHANGES", HW_DIMT);
    cv_blit(0, 66);
    cv_begin(240, 20, OW_BLACK);
    ow_text_c(0, 240, 2, &AF_S, "ANY OTHER BUTTON: GO BACK", HW_DIMT);
    cv_blit(0, 204);
}

static void ow_draw_song(int32_t y0, int32_t h)            /* the prototype's SEQ SETTINGS */
{
    char b[32], nm[24];
    uint32_t i, n = ow_nbars(), l = ow_ly_now(), now = fm1_ms, cur = song.playing ? TSEL->seq_idx / 16u : 0xFFu;
    int32_t bpm = song.g[G_BPM] > 20 ? song.g[G_BPM] : 120;
    ow_spg_head(y0, "SEQ SETTINGS");
    if (ow.pick > OW_NRHY) {                               /* the song: the one picked (loads when a button is pressed) */
        ow_slot_label(b, ow.pick - OW_NRHY - 1u);
        if (ow_song_name(ow.pick - OW_NRHY - 1u, nm) && nm[0]) {
            str_cpy(b + str_len(b), " ", 2);
            str_cpy(b + str_len(b), nm, sizeof b - str_len(b));
        }
    } else if (ow.pick)
        str_cpy(b, ow_pick_rhy_name(ow.pick), sizeof b);
    else
        ow_cur_label(b, sizeof b);
    ow_text_c(0, 240, y0 + 20, &AF_M, b, ow.pick ? LY_LIGHT[l] : HW_WHITE);
    if (ow.pick)
        ow_text_c(0, 240, y0 + 40, &AF_S, "LOADS WHEN A BUTTON IS PRESSED", LY_LIGHT[l]);
    ow_text_c(2, 80, y0 + 58, &AF_S, "TEMPO", HW_DIMT);
    ow_text_c(80, 80, y0 + 58, &AF_S, "LENGTH", HW_DIMT);
    ow_text_c(158, 80, y0 + 58, &AF_S, STYLE_WORLD_TITLE, HW_DIMT);
    fmt_int(b, bpm);                                       /* TEMPO: the number, a light on the beat */
    ow_text_c(2, 80, y0 + 76, &AF_L, b, LY_LIGHT[l]);
    ow_text_c(2, 80, y0 + 110, &AF_S, "BPM", HW_DIMT);
    {
        uint32_t beat = 60000u / (uint32_t)bpm, ph = now % beat, f = 255u - ph * 255u / beat, b3 = f * f / 255u * f / 255u;
#ifdef STYLE_LOOK
        pg_dot(42 * 16, (y0 + 134) * 16, 34 + (int32_t)(b3 * 50u / 255u), pg_trk(1), OW_BLACK);
#else
        int32_t r = 3 + (int32_t)(b3 * 2u / 255u);
        cv_rect(42 - r, y0 + 132 - r, 2 * r, 2 * r, ux_mix(OW_BLACK, LY_COL[l], 25 + (int32_t)(b3 * 75u / 255u)));
#endif
    }
    {                                                      /* LENGTH: a block a bar (rows of 8), the playing one white */
        uint32_t cols = n > 8u ? 8u : n, rows = (n + 7u) / 8u;
        int32_t bw = (int32_t)(64u / cols) - 2, x0, yb;
        bw = bw > 9 ? 9 : bw;
        x0 = 120 - ((int32_t)cols * (bw + 2) - 2) / 2;
        yb = y0 + 100 - ((int32_t)rows * (bw + 2)) / 2;
        for (i = 0; i < n; i++) {
            int32_t sc = arr_sec_of(i);                    /* (Dec 16, round 2) a bar in a section: its colour */
#ifdef STYLE_LOOK
            pg_dot((x0 + (int32_t)(i % 8u) * (bw + 2)) * 16 + bw * 8, (yb + (int32_t)(i / 8u) * (bw + 2)) * 16 + bw * 8, i == cur ? bw * 9 : bw * 6,
                    i == cur ? OW_FULL : sc >= 0 ? pg_trk(pg_sec((uint32_t)sc)) : ux_mix(OW_BLACK, OW_FULL, 40), OW_BLACK);
#else
            cv_rect(x0 + (int32_t)(i % 8u) * (bw + 2), yb + (int32_t)(i / 8u) * (bw + 2), bw, bw,
                    i == cur ? 0xFFFFu : sc >= 0 ? LY_COL[OW_SEC_LY[sc]] : ux_mix(OW_BLACK, LY_COL[l], i % 4u ? 45 : 75));
#endif
        }
        fmt_int(b, (int32_t)n);
        str_cpy(b + str_len(b), n > 1u ? " BARS" : " BAR", 6);
        ow_text_c(80, 80, y0 + 124, &AF_S, b, HW_WHITE);
    }
#ifdef STYLE_LOOK
    pg_thumb(168, y0 + 76);
    ow_text_c(158, 80, y0 + 124, &AF_S, N_WORLD[OW_HOMEOFF() ? OW_WOFF : ow_world()], HW_WHITE);
#else
    if (OW_HOMEOFF()) {                                    /* WORLD OFF: four small track rows, as HOME will show them */
        int32_t bx = 168, by = y0 + 76, r;
        for (r = 0; r < 4; r++) {
            uint32_t li = ow_layer(ow_trk_cat(&trk[r]));
            cv_rect(bx, by + r * 12, 60, 10, LY_BG[li]);
            cv_rect(bx + 2, by + r * 12 + 2, 6, 6, LY_COL[li]);
            cv_rect(bx + 12, by + r * 12 + 4, 30, 2, LY_DIM[li]);
        }
        ow_text_c(158, 80, y0 + 124, &AF_S, "OFF", HW_WHITE);
    } else {                                               /* (Dec 16) WORLD: a small live sketch of each of the six */
        int32_t bx = 168, by = y0 + 76, bw = 60, bh = 46, k, w = (int32_t)ow_world(), cx = bx + bw / 2, cy = by + bh / 2, px = 0, py = 0;
        uint32_t t = now;
        cv_rect(bx, by, bw, bh, 0);
        if (w == 9) {                                      /* PULSAR: ridgelines, the front one moving */
            for (k = 0; k < 5; k++) {
                int32_t x, yb = by + 12 + k * 7;
                for (x = 0; x <= bw; x += 3) {
                    int32_t q = x - bw / 2, bump = q * q < 100 ? (100 - q * q) * (5 - k) / (k ? 60 : 40) : 0,
                            yy = yb - bump - (k == 4 ? (int32_t)((sine_i((t % 1000u) * 4294967u + (uint32_t)x * 90000000u) + 32768) * 2 / 65536) : 0);
                    if (x)
                        cv_line(px, py, bx + x, yy, ux_mix(0, LY_COL[k == 4 ? LY_UNDER : LY_SKY], 30 + k * 14));
                    px = bx + x;
                    py = yy;
                }
            }
        } else if (w == 16) {                              /* CHROMA: the ring and a turning chord */
            uint32_t r0 = (t / 600u) % 12u;
            for (k = 0; k < 48; k++)
                cv_pset(cx + (int32_t)sine_i((uint32_t)k * 89478485u) * 18 / 32768, cy - (int32_t)sine_i((uint32_t)k * 89478485u + 0x40000000u) * 18 / 32768,
                        ux_mix(0, HW_WHITE, 35));
            for (k = 0; k < 3; k++) {
                uint32_t a = (r0 + (uint32_t)(k == 0 ? 0 : k == 1 ? 3 : 7)) * 357913941u, b = (r0 + (uint32_t)(k == 0 ? 3 : k == 1 ? 7 : 0)) * 357913941u;
                cv_line(cx + (int32_t)sine_i(a) * 18 / 32768, cy - (int32_t)sine_i(a + 0x40000000u) * 18 / 32768,
                        cx + (int32_t)sine_i(b) * 18 / 32768, cy - (int32_t)sine_i(b + 0x40000000u) * 18 / 32768, LY_COL[LY_ATMO]);
            }
        } else if (w == 25) {                              /* IRIS: spokes round a core, pulsing */
            for (k = 0; k < 32; k++) {
                uint32_t a = (uint32_t)k * 134217728u;
                int32_t ln = 4 + (int32_t)((sine_i((t % 1500u) * 2863311u + (uint32_t)k * 900000000u) + 32768) * 9 / 65536),
                        sx = (int32_t)sine_i(a), cy2 = (int32_t)sine_i(a + 0x40000000u);
                cv_line(cx + sx * 8 / 32768, cy - cy2 * 8 / 32768, cx + sx * (8 + ln) / 32768, cy - cy2 * (8 + ln) / 32768,
                        LY_COL[k < 6 || k > 26 ? LY_UNDER : k < 11 || k > 21 ? LY_ATMO : k < 14 || k > 18 ? LY_SKY : LY_STORM]);
            }
            cv_rect(cx - 1, cy - 1, 3, 3, 0xFFFFu);
        } else if (w == 24) {                              /* HALO: flat rings, the back ones rising */
            for (k = 0; k < 7; k++) {
                int32_t rx = 4 + k * 4, ry = rx / 3, q, ph = (int32_t)(t / 50u % 64u);
                for (q = 0; q < 48; q++) {
                    uint32_t a = (uint32_t)q * 89478485u;
                    int32_t up = k >= 4 ? (int32_t)((sine_i(a * 3u + (uint32_t)ph * 67108864u) + 32768) * (k - 3) * 3 / 65536) : 0,
                            back = (int32_t)sine_i(a + 0x40000000u) > 0 ? up : up / 3;
                    cv_pset(cx + (int32_t)sine_i(a) * rx / 32768, cy + 8 - (int32_t)sine_i(a + 0x40000000u) * ry / 32768 - back,
                            k % 3 == 1 ? LY_COL[LY_STORM] : ux_mix(0, HW_WHITE, 60));
                }
            }
        } else if (w == 26) {                              /* DUST: stippled columns */
            for (k = 0; k < 140; k++) {
                int32_t x = (int32_t)(((uint32_t)k * 2654435761u >> 26) % 60u), hh = 6 + (int32_t)((sine_i((uint32_t)x * 70000000u + (t % 3000u) * 1431655u) + 32768) * 24 / 65536);
                int32_t y = (int32_t)(((uint32_t)k * 2246822519u >> 24) % (uint32_t)hh);
                cv_pset(bx + x, by + bh - 6 - y * y / hh, x < 12 ? LY_COL[LY_UNDER] : LY_COL[LY_GROUND]);
            }
        } else {                                           /* ETHER: four traces */
            for (k = 0; k < 4; k++) {
                int32_t x, yb = by + 7 + k * 11;
                for (x = 0; x <= bw; x += 2) {
                    int32_t yy = yb - (int32_t)sine_i((uint32_t)x * (60000000u + (uint32_t)k * 20000000u) + (t % 2000u) * 2147483u) * 3 / 32768;
                    if (x)
                        cv_line(px, py, bx + x, yy, LY_COL[k == 0 ? LY_GROUND : k == 1 ? LY_UNDER : k == 2 ? LY_ATMO : LY_SKY]);
                    px = bx + x;
                    py = yy;
                }
            }
        }
        ow_text_c(158, 80, y0 + 124, &AF_S, N_WORLD[w % OW_NWORLD], HW_WHITE);
    }
#endif
    ow_text_c(0, 240, y0 + h - 20, &AF_S, ow.pick ? "" : "REC TWICE: CLEAR SONG", HW_DIMT);
}

/* ------------------------------------------------------- song mode's pages (Dec 16) --- */
/* the song view's SECTIONS and ARRANGE pages; tap SEQ in the view for the next */
static void ow_arr_time(char *b, uint32_t bars)            /* m:ss at the song's tempo */
{
    uint32_t bpm = (uint32_t)(song.g[G_BPM] > 20 ? song.g[G_BPM] : 120), sec = bars * 240u / bpm, l;
    fmt_int(b, (int32_t)(sec / 60u));
    l = str_len(b);
    b[l] = ':';
    b[l + 1u] = (char)('0' + (sec % 60u) / 10u);
    b[l + 2u] = (char)('0' + sec % 10u);
    b[l + 3u] = 0;
}
/* (Dec 16, round 2) the song to scale in a strip: each row its section's colour, what has played bright, the rest dim,
 * the playhead white (top bar, hold HOME) */
static void ow_song_strip(int32_t x0, int32_t y, int32_t w, int32_t h)
{
    uint32_t i, tot = arr_bars(), acc = 0, done = ar_done();
    if (!tot)
        return;
    for (i = 0; i < arr.nrow; i++) {
        const arr_row_t *r = &arr.row[i];
        uint32_t bars = (uint32_t)arr_sec(r->sec)->len * (r->rep ? r->rep : 1u);
        int32_t a = x0 + w * (int32_t)acc / (int32_t)tot, e = x0 + w * (int32_t)(acc + bars) / (int32_t)tot,
                p = x0 + w * (int32_t)(done < acc ? acc : done > acc + bars ? acc + bars : done) / (int32_t)tot;
        uint16_t c = LY_COL[OW_SEC_LY[r->sec % ARR_NSEC]];
        e = e - 1 > a ? e - 1 : a + 1;                     /* (a gap between rows) */
        cv_rect(a, y, e - a, h, ux_mix(OW_BLACK, c, 35));
        if (p > a)
            cv_rect(a, y, (p < e ? p : e) - a, h, c);
        acc += bars;
    }
    cv_rect(x0 + w * (int32_t)(done < tot ? done : tot) / (int32_t)tot, y - (h < 4 ? 0 : 1), 2, h + (h < 4 ? 0 : 2), OW_FULL);
}
static void ow_arr_knob(uint32_t k, int32_t s)
{
    uint32_t nb = ow_nbars();
    if (ow.spg == 1u) {                                    /* SECTIONS: SECTION START LENGTH NAME */
        arr_sec_t *q = &arr.sec[ow.ssel % ARR_NSEC];
        if (k == 0u) {
            ow.ssel = (uint8_t)clamp((int32_t)ow.ssel + s, 0, ARR_NSEC - 1);
        } else if (k == 1u) {
            if (!q->len) {                                 /* (a new section: one bar, after the last used) */
                q->len = 1;
                q->name = (uint8_t)(ow.ssel % ARR_NNAMES);
            }
            q->start = (uint8_t)clamp((int32_t)q->start + s, 0, (int32_t)nb - 1);
            if ((uint32_t)q->start + q->len > nb)
                q->len = (uint8_t)(nb - q->start);
        } else if (k == 2u) {
            if (!q->len && s > 0)
                q->name = (uint8_t)(ow.ssel % ARR_NNAMES);
            q->len = (uint8_t)clamp((int32_t)q->len + s, 0, (int32_t)(nb - q->start));   /* (0: the section unused) */
        } else if (q->len) {
            q->name = (uint8_t)((q->name + ARR_NNAMES + (s > 0 ? 1u : ARR_NNAMES - 1u)) % ARR_NNAMES);
        }
        return;
    }
    if (k == 0u) {                                         /* ARRANGE: ROW (the END line after the last) */
        ow.arow = (uint8_t)clamp((int32_t)ow.arow + s, 0, (int32_t)arr.nrow);
    } else if (k == 3u) {                                  /* (round 2) FILL: the drums fill into the row's last bar (PLAYS,
                                                            * here before: hold SEQ + PLAY, ow_seq_play) */
        if (ow.arow < arr.nrow)
            arr.row[ow.arow].flags = (uint8_t)(s > 0 ? arr.row[ow.arow].flags | ARR_FFILL : arr.row[ow.arow].flags & ~ARR_FFILL);
    } else if (ow.arow >= arr.nrow) {                      /* the END line: K2 the end; K2 on it adds a row */
        if (k == 1u && arr.nrow < ARR_NROW && s > 0) {
            uint32_t sc = ARR_NSEC, i;
            for (i = 0; i < ARR_NSEC; i++)                 /* (the first section used) */
                if (arr.sec[i].len) {
                    sc = i;
                    break;
                }
            if (sc < ARR_NSEC) {                           /* (Dec 29: it asked for section A, whatever else there was) */
                arr.row[arr.nrow] = (arr_row_t){(uint8_t)sc, 1, 0, 0};
                arr.nrow++;
            }
        } else if (k == 2u) {                              /* STOP, FROM TOP, NEXT SONG (round 2: a setlist) */
            arr.end = (uint8_t)clamp((int32_t)arr.end + (s > 0 ? 1 : -1), ARR_STOP, ARR_NEXT);
        }
    } else if (k == 1u) {                                  /* SECTION: the used ones in turn */
        arr_row_t *r = &arr.row[ow.arow];
        uint32_t i, sc = r->sec;
        for (i = 0; i < ARR_NSEC; i++) {
            sc = (sc + (s > 0 ? 1u : ARR_NSEC - 1u)) % ARR_NSEC;
            if (arr.sec[sc].len)
                break;
        }
        r->sec = (uint8_t)sc;
    } else if (k == 2u) {                                  /* REPEATS */
        arr_row_t *r = &arr.row[ow.arow];
        r->rep = (uint8_t)clamp((int32_t)r->rep + s, 1, 16);
    }
}
/* ARRANGE's keys: lower 1-4 mute a track in the row, upper 1 copies the row below it, upper 2 deletes it (Dec 29:
 * on END the row above it, so pressed again and again it clears them all) */
static void ow_arr_keys(uint32_t lkeys)
{
    uint32_t k;
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k);
        if (!((lkeys >> k) & 1u))
            continue;
        if (!key_black(k) && p < NTRK && ow.arow < arr.nrow)
            arr.row[ow.arow].mute ^= (uint8_t)(1u << p);
        else if (key_black(k) && p == 0u && ow.arow < arr.nrow && arr.nrow < ARR_NROW) {
            arr_copy(ow.arow);
            ow.arow++;
        } else if (key_black(k) && p == 1u && arr.nrow) {
            arr_del(ow.arow < arr.nrow ? ow.arow : arr.nrow - 1u);
            if (ow.arow > arr.nrow)
                ow.arow = arr.nrow;
        }
        ui.force = 1;
    }
}
static int ow_arr_any(void)                                /* a section in use */
{
    uint32_t i;
    for (i = 0; i < ARR_NSEC && !arr.sec[i].len; i++)
        ;
    return i < ARR_NSEC;
}
static void ow_arr_values(char v[4][14], const char *lb[4], uint8_t dim[4])
{
    if (ow.spg == 1u) {
        const arr_sec_t *q = &arr.sec[ow.ssel % ARR_NSEC];
        lb[0] = "SECTION"; lb[1] = "START"; lb[2] = "LENGTH"; lb[3] = "NAME";
        v[0][0] = ARR_LETTER[ow.ssel % ARR_NSEC];
        v[0][1] = 0;
        if (q->len) {
            fmt_int(v[1], q->start + 1);
            fmt_int(v[2], q->len);
            str_cpy(v[2] + str_len(v[2]), q->len > 1u ? " BARS" : " BAR", 8);
            str_cpy(v[3], ARR_NAMES[q->name % ARR_NNAMES], 14);
        } else {
            str_cpy(v[1], "-", 14);
            str_cpy(v[2], "UNUSED", 14);
            str_cpy(v[3], "-", 14);
            dim[1] = dim[3] = 1;
        }
        return;
    }
    lb[0] = "ROW"; lb[1] = "SECTION"; lb[2] = "REPEATS"; lb[3] = "FILL";   /* (Dec 16: PLAYS, a song's, not a
                                                            * row's: hold SEQ + PLAY now; round 2: the row's FILL here) */
    if (ow.arow >= arr.nrow) {
        str_cpy(v[0], "END", 14);
        str_cpy(v[1], arr.nrow < ARR_NROW && ow_arr_any() ? "+ ROW" : "-", 14);
        lb[2] = "END";
        str_cpy(v[2], arr.end == ARR_TOP ? "FROM TOP" : arr.end == ARR_NEXT ? "NEXT SONG" : "STOP", 14);
        lb[3] = "";
        v[3][0] = 0;
        dim[3] = 1;
    } else {
        const arr_row_t *r = &arr.row[ow.arow];
        fmt_int(v[0], ow.arow + 1);
        str_cpy(v[0] + str_len(v[0]), " / ", 4);
        fmt_int(v[0] + str_len(v[0]), arr.nrow);
        v[1][0] = ARR_LETTER[r->sec % ARR_NSEC];
        v[1][1] = ' ';
        str_cpy(v[1] + 2, ARR_NAMES[arr.sec[r->sec % ARR_NSEC].name % ARR_NNAMES], 12);
        str_cpy(v[2], "x", 2);
        fmt_int(v[2] + 1, r->rep);
        str_cpy(v[3], (r->flags & ARR_FFILL) ? "LAST BAR" : "OFF", 14);
        dim[3] = !(r->flags & ARR_FFILL);
    }
}
/* SECTIONS: the bars as a strip with each section's span, then the eight, the chosen one framed */
static void ow_draw_sections(int32_t y0, int32_t h)
{
    uint32_t i, nb = ow_nbars();
    int32_t x0 = 8, w = 224;
    char b[24];
    (void)h;
    ow_spg_head(y0, "SECTIONS");
    cv_rect(x0, y0 + 24, w, 12, OW_GR(0x12, 0x16, 0x1b));
    for (i = 0; i < ARR_NSEC; i++) {
        const arr_sec_t *q = &arr.sec[i];
        int32_t a, e;
        if (!q->len || q->start >= nb)
            continue;
        a = x0 + w * q->start / (int32_t)nb;
        e = x0 + w * (q->start + q->len) / (int32_t)nb;
#ifdef STYLE_LOOK
        cv_rect(a, y0 + 24, e - a - 1 > 1 ? e - a - 1 : 1, 12, pg_trk(pg_sec(i)));
#else
        cv_rect(a, y0 + 24, e - a - 1 > 1 ? e - a - 1 : 1, 12, ux_mix(OW_BLACK, LY_COL[OW_SEC_LY[i]], i == ow.ssel ? 100 : 70));
#endif
        if (i == ow.ssel)
            cv_frame(a - 1, y0 + 22, e - a + 1, 16, OW_FULL);
    }
    if (song.playing) {                                    /* the playing bar */
        uint32_t pb = TSEL->seq_idx / 16u;
        cv_rect(x0 + w * (int32_t)pb / (int32_t)nb, y0 + 38, 2, 3, OW_FULL);
    }
    for (i = 0; i < ARR_NSEC; i++) {
        const arr_sec_t *q = &arr.sec[i];
        int32_t y = y0 + 46 + (int32_t)i * 17;
#ifdef STYLE_LOOK
        uint16_t c = q->len ? OW_FULL : HW_DIMT;
#else
        uint16_t c = q->len ? LY_COL[OW_SEC_LY[i]] : OW_RGB(0x3a, 0x46, 0x52);
#endif
        b[0] = ARR_LETTER[i];
        b[1] = 0;
        if (i == ow.ssel)
            cv_frame(4, y - 2, 232, 17, c);
#ifdef STYLE_LOOK
        if (q->len) pg_ltr(9, y, b[0], pg_sec(i)); else cv_text(11, y, &AF_S, b, c);
        cv_text(30, y, &AF_S, q->len ? ARR_NAMES[q->name % ARR_NNAMES] : "-", c);
#else
        cv_text(10, y, &AF_S, b, c);
        cv_text(28, y, &AF_S, q->len ? ARR_NAMES[q->name % ARR_NNAMES] : "-", q->len ? HW_WHITE : OW_RGB(0x3a, 0x46, 0x52));
#endif
        if (q->len) {
            fmt_int(b, q->start + 1);
            if (q->len > 1u) {
                str_cpy(b + str_len(b), "-", 2);
                fmt_int(b + str_len(b), q->start + q->len);
            }
            cv_text(228 - (int32_t)text_w(&AF_S, b), y, &AF_S, b, HW_DIMT);
        }
    }
}
/* ARRANGE: the whole song to scale (a playhead while it plays), its length, then the rows round the chosen one */
static void ow_draw_arrange(int32_t y0, int32_t h)
{
    uint32_t i, tot = arr_bars(), acc = 0, first;
    int32_t x0 = 8, w = 224;
    char b[32];
    (void)h;
    ow_spg_head(y0, "ARRANGE");
    ow_arr_time(b, tot);
    str_cpy(b + str_len(b), "  ", 3);
    fmt_int(b + str_len(b), (int32_t)tot);
    str_cpy(b + str_len(b), " BARS", 6);
    cv_text(232 - (int32_t)text_w(&AF_S, b), y0 + 4, &AF_S, b, arr.mode == ARR_SEQ ? HW_DIMT : HW_WHITE);
    cv_rect(x0, y0 + 22, w, 6, OW_GR(0x12, 0x16, 0x1b));
    for (i = 0; i < arr.nrow && tot; i++) {                /* the song to scale */
        const arr_row_t *r = &arr.row[i];
        uint32_t bars = (uint32_t)arr_sec(r->sec)->len * r->rep;
        int32_t a = x0 + w * (int32_t)acc / (int32_t)tot, e = x0 + w * (int32_t)(acc + bars) / (int32_t)tot;
#ifdef STYLE_LOOK
        cv_rect(a, y0 + 22, e - a - 1 > 1 ? e - a - 1 : 1, 6, pg_trk(pg_sec(r->sec % ARR_NSEC)));
#else
        cv_rect(a, y0 + 22, e - a - 1 > 1 ? e - a - 1 : 1, 6, ux_mix(OW_BLACK, LY_COL[OW_SEC_LY[r->sec % ARR_NSEC]], r->mute ? 45 : 90));
#endif
        acc += bars;
    }
    if (song.playing && ar.on && arr_song() && tot) {      /* the playhead: the rows played, this one's repeats and bar */
        uint32_t done = 0;
        for (i = 0; i < ar.row && i < arr.nrow; i++)
            done += (uint32_t)arr_sec(arr.row[i].sec)->len * arr.row[i].rep;
        done += (uint32_t)ar.rep * arr_sec(arr.row[ar.row % ARR_NROW].sec)->len + ar.sbar;
        cv_rect(x0 + w * (int32_t)done / (int32_t)tot, y0 + 19, 2, 12, OW_FULL);
    }
    first = ow.arow > 4u ? ow.arow - 4u : 0u;              /* eight lines round the chosen row, then what its keys do */
    if (arr.nrow)                                          /* (Dec 29: nothing here said that a row can go) */
        ow_text_c(0, 240, y0 + 38 + 8 * 17 + 2, &AF_S, CN_ARR, HW_DIMT);
    for (i = first; i <= arr.nrow && i < first + 8u; i++) {
        int32_t y = y0 + 38 + (int32_t)(i - first) * 17;
        int sel = i == ow.arow;
        if (i == arr.nrow) {                               /* the END line */
            if (sel)
                cv_frame(4, y - 2, 232, 17, HW_WHITE);
            cv_text(10, y, &AF_S, "END", HW_DIMT);
            cv_text(60, y, &AF_S, arr.end == ARR_TOP ? "FROM TOP" : arr.end == ARR_NEXT ? "NEXT SONG" : "STOP", HW_WHITE);
            if (!arr.nrow)
                cv_text_r(230, y, &AF_S, ow_arr_any() ? CN_K "2: ADD A ROW" : "MAKE A SECTION FIRST", HW_DIMT, OW_BLACK);
        } else {
            const arr_row_t *r = &arr.row[i];
#ifdef STYLE_LOOK
            uint16_t c = OW_FULL;
#else
            uint16_t c = LY_COL[OW_SEC_LY[r->sec % ARR_NSEC]];
#endif
            uint32_t k;
            int playing = song.playing && ar.on && arr_song() && ar.row == i;
            if (sel)
                cv_frame(4, y - 2, 232, 17, c);
            fmt_int(b, (int32_t)i + 1);
#ifdef STYLE_LOOK
            cv_text(10, y, &AF_S, b, playing ? OW_FULL : HW_DIMT);
            pg_ltr(30, y, ARR_LETTER[r->sec % ARR_NSEC], pg_sec(r->sec % ARR_NSEC));
            cv_text(50, y, &AF_S, ARR_NAMES[arr_sec(r->sec)->name % ARR_NNAMES], c);
#else
            cv_text(10, y, &AF_S, b, playing ? 0xFFFFu : OW_RGB(0x3a, 0x46, 0x52));
            b[0] = ARR_LETTER[r->sec % ARR_NSEC];
            b[1] = ' ';
            str_cpy(b + 2, ARR_NAMES[arr_sec(r->sec)->name % ARR_NNAMES], 12);
            cv_text(32, y, &AF_S, b, c);
#endif
            str_cpy(b, "x", 2);
            fmt_int(b + 1, r->rep);
            cv_text(122, y, &AF_S, b, HW_DIMT);
            if (r->flags & ARR_FFILL) {                    /* (round 2) its FILL */
                cv_rect(146, y, 13, 13, OW_YELLOW);
#ifdef STYLE_LOOK
                cv_free_text(149, y, &AF_S, "F", pg_on(0), OW_YELLOW, 13);
#else
                OW_ON(OW_YELLOW, ow_text_c(146, 13, y, &AF_S, "F", HW_BAR));
#endif
            }
            for (k = 0; k < NTRK; k++) {                   /* its tracks: light plays, red is muted (Dec 29; before, only the
                                                            * muted ones were there, and looked switched on) */
                char t2[2] = {(char)('1' + k), 0};
                int m = (r->mute >> k) & 1u;
#if STYLE_ROW_PLAIN
                const uint16_t mc = ow_bw ? 0xFFFFu : OW_MUTED;   /* (a style's choice: a white number plays, in a red box muted;
                                                                   * B & W: black in a white one) */
                if (m)
                    cv_rect(164 + (int32_t)k * 16, y, 13, 13, mc);
                cv_text_on(164 + (int32_t)k * 16 + (13 - text_w(&AF_S, t2)) / 2, y, &AF_S, t2, m && ow_bw ? 0u : 0xFFFFu, m ? mc : OW_BLACK);
#else
                uint16_t bg = m ? OW_MUTED : HW_WHITE;
                if (m && ow_bw) {                          /* (B & W, without the red: an empty box) */
                    cv_frame(164 + (int32_t)k * 16, y, 13, 13, OW_GR(0x7a, 0x7a, 0x7a));
                    cv_text_on(164 + (int32_t)k * 16 + (13 - text_w(&AF_S, t2)) / 2, y, &AF_S, t2, OW_GR(0x9a, 0x9a, 0x9a), OW_BLACK);
                    continue;
                }
                cv_rect(164 + (int32_t)k * 16, y, 13, 13, bg);
#ifdef STYLE_LOOK
                cv_free_text(171 + (int32_t)k * 16 - text_w(&AF_S, t2) / 2, y, &AF_S, t2, m ? HW_WHITE : OW_BLACK, bg, 13);
#else
                OW_ON(bg, ow_text_c(164 + (int32_t)k * 16, 13, y, &AF_S, t2, m ? 0xFFFFu : OW_BLACK));
#endif
#endif
            }
        }
    }
}

static void ow_knob_values(char v[4][14], const char *lb[4], uint8_t dim[4])
{
    const track_t *t = TSEL;
    const step_t *s = ow.sel >= 0 ? &t->step[ow.sel] : 0;
    uint32_t k;
    for (k = 0; k < 4u; k++) {
        v[k][0] = 0;
        dim[k] = 0;
    }
    if (ow.seq_view && ow.spg) {                           /* (Dec 16) SECTIONS, ARRANGE */
        ow_arr_values(v, lb, dim);
        return;
    }
    if (ow.seq_view) {
        lb[0] = "SEQ"; lb[1] = "TEMPO"; lb[2] = "LENGTH"; lb[3] = STYLE_WORLD_TITLE;
        if (ow.pick > OW_NRHY) {                           /* a saved song: its slot and name */
            char b[24];
            uint32_t l;
            ow_slot_label(v[0], ow.pick - OW_NRHY - 1u);
            l = str_len(v[0]);
            v[0][l] = ' ';
            v[0][l + 1u] = 0;
            if (ow_song_name(ow.pick - OW_NRHY - 1u, b))
                str_cpy(v[0] + l + 1u, b[0] ? b : "SONG", 13 - l);
            else
                str_cpy(v[0] + l + 1u, "EMPTY", 13 - l);
        } else if (ow.pick)
            str_cpy(v[0], ow_pick_rhy_name(ow.pick), 14);
        else
            ow_cur_label(v[0], 14);                        /* (Dec 26) the song playing */
        fmt_int(v[1], song.g[G_BPM]);
        fmt_int(v[2], (int32_t)ow_nbars());
        str_cpy(v[2] + str_len(v[2]), ow_nbars() > 1u ? " BARS" : " BAR", 8);
        str_cpy(v[3], N_WORLD[OW_HOMEOFF() ? OW_WOFF : ow_world()], 14);
        return;
    }
    lb[0] = "BAR"; lb[1] = "LENGTH"; lb[2] = "PITCH"; lb[3] = "VELOCITY";
    fmt_int(v[0], ow.bar + 1);
    str_cpy(v[0] + str_len(v[0]), "/", 3);
    fmt_int(v[0] + str_len(v[0]), (int32_t)ow_nbars());
    if (drum_track(t)) {                                   /* (Dec 7) BANK: the grid's 8; LEVEL: the chosen drum's */
        static const char *const BK[4] = {"KEYS 1-8", "KEYS 9-16", "KEYS 17-24", "KEYS 25-27"};   /* (the drum keyboard's keys: eng_drum.c OW_DKEY) */
        lb[1] = "BANK"; lb[2] = "LEVEL";
        str_cpy(v[1], BK[ow.bank & 3u], 14);
        fmt_int(v[2], t->p[ow_llevel_id(ow_glane())] * 100 / 127);
        str_cpy(v[2] + str_len(v[2]), "%", 14 - str_len(v[2]));
        ds_hit_t h;
        if (s && ow_lget(s, ow.sel_lane, &h))
            fmt_int(v[3], h.vel);
        else {
            str_cpy(v[3], "-", 14);
            dim[3] = 1;
        }
        return;
    }
    lb[1] = "STEP"; lb[2] = "LENGTH";                     /* (Dec 3) BAR STEP LENGTH VELOCITY, at the cursor */
    if (s && !(s->time == ST_NOTE && s->n))
        s = 0;
    fmt_int(v[1], ow.sel >= 0 ? ow.sel % 16 + 1 : 1);
    if (s) {                                               /* the step's notes: the first, + how many more */
        uint32_t l = str_len(v[1]);
        v[1][l] = ' ';
        note_name(v[1] + l + 1u, s->note[0]);
        if (s->n > 1u) {
            str_cpy(v[1] + str_len(v[1]), "+", 2);
            fmt_int(v[1] + str_len(v[1]), (int32_t)s->n - 1);
        }
    }
    ow_len_name(v[2], s ? note_len(t, (uint32_t)ow.sel) : ow.def_len);
    dim[2] = !s;
    fmt_int(v[3], s ? (s->vel ? s->vel : 96) : ow.def_vel);
    dim[3] = !s;
}

static uint32_t ow_sig_body(void)
{
    const track_t *t = TSEL;
    uint32_t h = 2166136261u, i;
    const uint8_t *p = (const uint8_t *)t->step;
    for (i = 0; i < ow_len() * sizeof(step_t); i++)
        h = ow_hash(h, p[i]);
    h = ow_hash(h, ow.bar | (uint32_t)ow.lane << 8 | (uint32_t)ow.bank << 11 | (uint32_t)(ow.sel + 1) << 13 | (uint32_t)ow.sel_lane << 24);
    h = ow_hash(h, ow.srec | (uint32_t)ow.wr << 30 | (uint32_t)ow.cursor << 1 | (uint32_t)ow.seq_view << 9 | (uint32_t)song.sel << 10 |
                       (uint32_t)ow.def_pitch << 12 | (uint32_t)drum_track(t) << 20);
    h = ow_hash(h, (uint32_t)arr_song());                 /* (Dec 18: SONG / SEQ on the info line) */
    h = ow_hash(h, (uint32_t)ow.pick | (uint32_t)t->eng_req << 8);   /* (Dec 7: the pick on its own: OR-ed over the engine's
                                                            * bits, every other click of KNOB 1 drew nothing new) */
    h = ow_hash(h, song.playing ? t->seq_idx + 1u : 0u);
    h = ow_hash(h, (uint32_t)song.g[G_BPM] | (uint32_t)t->p[P_SLEN] << 12 | (uint32_t)t->p[P_E0] << 20);
    if (ow.seq_view)                                       /* (the song view lives: the beat light, the world) */
        h = ow_hash(h, fm1_ms / 90u);
    return h;
}

static void ow_seq_draw(void)
{
    ow_theme();                                            /* (the selected track's colour) */
    char v[4][14], info[32];
    const char *lb[4];
    uint8_t dim[4];
    uint32_t k, sb = ow_sig_body(), sk;
    int32_t y, h0 = 96;                                    /* (two strips: the canvas holds 124 rows) */
    int32_t ch = OW_BAR_Y - HW_Y0;
    ow_knob_values(v, lb, dim);
    sk = 2166136261u;
    for (k = 0; k < 4u; k++) {
        const char *c;
        for (c = v[k]; *c; c++)
            sk = ow_hash(sk, (uint8_t)*c);
        sk = ow_hash(sk, (uint32_t)(lb[k][0]) | (uint32_t)dim[k] << 8 | (ui.hot_t && ui.hot_col == k) << 9);
    }
    (void)ow_cpu();
    if (ui.force || sk != ow.sig_bar) {                    /* the knob bar: label over value, one column a knob */
        ow.sig_bar = sk;
        uint32_t l = ow_ly_now();
        cv_begin(240, 240 - OW_BAR_Y, LY_BG[l]);          /* (the prototype's knob bar) */
        for (k = 0; k < 4u; k++) {
            int32_t x = (int32_t)k * 60;
            uint16_t vc = dim[k] ? LY_DIM[l] : (ui.hot_t && ui.hot_col == k) ? OW_FULL : LY_LIGHT[l];
            ow_text_c(x, 60, 0, &AF_S, lb[k], LY_DIM[l]);
            ow_text_c(x, 60, 11, text_w(&AF_M, v[k]) > OW_KNOB_W ? &AF_S : &AF_M, v[k], vc);
        }
        cv_blit(0, OW_BAR_Y);
    }
    if (ow_defer())                                        /* (a knob turning: the bar first, the picture after) */
        return;
    ow_body_ms = fm1_ms;
    if (ui.force || sb != ow.sig_body) {
        ow.sig_body = sb;
        ow.sig_cpu = ow.cpu_show;
        ow_info(info, sizeof info, 0);
        for (y = 0; y < ch; y += h0) {
            int32_t hh = ch - y < h0 ? ch - y : h0;
            cv_begin(240, (uint32_t)hh, OW_BLACK);
            cv_oy = -y;
            if (ow.seq_view) {
                if (ow.spg == 1u)
                    ow_draw_sections(0, ch);
                else if (ow.spg == 2u)
                    ow_draw_arrange(0, ch);
                else
                    ow_draw_song(0, ch);
            } else {
                int mode = 1;                              /* (Dec 3) WRITE / PLAY first (Dec 20: drum tracks too) */
                int32_t xi, on = song.playing && (((song.rec & ~step_record_mask) >> song.sel) & 1u);   /* (Dec 28) on: REC */
                /* (Dec 18) what PLAY plays
                 * first: SONG (the arrangement's rows, lit) or SEQ (all the bars round); hold SEQ + PLAY switches it */
                xi = cv_text(4, 1, &AF_S, arr_song() ? "SONG" : "SEQ", arr_song() ? HW_WHITE : HW_DIMT) + 8;
                if (mode)
#ifdef STYLE_LOOK
                    xi = ow.wr || on ? xi + pg_chip(xi, 0, on ? "REC" : "WRITE", OW_REC, lk.recon) + 6 : cv_text(xi, 1, &AF_S, "PLAY", HW_DIMT) + 8;
#else
                    xi = cv_text(xi, 1, &AF_S, on ? "REC" : ow.wr ? "WRITE" : "PLAY", ow.wr || on ? T_REC : HW_DIMT) + 8;
#endif
                {                                          /* (Dec 16, round 2) the bar shown: its section, in its colour */
                    int32_t sc = arr_sec_of(ow.bar);
                    char sb2[16] = "";
                    if (sc >= 0) {
                        sb2[0] = ARR_LETTER[sc];
                        sb2[1] = ' ';
                        str_cpy(sb2 + 2, ARR_NAMES[arr.sec[sc].name % ARR_NNAMES], 14);
                    }
                    /* (Dec 28) a chord's names ran into it. Too little room: its letter alone, the chord without its
                     * octaves, no letter, no chord */
#define OW_TIGHT() (xi + text_w(&AF_S, info) + 6 > OW_SEC_XR - text_w(&AF_S, sb2))
                    if (sc >= 0 && OW_TIGHT())
                        sb2[1] = 0;
                    if (OW_TIGHT())
                        ow_info(info, sizeof info, 1);
                    if (OW_TIGHT())
                        sb2[0] = 0;
                    if (OW_TIGHT())
                        ow_info(info, sizeof info, 2);
#undef OW_TIGHT
                    cv_text(xi, 1, &AF_S, info, ux.accent);
#ifdef STYLE_LOOK
                    cv_text_r(OW_SEC_XR, 1, &AF_S, sb2, OW_FULL, OW_BLACK);
#else
                    if (sb2[0])
                        cv_text_r(OW_SEC_XR, 1, &AF_S, sb2, LY_COL[OW_SEC_LY[sc]], OW_BLACK);
#endif
                }
                ow_cpu_text(1, OW_BLACK);
                if (drum_track(TSEL))
                    ow_draw_grid(OW_INFO_H, ch - OW_INFO_H);
                else
                    ow_draw_roll(OW_INFO_H, ch - OW_INFO_H);
            }
            cv_oy = 0;
            cv_blit(0, (uint32_t)(HW_Y0 + y));
        }
    } else if (ow.sig_cpu != ow.cpu_show && !ow.seq_view) {   /* only the CPU figure changed: its strip */
        ow.sig_cpu = ow.cpu_show;
        cv_begin(70, OW_INFO_H, OW_BLACK);
        cv_oy = 0;
        {   /* (right-aligned at 236 of the screen: 66 of the strip) */
            char b[12];
            ow_cpu_fmt(b);
            cv_text_r(66, 1, &AF_S, b, ow.cpu_show % 1000u >= 85u || ow.cpu_show >= 1000u ? OW_REC : OW_MID, OW_BLACK);
        }
        cv_blit(170, HW_Y0);
    }
}

/* ------------------------------------------- hold HOME: mute and solo --- */
/* (Dec 7) PERFORM: HOME held shows the four tracks. The lower keys are the
 * tracks': 1..4 mute / unmute tracks 1..4, 5..8 solo (each its own, any number); 9..16 free (a SONG MODE later). The
 * upper keys are the effects, all on the mix while held, by family: LP (a low-pass at ~520 Hz), HP (a high-pass at ~1.8
 * kHz: PERFORM's FILTER macro, perform.c) and SWEEP (a high-pass rising); REPEAT 1/8 1/16 1/32 and HALF (half time); ECHO
 * (the delay thrown), WASH (the reverb thrown), FREEZE (the reverb held); STOP (tape stop). KNOB 1..4: the selected
 * sound's four (its engine's knob[]). Muted through PERFORM's track mutes (perform.c ow_quiet, a click-free fade on the
 * mix; nothing saved). */
#define OW_LP 0xF0u
#define OW_HP 0xF1u
#define OW_HALF 0xF2u
/* (Dec 7) the upper keys 1..11 by family: FILTER (LP HP SWEEP), RHYTHM (the repeats 1/8 1/16 1/32,
 * HALF), SPACE (ECHO WASH FREEZE), the END (STOP); the lower keys are the tracks' (1-4 mute, 5-8 solo; 9-16 free) */
#define OW_NTHR 11u
static const uint8_t OW_THR[OW_NTHR] = {OW_LP, OW_HP, PF_HPF, PF_R8, PF_R16, PF_R32, OW_HALF, PF_ETHR, PF_RTHR, PF_FRZ, PF_TAPE};
static const char *const OW_THR_NAME[OW_NTHR] = {"LP", "HP", "SWEEP", "PREV", "AGAIN", "NEXT", "LOOP", "REPEAT", "FILL",
                                                 STYLE_EFFECT_TITLE, "TO END"};   /* (Dec 16, song mode: the filters stay, the
                                                          * playback effects make way for the song's controls) */
static void ow_fill_tap(void);
static void ow_fill_on(uint32_t k, uint32_t two);
static uint32_t ow_drum_trk(void);
static void settings_later(void);
/* (Dec 16) hold HOME's song keys (upper keys 4..11), on their press */
static void ow_song_key(uint32_t p)
{
    switch (p) {
    case 3: ar_jump_row((int32_t)ar.row - 1); break;      /* PREV */
    case 4: ar_again(); break;                            /* AGAIN: this section from its start */
    case 5: ar_jump_row((int32_t)ar.row + 1); break;      /* NEXT */
    case 6: ar_loop_toggle(); break;                      /* LOOP: this section round, until pressed again */
    case 7: ar_repeat(); break;                           /* REPEAT: this section once more (Dec 16: beside LOOP) */
    case 8: ow_fill_on(ow_drum_trk(), 0); break;          /* FILL: the drums' fill, now (as SEL; round 2: the first drum
                                                           * track, whichever is selected) */
    case 9: break;                                        /* CIRCUIT (Dec 26; was CLICK: REC held has it): ow_cx_poll */
    case 10: ar_jump_row((int32_t)arr.nrow - 1); break;   /* TO END: the last row */
    default: break;
    }
}
/* (Dec 16) where the song is: now (section, its pass) and next (its section, bars to it); 0 when no song plays */
static int ow_song_status(char *now, char *nxt)
{
    const arr_row_t *r;
    const arr_sec_t *q;
    uint32_t left, rr;
#if BOARD_SMK37                                            /* (parts are played on the pads, with an arrangement or without) */
    uint32_t sn = ar_sec_now(), sq = ar_sec_next();
#define OW_SNAME(x) ARR_NAMES[arr_sec(x)->name % ARR_NNAMES]
    if (sq < ARR_NSEC || (song.playing && sn < ARR_NSEC && (ar_holds() || !ar.on))) {
        str_cpy(now, song.playing && sn < ARR_NSEC ? OW_SNAME(sn) : song.playing ? "SONG" : OW_SNAME(sq), 12);
        str_cpy(nxt, sq >= ARR_NSEC ? (ar_holds() ? "STAYS" : "") : song.playing ? "NEXT: " : "PLAY: FROM HERE", 16);
        if (sq < ARR_NSEC && song.playing)
            str_cpy(nxt + 6, OW_SNAME(sq), 12);
        return 1;
    }
#endif
    if (!song.playing || !ar.on)
        return 0;
    q = arr_sec(ar_cur_sec());
    str_cpy(now, ARR_NAMES[q->name % ARR_NNAMES], 12);
    if (!arr_song() || ar.loop) {
        str_cpy(nxt, "LOOP", 12);
        return 1;
    }
    r = &arr.row[ar.row % ARR_NROW];
    if (r->rep > 1u) {
        uint32_t l = str_len(now);
        now[l] = ' ';
        fmt_int(now + l + 1u, ar.rep + 1u);
        str_cpy(now + str_len(now), "/", 2);
        fmt_int(now + str_len(now), r->rep);
    }
    left = (uint32_t)q->len - ar.sbar + (uint32_t)q->len * ((r->rep ? r->rep : 1u) - 1u - ar.rep) + (uint32_t)q->len * ar.extra;
    rr = ar.row + 1u < arr.nrow ? ar.row + 1u : 0u;
    if (ar.row + 1u >= arr.nrow && arr.end != ARR_TOP)
        str_cpy(nxt, "END", 12);
    else
        str_cpy(nxt, ARR_NAMES[arr_sec(arr.row[rr].sec)->name % ARR_NNAMES], 12);
    str_cpy(nxt + str_len(nxt), " IN ", 5);
    fmt_int(nxt + str_len(nxt), (int32_t)left);
    return 1;
}
static void ow_thr(uint32_t e, int down)
{
    if (e == OW_LP || e == OW_HP) {                        /* the filter keys held: LP, HP (~1.8 kHz, Nov 30), both: a
                                                           * narrow band (perform.c perf_band); none: open */
        uint32_t k, lp = 0, hp = 0;
        for (k = 0; k < 27u; k++)
            if ((ow.thr >> k) & 1u) {
                lp |= ow.thr_e[k] == OW_LP;
                hp |= ow.thr_e[k] == OW_HP;
            }
        perf_band = (uint8_t)(lp && hp);
        perf_k[0] = (int8_t)(perf_band ? 0 : lp ? -70 : hp ? 84 : 0);
    } else if (e == OW_HALF) {                             /* half time while held (fx.c beat_samples) */
        ow_half = (uint8_t)(down != 0);
    } else {
        perf_press(e, down);
    }
}

/* (Dec 26) hold HOME's CIRCUIT key: tapped, every track's circuit off, and on again; held (0.2 s), the
 * selected track's circuit on all four tracks until it is let go (SELECT and ALGORITHM pick another meanwhile) */
#define OW_CX_HOLD 200u
static uint32_t ow_cx_t0;                                  /* its press (ms | 1), 0: up */
static uint8_t ow_cx_k;                                    /* .. its key */
static int ow_cx_any(void)
{
    uint32_t k, m = 0;
    for (k = 0; k < NTRK; k++)
        m |= (uint32_t)trk[k].p[P_SLCR];
    return m != 0u;
}
static void ow_cx_poll(void)
{
    if (!ow_cx_t0)
        return;
    if ((OW_HELD >> ow_cx_k) & 1u) {
        if (bend_all || fm1_ms - (ow_cx_t0 & ~1u) >= OW_CX_HOLD) {
            uint8_t a = TSEL->p[P_SLCR] ? (uint8_t)(1u + song.sel) : 0u;
            if (a != bend_all)
                ui.force = 1;
            if (!a && !bend_all && !ui.msg_t)
                ui_message(STYLE_EFFECT_PICK);
            bend_all = a;
        }
        return;
    }
    if (!bend_all && fm1_ms - (ow_cx_t0 & ~1u) < 2u * OW_CX_HOLD) {   /* a tap */
        if (!ow_cx_any())
            ui_message(STYLE_EFFECT_PICK);
        else {
            bend_off ^= 1u;
            ui_message(bend_off ? STYLE_EFFECT_PLURAL " OFF" : STYLE_EFFECT_PLURAL " ON");
        }
    }
    bend_all = 0;
    ow_cx_t0 = 0;
    ui.force = 1;
}

static uint32_t ow_filter_keys(void)                       /* the held keys holding LP or HP */
{
    uint32_t k, m = 0;
    for (k = 0; k < 27u; k++)
        if (((ow.thr >> k) & 1u) && (ow.thr_e[k] == OW_LP || ow.thr_e[k] == OW_HP))
            m |= 1u << k;
    return m;
}

static void ow_quiet_apply(void)
{
    ow_qbase = (uint8_t)(ow.mute | (ow.solo ? ~ow.solo & 15u : 0u));
    ow_quiet = (uint8_t)(ow_qbase | (ar.on ? ar.mute : 0u));   /* (Dec 16: and the playing row's, ow_arr.c) */
}
static int ow_mute_on(void) { return ow.mute_view && !UI_MENU && !ui.confirm && !name_on() && !UI_LAYER; }

/* PERFORM's knobs (Dec 10): the mix's four, as HOME's were: what they store (CIRCUIT: its MIX in P_SLRATE) */
static const uint8_t OW_MIXP[4] = {P_LEVEL, P_PAN, P_SLRATE, P_SPRD};
static void ow_pg_knob(uint32_t k, int32_t s);
static uint32_t ow_pg_kval(uint32_t k, const char **lb, char *v);

/* the mute view's keys and knobs (HOME held, or the view latched open) */
static void ow_mute_input(uint32_t lkeys)
{
    uint32_t k;
    int32_t s;
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k);
        if (!((lkeys >> k) & 1u))
            continue;
        if (key_black(k)) {                                /* an upper key: its effect while held (perform.c) */
            if (p >= OW_NTHR)
                continue;
            if (p >= 3u) {                                 /* (Dec 16) the song's keys */
                ow_song_key(p);
                if (p == 9u) {
                    ow_cx_t0 = fm1_ms | 1u;
                    ow_cx_k = (uint8_t)k;
                }
                ow.home_combo = 1;
                ui.force = 1;
                continue;
            }
            ow.thr_e[k] = OW_THR[p];
            ow.thr |= 1u << k;
            ow_thr(ow.thr_e[k], 1);
        } else if (p >= 8u) {                              /* (Dec 16) lower keys 9..16: the sections A..H */
            ar_jump_sec(p - 8u);
            ow.home_combo = 1;
            ui.force = 1;
            continue;
        } else if (p < 4u)
            ow.mute ^= (uint8_t)(1u << p);
        else
            ow.solo ^= (uint8_t)(1u << (p - 4u));   /* (Dec 7) each its own: any number soloed */
        ow.home_combo = 1;
        ui.force = 1;
    }
    for (k = 0; k < 4u; k++)
        if ((s = panel_enc(EN_K1 + k)) != 0) {             /* (Dec 10) the mix's four: VOLUME PAN CIRCUIT WIDTH, as
                                                            * on HOME too (Dec 17) */
            uint8_t pg = op.pg;
            op.pg = OP_HOME;
            ow_pg_knob(k, s);
            op.pg = pg;
            ow.home_combo = 1;
            ui.hot_col = (uint8_t)k;
            ui.hot_t = 40;
        }
    ow_quiet_apply();
}

/* HOME (every pass; ui_input.c): tapped = our HOME page; held 0.25 s = the mute view, which stays open when HOME is let
 * go (any button closes it, and that button then does what it does); held 1.5 s with nothing pressed or turned = the
 * MENU (BT_HOLD). In the MENU, a dialog or NAME: Felucca's (a tap or a hold closes the MENU) */
static uint32_t ow_home_btn(uint32_t lkeys, uint32_t pressed)
{
    uint32_t down = (ui_btn >> panel.btn[B_HOME]) & 1u, k, dur;
    ow_cx_poll();
    for (k = 0; k < 27u; k++)                              /* an effect's key let go: it ends */
        if (((ow.thr >> k) & 1u) && !((OW_HELD >> k) & 1u)) {
            ow.thr &= ~(1u << k);
            if ((ow.thr_e[k] == OW_LP || ow.thr_e[k] == OW_HP) && ow_filter_keys()) {
                uint32_t q;                                /* (another filter key still held: its filter) */
                for (q = 0; q < 27u && !((ow_filter_keys() >> q) & 1u); q++)
                    ;
                ow_thr(ow.thr_e[q % 27u], 1);
            } else {
                ow_thr(ow.thr_e[k], 0);
            }
        }
    if (UI_MENU || ui.confirm || name_on()) {
        ow.mute_view = 0;
        if (down) {
            if (!ow.home_t0)
                ow.home_t0 = OW_T0();
            return BT_NONE;
        }
        if (!ow.home_t0)
            return BT_NONE;
        dur = fm1_ms - (ow.home_t0 & ~7u);
        k = ow.home_t0 & 2u;
        ow.home_t0 = 0;
        return k ? BT_NONE : dur >= 700u ? BT_HOLD : BT_TAP;
    }
#if BOARD_SMK37                                            /* (SCALE: more of its pads; OCTAVE: the keys', they play) */
#define OW_MUTE_KEEP (1u << panel.btn[B_PLAY] | 1u << panel.btn[B_SCL] | 1u << panel.btn[B_OCTDN] | 1u << panel.btn[B_OCTUP])
#else
#define OW_MUTE_KEEP (1u << panel.btn[B_PLAY])
#endif
    if (ow.mute_view && !ow.home_t0 && (pressed & ~OW_MUTE_KEEP)) {   /* latched: a button closes it (PLAY:
                                                            * the transport, the view stays: Dec 7) */
        ow.mute_view = 0;
        ui.force = 1;
    }
    if (!down && !ow.home_t0 && (pressed >> panel.btn[B_HOME]) & 1u)
        ow.home_t0 = OW_T0();                          /* (a tap over within one long frame: still a tap) */
    if (down) {
        if (!ow.home_t0) {
            ow.home_t0 = OW_T0();
            ow.home_combo = 0;
        }
        dur = fm1_ms - (ow.home_t0 & ~7u);
        if (ow.home_t0 & 2u)                               /* (the MENU opened from this hold) */
            return BT_NONE;
        if (!ow.mute_view && dur >= ow_hold_ms()) {
            ow.home_t0 |= 4u;                              /* (this press opened the view: a hold) */
            ow.mute_view = 1;
            ui.force = 1;
        }
        ow_mute_input(lkeys);
        return BT_NONE;                                    /* (no MENU: its settings are GLO's) */
    }
    if (ow.mute_view)
        ow_mute_input(lkeys);
    if (!ow.home_t0)
        return BT_NONE;
    k = ow.home_t0 & 6u;
    ow.home_t0 = 0;
    if (k || ow.home_combo)                                /* (the view stays open: latched) */
        return BT_NONE;
    ow_pg_open(OP_HOME);                                   /* tapped: our HOME page */
    return BT_NONE;
}

/* a hold view latched open (HOME's, SEQ's song view): the keys are its (seq.c: none sounds) */
static int ow_keys_locked(void)
{
#if BOARD_SMK37
    return 0;
#endif
    return ow.mute_view && !UI_MENU && !ui.confirm && !name_on();
}
/* (Dec 26) the song view's keys play the track;
 * only ARRANGE's own six are the page's (seq.c keyboard_block): lower 1-4 the row's mutes, upper 1 and 2 insert, delete */
static uint32_t ow_keys_own(void)
{
    static uint32_t m;
    if (BOARD_SMK37 || !(ow.seq_view && ow.spg == 2u && ow_seq_on()))
        return 0;
    if (!m) {
        uint32_t k;
        for (k = 0; k < 27u; k++)
            if (key_black(k) ? key_place(k) < 2u : key_place(k) < NTRK)
                m |= 1u << k;
    }
    return m;
}

static uint32_t ow_mute_leds(void)
{
    uint32_t p, m = 0;
    for (p = 0; p < 4u; p++) {
        if ((ow.mute >> p) & 1u)
            m |= 1u << ow_key(0, p);
        if (((ow.solo >> p) & 1u))
            m |= 1u << ow_key(0, p + 4u);
    }
    return m;
}

static void ow_mute_draw(void);
#include "ow_diag.c"                                        /* (Dec 9) the CPU diagnostic: GLO > INFO, KNOB 1 */
/* the CPU readout (development): the audio load (MENU > SYSTEM > INFO's), averaged over each half second (Dec 10: it
 * showed the half second's peak, which caught each note's start and read ~10 points high); with
 * it, each track's voices running (the most in the half second: held and releasing, GLO > INFO) */
static struct { uint32_t sum, n; uint8_t vc[NTRK], vc_pk[NTRK]; } ow_cm __attribute__((section(".pool")));
#if defined(STYLE_CUT_LOG)
/* (ow_cuts.c) the page a cut happened on: 0 .. OP_N - 1 ours, then SEQ, the views held open; HOME by its picture */
static const char *cl_page_name(uint32_t p)
{
    static const char *const PG[OP_N + 2u] = {"-", "HOME", "ENV", "FX", "EDIT", "LFO", "ARP", "CHORD", "AMP", "FILTER", "SEQ", "A VIEW"};
    return p >= 32u ? N_WORLD[(p - 32u) % 32u] : PG[p < OP_N + 2u ? p : 0u];
}
#endif
static uint32_t ow_cpu(void)
{
#if defined(STYLE_CUT_LOG)
    cl.page = (uint8_t)(ow_mute_on() || ow_fx_on() || ow_save_on() || ow_glo_on() || ow_rec_on() ? OP_N + 1u : ow_seq_on() ? OP_N
                        : op.pg == OP_HOME ? 32u + (OW_HOMEOFF() ? OW_WOFF : ow_world()) : op.pg);
#endif
    uint32_t c = song.cpu_q8 * 100u / 256u;
#ifdef CPU_AVG                                              /* (audio.c: the device build; the host tests have none) */
    if (shed_count != ow.cut_n) {                           /* the overload guard cut a voice (audio.c): CUT for 3 s */
        ow.cut_n = shed_count;
        ow.cut_t = fm1_ms | 1u;
    }
    if (felucca_dbg.late != ow.late_n) {                    /* the audio missed its deadline (audio.c): LATE for 3 s */
        ow.late_n = felucca_dbg.late;
        ow.late_t = fm1_ms | 1u;
    }
#endif
    if (ow.late_t && fm1_ms - ow.late_t >= 3000u)
        ow.late_t = 0;
    if (ow.cut_t && fm1_ms - ow.cut_t >= 3000u)
        ow.cut_t = 0;
    ow_cm.sum += c;
    ow_cm.n++;
    {
        uint32_t k, i, a;
        for (k = 0; k < NTRK; k++) {
            for (a = 0, i = 0; i < NVOICE; i++)
                a += trk[k].v[i].active;
            if (a > ow_cm.vc_pk[k])
                ow_cm.vc_pk[k] = (uint8_t)a;
        }
    }
    if (fm1_ms - ow.cpu_t >= 500u) {
        ow.cpu_show = (ow_cm.sum + ow_cm.n / 2u) / (ow_cm.n ? ow_cm.n : 1u) + (ow.late_t ? 2000u : ow.cut_t ? 1000u : 0u);
        ow_cm.sum = ow_cm.n = 0;
        memcpy(ow_cm.vc, ow_cm.vc_pk, sizeof ow_cm.vc);
        memset(ow_cm.vc_pk, 0, sizeof ow_cm.vc_pk);
        ow.cpu_t = fm1_ms;
    }
    return ow.cpu_show;
}
/* "CPU 72%"; "CUT 72%" in red for 3 s after the overload guard cut a voice */
static void ow_cpu_fmt(char *b)
{
    str_cpy(b, ow.cpu_show >= 2000u ? "LATE " : ow.cpu_show >= 1000u ? "CUT " : "CPU ", 12);
    fmt_int(b + str_len(b), (int32_t)(ow.cpu_show % 1000u));
    str_cpy(b + str_len(b), "%", 2);
}
static void ow_cpu_text(int32_t y, uint16_t bg)
{
    char b[12];
    ow_cpu_fmt(b);
    cv_text_r(236, y, &AF_S, b, ow.cpu_show % 1000u >= 85u || ow.cpu_show >= 1000u ? OW_REC : OW_MID, bg);
}

/* ------------------------------------------------------- the track pages --- */
/* HOME ENV FX EDIT LFO ARP (and CHORD: ARP tapped again), each the selected track's four settings on KNOB 1..4 (the
 * knob bar shows each value once; the content draws what the values do). ENV and EDIT follow the track's engine: ENV
 * its four main settings (engine_t knob: ANALOG CUTOFF RESO ATTACK RELEASE, SYNTH the same, DRUM its kit's), EDIT its
 * EDIT 1 / EDIT 2 (EDIT tapped again). HOME, ENV, FX, LFO, EDIT, ARP open them (HOME and FX tapped; FX and EDIT held are
 * Felucca's layers for now); SEQ, SEL, GLO, SAVE go to their pages. The keys play as on any page */
static int ow_pg_on(void) { return op.pg && !ow.glo && !UI_MENU && !ui.confirm && !name_on(); }

static void ow_pg_open(uint32_t pg)
{
    ow.on = 0;                           /* (our SEQ page goes) */
    ow.srec = 0;
    ow.seq_view = 0;
    op.pg = (uint8_t)pg;
    ui.home = 1;
    ui.force = 1;
}

/* ------------------------------------------- EDIT, one layout (Dec 20) --- */
/* (Dec 20) the
 * five synth engines alike: ENV is the AMP envelope (ATTACK DECAY SUSTAIN RELEASE, the host's, every engine's); EDIT,
 * tapped again, OSC -> FILTER -> FILTER ENV -> VOICE (JUNO: its one envelope, the AMP ENV's, shapes the filter too: its
 * FILTER ENV page is that envelope's POLARITY and the KEY TRACK; FMINI: RESO and ENV AMT are its EMPHASIS and CONTOUR). The
 * pages' slots: OP_EDIT (OSC, FILTER as EDIT 2), OP_FENV, OP_AMP (VOICE). Knobs nobody could reach before are here:
 * the filter envelope's RELEASE, PROPHET's KEY TRACK and SYNC, SUPERSAW's OSC 2 WAVE and SEMI, JUNO's KEY TRACK,
 * POLARITY, VCA and RANGE (their values: ow_xdesc). MONO, FM6, the drums, SYNTH keep their own pages. */
enum { UE_P6, UE_JP, UE_OB, UE_FM, UE_JU, UE_N };
typedef struct { uint8_t id; const char *lb; } ow_uk_t;
#define UK_NONE {0xFFu, "-"}
#define UK_FENV {P_FM1_ATK, "ATTACK"}, {P_FM1_DEC, "DECAY"}, {P_FM1_SUS, "SUSTAIN"}, {P_FM1_REL, "RELEASE"}
#ifdef STYLE_LOOK
#define OW_KTRK "KEY TRK"                                 /* (it ran to the screen's edge) */
#else
#define OW_KTRK "KEY TRACK"
#endif
static const ow_uk_t OW_UNI[UE_N][4][4] = {
    [UE_P6] = {{{P_E0 + P6_A_WAV, "OSC A"}, {P_E0 + P6_B_WAV, "OSC B"}, {P_E0 + P6_B_FRQ, "B TUNE"}, {P_E0 + P6_MIX, "A/B MIX"}},
               {{P_E0 + P6_CUT, "CUTOFF"}, {P_E0 + P6_RES, "RESO"}, {P_E0 + P6_FENV, "ENV AMT"}, {P6_KBD, OW_KTRK}},
               {UK_FENV},
               {{P_GLIDE, "GLIDE"}, {P_VOICE, "MODE"}, {P_E0 + P6_A_FRQ, "A TUNE"}, {P6_SYNC, "SYNC"}}},
    [UE_JP] = {{{P_E0 + JP_WAVE, "WAVE"}, {P_E0 + JP_DET, "SPREAD"}, {P_E0 + JP_MIX, "SIDE SAWS"}, {P_E0 + JP_BAL, "1/2 MIX"}},
               {{P_E0 + JP_CUT, "CUTOFF"}, {P_E0 + JP_RES, "RESO"}, {P_E0 + JP_ENV, "ENV AMT"}, {P_E0 + JP_TYPE, "TYPE"}},
               {UK_FENV},
               {{P_GLIDE, "GLIDE"}, {P_VOICE, "MODE"}, {JP_O2, "WAVE 2"}, {JP_SEMI, "TUNE 2"}}},
#if FM1SK_OBV
    [UE_OB] = {{{P_E0 + OB_PROG, "PROGRAM"}, {P_E0 + OB_SEMI, "TUNE 2"}, {P_E0 + OB_DET, "FINE 2"}, UK_NONE},
               {{P_E0 + OB_CUT, "CUTOFF"}, {P_E0 + OB_RES, "RESO"}, {P_E0 + OB_ENV, "ENV AMT"}, {P_E0 + OB_TYPE, "TYPE"}},
               {UK_FENV},
               {{P_GLIDE, "GLIDE"}, {P_VOICE, "MODE"}, {P_E0 + OB_DRV, "DRIVE"}, UK_NONE}},
#endif
    [UE_FM] = {{{P_E7, "PROGRAM"}, {P_E6, "MOD"}, UK_NONE, UK_NONE},
               {{P_E0, "CUTOFF"}, {P_E1, "RESO"}, {P_E2, "ENV AMT"}, UK_NONE},
               {{P_E3, "ATTACK"}, {P_E4, "DECAY"}, {P_E5, "SUSTAIN"}, UK_NONE},
               {{P_GLIDE, "GLIDE"}, {P_VOICE, "MODE"}, UK_NONE, UK_NONE}},
    [UE_JU] = {{{P_E0 + JU_WAVE, "WAVE"}, {P_E0 + JU_PWM, "PWM"}, {P_E0 + JU_SUB, "SUB"}, {P_E0 + JU_NOISE, "NOISE"}},
               {{P_E0 + JU_CUT, "CUTOFF"}, {P_E0 + JU_RES, "RESO"}, {P_E0 + JU_ENV, "ENV AMT"}, {P_E0 + JU_HPF, "HPF"}},
               {{JU_POL, "POLARITY"}, UK_NONE, UK_NONE, {JU_KBD, OW_KTRK}},   /* (its one envelope: AMP ENV's) */
               {{P_GLIDE, "GLIDE"}, {P_VOICE, "MODE"}, {JU_RANGE, "RANGE"}, {JU_GATE, "VCA"}}},
};
static const char *const OW_UNI_TITLE[4] = {"OSC", "FILTER", "FILTER ENV", "VOICE"};
/* the track's engine among the five (UE_*), -1 another */
static int ow_uni(const track_t *t)
{
    const engine_t *e = ENGINES[t->eng_req % NENGINES];
    return e == &ENG_P600 ? UE_P6 : e == &ENG_JP ? UE_JP : e == &ENG_FMINI ? UE_FM : e == &ENG_JUNO ? UE_JU :
#if FM1SK_OBV
           e == &ENG_OBV ? UE_OB :
#endif
           -1;
}
/* the page's name: (Dec 20) the five engines' EDIT pages OSC FILTER FILTER ENV VOICE, their ENV the AMP ENV */
static const char *ow_pg_title(const track_t *t);
/* ENV is the AMP ENV (the host's ATTACK DECAY SUSTAIN RELEASE): the five, and MONO (its swell is the host's ADSR) */
static int ow_amp_env(const track_t *t) { return ow_uni(t) >= 0 || t->eng_req % NENGINES == ENGI_MONO; }
/* the page shown among OSC FILTER FILTER-ENV VOICE (0..3), -1 none of them */
static int ow_uni_page(void)
{
    return op.pg == OP_EDIT ? (op.edit2 ? 1 : 0) : op.pg == OP_FENV ? 2 : op.pg == OP_AMP ? 3 : -1;
}
static const char *ow_pg_title(const track_t *t)
{
    if (ow_uni(t) >= 0 && ow_uni_page() >= 0)
        return OW_UNI_TITLE[ow_uni_page()];
    if (ow_amp_env(t) && op.pg == OP_ENV)
        return "AMP ENV";
    return op.pg == OP_EDIT ? ENGINES[t->eng_req % NENGINES]->page_title[op.edit2 & 1u] : OP_TITLE[op.pg % OP_N];
}
/* the values of the knobs nobody could reach before: their names and ranges (params.c track_desc asks; the filter
 * envelope's A D S R keep DIGITAL's ATK DEC SUS REL, which fit) */
const param_desc_t *ow_xdesc(const track_t *t, uint32_t id)
{
    static const char *const N_JP_O2[] = {"SQR", "SAW", "TRI", "NOISE"};
    static const char *const N_JU_POL[] = {"+", "-"};
    static const char *const N_JU_VCA[] = {"ENV", "GATE"};
    static const char *const N_JU_RNG[] = {"8'", "16'", "4'"};
    static const param_desc_t P6X[2] = {PE("KEY", N_P6_KBD, 0), PE("SYNC", N_ONOFF, 0)};
    static const param_desc_t JPX[2] = {PE("O2", N_JP_O2, 0), PD("SEMI", F_SEMI, -24, 24, 0)};
    static const param_desc_t JUX[4] = {PD("KBD", F_PCT, 0, 127, 0), PE("POL", N_JU_POL, 0), PE("VCA", N_JU_VCA, 0),
                                        PE("RNG", N_JU_RNG, 0)};
    int u = ow_uni(t);
    if (u == UE_P6 && (id == P6_KBD || id == P6_SYNC))
        return &P6X[id == P6_SYNC];
    if (u == UE_JP && (id == JP_O2 || id == JP_SEMI))
        return &JPX[id == JP_SEMI];
    if (u == UE_JU && (id == JU_KBD || id == JU_POL || id == JU_GATE || id == JU_RANGE))
        return &JUX[id == JU_KBD ? 0 : id == JU_POL ? 1 : id == JU_GATE ? 2 : 3];
    return 0;
}

/* a page button tapped (ui_input.c page_tap): 1 = ours. Again on its own page: EDIT 1 <-> 2, ARP <-> CHORD */
/* (Dec 18, navigation: a button tapped again turns its pages; SELECT picks the track on every track page) EDIT's pages
 * for this track: EDIT 1, EDIT 2 (an engine with a second), then AMP and FILTER ENV (the engines with deep pages) */
static int ow_edit_deep(const track_t *t)
{
    const engine_t *en = ENGINES[t->eng_req % NENGINES];
    return (FM1SK_SY && (t->eng_req % NENGINES == 13u || t->eng_req % NENGINES == ENGI_GV)) || en == &ENG_P600 ||
           en == &ENG_JUNO || en == &ENG_JP || en == &ENG_FMINI;
}
static int ow_edit_has2(const track_t *t) { return !str_eq(ENGINES[t->eng_req % NENGINES]->page_title[1], "-"); }
static void ow_edit_next(void)
{
    const track_t *t = TSEL;
    int u = ow_uni(t);
    if (u >= 0) {                                          /* (Dec 20) OSC -> FILTER -> FILTER ENV -> VOICE, round */
        int pg = ow_uni_page();
        if (pg == 0) {
            op.edit2 = 1;
            ui.force = 1;
        } else if (pg == 1) {
            ow_pg_open(OP_FENV);
        } else if (pg == 2) {
            ow_pg_open(OP_AMP);
        } else {
            op.edit2 = 0;
            ow_pg_open(OP_EDIT);
        }
        return;
    }
    if (op.pg == OP_EDIT && !op.edit2 && ow_edit_has2(t)) {
        op.edit2 = 1;
        ui.force = 1;
    } else if (op.pg == OP_EDIT && ow_edit_deep(t)) {
        ow_pg_open(OP_AMP);
    } else if (op.pg == OP_AMP) {
        ow_pg_open(OP_FENV);
    } else {
        op.edit2 = 0;
        ow_pg_open(OP_EDIT);
    }
}
/* the page's place among its button's pages (EDIT's, ARP / CHORD): their count (1: a page alone), *cur this one */
static uint32_t ow_pg_pages(const track_t *t, uint32_t *cur)
{
    uint32_t n2 = ow_edit_has2(t) ? 1u : 0u;
    int u = ow_uni(t);
    *cur = 0;
    if (u >= 0 && ow_uni_page() >= 0) {                    /* (Dec 20) OSC FILTER FILTER-ENV VOICE (JUNO: three) */
        int pg = ow_uni_page();
        *cur = (uint32_t)pg;
        return 4u;
    }
    if (op.pg == OP_EDIT || op.pg == OP_AMP || op.pg == OP_FENV) {
        *cur = op.pg == OP_AMP ? 1u + n2 : op.pg == OP_FENV ? 2u + n2 : op.edit2 ? 1u : 0u;
        return 1u + n2 + (ow_edit_deep(t) ? 2u : 0u);
    }
    if ((op.pg == OP_FX && drum_track(t)) || op.pg == OP_DFX) {
        *cur = op.pg == OP_DFX;
        return 2u;
    }
    if (op.pg == OP_ARP || op.pg == OP_CHORD || op.pg == OP_LFO || op.pg == OP_LFO2 || op.pg == OP_NOTES) {
        *cur = op.pg == OP_CHORD || op.pg == OP_LFO2 ? 1u : op.pg == OP_NOTES ? 2u : 0u;
        return op.pg == OP_ARP || op.pg == OP_CHORD ? 2u : 3u;
    }
    return 1u;
}
static int ow_page_tap(uint32_t b)
{
    uint32_t pg = b == B_ENV ? OP_ENV : b == B_FX ? OP_FX : b == B_LFO ? OP_LFO : b == B_EDIT ? OP_EDIT :
                  b == B_ARP ? OP_ARP : OP_NONE;
    const engine_t *e = ENGINES[TSEL->eng_req % NENGINES];
    if (!pg)
        return 0;
    if (pg == OP_EDIT && ow_pg_on() && (op.pg == OP_EDIT || op.pg == OP_AMP || op.pg == OP_FENV)) {
        ow_edit_next();                                    /* (Dec 18: a button tapped again turns
                                                            * its pages: EDIT 1, EDIT 2, AMP, FILTER ENV, round) */
        return 1;
    }
    if (pg == OP_EDIT)
        op.edit2 = 0;
    (void)e;
    if (pg == OP_ARP && ow_pg_on() && (op.pg == OP_ARP || op.pg == OP_CHORD))
        pg = op.pg == OP_ARP ? OP_CHORD : OP_ARP;
    if (pg == OP_LFO && ow_pg_on())                        /* (Dec 27) LFO, LFO MOTION, NOTES, round */
        pg = op.pg == OP_LFO ? OP_LFO2 : op.pg == OP_LFO2 ? OP_NOTES : OP_LFO;
    ow_pg_open(pg);
    return 1;
}

/* ------------------------------------------- what the LFO and the notes can move (Dec 27) --- */
/* (Dec 27: more places for the LFO to go, and modulation from the
 * notes themselves) DEST and NOTES' TO share one list, in mod.c's destinations (MD_*): PITCH FILTER VOLUME PAN DRIVE
 * CHORUS DELAY REVERB, then the engine's own knobs by their names on its pages. Only what was measured to change that
 * engine's sound (tests/ow_test.c checks each one), so no knob does nothing. Kept in the matrix's four slots, which songs
 * and sounds hold already: slot 1 NOTES' route 1, slot 2 the LFO past its own three depths, slot 3 route 2 (PROPHET's
 * sounds: velocity to the filter), slot 4 the mod wheel (PROPHET's) */
static const struct { uint8_t e, d; const char *lb; } OW_MX[] = {   /* (lb 0: the knob's own label, MONO's change with TYPE) */
    {ENGI_P600, MD_E1 + P6_RES, "RESO"}, {ENGI_P600, MD_E1 + P6_MIX, "A/B MIX"}, {ENGI_P600, MD_E1 + P6_B_FRQ, "B TUNE"},
    {ENGI_JUNO, MD_E1 + JU_RES, "RESO"}, {ENGI_JUNO, MD_E1 + JU_PWM, "PWM"}, {ENGI_JUNO, MD_E1 + JU_SUB, "SUB"},
    {ENGI_JUNO, MD_E1 + JU_NOISE, "NOISE"},
    {ENGI_JP, MD_E1 + JP_RES, "RESO"}, {ENGI_JP, MD_E1 + JP_DET, "SPREAD"}, {ENGI_JP, MD_E1 + JP_BAL, "1/2 MIX"},
    {ENGI_FMINI, MD_E1 + 1, "RESO"}, {ENGI_FMINI, MD_E1 + 2, "ENV AMT"},
#if FM1SK_OBV
    {ENGI_OBV, MD_E1 + OB_RES, "RESO"}, {ENGI_OBV, MD_E1 + OB_SEMI, "TUNE 2"}, {ENGI_OBV, MD_E1 + OB_DET, "FINE 2"},
#endif
    {ENGI_MONO, MD_E1 + 1, 0}, {ENGI_MONO, MD_E1 + 2, 0}, {ENGI_MONO, MD_E1 + 3, 0}, {ENGI_MONO, MD_E1 + 6, "SUB"},
    {ENGI_MONO, MD_E1 + 7, "DIRT"},
    {ENGI_FM6, MD_E1 + 2, "MOD LVL"}, {ENGI_FM6, MD_E1 + 6, "DETUNE"},
    {ENGI_DRUM, MD_E1 + 1, "TUNE"}, {ENGI_DRUM, MD_E1 + 3, "DECAY"},   /* (its TONE and SNAP: nothing on our thirteen kits) */
    STYLE_LFO_TO                                           /* the style's own engines: core.h */
};
#define OW_NMX (sizeof OW_MX / sizeof OW_MX[0])
#define OW_MLIST (8u + 8u)
static const char *ow_long(const char *l)                  /* an engine's short label, whole (the knob bar has the room) */
{
    static const char *const SHORT[][2] = {{"CUT", "CUTOFF"}, {"RES", "RESO"}, {"ATK", "ATTACK"}, {"REL", "RELEASE"},
                                           {"DEC", "DECAY"}, {"SUS", "SUSTAIN"}, {"LVL", "LEVEL"}, {"DET", "DETUNE"}};
    uint32_t j;
    for (j = 0; j < sizeof SHORT / sizeof SHORT[0]; j++)
        if (str_eq(l, SHORT[j][0]))
            return SHORT[j][1];
    return l;
}
/* what track t's sound lets them move, in the knob's order -> o (OW_MLIST), how many. lfo: DEST's (a kit reads its DECAY
 * as a hit starts, where the LFO starts too: nothing to hear) */
static uint32_t ow_mlist(const track_t *t, uint8_t *o, int lfo)
{
    static const uint8_t ALL[6] = {MD_AMP, MD_PAN, MD_DIST, MD_CHO, MD_DLY, MD_REV};
    uint32_t e = t->eng_req % NENGINES, n = 0, i;
    if (!drum_track(t)) {
        o[n++] = MD_PITCH;
        if (e != ENGI_MONO && !((STYLE_NO_FILTER >> e) & 1u))   /* (MONO's filter is one of its own knobs) */
            o[n++] = MD_CUT;
    }
    for (i = 0; i < 6u; i++)
        o[n++] = ALL[i];
    for (i = 0; i < OW_NMX && n < OW_MLIST; i++)
        if (OW_MX[i].e == e && !(lfo && e == ENGI_DRUM && OW_MX[i].d == MD_E1 + 3)) {
            const param_desc_t *d = track_desc(t, P_E0 + OW_MX[i].d - MD_E1);
            if (!OW_MX[i].lb && (d->fmt == F_ENUM || str_eq(d->label, "-")))
                continue;                                  /* (a MONO type with no such knob, or a switch) */
            o[n++] = OW_MX[i].d;
        }
    return n;
}
static const char *ow_mname(const track_t *t, uint32_t d)
{
    static const char *const NM[MD_REV + 1] = {"-", "PITCH", "FILTER", "SHAPE", "VOLUME", "PAN", "DRIVE", "CHORUS", "DELAY", "REVERB"};
    uint32_t i, e = t->eng_req % NENGINES;
    if (d <= MD_REV)
        return NM[d];
    for (i = 0; i < OW_NMX; i++)
        if (OW_MX[i].e == e && OW_MX[i].d == d && OW_MX[i].lb)
            return OW_MX[i].lb;
    return ow_long(mod_dst_name(t, (int32_t)d));
}
static int ow_mhas(const track_t *t, uint32_t d)
{
    uint8_t o[OW_MLIST];
    uint32_t i, n = ow_mlist(t, o, 0);
    for (i = 0; i < n; i++)
        if (o[i] == d)
            return 1;
    return 0;
}
static uint32_t ow_mturn(const track_t *t, uint32_t d, int32_t s, int lfo)   /* the one s places on (one not in the list: its ends) */
{
    uint8_t o[OW_MLIST];
    int32_t i, n = (int32_t)ow_mlist(t, o, lfo);
    for (i = 0; i < n && o[i] != d; i++)
        ;
    if (i == n)
        i = s > 0 ? -1 : n;
    return o[clamp(i + s, 0, n - 1)];
}
/* a setting written: the new base while knob moves play back (a recording takes the amounts only, ow_pg_knob) */
static void ow_pset(track_t *t, uint32_t id, int32_t v)
{
    t->p[id] = (int16_t)clamp(v, TP[id].min, TP[id].max);
    if (!rec_on(t))
        (void)motion_capture(t, id, t->p[id]);
}
/* the LFO's destination (MD_*): slot 2's, else the first of its own depths that is up, else the last one picked */
static uint32_t ow_lfo_dest(const track_t *t)
{
    static const uint8_t D[3] = {MD_PITCH, MD_CUT, MD_AMP};
    uint8_t o[OW_MLIST];
    uint32_t i;
    if (t->p[P_M2SRC] == MS_LFO && t->p[P_M2DST])
        return (uint32_t)t->p[P_M2DST];
    for (i = 0; i < 3u; i++)
        if (t->p[OP_LD[i]])
            return D[i];
    i = op.ldest[trk_index(t)];
    if (i && ow_mhas(t, i))
        return i;
    (void)ow_mlist(t, o, 1);
    return o[0];
}
static uint32_t ow_lfo_did(uint32_t d) { return d == MD_PITCH ? P_LD_PIT : d == MD_CUT ? P_LD_FLT : d == MD_AMP ? P_LD_AMP : P_M2AMT; }
/* PROPHET's sounds give the LFO to the mod wheel (slot 4: wheel down, no LFO), so DEPTH moved a number and nothing was
 * heard (found Dec 27). How much of it plays with the wheel down, /64 */
static int32_t ow_lfo_open(const track_t *t)
{
    return t->p[P_M4SRC] == MS_MODW && t->p[P_M4DST] == MD_DEPTH && t->p[P_M4AMT] > 0 ? 64 - t->p[P_M4AMT] : 64;
}
static int32_t ow_lfo_depth(const track_t *t) { return t->p[ow_lfo_did(ow_lfo_dest(t))] * ow_lfo_open(t) / 64; }
/* .. DEST or DEPTH turned: the LFO is the knobs' from here on, the wheel lets go; it starts from what was heard */
static void ow_lfo_take(track_t *t)
{
    static const uint8_t ID[5] = {P_LD_PIT, P_LD_SHP, P_LD_FLT, P_LD_AMP, P_M2AMT};
    int32_t g = ow_lfo_open(t);
    uint32_t i;
    if (g == 64)
        return;
    op.ldest[trk_index(t)] = (uint8_t)ow_lfo_dest(t);
    for (i = 0; i < 5u; i++)
        if (i < 4u || t->p[P_M2SRC] == MS_LFO)
            ow_pset(t, ID[i], t->p[ID[i]] * g / 64);
    ow_pset(t, P_M4AMT, 0);
    if (!t->p[P_LSYNC] && !t->p[P_LRATE])                  /* (a sound that never used it: its speed at 0, too slow to hear) */
        ow_pset(t, P_LSYNC, 6);                            /* 1/8 */
}
static void ow_lfo_to(track_t *t, uint32_t d)              /* DEST: the depth moves to d */
{
    uint32_t a = ow_lfo_dest(t), ia = ow_lfo_did(a), ib = ow_lfo_did(d);
    int32_t v = t->p[ia];
    op.ldest[trk_index(t)] = (uint8_t)d;
    if (a == d)
        return;
    v = d == MD_AMP ? (v < 0 ? -v : v) * 2 : a == MD_AMP ? v / 2 : v;   /* (VOLUME 0..127, the others -64..63) */
    ow_pset(t, ia, 0);
    if (ib == P_M2AMT) {
        ow_pset(t, P_M2DST, (int32_t)d);
        ow_pset(t, P_M2SRC, MS_LFO);
    } else if (t->p[P_M2SRC] == MS_LFO) {
        ow_pset(t, P_M2SRC, MS_OFF);
        ow_pset(t, P_M2DST, MD_OFF);
    }
    ow_pset(t, ib, v);
}
/* NOTES: route r's slot (its SRC; DST and AMT after it) and what it holds; an unused one shows where it will start */
static uint32_t ow_nr(uint32_t r) { return r ? P_M3SRC : P_M1SRC; }
static uint32_t ow_nr_from(const track_t *t, uint32_t r) { return t->p[ow_nr(r)] ? (uint32_t)t->p[ow_nr(r)] : MS_VEL; }
static uint32_t ow_nr_to(const track_t *t, uint32_t r)
{
    uint32_t d = (uint32_t)t->p[ow_nr(r) + 1u];
    return d ? d : ow_mhas(t, MD_CUT) ? MD_CUT : MD_DIST;
}
static int32_t ow_nr_amt(const track_t *t, uint32_t r)     /* (switched off on the editor page: 0, whatever is left there) */
{
    return t->p[ow_nr(r)] && t->p[ow_nr(r) + 1u] ? t->p[ow_nr(r) + 2u] : 0;
}
static const uint8_t OW_NSRC[4] = {MS_VEL, MS_KEY, MS_RAND, MS_ENV};
static uint32_t ow_nr_nsrc(const track_t *t)    /* ENVELOPE: not FM6's (it has no one envelope) or a kit's (a hit plays out) */
{
    return t->eng_req % NENGINES == ENGI_FM6 || drum_track(t) ? 3u : 4u;
}

/* a drone (SYNTH 2's evolving sounds): EDIT's third knob is EVOLVE (gv_voice.c gv_evolve), 0..2 = 0..200 % */
static int ow_drone(const track_t *t)
{
#if !FM1SK_SY
    (void)t;
    return 0;
#endif
    uint32_t s = sy_snd(t->eng_req % NENGINES, t->p[P_E0]);
    return t->eng_req % NENGINES == ENGI_GV && s >= SY_NSOUND && GV_PATCH[(s - SY_NSOUND) % GV_N].drone;
}
static float ow_evolve(const track_t *t)
{
#if !FM1SK_SY
    (void)t;
    return 0.0f;
#endif
    uint32_t s = sy_snd(t->eng_req % NENGINES, t->p[P_E0]);
    float e = gv_h(GV_PATCH[(s - SY_NSOUND) % GV_N].evo) + (float)t->p[P_ED_FX] * (1.0f / 32.0f);
    return e < 0.0f ? 0.0f : e > 2.0f ? 2.0f : e;
}
/* (Dec 6) the community engines' ENV, AMP and FILTER ENV pages,
 * laid out as SYNTH's: ENV CUTOFF RESO ATTACK RELEASE; AMP DECAY SUSTAIN GLIDE; FILTER ENV AMOUNT and the filter
 * envelope (the Juno has one envelope for both: its page is AMOUNT, KEY, POLARITY, HPF). 0xFF: not this engine */
static uint32_t ow_new_env_id(const track_t *t, uint32_t pg, uint32_t k, const char **lb)
{
    uint32_t e = t->eng_req % NENGINES;
    static const char *const ENV_LB[4] = {"CUTOFF", "RESO", "ATTACK", "RELEASE"};
    static const char *const AMP_LB[4] = {"DECAY", "SUSTAIN", "GLIDE", "-"};
    static const char *const FENV_LB[4] = {"AMOUNT", "ATTACK", "DECAY", "SUSTAIN"};
    static const char *const JU_FENV_LB[4] = {"AMOUNT", "KEY", "POLARITY", "HPF"};
    uint32_t cut, res, amt;
    k &= 3u;
    if (e == ENGI_P600) {
        cut = P_E0 + P6_CUT; res = P_E0 + P6_RES; amt = P_E0 + P6_FENV;
    } else if (e == ENGI_JUNO) {
        cut = P_E0 + JU_CUT; res = P_E0 + JU_RES; amt = P_E0 + JU_ENV;
    } else if (e == ENGI_JP) {
        cut = P_E0 + JP_CUT; res = P_E0 + JP_RES; amt = P_E0 + JP_ENV;
    } else if (e == ENGI_FMINI) {                          /* (its contour: CNTR the amount, F.ATK F.DEC F.SUS) */
        cut = P_E0; res = P_E1; amt = P_E2;
        if (pg == OP_FENV) {
            static const uint8_t ID[3] = {P_E3, P_E4, P_E5};
            *lb = FENV_LB[k];
            return k ? ID[k - 1u] : amt;
        }
#if FM1SK_OBV
    } else if (e == ENGI_OBV) {                            /* (its filter envelope: P_FM1_ATK DEC SUS, as P600's) */
        cut = P_E0 + OB_CUT; res = P_E0 + OB_RES; amt = P_E0 + OB_ENV;
#endif
    } else {
        return 0xFFu;
    }
    if (pg == OP_ENV) {
        static const uint8_t ID[2] = {P_ATK, P_REL};
        *lb = ENV_LB[k];
        return k == 0u ? cut : k == 1u ? res : ID[k - 2u];
    }
    if (pg == OP_AMP) {
        static const uint8_t ID[4] = {P_DEC, P_SUS, P_GLIDE, 0xFF};
        *lb = AMP_LB[k];
        return ID[k];
    }
    if (pg == OP_FENV) {
        if (e == ENGI_JUNO) {
            static const uint8_t ID[3] = {JU_KBD, JU_POL, P_E0 + JU_HPF};
            *lb = JU_FENV_LB[k];
            return k ? ID[k - 1u] : amt;
        }
        {
            static const uint8_t ID[3] = {P_FM1_ATK, P_FM1_DEC, P_FM1_SUS};   /* (P600's and the JP's F-ENV) */
            *lb = FENV_LB[k];
            return k ? ID[k - 1u] : amt;
        }
    }
    return 0xFFu;
}

/* HOME's knobs and PERFORM's (HOME held) are both the mix's: VOLUME PAN CIRCUIT WIDTH (OP_ID / OP_LBL [OP_HOME]).
 * (Dec 10 HOME had the sound's own four, PERFORM the mix; Dec 17;
 * the sound's four are on ENV and EDIT) */
/* KNOB k's parameter on the page (0xFF none); *lb its label */
static uint32_t ow_pg_id(uint32_t k, const char **lb)
{
    const track_t *t = TSEL;
    const engine_t *e = ENGINES[t->eng_req % NENGINES];
    uint32_t id = 0xFFu;
    if (op.pg == OP_ENV && drum_track(t)) {                /* (Dec 8) one drum: the one last played or picked */
        static const char *const LB[4] = {"TUNE", "DECAY", "TONE", "LEVEL"};
        static const uint8_t ID[3] = {OP_DTUNE, OP_DDEC, OP_DTONE};
        *lb = LB[k & 3u];
        return (k & 3u) == 3u ? P_LN0 + ow_dk_sel[trk_index(t) % NTRK] % DV_NLANE : ID[k & 3u];
    }
    if (ow_amp_env(t) && op.pg == OP_ENV) {                /* (Dec 20) ENV: the AMP envelope (the five, MONO) */
        static const uint8_t ID[4] = {P_ATK, P_DEC, P_SUS, P_REL};
        static const char *const LB[4] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
        *lb = LB[k & 3u];
        return ID[k & 3u];
    }
    if (ow_uni(t) >= 0 && ow_uni_page() >= 0) {            /* .. EDIT's four pages */
        const ow_uk_t *uk = &OW_UNI[ow_uni(t)][ow_uni_page()][k & 3u];
        *lb = uk->lb;
        return uk->id;
    }
    if ((op.pg == OP_ENV || op.pg == OP_AMP || op.pg == OP_FENV) && ow_new_env_id(t, op.pg, k, lb) != 0xFFu)
        return ow_new_env_id(t, op.pg, k, lb);
    if ((op.pg == OP_ENV || op.pg == OP_AMP || op.pg == OP_FENV) && (t->eng_req % NENGINES == ENGI_P600 ||
        t->eng_req % NENGINES == ENGI_JUNO || t->eng_req % NENGINES == ENGI_JP || t->eng_req % NENGINES == ENGI_FMINI ||
        (FM1SK_OBV && t->eng_req % NENGINES == ENGI_OBV)))
        return 0xFFu;                                      /* (a "-" knob of theirs: nothing) */
    if (op.pg == OP_EDIT && FM1SK_SY && (t->eng_req % NENGINES == 13u || t->eng_req % NENGINES == ENGI_GV)) {             /* SYNTH's EDIT: VOICES DETUNE SUB DRIVE */
        static const uint8_t ID[4] = {P_E6, P_E7, P_ED_FX, P_E1};
        static const char *const LB[4] = {"VOICES", "DETUNE", "SUB", "DRIVE"};
        *lb = (k & 3u) == 2u && ow_drone(t) ? "EVOLVE" : LB[k & 3u];   /* (a drone: how much it wanders) */
        return ID[k & 3u];
    }
    if (op.pg == OP_ENV)
        id = e->knob[k & 3u];
    else if (op.pg == OP_EDIT)
        id = P_E0 + (op.edit2 ? 4u : 0u) + (k & 3u);
    else
        id = OP_ID[op.pg % OP_N][k & 3u];
    if (op.pg == OP_ENV || op.pg == OP_EDIT) {
        const param_desc_t *d = track_desc(t, id);
        *lb = ow_long(d->label);
        if (str_eq(d->label, "-"))
            id = 0xFFu;
    } else {
        *lb = OP_LBL[op.pg % OP_N][k & 3u];
        if (id == OP_INS || id == OP_DINS)
            *lb = ow_ins_family(t->p[P_ITYPE]);   /* (Dec 9: its kind, as CHORUS DELAY REVERB beside it) */
    }
    return id;
}

/* SYNTH's ENV and EDIT (Nov 30: "0 %" and "OWN" said nothing, a click did nothing): each shows what it does
 * for the sound it is on (CUTOFF in Hz, RESO in %, ATTACK and RELEASE as times, VOICES the count, DETUNE and DRIVE in % of
 * the sound's own, SUB its level), and a click moves it far enough to hear. Stored as before (0 = the sound's own) */
static int ow_sy_param(const track_t *t, uint32_t id)
{
    return FM1SK_SY && (t->eng_req % NENGINES == 13u || t->eng_req % NENGINES == ENGI_GV) &&
           (id == P_E1 || (id >= P_E2 && id <= P_E7) || id == P_ED_FX || id == DP_ADEC || id == DP_ASUS || id == DP_SLOPE ||
            id == DP_FAMT || id == DP_FATK || id == DP_FDEC || id == DP_FSUS);
}
static void ow_time(char *b, float sec)
{
    if (sec < .995f) {
        fmt_int(b, (int32_t)(sec * 1000.0f + .5f));
        str_cpy(b + str_len(b), "ms", 3);
    } else {
        fmt_fix(b, (int32_t)(sec * 10.0f + .5f), 1);
        str_cpy(b + str_len(b), "s", 2);
    }
}
static void ow_pct(char *b, float v)
{
    fmt_int(b, (int32_t)(v + .5f));
    str_cpy(b + str_len(b), "%", 2);
}
/* DETUNE and DRIVE as amounts of 0..100 (Nov 30: "% of the sound's own" read backwards): DETUNE 0 in tune ..
 * 100 = 50 cents across the stack (the bank's sounds 0..44); DRIVE 0 = the ladder driven x0.3 (clean) .. 100 = x4.8
 * (four octaves up: heavy), the bank's x0.6 .. x1.4 = 25 .. 55. Stored as offsets from the sound's own (0 = its own) */
#define OW_DRV0 .3f
/* the sound's own values (the analog voice's or the general voice's, gv_voice.c): ENV and EDIT show them, offset */
typedef struct { int gv; float cut, k, A, R, uni, det, sub, drive, D, S, fA, fD, fS, fenv, f24; } ow_own_t;
static void ow_own(const track_t *t, ow_own_t *o)
{
#if !FM1SK_SY
    (void)t;
    memset(o, 0, sizeof *o);
    o->gv = 1;
    o->cut = 1000.0f; o->A = o->D = o->R = o->fA = o->fD = .1f; o->drive = 1.0f;
    return;
#endif
    uint32_t s = sy_snd(t->eng_req % NENGINES, t->p[P_E0]);
    if (s < SY_NSOUND) {
        sy_patch_t pp, *p = &pp;
        sy_patch_get(s, p, 0);
        o->gv = 0;
        o->cut = p->cut;
        o->k = p->k;
        o->A = 1.0f / (p->atk * 44100.0f);
        o->R = 5.0f / ((1.0f - p->relk) * 44100.0f);
        o->uni = (float)p->uni;
        o->det = p->det;
        o->sub = p->sub;
        o->drive = p->drive;
        o->D = gv_h(SY_HP[s].h[SH_D]);                     /* (AMP, FILTER ENV: the stored times and levels) */
        o->S = gv_h(SY_HP[s].h[SH_SUS]);
        o->fA = gv_h(SY_HP[s].h[SH_FA]);
        o->fD = gv_h(SY_HP[s].h[SH_FD]);
        o->fS = gv_h(SY_HP[s].h[SH_FSUS]);
        o->fenv = gv_h(SY_HP[s].h[SH_FENV]);
        o->f24 = 1.0f;                                     /* (the ladder: always 24 dB) */
    } else {
        const gv_patch_t *g = &GV_PATCH[s - SY_NSOUND];
        o->gv = 1;
        o->cut = gv_h(g->cut);
        o->k = gv_h(g->res);                               /* (Q in dB) */
        o->A = gv_h(g->A);
        o->R = gv_h(g->R) * 1.25f;                         /* (tau R / 4: to about -43 dB in 1.25 R, as the analog's) */
        o->uni = (float)g->uni;
        o->det = gv_h(g->us);
        o->sub = gv_h(g->sub);
        o->drive = gv_h(g->dist);
        o->D = gv_h(g->D);
        o->S = gv_h(g->S);
        o->fA = gv_h(g->fA);
        o->fD = gv_h(g->fD);
        o->fS = gv_h(g->fS);
        o->fenv = gv_h(g->fenv);
        o->f24 = (float)g->f24;
    }
}
/* DETUNE: 0..100 = 0..50 cents across the stack; DRIVE: the analog voice's ladder x0.3 (0) .. x4.8 (100), the general
 * voice's distortion 0..1 (0..100). Stored as offsets from the sound's own (0 = its own) */
static int32_t ow_sy_amount(const track_t *t, uint32_t id)
{
    ow_own_t o;
    float u;
    ow_own(t, &o);
    if (id == P_E7)
        u = (o.det + (float)t->p[id] * .5f) * 2.0f;
    else if (o.gv)
        u = (o.drive + (float)t->p[id] * (1.0f / 64.0f)) * 100.0f;
    else
        u = sy_flog2(o.drive * sy_fexp2((float)t->p[id] * (3.0f / 64.0f)) / OW_DRV0) * 25.0f;
    return clamp((int32_t)(u + (u < 0.0f ? -.5f : .5f)), 0, 100);
}
static void ow_sy_amount_set(track_t *t, uint32_t id, int32_t u)
{
    ow_own_t o;
    float e;
    ow_own(t, &o);
    u = clamp(u, 0, 100);
    if (id == P_E7)
        e = ((float)u * .5f - o.det) * 2.0f;
    else if (o.gv)
        e = ((float)u * .01f - o.drive) * 64.0f;
    else
        e = sy_flog2(OW_DRV0 * sy_fexp2((float)u * (1.0f / 25.0f)) / o.drive) * (64.0f / 3.0f);
    t->p[id] = (int16_t)clamp((int32_t)(e + (e < 0.0f ? -.5f : .5f)), -64, 63);
}

static void ow_sy_format(const track_t *t, uint32_t id, char *b)
{
    ow_own_t o;
    float v = (float)t->p[id], x;
    ow_own(t, &o);
    if (id == DP_ADEC || id == DP_FATK || id == DP_FDEC) {   /* AMP / FILTER ENV: a time, from the sound's own */
        ow_time(b, (id == DP_ADEC ? o.D : id == DP_FATK ? o.fA : o.fD) * sy_fexp2(v * (1.0f / 16.0f)));
        return;
    }
    if (id == DP_ASUS || id == DP_FSUS) {                  /* .. a level */
        x = (id == DP_ASUS ? o.S : o.fS) + v * (1.0f / 64.0f);
        ow_pct(b, (x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x) * 100.0f);
        return;
    }
    if (id == DP_SLOPE) {                                  /* .. the filter's slope (the analog voice: always 24) */
        str_cpy(b, (!o.gv || (v ? v == 2.0f : o.f24 != 0.0f)) ? "24dB" : "12dB", 6);
        return;
    }
    if (id == DP_FAMT) {                                   /* .. the envelope's sweep, Hz */
        x = o.fenv * sy_fexp2(v * (1.0f / 16.0f));
        if (x < 999.5f) {
            fmt_int(b, (int32_t)(x + .5f));
            str_cpy(b + str_len(b), "Hz", 3);
        } else {
            fmt_fix(b, (int32_t)(x / 100.0f + .5f), 1);
            str_cpy(b + str_len(b), "kHz", 4);
        }
        return;
    }
    if (id == P_E2) {                                      /* CUTOFF */
        x = o.cut * sy_fexp2(v * (1.0f / 16.0f));
        if (x < 999.5f) {
            fmt_int(b, (int32_t)(x + .5f));
            str_cpy(b + str_len(b), "Hz", 3);
        } else {
            fmt_fix(b, (int32_t)(x / 100.0f + .5f), 1);
            str_cpy(b + str_len(b), "kHz", 4);
        }
    } else if (id == P_E3) {                               /* RESO: the ladder's feedback of its most; the biquad's Q */
        if (o.gv) {
            x = o.k + v * .25f;
            ow_pct(b, (x < 0.0f ? 0.0f : x > 24.0f ? 24.0f : x) * (100.0f / 24.0f));
        } else {
            x = o.k + v * (1.0f / 32.0f);
            ow_pct(b, (x < 0.0f ? 0.0f : x > 3.9f ? 3.9f : x) * (100.0f / 3.9f));
        }
    } else if (id == P_E4) {                               /* ATTACK */
        ow_time(b, o.A * sy_fexp2(v * (1.0f / 16.0f)));
    } else if (id == P_E5) {                               /* RELEASE (the time to about -43 dB) */
        ow_time(b, o.R * sy_fexp2(v * (1.0f / 16.0f)));
    } else if (id == P_E6) {                               /* VOICES */
        fmt_int(b, t->p[id] > 0 ? t->p[id] : (int32_t)o.uni);
    } else if (id == P_E7) {                               /* DETUNE: 0..100 = 0..50 cents across the stack */
        fmt_int(b, ow_sy_amount(t, id));
    } else if (id == P_ED_FX && ow_drone(t)) {             /* EVOLVE: 0..200 % of the drone's own wandering */
        fmt_int(b, (int32_t)(ow_evolve(t) * 100.0f + .5f));
        str_cpy(b + str_len(b), "%", 2);
    } else if (id == P_ED_FX) {                            /* SUB: its level, 0..100 */
        x = o.sub + v * (1.0f / 64.0f);
        fmt_int(b, (int32_t)((x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x) * 100.0f + .5f));
    } else {                                               /* DRIVE: 0 clean .. 100 heavy */
        fmt_int(b, ow_sy_amount(t, id));
    }
}

static void ow_pg_knob(uint32_t k, int32_t s)
{
    track_t *t = TSEL;
    const char *lb;
    uint32_t id = ow_pg_id(k, &lb);
    const param_desc_t *d;
    if (id == 0xFFu)
        return;
    if (id == OP_DEST) {
        ow_lfo_take(t);
        ow_lfo_to(t, ow_mturn(t, ow_lfo_dest(t), s, 1));
        return;
    }
    if (id == OP_DEPTH) {
        uint32_t dst;
        ow_lfo_take(t);
        dst = ow_lfo_dest(t);
        op.ldest[trk_index(t)] = (uint8_t)dst;             /* (through 0: still this one) */
        id = ow_lfo_did(dst);
        if (id == P_M2AMT)
            t->p[P_M2SRC] = MS_LFO;
    }
    if (id == OP_NRTE) {
        op.nrt = (uint8_t)(s > 0);
        return;
    }
    if (id >= OP_NFROM && id <= OP_NAMT) {                 /* (Dec 27) NOTES */
        uint32_t r = ow_nr(op.nrt), from = ow_nr_from(t, op.nrt), to = ow_nr_to(t, op.nrt), q, n = ow_nr_nsrc(t);
        if (id == OP_NFROM) {
            for (q = 0; q < n && OW_NSRC[q] != from; q++)
                ;
            from = OW_NSRC[q == n ? 0 : clamp((int32_t)q + s, 0, (int32_t)n - 1)];
        } else if (id == OP_NTO)
            to = ow_mturn(t, to, s, 0);
        if (!ow_nr_amt(t, op.nrt))
            t->p[r + 2u] = 0;
        ow_pset(t, r + 1u, (int32_t)to);
        ow_pset(t, r, (int32_t)from);
        if (id != OP_NAMT)
            return;
        id = r + 2u;
    }
    if (id == OP_DTUNE || id == OP_DDEC || id == OP_DTONE) {   /* (Dec 8) the picked drum's: TUNE a semitone a click,
                                                            * DECAY and TONE 2 a click (-64 .. +63 on the kit's) */
        int8_t *v = &ow_dk[trk_index(t) % NPART][ow_dk_sel[trk_index(t) % NTRK] % DV_NLANE][id == OP_DTUNE ? DK_TUNE : id == OP_DDEC ? DK_DECAY : DK_TONE];
        *v = (int8_t)(id == OP_DTUNE ? clamp(*v + s, -12, 12) : clamp(*v + 2 * s, -64, 63));
        return;
    }
    if (id >= OP_DCHO && id <= OP_DINS) {                  /* (Dec 26) DRUM FX: TRACK (as the track), then its own 0 .. 100 %:
                                                            * a turn stops at 0 % on the way down, one more: TRACK */
        uint8_t *f = &ow_dfx[trk_index(t) % NPART][ow_dk_sel[trk_index(t) % NTRK] % DV_NLANE][id - OP_DCHO];
        if (id == OP_DINS && (!t->p[P_ITYPE] || t->p[P_ITYPE] == IT_APAN)) {
            ui_message(t->p[P_ITYPE] ? "AUTO-PAN: THE WHOLE TRACK" : "LONG PRESS FX FOR EFFECTS");
            return;
        }
        *f = (uint8_t)(!*f ? s > 0 : *f == 1u && s < 0 ? 0 : clamp(*f + (id == OP_DINS ? s * 3 : accel(EN_K1 + k, s, 127)), 1, 128));
        return;
    }
    if (id == OP_INS) {                                    /* the 4th effect's amount (MIX); none chosen: nothing starts
                                                            * (Dec 9: OFF -> "SOFT 2%" meant nothing): a hint */
        if (!t->p[P_ITYPE]) {
            ui_message("LONG PRESS FX FOR EFFECTS");
            return;
        }
        t->p[P_IMIX] = (int16_t)clamp(t->p[P_IMIX] + s * 3, 0, 127);
        motion_capture(t, P_IMIX, t->p[P_IMIX]);
        return;
    }
    if (id == OP_CMIX) {
        t->p[P_SLRATE] = (int16_t)clamp(t->p[P_SLRATE] - s * 2, 0, 127);
        motion_capture(t, P_SLRATE, t->p[P_SLRATE]);
        return;
    }
    if (ow_sy_param(t, id) && id == P_E6) {               /* VOICES: the count, from the sound's own */
        ow_own_t o;
        ow_own(t, &o);
        t->p[id] = (int16_t)clamp((t->p[id] > 0 ? t->p[id] : (int32_t)o.uni) + s, 1, SY_U);
        motion_capture(t, id, t->p[id]);
        return;
    }
    if (ow_sy_param(t, id) && (id == P_E7 || id == P_E1)) {   /* DETUNE, DRIVE: 0..100, 2 a click */
        ow_sy_amount_set(t, id, ow_sy_amount(t, id) + 2 * s);
        motion_capture(t, id, t->p[id]);
        return;
    }
    if (ow_sy_param(t, id) && id == DP_SLOPE) {            /* SLOPE: its own, 12 dB, 24 dB (the analog voice: 24) */
        ow_own_t o;
        ow_own(t, &o);
        t->p[id] = (int16_t)(o.gv ? clamp(t->p[id] + (s > 0 ? 1 : -1), 0, 2) : 0);
        motion_capture(t, id, t->p[id]);
        return;
    }
    if (ow_sy_param(t, id))                                /* (a click: CUTOFF 1/8 octave, times x1.14, SUB 6 %) */
        s *= id == P_ED_FX || id == DP_ASUS || id == DP_FSUS ? 4 : id == P_E2 || id == P_E3 ? 2 : 3;
    if (id == P_LRATE && op.pg == OP_LFO2 && t->p[P_LSYNC]) {   /* (Dec 26) SPEED: off the tempo, at the speed it had */
        t->p[P_LSYNC] = 0;
        motion_capture(t, P_LSYNC, 0);
        return;
    }
    d = track_desc(t, id);
    t->p[id] = (int16_t)param_turn(d, t->p[id], accel(EN_K1 + k, s, d->fmt == F_ENUM ? 0 : d->max - d->min));
    if (id == P_LSYNC && !t->p[id])                        /* (RATE: the tempo's note values; FREE is page 2's SPEED) */
        t->p[id] = 1;
    motion_capture(t, id, t->p[id]);
    ml_knob(t, id);
}

static void ow_pg_input(uint32_t pressed, uint32_t lay)
{
    uint32_t k, keep = 1u << panel.btn[B_PLAY] | 1u << panel.btn[B_REC] | 1u << panel.btn[B_OCTDN] |
                       1u << panel.btn[B_OCTUP] | 1u << panel.btn[B_HOME] | 1u << panel.btn[B_ENV] |
                       1u << panel.btn[B_FX] | 1u << panel.btn[B_LFO] | 1u << panel.btn[B_EDIT] | 1u << panel.btn[B_ARP] |
                       1u << panel.btn[B_SCL] | 1u << panel.btn[B_SAVE];
    int32_t s;
    if (pressed & ~keep) {                                 /* SEQ, SEL, GLO, SAVE: their pages */
        op.pg = 0;
        ui.force = 1;
        return;
    }
    if (op.pg == OP_DFX && !drum_track(TSEL))              /* (another track, a synth: its FX) */
        op.pg = OP_FX;
    if (lay)
        return;
    if (!BOARD_SMK37) {   /* (Dec 8) a drum track: the key played picks the drum ENV edits (the SMK-37: smk_drum_pick) */
        static uint32_t was;
        uint32_t now_k = fm1_in.notes, nw = now_k & ~was, q;
        was = now_k;
        if (nw && drum_track(TSEL))
            for (q = 0; q < 27u; q++)
                if ((nw >> q) & 1u) {
                    uint32_t n = kb_map(TSEL, q);
                    if (n <= 127u)
                        ow_dk_key[song.sel % NTRK] = (uint8_t)q, ow_dk_sel[song.sel % NTRK] = (uint8_t)(drum_lane((uint8_t)n) % DV_NLANE);
                    break;
                }
    }
    for (k = 0; k < 4u; k++)
        if ((s = panel_enc(EN_K1 + k)) != 0) {
            ow_pg_knob(k, s);
            ui.hot_col = (uint8_t)k;
            ui.hot_t = 40;
        }
}



/* ------------------------------------------------- HOME: the world --- */
/* (Design Language: DESERT, the one world for now) the world ordered by pitch, each track drawn by its layer (its
 * sound's category): UNDER (DRIVE DIRTY MELODIC SUB: amber) the bass edge, GROUND (KITS, CHORD: bone) burn rings per
 * hit / pillars, ATMO (PAD CHOIR DREAM: phosphor) curtains, DRONE an eclipse, SKY (ARP: stars per note, LEAD ANTHEM HARD
 * LEAD: a comet) and STORM (HARSH: violet) lightning. A muted track at 20 %. Our pages take the selected track's colour */
/* a track's category (ow_cat_of's: 0 KITS, 1..14, 15 PROPHET, 16 USER / another engine) */
static uint32_t ow_trk_cat(const track_t *t)
{
#if !FELUCCA_SLICE
    uint32_t i;
    if (t->eng_req % NENGINES == ENGI_DRUM)
        return 0;
    i = user_of(t);                                        /* (Dec 22) a user sound: the bank it was made from (its preset
                                                            * number is 0: it took the engine's first sound's colour) */
    if (i < UP_SLOTS)
        return up_obank(i);
    for (i = 0; i < OW_NLIST; i++)
        if (OW_LIST[i][1] == t->eng_req % NENGINES && OW_LIST[i][2] == t->preset)
            return 1u + OW_LIST[i][0];
#else
    (void)t;
#endif
    if (t->eng_req % NENGINES == ENGI_SAMPLE && user_of(t) >= UP_SLOTS)
        return 5u + OW_NCAT;                               /* (Dec 9) SAMPLES */
#if FM1SK_P600
    if (t->eng_req % NENGINES == ENGI_P600 && user_of(t) >= UP_SLOTS)
        return 1u + OW_NCAT;                               /* PROPHET (the trial) */
#endif
#if FM1SK_JUNO
    if (t->eng_req % NENGINES == ENGI_JUNO && user_of(t) >= UP_SLOTS)
        return 2u + OW_NCAT;                               /* JUNO (the trial) */
#endif
#if FM1SK_JP
    if (t->eng_req % NENGINES == ENGI_JP && user_of(t) >= UP_SLOTS)
        return 3u + OW_NCAT;                               /* SUPERSAW (the trial) */
#endif
    return 4u + OW_NCAT;
}
/* the layer of a category: 1..4 DRIVE DIRTY MELODIC SUB, 5 6 7 LEAD ANTHEM HARD LEAD, 8 PAD, 9 CHORD, 10 ARP, 11 CHOIR,
 * 12 DREAM, 13 HARSH, 14 DRONE */
/* a style with banks of its own (its library.py) names, for each, the one of Hyperlands' 14 whose colour and
 * place in the worlds it takes: STYLE_BANK_AS, and the family PRESETS shows before its name: STYLE_BANK_FAMILIES */
static uint32_t ow_bank_as(uint32_t c)
{
#ifdef STYLE_BANK_AS
    static const uint8_t AS[OW_NCAT] = {STYLE_BANK_AS};
    return c && c <= OW_NCAT ? AS[c - 1u] : c ? 15u : 0u;
#else
    return c;
#endif
}
static uint32_t ow_layer(uint32_t c)
{
    c = ow_bank_as(c);
    /* (Dec 16, later) by family (tools/library.py's banks, ow_bank_label's FAM): KITS DRUMS; DRIVE DIRTY MELODIC SUB
     * BASS; LEAD ANTHEM HARD LEAD LEAD; PAD CHOIR PAD; STABS PLUCKS DREAM KEYS; HARSH DRONE TEXTURE; the engines' own
     * banks PAD's */
    return c == 0 ? LY_GROUND : c <= 4 ? LY_UNDER : c <= 7 ? LY_SKY : c == 9 || c == 10 || c == 12 ? LY_KEYS
         : c == 13 || c == 14 ? LY_STORM : LY_ATMO;
}
static void ow_theme(void)                                 /* our pages: the selected track's colour */
{
    uint32_t l = ow_layer(ow_trk_cat(TSEL));
    if (ux.mono) {                                         /* (Felucca's MONO palette greys text: our screens set
                                                            * their own colours) */
        ux.mono = 0;
        ux.gen++;
    }
    ux.theme = LY_COL[l];
    ux.accent = LY_LIGHT[l];
    ux.tint = ux_mix(ux.bg, LY_COL[l], 16);
}
static void ow_disk(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t y;
    for (y = -r; y <= r; y++) {
        int32_t w = 0;
        while ((w + 1) * (w + 1) + y * y <= r * r)
            w++;
        cv_rect(cx - w, cy + y, 2 * w + 1, 1, c);
    }
}
/* ------------------------------------------------- HOME: the prototype's world --- */
/* The prototype's drawHome (DESERT), its top bar and its track strip, element by element, on ow_gfx
 * (h1's renderer, MIT). The world is drawn into an 8-bit frame in cv_px's memory (a pixel: its layer << 5 | its level
 * 0..31), screen rows 18 .. 188; hw_present turns it into the screen's colours: each layer's ramp (its colour, its
 * light, white) over the sky's and the plain's gradients (a colour a row), a bloom (a quarter-size copy, blurred,
 * added), grain and the vignette. The prototype's coordinates are kept: Y0 18, Y1 188, H the horizon. What it listens
 * to: each voice's start (hw_poll: the prototype's WEV) and each track's output (fx.c ow_sc: its scopeOf) */
#ifndef OW_LOOP_POLL
#define OW_LOOP_POLL() ((void)0)                          /* (the host tests: no main loop) */
#endif
#define HW_Y1 188
#define HW_ROWS (HW_Y1 - HW_Y0)
typedef char hw_rows_fit[HW_ROWS == FB_H ? 1 : -1];
enum { HL_N, HL_UNDER, HL_GROUND, HL_ATMO, HL_SKY, HL_STORM, HL_KEYS, HL_OCC };   /* the frame's layers: LY_x + 1 */
#define HL_DAWN HL_KEYS                                  /* (the retired worlds' dawn: KEYS's place now) */
#define HLY(l) ((int)(l) + 1)
#define AC(a) ((a) * 0.774f)                               /* a layer's colour at alpha a (level 24 of 31) */
#define AL(a) ((a) * 0.903f)                               /* .. its light (level 28) */
enum { HK_DRUM, HK_DRONE, HK_PAD, HK_STAR, HK_LEAD, HK_UNDER, HK_GROUND, HK_STORM };
#define HW_NEV 48u
#define HW_NST 120
/* the rest of cv_px past the frame: the palette, the vignette, the rows' colours, the bloom, two chunks to send */
#define HW_TAIL ((uint8_t *)(void *)cv_px + FB_W * FB_H)
#define HW_PAL(i) (HW_TAIL + (uint32_t)(i) * 3u)
#define HW_VIG (HW_TAIL + 768u)
#define HW_BG (HW_TAIL + 1128u)
#define HW_BL (HW_TAIL + 1640u)
#define HW_BW 60
#define HW_BH 43
#define HW_CR 9u
#define HW_CH ((uint16_t *)(void *)(HW_TAIL + 9380u))
typedef char hw_tail_fits[FB_W * FB_H + 9380u + 2u * HW_CR * 480u <= sizeof cv_px && HW_BW * HW_BH * 3 <= 9380 - 1640 ? 1 : -1];
typedef struct {
    uint32_t w;
    uint8_t k, m, g, lane;
} hw_ev_t;
static struct {
    float H, arc, e, flash, lvs[NTRK];
    uint32_t lt, frame, snap;
    hw_ev_t ev[HW_NEV];
    uint32_t evn;
    int8_t evr[HW_NEV];                                    /* .. the note's RANDOM and VELOCITY as mod.c has them (NOTES) */
    uint8_t evv[HW_NEV];
    uint32_t age[NTRK][NVOICE], act[NTRK];
    int8_t st[5][HW_NST];                                  /* the bass's last shapes: the strata */
    uint8_t stn, st_k;
    uint32_t sig_top, sig_strip;
} hw __attribute__((section(".pool")));                  /* (the same SRAM; RAM's 4 KB headroom kept, Dec 27) */
static uint8_t hw_mask = 15;                              /* the tracks drawn (all) */
typedef struct {
    uint8_t cat, ly, kind, nth, arp;
    float a, x0, lv;
} hw_t;
static const uint8_t HW_LANE[8] = {0, 1, 7, 2, 3, 5, 6, 4};   /* Felucca's drum lanes -> the prototype's (K S CH OH CY
                                                                * LT HT CB) */
static void hw_poll(void)                                  /* the voices started since the last look */
{
    uint32_t k, i, now = fm1_ms;
    for (k = 0; k < NTRK; k++) {
        const track_t *t = &trk[k];
        for (i = 0; i < NVOICE; i++)
            if (t->v[i].active && t->v[i].age != hw.age[k][i]) {
                uint32_t j = hw.evn++ % HW_NEV;
                hw.age[k][i] = t->v[i].age;
                hw.ev[j].w = now;
                hw.ev[j].k = (uint8_t)k;
                hw.ev[j].m = t->v[i].note;
                hw.ev[j].g = t->v[i].vel;
                hw.evr[j] = (int8_t)(t->v[i].mrnd >> 8);
                hw.evv[j] = t->v[i].mvel;
                hw.ev[j].lane = HW_LANE[drum_lane(t->v[i].note) & 7u];
                hw.act[k] = now | 1u;
            }
    }
}
/* the events of track k in the last ms (oldest first) */
#define HW_EACH(e, k_, ms_)                                                                                         \
    for (uint32_t q_ = hw.evn > HW_NEV ? hw.evn - HW_NEV : 0u; q_ < hw.evn; q_++)                                     \
        if (((e) = &hw.ev[q_ % HW_NEV])->k == (k_) && now - (e)->w < (uint32_t)(ms_))
static float hw_rnd(float x)                                /* the prototype's rnd1: 0..1 from x */
{
    uint32_t h = (uint32_t)(int32_t)(x * 1000.0f) * 2654435761u;
    h ^= h >> 16;
    h *= 2246822519u;
    h ^= h >> 13;
    return (float)(h >> 8) * (1.0f / 16777216.0f);
}
static float hw_sin(uint32_t now, float T, float ph)        /* sin(now / T + ph), now in ms */
{
    uint32_t p = (uint32_t)(6.2831853f * T);
    return sin_turns((float)(now % p) / (6.2831853f * T) + ph * 0.15915494f);
}
static float hw_rms(uint32_t k)                            /* the track's level since the last frame (0..1) */
{
    float r = ow_sc.c[k] ? sqrtfx((float)ow_sc.e[k] / (float)ow_sc.c[k]) * (128.0f / 32768.0f) : 0.0f;
    ow_sc.e[k] = 0;
    ow_sc.c[k] = 0;
    return r;
}
/* the prototype's wavePts: n points of the track's waveform from a rising zero crossing, span captured points, -1..1 */
static void hw_wave(uint32_t k, float *out, int n, int span)
{
    int8_t b[OW_SCN];
    int i, st = 0, pk = 1;
    uint32_t at = ow_sc.at[k];
    for (i = 0; i < (int)OW_SCN; i++)
        b[i] = ow_sc.w[k][(at + (uint32_t)i) % OW_SCN];
    for (i = 1; i < (int)OW_SCN - span; i++)
        if (b[i - 1] < 0 && b[i] >= 0) {
            st = i;
            break;
        }
    for (i = 0; i < span; i++)
        pk = b[st + i] > pk ? b[st + i] : -b[st + i] > pk ? -b[st + i] : pk;
    for (i = 0; i < n; i++) {
        int j = st + i * span / n, j2 = j + 1 < (int)OW_SCN ? j + 1 : j;
        out[i] = (float)(b[j] + b[j2]) * 0.5f / (float)pk;
    }
}
static float hw_hem(uint32_t now, float x, float H, float sc)   /* the curtains' lower edge */
{
    return H - 20.0f * sc - hw_sin(now, 2600.0f, x / 38.0f) * 7.0f + hw_sin(now, 1700.0f, -x / 17.0f) * 3.0f;
}
static int hw_live(uint32_t k)                             /* a voice of the track sounds */
{
    uint32_t i;
    for (i = 0; i < NVOICE; i++)
        if (trk[k].v[i].active)
            return 1;
    return 0;
}
static void hw_occ(void) { g_layer(HL_OCC); g_mode(G_PAINT); }   /* what follows hides what is behind it */

/* ---------------------------------------------------------------- ETHER --- */
/* (Dec 3) the simplest world: the four tracks' sound, one above the other, each in its colour on its own
 * line, as an oscilloscope holds it (from a rising zero crossing: a held note stands still and its shape changes with
 * the sound); the height follows the level; silent, a 3 px bar in its colour (Dec 7);
 * muted, a faint line. No sky, nothing else */
/* (Dec 16) behind each live
 * trace, its last few frames, each set back and up a little and fainter: a short sheet in depth, the rows kept apart */
#define ET_DEPTH 4u
static int8_t et_hist[NTRK][ET_DEPTH][96] __attribute__((section(".pool")));
static uint8_t et_head, et_depth_on = 1;   /* (et_depth_on: the clips' before / after, tests/zz_clips.c) */
static void hw_ether(const hw_t *T)
{
    const float X0 = 8.0f, W = 224.0f, top = HW_Y0 + 6.0f, rh = (HW_Y1 - HW_Y0 - 12.0f) / (float)NTRK;
    float pts[96], xy[2 * 96];
    uint32_t k, now = fm1_ms;
    static uint8_t sel_was = 0xFF;
    static uint32_t sel_t;
    int i;
    if (song.sel != sel_was) {                             /* (Dec 8) SELECT: a pulse runs along the track chosen */
        if (sel_was != 0xFF)
            sel_t = now | 1u;
        sel_was = song.sel;
    }
    g_mode(G_MAX);
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float cy = top + rh * ((float)k + 0.5f), half = rh * 0.42f, a = r->a, amp;
        if (r->kind == 0xFF)
            continue;
        if (k == song.sel && sel_t && now - sel_t < 700u) {   /* the pulse: a bright head with a tail, left to right */
            float u = (float)(now - sel_t) / 700.0f, x = X0 + W * u;
            g_layer(HLY(r->ly));
            g_beam(x - 40.0f > X0 ? x - 40.0f : X0, cy, x, cy, 1.0f, 3.0f, 0.0f, AL(1.0f - u * 0.5f), 0.8f);
            g_glow(x, cy, 9.0f, AL(0.9f * (1.0f - u * 0.5f)));
            g_layer(HL_N);
            g_disc(x, cy, 1.6f, 1.0f - u * 0.5f);
        }
        g_layer(HLY(r->ly));
        if ((ow_quiet >> k) & 1u) {                        /* (Dec 7, Notes 4) muted: a faint line */
            g_rect(X0, cy, W, 1.0f, AC(0.12f * a));
            continue;
        }
        if (r->lv < 0.0015f) {                             /* silent: a bar in its sound's colour (what is loaded) */
            g_rect(X0, cy - 1.0f, W, 3.0f, AC(0.95f));
            continue;
        }
        amp = half * (r->lv * 6.0f + 0.2f > 1.0f ? 1.0f : r->lv * 6.0f + 0.2f);
        hw_wave(k, pts, 96, r->kind == HK_DRUM ? 200 : 120);
        if (et_depth_on) {                                 /* (Dec 16) the depth: this frame kept, the older ones drawn behind */
            uint32_t j, h = (et_head + 1u) % ET_DEPTH;
            for (i = 0; i < 96; i++)
                et_hist[k][h][i] = (int8_t)clamp((int32_t)(pts[i] * amp * 3.0f), -127, 127);
            for (j = ET_DEPTH - 1u; j >= 1u; j--) {
                const int8_t *o = et_hist[k][(h + ET_DEPTH - j) % ET_DEPTH];
                float dx = 5.5f * (float)j, dy = -4.5f * (float)j;
                for (i = 0; i < 96; i++) {
                    xy[2 * i] = X0 + (float)i * W / 95.0f + dx;
                    xy[2 * i + 1] = cy + dy - (float)o[i] / 3.0f;
                }
                g_poly(xy, 96, 0, 0.7f, AC(a * 0.5f * (1.0f - (float)j / (float)ET_DEPTH)));
            }
        }
        for (i = 0; i < 96; i++) {
            xy[2 * i] = X0 + (float)i * W / 95.0f;
            xy[2 * i + 1] = cy - pts[i] * amp;
        }
        g_poly(xy, 96, 0, 3.2f, AC(0.18f * a));            /* a soft halo, then the trace */
        g_poly(xy, 96, 0, 1.3f, AC(0.95f * a));
    }
    et_head = (uint8_t)((et_head + 1u) % ET_DEPTH);
}

/* ---------------------------------------------------------------- FROST --- */
/* The prototype's drawFrost: an ice world. A pale sun climbing over the song (a drone gives it a halo that breathes),
 * twelve ice spires on the horizon (plucks and arps light them, a spire a note), leads a pillar of light gliding to
 * the note, pads diamond dust, HARSH a blizzard in the high sky, chords streaks of light into the ice, drums cracks in
 * it (kick a ring, snare a star, hats frost glitter), the bass a fissure glowing under the ice */
static void hw_frost(uint32_t now, const hw_t *T, float beat, float barMs, float e)
{
    const float Y0 = HW_Y0, Y1 = HW_Y1, H = Y0 + 102.0f, dep = Y1 - H;
    static float pil[NTRK];
    float lit[12], hot[12];
    uint32_t k, q;
    const hw_ev_t *ev;
    for (q = 0; q < 12u; q++)
        lit[q] = hot[q] = 0.0f;
    /* far stars */
    g_layer(HLY(LY_SKY));
    g_mode(G_MAX);
    for (k = 0; k < 90u; k++) {
        float x = hw_rnd((float)k * 2.3f + 1.0f) * 260.0f - 10.0f, v = hw_rnd((float)k * 5.1f + 3.0f),
              b = 0.25f + 0.75f * hw_rnd((float)k * 7.7f + 5.0f), sz = b > 0.85f ? 1.1f : 0.7f,
              px = x + hw.arc * 30.0f * (0.3f + b * 0.2f), py = Y0 + v * (H - 30.0f - Y0);
        px = px - 260.0f * (float)ifloor(px / 260.0f) - 10.0f;
        g_rect(px, py, sz, sz, AC(0.5f * (1.0f - 0.5f * e) * b * (0.75f + 0.25f * hw_sin(now, 700.0f, (float)k))));
    }
    /* HARSH: a blizzard in the high sky, gusting with its level; each hit flings a shard */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 6.0f), gust = lv, a = r->a, o = (float)r->nth * 53.0f;
        if (r->kind != HK_STORM)
            continue;
        HW_EACH(ev, k, 700) {
            float g = 1.0f - (float)(now - ev->w) / 200.0f * 0.69f;
            gust = g > gust ? g : gust;
        }
        g_layer(HLY(LY_STORM));
        for (q = 0; q < 34u; q++) {
            float sp = 0.05f + 0.05f * hw_rnd((float)q + o), x = (float)(now % 600000u) * sp * (1.0f + gust) + (float)q * 37.0f + o,
                  y = Y0 + 3.0f + hw_rnd((float)q * 7.0f + o) * 48.0f, len = 4.0f + gust * 16.0f * hw_rnd((float)q + 9.0f);
            x = x - 300.0f * (float)ifloor(x / 300.0f) - 30.0f;
            g_line(x, y, x + len, y + len * 0.28f, 0.6f, (q % 5u ? AC(1.0f) : AL(1.0f)) * a * (0.12f + 0.55f * gust) * (0.4f + 0.6f * hw_rnd((float)q + 3.0f)));
        }
        HW_EACH(ev, k, 700) {
            float age = (float)(now - ev->w) / 700.0f, sd = (float)(ev->w % 997u), x0, y0, s, tri[6];
            x0 = 30.0f + hw_rnd(sd) * 180.0f + age * 60.0f;
            y0 = Y0 + 10.0f + hw_rnd(sd + 1.0f) * 30.0f + age * age * 20.0f;
            s = 2.0f + hw_rnd(sd + 2.0f) * 2.5f;
            tri[0] = x0; tri[1] = y0 - s; tri[2] = x0 + s * 0.8f; tri[3] = y0 + s * 0.5f; tri[4] = x0 - s * 0.6f; tri[5] = y0 + s * 0.4f;
            g_layer(age < 0.1f ? HL_N : HLY(LY_STORM));
            g_poly(tri, 3, 1, 0.7f, (age < 0.1f ? 1.0f : AL(1.0f)) * a * (1.0f - age));
        }
    }
    {   /* the pale sun: always there, climbing over the song */
        float cx = 164.0f, cy = Y0 + 42.0f - 16.0f * e;
        g_layer(HLY(LY_ATMO));
        g_glow(cx, cy, 9.0f, AL(0.18f));
        g_layer(HL_N);
        g_disc(cx, cy, 2.0f, 0.85f);
    }
    /* drones: the sun's halo ring, breathing with the drone (a second: a mock sun to the left) */
    for (k = 0; k < NTRK; k++) {
        static const float DX[4] = {164, 64, 116, 200};
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f), a = r->a, n = (float)r->nth, cx, cy, R;
        if (r->kind != HK_DRONE)
            continue;
        cx = DX[r->nth & 3u] + r->x0;
        cy = Y0 + 42.0f - (r->nth ? 4.0f : 0.0f) - 16.0f * e;
        R = (24.0f + lv * 8.0f) * (n > 0.0f ? 0.7f : 1.0f);
        g_layer(HLY(LY_ATMO));
        g_glow(cx, cy, R * 0.6f, AC(a * (0.12f + 0.2f * lv)));
        g_ring(cx, cy, R, 1.0f + lv * 1.4f, AC(a * (0.18f + 0.6f * lv)));
        g_ring(cx, cy, R + 3.0f, 0.5f, AL(a * (0.1f + 0.3f * lv)));
        g_layer(HL_N);
        g_disc(cx, cy, r->nth ? 1.6f : 2.6f, a);
    }
    /* pads: diamond dust drifting above the horizon, as high and as bright as the pad's level */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f), a = r->a, n = (float)r->nth, base = H - 4.0f - n * 26.0f, band = 10.0f + lv * 34.0f, c4[8];
        if (r->kind != HK_PAD)
            continue;
        c4[0] = -10.0f; c4[1] = base - band; c4[2] = 250.0f; c4[3] = base - band; c4[4] = 250.0f; c4[5] = base; c4[6] = -10.0f; c4[7] = base;
        (void)c4;                                          /* (no glow band under it: on this screen it reads as a slab) */
        for (q = 0; q < 140u; q++) {
            float dx = hw_rnd((float)q + 200.0f) * 240.0f, dy = hw_rnd((float)q + 400.0f), ds = 0.6f + hw_rnd((float)q + 600.0f) * 0.6f,
                  dv = 0.4f + hw_rnd((float)q + 800.0f), tw = 0.5f + 0.5f * hw_sin(now, 240.0f, (float)q * 1.7f),
                  x = dx + (float)(now % 1000000u) * 0.006f * dv * (n > 0.0f ? -1.0f : 1.0f) + n * 13.0f,
                  y = base - dy * band + hw_sin(now, 900.0f, (float)q) * 1.5f, al;
            x = x - 244.0f * (float)ifloor(x / 244.0f) - 2.0f;
            al = sat(1.6f * a * sat(0.12f + 1.1f * lv) * (0.3f + 0.7f * tw) * (1.0f - dy * 0.5f));
            g_layer(tw > 0.9f && lv > 0.2f ? HL_N : HLY(LY_ATMO));
            g_rect(x, y, ds * 1.8f, ds * 1.8f, tw > 0.9f && lv > 0.2f ? al : AL(al));
        }
    }
    /* leads: a pillar of light on the horizon, gliding to the note (low left, high right), as tall as its level */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 6.0f), a = r->a, tx, x, hit, env, top, wd, fl = 1.0f;
        uint32_t last = 0, m = 0, has = 0;
        int j;
        if (r->kind != HK_LEAD)
            continue;
        HW_EACH(ev, k, 4000) {
            last = ev->w;
            m = ev->m;
            has = 1;
        }
        if (!has && r->lv < 0.003f) {
            pil[k] = -1.0f;
            continue;
        }
        tx = 22.0f + sat(((float)(has ? m : 60u) - 48.0f) / 36.0f) * 196.0f + r->x0;
        pil[k] = pil[k] < 0.0f ? tx : pil[k] + (tx - pil[k]) * 0.18f;
        x = pil[k];
        hit = has ? 1.0f / (1.0f + (float)(now - last) / 220.0f) : 0.0f;
        env = sat(lv * 1.3f + hit * 0.5f);
        top = H - 12.0f - env * (H - Y0 - 30.0f);
        wd = (r->cat == 6u ? 5.0f : 3.0f) * (0.6f + env * 0.6f);
        if (r->cat == 7u)
            fl = 0.6f + 0.4f * hw_rnd((float)(now / 50u % 100000u) + (float)k);
        for (j = r->cat == 6u ? -1 : 0; j <= (r->cat == 6u ? 1 : 0); j++) {   /* (ANTHEM: two faint side pillars) */
            float px = x + (float)j * 16.0f, w = j ? wd * 0.5f : wd, al = (j ? env * 0.35f : env) * a * fl,
                  c4[8] = {px - w / 2.0f, top, px + w / 2.0f, top, px + w / 2.0f, H, px - w / 2.0f, H},
                  r4[8] = {px - w * 0.7f, H, px + w * 0.7f, H, px + w * 0.7f, H + dep * 0.55f, px - w * 0.7f, H + dep * 0.55f};
            g_layer(HLY(LY_SKY));
            g_fillv(c4, 4, top, 0.0f, H, AL(0.95f * al));
            g_fillv(r4, 4, H, AC(0.4f * al), H + dep * 0.55f, 0.0f);
        }
        g_layer(HL_N);
        g_rect(x - 0.6f, top + (H - top) * 0.25f, 1.2f, (H - top) * 0.75f, 0.85f * env * a * fl);
        if (r->cat == 7u) {                                /* HARD LEAD: sparks from its waveform */
            float wv[10];
            hw_wave(k, wv, 10, 88);
            for (j = 0; j < 10; j++)
                g_rect(x + wv[j] * 12.0f, top + (float)j / 10.0f * (H - top), 1.0f, 1.0f,
                       a * env * hw_rnd((float)j + (float)(now / 70u % 100000u)));
        }
        g_layer(HLY(LY_SKY));
        g_ellipse(x, H, 8.0f + lv * 10.0f, 1.6f, 0.0f, AL(0.6f * a * hit));
    }
    /* the ice plain: its rays, the wind's wisps of snow */
    g_layer(HLY(LY_SKY));
    for (q = 0; q <= 12u; q++)
        g_line(120.0f, H, 120.0f + ((float)q - 6.0f) * 44.0f, Y1, 0.6f, AC(0.1f));
    for (q = 0; q < 12u; q++) {
        float y = H + 3.0f + hw_rnd((float)q * 3.0f + 2.0f) * sqrtfx(hw_rnd((float)q * 3.0f + 2.0f)) * dep * 0.55f,
              per = 7000.0f + hw_rnd((float)q) * 5000.0f, t, x, len = 16.0f + hw_rnd((float)q + 8.0f) * 26.0f, pl[18];
        uint32_t pi = (uint32_t)per, j;
        t = (float)((now + (uint32_t)(hw_rnd((float)q + 4.0f) * per)) % pi) / per;
        x = -40.0f + t * 320.0f;
        for (j = 0; j <= 8u; j++) {
            float xx = x + (float)j / 8.0f * len;
            pl[2 * j] = xx;
            pl[2 * j + 1] = y + sin_turns((xx / 9.0f + (float)(now % 4398u) / 700.0f + (float)q) * 0.15915494f) * 1.2f;
        }
        g_layer(HLY(LY_SKY));
        g_poly(pl, 9, 0, 0.6f, AL(0.12f * sin_turns(t * 0.5f)));
    }
    /* plucks and arps: each note lights its ice spire (a spire a note), embers for two bars */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float a = r->a, mem = barMs * 2.0f, dec = r->arp ? (beat * 0.9f < 520.0f ? beat * 0.9f : 520.0f) : 700.0f;
        if (r->kind != HK_STAR)
            continue;
        HW_EACH(ev, k, mem) {
            uint32_t s = ((uint32_t)ev->m * 7u + (uint32_t)r->nth * 5u) % 12u;
            float age = (float)(now - ev->w), f = 1.0f / (1.0f + age / dec + 0.5f * (age / dec) * (age / dec)),
                  l = a * (0.22f * (1.0f - age / mem) + 0.78f * f);
            lit[s] = l > lit[s] ? l : lit[s];
            if (age < 90.0f)
                hot[s] = a;
        }
    }
    for (q = 0; q < 12u; q++) {
        float x = 12.0f + (float)q * 19.6f + (hw_rnd((float)q * 3.7f + 11.0f) - 0.5f) * 8.0f,
              hh = 8.0f + hw_rnd((float)(q + 40u) * 3.7f + 11.0f) * sqrtfx(hw_rnd((float)(q + 40u) * 3.7f + 11.0f)) * 34.0f,
              w = 2.4f + hw_rnd((float)(q + 80u) * 3.7f + 11.0f) * 2.0f, l = lit[q], top = H - hh,
              tri[6] = {x - w, H, x, top, x + w, H};
        hw_occ();
        g_fill(tri, 3, 0.0f);                              /* (a spire hides what is behind it) */
        g_mode(G_MAX);
        if (l > 0.02f) {
            g_layer(HL_N);
            g_fillv(tri, 3, top, l, H, 0.0f);
            g_layer(HLY(LY_SKY));
            g_fillv(tri, 3, top, 0.0f, H, AC(0.25f * l));
        }
        g_layer(HLY(LY_SKY));
        g_poly(tri, 3, 1, 0.5f, AC(0.1f + 0.8f * l));
        if (l > 0.05f) {
            float rf[6] = {x - w * 0.7f, H, x, H + hh * 0.7f, x + w * 0.7f, H};
            g_fill(rf, 3, AC(0.2f * l));
            if (l > 0.3f) {                                /* a soft round glow at the tip (no cross: it read as a
                                                            * crucifix) */
                if (hot[q] > 0.0f)
                    g_layer(HL_N);
                g_glow(x, top, 3.0f + l * 6.0f, hot[q] > 0.0f ? 0.95f : AL(0.7f * l));
            }
        }
    }
    g_layer(HLY(LY_SKY));
    g_rect(-10.0f, H, 260.0f, 0.5f, AC(0.3f));
    /* chords: each note throws a streak of light down into the ice */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        if (r->kind != HK_GROUND)
            continue;
        HW_EACH(ev, k, 1100) {
            float age = (float)(now - ev->w) / 1100.0f, f = (1.0f - age) * sqrtfx(1.0f - age),
                  x = 16.0f + sat(((float)ev->m - 36.0f) / 48.0f) * 208.0f + r->x0, len = dep * (0.3f + 0.5f * f),
                  c4[8] = {x - 1.0f - f, H, x + 1.0f + f, H, x + 1.0f + f, H + len, x - 1.0f - f, H + len};
            g_layer(HLY(LY_GROUND));
            g_fillv(c4, 4, H, AL(0.9f * f * r->a), H + len, 0.0f);
            g_layer(HL_N);
            g_rect(x - 0.5f, H - 6.0f * f, 1.0f, 6.0f * f, 0.6f * f * r->a);
        }
    }
    /* drums: the kick cracks a ring across the ice, the snare a star of cracks, hats and cymbals glitter, toms ring
     * left and right */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float a = r->a, frost = 0.0f, x0 = r->x0 + (r->nth == 1u ? -34.0f : r->nth == 2u ? 34.0f : 0.0f);
        static const float SPAN[5] = {0, 0, 160, 420, 1200};
        if (r->kind != HK_DRUM)
            continue;
        HW_EACH(ev, k, 1400) {
            uint32_t lane = ev->lane;
            float g = clampf((float)ev->g / 100.0f, 0.2f, 1.6f), t = (float)(now - ev->w), span, p, cx, cy, rx;
            if (lane >= 2u && lane <= 4u) {
                if (t < SPAN[lane]) {
                    float s = (1.0f - t / SPAN[lane]) * (lane == 4u ? 1.0f : 0.55f) * g;
                    frost = s > frost ? s : frost;
                }
                continue;
            }
            span = lane == 0u ? 900.0f : 700.0f;
            if (t > span)
                continue;
            p = 1.0f - t / span;
            p *= sqrtfx(p);
            cx = (lane == 5u ? 84.0f : lane == 6u ? 156.0f : 120.0f) + x0;
            cy = H + dep * (lane == 0u ? 0.42f : 0.3f);
            g_layer(t < 45.0f ? HL_N : HLY(LY_GROUND));
            if (lane == 1u) {                              /* the snare: a star of cracks */
                float rr = (6.0f + 18.0f * (1.0f - p)) * g;
                uint32_t qq;
                for (qq = 0; qq < 7u; qq++) {
                    float an = (float)qq / 7.0f + hw_rnd((float)(ev->w % 97u + qq)) * 0.159f;
                    g_line(cx, cy, cx + cos_turns(an) * rr, cy + sin_turns(an) * rr * 0.25f, 0.6f, (t < 45.0f ? 1.0f : AC(1.0f)) * a * p);
                }
                continue;
            }
            rx = (lane == 0u ? 8.0f + 40.0f * (1.0f - p) : 5.0f + 16.0f * (1.0f - p)) * g;
            g_ellipse(cx, cy, rx, rx * 0.14f > 0.5f ? rx * 0.14f : 0.5f, t < 45.0f ? 1.3f : 0.5f + p * 0.7f, (t < 45.0f ? 1.0f : AC(1.0f)) * a * p);
        }
        if (frost > 0.0f)
            for (q = 0; q < 40u; q++) {
                float x = hw_rnd((float)q + 11.0f) * 240.0f, rv = hw_rnd((float)q + 31.0f),
                      y = H + 2.0f + rv * sqrtfx(rv) * dep * 0.8f, tw = hw_rnd((float)q + (float)(now / 60u % 100000u));
                if (tw < 0.45f)
                    continue;
                g_layer(tw > 0.9f ? HL_N : HLY(LY_GROUND));
                g_rect(x, y, 1.0f, 1.0f, (tw > 0.9f ? 1.0f : AL(1.0f)) * a * frost * tw);
            }
    }
    /* the bass: a fissure glowing under the ice, its line the bass's waveform; older shapes fade below as cracks */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 5.0f), a = r->a, y0 = Y1 - 16.0f - (float)r->nth * 14.0f, amp = 1.5f + lv * 7.0f, pts[HW_NST],
              line[2 * HW_NST];
        int j, live = r->lv > 0.012f && hw_live(k);
        if (r->kind != HK_UNDER)
            continue;
        if (live)
            hw_wave(k, pts, HW_NST, 187);
        if (!r->nth) {
            if (hw.st_k != k + 1u) {
                hw.st_k = (uint8_t)(k + 1u);
                hw.stn = 0;
            }
            if (live && now - hw.snap > 90u) {
                for (j = 4; j > 0; j--)
                    memcpy(hw.st[j], hw.st[j - 1], HW_NST);
                for (j = 0; j < HW_NST; j++)
                    hw.st[0][j] = (int8_t)(pts[j] * 100.0f);
                hw.stn = (uint8_t)(hw.stn < 4u ? hw.stn + 1u : 4u);
                hw.snap = now;
            }
            if (!live)
                for (j = 0; j < HW_NST; j++)
                    pts[j] = hw.stn ? (float)hw.st[0][j] / 100.0f : 0.0f;
        } else if (!live)
            for (j = 0; j < HW_NST; j++)
                pts[j] = 0.0f;
        for (j = 0; j < HW_NST; j++)
            line[2 * j] = -12.0f + (float)j * (264.0f / 119.0f) + r->x0;
        g_layer(HLY(LY_UNDER));
        if (!r->nth)
            for (q = 0; q < hw.stn && q < 4u; q++) {
                for (j = 0; j < HW_NST; j++)
                    line[2 * j + 1] = y0 + 3.0f + (float)q * 3.0f - (float)hw.st[q][j] / 100.0f * amp * 0.5f;
                g_poly(line, HW_NST, 0, 0.5f, AC(0.6f * 0.22f * (1.0f - (float)q / 4.0f) * a));
            }
        for (j = 0; j < HW_NST; j++)
            line[2 * j + 1] = y0 - pts[j] * amp;
        g_poly(line, HW_NST, 0, 3.0f + lv * 3.0f, AC((0.06f + 0.14f * lv) * a));
        g_layer(lv > 0.6f ? HL_N : HLY(LY_UNDER));
        g_poly(line, HW_NST, 0, r->nth ? 0.6f : 0.8f + lv * 0.8f, (lv > 0.6f ? 1.0f : r->nth ? AC(1.0f) : AL(1.0f)) * a * (0.55f + 0.45f * lv));
    }
}

/* ------------------------------------------------- the worlds' shared helpers --- */
typedef struct { uint8_t m, hot; float l; } hw_nl_t;
/* the prototype's noteLights: each note a track played in the last two bars, how lit (an ember, flaring on the hit) */
static uint32_t hw_notes(uint32_t k, const hw_t *r, float barMs, float beat, hw_nl_t *out)
{
    const hw_ev_t *ev, *e2;
    uint32_t now = fm1_ms, n = 0;
    float mem = barMs * 2.0f, dec = r->arp ? (beat * 0.9f < 520.0f ? beat * 0.9f : 520.0f) : 700.0f;
    HW_EACH(ev, k, mem) {
        int later = 0;
        float age = (float)(now - ev->w), f = 1.0f / (1.0f + age / dec + 0.5f * (age / dec) * (age / dec));
        HW_EACH(e2, k, mem) later |= e2->m == ev->m && e2->w > ev->w;
        if (later || n >= 16u)
            continue;
        out[n].m = ev->m;
        out[n].hot = age < 90.0f;
        out[n].l = r->a * (0.22f * (1.0f - age / mem) + 0.78f * f);
        n++;
    }
    return n;
}
static float hw_hit(uint32_t k, uint32_t ms, float tau, uint32_t *last, uint32_t *m)   /* the last hit: 0..1 */
{
    const hw_ev_t *ev;
    uint32_t now = fm1_ms, w = 0, has = 0;
    HW_EACH(ev, k, ms) {
        w = ev->w;
        has = 1;
        if (m)
            *m = ev->m;
    }
    if (last)
        *last = w;
    return has ? 1.0f / (1.0f + (float)(now - w) / tau) : 0.0f;
}
/* the bass's points: live, or its last shape (its first track keeps up to `keep` strata in hw.st) */
static void hw_bass(uint32_t k, const hw_t *r, float *pts, uint32_t keep)
{
    uint32_t now = fm1_ms;
    int j, live = r->lv > 0.012f && hw_live(k);
    if (live)
        hw_wave(k, pts, HW_NST, 187);
    if (r->nth) {
        if (!live)
            for (j = 0; j < HW_NST; j++)
                pts[j] = 0.0f;
        return;
    }
    if (hw.st_k != k + 1u) {
        hw.st_k = (uint8_t)(k + 1u);
        hw.stn = 0;
    }
    if (live && now - hw.snap > 90u) {
        for (j = 4; j > 0; j--)
            memcpy(hw.st[j], hw.st[j - 1], HW_NST);
        for (j = 0; j < HW_NST; j++)
            hw.st[0][j] = (int8_t)(pts[j] * 100.0f);
        hw.stn = (uint8_t)(hw.stn < keep ? hw.stn + 1u : keep);
        hw.snap = now;
    }
    if (!live)
        for (j = 0; j < HW_NST; j++)
            pts[j] = hw.stn ? (float)hw.st[0][j] / 100.0f : 0.0f;
}
/* a lead's trail: n points of (x, y, f) from its notes over the last `tail` ms, placed by pos(t, the note's 0..1) */
#define HW_TRAIL_N 41
/* drums: their hats' and cymbals' sparkle (0..1) */
static float hw_spark(uint32_t k)
{
    static const float SPAN[5] = {0, 0, 160, 420, 1200};
    const hw_ev_t *ev;
    uint32_t now = fm1_ms;
    float s = 0.0f;
    HW_EACH(ev, k, 1400) {
        float t = (float)(now - ev->w), g = clampf((float)ev->g / 100.0f, 0.2f, 1.6f), v;
        if (ev->lane < 2u || ev->lane > 4u || t >= SPAN[ev->lane])
            continue;
        v = (1.0f - t / SPAN[ev->lane]) * (ev->lane == 4u ? 1.0f : 0.55f) * g;
        s = v > s ? v : s;
    }
    return s;
}

/* ----------------------------------------------------------------- RIFT --- */
/* The prototype's drawRift: looking down into a glowing canyon. The slot of sky at the top: drones (moons); a shaft of
 * light falling in: a lead; vapour rising up the middle: pads; the walls: plucks and arps (veins), HARSH (vents), chords
 * (a layer opens), the snare and toms (strata); the molten river at the bottom: the bass, the kick (ripples), hats
 * (sparks) */
static const uint8_t RF_L[7][2] = {{0, 0}, {70, 0}, {92, 42}, {84, 82}, {98, 132}, {80, 170}, {0, 170}},
                     RF_R[7][2] = {{240, 0}, {170, 0}, {150, 42}, {158, 82}, {142, 132}, {160, 170}, {240, 170}};
static float hw_rift_edge(int side, float y)
{
    const uint8_t (*P)[2] = side ? RF_R : RF_L;
    int k;
    for (k = 2; k <= 5; k++)
        if (y >= (float)P[k - 1][1] && y <= (float)P[k][1])
            return (float)P[k - 1][0] + (float)(P[k][0] - P[k - 1][0]) * (y - (float)P[k - 1][1]) / (float)(P[k][1] - P[k - 1][1]);
    return (float)P[5][0];
}
static void hw_stratum(int side, float y, float f, float w)   /* a seam glowing at the cliff face, fading into the rock */
{
    float xe = hw_rift_edge(side, y);
    g_layer(HLY(LY_GROUND));
    g_beam(xe, HW_Y0 + y + 3.0f, side ? xe + 46.0f : xe - 46.0f, HW_Y0 + y + 3.0f, w, w, AL(f), 0.0f, 0.6f);
}
static void hw_rift(uint32_t now, const hw_t *T, float beat, float barMs, float e)
{
    const float Y0 = HW_Y0, Y1 = HW_Y1, rv = Y0 + 154.0f;
    static float pil[NTRK] = {-1, -1, -1, -1};
    uint32_t k, q;
    float bl = 0.0f;
    hw_nl_t nl[16];
    {   /* the slot of sky: a few stars */
        static const uint8_t SS[8][2] = {{96, 6}, {120, 12}, {140, 4}, {108, 24}, {132, 30}, {150, 10}, {114, 36}, {100, 16}};
        g_layer(HLY(LY_SKY));
        for (q = 0; q < 8u; q++)
            g_rect((float)SS[q][0], Y0 + (float)SS[q][1] - 8.0f * e, 0.8f, 0.8f, AC(0.45f - 0.2f * e));
    }
    /* drones: a moon in the slot of sky, its edge breathing */
    for (k = 0; k < NTRK; k++) {
        static const float DX[4] = {134, 104, 120, 148}, DY[4] = {16, 26, 32, 28};
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f), cx, cy, rr;
        if (r->kind != HK_DRONE)
            continue;
        cx = DX[r->nth & 3u];
        cy = Y0 + DY[r->nth & 3u] - 8.0f * e;
        rr = r->nth ? 5.0f : 7.5f;
        g_layer(HLY(LY_ATMO));
        g_glow(cx, cy, rr * 2.8f, AC(r->a * (0.18f + 0.4f * lv)));
        hw_occ();
        g_disc(cx, cy, rr, 0.0f);
        g_mode(G_MAX);
        g_layer(HLY(LY_ATMO));
        g_ring(cx, cy, rr, 1.0f + lv * 1.2f, AL(r->a * (0.35f + 0.65f * lv)));
    }
    for (k = 0; k < NTRK; k++)
        if (T[k].kind == HK_UNDER) {
            float v = sat(T[k].lv * 5.0f) * T[k].a;
            bl = v > bl ? v : bl;
        }
    {   /* the river's glow lights the canyon from below; ledges step down to it */
        float c4[8] = {70.0f, Y0 + 50.0f, 170.0f, Y0 + 50.0f, 170.0f, Y1, 70.0f, Y1};
        static const float LG[2][8] = {{84, 92, 100, 104, 96, 128, 106, 150}, {158, 88, 142, 108, 146, 126, 134, 150}};
        int s;
        g_layer(HLY(LY_UNDER));
        g_fillv(c4, 4, Y0 + 90.0f, 0.0f, Y1, AC(0.05f + 0.06f * e + 0.05f * bl));
        g_layer(HLY(LY_GROUND));
        for (s = 0; s < 2; s++) {
            float pl[8];
            for (q = 0; q < 4u; q++) {
                pl[2 * q] = LG[s][2 * q];
                pl[2 * q + 1] = Y0 + LG[s][2 * q + 1];
            }
            g_poly(pl, 4, 0, 0.5f, AC(0.16f));
        }
    }
    for (q = 0; q < 22u; q++) {                            /* embers drifting up out of the river, brighter with the bass */
        float per = 5200.0f + hw_rnd((float)q) * 4200.0f, t = (float)((now + (uint32_t)(hw_rnd((float)q + 9.0f) * per)) % (uint32_t)per) / per,
              x = 96.0f + hw_rnd((float)q + 3.0f) * 48.0f + hw_sin(now, 900.0f, (float)q * 2.1f) * 6.0f * t + hw_sin(now, 2300.0f, (float)q) * 3.0f,
              y = rv - 4.0f - t * (110.0f + 40.0f * e), f = sin_turns(t * 0.5f) * (0.25f + 0.75f * bl) * (0.4f + 0.6f * hw_rnd((float)q + 5.0f));
        g_layer(HLY(LY_UNDER));
        g_rect(x, y, t < 0.2f ? 1.2f : 0.8f, t < 0.2f ? 1.2f : 0.8f, t < 0.3f ? AL(f) : AC(f));
    }
    /* pads: vapour plumes rising out of the river, curling as they climb, shedding wisps (a second: by the walls) */
    for (k = 0; k < NTRK; k++) {
        static const float XA[6] = {104, 116, 128, 122, 110, 134}, XB[4] = {92, 148, 98, 142};
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f), a = r->a;
        uint32_t np = r->nth ? 4u : 6u, p;
        if (r->kind != HK_PAD)
            continue;
        for (p = 0; p < np; p++) {
            float x0 = r->nth ? XB[p] : XA[p], h = (36.0f + lv * 96.0f * (0.6f + 0.4f * hw_rnd((float)p + (float)r->nth * 7.0f))) * (1.0f + 0.3f * e),
                  ph = (float)p * 1.9f + (float)r->nth * 3.0f, px = x0, py = rv - 2.0f;
            for (q = 1; q <= 12u; q++) {
                float u = (float)q / 12.0f, y = rv - 2.0f - u * h, curl = u * u * (7.0f + lv * 6.0f),
                      x = x0 + hw_sin(now, 1100.0f, ph + u * 5.5f) * curl + hw_sin(now, 2900.0f, ph * 1.7f + u * 2.2f) * curl * 0.6f;
                g_layer(HLY(LY_ATMO));
                g_beam(px, py, x, y, (2.4f - (u - 1.0f / 12.0f) * 1.6f) * (1.0f - (float)p * 0.06f), (2.4f - u * 1.6f) * (1.0f - (float)p * 0.06f),
                       (q % 2u ? AC(1.0f) : AL(1.0f)) * a * (0.08f + 0.5f * lv) * (1.0f - u * 0.75f) * (1.0f - (float)p * 0.08f), (q % 2u ? AC(1.0f) : AL(1.0f)) * a * (0.08f + 0.5f * lv) * (1.0f - u * 0.75f) * (1.0f - (float)p * 0.08f), 0.8f);
                if (q == 5u && p < 3u)                     /* a little body of mist along it */
                    g_glow(x, y, 10.0f + lv * 8.0f, AC(a * (0.05f + 0.2f * lv) * 0.5f));
                px = x;
                py = y;
            }
            {                                              /* a wisp shed from the top: a soft puff that swells and fades */
                float per = 3800.0f + hw_rnd((float)p * 3.0f) * 1800.0f, t = (float)((now + (uint32_t)(hw_rnd((float)p) * per)) % (uint32_t)per) / per;
                g_layer(HLY(LY_ATMO));
                g_glow(px + hw_sin(now, 800.0f, (float)p) * 5.0f * t, py - t * 34.0f, 3.0f + t * 7.0f, AL(a * (0.1f + 0.5f * lv) * sin_turns(t * 0.5f) * 0.35f));
            }
        }
    }
    {   /* the walls: dark rock hiding what is behind, their edges, faint strata */
        int y;
        for (y = 0; y < (int)FB_H; y++) {
            float yy = (float)y + 0.5f, el = hw_rift_edge(0, yy), er = hw_rift_edge(1, yy);
            int x, xl = (int)el, xr = (int)er + 1;
            for (x = 0; x < xl && x < (int)FB_W; x++)
                g_fb[y * FB_W + x] = (uint8_t)(HL_OCC << 5);
            for (x = xr < 0 ? 0 : xr; x < (int)FB_W; x++)
                g_fb[y * FB_W + x] = (uint8_t)(HL_OCC << 5);
        }
        g_mode(G_MAX);
        g_layer(HLY(LY_GROUND));
        for (q = 0; q < 2u; q++) {
            float pl[10];
            int j;
            for (j = 0; j < 5; j++) {
                pl[2 * j] = (float)(q ? RF_R : RF_L)[j + 1][0];
                pl[2 * j + 1] = Y0 + (float)(q ? RF_R : RF_L)[j + 1][1];
            }
            g_poly(pl, 5, 0, 0.6f, AC(0.3f));
        }
        for (y = 8; y < 168; y += 9) {
            g_line(0.0f, Y0 + (float)y, hw_rift_edge(0, (float)y), Y0 + (float)y + 3.0f, 0.5f, AC(0.08f));
            g_line(240.0f, Y0 + (float)y, hw_rift_edge(1, (float)y), Y0 + (float)y + 3.0f, 0.5f, AC(0.08f));
        }
    }
    /* a lead (Dec 8: no spotlights, and not across the canyon where the pads rise): a string of light inside
     * the rock, through both walls at the same height (the note: higher notes higher), pinned at the canyon's edge and
     * vibrating with the lead's live wave like a plucked wire (a second: a little lower) */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 6.0f), hit, env, ty, ys, wv[48], amp;
        uint32_t m = 60, last;
        int j, side;
        if (r->kind != HK_LEAD)
            continue;
        hit = hw_hit(k, 4000, 240.0f, &last, &m);
        if (hit <= 0.0f && r->lv < 0.003f) {
            pil[k] = -1.0f;
            continue;
        }
        ty = 140.0f - sat(((float)m - 48.0f) / 36.0f) * 112.0f + (float)r->nth * 10.0f;   /* (rows from the top: 28 .. 140) */
        pil[k] = pil[k] < 0.0f ? ty : pil[k] + (ty - pil[k]) * 0.18f;
        env = sat(lv * 1.3f + hit * 0.5f) * r->a;
        ys = Y0 + pil[k];
        hw_wave(k, wv, 48, 120);
        amp = 1.5f + 5.0f * lv;
        for (side = 0; side < 2; side++) {
            float ed = hw_rift_edge(side, pil[k]), xa = side ? ed : 45.0f, xb = side ? 195.0f : ed, line[2 * 24];   /* (45 .. 195:
                                                            * the screen's edges under RIFT's stretch) */
            for (j = 0; j < 24; j++) {
                float u = (float)j / 23.0f, pin = sin_turns(u * 0.5f);
                line[2 * j] = xa + (xb - xa) * u;
                line[2 * j + 1] = ys - wv[(side * 24 + j) % 48] * amp * pin;
            }
            g_layer(HLY(LY_SKY));
            g_poly(line, 24, 0, 2.6f, AC(0.3f * env));
            g_layer(lv > 0.6f ? HL_N : HLY(LY_SKY));
            g_poly(line, 24, 0, 0.8f + lv * 0.6f, (lv > 0.6f ? 1.0f : AL(1.0f)) * (0.25f + 0.75f * env));
            g_layer(HLY(LY_SKY));
            g_glow(ed, ys, 4.0f, AL(0.5f * env));
        }
    }
    /* chords: a vein opens along a whole layer of the left wall; the note sets which layer */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        if (r->kind != HK_GROUND)
            continue;
        HW_EACH(ev, k, 1100) {
            float age = (float)(now - ev->w) / 1100.0f, f = (1.0f - age) * sqrtfx(1.0f - age);
            hw_stratum(0, 8.0f + (float)((int)((1.0f - sat(((float)ev->m - 48.0f) / 36.0f)) * 16.0f + 0.5f)) * 9.0f, f * r->a, 1.0f + 1.2f * f);   /* (Dec 8: stronger) */
        }
    }
    /* HARSH: a vent in the right wall spits violet sparks (a second: the left wall) */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        float lv = sat(r->lv * 6.0f), vx = r->nth ? 90.0f : 152.0f, vy = Y0 + (r->nth ? 96.0f : 62.0f), dir = r->nth ? 1.0f : -1.0f, h;
        if (r->kind != HK_STORM)
            continue;
        h = hw_hit(k, 800, 200.0f, 0, 0);
        h = h > lv ? h : lv;
        g_layer(HLY(LY_STORM));
        g_glow(vx, vy, 6.0f + 10.0f * h, AC(r->a * (0.2f + 0.4f * h)));
        HW_EACH(ev, k, 800) {
            float p = (float)(now - ev->w) / 800.0f, sd = (float)(ev->w % 997u);
            for (q = 0; q < 10u; q++) {
                float vxk = dir * (10.0f + hw_rnd(sd + (float)q) * 30.0f), vyk = -8.0f + hw_rnd(sd + (float)q + 20.0f) * 14.0f;
                g_layer(q % 3u ? HLY(LY_STORM) : HL_N);
                g_rect(vx + vxk * p, vy + vyk * p + p * p * 30.0f, 1.2f, 1.2f, (q % 3u ? AC(1.0f) : 1.0f) * (1.0f - p) * r->a);
            }
        }
    }
    /* plucks and arps: crystal veins in the walls light up, a place a note */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        uint32_t n;
        if (r->kind != HK_STAR)
            continue;
        n = hw_notes(k, r, barMs, beat, nl);
        for (q = 0; q < n; q++) {
            uint32_t v = ((uint32_t)nl[q].m * 7u + r->nth * 5u) % 12u, side = v % 2u;
            float l = nl[q].l, vy = 10.0f + (float)((v * 53u) % 12u) / 11.0f * 130.0f + hw_rnd((float)v) * 6.0f, ed = hw_rift_edge((int)side, vy),
                  vx = side ? ed + 8.0f + hw_rnd((float)v + 3.0f) * (232.0f - ed - 8.0f) : 8.0f + hw_rnd((float)v + 3.0f) * (ed - 16.0f);
            if (r->nth % 2u)
                vx = 240.0f - vx;
            g_layer(HLY(LY_SKY));                          /* (Dec 8: they were weak) */
            g_glow(vx, Y0 + vy, 4.0f + l * 10.0f, AL(0.85f * l));
            g_layer(nl[q].hot ? HL_N : HLY(LY_SKY));
            g_disc(vx, Y0 + vy, 1.2f + l * 1.8f, nl[q].hot ? l : AL(l));
        }
    }
    /* drums: the snare lights a stratum on the right wall, toms on either; the kick ripples the river; hats spark on it */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        float sp;
        if (r->kind != HK_DRUM)
            continue;
        HW_EACH(ev, k, 1400) {
            uint32_t lane = ev->lane;
            float g = clampf((float)ev->g / 100.0f, 0.2f, 1.6f), t = (float)(now - ev->w), span = lane == 0u ? 900.0f : 600.0f, p;
            if ((lane >= 2u && lane <= 4u) || t > span)
                continue;
            p = 1.0f - t / span;
            p *= sqrtfx(sqrtfx(p)) * sqrtfx(p);
            if (lane == 0u) {
                float rr = (4.0f + 34.0f * (1.0f - p)) * (g < 1.2f ? g : 1.2f);
                g_layer(t < 45.0f ? HL_N : HLY(LY_GROUND));
                g_ellipse(120.0f + (r->nth == 1u ? -14.0f : r->nth == 2u ? 14.0f : 0.0f), rv + 4.0f, rr, rr * 0.12f, 0.5f + p, (t < 45.0f ? 1.0f : AL(1.0f)) * r->a * p);
                continue;
            }
            hw_stratum(lane == 5u ? 0 : 1, lane == 1u ? 98.0f + (float)r->nth * 9.0f : lane == 5u ? 62.0f : lane == 6u ? 44.0f : 120.0f, 0.9f * p * (g < 1.0f ? g : 1.0f) * r->a, 0.6f + p);
        }
        if ((sp = hw_spark(k)) > 0.0f)
            for (q = 0; q < 16u; q++) {
                float tw = hw_rnd((float)q + (float)(now / 60u % 100000u));
                if (tw < 0.5f)
                    continue;
                g_layer(HL_N);
                g_rect(84.0f + hw_rnd((float)q + 3.0f) * 72.0f, rv - 1.0f - hw_rnd((float)q + 7.0f) * 4.0f, 1.0f, 1.0f, r->a * sp * tw);
            }
    }
    /* the bass: the molten river; its surface is the bass's waveform (a second: a glowing seam above it) */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 5.0f), bp[HW_NST], line[2 * HW_NST], amp = 1.2f + lv * 5.0f;
        int j;
        if (r->kind != HK_UNDER)
            continue;
        hw_bass(k, r, bp, 1);
        for (j = 0; j < HW_NST; j++) {
            line[2 * j] = 80.0f + (float)j * (80.0f / 119.0f) + r->x0;
            line[2 * j + 1] = rv - (float)r->nth * 10.0f - bp[j] * amp;
        }
        if (!r->nth) {                                     /* its molten body */
            g_layer(HLY(LY_UNDER));
            g_mode(G_PAINT);
            for (j = 1; j < HW_NST; j++) {
                float c4[8] = {line[2 * j - 2], line[2 * j - 1], line[2 * j], line[2 * j + 1], line[2 * j], Y1 + 1.0f, line[2 * j - 2], Y1 + 1.0f};
                g_fillv(c4, 4, rv - 6.0f, AC((0.48f + 0.16f * e) * r->a), Y1, AC(0.03f * r->a));
            }
            g_mode(G_MAX);
        }
        g_layer(HLY(LY_UNDER));
        g_poly(line, HW_NST, 0, 3.0f + lv * 3.0f, AC(r->a * (0.15f + 0.25f * lv)));
        g_layer(lv > 0.6f ? HL_N : HLY(LY_UNDER));
        g_poly(line, HW_NST, 0, r->nth ? 0.6f : 0.9f + lv, (lv > 0.6f ? 1.0f : r->nth ? AC(1.0f) : AL(1.0f)) * r->a);
    }
}

#include "ow_worlds2.c"                                    /* (Dec 8) PULSAR (ORBIT TUNNEL PYLONS .. retired Dec 16) */
#include "ow_worlds3.c"                                    /* (Dec 16) CHROMA GRID WIRE STREAM */
#ifdef STYLE_LOOK
static void ow_world_blit(const uint16_t *o, uint32_t y0, uint32_t rows);
#include STYLE_LOOK_DRAW                                   /* the style's pictures, its pages' middles, its start-up */
#endif
static void hw_world(void)
{
    uint32_t now = fm1_ms, k, q;
    const float Y0 = HW_Y0, Y1 = HW_Y1;
    float beat = 60000.0f / (float)(song.g[G_BPM] > 20 ? song.g[G_BPM] : 120), barMs = beat * 4.0f, dt, e, H, sc, camx,
          camy, dep;
    hw_t T[NTRK];
    int low = 0;
    lcd_sync();                                            /* (the last strip sent may still read cv_px) */
    dt = (float)(now - hw.lt);
    dt = dt > 100.0f ? 100.0f : dt;
    hw.lt = now;
    if (song.playing)                                      /* one full cycle every 20 bars */
        hw.arc += dt / (barMs * 20.0f);
    if (hw.arc > 1000.0f)
        hw.arc -= 1000.0f;
    camx = camy = 0.0f;                                    /* (the prototype's slow camera drift: off, Dec 1; at ~11
                                                            * frames a second it makes every edge shimmer) */
    e = hw.e = (1.0f - cos_turns(hw.arc)) * 0.5f;          /* the prototype's EV(): night toward a cold dawn and back */
    for (k = 0; k < NTRK; k++) {
        const track_t *t = &trk[k];
        hw_t *r = &T[k];
        r->ly = (uint8_t)ow_layer(ow_trk_cat(t));
        r->cat = (uint8_t)ow_bank_as(ow_trk_cat(t));
        r->arp = t->p[P_AMODE] != 0;
        r->kind = r->cat == 0u ? HK_DRUM
                : r->ly == LY_ATMO ? HK_PAD
                : r->ly == LY_SKY ? (r->arp ? HK_STAR : HK_LEAD)
                : r->ly == LY_KEYS ? (r->cat == 10u || r->arp ? HK_STAR : r->cat == 12u ? HK_PAD : HK_GROUND)   /* (PLUCKS
                                                            * stars, DREAM a pad, STABS as before) */
                : r->ly == LY_STORM ? (r->cat == 14u ? HK_DRONE : r->arp ? HK_STAR : HK_STORM)
                : r->ly == LY_UNDER ? HK_UNDER : HK_GROUND;
        r->a = (ow_quiet >> k) & 1u ? 0.18f : 1.0f;
        r->x0 = t->p[P_SLCR] ? (float)((int32_t)(((now / 110u) * 7919u + k * 31u) % 13u) - 6) *
                                   ((float)t->p[P_SLDEPTH] / 127.0f) * 1.4f
                             : 0.0f;
        {                                                  /* the level eased: light swells and fades, no jumps */
            float v = hw_rms(k);
            hw.lvs[k] += (v - hw.lvs[k]) * (v > hw.lvs[k] ? 0.6f : 0.22f);
            r->lv = hw.lvs[k];
        }
        if (!((hw_mask >> k) & 1u))                        /* (the layers sheet: one track alone, ow_test OW_LAYERS) */
            r->kind = 0xFF;
        r->nth = 0;
        for (q = 0; q < k; q++)
            r->nth += T[q].kind == r->kind;
    }
#ifdef STYLE_LOOK
    (void)Y0; (void)Y1; (void)H; (void)sc; (void)dep; (void)low; (void)camx; (void)camy; (void)e;
    pc_draw(lk.id, now, T);
#else
    for (k = 0; k < NTRK; k++)                             /* framing: no bass or drums, the horizon drops */
        if ((T[k].ly == LY_UNDER || T[k].ly == LY_GROUND) && T[k].a > 0.5f) {
            const hw_ev_t *ev;
            int any = T[k].lv > 0.01f;
            HW_EACH(ev, k, barMs * 2.0f) any = 1;
            low |= any;
        }
    if (hw.H < 100.0f)
        hw.H = 110.0f;
    hw.H += ((low ? 110.0f : 150.0f) - hw.H) * sat(0.04f * dt / 16.7f);
    H = hw.H;
    sc = (H - Y0) / 92.0f;
    dep = Y1 - H;
    hw.flash = 0.0f;
    g_clear();
    g_dim(1.0f);
    g_origin(camx, camy - Y0);
    hw.H = Y0 + 102.0f;                                    /* (Dec 16) the six worlds */
    switch (ow_world()) {
    case 9: hw_pulsar(now, T, beat, barMs, e); break;
    case 16: hw_chroma(now, T, beat); break;
    case 24: hw_halo(now, T, beat); break;
    case 25: hw_iris(now, T, beat); break;
#if OW_PROTO_WORLDS
    case 26: hw_dust(now, T, beat); break;
    case 17: hw_grid(now, T, beat); break;
    case 18: hw_wire(now, T, beat); break;
    case 19: hw_stream(now, T, beat); break;
    case 20: hw_scope(now, T, beat); break;
    case 21: hw_cycle(now, T, beat); break;
    case 22: hw_score(now, T, beat); break;
    case 23: hw_range(now, T, beat); break;
    case 27: hw_veil(now, T, beat); break;
#endif
    default: hw_ether(T); break;
    }
    g_origin(0, 0);
    (void)H; (void)sc; (void)dep; (void)low;
#if OW_OLD_WORLDS2
    if (ow_world() == 1) {                                 /* FROST */
        hw.H = Y0 + 102.0f;
        hw_frost(now, T, beat, barMs, e);
        g_origin(0, 0);
        return;
    }
    if (ow_world() == 6) {                                 /* ETHER */
        hw.H = Y0 + 102.0f;
        hw_ether(T);
        g_origin(0, 0);
        return;
    }
    if (ow_world() >= 7) {                                 /* (Dec 8) ORBIT, TUNNEL, PULSAR, PYLONS (ow_worlds2.c) */
        hw.H = Y0 + 102.0f;
        if (ow_world() == 7)
            hw_orbit(now, T, beat, barMs, e);
        else if (ow_world() == 8)
            hw_tunnel(now, T, beat, barMs, e);
        else if (ow_world() == 9)
            hw_pulsar(now, T, beat, barMs, e);
        else if (ow_world() == 10)
            hw_pylons(now, T, beat, barMs, e);
        else if (ow_world() == 11)
            hw_aurora(now, T, beat, barMs, e);
        else if (ow_world() == 12)
            hw_meridian(now, T, beat, barMs, e);
        else if (ow_world() == 13)
            hw_caldera(now, T, beat, barMs, e);
        else
            hw_ashfall(now, T, beat, barMs, e);
        g_origin(0, 0);
        return;
    }
    if (ow_world() == 5) {                                 /* RIFT: wider (Dec 7: its sides are not interesting) */
        hw.H = Y0 + 102.0f;
        g_stretch(1.6f);
        hw_rift(now, T, beat, barMs, e);
        g_stretch(1.0f);
        g_origin(0, 0);
        return;
    }
    /* far stars: they barely move with the camera */
    g_layer(HL_SKY);
    g_mode(G_MAX);
    {
        float op = 0.6f * (1.0f - 0.55f * e), drift = hw.arc * 30.0f, cx = -camx * 0.85f, cy = -camy * 0.85f;
        for (k = 0; k < 90u; k++) {
            float x = hw_rnd((float)k * 2.3f + 1.0f) * 260.0f - 10.0f, v = hw_rnd((float)k * 5.1f + 3.0f),
                  b = 0.25f + 0.75f * hw_rnd((float)k * 7.7f + 5.0f), sz = b > 0.85f ? 1.1f : 0.7f;
            float px = x + drift * (0.3f + b * 0.2f), py = Y0 + v * (H - 10.0f - Y0) + cy;
            px = px - 260.0f * (float)ifloor(px / 260.0f) - 10.0f + cx;
            g_rect(px, py, sz, sz, AC(op * b * (0.75f + 0.25f * hw_sin(now, 700.0f, (float)k))));
        }
    }
    /* atmosphere: a drone is an eclipse that breathes with its level; pads etc. aurora curtains as high as their level */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f), a = r->a;
        if (r->kind == HK_DRONE) {
            static const float DX[4] = {186, 54, 120, 150};
            float rad = (15.0f + lv * 6.0f) * (sc < 1.5f ? sc : 1.5f) * (r->nth ? 0.75f : 1.0f),
                  cx = DX[r->nth & 3u] + r->x0 - camx * 0.5f, cy = Y0 + (28.0f + (float)r->nth * 6.0f) * sc - camy * 0.5f + 6.0f * e,
                  ga = a * (0.3f + 0.7f * lv);
            g_layer(HLY(LY_ATMO));
            g_mode(G_MAX);
            g_disc(cx, cy, rad + 9.0f, AC(0.16f * ga));
            g_glow(cx, cy, rad * 1.8f, AC(0.16f * ga));
            g_ring(cx, cy, rad, 2.0f + lv * 1.2f, AC(0.95f * ga));
            hw_occ();
            g_disc(cx, cy, rad - 2.4f, 0.0f);
            continue;
        }
        if (r->kind != HK_PAD)
            continue;
        g_layer(HLY(LY_ATMO));
        g_mode(G_MAX);
        {
            float np = (float)r->nth, hem[2 * 61];
            int i;
            for (q = 0; q < 44u; q++) {
                float rr = hw_rnd((float)q + np * 61.0f),
                      x = 1.0f + (float)q * 5.5f + np * 2.75f + hw_sin(now, 2300.0f, (float)q * 0.7f + np * 2.0f) * 2.0f + r->x0,
                      bot = hw_hem(now, x, H, sc),
                      len = (6.0f + lv * 52.0f) * sc * (0.35f + 0.65f * rr) * (0.85f + 0.15f * hw_sin(now, 700.0f, (float)q)),
                      al = a * (0.15f + 0.85f * lv) * (0.5f + 0.5f * rr);
                float xt = x + hw_sin(now, 1500.0f, (float)q) * 2.0f;   /* (Dec 2: bold, a glowing body round each) */
                g_beam(x, bot, xt, bot - len * 1.1f, 7.0f, 4.0f, AC(0.22f * al), 0.0f, 1.0f);
                g_beam(x, bot, xt, bot - len, q % 4u == 0u ? 2.4f : 1.5f, q % 4u == 0u ? 1.6f : 1.0f, AC(0.75f * al), 0.0f, 0.6f);
            }
            for (i = 0; i <= 60; i++) {
                float x = (float)i * 4.0f, X = x - r->x0;
                hem[2 * i] = x;
                hem[2 * i + 1] = hw_hem(now, X, H, sc);
            }
            g_poly(hem, 61, 0, 1.2f, AC(a * (0.25f + 0.6f * lv)));
        }
    }
    /* sky: plucks and arps light a star per note (a melody draws a constellation); a lead is a comet whose tail
     * draws the melody (ANTHEM a wide double tail, HARD LEAD sparks shaped by its waveform) */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        float lv = sat(r->lv * 6.0f), a = r->a;
        int L = HLY(r->ly);
        if (r->kind == HK_STAR) {
            float top = Y0 + 8.0f, bot = H - 24.0f * sc, mem = barMs * 2.0f,
                  dec = r->arp ? (beat * 0.9f < 520.0f ? beat * 0.9f : 520.0f) : 700.0f, ns = (float)r->nth;
            g_layer(L);
            g_mode(G_MAX);
            HW_EACH(ev, k, mem) {
                const hw_ev_t *e2;
                int later = 0;
                uint32_t m = ev->m;
                float kk, h, x, y, age, f, mf;
                HW_EACH(e2, k, mem) later |= e2->m == m && e2->w > ev->w;   /* (the latest of each note) */
                if (later)
                    continue;
                kk = sat(((float)m - 48.0f) / 36.0f);
                h = hw_rnd((float)m * 13.0f + 7.0f + ns * 101.0f);
                x = 14.0f + (float)((m * 7u + (uint32_t)r->nth * 5u) % 12u) / 11.0f * 206.0f + ((float)(m / 12u) - 4.0f) * 5.0f + ns * 8.0f + r->x0;
                y = bot - (0.12f + 0.55f * kk + 0.33f * h) * (bot - top);
                age = (float)(now - ev->w);
                f = 1.0f / (1.0f + age / dec + 0.5f * (age / dec) * (age / dec));   /* (exp(-age / dec)) */
                mf = 1.0f - age / mem;
                g_layer(L);
                g_disc(x, y, 0.7f + f * 1.6f, AL(0.9f * a * (0.25f * mf + 0.75f * f)));
                if (f > 0.08f) {
                    float rr = 2.0f + f * (6.0f + lv * 4.0f), ga = a * (0.25f * mf + 0.75f * f);
                    g_disc(x, y, rr * 0.8f, AC(0.18f * f * ga));
                    g_glow(x, y, rr * 1.6f, AC(0.3f * f * ga));
                    if (age < 90.0f)
                        g_layer(HL_N);
                    g_line(x - rr, y, x + rr, y, 0.6f, age < 90.0f ? ga : AL(ga));
                    g_line(x, y - rr, x, y + rr, 0.6f, age < 90.0f ? ga : AL(ga));
                }
            }
            continue;
        }
        if (r->kind != HK_LEAD)
            continue;
        {
            float span = barMs * 2.0f, top = Y0 + 14.0f, bot = H - 30.0f * sc, tail = span * 0.4f < 1600.0f ? span * 0.4f : 1600.0f,
                  pts[3 * 45], ys = -1.0f, hit, env, wv[45];
            uint32_t sp = (uint32_t)span, last = 0, has = 0, np = 0;
            int kind = r->cat == 6u ? 2 : r->cat == 7u ? 1 : 0, n;
            static const float OFF[4] = {0.0f, 0.5f, 0.25f, 0.75f};
            HW_EACH(ev, k, span * 1.2f) {
                last = ev->w;
                has = 1;
            }
            if (!has && r->lv < 0.003f)
                continue;
            hit = has ? 1.0f / (1.0f + (float)(now - last) / 260.0f) : 0.0f;
            env = lv * 1.4f + hit * 0.6f;
            env = env > 1.0f ? 1.0f : env;
            for (n = 0; n <= 44; n++) {
                uint32_t t = now - (uint32_t)tail + (uint32_t)(tail * (float)n / 44.0f);
                int m = -1;
                float x, y;
                HW_EACH(ev, k, span * 1.2f) if (ev->w <= t) m = ev->m;
                if (m < 0)
                    continue;
                y = bot - sat(((float)m - 48.0f) / 36.0f) * (bot - top);
                ys = ys < 0.0f ? y : ys + (y - ys) * 0.3f;
                x = 18.0f + (float)((t + (uint32_t)(OFF[r->nth & 3u] * span)) % (sp ? sp : 1u)) / span * 204.0f + r->x0;
                if (np && x < pts[3 * (np - 1u)])
                    np = 0;
                pts[3 * np] = x;
                pts[3 * np + 1] = ys;
                pts[3 * np + 2] = (float)n / 44.0f;
                np++;
            }
            if (np < 2u)
                continue;
            if (kind == 1)
                hw_wave(k, wv, (int)np, 88);
            for (q = 1; q < np; q++) {
                float x1 = pts[3 * q - 3], y1 = pts[3 * q - 2], x2 = pts[3 * q], y2 = pts[3 * q + 1], f = pts[3 * q + 2],
                      w = (0.3f + 2.4f * f * f) * (kind == 2 ? 1.6f : 1.0f);
                g_layer(L);
                float fp = pts[3 * q - 1], wp = (0.3f + 2.4f * fp * fp) * (kind == 2 ? 1.6f : 1.0f),
                      ap = AL(1.0f) * a * fp * sqrtfx(fp) * (0.3f + 0.7f * env), an = AL(1.0f) * a * f * sqrtfx(f) * (0.3f + 0.7f * env);
                if (kind == 2)                             /* (one smooth stroke, tapering: width and light run on) */
                    g_beam(x1, y1 + (1.0f - fp) * 7.0f, x2, y2 + (1.0f - f) * 7.0f, wp * 2.2f, w * 2.2f,
                           AC(0.6f * a * fp * 0.35f * env), AC(0.6f * a * f * 0.35f * env), 1.0f);
                g_beam(x1, y1, x2, y2, wp + 0.6f, w + 0.6f, ap, an, 0.6f);
                if (kind == 1 && q % 3u == 0u) {
                    float off = wv[q] * (4.0f + lv * 10.0f) * (1.0f - f * 0.5f), fl = hw_rnd((float)q + (float)(now / 70u % 1000u));
                    g_layer(HL_N);
                    g_rect(x2 - 0.5f, y2 + off - 0.5f, 1.0f, 1.0f, a * f * env * fl);
                }
            }
            {
                float hx = pts[3 * np - 3], hy = pts[3 * np - 2], rr = (3.0f + lv * 5.0f) * (kind == 2 ? 1.4f : 1.0f);
                g_layer(L);
                g_disc(hx, hy, rr * 1.5f, AC(0.16f * a * env));
                g_glow(hx, hy, rr * 2.2f, AC(0.2f * a * env));
                g_layer(HL_N);
                g_disc(hx, hy, 1.1f + lv * 1.4f, a * env);
                if (now - last < 120u) {
                    float gr = 4.0f + lv * 6.0f;
                    g_line(hx - gr, hy, hx + gr, hy, 0.6f, a * env);
                    g_line(hx, hy - gr, hx, hy + gr, 0.6f, a * env);
                }
            }
        }
    }
    {                                                      /* far dunes, black against the coming light (in front of
                                                            * the curtains: they stay seen) */
        float dx = -camx * 0.5f, dy = -camy * 0.5f;
        int x;
        for (x = 0; x < (int)FB_W; x++) {                  /* (screen columns: the camera's shift taken out) */
            float X = (float)x - camx - dx, r = H - 3.0f - 5.0f * hw_sin(0, 1, X / 37.0f + 1.0f) - 3.0f * hw_sin(0, 1, X / 17.0f + 2.0f) -
                                                2.5f * hw_sin(0, 1, X / 9.0f) + dy + camy - Y0;
            int y = ifloor(r), yb = ifloor(H + 2.0f + camy - Y0);
            if (y >= 0 && y < (int)FB_H)                   /* the edge: the sky's share of the pixel */
                g_fb[y * FB_W + x] = (uint8_t)(HL_OCC << 5 | (int)((r - (float)y) * 31.0f));
            if (y >= 1 && y <= (int)FB_H) {               /* the rim of light along it (the dawn's) */
                int lv = (int)((0.3f + 0.3f * e) * 24.0f * (1.0f - (r - (float)y)) + 0.5f);
                uint8_t *q = &g_fb[(y - 1) * FB_W + x];
                if (lv > (*q & 31))
                    *q = (uint8_t)(HL_DAWN << 5 | lv);
            }
            for (y = y + 1 < 0 ? 0 : y + 1; y < yb && y < (int)FB_H; y++)   /* (Dec 7: black, the rim reads them; the
                                                                          * faint warm body dithered to a speckle) */
                g_fb[y * FB_W + x] = (uint8_t)(HL_OCC << 5);
        }
    }
    /* storm, far: harsh sounds are heat lightning in a low cloud bank on the horizon */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        float lv, flash, x0;
        if (r->kind != HK_STORM)
            continue;
        lv = sat(r->lv * 6.0f);
        flash = lv * (0.6f + 0.4f * hw_rnd((float)(now / 90u % 100000u)));   /* (held: it keeps flickering) */
        x0 = r->x0 + (float)r->nth * 47.0f;
        HW_EACH(ev, k, 900) {
            float f = 1.0f - (float)(now - ev->w) / 150.0f * 0.69f;   /* (exp(-age / 150), near enough) */
            flash = f > flash ? f : flash;
        }
        hw.flash = flash * r->a > hw.flash ? flash * r->a : hw.flash;
        for (q = 0; q < 12u; q++) {
            float rr = 7.0f + hw_rnd((float)q + 3.0f) * 8.0f, t1 = (float)(now % 1600000u) / 1600.0f * (float)(1u + q % 3u),
                  cx = (float)q * 23.0f + hw_rnd((float)q) * 16.0f + t1, cy = H - 1.0f - rr * 0.2f,
                  fl = 0.35f + 0.65f * hw_rnd((float)q + (float)(now / 80u % 1000u));
            cx = cx - 280.0f * (float)ifloor(cx / 280.0f) - 20.0f + x0;
            hw_occ();
            g_ellipse(cx, cy, rr * 1.8f, rr * 0.42f, 0.0f, 0.0f);
            g_layer(HLY(LY_STORM));
            g_mode(G_MAX);
            g_glow(cx, cy - rr * 0.5f, rr * 2.6f, AC(0.2f * flash * fl * r->a));   /* (the sky lit above it) */
            g_ellipse(cx, cy - rr * 0.05f, rr * 1.3f, rr * 0.25f, 0.0f, AC(0.35f * flash * fl * r->a));
            {
                float pts[18];
                int i;
                for (i = 0; i <= 8; i++) {
                    float an = 0.5f + (float)i / 16.0f;
                    pts[2 * i] = cx + rr * 1.8f * cos_turns(an);
                    pts[2 * i + 1] = cy - rr * 0.42f * absf(sin_turns(an));
                }
                g_poly(pts, 9, 0, 0.5f, AC(0.6f * (0.15f + 0.45f * lv) * r->a));
            }
        }
    }
    /* the horizon and the dark plain in perspective (its haze and gradient: hw_bg) */
    g_layer(HLY(LY_ATMO));
    g_mode(G_MAX);
    g_rect(-10.0f, H, 260.0f, 0.5f, AC(0.3f));
    for (q = 0; q <= 12u; q++)
        g_line(120.0f, H, 120.0f + ((float)q - 6.0f) * 44.0f, Y1, 0.6f, AC(0.13f));
    for (q = 1; q < 7u; q++) {
        float t = (float)q / 7.0f, yy = H + t * t * sqrtfx(sqrtfx(t)) * (Y1 - H);   /* (pow(k / 7, 2.2), near enough) */
        g_line(-10.0f, yy, 250.0f, yy, 0.6f, AC(0.13f));
    }
    /* storm, near: each hit forks a bolt from the horizon down to the plain; loud passages drive dust across it */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        float lv = sat(r->lv * 6.0f), a = r->a, cb = H - 2.0f;
        if (r->kind != HK_STORM)
            continue;
        uint32_t bw[10], nb = 0, b;
        HW_EACH(ev, k, 240) if (nb < 8u) bw[nb++] = ev->w;
        if (lv > 0.12f) {                                  /* held: more bolts, every ~300 ms, as loud as it is */
            uint32_t w0 = now - now % 500u, wq;            /* (Dec 2: fewer, about one a second at full level) */
            for (wq = w0 - 500u; wq <= w0; wq += 500u)
                if (hw_rnd((float)(wq / 500u % 100000u) * 0.37f) < 0.1f + 0.35f * lv)
                    bw[nb++] = wq + (uint32_t)(hw_rnd((float)(wq / 500u % 100000u) + 0.5f) * 200.0f);
        }
        for (b = 0; b < nb; b++) {
            float age = (float)(now - bw[b]), f, sd, x, gy, px, py, bp[14];
            int i;
            if (bw[b] > now || age > 240.0f)
                continue;
            f = 1.0f - age / 240.0f;
            sd = (float)(bw[b] % 9973u);
            x = 24.0f + hw_rnd(sd) * 192.0f + r->x0;
            gy = H + 5.0f + hw_rnd(sd + 1.0f) * dep * 0.35f;
            bp[0] = x;
            bp[1] = cb;
            px = x;
            py = cb;
            for (i = 1; i <= 6; i++) {
                px = x + (hw_rnd(sd + (float)i * 7.0f) - 0.5f) * 14.0f * ((float)i / 6.0f);
                py = cb + (gy - cb) * (float)i / 6.0f;
                bp[2 * i] = px;
                bp[2 * i + 1] = py;
            }
            g_layer(age < 60.0f ? HL_N : HLY(LY_STORM));
            g_poly(bp, 7, 0, age < 60.0f ? 1.3f : 0.8f, (age < 60.0f ? 1.0f : AL(1.0f)) * a * f);
            g_line(bp[4], bp[5], bp[4] + (hw_rnd(sd + 50.0f) - 0.5f) * 22.0f, bp[5] + 7.0f, 0.8f, AL(a * f));
            g_layer(HLY(LY_STORM));
            g_ellipse(px, py, 10.0f * f + 3.0f, 2.0f * f + 0.6f, 0.0f, AC(0.35f * f * a));
            g_glow(x, cb, 14.0f, AC(0.4f * f * a));
        }
        if (lv > 0.08f) {
            g_layer(HLY(LY_STORM));
            for (q = 0; q < 14u; q++) {
                float t = (float)q / 14.0f, yy = H + 3.0f + t * sqrtfx(t) * dep * 0.8f, len = 8.0f + lv * 28.0f,
                      x = (float)(now % 100000u) * 0.04f * (float)(1u + q % 3u) + (float)q * 41.0f + (float)r->nth * 17.0f;
                x = x - (260.0f + len) * (float)ifloor(x / (260.0f + len)) - len + r->x0;
                g_line(x, yy, x + len, yy, 0.6f, AC(0.6f * a * lv * 0.35f * (1.0f - (float)q / 18.0f)));
            }
        }
    }
    /* ground: every drum leaves its own mark, sized by how hard it was hit; chords throw up shards of light */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        float a = r->a;
        if (r->kind == HK_DRUM) {
            float shimmer = 0.0f;
            static const float SPAN[5] = {0, 0, 160, 420, 1200};
            g_layer(HLY(LY_GROUND));
            HW_EACH(ev, k, 1400) {
                uint32_t lane = ev->lane;
                float g = (float)ev->g / 100.0f, t = (float)(now - ev->w), span, p, cx, size, y, rx;
                g = g > 1.6f ? 1.6f : g < 0.2f ? 0.2f : g;
                if (lane >= 2u && lane <= 4u) {
                    if (t < SPAN[lane]) {
                        float s = (1.0f - t / SPAN[lane]) * (lane == 4u ? 1.0f : 0.5f) * g;
                        shimmer = s > shimmer ? s : shimmer;
                    }
                    continue;
                }
                span = lane == 0u ? 900.0f : 700.0f;
                if (t > span)
                    continue;
                p = 1.0f - t / span;
                p *= sqrtfx(p);
                cx = (lane == 5u ? 84.0f : lane == 6u ? 156.0f : 120.0f) + r->x0 + (r->nth == 1u ? -34.0f : r->nth == 2u ? 34.0f : 0.0f);
                size = lane == 0u ? 22.0f : lane == 7u ? 9.0f : lane == 1u ? 12.0f : 10.0f;
                y = H + 5.0f + p * dep * (lane == 0u ? 0.55f : 0.45f);
                rx = (3.0f + size * p) * g;
                g_layer(t < 45.0f ? HL_N : HLY(LY_GROUND));
                g_ellipse(cx, y, rx, rx * 0.2f > 0.4f ? rx * 0.2f : 0.4f, t < 45.0f ? 1.5f : 0.5f + p * 0.7f,
                          (t < 45.0f ? 1.0f : AC(1.0f)) * a * p * (lane == 0u ? 0.9f : 0.75f));
                if (t < 80.0f)
                    g_glow(cx, y, rx * 1.1f, AC(0.15f * a * p));
            }
            if (shimmer > 0.0f) {
                g_layer(HLY(LY_GROUND));
                g_rect(-10.0f, H - 6.0f, 260.0f, 8.0f, AC(0.08f * shimmer * a));
                g_rect(-10.0f, H - 0.5f, 260.0f, 1.2f, AL(0.5f * shimmer * a));
            }
            continue;
        }
        if (r->kind != HK_GROUND)
            continue;
        HW_EACH(ev, k, 1000) {
            float age = (float)(now - ev->w) / 1000.0f, f = (1.0f - age) * sqrtfx(1.0f - age),
                  x = 16.0f + sat(((float)ev->m - 36.0f) / 48.0f) * 208.0f + r->x0, top = Y0 + 8.0f + (1.0f - f) * 30.0f,
                  w = 2.0f + 3.0f * f, c4[8] = {x - w / 2.0f, H, x - 0.4f, top, x + 0.4f, top, x + w / 2.0f, H};
            g_layer(HLY(LY_GROUND));
            g_fillv(c4, 4, top, 0.0f, H, AL(f * a));
            g_layer(HL_N);
            g_rect(x - 8.0f * f, H - 0.5f, 16.0f * f, 1.4f, 0.5f * f * a);
        }
    }
    /* underground: the bass's real waveform is the cliff edge; its last shapes sink below it as strata */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 5.0f), a = r->a, y0 = Y1 - 22.0f, amp, pts[HW_NST], line[2 * HW_NST];
        int j, live = r->lv > 0.012f && hw_live(k);
        if (r->kind != HK_UNDER)
            continue;
        if (live)
            hw_wave(k, pts, HW_NST, 187);
        if (!r->nth) {
            if (hw.st_k != k + 1u) {
                hw.st_k = (uint8_t)(k + 1u);
                hw.stn = 0;
            }
            if (live && now - hw.snap > 90u) {             /* a snapshot: the newest stratum */
                for (j = 4; j > 0; j--)
                    memcpy(hw.st[j], hw.st[j - 1], HW_NST);
                for (j = 0; j < HW_NST; j++)
                    hw.st[0][j] = (int8_t)(pts[j] * 100.0f);
                hw.stn = (uint8_t)(hw.stn < 5u ? hw.stn + 1u : 5u);
                hw.snap = now;
            }
            if (!live)                                     /* between notes the edge keeps its last shape, low */
                for (j = 0; j < HW_NST; j++)
                    pts[j] = hw.stn ? (float)hw.st[0][j] / 100.0f : 0.0f;
        } else if (!live) {
            for (j = 0; j < HW_NST; j++)
                pts[j] = 0.0f;
        }
        amp = 3.0f + lv * 14.0f;
        for (j = 0; j < HW_NST; j++)
            line[2 * j] = -12.0f + (float)j * (264.0f / 119.0f) + r->x0;   /* (past both edges: the camera
                                                                             * drifts) */
        g_layer(HLY(LY_UNDER));
        if (r->nth) {                                      /* a second bass: a ridge line above the first cliff */
            float yr = y0 - 14.0f * (float)r->nth;
            for (j = 0; j < HW_NST; j++)
                line[2 * j + 1] = yr - pts[j] * amp * 0.7f;
            g_mode(G_MAX);
            g_poly(line, HW_NST, 0, 0.8f + lv * 1.2f, (lv > 0.55f ? AL(1.0f) : AC(1.0f)) * a);
            continue;
        }
        hw_occ();                                          /* the cliff: black rock, opaque (Dec 7: its brown gradient
                                                            * dithered to stripes); its edge and strata light it */
        for (j = 1; j < HW_NST; j++) {
            float xa = line[2 * j - 2], xb = line[2 * j], ya = y0 - pts[j - 1] * amp, yb = y0 - pts[j] * amp,
                  c4[8] = {xa, ya, xb, yb, xb, Y1 + 1.0f, xa, Y1 + 1.0f};
            g_fillv(c4, 4, y0 - amp, 1.0f, Y1, 1.0f);
        }
        g_layer(HLY(LY_UNDER));
        g_mode(G_MAX);
        for (q = 0; q < hw.stn; q++) {
            for (j = 0; j < HW_NST; j++)
                line[2 * j + 1] = y0 + 4.0f + (float)q * 3.6f - (float)hw.st[q][j] / 100.0f * amp * 0.55f;
            g_poly(line, HW_NST, 0, 0.6f, AC(0.32f * (1.0f - (float)q / 5.0f) * a));
        }
        for (j = 0; j < HW_NST; j++)
            line[2 * j + 1] = y0 - pts[j] * amp;
        g_poly(line, HW_NST, 0, 1.2f + lv * 1.6f, (lv > 0.55f ? 1.0f : AL(1.0f)) * a);
    }
    g_origin(0, 0);
#endif
#endif
}

/* the rows' own colour: the sky's gradient (night .. the cold dawn), the warm horizon, the storm's wash, the plain's
 * gradient, the horizon's haze */
static void hw_bg(void)
{
    uint32_t y;
    float H = hw.H, e = hw.e, fl = hw.flash;
    for (y = 0; y < HW_ROWS; y++) {
        float Y = (float)y + HW_Y0 + 0.5f, r, g, b, t, u, a;
        if (Y < H) {
            t = (Y - HW_Y0) / (H - HW_Y0);
            if (t < 0.6f) {
                u = t / 0.6f;
                r = (2.0f + 4.0f * e) * u;
                g = 2.0f * e + (8.0f + 4.0f * e) * u;
                b = 6.0f * e + (6.0f + 6.0f * e) * u;
            } else {
                u = (t - 0.6f) / 0.4f;
                r = 2.0f + 4.0f * e + 26.0f * e * u;
                g = 8.0f + 6.0f * e + 10.0f * e * u;
                b = 6.0f + 12.0f * e - 2.0f * e * u;
            }
            if (Y > H - 70.0f) {
                u = (Y - (H - 70.0f)) / 70.0f;
                a = u < 0.6f ? 0.07f * e * u / 0.6f : 0.07f * e + 0.15f * e * (u - 0.6f) / 0.4f;
                r += (255.0f - r) * a;
                g += (165.0f - g) * a;
                b += (100.0f - b) * a;
            }
            a = 0.12f * fl * t;
            r += (201.0f - r) * a;
            g += (160.0f - g) * a;
            b += (255.0f - b) * a;
        } else {
            t = 1.0f - (Y - H) / (HW_Y1 - H);
            r = 3.0f * t;
            g = 10.0f * t;
            b = 7.0f * t;
        }
        if (Y > H - 22.0f && Y < H + 16.0f) {
            u = (Y - (H - 22.0f)) / 38.0f;
            a = u < 0.6f ? 0.09f * u / 0.6f : 0.09f * (1.0f - u) / 0.4f;
            r += (125.0f - r) * a;
            g += (255.0f - g) * a;
            b += (176.0f - b) * a;
        }
        r = g = b = 0.0f;                                  /* (Dec 1: the rich black of the prototype's screen; the
                                                            * gradients, dithered on this panel, read as murk) */
        HW_BG[y * 3u] = (uint8_t)(r > 255.0f ? 255.0f : r);
        HW_BG[y * 3u + 1u] = (uint8_t)(g > 255.0f ? 255.0f : g);
        HW_BG[y * 3u + 2u] = (uint8_t)(b > 255.0f ? 255.0f : b);
    }
}

/* (Dec 16: OCT's bank box flickered over the world) rows of the world to the screen, except where the bank box
 * is: there only the columns either side of it go, row by row, so the box (sent once) stays whole */
#if BOARD_SMK37                                            /* (either box: its own, the bank's) */
static void smk_box_at(int32_t *r);
static void ow_world_blit(const uint16_t *o, uint32_t y0, uint32_t rows)
{
    int32_t q[4];
    uint32_t y;
    smk_box_at(q);
    for (y = 0; y < rows; y++) {
        const uint16_t *r = o + y * FB_W;
        uint32_t n = 1, x = (uint32_t)(q[0] + q[2]);
        if (y0 + y < (uint32_t)q[1] || y0 + y >= (uint32_t)(q[1] + q[3])) {   /* (as many rows clear of it as follow) */
            while (y + n < rows && (y0 + y + n < (uint32_t)q[1] || y0 + y + n >= (uint32_t)(q[1] + q[3])))
                n++;
            lcd_blit(0, y0 + y, FB_W, n, r);
            y += n - 1u;
            continue;
        }
        if (q[0])
            lcd_blit(0, y0 + y, (uint32_t)q[0], 1, r);
        if (x < FB_W)
            lcd_blit(x, y0 + y, FB_W - x, 1, r + x);
    }
}
#else
static void ow_world_blit(const uint16_t *o, uint32_t y0, uint32_t rows)
{
    uint32_t a, b, y;
    if (!ow.bank_t || y0 >= OW_BANK_Y + OW_BANK_H || y0 + rows <= OW_BANK_Y) {
        lcd_blit(0, y0, FB_W, rows, o);
        return;
    }
    a = y0 < OW_BANK_Y ? OW_BANK_Y : y0;                    /* the rows beside the box: a .. b - 1 */
    b = y0 + rows < OW_BANK_Y + OW_BANK_H ? y0 + rows : OW_BANK_Y + OW_BANK_H;
    if (a > y0)
        lcd_blit(0, y0, FB_W, a - y0, o);
    for (y = a; y < b; y++) {
        const uint16_t *r = o + (y - y0) * FB_W;
        lcd_blit(0, y, OW_BANK_X, 1, r);
        lcd_blit(OW_BANK_X + OW_BANK_W, y, FB_W - OW_BANK_X - OW_BANK_W, 1, r + OW_BANK_X + OW_BANK_W);
    }
    if (y0 + rows > b)
        lcd_blit(0, b, FB_W, y0 + rows - b, o + (b - y0) * FB_W);
}
#endif
/* the families' colours and their light for the worlds: the style's (LY_COL, LY_LIGHT), in 8 bits a channel */
#pragma push_macro("OW_RGB")
#undef OW_RGB
#define OW_RGB(r, g, b) {r, g, b}
static const uint8_t HW_FAM[2][LY_N][3] = {{STYLE_COLOURS}, {STYLE_COLOURS_LIGHT}}, HW_NEUT[2][3] = {{232, 236, 242}, {255, 255, 255}};
#pragma pop_macro("OW_RGB")
/* the frame to the screen: palette, the rows' colours, bloom, vignette (no grain: dust at this size); chunks of HW_CR rows, two in turn */
static void hw_present(void)
{
#ifdef STYLE_LOOK
    pc_show();
#else
    const uint8_t *fb = (const uint8_t *)(const void *)cv_px;
    uint8_t *bl = HW_BL;
    uint32_t c, i, x, y, r0, rows, bw = ow_bw;
    int16_t brow[HW_BW * 3];
    for (c = 0; c < 256u; c++) {                           /* each layer: black, its colour (24), its light (28), white */
        uint32_t fam = c >> 5;
        const uint8_t *L = fam && fam < HL_OCC ? HW_FAM[0][fam - 1u] : HW_NEUT[0], *W = fam && fam < HL_OCC ? HW_FAM[1][fam - 1u] : HW_NEUT[1];
        int32_t v = (int32_t)(c & 31u);
        for (i = 0; i < 3u; i++)
            HW_PAL(c)[i] = (uint8_t)(fam == HL_OCC ? 0          /* (the dark: none of its own) */
                                   : v <= 18 ? L[i] * v / 18     /* (brighter than the prototype's alpha: the
                                                                 * LCD shows dark colours grey) */
                                   : v <= 24 ? L[i]
                                   : v <= 28 ? L[i] + (W[i] - L[i]) * (v - 24) / 4
                                             : W[i] + (255 - W[i]) * (v - 28) / 3);
    }
    for (i = 0; i < 360u; i++) {                           /* the vignette by distance squared / 64 from (120, 96) */
        float d = sqrtfx((float)(i * 64u + 32u));
        HW_VIG[i] = (uint8_t)(255.0f * (1.0f - 0.55f * sat((d - 60.0f) / 110.0f)));
    }
    hw_bg();
    for (y = 0; y < (uint32_t)HW_BH; y++)                  /* the bloom: a quarter-size copy .. */
        for (x = 0; x < (uint32_t)HW_BW; x++) {
            uint32_t s[3] = {0, 0, 0}, yy, xx;
            for (yy = y * 4u; yy < y * 4u + 4u && yy < HW_ROWS; yy++)
                for (xx = x * 4u; xx < x * 4u + 4u; xx++) {
                    const uint8_t *p = HW_PAL(fb[yy * FB_W + xx]);
                    s[0] += p[0];
                    s[1] += p[1];
                    s[2] += p[2];
                }
            for (i = 0; i < 3u; i++)
                bl[(y * HW_BW + x) * 3u + i] = (uint8_t)(s[i] >> 4);
        }
    for (c = 0; c < 3u; c++) {                             /* .. blurred three times ([1 2 1] across, then down) */
        for (y = 0; y < (uint32_t)HW_BH; y++)
            for (i = 0; i < 3u; i++) {
                uint8_t *p = bl + y * HW_BW * 3u + i;
                uint32_t prev = p[0], cur;
                for (x = 0; x < (uint32_t)HW_BW; x++) {
                    uint32_t nx = x + 1u < (uint32_t)HW_BW ? p[(x + 1u) * 3u] : p[x * 3u];
                    cur = p[x * 3u];
                    p[x * 3u] = (uint8_t)((prev + 2u * cur + nx) >> 2);
                    prev = cur;
                }
            }
        for (x = 0; x < (uint32_t)HW_BW; x++)
            for (i = 0; i < 3u; i++) {
                uint8_t *p = bl + x * 3u + i;
                uint32_t prev = p[0], cur, st = HW_BW * 3u;
                for (y = 0; y < (uint32_t)HW_BH; y++) {
                    uint32_t nx = y + 1u < (uint32_t)HW_BH ? p[(y + 1u) * st] : p[y * st];
                    cur = p[y * st];
                    p[y * st] = (uint8_t)((prev + 2u * cur + nx) >> 2);
                    prev = cur;
                }
            }
    }
    for (r0 = 0, c = 0; r0 < HW_ROWS; r0 += rows, c++) {
        uint16_t *o = HW_CH + (c & 1u) * HW_CR * FB_W;
        rows = HW_ROWS - r0 < HW_CR ? HW_ROWS - r0 : HW_CR;
        for (y = r0; y < r0 + rows; y++) {
            const uint8_t *bg = HW_BG + y * 3u, *row = fb + y * FB_W;
            int32_t dy = (int32_t)(y + HW_Y0) - 96, gy = (int32_t)y * 4 - 6, cy0, cy1, wy;
            uint16_t *out = o + (y - r0) * FB_W;
            gy = gy < 0 ? 0 : gy;
            cy0 = gy >> 4;
            wy = gy & 15;
            cy0 = cy0 > HW_BH - 1 ? HW_BH - 1 : cy0;
            cy1 = cy0 + 1 < HW_BH ? cy0 + 1 : cy0;
            for (x = 0; x < (uint32_t)HW_BW * 3u; x++)    /* the bloom's row: its two rows lerped (x 16) */
                brow[x] = (int16_t)(bl[cy0 * HW_BW * 3 + (int32_t)x] * (16 - wy) + bl[cy1 * HW_BW * 3 + (int32_t)x] * wy);
            for (x = 0; x < FB_W; x++) {
                uint32_t pv = row[x];
                const uint8_t *p = HW_PAL(pv);
                int32_t gx = (int32_t)x * 4 - 6, cx0, cx1, wx, ch[3], d2, f;
                const int16_t *b0, *b1;
                gx = gx < 0 ? 0 : gx;
                cx0 = gx >> 4;
                wx = gx & 15;
                cx0 = cx0 > HW_BW - 1 ? HW_BW - 1 : cx0;
                cx1 = cx0 + 1 < HW_BW ? cx0 + 1 : cx0;
                b0 = brow + cx0 * 3;
                b1 = brow + cx1 * 3;
                d2 = ((int32_t)x - 120) * ((int32_t)x - 120) + dy * dy;
                f = HW_VIG[(d2 >> 6) < 359 ? d2 >> 6 : 359];
                for (i = 0; i < 3u; i++) {
                    int32_t bm = (b0[i] * (16 - wx) + b1[i] * wx) * 5 >> 10,
                            v = (pv >> 5 == HL_OCC ? bg[i] * (int32_t)(pv & 31u) / 31 : bg[i]) + p[i] + bm;
                    v = v > 255 ? 255 : v;
                    ch[i] = (v * f) >> 8;
                }
                if (bw) {                                  /* (B & W: the brightest of the three, dithered to 32 greys) */
                    static const uint8_t BY[16] = {0, 4, 1, 5, 6, 2, 7, 3, 1, 5, 0, 4, 7, 3, 6, 2};   /* (below, halved) */
                    int32_t m = ch[0] > ch[1] ? ch[0] : ch[1];
                    m = ch[2] > m ? ch[2] : m;
                    m = m < 8 ? 0 : (m + BY[(y & 3u) * 4u + (x & 3u)]) >> 3;
                    m = m > 31 ? 31 : m;
                    out[x] = swap16((uint16_t)(m << 11 | m << 6 | m >> 4 << 5 | m));
                } else {                                   /* a 4 x 4 ordered dither: dark gradients without steps */
                    static const uint8_t BY[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
                    int32_t d = BY[(y & 3u) * 4u + (x & 3u)], r5, g6, b5;
                    if (ch[0] + ch[1] + ch[2] < 24)        /* near black: black (no dither specks in the night) */
                        ch[0] = ch[1] = ch[2] = 0;
                    r5 = (ch[0] + d / 2) >> 3;
                    g6 = (ch[1] + d / 4) >> 2;
                    b5 = (ch[2] + d / 2) >> 3;
                    r5 = r5 > 31 ? 31 : r5;
                    g6 = g6 > 63 ? 63 : g6;
                    b5 = b5 > 31 ? 31 : b5;
                    out[x] = swap16((uint16_t)(r5 << 11 | g6 << 5 | b5));
                }
            }
        }
        ow_world_blit(o, HW_Y0 + r0, rows);
        OW_LOOP_POLL();                                    /* (the MASTER pot, the keys' pressure: felucca.c) */
    }
#endif
}


/* the top bar (the prototype's topBar on HOME): the song's title, the tempo and bar, the play state */
static int ow_sv_said(void);
static void hw_top(void)
{
    char tb[32], ti[40], nm[24], nm2[24];
    int32_t sx = 6, batt;
    uint32_t bar = song.playing ? TSEL->seq_idx / 16u % (ow_nbars() ? ow_nbars() : 1u) + 1u : 1u, rec = song.rec != 0u || ow.srec, sig, sl;
    char snow[24], snext[24];
    int songs = song.playing && ow_song_status(snow, snext);   /* (Dec 16) a song playing: where it is, what comes (stopped:
                                                            * its name and tempo; PERFORM says where PLAY starts) */
    uint32_t tl = songs && arr_song() && !ar.loop ? ar_done() * 4u + (TSEL->seq_idx % 16u) / 4u + 1u : 0u;   /* (round 2:
                                                            * the timeline strip, a beat at a time) */
    if (ow_mute_on())                                      /* (round 2: hold HOME shows now / next large itself) */
        songs = 0;
    int32_t sw, tw, x, said = 0;
    fmt_int(tb, song.g[G_BPM]);
    str_cpy(tb + str_len(tb), " \xb7 ", 4);
    fmt_int(tb + str_len(tb), (int32_t)bar);
    str_cpy(tb + str_len(tb), "/", 2);
    fmt_int(tb + str_len(tb), (int32_t)ow_nbars());
    if (song.octave) {                                     /* the keys shifted: OCT+1 .. (Felucca's header showed it) */
        char o[32];
        str_cpy(o, song.octave > 0 ? "OCT+" : "OCT", sizeof o);
        fmt_int(o + str_len(o), song.octave);
        str_cpy(o + str_len(o), "  ", 3);
        str_cpy(o + str_len(o), tb, sizeof o - str_len(o));
        str_cpy(tb, o, sizeof tb);
    }
    if (songs)                                             /* (Dec 16) CHORUS 2/3 .. OUTRO IN 6 */
        str_cpy(tb, snext, sizeof tb);
    else if (arr_has()) {                                  /* (Dec 16, later) a song with rows: what PLAY plays, first */
        char o[32];
        str_cpy(o, arr.mode == ARR_SEQ ? "SEQ  " : "SONG  ", sizeof o);
        str_cpy(o + str_len(o), tb, sizeof o - str_len(o));
        str_cpy(tb, o, sizeof tb);
    }
    if (ui.msg_t && (ow_sv_said() || op.pg == OP_CHORD || !(ow_pg_on() && !ow_seq_on() && !ow_save_on() && !ow_glo_on() && !ow_fx_on() && !ow_mute_on() && !ow_rec_on())))
        str_cpy(ti, ui.msg, sizeof ti), said = 1;          /* (a message, where no page's caption line shows it; what
                                                            * SAVE did: always, HOME has no such line) */
    else if (songs)
        str_cpy(ti, snow, sizeof ti);
    else {
        sl = proj_cur_slot();
        ti[0] = 0;
        if (sl < OW_NSONG) {
            ow_slot_label(ti, sl);
            str_cpy(ti + str_len(ti), " ", 2);
        }
        project_cur_name(nm);
        str_cpy(ti + str_len(ti), nm[0] ? nm : "NEW SONG", sizeof ti - str_len(ti));
    }
    sound_name(TSEL, nm2);
    if (said && (text_w(&AF_S, ti) > 44 ? text_w(&AF_S, ti) : 44) + text_w(&AF_S, tb) +
                (op.pg != OP_HOME ? text_w(&AF_S, nm2) + 28 : 6) > 186)
        tb[0] = 0;                                         /* (Dec 26: a message with no room beside the tempo was not shown at
                                                            * all: it has the tempo's place while it is up) */
    batt = usb.config && !usb.suspended ? 4 : batt_level();
    sig = str_hash(str_hash(str_hash(7u + (uint32_t)batt * 101u + (uint32_t)ui.msg_t / 255u, tb), ti), op.pg == OP_HOME ? "" : nm2) ^
          (song.playing * 3u + rec * 5u + (uint32_t)ow.srec * 7u + (op.pg == OP_HOME) * 11u + song.sel * 13u) * 2654435761u;
    sig = sig * 31u + tl;
    if (!ui.force && sig == hw.sig_top)
        return;
    hw.sig_top = sig;
    cv_begin(240, HW_Y0, HW_BAR);
    sw = ow.srec ? 18 : 8;
    tw = text_w(&AF_S, tb);
    if (ow.srec) {                                         /* step recording: the dot and S */
        ow_disk(226, 9, 4, OW_REC);
        cv_text(230, 2, &AF_S, "S", OW_REC);
    } else if (rec)
        ow_disk(231, 9, 4, OW_REC);
    else if (song.playing) {
        int32_t i;
        for (i = 0; i < 9; i++)                            /* play: a triangle */
            cv_rect(228, 5 + i, 1 + (i < 5 ? i : 8 - i) * 7 / 4, 1, OW_GREEN);
    } else
        cv_rect(228, 6, 7, 7, HW_DIMT);
    x = 231 - sw;
    if (batt <= 1) {                                       /* the battery, only when it runs low */
        x -= 16;
        cv_frame(x + 2, 5, 11, 8, batt ? OW_YELLOW : OW_REC);
        cv_rect(x + 13, 7, 2, 4, batt ? OW_YELLOW : OW_REC);
        cv_rect(x + 4, 7, batt ? 3 : 1, 4, batt ? OW_YELLOW : OW_REC);
    }
    cv_text_r(x, 2, &AF_S, tb, HW_PHOS, HW_BAR);
    if (op.pg != OP_HOME) {                                /* a track page: the track's zone (its number, its sound) */
#ifndef STYLE_LOOK
        uint32_t l = ow_layer(ow_trk_cat(TSEL));
#endif
        char b[2] = {(char)('1' + song.sel), 0};
        int32_t nw = text_w(&AF_S, nm2), zw;
#ifdef STYLE_LOOK
        nw = nw < 218 - tw - 30 - PG_BKW ? nw : 218 - tw - 30 - PG_BKW;
#else
        nw = nw < 218 - tw - 30 ? nw : 218 - tw - 30;
#endif
        {                                                  /* (a message beside it: the name gives way) */
#ifdef STYLE_LOOK
            int32_t room = 174 - PG_BKW - text_w(&AF_S, ti);   /* (its bank's square) */
#else
            int32_t room = 180 - text_w(&AF_S, ti);
#endif
            if (said && nw > room)
                nw = room > 40 ? room : 40;
        }
        zw = nw + 22;
#ifdef STYLE_LOOK
        zw += 6 + PG_BKW;
        cv_rect(0, 0, zw, HW_Y0, OW_BLACK);
        cv_rect(0, 0, 18, HW_Y0, pg_trk(song.sel));
        cv_free_text(9 - text_w(&AF_S, b) / 2, 2, &AF_S, b, pg_on(song.sel), pg_trk(song.sel), 18);
        cv_free_text(24 + PG_BKW, 2, &AF_S, nm2, OW_FULL, OW_BLACK, nw);
        if (PG_BKW) cv_rect(24, 5, 8, 8, pg_bank(ow_trk_cat(TSEL)));   /* its sound bank's colour */
#else
        cv_rect(0, 0, zw, HW_Y0, LY_BG[l]);
        cv_text(5, 2, &AF_S, b, LY_COL[l]);
        cv_free_text(15, 2, &AF_S, nm2, LY_LIGHT[l], LY_BG[l], nw);
#endif
        sx = zw + 6;
    }
    if (x - tw - sx - 6 >= 44)
        cv_free_text(sx, 2, &AF_S, ti, HW_WHITE, HW_BAR, x - tw - sx - 6);
    if (tl)                                                /* (round 2) the song so far, along the bar's foot */
        ow_song_strip(0, HW_Y0 - 2, 240, 2);
    cv_blit(0, 0);
}

/* the track strip above the knobs: the four tracks (dim when muted, M / S), the selected sound's name, its badges */
static void hw_strip(void)
{
    const track_t *t = TSEL;
    uint32_t i, now = fm1_ms, sig = 5381u, n = 0, l = ow_layer(ow_trk_cat(t)), shrt;
    char nm[24];
    struct { const char *lb; char sh[5]; uint16_t col; uint8_t fill; } bs[4];
    int32_t bx = 238, pos[4], w[4], sum = 0, nx = 58, right;
    sound_name(t, nm);
    if (t->p[P_SLCR]) {
        bs[n].lb = N_SLCR[t->p[P_SLCR] % (int32_t)(sizeof N_SLCR / sizeof N_SLCR[0])];
        str_cpy(bs[n].sh, bs[n].lb, 5);
        bs[n].col = bend_off ? HW_DIMT : OW_YELLOW;        /* (Dec 26: off by PERFORM's key: an empty badge) */
        bs[n++].fill = !bend_off;
    }
    if ((ow_hold >> song.sel) & 1u) {
        bs[n].lb = "HOLD";
        str_cpy(bs[n].sh, "HLD", 5);
        bs[n].col = OW_GREEN;
        bs[n++].fill = 0;
    }
    if (t->p[P_AMODE]) {
        bs[n].lb = "ARP";
        str_cpy(bs[n].sh, "ARP", 5);
        bs[n].col = LY_COL[LY_SKY];
        bs[n++].fill = 0;
    }
    if (t->p[P_CHRD]) {
        bs[n].lb = "CHORD";
        str_cpy(bs[n].sh, "CHD", 5);
        bs[n].col = OW_GR(0xc9, 0xd1, 0xdb);
        bs[n++].fill = 0;
    }
    for (i = 0; i < n; i++)
        sum += ow_text_sp_w(&AF_S, bs[i].lb, 1) + 10 + 3;
    shrt = sum > 110;
    for (i = 0; i < n; i++) {
        w[i] = ow_text_sp_w(&AF_S, shrt ? bs[i].sh : bs[i].lb, 1) + 10;
        bx -= w[i];
        pos[i] = bx;
        bx -= 3;
        sig = str_hash(sig, shrt ? bs[i].sh : bs[i].lb);
    }
    for (i = 0; i < NTRK; i++) {
        uint32_t on = hw.act[i] && now - (hw.act[i] & ~1u) < 110u;
        sig = sig * 33u + (on | ((ow_quiet >> i) & 1u) << 1 | (i == song.sel) << 2 | ow_layer(ow_trk_cat(&trk[i])) << 3);
    }
    sig = str_hash(sig, nm) ^ (uint32_t)ow.solo * 977u ^ (uint32_t)bend_off * 7717u;
    if (!ui.force && sig == hw.sig_strip)
        return;
    hw.sig_strip = sig;
    cv_begin(240, 22, HW_BAR);
    for (i = 0; i < NTRK; i++) {
        uint32_t li = ow_layer(ow_trk_cat(&trk[i])), a = !((ow_quiet >> i) & 1u), sel = i == song.sel,
                 on = hw.act[i] && now - (hw.act[i] & ~1u) < 110u;
        int32_t x = 3 + (int32_t)i * 13;
        char b[2] = {(char)('1' + i), 0};
        if (sel) {
            cv_rect(x, 3, 12, 16, LY_BG[li]);
            cv_frame(x, 3, 12, 16, LY_COL[li]);
        }
        ow_text_c(x, 12, 4, &AF_S, b, !a ? OW_GR(0x2a, 0x33, 0x3d) : on ? OW_FULL : sel ? LY_LIGHT[li] : LY_DIM[li]);
        if (((ow.solo >> i) & 1u) || (!a && !ow.solo))
            cv_rect(x + 2, 19, 8, 2, ((ow.solo >> i) & 1u) ? OW_GREEN : ow_bw ? OW_RGB(0x5a, 0x5a, 0x5a) : OW_MUTE);
    }
    right = 240;
    for (i = 0; i < n; i++) {
        const char *s = shrt ? bs[i].sh : bs[i].lb;
        if (pos[i] < nx + 40)
            continue;
        if (bs[i].fill) {
            cv_rect(pos[i], 3, w[i], 15, bs[i].col);
            OW_ON(bs[i].col, ow_text_sp(pos[i] + 5, 4, &AF_S, s, HW_BAR, 1));
        } else {
            cv_frame(pos[i], 4, w[i], 14, bs[i].col);
            ow_text_sp(pos[i] + 5, 4, &AF_S, s, bs[i].col, 1);
        }
        right = pos[i];
    }
#ifdef STYLE_LOOK
    if (PG_BKW) cv_rect(nx, 7, 8, 8, pg_bank(ow_trk_cat(t)));          /* its sound bank's colour */
    nx += PG_BKW;
#endif
    cv_free_text(nx, 4, &AF_S, nm, LY_LIGHT[l], HW_BAR, right - nx - 6 > 40 ? right - nx - 6 : 40);
    cv_blit(0, HW_Y1);
}

/* (Dec 15: the song's WORLD OFF (hold SEQ,
 * KNOB 4; Dec 16, at first GLO > SCREEN > HOME VIEW), a
 * HOME without a world, for visual accessibility) the four tracks as large rows under the top bar, down to the
 * knob bar (no strip: each shown once): its number (white while it plays), its sound, its category and what is on
 * (HOLD ARP CHORD, the circuit), MUTE / SOLO or its VOLUME; the selected one framed */
static const char *ow_cat_name(uint32_t c);
static void hw_home_off(void)
{
#ifdef STYLE_LOOK
    if (ui.force || !hw.sig_strip || fm1_ms - hw.frame >= 45u) {
        hw.frame = fm1_ms;
        li_rows(ui.force || !hw.sig_strip);                /* (sig_strip 0: what lay over the rows went: all of them again) */
        hw.sig_strip = 1;
    }
#else
    uint32_t i, now = fm1_ms, sig = 7919u, c;
    char nm[NPART][24];
    for (i = 0; i < NTRK; i++) {
        const track_t *t = &trk[i];
        uint32_t on = hw.act[i] && now - (hw.act[i] & ~1u) < 110u;
        sound_name(t, nm[i]);
        sig = str_hash(sig, nm[i]) * 31u + (on | ((ow_quiet >> i) & 1u) << 1 | ((ow.solo >> i) & 1u) << 2 |
                                            (i == song.sel) << 3 | ((ow_hold >> i) & 1u) << 4 | (t->p[P_AMODE] != 0) << 5 |
                                            (t->p[P_CHRD] != 0) << 6 | (uint32_t)(t->p[P_SLCR] & 31) << 7 |
                                            (uint32_t)(t->p[P_LEVEL] & 255) << 12 | ow_trk_cat(t) << 20);
    }
    sig ^= (uint32_t)bend_off * 7717u;
    if (!ui.force && sig == hw.sig_strip)
        return;
    hw.sig_strip = sig;
    for (c = 0; c < 2u; c++) {                             /* two strips of two rows (the canvas: 124 rows at most) */
        cv_begin(240, 96, OW_BLACK);
        for (i = 2u * c; i < 2u * c + 2u; i++) {
            const track_t *t = &trk[i];
            uint32_t cat = ow_trk_cat(t), li = ow_layer(cat), q = (ow_quiet >> i) & 1u, solo = (ow.solo >> i) & 1u,
                     sel = i == song.sel, on = hw.act[i] && now - (hw.act[i] & ~1u) < 110u;
            int32_t y = (int32_t)(i - 2u * c) * 48 + 2, x, right = 230;
            uint16_t lt = q ? OW_GR(0x5a, 0x63, 0x6d) : LY_LIGHT[li], dm = q ? OW_GR(0x3a, 0x43, 0x4d) : LY_DIM[li];
            char b[2] = {(char)('1' + i), 0};
            const char *bd[4];
            uint32_t nb = 0, k;
            cv_rect(4, y, 232, 44, LY_BG[li]);
            if (sel) {
                cv_frame(4, y, 232, 44, LY_COL[li]);
                cv_frame(5, y + 1, 230, 42, LY_COL[li]);
            }
            {
                uint16_t sq = on ? OW_FULL : q ? OW_GR(0x2a, 0x33, 0x3d) : LY_COL[li];
                cv_rect(12, y + 10, 24, 24, sq);
                OW_ON(sq, ow_text_c(12, 24, y + 14, &AF_M, b, LY_BG[li]));
            }
            if (q || solo) {                               /* MUTE / SOLO, on the right */
                const char *m = solo ? "SOLO" : "MUTE";
                int32_t w = ow_text_sp_w(&AF_S, m, 1) + 10;
                right = 230 - w;
                uint16_t mc = ow_bw ? 0xFFFFu : solo ? OW_GREEN : OW_MUTE;
                cv_rect(right, y + 15, w, 15, mc);
                ow_text_sp_on(right + 5, y + 16, &AF_S, m, ow_bw ? 0u : OW_FULL, mc, 1);
                right -= 6;
            } else {                                       /* .. else its VOLUME */
                const param_desc_t *d = track_desc(t, P_LEVEL);
                int32_t span = d->max - d->min ? d->max - d->min : 1, w = 40 * (t->p[P_LEVEL] - d->min) / span;
                cv_rect(186, y + 19, 40, 6, OW_GR(0x1c, 0x22, 0x29));
                cv_rect(186, y + 19, w < 0 ? 0 : w > 40 ? 40 : w, 6, LY_COL[li]);
                right = 180;
            }
            cv_free_text(44, y + 5, &AF_M, nm[i], lt, LY_BG[li], right - 44);
            if (t->p[P_SLCR])                              /* (Dec 16: "CIRC" said nothing) the circuit's name */
                bd[nb++] = N_SLCR[t->p[P_SLCR] % (int32_t)(sizeof N_SLCR / sizeof N_SLCR[0])];
            if ((ow_hold >> i) & 1u)
                bd[nb++] = "HLD";
            if (t->p[P_AMODE])
                bd[nb++] = "ARP";
            if (t->p[P_CHRD])
                bd[nb++] = "CHD";
            x = 44 + ow_text_sp_w(&AF_S, ow_cat_name(cat), 1);
            ow_text_sp(44, y + 25, &AF_S, ow_cat_name(cat), dm, 1);
            for (k = 0; k < nb; k++) {                     /* what is on, after the category */
                int32_t w = ow_text_sp_w(&AF_S, bd[k], 1) + 6;
                x += 6;
                if (x + w > right)
                    break;
                if (k || !t->p[P_SLCR] || !bend_off)       /* (Dec 26: a circuit switched off in PERFORM: no box) */
                    cv_frame(x, y + 24, w, 14, dm);
                ow_text_sp(x + 3, y + 25, &AF_S, bd[k], dm, 1);
                x += w;
            }
        }
        cv_blit(0, (uint32_t)(HW_Y0 + 96 * (int32_t)c));
    }
#endif
}

static void hw_home(void)                                  /* HOME: the world (~15 frames a second), top bar, strip */
{
    hw_poll();
    if (OW_HOMEOFF()) {                                    /* (WORLD OFF: the track rows) */
        hw_top();
        hw_home_off();
        ui.head_sig = 0;
        return;
    }
    if (ui.force || fm1_ms - hw.frame >= 90u) {            /* a steady ~11 frames a second (sending a world takes
                                                            * ~54 ms at 12 MHz): even steps, no stutter */
        hw.frame = fm1_ms - hw.frame < 180u ? hw.frame + 90u : fm1_ms;
        hw_world();
        hw_present();
    }
    hw_top();
    hw_strip();
    ui.head_sig = 0;                                       /* (Felucca's header: drawn again when another view shows it) */
}

/* ------------------------------------------- the track pages: the prototype's pictures --- */
/* ENV (AMP, FILTER ENV), FX, LFO, ARP and EDIT drawn as the prototype draws them (draw(): SOUND, FX,
 * LFO, ARP, EDIT), on the same frame and renderer as HOME: its top bar (the track's zone), the picture (rows 18 ..
 * 188), a line under it (the page's name, a caption; a message while one shows), the knob bar */
static const char *ow_cat_name(uint32_t c);
static int hw_fb_page(void)
{
    return op.pg == OP_ENV || op.pg == OP_AMP || op.pg == OP_FENV || op.pg == OP_FX || op.pg == OP_LFO ||
           op.pg == OP_LFO2 || op.pg == OP_NOTES || op.pg == OP_DFX || op.pg == OP_ARP || op.pg == OP_EDIT;
}
/* the envelope's times (s) and sustain: the analog voice's own (with the knobs' offsets), else ATTACK / RELEASE */
static void hw_adsr(const track_t *t, float *A, float *D, float *S, float *R)
{
    if (ow_sy_param(t, P_E4)) {
        ow_own_t o;
        ow_own(t, &o);
        if (op.pg == OP_FENV) {
            *A = o.fA * sy_fexp2((float)t->p[DP_FATK] * (1.0f / 16.0f));
            *D = o.fD * sy_fexp2((float)t->p[DP_FDEC] * (1.0f / 16.0f));
            *S = o.fS + (float)t->p[DP_FSUS] * (1.0f / 64.0f);
        } else {
            *A = o.A * sy_fexp2((float)t->p[P_E4] * (1.0f / 16.0f));
            *D = o.D * sy_fexp2((float)t->p[DP_ADEC] * (1.0f / 16.0f));
            *S = o.S + (float)t->p[DP_ASUS] * (1.0f / 64.0f);
        }
        *R = o.R * sy_fexp2((float)t->p[P_E5] * (1.0f / 16.0f));
    } else if (ow_amp_env(t)) {                            /* (Dec 20) the five, MONO: AMP ENV the host's A D S R, FILTER
                                                            * ENV the filter's (FMINI: its contour, no release) */
        static const uint8_t AMP[4] = {P_ATK, P_DEC, P_SUS, P_REL}, FLT[4] = {P_FM1_ATK, P_FM1_DEC, P_FM1_SUS, P_FM1_REL};
        const uint8_t *id = op.pg == OP_FENV && ow_uni(t) != UE_JU ? FLT : AMP;   /* (JUNO: its one envelope) */
        if (op.pg == OP_FENV && ow_uni(t) == UE_FM) {
            float q[3];
            uint32_t k;
            for (k = 0; k < 3u; k++) {
                const param_desc_t *d = track_desc(t, P_E3 + k);
                q[k] = (float)(t->p[P_E3 + k] - d->min) / (float)(d->max - d->min ? d->max - d->min : 1);
            }
            *A = q[0] * q[0] * 3.0f;
            *D = q[1] * q[1] * 3.0f;
            *S = q[2];
            *R = 0.05f;
        } else {
            *A = (float)TIME_MS_X10[t->p[id[0]] & 127] * 1e-4f;
            *D = (float)TIME_MS_X10[t->p[id[1]] & 127] * 1e-4f;
            *S = (float)t->p[id[2]] / 127.0f;
            *R = (float)TIME_MS_X10[t->p[id[3]] & 127] * 1e-4f;
        }
    } else {
        float a = (float)t->p[P_ATK] / 127.0f, r = (float)t->p[P_REL] / 127.0f;
        *A = a * a * 3.0f;
        *D = 0.3f;
        *S = 0.7f;
        *R = r * r * 4.0f;
    }
    *A = clampf(*A, 0.004f, 6.0f);
    *D = clampf(*D, 0.02f, 6.0f);
    *S = sat(*S);
    *R = clampf(*R, 0.02f, 8.0f);
}
/* ENV: the envelope as a ridge of light (rise, fall to the plateau, fade); a white dot rides it for each note */
static void hw_env(uint32_t now, int L)
{
    const hw_ev_t *ev;
    float A, D, S, R, tot, xs[5], ys[5], Y0 = 182.0f, Yh = 130.0f;
    int i;
    hw_adsr(TSEL, &A, &D, &S, &R);
    tot = A + D + 0.6f + R;
    {                                                      /* the filter: CUTOFF where the curve bends, RESO its peak */
        const char *l0, *l1;
        uint32_t i0 = ow_pg_id(0, &l0), i1 = ow_pg_id(1, &l1);
        if (i0 < 0xF0u && str_eq(l0, "CUTOFF")) {
            const param_desc_t *d0 = track_desc(TSEL, i0);
            float c = (float)(TSEL->p[i0] - d0->min) / (float)(d0->max - d0->min ? d0->max - d0->min : 1), q = 0.7f, pl[2 * 105],
                  fl[8];
            int j;
            if (i1 < 0xF0u && str_eq(l1, "RESO")) {
                const param_desc_t *d1 = track_desc(TSEL, i1);
                q = 0.7f + 7.0f * (float)(TSEL->p[i1] - d1->min) / (float)(d1->max - d1->min ? d1->max - d1->min : 1);
            }
            for (j = 0; j <= 104; j++) {               /* 20 Hz .. 20 kHz across, the response in dB down */
                float u = (float)j / 104.0f, f = sy_fexp2((u - (0.1f + 0.85f * c)) * 10.0f), f2 = f * f,
                      m = 1.0f / sqrtfx((1.0f - f2) * (1.0f - f2) + f2 / (q * q)),
                      db = 6.0206f * sy_flog2(m > 1e-4f ? m : 1e-4f);
                pl[2 * j] = 16.0f + u * 208.0f;
                pl[2 * j + 1] = clampf(Y0 - 70.0f - db * 2.2f, Y0 - 128.0f, Y0);
            }
            g_layer(L);
            for (j = 1; j <= 104; j++) {               /* its body, faint */
                fl[0] = pl[2 * j - 2]; fl[1] = pl[2 * j - 1]; fl[2] = pl[2 * j]; fl[3] = pl[2 * j + 1];
                fl[4] = pl[2 * j]; fl[5] = Y0; fl[6] = pl[2 * j - 2]; fl[7] = Y0;
                g_fillv(fl, 4, Y0 - 128.0f, AC(0.12f), Y0, 0.0f);
            }
            g_poly(pl, 105, 0, 1.0f, AC(0.5f));
        }
    }
    if (ow_uni(TSEL) >= 0 && ow_uni_page() == 1)
        return;                                            /* (Dec 20) the five's FILTER page: the filter alone */
#define HX(t) (16.0f + (t) / tot * 208.0f)
#define HY(v) (Y0 - (v) * Yh)
    xs[0] = HX(0); ys[0] = HY(0);
    xs[1] = HX(A); ys[1] = HY(1);
    xs[2] = HX(A + D); ys[2] = HY(S);
    xs[3] = HX(A + D + 0.6f); ys[3] = HY(S);
    xs[4] = HX(tot); ys[4] = HY(0);
    g_layer(L);
    for (i = 0; i < 4; i++) {                              /* its body, lit from the top, piece by piece */
        float c4[8] = {xs[i], Y0, xs[i], ys[i], xs[i + 1], ys[i + 1], xs[i + 1], Y0};
        g_fillv(c4, 4, HY(1), AC(0.3f), Y0, 0.0f);
    }
    {
        float pl[10];
        for (i = 0; i < 5; i++) {
            pl[2 * i] = xs[i];
            pl[2 * i + 1] = ys[i];
        }
        g_poly(pl, 5, 0, 1.4f, AL(1.0f));
    }
    g_rect(16.0f, HY(1) - 1.0f, 208.0f, 0.6f, AC(0.18f));
    HW_EACH(ev, song.sel, (uint32_t)(tot * 1000.0f)) {
        float t = (float)(now - ev->w) / 1000.0f,
              v = t < A ? t / A : t < A + D ? 1.0f - (1.0f - S) * (t - A) / D : t < A + D + 0.6f ? S : S * (1.0f - (t - A - D - 0.6f) / R);
        g_layer(HL_N);
        g_disc(HX(t), HY(v > 0.0f ? v : 0.0f), 2.2f, 1.0f);
        g_layer(L);
        g_glow(HX(t), HY(v > 0.0f ? v : 0.0f), 8.0f, AC(0.3f));
    }
#undef HX
#undef HY
}
/* FX: the sound as a ring (its waveform round a circle); REVERB a halo as big as the send, lingering; DELAY rings
 * going out at each echo, fainter by the feedback; CHORUS copies drifting round it; DRIVE clips the edge, white-hot */
static void hw_fx(uint32_t now, int L, float lv)
{
    const track_t *t = TSEL;
    const hw_ev_t *ev;
    float ch = (float)t->p[P_CHOR] / 127.0f, dl = (float)t->p[P_DLY] / 127.0f, rv = (float)t->p[P_REV] / 127.0f,
          dr = op.pg == OP_DFX ? 0.0f : (float)t->p[P_DIST] / 127.0f, cx = 120.0f, cy = 104.0f, r0 = 36.0f, amp, pts[96], ring[2 * 97],
          beat = 60000.0f / (float)(song.g[G_BPM] > 20 ? song.g[G_BPM] : 120);
    int j, k;
    static float fxlv;
    if (op.pg == OP_DFX) {                                 /* (Dec 26) the picked drum's */
        const uint8_t *f = ow_dfx[trk_index(t) % NPART][ow_dk_sel[trk_index(t) % NTRK] % DV_NLANE];
        ch = f[DFX_CHO] ? (float)(f[DFX_CHO] - 1) / 127.0f : ch;
        dl = f[DFX_DLY] ? (float)(f[DFX_DLY] - 1) / 127.0f : dl;
        rv = f[DFX_REV] ? (float)(f[DFX_REV] - 1) / 127.0f : rv;
    }
    fxlv += (lv - fxlv) * (lv > fxlv ? 0.5f : 0.06f);
    if (lv > 0.01f)
        hw_wave(song.sel, pts, 96, 175);
    else
        for (j = 0; j < 96; j++)
            pts[j] = 0.0f;
    amp = 6.0f + lv * 16.0f;
    g_layer(L);
    if (rv > 0.0f)
        g_glow(cx, cy, r0 + 18.0f + 70.0f * rv, AC(0.5f * rv * (0.25f + fxlv)));
    if (dl > 0.0f) {
        float dsec = beat * 0.75f, n = 1.0f + dl * 5.0f;
        HW_EACH(ev, song.sel, (uint32_t)((n + 1.0f) * dsec + 700.0f)) {
            float el = (float)(now - ev->w);
            for (k = 1; k <= (int)n; k++) {
                float age = (el - (float)k * dsec) / 1000.0f, f, fb = 1.0f;
                int q;
                if (age < 0.0f || age > 0.7f)
                    continue;
                f = 1.0f - age / 0.7f;
                for (q = 1; q < k; q++)
                    fb *= 0.55f;
                g_ring(cx, cy, r0 + 8.0f + (float)k * 9.0f + age * 26.0f, 1.2f * f + 0.3f, AL(fb * f * 0.8f * sat(dl * 2.0f)));
            }
        }
    }
#define HW_RING(rot, scale, w, a, jag)                                                                                  \
    do {                                                                                                               \
        for (j = 0; j <= 96; j++) {                                                                                    \
            float v = pts[j % 96], an = (float)j / 96.0f + (rot), rr;                                                   \
            if (jag > 0.0f)                                                                                            \
                v = clampf(v * (1.0f + (jag) * 4.0f), -1.0f, 1.0f);                                                    \
            rr = r0 * (scale) + v * amp;                                                                               \
            ring[2 * j] = cx + cos_turns(an) * rr;                                                                     \
            ring[2 * j + 1] = cy + sin_turns(an) * rr;                                                                 \
        }                                                                                                              \
        g_poly(ring, 97, 0, (w), (a));                                                                                 \
    } while (0)
    if (ch > 0.0f) {
        int n = 1 + (int)(ch * 3.0f + 0.5f);
        float tt = (float)(now % 600000u) / 1000.0f;
        for (k = 1; k <= n; k++) {
            float ph = tt * (0.5f + (float)k * 0.17f) + (float)k * 2.1f;
            HW_RING(sin_turns(ph * 0.159f) * 0.35f * ch * 0.159f, 1.0f + sin_turns(ph * 1.3f * 0.159f) * 0.09f * ch, 0.9f,
                    AC(0.55f * ch + 0.15f), 0.0f);
        }
    }
    if (dr > 0.5f)
        g_layer(HL_N);
    HW_RING(0.0f, 1.0f, 1.5f + dr * 1.4f, dr > 0.5f ? 0.95f : AL(0.95f), dr);
#undef HW_RING
}
/* LFO: two cycles of its shape, a dot where it is now */
static float hw_lfo_at(uint32_t w, float u)
{
    float ph = u - (float)ifloor(u);
    switch (w) {
    case 0: return sin_turns(ph);
    case 1: return ph < 0.25f ? ph * 4.0f : ph < 0.75f ? 2.0f - ph * 4.0f : ph * 4.0f - 4.0f;
    case 2: return ph * 2.0f - 1.0f;
    case 3: return ph < 0.5f ? 1.0f : -1.0f;
    default: return hw_rnd((float)ifloor(u) * 3.1f + 0.7f) * 2.0f - 1.0f;
    }
}
static void hw_lfo(int L)
{
    const track_t *t = TSEL;
    uint32_t w = (uint32_t)t->p[P_LWAVE] % 5u, dest = ow_lfo_dest(t);
    int32_t dp = ow_lfo_depth(t);
    static uint32_t ph0;
    static uint8_t cn;
    /* (Dec 27) one bar of it across: RATE is seen (it was drawn from SPEED only); from a sixth of a cycle to 16 */
    float X0 = 14.0f, W = 212.0f, Y = 104.0f,
          cyc = clampf(240.0f / (float)(song.g[G_BPM] > 20 ? song.g[G_BPM] : 120) *
                       (float)(t->p[P_LSYNC] ? lfo_sync_inc(t) : LFO_INC[t->p[P_LRATE] & 127]) * (FS / (float)CTL / 4294967296.0f), 0.17f, 16.0f),
          u1 = (float)(t->lfo_ph >> 8) / 16777216.0f, u0 = cyc < 1.0f ? (float)ifloor(u1 / cyc) * cyc : 0.0f,
          A = 44.0f * (0.12f + 0.88f * (float)(dp < 0 ? -dp : dp) / 64.0f), pl[2 * 107], ml[2 * 107];
    int i, off = !dp;
    if (t->lfo_ph < ph0)                                   /* (the dot goes through all of them) */
        cn++;
    ph0 = t->lfo_ph;
    if ((float)cn + u1 > cyc)
        cn = 0;
    u1 += (float)cn;
    g_layer(L);
    g_rect(X0, Y, W, 1.0f, AC(0.2f));
    g_rect(X0 + W / 2.0f, Y - A, 1.0f, 2.0f * A, AC(0.2f));
    for (i = 0; i <= 106; i++) {
        float u = u0 + (float)i / 106.0f * cyc, v = (t->p[P_LPOL] ? hw_lfo_at(w, u) * 0.5f + 0.5f : hw_lfo_at(w, u)) * (dp < 0 ? -1.0f : 1.0f);
        pl[2 * i] = ml[2 * i] = X0 + (float)i / 106.0f * W;
        pl[2 * i + 1] = Y - v * A * 0.9f;
        ml[2 * i + 1] = Y + v * A * 0.9f;
    }
    if (!off && dest != MD_PITCH && dest != MD_AMP)        /* FILTER and the rest: the sweep filled to the axis */
        for (i = 1; i <= 106; i++) {
            float c4[8] = {pl[2 * i - 2], pl[2 * i - 1], pl[2 * i], pl[2 * i + 1], pl[2 * i], Y, pl[2 * i - 2], Y};
            g_fill(c4, 4, AC(0.22f));
        }
    if (!off && dest == MD_AMP)                                /* VOLUME: its mirror, a swelling band */
        g_poly(ml, 107, 0, 1.2f, AC(0.45f));
    g_poly(pl, 107, 0, 2.0f, off ? AC(0.25f) : AL(1.0f));
    if (!off) {
        float u = u1, x = X0 + clampf((u - u0) / cyc, 0.0f, 1.0f) * W, y = Y - (t->p[P_LPOL] ? hw_lfo_at(w, u) * 0.5f + 0.5f : hw_lfo_at(w, u)) * (dp < 0 ? -1.0f : 1.0f) * A * 0.9f;
        g_layer(HLY(LY_ATMO));
        g_disc(x, y, 4.0f, AL(1.0f));
        g_glow(x, y, 12.0f, AC(0.35f));
    }
}
/* NOTES (Dec 27): the last eight notes, how far each one moves what TO names: up from the line, down from the top one
 * when AMOUNT is under 0; KEY and RANDOM go both ways from the middle. ENVELOPE: the sound's own rise and fall */
static void hw_nroute(uint32_t now, int L)
{
    const track_t *t = TSEL;
    const hw_ev_t *ev;
    uint32_t from = ow_nr_from(t, op.nrt), n = 0, i;
    int32_t am = ow_nr_amt(t, op.nrt);
    int both = from != MS_VEL && from != MS_ENV;
    float a = (float)am / 64.0f, Y = both ? 106.0f : am < 0 ? 44.0f : 172.0f, H = both ? 62.0f : 126.0f, pl[16];
    g_layer(L);
    g_rect(14.0f, Y, 212.0f, 1.0f, AC(0.25f));
    if (from == MS_ENV) {
        float A, D, S, R, tot, c4[8];
        hw_adsr(t, &A, &D, &S, &R);
        tot = A + D + 0.6f + R;
        pl[0] = 0.0f; pl[1] = 0.0f; pl[2] = A; pl[3] = 1.0f; pl[4] = A + D; pl[5] = S; pl[6] = A + D + 0.6f; pl[7] = S;
        pl[8] = tot; pl[9] = 0.0f;
        for (i = 0; i < 5u; i++) {
            pl[2 * i] = 16.0f + pl[2 * i] / tot * 208.0f;
            pl[2 * i + 1] = Y - pl[2 * i + 1] * a * H;
        }
        for (i = 0; i < 4u; i++) {
            int m = 0;                                     /* (a corner on the line once: twice is half a fill) */
            c4[m++] = pl[2 * i]; c4[m++] = Y;
            if (pl[2 * i + 1] != Y) { c4[m++] = pl[2 * i]; c4[m++] = pl[2 * i + 1]; }
            if (pl[2 * i + 3] != Y) { c4[m++] = pl[2 * i + 2]; c4[m++] = pl[2 * i + 3]; }
            c4[m++] = pl[2 * i + 2]; c4[m++] = Y;
            if (m > 4)
                g_fill(c4, m / 2, AC(0.2f));
        }
        g_poly(pl, 5, 0, 1.4f, am ? AL(1.0f) : AC(0.3f));
        HW_EACH(ev, song.sel, (uint32_t)(tot * 1000.0f)) {
            float x = (float)(now - ev->w) / 1000.0f,
                  v = x < A ? x / A : x < A + D ? 1.0f - (1.0f - S) * (x - A) / D : x < A + D + 0.6f ? S : S * (1.0f - (x - A - D - 0.6f) / R);
            g_layer(HL_N);
            g_disc(16.0f + x / tot * 208.0f, Y - v * a * H, 2.4f, 1.0f);
        }
        return;
    }
    HW_EACH(ev, song.sel, 0x7FFFFFFFu)
        n++;
    i = 0;
    HW_EACH(ev, song.sel, 0x7FFFFFFFu) {
        if (i++ + 8u >= n) {
            uint32_t q = i - 1u + 8u - n;                  /* (fewer than eight: from the right) */
            float v = from == MS_VEL ? (float)hw.evv[ev - hw.ev] / 127.0f : from == MS_KEY ? clampf(((float)ev->m - 60.0f) / 64.0f, -1.0f, 1.0f)
                    : (float)hw.evr[ev - hw.ev] / 128.0f,
                  x = 26.0f + (float)q * 26.8f, y = Y - clampf(v * a, -1.0f, 1.0f) * H;
            pl[2 * q] = x;
            pl[2 * q + 1] = y;
            g_rect(x - 1.0f, y < Y ? y : Y, 2.0f, y < Y ? Y - y : y - Y, AC(0.35f));
        }
    }
    n = n > 8u ? 8u : n;
    if (n > 1u)
        g_poly(pl + 2u * (8u - n), (int)n, 0, 1.2f, AC(0.45f));
    g_layer(L);
    for (i = 8u - n; i < 8u; i++) {
        g_disc(pl[2 * i], pl[2 * i + 1], i == 7u ? 4.5f : 3.0f, am ? AL(1.0f) : AC(0.5f));
        if (i == 7u)
            g_glow(pl[14], pl[15], 14.0f, AC(0.4f));
    }
}
/* ARP: the notes it played over the last 1.5 bars as a line of lights, newest at the right (DESERT's) */
static void hw_arp(uint32_t now, int L)
{
    const hw_ev_t *ev;
    float span = 60000.0f / (float)(song.g[G_BPM] > 20 ? song.g[G_BPM] : 120) * 4.0f * 1.5f, top = 46.0f, bot = 170.0f,
          pl[2 * HW_NEV];
    int lo = 127, hi = 0, n = 0, i;
    HW_EACH(ev, song.sel, (uint32_t)span) {
        lo = ev->m < lo ? ev->m : lo;
        hi = ev->m > hi ? ev->m : hi;
    }
    HW_EACH(ev, song.sel, (uint32_t)span) {
        pl[2 * n] = 226.0f - (float)(now - ev->w) / span * 212.0f;
        pl[2 * n + 1] = bot - (hi > lo ? (float)(ev->m - lo) / (float)(hi - lo) : 0.5f) * (bot - top);
        n++;
    }
    g_layer(L);
    if (!n && TSEL->p[P_AMODE] && !drum_track(TSEL)) {      /* nothing held: the pattern it will play, faint */
        static const uint8_t TRI[3] = {0, 3, 7};
        uint32_t md = (uint32_t)TSEL->p[P_AMODE], oc = (uint32_t)clamp(TSEL->p[P_AOCT], 1, 4), m = 3u * oc, j;
        float ql[2 * 24];
        for (j = 0; j < 2u * m && j < 24u; j++) {
            uint32_t s = j % m, idx = md == 2u ? m - 1u - s : md == 3u ? ((j / m) & 1u ? m - 1u - s : s)
                                     : md == 4u ? (uint32_t)(hw_rnd((float)j * 1.7f) * (float)m) % m : s;
            float semi = (float)(TRI[idx % 3u] + 12u * (idx / 3u)), top2 = 46.0f + (float)(4u - oc) * 14.0f;
            ql[2 * j] = 20.0f + (float)j / (float)(2u * m - 1u) * 200.0f;
            ql[2 * j + 1] = bot - semi / (float)(12u * oc) * (bot - top2);
        }
        g_poly(ql, (int)j, 0, 0.8f, AC(0.18f));
        for (i = 0; i < (int)j; i++)
            g_disc(ql[2 * i], ql[2 * i + 1], 1.6f, AC(0.4f));
        return;
    }
    if (n > 1)
        g_poly(pl, n, 0, 0.8f, AC(0.55f));
    i = 0;
    HW_EACH(ev, song.sel, (uint32_t)span) {
        float f = 1.0f - (float)(now - ev->w) / span, x = pl[2 * i], y = pl[2 * i + 1];
        if (i == n - 1) {
            g_layer(HL_N);
            g_disc(x, y, 2.6f, 1.0f);
            g_layer(L);
            g_glow(x, y, 10.0f, AC(0.35f));
        } else
            g_disc(x, y, 1.0f + f, AL(f));
        i++;
    }
}
/* EDIT: the sound's live waveform (the prototype's liveTrace), its axis */
static void hw_edit(int L, float lv)
{
    float pts[107], pl[2 * 107], X0 = 14.0f, W = 212.0f, Y = 104.0f;
    int i;
    g_layer(L);
    g_rect(X0, Y, W, 1.0f, AC(0.2f));
    if (lv < 0.01f) {                                      /* at rest: what the oscillators are */
        const track_t *t = TSEL;
        int v, nv = 1;
        float det = 0.0f, sub = 0.0f;
        if (ow_sy_param(t, P_E4)) {
            ow_own_t o;
            ow_own(t, &o);
            nv = t->p[P_E6] > 0 ? t->p[P_E6] : (int)o.uni;
            det = (float)ow_sy_amount(t, P_E7) / 100.0f;
            sub = sat(o.sub + (float)t->p[P_ED_FX] * (1.0f / 64.0f));
        }
        nv = nv < 1 ? 1 : nv > 7 ? 7 : nv;
        for (v = 0; v < nv; v++) {                         /* each voice a saw, spread by DETUNE; the middle one bright */
            float off = ((float)v - (float)(nv - 1) / 2.0f) * (0.02f + 0.06f * det);
            int mid = v == nv / 2;
            for (i = 0; i < 107; i++) {
                float u = (float)i / 106.0f * 2.0f + off;
                pl[2 * i] = X0 + (float)i / 106.0f * W;
                pl[2 * i + 1] = Y - ((u - (float)ifloor(u)) * 2.0f - 1.0f) * 38.0f;
            }
            g_poly(pl, 107, 0, mid ? 1.6f : 0.7f, mid ? AL(0.8f) : AC(0.3f));
        }
        if (sub > 0.02f) {                                 /* the sub: an octave down, under it */
            for (i = 0; i < 107; i++) {
                float u = (float)i / 106.0f;
                pl[2 * i] = X0 + u * W;
                pl[2 * i + 1] = 160.0f - (u < 0.5f ? 1.0f : -1.0f) * 8.0f * sub;
            }
            g_poly(pl, 107, 0, 0.8f, AC(0.4f));
        }
        return;
    }
    hw_wave(song.sel, pts, 107, 120);
    for (i = 0; i < 107; i++) {
        pl[2 * i] = X0 + (float)i / 106.0f * W;
        pl[2 * i + 1] = Y - pts[i] * (14.0f + 46.0f * sat(lv * 3.0f));
    }
    g_poly(pl, 107, 0, 1.6f, AL(0.9f));
}
/* the line under a page's picture: its name, a caption (a message while one shows), the CPU when asked */
static void hw_pstrip(void)
{
    const track_t *t = TSEL;
    const engine_t *e = ENGINES[t->eng_req % NENGINES];
    uint32_t l = ow_layer(ow_trk_cat(t)), sig;
    const char *ti = ow_pg_title(t);
    char cap[40];
    int32_t x;
    cap[0] = 0;
    if (ui.msg_t)
        str_cpy(cap, ui.msg, sizeof cap);
    else if (op.pg == OP_ENV && drum_track(t)) {           /* (Dec 8) the drum it edits */
        ow_lname(t, ow_dk_key[trk_index(t) % NTRK], cap, sizeof cap);
        str_cpy(cap + str_len(cap), str_len(cap) > 9u ? " \xb7 PLAY A KEY" : " \xb7 PLAY A KEY TO PICK", sizeof cap - str_len(cap));
    } else if (op.pg == OP_ENV) {
        str_cpy(cap, ow_cat_name(ow_trk_cat(t)), sizeof cap);
        str_cpy(cap + str_len(cap), " \xb7 ", 4);
        str_cpy(cap + str_len(cap), e->name, sizeof cap - str_len(cap));
    } else if (op.pg == OP_DFX) {
        ow_lname(t, ow_dk_key[trk_index(t) % NTRK], cap, sizeof cap);
        str_cpy(cap + str_len(cap), " \xb7 PLAY A KEY", sizeof cap - str_len(cap));
    } else if (op.pg == OP_LFO2)
        str_cpy(cap, t->p[P_LTRIG] ? "NEVER RESTARTS" : "NOTES RESTART IT", sizeof cap);
    else if (op.pg == OP_LFO)
        str_cpy(cap, !ow_lfo_depth(t) ? "DEPTH 0% = OFF" : "TAP " CN_LFO ": NEXT PAGE", sizeof cap);
    else if (op.pg == OP_NOTES) {                          /* (Dec 27) what the notes do, said once */
        uint32_t from = ow_nr_from(t, op.nrt);
        int32_t am = ow_nr_amt(t, op.nrt);
        str_cpy(cap, !am ? "AMOUNT 0% = OFF" : from == MS_RAND ? "EACH NOTE DIFFERS" : from == MS_ENV ? "FOLLOWS EACH NOTE"
                   : from == MS_KEY ? (am > 0 ? "HIGHER KEY: MORE" : "HIGHER KEY: LESS")
                   : am > 0 ? "LOUDER NOTE: MORE" : "LOUDER NOTE: LESS", sizeof cap);
    }
    else if (op.pg == OP_ARP)
        str_cpy(cap, drum_track(t) ? "FOR SYNTH TRACKS" : !t->p[P_AMODE] ? "OFF \xb7 TURN MODE" : "HOLD KEYS TO PLAY IT", sizeof cap);
    else if (op.pg == OP_EDIT && ow_sy_param(t, P_E4))
        str_cpy(cap, "TAP " CN_EDIT ": NEXT PAGE", sizeof cap);
    sig = str_hash(str_hash(op.pg * 977u + l + (uint32_t)ow.cpu_show * 31u + op.edit2 * 7u, ti), cap);
    if (!ui.force && sig == hw.sig_strip)
        return;
    hw.sig_strip = sig;
    cv_begin(240, 22, HW_BAR);
    x = cv_text(6, 4, &AF_S, ti, LY_DIM[l]);
    {                                                      /* (Dec 18) a page among its button's: a dot each, this one lit */
        uint32_t cur, n = ow_pg_pages(t, &cur), q;
        if (n > 1u) {
            for (q = 0; q < n; q++)
                cv_rect(x + 8 + (int32_t)q * 10, 10, 6, 3, q == cur ? LY_COL[l] : OW_GR(0x2a, 0x33, 0x3d));
            x += 8 + (int32_t)n * 10;
        }
    }
    if (cap[0])
        cv_free_text(x + 10, 4, &AF_S, cap, ui.msg_t ? LY_LIGHT[l] : HW_DIMT, HW_BAR, (ow.cpu_show ? 170 : 234) - x - 10);
    if (ow.cpu_show)
        ow_cpu_text(4, HW_BAR);
    cv_blit(0, HW_Y1);
}
static void hw_page(void)                                  /* a track page: its picture (~11 frames a second), bars */
{
#ifdef STYLE_LOOK
    static uint8_t per = 60;                               /* (0.9.2) a page's frames: every 55 ms, or half as long again as
                                                            * one takes with the sound's work beside it, 90 at most */
#else
    enum { per = 90 };
#endif
    hw_poll();
#ifdef STYLE_LOOK
    pg_poll(fm1_ms);
#endif
    if (ui.force || fm1_ms - hw.frame >= per) {
        uint32_t now = fm1_ms, k = song.sel;
#ifndef STYLE_LOOK
        int L = HLY(ow_layer(ow_trk_cat(TSEL)));
#endif
        float v = hw_rms(k);
        hw.frame = fm1_ms - hw.frame < 2u * per ? hw.frame + per : fm1_ms;
        hw.lvs[k] += (v - hw.lvs[k]) * (v > hw.lvs[k] ? 0.6f : 0.22f);
        lcd_sync();
#ifdef STYLE_LOOK
        pg_draw(now, hw.lvs[k]);
#else
        g_clear();
        g_dim(1.0f);
        g_mode(G_MAX);
        g_origin(0.0f, -(float)HW_Y0);
        if (op.pg == OP_FX || op.pg == OP_DFX)
            hw_fx(now, L, sat(hw.lvs[k] * 6.0f));
        else if (op.pg == OP_LFO || op.pg == OP_LFO2)
            hw_lfo(L);
        else if (op.pg == OP_NOTES)
            hw_nroute(now, L);
        else if (op.pg == OP_ARP)
            hw_arp(now, L);
        else if ((op.pg == OP_EDIT && !(ow_uni(TSEL) >= 0 && op.edit2)) || (op.pg == OP_AMP && ow_uni(TSEL) >= 0))
            hw_edit(L, hw.lvs[k]);
        else
            hw_env(now, L);                                /* (and the five's FILTER: its curve) */
        g_origin(0.0f, 0.0f);
#endif
        hw_present();
#ifdef STYLE_LOOK
        per = (uint8_t)clamp((int32_t)(fm1_ms - now) * 3 / 2, 55, 90);
#endif
    }
    hw_top();
    hw_pstrip();
    ui.head_sig = 0;
}

/* CHORD (ARP held / tapped again): the prototype's: the chord that sounded last, big (fading, a flare as it lands),
 * its notes; the scale's chords along the bottom, the one played lit */
/* a chord's name big: its root (and #) at 28 px, the rest at 15 px on the same baseline (the 28 px font: capitals) */
static void ow_chord_big(int32_t y, const char *nm, uint16_t c)
{
    char r[4], q[12];
    uint32_t n = nm[0] && nm[1] == '#' ? 2u : 1u;
    int32_t wr, wq, x;
    str_cpy(r, nm, n + 1u);
    str_cpy(q, nm + n, sizeof q);
    wr = text_w(&AF_L, r);
    wq = q[0] ? text_w(&AF_M, q) + 2 : 0;
    x = (240 - wr - wq) / 2;
    cv_text(x, y, &AF_L, r, c);
    if (q[0])
        cv_text(x + wr + 2, y + 13, &AF_M, q, c);
}
static struct { uint8_t gen, has; uint32_t t; char cur[12]; } hc;
static void ow_chord_body(int32_t h)
{
    const track_t *t = TSEL;
    uint32_t k = song.sel, now = fm1_ms, l = ow_layer(ow_trk_cat(t)), i;
    uint16_t acc = LY_COL[l], amb = LY_LIGHT[l];
    char b[48];
    int32_t key = t->p[P_ROOT] % 12, sc = t->p[P_SCALE];
    (void)h;
    if (chord_last[k].gen != hc.gen) {                     /* a new chord sounded */
        hc.gen = chord_last[k].gen;
        if (chord_last[k].n > 1u) {
            chord_name(hc.cur, chord_last[k].root, chord_last[k].mask);
            hc.t = now | 1u;
            hc.has = 1;
        }
    }
    if (!sc)
        str_cpy(b, "FIXED", sizeof b);
    else {
        str_cpy(b, N_NOTE[key], sizeof b);
        str_cpy(b + str_len(b), " ", 2);
        str_cpy(b + str_len(b), N_SCALE[sc % (int32_t)(sizeof N_SCALE / sizeof N_SCALE[0])], sizeof b - str_len(b));
    }
    cv_text_r(232, 22, &AF_S, b, HW_DIMT, OW_BLACK);
    if (drum_track(t)) {
        ow_text_c(0, 240, 74, &AF_M, "CHORDS ARE FOR", HW_WHITE);
        ow_text_c(0, 240, 96, &AF_M, "SYNTH TRACKS", HW_WHITE);
        return;
    }
    if (!t->p[P_CHRD]) {
        ow_text_c(0, 240, 66, &AF_L, "OFF", ux_mix(OW_BLACK, acc, 30));
        ow_text_c(0, 240, 104, &AF_S, "TURN STYLE FOR CHORDS", HW_DIMT);
        return;
    }
    if (hc.has && hc.t) {
        uint32_t age = now - (hc.t & ~1u), f = age < 2500u ? 100u - age / 25u : 0u, n = chord_last[k].n;
        ow_chord_big(66, hc.cur, age < 250u ? OW_FULL   /* (it lands white: the prototype's flare, Dec 2; a flash over
                                                         * it read as a grey box at this screen's frame rate) */
                                              : ux_mix(OW_BLACK, amb, 35 + (int32_t)f * 65 / 100));
        b[0] = 0;                                          /* its notes, low to high */
        for (i = 0; i < n && i < CHORD_MAX; i++) {
            if (i)
                str_cpy(b + str_len(b), " \xb7 ", sizeof b - str_len(b));
            str_cpy(b + str_len(b), N_NOTE[chord_last[k].note[i] % 12u], sizeof b - str_len(b));
        }
        ow_text_c(0, 240, 100, &AF_M, b, HW_DIMT);
    } else {
        uint8_t out[CHORD_MAX];
        int32_t r;
        uint16_t m;
        (void)chord_make(t, (uint32_t)(60 + key), out, &r, &m);
        chord_name(b, (uint32_t)r, m);
        ow_chord_big(66, b, ux_mix(OW_BLACK, amb, 45));
        ow_text_c(0, 240, 100, &AF_M, "PLAY A KEY", HW_DIMT);
    }
    if (sc) {                                              /* the scale's chords, I .. VII */
        static const char *const RN[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};
        uint32_t mask = scale_mask(t), deg[12], nd = 0;
        int32_t w;
        for (i = 0; i < 12u; i++)
            if ((mask >> i) & 1u)
                deg[nd++] = i;
        nd = nd > 7u ? 7u : nd;
        w = 232 / (int32_t)(nd ? nd : 1u);
        for (i = 0; i < nd; i++) {
            uint8_t out[CHORD_MAX];
            int32_t r;
            uint16_t m;
            char nm[12];
            (void)chord_make(t, (uint32_t)(60 + key) + deg[i], out, &r, &m);
            chord_name(nm, (uint32_t)r, m);
            int big = text_w(&AF_M, nm) <= w - 2;
            ow_text_c(4 + w * (int32_t)i, w, big ? 128 : 131, big ? &AF_M : &AF_S, nm,   /* (Dec 20:
                                                            * 15 px where it fits; a long one 12 px, on the line) */
                      hc.has && hc.t && str_eq(nm, hc.cur) ? OW_FULL : acc);
            ow_text_c(4 + w * (int32_t)i, w, 148, &AF_S, RN[i], OW_MID);
        }
    }
}
static void ow_pg_body(int32_t h)
{
    const track_t *t = TSEL;
    const engine_t *e = ENGINES[t->eng_req % NENGINES];
    char b[24];
    int32_t i, x0 = 12, w = 216, y0 = 34, gh = h - 70;
    {
        int32_t xt = cv_text(8, 4, &AF_S, ow_pg_title(t), HW_DIMT);
        uint32_t cur, n = ow_pg_pages(t, &cur), q, ly = ow_layer(ow_trk_cat(t));
        for (q = 0; n > 1u && q < n; q++)                  /* (Dec 18) its place among the button's pages */
            cv_rect(xt + 8 + (int32_t)q * 10, 10, 6, 3, q == cur ? LY_COL[ly] : OW_GR(0x2a, 0x33, 0x3d));
    }
    ow_cpu_text(1, OW_BLACK);
    if (op.pg == OP_LFO || op.pg == OP_LFO2) {              /* two cycles of the shape */
        uint32_t wv = (uint32_t)t->p[P_LWAVE];
        int32_t py = -1, mid = y0 + gh / 2, a = gh / 2 - 4;
        for (i = 0; i < w; i++) {
            int32_t ph = (i * 2 * 256 / w) & 255, v;
            if (wv == 0u) v = (int32_t)sine_i((uint32_t)ph << 24) / 256;
            else if (wv == 1u) v = ph < 128 ? ph * 2 - 128 : 383 - ph * 2;
            else if (wv == 2u) v = 127 - ph;
            else if (wv == 3u) v = ph < 128 ? 127 : -127;
            else v = (int32_t)((((uint32_t)(i * 2 * 16 / w) * 2654435761u) >> 24) & 255u) - 128;
            v = mid - v * a / 128;
            if (py >= 0)
                cv_line(x0 + i - 1, py, x0 + i, v, T_THEME);
            py = v;
        }
        cv_rect(x0, mid, w, 1, T_GRID);
        return;
    }
    if (op.pg == OP_ENV && (e->knob[2] == P_E4 || e->knob[2] == P_ATK) && e->knob[3] != P_E7) {
        /* an envelope shape: attack and release from KNOB 3 / 4 (their range's share), a held top between */
        const param_desc_t *da = track_desc(t, e->knob[2]), *dr = track_desc(t, e->knob[3]);
        int32_t va = t->p[e->knob[2]] - da->min, ra = da->max - da->min, vr = t->p[e->knob[3]] - dr->min,
                rr = dr->max - dr->min, xa = x0 + 8 + 70 * va / (ra ? ra : 1), xr = xa + 80 + 70 * vr / (rr ? rr : 1);
        int32_t yb = y0 + gh, yt = y0 + 8;
        cv_line(x0, yb, xa, yt, T_THEME);
        cv_line(xa, yt, xa + 80, yt, T_THEME);
        cv_line(xa + 80, yt, xr, yb, T_THEME);
        cv_rect(x0, yb, w, 1, T_GRID);
        return;
    }
    if (op.pg == OP_CHORD) {
        ow_chord_body(h);
        return;
    }
    if (op.pg == OP_FX || op.pg == OP_ARP || op.pg == OP_CHORD || op.pg == OP_ENV || op.pg == OP_EDIT) {
        /* the four values as bars (what they do; the numbers are the knob bar's) */
        for (i = 0; i < 4; i++) {
            const char *lb;
            uint32_t id = ow_pg_id((uint32_t)i, &lb);
            const param_desc_t *d;
            int32_t x = 18 + i * 56, bh;
            if (id >= 0xF0u)
                continue;
            d = track_desc(t, id);
            cv_rect(x, y0 + 6, 36, gh - 10, T_GRID);
            if (ow_sy_param(t, id) && (id == P_E7 || id == P_E1 || id == P_ED_FX || id == P_E6)) {   /* SYNTH's EDIT:
                                                                                                     * amounts, from 0 */
                ow_own_t sp;
                float f;
                ow_own(t, &sp);
                f = id == P_E6 ? (t->p[id] > 0 ? (float)t->p[id] : sp.uni) / 7.0f
                  : id == P_ED_FX && ow_drone(t) ? ow_evolve(t) * .5f
                  : id == P_ED_FX ? sp.sub + (float)t->p[id] * (1.0f / 64.0f) : (float)ow_sy_amount(t, id) / 100.0f;
                f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
                bh = (int32_t)(f * (float)(gh - 10));
                cv_rect(x, y0 + 6 + gh - 10 - bh, 36, bh, T_THEME);
            } else if (d->min < 0) {                       /* both ways (0 = the sound's own): from the middle */
                int32_t mid = y0 + 6 + (gh - 10) / 2, hh = t->p[id] * ((gh - 10) / 2) / (t->p[id] < 0 ? -d->min : d->max);
                cv_rect(x, hh > 0 ? mid - hh : mid, 36, hh > 0 ? hh : -hh, T_THEME);
                cv_rect(x - 3, mid, 42, 1, T_TEXT);
            } else {
                int32_t vv = t->p[id];
                bh = (vv - d->min) * (gh - 10) / (d->max - d->min ? d->max - d->min : 1);
                cv_rect(x, y0 + 6 + gh - 10 - bh, 36, bh, T_THEME);
            }
        }
        sound_name(t, b);
        ow_text_c(0, 240, h - 22, &AF_S, b, OW_MID);
    }
}

/* KNOB k's label and value on the page (op.pg) */
static uint32_t ow_pg_kval(uint32_t k, const char **lb, char *v)
{
    const track_t *t = TSEL;
    uint32_t id = ow_pg_id(k, lb);
    const char *unit = "";
    if (id == 0xFFu) {
        str_cpy(v, "-", 14);
        *lb = "";
    } else if (id == OP_DEST) {
        str_cpy(v, ow_mname(t, ow_lfo_dest(t)), 14);
    } else if (id == OP_NFROM) {                           /* (Dec 27) NOTES */
        uint32_t fr = ow_nr_from(t, op.nrt);
        str_cpy(v, fr == MS_VEL ? "VELOCITY" : fr == MS_KEY ? "KEY" : fr == MS_RAND ? "RANDOM" : fr == MS_ENV ? "ENVELOPE" : N_MSRC[fr % MS_N], 14);
    } else if (id == OP_NTO) {
        str_cpy(v, ow_mname(t, ow_nr_to(t, op.nrt)), 14);
    } else if (id == OP_NRTE) {
        str_cpy(v, op.nrt ? "2 OF 2" : "1 OF 2", 14);
    } else if (id >= OP_DCHO && id <= OP_DINS) {           /* (Dec 26) DRUM FX */
        const uint8_t *f = ow_dfx[trk_index(t) % NPART][ow_dk_sel[trk_index(t) % NTRK] % DV_NLANE];
        if (id == OP_DINS && !t->p[P_ITYPE])
            str_cpy(v, "NONE", 14);
        else if (!f[id - OP_DCHO] || (id == OP_DINS && t->p[P_ITYPE] == IT_APAN))
            str_cpy(v, "TRACK", 14);
        else {
            fmt_int(v, (f[id - OP_DCHO] - 1) * 100 / 127);
            str_cpy(v + str_len(v), "%", 2);
        }
    } else if (id == P_LTRIG) {                            /* (Dec 26) LFO again: over with each new note, or flowing on */
        str_cpy(v, t->p[id] ? "FLOW" : "KEY", 14);
    } else if (id == P_LPOL) {
        str_cpy(v, t->p[id] ? "UP" : "BOTH", 14);
    } else if (id == P_LSYNC && !t->p[id]) {               /* RATE: no note value: page 2's SPEED */
        str_cpy(v, "FREE", 14);
    } else if (id == P_LRATE && op.pg == OP_LFO2 && t->p[P_LSYNC]) {   /* SPEED: RATE has it (a turn takes it back) */
        str_cpy(v, "TEMPO", 14);
    } else if (id == OP_DTUNE || id == OP_DDEC || id == OP_DTONE) {   /* (signed: 0 = the kit's own) */
        int32_t dv = ow_dk[trk_index(t) % NPART][ow_dk_sel[trk_index(t) % NTRK] % DV_NLANE][id == OP_DTUNE ? DK_TUNE : id == OP_DDEC ? DK_DECAY : DK_TONE];
        if (id != OP_DTUNE)
            dv = dv * 100 / 64;
        v[0] = dv > 0 ? '+' : 0;
        v[1] = 0;
        fmt_int(v + str_len(v), dv);
        if (id == OP_DTUNE && dv)
            str_cpy(v + str_len(v), " ST", 14 - str_len(v));
    } else if (id == OP_INS) {
        if (!t->p[P_ITYPE])
            str_cpy(v, "NONE", 14);
        else {
            fmt_int(v, t->p[P_IMIX] * 100 / 127);
            str_cpy(v + str_len(v), "%", 2);
        }
    } else if (id == OP_CMIX) {
        fmt_int(v, (127 - t->p[P_SLRATE]) * 100 / 127);
        str_cpy(v + str_len(v), "%", 2);
    } else if (id == P_LEVEL) {                        /* VOLUME: 0 .. 100 % (the prototype's; dB is hard to read) */
        ow_vol(v, t->p[P_LEVEL]);
    } else if (id == P_PAN) {                          /* the prototype's: C, L1 .. L50, R1 .. R50 */
        int32_t pn = t->p[P_PAN];
        if (!pn)
            str_cpy(v, "C", 14);
        else {
            v[0] = pn < 0 ? 'L' : 'R';
            fmt_int(v + 1, pn < 0 ? (-pn * 50 + 32) / 64 : (pn * 50 + 31) / 63);
        }
    } else {
        uint32_t rid = id == OP_DEPTH ? ow_lfo_did(ow_lfo_dest(t)) : id == OP_NAMT ? ow_nr(op.nrt) + 2u : id;
        if (ow_sy_param(t, rid)) {
            ow_sy_format(t, rid, v);
            unit = "";
        } else {
            param_format(track_desc(t, rid), id == OP_DEPTH ? ow_lfo_depth(t) : id == OP_NAMT ? ow_nr_amt(t, op.nrt) : t->p[rid], v, &unit);
        }
        if (unit && unit[0] && str_len(v) + str_len(unit) < 13u)
            str_cpy(v + str_len(v), unit, 14 - str_len(v));
    }
    return id;
}

static void ow_pg_draw(void)
{
    ow_theme();
    char v[4][14];
    const char *lb[4];
    uint32_t k, sb = 2166136261u, sk = 2166136261u, i;
    int32_t y, ch = OW_BAR_Y - OW_TOP;
    const track_t *t = TSEL;
    (void)ow_cpu();
    for (k = 0; k < 4u; k++) {
        (void)ow_pg_kval(k, &lb[k], v[k]);
        for (i = 0; v[k][i]; i++)
            sk = ow_hash(sk, (uint8_t)v[k][i]);
        sk = ow_hash(sk, (uint32_t)(uintptr_t)lb[k] ^ (ui.hot_t && ui.hot_col == k) << 1);
    }
    for (i = 0; i < P_COUNT; i++)
        sb = ow_hash(sb, (uint16_t)t->p[i]);
    sb = ow_hash(sb, op.pg | (uint32_t)op.edit2 << 4 | (uint32_t)song.sel << 5 | (uint32_t)t->eng_req << 8 |
                     (uint32_t)t->preset << 16 | (uint32_t)ow_quiet << 24 | (uint32_t)ow.solo << 28);
    sb = ow_hash(sb, ow.cpu_show);
    if (op.pg == OP_CHORD)                                 /* (its chord fades, a new one flares) */
        sb = ow_hash(sb, (uint32_t)chord_last[song.sel].gen << 8 ^ (hc.t && fm1_ms - (hc.t & ~1u) < 2600u ? fm1_ms / 90u : 0u));
    if (ui.force || sk != op.sig_bar) {
        op.sig_bar = sk;
        uint32_t l = ow_layer(ow_trk_cat(t));
        cv_begin(240, 240 - OW_BAR_Y, LY_BG[l]);         /* the prototype's knob bar: 12 px labels, 15 px values */
        for (k = 0; k < 4u; k++) {
            int32_t x = (int32_t)k * 60;
            uint16_t vc = !lb[k][0] ? LY_DIM[l] : (ui.hot_t && ui.hot_col == k) ? OW_FULL : LY_LIGHT[l];
            ow_text_c(x, 60, 0, &AF_S, lb[k], LY_DIM[l]);
            ow_text_c(x, 60, 11, text_w(&AF_M, v[k]) > OW_KNOB_W ? &AF_S : &AF_M, v[k], vc);
        }
        cv_blit(0, OW_BAR_Y);
    }
    if (ow_defer()) {                                      /* (a knob turning: the bar first, the picture after) */
        if (op.pg == OP_HOME && !OW_HOMEOFF())             /* (Dec 26: HOME's names now, both small; its world after) */
            hw_top(), hw_strip();
        return;
    }
    ow_body_ms = fm1_ms;
    if (op.pg == OP_HOME)                                  /* the prototype's HOME: its world, top bar, track strip */
        hw_home();
    else if (hw_fb_page())                                 /* .. its track pages' pictures */
        hw_page();
    else {                                                 /* (CHORD: its own body, under our top bar) */
        ch = OW_BAR_Y - HW_Y0;
        if (ui.force || sb != op.sig_body) {
            op.sig_body = sb;
            for (y = 0; y < ch; y += 96) {
                int32_t hh = ch - y < 96 ? ch - y : 96;
                cv_begin(240, (uint32_t)hh, OW_BLACK);
                cv_oy = -y;
                ow_pg_body(ch);
                cv_oy = 0;
                cv_blit(0, (uint32_t)(HW_Y0 + y));
            }
        }
        hw_top();
        ui.head_sig = 0;
    }
}

#if BOARD_SMK37
static int smk_fill_on(void);                              /* (smk_pads.c) */
static const uint8_t SMK_PERF_HUE[8] = {SMK_C_TEAL, SMK_C_BLUE, SMK_C_YELLOW, SMK_C_PINK,   /* LP HP, the effects, FILL */
                                        SMK_C_TEAL, SMK_C_VIOLET, SMK_C_ORANGE, SMK_C_PINK};   /* SWEEP REPEAT AGAIN TO END */
#ifdef STYLE_LOOK
#define OW_TRKC(k) pg_trk(k)                               /* a track's colour */
#else
#define OW_TRKC(k) LY_COL[ow_layer(ow_trk_cat(&trk[(k) & 3u]))]
#endif
/* a pad's place: lit, filled with its colour; else its colour's letters on a shade of it */
static void smk_tile(int32_t x, int32_t y, int32_t w, int32_t h, const char *s, uint16_t c, uint32_t lit, uint32_t there)
{
    uint16_t bg = lit ? c : ux_mix(OW_BLACK, there ? c : OW_FULL, there ? 26 : 12);
    cv_rect(x, y, w, h, bg);
    OW_ON(bg, ow_text_c(x, w, y + (h - 14) / 2, &AF_S, s, lit ? OW_BLACK : there ? c : HW_DIMT));
}
#endif
static void ow_mute_draw(void)                             /* hold HOME: the prototype's PERFORM (MUTE) */
{
    char b[24];
    uint32_t k, sig = 2166136261u, now = fm1_ms, held = 0, q, nb = ow_nbars(), cur = TSEL->seq_idx / 16u;
    int32_t y, ch = OW_BAR_Y - HW_Y0;
    ow_theme();
    for (q = 0; q < 27u; q++)
        if ((ow.thr >> q) & 1u)
            held |= 1u << key_place(q);
    for (k = 0; k < NTRK; k++) {                           /* (the meters: every ~90 ms) */
        float v = hw_rms(k);
        hw.lvs[k] += (v - hw.lvs[k]) * (v > hw.lvs[k] ? 0.6f : 0.22f);
        sig = ow_hash(sig, (uint32_t)trk[k].p[P_LEVEL] | (uint32_t)trk[k].eng_req << 8 | (uint32_t)trk[k].preset << 16 |
                               (uint32_t)trk[k].p[P_SLCR] << 24);
    }
    sig = ow_hash(sig, ow.mute | (uint32_t)ow.solo << 4 | (uint32_t)song.sel << 7 | held << 12 | (uint32_t)song.playing << 20);
    for (k = 0; k < 4u; k++)                               /* (the knob bar: the sound's four, the one turning) */
        sig = ow_hash(sig, (uint16_t)TSEL->p[OW_MIXP[k & 3u]] | (uint32_t)(ui.hot_t && ui.hot_col == k) << 16);   /* (the mix's
                                                            * four, Dec 10) */
    sig = ow_hash(sig, song.playing ? TSEL->seq_idx : 0u);
    sig = ow_hash(sig, now / 90u);
    sig = ow_hash(sig, bend_off | (uint32_t)bend_all << 1);
#if BOARD_SMK37
    sig = ow_hash(sig, smk_seen);
#endif
    if (!ui.force && sig == ow.sig_body)
        return;
    ow.sig_body = sig;
    hw_top();
    for (y = 0; y < ch; y += 96) {
        int32_t hh = ch - y < 96 ? ch - y : 96;
        cv_begin(240, (uint32_t)hh, OW_BLACK);
        cv_oy = -y;
        {
            char nw[24], nx[24];
            if (ow_song_status(nw, nx)) {                  /* (round 2) a song playing: now and next, large */
                uint16_t lc = LY_LIGHT[ow_layer(ow_trk_cat(TSEL))];
                cv_text(8, 2, &AF_M, nw, HW_WHITE);
                cv_text_r(232, 2, &AF_M, nx, lc, OW_BLACK);
            } else
                cv_text(8, 4, &AF_S, "PERFORM", HW_DIMT);
        }
        for (k = 0; k < NTRK; k++) {                       /* the four tracks: number, sound, its CIRCUIT, MUTE / SOLO, a meter */
            int32_t yy = 22 + (int32_t)k * 22, tx = 196;
            uint32_t li = ow_layer(ow_trk_cat(&trk[k])), a = !((ow_quiet >> k) & 1u), sel = k == song.sel;
            const char *tag = ((ow.solo >> k) & 1u) ? "SOLO" : (ow.mute >> k) & 1u ? "MUTE" : "";
            float r = hw.lvs[k], lv = a && r > 0.0005f ? sat((6.0206f * sy_flog2(r) + 54.0f) / 42.0f) : 0.0f;
            if (sel) {
                cv_rect(4, yy, 232, 21, OW_SELBG(li));
#ifndef STYLE_LOOK
                cv_rect(4, yy, 2, 21, LY_COL[li]);
#endif
            }
            b[0] = (char)('1' + k);
            b[1] = 0;
#ifdef STYLE_LOOK
            {                                              /* the track's number in its colour */
                uint16_t bc = a ? pg_trk(k) : ux_mix(OW_BLACK, pg_trk(k), 30);
                cv_rect(4, yy, 18, 21, bc);
                cv_free_text(13 - text_w(&AF_M, b) / 2, yy + 1, &AF_M, b, a ? pg_on(k) : OW_FULL, bc, 18);
            }
#else
            cv_text(12, yy + 1, &AF_M, b, a ? LY_COL[li] : OW_RGB(0x2a, 0x33, 0x3d));
#endif
            if (tag[0])
                tx = cv_text_r(196, yy + 4, &AF_S, tag, ((ow.solo >> k) & 1u) ? OW_GREEN : OW_MUTE, sel ? OW_SELBG(li) : OW_BLACK) - 6;
            if (trk[k].p[P_SLCR] || bend_all) {            /* its CIRCUIT: the bend's badge, on its own row (Dec 26: the
                                                            * one it plays; dim while they are off) */
                char sb[5];
                int32_t bw, off = bend_off && !bend_all;
                str_cpy(sb, N_SLCR[bend_src(&trk[k])->p[P_SLCR] % (int32_t)(sizeof N_SLCR / sizeof N_SLCR[0])], 5);
                bw = ow_text_sp_w(&AF_S, sb, 1) + 10;
                tx -= bw;
                uint16_t bb = off ? OW_GR(0x1c, 0x22, 0x29) : OW_YELLOW;
                cv_rect(tx, yy + 3, bw, 15, bb);
#ifdef STYLE_LOOK
                OW_ON(bb, ow_text_sp(tx + 5, yy + 4, &AF_S, sb, off ? HW_DIMT : pg_on(0), 1));
#else
                OW_ON(bb, ow_text_sp(tx + 5, yy + 4, &AF_S, sb, off ? HW_DIMT : HW_BAR, 1));
#endif
                tx -= 6;
            }
            sound_name(&trk[k], b);
            cv_free_text(28, yy + 4, &AF_S, b, a ? (sel ? LY_LIGHT[li] : HW_WHITE) : HW_DIMT, sel ? OW_SELBG(li) : OW_BLACK, tx - 28 - 4);
#ifdef STYLE_LOOK
            cv_rect(202, yy + 9, 30, 2, ux_mix(OW_BLACK, OW_FULL, 25));
            if (lv > 0.03f) cv_rect(202, yy + 7, (int32_t)(30.0f * lv), 6, pg_trk(k));
#else
            cv_rect(202, yy + 8, 30, 5, OW_RGB(0x10, 0x15, 0x1c));
            cv_rect(202, yy + 8, (int32_t)(30.0f * lv), 5, ux_mix(OW_RGB(0x10, 0x15, 0x1c), LY_COL[li], (int32_t)(40.0f + 60.0f * lv)));
#endif
        }
#if BOARD_SMK37
        for (q = 0; q < 12u; q++) {                        /* the pads as they lie, in their colours: the parts (SCALE held:
                                                            * the tracks alone), then the four beside the mutes */
            static const char *const NM[2][4] = {{"LP", "HP", STYLE_EFFECT_TITLE, "FILL"}, {"SWEEP", "REPEAT", "AGAIN", "TO END"}};
            uint32_t c = q & 3u, more = smk_seen == SMK_PERF2, on, off = 0, sn = ar_sec_now(), sq = ar_sec_next();
            uint16_t col = q < 8u ? SMK_PAL[SMK_C_PART + q] : SMK_PAL[SMK_PERF_HUE[more ? 4u + c : c]];
            char l1[8] = {ARR_LETTER[q % ARR_NSEC], 0};
            if (more && q < 8u) {
                if (q < 4u) {
                    str_cpy(l1, "SOLO 1", sizeof l1);
                    l1[5] = (char)('1' + q);
                    smk_tile(4 + 58 * (int32_t)c, 114, 57, 20, l1, OW_TRKC(q), (ow.solo >> q) & 1u, 1);
                }
                continue;
            }
            if (q < 8u) {
                off = !arr_sec_used(q);
                on = q == sq ? (fm1_ms >> 8) & 1u : q == sn;
            } else {
                on = more ? (c == 0u ? (held >> 2) & 1u : c == 1u && ar.extra) : c < 2u ? (held >> c) & 1u
                                 : c == 2u ? (bend_all || (!bend_off && ow_cx_any())) : smk_fill_on();
                off = more && (c == 1u || c == 3u) && !arr_song();
            }
            smk_tile(q < 8u ? 4 + 29 * (int32_t)q : 4 + 58 * (int32_t)c, q < 8u ? 114 : 138, q < 8u ? 28 : 57, 20, q < 8u ? l1 : NM[more][c], col, on, !off);
        }
        if (0)
#endif
        for (q = 0; q < OW_NTHR; q++) {                    /* the upper keys' eleven: FILTER RHYTHM on the first row, SPACE
                                                            * and STOP on the second, a family's cells together */
            static const uint8_t X0[OW_NTHR] = {4, 32, 60, 110, 150, 196, 4, 42, 94, 126, 188};   /* (Dec 16: LP HP SWEEP PREV
                                                          * AGAIN NEXT, then LOOP REPEAT FILL CIRCUIT TO END) */
            static const uint8_t W[OW_NTHR] = {26, 26, 46, 38, 44, 40, 36, 50, 30, 60, 48};
            int32_t yy = 114 + (q < 6u ? 0 : 24), on = q < 3u ? (int32_t)((held >> q) & 1u)
                                                          : q == 6u ? (ar.loop || ar.qloop == 1u) : q == 7u ? ar.extra != 0u
                                                          : q == 9u ? (bend_all || (!bend_off && ow_cx_any())) : 0;   /* (Dec 16) */
#ifdef STYLE_LOOK
            cv_rect(X0[q], yy, W[q], 20, on ? OW_FULL : HW_BAR);
            OW_ON(on ? OW_FULL : HW_BAR, ow_text_c(X0[q], W[q], yy + 3, &AF_S, OW_THR_NAME[q], on ? OW_BLACK : HW_WHITE));
#else
            {
                uint16_t kb = on ? LY_LIGHT[ow_layer(ow_trk_cat(TSEL))] : OW_RGB(0x0d, 0x11, 0x17);
                cv_rect(X0[q], yy, W[q], 20, kb);
                OW_ON(kb, ow_text_c(X0[q], W[q], yy + 3, &AF_S, OW_THR_NAME[q], on ? HW_BAR : HW_DIMT));
            }
#endif
        }
        {                                                  /* the phrase: a segment a bar, the playing one filling */
            int32_t w = 232 / (int32_t)(nb ? nb : 1), yy = 166;
            char m[48];
            int sng = song.playing && ar.on && arr_song() && !ar.loop;   /* (round 2) a song: its rows to scale */
            if (sng)
                ow_song_strip(4, yy, 232, 4);
            for (q = 0; q < nb && !sng; q++) {
                int32_t x = 4 + (int32_t)q * w;
                cv_rect(x + 1, yy, w - 2, 4, OW_GR(0x23, 0x2c, 0x36));
                if (song.playing && q <= cur)
                    cv_rect(x + 1, yy, q == cur ? (w - 2) * (int32_t)(TSEL->seq_idx % 16u + 1u) / 16 : w - 2, 4,
                            q == cur ? LY_LIGHT[ow_layer(ow_trk_cat(TSEL))] : ux_mix(OW_GR(0x23, 0x2c, 0x36), LY_COL[ow_layer(ow_trk_cat(TSEL))], 40));
            }
            m[0] = 0;
            if (bend_all) {                                /* (Dec 26) CIRCUIT held */
                str_cpy(m, N_SLCR[TSEL->p[P_SLCR] % (int32_t)(sizeof N_SLCR / sizeof N_SLCR[0])], sizeof m);
                str_cpy(m + str_len(m), " ON ALL TRACKS", sizeof m - str_len(m));
            } else if (held) {
                for (q = 0; q < OW_NTHR; q++)
                    if ((held >> q) & 1u) {
                        if (m[0])
                            str_cpy(m + str_len(m), " + ", sizeof m - str_len(m));
                        str_cpy(m + str_len(m), OW_THR_NAME[q], sizeof m - str_len(m));
                    }
            } else if (sng) {                              /* (round 2) the song: its row, the time (now and next: the
                                                            * header) */
                str_cpy(m, "ROW ", sizeof m);
                fmt_int(m + str_len(m), (int32_t)ar.row + 1);
                str_cpy(m + str_len(m), " / ", sizeof m - str_len(m));
                fmt_int(m + str_len(m), (int32_t)arr.nrow);
                str_cpy(m + str_len(m), " \xb7 ", sizeof m - str_len(m));
                ow_arr_time(m + str_len(m), ar_done());
                str_cpy(m + str_len(m), " / ", sizeof m - str_len(m));
                ow_arr_time(m + str_len(m), arr_bars());
#if BOARD_SMK37
            } else if (song.playing && ar.on) {            /* (the part, and the next, are above) */
                str_cpy(m, CN_PERF, sizeof m);
#endif
            } else if (song.playing && ar.on) {            /* (Dec 16) a LOOP */
                char nw[24], nx[24];
                ow_song_status(nw, nx);
                str_cpy(m, nw, sizeof m);
                str_cpy(m + str_len(m), "  >  ", sizeof m - str_len(m));
                str_cpy(m + str_len(m), nx, sizeof m - str_len(m));
            } else if (song.playing) {
                str_cpy(m, "BAR ", sizeof m);
                fmt_int(m + str_len(m), (int32_t)(cur % (nb ? nb : 1u)) + 1);
                str_cpy(m + str_len(m), " OF ", sizeof m - str_len(m));
                fmt_int(m + str_len(m), (int32_t)nb);
                str_cpy(m + str_len(m), " \xb7 " CN_BARS, sizeof m - str_len(m));
            } else
                str_cpy(m, CN_PERF, sizeof m);
            ow_text_c(0, 240, yy + 10, &AF_S, m, held || bend_all ? LY_LIGHT[ow_layer(ow_trk_cat(TSEL))] : HW_DIMT);
        }
        cv_oy = 0;
        cv_blit(0, (uint32_t)(HW_Y0 + y));
    }
    {                                                      /* the knob bar: the mix's four (Dec 10: VOLUME PAN CIRCUIT
                                                            * WIDTH, as HOME's) */
        const char *lb[4];
        char v[4][14];
        uint8_t pg = op.pg;
        op.pg = OP_HOME;
        for (k = 0; k < 4u; k++)
            (void)ow_pg_kval(k, &lb[k], v[k]);
        op.pg = pg;
        ow_kbar(lb, v, 0);
    }
}

static void ow_home_open(void) { ow_pg_open(OP_HOME); }
static int ow_head_own(void) { return op.pg != OP_NONE && !ow_seq_on(); }   /* (our pages: the prototype's top bar) */   /* (ui_draw.c: nothing else open) */
static uint32_t ow_pg_btn(void)                            /* the page's button (its LED) */
{
    static const uint8_t B[OP_N] = {B_HOME, B_HOME, B_ENV, B_FX, B_EDIT, B_LFO, B_ARP, B_ARP, B_EDIT, B_EDIT, B_LFO, B_FX, B_LFO};
    return B[op.pg % OP_N];
}


/* --------------------------------------------------------- PRESETS --- */
/* PRESETS: one list: KITS (ours, the prototype's order), the prototype's 14 categories (their sounds in
 * its order: gen_sy_tables.py OW_LIST), USER (the saved sounds). Turning steps a sound (it wraps), with OCT held a
 * whole category (the octave stays as it was); the screen says "CATEGORY  NAME" */
#if !FELUCCA_SLICE
/* (Dec 22: the genre kits first) COLD MACHINE, BODY, INDUSTRIAL, NEON 84, ELECTRO 09, ITALO, ANALOG 80, WITCH,
 * SK-ONE, RHYTHM 78, GLITCH POP, MICRO CUTS, ACOUSTIC (eng_drum.c DRUM_PRESETS; songs and sounds keep the preset's number) */
static const uint8_t OW_KIT[] = {STYLE_KIT_ORDER};
#define OW_KITS ((uint32_t)sizeof OW_KIT)
static uint32_t ow_nuser(void) { return up_count(); }
#if FM1SK_P600
#define OW_NP6 0u                                          /* (Dec 3: the trial categories, retired: the library's sounds are in OW_LIST) */
#else
#define OW_NP6 0u
#endif
#if FM1SK_JUNO
#define OW_NJU 0u
#else
#define OW_NJU 0u
#endif
#if FM1SK_JP
#define OW_NJP 0u
#else
#define OW_NJP 0u
#endif
/* (Dec 9) SAMPLES, after USER: each user sample slot that holds a sound
 * (uploaded with the web editor: eng_sample.c), played by SAMPLE across the keys. Entry k: 0x80 | the slot */
#define OW_SAMPLES (!OW_LEAN)   /* (Hyperlands, Dec 16: no sampling: no SAMPLES in PRESETS) */
#if OW_SAMPLES
static uint32_t ow_nsmp(void)
{
    uint32_t k, n = 0;
    for (k = 0; k < SMP_USER_SLOTS; k++)
        n += usr_nz[k] != 0u;
    return n;
}
static void ow_smp_name(uint32_t slot, char *b, uint32_t n)   /* "USR1", or the name it was uploaded with */
{
    const smp_user_hdr_t *h = (const smp_user_hdr_t *)(const void *)smp_user_xip(slot % SMP_USER_SLOTS);
    uint32_t i;
    for (i = 0; i < 8u && i + 1u < n && h->name[i] >= ' ' && h->name[i] < 127; i++)
        b[i] = h->name[i] >= 'a' && h->name[i] <= 'z' ? (char)(h->name[i] - 32) : h->name[i];
    b[i] = 0;
    while (i && b[i - 1u] == ' ')
        b[--i] = 0;
    if (!b[0]) {
        str_cpy(b, "USR", n);
        fmt_int(b + 3, (int32_t)(slot % SMP_USER_SLOTS) + 1);
    }
}
#else
static uint32_t ow_nsmp(void) { return 0; }
#endif
static uint32_t ow_list_n(void) { return OW_KITS + OW_NLIST + OW_NP6 + OW_NJU + OW_NJP + ow_nuser() + ow_nsmp(); }
/* entry n: its engine (NENGINES: a user sound, *k its slot), *k its preset, *c its category (0 KITS, 1..14, 15 USER) */
static uint32_t ow_list_at(uint32_t n, uint32_t *k, uint32_t *c)
{
    uint32_t u;
    if (n < OW_KITS) {
        *k = OW_KIT[n];
        *c = 0;
        return ENGI_DRUM;
    }
    n -= OW_KITS;
    if (n < OW_NLIST) {
        *k = OW_LIST[n][2];
        *c = 1u + OW_LIST[n][0];
        return OW_LIST[n][1];
    }
    n -= OW_NLIST;
#if FM1SK_P600
    if (n < OW_NP6) {                                      /* PROPHET: the Prophet-600's programs */
        *k = n;
        *c = 1u + OW_NCAT;
        return ENGI_P600;
    }
    n -= OW_NP6;
#endif
#if FM1SK_JUNO
    if (n < OW_NJU) {                                      /* JUNO: the Juno-106's programs */
        *k = n;
        *c = 2u + OW_NCAT;
        return ENGI_JUNO;
    }
    n -= OW_NJU;
#endif
#if FM1SK_JP
    if (n < OW_NJP) {                                      /* SUPERSAW: the JP-8000's programs */
        *k = n;
        *c = 3u + OW_NCAT;
        return ENGI_JP;
    }
    n -= OW_NJP;
#endif
    *c = 4u + OW_NCAT;
    for (u = 0; u < UP_SLOTS; u++)
        if (up_used(u) && !n--) {
            *k = u;
            return NENGINES;
        }
#if OW_SAMPLES
    *c = 5u + OW_NCAT;                                     /* (Dec 9) SAMPLES: the user slots that hold a sound */
    for (u = 0; u < SMP_USER_SLOTS; u++)
        if (usr_nz[u] && !n--) {
            *k = 0x80u | u;
            return ENGI_SAMPLE;
        }
#endif
    *c = 4u + OW_NCAT;
    *k = 0;
    return NENGINES;
}
static uint32_t ow_cat_of(uint32_t n) { uint32_t k, c; (void)ow_list_at(n, &k, &c); return c; }
static const char *ow_cat_name(uint32_t c) { return !c ? "KITS" : c <= OW_NCAT ? OW_CAT[c - 1u] : c == 1u + OW_NCAT ? "PROPHET" : c == 2u + OW_NCAT ? "JUNO" : c == 3u + OW_NCAT ? "SUPERSAW" : c == 5u + OW_NCAT ? "SAMPLES" : "USER"; }
static uint32_t ow_list_pos(void)                          /* the selected track's sound in the list; ow_list_n: none */
{
    uint32_t n = ow_list_n(), i, k, c, u = user_of(TSEL);
    if (u < UP_SLOTS)                                      /* (Dec 22) a user sound: its place among the used slots */
        return OW_KITS + OW_NLIST + OW_NP6 + OW_NJU + OW_NJP + up_rank(u);
    for (i = 0; i < n; i++) {
        uint32_t e = ow_list_at(i, &k, &c);
        if (e == ENGI_SAMPLE && (k & 0x80u)) {             /* (a user sample: its slot is the SET) */
            if (TSEL->eng_req == ENGI_SAMPLE && TSEL->p[P_E0] == (int16_t)(SMP_NSETS + (k & 3u)))
                return i;
            continue;
        }
        if (e == TSEL->eng_req && k == TSEL->preset)
            return i;
    }
    return n;
}
static void ow_presets_turn(int32_t s)
{
    uint32_t n = ow_list_n(), cur = ow_list_pos(), k, c, e;
    uint32_t octs = 1u << panel.btn[B_OCTDN] | 1u << panel.btn[B_OCTUP];
    char b[24];
    if (ui_btn & octs) {                            /* OCT held: a category a detent (they wrap) */
        uint32_t cc, first, j;
        song.octave = ow.oct_free;                         /* (the press that is a hold: no octave) */
        cur = cur >= n ? 0u : cur;
        first = cur;                                       /* (a category's sounds are together in the list) */
        while (first && ow_cat_of(first - 1u) == ow_cat_of(cur))
            first--;
        if (s > 0) {
            for (j = first; j < n && ow_cat_of(j) == ow_cat_of(first); j++)
                ;
            cur = j < n ? j : 0u;
        } else {
            j = first ? first - 1u : n - 1u;
            cc = ow_cat_of(j);
            while (j && ow_cat_of(j - 1u) == cc)
                j--;
            cur = j;
        }
    } else {
        cur = cur >= n ? (s > 0 ? 0u : n - 1u) : (cur + n + (s > 0 ? 1u : n - 1u)) % n;
    }
    e = ow_list_at(cur, &k, &c);
    if (e == NENGINES) {
        up_load(k);
        up_name(k, b);
#if OW_SAMPLES
    } else if (e == ENGI_SAMPLE && (k & 0x80u)) {          /* (Dec 9) a user sample: SAMPLE, its SET the slot */
        if (e != TSEL->eng_req)
            select_engine(e);
        apply_preset(0);
        TSEL->p[P_E0] = (int16_t)(SMP_NSETS + (k & 3u));
        ow_smp_name(k & 3u, b, sizeof b);
#endif
    } else {
        if (e != TSEL->eng_req)
            select_engine(e);
        apply_preset(k);
        str_cpy(b, ENGINES[e]->presets[k].name, sizeof b);
    }
    ui_say(ow_cat_name(c), "  ");
    str_cpy(ui.msg + str_len(ui.msg), b, sizeof ui.msg - str_len(ui.msg));
    if (ui_btn & octs) {                            /* (Dec 16) the bank box in the middle of the screen */
        ow.bank_t = fm1_ms | 1u;
        ow.bank_c = (uint8_t)c;
    }
}
/* (Dec 16)
 * while OCT is held after a jump, and 1.2 s after: the bank's name, large, in its
 * layer's colour; drawn over whatever page is open (ui_draw.c), the page drawn again when it goes */
static uint8_t ow_bank_shown;                              /* the category the box last sent itself for, + 1 (0: none) */
/* (Dec 16) the bank's family, then the bank: BASS: DRIVE; a family
 * named as its bank alone (LEAD, PAD) once */
static void ow_bank_label(uint32_t c, char *b, uint32_t n)
{
#ifdef STYLE_BANK_FAMILIES
    static const char *const FAM[OW_NCAT] = {STYLE_BANK_FAMILIES};
#else
    static const char *const FAM[] = {"BASS", "BASS", "BASS", "BASS", "LEAD", "LEAD", "LEAD", "PAD", "KEYS", "KEYS", "PAD",
                                      "KEYS", "TEXTURE", "TEXTURE"};   /* (OW_CAT's 14, tools/library.py) */
#endif
    const char *nm = ow_cat_name(c), *f = !c ? "DRUMS" : c <= OW_NCAT && c - 1u < sizeof FAM / sizeof FAM[0] ? FAM[c - 1u]
                                        : c <= OW_NCAT + 3u ? "SYNTH" : 0;
    b[0] = 0;
    if (f && !str_eq(f, nm)) {
        str_cpy(b, f, n);
        str_cpy(b + str_len(b), ": ", n - str_len(b));
    }
    str_cpy(b + str_len(b), nm, n - str_len(b));
}
static void ow_bank_paint(int32_t x, int32_t y)            /* the box at canvas (x, y) */
{
#ifdef STYLE_LOOK                                          /* the look's own box: each bank its own colour */
    char lb[32];
    ow_bank_label(ow.bank_c, lb, sizeof lb);
    pg_bank_box(x, y, ow.bank_c, lb);
#else
    uint32_t l = ow_layer(ow.bank_c == 4u + OW_NCAT ? ow_trk_cat(TSEL) : ow.bank_c);   /* (USER: the sound it lands on) */
    uint16_t bg = cv_bg;
    cv_rect(x, y, OW_BANK_W, OW_BANK_H, LY_BG[l]);
    cv_frame(x, y, OW_BANK_W, OW_BANK_H, LY_COL[l]);
    cv_frame(x + 1, y + 1, OW_BANK_W - 2, OW_BANK_H - 2, LY_COL[l]);
    cv_bg = LY_BG[l];                                      /* (the text's edges blend into the box) */
    ow_text_c(x, OW_BANK_W, y + 6, &AF_S, "SOUND BANK", LY_DIM[l]);
    {
        char b[32];
        ow_bank_label(ow.bank_c, b, sizeof b);
        ow_text_c(x, OW_BANK_W, y + 22, &AF_M, b, LY_LIGHT[l]);
    }
    cv_bg = bg;
#endif
}
/* (gfx.c cv_over) a strip about to go to the screen at (bx, by): the box's part of it painted in */
static void ow_bank_over(uint32_t bx, uint32_t by)
{
    int32_t oy = cv_oy;
    int16_t c0 = cv_cy0, c1 = cv_cy1;
    if (!ow.bank_t || (int32_t)bx >= OW_BANK_X + OW_BANK_W || (int32_t)(bx + cv_w) <= OW_BANK_X
        || (int32_t)by >= OW_BANK_Y + OW_BANK_H || (int32_t)(by + cv_h) <= OW_BANK_Y)
        return;
    cv_oy = 0;
    cv_cy0 = 0;
    cv_cy1 = (int16_t)cv_h;
    ow_bank_paint(OW_BANK_X - (int32_t)bx, OW_BANK_Y - (int32_t)by);
    cv_oy = oy;
    cv_cy0 = c0;
    cv_cy1 = c1;
}
static int ow_bank_box(void)                               /* 1: it went, the page is to be drawn whole */
{
    uint32_t octs = 1u << panel.btn[B_OCTDN] | 1u << panel.btn[B_OCTUP];
#if BOARD_SMK37
    cv_over = smk_over;                                    /* (that box and the SMK-37's own) */
#else
    cv_over = ow_bank_over;
#endif
    if (!ow.bank_t) {
        ow_bank_shown = 0;
        return 0;
    }
    if (!(ui_btn & octs) && fm1_ms - ow.bank_t > 1200u) {
        ow.bank_t = 0;
        ow_bank_shown = 0;
        hw.sig_strip = hw.sig_top = 0;
        return 1;
    }
    if (ow_bank_shown == ow.bank_c + 1u && !ui.force)      /* (sent already: the strips under it carry it from here) */
        return 0;
    ow_bank_shown = (uint8_t)(ow.bank_c + 1u);
    cv_begin(OW_BANK_W, OW_BANK_H, OW_BLACK);              /* (cv_blit paints the box in: ow_bank_over) */
    cv_blit(OW_BANK_X, OW_BANK_Y);
    return 0;
}
#endif

/* ------------------------------------------------------------- GLO --- */
/* GLO, the device's settings: twelve pages of up to four settings, a knob each; tap GLO (or turn SELECT) for the
 * next page; hold GLO: MIDI LEARN on / off (GLO held + SELECT: the tempo, as before). Felucca's MENU rows underneath
 * (menu_items.c: their values, names, steps, what a change does; saved as MENU saves them), the song's CLOCK IN, and
 * the actions (LEARN CLEAR, CLEAR ALL: Felucca's dialogs; CALIBRATION: its setup screen). INFO: what the device is
 * doing. Not yet: CLOCK OUT, NOTES OUT, SYNC START (new work) */
enum { GK_NONE, GK_MENU, GK_G, GK_LEARN, GK_LCLEAR, GK_CLRALL, GK_CALIB, GK_OWP, GK_VEL, GK_BW };   /* (GK_OWP: a bit of ow_prefs,
                                                       * id its bit; bit 1 is NOTES OUT OFF: its ON is 0) */
/* CLOCK OUT, NOTES OUT, SYNC START: a byte of the settings (DIGITAL's favourites row, bytes 15.. unused: favorites.c),
 * copied each pass to fx.c ow_mout */
#define ow_prefs (favorites.factory[ENGI_DIGITAL][31])
#ifdef FM1_CPU1_MARK                                       /* (Dec 17) the second core's state for INFO (the chip's code:
                                                            * fm1_cpu1.h; the host has none) */
#define OW_C1_ALIVE fm1_cpu1_on
#define OW_C1_WHY fm1_cpu1_gave_up
#else
#define OW_C1_ALIVE 0u
#define OW_C1_WHY 0u
#endif
#if FELUCCA_CPU2
#define OW_C1_MODE c1_mode
#else
#define OW_C1_MODE 0u
#endif
#define OWP_CPU2_SET 0x80u                                 /* (Dec 10) 2ND CORE's default (ON) applied once (main.c) */
/* (Dec 31) SCREEN: B & W, every screen in white on black: a bit of ow_prefs; the SMK-37 has its VELOCITY there (GK_VEL), so
 * the byte before it, which nothing used */
#if BOARD_SMK37
#define ow_bw_byte (favorites.factory[ENGI_DIGITAL][30])
#define OWP_BW 0x01u
#else
#define ow_bw_byte ow_prefs
#define OWP_BW 0x08u
#endif
#define OWP_SERIAL_SET 0x40u                               /* (Dec 21) SERIAL's default (OFF) applied once (main.c) */
typedef struct { uint8_t kind, id; const char *lb, *say; } ow_gi_t;
#define OW_GLO_N 12u
static const char *const OW_GLO_PAGE[OW_GLO_N] = {"GUIDE", "AUDIO", "CLICK", "CLOCK", "MIDI", "CHANNELS", "CONTROL",
                                                  "SCREEN", "LEDS", "SYSTEM", "RESET", "INFO"};
/* (Dec 18) GUIDE, GLO's
 * first page: what each screen's buttons, keys and knobs do, a topic at a time (KNOB 1), scrolled with KNOB 2; it opens
 * on the topic of the screen GLO was tapped from. Written from the manual: keep the two together.
 * A topic: its name, then rows "LABEL|what it does" (the text wraps) */
static const char *const OW_GUIDE[] = {STYLE_GUIDE};
#define OW_NGUIDE (sizeof OW_GUIDE / sizeof OW_GUIDE[0])
#define OW_GD_VIS ((uint32_t)((OW_BAR_Y - HW_Y0 - 16 - 36) / 16 + 1))   /* (the rows the page shows) */
enum { GD_BASICS, GD_HOME, GD_PERFORM, GD_SEQ, GD_DRUMS, GD_SONG, GD_ARR, GD_FX, GD_SOUND, GD_ARP, GD_SAVE, GD_GLO };
static uint8_t ow_gd, ow_gd_sc, ow_gd_rows;            /* the topic, its scroll (rows), its rows drawn last */
static uint8_t ow_gd_last;                              /* the screen's topic before GLO went down (its press sends the
                                                         * page underneath back to HOME) */
static int ow_fx_on(void);
static int ow_save_on(void);
static uint32_t ow_gd_here(void);
/* (ui_input.c, before the buttons' handlers: GLO's press sends the page underneath back to HOME) the screen's topic as
 * GLO goes down */
static void ow_gd_note(uint32_t pressed)
{
    if (!ow.glo && (pressed & 1u << panel.btn[B_GLO]))
        ow_gd_last = (uint8_t)ow_gd_here();
}
/* the topic for where GLO was opened from (before it opens: the pages' own flags still say) */
static uint32_t ow_gd_here(void)
{
    if (ow_mute_on())
        return GD_PERFORM;
    if (ow_fx_on())
        return GD_FX;
    if (ow_save_on())
        return GD_SAVE;
    if (ow_seq_on())
        return ow.seq_view ? (ow.spg ? GD_ARR : GD_SONG) : drum_track(TSEL) ? GD_DRUMS : GD_SEQ;
    if (ow_pg_on())
        return op.pg == OP_HOME ? GD_HOME : op.pg == OP_FX || op.pg == OP_DFX ? GD_FX : op.pg == OP_ARP || op.pg == OP_CHORD ? GD_ARP : GD_SOUND;
    return GD_BASICS;
}
#if BOARD_SMK37                                            /* (ui_input.c panel_setup: the FM-1's) */
#define OW_GCAL {GK_NONE, 0, "", ""}
#define OW_GVEL {GK_VEL, 0, "VELOCITY", "how hard keys and pads must be hit"}   /* (bits 3 and 4 of ow_prefs: fm1_vel_mode) */
#else
#define OW_GVEL {GK_NONE, 0, "", ""}
#define OW_GCAL {GK_CALIB, 0, "CALIBRATE", "recalibrate the knobs and keys"}
#endif
static const ow_gi_t OW_GLO[OW_GLO_N][4] = {
    {{GK_NONE, 0, "", ""}, {GK_NONE, 0, "", ""}, {GK_NONE, 0, "", ""}, {GK_NONE, 0, "", ""}},   /* (GUIDE: its own) */
    {{GK_MENU, MI_LOWCUT, "SPK EQ", "tone of the built-in speaker"},
     {GK_MENU, MI_USB, "USB LVL", "USB audio: follows MASTER, or fixed"},
     {GK_MENU, MI_TUNE, "TUNE", "fine-tune every track, in cents"}, OW_GVEL},
    {{GK_MENU, MI_CLICK, "CLICK", "metronome: off, recording only, always"},
     {GK_MENU, MI_CLKLVL, "LEVEL", "click volume"},
     {GK_MENU, MI_COUNTIN, "COUNT-IN", "bars of click before recording"},
     {GK_OWP, 4, "SYNC", "the first key you play starts the song"}},
    {{GK_G, G_CLOCK, "CLOCK IN", CN_CLKIN},
     {GK_OWP, 1, "CLK OUT", "send clock, start and stop to other gear"},
     {GK_OWP, 2, "NOTE OUT", "each track's notes on its MIDI channel"},
     {GK_OWP, 0x20, "LINK", "load the same song number on both"}},
    {{GK_MENU, MI_MIDIIN, "MIDI IN", "which tracks incoming MIDI plays"},
     {GK_MENU, MI_MFOLLOW, "AUTO SEL", "a new MIDI channel selects its track"},
     {GK_LEARN, 0, "LEARN", "turn a knob here, then a controller knob"}, {GK_NONE, 0, "", ""}},
    {{GK_MENU, MI_TCH1, "T1 CH", "track 1's MIDI channel"},
     {GK_MENU, MI_TCH2, "T2 CH", "track 2's MIDI channel"},
     {GK_MENU, MI_TCH3, "T3 CH", "track 3's MIDI channel"},
     {GK_MENU, MI_TCH4, "T4 CH", "track 4's MIDI channel"}},
    {{GK_MENU, MI_HOLD, "LONG PRESS", "how long a long press takes"},
     {GK_MENU, MI_ACCEL, "ACCEL", "fast turns go further"},
     {GK_MENU, MI_LATCH, "FX LATCH", "PERFORM effects stay on"},
     {GK_MENU, MI_PREVIEW, "PREVIEW", "a step sounds as you edit it"}},
    {{GK_BW, 0, "B & W", "every screen in white on black"},
     {GK_MENU, MI_ANIM, "ANIM", "screen animation"},
     {GK_MENU, MI_SCROFF, "SCR OFF", "the screen sleeps after this long"},
     {GK_MENU, MI_SCRWAKE, "WAKE", "what wakes the screen"}},
    {{GK_MENU, MI_LEDS, "LEDS", CN_LEDS},
     {GK_MENU, MI_SCLLED, "SCL LEDS", CN_SCLLEDS}, {GK_NONE, 0, "", ""}, {GK_NONE, 0, "", ""}},
    {{GK_MENU, MI_RESTORE, "RESTORE", "reopen the last song at power-on"},
     {GK_MENU, MI_HELP, "HELP", "a hint the first time a page opens"},
#if FELUCCA_CPU2
     {GK_MENU, MI_CPU2, "2ND CORE", "use both cores (after a restart)"},
#else
     {GK_NONE, 0, "", ""},
#endif
     {GK_MENU, MI_SERIAL, "SERIAL", "the USB serial port (developers)"}},
    {{GK_LCLEAR, 0, "LEARN CLR", "forget every learned controller"},
     {GK_CLRALL, 0, "CLEAR ALL", "a new empty song (saved songs stay)"},
     OW_GCAL, {GK_NONE, 0, "", ""}},
    {{GK_NONE, 0, "", ""}, {GK_NONE, 0, "", ""}, {GK_NONE, 0, "", ""}, {GK_NONE, 0, "", ""}},
};
static int ow_glo_on(void) { return ow.glo && !UI_MENU && !ui.confirm && !name_on(); }
static int ow_song_view_on(void) { return ow.seq_view && ow_seq_on(); }
/* knob k's value on page pg -> b (14) */
static void ow_glo_value(uint32_t pg, uint32_t k, char *b)
{
    const ow_gi_t *g = &OW_GLO[pg % OW_GLO_N][k & 3u];
    const char *unit = "";
    b[0] = 0;
    switch (g->kind) {
    case GK_MENU:
        str_cpy(b, menu_vname(g->id, menu_get(g->id)), 14);
        if (g->id == MI_TUNE)
            str_cpy(b + str_len(b), " ct", 4);
        break;
    case GK_G:
        param_format(&GP[g->id], song.g[g->id], b, &unit);
        break;
    case GK_LEARN:
        str_cpy(b, ui.ml.on ? "ON" : "OFF", 14);
        break;
    case GK_OWP:
        str_cpy(b, ((ow_prefs & g->id) != 0) != (g->id == 2u) ? "ON" : "OFF", 14);
        break;
    case GK_BW:
        str_cpy(b, (ow_bw_byte & OWP_BW) ? "ON" : "OFF", 14);
        break;
#if BOARD_SMK37
    case GK_VEL: {
        static const char *const VM[4] = {"NORMAL", "LIGHTER", "HARDER", "FIXED"};
        str_cpy(b, VM[(ow_prefs >> 3) & 3u], 14);
        break;
    }
#endif
    case GK_LCLEAR:
        fmt_int(b, (int32_t)ml_count());
        str_cpy(b + str_len(b), " CC", 4);
        break;
    case GK_CLRALL: case GK_CALIB:
        str_cpy(b, "TURN", 14);
        break;
    default:
        str_cpy(b, "-", 14);
    }
}
#if CRASH_LOG
static uint8_t ow_crash_off;                               /* INFO shows the last crash first; K3 changes to its own lines */
#endif
static void ow_glo_knob(uint32_t k, int32_t s)
{
    if (ow.glo_pg == 0u) {                                 /* GUIDE: KNOB 1 the topic, KNOB 2 the scroll */
        if (k == 0u) {
            ow_gd = (uint8_t)clamp((int32_t)ow_gd + s, 0, (int32_t)OW_NGUIDE - 1);
            ow_gd_sc = 0;
        } else if (k == 1u) {
            ow_gd_sc = (uint8_t)clamp((int32_t)ow_gd_sc + s, 0, ow_gd_rows > OW_GD_VIS ? (int32_t)(ow_gd_rows - OW_GD_VIS) : 0);
        }
        ui.force = 1;
        return;
    }
    if (ow.glo_pg == OW_GLO_N - 1u && k == 0u) {           /* INFO: KNOB 1 runs the CPU diagnostic (ow_diag.c) */
        ow_dg_start();
        ui.force = 1;
        return;
    }
    if (ow.glo_pg == OW_GLO_N - 1u && k == 1u) {           /* (Dec 21) INFO: KNOB 2 runs the VOICE COST test (ow_diag.c) */
        ow_vc_start();
        ui.force = 1;
        return;
    }
#if defined(STYLE_CUT_LOG)
    if (ow.glo_pg == OW_GLO_N - 1u && k == 2u) {           /* (Dec 23) INFO: KNOB 3 the list of what cut the sound; back: from 0, again: closed */
        if (s > 0)
            cl.on = 1;
        else if (cl.on && cl.worst.kind)
            cl_clear();
        else
            cl.on = 0;
        ui.force = 1;
        return;
    }
#endif
#if CRASH_LOG
    if (ow.glo_pg == OW_GLO_N - 1u && k == 2u && crash_log.count) {   /* (Dec 29) INFO: K3 */
        ow_crash_off = s > 0;                              /* (right: INFO, left: the crash) */
        dg.done = 0;
        vc.done = 0;
        ui.force = 1;
        return;
    }
#endif
    if (ow.glo_pg == OW_GLO_N - 1u)                        /* (Dec 17, release) INFO's other knobs: nothing (the A/B
                                                            * switches TRIM, CORES ONE, STEREO VOICES OFF were for
                                                            * testing; ow_trim, c1_mode, ow_stv_off stay at their defaults) */
        return;
    const ow_gi_t *g = &OW_GLO[ow.glo_pg % OW_GLO_N][k & 3u];
    switch (g->kind) {
    case GK_MENU:
        menu_put(g->id, menu_step(g->id, s));
        settings_later();                                  /* (written once the page is left or idle: ui.c) */
        break;
    case GK_G: {
        const param_desc_t *d = &GP[g->id];
        song.g[g->id] = (int16_t)clamp(song.g[g->id] + (s > 0 ? 1 : -1), d->min, d->max);
        break;
    }
    case GK_LEARN:
        if ((s > 0) != (ui.ml.on != 0))
            ml_toggle();
        break;
    case GK_OWP:                                           /* (up: ON; NOTES OUT's bit means OFF) */
        ow_prefs = (uint8_t)(((s > 0) != (g->id == 2u)) ? ow_prefs | g->id : ow_prefs & ~g->id);
        settings_later();
        break;
    case GK_BW:                                            /* (ow_glo_btn sees it, and draws all of it again) */
        ow_bw_byte = (uint8_t)(s > 0 ? ow_bw_byte | OWP_BW : ow_bw_byte & ~OWP_BW);
        settings_later();
        break;
#if BOARD_SMK37
    case GK_VEL: {                                         /* LIGHTER NORMAL HARDER FIXED, in that order on the knob */
        static const uint8_t AT[4] = {1, 0, 2, 3};         /* (its own inverse) */
        uint32_t v = AT[clamp((int32_t)AT[(ow_prefs >> 3) & 3u] + (s > 0 ? 1 : -1), 0, 3)];
        ow_prefs = (uint8_t)((ow_prefs & ~0x18u) | v << 3);
        settings_later();
        break;
    }
#endif
    case GK_LCLEAR:
        if (ml_count())
            confirm_open(CF_LEARN_CLEAR, 0);
        else
            ui_message("NOTHING LEARNED");
        break;
    case GK_CLRALL:
        confirm_open(CF_CLEAR_ALL, 0);
        break;
    case GK_CALIB:
        ow.glo = 0;
        panel_setup();
        scrn.idle = fm1_ms;
        break;
    }
    ui.force = 1;
}
static void ow_glo_open(uint32_t pg)
{
    if (!ow.glo) {                                         /* (GUIDE: the topic of the screen it opens from) */
        ow_gd = ow_gd_last;
        ow_gd_sc = 0;
    }
    ow.glo = 1;
    ow.glo_pg = (uint8_t)(pg % OW_GLO_N);
    ui.force = 1;
}
/* GLO (every pass; ui_input.c): tapped, the page / the next one; held: MIDI LEARN; held + SELECT: the tempo. Open: KNOB
 * 1..4 its settings, SELECT the pages; another button closes it (and does its job) */
static void ow_glo_btn(uint32_t pressed)
{
    uint32_t gb = 1u << panel.btn[B_GLO], down = (ui_btn & gb) != 0u, k, dur;
    int32_t s;
    if (!(ui_btn & (1u << panel.btn[B_OCTDN] | 1u << panel.btn[B_OCTUP])))
        ow.oct_free = song.octave;                         /* (ow_presets_turn) */
    ow_mout = (uint8_t)(ow_prefs & 0x27u);                   /* (GLO's MIDI out: fx.c, seq.c) */
    if (ow_bw != ((ow_bw_byte & OWP_BW) != 0u)) {          /* SCREEN: B & W (gfx.c, lcd.c, hw_present): all of it again */
        ow_bw = (ow_bw_byte & OWP_BW) != 0u;
        ui.force = 1;
    }
    {   /* EDIT held 0.5 s (SYNTH / SYNTH 2): its deep page (AMP or FILTER ENV, the one last used); held + SELECT: the
         * other; the release is no tap (EDIT tapped: the quick EDIT page) */
        uint32_t eb = 1u << panel.btn[B_EDIT], edown = (ui_btn & eb) != 0u;
        const engine_t *en = ENGINES[TSEL->eng_req % NENGINES];
        if (edown && !ow.ed_t0)
            ow.ed_t0 = OW_T0();
        if (edown && !(ow.ed_t0 & 2u) && fm1_ms - (ow.ed_t0 & ~3u) >= OW_LONG(500u) && !UI_MENU && !ui.confirm &&
            ((FM1SK_SY && (TSEL->eng_req % NENGINES == 13u || TSEL->eng_req % NENGINES == ENGI_GV)) ||
             en == &ENG_P600 || en == &ENG_JUNO || en == &ENG_JP || en == &ENG_FMINI)) {
            ow.ed_t0 |= 2u;
            ow.glo = 0;
            ow_close();
            ow_pg_open(ow_uni(TSEL) >= 0 ? OP_FENV : OP_AMP);   /* (held: straight to the deep
                                                            * pages, Dec 20: FILTER ENV; EDIT again turns them) */
        }
        /* (Dec 18: SELECT picks the track while EDIT is held too; tapping EDIT turns the pages) */
        if (ow.ed_t0 & 2u)
            ui.pg_down &= (uint16_t)~eb;                   /* (a hold: no tap on release) */
        if (!edown)
            ow.ed_t0 = 0;
    }
    if (UI_MENU || ui.confirm || name_on()) {
        ow.glo_t0 = 0;
        return;
    }
    if (ow.glo && (pressed & ~gb)) {                        /* another button: GLO closes */
        ow.glo = 0;
        settings_save();
        ui.force = 1;
    }
    if (down && !ow.glo_t0) {
        ow.glo_t0 = OW_T0();
        ow.glo_combo = 0;
    }
    if (down && (s = panel_enc(EN_SELECT)) != 0) {         /* held + SELECT: the tempo */
        song.g[G_BPM] = (int16_t)clamp(song.g[G_BPM] + accel(EN_SELECT, s, 200), GP[G_BPM].min, GP[G_BPM].max);
        ui.bpm_t = 40;
        ow.glo_combo = 1;
    }
    if (down && !(ow.glo_t0 & 2u) && !ow.glo_combo && fm1_ms - (ow.glo_t0 & ~3u) >= 600u) {
        ow.glo_t0 |= 2u;                                   /* held: MIDI LEARN */
        ml_toggle();
        ui.force = 1;
    }
    if (ow.glo && !down) {
        if ((s = panel_enc(EN_SELECT)) != 0) {
            ow.glo_pg = (uint8_t)clamp((int32_t)ow.glo_pg + s, 0, (int32_t)OW_GLO_N - 1);   /* (a page a detent) */
            ui.force = 1;
        }
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0) {
                ow_glo_knob(k, s);
                ui.hot_col = (uint8_t)k;
                ui.hot_t = 60;
            }
    }
    if (down || !ow.glo_t0)
        return;
    dur = ow.glo_t0 & 2u;
    ow.glo_t0 = 0;
    if (dur || ow.glo_combo)
        return;
    if (ow.glo)                                            /* tapped: the next page (round) */
        ow.glo_pg = (uint8_t)((ow.glo_pg + 1u) % OW_GLO_N);
    else
        ow_glo_open(ow.glo_pg);
    ui.force = 1;
}
/* GUIDE: topic t's rows -> each a label and the lines its text wraps to (w px of AF_S); fn(line, label or 0, text)
 * for each line from the first; returns the lines */
#define OW_GD_TX 82                                        /* (the text's column; the labels' before it) */
static uint32_t ow_gd_lines(uint32_t t, void (*fn)(uint32_t, const char *, const char *))
{
    const char *p = OW_GUIDE[t % OW_NGUIDE];
    uint32_t n = 0;
    while (*p && *p != '\n')                              /* (past the name) */
        p++;
    while (*p == '\n') {
        char lb[16], ln[48], w[40];
        uint32_t i = 0, o = 0, first = 1;
        p++;
        while (*p && *p != '|' && i < sizeof lb - 1u)
            lb[i++] = *p++;
        lb[i] = 0;
        if (*p == '|')
            p++;
        ln[0] = 0;
        while (*p && *p != '\n') {                         /* the words, a line as long as fits */
            uint32_t j = 0;
            while (*p == ' ')
                p++;
            while (*p && *p != ' ' && *p != '\n' && j < sizeof w - 1u)
                w[j++] = *p++;
            w[j] = 0;
            if (!j)
                continue;
            if (o) {
                char tr[48];
                str_cpy(tr, ln, sizeof tr);
                str_cpy(tr + str_len(tr), " ", sizeof tr - str_len(tr));
                str_cpy(tr + str_len(tr), w, sizeof tr - str_len(tr));
                if (text_w(&AF_S, tr) <= 240 - OW_GD_TX - 6) {
                    str_cpy(ln, tr, sizeof ln);
                    continue;
                }
                if (fn)
                    fn(n, first ? lb : 0, ln);
                n++;
                first = 0;
            }
            str_cpy(ln, w, sizeof ln);
            o = 1;
        }
        if (fn)
            fn(n, first ? lb : 0, ln);
        n++;
    }
    return n;
}
static uint32_t ow_gd_l;                                   /* (the drawing's layer colour) */
static void ow_gd_row(uint32_t n, const char *lb, const char *tx)
{
    int32_t yy = 36 + ((int32_t)n - (int32_t)ow_gd_sc) * 16;
    if (n < ow_gd_sc || yy > OW_BAR_Y - HW_Y0 - 16)
        return;
    if (lb)
        cv_text(8, yy, &AF_S, lb, LY_COL[ow_gd_l]);
    cv_text(OW_GD_TX, yy, &AF_S, tx, HW_WHITE);
}
#if BOARD_SMK37
/* "1.35 / 1.50 V": the core's and the regulator's volts from the levels (chip/fm1_sys.h: 0.93 V + 30 mV, 1.25 V + 50 mV) */
static void ow_volts(char *b, uint32_t lv)
{
    const uint32_t v[2] = {93u + 3u * (lv & 15u), 125u + 5u * (lv >> 4)};
    uint32_t i;
    for (i = 0; i < 2u; i++) {
        *b++ = (char)('0' + v[i] / 100u);
        *b++ = '.';
        *b++ = (char)('0' + v[i] / 10u % 10u);
        *b++ = (char)('0' + v[i] % 10u);
        str_cpy(b, i ? " V" : " / ", 4);
        b += i ? 2 : 3;
    }
}
#endif
#if CRASH_LOG
/* (Dec 29) the last crash as lines, a label and its value: the red screen (main.c fm1_fault) and INFO. Plain copies and
 * digits only: it runs in the crash */
#define OW_CRASH_N 9u
static void ow_hex8(char *b, uint32_t v)
{
    uint32_t i;
    for (i = 0; i < 8u; i++)
        b[i] = "0123456789ABCDEF"[(v >> (28u - 4u * i)) & 15u];
    b[8] = 0;
}
static char *ow_dec2(char *b, uint32_t v)
{
    b[0] = (char)('0' + v / 10u % 10u);
    b[1] = (char)('0' + v % 10u);
    b[2] = 0;
    return b + 2;
}
static const char *ow_crash_line(uint32_t i, char *b)      /* b: 32 characters */
{
    static const char *const LB[OW_CRASH_N] = {"CRASH", "FIRMWARE", "CORES", "VEC", "PC", "EMU", "DBG", "RETS", "SP"};
    const uint32_t v[6] = {crash_log.vec, crash_log.pc, crash_log.emu, crash_log.dbg, crash_log.rets, crash_log.sp};
    if (i == 0u) {                                         /* "2, AFTER 1:04:09": how many since power-on, how long after the start */
        uint32_t s = crash_log.ms / 1000u;
        fmt_int(b, (int32_t)(crash_log.count > 999u ? 999u : crash_log.count));
        str_cpy(b + str_len(b), ", AFTER ", 9);
        fmt_int(b + str_len(b), (int32_t)(s / 3600u));
        str_cpy(b + str_len(b), ":", 2);
        str_cpy(ow_dec2(b + str_len(b), s / 60u % 60u), ":", 2);
        ow_dec2(b + str_len(b), s % 60u);
    } else if (i == 1u)
        str_cpy(b, STYLE_NAME " " FELUCCA_VERSION, 32);
    else if (i == 2u) {
        str_cpy(b, crash_log.cores == 2u ? "2,  " : "1,  ", 5);
        ow_volts(b + str_len(b), crash_log.supply);
    } else
        ow_hex8(b, v[(i - 3u) % 6u]);
    return LB[i % OW_CRASH_N];
}
/* the red screen (main.c fm1_fault, in the crash): straight to the panel */
static void ow_crash_screen(void)
{
    char b[32];
    uint32_t i;
    ow_bw = 0;                                             /* (red in B & W too: a photo of it is known at once) */
    lcd_fill(0, 0, 240, 240, UI_CRASH_BG);                 /* fixed, outside the palettes */
    draw_text_line(0, 8, 240, &AF_M, STYLE_NAME " CRASH", UI_CRASH_INK, UI_CRASH_BG, 1);
    for (i = 0; i < OW_CRASH_N; i++) {
        const char *lb = ow_crash_line(i, b);
        draw_text_line(10, 36 + i * 19u, 74, &AF_S, lb, UI_CRASH_INK, UI_CRASH_BG, 0);
        draw_text_line(84, 36 + i * 19u, 156, &AF_S, b, UI_CRASH_INK, UI_CRASH_BG, 0);
    }
    draw_text_line(0, 216, 240, &AF_S, "PLEASE TAKE A PHOTO", UI_CRASH_INK, UI_CRASH_BG, 1);
}
#endif
static void ow_glo_draw(void)
{
    ow_theme();                                            /* (the selected track's colour) */
    (void)ow_cpu();                                        /* (INFO's CPU and voices kept current here too) */

    char v[4][14], b[32];
    uint32_t k, sig = 2166136261u, pg = ow.glo_pg % OW_GLO_N;
    int32_t y, ch = OW_BAR_Y - HW_Y0, hot = ui.hot_t ? (int32_t)ui.hot_col : -1;
    for (k = 0; k < 4u; k++) {
        uint32_t e;
        ow_glo_value(pg, k, v[k]);
        for (e = 0; v[k][e]; e++)
            sig = ow_hash(sig, (uint8_t)v[k][e]);
    }
    sig = ow_hash(sig, pg | (uint32_t)(hot + 1) << 4 | (uint32_t)ui.ml.on << 8 | (uint32_t)ow_gd << 12 | (uint32_t)ow_gd_sc << 20);
    if (pg == OW_GLO_N - 1u)                               /* INFO: live */
        sig = ow_hash(sig, ow.cpu_show + (uint32_t)song.playing * 7u + ml_count() * 131u
#if FM1SK_RT
                           + prof_gen * 977u
#endif
#if defined(STYLE_CUT_LOG)
                           + cl.gen * 6151u + cl.on * 389u
#endif
#if CRASH_LOG
                           + (crash_log.count * 2u + ow_crash_off) * 6151u
#endif
                           + ow_dg_sig() * 31u + ow_vc_sig() * 37u + (vb_used() + 5u) / 10u * 11u + VB_BUDGET() * 3u + (uint32_t)song.g[G_CLOCK] * 13u + (uint32_t)ow_trim * 7919u + (uint32_t)OW_C1_MODE * 6007u + (uint32_t)ow_stv_off * 4099u + (uint32_t)OW_C1_ALIVE * 8191u + (uint32_t)OW_C1_WHY * 131u
                           + ((uint32_t)ow_cm.vc[0] | (uint32_t)ow_cm.vc[1] << 4 | (uint32_t)ow_cm.vc[2] << 8 | (uint32_t)ow_cm.vc[3] << 12) * 104729u
                           );
    if (!ui.force && sig == ow.sig_body)
        return;
    ow.sig_body = sig;
    for (y = 0; y < ch; y += 96) {                         /* the prototype's GLO: the page, a dot a page, the knobs */
        int32_t hh = ch - y < 96 ? ch - y : 96;
        uint32_t l = ow_ly_now(), q;
        cv_begin(240, (uint32_t)hh, OW_BLACK);
        cv_oy = -y;
        cv_text(8, 2, &AF_M, OW_GLO_PAGE[pg], HW_WHITE);
        fmt_int(b, (int32_t)pg + 1);
        str_cpy(b + str_len(b), " / ", sizeof b - str_len(b));
        fmt_int(b + str_len(b), (int32_t)OW_GLO_N);
        if (pg == 0u) {                                    /* GUIDE: the topic, its place */
            const char *tp = OW_GUIDE[ow_gd % OW_NGUIDE];
            uint32_t j = 0;
            while (tp[j] && tp[j] != '\n' && j < 16u) {
                b[j] = tp[j];
                j++;
            }
            b[j] = 0;
            str_cpy(b + str_len(b), "  ", sizeof b - str_len(b));
            fmt_int(b + str_len(b), (int32_t)ow_gd + 1);
            str_cpy(b + str_len(b), "/", sizeof b - str_len(b));
            fmt_int(b + str_len(b), (int32_t)OW_NGUIDE);
        }
        if (pg == OW_GLO_N - 1u && !ui.ml.on) {           /* INFO: how to start the CPU diagnostic, or its progress */
            if (dg.run) {
                str_cpy(b, "TESTING ", 9);
                fmt_int(b + str_len(b), (int32_t)dg.i + 1);
                str_cpy(b + str_len(b), " / 6", 5);
            } else if (vc.run) {                           /* (Dec 21) the VOICE COST test */
                str_cpy(b, "VOICES ", 8);
                fmt_int(b + str_len(b), (int32_t)vc.i + 1);
                str_cpy(b + str_len(b), " / 14", 6);
            } else
#if defined(STYLE_CUT_LOG)
                str_cpy(b, cl.on ? "K3 BACK: RESET" : "K1 CPU  K2 VOICES  K3 CUTS", 28);
#elif CRASH_LOG
                str_cpy(b, !crash_log.count ? "K1 CPU  K2 VOICES" : ow_crash_off || dg.done || vc.done ? "K1 CPU  K2 VOICES  K3 CRASH" : "K3 INFO",
                        sizeof b);
#else
                str_cpy(b, "K1 CPU  K2 VOICES", 18);
#endif
        }
        cv_text_r(232, 4, &AF_S, ui.ml.on ? "LEARN ON" : b, ui.ml.on ? OW_YELLOW : dg.run || vc.run ? OW_YELLOW : HW_DIMT, OW_BLACK);
        for (q = 0; q < OW_GLO_N; q++)
            cv_rect(8 + (int32_t)q * 10, 24, 6, 3, q == pg ? LY_COL[l] : OW_GR(0x10, 0x15, 0x1c));
        if (pg == 0u) {                                    /* GUIDE */
            ow_gd_l = l;
            ow_gd_rows = (uint8_t)ow_gd_lines(ow_gd, ow_gd_row);
        } else if (pg == OW_GLO_N - 1u) {                  /* INFO */
            /* CPU, each track's voices, the firmware first; the CPU test's table (ow_diag.c) under them in the others'
             * place, rows 16 px apart. (Dec 17, release: the TIME rows and the test switches out; LEARNED CLOCK
             * MIDI IN back) */
            #if BOARD_SMK37
#define OW_INFO_N 8u
            static const char *const LB[8] = {"CPU", "VOICES", "FIRMWARE", "SONGS", "LEARNED", "CLOCK", "MIDI IN", "SUPPLY"};
#else
#define OW_INFO_N 7u
            static const char *const LB[7] = {"CPU", "VOICES", "FIRMWARE", "SONGS", "LEARNED", "CLOCK", "MIDI IN"};
#endif
            uint32_t i, used = 0, tab = dg.run || dg.done, vtab = !tab && (vc.run || vc.done), ctab = 0;
#if defined(STYLE_CUT_LOG)
            ctab = cl.on && !dg.run && !vc.run;
            if (ctab) {                                    /* (Dec 23) what cut the sound (ow_cuts.c) */
                char cb[40];
                tab = vtab = 0;
                for (i = 0; i < CL_ROWS; i++) {
                    const char *lb = cl_line(i, cb, sizeof cb);
                    int hot_ = i == 2u && cl.worst.kind;
                    cv_text(8, 36 + (int32_t)i * 18, &AF_S, lb, HW_DIMT);
                    cv_text(84, 36 + (int32_t)i * 18, &AF_S, cb, hot_ ? OW_YELLOW : HW_WHITE);
                }
            }
#endif
#if CRASH_LOG
            if (!tab && !vtab && crash_log.count && !ow_crash_off) {   /* (Dec 29) the last crash, until power-off */
                ctab = 1;
                for (i = 0; i < OW_CRASH_N; i++) {
                    cv_text(8, 36 + (int32_t)i * 16, &AF_S, ow_crash_line(i, b), LY_COL[l]);
                    cv_text(84, 36 + (int32_t)i * 16, &AF_S, b, HW_WHITE);
                }
                cv_text(8, 34 + (int32_t)OW_CRASH_N * 16, &AF_S, "PLEASE SEND US A PHOTO OF THIS", OW_YELLOW);
            }
#endif
            for (i = 0; i < OW_NSONG; i++)
                used += (uint32_t)ow_song_used(i);
#if FM1SK_RT
            if (!tab && !vtab && !ctab) {   /* (Dec 9) where the audio's time goes, measured: each track and the shared effects, % of the time there is */
                uint32_t pc[8], j, tot = prof_out_n * (FM1_TICKS_PER_US * 1000000u / FS);
                for (j = 0; j < 8u; j++)
                    pc[j] = tot ? (uint32_t)((float)prof_out[j] * 100.0f / (float)tot + 0.5f) : 0u;
                cv_text(8, 162, &AF_S, "TRACKS", LY_COL[l]);
                b[0] = 0;
                for (j = 0; j < 4u; j++) {
                    char c[2] = {(char)('1' + j), 0};
                    str_cpy(b + str_len(b), c, sizeof b - str_len(b));
                    str_cpy(b + str_len(b), ":", sizeof b - str_len(b));
                    fmt_int(b + str_len(b), (int32_t)pc[j]);
                    str_cpy(b + str_len(b), " ", sizeof b - str_len(b));
                }
                cv_text(84, 162, &AF_S, b, HW_WHITE);
                str_cpy(b, "FX:", sizeof b);
                fmt_int(b + str_len(b), (int32_t)pc[4]);
                str_cpy(b + str_len(b), " ALL:", sizeof b - str_len(b));
                fmt_int(b + str_len(b), (int32_t)pc[5]);

                cv_text(8, 177, &AF_S, "SHARED", LY_COL[l]);
                cv_text(84, 177, &AF_S, b, HW_WHITE);
            }
#endif
            for (i = 0; i < (ctab ? 0u : tab || vtab ? 9u : OW_INFO_N); i++) {
                int32_t yy = 36 + (int32_t)i * 16;
                if (vtab && i == 1u) {                     /* (Dec 21) the VOICE COST test: % of the CPU a voice */
                    cv_text(8, yy, &AF_S, "ONE VOICE", LY_COL[l]);
                    cv_text(84, yy, &AF_S, "% OF THE CPU", HW_WHITE);
                    continue;
                }
                if (vtab && i >= 2u) {                     /* two entries a row */
                    uint32_t c;
                    for (c = 0; c < 2u; c++) {
                        char nm[12];
                        uint32_t e = (i - 2u) * 2u + c;
                        ow_vc_entry(e, nm, b);
                        cv_text(8 + (int32_t)c * 118, yy, &AF_S, nm, vc.run && e == vc.i ? HW_WHITE : LY_COL[l]);
                        cv_text_r(112 + (int32_t)c * 118, yy, &AF_S, b, HW_WHITE, OW_BLACK);
                    }
                    continue;
                }
                if (tab && i >= 3u) {                      /* the CPU diagnostic's table (ow_diag.c) */
                    char nm[12];
                    ow_dg_line(i - 3u, nm, b);
                    cv_text(8, yy, &AF_S, nm, dg.run && i - 3u == dg.i ? HW_WHITE : LY_COL[l]);
                    cv_text(84, yy, &AF_S, b, HW_WHITE);
                    continue;
                }
                cv_text(8, yy, &AF_S, LB[i], LY_COL[l]);
                switch (i) {
                case 0:                                    /* "70%  CUT 0 0 5 0": LATE / CUT lately (3 s), the voices each
                                                            * track lost to the overload guard since INFO opened */
                    str_cpy(b, ow.cpu_show >= 2000u ? "LATE " : ow.cpu_show >= 1000u ? "CUT " : "", sizeof b);
                    fmt_int(b + str_len(b), (int32_t)(ow.cpu_show % 1000u));
#if FELUCCA_CPU2
                    /* (Dec 17: a loop could be LATE on one core without a word) the second core: running, OFF in
                     * GLO (SYSTEM: 2ND CORE), or off since start-up (a crash in the last start's first 30 s, or no
                     * answer: power off and on) */
                    {
                        static const char *const WHY[6] = {"RESTART", "MISREAD", "LATE", "RESTART", "FAULT", "SILENT"};
                        str_cpy(b + str_len(b), OW_C1_ALIVE ? "%  2 CORES" : !(ui_prefs2 & (PREF_CPU2_ON >> 16)) ?
                                "%  1 CORE: " CN_GLO : "%  1 CORE: ", sizeof b - str_len(b));
                        if (!OW_C1_ALIVE && (ui_prefs2 & (PREF_CPU2_ON >> 16)))   /* (why: until power-off) */
                            str_cpy(b + str_len(b), WHY[OW_C1_WHY < 6u ? OW_C1_WHY : 0u], sizeof b - str_len(b));
                    }
#else
                    str_cpy(b + str_len(b), "% AVERAGE", sizeof b - str_len(b));
#endif
                    break;
                case 1: {
                    uint32_t j;
                    b[0] = 0;
                    for (j = 0; j < NTRK; j++) {
                        char c[3] = {(char)('1' + j), ':', 0};
                        str_cpy(b + str_len(b), c, sizeof b - str_len(b));
                        fmt_int(b + str_len(b), (int32_t)ow_cm.vc[j]);
                        if (j + 1u < NTRK)
                            str_cpy(b + str_len(b), " ", sizeof b - str_len(b));
                    }
                    {   /* (Dec 21) at the right: the voices' CPU cost and the budget (voice.c vb_full), "78/90" */
                        char u[12];
                        fmt_int(u, (int32_t)((vb_used() + 5u) / 10u));
                        str_cpy(u + str_len(u), "/", sizeof u - str_len(u));
                        fmt_int(u + str_len(u), (int32_t)(VB_BUDGET() / 10u));
                        cv_text_r(232, yy, &AF_S, u, LY_COL[l], OW_BLACK);
                    }
                    break;
                }
                case 2: str_cpy(b, STYLE_NAME " " FELUCCA_VERSION, sizeof b); break;
                case 3: fmt_int(b, (int32_t)used); str_cpy(b + str_len(b), " of ", 5);
                        fmt_int(b + str_len(b), (int32_t)OW_NSONG); break;
                case 4: fmt_int(b, (int32_t)ml_count()); str_cpy(b + str_len(b), " knobs", 7); break;
                case 5: str_cpy(b, song.g[G_CLOCK] ? "FOLLOWING" : "INTERNAL", sizeof b); break;
#if BOARD_SMK37
                case 7: ow_volts(b, supply_now); break;    /* as main.c raised them */
#endif
                default: str_cpy(b, menu_vname(MI_MIDIIN, menu_get(MI_MIDIIN)), sizeof b); break;
                }
                cv_text(84, yy, &AF_S, b, i == 0u && ow.cpu_show >= 1000u ? OW_YELLOW : HW_WHITE);
            }
        } else {
            for (k = 0; k < 4u; k++) {                     /* each knob: K1 .. K4, what it sets, what that does */
                const ow_gi_t *g = &OW_GLO[pg][k];
                int32_t yy = 36 + (int32_t)k * 36;
                char kn[3] = {'K', (char)('1' + k), 0};
                if (!g->kind)
                    continue;
                if ((int32_t)k == hot)
                    cv_rect(0, yy - 2, 240, 34, LY_BG[l]);
                cv_text(8, yy, &AF_S, kn, LY_COL[l]);
                cv_text(30, yy, &AF_S, g->lb, HW_WHITE);
                cv_text_r(232, yy, &AF_S, v[k], (int32_t)k == hot ? OW_FULL : LY_LIGHT[l], (int32_t)k == hot ? LY_BG[l] : OW_BLACK);
                cv_free_text(30, yy + 15, &AF_S, g->say, HW_DIMT, (int32_t)k == hot ? LY_BG[l] : OW_BLACK, 204);
            }
        }
        cv_oy = 0;
        cv_blit(0, (uint32_t)(HW_Y0 + y));
    }
    {
        const char *lbs[4];
        uint32_t dm = 0;
        for (k = 0; k < 4u; k++) {
            lbs[k] = OW_GLO[pg][k].kind ? OW_GLO[pg][k].lb : "";
#ifdef STYLE_LOOK                                          /* two words too wide for a knob's place: the first (the whole name
                                                            * is on the page above); without it neighbours ran together */
            if (text_w(&AF_S, lbs[k]) > 57) {
                static char sh[4][12];
                uint32_t j = 0;
                for (; lbs[k][j] && lbs[k][j] != ' ' && j < 11u; j++)
                    sh[k][j] = lbs[k][j];
                sh[k][j] = 0;
                lbs[k] = sh[k];
            }
#endif
            if (!OW_GLO[pg][k].kind) {
                v[k][0] = 0;
                dm |= 1u << k;
            }
        }
        if (pg == 0u) {                                    /* GUIDE: KNOB 1 the topic, KNOB 2 the rest of it */
            const char *tp = OW_GUIDE[ow_gd % OW_NGUIDE];
            uint32_t j = 0;
            while (tp[j] && tp[j] != '\n' && j < sizeof v[0] - 1u) {
                v[0][j] = tp[j];
                j++;
            }
            v[0][j] = 0;
            str_cpy(v[1], ow_gd_rows > OW_GD_VIS ? (ow_gd_sc + OW_GD_VIS >= ow_gd_rows ? "END" : "MORE") : "-", sizeof v[1]);
            lbs[0] = "TOPIC";
            lbs[1] = "SCROLL";
            dm = 0xCu | (ow_gd_rows > OW_GD_VIS ? 0u : 2u);
        }
        ow_kbar(lbs, v, dm);
    }
}

/* -------------------------------------------------- hold FX: FX setup --- */
/* FX held: KNOB 1 picks the effect (CHORUS DELAY REVERB: the song's, shared; DRIVE: the track's
 * INSERT), KNOB 2 its type (REVERB ROOM SPRING HALL CLOUD; DRIVE SOFT HARD FOLD FUZZ CRUSH; CHORUS and DELAY: one),
 * KNOB 3 / 4 its two settings. FX tapped: the FX page */
static const char *const OW_FX_NAME[6] = {"CHORUS", "DELAY", "REVERB", "INSERT", STYLE_EFFECT_TITLE, "EQ"};   /* (Dec 9: EQ, the 6th) */
static const uint8_t OW_FX_G[3][3] = {{G_CTYPE, G_CRATE, G_CDEPTH}, {G_DTYPE, G_DTIME, G_DFDBK}, {G_RTYPE, G_RSIZE, G_RDAMP}};
static const char *const OW_FX_LBL[6][2] = {{"RATE", "DEPTH"}, {"TIME", "FEEDBACK"}, {"SIZE", "TONE"}, {"", "MIX"}, {"AMOUNT", "MIX"},
                                             {"MID", "HIGH"}};
/* (Dec 8) the 4th slot, the track's INSERT: the drives, CRUSH,
 * Felucca's PHASER and FLANGER, and ours (fx.c ins_mod): RING MOD, TREMOLO, AUTO-PAN, DUCK. Felucca's CHORUS insert is
 * left out (the song's chorus is slot 1). In KNOB 2's order (P_ITYPE values) */
static const uint8_t OW_INS[12] = {0, 1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12};
static const char *const OW_INS_NAME[13] = {"NONE", "SOFT", "HARD", "FOLD", "FUZZ", "CRUSH", "PHASER", "FLANGER", "CHORUS",
                                            "RING MOD", "TREMOLO", "AUTO-PAN", "DUCK"};
static const char *ow_ins_name(int32_t ty) { return OW_INS_NAME[(uint32_t)clamp(ty, 0, 12)]; }
/* (Dec 9) the 4th slot named as the other three are,
 * by its kind: DRIVE (SOFT HARD FOLD FUZZ CRUSH), MOD (PHASER FLANGER RING MOD), PULSE (TREMOLO AUTO-PAN DUCK); its type
 * beside it, as CHORUS's WIDE or DELAY's PING-PONG; nothing chosen: EFFECT, OFF */
static const char *ow_ins_family(int32_t ty) { return ty <= 0 ? "EFFECT" : ty <= 5 ? "DRIVE" : ty <= 9 ? "MOD" : "PULSE"; }
static const char *ow_fx_slot_name(uint32_t e)
{
    if (e == 3u)
        return ow_ins_family(TSEL->p[P_ITYPE]);
    return OW_FX_NAME[e % 6u];
}
static void ow_ins_type(track_t *t, int32_t s)              /* TYPE a click on, in OW_INS's order; a new type its defaults */
{
    uint32_t i = 0, j;
    for (j = 0; j < 12u; j++)
        if (OW_INS[j] == (uint8_t)t->p[P_ITYPE])
            i = j;
    j = (uint32_t)clamp((int32_t)i + s, 0, 11);
    if (j == i)
        return;
    t->p[P_ITYPE] = OW_INS[j];
    t->p[P_IA] = (int16_t)ins_desc(t->p[P_ITYPE], 0)->def;
    t->p[P_IB] = (int16_t)ins_desc(t->p[P_ITYPE], 1)->def;
    t->p[P_IC] = (int16_t)ins_desc(t->p[P_ITYPE], 2)->def;
    if (t->p[P_ITYPE] && t->p[P_IMIX] < 32)
        t->p[P_IMIX] = 100;
    motion_capture(t, P_ITYPE, t->p[P_ITYPE]);
}

static int ow_fx_on(void) { return ow.fx_view && !UI_MENU && !ui.confirm && !name_on(); }

/* setting j (0 type, 1 / 2 the two) of effect e: its descriptor and value; 0 = none */
static const param_desc_t *ow_fx_param(uint32_t e, uint32_t j, int16_t **vp)
{
    track_t *t = TSEL;
    if (e < 3u) {
        uint32_t id = OW_FX_G[e][j];
        if (id == 0xFFu)
            return 0;
        *vp = &song.g[id];
        return &GP[id];
    }
    if (e == 5u) {                                         /* (Dec 9) EQ: LOW MID HIGH, dB */
        uint32_t id = j == 0u ? P_EQL : j == 1u ? P_EQM : P_EQH;
        *vp = &t->p[id];
        return track_desc(t, id);
    }
    if (e == 4u) {                                         /* CIRCUIT: the bend, its AMOUNT, its MIX (dry share) */
        uint32_t id = j == 0u ? P_SLCR : j == 1u ? P_SLDEPTH : P_SLRATE;
        *vp = &t->p[id];
        return track_desc(t, id);
    }
    {
        uint32_t id = j == 0u ? P_ITYPE : j == 1u ? P_IA : P_IMIX;
        *vp = &t->p[id];
        return track_desc(t, id);
    }
}

static void ow_fx_knob(uint32_t k, int32_t s)
{
    int16_t *vp;
    const param_desc_t *d;
    if (k == 0u) {
        ow.fx_sel = (uint8_t)clamp((int32_t)ow.fx_sel + s, 0, 5);
        return;
    }
    if (!(d = ow_fx_param(ow.fx_sel, k - 1u, &vp)))
        return;
    if (ow.fx_sel == 4u && k == 3u) {                      /* CIRCUIT MIX: the dry share the other way round */
        *vp = (int16_t)clamp(*vp - s * 2, 0, 127);
        motion_capture(TSEL, P_SLRATE, *vp);
        return;
    }
    if (ow.fx_sel == 3u && k == 1u) {                      /* INSERT's TYPE: OW_INS's order, the type's defaults */
        ow_ins_type(TSEL, s);
        return;
    }
    *vp = (int16_t)param_turn(d, *vp, accel(EN_K1 + k, s, d->fmt == F_ENUM ? 0 : d->max - d->min));
    if (ow.fx_sel >= 3u)
        motion_capture(TSEL, (uint32_t)(vp - TSEL->p), *vp);
}

static void ow_fx_btn(uint32_t pressed)
{
    static uint8_t closing;                                /* (this press closed the setup: it opens FX, not DRUM FX) */
    uint32_t down = (ui_btn >> panel.btn[B_FX]) & 1u, k, dur;
    int32_t s;
    if (UI_MENU || ui.confirm || name_on()) {
        ow.fx_t0 = 0;
        ow.fx_view = 0;
        return;
    }
    if (ow.fx_view && !ow.fx_t0 && (pressed & ~(1u << panel.btn[B_PLAY]))) {   /* latched: a button closes it (and does
                                                            * its job; PLAY: the view stays) */
        ow.fx_view = 0;
        closing = 1;
        ui.force = 1;
    } else if (pressed)
        closing = 0;
    if (down && !ow.fx_t0) {
        ow.fx_t0 = OW_T0();
        ow.fx_combo = 0;
    }
    if (down && !ow.fx_view && fm1_ms - (ow.fx_t0 & ~1u) >= ow_hold_ms()) {
        ow.fx_view = 1;
        ui.force = 1;
    }
    if (down || ow.fx_view)
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0) {
                ow_fx_knob(k, s);
                ow.fx_combo = 1;
                if (!ow.fx_view) {
                    ow.fx_view = 1;
                    ui.force = 1;
                }
                ui.hot_col = (uint8_t)k;
                ui.hot_t = 40;
            }
    if (down || !ow.fx_t0)
        return;
    dur = fm1_ms - (ow.fx_t0 & ~1u);
    ow.fx_t0 = 0;
    if (!ow.fx_combo && (BOARD_SMK37 || dur < 300u) && !ow.fx_view)         /* tapped: the FX page (held: the view stays open); (Dec 26)
                                                            * again on a drum track: one drum's own */
        ow_pg_open(!closing && ow_pg_on() && op.pg == OP_FX && drum_track(TSEL) ? OP_DFX : OP_FX);
}

static void ow_fx_draw(void)
{
    ow_theme();                                            /* (the selected track's colour) */
    char v[4][14], b[24];
    const char *lb[4];
    uint32_t k, e, sig = 2166136261u;
    int32_t y, ch = OW_BAR_Y - HW_Y0;
    int16_t *vp;
    const param_desc_t *d;
    for (k = 0; k < 4u; k++) {
        const char *unit = "";
        v[k][0] = 0;
        if (k == 0u) {
            lb[0] = "EFFECT";
            str_cpy(v[0], ow_fx_slot_name(ow.fx_sel), 14);
        } else if (!(d = ow_fx_param(ow.fx_sel, k - 1u, &vp))) {
            lb[k] = k == 1u ? "TYPE" : "";
            str_cpy(v[k], "-", 14);
        } else {
            lb[k] = ow.fx_sel == 5u ? (k == 1u ? "LOW" : OW_FX_LBL[5][k - 2u]) : k == 1u ? "TYPE" : ow.fx_sel == 3u && k == 2u ? d->label :
                    OW_FX_LBL[ow.fx_sel % 6u][k - 2u];
            if (ow.fx_sel == 5u) {                         /* (EQ: signed dB) */
                v[k][0] = *vp > 0 ? '+' : 0;
                v[k][1] = 0;
                fmt_int(v[k] + str_len(v[k]), *vp);
                str_cpy(v[k] + str_len(v[k]), " dB", 14 - str_len(v[k]));
            } else if (ow.fx_sel == 4u && k == 3u) {
                fmt_int(v[k], (127 - *vp) * 100 / 127);
                str_cpy(v[k] + str_len(v[k]), "%", 2);
            } else if (ow.fx_sel == 3u && k == 1u) {
                str_cpy(v[k], ow_ins_name(*vp), 14);
            } else {
                param_format(d, *vp, v[k], &unit);
            }
            if (unit && unit[0] && str_len(v[k]) + str_len(unit) < 13u)
                str_cpy(v[k] + str_len(v[k]), unit, 14 - str_len(v[k]));
        }
        for (e = 0; v[k][e]; e++)
            sig = ow_hash(sig, (uint8_t)v[k][e]);
        sig = ow_hash(sig, (uint32_t)(ui.hot_t && ui.hot_col == k));
    }
    for (e = 0; e < 6u; e++)
        for (k = 0; k < 3u; k++)
            if (ow_fx_param(e, k, &vp))
                sig = ow_hash(sig, (uint32_t)(uint16_t)*vp);
    sig = ow_hash(sig, ow.fx_sel | (uint32_t)song.sel << 4);
    if (!ui.force && sig == ow.sig_body)
        return;
    ow.sig_body = sig;
    for (y = 0; y < ch; y += 96) {                         /* the prototype's FX SETUP: a row an effect */
        int32_t hh = ch - y < 96 ? ch - y : 96;
        uint32_t l = ow_ly_now();
        cv_begin(240, (uint32_t)hh, OW_BLACK);
        cv_oy = -y;
        ow_text_c(0, 240, 2, &AF_S, "FX SETUP", HW_DIMT);
        {                                              /* (Dec 9)
                                                        * five rows of 34 px in view, the list scrolled to keep the one
                                                        * picked in view; a mark at the edge when more is below / above */
            uint32_t top = ow.fx_sel > 4u ? ow.fx_sel - 4u : 0u, r;
            for (r = 0; r < 5u; r++) {
                int32_t yy = 18 + (int32_t)r * 34, j, on;
                const char *unit;
                e = top + r;
                on = e == ow.fx_sel;
                if (on) {
                    cv_rect(0, yy, 240, 32, OW_SELBG(l));
#ifdef STYLE_LOOK
                    cv_rect(0, yy, 5, 32, pg_trk(song.sel));
#else
                    cv_rect(0, yy, 3, 32, LY_COL[l]);
#endif
                }
                cv_text(12, yy + 2, &AF_S, ow_fx_slot_name(e), on ? LY_COL[l] : HW_WHITE);
                cv_text(12, yy + 17, &AF_S, e >= 3u ? "TRACK" : "SHARED", HW_DIMT);   /* (Dec 9: shorter) */
                if (e == 5u) {                             /* EQ: FLAT, or its three gains; its curve, filled */
                    int16_t *g[3];
                    int32_t zc = yy + 23;
                    uint16_t lc = on ? LY_LIGHT[l] : LY_COL[l], fc = ux_mix(on ? OW_SELBG(l) : OW_BLACK, LY_COL[l], 45);
                    for (j = 0; j < 3; j++)
                        (void)ow_fx_param(5u, (uint32_t)j, &g[j]);
                    if (!*g[0] && !*g[1] && !*g[2])
                        str_cpy(b, "FLAT", sizeof b);
                    else {
                        b[0] = 0;
                        for (j = 0; j < 3; j++) {
                            if (j)
                                str_cpy(b + str_len(b), " \xb7 ", sizeof b - str_len(b));
                            if (*g[j] > 0)
                                str_cpy(b + str_len(b), "+", sizeof b - str_len(b));
                            fmt_int(b + str_len(b), *g[j]);
                        }
                    }
                    cv_text_r(228, yy + 2, &AF_S, b, on ? HW_WHITE : HW_DIMT, on ? OW_SELBG(l) : OW_BLACK);
                    for (j = 0; j < 112; j++) {            /* the response: LOW, MID, HIGH blended smoothly across */
                        float u = (float)j / 111.0f, a1 = sat(u / 0.42f), a2 = sat((u - 0.58f) / 0.42f), wl, wh, db;
                        int32_t yc, q;
                        a1 = a1 * a1 * (3.0f - 2.0f * a1);
                        a2 = a2 * a2 * (3.0f - 2.0f * a2);
                        wl = 1.0f - a1;
                        wh = a2;
                        db = (float)*g[0] * wl + (float)*g[2] * wh + (float)*g[1] * (1.0f - wl - wh);
                        yc = zc - (int32_t)(db * 0.75f + (db >= 0.0f ? 0.5f : -0.5f));
                        for (q = yc < zc ? yc + 1 : zc + 1; q < (yc < zc ? zc : yc); q++)
                            cv_pset(116 + j, q, fc);   /* (the fill between the flat line and the curve) */
                        cv_pset(116 + j, zc, OW_GR(0x22, 0x2a, 0x36));
                        cv_pset(116 + j, yc, lc);
                        cv_pset(116 + j, yc + 1, lc);
                    }
                    for (j = 0; j < 3; j++) {              /* a mark at each band */
                        int32_t x = 116 + (j == 0 ? 10 : j == 1 ? 55 : 101), yc = zc - (int32_t)((float)*g[j] * 0.75f);
                        cv_rect(x - 1, yc - 1, 3, 3, on ? HW_WHITE : LY_LIGHT[l]);
                    }
                    continue;
                }
                if ((d = ow_fx_param(e, 0, &vp)) != 0) {
                    param_format(d, *vp, b, &unit);
                    if (e == 3u)                           /* (its kind is the row's name: here its type, as the others') */
                        str_cpy(b, ow_ins_name(*vp), sizeof b);
                    cv_text_r(228, yy + 2, &AF_S, b, on ? HW_WHITE : HW_DIMT, on ? OW_SELBG(l) : OW_BLACK);
                }
                for (j = 0; j < 2; j++) {                  /* its two settings as bars */
                    int16_t *pv;
                    const param_desc_t *dd = ow_fx_param(e, (uint32_t)j + 1u, &pv);
                    int32_t x = 120 + j * 56, w = 0;
#ifdef STYLE_LOOK
                    cv_rect(x, yy + 22, 50, 2, ux_mix(OW_BLACK, OW_FULL, 30));
#else
                    cv_rect(x, yy + 21, 50, 5, OW_RGB(0x10, 0x15, 0x1c));
#endif
                    if (dd) {
                        int32_t vv = e == 4u && j == 1 ? 127 - *pv : *pv, mn = dd->min, mx = dd->max;
                        w = (vv - mn) * 50 / (mx - mn ? mx - mn : 1);
                        w = w < 0 ? 0 : w > 50 ? 50 : w;
                    }
#ifdef STYLE_LOOK
                    if (w > 0) cv_rect(x, yy + 20, w, 6, pg_trk(j ? 2 : 1));
                    if (dd) pg_dot((x + w) * 16, (yy + 23) * 16, 72, OW_FULL, on ? OW_SELBG(l) : OW_BLACK);
#else
                    cv_rect(x, yy + 21, w, 5, e >= 3u ? LY_LIGHT[l] : LY_COL[l]);
#endif
                }
            }
            for (r = 0; r < 3u; r++) {                     /* more below (a small arrow at the bottom), or above */
                if (top == 0u)
                    cv_rect(232 - (int32_t)r, 187 - (int32_t)r, 1 + 2 * (int32_t)r, 1, HW_DIMT);
                else
                    cv_rect(232 - (int32_t)r, 10 + (int32_t)r, 1 + 2 * (int32_t)r, 1, HW_DIMT);
            }
        }
        cv_oy = 0;
        cv_blit(0, (uint32_t)(HW_Y0 + y));
    }
    {
        uint32_t dm = 0;
        for (k = 0; k < 4u; k++)
            dm |= (uint32_t)(!lb[k][0]) << k;
        ow_kbar(lb, v, dm);
    }
}

/* SEL tapped (ui_input.c page_tap): a synth track's HOLD on / off (seq.c: the keys latch, up to 4; off: they end);
 * a drum track's fill (ow_fill_tap) */
static void ow_fill_tap(void);
static int ow_sel_tap(void)
{
    uint32_t b = 1u << song.sel;
    if (drum_track(TSEL)) {                                /* a drum track: a fill */
        ow_fill_tap();
        return 1;
    }
    if (ow_hold & b) {
        ow_hold &= (uint8_t)~b;
        ow_hold_off |= (uint8_t)b;
        ui_message("HOLD OFF");
    } else {
        ow_hold |= (uint8_t)b;
        ui_message("HOLD: KEYS LATCH");
    }
    ui.force = 1;
    return 1;
}

/* ------------------------------------------------- SEL on drums: a fill --- */
/* SEL on a drum track while it plays: beats 3 and 4 of the bar (this one, or the next when it is
 * too late for this one) become a fill made from the track's own beat, and the next downbeat gets a crash; then the
 * steps are put back. Each press the next kind: SNARE ROLL (louder and louder), TOM RUN (high to low), STUTTER (beat 3
 * again, its last 16ths doubled), DROP (the kick, then a snare double). The kicks stay the beat's own */
static const char *const OW_FILL_NAME[4] = {"SNARE ROLL", "TOM RUN", "STUTTER", "DROP"};
/* SEL held on a drum track (Dec 2, the prototype's "hold: 2 bars"): a 2-bar fill: a bar building up (its own beat, a
 * snare rising through its second half), then the next bar's beats 3 and 4 the fill, the downbeat after a crash */
static struct {
    uint8_t req, st, trk, kind, play, two, wait;   /* (wait: written while its steps play: the next pass) */   /* st: 0 none, 1 written (before it), 2 playing it, 3 its downbeat
                                              * playing; play: the kind asked for, kind: the next press's; two: 2 bars */
    uint16_t at, d, n;                   /* the fill's first step, the downbeat after it, its steps (8 or 32) */
    step_t bak[33];                      /* the steps it replaced, then the downbeat */
} fl;

static void ow_fill_write(track_t *t)
{
    uint32_t i, len = (uint32_t)clamp(t->p[P_SLEN], 1, TSTEP), sk = drum_kit_plays(t->p[P_E0]) == DK_SK1;
    uint32_t hi = sk ? 2u : 6u, lo = 5u;                   /* (the kits' high and low toms: eng_drum.c lanes) */
    uint32_t f0 = fl.n - 8u;                               /* (the fill's 8 steps: the last of its n) */
    uint8_t lanes[8];
    for (i = 0; i < fl.n; i++)
        fl.bak[i] = t->step[fl.at + i];
    for (i = 0; i < 8u; i++)
        lanes[i] = (uint8_t)step_lanes(&fl.bak[f0 + i]);
    fl.bak[fl.n] = t->step[fl.d];
    if (fl.n == 32u)                                       /* the bar building up: a snare on the 8ths of its second
                                                            * half, louder each time, then 16ths */
        for (i = 8; i < 16u; i++) {
            step_t *s = &t->step[fl.at + i];
            if (i % 2u && i < 14u)
                continue;
            if (s->time != ST_NOTE) {
                step_clear(s);
                s->time = ST_NOTE;
                s->hit = 0;
            }
            s->hit |= 2u;
            s->vel = (uint8_t)(56u + (i - 8u) * 9u);
        }
    for (i = 0; i < 8u; i++) {
        step_t *s = &t->step[fl.at + f0 + i];
        uint32_t h = lanes[i] & 1u;                        /* (the kick stays) */
        uint32_t v = 60u + 9u * i;
        if (fl.play == 0u)
            h |= 2u;                                       /* SNARE ROLL */
        else if (fl.play == 1u)
            h |= i == 1u || i == 3u ? 0u : i < 4u ? 1u << hi : 1u << lo;   /* TOM RUN */
        else if (fl.play == 2u)
            h = i < 4u ? lanes[i] : lanes[i - 4u];         /* STUTTER: beat 3 again */
        else
            h = i == 0u ? 1u : i >= 6u ? 2u : 0u;          /* DROP */
        step_clear(s);
        if (h) {
            s->time = ST_NOTE;
            s->hit = (uint8_t)h;
            s->vel = (uint8_t)(fl.play == 2u ? 100u : v);
            if (fl.play == 2u && i >= 6u)
                step_set_ratchet(s, 2);
        }
    }
    {   /* the downbeat after it: its own hits and a crash (BELL: the kits' cymbal) */
        step_t *s = &t->step[fl.d];
        uint32_t h = step_lanes(&fl.bak[fl.n]) | 0x80u;
        step_clear(s);
        s->time = ST_NOTE;
        s->hit = (uint8_t)h;
        s->acc = 0x80u;
        s->vel = fl.bak[fl.n].vel ? fl.bak[fl.n].vel : 100u;
    }
    (void)len;
}

static void ow_fill_restore(void)
{
    track_t *t = &trk[fl.trk % NTRK];
    uint32_t i;
    for (i = 0; i < fl.n; i++)
        t->step[fl.at + i] = fl.bak[i];
    t->step[fl.d] = fl.bak[fl.n];
    fl.st = 0;
}

/* every pass (ui_input.c): a fill asked for is written in time, and the steps go back once it has played */
static void ow_audition_poll(void);
/* (Dec 16, round 2: a setlist) a song whose END is NEXT has stopped at its end: the next saved song (slots
 * after this one, round) loads and plays. Unsaved changes: nothing is lost, it stops there and says so */
/* (Dec 29) a section taken away (LENGTH down to UNUSED) takes its rows along, once you go on to something else: turned
 * back up before that, they are still there */
static void ow_arr_tidy(void)
{
    if (arr.nrow && arr_prune(ow.seq_view && ow.spg == 1u ? ow.ssel : ARR_NSEC)) {
        if (ow.arow > arr.nrow)
            ow.arow = arr.nrow;
        ui.force = 1;
    }
}
/* (LINK, ow_link.c) the song the other device has gone to, loaded here */
static void lk_poll(void)
{
    uint32_t s = lk_slot;
    int ok;
    char b[24];
    if (!s-- || lk_done || song.playing)
        return;
    ok = s == proj_cur_slot();                             /* (there already: as it is, changes and all) */
    if (!ok && (s >= OW_NSONG || !ow_song_used(s))) {
        str_cpy(b, "NO SONG ", sizeof b);
        if (s < OW_NSONG)
            ow_slot_label(b + 8, s);
        ui_message(b);
    } else if (!ok && proj_changed())
        ui_message("SAVE THIS SONG FIRST");
    else if (!ok)
        ok = !ow_song_load(s);
    if (lk_slot == s + 1u)                                 /* (another one told meanwhile: that one, next pass) */
        lk_done = ok ? 1u : 2u;
    ui.force = 1;
}
static uint32_t ow_next_ms;                                /* (LINK: the next song starts then, the other one ready too) */
static void ow_next_poll(void)
{
    uint32_t i, cur = proj_cur_slot();
    lk_poll();
    if (ow_next_ms && (song.playing || (int32_t)(fm1_ms - ow_next_ms) >= 0)) {
        if (!song.playing)
            transport_req = 1;
        ow_next_ms = 0;
    }
    if (!ar.gonext || song.playing || seq_counting())
        return;
    ar.gonext = 0;
    if (lk_follows())                                      /* (the other one says which song, and when) */
        return;
    if (proj_changed()) {
        ui_message("SAVE THIS SONG FIRST");
        return;
    }
    for (i = 1; i <= OW_NSONG; i++) {
        uint32_t sl = ((cur < OW_NSONG ? cur : OW_NSONG - 1u) + i) % OW_NSONG;
        if (sl != cur && ow_song_used(sl)) {
            ow_song_load(sl);
            if ((ow_mout & 0x21u) == 0x21u && !song.g[G_CLOCK])
                ow_next_ms = (fm1_ms + LK_WAIT) | 1u;
            else
                transport_req = 1;
            ui.force = 1;
            return;
        }
    }
    ui_message("NO NEXT SONG");
}
static void ow_fill_poll(void)
{
    ow_audition_poll();                                    /* (PITCH: the step heard once the knob rests) */
    ow_arr_tidy();
    ow_next_poll();                                        /* (round 2) END NEXT */
    ow_svl_poll();                                         /* (Dec 26) SAVE, then the beat or song picked */
    if (ar.autofill) {                                     /* (round 2) a row's FILL: its last bar began */
        ar.autofill = 0;
        if (!fl.st && !fl.req) {
            ow_fill_on(ow_drum_trk(), 0);
            if (fl.req)
                ui.msg_t = 0;                              /* (no message: the song's own) */
        }
    }
    track_t *t = &trk[fl.trk % NTRK];
    uint32_t len = (uint32_t)clamp(t->p[P_SLEN], 1, TSTEP), cur = t->seq_idx % len, bar;
    if (fl.st && (!song.playing || !drum_track(t))) {      /* stopped: back at once */
        ow_fill_restore();
        fl.req = 0;
        return;
    }
    if (fl.req && !fl.st && ar.on && ar_active()) {       /* (Dec 16, round 2) the arrangement plays: the bars that come
                                                            * are the player's (ar_peek), not the next ones written */
        uint32_t b0 = ar_peek(0), late = cur % 16u >= 7u, b1 = ar_peek(late ? 1u : 0u), b2 = ar_peek(late ? 2u : 1u);
        fl.req = 0;
        if (fl.two && !late && b2 == b1 + 1u && ar_peek(2) * 16u + 16u <= len) {   /* (2 bars: the next two, written
                                                            * one after the other) */
            b1 = ar_peek(1);
            fl.at = (uint16_t)(b1 * 16u);
            fl.n = 32;
            fl.d = (uint16_t)((ar_peek(3) * 16u) % len);
        } else {
            fl.at = (uint16_t)(b1 * 16u + 8u);
            fl.n = 8;
            fl.d = (uint16_t)((b2 * 16u) % len);
        }
        (void)b0;
        if ((uint32_t)fl.at + fl.n > len || (fl.d >= fl.at && fl.d < fl.at + fl.n))
            return;                                        /* (a part bar, or the downbeat inside it: none) */
        ow_fill_write(t);
        fl.st = 1;
        fl.wait = cur >= fl.at && cur < fl.at + fl.n;
        return;
    }
    if (fl.req && !fl.st && song.playing && fl.two && len >= 48u) {   /* 2 bars: from the next bar (a song of 3 bars
                                                                       * or more: the fill's 2 and the downbeat) */
        bar = cur / 16u + 1u;
        if (bar * 16u + 32u >= len)
            bar = 0;
        fl.at = (uint16_t)(bar * 16u);
        fl.n = 32;
        fl.d = (uint16_t)((bar * 16u + 32u) % len);
        ow_fill_write(t);
        fl.st = 1;
        fl.wait = cur >= fl.at && cur < fl.at + fl.n;
        fl.req = 0;
        return;
    }
    if (fl.req && !fl.st && song.playing) {
        fl.n = 8;
        bar = cur / 16u;
        if (cur % 16u >= 7u)                               /* (too late for this bar's beat 3: the next bar) */
            bar = (bar + 1u) % ((len + 15u) / 16u);
        if (bar * 16u + 16u > len) {                       /* (a part bar: none) */
            fl.req = 0;
            return;
        }
        fl.at = (uint16_t)(bar * 16u + 8u);
        fl.d = (uint16_t)((bar * 16u + 16u) % len);
        ow_fill_write(t);
        fl.st = 1;
        fl.wait = cur >= fl.at && cur < fl.at + fl.n;
        fl.req = 0;
        return;
    }
    if (fl.st == 1u && fl.wait && !(cur >= fl.at && cur < fl.at + fl.n))
        fl.wait = 0;
    else if (fl.st == 1u && !fl.wait && cur >= fl.at && cur < fl.at + fl.n)
        fl.st = 2;
    else if (fl.st == 2u && cur == fl.d)
        fl.st = 3;
    else if (fl.st == 2u && !(cur >= fl.at && cur < fl.at + fl.n))
        ow_fill_restore();                                 /* (round 2: it played and somewhere else came next, a jump:
                                                            * back now, never left in the steps) */
    else if (fl.st == 3u && cur != fl.d)
        ow_fill_restore();
}

/* SEL on a drum track (ow_sel_tap; held: two = 1) */
static void ow_fill_tap2(uint32_t two);
static void ow_fill_on(uint32_t k, uint32_t two);
static void ow_fill_tap(void) { ow_fill_tap2(0); }
static void ow_fill_tap2(uint32_t two) { ow_fill_on(song.sel, two); }
/* (Dec 16, round 2) the first drum track (hold HOME's FILL, a row's FILL), NTRK none */
static uint32_t ow_drum_trk(void)
{
    uint32_t k;
    if (drum_track(TSEL))
        return song.sel;
    for (k = 0; k < NTRK; k++)
        if (drum_track(&trk[k]))
            return k;
    return NTRK;
}
static void ow_fill_on(uint32_t k, uint32_t two)
{
    if (!song.playing) {
        ui_message("PLAY, THEN " CN_SEL ": A FILL");
        return;
    }
    if (fl.st || fl.req || k >= NTRK)
        return;                                            /* (one at a time) */
    if (two && clamp(trk[k].p[P_SLEN], 1, TSTEP) < 48)     /* (2 bars and the downbeat after: 3 bars or more) */
        two = 0;
    fl.trk = (uint8_t)k;
    fl.req = 1;
    fl.two = (uint8_t)two;
    fl.play = fl.kind & 3u;
    ui_say(two ? "2-BAR FILL: " : "FILL: ", OW_FILL_NAME[fl.play]);
    fl.kind = (uint8_t)((fl.kind + 1u) & 3u);
}

/* SEL (Dec 2): tapped, a synth track's HOLD or a drum track's fill (ow_sel_tap); held 0.4 s on a drum track, a 2-bar
 * fill (a synth track: nothing). Felucca's SCL layer (the scales) no longer opens: the CHORD page has them */
#if BOARD_SMK37                                            /* (held on SEQ, PERFORM it is for more of the pads) */
#define OW_SEL_FILL2 (smk_mode == SMK_KEYS || smk_mode == SMK_FX)
#else
#define OW_SEL_FILL2 1
#endif
static void ow_sel_btn(uint32_t pressed)
{
    static uint32_t t0;
    uint32_t down = (ui_btn >> panel.btn[B_SCL]) & 1u;
    if (UI_MENU || ui.confirm || name_on()) {
        t0 = 0;
        return;
    }
    if ((down || (pressed >> panel.btn[B_SCL]) & 1u) && !t0)   /* (pressed: a tap within one long frame counts) */
        t0 = OW_T0();
    if (down && !(t0 & 2u) && fm1_ms - (t0 & ~3u) >= OW_LONG(400u)) {
        t0 |= 2u;                                          /* held */
        if (drum_track(TSEL) && OW_SEL_FILL2)
            ow_fill_tap2(1);
    }
    if (!down && t0) {
        if (!(t0 & 2u) && !ow.sel_combo) {                 /* tapped */
            if (ow_seq_on() && !ow.seq_view) {   /* (Dec 3) our SEQ: WRITE / PLAY (Dec 20: drum tracks too; their
                                                            * fills stay on SEL on HOME and in PERFORM) */
                ow.wr = !ow.wr;
                ow.added = 0;
                ui_message(BOARD_SMK37 && drum_track(TSEL) ? (ow.wr ? CN_WRITE : CN_PLAY) : !ow.wr ? "PLAY: KEYS JUST PLAY" : song.playing && !drum_track(TSEL) ? "WRITE: KEYS RECORD" : "WRITE: KEYS ADD NOTES");
            } else {
                (void)ow_sel_tap();
            }
        }
        t0 = 0;
        ow.sel_combo = 0;
    }
}

static int ow_sel_led(void)                                /* SEL lit: HOLD on, or a fill coming or playing */
{
    return (int)(((ow_hold >> song.sel) & 1u) || (fl.trk == song.sel && (fl.req || fl.st)));
}

/* ------------------------------------------------------------ SAVE --- */
/* SAVE tapped: the song saved where it is (its slot); a song never saved: the SAVE menu.
 * SAVE held 0.5 s: the SAVE menu (it stays open): KNOB 1 WHAT (SONG, SOUND = the selected track's sound, UNDO = put back
 * the last sound or pattern load), KNOB 2 the slot (songs A..D, Felucca's project slots for now; sounds 1..128, the
 * user presets), KNOB 3 the name's cursor, KNOB 4 its letter. SAVE again: done, or the
 * menu stays and says why not; PLAY plays or stops; another button: cancelled (and does its job) */
#define OW_NAME 12u
static const char OW_CHARS[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-#&";
enum { SV_SONG, SV_SOUND, SV_UNDO };
static struct {
    uint8_t view, what, slot, cur;
    char name[OW_NAME + 1u];
    uint32_t t0;
    uint32_t said;                                         /* (Dec 22) the message SAVE gave last (its hash): ow_sv_said */
#if STYLE_GUARD
    uint8_t ask;                                           /* another firmware's music is where this would go: 1 KEEP
                                                            * (first), 2 ERASE; KNOB 1 picks, SAVE does it (owner.c) */
#endif
} sv;
#if STYLE_GUARD
static int own_other(void);
static const char *own_who(void);
static int own_replace(void);
#endif
static int ow_sv_said(void) { return ui.msg_t && sv.said && sv.said == str_hash(7u, ui.msg); }

static int ow_save_on(void) { return sv.view && !UI_MENU && !ui.confirm && !name_on(); }

static void ow_sv_name(void)                               /* the slot's name, or (empty) the music's / sound's own */
{
    char b[24];
    b[0] = 0;
    if (sv.what == SV_SONG) {
        if (!ow_song_name(sv.slot, b) || !b[0])
            project_cur_name(b);
    } else if (sv.what == SV_SOUND) {
        if (up_used(sv.slot))
            up_name(sv.slot, b);
        else
            sound_name(TSEL, b);
    }
    memset(sv.name, ' ', OW_NAME);
    sv.name[OW_NAME] = 0;
    memcpy(sv.name, b, str_len(b) < OW_NAME ? str_len(b) : OW_NAME);
    sv.cur = 0;
}

/* the slot the menu starts at: the song's own; the user sound's own (Dec 22, 128 of them), else the first empty one */
static uint8_t ow_sv_slot0(void)
{
    uint32_t k = user_of(TSEL);
    if (sv.what == SV_SONG)
        return proj_cur_slot() < OW_NSONG ? (uint8_t)proj_cur_slot() : 0u;
    if (k < UP_SLOTS)
        return (uint8_t)k;
    for (k = 0; k < UP_SLOTS; k++)
        if (!up_used(k))
            return (uint8_t)k;
    return 0;
}

static void ow_sv_open(void)
{
    sv.view = 1;
#if STYLE_GUARD
    sv.ask = 0;
#endif
    if (sv.what != SV_SONG || proj_cur_slot() < OW_NSONG)
        sv.slot = ow_sv_slot0();
    ow_sv_name();
    ui.force = 1;
}

#if STYLE_GUARD
static void ow_sv_ask(void)                                /* the SAVE menu at its question: another firmware's music */
{
    sv.what = SV_SONG;
    ow_sv_open();
    sv.ask = 1;
}
#endif
static void ow_sv_trim(char *b)                            /* the name without its trailing spaces */
{
    uint32_t n = OW_NAME;
    memcpy(b, sv.name, OW_NAME);
    b[OW_NAME] = 0;
    while (n && b[n - 1u] == ' ')
        b[--n] = 0;
}

static int ow_sv_do(void)                                  /* 0: done; 1: not (the message says why) */
{
    char b[OW_NAME + 1u];
    int rc = 0;
    ow_sv_trim(b);
#if STYLE_GUARD
    if (sv.what != SV_UNDO && own_other() && !song.playing && !chain_busy()) {
        if (sv.ask != 2u) {                                /* SAVE: asked first; SAVE again on KEEP: nothing saved */
            rc = !sv.ask;
            if (!rc)
                ui_message("NOT SAVED");
            sv.said = str_hash(7u, ui.msg);
            sv.ask = (uint8_t)rc;
            return rc;
        }
        rc = own_replace();
        sv.ask = 0;
        if (rc) {
            ui_message("ERASE ERROR");
            sv.said = str_hash(7u, ui.msg);
            return 1;
        }
    }
#endif
    if (sv.what == SV_UNDO) {
        if (chain_busy()) {
            ui_message("STOP TO UNDO");
            rc = 1;
        } else
            undo_swap();
    } else if (sv.what == SV_SOUND) {
        /* (Dec 22) the track plays the saved sound from here: its name, its
         * place in PRESETS, its slot the next SAVE's. What is heard is the same */
        static const uint8_t CAT[LY_N] = {CAT_BASS, CAT_DRUM, CAT_PAD, CAT_LEAD, CAT_FX, CAT_KEYS};   /* (LY_*'s order) */
        uint32_t c = ow_trk_cat(TSEL);
        rc = up_ui_named(2u, sv.slot % UP_SLOTS, b, c <= OW_NCAT ? CAT[ow_layer(c)] : CAT_OTHER);
        if (!rc)
            TSEL->user = (uint8_t)(sv.slot % UP_SLOTS + 1u);
    } else if (song.playing || chain_busy()) {
        ui_message("STOP TO SAVE");
        rc = 1;
    } else if (ow_song_save_as(sv.slot, b)) {
        rc = 1;                                            /* (its own message: FULL, TOO BIG, ERROR) */
    } else {
        char l[6];
        ow_slot_label(l, sv.slot);
        str_cpy(l + str_len(l), " ", 2);
        ui_say("SAVED ", l);
        str_cpy(ui.msg + str_len(ui.msg), b, sizeof ui.msg - str_len(ui.msg));
    }
    sv.said = str_hash(7u, ui.msg);
    return rc;
}

static void ow_sv_knob(uint32_t k, int32_t s)
{
#if STYLE_GUARD
    if (sv.ask) {
        if (k == 0u)
            sv.ask = s > 0 ? 2u : 1u;
        return;
    }
#endif
    if (k == 0u) {
        sv.what = (uint8_t)clamp((int32_t)sv.what + s, SV_SONG, SV_UNDO);
        sv.slot = ow_sv_slot0();
        ow_sv_name();
    } else if (k == 1u && sv.what != SV_UNDO) {
        sv.slot = (uint8_t)clamp((int32_t)sv.slot + s, 0, sv.what == SV_SONG ? (int32_t)OW_NSONG - 1 : (int32_t)UP_SLOTS - 1);
        ow_sv_name();
    } else if (k == 2u && sv.what != SV_UNDO) {
        sv.cur = (uint8_t)clamp((int32_t)sv.cur + s, 0, OW_NAME - 1);
    } else if (k == 3u && sv.what != SV_UNDO) {
        uint32_t i, n = sizeof OW_CHARS - 1u;
        for (i = 0; i < n && OW_CHARS[i] != sv.name[sv.cur]; i++)
            ;
        i = i == n ? 0u : i;
        sv.name[sv.cur] = OW_CHARS[(uint32_t)clamp((int32_t)i + s, 0, (int32_t)n - 1)];
    }
}

/* SAVE (every pass; ui_input.c, in place of Felucca's tap = SAVE pages, hold = UNDO) */
static void ow_save_btn(uint32_t pressed)
{
    uint32_t bs = 1u << panel.btn[B_SAVE], down = (ui_btn & bs) != 0u, k;
    int32_t s;
    if (UI_MENU || ui.confirm || name_on()) {
        sv.t0 = 0;
        sv.view = 0;
        return;
    }
    if (sv.view)                                           /* (Dec 22: a sound saved while playing was refused, the
                                                            * menu gone with its name) PLAY stops or starts, the menu stays */
        pressed &= ~(1u << panel.btn[B_PLAY]);
    if (sv.view && !sv.t0 && pressed) {                    /* open: SAVE does it, another button cancels */
        int stay = 0;
        if (pressed & bs) {
            stay = ow_sv_do();                             /* (not saved: the menu stays, with what was chosen) */
            sv.t0 = fm1_ms | 3u;                           /* (this press: nothing more) */
        }
        sv.view = (uint8_t)stay;
        ui.force = 1;
        return;
    }
    if ((down || (pressed & bs)) && !sv.t0)                /* (pressed: a tap over within one long frame counts too) */
        sv.t0 = OW_T0();
    if (down && !(sv.t0 & 2u) && !sv.view && fm1_ms - (sv.t0 & ~3u) >= OW_LONG(500u)) {
        sv.t0 |= 2u;                                       /* held: the menu */
        ow_sv_open();
    }
    if (sv.view)
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0) {
                ow_sv_knob(k, s);
                ui.hot_col = (uint8_t)k;
                ui.hot_t = 40;
            }
    if (down || !sv.t0)
        return;
    k = sv.t0 & 2u;
    sv.t0 = 0;
    if (k)
        return;
    if (proj_cur_slot() < OW_NSONG && !song.playing && !chain_busy()) {   /* tapped: where it is */
        sv.what = SV_SONG;
        sv.slot = (uint8_t)proj_cur_slot();
        project_cur_name(sv.name);
#if STYLE_GUARD
        if (own_other()) {                                 /* (the question, on the page) */
            ow_sv_open();
            sv.ask = 1;
            return;
        }
#endif
        {
            char b[OW_NAME + 1u];
            str_cpy(b, sv.name, sizeof b);
            if (ow_song_save_as(sv.slot, 0))
                ;                                          /* (its own message) */
            else {
                char l[6];
                ow_slot_label(l, sv.slot);
                str_cpy(l + str_len(l), " ", 2);
                ui_say("SAVED ", l);
                str_cpy(ui.msg + str_len(ui.msg), b, sizeof ui.msg - str_len(ui.msg));
            }
            sv.said = str_hash(7u, ui.msg);
        }
    } else if (proj_cur_slot() < OW_NSONG) {
        ui_message("STOP TO SAVE");
        sv.said = str_hash(7u, ui.msg);
    } else {
        sv.what = SV_SONG;
        ow_sv_open();                                      /* never saved: the menu */
    }
}

static void ow_save_draw(void)
{
    ow_theme();                                            /* (the selected track's colour) */
    static const char *const WHAT[3] = {"SONG", "SOUND", "UNDO"};
    char v[4][14], b[24], nm[OW_NAME + 1u];
    const char *lb[4] = {"WHAT", "SLOT", "CURSOR", "LETTER"};
#if STYLE_GUARD
    if (sv.ask) {                                          /* another firmware's music: keep it, or erase it */
        const char *al[4] = {"MUSIC", "-", "-", "-"};
        int32_t yy, hh = OW_BAR_Y - HW_Y0;
        uint32_t sg = ow_hash(0xA5C3u + sv.ask, ui.hot_t ? ui.hot_col + 1u : 0u);
        if (!ui.force && sg == ow.sig_body)
            return;
        ow.sig_body = sg;
        for (yy = 0; yy < hh; yy += 96) {
            int32_t h1 = hh - yy < 96 ? hh - yy : 96;
            cv_begin(240, (uint32_t)h1, OW_BLACK);
            cv_oy = -yy;
            ow_text_c(0, 240, 6, &AF_S, sv.what == SV_SONG ? "SAVE SONG" : "SAVE SOUND", HW_DIMT);
            ow_text_c(0, 240, 30, &AF_M, own_who(), HW_WHITE);
#if BOARD_SMK37
            ow_text_c(0, 240, 50, &AF_M, "left songs on this keyboard", HW_WHITE);
            ow_text_c(0, 240, 78, &AF_S, "They can't be opened here. To save yours,", HW_DIMT);
            ow_text_c(0, 240, 94, &AF_S, "erase them. A computer can keep a copy.", HW_DIMT);
            ow_text_c(0, 240, 126, &AF_S, sv.ask == 2u ? "PRESS BT: ERASES THEM, SAVES YOURS" : "TURN K1 TO ERASE, THEN PRESS BT",
                      sv.ask == 2u ? OW_REC : HW_WHITE);
            ow_text_c(0, 240, 144, &AF_S, "PATCH: GO BACK, KEEP THEM", HW_DIMT);
#else
            ow_text_c(0, 240, 50, &AF_M, "music is on this FM-1", HW_WHITE);
            ow_text_c(0, 240, 78, &AF_S, "To save here, erase its songs and sounds.", HW_DIMT);
            ow_text_c(0, 240, 94, &AF_S, "Back them up on a computer first.", HW_DIMT);
            ow_text_c(0, 240, 126, &AF_S, sv.ask == 2u ? CN_SAVE " ERASES THEM, THEN SAVES" : CN_SAVE " KEEPS THEM, SAVES NOTHING",
                      sv.ask == 2u ? OW_REC : HW_WHITE);
            ow_text_c(0, 240, 144, &AF_S, CN_K "1: KEEP OR ERASE", HW_DIMT);
#endif
            cv_oy = 0;
            cv_blit(0, (uint32_t)(HW_Y0 + yy));
        }
        str_cpy(v[0], sv.ask == 2u ? "ERASE" : "KEEP", 14);
        for (yy = 1; yy < 4; yy++)
            str_cpy(v[yy], "-", 14);
        ow_kbar(al, v, 14u);
        return;
    }
#endif
    uint32_t k, sig = 2166136261u, used;
    uint32_t stop = sv.what != SV_UNDO && (song.playing || seq_counting());   /* (nothing is saved while playing) */
    int32_t y, ch = OW_BAR_Y - HW_Y0, x;
    str_cpy(v[0], WHAT[sv.what % 3u], 14);
    if (sv.what == SV_SONG) {
        ow_slot_label(v[1], sv.slot);
    } else if (sv.what == SV_SOUND) {
        fmt_int(v[1], sv.slot + 1);
    } else {
        str_cpy(v[1], "-", 14);
    }
    fmt_int(v[2], sv.cur + 1);
    v[3][0] = sv.name[sv.cur] == ' ' ? '_' : sv.name[sv.cur];
    v[3][1] = 0;
    used = sv.what == SV_SONG ? (uint32_t)ow_song_name(sv.slot, b) : sv.what == SV_SOUND ? (uint32_t)up_used(sv.slot) : 0u;
    if (sv.what == SV_SOUND && used)
        up_name(sv.slot, b);
    for (k = 0; k < OW_NAME; k++)
        sig = ow_hash(sig, (uint8_t)sv.name[k]);
    sig = ow_hash(sig, sv.what | (uint32_t)sv.slot << 2 | (uint32_t)sv.cur << 10 | used << 15 |
                       (uint32_t)(ui.hot_t ? ui.hot_col + 1u : 0u) << 16 | stop << 19);
    if (!ui.force && sig == ow.sig_body)
        return;
    ow.sig_body = sig;
    for (y = 0; y < ch; y += 96) {                         /* the prototype's SAVE: the slot, what it replaces, the name */
        int32_t hh = ch - y < 96 ? ch - y : 96;
        uint32_t l = ow_ly_now();
        cv_begin(240, (uint32_t)hh, OW_BLACK);
        cv_oy = -y;
        ow_text_c(0, 240, 6, &AF_S, sv.what == SV_SONG ? "SAVE SONG" : sv.what == SV_SOUND ? "SAVE SOUND" : "UNDO", HW_DIMT);
        if (sv.what == SV_UNDO) {
            ow_text_c(0, 240, 60, &AF_M, "Put back the last", HW_WHITE);
            ow_text_c(0, 240, 80, &AF_M, "sound or pattern load", HW_WHITE);
            ow_text_c(0, 240, 140, &AF_S, CN_SAVE " UNDOES \xb7 " CN_HOME " CANCELS", HW_WHITE);
        } else {
            if (sv.what == SV_SONG)
                ow_slot_label(b, sv.slot);
            else {
                str_cpy(b, "SOUND ", sizeof b);
                fmt_int(b + 6, (int32_t)sv.slot + 1);
            }
            ow_text_c(0, 240, 22, &AF_M, b, HW_WHITE);
            if (used) {
                str_cpy(nm, b, sizeof nm);
                if (sv.what == SV_SONG)
                    (void)ow_song_name(sv.slot, nm);
                else
                    up_name(sv.slot, nm);
                str_cpy(b, "REPLACES ", sizeof b);
                str_cpy(b + 9, nm[0] ? nm : "(NO NAME)", sizeof b - 9);
                ow_text_c(0, 240, 44, &AF_S, b, OW_REC);
            } else
                ow_text_c(0, 240, 44, &AF_S, "EMPTY SLOT", HW_DIMT);
            x = 120 - 17 * (int32_t)OW_NAME / 2;            /* the name: a box a letter, the cursor's lit */
            for (k = 0; k < OW_NAME; k++) {
                char c[2] = {sv.name[k], 0};
                int32_t cx = x + (int32_t)k * 17, on = k == sv.cur;
                cv_rect(cx + 1, 66, 15, 24, on ? LY_BG[l] : OW_GR(0x10, 0x15, 0x1c));
                if (on)
                    cv_rect(cx + 1, 88, 15, 2, LY_LIGHT[l]);
                if (c[0] != ' ')
                    ow_text_c(cx + 1, 15, 70, &AF_M, c, on ? LY_LIGHT[l] : HW_WHITE);
            }
            if (sv.what == SV_SOUND) {
                char sn[24];
                sound_name(TSEL, sn);
                str_cpy(b, "BASED ON ", sizeof b);
                str_cpy(b + 9, sn, sizeof b - 9);
                ow_text_c(0, 240, 100, &AF_S, b, HW_DIMT);
            }
#ifdef STYLE_LOOK
            { if (stop) { const char *m = "PLAYING: PRESS PLAY TO STOP FIRST"; pg_chip((240 - text_w(&AF_S, m) - 10) / 2, 139, m, OW_REC, lk.recon); } else ow_text_c(0, 240, 140, &AF_S, CN_SAVE " SAVES \xb7 " CN_HOME " CANCELS", HW_WHITE); }
#else
            ow_text_c(0, 240, 140, &AF_S, stop ? "PLAYING: PRESS PLAY TO STOP FIRST" : CN_SAVE " SAVES \xb7 " CN_HOME " CANCELS", stop ? T_REC : HW_WHITE);
#endif
            ow_text_c(0, 240, 158, &AF_S, CN_K "3 / " CN_K_ "4: THE NAME", HW_DIMT);
        }
        cv_oy = 0;
        cv_blit(0, (uint32_t)(HW_Y0 + y));
    }
    if (sv.what == SV_UNDO)
        for (k = 1; k < 4u; k++)
            str_cpy(v[k], "-", 14);
    ow_kbar(lb, v, sv.what == SV_UNDO ? 14u : 0u);
}
#include "ow_rec.c"                                         /* (Dec 27) REC long-pressed: the RECORDING page */
#if BOARD_SMK37
#include "smk_pads.c"                                       /* the SMK-37's pads, faders and wheels */
#endif
