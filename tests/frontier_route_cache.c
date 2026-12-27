/* Differential tests of Frontier point routing against a scalar BFS. */
#include <stdio.h>
#include <stdlib.h>
#include "../starcraft/game.c"

typedef struct { int found, x, y; } PointRoute;

static PointRoute reference_route(int x, int y, int tx, int ty)
{
    static const int dx[] = {1, -1, 0, 0};
    static const int dy[] = {0, 0, 1, -1};
    u8 visited[MAP_CELLS] = {0};
    u16 queue[MAP_CELLS], first[MAP_CELLS];
    int start = limit(x / 16, 0, MAP_COLS - 1) + limit(y / 16, 0, MAP_ROWS - 1) * MAP_COLS;
    int goal_col = limit(tx / 16, 0, MAP_COLS - 1);
    int goal_row = limit(ty / 16, 0, MAP_ROWS - 1);
    int goal_open = SC64_GRID_GET(path_walkable, goal_col + goal_row * MAP_COLS);
    int head = 0, tail = 1, best = -1, best_distance = 3;

    queue[0] = first[start] = (u16)start;
    visited[start] = 1;
    while (head < tail) {
        int cell = queue[head++], col = cell % MAP_COLS, row = cell / MAP_COLS;
        int x_error = col - goal_col, y_error = row - goal_row;
        int distance = x_error * x_error + y_error * y_error;
        if (distance < best_distance) {
            best = cell;
            best_distance = distance;
            if (!distance || !goal_open) break;
        }
        for (int dir = 0; dir < 4; ++dir) {
            int nc = col + dx[dir], nr = row + dy[dir];
            if (nc < 0 || nc >= MAP_COLS || nr < 0 || nr >= MAP_ROWS) continue;
            int next = nc + nr * MAP_COLS;
            if (visited[next] || !SC64_GRID_GET(path_walkable, next)) continue;
            visited[next] = 1;
            first[next] = cell == start ? (u16)next : first[cell];
            queue[tail++] = (u16)next;
        }
    }
    if (best < 0) return (PointRoute){0, -123, -456};
    if (best == start) return (PointRoute){1, tx, ty};
    return (PointRoute){1, first[best] % MAP_COLS * 16 + 8,
                        first[best] / MAP_COLS * 16 + 8};
}

static void check_route(int x, int y, int tx, int ty, PointRoute expected)
{
    int nx = -123, ny = -456;
    int found = path_next_tile(x, y, tx, ty, &nx, &ny);
    if (found != expected.found || nx != expected.x || ny != expected.y) {
        fprintf(stderr, "mismatch %d,%d to %d,%d: %d %d,%d expected %d %d,%d\n",
                x, y, tx, ty, found, nx, ny, expected.found, expected.x, expected.y);
        exit(1);
    }
}

static unsigned rng = 19;
static unsigned random_value(void) { rng = rng * 1664525u + 1013904223u; return rng; }
static void check(int x, int y, int tx, int ty, int tx2, int ty2)
{
    PointRoute expected = reference_route(x, y, tx2, ty2);
    int nx, ny;
    frontier_route_cache_invalidate();
    check_route(x, y, tx2, ty2, expected);
    frontier_route_cache_invalidate();
    (void)path_next_tile(x, y, tx, ty, &nx, &ny);
    check_route(x, y, tx2, ty2, expected);
}

static void set_grid(const u8 (*cells)[2], size_t count)
{
    invalidate_path_grid();
    memset(path_walkable, 0, sizeof path_walkable);
    for (size_t i = 0; i < count; ++i)
        SC64_GRID_SET(path_walkable, cells[i][0] + cells[i][1] * MAP_COLS, 1);
    path_grid_valid = 1;
}

