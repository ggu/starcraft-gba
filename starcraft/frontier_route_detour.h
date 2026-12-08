/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_ROUTE_DETOUR_H
#define FRONTIER_ROUTE_DETOUR_H

/* Reverse paths from a terminal to the start have length D + 2*A,
 * where D is their terminal's Manhattan distance and A is the number
 * of steps away from the start. Within a length layer, moves toward the
 * start form a directed acyclic grid. Sweep rows toward the start and
 * close each row toward the start column. One away step then seeds the
 * length layer two steps later. */
typedef struct {
    int col, row, top, bottom;
    uint64_t left, right;
} FrontierDetourBounds;

enum { FRONTIER_DETOUR_EXCESS = 16, FRONTIER_NEAR_DETOUR_EXCESS = 4 };

static inline uint64_t frontier_detour_row(uint64_t incoming, unsigned row,
                                            const FrontierDetourBounds *bounds)
{
    if (!incoming) return 0;
    uint64_t open = frontier_route_open_row(row);
    uint64_t left = incoming & bounds->left;
    uint64_t right = incoming & bounds->right;
    return frontier_route_fill_row(left, open & bounds->left, 1) |
           frontier_route_fill_row(right, open & bounds->right, 0);
}

static void GBA_HOT
frontier_detour_close(uint64_t rows[64], const FrontierDetourBounds *bounds)
{
    uint64_t from_top = 0, from_bottom = 0;
    for (int y = bounds->top; y < bounds->row; ++y) {
        from_top = frontier_detour_row(rows[y] | from_top, (unsigned)y, bounds);
        rows[y] = from_top;
    }
    for (int y = bounds->bottom; y > bounds->row; --y) {
        from_bottom = frontier_detour_row(rows[y] | from_bottom, (unsigned)y, bounds);
        rows[y] = from_bottom;
    }
    int center = bounds->row;
    rows[center] = frontier_detour_row(rows[center] | from_top | from_bottom,
                                       (unsigned)center, bounds);
}

static int frontier_detour_first(const uint64_t rows[64], const FrontierDetourBounds *bounds)
{
    int col = bounds->col, row = bounds->row;
    uint64_t bit = UINT64_C(1) << col;
    if (rows[row] & (bit << 1)) return col + 1 + row * 256;
    if (rows[row] & (bit >> 1)) return col - 1 + row * 256;
    if (row < bounds->bottom && (rows[row + 1] & bit)) return col + (row + 1) * 256;
    if (row > bounds->top && (rows[row - 1] & bit)) return col + (row - 1) * 256;
    return -1;
}

static void frontier_detour_seed_away(const uint64_t shortest[64], uint64_t longer[64],
                                        const FrontierDetourBounds *bounds, int top, int bottom)
{
    for (int y = top; y <= bottom; ++y) {
        uint64_t reached = shortest[y];
        longer[y] |= ((reached & bounds->left) >> 1) | ((reached & bounds->right) << 1);
        if (y <= bounds->row && y > bounds->top) longer[y - 1] |= reached;
        if (y >= bounds->row && y < bounds->bottom) longer[y + 1] |= reached;
    }
}

static int GBA_HOT frontier_detour_step(int col, int row, int goal_col, int goal_row)
{
    int left = goal_col, right = goal_col, top = goal_row, bottom = goal_row;
    int distance = FAST_ABS(col - goal_col) + FAST_ABS(row - goal_row);
    /* Within two steps the start can itself be a terminal of a blocked
     * goal, which the forward search reports as already there. Leave those
     * queries to the scalar search. Every longer query starts outside the
     * terminal square. Short corridors can still force a small detour that
     * a forward search would answer only after visiting dozens of tiles;
     * the short tier below bounds the added work for close goals. */
    if (distance < 3) return -1;
    int excess = distance < 20 ? FRONTIER_NEAR_DETOUR_EXCESS : FRONTIER_DETOUR_EXCESS;
    int first_distance = distance;
    if (!SC64_GRID_GET(path_walkable, goal_col + goal_row * 64)) {
        left = limit(goal_col - 1, 0, 63);
        right = limit(goal_col + 1, 0, 63);
        top = limit(goal_row - 1, 0, 63);
        bottom = limit(goal_row + 1, 0, 63);
        first_distance = 128;
        for (int y = top; y <= bottom; ++y) {
            for (int x = left; x <= right; ++x) {
                if (!SC64_GRID_GET(path_walkable, x + y * 64)) continue;
                int length = FAST_ABS(col - x) + FAST_ABS(row - y);
                if (length < first_distance) first_distance = length;
            }
        }
        if (first_distance == 128) return -1;
    }

    /* No path in the selected length budget can take more away steps. */
    const int fringe = excess / 2;
    int min_col = limit((col < left ? col : left) - fringe, 0, 63);
    int max_col = limit((col > right ? col : right) + fringe, 0, 63);
    uint64_t horizon = (UINT64_MAX << min_col) & (UINT64_MAX >> (63 - max_col));
    uint64_t center = UINT64_C(1) << col;
    FrontierDetourBounds bounds = {
        .col = col, .row = row,
        .top = limit((row < top ? row : top) - fringe, 0, 63),
        .bottom = limit((row > bottom ? row : bottom) + fringe, 0, 63),
        .left = horizon & (center | (center - 1)),
        .right = horizon & ~(center - 1),
    };
    /* Three length layers in flight. The rows live on the stack, which is
     * IWRAM, so each sweep step reads and writes them in single cycles. */
    uint64_t frontier_detour_rows[3][64];
    for (int y = bounds.top; y <= bounds.bottom; ++y)
        for (int layer = 0; layer < 3; ++layer)
            frontier_detour_rows[layer][y] = 0;
    unsigned active_lengths = 0;
    for (int layer = 0; layer <= excess; ++layer) {
        uint64_t *rows = frontier_detour_rows[layer % 3];
        /* Different terminal cells of a blocked goal can have different
         * lower bounds, including opposite parities. Add them at their
         * actual Manhattan distance before visiting this length layer. */
        for (int y = top; y <= bottom; ++y) {
            for (int x = left; x <= right; ++x) {
                if (FAST_ABS(col - x) + FAST_ABS(row - y) != first_distance + layer) continue;
                if (!SC64_GRID_GET(path_walkable, x + y * 64)) continue;
                rows[y] |= UINT64_C(1) << x;
                active_lengths |= 1u << layer;
            }
        }
        if (!(active_lengths & (1u << layer))) continue;
        /* The current layer can use at most layer / 2 away steps.
         * Rows that need more cannot contain a seed or a reachable tile. */
        FrontierDetourBounds active = bounds;
        int current_fringe = layer / 2;
        active.top = limit((row < top ? row : top) - current_fringe, 0, 63);
        active.bottom = limit((row > bottom ? row : bottom) + current_fringe, 0, 63);
        frontier_detour_close(rows, &active);
        int first = frontier_detour_first(rows, &active);
        if (first != -1) return first;
        if (layer + 2 <= excess) {
            frontier_detour_seed_away(rows, frontier_detour_rows[(layer + 2) % 3], &bounds,
                                     active.top, active.bottom);
            active_lengths |= 1u << (layer + 2);
        }
        for (int y = active.top; y <= active.bottom; ++y) rows[y] = 0;
    }
    return -1;
}
#endif
