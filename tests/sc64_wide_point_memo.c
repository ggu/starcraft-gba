/* SPDX-License-Identifier: GPL-3.0-or-later */
#define main sc64_route_oracle_suite
#include "sc64_route_keep_fields.c"
#undef main
#include <time.h>

static void check_memo_goal(int goal)
{
    const unsigned bytes = sc64_route_active_bytes;
    static _Alignas(4) u8 output[SC64_MEMO_BYTES + 8];
    memset(output, 0x93, sizeof(output));
    int reached = sc64_route_fill_wide_cached(output + 4, goal, 0, 0);
    reference_bfs(&oracle[POOL], goal);
    int count = 0;
    for (int i = 0; i < MAP_COLS * MAP_ROWS; ++i) {
        unsigned bit = (unsigned)i * 3, at = bit >> 3;
        unsigned packed = output[4 + at] | (unsigned)output[5 + at] << 8;
        assert(((packed >> (bit & 7)) & 7u) == oracle[POOL].dir[i]);
        count += oracle[POOL].dir[i] != SC64_ROUTE_UNREACHABLE;
    }
    assert(reached == count);
    for (unsigned i = 0; i < 4; ++i) {
        assert(output[i] == 0x93 && output[4 + bytes + i] == 0x93);
    }
    check_grid_unchanged();
}

/* Admission must produce the same packets for every destination alignment.
 * The maze makes goal 2 a multi-run difference from goal 1. */
static void check_admission_alignment(void)
{
    static _Alignas(4) u8 output[SC64_MEMO_BYTES + 8];
    static u8 expected_field[SC64_MEMO_BYTES];
    static u8 expected_memo[sizeof(sc64_wide_memo)];
    int expected_reached = 0;
    for (unsigned phase = 0; phase < 4; ++phase) {
        memset(&sc64_wide_memo, 0, sizeof(sc64_wide_memo));
        memset(output, 0x93, sizeof(output));
        u8 *field = output + phase;
        assert(sc64_route_fill_wide_cached(field, 1, 0, 0) > SC64_MEMO_SMALL_FILL);
        int reached = sc64_route_fill_wide_cached(field, 2, 0, 0);
        assert(sc64_wide_memo.used == 1 && sc64_wide_memo.diff[0].count > 1);
        if (!phase) {
            expected_reached = reached;
            memcpy(expected_field, field, sizeof(expected_field));
            memcpy(expected_memo, &sc64_wide_memo, sizeof(expected_memo));
        } else {
            assert(reached == expected_reached);
            assert(!memcmp(field, expected_field, sizeof(expected_field)));
            assert(!memcmp(&sc64_wide_memo, expected_memo, sizeof(expected_memo)));
        }
        for (unsigned i = 0; i < phase; ++i) assert(output[i] == 0x93);
        for (unsigned i = phase + SC64_MEMO_BYTES; i < sizeof(output); ++i)
            assert(output[i] == 0x93);
        memset(field, 0, SC64_MEMO_BYTES);
        assert(sc64_route_fill_wide_cached(field, 2, 0, 0) == expected_reached);
        assert(!memcmp(field, expected_field, sizeof(expected_field)));
        assert(!memcmp(&sc64_wide_memo, expected_memo, sizeof(expected_memo)));
        check_grid_unchanged();
    }
    sc64_wide_memo_reset();
}

/* Each workload is generated here from a grid formula and a fixed goal sequence.
 * Keep the goal stream identical for the memo, scalar oracle and uncached
 * timings. Verify first, then time a separate pass without the oracle. */
enum BenchmarkLayout { OPEN_GRID, CORRIDORS, MOVING_GATES, WINDING_LANE };

