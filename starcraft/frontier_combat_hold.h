/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_COMBAT_HOLD_H
#define FRONTIER_COMBAT_HOLD_H

#if !defined(SC_FRONTIER_TARGET_GRID) || !defined(SC_FRONTIER_ACTOR_XY) || defined(SC64_RACES)
#error "The Frontier combat hold reads the target grid and position mirror"
#endif
#define SC_FRONTIER_COMBAT_HOLD 1

/* A unit on weapon cooldown whose nearest enemy is within weapon range does
 * nothing in update_orders(): tick_combat_from() fires only when the
 * cooldown is zero and moves only when the target is out of range. Any
 * enemy the query would accept proves that its answer is in range, since
 * the nearest one is no farther away. The last target of each unit is a
 * cheap candidate for that proof. When it passes, the unit skips the scan.
 *
 * The test is the query's own acceptance test for that one slot: the
 * candidate words of the same rectangle (hostility, columns and rows), the
 * mirror's range tests, the alive flag, the player's fog and the strict
 * distance bound. It also looks the rectangle up, as the query would, so
 * the rectangle caches hold the same words afterwards; a later query for
 * the same key then hits the first cache and writes nothing. The remembered
 * slot is only a hint: any value gives the same game state. */
static u8 frontier_hold_target[MAX_UNITS];
static int unit_range(int type);

/* The weapon range tick_combat_from() tests. It runs from ROM, and only
 * for a unit whose remembered target passed every other test. */
static int __attribute__((noinline))
frontier_hold_range(const Unit *q)
{
#ifdef SC_FRONTIER_FACTION
    return q->type == U_MARINE ? frontier_owner_profile(q->owner)->range : unit_range(q->type);
#else
    return unit_range(q->type);
#endif
}

static int GBA_HOT __attribute__((noinline))
frontier_combat_held(const Unit *q, int radius)
{
    unsigned slot = (unsigned)(q - u);
    int x = q->x, y = q->y, owner = q->owner;
    /* The same preconditions as the grid path of nearest_enemy_typed(). */
    if (!target_lists_valid || !frontier_target_grid_active || (unsigned)owner >= 5u ||
        (unsigned)(radius - 1) >= 128u || (unsigned)(x | y) >= WORLD_W)
        return 0;
    const u32 *rectangle = frontier_target_rect(
        owner, limit(x - radius + 1, 0, WORLD_W - 1) >> 5, limit(x + radius - 1, 0, WORLD_W - 1) >> 5,
        limit(y - radius + 1, 0, WORLD_H - 1) >> 5, limit(y + radius - 1, 0, WORLD_H - 1) >> 5);
    unsigned t = frontier_hold_target[slot] & 127u;
    if (!(rectangle[t >> 5] >> (t & 31) & 1u)) return 0;
    u32 xy = frontier_actor_xy[t];
    int dx = (int)(xy & 0xffffu) - x, dy = (int)(xy >> 16) - y;
    if (FAST_ABS(dx) >= radius || FAST_ABS(dy) >= radius) return 0;
    if (t < MAX_UNITS ? !u[t].alive : !b[t - MAX_UNITS].alive) return 0;
    int d = dx * dx + dy * dy;
    if (d >= radius * radius) return 0;
    int range = frontier_hold_range(q);
    if (d > range * range) return 0;
    if (owner == SIDE && !sc64_auto_target_visible((int)t, owner)) return 0;
#ifdef SC_FRONTIER_ACTOR_XY_VERIFY
    /* The skipped query must find a target within weapon range. Its
     * rectangle lookup hits the first cache, so it writes nothing. */
    int nearest = nearest_enemy_typed(x, y, owner, radius, q->type);
    if (nearest < 0) __builtin_trap();
    int nx = nearest < MAX_UNITS ? u[nearest].x : b[nearest - MAX_UNITS].x;
    int ny = nearest < MAX_UNITS ? u[nearest].y : b[nearest - MAX_UNITS].y;
    if ((nx - x) * (nx - x) + (ny - y) * (ny - y) > range * range) __builtin_trap();
#endif
    return 1;
}
_Static_assert(MAX_UNITS + MAX_BUILDINGS == 128, "a remembered slot, masked to seven bits, is an actor slot");

/* In update_orders(): skip a held unit's query and its no-op combat tick. */
#define FRONTIER_HOLD(q, radius) if ((q)->cd && frontier_combat_held((q), (radius))) continue
/* In tick_combat_from(): remember the unit's latest target. */
#define FRONTIER_HOLD_NOTE(q, target) \
    ((unsigned)((q) - u) < MAX_UNITS ? (void)(frontier_hold_target[(q) - u] = (u8)(target)) : (void)0)
#endif
