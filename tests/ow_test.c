/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): our SEQ page (firmware/src/ow_ui.c) on the real UI sources, with the stubs of tests/ui_test.c
 * (as knobs_test.c), built with FM1SK_UI 1 and FM1SK_KNOBS 1 as the firmware is. Keys, knobs and buttons as the panel
 * gives them; what the steps hold afterwards (seq.c's format: a NOTE step + its TIEs), the LEDs, the screen drawn */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"
#include <unistd.h>
#include <sys/wait.h>
#include <sys/mman.h>

static uint32_t blk(uint32_t b) { return key_at(1, b); }
static void tap(uint32_t k) { key_down(k); frame(); key_up(k); frame(); }
static void held(uint32_t k, uint32_t ms) { key_down(k); frames(ms); key_up(k); frame(); }
static uint32_t lit_keys(void) { uint32_t br; return ow_key_leds(&br); }

static void aframes(uint32_t ms)                  /* frames with the audio running (HOME's world listens to it) */
{
    static int32_t o[2u * CTL];
    uint32_t i, b, nb = 16u * FS / 1000u / CTL;
    for (i = 0; i < ms / 16u; i++) {
        for (b = 0; b < nb; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
        }
        frame();
    }
}
/* (Dec 27) a second of track 1's sound, src 0 plain, 1 the LFO, 2 VELOCITY, 3 ENVELOPE onto d, from the same start */
#define MT_NB ((uint32_t)FS / CTL)
#define MT_N (MT_NB * CTL)
static void mod_take(uint32_t src, uint32_t d, int32_t *to)
{
    static int32_t out[2 * CTL];
    track_t *u = &trk[0];
    uint32_t r;
    pid_t c;
    fflush(stdout);
    c = fork();
    if (c) {
        waitpid(c, 0, 0);
        return;
    }
    song.master_q12 = 4096;
    for (r = 0; r < 200u; r++)
        mix_block(out, CTL);
    u->p[P_LSYNC] = 0; u->p[P_LRATE] = 90; u->p[P_LFADE] = 0; u->p[P_M4AMT] = 0; u->lfo_ph = 0;
    u->p[P_LD_PIT] = u->p[P_LD_FLT] = u->p[P_LD_AMP] = u->p[P_LD_SHP] = 0;
    if (src == 1u) {
        ow_lfo_to(u, d);
        u->p[ow_lfo_did(d)] = 50;
    } else if (src) {
        u->p[P_M1SRC] = src == 2u ? MS_VEL : MS_ENV;
        u->p[P_M1DST] = (int16_t)d;
        u->p[P_M1AMT] = 50;
    }
    for (r = 0; r < MT_NB; r++) {
        uint32_t q = r / (MT_NB / 4u), nt = drum_track(u) ? (q == 1u ? 38u : 36u) : 48u + 7u * q;
        if (r % (MT_NB / 4u) == 0u) trk_note_on(u, nt, 40u + 28u * q);
        if (r % (MT_NB / 4u) == MT_NB / 6u) trk_note_off(u, nt);
        memset(out, 0, sizeof out);
        mix_block(out, CTL);
        memcpy(to + 2u * CTL * r, out, sizeof out);
    }
    _exit(0);
}
int main(void)
{
    int bad = 0, ok;
    track_t *t;
    uint32_t i;

    ui_power_on();
    {   /* (Dec 18) a fresh start: the EBM set on all four tracks, 120 BPM (engines.c TRK_DEF's places) */
        static const char *const WANT[NTRK] = {"EBM SEQ", "HOLLOW PAD", "SYNC SWEEP", "COLD MACHINE"};
        ok = song.g[G_BPM] == 120;
        for (i = 0; i < NTRK; i++)
            if (!str_eq(ENGINES[trk[i].eng_req % NENGINES]->presets[trk[i].preset].name, WANT[i])) {
                printf("  fresh start: track %u plays %s, not %s\n", (unsigned)i + 1u,
                       ENGINES[trk[i].eng_req % NENGINES]->presets[trk[i].preset].name, WANT[i]);
                ok = 0;
            }
        bad += check("a fresh start: EBM SEQ, HOLLOW PAD, SYNC SWEEP, COLD MACHINE at 120 BPM", ok);
    }
    {   /* (Dec 20) a tap counts at every millisecond: the device's clock
         * counts each one, the host's frames step 16 ms; a press's time keeps the buttons' flags in its low bits (OW_T0) */
        uint32_t off, okh = 1, oke = 1, oks = 1;
        for (off = 0; off < 8u; off++) {
            fm1_ms = (fm1_ms & ~15u) + 64u + off;          /* (frames add 16: the offset holds through the presses) */
            press(B_SEQ);
            press(B_HOME); frame();
            okh &= op.pg == OP_HOME && !ow_seq_on();
            press(B_EDIT); frame();
            oke &= op.pg == OP_EDIT;
            press(B_HOME); frame();
            song.sel = 0;
            press(B_SEQ); frame();
            {
                int w = ow.wr;
                press(B_SCL); frame();
                oks &= ow.wr != w;
            }
            press(B_HOME); frame();
            if (!(okh && oke && oks))
                printf("  (offset %u ms: HOME %u EDIT %u SEL %u)\n", (unsigned)off, okh, oke, oks);
        }
        fm1_ms = (fm1_ms | 15u) + 1u;                      /* (on to a whole frame again: the clock never goes back) */
        bad += check("a tap counts at every millisecond: HOME, EDIT, SEL (Dec 20: the press time's flag bits)", okh && oke && oks);
    }
    {   /* (Dec 20) a synth part's notes, the track made drums: the grid takes every one of them off */
        static const uint8_t NN[4] = {40, 45, 52, 60};
        uint32_t st, b, k, left = 0;
        track_t *tk = &trk[0];
        song.sel = 0;
        for (st = 0; st < 16u; st++) step_clear(&tk->step[st]), tk->step[st].time = ST_REST;
        for (st = 0; st < 16u; st += 2u) {
            tk->step[st].time = ST_NOTE; tk->step[st].n = 1; tk->step[st].note[0] = NN[(st / 2u) % 4u]; tk->step[st].vel = 100;
        }
        set_engine_of(tk, ENGI_DRUM); apply_preset_to(tk, 9); tk->engine = tk->eng_req;   /* (COLD MACHINE) */
        press(B_SEQ); frame();
        ow.wr = 1;
        for (b = 0; b < 4u; b++)
            for (k = 0; k < 8u && b * 8u + k < OW_NDL; k++) {
                ow.bank = (uint8_t)b; ow.lane = (uint8_t)k; frame();
                for (st = 0; st < 16u; st++)
                    if ((ow_lanes(&tk->step[st]) >> ow_glane()) & 1u) { key_down(white(st)); frame(); key_up(white(st)); frame(); frame(); }
            }
        for (st = 0; st < 16u; st++) left += tk->step[st].time == ST_NOTE && (tk->step[st].n || tk->step[st].hit);
        bad += check("a synth part's notes on a track made drums: the grid takes them all off (Dec 20)", left == 0);
        ow.bank = 0;                                       /* (the grid back on its first bank, as it starts) */
        ow.lane = 0;
        press(B_HOME); frame();
        ui_power_on();
    }
    {   /* (Dec 20) SEQ held + PLAY keeps the page it was on, the song view's open too (held 0.7 s) */
        uint32_t ms, okp = 1;
        static const uint32_t MS[3] = {16, 300, 700};
        for (ms = 0; ms < 3u; ms++) {
            press(B_HOME); frame(); frame();
            btn_down(B_SEQ); frames(MS[ms]);
            press(B_PLAY); frame();
            btn_up(B_SEQ); frame(); frame();
            okp &= op.pg == OP_HOME && !ow_seq_on() && !ow.seq_view;
            if (song.playing) { press(B_PLAY); frame(); }
        }
        bad += check("SEQ held + PLAY (at once, 0.3 s, 0.7 s with the song view): back on the page it was on (Dec 20)", okp);
    }
    {   /* (Dec 20) HOLD on a synth track: the latched keys stay lit after they're let go */
        uint32_t lit;
        song.sel = 0;
        press(B_HOME); frame();
        press(B_SCL); frame();                              /* HOLD on */
        key_down(white(5)); frame(); key_up(white(5)); frame(); frame();
        lit = key_leds(0);
        bad += check("HOLD: a latched key stays lit (Dec 20)", ((ow_hold >> 0) & 1u) && ((lit >> white(5)) & 1u));
        press(B_SCL); frame(); frames(100);                 /* HOLD off */
    }
    song.sel = 0;                                         /* track 1: ANALOG (a synth) */
    t = &trk[0];
    press(B_SEQ);
    ok = ow.on && ow_seq_on() && song.grid == 0u;   /* (Dec 3: a synth track's keys play) */
    bad += check("SEQ tapped: our page", ok);

    {   /* (Dec 3) a synth track: BAR STEP LENGTH VELOCITY; WRITE: the keys put notes into the cursor step */
        uint32_t n0 = kb_map(t, white(0)), n2 = kb_map(t, white(2)), n4 = kb_map(t, white(4)), n6 = kb_map(t, white(6));
        ok = ow.wr && ow.sel == 0;
        tap(white(0));
        ok &= t->step[0].time == ST_NOTE && t->step[0].n == 1 && t->step[0].note[0] == n0 && t->step[0].vel == 100 &&
              note_len(t, 0) == 1 && ow.sel == 1;
        bad += check("WRITE: a key = its note in the cursor step (C, 100, 1/16); let go, the cursor moves on", ok);

        turn(EN_K2, 3);                                   /* STEP 2 -> 5 */
        key_down(white(2)); frame();
        key_down(white(4)); frame();
        key_down(white(6)); frame();
        key_up(white(2)); frame();
        key_up(white(4)); key_up(white(6)); frame();
        ok = ow.sel == 5 && t->step[4].time == ST_NOTE && t->step[4].n == 3 && t->step[4].note[0] == n2 &&
             t->step[4].note[1] == n4 && t->step[4].note[2] == n6;
        turn(EN_K2, -1);
        ok &= ow.sel == 4;
        turn(EN_K3, 1);                                   /* LENGTH 1/16 -> 1/8 */
        ok &= note_len(t, 4) == 2 && t->step[5].time == ST_TIE;
        turn(EN_K4, -2);
        ok &= t->step[4].vel == 90;
        tap(white(4));                                    /* a note already there: out (the cursor stays) */
        ok &= t->step[4].n == 2 && t->step[4].note[1] == n6 && ow.sel == 4;
        ok &= ((lit_keys() >> white(2)) & 1u) && ((lit_keys() >> white(6)) & 1u) && !((lit_keys() >> white(4)) & 1u);
        bad += check("a chord (keys held together), KNOB 2 STEP, 3 LENGTH, 4 VELOCITY; a key again: out; its LEDs", ok);
    }

    {   /* (Dec 23) the song gets shorter, the cursor in the part that goes, and a key is pressed before the page has a cursor
         * again: the note stays inside the song (it was written at step -1, outside the track's steps) */
        int16_t len0 = t->p[P_SLEN], sel0 = ow.sel;
        uint8_t bar0 = ow.bar;
        step_t was[16];
        memcpy(was, t->step, sizeof was);
        ow_lengthen(2);
        ow.bar = 1; ow.sel = 20;
        key_down(white(3));
        ow_lengthen(1);
        ok = ow.sel == -1;
        frame();
        ok &= t->p[P_SLEN] == 16 && t->step[0].time == ST_NOTE && t->step[0].n > 0 &&
              t->step[0].note[t->step[0].n - 1u] == kb_map(t, white(3));
        key_up(white(3)); frame();
        ok &= ow.sel >= 0 && ow.sel < 16;
        memcpy(t->step, was, sizeof was);
        t->p[P_SLEN] = len0; ow.bar = bar0; ow.sel = sel0;
        frame();
        bad += check("a note as the song gets shorter in the same pass: inside the song (Dec 23)", ok);
    }

    btn_down(B_SCL); frame();                             /* SEL held: the black keys are the step tools */
    tap(blk(1));                                          /* x3 */
    tap(blk(5));                                          /* slide */
    tap(blk(6));                                          /* accent */
    tap(blk(7));                                          /* 75 % */
    tap(blk(3));                                          /* octave down */
    ok = step_ratchet(&t->step[4]) == 3 && (t->step[4].flags & SF_SLIDE) && (t->step[4].flags & SF_ACCENT) &&
         step_chance(&t->step[4]) == 75 && t->step[4].note[0] == kb_map(t, white(2)) - 12;
    ok &= ((lit_keys() >> blk(1)) & 1u) && ((lit_keys() >> blk(5)) & 1u) && ((lit_keys() >> blk(6)) & 1u);
    tap(blk(1));                                          /* x3 again: off */
    ok &= step_ratchet(&t->step[4]) == 1;
    btn_up(B_SCL); frame(); frame();
    ok &= ow.wr;                                          /* (used: no WRITE / PLAY switch) */
    bad += check("SEL held + black keys: ratchet (again: off), slide, accent, chance, octave; their LEDs", ok);

    press(B_SCL); frame();                                /* SEL tapped: PLAY */
    ok = !ow.wr;
    {
        uint32_t v, on = 0;
        key_down(white(9)); frame();
        for (v = 0; v < NVOICE; v++)
            on |= t->v[v].active && t->v[v].note == kb_map(t, white(9));
        ok &= on != 0u && song.grid == 0u;                /* (Dec 3: PLAY was silent on the FM-1: song.grid 2) */
        key_up(white(9)); frame();
    }
    ok &= t->step[4].n == 2 && ow.sel == 4;
    press(B_SCL); frame();
    ok &= ow.wr;
    bad += check("SEL tapped: PLAY (a key sounds a voice, nothing written); again: WRITE", ok);

    btn_down(B_SCL); frame();
    tap(blk(8));                                          /* copy the step */
    turn(EN_K2, 6);                                       /* to step 11 */
    tap(blk(9));                                          /* paste */
    ok = ow.sel == 10 && t->step[10].n == 2 && t->step[10].vel == 90 && note_len(t, 10) == 2 && ow.clip_kind == 1;
    tap(blk(10));                                         /* CLR: the cursor step */
    ok &= t->step[10].time != ST_NOTE && t->step[11].time != ST_TIE && ow.sel == 10;
    bad += check("SEL + CPY / PST a step (its notes, velocity, length); CLR clears it, the cursor stays", ok);

    held(blk(10), 600);                                   /* (Dec 7, Notes 5) CLR held: a tap (the track stays) */
    ok = t->step[4].time == ST_NOTE;
    btn_up(B_SCL); frame(); frame();
    btn_down(B_REC); frames(600); btn_up(B_REC); frames(32);   /* the track: REC long-pressed, KNOB 4 TRACK, OCT+ (Dec 27) */
    turn(EN_K4, 2); press(B_OCTUP); press(B_REC); frames(400);
    for (i = 0; i < NSTEP; i++)
        ok &= t->step[i].time != ST_NOTE || !t->step[i].n;
    bad += check("CLR held: no track clear (REC's page clears the track)", ok);

    turn(EN_K2, -10);                                     /* step 1: a chord again (for the song view below) */
    key_down(white(5)); frame();
    key_down(white(7)); frame();
    key_up(white(5)); key_up(white(7)); frame();
    i = 0;
    ok = t->step[0].n == 2 && ow.sel == (int16_t)note_len(t, 0) && note_len(t, 0) == 2;   /* (on by its length: 1/8) */
    if (!ok) printf("  (sel %d n %d len %d wr %d rec %d layer %d on %d)\n", ow.sel, t->step[0].n, (int)note_len(t, 0), ow.wr, song.rec, ui.layer, ow.on);
    bad += check("back to step 1, a two-note chord", ok);

    btn_down(B_SEQ); frames(600);
    ok = ow.seq_view;
    turn(EN_K3, 1);
    ok &= trk[0].p[P_SLEN] == 32 && trk[3].p[P_SLEN] == 32 && trk[0].step[16 + i].n == 2;
    turn(EN_K2, 5);
    btn_up(B_SEQ); frame();
    ok &= ow.seq_view;                                    /* (it stays open) */
    press(B_SEQ);                                         /* (Dec 18) SEQ tapped: the next page, SECTIONS, ARRANGE .. */
    ok &= ow.seq_view && ow.spg == 1u;
    press(B_SEQ);
    ok &= ow.seq_view && ow.spg == 2u;
    press(B_SEQ);                                         /* .. then back to SEQ */
    ok &= !ow.seq_view && ow.spg == 0u && ow.on && song.g[G_BPM] == GP[G_BPM].def + 5;
    turn(EN_K1, 1);
    ok &= ow.bar == 1;
    turn(EN_K1, 5);
    ok &= ow.bar == 1;                                    /* (no wrap) */
    bad += check("SEQ held: KNOB 3 LENGTH (every track, copied), KNOB 2 TEMPO; SEQ tapped: its pages, then SEQ; KNOB 1 the bar", ok);

    song.sel = 3;                                         /* track 4: DRUM */
    t = &trk[3];
    track_defaults_steps(t);
    frame();
    ok = song.grid == 1u && ow.sel == -1;
    tap(blk(2));
    tap(white(3));
    i = ow.bar * 16u + 3u;
    ok &= ow.lane == 2 && ((ow_lanes(&t->step[i]) >> 2) & 1u) && (t->step[i].hit & 2u) && ow.sel == (int16_t)i;   /* (G: SNARE) */
    tap(blk(9));                                          /* AC */
    ok &= (ow_laccs(&t->step[i]) >> 2) & 1u;
    held(white(3), 500);                                  /* held: selected, stays */
    ok &= ((ow_lanes(&t->step[i]) >> 2) & 1u) && ow.sel == (int16_t)i;
    tap(white(3));                                        /* tapped: gone */
    ok &= !((ow_lanes(&t->step[i]) >> 2) & 1u);
    bad += check("drums: upper keys pick the drum (the drum keyboard's: 3rd = G, SNARE), a lower key toggles it (held: selected), AC accents", ok);

    press(B_GLO);
    ok = ow_glo_on() && ow.glo_pg == 0u && !ow_seq_on();
    press(B_SEQ);
    ok &= ow.on && !ow_glo_on() && ow_seq_on();
    press(B_ENV);
    ok &= !ow.on && op.pg == OP_ENV;
    press(B_SEQ);
    ok &= ow.on && !op.pg;
    bad += check("GLO: our settings page (another button closes it); ENV: our ENV page; SEQ comes back", ok);
    {   /* GLO: tap = the next page, KNOB 1 on CLICK steps the metronome, SELECT the pages; held: MIDI LEARN */
        uint32_t was;
        press(B_GLO);
        ok = ow_glo_on() && ow.glo_pg == 0u;                  /* (Dec 18: GUIDE first) */
        press(B_GLO);
        press(B_GLO);
        ok &= ow.glo_pg == 2u;                                /* CLICK */
        was = menu_get(MI_CLICK);
        turn(EN_K1, 1);
        ok &= menu_get(MI_CLICK) == (was + 1u < menu_n(MI_CLICK) ? was + 1u : was);
        turn(EN_K1, -5);
        ok &= menu_get(MI_CLICK) == 0u;
        turn(EN_SELECT, 2);
        ok &= ow.glo_pg == 4u && ow_glo_on();                 /* MIDI */
        frames(2);
        press(B_HOME);
        ok &= !ow_glo_on();
        btn_down(B_GLO); frames(700); btn_up(B_GLO); frame();
        ok &= ui.ml.on && !ow_glo_on();
        btn_down(B_GLO); frames(700); btn_up(B_GLO); frame();
        ok &= !ui.ml.on;
        bad += check("GLO: tapped again the next page, KNOB 1 a setting (CLICK), SELECT the pages; held: MIDI LEARN", ok);
    }
    {   /* (Dec 18) GUIDE: GLO's first page; it opens on the topic of the screen it came from; KNOB 1 topics, KNOB 2
         * scrolls a long one; every topic's lines fit the screen's width */
        uint32_t t, okw = 1;
        press(B_HOME); frames(2);
        ow.glo_pg = 0;
        press(B_GLO); frames(2);
        ok = ow_glo_on() && ow.glo_pg == 0u && ow_gd == GD_HOME;
        press(B_HOME); frames(2);                             /* (GLO closed by another button) */
        ow_pg_open(OP_FX); frames(2);
        ow.glo_pg = 0;
        press(B_GLO); frames(2);
        ok &= ow_gd == GD_FX;
        turn(EN_K1, -20);
        ok &= ow_gd == GD_BASICS;
        turn(EN_K1, 40);
        ok &= ow_gd == OW_NGUIDE - 1u;
        for (t = 0; t < OW_NGUIDE; t++) {
            ow_gd = (uint8_t)t;
            ui.force = 1;
            frames(2);
            okw &= ow_gd_rows >= 3u && ow_gd_rows <= 16u;
        }
        ow_gd = GD_PERFORM; ow_gd_sc = 0; ui.force = 1; frames(2);
        turn(EN_K2, 20);
        ok &= okw && (ow_gd_rows > OW_GD_VIS ? ow_gd_sc == ow_gd_rows - OW_GD_VIS : ow_gd_sc == 0u);
        press(B_HOME); frames(2);
        ok &= !ow_glo_on();
        bad += check("GLO GUIDE: first page, opens on the screen's topic, KNOB 1 topics, KNOB 2 scrolls", ok);
    }
    {   /* PRESETS: KITS, the 14 categories, USER; a detent a sound; OCT held: a category, the octave unchanged */
        uint32_t k, c, e;
        int8_t oct = song.octave;
        press(B_HOME);
        e = ow_list_at(0, &k, &c);
        while (ow_list_pos() != 0u)
            turn(EN_PRESET, 1);
        ok = TSEL->eng_req == e && TSEL->preset == k && str_eq(ENGINES[ENGI_DRUM]->presets[TSEL->preset].name, "COLD MACHINE");
        turn(EN_PRESET, 1);
        ok &= ow_list_pos() == 1u;
        btn_down(B_OCTUP); frames(32);
        turn(EN_PRESET, 1);
        ok &= ow_list_pos() == OW_KITS && ow_cat_of(ow_list_pos()) == 1u;   /* DRIVE's first */
        turn(EN_PRESET, 1);
        ok &= ow_cat_of(ow_list_pos()) == 2u;
        turn(EN_PRESET, -1);
        ok &= ow_list_pos() == OW_KITS;
        btn_up(B_OCTUP); frames(32);
        ok &= song.octave == oct && TSEL->eng_req == OW_LIST[0][1];
        bad += check("PRESETS: KITS first, a sound a detent; OCT held: a category a detent, the octave as it was", ok);
    }
    {   /* (Dec 20, one EDIT layout) EDIT tapped again turns its pages: OSC, FILTER, FILTER ENV, VOICE, round; held:
         * FILTER ENV at once; SELECT picks the track on them all. SUPERSAW: FILTER's KNOB 3 its ENV AMOUNT */
        set_engine_of(TSEL, ENGI_JP); apply_preset_to(TSEL, 0); TSEL->engine = TSEL->eng_req;
        int16_t a0;
        uint32_t sel0 = song.sel, cur;
        btn_down(B_EDIT); frames(600);
        ok = op.pg == OP_FENV;
        btn_up(B_EDIT); frames(32);
        ok &= op.pg == OP_FENV && ow_pg_pages(TSEL, &cur) == 4u && cur == 2u && str_eq(ow_pg_title(TSEL), "FILTER ENV");
        press(B_EDIT);
        ok &= op.pg == OP_AMP && str_eq(ow_pg_title(TSEL), "VOICE") && ow_pg_pages(TSEL, &cur) == 4u && cur == 3u;
        press(B_EDIT);
        ok &= op.pg == OP_EDIT && !op.edit2 && str_eq(ow_pg_title(TSEL), "OSC");
        press(B_EDIT);
        ok &= op.pg == OP_EDIT && op.edit2 && str_eq(ow_pg_title(TSEL), "FILTER");
        a0 = TSEL->p[P_E0 + JP_ENV];
        turn(EN_K3, -2);
        ok &= TSEL->p[P_E0 + JP_ENV] != a0;
        press(B_EDIT);
        ok &= op.pg == OP_FENV;
        turn(EN_SELECT, 1);
        ok &= song.sel == (sel0 + 1u) % NTRK && op.pg == OP_FENV;
        turn(EN_SELECT, -1);
        bad += check("EDIT tapped again: OSC, FILTER, FILTER ENV, VOICE, round; held: FILTER ENV; SELECT the track", ok);
    }

    /* ---- install 2: hold HOME, the song view's rhythms and CLR, drum CLR ---- */
    ui_power_on();
    press(B_SEQ);
    btn_down(B_HOME); frames(600);
    ok = ow_mute_on() && !ui.menu;
    tap(white(0));                                        /* mute 1 */
    ok &= ow.mute == 1u && ow_quiet == 1u && gates() == 0;
    tap(white(5));                                        /* solo 2: 1 muted, 3 and 4 quiet */
    ok &= ow.solo == 2u && ow_quiet == 0xDu;
    tap(white(6));                                        /* (Dec 7) solo 3 too: 2 and 3 sound */
    ok &= ow.solo == 6u && ow_quiet == 0x9u;
    tap(white(6));
    {   /* (Dec 10: swapped with HOME's) KNOB 1 VOLUME, KNOB 3 CIRCUIT's MIX of the selected track; the sound's own
         * four are on HOME now */
        uint32_t id = ENGINES[TSEL->eng_req % NENGINES]->knob[2];
        int16_t was = TSEL->p[id], lv = TSEL->p[P_LEVEL], dry = TSEL->p[P_SLRATE];
        turn(EN_K3, -2);
        ok &= TSEL->p[id] == was && TSEL->p[P_SLRATE] == dry + 4;
        turn(EN_K1, -3);
        ok &= TSEL->p[P_LEVEL] < lv;
        TSEL->p[P_SLRATE] = dry;
        TSEL->p[P_LEVEL] = lv;
    }
    btn_up(B_HOME); frames(32);
    ok &= ow_mute_on() && !ui.menu && ow.on && ow_quiet == 0xDu;   /* let go: the view stays open */
    tap(white(5)); tap(white(0));                         /* (its keys, HOME let go: silent) */
    ok &= ow_quiet == 0u && gates() == 0;
    press(B_PLAY); transport_req = 0; frames(32);         /* (Dec 7) PLAY: the transport, the view stays */
    ok &= ow_mute_on();
    press(B_SEQ); frames(32);                             /* another button closes it (and does its job) */
    ok &= !ow_mute_on() && ow.on;
    bad += check("HOME held: 1-4 mute, 5-8 solo (several), KNOB 1 VOLUME, KNOB 3 CIRCUIT; let go: stays open (its keys silent; PLAY keeps it), a button closes it", ok);

    btn_down(B_HOME); frames(1600); btn_up(B_HOME); frames(32);
    ok = !ui.menu && ow_mute_on();                       /* (no MENU: GLO's pages; the mute view latched) */
    press(B_HOME); frames(32);
    ok &= !ui.menu && !ow_mute_on();
    press(B_SEQ);
    press(B_HOME);
    if (ow.on || !ui.home) printf("  (on %d home %d)\n", ow.on, ui.home);
    ok &= !ow.on && op.pg == OP_HOME;
    bad += check("HOME held 1.5 s: the mute view stays (no MENU); HOME tapped: our HOME page (the SEQ page goes)", ok);

    press(B_SEQ);
    btn_down(B_SEQ); frames(600);
    turn(EN_K1, 2);                                       /* EBM: after NEW SEQ (Dec 8), the first rhythm (Dec 7: the SK-1's four last) */
    trk[0].step[0].time = ST_NOTE; trk[0].step[0].n = 1; trk[0].step[0].note[0] = 60;   /* (a synth's step: cleared) */
    ok = ow.pick == 2u && ow_rhy_of(12u) == 0u && str_eq(GRIDS[ow_rhy_of(15u)].name, "SK DISCO") && str_eq(ow_pick_rhy_name(1u), "NEW SEQ") &&
         str_eq(ow_pick_rhy_name(8u), "COLDWAVE") && str_eq(ow_pick_rhy_name(11u), "WITCH");   /* (Dec 8: four genres after ECLASH) */
    btn_up(B_SEQ); frames(32);
    ok &= ow.seq_view && song.sel == 0u;                  /* let go: the view stays, nothing loaded yet */
    press(B_SEQ);                                         /* SEQ closes it: the rhythm loads (Dec 26: over changes, asked) */
    ok &= ui.confirm == CF_LOAD_PROJ && trk[0].step[0].n == 1u;
    press(B_HOME); frame();                               /* HOME: loads, the changes go */
    ok &= !ui.confirm && !ow.seq_view && song.sel == 3u && song.g[G_BPM] == 124 && trk[3].p[P_SLEN] == 16 && trk[3].step[0].hit == GRIDS[4].hit[0] &&
          str_eq(ENGINES[ENGI_DRUM]->presets[trk[3].preset].name, "BODY") && ow.pick == 0u && !trk[0].step[0].n;
    {   /* (Dec 7, Notes 10) the song is named after the rhythm, a new song (no slot) */
        char nm[16];
        project_cur_name(nm);
        ok &= str_eq(nm, "EBM") && proj_cur_slot() == PROJ_NO_SLOT && ow_world() == 25u;   /* (Dec 16: EBM opens on IRIS) */
        {   /* (Dec 8) its bass, pad, lead on tracks 1-3 */
            char s0[24], s1[24], s2[24];
            sound_name(&trk[0], s0); sound_name(&trk[1], s1); sound_name(&trk[2], s2);
            ok &= str_eq(s0, "EBM SEQ") && str_eq(s1, "HOLLOW PAD") && str_eq(s2, "SYNC SWEEP");
            if (!ok) printf("  (beat sounds: %s / %s / %s)\n", s0, s1, s2);
        }
    }
    bad += check("SEQ held, KNOB 1 a rhythm: the view stays open; a button closes it and it loads (its kit, tempo, the drum track selected, the other tracks' steps cleared; the song named after it)", ok);
    {   /* (Dec 8) NEW SEQ: the first pick: every track's steps cleared, ETHER, named NEW SEQ; SK POP opens on ETHER too */
        char nm[16];
        uint32_t i;
        song.sel = 3;
        btn_down(B_SEQ); frames(600); turn(EN_K1, -1); btn_up(B_SEQ); frames(32); press(B_SEQ);   /* (from EBM, Dec 26) */
        project_cur_name(nm);
        ok = str_eq(nm, "NEW SEQ") && ow_world() == 6u;
        for (i = 0; i < NTRK; i++) ok &= !trk[i].step[0].hit && !trk[i].step[0].n;
        ok &= OW_RHY_WORLD[0] == 6u && OW_RHY_WORLD[3] == 6u;
    }
    bad += check("song view: NEW SEQ first (empty, ETHER); each rhythm its world, the SK-1's ETHER", ok);

    btn_down(B_REC); frames(600); btn_up(B_REC); frames(32);   /* drums: REC long-pressed, KNOB 4 TRACK, OCT+ */
    turn(EN_K4, 2); press(B_OCTUP); press(B_REC); frames(32);
    for (i = 0, ok = 1; i < NSTEP; i++)
        ok &= !trk[3].step[i].hit;
    bad += check("drums: REC's page: the drum track cleared", ok);

    song.sel = 0;
    frame();
    tap(white(2));
    {
        uint32_t had = 0, oct = (uint32_t)(song.octave + 8);
        for (i = 0; i < NSTEP; i++)
            had += trk[0].step[i].time == ST_NOTE && trk[0].step[i].n;
        btn_down(B_SEQ); frames(600);
        tap(blk(10));                                     /* (the keys: silent, no clear) */
        btn_up(B_SEQ); frames(32);
        ok = had > 0u && ow.seq_view && gates() == 0;
        press(B_REC); frames(32);                         /* REC once: armed, nothing cleared, not recording */
        ok &= ow.seq_view && !song.rec && trk[0].step[0].time == ST_NOTE;
        press(B_REC); frames(32);                         /* REC again: the song cleared */
        for (i = 0; i < NSTEP; i++)
            ok &= trk[0].step[i].time != ST_NOTE || !trk[0].step[i].n;
        ok &= ow.seq_view && !song.rec;
        press(B_OCTDN); frames(32);                       /* OCT-: put back, the octave as it was */
        for (i = 0, had = had; i < NSTEP; i++)
            had -= trk[0].step[i].time == ST_NOTE && trk[0].step[i].n;
        ok &= had == 0u && (uint32_t)(song.octave + 8) == oct && ow.seq_view;
        press(B_SEQ);
        if (!ok) printf("  (song clear: had-left %d, view %d, rec %d)\n", (int)had, ow.seq_view, song.rec);
    }
    bad += check("song view: REC twice clears the song, OCT- puts it back (the keys silent, no recording)", ok);

    /* ---- install 3: the track pages ---- */
    ui_power_on();
    song.sel = 0;                                         /* ANALOG: ENV = CUTOFF RESO ATTACK RELEASE */
    press(B_HOME);
    ok = op.pg == OP_HOME;
    {   /* (Dec 17) HOME: the mix's four, VOLUME PAN CIRCUIT WIDTH, as PERFORM's (Dec 10 they were the sound's own) */
        const engine_t *e = ENGINES[trk[0].eng_req];
        int16_t was = trk[0].p[e->knob[0]], lv = trk[0].p[P_LEVEL], pn = trk[0].p[P_PAN];
        turn(EN_K1, -3);
        turn(EN_K2, 2);
        ok &= trk[0].p[e->knob[0]] == was && trk[0].p[P_LEVEL] != lv && trk[0].p[P_PAN] != pn;
        trk[0].p[P_LEVEL] = lv;
        trk[0].p[P_PAN] = pn;
    }
    press(B_ENV);
    {
        const engine_t *e = ENGINES[trk[0].eng_req];
        uint32_t k0 = ow_uni(&trk[0]) >= 0 ? (uint32_t)P_ATK : e->knob[0];   /* (Dec 20: the five's ENV is the ADSR) */
        int16_t c = trk[0].p[k0];
        turn(EN_K1, 2);
        ok &= op.pg == OP_ENV && trk[0].p[k0] != c;
    }
    press(B_FX);
    i = (uint32_t)trk[0].p[P_REV];
    turn(EN_K3, 5);
    ok &= op.pg == OP_FX && trk[0].p[P_REV] == (int16_t)(i + 5);
    trk[0].p[P_LD_PIT] = trk[0].p[P_LD_FLT] = trk[0].p[P_LD_SHP] = trk[0].p[P_LD_AMP] = 0;   /* (the sound's own LFO off:
                                                           * a JUNO program brings its own depths) */
    op.ldest[0] = 0;
    press(B_LFO);
    turn(EN_K4, 6);                                       /* DEPTH on PITCH */
    ok &= op.pg == OP_LFO && trk[0].p[P_LD_PIT] == 6;
    turn(EN_K3, 1);                                       /* DEST: FILTER, the depth moves */
    ok &= !trk[0].p[P_LD_PIT] && trk[0].p[P_LD_FLT] == 6;
    turn(EN_K2, 1);
    ok &= trk[0].p[P_LSYNC] >= 1;
    press(B_ARP);
    turn(EN_K1, 1);
    ok &= op.pg == OP_ARP && trk[0].p[P_AMODE] == 1;
    press(B_ARP);
    ok &= op.pg == OP_CHORD;
    press(B_EDIT);
    ok &= op.pg == OP_EDIT && !op.edit2;
    press(B_EDIT);
    ok &= op.edit2 == (str_eq(ENGINES[trk[0].eng_req]->page_title[1], "-") ? 0 : 1);
    bad += check("track pages: HOME ENV FX LFO (DEST moves the depth) ARP / CHORD EDIT 1 / 2, each knob its setting", ok);

    {   /* (Dec 20, one EDIT layout) the five synth engines: ENV the AMP ENV (ATTACK DECAY SUSTAIN RELEASE); EDIT's FILTER
         * starts CUTOFF RESO ENV AMT; FILTER ENV the filter's A D S R (FMINI three, JUNO none: its one envelope); VOICE
         * starts GLIDE MODE (JUNO: KEY TRACK ..). The knobs nobody reached before have their ranges (SEMI goes below 0) */
        static const uint8_t EN[5] = {ENGI_P600, ENGI_JUNO, ENGI_JP, ENGI_FMINI, ENGI_OBV};   /* (all four pages) */
        static const uint8_t ADSR[4] = {P_ATK, P_DEC, P_SUS, P_REL};
        static const char *const ALB[4] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
        const char *lb;
        uint32_t q, k, cur;
        ok = 1;
        song.sel = 0;
        for (q = 0; q < (FM1SK_OBV ? 5u : 4u); q++) {
            uint32_t ju = EN[q] == ENGI_JUNO, fm = EN[q] == ENGI_FMINI;
            set_engine_of(&trk[0], EN[q]);
            apply_preset_to(&trk[0], 0);
            trk[0].engine = trk[0].eng_req;
            press(B_ENV);
            ok &= op.pg == OP_ENV && str_eq(ow_pg_title(&trk[0]), "AMP ENV");
            for (k = 0; k < 4u; k++) {
                ok &= ow_pg_id(k, &lb) == ADSR[k] && str_eq(lb, ALB[k]);
                {
                    int16_t a0 = trk[0].p[ADSR[k]];
                    turn((uint32_t)(EN_K1 + k), a0 > 64 ? -3 : 3);
                    ok &= trk[0].p[ADSR[k]] != a0;
                }
            }
            press(B_EDIT);
            ok &= op.pg == OP_EDIT && !op.edit2 && ow_pg_pages(&trk[0], &cur) == 4u && cur == 0u;
            press(B_EDIT);
            ok &= str_eq(ow_pg_title(&trk[0]), "FILTER");
            (void)ow_pg_id(0, &lb); ok &= str_eq(lb, "CUTOFF");
            (void)ow_pg_id(1, &lb); ok &= str_eq(lb, "RESO");
            (void)ow_pg_id(2, &lb); ok &= str_eq(lb, "ENV AMT");
            press(B_EDIT);
            ok &= op.pg == OP_FENV;
            (void)ow_pg_id(0, &lb); ok &= str_eq(lb, ju ? "POLARITY" : "ATTACK");
            if (!ju) {
                (void)ow_pg_id(2, &lb); ok &= str_eq(lb, "SUSTAIN");
                ok &= ow_pg_id(3, &lb) == (fm ? 0xFFu : (uint32_t)P_FM1_REL);
            }
            press(B_EDIT);
            ok &= op.pg == OP_AMP && str_eq(ow_pg_title(&trk[0]), "VOICE");
            (void)ow_pg_id(0, &lb); ok &= str_eq(lb, "GLIDE") && ow_pg_id(0, &lb) == P_GLIDE;
            press(B_EDIT);
            ok &= op.pg == OP_EDIT && !op.edit2;
            if (!ok) { printf("  (engine %u)\n", (unsigned)EN[q]); break; }
        }
        set_engine_of(&trk[0], ENGI_JP); apply_preset_to(&trk[0], 0); trk[0].engine = trk[0].eng_req;
        ow_pg_open(OP_AMP);
        trk[0].p[JP_SEMI] = 0;
        turn(EN_K4, -5);
        ok &= trk[0].p[JP_SEMI] == -5;
        set_engine_of(&trk[0], ENGI_P600); apply_preset_to(&trk[0], 0); trk[0].engine = trk[0].eng_req;
        ow_pg_open(OP_AMP);
        trk[0].p[P6_SYNC] = 0;
        turn(EN_K4, 9);
        ok &= trk[0].p[P6_SYNC] == 1;
        press(B_HOME);
    }
    bad += check("the five synths, one EDIT: AMP ENV the ADSR; OSC, FILTER, FILTER ENV (its ADSR), VOICE; new knobs' ranges", ok);
    {   /* (Dec 7) a sound load: the CIRCUIT bend and WIDTH reset with the sound; LEVEL and the ARP stay the track's */
        song.sel = 0;
        set_engine_of(&trk[0], ENGI_JP); apply_preset_to(&trk[0], 0); trk[0].engine = trk[0].eng_req;
        trk[0].p[P_SLCR] = 5; trk[0].p[P_SLDEPTH] = 90; trk[0].p[P_SPRD] = 100; trk[0].p[P_LEVEL] = 70; trk[0].p[P_AMODE] = 2;
        trk[0].p[P_E0 + 4] = 3;
        apply_preset_to(&trk[0], 1);
        ok = trk[0].p[P_SLCR] == TP[P_SLCR].def && trk[0].p[P_SLDEPTH] == TP[P_SLDEPTH].def && trk[0].p[P_SPRD] != 100 &&
             trk[0].p[P_LEVEL] == 70 && trk[0].p[P_AMODE] == 2 && trk[0].p[P_E0 + 4] == JP_PRESETS[1].e[4];
        trk[0].p[P_AMODE] = 0; trk[0].p[P_LEVEL] = TP[P_LEVEL].def;
    }
    bad += check("a sound load resets the CIRCUIT bend, WIDTH and the sound's settings; LEVEL and ARP stay the track's", ok);
    {   /* (Dec 7) MONO's EDIT 1: K1..K3 named as each engine names them */
        const char *lb;
        song.sel = 0;
        set_engine_of(&trk[0], ENGI_MONO); apply_preset_to(&trk[0], 0); trk[0].engine = trk[0].eng_req;
        press(B_EDIT);
        op.edit2 = 0;
        (void)ow_pg_id(1, &lb);
        ok = str_eq(lb, "DETUNE") && str_eq(ENGINES[ENGI_MONO]->presets[0].name, "DRONE HIVE");   /* HIVE */
        trk[0].p[P_E0 + MDP_TYPE] = MDT_CHOIR;
        (void)ow_pg_id(1, &lb); ok &= str_eq(lb, "VOWEL");
        (void)ow_pg_id(2, &lb); ok &= str_eq(lb, "BREATH");
        (void)ow_pg_id(3, &lb); ok &= str_eq(lb, "CROWD");
        (void)ow_pg_id(0, &lb); ok &= str_eq(lb, "TYPE");
        press(B_ENV);                                     /* (Dec 20) its ENV: the AMP ENV, as the synths' */
        ok &= ow_pg_id(0, &lb) == P_ATK && ow_pg_id(3, &lb) == P_REL && str_eq(ow_pg_title(&trk[0]), "AMP ENV");
        press(B_HOME);
    }
    bad += check("MONO: K1..K3 named by the engine (HIVE: DETUNE CROSS SHARP; CHOIR: VOWEL BREATH CROWD); DRONE HIVE; ENV the ADSR", ok);
#if FM1SK_OBV
    {   /* (Dec 7) OBERVAVE: a program loads its patch (PROG), the host's parts of it (MONO, the filter envelope), its level;
         * it sounds, in key; the ENV pages reach its filter */
        const char *lb;
        uint32_t pi = 0, b, i;
        static int32_t o[2u * CTL];
        int32_t pk = 0;
        song.sel = 0;
        set_engine_of(&trk[0], ENGI_OBV); apply_preset_to(&trk[0], pi); trk[0].engine = trk[0].eng_req;
        ok = trk[0].p[P_E0 + OB_PROG] == 0 && trk[0].p[P_VOICE] == V_LEGATO && trk[0].p[OB_FA] == OBV_X[0][0] &&
             trk[0].p[P_SGAIN] == OBV_LIBGAIN[0] && str_eq(ENGINES[ENGI_OBV]->presets[0].name, "OB BASS");
        apply_preset_to(&trk[0], 11);                 /* OB BRASS: POLY, its own program */
        ok &= trk[0].p[P_E0 + OB_PROG] == 11 && trk[0].p[P_VOICE] == V_POLY;
        song.master_q12 = 4096;
        for (b = 0; b < 300u; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }   /* (the engine switch's fade) */
        trk_note_on(&trk[0], 57, 100);
        for (b = 0; b < 200u; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
            for (i = 0; i < 2u * CTL; i++) pk = o[i] > pk ? o[i] : -o[i] > pk ? -o[i] : pk;
        }
        trk_note_off(&trk[0], 57);
        ok &= pk > 2000 && pk < 60000;
        press(B_HOME);
        ow_pg_open(OP_FENV);
        ok &= ow_pg_id(0, &lb) == OB_FA && str_eq(lb, "ATTACK");
        ow_pg_open(OP_EDIT);
        op.edit2 = 1;
        ok &= ow_pg_id(0, &lb) == P_E0 + OB_CUT && str_eq(lb, "CUTOFF");
        op.edit2 = 0;
        press(B_HOME);
        if (!ok) printf("  (OBERVAVE peak %d, prog %d, voice %d)\n", (int)pk, trk[0].p[P_E0 + OB_PROG], trk[0].p[P_VOICE]);
    }
    bad += check("OBERVAVE: a program loads its patch, MONO / POLY, the filter envelope and its level; it sounds; ENV pages", ok);
#endif
    {   /* (Dec 7) a press always does its job: a firm tap (0.35 s) of HOME from SEQ goes HOME; from
         * each view held open (HOME's, FX's, the song view) every page button closes it and opens its page */
        static const uint32_t BB[6] = {B_HOME, B_SEQ, B_EDIT, B_ENV, B_LFO, B_ARP};
        static const uint8_t PG[6] = {OP_HOME, 0, OP_EDIT, OP_ENV, OP_LFO, OP_ARP};
        uint32_t v, b;
        ok = 1;
        ui_power_on(); song.sel = 1; press(B_HOME); press(B_SEQ);
        btn_down(B_HOME); frames(350); btn_up(B_HOME); frame();
        ok &= op.pg == OP_HOME && !ow.on && !ow.mute_view;
        for (v = 0; v < 3u; v++)
            for (b = 0; b < 6u; b++) {
                ui_power_on(); song.sel = 1; press(B_HOME);
                if (v == 2u) press(B_SEQ);
                btn_down(v == 0u ? B_HOME : v == 1u ? B_FX : B_SEQ); frames(600); btn_up(v == 0u ? B_HOME : v == 1u ? B_FX : B_SEQ); frame();
                ok &= v == 0u ? ow.mute_view : v == 1u ? ow.fx_view : ow.seq_view;
                press(BB[b]); frames(64);
                if (v == 2u && b == 1u) {                 /* (Dec 18) the song view's own button: its next page */
                    ok &= ow.seq_view && ow.spg == 1u;
                    continue;
                }
                ok &= !ow.mute_view && !ow.fx_view && !ow.seq_view && (b == 1u ? ow.on : op.pg == PG[b] && !ow.on);
            }
        press(B_HOME);
    }
    bad += check("a press always does its job: a firm HOME tap from SEQ goes HOME; from a held view every page button", ok);
    {   /* (Dec 7) a HOME tap the UI saw late (a slow frame: down, then up 0.6 s on with nothing between) still goes HOME;
         * KNOB 1 in the song view: every click draws its pick (the body's signature changes) */
        uint32_t sg;
        ui_power_on(); song.sel = 1; press(B_HOME); press(B_ARP); frames(64);
        btn_down(B_HOME); frame(); fm1_ms += 600u; btn_up(B_HOME); frame(); frames(32);
        ok = op.pg == OP_HOME && !ow.on && !ow.mute_view;
        set_engine_of(&trk[1], ENGI_P600); trk[1].engine = trk[1].eng_req;
        press(B_SEQ); btn_down(B_SEQ); frames(600); btn_up(B_SEQ); frames(32);
        sg = ow_sig_body();
        turn(EN_K1, 1); frame();
        ok &= ow.pick == 1u && ow_sig_body() != sg;
        sg = ow_sig_body();
        turn(EN_K1, 1); frame();
        ok &= ow.pick == 2u && ow_sig_body() != sg;
        press(B_PLAY); frames(32);                        /* PLAY: the song view stays */
        ok &= ow.seq_view;
        press(B_PLAY); transport_req = 0; frames(32);
        ow.pick = 0; press(B_SEQ);
    }
    bad += check("HOME: a tap seen late still goes HOME; song view: each KNOB 1 click redraws its pick; PLAY keeps the view", ok);
    {   /* (Dec 8) REC while recording stops it all: armed on track 1, track 4 selected, REC: off (it armed track 4 before);
         * in the song view too (REC is the song's clear only when nothing records) */
        ui_power_on(); song.sel = 0; press(B_HOME);
        press(B_REC); frames(400);
        ok = song.rec == 1u;
        song.sel = 3; frame();
        press(B_REC); frames(400);
        ok &= song.rec == 0u;
        press(B_REC); frames(400);                        /* armed again (track 4) */
        press(B_SEQ); btn_down(B_SEQ); frames(600); btn_up(B_SEQ); frames(32);
        press(B_REC); frames(400);
        ok &= song.rec == 0u && ow.seq_view;
        press(B_SEQ);
    }
    bad += check("REC while recording stops it all (another track selected; the song view)", ok);
    {   /* (Dec 7, Notes 11; Dec 27) 27 drum lanes: the drum keyboard's keys (eng_drum.c OW_DKEY) in 4 banks (KNOB 2), the
         * upper keys the drum in the bank; the kit's own 8 as hits, the others as the step's notes (4 a step) */
        track_t *d = &trk[3];
        uint32_t i, lv;
        ui_power_on(); song.sel = 3; press(B_HOME); press(B_SEQ); frames(64);
        for (i = 0; i < TSTEP; i++) step_clear(&d->step[i]);
        ok = drum_track(d) && ow.bank == 0u && kb_map(d, 0) == 36 && kb_map(d, 1) == 42 && kb_map(d, 2) == 38;   /* F KICK, F# CH, G SNARE */
        turn(EN_K2, 1); frames(32);                       /* bank 2: keys 9-16 */
        ok &= ow.bank == 1u;
        ok &= grid_key_note(blk(0)) == 49u && grid_key_note(blk(7)) == 55u;   /* (its upper keys play its drums: CRASH .. SPLASH) */
        tap(blk(1)); tap(white(0)); frames(32);          /* its 2nd: D, MID TOM (47), a note, on step 1 */
        ok &= d->step[0].time == ST_NOTE && d->step[0].n == 1u && d->step[0].note[0] == 47u && !d->step[0].hit;
        turn(EN_K2, 1); frames(32);
        tap(blk(0)); tap(white(1)); frames(32);          /* bank 3's 1st: A, COWBELL (56), the kit's own: a hit */
        ok &= (d->step[1].hit & 0x80u) && !d->step[1].n;
        lv = (uint32_t)d->p[P_LN0 + 7];
        turn(EN_K3, -5); frames(32);                      /* LEVEL: the cowbell's */
        ok &= (uint32_t)d->p[P_LN0 + 7] == lv - 10u;
        d->p[P_LN0 + 7] = (int16_t)lv;
        turn(EN_K2, -2); frames(32);                      /* bank 1: step 2 has no kick */
        tap(blk(0)); frames(32);
        {
            uint32_t br, lit = ow_key_leds(&br);              /* (the selected step's brightness aside) */
            ok &= ow.bank == 0u && !(lit & (1u << white(0))) && !(lit & (1u << white(1)));
        }
        turn(EN_K2, 1); frames(32);                       /* bank 2: five non-kit sounds on step 3, the fifth refused */
        for (i = 0; i < 5u; i++) { tap(blk(i)); tap(white(2)); }
        frames(32);
        ok &= d->step[2].n == 4u;
        turn(EN_K2, 5); frames(32);                       /* (Dec 27) bank 4: keys 25-27, RIM COWBELL CHINA; its other keys silent */
        ok &= ow.bank == 3u && grid_key_note(blk(0)) == 76u && grid_key_note(blk(1)) == 67u && grid_key_note(blk(2)) == 52u &&
              grid_key_note(blk(3)) == KB_SILENT;
        tap(blk(1)); tap(white(4)); frames(32);
        ok &= d->step[4].n == 1u && d->step[4].note[0] == 67u && !d->step[4].hit;
        tap(blk(5)); frames(32);                          /* (no drum there: the chosen one stays) */
        ok &= ow.lane == 1u;
        turn(EN_K2, -1); frames(32); tap(blk(7)); frames(32); turn(EN_K2, 1); frames(32);
        ok &= ow.bank == 3u && ow.lane == 2u && ow_glane() == 26u;   /* (from a full bank's last drum: this one's last) */
        turn(EN_K2, -3); frames(32);
        tap(blk(0));
        press(B_HOME);
    }
    bad += check("drums: the drum keyboard from F (KICK); 27 lanes, KNOB 2 the bank, upper keys the drum; the kit's 8 as hits, others as notes (4 a step); KNOB 3 LEVEL", ok);
    {   /* (Dec 21) recorded live and stopped with PLAY (REC still armed): the cursor step's notes light (they
         * stayed dark while armed); a drum track: the chosen drum becomes the last one recorded, so its hits light */
        track_t *d = &trk[3];
        uint32_t s, p, sn = 99, lit, m = 0, want = 0, n = 0;
        ui_power_on(); song.sel = 0; press(B_HOME); press(B_SEQ); frames(64);
        for (s = 0; s < TSTEP; s++) step_clear(&trk[0].step[s]);
        trk[0].p[P_SLEN] = 16; frames(32);
        press(B_REC); aframes(200);
        for (s = 0; s < 3u; s++) { key_down(white(s)); aframes(120); key_up(white(s)); aframes(250); }
        press(B_PLAY); aframes(300);
        ok = song.rec == 1u && !song.playing;
        for (s = 0; s < 16u; s++)
            if (trk[0].step[s].time == ST_NOTE && trk[0].step[s].n) {
                ow.sel = (int16_t)s; frames(32); lit = lit_keys(); n++;
                for (p = 0; p < 27u; p++)
                    if (kb_map(&trk[0], p) == trk[0].step[s].note[0])
                        ok &= (lit >> p) & 1u;
            }
        ok &= n == 3u;
        press(B_REC); frames(32);
        ui_power_on(); song.sel = 3; press(B_HOME); press(B_SEQ); frames(64);
        for (s = 0; s < TSTEP; s++) step_clear(&d->step[s]);
        d->p[P_SLEN] = 16; frames(32);
        for (p = 0; p < 27u; p++) if (kb_map(d, p) == 38u) sn = p;   /* the snare's key */
        ow.bank = 0; ow.lane = 0;                         /* KICK chosen */
        ok &= sn < 27u;
        press(B_REC); aframes(200);
        for (s = 0; s < 3u; s++) { key_down(sn); aframes(100); key_up(sn); aframes(400); }
        press(B_PLAY); aframes(300);
        lit = lit_keys();
        for (s = 0; s < 16u; s++) {
            if (lit >> white(s) & 1u) m |= 1u << s;
            if ((ow_lanes(&d->step[s]) >> ow_glane()) & 1u) want |= 1u << s;
        }
        ok &= ow_lnote(ow_glane()) == 38 && want && m == want;
        if (!ok) printf("  (lnote %d rec %d playing %d notes %u glane %u want %04x lit %04x)\n", (int)ow_lnote(ow_glane()), song.rec, song.playing, n, ow_glane(), want, m);
        press(B_REC); frames(32); press(B_HOME);
    }
    bad += check("live recording, stopped with PLAY (REC armed): the recorded notes light on the cursor step; drums: the chosen drum follows the last one recorded", ok);
    {   /* (Dec 28) a synth track in
         * WRITE: playing, the notes go in where they are played; stopped, into the cursor step; PLAY: neither; MIDI IN: no */
        uint32_t s, k, at[3], m = 0, want = 0;
        ui_power_on(); song.sel = 0; press(B_HOME); press(B_SEQ); frames(64);
        for (s = 0; s < TSTEP; s++) step_clear(&trk[0].step[s]);
        trk[0].p[P_SLEN] = 64; trk[0].seq_active = 0; ow.wr = 1; ow.sel = 0; frames(32);
        press(B_PLAY); aframes(2300);                     /* (into the second bar) */
        ok = song.playing && !song.rec && trk[0].seq_idx >= 16u;
        for (k = 0; k < 3u; k++) {
            at[k] = trk[0].seq_idx;
            key_down(white(k)); aframes(100); key_up(white(k)); aframes(300);
            ok &= ow.bar == trk[0].seq_idx / 16u;         /* the screen goes along while you play */
        }
        for (s = 0; s < 64u; s++) if (trk[0].step[s].time == ST_NOTE && trk[0].step[s].n) m++;
        for (k = 0; k < 3u; k++)
            for (s = at[k]; s < at[k] + 2u; s++)
                if (trk[0].step[s].n == 1u && trk[0].step[s].note[0] == kb_map(&trk[0], white(k))) { want++; break; }
        ok &= m == 3u && want == 3u;
        midi_note_event(0, 50, 100); aframes(100); midi_note_event(0, 50, 0); aframes(50);
        for (s = 0, k = 0; s < 64u; s++) k += trk[0].step[s].time == ST_NOTE && trk[0].step[s].n;
        ok &= k == 3u;
        press(B_SCL); frames(32); ok &= !ow.wr;           /* PLAY */
        key_down(white(5)); aframes(100); key_up(white(5)); aframes(100);
        for (s = 0, k = 0; s < 64u; s++) k += trk[0].step[s].time == ST_NOTE && trk[0].step[s].n;
        ok &= k == 3u;
        press(B_SCL); press(B_PLAY); aframes(100);        /* WRITE again, stopped: the cursor step */
        ow.bar = 3; ow.sel = 60; tap(white(4));
        ok &= !song.playing && trk[0].step[60].n == 1u && trk[0].step[60].note[0] == kb_map(&trk[0], white(4));
        if (!ok) printf("  (playing %d rec %d notes %u right %u now %u bar %u at %u sel %d)\n", song.playing, song.rec, m, want, k, ow.bar, trk[0].seq_idx, ow.sel);
        bad += check("SEQ, WRITE, playing: the notes go in where they are played, the screen follows; PLAY and MIDI IN: nothing (Dec 28)", ok);

        /* REC on, another track chosen: it records there (it stayed on the first, and REC only said REC OFF) */
        for (s = 0; s < TSTEP; s++) step_clear(&trk[1].step[s]);
        trk[1].p[P_SLEN] = 64; song.sel = 0;
        press(B_REC); aframes(200); ok = song.rec == 1u && song.playing;
        track_select(1); aframes(100);
        key_down(white(2)); aframes(100); key_up(white(2)); aframes(200);
        for (s = 0, k = 0; s < 64u; s++) k += trk[1].step[s].time == ST_NOTE && trk[1].step[s].n;
        ok &= song.rec == 2u && k == 1u;
        press(B_REC); aframes(100); ok &= !song.rec; press(B_PLAY); aframes(100);
        bad += check("REC on: it goes along to the track you choose (Dec 28)", ok);

        /* drums, PLAY: every key its drum, no step written (the lower keys were silent and put steps in) */
        ui_power_on(); song.sel = 3; press(B_HOME); press(B_SEQ); frames(64);
        for (s = 0; s < TSTEP; s++) step_clear(&trk[3].step[s]);
        trk[3].p[P_SLEN] = 16; ow.wr = 0; frames(32); ok = 1;
        for (k = 0; k < 27u; k++) {
            key_down(k); frame(); ok &= kb_note[k] == kb_map(&trk[3], k) && kb_note[k] != KB_SILENT && ((lit_keys() >> k) & 1u); key_up(k); frame();
        }
        for (s = 0; s < TSTEP; s++) ok &= !trk[3].step[s].n && !trk[3].step[s].hit;
        ow.wr = 1; frames(32); tap(white(2)); ok &= trk[3].step[2].hit || trk[3].step[2].n;   /* WRITE: the steps */
        press(B_HOME);
        bad += check("drums, PLAY: every key its drum, nothing written; WRITE: the keys are the steps (Dec 28)", ok);
    }
    {   /* (Dec 28) a chord's names on SEQ's top line, shorter where the section's name leaves too little room */
        uint32_t k0 = song.sel, q;
        for (q = 0; q < NTRK && drum_track(TSEL); q++) song.sel = (uint8_t)q;     /* (a synth track) */
        step_t keep = TSEL->step[0], *s = &TSEL->step[0];
        int32_t sel0 = ow.sel;
        char a[32], b[32], c[32];
        ow.sel = 0;
        step_clear(s);
        s->time = ST_NOTE; s->n = 4;
        s->note[0] = 61; s->note[1] = 66; s->note[2] = 70; s->note[3] = 75;
        s->flags |= SF_ACCENT;
        ok = !drum_track(TSEL);
        ow_info(a, sizeof a, 0); ow_info(b, sizeof b, 1); ow_info(c, sizeof c, 2);
        ok &= str_eq(a, "C#4 F#4 A#4 D#5  ACC") && str_eq(b, "C#4 F# A# D#  ACC") && str_eq(c, "ACC");
        if (!ok) printf("    [%s] [%s] [%s] drum %d\n", a, b, c, drum_track(TSEL));
        *s = keep;
        ow.sel = (int16_t)sel0;
        song.sel = (uint8_t)k0;
        bad += check("a chord's names on SEQ: whole, without octaves, or its flags alone (Dec 28)", ok);
    }
    {   /* (Dec 21) SEQ on a synth track while playing: the keys light the notes as they play, as HOME;
         * stopped: the cursor step's notes */
        uint32_t s, ka = 99, kb = 99, lit, sawb = 0, sawa = 0;
        uint8_t na = 57, nb = 64;
        ui_power_on(); song.sel = 0; press(B_HOME); press(B_SEQ); frames(64);
        for (s = 0; s < TSTEP; s++) step_clear(&trk[0].step[s]), trk[0].step[s].time = ST_REST;
        trk[0].p[P_SLEN] = 16;
        for (s = 0; s < 27u; s++) { if (kb_map(&trk[0], s) == na) ka = s; if (kb_map(&trk[0], s) == nb) kb = s; }
        trk[0].step[0].time = ST_NOTE; trk[0].step[0].n = 1; trk[0].step[0].note[0] = na; trk[0].step[0].vel = 100;
        trk[0].step[8].time = ST_NOTE; trk[0].step[8].n = 1; trk[0].step[8].note[0] = nb; trk[0].step[8].vel = 100;
        ow.sel = 0; frames(32);
        ok = ka < 27u && kb < 27u && (lit_keys() >> ka & 1u) && !(lit_keys() >> kb & 1u);   /* stopped: step 1's note */
        press(B_PLAY);
        for (s = 0; s < 60u && !(sawb && sawa); s++) {      /* a bar at 120: 2 s; both notes seen lit in turn */
            aframes(48);
            lit = lit_keys();
            if (trk[0].seq_n && trk[0].seq_notes[0] == nb) sawb |= (lit >> kb & 1u) && !(lit >> ka & 1u);
            if (trk[0].seq_n && trk[0].seq_notes[0] == na) sawa |= (lit >> ka & 1u) && !(lit >> kb & 1u);
        }
        ok &= sawa && sawb && ow.seq_view == 0;
        if (!ok) printf("  (keys %u %u, saw %u %u)\n", ka, kb, sawa, sawb);
        press(B_PLAY); frames(64); press(B_HOME);
    }
    bad += check("SEQ, a synth track: playing, the keys light the notes as they play (as HOME); stopped, the cursor step's", ok);

    /* ---- install 4: hold FX, HOME keys 9..16, SEL HOLD ---- */
    ui_power_on();
    song.sel = 0;
    press(B_HOME);
    btn_down(B_FX); frames(600);
    ok = ow_fx_on();
    key_down(white(0)); frame(); key_up(white(0)); frame();
    ok &= gates() == 0;
    turn(EN_K1, 2);                                       /* REVERB */
    i = (uint32_t)song.g[G_RTYPE];
    turn(EN_K2, -1);
    ok &= ow.fx_sel == 2u && song.g[G_RTYPE] == (int16_t)(i - 1u);
    i = (uint32_t)song.g[G_RSIZE];
    turn(EN_K3, 3);
    ok &= song.g[G_RSIZE] == (int16_t)(i + 3u);
    turn(EN_K1, 1);                                       /* INSERT: the track's, OFF .. DUCK (Dec 8), CHORUS left out */
    turn(EN_K2, 20);
    ok &= ow.fx_sel == 3u && trk[0].p[P_ITYPE] == 12;
    turn(EN_K2, -4);
    ok &= trk[0].p[P_ITYPE] == 7;                         /* (DUCK APAN TREM RING FLANGER: 9 skipped back to 7) */
    turn(EN_K1, 1);                                       /* CIRCUIT: AMOUNT, MIX */
    turn(EN_K4, -3);
    ok &= ow.fx_sel == 4u && trk[0].p[P_SLRATE] == 6;
    btn_up(B_FX); frames(32);
    ok &= ow_fx_on() && op.pg == OP_HOME;                 /* let go: it stays open */
    turn(EN_K4, 3);
    ok &= trk[0].p[P_SLRATE] == 0;
    press(B_FX);                                          /* FX closes it: the FX page */
    ok &= !ow_fx_on() && op.pg == OP_FX;
    bad += check("FX held: FX SETUP (effect, type, settings; INSERT, CIRCUIT the track's), stays open; FX: the FX page", ok);

    {   /* the delay's and the chorus's TYPE, on FX SETUP's KNOB 2; PING-PONG and WIDE are stereo, MONO and CHORUS as before */
        static int32_t in[CTL], w[CTL];
        uint32_t b, j;
        int32_t sl = 0, mx = 0;
        btn_down(B_FX); frames(600);
        turn(EN_K1, -4);                                  /* CHORUS */
        turn(EN_K2, 1);
        ok = song.g[G_CTYPE] == 1;
        turn(EN_K1, 1);                                   /* DELAY */
        turn(EN_K2, 1);
        ok &= song.g[G_DTYPE] == 1;
        btn_up(B_FX); frames(32);
        press(B_FX);
        for (j = 0; j < CTL; j++) in[j] = j == 0 ? 20000 : 0;
        song.g[G_DTIME] = 3; song.g[G_DMIX] = 127;
        for (b = 0; b < 400u; b++) {                      /* an impulse into the delay: left and right take turns */
            fx_buses(in, in, w, w, CTL);
            for (j = 0; j < CTL; j++) { sl += fx_side[j] > 0 ? 1 : 0; mx += fx_side[j] < 0 ? 1 : 0; }
            for (j = 0; j < CTL; j++) in[j] = 0;
        }
        ok &= fx_side_on && sl > 0 && mx > 0;
        song.g[G_DTYPE] = 2; fx_buses(in, in, w, w, CTL);
        ok &= !fx_side_on || song.g[G_CTYPE] == 1;
        song.g[G_DTYPE] = 0; song.g[G_CTYPE] = 0; fx_buses(in, in, w, w, CTL);
        ok &= !fx_side_on;
    }
    bad += check("FX SETUP: CHORUS / DELAY TYPE; PING-PONG left and right in turn, MONO and CHORUS mono", ok);

    {   /* every TYPE at the most feedback: a burst dies away (the last second far below the first), never runs away */
        static int32_t in[CTL], w[CTL];
        uint32_t dt, ct, b, j, rs = 1;
        ok = 1;
        for (dt = 0; dt < 4u; dt++)
            for (ct = 0; ct < 3u; ct++) {
                double e0 = 0, e1 = 0;
                int32_t pk = 0;
                song.g[G_DTYPE] = (int16_t)dt; song.g[G_CTYPE] = (int16_t)ct;
                song.g[G_DFDBK] = 120; song.g[G_DTIME] = 2; song.g[G_CDEPTH] = 127;
                for (b = 0; b < 12u * FS / CTL; b++) {
                    for (j = 0; j < CTL; j++) {
                        rs = rs * 1664525u + 1013904223u;
                        in[j] = b < FS / 4u / CTL ? (int32_t)(rs >> 17) - 16384 : 0;
                    }
                    fx_buses(in, in, w, w, CTL);
                    for (j = 0; j < CTL; j++) {
                        int32_t v = w[j] + (fx_side_on ? fx_side[j] : 0);
                        pk = abs(v) > pk ? abs(v) : pk;
                        if (b < FS / CTL) e0 += (double)v * v;
                        if (b >= 11u * FS / CTL) e1 += (double)v * v;
                    }
                }
                if (!(e1 < e0 * 1e-3) || pk > 200000) {
                    printf("  (delay %u chorus %u: tail %.2g of the first second, peak %d)\n", dt, ct, e1 / (e0 + 1), pk);
                    ok = 0;
                }
            }
        song.g[G_DTYPE] = song.g[G_CTYPE] = 0;
        song.g[G_DFDBK] = GP[G_DFDBK].def; song.g[G_DTIME] = GP[G_DTIME].def; song.g[G_CDEPTH] = GP[G_CDEPTH].def;
    }
    bad += check("every delay / chorus TYPE at the most feedback: a burst dies away, never runs away", ok);

    btn_down(B_HOME); frames(600);
    key_down(blk(0)); frame();                          /* LP: the FILTER macro at -70 (~520 Hz) */
    ok = perf_k[0] == -70 && gates() == 0;
    key_down(blk(1)); frame();                          /* HP too: the narrow band */
    ok &= perf_band && perf_k[0] == 0;
    key_up(blk(1)); frame();                            /* HP let go: LP again */
    ok &= perf_k[0] == -70 && !perf_band;
    key_up(blk(0)); frame();
    ok &= perf_k[0] == 0;
    key_down(blk(2)); frame();                         /* SWEEP: the rising high-pass */
    ok &= (perf_held & PF_BIT(PF_HPF)) != 0u;
    key_up(blk(2)); frame();
    {   /* (Dec 16, song mode) the other upper keys are the song's: LOOP, REPEAT, CLICK; no playback effect starts */
        uint32_t ck = menu_get(MI_CLICK);
        tap(blk(6));                                     /* LOOP */
        ok &= ar.qloop == 1u && !perf_held;
        tap(blk(6));
        ok &= ar.qloop == 2u;
        ar.qloop = 0;
        tap(blk(7));                                     /* REPEAT (Dec 16: beside LOOP) */
        ok &= ar.extra == 1u;
        tap(blk(7));                                     /* (again: off; Dec 16) */
        ok &= ar.extra == 0u;
        tap(blk(9));                                     /* CIRCUIT (Dec 26; CLICK before: the click is as it was) */
        ok &= menu_get(MI_CLICK) == ck;
        tap(blk(4));                                     /* AGAIN, no song: nothing */
        ok &= !ar.qrow && !perf_held;
    }
    ok &= !perf_held && !ow.mute && !ow.solo;
    btn_up(B_HOME); frames(32);
    press(B_PLAY); transport_req = 0; frames(32);         /* (closes the view) */
    bad += check("HOME held, the upper keys: LP HP (both: a band), SWEEP while held; then the song's: LOOP REPEAT (Dec 16)", ok);

    {   /* (Dec 16) song mode: sections and rows play in order, REPEAT and LOOP, the END stops; the arrangement is saved
         * with the song and comes back with it */
        uint32_t k2, b0, b1, b2, b3;
        ui_power_on();
        for (k2 = 0; k2 < NTRK; k2++) trk[k2].p[P_SLEN] = 64;   /* (4 bars) */
        song.g[G_BPM] = 120;                              /* (a bar: 2 s) */
        arr_defaults();
        arr.sec[0] = (arr_sec_t){0, 1, 0, 0};              /* A: bar 1 */
        arr.sec[1] = (arr_sec_t){2, 1, 3, 0};              /* B: bar 3, CHORUS */
        arr.row[0] = (arr_row_t){0, 2, 0, 0};              /* A x2 */
        arr.row[1] = (arr_row_t){1, 1, 8u, 0};             /* B x1, track 4 muted */
        arr.nrow = 2;
        arr.end = ARR_STOP;
        press(B_PLAY);
        aframes(1000); b0 = trk[0].seq_idx / 16u;
        aframes(2000); b1 = trk[0].seq_idx / 16u;
        aframes(2000); b2 = trk[0].seq_idx / 16u;
        ok = song.playing && b0 == 0u && b1 == 0u && b2 == 2u && (ow_quiet & 8u);
        aframes(2000);
        ok &= !song.playing && !(ow_quiet & 8u);           /* the END: stopped, the row's mute gone */
        if (!ok) printf("  (bars %u %u %u, playing %d, quiet %u)\n", b0, b1, b2, song.playing, ow_quiet);
        press(B_PLAY);                                     /* again: REPEAT once more on A, then LOOP holds B */
        aframes(1000);
        ar_repeat();
        aframes(4000); b0 = trk[0].seq_idx / 16u;          /* (2nd bar: A's 2nd pass; 3rd: REPEAT's extra A) */
        aframes(2000); b1 = trk[0].seq_idx / 16u;
        ar_loop_toggle();
        aframes(4000); b2 = trk[0].seq_idx / 16u;
        ok &= b0 == 0u && b1 == 2u && b2 == 2u && song.playing;
        ar_loop_toggle();
        aframes(2000);
        ok &= !song.playing;
        if (!ok) printf("  (repeat %u, B %u, looped %u, playing %d)\n", b0, b1, b2, song.playing);
        b3 = song_save_as(OWS_N - 1u, "ARR");
        arr_defaults();
        song_load(OWS_N - 1u);
        ok &= !b3 && arr.nrow == 2u && arr.row[1].mute == 8u && arr.sec[1].start == 2u && arr.sec[1].name == 3u;
        bad += check("song mode: rows in order, REPEAT, LOOP, the END stops; saved and loaded with the song (Dec 16)", ok);
        {   /* (Dec 29) ARRANGE: every row can go; a section taken away takes its rows along, playing or not; a song saved
             * before with rows of no section loads without them */
            uint32_t del = 1u << ow_key(1, 1), cpy = 1u << ow_key(1, 0), r;
            int o1, o2, o3, o4, o5, o6;
            arr_defaults();
            arr.sec[1] = (arr_sec_t){1, 1, 1, 0};          /* B and C, no A */
            arr.sec[2] = (arr_sec_t){2, 1, 3, 0};
            arr.end = ARR_TOP;
            ow_open(); ow.seq_view = 1; ow.spg = 2; ow.arow = 0; frames(48);
            ow_arr_knob(1, 1);                             /* + ROW without a section A */
            o1 = arr.nrow == 1u && arr.row[0].sec == 1u;
            ow.arow = 0; ow_arr_keys(cpy); ow_arr_keys(cpy);
            arr.row[1].sec = 2; arr.row[1].mute = 5u;      /* B C B */
            o1 &= arr.nrow == 3u && ow.arow == 2u;
            ow.spg = 1; ow.ssel = 2; ow_arr_knob(2, -1); frames(48);
            o2 = !arr.sec[2].len && arr.nrow == 3u && arr_has();   /* C UNUSED, still on it: its row waits */
            ow_arr_knob(2, 1); frames(48);
            o2 &= arr.sec[2].len == 1u && arr.nrow == 3u && arr.row[1].mute == 5u;   /* back: nothing lost */
            press(B_PLAY); aframes(1000);
            ow_arr_knob(2, -1); aframes(2000);             /* C away while B plays: B again, never C's bar */
            o3 = song.playing && trk[0].seq_idx / 16u == 1u && ar.row == 2u;
            ow_arr_knob(0, -1); frames(48);                 /* on to section B: C's row goes, the player stays on its own */
            o3 &= arr.nrow == 2u && arr.row[0].sec == 1u && arr.row[1].sec == 1u && ar.row == 1u;
            ow.spg = 2; ow.arow = 0;
            for (r = 0; r < 4u; r++) ow_arr_keys(del);     /* all of them, pressing on: the sequence plays on, no song */
            o4 = !arr.nrow && !arr_has() && !arr_song() && !ow.arow;
            aframes(500); o4 &= song.playing && !ar.on;
            press(B_PLAY); aframes(100);
            ow.seq_view = 1; ow.spg = 2; ow.arow = 0; ow_arr_knob(1, 1); ow.arow = 1; ow_arr_keys(del);
            o5 = !arr.nrow;                                /* (on END too) */
            arr.sec[0] = (arr_sec_t){0, 1, 0, 0}; arr.sec[1].len = 0;
            arr.row[0] = (arr_row_t){1, 1, 0, 0}; arr.row[1] = (arr_row_t){0, 3, 2u, 0}; arr.row[2] = (arr_row_t){1, 1, 0, 0};
            arr.nrow = 3; b3 = song_save_as(OWS_N - 1u, "OLD"); arr_defaults(); song_load(OWS_N - 1u);
            o6 = !b3 && arr.nrow == 1u && !arr.row[0].sec && arr.row[0].rep == 3u && arr.row[0].mute == 2u;
            ow.seq_view = 0; ow.spg = 0; frames(48);
            if (!(o1 && o2 && o3 && o4 && o5 && o6)) printf("  (rows %d wait %d plays %d all %d end %d old %d; nrow %u row %u on %u)\n", o1, o2, o3, o4, o5, o6, arr.nrow, ar.row, ar.on);
            bad += check("ARRANGE: every row can go; a section taken away takes its rows along (Dec 29)", o1 && o2 && o3 && o4 && o5 && o6);
        }
    {   /* (Dec 31) a section's key: that section plays, from its start, whether or not a row has it; asked for before PLAY:
         * PLAY starts there; asked for twice: called off; LOOP lets go of it */
        uint32_t k2, b[8];
        char nw[24], nx[24];
        ui_power_on();
        for (k2 = 0; k2 < NTRK; k2++) trk[k2].p[P_SLEN] = 96;   /* (6 bars) */
        song.g[G_BPM] = 120;                              /* (a bar: 2 s) */
        arr_defaults();
        arr.sec[0] = (arr_sec_t){0, 2, 1, 0};              /* A: bars 1 2, VERSE */
        arr.sec[1] = (arr_sec_t){2, 2, 3, 0};              /* B: bars 3 4, CHORUS */
        arr.sec[2] = (arr_sec_t){4, 1, 4, 0};              /* C: bar 5, BRIDGE */
        press(B_PLAY); aframes(1000);                      /* no arrangement: SEQ plays round */
        ar_jump_sec(1);
        ok = ow_song_status(nw, nx) && !strcmp(nw, "VERSE") && !strcmp(nx, "NEXT: CHORUS");
        aframes(2000); b[0] = trk[0].seq_idx / 16u;
        aframes(2000); b[1] = trk[0].seq_idx / 16u;
        aframes(2000); b[2] = trk[0].seq_idx / 16u;
        ok &= b[0] == 2u && b[1] == 3u && b[2] == 2u && ar.loop;
        if (!ok) printf("  (no rows: bars %u %u %u, %s %s)\n", b[0], b[1], b[2], nw, nx);
        ar_jump_sec(2); aframes(2000); b[3] = trk[0].seq_idx / 16u;   /* another one: at the next bar */
        ar_jump_sec(0); ar_jump_sec(0); aframes(2000); b[4] = trk[0].seq_idx / 16u;   /* (called off) */
        ar_loop_toggle(); aframes(2000); b[5] = trk[0].seq_idx / 16u;   /* let go: on from there */
        ok &= b[3] == 4u && b[4] == 4u && b[5] == 5u && !ar.on && !ar.alone;
        ar_jump_sec(1); aframes(2000); ar_loop_toggle(); aframes(4000); b[6] = trk[0].seq_idx / 16u;   /* (in the middle too) */
        aframes(2000); ar_loop_toggle(); aframes(2000); ar_loop_toggle(); aframes(2000); b[7] = trk[0].seq_idx / 16u;   /* LOOP by hand, bar 6 */
        ok &= b[6] == 4u && b[7] == 0u;
        if (!ok) printf("  (let go: bars %u %u)\n", b[6], b[7]);
        if (!ok) printf("  (then: bars %u %u %u, on %u alone %u)\n", b[3], b[4], b[5], ar.on, ar.alone);
        press(B_PLAY); aframes(100);
        arr.row[0] = (arr_row_t){0, 1, 0, 0}; arr.row[1] = (arr_row_t){1, 1, 8u, 0};   /* A, B; C in no row */
        arr.nrow = 2; arr.end = ARR_TOP;
        ar_jump_sec(1);                                    /* stopped: PLAY starts there */
        k2 = ow_song_status(nw, nx) && !strcmp(nw, "CHORUS") && !strcmp(nx, "PLAY: FROM HERE");
        press(B_PLAY); aframes(1000); b[0] = trk[0].seq_idx / 16u;
        ok &= k2 && b[0] == 2u && (ow_quiet & 8u);
        for (k2 = 1; k2 < NTRK; k2++) ok &= trk[k2].seq_idx / 16u == 2u;
        ar_jump_sec(2); aframes(2000); b[1] = trk[0].seq_idx / 16u;    /* no row has it: by itself, the row's mute gone */
        ok &= b[1] == 4u && !(ow_quiet & 8u);
        aframes(4000); b[2] = trk[0].seq_idx / 16u;
        ar_jump_sec(0); aframes(2000); b[3] = trk[0].seq_idx / 16u;    /* a row has it: the arrangement goes on from it */
        aframes(4000); b[4] = trk[0].seq_idx / 16u;
        ok &= b[2] == 4u && b[3] == 0u && b[4] == 2u && !ar.loop && !ar.alone;
        if (!ok) printf("  (rows: bars %u %u %u %u %u, loop %u alone %u)\n", b[0], b[1], b[2], b[3], b[4], ar.loop, ar.alone);
        press(B_PLAY); aframes(100);
        ar_jump_sec(2); ow_play_reset(); ok &= !ar.qsec;   /* (another song: what was asked for is forgotten) */
        arr_defaults();
        bad += check("a section's key plays that section from its start, with rows or without, playing or before PLAY (Dec 31)", ok);
    }
    {   /* (Dec 31) LOOP belongs to the song it was pressed in: a beat or a song loaded, NEW SEQ or CLEAR SONG while a section
         * goes round: LOOP is off, and the song made longer plays all its bars */
        uint32_t w, k2, seen, looped, rows;
        ok = 1;
        for (w = 0; w < 6u; w++) {
            ui_power_on();
            song.g[G_BPM] = 120;
            arr_defaults();
            for (k2 = 0; k2 < NTRK; k2++) trk[k2].p[P_SLEN] = 64;
            if (w == 5u) {                                 /* (a song with rows: B, A) */
                arr.sec[0] = (arr_sec_t){0, 1, 1, 0}; arr.sec[1] = (arr_sec_t){2, 1, 3, 0};
                arr.row[0] = (arr_row_t){1, 1, 0, 0}; arr.row[1] = (arr_row_t){0, 1, 0, 0}; arr.nrow = 2; arr.end = ARR_TOP;
            }
            if (w >= 4u) { song_save_as(OWS_N - 2u, "NEXT"); arr_defaults(); }
            arr.sec[0] = (arr_sec_t){0, 2, 1, 0};
            arr.sec[2] = (arr_sec_t){3, 1, 4, 0};
            press(B_PLAY); aframes(1000);
            if (w == 1u) ar_loop_toggle(); else ar_jump_sec(2);   /* (LOOP by hand; the others: a section by itself) */
            aframes(4000);
            looped = ar.loop;
            if (w < 2u) ow_load_rhythm(ow_rhy_of(2u));
            else if (w == 2u) ow_new_seq();
            else if (w == 3u) { ow.song_clr_ms = 0; ow_song_clear_tap(); ow_song_clear_tap(); }
            else song_load(OWS_N - 2u);
            if (!song.playing) press(B_PLAY);
            for (k2 = 0; k2 < NTRK; k2++) trk[k2].p[P_SLEN] = 64;   /* (longer: 4 bars) */
            song.g[G_BPM] = 120;
            aframes(2100);
            for (k2 = seen = 0; k2 < 8u; k2++) { aframes(1000); seen |= 1u << (trk[0].seq_idx / 16u); }
            rows = w == 5u ? 5u : 15u;                     /* (its sections' bars, 1 and 3; else all four) */
            if (!looped || ar.loop || ar.alone || ar.qsec || seen != rows)
                ok = 0, printf("  (load %u: looped %u, loop %u alone %u, bars %x not %x)\n", w, looped, ar.loop, ar.alone, seen, rows);
            press(B_PLAY); aframes(100);
        }
        arr_defaults();
        bad += check("LOOP ends with its song: a beat, NEW SEQ, CLEAR SONG, a song loaded while a section goes round (Dec 31)", ok);
    }
        if (getenv("OW_SHOTS")) {                          /* the song view's pages and a song playing */
            const char *d = getenv("OW_SHOTS");
            arr.sec[2] = (arr_sec_t){1, 1, 1, 0};          /* C: bar 2, VERSE */
            arr.sec[3] = (arr_sec_t){3, 1, 11, 0};         /* D: bar 4, OUTRO */
            arr.row[0] = (arr_row_t){0, 2, 0, 0};
            arr.row[1] = (arr_row_t){2, 4, 0, 0};
            arr.row[2] = (arr_row_t){1, 2, 8u, 0};
            arr.row[3] = (arr_row_t){3, 2, 0, 0};
            arr.nrow = 4;
            btn_down(B_SEQ); frames(600); turn(EN_SELECT, 1); frames(64); screen_save(d, "ow_song_sections");
            turn(EN_SELECT, 1); turn(EN_K1, 2); frames(64); screen_save(d, "ow_song_arrange");
            btn_up(B_SEQ); frame(); press(B_SEQ); frames(32);
            press(B_PLAY); aframes(5000);
            press(B_HOME); aframes(200); screen_save(d, "ow_song_home");
            btn_down(B_HOME); aframes(700); screen_save(d, "ow_song_perform");
            btn_up(B_HOME); frames(32); press(B_PLAY); frames(32);
        }
        arr_defaults();
        ui_power_on();                                    /* (the next tests: a song never saved) */
    }
    {   /* (Dec 16, song extras) SEQ held + PLAY: what PLAY plays, SONG / SEQ; nothing starts, nothing opens: from HOME
         * the screen stays on HOME (SEQ's press had opened ours), on the SEQ page it stays there; a SEQ tap after works */
        uint32_t m0;
        ui_power_on();
        press(B_HOME); frames(32);
        m0 = arr.mode;
        btn_down(B_SEQ); frames(8); press(B_PLAY); frames(8); btn_up(B_SEQ); aframes(300);
        ok = arr.mode != m0 && !song.playing && !ow_seq_on() && !ow.seq_view && op.pg == OP_HOME;
        if (!ok) printf("  (seq+play from HOME: mode %u->%u playing %d seq %d view %u pg %u)\n", m0, arr.mode, song.playing, ow_seq_on(), ow.seq_view, op.pg);
        press(B_SEQ); frames(32);                         /* (a plain tap: the SEQ page) */
        ok &= ow_seq_on() && !ow.seq_view;
        btn_down(B_SEQ); frames(8); press(B_PLAY); frames(8); btn_up(B_SEQ); aframes(300);
        ok &= arr.mode == m0 && !song.playing && ow_seq_on() && !ow.seq_view;
        btn_down(B_SEQ); frames(8); press(B_PLAY); frames(700); btn_up(B_SEQ); frames(32);   /* (held long after: no view) */
        ok &= arr.mode != m0 && !ow.seq_view && ow_seq_on();
        arr.mode = (uint8_t)m0;
        bad += check("SEQ held + PLAY: SONG / SEQ, nothing plays or opens, the page stays; a SEQ tap after works (song extras)", ok);
        ui_power_on();
    }
    {   /* (Dec 16, round 2) a row's FILL: the drums fill into the row's last bar, the crash on the next row's first bar
         * (the player's bar, ar_peek), then the steps come back; END NEXT SONG: the next saved song loads and plays */
        uint32_t k2, dk, n0;
        static step_t keep[TSTEP];
        ui_power_on();
        dk = ow_drum_trk();
        ok = dk < NTRK;
        for (k2 = 0; k2 < NTRK; k2++) trk[k2].p[P_SLEN] = 64;   /* (4 bars) */
        if (dk < NTRK) {
            track_t *t = &trk[dk];
            for (k2 = 0; k2 < 64u; k2 += 4u) grid_hit(t, k2, 0, 1);
            memcpy(keep, t->step, sizeof keep);
        }
        song.g[G_BPM] = 120;
        arr_defaults();
        arr.sec[0] = (arr_sec_t){0, 1, 1, 0};              /* A: bar 1 */
        arr.sec[1] = (arr_sec_t){2, 1, 3, 0};              /* B: bar 3 */
        arr.row[0] = (arr_row_t){0, 2, 0, ARR_FFILL};      /* A x2, FILL */
        arr.row[1] = (arr_row_t){1, 1, 0, 0};
        arr.nrow = 2;
        arr.end = ARR_STOP;
        press(B_PLAY);
        aframes(1000);
        ok &= !fl.st && ar_peek(1) == 0u && ar_peek(2) == 2u;   /* (A's first pass: no fill yet; then A, then B) */
        aframes(2000);                                     /* (A's 2nd pass: its last bar) */
        if (!(fl.st && fl.at == 8u && fl.d == 32u)) printf("  (row fill: st %u at %u d %u)\n", fl.st, fl.at, fl.d);
        ok &= fl.st != 0u && fl.at == 8u && fl.d == 32u;
        aframes(2500);                                     /* (B: the crash, then the steps back) */
        ok &= !fl.st && dk < NTRK && !memcmp(keep, trk[dk].step, sizeof keep);
        aframes(2000);
        ok &= !song.playing;
        bad += check("song mode: a row's FILL in its last bar, the crash on the next row's bar, the steps back (round 2)", ok);

        arr.end = ARR_NEXT;                                /* END NEXT SONG: U31 then U32 */
        ok = !song_save_as(OWS_N - 2u, "ONE");
        arr.end = ARR_STOP;
        ok &= !song_save_as(OWS_N - 1u, "TWO");
        song_load(OWS_N - 2u);
        ok &= arr.end == ARR_NEXT && arr.row[0].flags == ARR_FFILL && proj_cur_slot() == OWS_N - 2u;
        if (!ok) printf("  (next: saved/loaded: end %u flags %u slot %u)\n", arr.end, arr.row[0].flags, proj_cur_slot());
        press(B_PLAY);
        for (n0 = 0; n0 < 60u && proj_cur_slot() != OWS_N - 1u; n0++)
            aframes(250);
        aframes(500);
        if (proj_cur_slot() != OWS_N - 1u || !song.playing) printf("  (next song: slot %u playing %d)\n", proj_cur_slot(), song.playing);
        ok &= proj_cur_slot() == OWS_N - 1u && song.playing && arr.end == ARR_STOP;
        if (getenv("OW_SHOTS")) {
            const char *d = getenv("OW_SHOTS");
            aframes(1500);
            press(B_HOME); aframes(200); screen_save(d, "ow_song2_home");
            btn_down(B_HOME); aframes(700); screen_save(d, "ow_song2_perform");
            btn_up(B_HOME); frames(32);
            btn_down(B_SEQ); frames(600); turn(EN_SELECT, 1); frames(8); turn(EN_SELECT, 1); frames(64); screen_save(d, "ow_song2_arrange");
            btn_up(B_SEQ); frame(); press(B_SEQ); frames(32);
        }
        press(B_PLAY); aframes(200);                      /* (the transport acts in the audio pass) */
        if (song.playing) printf("  (next: still playing after PLAY)\n");
        ok &= !song.playing;
        bad += check("song mode: END NEXT SONG loads the next saved song and plays it (round 2)", ok);
        arr_defaults();
        fl.kind = 0;                                      /* (the fills' turn back at SNARE ROLL for the SEL tests) */
        ui_power_on();
    }

    song.sel = 0;
    trk[0].p[P_VOICE] = V_POLY;                           /* (ACID is mono: one voice) */
    press(B_HOME);
    press(B_SCL);
    ok = (ow_hold & 1u) && op.pg == OP_HOME;
    key_down(white(0)); frame(); key_up(white(0)); frame();
    key_down(white(2)); frame(); key_up(white(2)); frame();
    ok &= gates() == 2u && hold_keys[0] == ((1u << white(0)) | (1u << white(2)));
    key_down(white(0)); frame(); key_up(white(0)); frame();   /* again: that note ends */
    ok &= gates() == 1u;
    press(B_SCL);                                         /* HOLD off: the rest end */
    keyboard_block();
    ok &= !(ow_hold & 1u) && gates() == 0u && !hold_keys[0];
    bad += check("SEL on a synth track: HOLD (keys latch, pressed again: let go; SEL again: all end)", ok);

    /* ---- install 6: the drum fill, SAVE, saved songs in the song view ---- */
    ui_power_on();
    song.sel = 3;                                         /* the DRUM track, a beat: kick on 1 5 9 13, snare 5 13 */
    track_defaults_steps(&trk[3]);
    for (i = 0; i < 16u; i += 4u) grid_hit(&trk[3], i, 0, 1);
    grid_hit(&trk[3], 4, 1, 1); grid_hit(&trk[3], 12, 1, 1);
    {
        step_t keep[16];
        memcpy(keep, trk[3].step, sizeof keep);
        press(B_SCL);
        ok = msg_is("PLAY, THEN SEL: A FILL") && !fl.req;
        song.playing = 1; trk[3].seq_idx = 2;
        press(B_SCL); frame();                            /* SNARE ROLL, for this bar */
        ok &= fl.st == 1u && fl.at == 8u && fl.d == 0u;
        for (i = 8; i < 16u; i++)
            ok &= (step_lanes(&trk[3].step[i]) & 2u) != 0u;
        ok &= (step_lanes(&trk[3].step[12]) & 1u) && (step_lanes(&trk[3].step[0]) & 0x81u) == 0x81u;
        trk[3].seq_idx = 9; frame();
        ok &= fl.st == 2u;
        trk[3].seq_idx = 0; frame();
        ok &= fl.st == 3u;
        trk[3].seq_idx = 1; frame();
        ok &= fl.st == 0u && !memcmp(keep, trk[3].step, sizeof keep);
        trk[3].seq_idx = 10;                              /* too late for this bar: the next (a 1-bar loop: this one again) */
        press(B_SCL); frame();
        ok &= fl.st == 1u && fl.at == 8u;
        song.playing = 0; frame();
        ok &= fl.st == 0u && !memcmp(keep, trk[3].step, sizeof keep);
    }
    bad += check("SEL on drums while playing: a fill on beats 3-4 and a crash, then the steps put back (stopped: at once)", ok);
    {   /* SEL held (Dec 2): a 2-bar fill from the next bar: the build-up bar, then the fill, the crash; put back after */
        step_t keep[64];
        uint32_t b;
        trk[3].p[P_SLEN] = 64;
        for (b = 16; b < 64u; b++) trk[3].step[b] = trk[3].step[b % 16u];
        memcpy(keep, trk[3].step, sizeof keep);
        song.playing = 1; trk[3].seq_idx = 2;
        btn_down(B_SCL); frames(500); btn_up(B_SCL); frame(); frame();
        ok = fl.st == 1u && fl.two && fl.n == 32u && fl.at == 16u && fl.d == 48u && msg_is("2-BAR FILL: STUTTER");
        ok &= (step_lanes(&trk[3].step[24]) & 2u) && (step_lanes(&trk[3].step[48]) & 0x80u);
        trk[3].seq_idx = 17; frame(); ok &= fl.st == 2u;
        trk[3].seq_idx = 48; frame(); ok &= fl.st == 3u;
        trk[3].seq_idx = 49; frame(); ok &= fl.st == 0u && !memcmp(keep, trk[3].step, sizeof keep);
        song.playing = 0; trk[3].p[P_SLEN] = 16; frame();
        if (!ok) printf("  (st %u two %u n %u at %u d %u msg %s)\n", fl.st, fl.two, fl.n, fl.at, fl.d, ui.msg);
    }
    bad += check("SEL held on drums: a 2-bar fill from the next bar (build-up, fill, crash), then the steps put back", ok);
    {   /* Dec 3: a tap over within one long frame (pressed, never seen down) still counts: HOME, SEL */
        press(B_SEQ); frame();
        host_pressed |= 1u << panel.btn[B_HOME]; frame(); frame();
        ok = op.pg == OP_HOME && !ow.on;
        song.sel = 0; ow_hold = 0;
        set_engine_of(&trk[0], 13u); apply_preset_to(&trk[0], 0); trk[0].engine = trk[0].eng_req;
        host_pressed |= 1u << panel.btn[B_SCL]; frame(); frame();
        ok &= (ow_hold & 1u) != 0u;
        host_pressed |= 1u << panel.btn[B_SCL]; frame(); frame();
        ok &= !(ow_hold & 1u);
    }
    bad += check("a tap over within one frame (seen only as pressed) still counts: HOME opens HOME, SEL toggles HOLD", ok);
    {   /* Dec 3: STEP turned fast onto a step with notes: heard once, when the knob rests */
        track_t *tp;
        song.sel = 0; press(B_SEQ); frame();
        tp = &trk[0];
        track_defaults_steps(tp);
        tp->step[0].time = ST_NOTE; tp->step[0].n = 1; tp->step[0].note[0] = 60; tp->step[0].vel = 100;
        ow.sel = 3; song.playing = 0; aud_req = 0;
        turn(EN_K2, -1); turn(EN_K2, -1); turn(EN_K2, -1);
        ok = aud_req == 0u && ow.sel == 0;
        frames(160);
        ok &= aud_req == (uint16_t)(0u << 8 | 1u);
        if (!ok) printf("  (aud_req %x sel %d)\n", aud_req, ow.sel);
        aud_req = 0;
    }
    bad += check("STEP turned fast onto a note: heard once the knob rests (120 ms), not at each detent", ok);
    {   /* Dec 3: a knob turning: the knob bar at once, the picture once the knob rests */
        uint32_t b0, sb0;
        frames(200);
        b0 = ow.sig_bar; sb0 = ow.sig_body;
        turn(EN_K3, 1);
        ok = ow.sig_bar != b0 && ow.sig_body == sb0;     /* (the bar redrawn, the roll not yet) */
        frames(160);
        ok &= ow.sig_body != sb0;
        aud_req = 0;
    }
    bad += check("a knob turning: the knob bar redrawn at once, the picture above it once the knob rests", ok);

    ui_power_on();
    press(B_SAVE);                                        /* never saved: the menu */
    ok = ow_save_on() && sv.what == SV_SONG;
    turn(EN_K4, 2);                                       /* the first letter: B */
    ok &= sv.name[0] == 'B';
    press(B_SAVE);                                        /* SAVE again: saved in A */
    {
        char b[24];
        ok &= !ow_save_on() && ow_song_name(0, b) && b[0] == 'B' && proj_cur_slot() == 0u;
    }
    trk[0].p[P_LEVEL] = 50;
    press(B_SAVE);                                        /* now tapped: saved where it is, no menu */
    ok &= !ow_save_on() && msg_is(FM1SK_SONG ? "SAVED U01 B" : "SAVED A B");
    btn_down(B_SAVE); frames(600); btn_up(B_SAVE); frames(32);
    ok &= ow_save_on();
    turn(EN_K1, 1);                                       /* SOUND, slot 1 */
    press(B_SAVE);
    ok &= up_used(0) && !ow_save_on();
    bad += check("SAVE: never saved: the menu (WHAT, SLOT, name); tapped after: where it is; held: SONG / SOUND", ok);
    {   /* (Dec 22) 128 user sounds: PRESETS steps through them in the slots' order; SAVE starts at the sound's own slot,
         * else at the first empty one, and reaches the last */
        uint32_t u, n0 = ow_list_n() - up_count(), p, c, okl = 1, oks = 1;
        char b[24];
        song.sel = 0;
        for (u = 0; u < UP_SLOTS; u++) {
            str_cpy(b, "SND ", sizeof b);
            fmt_int(b + 4, (int32_t)u + 1);
            okl &= up_store(u, b) == 3;                    /* (3: this build keeps them in RAM) */
        }
        okl &= ow_list_n() == n0 + 128u;
        for (u = 0; u < UP_SLOTS; u++)
            okl &= ow_list_at(n0 + u, &p, &c) == NENGINES && p == u && str_eq(ow_cat_name(c), "USER");
        up_load(98);
        okl &= ow_list_pos() == n0 + 98u;
        turn(EN_PRESET, 1);
        okl &= user_of(TSEL) == 99u && msg_is("USER  SND 100");
        turn(EN_PRESET, -1); turn(EN_PRESET, -1);
        okl &= user_of(TSEL) == 97u;
        bad += check("128 user sounds: PRESETS steps through every one, in order, under USER", okl);
        frames(300);
        btn_down(B_SAVE); frames(600); btn_up(B_SAVE); frames(32);
        if (sv.what == SV_SONG) turn(EN_K1, 1);
        oks &= sv.what == SV_SOUND && sv.slot == 97u;      /* (the one playing) */
        if (!oks) printf("  (opens: on %d what %u slot %u user %u)\n", ow_save_on(), sv.what, sv.slot, (unsigned)user_of(TSEL));
        for (u = 0; u < 60u; u++) { turn(EN_K2, 1); frame(); }
        oks &= sv.slot == 127u;
        if (getenv("OW_SHOTS")) { frames(200); screen_save(getenv("OW_SHOTS"), "ow_save_sound128"); }
        press(B_SAVE);
        oks &= msg_is("SAVED (RAM)") && up_used(127);       /* (up128_test.c: SAVED SOUND 128) */
        if (!oks) printf("  (slot %u, says %s)\n", sv.slot, ui.msg);
        up_put(41, 0); up_put(77, 0);
        apply_preset(0);
        frames(300);
        btn_down(B_SAVE); frames(600); btn_up(B_SAVE); frames(32);
        oks &= sv.what == SV_SOUND && sv.slot == 41u;      /* (not a user sound: the first empty slot) */
        if (!oks) printf("  (opens: what %u slot %u)\n", sv.what, sv.slot);
        press(B_HOME);
        for (u = 0; u < UP_SLOTS; u++)
            up_put(u, 0);
        oks &= up_count() == 0u && ow_list_n() == n0;
        bad += check("SAVE > SOUND: starts at the sound's own slot, else the first empty; to 128", oks);
        /* (Dec 22) after SAVE > SOUND the track stays on the saved sound, with its own bank's colour (a pad's was a
         * bass's amber), also loaded again, from a record saved before, and in the song */
        {
            static uint8_t rec[OWS_MAX];
            static const uint8_t LY_CAT[LY_N] = {CAT_BASS, CAT_DRUM, CAT_PAD, CAT_LEAD, CAT_FX, CAT_KEYS};
            uint32_t oks2 = 1, okc = 1, oko = 1, oksong = 1, i, q, c0, len, n = 0, len0;
            char nm[24];
            int16_t p0[P_COUNT];
            for (i = 0; i < OW_NLIST; i += 7u) {           /* a spread of the library's: every bank */
                select_engine(OW_LIST[i][1]); apply_preset(OW_LIST[i][2]); TSEL->engine = TSEL->eng_req;
                frames(32);
                c0 = ow_trk_cat(TSEL);
                okc &= c0 == 1u + OW_LIST[i][0];
                TSEL->p[P_LEVEL] = 77;
                memcpy(p0, TSEL->p, sizeof p0);
                btn_down(B_SAVE); frames(600); btn_up(B_SAVE); frames(32);
                if (sv.what == SV_SONG) turn(EN_K1, 1);
                for (q = 0; q < 20u; q++) turn(EN_K3, 1);
                turn(EN_K4, 3);
                q = sv.slot;
                press(B_SAVE);
                sound_name(TSEL, nm);
                {
                    char un[16];
                    up_name(q, un);
                    oks2 &= !ow_save_on() && user_of(TSEL) == q && str_eq(nm, un) && str_len(nm) == 12u &&
                            !memcmp(p0, TSEL->p, sizeof p0) && ow_list_pos() == ow_list_n() - up_count() + up_rank(q);
                }
                if (!oks2) { printf("  (after the save: %s, slot %u, user %u, menu %d, values %d, pos %u)\n", nm, q, (unsigned)user_of(TSEL), ow_save_on(), memcmp(p0, TSEL->p, sizeof p0), (unsigned)ow_list_pos()); }
                okc &= ow_trk_cat(TSEL) == c0 && up_cat(q) == LY_CAT[ow_layer(c0)];
                {   /* a record of before: no bank in it, the category OTHER */
                    up_rec_t r = *up_rec(q);
                    r.packed[UP_BANK_AT] = 0; r.packed[UP_CAT_AT] = CAT_OTHER;
                    up_put(q, &r);
                    if (ow_trk_cat(TSEL) != c0) printf("  (before: %s: bank %u, was %u)\n", nm, ow_trk_cat(TSEL), c0);
                    oko &= ow_layer(ow_trk_cat(TSEL)) == ow_layer(c0);
                    n++;
                }
                select_engine(ENGI_DRUM); apply_preset(4); TSEL->engine = TSEL->eng_req;
                up_load(q);
                okc &= ow_layer(ow_trk_cat(TSEL)) == ow_layer(c0);
                if (i % 5u == 0u) {                        /* the song: its name and colour back; the slot another's: not */
                    up_rec_t r = *up_rec(q);
                    len = ows_capture(rec, sizeof rec);
                    TSEL->user = 0;
                    len0 = ows_capture(rec, sizeof rec);
                    oksong &= len == len0 + 1u + 3u * NTRK;
                    TSEL->user = (uint8_t)(q + 1u);
                    len = ows_capture(rec, sizeof rec);
                    TSEL->user = 0;
                    oksong &= !ows_restore(rec, len) && user_of(TSEL) == q && !ows_restore(rec, len0) && user_of(TSEL) == UP_SLOTS;
                    r.name[0] = 'Z'; up_put(q, &r);
                    oksong &= !ows_restore(rec, len) && user_of(TSEL) == UP_SLOTS;
                }
                up_put(q, 0);
            }
            bad += check("SAVE > SOUND: the track stays on the saved sound: its name, its place in PRESETS, nothing heard changes", oks2);
            bad += check("user sounds: their own bank's colour, saved and loaded again", okc);
            bad += check("user sounds saved before: the colour of the sound they are named after", oko && n > 20u);
            bad += check("a song keeps which user sound a track plays; not once the slot holds another", oksong);
            apply_preset(0); up_ix[0].flags = 0;
        }
        /* (Dec 22) SAVE pressed just after ui_input took the edges: down now, its edge the next pass. The open menu
         * took it for a new tap: nothing saved, the menu back at SONG (a song never saved), or the song saved instead */
        {
            uint32_t okr = 1, b = 1u << panel.btn[B_SAVE], pass;
            for (pass = 0; pass < 2u; pass++) {
                btn_down(B_SAVE); frames(600); btn_up(B_SAVE); frames(32);
                if (sv.what == SV_SONG) turn(EN_K1, 1);
                okr &= ow_save_on() && sv.what == SV_SOUND && sv.slot == 0u;
                fm1_in.buttons |= b; fm1_in.pressed |= b; frame();   /* (the interrupt between the two reads) */
                fm1_in.pressed &= ~b; host_pressed |= b; frame();
                fm1_in.buttons &= ~b; frame(); frame();
                if (!up_used(0) || ow_save_on()) printf("  (late edge: saved %d, menu %d what %u, says %s)\n", up_used(0), ow_save_on(), sv.what, ui.msg);
                okr &= up_used(0) && !ow_save_on() && msg_is("SAVED (RAM)");
                if (ow_save_on()) press(B_HOME);
                up_put(0, 0);
            }
            bad += check("SAVE pressed between the UI's two reads of the buttons: saved, the menu closed", okr);
        }
        /* (Dec 22) SAVE while the song plays: nothing is written then. It said so where HOME does not show it, and
         * the menu was gone with the slot and the name: it stays, says why, PLAY stops the song and SAVE saves */
        {
            char nm[OW_NAME + 1u];
            uint32_t okp;
            song.playing = 1;
            btn_down(B_SAVE); frames(600); btn_up(B_SAVE); frames(32);
            if (sv.what == SV_SONG) turn(EN_K1, 1);
            for (u = 0; u < 20u; u++) turn(EN_K3, 1);
            turn(EN_K4, 3);
            str_cpy(nm, sv.name, sizeof nm);
            if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_save_playing");
            press(B_SAVE);
            okp = ow_save_on() && msg_is("STOP TO SAVE") && ow_sv_said() && !up_used(0) &&
                  sv.what == SV_SOUND && sv.slot == 0u && str_eq(sv.name, nm);
            if (getenv("OW_SHOTS")) { frames(160); screen_save(getenv("OW_SHOTS"), "ow_save_refused"); }
            transport_req = 0;
            press(B_PLAY);                                 /* stops it; the menu stays */
            okp &= ow_save_on() && transport_req != 0;
            transport_req = 0; song.playing = 0; frames(32);
            okp &= sv.what == SV_SOUND && str_eq(sv.name, nm);
            press(B_SAVE);
            okp &= !ow_save_on() && up_used(0) && msg_is("SAVED (RAM)") && ow_sv_said();
            if (getenv("OW_SHOTS")) { frames(160); screen_save(getenv("OW_SHOTS"), "ow_save_done"); }
            up_put(0, 0);
            btn_down(B_SAVE); frames(600); btn_up(B_SAVE); frames(32);
            press(B_HOME);
            okp &= !ow_save_on();                          /* (another button still cancels) */
            bad += check("SAVE while playing: the menu stays with its name and says why; PLAY, SAVE: saved", okp);
        }
    }

    press(B_SEQ);
    trk[0].p[P_LEVEL] = 60;                               /* (unsaved now) */
    btn_down(B_SEQ); frames(600);
    turn(EN_K1, 1); turn(EN_K1, -1);                      /* (Dec 26: from the song playing, U01, and back on it: nothing) */
    ok = ow.pick == 0u;
    btn_up(B_SEQ); frame();
    ow.pick = (uint8_t)(OW_NRHY + 1u);                    /* U01, the saved song (after NEW SEQ and the rhythms) */
    press(B_SEQ);
    ok &= ui.confirm == CF_LOAD_PROJ;
    press(B_HOME); frame();                               /* (Dec 26) HOME: loads, the change goes */
    ok &= !ui.confirm && trk[0].p[P_LEVEL] == 50;
    bad += check("the song view lists the saved songs after the rhythms; unsaved changes: asked first, then loaded", ok);
#if FM1SK_SONG
    {   /* FM-1 SK: a 32-bar song saved and loaded: every bar comes back; 16 slots; a long song where it fits */
        uint32_t k, i;
        char b[24];
        ui_power_on();
        for (k = 0; k < NTRK; k++) {
            trk[k].p[P_SLEN] = TSTEP;
            for (i = 0; i < TSTEP; i++) {
                step_clear(&trk[k].step[i]);
                if (i % 7u == k) {
                    trk[k].step[i].note[0] = (uint8_t)(40u + i % 50u);
                    trk[k].step[i].n = 1;
                    trk[k].step[i].vel = (uint8_t)(60u + i % 60u);
                }
                if (k == 3u && i % 4u == 0u)
                    trk[k].step[i].hit = (uint8_t)(1u << (i % 8u));
            }
        }
        ok = !song_save_as(15u, "LONG") && song_used(15u) && song_name(15u, b) && str_eq(b, "LONG");
        {
            static step_t keep[NTRK][TSTEP];
            for (k = 0; k < NTRK; k++)
                memcpy(keep[k], trk[k].step, sizeof keep[k]);
            for (k = 0; k < NTRK; k++)
                for (i = 0; i < TSTEP; i++)
                    step_clear(&trk[k].step[i]);
            trk[0].p[P_SLEN] = 16;
            song_load(15u);
            for (k = 0; k < NTRK; k++)
                ok &= trk[k].p[P_SLEN] == TSTEP && !memcmp(keep[k], trk[k].step, sizeof keep[k]);
        }
        ok &= proj_cur_slot() == 15u && !song_used(7u);
        for (k = 0; k < 8u; k++) {                          /* more songs: each in some pack, or SONGS FULL */
            trk[0].p[P_SLEN] = 16;
            (void)song_save_as(k, "S");
        }
        ok &= song_used(15u) && song_used(0u);
        bad += check("SONGS (FM-1 SK): 32 bars saved and loaded, every step; 16 slots; U16 kept as others are saved", ok);
        {   /* UNDO over a 32-bar track: a clear of every bar, then UNDO: every bar back; UNDO again (redo): cleared */
            static step_t was[TSTEP];
            track_t *t = &trk[1];
            t->p[P_SLEN] = TSTEP;
            for (i = 0; i < TSTEP; i++) {
                step_clear(&t->step[i]);
                memset(t->step[i].note, 0, 4);
                if (i % 5u == 0u) { t->step[i].note[0] = (uint8_t)(48u + i % 30u); t->step[i].n = 1; t->step[i].vel = 90; t->step[i].time = ST_NOTE; }
            }
            memcpy(was, t->step, sizeof was);
            edit_undo_take(t, 0, UNDO_PAT);
            for (i = 0; i < TSTEP; i++) { step_clear(&t->step[i]); memset(t->step[i].note, 0, 4); }
            undo_swap();
            ok = !memcmp(was, t->step, sizeof was);
            undo_swap();
            ok &= !t->step[5].n && !t->step[400].n && !t->step[0].n;
            bad += check("UNDO (FM-1 SK): a 32-bar track cleared, UNDO brings back every bar; again: cleared", ok);
        }
    }
#endif

    if (getenv("OW_PAGES")) {                             /* the track pages with a sound playing (a sheet) */
        const char *d = getenv("OW_PAGES");
        static const uint32_t PG[8] = {B_HOME, B_ENV, B_FX, B_LFO, B_ARP, B_EDIT, 0, B_ARP};
        static const char *const NM[8] = {"home", "env", "fx", "lfo", "arp", "edit", "amp", "chord"};
        uint32_t n2, k2, c2, q, i;
        ui_power_on();
        song.master_q12 = 4096;
        for (n2 = 0; n2 < ow_list_n(); n2++) {
            uint32_t e2 = ow_list_at(n2, &k2, &c2);
            if (getenv("OW_PAGE_N") ? n2 == (uint32_t)atoi(getenv("OW_PAGE_N")) : c2 == 5u) {   /* (OW_PAGE_N: that entry) */
                set_engine_of(&trk[0], e2); apply_preset_to(&trk[0], k2); trk[0].engine = trk[0].eng_req; break;
            }
        }
        trk[0].p[P_REV] = 70; trk[0].p[P_DLY] = 50; trk[0].p[P_CHOR] = 60; trk[0].p[P_DIST] = 30;
        trk[0].p[P_LD_FLT] = 40;
        song.sel = 0;
        for (i = 0; i < 8u; i++) {
            char nm[32];
            if (i == 7u) { trk[0].p[P_CHRD] = 1; trk[0].p[P_SCALE] = 2; press(B_ARP); press(B_ARP); }
            else if (i == 6u) { press(B_EDIT); btn_down(B_EDIT); frames(700); btn_up(B_EDIT); frames(32); }
            else press(PG[i]);
            if (i == 4u) trk[0].p[P_AMODE] = 3, trk[0].p[P_AOCT] = 2;
            if (i == 3u) trk[0].p[P_LRATE] = 70;
            if (i == 4u || i == 5u) {
                frames(200);
                snprintf(nm, sizeof nm, "page_%u_%s_rest", i, NM[i]);
                screen_save(d, nm);
            }
            for (q = 0; q < 6u; q++) {
                trk_note_on(&trk[0], 60u + (q * 5u) % 12u, 100); aframes(180); trk_note_off(&trk[0], 60u + (q * 5u) % 12u); aframes(60);
            }
            trk_note_on(&trk[0], 67, 100); aframes(220);
            snprintf(nm, sizeof nm, "page_%u_%s", i, NM[i]);
            screen_save(d, nm);
            trk_note_off(&trk[0], 67); trk[0].p[P_AMODE] = 0; aframes(600);
        }
        press(B_HOME);
        btn_down(B_REC); frames(800); screen_save(d, "page_8_rec_held"); btn_up(B_REC); frames(32); press(B_REC); frames(32);
        btn_down(B_SCL); frames(800); screen_save(d, "page_9_scl_held"); btn_up(B_SCL); frames(32); press(B_SCL); frames(32);
        return 0;
    }
    if (getenv("OW_MIX")) {                               /* HOME with four tracks playing loops: six mixes, four moments each */
        const char *d = getenv("OW_MIX");
        static const uint8_t MIX[6][4] = {{0, 4, 8, 5}, {0, 2, 13, 14}, {0, 3, 9, 10}, {14, 11, 10, 12}, {0, 1, 8, 6}, {0, 1, 13, 7}};
        static const uint8_t LEADM[16] = {72, 0, 75, 0, 79, 0, 77, 75, 74, 0, 72, 0, 70, 0, 72, 0};
        static const uint8_t BASSM[16] = {36, 36, 0, 36, 39, 0, 36, 0, 34, 34, 0, 34, 31, 0, 34, 0};
        static const uint8_t ARPM[4] = {60, 63, 67, 72};
        uint32_t mx, k, n2, k2, c2, st, held[NTRK][4] = {{0}};
        ui_power_on();
        if (getenv("OW_WORLD")) song.g[G_WORLD] = (int16_t)atoi(getenv("OW_WORLD"));   /* (a world: 1 FROST ..) */
        song.master_q12 = 4096;
        for (mx = 0; mx < 6u; mx++) {
            for (k = 0; k < NTRK; k++) {
                uint32_t skip = mx & 1u;                  /* (the category's first or second sound) */
                for (n2 = 0; n2 < ow_list_n(); n2++) {
                    uint32_t e2 = ow_list_at(n2, &k2, &c2);
                    if (c2 == MIX[mx][k] && !skip--) { set_engine_of(&trk[k], e2); apply_preset_to(&trk[k], k2); trk[k].engine = trk[k].eng_req; break; }
                }
            }
            song.sel = 0;
            press(B_HOME);
            aframes(400);
            for (st = 0; st < 32u; st++) {
                for (k = 0; k < NTRK; k++) {
                    uint32_t c = MIX[mx][k], i, s16 = st % 16u, nn[3] = {0, 0, 0};
                    if (c == 0u) {                        /* drums: kick, snare, hats */
                        if (s16 % 4u == 0u) trk_note_on(&trk[k], 36, 110);
                        if (s16 == 4u || s16 == 12u) trk_note_on(&trk[k], 38, 100);
                        if (s16 % 2u == 0u) trk_note_on(&trk[k], 42, 70);
                        if (s16 == 14u) trk_note_on(&trk[k], 46, 80);
                        continue;
                    }
                    if (c <= 4u) { if (BASSM[s16]) nn[0] = BASSM[s16]; }
                    else if (c <= 7u) { if (LEADM[s16]) nn[0] = LEADM[s16]; }
                    else if (c == 9u) { if (s16 % 4u == 2u) { nn[0] = 60; nn[1] = 63; nn[2] = 67; } }
                    else if (c == 10u) nn[0] = ARPM[s16 % 4u] + (st / 16u) * 2u;
                    else if (c == 13u && st % 8u == 0u) { nn[0] = 48; nn[1] = 54; }
                    else if (s16 == 0u) { nn[0] = 48 + (st / 16u) * 3u; nn[1] = nn[0] + 7u; nn[2] = nn[0] + 15u; }   /* pads, choirs .. drones: a chord a bar */
                    if (!nn[0]) continue;
                    for (i = 0; i < 4u; i++)               /* the last notes let go */
                        if (held[k][i]) { trk_note_off(&trk[k], held[k][i]); held[k][i] = 0; }
                    for (i = 0; i < 3u; i++)
                        if (nn[i]) { trk_note_on(&trk[k], nn[i], 100); held[k][i] = nn[i]; }
                }
                aframes(125);
                for (k = 0; k < NTRK; k++) {               /* short notes: bass, leads, stabs, plucks let go after a 16th */
                    uint32_t c = MIX[mx][k], i;
                    if ((c >= 1u && c <= 7u) || c == 9u || c == 10u)
                        for (i = 0; i < 4u; i++) if (held[k][i] && (c == 9u || c == 10u || (c <= 4u && st % 2u))) { trk_note_off(&trk[k], held[k][i]); held[k][i] = 0; }
                }
                if (st == 5u || st == 13u || st == 21u || st == 29u) {
                    char nm[32];
                    snprintf(nm, sizeof nm, "mix_%u_%02u", mx + 1u, st);
                    screen_save(d, nm);
                }
            }
            for (k = 0; k < NTRK; k++) { uint32_t q; for (q = 0; q < 128u; q++) trk_note_off(&trk[k], q); memset(held[k], 0, sizeof held[k]); }
            aframes(2000);
        }
        return 0;
    }
    if (getenv("OW_LAYERS")) {                            /* HOME's world, each sound type alone, playing (a sheet) */
        const char *d = getenv("OW_LAYERS");
        static const char *const NM[15] = {"kits", "drive", "dirty", "melodic", "sub", "lead", "anthem", "hard_lead",
                                           "pad", "stabs", "plucks", "choir", "dream", "harsh", "drone"};
        static const uint8_t MEL[8] = {60, 63, 67, 70, 72, 67, 65, 63};
        uint32_t c, n2, k2, c2, q;
        ui_power_on();
        if (getenv("OW_WORLD")) song.g[G_WORLD] = (int16_t)atoi(getenv("OW_WORLD"));   /* (a world: 1 FROST ..) */
        song.master_q12 = 4096;
        for (c = 0; c < 15u; c++) {
            char nm[32];
            for (n2 = 0; n2 < ow_list_n(); n2++) {
                uint32_t e2 = ow_list_at(n2, &k2, &c2);
                if (c2 == c) { set_engine_of(&trk[0], e2); apply_preset_to(&trk[0], k2); trk[0].engine = trk[0].eng_req; break; }
            }
            song.sel = 0;
            hw_mask = 1;
            press(B_HOME);
            aframes(400);
            for (q = 0; q < 8u; q++) {
                uint32_t m = c == 0u ? (q % 4u == 0u || q == 7u ? 36u : q % 4u == 2u ? 38u : 42u)
                           : c <= 4u ? MEL[q] - 24u : MEL[q];
                if (c == 8u || c == 9u || c == 11u || c == 12u || c == 13u || c == 14u) {   /* pads, chords, choirs, drones: chords held */
                    if (q % 4u == 0u || (q == 7u && c == 9u)) {
                        trk_note_on(&trk[0], m, 100); trk_note_on(&trk[0], m + 4u, 100); trk_note_on(&trk[0], m + 7u, 100);
                    }
                    aframes(q == 7u ? 160 : 250);
                    if (q % 4u == 3u && q < 7u) { trk_note_off(&trk[0], MEL[q - 3u]); trk_note_off(&trk[0], MEL[q - 3u] + 4u); trk_note_off(&trk[0], MEL[q - 3u] + 7u); }
                    continue;
                }
                trk_note_on(&trk[0], m, 100);
                aframes(q == 7u ? 96 : 200);
                if (q < 7u) trk_note_off(&trk[0], m);
                aframes(q == 7u ? 0 : 50);
            }
            snprintf(nm, sizeof nm, "layer_%02u_%s", c, NM[c]);
            screen_save(d, nm);
            for (q = 0; q < 128u; q++) trk_note_off(&trk[0], q);
            aframes(1500);
        }
        hw_mask = 15;
        return 0;
    }
    if (getenv("OW_SHOTS")) {                             /* the screens, to look at (OW_SHOTS=dir) */
        const char *d = getenv("OW_SHOTS");
        static const uint8_t mel[][3] = {{0, 57, 2}, {2, 60, 2}, {4, 64, 4}, {8, 62, 2}, {10, 60, 1}, {12, 55, 4}};
        ui_power_on();
        press(B_SEQ);
        screen_save(d, "ow_roll_empty");
        t = &trk[0];
        for (i = 0; i < sizeof mel / sizeof mel[0]; i++) {
            ow.def_pitch = mel[i][1];
            ow.def_len = mel[i][2];
            ow.def_vel = (uint8_t)(70 + 10 * i);
            ow_add_note(t, mel[i][0]);
        }
        t->step[4].n = 3; t->step[4].note[1] = 67; t->step[4].note[2] = 71;
        step_set_ratchet(&t->step[8], 3);
        t->step[2].flags |= SF_ACCENT;
        t->step[10].flags |= SF_SLIDE;
        step_set_chance(&t->step[12], 50);
        ow.sel = 4;
        screen_save(d, "ow_roll");
        song.sel = 3;
        frame();
        for (i = 0; i < 16u; i++) {
            if (!(i % 4u)) grid_hit(&trk[3], i, 0, 1);
            if (i % 8u == 4u) grid_hit(&trk[3], i, 1, 1);
            if (i % 2u == 0u) grid_hit(&trk[3], i, 3, 1);
        }
        grid_acc(&trk[3], 12, 1, 1);
        ow.lane = 1;
        ow.sel = 12; ow.sel_lane = 1;
        screen_save(d, "ow_grid");
        btn_down(B_SEQ); frames(600);
        turn(EN_K1, 6);
        screen_save(d, "ow_song");
        turn(EN_K1, -6);
        btn_up(B_SEQ); frame();
        ow.mute = 2; ow.solo = 0; ow_quiet_apply();
        btn_down(B_HOME); frames(600);
        key_down(white(11)); frame();
        screen_save(d, "ow_mute");
        key_up(white(11)); frame();
        btn_up(B_HOME); frames(32);
        ow.mute = 0; ow_quiet_apply();
        song.sel = 0;
        press(B_HOME); screen_save(d, "ow_home");
        press(B_ENV); screen_save(d, "ow_env");
        press(B_LFO); screen_save(d, "ow_lfo");
        press(B_FX); screen_save(d, "ow_fx");
        set_engine_of(&trk[0], 13u); apply_preset_to(&trk[0], 0); trk[0].engine = trk[0].eng_req;
        press(B_ENV); screen_save(d, "ow_sy_env");
        press(B_EDIT); screen_save(d, "ow_sy_edit");
        btn_down(B_FX); frames(600); screen_save(d, "ow_fxsetup"); btn_up(B_FX); frames(32); press(B_FX);
        btn_down(B_SAVE); frames(600); btn_up(B_SAVE); frames(32); screen_save(d, "ow_save"); press(B_HOME);
        {   /* HOME's world with something playing: a kit, a pad chord, a lead, a bass line */
            static const uint8_t ENG[4] = {ENGI_DRUM, ENGI_GV, 13u, 13u};
            uint32_t q, k2, c2;
            for (q = 0; q < 4u; q++) {
                uint32_t want = q == 0 ? 0u : q == 1 ? 8u : q == 2 ? 5u : 4u, n2;   /* (KITS, PAD, LEAD, SUB) */
                for (n2 = 0; n2 < ow_list_n(); n2++) {
                    uint32_t e2 = ow_list_at(n2, &k2, &c2);
                    if (c2 == want) { set_engine_of(&trk[q], e2); apply_preset_to(&trk[q], k2); trk[q].engine = trk[q].eng_req; break; }
                }
                (void)ENG;
            }
            press(B_HOME);
            song.master_q12 = 4096;
            aframes(320);                                 /* (the engines' switch fades done) */
            trk_note_on(&trk[1], 60, 100); trk_note_on(&trk[1], 64, 100); trk_note_on(&trk[1], 67, 100);
            for (q = 0; q < 6u; q++) {
                trk_note_on(&trk[0], 36u + (q & 1u) * 2u, 110); aframes(120);
                trk_note_on(&trk[2], 72u + (q % 3u) * 2u, 100);
                trk_note_on(&trk[3], 33u + q * 2u, 100); aframes(150); trk_note_off(&trk[3], 33u + q * 2u);
                trk_note_off(&trk[2], 72u + (q % 3u) * 2u);
            }
            trk_note_on(&trk[3], 40, 100); trk_note_on(&trk[2], 76, 100); aframes(200);
            trk_note_on(&trk[0], 36, 120); aframes(48);
            screen_save(d, "ow_home_play");
        }
        {                                                 /* (Dec 18) the paged track screens: EDIT's four, ARP / CHORD */
            static const char *const NM[6] = {"ow_nav_edit1", "ow_nav_edit2", "ow_nav_amp", "ow_nav_fenv", "ow_nav_arp", "ow_nav_chord"};
            uint32_t qn;
            set_engine_of(TSEL, ENGI_P600); apply_preset_to(TSEL, 0); TSEL->engine = TSEL->eng_req;
            op.edit2 = 0;
            ow_pg_open(OP_EDIT); frames(2);
            for (qn = 0; qn < 4u; qn++) {
                screen_save(d, NM[qn]);
                ow_edit_next(); ui.force = 1; frames(2);
            }
            ow_pg_open(OP_ARP); frames(2); screen_save(d, NM[4]);
            ow_pg_open(OP_CHORD); frames(2); screen_save(d, NM[5]);
            press(B_HOME);
        }
        {                                                 /* (Dec 20) the five synths, one EDIT: AMP ENV and EDIT's pages */
            static const uint8_t EN[5] = {ENGI_P600, ENGI_JP, ENGI_JUNO, ENGI_FMINI, ENGI_OBV};
            static const char *const EN_NM[5] = {"prophet", "supersaw", "juno", "fmini", "obervave"};
            char nm[48];
            uint32_t qe, qn;
            for (qe = 0; qe < (FM1SK_OBV ? 5u : 4u); qe++) {
                set_engine_of(TSEL, EN[qe]); apply_preset_to(TSEL, 0); TSEL->engine = TSEL->eng_req;
                ow_pg_open(OP_ENV); ui.force = 1; frames(2);
                snprintf(nm, sizeof nm, "ow_uni_%s_0env", EN_NM[qe]); screen_save(d, nm);
                op.edit2 = 0;
                ow_pg_open(OP_EDIT); ui.force = 1; frames(2);
                for (qn = 0; qn < 4u; qn++) {
                    snprintf(nm, sizeof nm, "ow_uni_%s_%u%s", EN_NM[qe], qn + 1u, OW_UNI_TITLE[ow_uni_page()]);
                    screen_save(d, nm);
                    ow_edit_next(); ui.force = 1; frames(2);
                }
            }
            set_engine_of(TSEL, ENGI_P600); apply_preset_to(TSEL, 0); TSEL->engine = TSEL->eng_req;   /* (as before) */
            press(B_HOME);
        }
        press(B_GLO);                                     /* (Dec 18: GUIDE first, each topic) */
        {
            uint32_t tq;
            char nm[24];
            for (tq = 0; tq < OW_NGUIDE; tq++) {
                ow_gd = (uint8_t)tq;
                ow_gd_sc = 0;
                ui.force = 1;
                frames(2);
                snprintf(nm, sizeof nm, "ow_guide_%02u", tq);
                screen_save(d, nm);
            }
        }
        press(B_GLO); turn(EN_K1, 1); screen_save(d, "ow_glo");   /* (AUDIO, KNOB 1 turned) */
        press(B_GLO); press(B_GLO); press(B_GLO); screen_save(d, "ow_glo_midi");
        turn(EN_SELECT, 6); screen_save(d, "ow_glo_info");
        press(B_HOME);
        btn_down(B_SEQ); frames(600); turn(EN_K3, 12); screen_save(d, "ow_song_long"); turn(EN_K3, -12);
        btn_up(B_SEQ); frame();
    }
    {   /* (Dec 15) the signature hits: keys 18-23 on SK-ONE and the prototype's kits, named; RIM / CLAP for 54 / 70 */
        int16_t pk[P_COUNT];
        track_t tk;
        uint32_t j;
        memset(pk, 0, sizeof pk);
        memset(&tk, 0, sizeof tk);
        ok = 1;
        for (j = 0; j < KV_NX; j++) {
            int32_t st = 9;
            pk[P_E0] = DK_IND;
            ok &= drum_gm(pk, OW_XNOTE[j], &st) == DV_KXTYPE(j) && st == 0;
            pk[P_E0] = DK_SK1;
            ok &= drum_gm(pk, OW_XNOTE[j], &st) == DV_KXTYPE(j);
            pk[P_E0] = DK_80;                                   /* (Felucca's own kits: as before) */
            ok &= !DV_IS_KX(drum_gm(pk, OW_XNOTE[j], &st));
        }
        tk.p[P_E0] = DK_IND;
        ok &= str_eq(drum_xname(&tk, 54, 0), "ANVIL") && str_eq(drum_xname(&tk, 59, 1), "AIR") && !drum_xname(&tk, 56, 0);
        ok &= drum_lane(54) == DV_RIM && drum_lane(70) == DV_CLAP && drum_lane(56) == DV_BELL;
        ok &= drum_lane(75) == DV_RIM && drum_lane(76) == DV_RIM && drum_lane(67) == DV_RIM;   /* (Dec 27) */
        {   /* (Dec 27) each kit's three, by name, on keys 24-26 */
            static const uint8_t K[13] = {DK_A80, DK_R78, DK_E09, DK_N84, DK_COLD, DK_GLITCH, DK_MICRO, DK_IND, DK_ACOU, DK_BODY, DK_ITALO,
                                          DK_WITCH, DK_SK1};
            for (j = 0; j < 13u; j++) {
                char a[24], b[24], c[24];
                tk.p[P_E0] = K[j];
                ow_lname(&tk, 23, a, sizeof a); ow_lname(&tk, 24, b, sizeof b); ow_lname(&tk, 25, c, sizeof c);
                if (!strstr(a, "CLAVE") || !(strstr(b, "RIM") || strstr(b, "STICK")) || !strstr(c, "COWBELL")) {
                    printf("  (kit %u: %s, %s, %s)\n", j, a, b, c);
                    ok = 0;
                }
            }
        }
        bad += check("drums: keys 18-23 play the kit's signature hits, keys 24-26 its CLAVE, RIM and COWBELL, named; other kits as before (Dec 15, Dec 27)", ok);
    }
    {   /* (Dec 27) the voice budget: whole for a song whose effects stay within its room, less for one with every effect on
         * every track, never below its floor */
        int16_t keep[NTRK][P_COUNT];
        uint8_t kd[sizeof ow_dfx];
        uint32_t j, light, heavy, i;
        memcpy(kd, ow_dfx, sizeof kd);
        memset(ow_dfx, 0, sizeof ow_dfx);
        for (j = 0; j < NTRK; j++) {
            memcpy(keep[j], trk[j].p, sizeof keep[j]);
            trk[j].p[P_ITYPE] = trk[j].p[P_SLCR] = trk[j].p[P_DIST] = trk[j].p[P_SPRD] = 0;
            trk[j].p[P_EQL] = trk[j].p[P_EQM] = trk[j].p[P_EQH] = 0;
            trk[j].p[P_CHOR] = trk[j].p[P_DLY] = trk[j].p[P_REV] = 40;
            if (j < 2u) trk[j].p[P_ITYPE] = 2;
        }
        vb_fx_upd(); light = VB_BUDGET();
        for (j = 0; j < NTRK; j++) {
            trk[j].p[P_ITYPE] = 1; trk[j].p[P_SLCR] = 5; trk[j].p[P_DIST] = 60; trk[j].p[P_SPRD] = 80; trk[j].p[P_EQL] = 3;
            for (i = 0; i < 8u; i++) ow_dfx[j][i][DFX_REV] = 60;
        }
        vb_fx_upd(); heavy = VB_BUDGET();
        ok = light == (uint32_t)(VB_CORES() ? VB_TWO : VB_ONE) && heavy < light && heavy >= light - 250u;
        if (!ok) printf("  (budget %u light, %u heavy)\n", light, heavy);
        for (j = 0; j < NTRK; j++) memcpy(trk[j].p, keep[j], sizeof keep[j]);
        memcpy(ow_dfx, kd, sizeof kd);
        vb_fx_upd();
        bad += check("the voice budget: whole with ordinary effects, less with every effect on every track (Dec 27)", ok);
    }
    {   /* (Dec 15, Dec 16) WORLD OFF (hold SEQ, KNOB 4 left of ETHER): HOME draws the track rows, not the world */
        int16_t was = song.g[G_WORLD];
        press(B_HOME); frames(10);
        song.g[G_WORLD] = 6;
        btn_down(B_SEQ); frames(600); turn(EN_K4, -1); btn_up(B_SEQ); frame();
        press(B_HOME); frames(10);
        ui.force = 1; frames(10);
        ok = OW_HOMEOFF();
        {
            uint32_t i2, lit = 0;
            for (i2 = 20u * 240u; i2 < 200u * 240u; i2++)
                lit += host_screen[i2] != 0;
            ok &= lit > 2000u;
        }
        if (getenv("OW_SHOTS"))
            screen_save(getenv("OW_SHOTS"), "ow_home_off");
        song.g[G_WORLD] = was;
        ui.force = 1; frames(10);
        ok &= !OW_HOMEOFF();
        bad += check("WORLD OFF (hold SEQ, KNOB 4): HOME shows the tracks as rows (Dec 15, Dec 16)", ok);
    }
    {   /* (Dec 8) the intro in colour even with Felucca's GREY palette (ux.mono) */
        uint32_t i2, col = 0;
        palette_set(UI_GREY_INDEX);
        ow_intro_begin();
        ow_intro_frame(1400u);
        for (i2 = 58u * 240u; i2 < 182u * 240u; i2++) {
            uint16_t c = swap16(host_screen[i2]);
            int32_t r = (int32_t)(c >> 11) * 2, g = (int32_t)((c >> 5) & 63u), b = (int32_t)(c & 31u) * 2;
            col += r - b >= 6;                                    /* (Dec 15: bone: warm, not grey) */
        }
        ok = col > 200u && !ux.mono;
        bad += check("intro: in bone (warm, not grey) with the GREY palette set (Dec 8, Dec 15)", ok);
    }
    {   /* (Dec 8) ENV on a drum track: the drum last played; TUNE DECAY TONE LEVEL; kept with the song, cleared by a sound */
        uint32_t q, lane = 0, len;
        const char *lb;
        static uint8_t buf[3840];
        ui_power_on();
        track_select(3u);
        if (!drum_track(TSEL))
            select_engine(ENGI_DRUM);
        press(B_ENV); frames(32);
        for (q = 0; q < 27u && kb_map(TSEL, q) != 38u; q++)
            ;
        key_down(q); frame(); frame(); key_up(q); frame();
        lane = drum_lane(38u);
        ok = q < 27u && ow_dk_sel[3] == lane && op.pg == OP_ENV;
        ok &= ow_pg_id(0, &lb) == OP_DTUNE && str_eq(lb, "TUNE") && ow_pg_id(3, &lb) == P_LN0 + lane;
        turn(EN_K1, 3); turn(EN_K2, -2);
        ok &= ow_dk[3][lane][DK_TUNE] == 3 && ow_dk[3][lane][DK_DECAY] == -4;
        len = ows_capture(buf, sizeof buf);
        memset(ow_dk, 0, sizeof ow_dk);
        ok &= len > 0u && ows_restore(buf, len) == 0 && ow_dk[3][lane][DK_TUNE] == 3 && ow_dk[3][lane][DK_DECAY] == -4;
        apply_preset_to(TSEL, TSEL->preset);
        ok &= ow_dk[3][lane][DK_TUNE] == 0;
        bad += check("ENV on drums: the played drum's TUNE DECAY TONE LEVEL; saved with the song; a sound load clears (Dec 8)", ok);
    }
    {   /* (Dec 8) INSERT: TREMOLO, DUCK, AUTO-PAN, RING run (fx.c ins_mod) */
        static int32_t o[2u * CTL];
        uint32_t b2, f0, kick = 0;
        float e0 = 0.0f, e1 = 0.0f;
        ui_power_on();
        song.master_q12 = 4096;                           /* (MASTER up: the pot is 0 in the host) */
        track_select(0u);
        trk_note_on(&trk[0], 57, 110);
        for (b2 = 0; b2 < 400u; b2++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        for (b2 = 0; b2 < 1500u; b2++) { uint32_t j; if (b2 % 100u == 0u) { trk_note_off(&trk[0], 57); trk_note_on(&trk[0], 57, 110); } memset(o, 0, sizeof o); mix_block(o, CTL); for (j = 0; j < 2u * CTL; j++) e0 += (float)o[j] * (float)o[j]; }
        trk[0].p[P_ITYPE] = IT_TREM; trk[0].p[P_IA] = 40; trk[0].p[P_IMIX] = 127;
        for (b2 = 0; b2 < 400u; b2++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        for (b2 = 0; b2 < 1500u; b2++) { uint32_t j; if (b2 % 100u == 0u) { trk_note_off(&trk[0], 57); trk_note_on(&trk[0], 57, 110); } memset(o, 0, sizeof o); mix_block(o, CTL); for (j = 0; j < 2u * CTL; j++) e1 += (float)o[j] * (float)o[j]; }
        ok = e0 > 0.0f && e1 < e0 * 0.8f && e1 > e0 * 0.15f;
        trk[0].p[P_ITYPE] = IT_DUCK; trk[0].p[P_IA] = 60;
        for (b2 = 0; b2 < 200u; b2++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        f0 = ow_kick_gen;
        trk_note_on(&trk[3], 36, 110);
        for (b2 = 0; b2 < 4u; b2++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        kick = ow_kick_gen != f0 && ins[0].type == IT_DUCK && ins[0].hold > 40000;
        trk[0].p[P_ITYPE] = IT_APAN;
        for (b2 = 0; b2 < 800u; b2++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        f0 = (uint32_t)ins[0].fb;
        for (b2 = 0; b2 < 300u; b2++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        ok &= kick && ins[0].type == IT_APAN && (uint32_t)ins[0].fb != f0;
        trk[0].p[P_ITYPE] = IT_RING;
        for (b2 = 0; b2 < 800u; b2++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        ok &= ins[0].type == IT_RING;
        if (!ok) printf("  (insert: e0 %g e1 %g kick %u)\n", (double)e0, (double)e1, kick);
        trk_note_off(&trk[0], 57);
        trk[0].p[P_ITYPE] = 0;
        bad += check("INSERT: TREMOLO moves the level, DUCK dips at a kick, AUTO-PAN sweeps, RING runs (Dec 8)", ok);
    }
    {   /* (Dec 17) STEREO VOICES: WIDTH up, a chord on a POLY synth is spread left and right, a unison stack too, while
         * L + R (the mix before the master) stays the sound without WIDTH, sample for sample; a MONO lead gets no voice
         * spread. The engines' phases run free, so the two are played from one state: the process forks, the child
         * plays WIDTH 0 and sends its L + R, the parent plays WIDTH 110 */
        static const uint8_t CH[3] = {57, 64, 69};
        static int32_t o[2u * CTL], mine[400 * CTL], theirs[400 * CTL];
        uint32_t b, k, mode;
        int okm = 1;
        double side[3] = {0, 0, 0}, ref[3] = {0, 0, 0};
        for (mode = 0; mode < 3u; mode++) {             /* 0 POLY chord, 1 UNISON note, 2 MONO note */
            int fd[2], child;
            ui_power_on();
            for (k = 0; k < NTRK; k++)
                trk[k].p[P_CHOR] = trk[k].p[P_DLY] = trk[k].p[P_REV] = 0, trk[k].p[P_SPRD] = 0;
            trk[1].p[P_VOICE] = mode == 0u ? V_POLY : mode == 1u ? V_UNISON : V_MONO;
            trk[1].p[P_PAN] = 0;
            song.master_q12 = MASTER_FULL * 3 / 4;
            if (pipe(fd))
                return 1;
            fflush(stdout);
            child = fork() == 0;
            trk[1].p[P_SPRD] = child ? 0 : 110;
            if (mode == 0u)
                for (k = 0; k < 3u; k++) trk_note_on(&trk[1], CH[k], 100);
            else
                trk_note_on(&trk[1], 60, 100);
            for (b = 0; b < 400u; b++) {
                memset(o, 0, sizeof o);
                mix_block(o, CTL);
                for (k = 0; k < CTL; k++) {
                    double d = (double)(mix_l[k] - mix_r[k]);
                    mine[b * CTL + k] = mix_l[k] + mix_r[k];
                    side[mode] += d * d;
                    ref[mode] += (double)mine[b * CTL + k] * mine[b * CTL + k];
                }
            }
            if (child) {
                ssize_t w = write(fd[1], mine, sizeof mine);
                (void)w;
                _exit(0);
            }
            {
                size_t got = 0;
                while (got < sizeof theirs) {
                    ssize_t r = read(fd[0], (char *)theirs + got, sizeof theirs - got);
                    if (r <= 0)
                        break;
                    got += (size_t)r;
                }
                wait(0);
                close(fd[0]);
                close(fd[1]);
                if (got != sizeof theirs || memcmp(mine, theirs, sizeof mine))
                    okm = 0;
            }
            if (mode == 2u)
                okm &= !ow_st[1];                       /* (MONO: no voice spread; WIDTH's widener only) */
        }
        ok = okm && side[0] > ref[0] * 0.02 && side[1] > ref[1] * 0.02;
        if (!ok) printf("  (stereo voices: same L+R and MONO %d, side/sum chord %.3g unison %.3g)\n", okm, side[0] / ref[0], side[1] / ref[1]);
        bad += check("STEREO VOICES: a chord and a unison stack spread with WIDTH; L + R the same to the sample; MONO none", ok);
        ui_power_on();
    }
    {   /* (Dec 16) the five worlds draw (ETHER PULSAR CHROMA IRIS HALO; DUST out, later), each with something on screen;
         * a song saved with a retired one (FROST) shows ETHER; the song view offers OFF and the five, nothing else */
        static const uint8_t WS[5] = {6, 9, 16, 25, 24};   /* (ETHER PULSAR CHROMA IRIS HALO) */
        uint32_t w, i2, n, j;
        ok = OW_NWOFFER == 6u && OW_WORLDS[0] == OW_WOFF;
        for (j = 1; j < OW_NWOFFER; j++)
            ok &= OW_WORLDS[j] == WS[j - 1u];
        song.g[G_WORLD] = 1;
        ok &= ow_world() == 6u;
        song.g[G_WORLD] = 26;                             /* (DUST, out: ETHER) */
        ok &= ow_world() == 6u;
        for (j = 0; j < 5u; j++) {
            w = WS[j];
            ui_power_on();
            song.g[G_WORLD] = (int16_t)w;
            press(B_HOME);
            trk_note_on(&trk[0], 45, 110); trk_note_on(&trk[1], 60, 100); trk_note_on(&trk[2], 76, 100);
            aframes(400);
            for (i2 = 30u * 240u, n = 0; i2 < 180u * 240u; i2++)
                n += host_screen[i2] != 0;
            if (getenv("OW_SHOTS")) {
                char nm[24] = "ow_world_";
                str_cpy(nm + 9, N_WORLD[w], 12);
                screen_save(getenv("OW_SHOTS"), nm);
            }
            if (ow_world() != w || n <= 800u) printf("  (world %u: %u, %u px)\n", w, ow_world(), n);
            ok &= ow_world() == w && n > 800u;
            if (w == 25u) {                               /* (Dec 16: the bank box flickered over the world)
                                                           * the box's frame stays on screen through the world's frames */
                uint32_t f, keep = 1;
                uint16_t c0;
                ow.bank_c = 1;
                ow.bank_t = fm1_ms | 1u;
                frame();
                c0 = host_screen[(94u + 1u) * 240u + 100u];
                for (f = 0; f < 40u; f++) {
                    aframes(16);
                    keep &= host_screen[(94u + 1u) * 240u + 100u] == c0 && host_screen[(94u + 30u) * 240u + 17u] == c0;
                    ow.bank_t = fm1_ms | 1u;              /* (as if OCT were still held) */
                }
                if (!keep || !c0) printf("  (bank box: frame %04x, kept %u)\n", c0, keep);
                ok &= keep && c0 != 0u;
                if (getenv("OW_SHOTS"))
                    screen_save(getenv("OW_SHOTS"), "ow_bank_box");
                ow.bank_t = 0;
            }
            trk_note_off(&trk[0], 45); trk_note_off(&trk[1], 60); trk_note_off(&trk[2], 76);
        }
        bad += check("worlds: the five draw; a retired one shows ETHER; OFF and the five offered; the bank box stays over a world (Dec 16)", ok);
    }
    {   /* (Dec 9) FX's KNOB 4 with no 4th effect: NONE; turning it starts nothing (a hint); a type chosen: an audible amount */
        const char *lb;
        ui_power_on();
        track_select(0u);
        trk[0].p[P_ITYPE] = 0;
        press(B_FX); frames(32);
        turn(EN_K4, 3);
        ok = trk[0].p[P_ITYPE] == 0 && ow_pg_id(3, &lb) == OP_INS && str_eq(lb, "EFFECT") && str_eq(ow_ins_name(0), "NONE");
        trk[0].p[P_IMIX] = 0;
        ow_ins_type(&trk[0], 1);
        ok &= trk[0].p[P_ITYPE] == 1 && trk[0].p[P_IMIX] >= 64 && ow_pg_id(3, &lb) == OP_INS && str_eq(lb, "DRIVE");
        trk[0].p[P_ITYPE] = 0;
        bad += check("FX KNOB 4: NONE starts nothing; a chosen type at an audible amount, named DRIVE (Dec 9)", ok);
    }
    {   /* (Dec 9) EQ: FX SETUP's 6th row, LOW MID HIGH in dB; a low boost lifts a bass note, a cut lowers it; kept when a
         * sound loads (the mix's); saved with the song */
        static int32_t o[2u * CTL];
        static uint8_t buf[3840];
        uint32_t b2, len, j;
        float e0 = 0.0f, e1 = 0.0f, e2 = 0.0f;
        ui_power_on();
        song.master_q12 = 4096;
        track_select(0u);
        press(B_FX); frames(32);
        btn_down(B_FX); frames(700); turn(EN_K1, 5); turn(EN_K2, 6); btn_up(B_FX); frames(32);
        ok = ow.fx_sel == 5u && trk[0].p[P_EQL] == 6 && trk[0].p[P_EQM] == 0 && trk[0].p[P_EQH] == 0;
        for (j = 0; j < 3u; j++) {
            float *e = j == 0u ? &e0 : j == 1u ? &e1 : &e2;
            trk[0].p[P_EQL] = (int16_t)(j == 0u ? 0 : j == 1u ? 9 : -9);
            for (b2 = 0; b2 < 1200u; b2++) {
                uint32_t q;
                if (b2 % 100u == 0u) { trk_note_off(&trk[0], 33); trk_note_on(&trk[0], 33, 110); }
                memset(o, 0, sizeof o); mix_block(o, CTL);
                if (b2 >= 200u) for (q = 0; q < 2u * CTL; q++) *e += (float)o[q] * (float)o[q];
            }
        }
        ok &= e1 > e0 * 1.5f && e2 < e0 * 0.6f;
        trk[0].p[P_EQL] = 5; trk[0].p[P_EQH] = -4;
        apply_preset_to(&trk[0], trk[0].preset);
        ok &= trk[0].p[P_EQL] == 5 && trk[0].p[P_EQH] == -4;
        len = ows_capture(buf, sizeof buf);
        trk[0].p[P_EQL] = 0; trk[0].p[P_EQH] = 0;
        ok &= len > 0u && ows_restore(buf, len) == 0 && trk[0].p[P_EQL] == 5 && trk[0].p[P_EQH] == -4;
        if (!ok) printf("  (eq: e0 %g boost %g cut %g)\n", (double)e0, (double)e1, (double)e2);
        trk[0].p[P_EQL] = trk[0].p[P_EQM] = trk[0].p[P_EQH] = 0;
        bad += check("EQ: FX SETUP's 6th row; LOW boosts and cuts a bass note; kept through a sound load; saved (Dec 9)", ok);
    }
    {   /* (Dec 16) no sampling in Hyperlands: PRESETS lists no SAMPLES, SAMPLE and GRAIN are silent places never offered */
        uint32_t i, k, c, n = ow_list_n();
        ok = !eng_ok(ENGI_SAMPLE) && !eng_ok(8u) && ow_nsmp() == 0u;
        for (i = 0; i < n; i++)
            ok &= ow_list_at(i, &k, &c) != ENGI_SAMPLE;
        bad += check("PRESETS: no SAMPLES; SAMPLE and GRAIN left out (Dec 16)", ok);
    }
    {   /* (Dec 9) the shared effects sleep when nothing is sent and their sound has died away; an echo on its way is
         * never cut (the delay waits longer than its time); a send wakes them */
        static int32_t ci[CTL], di[CTL], ri[CTL], w[CTL];
        uint32_t b2, j, dl, echo_blk = 0, got_echo = 0;
        ui_power_on();
        song.g[G_DFDBK] = 40; song.g[G_DMIX] = 127;
        memset(ci, 0, sizeof ci); memset(di, 0, sizeof di); memset(ri, 0, sizeof ri);
        for (b2 = 0; b2 < 4000u; b2++) fx_buses(ci, di, ri, w, CTL);
        ok = fx_cd_q > delay_samples() / CTL + 4u && fx_rv_q > OR_QUIET;   /* (asleep) */
        dl = delay_samples();
        di[0] = 20000;                                    /* one click into the delay */
        fx_buses(ci, di, ri, w, CTL);
        di[0] = 0;
        ok &= fx_cd_q == 0u;
        for (b2 = 1; b2 < dl / CTL + 40u; b2++) {
            fx_buses(ci, di, ri, w, CTL);
            for (j = 0; j < CTL; j++)
                if ((w[j] > 1000 || w[j] < -1000) && !got_echo) { got_echo = 1; echo_blk = b2; }
        }
        ok &= got_echo && echo_blk >= dl / CTL - 1u;     /* (the echo came, after the delay's time: not slept through) */
        ri[0] = 20000;                                    /* the reverb wakes at a send */
        fx_buses(ci, di, ri, w, CTL);
        ri[0] = 0;
        ok &= fx_rv_q == 0u;
        if (!ok) printf("  (fx sleep: cd %u rv %u echo %u at %u of %u)\n", fx_cd_q, fx_rv_q, got_echo, echo_blk, dl / CTL);
        bad += check("shared effects: asleep with nothing sent, an echo never cut, a send wakes them (Dec 9)", ok);
    }
    {   /* (Dec 9) the CPU diagnostic: GLO > INFO, KNOB 1; six conditions, the selected track's own chord in each */
        uint32_t f, gates, most = 0, cond_seen = 0, nodraw = 0, drawn = 0;
        track_t *t;
        press(B_HOME);
        press(B_GLO);
        turn(EN_SELECT, (int32_t)OW_GLO_N - 1 - (int32_t)ow.glo_pg);
        ok = ow_glo_on() && ow.glo_pg == OW_GLO_N - 1u;
        t = TSEL;
        turn(EN_K1, 1);
        ok &= dg.run && dg.trk == trk_index(t);
        for (f = 0; f < 60000u / 16u && dg.run; f++) {
            uint32_t i, d;
            host_ticks += 16000u;
            fm1_ms += 16u;
            ui_input();
            d = ow_dg_frame();
            if (d) {
                ui_draw();
                drawn++;
            } else
                nodraw++;
            for (gates = 0, i = 0; i < NVOICE; i++)
                gates += t->v[i].active && t->v[i].gate;
            if (dg.ph == 3u && gates > most)
                most = gates;
            if (dg.ph == 0u && dg.i > 0u)
                ok &= gates == 0u;                        /* the chord let go before the next condition */
            if (dg.run)
                cond_seen |= 1u << dg.i;
        }
        ok &= !dg.run && dg.done && cond_seen == 0x3Fu && nodraw > 0u && drawn > 0u;
        if (!ok || most < 4u)
            printf("  (diag: run %u done %u seen %x most %u drawn %u nodraw %u frames %u)\n", dg.run, dg.done, cond_seen,
                   most, drawn, nodraw, f);
        ok &= most >= 4u || drum_track(t);                /* the chord held (a drum track: its keys) */
        {
            char nm[12], b[32];
            ow_dg_line(1, nm, b);
            ok &= str_eq(nm, "NO DRAW") && str_eq(b, "0.0 > 0.0  +0.0");   /* (the host has no audio: zeros) */
        }
        frames(32);
        bad += check("GLO > INFO: KNOB 1 runs the CPU diagnostic: 6 conditions, its own chord in each, the table after (Dec 9)", ok);
    }
    {   /* (Dec 29) a crash since power-on: INFO shows it first, KNOB 3 right shows INFO, left the crash; none: as ever */
        char b[32], all[400];
        uint32_t n0, k;
        ok = !strcmp(ow_crash_line(1u, b), "FIRMWARE") && !strncmp(b, "HYPERLANDS ", 11);
        supply.boot = 3u << 4 | 11u;
        supply.now = 7u << 4 | 15u;
        crash_log.count = 2;
        crash_log.vec = 1;
        crash_log.pc = 0x0300046Eu;
        crash_log.rets = 0x02007D80u;
        crash_log.dbg = 0x1000;
        crash_log.sp = 0x01C7BF00u;
        crash_log.ms = 3849000u;
        crash_log.cores = 2;
        crash_log.supply = supply.now;
        all[0] = 0;
        for (k = 0; k < OW_CRASH_N; k++) {
            const char *lb = ow_crash_line(k, b);
            ok &= strlen(b) < sizeof b;
            if (k != 1u)
                snprintf(all + strlen(all), sizeof all - strlen(all), "%s=%s;", lb, b);
        }
        ok &= !strcmp(all, "CRASH=2, AFTER 1:04:09;CORES=2,  1.38 / 1.60 V;VEC=00000001;PC=0300046E;EMU=00000000;DBG=00001000;"
                           "RETS=02007D80;SP=01C7BF00;");
        if (!ok) printf("  (crash lines: %s)\n", all);
        press(B_HOME);
        press(B_GLO);
        turn(EN_SELECT, (int32_t)OW_GLO_N - 1 - (int32_t)ow.glo_pg);
        turn(EN_K3, -1);                                  /* (the CPU test's table of the check before this: away) */
        frames(8);
        ok &= ow.glo_pg == OW_GLO_N - 1u && !ow_crash_off && !dg.done;
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_info_crash");
        turn(EN_K3, 1);
        frames(8);
        ok &= ow_crash_off == 1;
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_info_crash_k3");
        turn(EN_K3, -1);
        ok &= ow_crash_off == 0;
        if (getenv("OW_SHOTS")) {                          /* the red screen itself */
            ow_crash_screen();
            screen_save(getenv("OW_SHOTS"), "ow_crash");
            ui.force = 1;
            frames(8);
        }
        memset(&crash_log, 0, sizeof crash_log);
        n0 = ow_crash_off;
        turn(EN_K3, 1);                                   /* (no crash: the knob does nothing) */
        ok &= ow_crash_off == n0;
        frames(8);
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_info");
        memset(&supply, 0, sizeof supply);
        press(B_HOME);
        frames(32);
        bad += check("GLO > INFO: the last crash's numbers first, KNOB 3 changes to INFO and back; the supply's volts (Dec 29)", ok);
    }
    {   /* (Dec 21) the VOICE COST test: GLO > INFO, KNOB 2; 14 sounds on the selected track (7 engines, 7 kits), each
         * playing while measured; the track's own sound back afterwards */
        static int32_t o[2u * CTL * 4u];
        uint32_t f, seen = 0, wrong = 0, k, keep_e, keep_pre;
        int16_t keep_p[P_COUNT];
        track_t *t;
        char nm[12], b[32];
        song.sel = 1;
        press(B_HOME);
        press(B_GLO);
        turn(EN_SELECT, (int32_t)OW_GLO_N - 1 - (int32_t)ow.glo_pg);
        t = TSEL;
        keep_e = t->eng_req;
        keep_pre = t->preset;
        memcpy(keep_p, t->p, sizeof keep_p);
        turn(EN_K2, 1);
        ok = vc.run && vc.trk == trk_index(t) && !dg.run;
        for (f = 0; f < 120000u / 16u && vc.run; f++) {
            host_ticks += 16000u;
            fm1_ms += 16u;
            ui_input();
            if (ow_dg_frame())
                ui_draw();
            for (k = 0; k < (FS * 16u / 1000u) / CTL; k++)
                mix_block(o, CTL);
            if (vc.run) {
                seen |= 1u << vc.i;
                if (vc.ph == 3u && (VC_LIST[vc.i].kit ? t->eng_req != ENGI_DRUM || t->p[P_E0] != (int16_t)(VC_LIST[vc.i].kit - 1u)
                                                     : !str_eq(ENGINES[t->eng_req]->presets[t->preset].name, VC_LIST[vc.i].snd)))
                    wrong |= 1u << vc.i;
            }
        }
        ok &= !vc.run && vc.done && seen == (1u << VC_N) - 1u && !wrong;
        for (k = 0; k < VC_N; k++)                        /* each one sounded: synths their 4 notes, kits several hits */
            ok &= VC_LIST[k].kit ? vc.vav[k] >= 20u : vc.vav[k] >= 35u && vc.vav[k] <= 45u;
        ok &= t->eng_req == keep_e && t->preset == keep_pre && !memcmp(t->p, keep_p, sizeof keep_p);
        ow_vc_entry(0, nm, b);
        ok &= str_eq(nm, "JUNO") && str_eq(b, "-");      /* (the host has no audio load: no cost) */
        if (!ok) {
            printf("  (voice cost: run %u done %u seen %x wrong %x restored %u; voices x10:", vc.run, vc.done, seen, wrong,
                   t->eng_req == keep_e && t->preset == keep_pre && !memcmp(t->p, keep_p, sizeof keep_p));
            for (k = 0; k < VC_N; k++) printf(" %u", vc.vav[k]);
            printf(")\n");
        }
        if (getenv("OW_SHOTS")) {                          /* INFO's table, with made-up numbers (the host has no load) */
            for (k = 0; k < VC_N; k++)
                vc.per[k] = (uint16_t)(40u + k * 7u);
            vc.late[5] = 1;
            ui.force = 1;
            frames(8);
            screen_save(getenv("OW_SHOTS"), "ow_info_voice_cost");
            memset(vc.per, 0, sizeof vc.per);
            vc.late[5] = 0;
        }
        press(B_HOME);
        frames(32);
        song.sel = 0;
        bad += check("GLO > INFO: KNOB 2 runs the VOICE COST test: 7 engines and 7 kits, each sounding, the track's sound back (Dec 21)", ok);
    }
    {   /* (Dec 21) the voice budget in CPU (voice.c vb_full): a light mix plays past 8 voices (FM6 + Felucca's kit); a heavy
         * one stays within the budget, 90 with the second core, 40 on one, giving up the same voices first (never the
         * bass); a second core that stops: the next note is back within one core's; all notes off brings none given up
         * back; no note is left held */
        static int32_t o[2u * CTL];
        static const uint8_t KN[8] = {36, 38, 39, 42, 45, 37, 56, 49};
        static const uint8_t CH[8] = {48, 55, 60, 64, 67, 71, 74, 76};
        uint32_t m, k, light, heavy[2], used[2], low_on = 0, over = 0, hang = 0, drop = 0, back = 0;
        uint8_t ke[2], kpre[2];
        static int16_t kp[2][P_COUNT];
        for (k = 0; k < 2u; k++) {
            ke[k] = trk[k].eng_req;
            kpre[k] = trk[k].preset;
            memcpy(kp[k], trk[k].p, sizeof kp[k]);
        }
        vb_one = 0;                                       /* a light mix, two cores: FM6's 4 notes held, all 8 drums struck */
        vc.trk = 0; vc_load(6);                           /* TINE EP */
        vc.trk = 1; vc_load(7);                           /* DRUM KIT */
        for (k = 0; k < 20u; k++) mix_block(o, CTL);      /* (the engines change in the audio) */
        for (k = 0; k < 4u; k++) input_on(&trk[0], CH[2u + k], 100u);
        for (k = 0; k < 8u; k++) { input_on(&trk[1], KN[k], 100u); input_off(&trk[1], KN[k]); }
        mix_block(o, CTL);
        light = voices_busy();
        over |= vb_used() > VB_BUDGET();
        for (k = 0; k < 4u; k++) input_off(&trk[0], CH[2u + k]);
        for (m = 0; m < 2u; m++) {                        /* a heavy one: JUNO chords (6 voices a track) on two; one core, then two */
            vb_one = (uint8_t)!m;
            vc.trk = 0; vc_load(0);                       /* JUNO BASS */
            vc.trk = 1; vc_load(0);
            vc_silence(&trk[0]); vc_silence(&trk[1]);
            for (k = 0; k < 20u; k++) mix_block(o, CTL);
            for (k = 0; k < 8u; k++) {
                input_on(&trk[0], CH[k], 100u);
                input_on(&trk[1], CH[k] + 1u, 100u);
                mix_block(o, CTL);
                over |= vb_used() > VB_BUDGET();
            }
            heavy[m] = voices_busy();
            used[m] = vb_used();
            for (k = 0; k < NVOICE; k++) {
                low_on |= (trk[0].v[k].active && trk[0].v[k].gate && trk[0].v[k].note == CH[0]) << (2u * m);
                low_on |= (trk[1].v[k].active && trk[1].v[k].gate && trk[1].v[k].note == CH[0] + 1u) << (2u * m + 1u);
            }
            if (m) {                                      /* the second core stops: the next note is back within one's */
                vb_one = 1;
                input_on(&trk[0], 79u, 100u);
                drop = vb_used();
                input_off(&trk[0], 79u);
            } else {                                      /* all notes off while some fade: none of them comes back */
                k = voices_busy();
                trk_all_off(&trk[0]); trk_all_off(&trk[1]);
                back = voices_busy() > k;
            }
            for (k = 0; k < 8u; k++) { input_off(&trk[0], CH[k]); input_off(&trk[1], CH[k] + 1u); }
            for (k = 0; k < NVOICE; k++)
                hang += (trk[0].v[k].active && trk[0].v[k].gate) + (trk[1].v[k].active && trk[1].v[k].gate);
        }
        ok = light == 12u && heavy[0] == 4u && heavy[1] == 9u && low_on == 0xFu && !over && drop <= VB_ONE && !back && !hang;
        if (!ok)
            printf("  (budget: light %u; heavy %u / %u voices, used %u / %u; bass %x, over %u, one core again %u, back %u, held %u)\n",
                   light, heavy[0], heavy[1], used[0], used[1], low_on, over, drop, back, hang);
        vb_one = 0;
        for (k = 0; k < 2u; k++) {                        /* the tracks' own sounds back */
            vc_silence(&trk[k]);
            song.sel = k;
            if (trk[k].eng_req != ke[k]) select_engine(ke[k]);
            apply_preset(kpre[k]);
            memcpy(trk[k].p, kp[k], sizeof kp[k]);
        }
        song.sel = 0;
        for (k = 0; k < 20u; k++) mix_block(o, CTL);
        if (getenv("OW_SHOTS")) {
            press(B_HOME);
            press(B_GLO);
            turn(EN_SELECT, (int32_t)OW_GLO_N - 1 - (int32_t)ow.glo_pg);
            vc.done = dg.done = 0;                        /* (the plain page, not a test's table) */
            for (k = 0; k < 4u; k++) input_on(&trk[1], CH[k], 100u);
            ui.force = 1;
            frames(40);
            screen_save(getenv("OW_SHOTS"), "ow_info_budget");
            for (k = 0; k < 4u; k++) input_off(&trk[1], CH[k]);
        }
        press(B_HOME);
        frames(32);
        bad += check("voice budget in CPU: a light mix past 8 voices, a heavy one within 90 (two cores) or 40 (one), each bass kept, no note left held (Dec 21)", ok);
    }
    {   /* (Dec 10) TAILS: TRIM ends a released voice at -60 dB; FULL as before. The five heaviest sounds, a C-E-G-B
         * chord held 1 s, then how long until no voice of the track runs */
        static const struct { uint32_t e; const char *nm; } TS[5] = {
            {ENGI_FM6, "TINE EP"}, {ENGI_JP, "SUPERSAW PAD"}, {ENGI_OBV, "OB STRINGS"}, {ENGI_P600, "FOREVER 80S"},
            {ENGI_JUNO, "STRINGS III"}};
        static int32_t o[2u * CTL];
        uint32_t x, m, b, i, k, pi, run[2];
        ok = 1;
        song.sel = 0;
        song.master_q12 = 4096;
        for (x = 0; x < 5u; x++) {
            const engine_t *e = ENGINES[TS[x].e];
            for (pi = 0; pi < e->npresets && !str_eq(e->presets[pi].name, TS[x].nm); pi++)
                ;
            ok &= pi < e->npresets;
            if (pi >= e->npresets) {
                printf("  (tails: %s not found)\n", TS[x].nm);
                continue;
            }
            for (m = 0; m < 2u; m++) {
                ow_trim = (uint8_t)m;
                set_engine_of(&trk[0], TS[x].e); apply_preset_to(&trk[0], pi); trk[0].engine = trk[0].eng_req;
                for (b = 0; b < 300u; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
                for (k = 0; k < 4u; k++)
                    trk_note_on(&trk[0], DG_NOTE[k], 100);
                for (b = 0; b < FS / CTL; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
                for (k = 0; k < 4u; k++)
                    trk_note_off(&trk[0], DG_NOTE[k]);
                for (b = 0; b < 40u * FS / CTL; b++) {     /* (40 s at most) */
                    uint32_t a = 0;
                    memset(o, 0, sizeof o);
                    mix_block(o, CTL);
                    for (i = 0; i < NVOICE; i++)
                        a += trk[0].v[i].active;
                    if (!a)
                        break;
                }
                run[m] = b;
            }
            printf("  tails %-13s FULL %5.2f s  TRIM %5.2f s\n", TS[x].nm, (double)run[0] * CTL / FS, (double)run[1] * CTL / FS);
            ok &= run[1] <= run[0] && run[0] < 40u * FS / CTL;
        }
        ow_trim = 0;
        bad += check("TAILS: TRIM never keeps a released voice longer than FULL; every tail ends (Dec 10)", ok);
    }
    {   /* (Dec 10) a bend set on a track that falls silent: idle once its input and output are a second quiet (the device
         * ran the whole chain on silence); a new note: the bend again */
        static int32_t o[2u * CTL];
        uint32_t b, i, busy_after, busy_during, idle;
        int32_t pk = 0, pk0 = 0;
        song.master_q12 = 4096;
        set_engine_of(&trk[0], ENGI_FM6); apply_preset_to(&trk[0], 0); trk[0].engine = trk[0].eng_req;
        trk[0].p[P_SLCR] = 1;                               /* ADDRESS */
        trk[0].p[P_SLDEPTH] = 100;
        trk[0].p[P_SLRATE] = 0;
        for (b = 0; b < 300u; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        trk_note_on(&trk[0], 60, 100);
        for (b = 0; b < 400u; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
            for (i = 0; i < 2u * CTL; i++) pk0 = o[i] > pk0 ? o[i] : -o[i] > pk0 ? -o[i] : pk0;
        }
        busy_during = (uint32_t)bend_busy(&trk[0]) || trk[0].v[0].active;
        trk_note_off(&trk[0], 60);
        for (b = 0, idle = 0; b < 6u * FS / CTL; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
            if (!bend_busy(&trk[0]) && !trk[0].v[0].active && !idle)
                idle = b;
        }
        busy_after = (uint32_t)bend_busy(&trk[0]);
        trk_note_on(&trk[0], 60, 100);
        for (b = 0; b < 400u; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
            for (i = 0; i < 2u * CTL; i++) pk = o[i] > pk ? o[i] : -o[i] > pk ? -o[i] : pk;
        }
        trk_note_off(&trk[0], 60);
        trk[0].p[P_SLCR] = 0;
        ok = busy_during && !busy_after && idle > 0u && pk > 3000 && bd[0].g > 0;   /* (the old way: 4605 here) */
        if (!ok)
            printf("  (bend idle: during %u after %u idle at %u peak %d (first note %d) g %d)\n", busy_during, busy_after, idle, pk, pk0, bd[0].g);
        bad += check("a bend on a track gone silent: idle a second after (in and out quiet); a new note bends again (Dec 10)", ok);
    }
    {   /* (Dec 10) the light WIDTH: at 0 the track's mix is centred (L = R); up, the highs lean left and right (L != R); the
         * Hilbert one (ow_ab bit 1) stays for an A/B. Sends 0, one track: mix_l / mix_r are the track's (fx.c) */
        static int32_t o[2u * CTL];
        uint32_t b, i, k;
        int32_t same = 1, diff = 0;
        song.master_q12 = 4096;
        for (k = 1; k < NTRK; k++) trk[k].p[P_MUTE] = 1;
        set_engine_of(&trk[0], ENGI_FM6); apply_preset_to(&trk[0], 0); trk[0].engine = trk[0].eng_req;
        trk[0].p[P_CHOR] = trk[0].p[P_DLY] = trk[0].p[P_REV] = 0;
        trk[0].p[P_PAN] = 0;
        trk[0].p[P_SPRD] = 0;
        for (b = 0; b < 12u * FS / CTL; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }   /* (the earlier tests' tails out) */
        trk_note_on(&trk[0], 72, 110);
        for (b = 0; b < 200u; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
            for (i = 0; i < CTL; i++) same &= mix_l[i] == mix_r[i];
        }
        trk[0].p[P_SPRD] = 100;
        for (b = 0; b < 200u; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
            for (i = 0; i < CTL; i++) { int32_t d = mix_l[i] - mix_r[i]; d = d < 0 ? -d : d; diff = d > diff ? d : diff; }
        }
        trk_note_off(&trk[0], 72);
        trk[0].p[P_SPRD] = 0;
        for (k = 1; k < NTRK; k++) trk[k].p[P_MUTE] = 0;
        ok = same && diff > 200;
        if (!ok) printf("  (width: centred at 0 %d, L-R up to %d at 100)\n", same, diff);
        bad += check("the light WIDTH: centred at 0, the highs spread at 100 (Dec 10)", ok);
    }
    {   /* (Dec 23) WIDTH without a hiss: the sides against the same widener in exact maths, fed the sound's own middle. With
         * the all-passes' low bits dropped they were 48 dB over their noise here; whole, 65 dB */
        static int32_t o[2u * CTL];
        static double sd[4096], rf[4096];
        double l1 = 0, l2 = 0, x1[3] = {0}, y1[3] = {0}, e = 0, z = 0, me = 0, db;
        uint32_t b, i, k, n = 0;
        uint8_t was = ow_stv_off;
        ow_stv_off = 1;                                 /* (the widener alone) */
        for (k = 1; k < NTRK; k++) trk[k].p[P_MUTE] = 1;
        set_engine_of(&trk[0], ENGI_JP); apply_preset_to(&trk[0], 0); trk[0].engine = trk[0].eng_req;
        trk[0].p[P_CHOR] = trk[0].p[P_DLY] = trk[0].p[P_REV] = trk[0].p[P_PAN] = 0;
        trk[0].p[P_SPRD] = 127;
        for (b = 0; b < 2u * FS / CTL; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        trk_note_on(&trk[0], 72, 110);
        for (b = 0; b < 400u; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
            for (i = 0; i < CTL; i++) {
                double x = (mix_l[i] + (double)mix_r[i]) / 2, h;
                l1 += (x - l1) * (1. / 32 + 1. / 256);
                l2 += (l1 - l2) * (1. / 32 + 1. / 256);
                h = x - l2;
                for (k = 0; k < 3u; k++) {
                    double y = x1[k] + WN_C[k] / 32768. * (h - y1[k]);
                    x1[k] = h; y1[k] = y; h = y;
                }
                if (b * CTL + i >= 400u * CTL - 4096u) {   /* (the last ~0.1 s: the note's start is settled) */
                    sd[n] = (mix_l[i] - (double)mix_r[i]) / 2;
                    rf[n++] = h * (127 * 206) / 32768.;
                }
            }
        }
        trk_note_off(&trk[0], 72);
        for (i = 0; i < n; i++) me += (sd[i] - rf[i]) / n;
        for (i = 0; i < n; i++) { e += (sd[i] - rf[i] - me) * (sd[i] - rf[i] - me); z += rf[i] * rf[i]; }
        db = 10 * log10((z + 1e-9) / (e + 1e-9));
        ok = n == 4096u && z > 1e6 && db > 56;
        if (!ok) printf("  (width: the sides %.1f dB over their noise, %u frames)\n", db, n);
        bad += check("WIDTH adds no hiss: the sides as in exact maths (Dec 23)", ok);
        trk[0].p[P_SPRD] = 0;
        ow_stv_off = was;
        for (k = 1; k < NTRK; k++) trk[k].p[P_MUTE] = 0;
    }
    {   /* (Dec 23) LFO > PITCH at its smallest: the pitch glides (it moved in 1/16 semitones, 6 cents a step) */
        static int32_t o[2u * CTL];
        const jpv_t *j;
        double was = 0, big = 0, lo = 1e18, hi = 0;
        uint32_t b;
        set_engine_of(&trk[0], ENGI_JP); apply_preset_to(&trk[0], 0); trk[0].engine = trk[0].eng_req;
        trk[0].p[P_E0 + JP_WAVE] = 0;                   /* (SSAW: its base step is kept, key_inc) */
        trk[0].p[P_GLIDE] = 0;
        trk[0].p[P_LWAVE] = 0; trk[0].p[P_LRATE] = 60; trk[0].p[P_LFADE] = 0; trk[0].p[P_LD_PIT] = 1;
        for (b = 0; b < 200u; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }   /* (the sound's change-over) */
        trk_note_on(&trk[0], 69, 100);
        for (b = 0; b < 3u * FS / CTL; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
            if (b < 100u) continue;
            for (j = 0, ok = 0; ok < NVOICE; ok++) if (trk[0].v[ok].active && trk[0].v[ok].gate) j = jpv_of(&trk[0], &trk[0].v[ok]);
            if (!j || !j->key_inc) continue;
            if (was) { double c = fabs(1200 * log2(j->key_inc / was)); if (c > big) big = c; }
            was = j->key_inc;
            lo = was < lo ? was : lo; hi = was > hi ? was : hi;
        }
        trk_note_off(&trk[0], 69);
        apply_preset_to(&trk[0], 0);
        ok = hi > lo && 1200 * log2(hi / lo) > 25 && big < 2;
        if (!ok) printf("  (vibrato: %.1f cents wide, the largest step %.2f)\n", 1200 * log2(hi / lo), big);
        bad += check("the gentlest vibrato glides: no step of 2 cents or more (Dec 23)", ok);
    }
    {   /* (Dec 15) ARP on a sequenced track: a step's chord is arpeggiated (one note at a time), and a new chord starts
         * the pattern from its first note (a restart); a chord tied over steps keeps running */
        static const uint8_t C[3] = {60, 64, 67}, F[3] = {65, 69, 72};
        static int32_t o[2u * CTL];
        track_t *t = &trk[0];
        uint32_t i, b, nseen = 0, last = 0, at_f = 0, first_f = 0, chords = 0, k;
        uint8_t seen[64];
        song.master_q12 = 4096;
        transport_req = 0; song.playing = 0;
        set_engine_of(t, ENGI_FM6); apply_preset_to(t, 0); t->engine = t->eng_req;
        for (i = 0; i < 64u; i++)
            put_step(t, i, 0, C, ST_REST, 0);
        put_step(t, 0, 3, C, ST_NOTE, 0);
        for (i = 1; i < 4u; i++) put_step(t, i, 0, C, ST_TIE, 0);
        put_step(t, 4, 3, F, ST_NOTE, 0);
        for (i = 5; i < 8u; i++) put_step(t, i, 0, F, ST_TIE, 0);
        t->p[P_SLEN] = 8;
        t->p[P_AMODE] = AM_UP;
        for (k = 1; k < NTRK; k++) trk[k].p[P_MUTE] = 1;
        transport_req = 1;
        for (b = 0; b < 2u * FS / CTL && nseen < 64u; b++) {
            uint32_t g = 0;
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
            for (i = 0; i < NVOICE; i++) g += t->v[i].active && t->v[i].gate;
            chords |= g > 1u;
            if (t->arp_note && t->arp_note != last) {
                last = t->arp_note;
                seen[nseen++] = (uint8_t)last;
                if (!at_f && (last == 65 || last == 69 || last == 72)) { at_f = nseen; first_f = last; }
            }
        }
        transport_req = 2; song.playing = 0;
        for (b = 0; b < 200u; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        t->p[P_AMODE] = 0;
        for (k = 1; k < NTRK; k++) trk[k].p[P_MUTE] = 0;
        ok = nseen >= 6u && seen[0] == 60 && seen[1] == 64 && seen[2] == 67 && at_f && first_f == 65 && !chords;
        if (!ok) {
            printf("  (arp seq: chords %u, notes", chords);
            for (i = 0; i < nseen && i < 16u; i++) printf(" %u", seen[i]);
            printf(")\n");
        }
        bad += check("ARP on a sequenced chord: one note at a time, a new chord from its first note (Dec 15)", ok);
    }
    {   /* (Dec 15) mutes alone do not run PERFORM's FX layer over the mix (perform.c perf_fx_idle); a held effect does */
        static int32_t o[2u * CTL];
        uint32_t b;
        int idle_mutes, idle_fx;
        song.master_q12 = 4096;
        ow_quiet = 0xE;
        for (b = 0; b < 400u; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        idle_mutes = perf_begin(CTL) && perf_fx_idle();
        perf_held |= PF_BIT(PF_LPF);
        for (b = 0; b < 50u; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        idle_fx = perf_begin(CTL) && perf_fx_idle();
        perf_held &= ~PF_BIT(PF_LPF);
        ow_quiet = 0;
        for (b = 0; b < 2000u; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        ok = idle_mutes && !idle_fx;
        if (!ok) printf("  (perf idle: mutes %d, an effect %d)\n", idle_mutes, idle_fx);
        bad += check("mutes alone keep PERFORM's FX layer off the mix; a held effect runs it (Dec 15)", ok);
    }
    {   /* (Dec 15) SEQ follows the playing bar once the panel rests a second; a key held keeps the view where it is */
        uint32_t was_len;
        press(B_SEQ);
        frames(32);
        was_len = (uint32_t)TSEL->p[P_SLEN];
        TSEL->p[P_SLEN] = 32;
        ow.bar = 0;
        ow.wr = 0;                                        /* (Dec 28: PLAY; in WRITE a key records, and the view goes along) */
        song.playing = 1;
        TSEL->seq_idx = 20;                               /* (the playhead in bar 2) */
        frames(1200);
        ok = ow.bar == 1u;
        key_down(white(2));
        TSEL->seq_idx = 3;                                /* bar 1 again, a key held: the view stays */
        frames(500);
        ok &= ow.bar == 1u;
        key_up(white(2));
        frames(1200);
        ok &= ow.bar == 0u;
        song.playing = 0;
        TSEL->seq_idx = 0;
        TSEL->p[P_SLEN] = (int16_t)was_len;
        ow.wr = 1;
        if (!ok) printf("  (follow: bar %u)\n", ow.bar);
        bad += check("SEQ follows the playing bar when the panel rests; a held key keeps the view (Dec 15)", ok);
    }
    {   /* (Dec 26) songs, beats and what they carry over */
        uint32_t k, b, okl = 1, okk = 1, oka = 1, okv = 1, okp = 1;
        char v[4][14], nm[24];
        const char *lb[4];
        uint8_t dim[4];
        static step_t was[NTRK][64];
        ui_power_on();
        /* 4 bars, each its own; 2, then 4 again: bars 3 and 4 as they were, bars 1 and 2 as edited meanwhile */
        for (k = 0; k < NTRK; k++) {
            trk[k].p[P_SLEN] = 64;
            for (i = 0; i < TSTEP; i++) {
                step_clear(&trk[k].step[i]);
                if (i < 64u && i % 4u == 0u) {
                    trk[k].step[i].time = ST_NOTE; trk[k].step[i].n = 1; trk[k].step[i].vel = 90;
                    trk[k].step[i].note[0] = (uint8_t)(30u + i + k);
                }
            }
            memcpy(was[k], trk[k].step, sizeof was[k]);
        }
        ow_lengthen(3); ow_lengthen(2);
        trk[1].step[0].note[0] = 99;
        ow_lengthen(3); ow_lengthen(4);
        for (k = 0; k < NTRK; k++)
            okl &= !memcmp(&trk[k].step[32], &was[k][32], 32u * sizeof(step_t)) && trk[k].p[P_SLEN] == 64;
        okl &= trk[1].step[0].note[0] == 99;
        for (i = 0; i < 32u; i++) step_clear(&trk[2].step[32u + i]);   /* a bar left empty on one track stays so */
        ow_lengthen(1); ow_lengthen(4);
        for (i = 0; i < 32u; i++) okl &= trk[2].step[32u + i].n == 0u;
        /* a longer song still copies: a bar that only repeats the start is made again from the start as it is then */
        for (k = 0; k < NTRK; k++) for (i = 0; i < TSTEP; i++) if (i >= 16u) step_clear(&trk[k].step[i]);
        for (k = 0; k < NTRK; k++) trk[k].p[P_SLEN] = 16;
        ow_past_clear();
        ow_lengthen(5); ow_lengthen(1);
        trk[0].step[4].note[0] = 77;
        ow_lengthen(8);
        for (b = 1; b < 8u; b++) okl &= trk[0].step[b * 16u + 4u].note[0] == 77;
        bad += check("a song made shorter, then longer again: its bars come back; copies are made anew (Dec 26)", okl);

        /* the song view's KNOB 1: the song playing, and the list from there */
        ui_power_on();
        ow_load_rhythm(ow_rhy_of(3u));
        frame();
        press(B_SEQ); btn_down(B_SEQ); frames(600); btn_up(B_SEQ); frame();
        ow_knob_values(v, lb, dim);
        okv &= ow.seq_view && str_eq(lb[0], "SEQ") && str_eq(v[0], "DARKWAVE") && !dim[0];
        if (getenv("OW_SHOTS")) { frames(160); screen_save(getenv("OW_SHOTS"), "ow_song_now"); }
        turn(EN_K1, 1); okv &= ow.pick == 4u;
        turn(EN_K1, -1); okv &= ow.pick == 0u;
        bad += check("the song view's KNOB 1 shows the song playing, and starts from it (Dec 26)", okv);

        /* the keys play in the song view: SONG and SECTIONS all, ARRANGE all but its six; no step is written */
        song.sel = 0;
        ow.wr = 1;
        for (b = 0; b < 3u; b++) {
            uint32_t sig = steps_sig(&trk[0]), key = white(6);
            ow.spg = (uint8_t)b;
            frame(); frame();
            key_down(key); frame();
            okk &= kb_note[key] == kb_map(&trk[0], key) && ((ow_key_leds(0) >> key) & 1u);
            key_up(key); frame();
            okk &= steps_sig(&trk[0]) == sig && ow.seq_view;
        }
        arr.sec[0].len = 1; arr.nrow = 1; ow.arow = 0; arr.row[0].mute = 0; frame();
        key_down(white(1)); frame(); okk &= kb_note[white(1)] == KB_SILENT; key_up(white(1)); frame();
        okk &= arr.row[0].mute == 2u;
        ow.spg = 0;
        arr_defaults();
        song.sel = 3;                                      /* drums, WRITE: the kit plays */
        frame(); frame();
        key_down(white(0)); frame(); okk &= kb_note[white(0)] != KB_SILENT; key_up(white(0)); frame();
        btn_down(B_SEQ); frame(); frame();                 /* (SEQ held again: the same) */
        song.sel = 0; frame();
        key_down(white(4)); frame(); okk &= kb_note[white(4)] != KB_SILENT; key_up(white(4)); frame();
        btn_up(B_SEQ); frame();
        press(B_HOME); frame();
        bad += check("the song view: the keys play the track, no step is written; ARRANGE keeps its six (Dec 26)", okk);

        /* ARP, its settings and what it held: gone with a beat and with NEW SEQ; a saved song brings its own */
        for (b = 0; b < 3u; b++) {
            ui_power_on();
            for (k = 0; k < NTRK; k++) {
                trk[k].p[P_AMODE] = 2; trk[k].p[P_AOCT] = 3; trk[k].p[P_AHOLD] = 1; trk[k].p[P_ARATE] = 1;
            }
            song.sel = 0; press(B_HOME); frame();
            key_down(white(2)); aframes(32); key_up(white(2)); aframes(32);
            if (b == 0u) ow_load_rhythm(4);
            else if (b == 1u) ow_new_seq();
            else {
                song_save_as(3u, "ARPS");
                ow_load_rhythm(4);
                song_load(3u);
            }
            aframes(64);
            for (k = 0; k < NTRK; k++)
                oka &= b < 2u ? trk[k].p[P_AMODE] == TP[P_AMODE].def && trk[k].p[P_AOCT] == TP[P_AOCT].def && !trk[k].nheld && !trk[k].arp_note
                              : trk[k].p[P_AMODE] == 2 && trk[k].p[P_AOCT] == 3;
        }
        bad += check("a beat or NEW SEQ: ARP off on every track; a saved song has its own (Dec 26)", oka);

        /* loading over changes: SAVE keeps them, HOME lets them go, another button goes back */
        ui_power_on();
        for (k = 0; k < 32u; k++) (void)song_delete(k);
        ow_load_rhythm(ow_rhy_of(2u)); frame();
        press(B_SEQ);
        ow.seq_view = 1; ow.pick = 5; frame(); press(B_SEQ);
        okp &= !ui.confirm && !str_eq(proj_name, "EBM");   /* nothing changed: no question */
        ow_load_rhythm(ow_rhy_of(2u)); frame();
        trk[0].step[3].time = ST_NOTE; trk[0].step[3].n = 1; trk[0].step[3].note[0] = 41; trk[0].step[3].vel = 88;
        press(B_SEQ);
        ow.seq_view = 1; ow.pick = 5; frame(); press(B_SEQ);
        okp &= ui.confirm == CF_LOAD_PROJ;
        if (getenv("OW_SHOTS")) { frames(160); screen_save(getenv("OW_SHOTS"), "ow_save_first"); }
        press(B_EDIT); frame();
        okp &= !ui.confirm && str_eq(proj_name, "EBM") && trk[0].step[3].n == 1u;
        press(B_SEQ); ow.seq_view = 1; ow.pick = 5; frame(); press(B_SEQ);
        press(B_SAVE); frame(); frame();
        project_cur_name(nm);
        okp &= !ui.confirm && !song_used(1u) && song_used(0u) && str_eq(nm, ow_pick_rhy_name(5u)) && !trk[0].step[3].n;
        if (!okp) printf("  (after SAVE: %s, slot 1 %d 2 %d, confirm %u, msg %s)\n", nm, song_used(0u), song_used(1u), ui.confirm, ui.msg);
        song_load(0u); frame();
        okp &= trk[0].step[3].n == 1u && trk[0].step[3].note[0] == 41 && str_eq(proj_name, "EBM");
        /* playing: it stops, saves over its own slot, loads, plays on */
        trk[0].step[3].note[0] = 43;
        song.playing = 1;
        press(B_SEQ); ow.seq_view = 1; ow.pick = 5; frame(); press(B_SEQ);
        press(B_SAVE);
        okp &= transport_req == 2u && str_eq(proj_name, "EBM");
        song.playing = 0; transport_req = 0; frame(); frame();
        okp &= transport_req == 1u && !song_used(1u) && !str_eq(proj_name, "EBM");
        transport_req = 0;
        song_load(0u); frame();
        okp &= trk[0].step[3].note[0] == 43;
        bad += check("loading over changes asks: SAVE keeps them as a song, HOME lets them go, another button goes back (Dec 26)", okp);
    }
    {   /* (Dec 26) the music through a crash: packed in the crash, put back once at the next start; not without one, not
         * twice, not damaged */
        static step_t keep[NTRK][TSTEP];
        static int16_t kp[NTRK][P_COUNT];
        uint32_t k;
        ui_power_on();
        ow_load_rhythm(6);
        for (k = 0; k < NTRK; k++) {
            trk[k].p[P_SLEN] = 128;
            for (i = 0; i < 128u; i++)
                if (i % 5u == k) { trk[k].step[i].time = ST_NOTE; trk[k].step[i].n = 1; trk[k].step[i].note[0] = (uint8_t)(40u + i % 40u); trk[k].step[i].vel = 91; }
            trk[k].p[P_CHOR] = (int16_t)(10 + k); trk[k].p[P_SLCR] = (int16_t)(k + 2u); trk[k].p[P_SLDEPTH] = 64;
            memcpy(keep[k], trk[k].step, sizeof keep[k]);
            memcpy(kp[k], trk[k].p, sizeof kp[k]);
        }
        song.playing = 1;
        ok = rescue_keep();
        song.playing = 0;
        {   /* (the restart: .noinit stays) */
            static uint8_t stay[sizeof proj_slot];
            memcpy(stay, proj_slot, sizeof stay);
            ui_power_on();
            memcpy(proj_slot, stay, sizeof stay);
        }
        ok &= rescue_boot(1) && !song.playing && proj_changed() && proj_cur_slot() == PROJ_NO_SLOT;
        for (k = 0; k < NTRK; k++)
            for (ok &= !memcmp(kp[k], trk[k].p, sizeof kp[k]), i = 0; i < 128u; i++)   /* (an empty step: empty) */
                ok &= keep[k][i].n || keep[k][i].hit ? !memcmp(&keep[k][i], &trk[k].step[i], sizeof(step_t))
                                                      : !trk[k].step[i].n && !trk[k].step[i].hit;
        ok &= !rescue_boot(1);                             /* once */
        ok &= rescue_keep() && !rescue_boot(0) && !rescue_boot(1);
        ok &= rescue_keep();
        rsc_mem()[100] ^= 1u;
        ok &= !rescue_boot(1);
        bad += check("a crash while playing: the song comes back at the next start, once (Dec 26)", ok);
    }
    {   /* (Dec 27) CLEAR SONG and its undo: a song of any size comes back as it was, all 64 bars, its sounds and its arrangement */
        static uint8_t was_[OW_SCLR_MAX], now_[OW_SCLR_MAX];
        uint32_t k, z, n0, n1; int okc = 1, big = 0;
        for (z = 0; z < 7u; z++) {                         /* (3..5: chords in more and more of 64 bars; 6: too big to keep, as before) */
            static const uint16_t LEN[7] = {16, 256, 640, 1024, 1024, 1024, 1024}, CHO[7] = {0, 0, 0, 96, 160, 224, 1024};
            ui_power_on();
            ow_load_rhythm(z % 4u + 3u);
            for (k = 0; k < NTRK; k++) {
                if (drum_track(&trk[k])) continue;
                trk[k].p[P_SLEN] = (int16_t)LEN[z];
                for (i = 0; i < LEN[z]; i++) {
                    step_t *s = &trk[k].step[i]; uint32_t q, v = (i * 7u + k * 13u + z) * 2654435761u;
                    s->time = ST_NOTE; s->n = i < CHO[z] ? 4 : 1; for (q = 0; q < s->n; q++) s->note[q] = (uint8_t)(36u + ((v >> (q * 5u)) & 31u) + q * 8u); s->vel = (uint8_t)(1u + (v >> 20) % 127u);
                }
            }
            n0 = ows_capture(was_, sizeof was_);
            if (n0) okc &= !ows_restore(was_, n0), n0 = ows_capture(was_, sizeof was_);     /* (as a load leaves it) */
            big |= n0 > sizeof proj_slot;
            ow_song_clear_tap(); ow_song_clear_tap();
            for (n1 = 0, k = 0; k < NTRK; k++) for (i = 0; i < TSTEP; i++) n1 += trk[k].step[i].n;
            okc &= !n1 && (n0 ? ow_sclr_len == n0 : !ow_sclr_len);
            frames(8); aframes(8);                         /* (the screen is drawn over the buffer) */
            ow_song_undo();
            if (n0) okc &= str_eq(ui.msg, "SONG PUT BACK");
            n1 = ows_capture(now_, sizeof now_);
            if (n0) okc &= n1 == n0 && !memcmp(was_, now_, n0) && !ow_sclr_len;
            printf("  (a song of %u bytes: %s)\n", (unsigned)n0, n0 ? n1 == n0 && !memcmp(was_, now_, n0) ? "back as it was" : "DIFFERENT" : "too big for an undo, as before");
        }
        bad += check("CLEAR SONG, then OCT-: the song is back, byte for byte, small or large (Dec 27)", okc);
        bad += check("  (one of them larger than the four old slots)", big);
    }
    {   /* (Dec 26) PRESETS: the sound's name with the first click, on every
         * page, and again while it turns; ALGORITHM: its name in the top bar on the song view's pages and CHORD too */
        static const uint32_t PB[5] = {B_HOME, B_ENV, B_FX, B_LFO, B_ARP};
        static uint16_t was[240u * 240u];
        uint32_t b, c, n, okn = 1, oka = 1;
        ui_power_on();
        ow_load_rhythm(5);
        for (b = 0; b < 5u; b++) {
            song.sel = 2;
            press(PB[b]); frames(400);
            for (c = 0; c < 12u; c++) {                    /* a click each 48 ms */
                for (n = 0, i = 0; i < 240u * HW_Y0; i++) was[i] = host_screen[i];
                memcpy(was, host_screen, sizeof was);
                turn(EN_PRESET, 1);
                if (c == 0u)                               /* (HOME: the strip above the knobs, else the top bar) */
                    okn &= memcmp(b ? was : was + 240u * 170u, b ? host_screen : host_screen + 240u * 170u, 240u * (b ? 18u : 40u) * 2u) != 0;
                frames(32);
            }
            if (!okn) { printf("  (PRESETS, page %u: the first click not drawn)\n", (unsigned)b); break; }
        }
        bad += check("PRESETS turned: the sound's name with the first click, on every page (Dec 26)", okn);
        for (b = 0; b < 4u; b++) {
            press(B_HOME); frame();
            song.sel = 3;
            if (b < 3u) { press(B_SEQ); ow.seq_view = 1; ow.spg = (uint8_t)b; }
            else { press(B_ARP); press(B_ARP); }
            frames(3000);
            memcpy(was, host_screen, sizeof was);
            turn(EN_ALGO, -1); frame();
            oka &= memcmp(was, host_screen, 240u * 18u * 2u) != 0;
        }
        bad += check("ALGORITHM turned on the song view's pages and CHORD: the top bar says which (Dec 26)", oka);
        ow.seq_view = 0; ow.spg = 0;
    }
    {   /* (Dec 26: an LFO that flows on instead of starting over with each note) LFO tapped again: START, SPEED */
        uint32_t ok2, a, b;
        ui_power_on();
        song.sel = 2;
        TSEL->p[P_LSYNC] = 5;
        press(B_LFO); ok2 = op.pg == OP_LFO;
        press(B_LFO); ok2 &= op.pg == OP_LFO2;
        TSEL->lfo_ph = 0x40000000u; TSEL->p[P_LPHASE] = 0;
        trk_note_on(TSEL, 60, 100); a = TSEL->lfo_ph;
        trk_note_off(TSEL, 60); frames(3000);
        turn(EN_K1, 1);
        ok2 &= TSEL->p[P_LTRIG] == 1;
        TSEL->lfo_ph = 0x40000000u;
        trk_note_on(TSEL, 60, 100); b = TSEL->lfo_ph;
        trk_note_off(TSEL, 60);
        if (a != 0u || b != 0x40000000u) printf("  (LFO: KEY %08x, FLOW %08x)\n", a, b);
        ok2 &= a == 0u && b == 0x40000000u;
        a = (uint32_t)TSEL->p[P_LRATE];
        turn(EN_K2, 1); ok2 &= !TSEL->p[P_LSYNC] && (uint32_t)TSEL->p[P_LRATE] == a;   /* off the tempo, at the speed it had */
        turn(EN_K2, 1); ok2 &= (uint32_t)TSEL->p[P_LRATE] == a + 1u;
        frames(400);
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_lfo2");
        press(B_LFO); ok2 &= op.pg == OP_NOTES && ow_pg_btn() == B_LFO;   /* (its light: LFO's, not FX's) */
        press(B_LFO); ok2 &= op.pg == OP_LFO;
        turn(EN_K2, 1); ok2 &= TSEL->p[P_LSYNC] != 0;      /* RATE: back on the tempo */
        bad += check("LFO tapped again: START KEY / FLOW, SPEED off the tempo, RATE back on it (Dec 26)", ok2);
    }
    {   /* (Dec 27: more places to go, and notes that move the sound) */
        uint32_t okp = 1, okw = 1, okd = 1, okk = 1, e, q, b;
        char v[14];
        const char *lb;
        track_t *t2;
        ui_power_on();
        song.sel = 1; t2 = TSEL;                           /* HOLLOW PAD */
        op.pg = 0; press(B_LFO); frame();
        okp &= ow_pg_pages(t2, &b) == 3u && b == 0u;
        for (i = 0; i < 40u && ow_lfo_dest(t2) != MD_PITCH; i++) turn(EN_K3, -1);
        for (i = 0; i < 100u && t2->p[P_LD_PIT] < 20; i++) turn(EN_K4, 1);
        okp &= ow_lfo_dest(t2) == MD_PITCH && t2->p[P_LD_PIT] >= 20;
        q = (uint32_t)t2->p[P_LD_PIT];
        turn(EN_K3, 1); okp &= t2->p[P_LD_FLT] == (int32_t)q && !t2->p[P_LD_PIT] && !t2->p[P_M2SRC];
        turn(EN_K3, 1); turn(EN_K3, 1);                    /* VOLUME, PAN: the depth goes along, one place at a time */
        okp &= ow_lfo_dest(t2) == MD_PAN && t2->p[P_M2SRC] == MS_LFO && t2->p[P_M2DST] == MD_PAN && t2->p[P_M2AMT] == (int32_t)q &&
               !t2->p[P_LD_PIT] && !t2->p[P_LD_FLT] && !t2->p[P_LD_AMP];
        (void)ow_pg_kval(2, &lb, v); okp &= str_eq(v, "PAN");
        frames(400);
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_lfo_pan");
        for (i = 0; i < 100u && t2->p[P_M2AMT]; i++) turn(EN_K4, -1);
        turn(EN_K4, -1); okp &= ow_lfo_dest(t2) == MD_PAN && t2->p[P_M2AMT] < 0;   /* (through 0: still PAN) */
        for (i = 0; i < 40u; i++) turn(EN_K3, 1);
        okp &= ow_mhas(t2, ow_lfo_dest(t2)) && ow_lfo_dest(t2) >= MD_E1;
        for (i = 0; i < 40u; i++) turn(EN_K3, -1);
        okp &= ow_lfo_dest(t2) == MD_PITCH && !t2->p[P_M2SRC] && !t2->p[P_M2DST] && !t2->p[P_M2AMT] && t2->p[P_LD_PIT] > 0;   /* (VOLUME on the way has no minus) */
        bad += check("LFO: DEST past PITCH FILTER VOLUME: PAN .. the sound's own knobs, its depth along with it (Dec 27)", okp);

        press(B_LFO); press(B_LFO); okp = op.pg == OP_NOTES && ow_pg_btn() == B_LFO;
        (void)ow_pg_kval(0, &lb, v); okp &= str_eq(v, "VELOCITY") && !t2->p[P_M1SRC];   /* unused: nothing written yet */
        (void)ow_pg_kval(1, &lb, v); okp &= str_eq(v, "FILTER");
        for (i = 0; i < 100u && t2->p[P_M1AMT] < 38; i++) turn(EN_K3, 1);
        okp &= t2->p[P_M1SRC] == MS_VEL && t2->p[P_M1DST] == MD_CUT && t2->p[P_M1AMT] >= 38;
        for (i = 0; i < 8u; i++) {
            static const uint8_t VV[8] = {52, 96, 40, 78, 120, 60, 88, 34};
            trk_note_on(t2, 50 + 3 * i, VV[i]); aframes(120); trk_note_off(t2, 50 + 3 * i); aframes(60);
        }
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_notes_vel");
        turn(EN_K4, 1); okp &= op.nrt == 1u;
        (void)ow_pg_kval(3, &lb, v); okp &= str_eq(v, "2 OF 2");
        turn(EN_K1, 1); turn(EN_K1, 1);                    /* KEY, RANDOM */
        turn(EN_K2, 1); turn(EN_K2, 1);                    /* VOLUME, PAN */
        for (i = 0; i < 100u && t2->p[P_M3AMT] < 40; i++) turn(EN_K3, 1);
        okp &= t2->p[P_M3SRC] == MS_RAND && t2->p[P_M3DST] == MD_PAN && t2->p[P_M1SRC] == MS_VEL && t2->p[P_M1DST] == MD_CUT;
        aframes(100);
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_notes_rand");
        turn(EN_K1, 1); trk_note_on(t2, 60, 100); aframes(300);
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_notes_env");
        trk_note_off(t2, 60);
        for (i = 0; i < 200u && t2->p[P_M3AMT] > -30; i++) turn(EN_K3, -1);
        aframes(100);
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_notes_env_neg");
        turn(EN_K4, -1); okp &= op.nrt == 0u;
        {   /* switched off elsewhere (the editor page), its amount left: 0 here, and a turn starts from 0 */
            int16_t k3 = t2->p[P_M1SRC], ka = t2->p[P_M1AMT];
            t2->p[P_M1SRC] = 0;
            (void)ow_pg_kval(2, &lb, v); okp &= str_eq(v, "0%");
            turn(EN_K3, 1); okp &= t2->p[P_M1SRC] == MS_VEL && t2->p[P_M1AMT] > 0 && t2->p[P_M1AMT] < 8;
            t2->p[P_M1SRC] = k3; t2->p[P_M1AMT] = ka;
        }
        {   /* a song keeps both, and another sound starts with neither */
            int16_t k12[12];
            memcpy(k12, &t2->p[P_M1SRC], sizeof k12);
            okp &= song_save_as(5u, "ROUTES") == 0;
            ow_new_seq(); ow_load_rhythm(4); okp &= !trk[1].p[P_M1SRC] && !trk[1].p[P_M1AMT];
            okp &= song_load(5u) == 0 && !memcmp(k12, &trk[1].p[P_M1SRC], sizeof k12);
            okp &= song_load(6u) == 1;                     /* (an empty slot says so) */
        }
        bad += check("NOTES (LFO's third page): FROM TO AMOUNT, two ROUTES; a song keeps them (Dec 27)", okp);

        /* PROPHET: the wheel had the LFO, DEPTH was silent; a turn takes it back from what was heard */
        ui_power_on();
        song.sel = 0; t2 = TSEL;                           /* EBM SEQ: wheel 64, speed 0 */
        okw &= t2->eng_req == ENGI_P600 && ow_lfo_open(t2) == 0;
        op.pg = 0; press(B_LFO); turn(EN_K4, 1);
        okw &= ow_lfo_open(t2) == 64 && !t2->p[P_M4AMT] && t2->p[P_LSYNC] == 6 && ow_lfo_depth(t2) > 0 && ow_lfo_depth(t2) < 8;
        for (q = 0; q < OW_NLIST && !str_eq(ENGINES[OW_LIST[q][1]]->presets[OW_LIST[q][2]].name, "DEEP SQUARE"); q++) ;
        if (q < OW_NLIST) {                                /* FILTER 63 behind the wheel: a click must not open all of it */
            apply_preset(OW_LIST[q][2]);
            okw &= t2->p[P_LD_FLT] == 63 && ow_lfo_depth(t2) == 0 && ow_lfo_dest(t2) == MD_CUT;
            turn(EN_K4, 1);
            okw &= ow_lfo_dest(t2) == MD_CUT && t2->p[P_LD_FLT] > 0 && t2->p[P_LD_FLT] < 8 && !t2->p[P_M4AMT];
        } else
            okw = 0;
        bad += check("PROPHET: DEPTH is heard: the LFO taken back from the mod wheel, from what was heard (Dec 27)", okw);

        song.sel = 3; t2 = TSEL;                           /* a kit */
        okk &= drum_track(t2) && !ow_mhas(t2, MD_PITCH) && !ow_mhas(t2, MD_CUT) && ow_lfo_dest(t2) == MD_AMP;
        op.pg = OP_NOTES; op.nrt = 0; (void)ow_pg_kval(1, &lb, v); okk &= str_eq(v, "DRIVE");
        turn(EN_K3, 30);
        for (i = 0; i < 8u; i++) { trk_note_on(t2, 36u + i % 3u, 40u + 11u * ((i * 5u) & 7u)); aframes(100); }
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_notes_drum");
        bad += check("a drum track: only what a kit has, no PITCH or FILTER (Dec 27)", okk);

        /* every place each engine offers changes its sound, from the LFO, from velocity and from the envelope (each take
         * from the same start: with no route the samples are the same) */
        {
            uint32_t sn, k, n;
            int32_t *A = mmap(0, MT_N * 8u, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0),
                    *B = mmap(0, MT_N * 8u, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
            for (e = 0; e < NENGINES; e++) {
                uint8_t o[OW_MLIST];
                uint32_t hit[3] = {0}, all[3] = {0}, tried = 0;
                for (q = 0; q < (e == ENGI_DRUM ? 3u : OW_NLIST) && tried < 5u; q++) {
                    uint32_t pr = e == ENGI_DRUM ? OW_KIT[q] : OW_LIST[q][2];
                    if (e != ENGI_DRUM && OW_LIST[q][1] != e)
                        continue;                          /* (up to five sounds: a knob may do nothing on one, SPREAD on a sine) */
                    tried++;
                    song.sel = 0;
                    if (trk[0].eng_req != e) select_engine(e);
                    apply_preset(pr);
                    mod_take(0, 0, A);
                    for (sn = 0; sn < 3u; sn++)
                        for (k = 0, n = ow_mlist(&trk[0], o, !sn); k < n && !(sn == 2u && ow_nr_nsrc(&trk[0]) < 4u); k++) {
                            double x = 0, y = 0;
                            all[sn] |= 1u << o[k];
                            if ((hit[sn] >> o[k]) & 1u) continue;
                            mod_take(1u + sn, o[k], B);
                            for (i = 0; i < 2u * MT_N; i++) { double d = (double)A[i] - B[i]; x += (double)A[i] * A[i]; y += d * d; }
                            if (x > 1e6 && y > x * 1e-4) hit[sn] |= 1u << o[k];
                        }
                }
                for (sn = 0; sn < 3u; sn++)
                    for (k = 1; k < MD_N; k++)
                        if (((all[sn] & ~hit[sn]) >> k) & 1u) {
                            printf("  (%s: %s does not move %s)\n", ENGINES[e]->name, sn == 0u ? "the LFO" : sn == 1u ? "VELOCITY" : "ENVELOPE", ow_mname(&trk[0], k));
                            okd = 0;
                        }
            }
            munmap(A, MT_N * 8u); munmap(B, MT_N * 8u);
        }
        bad += check("every DEST and TO an engine offers changes its sound: LFO, VELOCITY, ENVELOPE (Dec 27)", okd);
    }
    {   /* (Dec 26) */
        static int32_t o[2 * CTL];
        uint32_t k, b, okr = 1, okc = 1, okf = 1;
        /* another song: how the last one was played is gone; a beat's parts start in its own key, chords and time */
        for (b = 0; b < 3u; b++) {
            static const uint8_t ID[] = {P_ROOT, P_SCALE, P_QUANT, P_TRANS, P_SDIV, P_SSWING, P_SGATE, P_CHRD, P_VOIC, P_MUTE};
            ui_power_on();
            for (k = 0; k < NTRK; k++)
                for (i = 0; i < sizeof ID; i++)
                    trk[k].p[ID[i]] = (int16_t)(TP[ID[i]].def + 1);
            song.g[G_SWING] = 30;
            if (b == 2u) song_save_as(3u, "PLAYED");
            trk[0].p[P_MUTE] = 0;
            song.sel = 0; press(B_HOME); frame();
            press(B_SCL); frame();                         /* HOLD */
            key_down(white(2)); aframes(32); key_up(white(2)); aframes(32);
            okr &= ow_hold == 1u && gates() >= 1u;
            ow.mute = 4; ow.solo = 2; ow_quiet_apply(); bend_off = 1;
            if (b == 0u) ow_load_rhythm(4);
            else if (b == 1u) ow_new_seq();
            else song_load(3u);
            aframes(100);
            okr &= !ow_hold && !ow.mute && !ow.solo && !ow_quiet && !bend_off && gates() == 0u;
            for (k = 0; k < NTRK; k++)
                for (i = 0; i < sizeof ID; i++)
                    okr &= trk[k].p[ID[i]] == TP[ID[i]].def + (b == 2u ? 1 : 0);
            okr &= song.g[G_SWING] == (b == 2u ? 30 : GP[G_SWING].def);
        }
        bad += check("another song: HOLD, mutes, solos go; a beat: its own key, chords, division, swing, gate (Dec 26)", okr);

        /* PERFORM's CIRCUIT key: a tap all off, on again; held, the selected track's on all four */
        ui_power_on();
        ow_load_rhythm(4);
        trk[1].p[P_SLCR] = B_DATA; trk[1].p[P_SLDEPTH] = 90; trk[2].p[P_SLCR] = B_CLOCK;
        song.sel = 1;
        btn_down(B_HOME); frames(600);
        tap(blk(9));
        okc &= bend_off == 1u && !bend_all && bend_id(&trk[1]) == 0u && trk[1].p[P_SLCR] == B_DATA;
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_cx_off");
        key_down(blk(9)); frame(); okc &= !bend_all;
        frames(300);
        okc &= bend_all == 2u && bend_id(&trk[0]) == B_DATA && bend_id(&trk[2]) == B_DATA && bend_src(&trk[3])->p[P_SLDEPTH] == 90;
        for (k = 0; k < NTRK; k++) trk_note_on(&trk[k], 38, 100);
        for (i = 0; i < 80u; i++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
        for (k = 0; k < NTRK; k++) trk_note_off(&trk[k], 38);
        for (k = 0; k < NTRK; k++) okc &= bd[k].mode == B_DATA && (k != 3u || trk[k].p[P_SLCR] == 0);
        if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_cx_all");
        song.sel = 2; frame(); okc &= bend_all == 3u;      /* (SELECT meanwhile: that track's) */
        key_up(blk(9)); frame(); okc &= !bend_all && bend_off == 1u;
        tap(blk(9)); okc &= !bend_off;
        tap(blk(9)); okc &= bend_off;
        turn(EN_ALGO, 1); okc &= !bend_off;                /* a circuit picked: heard */
        for (k = 0; k < NTRK; k++) trk[k].p[P_SLCR] = 0;
        tap(blk(9)); okc &= !bend_off;                     /* none anywhere: nothing to switch off */
        key_down(blk(9)); frames(300); okc &= !bend_all; key_up(blk(9)); frame();
        btn_up(B_HOME); frames(32); press(B_HOME); frame();
        bad += check("PERFORM's CIRCUIT key: a tap all off / on, held the selected track's on all four (Dec 26)", okc);

        /* DRUM FX: FX again on a drum track; the reverb on the snare only; saved with the song; a mute mutes it */
        {
            double e[4][2];
            static uint8_t rec[17408];
            uint32_t n, q, m;
            ui_power_on();
            ow_load_rhythm(4);
            song.sel = 3;
            press(B_FX); okf &= op.pg == OP_FX;
            press(B_FX); okf &= op.pg == OP_DFX;
            key_down(ow_key(0, 1)); frame(); key_up(ow_key(0, 1)); frame();   /* (a key picks the drum) */
            q = 1u;                                        /* the snare's lane */
            ow_dk_sel[3] = (uint8_t)q;
            trk[3].p[P_REV] = 0;
            turn(EN_K3, -1); okf &= !ow_dfx[3][q][2];      /* TRACK: nothing under it */
            turn(EN_K3, 1); okf &= ow_dfx[3][q][2] == 1u;  /* its own: from 0 % */
            turn(EN_K3, 20);
            okf &= !ow_dfx[3][q][0] && !ow_dfx[3][q][1] && !ow_dfx[3][q][3] && ow_dfx[3][q][2] > 10u && !ow_dfx[3][0][2];
            turn(EN_K3, -127); okf &= ow_dfx[3][q][2] == 1u;   /* down: stops at 0 %, one more is TRACK */
            turn(EN_K3, -1); okf &= !ow_dfx[3][q][2];
            turn(EN_K4, 1); okf &= !ow_dfx[3][q][3];       /* no effect chosen on the track: nothing, a hint */
            ow_dfx[3][q][2] = 101;
            frames(300);
            if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_dfx");
            for (m = 0; m < 4u; m++) {                     /* own: kick, snare; none own: snare, REVERB on the track; muted */
                memset(ow_dfx, 0, sizeof ow_dfx);
                if (m != 2u) { ow_dfx[3][1][0] = ow_dfx[3][1][1] = 1; ow_dfx[3][1][2] = 101; }
                trk[3].p[P_REV] = m == 2u ? 100 : 0;
                ow.mute = m == 3u ? 8 : 0; ow_quiet_apply();
                panic_req = 15; for (i = 0; i < 800u; i++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
                trk_note_on(&trk[3], m == 0u ? 36 : 38, 120);
                e[m][0] = e[m][1] = 0;
                for (i = 0; i < 100u; i++) {
                    uint32_t j;
                    memset(&mx[1], 0, sizeof mx[1]);
                    mix_part(&trk[3], CTL, &mx[1]);
                    for (j = 0; j < CTL; j++) { e[m][0] += (double)mx[1].l[j] * mx[1].l[j]; e[m][1] += (double)mx[1].v[j] * mx[1].v[j]; }
                }
                trk_note_off(&trk[3], m == 0u ? 36 : 38);
            }
            okf &= e[0][0] > 1e6 && e[0][1] == 0.0 && e[1][1] > 1e5 && fabs(10.0 * log10(e[1][1] / e[2][1])) < 0.2 &&
                   e[3][1] < e[1][1] * 1e-4;
            if (!okf) printf("  (DRUM FX: kick %.3g/%.3g snare %.3g/%.3g track's %.3g/%.3g muted %.3g/%.3g)\n", e[0][0], e[0][1], e[1][0], e[1][1], e[2][0], e[2][1], e[3][0], e[3][1]);
            ow.mute = 0; ow_quiet_apply();
            n = ows_capture(rec, sizeof rec);
            memset(ow_dfx, 7, sizeof ow_dfx);
            okf &= n && !ows_restore(rec, n) && ow_dfx[3][1][2] == 101u && !ow_dfx[3][0][0] && !ow_dfx[0][1][0];
            ow_pg_open(OP_DFX); song.sel = 3; ow_dk_sel[3] = 1; frame();
            trk[3].p[P_ITYPE] = IT_APAN; turn(EN_K4, 1); okf &= !ow_dfx[3][1][3];   /* (AUTO-PAN: the whole track) */
            trk[3].p[P_ITYPE] = IT_HARD; turn(EN_K4, 1); turn(EN_K4, 30); okf &= ow_dfx[3][1][3] == 91u;
            frame();
            if (getenv("OW_SHOTS")) screen_save(getenv("OW_SHOTS"), "ow_dfx_ins");
            n = ows_capture(rec, sizeof rec);
            memset(ow_dfx, 7, sizeof ow_dfx);
            okf &= n && !ows_restore(rec, n) && ow_dfx[3][1][3] == 91u && ow_dfx[3][1][2] == 101u && !ow_dfx[3][0][3];
            {   /* a record of the first test build (three amounts a drum, no 0x80): read as it was */
                uint32_t at = n - 2u - DV_NLANE * DFX_N;
                okf &= rec[at] == 'F' && rec[at + 1u] == 0x88u;
                rec[at + 1u] = 8u;
                memset(rec + at + 2u, 0, DV_NLANE * 3u);
                rec[at + 2u + 3u] = rec[at + 2u + 4u] = 1; rec[at + 2u + 5u] = 77;
                memset(ow_dfx, 7, sizeof ow_dfx);
                okf &= !ows_restore(rec, at + 2u + DV_NLANE * 3u) && ow_dfx[3][1][2] == 77u && !ow_dfx[3][1][3] && !ow_dfx[3][2][0];
            }
            ow_load_rhythm(5); okf &= !ow_dfx_any(3);      /* a new kit: the track's */
            song.sel = 0; frame(); okf &= op.pg == OP_FX;  /* a synth track: its FX */
            press(B_FX); okf &= op.pg == OP_FX;
        }
        bad += check("DRUM FX: FX again, one drum's own reverb (level as the track's), mute, saved, a new kit's off (Dec 26)", okf);
    }
    {   /* (Dec 26) the track's effect drum by drum: each case from the same
         * state (a child), the track's sound kept: a drum with all of it as the track's at 100 %, one with none as with no
         * effect, both with the circuit on; and nothing lost between the two ways */
        enum { NB = 500 };
        static const struct { uint8_t note, type, mix, own, ins, bend; } C[] = {
            /* note, effect, the track's MIX, the drum's own (0 none), another drum's own, circuit */
            {38, IT_HARD, 127, 0, 0, 0}, {38, IT_HARD, 0, 128, 0, 0},          /* snare: the track's 100 % / its own */
            {36, IT_OFF, 0, 0, 0, 0},    {36, IT_HARD, 0, 0, 128, 0},          /* kick: no effect / the snare's only */
            {42, IT_OFF, 0, 0, 0, 0},    {42, IT_HARD, 127, 1, 0, 0},          /* hat: no effect / 0 % on a driven track */
            {36, IT_OFF, 0, 0, 0, B_DATA}, {36, IT_HARD, 0, 0, 128, B_DATA},   /* the kick's circuit is kept */
            {38, IT_OFF, 0, 0, 0, 0},    {38, IT_SOFT, 100, 40, 128, 0},       /* (less than the most: between) */
            {38, IT_PHASER, 127, 0, 0, 0}, {38, IT_PHASER, 0, 128, 0, 0},
        };
        int32_t *w = mmap(0, sizeof(int32_t) * NB * CTL * (sizeof C / sizeof C[0]), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
        double r[6] = {0}, e[6] = {0};
        uint32_t c, b, j, okd = 1;
        ui_power_on();
        ow_load_rhythm(4);
        for (c = 0; c < sizeof C / sizeof C[0]; c++) {
            pid_t pid;
            fflush(stdout);
            if (!(pid = fork())) {
                static int32_t o[2 * CTL];
                uint32_t l = dk_par(drum_lane(C[c].note)), other = l == 1u ? 0u : 1u;
                trk[3].p[P_ITYPE] = C[c].type; trk[3].p[P_IMIX] = C[c].mix; trk[3].p[P_IA] = 100;
                trk[3].p[P_CHOR] = trk[3].p[P_DLY] = trk[3].p[P_REV] = 0;
                trk[3].p[P_SLCR] = C[c].bend; trk[3].p[P_SLDEPTH] = 100;
                ow_dfx[3][l][3] = C[c].own;
                ow_dfx[3][other][3] = C[c].ins;
                for (b = 0; b < 100u; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
                trk_note_on(&trk[3], C[c].note, 120);
                for (b = 0; b < NB; b++) {
                    memset(&mx[1], 0, sizeof mx[1]);
                    mix_part(&trk[3], CTL, &mx[1]);
                    memcpy(w + (c * NB + b) * CTL, mx[1].l, sizeof(int32_t) * CTL);
                }
                _exit(0);
            }
            waitpid(pid, 0, 0);
        }
        for (c = 0; c < 6u; c++)
            for (b = 0; b < NB * CTL; b++) {
                double x = w[2u * c * NB * CTL + b], y = w[(2u * c + 1u) * NB * CTL + b];
                e[c] += x * x; r[c] += (x - y) * (x - y);
            }
        for (c = 0; c < 6u; c++) {
            double db = 10.0 * log10((r[c] + 1.0) / (e[c] + 1.0));
            okd &= e[c] > 1e6 && (c == 4u ? db > -40.0 && db < 3.0 : db < -60.0);
            if (getenv("OW_DFX")) printf("  (pair %u: energy %.3g, difference %.1f dB)\n", c, e[c], db);
        }
        for (j = 0, b = 0; b < NB * CTL; b++) j |= w[b] != w[8u * NB * CTL + b];
        okd &= j;                                           /* (and the effect is heard at all) */
        munmap(w, sizeof(int32_t) * NB * CTL * (sizeof C / sizeof C[0]));
        bad += check("DRUM FX: the track's effect drum by drum: all of it, none of it, the circuit kept (Dec 26)", okd);
    }
    {   /* (Dec 26: every song its own entity) every setting there is changed, the tracks' kinds too: each beat
         * then is, to the last value, the beat on an FM-1 just started; only the FM-1's own stay (TUNE, clock, MIDI IN) */
        static track_t t0[NTRK];
        int16_t g0[G_COUNT];
        uint32_t r, k, okb = 1;
        for (r = 0; r < NGRIDS; r++) {
            ui_power_on();
            ow_load_rhythm(r); frames(64); aframes(64);
            memcpy(t0, trk, sizeof t0);
            memcpy(g0, song.g, sizeof g0);
            ui_power_on();
            for (k = 0; k < NTRK; k++) {
                song.sel = (uint8_t)k;
                select_engine(k == 0u || k == 2u ? ENGI_DRUM : k == 1u ? ENGI_JUNO : ENGI_P600);
                for (i = 0; i < P_COUNT; i++)
                    trk[k].p[i] = trk[k].p[i] != TP[i].max ? TP[i].max : TP[i].min;
                trk[k].p[P_SLEN] = 256;
                for (i = 0; i < 256u; i += 4u) trk[k].step[i] = (step_t){{50, 0, 0, 0}, 1, ST_NOTE, 0, 100, 0, 0, 0};
                memset(ow_dk[k], 5, sizeof ow_dk[k]);
                memset(ow_dfx[k], 9, sizeof ow_dfx[k]);
            }
            for (i = 0; i < G_COUNT; i++)
                if (i != G_SLOT && GP[i].min != GP[i].max) song.g[i] = song.g[i] != GP[i].max ? GP[i].max : GP[i].min;
            song.octave = 2; ow.mute = 5; ow.solo = 2; ow_quiet_apply(); ow_hold = 3; bend_off = 1;
            aframes(64);
            ow_load_rhythm(r); frames(64); aframes(64);
            for (k = 0; k < NTRK; k++) {
                for (i = 0; i < P_COUNT; i++)
                    if (trk[k].p[i] != t0[k].p[i] && okb < 9u) { printf("  (beat %u track %u: %s is %d, not %d)\n", r, k + 1u, TP[i].label ? TP[i].label : "?", trk[k].p[i], t0[k].p[i]); okb = 0; }
                okb &= trk[k].eng_req == t0[k].eng_req && trk[k].preset == t0[k].preset;
                for (i = 0; i < TSTEP; i++) {               /* (an empty step's old pitches are not heard: step_clear) */
                    step_t x = trk[k].step[i], y = t0[k].step[i];
                    if (!x.n) memset(x.note, 0, sizeof x.note);
                    if (!y.n) memset(y.note, 0, sizeof y.note);
                    okb &= !memcmp(&x, &y, sizeof x);
                }
                for (i = 0; i < sizeof ow_dk[0]; i++) okb &= !((int8_t *)ow_dk[k])[i];
                okb &= !ow_dfx_any(k);
            }
            for (i = 0; i < G_COUNT; i++) {
                int own = i == G_TUNE || i == G_CLOCK || i == G_ROUTE || i == G_MIDI || i == G_SYNC || i == G_NAME || i == G_LOAD ||
                          i == G_SAVE || i == G_ENGSEL || i == G_CLRSEQ || i == G_INITSND;
                if (!own && song.g[i] != g0[i]) { printf("  (beat %u: %s is %d, not %d)\n", r, GP[i].label, song.g[i], g0[i]); okb = 0; }
            }
            okb &= song.g[G_TUNE] == GP[G_TUNE].max && !song.octave && !ow.mute && !ow.solo && !ow_hold && !bend_off && drum_track(&trk[3]);
        }
        bad += check("every beat after any song: as on an FM-1 just started: mix, EQ, effects, lengths, tracks (Dec 26)", okb);
    }
    {   /* (Dec 31) GLO > SCREEN: B & W: set with KNOB 1, every page and world in neutral greys on black, something on each;
         * OFF again: the page as it was, to the pixel. Off at power-on; the crash screen red in it */
        static uint16_t shot[240 * 240];
        uint32_t w, pg, okg = 1, okb = 1, oks = 1, okc, n = 0;
        int k;
        ui_power_on();
        ok = !ow_bw && !(ow_prefs & OWP_BW);
        press(B_GLO);
        for (pg = 0; pg < OW_GLO_N && !str_eq(OW_GLO_PAGE[pg], "SCREEN"); pg++) ;
        turn(EN_SELECT, (int32_t)pg - (int32_t)ow.glo_pg);
        ok &= ow.glo_pg == pg;
        frames(400);
        turn(EN_K1, 1); frames(400); memcpy(shot, host_screen, sizeof shot);
        ok &= ow_bw && (ow_prefs & OWP_BW);
        turn(EN_K1, -1); frames(400); turn(EN_K1, 1); frames(400);
        ok &= !memcmp(shot, host_screen, sizeof shot);
#define BW_LOOK(what) do { uint32_t q_, col_ = 0, lit_ = 0; \
            for (q_ = 0; q_ < 240u * 240u; q_++) { uint16_t c_ = swap16(host_screen[q_]); \
                col_ += (c_ >> 11) != (c_ & 31u) || (c_ >> 5 & 63u) != ((c_ & 31u) << 1 | (c_ & 31u) >> 4); lit_ += (c_ >> 11) > 20u; } \
            n++; if (col_ || lit_ < 40u) { okg = 0; printf("  (B & W, %s: %u in colour, %u bright)\n", what, (unsigned)col_, (unsigned)lit_); } } while (0)
        for (pg = 0; pg < OW_GLO_N; pg++) { turn(EN_SELECT, (int32_t)pg - (int32_t)ow.glo_pg); frames(48); BW_LOOK(OW_GLO_PAGE[pg]); }
        press(B_HOME);
        for (w = 0; w < OW_NWOFFER; w++) {
            song.g[G_WORLD] = OW_WORLDS[w]; ui.force = 1; aframes(200);
            trk_note_on(&trk[0], 45, 110); aframes(200); trk_note_off(&trk[0], 45);
            BW_LOOK("a world");
        }
        for (k = 0; k < 7; k++) {                          /* each page's own button, tapped twice (its second page) */
            static const uint8_t PB[7] = {B_SEQ, B_ENV, B_FX, B_EDIT, B_LFO, B_ARP, B_SAVE};
            press(PB[k]); aframes(100); BW_LOOK("a page");
            if (PB[k] != B_SAVE) { press(PB[k]); aframes(100); BW_LOOK("a second page"); }
            press(B_HOME); aframes(48);
        }
        ow.mute = 2; ow.solo = 1; ow_quiet_apply();
        btn_down(B_HOME); aframes(700); BW_LOOK("PERFORM"); btn_up(B_HOME); aframes(48); press(B_HOME);
        song.g[G_WORLD] = OW_WOFF; ui.force = 1; aframes(100); BW_LOOK("MUTE and SOLO, WORLD OFF");
        ow.mute = ow.solo = 0; ow_quiet_apply();
        {   /* ARRANGE: a muted track's number black in a white box, a playing one white on black */
            uint32_t x, y, wb = 0, bb = 0;
            arr_defaults();
            arr.sec[0] = (arr_sec_t){0, 1, 0, 0}; arr.row[0] = (arr_row_t){0, 2, 2u, 0}; arr.nrow = 1;
            press(B_SEQ); btn_down(B_SEQ); frames(600); btn_up(B_SEQ); frames(32);
            turn(EN_SELECT, 1); frames(32); turn(EN_SELECT, 1); aframes(100);
            oks &= ow_song_view_on() && ow.spg == 2u;
            BW_LOOK("ARRANGE");
            for (y = 0; y < 100u; y++)                     /* (the box: 13 px all white, a row's top edge) */
                for (x = 180; x < 181u; x++) {
                    uint32_t j, a1 = 1;
                    for (j = 0; j < 13u; j++) a1 &= host_screen[y * 240u + x + j] == 0xFFFFu;
                    wb += a1;
                    for (j = 0, a1 = 1; j < 13u; j++) a1 &= host_screen[y * 240u + 164u + j] == 0xFFFFu;
                    bb += a1;
                }
            oks &= wb >= bb + 2u;                          /* (both: the chosen row's frame) */
            if (!oks) printf("  (ARRANGE in B & W: page %u, box rows %u, on a playing track %u)\n", ow.spg, (unsigned)wb, (unsigned)bb);
            arr_defaults();
            ow.seq_view = 0; ow.spg = 0;
        }
        press(B_HOME); press(B_ENV); aframes(400);
        ow_prefs &= (uint8_t)~OWP_BW; aframes(400); memcpy(shot, host_screen, sizeof shot);
        for (w = 0, k = 0; w < 240u * 240u; w++) { uint16_t c = swap16(shot[w]); k += (c >> 11) > (c & 31u) + 4u; }
        okb &= !ow_bw && k > 40;                           /* (the track's amber is back) */
        ow_prefs |= OWP_BW; aframes(400);
        ow_prefs &= (uint8_t)~OWP_BW; aframes(400);
        for (w = 0, k = 0; w < 240u * 240u; w++) k += shot[w] != host_screen[w];
        okb &= !k;
        ow_prefs |= OWP_BW; aframes(100);
        ow_crash_screen();
        okc = swap16(host_screen[239u * 240u]) == UI_CRASH_BG && !ow_bw;
        ow_prefs &= (uint8_t)~OWP_BW;
        ui_power_on();
        if (!(ok && okg && okb && oks && okc)) printf("  (setting %d grey %u back %u (%d) marks %u crash %u)\n", ok, okg, okb, k, oks, okc);
        bad += check("GLO > SCREEN, B & W: every page and world white on black, OFF all as it was; the crash screen red (Dec 31)",
                     ok && okg && okb && oks && okc && n > 25u);
    }
    printf(bad ? "ow test: %d FAILED\n" : "ow test: all passed\n", bad);
    return bad ? 1 : 0;
}
