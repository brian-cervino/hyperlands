/* Hyperlands (Dec 21): each engine's cost per voice, host instructions per sample (the kernel's count, as regress.c),
 * for planning a voice budget in CPU cost. Native on the Mac: cc -O2 (see the end). Scratch. */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define main hostsim_main
#include "hostsim.c"
#undef main
#include <libproc.h>
#include <sys/resource.h>
static uint64_t instr_now(void)
{
    struct rusage_info_v4 ri;
    if (!proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri))
        return ri.ri_instructions;
    return 0;
}
static int32_t out[2 * CTL * 4];
static uint32_t act(void) { uint32_t p, i, n = 0; for (p = 0; p < NPART; p++) for (i = 0; i < NVOICE; i++) n += trk[p].v[i].active; return n; }
/* 1 s counted after 0.25 s: -> instructions a sample; *av the average active voices */
static double run(track_t *t, int drums, double *av)
{
    static const uint8_t KIT[8] = {36, 38, 39, 42, 46, 45, 37, 56};
    uint32_t k, nb = FS / CTL, i;
    uint64_t i0 = 0, vs = 0;
    for (k = 0; k < nb / 4u + nb; k++) {
        if (k == nb / 4u) i0 = instr_now();
        if (drums && k % 32u == 0u)
            for (i = 0; i < 4u; i++) trk_note_on(t, KIT[(k / 32u + i) % 8u], 100);
        mix_block(out, CTL);
        if (k >= nb / 4u) vs += act();
    }
    *av = (double)vs / nb;
    return (double)(instr_now() - i0) / (nb * CTL);
}
static double rest;
static void one(const char *cat, const char *name, uint32_t e, uint32_t pi, uint32_t kit)
{
    static const uint8_t CH[4] = {53, 57, 60, 64};
    track_t *t = &trk[0];
    double c, av;
    uint32_t i;
    host_tracks_init();
    host_preset(t, e, pi);
    if (kit) t->p[P_E0] = (int16_t)kit;
    t->p[P_VOICE] = V_POLY;
    t->p[P_SUS] = 127;
    t->p[P_AMODE] = 0;
    if (!ENGINES[e]->oneshot)
        for (i = 0; i < 4u; i++) trk_note_on(t, CH[i], 100);
    c = run(t, ENGINES[e]->oneshot, &av);
    printf("%-9s %-10s %-16s %6.0f a voice (%.1f voices)\n", cat, ENGINES[e]->name, name, av > 0.1 ? (c - rest) / av : 0, av);
}
int main(void)
{
    double av;
    uint32_t q, k;
    host_tracks_init();
    rest = run(&trk[0], 0, &av);
    printf("rest %.0f instructions a sample\n", rest);
    one("REF", "TINE EP?", ENGI_FM6, 0, 0);
    for (q = 0; q < OW_NLIST; q++)
        one(OW_CAT[OW_LIST[q][0]], ENGINES[OW_LIST[q][1]]->presets[OW_LIST[q][2]].name, OW_LIST[q][1], OW_LIST[q][2], 0);
    for (k = 0; k < DK_COUNT; k++)
        one("KIT", N_DRUM_KIT[k], ENGI_DRUM, 0, k);
    return 0;
}
