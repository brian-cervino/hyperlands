/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): songs of 1..32 bars in 16 slots (U01..U16), included by project.c (FM1SK_SONG).
 *
 * A song is what a project holds (project_capture: every track's sound, values, FM6 patch, the song's values, MIDI IN
 * channels, automation, the name) and each track's steps up to its LEN (TSTEP: 32 bars), in a compact record (OWS1):
 * a run of empty, rest or tie steps is one byte; a step with something in it is a mask of its non-zero bytes and those
 * bytes. A typical 4-bar song is ~0.7 KB.
 *
 * Where (Dec 9): the song store below (OWS2): the songs area's 8 sectors as one log, a song in one or more chunks,
 * ~28 KB in all, up to 11 KB a song; before, four packs (OWSP) of 3.8 KB in A/B sector pairs, moved over at the first
 * power-on. Felucca's projects found there become songs U01..U04 (their first 4 bars, as they were). The autosave
 * (project.c) stores an OWS1 record too, in its own sectors.
 * Loading: the record into a project_t (the first 4 bars: NSTEP), project_restore_runtime as a project load, then the
 * bars past 4 straight into the tracks. */
#if FM1SK_SONG
#define OWS_MAGIC OWN_MAGIC('1')                 /* "OWS1": a song (core.h: whose it is) */
#define OWS_PACK 0x5053574Fu                   /* "OWSP": a flash object of songs */
#define OWS_N 32u                              /* slots U01..U32 (Dec 16: 16 before) */
#define OWS_OBJ 4u                             /* the packs: OBJ_PROJECT0.. */
#define OWS_REC_HDR 5u                         /* a pack's record: slot, generation (2), length (2) */
#define OWS_PACK_HDR 5u                        /* a pack: magic (4), count */
typedef char ows_step_fits[sizeof(step_t) <= 15u ? 1 : -1];   /* (a literal's mask: 7 + 8 bits) */
typedef char ows_pack_fits[sizeof(project_t) >= PROJ_STORE_SIZE ? 1 : -1];   /* (proj_scratch assembles a pack) */

static uint8_t *ows_scratch(void) { return (uint8_t *)(void *)&proj_scratch; }   /* (the undo's swap: ui.c) */
static uint32_t ows_rd16(const uint8_t *b) { return b[0] | (uint32_t)b[1] << 8; }
static void ows_wr16(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); }

/* ---------------------------------------------------------------- steps --- */
/* a step as stored: without the note numbers a cleared step keeps (step_clear: n 0, its notes stay; nothing reads
 * them while n is 0) */
static step_t ows_canon(const step_t *s)
{
    step_t c = *s;
    if (!c.n)
        memset(c.note, 0, sizeof c.note);
    return c;
}
/* a step's kind for runs: 1 empty (all 0), 2 a rest (time ST_REST, the rest 0), 3 a tie (time ST_TIE, the rest 0), 0
 * anything else (a literal) */
static uint32_t ows_kind(const step_t *s)
{
    const uint8_t *b = (const uint8_t *)s;
    uint32_t i, t = s->time;
    for (i = 0; i < sizeof *s; i++)
        if (b[i] && b + i != &s->time)
            return 0;
    return t == 0u ? 1u : t == ST_REST ? 2u : t == ST_TIE ? 3u : 0u;
}
/* n steps from s -> b (at most max bytes); returns the bytes, 0 = no room. A byte b < 0x80: a run of (b & 31) + 1
 * steps of kind b >> 5 (1..3); else a literal: b's low 7 bits and the next byte's 8 the mask of its non-zero bytes,
 * then those bytes */
static uint32_t ows_steps_to(uint8_t *b, uint32_t max, const step_t *s, uint32_t n, uint32_t song)
{
    uint32_t i = 0, o = 0;
    while (i < n) {
        step_t c = ows_canon(&s[i]);
#if FM1SK_UI
        if (song && ds_on(&c))                          /* (Dec 28) in a song, which set is in its 'S' block: a firmware
                                                         * without them plays the step's drums plain */
            c.probability = 0;
#else
        (void)song;
#endif
        uint32_t k = ows_kind(&c);
        if (k) {
            uint32_t r = 1;
            step_t d;
            while (i + r < n && r < 32u && (d = ows_canon(&s[i + r]), ows_kind(&d) == k))
                r++;
            if (o + 1u > max)
                return 0;
            b[o++] = (uint8_t)(k << 5 | (r - 1u));
            i += r;
        } else {
            const uint8_t *p = (const uint8_t *)&c;
            uint32_t m = 0, j;
            for (j = 0; j < sizeof c; j++)
                m |= (uint32_t)(p[j] != 0) << j;
            if (o + 2u + sizeof c > max)
                return 0;
            b[o++] = (uint8_t)(0x80u | (m & 0x7Fu));
            b[o++] = (uint8_t)(m >> 7);
            for (j = 0; j < sizeof c; j++)
                if (p[j])
                    b[o++] = p[j];
            i++;
        }
    }
    return o;
}
static uint32_t ows_steps_put(uint8_t *b, uint32_t max, const step_t *s, uint32_t n) { return ows_steps_to(b, max, s, n, 0); }
/* n steps from b (len bytes); those from `from` to before `to` -> s[i - from] (s 0: only measured). Returns the bytes
 * used, 0 = damaged */
static uint32_t ows_steps_get(const uint8_t *b, uint32_t len, step_t *s, uint32_t n, uint32_t from, uint32_t to)
{
    uint32_t i = 0, o = 0;
    while (i < n) {
        if (o >= len)
            return 0;
        if (b[o] < 0x80u) {
            uint32_t k = b[o] >> 5, r = (b[o] & 31u) + 1u, j;
            o++;
            if (!k || k > 3u || i + r > n)
                return 0;
            for (j = 0; j < r; j++, i++)
                if (s && i >= from && i < to) {
                    memset(&s[i - from], 0, sizeof s[0]);
                    s[i - from].time = (uint8_t)(k == 2u ? ST_REST : k == 3u ? ST_TIE : 0u);
                }
        } else {
            uint32_t m, j;
            uint8_t st[sizeof(step_t)];
            if (o + 2u > len)
                return 0;
            m = (b[o] & 0x7Fu) | (uint32_t)b[o + 1u] << 7;
            o += 2u;
            if (m >> sizeof(step_t))
                return 0;
            for (j = 0; j < sizeof st; j++) {
                st[j] = 0;
                if ((m >> j) & 1u) {
                    if (o >= len)
                        return 0;
                    st[j] = b[o++];
                }
            }
            if (s && i >= from && i < to)
                memcpy(&s[i - from], st, sizeof st);
            i++;
        }
    }
    return o;
}

/* ----------------------------------------------------------------- songs --- */
#if FM1SK_UI
/* (Dec 28) the drums with settings of their own (ow_dset.c) in a song: 'S', the number of sets, each (its entries, 3 bytes
 * an entry), then how many steps have one (2 bytes) and each: track << 10 | step (2), its set. Numbered in the order the
 * song uses them: the same song, the same bytes. 1.1.2 ends before it. -> its length, 0xFFFFFFFF: too big */
