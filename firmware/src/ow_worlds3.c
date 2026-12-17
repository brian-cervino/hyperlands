/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 16): four worlds in ETHER and PULSAR's spirit, from the Launch Visuals canvas the user chose them on:
 * simple, line-drawn, every one telling what the sound does. CHROMA (16) the harmony, GRID (17) a wireframe floor the
 * bass rolls through, WIRE (18) circuit traces a core sends pulses down, STREAM (19) columns of data and a glitch at
 * each hit. Included by ow_ui.c after ow_worlds2.c. Each: (now, T, beat) as the others; the layer colours, a muted
 * track faint (T[k].a). No spotlights, no symbols. */

#ifndef OW_PROTO_WORLDS
#define OW_PROTO_WORLDS 0   /* (Dec 16) GRID WIRE STREAM SCOPE CYCLE SCORE RANGE VEIL: prototypes, not built */
#endif
static float w3_min(float a, float b) { return a < b ? a : b; }

/* ---------------------------------------------------------------- CHROMA --- */
/* The twelve notes on a ring (C at the top, clockwise). The notes each track holds light their places: a chord (pads,
 * stabs, drones) the shape joining them, the bass a spoke from the middle to its root, a lead a bright dot on an outer
 * ring with the trail of its last notes, the drums a ring of 16 ticks inside that walks the bar and flashes on a hit */
#define CH_CX 120.0f
#define CH_CY (HW_Y0 + 85.0f)
#define CH_R 58.0f
static void ch_at(uint32_t pc, float r, float *x, float *y)
{
    float t = (float)(pc % 12u) / 12.0f;
    *x = CH_CX + r * sin_turns(t);
    *y = CH_CY - r * cos_turns(t);
}
static void hw_chroma(uint32_t now, const hw_t *T, float beat)
{
    uint32_t k, i, pc;
    float x, y, xy[2 * 13];
    g_mode(G_MAX);
    g_layer(HL_N);
    for (i = 0; i < 48u; i++) {                            /* the ring, and its twelve places */
        float a0 = (float)i / 48.0f, a1 = (float)(i + 1u) / 48.0f;
        g_line(CH_CX + CH_R * sin_turns(a0), CH_CY - CH_R * cos_turns(a0), CH_CX + CH_R * sin_turns(a1),
               CH_CY - CH_R * cos_turns(a1), 0.8f, 0.14f);
    }
    for (pc = 0; pc < 12u; pc++) {
        ch_at(pc, CH_R, &x, &y);
        g_disc(x, y, 1.3f, 0.28f);
    }
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const track_t *t = &trk[k];
        uint32_t held = 0, n = 0;
        float a = r->a, lv = 0.35f + 0.65f * sat(r->lv * 8.0f);
        if (r->kind == 0xFF)
            continue;
        for (i = 0; i < NVOICE; i++)                       /* the notes it holds, as pitch classes */
            if (t->v[i].active && t->v[i].gate)
                held |= 1u << (t->v[i].note % 12u);
        g_layer(HLY(r->ly));
        if (r->kind == HK_DRUM) {                          /* 16 ticks walking the bar; a hit flashes them */
            float bar = (float)now / (beat * 4.0f), hit = hw_hit(k, 400, 90.0f, 0, 0);
            uint32_t cur = (uint32_t)((bar - (float)ifloor(bar)) * 16.0f) & 15u;
            for (i = 0; i < 16u; i++) {
                float u = (float)i / 16.0f, r0 = 15.0f, r1 = i % 4u ? 19.0f : 22.0f;
                g_line(CH_CX + r0 * sin_turns(u), CH_CY - r0 * cos_turns(u), CH_CX + r1 * sin_turns(u), CH_CY - r1 * cos_turns(u),
                       i == cur ? 1.6f : 1.0f, AC(a * (i == cur ? 1.0f : i % 4u ? 0.25f : 0.5f) * (0.6f + 0.4f * hit)));
            }
            if (hit > 0.2f)
                g_glow(CH_CX, CH_CY, 26.0f, AL(0.35f * hit * a));
            continue;
        }
        if (r->kind == HK_LEAD || r->kind == HK_STAR) {    /* the outer ring: the last notes, the newest brightest */
            const hw_ev_t *ev;
            float ro = CH_R + 12.0f;
            HW_EACH(ev, k, 1600) {
                float age = (float)(now - ev->w) / 1600.0f;
                ch_at(ev->m, ro, &x, &y);
                g_disc(x, y, 1.0f + 2.2f * (1.0f - age), AC(a * (1.0f - age) * 0.8f));
            }
            for (pc = 0; pc < 12u; pc++)
                if ((held >> pc) & 1u) {
                    ch_at(pc, ro, &x, &y);
                    g_glow(x, y, 9.0f, AL(0.6f * a * lv));
                    g_layer(HL_N);
                    g_disc(x, y, 2.2f, a);
                    g_layer(HLY(r->ly));
                }
            continue;
        }
        if (!held)
            continue;
        if (r->kind == HK_UNDER) {                         /* the bass: a spoke to its lowest held note */
            uint32_t lo = 127;
            for (i = 0; i < NVOICE; i++)
                if (t->v[i].active && t->v[i].gate && t->v[i].note < lo)
                    lo = t->v[i].note;
            ch_at(lo, CH_R, &x, &y);
            g_beam(CH_CX, CH_CY, x, y, 1.0f, 3.0f, AC(0.15f * a), AC(0.7f * a * lv), 0.8f);
            g_glow(x, y, 12.0f, AL(0.55f * a * lv));
            g_disc(x, y, 4.0f, AL(a));
            continue;
        }
        for (pc = 0; pc < 12u; pc++)                       /* a chord: the shape joining its notes */
            if ((held >> pc) & 1u) {
                ch_at(pc, CH_R, &xy[2 * n], &xy[2 * n + 1]);
                n++;
            }
        if (n >= 2u) {
            g_poly(xy, (int)n, n > 2u, 3.0f, AC(0.18f * a * lv));
            g_poly(xy, (int)n, n > 2u, 1.3f, AC(0.9f * a * lv));
        }
        for (i = 0; i < n; i++) {
            g_glow(xy[2 * i], xy[2 * i + 1], 8.0f, AL(0.5f * a * lv));
            g_disc(xy[2 * i], xy[2 * i + 1], 2.4f, AL(a));
        }
    }
}

#if OW_PROTO_WORLDS   /* (Dec 16: a prototype the user passed on; kept, not built) */
/* ------------------------------------------------------------------ GRID --- */
/* A wireframe floor to a glowing horizon. The bass rolls through it: a wave of raised lines in its colour, from far to
 * near over each half bar, as high as it is loud; each drum hit lights a line across (the kick the nearest, the snare
 * further, the rest far); pads and drones light the horizon; a lead is a beam standing at its note's place */
