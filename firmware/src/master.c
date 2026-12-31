/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* MASTER (#137): the pot read before the audio starts, so the first block plays at its level (it was 2048, about
 * 70 % of the knob, until the main loop's first read after the splash, then a 1/8-per-frame glide from mid-scale:
 * the keys, live from the audio ISR at once, sounded loud under the splash with the knob turned down).
 * master_knob: the pot x16, smoothed per UI frame (master_poll) */
static int32_t master_knob = 512 * 16;
#if BOARD_SMK37
/* the SMK-37 has no pot: K8 turns a level of our own, shown as it turns (after every start the same one) */
static void master_poll(void)
{
    int32_t d = smk_knobs_on() ? 0 : fm1_enc_take(SMK_ENC_VOLUME);   /* (KNOB BANK held: K8 is track 4's) */
    if (d) {
        smk_volume = clamp(smk_volume + d * 24, 0, 1023);
        panel_moved = 1;                                /* (SCREEN OFF: a knob turned) */
        if (!kb_boot_hold)
            smk_meter("VOLUME", (uint32_t)(smk_volume * 100 + 511) / 1023u);
    }
    master_knob += (smk_volume * 16 - master_knob) / 8;
    song.master_q12 = master_of_pot((uint32_t)(master_knob / 16));
}
static void master_boot(void)
{
    master_knob = smk_volume * 16;
    song.master_q12 = master_of_pot((uint32_t)smk_volume);
}
#else
static void master_poll(void)
{
#ifdef KT_ROWKEYS
    int32_t a = kt_adc_master();                        /* (1.8: the scan's, while it reads the keys) */
#else
    int32_t a = fm1_adc_read(FM1_ADC_MASTER);           /* (the host tests: no keytouch.c) */
#endif
    if (a >= 0) {
        master_knob += (a * 16 - master_knob) / 8;
        song.master_q12 = master_of_pot((uint32_t)(master_knob / 16));
    }
}
/* power-on (main.c), before audio_init: the knob as it stands, no glide */
static void master_boot(void)
{
    uint32_t i;
    (void)fm1_adc_read(FM1_ADC_MASTER);                 /* (the first conversion after the pin setup: dropped) */
    for (i = 0; i < 3u; i++) {
        int32_t a = fm1_adc_read(FM1_ADC_MASTER);
        if (a >= 0) {
            master_knob = a * 16;
            song.master_q12 = master_of_pot((uint32_t)a);
            return;
        }
    }                                                   /* (no reading: felucca_init's level, the loop glides on) */
}
#endif