static uint32_t ds_song_put(uint8_t *b, uint32_t max, const project_t *p, const step_t *const steps[NTRK])
{
    uint8_t num[DS_N], order[DS_N];
    uint32_t k, i, n = 0, refs = 0, o = 0;
    memset(num, 0, sizeof num);
    for (k = 0; k < NTRK; k++)
        for (i = 0; i < (uint32_t)clamp(p->t[k].p[P_SLEN], 1, TSTEP); i++)
            if (ds_on(&steps[k][i])) {
                uint32_t q = steps[k][i].probability - DS_FIRST;
                if (!ds_find(q))
                    continue;
                refs++;
                if (!num[q]) {
                    order[n] = (uint8_t)q;
                    num[q] = (uint8_t)++n;
                }
            }
    if (!n)
        return 0;
    if (2u + ds_used + 2u + 3u * refs > max)
        return 0xFFFFFFFFu;
    b[o++] = 'S';
    b[o++] = (uint8_t)n;
    for (i = 0; i < n; i++) {
        const uint8_t *q = ds_find(order[i]);
        memcpy(b + o, q, 1u + 3u * q[0]);
        o += 1u + 3u * q[0];
    }
    ows_wr16(b + o, refs);
    o += 2u;
    for (k = 0; k < NTRK; k++)
        for (i = 0; i < (uint32_t)clamp(p->t[k].p[P_SLEN], 1, TSTEP); i++)
            if (ds_on(&steps[k][i]) && ds_find(steps[k][i].probability - DS_FIRST)) {
                ows_wr16(b + o, k << 10 | i);
                b[o + 2u] = (uint8_t)(num[steps[k][i].probability - DS_FIRST] - 1u);
                o += 3u;
            }
    return o;
}
static void ds_gc(void);
static void ds_song_get(const uint8_t *b, uint32_t len)  /* .. into the tracks' steps, just loaded (interrupts off) */
{
    uint8_t set[DS_N];
    uint32_t i, j, n, refs, o = 2;
    for (i = 0; i < NTRK; i++)
        for (j = 0; j < TSTEP; j++)
            if (ds_on(&trk[i].step[j]))                 /* (a number of another song's) */
                trk[i].step[j].probability = 0;
    ds_gc();
    if (len < 2u || b[0] != 'S' || b[1] > DS_N)
        return;
    n = b[1];
    for (i = 0; i < n; i++) {
        uint32_t e = o < len ? b[o] : 0u, bad = !e || e > 4u + NLANE || o + 1u + 3u * e > len;
        int32_t q;
        if (bad)
            return;
        for (j = 0; j < e; j++)
            bad |= (b[o + 2u + 3u * j] & 127u) >= COND_FIRST + NCOND || !(b[o + 3u + 3u * j] & 127u);
        q = bad ? -1 : ds_put(b + o + 1u, e, 0);
        set[i] = (uint8_t)(q < 0 ? 0u : DS_FIRST + (uint32_t)q);
        o += 1u + 3u * e;
    }
    if (o + 2u > len)
        return;
    refs = ows_rd16(b + o);
    for (o += 2u; refs-- && o + 3u <= len; o += 3u) {
        uint32_t at = ows_rd16(b + o);
        step_t *s = &trk[(at >> 10) % NTRK].step[at % TSTEP];
        if (b[o + 2u] < n && s->time == ST_NOTE && (s->n || s->hit) && !s->probability)
            s->probability = set[b[o + 2u]];
    }
}
#endif

/* the song p (and its steps: steps[k] each track's, its LEN of them) -> b (max bytes); returns its length, 0 = too
 * big or a value the record cannot hold. Layout: magic, version, np, ng, sel, name (12), song values (ng x 2), MIDI IN
 * channels (NTRK), per track: engine, preset, flags (1: an FM6 patch follows), LEN (2), np bits (a value not 0), those
 * values (+64), [the patch], its steps; the automation (on, count, count x 3) */
#if FM1SK_UI
static uint32_t ows_uname(uint32_t u) { char n[16]; uint32_t h; up_name(u, n); h = proj_hash(n, str_len(n)); return (h ^ h >> 16) & 0xFFFFu; }
#endif
static uint32_t ows_encode(uint8_t *b, uint32_t max, const project_t *p, const step_t *const steps[NTRK])
{
    uint32_t o = 0, k, i;
    if (max < 20u + PROJ_NAME_LEN + 2u * G_COUNT + NTRK || P_COUNT > 255u || G_COUNT > 255u)
        return 0;
    memcpy(b, &(uint32_t){OWS_MAGIC}, 4);
    b[4] = 1;
    b[5] = (uint8_t)P_COUNT;
    b[6] = (uint8_t)G_COUNT;
    b[7] = p->sel;
    memcpy(b + 8, p->name, PROJ_NAME_LEN);
    o = 8u + PROJ_NAME_LEN;
    for (i = 0; i < G_COUNT; i++, o += 2u)
        ows_wr16(b + o, (uint16_t)p->g[i]);
    memcpy(b + o, p->mch, NTRK);
    o += NTRK;
    for (k = 0; k < NTRK; k++) {
        const proj_trk_t *t = &p->t[k];
        uint32_t len = (uint32_t)clamp(t->p[P_SLEN], 1, TSTEP), fm = t->engine == ENGI_FM6, n;
        if (o + 5u + (P_COUNT + 7u) / 8u + P_COUNT + (fm ? FM6_PACKED : 0u) > max)
            return 0;
        b[o++] = t->engine;
        b[o++] = t->preset;
        b[o++] = (uint8_t)fm;
        ows_wr16(b + o, len);
        o += 2u;
        {   /* the values: a bit each (not 0), then those that are not 0, each + 64 (most are 0: a third of the size) */
            uint32_t m0 = o;
            memset(b + o, 0, (P_COUNT + 7u) / 8u);
            o += (P_COUNT + 7u) / 8u;
            for (i = 0; i < P_COUNT; i++) {
                int32_t v = i == P_SLEN ? 0 : t->p[i];  /* (LEN: above, two bytes) */
                if (v < -64 || v > 191)
                    return 0;
                if (v) {
                    b[m0 + i / 8u] |= (uint8_t)(1u << (i % 8u));
                    b[o++] = (uint8_t)(v + 64);
                }
            }
        }
        if (fm) {
            memcpy(b + o, p->fm6[k], FM6_PACKED);
            o += FM6_PACKED;
        }
        n = ows_steps_to(b + o, max - o, steps[k], len, 1);
        if (!n)
            return 0;
        o += n;
    }
    if (o + 2u + 3u * p->motion.count > max || p->motion.count > MOTION_MAX)
        return 0;
    b[o++] = p->motion.on;
    b[o++] = p->motion.count;
    for (i = 0; i < p->motion.count; i++) {
        b[o++] = p->motion.event[i].place;
        b[o++] = p->motion.event[i].param;
        b[o++] = (uint8_t)p->motion.event[i].value;
    }
#if FM1SK_UI
    {   /* Hyperlands (Dec 8): the drums' own TUNE DECAY TONE (eng_drum.c ow_dk): 'D', a mask of the tracks that have any,
         * then theirs (24 bytes each); none: nothing. Older records end before it (all as designed) */
        uint32_t m = 0;
        for (k = 0; k < NTRK; k++)
            for (i = 0; i < sizeof ow_dk[0]; i++)
                if (((const int8_t *)ow_dk[k])[i])
                    m |= 1u << k;
        if (m) {
            if (o + 2u + 24u * NTRK > max)
                return 0;
            b[o++] = 'D';
            b[o++] = (uint8_t)m;
            for (k = 0; k < NTRK; k++)
                if ((m >> k) & 1u) {
                    memcpy(b + o, ow_dk[k], sizeof ow_dk[0]);
                    o += sizeof ow_dk[0];
                }
        }
    }
    {                                                   /* (Dec 16) song mode: 'A', then the arrangement (ow_arr.c) */
        uint32_t s2, any = arr.nrow || arr.mode;
        for (s2 = 0; s2 < ARR_NSEC; s2++)
            any |= arr.sec[s2].len;
        if (any) {
            if (o + 1u + sizeof arr > max)
                return 0;
            b[o++] = 'A';
            memcpy(b + o, &arr, sizeof arr);
            o += sizeof arr;
        }
    }
    {                                                   /* (Dec 22) the user's sounds: 'N', then per track its slot + 1 (0:
                                                         * none) and its name's hash (2 bytes). The song has the sound
                                                         * itself: this is its name and colour. 1.0.6 ends before it */
        uint32_t any = 0;
        for (k = 0; k < NTRK; k++)
            any |= user_of(&trk[k]) < UP_SLOTS;
        if (any) {
            if (o + 1u + 3u * NTRK > max)
                return 0;
            b[o++] = 'N';
            for (k = 0; k < NTRK; k++, o += 3u) {
                uint32_t u = user_of(&trk[k]);
                b[o] = (uint8_t)(u < UP_SLOTS ? u + 1u : 0u);
                ows_wr16(b + o + 1u, u < UP_SLOTS ? ows_uname(u) : 0u);
            }
        }
    }
    {                                                   /* (Dec 26) the drums' own effects: 'F', a mask of the tracks that
                                                         * have any, then theirs (32 bytes each). 1.0.8 ends before it */
        uint32_t m = 0;
        for (k = 0; k < NTRK; k++)
            m |= (uint32_t)(ow_dfx_any(k) != 0u) << k;
        if (m) {
            if (o + 2u + sizeof ow_dfx > max)
                return 0;
            b[o++] = 'F';
            b[o++] = (uint8_t)(m | 0x80u);               /* (0x80: four amounts a drum; three before) */
            for (k = 0; k < NTRK; k++)
                if ((m >> k) & 1u) {
                    memcpy(b + o, ow_dfx[k], sizeof ow_dfx[0]);
                    o += sizeof ow_dfx[0];
                }
        }
    }
    if ((i = ds_song_put(b + o, max - o, p, steps)) == 0xFFFFFFFFu)
        return 0;
    o += i;
#endif
    return o;
}
/* a record b (len bytes) -> q (the first NSTEP steps of each track; defaults for what the record has not), or, tail
 * set, only each track's steps from NSTEP on into trk[] (after project_restore_runtime). 1 = done, 0 = damaged */
