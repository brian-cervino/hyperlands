/* SPDX-License-Identifier: GPL-3.0-only */
/* Two devices playing together (Dec 30): one sends the clock (CLK OUT), one follows it (CLOCK IN: TRS). The real sources
 * twice, one after the other: the first writes down every byte it sends and when, the second gets them at that time. What
 * is checked: they play the same beats at the same time, and with LINK on both a set's songs change together
 * (firmware/src/ow_link.c), also when the one that follows is slow, lacks a song or holds changes that are not saved.
 * The sound is made in pieces of 5.8 ms, as on the device, and a byte takes 1 ms. */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
struct track;
static void on_log(void *t, unsigned note, unsigned vel);
#define SEQ_ON_LOG(t, n, v) on_log((void *)(t), n, v)
#include "ui_test.c"
#include <sys/mman.h>
#include <sys/wait.h>
typedef struct { uint32_t at, v; } lev_t;
typedef struct { lev_t sent[40000], note[4000]; uint32_t ns, nn, slot, playing, clock, kept, missing, saved, lo, hi, turns, late; } side_t;
static side_t *L, *F, *me;                               /* the leader, the follower */
static uint32_t now;
static void on_log(void *t, unsigned note, unsigned vel) { if (me && (track_t *)t == &trk[0]) me->note[me->nn++] = (lev_t){now, note}; }
enum { LEAD, FOLLOW };
typedef struct { uint32_t bpm, link, secs, slow, lacks, edit, manual, to, own, usb; } run_t;                    /* (to: the leader's tempo from 5 s on; own: CLOCK IN INT; usb: by a computer between them, CLOCK IN USB) */
static const uint8_t SLOTS[3] = {0, 1, 3};               /* (a hole: the next SAVED song) */
static void side(int role, const run_t *r)
{
    static int32_t o[2u * CTL];
    uint32_t i, k, b, w, ei = 0, base, half = 256u / CTL, win = 0, win0 = 0;
    me = 0;
    ui_power_on();
    usb.config = 1;
    for (k = 0; k < 3u; k++) {                           /* three songs of two bars, a note a beat, each its own note */
        if (role == FOLLOW && r->lacks == k + 1u)
            continue;
        memset(trk[0].step, 0, sizeof trk[0].step);
        trk[0].p[P_SLEN] = 64;
        for (i = 0; i < 32u; i += 4u) { uint8_t n[1] = {(uint8_t)(48u + 12u * k)}; put_step(&trk[0], i, 1, n, 0, 0); }
        song.g[G_BPM] = (int16_t)(role == LEAD ? r->bpm + 7u * k : 100u);
        song.g[G_CLOCK] = 0;
        arr_defaults();
        arr.sec[0] = (arr_sec_t){0, 2, 1, 0};
        arr.row[0] = (arr_row_t){0, 1, 0, 0};
        arr.nrow = 1;
        arr.end = r->link && k < 2u ? ARR_NEXT : r->secs == 7u || r->link ? ARR_STOP : ARR_TOP;
        song_save_as(SLOTS[k], "S");
    }
    song_load(0);
    if (role == FOLLOW && !r->own) song.g[G_CLOCK] = r->usb ? 1 : 2;
    if (role == FOLLOW) song.g[G_BPM] = 68;
    if (!r->link) proj_kept_now();
    ow_prefs = (uint8_t)((ow_prefs & ~0x27u) | 2u | (role == LEAD ? 1u : 0u) | (r->link ? 0x20u : 0u));
    frame(); frame();
    if (role == FOLLOW) { if (r->edit) trk[1].p[P_PAN] ^= 1; }
    for (i = 0; i < 64u; i++) mix_block(o, CTL);
    mo_r = mo_w;
    lk_out = 0;
    now = 0; base = fm1_ms; me = role == LEAD ? L : F;
    if (role == LEAD) transport_req = 1;
    for (w = 0; now < r->secs * FS; w++) {
        uint32_t t = now;
        fm1_ms = base + (uint32_t)((uint64_t)now * 1000u / FS);
        while (role == FOLLOW && ei < L->ns && L->sent[ei].at + FS / 1000u <= now) {
            uint32_t p = L->sent[ei++].v;
            if (r->usb) { midi_in_event(p); continue; }   /* (as it comes, whole) */
            um_byte(p >> 8 & 0xFFu);
            if ((p & 15u) == 2u) um_byte(p >> 16 & 0xFFu);
        }
        for (b = 0; b < half; b++) { mix_block(o, CTL); now += CTL; }
        while (mo_r != mo_w) {
            uint32_t p = midi_out_q[mo_r++ % MQ];
            if (role == LEAD && ((p & 15u) == 15u || (p & 15u) == 2u)) me->sent[me->ns++] = (lev_t){t, p};
        }
        if (r->manual && role == LEAD && now / FS >= r->manual && proj_cur_slot() == 0u) { song_load(3); transport_req = 1; ow_next_ms = 0; }
        if (r->to && role == LEAD && now / FS >= 5u) song.g[G_BPM] = (int16_t)r->to;
        if (role == FOLLOW) {                            /* the tempo on the screen, from 5 s on, in the first 5 s before a change */
            uint32_t v = (uint32_t)song.g[G_BPM], s = now / FS;
            if (s >= 5u && !r->to) { if (!me->lo || v < me->lo) me->lo = v; if (v > me->hi) me->hi = v; me->turns += s > 5u && v != win0; }
            if (r->to && s >= 5u && v != r->to) me->late = (now - 5u * FS) / (FS / 1000u);
            win0 = v;
        }
        if (++win >= (role == FOLLOW ? r->slow : 3u)) { uint32_t ms = fm1_ms; win = 0; frame(); fm1_ms = ms; if (msg_is("NO SONG U02")) me->missing = 1; if (msg_is("SAVE THIS SONG FIRST")) me->saved = 1; }
    }
    me->slot = proj_cur_slot(); me->playing = song.playing; me->clock = song.g[G_CLOCK]; me->kept = proj_changed();
}
static void go(const run_t *r)
{
    int role;
    memset(L, 0, sizeof *L); memset(F, 0, sizeof *F);
    fflush(stdout);
    for (role = LEAD; role <= FOLLOW; role++) {
        pid_t c = fork();
        int st = 0;
        if (!c) { freopen("/dev/null", "w", stdout); side(role, r); _exit(0); }
        waitpid(c, &st, 0);
        if (st) { printf("  (side %d: status %d)\n", role, st); exit(1); }
    }
}
/* the follower's notes against the leader's, one by one: how many are the same note within ms (worst: the largest) */
static uint32_t together(double ms, double *worst, uint32_t skip)
{
    uint32_t i, n = 0;
    *worst = 0;
    for (i = 0; i < L->nn && i < F->nn; i++) {
        double d = ((double)F->note[i].at - (double)L->note[i].at) * 1000.0 / FS;
        if (d < 0) d = -d;
        if (i >= skip && d > *worst) *worst = d;
        n += L->note[i].v == F->note[i].v && (d <= ms || i < skip);
    }
    return n;
}
static uint32_t songs_told(void) { uint32_t i, n = 0; for (i = 0; i < L->ns; i++) n += (L->sent[i].v & 15u) == 2u; return n; }
int main(void)
{
    static const uint32_t BPM[4] = {72, 90, 120, 174};
    int bad = 0, ok = 1;
    uint32_t i, n;
    double w, ww = 0;
    char b[160];
    L = mmap(0, sizeof *L, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    F = mmap(0, sizeof *F, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    for (i = 0; i < 4u; i++) {
        run_t r = {BPM[i], 0, 7, 3, 0, 0, 0};
        go(&r);
        n = together(13, &w, 0);
        if (w > ww) ww = w;
        if (n != 8u || L->nn != 8u || F->nn != 8u || songs_told()) { printf("  (%u BPM: %u of %u, %u notes, %.1f ms)\n", BPM[i], n, L->nn, F->nn, w); ok = 0; }
    }
    snprintf(b, sizeof b, "clock out and in: both play every beat together, 72 to 174 BPM (%.1f ms at most), no song told with LINK off", ww);
    bad += check(b, ok);
    { uint32_t T[40];
      ok = 1;
      for (i = 0; i < 40u; i++) { T[i] = 41u + 5u * i; run_t r = {T[i], 0, 15, 3, 0, 0, 0}; go(&r); if (F->lo != T[i] || F->hi != T[i]) { printf("  (%u BPM shows %u to %u, %u changes)\n", T[i], F->lo, F->hi, F->turns); ok = 0; } }
      bad += check("the one that follows shows the leader's tempo, steady", ok);
      { static const uint32_t A[7][2] = {{120, 148}, {148, 149}, {120, 119}, {174, 90}, {90, 96}, {60, 61}, {220, 218}};
        ok = 1; n = 0;
        for (i = 0; i < 7u; i++) { run_t r = {A[i][0], 0, 15, 3, 0, 0, 0, A[i][1]}; go(&r); if (F->late > n) n = F->late; if (F->late > 6000u) { printf("  (%u to %u: right after %u ms)\n", A[i][0], A[i][1], F->late); ok = 0; } }
        snprintf(b, sizeof b, ".. and a tempo turned there, by 1 or by many (right after %.1f s at most)", n / 1000.0); bad += check(b, ok); }
      { run_t r = {148, 0, 8, 3, 0, 0, 0, 0, 1}; go(&r); bad += check(".. with CLOCK IN at INT it keeps its own", F->lo == 68u && F->hi == 68u && !F->playing); } }
    { run_t r = {120, 1, 14, 3, 0, 0, 0}; go(&r); n = together(13, &w, 0);
      ok = n == 24u && L->nn == 24u && F->nn == 24u && F->slot == 3u && L->slot == 3u && !F->playing && F->clock == 2u && songs_told() == 2u;
      if (!ok) printf("  (%u of %u / %u, %.1f ms, slot %u, clock %u, told %u)\n", n, L->nn, F->nn, w, F->slot, F->clock, songs_told());
      snprintf(b, sizeof b, "LINK: a set of three songs changes together (%.1f ms at most), CLOCK IN stays, the hole passed over", w); bad += check(b, ok); }
    { run_t r = {120, 0, 7, 3, 0, 0, 0, 0, 0, 1}; go(&r); n = together(13, &w, 0);   /* (LINK's song number is not taken over USB: chip/usb.c midi_in_event) */
      ok = n == 8u && F->nn == 8u && F->clock == 1u;
      if (!ok) printf("  (USB: %u of %u / %u, %.1f ms)\n", n, L->nn, F->nn, w);
      bad += check("the clock over USB, through a computer between the two: every beat together", ok); }
    { run_t r = {120, 1, 14, 80, 0, 0, 0}; go(&r); n = together(13, &w, 0);   /* (a pass of the main loop every 460 ms) */
      { uint32_t late = 0, same = 0; for (i = 0; i < L->nn && i < F->nn; i++) { same += L->note[i].v == F->note[i].v; late += ((double)F->note[i].at - L->note[i].at) * 1000.0 / FS > 13; }
        ok = same == 24u && F->nn == 24u && late <= 2u && F->slot == 3u;
        if (!ok) printf("  (slow: %u the same, %u late, slot %u)\n", same, late, F->slot); } bad += check("LINK: one that loads slowly joins in where the other one is", ok); }
    { run_t r = {120, 1, 14, 3, 2, 0, 0}; go(&r);
      ok = F->nn == 16u && F->missing && F->slot == 3u && F->note[8].v == 72u && L->note[16].v == 72u && F->note[8].at + FS / 50u > L->note[16].at && F->note[8].at < L->note[16].at + FS / 50u;
      if (!ok) printf("  (lacks: %u notes, missing %u slot %u)\n", F->nn, F->missing, F->slot); bad += check("LINK: a song that isn't there: silent and says so, back with the next one", ok); }
    { run_t r = {120, 1, 14, 3, 0, 1, 0}; go(&r);
      ok = F->nn == 8u && F->saved && F->slot == 0u && F->kept && !F->playing;
      if (!ok) printf("  (edited: %u notes, said %u slot %u changed %u)\n", F->nn, F->saved, F->slot, F->kept); bad += check("LINK: changes not saved are never lost: silent and says so", ok); }
    { run_t r = {120, 1, 9, 3, 0, 0, 2}; go(&r);
      for (n = 0, i = F->nn > 8u ? F->nn - 8u : 0; i < F->nn; i++) n += F->note[i].v == 72u;
      ok = n == 8u && F->slot == 3u && L->slot == 3u;
      if (!ok) printf("  (by hand: %u, slot %u)\n", n, F->slot); bad += check("LINK: a song picked by hand while it plays: the other one goes along", ok); }
    printf(bad ? "%d FAILED\n" : "link: all ok\n", bad);
    return bad != 0;
}
