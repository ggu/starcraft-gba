/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_ROUTE_SEPARATOR_H
#define FRONTIER_ROUTE_SEPARATOR_H

/* Probe the center cut on each axis for a sparse set of crossing intervals.
 * The live-grid summaries are invalidated with the point memo. */
enum { FRONTIER_SEPARATOR_ROW = MAP_ROWS / 2, FRONTIER_SEPARATOR_MAX_RUNS = 3 };
typedef struct {
    u8 valid, count, above, below;
    u8 lo[FRONTIER_SEPARATOR_MAX_RUNS], hi[FRONTIER_SEPARATOR_MAX_RUNS];
} FrontierSeparator;
static FrontierSeparator frontier_separators[2];
/* Open tiles in a row along a portal column, counted from the cut toward
 * lower (index 1) or higher (index 0) rows of the axis's frame; 0xff marks
 * an unknown count. Filled on first use and reset when a cut is prepared,
 * which every walk-grid change forces. */
static u8 frontier_separator_runs[2][2][MAP_COLS];
/* Leg answers for the current cuts, direct mapped. Each entry holds the
 * key (axis, tile, portal) in bits 0-18, the answer in bit 19 and the cut
 * epoch above. The epoch advances when a cut is prepared. */
enum { FRONTIER_SEPARATOR_LEGS = 64 };
static u32 frontier_separator_legs[FRONTIER_SEPARATOR_LEGS];
static u16 frontier_separator_epoch;

static inline int frontier_separator_open(int col, int row, int transpose)
{
    unsigned cell = transpose ? row + col * MAP_COLS : col + row * MAP_COLS;
    return SC64_GRID_GET(path_walkable, cell);
}

#ifdef SC_FRONTIER_ROUTE_BIT_SPANS
/* Bit i is set when map column FRONTIER_SEPARATOR_ROW - 5 + i differs from
 * the central column in some row: the transposed band test for all the
 * rows prepare() may probe, read from the route rows in one pass. */
static unsigned frontier_separator_column_differs(void)
{
    unsigned differ = 0;
    for (int r = 0; r < MAP_ROWS; ++r) {
        unsigned w = (unsigned)(frontier_route_rows[r] >> (FRONTIER_SEPARATOR_ROW - 5));
        differ |= w ^ (0u - ((w >> 5) & 1u));
    }
    return differ;
}
#endif

static int frontier_separator_same_cut(int row, int transpose)
{
    if (!transpose) {
        enum { ROW_BYTES = sizeof path_walkable / MAP_ROWS };
        return memcmp(path_walkable + FRONTIER_SEPARATOR_ROW * ROW_BYTES,
                      path_walkable + row * ROW_BYTES, ROW_BYTES) == 0;
    }
    for (int col = 0; col < MAP_COLS; ++col)
        if (frontier_separator_open(col, row, transpose) !=
            frontier_separator_open(col, FRONTIER_SEPARATOR_ROW, transpose)) return 0;
    return 1;
}