static void check_directed_routes(void)
{
    static const u8 x_first[][2] = {{3, 2}, {4, 2}, {4, 3}, {4, 4}};
    static const u8 y_first[][2] = {{2, 3}, {2, 4}, {3, 4}, {4, 4}};
    static const u8 bent_x_first[][2] = {{3, 2}, {3, 3}, {3, 4}, {2, 3}, {2, 4}, {4, 4}};
    static const u8 near_open_goal[][2] = {
        {3, 2}, {3, 3}, {2, 3}, {2, 4}, {2, 5}, {3, 5}, {4, 5}, {4, 4}
    };
    static const u8 blocked_projection[][2] = {{2, 3}, {2, 4}, {3, 4}};

    /* The starting cell stays blocked in each fixture. */
    set_grid(x_first, sizeof x_first / sizeof *x_first);
    check_route(40, 40, 72, 72, (PointRoute){1, 56, 40});
    set_grid(y_first, sizeof y_first / sizeof *y_first);
    check_route(40, 40, 72, 72, (PointRoute){1, 40, 56});
    set_grid(bent_x_first, sizeof bent_x_first / sizeof *bent_x_first);
    check_route(40, 40, 72, 72, (PointRoute){1, 56, 40});

    /* A nearer diagonal is visited first, but the open center is reachable. */
    set_grid(near_open_goal, sizeof near_open_goal / sizeof *near_open_goal);
    check_route(40, 40, 72, 72, (PointRoute){1, 40, 56});
    /* An isolated open center falls back to the first reachable diagonal. */
    invalidate_path_grid();
    SC64_GRID_SET(path_walkable, 4 + 5 * MAP_COLS, 0);
    path_grid_valid = 1;
    check_route(40, 40, 72, 72, (PointRoute){1, 56, 40});

    set_grid(blocked_projection, sizeof blocked_projection / sizeof *blocked_projection);
    check_route(40, 40, 72, 72, (PointRoute){1, 40, 56});
    set_grid(NULL, 0);
    check_route(56, 56, 64, 65, (PointRoute){1, 64, 65});
    check_route(56, 56, 79, 78, (PointRoute){1, 79, 78});
    check_route(-16, -16, -12, -24, (PointRoute){1, -12, -24});
    check_route(40, 40, 72, 72, (PointRoute){0, -123, -456});
}

static void check_authored_maps(void)
{
    static const int origins[][2] = {{585, 792}, {569, 792}, {184, 713}, {184, 697},
                                     {160, 160}, {864, 160}, {160, 864}, {864, 864}};
    game_init();
    for (int map = 0; map < ORIGINAL_MAP_COUNT; ++map) {
        original_skirmish_map = map;
        memset(b, 0, sizeof b);
        for (int seat = 0; seat < 4; ++seat) {
            b[seat].alive = 1;
            b[seat].x = original_skirmish_maps[map].start_x[seat];
            b[seat].y = original_skirmish_maps[map].start_y[seat];
        }
        invalidate_path_grid();
        build_path_grid();
        for (size_t i = 0; i < sizeof origins / sizeof *origins; ++i)
            for (int seat = 0; seat < 4; ++seat)
                check(origins[i][0], origins[i][1], b[seat].x, b[seat].y,
                      b[seat].x + 1, b[seat].y + 1);
    }
}

static PointRoute reference_depot(int x, int y, int cx, int cy)
{
    static const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
    u8 visited[MAP_CELLS] = {0};
    u16 queue[MAP_CELLS], first[MAP_CELLS];
    int start = limit(x / 16, 0, MAP_COLS - 1) + limit(y / 16, 0, MAP_ROWS - 1) * MAP_COLS;
    int head = 0, tail = 1;
    queue[0] = first[start] = (u16)start;
    visited[start] = 1;
    while (head < tail) {
        int cell = queue[head++], col = cell % MAP_COLS, row = cell / MAP_COLS;
        int px = limit(cx, col * 16, col * 16 + 15);
        int py = limit(cy, row * 16, row * 16 + 15);
        if (SC64_GRID_GET(path_walkable, cell) && dist2(px, py, cx, cy) <= 32 * 32) {
            if (cell == start) return (PointRoute){1, px, py};
            int step = first[cell];
            return (PointRoute){1, step % MAP_COLS * 16 + 8, step / MAP_COLS * 16 + 8};
        }
        for (int dir = 0; dir < 4; ++dir) {
            int nc = col + dx[dir], nr = row + dy[dir];
            if ((unsigned)nc >= MAP_COLS || (unsigned)nr >= MAP_ROWS) continue;
            int next = nc + nr * MAP_COLS;
            if (visited[next] || !SC64_GRID_GET(path_walkable, next)) continue;
            visited[next] = 1;
            first[next] = cell == start ? (u16)next : first[cell];
            queue[tail++] = (u16)next;
        }
    }
    return (PointRoute){0, -123, -456};
}

