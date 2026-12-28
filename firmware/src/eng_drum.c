/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* DRUM: a drum kit of 8 lanes (drum_voice.c, Felucca's own): KICK, SNARE, CLAP, HAT CL, HAT OP, TOM, RIM,
 * BELL. Before 1.0 it was PHYS's MODEL DRUM; projects and user presets saved then load as this engine
 * (drum_from_phys in core.h).
 *
 * Keys and notes: the keys play the General MIDI drum map with the kick on the first C (C KICK, C# RIM,
 * D SNARE, D# CLAP, F# HAT CL, A# HAT OP, F G A B C D TOMS, C# CYM, G# BELL; OCT -/+ move it), and a note
 * plays its GM drum (35..81: kicks, snares, toms, hats, cymbals, bells, congas, claves; other notes as
 * their octave of 36..47), so GM patterns and MIDI parts play as they did on SAMPLE PERC (retired: its sounds
 * load as this engine, core.h drum_from_perc).
 *
 * Parameters: KIT the kit: STD (Felucca's own: TOM RIM BELL on lanes 6..8, other GM notes their congas, claves,
 * cymbals) or a model kit (80 10 66 55 77, 1.5.6 DEEP TIGHT PERC: every lane that kit's own piece, drum_voice.c DV_KIT; KICK does not
 * apply). Its stored values 1..3 were HAND CYM H+CYM (STD with CONGA CLAVE / CYM on lanes 6..8) until 1.0.4: they
 * play 66 10 77 now (DK_PLAYS), and whatever stores them lands there (params.c enum_orig, param_fit: the knob
 * steps over them, the editor's SET, projects, user presets, motion). KICK the kick (PUNCH, ROUND). TUNE (64: as
 * designed, +-12 semitones), TONE, DECY and SNAP (each lane's extra: the kick's drive, the snare's snappiness,
 * the clap's spread, the hats' noise, the toms' bend, the rim's drive, the bell's strike) move every lane from its designed value. ACC
 * is the accent at full velocity (velocity scales it), DRV a soft clip on every hit (x1..x4, level kept).
 * Each lane has its LEVEL (P_LN0..P_LN7, EDIT > LANES / LANES 2, #97: square law, 100 % the kit as designed, the
 * default, so every older sound plays as it did), on the voice amplitude after the knee (a quieter lane is cleaner).
 * A hit keeps the drum and the variant it was struck with; the knobs move it while it rings.
 *
 * Polyphony: a lane per drum and part, mono: a hit reuses its lane's voice even at another pitch, the 8 lanes ring
 * together. A sounding voice plays one lane (s[0]); the lane remembers its voice (owner), and a voice
 * whose lane was struck again by another voice, or has rung out (-84 dB), ends itself (drum_amp). The
 * voices come from the shared budget (voice.c), up to 8 per part. A closed hat chokes the open one.
 *
 * What applies (engine_t.oneshot): the hit is the envelope. VOICE (always POLY), GLIDE, the ADSR, ENV DEST,
 * LFO DEST PIT / FLT / SHP, the global TUNE and the matrix's PITCH CUT SHP do nothing; LEVEL, PAN, the
 * sends, DIST, the SLICER, LFO DEST AMP, velocity, the matrix's AMP and its E1..E8 (the knobs, per
 * block) do. A released key does not end a hit.
 *
 * State: 8 lanes per part in the part's engine memory (engines.c eng_mem; drum_kit_of: the parameters, coefficients, voice and metal
 * source of each lane). */
#include "drum_voice.c"

/* 1.5.6 (Discussion #216): DEEP TIGHT PERC (9..11), kits put together from the five's pieces (drum_voice.c DV_KIT),
 * appended. Firmware before 1.5.6 clamps 9..11 to 8 (77) when it loads them (param_fit) */
enum { DK_STD, DK_HAND, DK_CYM, DK_HCYM, DK_80, DK_10, DK_66, DK_55, DK_77, DK_DEEP, DK_TIGHT, DK_PERC, DK_SK1,
       DK_SK1C, DK_A80, DK_R78, DK_E09, DK_N84, DK_COLD, DK_GLITCH, DK_MICRO, DK_IND, DK_ACOU,
       DK_BODY, DK_ITALO, DK_WITCH, DK_COUNT };   /* (stored values; FM-1 SK: SK-ONE, SK-ONE CRUNCH and the prototype's kits appended) */
/* the kit a stored KIT value plays: HAND CYM H+CYM (retired after 1.0.4) -> 66 (a conga on TOM), 10 (a cymbal on
 * BELL), 77 (claves on RIM, a cymbal on BELL) */
static const uint8_t DK_PLAYS[DK_COUNT] = {DK_STD, DK_66, DK_10, DK_77, DK_80, DK_10, DK_66, DK_55, DK_77, DK_DEEP,
                                           DK_TIGHT, DK_PERC, DK_SK1, DK_SK1, DK_A80, DK_R78, DK_E09, DK_N84, DK_COLD,
                                           DK_GLITCH, DK_MICRO, DK_IND, DK_ACOU, DK_BODY, DK_ITALO, DK_WITCH};   /* (FM-1 SK: 13, SK-ONE CRUNCH,
                                                          * retired Nov 26: plays SK-ONE, the knob steps over it) */
static uint32_t drum_kit_plays(int32_t v) { return DK_PLAYS[clamp(v, 0, DK_COUNT - 1)]; }
/* the model kits' pieces where a lane plays another than its own (the lane's name): 1 TOM -> CONGA, 2 RIM -> CLAVE,
 * 4 BELL -> CYM */
static const uint8_t DK_SWAP[DV_NKIT] = {0, 4, 1, 0, 2 | 4, 4, 0, 1 | 2};
static const uint8_t DV_TYPE_LANE[DVT_COUNT] = {
    DV_KICK, DV_KICK, DV_SNARE, DV_CLAP, DV_HATC, DV_HATO, DV_TOM, DV_TOM, DV_RIM, DV_RIM, DV_BELL, DV_BELL,
};

typedef struct {
    dv_param_t key;              /* the parameters the coefficients were set up with */
    dv_coef_t c;
    dv_voice_t v;
    uint8_t owner;               /* the voice playing the lane: index + 1, 0 = none */
    uint8_t role;                /* the drum struck (DVT_*) */
    int8_t st;                   /* its semitones from the designed pitch (the GM map) */
    uint8_t pad;
} drum_lane_t;

/* (Hyperlands, Dec 17, the user: "hi hats and cymbals all sound the same"; a crash cut by the ride, a tom fill choking
 * itself) the part's voices ring on 10 lanes: the 8 (the grid's, the kits' tables) and two more, a second cymbal (CRASH,
 * CHINA, SPLASH, CRASH 2: the ride rings on under them) and a second tom (the low ones: a fill rings). The two borrow
 * their partner's LEVEL, mute and per-drum TUNE / DECAY / TONE (DK_PAR), so songs and the grid are as they were */
#if FM1SK_UI
#define DK_NL 12u
#define DV_CYM2 8u
#define DV_TOM2 9u
#define DV_RIM2 10u     /* (Dec 27) RIM and CLAVE (keys 25, 24), and COWBELL (26), on the kits that have their own: they ring */
#define DV_COW 11u      /* beside the hi tom and the cymbal. All three borrow RIM's (the hi tom's) LEVEL, mute and TUNE */
#else
#define DK_NL DV_NLANE
#endif
static uint32_t dk_par(uint32_t l) { return l == 8u ? DV_BELL : l == 9u ? DV_TOM : l >= 10u ? DV_RIM : l % DV_NLANE; }
#if OW_LEAN_MEM
/* (Hyperlands, Dec 16) the room lines apart, so a part's engine memory is not sized for one. (Dec 27: a line a part. One
 * for all until 1.1.2: two drum tracks whose snares, claps or stutters use it wrote into each other's echo, and on two
 * cores at the same moment) */
static int16_t kv_room_line[NPART][KV_ROOMN] __attribute__((section(".pool")));
ENG_MEM_FITS("DRUM", sizeof(drum_lane_t) * DK_NL);
#else
ENG_MEM_FITS("DRUM", sizeof(drum_lane_t) * DK_NL + KV_ROOMN * sizeof(int16_t));
#endif   /* (FM-1 SK: the room line after the
                                                          * lanes, kv_voice.c) */