#define GR_ROWS 15
#define GR_COLS 17
static void hw_grid(uint32_t now, const hw_t *T, float beat)
{
    const float hz = HW_Y0 + 44.0f, vx = 120.0f, fl = HW_Y1 - hz;
    float z[GR_ROWS], ba = 0.0f, bz, ph, xy[2 * (GR_COLS > GR_ROWS ? GR_COLS : GR_ROWS)], flash[GR_ROWS];
    uint32_t k, i, j;
    for (i = 0; i < (uint32_t)GR_ROWS; i++) {
        z[i] = 1.0f;
        for (j = 0; j < i; j++)
            z[i] *= 1.2f;
        flash[i] = 0.0f;
    }
    ph = (float)now / (beat * 2.0f);
    ph -= (float)ifloor(ph);
    bz = 1.0f + 7.0f * (1.0f - ph);                        /* the wave: far to near over half a bar */
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        if (r->kind == HK_UNDER)
            ba = ba > sat(r->lv * 7.0f) * r->a ? ba : sat(r->lv * 7.0f) * r->a;
        if (r->kind == HK_DRUM)
            HW_EACH(ev, k, 260) {
                uint32_t row = ev->lane == 0 ? 1u : ev->lane == 1 ? 3u : 6u + (ev->lane % 4u);
                float f = (1.0f - (float)(now - ev->w) / 260.0f) * r->a;
                if (row < (uint32_t)GR_ROWS && f > flash[row])
                    flash[row] = f;
            }
    }
    g_mode(G_MAX);
    for (k = 0; k < NTRK; k++)                             /* the horizon: pads and drones */
        if (T[k].kind == HK_PAD || T[k].kind == HK_DRONE) {
            float l = sat(T[k].lv * 6.0f) * T[k].a;
            g_layer(HLY(T[k].ly));
            for (j = 0; j < 8u; j++)
                g_rect(0.0f, hz - 2.0f * (float)(j + 1u), 240.0f, 2.0f, AC(l * 0.3f * (1.0f - (float)j / 8.0f)));
        }
    g_layer(HLY(LY_ATMO));
    g_rect(0.0f, hz, 240.0f, 1.0f, AC(0.6f));
    for (i = 0; i < (uint32_t)GR_ROWS; i++) {              /* the rows, near to far */
        float d = (z[i] - bz) / 0.35f, up = ba * 22.0f * (d * d < 6.0f ? 1.0f / (1.0f + d * d * d * d) : 0.0f), y0 = hz + fl / z[i];
        int hot = up > 3.0f;
        for (j = 0; j < (uint32_t)GR_COLS; j++) {
            float xw = (float)j - (float)(GR_COLS - 1) * 0.5f;
            xy[2 * j] = vx + xw * 26.0f / z[i];
            xy[2 * j + 1] = y0 - up * (0.8f + 0.2f * cos_turns(xw * 0.08f + ph));
        }
        if (flash[i] > 0.05f) {
            g_layer(HLY(LY_GROUND));
            g_poly(xy, GR_COLS, 0, 2.6f, AC(0.3f * flash[i]));
            g_poly(xy, GR_COLS, 0, 1.2f, AL(flash[i]));
        } else if (hot) {
            g_layer(HLY(LY_UNDER));
            g_poly(xy, GR_COLS, 0, 2.6f, AC(0.25f));
            g_poly(xy, GR_COLS, 0, 1.2f, AL(w3_min(1.0f, up / 12.0f)));
        } else {
            g_layer(HL_N);
            g_poly(xy, GR_COLS, 0, 0.8f, 0.10f + 0.18f / z[i]);
        }
    }
    g_layer(HL_N);
    for (j = 0; j < (uint32_t)GR_COLS; j++) {              /* the lines into the distance */
        float xw = (float)j - (float)(GR_COLS - 1) * 0.5f;
        g_line(vx + xw * 26.0f, hz + fl, vx + xw * 26.0f / z[GR_ROWS - 1], hz + fl / z[GR_ROWS - 1], 0.8f, 0.16f);
    }
    for (k = 0; k < NTRK; k++) {                           /* a lead: a beam at its note */
        const hw_t *r = &T[k];
        uint32_t last, m = 60;
        float h, x;
        if (r->kind != HK_LEAD && r->kind != HK_STAR && r->kind != HK_STORM)
            continue;
        h = hw_hit(k, 2000, 260.0f, &last, &m);
        if (h < 0.05f && r->lv < 0.003f)
            continue;
        x = 24.0f + 192.0f * hw_pos(m);
        g_layer(HLY(r->ly));
        g_beam(x, HW_Y0 + 8.0f, x, hz, 1.0f, 2.0f, AC(0.2f * r->a), AL(0.9f * r->a), 0.7f);
        g_glow(x, HW_Y0 + 22.0f - 6.0f * h, 9.0f, AL(0.6f * r->a));
        g_layer(HL_N);
        g_disc(x, HW_Y0 + 22.0f - 6.0f * h, 1.8f, r->a);
    }
}

/* ------------------------------------------------------------------ WIRE --- */
/* A core in the middle and circuit traces from it to the edges, each track its own (in its colour). Each note sends a
 * pulse down one of its track's traces, out from the core; a held sound keeps its traces lit; a drum hit flashes the
 * core. Traces as polylines of up to 5 points */
