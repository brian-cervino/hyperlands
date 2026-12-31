/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands: REC long-pressed, the RECORDING page (included by ow_ui.c). (Dec 27: one key wiped the whole track, a
 * bar could not be cleared, KNOB 4 did nothing, and it closed with the button) It stays open as our other long presses do; the
 * keys play notes there; KNOB 1..4 CLICK COUNT LEVEL CLEAR (OFF BAR TRACK). What CLEAR would take is red; OCT+ takes it, OCT-
 * puts it back. REC closes the page (no recording); another button closes it and does its job; PLAY plays */
#ifdef STYLE_LOOK
#define RK_ONRED lk.recon                                  /* letters on the red */
#else
#define RK_ONRED HW_BAR
#endif
enum { RK_OFF, RK_BAR, RK_TRACK };
static struct {
    uint32_t t0;                         /* REC pressed at (| 1; | 2: this press is no tap), 0 up */
    uint8_t view, pick, done;            /* the page; what KNOB 4 chose; what was just cleared (OCT- puts it back) */
    uint8_t trk, bar, can, dirty;        /* the track; the bar it is about; there is something to clear; a setting to save */
    uint16_t tail;                       /* a long, full track: its bars 5.. do not fit ui.c's undo; kept where the song
                                          * view's CLEAR SONG keeps its copy (ow_song.c), so many bytes; 0 none */
    uint32_t und;                        /* the undo copy that is this clear's (undo.t_ms) */
} rk;
static int ow_rec_on(void) { return rk.view && !UI_MENU && !ui.confirm && !name_on(); }
static int ow_rec_seq(void) { return ow_rec_on() && ow.on; }   /* (over the SEQ page: its light stays) */