static void build_benchmark_grid(enum BenchmarkLayout layout, unsigned epoch)
{
    for (unsigned y = 0; y < 128; ++y) {
        for (unsigned x = 0; x < 128; ++x) {
            int walkable = 1;
            if (layout == CORRIDORS)
                walkable = (y % 8 != 4) || x % 32 == 5;
            if (layout == MOVING_GATES)
                walkable = (x % 16 != 8) || ((y + 7 * (x / 16) + epoch) % 32 < 4);
            if (layout == WINDING_LANE)
                walkable = !(y & 1) || x == (y & 2 ? 0 : 127);
            desired[y * 128 + x] = walkable;
        }
    }
    invalidate();
    build_path_grid();
}

static int benchmark_goal(enum BenchmarkLayout layout, unsigned index)
{
    if (layout == WINDING_LANE) return (int)(1 + index % 9);
    if (index % 8 == 7) --index;
    unsigned group = (index / 16) % 3;
    unsigned lane = (index % 16) % 11;
    return (int)((32 + 24 * group + lane / 4) * 128 + 24 + 28 * group + lane % 4);
}

static int wide_memo_contains(int goal)
{
    if (!sc64_wide_memo.reached) return 0;
    if (sc64_wide_memo.goal == goal) return 1;
    for (unsigned i = 0; i < sc64_wide_memo.used; ++i) {
        const Sc64WideDifference *entry = &sc64_wide_memo.diff[i];
        if (entry->reached && entry->goal == goal) return 1;
    }
    return 0;
}

/* The stock prefix fixture defaults to donor-capable physical fields.
 * Select the fixed wide layout used by the cartridge's prefix reader. */
static void check_cold_prefix_memo(void)
{
    enum { FAR_ORIGIN = 126, WORKSPACE_INDEX = 1000, CANARY = 0x5c6a };
    race_cols = race_rows = 128;
    sc64_routes_reset();
    build_benchmark_grid(WINDING_LANE, 0);
    assert(sc64_route_configure());
    sc64_route_pcount = 0;
    check_memo_goal(1);
    check_memo_goal(2);
    assert(sc64_wide_memo.reached && sc64_wide_memo.goal == 1);
    assert(wide_memo_contains(2));
    for (int goal = 1; goal <= 2; ++goal) {
        bfs_queue[WORKSPACE_INDEX] = CANARY;
        const u32 builds = sc64_route_builds;
        const int slot = sc64_route_slot_for(goal, FAR_ORIGIN);
        assert(slot >= 0 && sc64_route_builds == builds + 1);
        assert(sc64_route_goal[slot] == goal && !sc64_point_prefix_find(slot));
        assert(bfs_queue[WORKSPACE_INDEX] == CANARY);
        reference_bfs(&oracle[POOL], goal);
        for (int cell = 0; cell < MAP_COLS * MAP_ROWS; ++cell)
            assert(sc64_route_get(slot, cell) == oracle[POOL].dir[cell]);
    }

    sc64_routes_reset();
    sc64_route_pcount = 0;
    build_path_grid();
    check_memo_goal(1);
    const int near_slot = sc64_route_slot_for(1, 2);
    assert(near_slot >= 0);
    const Sc64PointPrefix *prefix = sc64_point_prefix_find(near_slot);
    assert(prefix && prefix->count == SC64_POINT_CERTIFIED_ONLY);
    desired[3] = 0;
    invalidate();
    build_path_grid();
    assert(!wide_memo_contains(1));
    assert(!sc64_point_prefix_find(near_slot));
    check_grid_unchanged();
    puts("Cold point hits reuse exact anchor and delta fields after the local certificate declines.");
}

static double time_benchmark(enum BenchmarkLayout layout, int use_memo, unsigned queries)
{
    static _Alignas(4) u8 output[SC64_MEMO_BYTES];
    unsigned result = 0;
    const clock_t start = clock();
    assert(start != (clock_t)-1);
    for (unsigned i = 0; i < queries; ++i) {
        if (!(i % 64)) build_benchmark_grid(layout, i / 64);
        int goal = benchmark_goal(layout, i);
        int reached = use_memo ? sc64_route_fill_wide_cached(output, goal, 0, 0)
                               : sc64_route_fill_linear(output, goal);
        result += (unsigned)reached + output[(unsigned)goal * 3 / 8];
    }
    const clock_t end = clock();
    assert(end != (clock_t)-1);
    assert(result);
    return (double)(end - start) * 1000 / CLOCKS_PER_SEC;
}

