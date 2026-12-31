/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (or another style) as it is built for the SMK-37 (-DBOARD_SMK37=1), whole, on a simulated keyboard: its own
 * start-up, pages, sequencer, saving and link to a computer (web/editor/sim.c), the board's own decoding of the panel
 * (tests/smk_host.h) and a flash of 1 MiB that writes down everything done to it.
 *   smk_test panel           keys, pads, buttons, knobs and lights
 *   smk_test taps            every button tapped on every page, 60 to 450 ms: nothing shows on the way; held, its page comes
 *   smk_test hands           playing: the keys on every page, the pads' jobs, parts, faders, wheels, velocity
 *   smk_test jacks           KNOB BANK held; the pedal; what comes out of MIDI OUT
 *   smk_test store           everything that is ever saved, and where; whose the store is; the power lost at every write
 *   smk_test memory FILE     a reading of a real keyboard's memory: nothing on it changes until SAVE is answered with yes
 * Never written, whatever is done: the boot head and the app (below 0x9D000), the calibration (0xC0000..0xC1FFF), the
 * maker's resources (0xF4000..0xFDFFF) and the chip's key (0xFF000..). tests/run_smk.sh runs it all */
#include <stdio.h>
#include <sys/mman.h>
#include "../web/editor/sim.c"

static int bad;
static void ck(const char *what, int ok) { printf("  %-100s %s\n", what, ok ? "ok" : "FAIL"); bad += !ok; }
static uint8_t start[sizeof nor];
static uint32_t n_erase, n_prog, n_never, n_driver, n_mark, cut_at;    /* what was done; what never may be */
static uint8_t hit[256];                               /* a sector was erased or written */
static uint8_t *cut_to;                                /* the power goes at write cut_at: the flash as it is left, here */

