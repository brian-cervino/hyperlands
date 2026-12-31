/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): our knobs on the real UI sources (with the stubs of tests/ui_test.c, as ui155_test.c), built
 * with FM1SK_KNOBS 1 as the firmware is (Felucca's own UI tests keep Felucca's: ALGORITHM the track, SELECT the tempo):
 *   ALGORITHM: the selected track's circuit bend, a detent each, wrapping (BLEED -> CLEAN, CLEAN -> BLEED); its name
 *              on the screen, then what it does; on any page; the other tracks' bends stay
 *   SELECT:    the track, wrapping (4 -> 1, 1 -> 4); the tempo stays
 *   GLO + SELECT: the tempo
 *   FX's BEND page: KNOB 1 the bend, KNOB 2 its AMOUNT */
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

int main(void)
{
    int bad = 0, ok;
    int16_t b0;
    uint32_t i;

    ui_power_on();
    go_title("ENV"); frame();
    song.sel = 1;
    for (i = 0; i < NTRK; i++)
        trk[i].p[P_SLCR] = 0;
    turn(EN_ALGO, 1);
    ok = trk[1].p[P_SLCR] == B_ADDR && msg_is("ADDRESS") && str_eq(ui.msg2, BEND_INFO[B_ADDR]) &&
         !trk[0].p[P_SLCR] && !trk[2].p[P_SLCR] && song.sel == 1 && str_eq(cur_page()->title, "ENV");
    turn(EN_ALGO, -1);
    ok &= trk[1].p[P_SLCR] == B_CLEAN && msg_is("CLEAN");
    turn(EN_ALGO, -1);
    ok &= trk[1].p[P_SLCR] == B_BLEED && msg_is("BLEED");
    turn(EN_ALGO, 1);
    ok &= trk[1].p[P_SLCR] == B_CLEAN;
    bad += check("ALGORITHM: the selected track's bend, wrapping, its name then what it does; on ENV, the others stay",
                 ok);

    b0 = song.g[G_BPM];
    song.sel = 3;
    turn(EN_SELECT, 1);
    ok = song.sel == 0 && song.g[G_BPM] == b0;
    turn(EN_SELECT, -1);
    ok &= song.sel == 3;
    turn(EN_SELECT, -1);
    ok &= song.sel == 2 && song.g[G_BPM] == b0;
    bad += check("SELECT: the track, wrapping (4 -> 1, 1 -> 4); the tempo stays", ok);

    b0 = song.g[G_BPM];
    i = song.sel;
    btn_down(B_GLO); frame();
    turn(EN_SELECT, 3);
    ok = song.g[G_BPM] == b0 + 3 && song.sel == i;
    btn_up(B_GLO); frame();
    bad += check("GLO + SELECT: the tempo (the track stays)", ok);

    ui_power_on();
    go_title("CIRCUIT"); frame();
    ok = cur_page()->id[0] == P_SLCR && cur_page()->id[1] == P_SLDEPTH && cur_page()->id[2] == 0xFF &&
         cur_page()->id[3] == 0xFF && TP[P_SLDEPTH].def == 64;
    TSEL->p[P_SLCR] = 0;
    turn(EN_K1, 1);
    ok &= TSEL->p[P_SLCR] == B_ADDR;
    b0 = TSEL->p[P_SLDEPTH];
    turn(EN_K2, 3);
    ok &= TSEL->p[P_SLDEPTH] > b0;
    bad += check("FX > BEND: KNOB 1 the bend, KNOB 2 its AMOUNT (default 50 %), no other knobs", ok);

    printf(bad ? "knobs test: %d FAILED\n" : "knobs test: all passed\n", bad);
    return bad ? 1 : 0;
}