typedef struct { uint8_t n; int16_t p[5][2]; } w3_trace_t;
static const w3_trace_t W3_TR[10] = {
    {5, {{103, 107}, {75, 107}, {60, 122}, {20, 122}, {5, 122}}}, {4, {{103, 112}, {80, 112}, {65, 127}, {65, 180}}},
    {4, {{137, 99}, {165, 99}, {185, 79}, {235, 79}}},            {4, {{137, 105}, {170, 105}, {190, 125}, {190, 185}}},
    {4, {{137, 111}, {160, 111}, {160, 148}, {230, 148}}},        {4, {{125, 90}, {125, 55}, {145, 35}, {145, 20}}},
    {5, {{115, 90}, {115, 60}, {90, 35}, {30, 35}, {15, 20}}},    {4, {{103, 98}, {70, 98}, {55, 83}, {10, 83}}},
    {4, {{120, 120}, {120, 150}, {140, 170}, {140, 188}}},        {4, {{130, 120}, {130, 140}, {150, 170}, {235, 170}}},
};
static float w3_len(const w3_trace_t *w)
{
    float l = 0.0f;
    uint32_t i;
    for (i = 0; i + 1u < w->n; i++) {
        float dx = (float)(w->p[i + 1][0] - w->p[i][0]), dy = (float)(w->p[i + 1][1] - w->p[i][1]);
        l += hw_absf(dx) > hw_absf(dy) ? hw_absf(dx) + 0.41f * hw_absf(dy) : hw_absf(dy) + 0.41f * hw_absf(dx);   /* (no sqrt) */
    }
    return l;
}
static void w3_at(const w3_trace_t *w, float f, float *x, float *y)   /* the point at f (0..1) along it */
{
    float l = w3_len(w) * f;
    uint32_t i;
    for (i = 0; i + 1u < w->n; i++) {
        float dx = (float)(w->p[i + 1][0] - w->p[i][0]), dy = (float)(w->p[i + 1][1] - w->p[i][1]),
              s = hw_absf(dx) > hw_absf(dy) ? hw_absf(dx) + 0.41f * hw_absf(dy) : hw_absf(dy) + 0.41f * hw_absf(dx);
        if (l <= s || i + 2u == w->n) {
            float t = s > 0.0f ? sat(l / s) : 0.0f;
            *x = (float)w->p[i][0] + dx * t;
            *y = (float)w->p[i][1] + dy * t;
            return;
        }
        l -= s;
    }
    *x = (float)w->p[0][0];
    *y = (float)w->p[0][1];
}
static void hw_wire(uint32_t now, const hw_t *T, float beat)
{
    const float cx = 120.0f, cy = HW_Y0 + 85.0f;
    float core = 0.0f, xy[10];
    uint32_t k, i, j;
    (void)beat;
    g_mode(G_MAX);
    for (i = 0; i < 10u; i++) {                            /* the traces, each lit by its track's level */
        const w3_trace_t *w = &W3_TR[i];
        const hw_t *r = &T[i % NTRK];
        float l = r->kind == 0xFF ? 0.0f : r->a * (0.18f + 0.5f * sat(r->lv * 6.0f));
        for (j = 0; j < w->n; j++) {
            xy[2 * j] = (float)w->p[j][0];
            xy[2 * j + 1] = (float)w->p[j][1];
        }
        g_layer(r->kind == 0xFF ? HL_N : HLY(r->ly));
        g_poly(xy, w->n, 0, 1.0f, AC(l));
        for (j = 1; j + 1u < w->n; j++)                    /* the bends' pads */
            g_disc(xy[2 * j], xy[2 * j + 1], 1.4f, AC(l * 0.9f));
    }
    for (k = 0; k < NTRK; k++) {                           /* the pulses: a note's runs out along one of its traces */
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        uint32_t n = 0;
        if (r->kind == 0xFF)
            continue;
        g_layer(HLY(r->ly));
        HW_EACH(ev, k, 700) {
            float f = (float)(now - ev->w) / 700.0f, x, y, x2, y2;
            const w3_trace_t *w = &W3_TR[(k + NTRK * ((ev->m + n) % 3u)) % 10u];
            n++;
            if (r->kind == HK_DRUM && ev->lane == 0)
                core = core > 1.0f - f ? core : 1.0f - f;
            w3_at(w, f, &x, &y);
            w3_at(w, f > 0.08f ? f - 0.08f : 0.0f, &x2, &y2);
            g_line(x2, y2, x, y, 1.8f, AL(r->a * (1.0f - f * 0.5f)));
            g_glow(x, y, 6.0f, AL(0.6f * r->a * (1.0f - f)));
            g_layer(HL_N);
            g_disc(x, y, 1.3f, r->a * (1.0f - f * 0.6f));
            g_layer(HLY(r->ly));
        }
    }
    g_layer(HLY(LY_GROUND));                               /* the core: its pins, its frame, a kick's flash */
    for (i = 0; i < 6u; i++) {
        float px = cx - 13.0f + 5.2f * (float)i;
        g_line(px, cy - 13.0f, px, cy - 17.0f, 0.9f, AC(0.6f));
        g_line(px, cy + 13.0f, px, cy + 17.0f, 0.9f, AC(0.6f));
    }
    if (core > 0.05f)
        g_glow(cx, cy, 30.0f, AL(0.45f * core));
    xy[0] = cx - 17.0f; xy[1] = cy - 13.0f; xy[2] = cx + 17.0f; xy[3] = cy - 13.0f;
    xy[4] = cx + 17.0f; xy[5] = cy + 13.0f; xy[6] = cx - 17.0f; xy[7] = cy + 13.0f;
    g_poly(xy, 4, 1, 1.2f, AL(0.7f + 0.3f * core));
}

/* ---------------------------------------------------------------- STREAM --- */
/* Columns of data falling, a group of six for each track (left to right), in its colour: dashes as bright and as fast
 * as the track is loud; each note drops a white head down a column of its group (by its pitch); each drum hit throws a
 * glitch band across, offset blocks in the leads' and harsh colours */
static void hw_stream(uint32_t now, const hw_t *T, float beat)
{
    const float top = HW_Y0 + 2.0f, bot = HW_Y1 - 2.0f, cw = 240.0f / 24.0f;
    uint32_t k, c, s;
    (void)beat;
    g_mode(G_MAX);
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        float l = r->kind == 0xFF ? 0.0f : sat(r->lv * 6.0f), a = r->a;
        if (r->kind == 0xFF)
            continue;
        g_layer(HLY(r->ly));
        for (c = 0; c < 6u; c++) {                         /* its columns: a fixed pattern of dashes, scrolling down */
            uint32_t col = k * 6u + c;
            float x = (float)col * cw + cw * 0.3f, w = r->kind == HK_UNDER ? cw * 0.55f : cw * 0.4f,
                  v = 0.012f + 0.03f * l + 0.004f * (float)c, off = (float)now * v;
            for (s = 0; s < 12u; s++) {
                float seg = hw_rnd((float)col * 3.1f + (float)s * 1.7f), h = r->kind == HK_PAD || r->kind == HK_DRONE ? 10.0f + 14.0f * seg : 3.0f + 9.0f * seg,
                      y = top + (float)s * 16.0f + off;
                y -= (bot - top + 10.0f) * (float)ifloor((y - top) / (bot - top + 10.0f));
                g_rect(x, y, w, w3_min(h, bot - y), AC(a * (0.10f + 0.35f * l) * (0.4f + 0.6f * hw_rnd(seg * 9.0f + (float)s))));
            }
        }
        HW_EACH(ev, k, 1500) {                             /* a note: a head falling down its column */
            float f = (float)(now - ev->w) / 1500.0f, x = (float)(k * 6u + ev->m % 6u) * cw + cw * 0.3f,
                  y = top + (bot - top) * f;
            g_rect(x - 1.0f, y - 12.0f, cw * 0.4f + 2.0f, 12.0f, AC(0.45f * a * (1.0f - f)));
            g_glow(x + cw * 0.2f, y, 7.0f, AL(0.5f * a * (1.0f - f)));
            g_layer(HL_N);
            g_rect(x, y - 4.0f, cw * 0.4f, 6.0f, a * (1.0f - f * 0.6f));
            g_layer(HLY(r->ly));
        }
        if (r->kind == HK_DRUM)                            /* a hit: a glitch band across the screen */
            HW_EACH(ev, k, 160) {
                float f = 1.0f - (float)(now - ev->w) / 160.0f,
                      y = top + 20.0f + hw_rnd((float)(ev->w % 9973u) * 0.37f) * (bot - top - 40.0f);
                uint32_t b;
                for (b = 0; b < 14u; b++) {
                    float bx = (float)b * 17.0f + 6.0f * (hw_rnd((float)b * 2.3f + (float)(ev->w % 997u)) - 0.5f),
                          bw = 6.0f + 10.0f * hw_rnd((float)b * 5.1f + (float)(ev->w % 389u));
                    g_layer(HLY(LY_SKY));
                    g_rect(bx, y, bw, 7.0f, AC(0.8f * f * a));
                    g_layer(HLY(LY_STORM));
                    g_rect(bx + 3.0f, y + 2.0f, bw * 0.8f, 4.0f, AC(0.7f * f * a));
                }
                g_layer(HLY(r->ly));
            }
    }
}

