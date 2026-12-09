/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 8): four more worlds for HOME, from the concepts page the user chose them on
 * (fm1-sk/world-concepts/world_concepts.html): ORBIT (7), TUNNEL (8), PULSAR (9), PYLONS (10). Included by ow_ui.c
 * after RIFT. The same grammar as the others: only light and signal, every kind of sound its own place, the layer
 * colours, low sounds low. No spotlights (the user, Dec 8). Each: (now, T, beat, barMs, e) as hw_rift. */

/* a few far stars down to row ymax (screen y) */
static void hw_stars2(uint32_t now, uint32_t n, float ymax)
{
    uint32_t k;
    g_layer(HLY(LY_SKY));
    g_mode(G_MAX);
    for (k = 0; k < n; k++) {
        float b = 0.25f + 0.75f * hw_rnd((float)k * 7.7f + 5.0f), sz = b > 0.85f ? 1.1f : 0.7f;
        g_rect(hw_rnd((float)k * 2.3f + 1.0f) * 240.0f, HW_Y0 + hw_rnd((float)k * 5.1f + 3.0f) * (ymax - HW_Y0), sz, sz,
               AC(0.45f * b * (0.75f + 0.25f * hw_sin(now, 700.0f, (float)k))));
    }
}
static float hw_absf(float x) { return x < 0.0f ? -x : x; }   /* (no libm on the device: fabsf does not link) */
static float hw_pos(uint32_t m) { return sat(((float)m - 48.0f) / 36.0f); }   /* a note: 0 low .. 1 high */
/* the drum tracks' last hit on a lane (0 K, 1 S, 2 CH, 3 OH, 4 CY, 5 LT, 6 HT, 7 CB) within span ms: 1 .. 0, and its age */
static float hw_lane_hit(uint32_t now, const hw_t *T, uint32_t lane, float span, float *age)
{
    const hw_ev_t *ev;
    uint32_t k;
    float best = 0.0f, ag = 1e9f;
    for (k = 0; k < NTRK; k++) {
        if (T[k].kind != HK_DRUM)
            continue;
        HW_EACH(ev, k, (uint32_t)span) if (ev->lane == lane) {
            float t = (float)(now - ev->w), p = (1.0f - t / span) * T[k].a;
            if (p > best) { best = p; ag = t; }
        }
    }
    if (age)
        *age = ag;
    return best;
}

/* ------------------------------------------------------------------ ORBIT --- */
/* An orrery seen at an angle: rings round a dark core, low sounds inside, high ones out. The bass is the core's rim (its
 * live wave wrapped round), the kick a shock ring out from the core, the snare a broken ring, toms and the cymbal light
 * their orbits, hats dust on the outer one; pads a corona band, a drone the core's halo; the lead a comet gliding round
 * (the note eases it out or in between orbits); arps satellites on the middle orbit; chords spokes from the core; harsh
 * violet static across the orbits */