/* 1.4.1: each part's lanes muted (bit l: lane l), the EDIT layer's black keys 1..8 (ui_layer.c EQA_DRUM): a channel
 * mute. The lane plays on as always (hits, keys, MIDI: its voice, the CPU, the choke) and drum_render drops its output,
 * so unmuted it sounds as if it never was. Performance state: not saved, not recorded, no undo; a sound load into the
 * track (ui.c load_begin) and a project load (project_restore_runtime) clear it, power-off too */
static uint8_t drum_mute[NPART];

/* 1..3 named as the kit they play: aliases, never shown or offered (EDITOR_PROTOCOL.md: retired values) */
static const char *const N_DRUM_KIT[] = {"STD", "66", "10", "77", "80", "10", "66", "55", "77", "DEEP", "TIGHT", "PERC",
                                         "SK-ONE", "SK-ONE", "ANALOG", "RHYTHM", "ELECTRO", "NEON", "COLD", "GLITCH",
                                         "MICRO", "INDUS", "ACOUS", "BODY", "ITALO", "WITCH"};
static const char *const N_DRUM_KICK[] = {"PUNCH", "ROUND"};

/* General MIDI notes 35..81 -> the drum (DVT_*; DVT_PUNCH: the kick KICK picks) and semitones from its
 * designed pitch */
static const int8_t DRUM_GM[47][2] = {
    {DVT_PUNCH, -2}, {DVT_PUNCH, 0}, {DVT_RIM, 0}, {DVT_SNARE, 0}, {DVT_CLAP, 0}, {DVT_SNARE, 2},     /* 35 */
    {DVT_TOM, -7}, {DVT_HATC, 0}, {DVT_TOM, -4}, {DVT_HATC, -2}, {DVT_TOM, 0}, {DVT_HATO, 0},         /* 41 */
    {DVT_TOM, 3}, {DVT_TOM, 5}, {DVT_CYM, 0}, {DVT_TOM, 8}, {DVT_CYM, -3}, {DVT_CYM, 2},              /* 47 */
    {DVT_BELL, 5}, {DVT_HATC, 5}, {DVT_CYM, 4}, {DVT_BELL, 0}, {DVT_CYM, 1}, {DVT_CLAVE, -12},        /* 53 */
    {DVT_CYM, -2}, {DVT_CONGA, 5}, {DVT_CONGA, 2}, {DVT_CONGA, 0}, {DVT_CONGA, 0}, {DVT_CONGA, -5},   /* 59 */
    {DVT_TOM, 10}, {DVT_TOM, 7}, {DVT_BELL, 7}, {DVT_BELL, 3}, {DVT_HATC, 3}, {DVT_HATC, 7},          /* 65 */
    {DVT_CLAVE, 7}, {DVT_CLAVE, 5}, {DVT_HATC, -4}, {DVT_HATC, -6}, {DVT_CLAVE, 0}, {DVT_CLAVE, -4},  /* 71 */
    {DVT_CLAVE, -7}, {DVT_CONGA, 7}, {DVT_CONGA, 3}, {DVT_BELL, 12}, {DVT_BELL, 12},                  /* 77 */
};
/* the drum of a note (DVT_*, or a model kit's lane: DV_KTYPE) and its semitones; KICK picks the kick; a model kit
 * plays its own piece on the note's lane */