static void check_depot(int x, int y, int cx, int cy)
{
    b[0].x = cx;
    b[0].y = cy;
    PointRoute expected = reference_depot(x, y, cx, cy);
    int nx = -123, ny = -456;
    int found = worker_depot_next(x, y, 0, &nx, &ny);
    if (found != expected.found || nx != expected.x || ny != expected.y) {
        fprintf(stderr, "depot mismatch %d,%d to %d,%d: %d %d,%d expected %d %d,%d\n",
                x, y, cx, cy, found, nx, ny, expected.found, expected.x, expected.y);
        exit(1);
    }
}

static void check_depot_routes(void)
{
    static const u8 branches[][2] = {{3, 4}, {4, 3}, {5, 4}, {4, 5}, {5, 5}};
    set_grid(branches, sizeof branches / sizeof *branches);
    bfs_generation = 65535;
    check_depot(72, 72, 72, 72);  /* blocked start in the ring */
    check_depot(88, 88, 68, 68);  /* closest pixel on the start cell */
    check_depot(72, 72, 1000, 1000);
    for (int map = 0; map < ORIGINAL_MAP_COUNT; ++map) {
        original_skirmish_map = map;
        memset(b, 0, sizeof b);
        invalidate_path_grid();
        build_path_grid();
        check_depot(-8, -8, 10, 10);
        check_depot(1023, 1023, 1010, 1019);
        for (int i = 0; i < 240; ++i) {
            int x = (int)(random_value() >> 16) % 1024;
            int y = (int)(random_value() >> 16) % 1024;
            int cx = (int)(random_value() >> 16) % 1024;
            int cy = (int)(random_value() >> 16) % 1024;
            check_depot(x, y, cx, cy);
        }
    }
}

#ifdef SC_FRONTIER_ROUTE_BIT_SPANS
static uint64_t random_row(void)
{
    uint64_t high = random_value();
    return (high << 32) | random_value();
}

static void check_open_rows(void)
{
    invalidate_path_grid();
    memset(path_walkable, 0, sizeof path_walkable);
    for (int row = 0; row < 64; ++row) {
        SC64_GRID_SET(path_walkable, row * 64 + row, 1);
        if (frontier_route_open_row((unsigned)row) != (UINT64_C(1) << row)) exit(12);
    }

    /* Test all byte patterns through cold packing and through warm reuse. */
#if !defined(SC64_ROUTE_GRID_CELLS_PER_BYTE)
    invalidate_path_grid();
    for (int row = 0; row < 64; ++row) {
        uint64_t expected = 0;
        for (unsigned col = 0; col < 64; ++col) {
            u8 tile = (u8)((unsigned)row * 64 + col);
            path_walkable[(unsigned)row * 64 + col] = tile;
            if (tile != 0) expected |= UINT64_C(1) << col;
        }
        if (frontier_route_open_row((unsigned)row) != expected ||
            frontier_route_open_row((unsigned)row) != expected) exit(13);
    }
#endif
}

