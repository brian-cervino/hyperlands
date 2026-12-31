/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands' style: what makes this firmware Hyperlands rather than another style on the
 * same core. firmware/src/core.h includes it (STYLE_H; tools/build.py STYLE). Each table stays defined where it was;
 * only its contents come from here. */
#ifndef STYLE_HYPERLANDS_H
#define STYLE_HYPERLANDS_H

/* the name on the start-up screen and GLO > INFO, and the credit under it */
#define STYLE_NAME "HYPERLANDS"
#define STYLE_TITLE "Hyperlands"                 /* as a computer writes it: the pages and backup files (at most 15 letters) */
#define STYLE_CREDIT "BUILT ON FELUCCA"
#define STYLE_NAME_GAP 3                         /* pixels between its letters at start-up */

/* its mark on the songs and sounds it stores ("OWS": core.h OWN_MAGIC); it asks before it takes the room of another
 * firmware's (owner.c), since 1.0.8 */
#define STYLE_MARK 0x53574Fu

/* the genre-inspired patterns: name and 16 steps (drum lanes as bits: engines.c GRIDS); the first four are the SK beats */
#define STYLE_PATTERNS \
    {"SK POP", {1, 0, 16, 0, 32, 0, 8, 0, 1, 0, 8, 0, 2, 0, 1, 0}},          /* 14 SK-ONE, 120 BPM */ \
    {"SK ROCK", {1, 0, 8, 0, 2, 0, 1, 0, 1, 0, 2, 0, 2, 0, 16, 0}},          /* 15 SK-ONE, 120 BPM */ \
    {"SK BOSSA", {1, 0, 8, 0, 16, 0, 1, 0, 1, 0, 8, 0, 2, 0, 32, 0}},        /* 16 SK-ONE, 120 BPM */ \
    {"SK DISCO", {1, 0, 16, 0, 2, 0, 16, 64, 1, 4, 16, 0, 2, 0, 16, 0}},     /* 17 SK-ONE, 120 BPM */ \
    {"EBM", {1, 0, 8, 0, 3, 0, 8, 4, 1, 0, 8, 0, 3, 0, 8, 4}},               /* 18 BODY, 124 BPM */ \
    {"DARKWAVE", {9, 0, 8, 0, 10, 0, 9, 0, 9, 0, 8, 0, 10, 0, 24, 0}},       /* 19 NEON 84, 134 BPM */ \
    {"SYNTHPOP", {9, 0, 24, 0, 11, 0, 24, 0, 9, 0, 24, 0, 11, 0, 24, 0}},    /* 20 ELECTRO 09, 120 BPM */ \
    {"INDUSTRL", {129, 0, 0, 1, 2, 0, 5, 0, 0, 0, 33, 0, 2, 1, 4, 2}},       /* 21 INDUSTRIAL, 100 BPM */ \
    {"GATED80S", {9, 0, 8, 0, 10, 0, 8, 0, 9, 0, 9, 0, 10, 0, 8, 0}},        /* 22 NEON 84, 105 BPM */ \
    {"ECLASH", {9, 0, 24, 0, 13, 0, 24, 2, 9, 0, 24, 0, 13, 0, 24, 2}},      /* 23 ELECTROCLASH: ANALOG 80, 128 BPM */ \
    {"COLDWAVE", {9, 0, 8, 0, 10, 0, 8, 0, 9, 0, 8, 0, 10, 0, 8, 0}},        /* 24 minimal wave: COLD MACHINE, 104 BPM */ \
    {"ITALO", {1, 0, 16, 8, 3, 0, 16, 8, 1, 0, 16, 8, 3, 0, 16, 8}},         /* 25 dark disco: ITALO, 118 BPM */ \
    {"POSTPUNK", {9, 0, 8, 0, 10, 0, 9, 0, 9, 0, 40, 0, 10, 0, 64, 32}},     /* 26 ACOUSTIC, 148 BPM: busy toms */ \
    {"WITCH", {9, 0, 8, 0, 8, 8, 8, 16, 10, 0, 9, 0, 8, 8, 8, 8}},           /* 27 witch house: WITCH, 70 BPM, half time */

