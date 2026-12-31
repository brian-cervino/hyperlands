/* every kit drum (kv_voice.c), sample for sample, as one hash each: compare before and after a change to its tables */
#define main hostsim_main
#include "hostsim.c"
#undef main
int main(void)
{
    static const uint32_t R[] = {65536u, 32768u, 131072u, 90000u}, P[] = {65536u, 32768u, 131072u, 70000u};
    static kv_voice_t v;
    static int16_t line[KV_ROOMN > 8192 ? KV_ROOMN : 8192];
    uint32_t k, d, r, p, j;
    for (k = 0; k <= KV_NKIT; k++)
        for (d = k == KV_NKIT ? 8u : 0u; d < 8u + KV_NX; d++)
            for (r = 0; r < 4; r++)
                for (p = 0; p < 4; p++) {
                    uint64_t h = 1469598103934665603ull;
                    uint32_t n = 0;
                    int32_t y[CTL];
                    kv_strike(&v, k, d, R[r]);
                    while (v.live && n < 600000u) {
                        kv_run(&v, y, CTL, P[p], line);
                        for (j = 0; j < CTL; j++)
                            h = (h ^ (uint32_t)y[j]) * 1099511628211ull;
                        n += CTL;
                    }
                    printf("%u %u %u %u %u %016llx\n", k, d, r, p, n, (unsigned long long)h);
                }
    return 0;
}
