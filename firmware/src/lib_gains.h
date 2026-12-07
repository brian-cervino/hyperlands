/* SPDX-License-Identifier: GPL-3.0-only */
/* the library's levels, dB (P_SGAIN), by factory place, for the banks kept whole (FM6's eight; Caravel's DRONE and ENSEMB when built): tools/trim_banks.py */
static const int8_t DRONE_LIBGAIN[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
static const int8_t ENS_LIBGAIN[14] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
static const int8_t FM6_LIBGAIN[8] = {-2, -6, -7, -7, -7, -7, -10, -7};   /* (FM6's eight: OW_PATCHES) */
static const int8_t MD_LIBGAIN[12] = {-3, -5, -6, -4, -7, -4, -2, -4, -5, 0, 9, -1};   /* (MONO's twelve: eng_mono.c) */