static void check_row_closure(void)
{
    for (int i = 0; i < 200000; ++i) {
        uint64_t open = i & 1 ? random_row() | random_row() : random_row();
        uint64_t seeds = random_row() & random_row() & random_row();
        for (int right = 0; right < 2; ++right) {
            uint64_t expected = 0;
            int reachable = 0;
            for (int n = 0; n < 64; ++n) {
                int col = right ? n : 63 - n;
                uint64_t bit = UINT64_C(1) << col;
                reachable = (open & bit) && (reachable || (seeds & bit));
                if (reachable) expected |= bit;
            }
            if (frontier_route_fill_row(seeds, open, right) != expected) exit(6);
        }
    }
}

static void check_small_grids(void)
{
    static const int offsets[][2] = {{0,0},{30,30},{61,61}};
    for (unsigned example = 0; example < sizeof offsets / sizeof *offsets; ++example) {
        int ox = offsets[example][0], oy = offsets[example][1];
        for (unsigned bits = 0; bits < 512; ++bits) {
            invalidate_path_grid();
            memset(path_walkable, 0, sizeof path_walkable);
            for (int at = 0; at < 9; ++at)
                SC64_GRID_SET(path_walkable, ox + at % 3 + (oy + at / 3) * MAP_COLS, (bits >> at) & 1);
            path_grid_valid = 1;
            for (int start = 0; start < 9; ++start) {
                for (int goal = 0; goal < 9; ++goal) {
                    int x = (ox + start % 3) * 16 + 1, y = (oy + start / 3) * 16 + 15;
                    int tx = (ox + goal % 3) * 16 + 9, ty = (oy + goal / 3) * 16 + 5;
                    check_route(x, y, tx, ty, reference_route(x, y, tx, ty));
                }
            }
        }
    }
}

#endif

#ifdef SC_FRONTIER_ROUTE_DETOUR
static void check_bounded_detours(void)
{
    /* Equal-length paths above and below the start choose down, matching
     * the forward queue even when the start tile is blocked. Test longer
     * detours and the fallback beyond the supported length separately. */
    for (int depth = 1; depth <= FRONTIER_DETOUR_EXCESS / 2 + 1; ++depth) {
        invalidate_path_grid();
        memset(path_walkable, 0, sizeof path_walkable);
        for (int y = 20 - depth; y <= 20 + depth; ++y) {
            SC64_GRID_SET(path_walkable, 2 + y * MAP_COLS, 1);
            SC64_GRID_SET(path_walkable, 56 + y * MAP_COLS, 1);
        }
        for (int x = 2; x <= 56; ++x) {
            SC64_GRID_SET(path_walkable, x + (20 - depth) * MAP_COLS, 1);
            SC64_GRID_SET(path_walkable, x + (20 + depth) * MAP_COLS, 1);
        }
        SC64_GRID_SET(path_walkable, 2 + 20 * MAP_COLS, 0);
        path_grid_valid = 1;
        PointRoute ref = reference_route(40, 328, 904, 328);
        int expected_step = 2 * depth <= FRONTIER_DETOUR_EXCESS ? 2 + 21 * 256 : -1;
        if (!ref.found || ref.x != 40 || ref.y != 344 ||
            frontier_detour_step(2, 20, 56, 20) != expected_step) {
            fprintf(stderr, "detour depth %d: shortest path or bound differs\n", depth);
            exit(9);
        }
        check_route(40, 328, 904, 328, ref);
    }

    /* The short tier certifies paths up to four steps over the bound. */
    for (int depth = 1; depth <= 3; ++depth) {
        invalidate_path_grid();
        memset(path_walkable, 0, sizeof path_walkable);
        for (int y = 20 - depth; y <= 20 + depth; ++y) {
            SC64_GRID_SET(path_walkable, 2 + y * MAP_COLS, 1);
            SC64_GRID_SET(path_walkable, 14 + y * MAP_COLS, 1);
        }
        for (int x = 2; x <= 14; ++x) {
            SC64_GRID_SET(path_walkable, x + (20 - depth) * MAP_COLS, 1);
            SC64_GRID_SET(path_walkable, x + (20 + depth) * MAP_COLS, 1);
        }
        path_grid_valid = 1;
        PointRoute ref = reference_route(40, 328, 232, 328);
        int expected = depth <= 2 ? 2 + 21 * 256 : -1;
        if (frontier_detour_step(2, 20, 14, 20) != expected ||
            !ref.found || ref.x != 40 || ref.y != 344) exit(9);
        check_route(40, 328, 232, 328, ref);
    }

    /* The blocked center's nearest projected tile is closed. The two
     * eligible terminals are equally close, so down wins the route tie. */
    invalidate_path_grid();
    memset(path_walkable, 0, sizeof path_walkable);
    for (int x = 2; x <= 37; ++x) {
        SC64_GRID_SET(path_walkable, x + 19 * MAP_COLS, 1);
        SC64_GRID_SET(path_walkable, x + 21 * MAP_COLS, 1);
    }
    path_grid_valid = 1;
    PointRoute ref = reference_route(40, 328, 616, 328);
    if (!ref.found || ref.x != 40 || ref.y != 344 ||
        frontier_detour_step(2, 20, 38, 20) != 2 + 21 * 256) {
        fputs("blocked goal: nearest eligible terminals differ\n", stderr);
        exit(10);
    }
    check_route(40, 328, 616, 328, ref);
}
#endif

