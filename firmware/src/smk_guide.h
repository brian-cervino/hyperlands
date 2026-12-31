/* SPDX-License-Identifier: GPL-3.0-only */
/* GLO > GUIDE on the SMK-37: the same topics, in the same order, by this panel's own names (ow_ui.c GD_*). The pads are said
 * as they lie: the top row and the low row, 1 to 8 from the left. Included by core.h after the style, whose words it uses. */
#pragma once
#undef STYLE_GUIDE
#define STYLE_GUIDE \
    "BASICS\nKEYS|all 37 play, on every page\nPADS|change with the page. Each topic here says how\nTAP|a button opens its page\nAGAIN|tap it again: its next page\nLONG PRESS|0.5 s: the second view\n" \
    "K1-4|the bar at the bottom names them\nK5|the track (1-4), anywhere\nK6|the track's sound. OCTAVE held: a bank at a time\nK7|the track's " STYLE_EFFECT_WORDS "\nK8|the volume: it shows as you turn\n" \
    "FADERS|shape the selected track's sound. Drums: the drum last played\nFADER BANK|the next four: SHAPE, SOUND, EFFECTS, the tracks' VOLUMES\nKNOB BANK|held: K1-4 the TONE of tracks 1-4, dark to bright. K5-8 their " STYLE_EFFECT_TITLE "\nPEDAL|down: notes ring on. Plug it in before switching on\nPITCH|bends the track, 2 semitones\n" \
    "MOD|pushed up, it brings in movement (LFO's DEST)\nOCTAVE|the keyboard's octave\nGLOBE|tap again: the settings", \
    "PATCH\nK1-4|VOLUME PAN " STYLE_EFFECT_TITLE " WIDTH\nKEYS|the selected track. Drums: the main ones again at both ends\nPADS|a " STYLE_EFFECT_WORDS " each. Again: off\n" \
    "< >|pads: " STYLE_EFFECT_TITLE ", or they play: notes, on drums the first 16\nSCALE|HOLD latches keys; drums: fill\nLONG PRESS|PERFORM: parts, mutes, effects", \
    "PERFORM\nTOP PADS|parts A-H, a color each (SEQ, SECTIONS makes them). Tap one: it plays from the next bar, round and round\nLIGHTS|bright: playing. Blinking: next. Soft: ready. Dark: empty\nAGAIN|tap the part that plays: it stays, or the song goes on\n< >|the part before, the next\n" \
    "LOW 1-4|tracks 1-4. Tap: muted, its light goes down\nLOW 5-8|held: LP, HP. " STYLE_EFFECT_TITLE ", FILL\n" STYLE_EFFECT_TITLE "|tap: all off or on. Held: this track's on all\n" \
    "+ SCALE|held: SOLO 1-4, SWEEP, REPEAT, AGAIN, TO END\nKEYS|play on\nK1-4|the track's mix", \
    "SEQ\nPADS|the bar's 16 steps, from the top left: tap one\nKEYS|its notes; while it plays: recorded\n< >|the bar before, the next\nK1-4|BAR STEP LENGTH VELOCITY\n" \
    "SCALE|tap: WRITE or PLAY (no writing)\n+ SCALE|held: the screen shows what each pad changes in the step, in its color\nCOPY|held: the whole bar", \
    "SEQ DRUMS\nKEYS|play a drum: it is the one you write\nPADS|its steps, from the top left: tap on or off\nLONG PRESS|a step that is on: choose it\n< >|the bar before, the next\n" \
    "K1-4|BAR BANK LEVEL VELOCITY\nSCALE|tap: PLAY, the pads play the drums\n+ SCALE|held: the screen shows what each pad changes in the hit you tapped last", \
    "SONG\nLONG PRESS|SEQ: the song view\nK1-4|SEQ TEMPO LENGTH " STYLE_WORLD_TITLE "\nSEQ|a beat or a song; any button loads it\n" \
    "SEQ AGAIN|SECTIONS, ARRANGE, back to SEQ\nSEQ+PLAY|plays SONG or SEQ\nREC x2|clears the song. OCT-: undo", \
    "ARRANGE\nSECTIONS|K1-4 SECTION START LENGTH NAME\nROWS|K1-4 ROW SECTION REPEATS FILL\n< >|the row or section before, the next\n" \
    "END|K2 adds a row. K3: STOP TOP NEXT SONG\nLOW 1-4|mute a track in the row\nLOW 7 8|copy, delete the row", \
    "FX\nK1-3|CHORUS DELAY REVERB: how much\nK4|the track's own effect\nFX AGAIN|on drums: one drum's own amounts. Under 0%: TRACK, as the track\nLONG PRESS|setup: K1 effect, K2 type, K3-4 its settings\n" \
    "EQ|setup's last row: LOW MID HIGH", \
    "SOUND\nCHORD|ENV. " STYLE_GUIDE_ENV "\nPARA|EDIT: how the sound is made\nPARA AGAIN|" STYLE_GUIDE_EDIT2 "\nLONG PRESS|PARA, on synths: straight to FILTER ENV\n" \
    "DRUMS|CHORD: the drum last played. TUNE DECAY TONE LEVEL\nNOTE REP.|LFO: SHAPE RATE DEST DEPTH. The MOD wheel brings in DEST\nAGAIN|START: KEY or FLOW, never starting over. SPEED: its own, off the tempo\n" \
    "x3|NOTES: each note moves the sound. FROM what, TO what, AMOUNT, two ROUTES", \
    "ARP\nK1-4|MODE RATE OCTAVES GATE\nARP AGAIN|CHORD: KEY SCALE STYLE VOICING\nSCALE|HOLD keeps it going", \
    "REC SAVE\nREC|playing: record. Again: stop\nLONG PRESS|REC: its page. K1-4 CLICK COUNT LEVEL CLEAR\nCLEAR|a bar or the track. OCT+: do it. OCT-: put it back\n" \
    "BT|saves the song where it is. Lit: unsaved\nLONG PRESS|BT: SONG SOUND or UNDO, slot, name", \
    "GLOBE\nTAP|the next page\nK5|turn through the pages\nVELOCITY|on AUDIO: how hard keys and pads must be hit\nB & W|on SCREEN: every screen in white on black\nLONG PRESS|MIDI LEARN: a knob, then a controller\n" \
    "GLOBE+K5|held, turned: the tempo\nINFO|K1: a CPU test for a bug report"
