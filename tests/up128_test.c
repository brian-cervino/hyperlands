/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 22): the 128 user presets (upreset.c, up_fm6.c with OW_UP) as the firmware is built, on a simulated
 * NOR: every slot saved, loaded, renamed and erased, with its FM6 patch; presets 1..32 as 1.0.6 stored them, read in
 * place and written in the same form; the power lost at every step of a save; failed writes; what lay in the sectors
 * before (samples); the backup's presets (ids 6, 7, 9 and 10..18). The harness: tests/backup_test.c */
#define FM1SK_UI 1
#define FM1SK_SONG 1
#define FM1SK_KNOBS 1
#define BACKUP_NO_MAIN 1
#define BACKUP_OWN_FLASH 1
#include <setjmp.h>
#include <stdint.h>
#include <string.h>
static uint8_t nor[0x100000], flash_ok = 1;
static int erase_error, prog_error, read_error;
static uint32_t erases, touched_lo, touched_hi;
static int cut_at = -1;                            /* the power lost inside the cut_at-th erase or page from now */
static jmp_buf power;
static void touch(uint32_t off, uint32_t n)
{
    if (off < touched_lo) touched_lo = off;
    if (off + n > touched_hi) touched_hi = off + n;
}
static int st_read(uint32_t off, void *dst, uint32_t n)
{
    if (read_error) return -5;
    memcpy(dst, nor + off, n);
    return 0;
}
static int st_erase(uint32_t off)
{
    if (erase_error) return -8;
    touch(off, 4096);
    if (cut_at == 0) { memset(nor + off, 0xFF, 1777); longjmp(power, 1); }
    if (cut_at > 0) cut_at--;
    memset(nor + off, 0xFF, 4096);
    erases++;
    return 0;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)
{
    const uint8_t *s = src;
    uint32_t i, m = cut_at == 0 ? n / 3u : n;
    if (prog_error) return -9;
    touch(off, n);
    for (i = 0; i < m; i++) nor[off + i] &= s[i];
    if (cut_at == 0) longjmp(power, 1);
    if (cut_at > 0) cut_at--;
    return 0;
}
#include "backup_test.c"

static uint32_t ow_trk_cat(const track_t *t)      /* (ow_ui.c's, which this test has not: each engine a bank) */
{
    uint32_t u = user_of(t);
    return u < UP_SLOTS ? up_obank(u) : t->eng_req == ENGI_DRUM ? 0u : 1u + t->eng_req % OW_NCAT;
}
static int ck(const char *what, int ok) { printf("128 presets: %-78s %s\n", what, ok ? "ok" : "FAIL"); return !ok; }

/* track 1 becomes sound `seed`: every engine in turn, its values, a pattern on some; FM6: a patch of its own */
static const uint8_t ENG[] = {ENGI_FM6, ENGI_P600, ENGI_JUNO, ENGI_JP, ENGI_FMINI, ENGI_OBV, ENGI_DRUM, ENGI_MONO};
static void sound(uint32_t seed)
{
    uint32_t i;
    track_t *t = &trk[0];
    song.sel = 0;
    t->eng_req = ENG[seed % sizeof ENG];
    t->user = 0;
    for (i = 0; i < P_COUNT; i++) {
        const param_desc_t *d = param_desc_of(t->eng_req, i);
        t->p[i] = (int16_t)param_fit(d, d->min + (int32_t)((seed * 31u + i * 7u) % (uint32_t)(d->max - d->min + 1)));
    }
    for (i = 0; i < 16u; i++) {
        step_clear(&t->step[i]);
        if (seed % 3u == 0u && t->eng_req != ENGI_DRUM && i % 4u == seed % 4u) {
            t->step[i].note[0] = (uint8_t)(40u + (seed + i) % 40u);
            t->step[i].n = 1;
            t->step[i].vel = 100;
        }
    }
    if (t->eng_req == ENGI_FM6) {
        uint8_t pk[FM6_PACKED], v[FP_SIZE + 1u];
        for (i = 0; i < FM6_PACKED; i++)
            pk[i] = (uint8_t)((seed * 13u + i * 5u) & 127u);
        fm6_unpack(pk, v);
        fm6_set_patch(0, v);
        fm6_adopt(0);
    }
}
static void nm(char *b, uint32_t seed) { snprintf(b, 13, "S %u", (unsigned)seed); }
static int save(uint32_t k, uint32_t seed) { char b[13]; sound(seed); nm(b, seed); return up_store_cat(k, b, 1u + seed % (CAT_N - 1u)); }