#if FM1SK_UI
/* Hyperlands (Dec 15, the user: "more unique drum sounds in slots 9-24 that match our genres"): on SK-ONE and the
 * prototype's kits, keys 18-23 (TAMBOURINE SHAKER CONGA CRASH 2 BONGO RIDE 2's notes) play the kit's six signature hits
 * (kv_voice.c KV_XDRUM, tools/kits_ref.py EXTRA_DEFS), each at its own pitch (TUNE moves it) */
static const uint8_t OW_XNOTE[KV_NX] = {54, 70, 63, 57, 60, 59, 44, 49, 51, 53, 55, 40, 75, 76, 67};   /* (Dec 17: and the kit's own
                                                          * PEDAL HAT, CRASH, RIDE, RIDE BELL, SPLASH, SNARE 2: designed
                                                          * for the kit, not its hat, cymbal or snare at another pitch;
                                                          * Dec 27: CLAVE, RIM, COWBELL) */
typedef char ow_xnote_n[KV_NX == 15 ? 1 : -1];
/* the signature hit a note plays on the kit, or -1 (another kit, another note) */
static int32_t drum_xhit(uint32_t kit, uint32_t note)
{
    uint32_t j;
    if (kit != DK_SK1 && kit < DK_A80)
        return -1;
    for (j = 0; j < KV_NX; j++)
        if (note == OW_XNOTE[j])
            return (int32_t)j;
    return -1;
}
/* the kit's row in KV_XDRUM (SK-ONE last) */
static uint32_t drum_xkit(uint32_t kit) { return kit == DK_SK1 ? KV_NKIT : kit - DK_A80; }
/* the name of the signature hit a note plays on the track's kit (abbr: its 4 letters), or 0 */
static const char *drum_xname(const track_t *t, uint32_t note, int abbr)
{
    uint32_t kit = drum_kit_plays(t->p[P_E0]);
    int32_t j = drum_xhit(kit, note);                  /* (a drum track's: ow_ui.c's drum lanes) */
    if (j < 0)
        return 0;
    return abbr ? KV_XABBR[drum_xkit(kit)][j] : KV_XNAME[drum_xkit(kit)][j];
}
#endif
static uint32_t drum_gm(const int16_t *p, uint32_t note, int32_t *st)
{
    uint32_t n = note >= 35u && note <= 81u ? note : 36u + (note + 120u - 36u) % 12u, t = (uint32_t)DRUM_GM[n - 35u][0];
    uint32_t kit = drum_kit_plays(p[P_E0]);           /* STD, the model kits */
    *st = DRUM_GM[n - 35u][1];
#if FM1SK_UI
    if (drum_xhit(kit, note) >= 0) {                     /* (Hyperlands: the kit's signature hit, at its pitch) */
        *st = 0;
        return DV_KXTYPE(drum_xhit(kit, note));
    }
#endif
    if (kit == DK_SK1)                                   /* FM-1 SK: SK-ONE's own drum on the note's lane */
        return DV_SKTYPE(DV_TYPE_LANE[t]);
    if (kit >= DK_A80)                                   /* .. the prototype's kits' */
        return DV_KVTYPE(kit - DK_A80, DV_TYPE_LANE[t]);
    if (kit >= DK_80)
        return DV_KTYPE(kit - DK_80 + 1u, DV_TYPE_LANE[t]);
    return t == DVT_PUNCH && p[P_E6] > 0 ? DVT_ROUND : t;
}

/* ----------------------------------------------------- the grid's lanes --- */
/* A step's lane hits (step_t.hit / acc, the DRUM grid: SEQ > STEP on a DRUM track) play these GM notes, on any
 * engine: DRUM strikes its lanes, a synth plays the pitches. Each is the designed pitch of
 * its lane (st 0 in DRUM_GM) */
static const uint8_t DRUM_LANE_NOTE[NLANE] = {36, 38, 39, 42, 46, 45, 37, 56};

/* the lane a note strikes (KIT-proof: a kit plays its own piece inside the lane) */
static uint32_t drum_lane(uint32_t note)
{
    uint32_t n = note >= 35u && note <= 81u ? note : 36u + (note + 120u - 36u) % 12u;
#if FM1SK_UI
    if (note == 54u)                                     /* (Hyperlands, Dec 15: keys 18 and 19 play signature hits, not
                                                          * hats: on RIM and CLAP, so they neither cut a closed hat nor
                                                          * choke an open one) */
        return DV_RIM;
    if (note == 70u)
        return DV_CLAP;
    if (note == 67u)                                     /* (Dec 27) COWBELL: with RIM and CLAVE (76, 75), not the cymbal */
        return DV_RIM;
#endif
    return DV_TYPE_LANE[DRUM_GM[n - 35u][0]];
}
/* (Dec 17) the voice lane a note rings on: the grid's lane (drum_lane), but CRASH CHINA SPLASH CRASH 2 on the second
 * cymbal lane and the low toms on the second tom lane (DK_NL). Only striking uses it: the grid keeps its 8 */
