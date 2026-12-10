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

/* The mask of a mover at x, y. The mover needs no slot: its own entry is
 * the table's centre, which blocks nothing. */
static int GBA_HOT __attribute__((noinline))
frontier_steer_mask_at(int x, int y, int speed)
{
    if (!sc64_unit_bucket_active || (unsigned)(speed - 1) >= 2 ||
        (unsigned)x >= WORLD_W || (unsigned)y >= WORLD_H)
        return -1;
    int reach = speed + 5;
    int min_col = limit((x - reach) >> 4, 0, MAP_COLS - 1);
    int max_col = limit((x + reach) >> 4, 0, MAP_COLS - 1);
    int min_row = limit((y - reach) >> 4, 0, MAP_ROWS - 1);
    int max_row = limit((y + reach) >> 4, 0, MAP_ROWS - 1);
    /* The window spans at most two cells on each axis. Queue up to four
     * chain heads in one word, low byte first; 0xff ends the queue. */
    u32 chains = 0xffffffffu;
    for (int row = min_row; row <= max_row; ++row)
        for (int col = min_col; col <= max_col; ++col) {
            u32 head = sc64_unit_bucket_head[col + row * MAP_COLS];
            if (head != 0xff) chains = chains << 8 | head;
        }
    /* OR is order-free, so the chains may be walked in any order. The
     * mover's own entry is the table's centre, which blocks nothing. */
    const u8 *masks = &frontier_steer_masks[speed - 1][0][0];
    /* Offsets plus seven in the high half: one unsigned compare per axis. */
    u32 left = (u32)(x - 7) << 16, top = (u32)(y - 7) << 16;
    unsigned blocked = 0, i;
    while ((i = chains & 0xffu) != 0xffu) {
        chains = chains >> 8 | 0xff000000u;
        do {
            /* Test the offset window in the mirror before the slot's state. */
            u32 xy = frontier_actor_xy[i];
            u32 dx = (xy << 16) - left;
            if (dx < 15u << 16) {
                u32 dy = (xy & 0xffff0000u) - top;
                /* A unit killed this update has the dead entry, which no
                 * window contains (frontier_actor_xy.h). */
                if (dy < 15u << 16 && !SC64_TRANSPORT_LOADED(&u[i]) &&
                    !SC64_SCARAB_NONCOLLIDING_IN_CHAIN(&u[i])) {
                    FRONTIER_ACTOR_ALIVE_CHECK(i);
                    FRONTIER_ACTOR_XY_CHECK(i, u[i].x, u[i].y);
                    /* The low half of dy is zero: dy >> 12 is the row times 16. */
                    blocked |= masks[(dy >> 12) + (dx >> 16)];
                    if (blocked == 255) return 255;
                }
            }
            i = sc64_unit_bucket_next[i];
        } while (i != 0xffu);
    }
    return (int)blocked;
}

static inline int
frontier_steer_mask(const Unit *q, int speed)
{
    return frontier_steer_mask_at(q->x, q->y, speed);
}

/* move_toward() steps each axis by zero or the mask's speed. A nonzero
 * in-world step is one of the mask's headings, and its bit is the
 * unit_step_clear() predicate. Other steps use the general query. */
_Static_assert(WORLD_W == 1024 && WORLD_H == 1024, "one bounds test covers both axes");
static inline __attribute__((always_inline)) int
frontier_step_clear_at(const Unit *q, int qx, int qy, int nx, int ny, int blocked)
{
    int hx = nx - qx, hy = ny - qy;
    if (blocked < 0 || !(hx | hy) || (unsigned)(nx | ny) >= WORLD_W)
        return unit_step_clear(q, nx, ny);
    /* Three bits per heading, indexed by sign(x) + 3 * sign(y) + 4. */
    unsigned key = (unsigned)((hx > 0) - (hx < 0) + 3 * ((hy > 0) - (hy < 0)) + 4);
    return !((unsigned)blocked >> ((0x14c09f5u >> (3 * key)) & 7u) & 1u);
}

static inline int
frontier_step_clear(const Unit *q, int nx, int ny, int blocked)
{
    return frontier_step_clear_at(q, q->x, q->y, nx, ny, blocked);
}

/* Heading offsets plus one, two bits per heading, in move_toward() order. */
#define FRONTIER_STEER_DX1 0x901au /* 1, 1, 0, -1, -1, -1, 0, 1 */
#define FRONTIER_STEER_DY1 0x01a9u /* 0, 1, 1, 1, 0, -1, -1, -1 */

/* frontier_steer_best() for a known mask and a valid walk grid. Heading i
 * moves by s * d_i, so its cost |q + s d_i - t|^2 is |q - t|^2 plus
 * 2 s d_i.(q - t) + s^2 |d_i|^2. The first term is common to every
 * heading, so the rest orders them exactly. The best heading is the
 * cheapest open, in-world, walkable one, the lowest index on ties: take
 * the cheapest open heading (lowest index on ties) until one passes. */
