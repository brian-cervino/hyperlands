/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 21): EBM song ideas for the overview video (the user: "make some new song ideas for the video .. with
 * our new sounds. Go very EBM": driving, not a video game). Four tracks as on the FM-1 (bass,
 * chords, top line, kit), 16th steps, accents, ratchets, slides and the ARP: nothing the device can't do. Each idea is a
 * 4-bar verse and a 4-bar chorus, played 16 bars: verse bass and drums, the verse, the chorus, the chorus with its fill.
 * Not part of the suite:
 *   zz_ideas OUT.wav N   (N: the idea, 0..3; SOLO=k one track only) */
#define ZZ_EBM_NO_MAIN 1
#include "zz_ebm.c"

enum { K, SN, CP, CH, OH, TM, RM, BL };                         /* the grid's lanes (eng_drum.c DRUM_LANE_NOTE) */

typedef struct {
    const char *name;
    double bpm;
    const char *snd[4];                                         /* bass, chords, top, kit */
    int arp;                                                    /* the top line through the ARP (UP, 1/16) */
    int lvl[4];                                                 /* the tracks' VOLUME (bass 1 dB under the kit, the
                                                                 * top 4, the chords 5: measured, Dec 21) */
    void (*write)(int part, int full);                          /* part 0 verse, 1 chorus, 2 chorus + fill */
} idea_t;

static void clr(uint32_t k) { uint32_t s; for (s = 0; s < 64u; s++) step_clear(&trk[k].step[s]), trk[k].step[s].time = ST_REST; }
static void n1(uint32_t k, uint32_t s, uint32_t note, uint32_t len, uint32_t vel, uint32_t fl)
{
    uint8_t n = (uint8_t)note;
    note_at(&trk[k], s, &n, 1, len, vel);
    trk[k].step[s].flags |= (uint8_t)fl;
}
static void ch3(uint32_t k, uint32_t s, uint32_t r, int minor, uint32_t len, uint32_t vel)   /* a triad on r */
{
    uint8_t n[3] = {(uint8_t)r, (uint8_t)(r + (minor ? 3u : 4u)), (uint8_t)(r + 7u)};
    note_at(&trk[k], s, n, 3, len, vel);
}
static void hit(uint32_t s, uint32_t l) { grid_hit(&trk[3], s, l, 1); }
static void acc(uint32_t s, uint32_t l) { grid_acc(&trk[3], s, l, 1); }
#define RATCH(x) ((uint32_t)((x) - 1u) << SF_RATCH_SH)

/* 1. STEEL MARCH, 124, A minor: the bass galloping (x.xx) under hammered stabs, an industrial kit */
static void w_steel(int part, int full)
{
    static const uint8_t VR[4] = {33, 33, 29, 31}, CR[4] = {26, 26, 29, 28};   /* A A F G / D D F E */
    static const int VM[4] = {1, 1, 0, 0}, CM[4] = {1, 1, 0, 0};
    uint32_t s, b, k;
    for (k = 0; k < 4u; k++) clr(k);
    for (s = 0; s < 64u; s++) {
        uint32_t r = part ? CR[s / 16u] : VR[s / 16u], q = s % 4u;
        if (q != 1u) n1(0, s, r + 12u + (q == 3u ? 12u : 0u), 1, q == 0u ? 124u : 96u, q == 0u ? SF_ACCENT : 0u);
    }
    for (b = 0; b < 4u; b++) {
        uint32_t s0 = b * 16u;
        hit(s0, K); hit(s0 + 4u, K); hit(s0 + 8u, K); hit(s0 + 12u, K);
        acc(s0 + 4u, SN); acc(s0 + 12u, SN);
        hit(s0 + 12u, CP);
        for (s = 0; s < 16u; s++) if (s % 2u == 0u) hit(s0 + s, CH); else if (part) hit(s0 + s, CH);
        hit(s0 + 2u, OH); hit(s0 + 10u, OH);
        if (b == 3u && part == 2) { hit(s0 + 13u, SN); hit(s0 + 14u, SN); acc(s0 + 15u, SN); hit(s0 + 14u, TM); hit(s0 + 15u, TM); }
        else if (b % 2u == 1u) hit(s0 + 15u, RM);
    }
    if (!full) return;
    for (b = 0; b < 4u; b++) {                                  /* stabs: the "e" of 1 and the "and" of 3; the chorus every offbeat */
        uint32_t r = (part ? CR[b] : VR[b]) + 24u; int m = part ? CM[b] : VM[b];
        if (part) for (s = 2u; s < 16u; s += 4u) ch3(1, b * 16u + s, r, m, 1, s == 2u ? 118u : 100u);
        else { ch3(1, b * 16u + 1u, r, m, 1, 118); ch3(1, b * 16u + 10u, r, m, 2, 104); }
    }
    {                                                           /* top: one note hammered, then answered a step lower */
        static const uint8_t T[][3] = {{0, 69, 2}, {3, 69, 1}, {6, 69, 2}, {9, 72, 1}, {10, 71, 2}, {12, 69, 3},
                                       {32, 69, 2}, {35, 69, 1}, {38, 69, 2}, {41, 67, 1}, {42, 65, 2}, {44, 64, 3}};
        static const uint8_t C[][3] = {{0, 74, 1}, {2, 74, 1}, {3, 74, 1}, {6, 77, 2}, {8, 76, 4}, {14, 72, 2},
                                       {32, 74, 1}, {34, 74, 1}, {35, 74, 1}, {38, 77, 2}, {40, 76, 3}, {44, 79, 4}};
        const uint8_t (*t)[3] = part ? C : T;
        for (k = 0; k < 12u; k++) n1(2, t[k][0], t[k][1], t[k][2], 112, k % 3u == 0u ? SF_ACCENT : 0u);
    }
}

