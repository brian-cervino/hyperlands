/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* The user presets' FM6 patches (since 1.0.3): an FM6 user preset carries its track's patch, as a project does.
 * One storage.c object (OBJ_UPFM6, A/B: 0x9F000 / 0xFE000), mirrored in RAM (the pool): per user preset slot the
 * 128-byte packed patch (eng_fm6.c fm6_pack) with its 7-bit bytes packed 8 to the byte (112 bytes), and a tag.
 *
 * The tag ties an entry to its record: a hash of the user preset record (upreset.c up_rec_t) without its name. An
 * entry counts only while its record is an FM6 sound and still has that hash, so a rename keeps the patch, and any
 * other change of the record (UP_PUT from an editor that sends no patch, an erase, a restore of the banks, a power
 * cut between the record's write and this object's) leaves the record without one. Such a record loads as before
 * 1.0.3: SLOT F n -> that factory patch, OWN -> the init voice. The record's write comes first, this object's second
 * (up_store): a cut between them never gives a record another record's patch.
 *
 * The FM6 patch bank of 1.0..1.0.2 (OBJ_FM6BANK, 27 slots B1..B27 that SLOT 8..34 loaded; the editor's FM6 target
 * 1, backup id 8) is retired. Its patches move into the user presets that used them, once (upf_boot):
 *   1. no valid OBJ_UPFM6 copy: the bank's newest valid copy is read; every FM6 user preset whose stored SLOT is
 *      8..34 (B1..B27) and has no entry gets that bank slot's patch (an empty bank slot: none, the init voice as
 *      before; SLOT F1..F8: none, which loads the factory patch as before);
 *   2. the object is written into the sector that does NOT hold that bank copy (st_save_to), and read back;
 *   3. a valid OBJ_UPFM6 copy is the "migration done" mark: the bank is never read again, and the next save of
 *      this object (A/B as any other) may erase the bank's last sector.
 * A power cut in 2 leaves the bank's copy whole and no valid OBJ_UPFM6: the next boot starts again at 1
 * (idempotent: the records did not change). No bank, or no flash: nothing to move, nothing written.
 * A full backup of older firmware (id 8, the bank) restores the same way into the restored user presets
 * (upf_migrate, editor_backup.c). Included by upreset.c. */
#define FM6_BANK_MAGIC 0x42364D46u               /* "FM6B": the retired bank (read only) */
#define FM6_BANK_N 27u
typedef struct {
    uint32_t magic;
    uint16_t ver, nslot;                         /* 1, FM6_BANK_N */
    uint32_t used;                               /* bit k: slot k holds a patch */
    uint32_t rsv;
    uint8_t v[FM6_BANK_N][FM6_PACKED];
} fm6_bank_t;
_Static_assert(sizeof(fm6_bank_t) == 3472u, "FM6 bank layout");

static int fm6_bank_valid(const fm6_bank_t *b)
{
    uint32_t k, i;
    if (b->magic != FM6_BANK_MAGIC || b->ver != 1u || b->nslot != FM6_BANK_N || (b->used >> FM6_BANK_N))
        return 0;
    for (k = 0; k < FM6_BANK_N; k++)
        for (i = 0; i < FM6_PACKED; i++)
            if (b->v[k][i] > 127u)
                return 0;
    return 1;
}

#define UPF_MAGIC (OWN_IS_HL ? 0x36465055u : OWN_MAGIC('4'))   /* "UPF6"; another firmware: its mark */
#define UPF_PK 112u                              /* 128 x 7 bits */
#define UPF_PER 32u                              /* patches an object holds (Hyperlands: four objects, 128 presets) */
typedef struct {
    uint32_t tag;                                /* upf_tag of the record it belongs to */
    uint8_t pk[UPF_PK];
} upf_ent_t;
typedef struct {
    uint32_t magic;
    uint16_t ver, nslot;                         /* 1, UPF_PER */
    uint32_t used;                               /* bit k: e[k] holds a patch */
    uint32_t rsv;
    upf_ent_t e[UPF_PER];
} upf_t;
_Static_assert(sizeof(upf_t) == 3728u, "user preset FM6 patches layout (at most ST_PAYLOAD_MAX, 3840)");
_Static_assert(sizeof(up_rec_t) == 192u && sizeof(((up_rec_t *)0)->name) == 12u, "upf_tag: the name at bytes 4..15");
static int upf_valid(const upf_t *u) { return u->magic == UPF_MAGIC && u->ver == 1u && u->nslot == UPF_PER; }

