"""FM-1 SK: Off World's sound library (fm1-sk/docs/FM-1 Sound Library Plan.md): PRESETS' categories, each its sounds
in order. A sound is a factory program of an engine, (engine, its index in that engine's full bank, our name[, what we
change]): "P6" the Prophet-600 (Guru-600's 255), "JU" the Juno-106 (FM-106's 128), "JP" the JP-8000 (M-vance's 64).
gen_sy_tables.py builds OW_LIST from it; tools/trim_banks.py keeps only these programs, in this order, with the changes:
  oct   octaves (P6: both oscillators; JU: RANGE 16' / 8' / 4'; JP: OSC SHIFT)
  sub   a sub-oscillator an octave down, 0..127 (P6: EXTRAS 2 SUB; JU: SUB; JP: OSC2 as a square an octave down)
  e     {k: v}: EDIT value k (P_E0 + k) set to v
  db    a level of our own on top of the measured balance (tools/library_gain.json, tools/level_library.py)
  g     {k: v}: FMini-1 patch byte k (FG_* order: ranges, waves, tunings, levels, switches, KBD, detunes) set to v
  env   [ATK, DEC, SUS, REL] of our own (the host's law: ms = 10000 ** (v / 127)); fx [DIST, CHORUS, DELAY, REVERB]
"FM" is FMini-1 (its 200 factory patches; Dec 6). "DR" / "EN" were Caravel's DRONE and ENSEMB (out
Dec 7); banks kept whole are named as their factory program (the name is the key of its level). "F6" is FM6 with Off
World's eight patches (tools/gen_fm6_patches.py OW_PATCHES: v1's FM favourites rebuilt), by SLOT, kept whole too.
"MD" is MONO (MONODRONE's drones, eng_mono.c) and "OB" OBERVAVE (OberVave's voice, tools/gen_obv_lib.py; Dec 7), by
place, kept whole.

v2 (Dec 6, the user's notes on v1, "Synth Sounds Feedback"): SYNTH 2 is gone; what was liked stays, what was not is
replaced from the three engines' banks; every bass gets a sub-oscillator and its octave set for a bass's bottom. The
picks are chosen by role from the factory banks and measured, not yet heard: the user's ears decide.
"""

