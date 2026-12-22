/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Complete musical archive: no raw addresses are accepted. Small objects are staged
 * in main-loop RAM and fully validated before the existing A/B commit path writes.
 * Sample restore uses SMP_BEGIN/WRITE/END and its existing CRC/header-last commit.
 * A disconnected sample restore can lose that sample; the exported file is retained.
 * Id 8 (the FM6 patch bank of 1.0..1.0.2) is listed empty since 1.0.3; a PUT of it from an older archive moves its
 * patches into the user presets restored before it (ids 6, 7), as the first boot after the update does (up_fm6.c).
 * Id 9 is the user presets' FM6 patches (up_fm6.c), appended in 1.0.3.
 * Hyperlands (Dec 22): ids 6, 7 and 9 hold presets 1..32 as ever; the presets from 33 on are ids 10..15 (six banks) and
 * 16..18 (their FM6 patches), in the same forms. BACKUP_LIST without an argument lists what it always did (the pages out
 * there check the list exactly); BACKUP_LIST [1] lists those nine (firmware before answers rc 1).
 */
#if FM1SK_SONG
/* (Hyperlands, Dec 16) the songs too: ids 40..71 are slots U01..U32, each the song's record as the song store keeps it
 * (ow_song.c: up to OWS_MAX bytes, read from its chunks; 0: an empty slot). A restore stages the record in the screen's
 * canvas (the screen waits: ow_bk_hold) and saves it as SAVE does; an empty one in the archive leaves the slot as it is */
#define ED_BK_SONG0 40u
static const uint8_t ED_BK_IDS[13 + OWS_N] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 32, 33, 34,
    40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68,
    69, 70, 71};
typedef char ed_bk_ids_fit[ED_BK_SONG0 + OWS_N <= 128u && OWS_N == 32u ? 1 : -1];
static int ed_bk_is_song(uint32_t id) { return id >= ED_BK_SONG0 && id < ED_BK_SONG0 + OWS_N; }
/* a song's record: its length, and count bytes from off -> d (from its chunks in the flash); 0 ok */
static uint32_t ed_bk_song_len(uint32_t s)
{
    const ows2_slot_t *t = &ows2.s[s % OWS_N];
    uint32_t j, n = 0;
    ows2_init();
    if (!ows2_has(s))                                  /* (Dec 18: a deleted slot reads as empty) */
        return 0;
    for (j = 0; j < t->n; j++)
        n += t->len[j];
    return n <= OWS_MAX ? n : 0u;
}
static int ed_bk_song_read(uint32_t s, uint32_t off, uint8_t *d, uint32_t count)
{
    const ows2_slot_t *t = &ows2.s[s % OWS_N];
    uint32_t j, o = 0;
    for (j = 0; j < t->n && count; j++) {
        uint32_t l = t->len[j];
        if (off < o + l) {
            uint32_t k = off - o, m = l - k < count ? l - k : count;
            if (ows2_read((uint32_t)(t->loc[j] >> 12) * OWS2_SEC + (t->loc[j] & 0xFFFu) + OWS2_CHDR + k, d, m))
                return 1;
            d += m;
            off += m;
            count -= m;
        }
        o += l;
    }
    return count != 0u;
}
static uint32_t ed_bk_song_crc(uint32_t s, uint32_t len)
{
    uint8_t b[128];
    uint32_t o, c = 0xFFFFFFFFu;
    for (o = 0; o < len; o += sizeof b) {
        uint32_t m = len - o < sizeof b ? len - o : (uint32_t)sizeof b;
        if (ed_bk_song_read(s, o, b, m))
            return 0;
        c = st_crc32_add(c, b, m);
    }
    return ~c;
}
#else
static const uint8_t ED_BK_IDS[13] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 32, 33, 34};
static int ed_bk_is_song(uint32_t id) { (void)id; return 0; }
#endif
#define ED_BK_N ((uint32_t)sizeof ED_BK_IDS)
#define ED_BK_MAX ((uint32_t)sizeof proj_wire_u.raw)
#define ED_BK_RAW (proj_wire_u.raw)  /* reuse the existing serialized main-loop scratch */
_Static_assert(sizeof proj_wire_u.raw >= sizeof(upf_t) && sizeof proj_wire_u.raw >= sizeof(fm6_bank_t), "backup staging");
#if OW_UP
/* the presets' objects are read from the flash as they are stored (ids 6, 7, 9, 10..18): an id's storage object, -1 =
 * none; its bank of presets or its object of patches */
