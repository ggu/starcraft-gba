/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Nearest-enemy dispatch for the shared engine. Included by game.c. */
#if defined(SC64_Z7_SCOURGE_COMBAT) && defined(SC64_UNARMED_QUERY_SKIP)
#if defined(SC64_Z7_ARMED_TABLE_PROBE) && defined(SC64_COMBAT_FACT_TABLE_PROBE)
#include "sc64_combat_facts.h"
#endif
/* Share the expanded ground/air lookup from ROM in the larger Z7 build. */
static int __attribute__((noinline))
sc64_z7_unit_has_weapon(int type)
{
#if defined(SC64_Z7_ARMED_TABLE_PROBE) && defined(SC64_COMBAT_FACT_TABLE_PROBE)
    if ((unsigned)type < SC_RU_COUNT)
        return (sc64_fact_combat_table[type] &
                (SC64_COMBAT_GROUND_WEAPON | SC64_COMBAT_AIR_WEAPON)) != 0;
#endif
    return sc64_race_unit_damage_vs(type, 0) > 0 ||
           sc64_race_unit_damage_vs(type, 1) > 0;
}
#endif

#ifdef SC_FRONTIER_TARGET_GRID
#include "frontier_target_query.h"
#endif

#if !defined(SC64_RACES) && defined(SC_FRONTIER_TARGET_GRID) && !defined(SC_FRONTIER_TARGET_VERIFY)
/* Frontier scans the lists only while the target grid is unusable, so the
 * scan stays in ROM and leaves fast RAM to the grid query. Other profiles
 * keep the scan inside nearest_enemy_typed(). */
#define SC64_NEAREST_ENEMY_LISTS 1
static int __attribute__((noinline))
nearest_enemy_lists(int x, int y, int owner, int max_distance)
{
    int i, best = -1, best_distance = max_distance * max_distance, d;
#include "sc64_nearest_enemy_scan.h"
    return best;
}
#endif

static int GBA_HOT
nearest_enemy_typed(int x, int y, int owner, int max_distance, int attacker
                    SC64_P7_SOURCE_OWNER_PARAM)
{
    int result;
#ifdef SC64_DIAGNOSTIC_ORDERS
    u32 sc64_query_start = gba_clock();
#endif
#if defined(SC64_UNARMED_QUERY_SKIP) && !defined(SC64_RACES)
#error "SC64_UNARMED_QUERY_SKIP requires SC64_RACES"
#endif
#ifdef SC64_UNARMED_QUERY_SKIP
    /* Nothing in the ground or air weapon tables can damage a candidate.
     * Keep attacker == -1 as the historical wildcard and leave invalid IDs
     * to the ordinary checked query path. This deliberately uses damage_vs
     * for both classes so the P3 air-only Scourge is not skipped. */
    if (attacker >= 0 && attacker < SC_RU_COUNT &&
#ifdef SC64_Z7_SCOURGE_COMBAT
        !sc64_z7_unit_has_weapon(attacker)) {
#else
        sc64_race_unit_damage_vs(attacker, 0) <= 0 &&
        sc64_race_unit_damage_vs(attacker, 1) <= 0) {
#endif
        result = -1;
        goto sc64_query_done;
    }
#endif
#ifdef SC64_RACES
    if (target_lists_valid && sc64_target_index_active && max_distance > 0 &&
        x >= 0 && y >= 0 && x < WORLD_W && y < WORLD_H)
        result = sc64_target_nearest(x, y, owner, max_distance, attacker
                                     SC64_P7_SOURCE_OWNER_ARG(SC64_P7_SOURCE_OWNER_VALUE));
    else
        result = nearest_enemy_scan(x, y, owner, max_distance, attacker
                                    SC64_P7_SOURCE_OWNER_ARG(SC64_P7_SOURCE_OWNER_VALUE));
#else
#ifndef SC64_NEAREST_ENEMY_LISTS
    int i, best = -1, best_distance = max_distance * max_distance, d;
#endif
    (void)attacker;
#ifdef SC_FRONTIER_TARGET_GRID
    int indexed = -2;
    /* One unsigned test per range: owner in [0, 5), max_distance in
     * [1, 128] and both coordinates in [0, 1024) (frontier_target_grid.h). */
    if (target_lists_valid && frontier_target_grid_active &&
        (unsigned)owner < 5u && (unsigned)max_distance - 1u < 128u &&
        (unsigned)(x | y) < WORLD_W) {
        indexed = frontier_target_grid_find(x, y, owner, max_distance);
#ifndef SC_FRONTIER_TARGET_VERIFY
        result = indexed;
        goto sc64_query_done;
#endif
    }
#endif
#ifdef SC64_NEAREST_ENEMY_LISTS
    int best = nearest_enemy_lists(x, y, owner, max_distance);
#else
#include "sc64_nearest_enemy_scan.h"
#endif
#if defined(SC_FRONTIER_TARGET_GRID) && defined(SC_FRONTIER_TARGET_VERIFY)
    if (indexed != -2 && indexed != best) __builtin_trap();
#endif
    result = best;
#endif
#if defined(SC64_UNARMED_QUERY_SKIP) || (defined(SC_FRONTIER_TARGET_GRID) && !defined(SC_FRONTIER_TARGET_VERIFY))
sc64_query_done:
#endif
#ifdef SC64_DIAGNOSTIC_ORDERS
    SC64_ORDER_DIAG_ACCUM(sc64_order_query_cycles, sc64_query_start);
#endif
    return result;
}

static int nearest_enemy(int x,int y,int owner,int distance) {
    return nearest_enemy_typed(x,y,owner,distance,-1 SC64_P7_SOURCE_OWNER_ARG(-1));
}
#if defined(SC_FRONTIER_TARGET_GRID) && !defined(SC64_RACES)
#include "frontier_combat_hold.h"
#else
#define FRONTIER_HOLD(q, radius) ((void)0)
#define FRONTIER_HOLD_NOTE(q, target) ((void)0)
#endif
#ifndef SC_FRONTIER_ACTOR_XY
#define FRONTIER_ACTOR_XY_KILL(slot) ((void)0)
#endif
