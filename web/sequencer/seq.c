/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 27): the song page's FM-1 (web/sequencer/): the browser emulator with the library's calls
 * (web/lab/lab.c) plus what a sequencer on a big screen needs: a song's record in and out (ow_song.c OWS1), a built-in
 * sound or kit onto a track, the starting patterns, PLAY from a row or round one section, where it is now. The page has
 * two of these: one answers questions, one plays (worklet.js). Nothing of the firmware changes for this file.
 *   web/sequencer/build.sh  ->  build/sequencer/seq.wasm */
#include "../lab/lab.c"

static uint8_t sq_rec[OWS_MAX];
static int32_t sq_at[20];
EXPORT uint8_t *seq_rec(void) { return sq_rec; }
EXPORT uint32_t seq_rec_max(void) { return OWS_MAX; }
static uint32_t sq_capture(void) { return ows_capture(sq_rec, OWS_MAX); }

/* the page's record (n bytes in seq_rec) -> the music. fresh: another song (it stops first); else the song being
 * edited: it plays on, and only what differs changes. 0 done, 1 refused */
EXPORT int32_t seq_put(uint32_t n, uint32_t fresh)
{
    uint32_t k, i;
    uint32_t mute = ow.mute, solo = ow.solo;
    project_t *q = &proj_scratch;
    if (fresh) {
        if (ows_restore(sq_rec, n))
            return 1;
        ow_play_reset();
        return 0;
    }
    if (!ows_decode(sq_rec, n, q, 0) || !proj_engines_ok(q))
        return 1;
    for (i = 0; i < G_COUNT; i++)
        if (i != G_SLOT && i != G_LOAD && i != G_SAVE)
            song.g[i] = (int16_t)clamp(q->g[i], GP[i].min, GP[i].max);
    motion = q->motion;
    for (k = 0; k < NTRK; k++) {
        track_t *t = &trk[k];
        const proj_trk_t *s = &q->t[k];
        if (t->eng_req != s->engine) {
            seq_release(t);
            t->eng_req = s->engine;
        }
        t->preset = s->preset;
        for (i = 0; i < P_COUNT; i++)
            t->p[i] = (int16_t)param_fit(param_desc_of(s->engine, i), s->p[i]);
        memcpy(t->step, s->step, sizeof s->step);
        if (s->engine == ENGI_FM6) {
            uint8_t v[FP_SIZE + 1u];
            fm6_unpack(q->fm6[k], v);
            fm6_set_patch(k, v);
            fm6_adopt(k);
        }
    }
    (void)ows_decode(sq_rec, n, 0, 1);              /* (the bars past 4, the drums' own values, the arrangement) */
    ow.mute = (uint8_t)mute;
    ow.solo = (uint8_t)solo;
    ow_quiet_apply();
    return 0;
}
EXPORT uint32_t seq_get(void) { return sq_capture(); }

/* entry n of the PRESETS list (seq_info's order: kits, then sounds) onto track k -> the record's length (the page takes
 * that track's sound from it), 0 refused */
EXPORT uint32_t seq_sound(uint32_t k, uint32_t n)
{
    uint32_t pr, c, e;
    if (k >= NTRK || n >= OW_KITS + OW_NLIST)
        return 0;
    e = ow_list_at(n, &pr, &c);
    track_select(k);
    if (TSEL->eng_req != e)
        select_engine(e);
    apply_preset(pr);
    return sq_capture();
}
/* a starting point: 0 an empty song, 1.. a pattern (seq_info's order) -> the record's length */
EXPORT uint32_t seq_start_with(uint32_t i)
{
    song.playing = 0;
    ow_load_rhythm(i ? ow_rhy_of(i + 1u) : 0u);           /* (0: the style's first pattern's sounds, then empty) */
    if (!i)
        ow_new_seq();
    return sq_capture();
}

/* PLAY: the arrangement (sec < 0), or section sec round and round (the record's arrangement then says SEQ) */
EXPORT void seq_go(int32_t sec)
{
    if (song.playing)
        seq_stop();
    if (sec >= 0) {
        ar.loop = 1;
        ar.lsec = (uint8_t)(sec % (int32_t)ARR_NSEC);
    }
    transport_req = 1;
}
EXPORT void seq_halt(void) { transport_req = 2; }
/* while it plays: at the next bar line to section sec (LOOP), or to row r of the arrangement */
EXPORT void seq_to_sec(uint32_t sec)
{
    ar.lsec = (uint8_t)(sec % ARR_NSEC);
    ar.sbar = 255;
}
EXPORT void seq_to_row(int32_t r) { ar_jump_row(r); }
EXPORT void seq_mix(uint32_t mute, uint32_t solo)
{
    ow.mute = (uint8_t)(mute & 15u);
    ow.solo = (uint8_t)(solo & 15u);
    ow_quiet_apply();
}
EXPORT void seq_note(uint32_t k, uint32_t note, uint32_t vel)
{
    if (vel)
        trk_note_on(&trk[k % NTRK], note & 127u, vel & 127u);
    else
        trk_note_off(&trk[k % NTRK], note & 127u);
}
/* where it is: playing, the row, its repeat, the bar in the section, the material bar, then each track's step in the
 * bar, then how many notes each track's step holds down, then those notes' lowest,
 * then the tracks silent now (the page's mutes, the row's) */