static void frontier_separator_prepare(FrontierSeparator *cut, int transpose)
{
    memset(frontier_separator_runs[transpose], 0xff, sizeof frontier_separator_runs[transpose]);
    if (++frontier_separator_epoch == 1u << 12) {
        memset(frontier_separator_legs, 0, sizeof frontier_separator_legs);
        frontier_separator_epoch = 1;
    }
    unsigned count = 0;
    unsigned width = 0;
    cut->valid = 1;
    cut->count = 0;
    for (int x = 0; x < MAP_COLS; ++x) {
        if (!frontier_separator_open(x, FRONTIER_SEPARATOR_ROW, transpose)) continue;
        if (count == FRONTIER_SEPARATOR_MAX_RUNS) return;
        int lo = x;
        while (x + 1 < MAP_COLS &&
               frontier_separator_open(x + 1, FRONTIER_SEPARATOR_ROW, transpose)) ++x;
        cut->lo[count] = (u8)lo;
        cut->hi[count++] = (u8)x;
        width += (unsigned)(x - lo + 1);
        if (width > MAP_COLS / 2) return;
    }
    if (!count) return;
    cut->count = (u8)count;

    /* Find the two lips of a short band of identical rows for the last
     * candidate turn. Longer bands can still use the central cut. */
    int above = FRONTIER_SEPARATOR_ROW - 1, below = FRONTIER_SEPARATOR_ROW + 1;
#ifdef SC_FRONTIER_ROUTE_BIT_SPANS
    if (transpose) {
        unsigned differ = frontier_separator_column_differs();
        while (above > FRONTIER_SEPARATOR_ROW - 5 &&
               !((differ >> (above - (FRONTIER_SEPARATOR_ROW - 5))) & 1u)) --above;
        while (below < FRONTIER_SEPARATOR_ROW + 5 &&
               !((differ >> (below - (FRONTIER_SEPARATOR_ROW - 5))) & 1u)) ++below;
    } else
#endif
    {
        while (above > FRONTIER_SEPARATOR_ROW - 5 &&
               frontier_separator_same_cut(above, transpose)) --above;
        while (below < FRONTIER_SEPARATOR_ROW + 5 &&
               frontier_separator_same_cut(below, transpose)) ++below;
    }
    cut->above = (u8)above;
    cut->below = (u8)below;
}

/* Walk from the cut toward row along the portal column while the next
 * tile is open; stop at the row. The open run is counted once per portal
 * and direction. */
static int frontier_separator_first_clear(int transpose, int portal, int row, int step)
{
    u8 *run = &frontier_separator_runs[transpose][step > 0][portal];
    if (*run == 0xff) {
        int r = FRONTIER_SEPARATOR_ROW;
        while ((unsigned)(r - step) < MAP_ROWS && frontier_separator_open(portal, r - step, transpose))
            r -= step;
        *run = (u8)(step * (FRONTIER_SEPARATOR_ROW - r));
    }
    int distance = step * (FRONTIER_SEPARATOR_ROW - row);
    return FRONTIER_SEPARATOR_ROW - step * (*run < distance ? *run : distance);
}

/* A concrete monotone vertical-horizontal-vertical path to the crossing
 * cell. Probe the first four rows and the near lip of the band. */
static int frontier_separator_leg_walk(const FrontierSeparator *cut, int transpose,
                                       int col, int row, int portal)
{
    int step = row < FRONTIER_SEPARATOR_ROW ? 1 : -1;
    int lip = step > 0 ? cut->above : cut->below;
    if (step * (lip - row) < 0) lip = FRONTIER_SEPARATOR_ROW;
    int turn = row;
    /* Stop just past the first obstacle encountered from the separator.
     * A turn any earlier along the leg would run into that obstacle. */
    int first_clear = frontier_separator_first_clear(transpose, portal, row, step);
    for (int i = 0; ; ++i) {
        if (step * (turn - first_clear) >= 0) {
            int x = col, dx = col < portal ? 1 : -1;
            while (x != portal &&
                   frontier_separator_open(x + dx, turn, transpose)) x += dx;
            if (x == portal) return 1;
        }
        if (turn == FRONTIER_SEPARATOR_ROW || i == 4) return 0;
        if (i == 3) {
            /* Verify that the source column can reach the lip. If we are
             * already inside the band, use the separator row instead. */
            if (step * (lip - turn) <= 0) lip = FRONTIER_SEPARATOR_ROW;
            while (turn != lip &&
                   frontier_separator_open(col, turn + step, transpose)) turn += step;
            if (turn != lip) return 0;
        } else {
            turn += step;
            if (!frontier_separator_open(col, turn, transpose)) return 0;
        }
    }
}

#ifdef SC_FRONTIER_ROUTE_BIT_SPANS
static uint64_t frontier_route_fill_row(uint64_t seeds, uint64_t open, int to_right);

