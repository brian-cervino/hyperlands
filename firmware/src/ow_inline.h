/* SPDX-License-Identifier: GPL-3.0-only */
/* Hyperlands (Dec 10, the CPU audit): the per-part render path runs from RAM (core.h OW_RA), and a call from there to
 * the flash does not reach (the linker's 23-bit jump). The few one-line helpers it uses from Felucca-Engines (dsp.c,
 * felucca_tables.h: an upstream library, left untouched) are static inline, which the compiler may still emit out of
 * line in the flash. On the device, the library's own copies are renamed (fe_*) for the library's code, and ours, the
 * same arithmetic, always inlined, serve everything after engines.c. felucca.c includes this twice: before
 * felucca_tables.h (OW_INLINE_POST undefined: the renames), after engines.c (OW_INLINE_POST: our copies). The host
 * builds (FM1SK_RT 0) use the library's as they are */
#if FM1SK_RT
#ifndef OW_INLINE_POST
#define pitch_inc fe_pitch_inc
#define mulq15 fe_mulq15
#define mulq16 fe_mulq16
#define clamp fe_clamp
#define sine_i fe_sine_i
#define osc_sine fe_osc_sine
#define softclip fe_softclip
#else
#undef pitch_inc
#undef mulq15
#undef mulq16
#undef clamp
#undef sine_i
#undef osc_sine
#undef softclip
#define OW_AI static inline __attribute__((always_inline))
OW_AI uint32_t pitch_inc(uint32_t p)                   /* (felucca_tables.h's) */
{
    uint32_t i = p + 64u, o = (i * 21846u) >> 22;
    return PITCH_OCT[i - o * 192u] >> (10u - o);
}
OW_AI int32_t mulq15(int32_t a, int32_t b) { return (a * b) >> 15; }   /* (dsp.c's, as the ones below) */
OW_AI int32_t mulq16(int32_t a, uint32_t k)
{
    return (int32_t)(((a >> 16) * (int32_t)k) + (int32_t)(((uint32_t)(a & 0xFFFF) * k) >> 16));
}
OW_AI int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
OW_AI int32_t sine_i(uint32_t ph)
{
    uint32_t i = ph >> 22;
    int32_t a = SINE[i], b = SINE[(i + 1u) & 1023u];
    return a + (((b - a) * (int32_t)((ph >> 7) & 0x7FFFu)) >> 15);
}
OW_AI int32_t osc_sine(uint32_t ph) { return sine_i(ph); }
OW_AI int32_t softclip(int32_t x)
{
    int32_t a = x < 0 ? -x : x, i = a >> 8, y;
    if (i >= 256)
        y = TANH_Q15[256];
    else
        y = TANH_Q15[i] + (((TANH_Q15[i + 1] - TANH_Q15[i]) * (a & 255)) >> 8);
    return x < 0 ? -y : y;
}
#undef OW_AI
#endif
#endif
