/* SPDX-License-Identifier: GPL-3.0-only */
/* two firmwares taking turns on one FM-1 (owner.c): each is this program built with its own mark, started
 * on the flash the other left (a file). The firmware's own code throughout: its start-up, its pages by their buttons,
 * its link to a computer (web/editor/sim.c). tests/own_test.sh runs the steps in order.
 *   own_test STEP FLASH [WAS]    FLASH: read, then written back; WAS: the flash before the other firmware came */
#include <stdio.h>
#include "../web/editor/sim.c"

static int bad;
static uint8_t was[sizeof nor], start[sizeof nor];
static void ck(const char *what, int ok) { printf("  %-92s %s\n", what, ok ? "ok" : "FAIL"); bad += !ok; }
static int rd(const char *f, uint8_t *to) { FILE *i = fopen(f, "rb"); int ok = i && fread(to, 1, sizeof nor, i) == sizeof nor; if (i) fclose(i); return ok; }
static void run(uint32_t ms) { for (ms = ms * 441u / 1280u + 1u; ms; ms--) web_render(128); }
static void press(uint32_t b, uint32_t ms) { web_buttons(1u << b); run(ms); web_buttons(0); run(150); }
static int same(uint32_t lo, uint32_t hi, const uint8_t *a) { return !memcmp(nor + lo, a + lo, hi - lo); }
/* everything another firmware could own: the old songs, the songs, sounds and patches (all but free places), its session */
static int kept(const uint8_t *a) { return same(0x97000, 0xDA000, a) && same(0xDC000, 0xE0000, a) && same(0xE5000, 0xE7000, a) && same(0xFE000, 0xFF000, a); }
static uint32_t songs(void) { uint32_t s, n = 0; for (s = 0; s < OWS_N; s++) n += (uint32_t)song_used(s); return n; }
static uint32_t sounds(void) { uint32_t s, n = 0; for (s = 0; s < UP_SLOTS; s++) n += (uint32_t)up_used(s); return n; }
static int named(uint32_t s, const char *nm) { char b[PROJ_NAME_LEN + 1]; return song_name(s, b) && str_eq(b, nm); }
static uint32_t tell(const uint8_t *m, uint32_t n)      /* one message from a computer; its answer is in sim_out */
{
    static const uint8_t H[3] = {0x7D, 0x46, 0x4C};
    sim_clear();
    memcpy(sim_buf(), H, 3);
    memcpy(sim_buf() + 3, m, n);
    return sim_send(n + 3u);
}
static void shot(const char *f)
{
    const char *d = getenv("OWN_SHOTS");
    char p[512];
    FILE *o;
    uint32_t i;
    if (!d) return;
    snprintf(p, sizeof p, "%s/%s.ppm", d, f);
    if (!(o = fopen(p, "wb"))) return;
    fprintf(o, "P6\n240 240\n255\n");
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t c = (uint16_t)(web_fb[i] << 8 | web_fb[i] >> 8);
        fputc((c >> 11) * 255 / 31, o); fputc(((c >> 5) & 63) * 255 / 63, o); fputc((c & 31) * 255 / 31, o);
    }
    fclose(o);
}
static void change(uint32_t v) { song.g[G_BPM] = (int16_t)(90u + v); song.sel = 0; ui.force = 1; }