#endif

#if OW_PROTO_WORLDS   /* (Dec 16: a prototype the user passed on; kept, not built) */
/* ======================================================================================================================
 * (Dec 16, round 2: the user: "Chroma is the best; the others a little cheap looking"; references: shapes of many fine
 * parallel lines, contour stacks, rings from a glowing core) SCOPE (20), CYCLE (21), SCORE (22): prototypes, rendered as
 * clips (tests/zz_clips.c) before any is offered */

/* ----------------------------------------------------------------- SCOPE --- */
/* A vectorscope of the mix (fx.c ow_lr, after the master): mid up, side across, so a mono sound is a vertical line, a
 * wide pad a cloud, detuned stacks spinning loops. The last frames stay as fainter traces behind (phosphor), inside
 * faint rings; the middle glows with the level */
#define SC_PTS 128
#define SC_HIST 5
static int8_t sc_hist[SC_HIST][SC_PTS][2] __attribute__((section(".pool")));
static uint8_t sc_head;
static void hw_scope(uint32_t now, const hw_t *T, float beat)
{
    const float cx = 120.0f, cy = HW_Y0 + 85.0f, R = 70.0f;
    float xy[2 * SC_PTS], pk = 1.0f, lvl = 0.0f;
    uint32_t w = ow_lr.w, i, h, k;
    (void)now; (void)beat;
    for (i = 0; i < 256u; i++) {                           /* the peak sets the size (as a scope's gain) */
        float l = (float)ow_lr.l[i], r = (float)ow_lr.r[i], a = hw_absf(l + r) + hw_absf(l - r);
        pk = a > pk ? a : pk;
    }
    for (k = 0; k < NTRK; k++)
        lvl = lvl > T[k].lv * T[k].a ? lvl : T[k].lv * T[k].a;
    lvl = sat(lvl * 6.0f);
    sc_head = (uint8_t)((sc_head + 1u) % SC_HIST);
    for (i = 0; i < (uint32_t)SC_PTS; i++) {               /* this frame's trace, from the newest samples */
        uint32_t j = (w - (uint32_t)SC_PTS * 2u + i * 2u) & 255u, j1 = (j + 1u) & 255u, j0 = (j + 255u) & 255u;
        float l = ((float)ow_lr.l[j0] + 2.0f * (float)ow_lr.l[j] + (float)ow_lr.l[j1]) * 0.25f,   /* (smoothed: a softer trace) */
              r = ((float)ow_lr.r[j0] + 2.0f * (float)ow_lr.r[j] + (float)ow_lr.r[j1]) * 0.25f;
        sc_hist[sc_head][i][0] = (int8_t)clamp((int32_t)((l - r) / pk * 127.0f), -127, 127);
        sc_hist[sc_head][i][1] = (int8_t)clamp((int32_t)((l + r) / pk * 127.0f), -127, 127);
    }
    g_mode(G_MAX);
    g_layer(HL_N);
    for (k = 1; k <= 6u; k++) {                            /* the rings, fine and faint */
        float rr = R * (float)k / 6.0f, a0, a1;
        for (i = 0; i < 64u; i++) {
            a0 = (float)i / 64.0f;
            a1 = (float)(i + 1u) / 64.0f;
            g_line(cx + rr * sin_turns(a0), cy - rr * cos_turns(a0), cx + rr * sin_turns(a1), cy - rr * cos_turns(a1), 0.6f,
                   0.05f + 0.03f * (float)(k == 6u));
        }
    }
    g_line(cx, cy - R - 6.0f, cx, cy + R + 6.0f, 0.6f, 0.06f);
    g_line(cx - R - 6.0f, cy, cx + R + 6.0f, cy, 0.6f, 0.06f);
    if (lvl > 0.02f) {
        g_layer(HLY(LY_SKY));
        g_glow(cx, cy, 22.0f, AL(0.12f * lvl));
    }
    for (h = SC_HIST; h-- > 0u;) {                         /* oldest first, faintest; then the newest in front */
        const int8_t (*p)[2] = sc_hist[(sc_head + SC_HIST - h) % SC_HIST];
        float a = h == 0u ? 1.0f : 0.45f / (float)h;
        for (i = 0; i < (uint32_t)SC_PTS; i++) {
            xy[2 * i] = cx + (float)p[i][0] * R / 127.0f;
            xy[2 * i + 1] = cy - (float)p[i][1] * R / 127.0f;
        }
        g_layer(HLY(LY_SKY));
        if (h == 0u)
            g_poly(xy, SC_PTS, 0, 2.2f, AC(0.12f * lvl));
        g_poly(xy, SC_PTS, 0, h == 0u ? 0.8f : 0.6f, AL(a * (0.25f + 0.65f * lvl)));
    }
    if (lvl > 0.02f) {
        g_layer(HL_N);
        g_disc(cx, cy, 1.4f, 0.6f * lvl);
    }
}

/* ----------------------------------------------------------------- CYCLE --- */
/* The bar as a ring around a glowing core: each track its own band (track 1 innermost), its steps in this bar drawn
 * where they fall: a drum hit a bundle of fine radial lines (longer for kick and snare), a note an arc as long as it
 * lasts, further out for higher notes, of three fine parallel lines. A hand sweeps the bar; what it passes flares */