static void benchmark(void)
{
    const char *names[] = {"open", "corridors", "moving gates", "winding lane"};
    enum { QUERIES = 384 };
    printf("wide memo %u B, %u queries per layout\n",
           (unsigned)sizeof(sc64_wide_memo), QUERIES);
    for (enum BenchmarkLayout layout = OPEN_GRID; layout <= WINDING_LANE; ++layout) {
        unsigned hits = 0;
        sc64_routes_reset();
        for (unsigned i = 0; i < QUERIES; ++i) {
            if (!(i % 64)) build_benchmark_grid(layout, i / 64);
            int goal = benchmark_goal(layout, i);
            hits += wide_memo_contains(goal);
            check_memo_goal(goal);
        }
        double uncached_ms = time_benchmark(layout, 0, QUERIES);
        double memo_ms = time_benchmark(layout, 1, QUERIES);
        printf("%s: %u hits, %.3f ms uncached, %.3f ms memo\n",
               names[layout], hits, uncached_ms, memo_ms);
    }
}

static void check_repeated_rejection(void)
{
    enum { ANCHOR = 0, REJECTED = 128 * 128 - 1, MARKER = 0x5c6a };
    static _Alignas(4) u8 field[SC64_MEMO_BYTES], control[SC64_MEMO_BYTES];
    race_cols = race_rows = 128;
    build_benchmark_grid(OPEN_GRID, 0);
    assert(sc64_route_configure());
    check_memo_goal(ANCHOR);

    int reached = sc64_route_fill_linear(control, REJECTED);
    assert(reached == 128 * 128);
    assert(sc64_route_fill_wide_cached(field, REJECTED, control, reached) == reached);
    assert(sc64_wide_memo.misses == 1 && !wide_memo_contains(REJECTED));
    assert(!memcmp(field, control, sizeof(field)));

    /* Supplying the already-filled field leaves flood workspace available.
     * A tagged rejection must leave its first packet word untouched while
     * still advancing the miss counter to trigger the stock anchor rotation. */
    for (unsigned misses = 1; misses < SC64_MEMO_ROTATE_AFTER; ++misses) {
        bfs_queue[0] = MARKER;
        assert(sc64_route_fill_wide_cached(field, REJECTED, control, reached) == reached);
        assert(bfs_queue[0] == MARKER);
        assert(sc64_wide_memo.misses == misses + 1 && !wide_memo_contains(REJECTED));
        assert(!memcmp(field, control, sizeof(field)));
    }
    assert(sc64_route_fill_wide_cached(field, REJECTED, control, reached) == reached);
    assert(sc64_wide_memo.goal == REJECTED && !sc64_wide_memo.misses);
    for (unsigned i = 0; i < SC64_MEMO_REJECT_TAGS; ++i)
        assert(!sc64_wide_memo.rejected[i]);
    assert(!memcmp(field, control, sizeof(field)));
    check_grid_unchanged();
}