static int ows_decode(const uint8_t *b, uint32_t len, project_t *q, int tail)
{
    uint32_t o, k, i, np, ng, magic;
    if (len < 8u + PROJ_NAME_LEN)
        return 0;
    memcpy(&magic, b, 4);
    np = b[5];
    ng = b[6];
    if (magic != OWS_MAGIC || b[4] != 1u || np < 8u || np > P_COUNT || ng > G_COUNT ||
        len < 8u + PROJ_NAME_LEN + 2u * ng + NTRK)
        return 0;
    if (!tail) {
        memset(q, 0, sizeof *q);
        q->magic = PROJ_MAGIC;
        q->size = sizeof *q;
        q->parts = NPART;
        q->phys = PROJ_PHYS;
        q->sel = b[7];
        memcpy(q->name, b + 8, PROJ_NAME_LEN);
        chain_defaults(&q->chain);
        for (i = 0; i < G_COUNT; i++)
            q->g[i] = GP[i].def;
    }
    o = 8u + PROJ_NAME_LEN;
    for (i = 0; i < ng; i++, o += 2u)
        if (!tail)
            q->g[i] = (int16_t)ows_rd16(b + o);
    if (!tail)
        memcpy(q->mch, b + o, NTRK);
    o += NTRK;
    for (k = 0; k < NTRK; k++) {
        uint32_t e, fm, slen, n;
        int16_t values[P_COUNT], def[P_COUNT];
        uint32_t nm = (np + 7u) / 8u, nv = 0;
        if (o + 5u + nm > len)
            return 0;
        e = b[o];
        fm = b[o + 2u] & 1u;
        slen = ows_rd16(b + o + 3u);
        for (i = 0; i < np; i++)
            nv += (b[o + 5u + i / 8u] >> (i % 8u)) & 1u;
        if (e >= NENGINES || !slen || slen > TSTEP || o + 5u + nm + nv + (fm ? FM6_PACKED : 0u) > len)
            return 0;
        if (!tail) {
            uint32_t v = o + 5u + nm;
            q->t[k].engine = (uint8_t)e;
            q->t[k].preset = b[o + 1u];
            for (i = 0; i < np; i++)                    /* (the record's np values; params_by_count: today's) */
                values[i] = (b[o + 5u + i / 8u] >> (i % 8u)) & 1u ? (int16_t)b[v++] - 64 : 0;
            for (i = 0; i < P_COUNT; i++)
                def[i] = param_desc_of(e, i)->def;
            params_by_count(q->t[k].p, values, np, def);
            q->t[k].p[P_SLEN] = (int16_t)slen;
        }
        o += 5u + nm + nv;
        if (fm) {
            if (!tail)
                memcpy(q->fm6[k], b + o, FM6_PACKED);
            o += FM6_PACKED;
        } else if (!tail) {
            memcpy(q->fm6[k], FM6_INIT, FM6_PACKED);
        }
        if (!tail) {                                    /* the first 4 bars (past its LEN: empty) */
            n = ows_steps_get(b + o, len - o, q->t[k].step, slen, 0, NSTEP);
            if (!n)
                return 0;
        } else {
            n = ows_steps_get(b + o, len - o, &trk[k].step[NSTEP], slen, NSTEP, TSTEP);
            if (!n)
                return 0;
        }
        o += n;
    }
    if (o + 2u > len || b[o + 1u] > MOTION_MAX || o + 2u + 3u * b[o + 1u] > len)
        return 0;
    if (!tail) {
        q->motion.on = b[o];
        q->motion.count = b[o + 1u];
        for (i = 0; i < q->motion.count; i++) {
            q->motion.event[i].place = b[o + 2u + 3u * i];
            q->motion.event[i].param = b[o + 3u + 3u * i];
            q->motion.event[i].value = (int8_t)b[o + 4u + 3u * i];
        }
        if (!motion_valid(&q->motion))
            memset(&q->motion, 0, sizeof q->motion);
        proj_bound(q);                                  /* (values inside their ranges; the sum) */
    }
#if FM1SK_UI
    if (tail) {                                         /* (the load went through: the drums' own values, or none) */
        uint32_t m, j;
        o += 2u + 3u * b[o + 1u];
        memset(ow_dk, 0, sizeof ow_dk);
        if (o + 2u <= len && b[o] == 'D') {
            m = b[o + 1u];
            o += 2u;
            for (k = 0; k < NTRK; k++)
                if ((m >> k) & 1u) {
                    if (o + sizeof ow_dk[0] > len)
                        break;
                    memcpy(ow_dk[k], b + o, sizeof ow_dk[0]);
                    for (j = 0; j < sizeof ow_dk[0]; j++)   /* (inside the knobs' ranges) */
                        ((int8_t *)ow_dk[k])[j] = (int8_t)clamp(((int8_t *)ow_dk[k])[j], -64, 63);
                    o += sizeof ow_dk[0];
                }
        }
        arr_defaults();                                 /* (Dec 16) the arrangement, or none */
        if (o + 1u + sizeof arr <= len && b[o] == 'A') {
            memcpy(&arr, b + o + 1u, sizeof arr);
            for (j = 0; j < ARR_NSEC; j++) {            /* (inside the ranges) */
                arr.sec[j].start = (uint8_t)(arr.sec[j].start < TSTEP / 16u ? arr.sec[j].start : 0u);
                arr.sec[j].len = (uint8_t)(arr.sec[j].len <= TSTEP / 16u - arr.sec[j].start ? arr.sec[j].len : 0u);
                arr.sec[j].name = (uint8_t)(arr.sec[j].name % ARR_NNAMES);
            }
            arr.nrow = (uint8_t)(arr.nrow <= ARR_NROW ? arr.nrow : 0u);
            for (j = 0; j < ARR_NROW; j++) {
                arr.row[j].sec %= ARR_NSEC;
                arr.row[j].rep = (uint8_t)(arr.row[j].rep >= 1u && arr.row[j].rep <= 16u ? arr.row[j].rep : 1u);
                arr.row[j].mute &= 15u;
                arr.row[j].flags &= ARR_FFILL;         /* (round 2: FILL, the one flag) */
            }
            arr.end = (uint8_t)(arr.end <= ARR_NEXT ? arr.end : ARR_STOP);
            arr.mode = (uint8_t)(arr.mode <= ARR_SEQ ? arr.mode : ARR_SONG);
            arr_prune(ARR_NSEC);                       /* (Dec 29: rows whose section is gone, in songs saved before) */
            o += 1u + sizeof arr;
        }
        if (o + 1u + 3u * NTRK <= len && b[o] == 'N')   /* (the user's sounds: while the slot still holds that one) */
            for (k = 0, o++; k < NTRK; k++, o += 3u)
                if (b[o] && up_used(b[o] - 1u) && up_engine(b[o] - 1u) == trk[k].eng_req &&
                    ows_uname(b[o] - 1u) == ows_rd16(b + o + 1u))
                    trk[k].user = b[o];
        memset(ow_dfx, 0, sizeof ow_dfx);
        if (o + 2u <= len && b[o] == 'F') {             /* (Dec 26) the drums' own effects */
            m = b[o + 1u];
            o += 2u;
            uint32_t w = m & 0x80u ? (uint32_t)DFX_N : 3u;   /* (a test build's, Dec 26: no effect amount) */
            for (k = 0; k < NTRK; k++)
                if (((m >> k) & 1u) && o + DV_NLANE * w <= len) {
                    for (j = 0; j < DV_NLANE; j++)
                        for (i = 0; i < w; i++)
                            ow_dfx[k][j][i] = b[o + w * j + i] <= 128u ? b[o + w * j + i] : 0u;
                    o += DV_NLANE * w;
                }
        }
        ds_song_get(b + o, len > o ? len - o : 0u);
    }
#endif
    return 1;
}
/* the music as it is now -> b (max bytes): its length, 0 too big */
static uint32_t ows_capture(uint8_t *b, uint32_t max)
{
    const step_t *st[NTRK];
    uint32_t k;
    project_capture(&proj_scratch);
    for (k = 0; k < NTRK; k++)
        st[k] = trk[k].step;
    return ows_encode(b, max, &proj_scratch, st);
}
/* a record -> the music (as a project load), then its bars past 4. 0 = done */
static int ows_restore(const uint8_t *b, uint32_t len)
{
    if (!ows_decode(b, len, &proj_scratch, 0) || project_restore_runtime(&proj_scratch))
        return 1;
    fm1_irq_off();                                      /* (stopped: the sequencer reads no step; a block of copying) */
    (void)ows_decode(b, len, 0, 1);
    fm1_irq_on();
#if FM1SK_UI
    ow_past_clear();                                    /* (ow_ui.c: bars kept past the end of the song before) */
#endif
    proj_kept_now();
    return 0;
}

