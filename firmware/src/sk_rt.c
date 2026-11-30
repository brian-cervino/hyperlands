/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 SK (Off World): the 64-bit divides the compiler may call at -O2 (tools/build.py OPT), which the chip's runtime
 * lacks (at -Os JieLi's clang inlines them). Restoring long division, exact; rare (set-up code, a note's start). */
static uint64_t sk_udivmod64(uint64_t n, uint64_t d, uint64_t *rem)
{
    uint64_t q = 0, r = 0;
    int i;
    if (!d) {
        if (rem)
            *rem = n;
        return ~0ull;
    }
    for (i = 63; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) {
            r -= d;
            q |= 1ull << i;
        }
    }
    if (rem)
        *rem = r;
    return q;
}
__attribute__((used, noinline)) uint64_t __udivdi3(uint64_t n, uint64_t d) { return sk_udivmod64(n, d, 0); }
__attribute__((used, noinline)) uint64_t __umoddi3(uint64_t n, uint64_t d)
{
    uint64_t r;
    sk_udivmod64(n, d, &r);
    return r;
}
__attribute__((used, noinline)) int64_t __divdi3(int64_t n, int64_t d)
{
    uint64_t q = sk_udivmod64(n < 0 ? 0ull - (uint64_t)n : (uint64_t)n, d < 0 ? 0ull - (uint64_t)d : (uint64_t)d, 0);
    return (n < 0) != (d < 0) ? (int64_t)(0ull - q) : (int64_t)q;
}
__attribute__((used, noinline)) int64_t __moddi3(int64_t n, int64_t d)
{
    uint64_t r;
    sk_udivmod64(n < 0 ? 0ull - (uint64_t)n : (uint64_t)n, d < 0 ? 0ull - (uint64_t)d : (uint64_t)d, &r);
    return n < 0 ? (int64_t)(0ull - r) : (int64_t)r;
}
