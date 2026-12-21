/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 21): round 2 of the EBM song ideas. The user on round 1: the drums and bass are good, "the chords and
 * top are very video game or techno anthem.. they sound dated". So the first three ideas keep their bass and drums
 * (zz_ideas.c, written with full = 0) and get new parts in the chords' and the top line's places, written the way EBM
 * writes them: no triads and no chord progression; single notes, octaves and fifths; a dark pedal; metal and noise
 * hits played as percussion; short shouted calls; the half step above the root; a counter-sequence. Several of each,
 * rendered one at a time (stems), for the user to pick by ear. Not part of the suite:
 *   zz_ideas2 OUT.wav SONG CV TV [MUTE]
 *     SONG 0..2; CV the chords' place variant, TV the top's (-1: empty); MUTE a mask of tracks set silent
 *     (1 bass, 2 chords, 4 top, 8 kit), for the stems */
#define ZZ_IDEAS_NO_MAIN 1
#include "zz_ideas.c"

typedef struct { const char *snd; int lvl; void (*w)(uint32_t k, int part, const uint8_t *r, uint32_t h); const char *what; } var_t;

static uint32_t wr_note(uint32_t k, uint32_t s, uint32_t a, uint32_t b, uint32_t len, uint32_t vel, uint32_t fl)
{
    uint8_t n[2] = {(uint8_t)a, (uint8_t)b};
    note_at(&trk[k], s, n, b ? 2u : 1u, len, vel);
    trk[k].step[s].flags |= (uint8_t)fl;
    return s + len;
}

/* --- the chords' place ------------------------------------------------------------------------------------------- */

/* root and octave, stabbed on the off-16ths (the "e" of 1, the "a" of 2), the chorus adds the "and" of 3 */
static void c_octstab(uint32_t k, int part, const uint8_t *r, uint32_t h)
{
    uint32_t b; (void)h;
    for (b = 0; b < 4u; b++) {
        uint32_t s0 = b * 16u, n = r[b] + 24u;
        wr_note(k, s0 + 1u, n, n + 12u, 1, 120, SF_ACCENT);
        wr_note(k, s0 + 7u, n, n + 12u, 1, 100, 0);
        if (part) wr_note(k, s0 + 10u, n, n + 12u, 1, 108, 0);
        if (part && b % 2u) wr_note(k, s0 + 14u, n, 0, 1, 96, 0);
    }
}
/* a pedal: the section's home note and its fifth held under everything, whatever the bass does */
static void c_pedal(uint32_t k, int part, const uint8_t *r, uint32_t h)
{
    uint32_t b; (void)part; (void)h;
    for (b = 0; b < 4u; b++) wr_note(k, b * 16u, r[0] + 24u, r[0] + 31u, 16, 100, 0);
}
/* metal: one hit, high, played like percussion (the "and" of 1 and 3; the chorus every "and", a flam before bar 4) */
static void c_metal(uint32_t k, int part, const uint8_t *r, uint32_t h)
{
    uint32_t b, s; (void)r;
    for (b = 0; b < 4u; b++)
        for (s = 2u; s < 16u; s += 4u) {
            if (!part && (s == 6u || s == 14u)) continue;
            wr_note(k, b * 16u + s, h + 36u, 0, 1, s == 2u ? 120u : 98u, s == 2u ? SF_ACCENT : 0u);
        }
    if (part) wr_note(k, 63u, h + 36u, 0, 1, 90, RATCH(3));
}
/* fifths: root and fifth with the bass, cut short on 1 and the "a" of 2 (no third: neither happy nor sad) */
static void c_fifths(uint32_t k, int part, const uint8_t *r, uint32_t h)
{
    uint32_t b; (void)h;
    for (b = 0; b < 4u; b++) {
        uint32_t n = r[b] + 24u;
        wr_note(k, b * 16u, n, n + 7u, 3, 116, SF_ACCENT);
        wr_note(k, b * 16u + 7u, n, n + 7u, part ? 3u : 1u, 100, 0);
    }
}

/* --- the top's place ---------------------------------------------------------------------------------------------- */

/* a shout: three short calls on the root and a held one (the verse: bars 2 and 4 only; the chorus: every bar, the
 * last call an octave up) */
