/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK: the SK voices (src/sk_voice.c) on the Mac, through hostsim.c as drum_test.c.
 *   build/host/sk_test OUTDIR     each drum, one hit, rendered in blocks of CTL into OUTDIR/sk_c_<n>.f32 (float32,
 *                                 full scale 1.0); tools/sk_compare.py measures them against tools/sk_ref.py's.
 * It also checks: SK-ONE's black keys 1..8 (the prototype's), TUNE and DECAY move a drum, no sample at full scale, the voice ends (live 0) at its length, a retrigger renders the same, and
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
        sk_run(&v, y, CTL, 65536u, 65536u);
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

/* host instructions per sample of a kit's 8 lanes through dv_run (type: lane 0's, DV_SKTYPE(0) or DV_KVTYPE(k, 0)):
 * struck every 0.25 s, or (always) again as each ends */
static double kit_cost_of(uint32_t type0, uint32_t always)
{
    static dv_coef_t c[DV_NLANE];
    static dv_voice_t v[DV_NLANE];
    static int32_t y[CTL];
    uint32_t i, l, nb = FS * 4u / CTL;
    uint64_t i0;
    for (l = 0; l < DV_NLANE; l++) {
        dv_param_t p;
        dv_default(&p, type0 + l);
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

/* the prototype's other kits (kv_voice.c): kit k's drum d into OUTDIR/kv_c_<kit>_<d>.f32, as tools/kits_ref.py names
 * them. Checks as the SK voices': no full scale, the length, a retrigger the same */
static const char *const KV_SLUG[KV_NKIT + 1] = {"analog_80", "rhythm_78", "electro_09", "neon_84", "cold_machine",
                                                 "glitch_pop", "micro_cuts", "industrial", "acoustic", "body", "italo", "witch", "sk_one"};
static uint32_t kv_render(uint32_t kit, uint32_t drum, float *out, uint32_t max)
{
    static kv_voice_t v;
    static int16_t room[KV_ROOMN];
    int32_t y[CTL];
    uint32_t n = 0, k;
    kv_strike(&v, kit, drum, 65536u);
    while (n < max) {
        kv_run(&v, y, CTL, 65536u, room);
        for (k = 0; k < CTL && n < max; k++)
            out[n++] = (float)y[k] / 32768.0f;
        if (!v.live)
            break;
    }
    return n;
}

static void kv_all(const char *dir)
{
    static float a[FS * 4], b[FS * 4];
    uint32_t kit, d, i;
    for (kit = 0; kit <= KV_NKIT; kit++)                   /* (Hyperlands, Dec 15: drums 8.. the kit's signature hits;
                                                            * kit KV_NKIT: SK-ONE's, those only) */
        for (d = kit == KV_NKIT ? 8u : 0u; d < 8u + KV_NX; d++) {
            uint32_t n = kv_render(kit, d, a, FS * 4), m = kv_render(kit, d, b, FS * 4);
            uint32_t len = KV_DN[kv_def(kit, d)->n].n, clip = 0, same = n == m;
            for (i = 0; i < n; i++) {
                clip += a[i] >= 32767.0f / 32768.0f || a[i] <= -32767.0f / 32768.0f;
                same &= a[i] == b[i];
            }
            if (clip || !same || n > len + CTL || n < len) {
                printf("sk_test: kit %u drum %u: %u at full scale, retrigger %s, length %u of %u: FAIL\n", kit, d, clip,
                       same ? "the same" : "differs", n, len);
                fails++;
            }
            if (dir) {
                char path[512];
                FILE *f;
                if (d < 8u)
                    snprintf(path, sizeof path, "%s/kv_c_%s_%u.f32", dir, KV_SLUG[kit], d);
                else
                    snprintf(path, sizeof path, "%s/kvx_c_%s_%u.f32", dir, KV_SLUG[kit], d - 8u);
                f = fopen(path, "wb");
                if (f) {
                    fwrite(a, sizeof(float), len, f);
                    fclose(f);
                }
            }
        }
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
    {   /* the black keys 1..8 on SK-ONE: its drums in the kit's order (on their lanes); TUNE and DECAY move a drum */
        static track_t tk;
        static const uint8_t KEY[8] = {1, 3, 5, 8, 10, 13, 15, 17};   /* F# G# A# C# D# F# G# A# from F (key 0) */
        uint32_t ok = 1, b;
        int32_t st;
        tk.p[P_E0] = DK_SK1;
        for (b = 0; b < 8u; b++) {
            int32_t note = drum_keys(&tk, KEY[b]);
            uint32_t ty = drum_gm(tk.p, (uint32_t)note, &st);
            ok &= DV_IS_SK(ty) && DV_SK_DRUM[ty & 7u] == b && st == 0;
        }
        ok &= drum_keys(&tk, 0) >= 0;                    /* (key 0 a note: the track is a kit, chord.c) */
        if (!ok) {
            printf("sk_test: SK-ONE's black keys 1..8 play KICK SNARE CL HAT OP HAT CYMBAL LOW TOM HI TOM CLAVE: FAIL\n");
            fails++;
        }
    }
    {
        static sk_voice_t v;
        static int32_t y[FS];
        uint32_t n0 = 0, n1 = 0, z0 = 0, z1 = 0, i, pass;
        for (pass = 0; pass < 3u; pass++) {               /* the low tom: as designed, DECAY x0.5 rate, TUNE +12 st */
            uint32_t len = 0, zc = 0;
            sk_strike(&v, 5);
            for (i = 0; i + CTL <= FS && v.live; i += CTL)
                sk_run(&v, y + i, CTL, pass == 2u ? 131072u : 65536u, pass == 1u ? 32768u : 65536u);
            for (len = i; len && !y[len - 1]; len--)
                ;
            for (i = 1; i < 2000u; i++)
                zc += (y[i - 1] < 0) != (y[i] < 0);
            if (pass == 0u)
                n0 = len, z0 = zc;
            else if (pass == 1u)
                n1 = len;
            else
                z1 = zc;
        }
        if (n1 < n0 * 18u / 10u || z1 < z0 * 18u / 10u) {
            printf("sk_test: DECAY (x0.5: %u -> %u samples) and TUNE (+12 st: %u -> %u zero crossings): FAIL\n", n0, n1,
                   z0, z1);
            fails++;
        }
    }
    kv_all(argc > 1 ? argv[1] : 0);
    if (instr_now()) {
        double a4 = kit_cost_of(DV_SKTYPE(0), 0), aw = kit_cost_of(DV_SKTYPE(0), 1);
        uint32_t k;
        for (k = 0; k < KV_NKIT; k++) {
            uint32_t ty = DV_KVTYPE(k, 0);
            double c4 = kit_cost_of(ty, 0), cw = kit_cost_of(ty, 1);
            printf("sk_test: cost, %s: struck every 0.25 s %.0f (~%.1f %%), all 8 at once %.0f (~%.1f %%)\n",
                   KV_SLUG[k], c4, c4 * 0.017, cw, cw * 0.017);
        }
        printf("sk_test: cost, the 8 SK lanes, host instructions per sample (device estimate): struck every 0.25 s %.0f "
               "(~%.1f %%), all 8 sounding at once %.0f (~%.1f %%)\n", a4, a4 * 0.017, aw, aw * 0.017);
    }
    printf("sk_test: %s\n", fails ? "FAILED" : "all checks ok");
    return fails != 0;
}
