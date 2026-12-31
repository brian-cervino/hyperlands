/* SPDX-License-Identifier: GPL-3.0-only */
/* REC's page (ow_rec.c, Dec 27): opened by a long press, it stays; its keys play and change nothing; a bar or the track is cleared
 * by KNOB 4 and OCT+, and put back whole by OCT-, bars past the fourth too. Run by run_tests.sh, and by style_test.sh with a
 * style's own sounds. SHOTS=dir: pictures */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static step_t was[NTRK][TSTEP];
static motion_store_t mwas;
static void keep(void) { uint32_t k; for (k = 0; k < NTRK; k++) memcpy(was[k], trk[k].step, sizeof was[k]); mwas = motion; }
static int same(uint32_t k, uint32_t a, uint32_t b) { return !memcmp(&was[k][a], &trk[k].step[a], (b - a) * sizeof(step_t)); }
static int others(uint32_t k) { uint32_t j; int ok = 1; for (j = 0; j < NTRK; j++) ok &= j == k || same(j, 0, TSTEP); return ok; }
static int empty(uint32_t k, uint32_t a, uint32_t b) { for (; a < b; a++) if (trk[k].step[a].n || trk[k].step[a].hit || trk[k].step[a].time == ST_TIE) return 0; return 1; }
static uint32_t mo_n(uint32_t k, uint32_t a, uint32_t b) { uint32_t i, n = 0; for (i = 0; i < motion.count; i++) n += (uint32_t)(motion.event[i].place >> 6) == k && (motion.event[i].place & 63u) >= a && (motion.event[i].place & 63u) < b; return n; }
static int mo_same(void) { uint32_t k, a; int ok = motion.count == mwas.count; motion_store_t m = motion; for (k = 0; k < NTRK; k++) for (a = 0; a < 64u; a++) { uint32_t x = mo_n(k, a, a + 1u), y; motion = mwas; y = mo_n(k, a, a + 1u); motion = m; ok &= x == y; } return ok; }
static void aframes(uint32_t ms)                          /* (with the sound: the sequencer runs) */
{
    static int32_t o[2u * CTL]; uint32_t i, b, nb = 16u * FS / 1000u / CTL;
    for (i = 0; i < ms / 16u; i++) { for (b = 0; b < nb; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); } frame(); }
}
static void open_rec(void) { btn_down(B_REC); frames(640); btn_up(B_REC); frames(64); }
static void fresh(uint32_t bars, uint32_t full)            /* a song: a synth track (1), drums (4); full: every step its own */
{
    uint32_t k, i;
    ui_power_on(); memset(&op, 0, sizeof op); memset(&ow, 0, sizeof ow); memset(&rk, 0, sizeof rk);
    ow.sel = -1; ow.dpend = -1; ow.def_len = 1; ow.def_pitch = 60; ow.def_vel = 100; ow.wr = 1;
    memset(&motion, 0, sizeof motion);
    for (k = 0; k < NTRK; k++) {
        track_t *t = &trk[k];
        t->p[P_SLEN] = (int16_t)(bars * 16u);
        for (i = 0; i < TSTEP; i++) {
            step_clear(&t->step[i]);
            if (i >= bars * 16u) continue;
            if (k == 3u) { if (full || i % 4u == 0) { t->step[i].time = ST_NOTE; t->step[i].hit = (uint8_t)(1u << (i / 4u % 3u)); t->step[i].vel = 100; if (full) t->step[i].acc = (uint8_t)(i * 7u & t->step[i].hit), t->step[i].n = 1, t->step[i].note[0] = (uint8_t)(50 + i % 11u); } }
            else if (full || i % 4u == 0) { t->step[i].time = ST_NOTE; t->step[i].n = 1; t->step[i].note[0] = (uint8_t)(48 + (i * 5u + k) % 24u); t->step[i].vel = (uint8_t)(60 + i % 50u); if (full) t->step[i].probability = (uint8_t)(1 + i % 90u); }
        }
    }
    set_engine_of(&trk[3], ENGI_DRUM); trk[3].engine = trk[3].eng_req;
    if (bars > 3u && !full) note_set_len(&trk[0], 2 * 16 + 12, 4), step_clear(&trk[0].step[48]), note_set_len(&trk[0], 2 * 16 + 12, 7);   /* bar 3's last note rings into bar 4 */
    (void)motion_put(&trk[0], 20, P_CHOR, 50, 0); (void)motion_put(&trk[0], 36, P_CHOR, 70, 0); (void)motion_put(&trk[1], 36, P_CHOR, 30, 0);
    song.sel = 0; press(B_HOME); frames(320);
}
static void shot(const char *n) { const char *d = getenv("SHOTS"); if (d) { ui.msg_t = 0; ui.hot_t = 0; ui.force = 1; frame(); ui.hot_t = 0; ui.force = 1; frame(); screen_save(d, n); } }