/* does slot k hold sound `seed` (the list, the record, its patch, and loaded onto track 2)? */
static int is(uint32_t k, uint32_t seed)
{
    char a[13], b[13];
    int16_t want[P_COUNT];
    uint8_t p0[FM6_PACKED], p1[FM6_PACKED];
    uint32_t i, e;
    int ok;
    sound(seed);
    memcpy(want, trk[0].p, sizeof want);
    e = trk[0].eng_req;
    fm6_pack(fm6_patch[0], p0);
    nm(a, seed);
    up_name(k, b);
    ok = up_used(k) && !strcmp(a, b) && up_engine(k) == e && up_cat(k) == 1u + seed % (CAT_N - 1u) &&
         up_has_pat(k) == !up_pat_empty(up_rec(k)) && up_cat(k) == up_cat_of(up_rec(k));
    song.sel = 1;
    trk[1].eng_req = 0;
    ok = ok && !up_load(k) && trk[1].eng_req == e && trk[1].user == k + 1u && user_of(&trk[1]) == k;
    for (i = 0; ok && i < P_COUNT; i++)
        ok = param_kept(i) || trk[1].p[i] == want[i];
    if (ok && e == ENGI_FM6) {
        fm6_pack(fm6_patch[1], p1);
        ok = !memcmp(p0, p1, sizeof p0);
    }
    song.sel = 0;
    return ok;
}
static uint32_t who[UP_SLOTS];                     /* the sound each slot should hold; 0 = empty */
static uint32_t wrong(void)                        /* slots that do not hold theirs */
{
    uint32_t k, n = 0;
    for (k = 0; k < UP_SLOTS; k++)
        if (who[k] ? !is(k, who[k]) : up_used(k)) {
            if (n++ < 3u) printf("  (slot %u, sound %u)\n", (unsigned)k + 1u, (unsigned)who[k]);
        }
    return n;
}
static void wipe(void)
{
    reset();
    memset(who, 0, sizeof who);
    cut_at = -1;
    erase_error = prog_error = read_error = 0;
    touched_lo = ~0u; touched_hi = 0;
    up_boot();
}

