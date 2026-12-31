/* SPDX-License-Identifier: GPL-3.0-only */
/* The SMK-37's pads, faders and wheels: what they do on each page, and the pads' lights (the scan: smk_board.h; the notes:
 * smk_keys.c). The 37 keys always play, so what the FM-1's keys do on SEQ, PERFORM and ARRANGE the pads do here: a pad
 * stands for that key (smk_vk), and the pages read smk_ui (held) and smk_e (pressed) in place of the keys.
 *            pads 1..8 (top)                          pads 9..16 (bottom)
 *   PATCH, sound pages    < the 16 effects, > they play
 *   SEQ      steps 1..8                               steps 9..16; < > a bar back, on
 *   .. SCALE x1 x2 x3 x4, OCT- OCT+, SLIDE, ACC       COPY PASTE - CLEAR, chance 25 50 75 100 % (drums: the hits, ACC, chance)
 *   PERFORM  the parts A..H                           mute 1..4, LP HP, the effects on / off, FILL; < > part before, next
 *   .. SCALE solo 1..4, SWEEP REPEAT AGAIN TO END
 *   ARRANGE                                           the row's mutes 1..4, 7 copies the row, 8 deletes it
 * SCALE's are there only while it is held; on SEQ a box on the screen shows them then, in the pads' places and colours. */
static uint8_t smk_vk[FM1_NPAD];                         /* the key a held pad stands for, + 1 */

/* ---- the box over the page: the volume or MOD as it turns, the faders, SCALE's pads, KNOB BANK's knobs ---- */
enum { SMK_P_NONE, SMK_P_METER, SMK_P_FADERS, SMK_P_TOOLS, SMK_P_KNOBS };
static struct {
    uint8_t want, shown, pct, tip;                       /* tip: the pad last tapped with SCALE held, + 1 */
    uint32_t ms, sig;
    char name[20];
} smk_pp;
static void smk_meter(const char *name, uint32_t pct)
{
    str_cpy(smk_pp.name, name, sizeof smk_pp.name);
    smk_pp.pct = (uint8_t)pct;
    smk_pp.want = SMK_P_METER;
    smk_pp.ms = fm1_ms;
}

static void smk_say(const char *a, const char *b)        /* (seen on every page: HOME shows no other message) */
{
    ui_say(a, b);
    sv.said = str_hash(7u, ui.msg);
}

static int smk_scale(void) { return (int)((fm1_in.buttons >> panel.btn[B_SCL]) & 1u); }
/* sc, ho: SCALE and PATCH count as held */
static uint8_t smk_mode_is(int sc, int ho)
{
    if (UI_LAYER || UI_MENU || ui.confirm || name_on() || ow_save_on() || ow_glo_on() || ow_rec_on() || ow_fx_on())
        return SMK_KEYS;
    if (ow_mute_on() || ho)
        return sc ? SMK_PERF2 : SMK_PERF;
    if (ow_seq_on()) {
        if (ow.seq_view)
            return ow.spg == 2u ? SMK_ARR : SMK_KEYS;
        if (ow.srec || ((song.rec >> song.sel) & 1u))    /* (recording: everything plays) */
            return SMK_KEYS;
        if (drum_track(TSEL))
            return !ow.wr ? SMK_KEYS : sc ? SMK_DTOOLS : SMK_STEPS;
        return sc ? SMK_TOOLS : SMK_STEPS;
    }
    return ow_pg_on() && !smk_pads_play ? SMK_FX : SMK_KEYS;
}
/* The pads change jobs the moment SCALE or PATCH goes down, so a quick SCALE + pad works. What shows it, the box, the
 * lights and PERFORM's tiles (smk_seen), waits until it is a hold, or a pad was tapped with it: a tap shows nothing. */
static void smk_pads_are(void)
{
    static uint32_t t0;                                  /* SCALE down since (| 1) */
    int sc = smk_scale(), ho = (int)((fm1_in.buttons >> panel.btn[B_HOME]) & 1u);
    if (!sc)
        t0 = 0;
    else if (!t0)
        t0 = (fm1_ms - 1u) | 1u;                         /* (never ahead of the clock) */
    smk_drums = (uint8_t)drum_track(TSEL);
    smk_mode = smk_mode_is(sc, ho);
    smk_seen = smk_mode_is(sc && (ow.sel_combo || fm1_ms - t0 >= ow_hold_ms()), ho && ow.home_t0 && ow.home_combo);
}

/* A page's button closes what is open as it goes down and opens its page as it is let go (held, its hold page). Between
 * the two the page underneath would show, HOME most often: the screen and the lights keep what they had. Once a frame,
 * before both; 1: they wait. (SEQ opens at once, REC and SCALE open no page: not among them) */
static uint32_t smk_view(void)
{
    uint32_t v = ow_mute_on() ? 1u : ow_fx_on() ? 2u : ow_save_on() ? 3u : ow_glo_on() ? 4u : ow_rec_on() ? 5u : 0u;
    v |= (ow_seq_on() ? 64u | (uint32_t)ow.seq_view << 5 | (uint32_t)ow.spg << 7 : op.pg ? op.pg : (uint32_t)OP_HOME) << 3;
    return v | (uint32_t)(ui.ml.on != 0) << 16 | (uint32_t)(UI_LAYER != 0) << 17 | (uint32_t)(ui.confirm != 0) << 18;
}
static uint32_t smk_drawn;                                 /* what the screen shows */
static void smk_waits(void)
{
    static const uint8_t B[] = {B_HOME, B_ENV, B_FX, B_EDIT, B_LFO, B_ARP, B_GLO, B_SAVE};
    static uint32_t t0, mid;                             /* pressed at; what the press uncovered, + 1 */
    uint32_t k, b = 0, v = smk_view();
    for (k = 0; k < sizeof B; k++)
        b |= 1u << panel.btn[B[k]];
    if (!(fm1_in.buttons & b)) {
        t0 = mid = 0;
    } else {
        if (!t0)
            t0 = (fm1_ms - 1u) | 1u;                         /* (never ahead of the clock) */
        if (!mid && v != smk_drawn && fm1_ms - t0 < 100u)
            mid = v + 1u;
    }
    smk_wait = mid == v + 1u && fm1_ms - t0 < 1000u && !((ow.home_t0 && ow.home_combo) || (ow.fx_t0 && ow.fx_combo) || (ow.glo_t0 && ow.glo_combo));
    if (!smk_wait)
        smk_drawn = v;
}