/* 2. HEADLONG, 118, E minor: root and octave in unbroken 16ths, brass on 1 and the "and" of 2, the ARP running */
static void w_headlong(int part, int full)
{
    static const uint8_t VR[4] = {28, 28, 31, 26}, CR[4] = {24, 24, 26, 23};   /* E E G D / C C D B */
    static const int VM[4] = {1, 1, 0, 0}, CM[4] = {0, 0, 0, 1};
    uint32_t s, b, k;
    for (k = 0; k < 4u; k++) clr(k);
    for (s = 0; s < 64u; s++) {
        uint32_t r = (part ? CR[s / 16u] : VR[s / 16u]) + 12u;
        n1(0, s, r + (s % 2u ? 12u : 0u), 1, s % 4u == 0u ? 122u : s % 2u ? 84u : 100u, s % 8u == 0u ? SF_ACCENT : 0u);
    }
    for (b = 0; b < 4u; b++) {
        uint32_t s0 = b * 16u;
        for (s = 0; s < 16u; s += 4u) hit(s0 + s, K);
        acc(s0 + 4u, SN); hit(s0 + 4u, CP); acc(s0 + 12u, SN); hit(s0 + 12u, CP);
        for (s = 0; s < 16u; s += 2u) hit(s0 + s, CH);
        if (part) for (s = 2u; s < 16u; s += 4u) hit(s0 + s, OH);
        if (b == 3u && part == 2) { trk[3].step[s0 + 14u].flags |= RATCH(3); hit(s0 + 14u, SN); trk[3].step[s0 + 15u].flags |= RATCH(4); hit(s0 + 15u, SN); }
        else if (b == 1u || b == 3u) hit(s0 + 11u, SN);
    }
    if (!full) return;
    for (b = 0; b < 4u; b++) {                                  /* brass: 1 and the "and" of 2 (the chorus: and 4 as well) */
        uint32_t r = (part ? CR[b] : VR[b]) + 24u; int m = part ? CM[b] : VM[b];
        ch3(1, b * 16u, r, m, 2, 120);
        ch3(1, b * 16u + 6u, r, m, 2, 108);
        if (part) ch3(1, b * 16u + 14u, r, m, 1, 100);
    }
    for (b = 0; b < 4u; b++) {                                  /* the ARP's triad, an octave up, a bar each */
        uint32_t r = (part ? CR[b] : VR[b]) + 36u; int m = part ? CM[b] : VM[b];
        ch3(2, b * 16u, r, m, 16, 104);
    }
}

