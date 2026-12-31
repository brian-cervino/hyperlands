/* SPDX-License-Identifier: GPL-3.0-only */
/* A knob's detents counted while ui_input runs (the FM-1's 10 kHz scan; ui_test.c host_enc_late), on every one of our pages, for
 * every engine of the style: run by run_tests.sh, and by style_test.sh with a style's own engines */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

int main(void)
{
    int bad = 0;
    {   /* (Dec 27: DELAY turned on FELT PIANO, its tone moved too) a detent counted after our page read the knobs, in
         * the same pass, does what an early one does: on every page, every knob, every engine; nothing underneath moves */
        static const uint8_t PG[8] = {B_HOME, B_FX, B_ENV, B_EDIT, B_LFO, B_ARP, B_SEQ, B_LFO};
        static int16_t p0[P_COUNT], g0[G_COUNT], pe[P_COUNT], ge[G_COUNT];
        uint32_t e, g, k, late, seen = 0; int okl = 1, moved = 0; uint8_t pg0 = 0;
        for (e = 0; e < NENGINES; e++) {
            uint32_t q;
            for (q = 0; q < OW_NLIST && OW_LIST[q][1] != e; q++)
                ;
            if (q == OW_NLIST && e != ENGI_DRUM) continue;
            seen++;
            for (g = 0; g < 8u; g++) for (k = 0; k < 4u; k++) for (late = 0; late < 2u; late++) {
                track_t *t;
                ui_power_on(); memset(&op, 0, sizeof op); memset(&ow, 0, sizeof ow); song.sel = 0; t = &trk[0];   /* (each run from the same page) */
                set_engine_of(t, e); if (q < OW_NLIST) apply_preset_to(t, OW_LIST[q][2]);
                t->engine = t->eng_req; frames(64);
                press(PG[g]); frames(320); if (g == 7u) { press(PG[g]); frames(320); }
                memcpy(p0, t->p, sizeof p0); memcpy(g0, song.g, sizeof g0);
                if (late) host_enc_late[panel.enc[EN_K1 + k]] += panel.dir[EN_K1 + k];
                else host_enc[panel.enc[EN_K1 + k]] += panel.dir[EN_K1 + k];
                frames(320);
                if (op.pg != pg0 && late) okl = 0, printf("  (not the same page)\n");
                pg0 = op.pg;
                if (!late) { memcpy(pe, t->p, sizeof pe); memcpy(ge, song.g, sizeof ge); moved += memcmp(p0, pe, sizeof pe) != 0; }
                else if (memcmp(pe, t->p, sizeof pe) || memcmp(ge, song.g, sizeof ge)) {
                    uint32_t d;
                    printf("  (engine %u page %u KNOB %u: a late detent did something else:", (unsigned)e, (unsigned)g, (unsigned)k + 1u);
                    for (d = 0; d < P_COUNT; d++) if (pe[d] != t->p[d]) printf(" p%u %d not %d", (unsigned)d, t->p[d], pe[d]);
                    for (d = 0; d < G_COUNT; d++) if (ge[d] != song.g[d]) printf(" g%u %d not %d", (unsigned)d, song.g[d], ge[d]);
                    printf("\n");
                    okl = 0;
                }
            }
        }
        printf("  (%u engines, %d turns moved a value)\n", (unsigned)seen, moved);
        bad += check("a knob's late detent: our page's value, never the sound underneath, on every page (Dec 27)", okl && seen > 5u && moved > 100);
    }
    return bad ? 1 : 0;
}