/* a musician's FM-1: three songs, sounds with and without an FM6 patch, a last session, old songs from before Dec 16 */
static void fill(void)
{
    uint32_t q;
    int k, fm = 0;
    change(1); ck("song 1 saved", !song_save_as(0, "FIRST"));
    change(2); ck("song 3 saved", !song_save_as(2, "THIRD"));
    change(3); ck("song 32 saved", !song_save_as(31, "LAST"));
    ck("sound 1 saved", !up_store(0, "MY BASS"));
    set_engine(ENGI_FM6); run(50);
    ck("sound 40 saved, an FM6 sound", !up_store(39, "MY BELL"));
    ck("sound 128 saved", !up_store(127, "MY LAST"));
    for (k = 0; k < 4; k++) fm += upf_cur[k] >= 0;
    ck("their FM6 patches with them", fm == 2);
    change(44); run(14000);                             /* (the autosave: after 10 s of quiet) */
    ck("the last session kept by itself", as.writes > 0);
    for (q = 0; q < 8u; q++)
        memcpy(nor + 0x97000u + q * 4096u, nor + 0xA0000u + q * 4096u, 4096);
}
static void back(void)                                   /* Hyperlands again after a visit: everything as it was */
{
    ck("every song is back in its slot", songs() == 3u && named(0, "FIRST") && named(2, "THIRD") && named(31, "LAST"));
    ck("every sound too, with its patch", sounds() == 3u && up_used(0) && up_used(39) && up_used(127) && upf_cur[1] >= 0 && upf_cur[3] >= 0);
    ck("and the last session", song.g[G_BPM] == 134);
    ck("the songs and sounds byte for byte", same(0xA0000, 0xDA000, was) && same(0xDC000, 0xE0000, was));
    song_load(2); ck("a song loads as it was saved", song.g[G_BPM] == 92);
    change(60); ck("saving works as ever", !song_save_as(5, "NEXT") && songs() == 4u && !up_store(9, "NEXT") && sounds() == 4u);
}
#if STYLE_GUARD
static void visit(void)                                  /* the other firmware on it, nothing agreed to */
{
    uint8_t pk[4] = {ED_BACKUP_PUT, 4, 40, 0};
    uint32_t n;
    int k;
    ck("starts fresh: no songs, no sounds, no session of the other's", !songs() && !sounds() && song.g[G_BPM] != 134);
    ck("the start-up wrote nothing over the other's music", kept(start));
    ck("it knows whose music is there", own_other() && str_eq(own_who(), "HYPERLANDS"));
    ck("a song is not saved over it, whatever asks", song_save_as(4, "NO") != 0 && !songs());
    ck("nor a sound, nor a patch, nor a deletion", up_store(5, "NO") != 0 && upf_put(5, (const uint8_t *)nor) != 0 && up_put(0, 0) != 0 && !sounds());
    tell(pk, 3); tell((const uint8_t[]){ED_UP_STORE, 3, 'N', 'O', 0}, 5);
    ck("nor from a computer", !sounds() && !songs() && kept(start));
    n = tell((const uint8_t[]){ED_INFO}, 1);
    ck("a computer is told: this firmware's name and mark, and that another's music is here",
       n > 8u && sim_out[n - 2] == 1 && sim_out[n - 5] == (STYLE_MARK & 255u) && sim_out[n - 6] == 0);
    change(31); run(14000);
    ck("its own last session has its own place", as.writes > 0 && !same(0xDA000, 0xDC000, start));
    ck(".. and all of the other's music is still there", kept(start));
    /* the SAVE page asks; KEEP is what it offers first */
    press(B_SAVE, 700); press(B_SAVE, 80);
    ck("SAVE asks first", sv.view && sv.ask == 1u && !songs());
    shot("ask_keep");
    press(B_SAVE, 80);
    ck("SAVE on KEEP: the page closed, nothing saved, nothing erased", !sv.view && !songs() && kept(start));
    press(B_SAVE, 700); press(B_SAVE, 80); press(B_HOME, 80);
    ck("another button cancels", !sv.view && !songs() && kept(start));
    press(B_SAVE, 700); web_enc(EN_K1, 1); run(100); press(B_SAVE, 80);
    ck("a sound: SAVE asks as well", sv.view && sv.ask == 1u && sv.what == SV_SOUND);
    web_enc(EN_K1, 1); run(100); web_enc(EN_K1, -1); run(100); press(B_SAVE, 80);
    ck("turned to ERASE and back to KEEP: nothing erased", !sv.view && kept(start));
    for (k = 0; k < 3; k++) press(B_SAVE, 40);
    ck("SAVE tapped again and again never erases", kept(start) && !songs());
    press(B_HOME, 80);
}
static void replace(void)                                /* .. and agreed to */
{
    uint32_t q, m, left = 0;
    visit();
    memcpy(start, nor, sizeof nor);
    press(B_SAVE, 700); web_enc(EN_K1, -3); run(100); press(B_SAVE, 80); web_enc(EN_K1, 1); run(100);
    shot("ask_erase");
    press(B_SAVE, 80); run(200);
    shot("saved");
    ck("ERASE, SAVE: the song is saved with one press", !sv.view && songs() == 1u && !own_other());
    for (q = 0; q < 40u; q++) { memcpy(&m, nor + 0xA0000u + q * 4096u, 4); left += m == 0x3253574Fu; }
    ck("the other's songs are gone", !left);
    ck("its last session, its old songs and the FM-1's settings are not touched", same(0xE5000, 0xE7000, start) && same(0x97000, 0x9F000, start) && same(0xFC000, 0xFE000, start));
    ck("no more questions: a sound is saved at once", !up_store(7, "MINE") && sounds() == 1u);
}
static void again(void)                                  /* the second firmware, off and on again */
{
    ck("its own song and sound are back after a power-on, and it asks nothing", songs() == 1u && sounds() == 1u && !own_other());
    ck("its own last session too", song.g[G_BPM] == 121);
}
static void third(void)                                  /* a third firmware's last session where ours goes (main: its mark) */
{
    uint32_t c;
    ck("a third firmware's last session: not opened", song.g[G_BPM] != 121 && own_other() && !own_held(OWN_MUSIC) && own_held(OWN_SESSION));
    change(33); run(14000);
    ck("nor written over", same(0xDA000, 0xDC000, start) && !as.writes);
    ck("cleared after a yes, then ours is kept", !own_replace() && !own_other() && songs() == 1u && sounds() == 1u);
    for (c = 0; c < 62u && !as.writes; c++) run(1000);
    ck(".. as ever", as.writes == 1u && !as.err);
}
static void returned(void)                               /* the next Hyperlands, on what the other firmware saved */
{
    ck("the other's song and sound are not opened", !songs() && !sounds());
    ck("it knows they are there", own_other() && str_eq(own_who(), "ANOTHER FIRMWARE"));
    ck("its own last session waited", song.g[G_BPM] == 134);
    ck("nothing is saved over them unasked", song_save_as(0, "NO") != 0 && up_store(0, "NO") != 0 && same(0xA0000, 0xC8000, start));
    tell((const uint8_t[]){ED_BACKUP_PUT, 5, 0}, 3);
    ck("cleared from a computer's page, after its question", !own_other() && !song_save_as(0, "YES") && songs() == 1u);
}
#endif

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    web_nor_erase();
    if (strcmp(argv[1], "fill") && !rd(argv[2], nor)) { printf("no flash %s\n", argv[2]); return 2; }
    if (argc > 3 && !rd(argv[3], was)) return 2;
    if (!strcmp(argv[1], "third")) {
        static const uint32_t AT[2] = {0xDA000, 0xDB000};
        for (int c = 0; c < 2; c++)
            if (!memcmp(nor + AT[c] + 256, "BLK1", 4)) memcpy(nor + AT[c] + 256, "XY71", 4);
    }
    memcpy(start, nor, sizeof nor);
    web_boot(); run(3000);
    printf("%s, %s:\n", STYLE_NAME, argv[1]);
    if (!strcmp(argv[1], "fill")) fill();
    else if (!strcmp(argv[1], "back")) back();
#if STYLE_GUARD
    else if (!strcmp(argv[1], "visit")) visit();
    else if (!strcmp(argv[1], "replace")) replace();
    else if (!strcmp(argv[1], "again")) again();
    else if (!strcmp(argv[1], "third")) third();
    else if (!strcmp(argv[1], "returned")) returned();
#endif
    else return 2;
    if (!strcmp(argv[1], "back")) return bad != 0;       /* (its flash is read by the next step as it was) */
    { FILE *o = fopen(argv[2], "wb"); if (!o || fwrite(nor, 1, sizeof nor, o) != sizeof nor || fclose(o)) return 2; }
    return bad != 0;
}
