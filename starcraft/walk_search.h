/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Where path_next_tile() runs. Frontier answers route queries from its memo
 * and the axis, separator, span and detour steps, and rarely reaches the
 * breadth-first fallback, so it runs from ROM and leaves IWRAM to the
 * separator kernels that dominate route planning. */
#if defined(SC_ORIGINAL_SKIRMISH) && defined(SC_FRONTIER_ROUTE_CACHE)
#define PATH_TILE_HOT
#else
#define PATH_TILE_HOT GBA_HOT
#endif
#ifndef SC64_IMPORTED_MISSION
#if defined(SC_ORIGINAL_SKIRMISH) && defined(SC_FRONTIER_PACKED_BFS)
_Static_assert(MAP_COLS == 64 && MAP_ROWS == 64, "packed queue requires a 64x64 grid");
/* The bottom 12 bits hold the cell. The next two bits identify the first
 * direction from the root; bit 14 identifies the root itself. */
enum {
    WALK_CELL_MASK = 0xfff,
    WALK_RIGHT = 0,
    WALK_LEFT = 1 << 12,
    WALK_DOWN = 2 << 12,
    WALK_UP = 3 << 12,
    WALK_DIRECTION_MASK = 3 << 12,
    WALK_ROOT = 1 << 14
};
#endif

static inline __attribute__((always_inline)) int
walk_search_begin(int cell, int col, int row)
{
    if (!path_grid_valid)
        build_path_grid();
    if (++bfs_generation == 0) {
        memset(bfs_seen, 0, sizeof(bfs_seen));
        bfs_generation = 1;
    }
    bfs_seen[cell] = bfs_generation;
#if defined(SC_ORIGINAL_SKIRMISH) && defined(SC_FRONTIER_PACKED_BFS)
    (void)col;
    (void)row;
    bfs_queue[0] = (u16)(cell | WALK_ROOT);
#else
    /* Keep column and row in the queue without dividing at each dequeue. */
    _Static_assert(MAP_COLS <= 256 && MAP_ROWS <= 256, "walk queue packs tile coordinates in bytes");
    int packed = col + row * 256;
    bfs_first[cell] = (u16)packed;
    bfs_queue[0] = (u16)packed;
#endif
    return 1;
}

static inline __attribute__((always_inline)) void
walk_search_enqueue(int cell, int packed, int first, int *tail)
{
    if (bfs_seen[cell] == bfs_generation || !SC64_GRID_GET(path_walkable, cell))
        return;
    bfs_seen[cell] = bfs_generation;
#if defined(SC_ORIGINAL_SKIRMISH) && defined(SC_FRONTIER_PACKED_BFS)
    (void)first;
#else
    bfs_first[cell] = (u16)(first < 0 ? packed : first);
#endif
    bfs_queue[(*tail)++] = (u16)packed;
}

static inline __attribute__((always_inline)) int
walk_search_expand(int packed, int col, int row, int cell, int start, int tail)
{
    /* Keep the original neighbor order for equally short approaches. The
     * blocked start can be processed but is already seen and never reentered. */
#if defined(SC_ORIGINAL_SKIRMISH) && defined(SC_FRONTIER_PACKED_BFS)
    (void)start;
    int direction = packed & WALK_DIRECTION_MASK;
    int root = packed & WALK_ROOT;
    if (col + 1 < MAP_COLS)
        walk_search_enqueue(cell + 1, (cell + 1) | direction, 0, &tail);
    if (col > 0)
        walk_search_enqueue(cell - 1, (cell - 1) | (root ? WALK_LEFT : direction), 0, &tail);
    if (row + 1 < MAP_ROWS)
        walk_search_enqueue(cell + MAP_COLS, (cell + MAP_COLS) | (root ? WALK_DOWN : direction), 0, &tail);
    if (row > 0)
        walk_search_enqueue(cell - MAP_COLS, (cell - MAP_COLS) | (root ? WALK_UP : direction), 0, &tail);
#else
    int first = cell == start ? -1 : bfs_first[cell];
    if (col + 1 < MAP_COLS)
        walk_search_enqueue(cell + 1, packed + 1, first, &tail);
    if (col > 0)
        walk_search_enqueue(cell - 1, packed - 1, first, &tail);
    if (row + 1 < MAP_ROWS)
        walk_search_enqueue(cell + MAP_COLS, packed + 256, first, &tail);
    if (row > 0)
        walk_search_enqueue(cell - MAP_COLS, packed - 256, first, &tail);
#endif
    return tail;
}

static inline __attribute__((always_inline)) int
walk_search_cell(int packed)
{
#if defined(SC_ORIGINAL_SKIRMISH) && defined(SC_FRONTIER_PACKED_BFS)
    return packed & WALK_CELL_MASK;
#else
    return (packed & 255) + (packed >> 8) * MAP_COLS;
#endif
}

static inline __attribute__((always_inline)) int
walk_search_col(int packed)
{
#if defined(SC_ORIGINAL_SKIRMISH) && defined(SC_FRONTIER_PACKED_BFS)
    return packed & 63;
#else
    return packed & 255;
#endif
}

static inline __attribute__((always_inline)) int
walk_search_row(int packed)
{
#if defined(SC_ORIGINAL_SKIRMISH) && defined(SC_FRONTIER_PACKED_BFS)
    return (packed >> 6) & 63;
#else
    return packed >> 8;
#endif
}

static inline __attribute__((always_inline)) unsigned
walk_search_first(int packed, int start)
{
#if defined(SC_ORIGINAL_SKIRMISH) && defined(SC_FRONTIER_PACKED_BFS)
    static const short delta[] = {1, -1, MAP_COLS, -MAP_COLS};
    unsigned cell = (unsigned)(start + delta[packed >> 12]);
    return (cell % MAP_COLS) + (cell / MAP_COLS) * 256;
#else
    (void)start;
    return bfs_first[walk_search_cell(packed)];
#endif
}

static inline __attribute__((always_inline)) void
walk_search_step(unsigned first, int *next_x, int *next_y)
{
    *next_x = (first & 255u) * 16 + 8;
    *next_y = (first >> 8) * 16 + 8;
}

#endif
