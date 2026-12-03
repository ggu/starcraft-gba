/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_TARGET_GRID_H
#define FRONTIER_TARGET_GRID_H

#if !defined(SC_ORIGINAL_SKIRMISH) || defined(SC64_RACES) || defined(SC64_IMPORTED_MISSION)
#error "The Frontier target grid requires the original standalone actor rules"
#endif
_Static_assert(WORLD_W == 1024 && WORLD_H == 1024 && MAX_UNITS + MAX_BUILDINGS <= 128,
               "Frontier target masks cover at most 128 actors on a 1024-pixel map");

/* Column and row masks share the actor slot number. Intersecting them
 * with a hostile-owner mask gives candidates for the exact range test.
 * The owner lists define the lifetime of each snapshot. */
#define FRONTIER_TARGET_BINS 16
#define FRONTIER_TARGET_WORDS ((MAX_UNITS + MAX_BUILDINGS + 31) / 32)
static u32 frontier_target_cols[FRONTIER_TARGET_BINS][FRONTIER_TARGET_WORDS];
static u32 frontier_target_rows[FRONTIER_TARGET_BINS][FRONTIER_TARGET_WORDS];
static u32 frontier_target_owners[5][FRONTIER_TARGET_WORDS];
static u32 frontier_target_hostile[5][FRONTIER_TARGET_WORDS];
static int frontier_target_grid_active;

static inline void
frontier_target_place(int slot, int owner, int x, int y)
{
    unsigned word = (unsigned)slot >> 5;
    u32 bit = 1u << (slot & 31);
    frontier_target_cols[x >> 6][word] |= bit;
    frontier_target_rows[y >> 6][word] |= bit;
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
    int ox = q->x >> 6, oy = q->y >> 6;
    frontier_target_cols[ox][word] &= ~bit;
    frontier_target_rows[oy][word] &= ~bit;
    frontier_target_cols[nx >> 6][word] |= bit;
    frontier_target_rows[ny >> 6][word] |= bit;
}
#endif
