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
    if (dg.run)
        return;
    memset(&dg, 0, sizeof dg);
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
