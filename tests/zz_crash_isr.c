/* SPDX-License-Identifier: GPL-3.0-only */
/* zz_crash.c's interrupts: compiled without the coverage flag, so it never calls itself */
#include <stdint.h>
#include <stdlib.h>
extern int zz_can(void);
extern void zz_isr(void);
static uint32_t left = 500, r = 88172645u, on;
void zz_cov_seed(uint32_t s) { r = s * 2654435761u + 1u; on = 1; }
void __sanitizer_cov_trace_pc_guard_init(uint32_t *a, uint32_t *b) { (void)a; (void)b; }
void __sanitizer_cov_trace_pc_guard(uint32_t *g)
{
    static int busy;
    (void)g;
    if (!on || busy || --left) return;
    r ^= r << 13; r ^= r >> 17; r ^= r << 5;
    left = 1u + (r >> 3) % (r & 1u ? 400u : 20000u);
    busy = 1;
    if (zz_can()) zz_isr();
    busy = 0;
}
