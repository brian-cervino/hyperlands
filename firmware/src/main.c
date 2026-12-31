/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* FELUCCA boot and main loop. Boot order: WDT first, boot-loop guard, fatal vectors,
 * guards; then LCD, input (TIMER5 IRQ, 10 kHz), audio (ALNK0 IRQ). */
extern uint32_t _data_start[], _data_end[], _data_load[], _bss_start[], _bss_end[];
extern uint32_t _pool_start[], _pool_end[], _rt_start[], _rt_end[], _rt_load[];
#if FELUCCA_CPU2
#endif


#include "timer5.c"                         /* input/USB tick; host-tested with nested audio */
extern void isr_timer5(void);

static void timer5_start(void)                 /* OSC /4 = 6 MHz, PRD 600 -> 10 kHz */
{
    fm1_timer5_start(isr_timer5, 4);   /* above ALNK0 (3): the scan nests into the render (see fm1_timer5_irq) */
}

#if CRASH_LOG
/* (Hyperlands, Dec 29) the last crash, kept until power-off (.noinit; nothing is written to the flash): what the chip's
 * record (fm1_crash) lacks. build: this build's, so an older firmware's record is not shown as this one's */
struct { uint32_t build; uint8_t cores, supply; } crash_tag __attribute__((section(".noinit")));
static uint32_t crash_build(void)
{
    const char *s = FELUCCA_VERSION;
    uint32_t h = 2166136261u ^ (uint32_t)(uintptr_t)_rt_load ^ (uint32_t)(uintptr_t)_data_load << 7;
    while (*s)
        h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}
static void crash_take(const fm1_crash_t *c)
{
    crash_log.count = c->count;
    crash_log.vec = c->vec;
    crash_log.pc = c->pc;
    crash_log.rets = c->rets;
    crash_log.emu = c->emu;
    crash_log.dbg = c->dbg;
    crash_log.sp = c->sp;
    crash_log.ms = c->uptime_ms;
    crash_log.cores = crash_tag.cores;
    crash_log.supply = crash_tag.supply;
}
#else
static void hexs(char *b, uint32_t v)
{
    uint32_t i;
    for (i = 0; i < 8u; i++)
        b[i] = "0123456789ABCDEF"[(v >> (28u - 4u * i)) & 15u];
    b[8] = 0;
}
#endif

static void fm1_fault(const fm1_crash_t *c)
{
    uint32_t t0;
#if CRASH_LOG
#if FELUCCA_CPU2
    crash_tag.cores = fm1_cpu1_on ? 2 : 1;
#else
    crash_tag.cores = 1;
#endif
    crash_tag.supply = supply_now;
    crash_tag.build = crash_build();
    crash_take(c);
#else
    char b[12];
#endif
    fm1_audio_stop();
    scr_wake_now();                                   /* (MENU > SCREEN OFF: the panel on first) */
#if CRASH_LOG
    ow_crash_screen();                                /* (ow_ui.c: the lines GLO > INFO keeps until power-off) */
#else
    ow_bw = 0;                                        /* (red in B & W too: a photo of it is known at once) */
    lcd_fill(0, 0, 240, 240, UI_CRASH_BG);            /* fixed, outside the palettes */
    draw_text_line(0, 8, 240, &AF_M, STYLE_NAME " CRASH", UI_CRASH_INK, UI_CRASH_BG, 1);
    hexs(b, c->vec);
    draw_text_line(10, 40, 220, &AF_M, b, UI_CRASH_INK, UI_CRASH_BG, 0);
    hexs(b, c->pc);
    draw_text_line(10, 60, 220, &AF_M, b, UI_CRASH_INK, UI_CRASH_BG, 0);
    hexs(b, c->emu);
    draw_text_line(10, 84, 220, &AF_M, b, UI_CRASH_INK, UI_CRASH_BG, 0);
    hexs(b, c->dbg);
    draw_text_line(10, 102, 220, &AF_M, b, UI_CRASH_INK, UI_CRASH_BG, 0);
    hexs(b, c->rets);
    draw_text_line(10, 120, 220, &AF_M, b, UI_CRASH_INK, UI_CRASH_BG, 0);
#endif
    t0 = fm1_ticks();
    while ((uint32_t)(fm1_ticks() - t0) < 4000u * 1000u * FM1_TICKS_PER_US)
        ;
    (void)rescue_keep();                              /* (Hyperlands: the music, for the next start: rescue.c) */
    fm1_reboot();
}

