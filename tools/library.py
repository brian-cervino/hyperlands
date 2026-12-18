"""FM-1 SK: Off World's sound library (fm1-sk/docs/FM-1 Sound Library Plan.md): PRESETS' categories, each its sounds
in order. A sound is a factory program of an engine, (engine, its index in that engine's full bank, our name[, what we
change]): "P6" the Prophet-600 (Guru-600's 255), "JU" the Juno-106 (FM-106's 128), "JP" the JP-8000 (M-vance's 64).
gen_sy_tables.py builds OW_LIST from it; tools/trim_banks.py keeps only these programs, in this order, with the changes:
  oct   octaves (P6: both oscillators; JU: RANGE 16' / 8' / 4'; JP: OSC SHIFT)
  sub   a sub-oscillator an octave down, 0..127 (P6: EXTRAS 2 SUB; JU: SUB; JP: OSC2 as a square an octave down)
  e     {k: v}: EDIT value k (P_E0 + k) set to v
  db    a level of our own on top of the measured balance (tools/library_gain.json, tools/level_library.py)
  g     {k: v}: FMini-1 patch byte k (FG_* order: ranges, waves, tunings, levels, switches, KBD, detunes) set to v
  x     {k: v}: the engine's EXT value k set to v (P6: P600_EXT flattened in p6_in_key's order, fenv 0-3 .. unison 18 ..
        detune 21, after the key check; JU: JUNO_EXT; JP: JP_EXT) (Dec 17)
  env   [ATK, DEC, SUS, REL] of our own (the host's law: ms = 10000 ** (v / 127)); fx [DIST, CHORUS, DELAY, REVERB]
"FM" is FMini-1 (its 200 factory patches; Dec 6). "DR" / "EN" were Caravel's DRONE and ENSEMB (out
Dec 7); banks kept whole are named as their factory program (the name is the key of its level). "F6" is FM6 with Off
World's eight patches (tools/gen_fm6_patches.py OW_PATCHES: v1's FM favourites rebuilt), by SLOT, kept whole too.
"MD" is MONO (MONODRONE's drones, eng_mono.c) and "OB" OBERVAVE (OberVave's voice, tools/gen_obv_lib.py; Dec 7), by
place, kept whole.

v2 (Dec 6, the user's notes on v1, "Synth Sounds Feedback"): SYNTH 2 is gone; what was liked stays, what was not is
replaced from the three engines' banks; every bass gets a sub-oscillator and its octave set for a bass's bottom. The
picks are chosen by role from the factory banks and measured, not yet heard: the user's ears decide.

v3 (Dec 17, the user's listening sheet, fm1-sk/docs/listening-sheet): 121 kept; the 38 FIX notes reworked here (and in
gen_obv_lib.py, gen_fm6_patches.py, eng_mono.c HOWL); cut: SQUELCH, NIGHT WIND, FUZZ GUITAR, SUB FOUR, GEIGER, GRINDER,
METAL III, NOISY STUFF; HARSH rebuilt (RUST, SHRAPNEL, SCRAPE, MACHINE on OBERVAVE); the pretty PSYCHO CHOIR is SILK CHOIR
and PSYCHO CHOIR a new, unsettled one; DIRTY HOLE is RAW NERVE. The levels are balanced last, for the whole library.

v4 (Dec 17, round 3, the user's second listening: "basses all sound very very good"; to 200, few basses): cut STAR LEAD,
the new PSYCHO CHOIR, VOCAL HARM, HOWL, SHRAPNEL (-> SKIN SHRIEK), JP HOOK; POWERSYNTH -> POWER BRASS; EBM SEQ apart
from ROUND BASS; 41 new, mostly the engines' own factory programs picked by role and measured (clean onset, in tune):
3 basses, 5 leads, 5 anthems, 3 pads, 3 stabs, 4 plucks, 6 choirs (4 on MONO's choir), 2 dream, 6 harsh, 4 drones.
"""