static void t_shout(uint32_t k, int part, const uint8_t *r, uint32_t h)
{
    uint32_t b; (void)r;
    for (b = 0; b < 4u; b++) {
        uint32_t s0 = b * 16u, n = h + 36u;
        if (!part && b % 2u == 0u) continue;
        wr_note(k, s0, n, 0, 2, 120, SF_ACCENT);
        wr_note(k, s0 + 3u, n, 0, 2, 108, 0);
        wr_note(k, s0 + 6u, n, 0, 2, 108, 0);
        wr_note(k, s0 + 8u, part && b == 3u ? n + 12u : n, 0, 5, 116, SF_ACCENT);
    }
}
/* the half step: the root, then the note a half step above it pressing on it, and back (verse: bars 2 and 4) */
static void t_half(uint32_t k, int part, const uint8_t *r, uint32_t h)
{
    uint32_t b; (void)r;
    for (b = 0; b < 4u; b++) {
        uint32_t s0 = b * 16u, n = h + 24u;
        if (!part && b % 2u == 0u) continue;
        wr_note(k, s0, n, 0, 4, 116, SF_ACCENT);
        wr_note(k, s0 + 6u, n + 1u, 0, 6, 110, 0);
        wr_note(k, s0 + 12u, n, 0, part ? 4u : 2u, 100, 0);
    }
}
/* a counter-sequence: 3 + 3 + 2 against the bass's 4, with the bar's root, the 2nd and 4th notes of each bar an
 * octave up (the verse from bar 2) */
static void t_counter(uint32_t k, int part, const uint8_t *r, uint32_t h)
{
    static const uint8_t S[6] = {0, 3, 6, 8, 11, 14}, U[6] = {0, 12, 0, 12, 0, 0};
    uint32_t b, j; (void)h;
    for (b = 0; b < 4u; b++) {
        if (!part && b == 0u) continue;
        for (j = 0; j < 6u; j++)
            wr_note(k, b * 16u + S[j], r[b] + 36u + U[j], 0, 1, j == 0u || j == 3u ? 120u : 92u, j == 0u ? SF_ACCENT : 0u);
    }
}
/* a chant: one low held voice on the section's home note, two bars on, two off (the chorus: every bar, re-struck) */
static void t_chant(uint32_t k, int part, const uint8_t *r, uint32_t h)
{
    uint32_t b; (void)h;
    for (b = 0; b < 4u; b++) {
        if (!part && b % 2u) continue;
        wr_note(k, b * 16u, r[0] + 24u, 0, part ? 14u : 16u, 110, 0);
    }
}

typedef struct { const uint8_t *vr, *cr; uint32_t h; var_t cv[4], tv[4]; } song2_t;

static const uint8_t VR0[4] = {33, 33, 29, 31}, CR0[4] = {26, 26, 29, 28};
static const uint8_t VR1[4] = {28, 28, 31, 26}, CR1[4] = {24, 24, 26, 23};
static const uint8_t VR2[4] = {26, 26, 22, 24}, CR2[4] = {19, 19, 22, 21};

static const song2_t SONGS[3] = {
    {VR0, CR0, 33, {{"COLD STAB", 97, c_octstab, "octave stabs"}, {"DARK DRONE", 96, c_pedal, "pedal"},
                    {"METAL PLATE", 102, c_metal, "metal hits"}, {"OB BRASS", 102, c_fifths, "fifths"}},
                   {{"RAW NERVE", 96, t_shout, "shout"}, {"OB BRASS", 107, t_half, "half step"},
                    {"GHOST SEQ", 103, t_counter, "counter-sequence"}, {"MONK CHANT", 108, t_chant, "chant"}}},
    {VR1, CR1, 28, {{"DARK BRASS", 114, c_octstab, "octave stabs"}, {"IRON DRONE", 97, c_pedal, "pedal"},
                    {"MACHINE", 103, c_metal, "metal hits"}, {"JUNO BRASS", 103, c_fifths, "fifths"}},
                   {{"JP RAW", 102, t_shout, "shout"}, {"MONO SYNC", 98, t_half, "half step"},
                    {"SEQ BASS", 97, t_counter, "counter-sequence"}, {"DEAD CHOIR", 109, t_chant, "chant"}}},
    {VR2, CR2, 26, {{"IRON STAB", 117, c_octstab, "octave stabs"}, {"DRONE FIFTHS", 96, c_pedal, "pedal"},
                    {"IRON SCRAPE", 121, c_metal, "metal hits"}, {"JP STAB", 111, c_fifths, "fifths"}},
                   {{"OB SCREAM", 103, t_shout, "shout"}, {"JP BITE", 106, t_half, "half step"},
                    {"EBM SEQ", 100, t_counter, "counter-sequence"}, {"GHOST CHOIR", 109, t_chant, "chant"}}},
};