/* power-on: the parts with their default sounds (TRK_DEF); the sequencers empty */
static void felucca_init(void)
{
    uint32_t i;
    chain_defaults(&chain_config);
    for (i = 0; i < G_COUNT; i++)
        song.g[i] = GP[i].def;
    undo_depth++;                             /* (no undo copy of the power-on loads) */
    fm6_init();                               /* every track's FM6 patch: the init voice */
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        track_defaults(t);
        set_engine_of(t, TRK_DEF[i][0]);
        apply_preset_to(t, TRK_DEF[i][1]);    /* with its sends */
        t->engine = t->eng_req;
        eng_mem_claim(t);                     /* (zeros already: no note can come before) */
        track_defaults_steps(t);              /* (a sound load never touches them) */
        if (TRK_DEF[i][2])
            load_pat16(t, PATTERNS[TRK_DEF[i][2] - 1u].note, PATTERNS[TRK_DEF[i][2] - 1u].flags);
        pat_sig[i] = steps_sig(t);            /* a default pattern, not the user's */
        pat_last[i] = TRK_DEF[i][2];
    }
    undo_depth--;
    song.sel = 0;
    song.master_q12 = 2048;                   /* (the pot's level replaces it before the audio starts: master_boot) */
    ui.home = 1;
    ui.force = 1;
}

/* The power-on LED sweep (1.1, bsp/boards/fm1/fm1_led_anim.h: a soft light over the keys left to right, then the buttons swell
 * and settle on the glow; ~0.70 s), started before the scan and run by it: nothing waits for it, the splash's 430 ms
 * and the first ~0.27 s of the UI go by under it (the UI's LEDs from its end, or at once on a key or a button down).
 * Every LEDS setting: it is no idle glow; with DIM HI / DIM LO it ends on that glow (and is drawn over that glow
 * level), with OFF / INV dark. Not with MENU > ANIM OFF (no motion: the LEDs as the UI has them at once), not after a crash (a crash record newer than the last boot saw: the crash screen's
 * reset), a hang (a WDT reset) or a failed boot (bootguard: the last one died within its first 30 s): straight to the
 * UI. The UBOOT paths never get here. */
static uint32_t crash_seen __attribute__((section(".noinit")));   /* fm1_crash.count at the last boot */
static uint8_t boot_clean;                    /* no crash, hang (WDT) or failed boot before this one (boot_leds):
                                               * the sweep runs and the autosave is restored (project.c autosave_boot) */
static void boot_leds(void)
{
    uint32_t crashed = fm1_crash.magic == FM1_CRASH_MAGIC && fm1_crash.count != crash_seen;   /* (a fault of the
                                                   * second core's leaves no record: it is retired, core 0 plays on) */
    crash_seen = fm1_crash.count;
    boot_clean = !crashed && !bootguard.failed && !(fm1_boot.p3_rst & 4u);
    fm1_led_dim_level(settings_leds == LEDS_DIM_LO);
    if (boot_clean && !(ui_prefs & PREF_ANIM_OFF))
        fm1_led_anim_start(settings_leds == LEDS_DIM || settings_leds == LEDS_DIM_LO);
}

