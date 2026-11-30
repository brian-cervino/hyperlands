/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): the SYNTH engine (src/sy_voice.c, the prototype's analog voice) on the Mac, through
 * hostsim.c.
 *   build/host/sy_test [DIR]     each sound: one note (A3, velocity 100, held 1.5 s, then released) into
 *                                DIR/sy_c_<n>.f32 (float32, full scale 1.0) when DIR is given.
 * Checks: it sounds, it ends after its release, no sample at full scale, no NaN-like runaway; measures the cost
 * (host instructions per sample per note; device estimate 1.7 % per 100, as the other tests): one note, and a
 * four-note chord. */
#define main hostsim_main
#include "hostsim.c"
#undef main
#ifdef __APPLE__
#include <libproc.h>
#include <sys/resource.h>
#endif

static int fails;
static uint64_t probe;                    /* instr_now()'s own cost, between two calls */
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

/* notes nn[0..k-1] on track 1's voices, held `hold` samples, then released; up to max samples into y (mono sum),
 * returns the samples rendered; *cost the instructions in sy_render */
static uint32_t play(uint32_t snd, const uint8_t *nn, uint32_t k, uint32_t hold, float *y, uint32_t max, uint64_t *cost)
{
    track_t *t = &trk[1];
    uint32_t n = 0, i, j;
    int32_t out[CTL];
    uint64_t c = 0, i0, calls = 0;
    t->p[P_E0] = (int16_t)(snd >> 1);
    t->p[P_E1] = (int16_t)(snd & 1u);       /* (odd: 2X, the prototype's rate) */
    memset(ENG_MEM(1), 0, sizeof(sy_note_t) * SY_POLY);
    for (i = 0; i < k; i++) {
        voice_t *v = &t->v[i];
        memset(v, 0, sizeof *v);
        v->note = nn[i];
        v->vel = 100;
        v->gate = v->active = 1;
        sy_note_on(t, v);
    }
    while (n < max) {
        int live = 0;
        for (j = 0; j < CTL; j++)
            out[j] = 0;
        for (i = 0; i < k; i++) {
            voice_t *v = &t->v[i];
            vmod_t m;
            if (n >= hold)
                v->gate = 0;
            if (sy_done(t, v))
                continue;
            live = 1;
            memset(&m, 0, sizeof m);
            m.pitch16 = (int32_t)v->note * 16;
            m.inc = pitch_inc(m.pitch16);
            m.amp0 = m.amp1 = 32767;
            i0 = instr_now();
            sy_render(t, v, out, CTL, &m);
            c += instr_now() - i0;
            calls++;
        }
        for (j = 0; j < CTL && n < max; j++)
            y[n++] = (float)out[j] / 32768.0f;
        if (!live)
            break;
    }
    *cost = c - calls * probe;            /* (less the counter's own cost, per call) */
    return n;
}

int main(int argc, char **argv)
{
    static float y[FS * 8];
    static const uint8_t A3[1] = {57}, CHORD[4] = {57, 60, 64, 67};
    uint32_t s, n, i;
    host_tracks_init();
    song.g[G_BPM] = 124;
    {
        uint64_t a, b, lo = ~0ull;
        for (i = 0; i < 200u; i++) {
            a = instr_now();
            b = instr_now();
            if (b - a < lo)
                lo = b - a;
        }
        probe = lo;
        printf("(the counter itself: %llu instructions a call)\n", (unsigned long long)probe);
    }
    printf("cost per note (host instructions / sample; device %% at 1.7 per 100):\n");
    for (s = 0; s < 2u * SY_NSOUND; s++) {
        uint64_t c;
        double peak = 0, e = 0, per, per4;
        uint32_t held = FS * 3u / 2u;
        n = play(s, A3, 1, held, y, FS * 8u, &c);
        per = (double)c / n;
        for (i = 0; i < n; i++) {
            double a = fabs(y[i]);
            if (a > peak)
                peak = a;
            e += y[i] * y[i];
        }
        if (argc > 1) {
            char path[512];
            FILE *f;
            snprintf(path, sizeof path, "%s/sy_c_%u.f32", argv[1], s);
            if ((f = fopen(path, "wb"))) {
                fwrite(y, 4, n, f);
                fclose(f);
            }
        }
        n = play(s, CHORD, 4, held, y, FS * 8u, &c);
        per4 = (double)c / n;
        printf("  %-14s %s one note %6.0f (~%.1f %%), a 4-note chord %6.0f (~%.1f %%); peak %.2f, %.2f s\n", SY_NAME[s >> 1],
               s & 1u ? "2x" : "1x", per,
               per * 0.017, per4, per4 * 0.017, peak, (double)n / FS);
        ck("  .. it sounds, below full scale, and ends after its release", e > 1.0 && peak < 1.0 && n < FS * 8u);
    }
    printf(fails ? "sy_test: %d FAILED\n" : "sy_test: all ok\n", fails);
    return fails ? 1 : 0;
}