EXPORT int32_t *seq_where(void)
{
    uint32_t k;
    sq_at[0] = song.playing;
    sq_at[1] = ar.row;
    sq_at[2] = ar.rep;
    sq_at[3] = ar.sbar;
    sq_at[4] = ar.mbar;
    for (k = 0; k < NTRK; k++) {
        sq_at[5 + k] = ar.on ? (int32_t)(ar.ss[k] & 15u) : trk[k].seq_idx & 15;
        sq_at[9 + k] = trk[k].seq_n;
        sq_at[13 + k] = trk[k].seq_n ? trk[k].seq_notes[0] : -1;
    }
    sq_at[17] = ow_quiet & 15u;
    return sq_at;
}

/* what the page shows, from the firmware: names, sounds, kits' drums, patterns, scales */
EXPORT uint32_t seq_info(void)
{
    uint32_t n, k, c, e, L;
    char b[24];
    lab_n = 0;
    lab_s("{\"name\":");
    lab_q(STYLE_TITLE);
    lab_s(",\"cats\":[");
    for (c = 0; c <= OW_NCAT; c++) {
        lab_s(c ? ",[" : "[");
        lab_q(ow_cat_name(c));
        lab_s(",");
        lab_i((int32_t)ow_layer(c));
        lab_s("]");
    }
    lab_s("],\"sounds\":[");
    for (n = 0; n < OW_KITS + OW_NLIST; n++) {
        e = ow_list_at(n, &k, &c);
        lab_s(n ? ",[" : "[");
        lab_i((int32_t)c);
        lab_s(",");
        lab_q(ENGINES[e]->presets[k].name);
        lab_s(",");
        lab_i((int32_t)e);
        lab_s(",");
        lab_i((int32_t)k);
        lab_s("]");
    }
    lab_s("],\"drum\":");
    lab_i(ENGI_DRUM);
    lab_s(",\"lanes\":[");
    for (L = 0; L < OW_NDL; L++) {
        lab_s(L ? ",[" : "[");
        lab_i((int32_t)ow_lnote(L));
        lab_s(",");
        lab_i(ow_lalias(L));
        lab_s("]");
    }
    lab_s("],\"laneof\":[");                          /* (the lane any note shows on) */
    for (n = 0; n < 128u; n++) { if (n) lab_s(","); lab_i((int32_t)ow_note_lane(n)); }
    lab_s("],\"kits\":{");
    track_select(3);
    if (!drum_track(TSEL))
        select_engine(ENGI_DRUM);
    for (n = 0; n < OW_KITS; n++) {
        (void)ow_list_at(n, &k, &c);
        apply_preset(k);
        lab_s(n ? ",\"" : "\"");
        lab_i((int32_t)k);
        lab_s("\":[");
        for (L = 0; L < OW_NDL; L++) {
            ow_lname(TSEL, L, b, sizeof b);
            if (L) lab_s(",");
            lab_q(b);
        }
        lab_s("]");
    }
    lab_s("},\"beats\":[");
    for (n = 2; n <= OW_NRHY; n++) {
        lab_s(n > 2u ? ",[" : "[");
        lab_q(ow_pick_rhy_name(n));
        lab_s(",");
        lab_i(OW_RHY[ow_rhy_of(n)].bpm);
        lab_s("]");
    }
    lab_s("],\"secs\":[");
    for (n = 0; n < ARR_NNAMES; n++) { if (n) lab_s(","); lab_q(ARR_NAMES[n]); }
    lab_s("],\"scales\":[");
    for (n = 0; n < sizeof SCALE_MASK / sizeof SCALE_MASK[0]; n++) { if (n) lab_s(","); lab_i((int32_t)SCALE_MASK[n]); }
    lab_s("],\"divs\":[");
    for (n = 0; n < 10u; n++) { if (n) lab_s(","); lab_q(N_DIV[n]); }
    lab_s("],\"np\":");
    lab_i(P_COUNT);
    lab_s(",\"ids\":{\"level\":"); lab_i(P_LEVEL);
    lab_s(",\"pan\":"); lab_i(P_PAN);
    lab_s(",\"root\":"); lab_i(P_ROOT);
    lab_s(",\"scale\":"); lab_i(P_SCALE);
    lab_s(",\"div\":"); lab_i(P_SDIV);
    lab_s("}}");
    return lab_n;
}