static void fm1_main(void)
{
    uint32_t ms;
#if FELUCCA_CPU2
    uint8_t c1_told = 0;                                /* 2ND CORE MISREAD shown (and ON cleared) */
#endif
#if BOARD_SMK37
    /* the supplies, first of all: interrupts off, before the second core. The boot loader leaves 1.40 V and 1.26 V, where
     * some units of this chip read memory wrong now and then with both cores busy (chip/fm1_sys.h). 1.50 V and 1.35 V are
     * what a two-core firmware on this keyboard has used. Up only: they last until power-off, through a restart and into
     * another firmware */
    fm1_vdc14_raise(5);
    fm1_sysvdd_raise(14);
    supply_now = (uint8_t)(fm1_vdc14() << 4 | fm1_sysvdd());
#if CRASH_LOG
    if (fm1_crash.magic == FM1_CRASH_MAGIC && crash_tag.build == crash_build())
        crash_take(&fm1_crash);
#endif
#endif
    persist_boot();
#if FELUCCA_OTA
    if (flash_ok)
        ota_boot_cleanup();                             /* staging area left by an update */
#endif
    settings_init();
#if FM1SK_UI
    if (!(ow_prefs & OWP_SERIAL_SET)) {                /* Hyperlands (Dec 21: no USB audio in macOS): GLO SYSTEM
                                                         * SERIAL OFF is its default, set once at the first start of a build
                                                         * that has this (with the serial port on, macOS gives the FM-1 to its
                                                         * serial driver and the audio input never appears); ON set
                                                         * afterwards stays */
        ow_prefs |= OWP_SERIAL_SET;
        ui_prefs |= PREF_SERIAL_OFF;
        settings_later();
    }
#endif
    usb_serial_apply();                                 /* (#67: the saved USB SERIAL before usb_start) */
#if FM1SK_UI
    ow_bw = (ow_bw_byte & OWP_BW) != 0u;                 /* (Dec 31) GLO > SCREEN: B & W, the intro too */
#endif
    lcd_init();
#if FM1SK_UI
    ow_intro_begin();                                   /* Hyperlands (Dec 8): its intro, in the splash's place */
    ow_intro_frame(0);
#else
    draw_splash();                                      /* ui_draw.c (1.1.5) */
#endif
    if (felucca_dbg.magic != DBG_MAGIC) {
        memset(&felucca_dbg, 0, sizeof felucca_dbg);
        felucca_dbg.magic = DBG_MAGIC;
    }
    felucca_dbg.boots++;
    felucca_dbg.max_us = 0;
    felucca_dbg.in_audio = 0;                       /* .noinit: a reset inside the audio ISR left it set, and
                                                       TIMER5 would treat every tick as nested (no USB poll) */
    felucca_dbg.prev_stage = felucca_dbg.stage;     /* a WDT reset leaves the last breadcrumb here */
    felucca_dbg.prev_page = felucca_dbg.page;
    felucca_dbg.prev_home = felucca_dbg.home;
    felucca_dbg.prev_frames = felucca_dbg.ui_frames;
    felucca_dbg.prev_rst = fm1_boot.p3_rst;
    fm1_input_init();
    fm1_adc_init();
#if BOARD_SMK37
    smk_input_start();
#endif
    panel_init();
    felucca_init();
    master_boot();
    kb_boot_hold = 1;                         /* #137: no notes from the keys before the UI (seq.c keyboard_block) */
#if FELUCCA_CPU2 && FM1SK_UI
    if (!(ow_prefs & OWP_CPU2_SET)) {                  /* Hyperlands (Dec 10, a busy loop: dropouts gone with the
                                                         * second core): 2ND CORE ON is its default, set once at the first
                                                         * start of a build that has this (a FM-1 keeps Felucca's OFF from
                                                         * before); OFF set afterwards stays */
        ow_prefs |= OWP_CPU2_SET;
        ui_prefs2 |= (uint8_t)(PREF_CPU2_ON >> 16);
        settings_later();
    }
#endif
#if FELUCCA_CPU2
    if (!bootguard.failed && (ui_prefs2 & (PREF_CPU2_ON >> 16))) {
        /* the second core (felucca-bsp chip/fm1_cpu1.h; fx.c mix_block hands it parts), at power-on, before the
         * audio and the timers (started later it never reaches its entry). It starts in the chip's ROM: fm1_cpu1_start
         * opens the PC limits meanwhile. MENU > 2ND CORE OFF (the default), a crash in the last boot's first 30 s, or
         * no answer: one core, as 1.6 */
        fm1_cpu1_start();
    }
#endif
    audio_init();
    usb_start();
#if FELUCCA_UART
    uart_midi_init();
#endif
#if BOARD_SMK37
    SMK_MO_INIT();                            /* (before the scan starts, as its pin setup must be) */
#endif
    boot_leds();
    timer5_start();
    fm1_guard_lock_top();
    fm1_irq_enable_all();
    fm1_delay_ms(30);
#if !BOARD_SMK37
    if ((fm1_in.buttons & 3u) == 3u) {
        panel_setup();                        /* OCT- + OCT+ held at power-on */
        settings_save();
    }
#endif
    autosave_boot(boot_clean);                /* (1.2) the last session's music, under the splash */
    rescue_boot(!boot_clean && !bootguard.failed);   /* Hyperlands: after a crash, the music it cut off (rescue.c) */
#if FM1SK_UI
#ifdef STYLE_LOOK
    {                                                   /* a look's start-up fills the screen: ~90 ms a frame, so by the clock */
        uint32_t t0 = fm1_ms, q;
        for (q = 0; q < 500u && (ms = fm1_ms - t0) < OW_INTRO_MS; q++) {   /* (counted too: it ends whatever the clock does) */
            fm1_wdt_feed();
            master_poll();
            ow_intro_frame(ms);
            fm1_delay_ms(2);
        }
        STYLE_LOOK_FOLLOW();
    }
#else
    for (ms = 0; ms < OW_INTRO_MS; ms += 10u) {   /* Hyperlands' intro (ow_ui.c), a frame every 50 ms; the pot followed */
        fm1_delay_ms(10);
        master_poll();
        if (ms % 50u == 0u)
            ow_intro_frame(ms + 50u);
    }
#endif
#else
    for (ms = 0; ms < 400u; ms += 10u) {      /* the splash; the pot followed (MIDI IN plays under it) */
        fm1_delay_ms(10);
        master_poll();
    }
#endif
    kb_boot_hold = 0;
    lcd_fill(0, 0, 240, 240, T_BG);
    scrn.idle = fm1_ms;                        /* (MENU > SCREEN OFF: from here) */

    for (;;) {
        uint32_t m = fm1_ms;
        fm1_wdt_feed();
#ifdef KT_ROWKEYS
        kt_poll(m);                                     /* 1.8 AFTERTOUCH (keytouch.c) */
#endif
        usb_retry(fm1_ms);
        if (fm1_ms > 30000u && bootguard.pending) {     /* a crash or hang in the first 30 s counts */
            bootguard.pending = 0;
            bootguard.failed = 0;
        }
#if FELUCCA_CPU2
        if (*(volatile uint8_t *)&fm1_cpu1_gave_up && !c1_told) {   /* (the ISR's) */
            c1_told = 1;
#if FM1SK_UI
            /* Hyperlands (Dec 17: one hiccup under load switched 2ND CORE off for good, unseen; every
             * session after ran on one core, LATE at 64-67 %): core 1 is retired for this session only (barred until
             * power-off, fm1_cpu1.h); the setting stays ON and the next power-on tries again. GLO > INFO shows why */
            {
                static const char *const WHY[6] = {"", "MISREAD", "LATE", "BARRED", "FAULT", "SILENT"};
                char mb[24];
                str_cpy(mb, "2ND CORE OFF: ", sizeof mb);
                str_cpy(mb + str_len(mb), WHY[fm1_cpu1_gave_up < 6u ? fm1_cpu1_gave_up : 0u], sizeof mb - str_len(mb));
                ui_message(mb);
            }
#else
            if (ui_prefs2 & (PREF_CPU2_ON >> 16)) {
                ui_prefs2 &= (uint8_t)~(PREF_CPU2_ON >> 16);   /* core 1 misread or stopped answering on this FM-1: one
                                                         * core from now on (MENU > 2ND CORE ON tries again) */
                settings_later();
            }
            ui_message("2ND CORE MISREAD: OFF");     /* (ui.msg: 23 characters at most) */
#endif
        }
#endif
        {
#if BOARD_SMK37
            int32_t b = fm1_in.battery;                 /* (the scan reads it; 0: not yet) */
#elif defined(KT_ROWKEYS)
            int32_t b = kt_adc_batt(m);                 /* battery: slow IIR (1.8: once a second while the keys are read) */
#else
            int32_t b = fm1_adc_read(FM1_ADC_BATT);     /* battery: slow IIR (the web emulator: no keytouch.c) */
#endif
            if (b > 0)
                song.batt_raw = song.batt_raw ? song.batt_raw + (b - song.batt_raw) / 32 : b;
        }
        master_poll();
        {   /* OCT- + OCT+ held 5 s: enter UBOOT with RAM intact (debug / update); a countdown
             * shows from 2 s over the whole screen (the menu and the dialogs too: ui_draw), letting
             * go cancels it */
            static uint32_t t0;
            uint32_t both = (1u << panel.btn[B_OCTDN]) | (1u << panel.btn[B_OCTUP]);
            if ((fm1_in.buttons & both) != both) {
                if (ui.uboot) {
                    ui.uboot = 0;
                    ui.force = 1;                       /* what the countdown covered */
                    ui_message("UPDATE CANCELLED");
                }
                t0 = fm1_ms;
            } else if (fm1_ms - t0 > 2000u && fm1_ms - t0 <= 5000u) {
                uint32_t left = (5000u - (fm1_ms - t0) + 999u) / 1000u;
                if (left != ui.uboot) {
                    ui.uboot = (uint8_t)left;
                    ui.force = 1;
                }
            } else if (fm1_ms - t0 > 5000u) {
                fm1_audio_stop();
                scr_wake_now();
                lcd_fill(0, 0, 240, 240, T_BG);
                draw_text_box(0, 110, 240, &AF_M, "UBOOT", T_THEME, 1);
                usb_detach();
                fm1_delay_ms(30);
                bootguard.pending = 0;                  /* intentional reset: not a failed boot */
                fm1_enter_uboot();
            }
        }
#if FELUCCA_OTA
        if (ed_service())                               /* OTA only for a held non-editor frame */
            ota_service();                              /* M-UPGRADE handshake */
        if (usb.ota_req) {                              /* M-UPGRADE upgrade command */
            usb.ota_req = 0;
            panic_req = (1u << NTRK) - 1u;               /* every track (bit per track) */
            scr_wake_now();                             /* (its progress on the screen) */
            if (flash_ok)
                ota_session();                          /* returns only if nothing was committed */
            lcd_fill(0, 0, 240, 240, T_BG);
            ui.force = 1;
        }
#endif
        if (usb.uboot_req) {                            /* SysEx F0 22 24 35 7D F7 from the host */
            fm1_audio_stop();
            scr_wake_now();
            lcd_fill(0, 0, 240, 240, T_BG);
            draw_text_box(0, 110, 240, &AF_M, "UBOOT (USB)", T_THEME, 1);
            fm1_delay_ms(20);
            usb_detach();
            fm1_delay_ms(30);
            bootguard.pending = 0;
            fm1_enter_uboot();
        }
#if FELUCCA_CDC
        cdc_task();
#endif
        felucca_dbg.ui_frames++;
        felucca_dbg.page = ui.page;
        felucca_dbg.home = UI_HOME;
        felucca_dbg.stage = 1;
        ui_input();
        settings_poll();                              /* queued settings save: only while stopped */
        autosave_poll();                              /* (1.2) the music, stopped and idle: project.c */
        felucca_dbg.stage = 2;
        ui_leds();
#if FM1SK_UI
        if (ow_dg_frame())                              /* (Dec 9) the CPU diagnostic may skip the drawing (ow_diag.c) */
#endif
        ui_draw();
#if BOARD_SMK37
        smk_pads_send();
#endif
        felucca_dbg.stage = 9;
        while (fm1_ms - m < 15u) {                               /* ~60 UI frames/s at most */
            ui_input();
#if FELUCCA_OTA
            ed_service();                       /* editor replies without waiting for the next frame */
#endif
        }
    }
}

