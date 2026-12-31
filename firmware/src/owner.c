/* SPDX-License-Identifier: GPL-3.0-only */
/* another firmware's music on this FM-1. Each style marks what it stores (core.h OWN_MAGIC), so another's
 * songs and sounds are never opened with the wrong sounds: they are simply not there. They still take the room ours
 * needs, and a save would wear them away sector by sector. So at power-on own_scan looks for them; while there are any,
 * every write of music is refused beneath all its callers (storage.c st_commit, ow_song.c ows2_prog and ows2_erase:
 * own_held), and SAVE asks (ow_ui.c). own_replace clears another firmware's music, only ever after a clear yes: from
 * SAVE's question, or from a computer (editor_backup.c, PUT 5). Ours, and the FM-1's settings, are never touched.
 * Hyperlands' last session has a place of its own (storage.c st_sector) and stays where it is. */
#ifndef OWN_IDLE
#define OWN_IDLE() ((void)0)                     /* (felucca.c: the watchdog fed) */
#endif
#if STYLE_GUARD && FELUCCA_FLASH
static uint32_t own_mk;                          /* the mark of another firmware found (0: none) */
static uint8_t own_sure;                         /* .. and at least one piece says it for certain */
static uint8_t own_old;                          /* (own_mark) the piece just read is Felucca's or an early Hyperlands': both stored sounds as UPB1, UPF6 */
/* the mark in a stored magic m of that kind ('2' songs, '3' sounds, '4' patches, '1' a session), 0: not a firmware's of
 * this family (erased, Felucca's, or what a power cut left: free room, as before marks) */
static uint32_t own_mark(uint32_t m, uint32_t kind)
{
    uint32_t i;
    if ((kind == '3' && m == 0x31425055u) || (kind == '4' && m == 0x36465055u)) {   /* UPB1, UPF6 */
        own_old = 1;
        return OWN_HL;
    }
    own_old = 0;
    if (m >> 24 != kind)
        return 0;
    for (i = 0; i < 3u; i++) {
        uint32_t c = (m >> (8u * i)) & 255u;
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
            return 0;
    }
    return m & 0xFFFFFFu;
}
/* the sector at `at` (obj < 0: of songs; else object obj's copy c) holds another firmware's: its mark */
static uint32_t own_other_at(int obj, uint32_t c, uint32_t at)
{
    uint32_t m = 0, k;
    st_hdr_t h;
    if (obj < 0) {
        if (st_read(at, &m, 4))
            return 0;
        k = own_mark(m, '2');
    } else {
        if (st_head((uint32_t)obj, c, &h) || st_read(at + ST_PAYLOAD_OFF, &m, 4))
            return 0;
        k = own_mark(m, obj == OBJ_AUTOSAVE ? '1' : obj == OBJ_UPFM6
#if OW_UP
                        || (uint32_t)obj >= OBJ_UPFM6B
#endif
                        ? '4' : '3');
    }
    return k == (uint32_t)(STYLE_MARK) ? 0u : k;
}
/* every place of music: another firmware's counted (clear 0) or erased (1). 0, or a flash error */
static int own_walk(int clear)
{
    uint32_t q, c, at, k;
    int obj, bad = 0;
    own_bits = 0;
    own_mk = 0;
    own_sure = 0;
    for (q = 0; q < OWS2_NSEC; q++) {
        at = OWS2_BASE_NEW + q * OWS2_SEC;
        if (!(k = own_other_at(-1, 0, at)))
            continue;
        OWN_IDLE();
        if (clear && !st_erase(at)) {
            if (!ows2.seq[q])
                ows2.used[q] = 0;                  /* (the index: free room now) */
            continue;
        }
        bad |= clear;
        own_bits |= OWN_MUSIC;
        own_mk = k;
        own_sure |= !own_old;
    }
    for (obj = OBJ_UPRESET0; obj < (int)OBJ_COUNT; obj++) {
        if (obj == OBJ_FM6BANK)                    /* (Felucca's, retired: it shares OBJ_UPFM6's sectors) */
            continue;
        for (c = 0; c < 2u; c++) {
            at = st_sector((uint32_t)obj, c);
            OWN_IDLE();
            if (!(k = own_other_at(obj, c, at)) || (clear && !st_erase(at)))
                continue;
            bad |= clear;
            own_bits |= obj == OBJ_AUTOSAVE ? OWN_SESSION : OWN_MUSIC;
            own_mk = k;
            own_sure |= !own_old;
        }
    }
    return bad;
}
#if BOARD_SMK37
/* The SMK-37: every firmware for it keeps its things in the same places, each in its own form, so whose they are is written
 * down once for all of them, in one sector (SM_OWNER, "SMK37DATA" and a name: a convention its firmwares share). At
 * power-on: our name there: go on. Nothing at all in the store (a new part, or erased): our name is put there. Anything
 * else (another firmware's name, or the maker's own store, which has none): nothing is read and nothing is written, not
 * even a setting, until the musician says yes to SAVE's question (or a computer's PUT 5). The keyboard plays all the
 * same. On that yes own_smk_take erases what is there, and puts our name there last: a power cut on the way leaves the old
 * name or none beside the rest, and the question comes again. The maker's firmware leaves our name where it is when it
 * comes back, but it writes its mark (SM_STOCK_MARK) again, which we had erased: then its music is asked about, and ours
 * stays. */