/* Whether a monotone path joins two open tiles: any path whose length is
 * their Manhattan distance. Sweep the rows between them in the walk-grid
 * frame, filling each row toward the far column from the reachable tiles
 * of the previous one. A fill in one direction never reaches behind the
 * cut tile, and tiles past the far column cannot lead back to it.
 * Transposing the frame keeps a path monotone. */
static int frontier_separator_leg_exact(int transpose, int col, int row, int portal)
{
    int ax = transpose ? row : col, ay = transpose ? col : row;
    int bx = transpose ? FRONTIER_SEPARATOR_ROW : portal;
    int by = transpose ? portal : FRONTIER_SEPARATOR_ROW;
    int to_right = ax > bx, step = ay > by ? 1 : -1;
    uint64_t reach = UINT64_C(1) << bx;
    for (int y = by; ; y += step) {
        reach = frontier_route_fill_row(reach, frontier_route_rows[y], to_right);
        if (!reach || y == ay) break;
    }
    return (int)(reach >> ax) & 1;
}
#endif

/* A leg depends only on the grid, its cut and its arguments. */
static int __attribute__((noinline)) frontier_separator_leg(const FrontierSeparator *cut, int transpose,
                                  int col, int row, int portal)
{
    u32 key = (u32)transpose | (u32)col << 1 | (u32)row << 7 | (u32)portal << 13;
    u32 *entry = &frontier_separator_legs[(key * 0x9e3779b1u) >> 26];
    u32 tag = key | (u32)frontier_separator_epoch << 20;
    if ((*entry & ~(1u << 19)) == tag) return (int)(*entry >> 19) & 1;
    int clear = frontier_separator_leg_walk(cut, transpose, col, row, portal);
#ifdef SC_FRONTIER_ROUTE_BIT_SPANS
    /* The walk tries a few path shapes; settle its misses exactly. */
    if (!clear) clear = frontier_separator_leg_exact(transpose, col, row, portal);
#endif
    *entry = tag | (u32)clear << 19;
    return clear;
}

#ifdef FRONTIER_SEPARATOR_TEST
static int frontier_separator_force_general;
#endif
/* Route planning spends most of its time here and in the legs. With the
 * leg memo both run seldom enough that they stay in ROM: their IWRAM is
 * worth more to the per-frame passes (measured on the Foundry census and
 * benchmarks). */
static int __attribute__((noinline))
frontier_separator_axis_step(int col, int row, int goal_col, int goal_row, int transpose)
{
    /* The complete set of first neighbors and terminals must stay on the
     * appropriate sides of the row used for the lower bound. */
    int from_above = row < FRONTIER_SEPARATOR_ROW - 1 &&
                     goal_row > FRONTIER_SEPARATOR_ROW + 1;
    if (!from_above && !(row > FRONTIER_SEPARATOR_ROW + 1 &&
                         goal_row < FRONTIER_SEPARATOR_ROW - 1)) return -1;
    FrontierSeparator *cut = &frontier_separators[transpose];
    if (!cut->valid) frontier_separator_prepare(cut, transpose);
    if (!cut->count) return -1;

    int goal_open = frontier_separator_open(goal_col, goal_row, transpose);
    int x0 = goal_open ? goal_col : limit(goal_col - 1, 0, MAP_COLS - 1);
    int x1 = goal_open ? goal_col : limit(goal_col + 1, 0, MAP_COLS - 1);
    int y0 = goal_open ? goal_row : goal_row - 1;
    int y1 = goal_open ? goal_row : goal_row + 1;
    int best = 256, first_x = 0, first_y = 0, tx = 0, ty = 0, crossing = 0;
    static const signed char dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};

    /* Both legs are on opposite sides of the cut. For a given crossing,
     * the best terminal and its Manhattan lower bound can be reused by
     * every first neighbor that clamps to that column. */