/* ------------------------------------------------- the old packs (OWSP) --- */
/* (Dec 9: read only, at the first power-on after the new store: their songs move into it) The four project objects as
 * this file kept them before: proj_slot (RAM) held each pack */
static uint8_t *ows_pack(uint32_t i) { return proj_slot[i % OWS_OBJ].raw; }
static uint32_t ows_pack_count(const uint8_t *p)
{
    uint32_t m;
    memcpy(&m, p, 4);
    return m == OWS_PACK ? p[4] : 0u;
}

/* ------------------------------------------------- the song store (OWS2) --- */
/* (Dec 9: songs in their own 32 KiB, the sample slots untouched)
 * The songs area's 8 sectors (0x97000..0x9EFFF, the four projects' A/B pairs before) as one log: a sector holds a
 * header (magic, its sequence number) and chunks one after another; a chunk is a header (tag, state, slot, part,
 * parts, generation, length, CRC-16) and up to a sector's worth of a song's record (OWS1). A song is one or more
 * chunks of one generation (up to OWS2_MAXP), so a song may be bigger than a sector (OWS_MAX: a dense 32-bar song is
 * ~6.4 KB). A save writes the new generation's chunks after the others (an erased sector's bytes are written once:
 * no erase), each chunk's header with its state unwritten, then its data, then its state: committed. A power cut
 * leaves a chunk uncommitted (ignored: the sector is not written to again) or a generation incomplete (ignored: the
 * one before loads). Room comes back by copying the live chunks of the sector with the most dead ones into the
 * spare (an erased sector, always one: at most 7 hold songs), then erasing it (the new spare). A cut between: two
 * copies, the newer sector's (its sequence) is used, the older one has nothing live and is erased at power-on.
 * The index (which chunks make each slot's song) is built at power-on from the headers: in the pool (OWS2_IDX).
 * The working buffer for a whole song (capture, load) is proj_slot (15 KB, RAM, .noinit), which held the packs */
/* (Hyperlands, Dec 16, song mode: 64-bar songs, 10-20 full songs) the store moved into the user-sample area freed when
 * sampling went (0xA0000, 40 sectors, 160 KB; its last 80 KB, 0xC8000..0xDBFFF, kept for an asset pack). The first start
 * of this firmware copies the songs of the old area (0x97000, 8 sectors) over (ows_boot_pack); the old copy stays */
#include "store_map.h"
#if BOARD_SMK37
#define OWS2_BASE_OLD SM_SONGS                   /* (the SMK-37 never had the old area: ows_boot_pack) */
#else
#define OWS2_BASE_OLD SM_SONGS_OLD
#endif
#define OWS2_NSEC_OLD 8u
#define OWS2_BASE_NEW SM_SONGS
#define OWS2_NSEC 40u                           /* (the arrays' size; ows2_nsec the area being read) */
static uint32_t ows2_base = OWS2_BASE_NEW, ows2_nsec = OWS2_NSEC;
#define OWS2_SEC 4096u
#define OWS2_MAGIC OWN_MAGIC('2')                /* "OWS2" */
#define OWS2_SHDR 16u                           /* a sector's header: magic, sequence, (8 spare) */
#define OWS2_CHDR 12u                           /* a chunk's header */
#define OWS2_TAG 0xC5u
#define OWS2_MAXP 8u                            /* a song's chunks at most (Dec 16: 4 before) */
#define OWS_MAX 28672u                          /* a song's record at most (the buffer: proj_slot, 15 KB: the record, then
                                                 * 4 KB for a chunk being copied) */
#if FM1SK_UI
typedef char ows2_buf_fits[sizeof cv_px >= OWS_MAX + OWS2_SEC ? 1 : -1];   /* (Dec 16: the screen's canvas, below) */
#else
static uint8_t ows2_tbuf[OWS_MAX + OWS2_SEC];          /* (without our UI: its own buffer; host tests) */
#endif
typedef struct {
    uint16_t gen;                               /* the song's generation (0: an empty slot) */
    uint8_t n;                                  /* its chunks */
    uint32_t loc[OWS2_MAXP];                    /* each chunk: sector << 12 | its header's offset */
    uint16_t len[OWS2_MAXP];
} ows2_slot_t;
static struct {
    ows2_slot_t s[OWS_N];
    uint32_t seq[OWS2_NSEC];                    /* each sector's sequence (0: erased, the spare) */
    uint16_t used[OWS2_NSEC];                   /* its written bytes (OWS2_SEC: no more to write there) */
    uint8_t ready;
} ows2 __attribute__((section(".pool")));
#if FM1SK_UI
/* (Dec 16: a 64-bar song's record is up to 28 KB, past proj_slot's 15 KB) the working buffer is the screen's canvas
 * (cv_px, 59 KB): only the main loop saves and loads, never while it draws; the screen drawn again after (ows2_done) */
static uint8_t *ows2_buf(void) { lcd_sync(); return (uint8_t *)(void *)cv_px; }
static void ows2_done(void) { ui.force = 1; }
#else
static uint8_t *ows2_buf(void) { return ows2_tbuf; }
static void ows2_done(void) {}
#endif

#if FM1SK_UI
/* (Dec 27) the copy: a song record (a dense 64-bar song: 17 KB) in the four old project slots, which our song store
 * leaves unused and a crash's rescue (rescue.c) may take, and what does not fit there in ow_sclr_end; made and put back
 * through the save buffer (the canvas) */
#define OW_SCLR_MAX 17408u
static uint8_t ow_sclr_end[OW_SCLR_MAX - sizeof proj_slot];
static void ow_sclr_io(uint8_t *b, uint32_t n, int out)   /* n bytes of b kept (out 0), or back into b (1) */
{
    uint32_t a = n < sizeof proj_slot ? n : (uint32_t)sizeof proj_slot;
    memcpy(out ? (void *)b : (void *)proj_slot, out ? (const void *)proj_slot : (const void *)b, a);
    memcpy(out ? b + a : ow_sclr_end, out ? ow_sclr_end : b + a, n - a);
}
static uint32_t ow_sclr_keep(void)
{
    uint8_t *b = ows2_buf();
    uint32_t n = ows_capture(b, OW_SCLR_MAX);
    rk_tail_gone();                                     /* (REC's page may have kept a track there) */
    ow_sclr_io(b, n, 0);
    ows2_done();
    return n;
}
static int ow_sclr_back(uint32_t n)
{
    uint8_t *b = ows2_buf();
    int rc;
    ow_sclr_io(b, n, 1);
    rc = ows_restore(b, n);
    ows2_done();
    return rc;
}
/* (Dec 27, REC's page) a track's bars 5.. in the same place: 13 bytes a step at most (ows_steps_put), so any track fits */
_Static_assert((TSTEP - NSTEP) * (sizeof(step_t) + 2u) <= OW_SCLR_MAX, "a full track's bars 5.. fit CLEAR SONG's copy");
static uint32_t ow_sclr_tail(const track_t *t)
{
    uint8_t *b = ows2_buf();
    uint32_t n = ows_steps_put(b, OW_SCLR_MAX, &t->step[NSTEP], TSTEP - NSTEP);
    ow_sclr_io(b, n, 0);
    ows2_done();
    return n;
}
static int ow_sclr_tail_back(track_t *t, uint32_t n)
{
    uint8_t *b = ows2_buf();
    uint32_t got;
    ow_sclr_io(b, n, 1);
    fm1_irq_off();
    got = ows_steps_get(b, n, &t->step[NSTEP], TSTEP - NSTEP, 0, TSTEP - NSTEP);
    fm1_irq_on();
    ows2_done();
    return got == 0u;
}
#endif
#if FM1SK_UI
/* (Dec 28) the sets nothing uses any more (ow_dset.c) let go: used by the tracks' steps, and by the copies that may come
 * back: the undo's, the copied step or bar, a drum fill's, a held note's, REC's page's. Interrupts off, or stopped */
