/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands Sound Lab (Dec 21): the browser emulator (web/emu/felucca_web.c, the whole firmware) plus calls to shape
 * the built-in library by ear: load a library sound onto track 1, describe every setting of it (grouped as the FM-1's
 * pages show them, then the ones no page reaches), and set any of them while it plays. The page sends what was changed
 * back, and tools/library.py takes it into the next firmware. Nothing of the firmware changes for this file.
 *   web/lab/build.sh  ->  build/lab/{index.html, worklet.js, lab.wasm} */
#include "../emu/felucca_web.c"

static char lab_buf[24576];
static uint32_t lab_n;
EXPORT char *lab_text(void) { return lab_buf; }

static void lab_s(const char *s)
{
    while (*s && lab_n + 1u < sizeof lab_buf)
        lab_buf[lab_n++] = *s++;
    lab_buf[lab_n] = 0;
}
static void lab_q(const char *s)                 /* a JSON string */
{
    char c[2] = {0, 0};
    lab_s("\"");
    for (; *s; s++) {
        if (*s == '"' || *s == '\\')
            lab_s("\\");
        c[0] = (*s >= 32 && *s < 127) ? *s : '?';
        lab_s(c);
    }
    lab_s("\"");
}
static void lab_i(int32_t v)
{
    char t[16];
    fmt_int(t, v);
    lab_s(t);
}

/* ------------------------------------------------ the settings no page shows --- */
/* an engine's own values kept in the common parameters' slots (core.h: the engines borrow P_FM*_ and others): the
 * generic descriptions there are FM6's, so these get their real names and ranges. inv: stored as 127 - the value */
typedef struct { uint8_t eng, id; const char *lb; int16_t min, max; uint8_t inv; } lab_x_t;
static const lab_x_t LAB_X[] = {
    {ENGI_P600, P6_APW, "PULSE WIDTH A", 0, 127, 0}, {ENGI_P600, P6_BPW, "PULSE WIDTH B", 0, 127, 0},
    {ENGI_P600, P6_BFIN, "B FINE", 0, 127, 0}, {ENGI_P600, P6_PMENV, "POLY-MOD ENV", 0, 127, 0},
    {ENGI_P600, P6_PMB, "POLY-MOD OSC B", 0, 127, 0}, {ENGI_P600, P6_PMDST, "POLY-MOD DEST", 0, 3, 0},
    {ENGI_P600, P6_VINT, "VINTAGE", 0, 127, 0}, {ENGI_P600, P6_HPF, "HIGH-PASS", 0, 127, 0},
    {ENGI_P600, P6_SUB, "SUB LEVEL", 0, 127, 1}, {ENGI_P600, P6_NOIS, "NOISE", 0, 127, 0},
    {ENGI_P600, P6_L2RATE, "LFO B RATE", 0, 127, 0}, {ENGI_P600, P6_L2AMT, "LFO B DEPTH", 0, 127, 1},
    {ENGI_P600, P6_L2DST, "LFO B DEST", 0, 5, 0},
    {ENGI_JP, JP_FINE, "FINE 2", -50, 50, 0}, {ENGI_JP, JP_KEY, "KEY TRACK", -64, 63, 0},
    {ENGI_JP, JP_LVL, "OSC 1 LEVEL", 0, 127, 1}, {ENGI_JP, JP_O2W, "OSC 2 SHAPE", 0, 127, 0},
    {ENGI_JP, JP_SHIFT, "OSC SHIFT", -2, 2, 0}, {ENGI_JP, JP_PGAIN, "PATCH GAIN", 0, 2, 0},
    {ENGI_JP, JP_BASS, "TONE BASS", -64, 63, 0}, {ENGI_JP, JP_TREB, "TONE TREBLE", -64, 63, 0},
};
/* common settings a sound sets that may sit on no page */
static const struct { uint8_t id; const char *lb; } LAB_G[] = {
    {P_DIST, "TRACK DRIVE"}, {P_SGAIN, "LEVEL TRIM (dB)"}, {P_LRATE, "LFO FREE RATE"}, {P_LFADE, "LFO DELAY"},
    {P_LD_SHP, "LFO > SHAPE"}, {P_LD_PIT, "LFO > PITCH"}, {P_LD_FLT, "LFO > FILTER"}, {P_LD_AMP, "LFO > VOLUME"},
    {P_DETUNE, "UNISON DETUNE"}, {P_VOICE, "VOICE MODE"}, {P_M3AMT, "VELOCITY AMOUNT"}, {P_M4AMT, "MOD WHEEL AMOUNT"},
};