#ifdef FRONTIER_SEPARATOR_TEST
    if (goal_open && !frontier_separator_force_general) {
#else
    if (goal_open) {
#endif
        /* An open goal is its own and only terminal: its Manhattan bound to
         * a crossing is closed-form. Same costs, order and strict ties as
         * the general loop below. */
        int count = cut->count, goal_base = FAST_ABS(goal_row - FRONTIER_SEPARATOR_ROW);
        int lo[FRONTIER_SEPARATOR_MAX_RUNS], hi[FRONTIER_SEPARATOR_MAX_RUNS];
        for (int k = 0; k < count; ++k) { lo[k] = cut->lo[k]; hi[k] = cut->hi[k]; }
        for (int dir = 0; dir < 4; ++dir) {
            int nx = col + (transpose ? dy[dir] : dx[dir]);
            int ny = row + (transpose ? dx[dir] : dy[dir]);
            if ((unsigned)nx >= MAP_COLS || (unsigned)ny >= MAP_ROWS ||
                !frontier_separator_open(nx, ny, transpose)) continue;
            int base = FAST_ABS(ny - FRONTIER_SEPARATOR_ROW) + goal_base;
            for (int k = 0; k < count; ++k) {
                int portal = nx < lo[k] ? lo[k] : nx > hi[k] ? hi[k] : nx;
                int cost = base + FAST_ABS(nx - portal) + FAST_ABS(goal_col - portal);
                if (cost >= best) continue;
                best = cost;
                first_x = nx;
                first_y = ny;
                crossing = portal;
            }
        }
        tx = goal_col;
        ty = goal_row;
    } else {
        struct { int portal, cost, x, y; } terminal[FRONTIER_SEPARATOR_MAX_RUNS];
        for (int k = 0; k < cut->count; ++k) terminal[k].portal = -1;
        for (int dir = 0; dir < 4; ++dir) {
            /* Enumerate the original R/L/D/U order even across the transpose. */
            int nx = col + (transpose ? dy[dir] : dx[dir]);
            int ny = row + (transpose ? dx[dir] : dy[dir]);
            if ((unsigned)nx >= MAP_COLS || (unsigned)ny >= MAP_ROWS ||
                !frontier_separator_open(nx, ny, transpose)) continue;
            for (int k = 0; k < cut->count; ++k) {
                int portal = limit(nx, cut->lo[k], cut->hi[k]);
                int first_cost = FAST_ABS(nx - portal) + FAST_ABS(ny - FRONTIER_SEPARATOR_ROW);
                if (terminal[k].portal != portal) {
                    terminal[k].portal = portal;
                    terminal[k].cost = 256;
                    for (int y = y0; y <= y1; ++y) {
                        if ((unsigned)y >= MAP_ROWS) continue;
                        int base = FAST_ABS(y - FRONTIER_SEPARATOR_ROW);
                        for (int x = x0; x <= x1; ++x) {
                            int cost = base + FAST_ABS(x - portal);
                            if (cost >= terminal[k].cost ||
                                !frontier_separator_open(x, y, transpose)) continue;
                            terminal[k].cost = cost;
                            terminal[k].x = x;
                            terminal[k].y = y;
                        }
                    }
                }
                int cost = first_cost + terminal[k].cost;
                if (cost >= best) continue;
                best = cost;
                first_x = nx;
                first_y = ny;
                tx = terminal[k].x;
                ty = terminal[k].y;
                crossing = portal;
            }
        }
    }
    if (best == 256) return -1;
    /* A witness proves attainment of the global bound for the preferred
     * direction. A reachable open goal supersedes the legacy near-goal
     * fallback. A blocked goal accepts any walkable tile in its 3 by 3. */
    if (!frontier_separator_leg(cut, transpose, first_x, first_y, crossing) ||
        !frontier_separator_leg(cut, transpose, tx, ty, crossing)) return -1;
    return transpose ? first_y + first_x * 256 : first_x + first_y * 256;
}
static int
frontier_separator_step(int col, int row, int goal_col, int goal_row)
{
    int first = frontier_separator_axis_step(col, row, goal_col, goal_row, 0);
    if (first != -1) return first;
    return frontier_separator_axis_step(row, col, goal_row, goal_col, 1);
}
#endif
