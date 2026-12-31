/* The monkey (Dec 22): random buttons, keys and knobs on Hyperlands' UI, the audio running, from a seed. Every 64 frames a
 * line of hashes (the screen, the LEDs, the tracks, the song): two builds given the same seed must print the same, so a
 * build that leaves code out is compared with the one that had it. At its end: which of Felucca's states it ever saw.
 *   zz_monkey SEED FRAMES */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static uint32_t mr;
static uint32_t rnd(uint32_t n) { mr ^= mr << 13; mr ^= mr >> 17; mr ^= mr << 5; return (mr >> 4) % n; }
static uint32_t mhash(const void *p, uint32_t n)
{
    const uint8_t *b = p; uint32_t h = 2166136261u, w;
    for (; n >= 4u; n -= 4u, b += 4) { memcpy(&w, b, 4); h = (h ^ w) * 16777619u; h ^= h >> 15; }
    while (n--) h = (h ^ *b++) * 16777619u;
    return h;
}
int main(int argc, char **argv)
{
    static int32_t o[2u * CTL];
    static uint8_t held_b[NB], held_k[32];
    uint32_t seed = argc > 1 ? (uint32_t)atoi(argv[1]) : 1u, n = argc > 2 ? (uint32_t)atoi(argv[2]) : 20000u, f, i, b, act = 0;
    uint32_t sawpage = 0, sawmenu = 0, sawname = 0, sawlayer = 0, sawconf = 0, sawuboot = 0, hs = 0, hl = 0, ha = 0;
    mr = seed * 2654435761u + 77u;
    ui_power_on();
    song.master_q12 = 4096;                              /* (the MASTER pot full: the audio is heard, and hashed) */
    for (f = 0; f < n; f++) {
        if (!act) {
            uint32_t w = rnd(100), k;
            act = 1u + (rnd(8) ? rnd(6) : rnd(60));      /* frames to the next move: mostly quick, at times a long hold */
            if (w < 34) {                                /* a button: down, or one that is down let go */
                k = rnd(NB);
                if (held_b[k]) btn_up(k), held_b[k] = 0;
                else {
                    uint32_t c = 0;
                    for (i = 0; i < NB; i++) c += held_b[i];
                    if (c < 2u) btn_down(k), held_b[k] = 1;
                }
            } else if (w < 44) {                         /* everything let go */
                for (k = 0; k < NB; k++) if (held_b[k]) btn_up(k), held_b[k] = 0;
                for (k = 0; k < 27; k++) if (held_k[k]) key_up(k), held_k[k] = 0;
            } else if (w < 72) {
                k = rnd(27);
                if (held_k[k]) key_up(k), held_k[k] = 0; else key_down(k), held_k[k] = 1;
            } else {
                k = rnd(NE);
                host_enc[panel.enc[k]] += ((int32_t)rnd(7) - 3) * panel.dir[k];
                host_ticks += rnd(2) ? 200000u : 0u;
            }
        } else act--;
        for (b = 0; b < 2u; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
            ha = ha * 31u + mhash(o, sizeof o);
        }
        frame();
        ui_leds();
        hs = hs * 31u + mhash(host_screen, sizeof host_screen);
        hl = hl * 31u + mhash(fm1_led, sizeof fm1_led) + 7u * mhash(fm1_led_dim, sizeof fm1_led_dim) +
             11u * mhash(fm1_led_breath, sizeof fm1_led_breath) + 13u * mhash(fm1_led_mid, sizeof fm1_led_mid);
        sawpage += !ui.home; sawmenu += ui.menu != 0; sawname += name_on() != 0; sawlayer += ui.layer != 0;
        sawconf += ui.confirm != 0; sawuboot += ui.uboot != 0;
        if ((f & 63u) == 63u)
            printf("%u %08x %08x %08x %08x %08x\n", f, hs, hl, ha, mhash(trk, sizeof trk), mhash(&song, sizeof song));
    }
    fprintf(stderr, "seed %u: page %u menu %u name %u layer %u confirm %u uboot %u of %u frames\n", seed, sawpage, sawmenu,
            sawname, sawlayer, sawconf, sawuboot, n);
    return 0;
}
