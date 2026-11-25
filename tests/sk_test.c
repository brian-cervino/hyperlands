/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK: the SK voices (src/sk_voice.c) on the Mac, through hostsim.c as drum_test.c.
 *   build/host/sk_test OUTDIR     each drum, one hit, rendered in blocks of CTL into OUTDIR/sk_c_<n>.f32 (float32,
 *                                 full scale 1.0); tools/sk_compare.py measures them against tools/sk_ref.py's.
 * It also checks: no sample at full scale, the voice ends (live 0) at its length, a retrigger renders the same, and
 * measures the cost (host instructions per sample; device estimate 1.7 % per 100, as drum_test.c): the kit's 8
 * lanes through the drum voice (dv_run) struck every 0.25 s as drum_test.c's kits, and all 8 sounding at once
 * (each struck again as it ends: the worst case). */
#define main hostsim_main
#include "hostsim.c"
#undef main
/* sk_voice.c comes with hostsim.c (drum_voice.c includes it) */
#ifdef __APPLE__
#include <libproc.h>
#include <sys/resource.h>
#endif

static int fails;

static uint32_t render(uint32_t drum, float *out, uint32_t max)
{
    static sk_voice_t v;
    int32_t y[CTL];
    uint32_t n = 0, k;
    sk_strike(&v, drum);
    while (n < max) {
        sk_run(&v, y, CTL);
        for (k = 0; k < CTL && n < max; k++)
            out[n++] = (float)y[k] / 32768.0f;
        if (!v.live)
            break;
    }
    return n;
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

/* host instructions per sample of the 8 SK lanes through dv_run: struck every 0.25 s, or (always) again as each ends */
static double kit_cost(uint32_t always)
{
    static dv_coef_t c[DV_NLANE];
    static dv_voice_t v[DV_NLANE];
    static int32_t y[CTL];
    uint32_t i, l, nb = FS * 4u / CTL;
    uint64_t i0;
    for (l = 0; l < DV_NLANE; l++) {
        dv_param_t p;
        dv_default(&p, DV_SKTYPE(l));
        dv_setup(&c[l], &p);
        dv_init(&v[l], c[l].type);
    }
    i0 = instr_now();
    for (i = 0; i < nb; i++)
        for (l = 0; l < DV_NLANE; l++) {
            if (always ? !v[l].live : i % (FS / 4u / CTL) == 0)
                dv_trigger(&v[l]);
            dv_run(&c[l], &v[l], 0, y, CTL);
            __asm__ volatile("" : : "r"(y) : "memory");
        }
    return (double)(instr_now() - i0) / (nb * CTL);
}

int main(int argc, char **argv)
{
    static float a[FS], b[FS];
    uint32_t d, i;
    for (d = 0; d < SK_NDRUM; d++) {
        uint32_t n = render(d, a, FS), m = render(d, b, FS), len = SK_DRUM[d].n, clip = 0, same = n == m;
        for (i = 0; i < n; i++) {
            clip += a[i] >= 32767.0f / 32768.0f || a[i] <= -32767.0f / 32768.0f;
            same &= a[i] == b[i];
        }
        for (i = len; i < n; i++)
            same &= a[i] == 0.0f;
        if (clip || !same || n > len + CTL) {
            printf("sk_test: drum %u: %u samples at full scale, retrigger %s, length %u of %u: FAIL\n", d, clip,
                   same ? "the same" : "differs", n, len);
            fails++;
        }
        if (argc > 1) {
            char path[512];
            FILE *f;
            snprintf(path, sizeof path, "%s/sk_c_%u.f32", argv[1], d);
            f = fopen(path, "wb");
            if (f) {
                fwrite(a, sizeof(float), len, f);
                fclose(f);
            }
        }
    }
    if (instr_now()) {
        double a4 = kit_cost(0), aw = kit_cost(1);
        printf("sk_test: cost, the 8 SK lanes, host instructions per sample (device estimate): struck every 0.25 s %.0f "
               "(~%.1f %%), all 8 sounding at once %.0f (~%.1f %%)\n", a4, a4 * 0.017, aw, aw * 0.017);
    }
    printf("sk_test: %s\n", fails ? "FAILED" : "all checks ok");
    return fails != 0;
}
