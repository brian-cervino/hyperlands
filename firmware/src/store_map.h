/* SPDX-License-Identifier: GPL-3.0-only */
/* Where everything the firmware saves goes in the flash, per board. The FM-1's places are the ones it has always had (what
 * each is: storage.c); the SMK-37's are the BOARD_SMK37 half. The SMK-37 has the same 1 MiB part, cut up differently: its
 * factory calibration (0xC0000..0xC1FFF), the maker's resources (0xF4000..0xFDFFF) and the chip's key (0xFF000..) lie
 * where the FM-1 keeps songs and settings, so no FM-1 address may be used there. Every write also goes through ST_OK
 * (storage_hw.c) and the flash driver's own list (bsp-smk37/boards/smk37/fm1_flash.h); tests/smk_store_test.c walks
 * them all. */
#pragma once
#ifndef BOARD_SMK37
#define BOARD_SMK37 0                          /* tools/build.py BOARD=smk37: the M-VAVE SMK-37 */
#endif

#if !BOARD_SMK37
#define SM_SETTINGS(c) (0xFC000u + (c) * 0x1000u)      /* the settings, copy A / B */
#define SM_UPFM6(c) ((c) ? 0xFE000u : 0x9F000u)        /* user presets 1..32: their FM6 patches */
#define SM_AUTO_HL 0xE5000u                            /* the last session: Hyperlands' .. */
#define SM_AUTO 0xDA000u                               /* .. and another style's */
#define SM_UPRESET0 0xDC000u                           /* user presets 1..32: two pairs */
#define SM_UPRESET2 0xC8000u                           /* .. 33..128: six pairs, then three pairs of FM6 patches */
#define SM_PROJECTS 0x97000u                           /* Felucca's four projects, four pairs */
#define SM_VBANK 0xE7000u                              /* the FM6 voice bank */
#define SM_SONGS_OLD 0x97000u                          /* songs before Dec 16 (8 sectors) */
#define SM_SONGS 0xA0000u                              /* songs: 40 sectors */
#else
/*   0x9D000 0x9E000    FM6 patches of user presets 1..32        0xB1000..0xB4FFF   user presets 97..128
 *   0x9F000            the FM6 voice bank                       0xB5000..0xBAFFF   FM6 patches of 33..128
 *   0xA0000            free                                     0xBB000..0xBFFFF   an update's staging (ota.c)
 *   0xA1000 0xA2000    the last session                         0xC2000..0xE9FFF   songs: 40 sectors
 *   0xA3000..0xAEFFF   user presets 1..96                       0xEA000            the maker's mark: erased once, never written
 *   0xAF000            whose all this is (SM_OWNER)             0xEB000 0xEC000    the settings
 *   0xB0000            the maker's own data: left alone         0xED000..0xF3FFF   free
 * Up to 0xBFFFF a sector's bytes at 0xF00 must not read as an update record (SM_REC_AT): the update loader clears those. */
#define SM_SETTINGS(c) (0xEB000u + (c) * 0x1000u)
#define SM_UPFM6(c) (0x9D000u + (c) * 0x1000u)
#define SM_AUTO_HL 0xA1000u                            /* (one firmware's things at a time here: SM_OWNER) */
#define SM_AUTO 0xA1000u
#define SM_UPRESET0 0xA3000u
#define SM_UPRESET(o, c) (((o) < 4u ? 0xA7000u + (o) * 0x2000u : 0xB1000u + ((o) - 4u) * 0x2000u) + (c) * 0x1000u)
                                                       /* (o: OBJ_UPRESET2's six pairs, then OBJ_UPFM6B's three) */
#define SM_VBANK 0x9F000u
#define SM_SONGS 0xC2000u
#define SM_OWNER 0xAF000u                              /* "SMK37DATA" and the firmware's own three letters, zeros to 16 */
#define SM_STOCK_MARK 0xEA000u                         /* "usrdata" at its end: the maker's firmware takes 0xC2000.. for its
                                                        * own while it is there, and makes them new when it is not */
#define SM_REC_LO 0x9D000u                             /* where the update loader looks for its records .. */
#define SM_REC_HI 0xC0000u
#define SM_REC_AT 0xF00u                               /* .. in each sector */
#endif