/* a fresh start's four tracks: {engine, its preset place, 0}; tests/ow_test.c checks the names */
#define STYLE_FRESH_START \
    {15, 4, 0}, {20, 8, 0}, {20, 3, 0}, {ENGI_DRUM, 9, 0}

/* the library's sounds as the engines read them, made by tools/trim_banks.py and tools/gen_obv_lib.py from library.py
 * (paths from firmware/src) */
#define STYLE_LIB_P600 "../../styles/hyperlands/sounds/p600_lib.h"
#define STYLE_LIB_JUNO "../../styles/hyperlands/sounds/juno_lib.h"
#define STYLE_LIB_JP "../../styles/hyperlands/sounds/jp_lib.h"
#define STYLE_LIB_FMINI "../../styles/hyperlands/sounds/fmini_lib.h"
#define STYLE_LIB_OBV "../../styles/hyperlands/sounds/obv_lib.h"
#define STYLE_LIB_GAINS "../../styles/hyperlands/sounds/lib_gains.h"

/* the character effect: the pack's code (a path from firmware/src; effect_slot.h: what a pack must define), what the
 * pages call it (HOME's KNOB 3; 4 letters: SHORT), and its effects' names, ALGORITHM's list (0: CLEAN) */
#define STYLE_EFFECT_PACK "bend.c"
#define STYLE_EFFECT_TITLE "CIRCUIT"
#define STYLE_EFFECT_SHORT "CIRC"
#define STYLE_EFFECT_WORDS "circuit bend"     /* (in GUIDE) */
#define STYLE_EFFECT_PICK "PICK A CIRCUIT: " CN_ALGO   /* (PERFORM's key for the effect, with none on any track) */
#define STYLE_EFFECT_PLURAL "CIRCUITS"       /* (.. OFF, .. ON) */
#define STYLE_EFFECT_NAMES \
    "CLEAN", "ADDRESS", "DATA", "CLOCK", "LATCH", "REVERSE", "STUTTER", "WOBBLE", \
    "DROPOUT", "SHUFFLE", "CROSSTALK", "OCTAVE", "HOWL", "BIT ROT", "LOCKUP", "BLEED"

/* the worlds' names by number (a song keeps its world's number) */
#define STYLE_WORLD_NAMES \
    "DESERT", "FROST", "GIANT", "HORIZON", "NEBULA", "RIFT", "ETHER", "ORBIT", "TUNNEL", \
    "PULSAR", "PYLONS", "AURORA", "MERIDIAN", "CALDERA", "ASHFALL", "OFF", "CHROMA", "GRID", "WIRE", "STREAM", "SCOPE", "CYCLE", "SCORE", "RANGE", "HALO", "IRIS", "DUST", "VEIL"

/* ARRANGE's rows: the tracks as white numbers, a red box round a muted one */
#define STYLE_ROW_PLAIN 1

/* what the song view calls the worlds, and the order KNOB 4 turns through them (15: OFF, the track rows) */
#define STYLE_WORLD_TITLE "WORLD"
#define STYLE_WORLD_ORDER 15, 6, 9, 16, 25, 24

/* the sound families' colours (bass, drums, pad, lead, texture, keys), then their light, dim and background shades */
#define STYLE_COLOURS \
    OW_RGB(0xff, 0xb0, 0x60), OW_RGB(0xe8, 0xe0, 0xcc), OW_RGB(0x6f, 0xe6, 0xc4), \
    OW_RGB(0x8f, 0xd8, 0xff), OW_RGB(0xb4, 0x8c, 0xff), OW_RGB(0xff, 0x8f, 0xc8)

#define STYLE_COLOURS_LIGHT \
    OW_RGB(0xff, 0xd7, 0xa0), OW_RGB(0xff, 0xf4, 0xdc), OW_RGB(0xb4, 0xf5, 0xe2), \
    OW_RGB(0xd2, 0xef, 0xff), OW_RGB(0xe2, 0xd4, 0xff), OW_RGB(0xff, 0xd2, 0xea)