static int over(uint32_t a, uint32_t n, uint32_t lo, uint32_t hi) { return a < hi && a + n > lo; }
static void smk_wrote(uint32_t off, uint32_t n, int erase)     /* before each write takes place */
{
    if (over(off, n, 0, 0x9D000) || over(off, n, 0xC0000, 0xC2000) || over(off, n, 0xF4000, 0xFE000) || over(off, n, 0xFF000, 0x100000)) {
        if (!n_never++) printf("  NEVER: %s 0x%05X, %u bytes\n", erase ? "erased" : "wrote", (unsigned)off, (unsigned)n);
    }
    n_driver += !FL_RANGE_OK(off, n);                  /* (what the flash driver itself would refuse) */
    if (over(off, n, SM_STOCK_MARK, SM_STOCK_MARK + 4096u)) n_mark += erase ? 1u : 1000u;
    hit[off >> 12] = 1;
    if (erase) n_erase++; else n_prog++;
    if (cut_at && n_erase + n_prog == cut_at) {
        memcpy(cut_to, nor, sizeof nor);
        if (erase) memset(cut_to + off, 0xFF, 1777);
        fflush(stdout);
        _exit(77);
    }
}
static void run(uint32_t ms) { for (ms = ms * 441u / 1280u + 1u; ms; ms--) web_render(128); }
static void press(uint32_t b, uint32_t ms) { smk_button(panel.btn[b], 1); run(ms); smk_button(panel.btn[b], 0); run(150); }
static int same(uint32_t lo, uint32_t hi, const uint8_t *a) { return !memcmp(nor + lo, a + lo, hi - lo); }
static uint32_t songs(void) { uint32_t s, n = 0; for (s = 0; s < OWS_N; s++) n += (uint32_t)song_used(s); return n; }
static uint32_t sounds(void) { uint32_t s, n = 0; for (s = 0; s < UP_SLOTS; s++) n += (uint32_t)up_used(s); return n; }
static void change(uint32_t v) { song.g[G_BPM] = (int16_t)(90u + v); song.sel = 0; ui.force = 1; }
static void boot(uint32_t ms) { web_boot(); run(ms); }
static void turn(uint32_t e, int32_t n)                /* a knob's contacts, click by click: + is clockwise (B leads) */
{
    static const uint8_t CW[4] = {1, 3, 2, 0}, CC[4] = {2, 3, 1, 0};
    int32_t i, k;
    for (k = n < 0 ? -n : n; k; k--)
        for (i = 0; i < 4; i++) {
            uint32_t s = (n > 0 ? CW : CC)[i];
            smk_cell((uint32_t)FM1_ENC[e][0] << 4 | FM1_ENC[e][1], (s >> 1) & 1u);
            smk_cell((uint32_t)FM1_ENC[e][2] << 4 | FM1_ENC[e][3], s & 1u);
            run(6);
        }
    run(60);
}
/* a piece of work in a process of its own (the firmware starts once in each), on the flash in shared memory: its exit code */
static uint8_t *disk;                                  /* the flash between two power-ons */
static int power_on(int (*work)(void))
{
    int st = 0;
    pid_t p;
    fflush(stdout);
    if (!(p = fork())) {
        int r;
        bad = 0;
        memcpy(nor, disk, sizeof nor);
        memcpy(start, nor, sizeof nor);
        r = work();
        if (n_never || n_driver) r = 99;
        memcpy(disk, nor, sizeof nor);
        fflush(stdout);
        _exit(r);
    }
    waitpid(p, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 200;
}

/* ------------------------------------------------------------------------------------------------------- the panel --- */
static uint32_t pad_light(uint32_t p)                  /* the frame's 24 bits for pad p: green, red, blue */
{
    static const uint8_t AT[16] = {0, 15, 14, 13, 12, 11, 10, 9, 1, 2, 3, 4, 5, 6, 7, 8};
    uint32_t i, v = 0;
    for (i = 0; i < 24u; i++) v = v << 1 | (smk_frame[250u + AT[p] * 24u + i] == 0xF0u);
    return v;
}
static uint32_t sum(uint32_t c) { return (c >> 16) + ((c >> 8) & 255u) + (c & 255u); }
static int led(const uint16_t *g, uint32_t id) { return (g[FM1_LEDMAP[id] >> 4] >> (FM1_LEDMAP[id] & 15u)) & 1; }
static uint32_t voices(void) { uint32_t t, i, n = 0; for (t = 0; t < NTRK; t++) for (i = 0; i < NVOICE; i++) n += trk[t].v[i].active && trk[t].v[i].gate; return n; }
/* FM6's sine x gain without a 64-bit multiply: every sine value, edge gains and pseudo-random ones, the 64-bit product */
static int mul15_same(void)
{
    static const int32_t G[] = {0, 1, -1, 0x7FFF, 0x8000, -0x8000, -0x8001, 1 << 24, 0x7FFFFFFF, -0x7FFFFFFF - 1};
    uint32_t rnd = 1u, k, ok = 1;
    int32_t s;
    for (s = -32768; s <= 32767; s++)
        for (k = 0; k < 40u; k++) {
            int32_t g = k < 10u ? G[k] : (int32_t)(rnd = rnd * 1664525u + 1013904223u);
            ok &= fm6_mul15(s, g) == (int32_t)(uint32_t)(((int64_t)s * g) >> 15);
        }
    return (int)ok;
}
static int volts_right(void)                           /* INFO's SUPPLY: as the boot loader leaves them, and as raised */
{
    char a[16], b[16];
    ow_volts(a, 3u << 4 | 11u);
    ow_volts(b, 5u << 4 | 14u);
    return !strcmp(a, "1.26 / 1.40 V") && !strcmp(b, "1.35 / 1.50 V");
}
static int test_panel(void)
{
    static const uint8_t WANT[14] = {FM1_BTN_FX, FM1_BTN_SCALE, FM1_BTN_CHORD, FM1_BTN_REPEAT, FM1_BTN_PARA, FM1_BTN_GLOBE, FM1_BTN_PATCH,
                                     FM1_BTN_BT, FM1_BTN_ARP, FM1_BTN_SEQ, FM1_BTN_PLAY, FM1_BTN_REC, FM1_BTN_OCT_DOWN, FM1_BTN_OCT_UP};
    uint32_t i, k, ok, n0, r;
    int32_t v0, v1;
    memset(nor, 0xFF, sizeof nor);
    boot(3000);
    for (i = 0, ok = 1; i < 14u; i++) ok &= panel.btn[i] == WANT[i];
    ck("each button has its FM-1 name (FX SCALE CHORD NOTE-REPEAT PARA GLOBE PATCH BT ARP SEQ PLAY REC OCT- OCT+)", (int)ok);
    ck("FM6: a sine times a gain from two 32-bit multiplies is the 64-bit product's, bit for bit", mul15_same());
    ck("INFO's SUPPLY: 1.26 / 1.40 V as the boot loader leaves it, 1.35 / 1.50 V as raised", volts_right());
    for (k = 0, ok = 1; k < 37u; k++) {
        uint32_t want = k >= 5u && k < 32u ? 1u << (k - 5u) : 0u;
        smk_key(k, 1, 0); run(5); smk_key(k, 1, 1); run(8);
        ok &= fm1_in.notes == want && voices() == 1u;
        for (i = 0; i < NVOICE; i++) if (trk[song.sel].v[i].gate) ok &= trk[song.sel].v[i].note == 48u + k + (uint32_t)(12 * song.octave);
        smk_key(k, 0, 0); run(16);
        ok &= !fm1_in.notes && !smk_out && !voices();
    }
    ck("37 keys, 37 notes, one by one from C to C; the 27 middle ones are the FM-1's", (int)ok);
    smk_key(5 + 7, 1, 0); run(30);
    ck("a key half way down does not play", !fm1_in.notes);
    smk_key(5 + 7, 1, 1); run(12);
    n0 = kb_chn[7];
    ck("all the way down it does", n0 != 0u && voices() == 1u);
    for (i = 0; i < NVOICE; i++) trk[song.sel].v[i].vel = 1;   /* (a mark: a note that starts sets it) */
    run(20); ok = trk[song.sel].v[0].vel == 1u;
    smk_key(5 + 7, 1, 0); run(6); smk_key(5 + 7, 1, 1); run(12);
    for (i = 0, r = 0; i < NVOICE; i++) r += trk[song.sel].v[i].vel > 1u;
    ck("struck again before it is all the way up: the note starts anew, once", ok && r == 1u && kb_chn[7] && voices() == 1u);
    smk_key(5 + 7, 0, 0); run(30);
    ck("let go: silent", !kb_chn[7] && !voices());
    /* the pads on HOME: the 16 effects, from the top left; < and > */
    run(60);
    ck("HOME: the pads are the effects, and play nothing", op.pg == OP_HOME && smk_mode == SMK_FX && CE_COUNT > 8 && CE_COUNT <= 17);
    song.sel = 1; run(60);
    for (i = 0, ok = 1; i + 1u < CE_COUNT; i++) {
        smk_pad(i, 700); run(40);
        ok &= !fm1_in.notes && TSEL->p[P_SLCR] == (int32_t)i + 1 && !trk[0].p[P_SLCR];
        smk_pad(i, 0); run(60);
        ok &= sum(pad_light(i)) > 4u * sum(pad_light(i ? i - 1u : 1u));
    }
    ck("pad n is effect n on the selected track, and the one lit", (int)ok);
    smk_pad(CE_COUNT - 2, 700); run(40); smk_pad(CE_COUNT - 2, 0); run(60);
    ck("the one that is on, again: off, and none is lit", !TSEL->p[P_SLCR] && sum(pad_light(CE_COUNT - 2)) == sum(pad_light(0)) && !strcmp(ui.msg, N_SLCR[0]));
    turn(6, 1); r = (uint32_t)TSEL->p[P_SLCR]; run(60); ok = sum(pad_light(0)) > 4u * sum(pad_light(1)); turn(6, -1); run(60);
    ck("K7 moves the light too", r == 1u && ok && !TSEL->p[P_SLCR]);
    for (i = CE_COUNT - 1u, ok = 1; i < 16u; i++) { smk_pad(i, 700); run(40); ok &= !fm1_in.notes && !TSEL->p[P_SLCR] && !sum(pad_light(i)); smk_pad(i, 0); run(60); }
    if (CE_COUNT < 17) ck("a pad past the last effect: dark, and nothing", (int)ok);
    smk_button(panel.btn[B_HOME], 1); run(60); ok = smk_mode == SMK_PERF; run(700); ok &= ow_mute_on() && smk_mode == SMK_PERF;
    smk_pad(8, 700); run(40); smk_pad(8, 0); run(40); ok &= (ow.mute & 1u) != 0u; smk_pad(8, 700); run(40); smk_pad(8, 0); run(40);
    ok &= !(ow.mute & 1u); smk_button(panel.btn[B_HOME], 0); run(100); press(B_HOME, 40);
    ck("PERFORM: the pads are its own, track 1's mute the first below", (int)ok && smk_mode == SMK_FX);
    smk_button(FM1_BTN_RIGHT, 1); run(30); smk_button(FM1_BTN_RIGHT, 0); run(60);
    ck("> : the pads play the track", smk_mode == SMK_KEYS && led(fm1_led, FM1_BTN_RIGHT) && !led(fm1_led, FM1_BTN_LEFT));
    song.sel = 0; run(60);
    /* .. the FM-1's lower keys */
    for (i = 0, ok = 1; i < 16u; i++) {
        uint32_t p = i ^ 8u, white, w;                 /* the bottom row first */
        for (white = 0, w = 0; white < 27u; white++) if (!key_black(white) && w++ == i) break;
        smk_pad(p, 700); run(14);
        ok &= fm1_in.pads == 1u << p && fm1_in.notes == 1u << white;
        smk_pad(p, 0); run(14);
        ok &= !fm1_in.notes;
    }
    ck("the pads are the 16 lower keys, the bottom row the first eight", (int)ok);
    smk_pad(8, 700); smk_pad(9, 700); run(16);
    ck("two pads are two notes", fm1_in.notes == (1u | 1u << 2) && kb_chn[0] && kb_chn[2]);
    smk_pad(8, 0); smk_pad(9, 0); run(40);
    /* the knobs */
    for (i = 0; i < 8u; i++) turn(i, 1);               /* (seeded) */
    for (k = 0; k < 7u; k++) fm1_enc_take(k);
    for (i = 0, ok = 1; i < NE; i++) {
        static const uint8_t E[NE] = {4, 6, 5, 0, 1, 2, 3};
        ok &= panel.enc[i] == E[i] && panel.dir[i] == 1;
    }
    ck("K1..K4 are KNOB 1..4, K5 SELECT, K6 PRESETS, K7 ALGORITHM", (int)ok);
    { uint32_t s0 = song.sel; turn(4, 1); r = song.sel; turn(4, -1); ck("K5 to the right: the next track, and back", r == (s0 + 1u) % NTRK && song.sel == s0); }
    v0 = (int32_t)song.master_q12; turn(7, 5); run(300); v1 = (int32_t)song.master_q12; turn(7, -10); run(300);
    ck("K8 is the volume: up to the right, down to the left", v1 > v0 && (int32_t)song.master_q12 < v0);
    turn(7, -60); run(400); ok = song.master_q12 == 0u; turn(7, 60); run(400);
    ck("from silent to full", (int)ok && song.master_q12 >= 4080u);
    /* the lights */
    for (k = 0; k < 8u; k++) press(B_HOME, 40);
    run(200);
    ck("the pads are lit in the track's colour", smk_frames > 0u && sum(pad_light(8)) > 0u);
    n0 = smk_frames; run(3000);
    ck("nothing changes, nothing is sent", smk_frames - n0 < 60u);
    smk_pad(10, 700); run(60); ok = sum(pad_light(10)); smk_pad(10, 0); run(60);
    ck("a pad lights up while it is held", ok > sum(pad_light(10)) + 20u);
    { uint32_t top = 0; for (i = 0; i < 16u; i++) top = sum(pad_light(i)) > top ? sum(pad_light(i)) : top; ck("never brighter than about half", ok <= 3u * 128u && top <= 3u * 128u); }
    for (i = 0; i < 250u && !smk_frame[i]; i++) ;
    ck("a frame starts with its long low", i == 250u);
    /* PLAY: a song's own light, the sequencer runs */
    press(B_PLAY, 40); run(200);
    ck("PLAY plays, and its light is on", song.playing && led(fm1_led, FM1_BTN_PLAY));
    press(B_PLAY, 40); run(200);
    ck("PLAY stops", !song.playing);
    /* SEQ on a drum track: the pads are the steps, from the top left */
    for (k = 0; k < NTRK && !drum_track(TSEL); k++) turn(4, 1);
    press(B_SEQ, 60); run(100);
    if (!ow.wr) { press(B_REC, 40); run(100); }
    ck("SEQ on the drums, writing: the pads count from the top left", drum_track(TSEL) && ow_seq_on() && ow.wr && smk_mode == SMK_STEPS);
    for (i = 0, ok = 1; i < 16u; i++) {
        uint32_t was = ow_lanes(&trk[song.sel].step[i]), now;
        smk_pad(i, 700); run(30); smk_pad(i, 0); run(60);
        now = ow_lanes(&trk[song.sel].step[i]);
        ok &= now != was;
    }
    ck("pad n turns step n on or off, all sixteen", (int)ok);
    press(B_SEQ, 60); press(B_HOME, 40); run(100);
    ck("off that page they play again", smk_mode == SMK_KEYS);
    smk_pad(8, 700); run(30); press(B_SEQ, 60); r = fm1_in.notes; ok = smk_mode == SMK_STEPS; smk_pad(8, 0); run(20);
    ck("a pad held while that changes lets its own note go", r == 1u && ok && !fm1_in.notes);
    press(B_SEQ, 60);
    for (i = 0, ok = 1; i < 18u; i++) { smk_button(i, 1); run(12); ok &= fm1_in.buttons == 1u << i; smk_button(i, 0); run(20); }
    for (k = 0; k < 8u; k++) press(B_HOME, 40);
    smk_button(FM1_BTN_RIGHT, 1); run(30); smk_button(FM1_BTN_RIGHT, 0); run(60);
    smk_button(FM1_BTN_LEFT, 1); run(30); smk_button(FM1_BTN_LEFT, 0); run(60);
    ck("< : the effects again", smk_mode == SMK_FX && led(fm1_led, FM1_BTN_LEFT));
    ck("each of the 18 buttons is itself alone", (int)ok);
    press(B_ENV, 40); run(100); k = op.pg;
    for (i = 0; i < 4u; i++) { smk_button(i, 1); run(40); smk_button(i, 0); run(60); }
    ck("KNOB BANK, FADER BANK, < and > leave a page alone", k == OP_ENV && op.pg == OP_ENV);
    ck("the flash: only this firmware's own places", !n_never && !n_driver);
#if CRASH_LOG
    {   /* a crash since power-on: INFO shows it first, K3 to INFO and back; without one K3 does nothing */
        char b[32];
        ow_crash_line(1u, b); ok = !strncmp(b, STYLE_NAME " ", sizeof STYLE_NAME);
        press(B_HOME, 40); for (i = 0; i < OW_GLO_N + 1u && !(ow_glo_on() && ow.glo_pg == OW_GLO_N - 1u); i++) press(B_GLO, 40);
        ok &= ow_glo_on() && ow.glo_pg == OW_GLO_N - 1u;
        turn(2, 1); ok &= !ow_crash_off;
        crash_log.count = 2; crash_log.ms = 3849000u; crash_log.cores = 2; crash_log.supply = 5u << 4 | 14u; crash_log.pc = 0x0300046Eu;
        ok &= !strcmp(ow_crash_line(0, b), "CRASH") && !strcmp(b, "2, AFTER 1:04:09");
        ok &= !strcmp(ow_crash_line(2, b), "CORES") && !strcmp(b, "2,  1.35 / 1.50 V");
        ok &= !strcmp(ow_crash_line(4, b), "PC") && !strcmp(b, "0300046E");
        turn(2, 1); ok &= ow_crash_off == 1; turn(2, -1); ok &= !ow_crash_off;
        memset(&crash_log, 0, sizeof crash_log); press(B_HOME, 40);
        ck("GLOBE, INFO: the last crash first, K3 to INFO and back", (int)ok);
    }
#endif
    return bad != 0;
}

/* ------------------------------------------------------------------------------------------------------- playing --- */
static void key(uint32_t k, int on) { if (on) { smk_key(k, 1, 0); run(5); } smk_key(k, (uint32_t)on, (uint32_t)on); run(on ? 14 : 24); }
static void tap(uint32_t p) { smk_pad(p, 700); run(40); smk_pad(p, 0); run(60); }
static void btn(uint32_t id) { smk_button(id, 1); run(40); smk_button(id, 0); run(60); }
static void fade(uint32_t t, uint32_t v)               /* fader t to v / 127, as a hand does it */
{
    uint32_t a, n;
    for (a = 0; FM1_ADC_FADER_OF[a] != t; a++) ;
    for (n = 0; n < 24u; n++) {
        int32_t d = (int32_t)(v * 8u + 4u) - (int32_t)smk_analog[2][a];
        smk_analog[2][a] = (uint16_t)((int32_t)smk_analog[2][a] + (n == 23u ? d : d / 4));
        run(20);
    }
    run(300);
}
static int near1(int32_t a, int32_t b) { return a >= b - 1 && a <= b + 1; }
static uint32_t gates(uint32_t t) { uint32_t i, n = 0; for (i = 0; i < NVOICE; i++) n += trk[t].v[i].active && trk[t].v[i].gate; return n; }
static uint32_t keys_play(void)                        /* the lowest, a middle and the highest key: a note each, and gone again */
{
    static const uint8_t K[3] = {0, 17, 36};
    uint32_t i, ok = 1, n0 = gates(song.sel);
    for (i = 0; i < 3u; i++) { key(K[i], 1); ok &= gates(song.sel) == n0 + 1u; key(K[i], 0); ok &= gates(song.sel) == n0; }
    return ok;
}
static void calm(void)                                 /* stopped, nothing latched, nothing written, PATCH */
{
    uint32_t k;
    if (song.playing) press(B_PLAY, 40);
    song.rec = 0;
    if (ui.ml.on) ml_toggle();                         /* (GLOBE held: MIDI LEARN) */
    ow_hold_off |= ow_hold; ow_hold = 0;
    for (k = 0; k < 3u; k++) press(B_HOME, 40);
    for (k = 0; k < NTRK; k++) track_defaults_steps(&trk[k]);
    run(300);
}
static uint32_t bar_now(void) { return (uint32_t)TSEL->seq_idx / 16u + 1u; }
static void next_bar(void) { uint32_t b = (uint32_t)TSEL->seq_idx / 16u, n; run(60); for (n = 0; n < 4000u && ((uint32_t)TSEL->seq_idx / 16u == b || TSEL->seq_idx % 16u > 2u); n += 8u) { if (TSEL->seq_idx % 16u > 12u) b = 99u; run(8); if (b == 99u && TSEL->seq_idx % 16u < 4u) break; } run(30); }
static int test_hands(void)
{
    uint32_t i, k, ok, dr = 0, r;
    int32_t a, b;
    memset(nor, 0xFF, sizeof nor);
    boot(3000);
    for (k = 0; k < NTRK; k++) { trk[k].p[P_SLEN] = 128; track_defaults_steps(&trk[k]); if (drum_track(&trk[k])) dr = k; }
    song.sel = 0; run(60);
    ck("a synth on track 1, drums on another", !drum_track(&trk[0]) && dr);
    /* every page, every button held: the keys play */
    ok = keys_play();
    for (i = 0; i < 12u; i++) { press(i, 40); if (i == B_SCL) press(i, 40); r = keys_play(); if (!r) printf("    not after button %u\n", (unsigned)i); ok &= r; calm(); }
    ck("the keys play on every page", (int)ok);
    for (i = 0, ok = 1; i < 12u; i++) if (i != B_PLAY && i != B_REC) {
        smk_button(panel.btn[i], 1); run(700); r = keys_play(); if (!r) printf("    not with button %u held\n", (unsigned)i); ok &= r;
        smk_button(panel.btn[i], 0); run(100); r = keys_play(); if (!r) printf("    not after button %u was held\n", (unsigned)i); ok &= r;
        calm();
    }
    ck(".. and with a button held, and on the page that opens", (int)ok && !ow_mute_on());
    /* velocity */
    key(17, 1); a = trk[0].v[0].vel; for (i = 0; i < NVOICE; i++) if (trk[0].v[i].gate) a = trk[0].v[i].vel; key(17, 0);
    smk_key(17, 1, 0); run(60); smk_key(17, 1, 1); run(14); b = 0; for (i = 0; i < NVOICE; i++) if (trk[0].v[i].gate) b = trk[0].v[i].vel; key(17, 0);
    ck("a key hit fast is louder than one pressed slowly", a > b + 10 && b > 0);
    btn(FM1_BTN_RIGHT);
    smk_pad(8, 1000); run(40); for (i = 0, a = 0; i < NVOICE; i++) if (trk[0].v[i].gate) a = trk[0].v[i].vel; smk_pad(8, 0); run(60);
    smk_pad(8, 260); run(40); for (i = 0, b = 0; i < NVOICE; i++) if (trk[0].v[i].gate) b = trk[0].v[i].vel; smk_pad(8, 0); run(60);
    ck(".. a pad too", a > b + 10 && b > 0);
    press(B_GLO, 40); press(B_GLO, 40); ok = ow.glo_pg == 1u; turn(3, 6); ok &= fm1_vel_mode == 3u;
    key(17, 1); for (i = 0; i < NVOICE; i++) if (trk[0].v[i].gate) ok &= trk[0].v[i].vel == 100; key(17, 0);
    turn(3, -9); ok &= fm1_vel_mode == 1u; turn(3, 1); ok &= fm1_vel_mode == 0u; press(B_HOME, 40);
    ck("GLOBE, AUDIO: VELOCITY: LIGHTER NORMAL HARDER FIXED (100)", (int)ok && !(ow_prefs & 0x18u));
    {   /* GLOBE, SCREEN: B & W: the screen without a colour, the keyboard's own boxes too, the pads' lights as they were; its
         * bit beside VELOCITY's, which stays */
        uint32_t lights[16], col[5], n = 0, q;
#define BW_COL(o) do { run(300); for (q = 0, col[o] = 0; q < 240u * 240u; q++) { uint32_t c = (web_fb[q] >> 8 | web_fb[q] << 8) & 0xFFFFu; \
            col[o] += (c >> 11) != (c & 31u) || (c >> 5 & 63u) != ((c & 31u) << 1 | (c & 31u) >> 4); } } while (0)
        for (q = 0; q < 16u; q++) lights[q] = smk_pad_c[q];
        BW_COL(0); ok = col[0] > 200u;
        for (i = 0; i < OW_GLO_N && !str_eq(OW_GLO_PAGE[i], "SCREEN"); i++) ;
        press(B_GLO, 40); while (ow.glo_pg != i && n++ < OW_GLO_N) press(B_GLO, 40);
        ok &= ow.glo_pg == i; turn(0, 2); ok &= ow_bw == 1u && !(ow_prefs & 0x18u) && fm1_vel_mode == 0u; BW_COL(1);
        press(B_HOME, 40); BW_COL(2);
        ok &= !memcmp(lights, smk_pad_c, sizeof lights);
        turn(7, 1); BW_COL(3);                             /* (the volume's box) */
        smk_button(FM1_BTN_KBANK, 1); run(700); BW_COL(4); smk_button(FM1_BTN_KBANK, 0); run(1500);
        ok &= !col[1] && !col[2] && !col[3] && !col[4];
        ow_prefs |= 0x18u; run(60); ok &= ow_bw == 1u && fm1_vel_mode == 3u; ow_prefs &= (uint8_t)~0x18u; run(60);
#if CRASH_LOG
        ow_crash_screen(); q = web_fb[239u * 240u]; q = (q >> 8 | q << 8) & 0xFFFFu;
        ck("the crash screen is red in B & W too", q == UI_CRASH_BG && !ow_bw);
        ow_bw = 1; ux.gen++;
#endif
        ow_bw_byte &= (uint8_t)~OWP_BW; BW_COL(0); ok &= !ow_bw && col[0] > 200u;
        ck("GLOBE, SCREEN: B & W: no colour on any box, the pads' lights stay; VELOCITY and it leave each other alone", (int)ok);
    }
    btn(FM1_BTN_LEFT);
    /* drums on the outer keys and the pads */
    song.sel = (uint8_t)dr; run(60);
    {
        static const uint8_t OUT[10] = {36, 42, 38, 46, 39, 42, 36, 46, 38, 39};
        for (i = 0, ok = 1; i < 10u; i++) { k = i < 5u ? i : i + 27u; key(k, 1); ok &= kb_note[27u + i] == OUT[i]; key(k, 0); }
        ck("drums: the five keys on either side are KICK HAT SNARE OPEN HAT CLAP, hands crossed or not", (int)ok);
        key(0, 1); r = gates(dr); trk[dr].v[0].vel = 1; for (i = 0; i < NVOICE; i++) trk[dr].v[i].vel = 1; key(33, 1);
        for (i = 0, r = 0; i < NVOICE; i++) r += trk[dr].v[i].vel > 1u; key(33, 0); key(0, 0);
        ck("the same drum with the other hand, the first still down: it plays again", r == 1u);
    }
    btn(FM1_BTN_RIGHT);
    for (i = 0, ok = 1; i < 16u; i++) { smk_pad(i ^ 8u, 700); run(40); ok &= fm1_in.notes == 1u << i && kb_note[i] == OW_DKEY[i]; smk_pad(i ^ 8u, 0); run(60); }
    ck("drums: > the pads are the first 16 drums, KICK at the bottom left", (int)ok);
    key(5, 1); smk_pad(8, 700); run(40); ok = kb_chn[0]; smk_pad(8, 0); run(60); ok &= kb_chn[0] != 0u; key(5, 0); ok &= !kb_chn[0];
    ck("a pad and its key at once: one lets go, the other holds on", (int)ok);
    /* SEQ, drums */
    press(B_SEQ, 60); if (!ow.wr) press(B_SCL, 60);
    key(33, 1); key(33, 0); ok = ow_glane() == 0u; key(5 + 13, 1); key(5 + 13, 0); ok &= ow_glane() == 13u && ow.bank == 1u; key(2, 1); key(2, 0); ok &= ow_glane() == 2u;
    ck("SEQ, drums: a key picks its drum", (int)ok && smk_mode == SMK_STEPS && !ow_lanes(&trk[dr].step[0]));
    tap(4); ok = ow_lanes(&trk[dr].step[4]) == 4u; tap(0); ok &= ow_lanes(&trk[dr].step[0]) == 4u; tap(4); ok &= !ow_lanes(&trk[dr].step[4]);
    smk_pad(0, 700); run(500); smk_pad(0, 0); run(60); ok &= ow.sel == 0 && ow_lanes(&trk[dr].step[0]) == 4u;
    ck(".. its steps on the pads, again: off, held: chosen", (int)ok);
    smk_button(panel.btn[B_SCL], 1); run(60); ok = smk_mode == SMK_DTOOLS && !smk_pp.shown; run(500); ok &= smk_pp.shown == SMK_P_TOOLS; ok &= sum(pad_light(0)) > 4u * sum(pad_light(1)) && sum(pad_light(1)) && !sum(pad_light(5)) && sum(pad_light(15)) > 4u * sum(pad_light(14));
    { ds_hit_t h; tap(7); ok &= ow_lget(&trk[dr].step[0], 2, &h) && h.acc; tap(1); ok &= ow_lget(&trk[dr].step[0], 2, &h) && h.roll == 2u; tap(14); ok &= ow_lget(&trk[dr].step[0], 2, &h) && ow_hchance(&h) == 75u;
      tap(3); tap(12); ok &= ow_lget(&trk[dr].step[0], 2, &h) && h.roll == 4u && ow_hchance(&h) == 25u && h.acc; tap(0); tap(15); tap(4); tap(9); ok &= ow_lget(&trk[dr].step[0], 2, &h) && h.roll == 1u && ow_hchance(&h) == 100u && ow_lanes(&trk[dr].step[0]) == 4u; }
    run(600); smk_button(panel.btn[B_SCL], 0); run(80);
    ck(".. SCALE held: 1 to 4 hits, ACC, chance for the hit chosen, each on its own pad and in the box; let go: the steps, still WRITE, no fill", (int)ok && ow.wr && smk_mode == SMK_STEPS && !fl.req && !fl.st && !smk_pp.shown);
    btn(FM1_BTN_RIGHT); ok = ow.bar == 1u; btn(FM1_BTN_LEFT); btn(FM1_BTN_LEFT); ck("< > a bar back, a bar on", (int)ok && ow.bar == 0u);
    press(B_SCL, 60); ok = !ow.wr && smk_mode == SMK_KEYS; tap(9); ck("SCALE tapped: PLAY, the pads play the drums and write nothing", (int)ok && !ow_lanes(&trk[dr].step[9])); press(B_SCL, 60);
    /* SEQ, a synth */
    song.sel = 0; run(80);
    tap(5); ok = ow.sel == 5 && !fm1_in.notes; key(0, 1); key(36, 1); key(0, 0); key(36, 0);
    ck("SEQ, a synth: a pad chooses the step, keys put a chord there, the lowest and the highest too", ok && trk[0].step[5].n == 2u && trk[0].step[5].note[0] == 48u && trk[0].step[5].note[1] == 84u);
    ok = ow.sel > 5; tap(5); smk_button(panel.btn[B_SCL], 1); run(560); ok &= smk_mode == SMK_TOOLS && smk_pp.shown == SMK_P_TOOLS;
    { uint32_t a8 = pad_light(4), b8 = pad_light(6); ok &= a8 && b8 && (a8 >> 16) > (a8 >> 8 & 255u) && (b8 & 255u) > (b8 >> 16); }      /* (teal, violet) */
    tap(2); ok &= step_ratchet(&trk[0].step[5]) == 3u; tap(6); tap(7); ok &= (trk[0].step[5].flags & (SF_SLIDE | SF_ACCENT)) == (SF_SLIDE | SF_ACCENT);
    tap(6); ok &= !(trk[0].step[5].flags & SF_SLIDE); tap(6);
    tap(14); ok &= step_chance(&trk[0].step[5]) == 75u; tap(4); ok &= trk[0].step[5].note[0] == 36u; tap(5); ok &= trk[0].step[5].note[0] == 48u; tap(10); tap(8); ok &= ow.clip_kind == 1u;
    smk_button(panel.btn[B_SCL], 0); run(60); tap(12); smk_button(panel.btn[B_SCL], 1); run(30); tap(9); smk_button(panel.btn[B_SCL], 0); run(60);
    ok &= trk[0].step[12].n == 2u && ow.wr; tap(5); smk_button(panel.btn[B_SCL], 1); run(30); tap(11); smk_button(panel.btn[B_SCL], 0); run(60);
    ck(".. SCALE held: x3 OCT SLIDE ACC, COPY PASTE CLEAR, chance", (int)ok && !(trk[0].step[5].time == ST_NOTE && trk[0].step[5].n));
    /* PERFORM */
    for (k = 0; k < NTRK; k++) track_defaults_steps(&trk[k]);
    song.g[G_BPM] = 160;
    arr.sec[0] = (arr_sec_t){0, 1, 1, 0}; arr.sec[1] = (arr_sec_t){1, 2, 3, 0}; arr.sec[2] = (arr_sec_t){4, 1, 4, 0};
    smk_button(panel.btn[B_HOME], 1); run(700); smk_button(panel.btn[B_HOME], 0); run(60);
    ck("PERFORM: a part each, unused ones dark", ow_mute_on() && sum(pad_light(0)) && sum(pad_light(2)) && !sum(pad_light(3)) && !sum(pad_light(7)));
    ok = keys_play(); press(B_OCTUP, 40); ok &= song.octave == 1 && ow_mute_on(); press(B_OCTDN, 40); ok &= song.octave == 0;
    ck(".. the keys play, OCTAVE is theirs, the page stays", (int)ok && ow_mute_on());
    press(B_PLAY, 40); tap(1); ok = ar_sec_next() == 1u; next_bar(); ok &= bar_now() == 2u; next_bar(); ok &= bar_now() == 3u; next_bar(); ok &= bar_now() == 2u;
    ck("a part tapped: from the next bar, round and round", (int)ok && ar_sec_now() == 1u && ar_holds());
    btn(FM1_BTN_RIGHT); next_bar(); ok = bar_now() == 5u; btn(FM1_BTN_LEFT); next_bar(); ok &= bar_now() == 2u; tap(1); next_bar(); next_bar(); next_bar(); ok &= bar_now() == 5u;
    ck("< > the part before, the next; tapped again: the song goes on", (int)ok && ow_mute_on() && song.playing);
    /* a part let go in its last bar: the bar after it (it went to the first part's) */
    tap(1); next_bar(); next_bar(); ok = bar_now() == 3u && ar_peek(1) == 1u; tap(1); ok &= ar_peek(1) == 3u && ar_peek(2) == 4u; next_bar(); r = bar_now(); ok &= r == 4u && !ar.on && !ar.alone; next_bar(); ok &= bar_now() == 5u;
    tap(2); next_bar(); next_bar(); ok &= bar_now() == 5u; tap(2); next_bar(); if (!ok || bar_now() != 6u) printf("  (let go: bars %u, %u)\n", r, bar_now());
    ck("a part let go at its end: the bar after it, not the first part's", (int)ok && bar_now() == 6u);
    tap(1); ar_repeat(); ok = ar.qsec == 2u; ow_play_reset(); ok &= !ar.qsec && !ar.qrow && !ar.qloop && !ar.extra; r = bar_now(); next_bar(); ok &= bar_now() == r + 1u;
    ck("another song: what was asked for in the one before is forgotten", (int)ok);
    for (r = 0, ok = 1; r < 2u; r++) {                     /* a part goes round by itself, then a beat, or CLEAR SONG: the whole song */
        arr_t ka = arr; uint32_t seen = 0;
        tap(2); next_bar(); next_bar(); ok &= ar.alone && ar.loop && bar_now() == 5u;
        if (r) { ow.song_clr_ms = 0; ow_song_clear_tap(); ow_song_clear_tap(); } else ow_load_rhythm(ow_rhy_of(2u));
        ok &= !ar.loop && !ar.alone && song.playing;
        for (k = 0; k < NTRK; k++) trk[k].p[P_SLEN] = 64;
        song.g[G_BPM] = 160; arr = ka; next_bar();
        for (k = 0; k < 4u; k++) { next_bar(); seen |= 1u << (bar_now() - 1u); }
        if (seen != 15u) printf("  (%s: bars %x)\n", r ? "clear" : "beat", seen);
        ok &= seen == 15u; for (k = 0; k < NTRK; k++) trk[k].p[P_SLEN] = 128;
    }
    song.sel = 0; run(60); ck("a part goes round by itself, then a beat or CLEAR SONG: all of the new song's bars", (int)ok);
    for (i = 0, ok = 1; i < 4u; i++) { r = sum(pad_light(8u + i)); tap(8u + i); run(60); ok &= ow.mute == 1u << i && r > 4u * sum(pad_light(8u + i)); tap(8u + i); }
    ck("mute 1..4 below: lit while it is to be heard", (int)ok && !ow.mute);
    smk_pad(12, 700); run(60); ok = perf_k[0] < 0 && !fm1_in.notes; smk_pad(13, 700); run(60); ok &= perf_band; smk_pad(12, 0); run(60); ok &= perf_k[0] > 0; smk_pad(13, 0); run(60);
    ck("LP, HP while held, both: a band", (int)ok && !perf_k[0] && !perf_band);
    trk[0].p[P_SLCR] = 3; tap(14); ok = bend_off; tap(14); ok &= !bend_off; smk_pad(14, 700); run(500); ok &= bend_all == 1u; smk_pad(14, 0); run(60); trk[0].p[P_SLCR] = 0;
    ck("the effects: tapped off and on, held this one on every track", (int)ok && !bend_all);
    tap(15); ck("FILL", fl.req || fl.st);
    smk_button(panel.btn[B_SCL], 1); run(500); ok = smk_mode == SMK_PERF2 && ow_mute_on(); tap(1); ok &= ow.solo == 2u; tap(1); ok &= !ow.solo;
    smk_pad(4, 700); run(60); ok &= smk_ui == 1u << ow_key(1, 2); smk_pad(4, 0); run(60); tap(7); smk_button(panel.btn[B_SCL], 0); run(60);
    ck("SCALE held: solo 1..4, SWEEP, REPEAT AGAIN TO END; let go: the parts", (int)ok && smk_mode == SMK_PERF && ow_mute_on() && !ow_hold && !smk_ui);
    press(B_PLAY, 40);
    arr.row[0] = (arr_row_t){0, 1, 0, 0}; arr.row[1] = (arr_row_t){1, 1, 0, 0}; arr.nrow = 2; arr.end = ARR_TOP; tap(1); press(B_PLAY, 40);
    ck("stopped, a part tapped: PLAY starts there", bar_now() == 2u); tap(2); next_bar(); next_bar(); ok = bar_now() == 5u; next_bar(); ok &= bar_now() == 5u; tap(0); next_bar(); ok &= bar_now() == 1u; next_bar(); ok &= bar_now() == 2u;
    ck("a part no row plays goes round; a part with a row: the arrangement goes on from it", (int)ok);
    press(B_PLAY, 40); press(B_HOME, 40);
    {   /* stopped: a part asked for before PLAY leaves the top bar as it is, the song's name and tempo */
        static uint16_t top[240 * 16];
        run(1500); memcpy(top, (const void *)web_fb, sizeof top); ok = !song.playing && !ow_mute_on();
        ar_part(2); run(300); ok &= ar_sec_next() == 2u && !memcmp(top, (const void *)web_fb, sizeof top);
        ck("stopped, a part asked for: the top bar keeps the song's name and tempo", (int)ok); ar_part(2);
    }
    /* ARRANGE */
    press(B_SEQ, 60); smk_button(panel.btn[B_SEQ], 1); run(700); smk_button(panel.btn[B_SEQ], 0); run(60); press(B_SEQ, 60); press(B_SEQ, 60); ow.arow = 0; run(60);
    ok = smk_mode == SMK_ARR && ow.spg == 2u; tap(9); ok &= arr.row[0].mute == 2u; ok &= keys_play(); tap(14); ok &= arr.nrow == 3u && arr.row[1].mute == 2u; tap(15); ok &= arr.nrow == 2u;
    ck("ARRANGE: a row's mutes, copy, delete on the pads; the keys play", (int)ok);
    arr.nrow = 0; for (k = 0; k < 4u; k++) press(B_HOME, 40);
    /* the volume's box */
    turn(7, 2); ok = smk_pp.shown == SMK_P_METER && smk_pp.pct == (uint32_t)(smk_volume * 100 + 511) / 1023u; run(1500); ck("the volume shows as it turns, and goes", (int)ok && !smk_pp.shown);
    /* the faders */
    song.sel = 0; select_engine(ENGI_P600); run(60); for (k = 0; k < 4u; k++) fade(k, 60);
    trk[0].p[P_ATK] = 100; trk[0].p[P_DEC] = 0; run(60); fade(0, 64); ok = trk[0].p[P_ATK] >= 100 && trk[0].p[P_ATK] <= 103 && smk_pp.shown == SMK_P_FADERS; fade(0, 94); ok &= trk[0].p[P_ATK] > 108 && trk[0].p[P_ATK] < 119;
    fade(0, 127); ok &= trk[0].p[P_ATK] == 127; fade(0, 40); ok &= near1(trk[0].p[P_ATK], 40); fade(0, 0); ok &= !trk[0].p[P_ATK]; fade(1, 127); ok &= trk[0].p[P_DEC] == 127;
    ck("a fader takes the value along from where it is: no jump, and its ends are the value's", (int)ok);
    k = 0; { static const uint8_t ID[4] = {P_ATK, P_DEC, P_SUS, P_REL}; for (ok = 1; k < 4u; k++) { fade(k, 0); fade(k, 127); ok &= trk[0].p[ID[k]] == 127 && trk[1].p[P_LEVEL] == trk[0].p[P_LEVEL]; } }
    ck("SHAPE: the selected track's ATTACK DECAY SUSTAIN RELEASE", (int)ok && led(fm1_led, FM1_BTN_FBANK));
    song.sel = (uint8_t)dr; run(60); key(2, 1); key(2, 0); fade(0, 0); { const int8_t *v = ow_dk[trk_index(&trk[dr]) % NPART][ow_dk_sel[dr] % DV_NLANE]; ok = v[DK_TUNE] == -12; fade(1, 127); fade(1, 0); ok &= v[DK_DECAY] == -64; fade(0, 127); ok &= v[DK_TUNE] == 12; fade(0, 64); fade(1, 64); }
    ck(".. drums: TUNE DECAY TONE LEVEL of the drum played last", (int)ok); song.sel = 0; run(60);
    btn(FM1_BTN_FBANK); fade(0, 0); fade(1, 127); ok = !trk[0].p[P_E4] && trk[0].p[P_E5] == 127 && smk_fd.bank == SMK_F_SOUND;
    { uint32_t e, n; for (e = 0; e < NENGINES; e++) if (ENGINES[e]->name[0] != '-' && e != ENGI_DRUM) { select_engine(e); run(20); for (k = n = 0; k < 4u; k++) { smk_fdv_t v; char tx[16]; smk_fd_of(k, &v); smk_fd_text(&v, tx); n += v.id != 0xFFu && v.lb[0] && tx[0]; if (v.id != 0xFFu && text_w(&AF_S, v.lb) > 57) printf("    wide: %s\n", v.lb); } if (n < 2u) printf("    only %u on %s\n", (unsigned)n, ENGINES[e]->name); ok &= n >= 2u; } }
    ck("SOUND: what makes the sound, on every engine", (int)ok);
    btn(FM1_BTN_FBANK); ok = smk_fd.bank == SMK_F_FX; for (k = 0; k < 4u; k++) { fade(k, 0); fade(k, 127); } ok &= trk[0].p[P_CHOR] == 127 && trk[0].p[P_DLY] == 127 && trk[0].p[P_REV] == 127 && trk[0].p[P_SLRATE] == 0;
    for (k = 0; k < 3u; k++) fade(k, 0); ck("EFFECTS: CHORUS DELAY REVERB and the machine's amount", (int)ok && !trk[0].p[P_REV]);
    btn(FM1_BTN_FBANK); ok = smk_fd.bank == SMK_F_VOL && !led(fm1_led, FM1_BTN_FBANK); for (k = 0; k < 4u; k++) { fade(k, 127); fade(k, 0); fade(k, 20u + 20u * k); ok &= near1(trk[k].p[P_LEVEL], (int32_t)(20u + 20u * k)); }
    btn(FM1_BTN_FBANK); ck("VOLUMES: a track each; and round", (int)ok && smk_fd.bank == SMK_F_SHAPE);
    /* the wheels */
    song.sel = 0; run(60);
    smk_analog[2][FM1_ADC_C_PITCH] = 900; run(600); ok = midi_bend_target[0] == 512; smk_analog[2][FM1_ADC_C_PITCH] = 200; run(600); ok &= midi_bend_target[0] < -350; smk_analog[2][FM1_ADC_C_PITCH] = 515; run(600);
    ck("PITCH: up 2 semitones, down, and at rest exactly none", (int)ok && !midi_bend_target[0] && !midi_bend_target[1]);
    smk_analog[2][FM1_ADC_C_PITCH] = 900; run(600); song.sel = 1; run(100); ok = !midi_bend_target[0]; smk_analog[2][FM1_ADC_C_PITCH] = 512; run(600); song.sel = 0; run(60);
    ck(".. another track chosen meanwhile: the first goes back", (int)ok);
    { int16_t p0[P_COUNT]; memcpy(p0, trk[0].p, sizeof p0); ok = !smk_mv_a[0]; smk_analog[2][FM1_ADC_C_MOD] = 474; run(600); ok &= trk[0].mw == 127 && (smk_mv_a[0] > 4u || smk_mod_own(&trk[0])) && smk_pp.shown == SMK_P_METER && smk_pp.pct == 100u;
      smk_analog[2][FM1_ADC_C_MOD] = 552; run(600); ok &= trk[0].mw > 50 && trk[0].mw < 78;
      key(17, 1); run(300); smk_analog[2][FM1_ADC_C_MOD] = 627; run(600); key(17, 0); ok &= !trk[0].mw && !smk_mv_a[0];
      ck("MOD: up is up; the sound's movement comes in, and goes; the sound itself stays as it was", (int)ok && !memcmp(p0, trk[0].p, sizeof p0)); }
    for (k = 0, r = 0; k < 4000u; k++) {               /* anything, in any order; then everything let go */
        uint32_t x = (r = r * 1664525u + 1013904223u) >> 8;
        switch (x % 7u) {
        case 0: case 1: smk_key(x / 7u % 37u, (x >> 20) & 1u, (x >> 20) & 1u); break;
        case 2: case 3: smk_pad(x / 7u % 16u, (x >> 20) & 1u ? 300u + x % 700u : 0u); break;
        case 4: if (x / 7u % 18u != FM1_BTN_BT) smk_button(x / 7u % 18u, (x >> 20) & 1u); break;
        case 5: smk_analog[2][x / 7u % 6u] = (uint16_t)((x >> 12) % 1024u); break;
        default: if ((x >> 9) % 4u == 0u) turn(x / 7u % 7u, (int32_t)(x >> 20) % 5 - 2);
        }
        run(6);
    }
    for (i = 0; i < 37u; i++) smk_key(i, 0, 0);
    for (i = 0; i < 16u; i++) smk_pad(i, 0);
    for (i = 0; i < 18u; i++) smk_button(i, 0);
    run(100); if (song.playing) press(B_PLAY, 40); if (ow_hold) { ow_hold_off |= ow_hold; ow_hold = 0; } run(200);
    ck("4000 things at random, everything let go: nothing hangs, nothing is held", !fm1_in.notes && !smk_out && !smk_ui && !smk_ui_down && !ow.thr);
    for (i = 0, ok = 1; i < KB_N; i++) ok &= !kb_chn[i];
    ck(".. no key still sounds", (int)ok);
    ck("the flash: only this firmware's own places", !n_never && !n_driver);
    return bad != 0;
}

