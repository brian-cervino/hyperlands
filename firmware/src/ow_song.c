/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): songs of 1..32 bars in 16 slots (U01..U16), included by project.c (FM1SK_SONG).
 *
 * A song is what a project holds (project_capture: every track's sound, values, FM6 patch, the song's values, MIDI IN
 * channels, automation, the name) and each track's steps up to its LEN (TSTEP: 32 bars), in a compact record (OWS1):
 * a run of empty, rest or tie steps is one byte; a step with something in it is a mask of its non-zero bytes and those
 * bytes. A typical 4-bar song is ~0.7 KB.
 *
 * Where: the four project objects (storage.c OBJ_PROJECT0..3, each an A/B sector pair, 3840 bytes of payload: 15 KB),
 * each a pack (OWSP) of records (slot, generation, length, the song). A save rewrites one pack with the song in it (a
 * power cut leaves that pack as it was: storage.c); a song that no longer fits where it was goes to another pack
 * first (a newer generation), then leaves the old one (a cut between the two: both copies, the newer loads). The
 * packs live in RAM (proj_slot, which held the four projects). Felucca's projects found there at power-on become
 * songs U01..U04 (their first 4 bars, as they were). The autosave (project.c) stores an OWS1 record too.
 * Loading: the record into a project_t (the first 4 bars: NSTEP), project_restore_runtime as a project load, then the
 * bars past 4 straight into the tracks. */
