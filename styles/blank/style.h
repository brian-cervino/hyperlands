/* SPDX-License-Identifier: GPL-3.0-only */
/* The blank style: where a new firmware starts . Copy this folder,
 * give it its name, and replace one thing at a time: what is not redefined here is Hyperlands'. It is built and tested
 * with Hyperlands, so the split between the core and a style stays real. */
#ifndef STYLE_BLANK_H
#define STYLE_BLANK_H
#include "../hyperlands/style.h"

#undef STYLE_NAME
#define STYLE_NAME "BLANK"
#undef STYLE_TITLE
#define STYLE_TITLE "BLANK"

/* its mark on everything it stores ("BLK", first letter lowest): every firmware's own, never another's */
#undef STYLE_MARK
#undef STYLE_GUARD
#define STYLE_MARK 0x4B4C42u
#define STYLE_GUARD 1

/* its character effect: three simple effects (effect.c) */
#undef STYLE_EFFECT_PACK
#undef STYLE_EFFECT_TITLE
#undef STYLE_EFFECT_SHORT
#undef STYLE_EFFECT_WORDS
#undef STYLE_EFFECT_PICK
#undef STYLE_EFFECT_PLURAL
#undef STYLE_EFFECT_NAMES
#define STYLE_EFFECT_PACK "../../styles/blank/effect.c"
#define STYLE_EFFECT_TITLE "EFFECT"
#define STYLE_EFFECT_SHORT "EFCT"
#define STYLE_EFFECT_WORDS "effect"
#define STYLE_EFFECT_PICK "PICK AN EFFECT: " CN_ALGO
#define STYLE_EFFECT_PLURAL "EFFECTS"
#define STYLE_EFFECT_NAMES "CLEAN", "PULSE", "CRUSH", "SLAP"

/* its kits (kits.py) */
#undef STYLE_KIT_IDS
#undef STYLE_KIT_NAMES
#undef STYLE_KIT_TRIMS
#undef STYLE_KIT_COSTS
#undef STYLE_KIT_PRESETS
#undef STYLE_KIT_ORDER
#undef STYLE_COST_TEST
#define STYLE_KIT_IDS DK_A80, DK_E09, DK_ACOU
#define STYLE_KIT_NAMES "ANALOG", "ELECTRO", "ACOUS"
#define STYLE_KIT_TRIMS 4153, 3455, 4349
#define STYLE_KIT_COSTS case DK_A80: return 50u; case DK_E09: return 51u; case DK_ACOU: return 73u;
#define STYLE_KIT_PRESETS STYLE_KIT("ANALOG 80", DK_A80, 14), STYLE_KIT("ELECTRO 09", DK_E09, 15), STYLE_KIT("ACOUSTIC", DK_ACOU, 16),
#define STYLE_KIT_ORDER 5, 6, 7, 4                /* DRUM_PRESETS' places: 0..3 Felucca's kits, 4 SK-ONE, 5.. these */
#define STYLE_COST_TEST {0, "JUNO BASS", "JUNO"}, {DK_A80 + 1u, 0, "ANALOG 80"}, {DK_ACOU + 1u, 0, "ACOUSTIC"}

/* its patterns (drum lanes as bits: engines.c GRIDS); the first is SAVE > PHRASES' 14 */
#undef STYLE_PATTERNS
#undef STYLE_PATTERN_KITS
#undef STYLE_PATTERN_ORDER
#undef STYLE_PATTERN_WORLDS
#undef STYLE_PATTERN_SOUNDS
#define STYLE_PATTERNS \
    {"FOUR", {1, 0, 8, 0, 3, 0, 8, 0, 1, 0, 8, 0, 3, 0, 8, 0}}, \
    {"ELECTRO", {9, 0, 8, 0, 10, 0, 9, 0, 8, 0, 9, 0, 10, 0, 8, 0}}, \
    {"ROCK", {9, 0, 8, 0, 10, 0, 8, 0, 9, 0, 9, 0, 10, 0, 8, 0}}, \
    {"HALF", {9, 0, 8, 0, 8, 0, 8, 0, 10, 0, 8, 0, 8, 0, 8, 0}},
#define STYLE_PATTERN_KITS {"ANALOG 80", 120}, {"ELECTRO 09", 115}, {"ACOUSTIC", 110}, {"ANALOG 80", 80}
#define STYLE_PATTERN_ORDER 0, 1, 2, 3
#define STYLE_PATTERN_WORLDS 6, 9, 16, 24
#define STYLE_PATTERN_SOUNDS \
    {"MINI BASS", "STRING MACHINE", "SQUARE LEAD"}, {"JUNO BASS", "SYNTH PAD", "BIG HOOK"}, \
    {"PICK BASS", "PHASE ENSEMBLE", "JUNO LEAD"}, {"MOOG SUB", "DEAD CHOIR", "DARK PLUCK"}

/* a new song's four tracks */
#undef STYLE_FRESH_START
#define STYLE_FRESH_START {15, 4, 0}, {20, 8, 0}, {20, 3, 0}, {ENGI_DRUM, 5, 0}

/* its colours: bass, drums, pad, lead, texture, keys */
#undef STYLE_COLOURS
#define STYLE_COLOURS \
    OW_RGB(0xf2, 0xc1, 0x4e), OW_RGB(0xe6, 0xe6, 0xe6), OW_RGB(0x5f, 0xb4, 0x9c), \
    OW_RGB(0x6f, 0xa8, 0xf0), OW_RGB(0xc0, 0x7a, 0xd8), OW_RGB(0xf0, 0x7a, 0x6a)

#endif