/* -------------------------------------------------------------------------------------- KNOB BANK, the pedal, MIDI OUT --- */
static void pedal(uint32_t v) { smk_analog[2][FM1_ADC_C_PEDAL] = (uint16_t)v; run(60); }
static int32_t bright(uint32_t t, int32_t tone)        /* the highs of a note on track t with that TONE, in tenths of a dB */
{
    float b[128], y = 0, hi = 0;
    uint32_t i, n;
    trk[t].p[P_TONE] = (int16_t)tone; run(200); key(20, 1);
    for (n = 0; n < 60u; n++) { web_render(128); for (i = 0; i < 128u; i++) { b[i] = out_l[i]; y += .25f * (b[i] - y); if (n > 9u) hi += (b[i] - y) * (b[i] - y); } }
    key(20, 0); run(900); trk[t].p[P_TONE] = 0;
    return (int32_t)(100.f * log10f(hi + 1e-12f));
}
static uint32_t jack_has(uint32_t from, uint32_t st, uint32_t d1)   /* how many messages st d1 since byte from (d1 256: a byte alone) */
{
    uint32_t i, n = 0;
    for (i = from; i < smk_jack_n; i++) n += smk_jack[i & 4095u] == st && (d1 > 255u || (i + 1u < smk_jack_n && smk_jack[(i + 1u) & 4095u] == d1));
    return n;
}
static int jack_whole(uint32_t from)                   /* .. every note message is three bytes, a song's number two, a clock byte allowed anywhere */
{
    uint32_t i, left = 0;
    for (i = from; i < smk_jack_n; i++) {
        uint8_t b = smk_jack[i & 4095u];
        if (b >= 0xF8u) continue;
        if (b & 0x80u) { if (left) return 0; left = b == 0xF3u ? 1u : 2u; } else { if (!left) return 0; left--; }
    }
    return !left;
}
static int test_pedal2(void)                           /* a pedal that rests closed and opens as it goes down */
{
    int ok;
    memset(nor, 0xFF, sizeof nor);
    smk_pedal_rest = 40;
    boot(3000); song.sel = 0; trk[0].p[P_SLEN] = 128; track_defaults_steps(&trk[0]); run(60);
    key(17, 1); key(17, 0); ok = !smk_ped && !gates(0);
    pedal(1000); key(17, 1); key(17, 0); ok &= smk_ped && gates(0) == 1u; pedal(40);
    ck("a pedal wired the other way round works the same", ok && !smk_ped && !gates(0));
    return bad != 0;
}
static int test_jacks(void)
{
    uint32_t i, k, n0, ok, mc;
    int32_t a, b, c, lv, m0;
    int16_t p0[P_COUNT], p1[P_COUNT];
    memset(nor, 0xFF, sizeof nor);
    boot(3000);
    for (k = 0; k < NTRK; k++) { trk[k].p[P_SLEN] = 128; track_defaults_steps(&trk[k]); }
    song.sel = 0; run(60);
    for (i = 0; i < 8u; i++) { turn(i, 1); turn(i, -1); }
    run(1500);
    /* KNOB BANK */
    memcpy(p0, trk[0].p, sizeof p0); lv = song.master_q12; m0 = song.sel;
    btn(FM1_BTN_KBANK); ck("KNOB BANK tapped: a hint, nothing changes", ui.msg_t && !strncmp(ui.msg, "HOLD IT", 7) && !smk_pp.shown && !memcmp(p0, trk[0].p, sizeof p0));
    smk_button(FM1_BTN_KBANK, 1); run(430); ok = !smk_pp.shown; run(200); ok &= smk_pp.shown == SMK_P_KNOBS && led(fm1_led, FM1_BTN_KBANK); smk_button(FM1_BTN_KBANK, 0); run(200);
    ck("held half a second: its box; let go: gone", (int)ok && !smk_pp.shown && !led(fm1_led, FM1_BTN_KBANK));
    for (k = 0; k < 4u; k++) { trk[k].p[P_SLCR] = (int16_t)(k + 1u); trk[k].p[P_SLRATE] = 64; } run(60);
    memcpy(p0, trk[0].p, sizeof p0); memcpy(p1, trk[2].p, sizeof p1);
    smk_button(FM1_BTN_KBANK, 1); run(60);
    turn(0, -5); run(60); ok = smk_pp.shown == SMK_P_KNOBS;
    turn(1, 4); turn(2, -70); turn(3, 70); for (k = 0; k < 4u; k++) turn(4 + k, k & 1u ? 6 : -6);
    ok &= trk[0].p[P_TONE] < 0 && trk[1].p[P_TONE] > 0 && trk[2].p[P_TONE] == -64 && trk[3].p[P_TONE] == 63;
    ck("held and turned: K1..K4 the tone of tracks 1..4, the box at once", (int)ok);
    ck(".. K5..K8 how much of their effect", trk[0].p[P_SLRATE] > 64 && trk[1].p[P_SLRATE] < 64 && trk[2].p[P_SLRATE] > 64 && trk[3].p[P_SLRATE] < 64);
    ck(".. and nothing else: not the volume, the track, the sound or the effect chosen", song.master_q12 == lv && (int32_t)song.sel == m0 && trk[2].p[P_SLCR] == 3 && trk[3].p[P_SLCR] == 4);
    trk[0].p[P_TONE] = trk[2].p[P_TONE] = 0; for (i = 0; i < P_COUNT; i++) if (i != P_SLRATE && (p0[i] != trk[0].p[i] || p1[i] != trk[2].p[i])) { printf("    p%u\n", (unsigned)i); ok = 0; }
    ck(".. every other value as it was", (int)ok);
    { static uint16_t f0[240 * 240]; trk[1].p[P_SLCR] = 0; run(150); memcpy(f0, web_fb, sizeof f0); a = trk[1].p[P_SLRATE]; turn(5, 6); run(150);
      for (k = i = 0; i < 240u * 16u; i++) k += f0[(160u + i / 240u) * 240u + i % 240u] != web_fb[(160u + i / 240u) * 240u + i % 240u];
      ck(".. a track with no effect: its knob changes nothing and the box says so", trk[1].p[P_SLRATE] == a && k > 60u); trk[1].p[P_SLCR] = 2; run(60); }
    trk[1].p[P_TONE] = 1; turn(1, -1); ok = !trk[1].p[P_TONE]; trk[1].p[P_TONE] = 2; run(200); turn(1, -1); run(300); turn(1, -1); run(300); ok &= !trk[1].p[P_TONE]; turn(1, -1); ok &= trk[1].p[P_TONE] == -1; ck(".. it stops at the middle on the way", (int)ok);
    key(17, 1); ok = gates(0) == 1u; key(17, 0); ck(".. the keys play meanwhile", (int)ok);
    smk_button(FM1_BTN_KBANK, 0); run(200);
    a = trk[0].p[P_LEVEL]; turn(0, -4); ok = trk[0].p[P_LEVEL] < a && !trk[0].p[P_TONE]; turn(7, -5); run(300);
    ck("let go: K1 and K8 are what they were", (int)ok && song.master_q12 < lv); turn(7, 5); turn(0, 4);
    for (k = 0; k < 4u; k++) { trk[k].p[P_SLCR] = trk[k].p[P_TONE] = 0; }
    key(17, 1); run(200); key(17, 0); ck("TONE in the middle: nothing runs", !smk_tn[0].on);
    a = bright(0, -64); b = bright(0, 0); c = bright(0, 63);
    printf("    (the highs of a note: %+.1f dB at the bottom, %+.1f dB at the top)\n", (a - b) / 10., (c - b) / 10.);
    ck("TONE is heard: clearly darker, clearly brighter", a < b - 60 && c > b + 15);
    /* the pedal */
    calm(); song.sel = 0; trk[0].p[P_VOICE] = V_POLY; run(60);
    key(10, 1); pedal(60); key(10, 0); ok = smk_ped && gates(0) == 1u; key(14, 1); key(14, 0); ok &= gates(0) == 2u;
    key(10, 1); ok &= gates(0) == 2u; key(10, 0); ok &= gates(0) == 2u;
    pedal(1000); ok &= !smk_ped && !gates(0) && !ped_lo && !ped_hi;
    ck("the pedal down: keys let go sound on, struck again they start again; up: all end", (int)ok);
    pedal(60); key(34, 1); key(34, 0); key(12, 1); pedal(1000); ok = gates(0) == 1u; key(12, 0); ck(".. a key still down when it comes up sounds on; the outer keys too", (int)ok && !gates(0));
    pedal(60); key(17, 1); key(17, 0); song.sel = 1; run(60); ok = gates(0) == 1u; pedal(1000); ck(".. another track chosen meanwhile: the first one's notes end", (int)ok && !gates(0)); song.sel = 0; run(60);
    pedal(820); key(17, 1); key(17, 0); ck(".. a small wobble of the reading is nothing", !smk_ped && !gates(0)); pedal(1000);
    for (k = 0; k < NTRK && !drum_track(&trk[k]); k++) ; song.sel = (uint8_t)k; run(60); pedal(60); key(17, 1); key(17, 0); ck(".. drums do not hang", !ped_lo && !ped_hi); pedal(1000); song.sel = 0; run(60);
    pedal(60); press(B_SCL, 40); ok = (ow_hold & 1u) != 0u; key(17, 1); key(17, 0); key(20, 1); key(20, 0); press(B_SCL, 40); ok &= !(ow_hold & 1u) && !gates(0); pedal(1000); ck(".. HOLD keeps working with it", (int)ok && !gates(0));
    /* MIDI OUT */
    mc = trk_midi_ch(0); run(200); ow_prefs &= ~7u; run(40);
    n0 = smk_jack_n; key(17, 1); k = smk_jack[(n0 + 1u) & 4095u]; ok = smk_jack_n == n0 + 3u && smk_jack[n0 & 4095u] == (0x90u | mc) && smk_jack[(n0 + 2u) & 4095u]; key(17, 0);
    ck("a key: its note out of MIDI OUT, with no computer, and its end", (int)ok && smk_jack_n == n0 + 6u && jack_has(n0, 0x80u | mc, k) == 1u);
    n0 = smk_jack_n; pedal(60); key(17, 1); key(17, 0); ok = !jack_has(n0, 0x80u | mc, k); pedal(1000); ck(".. with the pedal down it ends as the pedal comes up", (int)ok && jack_has(n0, 0x80u | mc, k) == 1u);
    ow_prefs = (uint8_t)(ow_prefs & ~7u | 2u); run(40); n0 = smk_jack_n; key(17, 1); key(17, 0); ck("GLOBE's NOTE OUT off: none", smk_jack_n == n0);
    ow_prefs = (uint8_t)(ow_prefs & ~7u | 1u); run(300); n0 = smk_jack_n; press(B_PLAY, 40); run(1850); ok = jack_has(n0, 0xFAu, 256u) == 1u; i = jack_has(n0, 0xF8u, 256u); press(B_PLAY, 40); run(100);
    printf("    (%u clocks in about 2 s at a new song's tempo)\n", (unsigned)i);
    ck("CLK OUT on: start, clock, stop", (int)ok && i > 24u && jack_has(n0, 0xFCu, 256u) == 1u && jack_whole(n0));
    ow_prefs = (uint8_t)(ow_prefs & ~7u | 1u | 0x20u); song.g[G_CLOCK] = 0; run(60); if (!song_used(4)) song_save_as(4, "LINK"); n0 = smk_jack_n; song_load(4); run(60);
    ck("LINK: a song loaded is told, its number", jack_has(n0, 0xF3u, 4u) == 1u && jack_whole(n0));
    ow_prefs &= ~0x20u; run(60); n0 = smk_jack_n; song_load(4); run(60); ck(".. and not with LINK off", !jack_has(n0, 0xF3u, 256u));
    /* more than it can carry: whole messages, and every note that started ends */
    ow_prefs &= ~7u; run(40); run(200); n0 = smk_jack_n;
    { static uint8_t on[128]; uint32_t j; int hang = 0;
      for (j = 0; j < 200u; j++) { midi_out_event(0x09u | 0x90u << 8 | (j % 100u) << 16 | 90u << 24); midi_out_event(0x0Fu | 0xF8u << 8); if (j % 8u == 7u) for (i = j - 7u; i <= j; i++) midi_out_event(0x08u | 0x80u << 8 | (i % 100u) << 16); run(8); }
      run(400); ck("a flood of notes: whole messages only", jack_whole(n0) && smk_jack_n - n0 < 4096u);
      for (i = n0; i + 1u < smk_jack_n; i++) { uint8_t st = smk_jack[i & 4095u]; uint32_t q = i + 1u; if (st >= 0xF8u || !(st & 0x80u)) continue; while (smk_jack[q & 4095u] >= 0xF8u) q++; on[smk_jack[q & 4095u] & 127u] = st == 0x90u; }
      for (i = 0; i < 128u; i++) hang += on[i];
      ck(".. and none left on", !hang); }
    smk_jack_stuck = 1; n0 = smk_jack_n; for (i = 0; i < 400u; i++) midi_out_event(0x09u | 0x90u << 8 | 60u << 16 | 90u << 24); run(200); ok = smk_jack_n > n0; smk_jack_stuck = 0; run(400);
    key(17, 1); ok &= gates(0) == 1u; key(17, 0); ck("a jack that never answers holds nothing up", (int)ok && jack_whole(n0));
    ck("the flash: only this firmware's own places", !n_never && !n_driver);
    return bad != 0;
}