/* the FM-1's key a pad stands for on the page (ow_ui.c's own numbers); 27: none, the pad does its job at once */
static uint32_t smk_key_for(uint32_t mode, uint32_t p)
{
    switch (mode) {
    case SMK_STEPS: return smk_drums ? ow_key(0, p) : 27u;
    case SMK_TOOLS: return p == 8u || p == 9u ? ow_key(1, p) : p == 11u ? ow_key(1, 10) : 27u;
    case SMK_PERF: return p < 8u ? 27u : p < 12u ? ow_key(0, p - 8u) : ow_key(1, p == 12u ? 0u : p == 13u ? 1u : p == 14u ? 9u : 8u);
    case SMK_PERF2: return p < 4u ? ow_key(0, 4u + p) : p == 4u ? ow_key(1, 2) : 27u;
    case SMK_ARR: return p < 8u ? 27u : p < 12u ? ow_key(0, p - 8u) : p >= 14u ? ow_key(1, p - 14u) : 27u;
    default: return 27u;
    }
}
/* SCALE held on SEQ: pad p's change to the chosen step (drums: to the chosen hit only) */
static void smk_tool_does(uint32_t p)
{
    track_t *t = TSEL;
    step_t *s = ow.sel >= 0 ? &t->step[ow.sel] : 0;
    ds_hit_t h;
    uint32_t n;
    if (!s || (smk_drums && !ow_lget(s, ow.sel_lane, &h)))
        return;                                          /* (the box says what to do) */
    if (!smk_drums && p >= 4u && p < 8u) {
        ow_synth_black(p - 1u);                          /* OCT- OCT+ SLIDE ACC */
        return;
    }
    ow_edit_begin(t);
    if (smk_drums) {                                     /* (ow_ledit steps through them: as often as it takes) */
        if (p == 7u)
            ow_ledit(t, (uint32_t)ow.sel, ow.sel_lane, OW_DACC, 0);
        for (n = 0; n < 3u && ow_lget(s, ow.sel_lane, &h) && p < 4u && h.roll != p + 1u; n++)
            ow_ledit(t, (uint32_t)ow.sel, ow.sel_lane, OW_DROLL, 0);
        for (n = 0; n < 3u && ow_lget(s, ow.sel_lane, &h) && p >= 12u && ow_hchance(&h) != (p - 11u) * 25u; n++)
            ow_ledit(t, (uint32_t)ow.sel, ow.sel_lane, OW_DCHANCE, 0);
    } else if (p < 4u)
        step_set_ratchet(s, p + 1u);
    else if (p >= 12u)
        step_set_chance(s, (p - 11u) * 25u);
    ow_edit_end(t);
}
static void smk_pad_does(uint32_t mode, uint32_t p)
{
    if (mode == SMK_TOOLS || mode == SMK_DTOOLS)
        smk_tool_does(p);
    if (mode == SMK_FX && p + 1u < CE_COUNT) {
        bend_pick(TSEL, (int16_t)((uint32_t)TSEL->p[P_SLCR] == p + 1u ? 0u : p + 1u));
    } else if (mode == SMK_PERF && p < 8u) {
        if (arr_sec_used(p))
            ar_part(p);
        else
            ui_message(ow_arr_any() ? "UNUSED PART" : "MAKE PARTS IN SEQ, SECTIONS");
    } else if (mode == SMK_PERF2 && p == 6u) {
        ar_part_again();
    } else if (mode == SMK_PERF2 && (p == 5u || p == 7u)) {
        if (!arr_song())
            ui_message("NEEDS AN ARRANGEMENT");
        else if (p == 5u)
            ar_repeat();
        else
            ow_song_key(10);
    } else if (mode == SMK_STEPS && !smk_drums) {        /* a synth's step chosen: a key puts its note there */
        uint32_t i = ow.bar * 16u + p;
        if (i < ow_len()) {
            ow.sel = (int16_t)i;
            ow.added = 0;
            if (TSEL->step[i].time == ST_NOTE && TSEL->step[i].n && !song.playing)
                ow_audition_later(i);
        }
    }
    ui.force = 1;
}

/* a drum played: ENV and SEQ are about that one now (in SEQ's PLAY the page stays as it is) */
static void smk_drum_pick(void)
{
    uint32_t L = smk_dhit;
    if (!L)
        return;
    smk_dhit = 0;
    if (!smk_drums || --L >= OW_NDL)
        return;
    if (ow_seq_on() && !ow.seq_view) {
        if (!ow.wr || ow.bank * 8u + ow.lane == L)
            return;
        ow.bank = (uint8_t)(L / 8u);
        ow.lane = (uint8_t)(L % 8u);
        ui.force = 1;
    }
    ow_dk_key[song.sel % NTRK] = (uint8_t)L;
    ow_dk_sel[song.sel % NTRK] = (uint8_t)(drum_lane((uint8_t)ow_lnote(L)) % DV_NLANE);
}

/* ---- the faders ---- */
/* the selected track's sound: SHAPE, the ENV page's four (drums: those of the drum played last); SOUND, the four that say
 * most about how it is made; EFFECTS; and the four tracks' VOLUMES. FADER BANK turns to the next. Where a fader stands says nothing
 * about the value (another track, a knob): moving it takes the value along from where it is, the more the nearer the fader
 * comes to its end, so nothing jumps, and at either end both agree again */
