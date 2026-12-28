/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 28): each drum of a step with its own accent, roll, chance and velocity (firmware/src/ow_dset.c), on the
 * real sources: set on the SEQ page, played by the sequencer (which drum, when, how loud), copied, undone, lengthened,
 * recorded live, saved and loaded; steps and songs of before play note for note as they did. */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
struct track;
static void on_log(void *t, unsigned note, unsigned vel);
#define SEQ_ON_LOG(t, n, v) on_log((void *)(t), n, v)
#include "ui_test.c"

typedef struct { uint8_t trk, note, vel; uint16_t step; uint32_t pos; } ev_t;
static ev_t ev[20000];
static uint32_t nev;
static void on_log(void *t, unsigned note, unsigned vel)
{
    track_t *u = t;
    if (nev < NELEM(ev))
        ev[nev++] = (ev_t){(uint8_t)(u - trk), (uint8_t)note, (uint8_t)vel, u->seq_idx, u->seq_pos};
}
static uint32_t blk(uint32_t b) { return key_at(1, b); }
static void tap(uint32_t k) { key_down(k); frame(); key_up(k); frame(); }
static void held(uint32_t k, uint32_t ms) { key_down(k); frames(ms); key_up(k); frame(); }
static void play(uint32_t steps)                         /* from the top, that many steps (120 BPM: 6000 samples each) */
{
    static int32_t o[2u * CTL];
    uint32_t b, n = steps * div_samples((uint32_t)trk[3].p[P_SDIV]) / CTL;
    nev = 0;
    seq_start();
    for (b = 0; b < n; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); if (b == 3u && !song.playing) printf("  (not playing)\n"); }
    seq_stop();
    for (b = 0; b < 8u; b++) mix_block(o, CTL);
}
static uint32_t cnt(uint32_t step, uint32_t note) { uint32_t i, n = 0; for (i = 0; i < nev; i++) n += ev[i].step == step && ev[i].note == note; return n; }
static uint32_t vel_of(uint32_t step, uint32_t note) { uint32_t i; for (i = 0; i < nev; i++) if (ev[i].step == step && ev[i].note == note) return ev[i].vel; return 0; }
static int at12(uint32_t step, uint32_t note, uint32_t k, uint32_t q)   /* its k-th falls on 12th q of the step */
{
    uint32_t i, len = step_samples(&trk[3], div_samples((uint32_t)trk[3].p[P_SDIV]), step);
    for (i = 0; i < nev; i++)
        if (ev[i].step == step && ev[i].note == note && !k--) { uint32_t p = ev[i].pos > len ? 0 : ev[i].pos; return p >= q * len / 12u && p < q * len / 12u + 2u * CTL; }
    return 0;
}
static void sel(uint32_t lane, uint32_t step)            /* the drum of lane (0..26) at step chosen: its key held */
{
    turn(EN_K2, (int32_t)(lane / 8u) - (int32_t)ow.bank);
    tap(blk(lane % 8u));
    if (!((ow_lanes(&trk[3].step[step]) >> lane) & 1u)) tap(white(step % 16u));
    else held(white(step % 16u), 500);
}
static int is(uint32_t step, uint32_t lane, uint32_t acc, uint32_t roll, uint32_t ch, uint32_t vel)
{
    ds_hit_t h;
    int ok = ow_lget(&trk[3].step[step], lane, &h) && h.acc == acc && h.roll == roll && ow_hchance(&h) == ch && h.vel == vel;
    if (!ok) printf("  (step %u lane %u: acc %u x%u %u%% vel %u)\n", step, lane, h.acc, h.roll, ow_hchance(&h), h.vel);
    return ok;
}
static uint8_t rec_a[OWS_MAX], rec_b[OWS_MAX];