static void cy_arc(float cx, float cy, float r, float a0, float a1, float w, float a)
{
    float t;
    float step = 1.0f / 96.0f;
    for (t = a0; t < a1; t += step) {
        float u = t + step < a1 ? t + step : a1;
        g_line(cx + r * sin_turns(t), cy - r * cos_turns(t), cx + r * sin_turns(u), cy - r * cos_turns(u), w, a);
    }
}
static void hw_cycle(uint32_t now, const hw_t *T, float beat)
{
    const float cx = 120.0f, cy = HW_Y0 + 85.0f;
    uint32_t k, s;
    float hand = 0.0f, core = 0.0f;
    g_mode(G_MAX);
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const track_t *t = &trk[k];
        uint32_t len = (uint32_t)(t->p[P_SLEN] > 0 ? t->p[P_SLEN] : 16), cur = t->seq_idx % (len ? len : 1u), b0 = cur - cur % 16u;
        float r0 = 22.0f + 16.0f * (float)k, a = r->a;
        if (r->kind == 0xFF)
            continue;
        if (k == song.sel || !hand)
            hand = song.playing ? ((float)(cur % 16u) + 0.5f) / 16.0f : 0.0f;
        g_layer(HL_N);
        for (s = 0; s < 64u; s += 2u)                      /* the band's guide, dotted */
            g_disc(cx + r0 * sin_turns((float)s / 64.0f), cy - r0 * cos_turns((float)s / 64.0f), 0.5f, 0.12f);
        g_layer(HLY(r->ly));
        for (s = 0; s < 16u && b0 + s < len; s++) {
            const step_t *st = &t->step[b0 + s];
            float u = (float)s / 16.0f, lit = song.playing && s == cur % 16u ? 1.0f : 0.0f;   /* (the step the hand is on) */
            if (st->hit) {                                 /* drums: a bundle of fine radial lines per lane hit */
                uint32_t l;
                for (l = 0; l < 8u; l++)
                    if ((st->hit >> l) & 1u) {
                        float ln = l == 0u ? 9.0f : l == 1u ? 7.0f : 4.0f, du = 0.004f * (float)(l % 3u);
                        g_line(cx + r0 * sin_turns(u + du), cy - r0 * cos_turns(u + du), cx + (r0 + ln) * sin_turns(u + du),
                               cy - (r0 + ln) * cos_turns(u + du), 0.7f, AL(a * (0.45f + 0.55f * lit)));
                        g_line(cx + r0 * sin_turns(u + du + 0.006f), cy - r0 * cos_turns(u + du + 0.006f),
                               cx + (r0 + ln * 0.7f) * sin_turns(u + du + 0.006f), cy - (r0 + ln * 0.7f) * cos_turns(u + du + 0.006f), 0.6f,
                               AC(a * 0.5f));
                        if (l == 0u && lit > 0.5f)
                            core = 1.0f;
                    }
            }
            if (st->time == ST_NOTE && st->n) {            /* a note: an arc as long as its ties, out by its pitch */
                uint32_t e = s + 1u, j;
                float rr = r0 + 2.0f + 10.0f * hw_pos(st->note[0]), u1;
                while (e < 16u && b0 + e < len && t->step[b0 + e].time == ST_TIE)
                    e++;
                u1 = (float)e / 16.0f - 0.008f;
                for (j = 0; j < 3u; j++)
                    cy_arc(cx, cy, rr + 1.2f * (float)j, u, u1, 0.6f, (j == 1u ? AL(a) : AC(0.55f * a)) * (0.5f + 0.5f * lit));
                g_disc(cx + (rr + 1.2f) * sin_turns(u), cy - (rr + 1.2f) * cos_turns(u), 1.2f, AL(a));
                if (lit > 0.5f)
                    g_glow(cx + (rr + 1.2f) * sin_turns(u), cy - (rr + 1.2f) * cos_turns(u), 8.0f, AL(0.6f * a));
            }
        }
    }
    if (song.playing) {                                    /* the hand */
        g_layer(HL_N);
        g_beam(cx, cy, cx + 86.0f * sin_turns(hand), cy - 86.0f * cos_turns(hand), 0.6f, 1.2f, 0.05f, 0.5f, 0.6f);
    }
    {                                                      /* the core: its level, the kick's flash */
        float lv = 0.0f;
        for (k = 0; k < NTRK; k++)
            lv = lv > T[k].lv * T[k].a ? lv : T[k].lv * T[k].a;
        g_layer(HLY(LY_GROUND));
        g_glow(cx, cy, 9.0f + 6.0f * core, AL(0.15f + 0.25f * sat(lv * 6.0f) + 0.3f * core));
        g_layer(HL_N);
        g_disc(cx, cy, 1.6f, 0.8f);
    }
    (void)now; (void)beat;
}

/* ----------------------------------------------------------------- SCORE --- */
/* The last two bars flowing left as four ribbons of fine parallel lines, one per track: a note lifts its ribbon in a
 * smooth swell (higher for higher notes, as long as it lasts), a drum hit a sharp crest; the newest at the right edge */
static void hw_score(uint32_t now, const hw_t *T, float beat)
{
    const float x0 = 6.0f, x1 = 234.0f, span = beat * 8.0f;   /* two bars across */
    float xy[2 * 80];
    uint32_t k, i, j;
    g_mode(G_MAX);
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        const hw_ev_t *ev;
        float base = HW_Y0 + 40.0f + 38.0f * (float)k, lift[80], a = r->a;
        if (r->kind == 0xFF)
            continue;
        for (i = 0; i < 80u; i++)
            lift[i] = 0.0f;
        HW_EACH(ev, k, (uint32_t)span) {
            float age = (float)(now - ev->w), cxp = 1.0f - age / span, h = r->kind == HK_DRUM ? (ev->lane < 2u ? 16.0f : 8.0f)
                                                                       : 6.0f + 18.0f * hw_pos(ev->m),
                  wd = r->kind == HK_DRUM ? 0.012f : 0.05f;
            for (i = 0; i < 80u; i++) {
                float q = ((float)i / 79.0f - cxp) / wd;
                if (q * q < 9.0f)
                    lift[i] += h * (r->kind == HK_DRUM ? (q < 0.0f ? 1.0f + q / 3.0f : 1.0f / (1.0f + q * q)) : 1.0f / (1.0f + q * q * 0.5f));
            }
        }
        g_layer(HLY(r->ly));
        for (j = 0; j < 5u; j++) {                         /* the ribbon: five fine lines, the swells spreading them */
            for (i = 0; i < 80u; i++) {
                xy[2 * i] = x0 + (x1 - x0) * (float)i / 79.0f;
                xy[2 * i + 1] = base - lift[i] * (1.0f - 0.16f * (float)j) + 2.2f * (float)j;
            }
            g_poly(xy, 80, 0, j == 0u ? 1.0f : 0.6f, (j == 0u ? AL(a) : AC(a * (0.5f - 0.08f * (float)j))));
        }
    }
}

#endif

/* ======================================================================================================================
 * (Dec 16, round 3: the user's reference images) RANGE (23), HALO (24), IRIS (25), DUST (26), VEIL (27): prototypes.
 * The first four read the mix's spectrum (sp_update: a 256-point FFT of the mix's mid, fx.c ow_lr, into 48 bands on a
 * log scale, 0..1, once a frame, ~0.3 % of the device: measured Dec 16), with the last SP_ROWS frames kept. Colour
 * follows frequency: the bass amber, the low mids bone, the mids green, the highs blue, the top violet */
