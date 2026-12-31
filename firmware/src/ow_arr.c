/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 16): song mode. A song is its bars (up to 64 a track) plus, optionally, an arrangement: up to 8
 * SECTIONS (a start bar and a length in bars, and a name from a list) and up to 32 ROWS played in order (a section, how
 * many times, which tracks are muted), then its END (STOP or FROM TOP; NEXT, a setlist's, later: it stops).
 *
 *
 * What PLAY plays: SONG (the arrangement; the default once there is one) or SEQ (all the bars, round and round, as
 * before), chosen on the song view's ARRANGE page; LOOP (one section going round, from hold HOME) on top of either.
 *
 * The player (audio side): each track's step counter runs as always; while the arrangement plays (SONG, or a LOOP),
 * the step a track moves on to is the arrangement's: its own count of steps since PLAY (ar.ss) gives the song bar and
 * the step in it, the song bar's material bar (ar.mbar) is decided once a bar by the first track to reach it (ar_bar),
 * and the track plays that bar's step (wrapped by its own LEN). Every track has 16 steps a bar, so they stay together.
 * Jumps, REPEAT and LOOP take effect at the next bar line. Row mutes add to the user's (ow_quiet). */
#define ARR_NSEC 8u
#define ARR_NROW 32u
enum { ARR_SONG, ARR_SEQ };                              /* arr.mode (zero: SONG, the default) */
enum { ARR_STOP, ARR_TOP, ARR_NEXT };                    /* arr.end */
typedef struct { uint8_t start, len, name, pad; } arr_sec_t;   /* bars (0-based start, 1..64 long; len 0: unused) */
typedef struct { uint8_t sec, rep, mute, flags; } arr_row_t;   /* sec 0..7, rep 1..16, mute bit k: track k muted;
                                                                * flags: ARR_FFILL */
#define ARR_FFILL 1u                                     /* (Dec 16, round 2) the drums fill into the row's last bar */
typedef struct {
    arr_sec_t sec[ARR_NSEC];
    arr_row_t row[ARR_NROW];
    uint8_t nrow, end, mode, pad;
} arr_t;
static arr_t arr;                                        /* the song's (saved with it: ow_song.c) */
static const char *const ARR_NAMES[] = {"INTRO", "VERSE", "PRE", "CHORUS", "BRIDGE", "BREAK", "DROP", "BUILD", "SOLO",
                                        "HOOK", "INSTR", "OUTRO"};
#define ARR_NNAMES (sizeof ARR_NAMES / sizeof ARR_NAMES[0])
static const char ARR_LETTER[ARR_NSEC] = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H'};

static struct {
    uint32_t ss[NTRK];                                   /* each track's steps since PLAY (or since the player took over) */
    uint32_t bar;                                        /* the song bar mapped last (counted from 0) */
    uint8_t on;                                          /* the player has the tracks */
    uint8_t row, rep, sbar, mbar;                        /* where it is: row, its repeat (0..), the bar in the section,
                                                          * the material bar */
    uint8_t loop, lsec;                                  /* LOOP: on; the section it holds (in SEQ: the bar's) */
    volatile uint8_t extra;                              /* REPEAT: extra passes of the section to come */
    volatile uint8_t qrow;                               /* a jump to row qrow - 1 at the next bar line (0: none) */
    volatile uint8_t qloop;                              /* LOOP pressed: 1 on, 2 off (at the next bar line) */
    volatile uint8_t end;                                /* the song ended (STOP): the sequencer stops */
    volatile uint8_t mute;                               /* the playing row's mutes */
    volatile uint8_t autofill;                           /* (round 2) a row's FILL is due: its last bar began */
    volatile uint8_t gonext;                             /* (round 2) END NEXT: the song ended, the next one loads */
#if BOARD_SMK37
    volatile uint8_t qsec;                               /* a part asked for (+ 1) that plays by itself: from the next bar line it
                                                          * goes round until another is asked for (no arrangement, or none of
                                                          * its rows plays that part) */
    uint8_t alone;                                       /* .. it is playing: ar.lsec, whatever the rows say */
#endif
} ar;
#if BOARD_SMK37
#define AR_ALONE ar.alone
#define AR_QSEC ar.qsec
#else
#define AR_ALONE 0u
#define AR_QSEC 0u
#endif

static const arr_sec_t *arr_sec(uint32_t s) { return &arr.sec[s % ARR_NSEC]; }
static int arr_sec_used(uint32_t s) { return arr.sec[s % ARR_NSEC].len != 0u; }
/* (Dec 29) the first row from r on whose section is still in use (nrow: none). A row whose section was taken away played
 * one bar of nothing in particular: the player passes over it, and arr_prune takes it out */
static uint32_t arr_from(uint32_t r)
{
    while (r < arr.nrow && !arr_sec_used(arr.row[r].sec))
        r++;
    return r < arr.nrow ? r : arr.nrow;
}
static int arr_has(void) { return arr_from(0) < arr.nrow; }
/* the section a material bar lies in (the first defined that holds it), -1 none */
static int32_t arr_sec_of(uint32_t bar)
{
    uint32_t s;
    for (s = 0; s < ARR_NSEC; s++)
        if (arr.sec[s].len && bar >= arr.sec[s].start && bar < (uint32_t)arr.sec[s].start + arr.sec[s].len)
            return (int32_t)s;
    return -1;
}
/* the song's length in bars (the arrangement played once) */
static uint32_t arr_bars(void)
{
    uint32_t r, n = 0;
    for (r = 0; r < arr.nrow; r++)
        n += (uint32_t)arr_sec(arr.row[r].sec)->len * (arr.row[r].rep ? arr.row[r].rep : 1u);
    return n;
}
static void arr_defaults(void)
{
    memset(&arr, 0, sizeof arr);
}
/* PLAY plays the arrangement: SONG chosen and rows in it */
static int arr_song(void) { return arr.mode == ARR_SONG && arr_has(); }

/* the section the player is in (row's, or LOOP's when it holds one outside the rows) */
static uint32_t ar_cur_sec(void) { return AR_ALONE || (ar.loop && !arr_song()) ? ar.lsec : arr.row[ar.row % ARR_NROW].sec; }
#if BOARD_SMK37
static void ar_take_sec(void)                            /* the part asked for, from its start, round and round */
{
    ar.lsec = (uint8_t)((ar.qsec - 1u) % ARR_NSEC);
    ar.qsec = 0;
    ar.qrow = 0;
    ar.alone = ar.loop = 1;
    ar.extra = 0;
    ar.rep = ar.sbar = 0;
}
#endif
/* a new song bar: where the arrangement goes (once a bar, audio side) */
static void ar_bar(int first)
{
    const arr_sec_t *s;
    uint32_t len;
    if (!first) {
        if (ar.qloop) {
            ar.loop = ar.qloop == 1u;
            ar.qloop = 0;
        }
        if (!arr_song() && !ar.loop && !AR_QSEC && !ar.qrow) {   /* LOOP let go, no arrangement: on to the bar after this one */
#if BOARD_SMK37
            ar.alone = 0;
#endif
            ar.mbar++;
            return;
        }
        s = arr_sec(ar_cur_sec());
        len = s->len ? s->len : 1u;
#if BOARD_SMK37
        if (ar.qsec) {
            ar_take_sec();
        } else
#endif
        if (ar.qrow) {                                   /* a jump: that row from its start */
#if BOARD_SMK37
            ar.alone = 0;
#endif
            uint32_t r = arr_from(ar.qrow - 1u);
            ar.row = (uint8_t)(r < arr.nrow ? r : arr_from(0));
            ar.qrow = 0;
            ar.rep = 0;
            ar.sbar = 0;
        } else if (++ar.sbar >= len) {
            ar.sbar = 0;
            if (ar.loop) {
                ;                                        /* LOOP: the section again */
            } else if (ar.extra) {
                ar.extra--;                              /* REPEAT: once more */
#if BOARD_SMK37
            } else if (ar.alone) {                       /* a part by itself, let go: the song goes on after the row it left */
                uint32_t r = arr_from(ar.row + 1u);
                ar.alone = 0;
                ar.rep = 0;
                ar.row = (uint8_t)(r < arr.nrow ? r : arr_from(0));
#endif
            } else if (arr_song() && ++ar.rep >= (arr.row[ar.row].rep ? arr.row[ar.row].rep : 1u)) {
                uint32_t r = arr_from(ar.row + 1u);
                ar.rep = 0;
                ar.row = (uint8_t)r;
                if (r >= arr.nrow) {
                    ar.row = (uint8_t)arr_from(0);
                    if (arr.end != ARR_TOP)              /* STOP; NEXT: it stops, the next song loads and plays
                                                          * (ow_ui.c ow_next_poll) */
                        ar.end = 1;
                    if (arr.end == ARR_NEXT)
                        ar.gonext = 1;
                }
            }
        }
    } else {
        ar.row = (uint8_t)arr_from(0);
        ar.rep = 0;
        ar.sbar = 0;
#if BOARD_SMK37
        if (ar.qsec) {                                   /* asked for before PLAY: it starts there */
            ar_take_sec();
        } else if (ar.qrow) {
            uint32_t r = arr_from(ar.qrow - 1u);
            ar.row = (uint8_t)(r < arr.nrow ? r : arr_from(0));
            ar.qrow = 0;
        }
#endif
    }
    s = arr_sec(ar_cur_sec());
    ar.mbar = (uint8_t)(s->start + (s->len ? ar.sbar % s->len : 0u));
    ar.mute = arr_song() && !AR_ALONE ? arr.row[ar.row % ARR_NROW].mute : 0u;
    ow_quiet = (uint8_t)(ow_qbase | ar.mute);
    if (arr_song() && !ar.loop && !ar.extra && !ar.end) {  /* (round 2) the row's last bar, its last pass: its FILL */
        const arr_row_t *r = &arr.row[ar.row % ARR_NROW];
        if ((r->flags & ARR_FFILL) && ar.sbar + 1u >= (s->len ? s->len : 1u) && ar.rep + 1u >= (r->rep ? r->rep : 1u))
            ar.autofill = 1;
    }
}
/* (round 2) the material bar the player will play n bars from now (0: this one), as things stand (the queued jump,
 * LOOP and REPEAT counted; a STOP at the end: the first row's, as FROM TOP) */
static uint32_t ar_peek(uint32_t n)
{
    uint32_t row = ar.row, rp = ar.rep, sb = ar.sbar, ex = ar.extra, lp = ar.loop, qr = ar.qrow, ql = ar.qloop;
    const arr_sec_t *s;
#if BOARD_SMK37
    uint32_t al = ar.alone, ls = ar.lsec, qs = ar.qsec;
#define AR_PL ls
#define AR_PQ qs
#define AR_PSEC() (al || (lp && !arr_song()) ? ls : arr.row[row % ARR_NROW].sec)
#else
#define AR_PL ar.lsec
#define AR_PQ 0u
#define AR_PSEC() (lp && !arr_song() ? ar.lsec : arr.row[row % ARR_NROW].sec)
#endif
    while (n--) {
        uint32_t len;
        if (ql) {
            lp = ql == 1u;
            ql = 0;
        }
        if (!arr_song() && !lp && !AR_PQ && !qr) {       /* (LOOP let go: the bars after this one) */
            s = arr_sec(AR_PL);
            return (uint32_t)s->start + (s->len ? sb % s->len : 0u) + n + 1u;
        }
        s = arr_sec(AR_PSEC());
        len = s->len ? s->len : 1u;
#if BOARD_SMK37
        if (qs) {
            ls = qs - 1u;
            al = lp = 1;
            qs = qr = ex = rp = sb = 0;
            continue;
        }
#endif
        if (qr) {
#if BOARD_SMK37
            al = 0;
#endif
            row = arr_from(qr - 1u);
            if (row >= arr.nrow)
                row = arr_from(0);
            qr = 0;
            rp = 0;
            sb = 0;
        } else if (++sb >= len) {
            sb = 0;
            if (lp)
                ;
            else if (ex)
                ex--;
#if BOARD_SMK37
            else if (al) {
                al = rp = 0;
                row = arr_from(row + 1u);
                if (row >= arr.nrow)
                    row = arr_from(0);
            }
#endif
            else if (arr_song() && ++rp >= (arr.row[row % ARR_NROW].rep ? arr.row[row % ARR_NROW].rep : 1u)) {
                rp = 0;
                row = arr_from(row + 1u);
                if (row >= arr.nrow)
                    row = arr_from(0);
            }
        }
    }
    s = arr_sec(AR_PSEC());
    return (uint32_t)s->start + (s->len ? sb % s->len : 0u);
}
/* (round 2) the bars played so far in the arrangement (REPEAT's extra passes not counted), for the timelines */
static uint32_t ar_done(void)
{
    uint32_t i, d = 0;
    if (!ar.on || !arr_song())
        return 0;
    for (i = 0; i < ar.row && i < arr.nrow; i++)
        d += (uint32_t)arr_sec(arr.row[i].sec)->len * (arr.row[i].rep ? arr.row[i].rep : 1u);
    return d + (uint32_t)ar.rep * arr_sec(arr.row[ar.row % ARR_NROW].sec)->len + ar.sbar;
}
/* the player has the tracks: SONG playing, or a LOOP */
static int ar_active(void) { return song.playing && (arr_song() || ar.loop || ar.qloop == 1u || AR_QSEC); }
/* track k moves on to its next step (len: its LEN): the step it plays. top: PLAY's first step */
static uint32_t ar_next(uint32_t k, const track_t *t, uint32_t len, int top)
{
    uint32_t b;
    if (top || !ar.on) {
        if (!ar.on && !top) {                            /* (taken over while playing, a LOOP: from this bar) */
            uint32_t i;
            int32_t sec = arr_sec_of((uint32_t)t->seq_idx / 16u);
            for (i = 0; i < NTRK; i++)
                ar.ss[i] = (uint32_t)trk[i].seq_idx % 16u;
            ar.bar = 0;
            ar.lsec = (uint8_t)(sec >= 0 ? sec : 0);
            if (sec < 0 && !AR_QSEC) {                   /* (no section there: the bar alone) */
                ar.lsec = ARR_NSEC - 1u;
                if (!arr.sec[ar.lsec].len) {
                    arr.sec[ar.lsec].start = (uint8_t)(t->seq_idx / 16u);
                    arr.sec[ar.lsec].len = 1;
                }
            }
            if (ar.qloop == 1u) {
                ar.loop = 1;
                ar.qloop = 0;
            }
            ar.sbar = (uint8_t)((uint32_t)t->seq_idx / 16u - arr_sec(ar.lsec)->start);
            ar.mbar = (uint8_t)(t->seq_idx / 16u);
            ar.on = 1;
#if BOARD_SMK37
        } else if (ar.on && !ar.bar && !(ar.ss[0] | ar.ss[1] | ar.ss[2] | ar.ss[3])) {
            return ((uint32_t)ar.mbar * 16u) % len;      /* (the first of the tracks has set it up, what was asked for used up) */
#endif
        } else {
            uint32_t i;
            for (i = 0; i < NTRK; i++)
                ar.ss[i] = 0;
            ar.ss[k] = 0;
            ar.bar = 0;
            ar.on = 1;
            ar_bar(1);
            return ((uint32_t)ar.mbar * 16u) % len;
        }
    }
    ar.ss[k]++;
    b = ar.ss[k] >> 4;
    if (b > ar.bar) {                                    /* the first track at a new bar decides it */
        ar.bar = b;
        ar_bar(0);
    }
    return ((uint32_t)ar.mbar * 16u + (ar.ss[k] & 15u)) % len;
}
static void ar_stop(void)                                /* the transport stopped: the player lets go */
{
    ar.on = 0;
    ar.loop = 0;
    ar.qloop = 0;
    ar.qrow = 0;
#if BOARD_SMK37
    ar.qsec = ar.alone = 0;
#endif
    ar.extra = 0;
    ar.end = 0;
    ar.mute = 0;
    ar.autofill = 0;
    ow_quiet = ow_qbase;
}
/* another song, or this one cleared: LOOP, a part by itself and what was asked for next were the old one's. The tracks go
 * on from where they are, or with the new song's rows */
static void ar_forget(void)
{
#if BOARD_SMK37
    ar.qsec = ar.alone = 0;
#endif
    ar.qrow = ar.qloop = ar.extra = 0;
    ar.loop = 0;
}
/* the player gives the tracks back (SEQ, LOOP off): each goes on from where it is, as before */
static void ar_release(void)
{
    ar.on = 0;
    ar.mute = 0;
    ow_quiet = ow_qbase;
#if BOARD_SMK37
    ar.alone = 0;
#endif
}

/* --------------------------------------------------- the live controls (main loop) --- */
static void ar_jump_row(int32_t r)
{
    if (!arr_has())
        return;
    r = r < 0 ? 0 : r >= (int32_t)arr.nrow ? (int32_t)arr.nrow - 1 : r;
    ar.qrow = (uint8_t)(r + 1);
}
/* a section key: the next row that plays it (from the one after this, round); none: LOOP it */
static void ar_jump_sec(uint32_t s)
{
    uint32_t i;
    if (!arr_sec_used(s))
        return;
    if (arr_song())
        for (i = 1; i <= arr.nrow; i++) {
            uint32_t r = (ar.row + i) % arr.nrow;
            if (arr.row[r].sec == s) {
                ar.qrow = (uint8_t)(r + 1u);
                return;
            }
        }
    ar.lsec = (uint8_t)s;
    ar.qloop = 1;
}
#if BOARD_SMK37
/* the parts on the pads. The one that plays (ARR_NSEC: none: stopped, or a bar in no part) and the one asked for */
static uint32_t ar_sec_now(void)
{
    int32_t s;
    if (!song.playing)
        return ARR_NSEC;
    if (ar.on && (arr_song() || ar.loop))
        return ar_cur_sec();
    s = arr_sec_of((uint32_t)TSEL->seq_idx / 16u);
    return s < 0 ? ARR_NSEC : (uint32_t)s;
}
static uint32_t ar_sec_next(void)
{
    uint32_t q = ar.qsec, r = ar.qrow;
    return q ? q - 1u : r && r <= arr.nrow ? arr.row[r - 1u].sec : ARR_NSEC;
}
static int ar_holds(void) { return ar.qloop ? ar.qloop == 1u : ar.loop; }   /* the part that plays stays */
/* a part's pad: it plays from the next bar line on. The part that plays: it stays, tapped again the song goes on; with
 * another one asked for, that is called off */
static void ar_part(uint32_t s)
{
    uint32_t i;
    if (!arr_sec_used(s))
        return;
    if (s == ar_sec_next() || (s == ar_sec_now() && ar_sec_next() < ARR_NSEC)) {
        ar.qsec = ar.qrow = 0;
        return;
    }
    if (s == ar_sec_now()) {
        ar.qloop = ar_holds() ? 2u : 1u;
        return;
    }
    if (arr_song())
        for (i = song.playing ? 1u : 0u; i <= arr.nrow; i++) {
            uint32_t r = ((song.playing ? ar.row : 0u) + i) % arr.nrow;
            if (arr.row[r].sec == s) {
                ar.qsec = 0;
                ar.qloop = ar.loop ? 2u : 0u;
                ar.qrow = (uint8_t)(r + 1u);
                return;
            }
        }
    ar.qrow = ar.qloop = 0;
    ar.qsec = (uint8_t)(s + 1u);
}
/* < and >: the part before, the next one: the arrangement's rows, or without one the parts in use, A to H, round */
static void ar_part_step(int32_t d)
{
    uint32_t i, s = ar_sec_next();
    if (arr_song()) {
        int32_t r = (int32_t)(ar.qrow ? ar.qrow - 1u : song.playing ? ar.row : d > 0 ? arr.nrow - 1u : 0u);
        for (i = 0; i < arr.nrow; i++) {
            r = (r + d + (int32_t)arr.nrow) % (int32_t)arr.nrow;
            if (arr_sec_used(arr.row[r].sec))
                break;
        }
        ar.qsec = 0;
        ar.qloop = ar.loop ? 2u : 0u;
        ar.qrow = (uint8_t)(r + 1);
        return;
    }
    s = s < ARR_NSEC ? s : ar_sec_now();
    if (s >= ARR_NSEC)
        s = d > 0 ? ARR_NSEC - 1u : 0u;
    for (i = 0; i < ARR_NSEC; i++) {
        s = (s + (uint32_t)(d + (int32_t)ARR_NSEC)) % ARR_NSEC;
        if (arr_sec_used(s)) {
            ar.qrow = ar.qloop = 0;
            ar.qsec = (uint8_t)(s + 1u);
            return;
        }
    }
}
static void ar_part_again(void)                          /* the part that plays, from its start */
{
    uint32_t s = ar_sec_now();
    if (arr_song() && !ar.alone)
        ar.qrow = (uint8_t)(ar.row + 1u);
    else if (s < ARR_NSEC)
        ar.qsec = (uint8_t)(s + 1u);
}
#endif
static void ar_loop_toggle(void) { ar.qloop = ar.loop || ar.qloop == 1u ? 2u : 1u; }
/* REPEAT: this section once more; pressed again, off (Dec 16: it
 * stayed on when the song wasn't playing). Stopping clears it too (ar_stop) */
static void ar_repeat(void) { ar.extra = ar.extra ? 0u : 1u; }
static void ar_again(void) { if (arr_song()) ar.qrow = (uint8_t)(ar.row + 1u); }

/* --------------------------------------------------- the rows change (Dec 29) --- */
/* row r out. The song plays: the player stays on its own row; its own row gone, the next one starts at the bar line (it
 * was the last: the song ends as it would have) */
static void arr_del(uint32_t r)
{
    uint32_t i;
    if (r >= arr.nrow)
        return;
    for (i = r; i + 1u < arr.nrow; i++)                    /* (no memmove on the chip) */
        arr.row[i] = arr.row[i + 1u];
    arr.nrow--;
    if (ar.row > r)
        ar.row--;
    else if (ar.row == r && r < arr.nrow && ar.on && arr_song())
        ar.qrow = (uint8_t)(r + 1u);
}
/* a copy of row r after it */
static void arr_copy(uint32_t r)
{
    uint32_t i;
    if (r >= arr.nrow || arr.nrow >= ARR_NROW)
        return;
    for (i = arr.nrow; i > r; i--)
        arr.row[i] = arr.row[i - 1u];
    arr.nrow++;
    if (ar.row > r)
        ar.row++;
}
/* the rows of sections no longer in use go (keep: one spared, the section being changed; ARR_NSEC: none): how many went */
static uint32_t arr_prune(uint32_t keep)
{
    uint32_t r = arr.nrow, n = 0;
    while (r--)
        if (!arr_sec_used(arr.row[r].sec) && arr.row[r].sec != keep) {
            arr_del(r);
            n++;
        }
    return n;
}
