/* SPDX-License-Identifier: GPL-3.0-only */
/* (Dec 23) what cut the sound: a record of the pieces of sound that came late or lost a voice, kept on the FM-1 for
 * GLO > INFO, KNOB 3 (STYLE_CUT_LOG). The CPU figure is an average of half a second; a cut is one piece of a few
 * milliseconds, so the average never said why. For every half buffer (audio.c) it takes the time of each part of the work
 * (fx.c's timers); when that half was late, or was the second in a row over the guard's line, it keeps the worst one:
 * each track, the notes' starts, the shared effects, the master, the voices, the step, the page, and how late the half
 * could begin (something else held the sound up). cl_take has no clock and no hardware in it: tests/cuts_test.c */
enum { CL_NONE, CL_CUT, CL_LATE };
enum { CL_HELD, CL_ONECORE, CL_NOTES, CL_FX, CL_OUT, CL_TRACK };        /* why: CL_TRACK + the track */
#if FM1SK_RT && !defined(CUTS_TEST)
#define CL_POOL __attribute__((section(".pool")))      /* (the main memory is nearly full) */
#else
#define CL_POOL
#endif
typedef struct {
    uint16_t pct, lag, part[NTRK], notes, fx, out;       /* tenths of a percent of the half; lag: tenths of a millisecond */
    uint8_t kind, why, step, page, cores, vc[NTRK];
} cl_rec_t;
static struct {
    uint32_t late, cut, held, gen, base, snap[4];        /* counts since power-on (KNOB 3 back: from 0) */
    cl_rec_t worst;
    uint8_t page, on;                                    /* the page on screen (the main loop's), the list open */
} cl CL_POOL;
static volatile uint32_t cl_p[NTRK] CL_POOL;   /* each track's ticks in this half, on whichever core */

