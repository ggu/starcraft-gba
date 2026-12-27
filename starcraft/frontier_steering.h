/* SPDX-License-Identifier: GPL-3.0-or-later */
#if !defined(SC_ORIGINAL_SKIRMISH) || defined(SC64_RACES) || \
    defined(SC64_IMPORTED_MISSION) || defined(SC64_CONTACT_CACHE) || \
    defined(SC64_COLLISION_STEER_LIST)
#error "Frontier steering masks require the original standalone collision rules"
#endif

/* A neighbor blocks a heading if that step ends within six pixels and
 * does not increase separation. Each table entry covers all eight headings
 * in the same order as move_toward. */
#define FRONTIER_STEER_SQUARE(x) ((x) * (x))
#define FRONTIER_STEER_DISTANCE(x, y) (FRONTIER_STEER_SQUARE(x) + FRONTIER_STEER_SQUARE(y))
#define FRONTIER_STEER_BLOCK(x, y, dx, dy) \
    (FRONTIER_STEER_DISTANCE((x) - (dx), (y) - (dy)) < 36 && \
     FRONTIER_STEER_DISTANCE((x) - (dx), (y) - (dy)) <= FRONTIER_STEER_DISTANCE(x, y))
#define FRONTIER_STEER_ENTRY(x, y, speed) \
    (FRONTIER_STEER_BLOCK(x, y, speed, 0) | \
     (FRONTIER_STEER_BLOCK(x, y, speed, speed) << 1) | \
     (FRONTIER_STEER_BLOCK(x, y, 0, speed) << 2) | \
     (FRONTIER_STEER_BLOCK(x, y, -speed, speed) << 3) | \
     (FRONTIER_STEER_BLOCK(x, y, -speed, 0) << 4) | \
     (FRONTIER_STEER_BLOCK(x, y, -speed, -speed) << 5) | \
     (FRONTIER_STEER_BLOCK(x, y, 0, -speed) << 6) | \
     (FRONTIER_STEER_BLOCK(x, y, speed, -speed) << 7))
#define FRONTIER_STEER_ROW(y, s) { \
    FRONTIER_STEER_ENTRY(-7, y, s), FRONTIER_STEER_ENTRY(-6, y, s), \
    FRONTIER_STEER_ENTRY(-5, y, s), FRONTIER_STEER_ENTRY(-4, y, s), \
    FRONTIER_STEER_ENTRY(-3, y, s), FRONTIER_STEER_ENTRY(-2, y, s), \
    FRONTIER_STEER_ENTRY(-1, y, s), FRONTIER_STEER_ENTRY( 0, y, s), \
    FRONTIER_STEER_ENTRY( 1, y, s), FRONTIER_STEER_ENTRY( 2, y, s), \
    FRONTIER_STEER_ENTRY( 3, y, s), FRONTIER_STEER_ENTRY( 4, y, s), \
    FRONTIER_STEER_ENTRY( 5, y, s), FRONTIER_STEER_ENTRY( 6, y, s), \
    FRONTIER_STEER_ENTRY( 7, y, s), 0 }
#define FRONTIER_STEER_TABLE(s) { \
    FRONTIER_STEER_ROW(-7, s), FRONTIER_STEER_ROW(-6, s), FRONTIER_STEER_ROW(-5, s), \
    FRONTIER_STEER_ROW(-4, s), FRONTIER_STEER_ROW(-3, s), FRONTIER_STEER_ROW(-2, s), \
    FRONTIER_STEER_ROW(-1, s), FRONTIER_STEER_ROW( 0, s), FRONTIER_STEER_ROW( 1, s), \
    FRONTIER_STEER_ROW( 2, s), FRONTIER_STEER_ROW( 3, s), FRONTIER_STEER_ROW( 4, s), \
    FRONTIER_STEER_ROW( 5, s), FRONTIER_STEER_ROW( 6, s), FRONTIER_STEER_ROW( 7, s) }
static const u8 frontier_steer_masks[2][15][16] = {
    FRONTIER_STEER_TABLE(1),
    FRONTIER_STEER_TABLE(2),
};
#undef FRONTIER_STEER_TABLE
#undef FRONTIER_STEER_ROW
#undef FRONTIER_STEER_ENTRY
#undef FRONTIER_STEER_BLOCK
#undef FRONTIER_STEER_DISTANCE
#undef FRONTIER_STEER_SQUARE

