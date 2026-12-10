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

/* Adversarial layouts for the two-pass query: actors packed around the
 * query point on a lattice (many equal distances, units and buildings
 * tied), at the map's edges and corners, exactly on and just past the
 * square's sides, and killed inside the update (the dead mirror entry). */
static void check_dense_ties(void)
{
    static const int players[] = {SIDE, ENEMY, RESCUABLE, 4};
    static const int corners[][2] = {{0, 0}, {WORLD_W - 1, 0}, {0, WORLD_H - 1},
                                     {WORLD_W - 1, WORLD_H - 1}, {512, 0}, {0, 512},
                                     {WORLD_W - 1, 300}, {300, WORLD_H - 1}};
    unsigned queries = 0;
    for (unsigned fixture = 0; fixture < 512; ++fixture) {
        frontier_cpu_team = fixture & 1u;
        int cx, cy;
        if (fixture & 2u) {
            cx = corners[(fixture >> 2) % 8][0];
            cy = corners[(fixture >> 2) % 8][1];
        } else {
            cx = random_value() % WORLD_W;
            cy = random_value() % WORLD_H;
        }
        int pitch = 1 + random_value() % 24;
        for (int i = 0; i < MAX_UNITS + MAX_BUILDINGS; ++i) {
            int x = cx + pitch * ((int)(random_value() % 17) - 8);
            int y = cy + pitch * ((int)(random_value() % 17) - 8);
            if (random_value() % 4 == 0) {
                /* Exactly on, or one past, a side of a radius-r square. */
                int r = 1 + random_value() % 128, side = random_value() % 4;
                int off = (int)(random_value() % 2);
                x = cx + (side == 0 ? r - 1 + off : side == 1 ? -(r - 1 + off) : (int)(random_value() % 64) - 32);
                y = cy + (side == 2 ? r - 1 + off : side == 3 ? -(r - 1 + off) : (int)(random_value() % 64) - 32);
            }
            x = limit(x, 0, WORLD_W - 1);
            y = limit(y, 0, WORLD_H - 1);
            int alive = random_value() % 5 != 0, owner = players[random_value() % 4];
            if (i < MAX_UNITS) {
                u[i].alive = alive; u[i].owner = owner; u[i].x = x; u[i].y = y;
            } else {
                b[i - MAX_UNITS].alive = alive; b[i - MAX_UNITS].owner = owner;
                b[i - MAX_UNITS].x = x; b[i - MAX_UNITS].y = y;
            }
        }
        for (int i = 0; i < MAP_CELLS; ++i)
            SC64_GRID_SET(visible, i, random_value() % 4 != 0);
        prepare_lists();
        assert(frontier_target_grid_active);
        for (int i = 0; i < 32; ++i) {
            int x = limit(cx + (int)(random_value() % 33) - 16, 0, WORLD_W - 1);
            int y = limit(cy + (int)(random_value() % 33) - 16, 0, WORLD_H - 1);
            int owner = players[random_value() % 4];
            int radius = (i & 3) == 0 ? 128 : 1 + random_value() % 128;
            (void)nearest_enemy(x, y, owner, radius);
            ++queries;
            int slot = random_value() % MAX_UNITS;
            if (u[slot].alive && random_value() % 3 == 0) {
                /* A death inside update_orders(): the unit stays listed. */
                u[slot].alive = 0;
                FRONTIER_ACTOR_XY_KILL(slot);
            }
        }
    }
    printf("Frontier target grid matches legacy scans across %u dense and edge queries\n", queries);
}

int main(void)
{
    static const int players[] = {SIDE, ENEMY, RESCUABLE, 4};
    check_ties_and_edges();
    check_snapshot_reuse();
    check_dense_ties();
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
