/* SPDX-License-Identifier: GPL-3.0-only
 * Every sound of the style, put on a track, saved with the song and loaded again: each of its values as it was. (Dec 30: a
 * value outside the range its place has comes back changed: SUPERSAW's second oscillator lost its octave.) A user's own sound
 * is kept in the same places and brought into the same ranges. */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

int main(void)
{
    uint32_t e, n, i, bad = 0, all = 0;
    static int16_t was[P_COUNT];
    ui_power_on();
    for (e = 0; e < NENGINES; e++)
        for (n = 0; n < ENGINES[e]->npresets; n++, all++) {
            track_t *t = &trk[0];
            uint32_t diff = 0;
            t->eng_req = t->engine = (uint8_t)e;
            apply_preset_to(t, n);
            memcpy(was, t->p, sizeof was);
            for (i = 0; i < P_COUNT; i++)
                if (i != P_SLEN && param_fit(param_desc_of(e, i), t->p[i]) != t->p[i])
                    diff++, printf("  %s %u: value %u is %d, kept as %d\n", ENGINES[e]->name, (unsigned)n, (unsigned)i, t->p[i], (int)param_fit(param_desc_of(e, i), t->p[i]));
            i = ows_capture(proj_wire_u.raw, PROJ_STORE_SIZE);
            if (!i || ows_restore(proj_wire_u.raw, i))
                diff++, printf("  %s %u: the song does not load\n", ENGINES[e]->name, (unsigned)n);
            else
                diff += memcmp(was, t->p, sizeof was) != 0;
            bad += diff != 0;
        }
    printf("%u sounds, saved with a song and loaded: %u changed %s\n", (unsigned)all, (unsigned)bad, bad ? "FAIL" : "ok");
    return bad != 0;
}