static void upf_blank(upf_t *u)
{
    memset(u, 0, sizeof *u);
    u->magic = UPF_MAGIC;
    u->ver = 1;
    u->nslot = UPF_PER;
}
#if !OW_UP
static upf_t upf __attribute__((section(".pool")));
static void upf_empty(void) { upf_blank(&upf); }
#endif

static uint32_t upf_tag(const up_rec_t *r)       /* FNV-1a of the record without its name (bytes 4..15) */
{
    const uint8_t *b = (const uint8_t *)r;
    uint32_t h = 2166136261u, i;
    for (i = 0; i < sizeof *r; i++)
        if (i < 4u || i >= 16u)
            h = (h ^ b[i]) * 16777619u;
    return h;
}

static int upf_fm6(uint32_t k) { return up_used(k) && up_rec(k)->engine == ENGI_FM6; }

/* a 128-byte packed record's 7-bit bytes, 8 to 7 bytes (UPF_PK) and back (the voice bank too, fm6_vbank.c) */
static void upf_pk_get(const uint8_t *d, uint8_t *pk)
{
    uint32_t i, acc = 0, n = 0, o = 0;
    for (i = 0; i < FM6_PACKED; i++) {
        while (n < 7u) {
            acc |= (uint32_t)d[o++] << n;
            n += 8u;
        }
        pk[i] = (uint8_t)(acc & 127u);
        acc >>= 7;
        n -= 7u;
    }
}
static void upf_pk_put(const uint8_t *pk, uint8_t *d)
{
    uint32_t i, acc = 0, n = 0, o = 0;
    memset(d, 0, UPF_PK);
    for (i = 0; i < FM6_PACKED; i++) {
        acc |= (uint32_t)(pk[i] & 127u) << n;
        n += 7u;
        while (n >= 8u) {
            d[o++] = (uint8_t)acc;
            acc >>= 8;
            n -= 8u;
        }
    }
}

static void upf_ent(upf_ent_t *e, uint32_t k, const uint8_t *pk)   /* slot k's entry: patch pk (every value into its
                                                                    * range), tagged with the record as it is now */
{
    uint8_t v[FP_SIZE + 1u], c[FM6_PACKED];
    fm6_unpack(pk, v);
    fm6_pack(v, c);
    upf_pk_put(c, e->pk);
    e->tag = upf_tag(up_rec(k));
}

#if OW_UP
/* Hyperlands (Dec 22): four of these objects (presets 1..32 the one above, storage.c), read from the flash when a sound
 * is loaded; RAM holds which copy is in charge and which presets have a patch */
#define UPF_N (UP_SLOTS / UPF_PER)
static uint32_t upf_have[UPF_N];                 /* bit k: a patch is stored for it */
#if FELUCCA_FLASH
static int8_t upf_cur[UPF_N];                    /* as up_cur */
static uint32_t upf_obj(uint32_t o) { return o ? OBJ_UPFM6B + o - 1u : OBJ_UPFM6; }
#define UPF_HDR ((uint32_t)__builtin_offsetof(upf_t, e))
#else
static upf_ent_t upf_ram[UP_SLOTS];
#endif

/* slot k's patch -> pk (128 bytes), 0 = it has one */
static int upf_get(uint32_t k, uint8_t *pk)
{
    upf_ent_t e;
    uint32_t o = k / UPF_PER, i = k % UPF_PER;
    if (k >= UP_SLOTS || !((upf_have[o] >> i) & 1u) || !upf_fm6(k))
        return 1;
#if FELUCCA_FLASH
    if (upf_cur[o] < 0 || st_read(st_sector(upf_obj(o), (uint32_t)upf_cur[o]) + ST_PAYLOAD_OFF + UPF_HDR +
                                  i * (uint32_t)sizeof e, &e, sizeof e))
        return 1;
#else
    e = upf_ram[k];
#endif
    if (e.tag != upf_tag(up_rec(k)))
        return 1;
    upf_pk_get(e.pk, pk);
    return 0;
}

#if FELUCCA_FLASH
static void upf_scan(uint32_t o)
{
    const upf_t *u = (const upf_t *)st_buf;
    st_hdr_t h;
    int c = flash_ok ? st_current(upf_obj(o), &h) : -1;
    if (c >= 0 && (h.len != sizeof *u || !upf_valid(u)))
        c = -1;
    upf_cur[o] = (int8_t)c;
    upf_have[o] = c < 0 ? 0u : u->used;
}

