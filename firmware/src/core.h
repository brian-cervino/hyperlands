/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* FELUCCA core types: tracks, voices, engines, parameters.
 * Four tracks, each a synth part: its own engine, preset, parameters, voices and 64-step
 * pattern. The parts share one budget of NVOICE sounding voices (voice.c). Drums are the DRUM
 * engine (General MIDI map) on any part; the SAMPLE engine's PERC set is retired (drum_from_perc).
 * Sections: sizes, parameters, voices and engines, tracks and the song, system. */
#include <stdint.h>

/* ------------------------------------------------------------ sizes --- */
#define NVOICE 8                 /* voices per part, and the budget shared by all parts */
#define NPART 4                  /* synth parts: tracks 1..4 */
#define NTRK NPART               /* tracks (the formats and the protocol count these): every track is a part */
#define NSTEP 64                 /* Felucca's pattern: its formats (projects, the song chain, automation, the editor) */
#ifndef FM1SK_SONG
#define FM1SK_SONG 0             /* FM-1 SK: songs of 1..32 bars (ow_song.c), a track TSTEP steps; the song chain off (its
                                  * RAM pays for them). The firmware and ow_test build with 1, Felucca's tests with 0 */
#endif
#if FM1SK_SONG
static uint8_t ow_bk_hold;               /* (Dec 16) a song restore staged in the screen's canvas: no drawing (editor_backup.c,
                                          * ui_draw.c) */
static uint32_t ow_bk_ms;                /* (its last request: 15 s without one, the screen draws again) */
#endif
#define TSTEP (FM1SK_SONG ? 1024 : NSTEP)   /* (Hyperlands, Dec 16, song mode: 64 bars a track; 32 before) */
/* FM-1 SK: hold EDIT's AMP and FILTER ENV (ow_ui.c) on SYNTH / SYNTH 2, offsets from the sound's own (0): times x1/16 ..
 * x16 (v / 16 octaves), levels +-1 (v / 64), SLOPE 0 own / 1 12 dB / 2 24 dB. They live in the retired DIGITAL's
 * operator values (FELUCCA_FM4=0: no engine reads them; params.c param_desc_of: -64..63 on SYNTH) and ENV FLT */
#define DP_ADEC P_FM1_DEC                /* (slots whose default is 0; param_desc_of: -64..63 on SYNTH / SYNTH 2) */
#define DP_ASUS P_FM1_REL
#define DP_SLOPE P_FM3_ATK
#define DP_FAMT P_ED_FLT
#define DP_FATK P_FM2_ATK
#define DP_FDEC P_FM2_DEC
#define DP_FSUS P_FM2_REL   /* a track's steps (FM-1 SK: 32 bars of 16) */
#define HALF_FRAMES 128          /* I2S half buffer: 2.9 ms at 44.1 kHz (a key waits 0..1 half, then plays 1 half later) */
#ifndef FM1SK_MIX
#define FM1SK_MIX 1              /* FM-1 SK (Nov 30: both, half each): the mix 3 dB down before the
                                  * limiter, and the limiter about 2:1 above its threshold instead of a hard clamp (fx.c):
                                  * a busy beat at MASTER full was limited 6-10 dB, squashed (tests/zz_loop.c) */
#endif
#ifndef FM1SK_KILLFADE
#define FM1SK_KILLFADE 6         /* FM-1 SK (Dec 1): a voice given up (another part's budget, the overload guard, audio.c)
                                  * fades over this many blocks (6: 4.4 ms) instead of one (0.7 ms: it clicked,
                                  * on fast strums and 1/32 runs); 0: Felucca's one block */
#endif
/* the style being built: its names, patterns, palette and starting sounds;
 * tools/build.py STYLE=<name> passes STYLE_H; the host tests and the emulator take Hyperlands' */
#ifndef STYLE_H
#define STYLE_H "../../styles/hyperlands/style.h"
#endif
#include "words.h"                /* the controls' names on screen */
#include STYLE_H
#if BOARD_SMK37
#include "smk_guide.h"            /* .. and the guide by them */
#endif
#ifdef STYLE_HALF_FRAMES          /* (Dec 23) the sound in longer pieces: 256 (5.8 ms) evens out the moments when many notes
                                  * start together, and leaves twice the time for whatever holds it up; a key sounds 3 to 6 ms later */
#undef HALF_FRAMES
# define HALF_FRAMES STYLE_HALF_FRAMES
#define FELUCCA_UAC_DEEP 1       /* (the USB recording's ring holds a whole piece more, in the pool: bsp/chip/usb.c) */
#define FELUCCA_UAC_RING_ATTR __attribute__((section(".pool")))
#endif
#ifndef STYLE_GUARD_PCT          /* the overload guard (audio.c): two pieces in a row above this give up a voice */
#define STYLE_GUARD_PCT 85u
#endif
/* whose music it is. The FM-1 keeps songs and sounds in one place whatever firmware is on it, and both hold
 * the numbers of a firmware's own sounds and kits: each style writes its mark (STYLE_MARK, three capitals or digits) into
 * everything it stores, reads only its own, and asks before it takes another's room (owner.c, STYLE_GUARD).
 * OWN_MAGIC: '1' a song's record, '2' a sector of songs, '0' a deleted song, '3' a bank of sounds, '4' their patches */
#define OWN_MAGIC(c) ((uint32_t)(STYLE_MARK) | (uint32_t)(c) << 24)
#define OWN_HL 0x53574Fu                         /* "OWS": Hyperlands', from before marks; its sounds say UPB1 and UPF6 */
#define OWN_IS_HL ((STYLE_MARK) == OWN_HL)
#ifndef STYLE_GUARD
#if defined(FM1SK_SONG) && FM1SK_SONG
#define STYLE_GUARD 1
#else
#define STYLE_GUARD 0                            /* (host tests of Felucca's own project slots: no songs of ours) */
#endif
#endif
#ifndef FM1SK_UI
#define FM1SK_UI 0               /* FM-1 SK: our pages (ow_ui.c; Phase 6: the SEQ page first). The firmware builds with 1
                                  * (tools/build.py); the host tests of Felucca's UI keep 0, tests/ow_test.c has 1 */
