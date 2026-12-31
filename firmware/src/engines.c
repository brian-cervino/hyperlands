/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Engine table (order = PRESETS browsing order and the engine numbers of the editor protocol), the
 * factory patterns (SAVE > PHRASES) and the parts' sounds at power-on. */
#include "../engines/src/dsp.c"   /* Felucca-Engines (MIT): the shared DSP blocks */

/* The parts' engine memory (1.5): a part plays one engine at a time, so the engines with large per-part state
 * (engine_t.mem: PHYS's slots, GRAIN's grains and index, DRUM's lanes, FM6's notes, SLICE's reverse windows)
 * keep it in one region per part instead of an array each. The region holds the state of the engine that
 * last claimed it (eng_mem_owner); a switch to another such engine zeroes its engine_t.mem bytes, which is
 * the state each had at power-on, so a switch sounds as it did with the arrays (tests/union_test.c). State
 * that runs on across notes and switches stays outside (WHEEL's wheels, GRAIN's random numbers).
 * Sized by the largest, ADPCM when it is built (else PHYS, 3 x SYMP's slot); an engine that needs more than ENG_MEM_PART grows it for
 * every part (x NPART of the pool). Zero-initialised pool section: main.c fm1_cstart clears it. */
#ifndef OW_LEAN_MEM
#define OW_LEAN_MEM FM1SK_UI
#endif
#if OW_LEAN_MEM && !STYLE_OLD_KITS
#define ENG_MEM_PART (9216u + 24u * (uint32_t)(sizeof(void *) - 4u))   /* (Dec 28: a style without Felucca's drum kits: its lanes are
                                * smaller, drum_voice.c dv_coef_t; the host's pointers are 8 bytes) */
#elif OW_LEAN_MEM
#define ENG_MEM_PART 10368u    /* (Hyperlands, Dec 16: the lean build's engines; DRUM the largest since Dec 27 (12 lanes),
                                * MONO ~8.8 KB; DRUM's room lines apart: eng_drum.c kv_room_line) */
#elif FELUCCA_ADPCM
#define ENG_MEM_PART 13344u    /* ADPCM: its 192 ms echo line, 8 voices and the DSP (13288 B; the host's pointers 13320) */
#else
#define ENG_MEM_PART 12888u
#endif
static union {
    uint64_t align;
    uint8_t b[ENG_MEM_PART];
} eng_mem[NPART] __attribute__((section(".pool")));
static uint8_t eng_mem_owner[NPART];       /* engine index + 1 whose state is in the region, 0 = none (zeros) */
#define ENG_MEM(p) ((void *)eng_mem[p].b)  /* part p's region (p < NPART) */
#define ENG_MEM_FITS(name, size) _Static_assert((size) <= ENG_MEM_PART, name " state over ENG_MEM_PART")

/* FM-1 SK (Dec 3): a style firmware builds the engines its sounds use. Off World's sounds are SYNTH and SYNTH 2 (and
 * DRUM's kits; SAMPLE and GRAIN for the user samples; FM6 stays: the user presets and backups are built round it), so
 * ANALOG PHASE LOFI VOICE TRIO WHEEL PHYS NOISE are left out (OW_LEAN): each is a silent place-holder in its slot (the
 * numbers never move, as DIGITAL's ENG_FM4_GONE), never offered (eng_ok), and a track or a preset that names one
 * plays SYNTH (set_engine_of). Another style firmware sets OW_LEAN 0, or keeps the ones it uses */
