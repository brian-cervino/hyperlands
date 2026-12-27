/* SPDX-License-Identifier: GPL-3.0-only */
/* A stand-in FM-1 for the editor page's test and for its list of controls (Hyperlands, Dec 22): the emulator with the
 * library's calls (web/lab/lab.c) plus the firmware's own editor link (firmware/src/editor.c), so the page's messages
 * go through the code the FM-1 runs. Nothing of the firmware changes for this file.
 *   -DSIM_LAYOUT: a program that prints the page's data (controls, value texts, sounds) as JSON -> web/make_site.py
 *   else: WebAssembly for web/test_editor.mjs and the page's preview (sim_send, sim_recv) */
#include "../lab/lab.c"

static uint8_t sim_in[4096];
static uint32_t sim_in_n;
static uint8_t sim_out[65536];
static uint32_t sim_out_n;
static int ota_frame_get(const uint8_t **p, uint32_t *n) { *p = sim_in; *n = sim_in_n; return sim_in_n != 0u; }
static void ota_frame_done(void) { sim_in_n = 0; }
static void ota_wire_send(const uint8_t *p, uint32_t n)
{
    if (sim_out_n + n <= sizeof sim_out) {
        memcpy(sim_out + sim_out_n, p, n);
        sim_out_n += n;
    }
}
static void sim_feed(void)                       /* the transport stops at the next audio block on the device */
{
    fm1_ms++;
    if (transport_req == 2u) {
        seq_stop();
        transport_req = 0;
    }
}
static void audio_silence(void) {}
static void fl_inval(uint32_t off, uint32_t n) { (void)off; (void)n; }
static int fl_erase4k(uint32_t off, uint32_t *took) { *took = 0; return st_erase(off); }
static int fl_write(uint32_t off, const void *p, uint32_t n) { return st_prog(off, p, n); }
#ifndef SXQ
#define SXQ 64u
static uint32_t so_w, so_r;                      /* (the cable never fills up) */
#endif
#define fm1_wdt_feed() sim_feed()
#define section(x) unused                        /* (the chip's memory areas) */
#include "../../firmware/src/editor.c"
#undef section
#undef fm1_wdt_feed

EXPORT uint8_t *sim_buf(void) { return sim_in; }
EXPORT uint8_t *sim_reply(void) { return sim_out; }
/* the bytes between F0 and F7 are in sim_buf; -> the bytes waiting in sim_reply (whole messages, one after another) */
EXPORT uint32_t sim_send(uint32_t n)
{
    sim_in_n = n < sizeof sim_in ? n : 0u;
    usb.config = 1;                              /* (plugged in) */
    ed_service();
    return sim_out_n;
}
EXPORT uint32_t sim_poll(void) { ed_service(); return sim_out_n; }   /* what the FM-1 says by itself */
EXPORT int32_t sim_save_song(uint32_t slot) { return song_save_as(slot, "TEST SONG"); }
EXPORT void sim_clear(void) { sim_out_n = 0; }