static uint32_t drum_vlane(uint32_t note)
{
#if FM1SK_UI
    uint32_t n = note >= 35u && note <= 81u ? note : 36u + (note + 120u - 36u) % 12u;
    if (n == 49u || n == 52u || n == 55u || n == 57u)
        return DV_CYM2;
    if (n == 41u || n == 43u || n == 45u)
        return DV_TOM2;
    if (note == 75u || note == 76u)                      /* (Dec 27) */
        return DV_RIM2;
    if (note == 67u)
        return DV_COW;
#endif
    return drum_lane(note);
}

/* KIT's swaps of lanes 6..8 (1 TOM -> CONGA, 2 RIM -> CLAVE, 4 BELL -> CYM) */
static uint32_t drum_swaps(const track_t *t)
{
    uint32_t kit = drum_kit_plays(t->p[P_E0]);
    return kit >= DK_80 && kit <= DK_PERC ? DK_SWAP[kit - DK_80] : 0u;
}

/* the lane's name as the track's KIT plays it (5 characters at most) */
static const char *drum_lane_name(const track_t *t, uint32_t l)
{
    static const char *const N[NLANE] = {"KICK", "SNARE", "CLAP", "HATCL", "HATOP", "TOM", "RIM", "BELL"};
    static const char *const SK[NLANE] = {"KICK", "SNARE", "HITOM", "HATCL", "HATOP", "LOTOM", "CLAVE", "CYM"};
    uint32_t kit = drum_swaps(t);
    l &= NLANE - 1u;
    if (drum_kit_plays(t->p[P_E0]) == DK_SK1)            /* FM-1 SK */
        return SK[l];
    if (drum_kit_plays(t->p[P_E0]) >= DK_A80)
        return KV_NAME[drum_kit_plays(t->p[P_E0]) - DK_A80][DV_KV_DRUM[l]];
    if (l == DV_TOM && (kit & 1u))
        return "CONGA";
    if (l == DV_RIM && (kit & 2u))
        return "CLAVE";
    return (kit & 4u) && l == DV_BELL ? "CYM" : N[l];
}
/* .. in two letters, the drum machine way (the grid's lane column) */
static const char *drum_lane_abbr(const track_t *t, uint32_t l)
{
    static const char *const N[NLANE] = {"BD", "SD", "CP", "CH", "OH", "TM", "RS", "CB"};
    static const char *const SK[NLANE] = {"BD", "SD", "HT", "CH", "OH", "LT", "CL", "CY"};
    uint32_t kit = drum_swaps(t);
    l &= NLANE - 1u;
    if (drum_kit_plays(t->p[P_E0]) == DK_SK1)            /* FM-1 SK */
        return SK[l];
    if (drum_kit_plays(t->p[P_E0]) >= DK_A80)
        return KV_ABBR[drum_kit_plays(t->p[P_E0]) - DK_A80][DV_KV_DRUM[l]];
    if (l == DV_TOM && (kit & 1u))
        return "CG";
    if (l == DV_RIM && (kit & 2u))
        return "CL";
    return (kit & 4u) && l == DV_BELL ? "CY" : N[l];
}

/* the lanes step s strikes: its hits, and its notes on their lanes (a NOTE step only) */
static uint32_t step_lanes(const step_t *s)
{
    uint32_t m = 0, i;
    if (s->time != ST_NOTE)
        return 0;
    for (i = 0; i < s->n && i < 4u; i++)
        m |= 1u << drum_lane(s->note[i]);
    return m | s->hit;
}

/* .. and which of them are accented */
static uint32_t step_accents(const step_t *s) { return s->flags & SF_ACCENT ? step_lanes(s) : s->acc & step_lanes(s); }

/* a step's notes that are a lane's note become that lane's hits (the same note, the same velocity: nothing
 * sounds different). Other notes (a low tom 41, a crash 49) stay notes, shown on their lane. A step accent
 * of a step left with hits only becomes the hits' accents. Pattern loads into a DRUM track, projects of
 * before the grid, the grid's edits */
static void step_to_grid(step_t *s)
{
    uint32_t i, k = 0;
    if (s->time != ST_NOTE)
        return;
    for (i = 0; i < s->n && i < 4u; i++) {
        uint32_t l = drum_lane(s->note[i]);
        if (s->note[i] == DRUM_LANE_NOTE[l])
            s->hit |= (uint8_t)(1u << l);
        else
            s->note[k++] = s->note[i];
    }
    for (i = k; i < 4u; i++)
        s->note[i] = 0;
    s->n = (uint8_t)k;
    if (!k && (s->flags & SF_ACCENT)) {
        s->acc |= s->hit;
        s->flags &= (uint8_t)~SF_ACCENT;
    }
}

static drum_lane_t *drum_kit_of(const track_t *t)
{
    return t >= &trk[0] && t < &trk[NPART] ? (drum_lane_t *)ENG_MEM(t - trk) : 0;
}

/* the lane voice v plays, 0 when it plays none (any more) */
static drum_lane_t *drum_lane_of(track_t *t, const voice_t *v)
{
    drum_lane_t *K = drum_kit_of(t), *L;
    uint32_t i = (uint32_t)(v - t->v);
    if (!K || i >= NVOICE)
        return 0;
    L = &K[(uint32_t)v->s[0] % DK_NL];
    return L->owner == i + 1u ? L : 0;
}

/* Different GM pitches on a lane still share its one sounding voice. */
static voice_t *drum_reuse(track_t *t, uint32_t note)
{
    drum_lane_t *K = drum_kit_of(t);
    uint32_t lane = drum_vlane(note), owner = K ? K[lane].owner : 0;
    voice_t *v;
    if (!owner || owner > NVOICE)
        return 0;
    v = &t->v[owner - 1u];
    return v->active && (uint32_t)v->s[0] == lane ? v : 0;
}