#ifndef OW_LEAN
#define OW_LEAN FM1SK_UI
#endif
#if !OW_LEAN
#include "../engines/src/eng_analog.c"   /* Felucca-Engines (MIT): ANALOG LOFI TRIO WHEEL NOISE */
#include "../engines/src/eng_phase.c"   /* Felucca-Engines (MIT): PHASE */
#include "../engines/src/eng_lofi.c"
#endif
#include "eng_sample.c"
#if !OW_LEAN
#include "eng_formant.c"
#include "../engines/src/eng_trio.c"
#include "../engines/src/eng_wheel.c"
#endif
#if !OW_LEAN
#include "eng_grain.c"
#endif
#if !OW_LEAN
#include "eng_phys.c"           /* PHYS: DaisySP physical models (phys_dsp.c, MIT) */
#endif
#include "eng_drum.c"           /* DRUM: the 8-lane kit (drum_voice.c) */
#if !OW_LEAN
#include "../engines/src/eng_noise.c"
#endif
#include "eng_fm6.c"            /* FM6: 6-operator FM, msfa ported (fm6_core.c, Apache-2.0) */
#include "fm4_convert.c"        /* DIGITAL's tables, and its sounds -> FM6 */
#if OW_LEAN
static void ow_off_note_on(struct track *t, voice_t *v) { (void)t; (void)v; }
static void ow_off_render(struct track *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    (void)t; (void)v; (void)out; (void)n; (void)m;
}
#define OW_OFF_ENGINE(nm) {.name = nm, .page_title = {"-", "-"}, .edit = FM4_EDIT("-", "-", "-", "-", "-", "-", "-", F_INT, F_INT, 0, 0), \
                           .note_on = ow_off_note_on, .render = ow_off_render, .knob = {P_E4, P_E5, P_E6, P_REL}}
static const engine_t ENG_ANALOG = OW_OFF_ENGINE("-"), ENG_TRIO = OW_OFF_ENGINE("-"), ENG_PHYS = OW_OFF_ENGINE("-"),
                      ENG_NOISE = OW_OFF_ENGINE("-");
#if STYLE_KEEP_ENGINES
#include STYLE_KEPT_SRC          /* the small engines the style plays: core.h STYLE_KEEP_ENGINES */
#endif
#if !((STYLE_KEEP_ENGINES >> 2) & 1u)
static const engine_t ENG_PHASE = OW_OFF_ENGINE("-");
#endif
#if !((STYLE_KEEP_ENGINES >> 3) & 1u)
static const engine_t ENG_LOFI = OW_OFF_ENGINE("-");
#endif
#if !((STYLE_KEEP_ENGINES >> 5) & 1u)
static const engine_t ENG_FORMANT = OW_OFF_ENGINE("-");
#endif
#if !((STYLE_KEEP_ENGINES >> 7) & 1u)
static const engine_t ENG_WHEEL = OW_OFF_ENGINE("-");
#endif
/* (Hyperlands, Dec 16: the firmware's use case kept concise) SAMPLE and
 * GRAIN silent too; the user sample slots' flash (0xA0000..0xDBFFF) is left for the songs */
static const engine_t ENG_SAMPLE = OW_OFF_ENGINE("-"), ENG_GRAIN = OW_OFF_ENGINE("-");
#if !FM1SK_SY
static const engine_t ENG_SY_OFF = OW_OFF_ENGINE("-");   /* (SYNTH and SYNTH 2's places, Dec 6) */
#endif
static void phys_legacy(int16_t *e) { (void)e; }   /* (an old PHYS record: it plays SYNTH here) */
static const char *const N_TRIO_MODE[] = {"-"}, *const N_NOISE_MODE[] = {"-"};   /* (icons.c, ui_graph.c: never shown) */
static const param_desc_t NOISE_CLK = {"-", F_INT, 0, 0, 0, 0, 0};
#if !((STYLE_KEEP_ENGINES >> 7) & 1u)
static int32_t drw_level(const int16_t *p, uint32_t k) { (void)p; (void)k; return 0; }
#endif
#define OW_OFF_MASK (((1u << 0 | 1u << 2 | 1u << 3 | 1u << 4 | 1u << 5 | 1u << 6 | 1u << 7 | 1u << 8 | 1u << 9 | 1u << 11 | \
                     (FM1SK_SY ? 0u : 1u << 13 | 1u << 14)) & ~STYLE_KEEP_ENGINES) | STYLE_DROP_ENGINES)
