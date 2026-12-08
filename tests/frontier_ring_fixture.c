/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include "gba.h"

static u8 expected[240 * 160];

static void poison(void)
{
    gfx_begin(C_PURPLE);
    gfx_rect(91, 15, 31, 113, C_TERRAN);
    gfx_rect(1, 20, 28, 81, C_SILVER);
}

int main(void)
{
    static const int xs[] = {-8,-5,-4,-1,0,1,4,5,6,90,91,92,93,111,112,231,232,233,234,235,236,239,240,244,247};
    static const int ys[] = {8,9,11,12,13,14,15,16,25,28,48,62,113,114,115,116,117,118,119,120,124,127};
    static const u8 half[] = {5,4,4,2};
    gba_init();
    for (unsigned y = 0; y < sizeof ys / sizeof ys[0]; ++y)
        for (unsigned x = 0; x < sizeof xs / sizeof xs[0]; ++x) {
            poison();
            gfx_ellipse_outline_rows(xs[x], ys[y], half, 3, 12, 120, C_GREEN);
            for (int row = 0; row < 160; ++row)
                for (int col = 0; col < 240; ++col)
                    expected[row * 240 + col] = gfx_test_pixel(col, row);
            for (int painter = 0; painter < 2; ++painter) {
                poison();
                if (painter) gfx_frontier_unit_ring_rows(xs[x], ys[y], C_GREEN);
                else gfx_frontier_unit_ring(xs[x], ys[y], C_GREEN);
                for (int row = 0; row < 160; ++row)
                    for (int col = 0; col < 240; ++col)
                        if (expected[row * 240 + col] != gfx_test_pixel(col, row)) {
                            fprintf(stderr, "ring %d mismatch at center %d,%d pixel %d,%d\n",
                                    painter, xs[x], ys[y], col, row);
                            return 1;
                        }
            }
        }
    puts("Frontier fixed ring matches the original painter");
    return 0;
}
