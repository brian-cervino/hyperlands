/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 28, the user: "our drive effects really bring the volume down ... very muffled"): the drives (fx.c
 * ins_drive) on three kits, a bass, a sequence, a pad and a lead, against the same track without them: its level (all of
 * it, and above 100 Hz) and what is above 4 kHz, at five amounts of DRIVE and at MIX 50 %. */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define main hostsim_main
#include "hostsim.c"
#undef main
#include <math.h>
typedef struct { double all, mid, hi; } lv_t;            /* dB */
static lv_t run(uint32_t src, int ty, int amt, int mix)
{
    static const uint8_t KIT[3] = {DK_IND, DK_A80, DK_ACOU}, CH[3] = {48, 55, 63};
    static int32_t o[8 * CTL];
    uint32_t b, i, nb = 3u * FS / CTL;
    double s = 0, m = 0, h = 0, l1 = 0, l2 = 0, lo = 0;
    track_t *t = &trk[0];
    host_tracks_init();
    if (src < 3u) {
        host_preset(t, ENGI_DRUM, 0);
        t->p[P_E0] = KIT[src];
    } else {
        uint32_t j, n = 0;
        for (j = 0; j < OW_NLIST && !(OW_LIST[j][0] == src - 3u && n++ == 3u); j++)
            ;
        j = j < OW_NLIST ? j : src * 9u;
        host_preset(t, OW_LIST[j][1], OW_LIST[j][2]);
    }
    t->p[P_AMODE] = t->p[P_CHOR] = t->p[P_DLY] = t->p[P_REV] = t->p[P_DIST] = 0;
    t->p[P_LEVEL] = 40;
    t->p[P_ITYPE] = (int16_t)ty;
    for (i = 0; i < 3u; i++)
        t->p[P_IA + i] = (int16_t)ins_desc(ty, i)->def;  /* (as FX's TYPE knob sets them) */
    if (ty)
        t->p[P_IA] = (int16_t)amt;
    t->p[P_IMIX] = (int16_t)mix;
    for (b = 0; b < nb; b++) {
        if (src < 3u) {
            if (b % 172u == 0u) {
                if (b / 172u % 4u == 0u) trk_note_on(t, 36, 110);
                if (b / 172u % 4u == 2u) trk_note_on(t, 38, 110);
                trk_note_on(t, 42, 90);
            }
        } else if (src < 5u) {
            if (b % 344u == 0u) trk_note_on(t, 36u + b / 344u % 3u * 3u, 110);
            if (b % 344u == 250u) trk_note_off(t, 36u + b / 344u % 3u * 3u);
        } else {
            for (i = 0; i < 3u; i++) {
                if (b % 1378u == 0u) trk_note_on(t, CH[i], 100);
                if (b % 1378u == 1100u) trk_note_off(t, CH[i]);
            }
        }
        mix_block(o, CTL);
        for (i = 0; i < CTL; i++) {
            double x = (o[2 * i] + o[2 * i + 1]) / 65536.;
            l1 += (x - l1) * .38; l2 += (l1 - l2) * .38; lo += (x - lo) * .0141;
            s += x * x; m += (x - lo) * (x - lo); h += (x - l2) * (x - l2);
        }
    }
    return (lv_t){10 * log10(s / nb / CTL + 1e-12), 10 * log10(m / nb / CTL + 1e-12), 10 * log10(h / nb / CTL + 1e-12)};
}
int main(void)
{
    static const char *const TN[6] = {"", "SOFT", "HARD", "FOLD", "FUZZ", "CRUSH"};
    static const uint8_t AMT[6] = {16, 40, 64, 96, 127, 64};
    lv_t dry[7];
    uint32_t s, a;
    int ty, bad = 0;
    for (s = 0; s < 7u; s++)
        dry[s] = run(s, 0, 0, 0);
    for (ty = 1; ty < 6; ty++) {
        double lo = 99, top = -99, hi = 99, avg = 0;
        for (a = 0; a < 6u; a++)
            for (s = 0; s < 7u; s++) {
                lv_t r = run(s, ty, AMT[a], a == 5u ? 64 : 127);
                double x = fmax(r.mid - dry[s].mid, r.all - dry[s].all), h = r.hi - dry[s].hi;
                lo = fmin(lo, x); top = fmax(top, x); hi = fmin(hi, h); avg += x / 42;
            }
        printf("drive: %-5s level %+.1f .. %+.1f dB (mean %+.1f), highs never under %+.1f dB\n", TN[ty], lo, top, avg, hi);
        bad += lo < -1.5 || top > 9 || avg < -0.5 || hi < -5.5;
    }
    printf(bad ? "drive test: %d FAILED\n" : "drive test: all passed\n", bad);
    return bad ? 1 : 0;
}