static void check_seed_alias(void)
{
    enum { A = 32 * 128 + 32, B = A + 1, SEED = A + 128,
           DENSE_WORD = 10000, MARKER = 0x5c6a };
    static _Alignas(4) u8 control[SC64_MEMO_BYTES];
    race_cols = race_rows = 128;
    memset(desired, 1, sizeof(desired));
    for (int y = 31; y <= 33; ++y)
        for (int x = 31; x <= 34; ++x)
            desired[y*128+x] = 0;
    desired[SEED] = 1;
    build_path_grid();
    assert(sc64_route_configure());
    assert(sc64_wide_one_seed(A) == SEED && sc64_wide_one_seed(B) == SEED);
    int reached = sc64_route_fill(0, A);
    assert(reached > SC64_MEMO_SMALL_FILL);
    sc64_route_valid[0] = 1;
    sc64_route_goal[0] = A;
    assert(sc64_wide_last_seed.field == sc64_route_field[0]);
    bfs_queue[DENSE_WORD] = MARKER;
    assert(sc64_route_fill(1, B) == reached);
    assert(bfs_queue[DENSE_WORD] == MARKER);
    assert(!memcmp(sc64_route_field[0], sc64_route_field[1], sizeof(control)));
    assert(sc64_route_fill_linear(control, B) == reached);
    assert(bfs_queue[DENSE_WORD] != MARKER);
    assert(!memcmp(control, sc64_route_field[1], sizeof(control)));

    /* A failed ownership guard must return to the ordinary full flood. */
    sc64_wide_memo.reached = 0;
    bfs_queue[DENSE_WORD] = MARKER;
    assert(sc64_route_fill(2, A) == reached);
    assert(bfs_queue[DENSE_WORD] != MARKER);
    assert(!memcmp(control, sc64_route_field[2], sizeof(control)));

    /* A grid edit invalidates the alias and can add another legal seed. */
    desired[SEED + 1] = 1;
    invalidate();
    build_path_grid();
    assert(!sc64_wide_last_seed.reached);
    assert(sc64_wide_one_seed(B) == -1);
    assert(sc64_route_fill(0, B) == sc64_route_fill_linear(control, B));
    assert(!memcmp(control, sc64_route_field[0], sizeof(control)));
    reference_bfs(&oracle[POOL], B);
    for (int cell = 0; cell < 128 * 128; ++cell)
        assert(sc64_route_get(0, cell) == oracle[POOL].dir[cell]);
}

#ifdef SC64_ROUTE_POINT_TAIL_PROBE
static void check_retained_seed(void)
{
    enum { A = 32 * 128 + 32, B = A + 1, SEED = A + 128, SLOT = 2,
           EXACT_ORIGIN = -1, DENSE_WORD = 10000, MARKER = 0x5c6a };
    enum { RETAINED, WRONG_KEY, WRONG_BACKING, ALIAS, GRID_RESET, TAIL_RELEASE };
    static _Alignas(4) u8 other_backing[SC64_MEMO_BYTES];

    for (int mode = RETAINED; mode <= TAIL_RELEASE; ++mode) {
        race_cols = race_rows = 128;
        memset(desired, 1, sizeof(desired));
        for (int y = 31; y <= 33; ++y)
            for (int x = 31; x <= 34; ++x)
                desired[y * 128 + x] = 0;
        desired[SEED] = 1;
        sc64_routes_reset();
        sc64_route_pcount = 0;
        build_path_grid();
        assert(sc64_wide_one_seed(A) == SEED && sc64_wide_one_seed(B) == SEED);
        const int old_reached = sc64_route_fill(SLOT, A);
        assert(old_reached > SC64_MEMO_SMALL_FILL);
        sc64_route_valid[SLOT] = 1;
        sc64_route_goal[SLOT] = A;
        u8 *old = sc64_route_field[SLOT];
        u8 *next = sc64_route_point_spare;
        assert(old != next && sc64_wide_last_seed.field == old);
        assert(!wide_memo_contains(B));

        int reached;
        if (mode == RETAINED) {
            bfs_queue[DENSE_WORD] = MARKER;
            reached = sc64_route_fill_point_pointer(SLOT, B, EXACT_ORIGIN);
            assert(bfs_queue[DENSE_WORD] == MARKER);
            assert(reached == old_reached && !sc64_point_prefix_find(SLOT));
            assert(sc64_route_field[SLOT] == next &&
                   sc64_route_point_spare == old && sc64_route_point_saved == A);
            assert(!memcmp(old, next, SC64_MEMO_BYTES));
            const int entry = sc64_wide_memo_find(B);
            assert(entry > 0 && sc64_wide_memo.diff[entry - 1].count == 0);
        } else {
            /* Establish the ownership state immediately after rotation, then
             * invalidate one premise before calling the normal full fill. */
            sc64_route_field[SLOT] = next;
            sc64_route_point_spare = old;
            sc64_route_point_saved = A;
            switch (mode) {
            case WRONG_KEY:
                sc64_route_point_saved = B;
                break;
            case WRONG_BACKING:
                sc64_route_point_spare = other_backing;
                break;
            case ALIAS:
                sc64_route_field[SLOT] = old;
                break;
            case GRID_RESET:
                desired[0] = 0;
                invalidate();
                build_path_grid();
                assert(!sc64_wide_last_seed.reached);
                assert(sc64_wide_one_seed(B) == SEED);
                break;
            case TAIL_RELEASE:
                SC64_ROUTE_POINT_TAIL_RELEASE();
                assert(sc64_route_point_saved < 0);
                break;
            }
            bfs_queue[DENSE_WORD] = MARKER;
            reached = sc64_route_fill(SLOT, B);
            assert(bfs_queue[DENSE_WORD] != MARKER);
            if (mode == GRID_RESET) assert(reached == old_reached - 1);
        }

        reference_bfs(&oracle[POOL], B);
        int count = 0;
        for (int cell = 0; cell < MAP_CELLS; ++cell) {
            assert(sc64_route_get(SLOT, cell) == oracle[POOL].dir[cell]);
            count += oracle[POOL].dir[cell] != SC64_ROUTE_UNREACHABLE;
        }
        assert(count == reached);
        check_grid_unchanged();
    }
    puts("Retained singleton seed reuse preserves the tail and matches scalar FIFO.");
}
#endif

