/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 26): a user's crash hunted: drums, a bass, a synth on ARP and a lead being worked on, their effects up, bends
 * at half, the sequencer running; random hands on the panel (the lead's sound above all). Build with ASan / UBSan:
 *   zz_crash SEED FRAMES
 * The audio interrupts the UI anywhere, as on the FM-1: tests/zz_crash_isr.c, linked in, calls zz_isr from random branches of
 * the code (-fsanitize-coverage=trace-pc-guard) unless the interrupts are off. */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#define HOST_IRQ_STUBS 1
static int zz_off, zz_in;
static void fm1_irq_off(void) { zz_off = 1; }
static void fm1_irq_on(void) { zz_off = 0; }
#include "ui_test.c"
extern void zz_cov_seed(uint32_t s);
static uint32_t zz_due, zz_n;
int zz_can(void) { return zz_due && !zz_off && !zz_in; }
void zz_isr(void)                                        /* a half buffer: HALF_FRAMES of audio */
{
    static int32_t o[2u * CTL];
    uint32_t b;
    zz_in = 1; zz_due--; zz_n++;
    for (b = 0; b < HALF_FRAMES; b += CTL) { memset(o, 0, sizeof o); mix_block(o, CTL); }
    zz_in = 0;
}
static uint32_t mr;
static uint32_t rnd(uint32_t n) { mr ^= mr << 13; mr ^= mr >> 17; mr ^= mr << 5; return (mr >> 4) % n; }
static void snd(uint32_t k, uint32_t cat)
{
    uint32_t q;
    do q = rnd(OW_NLIST); while (cat < 99u && OW_LIST[q][0] != cat);
    set_engine_of(&trk[k], OW_LIST[q][1]); apply_preset_to(&trk[k], OW_LIST[q][2]); trk[k].engine = trk[k].eng_req;
}
static void setup(void)
{
    uint32_t k, i;
    set_engine_of(&trk[0], ENGI_DRUM); apply_preset_to(&trk[0], rnd(8)); trk[0].engine = trk[0].eng_req;
    snd(1, rnd(4)); snd(2, 9); snd(3, 4);
    for (k = 0; k < NTRK; k++) {
        track_t *t = &trk[k];
        t->p[P_SLCR] = (int16_t)(1 + rnd(16)); t->p[P_SLDEPTH] = 64;
        t->p[P_CHOR] = (int16_t)rnd(128); t->p[P_DLY] = (int16_t)rnd(128); t->p[P_REV] = (int16_t)rnd(128);
        t->p[P_SPRD] = (int16_t)rnd(128);
        t->p[P_SLEN] = 32;
        for (i = 0; i < 32u; i++) {
            step_clear(&t->step[i]);
            if (k < 3u && rnd(3)) { t->step[i].time = ST_NOTE; t->step[i].n = (uint8_t)(k == 2u ? 3 : 1); t->step[i].vel = 100;
                t->step[i].note[0] = (uint8_t)(k ? 36 + rnd(24) : 36 + rnd(16)); t->step[i].note[1] = 60; t->step[i].note[2] = 67; }
            else t->step[i].time = ST_REST;
        }
    }
    trk[2].p[P_AMODE] = (int16_t)(1 + rnd(4));
    song.sel = 3;
    song.master_q12 = 4096;
}
int main(int argc, char **argv)
{
    static uint8_t hb[NB], hk[32];
    static const uint8_t PAGES[] = {B_HOME, B_SEQ, B_FX, B_EDIT, B_ENV, B_LFO, B_ARP, B_SCL, B_OCTDN, B_OCTUP, B_PLAY, B_REC, B_SAVE};
    uint32_t seed = argc > 1 ? (uint32_t)atoi(argv[1]) : 1u, n = argc > 2 ? (uint32_t)atoi(argv[2]) : 20000u, f, i, act = 0;
    mr = seed * 2654435761u + 77u;
    ui_power_on();
    setup();
    zz_cov_seed(seed);
    press(B_PLAY);
    for (f = 0; f < n; f++) {
        if (!act) {
            uint32_t w = rnd(100), k;
            act = 1u + (rnd(8) ? rnd(6) : rnd(60));
            if (w < 24) {
                k = rnd(20) ? PAGES[rnd(NELEM(PAGES))] : rnd(NB);
                if (hb[k]) btn_up(k), hb[k] = 0;
                else { uint32_t c = 0; for (i = 0; i < NB; i++) c += hb[i]; if (c < 2u) btn_down(k), hb[k] = 1; }
            } else if (w < 36) {
                for (k = 0; k < NB; k++) if (hb[k]) btn_up(k), hb[k] = 0;
                for (k = 0; k < 27; k++) if (hk[k]) key_up(k), hk[k] = 0;
            } else if (w < 66) {
                k = rnd(27);
                if (hk[k]) key_up(k), hk[k] = 0; else key_down(k), hk[k] = 1;
            } else {
                k = rnd(NE);
                host_enc[panel.enc[k]] += ((int32_t)rnd(7) - 3) * panel.dir[k];
                host_ticks += rnd(2) ? 200000u : 0u;
            }
            if (!song.playing && !rnd(6)) { for (k = 0; k < NB; k++) if (hb[k]) btn_up(k), hb[k] = 0; press(B_PLAY); }
            if (!rnd(400)) setup();
        } else act--;
        zz_due = 6;                                      /* (~16 ms of audio, inside the frame) */
        frame();
        ui_leds();
        while (zz_due) zz_isr();
        if (!(f % 2000u)) { fprintf(stderr, "s%u f%u\n", seed, f); }
    }
    fprintf(stderr, "seed %u: %u frames clean, %u interrupts\n", seed, n, zz_n);
    return 0;
}
