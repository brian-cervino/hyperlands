/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): the circuit bends (src/bend.c) on the Mac, through hostsim.c.
 *   build/host/bend_test DIR     DIR holds bend_in.f32 (tools/bend_ref.py's test loop); each bend (AMOUNT 70 %,
 *                                120 BPM) runs over it in blocks of CTL into DIR/bend_c_<mode>.f32 (float32, full
 *                                scale 1.0); tools/bend_compare.py measures them against the prototype's.
 * It also checks: CLEAN leaves the signal bit for bit, BLEED brings in the next track (and nothing when it is
 * silent), a change of bend fades (no step larger than the sound's own), and measures each bend's cost (host
 * instructions per sample; device estimate 1.7 % per 100, as the other tests) on top of the CLEAN stage. */
#define main hostsim_main
#include "hostsim.c"
#undef main
#ifdef __APPLE__
#include <libproc.h>
#include <sys/resource.h>
#endif

static int fails;
static void ck(const char *what, int ok)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}

static uint64_t instr_now(void)
{
#ifdef __APPLE__
    struct rusage_info_v4 ri;
    if (!proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri))
        return ri.ri_instructions;
#endif
    return 0;
}

static float *load(const char *path, uint32_t *n)
{
    FILE *f = fopen(path, "rb");
    float *x;
    long sz;
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    x = malloc((size_t)sz);
    *n = (uint32_t)(fread(x, 4, (size_t)sz / 4u, f));
    fclose(f);
    return x;
}

/* the bend over x (n samples, full scale 1.0) on track 0 into y; the instructions it took */
static int16_t bend_dry;                       /* FM-1 SK: P_SLRATE, the circuit's dry share (MIX = 127 - it) */
static uint64_t run_bend(uint32_t mode, const float *x, float *y, uint32_t n, int32_t amt)
{
    track_t *t = &trk[0];
    int32_t b[CTL];
    uint32_t i, k;
    uint64_t c = 0, i0;
    memset(bd, 0, sizeof bd);
    memset(bend_raw, 0, sizeof bend_raw);
    sl_lent = 0;
    song.g[G_BPM] = 120;
    song.g[G_SWING] = 0;
    t->p[P_SSWING] = 0;
    t->p[P_SLCR] = (int16_t)mode;
    t->p[P_SLDEPTH] = (int16_t)amt;
    t->p[P_SLRATE] = bend_dry;
    slicer_start();
    for (i = 0; i < n; i += CTL) {
        uint32_t m = n - i < CTL ? n - i : CTL;
        for (k = 0; k < m; k++)
            b[k] = (int32_t)lrintf(x[i + k] * 32768.0f);
        for (; k < CTL; k++)
            b[k] = 0;
        bend_block();
        i0 = instr_now();
        bend_track(t, b, 0, CTL);
        c += instr_now() - i0;
        for (k = 0; k < m; k++)
            y[i + k] = (float)b[k] / 32768.0f;
    }
    return c;
}