enum { SMK_F_SHAPE, SMK_F_SOUND, SMK_F_FX, SMK_F_VOL, SMK_NBANK };
static const char *const SMK_FD_NAME[SMK_NBANK] = {"SHAPE", "SOUND", "EFFECTS", "VOLUMES"};
static struct {
    uint8_t bank, ready, last, at[4];                    /* last: the one moved last (4 none) */
    int16_t set[4];                                      /* the value each left behind */
    uint16_t of[4];                                      /* .. of what (a parameter, of a track) */
    float pos[4];                                        /* .. as 0 .. 127, with what the value rounds off */
} smk_fd;
static uint32_t smk_fader_bank(void) { return smk_fd.bank != SMK_F_VOL; }
typedef struct {
    uint32_t id;                                         /* a parameter, a drum's OP_D*, 0xFF: none */
    const char *lb;
    int32_t min, max, v;
    track_t *t;
} smk_fdv_t;
static uint32_t smk_fd_more(track_t *t, uint32_t k)      /* SOUND's k-th */
{
    static const struct { uint8_t e, id[4]; } UNI[] = {  /* the filter's three, then what changes the tone most */
        {ENGI_P600, {4, 5, 7, 6}}, {ENGI_JUNO, {4, 5, 6, 2}}, {ENGI_JP, {4, 5, 6, 1}}, {ENGI_FMINI, {0, 1, 2, 6}},
#if FM1SK_OBV
        {ENGI_OBV, {0, 1, 2, 6}},
#endif
    };
    uint32_t e = t->eng_req % NENGINES, i, j, n = 0;
    for (i = 0; i < sizeof UNI / sizeof UNI[0]; i++)
        if (UNI[i].e == e)
            return P_E0 + UNI[i].id[k];
    for (i = 0; i < 8u; i++) {                           /* any other: its sliding ones that SHAPE has not */
        const param_desc_t *d = track_desc(t, P_E0 + i);
        if (d->fmt == F_ENUM || str_eq(d->label, "-"))
            continue;
        for (j = 0; j < 4u && (drum_track(t) || ENGINES[e]->knob[j] != P_E0 + i); j++)
            ;
        if (j == 4u && n++ == k)
            return P_E0 + i;
    }
    return k == n ? P_SPRD : 0xFFu;  /* (one to spare: WIDTH) */
}
static void smk_fd_of(uint32_t k, smk_fdv_t *f)
{
    static const uint8_t FX[4] = {P_CHOR, P_DLY, P_REV, P_SLRATE};
    static const char *const FXN[4] = {"CHORUS", "DELAY", "REVERB", STYLE_EFFECT_TITLE};
    static const char *const TR[4] = {"TRACK 1", "TRACK 2", "TRACK 3", "TRACK 4"};
    track_t *t = smk_fd.bank == SMK_F_VOL ? &trk[k] : TSEL;
    const param_desc_t *d;
    f->t = t;
    if (smk_fd.bank == SMK_F_SHAPE) {
        uint8_t pg = op.pg;
        op.pg = OP_ENV;
        f->id = ow_pg_id(k, &f->lb);
        op.pg = pg;
        if (f->id == OP_DTUNE || f->id == OP_DDEC || f->id == OP_DTONE) {
            f->min = f->id == OP_DTUNE ? -12 : -64;
            f->max = f->id == OP_DTUNE ? 12 : 63;
            f->v = ow_dk[trk_index(t) % NPART][ow_dk_sel[trk_index(t) % NTRK] % DV_NLANE][f->id == OP_DTUNE ? DK_TUNE : f->id == OP_DDEC ? DK_DECAY : DK_TONE];
            return;
        }
    } else {
        f->id = smk_fd.bank == SMK_F_VOL ? P_LEVEL : smk_fd.bank == SMK_F_FX ? FX[k] : smk_fd_more(t, k);
        f->lb = smk_fd.bank == SMK_F_VOL ? TR[k] : smk_fd.bank == SMK_F_FX ? FXN[k] : f->id == P_SPRD ? "WIDTH" :
                f->id != 0xFFu ? ow_long(track_desc(t, f->id)->label) : "";
        if (smk_fd.bank == SMK_F_SOUND && ow_uni(t) >= 0) {   /* (as EDIT's pages name it) */
            uint32_t i;
            for (i = 0; i < 16u; i++)
                if (OW_UNI[ow_uni(t)][i >> 2][i & 3u].id == f->id)
                    f->lb = OW_UNI[ow_uni(t)][i >> 2][i & 3u].lb;
        }
    }
    if (f->id >= P_COUNT) {
        f->id = 0xFFu;
        f->lb = "";
        f->min = f->v = 0;
        f->max = 1;
        return;
    }
    d = track_desc(t, f->id);
    f->min = d->min;
    f->max = d->max > d->min ? d->max : d->min + 1;
    f->v = f->id == P_SLRATE ? 127 - t->p[P_SLRATE] : t->p[f->id];   /* (the effect's: stored as its dry share) */
}
static void smk_fd_put(const smk_fdv_t *f, int32_t v)
{
    track_t *t = f->t;
    if (f->id == OP_DTUNE || f->id == OP_DDEC || f->id == OP_DTONE) {
        ow_dk[trk_index(t) % NPART][ow_dk_sel[trk_index(t) % NTRK] % DV_NLANE][f->id == OP_DTUNE ? DK_TUNE : f->id == OP_DDEC ? DK_DECAY : DK_TONE] = (int8_t)v;
        return;
    }
    if (f->id == P_SLRATE)
        v = 127 - v;
    t->p[f->id] = (int16_t)v;
    motion_capture(t, f->id, (int16_t)v);
}
static void smk_fd_text(const smk_fdv_t *f, char *b)     /* the value as the pages show it (b: 16) */
{
    const char *unit = "", *lb;
    if (f->id == 0xFFu) {
        b[0] = 0;
    } else if (smk_fd.bank == SMK_F_SHAPE) {
        uint8_t pg = op.pg;
        char v[24];
        uint32_t k;
        op.pg = OP_ENV;
        for (k = 0; k < 4u && ow_pg_id(k, &lb) != f->id; k++)
            ;
        (void)ow_pg_kval(k & 3u, &lb, v);
        op.pg = pg;
        str_cpy(b, v, 16);
    } else if (smk_fd.bank == SMK_F_SOUND && f->id != P_SPRD) {
        param_format(track_desc(f->t, f->id), f->v, b, &unit);
        str_cpy(b + str_len(b), unit, 16 - str_len(b));
    } else
        ow_vol(b, f->v);
}
static void smk_faders(void)
{
    uint32_t k;
    for (k = 0; k < 4u; k++) {
        int32_t v = fm1_in.fader[k], was = smk_fd.at[k], n;
        smk_fdv_t f;
        uint16_t of;
        if (!smk_fd.ready || v == was)
            continue;
        smk_fd.at[k] = (uint8_t)v;
        smk_fd_of(k, &f);
        smk_fd.last = (uint8_t)k;
        smk_pp.want = SMK_P_FADERS;
        smk_pp.ms = fm1_ms;
        if (f.id == 0xFFu)
            continue;
        of = (uint16_t)(f.id | trk_index(f.t) << 8 | (uint32_t)smk_fd.bank << 10 |
                        (drum_track(f.t) ? (ow_dk_sel[trk_index(f.t) % NTRK] % DV_NLANE + 1u) << 12 : 0u));
        if (of != smk_fd.of[k] || f.v != smk_fd.set[k]) {   /* (something else set it since) */
            smk_fd.of[k] = of;
            smk_fd.pos[k] = (float)(f.v - f.min) * 127.0f / (float)(f.max - f.min);
        }
        smk_fd.pos[k] = v > was ? smk_fd.pos[k] + (127.0f - smk_fd.pos[k]) * (float)(v - was) / (float)(127 - was)
                                : smk_fd.pos[k] * (float)v / (float)was;
        n = clamp(f.min + (int32_t)(smk_fd.pos[k] * (float)(f.max - f.min) * (1.0f / 127.0f) + .5f), f.min, f.max);
        smk_fd.set[k] = (int16_t)n;
        if (n != f.v)
            smk_fd_put(&f, n);
    }
    if (!smk_fd.ready && fm1_ms > 1000u) {               /* (where they stand at power-on is no move) */
        for (k = 0; k < 4u; k++)
            smk_fd.at[k] = fm1_in.fader[k];
        smk_fd.last = 4;
        smk_fd.ready = 1;
    }
}

