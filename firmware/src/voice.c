/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Voice allocation, envelopes, LFO and per-track rendering.
 * Runs in the audio ISR.
 *
 * Each synth part has its own NVOICE voices (so MONO / LEGATO / UNISON keep using
 * v[0..]), but only NVOICE of all the parts' voices sound at once (Hyperlands: as many as
 * the CPU has room for, vb_full): a part that starts
 * a voice while the budget is full takes one from any part (voice_victim): the oldest
 * released voice, else the oldest extra UNISON voice, else the oldest held voice of a
 * POLY part that is not its lowest note. A voice taken from another part fades out
 * over one block (stage 4: the envelope goes to 0, the block's amplitude ramp
 * declicks it); one of the part's own is restarted in place, as before. Extra UNISON
 * voices only start when there is room. */
static uint32_t vage;                                   /* voice ages: one clock for every part */
static int32_t lfo_wave(track_t *t, uint32_t ph)
{
    switch (t->p[P_LWAVE]) {
    case 1:
        return osc_tri(ph);
    case 2:
        return (int32_t)(ph >> 16) - 32768;
    case 3:
        return ph < 0x80000000u ? 32767 : -32767;
    case 4:
        return (int32_t)(t->lfo_rnd >> 16) - 32768;
    default:
        return osc_sine(ph);
    }
}

/* the S&H value of a new LFO cycle. Parts 1..3 draw it from the shared generator (rng); part 4 has its
 * own xorshift, so the shared sequence, which also seeds the engines' noise (PHYS, VOICE, ..), does not
 * depend on part 4's LFO (the golden renders rely on it) */
