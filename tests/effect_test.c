/* SPDX-License-Identifier: GPL-3.0-only */
/* A style's effect pack against the slot's rules (src/effect_slot.h), on the Mac, through hostsim.c. It uses
 * only the pack's ce_ names, so it runs for any style. A 220 Hz tone, steady and struck, goes through each effect. */
#define main hostsim_main
#include "hostsim.c"
#undef main
#include <math.h>
#define AMP 60000.0                             /* full scale: 131072 */
#define SEC(s) ((uint32_t)((s) * FS / CTL))     /* blocks in s seconds */
static int fails;
static track_t *t;
static int32_t b[CTL], in[CTL];
static double ph;

static void ck(const char *what, int ok)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}
static void block(double amp)                   /* a block of the tone (0: silence) through the track's effect */
{
    uint32_t i;
    for (i = 0; i < CTL; i++, ph += 6.283185307 * 220.0 / FS)
        b[i] = amp > 0 ? (int32_t)lrint(amp * sin(ph)) : 0;
    memcpy(in, b, sizeof b);
    ce_block();
    ce_track(t, b, 0, CTL);
}
static void blocks(double amp, uint32_t n) { while (n--) block(amp); }
static int same(void) { return !memcmp(b, in, sizeof b); }

static void effect(uint32_t m)
{
    char what[128];
    double jump = 0, peak = 0, change = 0;
    uint32_t i, j, end;
    int32_t last;
    int amt, left = 0, always;
    t->p[P_SLCR] = 0;
    blocks(AMP, SEC(.1));
    last = b[CTL - 1];
    t->p[P_SLDEPTH] = 100;
    t->p[P_SLCR] = (int16_t)m;                  /* it comes in: no step the tone itself does not make */
    for (i = 0; i < 2u; i++) {
        block(AMP);
        for (j = 0; j < CTL; j++) {
            jump = fmax(jump, fabs((double)b[j] - last));
            last = b[j];
        }
    }
    for (amt = 0; amt <= 127; amt += 127) {     /* struck, at both ends of AMOUNT: in range, and it does something */
        t->p[P_SLDEPTH] = (int16_t)amt;
        for (i = 0; i < SEC(3); i++) {
            block(i % SEC(.25) < SEC(.05) ? AMP : 0);
            for (j = 0; j < CTL; j++) {
                peak = fmax(peak, fabs((double)b[j]));
                change += fabs((double)b[j] - in[j]);
            }
        }
    }
    for (end = 0; end < SEC(6) && ce_busy(t); end++)   /* the sound stops: the track may rest again, and is silent */
        block(0);
    always = end == SEC(6) && change == 0;      /* (an effect that listens to another track, as BLEED, never rests) */
    for (i = 0; i < SEC(.2); i++) {
        block(0);
        for (j = 0; j < CTL; j++)
            left |= b[j] != 0;
    }
    snprintf(what, sizeof what, "%-9s in without a click (%.0f), peak %.2f, %s", N_SLCR[m], jump, peak / 131072.0,
             always ? "listens to another track: always on" : end < SEC(6) ? "rests after the sound" : "NEVER RESTS");
    ck(what, jump < AMP / 10 && peak < 262144 && !left && (always || (end < SEC(6) && change > 0)));
    t->p[P_SLCR] = 0;
    blocks(AMP, SEC(.1));
    block(AMP);
    if (!same())
        ck("  .. and CLEAN after it: the sound bit for bit", 0);
}

int main(void)
{
    uint32_t m, i, j, seen = 0;
    int ok = 1;
    int16_t buf[NTRK][64];
    host_tracks_init();
    t = &trk[0];
    song.g[G_BPM] = 120;
    ce_start();
    ce_drop();
    t->p[P_SLCR] = t->p[P_SLRATE] = 0;
    for (i = 0; i < SEC(.3); i++) {
        block(AMP);
        ok &= same();
    }
    ck("CLEAN: the sound bit for bit, and at rest", ok && !ce_busy(t));
    for (m = 1; m < CE_COUNT; m++)
        if (m != CE_SHUFFLE)                    /* (the sequencer's: seq.c) */
            effect(m);
    for (i = 0; i < SEC(2.1); i++) {
        ce_idle(t, CTL);
        seen |= 1u << (ce_step(0) & 31u);
    }
    ck("the 16ths run on while the track rests: all 16", seen == 0xFFFFu);
    for (m = 1; m < CE_COUNT && (m == CE_SHUFFLE); m++)
        ;
    if (m < CE_COUNT) {                         /* PERFORM's key for the effect (voice.c bend_off, bend_all) */
        int32_t moved[2] = {0, 0};
        t->p[P_SLCR] = (int16_t)m;
        t->p[P_SLDEPTH] = 127;
        blocks(AMP, SEC(.1));
        bend_off = 1;
        blocks(AMP, SEC(.1));
        for (ok = 1, i = 0; i < SEC(.3); i++) {
            block(AMP);
            ok &= same();
        }
        ck("PERFORM's key, all off: the sound bit for bit, the setting kept", ok && t->p[P_SLCR] == (int16_t)m);
        bend_off = 0;
        t->p[P_SLCR] = 0;
        t->p[P_SLDEPTH] = 0;
        blocks(AMP, SEC(.1));
        trk[1].p[P_SLCR] = (int16_t)m;
        trk[1].p[P_SLDEPTH] = 127;
        trk[1].p[P_SLRATE] = 0;
        for (j = 0; j < 2u; j++) {              /* held: track 2's effect on this one; let go: its own (none) */
            bend_all = (uint8_t)(j ? 0 : 2);
            blocks(AMP, SEC(.1));
            for (i = 0; i < SEC(.5); i++) {
                block(i % SEC(.25) < SEC(.05) ? AMP : 0);
                moved[j] |= !same();
            }
        }
        ck("PERFORM's key held: another track's effect on this one, gone when let go", moved[0] && !moved[1]);
        trk[1].p[P_SLCR] = 0;
        blocks(AMP, SEC(.1));
    }
    sl_lent = 1;                                /* PERFORM's loop has the buffer */
    ce_drop();
    for (i = 0; i < NTRK; i++)
        memset(buf[i], 0x35 + (int)i, sizeof buf[i]), memcpy(sl_buf[i], buf[i], sizeof buf[i]);
    for (ok = 1, m = 1; m < CE_COUNT; m++) {
        t->p[P_SLCR] = (int16_t)m;
        blocks(AMP, SEC(.1));
        ok &= !memcmp(sl_buf[0], buf[0], sizeof buf[0]);
        t->p[P_SLCR] = 0;
        blocks(AMP, SEC(.05));
    }
    ck("PERFORM has the buffer: no effect writes into it", ok);
    sl_lent = 0;
    ce_drop();
    ce_reset(0);
    printf("effect pack (%u effects): %s\n", (unsigned)CE_COUNT, fails ? "FAILED" : "all rules kept");
    return fails != 0;
}