void fm1_cstart(void)
{
    uint32_t *s, *d, p3, src, wdt;
#if FELUCCA_CPU2
    fm1_cpu1_stop();                           /* (after Jangada, X0X): a second core still running from before
                                                * this reset (a watchdog, a fault, another firmware) would read the RAM
                                                * cleared below */
#endif
    fm1_time_init();
    fm1_reset_reason();
    p3 = fm1_boot.p3_rst;
    src = fm1_boot.rst_src;
    wdt = fm1_boot.wdt_con;
    fm1_wdt_arm(0x0D);
    if (bootguard.magic != BOOTGUARD_MAGIC) {
        bootguard.magic = BOOTGUARD_MAGIC;
        bootguard.failed = 0;
        bootguard.pending = 0;
    }
    if (bootguard.pending)
        bootguard.failed++;
    bootguard.pending = 1;
    if (bootguard.failed >= 2u) {
        bootguard.failed = 0;
        bootguard.pending = 0;
        fm1_enter_uboot();
    }
    fm1_irq_init();
    for (d = _bss_start; d < _bss_end; d++)
        *d = 0;
    for (d = _pool_start; d < _pool_end; d++)
        *d = 0;
    for (s = _data_load, d = _data_start; d < _data_end; s++, d++)
        *d = *s;
    for (s = _rt_load, d = _rt_start; d < _rt_end; s++, d++)
        *d = *s;                                /* flash driver code that must run from RAM, then the second core's
                                                 * waiting loop (.c1_text, app.ld) */
    fm1_mailbox_clear();
    fm1_guard_enable(FM1_GUARD_STACK | FM1_GUARD_WRITE | FM1_GUARD_BUS | FM1_GUARD_PC);
    fm1_boot.p3_rst = (uint8_t)p3;
    fm1_boot.rst_src = src;
    fm1_boot.wdt_con = (uint8_t)wdt;
    fm1_main();
    for (;;)
        ;
}