static uint32_t ds_mk[(DS_N + 31u) / 32u];
static void ds_mark(const step_t *s, uint32_t n)
{
    for (; n--; s++)
        if (ds_on(s))
            ds_mk[(s->probability - DS_FIRST) / 32u] |= 1u << ((s->probability - DS_FIRST) % 32u);
}
/* .. the steps kept compact (ows_steps_put): n bytes in a (na of them), then in c */
static void ds_mark_tail(const uint8_t *a, uint32_t na, const uint8_t *c, uint32_t n)
{
#define DSB(i) ((i) < na ? a[i] : c[(i) - na])
    uint32_t o = 0, at = (uint32_t)__builtin_offsetof(step_t, probability);
    while (o + 1u < n) {
        uint32_t m, x;
        if (DSB(o) < 0x80u) {
            o++;
            continue;
        }
        m = (DSB(o) & 0x7Fu) | (uint32_t)DSB(o + 1u) << 7;
        o += 2u;
        x = o + (uint32_t)__builtin_popcount(m & ((1u << at) - 1u));
        if (((m >> at) & 1u) && x < n && DSB(x) >= DS_FIRST)
            ds_mk[(DSB(x) - DS_FIRST) / 32u] |= 1u << ((DSB(x) - DS_FIRST) % 32u);
        o += (uint32_t)__builtin_popcount(m);
    }
#undef DSB
}
static void ds_gc(void)
{
    uint32_t i, o = 0, w = 0, last = 0, lastw = 0;
    memset(ds_mk, 0, sizeof ds_mk);
    for (i = 0; i < NTRK; i++) {
        ds_mark(trk[i].step, TSTEP);
        ds_mark(&trk[i].rh_bak, 1);
    }
    if (undo.trk) {
        ds_mark(undo.step, NSTEP);
        if (undo.tail_n != 0xFFFFu)
            ds_mark_tail(undo.tail, sizeof undo.tail, 0, undo.tail_n);
#ifndef DS_NO_PAGES
        if (rk.tail)
            ds_mark_tail((const uint8_t *)(const void *)proj_slot, sizeof proj_slot, ow_sclr_end, rk.tail);
#endif
    }
#ifndef DS_NO_PAGES                                     /* (tests/backup_test.c: the storage without our pages) */
    ds_mark(ow.clip, 16);
    if (fl.st)
        ds_mark(fl.bak, fl.n + 1u);
#endif
    for (i = 0; i < ds_n; i++) {                        /* (their numbers stay: a set let go leaves its place, empty) */
        uint32_t c = 1u + 3u * ds_heap[o];
        if ((ds_mk[i / 32u] >> (i % 32u)) & 1u) {
            uint32_t j;
            for (j = 0; j < c; j++)                       /* (down: w <= o) */
                ds_heap[w++] = ds_heap[o + j];
            last = i + 1u;
            lastw = w;
        } else {
            ds_heap[w++] = 0;
        }
        o += c;
    }
    ds_n = (uint8_t)last;
    ds_used = (uint16_t)lastw;
}
static void ds_tidy(void)                               /* (main loop, before an edit) */
{
    if (ds_used < DS_HEAP * 5u / 8u && ds_n < DS_N * 5u / 8u)
        return;
    fm1_irq_off();
    ds_gc();
    fm1_irq_on();
}
#endif
#if FELUCCA_FLASH
#if BOARD_SMK37                                 /* (a store that is not ours reads as erased: owner.c) */
static int ows2_read(uint32_t off, void *d, uint32_t n) { if (ST_BLIND) { memset(d, 0xFF, n); return 0; } return st_read(ows2_base + off, d, n); }
#else
static int ows2_read(uint32_t off, void *d, uint32_t n) { return st_read(ows2_base + off, d, n); }
#endif
static int ows2_prog(uint32_t off, const void *src, uint32_t n) { return flash_ok && !own_held(OWN_MUSIC) ? st_prog(ows2_base + off, src, n) : -1; }
static int ows2_erase(uint32_t sec) { return flash_ok && !own_held(OWN_MUSIC) ? st_erase(ows2_base + sec * OWS2_SEC) : -1; }
#else                                           /* (host tests without the flash: a RAM image of the 8 sectors) */
static uint8_t ows2_img[OWS2_NSEC * OWS2_SEC];
static uint8_t ows2_img_ok;
static void ows2_img_init(void) { if (!ows2_img_ok) { memset(ows2_img, 0xFF, sizeof ows2_img); ows2_img_ok = 1; } }
static int ows2_read(uint32_t off, void *d, uint32_t n) { ows2_img_init(); memcpy(d, ows2_img + off, n); return 0; }
static int ows2_prog(uint32_t off, const void *src, uint32_t n)
{
    const uint8_t *q = src;
    uint32_t i;
    ows2_img_init();
    for (i = 0; i < n; i++)
        ows2_img[off + i] &= q[i];
    return 0;
}
static int ows2_erase(uint32_t sec) { ows2_img_init(); memset(ows2_img + sec * OWS2_SEC, 0xFF, OWS2_SEC); return 0; }
#endif
static uint32_t ows2_crc(const uint8_t *d, uint32_t n)   /* CRC-16/CCITT */
{
    uint32_t c = 0xFFFFu, i, k;
    for (i = 0; i < n; i++) {
        c ^= (uint32_t)d[i] << 8;
        for (k = 0; k < 8u; k++)
            c = c & 0x8000u ? ((c << 1) ^ 0x1021u) & 0xFFFFu : (c << 1) & 0xFFFFu;
    }
    return c;
}
static int ows2_newer(uint32_t a, uint32_t b) { return (uint16_t)(a - b) < 0x8000u && a != b; }   /* (generations wrap) */

/* the live bytes in sector q (the chunks the index uses there) */
static uint32_t ows2_live(uint32_t q)
{
    uint32_t i, j, n = 0;
    for (i = 0; i < OWS_N; i++)
        for (j = 0; j < ows2.s[i].n; j++)
            if ((uint32_t)(ows2.s[i].loc[j] >> 12) == q)
                n += OWS2_CHDR + ows2.s[i].len[j];
    return n;
}
/* a chunk found by the scan (in the buffer while it runs) */
typedef struct { uint8_t slot, part, np, sec; uint16_t gen, off, len; uint32_t seq; } ows2_seen_t;
#define OWS2_SEEN_MAX ((OWS_MAX - 1024u) / sizeof(ows2_seen_t))
/* power-on: the sectors' headers and chunks -> the index (a chunk's data checked against its CRC, in the buffer's
 * last 4 KB); a sector after a power cut in a copy, with nothing live, erased */