static uint32_t rk_from(uint32_t w) { return w == RK_BAR ? rk.bar * 16u : 0u; }
static uint32_t rk_to(uint32_t w) { uint32_t n = ow_len(), e = rk.bar * 16u + 16u; return w == RK_BAR && e < n ? e : w == RK_BAR ? n : TSTEP; }
static int rk_in(const motion_event_t *e, uint32_t w)      /* a recorded knob move of the part w */
{
    return (uint32_t)(e->place >> 6) == trk_index(TSEL) && (e->place & 63u) >= rk_from(w) && (e->place & 63u) < rk_to(w);
}
static int rk_any(uint32_t w)                              /* the part w holds something (a note let ring into the bar too) */
{
    const track_t *t = TSEL;
    uint32_t i;
    for (i = rk_from(w); i < rk_to(w); i++)
        if (t->step[i].n || t->step[i].hit || (w == RK_BAR && t->step[i].time == ST_TIE))
            return 1;
    for (i = 0; i < motion.count; i++)
        if (rk_in(&motion.event[i], w))
            return 1;
    return 0;
}
static void rk_what(char *b, uint32_t w)                   /* "BAR 3", "TRACK 3" (b: 14) */
{
    str_cpy(b, w == RK_BAR ? "BAR " : "TRACK ", 14);
    fmt_int(b + str_len(b), w == RK_BAR ? rk.bar + 1 : song.sel + 1);
}
static void rk_bar_clear(track_t *t)
{
    uint32_t i, n = 0, f, e = rk_to(RK_BAR);
    for (i = rk_from(RK_BAR); i < e; i++)
        step_clear(&t->step[i]);
    for (; i < ow_len() && t->step[i].time == ST_TIE; i++) /* (its last note rang on: the rest of it goes too) */
        step_clear(&t->step[i]);
    f = motion_guard();
    motion_restore(t);
    for (i = 0; i < motion.count; i++)
        if (!rk_in(&motion.event[i], RK_BAR))
            motion.event[n++] = motion.event[i];
    memset(motion.event + n, 0, (MOTION_MAX - n) * sizeof motion.event[0]);
    motion.count = (uint8_t)n;
    motion_unguard(f);
}
static void rk_clear(void)
{
    track_t *t = TSEL;
    uint32_t w = rk.pick;
    if (chain_busy()) {
        ui_message("STOP TO EDIT");
        return;
    }
    if (!w || !rk_any(w))
        return;
    if (fl.st)                                             /* (a drum fill's steps: the beat's own first) */
        ow_fill_restore();
    fl.req = 0;
    ow_edit_begin(t);
    rk.tail = 0;
    if (undo.tail_n == 0xFFFFu) {
        rk.tail = (uint16_t)ow_sclr_tail(t);
        ow_sclr_len = 0;                                   /* (CLEAR SONG's copy was there) */
    }
    if (w == RK_TRACK) {
        track_defaults_steps(t);
        t->nheld = 0;                                      /* (the arpeggio's latched chord) */
        t->arp_phys = 0;
    } else {
        rk_bar_clear(t);
    }
    ow_edit_end(t);
    rk.und = undo.t_ms;
    if (drum_track(t))
        ow.sel = -1;
    rk.done = (uint8_t)w;
    rk.pick = RK_OFF;
    ui.force = 1;
}
static int rk_undo_ok(void)                                /* the undo copy is still this clear's */
{
    return undo.trk == song.sel + 1u && undo.t_ms == rk.und && (undo.what & UNDO_PAT) && undo.keep &&
           (undo.tail_n != 0xFFFFu || rk.tail);
}
static void rk_tail_gone(void) { rk.tail = 0; }            /* (CLEAR SONG's copy takes its place) */
/* (ui.c undo_tail_swap: this page's OCT-, SAVE > UNDO) the bars 5.. its undo could not keep, back into t. 1: done */
static int rk_tail_back(track_t *t)
{
    return rk.tail && undo.t_ms == rk.und && !ow_sclr_tail_back(t, rk.tail);
}
static void rk_back(void)
{
    char b[24];
    if (!rk.done || !rk_undo_ok())
        return;
    undo_swap();
    rk_what(b, rk.done);
    str_cpy(b + str_len(b), " IS BACK", 10);
    ui_message(b);
    rk.done = RK_OFF;
    ui.force = 1;
}
static void rk_close(void)
{
    rk.view = 0;
    ui.force = 1;
    if (rk.dirty) {
        rk.dirty = 0;
        settings_save();                                   /* (deferred while playing) */
    }
}
static void rk_open(void)
{
    uint32_t b = ow.on && !ow.seq_view ? ow.bar : song.playing ? TSEL->seq_idx / 16u : 0u;   /* SEQ's bar, else the one playing */
    rk.view = 1;
    rk.trk = song.sel;
    rk.bar = (uint8_t)(b < ow_nbars() ? b : 0u);
    rk.pick = rk.done = RK_OFF;
    ui.force = 1;
}
/* every pass (ui_input.c): REC, and while the page is open KNOB 1..4 and OCT. 1: REC was tapped (it records: layer_tap) */
static uint32_t ow_rec_btn(uint32_t pressed)
{
    uint32_t rb = 1u << panel.btn[B_REC], dn = 1u << panel.btn[B_OCTDN], up = 1u << panel.btn[B_OCTUP];
    uint32_t play = 1u << panel.btn[B_PLAY], down = (ui_btn & rb) != 0u, k;
    int32_t s;
    if (UI_MENU || ui.confirm || name_on()) {
        rk.t0 = down ? OW_T0() | 2u : 0u;
        if (rk.view)
            rk_close();
        return 0;
    }
    if (rk.view && (pressed & ~(play | dn | up))) {
        if (pressed & rb)
            rk.t0 = OW_T0() | 2u;                          /* (this press closed it: no tap, no hold) */
        rk_close();
    } else if (!rk.t0 && (down || (pressed & rb))) {
        rk.t0 = OW_T0();
    } else if (rk.t0 && !rk.view && (pressed & ~(play | rb))) {
        rk.t0 |= 2u;                                       /* (REC with another button: neither) */
    }
    if (down && !(rk.t0 & 2u) && !rk.view && !ow_glo_on() && !ow_save_on() && !ui.ml.on &&
        fm1_ms - (rk.t0 & ~3u) >= ow_hold_ms()) {
        rk.t0 |= 2u;
        rk_open();
    }
    if (rk.view) {
        if (song.sel != rk.trk) {                          /* another track: nothing chosen */
            rk.trk = song.sel;
            rk.pick = rk.done = RK_OFF;
            ui.force = 1;
        }
        if (rk.bar >= ow_nbars())
            rk.bar = 0;
        if (rk.done && !rk_undo_ok()) {                    /* (a sound chosen since: the undo is that one's) */
            rk.done = RK_OFF;
            ui.force = 1;
        }
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0) {
                if (k == 3u) {
                    rk.pick = (uint8_t)clamp((int32_t)rk.pick + s, RK_OFF, RK_TRACK);
                    rk.done = RK_OFF;
                } else {
                    uint32_t v = (uint32_t)clamp((int32_t)rp_get(RL_F[k]) + s, 0, 2);
                    rk.dirty |= v != rp_get(RL_F[k]);
                    rp_put(RL_F[k], v);
                }
                ui.hot_col = (uint8_t)k;
                ui.hot_t = 40;
            }
        if (pressed & up)
            rk_clear();
        else if (pressed & dn)
            rk_back();
    }
    if (down || !rk.t0)
        return 0;
    k = !(rk.t0 & 2u);
    rk.t0 = 0;
    return k;
}
static uint32_t rk_oct_leds(void)                          /* OCT+ breathes while it would clear, OCT- lit while it puts back */
{
    return (rk.done ? 1u : 0u) | (rk.pick && rk.can ? OCT_BREATH : 0u);
}

