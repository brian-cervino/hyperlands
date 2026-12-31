/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 27, reports of two heavy drum tracks with their effects up): two drum tracks and two synths, every effect
 * on, with a thread as the second core (tests/c1_host.h) and one track or two on it: bit for bit what one core renders. Built with the
 * library's own code (FM1SK_UI), as the FM-1's build. Until 1.1.2 the tracks shared the kits' echo line and the signature
 * hits' kit. With -fsanitize=thread: nothing two tracks share is touched by both cores at once
 *   drum2_test [first scene [scenes]]      (a scene from 100 on: engine q - 100 on all four tracks) */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#include "c1_host.h"
#define main hostsim_main
#include "hostsim.c"
#undef main
static uint32_t rs;
static uint32_t rnd(uint32_t n) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs >> 4) % n; }
static uint64_t scene(uint32_t q, int dual, const char *mask)
{
    static const uint8_t N[12] = {36, 38, 54, 39, 46, 70, 75, 76, 67, 63, 40, 49};
    static int32_t o[8 * CTL];
    uint64_t h = 0xCBF29CE484222325ull;
    uint32_t k, j, i;
    rs = q * 2654435761u + 99u;
    c1h_off = !dual;
    setenv("C1_MASK", mask, 1);
    host_tracks_init();
    for (j = 0; j < NTRK; j++) {
        track_t *t = &trk[j];
        if (q >= 100u) {                                        /* (Dec 28) one engine on all four: its own sounds */
            uint32_t n = rnd(OW_NLIST), g = 0;
            while (OW_LIST[n][1] != q - 100u && g++ < OW_NLIST)
                n = (n + 1u) % OW_NLIST;
            if (OW_LIST[n][1] != q - 100u)
                exit(3);                                        /* (no sound in the bank uses it) */
            host_preset(t, OW_LIST[n][1], OW_LIST[n][2]);
        } else if (j < 2u) {
            host_preset(t, ENGI_DRUM, 4u + (q < 13u ? (j ? rnd(13) : q) : rnd(13)));   /* (every kit, then any two) */
            if (q < 13u && q % 2u)
                t->p[P_E0] = trk[0].p[P_E0];                    /* (the same kit twice) */
        } else {
            uint32_t n = rnd(OW_NLIST);
            host_preset(t, OW_LIST[n][1], OW_LIST[n][2]);
        }
        t->p[P_AMODE] = 0;
        t->p[P_CHOR] = (int16_t)rnd(128); t->p[P_DLY] = (int16_t)rnd(128); t->p[P_REV] = (int16_t)rnd(128);
        t->p[P_ITYPE] = (int16_t)rnd(IT_N); t->p[P_IMIX] = 90; t->p[P_IA] = (int16_t)rnd(128);
        t->p[P_SLCR] = (int16_t)rnd(17); t->p[P_SLDEPTH] = 80;
        t->p[P_EQL] = (int16_t)rnd(4); t->p[P_SPRD] = (int16_t)rnd(128); t->p[P_DIST] = (int16_t)(rnd(2) * 60);
        for (i = 0; i < 8u; i++)
            for (k = 0; k < 4u; k++)
                ow_dfx[j][i][k] = (uint8_t)rnd(129);
    }
    for (k = 0; k < 3u * FS / CTL; k++) {
        if (k % 160u == 0u)
            for (j = 0; j < 2u && q < 100u; j++)
                for (i = 0; i < 3u; i++)
                    trk_note_on(&trk[j], N[(k / 160u * 3u + i) % 12u], 100);
        if (k % 1000u == 40u)
            for (j = q < 100u ? 2u : 0u; j < NTRK; j++) {
                trk_note_on(&trk[j], 48u + rnd(12), 100);
                trk_note_on(&trk[j], 60u + rnd(12), 100);
            }
        if (k % 1000u == 700u)
            for (j = q < 100u ? 2u : 0u; j < NTRK; j++)
                for (i = 48; i < 72u; i++)
                    trk_note_off(&trk[j], i);
        mix_block(o, CTL);
        for (i = 0; i < 2u * CTL; i++)
            h = (h ^ (uint32_t)o[i]) * 0x100000001B3ull;
    }
    return h;
}
#include <sys/wait.h>
#include <unistd.h>
static uint64_t forked(uint32_t q, int dual, const char *mask, int *bad)   /* (each from power-on) */
{
    int fd[2], st = 0;
    uint64_t h = 0;
    pid_t pid;
    if (pipe(fd))
        return 0;
    pid = fork();
    if (!pid) {
        h = scene(q, dual, mask);
        exit(write(fd[1], &h, sizeof h) == sizeof h ? 0 : 2);   /* (exit: the race checker reports through it) */
    }
    close(fd[1]);
    if (read(fd[0], &h, sizeof h) != sizeof h)
        *bad = 1;
    if (waitpid(pid, &st, 0) < 0 || st)
        *bad = 1;
    close(fd[0]);
    return h;
}
int main(int argc, char **argv)
{
    static const char *const M[3] = {"2", "auto", "6"};   /* (which tracks the second core takes) */
    uint32_t q = argc > 1 ? (uint32_t)atoi(argv[1]) : 0u, e = q + (argc > 2 ? (uint32_t)atoi(argv[2]) : 26u), m, n = 0;
    int bad = 0;
    for (; q < e; q++) {
        uint64_t one = forked(q, 0, "0", &bad);
        for (m = 0; m < 3u; m++, n++)
            if (forked(q, 1, M[m], &bad) != one) {
                printf("scene %u, tracks %s on the second core: not what one core plays\n", q, M[m]);
                bad = 1;
            }
    }
    printf("two drum tracks on two cores: %u renders, %s\n", n, bad ? "FAIL" : "each bit for bit one core's");
    return bad;
}
