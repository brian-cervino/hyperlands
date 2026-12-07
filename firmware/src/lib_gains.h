/* SPDX-License-Identifier: GPL-3.0-only */
/* the library's levels, dB (P_SGAIN), by factory place, for the banks kept whole (FM6's eight; Caravel's DRONE and ENSEMB when built): tools/trim_banks.py */
static const int8_t DRONE_LIBGAIN[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
static const int8_t ENS_LIBGAIN[14] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
static const int8_t FM6_LIBGAIN[8] = {-3, -6, -8, -6, -7, -6, -9, -8};   /* (FM6's eight: OW_PATCHES) */
static const int8_t MD_LIBGAIN[12] = {-4, -6, -9, -5, -7, -5, -3, -4, -7, -1, 9, -1};   /* (MONO's twelve: eng_mono.c) */
static const int8_t OBV_LIBGAIN[17] = {1, 5, -3, -1, -3, -2, -6, -9, -5, -3, -11, -4, -3, 5, 9, -4, -3};   /* (OBERVAVE's: obv_lib.h, tools/gen_obv_lib.py) */
