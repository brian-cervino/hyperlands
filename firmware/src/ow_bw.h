/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 31): GLO > SCREEN > B & W, every screen in white on black. All that goes to the panel passes one of three
 * places, each turning it grey while ow_bw is set: gfx.c cv_blit (the pages), lcd.c lcd_fill, ow_ui.c hw_present (the
 * worlds). The brightest of a colour's three parts is its grey, so the tracks' colours read as white and black stays black;
 * 32 greys, all neutral. What only red or green says needs its own look: see ow_bw in ow_ui.c */
#ifndef OW_BW_H
#define OW_BW_H
#include <stdint.h>
static uint8_t ow_bw;                    /* (GLO's setting: ow_ui.c OWP_BW) */
static inline uint16_t ow_bw_px(uint16_t c)
{
    uint32_t r = c >> 11, g = c >> 6 & 31u, b = c & 31u, m = r > g ? r : g;
    m = b > m ? b : m;
    m = m <= 1u ? 0u : m;                /* (the bars' tint: black; the panels: ow_ui.c LY_BG) */
    return (uint16_t)(m << 11 | m << 6 | m >> 4 << 5 | m);
}
#endif