#endif
/* Hyperlands (Dec 10): TAILS (GLO > INFO, KNOB 2; not saved): 0 FULL, a released voice runs until its envelope is as
 * far down as each engine always had it (voice.c's ADSR -72 dB, JUNO's -84 dB); 1 TRIM, until -60 dB (SUPERSAW and
 * FM6 already end there) */
static volatile uint8_t ow_trim;
#ifndef FM1SK_KNOBS
#define FM1SK_KNOBS 1            /* FM-1 SK: ALGORITHM = the selected track's circuit bend, SELECT = the track (0: Felucca's
                                  * ALGORITHM = track, SELECT = tempo; Felucca's UI tests build with 0) */
#endif
/* FM-1 SK (Nov 30): the hottest sound loops run from RAM (out of the flash cache's way: the XIP fetches stall them),
 * on the device (FM1SK_RT, tools/build.py); they call nothing (the build checks .ram_text: no calls) */
#if FM1SK_RT
#define SK_HOT __attribute__((section(".ram_text"), noinline, flatten))   /* (flatten: every helper inlined into it) */
#else
#define SK_HOT __attribute__((noinline))
#endif
/* (Dec 10: two cores fetching their code from the flash at once slowed each other ~60 %, GLO > INFO's
 * CODE probe) the per-part render path in RAM too (.ram_audio, after .ram_text: copied with it; calls allowed there,
 * the audio never runs while the flash is off). A call into it from the flash, or out of it to the flash, through a
 * pointer (SK_FAR) */
#if FM1SK_RT
#define OW_RA __attribute__((section(".ram_audio"), noinline))
#define OW_RF __attribute__((section(".ram_audio"), noinline, flatten))   /* (Dec 16, the rest of the sound's code: every
                                                            * helper inlined into it, as SK_HOT; calls to the flash through
                                                            * SK_FAR) */
#else
#define OW_RA
#define OW_RF
#endif
/* a call from the flash into RAM code: through a pointer (a direct call does not reach that far: the linker's
 * 23-bit jump); the pointer volatile, so the compiler does not turn it back into one */
#define SK_FAR(fn) (*(__typeof__(&fn) volatile *)&(__typeof__(&fn)){fn})
#ifndef FM1SK_REVERB
#define FM1SK_REVERB 1           /* FM-1 SK: the prototype's reverb (ow_reverb.c) in place of ROOM / SPRING / HALL (0: Felucca's) */
#endif
#ifndef FELUCCA_SLICE
#define FELUCCA_SLICE 0          /* the SLICE engine (eng_slice.c), engine 13; FELUCCA_SLICE=0 builds without it (FM-1 SK:
                                  * dropped, Feature Audit: -33 KB) */
#endif
#ifndef FELUCCA_FM4
#define FELUCCA_FM4 0            /* the DIGITAL engine (eng_digital.c, four-operator FM): kept in the tree, not built
                                  * by default; replaced by FM6, its sounds convert (fm4_convert.c) */
#endif
#ifndef FELUCCA_CPU2
#define FELUCCA_CPU2 1           /* the second core (src/felucca.c): 1 = built in, MENU > 2ND CORE ON lets it render
                                  * some parts; 0 = none of it */
#endif
#define C1_NP (FELUCCA_CPU2 ? NPART : 1)   /* the copies of the state a part's render writes that parts shared before the
                                            * second core (mod.c, voice.c SPREAD, eng_formant.c): one each with two cores,
                                            * one for all with one, as up to 1.6 */
#define C1_PI(t) ((uint32_t)((t) - trk) % C1_NP)   /* a part's copy */
#ifndef FELUCCA_ADPCM
#define FELUCCA_ADPCM 0          /* the ADPCM engine (eng_adpcm.c), engine 14: not built by default (FELUCCA_ADPCM=1 builds
                                  * it): on the FM-1 it costs about three ANALOG voices a voice (eng_adpcm.c, the figures) */
#endif
#if FELUCCA_ADPCM && !FELUCCA_SLICE
#error "FELUCCA_ADPCM needs FELUCCA_SLICE (ADPCM is engine 14, after SLICE)"
#endif
#define FM1SK_GV (!FELUCCA_SLICE)   /* FM-1 SK: SYNTH 2 (engine 14), the general voice's sounds (gv_voice.c): an engine of its
                                  * own, as a project stores a sound number in a byte (0..127) */