/* ------------------------------------------------------------------------------------------------------- the store --- */
static int fm6_bank(void)                              /* a whole bank of FM6 voices, as the editor page sends it */
{
    uint8_t pk[FM6_PACKED];
    uint32_t k, i, c = 0xFFFFFFFFu;
    if (fvb_begin()) return 1;
    for (k = 0; k < FM6_NBANK; k++) {
        for (i = 0; i < FM6_PACKED; i++) pk[i] = (uint8_t)((k * 13u + i * 5u) & 127u);
        c = st_crc32_add(c, pk, FM6_PACKED);
        if (fvb_write(k, pk)) return 2;
    }
    return (int)fvb_end((const uint8_t *)"TEST BANK ", ~c);
}
static int full(void)                                  /* every place there is, filled; twice, so both copies are used */
{
    uint32_t s, k, r, ok = 1, fm = 0;
    char b[13];
    boot(3000);
    ck("an empty keyboard: the store is ours at once, its name written", !own_away && !memcmp(nor + SM_OWNER, "SMK37DATA", 9));
    set_engine(ENGI_FM6); run(50);
    for (r = 0; r < 2u; r++) {
        for (s = 0; s < OWS_N; s++) { change(s + r); snprintf(b, sizeof b, "SONG %u", (unsigned)s); ok &= !song_save_as(s, b); }
        for (k = 0; k < UP_SLOTS; k++) { snprintf(b, sizeof b, "S %u", (unsigned)(k + r)); ok &= !up_store(k, b); fm1_ms++; }
        ok &= !fm6_bank();
        ui_prefs ^= 1u; settings_save(); run(2500);
        change(40 + r); run(75000);                  /* (it saves itself once a minute at most) */
    }
    ck("32 songs and 128 sounds with their FM patches, a bank of FM voices, the settings: all saved, twice", (int)ok);
    ck("the last session saved itself", as.writes >= 1u && !as.err);
    for (k = 0; k < 4; k++) fm += upf_cur[k] >= 0;
    ck("the FM patches are in all four places", fm == 4u);
    press(B_SAVE, 700); press(B_SAVE, 80); run(500);
    ck("SAVE by its button too", songs() == OWS_N);
    ck("nothing outside this firmware's places: not the app, the calibration, the maker's data or the chip's key", !n_never);
    ck("and nothing the flash driver would refuse", !n_driver);
    { uint32_t q, free_ok = !hit[0xB0]; for (q = 0xED; q < 0x100; q++) free_ok &= !hit[q]; ck("the places it leaves alone, it leaves alone (0xB0000, 0xED000 and up)", (int)free_ok); }
    ck("every other sector byte for byte as before", same(0, 0x9D000, start) && same(0xB0000, 0xB1000, start) && same(0xC0000, 0xC2000, start) && same(0xED000, 0x100000, start));
    { uint32_t q, u = 0; for (q = 0x9D; q < 0xBB; q++) u += hit[q]; for (q = 0xC2; q < 0xED; q++) u += hit[q]; printf("    (%u sectors used, %u erases, %u writes)\n", (unsigned)u, (unsigned)n_erase, (unsigned)n_prog); }
    { uint32_t q, rec = 0; for (q = SM_REC_LO; q < SM_REC_HI; q += 4096u) rec += nor[q + 0xF06u] == 'A' && nor[q + 0xF07u] == 'T'; ck("no sector looks like an update's record to the update loader", !rec); }
    return bad != 0;
}
static int next_day(void)
{
    char a[PROJ_NAME_LEN + 1], b[13];
    boot(3000);
    ck("off and on again: everything is there, nothing is asked", !own_away && !own_other() && songs() == OWS_N && sounds() == UP_SLOTS);
    ck("a song by its name, a sound by its name, the FM voices", song_name(7, a) && str_eq(a, "SONG 7") && (up_name(99, b), str_eq(b, "S 100")) && fvb_info() != 0);
    ck("the last session goes on", song.g[G_BPM] == 131);
    ck("starting up wrote nothing", !(n_erase + n_prog));
    return bad != 0;
}
static int record_rule(void)                           /* an object whose bytes would read as an update's record is not saved */
{
    uint8_t *r = st_buf + 0xE00u;
    uint32_t i, k, c = 0;
    memset(st_buf, 0x11, sizeof st_buf);
    r[6] = 'A'; r[7] = 'T';
    for (i = 2; i < 80u; i++) for (c ^= (uint32_t)r[i] << 8, k = 0; k < 8u; k++) c = (c & 0x8000u ? c << 1 ^ 0x1021u : c << 1) & 0xFFFFu;
    r[0] = (uint8_t)c; r[1] = (uint8_t)(c >> 8);
    ck("bytes that read as an update's record are known below 0xC0000, and only there",
       st_like_record(0xA3000, sizeof st_buf) && !st_like_record(0xC2000, sizeof st_buf) && !(r[0] ^= 1, st_like_record(0xA3000, sizeof st_buf)));
    return bad != 0;
}
static int guest(void)                                 /* another firmware's things there: nothing without a yes */
{
    uint8_t put[4] = {ED_BACKUP_PUT, 4, 40, 0};
    uint32_t k;
    boot(3000);
    ck("another firmware's store: known, and not read", own_away == 1u && own_other() && !songs() && !sounds());
    ck("the start wrote nothing", !(n_erase + n_prog));
    change(5); ui_prefs ^= 1u; settings_save(); run(25000);
    ck("a changed setting, twenty seconds of rest: nothing is written", !(n_erase + n_prog));
    ck("no song, no sound, no bank of voices goes in, whatever asks", song_save_as(0, "NO") && up_store(0, "NO") && fm6_bank());
    memcpy(sim_buf(), "\x7D\x46\x4C", 3); memcpy(sim_buf() + 3, put, 3); sim_send(6);
    press(B_SAVE, 700); press(B_SAVE, 80);
    ck("SAVE asks", sv.view && sv.ask == 1u);
    press(B_SAVE, 80);
    for (k = 0; k < 3u; k++) press(B_SAVE, 40);
    press(B_HOME, 80);
    ck("KEEP, and SAVE tapped again and again: still nothing", !(n_erase + n_prog) && same(0, 0x100000, start));
    ck("it plays all the same", (smk_key(12, 1, 1), run(30), voices() > 0u));
    smk_key(12, 0, 0); run(30);
    return bad != 0;
}
static int yes(void)
{
    boot(3000);
    press(B_SAVE, 700); press(B_SAVE, 80); turn(0, 1); run(100); press(B_SAVE, 80); run(400);
    ck("ERASE, then SAVE: the store is ours and the song is saved", !own_away && !own_other() && songs() == 1u);
    ck("its name last of all, the maker's mark released once and never written", !memcmp(nor + SM_OWNER, "SMK37DATA", 9) && n_mark == (start[SM_STOCK_MARK + 0xFFFu] != 0xFFu || !own_blank(SM_STOCK_MARK) ? 1u : n_mark) && n_mark < 2u);
    ck("the app, the calibration, the maker's data, the chip's key and 0xB0000 byte for byte as they were",
       same(0, 0x9D000, start) && same(0xB0000, 0xB1000, start) && same(0xBB000, 0xC2000, start) && same(0xEE000, 0x100000, start));
    ck("a sound is saved at once from now on", !up_store(3, "MINE") && sounds() == 1u);
    return bad != 0;
}
static int after_yes(void)
{
    boot(3000);
    ck("off and on: the song and the sound are there", !own_away && songs() == 1u && sounds() == 1u);
    return bad != 0;
}
static int maker_back(void)                            /* the maker's firmware has been on it since: its mark is there again */
{
    boot(3000);
    ck("the maker's firmware was here since: ours is read, not written, and SAVE asks", own_away == 2u && own_other() && songs() == 1u && song_save_as(1, "NO"));
    ck(".. and nothing was", !(n_erase + n_prog));
    ck("a yes keeps ours: only the maker's mark goes", !own_replace() && !own_away && songs() == 1u && sounds() == 1u && n_erase == 1u && !n_prog);
    return bad != 0;
}
static int yes_cut(void) { boot(1200); return own_replace() ? 3 : 0; }
static int cut_after(void)                             /* 0 asks again, everything it has not reached still there; 5 it is ours */
{
    boot(1200);
    if (n_erase + n_prog && own_away) return 4;        /* (a start wrote into a store that is not ours) */
    if (!own_away) return songs() || sounds() ? 6 : 5;
    return own_replace() || own_away || song_save_as(0, "AFTER") ? 7 : 0;   /* (and a yes then works) */
}
static void pattern(uint8_t *d)                        /* a keyboard with another firmware on it, every byte told apart */
{
    uint32_t i;
    for (i = 0; i < sizeof nor; i++) d[i] = (uint8_t)(i * 7u ^ i >> 8 ^ i >> 13);
    memset(d + SM_OWNER, 0xFF, 4096); memcpy(d + SM_OWNER, "SMK37DATAOTHER\0", 16);
    memset(d + SM_STOCK_MARK, 0xFF, 4096); memcpy(d + SM_STOCK_MARK + 0xFF8, "usrdata", 8);
}
static int step(const char *what, int r) { if (r) { printf("  %-100s FAIL (%d)\n", what, r); bad++; } return r; }