static uint8_t lab_vary[NENGINES][P_COUNT];      /* set differently by the engine's library sounds */
static uint8_t lab_ready;

static const lab_x_t *lab_x(uint32_t e, uint32_t id)
{
    uint32_t k;
    for (k = 0; k < sizeof LAB_X / sizeof LAB_X[0]; k++)
        if (LAB_X[k].eng == e && LAB_X[k].id == id)
            return &LAB_X[k];
    return 0;
}

static void lab_load_q(uint32_t q)
{
    song.sel = 0;
    if (TSEL->eng_req != OW_LIST[q][1])
        select_engine(OW_LIST[q][1]);
    apply_preset(OW_LIST[q][2]);
}

/* once: which values each engine's sounds set differently (so a hidden one is worth showing) */
static void lab_init(void)
{
    static int16_t first[NENGINES][P_COUNT];
    static uint8_t seen[NENGINES];
    uint32_t q, i, e;
    if (lab_ready)
        return;
    for (q = 0; q < OW_NLIST; q++) {
        lab_load_q(q);
        e = OW_LIST[q][1] % NENGINES;
        for (i = 0; i < P_COUNT; i++) {
            if (!seen[e])
                first[e][i] = TSEL->p[i];
            else if (TSEL->p[i] != first[e][i])
                lab_vary[e][i] = 1;
        }
        seen[e] = 1;
    }
    lab_ready = 1;
}

/* the library: [[category, name, engine], ...] */
EXPORT uint32_t lab_library(void)
{
    uint32_t q;
    lab_init();
    lab_n = 0;
    lab_s("{\"cats\":[");
    for (q = 0; q < OW_NCAT; q++) {
        if (q) lab_s(",");
        lab_q(OW_CAT[q]);
    }
    lab_s("],\"sounds\":[");
    for (q = 0; q < OW_NLIST; q++) {
        const engine_t *e = ENGINES[OW_LIST[q][1] % NENGINES];
        if (q) lab_s(",");
        lab_s("[");
        lab_i(OW_LIST[q][0]);
        lab_s(",");
        lab_q(e->presets[OW_LIST[q][2]].name);
        lab_s(",");
        lab_q(e->name);
        lab_s("]");
    }
    lab_s("]}");
    return lab_n;
}

static void lab_val(uint32_t id, int32_t v)          /* "txt": the value as the FM-1 shows it */
{
    char val[40];
    const char *unit;
    uint32_t n;
    param_format(track_desc(TSEL, id), v, val, &unit);
    if (*unit) {
        for (n = 0; val[n]; n++)
            ;
        val[n++] = ' ';
        str_cpy(val + n, unit, (uint32_t)(sizeof val - n - 1u));
    }
    lab_q(val);
}

/* (Dec 27) a control that picks from a list ("o": [value, name]) and what an unused slot of the matrix gets with it
 * ("f": [id, value], where it is 0) */
static char lab_more[1024];
static uint32_t lab_opts(const track_t *t, uint32_t first)   /* where the LFO or a note can go; first: skip the LFO's own three */
{
    uint8_t o[OW_MLIST];
    uint32_t i, k = lab_n, n = ow_mlist(t, o, (int)first);
    lab_s(",\"o\":[[0,\"OFF\"]");
    for (i = 0; i < n; i++) {
        if (first && (o[i] == MD_PITCH || o[i] == MD_CUT || o[i] == MD_AMP))
            continue;
        lab_s(",[");
        lab_i(o[i]);
        lab_s(",");
        lab_q(ow_mname(t, o[i]));
        lab_s("]");
    }
    lab_s("]");
    return k;
}
static void lab_fill(uint32_t id, int32_t v, uint32_t id2, int32_t v2)
{
    lab_s(",\"f\":[[");
    lab_i(id); lab_s(","); lab_i(v);
    if (id2) { lab_s("],["); lab_i(id2); lab_s(","); lab_i(v2); }
    lab_s("]]");
}
static void lab_cut(uint32_t k)                      /* what was written since k: lab_more, for the next lab_knob */
{
    str_cpy(lab_more, lab_buf + k, sizeof lab_more);
    lab_n = k;
    lab_buf[k] = 0;
}
static void lab_knob(uint32_t id, const char *lb)
{
    const lab_x_t *x = lab_x(TSEL->eng_req % NENGINES, id);
    const param_desc_t *d = track_desc(TSEL, id);
    int32_t v = TSEL->p[id];
    lab_s("{\"i\":");
    lab_i(id);
    lab_s(",\"l\":");
    lab_q(lb);
    lab_s(",\"min\":");
    lab_i(x ? x->min : id == P_SGAIN ? -24 : d->min);
    lab_s(",\"max\":");
    lab_i(x ? x->max : id == P_SGAIN ? 9 : d->max);
    lab_s(",\"inv\":");
    lab_i(x ? x->inv : 0);
    lab_s(lab_more);
    lab_more[0] = 0;
    lab_s(",\"v\":");
    lab_i(v);
    lab_s(",\"txt\":");
    if (x || id == P_SGAIN) {
        lab_s("\"");
        lab_i(x && x->inv ? 127 - v : v);
        lab_s("\"");
    } else
        lab_val(id, v);
    lab_s("}");
}

