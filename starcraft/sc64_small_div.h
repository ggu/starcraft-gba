/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC64_SMALL_DIV_H
#define SC64_SMALL_DIV_H

#include <stdint.h>

/* Thumb code on the ARM7TDMI has no long multiply, so the compiler turns
 * every division, even by a constant, into a library call. These helpers
 * give C's truncating quotient for any int numerator and a constant
 * divisor d in 1..1024. When |n| < 32768 they use a 32-bit reciprocal
 * multiply: with s = 15 + ceil(log2 d) and m = floor(2^s / d) + 1, the
 * error term |n| * (m * d - 2^s) stays below 2^s and |n| * m below 2^32,
 * so (|n| * m) >> s is floor(|n| / d). Larger numerators take the division
 * itself. tests/sc64_small_div.c checks every numerator of the fast range
 * against C division for each divisor in 1..1024. */
#define SC64_DIV_CEIL_LOG2(d) \
    ((d) <= 1u ? 0u : (d) <= 2u ? 1u : (d) <= 4u ? 2u : (d) <= 8u ? 3u : \
     (d) <= 16u ? 4u : (d) <= 32u ? 5u : (d) <= 64u ? 6u : (d) <= 128u ? 7u : \
     (d) <= 256u ? 8u : (d) <= 512u ? 9u : 10u)
#define SC64_DIV_SHIFT(d) (15u + SC64_DIV_CEIL_LOG2(d))
#define SC64_DIV_MULT(d) (((uint32_t)1u << SC64_DIV_SHIFT(d)) / (d) + 1u)

static inline __attribute__((always_inline)) unsigned
sc64_udiv_small(unsigned n, unsigned d)
{
    if (n < 32768u)
        return (n * SC64_DIV_MULT(d)) >> SC64_DIV_SHIFT(d);
    return n / d;
}

static inline __attribute__((always_inline)) int
sc64_sdiv_small(int n, unsigned d)
{
    if (n >= 0) {
        if (n < 32768) return (int)(((unsigned)n * SC64_DIV_MULT(d)) >> SC64_DIV_SHIFT(d));
    } else if (n > -32768) {
        return -(int)(((unsigned)-n * SC64_DIV_MULT(d)) >> SC64_DIV_SHIFT(d));
    }
    return n / (int)d;
}

/* floor(256 * a / b) for a < b, by eight restoring steps: each partial
 * remainder stays below 2b, so b may be any nonzero 32-bit value below
 * 2^31. Otherwise the division itself runs. */
static inline unsigned
sc64_udiv_fraction256(uint32_t a, uint32_t b)
{
    if (a >= b || b >= 0x80000000u) return a * 256u / b;
    unsigned q = 0;
    for (int bit = 0; bit < 8; ++bit) {
        a <<= 1;
        q <<= 1;
        if (a >= b) { a -= b; q |= 1u; }
    }
    return q;
}

/* min(n / d, 2) for d > 0, by comparison with one and two divisors. */
static inline uint32_t
sc64_udiv_clamp2(uint32_t n, uint32_t d)
{
    if (n < d) return 0;
    return n - d < d ? 1u : 2u;
}

#endif