LIBRARY = [
    ["DRIVE", [
        ("FM", 1, "LADDER BASS"), ("FM", 30, "MINI BASS"), ("FM", 35, "SEQ BASS"), ("FM", 137, "TUBE BASS"),
        ("P6", 37, "CUT BASS", {"sub": 90}), ("P6", 144, "YAZ BASS", {"sub": 100}),
        ("P6", 140, "ATTACK BASS", {"sub": 80}), ("P6", 141, "ROUND BASS", {"sub": 90}),
        ("JU", 31, "JUNO BASS", {"sub": 110}), ("JU", 87, "BASS PLUCK", {"sub": 100}),
        ("JP", 56, "JP PULSE", {"sub": 90}), ("JP", 58, "JP DRIVE", {"sub": 80}),
        ("P6", 208, "EBM SEQ", {"sub": 80}), ("P6", 228, "ACID SEQ", {"sub": 60}), ("OB", 0, "OB BASS")]],
    ["DIRTY", [
        # FUZZ WALL (v1's, SYNTH 2: the user's favourite bass) rebuilt on FMini-1 from its recipe: two saws -9 / +9 cents
        # and a third, 16', into the ladder at ~1 kHz with emphasis (v1's body), a quick contour, drive and chorus; matched
        # to v1's render: 2.9 dB a harmonic on average over the first 12 (tools: the session's cmp)
        ("FM", 38, "FUZZ WALL", {"g": {0: 2, 1: 2, 2: 2, 3: 2, 4: 2, 5: 2, 8: 110, 9: 110, 10: 100, 12: 7, 16: 30,
                                       18: 9, 19: 0, 20: 9, 21: 8},
                                 "e": {0: 88, 1: 45, 2: 45, 3: 15, 4: 79, 5: 64}, "env": [19, 88, 102, 69],
                                 "fx": [60, 38, 0, 10]}),
        # INDUSTRIAL GRIT and RASP (v1's, SYNTH 2, liked) rebuilt on FMini-1 from their recipes
        ("FM", 30, "INDUSTRIAL GRIT", {"g": {0: 2, 1: 2, 2: 2, 6: 64, 7: 64, 13: 0, 17: 0, 18: 0, 19: 0, 20: 0, 21: 0, 3: 2, 8: 120, 9: 0, 10: 0, 11: 25, 12: 9, 16: 30},
                                       "e": {0: 61, 1: 65, 2: 35, 3: 15, 4: 66, 5: 45}, "env": [12, 79, 76, 60],
                                       "fx": [80, 0, 0, 6]}),
        ("FM", 30, "RASP", {"g": {0: 2, 1: 2, 2: 2, 6: 64, 7: 64, 13: 0, 17: 0, 18: 0, 19: 0, 20: 0, 21: 0, 0: 1, 1: 3, 3: 2, 4: 2, 8: 100, 9: 100, 10: 0, 11: 0, 12: 3, 16: 30},
                            "e": {0: 78, 1: 50, 2: 28, 3: 15, 4: 69, 5: 64}, "env": [12, 83, 89, 60],
                            "fx": [70, 0, 0, 6]}),
        ("FM", 19, "MOOG GROWL"), ("FM", 38, "FUZZ MOOG"),
        ("P6", 221, "BITE", {"sub": 80}), ("JP", 57, "JP GROWL", {"sub": 100}), ("P6", 143, "FUNK GRIT", {"sub": 80}),
        ("P6", 220, "KICK BASS", {"sub": 90}), ("P6", 201, "LOFI SAW", {"sub": 80}),
        ("OB", 1, "SQUELCH"), ("OB", 2, "XMOD GROWL")]],
    ["MELODIC", [
        # HOOK BASS (v1's, SYNTH 2, "sounds great") on JUNO: pulse ~25 % and saw, a heavy chorus (the Juno's own sound)
        ("JU", 111, "HOOK BASS", {"e": {0: 2, 1: 58, 2: 0, 3: 0, 4: 100, 5: 40, 6: 20, 7: 1}, "env": [0, 60, 89, 30],
                                  "fx": [0, 115, 25, 15]}),
        ("FM", 39, "WONDER BASS"),
        ("JP", 62, "JP HOOK"), ("JU", 111, "OW BASS", {"sub": 90}), ("JU", 114, "MEOW BASS", {"sub": 90}),
        ("P6", 146, "PICK BASS", {"sub": 70}), ("JU", 30, "CHORUS BASS", {"sub": 80})]],
    ["SUB", [
        ("FM", 32, "MOOG SUB"), ("FM", 36, "MOOG REESE"),
        ("JP", 63, "JP SUB", {"sub": 127, "oct": -1}), ("JU", 36, "JUNO SUB", {"sub": 127, "oct": -1}),
        ("P6", 148, "DEEP SQUARE", {"sub": 127, "oct": -1}), ("P6", 200, "SUB TWO", {"sub": 127, "oct": -1}),
        ("P6", 203, "SUB FOUR", {"sub": 127, "oct": -1}), ("P6", 242, "WOBBLE BASS", {"sub": 110})]],
    ["LEAD", [
        ("FM", 11, "COLD LEAD"), ("FM", 108, "MONO SYNC"), ("FM", 114, "BIG HOOK"),
        ("P6", 7, "MINI LEAD"), ("P6", 17, "SYNC LEAD"), ("P6", 26, "SYNC II"), ("JU", 32, "JUNO LEAD"),
        ("JU", 33, "JUNO LEAD II"), ("JU", 34, "JUNO LEAD III"), ("JP", 12, "JP LEAD"), ("JP", 20, "SKY LEAD"),
        ("JP", 25, "SQUARE LEAD"), ("P6", 127, "MOOG LEAD"), ("OB", 3, "SYNC SWEEP"), ("OB", 4, "OB SOLO")]],
    ["ANTHEM", [
        ("F6", 0, "STAR LEAD"),
        ("JP", 17, "FUTURE ANTHEM"), ("JP", 24, "CITY LIGHTS"), ("JP", 32, "STARLIGHT"), ("JP", 13, "SKYLINE"),
        ("JP", 31, "HYMN SAW"), ("P6", 227, "JP UNISON"), ("P6", 250, "UNI MONSTER"), ("OB", 5, "OB UNISON")]],
    ["HARD LEAD", [
        ("F6", 1, "FM SCREAM"),
        ("FM", 115, "ANGRY BUZZ"), ("FM", 18, "MOOG FUZZ"),
        ("P6", 124, "FUZZ GUITAR"), ("P6", 211, "BITTEN"), ("JP", 23, "JP RAW"), ("JP", 29, "JP BITE"),
        ("P6", 224, "DIRTY HOLE"), ("OB", 6, "OB SCREAM")]],
    ["PAD", [
        ("JU", 47, "SYNTH PAD"), ("JU", 64, "STRING MACHINE"), ("JU", 21, "STRINGS III"), ("JU", 90, "DARK ENSEMBLE"),
        ("JU", 101, "ETHEREAL"), ("JU", 120, "LOW STRINGS"), ("JU", 94, "PHASE ENSEMBLE"), ("JP", 40, "SUPERSAW PAD"),
        ("JP", 42, "JP SWELL"), ("JP", 46, "JP HALO"), ("JP", 54, "JP STRINGS"), ("JP", 45, "WALL OF SYNTH"),
        ("JP", 48, "JP DUSK"), ("P6", 119, "BLADE RUNNER"), ("P6", 194, "RETRO PAD"), ("P6", 115, "FOREVER 80S"),
        ("P6", 126, "PW PAD"),
        # (Dec 7) OBERVAVE: OberVave's voice with Off World's programs (tools/gen_obv_lib.py), kept whole ("OB", place)
        ("OB", 7, "OB STRINGS"), ("OB", 8, "HOLLOW PAD"), ("OB", 9, "DARK SWEEP"), ("OB", 10, "NEON PAD")]],
    ["STABS", [
        ("P6", 1, "DARK BRASS"), ("P6", 6, "POWERSYNTH"), ("P6", 206, "MAJMIN STAB"), ("P6", 178, "SOFT STAB"),
        ("JU", 0, "JUNO BRASS"), ("JU", 26, "BRASS ENSEMBLE"), ("JU", 80, "BRASS II"), ("JP", 11, "JP STAB"),
        ("P6", 177, "NOISY STAB"), ("OB", 11, "OB BRASS"), ("OB", 12, "SYNC BRASS"), ("OB", 13, "MIDNIGHT STAB")]],
    ["PLUCKS", [
        ("F6", 7, "BELL"),
        # SPIDER ARP (v1's, SYNTH 2, "works") on FMini-1: a narrow pulse, high emphasis, a snapping contour
        ("FM", 2, "SPIDER ARP", {"g": {0: 2, 1: 2, 2: 2, 6: 64, 7: 64, 13: 0, 17: 0, 18: 0, 19: 0, 20: 0, 21: 0, 0: 3, 1: 4, 3: 5, 4: 5, 8: 110, 9: 40, 10: 0, 11: 0, 12: 3, 16: 60},
                                 "e": {0: 60, 1: 60, 2: 40, 3: 15, 4: 58, 5: 0}, "env": [0, 69, 0, 63],
                                 "fx": [0, 0, 50, 32]}),
        ("JP", 0, "JP PLUCK"), ("JP", 1, "JP PLUCK II"), ("JP", 2, "JP PLUCK III"), ("JP", 4, "JP PLUCK IV"),
        ("JP", 38, "JP ARP"), ("JU", 49, "PLUCK SWEEP"), ("JU", 75, "BRIGHT PLUCK"), ("JU", 29, "DARK PLUCK"),
        ("P6", 246, "ARP PULSE"), ("P6", 243, "HARP PLUCK"), ("OB", 14, "OB PLUCK")]],
    ["CHOIR", [
        ("MD", 7, "DEAD CHOIR"), ("MD", 8, "AH CHOIR"), ("JU", 6, "JUNO CHOIR"), ("P6", 162, "VOX HUMANA"), ("P6", 46, "ANGELIC"), ("P6", 82, "VOCAL HARM"),
        ("P6", 191, "PSYCHO CHOIR"), ("P6", 164, "VOICE"), ("OB", 15, "AIR CHOIR")]],
    ["DREAM", [
        ("F6", 2, "SMOKE EP"), ("F6", 3, "COLD EP"), ("F6", 4, "MUSIC BOX"), ("F6", 5, "FROST PAD"), ("F6", 6, "TINE EP"),
        ("JU", 8, "DREAM ORGAN"), ("JU", 104, "TREMOLO EP"), ("JU", 66, "CHORUS VIBE"), ("P6", 30, "ORG CHORUS"),
        ("P6", 101, "CHORUS EP"), ("P6", 73, "HARMONIUM"), ("P6", 109, "PIANET"), ("P6", 181, "SNOW BELL"),
        ("P6", 180, "CRYSTAL")]],
    ["HARSH", [
        ("MD", 9, "SHORTWAVE"), ("MD", 10, "GEIGER"), ("MD", 11, "CHAOS ENGINE"),
        ("P6", 89, "NOISE SCREAM"), ("P6", 235, "METAL PLATE"), ("P6", 175, "NOISY STUFF"), ("P6", 213, "GRINDER"),
        ("P6", 84, "METAL III")]],
    ["DRONE", [
        # (Dec 7) MONO: MONODRONE's drone engines with Off World's presets (eng_mono.c), kept whole ("MD", place)
        ("MD", 0, "DRONE HIVE"), ("MD", 1, "SWARM WALL"), ("MD", 2, "ROT ORGAN"), ("MD", 3, "NIGHT WIND"),
        ("MD", 4, "HOWL"), ("MD", 5, "MAINS HUM"), ("MD", 6, "BOWED IRON"),
        ("FM", 86, "IRON DRONE"),
        ("P6", 239, "DRONE FIFTHS"), ("P6", 240, "SLOW SWEEP"), ("P6", 249, "CHIME PAD"), ("P6", 60, "CATHEDRAL"),
        ("P6", 248, "BOWED METAL"), ("JP", 51, "JP VAPOR"), ("OB", 16, "SPACE DRONE")]],
]
