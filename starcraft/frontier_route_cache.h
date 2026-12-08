/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_ROUTE_CACHE_H
#define FRONTIER_ROUTE_CACHE_H

/* Direct-mapped transient point-query memo. Results -1 and -2 mean failure
 * and return the caller's original target pixels, respectively. */
typedef struct {
    u16 start, goal, generation;
    short result;
} FrontierRouteCacheEntry;
static FrontierRouteCacheEntry frontier_route_cache[64];
static u16 frontier_route_cache_generation = 1;
#ifdef SC_FRONTIER_ROUTE_BIT_SPANS
_Static_assert(MAP_COLS == 64 && MAP_ROWS == 64, "route spans require a 64 by 64 grid");
static uint64_t frontier_route_rows[64];
static uint64_t frontier_route_rows_valid;
#endif

#ifdef SC_FRONTIER_ROUTE_SEPARATOR
#include "frontier_route_separator.h"
#endif

static void frontier_route_cache_invalidate(void)
{
#ifdef SC_FRONTIER_ROUTE_BIT_SPANS
    frontier_route_rows_valid = 0;
#endif
#ifdef SC_FRONTIER_ROUTE_SEPARATOR
    frontier_separators[0].valid = frontier_separators[1].valid = 0;
#endif
    if (++frontier_route_cache_generation == 0) {
        memset(frontier_route_cache, 0, sizeof(frontier_route_cache));
        frontier_route_cache_generation = 1;
    }
}

static FrontierRouteCacheEntry *frontier_route_cache_slot(int start, int goal)
{
    unsigned hash = (unsigned)start * 37u + (unsigned)goal * 101u;
    hash ^= hash >> 6;
    return &frontier_route_cache[hash & 63u];
}

/* A clear horizontal-then-vertical route reaches the Manhattan lower bound
 * and starts in the direction that the breadth-first neighbor order prefers.
 * For a blocked goal the projection into its 3x3 approach area is uniquely
 * closest. If any tile on this route is blocked, let the full search decide. */
static int frontier_shortest_axis_step(int col, int row, int goal_col, int goal_row)
{
    if (!SC64_GRID_GET(path_walkable, goal_col + goal_row * MAP_COLS)) {
        goal_col = limit(col, goal_col - 1, goal_col + 1);
        goal_row = limit(row, goal_row - 1, goal_row + 1);
    }
    if (col == goal_col && row == goal_row) return -2;

    int col_step = goal_col > col ? 1 : -1;
    int row_step = goal_row > row ? 1 : -1;
    int first = col != goal_col ? col + col_step + row * 256 : col + (row + row_step) * 256;
    int cell = col + row * MAP_COLS;
    while (col != goal_col) {
        col += col_step;
        cell += col_step;
        if (!SC64_GRID_GET(path_walkable, cell)) return -1;
    }
    while (row != goal_row) {
        row += row_step;
        cell += row_step * MAP_COLS;
        if (!SC64_GRID_GET(path_walkable, cell)) return -1;
    }
    return first;
}

static int frontier_route_result(int result, int tx, int ty, int *next_x, int *next_y)
{
    if (result == -1) return 0;
    if (result == -2) { *next_x = tx; *next_y = ty; }
    else { *next_x = (result & 255) * 16 + 8; *next_y = (result >> 8) * 16 + 8; }
    return 1;
}

/* -1 means miss, 0 means cached failure, 1 means cached success. */
static int frontier_route_cache_get(int start, int goal, int tx, int ty,
                                    int *next_x, int *next_y)
{
    FrontierRouteCacheEntry *entry = frontier_route_cache_slot(start, goal);
    if (entry->generation != frontier_route_cache_generation ||
        entry->start != start || entry->goal != goal) return -1;
    return frontier_route_result(entry->result, tx, ty, next_x, next_y);
}

static void frontier_route_cache_put(int start, int goal, int result)
{
    FrontierRouteCacheEntry *entry = frontier_route_cache_slot(start, goal);
    entry->start = (u16)start;
    entry->goal = (u16)goal;
    entry->result = (short)result;
    entry->generation = frontier_route_cache_generation;
}
#ifdef SC_FRONTIER_ROUTE_BIT_SPANS
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ && !defined(SC64_ROUTE_GRID_CELLS_PER_BYTE)
/* Gather the four nonzero bytes of a little-endian word into four bits,
 * with the leftmost tile in the low bit. Byte additions here cannot carry
 * between lanes because bit seven was removed before adding 127. */