static void hw_orbit(uint32_t now, const hw_t *T, float beat, float barMs, float e)
{
    const float cx = 120.0f, cy = HW_Y0 + 88.0f, tl = 0.46f;
    static const float RO[4] = {30.0f, 48.0f, 66.0f, 86.0f};
    static float cr[NTRK] = {66.0f, 66.0f, 66.0f, 66.0f}, cl[NTRK];
    uint32_t k, q;
    hw_nl_t nl[16];
    float age, p, sp = 0.0f;
    (void)e;
    hw_stars2(now, 70, HW_Y1);
    g_layer(HLY(LY_SKY));
    for (q = 0; q < 4u; q++)
        g_ellipse(cx, cy, RO[q], RO[q] * tl, 0.6f, AC(0.10f + 0.01f * (float)q));
    for (k = 0; k < NTRK; k++) {                           /* drones: the core breathes a halo */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f);
        if (r->kind != HK_DRONE)
            continue;
        g_layer(HLY(LY_ATMO));
        g_glow(cx, cy, 26.0f + 14.0f * lv + 4.0f * hw_sin(now, 1800.0f, (float)k), AC(r->a * (0.12f + 0.35f * lv)));
    }
    for (k = 0; k < NTRK; k++) {                           /* pads, choirs: a corona band of short strokes (a second: inside) */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f), base = r->nth ? 36.0f : 52.0f;
        if (r->kind != HK_PAD || lv < 0.01f)
            continue;
        g_layer(HLY(LY_ATMO));
        for (q = 0; q < 60u; q++) {
            float an = (float)q / 60.0f + (float)(now % 60000u) / 60000.0f, wob = 0.5f + 0.5f * sin_turns(an * 3.0f + (float)(now % 7000u) / 7000.0f + (float)k),
                  r0 = base - 4.0f - lv * 4.0f * wob, r1 = base + 4.0f + lv * 8.0f * wob, c = cos_turns(an), s = sin_turns(an);
            g_line(cx + c * r0, cy + s * r0 * tl, cx + c * r1, cy + s * r1 * tl, 1.0f, AC(r->a * lv * (0.15f + 0.55f * wob) * 0.6f));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* chords: spokes of light out from the core */
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        if (r->kind != HK_GROUND)
            continue;
        HW_EACH(ev, k, 900) {
            float f = 1.0f - (float)(now - ev->w) / 900.0f;
            uint32_t j;
            g_layer(HLY(LY_GROUND));
            for (j = 0; j < 3u; j++) {
                float an = (float)(((uint32_t)ev->m * 7u + j * 4u) % 12u) / 12.0f, c = cos_turns(an), s = sin_turns(an), r1 = 22.0f + 46.0f * (0.4f + 0.6f * f);
                g_beam(cx + c * 18.0f, cy + s * 18.0f * tl, cx + c * r1, cy + s * r1 * tl, 1.4f, 0.4f, AL(f * r->a), 0.0f, 0.6f);
            }
        }
    }
    /* drums */
    if ((p = hw_lane_hit(now, T, 0, 800.0f, &age)) > 0.0f) {   /* kick: a shock ring out from the core */
        float rr = 20.0f + 70.0f * age / 800.0f;
        g_layer(age < 45.0f ? HL_N : HLY(LY_GROUND));
        g_ellipse(cx, cy, rr, rr * tl, 0.6f + 1.4f * p, (age < 45.0f ? 1.0f : AL(1.0f)) * p);
    }
    if ((p = hw_lane_hit(now, T, 1, 600.0f, &age)) > 0.0f) {   /* snare: a broken ring */
        float rr = 20.0f + 60.0f * age / 600.0f;
        g_layer(HLY(LY_GROUND));
        for (q = 0; q < 24u; q += 2u) {
            float a0 = (float)q / 24.0f, a1 = (float)(q + 1u) / 24.0f;
            g_line(cx + cos_turns(a0) * rr, cy + sin_turns(a0) * rr * tl, cx + cos_turns(a1) * rr, cy + sin_turns(a1) * rr * tl, 1.0f, AL(p));
        }
    }
    if ((p = hw_lane_hit(now, T, 5, 500.0f, 0)) > 0.0f) {    /* toms: their orbits flash */
        g_layer(HLY(LY_GROUND));
        g_ellipse(cx, cy, RO[1], RO[1] * tl, 0.8f + p, AL(0.8f * p));
    }
    if ((p = hw_lane_hit(now, T, 6, 500.0f, 0)) > 0.0f) {
        g_layer(HLY(LY_GROUND));
        g_ellipse(cx, cy, RO[0], RO[0] * tl, 0.8f + p, AL(0.8f * p));
    }
    if ((p = hw_lane_hit(now, T, 4, 1200.0f, 0)) > 0.0f) {   /* the cymbal: the outer orbit rings */
        g_layer(HLY(LY_GROUND));
        g_ellipse(cx, cy, RO[3], RO[3] * tl, 0.6f + p, AC(0.7f * p));
    }
    for (k = 0; k < NTRK; k++)
        if (T[k].kind == HK_DRUM) {
            float s1 = hw_spark(k) * T[k].a;
            sp = s1 > sp ? s1 : sp;
        }
    if (sp > 0.0f)                                         /* hats: dust on the outer orbit */
        for (q = 0; q < 40u; q++) {
            float an = hw_rnd((float)q * 3.1f) + (float)(now % 90000u) / 90000.0f, tw = hw_rnd((float)q + (float)(now / 60u % 100000u)) > 0.6f ? 1.0f : 0.15f;
            g_layer(HL_N);
            g_rect(cx + cos_turns(an) * 86.0f - 0.5f, cy + sin_turns(an) * 86.0f * tl - 0.5f, 1.2f, 1.2f, 0.9f * tw * sp);
        }
    for (k = 0; k < NTRK; k++) {                           /* the bass: the core and its rim, its live wave wrapped round */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 5.0f), bp[HW_NST], line[2 * HW_NST], rr = r->nth ? 24.0f : 16.0f, amp = 1.0f + lv * 5.0f;
        int j;
        if (r->kind != HK_UNDER)
            continue;
        hw_bass(k, r, bp, 0);
        if (!r->nth) {
            hw_occ();
            g_ellipse(cx, cy, 16.0f, 16.0f * tl, 0.0f, 1.0f);
            g_mode(G_MAX);
            g_layer(HLY(LY_UNDER));
            g_glow(cx, cy, 30.0f, AC(r->a * (0.12f + 0.25f * lv)));
        }
        for (j = 0; j < HW_NST; j++) {
            float an = (float)j / (float)HW_NST, rad = rr + bp[j] * amp;
            line[2 * j] = cx + cos_turns(an) * rad + r->x0;
            line[2 * j + 1] = cy + sin_turns(an) * rad * tl;
        }
        g_layer(lv > 0.6f ? HL_N : HLY(LY_UNDER));
        g_poly(line, HW_NST, 1, 1.0f + lv, (lv > 0.6f ? 1.0f : AL(1.0f)) * r->a * (0.35f + 0.65f * lv));
    }
    for (k = 0; k < NTRK; k++) {                           /* arps and plucks: satellites on the middle orbit */
        const hw_t *r = &T[k];
        uint32_t n;
        if (r->kind != HK_STAR)
            continue;
        n = hw_notes(k, r, barMs, beat, nl);
        for (q = 0; q < n; q++) {
            float an = (float)(((uint32_t)nl[q].m * 7u + r->nth * 5u) % 12u) / 12.0f + (float)(now % 40000u) / 40000.0f, l = nl[q].l,
                  rr = r->nth ? 30.0f : 66.0f, x = cx + cos_turns(an) * rr, y = cy + sin_turns(an) * rr * tl;
            g_layer(HLY(LY_SKY));
            g_glow(x, y, 3.0f + l * 6.0f, AC(0.55f * l * r->a));
            g_layer(nl[q].hot ? HL_N : HLY(LY_SKY));
            g_disc(x, y, 0.8f + l * 1.2f, (nl[q].hot ? l : AL(l)) * r->a);
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* harsh: violet static crackling across the orbits */
        const hw_t *r = &T[k];
        float h = hw_hit(k, 800, 200.0f, 0, 0), lv = sat(r->lv * 6.0f);
        uint32_t seed = now / 70u;
        if (r->kind != HK_STORM)
            continue;
        h = (h > lv ? h : lv) * r->a;
        if (h < 0.05f)
            continue;
        g_layer(HLY(LY_STORM));
        for (q = 0; q < 8u; q++) {
            float an = hw_rnd((float)(seed % 10000u) + (float)q * 1.7f + (float)k), rr = 20.0f + hw_rnd((float)q + (float)(seed % 977u)) * 66.0f,
                  x = cx + cos_turns(an) * rr, y = cy + sin_turns(an) * rr * tl, j = (hw_rnd((float)q * 3.3f + (float)(seed % 313u)) - 0.5f) * 8.0f;
            g_line(x, y, x + 6.0f, y + j * 0.4f, 0.7f, AC(h));
            g_line(x + 6.0f, y + j * 0.4f, x + 10.0f, y - j * 0.3f, 0.7f, AC(h * 0.8f));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* the lead: a comet gliding round, eased between orbits by the note */
        const hw_t *r = &T[k];
        uint32_t m = 60, last;
        float hit, lv, env, an;
        if (r->kind != HK_LEAD)
            continue;
        hit = hw_hit(k, 4000, 240.0f, &last, &m);
        lv = sat(r->lv * 6.0f);
        env = sat(lv * 1.3f + hit * 0.5f);
        cr[k] += (56.0f + hw_pos(m) * 30.0f - cr[k]) * 0.12f;
        cl[k] += (env - cl[k]) * 0.3f;
        an = (float)(now % 7000u) / 7000.0f + (float)r->nth * 0.5f;
        for (q = 0; q < 14u; q++) {
            float a0 = an - (float)q * 0.007f, a1 = an - (float)(q + 1u) * 0.007f, u = (float)q / 14.0f;
            g_layer(HLY(LY_SKY));
            g_line(cx + cos_turns(a0) * cr[k], cy + sin_turns(a0) * cr[k] * tl, cx + cos_turns(a1) * cr[k], cy + sin_turns(a1) * cr[k] * tl,
                   (1.0f - u) * 2.2f + 0.3f, AL((1.0f - u) * (0.12f + 0.75f * cl[k]) * r->a));
        }
        g_glow(cx + cos_turns(an) * cr[k], cy + sin_turns(an) * cr[k] * tl, 7.0f + 5.0f * cl[k], AL((0.15f + 0.5f * cl[k]) * r->a));
        g_layer(HL_N);
        g_disc(cx + cos_turns(an) * cr[k], cy + sin_turns(an) * cr[k] * tl, 1.3f, (0.5f + 0.5f * cl[k]) * r->a);
    }
}

/* ----------------------------------------------------------------- TUNNEL --- */
/* The night drive: rings of light come toward you a beat apart. The bass is the floor (a live wave under each ring), the
 * kick flashes the ring passing you, the snare its walls, hats dust streaking past; pads the glow at the far end, a drone
 * a still ring hanging there; the lead lamps on the ceiling (left for low, right for high) riding toward you, so the
 * melody passes overhead; arps sparks running along the walls; chords a ring lit in their colour travelling with the
 * rest; harsh violet tears in the near rings */
static uint8_t tun_rail[2][32], tun_rlv[2][32];           /* the lead's last 8 beats a 16th each: its place, its level */
static void tun_ring(float vx, float vy, float s, float w, float a)   /* a ring at scale s, its corners cut */
{
    float rw = 60.0f * s, rh = 42.0f * s, c = rh < 8.0f * s ? rh : 8.0f * s;
    float p[16] = {vx - rw + c, vy - rh, vx + rw - c, vy - rh, vx + rw, vy - rh + c, vx + rw, vy + rh - c,
                   vx + rw - c, vy + rh, vx - rw + c, vy + rh, vx - rw, vy + rh - c, vx - rw, vy - rh + c};
    g_poly(p, 8, 1, w, a);
}
static void hw_tunnel(uint32_t now, const hw_t *T, float beat, float barMs, float e)
{
    const float vx = 120.0f, vy = HW_Y0 + 78.0f;
    float prog = (float)now / beat, fr = prog - (float)(int32_t)prog, kick = hw_lane_hit(now, T, 0, 300.0f, 0),
          sn = hw_lane_hit(now, T, 1, 300.0f, 0), sp = 0.0f, bp[HW_NST];
    uint32_t k, q, n16 = (uint32_t)((float)now / (beat * 0.25f)), i16 = n16 % 32u;
    float f16 = (float)now / (beat * 0.25f) - (float)n16;
    int n, ub = -1;
    (void)barMs; (void)e;
    for (k = 0; k < NTRK; k++) {                           /* pads, choirs: the glow at the far end */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f);
        if (r->kind != HK_PAD)
            continue;
        g_layer(HLY(LY_ATMO));
        g_glow(vx + (float)r->nth * 10.0f, vy, 34.0f + 26.0f * lv, AC(r->a * (0.06f + 0.34f * lv)));
    }
    for (k = 0; k < NTRK; k++) {                           /* drones: a still ring hanging at the far end, breathing */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f);
        if (r->kind != HK_DRONE)
            continue;
        g_layer(HLY(LY_ATMO));
        tun_ring(vx, vy, 0.18f / (0.86f - 0.04f * (float)r->nth), 0.8f + lv, AC(r->a * (0.15f + 0.4f * lv) * (0.8f + 0.2f * hw_sin(now, 1500.0f, (float)k))));
    }
    for (k = 0; k < NTRK; k++)
        if (T[k].kind == HK_UNDER && !T[k].nth) {
            ub = (int)k;
            hw_bass(k, &T[k], bp, 0);
        }
    for (n = 7; n >= 0; n--) {                             /* the rings, far to near, a beat apart; the floor under each */
        float z = 1.0f - (fr + (float)n) / 8.0f, s, a, fl;
        if (z <= 0.02f)
            continue;
        s = 0.18f / z;
        a = (1.0f - z) * 1.4f;
        a = (a > 1.0f ? 1.0f : a) * (z < 0.15f ? z / 0.15f : 1.0f);
        fl = n == 0 ? kick : 0.0f;
        g_layer(fl > 0.1f ? HL_N : HLY(LY_GROUND));
        tun_ring(vx, vy, s, (0.5f + s * 0.6f + fl * 1.2f) > 2.4f ? 2.4f : 0.5f + s * 0.6f + fl * 1.2f, (fl > 0.1f ? 1.0f : AC(1.0f)) * a * (0.22f + 0.7f * fl));
        if (n == 1 && sn > 0.0f) {                         /* the snare: the walls of the next ring */
            float rw = 60.0f * s, rh = 42.0f * s;
            g_layer(HLY(LY_GROUND));
            g_line(vx - rw, vy - rh * 0.6f, vx - rw, vy + rh * 0.6f, 1.2f, AL(sn * a));
            g_line(vx + rw, vy - rh * 0.6f, vx + rw, vy + rh * 0.6f, 1.2f, AL(sn * a));
        }
        if (ub >= 0) {
            const hw_t *r = &T[ub];
            float lv = sat(r->lv * 5.0f), rw = 60.0f * s, rh = 42.0f * s, line[2 * 24];
            int j;
            for (j = 0; j < 24; j++) {
                line[2 * j] = vx - rw + (float)j / 23.0f * rw * 2.0f;
                line[2 * j + 1] = vy + rh - 2.0f * s - bp[(j * 5 + n * 3) % HW_NST] * 3.0f * s * lv;
            }
            g_layer(HLY(LY_UNDER));
            g_poly(line, 24, 0, 0.6f + s * 0.4f, AL(a * r->a * (0.2f + 0.7f * lv)));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* chords: a ring lit in their colour, travelling with the rest */
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        if (r->kind != HK_GROUND)
            continue;
        HW_EACH(ev, k, (uint32_t)(beat * 8.0f)) {
            float z = 1.0f - (float)(now - ev->w) / (beat * 8.0f), s;
            if (z <= 0.05f)
                continue;
            s = 0.18f / z;
            g_layer(HLY(LY_GROUND));
            tun_ring(vx, vy, s, 1.0f + s * 0.5f, AL(r->a * (1.0f - z) * 0.9f));
        }
    }
    for (k = 0; k < NTRK; k++)
        if (T[k].kind == HK_DRUM) {
            float s1 = hw_spark(k) * T[k].a;
            sp = s1 > sp ? s1 : sp;
        }
    for (q = 0; q < 36u; q++) {                            /* hats: dust streaking past */
        float an = hw_rnd((float)q * 9.1f), zz = hw_rnd((float)q * 4.3f) + (float)(now % 100000u) * 0.00035f, z, s, rr, x, y, len, c = cos_turns(an), sn2 = sin_turns(an);
        zz -= (float)(int32_t)zz;
        z = 1.0f - zz;
        if (z < 0.05f)
            z = 0.05f;
        s = 0.18f / z;
        rr = 30.0f * s;
        x = vx + c * rr;
        y = vy + sn2 * rr * 0.7f;
        len = 3.0f * s * (0.3f + sp);
        g_layer(HL_N);
        g_line(x, y, x + c * len, y + sn2 * len * 0.7f, 0.7f, (0.08f + 0.6f * sp) * ((1.0f - z) * 2.0f > 1.0f ? 1.0f : (1.0f - z) * 2.0f));
    }
    for (k = 0; k < NTRK; k++) {                           /* arps and plucks: sparks running along the walls */
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        if (r->kind != HK_STAR)
            continue;
        HW_EACH(ev, k, (uint32_t)(beat * 4.0f)) {
            float z = 1.0f - (float)(now - ev->w) / (beat * 4.0f), s, rw, rh, x, y, l;
            if (z <= 0.05f)
                continue;
            s = 0.18f / z;
            rw = 60.0f * s;
            rh = 42.0f * s;
            x = ((ev->m + r->nth) % 2u) ? vx + rw : vx - rw;
            y = vy + (0.6f - hw_pos(ev->m) * 1.2f) * rh;
            l = (1.0f - z) * r->a;
            g_layer(HLY(LY_SKY));
            g_glow(x, y, 2.0f + 3.0f * s, AC(0.5f * l));
            g_layer(HL_N);
            g_disc(x, y, 0.6f + 0.4f * s, l);
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* the lead: lamps on the ceiling riding toward you */
        const hw_t *r = &T[k];
        uint32_t m = 60, last, slot = r->nth < 2u ? r->nth : 1u, j;
        float hit, lv;
        if (r->kind != HK_LEAD)
            continue;
        hit = hw_hit(k, 4000, 240.0f, &last, &m);
        lv = sat(sat(r->lv * 6.0f) * 1.3f + hit * 0.5f);
        tun_rail[slot][i16] = (uint8_t)(hw_pos(m) * 255.0f);
        tun_rlv[slot][i16] = (uint8_t)(lv * 255.0f);
        for (j = 0; j < 32u; j++) {
            uint32_t ix = (i16 + 32u - j) % 32u;
            float l = (float)tun_rlv[slot][ix] / 255.0f, ps = (float)tun_rail[slot][ix] / 255.0f, z0 = 1.0f - ((float)j + f16) / 32.0f,
                  z1 = z0 + 0.5f / 32.0f, s0, s1, a;
            if (l < 0.05f || z0 <= 0.04f)
                continue;
            s0 = 0.18f / z0;
            s1 = 0.18f / z1;
            a = l * r->a * ((1.0f - z0) * 1.6f > 1.0f ? 1.0f : (1.0f - z0) * 1.6f);
            g_layer(HLY(LY_SKY));
            g_line(vx + (ps - 0.5f) * 1.5f * 60.0f * s0, vy - 42.0f * s0 + 2.5f * s0, vx + (ps - 0.5f) * 1.5f * 60.0f * s1, vy - 42.0f * s1 + 2.5f * s1,
                   (0.5f + s0 * 0.5f) > 2.6f ? 2.6f : 0.5f + s0 * 0.5f, AL(a * 0.95f));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* harsh: violet tears in the near rings */
        const hw_t *r = &T[k];
        float h = hw_hit(k, 800, 200.0f, 0, 0), lv = sat(r->lv * 6.0f), z = 1.0f - fr / 8.0f, s = 0.18f / (z > 0.05f ? z : 0.05f), rw = 60.0f * s, rh = 42.0f * s;
        uint32_t seed = now / 60u;
        if (r->kind != HK_STORM)
            continue;
        h = (h > lv ? h : lv) * r->a;
        if (h < 0.05f)
            continue;
        g_layer(HLY(LY_STORM));
        for (q = 0; q < 6u; q++) {
            float x = vx - rw + hw_rnd((float)q + (float)(seed % 997u)) * rw * 2.0f, j = (hw_rnd((float)q * 2.1f + (float)(seed % 113u)) - 0.5f) * 10.0f;
            g_line(x, vy - rh, x + j, vy - rh + 6.0f + hw_rnd((float)q) * 6.0f, 0.8f, AC(h));
        }
    }
}

/* ----------------------------------------------------------------- PULSAR --- */
/* Ridgelines of the last bars stacked back to front (the newest in front); each 16th a line. Every sound shapes the
 * same lines in its own place and colour: the bass a broad swell in the middle, kick and snare sharp peaks, toms either
 * side, hats a fine ripple, the cymbal a ripple at the right; pads a slow hump across, a drone a steady hump at the left;
 * the lead a narrow peak (further right for higher notes), arps small hopping peaks, chords a cluster; harsh a jagged
 * stretch at the right edge. Hidden lines left out by a floating horizon (no fills) */
#define PU_ROWS 22u
#define PU_PTS 40
typedef struct { uint8_t lv[NTRK], m[NTRK], lanes; } pu_row_t;
static pu_row_t pu_row[PU_ROWS] __attribute__((section(".pool")));
static uint32_t pu_n16 = 0xFFFFFFFFu, pu_head;
static float pu_bump(float x, float c, float w) { float q = (x - c) / w; q = 1.0f - q * q; return q > 0.0f ? q * q : 0.0f; }
static void hw_pulsar(uint32_t now, const hw_t *T, float beat, float barMs, float e)
{
    const float x0 = 44.0f, x1 = 196.0f, top = HW_Y0 + 22.0f, bottom = HW_Y0 + 158.0f, amp = 22.0f;
    uint32_t n16 = (uint32_t)((float)now / (beat * 0.25f)), k, r;
    float sky[PU_PTS];
    int i;
    (void)barMs; (void)e;
    if (n16 != pu_n16) {                                   /* a new 16th: a new line in front */
        pu_n16 = n16;
        pu_head = (pu_head + 1u) % PU_ROWS;
        memset(&pu_row[pu_head], 0, sizeof pu_row[0]);
    }
    {                                                      /* the newest line follows the sound until the next 16th */
        pu_row_t *w = &pu_row[pu_head];
        for (k = 0; k < NTRK; k++) {
            const hw_t *t = &T[k];
            const hw_ev_t *ev;
            uint32_t m = 60, last;
            float lv = sat(t->lv * 6.0f) * t->a;
            if (t->kind == 0xFF)
                continue;
            (void)hw_hit(k, 4000, 240.0f, &last, &m);
            if ((uint8_t)(lv * 255.0f) > w->lv[k])
                w->lv[k] = (uint8_t)(lv * 255.0f);
            w->m[k] = (uint8_t)m;
            if (t->kind == HK_DRUM)
                HW_EACH(ev, k, (uint32_t)(beat * 0.25f)) w->lanes |= (uint8_t)(1u << (ev->lane & 7u));
        }
    }
    for (i = 0; i < PU_PTS; i++)
        sky[i] = 1e9f;
    for (r = 0; r < PU_ROWS; r++) {                        /* front (newest) to back: a line shows above all in front of it */
        const pu_row_t *w = &pu_row[(pu_head + PU_ROWS - r) % PU_ROWS];
        float base = bottom - (bottom - top) * (float)r / (float)(PU_ROWS - 1u), fade = 0.35f + 0.65f * (1.0f - (float)r / (float)PU_ROWS),
              py = 0.0f, px = 0.0f;
        int pl = 0, pvis = 0;
        for (i = 0; i < PU_PTS; i++) {
            float x = (float)i / (float)(PU_PTS - 1), c[5] = {0, 0, 0, 0, 0}, tot, y, sx = x0 + (x1 - x0) * x;
            int dom = -1, j, vis;
            for (k = 0; k < NTRK; k++) {
                float l = (float)w->lv[k] / 255.0f, ps = hw_pos(w->m[k]);
                switch (T[k].kind) {
                case HK_UNDER: c[0] += l * pu_bump(x, 0.5f, 0.3f) * (0.6f + 0.4f * absf(sin_turns(x * 1.3f + (float)w->m[k] * 0.05f))); break;
                case HK_DRUM: break;
                case HK_PAD: c[2] += l * 0.35f * (0.5f + 0.5f * sin_turns(x * 1.4f + (float)w->m[k] * 0.1f)) * pu_bump(x, 0.5f, 0.6f); break;
                case HK_DRONE: c[2] += l * 0.5f * pu_bump(x, 0.2f, 0.16f); break;
                case HK_LEAD: c[3] += l * 0.9f * pu_bump(x, 0.25f + 0.5f * ps, 0.035f); break;
                case HK_STAR: c[3] += l * 0.6f * pu_bump(x, 0.15f + 0.7f * ps, 0.025f); break;
                case HK_GROUND: c[1] += l * 0.5f * (pu_bump(x, 0.3f + 0.4f * ps - 0.04f, 0.025f) + pu_bump(x, 0.3f + 0.4f * ps, 0.025f) + pu_bump(x, 0.3f + 0.4f * ps + 0.04f, 0.025f)); break;
                case HK_STORM: if (x > 0.82f) c[4] += l * 0.5f * hw_rnd((float)i * 1.7f + (float)(pu_n16 - r) * 0.31f); break;
                default: break;
                }
            }
            if (w->lanes) {                                /* the drums, from the lanes hit in the 16th */
                uint32_t ln = w->lanes;
                c[1] += (ln & 1u ? 1.6f * pu_bump(x, 0.47f, 0.05f) : 0.0f) + (ln & 2u ? 1.3f * pu_bump(x, 0.56f, 0.04f) : 0.0f) +
                        (ln & 32u ? 0.9f * pu_bump(x, 0.38f, 0.04f) : 0.0f) + (ln & 64u ? 0.9f * pu_bump(x, 0.64f, 0.04f) : 0.0f) +
                        (ln & 12u ? 0.18f * hw_rnd((float)i * 1.3f + (float)(pu_n16 - r)) : 0.0f) +
                        (ln & 16u ? 0.3f * hw_rnd((float)i * 2.9f + (float)(pu_n16 - r)) * (x > 0.7f ? 1.0f : 0.0f) : 0.0f) +
                        (ln & 128u ? 0.6f * pu_bump(x, 0.72f, 0.03f) : 0.0f);
            }
            tot = c[0] + c[1] + c[2] + c[3] + c[4];
            for (j = 0; j < 5; j++)
                if (c[j] > 0.03f && (dom < 0 || c[j] > c[dom]))
                    dom = j;
            y = base - tot * amp;
            vis = y < sky[i] - 0.3f;
            if (i && vis && pvis) {
                static const uint8_t LYR[5] = {LY_UNDER, LY_GROUND, LY_ATMO, LY_SKY, LY_STORM};
                g_layer(pl >= 0 ? HLY(LYR[pl]) : HLY(LY_SKY));
                g_line(px, py, sx, y, 0.9f, (pl >= 0 ? AL(0.45f + (tot < 0.55f ? tot : 0.55f)) : AC(0.32f)) * fade);
            }
            px = sx;
            py = y;
            pl = dom;
            pvis = vis;
            if (y < sky[i])
                sky[i] = y;
        }
    }
}

/* ----------------------------------------------------------------- PYLONS --- */
/* An industrial plain under power lines (built for EBM). The masts are bare lines of light, no crossbars. The wires are
 * the bass's alone: it sways them and each note sends a pulse along; the kick strobes every mast top, the snare runs
 * down one mast, hats spark at the tops, the cymbal shimmers them; pads a green mist rising from the ground, a drone a
 * glow pulsing on the far horizon; the lead an electric arc between two mast tops (low notes left, high right); arps
 * sparks hopping from top to top; chords a row of tops lit together; harsh violet discharges from a mast to the ground */
static const int16_t PY_M[12][3] = {{-20, 20, 32}, {40, 22, 34}, {100, 24, 36}, {160, 23, 35}, {220, 21, 33}, {270, 20, 32},
                                    {-40, 46, 62}, {60, 52, 70}, {170, 50, 68}, {280, 46, 62}, {10, 96, 100}, {200, 100, 105}};   /* x, height, depth % */
static float py_top(uint32_t i, float hz) { return hz - (float)PY_M[i][1] * (float)PY_M[i][2] * 0.009f - (PY_M[i][2] >= 100 ? 10.0f : 0.0f); }
static void hw_pylons(uint32_t now, const hw_t *T, float beat, float barMs, float e)
{
    const float hz = HW_Y0 + 118.0f;
    static const uint8_t ROW0[3] = {0, 6, 10}, ROWN[3] = {6, 4, 2};
    uint32_t k, q, rw;
    float kick = hw_lane_hit(now, T, 0, 260.0f, 0), sn = hw_lane_hit(now, T, 1, 400.0f, 0), cym = hw_lane_hit(now, T, 4, 1200.0f, 0), sp = 0.0f, bp[HW_NST];
    int ub = -1;
    hw_nl_t nl[16];
    (void)e;
    hw_stars2(now, 50, hz - 20.0f);
    for (k = 0; k < NTRK; k++) {                           /* drones: a glow pulsing on the far horizon */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f);
        if (r->kind != HK_DRONE)
            continue;
        g_layer(HLY(LY_ATMO));
        g_glow(r->nth ? 180.0f : 60.0f, hz, 40.0f, AC(r->a * (0.1f + 0.3f * lv) * (0.75f + 0.25f * hw_sin(now, 2200.0f, (float)k))));
    }
    for (k = 0; k < NTRK; k++) {                           /* pads, choirs: banks of green mist drifting over the ground below
                                                            * the horizon, their own space (Dec 8, the user: "a wall of green
                                                            * gradient ... something more organic"): soft glows in clumps,
                                                            * each drifting and breathing on its own, ragged edges */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f);
        if (r->kind != HK_PAD || lv < 0.01f)
            continue;
        g_layer(HLY(LY_ATMO));
        for (q = 0; q < 6u; q++) {                         /* six banks, near ones lower and larger */
            float fq = (float)q + (float)r->nth * 6.0f, dep = (float)(q % 3u) / 2.0f,
                  x = hw_rnd(fq * 3.7f) * 280.0f + (float)now * (0.0015f + 0.0012f * hw_rnd(fq * 1.9f)) * (q & 1u ? 1.0f : -1.0f),
                  br = 0.55f + 0.45f * hw_sin(now, 2600.0f + 900.0f * hw_rnd(fq * 5.3f), fq), y = hz + 7.0f + dep * 16.0f;
            int j;
            x = x - 280.0f * (float)(int)(x / 280.0f);
            if (x < 0.0f)
                x += 280.0f;
            x -= 20.0f;
            for (j = 0; j < 6; j++) {                      /* a bank: six small glows side by side, uneven, merging into a
                                                            * low, ragged streak (a round glow alone reads as a blob) */
                float o = ((float)j - 2.5f) * (6.0f + 3.0f * dep) + (hw_rnd(fq * 7.1f + (float)j) - 0.5f) * 6.0f,
                      rr = (3.0f + 3.0f * dep + 4.0f * lv) * (0.6f + 0.6f * hw_rnd(fq + (float)j * 2.3f)) * (j == 0 || j == 5 ? 0.6f : 1.0f),
                      yy = y + (hw_rnd(fq * 2.9f + (float)j) - 0.5f) * 3.0f + 1.5f * hw_sin(now, 1900.0f, fq + (float)j);
                if (yy - rr < hz + 1.0f)
                    rr = yy - hz - 1.0f;
                g_glow(x + o, yy, rr, AC((0.14f + 0.45f * lv) * br * r->a));
            }
        }
        g_line(0.0f, hz, 240.0f, hz, 0.7f, AL((0.2f + 0.35f * lv) * r->a));
    }
    g_layer(HLY(LY_SKY));
    g_line(0.0f, hz, 240.0f, hz, 0.6f, AC(0.2f));
    for (k = 0; k < NTRK; k++)
        if (T[k].kind == HK_UNDER && !T[k].nth) {
            ub = (int)k;
            hw_bass(k, &T[k], bp, 0);
        }
    for (rw = 0; rw < 3u; rw++)                            /* the wires: the bass's alone */
        for (q = ROW0[rw]; q + 1u < ROW0[rw] + ROWN[rw]; q++) {
            float xa = (float)PY_M[q][0], xb = (float)PY_M[q + 1u][0], ya = py_top(q, hz), yb = py_top(q + 1u, hz), sa = (float)PY_M[q][2] / 100.0f,
                  line[2 * 25], lv = ub >= 0 ? sat(T[ub].lv * 5.0f) : 0.0f, a = ub >= 0 ? T[ub].a : 1.0f;
            int j;
            for (j = 0; j <= 24; j++) {
                float u = (float)j / 24.0f, sag = sin_turns(u * 0.5f) * (6.0f + 6.0f * sa) + (ub >= 0 ? bp[(j * 5 + (int)q * 7) % HW_NST] * 2.5f * lv * sa : 0.0f);
                line[2 * j] = xa + (xb - xa) * u;
                line[2 * j + 1] = ya + (yb - ya) * u + sag;
            }
            g_layer(HLY(LY_UNDER));
            g_poly(line, 25, 0, 0.5f + sa * 0.7f, AC((0.18f + 0.45f * lv * sa) * a));
            if (ub >= 0) {                                 /* a note's pulse running along */
                uint32_t last, m;
                float h = hw_hit((uint32_t)ub, 1200, 300.0f, &last, &m), ag = (float)(now - last), u = ag / 320.0f;
                if (h > 0.0f && u < 1.0f) {
                    g_layer(HL_N);
                    g_glow(xa + (xb - xa) * u, ya + (yb - ya) * u + sin_turns(u * 0.5f) * (6.0f + 6.0f * sa), 3.0f + 3.0f * sa, 0.9f * (1.0f - u) * a);
                }
            }
        }
    for (k = 0; k < NTRK; k++)
        if (T[k].kind == HK_DRUM) {
            float s1 = hw_spark(k) * T[k].a;
            sp = s1 > sp ? s1 : sp;
        }
    {
        uint32_t snm = (uint32_t)(now / (uint32_t)(beat * 4.0f) * 3u + 7u) % 12u;   /* (the snare's mast: another each bar) */
        for (q = 0; q < 12u; q++) {                        /* the masts: bare lines of light, a light at each top */
            float x = (float)PY_M[q][0], s = (float)PY_M[q][2] / 100.0f, yt = py_top(q, hz), spark = sp * (hw_rnd((float)q + (float)(now / 70u % 100000u) * 0.71f) > 0.55f ? 1.0f : 0.0f),
                  hot = q == snm ? sn : 0.0f, c = cym * (0.5f + 0.5f * hw_rnd((float)q + (float)(now / 50u % 100000u)));
            g_layer(hot > 0.1f ? HLY(LY_GROUND) : HLY(LY_SKY));
            g_line(x - 3.0f * s, hz + 2.0f * s, x, yt, 0.6f + s * 0.6f, (hot > 0.1f ? AL(hot) : AC(0.22f + 0.25f * s)));
            g_line(x, yt, x + 3.0f * s, hz + 2.0f * s, 0.6f + s * 0.6f, (hot > 0.1f ? AL(hot) : AC(0.22f + 0.25f * s)));
            g_layer(HLY(LY_GROUND));
            g_glow(x, yt, 3.0f + 5.0f * s, AL(0.12f + 0.75f * kick + 0.5f * spark + 0.4f * c));
            g_layer(HL_N);
            g_rect(x - 0.8f, yt - 0.8f, 1.6f, 1.6f, 0.4f + 0.6f * kick);
            if (kick > 0.05f) {                            /* the wet ground: each light flashes back on the kick, thin */
                float yr = hz + (hz - yt) * 0.6f;
                if (yr > HW_Y1 - 2.0f)
                    yr = HW_Y1 - 2.0f;
                g_layer(HLY(LY_GROUND));
                g_beam(x, hz + 2.0f, x, yr, 0.6f, 0.3f, AC(0.6f * kick), 0.0f, 0.8f);
            }
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* chords: a row of mast tops lit together */
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        if (r->kind != HK_GROUND)
            continue;
        HW_EACH(ev, k, 900) {
            float f = 1.0f - (float)(now - ev->w) / 900.0f;
            uint32_t row = r->nth ? 0u : 1u;
            g_layer(HLY(LY_GROUND));
            for (q = ROW0[row]; q < ROW0[row] + ROWN[row]; q++)
                g_glow((float)PY_M[q][0], py_top(q, hz), 6.0f + 6.0f * f, AL(0.8f * f * r->a));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* arps and plucks: sparks hopping from top to top */
        const hw_t *r = &T[k];
        uint32_t n;
        if (r->kind != HK_STAR)
            continue;
        n = hw_notes(k, r, barMs, beat, nl);
        for (q = 0; q < n; q++) {
            uint32_t i0 = ((uint32_t)nl[q].m * 7u + r->nth * 2u) % 5u;
            float l = nl[q].l * r->a, xa = (float)PY_M[i0][0], ya = py_top(i0, hz), xb = (float)PY_M[i0 + 1u][0], yb = py_top(i0 + 1u, hz);
            g_layer(HLY(LY_SKY));
            g_glow(xa, ya, 3.0f + 5.0f * l, AC(0.6f * l));
            if (nl[q].hot)
                g_line(xa, ya, xa + (xb - xa) * 0.5f, ya + (yb - ya) * 0.5f - 3.0f, 0.6f, AL(l));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* harsh: violet discharges from a near mast to the ground */
        const hw_t *r = &T[k];
        float h = hw_hit(k, 600, 150.0f, 0, 0), lv = sat(r->lv * 6.0f);
        uint32_t seed = now / 55u, mi = r->nth ? 11u : 10u;
        if (r->kind != HK_STORM)
            continue;
        h = (h > lv ? h : lv) * r->a;
        if (h < 0.05f)
            continue;
        {
            float x = (float)PY_M[mi][0], y = py_top(mi, hz), pts[2 * 7];
            int j;
            for (j = 0; j < 7; j++) {
                pts[2 * j] = x + (hw_rnd((float)j + (float)(seed % 997u)) - 0.5f) * 14.0f * (j ? 1.0f : 0.0f);
                pts[2 * j + 1] = y + (hz + 4.0f - y) * (float)j / 6.0f;
            }
            g_layer(HLY(LY_STORM));
            g_poly(pts, 7, 0, 1.0f, AL(h));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* the lead: an electric arc between two mast tops, by the note */
        const hw_t *r = &T[k];
        uint32_t m = 60, last, pr, i0;
        float hit = hw_hit(k, 4000, 240.0f, &last, &m), lv = sat(sat(r->lv * 6.0f) * 1.3f + hit * 0.5f) * r->a, xa, ya, xb, yb;
        int pass;
        if (r->kind != HK_LEAD || lv < 0.03f)
            continue;
        pr = (uint32_t)(hw_pos(m) * 3.999f);               /* the far row's pairs 0..3 (a second lead: the middle row's) */
        i0 = r->nth ? 6u + (pr % 3u) : 1u + pr;
        xa = (float)PY_M[i0][0];
        ya = py_top(i0, hz);
        xb = (float)PY_M[i0 + 1u][0];
        yb = py_top(i0 + 1u, hz);
        for (pass = 0; pass < 2; pass++) {
            float pts[2 * 10];
            int j;
            uint32_t seed = now / 55u;
            for (j = 0; j < 10; j++) {
                float u = (float)j / 9.0f, jj = (j == 0 || j == 9) ? 0.0f : (hw_rnd((float)(seed % 10000u) * 1.3f + (float)j * 7.0f + (float)pass * 3.0f) - 0.5f) * 10.0f * sin_turns(u * 0.5f);
                pts[2 * j] = xa + (xb - xa) * u + jj * 0.3f;
                pts[2 * j + 1] = ya + (yb - ya) * u - sin_turns(u * 0.5f) * 8.0f + jj;
            }
            g_layer(pass ? HL_N : HLY(LY_SKY));
            g_poly(pts, 10, 0, pass ? 0.9f : 3.0f, pass ? 0.9f * lv : AC(0.35f * lv));
        }
        g_layer(HLY(LY_SKY));
        g_glow(xa, ya, 7.0f, AL(0.6f * lv));
        g_glow(xb, yb, 7.0f, AL(0.6f * lv));
    }
}

/* ============================================================================================================
 * (Dec 8, the user: four more genres, each with its world; concepts: fm1-sk/world-concepts/genre_worlds.html)
 * AURORA (11, COLDWAVE), MERIDIAN (12, ITALO), CALDERA (13, POSTPUNK), ASHFALL (14, WITCH). The same grammar. */

/* the bass's first track (-1 none) and its live wave in bp, its level */
static int hw_bass_of(const hw_t *T, float *bp, float *lv)
{
    uint32_t k;
    for (k = 0; k < NTRK; k++)
        if (T[k].kind == HK_UNDER && !T[k].nth) {
            hw_bass(k, &T[k], bp, 0);
            *lv = sat(T[k].lv * 5.0f) * T[k].a;
            return (int)k;
        }
    *lv = 0.0f;
    return -1;
}
static float hw_sparks(const hw_t *T)                      /* the hats' sparkle, the drum tracks' most */
{
    uint32_t k;
    float sp = 0.0f;
    for (k = 0; k < NTRK; k++)
        if (T[k].kind == HK_DRUM) {
            float s1 = hw_spark(k) * T[k].a;
            sp = s1 > sp ? s1 : sp;
        }
    return sp;
}
static float hw_kind_lv(const hw_t *T, uint32_t kind, float *a)   /* the loudest track of a kind: its level 0..1 */
{
    uint32_t k;
    float best = 0.0f, aa = 0.0f;
    for (k = 0; k < NTRK; k++)
        if (T[k].kind == kind) {
            float l = sat(T[k].lv * 7.0f);
            if (l >= best) { best = l; aa = T[k].a; }
        }
    if (a)
        *a = aa;
    return best;
}

/* ----------------------------------------------------------------- AURORA --- */
/* Curtains of light over a dark, still plain, seen from the ground. The pads are the curtains (taller and brighter with
 * the chord, folding slowly), a drone their hem's steady glow, a choir a second curtain behind; the bass the horizon
 * itself (its live wave along the plain's edge, a warm seam under it); the kick a ripple over the plain, the snare one
 * fold flaring, hats glints on the curtains' top edge; the lead a thread along that edge (its height the note); arps
 * glints along the hem; chords folds lighting together; harsh violet static through the curtains */
static void hw_aurora(uint32_t now, const hw_t *T, float beat, float barMs, float e)
{
    const float hz = HW_Y0 + 128.0f;
    uint32_t k, q;
    float bp[HW_NST], blv, age, p, sp = hw_sparks(T), sn = hw_lane_hit(now, T, 1, 700.0f, 0);
    float fold = 30.0f + 180.0f * hw_rnd((float)(now / (uint32_t)(beat * 4.0f) % 1000u) * 1.3f);
    int bk = hw_bass_of(T, bp, &blv);
    hw_nl_t nl[16];
    (void)e;
    hw_stars2(now, 55, hz - 30.0f);
    for (k = 0; k < NTRK; k++) {                           /* pads, choirs: the curtains (a second pad: the far one) */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f), far = r->nth ? 1.0f : 0.0f;
        if (r->kind != HK_PAD || lv < 0.01f)
            continue;
        g_layer(HLY(LY_ATMO));
        for (q = 0; q < 49u; q++) {                        /* (soft, overlapping: a sheet, not a comb) */
            float x = (float)q * 5.0f, tt = (float)(now % 100000u) / 1000.0f,
                  base = hz - 40.0f - far * 14.0f + 8.0f * sin_turns(x * 0.0045f + tt * 0.04f + far) + 4.0f * sin_turns(x * 0.011f - tt * 0.05f),
                  sh = 0.55f + 0.45f * sin_turns(x * 0.019f + tt * (far > 0.0f ? 0.09f : 0.14f) + 0.5f * sin_turns(x * 0.005f + tt * 0.03f)),
                  h = (20.0f + 50.0f * lv) * (0.5f + 0.5f * sh) * (1.0f - 0.25f * far),
                  a = (0.08f + 0.5f * lv) * sh * (1.0f - 0.5f * far) + sn * 0.6f * (1.0f - sat(hw_absf(x - fold) / 26.0f)) * (1.0f - far);
            g_beam(x, base, x, base - h, 7.0f, 5.0f, AC(0.7f * a * r->a), 0.0f, 1.0f);
            if (!r->nth && sp > 0.05f && hw_rnd(x * 1.7f + (float)(now / 80u % 10000u)) > 0.94f) {
                g_layer(HL_N);
                g_rect(x - 0.5f, base - h - 1.0f, 1.0f, 1.0f, 0.8f * sp);
                g_layer(HLY(LY_ATMO));
            }
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* drones: the hem's steady glow */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f);
        if (r->kind != HK_DRONE)
            continue;
        g_layer(HLY(LY_ATMO));
        for (q = 0; q < 5u; q++)
            g_glow(24.0f + (float)q * 48.0f, hz - 40.0f, 22.0f, AC(r->a * (0.08f + 0.22f * lv)));
    }
    for (k = 0; k < NTRK; k++) {                           /* chords: folds lighting together */
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        if (r->kind != HK_GROUND)
            continue;
        HW_EACH(ev, k, 900) {
            float f = 1.0f - (float)(now - ev->w) / 900.0f;
            uint32_t j;
            g_layer(HLY(LY_GROUND));
            for (j = 0; j < 3u; j++) {
                float x = 30.0f + (float)(((uint32_t)ev->m * 5u + j * 3u) % 10u) * 20.0f;
                g_beam(x, hz - 38.0f, x, hz - 80.0f, 5.0f, 3.0f, AL(0.6f * f * r->a), 0.0f, 1.0f);
            }
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* arps and plucks: glints along the hem */
        const hw_t *r = &T[k];
        uint32_t n;
        if (r->kind != HK_STAR)
            continue;
        n = hw_notes(k, r, barMs, beat, nl);
        for (q = 0; q < n; q++) {
            float x = 12.0f + (float)(((uint32_t)nl[q].m * 7u + r->nth * 3u) % 24u) * 9.0f, l = nl[q].l;
            g_layer(HLY(LY_SKY));
            g_glow(x, hz - 42.0f, 3.0f + 5.0f * l, AC(0.6f * l));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* harsh: violet static through the curtains */
        const hw_t *r = &T[k];
        float h = hw_hit(k, 600, 150.0f, 0, 0), lv = sat(r->lv * 6.0f);
        uint32_t seed = now / 55u;
        if (r->kind != HK_STORM)
            continue;
        h = (h > lv ? h : lv) * r->a;
        if (h < 0.05f)
            continue;
        g_layer(HLY(LY_STORM));
        for (q = 0; q < 10u; q++) {
            float x = hw_rnd((float)(seed % 10000u) + (float)q * 2.1f) * 240.0f, y = hz - 40.0f - hw_rnd((float)q + (float)(seed % 977u)) * 50.0f;
            g_line(x, y, x + (hw_rnd((float)q * 3.3f) - 0.5f) * 4.0f, y - 7.0f, 0.7f, AC(h));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* the lead: a thread along the curtains' top edge */
        const hw_t *r = &T[k];
        uint32_t m = 60, last;
        float hit, lv, line[2 * 41], y0;
        int j;
        if (r->kind != HK_LEAD)
            continue;
        hit = hw_hit(k, 4000, 240.0f, &last, &m);
        lv = sat(sat(r->lv * 6.0f) * 1.3f + hit * 0.5f) * r->a;
        if (lv < 0.03f)
            continue;
        y0 = HW_Y0 + 44.0f - hw_pos(m) * 26.0f + (float)r->nth * 10.0f;
        for (j = 0; j <= 40; j++) {
            float x = (float)j * 6.0f;
            line[2 * j] = x;
            line[2 * j + 1] = y0 + 5.0f * sin_turns(x * 0.0048f + (float)(now % 40000u) / 40000.0f) +
                              0.9f * lv * sin_turns(x * 0.018f - (float)(now % 1000u) / 1000.0f);
        }
        g_layer(HLY(LY_SKY));
        g_poly(line, 41, 0, 0.6f + 0.3f * lv, AL(0.15f + 0.5f * lv));
        g_glow(120.0f + 90.0f * hw_sin(now, 3300.0f, 0.0f), y0, 4.0f + 6.0f * lv, AL(0.3f * lv));
    }
    hw_occ();                                              /* the plain hides the curtains' feet */
    g_rect(0.0f, hz, 240.0f, (float)HW_Y1 - hz + 2.0f, 0.04f);   /* (a near-0 level: dark, and what follows shows) */
    g_mode(G_MAX);
    g_layer(HLY(LY_GROUND));
    for (q = 1; q < 8u; q++) {                             /* the plain: lines spaced by depth */
        float y = hz + 2.0f + (float)(q * q) * 1.05f;
        g_line(0.0f, y, 240.0f, y, 0.6f, AC(0.1f + 0.02f * (float)(8u - q)));
    }
    if ((p = hw_lane_hit(now, T, 0, 1100.0f, &age)) > 0.0f) {   /* kick: a ripple spreading over the plain */
        float rr = 8.0f + 140.0f * age / 1100.0f;
        g_ellipse(120.0f, hz + 22.0f, rr, rr * 0.16f, 0.8f, AL(0.7f * p));
    }
    if (bk >= 0) {                                         /* the bass: the horizon's live wave and its seam */
        float line[2 * 61], amp = 1.0f + 4.0f * blv;
        int j;
        g_layer(HLY(LY_UNDER));
        for (j = 0; j < 4; j++) {                          /* (the seam: low, under the line) */
            float sq[8] = {(float)j * 60.0f, hz + 1.0f, (float)j * 60.0f + 60.0f, hz + 1.0f, (float)j * 60.0f + 60.0f, hz + 9.0f, (float)j * 60.0f, hz + 9.0f};
            g_fillv(sq, 4, hz + 1.0f, AC((0.1f + 0.3f * blv) * (0.7f + 0.3f * hw_sin(now, 2100.0f, (float)j))), hz + 9.0f, 0.0f);
        }
        for (j = 0; j <= 60; j++) {
            line[2 * j] = (float)j * 4.0f;
            line[2 * j + 1] = hz + bp[(j * 2) % HW_NST] * amp;
        }
        g_layer(HLY(LY_UNDER));
        g_poly(line, 61, 0, 0.9f + blv * 0.5f, AL(0.35f + 0.6f * blv));
    } else {
        g_layer(HLY(LY_GROUND));
        g_line(0.0f, hz, 240.0f, hz, 0.6f, AC(0.25f));
    }
}

/* --------------------------------------------------------------- MERIDIAN --- */
/* A plain of light lines running to a point on the horizon; the grid stays still, the music runs along it. The bass
 * pulses racing toward you on the two centre lines (low left, the octave above right); the kick a cross line rolling
 * toward you, the snare (clap) the whole grid brightening, open hats sparks at the far ends; pads soft banks of haze
 * drifting along the horizon, a drone a glow at the vanishing point; the lead the melody as points in the sky (newest
 * at the right); arps pulses on the outer lines; chords three lines lit; harsh violet breaks across the grid */
static void hw_meridian(uint32_t now, const hw_t *T, float beat, float barMs, float e)
{
    const float vx = 120.0f, vy = HW_Y0 + 72.0f, yb = (float)HW_Y1 + 2.0f;
    uint32_t k, q;
    float age, p, sn = hw_lane_hit(now, T, 1, 450.0f, 0), oh = hw_lane_hit(now, T, 3, 350.0f, 0), sp = hw_sparks(T), grid;
    hw_nl_t nl[16];
    (void)e;
    hw_stars2(now, 45, vy - 6.0f);
    for (k = 0; k < NTRK; k++) {                           /* pads: banks of haze along the horizon (as PYLONS' mist) */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f);
        if (r->kind != HK_PAD || lv < 0.01f)
            continue;
        g_layer(HLY(LY_ATMO));
        for (q = 0; q < 6u; q++) {
            float fq = (float)q + (float)r->nth * 6.0f, x = hw_rnd(fq * 4.1f) * 280.0f + (float)now * 0.004f * (0.6f + 0.6f * hw_rnd(fq)),
                  br = 0.6f + 0.4f * hw_sin(now, 2400.0f + 700.0f * hw_rnd(fq * 2.2f), fq);
            int j;
            x = x - 280.0f * (float)(int)(x / 280.0f) - 20.0f;
            for (j = 0; j < 6; j++)
                g_glow(x + ((float)j - 2.5f) * 7.0f, vy - 2.0f + (hw_rnd(fq * 3.0f + (float)j) - 0.5f) * 4.0f,
                       (4.0f + 5.0f * lv) * (0.6f + 0.6f * hw_rnd(fq + (float)j * 1.9f)), AC((0.12f + 0.4f * lv) * br * r->a));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* drones: a glow at the vanishing point */
        const hw_t *r = &T[k];
        if (r->kind != HK_DRONE)
            continue;
        g_layer(HLY(LY_ATMO));
        g_glow(vx, vy, 24.0f, AC(r->a * (0.1f + 0.3f * sat(r->lv * 7.0f))));
    }
    grid = 0.13f + 0.32f * sn;
    g_layer(HLY(LY_GROUND));
    for (q = 0; q <= 14u; q++) {                           /* the lines to the vanishing point */
        float d = (float)q - 7.0f, xb = vx + d * 34.0f, f = 1.0f - hw_absf(d) / 9.0f;
        g_line(vx, vy, xb, yb, 0.6f, AC(grid * f));
        if (hw_absf(d) > 1.0f && (oh > 0.05f || sp > 0.05f)) {   /* open hats (and hats): sparks at the far ends */
            g_layer(HL_N);
            g_rect(vx + d * 34.0f * 0.12f - 0.5f, vy + (yb - vy) * 0.12f - 0.5f, 1.2f, 1.2f, 0.9f * (oh > sp * 0.5f ? oh : sp * 0.5f));
            g_layer(HLY(LY_GROUND));
        }
    }
    for (q = 1; q <= 7u; q++) {                            /* the cross lines at fixed depths */
        float z = (float)q / 7.0f, y = vy + (yb - vy) * z * z;
        g_line(0.0f, y, 240.0f, y, 0.6f, AC(grid * 0.6f * z));
    }
    if ((p = hw_lane_hit(now, T, 0, 500.0f, &age)) > 0.0f) {   /* kick: a cross line rolling toward you */
        float z = 0.2f + 0.8f * age / 500.0f, y = vy + (yb - vy) * z * z;
        g_line(0.0f, y, 240.0f, y, 1.2f, AL(0.85f * p));
    }
    for (k = 0; k < NTRK; k++) {                           /* chords: three lines lit */
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        if (r->kind != HK_GROUND)
            continue;
        HW_EACH(ev, k, 900) {
            float f = 1.0f - (float)(now - ev->w) / 900.0f;
            uint32_t j;
            for (j = 0; j < 3u; j++) {
                float d = (float)((int32_t)(((uint32_t)ev->m * 3u + j * 5u) % 13u) - 6);
                g_beam(vx, vy, vx + d * 34.0f, yb, 0.6f, 2.0f, 0.0f, AL(0.7f * f * r->a), 0.6f);
            }
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* the bass: pulses toward you, low left, the octave right */
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        uint32_t lo = 127;
        if (r->kind != HK_UNDER)
            continue;
        HW_EACH(ev, k, 700) if (ev->m < lo) lo = ev->m;
        HW_EACH(ev, k, 700) {
            float ag = (float)(now - ev->w), z = ag / 420.0f, side = ev->m >= lo + 7u ? 1.0f : -1.0f, y, x, y2, x2;
            if (z >= 1.0f)
                continue;
            if (r->nth)
                side *= 2.0f;
            y = vy + (yb - vy) * z;
            x = vx + side * 34.0f * z;
            y2 = vy + (yb - vy) * (z > 0.15f ? z - 0.15f : 0.0f);
            x2 = vx + side * 34.0f * (z > 0.15f ? z - 0.15f : 0.0f);
            g_layer(HLY(LY_UNDER));
            g_glow(x, y, 2.0f + 7.0f * z, AC(0.55f * (1.0f - z) * r->a));
            g_beam(x2, y2, x, y, 0.4f, 1.0f + 1.5f * z, 0.0f, AL((1.0f - z * 0.8f) * r->a), 0.4f);
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* arps and plucks: pulses on the outer lines */
        const hw_t *r = &T[k];
        uint32_t n;
        if (r->kind != HK_STAR)
            continue;
        n = hw_notes(k, r, barMs, beat, nl);
        for (q = 0; q < n; q++) {
            float d = (float)(((uint32_t)nl[q].m * 5u + r->nth) % 2u ? 5 : -5) + (float)(nl[q].m % 3u) * (nl[q].m % 2u ? 1.0f : -1.0f),
                  z = 0.25f + 0.6f * (1.0f - nl[q].l), l = nl[q].l;
            g_layer(HLY(LY_SKY));
            g_glow(vx + d * 34.0f * z, vy + (yb - vy) * z, 2.0f + 4.0f * l, AC(0.7f * l * r->a));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* harsh: violet breaks across the grid */
        const hw_t *r = &T[k];
        float h = hw_hit(k, 600, 150.0f, 0, 0), lv = sat(r->lv * 6.0f);
        uint32_t seed = now / 60u;
        if (r->kind != HK_STORM)
            continue;
        h = (h > lv ? h : lv) * r->a;
        if (h < 0.05f)
            continue;
        g_layer(HLY(LY_STORM));
        for (q = 0; q < 6u; q++) {
            float y = vy + 6.0f + hw_rnd((float)(seed % 10000u) + (float)q) * (yb - vy - 6.0f), x = hw_rnd((float)q * 2.7f + (float)(seed % 991u)) * 200.0f;
            g_line(x, y, x + 14.0f + 20.0f * hw_rnd((float)q), y, 0.8f, AC(h));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* the lead: the melody as points in the sky, newest right */
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        float px = 0.0f, py = 0.0f, mem = barMs * 2.0f;
        int has = 0;
        if (r->kind != HK_LEAD)
            continue;
        HW_EACH(ev, k, (uint32_t)mem) {                   /* (oldest first) */
            float ag = (float)(now - ev->w), x = 222.0f - ag / mem * 200.0f, y = vy - 12.0f - hw_pos(ev->m) * 40.0f - (float)r->nth * 6.0f,
                  f = 1.0f - ag / mem, hot = ag < 250.0f ? 1.0f - ag / 250.0f : 0.0f;
            g_layer(HLY(LY_SKY));
            if (has)
                g_line(px, py, x, y, 0.6f, AC(0.35f * f * r->a));
            g_glow(x, y, 2.0f + 8.0f * hot, AC((0.25f * f + 0.5f * hot) * r->a));
            g_layer(HL_N);
            g_disc(x, y, 0.8f + 0.8f * hot, (0.35f * f + 0.6f * hot) * r->a);
            px = x;
            py = y;
            has = 1;
        }
    }
}

/* ---------------------------------------------------------------- CALDERA --- */
/* Looking down into a glowing crater from its rim. The bass the molten surface in the bowl (its edge the live wave,
 * glowing with each note); the kick a ring of heat rising out of it, the snare a surge of light running out along the
 * near rim, toms embers thrown left and right, hats sparks over the surface; pads puffs of vapour rising and drifting,
 * a drone the bowl's deep glow pulsing; the lead a bright point along the far rim (left low, right high) with a trail;
 * arps sparks hopping along the rim; chords the rim lit in sections; harsh violet cracks over the surface */
static void hw_caldera(uint32_t now, const hw_t *T, float beat, float barMs, float e)
{
    const float cx = 120.0f, cy = HW_Y0 + 78.0f, rx = 114.0f, ry = 28.0f, my0 = HW_Y0 + 96.0f, mx = 72.0f, my = 11.0f, rim = HW_Y0 + 128.0f;
    uint32_t k, q;
    float bp[HW_NST], blv, age, p, sp = hw_sparks(T);
    int bk = hw_bass_of(T, bp, &blv), j;
    hw_nl_t nl[16];
    (void)e;
    hw_stars2(now, 40, cy - 20.0f);
    g_layer(HLY(LY_GROUND));                               /* the far rim and the inner walls */
    {
        float line[2 * 33];
        uint32_t w;
        for (w = 0; w < 4u; w++) {
            float f = (float)w / 4.0f, ex = rx + (mx - rx) * f, ey = ry + (my - ry) * f, ecy = cy + (my0 - cy) * f;
            for (j = 0; j <= 32; j++) {
                float an = 0.5f + (float)j / 64.0f;
                line[2 * j] = cx + cos_turns(an) * ex;
                line[2 * j + 1] = ecy + sin_turns(an) * ey;
            }
            g_poly(line, 33, 0, 0.7f, AC(w ? 0.08f + 0.03f * (float)w : 0.32f));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* drones: the bowl's deep glow, pulsing slowly */
        const hw_t *r = &T[k];
        if (r->kind != HK_DRONE)
            continue;
        g_layer(HLY(LY_ATMO));
        g_glow(cx, my0, 60.0f, AC(r->a * (0.08f + 0.25f * sat(r->lv * 7.0f)) * (0.7f + 0.3f * hw_sin(now, 2600.0f, 0.0f))));
    }
    g_layer(HLY(LY_UNDER));                                /* the bass: the molten surface */
    g_glow(cx, my0, 80.0f, AC(0.04f + 0.14f * blv));
    {
        float line[2 * 48];
        for (j = 0; j < 48; j++) {
            float an = (float)j / 48.0f, wv = bk >= 0 ? bp[(j * 5) % HW_NST] * (0.8f + 2.4f * blv) : 0.0f;
            line[2 * j] = cx + cos_turns(an) * (mx + wv);
            line[2 * j + 1] = my0 + sin_turns(an) * (my + wv * 0.3f);
        }
        g_ellipse(cx, my0, mx, my, 0.0f, AC(0.06f + 0.2f * blv));
        g_ellipse(cx, my0, mx * 0.55f, my * 0.55f, 0.0f, AC(0.05f + 0.16f * blv));
        g_layer(HLY(LY_UNDER));
        g_poly(line, 48, 1, 1.0f, AL(0.3f + 0.55f * blv));
    }
    if ((p = hw_lane_hit(now, T, 0, 700.0f, &age)) > 0.0f) {   /* kick: a ring of heat rising out of the bowl */
        float f = age / 700.0f;
        g_layer(HLY(LY_GROUND));
        g_ellipse(cx, my0 - f * 60.0f, mx * (1.0f + 0.6f * f), my * (1.0f + f), 0.8f + p, AL(0.8f * p));
    }
    if (sp > 0.05f)                                        /* hats: sparks over the surface */
        for (q = 0; q < 8u; q++) {
            float x = cx + (hw_rnd((float)q * 3.1f + (float)(now / 70u % 10000u)) - 0.5f) * mx * 1.6f, y = my0 - 3.0f - hw_rnd((float)q * 5.3f + (float)(now / 70u % 977u)) * 14.0f;
            g_layer(HL_N);
            g_rect(x - 0.5f, y - 0.5f, 1.1f, 1.1f, 0.9f * sp);
        }
    for (q = 0; q < 2u; q++) {                             /* toms: embers thrown left and right */
        float a2;
        if ((p = hw_lane_hit(now, T, 5u + q, 800.0f, &a2)) > 0.0f) {
            float dir = q ? 1.0f : -1.0f, f = a2 / 800.0f;
            uint32_t i;
            g_layer(HLY(LY_UNDER));
            for (i = 0; i < 5u; i++) {
                float s = 50.0f + 25.0f * hw_rnd((float)i + (float)q * 7.0f);
                g_glow(cx + dir * f * s * (0.6f + 0.1f * (float)i), my0 - f * (60.0f - (float)i * 6.0f) + f * f * 70.0f, 3.0f, AL(0.9f * p));
            }
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* pads, choirs: puffs of vapour rising and drifting */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f);
        if (r->kind != HK_PAD || lv < 0.01f)
            continue;
        g_layer(HLY(LY_ATMO));
        for (q = 0; q < 9u; q++) {
            float fq = (float)q + (float)r->nth * 9.0f, life = (float)((now + (uint32_t)(hw_rnd(fq) * 9000.0f)) % 9000u) / 9000.0f,
                  x = cx + (hw_rnd(fq * 3.3f) - 0.5f) * mx * 1.4f + life * 24.0f, y = my0 - 6.0f - life * 70.0f;
            g_glow(x, y, 6.0f + life * 16.0f, AC((0.06f + 0.3f * lv) * sin_turns(life * 0.5f) * r->a));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* chords: the far rim lit in sections */
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        if (r->kind != HK_GROUND)
            continue;
        HW_EACH(ev, k, 900) {
            float f = 1.0f - (float)(now - ev->w) / 900.0f, a0 = 0.55f + (float)(((uint32_t)ev->m * 3u) % 8u) * 0.05f;
            g_layer(HLY(LY_GROUND));
            {
                float seg[2 * 7];
                for (j = 0; j < 7; j++) {
                    float an = a0 + (float)j * 0.01f;
                    seg[2 * j] = cx + cos_turns(an) * rx;
                    seg[2 * j + 1] = cy + sin_turns(an) * ry;
                }
                g_poly(seg, 7, 0, 1.4f, AL(0.8f * f * r->a));
            }
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* arps: sparks hopping along the far rim */
        const hw_t *r = &T[k];
        uint32_t n;
        if (r->kind != HK_STAR)
            continue;
        n = hw_notes(k, r, barMs, beat, nl);
        for (q = 0; q < n; q++) {
            float an = 0.52f + (float)(((uint32_t)nl[q].m * 7u + r->nth * 3u) % 12u) / 12.0f * 0.46f;
            g_layer(HLY(LY_SKY));
            g_glow(cx + cos_turns(an) * rx, cy + sin_turns(an) * ry, 2.0f + 4.0f * nl[q].l, AC(0.7f * nl[q].l * r->a));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* harsh: violet cracks over the surface */
        const hw_t *r = &T[k];
        float h = hw_hit(k, 600, 150.0f, 0, 0), lv = sat(r->lv * 6.0f);
        uint32_t seed = now / 60u;
        if (r->kind != HK_STORM)
            continue;
        h = (h > lv ? h : lv) * r->a;
        if (h < 0.05f)
            continue;
        g_layer(HLY(LY_STORM));
        for (q = 0; q < 5u; q++) {
            float x = cx + (hw_rnd((float)(seed % 10000u) + (float)q) - 0.5f) * mx * 1.4f, y = my0 + (hw_rnd((float)q * 2.1f + (float)(seed % 97u)) - 0.5f) * my;
            g_line(x, y, x + 10.0f, y + (hw_rnd((float)q * 5.0f) - 0.5f) * 4.0f, 0.8f, AC(h));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* the lead: a bright point along the far rim, its trail */
        const hw_t *r = &T[k];
        uint32_t m = 60, last;
        float hit, lv, an;
        static float ca[NTRK] = {0.75f, 0.75f, 0.75f, 0.75f};
        if (r->kind != HK_LEAD)
            continue;
        hit = hw_hit(k, 4000, 240.0f, &last, &m);
        lv = sat(sat(r->lv * 6.0f) * 1.3f + hit * 0.5f) * r->a;
        an = 0.56f + 0.38f * hw_pos(m);
        for (q = 0; q < 12u; q++) {
            float b0 = ca[k] - (an - ca[k]) * (float)q * 0.6f;
            g_layer(HLY(LY_SKY));
            g_disc(cx + cos_turns(b0) * rx, cy + sin_turns(b0) * ry - (float)r->nth * 4.0f, 0.9f, AL((0.15f + 0.6f * lv) * (1.0f - (float)q / 12.0f)));
        }
        ca[k] += (an - ca[k]) * 0.15f;
        if (lv > 0.03f) {
            g_glow(cx + cos_turns(ca[k]) * rx, cy + sin_turns(ca[k]) * ry, 4.0f + 9.0f * lv, AL(0.2f + 0.5f * lv));
            g_layer(HL_N);
            g_disc(cx + cos_turns(ca[k]) * rx, cy + sin_turns(ca[k]) * ry, 1.3f, 0.5f + 0.5f * lv);
        }
    }
    {                                                      /* the near rim (in front), hiding the bowl's lower half */
        float c[16];
        uint32_t i;
        for (i = 0; i < 6u; i++) {
            float x = (float)i * 48.0f, d = (x - 120.0f) / 120.0f;
            c[2 * i] = x;
            c[2 * i + 1] = rim - 20.0f * (1.0f - d * d);
        }
        c[12] = 240.0f; c[13] = (float)HW_Y1 + 2.0f; c[14] = 0.0f; c[15] = (float)HW_Y1 + 2.0f;
        hw_occ();
        g_fill(c, 8, 0.04f);
        g_mode(G_MAX);
        g_layer(HLY(LY_GROUND));
        for (i = 0; i < 5u; i++)
            g_line(c[2 * i], c[2 * i + 1], c[2 * i + 2], c[2 * i + 3], 0.9f, AC(0.32f));
        if ((p = hw_lane_hit(now, T, 1, 600.0f, &age)) > 0.0f) {   /* snare: a surge running out along the near rim */
            float reach = sat(age / 160.0f);
            int32_t x;
            for (x = 0; x <= 240; x += 3) {
                float d = hw_absf((float)x - 120.0f) / 120.0f, fr;
                if (d > reach)
                    continue;
                fr = 1.0f - sat(hw_absf(d - reach) * 10.0f);
                g_layer(fr > 0.5f ? HL_N : HLY(LY_GROUND));
                g_rect((float)x - 1.5f, rim - 20.0f * (1.0f - d * d) - 0.7f, 3.0f, 1.4f, (fr > 0.5f ? 1.0f : AL(1.0f)) * p * (0.3f + 0.7f * fr));
            }
            g_layer(HLY(LY_GROUND));
            g_glow(cx, rim - 22.0f, 50.0f, AC(0.15f * p));
        }
    }
}

/* ---------------------------------------------------------------- ASHFALL --- */
/* Ash falling slowly through the dark onto soft drifts, embers glowing under them. The bass the embers (breathing with
 * each note); the kick a puff of ash lifting off the ground, the snare a gust pushing the fall sideways, hats (rolls)
 * bright flurries; pads the falling ash itself (thicker and brighter with the chord), a drone a low haze over the
 * drifts; the lead one bright flake drifting down (left low, right high) with a trail; arps single flakes catching
 * light; chords a cluster of bright flakes; harsh violet sparks in the fall */
static void hw_ashfall(uint32_t now, const hw_t *T, float beat, float barMs, float e)
{
    const float gy = HW_Y0 + 128.0f;
    uint32_t k, q;
    float bp[HW_NST], blv, age, p, sg, sp = hw_sparks(T), pa, plv = hw_kind_lv(T, HK_PAD, &pa);
    int bk = hw_bass_of(T, bp, &blv);
    hw_nl_t nl[16];
    (void)e;
    (void)bk;
    sg = hw_lane_hit(now, T, 1, 2200.0f, &age);            /* snare: a gust, easing off */
    sg = sg > 0.0f ? 24.0f * (1.0f - age / 2200.0f) * (1.0f - age / 2200.0f) : 0.0f;
    {                                                      /* the fall: always a little, the pads thicken and light it */
        uint32_t n = 50u + (uint32_t)(80.0f * plv * pa);
        g_layer(plv > 0.01f ? HLY(LY_ATMO) : HLY(LY_GROUND));
        for (q = 0; q < n; q++) {
            float fq = (float)q, spd = 0.006f + 0.01f * hw_rnd(fq * 6.1f), y = HW_Y0 + (float)((int)(hw_rnd(fq * 2.9f) * 9000.0f + (float)(now % 1000000u) * spd) % (int)(gy - HW_Y0 + 6.0f)),
                  x = hw_rnd(fq * 1.3f) * 270.0f - 15.0f + 5.0f * hw_sin(now, 2000.0f + 900.0f * hw_rnd(fq), fq) + sg * (y - HW_Y0) / (gy - HW_Y0),
                  s = hw_rnd(fq * 8.8f), a = (0.22f + 0.55f * plv * pa) * (0.5f + 0.5f * s);
            g_rect(x - 0.5f, y - 0.5f, s > 0.85f ? 1.4f : 0.9f, s > 0.85f ? 1.4f : 0.9f, AC(a));
        }
    }
    if (sp > 0.05f)                                        /* hats, rolls: bright flurries near the top */
        for (q = 0; q < 10u; q++) {
            g_layer(HL_N);
            g_rect(hw_rnd((float)q * 7.0f + (float)(now / 45u % 10000u)) * 240.0f, HW_Y0 + 8.0f + hw_rnd((float)q * 3.0f + (float)(now / 45u % 997u)) * 60.0f, 1.2f, 1.2f, 0.85f * sp);
        }
    for (k = 0; k < NTRK; k++) {                           /* arps and plucks: single flakes catching light */
        const hw_t *r = &T[k];
        uint32_t n;
        if (r->kind != HK_STAR)
            continue;
        n = hw_notes(k, r, barMs, beat, nl);
        for (q = 0; q < n; q++) {
            float x = 20.0f + hw_pos(nl[q].m) * 200.0f, y = HW_Y0 + 20.0f + (1.0f - nl[q].l) * 80.0f;
            g_layer(HLY(LY_SKY));
            g_glow(x, y, 2.0f + 4.0f * nl[q].l, AC(0.7f * nl[q].l * r->a));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* chords: a cluster of bright flakes */
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        if (r->kind != HK_GROUND)
            continue;
        HW_EACH(ev, k, 1200) {
            float f = 1.0f - (float)(now - ev->w) / 1200.0f, x = 40.0f + (float)((uint32_t)ev->m * 37u % 160u);
            uint32_t j;
            g_layer(HLY(LY_GROUND));
            for (j = 0; j < 5u; j++)
                g_disc(x + (hw_rnd((float)j + (float)ev->m) - 0.5f) * 20.0f, HW_Y0 + 30.0f + (1.0f - f) * 50.0f + (float)j * 5.0f, 0.9f, AL(f * r->a));
        }
    }
    for (k = 0; k < NTRK; k++) {                           /* harsh: violet sparks in the fall */
        const hw_t *r = &T[k];
        float h = hw_hit(k, 600, 150.0f, 0, 0), lv = sat(r->lv * 6.0f);
        uint32_t seed = now / 50u;
        if (r->kind != HK_STORM)
            continue;
        h = (h > lv ? h : lv) * r->a;
        if (h < 0.05f)
            continue;
        g_layer(HLY(LY_STORM));
        for (q = 0; q < 12u; q++)
            g_rect(hw_rnd((float)(seed % 10000u) + (float)q) * 240.0f, HW_Y0 + hw_rnd((float)q * 3.1f + (float)(seed % 977u)) * (gy - HW_Y0), 1.3f, 1.3f, AC(h));
    }
    for (k = 0; k < NTRK; k++) {                           /* the lead: one bright flake drifting down, its trail */
        const hw_t *r = &T[k];
        uint32_t m = 60, last;
        float hit, lv, x, y, ag;
        if (r->kind != HK_LEAD)
            continue;
        hit = hw_hit(k, 4000, 240.0f, &last, &m);
        lv = sat(sat(r->lv * 6.0f) * 1.3f + hit * 0.5f) * r->a;
        if (lv < 0.03f)
            continue;
        ag = (float)(now - last);
        x = 30.0f + hw_pos(m) * 180.0f + 5.0f * hw_sin(now, 1400.0f, (float)k);
        y = HW_Y0 + 12.0f + (ag * 0.026f < gy - HW_Y0 - 20.0f ? ag * 0.026f : gy - HW_Y0 - 20.0f) + (float)r->nth * 8.0f;
        g_layer(HLY(LY_SKY));
        g_beam(x, y - 22.0f, x, y, 0.3f, 1.0f, 0.0f, AC(0.45f * lv), 0.6f);
        g_glow(x, y, 3.0f + 8.0f * lv, AL(0.15f + 0.5f * lv));
        g_layer(HL_N);
        g_disc(x, y, 1.0f, 0.4f + 0.6f * lv);
    }
    {                                                      /* the drifts (in front) */
        float c[16];
        uint32_t i;
        for (i = 0; i < 6u; i++) {
            float x = (float)i * 48.0f;
            c[2 * i] = x;
            c[2 * i + 1] = gy + 6.0f * sin_turns(x * 0.004f + 0.16f) + 3.0f * sin_turns(x * 0.011f);
        }
        c[12] = 240.0f; c[13] = (float)HW_Y1 + 2.0f; c[14] = 0.0f; c[15] = (float)HW_Y1 + 2.0f;
        hw_occ();
        g_rect(0.0f, gy + 10.0f, 240.0f, (float)HW_Y1 - gy - 8.0f, 0.04f);
        for (i = 0; i < 5u; i++) {                         /* (a strip under each segment: the drifts' top) */
            float qd[8] = {c[2 * i], c[2 * i + 1], c[2 * i + 2], c[2 * i + 3], c[2 * i + 2], gy + 11.0f, c[2 * i], gy + 11.0f};
            g_fill(qd, 4, 0.04f);
        }
        g_mode(G_MAX);
        g_layer(HLY(LY_UNDER));                            /* the bass: embers glowing up through the ash: small coals,
                                                            * each flickering on its own, brighter with each note */
        for (i = 0; i < 18u; i++) {
            float fi = (float)i, x = 6.0f + fi * 13.2f + (hw_rnd(fi * 3.7f) - 0.5f) * 8.0f, y = gy + 14.0f + hw_rnd(fi * 1.9f) * 12.0f,
                  fl = 0.55f + 0.45f * hw_sin(now, 500.0f + 700.0f * hw_rnd(fi * 5.1f), fi * 2.3f);
            g_glow(x, y, 2.5f + 3.0f * blv * fl, AC((0.06f + 0.5f * blv) * fl));
        }
        g_layer(HLY(LY_GROUND));
        for (i = 0; i < 5u; i++)
            g_line(c[2 * i], c[2 * i + 1], c[2 * i + 2], c[2 * i + 3], 0.7f, AC(0.18f));
        for (q = 1; q < 3u; q++)
            g_line(0.0f, gy + 6.0f + (float)q * 9.0f, 240.0f, gy + 4.0f + (float)q * 9.0f + 3.0f * (float)(q & 1u), 0.6f, AC(0.1f));
    }
    for (k = 0; k < NTRK; k++) {                           /* drones: a low haze over the drifts */
        const hw_t *r = &T[k];
        if (r->kind != HK_DRONE)
            continue;
        g_layer(HLY(LY_ATMO));
        for (q = 0; q < 5u; q++)
            g_glow(24.0f + (float)q * 48.0f, gy - 2.0f, 18.0f, AC(r->a * (0.06f + 0.2f * sat(r->lv * 7.0f))));
    }
    if ((p = hw_lane_hit(now, T, 0, 1300.0f, &age)) > 0.0f) {   /* kick: a puff of ash lifting off the ground */
        float f = age / 1300.0f;
        g_layer(HLY(LY_GROUND));
        for (q = 0; q < 16u; q++) {
            float an = 0.05f + 0.4f * hw_rnd((float)q * 2.2f), s = 30.0f + 30.0f * hw_rnd((float)q * 5.5f);
            g_rect(120.0f + cos_turns(an) * s * f * 1.6f - 0.5f, gy - 2.0f - sin_turns(an) * s * f + f * f * 18.0f, 1.1f, 1.1f, AL(0.8f * p));
        }
    }
}
