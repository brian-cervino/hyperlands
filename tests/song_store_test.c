/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): songs in flash (ow_song.c, FM1SK_SONG): saved and back after a power-on, every bar; Felucca's
 * projects found at power-on become songs; a power cut while saving keeps the song before; the autosave keeps every
 * bar. The flash side as tests/persistence_test.c (its set-up below is copied from it). */
#define FM1SK_SONG 1
#define OWS_ALLOW_PROJECTS 1                        /* (a Felucca project saved the old way: for the move test) */
#define main hostsim_main
#include "hostsim.c"
#undef main

static int32_t fm1_enc_take(uint32_t e) { (void)e; return 0; }
static uint32_t irq_start_race, irq_races;
static void fm1_irq_off(void)
{
    if (irq_start_race) {                         /* audio serviced PLAY immediately before main masks it */
        irq_start_race = 0;
        events_block(CTL);
        irq_races++;
    }
}
static void fm1_irq_on(void) {}
static void lcd_sync(void) {}
static void lcd_power(uint32_t s) { (void)s; }   /* (MENU > SCREEN OFF: lcd.c) */
static void lcd_wake_now(void) {}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p)
{ (void)x; (void)y; (void)w; (void)h; (void)p; }
#define FELUCCA_FLASH 1
#include "../firmware/src/gfx.c"
#include "../firmware/src/panel.c"
#include "../firmware/src/ui.c"
#include "../firmware/src/menu_items.c"
static void panel_setup(void) {}

static uint8_t nor[0x100000], flash_ok = 1;
static int erase_error, fail_after = -1;
static uint32_t erases, as_erases;               /* (as_erases: the autosave's two sectors, 0xE5000 / 0xE6000) */
static int st_read(uint32_t off, void *dst, uint32_t n) { memcpy(dst, nor + off, n); return 0; }
static int st_erase(uint32_t off)
{
    erases++;
    as_erases += off >= 0xE5000u && off < 0xE7000u;
    if (erase_error) return -8;
    memset(nor + off, 0xFF, 4096);
    return 0;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)
{
    const uint8_t *s = src;
    uint32_t i;
    if (fail_after == 0) return -9;
    if (fail_after > 0) fail_after--;
    for (i = 0; i < n; i++) nor[off + i] &= s[i];
    return 0;
}
static uint32_t irq_save(void) { return 0; }
static void irq_restore(uint32_t f) { (void)f; }
static uint32_t fl_jedec_ram(void) { return 0; }
static void fl_plain_window_init(void) {}
#define FL_FAR(fn) (fn)
#include "../firmware/src/storage.c"
#include "../firmware/src/upreset.c"
#include "../firmware/src/project.c"

enum { ED_UI_STATE = 34, ED_UI_SET, ED_UI_PALETTES, ED_FAV_GET, ED_FAV_SET };
static uint8_t ed_rep[64];                        /* the reply's bytes (MENU_SET) */
static uint32_t ed_repn;
static void ed_b(uint32_t n) { if (ed_repn < sizeof ed_rep) ed_rep[ed_repn++] = (uint8_t)(n & 127u); }
static void ed_v(int32_t n) { ed_b((uint32_t)(n + 8192)); ed_b((uint32_t)(n + 8192) >> 7); }
static int32_t ed_rv(const uint8_t *a) { return (int32_t)(a[0] | (uint32_t)a[1] << 7) - 8192; }
static void ed_str(const char *s, uint32_t n) { (void)s; (void)n; }
#include "../firmware/src/editor_preferences.c"
#include "../firmware/src/editor_menu.c"

