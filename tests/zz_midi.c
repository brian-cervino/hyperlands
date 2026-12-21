/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 21): a song written by the user in a DAW, played by the firmware's own sequencer. The MIDI file
 * (16th grid, at most 4 notes a step, the drums on GM notes) becomes a step list (fm1-sk/video/<song>/seq.txt, made
 * by a short script from the MIDI); this plays it on the four tracks with the sounds and effects given, for stems:
 *   zz_midi SEQ.txt OUT.wav BPM BARS
 * env: SND0..SND3 the tracks' sounds (bass, lead, stab / pad, kit), L0..L3 their VOLUME, MUTE a mask of tracks set
 * silent (1 2 4 8), FX0..FX3 "DRIVE,CHORUS,DELAY,REVERB,SPREAD" floors on the sound's own sends (the larger is kept),
 * DRY=1 no sends at all (for measuring), GFX the song's shared effects "CTYPE,CRATE,CDEPTH,DTYPE,DTIME,DFDBK,DCOLOR,DMIX,RTYPE,RSIZE,RDAMP".
 * seq.txt: "N track step len vel accent n note.." for a synth track, "D step lane accent" for a drum hit. Not part of
 * the suite. */
#define ZZ_EBM_NO_MAIN 1
#include "zz_ebm.c"

static int csv(const char *s, int *v, int n)
{
    int i = 0;
    while (s && *s && i < n) { v[i++] = atoi(s); while (*s && *s != ',') s++; if (*s) s++; }
    return i;
}

int main(int argc, char **argv)
{
    static int32_t o[2u * CTL];
    static const uint8_t GID[11] = {G_CTYPE, G_CRATE, G_CDEPTH, G_DTYPE, G_DTIME, G_DFDBK, G_DCOLOR, G_DMIX, G_RTYPE, G_RSIZE, G_RDAMP};
    int gfx[11] = {1, 40, 60, 1, 10, 45, 70, 90, 2, 75, 55};   /* WIDE chorus, PING-PONG 1/8D, HALL */
    int16_t *pcm;
    uint32_t i, b, nb, k, s, bar_b, mute, bars;
    uint64_t n = 0;
    double bpm;
    char line[256], nm[8];
    FILE *f;
    if (argc < 5) { printf("zz_midi SEQ.txt OUT.wav BPM BARS\n"); return 1; }
    bpm = atof(argv[3]); bars = (uint32_t)atoi(argv[4]);
    mute = getenv("MUTE") ? (uint32_t)atoi(getenv("MUTE")) : 0u;
    ui_power_on();
    song.batt_raw = 700;
    song.master_q12 = MASTER_FULL * 3 / 4;
    for (k = 0; k < 4u; k++) {
        static const char *DEF[4] = {"SEQ BASS", "JP LEAD", "OB BRASS", "ANALOG 80"};
        const char *v;
        int fx[5] = {0, 0, 0, 0, 0};
        nm[0] = 'S'; nm[1] = 'N'; nm[2] = 'D'; nm[3] = (char)('0' + k); nm[4] = 0;
        v = getenv(nm);
        if (!sound(k, v && *v ? v : DEF[k])) return 1;
        nm[0] = 'F'; nm[1] = 'X'; nm[2] = (char)('0' + k); nm[3] = 0;
        if (csv(getenv(nm), fx, 5)) {
            for (i = 0; i < 4u; i++) if (trk[k].p[P_DIST + i] < fx[i]) trk[k].p[P_DIST + i] = (int16_t)fx[i];
            if (trk[k].p[P_SPRD] < fx[4]) trk[k].p[P_SPRD] = (int16_t)fx[4];
        }
        if (getenv("DRY")) for (i = 0; i < 4u; i++) trk[k].p[P_DIST + i] = 0;   /* no sends: for measuring */
        nm[0] = 'L'; nm[1] = (char)('0' + k); nm[2] = 0;
        trk[k].p[P_LEVEL] = (int16_t)(getenv(nm) ? atoi(getenv(nm)) : 100);
        if (mute >> k & 1u) trk[k].p[P_LEVEL] = 0;
        for (s = 0; s < TSTEP; s++) step_clear(&trk[k].step[s]), trk[k].step[s].time = ST_REST;
        trk[k].p[P_SLEN] = (int16_t)(bars * 16u);
    }
    csv(getenv("GFX"), gfx, 11);
    for (i = 0; i < 11u; i++) song.g[GID[i]] = (int16_t)gfx[i];
    song.g[G_BPM] = (int16_t)bpm;
    f = fopen(argv[1], "r");
    if (!f) { printf("zz_midi: no %s\n", argv[1]); return 1; }
    while (fgets(line, sizeof line, f)) {
        unsigned a[12] = {0};
        if (line[0] == 'N' && sscanf(line + 1, "%u %u %u %u %u %u %u %u %u %u", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6], &a[7], &a[8], &a[9]) >= 7) {
            uint8_t nn[4];
            for (i = 0; i < a[5] && i < 4u; i++) nn[i] = (uint8_t)a[6 + i];
            note_at(&trk[a[0]], a[1], nn, a[5], a[2], a[3]);
            if (a[4]) trk[a[0]].step[a[1]].flags |= SF_ACCENT;
        } else if (line[0] == 'D' && sscanf(line + 1, "%u %u %u", &a[0], &a[1], &a[2]) == 3) {
            grid_hit(&trk[3], a[0], a[1], 1);
            if (a[2]) grid_acc(&trk[3], a[0], a[1], 1);
        }
    }
    fclose(f);
    press(B_PLAY);
    bar_b = (uint32_t)(240.0 / bpm * FS / CTL);
    nb = bars * bar_b + FS * 4u / CTL;
    pcm = calloc((size_t)nb * CTL * 2u, sizeof *pcm);
    for (b = 0; b < nb; b++) {
        if (b == bars * bar_b) press(B_PLAY);
        memset(o, 0, sizeof o);
        mix_block(o, CTL);
        for (i = 0; i < 2u * CTL; i++) { int32_t v = o[i] >> 1; pcm[n++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
        if (b % 200u == 0u) frame();
    }
    f = fopen(argv[2], "wb");
    {
        uint32_t ds = (uint32_t)n * 2u, rs = 36u + ds, sr = FS, br = FS * 4u, s16 = 16; uint16_t ch = 2, ba = 4, bps = 16, fmt = 1;
        fwrite("RIFF", 1, 4, f); fwrite(&rs, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&s16, 4, 1, f);
        fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f);
        fwrite(&bps, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&ds, 4, 1, f); fwrite(pcm, 2, n, f); fclose(f);
    }
    printf("zz_midi: %s\n", argv[2]);
    return 0;
}