/* 3. COLD WIRE, 128, D minor: a sliding bass, a dark pad held, a screaming call in the chorus, the cold kit */
static void w_coldwire(int part, int full)
{
    static const uint8_t VR[4] = {26, 26, 22, 24}, CR[4] = {19, 19, 22, 21};   /* D D Bb C / G G Bb A */
    static const int VM[4] = {1, 1, 0, 0}, CM[4] = {1, 1, 0, 1};
    uint32_t s, b, k;
    for (k = 0; k < 4u; k++) clr(k);
    for (s = 0; s < 64u; s++) {
        uint32_t r = (part ? CR[s / 16u] : VR[s / 16u]) + 12u, q = s % 8u;
        static const int8_t OFF[8] = {0, 0, 12, 0, 0, 10, 12, 0};   /* (x x X x x  b7 X x) */
        n1(0, s, r + (uint32_t)OFF[q], 1, q == 0u ? 124u : q == 2u || q == 6u ? 110u : 86u,
           (q == 0u ? SF_ACCENT : 0u) | (q == 5u ? SF_SLIDE : 0u));
    }
    for (b = 0; b < 4u; b++) {
        uint32_t s0 = b * 16u;
        for (s = 0; s < 16u; s += 4u) hit(s0 + s, K);
        hit(s0 + 14u, K);
        acc(s0 + 4u, SN); acc(s0 + 12u, SN); hit(s0 + 12u, CP);
        for (s = 1u; s < 16u; s += 2u) hit(s0 + s, CH);
        hit(s0 + 8u, OH);
        if (b == 3u && part == 2) for (s = 8u; s < 16u; s++) { hit(s0 + s, s < 12u ? TM : SN); if (s >= 12u) trk[3].step[s0 + s].flags |= RATCH(2); }
    }
    if (!full) return;
    for (b = 0; b < 4u; b++) {                                  /* the pad: a chord a bar, held */
        uint32_t r = (part ? CR[b] : VR[b]) + 24u; int m = part ? CM[b] : VM[b];
        ch3(1, b * 16u, r, m, 16, 92);
    }
    if (part) {                                                 /* the chorus' call: two short shouts and a long one */
        static const uint8_t C[][3] = {{0, 74, 2}, {3, 74, 2}, {6, 77, 6}, {16, 74, 2}, {19, 74, 2}, {22, 72, 6},
                                       {32, 70, 2}, {35, 70, 2}, {38, 74, 6}, {48, 69, 2}, {51, 69, 2}, {54, 73, 8}};
        for (k = 0; k < 12u; k++) n1(2, C[k][0], C[k][1], C[k][2], 116, k % 3u == 2u ? SF_ACCENT : 0u);
    } else {                                                    /* the verse: a single note pulsing, two bars in four */
        for (s = 16u; s < 32u; s += 3u) n1(2, s, 62, 1, 100, 0);
        for (s = 48u; s < 64u; s += 3u) n1(2, s, 60, 1, 100, 0);
    }
}

/* 4. BLACK FACTORY, 112, C minor: a heavy 8th bass with ratchets, noise stabs, a machine rattling in 16ths, half-time
 * snare on 3 (the chorus: on 2 and 4, the bass in 16ths) */
static void w_factory(int part, int full)
{
    static const uint8_t VR[4] = {24, 24, 20, 22}, CR[4] = {17, 17, 20, 19};   /* C C Ab Bb / F F Ab G */
    static const int VM[4] = {1, 1, 0, 0}, CM[4] = {1, 1, 0, 0};
    uint32_t s, b, k;
    for (k = 0; k < 4u; k++) clr(k);
    for (s = 0; s < 64u; s += part ? 1u : 2u) {
        uint32_t r = (part ? CR[s / 16u] : VR[s / 16u]) + 12u, q = s % 16u;
        n1(0, s, r + (q == 14u ? 12u : 0u), 1, q % 4u == 0u ? 124u : 92u,
           (q == 0u ? SF_ACCENT : 0u) | (q == 14u && !part ? RATCH(3) : 0u));
    }
    for (b = 0; b < 4u; b++) {
        uint32_t s0 = b * 16u;
        hit(s0, K); hit(s0 + 6u, K); hit(s0 + 10u, K);
        if (part) { hit(s0 + 4u, K); hit(s0 + 8u, K); hit(s0 + 12u, K); acc(s0 + 4u, SN); acc(s0 + 12u, SN); }
        else acc(s0 + 8u, SN);
        hit(part ? s0 + 12u : s0 + 8u, CP);
        for (s = 2u; s < 16u; s += 4u) hit(s0 + s, OH);
        hit(s0 + 3u, BL); hit(s0 + 11u, BL);
        if (b == 3u && part == 2) { hit(s0 + 13u, TM); hit(s0 + 14u, TM); acc(s0 + 15u, TM); trk[3].step[s0 + 15u].flags |= RATCH(4); }
    }
    if (!full) return;
    for (b = 0; b < 4u; b++) {                                  /* stabs: on 1, and the "a" of 2 */
        uint32_t r = (part ? CR[b] : VR[b]) + 24u; int m = part ? CM[b] : VM[b];
        ch3(1, b * 16u, r, m, 3, 120);
        ch3(1, b * 16u + 7u, r, m, 1, 104);
    }
    for (s = 0; s < 64u; s++)                                   /* the machine: a 3-against-4 rattle */
        if (s % 3u == 0u || (part && s % 8u == 7u)) n1(2, s, s % 6u == 0u ? 48u : 55u, 1, s % 6u == 0u ? 110u : 90u, 0);
}