/* a half: all its ticks, the ticks there are, its parts; lag: ticks from when it could have begun; kind: what it did */
static __attribute__((noinline)) void cl_take(uint32_t all, uint32_t half, const uint32_t *part, uint32_t notes, uint32_t fxt, uint32_t out,
                                              uint32_t lag, uint32_t per_ms, uint32_t kind, uint32_t cores)
{
    cl_rec_t r;
    uint32_t i, k, big = 0;
    if (kind == CL_LATE)
        cl.late++;
    else
        cl.cut++;
    r.pct = (uint16_t)((all + lag) / (half / 1000u));    /* (what held it up counts: its time was gone too) */
    r.lag = (uint16_t)(lag / (per_ms / 10u));
    for (i = 0; i < NTRK; i++) {
        r.part[i] = (uint16_t)(part[i] / (half / 1000u));
        r.vc[i] = 0;
        for (k = 0; k < NVOICE; k++)
            r.vc[i] += trk[i].v[k].active != 0;
        if (part[i] > part[big])
            big = i;
    }
    r.notes = (uint16_t)(notes / (half / 1000u));
    r.fx = (uint16_t)(fxt / (half / 1000u));
    r.out = (uint16_t)(out / (half / 1000u));
    r.kind = (uint8_t)kind;
    r.cores = (uint8_t)cores;
    r.page = cl.page;
    r.step = (uint8_t)(trk[song.sel % NTRK].seq_idx % 16u);
    r.why = kind == CL_LATE && r.lag >= 5u && all <= half ? CL_HELD : cores < 2u ? CL_ONECORE   /* (half a millisecond) */
          : r.notes > r.part[big] ? CL_NOTES : r.fx > r.part[big] ? CL_FX : r.out > r.part[big] ? CL_OUT : (uint8_t)(CL_TRACK + big);
    if (r.why == CL_HELD)
        cl.held++;
    if (r.kind > cl.worst.kind || (r.kind == cl.worst.kind && r.pct >= cl.worst.pct))
        cl.worst = r;
    cl.gen++;
}
static void cl_clear(void) { cl.late = cl.cut = cl.held = 0; memset(&cl.worst, 0, sizeof cl.worst); cl.gen++; }
#if FM1SK_RT
static const uint8_t CL_T[4] = {8, 4, 13, 22};           /* fx.c's timers: the notes, the shared effects, the master, the wait */
static __attribute__((noinline)) void cl_begin(void)     /* a half begins */
{
    uint32_t i;
    for (i = 0; i < 4u; i++)
        cl.snap[i] = prof_acc[CL_T[i]];
    for (i = 0; i < NTRK; i++)
        cl_p[i] = 0;
}
static __attribute__((noinline)) uint32_t cl_since(uint32_t i) { uint32_t a = prof_acc[CL_T[i]]; return a >= cl.snap[i] ? a - cl.snap[i] : a; }
/* the ticks from when this half could have begun to t0: the halves come at even steps, so the earliest start seen is the measure */
static __attribute__((noinline)) uint32_t cl_lag(uint32_t t0, uint32_t half)
{
    int32_t l;
    cl.base += half;
    l = (int32_t)(t0 - cl.base);
    if (l < 0 || l > (int32_t)half) {
        cl.base = t0;
        return 0;
    }
    cl.base += (uint32_t)l >> 9;                         /* (the two clocks' small difference) */
    return (uint32_t)l;
}
#endif
#ifndef CUTS_TEST
static void sound_name(const track_t *t, char *b);       /* (ui_draw.c) */
static const char *cl_why(const cl_rec_t *r, char *b, uint32_t n)   /* the cause in words */
{
    static const char *const W[CL_TRACK] = {"HELD UP", "ONE CORE ONLY", "NOTE STARTS", "SHARED FX", "MASTER"};
    if (r->why < CL_TRACK)
        str_cpy(b, W[r->why], n);
    else {
        str_cpy(b, "TRACK ", n);
        fmt_int(b + str_len(b), (int32_t)(r->why - CL_TRACK) + 1);
        str_cpy(b + str_len(b), "  ", 3);
        sound_name(&trk[(r->why - CL_TRACK) % NTRK], b + str_len(b));    /* (the sound it has now) */
    }
    return b;
}
static void cl_num(char *b, uint32_t n, const char *lb, uint32_t v)
{
    str_cpy(b + str_len(b), lb, n - str_len(b));
    fmt_int(b + str_len(b), (int32_t)v);
}
#define CL_ROWS 8u
static const char *cl_line(uint32_t i, char *b, uint32_t n)         /* row i of the list: its label; b: what it says */
{
    static const char *const LB[CL_ROWS] = {"SINCE ON", "WORST", "BECAUSE", "TRACKS", "VOICES", "SHARED", "HELD UP", "DURING"};
    const cl_rec_t *r = &cl.worst;
    uint32_t j;
    b[0] = 0;
    if (i == 0u) {
        cl_num(b, n, "", cl.cut);
        str_cpy(b + str_len(b), " CUT  ", n - str_len(b));
        cl_num(b, n, "", cl.late);
        str_cpy(b + str_len(b), " LATE", n - str_len(b));
        if (cl.held) {
            cl_num(b, n, "  ", cl.held);
            str_cpy(b + str_len(b), " HELD", n - str_len(b));
        }
        return LB[0];
    }
    if (!r->kind) {
        str_cpy(b, i == 1u ? "NONE SO FAR" : "", n);
        return i == 1u ? LB[1] : "";
    }
    switch (i) {
    case 1:
        cl_num(b, n, r->kind == CL_LATE ? "LATE  " : "CUT  ", (r->pct + 5u) / 10u);
        str_cpy(b + str_len(b), "%", n - str_len(b));
        break;
    case 2: cl_why(r, b, n); break;
    case 3: case 4:
        for (j = 0; j < NTRK; j++) {
            cl_num(b, n, j ? " " : "", j + 1u);
            cl_num(b, n, ":", i == 3u ? (r->part[j] + 5u) / 10u : r->vc[j]);
        }
        break;
    case 5:
        cl_num(b, n, "NOTE:", (r->notes + 5u) / 10u);
        cl_num(b, n, " FX:", (r->fx + 5u) / 10u);
        cl_num(b, n, " OUT:", (r->out + 5u) / 10u);
        break;
    case 6:
        cl_num(b, n, "", r->lag / 10u);
        cl_num(b, n, ".", r->lag % 10u);
        str_cpy(b + str_len(b), r->cores < 2u ? " ms  1 CORE" : " ms  2 CORES", n - str_len(b));
        break;
    default:
        str_cpy(b, cl_page_name(r->page), n);
        cl_num(b, n, "  STEP ", r->step + 1u);
    }
    return LB[i];
}
#endif
