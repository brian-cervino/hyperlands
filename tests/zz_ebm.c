/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 18): EBM loop options for the overview video, played through the firmware's sequencer: 16th bass,
 * offbeat stabs, a metallic or lead top line, and the kit. Not part of the suite:
 *   zz_ebm OUT.wav BPM "BASS" "STAB" "TOP" "KIT"   (library names; 8 bars: drums + bass, then everything) */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

enum { LK, LCH, LS, LPH, LCP, LOH, LHT, LLT };

static int sound(uint32_t k, const char *nm)                   /* the library's sound named nm onto track k */
{
    uint32_t q;
    for (q = 0; q < OW_NLIST; q++)
        if (str_eq(ENGINES[OW_LIST[q][1] % NENGINES]->presets[OW_LIST[q][2]].name, nm)) {
            set_engine_of(&trk[k], OW_LIST[q][1]);
            apply_preset_to(&trk[k], OW_LIST[q][2]);
            trk[k].engine = trk[k].eng_req;
            return 1;
        }
    for (q = 0; q < ENGINES[ENGI_DRUM]->npresets; q++)
        if (str_eq(ENGINES[ENGI_DRUM]->presets[q].name, nm)) {
            set_engine_of(&trk[k], ENGI_DRUM);
            apply_preset_to(&trk[k], q);
            trk[k].engine = trk[k].eng_req;
            return 1;
        }
    printf("zz_ebm: no sound %s\n", nm);
    return 0;
}
static void note_at(track_t *t, uint32_t s, const uint8_t *nn, uint32_t n, uint32_t len, uint32_t vel)
{
    uint32_t j;
    t->step[s].time = ST_NOTE;
    t->step[s].n = (uint8_t)n;
    for (j = 0; j < n; j++) t->step[s].note[j] = nn[j];
    t->step[s].vel = (uint8_t)vel;
    for (j = 1; j < len; j++) t->step[s + j].time = ST_TIE;
}
/* the parts, 4 bars (64 steps): E minor, roots E E C D */
static const uint8_t ROOT[4] = {40, 40, 36, 38};
void ebm_write(uint32_t bass_t, uint32_t stab_t, uint32_t top_t, uint32_t kit_t, int full)
{
    uint32_t s, k;
    for (k = 0; k < 4u; k++) {
        trk[k].p[P_SLEN] = 64;
        for (s = 0; s < 64u; s++) step_clear(&trk[k].step[s]), trk[k].step[s].time = ST_REST;
    }
    for (s = 0; s < 64u; s++) {                                 /* bass: driving 16ths, the octave on the last 16th of a beat */
        uint8_t n = (uint8_t)(ROOT[s / 16u] + (s % 4u == 3u ? 12u : 0u));
        note_at(&trk[bass_t], s, &n, 1, 1, s % 4u == 0u ? 120u : s % 2u ? 88u : 100u);
    }
    for (s = 0; s < 64u; s++) {                                 /* drums: 4 on the floor, snare 2 and 4, 16th hats, open hat offbeats */
        uint32_t b = s % 16u;
        if (b % 4u == 0u) grid_hit(&trk[kit_t], s, LK, 1);
        if (b == 4u || b == 12u) { grid_hit(&trk[kit_t], s, LS, 1); grid_hit(&trk[kit_t], s, LCP, 1); }
        if (b % 2u == 1u) grid_hit(&trk[kit_t], s, LCH, 1);
        if (b % 4u == 2u) grid_hit(&trk[kit_t], s, LOH, 1);
        if (s == 62u || s == 63u) grid_hit(&trk[kit_t], s, LS, 1);
    }
    if (!full) return;
    for (k = 0; k < 4u; k++) {                                  /* stabs: the chord on the "and" of 2 and 4 */
        static const uint8_t CH[4][3] = {{64, 67, 71}, {64, 67, 71}, {60, 64, 67}, {62, 66, 69}};
        note_at(&trk[stab_t], k * 16u + 6u, CH[k], 3, 1, 110);
        note_at(&trk[stab_t], k * 16u + 14u, CH[k], 3, 2, 100);
    }
    {                                                           /* top: a hammered figure */
        static const uint8_t T[][3] = {{0, 76, 2}, {3, 76, 1}, {6, 79, 2}, {10, 78, 2}, {12, 76, 4},
                                       {32, 72, 2}, {35, 72, 1}, {38, 76, 2}, {42, 74, 2}, {44, 71, 4}};
        for (k = 0; k < sizeof T / sizeof T[0]; k++) note_at(&trk[top_t], T[k][0], &T[k][1], 1, T[k][2], 110);
    }
}

#ifndef ZZ_EBM_NO_MAIN
int main(int argc, char **argv)
{
    static int32_t o[2u * CTL];
    int16_t *pcm;
    uint32_t i, b, bars, nb;
    uint64_t n = 0;
    double bpm;
    FILE *f;
    if (argc < 7) { printf("zz_ebm OUT.wav BPM BASS STAB TOP KIT\n"); return 1; }
    bpm = atof(argv[2]);
    ui_power_on();
    song.batt_raw = 700;
    song.master_q12 = MASTER_FULL * 3 / 4;
    if (!sound(0, argv[3]) | !sound(1, argv[4]) | !sound(2, argv[5]) | !sound(3, argv[6])) return 1;
    song.g[G_BPM] = (int16_t)bpm;
    ebm_write(0, 1, 2, 3, 0);
    if (getenv("SOLO")) { uint32_t q, so = (uint32_t)atoi(getenv("SOLO")); for (q = 0; q < 4u; q++) if (q != so) trk[q].p[P_LEVEL] = 0; }
    if (getenv("LVL")) { const char *l = getenv("LVL"); uint32_t q; for (q = 0; q < 4u; q++) { trk[q].p[P_LEVEL] = (int16_t)atoi(l); while (*l && *l != ',') l++; if (*l) l++; } }
    press(B_PLAY);
    bars = 8;
    nb = (uint32_t)(bars * 240.0 / bpm * FS / CTL) + FS * 2u / CTL;
    pcm = calloc((size_t)nb * CTL * 2u, sizeof *pcm);
    for (b = 0; b < nb; b++) {
        if (b == (uint32_t)(4 * 240.0 / bpm * FS / CTL) - 4u) ebm_write(0, 1, 2, 3, 1);   /* bar 4: everything */
        if (b == (uint32_t)(bars * 240.0 / bpm * FS / CTL)) press(B_PLAY);
        memset(o, 0, sizeof o);
        mix_block(o, CTL);
        for (i = 0; i < 2u * CTL; i++) { int32_t v = o[i] >> 1; pcm[n++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
        if (b % 200u == 0u) frame();
    }
    f = fopen(argv[1], "wb");
    {
        uint32_t ds = (uint32_t)n * 2u, rs = 36u + ds, sr = FS, br = FS * 4u, s16 = 16; uint16_t ch = 2, ba = 4, bps = 16, fmt = 1;
        fwrite("RIFF", 1, 4, f); fwrite(&rs, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&s16, 4, 1, f);
        fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f);
        fwrite(&bps, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&ds, 4, 1, f); fwrite(pcm, 2, n, f); fclose(f);
    }
    printf("zz_ebm: %s\n", argv[1]);
    return 0;
}
#endif