#define ENGI_GV 14u
#define P_EQL P_ATSNS            /* Hyperlands (Dec 9): a track's EQ, LOW MID HIGH, -12..+12 dB (fx.c track_eq), in three
                                  * places Hyperlands never uses, each 0 in every older song (Felucca's defaults): AFTERTOUCH's
                                  * SENSE and DEST (Hyperlands has no AFTERTOUCH: keytouch.c, mod.c), ANALOG's filter TYPE
                                  * (ANALOG left out); the formats stay. (Dec 10: LOW was in the SLICER's pattern until the
                                  * user found +1 dB on every track: Felucca's default there is 1) */
#define P_EQM P_FTYPE
#define P_EQH P_ATDST
#if BOARD_SMK37
#define P_TONE P_ATAMT           /* a track's TONE, dark .. bright, -64..+63 (KNOB BANK: fx.c smk_tone_run); the FM-1 keeps it and
                                  * plays without it */
#endif
#define P_SGAIN P_ED_FX          /* FM-1 SK (Dec 6): the sound's own level, dB (-24..+9): the library's balance, set by a sound's
                                  * load (fx.c trk_lvl); the track's LEVEL stays the mix's. In P_ED_FX (unused by Felucca, SYNTH
                                  * 2's SUB once: SYNTH 2 is gone), so the formats stay as they are */
#if defined(FM1SK_UI) && FM1SK_UI
#define FM1SK_SY 0               /* FM-1 SK (Dec 6): SYNTH and SYNTH 2 left out (silent places
                                  * 13, 14: their numbers stay; sy_voice.c's maths and tables stay, the reverb uses them) */
#else
#define FM1SK_SY 1
#endif
#if defined(FM1SK_UI) && FM1SK_UI
#define FM1SK_P600 1             /* FM-1 SK (Dec 3): the Prophet-600 of Guru-600 (eng_p600.c), engine 15: the synth swap's trial */
#else
#define FM1SK_P600 0
#endif
#define ENGI_P600 15u
#define FM1SK_JUNO FM1SK_P600       /* FM-1 SK (Dec 3): the Juno-106 of FM-106 (eng_juno.c), engine 16 */
#define ENGI_JUNO 16u
#define FM1SK_JP FM1SK_P600         /* FM-1 SK (Dec 3): SUPERSAW, the JP-8000 of M-vance (eng_jp.c), engine 17 */
#define ENGI_JP 17u
#define FM1SK_FMINI FM1SK_P600      /* FM-1 SK (Dec 6): FMINI, FMini-1's Moog-style monosynth (eng_fmini.c), engine 18 */
#define ENGI_FMINI 18u
#define FM1SK_MONO FM1SK_P600       /* FM-1 SK (Dec 7): MONO, MONODRONE's drone engines (eng_mono.c, MPL-2.0 inside), engine 19 */
#define ENGI_MONO 19u
#define FM1SK_OBV FM1SK_P600        /* FM-1 SK (Dec 7): OBERVAVE, OberVave's Oberheim-style voice (eng_obv.c), engine 20 */
#define ENGI_OBV 20u
#define FM1SK_CARAVEL 0             /* FM-1 SK (Dec 6): Caravel's DRONE and ENSEMB (eng_caravel.c); out
                                     * (Dec 7) */
#define ENGI_DRONE 21u               /* (after OBERVAVE when built) */
#define ENGI_ENSEMBLE 22u
/* a style's own engines, after the core's: STYLE_ENGINES_N of them, in the file STYLE_ENGINES_SRC, their
 * table rows STYLE_ENGINES (&ENG_X,), their numbers STYLE_ENGINES_ORDER (21, ..), costs STYLE_ENGINES_VCOST (host
 * instructions a sample and voice) and STYLE_ENGINES_COSTS (case 21u: return ..;, tenths of a percent a voice), and
 * STYLE_ENGINES_PRESET(e, p, pi), the rest of a sound as it loads. Append only, once songs exist. None: as before */
#ifndef STYLE_ENGINES_N
#define STYLE_ENGINES_N 0
#endif
/* STYLE_LFO_TO: rows for ow_ui.c OW_MX, the knobs of the style's own and kept engines the LFO and NOTES can
 * move ({21u, MD_E1 + knob 0..7, "NAME", or 0: the knob's own},), eight an engine at most; only what tests/style_test.c hears change */
#ifndef STYLE_LFO_TO
#define STYLE_LFO_TO
#endif
#ifndef STYLE_LR_AT          /* where the pictures' copy of the mix sits (fx.c ow_lr, 1 KB): the pool; empty: main memory, for a style whose pool is full
                              * (tools/build.py wants 8 KB of the one and 4 KB of the other spare; the same SRAM) */
#define STYLE_LR_AT __attribute__((section(".pool")))
#endif
#ifndef STYLE_NO_FILTER      /* bits of the engines the track's FILTER does nothing on: the LFO and NOTES do not offer it there */
#define STYLE_NO_FILTER 0u
#endif
/* STYLE_FRESH_NOTES 1: a note of FM6 or PROPHET struck while its voice still rings starts its oscillators
 * (FM6: its envelopes too) as one from silence, so a sound is the same however it is played; 0: they go on, each note a little another.
 * STYLE_EFFECT_AMOUNT: the character effect's AMOUNT in a new song and with a new sound */
#ifndef STYLE_FRESH_NOTES
#define STYLE_FRESH_NOTES 0
#endif
#ifndef STYLE_OLD_PERFORM    /* 0: PERFORM keeps only what our keys reach (LP, HP, SWEEP, the mutes): Felucca's repeats, tape stop, freeze, octaves,
                              * flanger, phaser, crush and throws stay out, about 5 KB of the fast memory (perform.c PF_LIVE) */
#define STYLE_OLD_PERFORM 1
#endif
#ifndef STYLE_OLD_KITS       /* 0: the style offers none of Felucca's own drum kits: their code stays in the flash, for the fast memory */
#define STYLE_OLD_KITS 1
#endif
#ifndef STYLE_ROW_PLAIN
#define STYLE_ROW_PLAIN 0                   /* 1: ARRANGE's rows show their tracks as white numbers, a box only round a muted one */
#endif
#ifndef STYLE_EFFECT_AMOUNT
#define STYLE_EFFECT_AMOUNT 64
#endif
/* which of the core's engines a style plays. STYLE_KEEP_ENGINES: bits of Felucca's small engines the lean
 * build leaves out that this style brings back (2 PHASE, 3 LOFI, 5 VOICE, 7 WHEEL); its file STYLE_KEPT_SRC defines each
 * one's ENG_X (it may include Felucca's code). STYLE_DROP_ENGINES: bits of the core's engines it does without (17 SUPERSAW,
 * 19 MONO): silent places, their numbers stay. None: as before */
#ifndef STYLE_KEEP_ENGINES
#define STYLE_KEEP_ENGINES 0u
#endif
#ifndef STYLE_DROP_ENGINES
#define STYLE_DROP_ENGINES 0u
#endif
#define FM1SK_JP_ON (FM1SK_JP && !((STYLE_DROP_ENGINES >> 17) & 1u))
#define FM1SK_MONO_ON (FM1SK_MONO && !((STYLE_DROP_ENGINES >> 19) & 1u))
#define NENGINES (14 + FELUCCA_ADPCM + FM1SK_GV + FM1SK_P600 + FM1SK_JUNO + FM1SK_JP + FM1SK_FMINI + FM1SK_MONO + FM1SK_OBV + 2 * FM1SK_CARAVEL + STYLE_ENGINES_N)   /* 13: SLICE, or (FM-1 SK, FELUCCA_SLICE=0) SYNTH (sy_voice.c); then ADPCM (14): the other engines keep their
                                                         * numbers */
#define ENGI_ADPCM 14u
#define ENGI_DIGITAL 1u          /* reserved without FELUCCA_FM4: never selectable (eng_ok), its sounds load as FM6 */
#define NENG_SHOWN (NENGINES - !FELUCCA_FM4)   /* the engines one can pick: PRESETS, the EDIT layer, the editor,
                                                * in the display order of engines.c ENGINE_ORDER */
#if defined(FM1SK_UI) && FM1SK_UI
#define OW_UP 1                  /* Hyperlands (Dec 22): 128 user presets, kept in the flash; RAM holds a list of them
                                  * (upreset.c). Felucca's tests build with 0: its 32, mirrored in RAM */
#define UP_SLOTS 128u
#else
#define OW_UP 0
#define UP_SLOTS 32u             /* user presets (upreset.c) */
#endif

/* ------------------------------------------------------- parameters --- */
/* the engine interface (Felucca-Engines, MIT: engines/, a git submodule): param_desc_t and F_*, voice_t,
 * vmod_t, preset_t with FX() / PAT(), engine_t, NELEM */
#include "../engines/src/felucca_engine.h"

enum {                          /* per-track parameters */
    P_LEVEL,
    P_ATK, P_DEC, P_SUS, P_REL,
    P_ED_FLT, P_ED_PIT, P_ED_SHP, P_ED_FX,     /* P_ED_FX: unused, kept for the formats / protocol */
    P_LRATE, P_LWAVE, P_LPHASE, P_LFADE,
    P_LD_PIT, P_LD_FLT, P_LD_SHP, P_LD_AMP,
    P_AMODE, P_ARATE, P_AOCT, P_AGATE,
    P_ASWING, P_APROB, P_AHOLD, P_AORDER,
    P_ROOT, P_SCALE, P_QUANT, P_TRANS,
    P_SLEN, P_SDIV, P_SSWING, P_SGATE,
    P_DIST, P_CHOR, P_DLY, P_REV,
    P_VOICE, P_GLIDE, P_PAN, P_MUTE,
    P_GLMODE, P_PRIO, P_ALLOC, P_DETUNE,
    P_SLCR, P_SLPAT, P_SLRATE, P_SLDEPTH,      /* SLICER insert (slicer.c) */
    P_M1SRC, P_M1DST, P_M1AMT,                 /* modulation matrix (mod.c): 4 slots of SRC, DST, AMT; */
    P_M2SRC, P_M2DST, P_M2AMT,                 /* new common parameters go just before P_E0 (user presets */
    P_M3SRC, P_M3DST, P_M3AMT,                 /* and projects map by count) */
    P_M4SRC, P_M4DST, P_M4AMT,
    P_FM1_ATK, P_FM1_DEC, P_FM1_SUS, P_FM1_REL, P_FM1_LEVEL,
    P_FM2_ATK, P_FM2_DEC, P_FM2_SUS, P_FM2_REL, P_FM2_LEVEL,
    P_FM3_ATK, P_FM3_DEC, P_FM3_SUS, P_FM3_REL, P_FM3_LEVEL,
    P_FM4_ATK, P_FM4_DEC, P_FM4_SUS, P_FM4_REL, P_FM4_LEVEL,
    P_CHRD, P_VOIC,                            /* chord keys (chord.c): one key plays a chord; its voicing */
    P_LN0, P_LN1, P_LN2, P_LN3, P_LN4, P_LN5, P_LN6, P_LN7,   /* DRUM lane levels (eng_drum.c, #97): KICK .. BELL */
    P_LSYNC, P_LTRIG, P_LPOL,                  /* 1.2 (#154): LFO SYNC (OFF, a note value), TRIG (NOTE, FREE), POL (BI, UNI) */
    P_SQNT,                                    /* 1.2 (#162): QUANTIZE, the steps' recorded / nudged timing (ON: none) */
    P_SPRD,                                    /* (#148): SPREAD, the voices of a POLY / UNISON track around PAN (fx.c) */
    P_ITYPE, P_IA, P_IB, P_IC, P_IMIX,         /* 1.5 (#78, #177): the INSERT, its TYPE, three values and MIX (fx.c) */
    P_FTYPE,                                   /* 1.5 (#104): ANALOG's filter TYPE, LP (as before) / BP / HP (eng_analog.c) */
    P_ESYNC,                                   /* 1.5 (#175): ENV SYNC: ATK DEC REL as note values of the tempo (voice.c) */
    P_ATSNS, P_ATDST, P_ATAMT,                 /* 1.8: AFTERTOUCH: the keys' pressure (keytouch.c) and its routing (mod.c) */
    P_E0, P_E1, P_E2, P_E3, P_E4, P_E5, P_E6, P_E7,
    P_COUNT
};

enum {                          /* global parameters */
    G_BPM, G_SWING, G_CLOCK, G_TUNE,
    G_DTIME, G_DFDBK, G_DCOLOR, G_DMIX,
    G_RSIZE, G_RDAMP, G_CRATE, G_CDEPTH,
    G_MIDI, G_SYNC, G_ROUTE, G_INFO,   /* G_ROUTE: MIDI IN, 0 CH1-4 (channels 1..4 -> parts 1..4, 5..16 ignored), 1 SEL;
                                        * 1.2: 2..4 CH5-8 CH9-12 CH13-16 (seq.c midi_base); 1.5.5: 5 TRACK (song.mch) */
    G_SLOT, G_NAME, G_LOAD, G_SAVE,
    G_ENGSEL, G_ENGGO,          /* no page: the editor switches the engine with a SET of G_ENGSEL; G_ENGGO is
                                 * unused (ids are fixed by the formats and the protocol) */
    G_CLRSEQ, G_INITSND,
    G_RTYPE,                    /* REVERB TYPE: 0 ROOM, 1 SPRING, 2 HALL (1.2, the power-on default) (fx.c). Was
                                 * G_DRCH, the GM drum part's MIDI channel (inert since 1.0, never read); projects
                                 * of formats before FUN7 load it as ROOM (project.c proj_rtype_room) */
    G_DRLVL, G_DRREV,           /* inert (label "-", on no page): the GM drum part they set is gone; kept
                                 * because the ids and G_COUNT are fixed by the formats and the protocol (only
                                 * the import of an old project reads them: proj_drums_to_part) */
    G_COUNT
};

/* stored parameters of an older layout -> today's P_* order. A store keeps np = the P_COUNT it was
 * written with; common parameters are only ever added just before P_E0, so the first np - 8 are
 * P_LEVEL.. in order and the last 8 are P_E0..P_E7; the parameters a store does not have take def[]
 * (user presets, projects of formats 1 and 2) */
static void params_by_count(int16_t *out, const int16_t *in, uint32_t np, const int16_t *def)
{
    uint32_t i, nc = np - 8u;
    for (i = 0; i < P_E0; i++)
        out[i] = i < nc ? in[i] : def[i];
    for (i = 0; i < 8u; i++)
        out[P_E0 + i] = in[nc + i];
}

/* engine indices the stores name (engines.c ENGINES[]: append-only) */
#define ENGI_PHYS 9u
#define ENGI_DRUM 10u
/* PHYS MODEL DRUM (MODEL 4, before 1.0) -> the DRUM engine, its E values in place: {MODEL, TUNE, TONE, DECY,
 * SNAP, ACC, KICK 0..127, PERC 0..127} -> {KIT, TUNE, TONE, DECY, SNAP, ACC, KICK 0..1, DRV 0}. 1 = it was one
 * (its engine is ENGI_DRUM now); projects (project.c) and user presets (upreset.c) */
static int drum_from_phys(uint32_t engine, int16_t *e)
{
    if (engine != ENGI_PHYS || e[0] != 4)
        return 0;
    e[0] = (int16_t)((e[7] < 0 ? 0 : e[7] > 127 ? 127 : e[7]) >> 5);   /* PERC -> KIT: STD HAND CYM H+CYM */
    e[6] = (int16_t)(e[6] >= 64);                                       /* KICK: PUNCH, ROUND */
    e[7] = 0;
    return 1;
}

/* SAMPLE SET 4 was PERC, the GM-mapped drum kit (tools/gen_samples.py); retired after 1.0.2: its index stays
 * (SET / GRAIN SRC 4 is an alias of PIANO, USR1..3 keep 5..7). A sound that selected it is the DRUM engine with
 * its default kit (eng_drum.c DRUM_PRESETS[0]: the same GM key map, so its patterns still play as drums): its E
 * values become the kit's, the rest of the sound (mix, sends, matrix, ..) stays. 1 = it was one (its engine is
 * ENGI_DRUM now); projects (project.c proj_perc), user presets (upreset.c up_migrate), factory preset 4 and
 * favourites (ui.c, settings_persist.c). Idempotent */
#define ENGI_SAMPLE 4u
#define SMP_SET_PERC 4u
#define DRUM_KIT_E {0, 64, 70, 64, 64, 100, 0, 0}   /* {KIT STD, TUNE, TONE, DECY, SNAP, ACC, KICK PUNCH, DRV} */
static int drum_from_perc(uint32_t engine, int16_t *e)
{
    static const int16_t KIT[8] = DRUM_KIT_E;
    uint32_t i;
    if (engine != ENGI_SAMPLE || e[0] != (int16_t)SMP_SET_PERC)
        return 0;
    for (i = 0; i < 8u; i++)
        e[i] = KIT[i];
    return 1;
}

/* ------------------------------------------------- voices, engines --- */
enum { V_POLY, V_MONO, V_LEGATO, V_UNISON };   /* P_VOICE */
/* voice_t, vmod_t, preset_t, engine_t: felucca_engine.h (above) */

/* ------------------------------------------------- tracks, the song --- */
enum { ST_NOTE, ST_TIE, ST_REST };
#define SF_ACCENT 1u
#define SF_SLIDE 2u
#define SF_RATCH_SH 3u                   /* RATCH: the hits of a NOTE step - 1 (0..3: x1..x4, seq.c seq_ratchet); */
#define SF_RATCH (3u << SF_RATCH_SH)     /* bits 3..4, so a user preset's pattern (flag 4 = tie) carries it too */
#define NLANE 8                  /* drum lanes of a step (the DRUM engine's: eng_drum.c DRUM_LANE_NOTE) */
typedef struct {                 /* acid-style step: up to 4 notes (POLY), time, accent, slide; drum hits */
    uint8_t note[4];
    uint8_t n;                   /* notes in use, 0 = empty */
    uint8_t time;                /* ST_NOTE / ST_TIE / ST_REST */
    uint8_t flags;               /* SF_ACCENT | SF_SLIDE | SF_RATCH */
    uint8_t vel;
    uint8_t hit;                 /* bit l: lane l hits (its GM note, on any engine): the DRUM grid */
    uint8_t acc;                 /* bit l: that hit is accented (velocity 127) */
    uint8_t probability;         /* 0 = legacy 100%; 1..100 = percent, 101 = silent; 1.5.5: 102..112 a condition;
                                  * 113..255 (Hyperlands) its drums differ: ow_dset.c */
} step_t;
typedef struct {                 /* a step as formats 1..4 (projects to FUN4) stored it: no hits */
    uint8_t note[4];
    uint8_t n, time, flags, vel;
} step8_t;

/* Probability keeps zero-initialized and legacy patterns at 100%. */
/* 1.5.5 (#209): CONDITIONS, in the chance byte's free values (no format change): COND_FIRST + c - 1 is condition c
 * (1..NCOND): a:b (1:2 2:2 1:3 2:3 3:3 1:4 2:4 3:4 4:4) plays on loop a of every b of its track (seq.c seq_cond), FILL
 * while FILL is held (GLO + E4), !FILL while not. A step has a chance or a condition (one byte): a condition plays at
 * 100 %. Firmware before 1.5.5 refuses a project holding one (its proj_unpack wants 0..101): the slot reads empty there.
 * The knobs and the lists show the two as one value (step_chance_v): 0..100 %, then 101..100 + NCOND the conditions */
#define COND_FIRST 102u
#define NCOND 11u
#define COND_FILL 10u                    /* FILL, NOT FILL: the last two */
#define COND_NFILL 11u
#define CHANCE_V_MAX (100u + NCOND)
static uint32_t step_cond(const step_t *s)   /* its condition 1..NCOND, 0 none */
{
    return s->probability >= COND_FIRST && s->probability < COND_FIRST + NCOND ? s->probability - COND_FIRST + 1u : 0u;
}
static uint32_t step_chance(const step_t *s)
{
    return !s->probability ? 100u : s->probability <= 100u ? s->probability : s->probability == 101u ? 0u : 100u;
}
static void step_set_chance(step_t *s, uint32_t chance) { s->probability = (uint8_t)(chance >= 100u ? 0u : chance ? chance : 101u); }
static uint32_t step_chance_v(const step_t *s) { uint32_t c = step_cond(s); return c ? 100u + c : step_chance(s); }
static void step_set_chance_v(step_t *s, uint32_t v)
{
    if (v > 100u)
        s->probability = (uint8_t)(COND_FIRST - 101u + (v < CHANCE_V_MAX ? v : CHANCE_V_MAX));
    else
        step_set_chance(s, v);
}
/* RATCH: a NOTE step plays its notes and hits this many times (1..4), in equal parts of the step; every older
 * pattern holds 0 there, x1 */
static uint32_t step_ratchet(const step_t *s) { return ((s->flags & SF_RATCH) >> SF_RATCH_SH) + 1u; }
static void step_set_ratchet(step_t *s, uint32_t hits)
{
    s->flags = (uint8_t)((s->flags & ~SF_RATCH) | ((hits < 1u ? 0u : hits > 4u ? 3u : hits - 1u) << SF_RATCH_SH));
}
/* NUDGE (1.2, #162, D98): a step's timing, in 1/NUDGE_DIV of the track's DIV, -8..+7 (half a step early .. 7/16 late);
 * live recording keeps it, SEQ > AUTOMATION's NUDGE rows and STEP (steps held + PRESETS) set it, the track's QUANTIZE
 * OFF (P_SQNT, AUTOMATION's QUANTIZE row) plays it (seq.c seq_tick).
 * Four bits of the flags no other field uses: 4 (bit 3 of the nudge, its sign) and 32 64 128 (bits 0..2). 0 = on the
 * step: every older pattern. A user preset's pattern keeps none (upreset.c up_pat_norm) */
#define NUDGE_DIV 16
#define SF_NUDGE (4u | 0xE0u)
static int32_t step_nudge(const step_t *s)
{
    uint32_t u = (uint32_t)(s->flags >> 5) | (uint32_t)(s->flags & 4u) << 1;
    return (int32_t)(u ^ 8u) - 8;
}
static void step_set_nudge(step_t *s, int32_t v)
{
    uint32_t u = (uint32_t)(v < -8 ? -8 : v > 7 ? 7 : v) & 15u;
    s->flags = (uint8_t)((s->flags & ~SF_NUDGE) | (u & 7u) << 5 | (u >> 1 & 4u));
}
#define MOTION_MAX 128u          /* 1.2 (FUN10): 64 before */
/* Four tracks x64 steps fit one byte. Values retain their signed parameter range (-64..127: an int8_t, 1.2).
 * param: the P_* id (< 128: P_COUNT is at most 127, project.c), bit 7 (MOTION_LOCK, 1.1) a parameter lock: the value
 * sounds on that step only and goes back after it (motion.c motion_step); without it an automation event, the
 * value holds until another one changes it. One record per (track, step, id), of either kind */
#define MOTION_LOCK 0x80u
#define MOTION_ID(e) ((uint32_t)(e)->param & 0x7Fu)
typedef struct { uint8_t place, param; int8_t value; } motion_event_t;
typedef struct { uint8_t count, on, rsv[2]; motion_event_t event[MOTION_MAX]; } motion_store_t;
_Static_assert(sizeof(motion_store_t) == 388u, "motion disk layout (FUN10)");
#define CHAIN_ROWS 16u
/* A song section (1.2, FUN10): the PROJECT slot each track plays (0..3, A..D; CHAIN_SILENT "-": that track plays
 * nothing there) and its repeats (1..16). Up to 1.1 a row was {slot, repeat}, all four tracks on that slot
 * (chain_v9_t, FUN6..FUN9): it loads as a section with the four on it (song_chain.c chain_from_v9) */
#define CHAIN_SILENT 4u
typedef struct { uint8_t slot[NTRK], repeat; } chain_row_t;
typedef struct {
    uint8_t count, rsv[3];
    chain_row_t row[CHAIN_ROWS];
} chain_config_t;
typedef struct { uint8_t slot, repeat; } chain_row_v9_t;   /* frozen: the rows of FUN6..FUN9 */
typedef struct {
    uint8_t count, rsv[3];
    chain_row_v9_t row[CHAIN_ROWS];
} chain_v9_t;
_Static_assert(sizeof(chain_config_t) == 84u && sizeof(chain_v9_t) == 36u, "song chain layouts (FUN10 / FUN6..FUN9)");

typedef struct track {
    int16_t p[P_COUNT];
    uint8_t engine, preset;      /* engine: what the audio ISR renders */
    uint8_t eng_req;             /* engine the UI asked for (the ISR switches at a block start) */
    uint8_t user;                /* user preset slot + 1 the sound came from (UI), 0 = none */
    voice_t v[NVOICE];
    /* LFO */
    uint32_t lfo_ph;
    int32_t lfo_val;             /* Q15 */
    int32_t lfo_fade;            /* Q15 ramp after note-on */
    uint32_t lfo_rnd;
    int16_t lfo_prev;            /* the S&H value of the cycle before (mod.c SLEW glides from it to lfo_rnd's) */
    /* keyboard / arp input: held notes in press order */
    uint8_t held[16];
    uint8_t nheld;
    uint8_t arp_phys;            /* keys physically held for the arp */
    uint8_t latched;             /* HOLD: keep notes after release */
    /* arp runtime */
    uint32_t arp_pos;            /* q8 samples into the current arp step */
    uint32_t arp_idx;
    uint8_t arp_note;            /* sounding arp note, 0 = none */
    uint8_t arp_walk;            /* WALK: the place in the note list it stands on */
    uint8_t arp_ch[3];           /* CHORD: the other notes sounding with arp_note, 0 = none */
    uint32_t arp_off;            /* q8 sample time of its note-off */
    /* sequencer */
    step_t step[TSTEP];
    uint32_t seq_pos;            /* q8 samples into the current step */
    uint16_t seq_idx;
    uint8_t seq_notes[4 + NLANE];   /* sounding seq notes (the step's notes, then its hits) */
    uint8_t seq_n;
    uint8_t seq_hold;            /* last step slides: keep the notes until the next step */
    uint8_t slide_glide;         /* next legato note glides (slide) */
    uint8_t rat_left;            /* RATCH: repeats of the playing step still to come (seq.c seq_ratchet) */
    uint32_t seq_off;
    uint8_t seq_active;          /* any step programmed */
    uint16_t rskip_idx;          /* (16 bits, Dec 28: bars past 16) live recording put notes into the step about to play: */
    uint8_t rskip_n, rskip[NLANE];   /* do not trigger them again there (they sound already) */
    /* NUDGE (QUANTIZE OFF, seq.c seq_tick): a step plays at its start + its nudge. Latched as a step starts: */
    uint32_t nd_late;            /* the step playing now plays at this seq_pos + 1 (0: it played) */
    uint32_t nd_early;           /* the next step plays early, at this seq_pos + 1 of this one (0: on its start) */
    uint16_t nd_fired;           /* that step + 1 once it played early (its start then plays nothing), 0 = none */
    /* live recording of held notes (seq.c rec_hold): the steps they are held into become TIEs */
    uint8_t rh_n, rh_note[4];    /* recorded notes still held, 0 = none */
    uint16_t rh_start;           /* the step they were recorded into */
    uint8_t rh_ties;             /* TIE steps written after it */
    uint16_t rh_last;            /* the last of them; rh_bak: what it held (an early release puts it back) */
    step_t rh_bak;
    /* mono */
    uint8_t mono_stack[8];
    uint8_t nmono;
    uint8_t mono_note;           /* note the MONO / LEGATO / UNISON voice(s) play, 0 = none */
    uint8_t rr;                  /* POLY ROTATE: next voice to try */
    /* mix runtime */
    int32_t peak;
    int32_t dist_hp, dist_lp1, dist_lp2;   /* DIST insert state (fx.c) */
    uint8_t tail;                /* blocks to mix after the last voice (the DIST / INSERT tail) */
    uint8_t ins_run;             /* the INSERT still sounds (fx.c track_insert: its wet share above 0) */
    uint8_t cond_loop;           /* 1.5.5 (#209): the loop of its LEN playing (0..COND_LOOPS - 1, seq.c seq_tick) */
#if FELUCCA_CPU2
    /* the second core: a part's render state, its own, so the two cores' parts share nothing (fx.c mix_block); in
     * the pad that keeps sizeof(track_t) a multiple of 16 (14 bytes before) */
    uint8_t lfo_wrap;            /* the LFO's phase wrapped this block: its S&H is drawn after the parts (voice.c) */
    uint32_t esync_k[3];         /* ATK's step, DEC's and REL's coefficient (Q16) this block (voice.c esync_coef) */
    uint8_t spread_on;           /* SPREAD this block (fx.c mix_part, voice.c track_render) */
    uint8_t rsv_sz[7];           /* (sizeof(track_t) a multiple of 16: below; 1.8's AFTERTOUCH grew it by 14; FM-1 SK's
                                  * P_SGAIN lives in P_ED_FX) */
#else
    uint8_t rsv_sz[4];           /* (sizeof(track_t) a multiple of 16: below; 1.8's AFTERTOUCH took 2 of it, P_SGAIN: none) */
#endif
    int16_t armp, aholdp;        /* P_AMODE / P_AHOLD as last seen by the ISR */
    /* engine switch (voice.c engine_block): the old engine's voices fade out, then it switches */
    uint8_t xf_on, xf;           /* fading; blocks of the fade still to render */
    int16_t pe_old[8];           /* P_E0..P_E7 of the sounding engine: the fade renders with these */
    uint8_t xp_n, xp_note[4], xp_vel[4];   /* note-ons during the fade, played on the new engine */
    /* modulation matrix (mod.c): MIDI performance controllers of the track's channel, 0..127 */
    uint8_t mw, at;              /* CC1 mod wheel, channel aftertouch */
    uint8_t ex_off;              /* 127 - CC11 expression (0: full, the MIDI default) */
    uint8_t m_vel, m_key, m_vi;  /* the latest note-on: velocity, note, voice index (per-block destinations) */
    uint8_t sp_alt;              /* SPREAD: the side the next voice starts on (alternating, voice.c voice_start) */
    int16_t m_rnd;               /* .. its RAND */
    int32_t m_env;               /* the amp envelope of voice m_vi, last block (Q15) */
} track_t;
/* the audio ISR indexes trk[] with a multiply by a small immediate and a shift while the size is a multiple of 16; 1.5's
 * new track parameters (the INSERT, the filter TYPE, ENV SYNC) and state would make it no multiple (the constant
 * loaded first: +3 % on the ISR's static cost, target_budget.py): one pad, rsv_sz, keeps it */
_Static_assert(sizeof(track_t) % 16u == 0, "track_t: a multiple of 16 bytes (a cheap trk[] index on the target)");

typedef struct {
    int16_t g[G_COUNT];
    uint8_t playing, seq_mode;
    uint8_t grid;                /* 1: the keys are the DRUM grid (ui.c grid_on): only the lane keys play (seq.c);
                                  * 2: NAME (ui_name.c): no key plays; 3: SONG, A..D are its (seq.c song_key) */
    uint8_t rec;                 /* live recording armed: bit per track */
    uint8_t sel;                 /* selected track 0..NTRK-1: keys, pages, editor */
    int8_t octave;
    uint32_t tick;               /* sub-blocks since play */
    uint32_t cpu_q8;             /* audio ISR load, 1/256 */
    uint32_t master_q12;
    int32_t batt_raw;            /* smoothed ADC ch3 (battery divider), 0 = not read yet */
    uint8_t mch[NTRK];           /* 1.5.5 (#202): MIDI IN TRACK (G_ROUTE ROUTE_TRACK), each track's channel as stored: 0..15
                                  * the channel's distance up from the track's own (track i: channel (i + v) % 16, so 0, the
                                  * zeroed default, is T1..T4 on channels 1..4), MCH_OMNI (any channel no track has), MCH_OFF
                                  * (none); mch_get / mch_set. The project's, in FUN10's spare bytes (project.c PROJ_MIDI_OFF);
                                  * MENU > MIDI > T1..T4 CHANNEL */
} song_t;
#define ROUTE_SEL 1
#define ROUTE_TRACK 5                /* G_ROUTE: TRACK, each track on its own channel (song.mch) */
#define MCH_OMNI 16u
#define MCH_OFF 17u
#define MCH_N 18u                    /* channels 1..16, OMNI, OFF */

#if FM1SK_SONG
static track_t trk[NTRK] __attribute__((section(".pool")));   /* the instrument: four parts (Dec 16: 64 bars of steps
                                                          * each, ~50 KB: in the pool, paid for by the delay line at half
                                                          * rate, fx.c OW_DLY_HALF; zeroed at start as .bss is) */
#else
static track_t trk[NTRK];        /* the instrument: four parts */
#endif
static song_t song;
#define TSEL (&trk[song.sel])    /* the selected track */
/* MIDI IN TRACK: track i's channel 0..15, MCH_OMNI or MCH_OFF (song.mch), and set */
static inline uint32_t mch_get(uint32_t i)
{
    uint32_t v = song.mch[i % NTRK];
    return v < 16u ? (v + i) & 15u : v < MCH_N ? v : (i & 15u);
}
static inline void mch_set(uint32_t i, uint32_t ch) { song.mch[i % NTRK] = (uint8_t)(ch < 16u ? (ch - i) & 15u : ch < MCH_N ? ch : 0u); }

/* SWING of a track's step clock: the track's own plus the global one, at most 100 (#31). The sequencer
 * (seq.c step_samples) and the SLICER (slicer.c sl_enter) both time steps with it. At 100 the even
 * steps are 1.4 x the straight length and the odd ones 0.6 x. */
#define SWING_MAX 100
static inline __attribute__((always_inline)) int32_t track_swing(const track_t *t)
{
    int32_t sw = t->p[P_SSWING] + song.g[G_SWING];
    return sw < 0 ? 0 : sw > SWING_MAX ? SWING_MAX : sw;
}
/* the length of step idx of a straight length `base`, swung: even steps longer, odd ones shorter */
static inline __attribute__((always_inline)) uint32_t swing_step_len(const track_t *t, uint32_t base, uint32_t idx)
{
    int32_t sw = track_swing(t) * (int32_t)base / 250;
    return base + (uint32_t)((idx & 1u) ? -sw : sw);
}

/* ----------------------------------------------------------- system --- */
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")   /* slot store before the index update */
static volatile uint32_t fm1_ms;  /* milliseconds since boot (TIMER4-based, TIMER5 ISR in main.c) */
/* boot-loop guard (main.c): two boots in a row that die in the first 30 s -> UBOOT */
#define BOOTGUARD_MAGIC 0x42475244u
struct { uint32_t magic, failed, pending; } bootguard __attribute__((section(".noinit")));
#if BOARD_SMK37
/* the chip's two supply levels, VDC14 << 4 | SYSVDD (chip/fm1_sys.h), since main.c raised them (GLO > INFO; 0 on a
 * computer) */
static uint8_t supply_now;
/* the last crash since power-on, for the red screen and GLO > INFO (main.c crash_take; count 0: none). Not with a style whose
 * INFO has something else on K3 (STYLE_CUT_LOG) */
#if !defined(STYLE_CUT_LOG)
#define CRASH_LOG 1
struct { uint32_t count, vec, pc, rets, emu, dbg, sp, ms; uint8_t cores, supply; } crash_log;
#endif
#endif
#ifndef CRASH_LOG
#define CRASH_LOG 0
#endif