#define SP_N 256
#define SP_B 48
#define SP_ROWS 24
static struct {
    float re[SP_N], im[SP_N], tc[SP_N / 2], ts[SP_N / 2], band[SP_B], top;
    uint8_t hist[SP_ROWS][SP_B], head, ready;
    uint32_t frame;
} sp __attribute__((section(".pool")));
/* (Dec 16, later, the user: the colours "don't match the sound being played") a band's colour: the family of the track
 * that usually sounds there, from the tracks playing, low to high (BASS, PAD, KEYS, TEXTURE, LEAD, DRUMS on top); no
 * track sounding: the old fixed bands. sp_order, once a frame */
static uint8_t sp_fam[LY_N], sp_nfam;
static void sp_order(void)
{
    static const uint8_t REG[LY_N] = {LY_UNDER, LY_ATMO, LY_KEYS, LY_STORM, LY_SKY, LY_GROUND};
    uint32_t r, k, have = 0;
    for (k = 0; k < NTRK; k++)
        if (!((ow_quiet >> k) & 1u))
            have |= 1u << ow_layer(ow_trk_cat(&trk[k]));
    sp_nfam = 0;
    for (r = 0; r < LY_N; r++)
        if ((have >> REG[r]) & 1u)
            sp_fam[sp_nfam++] = REG[r];
}
static uint32_t sp_layer(uint32_t b)
{
    float u;
    uint32_t i;
    if (!sp_nfam)
        return b < 9u ? LY_UNDER : b < 16u ? LY_GROUND : b < 28u ? LY_ATMO : b < 40u ? LY_SKY : LY_STORM;
    u = (float)(b < SP_B ? b : SP_B - 1u) / (float)SP_B;
    i = (uint32_t)(u * (0.6f + 0.4f * u) * (float)sp_nfam);   /* (the low end a little wider: the bass's) */
    return sp_fam[i < sp_nfam ? i : sp_nfam - 1u];
}
static float sp_lg2(float x)                               /* log2, cheap (the float's own exponent and mantissa) */
{
    union { float f; uint32_t i; } u;
    u.f = x;
    return (float)((int32_t)(u.i >> 23) - 127) + (float)(u.i & 0x7FFFFFu) / 8388608.0f;
}
static void sp_update(void)
{
    uint32_t i, s, k, j, w = ow_lr.w;
    if (sp.frame == hw.frame)                              /* (once a frame, whichever world asks) */
        return;
    sp.frame = hw.frame;
    sp_order();
    if (!sp.ready) {
        for (i = 0; i < SP_N / 2; i++) {
            sp.tc[i] = cos_turns(-(float)i / (float)SP_N);
            sp.ts[i] = sin_turns(-(float)i / (float)SP_N);
        }
        sp.top = 1.0f;
        sp.ready = 1;
    }
    for (i = 0; i < SP_N; i++) {                           /* the newest 256 (every other sample: 22 kHz), windowed, bit-reversed */
        uint32_t x = i, y = 0, q;
        float win = 0.5f - 0.5f * cos_turns((float)i / (float)SP_N);
        for (q = 0; q < 8u; q++) {
            y = (y << 1) | (x & 1u);
            x >>= 1;
        }
        q = (w - SP_N + i) & 255u;
        sp.re[y] = ((float)ow_lr.l[q] + (float)ow_lr.r[q]) * win;
        sp.im[y] = 0.0f;
    }
    for (s = 2; s <= SP_N; s <<= 1) {
        uint32_t h = s >> 1, st = SP_N / s;
        for (k = 0; k < SP_N; k += s)
            for (j = 0; j < h; j++) {
                float c = sp.tc[j * st], sn = sp.ts[j * st], a = sp.re[k + j + h], b = sp.im[k + j + h],
                      tr = a * c - b * sn, ti = a * sn + b * c;
                sp.re[k + j + h] = sp.re[k + j] - tr;
                sp.im[k + j + h] = sp.im[k + j] - ti;
                sp.re[k + j] += tr;
                sp.im[k + j] += ti;
            }
    }
    {
        float e[SP_B], mx = 1e-6f;
        for (i = 0; i < SP_B; i++)
            e[i] = 0.0f;
        for (i = 1; i < SP_N / 2; i++) {                   /* the bins into 48 bands, log spaced (bin 1 .. 127) */
            uint32_t b = (uint32_t)(sp_lg2((float)i) * 6.86f);
            e[b < SP_B ? b : SP_B - 1u] += sp.re[i] * sp.re[i] + sp.im[i] * sp.im[i];
        }
        for (i = 1; i < SP_B; i++)                         /* (the lowest bands share bins: filled from their neighbours) */
            if (e[i] == 0.0f)
                e[i] = e[i - 1u] * 0.8f;
        for (i = 0; i < SP_B; i++) {
            e[i] = sp_lg2(e[i] + 1.0f) + 0.22f * (float)i;   /* (a tilt, ~+4.5 dB an octave: music's energy falls with
                                                          * frequency; tilted, the highs show as well as the bass) */
            mx = e[i] > mx ? e[i] : mx;
        }
        sp.top += ((mx > sp.top ? mx : sp.top * 0.995f) - sp.top) * 0.2f;   /* the scale follows the loudest, slowly */
        sp.head = (uint8_t)((sp.head + 1u) % SP_ROWS);
        for (i = 0; i < SP_B; i++) {
            float v = sat((e[i] - (sp.top - 14.0f)) / 14.0f);   /* the top 14 "octaves" of power (~42 dB) */
            v = v * v;
            sp.band[i] += (v - sp.band[i]) * (v > sp.band[i] ? 0.7f : 0.35f);
            sp.hist[sp.head][i] = (uint8_t)(sp.band[i] * 255.0f);
        }
    }
}
static float sp_at(uint32_t row, float x)                  /* row (0 the newest) at x 0..1 across the bands, smooth */
{
    const uint8_t *h = sp.hist[(sp.head + SP_ROWS - row % SP_ROWS) % SP_ROWS];
    float f = x * (float)(SP_B - 1), t;
    uint32_t i = (uint32_t)f;
    if (i >= SP_B - 1u)
        return (float)h[SP_B - 1] / 255.0f;
    t = f - (float)i;
    return ((float)h[i] * (1.0f - t) + (float)h[i + 1u] * t) / 255.0f;
}

#if OW_PROTO_WORLDS   /* (Dec 16: a prototype the user passed on; kept, not built) */
/* ----------------------------------------------------------------- RANGE --- */
/* (reference: a neon wireframe floor with peaks rising from it) The last two seconds of the spectrum as a landscape:
 * each frame a line across a perspective floor, born at the horizon and coming toward you, its peaks the bands that
 * sound, each stretch in its frequency's colour; a fine mesh under it */
