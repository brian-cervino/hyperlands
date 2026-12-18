/* SPDX-License-Identifier: GPL-3.0-only
 * FM-1 SK (Dec 17): every library sound (OW_LIST, PRESETS order) recorded as a WAV: 3 s of a line (eighths; quarters
 * for pads, choirs, drones, anthems), then a held chord (one note for basses and leads), and levels.tsv for
 * tools/level_library.py. Build (from the repository's root; ow_test.c's main renamed, its include made absolute):
 *   sed "s|^int main(void)|int ow_main_x(void)|; s|#include \"ui_test.c\"|#include \"$PWD/tests/ui_test.c\"|" \
 *       tests/ow_test.c > /tmp/ow_test_lib.c
 *   cc -O2 -w -DOW_TEST_LIB='"/tmp/ow_test_lib.c"' -Itests -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 \
 *       -Ibuild/gen -Ifirmware/src -Ifirmware/engines/src -o /tmp/zz_library tests/zz_library.c -lm
 *   mkdir out && OUT=out /tmp/zz_library          (ONLY="NAME A,NAME B" records just those)
 */
#include OW_TEST_LIB
static void wav16(const char *path, const int16_t *x, uint32_t n)
{
    FILE *f = fopen(path, "wb"); uint32_t sr = FS, br = FS * 4u, ds = n * 2u, rs = 36u + ds; uint16_t ch = 2, ba = 4, bps = 16, fmt = 1;
    fwrite("RIFF", 1, 4, f); fwrite(&rs, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); { uint32_t s16 = 16; fwrite(&s16, 4, 1, f); }
    fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bps, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&ds, 4, 1, f); fwrite(x, 2, n, f); fclose(f);
}
/* a phrase: notes (MIDI, start block, length blocks) */
static const char *CATN[14] = {"DRIVE","DIRTY","MELODIC","SUB","LEAD","ANTHEM","HARD_LEAD","PAD","STABS","PLUCKS","CHOIR","DREAM","HARSH","DRONE"};
static void run(uint32_t eng, uint32_t pi, const char *wav, uint32_t cat)
{
    static int32_t o[2u * CTL];
    static int16_t pcm[2u * FS * 7u];
    uint32_t b, nb = FS * 6u / CTL, k = 0, i, j;
    int bass = cat <= 3u, mono = cat == 4u || cat == 6u, sus = cat == 7u || cat == 10u || cat == 13u || cat == 5u;
    uint32_t bpb = FS / 4u / CTL;                     /* blocks per beat at 120 bpm 8ths: 0.25 s */
    /* part 1 (0..3 s): a line of 8 notes; part 2 (3..6 s): a held chord (or a held note) */
    static const uint8_t LINE[8] = {45, 45, 57, 45, 48, 45, 52, 43};
    static const uint8_t CH[4] = {57, 60, 64, 67};
    uint8_t on[8] = {0};
    set_engine_of(&trk[0], eng); apply_preset_to(&trk[0], pi); trk[0].engine = trk[0].eng_req;
    for (b = 0; b < 300u; b++) { memset(o, 0, sizeof o); mix_block(o, CTL); }
    for (b = 0; b < nb; b++) {
        uint32_t half = nb / 2u;
        if (b < half && b % (sus ? 2u * bpb : bpb) == 0u) {
            j = (b / (sus ? 2u * bpb : bpb)) % 8u;
            for (i = 0; i < 8u; i++) if (on[i]) { trk_note_off(&trk[0], on[i]); on[i] = 0; }
            on[0] = (uint8_t)(LINE[j] + (bass ? 0 : 12));
            trk_note_on(&trk[0], on[0], j % 2u ? 90 : 115);
        }
        if (b == half) {
            for (i = 0; i < 8u; i++) if (on[i]) { trk_note_off(&trk[0], on[i]); on[i] = 0; }
            for (i = 0; i < ((bass || mono) ? 1u : 4u); i++) { on[i] = (uint8_t)(CH[i] - (bass ? 12 : 0)); trk_note_on(&trk[0], on[i], 105); }
        }
        if (b == half + half * 3u / 4u) for (i = 0; i < 8u; i++) if (on[i]) { trk_note_off(&trk[0], on[i]); on[i] = 0; }
        memset(o, 0, sizeof o);
        mix_block(o, CTL);
        for (i = 0; i < 2u * CTL && k < 2u * FS * 7u; i++, k++) { int32_t v = o[i] >> 1; pcm[k] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
    }
    for (i = 0; i < 8u; i++) if (on[i]) trk_note_off(&trk[0], on[i]);
    if (wav) wav16(wav, pcm, k);
}
int main(void)
{
    const char *d = getenv("OUT");
    const char *only = getenv("ONLY");
    char p[512];
    uint32_t q;
    FILE *tsv;
    snprintf(p, sizeof p, "%s/levels.tsv", d); tsv = fopen(p, "w");
    ui_power_on(); song.master_q12 = 4096;
    for (q = 0; q < OW_NLIST; q++) {
        uint32_t c = OW_LIST[q][0], e = OW_LIST[q][1] % NENGINES, k = OW_LIST[q][2];
        const char *nm = ENGINES[e]->presets[k].name;
        if (only && !strstr(only, nm)) continue;
        snprintf(p, sizeof p, "%s/%03u_%s_%s.wav", d, q + 1u, CATN[c], nm);
        for (char *x = p + strlen(d) + 1; *x; x++) if (*x == ' ') *x = '_';
        run(OW_LIST[q][1], k, p, c);
        fprintf(tsv, "%u\t%s\t%s\t%u\n", q + 1u, CATN[c], nm, e);
    }
    fclose(tsv);
    return 0;
}