static const uint32_t OWN_WIN[][2] = {{0x9D000u, SM_OWNER}, {0xB1000u, 0xBB000u}, {SM_SONGS, SM_STOCK_MARK}, {0xEB000u, 0xEE000u}};
#define own_buf st_buf                             /* (storage.c's work buffer) */
#define OWN_BUF 256u
static int own_blank(uint32_t at)                  /* the sector there is erased: 1 (0: it is not, or it can't be read) */
{
    uint32_t i, k;
    for (i = 0; i < ST_SECTOR; i += OWN_BUF) {
        const uint32_t *w = (const uint32_t *)(const void *)own_buf;
        if (st_read(at + i, own_buf, OWN_BUF))
            return 0;
        for (k = 0; k < OWN_BUF / 4u; k++)
            if (w[k] != 0xFFFFFFFFu)
                return 0;
    }
    return 1;
}
static void own_tag(uint8_t *b)                    /* our name: 16 bytes */
{
    memset(b, 0, 16);
    memcpy(b, "SMK37DATA", 9);
    b[9] = (uint8_t)(STYLE_MARK);
    b[10] = (uint8_t)((uint32_t)(STYLE_MARK) >> 8);
    b[11] = (uint8_t)((uint32_t)(STYLE_MARK) >> 16);
}
static int own_tag_put(void)                       /* the name's sector erased and our name written: 0 done */
{
    uint8_t w[16], r[16];
    own_tag(w);
    memcpy(own_buf, w, sizeof w);                  /* (the driver wants RAM it can reach) */
    if (st_erase(SM_OWNER) || st_prog(SM_OWNER, own_buf, sizeof w) || st_read(SM_OWNER, r, sizeof r) || memcmp(r, w, sizeof r))
        return -1;
    return 0;
}
static void own_smk_scan(void)
{
    uint8_t w[16], r[16];
    uint32_t at;
    own_away = 1;
    own_tag(w);
    if (st_read(SM_OWNER, r, sizeof r))
        return;
    if (!memcmp(r, w, sizeof r)) {
        own_away = own_blank(SM_STOCK_MARK) ? 0u : 2u;
        return;
    }
    for (at = 0x9D000u; at < 0xF4000u; at += ST_SECTOR) {
        if (at >= 0xBB000u && at < SM_SONGS)       /* (an update's staging; the keyboard's own calibration) */
            continue;
        OWN_IDLE();
        if (!own_blank(at))
            return;
    }
    if (!own_tag_put())
        own_away = 0;
}
static int own_smk_take(void)                      /* after a yes: 0 the store is ours */
{
    uint32_t i, at;
    if (own_away == 1u)
        for (i = 0; i < sizeof OWN_WIN / sizeof OWN_WIN[0]; i++)
            for (at = OWN_WIN[i][0]; at < OWN_WIN[i][1]; at += ST_SECTOR) {
                OWN_IDLE();
                if (!own_blank(at) && st_erase(at))
                    return 1;
            }
    OWN_IDLE();
    if (!own_blank(SM_STOCK_MARK) && st_mark_gone())
        return 1;
    if (own_away == 1u) {
        if (own_tag_put())
            return 1;
        memset(&ows2, 0, sizeof ows2);             /* (the songs' index: forty erased sectors) */
        ows2.ready = 1;
    }
    own_away = 0;
    return 0;
}
static void own_scan(void)
{
    own_smk_scan();
    (void)own_walk(0);
    if (own_away) {
        own_bits = OWN_MUSIC | OWN_SESSION;
        own_sure = 0;
    }
}
#else
static void own_scan(void) { (void)own_walk(0); }
#endif
static int own_other(void) { return own_bits != 0u; }
/* (Dec 22: named only when its songs or later sounds say so: Felucca's were called Hyperlands') */
static const char *own_who(void) { return own_mk == OWN_HL && own_sure ? "HYPERLANDS" : "ANOTHER FIRMWARE"; }
/* another firmware's music cleared (the transport stopped; up to 3 s): 0 done, else what is left stays held */
static int own_replace(void)
{
    if (!own_bits)
        return 0;
    if (!flash_ok || transport_busy())
        return 1;
#if BOARD_SMK37
    if (own_away && own_smk_take())
        return 1;
#endif
    return own_walk(1);
}
#elif STYLE_GUARD                                /* (host builds without the flash) */
static void own_scan(void) {}
static int own_other(void) { return 0; }
static const char *own_who(void) { return ""; }
static int own_replace(void) { return 0; }
#else
#define own_scan() ((void)0)
#endif