int main(int argc, char **argv)
{
    char path[512];
    uint32_t n, m, i;
    float *x, *y;
    uint64_t c0;
    double clean_cost;

    if (argc < 2) {
        fprintf(stderr, "usage: bend_test DIR\n");
        return 2;
    }
    snprintf(path, sizeof path, "%s/bend_in.f32", argv[1]);
    if (!(x = load(path, &n))) {
        fprintf(stderr, "bend_test: no %s (tools/bend_ref.py DIR first)\n", path);
        return 2;
    }
    y = malloc(n * sizeof *y);
    host_tracks_init();

    /* CLEAN: bit for bit (the stage passes the sound untouched) */
    c0 = run_bend(B_CLEAN, x, y, n, 89);
    clean_cost = (double)c0 / n;
    {
        uint32_t diff = 0;
        for (i = 0; i < n; i++)
            diff += (int32_t)lrintf(x[i] * 32768.0f) != (int32_t)lrintf(y[i] * 32768.0f);
        ck("CLEAN: the sound untouched, sample for sample", !diff);
    }

    /* each bend into DIR/bend_c_<mode>.f32, its cost */
    printf("cost of each bend on top of CLEAN (host instructions / sample; device %% at 1.7 per 100):\n");
    for (m = 1; m < B_COUNT; m++) {
        FILE *f;
        uint64_t c;
        double per, worst = 0;
        if (m == B_SHUF || m == B_BLEED)
            continue;
        c = run_bend(m, x, y, n, 89);
        per = (double)c / n - clean_cost;
        for (i = 0; i < n; i++)
            if (fabsf(y[i]) > worst)
                worst = fabsf(y[i]);
        printf("  %-10s %6.1f  (~%.1f %%)  peak %.2f\n", N_SLCR[m], per, per * 0.017, worst);
        ck("  .. no runaway (peak below 2.0, no NaN)", worst < 2.0 && worst == worst);
        snprintf(path, sizeof path, "%s/bend_c_%u.f32", argv[1], m);
        f = fopen(path, "wb");
        fwrite(y, 4, n, f);
        fclose(f);
        ck("  .. well within a device budget (under 150 instructions / sample: ~2.5 %)", per < 150.0);
    }

    /* BLEED: the next track (track 1) leaks into track 0, high-passed; a silent neighbour adds nothing */
    {
        track_t *t = &trk[0];
        int32_t b[CTL], r[CTL];
        uint32_t blk, k;
        double e_in = 0, e_out = 0;
        memset(bd, 0, sizeof bd);
        memset(bend_raw, 0, sizeof bend_raw);
        t->p[P_SLCR] = B_BLEED;
        t->p[P_SLDEPTH] = 127;
        for (blk = 0; blk < FS / CTL; blk++) {
            for (k = 0; k < CTL; k++) {
                uint32_t s = blk * CTL + k;
                r[k] = (int32_t)(8000.0 * sin(2 * M_PI * 3000.0 * s / FS));   /* the neighbour: a 3 kHz tone */
                b[k] = 0;                                                      /* this track: silent */
            }
            bend_block();
            bend_track(&trk[1], r, 0, CTL);      /* (track 1 with no bend: its input for the others) */
            bend_track(t, b, 0, CTL);
            if (blk > 40u)
                for (k = 0; k < CTL; k++) {
                    e_in += (double)r[k] * r[k];
                    e_out += (double)b[k] * b[k];
                }
        }
        ck("BLEED: the next track comes through (3 kHz, AMOUNT 100 %: -3 .. 0 dB)",
           e_out > e_in * 0.4 && e_out < e_in * 1.1);
        ck("BLEED: a silent track still renders while bent (bend_busy)", bend_busy(t));
        e_out = 0;
        for (blk = 0; blk < FS / 10u / CTL; blk++) {
            for (k = 0; k < CTL; k++)
                r[k] = b[k] = 0;
            bend_block();
            bend_track(&trk[1], r, 0, CTL);
            bend_track(t, b, 0, CTL);
            if (blk > 4u)
                for (k = 0; k < CTL; k++)
                    e_out += (double)b[k] * b[k];
        }
        printf("  BLEED silent: energy %.3g\n", e_out);
        ck("BLEED: a silent neighbour, silence", e_out < 1.0);
        trk[1].p[P_SLCR] = B_CLEAN;
    }

    /* a change of bend: faded out and in (10 ms), no step larger than the sound's own, on a steady 220 Hz sine */
    {
        track_t *t = &trk[0];
        int32_t b[CTL], prev = 0, jump = 0, own = 0;
        uint32_t blk, k;
        memset(bd, 0, sizeof bd);
        t->p[P_SLCR] = B_DATA;
        t->p[P_SLDEPTH] = 64;
        for (blk = 0; blk < FS / CTL; blk++) {
            if (blk == FS / CTL / 2u)
                t->p[P_SLCR] = B_HOWL;
            for (k = 0; k < CTL; k++)
                b[k] = (int32_t)(12000.0 * sin(2 * M_PI * 220.0 * (blk * CTL + k) / FS));
            bend_block();
            bend_track(t, b, 0, CTL);
            for (k = 0; k < CTL; k++) {
                int32_t d = abs(b[k] - prev);
                if (blk > 4u && blk < FS / CTL / 2u - 2u && d > own)
                    own = d;                    /* DATA's own steps */
                if (blk >= FS / CTL / 2u - 2u && blk < FS / CTL / 2u + 40u && d > jump)
                    jump = d;                   /* across the change */
                prev = b[k];
            }
        }
        printf("  change DATA -> HOWL: largest step %d (DATA's own %d)\n", jump, own);
        ck("a change of bend fades (no step larger than the sound's own)", jump <= own + 600);
    }
    /* SHUFFLE (seq.c): a beat's four steps in another order: always a permutation; at AMOUNT 100 % nearly every beat
     * moved, at 0 % none, CLEAN none; a pattern of 6 steps keeps its last beat's missing steps in place */
    {
        track_t *t = &trk[0];
        uint32_t beat, i, perm_ok = 1, moved = 0, still = 0, clean_moved = 0, tail_ok = 1;
        t->p[P_SLEN] = 16;
        t->p[P_SLCR] = B_SHUF;
        t->p[P_SLDEPTH] = 127;
        for (beat = 0; beat < 400u; beat++) {
            uint32_t seen = 0, same = 1;
            shuf_beat(t);
            for (i = 0; i < 4u; i++) {
                uint32_t j = shuf_idx(t, 4u + i);
                seen |= 1u << (j - 4u);
                same &= j == 4u + i;
            }
            perm_ok &= seen == 15u;
            moved += !same;
        }
        t->p[P_SLDEPTH] = 0;
        for (beat = 0; beat < 400u; beat++) {
            shuf_beat(t);
            for (i = 0; i < 4u; i++)
                still += shuf_idx(t, 8u + i) != 8u + i;
        }
        t->p[P_SLDEPTH] = 127;
        t->p[P_SLCR] = B_CLEAN;
        for (beat = 0; beat < 100u; beat++) {
            shuf_beat(t);
            for (i = 0; i < 4u; i++)
                clean_moved += shuf_idx(t, i) != i;
        }
        t->p[P_SLCR] = B_SHUF;
        t->p[P_SLEN] = 6;
        for (beat = 0; beat < 200u; beat++) {
            shuf_beat(t);
            for (i = 4; i < 6u; i++)
                tail_ok &= shuf_idx(t, i) < 6u;
        }
        t->p[P_SLEN] = 16;
        t->p[P_SLCR] = B_CLEAN;
        printf("  SHUFFLE at 100 %%: %u of 400 beats moved\n", moved);
        ck("SHUFFLE: every beat a permutation of its 4 steps; at 100 % most beats moved (each order but one moves)",
           perm_ok && moved > 340u);
        ck("SHUFFLE: at AMOUNT 0 and with CLEAN, the steps as written", !still && !clean_moved);
        ck("SHUFFLE: a 6-step pattern never plays past its end", tail_ok);
    }
    {   /* MIX (the dry share): 127 = the track as it came in, 63 = half way between it and the bent sound */
        float *w = malloc(n * sizeof *w), *h = malloc(n * sizeof *h);
        double e0 = 0, e1 = 0;
        bend_dry = 0;
        run_bend(B_DATA, x, w, n, 64);
        bend_dry = 127;
        run_bend(B_DATA, x, y, n, 64);
        bend_dry = 64;
        run_bend(B_DATA, x, h, n, 64);
        bend_dry = 0;
        for (i = 2000; i < n; i++) {
            double m = x[i] + (w[i] - x[i]) * (63.0 * 258.0 / 32768.0);
            e0 = fmax(e0, fabs(y[i] - x[i]));
            e1 = fmax(e1, fabs(h[i] - m));
        }
        printf("MIX: dry share 127: %.2g from the input; 64: %.2g from half way\n", e0, e1);
        ck("CIRCUIT MIX: 0 % the track dry, 50 % half way between dry and bent", e0 < 1e-4 && e1 < 2e-3);
        free(w);
        free(h);
    }
    {   /* PERFORM's loop is in the bends' buffer: turning ALGORITHM leaves it alone, and the bends start clean once it is back */
        static uint8_t was[sizeof sl_buf];
        track_t *t = &trk[0];
        int32_t b[CTL];
        uint32_t j, kept = 1, clean = 1;
        run_bend(0, x, y, CTL, 90);
        sl_lent = 1;
        memset(sl_buf, 0x35, sizeof sl_buf);
        memcpy(was, sl_buf, sizeof was);
        for (m = 1; m < B_COUNT; m++) {
            t->p[P_SLCR] = (int16_t)m;
            for (i = 0; i < 60u; i++) {
                for (j = 0; j < CTL; j++)
                    b[j] = (int32_t)((i * CTL + j) * 397u % 16384u) - 8192;
                bend_block();
                bend_track(t, b, 0, CTL);
            }
            kept &= !memcmp(sl_buf, was, sizeof was);
        }
        sl_lent = 0;
        perf_drop_slicer();
        for (i = 0; i < sizeof was; i++)
            clean &= ((uint8_t *)sl_buf)[i] != 0x35;
        ck("turning the bend while PERFORM holds a loop leaves the loop alone; the buffer is clean after", kept && clean);
    }
    free(x);
    free(y);
    printf(fails ? "bend_test: %d FAILED\n" : "bend_test: all ok\n", fails);
    return fails ? 1 : 0;
}