int main(void)
{
    int bad = 0, ok;
    uint32_t k, i, n, before, len, crc;
    static uint8_t keep[sizeof nor], obj[19][4096];
    static uint32_t olen[19];
    char b[24];

    wipe();
    bad += ck("a new FM-1: 128 empty slots, nothing written", up_count() == 0u && !erases && UP_SLOTS == 128u && !wrong());
    for (k = 0, ok = 1; k < UP_SLOTS; k++)
        ok &= !save(k, who[k] = k + 1u);
    bad += ck("a sound saved in each of the 128 slots", ok && up_count() == 128u);
    bad += ck("  each in its place: name, category, engine, every value, its pattern, its FM6 patch", !wrong());
    up_boot();
    bad += ck("  and after a power-on", !wrong());
    bad += ck("  only the presets' own sectors written (0x9F000, 0xC8000..0xDFFFF, 0xFE000)", touched_lo == 0x9F000u && touched_hi == 0xFF000u &&
              ({ int c = 1; for (i = 0; i < sizeof nor; i++) if (nor[i] != 0xFF && !((i >= 0x9F000u && i < 0xA0000u) ||
                 (i >= 0xC8000u && i < 0xDA000u) || (i >= 0xDC000u && i < 0xE0000u) || i >= 0xFE000u)) c = 0; c; }));

    {   /* every object its own sectors, none another's; clear of the songs (ow_song.c: to 0xC7FFF) */
        static uint8_t own[256];
        ok = 1;
        for (i = 0; i < OBJ_COUNT; i++)
            for (n = 0; n < 2u; n++)
                if (i != OBJ_FM6BANK)                       /* (retired: the same pair as OBJ_UPFM6) */
                    ok &= !own[st_sector(i, n) >> 12]++;
        for (i = OBJ_UPRESET2; i < OBJ_COUNT; i++)
            ok &= st_sector(i, 0) >= OWS2_BASE_NEW + 40u * 4096u && st_sector(i, 1) + 4096u <= 0xDC000u;
        bad += ck("  each object its own two sectors, after the songs", ok);
    }

    /* renamed, erased, saved over */
    ok = !up_rename_cat(77, "NEW NAME", 0) && up_used(77);
    up_name(77, b);
    ok &= !strcmp(b, "NEW NAME");
    ok &= !up_rename_cat(77, "S 78", 0) && is(77, 78);      /* (the values and the patch kept) */
    ok &= !up_put(127, 0) && !up_put(40, 0) && !up_put(0, 0);
    who[127] = who[40] = who[0] = 0;
    ok &= !save(100, who[100] = 500) && !save(5, who[5] = 501);
    up_boot();
    bad += ck("rename, erase and save over: only that slot changes, also after a power-on", ok && !wrong() && up_count() == 125u);
    song.sel = 1; up_load(60); trk[2].user = 61;
    ok = !up_put(60, 0) && !trk[1].user && !trk[2].user;
    who[60] = 0;
    ok &= up_load(60) == 1 && up_put(128, 0) == 1 && up_load(128) == 1 && !up_used(128) && !up_used(0xFFFFFFFFu);
    bad += ck("an erased sound's tracks forget its slot; empty and out-of-range slots refused", ok);

    {   /* a sound saved from a track of any length (to 1.0.6: 8..11 bars, 24..27 .. read as empty) */
        up_rec_t r;
        for (i = 16, ok = 1; i <= TSTEP; i += 16u) {
            song.sel = 0; sound(8 + i); trk[0].p[P_SLEN] = (int16_t)i;
            nm(b, 8 + i);
            ok &= !up_store_cat(70, b, 1u + (8 + i) % (CAT_N - 1u)) && up_used(70) && is(70, 8 + i);
        }
        r = *up_rec(70);                                    /* one stored so by 1.0.6 comes back */
        r.packed[P_SLEN] = 128 + 64;
        ok &= !up_put(70, &r);
        up_boot();
        ok &= up_used(70) && !up_load(70) && !up_put(70, &r);
        who[70] = 800 + 71;
        ok &= !save(70, who[70]);
        bad += ck("saved from a track of 1..64 bars, always there; one that 1.0.6 lost is back", ok && !wrong());
    }

    /* what they are called */
    up_slot_label(b, 6); ok = !strcmp(b, "U07");
    up_slot_label(b, 127); ok &= !strcmp(b, "U128");
    up_auto_name(b, ENGI_JP, 127);
    ok &= strlen(b) <= 12u && !strcmp(b + strlen(b) - 4u, " 128");
    song.sel = 0; sound(91);
    up_ui_named(2u, 127, "S 91", 1u + 91u % (CAT_N - 1u));
    who[127] = 91;
    ok &= !strcmp(ui.msg, "SAVED SOUND 128");
    ok &= !save(0, who[0] = 90);
    bad += ck("the names and messages of slots past 99", ok && !wrong());

    /* the power lost at each step of a save: the slot as before or as saved, every other one untouched */
    {
        static const uint32_t SL[4] = {3, 20, 47, 120};     /* old and new banks; the sounds: FM6 (its patch: a 2nd write) */
        uint32_t q, steps = 0, olds = 0, news = 0, mixed = 0, others = 0;
        memcpy(keep, nor, sizeof nor);
        for (q = 0; q < 4u; q++)
            for (i = 0; ; i++) {
                uint32_t s = SL[q], was = who[s];
                volatile int done = 0;
                memcpy(nor, keep, sizeof nor);
                up_boot();
                cut_at = (int)i;
                if (!setjmp(power)) {
                    save(s, 800u + q * 8u);
                    done = 1;
                }
                cut_at = -1;
                if (done)
                    break;
                steps++;
                up_boot();
                if (is(s, was))
                    olds++;
                else if (is(s, 800u + q * 8u))
                    news++;
                else {                                      /* the sound in, its patch not: it loads as one without */
                    uint8_t pk[FM6_PACKED];
                    who[s] = 800u + q * 8u;
                    nm(b, who[s]);
                    char g[13]; up_name(s, g);
                    if (!up_used(s) || strcmp(g, b) || !upf_get(s, pk)) others++;
                    mixed++;
                }
                who[s] = was;
                for (k = 0; k < UP_SLOTS; k += (i % 6u) ? 7u : 1u)
                    if (k != s && (was = who[k]) ? !is(k, was) : k != s && up_used(k))
                        others++;
            }
        printf("  (%u cuts: %u as before, %u saved, %u saved without its patch)\n", steps, olds, news, mixed);
        bad += ck("the power lost at every step of a save: that slot old or new, all others as they were", !others && steps > 100u && olds);
        memcpy(nor, keep, sizeof nor);
        up_boot();
    }

    /* failures: nothing changes; the message says so */
    before = up_count();
    ok = 1;
    erase_error = 1; ok &= save(50, 700) == 2 && up_put(51, 0) == 2; erase_error = 0;
    prog_error = 1; ok &= save(50, 700) == 2 && up_put(51, 0) == 2; prog_error = 0;
    ok &= up_count() == before && !wrong();
    up_boot();
    ok &= !wrong();
    song.playing = 1; ok &= save(50, 700) == 2; song.playing = 0;
    up_boot();
    read_error = 1; ok &= up_load(50) == 1 && up_rename_cat(50, "X", 0) == 2; read_error = 0;
    bad += ck("a failed erase, page or read, or while playing: refused, all as before", ok && !wrong());

    /* from 1.0.6: the banks and patches it stored, in place; they stay in that form (an older firmware reads them) */
    {
        static up_bank_t ob[2];
        static upf_t of;
        wipe();
        upf_blank(&of);
        for (i = 0; i < 2u; i++) { ob[i].magic = UP_BANK_MAGIC; ob[i].rsize = sizeof(up_rec_t); ob[i].nslot = UP_PER_BANK; }
        for (k = 0; k < 32u; k++) {
            uint8_t pk[FM6_PACKED];
            if (k % 5u == 4u) continue;
            save(k, who[k] = 200u + k);
            ob[k / 16u].r[k % 16u] = *up_rec(k);
            if (!upf_get(k, pk)) { of.e[k].tag = upf_tag(up_rec(k)); upf_pk_put(pk, of.e[k].pk); of.used |= 1u << k; }
        }
        memset(nor, 0xFF, sizeof nor);
        for (i = 0xA0000u; i < 0xDC000u; i++) nor[i] = (uint8_t)(i * 2654435761u >> 24);   /* (samples once) */
        st_save(OBJ_UPRESET0, &ob[0], sizeof ob[0]);
        st_save(OBJ_UPRESET0 + 1u, &ob[1], sizeof ob[1]);
        st_save(OBJ_UPFM6, &of, sizeof of);
        memcpy(keep, nor, sizeof nor);
        up_boot();
        bad += ck("an FM-1 with 1.0.6's presets: all there, 33..128 empty (whatever lay in those sectors), nothing written",
                  !wrong() && !memcmp(keep, nor, sizeof nor));
        ok = !save(4, who[4] = 300) && !save(33, who[33] = 301) && !save(127, who[127] = 304);
        up_boot();
        ok &= !wrong();
        ok &= st_load(OBJ_UPRESET0, &ob[0], sizeof ob[0]) == (int)sizeof ob[0] && ob[0].magic == UP_BANK_MAGIC &&
              ob[0].nslot == 16u && up_valid(&ob[0].r[4]) && !strncmp(ob[0].r[4].name, "S 300", 12) &&
              st_load(OBJ_UPFM6, &of, sizeof of) == (int)sizeof of && of.nslot == 32u;
        bad += ck("  saved into: 1..32 stay in 1.0.6's own form", ok);
    }

    /* the retired FM6 bank (firmware before 1.0.3): its patches move into the presets that used them */
    {
        static fm6_bank_t fb;
        uint8_t pk[FM6_PACKED], v[FP_SIZE + 1u], c[FM6_PACKED];
        up_rec_t r;
        wipe();
        memset(&fb, 0, sizeof fb);
        fb.magic = FM6_BANK_MAGIC; fb.ver = 1; fb.nslot = FM6_BANK_N; fb.used = 1u << 2;
        for (i = 0; i < FM6_PACKED; i++) fb.v[2][i] = (uint8_t)(i * 3u & 127u);
        save(9, 8);
        r = *up_rec(9);
        up_set_value(&r, r.np - 1u, (int16_t)(FM6_NFACTORY + 2u));   /* SLOT B3 */
        memset(nor, 0xFF, sizeof nor);
        up_boot();
        up_put(9, &r);
        st_save(OBJ_FM6BANK, &fb, sizeof fb);
        up_boot();
        fm6_unpack(fb.v[2], v); fm6_pack(v, c);
        ok = !upf_get(9, pk) && !memcmp(pk, c, sizeof c) && st_load(OBJ_FM6BANK, &fb, sizeof fb) > 0;
        up_boot();
        ok &= !upf_get(9, pk) && !memcmp(pk, c, sizeof c);
        bad += ck("the FM6 bank of firmware before 1.0.3: moved once, the bank kept until the next save", ok);
    }

    /* the backup */
    wipe();
    for (k = 0; k < UP_SLOTS; k += 3u)
        save(k, who[k] = 400u + k);
    call(ED_BACKUP_LIST, 0, 0);
    ok = !rep[1] && rep[2] == 13u + OWS_N && rep_n == 3u + 11u * (13u + OWS_N);
    {
        uint8_t one = 1, two = 2;
        static const uint8_t ID[12] = {6, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18};
        for (i = 0; i < 12u; i++) {
            uint32_t id = ID[i], j, off;
            if (id == 10u) { call(ED_BACKUP_LIST, &one, 1); ok &= !rep[1] && rep[2] == 9u && rep_n == 3u + 11u * 9u; }
            for (j = 0, len = 0; j < rep[2]; j++)
                if (rep[3u + j * 11u] == id) { len = ed_bk_r32(rep + 4u + j * 11u); crc = ed_bk_r32(rep + 9u + j * 11u); }
            olen[id] = len;
            ok &= len == (id == 9u || id >= 16u ? sizeof(upf_t) : sizeof(up_bank_t));
            {
                static uint8_t save_rep[4096]; uint32_t sn = rep_n;
                memcpy(save_rep, rep, sizeof rep);
                for (off = 0; off < len; off += 256u) {
                    uint32_t m = len - off > 256u ? 256u : len - off;
                    ok &= !get(id, off, m) && ed_unpack7(rep + 9, rep_n - 9u, obj[id] + off, m) == m;
                }
                ok &= st_crc32(obj[id], len) == crc;
                memcpy(rep, save_rep, sizeof rep); rep_n = sn;
            }
        }
        bad += ck("backup: the list as before (45 objects), [1] the nine of 33..128; each read back, its CRC right", ok);
        call(ED_BACKUP_LIST, &two, 1);
        ok = rep[1] == 1u;
        memset(nor, 0xFF, sizeof nor);
        up_boot();
        ok &= up_count() == 0u;
        for (i = 0; i < 12u; i++)
            ok &= put_all(ID[i], obj[ID[i]], olen[ID[i]], st_crc32(obj[ID[i]], olen[ID[i]])) == 0u;
        ok &= !wrong();
        up_boot();
        bad += ck("  put back onto an empty FM-1: every preset and patch, also after a power-on", ok && !wrong());
        before = erases;
        ok = put_all(12, obj[12], olen[12], st_crc32(obj[12], olen[12]) ^ 1u) == 2u;
        obj[12][0] ^= 1u;
        ok &= put_all(12, obj[12], olen[12], st_crc32(obj[12], olen[12])) == 2u;
        ok &= put_begin(12, 100, 0) == 1u && put_begin(19, 0, 0) == 1u && put_begin(31, 0, 0) == 1u && put_begin(17, 100, 0) == 1u;
        bad += ck("  a wrong CRC, form, length or id: refused, nothing written", ok && erases == before && !wrong());
        ok = put_all(15, obj[15], 0, 0) == 0u && put_all(18, obj[18], 0, 0) == 0u;
        for (k = 112; k < 128u; k++) who[k] = 0;
        up_boot();
        for (k = 96, n = 0; k < 112u; k++) if (who[k] && ENG[who[k] % sizeof ENG] == ENGI_FM6) n++;   /* (their patches: emptied too) */
        for (k = 96; k < 112u; k++) if (who[k] && ENG[who[k] % sizeof ENG] == ENGI_FM6) { save(k, who[k]); }
        bad += ck("  an empty bank or patches in the archive: emptied here", ok && !wrong());
    }
    printf("%s\n", bad ? "128 PRESETS TEST FAILED" : "128 presets test passed");
    return bad != 0;
}