#else
#define OW_OFF_MASK 0u
#endif
#if FELUCCA_FM4
#include "eng_digital.c"        /* DIGITAL: four-operator FM (retired; FELUCCA_FM4=1 builds it) */
#endif
#if FELUCCA_SLICE
#include "eng_slice.c"
#else
#include "sy_voice.c"           /* FM-1 SK: SYNTH, the prototype's analog voice (engine 13, in SLICE's place) */
#endif
#if FELUCCA_ADPCM
#include "eng_adpcm.c"           /* ADPCM: BRR waves and an FIR echo, its DSP ported from snes_spc (adpcm_dsp.c, LGPL-2.1+) */
#endif
#if FM1SK_P600
#include "eng_p600.c"            /* FM-1 SK: P600, the Prophet-600 of Guru-600 (GPL-3.0, Marc Masse): the synth swap's trial */
#endif
#if FM1SK_JUNO
#include "eng_juno.c"            /* FM-1 SK: JUNO, the Juno-106 of FM-106 (GPL-3.0, PatttF) */
#endif
#if FM1SK_JP && !FM1SK_JP_ON
static const engine_t ENG_JP = OW_OFF_ENGINE("-");
enum { JP_WAVE, JP_DET, JP_MIX, JP_BAL, JP_CUT, JP_RES, JP_ENV, JP_TYPE, JP_O2, JP_SEMI };   /* (ow_ui.c names them: never shown) */
#elif FM1SK_JP
#include "eng_jp.c"              /* FM-1 SK: SUPERSAW, the JP-8000 of M-vance / JT-80x0 (GPL-3.0, bk40-home) */
#endif
#if FM1SK_FMINI
#include "eng_fmini.c"           /* FM-1 SK: FMINI, FMini-1's monosynth (GPL-3.0, ruppert) */
#endif
#if FM1SK_UI
#include STYLE_LIB_GAINS           /* FM-1 SK: the library's levels for the banks kept whole (tools/trim_banks.py) */
#endif
#if FM1SK_MONO && !FM1SK_MONO_ON
static const engine_t ENG_MONO = OW_OFF_ENGINE("-");
#elif FM1SK_MONO
#include "eng_mono.c"            /* FM-1 SK: MONO, MONODRONE's drone engines (monodrone/: MPL-2.0, monoeater) */
#endif
#if FM1SK_OBV
#include "eng_obv.c"             /* FM-1 SK: OBERVAVE, OberVave's voice (GPL-3.0, zvenson) */
#endif
#if FM1SK_CARAVEL
#include "eng_caravel.c"         /* FM-1 SK: DRONE and ENSEMB, Caravel's (GPL-3.0, bonszaimusic) */
#endif

#if STYLE_ENGINES_N
#include STYLE_ENGINES_SRC       /* the style's own engines */
#endif

