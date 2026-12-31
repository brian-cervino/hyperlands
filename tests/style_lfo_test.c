/* SPDX-License-Identifier: GPL-3.0-only */
/* every place the LFO's DEST and NOTES' TO offer on a style's engines changes the sound there (core.h STYLE_LFO_TO,
 * STYLE_NO_FILTER), from the LFO, from VELOCITY and from ENVELOPE: a second of four notes, against the same second without it.
 * tests/ow_test.c does the same for Hyperlands' engines. The engines are tried side by side. */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"
#include <unistd.h>
#include <sys/wait.h>
#define NB ((uint32_t)FS / CTL)
#define N2 (2u * NB * CTL)
#define TRY 5u                                              /* sounds an engine: a knob may do nothing on one of them */
static void take(int src, uint32_t d, int32_t amt, int32_t *to)  /* src -1 plain, 0 the LFO, 1 VELOCITY, 2 ENVELOPE: in a child, so all start alike */
{
    static int32_t o[2 * CTL];
    track_t *u = &trk[0];
    int fd[2];
    uint32_t r, got = 0;
    pid_t c;
    long k;
    fflush(stdout);
    if (pipe(fd)) exit(2);
    c = fork();
    if (c) {
        close(fd[1]);
        while (got < N2 * 4u && (k = read(fd[0], (char *)to + got, N2 * 4u - got)) > 0) got += (uint32_t)k;
        close(fd[0]);
        waitpid(c, 0, 0);
        if (got != N2 * 4u) { printf("FAIL  a take stopped early\n"); exit(2); }
        return;
    }
    song.master_q12 = 4096;
    for (r = 0; r < 200u; r++) mix_block(o, CTL);
    u->p[P_LSYNC] = 0; u->p[P_LRATE] = 90; u->p[P_LFADE] = 0; u->p[P_M4AMT] = 0; u->lfo_ph = 0;
    u->p[P_LD_PIT] = u->p[P_LD_FLT] = u->p[P_LD_AMP] = u->p[P_LD_SHP] = 0;
    if (src == 0) {
        ow_lfo_to(u, d);
        u->p[ow_lfo_did(d)] = (int16_t)(d == MD_AMP ? 50 : amt);
    } else if (src > 0) {
        u->p[P_M1SRC] = src == 1 ? MS_VEL : MS_ENV;
        u->p[P_M1DST] = (int16_t)d;
        u->p[P_M1AMT] = (int16_t)amt;
    }
    for (r = 0; r < NB; r++) {
        uint32_t q = r / (NB / 4u), nt = drum_track(u) ? (q == 1u ? 38u : 36u) : 48u + 7u * q;
        if (r % (NB / 4u) == 0u) trk_note_on(u, nt, 40u + 28u * q);
        if (r % (NB / 4u) == NB / 6u) trk_note_off(u, nt);
        memset(o, 0, sizeof o);
        mix_block(o, CTL);
        for (got = 0; got < sizeof o; got += (uint32_t)k)
            if ((k = write(fd[1], (char *)o + got, sizeof o - got)) <= 0) _exit(1);
    }
    _exit(0);
}
static int engine(uint32_t e)
{
    static const char *const SN[3] = {"the LFO", "VELOCITY", "ENVELOPE"};
    static int32_t A[N2], B[N2];
    uint32_t hit[3] = {0}, all[3] = {0}, tot = 0, at = 0, q, i, k, n, sn, tried = 0, step;
    int out = 0;
    uint8_t o[OW_MLIST];
    for (q = 0; q < OW_NLIST; q++) tot += OW_LIST[q][1] == e;
    if (e == ENGI_DRUM) tot = OW_KITS;
    if (!tot) return 0;                                     /* (none of the style's sounds plays it) */
    step = (tot + TRY - 1u) / TRY;
    for (q = 0; q < (e == ENGI_DRUM ? OW_KITS : OW_NLIST); q++) {
        if ((e != ENGI_DRUM && OW_LIST[q][1] != e) || at++ % step) continue;
        song.sel = 0;
        if (trk[0].eng_req != e) select_engine(e);
        apply_preset(e == ENGI_DRUM ? OW_KIT[q] : OW_LIST[q][2]);
        tried++;
        take(-1, 0, 0, A);
        for (sn = 0; sn < 3u; sn++)
            for (k = 0, n = ow_mlist(&trk[0], o, !sn); k < n && !(sn == 2u && ow_nr_nsrc(&trk[0]) < 4u); k++) {
                int s;
                all[sn] |= 1u << o[k];
                for (s = 1; s >= -1 && !((hit[sn] >> o[k]) & 1u); s -= 2) {   /* (a knob at its end moves one way only) */
                    double x = 0, y = 0;
                    take((int)sn, o[k], 50 * s, B);
                    for (i = 0; i < N2; i++) { double d = (double)A[i] - B[i]; x += (double)A[i] * A[i]; y += d * d; }
                    if (x > 1e6 && y > x * 1e-4) hit[sn] |= 1u << o[k];
                }
            }
    }
    for (sn = 0; sn < 3u; sn++)
        for (k = 1; k < MD_N; k++)
            if (((all[sn] & ~hit[sn]) >> k) & 1u) {
                printf("FAIL  %s: %s does not move %s\n", ENGINES[e]->name, SN[sn], ow_mname(&trk[0], k));
                out = 1;
            }
    printf("  %s (%u sounds):", ENGINES[e]->name, tried);
    for (k = 1; k < MD_N; k++)
        if (((all[0] | all[1]) >> k) & 1u) printf(" %s%s", ow_mname(&trk[0], k), (all[0] >> k) & 1u ? "" : " (notes only)");
    printf("\n");
    return out;
}
int main(void)
{
    pid_t p[NENGINES];
    uint32_t e, run = 0;
    int st, bad = 0;
    ui_power_on();
    fflush(stdout);
    for (e = 0; e < NENGINES; e++) {
        if (run == 6u) { wait(&st); bad |= st; run--; }
        if (!(p[e] = fork())) { st = engine(e); fflush(stdout); _exit(st); }
        run++;
    }
    while (wait(&st) > 0) bad |= st;
    printf("style %s: every DEST and TO heard on its engines: %s\n", STYLE_NAME, bad ? "FAILED" : "ok");
    return bad != 0;
}
