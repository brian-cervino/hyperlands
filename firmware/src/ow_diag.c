/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 9): the CPU diagnostic. Why does the same sound cost more on some pages (fm1-sk/docs/FM-1 CPU
 * Audit.md)? GLO > INFO, KNOB 1 runs it: the selected track plays its own 4-note chord (C E G B, the same every
 * time) under six conditions, one after the other, and INFO shows each one's audio load at rest and with the chord.
 *   NORMAL   the page drawn and sent as usual
 *   NO DRAW  the main loop draws nothing (the screen keeps its last picture)
 *   NO SEND  the page drawn into its strips, none sent to the screen
 *   FLASH    nothing drawn; the main loop reads 256 KB of flash instead (the cache's contents pushed out)
 *   RAM      nothing drawn; the main loop reads 128 KB of RAM instead (the memory bus kept busy)
 *   NORMAL   again: how repeatable a reading is
 * Each condition: 1 s to settle, 1.5 s measured at rest, the chord, 0.5 s to settle, 2.5 s measured, the chord let
 * go, 1.5 s of tails. The load is the audio's own time per half buffer (audio.c, TIMER5 nested taken out), averaged
 * exactly over each window (not the meter's smoothed peak) */
#define DG_N 6u
static void ow_vc_frame(void);                         /* (Dec 21) the VOICE COST test, at the end */
static uint32_t ow_vc_busy(void);
static void ow_vc_clear(void);
#if FM1SK_RT
extern const volatile uint32_t _start[];   /* (the app's first instruction in flash, bsp/chip crt0; volatile: every read made) */
#define DG_FLASH_WORDS (256u * 1024u / 4u)
#endif
enum { DG_NORMAL, DG_NODRAW, DG_NOSEND, DG_FLASH, DG_RAM };
static const uint8_t DG_MODE[DG_N] = {DG_NORMAL, DG_NODRAW, DG_NOSEND, DG_FLASH, DG_RAM, DG_NORMAL};
static const char *const DG_NAME[5] = {"NORMAL", "NO DRAW", "NO SEND", "FLASH", "RAM"};
static const uint8_t DG_NOTE[4] = {60, 64, 67, 71};
/* the phases of one condition, their ends in ms from its start */
#define DG_REST0 1000u          /* settle */
#define DG_REST1 2500u          /* rest measured */
#define DG_ON0 3000u            /* the chord on at DG_REST1; settle */
#define DG_ON1 5500u            /* chord measured */
#define DG_END 7000u            /* the chord off at DG_ON1; tails */
static struct {
    uint8_t run;                /* 0 idle, 1 running */
    uint8_t i;                  /* the condition (0 .. DG_N - 1) */
    uint8_t ph;                 /* 0 settle, 1 rest measured, 2 settle, 3 chord measured, 4 tails */
    uint8_t done;               /* a run finished: INFO shows the table */
    uint8_t trk;                /* the track playing the chord */
    uint32_t t0;                /* this condition's start (fm1_ms) */
    uint16_t rest[DG_N], on[DG_N], mx[DG_N];   /* tenths of a percent */
    uint16_t late[DG_N];        /* missed deadlines during the condition */
    uint32_t late0;
} dg __attribute__((section(".pool")));   /* (the pool: RAM's 4 KB headroom kept) */

static void dg_take(uint32_t *sum, uint32_t *n, uint32_t *mx)   /* the audio's sums since the last take, reset */
{
#ifdef CPU_AVG
#if FM1SK_RT
    fm1_irq_off();
#endif
    *sum = ow_dg_us;
    *n = ow_dg_n;
    *mx = ow_dg_mx;
    ow_dg_us = ow_dg_n = ow_dg_mx = 0;
#if FM1SK_RT
    fm1_irq_on();
#endif
#else
    *sum = *n = *mx = 0;
#endif
}
static uint16_t dg_pct10(uint32_t us, uint32_t n)   /* the share of the time there is, in tenths of a percent */
{
    uint32_t per = HALF_FRAMES * 1000000u / FS;         /* (float: no 64-bit multiply on this chip) */
    return n ? (uint16_t)((float)us * 1000.0f / ((float)n * (float)per) + 0.5f) : 0u;
}
static void dg_notes(uint32_t on)
{
    track_t *t = &trk[dg.trk % NTRK];
    uint32_t k;
#if FM1SK_RT
    fm1_irq_off();                                      /* (key notes start in TIMER5: not mixed with them) */
#endif
    for (k = 0; k < 4u; k++) {
        if (on)
            input_on(t, DG_NOTE[k], 100u);
        else
            input_off(t, DG_NOTE[k]);
    }
#if FM1SK_RT
    fm1_irq_on();
#endif
}
static uint32_t dg_late(void)
{
#ifdef CPU_AVG
    return felucca_dbg.late;
#else
    return 0u;
#endif
}
static void ow_dg_start(void)
{
    uint32_t s, n, m;
    if (dg.run || ow_vc_busy())
        return;
    memset(&dg, 0, sizeof dg);
    ow_vc_clear();
    dg.run = 1;
    dg.trk = (uint8_t)trk_index(TSEL);
    dg.t0 = fm1_ms;
    dg.late0 = dg_late();
    dg_take(&s, &n, &m);
}
static uint32_t dg_mode(void) { return dg.run ? DG_MODE[dg.i % DG_N] : DG_NORMAL; }
/* the main loop's step, each frame: 1 = draw this frame, 0 = not (the condition's own work done instead) */
static uint32_t ow_dg_frame(void)
{
    uint32_t s, n, m, el;
    ow_vc_frame();                                      /* (Dec 21) the VOICE COST test, below */
    if (!dg.run)
        return 1;
    el = fm1_ms - dg.t0;
    if (dg.ph == 0 && el >= DG_REST0) {
        dg_take(&s, &n, &m);
        dg.ph = 1;
    } else if (dg.ph == 1 && el >= DG_REST1) {
        dg_take(&s, &n, &m);
        dg.rest[dg.i] = dg_pct10(s, n);
        dg_notes(1);
        dg.ph = 2;
    } else if (dg.ph == 2 && el >= DG_ON0) {
        dg_take(&s, &n, &m);
        dg.ph = 3;
    } else if (dg.ph == 3 && el >= DG_ON1) {
        dg_take(&s, &n, &m);
        dg.on[dg.i] = dg_pct10(s, n);
        dg.mx[dg.i] = dg_pct10(m, 1u);
        dg_notes(0);
        dg.ph = 4;
    } else if (dg.ph == 4 && el >= DG_END) {
        dg.late[dg.i] = (uint16_t)(dg_late() - dg.late0);
        dg.late0 = dg_late();
        dg.ph = 0;
        dg.t0 = fm1_ms;
        if (++dg.i >= DG_N) {
            dg.run = 0;
            dg.done = 1;
        }
#if FM1SK_RT
        ow_dg_mute = 0;
#endif
        ui.force = 1;                                   /* (the whole screen again: NO SEND left it stale) */
    }
    if (!dg.run)
        return 1;
    switch (dg_mode()) {
    case DG_NODRAW:
        return 0;
    case DG_NOSEND:
#if FM1SK_RT
        ow_dg_mute = 1;                                 /* lcd.c: lcd_blit / lcd_fill send nothing */
#endif
        return 1;
    case DG_FLASH:
    case DG_RAM: {
#if FM1SK_RT
        uint32_t t = fm1_ms, sink = 0;
        while (fm1_ms - t < 12u) {                      /* about what a frame's drawing takes */
            uint32_t a;
            if (dg_mode() == DG_FLASH) {
                for (a = 0; a < DG_FLASH_WORDS; a += 8u)   /* 256 KB of the app in flash, a cache line at a time */
                    sink += _start[a];
            } else {
                for (a = 0; a < DLY_LEN; a += 16u)      /* the delay line (128 KB), read only */
                    sink += (uint32_t)*(volatile const int16_t *)&dly_buf[a];
            }
        }
        ow_dg_sink = sink;
#endif
        return 0;
    }
    default:
        return 1;
    }
}
/* INFO's lines while a run goes or after one: "NO DRAW  13.0 > 32.4  +19.4" */
static void dg_fmt10(char *b, uint32_t v)
{
    fmt_int(b + str_len(b), (int32_t)(v / 10u));
    str_cpy(b + str_len(b), ".", 2);
    fmt_int(b + str_len(b), (int32_t)(v % 10u));
}
static void ow_dg_line(uint32_t i, char *name, char *b)   /* name: the condition; b: its numbers */
{
    str_cpy(name, DG_NAME[DG_MODE[i % DG_N]], 12);
    b[0] = 0;
    if (dg.run && i == dg.i) {
        str_cpy(b, dg.ph < 2u ? "AT REST..." : dg.ph < 4u ? "CHORD..." : "TAILS...", 16);
        return;
    }
    if (dg.run && i > dg.i)
        return;
    dg_fmt10(b, dg.rest[i]);
    str_cpy(b + str_len(b), " > ", 4);
    dg_fmt10(b, dg.on[i]);
    str_cpy(b + str_len(b), "  +", 4);
    dg_fmt10(b, dg.on[i] > dg.rest[i] ? (uint32_t)(dg.on[i] - dg.rest[i]) : 0u);
    if (dg.late[i])
        str_cpy(b + str_len(b), " L", 3);
}
static uint32_t ow_dg_sig(void)
{
    return (uint32_t)dg.run * 3u + dg.i * 17u + dg.ph * 131u + dg.done * 7u;
}

/* Hyperlands (Dec 21): the VOICE COST test (fm1-sk/docs/FM-1 Voice Budget Plan.md). GLO > INFO, KNOB 2: the selected
 * track plays each engine's heaviest library sound (Mac measure, tests/zz_cost.c) as a held 4-note chord, then seven
 * kits struck 4 lanes every ~45 ms; for each, the audio load at rest and playing (as the CPU test above) and the
 * voices sounding, -> the cost of one voice in tenths of a percent of the CPU. The sound plays dry (sends, drive,
 * insert, WIDTH, chord keys and ARP off, SUSTAIN full, POLY), so the number is the voices alone. The track's own
 * sound is put back afterwards. Per entry: 0.8 s to settle, 1 s at rest, notes, 0.5 s, 2 s measured, 0.5 s to end */
#define VC_N 14u
static const struct { uint8_t kit; const char *snd, *lb; } VC_LIST[VC_N] = {
    {0, "JUNO BASS", "JUNO"}, {0, "OBNOXIOUS", "PROPHET"}, {0, "BIG HOOK", "FMINI"}, {0, "OB SOLO", "OBERVAVE"},
    {0, "DEAD CHOIR", "MONO"}, {0, "SKYLINE", "SUPERSAW"}, {0, "TINE EP", "FM6"},
    {DK_STD + 1u, 0, "DRUM KIT"}, {DK_A80 + 1u, 0, "ANALOG 80"}, {DK_COLD + 1u, 0, "COLD MACH"}, {DK_N84 + 1u, 0, "NEON 84"},
    {DK_SK1 + 1u, 0, "SK-ONE"}, {DK_IND + 1u, 0, "INDUSTRIAL"}, {DK_ACOU + 1u, 0, "ACOUSTIC"},
};
static const uint8_t VC_KIT[8] = {36, 38, 39, 42, 46, 45, 37, 56};   /* KICK SNARE CLAP HAT, OPEN HAT TOM RIM BELL */
#define VC_REST0 800u
#define VC_REST1 1800u
#define VC_ON0 2300u
#define VC_ON1 4300u
#define VC_END 4800u
static struct {
    uint8_t run, done, i, ph, trk, keep_eng, keep_pre, hit;
    uint32_t t0, late0, vs, vn, frames;   /* frames: the last hits (fm1_ms) */
    uint16_t rest[VC_N], on[VC_N], per[VC_N], vav[VC_N];   /* tenths of a percent; per: of one voice; vav: voices x 10 */
    uint8_t late[VC_N];
    int16_t keep_p[P_COUNT];
} vc __attribute__((section(".pool")));

static uint32_t vc_voices(const track_t *t)
{
    uint32_t i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += t->v[i].active && t->v[i].stage != 4u;
    return n;
}
static void vc_silence(track_t *t)                      /* every voice of the track out (a fade over one block) */
{
    uint32_t i;
#if FM1SK_RT
    fm1_irq_off();
#endif
    for (i = 0; i < NVOICE; i++)
        if (t->v[i].active && t->v[i].stage != 4u)
            voice_kill(&t->v[i]);
#if FM1SK_RT
    fm1_irq_on();
#endif
}
static void vc_load(uint32_t i)
{
    track_t *t = &trk[vc.trk % NTRK];
    uint32_t q;
    song.sel = vc.trk;
    if (VC_LIST[i].kit) {
        if (t->eng_req != ENGI_DRUM)
            select_engine(ENGI_DRUM);
        apply_preset(0);
        t->p[P_E0] = (int16_t)(VC_LIST[i].kit - 1u);
    } else {
        for (q = 0; q < OW_NLIST; q++)
            if (str_eq(ENGINES[OW_LIST[q][1] % NENGINES]->presets[OW_LIST[q][2]].name, VC_LIST[i].snd)) {
                if (t->eng_req != OW_LIST[q][1])
                    select_engine(OW_LIST[q][1]);
                apply_preset(OW_LIST[q][2]);
                break;
            }
    }
    t->p[P_SUS] = 127;
    t->p[P_VOICE] = V_POLY;
    t->p[P_CHOR] = t->p[P_DLY] = t->p[P_REV] = t->p[P_DIST] = t->p[P_ITYPE] = t->p[P_SPRD] = 0;
    t->p[P_AMODE] = 0;
    t->p[P_CHRD] = 0;
}
static void vc_notes(uint32_t on)                       /* the synths' held chord (as the CPU test's) */
{
    track_t *t = &trk[vc.trk % NTRK];
    uint32_t k;
    if (VC_LIST[vc.i % VC_N].kit)
        return;
#if FM1SK_RT
    fm1_irq_off();
#endif
    for (k = 0; k < 4u; k++) {
        if (on)
            input_on(t, DG_NOTE[k], 100u);
        else
            input_off(t, DG_NOTE[k]);
    }
#if FM1SK_RT
    fm1_irq_on();
#endif
}
static void vc_hits(void)                               /* a kit: 4 lanes struck, the next 4 next time */
{
    track_t *t = &trk[vc.trk % NTRK];
    uint32_t k;
#if FM1SK_RT
    fm1_irq_off();
#endif
    for (k = 0; k < 4u; k++) {
        uint8_t n = VC_KIT[(vc.hit + k) % 8u];
        input_on(t, n, 100u);
        input_off(t, n);
    }
#if FM1SK_RT
    fm1_irq_on();
#endif
    vc.hit = (uint8_t)(vc.hit + 4u);
}
static void ow_vc_start(void)
{
    track_t *t = TSEL;
    uint32_t s, n, m;
    if (vc.run || dg.run)
        return;
    memset(&vc, 0, sizeof vc);
    dg.done = 0;
    vc.run = 1;
    vc.trk = (uint8_t)trk_index(t);
    vc.keep_eng = t->eng_req;
    vc.keep_pre = t->preset;
    memcpy(vc.keep_p, t->p, sizeof vc.keep_p);
    vc.t0 = fm1_ms;
    vc.late0 = dg_late();
    vc_silence(t);
    vc_load(0);
    dg_take(&s, &n, &m);
}
static void vc_restore(void)                            /* the track's own sound back */
{
    track_t *t = &trk[vc.trk % NTRK];
    song.sel = vc.trk;
    vc_silence(t);
    if (t->eng_req != vc.keep_eng)
        select_engine(vc.keep_eng);
    apply_preset(vc.keep_pre);
    memcpy(t->p, vc.keep_p, sizeof vc.keep_p);
}
static void ow_vc_frame(void)
{
    track_t *t = &trk[vc.trk % NTRK];
    uint32_t s, n, m, el;
    if (!vc.run)
        return;
    el = fm1_ms - vc.t0;
    if (VC_LIST[vc.i % VC_N].kit && (vc.ph == 2u || vc.ph == 3u) && fm1_ms - vc.frames >= 45u) {
        vc.frames = fm1_ms;                             /* (the main loop's frames vary: by the clock) */
        vc_hits();
    }
    if (vc.ph == 3u) {
        vc.vs += vc_voices(t);
        vc.vn++;
    }
    if (vc.ph == 0u && el >= VC_REST0) {
        dg_take(&s, &n, &m);
        vc.ph = 1;
    } else if (vc.ph == 1u && el >= VC_REST1) {
        dg_take(&s, &n, &m);
        vc.rest[vc.i] = dg_pct10(s, n);
        vc_notes(1);
        vc.frames = fm1_ms - 45u;
        vc.ph = 2;
    } else if (vc.ph == 2u && el >= VC_ON0) {
        dg_take(&s, &n, &m);
        vc.vs = vc.vn = 0;
        vc.ph = 3;
    } else if (vc.ph == 3u && el >= VC_ON1) {
        uint32_t d;
        dg_take(&s, &n, &m);
        vc.on[vc.i] = dg_pct10(s, n);
        vc.vav[vc.i] = (uint16_t)(vc.vn ? (vc.vs * 10u + vc.vn / 2u) / vc.vn : 0u);
        d = vc.on[vc.i] > vc.rest[vc.i] ? (uint32_t)(vc.on[vc.i] - vc.rest[vc.i]) : 0u;
        vc.per[vc.i] = (uint16_t)(vc.vav[vc.i] >= 5u ? (d * 10u + vc.vav[vc.i] / 2u) / vc.vav[vc.i] : 0u);
        vc_notes(0);
        vc_silence(t);
        vc.ph = 4;
    } else if (vc.ph == 4u && el >= VC_END) {
        vc.late[vc.i] = (uint8_t)(dg_late() - vc.late0 > 255u ? 255u : dg_late() - vc.late0);
        vc.late0 = dg_late();
        vc.ph = 0;
        vc.t0 = fm1_ms;
        if (++vc.i >= VC_N) {
            vc.run = 0;
            vc.done = 1;
            vc_restore();
        } else
            vc_load(vc.i);
        ui.force = 1;
    }
}
/* INFO's entries: "JUNO" "9.2" (L: a deadline missed) */
static void ow_vc_entry(uint32_t i, char *name, char *b)
{
    str_cpy(name, VC_LIST[i % VC_N].lb, 12);
    b[0] = 0;
    if (vc.run && i == vc.i) {
        str_cpy(b, "...", 4);
        return;
    }
    if (vc.run && i > vc.i)
        return;
    if (!vc.per[i])
        str_cpy(b, "-", 2);
    else
        dg_fmt10(b, vc.per[i]);
    if (vc.late[i])
        str_cpy(b + str_len(b), " L", 3);
}
static uint32_t ow_vc_busy(void) { return vc.run; }
static void ow_vc_clear(void) { vc.done = 0; }
static uint32_t ow_vc_sig(void) { return (uint32_t)vc.run * 5u + vc.i * 19u + vc.ph * 137u + vc.done * 11u; }