/* the editor protocol, user presets and projects store these indices: append, never reorder */
static const engine_t *const ENGINES[NENGINES] = {
    &ENG_ANALOG,                 /* 0 */
#if FELUCCA_FM4
    &ENG_DIGITAL,                /* 1 (ENGI_DIGITAL) */
#else
    &ENG_FM4_GONE,               /* 1: reserved (DIGITAL, retired: its sounds convert to FM6, fm4_convert.c) */
#endif
    &ENG_PHASE,                  /* 2 */
    &ENG_LOFI,                   /* 3 */
    &ENG_SAMPLE,                 /* 4 */
    &ENG_FORMANT,                /* 5 VOICE (eng_formant.c: "voice" is a sounding note in voice.c) */
    &ENG_TRIO,                   /* 6 */
    &ENG_WHEEL,                  /* 7 */
    &ENG_GRAIN,                  /* 8 */
    &ENG_PHYS,                   /* 9 (ENGI_PHYS) */
    &ENG_DRUM,                   /* 10 (ENGI_DRUM) */
    &ENG_NOISE,                  /* 11 */
    &ENG_FM6,                    /* 12 (ENGI_FM6) */
#if FELUCCA_SLICE
    &ENG_SLICE,                  /* 13 (FELUCCA_SLICE=0 builds without it) */
#else
#if FM1SK_SY
    &ENG_SYNTH,                  /* 13 FM-1 SK: SYNTH (sy_voice.c), when SLICE is not built */
#else
    &ENG_SY_OFF,                 /* 13 FM-1 SK: SYNTH, left out (Dec 6): a silent place */
#endif
#endif
#if FELUCCA_ADPCM
    &ENG_ADPCM,                  /* 14 (ENGI_ADPCM; FELUCCA_ADPCM=0 builds without it) */
#endif
#if FM1SK_GV
#if FM1SK_SY
    &ENG_GV,                     /* 14 FM-1 SK: SYNTH 2, the general voice (sy_voice.c, gv_voice.c) */
#else
    &ENG_SY_OFF,                 /* 14 FM-1 SK: SYNTH 2, left out (Dec 6) */
#endif
#endif
#if FM1SK_P600
    &ENG_P600,                   /* 15 FM-1 SK: P600 (eng_p600.c) */
#endif
#if FM1SK_JUNO
    &ENG_JUNO,                   /* 16 FM-1 SK: JUNO (eng_juno.c) */
#endif
#if FM1SK_JP
    &ENG_JP,                     /* 17 FM-1 SK: SUPERSAW (eng_jp.c) */
#endif
#if FM1SK_FMINI
    &ENG_FMINI,                  /* 18 FM-1 SK: FMINI (eng_fmini.c) */
#endif
#if FM1SK_MONO
    &ENG_MONO,                   /* 19 FM-1 SK: MONO (eng_mono.c) */
#endif
#if FM1SK_OBV
    &ENG_OBV,                    /* 20 FM-1 SK: OBERVAVE (eng_obv.c) */
#endif
#if FM1SK_CARAVEL
    &ENG_DRONE,                  /* 21 FM-1 SK: DRONE (Caravel's, eng_caravel.c) */
    &ENG_ENSEMB,                 /* 22 FM-1 SK: ENSEMB (Caravel's ENSEMBLE) */
#endif
#if STYLE_ENGINES_N
    STYLE_ENGINES                /* 21 ..: the style's */
#endif
};

/* a track's engine number as an index (the audio paths: a compare, cheaper than % NENGINES; a bad number: 0) */
static inline __attribute__((always_inline)) uint32_t eng_idx(uint32_t e) { return e < NENGINES ? e : 0u; }

/* part t's engine memory goes to its engine (t->engine; voice.c engine_block, once a block: on a switch, after
 * the old engine's fade, before any note on the new one): zeroed (its engine_t.mem bytes) when another
 * engine's state is in it. An engine without memory leaves it as it is: a switch back finds its state. */
static void eng_mem_claim(const track_t *t)
{
    uint32_t p = (uint32_t)(t - trk), e, k, n;
    uint32_t *w;
    if (p >= NPART)
        return;
    e = eng_idx(t->engine);
    n = ENGINES[e]->mem;
    if (!n || eng_mem_owner[p] == e + 1u)
        return;
    w = (uint32_t *)ENG_MEM(p);
    for (k = 0; k < (n + 3u) / 4u; k++)
        w[k] = 0;
    eng_mem_owner[p] = (uint8_t)(e + 1u);
}

/* the sample source a track's sound plays that has no data (SAMPLE's SET, GRAIN's SRC, SLICE's SRC: an empty or
 * invalid user slot, a set or PIANO this build lacks): its name (it plays a sine: eng_sample.c smp_sine), 0 = none;
 * *code a small number for it (1.., per engine and source) so the UI says it once (ui_input.c sample_notice) */