#if FM1SK_UI
static volatile uint8_t ow_kick_gen;                   /* a kick began (fx.c's DUCK insert dips the other tracks) */
#endif
static void drum_note_on(track_t *t, voice_t *v)
{
    drum_lane_t *K = drum_kit_of(t), *L;
    uint32_t i = (uint32_t)(v - t->v), role, lane;
    int32_t st;
    if (!K || i >= NVOICE)
        return;
    role = drum_gm(t->p, v->note, &st);
    lane = drum_vlane(v->note);
    L = &K[(uint32_t)v->s[0] % DK_NL];
    if (L->owner == i + 1u)                              /* this voice played another lane: it stops there */
        L->owner = 0;
    L = &K[lane];
    if (L->role != role || L->v.type != dv_run_type(role)) {   /* another drum on this lane: from rest */
        dv_init(&L->v, role);
        L->key.type = 0xFF;
        L->role = (uint8_t)role;
    }
    L->st = (int8_t)st;
#if FM1SK_UI
    {   /* Hyperlands (Dec 8, the user: bank 2's cymbals "too alike"): the kit has one cymbal; each cymbal key its own pitch
         * and length (L->pad: the DECY offset): the splash short and high, the rides low and tight, the crashes long */
        static const int8_t CY[6][3] = {{49, 0, 22}, {51, -6, -4}, {52, 6, 14}, {55, 9, -26}, {57, 3, 26}, {59, -10, -10}};   /* note,
                                                          * semitones, DECY: CRASH RIDE CHINA SPLASH CRASH 2 RIDE 2 */
        uint32_t c;
        L->pad = 0;
        for (c = 0; c < 6u && !DV_IS_KX(role); c++)   /* (a signature hit: its own pitch and length) */
            if (v->note == (uint8_t)CY[c][0]) {
                L->st = CY[c][1];
                L->pad = (uint8_t)CY[c][2];
            }
    }
#endif
    L->owner = (uint8_t)(i + 1u);                        /* (its last voice, if another, ends: drum_amp) */
    v->s[0] = (int32_t)lane;
    v->env_out = v->vel * 258;                           /* the hit starts at its level (no ramp from 0) */
    v->env = 1 << 24;                                    /* the ADSR held at full from here, not from drum_amp:
                                                          * a key-off before the first block (zero-length MIDI
                                                          * notes) would end a fresh voice at env 0 in env_tick */
    dv_trigger(&L->v);
#if FM1SK_UI
    if (lane == DV_KICK)
        ow_kick_gen++;                                   /* (fx.c DUCK: the other tracks dip) */
#endif
    if (lane == DV_HATC && K[DV_HATO].v.live)            /* a closed hat chokes the open one */
        dv_choke(&K[DV_HATO].v);
}

/* the voice's amplitude: the hit, not the ADSR (which still runs, held at full so a release never ends
 * it). A voice that plays no lane any more, or whose drum has rung out, ends here */
static int32_t drum_amp(track_t *t, voice_t *v, int32_t adsr)
{
    const drum_lane_t *L = drum_lane_of(t, v);
    if (!v->active)                                      /* (taken for another part: env_tick ended it) */
        return 0;
#if FM1SK_KILLFADE
    if (v->stage == 4u)                                  /* (FM-1 SK: given up: env_tick's fade, core.h) */
        return adsr;
#endif
    if (!L || (!L->v.live && !L->v.trig)) {
        v->active = v->gate = 0;
        v->stage = 0;
        v->env = 0;
        return 0;
    }
    v->env = 1 << 24;
    return 32767;
}

#if FM1SK_UI
/* Hyperlands (Dec 8, the user: "make it possible to edit the individual drums"): each kit drum's own TUNE (semitones),
 * DECAY and TONE (offsets on the kit's), per track: ENV on a drum track (ow_ui.c). Kept with the song (ow_song.c, a
 * block after the automation), cleared when a sound loads (ui.c apply_preset_to) */
enum { DK_TUNE, DK_DECAY, DK_TONE };
static int8_t ow_dk[NPART][DV_NLANE][3];
/* (Dec 26, the user: "reverb only on the snare", "a distorted snare, but clean hats") a drum's own amounts, 1 + 0..127
 * each, 0: the track's. [0..2] CHORUS DELAY REVERB: while any drum of a track has one, the track's sends are summed here,
 * drum by drum, before its circuit, effect and EQ (what comes after them is one sound: a drum cannot be taken out of it
 * again). [3] the track's own effect (the INSERT): while any drum has one, each drum's share goes through it and the rest
 * goes round it (ow_dfx_bus[3]), then the circuit takes both (fx.c mix_part) */
