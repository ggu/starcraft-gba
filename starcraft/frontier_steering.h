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
    int blocked = 0, self = (int)(q - u);
    const u8 (*masks)[16] = frontier_steer_masks[speed - 1];
    /* Offsets plus seven in the high half: one unsigned compare per axis. */
    u32 left = (u32)(x - 7) << 16, top = (u32)(y - 7) << 16;
    for (int row = min_row; row <= max_row; ++row)
        for (int col = min_col; col <= max_col; ++col)
            for (int i = sc64_unit_bucket_head[col + row * MAP_COLS]; i != 0xff;
                 i = sc64_unit_bucket_next[i]) {
                /* Test the offset window in the mirror before the slot's state. */
                u32 xy = frontier_actor_xy[i];
                u32 dx = (xy << 16) - left;
                if (dx >= 15u << 16) continue;
                u32 dy = (xy & 0xffff0000u) - top;
                if (dy >= 15u << 16 || i == self || !u[i].alive || SC64_TRANSPORT_LOADED(&u[i]) ||
                    SC64_SCARAB_NONCOLLIDING_IN_CHAIN(&u[i])) continue;
                FRONTIER_ACTOR_XY_CHECK(i, u[i].x, u[i].y);
                blocked |= masks[dy >> 16][dx >> 16];
                if (blocked == 255) return blocked;
            }
    return blocked;
}

/* move_toward() steps each axis by zero or the mask's speed. A nonzero
 * in-world step is one of the mask's headings, and its bit is the
 * unit_step_clear() predicate. Other steps use the general query. */
_Static_assert(WORLD_W == 1024 && WORLD_H == 1024, "one bounds test covers both axes");
static int GBA_HOT __attribute__((noinline))
frontier_step_clear(const Unit *q, int nx, int ny, int blocked)
{
    int hx = nx - q->x, hy = ny - q->y;
    if (blocked < 0 || !(hx | hy) || (unsigned)(nx | ny) >= WORLD_W)
        return unit_step_clear(q, nx, ny);
    /* Three bits per heading, indexed by sign(x) + 3 * sign(y) + 4. */
    unsigned key = (unsigned)((hx > 0) - (hx < 0) + 3 * ((hy > 0) - (hy < 0)) + 4);
    return !((unsigned)blocked >> ((0x14c09f5u >> (3 * key)) & 7u) & 1u);
}

/* Heading offsets plus one, two bits per heading, in move_toward() order. */
#define FRONTIER_STEER_DX1 0x901au /* 1, 1, 0, -1, -1, -1, 0, 1 */
#define FRONTIER_STEER_DY1 0x01a9u /* 0, 1, 1, 1, 0, -1, -1, -1 */

/* frontier_steer_best() for a known mask and a valid walk grid: the same
 * filters in the same order, with the mover's coordinates in registers. */
static int GBA_HOT __attribute__((noinline))
frontier_steer_pick(const Unit *q, int speed, int from_cell, unsigned blocked)
{
    int qx = q->x, qy = q->y, tx = q->path_x, ty = q->path_y;
    int best = -1, best_cost = 0x7fffffff;
    unsigned dxs = FRONTIER_STEER_DX1, dys = FRONTIER_STEER_DY1, open = ~blocked & 0xffu;
    for (int i = 0; open; ++i, dxs >>= 2, dys >>= 2, open >>= 1) {
        if (!(open & 1u)) continue;
        int x = qx + ((int)(dxs & 3u) - 1) * speed, y = qy + ((int)(dys & 3u) - 1) * speed;
        if ((unsigned)(x | y) >= WORLD_W) continue;
        int distance_x = x - tx, distance_y = y - ty;
        int cost = distance_x * distance_x + distance_y * distance_y;
        if (cost >= best_cost) continue;
        int cell = (x >> 4) + (y >> 4) * MAP_COLS;
        if (cell != from_cell && !SC64_GRID_GET(path_walkable, cell)) continue;
        best = i;
        best_cost = cost;
    }
    return best;
}

/* The general query for a mover the neighbor buckets cannot describe. */
static int __attribute__((noinline))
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