#define RG_ROWS 16
#define RG_PTS 40
static void hw_range(uint32_t now, const hw_t *T, float beat)
{
    const float hz = HW_Y0 + 34.0f, vx = 120.0f, fl = HW_Y1 - 14.0f - hz;
    uint32_t r, i;
    (void)now; (void)T; (void)beat;
    sp_update();
    g_mode(G_MAX);
    g_layer(HLY(LY_STORM));
    g_rect(0.0f, hz, 240.0f, 1.0f, AC(0.35f));
    for (r = RG_ROWS; r-- > 0u;) {                         /* back (oldest) to front (newest) */
        float z = 1.0f + 0.32f * (float)r, y0 = hz + fl / z, fade = 1.0f - (float)r / (float)RG_ROWS, px = 0.0f, py = 0.0f;
        for (i = 0; i < (uint32_t)RG_PTS; i++) {
            float x = (float)i / (float)(RG_PTS - 1), v = sp_at(r * (SP_ROWS / RG_ROWS), x), sx = vx + (x - 0.5f) * 210.0f / z,
                  sy = y0 - v * 95.0f / z;
            if (i) {
                g_layer(HLY(sp_layer((uint32_t)(x * (float)(SP_B - 1)))));
                g_line(px, py, sx, sy, r == 0u ? 1.2f : 0.7f, (0.12f + 0.88f * v) * (0.25f + 0.75f * fade) * (r == 0u ? AL(1.0f) : AC(1.0f)));
                if (r == 0u && v > 0.55f)
                    g_glow(sx, sy, 6.0f, AL(0.35f * v));
            }
            px = sx;
            py = sy;
        }
    }
    g_layer(HL_N);
    for (i = 0; i <= 16u; i++) {                           /* the mesh's long lines, into the distance */
        float x = (float)i / 16.0f - 0.5f;
        g_line(vx + x * 210.0f, hz + fl, vx + x * 210.0f / (1.0f + 0.32f * (float)(RG_ROWS - 1)), hz + fl / (1.0f + 0.32f * (float)(RG_ROWS - 1)), 0.5f, 0.07f);
    }
}

#endif

/* ------------------------------------------------------------------ HALO --- */
/* (Dec 16 v2, the user's reference: flat rings on a disc, clean and defined, an open middle, tall smooth waves rising
 * from the outer rings) A disc of concentric rings seen at an angle, white with every third one glowing violet. The
 * inner rings lie flat round an open middle; the outer ones rise in smooth hills, the newest spectrum on the outermost
 * ring and each older one a ring further in, lower, so the sound of the last second stands as a curved wall */
#define HA_RINGS 15
#define HA_FLAT 6
#define HA_PTS 64
static float ha_smooth(uint32_t row, float m)              /* the spectrum at m, smoothed into hills (5 taps) */
{
    float v = 0.0f, w = 0.0f;
    int d;
    for (d = -2; d <= 2; d++) {
        float x = m + (float)d * 0.045f, k = (float)(3 - (d < 0 ? -d : d));
        if (x < 0.0f) x = -x;
        if (x > 1.0f) x = 2.0f - x;
        v += sp_at(row, x) * k;
        w += k;
    }
    return v / w;
}
static void hw_halo(uint32_t now, const hw_t *T, float beat)
{
    const float cx = 120.0f, cy = HW_Y0 + 120.0f;          /* (Dec 16 v3, the user: "cut off at the bottom": the near
                                                          * rings inside the world now) */
    uint32_t r, i;
    (void)T; (void)beat;
    sp_update();
    g_mode(G_MAX);
    for (r = HA_RINGS; r-- > 0u;) {                        /* the outer (tallest) first, the flat middle last */
        float rx = 7.0f + 6.6f * (float)r, ry = rx * 0.34f, spin = (float)now / 30000.0f, px = 0.0f, py = 0.0f, a;
        uint32_t row = r >= HA_FLAT ? (HA_RINGS - 1u - r) * 2u : 0u;
        float hgt = r >= HA_FLAT ? 86.0f * (float)(r - HA_FLAT + 1u) / (float)(HA_RINGS - HA_FLAT) : 0.0f;
        int accent = r % 3u == 1u;
        a = r >= HA_FLAT ? 0.35f + 0.45f * (float)(HA_RINGS - r) / (float)(HA_RINGS - HA_FLAT) : 0.45f;
        for (i = 0; i <= (uint32_t)HA_PTS; i++) {          /* (Dec 16 v3, the user: "all whitish purple": each stretch in
                                                          * its frequency's colour, as IRIS; the flat middle white) */
            float u = (float)i / (float)HA_PTS, m = u < 0.5f ? u * 2.0f : 2.0f - u * 2.0f,
                  v = hgt > 0.0f ? sat((ha_smooth(row, m) - 0.18f) * 1.7f) : 0.0f, back = 0.55f + 0.45f * cos_turns(u + spin),
                  sx = cx + rx * sin_turns(u + spin), sy = cy - ry * cos_turns(u + spin) - v * hgt * back;
            if (i) {
                if (hgt > 0.0f) {
                    g_layer(HLY(sp_layer((uint32_t)(m * (float)(SP_B - 1)))));
                    /* (Dec 16, the user: "a haze around the rings, a little much": the accent's wide glow line gone) */
                    g_line(px, py, sx, sy, accent ? 1.1f : 0.7f, (accent ? AL(1.0f) : AC(1.0f)) * a * (0.45f + 0.55f * v));
                } else {
                    g_layer(accent ? HLY(LY_STORM) : HL_N);
                    g_line(px, py, sx, sy, accent ? 1.0f : 0.6f, accent ? AL(0.8f * a) : 0.7f * a);
                }
            }
            px = sx;
            py = sy;
        }
    }
    {                                                      /* the open middle: a faint glow down the funnel */
        float lo = sp_at(0, 0.05f);
        g_layer(HLY(LY_STORM));
        g_glow(cx, cy, 10.0f, AL(0.06f + 0.14f * lo));
    }
}

/* ------------------------------------------------------------------ IRIS --- */
/* (reference: a radial spectrum burst round a glowing core, dot-matrix fields) Fine bars radiating from a ring, the
 * bands around it (mirrored left and right, the bass at the bottom), outward as loud as they are and a shorter echo
 * inward; the core blooms with the low end; dot fields in the corners light with the level */