static const idea_t IDEAS[] = {
    {"STEEL MARCH", 124, {"INDUSTRIAL GRIT", "IRON STAB", "RAZOR", "INDUSTRIAL"}, 0, {105, 110, 107, 100}, w_steel},
    {"HEADLONG", 118, {"CUT BASS", "DARK BRASS", "ARP PULSE", "ANALOG 80"}, 1, {108, 104, 98, 100}, w_headlong},
    {"COLD WIRE", 128, {"TUBE BASS", "DARK ENSEMBLE", "OB SCREAM", "COLD MACHINE"}, 0, {108, 98, 113, 100}, w_coldwire},
    {"BLACK FACTORY", 112, {"FUZZ WALL", "NOISY STAB", "MACHINE RATTLE", "INDUSTRIAL"}, 0, {105, 105, 109, 100}, w_factory},
};

#ifndef ZZ_IDEAS_NO_MAIN
int main(int argc, char **argv)
{
    static int32_t o[2u * CTL];
    const idea_t *id;
    int16_t *pcm;
    uint32_t i, b, nb, k, bar_b;
    uint64_t n = 0;
    FILE *f;
    if (argc < 3) { printf("zz_ideas OUT.wav N\n"); return 1; }
    id = &IDEAS[(uint32_t)atoi(argv[2]) % (sizeof IDEAS / sizeof IDEAS[0])];
    ui_power_on();
    song.batt_raw = 700;
    song.master_q12 = MASTER_FULL * 3 / 4;
    for (k = 0; k < 4u; k++) {
        const char *e[4] = {"BASS", "CHORDS", "TOP", "KIT"};
        const char *v = getenv(e[k]);
        if (!sound(k, v && *v ? v : id->snd[k])) return 1;
    }
    if (id->arp) { trk[2].p[P_AMODE] = 1; trk[2].p[P_ARATE] = 2; trk[2].p[P_AOCT] = 2; trk[2].p[P_AGATE] = 40; }
    for (k = 0; k < 4u; k++) trk[k].p[P_LEVEL] = (int16_t)id->lvl[k];
    if (getenv("LVL")) { const char *l = getenv("LVL"); for (k = 0; k < 4u; k++) { trk[k].p[P_LEVEL] = (int16_t)atoi(l); while (*l && *l != ',') l++; if (*l) l++; } }
    if (getenv("SOLO")) { uint32_t so = (uint32_t)atoi(getenv("SOLO")); for (k = 0; k < 4u; k++) if (k != so) trk[k].p[P_LEVEL] = 0; }
    song.g[G_BPM] = (int16_t)id->bpm;
    for (k = 0; k < 4u; k++) trk[k].p[P_SLEN] = 64;
    id->write(0, 0);
    press(B_PLAY);
    bar_b = (uint32_t)(240.0 / id->bpm * FS / CTL);             /* blocks a bar (rounded down: the swaps a little early) */
    nb = 16u * bar_b + FS * 3u / CTL;
    pcm = calloc((size_t)nb * CTL * 2u, sizeof *pcm);
    for (b = 0; b < nb; b++) {
        if (b == 4u * bar_b - 4u) id->write(0, 1);              /* bar 4: the verse, everything */
        if (b == 8u * bar_b - 4u) id->write(1, 1);              /* bar 8: the chorus */
        if (b == 12u * bar_b - 4u) id->write(2, 1);             /* bar 12: the chorus, its fill */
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
    printf("zz_ideas: %s (%s, %.0f BPM)\n", argv[1], id->name, id->bpm);
    return 0;
}
#endif