#define STYLE_COLOURS_DIM \
    OW_RGB(0xb0, 0x7a, 0x40), OW_RGB(0xa3, 0x9b, 0x86), OW_RGB(0x3a, 0x8f, 0x78), \
    OW_RGB(0x5a, 0x8c, 0xab), OW_RGB(0x7c, 0x62, 0xb0), OW_RGB(0xb0, 0x5f, 0x8a)

#define STYLE_COLOURS_BG \
    OW_RGB(0x12, 0x0a, 0x04), OW_RGB(0x14, 0x12, 0x0d), OW_RGB(0x03, 0x11, 0x0d), \
    OW_RGB(0x06, 0x10, 0x1a), OW_RGB(0x0e, 0x09, 0x18), OW_RGB(0x16, 0x08, 0x10)

/* each pattern's kit and tempo, in STYLE_PATTERNS' order */
#define STYLE_PATTERN_KITS \
    {"SK-ONE KIT", 120}, {"SK-ONE KIT", 120}, {"SK-ONE KIT", 120}, {"SK-ONE KIT", 120}, {"BODY", 124}, \
    {"NEON 84", 134}, {"ELECTRO 09", 120}, {"INDUSTRIAL", 100}, {"NEON 84", 105}, {"ANALOG 80", 128}, \
    {"COLD MACHINE", 104}, {"ITALO", 118}, {"ACOUSTIC", 148}, {"WITCH", 70}

/* the kits (kits.py's, in its order; 12 at most, SK-ONE beside them). A song keeps its kit's number: a new kit goes at
 * the end. Each: its id, its short name, its level (Q13, brought to the synths': tests/zz_levels.c), what a hit costs
 * (tenths of a percent of the CPU: tests/zz_cost.c, then GLO > INFO, KNOB 2), its preset and the pattern it suggests */
#define STYLE_KIT_IDS \
    DK_A80, DK_R78, DK_E09, DK_N84, DK_COLD, DK_GLITCH, DK_MICRO, DK_IND, DK_ACOU, \
    DK_BODY, DK_ITALO, DK_WITCH
#define STYLE_KIT_NAMES \
    "ANALOG", "RHYTHM", "ELECTRO", "NEON", "COLD", "GLITCH", "MICRO", "INDUS", "ACOUS", \
    "BODY", "ITALO", "WITCH"
#define STYLE_KIT_TRIMS \
    4153, 4554, 3455, 3576, 2713, 3921, 3832, 2532, 4349, 2283, 3376, 2645
#define STYLE_KIT_COSTS \
    case DK_A80: return 50u; case DK_R78: return 45u; case DK_E09: return 51u; case DK_N84: return 63u; \
    case DK_COLD: return 55u; case DK_GLITCH: return 49u; case DK_MICRO: return 50u; case DK_IND: return 70u; \
    case DK_ACOU: return 73u; case DK_BODY: return 61u; case DK_ITALO: return 67u; case DK_WITCH: return 66u;