static int check(const char *what, int ok)
{
    printf("songs: %-68s %s\n", what, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}

static void reset(void)
{
    memset(nor, 0xFF, sizeof nor);
    memset(&song, 0, sizeof song);
    memset(trk, 0, sizeof trk);
    memset(&chain, 0, sizeof chain);
    chain_defaults(&chain_config);
    memset(proj_slot, 0, sizeof proj_slot);
    memset(up_bank, 0, sizeof up_bank);
    memset(&persist_saved, 0, sizeof persist_saved);
    memset(&settings, 0, sizeof settings);
    memset(&ui, 0, sizeof ui);
    memset(&favorites, 0, sizeof favorites);
    panel = PANEL_DEFAULT;
    host_tracks_init();
    fm1_ms = 0;
    transport_req = 0;
    persist_pending = 0;
    persist_retry_ms = 0;
    flash_ok = 1;
    erase_error = 0;
    fail_after = -1;
    up_gen = erases = 0;
    irq_start_race = irq_races = 0;
}


/* a song of `bars` bars on every track: a note every 7th step (each track its own), hits every 4th on track 4 */
static void fill(uint32_t bars, uint32_t seed)
{
    uint32_t k, i;
    for (k = 0; k < NTRK; k++) {
        trk[k].p[P_SLEN] = (int16_t)(bars * 16u);
        for (i = 0; i < TSTEP; i++) {
            step_clear(&trk[k].step[i]);
            memset(trk[k].step[i].note, 0, 4);          /* (what a loaded song holds: ows_canon) */
            if (i >= bars * 16u)
                continue;
            if ((i + seed) % 7u == k) {
                trk[k].step[i].note[0] = (uint8_t)(36u + (i + seed) % 60u);
                trk[k].step[i].n = 1;
                trk[k].step[i].vel = (uint8_t)(50u + i % 70u);
            }
            if (k == 3u && i % 4u == 0u)
                trk[k].step[i].hit = (uint8_t)(1u << ((i + seed) % 8u));
        }
    }
}
static step_t want[NTRK][TSTEP];
static void keep(void) { for (uint32_t k = 0; k < NTRK; k++) memcpy(want[k], trk[k].step, sizeof want[k]); }
static int same(uint32_t bars)
{
    int ok = 1;
    for (uint32_t k = 0; k < NTRK; k++)
        ok &= trk[k].p[P_SLEN] == (int16_t)(bars * 16u) && !memcmp(want[k], trk[k].step, bars * 16u * sizeof(step_t));
    return ok;
}
static void wipe(void) { for (uint32_t k = 0; k < NTRK; k++) memset(trk[k].step, 0, sizeof trk[k].step); trk[0].p[P_SLEN] = 16; }
static void power_on(void) { memset(proj_slot, 0, sizeof proj_slot); memset(&ows2, 0, sizeof ows2); for (uint32_t i = 0; i < 4u; i++) ows_boot_pack(i); }   /* (persist_boot's part for songs: RAM lost) */
/* dense: notes (1..4 at once, their own velocities) on every other step of the three synth tracks (a busy song: a
 * 32-bar one ~6.5 KB) */
static void fill_dense(uint32_t bars, uint32_t seed)
{
    uint32_t k, i, j;
    fill(bars, seed);
    for (k = 0; k < 3u; k++)
        for (i = (k + seed) % 2u; i < bars * 16u; i += 2u) {
            trk[k].step[i].n = (uint8_t)(1u + (i + seed) % 4u);
            for (j = 0; j < trk[k].step[i].n; j++)
                trk[k].step[i].note[j] = (uint8_t)(30u + (i * 7u + j * 5u + k + seed) % 90u);
            trk[k].step[i].vel = (uint8_t)(1u + (i + seed) % 126u);
        }
}
static int ours(void) { uint32_t q, n = 0, m; for (q = 0; q < OWS2_NSEC; q++) { memcpy(&m, nor + OWS2_BASE_NEW + q * OWS2_SEC, 4); n += m == OWS2_MAGIC; } return (int)n; }
/* the old packs (OWSP), as the firmware before Dec 9 kept them: slot s's song (bars, seed) into pack k */
static void old_pack(uint32_t k, const uint32_t *slots, const uint32_t *bars, uint32_t n)
{
    static uint8_t pk[PROJ_STORE_SIZE];
    uint32_t o = OWS_PACK_HDR, i, len;
    memset(pk, 0, sizeof pk);
    for (i = 0; i < n; i++) {
        fill(bars[i], slots[i]);
        len = ows_capture(pk + o + OWS_REC_HDR, PROJ_STORE_SIZE - o - OWS_REC_HDR);
        pk[o] = (uint8_t)slots[i];
        ows_wr16(pk + o + 1u, 1);
        ows_wr16(pk + o + 3u, len);
        o += OWS_REC_HDR + len;
    }
    memcpy(pk, &(uint32_t){OWS_PACK}, 4);
    pk[4] = (uint8_t)n;
    (void)st_save(OBJ_PROJECT0 + k, pk, o);
}

int main(void)
{
    int bad = 0, ok;
    uint32_t i;
    char b[24];
    reset();
    settings_init();
    power_on();

    fill(32, 0);
    keep();
    ok = !song_save_as(4u, "LONG");
    printf("songs: (a 32-bar song here: %u bytes; ", ows2.s[4].len[0] + ows2.s[4].len[1]);
    fill_dense(32, 1);
    printf("a dense 32-bar: %u)\n", ows_capture(ows2_buf(), OWS_MAX));
    fill(32, 0);
    power_on();
    wipe();
    song_load(4u);
    ok &= song_used(4u) && song_name(4u, b) && str_eq(b, "LONG") && same(32) && proj_cur_slot() == 4u && ours() > 0;
    bad += check("a 32-bar song saved, the power off and on: loaded with every step", ok);

    fill_dense(32, 1);                                  /* (bigger than a sector: in two chunks) */
    keep();
    ok = !song_save_as(5u, "DENSE") && ows2.s[5].n >= 2u;
    power_on();
    wipe();
    song_load(5u);
    ok &= same(32) && song_name(5u, b) && str_eq(b, "DENSE");
    bad += check("a dense 32-bar song (6 KB, two chunks) saved and back after a power-on", ok);

    for (i = 0; i < 16u; i++) {                         /* every other slot a 4-bar song */
        fill(4, i);
        if (i != 4u && i != 5u && song_save_as(i, "S"))
            break;
    }
    ok = i == 16u;
    if (!ok) printf("songs: (stopped at slot %u: %s)\n", i, ui.msg);
    power_on();
    for (i = 0; i < 16u; i++)
        ok &= song_used(i);
    fill(4, 9);
    keep();
    wipe();
    song_load(9u);
    ok &= same(4);
    fill_dense(32, 1);
    keep();
    wipe();
    song_load(5u);
    ok &= same(32);
    bad += check("16 songs (14 of 4 bars, a 32 and a dense 32) fit and all come back after a power-on", ok);

    {   /* saved again and again: the dead copies' room comes back (sectors collected), the others kept */
        uint32_t e0 = erases;
        ok = 1;
        for (i = 0; i < 120u && ok; i++) {             /* (Dec 16: the store 160 KB, 28 before: more saves to fill it) */
            int rc;
            fill(i % 2u ? 32u : 16u, i);
            rc = song_save_as(9u, "AGAIN");
            if (rc) {
                uint32_t q, live = 0;
                for (q = 0; q < OWS2_NSEC; q++) { printf("  sec %u seq %u used %u live %u\n", q, ows2.seq[q], ows2.used[q], ows2_live(q)); live += ows2_live(q); }
                printf("  rc %d msg %s live %u\n", rc, ui.msg, live);
            }
            ok &= !rc;
        }
        fill(i % 2u ? 16u : 32u, i - 1u);
        keep();
        power_on();
        wipe();
        song_load(9u);
        ok &= same(i % 2u ? 16u : 32u) && erases > e0;
        fill_dense(32, 1);
        keep();
        wipe();
        song_load(5u);
        ok &= same(32);
        if (!ok) printf("songs: (again: %s at %u)\n", ui.msg, i);
        bad += check("one song saved 120 times: room collected, it and the others back after a power-on", ok);
    }

    {   /* a power cut at each write of a save: the song before (or the new one) loads, never a mix; others kept */
        uint32_t cut;
        ok = 1;
        for (cut = 0; cut < 12u; cut++) {
            fill(4, 3);
            (void)song_save_as(10u, "BEFORE");
            fill(16, 7 + cut);
            fail_after = (int)cut;
            (void)song_save_as(10u, "AFTER");
            fail_after = -1;
            power_on();
            wipe();
            song_load(10u);
            (void)song_name(10u, b);
            if (str_eq(b, "AFTER")) { fill(16, 7 + cut); keep(); ok &= same(16); }
            else { fill(4, 3); keep(); ok &= str_eq(b, "BEFORE") && same(4); }
            fill_dense(32, 1);
            keep();
            wipe();
            song_load(5u);
            ok &= same(32);
            if (!ok) { printf("songs: (cut %u: %s)\n", cut, b); break; }
        }
        bad += check("a power cut at any write while saving: the song before or the new one, others kept", ok);
    }

    {   /* a power cut while a sector is collected (its songs copied): all songs back */
        uint32_t cut, k;
        ok = 1;
        for (cut = 0; cut < 10u && ok; cut++) {
            for (k = 0; k < 30u; k++) {                /* (near full, so the next save collects) */
                fill(k % 2u ? 16u : 8u, k);
                if (song_save_as(12u, "FILL"))
                    break;
            }
            fill(16, 40 + cut);
            fail_after = (int)cut;
            (void)song_save_as(13u, "GC");
            fail_after = -1;
            power_on();
            fill_dense(32, 1);
            keep();
            wipe();
            song_load(5u);
            ok &= same(32);
            fill(4, 9);
            fill(4, 0);
            ok &= song_used(4u) && song_used(12u);
        }
        bad += check("a power cut while room is collected: every song still there", ok);
    }

    {   /* full: SONGS FULL, nothing lost (from an empty store) */
        uint32_t n = 0, k;
        memset(nor + OWS2_BASE_NEW, 0xFF, OWS2_NSEC * OWS2_SEC);
        power_on();
        for (k = 0; k < OWS_N; k++) {                  /* (Dec 16: 64-bar dense songs into the 160 KB store) */
            fill_dense(64, k);
            if (song_save_as(k, "BIG"))
                break;
            n++;
        }
        ok = str_eq(ui.msg, "SONGS FULL") && n >= 6u;
        power_on();
        for (k = 0; k < n; k++) {
            fill_dense(64, k);
            keep();
            wipe();
            song_load(k);
            ok &= same(64);
        }
        printf("songs: (%u dense 64-bar songs fit)\n", n);
        bad += check("filled up: SONGS FULL, every song saved before still there", ok);
    }

    {   /* the store before (packs) and a Felucca project: moved over at the first power-on */
        static const uint32_t s0[2] = {1, 7}, b0[2] = {4, 8}, s1[1] = {3}, b1[1] = {16};
        reset();
        settings_init();
        old_pack(0, s0, b0, 2);
        old_pack(1, s1, b1, 1);
        fill(2, 5);
        ok = !project_save_as(2u, "OLD");               /* (Felucca's format, pack 2's place) */
        ok &= ours() == 0;
        power_on();
        ok &= ours() > 0 && song_used(1u) && song_used(7u) && song_used(3u) && song_used(2u);
        fill(8, 7);
        keep();
        wipe();
        song_load(7u);
        ok &= same(8);
        fill(16, 3);
        keep();
        wipe();
        song_load(3u);
        ok &= same(16);
        fill(2, 5);
        keep();
        wipe();
        song_load(2u);
        ok &= same(2) && song_name(2u, b) && str_eq(b, "OLD") && !song_used(0u);
        power_on();                                     /* (moved once: the next power-on reads the store) */
        ok &= song_used(1u) && song_used(2u);
        bad += check("the old packs and a Felucca project: moved into the store at the first power-on", ok);
    }
    {   /* the autosave: every bar back at power-on */
        uint32_t n;
        fill(32, 1);
        keep();
        n = ows_capture(proj_wire_u.raw, PROJ_STORE_SIZE);
        ok = n && !st_save(OBJ_AUTOSAVE, proj_wire_u.raw, n);
        wipe();
        ok &= autosave_boot(1) == 1 && same(32);
        bad += check("the autosave (an OWS1 record): a 32-bar song back at power-on", ok);
    }
    {   /* bigger than a song may be: refused, nothing lost */
        uint32_t k, j;
        power_on();
        fill(32, 2);
        for (k = 0; k < NTRK; k++)
            for (i = 0; i < TSTEP; i++) {
                trk[k].step[i].n = 4;
                for (j = 0; j < 4u; j++) trk[k].step[i].note[j] = (uint8_t)(30u + (i * 7u + j * 5u + k) % 90u);
                trk[k].step[i].vel = (uint8_t)(1u + i % 126u);
                trk[k].step[i].probability = (uint8_t)(1u + i % 99u);
                trk[k].step[i].hit = (uint8_t)(i * 37u);
            }
        k = ows_capture(ows2_buf(), OWS_MAX);
        ok = (k == 0u) == (song_save_as(11u, "HUGE") != 0) && song_used(2u);
        printf("songs: (the biggest possible: %s)\n", k ? "fits" : "SONG TOO BIG");
        bad += check("the biggest song: saved if it fits 11 KB, else SONG TOO BIG; the others kept", ok);
    }
    printf(bad ? "SONG STORE TEST FAILED\n" : "SONG STORE TEST PASSED\n");
    return bad != 0;
}
