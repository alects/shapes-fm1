/* SPDX-License-Identifier: MIT */
/* Fixed-point helpers. Angles are uint16 phases (65536 = one turn); sines are Q15. No floats anywhere in the core. */
#ifndef SH_FIX_H
#define SH_FIX_H
#include <stdint.h>
#include "sh_tables.h"

static inline int32_t sh_sin(uint16_t ph)              /* Q15, linear between the table's 1024 steps */
{
    uint32_t i = ph >> 6, f = ph & 63u;
    int32_t a = SH_SIN[i], b = SH_SIN[i + 1];
    return a + (((b - a) * (int32_t)f) >> 6);
}

static inline int32_t sh_cos(uint16_t ph) { return sh_sin((uint16_t)(ph + 16384u)); }

static inline uint32_t sh_isqrt(uint32_t v)            /* floor(sqrt(v)) */
{
    uint32_t r = 0, bit = 1u << 30;
    while (bit > v)
        bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

static inline int32_t sh_clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* 64-bit products, made out of line (sh_gfx.c). On the FM-1's pi32v2 core a 32 x 32 -> 64-bit multiply inlined among
 * 16-bit loads (a sine table's) now and then leaves a register a bit off and the firmware crashes; a product made in a
 * function of its own, used at once, is safe (felucca-bsp docs/CPU.md). Every 64-bit multiply in the core goes
 * through these; the hot loops that drew with them now stay in 32 bits. */
int64_t sh_m64(int64_t a, int64_t b);
uint64_t sh_mu64(uint64_t a, uint64_t b);

#endif