/* the selected track's sound: its pages as the FM-1 shows them, then the hidden ones */
static const struct { uint8_t pg, e2; const char *title; } LAB_PAGES[] = {
    {OP_EDIT, 0, 0}, {OP_EDIT, 1, 0}, {OP_FENV, 0, 0}, {OP_AMP, 0, 0}, {OP_ENV, 0, "ENV"}, {OP_FX, 0, "FX"},
    {OP_LFO, 0, "LFO"}, {OP_LFO2, 0, "LFO MOTION"}, {OP_NOTES, 0, "NOTES"},
};
EXPORT uint32_t lab_sound(void)
{
    track_t *t = TSEL;
    uint32_t e = t->eng_req % NENGINES, g, k, id, i, pg0 = op.pg, e20 = op.edit2, any;
    static uint8_t shown[P_COUNT];
    const char *lb;
    memset(shown, 0, sizeof shown);
    shown[P_LEVEL] = shown[P_PAN] = 1;              /* (the track's, not the sound's) */
    lab_n = 0;
    lab_s("{\"eng\":");
    lab_q(ENGINES[e]->name);
    lab_s(",\"preset\":");
    lab_i(t->preset);
    lab_s(",\"groups\":[");
    for (g = 0, any = 0; g < sizeof LAB_PAGES / sizeof LAB_PAGES[0]; g++) {
        uint32_t n = 0;
        const char *title;
        op.pg = LAB_PAGES[g].pg;
        op.edit2 = LAB_PAGES[g].e2;
        if (op.pg == OP_EDIT && op.edit2 && ow_uni(t) < 0 && !ow_edit_has2(t))
            continue;
        if ((op.pg == OP_FENV || op.pg == OP_AMP) && ow_uni(t) < 0 && !ow_edit_deep(t))
            continue;
        title = LAB_PAGES[g].title ? LAB_PAGES[g].title : ow_pg_title(t);
        for (k = 0; k < 4u; k++) {
            lb = "";
            id = ow_pg_id(k, &lb);
            if (id == OP_DEST || id == OP_DEPTH) {     /* LFO: one destination and its depth on the FM-1: all three here */
                static const char *const LD[3] = {"LFO > PITCH", "LFO > FILTER", "LFO > VOLUME"};
                if (id == OP_DEPTH)
                    continue;
                for (i = 0; i < 3u; i++) {
                    shown[OP_LD[i]] = 1;
                    if (i < 2u && !ow_mhas(t, i ? MD_CUT : MD_PITCH))
                        continue;                          /* (a kit; MONO's filter: nothing would move) */
                    lab_s(n++ ? "," : (any++ ? ",{\"t\":" : "{\"t\":"));
                    if (n == 1) { lab_q(title); lab_s(",\"k\":["); }
                    lab_knob(OP_LD[i], LD[i]);
                }
                i = lab_opts(t, 1); lab_fill(P_M2SRC, MS_LFO, 0, 0); lab_cut(i);
                lab_s(","); lab_knob(P_M2DST, "LFO > MORE");
                i = lab_n; lab_fill(P_M2SRC, MS_LFO, P_M2DST, MD_PAN); lab_cut(i);
                lab_s(","); lab_knob(P_M2AMT, "MORE: DEPTH");
                shown[P_M2SRC] = shown[P_M2DST] = shown[P_M2AMT] = 1;
                continue;
            }
            if (op.pg == OP_NOTES) {                       /* (Dec 27) its two routes, side by side */
                static const char *const LB[2][3] = {{"1 FROM", "1 TO", "1 AMOUNT"}, {"2 FROM", "2 TO", "2 AMOUNT"}};
                static const char *const FR[4] = {"VELOCITY", "KEY", "RANDOM", "ENVELOPE"};
                uint32_t r, q;
                if (k)
                    continue;
                for (r = 0; r < 2u; r++) {
                    uint32_t s0 = ow_nr(r), to = ow_mhas(t, MD_CUT) ? MD_CUT : MD_DIST;
                    lab_s(n++ ? "," : (any++ ? ",{\"t\":" : "{\"t\":"));
                    if (n == 1) { lab_q(title); lab_s(",\"k\":["); }
                    i = lab_n;
                    lab_s(",\"o\":[[0,\"OFF\"]");
                    for (q = 0; q < ow_nr_nsrc(t); q++) { lab_s(",["); lab_i(OW_NSRC[q]); lab_s(","); lab_q(FR[q]); lab_s("]"); }
                    lab_s("]"); lab_fill(s0 + 1u, to, 0, 0); lab_cut(i); lab_knob(s0, LB[r][0]);
                    lab_s(",");
                    i = lab_opts(t, 0); lab_fill(s0, MS_VEL, 0, 0); lab_cut(i); lab_knob(s0 + 1u, LB[r][1]);
                    lab_s(",");
                    i = lab_n; lab_fill(s0, MS_VEL, s0 + 1u, to); lab_cut(i); lab_knob(s0 + 2u, LB[r][2]);
                    shown[s0] = shown[s0 + 1u] = shown[s0 + 2u] = 1;
                }
                continue;
            }
            if (id == OP_INS)
                id = P_IMIX, lb = "INSERT MIX";
            if (id >= P_COUNT || shown[id])
                continue;
            lab_s(n++ ? "," : (any++ ? ",{\"t\":" : "{\"t\":"));
            if (n == 1) { lab_q(title); lab_s(",\"k\":["); }
            lab_knob(id, lb);
            shown[id] = 1;
        }
        if (op.pg == OP_FX && !shown[P_ITYPE]) {      /* (the INSERT's type: SEL on the FX page) */
            lab_s(n++ ? "," : (any++ ? ",{\"t\":" : "{\"t\":"));
            if (n == 1) { lab_q(title); lab_s(",\"k\":["); }
            lab_knob(P_ITYPE, "INSERT TYPE");
            shown[P_ITYPE] = 1;
        }
        if (op.pg == OP_FX && !shown[P_SPRD]) {       /* (HOME's WIDTH: the sound's spread) */
            lab_s(n++ ? "," : (any++ ? ",{\"t\":" : "{\"t\":"));
            if (n == 1) { lab_q(title); lab_s(",\"k\":["); }
            lab_knob(P_SPRD, "WIDTH");
            shown[P_SPRD] = 1;
        }
        if (n)
            lab_s("]}");
    }
    op.pg = (uint8_t)pg0;
    op.edit2 = (uint8_t)e20;
    lab_s("],\"hidden\":[");
    for (k = 0, any = 0; k < sizeof LAB_G / sizeof LAB_G[0]; k++) {
        id = LAB_G[k].id;
        if (shown[id] || (!lab_vary[e][id] && id != P_DIST && id != P_SGAIN))
            continue;
        if (any++) lab_s(",");
        lab_knob(id, LAB_G[k].lb);
        shown[id] = 1;
    }
    for (k = 0; k < sizeof LAB_X / sizeof LAB_X[0]; k++) {
        id = LAB_X[k].id;
        if (LAB_X[k].eng != e || shown[id])
            continue;
        if (any++) lab_s(",");
        lab_knob(id, LAB_X[k].lb);
        shown[id] = 1;
    }
    lab_s("]}");
    return lab_n;
}

/* load library sound q onto track 1 (its own settings, as the PRESETS knob loads it) */
EXPORT uint32_t lab_load(uint32_t q)
{
    lab_init();
    if (q >= OW_NLIST)
        return 0;
    lab_load_q(q);
    return lab_sound();
}

/* set a value (as stored: inverted ones already turned back by the page); -> its text */
EXPORT uint32_t lab_set(uint32_t id, int32_t v)
{
    if (id >= P_COUNT)
        return 0;
    TSEL->p[id] = (int16_t)v;
    ui.force = 1;
    lab_n = 0;
    lab_knob(id, "");
    return lab_n;
}
EXPORT int32_t lab_get(uint32_t id) { return id < P_COUNT ? TSEL->p[id] : 0; }
EXPORT uint32_t lab_count(void) { return OW_NLIST; }
