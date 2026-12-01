/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): songs in flash (ow_song.c, FM1SK_SONG): saved and back after a power-on, every bar; Felucca's
 * projects found at power-on become songs; a power cut while saving keeps the song before; the autosave keeps every
 * bar. The flash side as tests/persistence_test.c (its set-up below is copied from it). */
#define FM1SK_SONG 1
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
static void power_on(void) { memset(proj_slot, 0, sizeof proj_slot); for (uint32_t i = 0; i < 4u; i++) ows_boot_pack(i); }   /* (persist_boot's part for songs) */

int main(void)
{
    int bad = 0, ok;
    uint32_t i;
    char b[24];
    reset();
    settings_init();
    fill(32, 0);
    keep();
    ok = !song_save_as(4u, "LONG");
    {
        uint32_t pk, off;
        (void)ows_find(4u, &pk, &off);
        printf("songs: (a 32-bar song here: %u bytes;", ows_rd16(ows_pack(pk) + off + 3u));
        fill(4, 0);
        printf(" a 4-bar one: %u)\n", ows_capture(proj_wire_u.raw, PROJ_STORE_SIZE));
        fill(32, 0);
    }
    power_on();
    wipe();
    song_load(4u);
    ok &= song_used(4u) && song_name(4u, b) && str_eq(b, "LONG") && same(32) && proj_cur_slot() == 4u;
    bad += check("a 32-bar song saved, the power off and on: loaded with every step", ok);

    for (i = 0; i < 16u; i++) {                         /* every slot a 4-bar song (~16 x 0.7 KB: they fit) */
        fill(4, i);
        if (i != 4u && song_save_as(i, "S"))
            break;
    }
    ok = i == 16u;
    if (!ok) printf("songs: (stopped at slot %u: %s; packs used %u %u %u %u)\n", i, ui.msg, ows_pack_end(ows_pack(0)), ows_pack_end(ows_pack(1)), ows_pack_end(ows_pack(2)), ows_pack_end(ows_pack(3)));
    power_on();
    for (i = 0; i < 16u; i++)
        ok &= song_used(i);
    fill(4, 9);
    keep();
    wipe();
    song_load(9u);
    ok &= same(4);
    wipe();
    song_load(4u);
    fill(32, 0);                                        /* (LONG still LONG: its steps as saved) */
    keep();
    wipe();
    song_load(4u);
    ok &= same(32);
    bad += check("16 songs (15 of 4 bars and one of 32) fit and all come back after a power-on", ok);

    fill(4, 3);
    keep();
    fail_after = 2;                                     /* a power cut while U10 is saved: its pack as it was */
    (void)song_save_as(9u, "CUT");
    fail_after = -1;
    power_on();
    fill(4, 9);
    keep();
    wipe();
    song_load(9u);
    ok = same(4) && song_name(9u, b) && str_eq(b, "S");
    bad += check("a power cut while saving: the song before is there", ok);

    {   /* a Felucca project in a pack's place (a project saved by a firmware before): song U0(n+1) at power-on */
        reset();
        settings_init();
        fill(2, 5);
        keep();
        ok = !project_save_as(2u, "OLD");               /* (Felucca's format, its first 4 bars) */
        power_on();
        wipe();
        ok &= song_used(2u) && song_name(2u, b) && str_eq(b, "OLD");
        song_load(2u);
        ok &= same(2) && !song_used(0u);
        bad += check("a Felucca project found at power-on becomes a song, its steps as they were", ok);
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
    {   /* too big for one pack: refused, nothing lost */
        uint32_t k;
        fill(32, 2);
        for (k = 0; k < NTRK; k++)
            for (i = 0; i < TSTEP; i++) {
                trk[k].step[i].n = 4;
                for (uint32_t j = 0; j < 4u; j++) trk[k].step[i].note[j] = (uint8_t)(30u + (i * 7u + j * 5u + k) % 90u);
                trk[k].step[i].vel = (uint8_t)(1u + i % 126u);
                trk[k].step[i].probability = (uint8_t)(1u + i % 99u);
            }
        ok = song_save_as(11u, "HUGE") != 0 && str_eq(ui.msg, "SONG TOO BIG") && song_used(2u);
        bad += check("a song too big for a pack: SONG TOO BIG, the others kept", ok);
    }
    printf(bad ? "SONG STORE TEST FAILED\n" : "SONG STORE TEST PASSED\n");
    return bad != 0;
}