enum { DFX_CHO, DFX_DLY, DFX_REV, DFX_INS, DFX_N };
#define DFX_SENDS 1u                     /* ow_dfx_on: this block's sends / effect are the drums' (fx.c ow_dfx_begin) */
#define DFX_SPLIT 2u
static uint8_t ow_dfx[NPART][DV_NLANE][DFX_N];
static int32_t ow_dfx_bus[NPART][DFX_N][CTL] __attribute__((section(".pool")));
static uint8_t ow_dfx_on[NPART];
static uint8_t ow_dfx_mix[NPART];        /* the effect's MIX: the most any drum has; the others send it less */
static int32_t ow_dfx_rq[NPART];         /* 2^23 / that: a drum's amount -> its share (Q15, >> 8) */
static uint32_t ow_dfx_any(uint32_t k)   /* DFX_SENDS | DFX_SPLIT: what any drum of part k has of its own */
{
    uint32_t i, m = 0;
    for (i = 0; i < DV_NLANE; i++) {
        const uint8_t *f = ow_dfx[k % NPART][i];
        m |= (f[DFX_CHO] | f[DFX_DLY] | f[DFX_REV] ? DFX_SENDS : 0u) | (f[DFX_INS] ? DFX_SPLIT : 0u);
    }
    return m;
}
#endif
#if FM1SK_UI
/* Hyperlands (Dec 18, the user: the kits were ~9 dB over the synths at the default VOLUME, the bass sounded empty under
 * them): the synthesized kits' output brought to ~-24 LUFS on a plain beat, with Felucca's own kits (DRUM KIT DEEP
 * TIGHT PERC SK-ONE, -24.5..-25.7) and a few dB over one synth part (the library's median -28.7; tests/zz_levels.c).
 * Q13, the x2 of the output folded in: ANALOG 80 -5.9 RHYTHM 78 -5.1 ELECTRO 09 -7.5 NEON 84 -7.2 COLD MACHINE -9.6 GLITCH POP -6.4 MICRO CUTS -6.6 INDUSTRIAL -10.2 ACOUSTIC -5.5 dB */
static const uint16_t KV_TRIM_Q13[KV_NKIT] = {4153, 4554, 3455, 3576, 2713, 3921, 3832, 2532, 4349, 2283, 3376, 2645};   /* (Dec 22: BODY
                                                          * ITALO WITCH, to the same -24.2) */
static uint32_t drum_trim(const int16_t *p)
{
    uint32_t kit = drum_kit_plays(p[P_E0]);
    return kit >= DK_A80 && kit - DK_A80 < KV_NKIT ? KV_TRIM_Q13[kit - DK_A80] : 8192u;
}
#else
static uint32_t drum_trim(const int16_t *p) { (void)p; return 8192u; }
#endif
#if FM1SK_UI
/* (Dec 26) what lane l's voice added to its track (out - was) to the track's effects, by its own amounts or the track's */
static OW_RF __attribute__((noinline)) void drum_dfx_send(const track_t *t, uint32_t l, int32_t *out, const int32_t *was, uint32_t n)
{
    uint32_t k = (uint32_t)(t - trk) % NPART, i, on = ow_dfx_on[k];
    const uint8_t *f = ow_dfx[k][l % DV_NLANE];
    if (on & DFX_SENDS) {
        int32_t *b0 = ow_dfx_bus[k][DFX_CHO], *b1 = ow_dfx_bus[k][DFX_DLY], *b2 = ow_dfx_bus[k][DFX_REV];
        int32_t c = (f[DFX_CHO] ? f[DFX_CHO] - 1 : t->p[P_CHOR]) * 258, d = (f[DFX_DLY] ? f[DFX_DLY] - 1 : t->p[P_DLY]) * 258,
                w = (f[DFX_REV] ? f[DFX_REV] - 1 : t->p[P_REV]) * 258;
        for (i = 0; i < n; i++) {
            int32_t x = clamp(out[i] - was[i], -65535, 65535);
            b0[i] += mulq15(x, c);
            b1[i] += mulq15(x, d);
            b2[i] += mulq15(x, w);
        }
    }
    if (on & DFX_SPLIT) {
        int32_t *dry = ow_dfx_bus[k][DFX_INS], a = f[DFX_INS] ? f[DFX_INS] - 1 : clamp(t->p[P_IMIX], 0, 127), q;
        if (a && a >= ow_dfx_mix[k])
            return;                                      /* (the most: all of it through the effect) */
        q = (a * ow_dfx_rq[k]) >> 8;
        for (i = 0; i < n; i++) {
            int32_t x = out[i] - was[i], y = mulq15(clamp(x, -65535, 65535), q);
            out[i] = was[i] + y;
            dry[i] += x - y;
        }
    }
}
#endif
static OW_RF void drum_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    drum_lane_t *L = drum_lane_of(t, v);
    dv_param_t k;
    int32_t y[CTL], mb[CTL], acc = clamp(p[P_E5] * v->vel * 4, 0, 65536), drv = p[P_E7], g = 0, mk = 0;   /* acc Q16 */
    int32_t lv = clamp(p[P_LN0 + dk_par((uint32_t)v->s[0])], 0, 127);
    uint32_t tg = drum_trim(p);                          /* Q13: 8192 the x2 the kits always had */
    uint32_t i, r;
    vmod_t ml;                                           /* (only its amplitude ramp is read: voice_amp) */
    if (!L)
        return;
    if (lv < 127) {                                      /* the lane's LEVEL (square law) on the block's amplitude
                                                          * ramp, not per sample; 100 %: the ramp as it was */
        int32_t gl = lv * lv * 2 + (lv * lv >> 6);       /* Q15, 127: 32508 (not used), 64: 8256 */
        ml.amp0 = (m->amp0 >> 4) * gl >> 11;
        ml.amp1 = (m->amp1 >> 4) * gl >> 11;
        m = &ml;
    }
    if (n > CTL)
        n = CTL;
    r = L->role;
    dv_default(&k, r);                                   /* the knobs move every lane from its design (64) */
    k.decay = (uint8_t)clamp(k.decay + p[P_E3] - 64 + (int8_t)L->pad, 0, 127);   /* (FM-1 SK: a cymbal key's own length) */
    k.tone = (uint8_t)clamp(k.tone + p[P_E2] - 64, 0, 127);
    k.extra = (uint8_t)clamp(k.extra + p[P_E4] - 64, 0, 127);
    k.accent = (uint8_t)clamp(acc >> 9, 0, 127);         /* (Q16 -> 0..127) */
    k.tune = (int16_t)(L->st * 16 + (p[P_E1] - 64) * 3);   /* +-12 semitones */
