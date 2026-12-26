/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): our SEQ page (firmware/src/ow_ui.c) on the real UI sources, with the stubs of tests/ui_test.c
 * (as knobs_test.c), built with FM1SK_UI 1 and FM1SK_KNOBS 1 as the firmware is. Keys, knobs and buttons as the panel
 * gives them; what the steps hold afterwards (seq.c's format: a NOTE step + its TIEs), the LEDs, the screen drawn */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"
#include <unistd.h>
#include <sys/wait.h>

static uint32_t blk(uint32_t b) { return key_at(1, b); }
static void tap(uint32_t k) { key_down(k); frame(); key_up(k); frame(); }
static void held(uint32_t k, uint32_t ms) { key_down(k); frames(ms); key_up(k); frame(); }
static uint32_t lit_keys(void) { uint32_t br; return ow_key_leds(&br); }

static void aframes(uint32_t ms)                  /* frames with the audio running (HOME's world listens to it) */
{
    static int32_t o[2u * CTL];
    uint32_t i, b, nb = 16u * FS / 1000u / CTL;
    for (i = 0; i < ms / 16u; i++) {
        for (b = 0; b < nb; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
        }
        frame();
    }
}
/* scratch: what stays from one song to the next; and every page's knobs: a value that changed, the screen that did not */
#include <sys/mman.h>
static uint32_t hs(uint32_t y0, uint32_t y1) { uint32_t h = 5381, i; for (i = y0 * 240u; i < y1 * 240u; i++) h = h * 33u ^ host_screen[i]; return h; }
static uint32_t all_sum(void) { uint32_t h = ow_hash(1, autosave_sig()), i; const uint8_t *p = (const uint8_t *)&ow; for (i = 0; i < offsetof(__typeof__(ow), cpu_t); i++) h = h * 33u ^ p[i]; return ow_hash(ow_hash(h, op.edit2), ui_prefs ^ ui_prefs2 * 7u ^ ow_prefs * 13u); }
typedef struct { uint32_t body[60], bar[60], st; } run_t;
static int glo_n;
static const char *setup_pg(uint32_t p)
{
    static char nm[32];
    static const uint32_t B[6] = {B_HOME, B_ENV, B_FX, B_EDIT, B_LFO, B_ARP};
    static const char *const N[6] = {"HOME", "ENV", "FX", "EDIT", "LFO", "ARP"};
    uint32_t drum = p % 2u, q = p / 2u;
    ui_power_on(); ow_load_rhythm(5); song.sel = drum ? 3 : 2; press(B_HOME); aframes(160);
    nm[0] = 0;
    if (q < 6u) { press(B[q]); str_cpy(nm, N[q], 20); }
    else if (q == 6u) { press(B_ARP); press(B_ARP); str_cpy(nm, "CHORD", 20); }
    else if (q == 7u) { press(B_EDIT); press(B_EDIT); str_cpy(nm, "EDIT 2", 20); }
    else if (q == 8u) { btn_down(B_EDIT); frames(700); btn_up(B_EDIT); str_cpy(nm, "EDIT held", 20); }
    else if (q == 9u) { press(B_SEQ); str_cpy(nm, "SEQ", 20); }
    else if (q < 13u) { press(B_SEQ); btn_down(B_SEQ); frames(700); btn_up(B_SEQ); ow.spg = (uint8_t)(q - 10u); ow_lengthen(4); arr.nrow = 3; arr.sec[0].len = 2; arr.sec[1].start = 2; arr.sec[1].len = 2; arr.row[0].rep = arr.row[1].rep = arr.row[2].rep = 1; ui.force = 1; str_cpy(nm, q == 10u ? "SONG VIEW" : q == 11u ? "SECTIONS" : "ARRANGE", 20); }
    else if (q == 13u) { btn_down(B_FX); frames(700); btn_up(B_FX); str_cpy(nm, "FX SETUP", 20); }
    else if (q == 14u) { btn_down(B_HOME); frames(700); btn_up(B_HOME); str_cpy(nm, "PERFORM", 20); }
    else if (q == 15u) { btn_down(B_SAVE); frames(700); btn_up(B_SAVE); str_cpy(nm, "SAVE", 20); }
    else { press(B_GLO); ow.glo_pg = (uint8_t)(q - 16u); ui.force = 1; str_cpy(nm, "GLO ", 20); fmt_int(nm + 4, (int32_t)q - 15); }
    aframes(320);
    str_cpy(nm + str_len(nm), drum ? " /drums" : " /synth", 9);
    return nm;
}
static int knobs(void)
{
    static const char *const EN[7] = {"KNOB 1", "KNOB 2", "KNOB 3", "KNOB 4", "PRESETS", "ALGORITHM", "SELECT"};
    static const uint32_t EE[7] = {EN_K1, EN_K2, EN_K3, EN_K4, EN_PRESET, EN_ALGO, EN_SELECT};
    run_t *r = mmap(0, sizeof(run_t) * 2u, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
    uint32_t p, e, d, w, f, turns = (uint32_t)atoi(getenv("KN"));
    for (p = (uint32_t)atoi(getenv("KP") ? getenv("KP") : "0"); p < (getenv("KQ") ? (uint32_t)atoi(getenv("KQ")) : 2u * (16u + OW_GLO_N)); p++) {
        const char *nm = setup_pg(p);
        fflush(stdout);
        for (e = 0; e < 7u; e++)
            for (d = 0; d < 2u; d++) {
                for (w = 0; w < 2u; w++) {
                    pid_t c = fork();
                    if (!c) { alarm(6);
                        for (f = 0; f < 50u; f++) {
                            if (w && f < 4u * turns && f % 4u == 0u) { host_enc[panel.enc[EE[e]]] += (d ? -1 : 1) * panel.dir[EE[e]]; }
                            aframes(16);
                            r[w].body[f] = hs(0, OW_BAR_Y); r[w].bar[f] = hs(OW_BAR_Y, 240);
                        }
                        { uint32_t h = ow_hash(1, autosave_sig()), i; const uint8_t *q = (const uint8_t *)&ow; for (i = 0; i < offsetof(__typeof__(ow), cpu_t); i++) if (i < offsetof(__typeof__(ow), home_t0) || i > offsetof(__typeof__(ow), home_t0) + 4u) h = h * 33u ^ q[i];
                          h = ow_hash(ow_hash(h, op.edit2 | (uint32_t)sv.what << 8 | (uint32_t)sv.slot << 16), ui_prefs ^ ui_prefs2 * 7u ^ ow_prefs * 13u); h = ow_hash(h, str_hash(7, sv.name)); r[w].st = h; }
                        _exit(0);
                    }
                    { int st = 0; waitpid(c, &st, 0); if (WIFSIGNALED(st)) printf("%-18s %-9s %s w%u HUNG (signal %d)\n", nm, EN[e], d ? "-" : "+", w, WTERMSIG(st)); }
                }
                {
                    uint32_t b1 = 99, k1 = 99, last = 0;
                    for (f = 0; f < 50u; f++) { if (b1 == 99u && r[0].body[f] != r[1].body[f]) b1 = f; if (k1 == 99u && r[0].bar[f] != r[1].bar[f]) k1 = f; }
                    (void)last;
                    { uint32_t ch = r[0].st != r[1].st, first = b1 < k1 ? b1 : k1;
                      if (ch && first > 1u) printf("%-18s %-9s %s changed, screen %s (bar %u, picture %u)\n", nm, EN[e], d ? "-" : "+", first == 99u ? "NEVER" : "late", k1, b1);
                      else if (ch && b1 > 8u && b1 != 99u) printf("%-18s %-9s %s picture after %u ms (bar %u)\n", nm, EN[e], d ? "-" : "+", b1 * 16u, k1 * 16u); }
                }
            }
    }
    return 0;
}
int main(void)
{
    uint32_t k, i, m;
    for (m = 0; m < 3u; m++) {
        static int16_t in[NTRK][P_COUNT];
        ui_power_on();
        for (k = 0; k < NTRK; k++)
            for (i = 0; i < P_E0; i++) { const param_desc_t *d = track_desc(&trk[k], i); if (i != P_SLEN && TP[i].max > TP[i].min) trk[k].p[i] = (int16_t)(TP[i].def != TP[i].max ? TP[i].def + 1 : TP[i].def - 1); (void)d; in[k][i] = trk[k].p[i]; }
        for (i = 0; i < G_COUNT; i++) song.g[i] = (int16_t)(GP[i].def != GP[i].max ? GP[i].def + 1 : GP[i].def - 1);
        ow_hold = 15; ow.mute = 5; ow.solo = 2; song.octave = 2; song.rec = 1; memset(song.mch, 3, sizeof song.mch); perf_latched = 1;
        if (m == 0u) ow_load_rhythm(4); else if (m == 1u) ow_new_seq(); else { static uint8_t b[17408]; uint32_t n; ow_load_rhythm(4); n = ows_capture(b, sizeof b); ow_hold = 15; ow.mute = 5; ow.solo = 2; song.octave = 2; song.rec = 1; perf_latched = 1; ows_restore(b, n); }
        printf("== %s\n", m == 0u ? "a beat" : m == 1u ? "NEW SEQ" : "a saved song");
        for (i = 0; i < P_E0 && m < 2u; i++) { uint32_t s = 0; for (k = 0; k < NTRK; k++) s |= (uint32_t)(trk[k].p[i] == in[k][i] && TP[i].max > TP[i].min && in[k][i] != TP[i].def) << k; if (s && (m == 0u || s == 15u)) printf("  kept %-8s id %u tracks %x\n", TP[i].label ? TP[i].label : "?", i, s); }
        for (i = 0; i < G_COUNT && m < 2u; i++) if (song.g[i] != GP[i].def) printf("  global %s = %d (def %d)\n", GP[i].label ? GP[i].label : "?", song.g[i], GP[i].def);
        printf("  hold %x mute %x solo %x octave %d rec %x mch %d latched %x\n", ow_hold, ow.mute, ow.solo, song.octave, song.rec, song.mch[0], perf_latched);
    }
    if (getenv("KN")) return knobs();
    return 0;
}