static uint8_t snd_said[NTRK];   /* per track: the code last said, 0 = none (a project load clears them: said again) */
static const char *snd_missing(const track_t *t, uint32_t *code)
{
    const engine_t *e = ENGINES[eng_idx(t->eng_req)];
    uint32_t si = (uint32_t)t->p[P_E0] % SMP_NALL;
#if FELUCCA_SLICE
    if (e == &ENG_SLICE) {
        si = slc_src_of(t->p);
        *code = 64u + si;
        return slc_get(si) ? 0 : N_SLC_SRC[si];
    }
#endif
#if OW_LEAN
    (void)si;
    (void)e;
    (void)code;
    return 0;                                            /* (no sampling here) */
#else
    if (e != &ENG_SAMPLE && e != &ENG_GRAIN)
        return 0;
    *code = (e == &ENG_GRAIN ? 32u : 1u) + si % 32u;
    return smp_set_missing(si) ? SMP_ALL_NAMES[si] : 0;
#endif
}

/* the order the engines are shown in (PRESETS browsing and its ENG knob, the EDIT layer's keys, the editor's list):
 * engine indices, never DIGITAL's reserved 1 (with FELUCCA_FM4 it follows FM6). The indices stay as they are (the
 * stores and the protocol hold them); only this table orders them */
static const uint8_t ENGINE_ORDER[NENG_SHOWN] = {
    0,                           /* ANALOG */
    12,                          /* FM6 */
#if FELUCCA_FM4
    1,                           /* DIGITAL */
#endif
    2, 3, 4, 5, 6, 7, 8, 9,      /* PHASE LOFI SAMPLE VOICE TRIO WHEEL GRAIN PHYS */
    11,                          /* NOISE */
    13,                          /* SLICE (FM-1 SK: SYNTH when SLICE is not built) */
    10,                          /* DRUM */
#if FM1SK_GV
    14,                          /* SYNTH 2 (picked in PRESETS, as ADPCM: LY_ENG_KEYS) */
#endif
#if FELUCCA_ADPCM
    14,                          /* ADPCM (1.8): last, so the EDIT layer's white keys keep the 13 above (ui_layer.c LY_ENG_KEYS) */
#endif
#if FM1SK_P600
    15,                          /* P600 */
#endif
#if FM1SK_JUNO
    16,                          /* JUNO */
#endif
#if FM1SK_JP
    17,                          /* SUPERSAW */
#endif
#if FM1SK_FMINI
    18,                          /* FMINI */
#endif
#if FM1SK_MONO
    19,                          /* MONO */
#endif
#if FM1SK_OBV
    20,                          /* OBERVAVE */
#endif
#if FM1SK_CARAVEL
    21, 22,                      /* DRONE, ENSEMB */
#endif
#if STYLE_ENGINES_N
    STYLE_ENGINES_ORDER
#endif
};

/* the engines one can pick (engine 1 only with FELUCCA_FM4), in ENGINE_ORDER: eng_ok(e), the n-th of them
 * eng_vis(n), e's place among them eng_rank(e), the next / previous one eng_step(e, dir) (wraps) */
static int eng_ok(uint32_t e) { return e < NENGINES && (FELUCCA_FM4 || e != ENGI_DIGITAL) && !((OW_OFF_MASK >> e) & 1u); }
static uint32_t eng_vis(uint32_t n) { return ENGINE_ORDER[n % NENG_SHOWN]; }
static uint32_t eng_rank(uint32_t e)
{
    uint32_t n;
    if (!eng_ok(e))
        e = ENGI_FM6;                            /* (DIGITAL without FELUCCA_FM4: its sounds play as FM6) */
    for (n = 0; n < NENG_SHOWN && ENGINE_ORDER[n] != e; n++)
        ;
    return n < NENG_SHOWN ? n : 0u;
}
static uint32_t eng_step(uint32_t e, int32_t dir)
{
    return eng_vis((eng_rank(e % NENGINES) + (dir > 0 ? 1u : NENG_SHOWN - 1u)) % NENG_SHOWN);
}

/* factory sequence patterns: SAVE > PHRASES loads one into the selected track (ui.c pat_load); a preset
 * only suggests one with PAT(n), loading a sound never touches the steps. Absolute notes, loaded as they
 * are (DRUM plays them as GM drums, SLICE as slices; SCL TRANS and OCT transpose): 0 = rest;
 * flags 1 = accent, 2 = slide, 4 = tie (holds the previous note). Names: at most 8 characters */