#if FM1SK_UI
    {
        const int8_t *dk = ow_dk[(uint32_t)(t - trk) % NPART][dk_par((uint32_t)v->s[0])];
        k.tune = (int16_t)(k.tune + dk[DK_TUNE] * 16);
        k.decay = (uint8_t)clamp((int32_t)k.decay + dk[DK_DECAY], 0, 127);
        k.tone = (uint8_t)clamp((int32_t)k.tone + dk[DK_TONE], 0, 127);
    }
#endif
    if (((const uint32_t *)&k)[0] != ((const uint32_t *)&L->key)[0] ||
        ((const uint32_t *)&k)[1] != ((const uint32_t *)&L->key)[1]) {
        SK_FAR(dv_setup)(&L->c, &k);                             /* (a parameter moved) */
        L->key = k;
        if (dv_uses_metal(L->c.type)) {
            if (DV_IS_KV(L->v.type))                     /* (its room held a kit's voice) */
                for (i = 0; i < 6u; i++)
                    L->v.mb.ph[i] = 0;
            dv_metal_tune(&L->v.mb, &L->c);
        }
    }
    if (dv_uses_metal(L->c.type) && (L->v.live || L->v.trig))
        dv_metal_run(&L->v.mb, mb, n);
#if OW_LEAN_MEM
    L->c.room = kv_room_line[(uint32_t)(t - trk) % NPART];
#else
    L->c.room = (int16_t *)(drum_kit_of(t) + DK_NL);  /* FM-1 SK: the part's room line (kv_voice.c) */
#endif
#if FM1SK_UI
    if (DV_IS_KX(L->c.type))                             /* (Hyperlands: a signature hit strikes the part's kit's) */
        L->c.xkit = (uint16_t)drum_xkit(drum_kit_plays(p[P_E0]));
#endif
    dv_run(&L->c, &L->v, mb, y, n);
    if ((drum_mute[(uint32_t)(t - trk) % NPART] >> dk_par((uint32_t)v->s[0])) & 1u)
        return;                                          /* (a muted lane rings on unheard) */
    if (drv > 0) {                                       /* DRV: x1..x4 into the soft clip, the level kept (Q12) */
        g = 4096 + drv * 3 * 4096 / 127;
        mk = (int32_t)((19661u << 15) / (uint32_t)softclip((19661 * g) >> 12));
    }
#if FM1SK_UI
    uint32_t fx = ow_dfx_on[(uint32_t)(t - trk) % NPART];   /* (Dec 26) each drum's own share of the effects: what this
                                                         * voice adds to the track (mb: the track before it) */
    if (fx)
        for (i = 0; i < n; i++)
            mb[i] = out[i];
#endif
    for (i = 0; i < n; i++) {                            /* x1.25 and the knee below, in 32 bits */
        int32_t s = y[i];
        if (g)
            s = (softclip((s * g) >> 12) * mk) >> 15;
        out[i] += (int32_t)((voice_amp(soft_knee(s + (s >> 2), 24000), m, i) * (int32_t)tg) >> 12);   /* (x2, the kit's trim) */
    }
#if FM1SK_UI
    if (fx)
        SK_FAR(drum_dfx_send)(t, dk_par((uint32_t)v->s[0]), out, mb, n);
#endif
}

/* FM-1 SK: on SK-ONE the black keys 1..8 play its 8 drums in the kit's order (KICK SNARE CL HAT OP HAT CYMBAL LOW TOM
 * HI TOM CLAVE), as the prototype: each the note of the lane that holds it (DRUM_LANE_NOTE, DV_SK_DRUM) */
#if !FM1SK_UI
static const uint8_t SK_BLACK_NOTE[8] = {36, 38, 42, 46, 56, 45, 39, 37};
static const uint8_t KV_BLACK_NOTE[8] = {36, 38, 42, 46, 56, 45, 37, 39};   /* (the prototype's kits: HI TOM on RIM) */
#endif
/* the GM drum map, the first C (key 7) is the kick (C2, 36) */
#if FM1SK_UI
/* FM-1 SK (Dec 7, the user: "follow the more traditional layout of a drum machine ... the kick on the F"): Off World's drum
 * keyboard, one sound per key from the lowest F, OCT does not move it: the GM map's idea (the hats on the three upper
 * keys of one group) with the core kit in the first 8 keys and the metals on the upper keys. Each a GM note: the kit
 * plays its own drum on the note's lane at the note's pitch (drum_gm). SEQ's banks are its keys 1-8, 9-16,
 * 17-24, 25-27 (ow_ui.c ow_lnote).
 *   F KICK, F# CLOSED HAT, G SNARE, G# PEDAL HAT, A CLAP, A# OPEN HAT, B RIM, C LOW TOM;
 *   C# CRASH, D MID TOM, D# RIDE, E HIGH TOM, F SNARE 2, F# RIDE BELL, G FLOOR TOM, G# SPLASH;
 *   A COWBELL, A# TAMBOURINE, B SHAKER, C CONGA, C# CRASH 2, D BONGO, D# RIDE 2, E CLAVE; F RIM, F# COWBELL, G CHINA
 * (Dec 27: the last three were LOW CONGA CHINA LOW BONGO, on no bank; now SEQ's fourth bank. Felucca's own kits have their
 * rim and cowbell on keys 7 and 17: there they are a wood block and an agogo) */
