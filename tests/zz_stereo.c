/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 17): STEREO VOICES heard: a pad's chords (track 2, POLY) then a unison stack, each first with WIDTH 0,
 * then WIDTH 110, rendered by the firmware's own mix into a 16-bit stereo WAV. Not part of the suite:
 *   zz_stereo OUT.wav */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static FILE *wav;
static uint32_t frames_out;
static void wr16(int32_t v) { int16_t s = (int16_t)clamp(v, -32768, 32767); fwrite(&s, 2, 1, wav); }
static void play(uint32_t ms)
{
    static int32_t o[2u * CTL];
    uint32_t b, k, nb = ms * FS / 1000u / CTL;
    for (b = 0; b < nb; b++) {
        memset(o, 0, sizeof o);
        mix_block(o, CTL);
        for (k = 0; k < 2u * CTL; k++)
            wr16(o[k]);
        frames_out += CTL;
    }
}
static void hdr(void)
{
    uint32_t d = frames_out * 4u, v;
    fseek(wav, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, wav); v = 36u + d; fwrite(&v, 4, 1, wav); fwrite("WAVEfmt ", 1, 8, wav);
    v = 16; fwrite(&v, 4, 1, wav); { uint16_t a = 1, c = 2; fwrite(&a, 2, 1, wav); fwrite(&c, 2, 1, wav); }
    v = FS; fwrite(&v, 4, 1, wav); v = FS * 4u; fwrite(&v, 4, 1, wav); { uint16_t a = 4, bb = 16; fwrite(&a, 2, 1, wav); fwrite(&bb, 2, 1, wav); }
    fwrite("data", 1, 4, wav); fwrite(&d, 4, 1, wav);
}
int main(int argc, char **argv)
{
    static const uint8_t CH[4][4] = {{45, 57, 64, 69}, {41, 53, 60, 65}, {48, 55, 64, 67}, {43, 55, 62, 67}};
    uint32_t pass, c, k, mode;
    wav = fopen(argc > 1 ? argv[1] : "build/stereo.wav", "wb");
    if (!wav) return 1;
    fwrite(&(char[44]){0}, 1, 44, wav);
    ui_power_on();
    song.master_q12 = MASTER_FULL * 3 / 4;
    printf("track 2: engine %u, preset %u\n", trk[1].engine, trk[1].preset);
    for (mode = 0; mode < 2u; mode++)
        for (pass = 0; pass < 2u; pass++) {             /* WIDTH 0, then 110 */
            trk[1].p[P_VOICE] = mode ? V_UNISON : V_POLY;
            trk[1].p[P_SPRD] = pass ? 110 : 0;
            trk[1].p[P_REV] = 30;
            for (c = 0; c < 4u; c++) {
                for (k = 0; k < (mode ? 1u : 4u); k++) trk_note_on(&trk[1], CH[c][mode ? 2 : k], 100);
                play(1100);
                for (k = 0; k < 4u; k++) trk_note_off(&trk[1], CH[c][k]);
                play(150);
            }
            play(900);
        }
    hdr();
    fclose(wav);
    printf("zz_stereo: %u frames\n", frames_out);
    return 0;
}