#if FM1SK_SONG
#define OWS_MAGIC 0x3153574Fu                  /* "OWS1": a song */
#define OWS_PACK 0x5053574Fu                   /* "OWSP": a flash object of songs */
#define OWS_N 16u                              /* slots U01..U16 */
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
static uint32_t ows_steps_put(uint8_t *b, uint32_t max, const step_t *s, uint32_t n)
{
    uint32_t i = 0, o = 0;
    while (i < n) {
        step_t c = ows_canon(&s[i]);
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
/* the song p (and its steps: steps[k] each track's, its LEN of them) -> b (max bytes); returns its length, 0 = too
 * big or a value the record cannot hold. Layout: magic, version, np, ng, sel, name (12), song values (ng x 2), MIDI IN
 * channels (NTRK), per track: engine, preset, flags (1: an FM6 patch follows), LEN (2), np bits (a value not 0), those
 * values (+64), [the patch], its steps; the automation (on, count, count x 3) */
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
        n = ows_steps_put(b + o, max - o, steps[k], len);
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
    proj_kept_now();
    return 0;
}

/* ----------------------------------------------------------------- packs --- */
static uint8_t *ows_pack(uint32_t i) { return proj_slot[i % OWS_OBJ].raw; }
static uint32_t ows_pack_count(const uint8_t *p)
{
    uint32_t m;
    memcpy(&m, p, 4);
    return m == OWS_PACK ? p[4] : 0u;
}
/* the end of pack p's records (its used bytes) */
static uint32_t ows_pack_end(const uint8_t *p)
{
    uint32_t n = ows_pack_count(p), o = OWS_PACK_HDR, i;
    for (i = 0; i < n && o + OWS_REC_HDR <= PROJ_STORE_SIZE; i++)
        o += OWS_REC_HDR + ows_rd16(p + o + 3u);
    return n ? o : OWS_PACK_HDR;
}
/* slot s's record: its pack (*pk) and offset (*off) in it; the newest generation of any copy. 0 = none */
static int ows_find(uint32_t s, uint32_t *pk, uint32_t *off)
{
    uint32_t i, j, best = 0, found = 0;
    for (i = 0; i < OWS_OBJ; i++) {
        const uint8_t *p = ows_pack(i);
        uint32_t n = ows_pack_count(p), o = OWS_PACK_HDR;
        for (j = 0; j < n && o + OWS_REC_HDR <= PROJ_STORE_SIZE; j++) {
            uint32_t g = ows_rd16(p + o + 1u), l = ows_rd16(p + o + 3u);
            if (o + OWS_REC_HDR + l > PROJ_STORE_SIZE)
                break;
            if (p[o] == s && (!found || (uint16_t)(g - best) < 0x8000u)) {
                best = g;
                *pk = i;
                *off = o;
                found = 1;
            }
            o += OWS_REC_HDR + l;
        }
    }
    return found;
}
/* pack i as it would be without slot s (into d, PROJ_STORE_SIZE bytes); returns its length */
static uint32_t ows_pack_without(uint8_t *d, uint32_t i, uint32_t s)
{
    const uint8_t *p = ows_pack(i);
    uint32_t n = ows_pack_count(p), o = OWS_PACK_HDR, w = OWS_PACK_HDR, c = 0, j;
    for (j = 0; j < n && o + OWS_REC_HDR <= PROJ_STORE_SIZE; j++) {
        uint32_t l = ows_rd16(p + o + 3u);
        if (o + OWS_REC_HDR + l > PROJ_STORE_SIZE)
            break;
        if (p[o] != s) {
            memcpy(d + w, p + o, OWS_REC_HDR + l);   /* (d: another buffer than the pack) */
            w += OWS_REC_HDR + l;
            c++;
        }
        o += OWS_REC_HDR + l;
    }
    memcpy(d, &(uint32_t){OWS_PACK}, 4);
    d[4] = (uint8_t)c;
    return w;
}
/* d (len bytes) becomes pack i (flash, then RAM). 0 = done */
static int ows_pack_write(uint32_t i, const uint8_t *d, uint32_t len)
{
#if FELUCCA_FLASH
    if (flash_ok && st_save(OBJ_PROJECT0 + (i % OWS_OBJ), d, len))
        return 1;
#endif
    memset(ows_pack(i), 0, PROJ_STORE_SIZE);
    memcpy(ows_pack(i), d, len);
    return 0;
}

/* -------------------------------------------------------------- the API --- */
static int song_used(uint32_t s)
{
    uint32_t pk, off;
    return ows_find(s % OWS_N, &pk, &off);
}
/* slot s's name -> b (PROJ_NAME_LEN + 1); 0 = an empty slot */
static int song_name(uint32_t s, char *b)
{
    uint32_t pk, off;
    b[0] = 0;
    if (!ows_find(s % OWS_N, &pk, &off))
        return 0;
    proj_name_get(b, ows_pack(pk) + off + OWS_REC_HDR + 8u);
    return 1;
}
static void song_load(uint32_t s)
{
    uint32_t pk, off;
    s %= OWS_N;
    if (!ows_find(s, &pk, &off)) {
        ui_message("EMPTY SLOT");
        return;
    }
    if (ows_restore(ows_pack(pk) + off + OWS_REC_HDR, ows_rd16(ows_pack(pk) + off + 3u))) {
        ui_message("LOAD ERROR");
        return;
    }
    proj_cur = (uint8_t)s;
    pat_from_set(0);
}
/* the music as it is now -> slot s, named name (0: the current name). 0 saved, else refused or failed */
static int song_save_as(uint32_t s, const char *name)
{
    uint8_t *rec = proj_wire_u.raw, *d = (uint8_t *)(void *)&proj_scratch;
    uint32_t n, pk, off, i, have, gen = 1, target = OWS_OBJ;
    s %= OWS_N;
    if (transport_busy()) {                            /* (a flash erase silences the audio: as project_save_as) */
        ui_message("STOP TO SAVE");
        return 1;
    }
    proj_wire_gen++;
    n = ows_capture(rec + OWS_REC_HDR, PROJ_STORE_SIZE - OWS_PACK_HDR - OWS_REC_HDR);
    if (!n) {
        ui_message("SONG TOO BIG");
        return 2;
    }
    if (name) {                                         /* (the name: in the record, 0-padded) */
        memset(rec + OWS_REC_HDR + 8u, 0, PROJ_NAME_LEN);
        memcpy(rec + OWS_REC_HDR + 8u, name, str_len(name) < PROJ_NAME_LEN ? str_len(name) : PROJ_NAME_LEN);
    }
    have = ows_find(s, &pk, &off);
    if (have)
        gen = ows_rd16(ows_pack(pk) + off + 1u) + 1u;
    rec[0] = (uint8_t)s;
    ows_wr16(rec + 1u, gen);
    ows_wr16(rec + 3u, n);
    /* where: its own pack when it fits there (without its old copy), else the pack with the most room */
    if (have && ows_pack_without(d, pk, s) + OWS_REC_HDR + n <= PROJ_STORE_SIZE)
        target = pk;
    else {
        uint32_t best = 0;
        for (i = 0; i < OWS_OBJ; i++) {
            uint32_t room = PROJ_STORE_SIZE - ows_pack_end(ows_pack(i));
            if (i != (have ? pk : OWS_OBJ) && room >= OWS_REC_HDR + n && room > best) {
                best = room;
                target = i;
            }
        }
    }
    if (target == OWS_OBJ) {
        ui_message("SONGS FULL");
        return 2;
    }
    {
        uint32_t w = ows_pack_without(d, target, s);   /* (target: no copy of s, or its own pack without it) */
        memcpy(d + w, rec, OWS_REC_HDR + n);
        d[4]++;
        if (ows_pack_write(target, d, w + OWS_REC_HDR + n)) {
            ui_message("SAVE ERROR");
            return 2;
        }
    }
    if (have && target != pk) {                        /* the old copy out of its pack (a cut before: the newer loads) */
        uint32_t w = ows_pack_without(d, pk, s);
        (void)ows_pack_write(pk, d, w);
    }
    proj_name_get(proj_name, rec + OWS_REC_HDR + 8u);
    proj_cur = (uint8_t)s;
    pat_from_set(0);
    proj_kept_now();
    ui_message("SAVED");
    return 0;
}
static int song_save(uint32_t s) { return song_save_as(s, 0); }

/* power-on: pack i from flash into RAM; a Felucca project there becomes song U0(i+1) (its first 4 bars) */
static void ows_boot_pack(uint32_t i)
{
#if FELUCCA_FLASH
    uint8_t *p = ows_pack(i);
    int n;
    memset(p, 0, PROJ_STORE_SIZE);
    n = st_load(OBJ_PROJECT0 + i, p, PROJ_STORE_SIZE);
    if (n > 0 && ows_pack_count(p))
        return;
    proj_wire_gen++;
    n = st_load(OBJ_PROJECT0 + i, &proj_wire, sizeof proj_wire);
    memset(p, 0, PROJ_STORE_SIZE);
    if (n > 0 && proj_import(&proj_scratch, &proj_wire, n)) {   /* (an older project: kept until a save rewrites it) */
        const step_t *st[NTRK];
        uint32_t k, len;
        proj_bound(&proj_scratch);
        for (k = 0; k < NTRK; k++) {
            st[k] = proj_scratch.t[k].step;
            if (proj_scratch.t[k].p[P_SLEN] > NSTEP)
                proj_scratch.t[k].p[P_SLEN] = NSTEP;
        }
        len = ows_encode(p + OWS_PACK_HDR + OWS_REC_HDR, PROJ_STORE_SIZE - OWS_PACK_HDR - OWS_REC_HDR, &proj_scratch, st);
        if (len) {
            memcpy(p, &(uint32_t){OWS_PACK}, 4);
            p[4] = 1;
            p[5] = (uint8_t)i;
            ows_wr16(p + 6, 1);
            ows_wr16(p + 8, len);
        }
    }
#else
    (void)i;
#endif
}
#endif /* FM1SK_SONG */