static const uint8_t OW_DKEY[27] = {36, 42, 38, 44, 39, 46, 37, 45, 49, 47, 51, 50, 40, 53, 43, 55,
                                    56, 54, 70, 63, 57, 60, 59, 75, 76, 67, 52};
static const char *const OW_DKEY_ABBR[27] = {"KICK", "CH", "SNR", "PH", "CLAP", "OH", "RIM", "LTOM", "CRSH", "MTOM", "RIDE",
                                             "HTOM", "SNR2", "BELL", "FTOM", "SPLS", "COWB", "TAMB", "SHKR", "CONG",
                                             "CRS2", "BONG", "RID2", "CLAV", "WOOD", "AGOG", "CHNA"};
static const char *const OW_DKEY_NAME[27] = {"KICK", "CLOSED HAT", "SNARE", "PEDAL HAT", "CLAP", "OPEN HAT", "RIM", "LOW TOM",
                                             "CRASH", "MID TOM", "RIDE", "HIGH TOM", "SNARE 2", "RIDE BELL", "FLOOR TOM",
                                             "SPLASH", "COWBELL", "TAMBOURINE", "SHAKER", "CONGA", "CRASH 2", "BONGO",
                                             "RIDE 2", "CLAVE", "WOOD BLOCK", "AGOGO", "CHINA"};
#define OW_NDL 27u                                      /* the drum keyboard's keys = SEQ's drum lanes (4 banks) */
#endif
static int32_t drum_keys(const track_t *t, uint32_t k)
{
#if FM1SK_UI
    (void)t;
    return k < 27u ? OW_DKEY[k] : -1;
#else
    static const uint8_t BLACK[12] = {0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0};   /* from F (key 0, note 53): F# G# A# C# D# */
    uint32_t kit = drum_kit_plays(t->p[P_E0]);
    if (kit >= DK_SK1 && k < 27u && BLACK[k % 12u]) {
        uint32_t j, b = 0;
        for (j = 0; j < k; j++)
            b += BLACK[j % 12u];
        if (b < 8u)
            return kit >= DK_A80 ? KV_BLACK_NOTE[b] : SK_BLACK_NOTE[b];
    }
    return clamp(29 + 12 * song.octave + (int32_t)k, 0, 127);
#endif
}

/* {KIT, TUNE, TONE, DECY, SNAP, ACC, KICK, DRV}; every kit suggests the BEAT pattern (GM notes) */
static const preset_t DRUM_PRESETS[] = {
    {"DRUM KIT", DRUM_KIT_E, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 20), PAT(12)},   /* (core.h: SAMPLE PERC's too) */
    /* 1.5.6 (Discussion #216): the new kits, appended */
    {"DEEP KIT", {DK_DEEP, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 28), PAT(12)},
    {"TIGHT KIT", {DK_TIGHT, 64, 64, 56, 64, 100, 0, 16}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 8), PAT(12)},
    {"PERC KIT", {DK_PERC, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 24), PAT(12)},
    /* FM-1 SK: SK-ONE, the SK-1's drums from their recipe (sk_voice.c); TUNE and DECY apply, TONE SNAP KICK not yet */
    {"SK-ONE KIT", {DK_SK1, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(14)},
    /* FM-1 SK: the prototype's kits (kv_voice.c); each suggests its rhythm (engines.c GRIDS: SAVE > PHRASES starts there) */
    {"ANALOG 80", {DK_A80, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(23)},
    {"RHYTHM 78", {DK_R78, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(16)},
    {"ELECTRO 09", {DK_E09, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(20)},
    {"NEON 84", {DK_N84, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(19)},
    {"COLD MACHINE", {DK_COLD, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(18)},
    {"GLITCH POP", {DK_GLITCH, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(20)},
    {"MICRO CUTS", {DK_MICRO, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(18)},
    {"INDUSTRIAL", {DK_IND, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(21)},
    {"ACOUSTIC", {DK_ACOU, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(15)},
    /* (Hyperlands, Dec 22, the user: "a few more drum kits in our genres") */
    {"BODY", {DK_BODY, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(18)},
    {"ITALO", {DK_ITALO, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(25)},
    {"WITCH", {DK_WITCH, 64, 64, 64, 64, 100, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 0), PAT(27)},
};

static const engine_t ENG_DRUM = {
    .name = "DRUM",
    .page_title = {"KIT", "HIT"},
    .edit = {
        {"KIT", F_ENUM, 0, DK_COUNT - 1, DK_STD, N_DRUM_KIT, 0},
        {"TUNE", F_PCT, 0, 127, 64, 0, 0},
        {"TONE", F_PCT, 0, 127, 64, 0, 0},
        {"DECY", F_PCT, 0, 127, 64, 0, 0},
        {"SNAP", F_PCT, 0, 127, 64, 0, 0},
        {"ACC", F_PCT, 0, 127, 100, 0, 0},
        {"KICK", F_ENUM, 0, 1, 0, N_DRUM_KICK, 0},
        {"DRV", F_PCT, 0, 127, 0, 0, 0},
    },
    .presets = DRUM_PRESETS,
    .npresets = NELEM(DRUM_PRESETS),
    .note_on = drum_note_on,
    .render = drum_render,
    .amp = drum_amp,
    .knob = {P_E1, P_E2, P_E3, P_E4},
    .poly = DV_NLANE,
    .oneshot = 1,
    .keys = drum_keys,
    .mem = sizeof(drum_lane_t) * DK_NL,
};
