/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Exhaustive checks of the division-free helpers used by the death-effect
 * painter (starcraft/sc64_small_div.h, sc64_death_vfx_render.h). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../starcraft/sc64_small_div.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { if (failures++ < 20) { printf(__VA_ARGS__); putchar('\n'); } } } while (0)

/* The divisor is a template parameter in the game: instantiate it so the
 * reciprocal is a compile-time constant there and here. */
#define DIVISORS(X) X(3) X(5) X(6) X(96) X(160) X(176) X(255) X(384) X(400) X(768)

#define CHECK_CONSTANT(D) \
    for (int n = -70000; n <= 70000; ++n) \
        CHECK(sc64_sdiv_small(n, D) == n / D, "sdiv %d / %d", n, D); \
    for (unsigned n = 0; n <= 70000u; ++n) \
        CHECK(sc64_udiv_small(n, D) == n / D, "udiv %u / %d", n, D);

/* Every divisor 1..1024 through a non-inlined copy: the fast path must hold
 * for every numerator below 32768 in magnitude, and the fallback beyond. */
static __attribute__((noinline)) int sdiv_runtime(int n, unsigned d)
{
    uint32_t s = 15u + SC64_DIV_CEIL_LOG2(d), m = ((uint32_t)1u << s) / d + 1u;
    if (n >= 0 && n < 32768) return (int)(((unsigned)n * m) >> s);
    if (n < 0 && n > -32768) return -(int)(((unsigned)-n * m) >> s);
    return n / (int)d;
}

static uint32_t stage_original(uint32_t age, uint32_t total)
{
    if (!total) return 2;
    uint32_t s = age * 3u / total;
    return s > 2u ? 2 : s;
}

static uint32_t stage_compare(uint32_t age, uint32_t total)
{
    if (!total) return 2;
    return sc64_udiv_clamp2(age * 3u, total);
}

int main(void)
{
    DIVISORS(CHECK_CONSTANT)
    for (unsigned d = 1; d <= 1024; ++d) {
        uint32_t s = 15u + SC64_DIV_CEIL_LOG2(d), m = ((uint32_t)1u << s) / d + 1u;
        CHECK((uint64_t)32767u * m < ((uint64_t)1 << 32), "product overflow for %u", d);
        for (int n = -40000; n <= 40000; ++n)
            CHECK(sdiv_runtime(n, d) == n / (int)d, "runtime sdiv %d / %u", n, d);
    }
    /* floor(256a/b) for every a < b with b < 4096, then sampled large b. */
    for (uint32_t b = 1; b < 4096; ++b)
        for (uint32_t a = 0; a < b; ++a)
            CHECK(sc64_udiv_fraction256(a, b) == a * 256u / b, "fraction %u/%u", a, b);
    srand(7);
    for (int i = 0; i < 5000000; ++i) {
        uint32_t b = ((uint32_t)rand() << 16 ^ (uint32_t)rand()) % 0x7fffffffu + 1u;
        uint32_t a = (uint32_t)(((uint64_t)((uint32_t)rand() << 16 ^ (uint32_t)rand()) * b) >> 32);
        CHECK(sc64_udiv_fraction256(a, b) == (uint32_t)(((uint64_t)a * 256u) / b), "fraction %u/%u", a, b);
    }
    /* Remnant stage: every age and total below 2^12, the wrap boundaries,
     * and sampled 32-bit pairs. */
    for (uint32_t t = 0; t < 4096; ++t)
        for (uint32_t a = 0; a < 4096; ++a)
            CHECK(stage_original(a, t) == stage_compare(a, t), "stage %u/%u", a, t);
    for (int i = 0; i < 5000000; ++i) {
        uint32_t a = (uint32_t)rand() << 17 ^ (uint32_t)rand(), t = (uint32_t)rand() << 17 ^ (uint32_t)rand();
        if (i & 1) a = 0x55555555u + (uint32_t)(i % 7) - 3u;
        CHECK(stage_original(a, t) == stage_compare(a, t), "stage %u/%u", a, t);
    }
    for (uint32_t d = 1; d < 3000; ++d)
        for (uint32_t n = 0; n < 9000; ++n)
            CHECK(sc64_udiv_clamp2(n, d) == (n / d > 2u ? 2u : n / d), "clamp2 %u/%u", n, d);
    for (int i = 0; i < 5000000; ++i) {
        uint32_t n = (uint32_t)rand() << 17 ^ (uint32_t)rand(), d = ((uint32_t)rand() << 17 ^ (uint32_t)rand()) | 1u;
        if (i & 1) d >>= (i >> 1) % 31;
        if (!d) d = 1;
        CHECK(sc64_udiv_clamp2(n, d) == (n / d > 2u ? 2u : n / d), "clamp2 %u/%u", n, d);
    }
    if (failures) { printf("sc64_small_div: %d failures\n", failures); return 1; }
    puts("sc64_small_div: all checks passed");
    return 0;
}
