/* SPDX-License-Identifier: GPL-3.0-only */
/* What the buttons and knobs are called on screen: the words printed on the panel (core.h includes it before the style).
 * The SMK-37's panel has its own; its guide is smk_guide.h. */
#pragma once
#ifndef BOARD_SMK37
#define BOARD_SMK37 0
#endif
#if BOARD_SMK37
#define CN_HOME "PATCH"
#define CN_SAVE "BT"
#define CN_SEL "SCALE"
#define CN_GLO "GLOBE"
#define CN_LFO "NOTE REPEAT"
#define CN_EDIT "PARA"
#define CN_ALGO "K7"
#define CN_K "K"                               /* "K1" .. "K4" */
#define CN_K_ "K"                              /* the second of two: "K3 / K4", "KNOB 3 / 4" */
#define CN_ARR "LOW PADS: 1-4 MUTE, 7 COPY, 8 DELETE"
#define CN_WRITE "PADS: STEPS"                   /* (SEQ on drums, SCALE tapped) */
#define CN_PLAY "PADS: DRUMS"
#define CN_LEDS "how the pads light"
#define CN_SCLLEDS "the scale shown on the pads"
#define CN_CLKIN "follow another tempo (USB)"  /* (its MIDI jack is an output) */
#define CN_PERF "HOLD SCALE: SOLO AND MORE"
#define CN_BARS "HOLD SCALE: MORE"             /* (PERFORM, after BAR 1 OF 8) */
#else
#define CN_HOME "HOME"
#define CN_SAVE "SAVE"
#define CN_SEL "SEL"
#define CN_GLO "GLO"
#define CN_LFO "LFO"
#define CN_EDIT "EDIT"
#define CN_ALGO "ALGORITHM"
#define CN_K "KNOB "
#define CN_K_ ""
#define CN_ARR "UPPER KEYS: 1 COPY, 2 DELETE"
#define CN_WRITE ""
#define CN_BARS CN_SEL " FILL"
#define CN_PLAY ""
#define CN_LEDS "how the keys light"
#define CN_SCLLEDS "the scale shown on the keys"
#define CN_CLKIN "follow another tempo (USB or TRS)"
#define CN_PERF "1-4 MUTE \xb7 5-8 SOLO \xb7 9-16 SECTIONS"
#endif