#ifdef SC_FRONTIER_ROUTE_SEPARATOR
static void check_separator_route(int sy, int gy, int expected)
{
    int start_x = 7 * 16 + 8, start_y = sy * 16 + 8, goal_y = gy * 16 + 8;
    int certified = frontier_separator_step(7, sy, 7, gy);
    PointRoute ref = reference_route(start_x, start_y, start_x, goal_y);
    if (certified != expected ||
        (certified >= 0 && (!ref.found || ref.x / 16 != (certified & 255) ||
                            ref.y / 16 != (certified >> 8)))) {
        fprintf(stderr, "separator %d to %d: first step %d, expected %d\n",
                sy, gy, certified, expected);
        exit(11);
    }
    check_route(start_x, start_y, start_x, goal_y, ref);
}

static void check_separator_routes(void)
{
    invalidate_path_grid();
    for (int y = 0; y < MAP_ROWS; ++y) {
        for (int x = 0; x < MAP_COLS; ++x) {
            int band = FAST_ABS(y - FRONTIER_SEPARATOR_ROW) <= 1;
            SC64_GRID_SET(path_walkable, x + y * MAP_COLS, !band || x == 3 || x == 11);
        }
    }
    SC64_GRID_SET(path_walkable, 7 + 14 * MAP_COLS, 0);
    path_grid_valid = 1;

    /* Equal-cost openings preserve right-before-left, including a blocked
     * start. In reverse the blocked center admits its nearest approach. */
    check_separator_route(14, 49, 8 + 14 * 256);
    /* Distinct point-cache keys share the same goal leg through portal 11.
     * Check each warm first step against BFS before changing the grid. */
    for (int sy = 15; sy <= 18; ++sy)
        check_separator_route(sy, 49, 8 + sy * 256);
    check_separator_route(49, 14, 8 + 49 * 256);

    /* Changing the cut must discard both the point memo and opening list. */
    invalidate_path_grid();
    SC64_GRID_SET(path_walkable, 11 + FRONTIER_SEPARATOR_ROW * MAP_COLS, 0);
    path_grid_valid = 1;
    check_separator_route(14, 49, 6 + 14 * 256);
    check_separator_route(49, 14, 6 + 49 * 256);

    invalidate_path_grid();
    SC64_GRID_SET(path_walkable, 3 + FRONTIER_SEPARATOR_ROW * MAP_COLS, 0);
    path_grid_valid = 1;
    check_separator_route(14, 49, -1);

    /* A vertical cut must preserve native R/L/D/U ties after transpose. */
    invalidate_path_grid();
    for (int y = 0; y < MAP_ROWS; ++y) {
        for (int x = 0; x < MAP_COLS; ++x) {
            int band = FAST_ABS(x - FRONTIER_SEPARATOR_ROW) <= 1;
            SC64_GRID_SET(path_walkable, x + y * MAP_COLS, !band || y == 3 || y == 11);
        }
    }
    path_grid_valid = 1;
    PointRoute ref = reference_route(232, 120, 792, 120);
    if (frontier_separator_step(14, 7, 49, 7) != 15 + 7 * 256 ||
        !ref.found || ref.x != 248 || ref.y != 120) exit(11);
    check_route(232, 120, 792, 120, ref);

    invalidate_path_grid();
    SC64_GRID_SET(path_walkable, 15 + 7 * MAP_COLS, 0);
    path_grid_valid = 1;
    ref = reference_route(232, 120, 792, 120);
    if (frontier_separator_step(14, 7, 49, 7) != 14 + 8 * 256 ||
        !ref.found || ref.x != 232 || ref.y != 136) exit(11);
    check_route(232, 120, 792, 120, ref);
}
#endif

