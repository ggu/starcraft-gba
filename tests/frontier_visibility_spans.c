/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../starcraft/game.c"

static void add_reference(u8 *reference, int x, int y, int radius, int extent)
{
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
}

static void check_span(int x, int y, int radius, int extent)
{
    u8 reference[MAP_COLS * MAP_ROWS] = {0};
    u32 next[MAP_ROWS * 2];
    add_reference(reference, x, y, radius, extent);
    frontier_begin_visible(next);
    mark_visible_circle(x, y, radius, extent);
    frontier_finish_visible();
    assert(!memcmp(reference, visible, sizeof reference));
}

static void check_visible_updates(void)
{
    u8 reference[MAP_COLS * MAP_ROWS];
    memset(u, 0, sizeof u);
    memset(b, 0, sizeof b);
    b[0].alive = 1;
    b[0].owner = SIDE;
    b[0].type = B_COMMAND;
    b[0].x = b[0].y = 512;
    for (int tick = 0; tick < 64; ++tick) {
        int movement = tick / 3; /* Some consecutive unions are identical. */
        memset(reference, 0, sizeof reference);
        add_reference(reference, b[0].x, b[0].y, 112, 8);
        for (int slot = 0; slot < 12; ++slot) {
            Unit *q = &u[slot];
            q->alive = (movement + slot) % 5 != 0;
            q->owner = slot < 10 ? SIDE : ENEMY;
            q->type = slot & 1 ? U_SCV : U_MARINE;
            q->x = (500 + 11 * movement + 43 * slot) % WORLD_W;
            q->y = (78 * slot + 3 * movement) % WORLD_H;
            if (q->alive && q->owner == SIDE)
                add_reference(reference, q->x, q->y, q->type == U_SCV ? 56 : 72, 5);
        }
        if (tick == 24) {
            memset(visible, 7, sizeof visible);
            frontier_reset_exploration_cache();
        }
        update_exploration();
        assert(!memcmp(reference, visible, sizeof reference));
    }
    memset(u, 0, sizeof u);
    memset(b, 0, sizeof b);
    memset(reference, 0, sizeof reference);
    update_exploration();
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
    check_visible_updates();
    puts("Frontier visibility matches 49,152 circles and 65 successive unions");
    return 0;
}