/* Exercise the production donor lookup and packed splice on a room whose
 * only exit is the narrow west corridor, followed by an open-grid decline. */
static void check_portal_splice(void)
{
    enum { DONOR = 32 * 128 + 102, GOAL = 32 * 128 + 104,
           DENSE_WORD = 10000, MARKER = 0x5c6a };
    static _Alignas(4) u8 output[SC64_MEMO_BYTES + 8];

    race_cols = race_rows = 128;
    for (int blocked_goal = 0; blocked_goal <= 1; ++blocked_goal) {
        sc64_routes_reset();
        memset(desired, 0, sizeof(desired));
        for (int y = 24; y <= 40; ++y)
            for (int x = 1; x <= 63; ++x)
                desired[y * 128 + x] = 1;
        for (int x = 64; x <= 100; ++x) desired[32 * 128 + x] = 1;
        for (int y = 30; y <= 34; ++y)
            for (int x = 101; x <= 105; ++x)
                desired[y * 128 + x] = 1;
        desired[GOAL] = !blocked_goal;
        invalidate();
        build_path_grid();
        assert(sc64_route_configure());
        int reached = sc64_route_fill(0, DONOR);
        assert(reached > SC64_MEMO_SMALL_FILL);
        sc64_route_valid[0] = 1;
        sc64_route_goal[0] = DONOR;

        memset(output, 0x93, sizeof(output));
        assert(sc64_wide_try_portal(output + 4, GOAL) == reached);
        check_grid_unchanged();

        /* The ordinary wide route entry uses the splice without initializing
         * its dense workspace. It must produce the exact scalar tie order. */
        bfs_queue[DENSE_WORD] = MARKER;
        assert(sc64_route_fill(1, GOAL) == reached);
        assert(bfs_queue[DENSE_WORD] == MARKER);
        assert(!memcmp(output + 4, sc64_route_field[1], SC64_MEMO_BYTES));
        for (unsigned i = 0; i < 4; ++i)
            assert(output[i] == 0x93 && output[4 + SC64_MEMO_BYTES + i] == 0x93);
        reference_bfs(&oracle[POOL], GOAL);
        int count = 0;
        for (int cell = 0; cell < 128 * 128; ++cell) {
            assert(sc64_route_get(1, cell) == oracle[POOL].dir[cell]);
            count += oracle[POOL].dir[cell] != SC64_ROUTE_UNREACHABLE;
        }
        assert(count == reached);
        check_grid_unchanged();

        /* Invalidated topology clears donor state even if slot metadata
         * still names the same route. An open region cannot certify. */
        memset(desired, 1, sizeof(desired));
        invalidate();
        build_path_grid();
        memset(output, 0x93, sizeof(output));
        assert(sc64_wide_try_portal(output + 4, GOAL) < 0);
        assert(sc64_route_fill(0, DONOR) == 128 * 128);
        sc64_route_valid[0] = 1;
        sc64_route_goal[0] = DONOR;
        assert(sc64_wide_try_portal(output + 4, GOAL) < 0);
        for (unsigned i = 0; i < sizeof(output); ++i) assert(output[i] == 0x93);
        check_grid_unchanged();

        bfs_queue[DENSE_WORD] = MARKER;
        assert(sc64_route_fill(1, GOAL) == 128 * 128);
        assert(bfs_queue[DENSE_WORD] != MARKER);
        reference_bfs(&oracle[POOL], GOAL);
        for (int cell = 0; cell < 128 * 128; ++cell)
            assert(sc64_route_get(1, cell) == oracle[POOL].dir[cell]);
        check_grid_unchanged();
    }
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--bench")) {
        race_cols = race_rows = 128;
        benchmark();
        return 0;
    }
    assert(argc == 1);
    race_cols = race_rows = 128;
    sc64_routes_reset();
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++)
            desired[y*128+x] = !(y & 1) || x == (y & 2 ? 0 : 127);
    build_path_grid();
    check_admission_alignment();
    check_memo_goal(1);
    check_memo_goal(2);
    assert(sc64_wide_memo.diff[0].count > 1);
    sc64_wide_memo.write_at = sizeof(sc64_wide_memo.packets) - 1;
    check_memo_goal(3);
    assert(!sc64_wide_memo.diff[0].reached);
    assert(sc64_wide_memo.diff[1].offset == 0);
    check_memo_goal(2);
    for (int i = 2; i < 40; ++i) {
        check_memo_goal(i);
        check_memo_goal(1);
        check_memo_goal(i);
    }
    assert(sc64_wide_memo.used == SC64_MEMO_GOALS);
    assert(sc64_route_configure() && sc64_wide_memo.reached);
    race_rows = 96;
    assert(sc64_route_configure() && !sc64_wide_memo.reached);
    race_rows = 128;
    assert(sc64_route_configure());
    check_memo_goal(1);
    race_rows = 0;
    assert(!sc64_route_configure() && !sc64_wide_memo.reached);
    race_rows = 128;
    assert(sc64_route_configure());
    for (int edit = 0; edit < 64; ++edit) {
        int cell = rn(16384);
        desired[cell] ^= 1;
        invalidate();
        build_path_grid();
        check_memo_goal(1);
        check_memo_goal(cell);
        check_memo_goal(cell);
    }
    memset(desired, 0, sizeof(desired));
    invalidate(); build_path_grid();
    check_memo_goal(1);
    race_cols = 96;
    sc64_routes_reset();
    memset(desired, 1, sizeof(desired)); build_path_grid();
    check_memo_goal(81);
    check_repeated_rejection();
    check_cold_prefix_memo();
    check_seed_alias();
#ifdef SC64_ROUTE_POINT_TAIL_PROBE
    check_retained_seed();
#endif
    check_portal_splice();
    puts("Packed directions, discovery counts, canaries and edited walk grids matched scalar BFS.");
}