#ifdef SC_FRONTIER_ROUTE_SEPARATOR
/* The counted runs give the first clear tile of the original walk, and
 * remembered legs the walk's answer. */
static void check_separator_runs(void)
{
    for (int map = 0; map < 24; ++map) {
        invalidate_path_grid();
        for (int i = 0; i < MAP_CELLS; ++i)
            SC64_GRID_SET(path_walkable, i, (random_value() >> 29) >= (unsigned)(map % 8));
        /* Dense random cuts usually exceed the portal limit. Supply two
         * usable openings on both axes for half of the grids. */
        if (map & 1) {
            for (int i = 0; i < MAP_COLS; ++i) {
                int open = i == 3 || i == 11;
                SC64_GRID_SET(path_walkable, i + FRONTIER_SEPARATOR_ROW * MAP_COLS, open);
                SC64_GRID_SET(path_walkable, FRONTIER_SEPARATOR_ROW + i * MAP_COLS, open);
            }
        }
        path_grid_valid = 1;
        for (int transpose = 0; transpose < 2; ++transpose) {
            frontier_separator_prepare(&frontier_separators[transpose], transpose);
            if ((map & 1) && frontier_separators[transpose].count != 2) {
                fputs("missing sparse separator openings\n", stderr);
                exit(20);
            }
            for (int portal = 0; portal < MAP_COLS; ++portal)
                for (int row = 0; row < MAP_ROWS; ++row) {
                    int step = row < FRONTIER_SEPARATOR_ROW ? 1 : -1;
                    int first_clear = FRONTIER_SEPARATOR_ROW;
                    while (first_clear != row &&
                           frontier_separator_open(portal, first_clear - step, transpose))
                        first_clear -= step;
                    if (frontier_separator_first_clear(transpose, portal, row, step) != first_clear) {
                        fprintf(stderr, "separator run %d %d %d differs\n", transpose, portal, row);
                        exit(15);
                    }
                }
        }
        /* Remembered legs answer as the walk does, across both cuts. */
        for (int n = 0; n < 4000; ++n) {
            int transpose = n & 1;
            const FrontierSeparator *cut = &frontier_separators[transpose];
            if (!cut->count) continue;
            int col = (int)(random_value() >> 26), row = (int)(random_value() >> 26);
            int portal = cut->lo[(random_value() >> 16) % cut->count];
            if (row == FRONTIER_SEPARATOR_ROW) continue;
            int expected = frontier_separator_leg_walk(cut, transpose, col, row, portal);
            int first = frontier_separator_leg(cut, transpose, col, row, portal);
            int repeat = frontier_separator_leg(cut, transpose, col, row, portal);
            if (first != expected || repeat != expected) {
                fprintf(stderr, "separator leg %d %d %d %d differs\n", transpose, col, row, portal);
                exit(16);
            }
        }
    }
}

