/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 18): the kits against the synths at the default VOLUME. Every kit plays a beat (kick on the beats,
 * snare on 2 and 4, closed hats in 8ths), every library sound a part by its bank (basses and leads: an 8th line;
 * pads, choirs, drones, dream: a held chord; the rest: quarter-note chords), 4 s at 120 BPM after the sound settles.
 * Each as OUT/<kind>_<NNN>.wav and OUT/index.tsv (file, kind, bank, name); tools: ffmpeg's ebur128 gives LUFS.
 *   zz_levels OUTDIR */
#define ZZ_EBM_NO_MAIN 1
#include "zz_ebm.c"

static int16_t pcm[2u * 44100u * 6u];

static void rec(const char *path, double sec)
{
    static int32_t o[2u * CTL];
    uint32_t b, i, nb = (uint32_t)(sec * FS / CTL), n = 0;
    for (b = 0; b < nb; b++) {
        memset(o, 0, sizeof o);
        mix_block(o, CTL);
        if (b % 40u == 0u) frame();
        for (i = 0; i < 2u * CTL && n < sizeof pcm / sizeof pcm[0]; i++) { int32_t v = o[i] >> 1; pcm[n++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
    }
    {
        FILE *f = fopen(path, "wb");
        uint32_t ds = n * 2u, rs = 36u + ds, sr = FS, br = FS * 4u, s16 = 16; uint16_t ch = 2, ba = 4, bps = 16, fmt = 1;
        fwrite("RIFF", 1, 4, f); fwrite(&rs, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&s16, 4, 1, f); fwrite(&fmt, 2, 1, f);
        fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bps, 2, 1, f);
        fwrite("data", 1, 4, f); fwrite(&ds, 4, 1, f); fwrite(pcm, 2, n, f); fclose(f);
    }
}
static void clear_all(void)
{
    uint32_t k, s;
    for (k = 0; k < 4u; k++) { trk[k].p[P_SLEN] = 32; for (s = 0; s < 64u; s++) step_clear(&trk[k].step[s]), trk[k].step[s].time = ST_REST; trk[k].p[P_LEVEL] = 0; }
}
static void settle(void)
{
    static int32_t o[2u * CTL];
    uint32_t b;
    for (b = 0; b < FS / CTL; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); if (b % 40u == 0u) frame(); }
}

int main(int argc, char **argv)
{
    const char *d = argc > 1 ? argv[1] : "build/levels";
    static const char *BANK[14] = {"DRIVE", "DIRTY", "MELODIC", "SUB", "LEAD", "ANTHEM", "HARD LEAD", "PAD", "STABS",
                                   "PLUCKS", "CHOIR", "DREAM", "HARSH", "DRONE"};
    static const uint8_t CH[4] = {57, 60, 64, 67}, LINE[8] = {45, 45, 57, 45, 48, 45, 52, 43};
    char p[512];
    uint32_t q, s, k, n = 0;
    FILE *ix;
    snprintf(p, sizeof p, "%s/index.tsv", d);
    ix = fopen(p, "w");
    ui_power_on();
    song.batt_raw = 700;
    song.master_q12 = MASTER_FULL * 3 / 4;
    song.g[G_BPM] = 120;
    clear_all();
    press(B_PLAY);                                            /* (the transport runs throughout; each sound swapped in) */
    for (q = 0; q < ENGINES[ENGI_DRUM]->npresets; q++) {     /* the kits: track 4 */
        const char *nm = ENGINES[ENGI_DRUM]->presets[q].name;
        clear_all();
        set_engine_of(&trk[3], ENGI_DRUM); apply_preset_to(&trk[3], q); 
        trk[3].p[P_LEVEL] = 104;
        for (s = 0; s < 32u; s++) {
            if (s % 4u == 0u) grid_hit(&trk[3], s, LK, 1);
            if (s % 16u == 4u || s % 16u == 12u) grid_hit(&trk[3], s, LS, 1);
            if (s % 2u == 0u) grid_hit(&trk[3], s, LCH, 1);
        }
        settle();
        snprintf(p, sizeof p, "%s/kit_%03u.wav", d, (unsigned)q);
        rec(p, 4.0);
        if (q < 4u) { uint32_t pk = 0, j; for (j = 0; j < 2u * FS * 4u; j++) if ((uint32_t)abs(pcm[j]) > pk) pk = (uint32_t)abs(pcm[j]);
            printf("kit %u %s: peak %u playing %d lvl %d eng %u/%u quiet %u seq_idx %u slen %d\n", (unsigned)q, nm, pk, song.playing, trk[3].p[P_LEVEL], trk[3].engine, trk[3].eng_req, ow_quiet, (unsigned)trk[3].seq_idx, trk[3].p[P_SLEN]); }
        fprintf(ix, "kit_%03u.wav\tkit\tKITS\t%s\n", (unsigned)q, nm);
        n++;
    }
    for (q = 0; q < OW_NLIST; q++) {                          /* the library: track 1 */
        uint32_t e = OW_LIST[q][1], pi = OW_LIST[q][2], cat = OW_LIST[q][0];
        int held = cat == 7u || cat == 10u || cat == 11u || cat == 13u, line = cat <= 6u;
        clear_all();
        set_engine_of(&trk[0], e); apply_preset_to(&trk[0], pi); 
        trk[0].p[P_LEVEL] = 104;
        if (held)
            for (k = 0; k < 2u; k++) note_at(&trk[0], 16u * k, CH, 4, 16, 100);
        else if (line)
            for (s = 0; s < 32u; s += 2u) { uint8_t nn = (uint8_t)(LINE[(s / 2u) % 8u] + (cat <= 3u ? 0u : 12u)); note_at(&trk[0], s, &nn, 1, 2, s % 4u ? 95u : 115u); }
        else
            for (s = 0; s < 32u; s += 4u) note_at(&trk[0], s, CH, 3, 2, 105);
        settle();
        snprintf(p, sizeof p, "%s/syn_%03u.wav", d, (unsigned)q);
        rec(p, 4.0);
        fprintf(ix, "syn_%03u.wav\tsynth\t%s\t%s\n", (unsigned)q, BANK[cat % 14u], ENGINES[e % NENGINES]->presets[pi].name);
        n++;
    }
    fclose(ix);
    printf("zz_levels: %u recordings in %s\n", (unsigned)n, d);
    return 0;
}
