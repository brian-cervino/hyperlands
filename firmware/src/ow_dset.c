/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 28, the user: "applying accents, etc. on drums applies it to all drums on that step"): each drum of a
 * step with its own accent, roll, chance and velocity (included by seq.c).
 *
 * A step (core.h step_t) holds one roll, chance and velocity for all it plays, and one accent for the drums that are
 * notes of it (the kit's own 8 have theirs: acc). Where a step's drums differ, what differs is kept here: a set, an entry
 * of 3 bytes for each drum that is not plain (x1, 100 %, the step's velocity, no accent), and the step's chance byte says
 * which set (DS_FIRST + its number: values no chance or condition uses). Everything that copies, compares, clears or puts
 * back steps works as before: the number goes with the step. The same set is kept once, so a roll repeated in 64 bars
 * takes one; sets no step uses any more go when room is needed (ow_song.c ds_gc). Steps with no difference are as they
 * always were, and play through the same code.
 *
 * Changing it (ds_put) moves sets the audio interrupt reads: with the interrupts off, or in it (live recording). */
#define DS_FIRST (COND_FIRST + NCOND)                    /* 113 .. 255 */
#define DS_N (256u - DS_FIRST)
#define DS_HEAP 1024u
static uint8_t ds_heap[DS_HEAP] __attribute__((section(".pool")));   /* the sets one after another: entries, 3 bytes each: note | accent
                                                          * << 7, chance | (roll - 1) bit 0 << 7, velocity | bit 1 << 7 */
static uint16_t ds_used;                                 /* its bytes */
static uint8_t ds_n;                                     /* its sets (an empty one: 0 entries, a place to use again) */
typedef struct { uint8_t note, acc, chance, roll, vel; } ds_hit_t;   /* a drum as it plays (chance: as step_t's) */
typedef struct { uint8_t n; ds_hit_t h[4u + NLANE]; } ds_step_t;

static int ds_on(const step_t *s) { return s->probability >= DS_FIRST; }
static const uint8_t *ds_find(uint32_t i)                /* set i, 0 none */
{
    const uint8_t *p = ds_heap;
    if (i >= ds_n)
        return 0;
    while (i--)
        p += 1u + 3u * p[0];
    return p;
}
static int ds_is_hit(uint32_t note) { return note == DRUM_LANE_NOTE[drum_lane(note) % NLANE]; }

/* the drums of step s, each with what it plays: its notes, then its hits */
static void ds_open(const step_t *s, ds_step_t *d)
{
    const uint8_t *q = ds_on(s) ? ds_find(s->probability - DS_FIRST) : 0;
    uint32_t i, j, all = s->flags & SF_ACCENT, on = (uint32_t)ds_on(s);
    d->n = 0;
    for (i = 0; i < 4u + NLANE; i++) {
        ds_hit_t *h = &d->h[d->n];
        if (i < 4u ? i >= s->n : !((s->hit >> (i - 4u)) & 1u))
            continue;
        h->note = i < 4u ? s->note[i] & 127u : DRUM_LANE_NOTE[i - 4u];
        for (j = 0; j < d->n && d->h[j].note != h->note; j++)
            ;
        if (j < d->n)                                    /* (a note and its hit both: one drum) */
            continue;
        h->acc = (uint8_t)(all || (i >= 4u && ((s->acc >> (i - 4u)) & 1u)));
        h->chance = on ? 0u : s->probability;
        h->roll = (uint8_t)(on ? 1u : step_ratchet(s));
        h->vel = s->vel ? s->vel : 96u;
        for (j = 0; q && j < q[0]; j++) {
            const uint8_t *e = q + 1u + 3u * j;
            if ((e[0] & 127u) != h->note)
                continue;
            h->acc = e[0] >> 7;
            h->chance = e[1] & 127u;
            h->roll = (uint8_t)(1u + (e[1] >> 7) + 2u * (e[2] >> 7));
            h->vel = e[2] & 127u;
        }
        d->n++;
    }
}

/* the number of the set of n entries at e: one there already, else a new one; -1: no room (spare: bytes to leave) */
static int32_t ds_put(const uint8_t *e, uint32_t n, uint32_t spare)
{
    uint8_t *p = ds_heap, *hole = 0;
    uint32_t i, k = 0;
    for (i = 0; i < ds_n; i++, p += 1u + 3u * p[0]) {
        if (p[0] == n && !memcmp(p + 1, e, 3u * n))
            return (int32_t)i;
        if (!p[0] && !hole) {
            hole = p;
            k = i;
        }
    }
    if (ds_used + 1u + 3u * n + spare > DS_HEAP || (!hole && (ds_n >= DS_N || (spare && ds_n >= DS_N * 2u / 3u))))
        return -1;
    if (hole) {
        for (p = ds_heap + ds_used; p-- > hole + 1; )     /* (no memmove on the chip) */
            p[3u * n] = *p;
        ds_used = (uint16_t)(ds_used + 3u * n);
    } else {
        hole = ds_heap + ds_used;
        k = ds_n++;
        ds_used = (uint16_t)(ds_used + 1u + 3u * n);
    }
    hole[0] = (uint8_t)n;
    memcpy(hole + 1, e, 3u * n);
    return (int32_t)k;
}

/* step s plays the drums d (at least one; at most 4 that are notes), written the plainest way: no set unless they
 * differ. Its time, slide and nudge stay. 0: no room, the step is as it was */
static int ds_close(step_t *s, const ds_step_t *d, uint32_t spare)
{
    uint8_t e[3u * (4u + NLANE)], note[4] = {0, 0, 0, 0};
    uint32_t i, j, n = 0, k = 0, hit = 0, acc = 0, nacc = 0, all = 1, same = 1, best = 0;
    int32_t set = -1;
    const ds_hit_t *h = d->h;
    uint8_t vel = h[0].vel;
    for (i = 0; i < d->n; i++) {
        uint32_t c = 0;
        if (ds_is_hit(h[i].note)) {
            j = 1u << drum_lane(h[i].note) % NLANE;
            hit |= j;
            acc |= h[i].acc ? j : 0u;
        } else if (n < 4u) {
            note[n++] = h[i].note;
            nacc |= h[i].acc;
        }
        all &= h[i].acc != 0u;
        same &= h[i].roll == h[0].roll && h[i].chance == h[0].chance && h[i].vel == h[0].vel;
        for (j = 0; j < d->n; j++)                       /* (the step's velocity: what most of them have) */
            c += h[j].vel == h[i].vel;
        if (c > best) {
            best = c;
            vel = h[i].vel;
        }
    }
    if (!same || (nacc && !all)) {
        for (i = 0; i < d->n; i++)
            if (h[i].roll > 1u || h[i].chance || h[i].vel != vel || (h[i].acc && !ds_is_hit(h[i].note))) {
                e[k++] = (uint8_t)(h[i].note | (h[i].acc ? 128u : 0u));
                e[k++] = (uint8_t)(h[i].chance | ((h[i].roll - 1u) & 1u) << 7);
                e[k++] = (uint8_t)(h[i].vel | ((h[i].roll - 1u) & 2u) << 6);
            }
        if ((set = ds_put(e, k / 3u, spare)) < 0)
            return 0;
    }
    memcpy(s->note, note, 4);
    s->n = (uint8_t)n;
    s->hit = (uint8_t)hit;
    s->acc = (uint8_t)acc;
    s->vel = vel;
    s->flags &= (uint8_t)~SF_ACCENT;
    if (set < 0 && nacc)                                 /* (every drum: the step's accent) */
        s->flags |= SF_ACCENT;
    step_set_ratchet(s, set < 0 ? h[0].roll : 1u);
    s->probability = (uint8_t)(set < 0 ? h[0].chance : DS_FIRST + (uint32_t)set);
    return 1;
}
