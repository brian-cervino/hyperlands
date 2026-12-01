/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): the SYNTH engine (src/sy_voice.c, the prototype's analog voice) on the Mac, through
 * hostsim.c.
 *   build/host/sy_test [DIR]     each sound: one note (A3, velocity 100, held 1.5 s, then released) into
 *                                DIR/sy_c_<n>.f32 (float32, full scale 1.0) when DIR is given.
 * Checks: it sounds, it ends after its release, no sample at full scale, no NaN-like runaway; measures the cost
 * (host instructions per sample per note; device estimate 1.7 % per 100, as the other tests): one note, and a
 * four-note chord. */
#define main hostsim_main
#include "hostsim.c"
#undef main
#ifdef __APPLE__
#include <libproc.h>
#include <sys/resource.h>
#endif

static int fails;
#define SNAME(i) ((i) < SY_NSOUND ? SY_NAME[(i)] : GV_NAME[((i) - SY_NSOUND) % GV_N])
static uint64_t probe;                    /* instr_now()'s own cost, between two calls */
static void ck(const char *what, int ok)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}
static uint64_t instr_now(void)
{
#ifdef __APPLE__
    struct rusage_info_v4 ri;
    if (!proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri))
        return ri.ri_instructions;
#endif
    return 0;
}

/* notes nn[0..k-1] on track 1's voices, held `hold` samples, then released; up to max samples into y (mono sum),
 * returns the samples rendered; *cost the instructions in sy_render */
static uint64_t on_cost[2u * 160u];       /* each sound's note on (instructions, the last play's most) */
static uint32_t play(uint32_t snd, const uint8_t *nn, uint32_t k, uint32_t hold, float *y, uint32_t max, uint64_t *cost)
{
    track_t *t = &trk[1];
    uint32_t n = 0, i, j;
    int32_t out[CTL];
    uint64_t c = 0, i0, calls = 0;
    t->engine = t->eng_req = (uint8_t)((snd >> 1) >= SY_NSOUND ? ENGI_GV : 13u);   /* (SYNTH 2: the general voice) */
    t->p[P_E0] = (int16_t)((snd >> 1) >= SY_NSOUND ? (snd >> 1) - SY_NSOUND : snd >> 1);
    sy_os2 = (uint8_t)(snd & 1u);           /* (odd: 2x, the prototype's rate) */
    memset(ENG_MEM(1), 0, sizeof(sy_slot_t) * SY_POLY);
    for (i = 0; i < k; i++) {
        voice_t *v = &t->v[i];
        memset(v, 0, sizeof *v);
        v->note = nn[i];
        v->vel = 100;
        v->gate = v->active = 1;
        i0 = instr_now();
        sy_note_now(t, v);
        i0 = instr_now() - i0 - probe;
        if (snd < 2u * 160u && (i == 0 || i0 > on_cost[snd]))
            on_cost[snd] = i0;
    }
    while (n < max) {
        int live = 0;
        for (j = 0; j < CTL; j++)
            out[j] = 0;
        for (i = 0; i < k; i++) {
            voice_t *v = &t->v[i];
            vmod_t m;
            if (n >= hold)
                v->gate = 0;
            if (sy_done(t, v))
                continue;
            live = 1;
            memset(&m, 0, sizeof m);
            m.pitch16 = (int32_t)v->note * 16;
            m.inc = pitch_inc(m.pitch16);
            m.amp0 = m.amp1 = 32767;
            i0 = instr_now();
            sy_render_any(t, v, out, CTL, &m);
            c += instr_now() - i0;
            calls++;
        }
        for (j = 0; j < CTL && n < max; j++)
            y[n++] = (float)out[j] / 32768.0f;
        if (!live)
            break;
    }
    *cost = c - calls * probe;            /* (less the counter's own cost, per call) */
    return n;
}