/* ---- the wheels ---- */
/* PITCH: the selected track up or down 2 semitones, back at rest. MOD: the sound's own movement, what its LFO is set to move
 * (its DEST), as far as the wheel is up, on top of what the sound does by itself and never saved; a sound that has given the
 * MOD wheel a job of its own keeps that. PITCH rests where it stands at power-on; how far each turns is learned as it is
 * turned (the readings differ from one keyboard to the next). MOD's reading falls as it is pushed up, over about 155 of its
 * 1024 (629 .. 474 on a Pro): full is at first SMK_MODWAY below its rest */
#define SMK_MODWAY 130
#define SMK_BEND 512                                     /* 2 semitones, Q8 */
static struct {
    uint8_t ready, mod, mtrk, btrk;                      /* the MOD wheel 0..127; the tracks they act on, + 1 */
    int16_t bend;
    int32_t rest, base, top, up, down, last[2];
    uint32_t still;
} smk_wh;
#define SMK_MODRATE 90                                   /* a RATE: 5.7 a second */
static int smk_lfo_idle(const track_t *t)                /* the sound does not use its LFO (or too little to hear) */
{
    uint32_t k;
    for (k = 0; k < NMSLOT; k++)
        if (t->p[P_M1SRC + 3u * k] == MS_LFO && t->p[P_M1DST + 3u * k] && t->p[P_M1AMT + 3u * k])
            return 0;
    return !t->p[P_LSYNC] && t->p[P_LD_PIT] < 4 && t->p[P_LD_FLT] < 4 && t->p[P_LD_AMP] < 4;
}
static int smk_mod_own(const track_t *t)                 /* the sound uses the MOD wheel itself (to let an idle LFO in is no use) */
{
    uint32_t k;
    if (ENGINES[eng_idx(t->eng_req)] == &ENG_FMINI)
        return 1;
    for (k = 0; k < NMSLOT; k++)
        if (t->p[P_M1SRC + 3u * k] == MS_MODW && t->p[P_M1DST + 3u * k] && t->p[P_M1AMT + 3u * k] &&
            (t->p[P_M1DST + 3u * k] != MD_DEPTH || !smk_lfo_idle(t)))
            return 1;
    return 0;
}
static void smk_mod_set(track_t *t, uint32_t v)
{
    uint32_t k = trk_index(t), d = 0, top;
    if (v && !smk_mod_own(t)) {
        d = ow_lfo_dest(t);
        top = d == MD_PITCH ? 6u : d == MD_AMP ? 56u : d <= MD_SHP ? 44u : 36u;   /* (PITCH: about a semitone) */
        smk_mv_a[k] = (uint8_t)(1u + v * (top - 1u) / 127u);
    } else
        smk_mv_a[k] = 0;
    smk_mv_d[k] = (uint8_t)d;
    smk_mv_r[k] = v && smk_lfo_idle(t) ? SMK_MODRATE : 0u;
}
static void smk_wheels(void)
{
    int32_t p = fm1_in.wheel[0], m = fm1_in.wheel[1], d, a, b, v;
    if (!smk_wh.ready) {
        if (p > smk_wh.last[0] + 3 || p < smk_wh.last[0] - 3 || m > smk_wh.last[1] + 3 || m < smk_wh.last[1] - 3) {
            smk_wh.last[0] = p;
            smk_wh.last[1] = m;
            smk_wh.still = fm1_ms;
        }
        if (fm1_ms < 1000u || fm1_ms - smk_wh.still < 300u)
            return;
        smk_wh.rest = p;
        smk_wh.base = m > 560 ? m : 600;                 /* (lower: it was up at power-on) */
        smk_wh.top = smk_wh.base - SMK_MODWAY;
        smk_wh.up = smk_wh.down = 110;
        smk_wh.ready = 1;
    }
    d = p - smk_wh.rest;
    a = d < 0 ? -d : d;
    {
        int32_t *far = d < 0 ? &smk_wh.down : &smk_wh.up;
        if (a * 15 / 16 > *far)
            *far = a * 15 / 16;
        b = a <= 12 || smk_drums ? 0 : clamp((a - 12) * SMK_BEND / (*far - 12), 0, SMK_BEND);
    }
    if (d < 0)
        b = -b;
    if (smk_wh.btrk && smk_wh.btrk != song.sel + 1u) {   /* (another track: the one before goes back) */
        midi_bend_target[smk_wh.btrk - 1u] = 0;
        smk_wh.btrk = 0;
        smk_wh.bend = 0;
    }
    if (b != smk_wh.bend && (!b || b == SMK_BEND || b == -SMK_BEND || b - smk_wh.bend > 3 || smk_wh.bend - b > 3)) {
        smk_wh.bend = (int16_t)b;
        smk_wh.btrk = (uint8_t)(song.sel + 1u);
        midi_bend_target[song.sel] = b;
    }
    if (m > smk_wh.base)
        smk_wh.base = m;
    if (m < smk_wh.top)
        smk_wh.top = m;
    v = clamp((smk_wh.base - m - 10) * 127 / (smk_wh.base - smk_wh.top - 20), 0, 127);
    if (smk_wh.mtrk && smk_wh.mtrk != song.sel + 1u) {
        track_t *t = &trk[smk_wh.mtrk - 1u];
        t->mw = 0;
        smk_mod_set(t, 0);
        smk_wh.mtrk = 0;                                 /* (the new one: once the wheel moves) */
    }
    if (v != smk_wh.mod && (!v || v == 127 || v > smk_wh.mod + 1 || v < smk_wh.mod - 1)) {
        char c[24] = "MOD: ";
        smk_wh.mod = (uint8_t)v;
        smk_wh.mtrk = v ? (uint8_t)(song.sel + 1u) : 0u;
        TSEL->mw = (uint8_t)v;
        smk_mod_set(TSEL, (uint32_t)v);
        if (smk_mod_own(TSEL))
            str_cpy(c, "MOD", sizeof c);
        else
            str_cpy(c + 5, ow_mname(TSEL, ow_lfo_dest(TSEL)), sizeof c - 5);
        smk_meter(c, (uint32_t)v * 100u / 127u);
    } else if (smk_wh.mtrk)
        smk_mod_set(TSEL, smk_wh.mod);                   /* (another sound, or DEST turned) */
}