/* object o into st_buf (a blank one when there is none), for upf_close: the sequence and the copy to write. Its first
 * write keeps the retired bank's newest copy (see the top) */
static upf_t *upf_open(uint32_t o, uint32_t *seq, int *to)
{
    upf_t *u = (upf_t *)st_buf;
    st_hdr_t h;
    int cur, bank = -1;
    if (!o && st_current(OBJ_UPFM6, &h) < 0)
        bank = st_current(OBJ_FM6BANK, &h);
    cur = st_current(upf_obj(o), &h);
    if (cur < 0 || h.len != sizeof *u || !upf_valid(u))
        upf_blank(u);
    *seq = cur < 0 ? 1u : h.seq + 1u;
    *to = cur == 0 || (cur < 0 && bank == 0) ? 1 : 0;
    return u;
}
static int upf_close(uint32_t o, uint32_t seq, int to)   /* 0 ok, 2 flash error (the copy before stays in charge) */
{
    uint32_t used = ((const upf_t *)st_buf)->used;
    if (st_commit(upf_obj(o), sizeof(upf_t), seq, to))
        return 2;
    upf_cur[o] = (int8_t)to;
    upf_have[o] = used;
    return 0;
}
#endif

/* slot k's patch = pk, stored: 0 ok, 1 bad slot, 2 flash error, 3 no flash (host builds: RAM) */
static int upf_put(uint32_t k, const uint8_t *pk)
{
    upf_ent_t e;
    if (k >= UP_SLOTS)
        return 1;
    upf_ent(&e, k, pk);                          /* (before st_buf is in use) */
#if FELUCCA_FLASH
    {
        uint32_t seq;
        int to;
        upf_t *u;
        if (!flash_ok)
            return 2;
        u = upf_open(k / UPF_PER, &seq, &to);
        u->e[k % UPF_PER] = e;
        u->used |= 1u << (k % UPF_PER);
        return upf_close(k / UPF_PER, seq, to);
    }
#else
    upf_ram[k] = e;
    upf_have[k / UPF_PER] |= 1u << (k % UPF_PER);
    return 3;
#endif
}

#if FELUCCA_FLASH
/* the retired bank's patches (b in RAM, or 0: its copy at flash offset `at`, `used` its slots) -> presets 1..32 whose
 * stored SLOT is a B slot and have no patch yet; written when `write` or when one moved: upf_close's result */
static int upf_migrate(const fm6_bank_t *b, uint32_t at, uint32_t used, int write)
{
    uint8_t from[UPF_PER], pk[FM6_PACKED];
    uint32_t k, seq;
    int to;
    upf_t *u;
    for (k = 0; k < UPF_PER; k++) {
        const up_rec_t *r;
        int32_t s;
        from[k] = 255;
        if (!upf_fm6(k) || !upf_get(k, pk))
            continue;
        r = up_rec(k);
        s = up_value(r, r->np - 1u) - (int32_t)FM6_NFACTORY;   /* SLOT (P_E7): the record's last value */
        if (s >= 0 && s < (int32_t)FM6_BANK_N && ((used >> s) & 1u)) {
            from[k] = (uint8_t)s;
            write = 1;
        }
    }
    if (!write || !flash_ok)
        return 0;
    u = upf_open(0, &seq, &to);
    for (k = 0; k < UPF_PER; k++) {
        if (from[k] == 255u)
            continue;
        if (b)
            memcpy(pk, b->v[from[k]], FM6_PACKED);
        else if (st_read(at + (uint32_t)__builtin_offsetof(fm6_bank_t, v) + from[k] * FM6_PACKED, pk, FM6_PACKED))
            return 2;                            /* (nothing written: the next start tries again) */
        upf_ent(&u->e[k], k, pk);
        u->used |= 1u << k;
    }
    return upf_close(0, seq, to);
}
#endif

static void upf_boot(void)                       /* up_boot, after the user preset banks */
{
#if FELUCCA_FLASH
    st_hdr_t h;
    uint32_t o;
    int c;
    for (o = 0; o < UPF_N; o++)
        upf_scan(o);
    if (upf_cur[0] < 0 && flash_ok && (c = st_current(OBJ_FM6BANK, &h)) >= 0 && h.len == sizeof(fm6_bank_t) &&
        fm6_bank_valid((const fm6_bank_t *)st_buf))
        (void)upf_migrate(0, st_sector(OBJ_FM6BANK, (uint32_t)c) + ST_PAYLOAD_OFF, ((const fm6_bank_t *)st_buf)->used, 1);
#endif
}
#else
/* slot k's patch -> pk (128 bytes), 0 = it has one */
static int upf_get(uint32_t k, uint8_t *pk)
{
    if (k >= UP_SLOTS || !upf_valid(&upf) || !((upf.used >> k) & 1u) || !upf_fm6(k) ||
        upf.e[k].tag != upf_tag(up_rec(k)))
        return 1;
    upf_pk_get(upf.e[k].pk, pk);
    return 0;
}

