/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 17): every drum key of every kit through the real path (the key's note, its lane, the kit's voice),
 * as the FM-1 plays it: one WAV per kit (24 keys, 0.9 s apart) and a line of measurements per key (stdout, CSV:
 * kit, key, rms dB, peak dB, length to -40 dB in ms, spectral centroid Hz, 8 band levels dB). Not part of the suite:
 *   zz_drums OUTDIR */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"
#include <math.h>

#define KEYN 24u
#define HIT (FS * 9u / 10u)
static int16_t mono[HIT];
static void wr16(FILE *f, int32_t v) { int16_t s = (int16_t)clamp(v, -32768, 32767); fwrite(&s, 2, 1, f); }
static void hdr(FILE *f, uint32_t frames)
{
    uint32_t d = frames * 2u, v;
    fseek(f, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, f); v = 36u + d; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    v = 16; fwrite(&v, 4, 1, f); { uint16_t a = 1, c = 1; fwrite(&a, 2, 1, f); fwrite(&c, 2, 1, f); }
    v = FS; fwrite(&v, 4, 1, f); v = FS * 2u; fwrite(&v, 4, 1, f); { uint16_t a = 2, bb = 16; fwrite(&a, 2, 1, f); fwrite(&bb, 2, 1, f); }
    fwrite("data", 1, 4, f); fwrite(&d, 4, 1, f);
}
static void measure(const char *kit, uint32_t key)
{
    double e = 0, pk = 0, band[8] = {0}, cen_n = 0, cen_d = 0;
    uint32_t i, last = 0, b;
    for (i = 0; i < HIT; i++) {
        double x = mono[i] / 32768.0;
        e += x * x;
        if (fabs(x) > pk) pk = fabs(x);
    }
    for (i = 0; i < HIT; i++)
        if (fabs(mono[i] / 32768.0) > pk * 0.01) last = i;   /* (-40 dB under the peak) */
    for (b = 0; b < 8u; b++) {                           /* 8 octave bands from 62 Hz by a small DFT over the first 0.3 s */
        double f = 62.5 * pow(2.0, b), re = 0, im = 0, w;
        uint32_t k, n = FS * 3u / 10u;
        for (k = 0; k < n; k++) {
            w = 2.0 * M_PI * f * k / FS;
            re += mono[k] / 32768.0 * cos(w);
            im += mono[k] / 32768.0 * sin(w);
        }
        band[b] = 10.0 * log10((re * re + im * im) / n + 1e-12);
        cen_n += f * (re * re + im * im);
        cen_d += re * re + im * im;
    }
    printf("%s,%u,%.1f,%.1f,%.0f,%.0f", kit, key + 1u, 10.0 * log10(e / HIT + 1e-12), 20.0 * log10(pk + 1e-9),
           last * 1000.0 / FS, cen_d > 0 ? cen_n / cen_d : 0.0);
    for (b = 0; b < 8u; b++)
        printf(",%.1f", band[b]);
    printf("\n");
}
int main(int argc, char **argv)
{
    static const int16_t KITS[] = {12, 14, 15, 16, 17, 18, 19, 20, 21, 22, 4, 5};   /* (DK_SK1, A80..ACOU, 80, 10) */
    static const char *const KN[] = {"SK-ONE", "ANALOG80", "RHYTHM78", "ELECTRO09", "NEON84", "COLD", "GLITCH", "MICRO",
                                     "INDUSTRIAL", "ACOUSTIC", "F-80", "F-10"};
    static const uint8_t DK[27] = {36, 42, 38, 44, 39, 46, 37, 45, 49, 47, 51, 50, 40, 53, 43, 55, 56, 54, 70, 63, 57, 60, 59, 75};
    const char *dir = argc > 1 ? argv[1] : "build/drums";
    static int32_t o[2u * CTL];
    uint32_t ki, key, i, b;
    printf("kit,key,rms,peak,len_ms,centroid,b62,b125,b250,b500,b1k,b2k,b4k,b8k\n");
    for (ki = 0; ki < sizeof KITS / sizeof KITS[0]; ki++) {
        char nm[256];
        FILE *f;
        snprintf(nm, sizeof nm, "%s/%s.wav", dir, KN[ki]);
        f = fopen(nm, "wb");
        if (!f) return 1;
        fwrite(&(char[44]){0}, 1, 44, f);
        for (key = 0; key < KEYN; key++) {
            ui_power_on();
            song.master_q12 = MASTER_FULL * 3 / 4;
            for (i = 0; i < NTRK; i++) trk[i].p[P_CHOR] = trk[i].p[P_DLY] = trk[i].p[P_REV] = 0;
            trk[3].p[P_E0] = KITS[ki];
            trk[3].p[P_PAN] = 0;
            trk_note_on(&trk[3], DK[key], 110);
            for (b = 0; b < HIT / CTL; b++) {
                memset(o, 0, sizeof o);
                mix_block(o, CTL);
                if (b == 4u) trk_note_off(&trk[3], DK[key]);
                for (i = 0; i < CTL; i++) {
                    int32_t m = (o[2u * i] + o[2u * i + 1u]) / 2;
                    mono[b * CTL + i] = (int16_t)clamp(m, -32768, 32767);
                }
            }
            for (i = 0; i < HIT; i++) wr16(f, mono[i]);
            measure(KN[ki], key);
        }
        hdr(f, HIT * KEYN);
        fclose(f);
    }
    return 0;
}
