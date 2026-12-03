/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_ROUTE_SEPARATOR_H
#define FRONTIER_ROUTE_SEPARATOR_H

/* Probe the central row for a sparse set of crossing intervals. The row
 * contents come from the live grid and are invalidated with the point memo. */
enum { FRONTIER_SEPARATOR_ROW = MAP_ROWS / 2, FRONTIER_SEPARATOR_MAX_RUNS = 3 };
static u8 frontier_separator_valid;
static u8 frontier_separator_count;
static u8 frontier_separator_above, frontier_separator_below;
static u8 frontier_separator_lo[FRONTIER_SEPARATOR_MAX_RUNS];
static u8 frontier_separator_hi[FRONTIER_SEPARATOR_MAX_RUNS];

static void frontier_separator_prepare(void)
{
    unsigned count = 0;
    unsigned width = 0;
    frontier_separator_valid = 1;
    frontier_separator_count = 0;
    for (int x = 0; x < MAP_COLS; ++x) {
        if (!SC64_GRID_GET(path_walkable, FRONTIER_SEPARATOR_ROW * MAP_COLS + x)) continue;
        if (count == FRONTIER_SEPARATOR_MAX_RUNS) return;
        int lo = x;
        while (x + 1 < MAP_COLS &&
               SC64_GRID_GET(path_walkable, FRONTIER_SEPARATOR_ROW * MAP_COLS + x + 1)) ++x;
        frontier_separator_lo[count] = (u8)lo;
        frontier_separator_hi[count++] = (u8)x;
        width += (unsigned)(x - lo + 1);
        if (width > MAP_COLS / 2) return;
    }
    if (!count) return;
    frontier_separator_count = (u8)count;

    /* Find the two lips of a short band of identical rows for the last
     * candidate turn. Longer bands can still use the central cut. */
    enum { ROW_BYTES = sizeof path_walkable / MAP_ROWS };
    const u8 *center = path_walkable + FRONTIER_SEPARATOR_ROW * ROW_BYTES;
    int above = FRONTIER_SEPARATOR_ROW - 1, below = FRONTIER_SEPARATOR_ROW + 1;
    while (above > FRONTIER_SEPARATOR_ROW - 5 &&
           !memcmp(center, path_walkable + above * ROW_BYTES, ROW_BYTES)) --above;
    while (below < FRONTIER_SEPARATOR_ROW + 5 &&
           !memcmp(center, path_walkable + below * ROW_BYTES, ROW_BYTES)) ++below;
    frontier_separator_above = (u8)above;
    frontier_separator_below = (u8)below;
}

/* A concrete monotone vertical-horizontal-vertical path to the crossing
 * cell. Probe the first four rows and the near lip of the band. */
static int frontier_separator_leg(int col, int row, int portal)
{
    int step = row < FRONTIER_SEPARATOR_ROW ? 1 : -1;
    int lip = step > 0 ? frontier_separator_above : frontier_separator_below;
    if (step * (lip - row) < 0) lip = FRONTIER_SEPARATOR_ROW;
    int turn = row;
    /* Stop just past the first obstacle encountered from the separator.
     * A turn any earlier along the leg would run into that obstacle. */
    int first_clear = FRONTIER_SEPARATOR_ROW;
    while (first_clear != row &&
           SC64_GRID_GET(path_walkable, (first_clear - step) * MAP_COLS + portal))
        first_clear -= step;
    for (int i = 0; ; ++i) {
        if (step * (turn - first_clear) >= 0) {
            int x = col, dx = col < portal ? 1 : -1;
            while (x != portal &&
                   SC64_GRID_GET(path_walkable, turn * MAP_COLS + x + dx)) x += dx;
            if (x == portal) return 1;
        }
        if (turn == FRONTIER_SEPARATOR_ROW || i == 4) return 0;
        if (i == 3) {
            /* Verify that the source column can reach the lip. If we are
             * already inside the band, use the separator row instead. */
            if (step * (lip - turn) <= 0) lip = FRONTIER_SEPARATOR_ROW;
            while (turn != lip &&
                   SC64_GRID_GET(path_walkable, (turn + step) * MAP_COLS + col)) turn += step;
            if (turn != lip) return 0;
        } else {
            turn += step;
            if (!SC64_GRID_GET(path_walkable, turn * MAP_COLS + col)) return 0;
        }
    }
}

static int __attribute__((noinline))
frontier_separator_step(int col, int row, int goal_col, int goal_row)
{
    /* The complete set of first neighbors and terminals must stay on the
     * appropriate sides of the row used for the lower bound. */
    int from_above = row < FRONTIER_SEPARATOR_ROW - 1 &&
                     goal_row > FRONTIER_SEPARATOR_ROW + 1;
    if (!from_above && !(row > FRONTIER_SEPARATOR_ROW + 1 &&
                         goal_row < FRONTIER_SEPARATOR_ROW - 1)) return -1;
    if (!frontier_separator_valid) frontier_separator_prepare();
    if (!frontier_separator_count) return -1;

    int goal_open = SC64_GRID_GET(path_walkable, goal_row * MAP_COLS + goal_col);
    int x0 = goal_open ? goal_col : limit(goal_col - 1, 0, MAP_COLS - 1);
    int x1 = goal_open ? goal_col : limit(goal_col + 1, 0, MAP_COLS - 1);
    int y0 = goal_open ? goal_row : goal_row - 1;
    int y1 = goal_open ? goal_row : goal_row + 1;
    int best = 256, first_x = 0, first_y = 0, tx = 0, ty = 0, crossing = 0;
    static const signed char dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};

    /* Every route crosses this row at an open column p. For each interval,
     * clamping the first-neighbor column to that interval minimizes
     * abs(nx-p)+abs(x-p). In a tie, retain the earlier BFS direction. */
    for (int dir = 0; dir < 4; ++dir) {
        int nx = col + dx[dir], ny = row + dy[dir];
        if ((unsigned)nx >= MAP_COLS || (unsigned)ny >= MAP_ROWS ||
            !SC64_GRID_GET(path_walkable, ny * MAP_COLS + nx)) continue;
        for (int k = 0; k < frontier_separator_count; ++k) {
            int p = limit(nx, frontier_separator_lo[k], frontier_separator_hi[k]);
            int first_cost = FAST_ABS(nx - p);
            for (int y = y0; y <= y1; ++y) {
                if ((unsigned)y >= MAP_ROWS) continue;
                int base = first_cost + FAST_ABS(ny - y);
                for (int x = x0; x <= x1; ++x) {
                    int cost = base + FAST_ABS(x - p);
                    if (cost >= best || !SC64_GRID_GET(path_walkable, y * MAP_COLS + x)) continue;
                    best = cost;
                    first_x = nx;
                    first_y = ny;
                    tx = x;
                    ty = y;
                    crossing = p;
                }
            }
        }
    }
    if (best == 256) return -1;
    /* A witness proves attainment of the global bound for the preferred
     * direction. A reachable open goal supersedes the legacy near-goal
     * fallback. A blocked goal accepts any walkable tile in its 3 by 3. */
    if (!frontier_separator_leg(first_x, first_y, crossing) ||
        !frontier_separator_leg(tx, ty, crossing)) return -1;
    return first_x + first_y * 256;
}
#endif
