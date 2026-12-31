/* SPDX-License-Identifier: GPL-3.0-only */
/* (Dec 23) ow_cuts.c: what the record of a cut says. Halves with a known cause go in; the cause, the worst one and
 * the counts must come out */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define CUTS_TEST 1
#define FM1SK_RT 1
#define NTRK 4u
#define NVOICE 8u
static struct { struct { uint8_t active; } v[NVOICE]; uint32_t seq_idx; } trk[NTRK];
static struct { uint8_t sel; } song;
static uint32_t prof_acc[24];
#include "../firmware/src/ow_cuts.c"
static int bad;
#define CHECK(x) do { if (!(x)) { printf("cuts_test: %s (line %d)\n", #x, __LINE__); bad++; } } while (0)
#define H 139264u
static uint32_t pc(uint32_t p) { return H / 100u * p; }
int main(void)
{
    uint32_t part[4] = {pc(10), pc(20), pc(45), pc(30)}, i;
    for (i = 0; i < 5u; i++) trk[2].v[i].active = 1;
    trk[0].seq_idx = 21;
    cl_take(pc(104), H, part, pc(12), pc(14), pc(6), 0, 24000u, CL_LATE, 2u);
    CHECK(cl.late == 1 && cl.cut == 0 && cl.worst.why == CL_TRACK + 2 && cl.worst.vc[2] == 5 && cl.worst.step == 5);
    CHECK(cl.worst.pct >= 1035 && cl.worst.pct <= 1045);
    cl_take(pc(95), H, part, pc(12), pc(14), pc(6), 0, 24000u, CL_CUT, 2u);               /* a cut is not worse than a late one */
    CHECK(cl.cut == 1 && cl.worst.kind == CL_LATE);
    cl_take(pc(70), H, part, pc(12), pc(14), pc(6), pc(40), 24000u, CL_LATE, 2u);          /* light, but it began late */
    CHECK(cl.held == 1 && cl.worst.why == CL_HELD && cl.worst.lag >= 22 && cl.worst.lag <= 24);
    cl_clear();
    CHECK(!cl.late && !cl.cut && !cl.held && !cl.worst.kind);
    cl_take(pc(120), H, part, pc(12), pc(14), pc(6), 0, 24000u, CL_LATE, 1u);
    CHECK(cl.worst.why == CL_ONECORE);
    cl_clear();
    cl_take(pc(101), H, part, pc(50), pc(14), pc(6), 0, 24000u, CL_LATE, 2u);
    CHECK(cl.worst.why == CL_NOTES);
    {   /* the halves' own clock: even steps are no lag; one begun 2 ms late is; the next is on time again; a slow drift is none */
        uint32_t t = 5000u, mx = 0;
        cl_lag(t, H);
        for (i = 0; i < 2000u; i++) { uint32_t l = cl_lag(t += H + 3u, H); mx = l > mx ? l : mx; }
        CHECK(mx < 2400u);                                                                  /* a tenth of a millisecond */
        i = cl_lag(t + H + 48000u, H);
        CHECK(i > 47000u && i < 51000u);
        CHECK(cl_lag(t + 2u * H, H) < 2400u);
        CHECK(cl_lag(t + 40u * H, H) == 0);                                                 /* (stopped a while: from anew) */
    }
    {   /* the timers handed on in the middle of a half (fx.c, twice a second): what came after counts */
        prof_acc[8] = 900; cl_begin(); prof_acc[8] = 1000; CHECK(cl_since(0) == 100);
        prof_acc[8] = 40; CHECK(cl_since(0) == 40);
    }
    printf(bad ? "cuts_test: %d wrong\n" : "cuts_test: passed\n", bad);
    return bad != 0;
}