static inline u32 frontier_route_gather_tiles(const u8 *cells)
{
    u32 tiles;
    __builtin_memcpy(&tiles, __builtin_assume_aligned(cells, 4), sizeof tiles);
    u32 highest = (((tiles & 0x7f7f7f7fu) + 0x7f7f7f7fu) | tiles) & 0x80808080u;
    return (((highest >> 7) * 0x01020408u) >> 24) & 15u;
}
#endif

static uint64_t frontier_route_open_row(unsigned row)
{
    uint64_t bit = UINT64_C(1) << row;
    if (!(frontier_route_rows_valid & bit)) {
        uint64_t open = 0;
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ && !defined(SC64_ROUTE_GRID_CELLS_PER_BYTE)
        const u8 *tiles = path_walkable + row * 64;
        u32 low = 0, high = 0;
        for (unsigned offset = 32; offset > 0;) {
            offset -= 4;
            low = (low << 4) | frontier_route_gather_tiles(tiles + offset);
            high = (high << 4) | frontier_route_gather_tiles(tiles + 32 + offset);
        }
        open = ((uint64_t)high << 32) | low;
#else
        for (unsigned col = 64; col-- > 0;)
            open = (open << 1) | SC64_GRID_GET(path_walkable, row * 64 + col);
#endif
        frontier_route_rows[row] = open;
        frontier_route_rows_valid |= bit;
    }
    return frontier_route_rows[row];
}

/* Prefix doubling propagates reachable bits across each uninterrupted
 * open run. After the shifts by 1, 2, 4, 8, 16 and 32, every cell that
 * can reach a vertical seed in this row has been visited. */
#define FRONTIER_ROW_PASS(shift, amount) \
    reachable |= (reachable shift amount) & open; \
    open &= open shift amount

static GBA_HOT __attribute__((noinline)) uint64_t frontier_route_fill_row(uint64_t seeds, uint64_t open, int to_right)
{
    uint64_t reachable = seeds & open;
    if (!reachable) return 0;
    /* A row that has no new adjacent tile is already closed. */
    if (to_right) {
        uint64_t adjacent = (reachable << 1) & open;
        if (!(adjacent & ~reachable)) return reachable;
        reachable |= adjacent;
        open &= open << 1;
        FRONTIER_ROW_PASS(<<, 2);
        FRONTIER_ROW_PASS(<<, 4);
        FRONTIER_ROW_PASS(<<, 8);
        FRONTIER_ROW_PASS(<<, 16);
        reachable |= (reachable << 32) & open;
    } else {
        uint64_t adjacent = (reachable >> 1) & open;
        if (!(adjacent & ~reachable)) return reachable;
        reachable |= adjacent;
        open &= open >> 1;
        FRONTIER_ROW_PASS(>>, 2);
        FRONTIER_ROW_PASS(>>, 4);
        FRONTIER_ROW_PASS(>>, 8);
        FRONTIER_ROW_PASS(>>, 16);
        reachable |= (reachable >> 32) & open;
    }
    return reachable;
}
#undef FRONTIER_ROW_PASS

/* A route monotone in both axes meets the Manhattan lower bound.
 * Walk backward from the destination, then prefer the horizontal step
 * exactly as the forward BFS does. If the destination is blocked, its
 * approach rectangle has a unique closest tile to the start. Other
 * approaches and detours use the forward search. */
static int GBA_HOT frontier_route_span_step(int col, int row, int goal_col, int goal_row)
{
    if (!SC64_GRID_GET(path_walkable, goal_col + goal_row * MAP_COLS)) {
        goal_col = limit(col, goal_col - 1, goal_col + 1);
        goal_row = limit(row, goal_row - 1, goal_row + 1);
    }
    if (col == goal_col || row == goal_row) return -1;

    int goal_to_right = col < goal_col;
    int toward_start_row = row < goal_row ? -1 : 1;
    int first_col = col + (goal_to_right ? 1 : -1);
    unsigned left = goal_to_right ? col : goal_col;
    unsigned right = goal_to_right ? goal_col : col;
    uint64_t horizon = (UINT64_MAX << left) & (UINT64_MAX >> (63u - right));
    uint64_t incoming = UINT64_C(1) << goal_col;
    for (int y = goal_row; y != row; y += toward_start_row) {
        incoming = frontier_route_fill_row(incoming, frontier_route_open_row(y) & horizon, !goal_to_right);
        if (!incoming) return -1;
    }
    uint64_t same_row = frontier_route_fill_row(incoming, frontier_route_open_row(row), !goal_to_right);
    if (same_row & (UINT64_C(1) << first_col)) return first_col + row * 256;
    if (incoming & (UINT64_C(1) << col)) return col + (row - toward_start_row) * 256;
    return -1;
}
#ifdef SC_FRONTIER_ROUTE_DETOUR
#include "frontier_route_detour.h"
#endif
#endif
#endif