static void check_separator_leg_reuse(void)
{
    /* At portal 3 these two starts hash to slot 48 with opposite answers. */
    static const u8 cells[][2] = {{3, 30}, {3, 31}, {3, 32}, {10, 24}};
    FrontierSeparator *cut = &frontier_separators[0];
    set_grid(cells, sizeof cells / sizeof *cells);
    frontier_separator_epoch = 4095;
    frontier_separator_prepare(cut, 0);
    if (!frontier_separator_leg(cut, 0, 3, 30, 3) ||
         frontier_separator_leg(cut, 0, 10, 24, 3) ||
        !frontier_separator_leg(cut, 0, 3, 30, 3)) {
        fputs("colliding separator legs reused a different key\n", stderr);
        exit(17);
    }

    /* Wrap back to epoch 1 with the same key but a shorter portal run. */
    invalidate_path_grid();
    SC64_GRID_SET(path_walkable, 3 + 31 * MAP_COLS, 0);
    path_grid_valid = 1;
    frontier_separator_epoch = 4095;
    frontier_separator_prepare(cut, 0);
    if (frontier_separator_epoch != 1 || frontier_separator_leg(cut, 0, 3, 30, 3)) {
        fputs("stale separator leg after epoch wrap\n", stderr);
        exit(18);
    }

    /* Ordinary invalidation must also discard the cached negative answer. */
    set_grid(cells, sizeof cells / sizeof *cells);
    frontier_separator_prepare(cut, 0);
    if (!frontier_separator_leg(cut, 0, 3, 30, 3)) {
        fputs("stale separator leg after reopening the path\n", stderr);
        exit(19);
    }
}
#endif

int main(void)
{
#ifdef SC_FRONTIER_ROUTE_SEPARATOR
    check_separator_routes();
#endif
#ifdef SC_FRONTIER_ROUTE_DETOUR
    check_bounded_detours();
#endif
#ifdef SC_FRONTIER_ROUTE_BIT_SPANS
    check_open_rows();
    check_row_closure();
    check_small_grids();
#endif
    check_directed_routes();
    check_authored_maps();
    check_depot_routes();
    for (int map = 0; map < 12; ++map) {
        invalidate_path_grid();
        for (int i = 0; i < MAP_CELLS; ++i)
            SC64_GRID_SET(path_walkable, i, map == 0 || (map != 1 && (random_value() >> 29) != 0));
        path_grid_valid = 1;
        for (int n = 0; n < 240; ++n) {
            int x = (int)(random_value() % 1100) - 38;
            int y = (int)(random_value() % 1100) - 38;
            int tx = (int)(random_value() % 1024), ty = (int)(random_value() % 1024);
            check(x, y, tx, ty, (tx & ~15) + 15, (ty & ~15) + 1);
        }
        check(8, 8, 1, 1, 15, 15);
        check(-16, -16, 1023, 1023, 1020, 1022);
    }
    /* Changing topology through the real invalidator must discard old rows. */
    set_grid(NULL, 0);
    { int x = -1, y = -1;
      (void)path_next_tile(8, 8, 1000, 1000, &x, &y);
      invalidate_path_grid();
      for (int i = 0; i < MAP_CELLS; ++i) SC64_GRID_SET(path_walkable, i, 1);
      path_grid_valid = 1; x = -1; y = -1;
      if (!path_next_tile(8, 8, 1000, 1000, &x, &y) || x == -1) return 2;
    }
    frontier_route_cache_generation = 65535;
    frontier_route_cache_invalidate();
    if (frontier_route_cache_generation != 1) return 3;
    for (unsigned i = 0; i < 64; ++i) if (frontier_route_cache[i].generation) return 4;
#ifdef SC_FRONTIER_ROUTE_SEPARATOR
    check_separator_runs();
    check_separator_leg_reuse();
#endif
    puts("Frontier point and depot routes match independent BFS on authored, random, blocked, edge and pixel cases");
    return 0;
}
