/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../starcraft/game.c"

static void check_span(int x, int y, int radius, int extent)
{
    u8 reference[MAP_COLS * MAP_ROWS];
    /* Sentinel tiles check that a new circle only touches its own span. */
    for (unsigned cell = 0; cell < sizeof reference; ++cell)
        reference[cell] = cell % 17 == 1 ? 2 : 0;
    memcpy(visible, reference, sizeof reference);
    int center_col = x / 16, center_row = y / 16;
    for (int row = 0; row < MAP_ROWS; ++row) {
        int dy = row * 16 + 8 - y;
        if (abs(row - center_row) > extent) continue;
        for (int col = 0; col < MAP_COLS; ++col) {
            int dx = col * 16 + 8 - x;
            if (abs(col - center_col) <= extent && dx * dx + dy * dy <= radius * radius)
                reference[row * MAP_COLS + col] = 1;
        }
    }
    mark_visible_circle(x, y, radius, extent);
    assert(!memcmp(reference, visible, sizeof reference));
}

int main(void)
{
    const int axes[] = {-16, 0, 16, 496, 512, 992, 1008, 1024};
    for (unsigned x = 0; x < sizeof axes / sizeof *axes; ++x)
        for (unsigned y = 0; y < sizeof axes / sizeof *axes; ++y)
            for (int dx = 0; dx < 16; ++dx)
                for (int dy = 0; dy < 16; ++dy) {
                    check_span(axes[x] + dx, axes[y] + dy, 56, 5);
                    check_span(axes[x] + dx, axes[y] + dy, 72, 5);
                    check_span(axes[x] + dx, axes[y] + dy, 112, 8);
                }
    puts("Frontier visibility matches 49,152 circle cases");
    return 0;
}
