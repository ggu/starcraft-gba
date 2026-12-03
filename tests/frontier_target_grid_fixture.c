/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>

#define SC_FRONTIER_TARGET_VERIFY
#include "../starcraft/game.c"

static unsigned random_state = 17;

static unsigned random_value(void)
{
    random_state = random_state * 1664525u + 1013904223u;
    return random_state >> 8;
}

static void prepare_lists(void)
{
    for (int owner = 0; owner < 5; ++owner)
        target_unit_head[owner] = target_building_head[owner] = -1;
    for (int i = MAX_UNITS - 1; i >= 0; --i) {
        if (!u[i].alive) continue;
        target_unit_next[i] = target_unit_head[u[i].owner];
        target_unit_head[u[i].owner] = i;
    }
    for (int i = MAX_BUILDINGS - 1; i >= 0; --i) {
        if (!b[i].alive) continue;
        target_building_next[i] = target_building_head[b[i].owner];
        target_building_head[b[i].owner] = i;
    }
    target_lists_valid = 1;
    frontier_target_grid_begin();
}

static void check_ties_and_edges(void)
{
    memset(u, 0, sizeof u);
    memset(b, 0, sizeof b);
    memset(visible, 1, sizeof visible);
    frontier_cpu_team = 0;
    skirmish_bots = 3;
    for (int i = 0; i < 2; ++i) {
        u[i].alive = 1;
        u[i].owner = ENEMY;
        u[i].x = i ? 65 : 63;
        u[i].y = 64;
    }
    b[0].alive = 1;
    b[0].owner = ENEMY;
    b[0].x = 64;
    b[0].y = 65;
    prepare_lists();
    assert(frontier_target_grid_active && nearest_enemy(64,64,SIDE,2) == 0);
    assert(nearest_enemy(64,64,SIDE,1) == -1);
    frontier_target_cross(&u[0], 127, 127);
    u[0].x = 127;
    u[0].y = 127;
    assert(nearest_enemy(64,64,SIDE,2) == 1);
    u[1].alive = 0;
    assert(nearest_enemy(64,64,SIDE,2) == MAX_UNITS);
    frontier_target_cross(&u[0], 1024, 127);
    assert(!frontier_target_grid_active);
    u[0].x = 1024;
    prepare_lists();
    assert(!frontier_target_grid_active && nearest_enemy(64,64,SIDE,2) == MAX_UNITS);
}

int main(void)
{
    static const int players[] = {SIDE, ENEMY, RESCUABLE, 4};
    check_ties_and_edges();
    for (unsigned fixture = 0; fixture < 256; ++fixture) {
        frontier_cpu_team = fixture & 1u;
        for (int i = 0; i < MAX_UNITS; ++i) {
            u[i].alive = random_value() % 3 != 0;
            u[i].owner = players[random_value() % 4];
            u[i].x = random_value() % WORLD_W;
            u[i].y = random_value() % WORLD_H;
        }
        for (int i = 0; i < MAX_BUILDINGS; ++i) {
            b[i].alive = random_value() % 3 != 0;
            b[i].owner = players[random_value() % 4];
            b[i].x = random_value() % WORLD_W;
            b[i].y = random_value() % WORLD_H;
        }
        for (int i = 0; i < MAP_CELLS; ++i)
            SC64_GRID_SET(visible, i, random_value() & 1u);
        prepare_lists();
        assert(frontier_target_grid_active);
        for (int i = 0; i < 32; ++i) {
            int x = random_value() % WORLD_W, y = random_value() % WORLD_H;
            int owner = players[random_value() % 4], radius = 1 + random_value() % 128;
            (void)nearest_enemy(x, y, owner, radius);
            int slot = random_value() % MAX_UNITS;
            if (u[slot].alive) {
                frontier_target_cross(&u[slot], x, y);
                u[slot].x = x;
                u[slot].y = y;
            }
        }
    }
    puts("Frontier target grid matches legacy scans across 8,192 queries");
}
