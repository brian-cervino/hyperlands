/* SPDX-License-Identifier: GPL-3.0-only
 * Adapted from MIDI clock contributions by ChanceTheMaker and keremimo (2026).
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Audio ISR state. Input timestamps keep USB/TRS jitter outside the render loop.
 * pos/rendered use fixed musical units (GRID per quarter), independent of BPM.
 * Sequencers/ARPs convert those units with fractional carries; tempo changes
 * cannot change the clock's accumulated musical phase. */
#define MIDI_CLOCK_BEATS 8u
static struct {
    uint32_t pos, rendered, last_ms, start_ms, interval_ms;
    uint32_t pulse_units, interp_q8, tempo_ms;
    uint8_t mode, have_pulse, tempo_valid, tempo_n;
    uint32_t sum, beat_d;        /* (midi_clock_tempo) */
    uint8_t sum_n, beat_n;
} midi_clock;
static uint32_t midi_clock_beat[MIDI_CLOCK_BEATS] __attribute__((section(".pool")));   /* each beat's 24 pulses, their times added up */

static __attribute__((noinline)) void midi_clock_transport(uint32_t status, uint32_t ms)
{
    if (status == 0xFAu) {                         /* Start: step zero */
        midi_clock.pos = midi_clock.rendered = 0;
        midi_clock.have_pulse = midi_clock.tempo_valid = 0;
        midi_clock.interval_ms = 0;
        midi_clock.start_ms = ms;
        seq_start();
    } else if (status == 0xFBu) {                  /* Continue: preserve the step */
        midi_clock.pos = midi_clock.rendered;
        midi_clock.have_pulse = midi_clock.tempo_valid = 0;
        midi_clock.interval_ms = 0;
        midi_clock.start_ms = ms;
        if (!song.playing)
            motion_begin();
        song.playing = 1;
    } else if (status == 0xFCu) {
        seq_stop();
    }
}

static uint32_t midi_clock_scale(uint32_t value, uint32_t new_period, uint32_t old_period)
{
    return (uint32_t)(((uint64_t)value * new_period + old_period / 2u) / old_period);
}

static uint32_t midi_clock_period(uint32_t quarter, uint32_t div)
{
    return div < 6u ? quarter / DIV_DEN[div] : div < 10u ? quarter << (div - 5u) : quarter / DIV_DEN[div % 6u];
}

static uint32_t midi_clock_scale_phase(uint32_t value, uint32_t new_period, uint32_t old_period, midi_grid_t *grid)
{
    uint64_t phase = (uint64_t)value * MIDI_CLOCK_GRID + grid->remainder;
    phase = (phase * new_period + old_period / 2u) / old_period;
    grid->remainder = (uint32_t)(phase % MIDI_CLOCK_GRID);
    return (uint32_t)(phase / MIDI_CLOCK_GRID);
}

/* The tempo followed, as a whole number: what the screen shows and the delay's time is made of. A pulse comes up to 7 ms
 * late (the sender's sound is made in pieces, a millisecond a byte), 6 % of a quarter beat, and at some tempos the same
 * way for beats on end. So whole beats are compared, each by the average time of its 24 pulses: a straight line through
 * the last eight. Two beats that leave it are a tempo turned: the line begins anew there. */
static __attribute__((noinline)) void midi_clock_tempo(uint32_t ms)
{
    uint32_t *b = midi_clock_beat, n = midi_clock.beat_n, i, d, q;
    int32_t off, sum = 0;
    midi_clock.sum += ms;
    if (++midi_clock.sum_n < 24u)
        return;
    if (n == MIDI_CLOCK_BEATS)
        for (n--, i = 0; i < n; i++)
            b[i] = b[i + 1u];
    b[n++] = midi_clock.sum;
    midi_clock.sum = midi_clock.sum_n = 0;
    if (n > 3u) {
        off = (int32_t)(b[n - 1u] - b[n - 3u]) - (int32_t)(midi_clock.beat_d * 2u);
        if (off > 7 * 24 || off < -7 * 24) {        /* (3.5 ms a beat) */
            b[0] = b[n - 3u]; b[1] = b[n - 2u]; b[2] = b[n - 1u];
            n = 3;
        }
    }
    midi_clock.beat_n = (uint8_t)n;
    if (n < 2u)
        return;
    for (i = 1; i < n; i++)
        sum += (int32_t)(b[i] - b[0]) * ((int32_t)(2u * i) - (int32_t)(n - 1u));
    d = (uint32_t)sum * 6u / (n * (n * n - 1u));    /* 24 times a beat's milliseconds */
    if (d < 24u * 200u || d > 24u * 2000u)
        return;
    midi_clock.beat_d = d;
    q = 60000u * 24u * 256u / d;
    off = (int32_t)q - (int32_t)song.g[G_BPM] * 256;
    /* a number once shown stays until the line is clearly past it: half a beat a minute, and what 6 ms may do to n beats */
    i = n < MIDI_CLOCK_BEATS ? 128u + (q >> 8) * (q >> 8) / (39u * (n - 1u)) : 150u;
    if (off > (int32_t)i || off < -(int32_t)i)
        song.g[G_BPM] = (int16_t)clamp((int32_t)((q + 128u) >> 8), 40, 240);
}

