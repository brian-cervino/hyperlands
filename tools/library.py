"""FM-1 SK (Dec 3): Off World's sound library (fm1-sk/docs/FM-1 Sound Library Plan.md): PRESETS' categories, each
its sounds in order. A sound is a SYNTH 2 sound by name ("CRYPT CHOIR"), or a factory program of another engine as
(engine, its index in that engine's full bank, our name): "P6" the Prophet-600 (Guru-600's 255), "JU" the Juno-106
(FM-106's 128), "JP" the JP-8000 (M-vance's 64). gen_sy_tables.py builds OW_LIST from it; the banks keep only the
programs named here (tools/trim_banks.py), in this order.

The picks from the new engines are starting points chosen by role (the factory names and settings, rendered and
measured, not yet heard): the user's ears on the FM-1 decide what stays. SYNTH 2 keeps its drones, choirs, noises and
the keepers of v6.3 (NIGHT DRIVE, WALL OF SYNTH, JUNO PAD, NEON LEAD, CRYSTAL ARP, CRYPT CHOIR, the drones)."""

LIBRARY = [
    ["DRIVE", [
        ("P6", 37, "CUT BASS"), ("P6", 144, "YAZ BASS"), ("P6", 140, "ATTACK BASS"), ("JU", 31, "JUNO BASS"),
        ("JU", 87, "BASS PLUCK"), ("JP", 56, "JP PULSE"), ("JP", 58, "JP DRIVE"), "ANALOG DRIVE", "EBM PULSE",
        "ROLLING SAW", "COLD SEQ", ("P6", 228, "ACID SEQ"), "ACID LINE"]],
    ["DIRTY", [
        ("P6", 207, "DAMAGE"), ("P6", 221, "BITE"), ("P6", 254, "RING BASS"), ("JP", 57, "JP GROWL"),
        "FUZZ WALL", "EBM GRIND", "INDUSTRIAL GRIT", "RASP", "TAPE DRIVE"]],
    ["MELODIC", [
        ("JU", 111, "OW BASS"), ("JU", 114, "MEOW BASS"), ("P6", 27, "FULL BASS"), ("P6", 57, "NASAL BASS"),
        ("JP", 62, "JP HOOK"), "HOOK BASS", "PICK BASS", "CHORUS BASS", "GOTH BASS"]],
    ["SUB", [
        ("P6", 148, "DEEP SQUARE"), ("P6", 203, "SUB FOUR"), ("JP", 63, "JP SUB"), ("JU", 36, "JUNO SUB"),
        ("P6", 242, "WOBBLE BASS"), "REESE", "SUB WEIGHT", "NIGHT REESE", "HOLLOW SUB"]],
    ["LEAD", [
        "NEON LEAD", ("P6", 7, "MINI LEAD"), ("P6", 17, "SYNC LEAD"), ("P6", 26, "SYNC II"), ("JU", 32, "JUNO LEAD"),
        ("JU", 33, "JUNO LEAD II"), ("JP", 12, "JP LEAD"), ("JP", 20, "SKY LEAD"), ("JP", 27, "MONO SAW"),
        ("P6", 241, "TRILL LEAD"), "ICE LEAD", "HOLLOW FLUTE"]],
    ["ANTHEM", [
        ("JP", 17, "FUTURE ANTHEM"), ("JP", 24, "CITY LIGHTS"), ("JP", 32, "STARLIGHT"), ("JP", 13, "SKYLINE"),
        ("P6", 227, "JP UNISON"), ("P6", 97, "FIFTHS LEAD"), ("P6", 250, "UNI MONSTER"), "STAR LEAD", "VOX ANTHEM"]],
    ["HARD LEAD", [
        ("P6", 232, "SYNC SCREAM"), ("P6", 39, "SCREAMIN"), ("P6", 59, "OBNOXIOUS"), ("JP", 22, "JP SCREAM"),
        "FUZZ LEAD", "STEEL LEAD", "SCREECH", "BUZZ LEAD", "FM SCREAM"]],
    ["PAD", [
        "JUNO PAD", "WALL OF SYNTH", "NIGHT DRIVE", ("JU", 47, "SYNTH PAD"), ("JU", 64, "STRING MACHINE"),
        ("JU", 4, "MOVING STRINGS"), ("JU", 90, "DARK ENSEMBLE"), ("JU", 101, "ETHEREAL"), ("JU", 120, "LOW STRINGS"),
        ("JP", 40, "SUPERSAW PAD"), ("JP", 42, "JP SWELL"), ("JP", 46, "JP HALO"), ("JP", 54, "JP STRINGS"),
        ("P6", 118, "NIGHT DRIVE II"), ("P6", 119, "BLADE RUNNER"), ("P6", 194, "RETRO PAD"), ("P6", 115, "FOREVER 80S")]],
    ["STABS", [
        ("P6", 1, "DARK BRASS"), ("P6", 6, "POWERSYNTH"), ("P6", 206, "MAJMIN STAB"), ("P6", 178, "SOFT STAB"),
        ("JU", 0, "JUNO BRASS"), ("JU", 26, "BRASS ENSEMBLE"), ("JP", 11, "JP STAB"), "STAB CLAV", "ORGAN STAB",
        "BELL STAB"]],
    ["PLUCKS", [
        "CRYSTAL ARP", ("JP", 0, "JP PLUCK"), ("JP", 1, "JP PLUCK II"), ("JP", 38, "JP ARP"), ("JU", 49, "PLUCK SWEEP"),
        ("JU", 75, "BRIGHT PLUCK"), ("JU", 29, "DARK PLUCK"), ("P6", 246, "ARP PULSE"), ("P6", 54, "HI PLUCKY"),
        "SPIDER ARP", "GLASS MALLET", "WIRE PLUCK", "GLASS BELL"]],
    ["CHOIR", [
        "CRYPT CHOIR", "OH CHOIR", "SYNTH CHOIR", "GHOST CHOIR", "ANGEL AAH", "MONK", "CHANT", "SPECTRE", "WHISPER",
        "HOLLOW VOX", ("JU", 6, "JUNO CHOIR"), ("P6", 162, "VOX HUMANA"), ("P6", 46, "ANGELIC")]],
    ["DREAM", [
        ("JU", 8, "DREAM ORGAN"), ("JU", 10, "COMBO ORGAN"), ("JU", 104, "TREMOLO EP"), ("P6", 30, "ORG CHORUS"),
        ("P6", 101, "CHORUS EP"), ("P6", 73, "HARMONIUM"), "SMOKE EP", "COLD EP", "CRYPT ORGAN", "CHAPEL ORGAN",
        "MUSIC BOX", "FROST PAD"]],
    ["HARSH", [
        "GRINDER ORGAN", "ROBOT VOX", "RING LEAD", "METAL SHRIEK", "STATIC BURST", "RUST", "CHAINS", "FACTORY",
        "RADIO GHOST", "SHORTWAVE", ("P6", 89, "NOISE SCREAM"), ("P6", 235, "METAL PLATE"), ("JU", 59, "DUST STORM")]],
    ["DRONE", [
        "DEEP DRONE", "GLASS DRONE", "DUST CHOIR", "RING HAZE", "SHIMMER PAD", "FIFTH DRONE", "VOID", "ORGAN DRONE",
        "WITCH CHOIR", "BOWED METAL", "HURDY DRONE", "SINGING BOWL", "RITUAL WIND", "TIDE", "THUNDER", "BELL TOLL",
        ("P6", 239, "DRONE FIFTHS"), ("P6", 190, "COLD WIND"), ("JU", 63, "CAVERNS"), ("JU", 103, "BLIZZARD")]],
]