int main(void)
{
    int bad = 0, ok;
    uint32_t i, k, n, m;
    track_t *t = &trk[3];
    step_t s0;
    ui_power_on();
    song.g[G_BPM] = 120;
    song.sel = 3;
    track_defaults_steps(t);
    press(B_SEQ);
    frame();
    {   /* kick, hat, snare, crash and clave on step 1: one thing set on each */
        static const uint8_t L[5] = {0, 1, 2, 11, 23};   /* KICK, CLOSED HAT, SNARE, a tom, CLAVE */
        ok = drum_track(t) && ow_seq_on();
        for (i = 0; i < 5u; i++) sel(L[i], 0);
        for (i = 0; i < 5u; i++) ok &= is(0, L[i], 0, 1, 100, 96);
        ok &= !ds_on(&t->step[0]);
        sel(1, 0); tap(blk(8)); tap(blk(8));             /* the hat x3 */
        sel(11, 0); tap(blk(9));                         /* the cymbal accented */
        sel(23, 0); tap(blk(10));                        /* the clave 75 % */
        sel(2, 0); turn(EN_K4, -6);                      /* the snare softer */
        ok &= is(0, 0, 0, 1, 100, 96) && is(0, 1, 0, 3, 100, 96) && is(0, 2, 0, 1, 100, 66) && is(0, 11, 1, 1, 100, 96) && is(0, 23, 0, 1, 75, 96);
        bad += check("ACC, RL, % and VELOCITY change the chosen drum, the step's others stay as they are", ok);
        s0 = t->step[0];
        m = 0;
        for (k = 0; k < 40u; k++) {
            play(1);
            m += cnt(0, 75);
            ok &= cnt(0, 36) == 1u && cnt(0, 42) == 3u && cnt(0, 38) == 1u && vel_of(0, 38) == 66u && vel_of(0, 36) == 96u &&
                  cnt(0, ow_lnote(11)) == 1u && vel_of(0, ow_lnote(11)) == 127u && at12(0, 42, 1, 4) && at12(0, 42, 2, 8);
        }
        ok &= m > 18u && m < 40u;
        bad += check(".. and they sound so: the hat three times in time, the accent on one, the clave now and then", ok);
        /* two rolls on one step */
        sel(0, 0); tap(blk(8));                          /* the kick x2 */
        play(1);
        ok = cnt(0, 36) == 2u && at12(0, 36, 1, 6) && cnt(0, 42) == 3u && cnt(0, 38) == 1u && !memcmp(&s0.note, &t->step[0].note, 4);
        tap(blk(8)); tap(blk(8));                        /* x4 */
        play(1);
        ok &= cnt(0, 36) == 4u && at12(0, 36, 1, 3) && at12(0, 36, 2, 6) && at12(0, 36, 3, 9) && cnt(0, 42) == 3u;
        bad += check("two drums with different rolls on one step: each its own", ok);
        /* one off, one more on */
        sel(1, 0); tap(white(0));                        /* the hat off */
        ok = !((ow_lanes(&t->step[0]) >> 1) & 1u) && is(0, 0, 0, 4, 100, 96) && is(0, 11, 1, 1, 100, 96);
        sel(1, 0);
        ok &= is(0, 1, 0, 1, 100, 96) && is(0, 23, 0, 1, 75, 96);
        bad += check("a drum taken off and put back is plain, the others keep theirs", ok);
        /* all back: nothing left of it */
        sel(0, 0); tap(blk(8)); sel(11, 0); tap(blk(9)); sel(23, 0); tap(blk(10)); tap(blk(10)); tap(blk(10)); sel(2, 0); turn(EN_K4, 6);
        ok = !ds_on(&t->step[0]) && !t->step[0].flags && t->step[0].vel == 96u;
        bad += check("set back to plain: the step is as if never changed", ok);
    }
    {   /* a drum added to a step that rolls as a whole (a song of before) does not roll */
        track_defaults_steps(t);
        t->step[4] = (step_t){{0, 0, 0, 0}, 0, ST_NOTE, 0, 100, 3, 1, 50};
        step_set_ratchet(&t->step[4], 2);
        ok = is(4, 0, 1, 2, 50, 100);
        sel(1, 4);
        ok &= is(4, 0, 1, 2, 50, 100) && is(4, 2, 0, 2, 50, 100) && is(4, 1, 0, 1, 100, 100);
        bad += check("a drum put on a step with a roll and a chance: itself plain, those as they were", ok);
        s0 = t->step[4];
        press(B_SAVE);
        frames(32);
    }
    {   /* undo, copies, length */
        press(B_SEQ);
        track_defaults_steps(t);
        t->p[P_SLEN] = 16; for (k = 0; k < NTRK; k++) trk[k].p[P_SLEN] = 16;
        ow.bar = 0;
        for (i = 0; i < 16u; i++) t->step[i] = (step_t){{49, 0, 0, 0}, 1, ST_NOTE, 0, 90, 5, 0, 0};
        sel(1, 7); tap(blk(8));
        s0 = t->step[7];
        ok = ds_on(&s0) && is(7, 1, 0, 2, 100, 90) && is(7, 0, 0, 1, 100, 90);
        tap(blk(8));
        ok &= is(7, 1, 0, 3, 100, 90);
        undo_swap();
        ok &= is(7, 1, 0, 2, 100, 90) && !memcmp(&s0, &t->step[7], sizeof s0);
        ow_lengthen(8);
        ok &= is(7 + 7 * 16, 1, 0, 2, 100, 90);
        n = ds_n;
        ds_gc();
        ok &= is(7 + 7 * 16, 1, 0, 2, 100, 90) && is(7, 0, 0, 1, 100, 90);
        for (i = 0, m = 0, k = 0; i < ds_n; i++) { k += ds_heap[m] != 0; m += 1u + 3u * ds_heap[m]; }
        ok &= k >= 1u && k <= 3u && m == ds_used;      /* (the undo's, the step's) */
        bad += check("SAVE's undo puts it back; a longer song repeats it; the clean-up keeps what is used", ok);
    }
    {   /* saved and loaded; the same song the same bytes; without the block as before */
        uint32_t la, lb;
        for (i = 0; i < 8u; i++) { uint32_t e; ow_ledit(t, 16u * i + 3u, 0, OW_DVEL, -3 * (int32_t)i); for (e = 0; e <= i % 3u; e++) ow_ledit(t, 16u * i + 5u, 9, OW_DROLL, 0); ow_ledit(t, 16u * i, 11, OW_DACC, 0); }
        ow_ledit(t, 100, 0, OW_DCHANCE, 0);
        la = ows_capture(rec_a, sizeof rec_a);
        static step_t was[TSTEP];
        static ds_step_t dw[TSTEP];
        memcpy(was, t->step, sizeof was);
        for (i = 0; i < TSTEP; i++) ds_open(&was[i], &dw[i]);
        n = ds_n;
        track_defaults_steps(t);
        ds_n = 0; ds_used = 0; memset(ds_heap, 0xEE, sizeof ds_heap);   /* (an FM-1 just started) */
        ok = la > 0u && !ows_restore(rec_a, la);
        for (i = 0; i < 128u; i++) { ds_step_t d; ds_open(&t->step[i], &d); if (memcmp(&d, &dw[i], 1u + d.n * sizeof d.h[0])) { printf("  (step %u)\n", i); ok = 0; } }
        lb = ows_capture(rec_b, sizeof rec_b);
        ok &= la == lb && !memcmp(rec_a + la / 2u, rec_b + la / 2u, la - la / 2u) && ds_n > 5u;
        bad += check("a saved song brings each drum's settings back, byte for byte the same when saved again", ok);
        /* damaged or cut anywhere: never out of its memory, never a dead step */
        for (k = 0; k < 4000u && ok; k++) {
            uint32_t at = la - 1u - (k * 7919u) % 260u, l = k % 3u ? la : la - k % 200u;
            memcpy(rec_b, rec_a, la);
            rec_b[at % la] ^= (uint8_t)(1u << k % 8u); rec_b[(at * 31u) % 200u + la - 200u] = (uint8_t)k;
            (void)ows_restore(rec_b, l);
            ok &= ds_used <= DS_HEAP && ds_n <= DS_N;
            for (i = 0, m = 0; i < ds_n; i++) { ok &= ds_heap[m] <= 4u + NLANE; m += 1u + 3u * ds_heap[m]; }
            ok &= m == ds_used;
        }
        bad += check("a damaged song never harms them", ok);
        ok = !ows_restore(rec_a, la) && is(100, 0, 0, 1, 75, 90);
        bad += check("(and the whole one still loads)", ok);
    }
    {   /* full: every drum of 200 steps different: refused with a message, nothing lost; then room again */
        track_defaults_steps(t);
        t->p[P_SLEN] = 256;
        for (i = 0; i < 256u; i++) t->step[i] = (step_t){{49, 51, 0, 0}, 2, ST_NOTE, 0, 90, 0x0F, 0, 0};
        ds_gc();
        for (i = 0, n = 0; i < 256u; i++) { ow_ledit(t, i, 0, OW_DVEL, -1 - (int32_t)(i % 80u)); if (i >= 80u) ow_ledit(t, i, 1, OW_DVEL, -1 - (int32_t)(i / 80u)); }
        for (i = 0; i < 256u; i++) { ds_hit_t h; ok = ow_lget(&t->step[i], 2, &h); if (!ok || h.vel != 90u || h.roll != 1u) break; n += ds_on(&t->step[i]); }
        ok = i == 256u && n > 100u && ds_used <= DS_HEAP;
        printf("  (%u steps of 256 all different kept, %u sets, %u bytes)\n", n, ds_n, ds_used);
        play(2);
        for (i = 0; i < 256u; i += 2u) track_defaults_steps(t);
        t->step[0] = (step_t){{0}, 0, ST_NOTE, 0, 90, 3, 0, 0};
        undo.trk = 0;
        ow_ledit(t, 0, 0, OW_DROLL, 0);
        ok &= is(0, 0, 0, 2, 100, 90) && ds_n < 20u;
        bad += check("a song past what fits says so and keeps every step; cleared, there is room again", ok);
    }
    {   /* recorded live: a loud cymbal over a kick does not accent the kick, and a roll there stays the kick's */
        track_defaults_steps(t);
        t->step[2] = (step_t){{0}, 0, ST_NOTE, 0, 80, 1, 0, 0};
        step_set_ratchet(&t->step[2], 3);
        t->seq_idx = 2; t->seq_pos = 10;
        rec_note(t, 49, 120);
        ok = is(2, 0, 0, 3, 100, 80) && vel_of(0, 0) == 0u;
        { ds_step_t d; ds_open(&t->step[2], &d); for (i = 0; i < d.n && d.h[i].note != 49u; i++) ; ok &= i < d.n && d.h[i].acc && d.h[i].roll == 1u && d.h[i].vel == 120u; }
        rec_note(t, 42, 84);
        ok &= is(2, 1, 0, 1, 100, 80);
        /* past bar 16: a note played just before its step, held: written there and still there after the step starts */
        t->step[300] = (step_t){{0}}; t->seq_idx = 299; t->seq_pos = step_samples(t, div_samples((uint32_t)t->p[P_SDIV]), 299) - 100u;
        t->p[P_SLEN] = 512;
        rec_note(t, 36, 100);
        ok &= t->step[300].hit == 1u && t->rskip_idx == 300u;
        bad += check("recorded live: its own accent and velocity; past bar 16 a note just before its step is not played twice", ok);
        t->rskip_n = 0; t->rh_n = 0;
    }
    {   /* steps of before (random ones without a set) play note for note as the code before played them: ds_open's view of
         * a plain step says the same as the step */
        uint32_t r = 1;
        ok = 1;
        for (k = 0; k < 20000u; k++) {
            step_t s = {{0}}, c;
            ds_step_t d, e;
#define RN (r = r * 1664525u + 1013904223u, r >> 16)
            s.n = (uint8_t)(RN % 5u); s.hit = (uint8_t)RN; s.acc = (uint8_t)(s.hit & RN); s.time = ST_NOTE; s.vel = (uint8_t)(RN & 127u);
            for (i = 0; i < s.n; i++) s.note[i] = (uint8_t)(OW_XNOTE[RN % NELEM(OW_XNOTE)]);
            s.flags = (uint8_t)(RN & (SF_ACCENT | SF_RATCH | SF_NUDGE)); s.probability = (uint8_t)(RN % 113u);
            if (!s.n && !s.hit) continue;
            ds_open(&s, &d);
            c = s;
            ds_n = 0; ds_used = 0;
            ok &= ds_close(&c, &d, 0);
            ds_open(&c, &e);
            for (i = 0; i < d.n; i++) { for (m = 0; m < e.n && e.h[m].note != d.h[i].note; m++) ; ok &= m < e.n && !memcmp(&d.h[i], &e.h[m], sizeof d.h[0]); }
            ok &= d.n == e.n && step_nudge(&c) == step_nudge(&s) && c.time == s.time;
            if (!ok) { printf("  (step %u)\n", k); break; }
        }
        bad += check("any step read, then written: the same drums, each the same", ok);
    }
    printf(bad ? "dset test: %d FAILED\n" : "dset test: all passed\n", bad);
    return bad ? 1 : 0;
}