/* a button's badge and what it does, centred */
static void rk_btn(int32_t y, uint32_t kc, const char *s, uint16_t bg, uint16_t ink)
{
    int32_t tw = text_w(&AF_M, s), w = tw + 62, x = 120 - w / 2;
    cv_rrect(x, y, w, 28, 6, bg, OW_BLACK);
    cv_keycap(x + 12, y + 8, kc, ink, bg, bg);
    cv_free_text(x + 50, y + 6, &AF_M, s, ink, bg, tw + 4);
}
/* the track, a box a bar, its notes (drums: their rows) as high as they are; what would go is red */
static void rk_strip(int32_t y, int32_t h, uint16_t lit)
{
    const track_t *t = TSEL;
    uint32_t n = ow_nbars(), len = ow_len(), i, j, r, lo = 127, hi = 0, drum = (uint32_t)drum_track(t);
    int32_t gap = n > 16u ? 1 : 2, pad = n > 16u ? 0 : 2;
    for (i = 0; i < len; i++)
        for (j = 0; j < t->step[i].n && t->step[i].time == ST_NOTE; j++) {
            r = t->step[i].note[j];
            lo = r < lo ? r : lo;
            hi = r > hi ? r : hi;
        }
    if (hi < lo + 12u) {                                   /* (at least an octave: one note is not the whole height) */
        lo = lo > 6u ? lo - 6u : 0u;
        hi = lo + 14u;
    }
    for (i = 0; i < n; i++) {
        int32_t x = 8 + (int32_t)i * (224 + gap) / (int32_t)n, w = 8 + (int32_t)(i + 1u) * (224 + gap) / (int32_t)n - gap - x;
        int32_t in = w - 2 * pad;
        int go = rk.pick == RK_TRACK || (rk.pick == RK_BAR && i == rk.bar);
        uint16_t c = go ? HW_WHITE : lit;
        cv_rect(x, y, w, h, go ? ux_mix(OW_BLACK, OW_REC, 42) : OW_GR(0x0d, 0x11, 0x17));
        if (i == rk.bar)
            cv_rect(w < 5 ? x - 1 : x, y + h + 2, w < 5 ? w + 2 : w, 2, go ? OW_REC : HW_WHITE);
        for (j = 0; j < 16u && i * 16u + j < len; j++) {
            const step_t *s = &t->step[i * 16u + j];
            int32_t sx = x + pad + (int32_t)j * in / 16, sw = in / 16 + 1;
            if (drum) {
                uint32_t m = ow_lanes(s);
                for (r = 0; m; r++, m >>= 1)
                    if (m & 1u)
                        cv_rect(sx, y + h - 6 - (int32_t)(r % 8u) * 7, sw, 3, c);
            } else if (s->time == ST_NOTE && s->n) {
                int32_t e = sx + (int32_t)note_len(t, i * 16u + j) * in / 16;
                e = e > x + w ? x + w : e < sx + 1 ? sx + 1 : e;
                for (r = 0; r < s->n; r++)
                    cv_rect(sx, y + h - 5 - (int32_t)((s->note[r] - lo) * (uint32_t)(h - 10) / (hi - lo)), e - sx, 3, c);
            }
        }
    }
}
static void ow_rec_draw(void)
{
    static const char *const LB[4] = {"CLICK", "COUNT", "LEVEL", "CLEAR"};
    static const char *const PK[3] = {"OFF", "BAR", "TRACK"};
    uint32_t r, l, sig, n = ow_nbars();
    int32_t y, ch = OW_BAR_Y - HW_Y0;
    char b[28], w[14], v[4][14];
    ow_theme();                                            /* (the selected track's colour) */
    l = ow_ly_now();
    sig = rk.pick | (uint32_t)rk.done << 2 | (uint32_t)rk.bar << 4 | n << 12 | (uint32_t)song.sel << 20 | (uint32_t)ui_rec_prefs << 22;
    sig = sig * 31u + (ui.hot_t ? ui.hot_col + 1u : 0u);
    if (song.rec)                                          /* (recording: the notes as they come) */
        sig = sig * 31u + steps_sig(TSEL);
    hw_top();
    if (!ui.force && sig == ow.sig_body)
        return;
    ow.sig_body = sig;
    rk.can = (uint8_t)(rk.pick && rk_any(rk.pick));
    for (y = 0; y < ch; y += 96) {
        cv_begin(240, (uint32_t)(ch - y < 96 ? ch - y : 96), OW_BLACK);
        cv_oy = -y;
        cv_text(8, 4, &AF_S, "RECORDING", HW_DIMT);
        cv_text_r(232, 4, &AF_S, "REC DONE", HW_DIMT, OW_BLACK);
        rk_what(w, RK_TRACK);
        cv_text(8, 28, &AF_S, w, LY_LIGHT[l]);
        rk_what(w, RK_BAR);
        str_cpy(b, w, sizeof b);
        str_cpy(b + str_len(b), " OF ", 6);
        fmt_int(b + str_len(b), (int32_t)n);
        cv_text_r(232, 28, &AF_S, b, HW_WHITE, OW_BLACK);
        rk_strip(48, 60, LY_LIGHT[l]);
        if (rk.done) {
            rk_what(w, rk.done);
            str_cpy(b, w, sizeof b);
            str_cpy(b + str_len(b), " CLEARED", 10);
            ow_text_c(0, 240, 122, &AF_S, b, HW_WHITE);
            rk_btn(144, KC_OCTDN, "PUT IT BACK", T_RAISE, HW_WHITE);
        } else if (rk.pick) {
            rk_what(w, rk.pick);
            if (!rk.can) {
                str_cpy(b, w, sizeof b);
                str_cpy(b + str_len(b), " IS EMPTY", 10);
                ow_text_c(0, 240, 142, &AF_S, b, HW_DIMT);
            } else {
                ow_text_c(0, 240, 122, &AF_S, rk.pick == RK_BAR ? "THE REST OF THE TRACK STAYS" : "EVERY BAR OF THIS TRACK", HW_DIMT);
                str_cpy(b, "CLEAR ", sizeof b);
                str_cpy(b + 6, w, sizeof b - 6);
                rk_btn(144, KC_OCTUP, b, OW_REC, RK_ONRED);
            }
        } else {
            ow_text_c(0, 240, 134, &AF_S, "TO CLEAR A BAR OR THE TRACK,", HW_DIMT);
            ow_text_c(0, 240, 150, &AF_S, "TURN " CN_K "4", HW_DIMT);
        }
        cv_oy = 0;
        cv_blit(0, (uint32_t)(HW_Y0 + y));
    }
    for (r = 0; r < 4u; r++)
        str_cpy(v[r], r < 3u ? rl_name(r, rp_get(RL_F[r])) : PK[rk.pick], 14);
    ow_kbar(LB, v, 0);
    if (rk.pick) {                                         /* (CLEAR's choice: red, as what it is about) */
        cv_begin(60, 240 - OW_BAR_Y, LY_BG[l]);
        ow_text_c(0, 60, 0, &AF_S, LB[3], LY_DIM[l]);
        ow_text_c(0, 60, 11, text_w(&AF_M, v[3]) > OW_KNOB_W ? &AF_S : &AF_M, v[3], OW_REC);
        cv_blit(180, OW_BAR_Y);
    }
}
