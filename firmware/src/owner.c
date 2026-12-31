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
static void own_scan(void) { (void)own_walk(0); }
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