static void ows2_scan(void)
{
    uint8_t *b = ows2_buf(), h[OWS2_CHDR];
    ows2_seen_t *seen = (ows2_seen_t *)(void *)b;
    uint8_t *data = b + OWS_MAX;                    /* (4 KB after the list) */
    uint32_t q, ns = 0, i, j;
    memset(&ows2, 0, sizeof ows2);
    for (q = 0; q < ows2_nsec; q++) {
        uint32_t m, sq, o;
        (void)ows2_read(q * OWS2_SEC, h, 8);
        memcpy(&m, h, 4);
        memcpy(&sq, h + 4, 4);
        if (m != OWS2_MAGIC) {
            ows2.seq[q] = 0;                        /* (erased, or not ours: made the spare when needed) */
            ows2.used[q] = m == 0xFFFFFFFFu ? 0u : (uint16_t)OWS2_SEC;
            continue;
        }
        ows2.seq[q] = sq ? sq : 1u;
        for (o = OWS2_SHDR; o + OWS2_CHDR <= OWS2_SEC;) {
            uint32_t len;
            (void)ows2_read(q * OWS2_SEC + o, h, OWS2_CHDR);
            if (h[0] == 0xFFu)                      /* (the end: never written) */
                break;
            len = ows_rd16(h + 7);
            if (h[0] != OWS2_TAG || h[1] != 0u || !len || o + OWS2_CHDR + len > OWS2_SEC || h[2] >= OWS_N ||
                !h[4] || h[4] > OWS2_MAXP || h[3] >= h[4]) {
                o = OWS2_SEC;                       /* (a cut while writing: this sector takes nothing more) */
                break;
            }
            (void)ows2_read(q * OWS2_SEC + o + OWS2_CHDR, data, len);
            if (ows2_crc(data, len) == ows_rd16(h + 9) && ns < OWS2_SEEN_MAX) {
                ows2_seen_t *e = &seen[ns++];
                e->slot = h[2];
                e->part = h[3];
                e->np = h[4];
                e->gen = (uint16_t)ows_rd16(h + 5);
                e->sec = (uint8_t)q;
                e->off = (uint16_t)o;
                e->len = (uint16_t)len;
                e->seq = ows2.seq[q];
            }
            o += (OWS2_CHDR + len + 3u) & ~3u;
        }
        ows2.used[q] = (uint16_t)(o > OWS2_SEC ? OWS2_SEC : o);
    }
    for (i = 0; i < OWS_N; i++) {                   /* each slot: its newest generation with every chunk */
        ows2_slot_t *t = &ows2.s[i];
        for (j = 0; j < ns; j++) {
            const ows2_seen_t *e = &seen[j];
            uint32_t got = 0, k, p;
            if (e->slot != i || e->part || (t->gen && !ows2_newer(e->gen, t->gen)))
                continue;
            for (p = 0; p < e->np; p++)             /* (every part of that generation, the newest sector's copy) */
                for (k = 0; k < ns; k++)
                    if (seen[k].slot == i && seen[k].gen == e->gen && seen[k].part == p && seen[k].np == e->np &&
                        (!((got >> p) & 1u) || seen[k].seq > ows2.seq[t->loc[p] >> 12])) {
                        t->loc[p] = (uint32_t)seen[k].sec << 12 | seen[k].off;
                        t->len[p] = seen[k].len;
                        got |= 1u << p;
                    }
            if (got == (1u << e->np) - 1u) {
                t->gen = e->gen ? e->gen : 1u;
                t->n = e->np;
            } else if (!t->gen) {
                t->n = 0;
            }
        }
    }
    for (q = 0; q < ows2_nsec; q++) {               /* (a sector with nothing live while none is erased: a copy cut short) */
        uint32_t erased = 0;
        for (j = 0; j < ows2_nsec; j++)
            erased += !ows2.seq[j] && !ows2.used[j];
        if (erased)
            break;
        if (ows2.seq[q] && !ows2_live(q) && !ows2_erase(q)) {
            ows2.seq[q] = 0;
            ows2.used[q] = 0;
        }
    }
    ows2.ready = 1;
}
static void ows2_init(void)
{
    if (!ows2.ready)
        ows2_scan();
}
static uint32_t ows2_maxseq(void)
{
    uint32_t q, m = 0;
    for (q = 0; q < ows2_nsec; q++)
        m = ows2.seq[q] > m ? ows2.seq[q] : m;
    return m;
}
/* sector q (erased, or not ours: erased first) made a song sector. 0 = done */
static int ows2_format(uint32_t q)
{
    uint8_t h[8];
    uint32_t sq = ows2_maxseq() + 1u, m = OWS2_MAGIC;
    if (ows2.used[q] && ows2_erase(q))
        return 1;
    memcpy(h, &m, 4);
    memcpy(h + 4, &sq, 4);
    if (ows2_prog(q * OWS2_SEC, h, 8))
        return 1;
    ows2.seq[q] = sq;
    ows2.used[q] = OWS2_SHDR;
    return 0;
}
static uint32_t ows2_free(uint32_t q) { return ows2.seq[q] && ows2.used[q] + OWS2_CHDR + 4u <= OWS2_SEC ? OWS2_SEC - ows2.used[q] - OWS2_CHDR : 0u; }
static uint32_t ows2_nformatted(void)
{
    uint32_t q, n = 0;
    for (q = 0; q < ows2_nsec; q++)
        n += ows2.seq[q] != 0u;
    return n;
}
/* a chunk into sector q at its end: header (state unwritten), data, state. *loc its place. 0 = done */
static int ows2_put(uint32_t q, uint32_t slot, uint32_t part, uint32_t np, uint32_t gen, const uint8_t *d, uint32_t len,
                    uint32_t *loc)
{
    uint8_t h[OWS2_CHDR];
    uint32_t o = ows2.used[q];
    memset(h, 0xFF, sizeof h);
    h[0] = OWS2_TAG;
    h[2] = (uint8_t)slot;
    h[3] = (uint8_t)part;
    h[4] = (uint8_t)np;
    ows_wr16(h + 5, gen);
    ows_wr16(h + 7, len);
    ows_wr16(h + 9, ows2_crc(d, len));
    ows2.used[q] = (uint16_t)OWS2_SEC;              /* (a failure on the way: this sector takes nothing more) */
    if (ows2_prog(q * OWS2_SEC + o, h, OWS2_CHDR) || ows2_prog(q * OWS2_SEC + o + OWS2_CHDR, d, len))
        return 1;
    h[1] = 0;
    if (ows2_prog(q * OWS2_SEC + o + 1u, h + 1, 1))   /* committed */
        return 1;
    ows2.used[q] = (uint16_t)((o + OWS2_CHDR + len + 3u) & ~3u);
    if (ows2.used[q] > OWS2_SEC)
        ows2.used[q] = OWS2_SEC;
    *loc = q << 12 | o;
    return 0;
}
/* room back: the sector with the most dead bytes, its live chunks copied into the spare, then erased. 0 = done */
static int ows2_collect(void)
{
    uint32_t q, v = OWS2_NSEC, spare = OWS2_NSEC, dead = 0, i, j;
    uint8_t *data = ows2_buf() + OWS_MAX;
    for (q = 0; q < ows2_nsec; q++) {
        if (!ows2.seq[q]) {
            spare = spare == OWS2_NSEC ? q : spare;
            continue;
        }
        if (ows2.used[q] - OWS2_SHDR - ows2_live(q) + (ows2.used[q] == OWS2_SEC ? 64u : 0u) > dead || v == OWS2_NSEC) {
            if (ows2.used[q] > OWS2_SHDR + ows2_live(q)) {
                dead = ows2.used[q] - OWS2_SHDR - ows2_live(q) + (ows2.used[q] == OWS2_SEC ? 64u : 0u);
                v = q;
            }
        }
    }
    if (v == OWS2_NSEC || spare == OWS2_NSEC || ows2_format(spare))
        return 1;
    for (i = 0; i < OWS_N; i++)                     /* its live chunks into the spare (the same slot, part, generation) */
        for (j = 0; j < ows2.s[i].n; j++)
            if ((uint32_t)(ows2.s[i].loc[j] >> 12) == v) {
                uint32_t at = ows2.s[i].loc[j] & 0xFFFu, len = ows2.s[i].len[j];
                if (ows2_read(v * OWS2_SEC + at + OWS2_CHDR, data, len) ||
                    ows2_put(spare, i, j, ows2.s[i].n, ows2.s[i].gen, data, len, &ows2.s[i].loc[j]))
                    return 1;
            }
    if (ows2_erase(v))
        return 1;
    ows2.seq[v] = 0;
    ows2.used[v] = 0;
    return 0;
}
/* the record d (len bytes) as slot s's song, generation gen: chunks wherever there is room. 0 = done */
static int ows2_write(uint32_t s, const uint8_t *d, uint32_t len, uint32_t gen, ows2_slot_t *t)
{
    uint32_t done = 0, part = 0, tries = 0, q;
    uint32_t loc[OWS2_MAXP];
    uint16_t ln[OWS2_MAXP];
    uint32_t np;
    for (;;) {                                      /* enough room for it (the old copy still counted: kept until done) */
        uint32_t room = 0, best = 0, nf = ows2_nformatted();
        for (q = 0; q < ows2_nsec; q++) {
            room += ows2_free(q);
            best = ows2_free(q) > best ? ows2_free(q) : best;
        }
        if (nf < ows2_nsec - 1u)                    /* (sectors not yet used, the spare kept) */
            room += (ows2_nsec - 1u - nf) * (OWS2_SEC - OWS2_SHDR - OWS2_CHDR);
        np = (len + (OWS2_SEC - OWS2_SHDR - OWS2_CHDR) - 1u) / (OWS2_SEC - OWS2_SHDR - OWS2_CHDR);
        if (room >= len + (np + 1u) * 64u)
            break;
        if (++tries > OWS2_NSEC || ows2_collect())
            return 2;                               /* full */
    }
    {                                               /* the plan: each chunk's sector, the room taken counted as it goes */
        uint32_t f[OWS2_NSEC], fm[OWS2_NSEC], sec[OWS2_MAXP], nf = ows2_nformatted();
        for (q = 0; q < ows2_nsec; q++) {
            f[q] = ows2_free(q);
            fm[q] = ows2.seq[q] != 0u;
        }
        np = 0;
        while (done < len) {
            uint32_t best = OWS2_NSEC, fr = 0, n;
            for (q = 0; q < ows2_nsec; q++)
                if (fm[q] && f[q] > fr) {
                    fr = f[q];
                    best = q;
                }
            if ((best == OWS2_NSEC || fr < len - done) && nf < ows2_nsec - 1u)
                for (q = 0; q < ows2_nsec; q++)
                    if (!fm[q]) {                   /* a new sector (the spare kept): taken if it holds more */
                        if (OWS2_SEC - OWS2_SHDR - OWS2_CHDR > fr) {
                            fm[q] = 2u;
                            f[q] = OWS2_SEC - OWS2_SHDR - OWS2_CHDR;
                            nf++;
                            fr = f[q];
                            best = q;
                        }
                        break;
                    }
            if (best == OWS2_NSEC || fr < 16u || np >= OWS2_MAXP)
                return 2;
            n = len - done < fr ? len - done : fr;
            sec[np] = best;
            ln[np] = (uint16_t)n;
            f[best] = fr - n >= OWS2_CHDR + 4u ? fr - n - OWS2_CHDR - 3u : 0u;   /* (the next chunk's header, aligned) */
            np++;
            done += n;
        }
        for (q = 0; q < ows2_nsec; q++)            /* the new sectors made */
            if (fm[q] == 2u && ows2_format(q))
                return 1;
        for (part = 0, done = 0; part < np; part++) {
            if (ows2_put(sec[part], s, part, np, gen, d + done, ln[part], &loc[part]))
                return 1;
            done += ln[part];
        }
    }
    t->gen = (uint16_t)gen;
    t->n = (uint8_t)np;
    memcpy(t->loc, loc, sizeof loc);
    memcpy(t->len, ln, sizeof ln);
    return 0;
}
/* slot s's record -> the buffer; its length (0: none, or unreadable) */
static uint32_t ows2_get(uint32_t s, uint8_t *b)
{
    const ows2_slot_t *t = &ows2.s[s % OWS_N];
    uint32_t j, o = 0;
    for (j = 0; j < t->n; j++) {
        if (o + t->len[j] > OWS_MAX ||
            ows2_read((uint32_t)(t->loc[j] >> 12) * OWS2_SEC + (t->loc[j] & 0xFFFu) + OWS2_CHDR, b + o, t->len[j]))
            return 0;
        o += t->len[j];
    }
    return o;
}