#ifdef SIM_LAYOUT
#include <stdio.h>
/* every value of a control as the FM-1 writes it; the same lists shared */
#define TX_MAX 700
static char *tx[TX_MAX];
static int tx_n;
static int texts(uint32_t id)
{
    static char b[16384];
    const lab_x_t *x = lab_x(TSEL->eng_req % NENGINES, id);
    const param_desc_t *d = track_desc(TSEL, id);
    int32_t v, lo = x ? x->min : id == P_SGAIN ? -24 : d->min, hi = x ? x->max : id == P_SGAIN ? 9 : d->max;
    uint32_t n = 0;
    int i;
    for (v = lo; v <= hi; v++) {
        lab_n = 0;
        if (x || id == P_SGAIN) {
            lab_s("\"");
            lab_i(x && x->inv ? 127 - v : v);
            lab_s("\"");
        } else
            lab_val(id, v);
        n += (uint32_t)snprintf(b + n, sizeof b - n, "%s%s", n ? "," : "", lab_buf);
    }
    for (i = 0; i < tx_n; i++)
        if (!strcmp(tx[i], b))
            return i;
    tx[tx_n] = strdup(b);
    return tx_n++;
}
/* the sound loaded: {"s": its controls, "tx": {id: its value texts}} */
static char *layout_of(void)
{
    static char s[sizeof lab_buf], o[sizeof lab_buf + 4096], *p;
    uint32_t i, k, n;
    lab_sound();
    strcpy(s, lab_buf);
    /* (the sound's own values are not the layout's: "v" and "txt" out, "preset" out) */
    for (p = s, n = 0; *p;) {
        if (!strncmp(p, ",\"v\":", 5)) {
            for (p += 5; *p && *p != '}'; p++)
                if (*p == '"' && !strncmp(p, "\"txt\":\"", 7)) {
                    for (p += 7; *p != '"' || p[-1] == '\\'; p++)
                        ;
                }
            continue;
        }
        if (!strncmp(p, ",\"preset\":", 10)) {
            for (p += 10; *p && *p != ','; p++)
                ;
            continue;
        }
        o[n++] = *p++;
    }
    o[n] = 0;
    strcpy(s, o);
    n = (uint32_t)sprintf(o, "{\"s\":%s,\"tx\":{", s);
    for (i = 0, k = 0; i < P_COUNT; i++) {
        char f[16];
        snprintf(f, sizeof f, "\"i\":%u,", (unsigned)i);
        if (strstr(s, f))
            n += (uint32_t)sprintf(o + n, "%s\"%u\":%d", k++ ? "," : "", (unsigned)i, texts(i));
    }
    sprintf(o + n, "}}");
    return o;
}
int main(void)
{
    uint32_t e, q, i, k;
    int any = 0;
    web_nor_erase();
    web_boot();
    for (i = 0; i < 700u; i++)
        web_ms();
    lab_init();
    /* each engine: its layouts, and which one each value of its first parameter (MONO's TYPE names its knobs) gets */
    printf("{\"engines\":{");
    for (e = 0; e < NENGINES; e++) {
        static char *lay[64];
        static int of[256];
        int nl = 0, clash = 0;
        for (i = 0; i < 256u; i++)
            of[i] = -1;
        for (q = 0; q < OW_NLIST + OW_KITS; q++) {
            char *o;
            int j, v;
            if (q < OW_NLIST) {
                if (OW_LIST[q][1] != e)
                    continue;
                lab_load_q(q);
            } else {
                if (e != ENGI_DRUM)
                    continue;
                song.sel = 0;
                select_engine(ENGI_DRUM);
                apply_preset(OW_KIT[q - OW_NLIST]);
            }
            o = layout_of();
            for (j = 0; j < nl && strcmp(lay[j], o); j++)
                ;
            if (j == nl)
                lay[nl++] = strdup(o);
            v = TSEL->p[P_E0] & 255;
            if (of[v] >= 0 && of[v] != j)
                clash++;
            of[v] = j;
        }
        if (!nl)
            continue;
        if (clash)
            fprintf(stderr, "engine %s: %d layouts not told apart by its first parameter\n", ENGINES[e]->name, clash);
        printf("%s\"%u\":{\"name\":\"%s\",\"lay\":[", any++ ? "," : "", (unsigned)e, ENGINES[e]->name);
        for (i = 0; i < (uint32_t)nl; i++)
            printf("%s%s", i ? "," : "", lay[i]);
        printf("],\"of\":{");
        for (i = 0, k = 0; i < 256u && nl > 1; i++)
            if (of[i] > 0)
                printf("%s\"%u\":%d", k++ ? "," : "", (unsigned)i, of[i]);
        printf("}}");
    }
    printf("},\"texts\":[");
    for (i = 0; i < (uint32_t)tx_n; i++)
        printf("%s[%s]", i ? "," : "", tx[i]);
    lab_library();
    printf("],\"library\":%s,\"slots\":[", lab_buf);
    for (q = 0; q < OW_NLIST; q++)
        printf("%s[%u,%u]", q ? "," : "", OW_LIST[q][1], OW_LIST[q][2]);
    printf("],\"drum\":%u,\"fm6\":%u,\"kits\":[", (unsigned)ENGI_DRUM, (unsigned)ENGI_FM6);
    for (q = 0; q < OW_KITS; q++)
        printf("%s[%u,\"%s\"]", q ? "," : "", OW_KIT[q], ENGINES[ENGI_DRUM]->presets[OW_KIT[q]].name);
    printf("],\"count\":%u,\"engines_n\":%u,\"kept\":[", (unsigned)P_COUNT, (unsigned)NENGINES);
    for (i = 0, k = 0; i < P_COUNT; i++)
        if (param_kept(i))
            printf("%s%u", k++ ? "," : "", (unsigned)i);
    printf("],\"layers\":[");                       /* each sound bank's colour (0 KITS, 1.. the library's): ow_layer */
    for (i = 0; i <= OW_NCAT; i++)
        printf("%s%u", i ? "," : "", (unsigned)ow_layer(i));
    printf("],\"lanes\":[");
    for (i = 0; i < 8u; i++)
        printf("%s\"%s\"", i ? "," : "", param_desc_of(ENGI_DRUM, P_LN0 + i)->label);
    printf("],\"wheel\":[%u,%u,%u,%u,%u],\"depths\":[%u,%u,%u,%u,%u]", (unsigned)P_M4SRC, MS_MODW, (unsigned)P_M4DST, MD_DEPTH,
           (unsigned)P_M4AMT, (unsigned)P_LD_PIT, (unsigned)P_LD_SHP, (unsigned)P_LD_FLT, (unsigned)P_LD_AMP, (unsigned)P_M2AMT);
    printf(",\"lane0\":%u,\"e0\":%u,\"ranges\":[", (unsigned)P_LN0, (unsigned)P_E0);
    for (i = 0; i < P_E0; i++)
        printf("%s[%d,%d]", i ? "," : "", TP[i].min, TP[i].max);
    printf("]}\n");
    return 0;
}
#endif
