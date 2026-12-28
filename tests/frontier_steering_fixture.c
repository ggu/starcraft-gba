/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>

#include "../starcraft/game.c"

static const s8 dx[8] = {1,1,0,-1,-1,-1,0,1};
static const s8 dy[8] = {0,1,1,1,0,-1,-1,-1};
static u32 rng = 0x43d31e87u;
static unsigned random_below(unsigned limit)
{
    rng = rng * 1664525u + 1013904223u;
    return (rng >> 12) % limit;
}

static void compare_steps(const Unit *q, int speed)
{
    int mask = frontier_steer_mask(q, speed);
    int from = q->x / 16 + q->y / 16 * MAP_COLS;
    int best = -1, best_cost = 0x7fffffff;
    if (frontier_step_clear(q, q->x, q->y, mask) != unit_step_clear(q, q->x, q->y)) {
        fputs("stationary overlap mismatch\n", stderr);
        exit(1);
    }
    for (int dir = 0; dir < 8; ++dir) {
        int x = q->x + dx[dir] * speed, y = q->y + dy[dir] * speed;
        int clear = unit_step_clear(q, x, y);
        if (frontier_step_clear(q, x, y, mask) != clear) {
            fprintf(stderr, "intended heading mismatch at %d,%d speed %d\n", x, y, speed);
            exit(1);
        }
        if (mask >= 0 && (unsigned)x < WORLD_W && (unsigned)y < WORLD_H &&
            clear == !!(mask & (1 << dir))) {
            fprintf(stderr, "collision mismatch at %d,%d move origin %d,%d\n", x, y, q->x, q->y);
            exit(1);
        }
        int cost = dist2(x, y, q->path_x, q->path_y);
        if (cost < best_cost && is_traversable(x / 16, y / 16, from) && clear) {
            best = dir;
            best_cost = cost;
        }
    }
    if (frontier_steer_best(q, speed, from, dx, dy, mask) != best) {
        fprintf(stderr, "steer mismatch at %d,%d, speed %d, mask %d\n", q->x, q->y, speed, mask);
        exit(1);
    }
}

static void check_rank(void)
{
    for (int speed = 1; speed <= 2; ++speed)
        for (int y = -8; y <= 8; ++y)
            for (int x = -8; x <= 8; ++x)
                for (unsigned blocked = 0; blocked < 256; ++blocked) {
                    int best = -1, cost = 0x7fffffff;
                    for (int i = 0; i < 8; ++i) {
                        if (blocked & (1u << i)) continue;
                        int d = dist2(x, y, speed * dx[i], speed * dy[i]);
                        if (d < cost) { cost = d; best = i; }
                    }
                    if (frontier_rank_heading(blocked, 2*x, 2*y, speed) != best) {
                        fprintf(stderr, "rank mismatch %d,%d speed %d mask %u\n", x, y, speed, blocked);
                        exit(1);
                    }
                }
}

int main(void)
{
    check_rank();
    gba_init();
    path_grid_valid = 1;
    memset(path_walkable, 1, sizeof(path_walkable));
    u[0].alive = u[1].alive = 1;
    u[0].x = u[0].y = 510;
    u[0].path_x = 500;
    u[0].path_y = 520;
    for (int y = -8; y <= 8; ++y)
        for (int x = -8; x <= 8; ++x) {
            u[1].x = u[0].x + x;
            u[1].y = u[0].y + y;
            sc64_unit_buckets_begin();
            compare_steps(&u[0], 1);
            compare_steps(&u[0], 2);
        }

    for (int trial = 0; trial < 1536; ++trial) {
        int x = (int)random_below(WORLD_W), y = (int)random_below(WORLD_H);
        if (trial & 1) x = trial & 2 ? (int)random_below(8) : WORLD_W - 1 - (int)random_below(8);
        if (trial & 4) y = trial & 8 ? (int)random_below(8) : WORLD_H - 1 - (int)random_below(8);
        u[0].x = x;
        u[0].y = y;
        u[0].path_x = (int)random_below(WORLD_W);
        u[0].path_y = (int)random_below(WORLD_H);
        for (int i = 1; i < MAX_UNITS; ++i) {
            u[i].alive = random_below(4) != 0;
            u[i].x = limit(x + (int)random_below(27) - 13, 0, WORLD_W - 1);
            u[i].y = limit(y + (int)random_below(27) - 13, 0, WORLD_H - 1);
        }
        for (int i = 0; i < 24; ++i) {
            int col = limit((x / 16) + (int)random_below(5) - 2, 0, MAP_COLS - 1);
            int row = limit((y / 16) + (int)random_below(5) - 2, 0, MAP_ROWS - 1);
            SC64_GRID_SET(path_walkable, col + row * MAP_COLS, random_below(2));
        }
        sc64_unit_buckets_begin();
        compare_steps(&u[0], 1);
        compare_steps(&u[0], 2);
        int neighbor = 1 + (int)random_below(MAX_UNITS - 1);
        if (u[neighbor].alive) {
            u[neighbor].x = limit(x + (int)random_below(17) - 8, 0, WORLD_W - 1);
            u[neighbor].y = limit(y + (int)random_below(17) - 8, 0, WORLD_H - 1);
            sc64_unit_bucket_move(&u[neighbor]);
            compare_steps(&u[0], 1);
            compare_steps(&u[0], 2);
        }
        u[neighbor].alive = 0;
        compare_steps(&u[0], 1);
        sc64_unit_buckets_end();
        compare_steps(&u[0], 2);
        compare_steps(&u[0], 3);
    }
    puts("Frontier steering masks match legacy headings across live and fallback snapshots");
    return 0;
}