static int GBA_HOT __attribute__((noinline))
frontier_steer_mask(const Unit *q, int speed)
{
    if (!sc64_unit_bucket_active || (unsigned)(speed - 1) >= 2 ||
        (unsigned)q->x >= WORLD_W || (unsigned)q->y >= WORLD_H)
        return -1;
    int x = q->x, y = q->y, reach = speed + 5;
    int min_col = limit((x - reach) >> 4, 0, MAP_COLS - 1);
    int max_col = limit((x + reach) >> 4, 0, MAP_COLS - 1);
    int min_row = limit((y - reach) >> 4, 0, MAP_ROWS - 1);
    int max_row = limit((y + reach) >> 4, 0, MAP_ROWS - 1);
    int blocked = 0;
    const u8 (*masks)[16] = frontier_steer_masks[speed - 1];
    for (int row = min_row; row <= max_row; ++row)
        for (int col = min_col; col <= max_col; ++col)
            for (int i = sc64_unit_bucket_head[col + row * MAP_COLS]; i != 0xff;
                 i = sc64_unit_bucket_next[i]) {
                if (&u[i] == q || !u[i].alive || SC64_TRANSPORT_LOADED(&u[i]) ||
                    SC64_SCARAB_NONCOLLIDING_IN_CHAIN(&u[i])) continue;
                unsigned dx = u[i].x - x + 7, dy = u[i].y - y + 7;
                if (dx < 15 && dy < 15) {
                    blocked |= masks[dy][dx];
                    if (blocked == 255) return blocked;
                }
            }
    return blocked;
}

/* The intended step and its alternatives see exactly the same live buckets.
 * A zero step has no heading. Use the scalar predicate for it and for
 * unsupported snapshots. The caller steps by -speed, 0 or speed per axis. */
static inline int
frontier_step_clear(const Unit *q, int nx, int ny, int blocked)
{
    if (blocked < 0 || (nx == q->x && ny == q->y)) return unit_step_clear(q, nx, ny);
    if ((unsigned)nx >= WORLD_W || (unsigned)ny >= WORLD_H) return 0;
    static const u8 heading[3][3] = {{32,64,128}, {16,0,1}, {8,4,2}};
    int col = (nx > q->x) - (nx < q->x) + 1;
    int row = (ny > q->y) - (ny < q->y) + 1;
    return !(blocked & heading[row][col]);
}

/* For a step s*d toward offset v, minimizing |v-s*d|^2 maximizes
 * 2*v.d - s*(|d|^2-1). Diagonals pay one extra s. Strict comparisons
 * in the original direction order keep the first heading on ties. */
static inline int frontier_rank_heading(unsigned blocked, int x, int y, int speed)
{
    int best = -1, score = -0x7fffffff;
#define TRY_HEADING(i, value) do {                        \
    int gain = (value);                                   \
    if (!(blocked & (1u << (i))) && gain > score) {      \
        best = (i);                                       \
        score = gain;                                     \
    }                                                     \
} while (0)
    TRY_HEADING(0,  x);
    TRY_HEADING(1,  x + y - speed);
    TRY_HEADING(2,      y);
    TRY_HEADING(3, -x + y - speed);
    TRY_HEADING(4, -x);
    TRY_HEADING(5, -x - y - speed);
    TRY_HEADING(6,     -y);
    TRY_HEADING(7,  x - y - speed);
#undef TRY_HEADING
    return best;
}

static int __attribute__((noinline))
frontier_steer_fallback(const Unit *q, int speed, int from_cell, const s8 dx[8], const s8 dy[8],
                    int blocked)
{
    int best = -1, best_cost = 0x7fffffff;
    int tx = q->path_x, ty = q->path_y;
    for (int i = 0; i < 8; ++i) {
        int x = q->x + dx[i] * speed, y = q->y + dy[i] * speed;
        if ((unsigned)x >= WORLD_W || (unsigned)y >= WORLD_H) continue;
        if (blocked >= 0 && (blocked & (1 << i))) continue;
        int distance_x = x - tx, distance_y = y - ty;
        int cost = distance_x * distance_x + distance_y * distance_y;
        if (cost >= best_cost) continue;
        int col = x >> 4, row = y >> 4, cell = col + row * MAP_COLS;
        if (path_grid_valid ? cell != from_cell && !SC64_GRID_GET(path_walkable, cell)
                            : !is_traversable(col, row, from_cell)) continue;
        if (blocked < 0 && !unit_step_clear(q, x, y)) continue;
        best = i;
        best_cost = cost;
    }
    return best;
}

static int GBA_HOT __attribute__((noinline))
frontier_steer_best(const Unit *q, int speed, int from_cell, const s8 dx[8], const s8 dy[8],
                    int blocked)
{
    if (blocked < 0 || !path_grid_valid)
        return frontier_steer_fallback(q, speed, from_cell, dx, dy, blocked);

    int x = 2 * (q->path_x - q->x), y = 2 * (q->path_y - q->y);
    /* Each rejected destination eliminates one heading. Check terrain
     * only for the current winner, including the occupied-start rule. */
    while (blocked != 255) {
        int i = frontier_rank_heading((unsigned)blocked, x, y, speed);
        int nx = q->x + dx[i] * speed, ny = q->y + dy[i] * speed;
        if ((unsigned)nx < WORLD_W && (unsigned)ny < WORLD_H) {
            int cell = (nx >> 4) + (ny >> 4) * MAP_COLS;
            if (cell == from_cell || SC64_GRID_GET(path_walkable, cell)) return i;
        }
        blocked |= 1 << i;
    }
    return -1;
}