static __attribute__((noinline)) void midi_clock_pulse(uint32_t ms)
{
    if (!midi_clock.tempo_valid)
        midi_clock.sum = midi_clock.sum_n = midi_clock.beat_n = 0;
    midi_clock_tempo(ms);
    if (!midi_clock.tempo_valid) {
        midi_clock.tempo_valid = 1;
        midi_clock.tempo_ms = ms;
        midi_clock.tempo_n = 0;
    } else if (++midi_clock.tempo_n == 6u) {
        uint32_t dt = ms - midi_clock.tempo_ms;
        midi_clock.tempo_ms = ms;
        midi_clock.tempo_n = 0;
        /* Six clocks are a quarter of a beat. Reject gaps and corrupt bursts. */
        if (dt >= 62u && dt <= 375u) {
            uint32_t old_beat = beat_samples(), new_beat = (uint32_t)FS * dt / 250u;
            if (song.playing && new_beat != old_beat) {
                uint32_t i;
                /* Preserve each track's fractional step phase when the master
                 * changes tempo. The next pulse then lands on its new boundary. */
                for (i = 0; i < NTRK; i++) {
                    uint32_t div = (uint32_t)trk[i].p[P_SDIV];
                    uint32_t old_period = midi_clock_period(old_beat, div), new_period = midi_clock_period(new_beat, div);
                    if (trk[i].seq_pos < 0x7FFFFFFFu)
                        trk[i].seq_pos = midi_clock_scale_phase(trk[i].seq_pos, new_period, old_period, &midi_seq_grid[i]);
                    if (trk[i].seq_off)
                        trk[i].seq_off = midi_clock_scale(trk[i].seq_off, new_period, old_period);
                    if (trk[i].nd_late)            /* (NUDGE: the latched plays, seq_pos + 1, with the step) */
                        trk[i].nd_late = midi_clock_scale(trk[i].nd_late - 1u, new_period, old_period) + 1u;
                    if (trk[i].nd_early)
                        trk[i].nd_early = midi_clock_scale(trk[i].nd_early - 1u, new_period, old_period) + 1u;
                    div = (uint32_t)trk[i].p[P_ARATE];
                    old_period = midi_clock_period(old_beat, div); new_period = midi_clock_period(new_beat, div);
                    if (trk[i].arp_pos < 0xFFFFFFFu)
                        trk[i].arp_pos = midi_clock_scale_phase(trk[i].arp_pos, new_period, old_period, &midi_arp_grid[i]);
                    if (trk[i].arp_off)
                        trk[i].arp_off = midi_clock_scale(trk[i].arp_off, new_period, old_period);
                }
                if (clk_pos != CLK_START)          /* (the metronome's beat as the steps) */
                    clk_pos = midi_clock_scale_phase(clk_pos, new_beat / 4u, old_beat / 4u, &midi_click_grid);
                beat_pos = midi_clock_scale_phase(beat_pos, new_beat, old_beat, &midi_beat_grid);
            }
            midi_beat_samples = new_beat;
            if (midi_clock.beat_n < 2u) {           /* the first beats: only what is far off (midi_clock_tempo) */
                int32_t v = (int32_t)((15000u + dt / 2u) / dt), o = v - song.g[G_BPM];
                if ((o < 0 ? -o : o) * 8 > v)
                    song.g[G_BPM] = (int16_t)clamp(v, 40, 240);
            }
        } else if (dt < 50u || dt > 375u)
            midi_clock.sum = midi_clock.sum_n = midi_clock.beat_n = 0;
    }
    if (song.playing) {
        if (!midi_clock.have_pulse) {
            /* Enter a fresh start before later clocks in the same queue are
             * consumed; the start sentinel must not discard their progress. */
            for (uint32_t i = 0; i < NTRK; i++) {
                seq_tick(&trk[i], 0);
                if (trk[i].arp_pos == 0xFFFFFFFu) arp_step(&trk[i], 0, 0);
            }
        }
        if (midi_clock.have_pulse) {
            uint32_t interval = ms - midi_clock.last_ms;
            if (interval >= 8u && interval <= 80u)
                midi_clock.interval_ms = interval;
            midi_clock.pos += MIDI_CLOCK_GRID / 24u;
        }
        midi_clock.have_pulse = 1;
    }
    midi_clock.pulse_units = MIDI_CLOCK_GRID / 24u;
    if (!midi_clock.interval_ms)
        midi_clock.interval_ms = beat_samples() * 1000u / ((uint32_t)FS * 24u);
    midi_clock.interp_q8 = midi_clock.pulse_units * 256u / midi_clock.interval_ms;
    midi_clock.last_ms = ms;
}

static uint32_t midi_clock_advance(uint32_t now)
{
    uint32_t target, elapsed, offset, n;
    if (!midi_clock.have_pulse)
        return 0;
    elapsed = now - midi_clock.last_ms;
    /* Interpolate to the next pulse, never across it before it arrives. */
    if (elapsed > midi_clock.interval_ms)
        elapsed = midi_clock.interval_ms;
    offset = elapsed * midi_clock.interp_q8 >> 8;
    if (offset >= midi_clock.pulse_units)
        offset = midi_clock.pulse_units - 1u;
    target = midi_clock.pos + offset;
    n = (int32_t)(target - midi_clock.rendered) > 0 ? target - midi_clock.rendered : 0u;
    if (n > MIDI_CLOCK_GRID / 2u)
        n = MIDI_CLOCK_GRID / 2u;
    midi_clock.rendered += n;
    return n;
}