/* ---- KNOB BANK held: the four tracks at once ---- */
/* K1..K4: each track's TONE (fx.c smk_tone_run), K5..K8: how much of its effect. Both saved with the song */
static struct { uint8_t on, used, last; uint32_t t0; } smk_kb;   /* last: the knob turned last (8: none) */
static uint32_t smk_knobs_on(void) { return smk_kb.on; }
static int32_t smk_kb_turn(uint32_t k)                   /* K1..K8's turns (not panel_enc: no page takes them as its own) */
{
    static const uint8_t R[7] = {EN_K1, EN_K1 + 1, EN_K1 + 2, EN_K1 + 3, EN_SELECT, EN_PRESET, EN_ALGO};
    int32_t s = k < 7u ? fm1_enc_take(panel.enc[R[k]]) * panel.dir[R[k]] : fm1_enc_take(SMK_ENC_VOLUME);
    if (s)
        panel_moved = 1;
    return s;
}
static void smk_knob_bank(void)
{
    uint32_t k, down = (fm1_in.buttons >> FM1_BTN_KBANK) & 1u && !UI_MENU && !ui.confirm && !name_on();
    int32_t s, v, was;
    if (!down) {
        if (smk_kb.on) {
            if (!smk_kb.used && fm1_ms - smk_kb.t0 < ow_hold_ms())
                smk_say("HOLD IT, ", "TURN K1-K8");
            if (smk_pp.want == SMK_P_KNOBS)
                smk_pp.want = SMK_P_NONE;
        }
        smk_kb.on = 0;
        return;
    }
    if (!smk_kb.on) {
        smk_kb.on = 1;
        smk_kb.used = 0;
        smk_kb.last = 8;
        smk_kb.t0 = fm1_ms;
    }
    for (k = 0; k < 8u; k++) {
        track_t *t = &trk[k & 3u];
        if ((s = smk_kb_turn(k)) == 0)
            continue;
        smk_kb.used = 1;
        smk_kb.last = (uint8_t)k;
        if (k < 4u) {
            was = t->p[P_TONE];
            v = clamp(was + accel(EN_K1 + k, s, 127), -64, 63);
            t->p[P_TONE] = (int16_t)((was < 0 && v > 0) || (was > 0 && v < 0) ? 0 : v);   /* (it stops at the middle: as it was) */
        } else if (t->p[P_SLCR]) {
            v = clamp(127 - t->p[P_SLRATE] + accel(EN_K1 + (k & 3u), s, 127), 0, 127);
            t->p[P_SLRATE] = (int16_t)(127 - v);         /* (stored as its dry share) */
            motion_capture(t, P_SLRATE, t->p[P_SLRATE]);
        }
    }
    if (smk_kb.used || fm1_ms - smk_kb.t0 >= ow_hold_ms()) {
        smk_pp.want = SMK_P_KNOBS;
        smk_pp.ms = fm1_ms;
    }
}

/* ---- once a pass of the main loop, before the pages ---- */
static void smk_pass(uint32_t own, uint32_t pressed)
{
    uint32_t hit = smk_take(&smk_ui_hit), p, k, m;
    int32_t d = (int32_t)((own >> FM1_BTN_RIGHT) & 1u) - (int32_t)((own >> FM1_BTN_LEFT) & 1u);
    smk_oe = smk_take(&smk_out_hit);
    /* (a press starts its own time: one let go while the screen slept must not make the next a hold) */
    if ((pressed >> panel.btn[B_HOME]) & 1u)
        ow.home_t0 = 0;
    if ((pressed >> panel.btn[B_FX]) & 1u)
        ow.fx_t0 = 0;
    if ((pressed >> panel.btn[B_EDIT]) & 1u)
        ow.ed_t0 = 0;
    if ((pressed >> panel.btn[B_GLO]) & 1u)
        ow.glo_t0 = 0;
    smk_pads_are();
    m = smk_mode;
    fm1_vel_mode = (uint8_t)((ow_prefs >> 3) & 3u);      /* (GLO, AUDIO: VELOCITY) */
    smk_e = 0;
    for (p = 0; p < FM1_NPAD; p++) {
        if (!((hit >> p) & 1u) || m == SMK_KEYS)
            continue;
        if (m == SMK_TOOLS || m == SMK_DTOOLS)
            smk_pp.tip = (uint8_t)(p + 1u);
        if (smk_scale())
            ow.sel_combo = 1;                            /* (SCALE let go is no tap) */
        if (m == SMK_PERF || m == SMK_PERF2)
            ow.home_combo = 1;
        if ((m == SMK_STEPS || m == SMK_TOOLS || m == SMK_DTOOLS) && chain_busy()) {
            ui_message("STOP TO EDIT");
            continue;
        }
        k = smk_key_for(m, p);
        if (k < 27u) {
            smk_e |= 1u << k;
            smk_vk[p] = (uint8_t)(k + 1u);
        } else
            smk_pad_does(m, p);
    }
    for (p = 0, k = 0; p < FM1_NPAD; p++)
        if (!((smk_ui_down >> p) & 1u))
            smk_vk[p] = 0;
        else if (smk_vk[p])
            k |= 1u << (smk_vk[p] - 1u);
    smk_ui = k;
    smk_drum_pick();
    if (d && (m == SMK_PERF || m == SMK_PERF2)) {
        ow.home_combo = 1;
        ar_part_step(d);
        ui.force = 1;
    } else if (d && ow_seq_on() && !UI_MENU && !ui.confirm) {   /* SEQ: the bar; SECTIONS, ARRANGE: the section, the row */
        if (!ow.seq_view)
            ow_knob(0, d);
        else if (ow.spg)
            ow_song_knob(0, d);
        ui.hot_col = 0;
        ui.hot_t = 40;
    } else if (d && ow_pg_on()) {
        smk_pads_play = d > 0;
        smk_say("PADS: ", d < 0 ? STYLE_EFFECT_TITLE : smk_drums ? "DRUMS" : "NOTES");
    }
    if ((own >> FM1_BTN_FBANK) & 1u) {
        smk_fd.bank = (uint8_t)((smk_fd.bank + 1u) % SMK_NBANK);
        smk_fd.last = 4;
        smk_pp.want = SMK_P_FADERS;                      /* (what they set now) */
        smk_pp.ms = fm1_ms;
    }
    smk_faders();
    smk_wheels();
    smk_knob_bank();                                     /* (last: its box over the others') */
}

/* ---- the lights ---- */
static int smk_fill_on(void) { return fl.st || fl.req; }
/* SCALE held on SEQ: pad p's light, its colour and what its place on the screen says. A setting's pad is lit when the step
 * has it; one that acts lights while it is held */
