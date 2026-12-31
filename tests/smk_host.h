/* SPDX-License-Identifier: GPL-3.0-only */
/* The SMK-37's panel for the host programs (tests/hostsim.c and what is built on it, with -DBOARD_SMK37=1): the board's own
 * header (bsp-smk37/boards/smk37/fm1_input.h) with its decoding of keys, buttons, knobs and pads as the keyboard runs it.
 * Only what touches the chip is replaced: smk_matrix is which contacts are closed, smk_analog what the converter reads.
 * One fm1_input_tick here is one whole frame of the scan (16 ticks, 1.6 ms). */
#define fm1_ticks bsp_ticks                    /* (the host has its own clock) */
#define fm1_time_init bsp_time_init
#define fm1_delay_us bsp_delay_us
#define fm1_delay_ms bsp_delay_ms
#define fm1_adc_init bsp_adc_init
#define fm1_adc_read bsp_adc_read
#define fm1_input_init bsp_input_init
#define fm1_padled_send bsp_padled_send
#define fm1_padled_done bsp_padled_done
#define fm1_input_tick bsp_input_tick
#define __asm__                                /* the chip's own instructions: nothing */
#define volatile(...)
#define FL_MAP_ONLY 1                          /* the flash: its map and what the driver lets through, not the driver */
#include "../firmware/bsp-smk37/boards/smk37/fm1_flash.h"
#include "../firmware/bsp-smk37/boards/smk37/fm1_input.h"
#undef volatile
#undef __asm__
#undef fm1_ticks
#undef fm1_time_init
#undef fm1_delay_us
#undef fm1_delay_ms
#undef fm1_adc_init
#undef fm1_adc_read
#undef fm1_input_init
#undef fm1_padled_send
#undef fm1_padled_done
#undef fm1_input_tick
static uint8_t smk_matrix[FM1_NCOL];           /* closed contacts: a bit a row, as fm1_in.raw */
static uint16_t smk_analog[3][8];              /* mux A, B, C by address, 0..1023 */
static uint16_t smk_pedal_rest = 1000;         /* (nothing plugged in: pulled up) */
static void fm1_input_init(void)
{
    uint32_t i, j;
    for (i = 0; i < FM1_NENC; i++)
        fm1_in.enc_prev[i] = fm1_in.enc_last[i] = 0xFF;
    for (i = 0; i < FM1_NPAD; i++)
        fm1_in.pbase[i] = FM1_PAD_BASE0;
    for (j = 0; j < 5u; j++) {                 /* (no factory record: the default curves) */
        for (i = 0; i < FM1_NKEY37; i++) fm1_curve_key[i][j] = FM1_CURVE_KEY_DEFAULT[j];
        for (i = 0; i < FM1_NPAD; i++) fm1_curve_pad[i][j] = FM1_CURVE_PAD_DEFAULT[j];
    }
    for (i = 0; i < 8u; i++) smk_analog[0][i] = smk_analog[1][i] = FM1_PAD_BASE0;
    smk_analog[2][FM1_ADC_C_PITCH] = 512;
    smk_analog[2][FM1_ADC_C_MOD] = 629;        /* (down: it falls as it goes up, to 474) */
    smk_analog[2][FM1_ADC_C_PEDAL] = smk_pedal_rest;
    smk_analog[2][7] = 620;                    /* the battery */
}
static void fm1_input_tick(void)
{
    uint32_t i;
    for (i = 0; i < FM1_NCOL; i++) fm1_in.raw[i] = smk_matrix[i];
    fm1_in.ticks += FM1_NCOL;
    fm1__frame();
    if (fm1_an.con)
        for (i = 0; i < 24u; i++) fm1__an_result(i % 3u, i / 3u, smk_analog[i % 3u][i / 3u]);
}
static uint8_t smk_frame[FM1_PADLED_FRAME];     /* the pads' lights, as last sent */
static uint32_t smk_frames;
static void fm1_padled_send(const void *p, uint32_t n) { memcpy(smk_frame, p, n < sizeof smk_frame ? n : sizeof smk_frame); smk_frames++; }
static void fm1_padled_done(void) {}
/* every write to the flash passes here first (web/emu/felucca_web.c): the test's own */
static void smk_wrote(uint32_t off, uint32_t n, int erase);
/* the MIDI OUT jack (firmware/src/smk_midi.c): what went out, the last 4096 bytes; it can be too slow */
static uint8_t smk_jack[4096];
static uint32_t smk_jack_n, smk_jack_stuck;
#define SMK_MO_INIT() ((void)0)
#define SMK_MO_READY() (!smk_jack_stuck)
#define SMK_MO_BYTE(b) (smk_jack[smk_jack_n++ & 4095u] = (uint8_t)(b))
/* fingers */
static void smk_cell(uint32_t c, int on) { if (on) smk_matrix[c >> 4] |= (uint8_t)(1u << (c & 15u)); else smk_matrix[c >> 4] &= (uint8_t)~(1u << (c & 15u)); }
static void smk_key(uint32_t k, int first, int second) { smk_cell(FM1_KEY_C1[k], first); smk_cell(FM1_KEY_C2[k], second); }
static void smk_button(uint32_t id, int on) { smk_cell(FM1_BTN[id], on); }
static void smk_pad(uint32_t p, uint32_t v)    /* 0..7 the top row; v its reading (0: let go) */
{
    uint32_t a;
    for (a = 0; a < 8u; a++)
        if (FM1_ADC_PAD_OF[a] == (p & 7u)) smk_analog[p >> 3][a] = (uint16_t)(v ? v : FM1_PAD_BASE0);
}
#include "../firmware/src/smk_board.h"