#define STYLE_KIT(name, id, pattern) \
    {name, {id, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(pattern)}
#define STYLE_KIT_PRESETS \
    STYLE_KIT("ANALOG 80", DK_A80, 23), STYLE_KIT("RHYTHM 78", DK_R78, 16), STYLE_KIT("ELECTRO 09", DK_E09, 20), \
    STYLE_KIT("NEON 84", DK_N84, 19), STYLE_KIT("COLD MACHINE", DK_COLD, 18), STYLE_KIT("GLITCH POP", DK_GLITCH, 20), \
    STYLE_KIT("MICRO CUTS", DK_MICRO, 18), STYLE_KIT("INDUSTRIAL", DK_IND, 21), STYLE_KIT("ACOUSTIC", DK_ACOU, 15), \
    STYLE_KIT("BODY", DK_BODY, 18), STYLE_KIT("ITALO", DK_ITALO, 25), STYLE_KIT("WITCH", DK_WITCH, 27),

/* GLO > INFO, KNOB 2 (ow_diag.c VC_LIST): the 14 sounds and kits whose cost per voice it measures: {kit + 1 or 0, sound, label} */
#define STYLE_COST_TEST \
    {0, "JUNO BASS", "JUNO"}, {0, "OBNOXIOUS", "PROPHET"}, {0, "BIG HOOK", "FMINI"}, {0, "OB SOLO", "OBERVAVE"}, \
    {0, "DEAD CHOIR", "MONO"}, {0, "SKYLINE", "SUPERSAW"}, {0, "TINE EP", "FM6"}, \
    {DK_STD + 1u, 0, "DRUM KIT"}, {DK_A80 + 1u, 0, "ANALOG 80"}, {DK_COLD + 1u, 0, "COLD MACH"}, {DK_N84 + 1u, 0, "NEON 84"}, \
    {DK_SK1 + 1u, 0, "SK-ONE"}, {DK_IND + 1u, 0, "INDUSTRIAL"}, {DK_ACOU + 1u, 0, "ACOUSTIC"},

/* the order PRESETS turns through the kits in, by their numbers (a song keeps its kit's number: a new kit goes at the end
 * of eng_drum.c's DK_ list, and anywhere here) */
#define STYLE_KIT_ORDER \
    9, 14, 12, 8, 7, 15, 5, 16, 4, 6, 10, 11, 13

/* the order the song view lists the patterns in (KNOB 1 after NEW SEQ) */
#define STYLE_PATTERN_ORDER \
    4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 0, 1, 2, 3

/* each pattern's world (STYLE_WORLD_NAMES' numbers) */
#define STYLE_PATTERN_WORLDS \
    6, 6, 6, 6, 25, 9, 16, 25, 24, 25, 9, 24, 16, 24

/* each pattern's bass, pad and lead (the library's names) */
#define STYLE_PATTERN_SOUNDS \
    {"MINI BASS", "STRING MACHINE", "SQUARE LEAD"}, {"MINI BASS", "STRING MACHINE", "SQUARE LEAD"}, \
    {"MINI BASS", "STRING MACHINE", "SQUARE LEAD"}, {"MINI BASS", "STRING MACHINE", "SQUARE LEAD"},   /* the SK-1's four */ \
    {"EBM SEQ", "HOLLOW PAD", "SYNC SWEEP"},          /* EBM */ \
    {"CHORUS BASS", "DARK ENSEMBLE", "COLD LEAD"},     /* DARKWAVE */ \
    {"JUNO BASS", "SYNTH PAD", "BIG HOOK"},            /* SYNTHPOP */ \
    {"FUZZ WALL", "DARK SWEEP", "OB SCREAM"},          /* INDUSTRL */ \
    {"ROUND BASS", "SUPERSAW PAD", "CITY LIGHTS"},     /* GATED80S */ \
    {"ACID SEQ", "NEON PAD", "ANGRY BUZZ"},            /* ECLASH */ \
    {"SEQ BASS", "PW PAD", "MINI LEAD"},               /* COLDWAVE (Dec 8) */ \
    {"OB BASS", "FOREVER 80S", "STARLIGHT"},           /* ITALO */ \
    {"PICK BASS", "PHASE ENSEMBLE", "JUNO LEAD"},      /* POSTPUNK */ \
    {"MOOG SUB", "DEAD CHOIR", "DARK PLUCK"}

/* GUIDE's rows for ENV and EDIT (Dec 28): a style whose engines have other knobs there says so */
#define STYLE_GUIDE_ENV "AMP ENV: ATTACK DECAY SUSTAIN RELEASE"
#define STYLE_GUIDE_EDIT "OSC: the sound's source"
#define STYLE_GUIDE_EDIT2 "FILTER, FILTER ENV, VOICE"
#define STYLE_GUIDE_FENV "EDIT: straight to FILTER ENV"
/* GLO > GUIDE: each topic's title, then its rows (control, what it does): the style's words for the shared controls */
#define STYLE_GUIDE \
    "BASICS\nTAP|a button opens its page\nAGAIN|tap it again: its next page\nLONG PRESS|0.5 s: the second view\nSELECT|the track (1-4), anywhere\n" \
    "PRESETS|the track's sound. OCT held: a bank at a time\nALGO|the track's " STYLE_EFFECT_WORDS "\nOCT|the keyboard's octave\n" \
    "KNOBS|the bar at the bottom names them\nGLO|tap again: the settings", \
    "HOME\nK1-4|VOLUME PAN " STYLE_EFFECT_TITLE " WIDTH\nKEYS|play the selected track\nSEL|HOLD latches keys; drums: fill\n" \
    "LONG PRESS|PERFORM: mutes, solos, effects", \
    "PERFORM\nLOW 1-4|mute tracks 1-4\nLOW 5-8|solo tracks 1-4\nLOW 9-16|jump to section A-H\n" \
    "UP 1-3|held: LP HP SWEEP\nUP 4-11|PREV AGAIN NEXT LOOP REPEAT FILL " STYLE_EFFECT_TITLE " END\n" STYLE_EFFECT_TITLE "|tap: all off or on. Held: this track's on all\nK1-4|the track's mix", \
    "SEQ\nK1-4|BAR STEP LENGTH VELOCITY\nKEYS|into the step; playing: recorded\nSEL|WRITE or PLAY (no writing)\n" \
    "SEL+UP|x2 x3 x4 OCT- OCT+ SLIDE ACC % CPY PST CLR\nCPY|held: copy the bar", \
    "SEQ DRUMS\nK1-4|BAR BANK LEVEL VELOCITY\nBANK|which 8 drums are on the upper keys\nUP 1-8|pick a drum\n" \
    "LOW|its steps: tap a hit on or off\nLONG PRESS|a hit: select it\nUP 9-11|ROLL ACC %", \
    "SONG\nLONG PRESS|SEQ: the song view\nK1-4|SEQ TEMPO LENGTH " STYLE_WORLD_TITLE "\nSEQ|a beat or a song; any button loads it\n" \
    "SEQ AGAIN|SECTIONS, ARRANGE, back to SEQ\nSEQ+PLAY|plays SONG or SEQ\nREC x2|clears the song. OCT-: undo", \
    "ARRANGE\nSECTIONS|K1-4 SECTION START LENGTH NAME\nROWS|K1-4 ROW SECTION REPEATS FILL\n" \
    "END|K2 adds a row. K3: STOP TOP NEXT SONG\nLOW 1-4|mute a track in the row\nUP 1 2|copy, delete the row", \
    "FX\nK1-3|CHORUS DELAY REVERB: how much\nK4|the track's own effect\nFX AGAIN|on drums: one drum's own amounts. Under 0%: TRACK, as the track\nLONG PRESS|setup: K1 effect, K2 type, K3-4 its settings\n" \
    "EQ|setup's last row: LOW MID HIGH", \
    "SOUND\nENV|" STYLE_GUIDE_ENV "\nEDIT|" STYLE_GUIDE_EDIT "\nEDIT AGAIN|" STYLE_GUIDE_EDIT2 "\nLONG PRESS|" STYLE_GUIDE_FENV "\n" \
    "DRUMS|ENV: the drum last played. TUNE DECAY TONE LEVEL\nLFO|SHAPE RATE DEST DEPTH\nLFO AGAIN|START: KEY or FLOW, never starting over. SPEED: its own, off the tempo\n" \
    "LFO x3|NOTES: each note moves the sound. FROM what, TO what, AMOUNT, two ROUTES", \
    "ARP\nK1-4|MODE RATE OCTAVES GATE\nARP AGAIN|CHORD: KEY SCALE STYLE VOICING\nSEL|HOLD keeps it going", \
    "REC SAVE\nREC|playing: record. Again: stop\nLONG PRESS|REC: its page. K1-4 CLICK COUNT LEVEL CLEAR\nCLEAR|a bar or the track. OCT+: do it. OCT-: put it back\n" \
    "SAVE|the song where it is. Lit: unsaved\nLONG PRESS|SAVE: SONG SOUND or UNDO, slot, name", \
    "GLO\nTAP|the next page\nSELECT|turn through the pages\nLONG PRESS|MIDI LEARN: a knob, then a controller\n" \
    "GLO+SELECT|held, turned: the tempo\nINFO|K1: a CPU test for a bug report"

#endif
