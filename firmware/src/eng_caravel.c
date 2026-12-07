/* SPDX-License-Identifier: GPL-3.0-only
 * FM-1 SK (Dec 6): DRONE and ENSEMB, two engines of Caravel (bonszaimusic/caravel 6c267c7, GPL-3.0; caravel/: their
 * files unchanged). DRONE: four coupled generators with drift and cell modes, slowly changing textures (dark ambient,
 * the Coil side of the Sound Brief); ENSEMB: strings, choir and dark pads with a built-in multi-tap ensemble. What is
 * ours: the hooks Caravel's own host has and ours has not, here.
 *  - ENSEMB's ensemble (ens_post) is called by Caravel's fx.c with a stereo side buffer; here it is the engine's post,
 *    mono (sd 0: its three left taps, the engine of Caravel 0.10.1 bit for bit), the block count it checks from our
 *    mix's (sy_blk_now, fx.c mix_block). The width is the track's SPREAD / CHORUS for now.
 *  - Caravel's hot-section attribute: ours (SK_HOT's section, the functions stay where the build puts them). */
#define CARAVEL_AUDIO_HOT
#include "caravel/eng_drone.c"
#include "caravel/eng_ensemble.c"
#include "caravel_lib.h"                     /* (the library's levels for their programs: tools/trim_banks.py) */
static uint32_t ens_post_host(track_t *t, int32_t *b, uint32_t n)
{
    ens_blocks = sy_blk_now;                       /* (Caravel's fx.c counts its blocks into ens_blocks) */
    ens_post(t, b, n, 0);
    return 0;
}
static const engine_t ENG_ENSEMB = {
    .name = "ENSEMB", .page_title = {"TIMBRE", "ENSEMBLE"},
    .edit = {
        {"REG", F_PCT, 0, 127, 64, 0, 0},
        {"MORPH", F_PCT, 0, 127, 0, 0, 0},
        {"TONE", F_PCT, 0, 127, 80, 0, 0},
        {"DRIFT", F_PCT, 0, 127, 30, 0, 0},
        {"ENS", F_PCT, 0, 127, 64, 0, 0},
        {"RATE", F_PCT, 0, 127, 50, 0, 0},
        {"TEXT", F_PCT, 0, 127, 10, 0, 0},
        {"MIX", F_PCT, 0, 127, 100, 0, 0},
    },
    .presets = ENS_PRESETS, .npresets = NELEM(ENS_PRESETS),
    .knob = {P_E1, P_E4, P_E2, P_E7},
    .poly = 6,
    .note_on = ens_note_on, .render = ens_render, .keep = 0xF3,
    .mem = sizeof(ens_t),
    .post = ens_post_host,
};