static uint32_t smk_tool(uint32_t p, const char **lb, uint32_t *hue)
{
    static const char *const LB[16] = {"x1", "x2", "x3", "x4", "-", "+", "", "", "", "", "", "", "25", "50", "75", "100"};
    static const uint8_t HUE[16] = {SMK_C_YELLOW, SMK_C_YELLOW, SMK_C_YELLOW, SMK_C_YELLOW, SMK_C_TEAL, SMK_C_TEAL, SMK_C_VIOLET, SMK_C_ORANGE,
                                    SMK_C_BLUE, SMK_C_BLUE, 0, SMK_C_RED, SMK_C_CREAM, SMK_C_CREAM, SMK_C_CREAM, SMK_C_CREAM};
    const step_t *s = ow.sel >= 0 ? &TSEL->step[ow.sel] : 0;
    ds_hit_t h = {0, 0, 0, 1, 96};
    int there = s && (smk_drums ? ow_lget(s, ow.sel_lane, &h) : s->time == ST_NOTE && s->n), on;
    *lb = LB[p];
    *hue = HUE[p];
    if (p == 10u || (smk_drums && ((p >= 4u && p < 7u) || (p >= 8u && p < 12u)))) {
        *lb = "";
        return SMK_L_OFF;
    }
    if (p == 9u ? !ow.clip_kind : !there && p != 8u)
        return SMK_L_DIM;
    on = p < 4u ? (smk_drums ? h.roll : step_ratchet(s)) == p + 1u : p == 6u ? (s->flags & SF_SLIDE) != 0 :
         p == 7u ? (smk_drums ? h.acc : (s->flags & SF_ACCENT) != 0) :
         p >= 12u ? (smk_drums ? ow_hchance(&h) : step_chance(s)) == (p - 11u) * 25u : (int)((smk_ui_down >> p) & 1u);
    if (p == 6u || p == 7u)
        *lb = on ? "ON" : "OFF";
    return on ? SMK_L_ON : SMK_L_DIM2;
}

/* a track's colour for its pads' lights: B & W (GLO, SCREEN) is the screen's only */
#ifdef STYLE_LOOK
#define SMK_TRKC(k) pg_trk_lit(k)
#else
#define SMK_TRKC(k) OW_TRKC(k)
#endif
/* each pad's: SMK_L_*, its colour in smk_col. NULL: they play, and show the notes as the keys' lights would (smk_panel.c) */
static const uint8_t *smk_lights(void)
{
    static uint8_t l[FM1_NPAD];
    const track_t *t = TSEL;
    uint32_t p, m = smk_seen, now = ar_sec_now(), nxt = ar_sec_next();
#define SMK_IF(x) ((x) ? SMK_L_ON : SMK_L_DIM2)
    for (p = 0; p < FM1_NPAD; p++) {
        uint8_t v = SMK_L_OFF;
        smk_col[p] = SMK_TRKC(song.sel);                  /* (the selected track's, unless its job has one) */
        if (m == SMK_KEYS)
            continue;
        if (m == SMK_FX) {
            v = p + 1u >= CE_COUNT ? SMK_L_OFF :             /* (a style with fewer than 16 effects) */
                (uint32_t)t->p[P_SLCR] == p + 1u ? (bend_off ? SMK_L_MID : SMK_L_ON) : SMK_L_DIM;
        } else if (m == SMK_PERF || (m == SMK_PERF2 && p >= 8u)) {
            if (p < 8u) {                                /* a part: playing, lit (breathing while it stays); next: it blinks */
                smk_col[p] = SMK_PAL[SMK_C_PART + p];
                v = !arr_sec_used(p) ? SMK_L_OFF : p == nxt ? SMK_L_BLINK : p == now ? (ar_holds() ? SMK_L_BREATHE : SMK_L_ON) : SMK_L_DIM2;
            } else if (m == SMK_PERF2) {
                v = SMK_L_OFF;
            } else if (p < 12u) {                        /* a track: lit while it is to be heard */
                smk_col[p] = SMK_TRKC(p - 8u);
                v = (ow_quiet >> (p - 8u)) & 1u ? SMK_L_DIM : SMK_L_ON;
            } else {
                smk_col[p] = SMK_PAL[SMK_PERF_HUE[p - 12u]];
                v = SMK_IF(p < 14u ? (smk_ui >> ow_key(1, p - 12u)) & 1u : p == 14u ? bend_all || (!bend_off && ow_cx_any()) : (uint32_t)smk_fill_on());
            }
        } else if (m == SMK_PERF2) {
            smk_col[p] = p < 4u ? SMK_TRKC(p) : SMK_PAL[SMK_PERF_HUE[p]];
            if (p < 4u)
                v = SMK_IF((ow.solo >> p) & 1u);
            else if (p == 4u)
                v = SMK_IF((smk_ui >> ow_key(1, 2)) & 1u);
            else if (p == 6u || arr_song())
                v = SMK_IF(p == 5u && ar.extra);
        } else if (m == SMK_ARR) {
            if (p >= 8u && p < 12u && ow.arow < arr.nrow) {
                smk_col[p] = SMK_TRKC(p - 8u);
                v = (arr.row[ow.arow].mute >> (p - 8u)) & 1u ? SMK_L_DIM : SMK_L_ON;
            } else if (p >= 14u && arr.nrow) {
                smk_col[p] = SMK_PAL[p == 14u ? SMK_C_BLUE : SMK_C_RED];
                v = SMK_L_DIM2;
            }
        } else if (m == SMK_STEPS) {
            uint32_t i = ow.bar * 16u + p;
            if (i < ow_len()) {
                const step_t *s = &t->step[i];
                int on = smk_drums ? (int)((ow_lanes(s) >> ow_glane()) & 1u) : s->time == ST_NOTE && s->n;
                v = on ? SMK_L_ON : p % 4u ? SMK_L_DIM : SMK_L_DIM2;
                if (song.playing && t->seq_idx == i)     /* (the playhead: a lit step goes dark, a dark one lights) */
                    v = on ? SMK_L_DIM : SMK_L_MID;
                if (ow.sel == (int32_t)i)
                    v = SMK_L_BREATHE;
            }
        } else {
            const char *lb;
            uint32_t hue;
            v = (uint8_t)smk_tool(p, &lb, &hue);
            smk_col[p] = SMK_PAL[hue];
        }
        l[p] = v;
    }
    return m == SMK_KEYS ? 0 : l;
}

