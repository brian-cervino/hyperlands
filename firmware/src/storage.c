/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Persistent storage on the SPI NOR.
 *
 * Every object has an A/B sector pair. A save goes to the copy that is not
 * the current one: erase the sector, program the payload pages (from offset
 * 256), then the 32-byte header at offset 0 LAST. The header is the commit
 * record (magic, seq, length, payload CRC, header CRC); on load the valid
 * copy with the newest seq wins (including wrap), so a write torn at any point leaves the
 * previous copy in charge.
 *
 * Flash access goes through three hooks (also used by the host test):
 *   st_read(off, dst, n)   st_erase(off)   st_prog(off, src, n)
 */
#ifndef OWN_IS_HL
#define OWN_IS_HL 1                            /* (tests/storage_test.c: this file alone, without core.h) */
#endif
#include "store_map.h"                          /* where each object goes, per board */
#define ST_MAGIC 0x554C4546u                   /* "FELU" */
#define ST_SECTOR 4096u
#define ST_PAYLOAD_OFF 256u
#define ST_PAYLOAD_MAX (ST_SECTOR - ST_PAYLOAD_OFF)

/* flash map (FL_DATA 0x97000..0xDFFFF, FL_GLOB 0xFC000.., FL_AUTO 0xE5000..0xE6FFF, FL_VBANK 0xE7000): settings 0xFC000, projects
 * 0x97000..0x9EFFF, user sample slots 0xA0000..0xDBFFF (eng_sample.c), user preset banks 0xDC000..0xDFFFF (upreset.c),
 * the user presets' FM6 patches (up_fm6.c, since 1.0.3): copy A 0x9F000, copy B 0xFE000; the autosave (project.c,
 * 1.2): A 0xE5000, B 0xE6000, above the OTA staging (0xE0000..0xE4FFF), in the margin the stock firmware's own update
 * stages into (only ever while the stock firmware runs: a later Felucca finds no valid copy and starts as without one).
 * Those two sectors held the FM6 patch bank of 1.0..1.0.2 (OBJ_FM6BANK, retired): both objects use the same pair,
 * told apart by the commit record's type. The bank is only read, once, to move its patches into the user presets
 * (up_fm6.c upf_boot); the first write of the new object goes to the sector that does not hold the bank's newest
 * copy (st_save_to), so a power cut never loses both.
 * Hyperlands (Dec 22): user presets 33..128 (OBJ_UPRESET2.., six more banks) 0xC8000..0xD3FFF and their FM6 patches
 * (OBJ_UPFM6B.., three more objects) 0xD4000..0xD9FFF, in what was the third user sample slot: presets 1..32 stay where
 * they are, in the same form, so nothing is moved and older firmware still reads them. 0xDA000..0xDBFFF: free in
 * Hyperlands; another firmware's autosave (owner.c).
 * The FM6 voice bank (1.4.1, fm6_vbank.c): 0xE7000, the sector above the autosave, with a commit record of the same
 * kind (type OBJ_FM6VB, not an st_load object); a new bank is first staged in the autosave's older copy (fm6_vbank.c). */
enum { OBJ_SETTINGS, OBJ_PROJECT0, OBJ_UPRESET0 = OBJ_PROJECT0 + 4, OBJ_FM6BANK = OBJ_UPRESET0 + 2, OBJ_UPFM6,
       OBJ_AUTOSAVE,
#if OW_UP
       OBJ_UPRESET2, OBJ_UPFM6B = OBJ_UPRESET2 + 6,    /* (Hyperlands: the presets from 33 on, their FM6 patches) */
       OBJ_COUNT = OBJ_UPFM6B + 3 };
_Static_assert(OBJ_COUNT <= 32, "storage objects: below OBJ_FM6VB");
#else
       OBJ_COUNT };
#endif
#define OBJ_FM6VB 32u                          /* the voice bank's commit records (fm6_vbank.c; >= OBJ_COUNT: st_load
                                                * never takes one, no object here takes its sectors) */

/* (owner.c) another firmware's songs or sounds (OWN_MUSIC) or last session (OWN_SESSION) lie where ours would
 * go: nothing is written there until the musician says so. Every write of music asks this, whatever called it */
#define OWN_MUSIC 1u
#define OWN_SESSION 2u
#if STYLE_GUARD && FELUCCA_FLASH
static uint8_t own_bits;
#define own_held(what) ((own_bits & (what)) != 0u)
#else
#define own_held(what) 0
#endif

/* (the SMK-37, owner.c) whose the store is: 0 ours; 1 another firmware's, or not known yet: nothing in it is read or
 * written; 2 ours, with the maker's firmware's music written into it since: read, not written */
