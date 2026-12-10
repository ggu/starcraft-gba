/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_TARGET_GRID_H
#define FRONTIER_TARGET_GRID_H

#if !defined(SC_ORIGINAL_SKIRMISH) || defined(SC64_RACES) || defined(SC64_IMPORTED_MISSION)
#error "The Frontier target grid requires the original standalone actor rules"
#endif
#ifndef SC_FRONTIER_ACTOR_XY
#error "The Frontier target grid reads the position mirror kept with steering"
#endif
_Static_assert(WORLD_W == 1024 && WORLD_H == 1024 && MAX_UNITS + MAX_BUILDINGS <= 128,
               "Frontier target masks cover at most 128 actors on a 1024-pixel map");

/* Column and row masks share the actor slot number. Intersecting them
 * with a hostile-owner mask gives candidates for the exact range test.
 * The owner lists define the lifetime of each snapshot. */
#define FRONTIER_TARGET_BINS 32
#define FRONTIER_TARGET_WORDS ((MAX_UNITS + MAX_BUILDINGS + 31) / 32)
static u32 frontier_target_cols[FRONTIER_TARGET_BINS][FRONTIER_TARGET_WORDS];
static u32 frontier_target_rows[FRONTIER_TARGET_BINS][FRONTIER_TARGET_WORDS];
static u32 frontier_target_owners[5][FRONTIER_TARGET_WORDS];
static u32 frontier_target_hostile[5][FRONTIER_TARGET_WORDS];
static int frontier_target_grid_active;
/* frontier_target_keys and frontier_target_key() live in frontier_actor_xy.h:
 * the collision bucket refresh compares the unit keys. */


enum { FRONTIER_TARGET_RECTS = 32 };
/* Cache only coarse membership. A new snapshot or a sector crossing
 * changes membership, even when the same rectangle is queried again. */
static struct FrontierTargetRect {
    u32 generation, key;
    u32 words[FRONTIER_TARGET_WORDS];
} frontier_target_rects[FRONTIER_TARGET_RECTS];
static u32 frontier_target_generation;
/* A larger second cache behind the first. A first-cache miss that hits
 * here copies the words instead of recomputing them; the first cache is
 * filled exactly as before. Both hold words for one generation only. */
enum { FRONTIER_TARGET_SPARE_RECTS = 128 };
static struct FrontierTargetRect frontier_target_spare_rects[FRONTIER_TARGET_SPARE_RECTS];

static inline void frontier_target_invalidate_rects(void)
{
    if (++frontier_target_generation == 0) {
        memset(frontier_target_rects, 0, sizeof(frontier_target_rects));
        memset(frontier_target_spare_rects, 0, sizeof(frontier_target_spare_rects));
        frontier_target_generation = 1;
    }
}

static inline void
frontier_target_place(int slot, int owner, int x, int y)
{
    unsigned word = (unsigned)slot >> 5;
    u32 bit = 1u << (slot & 31);
    frontier_target_cols[x >> 5][word] |= bit;
    frontier_target_rows[y >> 5][word] |= bit;
    frontier_target_owners[owner][word] |= bit;
}

static void __attribute__((noinline))
frontier_target_cross(const Unit *q, int nx, int ny)
{
    if (!target_lists_valid || !frontier_target_grid_active) return;
    if ((unsigned)nx >= WORLD_W || (unsigned)ny >= WORLD_H) {
        frontier_target_grid_active = 0;
        return;
    }
    unsigned slot = (unsigned)(q - u), word = slot >> 5;
    u32 bit = 1u << (slot & 31);
    if (!(frontier_target_owners[q->owner][word] & bit)) return;
#ifdef SC_FRONTIER_ACTOR_XY
    frontier_actor_xy[slot] = FRONTIER_ACTOR_XY(nx, ny);
#endif
    int ox = q->x >> 5, oy = q->y >> 5;
    frontier_target_invalidate_rects();
    frontier_target_keys[slot] = frontier_target_key(q->owner, (unsigned)nx, (unsigned)ny);
    frontier_target_cols[ox][word] &= ~bit;
    frontier_target_rows[oy][word] &= ~bit;
    frontier_target_cols[nx >> 5][word] |= bit;
    frontier_target_rows[ny >> 5][word] |= bit;
}
#endif