#define ED_BK_UP0 10u
#define ED_BK_UPN 9u
static int ed_bk_bank(uint32_t id) { return id == 6u || id == 7u ? (int)id - 6 : id >= 10u && id < 16u ? (int)id - 8 : -1; }
static int ed_bk_patches(uint32_t id) { return id == 9u ? 0 : id >= 16u && id < 19u ? (int)id - 15 : -1; }
static int ed_bk_is_up(uint32_t id) { return ed_bk_bank(id) >= 0 || ed_bk_patches(id) >= 0; }
static uint32_t ed_bk_up_at(uint32_t id, uint32_t *crc)   /* its length, and the CRC of its commit record (0, 0: empty) */
{
#if FELUCCA_FLASH
    int b = ed_bk_bank(id), o = ed_bk_patches(id), c = b >= 0 ? up_cur[b] : o >= 0 ? upf_cur[o] : -1;
    st_hdr_t h;
    if (c >= 0 && !st_head(b >= 0 ? up_obj((uint32_t)b) : upf_obj((uint32_t)o), (uint32_t)c, &h)) {
        *crc = h.crc;
        return h.len;
    }
#endif
    *crc = 0;
    return 0;
}
static int ed_bk_up_read(uint32_t id, uint32_t off, uint8_t *d, uint32_t n)
{
#if FELUCCA_FLASH
    int b = ed_bk_bank(id), o = ed_bk_patches(id);
    uint32_t at = b >= 0 ? st_sector(up_obj((uint32_t)b), (uint32_t)up_cur[b]) : st_sector(upf_obj((uint32_t)o), (uint32_t)upf_cur[o]);
    return st_read(at + ST_PAYLOAD_OFF + off, d, n);
#else
    (void)id; (void)off; (void)d; (void)n;
    return 1;
#endif
}
#else
static int ed_bk_is_up(uint32_t id) { (void)id; return 0; }
#endif
static persist_t ed_bk_settings __attribute__((section(".pool")));
static uint8_t ed_bk_valid, ed_bk_put, ed_bk_id, ed_bk_gen, ed_bk_rt0;   /* (rt0: the runtime listed empty) */
static uint32_t ed_bk_len, ed_bk_crc, ed_bk_pos, ed_bk_ms, ed_bk_usb;
static void ed_bk_u32(uint32_t n) { for (uint32_t i = 0; i < 5u; i++) ed_b((n >> (i * 7u)) & 127u); }
static uint32_t ed_bk_r32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 7 | (uint32_t)p[2] << 14 | (uint32_t)p[3] << 21 | (uint32_t)p[4] << 28;
}
static void ed_bk_pack(const uint8_t *p, uint32_t n)
{
    while (n) {
        uint32_t k = n > 7u ? 7u : n, mask = 0;
        for (uint32_t i = 0; i < k; i++) mask |= (uint32_t)(p[i] >> 7) << i;
        ed_b(mask);
        for (uint32_t i = 0; i < k; i++) ed_b(p[i]);
        p += k; n -= k;
    }
}
static const uint8_t *ed_bk_object(uint32_t id, uint32_t *len)
{
    *len = 0;
    if (id == 0u) { *len = ed_bk_rt0 ? 0u : sizeof(project_store_t); return ED_BK_RAW; }
    if (id == 1u) { *len = sizeof ed_bk_settings; return (const uint8_t *)&ed_bk_settings; }
    if (id >= 2u && id <= 5u) {
#if FM1SK_SONG
        return 0;                                 /* (Hyperlands, Dec 9: the songs area is the song store now, not projects) */
#endif
        if (project_used(id - 2u)) *len = sizeof proj_slot[0];
        return (const uint8_t *)&proj_slot[id - 2u];
    }
#if !OW_UP
    if (id == 6u || id == 7u) {
        if (up_bank[id - 6u].magic == UP_BANK_MAGIC) *len = sizeof up_bank[0];
        return (const uint8_t *)&up_bank[id - 6u];
    }
    if (id == 9u) {                                 /* the user presets' FM6 patches */
        if (upf_valid(&upf)) *len = sizeof upf;
        return (const uint8_t *)&upf;
    }
#endif
    if (id == 8u)                                   /* the retired FM6 patch bank: always empty */
        return ED_BK_RAW;
    if (id >= 32u && id < 32u + SMP_USER_SLOTS) {
        uint32_t k = id - 32u;
        const smp_user_hdr_t *h = (const smp_user_hdr_t *)smp_user_xip(k);
        if (usr_nz[k] && h->magic == SMP_USER_MAGIC && h->data_len <= SMP_USER_SIZE - SMP_USER_DATA)
            *len = SMP_USER_DATA + h->data_len;
        return smp_user_xip(k);
    }
    return 0;
}
static uint32_t ed_bk_capture(void)
{
    if (ed_flash_stop()) return 3;
    project_capture(&proj_scratch);
    ed_bk_rt0 = 0;
    if (!proj_pack((project_store_t *)ED_BK_RAW, &proj_scratch)) {
#if FM1SK_SONG
        ed_bk_rt0 = 1;                              /* (Hyperlands, Dec 16: a song past Felucca's 4 bars does not pack into
                                                     * its project format: listed empty; the songs, ids 40..71, are the music) */
#else
        return 2;
#endif
    }
    ed_bk_gen = ++proj_wire_gen;
#if FELUCCA_FLASH
    ed_bk_settings = persist_saved;                 /* fields absent from this build survive */
#else
    memset(&ed_bk_settings, 0, sizeof ed_bk_settings);
#endif
    settings_export(&ed_bk_settings);
    ed_bk_put = 0; ed_bk_valid = 1; ed_bk_usb = usb.resets;
    return 0;
}
static int ed_bk_panel_valid(const panel_t *p)
{
    uint32_t b = 0, e = 0;
    if (p->magic != PANEL_MAGIC) return 0;
    for (uint32_t i = 0; i < NB; i++) {
        if (p->btn[i] >= NB || (b & (1u << p->btn[i]))) return 0;
        b |= 1u << p->btn[i];
    }
    for (uint32_t i = 0; i < NE; i++) {
        if (p->enc[i] >= NE || (e & (1u << p->enc[i])) || (p->dir[i] != 1 && p->dir[i] != -1)) return 0;
        e |= 1u << p->enc[i];
    }
    return 1;
}
/* (Dec 16) the song restore's hold on the screen: let go (the screen drawn again) */
static void ed_bk_song_release(void)
{
#if FM1SK_SONG
    if (ow_bk_hold) {
        ow_bk_hold = 0;
        ows2_done();
    }
#endif
}
#if FM1SK_SONG
/* (Dec 16) a staged song record -> its slot, as SAVE writes it (a new generation); 0 ok */
static uint32_t ed_bk_song_commit(void)
{
    uint32_t s = ed_bk_id - ED_BK_SONG0, gen, magic, rc;
    uint8_t *rec = ows2_buf();
    ows2_slot_t t;
    if (!ed_bk_len)
        return 0;                                      /* (an empty slot in the archive: this slot left as it is) */
    if (ed_bk_pos != ed_bk_len || st_crc32(rec, ed_bk_len) != ed_bk_crc)
        return 2;
    memcpy(&magic, rec, 4);
    if (magic != OWS_MAGIC)
        return 2;
    gen = ows2.s[s].gen ? (uint32_t)(uint16_t)(ows2.s[s].gen + 1u) : 1u;
    if (!gen)
        gen = 1u;
    memset(&t, 0, sizeof t);
    rc = (uint32_t)ows2_write(s, rec, ed_bk_len, gen, &t);
    if (rc) {
        ows2_scan();
        return 4;
    }
    ows2.s[s] = t;
    if (proj_cur == s)
        proj_cur = PROJ_NO_SLOT;                       /* (another song there now: the music keeps its name) */
    return 0;
}
#endif
static uint32_t ed_bk_commit(void)
{
    uint8_t *raw = ED_BK_RAW;
    uint32_t obj;
#if FM1SK_SONG
    if (ed_bk_is_song(ed_bk_id)) {
        uint32_t rc = ed_bk_song_commit();
        ed_bk_song_release();
        return rc;
    }
#endif
    if (ed_bk_pos != ed_bk_len || st_crc32(raw, ed_bk_len) != ed_bk_crc) return 2;
    if (ed_bk_id == 0u || (ed_bk_id >= 2u && ed_bk_id <= 5u)) {
        if (ed_bk_len && !proj_import(&proj_scratch, raw, (int)ed_bk_len)) return 2;
        if (ed_bk_len) {                            /* an older format becomes FUN10 inside its ranges */
            proj_bound(&proj_scratch);
            if (!proj_pack((project_store_t *)raw, &proj_scratch)) return 2;
            ed_bk_len = sizeof(project_store_t);
        }
        if (ed_bk_id == 0u) {
            if (!ed_bk_len) return 2;
            return project_restore_runtime(&proj_scratch) ? 2u : 0u;
        }
#if FM1SK_SONG
        return 2;                                   /* (Hyperlands, Dec 9: never a project into the song store's sectors) */
#endif
        obj = OBJ_PROJECT0 + ed_bk_id - 2u;
    } else if (ed_bk_id == 1u) {
        const persist_t *p = (const persist_t *)raw;
        if (ed_bk_len != sizeof *p || p->magic != PERSIST_MAGIC || !palette_stored_ok(p->palette) ||
            p->lowcut > 2u || !leds_stored_ok(p->zoom) || !hold_stored_ok(p->bold) || p->favorites.filter > 1u || !ed_bk_panel_valid(&p->panel)) return 2;
        obj = OBJ_SETTINGS;
#if OW_UP
    } else if (ed_bk_is_up(ed_bk_id)) {             /* (Hyperlands: into the flash as they are, then their list read again) */
        const up_bank_t *p = (const up_bank_t *)raw;
        int b = ed_bk_bank(ed_bk_id), o = ed_bk_patches(ed_bk_id);
        if (b >= 0 && ed_bk_len && !up_bank_ok(p, (int)ed_bk_len)) return 2;
        if (o >= 0) {
            if (ed_bk_len && (ed_bk_len != sizeof(upf_t) || !upf_valid((const upf_t *)raw))) return 2;
            if (!ed_bk_len) { upf_blank((upf_t *)raw); ed_bk_len = sizeof(upf_t); }
        }
#if FELUCCA_FLASH
        if (!flash_ok || st_save(b >= 0 ? up_obj((uint32_t)b) : upf_obj((uint32_t)o), raw, ed_bk_len)) return 4;
        if (b >= 0) up_scan((uint32_t)b); else upf_scan((uint32_t)o);
#endif
        up_gen++; sync_reload = 1; ui.force = 1;
        return 0;
    } else if (ed_bk_id == 8u) {                    /* an older archive's FM6 bank: into the restored user presets */
        if (!ed_bk_len) return 0;
        if (ed_bk_len != sizeof(fm6_bank_t) || !fm6_bank_valid((const fm6_bank_t *)raw)) return 2;
        sync_reload = 1; ui.force = 1;
#if FELUCCA_FLASH
        return upf_migrate((const fm6_bank_t *)raw, 0, ((const fm6_bank_t *)raw)->used, 0) ? 4u : 0u;
#else
        return 0;
#endif
#else
    } else if (ed_bk_id == 6u || ed_bk_id == 7u) {
        const up_bank_t *p = (const up_bank_t *)raw;
        if (ed_bk_len && (ed_bk_len != sizeof *p || p->magic != UP_BANK_MAGIC ||
            p->rsize != sizeof(up_rec_t) || p->nslot != UP_PER_BANK)) return 2;
        /* Unknown record versions remain inert bytes, preserving future/older bank data. */
        obj = OBJ_UPRESET0 + ed_bk_id - 6u;
    } else if (ed_bk_id == 8u) {                    /* an older archive's FM6 bank: into the restored user presets */
        if (!ed_bk_len) return 0;
        if (ed_bk_len != sizeof(fm6_bank_t) || !fm6_bank_valid((const fm6_bank_t *)raw)) return 2;
        upf_migrate((const fm6_bank_t *)raw);
        sync_reload = 1; ui.force = 1;
        return upf_save() == 2 ? 4u : 0u;
    } else if (ed_bk_id == 9u) {                    /* the user presets' FM6 patches (0: none) */
        const upf_t *u = (const upf_t *)raw;
        if (ed_bk_len && (ed_bk_len != sizeof *u || !upf_valid(u) || (u->used >> (UP_SLOTS - 1u) >> 1))) return 2;
        if (ed_bk_len) memcpy(&upf, raw, sizeof upf); else upf_empty();
        sync_reload = 1; ui.force = 1;
        return upf_save() == 2 ? 4u : 0u;           /* (a failed write keeps the restored RAM copy) */
#endif
    } else return 1;
#if FELUCCA_FLASH
    if (!flash_ok || st_save(obj, raw, ed_bk_len)) return 4;
#else
    (void)obj;
#endif
    if (ed_bk_id >= 2u && ed_bk_id <= 5u) {
        memset(&proj_slot[ed_bk_id - 2u], 0, sizeof proj_slot[0]);
        if (proj_cur == ed_bk_id - 2u)
            proj_cur = PROJ_NO_SLOT;                     /* (another project there now: the music keeps its name) */
        if (ed_bk_len) memcpy(&proj_slot[ed_bk_id - 2u], raw, ed_bk_len);
    } else if (ed_bk_id == 1u) {
        memcpy(&ed_bk_settings, raw, sizeof ed_bk_settings);
        settings_import(&ed_bk_settings, sizeof ed_bk_settings);
        panel_init(); settings_init(); palette_apply();
#if FELUCCA_FLASH
        persist_saved = ed_bk_settings; persist_pending = 0;
#endif
    } else {
#if !OW_UP                                          /* (OW_UP: returned above) */
        uint32_t b = ed_bk_id - 6u;
        memset(&up_bank[b], 0, sizeof up_bank[b]);
        if (ed_bk_len) memcpy(&up_bank[b], raw, ed_bk_len);
        up_bank_check(b, (int)ed_bk_len); up_gen++;
#endif
    }
    sync_reload = 1; ui.force = 1;
    return 0;
}
/* a project object's length: FUN10 (today's, 1.2), FUN9 (1.1), FUN8 (before the DRUM lane levels, 1.0.x), FUN7 */
static int proj_store_len(uint32_t len)
{
    return len == sizeof(project_store_t) || len == PROJ_STORE_V9 || len == PROJ_STORE_V8 || len == PROJ_STORE_V7;
}
static uint32_t ed_bk_write(const uint8_t *a, uint32_t n)
{
    /* the arguments first: a malformed request never stops the transport */
    if (n < 2u || a[0] > (STYLE_GUARD ? 5u : 4u) || (a[1] > 9u && !ed_bk_is_song(a[1]) && !ed_bk_is_up(a[1]))) return 1;
#if FM1SK_SONG
#if STYLE_GUARD
    if (a[0] == 5u) {                                     /* another firmware's music cleared: [5, 0], after the
                                                           * page asked (web/hllink.js) */
        if (n != 2u || a[1]) return 1;
        if (ed_flash_stop()) return 3;
        ed_bk_put = 0;
        return own_replace() ? 4u : 0u;
    }
#endif
    if (a[0] == 4u) {                                     /* (Dec 18, setlists) DELETE a song: [4, id] */
        if (n != 2u || !ed_bk_is_song(a[1])) return 1;
        if (ed_flash_stop()) return 3;
        ed_bk_put = 0;
        return song_delete(a[1] - ED_BK_SONG0) ? 4u : 0u;
    }
#else
    if (a[0] == 4u) return 1;
#endif
    if (a[0] == 0u) {
        if (n != 12u || a[6] > 15u || a[11] > 15u) return 1;
        uint32_t len = ed_bk_r32(a + 2);
#if FM1SK_SONG
        if (ed_bk_is_song(a[1])) {                         /* (Dec 16) a song: up to OWS_MAX, staged in the canvas */
            if (len > OWS_MAX || (len && len < 8u + PROJ_NAME_LEN)) return 1;
            if (ed_flash_stop()) return 3;
            ed_bk_valid = 0; ed_bk_put = 1; ed_bk_id = a[1]; ed_bk_len = len; ed_bk_gen = ++proj_wire_gen;
            ed_bk_crc = ed_bk_r32(a + 7); ed_bk_pos = 0;
            ed_bk_usb = usb.resets; ed_bk_ms = fm1_ms;
            (void)ows2_buf();                              /* (the screen's last send done: the canvas is ours) */
            ow_bk_hold = len != 0u;
            ow_bk_ms = fm1_ms;
            return 0;
        }
#endif
        if (len > ED_BK_MAX || (a[1] == 0u && !proj_store_len(len)) ||
            (a[1] == 1u && len != sizeof(persist_t)) ||
            (a[1] >= 2u && a[1] <= 5u && len && !proj_store_len(len)) ||
#if OW_UP
            (ed_bk_bank(a[1]) >= 0 && len && len != sizeof(up_bank_t)) ||
            (ed_bk_patches(a[1]) >= 0 && len && len != sizeof(upf_t)) ||
#endif
            ((a[1] == 6u || a[1] == 7u) && len && len != sizeof(up_bank_t)) ||
            (a[1] == 8u && len && len != sizeof(fm6_bank_t)) || (a[1] == 9u && len && len != sizeof(upf_t))) return 1;
        if (ed_flash_stop()) return 3;
        ed_bk_valid = 0; ed_bk_put = 1; ed_bk_id = a[1]; ed_bk_len = len; ed_bk_gen = ++proj_wire_gen;
        ed_bk_crc = ed_bk_r32(a + 7); ed_bk_pos = 0;
        ed_bk_usb = usb.resets; ed_bk_ms = fm1_ms;
        return 0;
    }
    if (!ed_bk_put || ed_bk_id != a[1] || ed_bk_usb != usb.resets || fm1_ms - ed_bk_ms > 15000u ||
        ed_bk_gen != proj_wire_gen) {                 /* (a project save / load reused the staging RAM) */
        ed_bk_put = 0; ed_bk_song_release(); return 5;
    }
    ed_bk_ms = fm1_ms;
    if (a[0] == 3u) { ed_bk_put = 0; ed_bk_song_release(); return n == 2u ? 0u : 1u; }
    if (a[0] == 2u) {
        if (n != 2u) return 1;
        if (ed_flash_stop()) return 3;
        uint32_t rc = ed_bk_commit(); ed_bk_put = 0; return rc;
    }
    if (n < 9u || a[6] > 15u || ed_bk_r32(a + 2) != ed_bk_pos) return 1;
    uint32_t count = ed_unpack7(a + 7, n - 7u, ed_smp_buf, 256u);
    if (!count || count > ed_bk_len - ed_bk_pos) return 1;
    if (ed_flash_stop()) return 3;
#if FM1SK_SONG
    if (ed_bk_is_song(ed_bk_id)) {
        memcpy(ows2_buf() + ed_bk_pos, ed_smp_buf, count); ed_bk_pos += count;
        ow_bk_ms = fm1_ms;
        return 0;
    }
#endif
    memcpy(ED_BK_RAW + ed_bk_pos, ed_smp_buf, count); ed_bk_pos += count;
    return 0;
}
static int ed_backup_handle(uint32_t cmd, const uint8_t *a, uint32_t n)
{
#if OW_UP
    if (cmd == ED_BACKUP_LIST && n == 1u && a[0] == 1u) {  /* (Hyperlands, Dec 22) the presets from 33 on */
        uint32_t rc = ed_bk_capture(), i;
        ed_b(1); ed_b(rc); ed_b(rc ? 0u : ED_BK_UPN);
        for (i = 0; !rc && i < ED_BK_UPN; i++) {
            uint32_t crc, len = ed_bk_up_at(ED_BK_UP0 + i, &crc);
            ed_b(ED_BK_UP0 + i); ed_bk_u32(len); ed_bk_u32(crc);
        }
        return 1;
    }
#endif
    if (cmd == ED_BACKUP_LIST) {
        uint32_t rc = n ? 1u : ed_bk_capture();
        ed_b(1); ed_b(rc); ed_b(rc ? 0u : ED_BK_N);
        if (!rc) for (uint32_t i = 0; i < ED_BK_N; i++) {
            uint32_t len;
#if FM1SK_SONG
            if (ed_bk_is_song(ED_BK_IDS[i])) {             /* (Dec 16) a song: from its chunks */
                uint32_t sl = ED_BK_IDS[i] - ED_BK_SONG0;
                len = ed_bk_song_len(sl);
                ed_b(ED_BK_IDS[i]); ed_bk_u32(len); ed_bk_u32(len ? ed_bk_song_crc(sl, len) : 0u);
                fm1_wdt_feed();
                continue;
            }
#endif
#if OW_UP
            if (ed_bk_is_up(ED_BK_IDS[i])) {               /* (presets 1..32: from the flash) */
                uint32_t crc;
                len = ed_bk_up_at(ED_BK_IDS[i], &crc);
                ed_b(ED_BK_IDS[i]); ed_bk_u32(len); ed_bk_u32(crc);
                continue;
            }
#endif
            const uint8_t *p = ed_bk_object(ED_BK_IDS[i], &len);
            ed_b(ED_BK_IDS[i]); ed_bk_u32(len); ed_bk_u32(st_crc32(p, len));
            fm1_wdt_feed();
        }
        return 1;
    }
    if (cmd == ED_BACKUP_GET) {
        uint32_t len = 0, off = n >= 6u ? ed_bk_r32(a + 1) : 0u;
        uint32_t count = n == 8u ? (uint32_t)a[6] | (uint32_t)a[7] << 7 : 0u;
        uint32_t at = off;                                 /* where in p (0: the piece alone, read into the buffer) */
        const uint8_t *p = n ? ed_bk_object(a[0], &len) : 0;
#if FM1SK_SONG
        if (n && ed_bk_is_song(a[0])) {                   /* (Dec 16) a song: its piece read into the sample buffer */
            uint32_t sl = a[0] - ED_BK_SONG0;
            len = ed_bk_song_len(sl);
            p = (n == 8u && count && count <= 256u && off <= len && count <= len - off &&
                 !ed_bk_song_read(sl, off, ed_smp_buf, count)) ? ed_smp_buf : 0;
            at = 0;
        }
#endif
#if OW_UP
        if (n && ed_bk_is_up(a[0])) {                      /* (presets: their piece from the flash, the same way) */
            uint32_t crc;
            len = ed_bk_up_at(a[0], &crc);
            p = (n == 8u && count && count <= 256u && off <= len && count <= len - off &&
                 !ed_bk_up_read(a[0], off, ed_smp_buf, count)) ? ed_smp_buf : 0;
            at = 0;
        }
#endif
        uint32_t rc = (!ed_bk_valid || ed_bk_usb != usb.resets || (n && !a[0] && ed_bk_gen != proj_wire_gen)) ? 5u : transport_busy() ? 3u :
            n != 8u || a[5] > 15u || !p || !count || count > 256u || off > len || count > len - off ? 1u : 0u;
        ed_b(n ? a[0] : 127u); ed_b(rc); ed_bk_u32(off); ed_b(rc ? 0u : count & 127u); ed_b(rc ? 0u : count >> 7);
        if (!rc) ed_bk_pack(p + at, count);
        return 1;
    }
    if (cmd == ED_BACKUP_PUT) {
        uint32_t rc = ed_bk_write(a, n);
        ed_b(n ? a[0] : 127u); ed_b(n >= 2u ? a[1] : 127u); ed_b(rc);
        return 1;
    }
    return 0;
}