#define LFO_SHARED_RNG 3u
static uint32_t lfo_rand(track_t *t)
{
    uint32_t s = t->lfo_rnd ? t->lfo_rnd : 0x9E3779B9u;
    if ((uint32_t)(t - trk) < LFO_SHARED_RNG)
        return rng();
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

/* LFO 2 (1.2, #154; params.c N_LSYNC): with SYNC on, one cycle lasts the note value of the tempo (fx.c div_samples:
 * BPM, or the external clock's measured tempo while it runs), whatever RATE says (the matrix's RATE too): the phase
 * advances 2^32 x CTL / cycle a block (two 32-bit divides; the 1-bit truncation of 0xFFFFFFFF drifts by less than a
 * millionth of a cycle a cycle). OFF: RATE's table, as before */
static uint32_t div_samples(uint32_t div);         /* (fx.c) */
/* Hyperlands (Dec 26: a PERFORM key for the circuits, and a circuit on the whole mix) bend_off: every track's
 * circuit off, its setting kept; bend_all: 1 + the track whose circuit all four play while the key is held (each its own
 * bend stage: no more memory). Performance state: not saved. bend_src: the track whose settings t's circuit follows */
static volatile uint8_t bend_off, bend_all;
static inline __attribute__((always_inline)) const track_t *bend_src(const track_t *t)
{
    uint32_t a = bend_all;
    return a ? &trk[(a - 1u) % NTRK] : t;
}
static inline __attribute__((always_inline)) uint32_t bend_id(const track_t *t)
{
    return bend_off && !bend_all ? 0u : (uint32_t)bend_src(t)->p[P_SLCR];
}
static __attribute__((noinline)) uint32_t lfo_sync_inc(const track_t *t)   /* (not inlined: its divides stay out of
                                                                           * the audio ISR's loop over the tracks) */
{
    uint32_t cyc, q, r;
    cyc = div_samples(LSYNC_DIV[(uint32_t)t->p[P_LSYNC] % NELEM(LSYNC_DIV)]);
    cyc = cyc ? cyc : 1u;
    q = 0xFFFFFFFFu / cyc;
    r = 0xFFFFFFFFu % cyc;
    return q * CTL + (r * CTL + CTL) / cyc;
}

#if BOARD_SMK37                                        /* (the MOD wheel on a sound that does not use its LFO: mod.c) */
static __attribute__((noinline)) uint32_t smk_lfo_inc(const track_t *t)
{
    uint32_t r = smk_mv_r[(uint32_t)(t - trk) % NTRK];
    return r ? LFO_INC[r] : t->p[P_LSYNC] ? lfo_sync_inc(t) : LFO_INC[t->p[P_LRATE] & 127];
}
#endif
#if FELUCCA_CPU2
/* the LFO's block, in two: its phase on the part's own core, in track_render (at the RATE the matrix may have moved,
 * mod.c), and the rest after the parts (fx.c mix_block, part by part as before: lfo_rand's shared generator is drawn
 * in the same order on one core or two). Nothing reads the LFO between the two */
OW_RA static void track_lfo_adv(track_t *t)
{
    uint32_t old = t->lfo_ph;
#if BOARD_SMK37
    t->lfo_ph += SK_FAR(smk_lfo_inc)(t);
#else
    t->lfo_ph += t->p[P_LSYNC] ? SK_FAR(lfo_sync_inc)(t) : LFO_INC[t->p[P_LRATE] & 127];   /* (from RAM: a pointer) */
#endif
    t->lfo_wrap = t->lfo_ph < old;
}
static void track_lfo_end(track_t *t)
{
    if (t->lfo_wrap) {
        t->lfo_wrap = 0;
        t->lfo_prev = (int16_t)mod_sh(t);               /* mod.c SLEW: it glides on from there */
        t->lfo_rnd = lfo_rand(t);
    }
#if BOARD_SMK37
    if (smk_mv_r[(uint32_t)(t - trk) % NTRK]) {         /* (.. at once, whatever its WAVE and FADE are) */
        t->lfo_val = SINE[t->lfo_ph >> 22];
        t->lfo_fade = 32767;
        return;
    }
#endif
    t->lfo_val = lfo_wave(t, t->lfo_ph);
    if (t->p[P_LPOL])                                   /* UNI: 0..+1 (the depths reach as far, one way only) */
        t->lfo_val = (t->lfo_val + 32768) >> 1;
    if (t->lfo_fade < 32767) {
        int32_t step = (int32_t)(ENV_LIN[t->p[P_LFADE] & 127] >> 9);
        t->lfo_fade = t->p[P_LFADE] ? clamp(t->lfo_fade + (step ? step : 1), 0, 32767) : 32767;
    }
}
static void track_lfo_tick(track_t *t)                  /* (both at once: the tests) */
{
    SK_FAR(track_lfo_adv)(t);
    track_lfo_end(t);
}
#else
static void track_lfo_tick(track_t *t)                  /* (one core: the whole block in track_render, as up to 1.6) */
{
    uint32_t old = t->lfo_ph;
    t->lfo_ph += t->p[P_LSYNC] ? lfo_sync_inc(t) : LFO_INC[t->p[P_LRATE] & 127];
    if (t->lfo_ph < old) {
        t->lfo_prev = (int16_t)mod_sh(t);               /* mod.c SLEW: it glides on from there */
        t->lfo_rnd = lfo_rand(t);
    }
    t->lfo_val = lfo_wave(t, t->lfo_ph);
    if (t->p[P_LPOL])                                   /* UNI: 0..+1 (the depths reach as far, one way only) */
        t->lfo_val = (t->lfo_val + 32768) >> 1;
    if (t->lfo_fade < 32767) {
        int32_t step = (int32_t)(ENV_LIN[t->p[P_LFADE] & 127] >> 9);
        t->lfo_fade = t->p[P_LFADE] ? clamp(t->lfo_fade + (step ? step : 1), 0, 32767) : 32767;
    }
}
#endif

/* voices the engine may use (POLY and UNISON): its cap, else all of them */
static uint32_t trk_nvoice(const track_t *t)
{
    uint32_t c = ENGINES[t->engine]->poly;
    return c && c < NVOICE ? c : NVOICE;
}

/* the part's voice mode: P_VOICE, POLY for an engine of hits (engine_t.oneshot: DRUM) */
static uint32_t trk_vmode(const track_t *t)
{
    return ENGINES[t->engine]->oneshot ? V_POLY : (uint32_t)t->p[P_VOICE];
}

/* ------------------------------------------------- the shared voice budget --- */
static uint32_t voices_busy(void)                       /* sounding voices of all parts (not the fading ones) */
{
    uint32_t p, i, n = 0;
    for (p = 0; p < NPART; p++)
        for (i = 0; i < NVOICE; i++)
            n += trk[p].v[i].active && trk[p].v[i].stage != 4u;
    return n;
}

#if FM1SK_UI
/* Hyperlands (Dec 21): the budget in CPU instead of a count. Each sounding voice
 * counts its engine's cost (one voice's share of the CPU, tenths of a percent, measured on the FM-1 with GLO > INFO's
 * VOICE COST test, each engine's heaviest library sound; drums by kit), and a new voice needs the sum to stay within the
 * budget; the same voices are given up first. Each part still has its NVOICE voices. The budget: 90 % with the second
 * core answering (the busiest song so far reached 87 on the FM-1: no CUT, no LATE), 40 % on one core (58 gave CUT
 * and LATE in that song, Dec 22: the effects, EQ, bends, WIDTH, mix and master of a busy song take
 * ~45 %), below the overload guard's 85 %). Four JUNO voices, each track's protected one, still fit */
#define VB_TWO 900u
#define VB_ONE 400u
#if FM1SK_RT && FELUCCA_CPU2
#define VB_CORES() C1_ON()
#elif FM1SK_RT
#define VB_CORES() 0
#else
static uint8_t vb_one;                                  /* (the host's tests: as on one core; the emulator: as two) */
#define VB_CORES() (!vb_one)
#endif
/* (Dec 27, reports of two heavy drum tracks with their effects up) those budgets leave ~45 % for everything that is not a
 * voice (a busy song's, measured on the FM-1 on Dec 10). Effects past that come off the budget (vb_fx), so a song with
 * every effect on every track gives up its oldest tails in order, not by CUT. A song within the 45 % plays as before */
#define VB_ROOM 450
static uint16_t vb_fx;                                  /* what the effects take past VB_ROOM (vb_fx_upd: at each note) */
#define VB_BUDGET() ((VB_CORES() ? VB_TWO : VB_ONE) - vb_fx)
/* a track's own effects, tenths of a percent (the Mac's count of each, scaled as the voices') */
static uint32_t vb_part_fx(const track_t *t)
{
    const int16_t *p = t->p;
    uint32_t c = 0;
    if (p[P_ITYPE] > 0)
        c += p[P_ITYPE] == 1 ? 50u : p[P_ITYPE] < 9 ? 21u : 10u;   /* (fx.c IT_*: SOFT; .. CHORUS; RING ..) */
    if (p[P_SLCR] > 0)
        c += 20u;                                       /* the circuit: 1 .. 33 by type */
    if (p[P_DIST] > 0)
        c += 12u;
    if (p[P_EQL] | p[P_EQM] | p[P_EQH])
        c += 10u;
#if BOARD_SMK37
    if (p[P_TONE])
        c += 10u;
#endif
    if (p[P_SPRD] > 0)
        c += 16u;                                       /* WIDTH */
    if (t->engine == ENGI_DRUM && (ow_dfx_any((uint32_t)(t - trk) % NPART) & DFX_SENDS))
        c += 31u;                                       /* DRUM FX's own sends */
    return c;
}
static void vb_fx_upd(void)
{
    int32_t c = 140, k, s = 0, r = 0, most = VB_CORES() ? 250 : 150;   /* (the sequencer, the mix, the master) */
    for (k = 0; k < (int32_t)NPART; k++) {
        const track_t *t = &trk[k];
        uint32_t i;
        c += (int32_t)vb_part_fx(t);
        s |= t->p[P_CHOR] | t->p[P_DLY];
        r |= t->p[P_REV];
        if (t->engine == ENGI_DRUM)
            for (i = 0; i < DV_NLANE; i++) {
                s |= ow_dfx[k][i][DFX_CHO] | ow_dfx[k][i][DFX_DLY];
                r |= ow_dfx[k][i][DFX_REV];
            }
    }
    c += (s ? 40 : 0) + (r ? 140 : 0);                  /* the shared effects */
    vb_fx = (uint16_t)clamp(c - VB_ROOM, 0, most);
}
static uint32_t vb_kit_cost(uint32_t kit)               /* a hit of a kit (drum_kit_plays' kits) */
{
    switch (kit) {
    case DK_SK1: case DK_SK1C: return 58u;
    STYLE_KIT_COSTS                                     /* the style's kits */
    default: return 36u;                                /* Felucca's kits */
    }
}
static uint32_t vb_cost(const track_t *t)               /* one voice of part t */
{
    switch (t->engine) {
    case ENGI_DRUM: return vb_kit_cost(drum_kit_plays(t->p[P_E0]));
#if FM1SK_P600
    case ENGI_JUNO: return 100u;
    case ENGI_P600: return 92u;
    case ENGI_FMINI: return 82u;
    case ENGI_MONO: return 74u;
    case ENGI_OBV: return 71u;
    case ENGI_JP: return 57u;
#endif
    case ENGI_FM6: return 51u;
#if STYLE_ENGINES_N
    STYLE_ENGINES_COSTS
#endif
    default: return 80u;                                /* (Felucca's other engines: not measured) */
    }
}
static uint32_t vb_used(void)                           /* the sounding voices' cost (not the fading ones) */
{
    uint32_t p, i, c = 0;
    for (p = 0; p < NPART; p++) {
        uint32_t n = 0;
        for (i = 0; i < NVOICE; i++)
            n += trk[p].v[i].active && trk[p].v[i].stage != 4u;
        c += n * vb_cost(&trk[p]);
    }
    return c;
}
static uint32_t vb_full(const track_t *t)               /* no room for one more voice of part t */
{
    return vb_used() + vb_cost(t) > VB_BUDGET();
}
#else
static uint32_t vb_full(const track_t *t)               /* (Felucca: NVOICE voices of all parts) */
{
    (void)t;
    return voices_busy() >= NVOICE;
}
#endif

static uint32_t lowest_held(const track_t *t)           /* index of the lowest held note (the bass), NVOICE = none */
{
    uint32_t i, low = NVOICE;
    for (i = 0; i < NVOICE; i++)
        if (t->v[i].active && t->v[i].gate && (low == NVOICE || t->v[i].note < t->v[low].note))
            low = i;
    return low;
}

/* the voice to give up for a new one (see the top); soft: only released voices and
 * extra voices of other non-POLY parts (also ones left after a mode change).
 * Returns its index, *pp its part; NVOICE = none */
static uint32_t voice_victim(const track_t *self, int soft, track_t **pp)
{
    uint32_t p, i, best = NVOICE, cat = 4;
    for (p = 0; p < NPART; p++) {
        track_t *t = &trk[p];
        uint32_t mode = trk_vmode(t);
        uint32_t low = mode == V_POLY ? lowest_held(t) : NVOICE;
        if (soft && t == self)
            continue;
        for (i = 0; i < NVOICE; i++) {
            const voice_t *v = &t->v[i];
            uint32_t c;
            if (!v->active || v->stage == 4u)
                continue;
            if (!v->gate)
                c = 1;                                  /* released */
            else if (mode != V_POLY && i > 0)
                c = 2;                                  /* extra UNISON, or a voice left by a mode / cap change */
            else if (!soft && mode == V_POLY && i != low)
                c = 3;                                  /* held, not the bass */
            else
                continue;
            if (c < cat || (c == cat && v->age < (*pp)->v[best].age)) {
                cat = c;
                best = i;
                *pp = t;
            }
        }
    }
    return best;
}

static uint32_t voice_kills;                            /* voices given up (budget, overload): console, hostsim */
static void voice_kill(voice_t *v)                      /* fade out over the next block (env_tick stage 4) */
{
    v->gate = 0;
    v->stage = 4;
    voice_kills++;
}

/* the budget is full: free a voice for part t. 0 = nothing to take (soft) */
static int voice_room(track_t *t, int soft)
{
    track_t *vp = 0;
    uint32_t k, n;
    for (n = 0; n < NPART * NVOICE && vb_full(t); n++) {   /* (vb_full in CPU: a cheaper voice may not free enough: the next) */
        k = voice_victim(t, soft, &vp);
        if (k == NVOICE)
            return !soft;                               /* hard: over the budget (cannot happen: each of the
                                                         * NPART < NVOICE parts protects one voice at most) */
        voice_kill(&vp->v[k]);
    }
    return 1;
}

#if FM1SK_UI
/* over the budget already (the second core stopped, a heavier kit chosen while hits ring): back within it at the next
 * note, the same voices first */
static void vb_trim(track_t *t)
{
    track_t *vp = 0;
    uint32_t k, n;
    for (n = 0; n < NPART * NVOICE && vb_used() > VB_BUDGET(); n++) {
        k = voice_victim(t, 0, &vp);
        if (k == NVOICE)
            return;
        voice_kill(&vp->v[k]);
    }
}
#endif

static voice_t *voice_reuse(track_t *t, voice_t *v)
{
    if (v->stage == 4u)
        voice_room(t, 0);                               /* its budget was taken before this block */
    return v;
}

/* POLY allocation (within the engine's voice cap). DRUM: reuse its lane; other engines: the same note.
 * Else a free voice: ROTATE takes
 * the next one round-robin (release tails ring out), REUSE (or any GLIDE) takes
 * the free voice whose last pitch is closest, so poly portamento moves each
 * voice the shortest way. Steal: the oldest released voice, else the oldest
 * held one, never the lowest held note (the bass). A free voice needs room in the
 * shared budget: when the voice to give up is one of this part's, it is restarted
 * in place instead. */
static voice_t *voice_alloc(track_t *t, uint32_t note)
{
    uint32_t i, np = trk_nvoice(t), best = np, low = np, nfree = 0;
    int32_t bd = 0x7FFFFFFF;
#if FM1SK_UI
    vb_fx_upd();
    vb_trim(t);
#endif
    if (t->engine == ENGI_DRUM) {
        voice_t *v = drum_reuse(t, note);
        if (v)
            return voice_reuse(t, v);
    }
    for (i = 0; i < np; i++) {
        if (t->v[i].active && t->v[i].note == note)
            return voice_reuse(t, &t->v[i]);
        nfree += !t->v[i].active;
    }
    for (i = 0; nfree && i < NPART * NVOICE && vb_full(t); i++) {   /* (until there is room) */
        track_t *vp = 0;
        uint32_t k = voice_victim(t, 0, &vp);
        if (k < np && vp == t)
            return &t->v[k];                            /* our own: restart it in place (no click) */
        if (k >= NVOICE)
            break;
        voice_kill(&vp->v[k]);
    }
    if (t->p[P_ALLOC] || t->p[P_GLIDE]) {
        for (i = 0; i < np; i++) {
            int32_t d = t->v[i].pitch_cur - (int32_t)note * 16;
            if (t->v[i].active)
                continue;
            d = d < 0 ? -d : d;
            if (!t->v[i].pitch_cur)
                d = 0x7FFFFFF0;                          /* never played: last choice */
            if (d < bd) {
                bd = d;
                best = i;
            }
        }
    } else {
        for (i = 0; i < np && best == np; i++) {
            uint32_t k = (t->rr + i) % np;
            if (!t->v[k].active)
                best = k;
        }
        t->rr = (uint8_t)((best == np ? t->rr : best) + 1u) % np;
    }
    if (best < np)
        return &t->v[best];
    for (i = 0; i < np; i++)                             /* the lowest held note is protected */
        if (t->v[i].gate && (low == np || t->v[i].note < t->v[low].note))
            low = i;
    for (i = 0; i < np; i++)                             /* oldest released (not one fading out for another part) */
        if (!t->v[i].gate && t->v[i].stage != 4u && (best == np || t->v[i].age < t->v[best].age))
            best = i;
    if (best == np)
        for (i = 0; i < np; i++)                         /* oldest held, not the bass */
            if (i != low && (best == np || t->v[i].age < t->v[best].age))
                best = i;
    return voice_reuse(t, &t->v[best == np ? 0 : best]);
}

/* glide: RATE = a fixed speed, TIME = the same time for any interval */
static void glide_set(track_t *t, voice_t *v, int glide)
{
    if (!glide || !v->pitch_cur) {
        v->pitch_cur = v->pitch16;
        v->gstep = 0;
        return;
    }
    if (t->p[P_GLMODE]) {
        int32_t d = v->pitch16 - v->pitch_cur, ticks = 1 + t->p[P_GLIDE] * t->p[P_GLIDE] / 8;
        d = d < 0 ? -d : d;
        v->gstep = d / ticks > 0 ? d / ticks : 1;
    } else {
        v->gstep = 0;
    }
}

static void voice_start(track_t *t, voice_t *v, uint32_t note, uint32_t vel, int glide)
{
    const engine_t *e = ENGINES[t->engine];
    int sounding = v->active && v->stage != 0;
    uint32_t ph0 = v->ph[0], ph1 = v->ph[1], ph2 = v->ph[2];
    int32_t s0 = v->s[0], s1 = v->s[1], s4 = v->s[4], s5 = v->s[5], s6 = v->s[6], s7 = v->s[7];
    uint32_t keep = e->keep;
    v->note = (uint8_t)note;
    v->vel = (uint8_t)vel;
    v->gate = 1;
    v->active = 1;
    v->stage = 1;
    v->age = ++vage;
    v->pitch16 = (int32_t)note * 16;
    v->mvel = t->m_vel;                                 /* mod.c: the note's VEL and RAND */
    v->mrnd = t->m_rnd;
    t->m_vi = (uint8_t)(v - t->v);
    glide_set(t, v, glide);
    if (!sounding) {
        v->env = 0;
        v->env_out = 0;
        v->side = t->sp_alt;                            /* SPREAD: left, right, left .. (UNISON: mono_play); a */
        t->sp_alt ^= 1u;                                /* sounding voice keeps its side (no jump) */
    }                                                   /* sounding: the attack starts from the current level */
    e->note_on(t, v);
#if STYLE_FRESH_NOTES && FM1SK_P600
    if (sounding && t->engine == ENGI_P600)             /* its oscillators start again, or each note's beating is another one (the
                                                         * ladder's state stays: no click). Its envelopes go on from where they
                                                         * are, as a synth's do: from 0, quick notes of a slow filter went dark */
        ph0 = v->ph[0], ph1 = v->ph[1], ph2 = v->ph[2];
#endif
    if (sounding && !e->sampled) {                     /* retrigger / steal: keep phases and filter */
        v->ph[0] = ph0;                                 /* states (resetting them clicks) */
        v->ph[1] = ph1;
        v->ph[2] = ph2;
        if (keep & 0x01u)                               /* engine_t.keep: the slots the engines use */
            v->s[0] = s0;
        if (keep & 0x02u)
            v->s[1] = s1;
        if (keep & 0x10u)
            v->s[4] = s4;
        if (keep & 0x20u)
            v->s[5] = s5;
        if (keep & 0x40u)
            v->s[6] = s6;
        if (keep & 0x80u)
            v->s[7] = s7;
    }
}

/* MONO / LEGATO / UNISON: one note on one voice (eight for UNISON, or the
 * engine's voice cap, spread by DETUNE over the same width) */
static void mono_play(track_t *t, uint32_t note, uint32_t vel, int retrig, int glide)
{
    uint32_t mode = (uint32_t)t->p[P_VOICE], nv = mode == V_UNISON ? trk_nvoice(t) : 1u, i;
    for (i = 0; i < nv; i++) {
        voice_t *v = &t->v[i];
        int32_t k = 2 * (int32_t)i - (int32_t)(nv - 1u);   /* -7 .. 7 */
        if (nv > 1u && nv < NVOICE)
            k = k * (NVOICE - 1) / (int32_t)(nv - 1u);      /* fewer voices: the outer ones as wide */
        v->fine = nv > 1u ? k * t->p[P_DETUNE] * 56 / 889 : 0;   /* up to ~±40 cents */
        if (retrig || !v->active || !v->gate) {
            if ((!v->active || v->stage == 4u) && !voice_room(t, i > 0))
                continue;                                   /* no room for this extra UNISON voice */
            /* level: about the same sum for 8 or 4 voices at random phases */
            voice_start(t, v, note, nv >= NVOICE ? vel * 36u / 100u : nv > 1u ? vel / 2u : vel, glide);
            v->side = (uint8_t)(i & 1u);                    /* SPREAD: the detuned voices alternate */
            if (nv > 1u && i && !ENGINES[t->engine]->sampled) {   /* random start phases: */
                static uint32_t seed = 0x1234567u;          /* in phase they stack, evenly spread they cancel */
                seed = seed * 1664525u + 1013904223u;
                v->ph[0] += seed;
            }
        } else {                                            /* legato: new pitch, same envelope */
            v->note = (uint8_t)note;
            v->pitch16 = (int32_t)note * 16;
            v->mvel = t->m_vel;
            v->mrnd = t->m_rnd;
            if (vel > v->vel && nv == 1u)
                v->vel = (uint8_t)vel;
            glide_set(t, v, glide);
        }
    }
    t->mono_note = (uint8_t)note;
}

/* the note the mono stack asks for (PRIO: LAST / LOW / HIGH), 0 = none */
static uint32_t mono_pick(const track_t *t)
{
    uint32_t i, n;
    if (!t->nmono)
        return 0;
    n = t->mono_stack[t->nmono - 1u];
    for (i = 0; i < t->nmono; i++) {
        if (t->p[P_PRIO] == 1 && t->mono_stack[i] < n)
            n = t->mono_stack[i];
        if (t->p[P_PRIO] == 2 && t->mono_stack[i] > n)
            n = t->mono_stack[i];
    }
    return n;
}

static void mono_remove(track_t *t, uint32_t note)
{
    uint32_t j, k = 0;
    for (j = 0; j < t->nmono; j++)
        if (t->mono_stack[j] != note)
            t->mono_stack[k++] = t->mono_stack[j];
    t->nmono = (uint8_t)k;
}

static void trk_note_on(track_t *t, uint32_t note, uint32_t vel)
{
    uint32_t any = 0, i, mode = trk_vmode(t);
    if (t->p[P_MUTE])
        return;
    if (t->xf_on || t->eng_req != t->engine) {          /* engine switch under way: after the fade */
        for (i = 0; i < t->xp_n && t->xp_note[i] != note; i++)
            ;
        if (i == t->xp_n && t->xp_n < 4u)
            t->xp_n++;
        i = i < t->xp_n ? i : t->xp_n - 1u;             /* (full: the last one is replaced) */
        t->xp_note[i] = (uint8_t)note;
        t->xp_vel[i] = (uint8_t)vel;
        return;
    }
    vel = mod_note(t, note, vel);                       /* the matrix's VEL / KEY / RAND (1.5.6: VEL as a destination) */
    for (i = 0; i < NVOICE; i++)
        any |= t->v[i].gate;
    if (!any) {                                        /* fresh phrase: LFO retrigger (TRIG NOTE) and fade */
        if (!t->p[P_LTRIG])
            t->lfo_ph = (uint32_t)t->p[P_LPHASE] << 25;
        t->lfo_fade = 0;
    }
    if (mode == V_POLY) {
        voice_t *v = voice_alloc(t, note);
        t->nmono = 0;                                   /* no stale mono stack after a mode change */
        t->mono_note = 0;
        v->fine = 0;
        voice_start(t, v, note, vel, t->p[P_GLIDE] != 0 && !ENGINES[t->engine]->oneshot);
        return;
    }
    {
        uint32_t sounding = t->mono_note && t->v[0].active && t->v[0].gate, want;
        mono_remove(t, note);
        if (t->nmono >= 8u)
            mono_remove(t, t->mono_stack[0]);
        t->mono_stack[t->nmono++] = (uint8_t)note;
        want = mono_pick(t);
        if (sounding && want == t->mono_note)
            return;                                     /* LOW / HIGH priority: this key does not win */
        if (mode == V_MONO)                             /* MONO: always retrigger, glide when GLIDE is set */
            mono_play(t, want, vel, 1, t->p[P_GLIDE] != 0 || t->slide_glide);
        else                                            /* LEGATO / UNISON: glide only between held notes */
            mono_play(t, want, vel, !sounding, sounding && (t->p[P_GLIDE] != 0 || t->slide_glide));
    }
}

static void trk_note_off(track_t *t, uint32_t note)
{
    uint32_t i, k = 0, mode = trk_vmode(t);
    for (i = 0; i < t->xp_n; i++)                       /* not sounding yet (engine switch): forget it */
        if (t->xp_note[i] != note) {
            t->xp_note[k] = t->xp_note[i];
            t->xp_vel[k++] = t->xp_vel[i];
        }
    t->xp_n = (uint8_t)k;
    mono_remove(t, note);                              /* a mode change must not retain a released key */
    if (mode != V_POLY) {
        uint32_t nv = mode == V_UNISON ? trk_nvoice(t) : 1u;
        if (t->mono_note == note) {
            uint32_t next = mono_pick(t);
            if (next) {                                 /* fall back to a held note, legato */
                mono_play(t, next, t->v[0].vel, 0, t->p[P_GLIDE] != 0);
            } else {
                for (i = 0; i < nv; i++)
                    if (t->v[i].gate) {
                        t->v[i].gate = 0;
                        t->v[i].stage = 3;
                    }
                t->mono_note = 0;
            }
        }
    }
    for (i = 0; i < NVOICE; i++)                        /* a fallback above already has its new pitch */
        if (t->v[i].note == note && t->v[i].gate) {
            t->v[i].gate = 0;
            t->v[i].stage = 3;
        }
}

static void trk_all_off(track_t *t)
{
    uint32_t i;
    for (i = 0; i < NVOICE; i++) {
        t->v[i].gate = 0;
#if FM1SK_UI
        if (t->v[i].active && t->v[i].stage == 4u)      /* (Dec 21) one given up fades on: a release would bring its tail
                                                         * back, past the budget */
            continue;
#endif
        t->v[i].stage = t->v[i].active ? 3 : 0;
    }
    t->nmono = 0;
    t->mono_note = 0;
    t->xp_n = 0;
}

/* engine switch, at each block start (events_block), before any note of the block. The UI writes
 * eng_req and the new engine's P_E0..P_E7 together (IRQ off). The part's sounding voices (released by
 * the preset change) then fade out over XF_BLOCKS blocks on the old engine, rendered with its own
 * parameters (pe_old: an engine never reads another engine's values, which index its tables); only
 * then the engine switches and the notes that came during the fade start on it. A part with nothing
 * sounding switches at once. */
#define XF_BLOCKS 4u                                    /* 4 x 32 samples: 2.9 ms */
static void engine_block(track_t *t)
{
    uint32_t i, any = 0;
    if (t->xf_on || t->eng_req != t->engine) {
        if (!t->xf_on) {
            for (i = 0; i < NVOICE; i++)
                any |= t->v[i].active;
            if (any) {
                t->xf_on = 1;
                t->xf = XF_BLOCKS;
                return;
            }
        } else if (t->xf) {
            return;                                     /* still fading (track_render counts down) */
        }
        for (i = 0; i < NVOICE; i++) {                  /* faded to 0: gone */
            voice_t *v = &t->v[i];
            v->active = v->gate = 0;
            v->stage = 0;
            v->env = v->env_out = 0;
#if STYLE_FRESH_NOTES
            memset(v->s, 0, sizeof v->s);                /* (Dec 23) as at power-on: an engine took the last one's numbers for
                                                          * its own (PROPHET's filter: a click on the first note) */
#endif
        }
        t->engine = eng_idx(t->eng_req);
        eng_mem_claim(t);                               /* its state region, before the waiting notes */
        t->xf_on = 0;
        t->nmono = 0;
        t->mono_note = 0;
        {
            uint32_t n = t->xp_n;
            t->xp_n = 0;
            for (i = 0; i < n; i++)
                trk_note_on(t, t->xp_note[i], t->xp_vel[i]);
        }
    }
    eng_mem_claim(t);                                   /* (an engine set directly: power-on, a test) */
    if (t->engine != ENGI_FM6)                          /* the audio-owned effective patch expires outside FM6 */
        fm6_eff_drop(t);
    for (i = 0; i < 8u; i++)                            /* the engine's own values, for a later fade */
        t->pe_old[i] = t->p[P_E0 + i];
}

/* ENV SYNC (1.5, #175; P_ESYNC, params.c ESYNC_NAMES): ATK DEC REL as note values of the tempo (BPM, or the external
 * clock's measured tempo: fx.c beat_samples, as LFO 2 SYNC). The part's three steps (t->esync_k), made once a block
 * before its voices (track_render), as gen_tables.py makes ENV_LIN / ENV_EXP for a time in ms:
 * the attack's linear step 2^24 CTL / T (rounded), the decay's and release's 1 - e^-x (x = 4.6 CTL / T: ~99 % of the way
 * after T), here as x - x^2/2 + x^3/6 - x^4/24 (x <= 0.33 at the shortest, 1/64T at 240 BPM: under 0.04 % off). The
 * coefficient is Q16 as ENV_EXP's: past ~2 s it is a few units, the time within half of one (4BAR at 90 BPM: 2.5 %).
 * Value 0 (and a time below a block) takes the tables' 0, as with SYNC OFF. OFF: the tables' values, as before (looked
 * up once a block here instead of once a voice in env_tick: the same numbers) */
static uint32_t beat_samples(void);                /* (fx.c) */
_Static_assert(CTL == 32, "esync_one: 4.6 CTL in Q16 is 9646899");
#if FELUCCA_CPU2
#define T_ESYNC(t) ((t)->esync_k)                       /* the part's own (two cores render parts at once) */
#else
static uint32_t esync_k[3];      /* ATK's step, DEC's and REL's coefficient (Q16): the part's, this block (env_tick) */
#define T_ESYNC(t) esync_k                              /* (one core: one for the part rendering, as up to 1.6) */
#endif
OW_RA static uint32_t esync_one(uint32_t quarter, int32_t v, uint32_t i)
{
    uint32_t u = ESYNC_UNITS[esync_idx(v)], T = quarter * u / 96u, x, x2, x3, x4;   /* T: samples */
    if (T < CTL)
        return i ? ENV_EXP[0] : ENV_LIN[0];
    if (!i)
        return ((1u << 24) * CTL + T / 2u) / T;
    x = (9646899u + T / 2u) / T;                        /* 4.6 CTL (CTL 32), Q16, rounded */
    if (x > 49152u)                                     /* (below ~200 samples: 0.75, the series 0.3 % low) */
        x = 49152u;
    x2 = x * x >> 16;
    x3 = x2 * x >> 16;
    x4 = x3 * x >> 16;
    x = x - x2 / 2u + x3 / 6u - x4 / 24u;
    return x < 1u ? 1u : x > 65535u ? 65535u : x;
}
OW_RA static __attribute__((noinline)) void esync_coef(track_t *t)   /* (not inlined: its divides stay out of the
                                                                    * audio ISR's loop over the voices) */
{
    const int16_t *p = t->p;
    if (p[P_ESYNC]) {
        uint32_t q = SK_FAR(beat_samples)();     /* (Dec 10: from RAM, the flash through a pointer) */
        T_ESYNC(t)[0] = esync_one(q, p[P_ATK], 0);
        T_ESYNC(t)[1] = esync_one(q, p[P_DEC], 1);
        T_ESYNC(t)[2] = esync_one(q, p[P_REL], 2);
    } else {                                            /* OFF: the tables, as always */
        T_ESYNC(t)[0] = ENV_LIN[p[P_ATK] & 127];
        T_ESYNC(t)[1] = ENV_EXP[p[P_DEC] & 127];
        T_ESYNC(t)[2] = ENV_EXP[p[P_REL] & 127];
    }
}

/* one control tick (CTL samples) of the amplitude envelope; returns Q15 */
OW_RA static int32_t env_tick(track_t *t, voice_t *v)
{
    const int16_t *p = t->p;
    int32_t sus = (int32_t)p[P_SUS] << 17;              /* Q24 */
    switch (v->stage) {
    case 1:
        v->env += (int32_t)T_ESYNC(t)[0];                  /* ATK's step (esync_coef: the table's, or ENV SYNC's) */
        if (v->env >= (1 << 24)) {
            v->env = 1 << 24;
            v->stage = 2;
        }
        break;
    case 2:
        v->env += mulq16(sus - v->env, T_ESYNC(t)[1]);
        break;
    case 3:
        v->env -= mulq16(v->env, T_ESYNC(t)[2]);
        if (v->env < (ow_trim ? (1 << 24) / 1000 : (1 << 12))) {   /* (TRIM: -60 dB, core.h ow_trim; else -72 dB) */
            v->env = 0;
            v->stage = 0;
            v->active = 0;
        }
        break;
    case 4:                                             /* given up for another part: this block fades it */
#if FM1SK_KILLFADE
        v->env -= ((1 << 24) + FM1SK_KILLFADE - 1) / FM1SK_KILLFADE;         /* (FM-1 SK: over FM1SK_KILLFADE blocks, core.h) */
        if (v->env > 0)
            break;
#endif
        v->env = 0;
        v->stage = 0;
        v->active = 0;
        break;
    default:
        v->env = 0;
        break;
    }
    return v->env >> 9;
}

/* SPREAD (#148, fx.c mix_spread): while T_SPREAD(t) (mix_part sets it for the part it renders), track_render renders
 * the voices of side 0 into the part's spread_buf and the others into out, then adds spread_buf to out: out is every
 * voice, as always (the engines add into either the same way), spread_buf the left ones. A cost per block, none per
 * voice. A buffer per part (the two cores render parts at once, fx.c mix_block) */
#if FELUCCA_CPU2
#define T_SPREAD(t) ((t)->spread_on)
static int32_t spread_buf[NTRK][CTL];
#define SPREAD_BUF(t) spread_buf[C1_PI(t)]
#define SPREAD_CLEAR(t) spread_clear(SPREAD_BUF(t))
#define SPREAD_SUM(out, t) spread_sum(out, SPREAD_BUF(t))
OW_RA static __attribute__((noinline)) void spread_clear(int32_t *sb)
{
    uint32_t i;
    for (i = 0; i < CTL; i++)
        sb[i] = 0;
}
OW_RA static __attribute__((noinline)) void spread_sum(int32_t *out, const int32_t *sb)
{
    uint32_t i;
    for (i = 0; i < CTL; i++)
        out[i] += sb[i];
}
#else                                                   /* one core: one flag and one buffer, as up to 1.6 */
static uint8_t spread_on;
#define T_SPREAD(t) spread_on
static int32_t spread_buf[CTL];
#define SPREAD_BUF(t) spread_buf
#define SPREAD_CLEAR(t) spread_clear()
#define SPREAD_SUM(out, t) spread_sum(out)
OW_RA static __attribute__((noinline)) void spread_clear(void)
{
    uint32_t i;
    for (i = 0; i < CTL; i++)
        spread_buf[i] = 0;
}
OW_RA static __attribute__((noinline)) void spread_sum(int32_t *out)
{
    uint32_t i;
    for (i = 0; i < CTL; i++)
        out[i] += spread_buf[i];
}
#endif

#if FM1SK_UI
/* Hyperlands (Dec 17): STEREO VOICES. With WIDTH up, a POLY or UNISON part's voices each get a
 * side as they start, and keep it: a chord's notes by pitch round the chord's middle (more than 1.5 semitones below:
 * left, above: right, else the middle; a melody of single notes stays in the middle), a unison stack fanned out (left,
 * middle, right in turn); MONO and LEGATO stay centred (WIDTH's widener only). The engines add each voice straight into
 * its group's buffer (no work per voice: v2, the first version's per-voice copy cost ~8 % of every voice on the FM-1):
 * out the middle ones, the part's spread_buf the left, ow_side the right; then out = all three (the middle, as always:
 * the bend, DIST, INSERT and EQ act on it) and ow_side = (left - right) x WIDTH (the side: L = mid + side, R = mid -
 * side, mono safe; fx.c mix_part adds it after the level and PAN). Off with a CIRCUIT bend or an INSERT on the part */
static int32_t ow_side[NTRK][CTL];
static uint8_t ow_st[NTRK];                             /* this block: the part has a side */
static volatile uint8_t ow_stv_off;                     /* (Dec 17, diagnostic: GLO > INFO KNOB 4, not saved) all off */
static int8_t ow_vbus[NTRK][NVOICE];                    /* each voice's group: -1 left, 0 middle, 1 right */
static uint32_t ow_vage[NTRK][NVOICE];
#endif
/* render one block of a part into out (cleared here); returns the voices rendered */
/* Channel bend is live performance state, outside projects/presets. Q8 semitones. */
static int32_t midi_bend_q8[NTRK], midi_bend_target[NTRK];
OW_RA static uint32_t track_render(track_t *t, int32_t *out, uint32_t n)
{
    const engine_t *e = ENGINES[t->engine];
    const int16_t *p = t->p;
    uint32_t i;
    int32_t lfo = mulq15(t->lfo_val, t->lfo_fade);
    /* TUNE in cents: whole 1/16 semitones in the pitch, the rest as a fine factor (no dead zone) */
    int32_t tune = song.g[G_TUNE] >= 0 ? song.g[G_TUNE] * 16 / 100 : -((-song.g[G_TUNE] * 16 + 99) / 100);
    int32_t tune_fine = (song.g[G_TUNE] * 16 - tune * 100) * 2367 / 16000;   /* rest, in 1/4096 (1 ct = 2.367) */
    int32_t bend, bend16, bend_fine;
    uint32_t ti = (uint32_t)(t - trk);
    if (ENGINES[eng_idx(t->eng_req)] == &ENG_DRUM) {
        midi_bend_q8[ti] = midi_bend_target[ti] = 0;
    } else {
        int32_t d = midi_bend_target[ti] - midi_bend_q8[ti];
        /* ~6 ms smoothing, with an exact landing (no permanent small offset). */
        midi_bend_q8[ti] += d > 0 ? (d < 4 ? d : (d + 3) / 4) : (d > -4 ? d : (d - 3) / 4);
    }
    bend = midi_bend_q8[ti];
    bend16 = bend >= 0 ? bend / 16 : -((-bend + 15) / 16);
    bend_fine = (bend - bend16 * 16) * 2367 / 2560;
    uint32_t nr = 0, fade = t->xf_on && t->xf;
    int16_t pe_new[8];
    for (i = 0; i < n; i++)
        out[i] = 0;
    if (MOD(t).on && MOD(t).ldep < 32767)                     /* the matrix's DEPTH (mod.c) */
        lfo = mulq15(lfo, MOD(t).ldep);
    if (T_SPREAD(t))
        SPREAD_CLEAR(t);
    if (fade)                                           /* engine switch: the old engine, its own values */
        for (i = 0; i < 8u; i++) {
            pe_new[i] = t->p[P_E0 + i];
            t->p[P_E0 + i] = t->pe_old[i];
        }
#if FELUCCA_CPU2
    track_lfo_adv(t);                                   /* (the rest of its block after the parts: fx.c mix_block) */
#else
    track_lfo_tick(t);
#endif
    esync_coef(t);                                      /* this block's envelope steps for env_tick (ENV SYNC) */
    if (e->block)                                       /* the engine's per-part work (WHEEL: bars, rotor) */
        e->block(t);
#if FM1SK_UI
    uint32_t vm = e->oneshot ? V_POLY : (uint32_t)p[P_VOICE];   /* (trk_vmode, trk_nvoice: here in RAM, not called) */
    uint32_t nvu = vm == V_UNISON ? (e->poly && e->poly < NVOICE ? e->poly : NVOICE) : 1u;
    int32_t *sd = ow_side[ti % NTRK], *vb = SPREAD_BUF(t), ctr = 0;
    int st = !ow_stv_off && p[P_SPRD] > 0 && (vm == V_POLY || vm == V_UNISON) && !e->oneshot && !bend_id(t) && !p[P_ITYPE];
    ow_st[ti % NTRK] = (uint8_t)st;
    if (st) {
        uint32_t k, cn = 0;
        int32_t cs = 0;
        for (k = 0; k < n; k++)
            sd[k] = vb[k] = 0;
        for (k = 0; k < NVOICE; k++)                    /* the chord's middle: its held notes (a note's side is set as
                                                         * it starts, the chord's notes starting together) */
            if (t->v[k].active && t->v[k].gate) {
                cs += (int32_t)t->v[k].note << 8;
                cn++;
            }
        ctr = cn ? cs / (int32_t)cn : 0;
    }
#endif
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &t->v[i];
        vmod_t m;
        int32_t env, pitch;
        if (!v->active)
            continue;
        {
            env = env_tick(t, v);
            if (e->ownenv && v->active) {               /* the engine's envelopes (FM6): they end the voice */
                if (e->done(t, v)) {
                    v->active = v->gate = 0;
                    v->stage = 0;
                    v->env = v->env_out = 0;
                    continue;
                }
#if FM1SK_KILLFADE
                if (v->stage != 4u) {                   /* (given up: env_tick's fade, FM1SK_KILLFADE) */
#endif
                v->env = 1 << 24;                       /* (the ADSR's release never ends it) */
                env = 32767;
#if FM1SK_KILLFADE
                }
#endif
            }
            if (e->amp)                                 /* the engine's own amplitude curve */
                env = e->amp(t, v, env);
            m.envq15 = e->ownenv ? 0 : env;
            m.amp1 = e->ownenv ? env : mulq15(env, v->vel * 258);
            if (p[P_LD_AMP])
                m.amp1 = mulq15(m.amp1, 32767 - mulq15(p[P_LPOL] ? lfo : (lfo + 32768) >> 1, p[P_LD_AMP] * 258));
            if (fade)                                   /* linear to 0 over the fade */
                m.amp1 = m.amp1 * (int32_t)(t->xf - 1u) / (int32_t)XF_BLOCKS;
            m.amp0 = v->env_out;
            v->env_out = m.amp1;
        }
        if (v->pitch_cur != v->pitch16) {               /* glide */
            int32_t d = v->pitch16 - v->pitch_cur;
            int32_t st = v->gstep ? v->gstep : (int32_t)(ENV_LIN[(p[P_GLIDE] ? p[P_GLIDE] : 40) & 127] >> 14);   /* slide: ~45 ms */
            if (st < 1)
                st = 1;
            v->pitch_cur += d > 0 ? (d < st ? d : st) : (-d < st ? d : -st);
        }
        if (!env && !m.amp0 && v->stage == 2 && !e->sampled)
            continue;                                   /* held at a silent sustain (SUS 0): nothing to render */
        pitch = v->pitch_cur + tune + bend16 + ((lfo * p[P_LD_PIT] * 3) >> 15) + ((m.envq15 * p[P_ED_PIT] * 3) >> 15);
        m.pitch16 = clamp(pitch, 0, 2047);
        m.inc = pitch_inc(m.pitch16);
        int32_t fine = v->fine + tune_fine + bend_fine;
#if FM1SK_UI
        fine += (((lfo * p[P_LD_PIT] * 3) & 32767) * 15) >> 15;   /* (the vibrato's part under 1/16 semitone, or a gentle one
                                                         * is a few 6-cent steps; 14.8 / 4096 a 1/16) */
#endif
        m.fine = fine;
        if (fine)                                        /* residual below 1/16 semitone */
            m.inc += (uint32_t)((int32_t)(m.inc >> 12) * fine);
        m.cutoff = ((lfo * p[P_LD_FLT]) >> 7) + ((m.envq15 * p[P_ED_FLT]) >> 7);
        if (v->vel > 110)                               /* accent opens the filter with the env */
            m.cutoff += (m.envq15 * 24) >> 7;
        m.shape = (64 << 8) + ((lfo * p[P_LD_SHP]) >> 7) + ((m.envq15 * p[P_ED_SHP]) >> 7);
        if (MOD(t).on)                                  /* the modulation matrix (mod.c) */
            mod_voice(t, v, &m, fine);
#if FM1SK_UI
        if (st) {                                       /* STEREO VOICES: straight into its group */
            int8_t *g = &ow_vbus[ti % NTRK][i];
            if (ow_vage[ti % NTRK][i] != v->age) {      /* (a new voice: its side, kept to its end) */
                ow_vage[ti % NTRK][i] = v->age;
                if (vm == V_UNISON) {                   /* a stack: left, middle, right in turn (2: left, right) */
                    uint32_t j = i % nvu;
                    *g = (int8_t)(nvu == 2u ? (j ? 1 : -1) : (int32_t)(j % 3u) - 1);
                } else {                                /* a chord: by pitch round its middle */
                    int32_t d = ((int32_t)v->note << 8) - ctr;
                    *g = (int8_t)(d > 384 ? 1 : d < -384 ? -1 : 0);
                }
            }
            e->render(t, v, *g < 0 ? vb : *g > 0 ? sd : out, n, &m);
            nr++;
            continue;
        }
#endif
        e->render(t, v, T_SPREAD(t) > v->side ? SPREAD_BUF(t) : out, n, &m);   /* (SPREAD: the left ones) */
        nr++;
    }
    if (T_SPREAD(t))
        SPREAD_SUM(out, t);                /* out: every voice; spread_buf: the left ones */
#if FM1SK_UI
    if (st) {                                           /* STEREO VOICES: the middle is all three; the side, left - right */
        uint32_t k;
        int32_t wq = clamp(p[P_SPRD], 0, 127) * 142;   /* Q15: WIDTH / 127 x 0.55: a side's voice ~75 / 25 at most (WIDTH's
                                                         * widener adds its highs on top) */
        for (k = 0; k < n; k++) {
            int32_t l = vb[k], r = sd[k], d = l - r;
            out[k] += l + r;
            sd[k] = ((d >> 8) * wq + (((d & 255) * wq) >> 8)) >> 7;   /* (32 bits: no 64-bit multiply on this chip; in
                                                         * two halves, or the low 8 bits lost are a hiss in the sides) */
        }
    }
#endif
    if (e->post)                                        /* the engine's own effect over the part (ADPCM: its echo) */
        nr += e->post(t, out, n);
    if (fade) {
        for (i = 0; i < 8u; i++)
            t->p[P_E0 + i] = pe_new[i];
        t->xf--;
    }
    return nr;
}
