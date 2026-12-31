/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 16): clips of HOME's worlds from the firmware's own drawing code, a loop playing (the EBM beat's
 * kit, a 16th bass, pad chords, a lead line), every ~90 ms frame saved as OUT/<world>_NNN.ppm. Not part of the suite:
 *   zz_clips OUTDIR [world ...]   (world numbers: params.c N_WORLD) */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static void aframes(uint32_t ms)
{
    static int32_t o[2u * CTL];
    uint32_t i, b, nb = 16u * FS / 1000u / CTL;
    for (i = 0; i < ms / 16u; i++) {
        for (b = 0; b < nb; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
        }
        frame();
    }
}
static void note_at(track_t *t, uint32_t s, const uint8_t *nn, uint32_t n, uint32_t len, uint32_t vel)
{
    uint32_t j;
    t->step[s].time = ST_NOTE;
    t->step[s].n = (uint8_t)n;
    for (j = 0; j < n; j++)
        t->step[s].note[j] = nn[j];
    t->step[s].vel = (uint8_t)vel;
    for (j = 1; j < len; j++)
        t->step[s + j].time = ST_TIE;
}
int main(int argc, char **argv)
{
    static const uint8_t ROOT[2] = {45, 41};                     /* A, F */
    static const uint8_t CH[2][3] = {{57, 60, 64}, {53, 57, 60}};
    static const uint8_t MEL[8] = {69, 72, 76, 74, 72, 71, 69, 67};
    const char *dir = argc > 1 ? argv[1] : "build/clips";
    uint32_t a, s, f, k;
    ui_power_on();
    btn_down(B_SEQ); frames(600); turn(EN_K1, 2); btn_up(B_SEQ); frames(32); press(B_SEQ);   /* EBM: its kit, 124 */
    for (k = 0; k < 3u; k++) {
        trk[k].p[P_SLEN] = 32;
        for (s = 0; s < 32u; s++) trk[k].step[s].time = ST_REST, trk[k].step[s].n = 0;
    }
    trk[3].p[P_SLEN] = 32;
    for (s = 0; s < 16u; s++) trk[3].step[16u + s] = trk[3].step[s];
    for (s = 0; s < 32u; s++) {                                  /* bass: 16ths, the octave on the off 8ths */
        uint8_t n = (uint8_t)(ROOT[s / 16u] + (s % 4u == 2u ? 12u : 0u));
        note_at(&trk[0], s, &n, 1, 1, s % 4u == 0u ? 115u : 95u);
    }
    note_at(&trk[1], 0, CH[0], 3, 16, 90);                       /* pad: a chord a bar */
    note_at(&trk[1], 16, CH[1], 3, 16, 90);
    for (s = 0; s < 8u; s++)                                     /* lead: 8ths over the first bar, then held notes */
        note_at(&trk[2], s * 2u, &MEL[s], 1, 2, 100);
    note_at(&trk[2], 16, &MEL[2], 1, 6, 100);
    note_at(&trk[2], 24, &MEL[4], 1, 8, 100);
    song.master_q12 = MASTER_FULL * 3 / 4;
    if (getenv("ET_DEPTH")) et_depth_on = (uint8_t)atoi(getenv("ET_DEPTH"));   /* (ETHER before / after) */                       /* (MASTER up: the host starts at 0) */
    press(B_PLAY);
    press(B_HOME);
    aframes(2000);                                               /* (the loop running, the levels up) */
    if (getenv("CLIPS_DBG")) {
        int i, mx = 0;
        for (i = 0; i < 256; i++) { int v = ow_lr.l[i] < 0 ? -ow_lr.l[i] : ow_lr.l[i]; if (v > mx) mx = v; }
        printf("dbg: ow_lr w %u max %d playing %d\n", ow_lr.w, mx, song.playing);
    }
    for (a = 2; a < (uint32_t)argc || (argc <= 2 && a == 2u); a++) {
        uint32_t w = argc > 2 ? (uint32_t)atoi(argv[a]) : 20u;
        song.g[G_WORLD] = (int16_t)w;
        ui.force = 1;
        aframes(400);
        for (f = 0; f < 88u; f++) {                              /* ~8 s at the world's ~11 frames a second */
            char nm[40];
            aframes(90);
            snprintf(nm, sizeof nm, "%s_%03u", N_WORLD[w % OW_NWORLD], f);
            screen_save(dir, nm);
        }
        printf("clips: %s: 88 frames\n", N_WORLD[w % OW_NWORLD]);
    }
    return 0;
}