int main(void)
{
    int bad = 0, ok; uint32_t k, i, g;
    /* ---- it opens, stays, closes */
    fresh(8, 0); keep();
    btn_down(B_REC); frames(300); ok = !ow_rec_on(); btn_up(B_REC); frames(64);
    ok &= !ow_rec_on() && song.rec == 1u; press(B_REC); frames(400); ok &= !song.rec; press(B_PLAY); frames(64); if (song.playing || transport_req) { transport_req = 0; song.playing = 0; }
    press(B_REC); frames(48); press(B_REC); frames(64);                  /* two quick taps: on, off; no page */
    ok &= !ow_rec_on() && !song.rec; transport_req = 0; song.playing = 0; frames(400);
    bad += check("REC tapped records and stops, twice quickly too: no page", ok);
    keep(); open_rec(); ok = ow_rec_on() && !song.rec && !transport_req; frames(3000); ok &= ow_rec_on();
    press(B_PLAY); ok &= ow_rec_on() && transport_req == 1u; transport_req = 0;
    press(B_REC); frames(400); ok &= !ow_rec_on() && !song.rec && !transport_req;
    bad += check("REC long-pressed: the page, it stays with the button up and with PLAY; REC closes it, nothing records", ok);
    for (g = 0, ok = 1; g < 8u; g++) {                                   /* every button closes it and does its job */
        static const uint8_t B[8] = {B_HOME, B_SEQ, B_ENV, B_FX, B_EDIT, B_LFO, B_ARP, B_GLO};
        fresh(8, 0); open_rec(); ok &= ow_rec_on(); press(B[g]); frames(64); ok &= !ow_rec_on() && !song.rec;
        ok &= g == 0 ? op.pg == OP_HOME : g == 1 ? ow_seq_on() : g == 7 ? ow_glo_on() : ow_pg_on() && op.pg != OP_HOME;
        if (!ok) { printf("  (button %u)\n", (unsigned)g); break; }
    }
    bad += check("another button closes it and opens its own page", ok);

    /* ---- the keys play, and change nothing: over HOME, SEQ, drums' SEQ, the song view */
    for (g = 0, ok = 1; g < 4u; g++) {
        fresh(8, 0); song.sel = g == 2u ? 3u : 0u; frame(); if (g) press(B_SEQ); if (g == 3u) { btn_down(B_SEQ); frames(640); btn_up(B_SEQ); frames(64); }
        keep(); open_rec();
        for (k = 0; k < 27u; k++) { key_down(k); frame(); frame(); ok &= (gates() > 0) || song.sel == 3u; key_up(k); frame(); frame(); }
        ok &= ow_rec_on() && others(9) && mo_same() && !rk.pick && !rk.done;
        press(B_OCTUP); press(B_OCTDN); ok &= others(9) && song.octave == 0;
        if (!ok) { printf("  (over %u)\n", (unsigned)g); break; }
        press(B_REC); frames(64); ok &= g == 0 ? op.pg == OP_HOME && ow_pg_on() : ow_seq_on() && (g == 3u) == (ow.seq_view != 0);
    }
    bad += check("its keys play and clear nothing; OCT alone does nothing; REC goes back to the page it came from", ok);

    /* ---- KNOB 1..3: the settings; no knob reaches the page under it */
    {
        static int16_t p0[P_COUNT];
        fresh(8, 0); press(B_ENV); memcpy(p0, trk[0].p, sizeof p0); open_rec();
        turn(EN_K1, 1); turn(EN_K2, 2); turn(EN_K3, 1); frame();
        ok = click_mode == 1u && cin_bars == 2u && click_lvl == 2u;
        turn(EN_K1, -9); turn(EN_K2, -9); turn(EN_K3, -9); frame(); ok &= !click_mode && !cin_bars && !click_lvl;
        turn(EN_K4, 9); frame(); ok &= rk.pick == RK_TRACK && !rk.done; keep(); turn(EN_K4, -1); frame(); ok &= rk.pick == RK_BAR; turn(EN_K4, -9); frame(); ok &= rk.pick == RK_OFF;
        for (k = 0; k < 4u; k++) { host_enc_late[panel.enc[EN_K1 + k]] += panel.dir[EN_K1 + k]; frames(64); }
        ok &= !memcmp(p0, trk[0].p, sizeof p0) && others(9);
    }
    bad += check("KNOB 1..3 CLICK COUNT LEVEL; KNOB 4 only chooses; none moves the sound underneath", ok);

    /* ---- a bar */
    fresh(8, 0); press(B_SEQ); turn(EN_K1, 2); frames(64); keep(); open_rec(); ok = rk.bar == 2u;
    shot("open"); turn(EN_K4, 1); frames(64); ok &= others(9) && mo_same(); shot("bar");
    press(B_OCTUP); frames(64); shot("done");
    ok &= empty(0, 32, 48) && same(0, 0, 32) && trk[0].step[48].time != ST_TIE && trk[0].step[49].time != ST_TIE && same(0, 52, TSTEP) && others(0) && song.octave == 0;
    ok &= mo_n(0, 32, 48) == 0 && mo_n(0, 0, 32) == 1u && mo_n(1, 32, 48) == 1u && rk.done == RK_BAR && !rk.pick;
    press(B_OCTUP); frames(64); ok &= same(0, 0, 32) && same(0, 52, TSTEP);        /* (again: nothing chosen, nothing more goes) */
    bad += check("KNOB 4 BAR, OCT+: SEQ's bar goes (its ringing note, its knob moves), the rest and the other tracks stay", ok);
    press(B_OCTDN); frames(64); ok = others(9) && mo_same() && song.octave == 0 && !rk.done && ow_rec_on(); press(B_OCTDN); frames(64); ok &= others(9);
    bad += check("OCT-: the bar is back, all of it; again: nothing", ok);
    turn(EN_K4, 1); frames(32); press(B_OCTUP); press(B_REC); frames(64); ow_sv_open(); undo_swap(); ok = others(9);
    bad += check("the page closed: SAVE > UNDO still puts it back", ok);

    /* ---- the track; long songs; a full one, too big for the usual undo copy */
    for (g = 0; g < 5u; g++) {
        static const uint8_t N[5] = {8, 1, 64, 64, 64}, F[5] = {0, 0, 0, 1, 1}, T[5] = {0, 3, 3, 0, 3};
        k = T[g]; fresh(N[g], F[g]); song.sel = (uint8_t)k; frame(); keep(); open_rec();
        if (F[g]) shot(k ? "full_drums" : "full"); else if (N[g] == 64) shot("long");
        turn(EN_K4, 2); frames(64); ok = others(9); if (!g) shot("track"); press(B_OCTUP); frames(64);
        ok &= empty(k, 0, TSTEP) && others(k) && mo_n(k, 0, 64) == 0;
        i = undo.tail_n == 0xFFFFu; ok &= i == F[g];
        press(B_OCTDN); frames(64); ok &= others(9) && mo_same() && !rk.done;
        if (N[g] > 40u) {                                                /* its last bar, and back */
            press(B_REC); frames(400); press(B_SEQ); { uint32_t q; for (q = 0; q < 70u; q++) turn(EN_K1, 1); } frames(64); keep(); open_rec(); ok &= rk.bar == N[g] - 1u;
            turn(EN_K4, 1); press(B_OCTUP); frames(64); ok &= empty(k, N[g] * 16u - 16u, N[g] * 16u) && same(k, 0, N[g] * 16u - 16u) && others(k);
            press(B_OCTDN); frames(64); ok &= others(9);
        }
        printf("  (%u bars, track %u%s)\n", N[g], (unsigned)k + 1u, i ? ", full: the long undo" : "");
        bad += check("the track cleared and put back, every bar", ok);
    }

    /* ---- a full song: SAVE > UNDO after the page closed, there and back; CLEAR SONG in between takes the copy's place */
    fresh(64, 1); keep(); open_rec(); turn(EN_K4, 2); press(B_OCTUP); press(B_REC); frames(64); ok = empty(0, 0, TSTEP) && !ow_rec_on();
    undo_swap(); ok &= others(9); undo_swap(); ok &= empty(0, 0, TSTEP) && others(0); undo_swap(); ok &= others(9);
    bad += check("a full 64-bar track: SAVE > UNDO puts it all back too, clears it again, puts it back", ok);
    open_rec(); turn(EN_K4, 2); press(B_OCTUP); press(B_REC); frames(64); (void)ow_sclr_keep(); undo_swap(); ok = !rk.tail && empty(0, 64, TSTEP) && others(0) && same(0, 0, 64);
    bad += check("CLEAR SONG's copy over it: only the first 4 bars come back (it says so), nothing wrong is written", ok);

    /* ---- what must not be undone, and what is empty */
    fresh(8, 0); keep(); open_rec(); turn(EN_K4, 2); press(B_OCTUP); frames(32); turn(EN_PRESET, 1); frames(400);
    { uint32_t e = trk[0].eng_req, p = trk[0].preset; ok = !rk.done; press(B_OCTDN); frames(64); ok &= empty(0, 0, TSTEP) && trk[0].eng_req == e && trk[0].preset == p; }
    bad += check("a sound chosen after the clear: OCT- does not undo the sound", ok);
    fresh(8, 0); open_rec(); turn(EN_K4, 2); turn(EN_SELECT, 1); frames(64); keep(); ok = song.sel == 1u && ow_rec_on() && !rk.pick; press(B_OCTUP); frames(64); ok &= others(9);
    bad += check("SELECT: another track, nothing chosen on it", ok);
    fresh(8, 0); for (i = 0; i < 16u; i++) step_clear(&trk[0].step[i]); keep(); open_rec(); turn(EN_K4, 1); frames(64); ok = !rk.can && rk.pick == RK_BAR; shot("empty"); press(B_OCTUP); frames(64); ok &= !rk.done && others(9);
    bad += check("an empty bar: it says so, nothing to clear", ok);

    /* ---- while the song plays */
    fresh(8, 1); press(B_PLAY); aframes(5000); ok = song.playing && trk[0].seq_idx >= 16u; keep(); btn_down(B_REC); aframes(640); btn_up(B_REC); aframes(64); ok &= ow_rec_on(); k = rk.bar; ok &= k == 2u;
    aframes(3000); ok &= rk.bar == k && trk[0].seq_idx / 16u != k;
    turn(EN_K4, 1); press(B_OCTUP); aframes(3000); ok &= song.playing && empty(0, k * 16u, k * 16u + 16u) && others(0); press(B_OCTDN); aframes(64); ok &= others(9) && mo_same() && song.playing;
    if (!ok) printf("  (bar %u, at step %u, playing %d)\n", (unsigned)k, trk[0].seq_idx, song.playing);
    bad += check("playing: the bar it opened on, cleared and put back, the song plays on", ok);
    fresh(4, 0); for (k = 0; k < TSTEP; k++) step_clear(&trk[0].step[k]); press(B_REC); aframes(400); ok = song.rec == 1u && song.playing; btn_down(B_REC); aframes(640); btn_up(B_REC); ok &= ow_rec_on() && song.rec == 1u;
    key_down(5); aframes(320); key_up(5); aframes(320); ok &= !empty(0, 0, 64) && ow_rec_on(); turn(EN_K4, 2); press(B_OCTUP); aframes(64); ok &= empty(0, 0, TSTEP) && song.rec == 1u; press(B_REC); aframes(400); ok &= !ow_rec_on() && song.rec == 1u; press(B_REC); aframes(64); ok &= !song.rec;
    bad += check("recording: the keys record on the page, the take cleared, REC closes the page, REC again stops recording", ok);
    return bad ? 1 : 0;
}