/* -------------------------------------------------------------- the API --- */
/* (Dec 18, setlists: a song deleted from the computer) a deleted slot holds a 4-byte record, OWS_EMPTY, as a newer
 * generation: it stays live (so an older copy of the song still in the flash never comes back) and reads as empty */
#define OWS_EMPTY OWN_MAGIC('0')                 /* "OWS0" */
static int ows2_has(uint32_t s)
{
    const ows2_slot_t *t = &ows2.s[s % OWS_N];
    return t->gen && !(t->n == 1u && t->len[0] == 4u);
}
static int song_used(uint32_t s)
{
    ows2_init();
    return ows2_has(s);
}
/* slot s's name -> b (PROJ_NAME_LEN + 1); 0 = an empty slot */
static int song_name(uint32_t s, char *b)
{
    const ows2_slot_t *t;
    uint8_t nm[PROJ_NAME_LEN];
    b[0] = 0;
    ows2_init();
    t = &ows2.s[s % OWS_N];
    if (!ows2_has(s) || t->len[0] < 8u + PROJ_NAME_LEN ||
        ows2_read((uint32_t)(t->loc[0] >> 12) * OWS2_SEC + (t->loc[0] & 0xFFFu) + OWS2_CHDR + 8u, nm, PROJ_NAME_LEN))
        return ows2_has(s);
    proj_name_get(b, nm);
    return 1;
}
static int song_load(uint32_t s)                       /* 0: loaded */
{
    uint32_t n;
    s %= OWS_N;
    ows2_init();
    if (!ows2_has(s)) {
        ui_message("EMPTY SLOT");
        return 1;
    }
#if FM1SK_UI
    if ((ow_mout & 0x21u) == 0x21u && !song.g[G_CLOCK])
        lk_out = (uint8_t)(s + 1u);                    /* (LINK: the other device loads it too, ow_link.c) */
    lk_bad = 0;
#endif
    n = ows2_get(s, ows2_buf());
    if (!n || ows_restore(ows2_buf(), n)) {
        ows2_done();
        ui_message("LOAD ERROR");
        return 1;
    }
    ows2_done();
#if FM1SK_UI
    ow_play_reset();
#endif
    proj_cur = (uint8_t)s;
    pat_from_set(0);
    return 0;
}
/* the music as it is now -> slot s, named name (0: the current name). 0 saved, else refused or failed */
static int song_save_as(uint32_t s, const char *name)
{
    uint8_t *rec = ows2_buf();
    uint32_t n, gen;
    int rc;
    ows2_slot_t t;
    s %= OWS_N;
    ows2_init();
    if (transport_busy()) {                            /* (a flash erase silences the audio: as project_save_as) */
        ui_message("STOP TO SAVE");
        return 1;
    }
    proj_wire_gen++;
    n = ows_capture(rec, OWS_MAX);
    if (!n) {
        ows2_done();
        ui_message("SONG TOO BIG");
        return 2;
    }
    if (name) {                                         /* (the name: in the record, 0-padded) */
        memset(rec + 8u, 0, PROJ_NAME_LEN);
        memcpy(rec + 8u, name, str_len(name) < PROJ_NAME_LEN ? str_len(name) : PROJ_NAME_LEN);
    }
    gen = ows2.s[s].gen ? (uint32_t)(uint16_t)(ows2.s[s].gen + 1u) : 1u;
    if (!gen)
        gen = 1u;
    memset(&t, 0, sizeof t);
    rc = ows2_write(s, rec, n, gen, &t);
    if (rc) {
        ui_message(rc == 2 ? "SONGS FULL" : "SAVE ERROR");
        ows2_scan();                                   /* (the index again from the flash, now: not later, mid-draw,
                                                        * as the buffer is the screen's canvas) */
        ows2_done();
        return 2;
    }
    ows2.s[s] = t;                                     /* (the old chunks: dead, their room back when needed) */
    proj_name_get(proj_name, rec + 8u);
    proj_cur = (uint8_t)s;
    pat_from_set(0);
    proj_kept_now();
    ows2_done();
    ui_message("SAVED");
    return 0;
}
static int song_save(uint32_t s) { return song_save_as(s, 0); }
/* (Dec 18) slot s emptied: OWS_EMPTY as its newest generation. 0 done (or already empty), else failed */
static int song_delete(uint32_t s)
{
    uint8_t rec[4];
    uint32_t gen, m = OWS_EMPTY;
    ows2_slot_t t;
    s %= OWS_N;
    ows2_init();
    if (!ows2_has(s))
        return 0;
    memcpy(rec, &m, 4);
    gen = (uint32_t)(uint16_t)(ows2.s[s].gen + 1u);
    if (!gen)
        gen = 1u;
    memset(&t, 0, sizeof t);
    if (ows2_write(s, rec, 4u, gen, &t)) {
        ows2_scan();
        ows2_done();
        return 1;
    }
    ows2.s[s] = t;
    if (proj_cur == s)
        proj_cur = PROJ_NO_SLOT;                       /* (the music stays; it has no slot now) */
    ows2_done();
    return 0;
}
/* the slot whose song is this record, byte for byte; OWS_N: none (project.c autosave_boot). But for the track selected,
 * CLOCK IN and a tempo followed (Dec 30: they are no change to the song, project.c proj_changed) */