static const song2_t *g_s;
static int g_cv, g_tv;
static void write2(int part, int full)
{
    const uint8_t *r;
    uint32_t h;
    IDEAS[g_s - SONGS].write(part, 0);                         /* bass and drums as in round 1, tracks 1 and 2 cleared */
    if (!full) return;
    r = part ? g_s->cr : g_s->vr;
    h = r[0];
    if (g_cv >= 0) g_s->cv[g_cv].w(1, part, r, h);
    if (g_tv >= 0) g_s->tv[g_tv].w(2, part, r, h);
}

int main(int argc, char **argv)
{
    static int32_t o[2u * CTL];
    const idea_t *id;
    int16_t *pcm;
    uint32_t i, b, nb, k, bar_b, mute;
    uint64_t n = 0;
    FILE *f;
    if (argc < 5) { printf("zz_ideas2 OUT.wav SONG CV TV [MUTE]\n"); return 1; }
    g_s = &SONGS[(uint32_t)atoi(argv[2]) % 3u];
    id = &IDEAS[g_s - SONGS];
    g_cv = atoi(argv[3]); g_tv = atoi(argv[4]);
    mute = argc > 5 ? (uint32_t)atoi(argv[5]) : 0u;
    ui_power_on();
    song.batt_raw = 700;
    song.master_q12 = MASTER_FULL * 3 / 4;
    if (!sound(0, id->snd[0]) || !sound(3, id->snd[3])) return 1;
    if (!sound(1, g_cv >= 0 ? g_s->cv[g_cv].snd : id->snd[1])) return 1;
    if (!sound(2, g_tv >= 0 ? g_s->tv[g_tv].snd : id->snd[2])) return 1;
    if (getenv("SND1") && !sound(1, getenv("SND1"))) return 1;          /* try another sound in a place */
    if (getenv("SND2") && !sound(2, getenv("SND2"))) return 1;
    trk[0].p[P_LEVEL] = (int16_t)id->lvl[0];
    trk[3].p[P_LEVEL] = (int16_t)id->lvl[3];
    trk[1].p[P_LEVEL] = (int16_t)(g_cv >= 0 ? g_s->cv[g_cv].lvl : 0);
    trk[2].p[P_LEVEL] = (int16_t)(g_tv >= 0 ? g_s->tv[g_tv].lvl : 0);
    if (getenv("L1")) trk[1].p[P_LEVEL] = (int16_t)atoi(getenv("L1"));
    if (getenv("L2")) trk[2].p[P_LEVEL] = (int16_t)atoi(getenv("L2"));
    for (k = 0; k < 4u; k++) if (mute >> k & 1u) trk[k].p[P_LEVEL] = 0;
    song.g[G_BPM] = (int16_t)id->bpm;
    for (k = 0; k < 4u; k++) trk[k].p[P_SLEN] = 64;
    write2(0, 0);
    press(B_PLAY);
    bar_b = (uint32_t)(240.0 / id->bpm * FS / CTL);
    nb = 16u * bar_b + FS * 3u / CTL;
    pcm = calloc((size_t)nb * CTL * 2u, sizeof *pcm);
    for (b = 0; b < nb; b++) {
        if (b == 4u * bar_b - 4u) write2(0, 1);
        if (b == 8u * bar_b - 4u) write2(1, 1);
        if (b == 12u * bar_b - 4u) write2(2, 1);
        if (b == 16u * bar_b) press(B_PLAY);
        memset(o, 0, sizeof o);
        mix_block(o, CTL);
        for (i = 0; i < 2u * CTL; i++) { int32_t v = o[i] >> 1; pcm[n++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
        if (b % 200u == 0u) frame();
    }
    f = fopen(argv[1], "wb");
    {
        uint32_t ds = (uint32_t)n * 2u, rs = 36u + ds, sr = FS, br = FS * 4u, s16 = 16; uint16_t ch = 2, ba = 4, bps = 16, fmt = 1;
        fwrite("RIFF", 1, 4, f); fwrite(&rs, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&s16, 4, 1, f);
        fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f);
        fwrite(&bps, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&ds, 4, 1, f); fwrite(pcm, 2, n, f); fclose(f);
    }
    printf("zz_ideas2: %s (%s, %s / %s)\n", argv[1], id->name, g_cv >= 0 ? g_s->cv[g_cv].what : "-", g_tv >= 0 ? g_s->tv[g_tv].what : "-");
    return 0;
}
