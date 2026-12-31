/* SPDX-License-Identifier: GPL-3.0-only */
/* a style's own lists against each other: every kit, sound and world a pattern or the start names must exist
 * (the firmware skips a missing one without a word). Then the pages run: HOME drawn, each pattern loaded and played.
 *   style_test [DIR]     DIR: HOME with each pattern as DIR/<pattern>.ppm */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static int bad;
static void need(int ok, const char *what, const char *name)
{
    if (!ok)
        printf("FAIL  %s: %s\n", what, name);
    bad += !ok;
}
static int has_sound(const char *nm)
{
    uint32_t q;
    for (q = 0; q < OW_NLIST; q++)
        if (str_eq(ENGINES[OW_LIST[q][1] % NENGINES]->presets[OW_LIST[q][2]].name, nm))
            return 1;
    return 0;
}
static int kit_at(const char *nm)
{
    uint32_t k;
    for (k = 0; k < NELEM(DRUM_PRESETS); k++)
        if (str_eq(DRUM_PRESETS[k].name, nm))
            return (int)k;
    return -1;
}
int main(int argc, char **argv)
{
    static int32_t o[2u * CTL];
    char nm[64], path[512];
    FILE *f;
    uint32_t r, i, j, loud = 0;
    static const struct { uint8_t kit; const char *snd, *lb; } COST[] = {STYLE_COST_TEST};
    if (getenv("LIST")) {                                  /* PRESETS as the firmware has it: bank, engine, place, name (style_places.py) */
        for (i = 0; i < OW_NLIST; i++)
            printf("%s\t%u\t%u\t%s\n", OW_CAT[OW_LIST[i][0]], OW_LIST[i][1], OW_LIST[i][2], ENGINES[OW_LIST[i][1] % NENGINES]->presets[OW_LIST[i][2]].name);
        return 0;
    }
    for (r = 0; r < NGRIDS; r++) {
        int k = kit_at(OW_RHY[r].kit), in = 0;
        need(k >= 0, "STYLE_PATTERN_KITS: no such kit", OW_RHY[r].kit);
        for (i = 0; i < OW_KITS; i++)
            in |= OW_KIT[i] == k;
        need(in, "STYLE_KIT_ORDER leaves out a pattern's kit", OW_RHY[r].kit);
        for (i = 0; i < 3u; i++)
            need(has_sound(OW_RHY_SND[r][i]), "STYLE_PATTERN_SOUNDS: no such sound", OW_RHY_SND[r][i]);
        need(OW_RHY_WORLD[r] < NELEM(N_WORLD), "STYLE_PATTERN_WORLDS: no such world", GRIDS[r].name);
    }
    for (i = 0; i < OW_KITS; i++)
        need(OW_KIT[i] < NELEM(DRUM_PRESETS), "STYLE_KIT_ORDER", "past the last kit");
    for (i = 0; i < NPART; i++)
        need(TRK_DEF[i][0] < NENGINES && TRK_DEF[i][1] < ENGINES[TRK_DEF[i][0]]->npresets, "STYLE_FRESH_START", "no such sound");
    for (i = 0; i < NELEM(COST); i++)
        need(COST[i].kit || has_sound(COST[i].snd), "STYLE_COST_TEST: no such sound", COST[i].kit ? "" : COST[i].snd);
    for (i = 0; i < CE_COUNT; i++)
        need(ow_text_sp_w(&AF_S, N_SLCR[i], 1) < 90, "STYLE_EFFECT_NAMES: too wide for the badge", N_SLCR[i]);
    ui_power_on();
    song.master_q12 = 4096;
    for (r = 0; r < NGRIDS; r++) {
        uint32_t pk = 0;
        ow_load_rhythm(r);
        song.playing = 0;
        transport_req = 1;
        for (i = 0; i < 150u; i++) {
            frame();
            for (j = 0; j < 12u; j++) {
                uint32_t q;
                memset(o, 0, sizeof o);
                mix_block(o, CTL);
                for (q = 0; q < 2u * CTL; q++) {
                    uint32_t a = (uint32_t)(o[q] < 0 ? -o[q] : o[q]);
                    pk = a > pk ? a : pk;
                }
            }
        }
        loud += pk > 0;
        need(pk > 0, "no sound from the pattern", GRIDS[r].name);
        if (argc > 1) {
            str_cpy(nm, GRIDS[r].name, sizeof nm);
            snprintf(path, sizeof path, "%s/%s.ppm", argv[1], nm);
            if ((f = fopen(path, "wb"))) {
                fprintf(f, "P6\n240 240\n255\n");
                for (i = 0; i < 240u * 240u; i++) {
                    uint16_t c = swap16(host_screen[i]);
                    fputc(c >> 11 << 3, f), fputc((c >> 5 & 63) << 2, f), fputc((c & 31) << 3, f);
                }
                fclose(f);
            }
        }
    }
    printf("style %s: %u patterns (%u heard), %u kits, %u sounds, %u effects: %s\n", STYLE_NAME, (unsigned)NGRIDS, loud, (unsigned)OW_KITS,
           (unsigned)OW_NLIST, (unsigned)CE_COUNT, bad ? "FAILED" : "all there");
    return bad != 0;
}