static uint32_t song_same(const uint8_t *r, uint32_t n)
{
    uint32_t s, i, g = 8u + PROJ_NAME_LEN;
    uint8_t *b = ows2_buf();
    ows2_init();
    for (s = 0; s < OWS_N; s++) {
        uint32_t l = 0;
        for (i = 0; i < ows2.s[s].n; i++)
            l += ows2.s[s].len[i];
        if (!ows2_has(s) || l != n || ows2_get(s, b) != n)
            continue;
        b[7] = r[7];
        memcpy(b + g + 2u * G_CLOCK, r + g + 2u * G_CLOCK, 2);
        if (r[g + 2u * G_CLOCK])
            memcpy(b + g + 2u * G_BPM, r + g + 2u * G_BPM, 2);
        if (!memcmp(b, r, n))
            break;
    }
    ows2_done();
    return s;
}
/* the songs' room: used and total bytes (the hold-SEQ memory) */
static void song_room(uint32_t *used, uint32_t *total)
{
    uint32_t i, j;
    ows2_init();
    *used = 0;
    for (i = 0; i < OWS_N; i++)
        for (j = 0; j < ows2.s[i].n; j++)
            *used += ows2.s[i].len[j];
    *total = (ows2_nsec - 1u) * (OWS2_SEC - OWS2_SHDR - OWS2_CHDR);
}

/* power-on (persist_boot, for i 0..3): i 0 builds the index; if the area still holds the old packs (or Felucca's
 * projects), their songs move into the new store first (read into RAM, the sectors erased, written again) */
/* (Dec 16) the first start after the store moved: the old area's songs written into the new one, each slot as it was
 * (its generation kept); the old area left as it is (a copy to go back to). Nothing to do once the new area holds a
 * song sector. The record read from the old area waits past the buffer's working part (old records: 11 KB at most) */
static void ows_move_area(void)
{
#if FELUCCA_FLASH
    uint32_t q, k, m, found = 0;
    uint8_t *rec;
    ows2_base = OWS2_BASE_NEW;
    ows2_nsec = OWS2_NSEC;
    for (q = 0; q < OWS2_NSEC; q++) {
        (void)ows2_read(q * OWS2_SEC, &m, 4);
        found += m == OWS2_MAGIC;
    }
    if (found)
        return;
    for (k = 0; k < OWS_N; k++) {
        uint32_t n, g;
        ows2_slot_t t;
        ows2_base = OWS2_BASE_OLD;
        ows2_nsec = OWS2_NSEC_OLD;
        ows2_scan();
        if (!ows2.s[k].gen)
            continue;
        g = ows2.s[k].gen;
        rec = ows2_buf() + OWS_MAX + OWS2_SEC;
        n = ows2_get(k, ows2_buf());
        if (!n || n > sizeof cv_px - OWS_MAX - OWS2_SEC)
            continue;
        memcpy(rec, ows2_buf(), n);
        ows2_base = OWS2_BASE_NEW;
        ows2_nsec = OWS2_NSEC;
        ows2_scan();
        memset(&t, 0, sizeof t);
        (void)ows2_write(k, rec, n, g, &t);
    }
    ows2_base = OWS2_BASE_NEW;
    ows2_nsec = OWS2_NSEC;
    ows2_done();
#endif
}
static void ows_boot_pack(uint32_t i)
{
#if FELUCCA_FLASH
    uint32_t k, q, old = 0, ours = 0;
    uint8_t h[4];
    if (i)
        return;
    if (!OWN_IS_HL || BOARD_SMK37) {                   /* (the old area is Hyperlands' and Felucca's: another
                                                        * firmware neither reads nor clears it) */
        ows2.ready = 0;
        ows2_init();
        return;
    }
    ows2_base = OWS2_BASE_OLD;                         /* (Dec 16: the old area first, as before; then moved over) */
    ows2_nsec = OWS2_NSEC_OLD;
    for (q = 0; q < ows2_nsec; q++) {
        uint32_t m;
        (void)ows2_read(q * OWS2_SEC, h, 4);
        memcpy(&m, h, 4);
        ours += m == OWS2_MAGIC;
        old += m != OWS2_MAGIC && m != 0xFFFFFFFFu;
    }
    if (old && !ours) {                                /* the old packs: into RAM (proj_slot), then into the store */
        for (k = 0; k < OWS_OBJ; k++) {
            uint8_t *p = ows_pack(k);
            int n;
            memset(p, 0, PROJ_STORE_SIZE);
            n = st_load(OBJ_PROJECT0 + k, p, PROJ_STORE_SIZE);
            if (n > 0 && ows_pack_count(p))
                continue;
            proj_wire_gen++;
            n = st_load(OBJ_PROJECT0 + k, &proj_wire, sizeof proj_wire);
            memset(p, 0, PROJ_STORE_SIZE);
            if (n > 0 && proj_import(&proj_scratch, &proj_wire, n)) {   /* (a Felucca project: song U0(k+1)) */
                const step_t *st[NTRK];
                uint32_t t, len;
                proj_bound(&proj_scratch);
                for (t = 0; t < NTRK; t++) {
                    st[t] = proj_scratch.t[t].step;
                    if (proj_scratch.t[t].p[P_SLEN] > NSTEP)
                        proj_scratch.t[t].p[P_SLEN] = NSTEP;
                }
                len = ows_encode(p + OWS_PACK_HDR + OWS_REC_HDR, PROJ_STORE_SIZE - OWS_PACK_HDR - OWS_REC_HDR, &proj_scratch, st);
                if (len) {
                    memcpy(p, &(uint32_t){OWS_PACK}, 4);
                    p[4] = 1;
                    p[5] = (uint8_t)k;
                    ows_wr16(p + 6, 1);
                    ows_wr16(p + 8, len);
                }
            }
        }
        for (q = 0; q < ows2_nsec; q++)
            (void)ows2_erase(q);
        memset(&ows2, 0, sizeof ows2);
        ows2.ready = 1;
        for (k = 0; k < OWS_OBJ; k++) {                /* each record, the newest of a slot (records: slot, gen, len) */
            const uint8_t *p = ows_pack(k);
            uint32_t n = ows_pack_count(p), o = OWS_PACK_HDR, j;
            for (j = 0; j < n && o + OWS_REC_HDR <= PROJ_STORE_SIZE; j++) {
                uint32_t sl = p[o], g = ows_rd16(p + o + 1u), l = ows_rd16(p + o + 3u);
                ows2_slot_t t;
                if (o + OWS_REC_HDR + l > PROJ_STORE_SIZE)
                    break;
                memset(&t, 0, sizeof t);
                if (sl < OWS_N && (!ows2.s[sl].gen || ows2_newer(g ? g : 1u, ows2.s[sl].gen)) &&
                    !ows2_write(sl, p + o + OWS_REC_HDR, l, g ? g : 1u, &t))
                    ows2.s[sl] = t;
                o += OWS_REC_HDR + l;
            }
        }
    }
    ows_move_area();
#endif
    ows2.ready = 0;
    ows2_init();
}
#endif /* FM1SK_SONG */

