/* SPDX-License-Identifier: GPL-3.0-only */
/* Songs that change together on two devices (GLO, CLOCK: LINK on both; it needs CLK OUT on one, CLOCK IN on the other).
 * The one that sends the clock tells the song it loads, MIDI's own Song Select (F3 and the slot's number, 0 up); the one
 * that follows stops and loads the same slot. A START that comes while it still loads is kept, its clocks counted, and the
 * song joins in where the other one is by then. A song it can't load (none there, or changes not saved) leaves it silent,
 * never on the wrong song: the next START tries again.
 * Here: the audio side (events_block). The main loop's side: ow_ui.c lk_poll. */
#define LK_ON 0x20u                                      /* (ow_mout, ow_prefs) */
#define LK_WAIT 200u                                     /* ms the sender waits before its next song starts */
static volatile uint8_t lk_out;                          /* tell: slot + 1 */
static volatile uint8_t lk_slot;                         /* told: slot + 1, until the main loop has loaded it */
static volatile uint8_t lk_done;                         /* 1 loaded, 2 not */
static volatile uint8_t lk_bad;                          /* slot + 1 of the song that did not load */
static uint8_t lk_go, lk_n;                              /* a START came meanwhile; the clocks since */
static uint32_t lk_ms;
static int lk_follows(void) { return (ow_mout & LK_ON) && song.g[G_CLOCK]; }

static __attribute__((noinline)) void lk_tell(void)
{
    midi_out_event(0x2u | 0xF3u << 8 | (uint32_t)(lk_out - 1u) << 16);
    lk_out = 0;
}
static __attribute__((noinline)) void lk_loaded(void)
{
    uint32_t go = lk_go && lk_done == 1u;
    lk_bad = lk_done == 1u ? 0 : lk_slot;
    lk_slot = lk_done = lk_go = 0;
    if (!go)
        return;
    midi_clock_transport(0xFAu, lk_ms);
    if (lk_n) {
        midi_clock_pulse(lk_ms);
        midi_clock.pos += (lk_n - 1u) * (MIDI_CLOCK_GRID / 24u);
    }
}
/* a song's number, or a clock message, from the device followed: 1 when it goes no further */
static __attribute__((noinline)) int lk_heard(uint32_t status, uint32_t d1, uint32_t ms)
{
    if (status == 0xF3u) {
        if (lk_follows()) {
            seq_stop();
            lk_done = lk_go = 0;
            lk_slot = (uint8_t)(d1 + 1u);
        }
        return 1;
    }
    if (status == 0xFAu && lk_bad && !lk_slot)
        lk_slot = lk_bad;
    if (!lk_slot)
        return 0;
    if (status == 0xF8u) {
        if (lk_go && lk_n < 250u)
            lk_n++;
    } else {
        lk_go = status == 0xFAu;
        lk_n = 0;
    }
    lk_ms = ms;
    return 1;
}
