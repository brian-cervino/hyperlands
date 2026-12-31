/* SPDX-License-Identifier: GPL-3.0-only */
/* The SMK-37's lights: the buttons' 18 and the 16 pads' colours, from the picture ui_input.c ui_leds makes (smk_board.h: the
 * ids). A pad shows the key it plays, in the selected track's colour,
 * or what it stands for on the page (smk_pads.c smk_lights). */
#define SMK_PAD_FULL 110u                      /* /256: sixteen pads at full would take more current than a USB port has to give */
#define SMK_PAD_MID 30u
#define SMK_PAD_DIM 7u
#define SMK_PAD_DIM_LO 3u
#define SMK_PAD_DIM2 16u                       /* there, or in use: brighter than the glow, darker than lit */
/* a pad's place in the chain of lights (the maker's order; as the reference port has it, checked there on a Pro) */
static const uint8_t SMK_PAD_AT[FM1_NPAD] = {0, 15, 14, 13, 12, 11, 10, 9, 1, 2, 3, 4, 5, 6, 7, 8};
static uint8_t *st_scratch(void);              /* (storage.c: its work buffer, empty between two of its calls) */
static uint32_t smk_pad_c[FM1_NPAD];           /* green, red, blue: as they go out */
static uint8_t smk_pad_new = 1;

static void smk_pads_send(void)                /* the main loop, between two of the screen's transfers: ~0.8 ms, when a colour changed */
{
    uint8_t *const buf = st_scratch();         /* one byte a bit; gone out before this returns */
    uint32_t p, i;
    smk_tone_poll();                           /* (once a pass: fx.c) */
    if (!smk_pad_new)
        return;
    smk_pad_new = 0;
    memset(buf, 0, FM1_PADLED_FRAME);          /* (the long low before the first light) */
    for (p = 0; p < FM1_NPAD; p++) {
        uint8_t *o = buf + FM1_PADLED_RESET + SMK_PAD_AT[p] * 24u;
        for (i = 0; i < 24u; i++)
            o[i] = (smk_pad_c[p] >> (23u - i)) & 1u ? 0xF0u : 0xC0u;
    }
    lcd_sync();
    fm1_padled_send(buf, FM1_PADLED_FRAME);
    fm1_padled_done();
}

/* a screen's colour as a pad's light: the lights mix far paler than the screen, so its grey share goes (a cream stays white) and
 * the rest is squared. Red, green, blue 0..255 */
static void smk_led_rgb(uint32_t c, uint32_t *o)
{
    uint32_t k, lo = 255u, hi = 1u;
    o[0] = (c >> 11) << 3;
    o[1] = ((c >> 5) & 63u) << 2;
    o[2] = (c & 31u) << 3;
    for (k = 0; k < 3u; k++) {
        lo = o[k] < lo ? o[k] : lo;
        hi = o[k] > hi ? o[k] : hi;
    }
    lo = hi - lo < 64u ? 0u : lo * 3u / 4u;
    for (k = 0; k < 3u; k++) {
        o[k] = (o[k] - lo) * 255u / (hi - lo);
        o[k] = o[k] * o[k] / 255u;
    }
}

/* lit, glowing, half lit, breathing: LED_COLS bytes each, a bit an id. pl: the pads' own lights (0: they show their keys) */
static void smk_leds(const uint8_t *nl, const uint8_t *nd, const uint8_t *nm, const uint8_t *nb, uint32_t lo,
                     const uint8_t *pl)
{
    const uint8_t *const from[4] = {nl, nd, nm, nb};
    uint16_t *const to[4] = {fm1_led, fm1_led_dim, fm1_led_mid, fm1_led_breath};
    uint32_t rgb[3], p, k, br;
    for (k = 0; k < 4u; k++) {
        uint16_t pic[2] = {0, 0};
        for (p = 0; p < FM1_NBTN; p++)
            fm1_led_set(pic, p, (from[k][p >> 3] >> (p & 7u)) & 1u);
        to[k][0] = pic[0];
        to[k][1] = pic[1];
    }
    br = (fm1_ms >> 3) & 0xFFu;                 /* ~2 s a breath, in 16 steps: a frame goes out only when one changes */
    br = (br < 128u ? br : 255u - br) >> 3;
    br = 2u + br * br * (lo ? 24u : 48u) / 225u;
    for (p = 0; p < FM1_NPAD; p++) {
        uint32_t id = LED_KEY0 + smk_key_of_pad(p), at = id >> 3, m = 1u << (id & 7u), v;
        uint32_t lv = nl[at] & m ? SMK_PAD_FULL : nb[at] & m ? br : nm[at] & m ? SMK_PAD_MID :
                      nd[at] & m ? (lo ? SMK_PAD_DIM_LO : SMK_PAD_DIM) : 0u;
        if (pl) {
            const uint32_t LV[7] = {0, lo ? SMK_PAD_DIM_LO : SMK_PAD_DIM, lo ? SMK_PAD_DIM : SMK_PAD_DIM2, SMK_PAD_MID, SMK_PAD_FULL, br,
                                    (fm1_ms >> 7) & 1u ? SMK_PAD_FULL : SMK_PAD_DIM_LO};
            lv = LV[pl[p] % 7u];
        }
        smk_led_rgb(smk_col[p], rgb);
        for (k = 0; k < 3u; k++)                 /* (a glow keeps its colour: a share that would fall away stays at 1) */
            rgb[k] = lv && rgb[k] >= 24u ? (rgb[k] * lv >> 8 ? rgb[k] * lv >> 8 : 1u) : 0u;
        v = rgb[1] << 16 | rgb[0] << 8 | rgb[2];
        if (v != smk_pad_c[p]) {
            smk_pad_c[p] = v;
            smk_pad_new = 1;
        }
    }
}

void fm1_spi1_irq(void) {}                     /* (the chip layer's start-up table names it; its interrupt is never turned on) */
