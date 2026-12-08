/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_ACTOR_XY_H
#define FRONTIER_ACTOR_XY_H

#if !defined(SC_ORIGINAL_SKIRMISH) || defined(SC64_RACES) || defined(SC64_IMPORTED_MISSION) || \
    !defined(SC64_PERSISTENT_COLLISION_BUCKETS)
#error "The Frontier position mirror requires the original standalone actor rules"
#endif
#ifndef SC_FRONTIER_TARGET_GRID
#error "Frontier steering and the target grid share one position mirror"
#endif
#define SC_FRONTIER_ACTOR_XY 1
/* Frontier movers read the steering mask and keep a waypoint for 24 steps,
 * so the general step and straight-path queries run a few times per update
 * from ROM; their fast-RAM bytes serve the actor loop, which is kept out of
 * game_update()'s ROM Thumb body. */
#define SC_FRONTIER_COLD
#define SC_FRONTIER_LOOP GBA_HOT __attribute__((noinline))
_Static_assert(WORLD_W == 1024 && WORLD_H == 1024 && MAX_UNITS + MAX_BUILDINGS <= 128,
               "Frontier position words hold two ten-bit coordinates for at most 128 actors");

/* A copy of each actor's coordinates in fast RAM: x in the low half, y in
 * the high half. Neighbor and target queries read it instead of the
 * 88-byte EWRAM records, then read the record only for survivors.
 *
 * The copy is exact wherever it is read. A query reads a unit's entry
 * only while the unit is linked in the collision buckets or is a target
 * grid member. Both indexes are rebuilt or revalidated at the start of
 * update_orders(), which rewrites the entry of every unit it links and of
 * every building the grid holds. Within update_orders() unit coordinates
 * change only in move_toward() and spawn_unit(); both call
 * sc64_unit_bucket_move(), which rewrites the entry first. Buildings do not
 * move, and placing one deactivates the target grid.
 * SC_FRONTIER_ACTOR_XY_VERIFY checks every read against the record. */
static u32 frontier_actor_xy[MAX_UNITS + MAX_BUILDINGS]
#ifndef GBA_HOST
    __attribute__((section(".iwram.frontier_actor_xy"), aligned(4)))
#endif
    ;

#define FRONTIER_ACTOR_XY(x, y) ((u32)(x) | (u32)(y) << 16)
/* A unit killed inside update_orders() stays linked in its bucket and in
 * the target grid until the next refresh. hit_target() writes this entry
 * for it: 32768 on both axes is outside every steering window and target
 * range around an in-world position, even after unsigned wrap-around, so
 * the neighbor and target loops reject it without reading the record's
 * alive flag. Deaths outside update_orders() are unlinked by the refresh
 * before any query, and a spawn into the slot rewrites the entry. */
#define FRONTIER_ACTOR_XY_DEAD 0x80008000u
#define FRONTIER_ACTOR_XY_KILL(slot) (frontier_actor_xy[(slot)] = FRONTIER_ACTOR_XY_DEAD)

/* Target-grid membership keys: owner and 32-pixel sector of each listed
 * actor, zero for an unlisted one (see frontier_target_grid.h). */
static u16 frontier_target_keys[MAX_UNITS + MAX_BUILDINGS];

static inline u16
frontier_target_key(int owner, unsigned x, unsigned y)
{
    return (u16)(0x8000u | ((unsigned)owner << 10) | (y & 0x3e0u) | (x >> 5));
}

/* Set by the collision bucket refresh when every unit's membership key is
 * unchanged; the target grid refresh that follows consumes it. */
static int frontier_unit_keys_same;

#ifdef SC_FRONTIER_ACTOR_XY_VERIFY
#define FRONTIER_ACTOR_XY_CHECK(slot, x, y) \
    ((frontier_actor_xy[(slot)] != FRONTIER_ACTOR_XY((x), (y))) ? __builtin_trap() : (void)0)
/* A unit whose entry passed a range test must be alive. */
#define FRONTIER_ACTOR_ALIVE_CHECK(slot) (!u[(slot)].alive ? __builtin_trap() : (void)0)
#else
#define FRONTIER_ACTOR_XY_CHECK(slot, x, y) ((void)0)
#define FRONTIER_ACTOR_ALIVE_CHECK(slot) ((void)0)
#endif
#endif
