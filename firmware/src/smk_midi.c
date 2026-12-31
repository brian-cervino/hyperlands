/* SPDX-License-Identifier: GPL-3.0-only */
/* The SMK-37's MIDI OUT jack: every message that goes out over USB (notes, the wheel, clock) goes out here too, with a
 * computer or without. felucca-bsp's boards/smk37/fm1_uart.h drives the pin (UART1 on PC7, 31250 baud); tests/smk_host.h
 * stands in for it. Included right after usb.c, whose own is usb_midi_out_event here.
 *
 * The sender is the audio interrupt (or the main loop with it off), the scan's tick (10 kHz, above it) sends: a byte is
 * 0.32 ms on the wire. Nothing waits: a message goes in whole or not at all, and the last SMK_MO_KEEP bytes are for what
 * ends a note, so a flood loses notes but leaves none hanging. A clock byte goes between any two others. */
#ifndef SMK_MO_READY
#include "fm1_uart.h"
#define SMK_MO_INIT() fm1_uart1_tx_init()
#define SMK_MO_READY() fm1_uart1_tx_ready()
#define SMK_MO_BYTE(b) fm1_uart1_tx_byte(b)
#endif
#define SMK_MO_N 128u                                    /* (a power of two) */
#define SMK_MO_KEEP 32u
#define SMK_MO_LATE 30u                                  /* ticks a byte may take: a jack that never answers stops nothing */
static volatile uint8_t smk_mo[SMK_MO_N], smk_mo_w, smk_mo_r, smk_mo_rt;
static uint8_t smk_mo_busy;

static void smk_midi_put(uint32_t b)
{
    smk_mo[smk_mo_w % SMK_MO_N] = (uint8_t)b;
    __asm__ volatile("" ::: "memory");                   /* (the byte before its count: the tick may come in between) */
    smk_mo_w = (uint8_t)(smk_mo_w + 1u);
}
/* a USB-MIDI packet: its kind (CIN), then the message's bytes */
static void midi_out_event(uint32_t pkt)
{
    uint32_t cin = pkt & 15u, n = cin == 15u ? 1u : cin == 2u || cin == 12u || cin == 13u ? 2u : cin >= 8u ? 3u : 0u, i;
    uint32_t room = SMK_MO_N - (uint8_t)(smk_mo_w - smk_mo_r), ends = cin == 8u || (cin == 9u && !(pkt >> 24));
    usb_midi_out_event(pkt);
    if (n == 1u && !smk_mo_rt)
        smk_mo_rt = (uint8_t)(pkt >> 8);
    else if (n && room >= n + (ends || n == 1u ? 0u : SMK_MO_KEEP))
        for (i = 1; i <= n; i++)
            smk_midi_put(pkt >> (8u * i) & 0xFFu);
}

static void smk_midi_tick(void)
{
    if (smk_mo_busy) {
        if (!SMK_MO_READY() && ++smk_mo_busy < SMK_MO_LATE)
            return;
        smk_mo_busy = 0;
    }
    if (smk_mo_rt) {
        uint8_t b = smk_mo_rt;
        smk_mo_rt = 0;
        SMK_MO_BYTE(b);
    } else if (smk_mo_r != smk_mo_w) {
        SMK_MO_BYTE(smk_mo[smk_mo_r % SMK_MO_N]);
        smk_mo_r = (uint8_t)(smk_mo_r + 1u);
    } else
        return;
    smk_mo_busy = 1;
}