static void hw_iris(uint32_t now, const hw_t *T, float beat)
{
    const float cx = 120.0f, cy = HW_Y0 + 85.0f, r0 = 30.0f;
    uint32_t i, k;
    float lvl = 0.0f, lo;
    (void)beat;
    sp_update();
    for (k = 0; k < NTRK; k++)
        lvl = lvl > T[k].lv * T[k].a ? lvl : T[k].lv * T[k].a;
    lvl = sat(lvl * 6.0f);
    g_mode(G_MAX);
    for (i = 0; i < 96u; i++) {                            /* 96 spokes: the 48 bands, mirrored */
        float u = (float)i / 96.0f, m = u < 0.5f ? u * 2.0f : 2.0f - u * 2.0f, v = sp_at(0, m), v2 = sp_at(3, m),
              ang = 0.5f + u, s = sin_turns(ang), c = cos_turns(ang);
        g_layer(HLY(sp_layer((uint32_t)(m * (float)(SP_B - 1)))));
        g_line(cx + r0 * s, cy - r0 * c, cx + (r0 + 3.0f + v * 52.0f) * s, cy - (r0 + 3.0f + v * 52.0f) * c, 0.9f, AL(0.25f + 0.75f * v));
        g_line(cx + (r0 + 3.0f + v2 * 52.0f) * s, cy - (r0 + 3.0f + v2 * 52.0f) * c, cx + (r0 + 4.5f + v2 * 52.0f) * s,
               cy - (r0 + 4.5f + v2 * 52.0f) * c, 0.8f, AC(0.4f * v2));   /* (a fading tip: where it was) */
        g_line(cx + (r0 - 2.0f) * s, cy - (r0 - 2.0f) * c, cx + (r0 - 2.0f - v * 14.0f) * s, cy - (r0 - 2.0f - v * 14.0f) * c, 0.7f, AC(0.5f * v));
    }
    lo = sp_at(0, 0.06f);
    g_layer(HLY(LY_STORM));
    g_glow(cx, cy, 10.0f + 12.0f * lo, AL(0.2f + 0.6f * lo));
    g_layer(HL_N);
    g_disc(cx, cy, 1.8f + 1.5f * lo, 0.9f);
    for (k = 0; k < 4u; k++) {                             /* the corners' dot fields */
        float bx = k & 1u ? 196.0f : 8.0f, by = k & 2u ? HW_Y1 - 40.0f : HW_Y0 + 6.0f;
        uint32_t x, y;
        g_layer(HLY(k < 2u ? LY_SKY : LY_STORM));
        for (y = 0; y < 6u; y++)
            for (x = 0; x < 6u; x++) {
                float on = hw_rnd((float)(x * 7u + y * 13u + k * 101u) + (float)(now / 180u) * 0.37f);
                g_rect(bx + (float)x * 6.0f, by + (float)y * 6.0f, 2.0f, 2.0f, AC((on < lvl * 0.7f ? 0.8f : 0.08f)));
            }
    }
}

#if OW_PROTO_WORLDS   /* (Dec 16, later: DUST out, the user: "isn't great"; kept for reference) */
/* ------------------------------------------------------------------ DUST --- */
/* (reference: halftone stipple) The spectrum in dots only: each band a column of fine dots rising from a gently
 * curving line, as many and as high as it is loud, thinning toward the top; bone and white, the low end warmer */
static void hw_dust(uint32_t now, const hw_t *T, float beat)
{
    const float x0 = 8.0f, x1 = 232.0f;
    uint32_t b, j;
    (void)T; (void)beat;
    sp_update();
    g_mode(G_MAX);
    for (b = 0; b < 112u; b++) {                           /* 112 columns across, the bands between */
        float x = (float)b / 111.0f, v = (sp_at(0, x) * 0.6f + sp_at(1, x) * 0.25f + sp_at(2, x) * 0.15f), sx = x0 + (x1 - x0) * x,
              base = HW_Y1 - 26.0f - 10.0f * sin_turns(x * 0.5f), h = v * 120.0f;
        uint32_t n = (uint32_t)(4.0f + v * 34.0f);
        g_layer(HLY(sp_layer((uint32_t)(x * (float)(SP_B - 1)))));   /* (Dec 16 v2, the user: "only orange and
                                                          * white": the full frequency palette, as IRIS) */
        for (j = 0; j < n; j++) {
            float q = hw_rnd((float)(b * 41u + j * 7u) + (float)(now / 120u) * 0.013f), yy = base - h * q * q,
                  jx = (hw_rnd((float)(b * 13u + j * 29u)) - 0.5f) * 1.6f;
            g_rect(sx + jx, yy, 1.0f, 1.0f, AL(0.35f + 0.65f * (1.0f - q)));
        }
        g_rect(sx, base + 2.0f, 1.0f, 1.0f, AC(0.25f));   /* the baseline, dotted */
    }
}
#endif

#if OW_PROTO_WORLDS   /* (Dec 16: its depth went into ETHER instead) */
/* ------------------------------------------------------------------ VEIL --- */
/* (reference: sheets of fine lines twisting in depth) Each track's waveform as a ribbon of fine lines: the newest in
 * front, each older one set back and up a little, so the shape turns in depth as the sound changes; the four ribbons
 * in their colours, close together so they pass through each other */
#define VE_LINES 9
#define VE_PTS 56
static int8_t ve_hist[NTRK][VE_LINES][VE_PTS] __attribute__((section(".pool")));
static uint8_t ve_head;
static void hw_veil(uint32_t now, const hw_t *T, float beat)
{
    float pts[VE_PTS], xy[2 * VE_PTS];
    uint32_t k, j, i;
    (void)now; (void)beat;
    ve_head = (uint8_t)((ve_head + 1u) % VE_LINES);
    for (k = 0; k < NTRK; k++) {
        float amp = T[k].kind == 0xFF ? 0.0f : sat(T[k].lv * 6.0f + 0.05f) * (T[k].kind == HK_DRUM ? 0.35f : 1.0f);
        hw_wave(k, pts, VE_PTS, T[k].kind == HK_DRUM ? 240 : 120);
        for (i = 0; i < (uint32_t)VE_PTS; i++)
            ve_hist[k][ve_head][i] = (int8_t)clamp((int32_t)(pts[i] * amp * 120.0f), -127, 127);
    }
    g_mode(G_MAX);
    for (k = 0; k < NTRK; k++) {
        const hw_t *r = &T[k];
        float cy = HW_Y0 + 52.0f + 26.0f * (float)k;
        if (r->kind == 0xFF)
            continue;
        g_layer(HLY(r->ly));
        for (j = VE_LINES; j-- > 0u;) {                    /* the oldest (furthest back) first */
            const int8_t *h = ve_hist[k][(ve_head + VE_LINES - j) % VE_LINES];
            float dx = 3.2f * (float)j, dy = -2.6f * (float)j, a = r->a * (j == 0u ? 1.0f : 0.55f * (1.0f - (float)j / (float)VE_LINES));
            for (i = 0; i < (uint32_t)VE_PTS; i++) {
                float x = (float)i / (float)(VE_PTS - 1), taper = sin_turns(x * 0.5f);
                xy[2 * i] = 14.0f + 200.0f * x + dx;
                xy[2 * i + 1] = cy + dy - (float)h[i] / 127.0f * 34.0f * taper;
            }
            g_poly(xy, VE_PTS, 0, j == 0u ? 1.1f : 0.6f, j == 0u ? AL(a) : AC(a));
        }
    }
}
#endif