#if BOARD_SMK37 && FELUCCA_FLASH
static uint8_t own_away = 1;
#define ST_BLIND (own_away == 1u)
#else
#define ST_BLIND 0
#endif

typedef struct {
    uint32_t magic;
    uint16_t type, slot;
    uint32_t seq, len, crc, rsv[2];
    uint32_t hcrc;
} st_hdr_t;
_Static_assert(sizeof(st_hdr_t) == 32u, "storage commit record layout");

static int st_read(uint32_t off, void *dst, uint32_t n);
static int st_erase(uint32_t off);
static int st_prog(uint32_t off, const void *src, uint32_t n);

static uint32_t st_crc32_add(uint32_t c, const void *p, uint32_t n)   /* zlib CRC-32, 4 bits per step; running:
                                                                         * from 0xFFFFFFFF, the CRC is ~c */
{
    static const uint32_t T[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    const uint8_t *b = p;
    while (n--) {
        c ^= *b++;
        c = (c >> 4) ^ T[c & 15u];
        c = (c >> 4) ^ T[c & 15u];
    }
    return c;
}
static uint32_t st_crc32(const void *p, uint32_t n) { return ~st_crc32_add(0xFFFFFFFFu, p, n); }

static uint32_t st_sector(uint32_t obj, uint32_t copy)  /* flash offset of copy A (0) / B (1) */
{
    if (obj == OBJ_SETTINGS)
        return SM_SETTINGS(copy);
    if (obj == OBJ_FM6BANK || obj == OBJ_UPFM6)          /* (the same pair: see the flash map) */
        return SM_UPFM6(copy);
    if (obj == OBJ_AUTOSAVE)
        return (OWN_IS_HL ? SM_AUTO_HL : SM_AUTO) + copy * ST_SECTOR;   /* (Hyperlands' last session stays
                                                                         * while another firmware is on the FM-1) */
#if OW_UP
    if (obj >= OBJ_UPRESET2)                             /* (six banks, then three objects of patches) */
#if BOARD_SMK37
        return SM_UPRESET(obj - OBJ_UPRESET2, copy);
#else
        return SM_UPRESET2 + (obj - OBJ_UPRESET2) * 2u * ST_SECTOR + copy * ST_SECTOR;
#endif
#endif
    if (obj >= OBJ_UPRESET0)
        return SM_UPRESET0 + (obj - OBJ_UPRESET0) * 2u * ST_SECTOR + copy * ST_SECTOR;
#if BOARD_SMK37
    return 0;                                            /* (no projects of Felucca's on the SMK-37: ST_OK refuses it) */
#else
    return SM_PROJECTS + (obj - OBJ_PROJECT0) * 2u * ST_SECTOR + copy * ST_SECTOR;
#endif
}

static uint8_t st_buf[ST_PAYLOAD_MAX] __attribute__((aligned(4), section(".pool")));   /* (main loop only) */
#if BOARD_SMK37
_Static_assert(sizeof st_buf >= FM1_PADLED_FRAME, "the pads' lights fit");
static uint8_t *st_scratch(void) { return st_buf; }      /* (smk_panel.c; owner.c) */
#endif

static int st_head(uint32_t obj, uint32_t copy, st_hdr_t *h)   /* commit record valid: 0 */
{
    if (obj >= OBJ_COUNT || copy > 1u || ST_BLIND)
        return -1;
    if (st_read(st_sector(obj, copy), h, sizeof *h))
        return -1;
    if (h->magic != ST_MAGIC || h->type != obj || h->slot != copy || h->len > ST_PAYLOAD_MAX ||
        h->hcrc != st_crc32(h, sizeof *h - 4u))
        return -1;
    return 0;
}

static int st_body(uint32_t obj, uint32_t copy, const st_hdr_t *h)   /* payload -> st_buf, CRC ok: 0 */
{
    if (st_read(st_sector(obj, copy) + ST_PAYLOAD_OFF, st_buf, h->len) || st_crc32(st_buf, h->len) != h->crc)
        return -1;
    return 0;
}

/* the current copy: the newest valid sequence (A on a tie), -1 when
 * neither is valid. Headers first, so only the winner's payload is read (it
 * is left in st_buf); *h gets its header. */
static int st_current(uint32_t obj, st_hdr_t *h)
{
    st_hdr_t a, b;
    int va = st_head(obj, 0, &a) == 0, vb = st_head(obj, 1, &b) == 0;
    if (vb && (!va || (b.seq != a.seq && b.seq - a.seq < 0x80000000u))) {
        if (st_body(obj, 1, &b) == 0) {
            *h = b;
            return 1;
        }
        vb = 0;
    }
    if (va && st_body(obj, 0, &a) == 0) {
        *h = a;
        return 0;
    }
    if (vb && st_body(obj, 1, &b) == 0) {
        *h = b;
        return 1;
    }
    return -1;
}

/* load the whole object into dst; returns its length, or -1 if it does not fit */
static int st_load(uint32_t obj, void *dst, uint32_t max)
{
    uint32_t i;
    st_hdr_t h;
    if (obj >= OBJ_COUNT || st_current(obj, &h) < 0 || h.len > max)
        return -1;
    for (i = 0; i < h.len; i++)
        ((uint8_t *)dst)[i] = st_buf[i];
    return (int)h.len;
}

#if BOARD_SMK37
/* the payload in st_buf would put what reads as an update record at 0xF00 of its sector (base): "AT" at bytes 6..7 and the
 * CRC-16 over bytes 2..79 at 0. The update loader clears such records below 0xC0000, which would damage the object: about
 * one save in four thousand million, and that one is refused */
static int st_like_record(uint32_t base, uint32_t len)
{
    const uint32_t at = SM_REC_AT - ST_PAYLOAD_OFF;
    uint32_t i, k, c = 0;
    uint8_t r[80];
    if (base < SM_REC_LO || base >= SM_REC_HI || len <= at)
        return 0;
    for (i = 0; i < sizeof r; i++)
        r[i] = at + i < len ? st_buf[at + i] : 0xFFu;
    if (r[6] != 'A' || r[7] != 'T')
        return 0;
    for (i = 2; i < sizeof r; i++) {
        c ^= (uint32_t)r[i] << 8;
        for (k = 0; k < 8u; k++)
            c = (c & 0x8000u ? (c << 1) ^ 0x1021u : c << 1) & 0xFFFFu;
    }
    return c == (r[0] | (uint32_t)r[1] << 8);
}
#endif

/* st_buf's first len bytes -> copy `to` of obj, sequence seq (Hyperlands, Dec 22: on its own, so that one user preset
 * is changed inside its bank in st_buf: upreset.c up_put) */
static int st_commit(uint32_t obj, uint32_t len, uint32_t seq, int to)
{
    uint32_t base = st_sector(obj, (uint32_t)to), off;
    int rc;
    st_hdr_t h;
    if (obj != OBJ_SETTINGS && own_held(obj == OBJ_AUTOSAVE ? OWN_SESSION : OWN_MUSIC))
        return -10;
#if BOARD_SMK37
    if (own_away)
        return -10;
    if (st_like_record(base, len))
        return -11;
#endif
    if ((rc = st_erase(base)) != 0)
        return rc;
    for (off = 0; off < len; off += 256u) {
        uint32_t n = len - off > 256u ? 256u : len - off;
        if ((rc = st_prog(base + ST_PAYLOAD_OFF + off, st_buf + off, n)) != 0)
            return rc;
    }
    h.magic = ST_MAGIC;
    h.type = (uint16_t)obj;
    h.slot = (uint16_t)to;
    h.seq = seq;
    h.len = len;
    h.crc = st_crc32(st_buf, len);
    h.rsv[0] = h.rsv[1] = 0xFFFFFFFFu;
    h.hcrc = st_crc32(&h, sizeof h - 4u);
    if ((rc = st_prog(base, &h, sizeof h)) != 0)       /* the commit record, last */
        return rc;
    {   /* read back: a write-protected or failing part must not report SAVED */
        st_hdr_t chk;
        uint32_t c = (uint32_t)to;
        if (st_head(obj, c, &chk) || memcmp(&chk, &h, sizeof h) || st_body(obj, c, &chk))
            return -7;
    }
    return 0;
}

/* save into copy `to` (0 A, 1 B; -1: the one that is not the current copy, as st_save) */
static int st_save_to(uint32_t obj, const void *src, uint32_t len, int to)
{
    uint32_t seq, off;
    int cur;
    st_hdr_t h;
    if (obj >= OBJ_COUNT || len > ST_PAYLOAD_MAX || to > 1)
        return -1;
    cur = st_current(obj, &h);
    seq = cur < 0 ? 0u : h.seq;
    if (to < 0)
        to = cur == 0 ? 1 : 0;                        /* write the other copy */
    for (off = 0; off < len; off++)
        st_buf[off] = ((const uint8_t *)src)[off];    /* the driver wants RAM sources */
    return st_commit(obj, len, seq + 1u, to);
}

static int st_save(uint32_t obj, const void *src, uint32_t len) { return st_save_to(obj, src, len, -1); }