#define T_ 4
static const struct {
    const char *name;
    uint8_t note[16], flags[16];
} PATTERNS[] = {
    {"ACID", {45, 45, 57, 45, 0, 48, 45, 55, 45, 0, 57, 52, 45, 48, 0, 50},          /* 1 */
     {1, 0, 2, 0, 0, 0, 1, 2, 0, 0, 1, 0, 0, 2, 0, 1}},
    {"OFFBEAT", {0, 36, 0, 36, 0, 36, 0, 48, 0, 36, 0, 36, 0, 39, 0, 43},          /* 2 bass */
     {0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0}},
    {"MELODY", {60, 0, 67, 0, 72, 67, 0, 64, 62, 0, 69, 0, 74, 69, 0, 67},         /* 3 pluck */
     {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}},
    {"LEAD", {72, 0, 0, 74, 0, 0, 76, 0, 79, 0, 76, 0, 74, 0, 0, 0},               /* 4 */
     {1, T_, 0, 2, T_, 0, 0, 0, 1, 0, 2, 0, 0, T_, T_, 0}},
    {"PAD", {60, 0, 0, 0, 0, 0, 0, 0, 57, 0, 0, 0, 55, 0, 0, 0},                   /* 5 long notes */
     {0, T_, T_, T_, T_, T_, T_, 0, 0, T_, T_, 0, 0, T_, T_, 0}},
    {"KEYS", {0, 0, 60, 0, 0, 63, 0, 0, 0, 0, 60, 0, 0, 65, 0, 63},                /* 6 offbeat stabs */
     {0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0}},
    {"BELL", {72, 0, 0, 79, 0, 0, 84, 0, 0, 0, 76, 0, 0, 0, 0, 0},                 /* 7 sparse */
     {1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {"SUB", {36, 0, 0, 0, 0, 0, 0, 36, 0, 0, 34, 0, 0, 0, 0, 0},                   /* 8 low, held */
     {1, T_, T_, T_, 0, 0, 0, 0, 0, 0, 0, T_, T_, T_, 0, 0}},
    /* SLICE (eng_slice.c): note = C4 + slice */
    {"CHOP", {60, 61, 62, 67, 64, 65, 60, 69, 68, 70, 62, 67, 72, 72, 74, 64},     /* 9 16 slices re-ordered */
     {1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0}},
    {"STUTTER", {60, 60, 61, 61, 62, 0, 63, 63, 64, 65, 65, 0, 66, 66, 66, 67},    /* 10 8 slices, repeats */
     {1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0}},
    {"SLICES", {60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75},   /* 11 in order */
     {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}},
    /* DRUM (General MIDI: 36 kick, 38 snare, 42 closed / 46 open hi-hat) */
    {"BEAT", {36, 42, 42, 42, 38, 42, 36, 42, 36, 42, 42, 36, 38, 42, 46, 42},     /* 12 */
     {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}},
    /* 16ths up a C minor arpeggio, twice: the line the ARP presets (RAVE, ARP 8BIT, ARP LEAD) suggest
     * now that the arpeggiator is the track's and a preset no longer switches it on */
    {"ARP", {48, 51, 55, 60, 63, 67, 72, 75, 48, 51, 55, 60, 63, 67, 72, 75},       /* 13 */
     {1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0}},
};
#undef T_
#define NPATTERNS (sizeof PATTERNS / sizeof PATTERNS[0])

/* FM-1 SK: the prototype's 10 rhythms as factory drum grids, in SAVE > PHRASES after PATTERNS (14..23): one bar of 16
 * steps, each step's lane hits (eng_drum.c lanes: 1 KICK, 2 SNARE, 4 CLAP, 8 HAT CL, 16 HAT OP, 32 TOM, 64 RIM,
 * 128 BELL), as the kit each is written for places its drums (SK-ONE: HI TOM on CLAP, CLAVE on RIM; the other kits:
 * their 8th drum on CLAP, HI TOM on RIM; the cymbal on BELL), so the black keys and the grid agree. Loaded as the
 * grid of a DRUM track (ui.c load_grid16); the kit, tempo and the prototype's fills come with our sequencer (Phase 6).
 * From the browser prototype (SK_KEEP, OUR_RHYTHMS), Nov 26 */
static const struct {
    const char *name;
    uint8_t hit[16];
} GRIDS[] = {
#if FM1SK_UI
    STYLE_PATTERNS   /* (the style's: styles/<STYLE>/style.h) */
#else
    {"SK POP", {1, 0, 16, 0, 32, 0, 8, 0, 1, 0, 8, 0, 2, 0, 1, 0}},          /* 14 SK-ONE, 120 BPM */
    {"SK ROCK", {1, 0, 8, 0, 2, 0, 1, 0, 1, 0, 2, 0, 2, 0, 16, 0}},          /* 15 SK-ONE, 120 BPM */
    {"SK BOSSA", {1, 0, 8, 0, 16, 0, 1, 0, 1, 0, 8, 0, 2, 0, 32, 0}},        /* 16 SK-ONE, 120 BPM */
    {"SK DISCO", {1, 0, 16, 0, 2, 0, 16, 64, 1, 4, 16, 0, 2, 0, 16, 0}},     /* 17 SK-ONE, 120 BPM */
    {"EBM", {1, 0, 8, 0, 3, 0, 8, 4, 1, 0, 8, 0, 3, 0, 8, 4}},               /* 18 BODY, 124 BPM */
    {"DARKWAVE", {9, 0, 8, 0, 10, 0, 9, 0, 9, 0, 8, 0, 10, 0, 24, 0}},       /* 19 NEON 84, 134 BPM */
    {"SYNTHPOP", {9, 0, 24, 0, 11, 0, 24, 0, 9, 0, 24, 0, 11, 0, 24, 0}},    /* 20 ELECTRO 09, 120 BPM */
    {"INDUSTRL", {129, 0, 0, 1, 2, 0, 5, 0, 0, 0, 33, 0, 2, 1, 4, 2}},       /* 21 INDUSTRIAL, 100 BPM */
    {"GATED80S", {9, 0, 8, 0, 10, 0, 8, 0, 9, 0, 9, 0, 10, 0, 8, 0}},        /* 22 NEON 84, 105 BPM */
    {"ECLASH", {9, 0, 24, 0, 13, 0, 24, 2, 9, 0, 24, 0, 13, 0, 24, 2}},      /* 23 ELECTROCLASH: ANALOG 80, 128 BPM */
#endif
};
#define NGRIDS (sizeof GRIDS / sizeof GRIDS[0])
#define NFACTORY (NPATTERNS + NGRIDS)                    /* the factory phrases: PATTERNS, then GRIDS */

/* the parts at power-on (engine, preset, PATTERNS[n - 1] in the sequencer, 0 = empty: all are): bass, pad, lead, drums */
#if OW_LEAN
static const uint8_t TRK_DEF[NPART][3] = {STYLE_FRESH_START};   /* Hyperlands (Dec 18:
                                                                       * a fresh start shows the range): the EBM set,
                                                                       * EBM SEQ (PROPHET), HOLLOW PAD, SYNC SWEEP (OBERVAVE), COLD
                                                                       * MACHINE (places: p600_lib.h, obv_lib.h; tests/ow_test.c
                                                                       * checks the names) */
#else
static const uint8_t TRK_DEF[NPART][3] = {{0, 4, 0}, {ENGI_FM6, 4, 0}, {3, 0, 0}, {ENGI_DRUM, 0, 0}}; /* ANALOG ACID,
                                                                       * FM6 PAD (was DIGITAL PAD), LOFI PULSE LD, DRUM KIT */
#endif
static uint32_t trk_def_engine(uint32_t i) { return TRK_DEF[i % NPART][0]; }