/* ---- the box's picture ---- */
#define SMK_BY 90                                        /* SCALE's: 240 wide */
#define SMK_BH 118
#define SMK_KY 92                                        /* KNOB BANK's: down to the bottom */
static void smk_box_at(int32_t *r)                       /* x y w h: ours, else OCT's bank box; none: 0 */
{
    static const int16_t R[5][4] = {{0, 0, 0, 0}, {40, 84, 160, 62}, {0, 72, 240, 104}, {0, SMK_BY, 240, SMK_BH}, {0, SMK_BY, 240, SMK_BH}};
    static const int16_t BANK[4] = {OW_BANK_X, OW_BANK_Y, OW_BANK_W, OW_BANK_H};
    uint32_t k;
    for (k = 0; k < 4u; k++)
        r[k] = !smk_pp.shown && ow.bank_t ? BANK[k] : R[smk_pp.shown][k];
}
static void smk_paint_tools(int32_t x, int32_t y)
{
    static const struct { uint8_t x, r, c, w; const char *s; } HD[] = {   /* what each colour is, over its pads */
        {4, 0, SMK_C_YELLOW, 116, "HITS"}, {120, 0, SMK_C_TEAL, 58, "OCTAVE"}, {175, 0, SMK_C_VIOLET, 32, "SLIDE"},
        {211, 0, SMK_C_ORANGE, 26, "ACC"}, {1, 1, SMK_C_BLUE, 31, "COPY"}, {37, 1, SMK_C_BLUE, 35, "PASTE"},
        {86, 1, SMK_C_RED, 36, "CLEAR"}, {120, 1, SMK_C_CREAM, 116, "CHANCE %"}};
    static const char *const TIP[16] = {"1 HIT IN THIS STEP", "2 HITS IN THIS STEP", "3 HITS IN THIS STEP", "4 HITS IN THIS STEP",
        "AN OCTAVE DOWN", "AN OCTAVE UP", "SLIDE: GLIDES INTO THE NEXT NOTE", "ACC: ACCENT, THIS ONE LOUDER", "HOLD COPY FOR THE WHOLE BAR",
        "PASTED", "", "THE STEP IS EMPTY", "PLAYS 1 TIME IN 4", "PLAYS 2 TIMES IN 4", "PLAYS 3 TIMES IN 4", "PLAYS EVERY TIME"};
    char b[40];
    uint32_t p, k;
    ds_hit_t h;
    const step_t *s = ow.sel >= 0 ? &TSEL->step[ow.sel] : 0;
    int there = s && (!smk_drums || ow_lget(s, ow.sel_lane, &h));
    cv_rect(x, y, 240, SMK_BH, OW_BLACK);
    cv_rect(x, y, 240, 2, OW_TRKC(song.sel));
    b[0] = 0;
    if (there) {                                         /* STEP 5, its notes or its drum */
        str_cpy(b, "STEP ", sizeof b);
        fmt_int(b + 5, ow.sel + 1);
        k = str_len(b);
        str_cpy(b + k, ": ", sizeof b - k);
        if (smk_drums)
            ow_lname(TSEL, ow.sel_lane, b + k + 2u, sizeof b - k - 2u);
        else if (s->time == ST_NOTE && s->n)
            for (p = 0; p < s->n && p < 4u; p++) {
                if (p)
                    str_cpy(b + str_len(b), " ", 2);
                note_name(b + str_len(b), s->note[p]);
            }
        else
            str_cpy(b + k + 2u, "EMPTY", 6);
    }
    cv_free_text(x + 4, y + 6, &AF_M, there ? b : "TAP A STEP FIRST", OW_FULL, OW_BLACK, 232);
    for (k = 0; k < sizeof HD / sizeof HD[0]; k++) {
        if (smk_drums && (k == 1u || k == 2u || (k >= 4u && k < 7u)))
            continue;
        ow_text_c(x + HD[k].x, HD[k].w, y + (HD[k].r ? 64 : 26), &AF_S, HD[k].s, SMK_PAL[HD[k].c]);
    }
    for (p = 0; p < 16u; p++) {
        const char *lb;
        uint32_t hue, l = smk_tool(p, &lb, &hue);
        if (l != SMK_L_OFF)
            smk_tile(x + 5 + 29 * (int32_t)(p & 7u), y + (p < 8u ? 40 : 78), 27, 20, lb, SMK_PAL[hue], l == SMK_L_ON, l != SMK_L_DIM);
    }
    if (smk_pp.tip && (there || smk_pp.tip == 12u))
        ow_text_c(x, 240, y + 101, &AF_S, TIP[(smk_pp.tip - 1u) & 15u], SMK_PAL[SMK_C_CREAM]);
}
static void smk_paint_faders(int32_t x, int32_t y)
{
    uint32_t k;
    cv_rect(x, y, 240, 104, HW_BAR);
    cv_frame(x, y, 240, 104, smk_fd.bank == SMK_F_VOL ? OW_FULL : OW_TRKC(song.sel));
    cv_text(x + 8, y + 5, &AF_S, SMK_FD_NAME[smk_fd.bank], OW_FULL);
    if (smk_fd.bank != SMK_F_VOL) {
        char b[24];
        if (smk_drums && smk_fd.bank == SMK_F_SHAPE)
            ow_lname(TSEL, ow_dk_key[song.sel % NTRK], b, sizeof b);
        else
            sound_name(TSEL, b);
        cv_text_r(x + 232, y + 5, &AF_S, b, HW_DIMT, HW_BAR);
    }
    for (k = 0; k < 4u; k++) {
        int32_t cx = x + 6 + 57 * (int32_t)k, f;
        uint16_t c = OW_TRKC(smk_fd.bank == SMK_F_VOL ? k : song.sel);
        smk_fdv_t v;
        char b[16];
        smk_fd_of(k, &v);
        if (v.id == 0xFFu)
            continue;
        smk_fd_text(&v, b);
        f = (v.v - v.min) * 38 / (v.max - v.min);
        ow_text_c(cx, 57, y + 22, &AF_S, v.lb, k == smk_fd.last ? OW_FULL : HW_DIMT);
        cv_rect(cx + 23, y + 39, 11, 40, ux_mix(HW_BAR, c, 26));
        cv_rect(cx + 23, y + 39 + 38 - f, 11, f + 2, c);
        ow_text_c(cx, 57, y + 83, text_w(&AF_M, b) > 55 ? &AF_S : &AF_M, b, k == smk_fd.last ? OW_FULL : HW_DIMT);
    }
}
static void smk_paint_knobs(int32_t x, int32_t y)        /* a column a track: its tone, its effect and how much of it */
{
    uint32_t k, j;
    cv_rect(x, y, 240, 240 - SMK_KY, HW_BAR);        /* (over the page's own knobs too: these are what they do now) */
    cv_frame(x, y, 240, 240 - SMK_KY, OW_FULL);
    cv_text(x + 8, y + 7, &AF_S, "K1-K4  TONE", OW_FULL);
    cv_text(x + 8, y + 71, &AF_S, "K5-K8  " STYLE_EFFECT_TITLE, OW_FULL);
    cv_text_r(x + 232, y + 7, &AF_S, "TRACKS 1 TO 4", HW_DIMT, HW_BAR);
    if (smk_kb.last - 4u < 4u && !trk[smk_kb.last - 4u].p[P_SLCR]) {   /* (that knob has nothing to turn up: say so) */
        char n[] = "NONE ON TRACK 1";
        n[14] = (char)('1' + smk_kb.last - 4u);
        cv_text_r(x + 232, y + 71, &AF_S, n, OW_FULL, HW_BAR);
    }
    for (k = 0; k < 4u; k++) {
        const track_t *t = &trk[k];
        int32_t cx = x + 6 + 57 * (int32_t)k, v = t->p[P_TONE], f;
        uint16_t c = OW_TRKC(k);
        uint32_t fx = (uint32_t)t->p[P_SLCR];
        char b[16];
        fmt_int(b + (v > 0), v < 0 ? v * 100 / 64 : v * 100 / 63);
        if (v > 0)
            b[0] = '+';
        ow_text_c(cx, 57, y + 27, &AF_M, b, smk_kb.last == k ? OW_FULL : HW_DIMT);
        cv_rect(cx + 5, y + 50, 47, 6, ux_mix(HW_BAR, c, 26));
        f = (v < 0 ? -v : v) * 23 / 63;                  /* (from the middle) */
        cv_rect(v < 0 ? cx + 28 - f : cx + 28, y + 50, f + 1, 6, c);
        j = 127u - (uint32_t)clamp(t->p[P_SLRATE], 0, 127);
        ow_text_c(cx, 57, y + 91, &AF_S, fx ? N_SLCR[fx % CE_COUNT] : "OFF", fx ? c : HW_DIMT);
        if (fx)
            ow_vol(b, (int32_t)j);
        else
            str_cpy(b, "-", sizeof b);
        ow_text_c(cx, 57, y + 107, &AF_M, b, smk_kb.last == k + 4u ? OW_FULL : HW_DIMT);
        cv_rect(cx + 5, y + 131, 47, 6, ux_mix(HW_BAR, c, 26));
        if (fx)
            cv_rect(cx + 5, y + 131, (int32_t)j * 47 / 127, 6, c);
    }
}
static void smk_paint_meter(int32_t x, int32_t y)
{
    char b[8];
    cv_rect(x, y, 160, 62, HW_BAR);
    cv_frame(x, y, 160, 62, OW_FULL);
    int32_t at;
    fmt_int(b, smk_pp.pct);
    at = x + (160 - text_w(&AF_L, b) - 16) / 2;
    ow_text_c(x, 160, y + 5, &AF_S, smk_pp.name, HW_DIMT);
    cv_text(at, y + 18, &AF_L, b, OW_FULL);
    cv_text(at + text_w(&AF_L, b) + 2, y + 26, &AF_M, "%", OW_FULL);   /* (the large digits have no % of their size) */
    cv_rect(x + 10, y + 50, 140, 5, ux_mix(HW_BAR, OW_FULL, 25));
    cv_rect(x + 10, y + 50, 140 * (int32_t)smk_pp.pct / 100, 5, OW_FULL);
}
/* (gfx.c cv_over) a strip about to go to the screen: the box's part of it painted in, so nothing drawn under it flickers through */
static void smk_over(uint32_t bx, uint32_t by)
{
    int32_t oy = cv_oy, r[4];
    int16_t c0 = cv_cy0, c1 = cv_cy1;
    uint16_t bg = cv_bg;
    ow_bank_over(bx, by);
    smk_box_at(r);
    if (!smk_pp.shown || (int32_t)bx >= r[0] + r[2] || (int32_t)(bx + cv_w) <= r[0] || (int32_t)by >= r[1] + r[3] || (int32_t)(by + cv_h) <= r[1])
        return;
    cv_oy = 0;
    cv_cy0 = 0;
    cv_cy1 = (int16_t)cv_h;
    cv_bg = smk_pp.shown == SMK_P_TOOLS ? OW_BLACK : HW_BAR;   /* (the letters' edges) */
    (smk_pp.shown == SMK_P_TOOLS ? smk_paint_tools : smk_pp.shown == SMK_P_FADERS ? smk_paint_faders :
     smk_pp.shown == SMK_P_KNOBS ? smk_paint_knobs : smk_paint_meter)
        (r[0] - (int32_t)bx, r[1] - (int32_t)by);
    cv_oy = oy;
    cv_cy0 = c0;
    cv_cy1 = c1;
    cv_bg = bg;
}
/* once a frame, after the page: it comes, changes or goes (then the page is drawn whole again) */
static void smk_box(void)
{
    uint32_t k, sig, tools = smk_seen == SMK_TOOLS || smk_seen == SMK_DTOOLS, w;
    int32_t r[4];
    if (!tools)
        smk_pp.tip = 0;
    if (smk_pp.want && fm1_ms - smk_pp.ms > 1200u)
        smk_pp.want = SMK_P_NONE;
    w = ui.uboot || ui.confirm || name_on() ? SMK_P_NONE : smk_pp.want ? smk_pp.want : tools ? SMK_P_TOOLS : SMK_P_NONE;
    if (w != smk_pp.shown) {
        if (smk_pp.shown) {
            ui.force = 1;
            hw.sig_strip = hw.sig_top = 0;
        }
        smk_pp.shown = (uint8_t)w;
        smk_pp.sig = 0;
    }
    if (!w)
        return;
    sig = ow_hash(2166136261u, w | (uint32_t)smk_pp.pct << 8 | (uint32_t)smk_pp.tip << 16 | (uint32_t)song.sel << 24);
    sig = ow_hash(sig, str_hash(7u, smk_pp.name));
    if (w == SMK_P_FADERS)
        for (k = 0; k < 4u; k++) {
            smk_fdv_t v;
            smk_fd_of(k, &v);
            sig = ow_hash(ow_hash(sig, v.id | smk_fd.last << 8 | (uint32_t)smk_fd.bank << 12), (uint32_t)v.v);
        }
    if (w == SMK_P_KNOBS)
        for (k = 0, sig = ow_hash(sig, smk_kb.last); k < NTRK; k++)
            sig = ow_hash(ow_hash(sig, (uint32_t)trk[k].p[P_TONE]), (uint32_t)trk[k].p[P_SLCR] << 8 | (uint32_t)trk[k].p[P_SLRATE]);
    if (w == SMK_P_TOOLS) {
        for (k = 0; k < 16u; k++) {
            const char *lb;
            uint32_t hue;
            sig = ow_hash(sig, smk_tool(k, &lb, &hue));
        }
        sig = ow_hash(sig, (uint32_t)(int32_t)ow.sel);
        for (k = 0; ow.sel >= 0 && k < 4u; k++)
            sig = ow_hash(sig, TSEL->step[ow.sel].note[k]);
    }
    if (sig == smk_pp.sig)
        return;
    smk_pp.sig = sig;
    cv_over = smk_over;
    smk_box_at(r);
    for (k = 0; k < (uint32_t)r[3]; k += 74u) {          /* (the picture's memory holds 124 lines: KNOB BANK's in two) */
        uint32_t h = w == SMK_P_KNOBS ? 74u : (uint32_t)r[3];
        cv_begin((uint32_t)r[2], h, OW_BLACK);           /* (cv_blit paints the box in) */
        cv_blit((uint32_t)r[0], (uint32_t)r[1] + k);
        if (w != SMK_P_KNOBS)
            break;
    }
}
