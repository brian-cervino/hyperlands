/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 16): the songs in the full backup (editor_backup.c ids 40..71, FM1SK_SONG): LIST names every slot
 * with its record's length and CRC, GET reads a song back byte for byte across its chunks, PUT writes one into a slot
 * (CRC and magic checked first, nothing written on a bad one), and the song loads. The harness: tests/backup_test.c */
#define FM1SK_SONG 1
#define BACKUP_NO_MAIN 1
#include "backup_test.c"

static uint8_t got[OWS_MAX], want[OWS_MAX];
static uint32_t get_song(uint32_t id, uint32_t len)   /* GET the whole object -> got: 0 ok */
{
    uint32_t off;
    for (off = 0; off < len; off += 256u) {
        uint32_t n = len - off > 256u ? 256u : len - off;
        if (get(id, off, n) || ed_unpack7(rep + 9, rep_n - 9u, got + off, n) != n)
            return 1;
    }
    return 0;
}
int main(void)
{
    int bad = 0, ok;
    uint32_t len = 0, crc = 0, n, i;
    reset();
    for (i = 0; i < 64u * 16u * NTRK; i++)               /* a busy 64-bar song: several chunks */
        trk[i % NTRK].step[i / NTRK] = (step_t){{(uint8_t)(40 + (i * 7u) % 40)}, 1, ST_NOTE, 0, (uint8_t)(30 + (i * 13u) % 90), 0, 0};
    for (i = 0; i < NTRK; i++) trk[i].p[P_SLEN] = TSTEP;
    {
        int r1 = song_save_as(4u, "BIG"), r2 = song_save_as(9u, "TWO");
        ok = !r1 && !r2;
        call(ED_BACKUP_LIST, 0, 0);
        if (!ok || rep[1] || rep[2] != 13u + OWS_N) printf("  (save %d %d, list rc %u n %u, base %x)\n", r1, r2, rep[1], rep[2], ows2_base);
    }
    ok &= !rep[1] && rep[2] == 13u + OWS_N;
    bad += check("LIST: 13 objects and the 32 song slots (ids 40..71)", ok);

    n = ows2_get(4u, want);
    ok = !list(40u + 4u, &len, &crc) && len == n && ows2.s[4].n > 1u && crc == st_crc32(want, n);
    if (!ok) printf("  (len %u n %u chunks %u)\n", len, n, ows2.s[4].n);
    ok &= !list(40u + 0u, &len, &crc) && !len;           /* (an empty slot) */
    bad += check("LIST: a song's length and CRC, an empty slot 0", ok);

    list(40u + 4u, &len, &crc);
    ok = !get_song(40u + 4u, len) && !memcmp(got, want, len) && st_crc32(got, len) == crc;
    bad += check("GET: a song read back byte for byte across its chunks", ok);

    ok = put_all(40u + 20u, got, len, crc ^ 1u) == 2u && !song_used(20u);   /* (a wrong CRC: nothing written) */
    memcpy(want, got, len);
    want[0] ^= 1u;
    ok &= put_all(40u + 20u, want, len, st_crc32(want, len)) == 2u && !song_used(20u);   /* (not a song) */
    ok &= put_all(40u + 20u, got, len, crc) == 0u && song_used(20u) && ows2_get(20u, want) == len && !memcmp(want, got, len);
    {
        char nm[PROJ_NAME_LEN + 1];
        ok &= song_name(20u, nm) && !strcmp(nm, "BIG");
    }
    ok &= !ow_bk_hold;                                   /* (the screen drawn again) */
    bad += check("PUT: CRC and magic checked first; a song written into U21, named, loadable", ok);

    ok = put_all(40u + 9u, got, 0u, 0u) == 0u && song_used(9u);   /* (empty in the archive: the slot left as it is) */
    ok &= put_begin(40u + 30u, len, crc) == 0u && ow_bk_hold && put_end(40u + 30u, 3u) == 0u && !ow_bk_hold && !song_used(30u);
    bad += check("PUT: an empty song leaves the slot; an abort writes nothing and lets the screen go", ok);

    song_load(20u);
    ok = trk[0].step[0].time == ST_NOTE && trk[0].step[0].note[0] == 40u && trk[1].step[1021].time == ST_NOTE && trk[3].step[1023].note[0] == (uint8_t)(40 + (4095u * 7u) % 40);
    bad += check("the restored song loads: its steps", ok);

    /* (Dec 18, setlists) DELETE [4, id]: the slot reads empty (LIST 0, no name, no load), a song written there again
     * comes back; after a power cycle (the index rebuilt from the flash) the deleted song stays gone */
    ok = put_end(40u + 20u, 4u) == 0u && !song_used(20u) && !list(40u + 20u, &len, &crc) && !len;
    {
        char nm[PROJ_NAME_LEN + 1];
        ok &= !song_name(20u, nm) && put_end(40u + 20u, 4u) == 0u;   /* (twice: still fine) */
    }
    ows2_scan();
    ok &= !song_used(20u) && song_used(4u) && song_used(9u);
    for (i = 0; i < 12u; i++)                            /* (sectors collected under it: the old copy never back) */
        ok &= !song_save_as(5u + i % 3u, "FILL");
    ows2_scan();
    ok &= !song_used(20u) && song_used(4u);
    ok &= put_end(40u + 4u, 4u) == 0u && !song_used(4u) && put_end(70u + 2u, 4u) == 1u;   /* (not a song id: refused) */
    list(40u + 9u, &len, &crc);
    ok &= !get_song(40u + 9u, len) && put_all(40u + 4u, got, len, crc) == 0u && song_used(4u);
    bad += check("DELETE: a slot emptied (LIST, name, load), kept empty across power-ons and sector moves; written again", ok);

    printf(bad ? "SONG BACKUP TEST FAILED\n" : "SONG BACKUP TEST PASSED\n");
    return bad;
}
