/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>

#define SC_FRONTIER_TARGET_VERIFY
/* Trap on any mirror read that differs from the actor record. */
#define SC_FRONTIER_ACTOR_XY_VERIFY
#include "../starcraft/game.c"

static unsigned random_state = 17;

static unsigned random_value(void)
{
    random_state = random_state * 1664525u + 1013904223u;
    return random_state >> 8;
}

static void prepare_lists(void)
{
    int unit_head[5], building_head[5];
    s16 unit_next[MAX_UNITS], building_next[MAX_BUILDINGS];
    for (int owner = 0; owner < 5; ++owner)
        unit_head[owner] = building_head[owner] = -1;
    for (int i = MAX_UNITS - 1; i >= 0; --i) {
        if (!u[i].alive) continue;
        unit_next[i] = unit_head[u[i].owner];
        unit_head[u[i].owner] = i;
    }
    for (int i = MAX_BUILDINGS - 1; i >= 0; --i) {
        if (!b[i].alive) continue;
        building_next[i] = building_head[b[i].owner];
        building_head[b[i].owner] = i;
    }
    /* update_orders() refreshes the position mirror before the grid. */
    sc64_unit_buckets_begin();
    frontier_target_grid_begin();
    assert(target_lists_valid);
    assert(memcmp(unit_head, target_unit_head, sizeof unit_head) == 0);
    assert(memcmp(building_head, target_building_head, sizeof building_head) == 0);
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive) assert(unit_next[i] == target_unit_next[i]);
    for (int i = 0; i < MAX_BUILDINGS; ++i)
        if (b[i].alive) assert(building_next[i] == target_building_next[i]);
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
    /* A death inside update_orders() comes from hit_target(). */
    u[1].alive = 0;
    FRONTIER_ACTOR_XY_KILL(1);
    assert(nearest_enemy(64,64,SIDE,2) == MAX_UNITS);
    frontier_target_cross(&u[0], 1024, 127);
    assert(!frontier_target_grid_active);
    u[0].x = 1024;
    prepare_lists();
    assert(!frontier_target_grid_active && nearest_enemy(64,64,SIDE,2) == MAX_UNITS);
    u[0].owner = 5;
    sc64_unit_buckets_begin();
    frontier_target_grid_begin();
    assert(!target_lists_valid && !frontier_target_grid_active);
    assert(nearest_enemy(64,64,SIDE,2) == MAX_UNITS);
    u[0].owner = ENEMY;
    u[0].x = 127;
    prepare_lists();
    assert(target_lists_valid && frontier_target_grid_active);
}

static void check_snapshot_reuse(void)
{
    memset(u, 0, sizeof u);
    memset(b, 0, sizeof b);
    memset(visible, 1, sizeof visible);
    skirmish_bots = 3;
    frontier_cpu_team = 0;
    sc64_ai_init(&skirmish_ai[0], ENEMY, ENEMY, 100, 0, 0, 20);
    u[0].alive = 1;
    u[0].owner = RESCUABLE;
    u[0].x = 48;
    u[0].y = 48;
    prepare_lists();
    assert(nearest_enemy(48, 48, ENEMY, 16) == 0);
    u32 previous = frontier_target_generation;
    target_lists_valid = 0;
    u[0].x = 49;
    prepare_lists();
    assert(frontier_target_generation == previous);
    frontier_target_cross(&u[0], 65, 48);
    u[0].x = 65;
    assert(frontier_target_generation != previous);
    previous = frontier_target_generation;
    target_lists_valid = 0;
    prepare_lists();
    assert(frontier_target_generation == previous);
    sc64_ai_set_relation(&skirmish_ai[0], RESCUABLE, SC64_AI_REL_ALLY);
    prepare_lists();
    assert(frontier_target_generation != previous);
    assert(nearest_enemy(65, 48, ENEMY, 16) == -1);
    previous = frontier_target_generation;
    u[0].alive = 0;
    prepare_lists();
    assert(frontier_target_generation != previous);
    previous = frontier_target_generation;
    b[0].alive = 1;
    b[0].owner = SIDE;
    b[0].x = 64;
    b[0].y = 48;
    prepare_lists();
    assert(frontier_target_generation != previous);
    assert(nearest_enemy(65, 48, ENEMY, 16) == MAX_UNITS);
}

int main(void)
{
    static const int players[] = {SIDE, ENEMY, RESCUABLE, 4};
    check_ties_and_edges();
    check_snapshot_reuse();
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