/* slot k's patch = pk (128 bytes; every value into its range), tagged with the record as it is now. RAM only */
static void upf_set(uint32_t k, const uint8_t *pk)
{
    if (k >= UP_SLOTS)
        return;
    if (!upf_valid(&upf))
        upf_empty();
    upf_ent(&upf.e[k], k, pk);
    upf.used |= 1u << k;
}

/* the object to flash: 0 ok, 2 flash error, 3 no flash (kept in RAM). Its first write keeps the retired bank's
 * newest copy (see the top) */
static int upf_save(void)
{
#if FELUCCA_FLASH
    st_hdr_t h;
    int to = -1;
    if (!flash_ok)
        return 3;
    if (st_current(OBJ_UPFM6, &h) < 0)
        to = st_current(OBJ_FM6BANK, &h) == 0 ? 1 : 0;
    return st_save_to(OBJ_UPFM6, &upf, sizeof upf, to) ? 2 : 0;
#else
    return 3;
#endif
}

static int upf_put(uint32_t k, const uint8_t *pk)
{
    upf_set(k, pk);
    return upf_save();
}

/* the retired bank's patches -> the FM6 user presets whose stored SLOT is a B slot and have no patch yet; the count */
static uint32_t upf_migrate(const fm6_bank_t *b)
{
    uint32_t k, moved = 0;
    if (!upf_valid(&upf))
        upf_empty();
    for (k = 0; k < UP_SLOTS; k++) {
        const up_rec_t *r = up_rec(k);
        uint8_t pk[FM6_PACKED];
        int32_t s;
        if (!upf_fm6(k) || !upf_get(k, pk))
            continue;
        s = up_value(r, r->np - 1u) - (int32_t)FM6_NFACTORY;   /* SLOT (P_E7): the record's last value */
        if (s >= 0 && s < (int32_t)FM6_BANK_N && ((b->used >> s) & 1u)) {
            upf_set(k, b->v[s]);
            moved++;
        }
    }
    return moved;
}

static void upf_boot(void)                       /* up_boot, after the user preset banks */
{
#if FELUCCA_FLASH
    st_hdr_t h;
    if (flash_ok && st_load(OBJ_UPFM6, &upf, sizeof upf) == (int)sizeof upf && upf_valid(&upf))
        return;
    upf_empty();
    if (flash_ok && st_current(OBJ_FM6BANK, &h) >= 0 && h.len == sizeof(fm6_bank_t) &&
        fm6_bank_valid((const fm6_bank_t *)st_buf)) {
        upf_migrate((const fm6_bank_t *)st_buf);   /* (st_buf holds the bank until upf_save) */
        upf_save();
    }
#else
    upf_empty();
#endif
}

#endif

/* up_load: track t (its values just loaded from slot k) gets the record's patch; without one, as before 1.0.3:
 * SLOT F n that factory patch, OWN the init voice. SLOT then shows F n or OWN (fm6_adopt) */
static void upf_track_load(track_t *t, uint32_t k)
{
    uint8_t pk[FM6_PACKED], v[FP_SIZE + 1u];
    uint32_t tr = (uint32_t)(t - trk);
    if (tr >= NTRK || t->eng_req != ENGI_FM6)
        return;
    if (upf_get(k, pk)) {
        int32_t s = t->p[P_E7];
        memcpy(pk, s >= 0 && s < (int32_t)FM6_NFACTORY ? FM6_FACTORY[s] : FM6_INIT, FM6_PACKED);
    }
    fm6_unpack(pk, v);
    fm6_set_patch(tr, v);
    fm6_adopt(tr);
}

/* up_store: slot k (its record just written from track tr) gets that track's patch; upf_save's result */
static int upf_store(uint32_t k, uint32_t tr)
{
    uint8_t pk[FM6_PACKED];
    fm6_pack(fm6_patch[tr % NTRK], pk);
    return upf_put(k, pk);
}
