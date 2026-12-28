/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* FELUCCA memory map.
 * Code + constants execute in place from XIP (app.bin offset 0 = 0x02000120).
 * 0x01C00000..0x01C06000 holds .ram_text (code that must run while the flash
 * is busy: the flash driver), then .c1_text in it (the second core's waiting loop, bsp/chip/fm1_cpu1.h: an idle core 1 never
 * fetches from the flash); Hyperlands (Dec 9) takes 0x01C06000..0x01C08000 too (kept for RAM-run debug before).
 * RAM  : .data/.bss (72 KiB): what the audio and key-scan interrupts touch, small variables
 * POOL : big zero-initialised buffers (FX lines, canvases, the parts' engine memory, the main loop's work
 *        buffers), section .pool. The same SRAM: the RAM / POOL boundary only splits the budget (1.5: 96 / 336
 *        KiB -> 72 / 360 KiB); tools/build.py reads both lengths from here
 * STACKS with 256-byte guard bands; NOINIT survives resets and UBOOT entry.
 * 0x01C7FD50.. is reserved: boot_info, boot-state mailbox, vector table. */
MEMORY
{
    XIP    (rx)  : ORIGIN = 0x02000120, LENGTH = 0x8DFBC
    RAMTEXT (rwx): ORIGIN = 0x01C00000, LENGTH = 0x11C00   /* (Hyperlands, Dec 9: + the 8 KiB kept for RAM-run debug: PROPHET's
                                                           * render runs from RAM, eng_p600.c; Dec 10: + 12 KiB from the
                                                           * POOL, the retired 8-line reverb's lines: the per-part render
                                                           * path, .ram_audio, core.h OW_RA. crt0's start-up words at
                                                           * 0x01C07F20 are written before the copy, read by nothing) */
    RAM    (rwx) : ORIGIN = 0x01C11C00, LENGTH = 0xAE00      /* (Hyperlands, Dec 16: RAMTEXT + 28 KiB for the rest of the sound's
                                                           * code, the CPU audit's two cores: 12 KiB of .bss's spare (55 KB used)
                                                           * and 16 KiB of the pool's (331 KB used)) */
    POOL   (rw)  : ORIGIN = 0x01C1CA00, LENGTH = 0x57600   /* (Dec 27: + 8 KiB of .bss, the song-clear copy moved out; then + 7.5 KiB
                                                           * more of .bss's spare and 1 KiB of RAMTEXT's: an echo line a
                                                           * drum track, 12 drum voices; Dec 28: + the unused sample
                                                           * table's 1 KiB, each drum's own step settings) */
    NOINIT (rw)  : ORIGIN = 0x01C7C000, LENGTH = 0x3D50
}
SECTIONS
{
    .text : { KEEP(*(.text.crt0)) *(.text*) *(.rodata*) . = ALIGN(4); _etext = .; } > XIP
    .ram_text : { _rt_start = .; KEEP(*(.ram_text*)) . = ALIGN(4);
                  _ra_start = .; KEEP(*(.ram_audio*)) . = ALIGN(4); _ra_end = .;
                  _c1_start = .; KEEP(*(.c1_text*)) . = ALIGN(4); _c1_end = .; _rt_end = .; } > RAMTEXT AT > XIP
    _rt_load = LOADADDR(.ram_text);
    .data : { . = ALIGN(4); _data_start = .; *(.data*) *(.sdata*) . = ALIGN(4); _data_end = .; } > RAM AT > XIP
    _data_load = LOADADDR(.data);
    .bss (NOLOAD) : { _bss_start = .; *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); _bss_end = .; } > RAM
    .pool (NOLOAD) : { _pool_start = .; *(.pool*) . = ALIGN(4); _pool_end = .; } > POOL
    .noinit (NOLOAD) : { *(.noinit*) } > NOINIT
    _guard0 = 0x01C74000; _ustack_lo = 0x01C74100; _ustack_top = 0x01C7A000;
    _guard1 = 0x01C7A000; _sstack_lo = 0x01C7A100; _sstack_top = 0x01C7C000;
    /DISCARD/ : { *(.comment) *(.note*) }
}