static void cuts(const uint8_t *from)                  /* the power lost inside each write of a yes, many at a time */
{
    enum { JOBS = 6 };
    uint32_t n, again = 0, ours = 0, wrong = 0, done = 0, j, last = 0;
    uint8_t *d = mmap(0, JOBS * sizeof nor, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
    uint32_t *res = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
    fflush(stdout);
    for (n = 1; !last; n += JOBS) {
        for (j = 0; j < JOBS; j++)
            if (!fork()) {
                int r;
                disk = d + j * sizeof nor;
                memcpy(disk, from, sizeof nor);
                cut_at = n + j; cut_to = disk;
                r = power_on(yes_cut);
                cut_at = 0;
                res[j] = r == 77 ? 100u + (uint32_t)power_on(cut_after) : (uint32_t)r;
                _exit(0);
            }
        while (wait(0) > 0) ;
        for (j = 0; j < JOBS; j++) {
            if (res[j] == 0u) { last = 1; continue; }  /* (past the last write: it was done) */
            done++;
            if (res[j] == 100u) again++; else if (res[j] == 105u) ours++; else { wrong++; printf("  cut at write %u: %u\n", (unsigned)(n + j), (unsigned)res[j]); }
        }
    }
    printf("    (%u writes; asked again after %u, already ours after %u)\n", (unsigned)done, (unsigned)again, (unsigned)ours);
    ck("the power lost at any write of a yes: it asks again, or is ours and empty; nothing else, nothing protected", !wrong && done > 60u && again && ours <= 1u);
}


/* ------------------------------------------------------------------------------------------------------ short presses --- */
/* A tap is a tap: from every page, and from every page a hold opens, each of the 18 buttons for 60, 300 and 450 ms (a hold
 * is 500). What the screen shows (smk_drawn: a frame was drawn of it) goes from the page before to the page after and is
 * nothing in between; no box; the pads never in PERFORM's colours unless PERFORM is open; the same end however long. */
static const char *const T_FROM[] = {"PATCH", "SEQ", "CHORD", "FX", "PARA", "REPEAT", "ARP", "GLOBE", "PERFORM", "FX SETUP", "SAVE", "REC'S PAGE", "SONG"};
static void t_go(uint32_t from)
{
    static const uint8_t B[] = {B_HOME, B_SEQ, B_ENV, B_FX, B_EDIT, B_LFO, B_ARP, B_GLO, B_HOME, B_FX, B_SAVE, B_REC, B_SEQ};
    calm();
    if (from == 10u) press(B_HOME, 40);
    press(B[from], from < 8u ? 40 : 620);
    ui.msg_t = 0; run(60);
}
static int t_run(uint32_t part)                        /* part: tracks (0 a synth, 1 drums) * 2 + half of the pages */
{
    static const uint16_t MS[3] = {60, 300, 450};
    uint32_t f, b, j, k, n, x, y, end[3], dr = 0, wrong = 0;
    memset(nor, 0xFF, sizeof nor);
    boot(3000);
    for (k = 0; k < NTRK; k++) if (drum_track(&trk[k])) dr = k;
    song.sel = part & 2u ? (uint8_t)dr : 0; run(60);
    for (f = part & 1u; f < sizeof T_FROM / sizeof *T_FROM; f += 2u) for (b = 0; b < FM1_NBTN; b++) {
        for (j = 0; j < 3u; j++) {
            uint32_t was, seen = 0, odd = 0, late = 0;
            t_go(f);
            was = x = smk_drawn;
            smk_button(b, 1);
            for (n = 0; n < MS[j] + 200u; n += 3u) {
                if (n >= MS[j] && ((fm1_in.buttons >> b) & 1u)) smk_button(b, 0);
                run(2);
                y = smk_drawn;
                seen += y != x; x = y;
                odd |= smk_pp.shown == SMK_P_TOOLS || smk_pp.shown == SMK_P_KNOBS || ui.ml.on;
                late = !smk_wait && (smk_seen == SMK_PERF || smk_seen == SMK_PERF2) && !ow_mute_on() ? late + 1u : 0u;
                odd |= late > HALF_FRAMES * 1000u / FS / 2u + 1u;   /* (the lights follow the page one piece of sound later: 6 or 12 ms) */
                odd |= n < MS[j] && (y & 7u) && y != was;    /* (a page a hold opens, while the button is down) */
            }
            smk_button(b, 0); run(30);
            end[j] = smk_drawn;
            if (seen > 1u || odd) { if (!wrong++) printf("    %s, button %u for %u ms: %u pages, %s\n", T_FROM[f], (unsigned)b, (unsigned)MS[j], (unsigned)seen, odd ? "a hold's" : ""); }
        }
        if (end[0] != end[1] || end[1] != end[2]) { if (!wrong++) printf("    %s, button %u: %x %x %x\n", T_FROM[f], (unsigned)b, (unsigned)end[0], (unsigned)end[1], (unsigned)end[2]); }
    }
    return wrong > 98u ? 98 : (int)wrong;
}
static int t0_(void) { return t_run(0); }
static int t1_(void) { return t_run(1); }
static int t2_(void) { return t_run(2); }
static int t3_(void) { return t_run(3); }
static int t_holds(void)                               /* a hold is still a hold; a pad with a button just pressed works at once */
{
    uint32_t k, ok;
    memset(nor, 0xFF, sizeof nor);
    boot(3000);
    for (k = 0; k < NTRK; k++) track_defaults_steps(&trk[k]);
    song.sel = 0; run(60);
#define T_HOLD(b, what, name) t_go(0); smk_button(panel.btn[b], 1); run(430); ok = !(what); run(150); ok &= !!(what); smk_button(panel.btn[b], 0); run(100); ck(name, (int)ok)
    T_HOLD(B_HOME, ow_mute_on() && smk_drawn == smk_view() && smk_seen == SMK_PERF, "PATCH held half a second: PERFORM, its lights");
    T_HOLD(B_FX, ow_fx_on() && smk_drawn == smk_view(), "FX: the effects' setup");
    T_HOLD(B_SEQ, ow.seq_view && smk_drawn == smk_view(), "SEQ: the song view");
    T_HOLD(B_SAVE, ow_save_on() && smk_drawn == smk_view(), "BT: the SAVE menu");
    T_HOLD(B_REC, ow_rec_on() && smk_drawn == smk_view(), "REC: its page");
    calm(); press(B_GLO, 700); ck("GLOBE: MIDI LEARN", ui.ml.on != 0);
    t_go(1); if (!ow.wr) press(B_SCL, 60);
    tap(2); key(17, 1); key(17, 0); smk_button(panel.btn[B_SCL], 1); run(430); ok = !smk_pp.shown; run(150); ok &= smk_pp.shown == SMK_P_TOOLS; smk_button(panel.btn[B_SCL], 0); run(100); ok &= !smk_pp.shown && ow.wr;
    ck("SCALE on SEQ: its box, and no WRITE / PLAY after it", (int)ok);
    smk_button(panel.btn[B_SCL], 1); run(20); tap(6); ok = smk_pp.shown == SMK_P_TOOLS && ow.sel >= 0 && (TSEL->step[ow.sel].flags & SF_SLIDE); smk_button(panel.btn[B_SCL], 0); run(100);
    ck(".. a pad at once with it: it does its job, and the box is there", (int)ok && ow.wr && !smk_pp.shown);
    t_go(6); smk_button(panel.btn[B_HOME], 1); run(20); ok = smk_seen != SMK_PERF; tap(9); ok &= ow.mute == 2u && smk_seen == SMK_PERF; tap(9); ok &= !ow.mute; smk_button(panel.btn[B_HOME], 0); run(100);
    ck("PATCH and a pad at once: a track off, on; let go: still ARP", (int)ok && op.pg == OP_ARP);
    t_go(8); press(B_HOME, 100); ck("PERFORM, PATCH: PATCH", !ow_mute_on() && op.pg == OP_HOME);
    settings_hold = 3; t_go(0); smk_button(panel.btn[B_HOME], 1); run(530); ok = !ow_mute_on(); run(120); ok &= ow_mute_on(); smk_button(panel.btn[B_HOME], 0); run(60); settings_hold = HOLD_DEF;
    ck("LONG PRESS at 0.6 s: later", (int)ok);
    /* quick play over the buttons, one before the other is let go, none for longer than 0.4 s: no hold's page, ever */
    {
        uint32_t t, rnd = 1u, up[FM1_NBTN] = {0}, open = 0;
        calm();
        for (t = 0; t < 40000u; t += 20u) {
            rnd = rnd * 1664525u + 1013904223u;
            if ((rnd >> 28) < 4u) { k = (rnd >> 8) % FM1_NBTN; if (!up[k] && k != panel.btn[B_PLAY] && k != panel.btn[B_REC]) { smk_button(k, 1); up[k] = t + 60u + (rnd >> 16) % 340u; } }
            for (k = 0; k < FM1_NBTN; k++) if (up[k] && t >= up[k]) { smk_button(k, 0); up[k] = 0; }
            run(18);
            open += ow_mute_on() || ow_fx_on() || (ow_seq_on() && ow.seq_view) || ow_rec_on() || ui.ml.on || (smk_drawn & 7u) == 1u || smk_pp.shown == SMK_P_TOOLS || smk_pp.shown == SMK_P_KNOBS;
        }
        for (k = 0; k < FM1_NBTN; k++) smk_button(k, 0);
        ck("40 s of quick presses, over each other: no page a hold opens", !open);
    }
    return bad;
}
static int test_taps(void)                             /* five processes at once */
{
    static int (*const W[5])(void) = {t0_, t1_, t2_, t3_, t_holds};
    static const char *const N[5] = {"every tap, a synth, pages 1", "every tap, a synth, pages 2", "every tap, drums, pages 1", "every tap, drums, pages 2", "holds"};
    pid_t p[5];
    int i, st;
    fflush(stdout);
    for (i = 0; i < 5; i++) if (!(p[i] = fork())) { int r; bad = 0; r = W[i](); fflush(stdout); _exit(r); }
    for (i = 0; i < 5; i++) { waitpid(p[i], &st, 0); ck(N[i], WIFEXITED(st) && !WEXITSTATUS(st)); }
    return bad;
}

/* following another device (LINK, CLOCK IN USB here): switched off and on in between it is still the same song, not one with
 * changes: the next song told loads */
static int link_day1(void)
{
    memset(nor, 0xFF, sizeof nor);
    boot(3000);
    song_save_as(0, "ONE"); song.g[G_BPM] = 90; song_save_as(3, "TWO"); song_load(0); run(60);
    ow_prefs |= 0x20u; settings_save(); song.g[G_CLOCK] = 1; run(60);
    song.g[G_BPM] = 133; song.sel = 2;
    ck("CLOCK IN and the tempo followed are no change to the song", !proj_changed());
    run(75000);                                          /* (kept by itself, as after a minute at rest) */
    return bad != 0;
}
static int link_day2(void)
{
    boot(3000);
    ck("off and on: the same song, LINK and CLOCK IN as they were, nothing to save", proj_cur_slot() == 0u && !proj_changed() && song.g[G_CLOCK] == 1 && (ow_prefs & 0x20u));
    usb.config = 1; lk_slot = 4; run(400);
    ck(".. and the next song told loads", proj_cur_slot() == 3u && !lk_bad && song.g[G_CLOCK] == 1);
    return bad != 0;
}
int main(int argc, char **argv)
{
    const char *what = argc > 1 ? argv[1] : "";
    disk = mmap(0, sizeof nor, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
    printf("%s on the SMK-37, %s:\n", STYLE_NAME, what);
    if (!strcmp(what, "panel")) { bad = power_on(test_panel); }
    else if (!strcmp(what, "hands")) { bad = power_on(test_hands); }
    else if (!strcmp(what, "jacks")) { bad = power_on(test_jacks); bad |= power_on(test_pedal2); bad |= power_on(link_day1); bad |= power_on(link_day2); }
    else if (!strcmp(what, "taps")) { bad = test_taps(); }
    else if (!strcmp(what, "store")) {
        uint32_t i;
        pattern(disk);                                 /* (an empty store, everything around it full) */
        memset(disk + 0x9D000, 0xFF, 0xB0000 - 0x9D000); memset(disk + 0xB0000, 0xFF, 0xC0000 - 0xB0000); memset(disk + 0xC2000, 0xFF, 0xF4000 - 0xC2000);
        step("a full store", power_on(full)); step("the next day", power_on(next_day)); step("an update's record", power_on(record_rule));
        pattern(disk);
        step("another's store", power_on(guest)); step("a yes", power_on(yes)); step("after it", power_on(after_yes));
        memcpy(disk + SM_STOCK_MARK + 0xFF8, "usrdata", 8);
        step("the maker's firmware since", power_on(maker_back));
        (void)i;
    } else if (!strcmp(what, "cuts")) { static uint8_t p[sizeof nor]; pattern(p); cuts(p); }
    else if (!strcmp(what, "memory") && argc > 2) {
        FILE *f = fopen(argv[2], "rb");
        if (!f || fread(disk, 1, sizeof nor, f) != sizeof nor) { printf("no memory reading %s\n", argv[2]); return 2; }
        fclose(f);
        step("as it is", power_on(guest)); step("a yes", power_on(yes)); step("after it", power_on(after_yes));
    } else return 2;
    return bad != 0;
}