static inline __attribute__((always_inline)) int
frontier_steer_pick_at(int qx, int qy, int tx, int ty, int speed, int from_cell,
                       unsigned blocked)
{
    int p = 2 * speed * (qx - tx), r = 2 * speed * (qy - ty);
    int axis = speed * speed, diagonal = axis + axis;
    unsigned open = ~blocked & 0xffu;
    while (open) {
        int best = 0, low = 0x7fffffff;
#define FRONTIER_STEER_TRY(i, cost) \
        if ((open >> (i) & 1u) && (cost) < low) { best = (i); low = (cost); }
        FRONTIER_STEER_TRY(0, p + axis)
        FRONTIER_STEER_TRY(1, p + r + diagonal)
        FRONTIER_STEER_TRY(2, r + axis)
        FRONTIER_STEER_TRY(3, r - p + diagonal)
        FRONTIER_STEER_TRY(4, axis - p)
        FRONTIER_STEER_TRY(5, diagonal - p - r)
        FRONTIER_STEER_TRY(6, axis - r)
        FRONTIER_STEER_TRY(7, p - r + diagonal)
#undef FRONTIER_STEER_TRY
        int x = qx + ((int)(FRONTIER_STEER_DX1 >> 2 * best & 3u) - 1) * speed;
        int y = qy + ((int)(FRONTIER_STEER_DY1 >> 2 * best & 3u) - 1) * speed;
        if ((unsigned)(x | y) < WORLD_W) {
            int cell = (x >> 4) + (y >> 4) * MAP_COLS;
            if (cell == from_cell || SC64_GRID_GET(path_walkable, cell)) return best;
        }
        open &= ~(1u << best);
    }
    return -1;
}

static inline int
frontier_steer_pick(const Unit *q, int speed, int from_cell, unsigned blocked)
{
    return frontier_steer_pick_at(q->x, q->y, q->path_x, q->path_y, speed, from_cell, blocked);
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

/* move_toward() after the waypoint update. Nothing here writes the mover's
 * record before its new position (the walk grid build writes only the
 * grid), so its coordinates and waypoint stay in registers. */
static inline __attribute__((always_inline)) void
frontier_move_step(Unit *q, int speed)
{
    static const s8 dx[8] = {1,1,0,-1,-1,-1,0,1};
    static const s8 dy[8] = {0,1,1,1,0,-1,-1,-1};
    int qx = q->x, qy = q->y, waypoint_x = q->path_x, waypoint_y = q->path_y;
    int nx = qx < waypoint_x ? qx + speed : qx > waypoint_x ? qx - speed : qx;
    int ny = qy < waypoint_y ? qy + speed : qy > waypoint_y ? qy - speed : qy;
    /* A step that stays in the mover's cell (the same truncating division)
     * is traversable once the walk grid is valid; otherwise the call may
     * also build the grid, so it is made as before. */
    if ((!path_grid_valid || nx / 16 != qx / 16 || ny / 16 != qy / 16) &&
        !is_traversable(nx / 16, ny / 16, (qx / 16) + (qy / 16) * MAP_COLS)) {
        q->path_timer = 0;
        q->path_retry = 3;
        return;
    }
    /* One neighbor scan answers both the intended step and the detour. */
    int steer_blocked = frontier_steer_mask_at(qx, qy, speed);
    if (!frontier_step_clear_at(q, qx, qy, nx, ny, steer_blocked)) {
        int from_cell = qx / 16 + (qy / 16) * MAP_COLS;
        int best = steer_blocked >= 0 && path_grid_valid
            ? frontier_steer_pick_at(qx, qy, waypoint_x, waypoint_y, speed, from_cell,
                                     (unsigned)steer_blocked)
            : frontier_steer_best(q, speed, from_cell, dx, dy);
        if (best < 0) {
            q->path_timer = 0;
            q->path_retry = 6;
            return;
        }
        nx = qx + dx[best] * speed;
        ny = qy + dy[best] * speed;
    }
    if (((qx ^ nx) | (qy ^ ny)) >> 5) frontier_target_cross(q, nx, ny);
    q->x = nx;
    q->y = ny;
    /* For a live, linked mover that stays in its cell the bucket move only
     * rewrites the mirror entry. Every other case takes the full move,
     * which writes only the collision index and the mirror. */
    unsigned slot = (unsigned)(q - u);
    if (sc64_unit_bucket_active && (unsigned)(nx | ny) < WORLD_W && slot < MAX_UNITS &&
        sc64_unit_bucket_cell[slot] == (u16)sc64_unit_bucket_cell_at(nx, ny) && q->alive)
        frontier_actor_xy[slot] = FRONTIER_ACTOR_XY(nx, ny);
    else
        sc64_unit_bucket_move(q);
    if (FAST_ABS(nx - waypoint_x) <= speed && FAST_ABS(ny - waypoint_y) <= speed)
        q->path_timer = 0;
}