int main(int argc, char **argv)
{
    static float y[FS * 16];
    static const uint8_t A3[1] = {57}, CHORD[4] = {57, 60, 64, 67};
    uint32_t s, n, i;
    host_tracks_init();
    song.g[G_BPM] = 124;
    {
        uint64_t a, b, lo = ~0ull;
        for (i = 0; i < 200u; i++) {
            a = instr_now();
            b = instr_now();
            if (b - a < lo)
                lo = b - a;
        }
        probe = lo;
        printf("(the counter itself: %llu instructions a call)\n", (unsigned long long)probe);
    }
    if (argc > 1 && !strcmp(argv[1], "--var")) {          /* each sound 8 times (its random life): its level's spread */
        for (s = 0; s < SY_NSOUND + GV_N; s++) {
            double lo = 1e9, hi = -1e9;
            for (i = 0; i < 8u; i++) {
                uint64_t c;
                double e = 0;
                uint32_t j;
                n = play(2u * s, A3, 1, FS * 3u / 2u, y, FS * 16u, &c);
                for (j = 0; j < n; j++)
                    e += y[j] * y[j];
                e = 10.0 * log10(e / n + 1e-20);
                lo = e < lo ? e : lo;
                hi = e > hi ? e : hi;
            }
            printf("  %-14s %6.1f .. %6.1f dB\n", SNAME(s), lo, hi);
        }
        return 0;
    }
    printf("cost per note (host instructions / sample; device %% at 1.7 per 100):\n");
    for (s = 0; s < 2u * (SY_NSOUND + GV_N); s++) {
        uint64_t c;
        double peak = 0, e = 0, per, per4;
        uint32_t held = FS * 3u / 2u;
        n = play(s, A3, 1, held, y, FS * 16u, &c);
        per = (double)c / n;
        for (i = 0; i < n; i++) {
            double a = fabs(y[i]);
            if (a > peak)
                peak = a;
            e += y[i] * y[i];
        }
        if (argc > 1) {
            char path[512];
            FILE *f;
            snprintf(path, sizeof path, "%s/sy_c_%u.f32", argv[1], s);
            if ((f = fopen(path, "wb"))) {
                fwrite(y, 4, n, f);
                fclose(f);
            }
        }
        n = play(s, CHORD, 4, held, y, FS * 16u, &c);
        per4 = (double)c / n;
        printf("  %-14s %s one note %6.0f (~%.1f %%), a 4-note chord %6.0f (~%.1f %%); peak %.2f, %.2f s\n", SNAME(s >> 1),
               s & 1u ? "2x" : "1x", per,
               per * 0.017, per4, per4 * 0.017, peak, (double)n / FS);
        if (e <= 1.0)
            printf("    (its energy %.3f)\n", e);
        ck("  .. it sounds, below the voice's limit, and ends after its release", e > 0.1 && peak < 2.0 && n < FS * 16u);   /* (2.0:
                                          * sy_voice.c / gv_voice.c clamp there; FACTORY peaks at 1.2, the prototype's at 2.9) */
    }
    if (probe) {   /* a note on runs in the audio interrupt: the dearest (instructions; a 4-note chord is 4 of them) */
        uint32_t r, best[5] = {0, 0, 0, 0, 0}, nb = 2u * (SY_NSOUND + GV_N);
        for (s = 0; s < nb; s += 2u)
            for (r = 0; r < 5u; r++)
                if (on_cost[s] > on_cost[best[r]]) {
                    memmove(&best[r + 1u], &best[r], (4u - r) * sizeof best[0]);
                    best[r] = s;
                    break;
                }
        printf("note on, the dearest (instructions):");
        for (r = 0; r < 5u; r++)
            printf(" %s %llu", SNAME(best[r] >> 1), (unsigned long long)on_cost[best[r]]);
        printf("\n");
    }
    {   /* a voice started again while it sounds (a key during its release; the part's oldest taken: voice.c restarts it
         * in place): no click. The jump (second difference) in the 3 ms after the restart against the larger of the
         * sound's own in the 50 ms before and the same note's start from silence (the user, Dec 1: drones and choirs
         * clicked on every key) */
        uint32_t worst = 0, bad = 0, nj = 0, pass;
        double wr = 0;
        uint32_t rs0 = sy_rs;                              /* (the tests after it: the same random numbers as before) */
        for (s = 0; s < SY_NSOUND + GV_N; s++) {
            double lv[2] = {0, 0}, before = 0, fresh = 0, after = 0, ratio;
            for (pass = 0; pass < 2u; pass++) {            /* 0: C4 from silence; 1: A3, let go, C4 in its release */
                track_t *t = &trk[1];
                voice_t *v = &t->v[0];
                static float z[FS];
                uint32_t m = 0, r0 = (FS * 6u / 10u) / CTL * CTL, j;
                t->engine = t->eng_req = (uint8_t)(s >= SY_NSOUND ? ENGI_GV : 13u);
                t->p[P_E0] = (int16_t)(s >= SY_NSOUND ? s - SY_NSOUND : s);
                sy_os2 = 0;
                memset(ENG_MEM(1), 0, sizeof(sy_slot_t) * SY_POLY);
                memset(v, 0, sizeof *v);
                v->note = 57; v->vel = 100; v->gate = v->active = pass;
                if (pass)
                    sy_note_now(t, v);
                memset(z, 0, sizeof z);
                while (m < r0 + FS / 20u) {                /* 0.5 s held, 0.1 s let go, then C4 */
                    int32_t o[CTL];
                    vmod_t mm;
                    if (m == FS / 2u / CTL * CTL)
                        v->gate = 0;
                    if (m == r0) {
                        v->note = 60; v->gate = v->active = 1;
                        sy_note_now(t, v);
                    }
                    memset(o, 0, sizeof o);
                    memset(&mm, 0, sizeof mm);
                    mm.pitch16 = (int32_t)v->note * 16;
                    mm.inc = pitch_inc(mm.pitch16);
                    mm.amp0 = mm.amp1 = 32767;
                    if (v->active && !sy_done(t, v))
                        sy_render_any(t, v, o, CTL, &mm);
                    for (j = 0; j < CTL; j++)
                        z[m++] = (float)o[j] / 32768.0f;
                }
                for (j = r0 - FS / 20u; j < r0 + FS * 3u / 1000u; j++) {
                    double d = fabs(z[j] - 2.0f * z[j - 1u] + z[j - 2u]);
                    if (j < r0) {
                        before = pass && d > before ? d : before;
                        lv[pass] = fabs(z[j]) > lv[pass] ? fabs(z[j]) : lv[pass];
                    } else if (pass) {
                        after = d > after ? d : after;
                    } else {
                        fresh = d > fresh ? d : fresh;
                    }
                }
            }
            if (lv[1] < .003)                              /* (its release over by then: nothing to cut) */
                continue;
            if (s >= SY_NSOUND && GV_PATCH[s - SY_NSOUND].crush)   /* (a bit-crushed sound: steps are its sound) */
                continue;
            nj++;
            ratio = after / (before > fresh ? before : fresh);
            if (ratio > wr) {
                wr = ratio;
                worst = s;
            }
            if (ratio > 3.0) {
                bad++;
                printf("    %-14s %.1f x\n", SNAME(s), ratio);
            }
        }
        printf("restart while sounding (%u sounds still sounding): the worst jump %s, %.1f x its own (%u over 3 x)\n",
               nj, SNAME(worst), wr, bad);
        ck("a voice started again while it sounds: no click (no jump over 3 x the sound's own)", !bad);
        sy_rs = rs0;
    }
    {   /* note starts spread (sy_note_on): 4 keys in one block: 2 start, 2 wait (not done meanwhile); the next block
         * the other 2 */
        track_t *t = &trk[1];
        int32_t o[CTL];
        vmod_t mm;
        uint32_t k, started = 0, ok = 1;
        t->engine = t->eng_req = 13u;
        t->p[P_E0] = 0;
        memset(ENG_MEM(1), 0, sizeof(sy_slot_t) * SY_POLY);
        memset(sy_pend, 0, sizeof sy_pend);
        sy_blk_now++;
        for (k = 0; k < 4u; k++) {
            voice_t *v = &t->v[k];
            memset(v, 0, sizeof *v);
            v->note = (uint8_t)(57u + 4u * k); v->vel = 100; v->gate = v->active = 1;
            sy_note_on(t, v);
        }
        for (k = 0; k < 4u; k++)
            started += !sy_pend[1][k];
        ok = started == SY_STARTS && !sy_done(t, &t->v[3]);
        sy_blk_now++;
        memset(&mm, 0, sizeof mm);
        mm.amp0 = mm.amp1 = 32767;
        for (k = 0; k < 4u; k++) {
            mm.pitch16 = (int32_t)t->v[k].note * 16;
            mm.inc = pitch_inc(mm.pitch16);
            memset(o, 0, sizeof o);
            sy_render_any(t, &t->v[k], o, CTL, &mm);
        }
        for (k = 0; k < 4u; k++)
            ok &= !sy_pend[1][k];
        ck("note starts spread: 2 a block, the rest the next block (a chord's starts in one block missed the deadline)", ok);
    }
    {   /* EDIT: VOICES 1 on SUPERSAW PAD (7): cheaper; DETUNE, SUB, DRIVE at their ends: it sounds, below full scale */
        static const uint8_t CH4[4] = {57, 60, 64, 67};
        uint64_t c7, c1;
        double pk = 0, e = 0;
        track_t *t = &trk[1];
        n = play(0, CH4, 4, FS, y, FS * 16u, &c7);
        t->p[P_E6] = 1;
        n = play(0, CH4, 4, FS, y, FS * 16u, &c1);
        t->p[P_E6] = 0;
        t->p[P_E7] = 63;
        t->p[P_ED_FX] = 63;
        t->p[P_E1] = 63;
        n = play(0, CH4, 4, FS, y, FS * 16u, &c7);
        for (i = 0; i < n; i++) {
            pk = fabs(y[i]) > pk ? fabs(y[i]) : pk;
            e += y[i] * y[i];
        }
        t->p[P_E7] = t->p[P_ED_FX] = t->p[P_E1] = 0;
        printf("EDIT: SUPERSAW PAD chord, VOICES 1 vs its 7: cost %.2f; DETUNE SUB DRIVE at the top: peak %.2f\n",
               c7 ? (double)c1 / (double)c7 : 0.0, pk);
        ck("EDIT: VOICES 1 cheaper than 7; DETUNE, SUB, DRIVE at the top: it sounds, below full scale",
           (probe == 0 || c1 < c7) && e > 1.0 && pk < 1.0);
    }
    {   /* each of SYNTH's knobs, turned a quarter of its way, changes the sound (its level or the balance of its bands) */
        static const uint8_t CH4[4] = {57, 60, 64, 67};
        static const struct { uint32_t id; int16_t v; const char *name; } K[] = {
            {P_E2, -16, "CUTOFF"}, {P_E3, 16, "RESO"}, {P_E4, 16, "ATTACK"}, {P_E5, 16, "RELEASE"},
            {P_E6, 2, "VOICES"}, {P_ED_FX, 32, "SUB"}, {P_E1, 63, "DRIVE"}};   /* (DRIVE on MOOG LEAD: on a pad it is
                                                                          * subtle, its ladder at 1.5 kHz) */
        static float y0[FS * 16];
        track_t *t = &trk[1];
        uint64_t c;
        uint32_t n0, k, b;
        double e0[8], e1[8];
        n0 = play(0, CH4, 4, FS, y0, FS * 16u, &c);
        for (k = 0; k < sizeof K / sizeof K[0]; k++) {
            double worst = 0, l0 = 0, l1 = 0;
            t->p[K[k].id] = K[k].v;
            if (K[k].id == P_E1) {                         /* MOOG LEAD (46) */
                t->p[P_E1] = 0;
                n0 = play(2u * 46u, CH4, 4, FS, y0, FS * 16u, &c);
                t->p[P_E1] = K[k].v;
                n = play(2u * 46u, CH4, 4, FS, y, FS * 16u, &c);
            } else {
                n = play(0, CH4, 4, FS, y, FS * 16u, &c);
            }
            t->p[K[k].id] = 0;
            if (getenv("OPEN")) t->p[P_E2] = 0;
            for (b = 0; b < 8u; b++) {                     /* 8 bands: one-pole splits at 100 Hz .. 12.8 kHz */
                double f = 100.0 * (1u << b), a = 1.0 - exp(-2.0 * M_PI * f / FS), s0 = 0, s1 = 0, d0 = 0, d1 = 0;
                e0[b] = e1[b] = 0;
                for (i = 0; i < n0 && i < n; i++) {
                    s0 += (y0[i] - s0) * a;
                    s1 += (y[i] - s1) * a;
                    d0 = y0[i] - s0;
                    d1 = y[i] - s1;
                    e0[b] += d0 * d0;
                    e1[b] += d1 * d1;
                }
            }
            for (i = 0; i < n0; i++) l0 += y0[i] * y0[i];
            for (i = 0; i < n; i++) l1 += y[i] * y[i];
            for (b = 0; b < 8u; b++)
                if (e0[b] > 1e-9 && e1[b] > 1e-9) {
                    double g = fabs(10.0 * log10((e1[b] / l1) / (e0[b] / l0)));
                    worst = g > worst ? g : worst;
                }
            printf("  %-8s turned: level %+.1f dB, bands up to %.1f dB\n", K[k].name, 10.0 * log10(l1 / l0), worst);
            ck("  .. it changes the sound", fabs(10.0 * log10(l1 / l0)) > 1.0 || worst > 1.0);
        }
        {   /* DETUNE: the stack's spread of tunings (what it changes: the beating, not the level or the bands) */
            voice_t *v = &t->v[0];
            sy_note_t *nt = sy_note_of(t, v);
            double sp[2];
            uint32_t r;
            for (r = 0; r < 2u; r++) {
                double lo = 1e9, hi = -1e9;
                t->p[P_E7] = (int16_t)(r ? 32 : 0);
                t->p[P_E0] = 0;
                t->engine = t->eng_req = 13u;
                memset(v, 0, sizeof *v);
                v->note = 57; v->vel = 100; v->gate = v->active = 1;
                sy_note_now(t, v);
                for (b = 0; b < nt->uni; b++) {
                    double c2 = 1200.0 * log2(nt->ra[b]);
                    lo = c2 < lo ? c2 : lo;
                    hi = c2 > hi ? c2 : hi;
                }
                sp[r] = hi - lo;
            }
            t->p[P_E7] = 0;
            printf("  DETUNE   16 cents up: the stack spans %.1f cents (its own %.1f)\n", sp[1], sp[0]);
            ck("  .. it widens the stack", sp[1] > sp[0] * 1.3);
        }
    }
    printf(fails ? "sy_test: %d FAILED\n" : "sy_test: all ok\n", fails);
    return fails ? 1 : 0;
}