LIBRARY = [
    ["DRIVE", [
        ("FM", 1, "LADDER BASS"), ("FM", 30, "MINI BASS"), ("FM", 35, "SEQ BASS", {"g": {2: 1, 5: 3, 10: 110}, "e": {0: 55, 1: 40}, "env": [0, 75, 60, 50]}), ("FM", 137, "TUBE BASS"),
        ("P6", 37, "CUT BASS", {"sub": 100, "e": {4: 46, 7: 70}, "x": {0: 0, 1: 70, 2: 30, 3: 60}}), ("P6", 144, "YAZ BASS", {"sub": 100}),
        ("P6", 140, "ATTACK BASS", {"sub": 80}), ("P6", 141, "ROUND BASS", {"sub": 70, "e": {0: 1, 2: 2, 3: 12, 4: 56, 5: 12, 6: 40, 7: 55},
                                         "x": {0: 0, 1: 60, 2: 40, 3: 60, 7: 0, 8: 0, 9: 0, 10: 0},
                                         "env": [0, 80, 110, 40]}),
        ("JU", 31, "JUNO BASS", {"sub": 110}), ("JU", 87, "BASS PLUCK", {"sub": 100}),
        ("JP", 56, "JP PULSE", {"sub": 90}), ("JP", 58, "JP DRIVE", {"sub": 80}),
        ("P6", 208, "EBM SEQ", {"sub": 70, "e": {0: 4, 2: 4, 4: 64, 5: 34, 7: 72}, "x": {1: 34, 2: 0, 4: 44, 5: 30, 6: 8},
                                "env": [0, 72, 40, 40], "fx": [35, 0, 0, 8]}),
        ("P6", 228, "ACID SEQ", {"sub": 30, "e": {4: 30, 5: 80, 7: 95}, "x": {0: 0, 1: 58, 2: 0, 3: 50, 17: 30},
                                 "env": [10, 90, 100, 40], "fx": [45, 0, 25, 8]}), ("OB", 0, "OB BASS")]],
    ["DIRTY", [
        # FUZZ WALL (v1's, SYNTH 2: the user's favourite bass) rebuilt on FMini-1 from its recipe: two saws -9 / +9 cents
        # and a third, 16', into the ladder at ~1 kHz with emphasis (v1's body), a quick contour, drive and chorus; matched
        # to v1's render: 2.9 dB a harmonic on average over the first 12 (tools: the session's cmp)
        ("FM", 38, "FUZZ WALL", {"g": {0: 2, 1: 2, 2: 2, 3: 2, 4: 2, 5: 2, 8: 110, 9: 110, 10: 100, 12: 7, 16: 30,
                                       18: 9, 19: 0, 20: 9, 21: 8},
                                 "e": {0: 88, 1: 45, 2: 45, 3: 15, 4: 79, 5: 64}, "env": [19, 88, 102, 69],
                                 "fx": [60, 38, 0, 10]}),
        # INDUSTRIAL GRIT and RASP (v1's, SYNTH 2, liked) rebuilt on FMini-1 from their recipes
        # (Dec 17: "too horn honky and thin": a second saw an octave under, detuned, more noise, less emphasis, more drive)
        ("FM", 30, "INDUSTRIAL GRIT", {"g": {0: 2, 1: 1, 2: 2, 6: 64, 7: 64, 13: 0, 17: 0, 18: 14, 19: 0, 20: 0, 21: 0, 3: 2, 4: 2, 8: 120, 9: 110, 10: 0, 11: 45, 12: 11, 16: 30},
                                       "e": {0: 58, 1: 40, 2: 35, 3: 15, 4: 66, 5: 45}, "env": [12, 79, 76, 60],
                                       "fx": [100, 0, 0, 6]}),
        ("FM", 30, "RASP", {"g": {0: 2, 1: 2, 2: 2, 6: 64, 7: 64, 13: 0, 17: 0, 18: 0, 19: 0, 20: 0, 21: 0, 0: 1, 1: 3, 3: 2, 4: 2, 8: 100, 9: 100, 10: 0, 11: 0, 12: 3, 16: 30},
                            "e": {0: 78, 1: 50, 2: 28, 3: 15, 4: 69, 5: 64}, "env": [12, 83, 89, 60],
                            "fx": [70, 0, 0, 6]}),
        ("FM", 19, "MOOG GROWL", {"g": {2: 2, 10: 100}, "e": {0: 52, 1: 72, 6: 95}, "fx": [90, 30, 30, 10]}), ("FM", 38, "FUZZ MOOG"),
        ("P6", 221, "BITE", {"sub": 80}), ("JP", 57, "JP GROWL", {"sub": 100}), ("P6", 143, "FUNK GRIT", {"sub": 80}),
        ("P6", 220, "KICK BASS", {"sub": 110, "e": {1: 36, 4: 80, 7: 50}, "x": {0: 0, 1: 60, 2: 20, 3: 57}}), ("P6", 201, "LOFI SAW", {"sub": 80}),
        ("OB", 2, "XMOD GROWL")]],
    ["MELODIC", [
        # HOOK BASS (v1's, SYNTH 2, "sounds great") on JUNO: pulse ~25 % and saw, a heavy chorus (the Juno's own sound)
        ("JU", 111, "HOOK BASS", {"e": {0: 2, 1: 58, 2: 0, 3: 0, 4: 100, 5: 40, 6: 20, 7: 1}, "env": [0, 60, 89, 30],
                                  "fx": [0, 115, 25, 15]}),
        ("FM", 39, "WONDER BASS"),
        ("JU", 111, "OW BASS", {"sub": 110, "e": {4: 88, 5: 50}, "env": [0, 70, 100, 30]}), ("JU", 114, "MEOW BASS", {"sub": 90}),
        ("P6", 146, "PICK BASS", {"sub": 70}), ("JU", 30, "CHORUS BASS", {"sub": 80, "e": {4: 46}}),
        # (Dec 17, round 3: toward 200)
        ("JU", 83, "HIGH BASS", {"oct": 1, "sub": 40}), ("FM", 139, "WARM PLUCK"), ("P6", 254, "RING BASS", {"sub": 60})]],
    ["SUB", [
        ("FM", 32, "MOOG SUB"), ("FM", 36, "MOOG REESE", {"g": {18: 28, 20: 20, 21: 8, 2: 1, 5: 3, 10: 90}, "e": {0: 50}, "fx": [80, 60, 0, 0]}),
        ("JP", 63, "JP SUB", {"sub": 127, "oct": -1}), ("JU", 36, "JUNO SUB", {"sub": 110, "oct": -1, "e": {4: 52, 6: 25}, "env": [0, 70, 110, 30]}),
        ("P6", 148, "DEEP SQUARE", {"sub": 127, "oct": -1}), ("P6", 200, "SUB TWO", {"sub": 127, "oct": -1}),
        ("P6", 242, "WOBBLE BASS", {"sub": 110})]],
    ["LEAD", [
        ("FM", 11, "COLD LEAD"), ("FM", 108, "MONO SYNC"), ("FM", 114, "BIG HOOK", {"g": {0: 3, 1: 4, 2: 2, 3: 4, 4: 4, 5: 3, 10: 90}, "e": {0: 64, 1: 45}}),
        ("P6", 7, "MINI LEAD"), ("P6", 17, "SYNC LEAD", {"e": {4: 90, 5: 10, 7: 20}, "x": {0: 0, 1: 80, 2: 40, 3: 60, 8: 90}}),
        ("P6", 26, "SYNC II", {"env": [22, 70, 75, 72], "x": {0: 12}}), ("JU", 32, "JUNO LEAD"),
        ("JU", 33, "JUNO LEAD II"), ("JU", 34, "JUNO LEAD III"), ("JP", 12, "JP LEAD"), ("JP", 20, "SKY LEAD"),
        ("JP", 25, "SQUARE LEAD"), ("P6", 127, "MOOG LEAD", {"e": {4: 60, 5: 60, 7: 40}, "x": {2: 70, 18: 1, 21: 10}}), ("OB", 3, "SYNC SWEEP"), ("OB", 4, "OB SOLO"),
        # (Dec 17, round 3: toward 200)
        ("FM", 23, "NEON SOLO"), ("FM", 122, "HONEY LEAD"), ("P6", 129, "MELODY")]],
    ["ANTHEM", [
        ("JP", 17, "FUTURE ANTHEM"), ("JP", 24, "CITY LIGHTS"), ("JP", 32, "STARLIGHT", {"x": {4: 0, 5: 70, 6: 30, 7: 60}, "e": {4: 55, 5: 60, 6: 110},
                                "env": [3, 80, 55, 85], "fx": [0, 30, 60, 45]}), ("JP", 13, "SKYLINE"),
        ("JP", 31, "HYMN SAW", {"x": {1: -12}, "e": {4: 70, 6: 40}, "env": [75, 90, 127, 95], "fx": [0, 40, 20, 70]}),
        ("P6", 227, "JP UNISON", {"e": {4: 100, 5: 15, 7: 30}, "x": {0: 0, 1: 80, 2: 90, 3: 76, 6: 10, 11: 2, 18: 1, 21: 12},
                                  "env": [10, 95, 127, 60]}), ("P6", 250, "UNI MONSTER"), ("OB", 5, "OB UNISON"),
        # (Dec 17, round 3: toward 200)
        ("JP", 18, "SKYWARD"), ("JP", 30, "NIGHT ANTHEM"), ("JP", 36, "HORIZON"), ("FM", 22, "MEGA LEAD"), ("P6", 97, "FIFTHS LEAD")]],
    ["HARD LEAD", [
        ("F6", 1, "FM SCREAM"),
        ("FM", 115, "ANGRY BUZZ", {"g": {0: 3, 1: 3, 2: 3, 3: 2, 4: 2, 5: 2, 18: 12, 20: 10, 21: 8}, "e": {0: 90, 1: 70, 2: 60},
                                   "fx": [127, 0, 25, 20]}), ("FM", 18, "MOOG FUZZ"),
        ("P6", 211, "BITTEN"), ("JP", 23, "JP RAW"), ("JP", 29, "JP BITE"),
        ("P6", 224, "RAW NERVE"), ("OB", 6, "OB SCREAM"),
        # (Dec 17, round 3: toward 200)
        ("FM", 110, "OVERDRIVE"), ("P6", 47, "RAZOR")]],
    ["PAD", [
        ("JU", 47, "SYNTH PAD"), ("JU", 64, "STRING MACHINE"), ("JU", 21, "STRINGS III"), ("JU", 90, "DARK ENSEMBLE"),
        ("JU", 101, "ETHEREAL"), ("JU", 120, "LOW STRINGS"), ("JU", 94, "PHASE ENSEMBLE"), ("JP", 40, "SUPERSAW PAD"),
        ("JP", 42, "JP SWELL"), ("JP", 46, "JP HALO"), ("JP", 54, "JP STRINGS"), ("JP", 45, "WALL OF SYNTH"),
        ("JP", 48, "JP DUSK"), ("P6", 119, "BLADE RUNNER"), ("P6", 194, "RETRO PAD"), ("P6", 115, "FOREVER 80S"),
        ("P6", 126, "PW PAD", {"x": {18: 0}}),   # (Dec 17: it was a unison: one note at a time)
        # (Dec 7) OBERVAVE: OberVave's voice with Off World's programs (tools/gen_obv_lib.py), kept whole ("OB", place)
        ("OB", 7, "OB STRINGS"), ("OB", 8, "HOLLOW PAD"), ("OB", 9, "DARK SWEEP"), ("OB", 10, "NEON PAD"),
        # (Dec 17, round 3: toward 200)
        ("P6", 118, "NIGHT DRIVE"), ("FM", 40, "ENSEMBLE"), ("JP", 52, "CITY PAD")]],
    ["STABS", [
        ("P6", 1, "DARK BRASS"), ("FM", 156, "POWER BRASS"), ("P6", 206, "MAJMIN STAB"), ("P6", 178, "SOFT STAB"),
        ("JU", 0, "JUNO BRASS"), ("JU", 26, "BRASS ENSEMBLE"), ("JU", 80, "BRASS II"), ("JP", 11, "JP STAB"),
        ("P6", 177, "NOISY STAB"), ("OB", 11, "OB BRASS"), ("OB", 12, "SYNC BRASS"), ("OB", 13, "MIDNIGHT STAB"),
        # (Dec 17, round 3: toward 200)
        ("FM", 153, "DELAY STAB", {"fx": [0, 20, 70, 30]}), ("FM", 54, "COLD STAB"), ("P6", 205, "IRON STAB")]],
    ["PLUCKS", [
        ("F6", 7, "BELL"),
        # SPIDER ARP (v1's, SYNTH 2, "works") on FMini-1: a narrow pulse, high emphasis, a snapping contour
        ("FM", 2, "SPIDER ARP", {"g": {0: 2, 1: 2, 2: 2, 6: 64, 7: 64, 13: 0, 17: 0, 18: 0, 19: 0, 20: 0, 21: 0, 0: 3, 1: 4, 3: 5, 4: 5, 8: 110, 9: 40, 10: 0, 11: 0, 12: 3, 16: 60},
                                 "e": {0: 60, 1: 60, 2: 40, 3: 15, 4: 58, 5: 0}, "env": [0, 69, 0, 63],
                                 "fx": [0, 0, 50, 32]}),
        ("JP", 0, "JP PLUCK"), ("JP", 1, "JP PLUCK II"), ("JP", 2, "JP PLUCK III"), ("JP", 4, "JP PLUCK IV"),
        ("JP", 38, "JP ARP"), ("JU", 49, "PLUCK SWEEP"), ("JU", 75, "BRIGHT PLUCK"), ("JU", 29, "DARK PLUCK"),
        ("P6", 246, "ARP PULSE"), ("P6", 243, "HARP PLUCK"), ("OB", 14, "OB PLUCK"),
        # (Dec 17, round 3: toward 200)
        ("FM", 14, "DRIVE ARP"), ("FM", 87, "GHOST SEQ"), ("JP", 7, "SILVER PLUCK"), ("FM", 102, "GLASS ARP")]],
    ["CHOIR", [
        ("MD", 7, "DEAD CHOIR"), ("MD", 8, "AH CHOIR"), ("JU", 6, "JUNO CHOIR"), ("P6", 162, "VOX HUMANA"), ("P6", 46, "ANGELIC"), 
        ("P6", 191, "SILK CHOIR"), ("P6", 164, "VOICE"), ("OB", 15, "AIR CHOIR"),
        # (Dec 17, round 3: toward 200)
        ("MD", 12, "OH CHOIR"), ("MD", 13, "MONK CHANT"), ("MD", 14, "BREATH CHOIR"), ("MD", 15, "EH CHOIR"), ("FM", 145, "SOFT CHOIR"), ("FM", 181, "GHOST CHOIR")]],
    ["DREAM", [
        ("F6", 2, "SMOKE EP"), ("F6", 3, "COLD EP"), ("F6", 4, "MUSIC BOX"), ("F6", 5, "FROST PAD"), ("F6", 6, "TINE EP"),
        ("JU", 8, "DREAM ORGAN"), ("JU", 104, "TREMOLO EP"), ("JU", 66, "CHORUS VIBE"), ("P6", 30, "ORG CHORUS"),
        ("P6", 101, "CHORUS EP"), ("P6", 73, "HARMONIUM"), ("P6", 109, "PIANET"), ("P6", 181, "SNOW BELL"),
        ("P6", 180, "CRYSTAL"),
        # (Dec 17, round 3: toward 200)
        ("FM", 176, "TAPE STRINGS"), ("FM", 79, "DUSK ORGAN")]],
    ["HARSH", [
        ("OB", 1, "RUST"), ("OB", 17, "SKIN SHRIEK"), ("OB", 18, "SCRAPE"), ("OB", 19, "MACHINE"),
        ("MD", 9, "SHORTWAVE"), ("MD", 11, "CHAOS ENGINE"), ("P6", 89, "NOISE SCREAM"), ("P6", 235, "METAL PLATE"),
        # (Dec 17, round 3: toward 200)
        ("MD", 18, "RADIO STATIC"), ("MD", 19, "MACHINE RATTLE"), ("MD", 20, "IRON SCRAPE"), ("P6", 251, "HOOVER"), ("FM", 116, "CRUNCH"), ("P6", 59, "OBNOXIOUS")]],
    ["DRONE", [
        # (Dec 7) MONO: MONODRONE's drone engines with Off World's presets (eng_mono.c), kept whole ("MD", place)
        ("MD", 0, "DRONE HIVE"), ("MD", 1, "SWARM WALL"), ("MD", 2, "ROT ORGAN"),
        ("MD", 5, "MAINS HUM"), ("MD", 6, "BOWED IRON"),
        ("FM", 86, "IRON DRONE"),
        ("P6", 239, "DRONE FIFTHS"), ("P6", 240, "SLOW SWEEP"), ("P6", 249, "CHIME PAD"), ("P6", 60, "CATHEDRAL", {"sub": 40, "e": {4: 80, 6: 64}, "x": {4: 64, 5: 50, 6: 8}}),
        ("P6", 248, "BOWED METAL"), ("JP", 51, "JP VAPOR"), ("OB", 16, "SPACE DRONE"),
        # (Dec 17, round 3: toward 200)
        ("MD", 16, "DEEP HIVE"), ("MD", 17, "SLOW SWARM"), ("FM", 80, "DARK DRONE"), ("FM", 159, "BRASS DRONE")]],
]
