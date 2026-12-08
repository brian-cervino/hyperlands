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
    for (k = 0; k < NTRK; k++) {                           /* pads, choirs: a green mist rising from the ground */
        const hw_t *r = &T[k];
        float lv = sat(r->lv * 7.0f), tp;
        if (r->kind != HK_PAD || lv < 0.01f)
            continue;
        tp = hz - 8.0f - lv * 12.0f - (float)r->nth * 4.0f;   /* (Dec 8, the user: it took the world over: low and faint) */
        {
            float c4[8] = {0.0f, tp, 240.0f, tp, 240.0f, hz + 3.0f, 0.0f, hz + 3.0f};
            g_layer(HLY(LY_ATMO));
            g_fillv(c4, 4, tp, 0.0f, hz, AC(0.16f * lv * r->a));
        }
        for (q = 0; q < 2u; q++) {                         /* its slow bands */
            float yy = hz - 3.0f - (float)q * (4.0f + lv * 4.0f) + hw_sin(now, 1900.0f + (float)q * 500.0f, (float)q) * 1.5f;
            g_line(0.0f, yy, 240.0f, yy, 0.6f, AC(0.22f * lv * r->a * (1.0f - (float)q * 0.35f)));
        }
        g_layer(HLY(LY_ATMO));
        g_line(0.0f, hz, 240.0f, hz, 0.8f, AL((0.25f + 0.5f * lv) * r->a));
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
    for (q = 10; q < 12u; q++) {                           /* the foreground: from each near mast a line sweeps down past you
                                                            * (the bass's too: its sway, its pulse) */
        float xa = (float)PY_M[q][0], ya = py_top(q, hz), xb = q == 10u ? 92.0f : 150.0f, yb = HW_Y1 + 4.0f, line[2 * 25],
              lv = ub >= 0 ? sat(T[ub].lv * 5.0f) : 0.0f, a = ub >= 0 ? T[ub].a : 1.0f;
        int j;
        for (j = 0; j <= 24; j++) {
            float u = (float)j / 24.0f;
            line[2 * j] = xa + (xb - xa) * u;
            line[2 * j + 1] = ya + (yb - ya) * u * u + sin_turns(u * 0.5f) * 10.0f + (ub >= 0 ? bp[(j * 5 + (int)q * 11) % HW_NST] * 3.0f * lv : 0.0f);
        }
        g_layer(HLY(LY_UNDER));
        g_poly(line, 25, 0, 1.4f, AC((0.2f + 0.5f * lv) * a));
        if (ub >= 0) {
            uint32_t last, m;
            float h = hw_hit((uint32_t)ub, 1200, 300.0f, &last, &m), u = (float)(now - last) / 260.0f;
            if (h > 0.0f && u < 1.0f) {
                g_layer(HL_N);
                g_glow(xa + (xb - xa) * u, ya + (yb - ya) * u * u + sin_turns(u * 0.5f) * 10.0f, 5.0f, 0.9f * (1.0f - u) * a);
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
            {                                              /* the wet ground below: each light reflected, a streak toward you */
                float yr = hz + (hz - yt) * 0.9f, l = 0.2f + 0.8f * kick + 0.5f * spark + 0.4f * c;
                if (yr > HW_Y1 - 2.0f)
                    yr = HW_Y1 - 2.0f;
                g_layer(HLY(LY_GROUND));
                g_beam(x, hz + 2.0f, x, yr, 0.8f + 1.4f * s, 0.4f, AC(0.6f * l), 0.0f, 0.8f);
                g_glow(x, hz + (yr - hz) * 0.25f, 2.0f + 4.0f * s, AC(0.35f * l));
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
