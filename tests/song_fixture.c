/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 18): the song record (ow_song.c OWS1) as the firmware writes and reads it, for the installer page's
 * song tools (web/hlsong.js: setlists, MIDI export and import), tested by web/test_songs.mjs.
 *   song_fixture make            JSON: the constants the page needs, a record the firmware made (base64) and what
 *                                it holds (each track's engine, LEN, DIV and its non-empty steps)
 *   song_fixture dump FILE       JSON: what the firmware reads from a record FILE (as a load does), or {"ok":false}
 * The harness: tests/backup_test.c (the firmware's storage and projects on the host). */
#define FM1SK_UI 1                                    /* (Dec 26: with our pages, as the firmware: the record holds theirs too) */
#define FM1SK_KNOBS 1
#define FM1SK_SONG 1
#define BACKUP_NO_MAIN 1
#include "backup_test.c"

static void b64(const uint8_t *d, uint32_t n)
{
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t i;
    for (i = 0; i < n; i += 3u) {
        uint32_t v = (uint32_t)d[i] << 16 | (i + 1u < n ? (uint32_t)d[i + 1u] << 8 : 0u) | (i + 2u < n ? d[i + 2u] : 0u);
        putchar(T[v >> 18 & 63u]);
        putchar(T[v >> 12 & 63u]);
        putchar(i + 1u < n ? T[v >> 6 & 63u] : '=');
        putchar(i + 2u < n ? T[v & 63u] : '=');
    }
}
static int step_empty(const step_t *s)
{
    static const step_t z;
    step_t c = *s;
    if (!c.n)
        memset(c.note, 0, sizeof c.note);
    return !memcmp(&c, &z, sizeof c);
}
/* the tracks as JSON: {engine, len, div, swing, gate, steps: {"i": [note0..3, n, time, flags, vel, hit, acc, prob]}} */
static void tracks_json(const uint8_t eng[NTRK], const int16_t len[NTRK], const int16_t div[NTRK], const step_t *const st[NTRK])
{
    uint32_t k, i;
    printf("\"tracks\":[");
    for (k = 0; k < NTRK; k++) {
        int first = 1;
        printf("%s{\"engine\":%u,\"len\":%d,\"div\":%d,\"steps\":{", k ? "," : "", eng[k], len[k], div[k]);
        for (i = 0; i < (uint32_t)len[k] && i < TSTEP; i++) {
            const step_t *s = &st[k][i];
            if (step_empty(s))
                continue;
            printf("%s\"%u\":[%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u]", first ? "" : ",", i, s->n ? s->note[0] : 0u,
                   s->n ? s->note[1] : 0u, s->n ? s->note[2] : 0u, s->n ? s->note[3] : 0u, s->n, s->time, s->flags, s->vel,
                   s->hit, s->acc, s->probability);
            first = 0;
        }
        printf("}}");
    }
    printf("]");
}
static step_t dump_steps[NTRK][TSTEP];
int main(int argc, char **argv)
{
    static uint8_t rec[OWS_MAX];
    uint32_t n, k, i;
    reset();
    if (argc > 2 && !strcmp(argv[1], "dump")) {
        FILE *f = fopen(argv[2], "rb");
        uint8_t eng[NTRK];
        int16_t len[NTRK], div[NTRK];
        const step_t *st[NTRK];
        char nm[PROJ_NAME_LEN + 1];
        n = f ? (uint32_t)fread(rec, 1, sizeof rec, f) : 0u;
        if (f)
            fclose(f);
        if (!n || !ows_decode(rec, n, &proj_scratch, 0)) {
            printf("{\"ok\":false}\n");
            return 0;
        }
        for (k = 0; k < NTRK; k++) {
            memcpy(dump_steps[k], proj_scratch.t[k].step, sizeof proj_scratch.t[k].step);
            eng[k] = proj_scratch.t[k].engine;
            len[k] = proj_scratch.t[k].p[P_SLEN];
            div[k] = proj_scratch.t[k].p[P_SDIV];
            st[k] = dump_steps[k];
        }
        memset(trk, 0, sizeof trk);
        if (!ows_decode(rec, n, 0, 1)) {
            printf("{\"ok\":false}\n");
            return 0;
        }
        for (k = 0; k < NTRK; k++)
            memcpy(&dump_steps[k][NSTEP], &trk[k].step[NSTEP], sizeof(step_t) * (TSTEP - NSTEP));
        proj_name_get(nm, (const uint8_t *)proj_scratch.name);
        printf("{\"ok\":true,\"name\":\"%s\",\"bpm\":%d,\"swing\":%d,", nm, proj_scratch.g[G_BPM], proj_scratch.g[G_SWING]);
        tracks_json(eng, len, div, st);
        printf("}\n");
        return 0;
    }
    /* make: a song with chords, ties, rests, accents, slides, ratchets, chance, a drum track's hits, bars past 4 */
    song.g[G_BPM] = 128;
    song.g[G_SWING] = 10;
    trk[3].engine = trk[3].eng_req = ENGI_DRUM;
    trk[0].p[P_SLEN] = 128;                              /* 8 bars */
    trk[1].p[P_SLEN] = 16;
    trk[2].p[P_SLEN] = 1024;                             /* 64 bars */
    trk[3].p[P_SLEN] = 32;
    trk[1].p[P_SDIV] = 1;                                /* (1/8) */
    trk[0].step[0] = (step_t){{48, 55, 60, 0}, 3, ST_NOTE, SF_ACCENT, 100, 0, 0, 0};
    trk[0].step[1] = (step_t){{0}, 0, ST_TIE, 0, 0, 0, 0, 0};
    trk[0].step[2] = (step_t){{0}, 0, ST_TIE, 0, 0, 0, 0, 0};
    trk[0].step[4] = (step_t){{50, 0, 0, 0}, 1, ST_NOTE, SF_SLIDE, 90, 0, 0, 50};
    trk[0].step[5] = (step_t){{52, 0, 0, 0}, 1, ST_NOTE, 2u << SF_RATCH_SH, 70, 0, 0, 0};
    trk[0].step[6] = (step_t){{0}, 0, ST_REST, 0, 0, 0, 0, 0};
    trk[0].step[100] = (step_t){{67, 0, 0, 0}, 1, ST_NOTE, 0, 127, 0, 0, 0};
    trk[1].step[3] = (step_t){{36, 0, 0, 0}, 1, ST_NOTE, 0, 110, 0, 0, 0};
    trk[2].step[1000] = (step_t){{72, 76, 79, 83}, 4, ST_NOTE, 0, 64, 0, 0, 0};
    trk[2].step[1001] = (step_t){{0}, 0, ST_TIE, 0, 0, 0, 0, 0};
    for (i = 0; i < 32u; i += 4u)
        trk[3].step[i] = (step_t){{0}, 0, ST_NOTE, 0, 100, 1u, 0u, 0};   /* (the kick: lane 0) */
    trk[3].step[4].hit |= 1u << 1;                       /* (and a snare, accented) */
    trk[3].step[4].acc = 1u << 1;
    trk[3].step[2] = (step_t){{44, 0, 0, 0}, 1, ST_NOTE, 0, 80, 1u << 3, 0, 0};   /* (a drum key's note and a hat) */
#if FM1SK_UI
    ow_dfx[3][1][0] = ow_dfx[3][1][1] = 1;               /* (Dec 26: the snare's own reverb, DRUM FX) */
    ow_dfx[3][1][2] = 101;
    ow_dfx[3][1][3] = 90;                                /* (and its own share of the track's effect) */
#endif
    memcpy(proj_name, "FIXTURE", 8);
    {
        const step_t *st[NTRK];
        uint8_t eng[NTRK];
        int16_t len[NTRK], div[NTRK];
        for (k = 0; k < NTRK; k++)
            st[k] = trk[k].step;
        project_capture(&proj_scratch);
        memcpy(proj_scratch.name, "FIXTURE", 7);
        n = ows_encode(rec, sizeof rec, &proj_scratch, st);
        if (!n) {
            printf("{\"ok\":false}\n");
            return 1;
        }
        printf("{\"ok\":true,\"const\":{\"P_COUNT\":%u,\"G_COUNT\":%u,\"P_SLEN\":%u,\"P_SDIV\":%u,\"P_SSWING\":%u,"
               "\"P_SGATE\":%u,\"G_BPM\":%u,\"G_SWING\":%u,\"PROJ_NAME_LEN\":%u,\"FM6_PACKED\":%u,\"ENGI_DRUM\":%u,"
               "\"ENGI_FM6\":%u,\"TSTEP\":%u,\"NTRK\":%u,\"STEP_SIZE\":%u,\"NLANE\":%u,\"MOTION_MAX\":%u,\"OWS_MAX\":%u,"
               "\"DRUM_LANE_NOTE\":[",
               (unsigned)P_COUNT, (unsigned)G_COUNT, (unsigned)P_SLEN, (unsigned)P_SDIV, (unsigned)P_SSWING,
               (unsigned)P_SGATE, (unsigned)G_BPM, (unsigned)G_SWING, (unsigned)PROJ_NAME_LEN, (unsigned)FM6_PACKED,
               (unsigned)ENGI_DRUM, (unsigned)ENGI_FM6, (unsigned)TSTEP, (unsigned)NTRK, (unsigned)sizeof(step_t),
               (unsigned)NLANE, (unsigned)MOTION_MAX, (unsigned)OWS_MAX);
        for (i = 0; i < NLANE; i++)
            printf("%s%u", i ? "," : "", DRUM_LANE_NOTE[i]);
        printf("],\"DIV_STEPS_PER_QUARTER\":[1,2,4,8,3,6,0,0,0,0]},\"name\":\"FIXTURE\",\"bpm\":128,\"swing\":10,\"record\":\"");
        b64(rec, n);
        printf("\",");
        for (k = 0; k < NTRK; k++) {
            eng[k] = proj_scratch.t[k].engine;
            len[k] = trk[k].p[P_SLEN];
            div[k] = trk[k].p[P_SDIV];
        }
        tracks_json(eng, len, div, st);
        printf("}\n");
    }
    return 0;
}
