/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 18, v2 after the user's notes): the overview video's performance, played through the firmware's own
 * code. An EBM track written from nothing: the bass written into SEQ as it plays, the drums programmed, a look at the
 * genre-inspired patterns (none loaded), a big pad and the ARP pulsing, the PRESETS browse, the drop on HOME's worlds, four
 * circuit bends a bar each, PERFORM, then the song built from two sections and played through its arrangement to its
 * END. Records OUT/audio.wav, OUT/screen.rgb (240x240 RGB, 30 fps) and OUT/events.tsv for tools/make_video.py.
 *   cc -O1 -w <HALI> -Ibuild/gen -o build/host/zz_video tests/zz_video.c -lm && build/host/zz_video build/video
 * Sounds (library names) and track levels from the environment: BASS PAD ARP KIT, LVL (four VOLUME values). */
#define ZZ_EBM_NO_MAIN 1
#include "zz_ebm.c"

#define BPM 126.0
#define BAR (240.0 / BPM)
#define VFPS 30u

static FILE *f_rgb, *f_ev;
static int16_t *pcm;
static uint64_t n_smp, n_cap, pcm_max;
static double t_play;

static double now(void) { return (double)n_smp / FS; }
static void ev(const char *name) { fprintf(f_ev, "%.4f\t%s\n", now(), name); }
static void capture(void)
{
    uint32_t i;
    static uint8_t px[240u * 240u * 3u];
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t c = swap16(host_screen[i]);
        px[3u * i] = (uint8_t)((c >> 11) * 255u / 31u);
        px[3u * i + 1u] = (uint8_t)(((c >> 5) & 63u) * 255u / 63u);
        px[3u * i + 2u] = (uint8_t)((c & 31u) * 255u / 31u);
    }
    fwrite(px, 1, sizeof px, f_rgb);
}
static void step16(void)
{
    static int32_t o[2u * CTL];
    uint32_t b, i, nb = 16u * FS / 1000u / CTL;
    for (b = 0; b < nb; b++) {
        memset(o, 0, sizeof o);
        mix_block(o, CTL);
        for (i = 0; i < 2u * CTL && n_smp * 2u + i < pcm_max; i++) {
            int32_t v = o[i] >> 1;
            pcm[n_smp * 2u + i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        n_smp += CTL;
    }
    frame();
    while ((double)n_cap / VFPS < now()) {
        capture();
        n_cap++;
    }
}
static void until(double sec) { while (now() + 1e-9 < sec) step16(); }
static double bar(double b) { return t_play + b * BAR; }
static void until_bar(double b) { until(bar(b)); }
static double stp(uint32_t s) { return bar(s / 16.0) - 0.035; }     /* just before step s plays (written as it comes) */
static void sel_track(uint32_t k)
{
    while (song.sel != k) {
        turn(EN_SELECT, song.sel < k ? 1 : -1);
        step16();
    }
}
static void clicks(uint32_t role, int n)                       /* a knob turned a click at a time */
{
    while (n) {
        turn(role, n > 0 ? 1 : -1);
        step16(); step16();
        n += n > 0 ? -1 : 1;
    }
}
static const char *envs(const char *k, const char *d) { const char *v = getenv(k); return v && *v ? v : d; }

/* the parts: verse (bars 1-4) E E C D, chorus (bars 5-8) C C D B */
static const uint8_t VROOT[4] = {40, 40, 36, 38}, CROOT[4] = {36, 36, 38, 35};
static uint8_t bass_note(uint32_t s) { uint32_t b = (s / 16u) % 8u; return (uint8_t)((b < 4u ? VROOT[b] : CROOT[b - 4u]) + (s % 4u == 3u ? 12u : 0u)); }
static void bass_step(uint32_t s) { uint8_t n = bass_note(s); note_at(&trk[0], s, &n, 1, 1, s % 4u == 0u ? 120u : s % 2u ? 88u : 100u); }
static void drum_bar(uint32_t s0, int chorus)
{
    uint32_t s;
    for (s = s0; s < s0 + 16u; s++) {
        uint32_t b = s % 16u;
        if (b % 4u == 0u) grid_hit(&trk[3], s, LK, 1);
        if (b == 4u || b == 12u) { grid_hit(&trk[3], s, LS, 1); grid_hit(&trk[3], s, LCP, 1); }
        if (b % 2u == 1u) grid_hit(&trk[3], s, LCH, 1);
        if (b % 4u == 2u) grid_hit(&trk[3], s, LOH, 1);
        if (chorus && (b == 15u || b == 7u)) grid_hit(&trk[3], s, LS, 1);
    }
}
/* the pad (track 2): a chord a bar, held; the arp (track 3): a triad a bar, the FM-1's ARP playing it UP in 16ths */
static const uint8_t VPAD[4][2] = {{52, 59}, {52, 59}, {48, 55}, {50, 57}};   /* bare fifths: E E C D (no thirds) */
static const uint8_t CPAD[4][2] = {{48, 55}, {48, 55}, {50, 57}, {47, 54}};   /* C C D B */
static const uint8_t VARP[4][3] = {{52, 59, 64}, {52, 59, 64}, {48, 55, 60}, {50, 57, 62}};   /* root, fifth, octave, low */
static const uint8_t CARP[4][3] = {{48, 55, 60}, {48, 55, 60}, {50, 57, 62}, {47, 54, 59}};
static void pad_arp(uint32_t s0, int chorus)
{
    uint32_t k;
    for (k = 0; k < 4u; k++) {
        note_at(&trk[1], s0 + 16u * k, chorus ? CPAD[k] : VPAD[k], 2, 16, 90);
        note_at(&trk[2], s0 + 16u * k, chorus ? CARP[k] : VARP[k], 3, 16, 100);
    }
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "build/video";
    char p[512];
    uint32_t s, k;

    pcm_max = (uint64_t)FS * 2u * 90u;
    pcm = calloc(pcm_max, sizeof *pcm);
    snprintf(p, sizeof p, "%s/screen.rgb", dir); f_rgb = fopen(p, "wb");
    snprintf(p, sizeof p, "%s/events.tsv", dir); f_ev = fopen(p, "w");
    if (!pcm || !f_rgb || !f_ev) { printf("zz_video: cannot write to %s\n", dir); return 1; }

    ui_power_on();
    song.batt_raw = 700;                                       /* (the host has no battery: shown as low otherwise) */
    song.master_q12 = MASTER_FULL * 3 / 4;
    song.g[G_WORLD] = 25;                                      /* IRIS */
    song.g[G_BPM] = (int16_t)BPM;
    if (!sound(0, envs("BASS", "INDUSTRIAL GRIT")) | !sound(1, envs("PAD", "WALL OF SYNTH")) | !sound(2, envs("ARP", "DRIVE ARP")) |
        !sound(3, envs("KIT", "ANALOG 80")))
        return 1;
    trk[2].p[P_AMODE] = 1; trk[2].p[P_ARATE] = 2; trk[2].p[P_AOCT] = 1; trk[2].p[P_AGATE] = 40;   /* ARP: UP, 1/16, 1 octave, short */
    {
        const char *l = envs("LVL", "118,110,121,99");
        for (k = 0; k < 4u; k++) { trk[k].p[P_LEVEL] = (int16_t)atoi(l); while (*l && *l != ',') l++; if (*l) l++; }
    }
    for (k = 0; k < 4u; k++) {
        trk[k].p[P_SLEN] = 64;
        for (s = 0; s < 128u; s++) step_clear(&trk[k].step[s]), trk[k].step[s].time = ST_REST;
    }
    sel_track(0);
    press(B_SEQ);                                              /* the bass track's SEQ page, empty */
    ev("start");
    until(0.30);
    press(B_PLAY);
    t_play = now();
    ev("play");

    /* bars 0..3: the bass written into SEQ as it plays */
    for (s = 0; s < 64u; s++) { until(stp(s)); bass_step(s); ui.force = 1; }

    /* bars 4..5: the drums programmed on their grid */
    until_bar(3.9);
    sel_track(3);
    ev("drums");
    for (s = 64u; s < 96u; s++) {
        uint32_t b = s % 16u, l = s - 64u;
        until(stp(s));
        if (b % 4u == 0u) grid_hit(&trk[3], s % 64u, LK, 1);
        if (l >= 4u && b % 2u == 1u) grid_hit(&trk[3], s % 64u, LCH, 1);
        if (l >= 8u && (b == 4u || b == 12u)) { grid_hit(&trk[3], s % 64u, LS, 1); grid_hit(&trk[3], s % 64u, LCP, 1); }
        if (l >= 16u && b % 4u == 2u) grid_hit(&trk[3], s % 64u, LOH, 1);
        ui.force = 1;
    }
    for (k = 0; k < 4u; k++) drum_bar(16u * k, 0);            /* (the rest of the loop the same) */

    /* bars 6..7: the song view: the genre-inspired patterns looked through, none loaded */
    until_bar(6.0);
    ev("patterns");
    btn_down(B_SEQ);
    until_bar(6.35);
    clicks(EN_K1, 2);                                          /* EBM */
    for (k = 0; k < 5u; k++) { until_bar(6.6 + k * 0.17); clicks(EN_K1, 1); }   /* DARKWAVE SYNTHPOP INDUSTRL GATED80S ECLASH */
    until_bar(7.6);
    clicks(EN_K1, -7);                                         /* back: nothing picked */
    btn_up(B_SEQ); step16();
    until_bar(7.92);
    press(B_HOME);                                             /* (a button: closes the view; nothing picked, nothing loads) */

    /* bars 8..9: the pad and the arp in; PRESETS on the pad's track */
    until_bar(8.0 - 0.03);
    pad_arp(0, 0);
    ev("full");
    sel_track(1);
    ev("presets");
    for (k = 0; k < 3u; k++) { until_bar(8.3 + k * 0.35); clicks(EN_PRESET, 1); }
    until_bar(9.75);
    clicks(EN_PRESET, -3);

    /* bars 10..13: the drop: HOME, a world a bar */
    until_bar(10.0);
    ev("drop");
    until_bar(11.0); song.g[G_WORLD] = 9;  ui.force = 1;
    until_bar(12.0); song.g[G_WORLD] = 16; ui.force = 1; ev("worlds");
    until_bar(13.0); song.g[G_WORLD] = 24; ui.force = 1;

    /* bars 14..17: circuit bends on the drums, a bar each: STUTTER REVERSE BIT ROT SHUFFLE, then CLEAN */
    until_bar(13.85);
    sel_track(3);
    song.g[G_WORLD] = 25; ui.force = 1;
    until_bar(14.0 - 0.12);
    clicks(EN_ALGO, 6);  ev("bend");
    until_bar(15.0 - 0.04); clicks(EN_ALGO, -1);
    until_bar(16.0 - 0.27); clicks(EN_ALGO, 8);
    until_bar(17.0 - 0.13); clicks(EN_ALGO, -4);
    until_bar(18.0 - 0.3);  clicks(EN_ALGO, -9);
    ev("bend_end");

    /* bars 18..21: PERFORM: bass and drums out, a sweep, drums back, a fill, bass back */
    until_bar(18.0);
    ev("perform");
    btn_down(B_HOME);
    until_bar(18.3);
    key_down(white(0)); step16(); key_up(white(0)); step16();
    key_down(white(3)); step16(); key_up(white(3)); step16();
    ev("mutes");
    until_bar(19.0);
    key_down(key_at(1, 0));
    ev("sweep");
    until_bar(20.5);
    key_up(key_at(1, 0)); step16();
    key_down(white(3)); step16(); key_up(white(3)); step16();
    until_bar(21.0);
    key_down(key_at(1, 8)); step16(); key_up(key_at(1, 8)); step16();
    ev("fill");
    until_bar(21.9);
    key_down(white(0)); step16(); key_up(white(0)); step16();
    btn_up(B_HOME); step16();

    /* bars 22..23: the song built: a chorus written after the verse, five sections, an arrangement */
    until_bar(22.0);
    ev("song");
    for (k = 0; k < 4u; k++) trk[k].p[P_SLEN] = 128;         /* (the loop goes on: bars 1-4 until the song starts) */
    for (s = 64u; s < 128u; s++) bass_step(s);
    for (k = 0; k < 4u; k++) drum_bar(64u + 16u * k, 1);
    pad_arp(64u, 1);
    for (k = 0; k < 4u; k++) trk[k].p[P_SLEN] = 64;
    btn_down(B_SEQ);
    while (!ow.seq_view) step16();                             /* (held: the song view opens) */
    ev("song_view");
    clicks(EN_SELECT, 1);                                      /* SECTIONS */
    arr_defaults();
    arr.mode = ARR_SEQ;                                        /* (built while the loop plays on) */
    {
        static const arr_sec_t SEC[5] = {{0, 2, 0, 0}, {0, 4, 1, 0}, {4, 4, 3, 0}, {6, 2, 5, 0}, {2, 2, 11, 0}};
        for (k = 0; k < 5u; k++) { until_bar(22.35 + 0.17 * k); arr.sec[k] = SEC[k]; ui.force = 1; }   /* INTRO VERSE CHORUS BREAK OUTRO */
    }
    until_bar(23.2);
    clicks(EN_SELECT, 1);                                      /* ARRANGE */
    until_bar(23.35); arr.row[0] = (arr_row_t){0, 1, 2u | 4u, ARR_FFILL}; arr.nrow = 1; ui.force = 1;   /* INTRO: no pad, no arp; a fill */
    until_bar(23.55); arr.row[1] = (arr_row_t){2, 1, 0, 0}; arr.nrow = 2; ui.force = 1;                /* CHORUS */
    until_bar(23.75); arr.row[2] = (arr_row_t){3, 1, 1u | 8u, 0}; arr.nrow = 3; arr.end = ARR_STOP; ui.force = 1;   /* BREAK: no bass, no drums */
    until_bar(24.0 - 0.06);
    for (k = 0; k < 4u; k++) trk[k].p[P_SLEN] = 128;         /* the song from the top, through its rows */
    arr.mode = ARR_SONG;
    ar.qrow = 1;                                               /* (row 1 from its start at the next bar line) */
    ev("song_play");
    until_bar(24.5); printf("  bar 24.5: material bar %u, row %u\n", (unsigned)(trk[0].seq_idx / 16u), ar.row);

    /* bars 24..31: the song plays INTRO (2), CHORUS (4), BREAK (2), END (stops at bar 32) */
    until_bar(26.0);
    btn_up(B_SEQ); step16();
    press(B_HOME);
    ev("song_home");
    until_bar(28.5); printf("  bar 28.5: material bar %u, row %u\n", (unsigned)(trk[0].seq_idx / 16u), ar.row);
    until_bar(31.9); printf("  bar 31.9: playing %d\n", song.playing);
    until_bar(32.0 + 0.1);
    printf("  bar 32.1: playing %d\n", song.playing);
    ev("stop");
    until(now() + 4.2);
    ev("end");

    snprintf(p, sizeof p, "%s/audio.wav", dir);
    {
        FILE *f = fopen(p, "wb");
        uint32_t n = (uint32_t)(n_smp * 2u), sr = FS, br = FS * 4u, ds = n * 2u, rs = 36u + ds, s16 = 16;
        uint16_t ch = 2, ba = 4, bps = 16, fmt = 1;
        fwrite("RIFF", 1, 4, f); fwrite(&rs, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&s16, 4, 1, f);
        fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f);
        fwrite(&bps, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&ds, 4, 1, f); fwrite(pcm, 2, n, f); fclose(f);
    }
    fprintf(f_ev, "%.4f\tplay_at\n%.6f\tbar_len\n", t_play, BAR);
    fclose(f_ev); fclose(f_rgb);
    printf("zz_video: %.2f s, %u frames, play at %.3f s, playing at the end: %d\n", now(), (unsigned)n_cap, t_play, song.playing);
    return 0;
}
