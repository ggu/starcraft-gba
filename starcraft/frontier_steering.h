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

static int GBA_HOT __attribute__((noinline))
frontier_steer_best(const Unit *q, int speed, int from_cell, const s8 dx[8], const s8 dy[8])
{
    int blocked = frontier_steer_mask(q, speed);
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
