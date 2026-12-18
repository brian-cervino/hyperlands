/* SPDX-License-Identifier: GPL-3.0-only */
/* the library's levels, dB (P_SGAIN), by factory place, for the banks kept whole (FM6's eight; Caravel's DRONE and ENSEMB when built): tools/trim_banks.py */
static const int8_t DRONE_LIBGAIN[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
static const int8_t ENS_LIBGAIN[14] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
static const int8_t FM6_LIBGAIN[8] = {0, -8, -6, -4, -7, -7, -10, -7};   /* (FM6's eight: OW_PATCHES) */
static const int8_t MD_LIBGAIN[21] = {-2, -4, -6, 0, 0, -3, -1, -2, -3, 2, 0, 0, -3, -3, -3, -1, -4, -1, 0, -7, -6};   /* (MONO's: eng_mono.c MD_PRESETS) */
static const int8_t OBV_LIBGAIN[20] = {-4, -12, -7, -1, -2, -4, -11, -11, -8, -7, -12, -7, -6, 3, 9, -6, -11, -11, -14, -7};   /* (OBERVAVE's: obv_lib.h, tools/gen_obv_lib.py) */
