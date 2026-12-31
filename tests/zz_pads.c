/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 18): pad + arpeggio options over option B (INDUSTRIAL GRIT, ANALOG 80) for the overview video.
 *   zz_pads OUT.wav "PAD" "ARP" [LVL]   8 bars at 126: drums, bass and the arp (the FM-1's ARP on held chords), then the pad
 *   SOLO=k: only track k */
#define ZZ_EBM_NO_MAIN 1
#include "zz_ebm.c"

static const uint8_t ROOTS[4] = {40, 40, 36, 38};
static const uint8_t PADV[4][4] = {{52, 59, 64, 67}, {52, 59, 64, 67}, {48, 55, 64, 67}, {50, 57, 62, 66}};   /* Em, Em, C(add9-less), D */
static const uint8_t ARPV[4][3] = {{64, 67, 71}, {64, 67, 71}, {60, 64, 67}, {62, 66, 69}};

void parts(int pad_on)
{
    uint32_t s, k;
    for (k = 0; k < 4u; k++) { trk[k].p[P_SLEN] = 64; for (s = 0; s < 64u; s++) step_clear(&trk[k].step[s]), trk[k].step[s].time = ST_REST; }
    for (s = 0; s < 64u; s++) { uint8_t n = (uint8_t)(ROOTS[s / 16u] + (s % 4u == 3u ? 12u : 0u)); note_at(&trk[0], s, &n, 1, 1, s % 4u == 0u ? 120u : s % 2u ? 88u : 100u); }
    for (s = 0; s < 64u; s++) {
        uint32_t b = s % 16u;
        if (b % 4u == 0u) grid_hit(&trk[3], s, LK, 1);
        if (b == 4u || b == 12u) { grid_hit(&trk[3], s, LS, 1); grid_hit(&trk[3], s, LCP, 1); }
        if (b % 2u == 1u) grid_hit(&trk[3], s, LCH, 1);
        if (b % 4u == 2u) grid_hit(&trk[3], s, LOH, 1);
    }
    for (k = 0; k < 4u; k++) note_at(&trk[2], 16u * k, ARPV[k], 3, 16, 100);
    if (pad_on) for (k = 0; k < 4u; k++) note_at(&trk[1], 16u * k, PADV[k], 4, 16, 96);
}

#ifndef ZZ_PADS_NO_MAIN
int main(int argc, char **argv)
{
    static int32_t o[2u * CTL];
    int16_t *pcm; uint32_t i, b, nb, k; uint64_t n = 0; double bpm = 126; FILE *f;
    if (argc < 4) return 1;
    ui_power_on();
    song.batt_raw = 700; song.master_q12 = MASTER_FULL * 3 / 4; song.g[G_BPM] = 126;
    if (!sound(0, "INDUSTRIAL GRIT") | !sound(1, argv[2]) | !sound(2, argv[3]) | !sound(3, "ANALOG 80")) return 1;
    trk[2].p[P_AMODE] = 1; trk[2].p[P_ARATE] = 2; trk[2].p[P_AOCT] = 2; trk[2].p[P_AGATE] = 70;
    {
        const char *l = argc > 4 ? argv[4] : "118,110,110,92";
        for (k = 0; k < 4u; k++) { trk[k].p[P_LEVEL] = (int16_t)atoi(l); while (*l && *l != ',') l++; if (*l) l++; }
    }
    if (getenv("SOLO")) { uint32_t so = (uint32_t)atoi(getenv("SOLO")); for (k = 0; k < 4u; k++) if (k != so) trk[k].p[P_LEVEL] = 0; }
    parts(0);
    press(B_PLAY);
    nb = (uint32_t)(8 * 240.0 / bpm * FS / CTL) + FS * 2u / CTL;
    pcm = calloc((size_t)nb * CTL * 2u, sizeof *pcm);
    for (b = 0; b < nb; b++) {
        if (b == (uint32_t)(4 * 240.0 / bpm * FS / CTL) - 4u) parts(1);
        if (b == (uint32_t)(8 * 240.0 / bpm * FS / CTL)) press(B_PLAY);
        memset(o, 0, sizeof o); mix_block(o, CTL);
        for (i = 0; i < 2u * CTL; i++) { int32_t v = o[i] >> 1; pcm[n++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
        if (b % 200u == 0u) frame();
    }
    f = fopen(argv[1], "wb");
    { uint32_t ds = (uint32_t)n * 2u, rs = 36u + ds, sr = FS, br = FS * 4u, s16 = 16; uint16_t ch = 2, ba = 4, bps = 16, fmt = 1;
      fwrite("RIFF", 1, 4, f); fwrite(&rs, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&s16, 4, 1, f); fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f);
      fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bps, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&ds, 4, 1, f); fwrite(pcm, 2, n, f); fclose(f); }
    return 0;
}
#endif
