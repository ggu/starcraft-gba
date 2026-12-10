#ifndef SC64_ROUTES_H
#define SC64_ROUTES_H

#include "sc64_depot_goal.h"

/* Point goals are cell indices; the upper bit identifies depot slots. */
#define SC64_ROUTE_DEPOT_TAG 0x8000u
#define SC64_ROUTE_MELEE_ID_TAG 0x4000u
_Static_assert(MAP_CELLS <= SC64_ROUTE_DEPOT_TAG, "route point goals overlap depot keys");
#ifdef SC64_RANGE_WORK
#if !defined(SC64_RACES) || !defined(SC64_ROUTE_PACK3) || \
    !defined(SC64_IMPORTED_MISSION) || !defined(SC64_DIRECT_FIRING_POINTS)
#error "SC64_RANGE_WORK requires packed imported-race routes and direct firing points"
#endif
#include "sc64_range_work.h"
#endif

/* Standalone route fixtures still use byte grids; game.c supplies the packed
 * accessor for SC64_LARGE_MAPS builds. */
#ifndef SC64_GRID_GET
#define SC64_GRID_GET(grid, cell) ((grid)[(cell)] != 0)
#define SC64_ROUTES_LOCAL_GRID_GET
#if defined(SC64_RACES) && !defined(SC64_GRID_SET)
#define SC64_GRID_SET(grid, cell, value) ((grid)[(cell)] = (u8)((value) != 0))
#define SC64_ROUTES_LOCAL_GRID_SET
#endif
#endif

#if defined(SC64_ROUTE_MONOTONE_PROBE) && defined(SC64_RACES) && \
    !defined(SC64_ROUTE_PARTIAL_FLOOD)
#define SC64_ROUTE_MONOTONE_ENABLED 1
#endif
#if defined(GBA_HOST) && defined(SC64_ROUTE_MONOTONE_ENABLED) && \
    defined(SC64_ROUTE_MONOTONE_DIAGNOSTICS)
#define SC64_ROUTE_MONOTONE_DIAG_ENABLED 1
#endif
#if defined(SC64_ROUTE_MONOTONE_WITNESS) && defined(SC64_ROUTE_MONOTONE_ENABLED) && \
    !defined(SC64_ROUTE_MONOTONE_DIAG_ENABLED)
#define SC64_ROUTE_MONOTONE_WITNESS_ENABLED 1
#endif
/* Cached range reads can reuse the oracle without changing point movement. */
#if defined(SC64_ROUTE_MONOTONE_ENABLED) || defined(SC64_ROUTE_POINT_FAR_READ)
#include "sc64_route_monotone_probe.h"
#endif

#ifdef SC64_ROUTE_MONOTONE_WITNESS_ENABLED
enum {
    SC64_ROUTE_WITNESS_COUNT = 16,
    SC64_ROUTE_WITNESS_MIN_NODES = 32,
    SC64_ROUTE_WITNESS_MAX_STEPS = 112,
    SC64_ROUTE_WITNESS_GOAL_MASK = 0x3fffu,
    SC64_ROUTE_WITNESS_X_NEGATIVE = 0x4000u,
    SC64_ROUTE_WITNESS_Y_NEGATIVE = 0x8000u
};
typedef struct {
    u16 cell, goal_and_signs;
    u8 steps, vertical[SC64_ROUTE_WITNESS_MAX_STEPS / 8];
} Sc64RouteWitness;
static struct {
    Sc64RouteWitness paths[SC64_ROUTE_WITNESS_COUNT];
    u16 recent_goals[SC64_ROUTE_WITNESS_COUNT];
    u8 count, next, recent_count, recent_next, cols, rows;
} sc64_route_witness;
_Static_assert(sizeof(sc64_route_witness) <= 360u, "route witness cache exceeds RAM budget");
#endif

#ifdef SC64_ROUTE_MONOTONE_WITNESS
static inline void sc64_route_witness_reset(void)
{
#ifdef SC64_ROUTE_MONOTONE_WITNESS_ENABLED
    sc64_route_witness.count = sc64_route_witness.next = 0;
    sc64_route_witness.recent_count = sc64_route_witness.recent_next = 0;
#endif
}
#else
#define sc64_route_witness_reset() ((void)0)
#endif

#if defined(SC64_DEPOT_BOUNDED) && !defined(SC64_RACES)
#error "SC64_DEPOT_BOUNDED requires SC64_RACES"
#endif

#ifdef SC64_ROUTE_DECAY_FREQ
#if !defined(SC64_RACES) || !defined(SC64_ROUTE_PACK3)
#error "SC64_ROUTE_DECAY_FREQ requires SC64_RACES and SC64_ROUTE_PACK3"
#endif
#endif
#ifdef SC64_ROUTE_PARTIAL_FLOOD
#if !defined(SC64_RACES) || !defined(SC64_ROUTE_PACK3)
#error "SC64_ROUTE_PARTIAL_FLOOD requires SC64_RACES and SC64_ROUTE_PACK3"
#endif
#endif
#ifdef SC64_ROUTE_FLOOD_SPLIT
#if !defined(SC64_RACES) || !defined(SC64_ROUTE_PACK3)
#error "SC64_ROUTE_FLOOD_SPLIT requires SC64_RACES and SC64_ROUTE_PACK3"
#endif
#endif
#ifdef SC64_ROUTE_VISIT_GRID
#if !defined(SC64_RACES) || !defined(SC64_ROUTE_PACK3)
#error "SC64_ROUTE_VISIT_GRID requires SC64_RACES and SC64_ROUTE_PACK3"
#endif
#ifndef SC64_GRID_SET
#ifdef SC64_ROUTES_LOCAL_GRID_GET
#define SC64_GRID_SET(grid, cell, value) ((grid)[(cell)] = (u8)((value) != 0))
#define SC64_ROUTES_LOCAL_GRID_SET
#else
#error "SC64_ROUTE_VISIT_GRID requires SC64_GRID_SET for a custom grid accessor"
#endif
#endif
#endif
#ifdef SC64_ROUTE_WORD_CLEAR
#if !defined(SC64_RACES) || !defined(SC64_ROUTE_PACK3)
#error "SC64_ROUTE_WORD_CLEAR requires SC64_RACES and SC64_ROUTE_PACK3"
#endif
#endif
#ifdef SC64_ROUTE_L_FAST_PATH
#if !defined(SC64_RACES) || !defined(SC64_ROUTE_PACK3)
#error "SC64_ROUTE_L_FAST_PATH requires SC64_RACES and SC64_ROUTE_PACK3"
#endif
#endif
#ifdef SC64_ROUTE_NEW_CELL
#if !defined(SC64_RACES) || !defined(SC64_ROUTE_PACK3) || \
    !defined(SC64_ROUTE_VISIT_GRID) || !defined(SC64_ROUTE_FLOOD_SPLIT) || \
    defined(SC64_ROUTE_PARTIAL_FLOOD)
#error "SC64_ROUTE_NEW_CELL requires a full packed visited-grid split flood"
#endif
#endif

#ifdef SC64_ROUTE_ACTIVE_STRIDE
#if !defined(SC64_RACES) || !defined(SC64_ROUTE_PACK3)
#error "SC64_ROUTE_ACTIVE_STRIDE requires packed race route fields"
#endif
#endif
#ifdef SC64_ROUTE_ACTIVE_STRIDE
#if !defined(SC64_ROUTE_FLOOD_SPLIT) || defined(SC64_ROUTE_PARTIAL_FLOOD)
#error "SC64_ROUTE_ACTIVE_STRIDE requires complete split-flood race routes"
#endif
#endif
#ifdef SC64_ROUTE_KEEP_FIELDS
#ifndef SC64_ROUTE_ACTIVE_STRIDE
#error "SC64_ROUTE_KEEP_FIELDS requires SC64_ROUTE_ACTIVE_STRIDE"
#endif
#endif
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
#if !defined(SC64_ROUTE_KEEP_FIELDS) || !defined(SC64_ROUTE_LINEAR_FLOOD_PROBE) || \
    !defined(SC64_ROUTE_WORD_CLEAR) || !defined(SC64_ROUTE_NEW_CELL)
#error "point prefix requires the exact linear packed route path"
#endif
#endif
#if defined(SC64_ROUTE_POINT_SECOND_EXACT_HIT) && !defined(SC64_ROUTE_POINT_PREFIX_PROBE)
#error "second exact-hit cutoff requires resumable point prefixes"
#endif
#if defined(SC64_ROUTE_POINT_NEAR_DEMAND_PROBE) && !defined(SC64_ROUTE_POINT_SECOND_EXACT_HIT)
#error "nearby-root demand requires bounded exact-origin prefix resumption"
#endif
#if defined(SC64_ROUTE_POINT_NEAR_RESERVE_PROBE) && !defined(SC64_ROUTE_POINT_NEAR_DEMAND_PROBE)
#error "the nearby-root reserve requires nearby-root demand"
#endif
#if defined(SC64_ROUTE_POINT_COLD_CERTIFICATE) && !defined(SC64_ROUTE_POINT_PREFIX_PROBE)
#error "point certificates require deferred point fields"
#endif
#if defined(SC64_ROUTE_POINT_WARM_BLOCKED_GAP_PROBE) && !defined(SC64_ROUTE_POINT_COLD_CERTIFICATE)
#error "the blocked-goal retry requires deferred point certificates"
#endif
#if defined(SC64_ROUTE_POINT_FAR_READ) && (!defined(SC64_ROUTE_POINT_COLD_CERTIFICATE) || \
    !defined(SC64_RANGE_WORK))
#error "far point reads require deferred point fields and range work"
#endif
#if defined(SC64_ROUTE_POINT_COMPONENT_PROBE) && !defined(SC64_ROUTE_POINT_PREFIX_PROBE)
#error "point component witnesses require resumable point prefixes"
#endif
#if defined(SC64_ROUTE_POINT_COLD_COMPONENT_BYPASS) && \
    (!defined(SC64_ROUTE_POINT_COMPONENT_PROBE) || !defined(SC64_ROUTE_LINEAR_SPARSE_PACK_PROBE))
#error "cold disconnected bypass requires exact component witnesses and sparse packing"
#endif
#if defined(SC64_ROUTE_SMALL_COMPONENT_PROBE) && \
    (!defined(SC64_ROUTE_POINT_PREFIX_PROBE) || !defined(SC64_ROUTE_LINEAR_SPARSE_PACK_PROBE))
#error "small component fills require the linear FIFO and sparse packer"
#endif
#if defined(SC64_ROUTE_SMALL_COMPONENT_RESUME_PROBE) && !defined(SC64_ROUTE_SMALL_COMPONENT_PROBE)
#error "small component resume requires the small component probe"
#endif
#if defined(SC64_ROUTE_POINT_NEAR_COMPONENT_PROBE) && !defined(SC64_ROUTE_POINT_COMPONENT_PROBE)
#error "nearby-root component rejection requires point component witnesses"
#endif
#if defined(SC64_ROUTE_POINT_NEAR_DISTANCE_PROBE) && !defined(SC64_ROUTE_POINT_PREFIX_PROBE)
#error "near-root distance witnesses require resumable point prefixes"
#endif

/* Shared shortest-path fields on the same four-neighbour collision grid.
 * A mineral, base or group destination costs one reverse flood, rather than
 * one flood per moving unit per tile. Dynamic actors still use local steering.
 * Derived caches are discarded after load and whenever a structure changes. */
/* The race game needs fields for four economies and several armies. */
#if defined(SC64_ROUTE_PACK3) && !defined(SC64_RACES)
#error "SC64_ROUTE_PACK3 is only supported by race route fields"
#endif
#if defined(SC64_T4_RUNTIME) && (!defined(SC64_RACES) || !defined(SC64_LARGE_MAPS) || \
                                !defined(SC64_ROUTE_PACK3))
#error "SC64_T4_RUNTIME requires large packed race routes"
#endif
#ifdef SC64_RACES
/* Fields the bank holds when each one is sized for the largest map. */
#if defined(SC64_T4_RUNTIME) || defined(SC64_ZP_CAMPAIGN_STORAGE)
#define SC64_ROUTE_FIXED_SLOTS 14
#elif defined(SC64_LARGE_MAPS)
#ifdef SC64_ROUTE_PACK3
#define SC64_ROUTE_FIXED_SLOTS 20
#else
#define SC64_ROUTE_FIXED_SLOTS 15
#endif
#elif defined(SC64_T3_ENABLED)
#ifdef SC64_ROUTE_PACK3
#define SC64_ROUTE_FIXED_SLOTS 22
#else
#define SC64_ROUTE_FIXED_SLOTS 17
#endif
#else
#ifdef SC64_ROUTE_PACK3
#define SC64_ROUTE_FIXED_SLOTS 24
#else
#define SC64_ROUTE_FIXED_SLOTS 18
#endif
#endif
/* The logical cache is the fixed layout: this many fields, with the same
 * bookkeeping and eviction in every build. */
#define SC64_ROUTE_SLOTS SC64_ROUTE_FIXED_SLOTS
#ifdef SC64_ROUTE_ACTIVE_STRIDE
/* The bank keeps its size. A map smaller than the largest one packs more
 * physical fields into it (56 on 64 by 64, 14 on 128 by 128). Each logical
 * slot owns one physical field; the others hold "donors": the bytes of complete
 * point fields that left the logical cache. A logical miss for a goal with a
 * usable donor takes that field instead of flooding. */
#define SC64_ROUTE_PHYS_MAX 56
#endif
#ifdef SC64_ROUTE_PACK3
#define SC64_ROUTE_BYTES ((MAP_CELLS * 3 + 7) / 8)
#define SC64_ROUTE_UNREACHABLE 7
#else
#define SC64_ROUTE_BYTES ((MAP_CELLS + 1) / 2)
#define SC64_ROUTE_UNREACHABLE 15
#endif
#elif defined(SC64_SKIRMISH)
#define SC64_ROUTE_SLOTS 16
#else
#define SC64_ROUTE_SLOTS 8
#endif
#ifdef SC64_RANGE_WORK
/* The last two maximum-map planes are borrowed while range work is active.
 * When idle, ordinary route fields may use the entire existing pool. */
#define SC64_RANGE_WORK_RESERVED_PLANES 2u
#endif
#ifdef SC64_RACES
/* Default: two cells per byte. Optional PACK3: one 3-bit cell code. In either
 * layout 0 is the goal, 1..4 point toward a shortest-path neighbour, and the
 * all-ones code means unreachable. */
#ifdef SC64_ROUTE_WORD_CLEAR
/* The optional word clear uses an explicitly aligned byte array and GCC's
 * may_alias-qualified word type. Each row may start unaligned when the map's
 * packed byte count is not a multiple of four, so the helper handles a byte
 * prefix and tail around its aligned word stores. */
#ifdef SC64_ROUTE_ACTIVE_STRIDE
#define SC64_ROUTE_POOL_BYTES ((unsigned)SC64_ROUTE_FIXED_SLOTS * SC64_ROUTE_BYTES)
static u8 sc64_route_pool[SC64_ROUTE_POOL_BYTES] __attribute__((aligned(4)));
static u8 *sc64_route_field[SC64_ROUTE_SLOTS];
static unsigned sc64_route_active_bytes, sc64_route_active_slots;
static int sc64_route_config_cols = -1, sc64_route_config_rows = -1;
#else
static u8 sc64_route_field[SC64_ROUTE_SLOTS][SC64_ROUTE_BYTES]
    __attribute__((aligned(4)));
#endif
typedef u32 sc64_route_clear_word __attribute__((__may_alias__));
static void sc64_route_field_clear(u8 *field)
{
    unsigned prefix = (unsigned)(-(uintptr_t)field) & 3u;
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    unsigned remaining = sc64_route_active_bytes;
#else
    unsigned remaining = SC64_ROUTE_BYTES;
#endif
    unsigned words_count, i;
    while (prefix && remaining) {
        *field++ = 0xff;
        --prefix;
        --remaining;
    }
    words_count = remaining / sizeof(sc64_route_clear_word);
    {
        sc64_route_clear_word *words =
            (sc64_route_clear_word *)(void *)field;
        for (i = 0; i + 4 <= words_count; i += 4) {
            words[i] = 0xffffffffu;
            words[i + 1] = 0xffffffffu;
            words[i + 2] = 0xffffffffu;
            words[i + 3] = 0xffffffffu;
        }
        for (; i < words_count; ++i) words[i] = 0xffffffffu;
    }
    field += words_count * sizeof(sc64_route_clear_word);
    remaining -= words_count * sizeof(sc64_route_clear_word);
    while (remaining--) *field++ = 0xff;
}
#else
#ifdef SC64_ROUTE_ACTIVE_STRIDE
#define SC64_ROUTE_POOL_BYTES ((unsigned)SC64_ROUTE_FIXED_SLOTS * SC64_ROUTE_BYTES)
static u8 sc64_route_pool[SC64_ROUTE_POOL_BYTES];
static u8 *sc64_route_field[SC64_ROUTE_SLOTS];
static unsigned sc64_route_active_bytes, sc64_route_active_slots;
static int sc64_route_config_cols = -1, sc64_route_config_rows = -1;
#else
static u8 sc64_route_field[SC64_ROUTE_SLOTS][SC64_ROUTE_BYTES];
#endif
#endif
#else
/* Legacy fields retain distances for the original blocked-start behavior. */
static u16 sc64_route_field[SC64_ROUTE_SLOTS][MAP_CELLS];
#endif
static u8 sc64_route_valid[SC64_ROUTE_SLOTS];

static u16 sc64_route_goal[SC64_ROUTE_SLOTS];
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
enum { SC64_POINT_PREFIX_SLOTS = 4, SC64_POINT_PREFIX_PENDING = 128,
       SC64_POINT_PREFIX_LIMIT = 8192, SC64_POINT_PREFIX_BATCH = 32 };
typedef struct {
    u16 goal;
    u8 slot, count;
    u8 restore_first_row, restore_last_row;
#ifdef SC64_ROUTE_POINT_SECOND_EXACT_HIT
    u8 second_cutoff;
#endif
    u16 queue[SC64_POINT_PREFIX_PENDING];
} Sc64PointPrefix;
enum { SC64_POINT_PREFIX_STORAGE = SC64_POINT_PREFIX_SLOTS
#ifdef SC64_ROUTE_POINT_NEAR_RESERVE_PROBE
                               + 1
#endif
};
#ifdef SC64_ROUTE_POINT_NEAR_RESERVE_PROBE
_Static_assert(sizeof(Sc64PointPrefix) == 264, "nearby-root reserve must fit one bounded frontier");
#endif
static Sc64PointPrefix sc64_point_prefixes[SC64_POINT_PREFIX_STORAGE];
static u8 sc64_point_prefix_index[SC64_ROUTE_SLOTS];
#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
/* Padded dense row indices, or a zero first row when no hint is known. */
static u8 sc64_small_route_first, sc64_small_route_last;
#endif

static void sc64_point_prefix_reset(void)
{
    memset(sc64_point_prefix_index, 0, sizeof(sc64_point_prefix_index));
    for (unsigned i = 0; i < SC64_POINT_PREFIX_STORAGE; ++i)
        sc64_point_prefixes[i].count = 0;
#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
    sc64_small_route_first = 0;
#endif
}
#define SC64_POINT_PREFIX_RESET() sc64_point_prefix_reset()
#else
#define SC64_POINT_PREFIX_RESET() ((void)0)
#endif
static u32 sc64_route_age[SC64_ROUTE_SLOTS], sc64_route_clock;
#if defined(SC64_ROUTE_POINT_POINTER_PROBE) && (!defined(SC64_ROUTE_ACTIVE_STRIDE) || \
    !defined(SC64_ROUTE_PACK3) || !defined(SC64_ROUTE_KEEP_FIELDS))
#error "point pointer retention requires complete packed fields and active stride"
#endif
#if defined(SC64_ROUTE_POINT_TAIL_PROBE) && (!defined(SC64_ROUTE_POINT_POINTER_PROBE) || \
    !defined(SC64_ROUTE_LINEAR_FLOOD_PROBE) || defined(SC64_ROUTE_PARTIAL_FLOOD))
#error "route scratch tail retention requires the complete point and linear floods"
#endif
#ifdef SC64_ROUTE_POINT_POINTER_PROBE
enum { SC64_ROUTE_POINT_SIDE = 128, SC64_ROUTE_POINT_BYTES = 6144 };
#ifdef SC64_ROUTE_POINT_TAIL_PROBE
#define sc64_route_point_plane ((u8 *)(void *)bfs_queue + sizeof(bfs_queue) - SC64_ROUTE_POINT_BYTES)
#else
static u8 sc64_route_point_plane[SC64_ROUTE_POINT_BYTES] __attribute__((aligned(4)));
#endif
static u8 *sc64_route_point_spare;
static int sc64_route_point_saved = -1;
#endif
#ifdef SC64_ROUTE_POINT_TAIL_PROBE
/* At most one live slot uses the borrowed tail. Its displaced pool backing
 * is the spare, and no other slot uses it. Restore the binding before a
 * full-size queue or the save union can overwrite this part of scratch. */
static void __attribute__((noinline)) sc64_route_point_tail_release(void)
{
    if (sc64_route_point_spare && sc64_route_point_spare != sc64_route_point_plane) {
        for (int i = 0; i < SC64_ROUTE_SLOTS; ++i) {
            if (sc64_route_field[i] != sc64_route_point_plane) continue;
            if (sc64_route_valid[i])
                memcpy(sc64_route_point_spare, sc64_route_point_plane, SC64_ROUTE_POINT_BYTES);
            sc64_route_field[i] = sc64_route_point_spare;
            break;
        }
    }
    sc64_route_point_spare = sc64_route_point_plane;
    sc64_route_point_saved = -1;
}
#define SC64_ROUTE_POINT_TAIL_RELEASE() sc64_route_point_tail_release()
#else
#define SC64_ROUTE_POINT_TAIL_RELEASE() ((void)0)
#endif
#ifdef SC64_ROUTE_ACTIVE_STRIDE
#define SC64_ROUTE_FLAG_STALE 1  /* bytes flooded on an earlier grid */
#define SC64_ROUTE_FLAG_DONOR 2  /* bytes of a complete point field, in no logical slot */
#ifndef SC64_ROUTE_KEEP_COUNT
#define SC64_ROUTE_KEEP_COUNT(name) ((void)0)
#endif
static u8 sc64_route_lphys[SC64_ROUTE_SLOTS];       /* logical slot -> physical field */
static u8 sc64_route_pcount;                        /* donor-capable physical fields; 0: none */
static u8 sc64_route_pf_flags[SC64_ROUTE_PHYS_MAX], sc64_route_pf_logn[SC64_ROUTE_PHYS_MAX];
static u8 sc64_route_pf_owner[SC64_ROUTE_PHYS_MAX]; /* logical slot or 0xff */
static u16 sc64_route_pf_goal[SC64_ROUTE_PHYS_MAX], sc64_route_pf_stamp[SC64_ROUTE_PHYS_MAX];
static u16 sc64_route_donor_clock;
#define SC64_ROUTE_PF(slot) sc64_route_pf_flags[sc64_route_lphys[slot]]
#define SC64_ROUTE_LOGN(slot) sc64_route_pf_logn[sc64_route_lphys[slot]]
#define SC64_ROUTE_DONORS_CLEAR() memset(sc64_route_pf_flags, 0, sizeof(sc64_route_pf_flags))
#else
#define SC64_ROUTE_DONORS_CLEAR() ((void)0)
#endif
#ifdef SC64_ROUTE_KEEP_FIELDS
/* A structure change used to discard every cached field. With this option the
 * cache bookkeeping (valid, goal, age, clock, victim choice, range work) is
 * reset exactly as before, so everything that depends on which fields are
 * resident is unchanged, but the bytes of each complete point field stay in
 * place as a donor. A donor is "stale" once the grid has changed since it was
 * flooded. A stale field answers only a single-cell next-step read, after the
 * validation in sc64_route_gate; any other reader floods it first. The log
 * names the cells that became walkable; each field remembers how many log
 * entries existed when it was flooded. */
#define SC64_ROUTE_LOG_SIZE 24
#ifndef SC64_ROUTE_GRID_CELLS_PER_BYTE
#define SC64_ROUTE_GRID_CELLS_PER_BYTE 1
#endif
static u16 sc64_route_open_log[SC64_ROUTE_LOG_SIZE]; /* col | row << 8 */
static u8 sc64_route_open_head, sc64_route_open_count;
static u8 sc64_route_grid_known, sc64_route_grid_copied;
static u8 sc64_route_keep_cols, sc64_route_keep_rows;
static short sc64_route_query_origin = -1;
/* The previous grid is copied to the tail of the BFS queue, which no flood or
 * probe uses while build_path_grid runs; game.c proves by static assert that
 * the save images sharing that storage end before this tail. */
#define SC64_ROUTE_OLD_GRID \
    ((u8 *)(void *)bfs_queue + sizeof(bfs_queue) - sizeof(path_walkable))
_Static_assert(sizeof(path_walkable) <= sizeof(bfs_queue),
               "previous grid copy must fit the BFS queue");
#define SC64_ROUTE_LAZY(slot) (SC64_ROUTE_PF(slot) & SC64_ROUTE_FLAG_STALE)
#define SC64_ROUTE_KEEP_FORGET() (sc64_route_grid_known = 0)
#else
#define SC64_ROUTE_LAZY(slot) 0
#define SC64_ROUTE_KEEP_FORGET() ((void)0)
static inline int sc64_route_gate(int slot, int origin, int goal)
{
    (void)slot; (void)origin; (void)goal;
    return 0;
}
#endif
#ifdef SC64_RANGE_WORK
static void sc64_range_route_reset(void);
static int sc64_range_route_usable_slots(void);
#endif
#if defined(SC64_FACILITY_FRONTIERS_PROBE) && defined(SC64_DEPOT_BOUNDED) && \
    defined(SC64_ROUTE_ACTIVE_STRIDE) && defined(SC64_GRID_SET) && \
    (!defined(SC64_ROUTE_FACILITY_FIFO_PROBE) || \
     defined(SC64_ROUTE_FACILITY_FIFO_WIDE_ONLY)) && \
    SC64_ROUTE_GRID_CELLS_PER_BYTE == 8
#define SC64_FACILITY_FRONTIERS 1
#if defined(SC64_Z7_RUNTIME) && !defined(SC64_Z8_RUNTIME)
/* Keep the older Z7 link's IWRAM stack reserve. */
#define SC64_ORDERS_ROM 1
#endif
enum { SC64_FACILITY_FRONTIER_SIDE = 64, SC64_FACILITY_FRONTIER_CAPACITY = 128,
       SC64_FACILITY_FRONTIER_COUNT = 4 };
typedef struct __attribute__((__may_alias__)) {
    const u8 *field;
    u16 key, count, discovered;
    u16 center_x, center_y;
    short x0, x1, y0, y1;
    _Alignas(4) u16 pending[SC64_FACILITY_FRONTIER_CAPACITY];
    u8 available[SC64_FACILITY_FRONTIER_SIDE * SC64_FACILITY_FRONTIER_SIDE / 8];
} Sc64FacilityFrontier;
static Sc64FacilityFrontier *sc64_facility_frontiers;
static u8 sc64_facility_frontier_next;

static void sc64_facility_frontiers_reset(void)
{
    if (!sc64_facility_frontiers) return;
    for (unsigned i = 0; i < SC64_FACILITY_FRONTIER_COUNT; ++i)
        sc64_facility_frontiers[i].count = 0;
    sc64_facility_frontier_next = 0;
}
#define SC64_UPDATE_ORDERS() do { \
    sc64_facility_frontiers_begin(); \
    update_orders(); \
    sc64_facility_frontiers = 0; \
} while (0)
#else
#define sc64_facility_frontiers_reset() ((void)0)
#define SC64_UPDATE_ORDERS() update_orders()
#endif
#if !defined(GBA_HOST) && (defined(SC64_P7_ARBITER_CLOAK_CACHE_ENABLED) || defined(SC64_ORDERS_ROM))
#define SC64_ORDERS_ATTR __attribute__((noinline,long_call))
#else
#define SC64_ORDERS_ATTR GBA_HOT
#endif
#ifdef SC64_ROUTE_ACTIVE_STRIDE
/* Rebind field bases after map-shape changes. Return false for invalid or
 * oversized geometry before any route-grid access can use these fields. */
#ifdef SC64_WIDE_POINT_MEMO_PROBE
static void sc64_wide_memo_reset(void);
#else
#define sc64_wide_memo_reset() ((void)0)
#endif
static int sc64_route_configure(void)
{
    int cols = MAP_COLS, rows = MAP_ROWS;
    unsigned cells, bytes, fit, i;
    if (cols <= 0 || rows <= 0 || cols > 128 || rows > 128 ||
        (unsigned)cols > (unsigned)MAP_CELLS / (unsigned)rows) {
        if (sc64_route_config_cols != cols || sc64_route_config_rows != rows ||
            sc64_route_active_slots != 0) {
            sc64_route_witness_reset();
#ifdef SC64_RANGE_WORK
            sc64_range_route_reset();
#endif
            sc64_wide_memo_reset();
            sc64_route_config_cols = cols;
            sc64_route_config_rows = rows;
            sc64_route_active_bytes = 0;
            sc64_route_active_slots = 0;
            sc64_route_pcount = 0;
            for (i = 0; i < SC64_ROUTE_SLOTS; ++i) sc64_route_field[i] = 0;
            memset(sc64_route_valid, 0, sizeof(sc64_route_valid));
            SC64_POINT_PREFIX_RESET();
            sc64_facility_frontiers_reset();
#ifdef SC64_ROUTE_DECAY_FREQ
            memset(sc64_route_age, 0, sizeof(sc64_route_age));
            sc64_route_clock = 0;
#endif
            SC64_ROUTE_DONORS_CLEAR();
            SC64_ROUTE_KEEP_FORGET();
        }
        return 0;
    }
    cells = (unsigned)cols * (unsigned)rows;
    bytes = (cells * 3u + 7u) / 8u;
    if (bytes == 0 || bytes > SC64_ROUTE_BYTES || bytes > SC64_ROUTE_POOL_BYTES) {
        sc64_wide_memo_reset();
        return 0;
    }
    if (sc64_route_config_cols == cols && sc64_route_config_rows == rows &&
        sc64_route_active_bytes == bytes && sc64_route_active_slots != 0) return 1;
    sc64_route_witness_reset();
    sc64_wide_memo_reset();
#ifdef SC64_RANGE_WORK
    sc64_range_route_reset();
#endif
    /* Physical fields that never touch the range worker's two scratch planes
     * at the end of the bank. If they cannot outnumber the logical slots, the
     * map is as large as the bank allows and the layout is the plain fixed one. */
#ifdef SC64_RANGE_WORK
    fit = (SC64_ROUTE_POOL_BYTES - SC64_RANGE_WORK_RESERVED_PLANES * SC64_ROUTE_BYTES) / bytes;
#else
    fit = SC64_ROUTE_POOL_BYTES / bytes;
#endif
    if (fit > SC64_ROUTE_PHYS_MAX) fit = SC64_ROUTE_PHYS_MAX;
    sc64_route_config_cols = cols;
    sc64_route_config_rows = rows;
    sc64_route_active_bytes = bytes;
    sc64_route_active_slots = SC64_ROUTE_SLOTS;
    sc64_route_pcount = fit >= SC64_ROUTE_SLOTS ? (u8)fit : 0;
#ifdef SC64_ROUTE_POINT_POINTER_PROBE
    sc64_route_point_spare = sc64_route_point_plane;
    sc64_route_point_saved = -1;
#endif
    for (i = 0; i < SC64_ROUTE_SLOTS; ++i) {
        sc64_route_lphys[i] = (u8)i;
        sc64_route_field[i] = sc64_route_pool + i * bytes;
    }
    for (i = 0; i < SC64_ROUTE_PHYS_MAX; ++i)
        sc64_route_pf_owner[i] = i < SC64_ROUTE_SLOTS ? (u8)i : 0xff;
    memset(sc64_route_valid, 0, sizeof(sc64_route_valid));
    SC64_POINT_PREFIX_RESET();
    sc64_facility_frontiers_reset();
#ifdef SC64_ROUTE_DECAY_FREQ
    memset(sc64_route_age, 0, sizeof(sc64_route_age));
    sc64_route_clock = 0;
#endif
    SC64_ROUTE_DONORS_CLEAR();
    SC64_ROUTE_KEEP_FORGET();
    return 1;
}
#endif
#ifdef SC64_RANGE_WORK
#define SC64_ROUTE_ACTIVE_SLOTS sc64_range_route_usable_slots()
#elif defined(SC64_ROUTE_ACTIVE_STRIDE)
#define SC64_ROUTE_ACTIVE_SLOTS ((int)sc64_route_active_slots)
#else
#define SC64_ROUTE_ACTIVE_SLOTS SC64_ROUTE_SLOTS
#endif
volatile u32 sc64_route_hits, sc64_route_builds;

#ifdef SC64_ROUTE_MONOTONE_DIAG_ENABLED
typedef struct {
    unsigned attempts, hits, fails, budget, nodes, candidates, memo_checks, memo_clear_bytes;
    unsigned have_frame, current_frame, current_floods, current_nodes;
    unsigned max_flood_frame, max_floods, max_node_frame, max_frame_nodes;
} sc64_route_probe_host_diag;
static sc64_route_probe_host_diag sc64_route_probe_diag;

static void sc64_route_probe_host_finish_frame(void)
{
    if (!sc64_route_probe_diag.have_frame) return;
    if (sc64_route_probe_diag.current_floods > sc64_route_probe_diag.max_floods) {
        sc64_route_probe_diag.max_floods = sc64_route_probe_diag.current_floods;
        sc64_route_probe_diag.max_flood_frame = sc64_route_probe_diag.current_frame;
    }
    if (sc64_route_probe_diag.current_nodes > sc64_route_probe_diag.max_frame_nodes) {
        sc64_route_probe_diag.max_frame_nodes = sc64_route_probe_diag.current_nodes;
        sc64_route_probe_diag.max_node_frame = sc64_route_probe_diag.current_frame;
    }
}

static void sc64_route_probe_host_flood(unsigned nodes)
{
    unsigned now = (unsigned)frame;
    if (sc64_route_probe_diag.have_frame && sc64_route_probe_diag.current_frame != now) {
        sc64_route_probe_host_finish_frame();
        sc64_route_probe_diag.current_floods = 0;
        sc64_route_probe_diag.current_nodes = 0;
    }
    sc64_route_probe_diag.have_frame = 1;
    sc64_route_probe_diag.current_frame = now;
    sc64_route_probe_diag.current_floods++;
    sc64_route_probe_diag.current_nodes += nodes;
}
#endif

#ifdef SC64_ROUTE_DECAY_FREQ
#define SC64_ROUTE_FREQ_SHIFT 26u
#define SC64_ROUTE_RECENCY_MASK 0x03FFFFFFu
#define SC64_ROUTE_DECAY_PERIOD 128u
static u32 sc64_route_age_freq(u32 packed) { return packed >> SC64_ROUTE_FREQ_SHIFT; }
static u32 sc64_route_age_stamp(u32 packed) { return packed & SC64_ROUTE_RECENCY_MASK; }
static u32 sc64_route_age_pack(u32 freq, u32 stamp)
{
    return ((freq > 63u ? 63u : freq) << SC64_ROUTE_FREQ_SHIFT) |
           (stamp & SC64_ROUTE_RECENCY_MASK);
}
/* Clear the derived cache before recency wraps, keeping age ordering exact. */
static int sc64_route_age_older(u32 a, u32 b)
{
    return sc64_route_age_stamp(a) < sc64_route_age_stamp(b);
}
static void sc64_route_age_request(void)
{
    int i;
    if ((sc64_route_clock & SC64_ROUTE_RECENCY_MASK) == SC64_ROUTE_RECENCY_MASK) {
        memset(sc64_route_valid, 0, sizeof(sc64_route_valid));
        SC64_POINT_PREFIX_RESET();
        memset(sc64_route_age, 0, sizeof(sc64_route_age));
        sc64_route_clock = 0;
        SC64_ROUTE_DONORS_CLEAR();
        SC64_ROUTE_KEEP_FORGET();
    }
    ++sc64_route_clock;
    if ((sc64_route_clock & (SC64_ROUTE_DECAY_PERIOD - 1u)) != 0u) return;
    for (i = 0; i < SC64_ROUTE_ACTIVE_SLOTS; ++i) if (sc64_route_valid[i]) {
        u32 packed = sc64_route_age[i];
        sc64_route_age[i] = sc64_route_age_pack(sc64_route_age_freq(packed) >> 1,
                                                sc64_route_age_stamp(packed));
    }
}
static void sc64_route_age_touch(int slot, int increment)
{
    u32 freq = sc64_route_age_freq(sc64_route_age[slot]);
    if (increment && freq < 63u) ++freq;
    sc64_route_age[slot] = sc64_route_age_pack(freq, sc64_route_clock);
}
#endif
#ifdef SC64_RACES
static int GBA_HOT sc64_route_get(int slot, int cell)
{
#ifdef SC64_ROUTE_PACK3
    u32 bit = (u32)cell * 3u;
    unsigned byte = bit >> 3, shift = bit & 7u;
    u16 pair = sc64_route_field[slot][byte];
    if (shift > 5u) pair |= (u16)sc64_route_field[slot][byte + 1] << 8;
    return (pair >> shift) & 7u;
#else
    u8 v = sc64_route_field[slot][cell >> 1];
    return (cell & 1) ? v >> 4 : v & 15;
#endif
}

#ifdef SC64_ROUTE_NEW_CELL
static void __attribute__((noinline)) sc64_route_put(int slot, int cell, int direction)
#else
static void GBA_HOT sc64_route_put(int slot, int cell, int direction)
#endif
{
#ifdef SC64_ROUTE_PACK3
    u32 bit = (u32)cell * 3u;
    unsigned byte = bit >> 3, shift = bit & 7u;
    u16 pair = sc64_route_field[slot][byte];
    u16 mask = (u16)(7u << shift);
    if (shift > 5u) pair |= (u16)sc64_route_field[slot][byte + 1] << 8;
    pair = (u16)((pair & ~mask) | (((u16)direction & 7u) << shift));
    sc64_route_field[slot][byte] = (u8)pair;
    if (shift > 5u) sc64_route_field[slot][byte + 1] = (u8)(pair >> 8);
#else
    u8 *p = &sc64_route_field[slot][cell >> 1];
    if (cell & 1) *p = (u8)((*p & 15) | (direction << 4));
    else *p = (u8)((*p & 240) | direction);
#endif
}
#endif


static void
#ifdef SC64_ROUTE_ACTIVE_STRIDE
sc64_routes_reset_state(void)
#else
sc64_routes_reset(void)
#endif
{
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    (void)sc64_route_configure();
#endif
    sc64_route_witness_reset();
    memset(sc64_route_valid, 0, sizeof(sc64_route_valid));
    SC64_POINT_PREFIX_RESET();
    sc64_facility_frontiers_reset();
    SC64_ROUTE_POINT_TAIL_RELEASE();
#ifdef SC64_ROUTE_POINT_POINTER_PROBE
    sc64_route_point_saved = -1;
#endif
#ifdef SC64_RANGE_WORK
    sc64_range_route_reset();
#endif
#ifdef SC64_ROUTE_DECAY_FREQ
    memset(sc64_route_age, 0, sizeof(sc64_route_age));
    sc64_route_clock = 0;
#endif
}

#ifdef SC64_ROUTE_ACTIVE_STRIDE
/* The donors' bytes are only good for the grid they were flooded on. */
static void sc64_routes_forget_donors(void)
{
    sc64_wide_memo_reset();
    SC64_ROUTE_DONORS_CLEAR();
#ifdef SC64_ROUTE_KEEP_FIELDS
    sc64_route_grid_copied = 0;
    sc64_route_open_head = sc64_route_open_count = 0;
#endif
    SC64_ROUTE_KEEP_FORGET();
}

/* Map start, load, shape change or any explicit reset: no field survives. */
static void
sc64_routes_reset(void)
{
    sc64_routes_reset_state();
    sc64_routes_forget_donors();
}

/* A complete point field in a valid logical slot is about to leave the logical
 * cache: its bytes become a donor for its goal. */
static void sc64_route_make_donor(int slot)
{
    int f = sc64_route_lphys[slot];
    if (!sc64_route_pcount || !sc64_route_valid[slot]) return;
    if (sc64_route_valid[slot] == 1 && !(sc64_route_goal[slot] & SC64_ROUTE_DEPOT_TAG)) {
        sc64_route_pf_flags[f] |= SC64_ROUTE_FLAG_DONOR;
        sc64_route_pf_goal[f] = sc64_route_goal[slot];
        sc64_route_pf_stamp[f] = ++sc64_route_donor_clock;
    } else {
        sc64_route_pf_flags[f] = 0;
    }
}

static u8 *sc64_route_phys_base(int id)
{
    return sc64_route_pool + (unsigned)id * sc64_route_active_bytes;
}

/* Give a logical slot another physical field; the displaced one takes over the
 * other's former role. No bytes move. */
static void sc64_route_swap_phys(int slot, int id)
{
    int old = sc64_route_lphys[slot];
    u8 other;
    if (old == id) return;
    other = sc64_route_pf_owner[id];
    sc64_route_lphys[slot] = (u8)id;
    sc64_route_pf_owner[id] = (u8)slot;
    sc64_route_field[slot] = sc64_route_phys_base(id);
    sc64_route_pf_owner[old] = other;
    if (other != 0xff) {
        sc64_route_lphys[other] = (u8)old;
        sc64_route_field[other] = sc64_route_phys_base(old);
    }
}

/* A physical field whose bytes may be overwritten: a free one, else the
 * oldest donor. Never a field of a valid logical slot, never `avoid`. */
static int sc64_route_pick_target(int avoid)
{
    int id, best = -1;
    for (id = 0; id < sc64_route_pcount; ++id) {
        u8 owner = sc64_route_pf_owner[id];
        if (id == avoid || (owner != 0xff && sc64_route_valid[owner])) continue;
        if (!(sc64_route_pf_flags[id] & SC64_ROUTE_FLAG_DONOR)) return id;
        if (best < 0 || sc64_route_pf_stamp[id] < sc64_route_pf_stamp[best]) best = id;
    }
    return best;
}

static int sc64_route_find_donor(int goal)
{
    int id;
    for (id = 0; id < sc64_route_pcount; ++id)
        if ((sc64_route_pf_flags[id] & SC64_ROUTE_FLAG_DONOR) &&
            sc64_route_pf_goal[id] == (u16)goal) return id;
    return -1;
}

/* The slot's bytes are about to be overwritten with something that is not a
 * point field (depot flood, range snapshot). The old field survives as a donor
 * in another physical field. */
static void sc64_route_take_scratch(int slot)
{
    int f, g;
    if (!sc64_route_pcount) return;
    f = sc64_route_lphys[slot];
    sc64_route_make_donor(slot);
    g = sc64_route_pick_target(f);
    if (g >= 0) sc64_route_swap_phys(slot, g);
    sc64_route_pf_flags[sc64_route_lphys[slot]] = 0;
}
#endif

#ifdef SC64_ROUTE_KEEP_FIELDS
static void sc64_route_exact(int slot);

/* A structure changed. The cache bookkeeping is reset exactly as a full reset
 * does; the bytes of every complete point field stay behind as donors. */
static void __attribute__((noinline, unused)) sc64_routes_topology_changed(void)
{
    int i;
    (void)sc64_route_configure();
    for (i = 0; i < SC64_ROUTE_SLOTS; ++i) sc64_route_make_donor(i);
    sc64_routes_reset_state();
}

/* Called by build_path_grid before it rewrites the grid. */
static void __attribute__((noinline, unused)) sc64_routes_grid_begin(void)
{
    sc64_wide_memo_reset();
    sc64_route_grid_copied = 0;
#ifdef SC64_ROUTE_POINT_POINTER_PROBE
    sc64_route_point_saved = -1;
#endif
    if (sc64_route_pcount && sc64_route_grid_known &&
        sc64_route_keep_cols == (u8)MAP_COLS && sc64_route_keep_rows == (u8)MAP_ROWS) {
        SC64_ROUTE_POINT_TAIL_RELEASE();
        memcpy(SC64_ROUTE_OLD_GRID, path_walkable, sizeof(path_walkable));
        sc64_route_grid_copied = 1;
    }
}

/* Called by build_path_grid once the new grid is valid. When the grid changed,
 * every donor becomes stale; the cells that became walkable are logged, and
 * donors that have missed more log entries than the log holds are dropped.
 * Without a previous grid, or with too many opened cells, no donor survives. */
static void __attribute__((noinline, unused)) sc64_routes_grid_commit(void)
{
    const u8 *old = SC64_ROUTE_OLD_GRID;
    unsigned cells = (unsigned)MAP_COLS * (unsigned)MAP_ROWS;
    unsigned bytes = (cells + SC64_ROUTE_GRID_CELLS_PER_BYTE - 1u) /
                     SC64_ROUTE_GRID_CELLS_PER_BYTE;
    unsigned i, k, opened = 0, changed = 0;
    u16 list[SC64_ROUTE_LOG_SIZE];
    if (!sc64_route_pcount) goto done;
    if (!sc64_route_grid_copied) {
        sc64_routes_forget_donors();
        goto done;
    }
    sc64_route_grid_copied = 0;
    if (bytes > sizeof(path_walkable)) bytes = sizeof(path_walkable);
    for (i = 0; i < bytes; ++i) {
        if (old[i] == path_walkable[i]) continue;
        for (k = i * SC64_ROUTE_GRID_CELLS_PER_BYTE;
             k < (i + 1u) * SC64_ROUTE_GRID_CELLS_PER_BYTE && k < cells; ++k) {
            int was = SC64_GRID_GET(old, k), now = SC64_GRID_GET(path_walkable, k);
            if (was == now) continue;
            changed = 1;
            if (!now) continue;
            if (opened < SC64_ROUTE_LOG_SIZE)
                list[opened] = (u16)(sc64_cell_col(k) | (sc64_cell_row(k) << 8));
            ++opened;
        }
    }
    if (!changed) { SC64_ROUTE_KEEP_COUNT(COMMIT_SAME); goto done; }
    if (opened > SC64_ROUTE_LOG_SIZE) {
        SC64_ROUTE_KEEP_COUNT(COMMIT_OVERFLOW);
        sc64_routes_forget_donors();
        goto done;
    }
    for (i = 0; i < opened; ++i) {
        sc64_route_open_log[sc64_route_open_head] = list[i];
        if (++sc64_route_open_head == SC64_ROUTE_LOG_SIZE) sc64_route_open_head = 0;
        ++sc64_route_open_count;
    }
    for (i = 0; i < sc64_route_pcount; ++i)
        if (sc64_route_pf_flags[i] & SC64_ROUTE_FLAG_DONOR) {
            if ((u8)(sc64_route_open_count - sc64_route_pf_logn[i]) > SC64_ROUTE_LOG_SIZE) {
                SC64_ROUTE_KEEP_COUNT(COMMIT_DROP);
                sc64_route_pf_flags[i] = 0;
            } else {
                sc64_route_pf_flags[i] |= SC64_ROUTE_FLAG_STALE;
            }
        }
done:
    sc64_route_grid_known = 1;
    sc64_route_keep_cols = (u8)MAP_COLS;
    sc64_route_keep_rows = (u8)MAP_ROWS;
}
#endif

#ifdef SC64_ROUTE_KEEP_FIELDS
/* May a slot whose bytes were flooded on an earlier grid answer the next-step
 * query "from walkable origin toward goal" with its stored direction? Yes when
 * (a) the stored route from the origin to the field's root crosses only cells
 * that are walkable now, (b) the root set is unchanged and (c) no cell opened
 * since the flood can lie on, or tie with, a shortest route to the origin. A
 * cell that closed only changes the subtrees below it; a cell that opened can
 * only matter if lb + distance to the origin <= the stored length, where lb
 * is the Manhattan distance to the goal (less two for a blocked goal's 3x3
 * seed block). */
static int __attribute__((noinline))
sc64_route_gate(int slot, int origin, int goal)
{
    int i, ox, oy, gx, gy, x, y, length = 0, root_is_goal, age;
    SC64_ROUTE_KEEP_COUNT(GATE_CALL);
    ox = x = sc64_cell_col(origin);
    oy = y = sc64_cell_row(origin);
    gx = sc64_cell_col(goal);
    gy = sc64_cell_row(goal);
    for (;;) {
        int d, cell = x + y * MAP_COLS;
        if (!SC64_GRID_GET(path_walkable, cell)) {
            SC64_ROUTE_KEEP_COUNT(FAIL_BLOCKED);
            return 0;
        }
        d = sc64_route_get(slot, cell);
        if (d == 0) break;
        if (d > 4) { SC64_ROUTE_KEEP_COUNT(FAIL_CODE); return 0; }
        if (length >= 192) { SC64_ROUTE_KEEP_COUNT(FAIL_LENGTH); return 0; }
        if (d == 1) ++x; else if (d == 2) --x; else if (d == 3) ++y; else --y;
        if (x < 0 || y < 0 || x >= MAP_COLS || y >= MAP_ROWS) {
            SC64_ROUTE_KEEP_COUNT(FAIL_CODE);
            return 0;
        }
        ++length;
    }
    root_is_goal = x == gx && y == gy;
    if (!root_is_goal) {
        int dx, dy;
        if (SC64_GRID_GET(path_walkable, goal)) {
            SC64_ROUTE_KEEP_COUNT(FAIL_SEEDS);
            return 0;
        }
        for (dy = -1; dy <= 1; ++dy) for (dx = -1; dx <= 1; ++dx) {
            int cx = gx + dx, cy = gy + dy, cell;
            if ((!dx && !dy) || cx < 0 || cy < 0 || cx >= MAP_COLS || cy >= MAP_ROWS)
                continue;
            cell = cx + cy * MAP_COLS;
            if ((sc64_route_get(slot, cell) == 0) != (SC64_GRID_GET(path_walkable, cell) != 0)) {
                SC64_ROUTE_KEEP_COUNT(FAIL_SEEDS);
                return 0;
            }
        }
    }
    age = (u8)(sc64_route_open_count - SC64_ROUTE_LOGN(slot));
    for (i = 1; i <= age; ++i) {
        int at = (int)sc64_route_open_head - i, ux, uy, dxg, dyg;
        if (at < 0) at += SC64_ROUTE_LOG_SIZE;
        ux = sc64_route_open_log[at] & 255;
        uy = sc64_route_open_log[at] >> 8;
        dxg = ux > gx ? ux - gx : gx - ux;
        dyg = uy > gy ? uy - gy : gy - uy;
        if ((dxg > dyg ? dxg : dyg) <= 2) { SC64_ROUTE_KEEP_COUNT(FAIL_NEAR_GOAL); return 0; }
        if (dxg + dyg - (root_is_goal ? 0 : 2) +
            (ux > ox ? ux - ox : ox - ux) + (uy > oy ? uy - oy : oy - uy) <= length) {
            SC64_ROUTE_KEEP_COUNT(FAIL_OPENED);
            return 0;
        }
    }
    SC64_ROUTE_KEEP_COUNT(GATE_HIT);
    return 1;
}
#endif

#ifdef SC64_RANGE_WORK
/* Standalone kernel oracles do not own a live entity pool. Game integration
 * supplies the bounded target_alive predicate before including this header. */
#ifndef SC64_RANGE_TARGET_VALID
#define SC64_RANGE_TARGET_VALID(t) 1
#endif
enum {
    SC64_RANGE_ROUTE_ERROR = -1,
    SC64_RANGE_ROUTE_PENDING = 0,
    SC64_RANGE_ROUTE_FOUND = 1,
    SC64_RANGE_ROUTE_NO_PATH = 2,
    SC64_RANGE_ROUTE_CANCELLED = 3,
    SC64_RANGE_ROUTE_STALE_GUIDANCE = 4,
    SC64_RANGE_ROUTE_QUEUE_CAPACITY = 4,
    SC64_RANGE_ROUTE_RESULT_LEASE = 24,
    SC64_RANGE_ROUTE_IDLE_LIMIT = 48
};
#ifndef SC64_RANGE_WORK_BUDGET_PER_TICK
#define SC64_RANGE_WORK_BUDGET_PER_TICK 96u
#endif

/* The actor namespace is bounded by the game ingress check. The packed
 * fields are accessed as fields, never through unaligned integer pointers. */
typedef struct __attribute__((packed, aligned(2))) Sc64RangeRouteJob {
    unsigned target : 9;
    unsigned tx : 11;
    unsigned ty : 11;
    unsigned minimum : 13;
    unsigned maximum : 13;
    unsigned valid : 1;
    u16 last_request;
} Sc64RangeRouteJob;
_Static_assert(sizeof(Sc64RangeRouteJob) == 10, "range job layout");

static Sc64RangeWork sc64_range_route_work;
typedef struct Sc64RangeRouteActive {
    u16 target, last_request;
    u8 valid;
} Sc64RangeRouteActive;
static Sc64RangeRouteActive sc64_range_route_active;
static Sc64RangeRouteJob
    sc64_range_route_pending[SC64_RANGE_ROUTE_QUEUE_CAPACITY];
static u32 sc64_range_route_complete_frame;
static u8 sc64_range_route_queue_head, sc64_range_route_queue_count;
static s8 sc64_range_route_snapshot_slot = -1;
static s8 sc64_range_route_copy_slot = -1;
static unsigned short sc64_range_route_copy_cursor;
#ifdef GBA_HOST
static unsigned short sc64_range_route_last_units;
#define SC64_RANGE_RECORD_UNITS(n) (sc64_range_route_last_units = (unsigned short)(n))
#else
#define SC64_RANGE_RECORD_UNITS(n) ((void)(n))
#endif
typedef struct __attribute__((packed, aligned(2))) Sc64RangeRouteSnapshotKey {
    unsigned target : 9, tx : 11, ty : 11, minimum : 13, maximum : 13, valid : 1;
} Sc64RangeRouteSnapshotKey;
_Static_assert(sizeof(Sc64RangeRouteSnapshotKey) == 8, "range snapshot layout");
static Sc64RangeRouteSnapshotKey sc64_range_route_snapshot_key;

/* Slot bases stay fixed for a map shape. The dynamic limit hides every slot
 * that touches scratch storage while an active worker owns the planes. */
static int sc64_range_route_reduced_slots(void)
{
    return (int)SC64_ROUTE_SLOTS - (int)SC64_RANGE_WORK_RESERVED_PLANES;
}
static int sc64_range_route_usable_slots(void)
{
    if (sc64_range_route_active.valid) return sc64_range_route_reduced_slots();
    return SC64_ROUTE_SLOTS;
}

/* Claim the planes before the worker writes any scratch byte.  A packed
 * active-stride slot may cross the boundary, so discard it as well. */
static void sc64_range_route_claim_planes(void)
{
    int first = sc64_range_route_reduced_slots();
    int full = SC64_ROUTE_SLOTS;
    for (int i = first; i < full; ++i) {
#ifdef SC64_ROUTE_ACTIVE_STRIDE
        sc64_route_make_donor(i);
#endif
        sc64_route_valid[i] = 0;
        sc64_route_age[i] = 0;
    }
    if (sc64_range_route_snapshot_slot >= first) {
        sc64_range_route_snapshot_slot = -1;
        memset(&sc64_range_route_snapshot_key, 0, sizeof(sc64_range_route_snapshot_key));
    }
    if (sc64_range_route_copy_slot >= first) {
        sc64_range_route_copy_slot = -1;
        sc64_range_route_copy_cursor = 0;
    }
}

static Sc64RangeRouteJob sc64_range_route_active_key(void)
{
    Sc64RangeRouteJob key = {0};
    key.target = sc64_range_route_active.target;
    key.last_request = sc64_range_route_active.last_request;
    key.valid = sc64_range_route_active.valid;
    key.tx = sc64_range_route_work.target_x;
    key.ty = sc64_range_route_work.target_y;
    key.minimum = sc64_range_route_work.min_range;
    key.maximum = sc64_range_route_work.max_range;
    return key;
}

static int sc64_range_route_same(const Sc64RangeRouteJob *a,
                                const Sc64RangeRouteJob *b)
{
    return a->valid && b->valid && a->target == b->target &&
        a->tx == b->tx && a->ty == b->ty &&
        a->minimum == b->minimum && a->maximum == b->maximum;
}

static int sc64_range_route_same_actor_band(const Sc64RangeRouteJob *a,
                                            const Sc64RangeRouteJob *b)
{
    return a->valid && b->valid && a->target == b->target &&
        a->minimum == b->minimum && a->maximum == b->maximum;
}

static u8 *sc64_range_route_gradient_storage(void)
{
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    return sc64_route_pool + SC64_ROUTE_POOL_BYTES -
        SC64_RANGE_WORK_RESERVED_PLANES * SC64_ROUTE_BYTES;
#else
    return (u8 *)(void *)sc64_route_field[SC64_ROUTE_SLOTS - 2];
#endif
}

static u8 *sc64_range_route_frontier_storage(void)
{
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    return sc64_route_pool + SC64_ROUTE_POOL_BYTES - SC64_ROUTE_BYTES;
#else
    return (u8 *)(void *)sc64_route_field[SC64_ROUTE_SLOTS - 1];
#endif
}

static unsigned sc64_range_route_plane_capacity(void)
{
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    return SC64_ROUTE_BYTES;
#elif defined(SC64_ROUTE_PACK3)
    return SC64_ROUTE_BYTES;
#else
    return sizeof(sc64_route_field[0]);
#endif
}

static void sc64_range_route_snapshot_invalidate(void)
{
    if (sc64_range_route_snapshot_slot >= 0)
        sc64_route_valid[sc64_range_route_snapshot_slot] = 0;
    if (sc64_range_route_copy_slot >= 0)
        sc64_route_valid[sc64_range_route_copy_slot] = 0;
    sc64_range_route_snapshot_slot = -1;
    sc64_range_route_copy_slot = -1;
    sc64_range_route_copy_cursor = 0;
    memset(&sc64_range_route_snapshot_key, 0,
           sizeof(sc64_range_route_snapshot_key));
}

static void sc64_range_route_reset(void)
{
    sc64_range_work_reset(&sc64_range_route_work);
    memset(&sc64_range_route_active, 0, sizeof(sc64_range_route_active));
    memset(sc64_range_route_pending, 0, sizeof(sc64_range_route_pending));
    sc64_range_route_queue_head = sc64_range_route_queue_count = 0;
    sc64_range_route_snapshot_invalidate();
}

static int sc64_range_route_queue_index(unsigned offset)
{
    return (sc64_range_route_queue_head + (u8)offset) %
        SC64_RANGE_ROUTE_QUEUE_CAPACITY;
}

static void sc64_range_route_queue_remove(unsigned offset)
{
    for (unsigned i = offset; i + 1u < sc64_range_route_queue_count; ++i)
        sc64_range_route_pending[sc64_range_route_queue_index(i)] =
            sc64_range_route_pending[sc64_range_route_queue_index(i + 1u)];
    if (sc64_range_route_queue_count) {
        unsigned last = sc64_range_route_queue_index(
            sc64_range_route_queue_count - 1u);
        memset(&sc64_range_route_pending[last], 0,
               sizeof(sc64_range_route_pending[last]));
        --sc64_range_route_queue_count;
    }
    if (!sc64_range_route_queue_count) sc64_range_route_queue_head = 0;
}

/* Target slots are recycled. Retire only work keyed by the old occupant,
 * without allowing an unrelated queued request to inherit its gradient. */
static void sc64_range_route_forget_target(int target)
{
    if (target < 0 || target > 0xffff) return;
    for (unsigned i = sc64_range_route_queue_count; i > 0; --i) {
        unsigned at = i - 1u;
        Sc64RangeRouteJob *q = &sc64_range_route_pending[sc64_range_route_queue_index(at)];
        if (q->valid && q->target == (u16)target) sc64_range_route_queue_remove(at);
    }
    if (sc64_range_route_snapshot_key.valid &&
        sc64_range_route_snapshot_key.target == (u16)target) {
        if (sc64_range_route_snapshot_slot >= 0)
            sc64_route_valid[sc64_range_route_snapshot_slot] = 0;
        sc64_range_route_snapshot_slot = -1;
        memset(&sc64_range_route_snapshot_key, 0, sizeof(sc64_range_route_snapshot_key));
    }
    if (sc64_range_route_active.valid && sc64_range_route_active.target == (u16)target) {
        if (sc64_range_route_copy_slot >= 0)
            sc64_route_valid[sc64_range_route_copy_slot] = 0;
        sc64_range_route_copy_slot = -1;
        sc64_range_route_copy_cursor = 0;
        sc64_range_work_reset(&sc64_range_route_work);
        memset(&sc64_range_route_active, 0, sizeof(sc64_range_route_active));
    }
}

static int sc64_range_route_enqueue(const Sc64RangeRouteJob *job)
{
    for (unsigned i = 0; i < sc64_range_route_queue_count; ++i) {
        Sc64RangeRouteJob *queued =
            &sc64_range_route_pending[sc64_range_route_queue_index(i)];
        if (sc64_range_route_same(queued, job)) {
            queued->last_request = (u16)frame;
            return 1;
        }
        if (sc64_range_route_same_actor_band(queued, job)) {
            queued->tx = job->tx; queued->ty = job->ty;
            queued->last_request = (u16)frame;
            return 1;
        }
    }
    if (sc64_range_route_queue_count >= SC64_RANGE_ROUTE_QUEUE_CAPACITY) return 0;
    {
        unsigned tail = sc64_range_route_queue_index(sc64_range_route_queue_count++);
        sc64_range_route_pending[tail] = *job;
        sc64_range_route_pending[tail].last_request = (u16)frame;
        sc64_range_route_pending[tail].valid = 1;
    }
    return 1;
}

static int sc64_range_route_dequeue(Sc64RangeRouteJob *job)
{
    if (!sc64_range_route_queue_count) return 0;
    *job = sc64_range_route_pending[sc64_range_route_queue_head];
    memset(&sc64_range_route_pending[sc64_range_route_queue_head], 0,
           sizeof(sc64_range_route_pending[sc64_range_route_queue_head]));
    sc64_range_route_queue_head =
        (sc64_range_route_queue_head + 1u) % SC64_RANGE_ROUTE_QUEUE_CAPACITY;
    --sc64_range_route_queue_count;
    if (!sc64_range_route_queue_count) sc64_range_route_queue_head = 0;
    return 1;
}

static int sc64_range_route_queue_nonempty(void)
{
    return sc64_range_route_queue_count != 0;
}

static int sc64_range_route_has_replacement(void)
{
    Sc64RangeRouteJob active = sc64_range_route_active_key();
    for (unsigned i = 0; i < sc64_range_route_queue_count; ++i)
        if (sc64_range_route_same_actor_band(&active,
            &sc64_range_route_pending[sc64_range_route_queue_index(i)]))
            return 1;
    return 0;
}

static int sc64_range_route_snapshot_begin_copy(void)
{
    int slot = sc64_range_route_snapshot_slot;
    if (slot < 0) {
        for (int i = 0; i < SC64_ROUTE_ACTIVE_SLOTS; ++i)
            if (!sc64_route_valid[i]) { slot = i; break; }
        if (slot < 0) {
            slot = 0;
            for (int i = 1; i < SC64_ROUTE_ACTIVE_SLOTS; ++i) {
#ifdef SC64_ROUTE_DECAY_FREQ
                if (sc64_route_age_freq(sc64_route_age[i]) <
                        sc64_route_age_freq(sc64_route_age[slot]) ||
                    (sc64_route_age_freq(sc64_route_age[i]) ==
                        sc64_route_age_freq(sc64_route_age[slot]) &&
                     sc64_route_age_older(sc64_route_age[i],
                                          sc64_route_age[slot]))) slot = i;
#else
                if (sc64_route_age[i] < sc64_route_age[slot]) slot = i;
#endif
            }
        }
    }
    if (slot < 0 || slot >= SC64_ROUTE_ACTIVE_SLOTS) return 0;
    sc64_range_route_snapshot_slot = -1;
    memset(&sc64_range_route_snapshot_key, 0,
           sizeof(sc64_range_route_snapshot_key));
    sc64_range_route_copy_slot = slot;
    sc64_range_route_copy_cursor = 0;
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    sc64_route_take_scratch(slot);
#endif
    sc64_route_valid[slot] = 3; /* reserved/tagged; ordinary fields ignore it */
    return 1;
}

/* Copy only the current bounded chunk. Word transfers are used when both
 * addresses can be aligned together; mismatched offsets stay bytewise. */
typedef u32 sc64_range_copy_word __attribute__((__may_alias__));
static void sc64_range_copy_bytes(u8 *dst, const u8 *src, unsigned bytes)
{
    if ((((uintptr_t)dst ^ (uintptr_t)src) & 3u) != 0u) {
        while (bytes--) *dst++ = *src++;
        return;
    }
    while (bytes && ((uintptr_t)dst & 3u)) {
        *dst++ = *src++;
        --bytes;
    }
    while (bytes >= sizeof(sc64_range_copy_word)) {
        *(sc64_range_copy_word *)(void *)dst =
            *(const sc64_range_copy_word *)(const void *)src;
        dst += sizeof(sc64_range_copy_word);
        src += sizeof(sc64_range_copy_word);
        bytes -= sizeof(sc64_range_copy_word);
    }
    while (bytes--) *dst++ = *src++;
}

static int sc64_range_route_snapshot_copy(unsigned budget)
{
    unsigned bytes = sc64_range_work_ceil3((unsigned)sc64_range_route_work.cols * sc64_range_route_work.rows);
    unsigned used = 0;
    while (budget-- && sc64_range_route_copy_cursor < bytes) {
        unsigned count = bytes - sc64_range_route_copy_cursor;
        if (count > 64u) count = 64u;
        sc64_range_copy_bytes(
            sc64_route_field[sc64_range_route_copy_slot] +
                sc64_range_route_copy_cursor,
            sc64_range_route_work.gradient + sc64_range_route_copy_cursor,
            count);
        sc64_range_route_copy_cursor = (unsigned short)
            (sc64_range_route_copy_cursor + count);
        ++used;
    }
    SC64_RANGE_RECORD_UNITS(used);
    if (sc64_range_route_copy_cursor < bytes) return 0;
    sc64_range_route_snapshot_slot = sc64_range_route_copy_slot;
    sc64_range_route_copy_slot = -1;
    sc64_range_route_snapshot_key.target = sc64_range_route_active.target;
    sc64_range_route_snapshot_key.tx = sc64_range_route_work.target_x;
    sc64_range_route_snapshot_key.ty = sc64_range_route_work.target_y;
    sc64_range_route_snapshot_key.minimum = sc64_range_route_work.min_range;
    sc64_range_route_snapshot_key.maximum = sc64_range_route_work.max_range;
    sc64_range_route_snapshot_key.valid = 1;
#ifdef SC64_ROUTE_DECAY_FREQ
    sc64_route_age_touch(sc64_range_route_snapshot_slot, 1);
#else
    sc64_route_age[sc64_range_route_snapshot_slot] = ++sc64_route_clock;
#endif
    return 1;
}

static int sc64_range_route_snapshot_query(int target, int tx, int ty,
                                           int minimum, int maximum,
                                           int col, int row,
                                           int *next_col, int *next_row)
{
    unsigned cell, direction;
    int exact;
    if (sc64_range_route_snapshot_slot < 0 ||
        sc64_range_route_snapshot_slot >= SC64_ROUTE_ACTIVE_SLOTS ||
        sc64_route_valid[sc64_range_route_snapshot_slot] != 3 ||
        !sc64_range_route_snapshot_key.valid || !next_col || !next_row ||
        sc64_range_route_snapshot_key.target != target ||
        sc64_range_route_snapshot_key.minimum != minimum ||
        sc64_range_route_snapshot_key.maximum != maximum ||
        col < 0 || row < 0 || col >= MAP_COLS || row >= MAP_ROWS)
        return SC64_RANGE_ROUTE_PENDING;
    exact = sc64_range_route_snapshot_key.tx == tx &&
            sc64_range_route_snapshot_key.ty == ty;
    cell = (unsigned)col + (unsigned)row * (unsigned)MAP_COLS;
    direction = sc64_range_work_get3(
        (const u8 *)(const void *)sc64_route_field[sc64_range_route_snapshot_slot],
        cell);
    if (SC64_GRID_GET(path_walkable, cell)) {
        *next_col = col; *next_row = row;
        if (direction == 1u) ++*next_col;
        else if (direction == 2u) --*next_col;
        else if (direction == 3u) ++*next_row;
        else if (direction == 4u) --*next_row;
        else if (direction != 0u) return exact ? SC64_RANGE_ROUTE_NO_PATH :
                                                   SC64_RANGE_ROUTE_PENDING;
    } else {
        static const s8 dx[4] = {1,0,-1,0};
        static const s8 dy[4] = {0,1,0,-1};
        int found = 0;
        for (int i = 0; i < 4; ++i) {
            int cx = col + dx[i], cy = row + dy[i];
            if (cx >= 0 && cy >= 0 && cx < MAP_COLS && cy < MAP_ROWS &&
                SC64_GRID_GET(path_walkable, cx + cy * MAP_COLS) &&
                sc64_range_work_get3((const u8 *)(const void *)
                    sc64_route_field[sc64_range_route_snapshot_slot],
                    (unsigned)cx + (unsigned)cy * (unsigned)MAP_COLS) != 7u) {
                *next_col = cx; *next_row = cy; found = 1; break;
            }
        }
        if (!found) return exact ? SC64_RANGE_ROUTE_NO_PATH :
                                   SC64_RANGE_ROUTE_PENDING;
    }
    if (*next_col < 0 || *next_row < 0 || *next_col >= MAP_COLS ||
        *next_row >= MAP_ROWS || !SC64_GRID_GET(path_walkable,
            *next_col + *next_row * MAP_COLS))
        return SC64_RANGE_ROUTE_ERROR;
#ifdef SC64_ROUTE_DECAY_FREQ
    sc64_route_age_touch(sc64_range_route_snapshot_slot, 1);
#else
    sc64_route_age[sc64_range_route_snapshot_slot] = ++sc64_route_clock;
#endif
    return exact ? SC64_RANGE_ROUTE_FOUND : SC64_RANGE_ROUTE_STALE_GUIDANCE;
}

static int sc64_range_route_snapshot_matches_active(void)
{
    Sc64RangeRouteJob active = sc64_range_route_active_key();
    return sc64_range_route_snapshot_slot >= 0 &&
        sc64_range_route_snapshot_slot < SC64_ROUTE_ACTIVE_SLOTS &&
        sc64_route_valid[sc64_range_route_snapshot_slot] == 3 &&
        sc64_range_route_snapshot_key.valid && active.valid &&
        sc64_range_route_snapshot_key.target == active.target &&
        sc64_range_route_snapshot_key.tx == active.tx &&
        sc64_range_route_snapshot_key.ty == active.ty &&
        sc64_range_route_snapshot_key.minimum == active.minimum &&
        sc64_range_route_snapshot_key.maximum == active.maximum;
}

static void sc64_range_route_tick(void)
{
    unsigned used = 0, budget = SC64_RANGE_WORK_BUDGET_PER_TICK;
    int status;
    SC64_RANGE_RECORD_UNITS(0);
    /* Death, loading or burrow can make a previously requested target
     * untargetable without a topology reset. Retire those requests now. */
    if (sc64_range_route_active.valid &&
        !SC64_RANGE_TARGET_VALID(sc64_range_route_active.target))
        sc64_range_route_forget_target(sc64_range_route_active.target);
    if (sc64_range_route_snapshot_key.valid &&
        !SC64_RANGE_TARGET_VALID(sc64_range_route_snapshot_key.target))
        sc64_range_route_forget_target(sc64_range_route_snapshot_key.target);
    for (unsigned i = 0; i < sc64_range_route_queue_count;) {
        Sc64RangeRouteJob *q = &sc64_range_route_pending[sc64_range_route_queue_index(i)];
        if (!q->valid) sc64_range_route_queue_remove(i);
        else if (!SC64_RANGE_TARGET_VALID(q->target)) sc64_range_route_forget_target(q->target);
        else ++i;
    }
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    /* A changed map shape rebinds/clears the route pool and resets range
     * jobs. Do this before inspecting or dequeuing a job so no request can be
     * copied into state that configuration immediately invalidates. */
    if (!sc64_route_configure()) return;
#endif
    for (unsigned i = 0; i < sc64_range_route_queue_count;)
        if ((u16)((u16)frame - sc64_range_route_pending[
                sc64_range_route_queue_index(i)].last_request) >
                SC64_RANGE_ROUTE_IDLE_LIMIT)
            sc64_range_route_queue_remove(i);
        else ++i;
    if (sc64_range_route_active.valid &&
        sc64_range_route_work.phase != SC64_RANGE_WORK_DONE &&
        (u16)((u16)frame - sc64_range_route_active.last_request) >
            SC64_RANGE_ROUTE_IDLE_LIMIT) {
        sc64_range_work_reset(&sc64_range_route_work);
        sc64_range_route_active.valid = 0;
    }
    /* A queued successor may expire while a bounded snapshot copy is in
     * progress (for example with a deliberately tiny per-tick budget). Do
     * not leave its partially copied slot pinned after there is no consumer. */
    if (!sc64_range_route_queue_nonempty() &&
        sc64_range_route_copy_slot >= 0)
        sc64_range_route_snapshot_invalidate();
    /* Route work should not turn an otherwise idle topology invalidation into
     * an eager full-grid rebuild. Shape configuration/reset above is constant
     * time; build the collision grid only when work is actually requested. */
    if ((!sc64_range_route_active.valid ||
         sc64_range_route_work.phase == SC64_RANGE_WORK_DONE) &&
        !sc64_range_route_queue_nonempty()) return;
    if (!path_grid_valid) build_path_grid();
    if (sc64_range_route_active.valid &&
        sc64_range_route_work.phase == SC64_RANGE_WORK_DONE &&
        sc64_range_route_queue_nonempty() &&
        (sc64_range_route_has_replacement() ||
         (u32)frame - sc64_range_route_complete_frame >=
             SC64_RANGE_ROUTE_RESULT_LEASE)) {
        /* Preserve the completed route in a tagged ordinary LRU field before
         * the two scratch planes are reused by the next worker. Copy in
         * bounded 64-byte chunks, charged against this tick's work budget. */
        if (sc64_range_route_snapshot_matches_active()) {
            sc64_range_work_reset(&sc64_range_route_work);
            sc64_range_route_active.valid = 0;
        } else {
            if (sc64_range_route_copy_slot < 0 &&
                !sc64_range_route_snapshot_begin_copy()) {
                sc64_range_work_reset(&sc64_range_route_work);
                sc64_range_route_active.valid = 0;
            } else {
                (void)sc64_range_route_snapshot_copy(budget);
                return;
            }
        }
    }
    if (!sc64_range_route_active.valid) {
        Sc64RangeRouteJob next;
        if (!sc64_range_route_dequeue(&next)) return;
        sc64_range_route_claim_planes();
        sc64_range_route_active.target = next.target;
        sc64_range_route_active.last_request = next.last_request;
        sc64_range_route_active.valid = next.valid;
        status = sc64_range_work_begin(&sc64_range_route_work,
            MAP_COLS, MAP_ROWS, path_walkable, SC64_GRID_STORAGE_BYTES,
            sc64_range_route_gradient_storage(), sc64_range_route_plane_capacity(),
            sc64_range_route_frontier_storage(), sc64_range_route_plane_capacity(),
            next.tx, next.ty, next.minimum, next.maximum);
        if (status < 0) {
            sc64_range_route_active.valid = 0;
            return;
        }
    }
    if (sc64_range_route_work.phase != SC64_RANGE_WORK_DONE) {
        status = sc64_range_work_pump(&sc64_range_route_work,
            budget, &used);
        SC64_RANGE_RECORD_UNITS(used);
        if (status == SC64_RANGE_WORK_READY)
            sc64_range_route_complete_frame = (u32)frame;
        else if (status < 0) {
            sc64_range_work_reset(&sc64_range_route_work);
            sc64_range_route_active.valid = 0;
        }
    }
}

/* Return FOUND for the current exact key. On target motion, queue the latest
 * position and return STALE_GUIDANCE only from a same-target/range field;
 * current weapon checks still decide whether combat can fire. Pending and
 * no-path never expose a field for a different target or topology. */
static int sc64_range_route_next(int target, int tx, int ty,
                                 int minimum, int maximum,
                                 int col, int row,
                                 int *next_col, int *next_row)
{
    Sc64RangeRouteJob job = {0}, active;
    int status, nx = -1, ny = -1;
    unsigned exits = 0;
    if (!next_col || !next_row || target < 0 || target > 0x1ff ||
        tx < 0 || ty < 0 || tx >= MAP_COLS * 16 || ty >= MAP_ROWS * 16 ||
        minimum < 0 || maximum < minimum || maximum > 4096 ||
        col < 0 || row < 0 || col >= MAP_COLS || row >= MAP_ROWS)
        return SC64_RANGE_ROUTE_ERROR;
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    /* Queries may run before the frame-end worker tick. Rebind variable-size
     * route slots now so no old-shape gradient is read using new dimensions. */
    if (!sc64_route_configure()) return SC64_RANGE_ROUTE_ERROR;
#endif
    if (!SC64_RANGE_TARGET_VALID(target)) {
        sc64_range_route_forget_target(target);
        return SC64_RANGE_ROUTE_ERROR;
    }
    job.target = (u16)target; job.tx = (u16)tx; job.ty = (u16)ty;
    job.minimum = (u16)minimum; job.maximum = (u16)maximum; job.valid = 1;
    if (!path_grid_valid) build_path_grid();
    active = sc64_range_route_active_key();
    if (sc64_range_route_active.valid &&
        sc64_range_route_same_actor_band(&active, &job) &&
        !sc64_range_route_same(&active, &job)) {
        /* Keep bounded work on its original seed snapshot. Repeated target
         * motion coalesces the latest position, while a discovered gradient
         * remains usable as explicitly stale movement guidance. */
        sc64_range_route_active.last_request = (u16)frame;
        (void)sc64_range_route_enqueue(&job);
        status = sc64_range_work_query(&sc64_range_route_work,
                                       col, row, &nx, &ny, &exits);
        if (status == SC64_RANGE_WORK_READY) {
            if (exits) {
                static const s8 dx[4] = {1,0,-1,0};
                static const s8 dy[4] = {0,1,0,-1};
                static const u8 bits[4] = {0,2,1,3};
                for (int i = 0; i < 4; ++i) if (exits & (1u << bits[i])) {
                    nx = col + dx[i]; ny = row + dy[i]; break;
                }
            }
            if (nx >= 0 && ny >= 0 && nx < MAP_COLS && ny < MAP_ROWS &&
                SC64_GRID_GET(path_walkable, nx + ny * MAP_COLS)) {
                *next_col = nx; *next_row = ny;
                return SC64_RANGE_ROUTE_STALE_GUIDANCE;
            }
        }
        status = sc64_range_route_snapshot_query(target, tx, ty, minimum,
            maximum, col, row, next_col, next_row);
        if (status == SC64_RANGE_ROUTE_FOUND ||
            status == SC64_RANGE_ROUTE_STALE_GUIDANCE) return status;
        return SC64_RANGE_ROUTE_CANCELLED;
    }
    if (sc64_range_route_same(&active, &job)) {
        sc64_range_route_active.last_request = (u32)frame;
        status = sc64_range_work_query(&sc64_range_route_work,
                                       col, row, &nx, &ny, &exits);
        if (status == SC64_RANGE_WORK_READY) {
            if (exits) {
                static const s8 dx[4] = {1,0,-1,0};
                static const s8 dy[4] = {0,1,0,-1};
                static const u8 bits[4] = {0,2,1,3};
                for (int i = 0; i < 4; ++i) if (exits & (1u << bits[i])) {
                    nx = col + dx[i]; ny = row + dy[i]; break;
                }
            }
            if (nx < 0 || ny < 0 || nx >= MAP_COLS || ny >= MAP_ROWS ||
                !SC64_GRID_GET(path_walkable, nx + ny * MAP_COLS))
                return SC64_RANGE_ROUTE_ERROR;
            *next_col = nx; *next_row = ny;
            return SC64_RANGE_ROUTE_FOUND;
        }
        if (status == SC64_RANGE_WORK_NO_PATH) return SC64_RANGE_ROUTE_NO_PATH;
        if (status == SC64_RANGE_WORK_PENDING) {
            status = sc64_range_route_snapshot_query(target, tx, ty, minimum,
                maximum, col, row, next_col, next_row);
            if (status == SC64_RANGE_ROUTE_FOUND ||
                status == SC64_RANGE_ROUTE_STALE_GUIDANCE) return status;
            return SC64_RANGE_ROUTE_PENDING;
        }
        return SC64_RANGE_ROUTE_ERROR;
    }
    (void)sc64_range_route_enqueue(&job);
    status = sc64_range_route_snapshot_query(target, tx, ty, minimum,
        maximum, col, row, next_col, next_row);
    if (status == SC64_RANGE_ROUTE_FOUND ||
        status == SC64_RANGE_ROUTE_STALE_GUIDANCE) return status;
    return SC64_RANGE_ROUTE_PENDING;
}
#endif

#ifdef SC64_ROUTE_PARTIAL_FLOOD
/* A partial field is usable only when it has discovered the query origin's
 * exact gradient. A blocked origin waits for all walkable cardinal exits. */
static int sc64_route_origin_ready(int slot, int origin, int origin_walkable)
{
    int col, row, cell;
    if (origin < 0) return 0;
    if (origin_walkable)
        return sc64_route_get(slot, origin) != SC64_ROUTE_UNREACHABLE;
    col = sc64_cell_col(origin);
    row = sc64_cell_row(origin);
    if (col > 0) {
        cell = origin - 1;
        if (sc64_route_get(slot, cell) == SC64_ROUTE_UNREACHABLE &&
            SC64_GRID_GET(path_walkable, cell)) return 0;
    }
    if (col + 1 < MAP_COLS) {
        cell = origin + 1;
        if (sc64_route_get(slot, cell) == SC64_ROUTE_UNREACHABLE &&
            SC64_GRID_GET(path_walkable, cell)) return 0;
    }
    if (row > 0) {
        cell = origin - MAP_COLS;
        if (sc64_route_get(slot, cell) == SC64_ROUTE_UNREACHABLE &&
            SC64_GRID_GET(path_walkable, cell)) return 0;
    }
    if (row + 1 < MAP_ROWS) {
        cell = origin + MAP_COLS;
        if (sc64_route_get(slot, cell) == SC64_ROUTE_UNREACHABLE &&
            SC64_GRID_GET(path_walkable, cell)) return 0;
    }
    return 1;
}
#endif

#ifdef SC64_ROUTE_NEW_CELL
/* The destination's three bits are still 111. The borrowed visited grid
 * prevents a second write, including after a parked flood resumes. */
static inline __attribute__((always_inline)) void
sc64_route_put_new_bits(u8 *field, int cell, int direction)
{
    u32 bit=(u32)cell*3u;
    unsigned byte=bit>>3, shift=bit&7u;
    unsigned clear=(7u^(unsigned)direction)<<shift;
    field[byte]&=(u8)~clear;
    if(shift>5u)field[byte+1]&=(u8)~(clear>>8);
}

static void GBA_HOT __attribute__((noinline))
sc64_route_put_new(u8 *field, int cell, int direction)
{
    sc64_route_put_new_bits(field, cell, direction);
}
#endif

#ifdef SC64_ROUTE_FLOOD_SPLIT
/* Keep lookup/metadata cold while preserving a hot flood loop. The caller
 * passes the existing seed queue and partial-completeness state unchanged. */
static int GBA_HOT __attribute__((noinline))
sc64_route_flood(int slot, int head, int *tail, int origin,
                 int origin_walkable, int complete)
{
    int qtail = *tail;
#ifdef SC64_ROUTE_NEW_CELL
    u8 *new_field = sc64_route_field[slot];
#endif
#ifndef SC64_ROUTE_PARTIAL_FLOOD
    (void)origin;
    (void)origin_walkable;
#endif
#ifdef SC64_ROUTE_PARTIAL_FLOOD
    if (sc64_route_origin_ready(slot, origin, origin_walkable))
        complete = (qtail == 0);
    else
#endif
    while (head < qtail) {
#ifdef SC64_RACES
        int cell = bfs_queue[head++], col = sc64_cell_col(cell), row = sc64_cell_row(cell);
#else
        int cell = bfs_queue[head++], col = cell % MAP_COLS, row = cell / MAP_COLS;
#endif
        int next;
        /* The stored direction takes the neighbour back toward this cell. */
#ifdef SC64_RACES
#ifdef SC64_ROUTE_VISIT_GRID
#ifdef SC64_ROUTE_NEW_CELL
#define SC64_ROUTE_FLOOD_PUT(next, direction) sc64_route_put_new(new_field, (next), (direction))
#else
#define SC64_ROUTE_FLOOD_PUT(next, direction) sc64_route_put(slot, (next), (direction))
#endif
#define SC64_FLOOD(condition, neighbour, direction) \
        if (condition) { next = (neighbour); \
            if (SC64_GRID_GET(path_walkable, next)) { \
                SC64_ROUTE_FLOOD_PUT(next, direction); bfs_queue[qtail++] = (u16)next; \
                SC64_GRID_SET(path_walkable, next, 0); } }
#else
#define SC64_FLOOD(condition, neighbour, direction) \
        if (condition) { next = (neighbour); \
            if (SC64_GRID_GET(path_walkable, next) && sc64_route_get(slot, next) == SC64_ROUTE_UNREACHABLE) { \
                sc64_route_put(slot, next, (direction)); bfs_queue[qtail++] = (u16)next; } }
#endif
#else
#define SC64_FLOOD(condition, neighbour, direction) \
        if (condition) { next = (neighbour); \
            if (SC64_GRID_GET(path_walkable, next) && field[next] == 0xFFFF) { \
                field[next] = (u16)(((field[cell] & ~7u) + 8u) | (direction)); \
                bfs_queue[qtail++] = (u16)next; } }
#endif
        SC64_FLOOD(col > 0, cell - 1, 1);
        SC64_FLOOD(col + 1 < MAP_COLS, cell + 1, 2);
        SC64_FLOOD(row > 0, cell - MAP_COLS, 3);
        SC64_FLOOD(row + 1 < MAP_ROWS, cell + MAP_COLS, 4);
#undef SC64_FLOOD
#ifdef SC64_ROUTE_FLOOD_PUT
#undef SC64_ROUTE_FLOOD_PUT
#endif
#ifdef SC64_ROUTE_PARTIAL_FLOOD
        if (sc64_route_origin_ready(slot, origin, origin_walkable)) {
            if (head < qtail) complete = 0;
            break;
        }
#endif
    }
    *tail = qtail;
    return complete;
}
#define SC64_ROUTE_SLOT_ATTR __attribute__((noinline))
#else
#define SC64_ROUTE_SLOT_ATTR GBA_HOT
#endif
#if defined(SC64_ROUTE_DENSE_FLOOD_PROBE) && defined(SC64_ROUTE_ACTIVE_STRIDE) && \
    SC64_ROUTE_GRID_CELLS_PER_BYTE == 8 && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define SC64_ROUTE_DENSE_FLOOD 1
enum { SC64_DENSE_SIDE = 64, SC64_DENSE_STRIDE = 72,
       SC64_DENSE_CELLS = SC64_DENSE_SIDE * SC64_DENSE_SIDE,
       SC64_DENSE_BYTES = (SC64_DENSE_SIDE + 2) * SC64_DENSE_STRIDE };
/* The queue can hold every active cell. The padded byte field uses the
 * middle of scratch, clear of both the queue and the retained topology grid. */
_Static_assert(sizeof(bfs_queue) >= SC64_DENSE_CELLS * sizeof(u16) +
               3 + SC64_DENSE_BYTES + sizeof(path_walkable),
               "dense flood scratch overlaps another grid");

#define SC64_DENSE_BYTE(n, b) (7u | (((n) & (1u << (b))) ? 0u : 8u))
#define SC64_DENSE_WORD(n) (SC64_DENSE_BYTE(n, 0) | SC64_DENSE_BYTE(n, 1) << 8 | \
    SC64_DENSE_BYTE(n, 2) << 16 | SC64_DENSE_BYTE(n, 3) << 24)
static const u32 sc64_dense_words[16] = {
    SC64_DENSE_WORD(0), SC64_DENSE_WORD(1), SC64_DENSE_WORD(2), SC64_DENSE_WORD(3),
    SC64_DENSE_WORD(4), SC64_DENSE_WORD(5), SC64_DENSE_WORD(6), SC64_DENSE_WORD(7),
    SC64_DENSE_WORD(8), SC64_DENSE_WORD(9), SC64_DENSE_WORD(10), SC64_DENSE_WORD(11),
    SC64_DENSE_WORD(12), SC64_DENSE_WORD(13), SC64_DENSE_WORD(14), SC64_DENSE_WORD(15),
};
#ifdef SC64_ROUTE_LINEAR_GRID_LUT8_PROBE
/* The high nibble chooses a row and the low nibble chooses its column.
 * Each entry has the same two aligned words as the scalar nibble loads. */
#define SC64_DENSE_PAIR(l, h) { SC64_DENSE_WORD(l), SC64_DENSE_WORD(h) }
#define SC64_DENSE_PAIRS(h) \
    SC64_DENSE_PAIR(0, h), SC64_DENSE_PAIR(1, h), SC64_DENSE_PAIR(2, h), SC64_DENSE_PAIR(3, h), \
    SC64_DENSE_PAIR(4, h), SC64_DENSE_PAIR(5, h), SC64_DENSE_PAIR(6, h), SC64_DENSE_PAIR(7, h), \
    SC64_DENSE_PAIR(8, h), SC64_DENSE_PAIR(9, h), SC64_DENSE_PAIR(10, h), SC64_DENSE_PAIR(11, h), \
    SC64_DENSE_PAIR(12, h), SC64_DENSE_PAIR(13, h), SC64_DENSE_PAIR(14, h), SC64_DENSE_PAIR(15, h)
static const u32 sc64_dense_pairs[256][2] = {
    SC64_DENSE_PAIRS(0), SC64_DENSE_PAIRS(1), SC64_DENSE_PAIRS(2), SC64_DENSE_PAIRS(3),
    SC64_DENSE_PAIRS(4), SC64_DENSE_PAIRS(5), SC64_DENSE_PAIRS(6), SC64_DENSE_PAIRS(7),
    SC64_DENSE_PAIRS(8), SC64_DENSE_PAIRS(9), SC64_DENSE_PAIRS(10), SC64_DENSE_PAIRS(11),
    SC64_DENSE_PAIRS(12), SC64_DENSE_PAIRS(13), SC64_DENSE_PAIRS(14), SC64_DENSE_PAIRS(15),
};
#undef SC64_DENSE_PAIRS
#undef SC64_DENSE_PAIR
#endif
#undef SC64_DENSE_BYTE
#undef SC64_DENSE_WORD

static inline u32 sc64_dense_pack4(const u8 *p)
{
    u32 v;
    __builtin_memcpy(&v, __builtin_assume_aligned(p, 4), sizeof(v));
    v &= 0x07070707u;
    v = (v | (v >> 5)) & 0x003f003fu;
    return (v | (v >> 10)) & 0xfffu;
}

/* The padded rows begin on word boundaries and their stride is a multiple
 * of four. Leave the interior rows to the walkability unpacker. */
static inline void sc64_route_fill_borders(u8 *top, u8 *bottom, int stride)
{
    const u32 border = 0x0f0f0f0fu;
    for (int x = 0; x < stride; x += 4) {
        __builtin_memcpy(__builtin_assume_aligned(top + x, 4), &border, 4);
        __builtin_memcpy(__builtin_assume_aligned(bottom + x, 4), &border, 4);
    }
}

static int GBA_HOT __attribute__((noinline))
sc64_route_fill_dense(u8 *field, int goal)
{
    uintptr_t scratch = ((uintptr_t)(void *)(bfs_queue + SC64_DENSE_CELLS) + 3u) &
        ~(uintptr_t)3u;
    u8 *dense = (u8 *)(void *)scratch;
    const u8 *walk = path_walkable;
    const int start = (goal & 63) + 4 + ((goal >> 6) + 1) * SC64_DENSE_STRIDE;
    u16 *read = bfs_queue, *write = bfs_queue;

    sc64_route_fill_borders(dense, dense + (SC64_DENSE_SIDE + 1) * SC64_DENSE_STRIDE,
                            SC64_DENSE_STRIDE);
    for (int y = 1; y <= SC64_DENSE_SIDE; ++y) {
        u8 *row = dense + y * SC64_DENSE_STRIDE;
        const u32 border = 0x0f0f0f0fu;
        __builtin_memcpy(__builtin_assume_aligned(row, 4), &border, 4);
        __builtin_memcpy(__builtin_assume_aligned(row + 68, 4), &border, 4);
        for (int x = 4; x < 68; x += 8) {
            u32 bits = *walk++;
#ifdef SC64_ROUTE_LINEAR_GRID_LUT8_PROBE
            __builtin_memcpy(__builtin_assume_aligned(row + x, 4), sc64_dense_pairs[bits], 8);
#else
            __builtin_memcpy(__builtin_assume_aligned(row + x, 4),
                             &sc64_dense_words[bits & 15u], 4);
            __builtin_memcpy(__builtin_assume_aligned(row + x + 4, 4),
                             &sc64_dense_words[bits >> 4], 4);
#endif
        }
    }
    if (dense[start] == 7u) {
        dense[start] = 0;
        *write++ = (u16)start;
    } else {
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
            int seed = start + dy * SC64_DENSE_STRIDE + dx;
            if (dense[seed] != 7u) continue;
            dense[seed] = 0;
            *write++ = (u16)seed;
        }
    }
    while (read != write) {
        int c = *read++;
        u8 *cell = dense + c;
#define SC64_DENSE_STEP(offset, direction) \
        if (cell[(offset)] == 7u) { \
            cell[(offset)] = direction; \
            *write++ = (u16)(c + (offset)); \
        }
        SC64_DENSE_STEP(-1, 1)
        SC64_DENSE_STEP(1, 2)
        SC64_DENSE_STEP(-SC64_DENSE_STRIDE, 3)
        SC64_DENSE_STEP(SC64_DENSE_STRIDE, 4)
#undef SC64_DENSE_STEP
    }
    for (int y = 1; y <= SC64_DENSE_SIDE; ++y) {
        const u8 *row = dense + y * SC64_DENSE_STRIDE;
        for (int x = 4; x < 68; x += 8) {
            u32 pair = sc64_dense_pack4(row + x) |
                       sc64_dense_pack4(row + x + 4) << 12;
            *field++ = (u8)pair;
            *field++ = (u8)(pair >> 8);
            *field++ = (u8)(pair >> 16);
        }
    }
    return (int)(write - bfs_queue);
}
#if defined(SC64_ROUTE_LINEAR_FLOOD_PROBE) || defined(SC64_ROUTE_FACILITY_FIFO_PROBE)
enum { SC64_LINEAR_COLS = 96, SC64_LINEAR_WIDE_COLS = 128, SC64_LINEAR_MAX_ROWS = 128,
       SC64_LINEAR_PAD = 8, SC64_LINEAR_WIDE_QUEUE_LIMIT = 6144 };
#ifndef SC64_ROUTE_LINEAR_QUEUE_CAP
#define SC64_ROUTE_LINEAR_QUEUE_CAP 8192
#endif
#define SC64_LINEAR_WIDE_QUEUE_CAP ((SC64_ROUTE_LINEAR_QUEUE_CAP < SC64_LINEAR_WIDE_QUEUE_LIMIT) ? \
                                   SC64_ROUTE_LINEAR_QUEUE_CAP : SC64_LINEAR_WIDE_QUEUE_LIMIT)
_Static_assert(SC64_ROUTE_LINEAR_QUEUE_CAP >= 8 &&
               sizeof(bfs_queue) >= SC64_ROUTE_LINEAR_QUEUE_CAP * sizeof(u16) +
               3 + (SC64_LINEAR_MAX_ROWS + 2) * (SC64_LINEAR_COLS + SC64_LINEAR_PAD) +
               sizeof(path_walkable),
               "linear flood scratch overlaps the queue or retained grid");
_Static_assert(sizeof(bfs_queue) >= SC64_LINEAR_WIDE_QUEUE_CAP * sizeof(u16) +
               3 + (SC64_LINEAR_MAX_ROWS + 2) * (SC64_LINEAR_WIDE_COLS + SC64_LINEAR_PAD) +
               sizeof(path_walkable),
               "wide linear flood scratch overlaps the queue or retained grid");

#ifdef SC64_ROUTE_POINT_TAIL_PROBE
enum { SC64_POINT_TAIL_LINEAR_BYTES = (SC64_LINEAR_MAX_ROWS + 2) *
          (SC64_LINEAR_WIDE_COLS + SC64_LINEAR_PAD),
       SC64_POINT_TAIL_QUEUE_CAP =
          (sizeof(bfs_queue) - SC64_ROUTE_POINT_BYTES - SC64_POINT_TAIL_LINEAR_BYTES - 3) / sizeof(u16) };
_Static_assert(sizeof(bfs_queue) >= SC64_ROUTE_POINT_BYTES + SC64_POINT_TAIL_LINEAR_BYTES + 3 + 8 * sizeof(u16),
               "wide linear flood and point tail need disjoint scratch");
#endif
static inline int sc64_route_linear_queue_cap(int cols, int rows)
{
#ifdef SC64_ROUTE_POINT_TAIL_PROBE
    if (cols == SC64_ROUTE_POINT_SIDE && rows == SC64_ROUTE_POINT_SIDE)
        return SC64_LINEAR_WIDE_QUEUE_CAP < SC64_POINT_TAIL_QUEUE_CAP ?
               SC64_LINEAR_WIDE_QUEUE_CAP : SC64_POINT_TAIL_QUEUE_CAP;
#else
    (void)rows;
#endif
    return cols == SC64_LINEAR_WIDE_COLS ? SC64_LINEAR_WIDE_QUEUE_CAP : SC64_ROUTE_LINEAR_QUEUE_CAP;
}

#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
static inline u8 *sc64_route_linear_grid_rows(int cols, int stride, int cap,
                                              int first, int last, int borders)
#else
static inline u8 *sc64_route_linear_grid(int cols, int rows, int stride, int cap)
#endif
{
    uintptr_t scratch = ((uintptr_t)(void *)(bfs_queue + cap) + 3u) & ~(uintptr_t)3u;
    u8 *dense = (u8 *)(void *)scratch;
#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
    const u8 *walk = path_walkable + (first - 1) * (cols / 8);

    if (borders)
        sc64_route_fill_borders(dense + (first - 1) * stride, dense + (last + 1) * stride,
                                stride);
    for (int y = first; y <= last; ++y) {
#else
    const u8 *walk = path_walkable;

    sc64_route_fill_borders(dense, dense + (rows + 1) * stride, stride);
    for (int y = 1; y <= rows; ++y) {
#endif
        u8 *out = dense + y * stride;
        const u32 border = 0x0f0f0f0fu;
        __builtin_memcpy(__builtin_assume_aligned(out, 4), &border, 4);
        __builtin_memcpy(__builtin_assume_aligned(out + cols + 4, 4),
                         &border, 4);
        for (int x = 4; x < cols + 4; x += 8) {
            u32 bits = *walk++;
#ifdef SC64_ROUTE_LINEAR_GRID_LUT8_PROBE
            __builtin_memcpy(__builtin_assume_aligned(out + x, 4),
                             sc64_dense_pairs[bits], 8);
#else
            __builtin_memcpy(__builtin_assume_aligned(out + x, 4),
                             &sc64_dense_words[bits & 15u], 4);
            __builtin_memcpy(__builtin_assume_aligned(out + x + 4, 4),
                             &sc64_dense_words[bits >> 4], 4);
#endif
        }
    }
    return dense;
}

#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
static inline u8 *sc64_route_linear_grid(int cols, int rows, int stride, int cap)
{
    return sc64_route_linear_grid_rows(cols, stride, cap, 1, rows, 1);
}
#endif

static inline u32 sc64_dense_pack8(const u8 *p)
{
    return sc64_dense_pack4(p) | sc64_dense_pack4(p + 4) << 12;
}

#ifdef SC64_ROUTE_LINEAR_WORD_PACK_PROBE
/* The dense helpers above require little endian. Four 24-bit groups
 * occupy exactly three aligned words; neither source borders nor bytes
 * beyond the active field are included. The route pool and all eligible
 * packed row widths are word aligned. Keep the general byte writer for
 * any caller outside that layout. */
static void __attribute__((noinline))
sc64_route_pack_linear_words(u8 *field, const u8 *dense,
                             int cols, int rows, int stride)
{
    for (int y = 1; y <= rows; ++y) {
        const u8 *in = dense + y * stride + 4;
        for (int x = 0; x < cols; x += 32) {
            u32 a = sc64_dense_pack8(in + x);
            u32 b = sc64_dense_pack8(in + x + 8);
            u32 low = a | b << 24;
            __builtin_memcpy(__builtin_assume_aligned(field, 4), &low, 4);
            u32 c = sc64_dense_pack8(in + x + 16);
            u32 mid = b >> 8 | c << 16;
            __builtin_memcpy(__builtin_assume_aligned(field + 4, 4), &mid, 4);
            u32 d = sc64_dense_pack8(in + x + 24);
            u32 high = c >> 16 | d << 8;
            __builtin_memcpy(__builtin_assume_aligned(field + 8, 4), &high, 4);
            field += 12;
        }
    }
}
#endif

static inline void sc64_route_pack_linear(u8 *field, const u8 *dense,
                                          int cols, int rows, int stride)
{
#ifdef SC64_ROUTE_LINEAR_WORD_PACK_PROBE
    if (!(cols & 31) && !((uintptr_t)(void *)field & 3u)) {
        sc64_route_pack_linear_words(field, dense, cols, rows, stride);
        return;
    }
#endif
    for (int y = 1; y <= rows; ++y) {
        const u8 *in = dense + y * stride;
        for (int x = 4; x < cols + 4; x += 8) {
            u32 pair = sc64_dense_pack8(in + x);
            *field++ = (u8)pair;
            *field++ = (u8)(pair >> 8);
            *field++ = (u8)(pair >> 16);
        }
    }
}

#endif
#ifdef SC64_ROUTE_LINEAR_FLOOD_PROBE
/* Keep the oldest-to-newest FIFO order. A batch may append at most four
 * cells per pop; make room between batches instead of wrapping each access.
 * No live route bytes or grid bits have changed if a frontier does not fit. */
#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
static inline __attribute__((always_inline)) int
sc64_route_expand_linear_fifo(u8 *dense, int tail, int stride, int cap,
                              int head, int can_compact, int *stopped_head, int *stopped_tail)
#elif defined(SC64_ROUTE_POINT_PREFIX_PROBE)
static int GBA_HOT __attribute__((noinline))
sc64_route_expand_linear_from(u8 *dense, int tail, int stride, int cap, int head)
#else
static int GBA_HOT __attribute__((noinline))
sc64_route_expand_linear(u8 *dense, int tail, int stride, int cap)
#endif
{
#ifndef SC64_ROUTE_POINT_PREFIX_PROBE
    int head = 0;
#endif
    int consumed = 0;
    while (head < tail) {
        int limit = head + (cap - tail) / 4;
        if (limit > tail) limit = tail;
        if (limit == head) {
#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
            if (!can_compact) {
                if (stopped_head) *stopped_head = head;
                if (stopped_tail) *stopped_tail = tail;
                return -1;
            }
#endif
            int pending = tail - head;
            if (pending > cap - 4) return -1;
            for (int i = 0; i < pending; ++i) bfs_queue[i] = bfs_queue[head + i];
            consumed += head;
            head = 0;
            tail = pending;
            continue;
        }
#ifdef SC64_ROUTE_LINEAR_POINTER_FIFO_PROBE
        u16 *read = bfs_queue + head, *write = bfs_queue + tail;
        const u16 *end = bfs_queue + limit;
        do {
            const int c = *read++;
#define SC64_LINEAR_STEP(offset, direction) \
            if (dense[c + (offset)] == 7u) { \
                dense[c + (offset)] = direction; \
                *write++ = (u16)(c + (offset)); \
            }
            SC64_LINEAR_STEP(-1, 1)
            SC64_LINEAR_STEP(1, 2)
            SC64_LINEAR_STEP(-stride, 3)
            SC64_LINEAR_STEP(stride, 4)
#undef SC64_LINEAR_STEP
        } while (read != end);
        head = limit;
        tail = (int)(write - bfs_queue);
#else
        do {
            int c = bfs_queue[head++];
#define SC64_LINEAR_STEP(offset, direction) \
            if (dense[c + (offset)] == 7u) { \
                dense[c + (offset)] = direction; \
                bfs_queue[tail++] = (u16)(c + (offset)); \
            }
            SC64_LINEAR_STEP(-1, 1)
            SC64_LINEAR_STEP(1, 2)
            SC64_LINEAR_STEP(-stride, 3)
            SC64_LINEAR_STEP(stride, 4)
#undef SC64_LINEAR_STEP
        } while (head < limit);
#endif
    }
    return consumed + tail;
}

#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
static int GBA_HOT __attribute__((noinline))
sc64_route_expand_linear_from(u8 *dense, int tail, int stride, int cap, int head)
{
    return sc64_route_expand_linear_fifo(dense, tail, stride, cap, head, 1, 0, 0);
}
#endif

#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
static inline int sc64_route_expand_linear(u8 *dense, int tail, int stride, int cap)
{
    return sc64_route_expand_linear_from(dense, tail, stride, cap, 0);
}
#endif

#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
#ifdef SC64_ROUTE_LINEAR_EMPTY_GOAL_PROBE
static inline int sc64_route_linear_goal_is_empty(int goal, int cols, int rows)
{
    if (SC64_GRID_GET(path_walkable, goal)) return 0;
    const int col = sc64_cell_col(goal), row = sc64_cell_row(goal);
    const int left = col > 0 ? col - 1 : col;
    const int top = row > 0 ? row - 1 : row;
    const int right = col + 1 < cols ? col + 1 : col;
    const int bottom = row + 1 < rows ? row + 1 : row;

    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x)
            if (SC64_GRID_GET(path_walkable, y * cols + x)) return 0;
    return 1;
}
#endif

static inline int sc64_route_linear_seed(u8 *dense, int start, int stride)
{
    int tail = 0;
    if (dense[start] == 7u) {
        dense[start] = 0;
        bfs_queue[tail++] = (u16)start;
    } else {
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
            int seed = start + dy * stride + dx;
            if (dense[seed] != 7u) continue;
            dense[seed] = 0;
            bfs_queue[tail++] = (u16)seed;
        }
    }
    return tail;
}

#ifdef SC64_ROUTE_LINEAR_SPARSE_PACK_PROBE
enum { SC64_ROUTE_SPARSE_LIMIT = 384 };

/* No queue compaction is allowed before the sparse writer. Every visited
 * tile, beginning with the seeds, must still be in the discovery list. */
static inline void
sc64_route_pack_linear_sparse(u8 *field, const u8 *dense, int cols, int tail,
                              int learn_span)
{
#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
    int first = SC64_LINEAR_MAX_ROWS, last = 0;
#else
    (void)learn_span;
#endif
    sc64_route_field_clear(field);
    for (int i = 0; i < tail; ++i) {
        const int at = bfs_queue[i];
        /* Interior columns 4..131 at stride 136. Multiplying by 241
         * recovers the row because 136 * 241 = 32768 + 8. */
        const int row = (int)(((unsigned)at * 241u) >> 15);
        const int cell = at - row * SC64_LINEAR_PAD - cols - 4;
        sc64_route_put_new(field, cell, dense[at]);
#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
        if (learn_span) {
            if (row < first) first = row;
            if (row > last) last = row;
        }
#endif
    }
#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
    enum { MAX_SMALL_ROUTE_ROWS = 16 };
    if (learn_span && last >= first && last - first < MAX_SMALL_ROUTE_ROWS) {
        sc64_small_route_first = (u8)first;
        sc64_small_route_last = (u8)last;
    }
#endif
}
#endif

#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
static int
sc64_route_small_escape(const u8 *dense, int row, int outside,
                        int cols, int rows, int stride)
{
    if (outside < 1 || outside > rows) return 0;
    const u8 *inside = dense + row * stride + 4;
    const int start = (outside - 1) * cols;
    for (int x = 0; x < cols; ++x)
        if (inside[x] < SC64_ROUTE_UNREACHABLE &&
            SC64_GRID_GET(path_walkable, start + x)) return 1;
    return 0;
}

/* The remembered span is only a hint. Flood the current grid, then prove
 * that this component has no exit through either artificial boundary.
 * Capacity or escape failures leave the destination bytes untouched. */
static int __attribute__((noinline))
sc64_route_try_small_component_internal(u8 *field, int goal, int cols, int rows,
                                        int stride, int cap, int *resume_head, int *resume_tail)
{
    enum { SMALL_QUEUE_CAP = SC64_ROUTE_SPARSE_LIMIT + 4 };
    const int first = sc64_small_route_first, last = sc64_small_route_last;
    if (cols != SC64_LINEAR_WIDE_COLS || rows != SC64_LINEAR_MAX_ROWS ||
        !first || cap < SMALL_QUEUE_CAP)
        return -1;
    const int row = sc64_cell_row((unsigned)goal) + 1;
    if (row < first || row > last || !SC64_GRID_GET(path_walkable, goal)) return -1;

    u8 *dense = sc64_route_linear_grid_rows(cols, stride, cap, first, last, 1);
    const int start = goal - (row - 1) * cols + row * stride + 4;
    dense[start] = 0;
    bfs_queue[0] = (u16)start;
    int head = 0, stopped_tail = 0;
    const int tail = sc64_route_expand_linear_fifo(dense, 1, stride,
                                                    SMALL_QUEUE_CAP, 0, 0, &head, &stopped_tail);
#ifdef SC64_ROUTE_SMALL_COMPONENT_RESUME_PROBE
    /* No discovered boundary cell may have missed an outside neighbour.
     * Once outside rows are initialized, the unprocessed FIFO can continue
     * in the original order, including any later boundary crossing. */
    if (resume_head && resume_tail && (tail < 0 || tail > SC64_ROUTE_SPARSE_LIMIT) &&
        !sc64_route_small_escape(dense, first, first - 1, cols, rows, stride) &&
        !sc64_route_small_escape(dense, last, last + 1, cols, rows, stride)) {
        *resume_head = tail < 0 ? head : tail;
        *resume_tail = tail < 0 ? stopped_tail : tail;
        sc64_small_route_first = 0;
        if (first > 1) sc64_route_linear_grid_rows(cols, stride, cap, 1, first - 1, 0);
        if (last < rows) sc64_route_linear_grid_rows(cols, stride, cap, last + 1, rows, 0);
        sc64_route_fill_borders(dense, dense + (rows + 1) * stride, stride);
        return -1;
    }
#else
    (void)resume_head; (void)resume_tail;
#endif
    if (tail < 0 || tail > SC64_ROUTE_SPARSE_LIMIT ||
        sc64_route_small_escape(dense, first, first - 1, cols, rows, stride) ||
        sc64_route_small_escape(dense, last, last + 1, cols, rows, stride)) {
        sc64_small_route_first = 0;
        return -1;
    }
    sc64_route_pack_linear_sparse(field, dense, cols, tail, 0);
    SC64_ROUTE_KEEP_COUNT(SMALL_COMPONENT);
    return tail;
}

static inline int
sc64_route_try_small_component(u8 *field, int goal, int cols, int rows, int stride, int cap)
{
    return sc64_route_try_small_component_internal(field, goal, cols, rows, stride, cap, 0, 0);
}
#endif

/* A compaction would require at least cap - 3 discoveries. Earlier prefix
 * pops are still in the queue when the complete field fits this bound. */
static inline __attribute__((always_inline)) void
sc64_route_pack_linear_complete(u8 *field, const u8 *dense, int cols, int rows,
                               int stride, int cap, int tail, int goal)
{
#ifdef SC64_ROUTE_LINEAR_SPARSE_PACK_PROBE
    if (cols == SC64_LINEAR_WIDE_COLS && tail <= SC64_ROUTE_SPARSE_LIMIT && tail <= cap - 4) {
#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
        int learn_span = rows == SC64_LINEAR_MAX_ROWS &&
            SC64_GRID_GET(path_walkable, goal) &&
            (!sc64_small_route_first ||
             sc64_cell_row((unsigned)goal) + 1 < sc64_small_route_first ||
             sc64_cell_row((unsigned)goal) + 1 > sc64_small_route_last);
#else
        int learn_span = 0;
#endif
        sc64_route_pack_linear_sparse(field, dense, cols, tail, learn_span);
        return;
    }
#else
    (void)cap;
    (void)tail;
#endif
#ifndef SC64_ROUTE_SMALL_COMPONENT_PROBE
    (void)goal;
#endif
    sc64_route_pack_linear(field, dense, cols, rows, stride);
}

static int __attribute__((noinline))
sc64_route_fill_linear(u8 *field, int goal)
{
    const int cols = MAP_COLS, rows = MAP_ROWS, stride = cols + SC64_LINEAR_PAD;
#ifdef SC64_ROUTE_LINEAR_EMPTY_GOAL_PROBE
    /* With no walkable seed, the normal pack writes all unreachable codes. */
    if (sc64_route_linear_goal_is_empty(goal, cols, rows)) {
#ifdef SC64_ROUTE_WORD_CLEAR
        sc64_route_field_clear(field);
#else
        memset(field, 0xff, sc64_route_active_bytes);
#endif
        return 0;
    }
#endif
    const int cap = sc64_route_linear_queue_cap(cols, rows);
#ifdef SC64_ROUTE_SMALL_COMPONENT_PROBE
#ifdef SC64_ROUTE_SMALL_COMPONENT_RESUME_PROBE
    int resume_head = -1, resume_tail = -1;
    int small = sc64_route_try_small_component_internal(field, goal, cols, rows, stride, cap,
                                                          &resume_head, &resume_tail);
    if (small >= 0) return small;
    if (resume_head >= 0) {
        u8 *dense = (u8 *)(void *)(((uintptr_t)(void *)(bfs_queue + cap) + 3u) & ~(uintptr_t)3u);
        int tail = sc64_route_expand_linear_from(dense, resume_tail, stride, cap, resume_head);
        if (tail < 0) return tail;
        sc64_route_pack_linear_complete(field, dense, cols, rows, stride, cap, tail, goal);
        return tail;
    }
#else
    int small = sc64_route_try_small_component(field, goal, cols, rows, stride, cap);
    if (small >= 0) return small;
#endif
#endif
    u8 *dense = sc64_route_linear_grid(cols, rows, stride, cap);
    const int row = sc64_cell_row(goal);
    const int start = goal + row * SC64_LINEAR_PAD + stride + 4;
    int tail = sc64_route_linear_seed(dense, start, stride);
    tail = sc64_route_expand_linear(dense, tail, stride, cap);
    if (tail < 0) return tail;
    sc64_route_pack_linear_complete(field, dense, cols, rows, stride, cap, tail, goal);
    return tail;
}
#else
/* Keep the release full-fill path intact while the prefix is optional. */
#ifdef SC64_ROUTE_LINEAR_EMPTY_GOAL_PROBE
static inline int sc64_route_linear_goal_has_seed(int col, int row,
                                                 int cols, int rows)
{
    const int left = col > 0 ? col - 1 : col;
    const int top = row > 0 ? row - 1 : row;
    const int right = col + 1 < cols ? col + 1 : col;
    const int bottom = row + 1 < rows ? row + 1 : row;

    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x)
            if (SC64_GRID_GET(path_walkable, y * cols + x)) return 1;
    return 0;
}
#endif

static int __attribute__((noinline))
sc64_route_fill_linear(u8 *field, int goal)
{
    const int cols = MAP_COLS, rows = MAP_ROWS, stride = cols + SC64_LINEAR_PAD;
#ifdef SC64_ROUTE_LINEAR_EMPTY_GOAL_PROBE
    /* With no walkable seed, the normal pack writes all unreachable codes. */
    if (!SC64_GRID_GET(path_walkable, goal) &&
        !sc64_route_linear_goal_has_seed(sc64_cell_col(goal), sc64_cell_row(goal), cols, rows)) {
#ifdef SC64_ROUTE_WORD_CLEAR
        sc64_route_field_clear(field);
#else
        memset(field, 0xff, sc64_route_active_bytes);
#endif
        return 0;
    }
#endif
    const int cap = sc64_route_linear_queue_cap(cols, rows);
    u8 *dense = sc64_route_linear_grid(cols, rows, stride, cap);
    const int row = sc64_cell_row(goal);
    const int start = goal + row * SC64_LINEAR_PAD + stride + 4;
    int tail = 0;

    if (dense[start] == 7u) {
        dense[start] = 0;
        bfs_queue[tail++] = (u16)start;
    } else {
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
            int seed = start + dy * stride + dx;
            if (dense[seed] != 7u) continue;
            dense[seed] = 0;
            bfs_queue[tail++] = (u16)seed;
        }
    }
    tail = sc64_route_expand_linear(dense, tail, stride, cap);
    if (tail < 0) return tail;
#ifdef SC64_ROUTE_LINEAR_SPARSE_PACK_PROBE
    /* A completed small component has little to pack. A compaction would
     * require at least cap - 3 discoveries, so this queue still contains
     * each visited tile, in its original position. */
    if (cols == SC64_LINEAR_WIDE_COLS && tail <= 384 && tail <= cap - 4) {
        sc64_route_field_clear(field);
        for (int i = 0; i < tail; ++i) {
            const int at = bfs_queue[i];
            /* The padded interior has columns 4..131 and stride 136.
             * 136 * 241 = 32768 + 8, with no carry through row 128. */
            const int dense_row = (int)(((unsigned)at * 241u) >> 15);
            const int cell = at - dense_row * SC64_LINEAR_PAD - cols - 4;
            sc64_route_put_new(field, cell, dense[at]);
        }
        return tail;
    }
#endif
    sc64_route_pack_linear(field, dense, cols, rows, stride);
    return tail;
}
#endif
#endif
#endif
#if defined(SC64_ROUTE_LINEAR_FLOOD_PROBE) && !defined(SC64_ROUTE_DENSE_FLOOD)
#error "linear flood probe requires the active-stride packed-grid dense helpers"
#endif
#if defined(SC64_ROUTE_LINEAR_SPARSE_PACK_PROBE) && \
    (!defined(SC64_ROUTE_LINEAR_FLOOD_PROBE) || !defined(SC64_ROUTE_NEW_CELL) || \
     !defined(SC64_ROUTE_WORD_CLEAR))
#error "sparse linear packing requires the wide linear flood and fresh packed writes"
#endif

#if defined(SC64_ROUTE_POINT_PREFIX_SPARSE_PACK_PROBE) && \
    (!defined(SC64_ROUTE_POINT_PREFIX_PROBE) || !defined(SC64_ROUTE_LINEAR_SPARSE_PACK_PROBE))
#error "sparse prefix packing requires the point prefix and sparse linear pack"
#endif

#if defined(SC64_ROUTE_WIDE_DEPOT_FULL) && \
    (!defined(SC64_ROUTE_LINEAR_FLOOD_PROBE) || !defined(SC64_DEPOT_BOUNDED))
#error "wide depot fills require the canonical linear and bounded depot paths"
#endif

#if defined(SC64_ROUTE_FACILITY_FIFO_PROBE) && \
    (!defined(SC64_ROUTE_DENSE_FLOOD) || !defined(SC64_DEPOT_BOUNDED))
#error "facility FIFO probe requires bounded depot and active-stride packed-grid dense helpers"
#endif

#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
#include "sc64_route_point_prefix_probe.h"
#endif

#ifdef SC64_ROUTE_ACTIVE_STRIDE
#ifdef SC64_WIDE_POINT_MEMO_PROBE
#include "sc64_route_wide_memo.h"
#endif
/* Flood the whole field of a goal into a slot on the current grid. Returns the
 * number of queued cells (for diagnostics). */
static int __attribute__((noinline)) sc64_route_fill(int slot, int goal)
{
    int i, tail = 0;
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
    sc64_point_prefix_forget(slot);
#endif
#ifdef SC64_ROUTE_DENSE_FLOOD
    if (MAP_COLS == SC64_DENSE_SIDE && MAP_ROWS == SC64_DENSE_SIDE)
        tail = sc64_route_fill_dense(sc64_route_field[slot], goal);
    else
#endif
    {
#ifdef SC64_ROUTE_LINEAR_FLOOD_PROBE
    if ((MAP_COLS == SC64_LINEAR_COLS || MAP_COLS == SC64_LINEAR_WIDE_COLS) &&
        MAP_ROWS > 0 && MAP_ROWS <= SC64_LINEAR_MAX_ROWS) {
#ifdef SC64_WIDE_POINT_MEMO_PROBE
        if (MAP_COLS == SC64_MEMO_SIDE && MAP_ROWS == SC64_MEMO_SIDE)
            tail = sc64_route_fill_wide_slot(slot, goal);
        else
#endif
            tail = sc64_route_fill_linear(sc64_route_field[slot], goal);
        if (tail >= 0) goto fill_finished;
        tail = 0;
    }
#endif

    SC64_ROUTE_POINT_TAIL_RELEASE();
#ifdef SC64_ROUTE_WORD_CLEAR
    sc64_route_field_clear(sc64_route_field[slot]);
#else
    memset(sc64_route_field[slot], 255,
#ifdef SC64_ROUTE_ACTIVE_STRIDE
           sc64_route_active_bytes
#else
           SC64_ROUTE_BYTES
#endif
           );
#endif
    if (SC64_GRID_GET(path_walkable, goal)) {
        sc64_route_put(slot, goal, 0);
        bfs_queue[tail++] = (u16)goal;
#ifdef SC64_ROUTE_VISIT_GRID
        SC64_GRID_SET(path_walkable, goal, 0);
#endif
    } else {
        int x = sc64_cell_col(goal), y = sc64_cell_row(goal), dx, dy;
        for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) {
            int col = x + dx, row = y + dy, cell;
            if (col < 0 || row < 0 || col >= MAP_COLS || row >= MAP_ROWS) continue;
            cell = col + row * MAP_COLS;
            if (SC64_GRID_GET(path_walkable, cell)) {
                if (sc64_route_get(slot, cell) == SC64_ROUTE_UNREACHABLE) {
                    sc64_route_put(slot, cell, 0); bfs_queue[tail++] = (u16)cell;
#ifdef SC64_ROUTE_VISIT_GRID
                    SC64_GRID_SET(path_walkable, cell, 0);
#endif
                }
            }
        }
    }
    (void)sc64_route_flood(slot, 0, &tail, -1, 0, 1);
#ifdef SC64_ROUTE_VISIT_GRID
    for (i = 0; i < tail; ++i) SC64_GRID_SET(path_walkable, bfs_queue[i], 1);
#endif
    (void)i;
    }
#ifdef SC64_ROUTE_LINEAR_FLOOD_PROBE
fill_finished:
#endif
#ifdef SC64_ROUTE_KEEP_FIELDS
    SC64_ROUTE_LOGN(slot) = sc64_route_open_count;
#endif
    SC64_ROUTE_PF(slot) = 0;
    SC64_ROUTE_KEEP_COUNT(FILL);
    return tail;
}

#ifdef SC64_ROUTE_POINT_POINTER_PROBE
/* Wide fixed-layout slots keep their own metadata. Rotate only backing
 * pointers on safe point misses; range scratch continues to use fixed
 * pool offsets. The parked plane contributes no logical residency. */
static int __attribute__((noinline))
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
sc64_route_fill_point_pointer(int slot, int goal, int origin)
#else
sc64_route_fill_point_pointer(int slot, int goal)
#endif
{
    if (MAP_COLS == SC64_ROUTE_POINT_SIDE && MAP_ROWS == SC64_ROUTE_POINT_SIDE
#ifdef SC64_RANGE_WORK
        && slot < sc64_range_route_reduced_slots()
#endif
    ) {
        const int victim = sc64_route_valid[slot] == 1 && !SC64_ROUTE_LAZY(slot) &&
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
            !sc64_point_prefix_find(slot) &&
#endif
            sc64_route_goal[slot] < SC64_ROUTE_POINT_SIDE * SC64_ROUTE_POINT_SIDE ?
            sc64_route_goal[slot] : -1;
        const int hit = goal == sc64_route_point_saved;
        if (hit || victim >= 0) {
            u8 *old = sc64_route_field[slot];
            sc64_route_field[slot] = sc64_route_point_spare;
            sc64_route_point_spare = old;
            sc64_route_point_saved = victim;
        }
        if (hit) {
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
            /* The incoming field is complete. The displaced parked field
             * has no tail key and no longer belongs to this logical slot. */
            sc64_point_prefix_forget(slot);
#endif
            SC64_ROUTE_LOGN(slot) = sc64_route_open_count;
            SC64_ROUTE_PF(slot) = 0;
            SC64_ROUTE_KEEP_COUNT(POINT_POINTER);
            return 0;
        }
    }
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
    return sc64_point_prefix_fill(slot, goal, origin);
#else
    return sc64_route_fill(slot, goal);
#endif
}
#endif

/* Give a lazy slot the bytes a flood on the current grid gives. The cache
 * bookkeeping is untouched. */
static void __attribute__((noinline)) sc64_route_exact(int slot)
{
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
    if (sc64_point_prefix_complete(slot)) return;
#endif
    if (!SC64_ROUTE_LAZY(slot)) return;
    SC64_ROUTE_KEEP_COUNT(MATERIALIZE);
    (void)sc64_route_fill(slot, (int)sc64_route_goal[slot]);
}

static int __attribute__((noinline)) sc64_route_reaches(int slot, int cell)
{
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
    if (sc64_point_prefix_find(slot)) {
        if (sc64_route_get(slot, cell) != SC64_ROUTE_UNREACHABLE) return 1;
#ifdef SC64_ROUTE_POINT_COMPONENT_PROBE
        int connected = sc64_point_prefix_component_reaches(slot, cell, sc64_route_goal[slot]);
        if (connected >= 0) return connected;
#endif
    }
#endif
    if (SC64_ROUTE_LAZY(slot) &&
        SC64_GRID_GET(path_walkable, cell) &&
        sc64_route_gate(slot, cell, (int)sc64_route_goal[slot])) return 1;
    sc64_route_exact(slot);
    return sc64_route_get(slot, cell) != SC64_ROUTE_UNREACHABLE;
}
#define SC64_ROUTE_REACHES(slot, cell) sc64_route_reaches((slot), (cell))
#define SC64_ROUTE_EXACT(slot) sc64_route_exact(slot)
#else
#define SC64_ROUTE_REACHES(slot, cell) \
    (sc64_route_get((slot), (cell)) != SC64_ROUTE_UNREACHABLE)
#define SC64_ROUTE_EXACT(slot) ((void)0)
#endif
static int SC64_ROUTE_SLOT_ATTR
#ifdef SC64_ROUTE_PARTIAL_FLOOD
sc64_route_slot_for_origin(int goal, int origin, int origin_walkable)
#elif defined(SC64_ROUTE_KEEP_FIELDS)
sc64_route_slot_for(int goal, int origin)
#else
sc64_route_slot(int goal)
#endif
{
    int i, slot = -1, head = 0, tail = 0, active_slots;
#ifdef SC64_ROUTE_PARTIAL_FLOOD
    int partial_slot = -1, complete = 1;
#endif
#ifndef SC64_RACES
    u16 *field;
#endif
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    if (!sc64_route_configure()) return -1;
#endif
#ifdef SC64_ROUTE_DECAY_FREQ
    sc64_route_age_request();
#endif
    active_slots = SC64_ROUTE_ACTIVE_SLOTS;
    for (i = 0; i < active_slots; i++) {
#ifdef SC64_RANGE_WORK
        if (i == sc64_range_route_copy_slot) continue;
        if ((sc64_route_valid[i] == 1 || sc64_route_valid[i] == 2) &&
            sc64_route_goal[i] == goal) {
#else
        if (sc64_route_valid[i] && sc64_route_goal[i] == goal) {
#endif
#ifdef SC64_ROUTE_PARTIAL_FLOOD
            if (sc64_route_valid[i] == 1 ||
                sc64_route_origin_ready(i, origin, origin_walkable)) {
#ifdef SC64_ROUTE_DECAY_FREQ
                sc64_route_age_touch(i, 1);
#else
                sc64_route_age[i] = ++sc64_route_clock;
#endif
                sc64_route_hits++;
                return i;
            }
            partial_slot = i;
#else
#ifdef SC64_ROUTE_KEEP_FIELDS
#ifdef SC64_ROUTE_POINT_SECOND_EXACT_HIT
            sc64_point_prefix_require_exact_hit(i, origin, 0);
#elif defined(SC64_ROUTE_POINT_PREFIX_PROBE)
            sc64_point_prefix_require(i, origin);
#endif
            if (SC64_ROUTE_LAZY(i) &&
                (origin < 0 || !sc64_route_gate(i, origin, goal)))
                sc64_route_exact(i);
#endif
#ifdef SC64_ROUTE_DECAY_FREQ
            sc64_route_age_touch(i, 1);
#else
            sc64_route_age[i] = ++sc64_route_clock;
#endif
            sc64_route_hits++;
            return i;
#endif
        }
#ifdef SC64_ROUTE_DECAY_FREQ
        if (slot < 0 || !sc64_route_valid[i] ||
            (sc64_route_valid[slot] &&
             (sc64_route_age_freq(sc64_route_age[i]) < sc64_route_age_freq(sc64_route_age[slot]) ||
              (sc64_route_age_freq(sc64_route_age[i]) == sc64_route_age_freq(sc64_route_age[slot]) &&
               sc64_route_age_older(sc64_route_age[i], sc64_route_age[slot]))))) slot = i;
#else
        if (slot < 0 || !sc64_route_valid[i] ||
            (sc64_route_valid[slot] && sc64_route_age[i] < sc64_route_age[slot])) slot = i;
#endif
    }
#ifdef SC64_ROUTE_PARTIAL_FLOOD
    if (partial_slot >= 0) slot = partial_slot;
#endif
#ifdef SC64_RANGE_WORK
    /* Every usable slot can be pinned by an in-progress snapshot copy. */
    if (slot < 0) return -1;
    if (slot == sc64_range_route_snapshot_slot) {
        sc64_range_route_snapshot_slot = -1;
        memset(&sc64_range_route_snapshot_key, 0,
               sizeof(sc64_range_route_snapshot_key));
    }
#endif
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    {
        /* The bookkeeping below is a flood's. If a donor holds the goal's
         * bytes, the slot takes that physical field instead of flooding. */
        (void)head;
        (void)i;
        if (sc64_route_pcount) {
            int old = sc64_route_lphys[slot], donor, target;
            sc64_route_make_donor(slot);
            donor = sc64_route_find_donor(goal);
            if (donor >= 0) {
                u8 stale = sc64_route_pf_flags[donor] & SC64_ROUTE_FLAG_STALE;
                sc64_route_swap_phys(slot, donor);
                sc64_route_pf_flags[donor] &= (u8)~SC64_ROUTE_FLAG_DONOR;
                sc64_route_goal[slot] = (u16)goal;
                tail = 0;
                SC64_ROUTE_KEEP_COUNT(ADOPT);
#ifdef SC64_ROUTE_KEEP_FIELDS
                if (stale && (origin < 0 || !sc64_route_gate(slot, origin, goal)))
                    tail = sc64_route_fill(slot, goal);
#else
                (void)stale;
#endif
            } else {
                target = sc64_route_pick_target(old);
                if (target >= 0) sc64_route_swap_phys(slot, target);
                tail = sc64_route_fill(slot, goal);
            }
        } else {
#if defined(SC64_ROUTE_POINT_POINTER_PROBE) && defined(SC64_ROUTE_POINT_PREFIX_PROBE)
            tail = sc64_route_fill_point_pointer(slot, goal, origin);
#elif defined(SC64_ROUTE_POINT_POINTER_PROBE)
            tail = sc64_route_fill_point_pointer(slot, goal);
#elif defined(SC64_ROUTE_POINT_PREFIX_PROBE)
            tail = sc64_point_prefix_fill(slot, goal, origin);
#else
            tail = sc64_route_fill(slot, goal);
#endif
        }
        (void)tail;
    }
#else
#ifdef SC64_RACES
#ifdef SC64_ROUTE_WORD_CLEAR
    sc64_route_field_clear(sc64_route_field[slot]);
#else
    memset(sc64_route_field[slot], 255,
#ifdef SC64_ROUTE_ACTIVE_STRIDE
           sc64_route_active_bytes
#else
           SC64_ROUTE_BYTES
#endif
           );
#endif
#else
    field = sc64_route_field[slot];
    memset(field, 255, MAP_CELLS * sizeof(*field));
#endif
    if (SC64_GRID_GET(path_walkable, goal)) {
#ifdef SC64_RACES
        sc64_route_put(slot, goal, 0);
#else
        field[goal] = 0;
#endif
        bfs_queue[tail++] = (u16)goal;
#ifdef SC64_ROUTE_VISIT_GRID
        SC64_GRID_SET(path_walkable, goal, 0);
#endif
    } else {
#ifdef SC64_RACES
        int x = sc64_cell_col(goal), y = sc64_cell_row(goal), dx, dy;
#else
        int x = goal % MAP_COLS, y = goal / MAP_COLS, dx, dy;
#endif
        for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) {
            int col = x + dx, row = y + dy, cell;
            if (col < 0 || row < 0 || col >= MAP_COLS || row >= MAP_ROWS) continue;
            cell = col + row * MAP_COLS;
            if (SC64_GRID_GET(path_walkable, cell)) {
#ifdef SC64_RACES
                if (sc64_route_get(slot, cell) == SC64_ROUTE_UNREACHABLE) {
                    sc64_route_put(slot, cell, 0); bfs_queue[tail++] = (u16)cell;
#ifdef SC64_ROUTE_VISIT_GRID
                    SC64_GRID_SET(path_walkable, cell, 0);
#endif
                }
#else
                field[cell] = 0; bfs_queue[tail++] = (u16)cell;
#endif
            }
        }
    }
#ifdef SC64_ROUTE_FLOOD_SPLIT
#ifdef SC64_ROUTE_PARTIAL_FLOOD
    complete = sc64_route_flood(slot, head, &tail,
                                origin, origin_walkable, complete
                                );
#else
    (void)sc64_route_flood(slot, head, &tail, -1, 0, 1);
#endif
#else
#ifdef SC64_ROUTE_PARTIAL_FLOOD
    if (sc64_route_origin_ready(slot, origin, origin_walkable)) complete = (tail == 0);
    else
#endif
    while (head < tail) {
#ifdef SC64_RACES
        int cell = bfs_queue[head++], col = sc64_cell_col(cell), row = sc64_cell_row(cell);
#else
        int cell = bfs_queue[head++], col = cell % MAP_COLS, row = cell / MAP_COLS;
#endif
        int next;
        /* The stored direction takes the neighbour back toward this cell. */
#ifdef SC64_RACES
#ifdef SC64_ROUTE_VISIT_GRID
#define SC64_FLOOD(condition, neighbour, direction) \
        if (condition) { next = (neighbour); \
            if (SC64_GRID_GET(path_walkable, next)) { \
                sc64_route_put(slot, next, (direction)); bfs_queue[tail++] = (u16)next; \
                SC64_GRID_SET(path_walkable, next, 0); } }
#else
#define SC64_FLOOD(condition, neighbour, direction) \
        if (condition) { next = (neighbour); \
            if (SC64_GRID_GET(path_walkable, next) && sc64_route_get(slot, next) == SC64_ROUTE_UNREACHABLE) { \
                sc64_route_put(slot, next, (direction)); bfs_queue[tail++] = (u16)next; } }
#endif
#else
#define SC64_FLOOD(condition, neighbour, direction) \
        if (condition) { next = (neighbour); \
            if (SC64_GRID_GET(path_walkable, next) && field[next] == 0xFFFF) { \
                field[next] = (u16)(((field[cell] & ~7u) + 8u) | (direction)); \
                bfs_queue[tail++] = (u16)next; } }
#endif
        SC64_FLOOD(col > 0, cell - 1, 1);
        SC64_FLOOD(col + 1 < MAP_COLS, cell + 1, 2);
        SC64_FLOOD(row > 0, cell - MAP_COLS, 3);
        SC64_FLOOD(row + 1 < MAP_ROWS, cell + MAP_COLS, 4);
#undef SC64_FLOOD
#ifdef SC64_ROUTE_PARTIAL_FLOOD
        if (sc64_route_origin_ready(slot, origin, origin_walkable)) {
            if (head < tail) complete = 0;
            break;
        }
#endif
    }
#endif
#ifdef SC64_ROUTE_VISIT_GRID
    /* Each enqueued cell was cleared exactly once, so bfs_queue is a compact
     * restoration list for the temporarily borrowed walkability bits. */
    for (i = 0; i < tail; ++i) SC64_GRID_SET(path_walkable, bfs_queue[i], 1);
#endif
#endif
    sc64_route_goal[slot] = (u16)goal;
#ifdef SC64_ROUTE_DECAY_FREQ
#ifdef SC64_ROUTE_PARTIAL_FLOOD
    if (partial_slot >= 0) sc64_route_age_touch(slot, 0);
    else sc64_route_age[slot] = sc64_route_age_pack(1u, sc64_route_clock);
#else
    sc64_route_age[slot] = sc64_route_age_pack(1u, sc64_route_clock);
#endif
#else
    sc64_route_age[slot] = ++sc64_route_clock;
#endif
#ifdef SC64_ROUTE_PARTIAL_FLOOD
    sc64_route_valid[slot] = complete ? 1 : 2;
#else
    sc64_route_valid[slot] = 1;
#endif
    sc64_route_builds++;
#ifdef SC64_ROUTE_MONOTONE_DIAG_ENABLED
    sc64_route_probe_host_flood((unsigned)tail);
#endif
    return slot;
}

#undef SC64_ROUTE_SLOT_ATTR

#ifdef SC64_ROUTE_KEEP_FIELDS
static int __attribute__((noinline)) sc64_route_slot(int goal)
{
    return sc64_route_slot_for(goal, -1);
}
/* The slot lookup of a next-step query: the query's origin cell, recorded by
 * the step-slot function that always runs first, lets a lazy slot answer. */
static int __attribute__((noinline)) sc64_route_slot_q(int goal)
{
    int origin = sc64_route_query_origin;
    sc64_route_query_origin = -1;
    return sc64_route_slot_for(goal, origin);
}
#define SC64_ROUTE_SLOT_Q(goal) sc64_route_slot_q(goal)
#else
#define SC64_ROUTE_SLOT_Q(goal) sc64_route_slot(goal)
#endif

#ifdef SC64_ROUTE_PARTIAL_FLOOD
/* Keep the legacy complete-field API for callers that do not have an origin. */
static int GBA_HOT sc64_route_slot(int goal)
{
    return sc64_route_slot_for_origin(goal, -1, 0);
}
#endif

#if defined(SC64_RACES) && !defined(SC64_ROUTE_PARTIAL_FLOOD)
/* A nearby cached field only qualifies when its exact gradient reaches the
 * requested goal. Decode the origin once and carry the coordinates along
 * the bounded walk, rather than dividing the cell index at every step. */
static int __attribute__((noinline))
sc64_route_near_root_reaches(int slot, int cell, int goal, int root)
{
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
#if defined(SC64_ROUTE_POINT_NEAR_COMPONENT_PROBE) || defined(SC64_ROUTE_POINT_NEAR_DISTANCE_PROBE)
    if (cell != goal && sc64_point_prefix_find(slot) &&
        sc64_route_get(slot, cell) == SC64_ROUTE_UNREACHABLE) {
#ifdef SC64_ROUTE_POINT_NEAR_COMPONENT_PROBE
        if (sc64_point_prefix_component_reaches(slot, cell, sc64_route_goal[slot]) == 0) return 0;
#endif
#ifdef SC64_ROUTE_POINT_NEAR_DISTANCE_PROBE
        if (sc64_point_prefix_near_distance_miss(slot, cell, goal, root)) return 0;
#endif
    }
#endif
#ifdef SC64_ROUTE_POINT_NEAR_DEMAND_PROBE
    /* The gradient only needs the origin and its already discovered
     * parents. Let this point reader use the existing bounded resume. */
    sc64_point_prefix_require_exact_hit(slot, cell, 1);
#else
    sc64_point_prefix_require(slot, cell);
#endif
#endif
#ifdef SC64_ROUTE_KEEP_FIELDS
    /* The gate proves the preferred path to the cached root still agrees
     * with a fresh flood. If the new goal lies on it, the same suffix proof
     * applies; keep the rest of the field lazy for independent origins. */
    if (SC64_ROUTE_LAZY(slot) && !sc64_route_gate(slot, cell, root))
        SC64_ROUTE_EXACT(slot);
#else
    (void)root;
#endif
    int cols = MAP_COLS, rows = MAP_ROWS;
    int row = sc64_cell_row((unsigned)cell), col = cell - row * cols;
    if (!SC64_GRID_GET(path_walkable, cell)) return cell == goal;
    for (unsigned step = 0; step < 128u && cell != goal; ++step) {
        int d = sc64_route_get(slot, cell);
        if (d == 1) { if (++col >= cols) break; ++cell; }
        else if (d == 2) { if (--col < 0) break; --cell; }
        else if (d == 3) { if (++row >= rows) break; cell += cols; }
        else if (d == 4) { if (--row < 0) break; cell -= cols; }
        else break;
        if (!SC64_GRID_GET(path_walkable, cell)) return 0;
    }
    return cell == goal;
}

#ifdef SC64_ROUTE_MONOTONE_ENABLED
static int __attribute__((noinline))
sc64_route_step_slot_mode(int origin, int goal, int allow_build)
{
    int i, used = 0, active_slots;
#ifdef SC64_ROUTE_KEEP_FIELDS
    sc64_route_query_origin = SC64_GRID_GET(path_walkable, origin) ? (short)origin : -1;
#endif
    if (origin == goal || !SC64_GRID_GET(path_walkable, origin) ||
        !SC64_GRID_GET(path_walkable, goal)) return allow_build ? SC64_ROUTE_SLOT_Q(goal) : -1;
    active_slots = SC64_ROUTE_ACTIVE_SLOTS;
    for (i = 0; i < active_slots; ++i)
#ifdef SC64_RANGE_WORK
        if ((sc64_route_valid[i] == 1 || sc64_route_valid[i] == 2) &&
            sc64_route_goal[i] == (u16)goal) return SC64_ROUTE_SLOT_Q(goal);
#else
        if (sc64_route_valid[i] && sc64_route_goal[i] == (u16)goal) return SC64_ROUTE_SLOT_Q(goal);
#endif
#ifdef SC64_ROUTE_DECAY_FREQ
    if ((sc64_route_clock & SC64_ROUTE_RECENCY_MASK) == SC64_ROUTE_RECENCY_MASK)
        return allow_build ? SC64_ROUTE_SLOT_Q(goal) : -1;
#endif
    for (i = 0; i < active_slots && used < 2; ++i) {
        int root, rx, ry, gx, gy, apart;
        if (sc64_route_valid[i] != 1 || (sc64_route_goal[i] & SC64_ROUTE_DEPOT_TAG)) continue;
        root = (int)sc64_route_goal[i];
        /* A root within four cells of the goal is at most four rows and four
         * columns away, so a larger index gap cannot qualify. This skips the
         * divisions below for nearly every cached field. */
        apart = root > goal ? root - goal : goal - root;
        if (apart > 4 * MAP_COLS + 4) continue;
        if (!SC64_GRID_GET(path_walkable, root)) continue;
        rx = root % MAP_COLS; ry = root / MAP_COLS;
        gx = goal % MAP_COLS; gy = goal / MAP_COLS;
        if ((rx > gx ? rx-gx : gx-rx) + (ry > gy ? ry-gy : gy-ry) > 4) continue;
        ++used;
        if (!sc64_route_near_root_reaches(i, origin, goal, root)) continue;
#ifdef SC64_ROUTE_DECAY_FREQ
        sc64_route_age_request();
        sc64_route_age_touch(i, 1);
#else
        sc64_route_age[i] = ++sc64_route_clock;
#endif
        sc64_route_hits++;
        return i;
    }
    return allow_build ? SC64_ROUTE_SLOT_Q(goal) : -1;
}

static int __attribute__((noinline)) sc64_route_step_slot(int origin, int goal)
{
    return sc64_route_step_slot_mode(origin, goal, 1);
}
#else
/* FIFO L/R/U/D discovery selects the lexicographically first shortest path
 * from the root. Every suffix of that path is the same preferred shortest
 * path from its own root, so a new goal on the cached gradient preserves the
 * exact next step, including ties. Blocked endpoints and partial fields use
 * the ordinary lookup instead.
 *
 * Try at most two nearby-root fields and 128 steps each, then fall back. Keep
 * the cache search and fallback dispatch in ROM, with no additional state.
 * Only the next-step caller may consume a field with a different root. */
static int __attribute__((noinline))
sc64_route_step_slot(int origin, int goal)
{
    int i, used = 0, active_slots;
#ifdef SC64_ROUTE_KEEP_FIELDS
    sc64_route_query_origin = SC64_GRID_GET(path_walkable, origin) ? (short)origin : -1;
#endif
    if (origin == goal || !SC64_GRID_GET(path_walkable, origin) ||
        !SC64_GRID_GET(path_walkable, goal)) return SC64_ROUTE_SLOT_Q(goal);
    active_slots = SC64_ROUTE_ACTIVE_SLOTS;
    for (i = 0; i < active_slots; ++i)
#ifdef SC64_RANGE_WORK
        if ((sc64_route_valid[i] == 1 || sc64_route_valid[i] == 2) &&
            sc64_route_goal[i] == (u16)goal) return SC64_ROUTE_SLOT_Q(goal);
#else
        if (sc64_route_valid[i] && sc64_route_goal[i] == (u16)goal) return SC64_ROUTE_SLOT_Q(goal);
#endif
#ifdef SC64_ROUTE_DECAY_FREQ
    if ((sc64_route_clock & SC64_ROUTE_RECENCY_MASK) == SC64_ROUTE_RECENCY_MASK) return SC64_ROUTE_SLOT_Q(goal);
#endif
    for (i = 0; i < active_slots && used < 2; ++i) {
        int root, rx, ry, gx, gy, apart;
        if (sc64_route_valid[i] != 1 || (sc64_route_goal[i] & SC64_ROUTE_DEPOT_TAG)) continue;
        root = (int)sc64_route_goal[i];
        /* A root within four cells of the goal is at most four rows and four
         * columns away, so a larger index gap cannot qualify. This skips the
         * divisions below for nearly every cached field. */
        apart = root > goal ? root - goal : goal - root;
        if (apart > 4 * MAP_COLS + 4) continue;
        if (!SC64_GRID_GET(path_walkable, root)) continue;
        rx = root % MAP_COLS; ry = root / MAP_COLS;
        gx = goal % MAP_COLS; gy = goal / MAP_COLS;
        if ((rx > gx ? rx-gx : gx-rx) + (ry > gy ? ry-gy : gy-ry) > 4) continue;
        ++used;
        if (!sc64_route_near_root_reaches(i, origin, goal, root)) continue;
#ifdef SC64_ROUTE_DECAY_FREQ
        sc64_route_age_request();
        sc64_route_age_touch(i, 1);
#else
        sc64_route_age[i] = ++sc64_route_clock;
#endif
        sc64_route_hits++;
        return i;
    }
    return SC64_ROUTE_SLOT_Q(goal);
}
#endif
#endif

#if defined(SC64_RACES) && defined(SC64_ROUTE_PACK3)
/* Inflated structure cells are rare actor origins. Keep their gradient walk in
 * ROM so the hot route query stays small; selection/ties remain identical. */
static int __attribute__((noinline))
sc64_route_blocked_start(int slot,int col,int row,int goal,int *out_col,int *out_row)
{
    static const s8 dx[4]={1,-1,0,0},dy[4]={0,0,1,-1};
    int i,best=-1,cost=0x7fffffff;
    for(i=0;i<4;i++) {
        int cx=col+dx[i],cy=row+dy[i],distance,candidate;
        if(cx<0||cy<0||cx>=MAP_COLS||cy>=MAP_ROWS)continue;
        candidate=cx+cy*MAP_COLS;
        if(sc64_route_get(slot,candidate)==SC64_ROUTE_UNREACHABLE)continue;
        /* Follow each adjacent packed gradient to compare actual path lengths.
         * Direction zero (including a blocked-goal seed) stops this walk. */
        distance=0;
        while(candidate!=goal&&distance<MAP_CELLS) {
            int d=sc64_route_get(slot,candidate);
            if(d<1||d>4)break;
            if(d==1)candidate++;
            else if(d==2)candidate--;
            else if(d==3)candidate+=MAP_COLS;
            else candidate-=MAP_COLS;
            ++distance;
        }
        if(distance<cost){cost=distance;best=i;}
    }
    if(best<0)return 0;
    *out_col=col+dx[best];*out_row=row+dy[best];
    return 1;
}
#endif

#if defined(SC64_RANGE_WORK) && defined(SC64_RACES) && defined(SC64_ROUTE_PACK3)
#ifdef SC64_ROUTE_POINT_FAR_READ
#include "sc64_route_point_far_read.h"
#endif
/* Read an existing point slot without touching its recency. A stale or
 * deferred field can require exact materialization. */
static int __attribute__((noinline))
sc64_range_cached_point_step(int x, int y, int tx, int ty, int *nx, int *ny)
{
    int col, row, goal, cell, slot = -1, direction;
    if (!path_grid_valid || x < 0 || y < 0 || tx < 0 || ty < 0 ||
        x >= MAP_COLS * 16 || y >= MAP_ROWS * 16 ||
        tx >= MAP_COLS * 16 || ty >= MAP_ROWS * 16) return 0;
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    if (!sc64_route_configure()) return 0;
#endif
    col = x / 16; row = y / 16; cell = col + row * MAP_COLS;
    goal = tx / 16 + (ty / 16) * MAP_COLS;
    for (int i = 0; i < SC64_ROUTE_ACTIVE_SLOTS; ++i) {
        if ((sc64_route_valid[i] != 1 && sc64_route_valid[i] != 2) ||
            sc64_route_goal[i] != (u16)goal) continue;
#ifdef SC64_ROUTE_PARTIAL_FLOOD
        if (sc64_route_valid[i] == 2 &&
            !sc64_route_origin_ready(i, cell, SC64_GRID_GET(path_walkable, cell)))
            continue;
#endif
        slot = i; break;
    }
    if (slot < 0) return 0;
#ifdef SC64_ROUTE_POINT_FAR_READ
    if (!SC64_ROUTE_LAZY(slot) && sc64_point_prefix_find(slot) &&
        sc64_route_get(slot, cell) == SC64_ROUTE_UNREACHABLE &&
        sc64_point_far_read(cell, goal, &direction)) goto point_direction;
#endif
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
    sc64_point_prefix_require(slot, cell);
#endif
#ifdef SC64_ROUTE_KEEP_FIELDS
    if (SC64_ROUTE_LAZY(slot) &&
        (!SC64_GRID_GET(path_walkable, cell) || !sc64_route_gate(slot, cell, goal)))
        sc64_route_exact(slot);
#endif
    direction = sc64_route_get(slot, cell);
#ifdef SC64_ROUTE_POINT_FAR_READ
point_direction:
#endif
    if (direction == SC64_ROUTE_UNREACHABLE && !SC64_GRID_GET(path_walkable, cell)) {
        if (!sc64_route_blocked_start(slot, col, row, goal, &col, &row)) return 0;
    } else if (direction == SC64_ROUTE_UNREACHABLE) return 0;
    else if (direction == 0) { *nx = tx; *ny = ty; return 1; }
    else if (direction == 1) ++col;
    else if (direction == 2) --col;
    else if (direction == 3) ++row;
    else if (direction == 4) --row;
    else return 0;
    if (col < 0 || row < 0 || col >= MAP_COLS || row >= MAP_ROWS) return 0;
    *nx = col * 16 + 8; *ny = row * 16 + 8;
    return 1;
}
#endif

#ifdef SC64_ROUTE_L_FAST_PATH
/* The reverse BFS expands left, right, up, then down. Its preferred shortest
 * path runs from the goal horizontally, then vertically. If every cell on that
 * L is walkable, no obstacle elsewhere can change the origin's first step. */
static int GBA_HOT
sc64_route_preferred_l_clear(int start_col, int start_row,
                             int goal_col, int goal_row)
{
    int col = goal_col, row = goal_row;
    while (col != start_col) {
        col += start_col > col ? 1 : -1;
        if (!SC64_GRID_GET(path_walkable, col + row * MAP_COLS)) return 0;
    }
    while (row != start_row) {
        row += start_row > row ? 1 : -1;
        if (!SC64_GRID_GET(path_walkable, col + row * MAP_COLS)) return 0;
    }
    return 1;
}
#endif

#ifdef SC64_ROUTE_MONOTONE_WITNESS_ENABLED
/* Admit a long route only after seeing the same goal twice. */
static int sc64_route_witness_admit(int goal)
{
    for (unsigned i = 0; i < sc64_route_witness.recent_count; ++i)
        if (sc64_route_witness.recent_goals[i] == goal) return 1;
    sc64_route_witness.recent_goals[sc64_route_witness.recent_next] = (u16)goal;
    if (sc64_route_witness.recent_count < SC64_ROUTE_WITNESS_COUNT)
        ++sc64_route_witness.recent_count;
    sc64_route_witness.recent_next = (sc64_route_witness.recent_next + 1u) % SC64_ROUTE_WITNESS_COUNT;
    return 0;
}

static void sc64_route_witness_store(int cell, int goal,
                                     const sc64_route_probe_stats *stats)
{
    Sc64RouteWitness *path = &sc64_route_witness.paths[sc64_route_witness.next];
    const unsigned steps = stats->path_steps < SC64_ROUTE_WITNESS_MAX_STEPS ?
                           stats->path_steps : SC64_ROUTE_WITNESS_MAX_STEPS;
    /* The search stack runs from the root to the origin. Keep the edges
     * closest to the origin so the next request can use this witness. */
    const unsigned skipped_steps = stats->path_steps - steps;
    path->cell = (u16)cell;
    path->goal_and_signs = (u16)((unsigned)goal |
        (stats->x_step < 0 ? SC64_ROUTE_WITNESS_X_NEGATIVE : 0u) |
        (stats->y_sign < 0 ? SC64_ROUTE_WITNESS_Y_NEGATIVE : 0u));
    path->steps = (u8)steps;
    memset(path->vertical, 0, (steps + 7u) >> 3);
    if (stats->path_stack) {
        const u16 *near_origin = stats->path_stack + skipped_steps;
        for (unsigned i = 0; i + 1u < steps; ++i)
            if (near_origin[i] == SC64_PROBE_FINISHED)
                path->vertical[i >> 3] |= (u8)(1u << (i & 7u));
        if (stats->last_vertical) {
            unsigned last = steps - 1u;
            path->vertical[last >> 3] |= (u8)(1u << (last & 7u));
        }
    } else {
        unsigned first_vertical = stats->clear_horizontal > skipped_steps ?
                                  stats->clear_horizontal - skipped_steps : 0;
        for (unsigned i = first_vertical; i < steps; ++i)
            path->vertical[i >> 3] |= (u8)(1u << (i & 7u));
    }
    if (sc64_route_witness.count < SC64_ROUTE_WITNESS_COUNT) ++sc64_route_witness.count;
    sc64_route_witness.next = (sc64_route_witness.next + 1u) % SC64_ROUTE_WITNESS_COUNT;
}

static int sc64_route_witness_predecessor(const Sc64RouteWitness *path, int cols)
{
    unsigned last = path->steps - 1u;
    int delta = path->vertical[last >> 3] & (1u << (last & 7u)) ?
        (path->goal_and_signs & SC64_ROUTE_WITNESS_Y_NEGATIVE ? cols : -cols) :
        (path->goal_and_signs & SC64_ROUTE_WITNESS_X_NEGATIVE ? 1 : -1);
    return path->cell + delta;
}

/* Successive requests use the same reverse-BFS prefix on an unchanged grid.
 * Retain the current cell for repeated requests before a unit crosses a tile. */
static int sc64_route_witness_lookup(int origin, int goal, int cols, int rows,
                                      int *predecessor)
{
    if (sc64_route_witness.cols != cols || sc64_route_witness.rows != rows) {
        sc64_route_witness_reset();
        sc64_route_witness.cols = (u8)cols;
        sc64_route_witness.rows = (u8)rows;
    }
    for (unsigned i = 0; i < sc64_route_witness.count; ++i) {
        Sc64RouteWitness *path = &sc64_route_witness.paths[i];
        if ((path->goal_and_signs & SC64_ROUTE_WITNESS_GOAL_MASK) != goal) continue;
        int step = sc64_route_witness_predecessor(path, cols);
        if (origin != path->cell) {
            /* Exhaustion asks for a new proof, even at the actual root. */
            if (origin != step || path->steps == 1) continue;
            path->cell = (u16)origin;
            --path->steps;
            step = sc64_route_witness_predecessor(path, cols);
        }
        *predecessor = step;
        return 1;
    }
    return 0;
}
#endif

#ifdef SC64_ROUTE_MONOTONE_ENABLED
static int __attribute__((noinline))
sc64_route_monotone_next_step(int origin, int goal, int tx, int ty,
                              int *next_x, int *next_y)
{
    int i, predecessor = -1, status, cols = MAP_COLS, rows = MAP_ROWS;
    sc64_route_probe_stats stats;
    int active_cells;
    if (cols <= 0 || rows <= 0 || cols > 128 || rows > 128 ||
        cols * rows > MAP_CELLS) return 0;
    active_cells = cols * rows;
    if (origin < 0 || origin >= active_cells || goal < 0 || goal >= active_cells ||
        !SC64_GRID_GET(path_walkable, origin)) return 0;
    for (i = 0; i < SC64_ROUTE_ACTIVE_SLOTS; ++i)
        if (sc64_route_valid[i] == 1 && sc64_route_goal[i] == (u16)goal) return 0;
#ifdef SC64_ROUTE_DECAY_FREQ
    if ((sc64_route_clock & SC64_ROUTE_RECENCY_MASK) == SC64_ROUTE_RECENCY_MASK) return 0;
#endif
    /* Maximum memo and monotone depth: 128*128 bits, plus 255 u16 entries.
     * Keep this writer below the borrowed tail without changing its budget. */
#ifdef SC64_ROUTE_POINT_TAIL_PROBE
    _Static_assert(sizeof(bfs_queue) - SC64_ROUTE_POINT_BYTES >= 2048 + 255 * sizeof(u16),
                   "monotone probe and route tail need disjoint scratch");
#endif
#ifdef SC64_ROUTE_MONOTONE_WITNESS_ENABLED
    if (sc64_route_witness_lookup(origin, goal, cols, rows, &predecessor)) status = 1;
    else
#endif
    {
        status = sc64_route_monotone_probe(path_walkable, cols, rows, active_cells,
                                           bfs_queue, sizeof(bfs_queue)
#ifdef SC64_ROUTE_POINT_TAIL_PROBE
                                           - SC64_ROUTE_POINT_BYTES
#endif
                                           , origin, goal,
                                           512u, &predecessor, &stats);
#ifdef SC64_ROUTE_MONOTONE_WITNESS_ENABLED
        if (status == 1 && stats.nodes >= SC64_ROUTE_WITNESS_MIN_NODES && stats.path_steps > 1 &&
            sc64_route_witness_admit(goal))
            sc64_route_witness_store(origin, goal, &stats);
#endif
    }
#ifdef SC64_ROUTE_MONOTONE_DIAG_ENABLED
    sc64_route_probe_diag.attempts++;
    sc64_route_probe_diag.nodes += stats.nodes;
    sc64_route_probe_diag.candidates += stats.candidates;
    sc64_route_probe_diag.memo_checks += stats.memo_checks;
    sc64_route_probe_diag.memo_clear_bytes += stats.memo_clear_bytes;
    if (status == 1) sc64_route_probe_diag.hits++;
    else {
        sc64_route_probe_diag.fails++;
        if (status == SC64_ROUTE_PROBE_BUDGET) sc64_route_probe_diag.budget++;
    }
#endif
    if (status != 1) return 0;
#ifdef SC64_ROUTE_DECAY_FREQ
    sc64_route_age_request();
#endif
    if (predecessor == origin) { *next_x = tx; *next_y = ty; }
    else {
        *next_x = (predecessor % cols) * 16 + 8;
        *next_y = (predecessor / cols) * 16 + 8;
    }
    return 1;
}
#endif

static int GBA_HOT
sc64_route_next(int x, int y, int tx, int ty, int *next_x, int *next_y)
{
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    int col, row, goal, cell, slot, direction;
#ifdef SC64_ROUTE_L_FAST_PATH
    int goal_col, goal_row;
#endif
#else
    int col = limit(x / 16, 0, MAP_COLS - 1), row = limit(y / 16, 0, MAP_ROWS - 1);
#ifdef SC64_ROUTE_L_FAST_PATH
    int goal_col = limit(tx / 16, 0, MAP_COLS - 1);
    int goal_row = limit(ty / 16, 0, MAP_ROWS - 1);
    int goal = goal_col + goal_row * MAP_COLS;
#else
    int goal = limit(tx / 16, 0, MAP_COLS - 1) + limit(ty / 16, 0, MAP_ROWS - 1) * MAP_COLS;
#endif
    int cell = col + row * MAP_COLS, slot, direction;
#endif
#ifndef SC64_RACES
    u16 *field;
#endif
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    if (!sc64_route_configure()) return 0;
    col = limit(x / 16, 0, MAP_COLS - 1);
    row = limit(y / 16, 0, MAP_ROWS - 1);
#ifdef SC64_ROUTE_L_FAST_PATH
    goal_col = limit(tx / 16, 0, MAP_COLS - 1);
    goal_row = limit(ty / 16, 0, MAP_ROWS - 1);
    goal = goal_col + goal_row * MAP_COLS;
#else
    goal = limit(tx / 16, 0, MAP_COLS - 1) + limit(ty / 16, 0, MAP_ROWS - 1) * MAP_COLS;
#endif
    cell = col + row * MAP_COLS;
#endif
    if (!path_grid_valid) build_path_grid();
#ifdef SC64_ROUTE_L_FAST_PATH
    if (SC64_GRID_GET(path_walkable, cell) && SC64_GRID_GET(path_walkable, goal) &&
        sc64_route_preferred_l_clear(col, row, goal_col, goal_row)) {
        if (cell == goal) {
            *next_x = tx;
            *next_y = ty;
            return 1;
        }
        /* Reverse the goal-rooted horizontal-then-vertical route. */
        if (row != goal_row) row += row < goal_row ? 1 : -1;
        else col += col < goal_col ? 1 : -1;
        *next_x = col * 16 + 8;
        *next_y = row * 16 + 8;
        return 1;
    }
#endif
#if defined(SC64_RACES) && !defined(SC64_ROUTE_PARTIAL_FLOOD)
#ifdef SC64_ROUTE_MONOTONE_ENABLED
    slot = sc64_route_step_slot_mode(cell, goal, 0);
    if (slot < 0) {
        if (sc64_route_monotone_next_step(cell, goal, tx, ty, next_x, next_y)) return 1;
        slot = SC64_ROUTE_SLOT_Q(goal);
    }
#else
    slot = sc64_route_step_slot(cell, goal);
#endif
#elif defined(SC64_ROUTE_PARTIAL_FLOOD)
    slot = sc64_route_slot_for_origin(goal, cell, SC64_GRID_GET(path_walkable, cell));
#else
    slot = sc64_route_slot(goal);
#endif
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    if (slot < 0) return 0;
#endif
#ifdef SC64_RACES
    direction = sc64_route_get(slot, cell);
    if (direction == SC64_ROUTE_UNREACHABLE) direction = -1;
#else
    field = sc64_route_field[slot];
    direction = field[cell] == 0xFFFF ? -1 : field[cell] & 7;
#endif
#if defined(SC64_RACES) && defined(SC64_ROUTE_PACK3)
    if (direction < 0 && !SC64_GRID_GET(path_walkable, cell)) {
        if(!sc64_route_blocked_start(slot,col,row,goal,&col,&row))return 0;
    } else if(direction<0)return 0;
    else if(direction==0){*next_x=tx;*next_y=ty;return 1;}
    else if(direction==1)col++;
    else if(direction==2)col--;
    else if(direction==3)row++;
    else row--;
#else
    if (direction < 0 && !SC64_GRID_GET(path_walkable, cell)) {
        static const s8 dx[4] = {1,-1,0,0}, dy[4] = {0,0,1,-1};
        int i, best = -1, cost = 0x7fffffff;
        /* Imported/produced units may start in an inflated building cell. */
        for (i = 0; i < 4; i++) {
            int cx = col + dx[i], cy = row + dy[i], distance;
            int candidate;
            if (cx < 0 || cy < 0 || cx >= MAP_COLS || cy >= MAP_ROWS) continue;
#ifdef SC64_RACES
            candidate = cx + cy * MAP_COLS;
            if (sc64_route_get(slot, candidate) == SC64_ROUTE_UNREACHABLE) continue;
            /* Rare blocked starts have no distance nibble. Follow each
             * adjacent gradient to compare true path lengths. */
            distance = 0;
            while (candidate != goal && distance < MAP_CELLS) {
                int d = sc64_route_get(slot, candidate);
                if (d < 1 || d > 4) break;
                if (d == 1) candidate++;
                else if (d == 2) candidate--;
                else if (d == 3) candidate += MAP_COLS;
                else candidate -= MAP_COLS;
                ++distance;
            }
#else
            if (field[cx + cy * MAP_COLS] == 0xFFFF) continue;
            distance = field[cx + cy * MAP_COLS] >> 3;
#endif
            if (distance < cost) { cost = distance; best = i; }
        }
        if (best < 0) return 0;
        col += dx[best]; row += dy[best];
    } else if (direction < 0) return 0;
    else if (direction == 0) { *next_x = tx; *next_y = ty; return 1; }
    else if (direction == 1) col++;
    else if (direction == 2) col--;
    else if (direction == 3) row++;
    else row--;
#endif
    *next_x = col * 16 + 8; *next_y = row * 16 + 8;
    return 1;
}

#if defined(SC64_ROUTE_FACILITY_FIFO_PROBE) || defined(SC64_ROUTE_WIDE_DEPOT_FULL)
/* Match the packed field's seed predicate. The caller enumerates candidates
 * in row-major order. */
static inline int sc64_route_facility_seed(int center_x, int center_y, int col, int row,
                                           int x0, int x1, int y0, int y1, int perimeter)
{
    int px, py;
    if (perimeter) {
        if (col < 0 || col >= MAP_COLS || row < 0 || row >= MAP_ROWS ||
            ((col == x0 || col == x1) == (row == y0 || row == y1))) return 0;
        return SC64_GRID_GET(path_walkable, col + row * MAP_COLS);
    }
    return SC64_GRID_GET(path_walkable, col + row * MAP_COLS) &&
           sc64_depot_cell_point(center_x, center_y, col, row, &px, &py);
}

#endif

#ifdef SC64_ROUTE_WIDE_DEPOT_FULL
/* A blocked worker origin requires the full facility field. Seed in
 * scalar order and reuse the full-wide expansion used for point goals. */
static int __attribute__((noinline))
sc64_route_fill_wide_depot(u8 *field, int center_x, int center_y,
                          int x0, int x1, int y0, int y1)
{
    const int cols = SC64_LINEAR_WIDE_COLS, rows = SC64_LINEAR_MAX_ROWS;
    const int stride = cols + SC64_LINEAR_PAD;
    const int cap = sc64_route_linear_queue_cap(cols, rows);
    u8 *dense = sc64_route_linear_grid(cols, rows, stride, cap);
    int tail = 0;
    for (int row = y0; row <= y1; ++row) for (int col = x0; col <= x1; ++col) {
        if (!sc64_route_facility_seed(center_x, center_y, col, row, x0, x1, y0, y1, 0))
            continue;
        if (tail == cap) return -1;
        int cell = (row + 1) * stride + col + 4;
        dense[cell] = 0;
        bfs_queue[tail++] = (u16)cell;
    }
    tail = sc64_route_expand_linear(dense, tail, stride, cap);
    if (tail >= 0) sc64_route_pack_linear(field, dense, cols, rows, stride);
    return tail;
}
#endif

#ifdef SC64_ROUTE_FACILITY_FIFO_PROBE
#ifndef SC64_ROUTE_FACILITY_FIFO_FALLBACK
#define SC64_ROUTE_FACILITY_FIFO_FALLBACK() ((void)0)
#endif
/* The origin check follows each whole pop, including its remaining
 * neighbors. At entry an origin on any seed stops before the first pop.
 * The sentinel for an unbounded flood is in the padded border. */
/* The wide-only experiment keeps this large kernel in ROM: its hot copy
 * would exceed the Z10 IWRAM linker limit. */
#ifdef SC64_ROUTE_FACILITY_FIFO_WIDE_ONLY
static int __attribute__((noinline))
#else
static int GBA_HOT __attribute__((noinline))
#endif
sc64_route_expand_facility_fifo(u8 *dense, int tail, int stride, int cap,
                                int origin, int *complete)
{
    int head = 0, consumed = 0;
    if (tail && dense[origin] < 7u) {
        *complete = 0;
        return tail;
    }
    while (head < tail) {
        int limit = head + (cap - tail) / 4;
        if (limit > tail) limit = tail;
        if (limit == head) {
            int pending = tail - head;
            if (pending > cap - 4) return -1;
            for (int i = 0; i < pending; ++i) bfs_queue[i] = bfs_queue[head + i];
            consumed += head;
            head = 0;
            tail = pending;
            continue;
        }
        do {
            int c = bfs_queue[head++];
#define SC64_FACILITY_FIFO_STEP(offset, direction) \
            if (dense[c + (offset)] == 7u) { \
                dense[c + (offset)] = direction; \
                bfs_queue[tail++] = (u16)(c + (offset)); \
            }
            SC64_FACILITY_FIFO_STEP(-1, 1)
            SC64_FACILITY_FIFO_STEP(1, 2)
            SC64_FACILITY_FIFO_STEP(-stride, 3)
            SC64_FACILITY_FIFO_STEP(stride, 4)
#undef SC64_FACILITY_FIFO_STEP
            if (dense[origin] < 7u) {
                *complete = 0;
                return consumed + tail;
            }
        } while (head < limit);
    }
    return consumed + tail;
}

static int __attribute__((noinline))
sc64_route_fill_facility_fifo(u8 *field, int center_x, int center_y,
                             int x0, int x1, int y0, int y1, int perimeter,
                             int origin, int *complete)
{
    const int cols = MAP_COLS, rows = MAP_ROWS, stride = cols + SC64_LINEAR_PAD;
    const int cap = sc64_route_linear_queue_cap(cols, rows);
    u8 *dense = sc64_route_linear_grid(cols, rows, stride, cap);
    int tail = 0, start = 0;
    if (origin >= 0) start = origin + sc64_cell_row(origin) * SC64_LINEAR_PAD + stride + 4;
    for (int row = y0; row <= y1; ++row) for (int col = x0; col <= x1; ++col) {
        if (!sc64_route_facility_seed(center_x, center_y, col, row, x0, x1, y0, y1, perimeter)) continue;
        if (tail == cap) return -1;
        int cell = (row + 1) * stride + col + 4;
        dense[cell] = 0;
        bfs_queue[tail++] = (u16)cell;
    }
    tail = sc64_route_expand_facility_fifo(dense, tail, stride, cap, start, complete);
    if (tail >= 0) sc64_route_pack_linear(field, dense, cols, rows, stride);
    return tail;
}
#endif

#ifdef SC64_FACILITY_FRONTIERS
/* Share the queue's upper scratch with saves. Frontiers exist only during
 * update_orders. Keep the prior walkability grid and every 64x64 flood's
 * queue and padded grid outside this slice. */
static void sc64_facility_frontiers_begin(void)
{
    enum { side = SC64_FACILITY_FRONTIER_SIDE, stride = side + 8,
           frontier_bytes = SC64_FACILITY_FRONTIER_COUNT * sizeof(Sc64FacilityFrontier),
           alignment = _Alignof(Sc64FacilityFrontier),
#ifdef SC64_ROUTE_LINEAR_QUEUE_CAP
           queue_cells = (SC64_ROUTE_LINEAR_QUEUE_CAP > side * side ?
                          SC64_ROUTE_LINEAR_QUEUE_CAP : side * side),
#else
           queue_cells = side * side,
#endif
           flood_bytes = queue_cells * sizeof(u16) + 3 + (side + 2) * stride };
    const size_t reserved = sizeof(path_walkable) + frontier_bytes;
    if (MAP_COLS != side || MAP_ROWS != side ||
        sizeof(bfs_queue) < reserved + alignment - 1u + flood_bytes) return;
#ifdef SC64_ROUTE_POINT_TAIL_PROBE
    /* The two users only share physical bytes across map shapes. If the
     * route layout has not caught up to a shape change, wait until it has
     * released both the old live binding and the retained wide field. */
    if (sc64_route_point_saved >= 0 || (sc64_route_point_spare &&
        sc64_route_point_spare != sc64_route_point_plane)) return;
#endif
    uintptr_t end = (uintptr_t)(void *)bfs_queue + sizeof(bfs_queue);
    sc64_facility_frontiers = (Sc64FacilityFrontier *)(void *)
        ((end - reserved) & ~(uintptr_t)(alignment - 1u));
    sc64_facility_frontiers_reset();
}

/* A partial field is the prefix of the deterministic facility flood.
 * An undiscovered origin can only stop it after that prefix. Keep the
 * pending cells in pop order and the remaining walkable bits together. */
static Sc64FacilityFrontier *sc64_facility_frontier(int slot, int partial_slot,
                                                    u16 key, int cx, int cy,
                                                    int x0, int x1, int y0, int y1)
{
    Sc64FacilityFrontier *spare = 0;
    for (unsigned i = 0; i < SC64_FACILITY_FRONTIER_COUNT; ++i) {
        Sc64FacilityFrontier *p = &sc64_facility_frontiers[i];
        if (p->count && p->key == key) {
            if (slot != partial_slot || p->field != sc64_route_field[slot] ||
                p->center_x != cx || p->center_y != cy ||
                p->x0 != x0 || p->x1 != x1 || p->y0 != y0 || p->y1 != y1)
                p->count = 0;
            return p;
        }
        if (!p->count) spare = p;
    }
    if (!spare) {
        spare = &sc64_facility_frontiers[sc64_facility_frontier_next];
        sc64_facility_frontier_next = (sc64_facility_frontier_next + 1u) % SC64_FACILITY_FRONTIER_COUNT;
        spare->count = 0;
    }
    return spare;
}

static void sc64_facility_frontier_park(Sc64FacilityFrontier *p, const u8 *field,
                                        u16 key, int cx, int cy, int x0, int x1,
                                        int y0, int y1, int head, int tail, int total)
{
    int pending = tail - head;
    if (pending <= 0 || pending > SC64_FACILITY_FRONTIER_CAPACITY) {
        p->count = 0;
        return;
    }
    p->field = field;
    p->key = key;
    p->center_x = (u16)cx;
    p->center_y = (u16)cy;
    p->x0 = (short)x0;
    p->x1 = (short)x1;
    p->y0 = (short)y0;
    p->y1 = (short)y1;
    p->count = (u16)pending;
    p->discovered = (u16)total;
    memcpy(p->pending, bfs_queue + head, (size_t)pending * sizeof(*bfs_queue));
}

#if defined(SC64_ROUTE_PACK3) && defined(SC64_ROUTE_NEW_CELL)
#define SC64_ROUTE_FACILITY_64_FUSED 1
static inline __attribute__((always_inline)) int
sc64_route_facility_discover(u8 *field, u8 *available, unsigned cell, int direction, int tail)
{
    u8 *byte = &available[cell >> 3];
    unsigned mask = 1u << (cell & 7u);
    unsigned bits = *byte;
    if (bits & mask) {
        *byte = (u8)(bits ^ mask);
        sc64_route_put_new_bits(field, (int)cell, direction);
        bfs_queue[tail++] = (u16)cell;
    }
    return tail;
}

#ifdef SC64_ROUTE_DENSE_FLOOD
/* Compress four per-cell availability bits without carries between lanes. */
static inline unsigned sc64_facility_available4(u32 lanes)
{
    u32 nonzero = (lanes ^ 0x07070707u) + 0x7f7f7f7fu;
    u32 available = (~nonzero & 0x80808080u) >> 7;
    return (available * 0x01020408u) >> 24;
}

static int __attribute__((noinline))
sc64_route_expand_facility_dense(u8 *field, u8 *available, unsigned origin,
                                 int *head_out, int tail)
{
    enum { stride = SC64_DENSE_STRIDE, side = SC64_DENSE_SIDE, first = stride + 4 };
    uintptr_t scratch = ((uintptr_t)(void *)(bfs_queue + SC64_DENSE_CELLS) + 3u) &
        ~(uintptr_t)3u;
    u8 *dense = (u8 *)(void *)scratch;
    const unsigned goal = origin < SC64_DENSE_CELLS
        ? first + origin + (origin / side) * (stride - side) : 0;
    int head = *head_out, old_tail = tail;

    sc64_route_fill_borders(dense, dense + (side + 1) * stride, stride);
    for (int y = 0; y < side; ++y) {
        u8 *row = dense + (y + 1) * stride;
        const u32 border = 0x0f0f0f0fu;
        __builtin_memcpy(__builtin_assume_aligned(row, 4), &border, 4);
        __builtin_memcpy(__builtin_assume_aligned(row + side + 4, 4), &border, 4);
        for (int x = 0; x < side; x += 8) {
            unsigned bits = available[y * (side / 8) + x / 8];
            u8 *out = row + x + 4;
#ifdef SC64_ROUTE_LINEAR_GRID_LUT8_PROBE
            __builtin_memcpy(__builtin_assume_aligned(out, 4),
                             sc64_dense_pairs[bits], 8);
#else
            __builtin_memcpy(__builtin_assume_aligned(out, 4),
                             &sc64_dense_words[bits & 15u], 4);
            __builtin_memcpy(__builtin_assume_aligned(out + 4, 4),
                             &sc64_dense_words[bits >> 4], 4);
#endif
        }
    }
    while (head < tail && dense[goal] >= 7u) {
        unsigned cell = bfs_queue[head++];
        u8 *origin_byte = dense + first + cell + (cell / side) * (stride - side);
#define SC64_FACILITY_DENSE_STEP(offset, delta, dir) do { \
        if (origin_byte[offset] == 7u) { \
            origin_byte[offset] = (dir); \
            bfs_queue[tail++] = (u16)(cell + (delta)); \
        } \
    } while (0)
        SC64_FACILITY_DENSE_STEP(-1, -1, 1);
        SC64_FACILITY_DENSE_STEP(1, 1, 2);
        SC64_FACILITY_DENSE_STEP(-stride, -side, 3);
        SC64_FACILITY_DENSE_STEP(stride, side, 4);
#undef SC64_FACILITY_DENSE_STEP
    }
    *head_out = head;
    if (tail - old_tail < 512) {
        for (int i = old_tail; i < tail; ++i) {
            unsigned cell = bfs_queue[i];
            int direction = dense[first + cell + (cell / side) * (stride - side)];
            sc64_route_put_new_bits(field, (int)cell, direction);
            SC64_GRID_SET(available, cell, 0);
        }
        return tail;
    }
    /* Old discoveries were initialized as 15. Both 15 and unused 7
     * contribute 111 to the packed merge, leaving the prefix intact. */
    for (int y = 0; y < side; ++y) {
        const u8 *row = dense + (y + 1) * stride + 4;
        for (int x = 0; x < side; x += 8) {
            const u8 *p = row + x;
            u32 a, b;
            __builtin_memcpy(&a, __builtin_assume_aligned(p, 4), 4);
            __builtin_memcpy(&b, __builtin_assume_aligned(p + 4, 4), 4);
            u32 bits = sc64_dense_pack4(p) | (sc64_dense_pack4(p + 4) << 12);
            *field++ &= (u8)bits;
            *field++ &= (u8)(bits >> 8);
            *field++ &= (u8)(bits >> 16);
            *available++ = (u8)(sc64_facility_available4(a) |
                                (sc64_facility_available4(b) << 4));
        }
    }
    return tail;
}
#endif

/* Use the parked frontier's exact packed field and visited grid. The
 * origin test precedes the next whole pop, including on resumed work. */
static int __attribute__((noinline))
sc64_route_expand_facility_64(u8 *field, u8 *available, const u8 *origin_byte,
                              unsigned origin_mask, int *head_out, int tail)
{
    enum { side = SC64_FACILITY_FRONTIER_SIDE };
    int head = 0;
#ifdef SC64_ROUTE_DENSE_FLOOD
    /* A byte-grid transfer has a fixed setup cost. Save it for requests
     * whose packed phase already needed a substantial number of pops. */
    enum { prefix_pops = 768 };
#endif
    while (head < tail && (*origin_byte & origin_mask) == origin_mask) {
#ifdef SC64_ROUTE_DENSE_FLOOD
        if (head == prefix_pops) {
            unsigned origin = origin_mask
                ? (unsigned)(origin_byte - available) * 8u + (unsigned)__builtin_ctz(origin_mask)
                : SC64_DENSE_CELLS;
            *head_out = head;
            return sc64_route_expand_facility_dense(field, available, origin, head_out, tail);
        }
#endif
        unsigned cell = bfs_queue[head++];
        unsigned col = cell & (side - 1u);
        if (col != 0) tail = sc64_route_facility_discover(field, available, cell - 1, 1, tail);
        if (col < side - 1u) tail = sc64_route_facility_discover(field, available, cell + 1, 2, tail);
        if (cell >= side) tail = sc64_route_facility_discover(field, available, cell - side, 3, tail);
        if (cell < side * (side - 1)) tail = sc64_route_facility_discover(field, available, cell + side, 4, tail);
    }
    *head_out = head;
    return tail;
}
#endif
#endif

/* Depot fields use a separate key namespace and all reachable deposit cells
 * as roots. A depot moving, being removed or reusing its slot must invalidate
 * the route cache. The existing topology/load invalidation owns that contract.
 * Full depot fields serve all workers. With the bounded capability, incomplete
 * fields serve only already-discovered origins and are never component proofs.
 * A paired grid accessor may temporarily borrow and restore walkability bits. */
static int __attribute__((noinline))
sc64_route_facility_slot_for_origin(int depot_id, int center_x, int center_y, int origin
#ifdef SC64_ZP_CAMPAIGN_ACTORS
                                  , const int *edges
#endif
                                   )
{
    int i, slot = -1, head = 0, tail = 0, active_slots;
    int x0, x1, y0, y1, col, row;
    int partial_slot=-1, complete=1;
    u16 key;
#ifdef SC64_FACILITY_FRONTIERS
    Sc64FacilityFrontier *frontier = 0;
    u8 *facility_walkable = path_walkable;
    const u8 *origin_byte;
    unsigned origin_mask;
    int previous_pops = 0;
#else
#define facility_walkable path_walkable
#endif
#ifndef SC64_RACES
    u16 *field;
#endif
    if (depot_id < 0 || depot_id >= (int)SC64_ROUTE_DEPOT_TAG ||
        MAP_COLS <= 0 || MAP_ROWS <= 0 ||
        (unsigned)MAP_COLS > (unsigned)MAP_CELLS / (unsigned)MAP_ROWS ||
        center_x < 0 || center_y < 0 || center_x / 16 >= MAP_COLS ||
        center_y / 16 >= MAP_ROWS || origin < -1 ||
        (origin >= 0 && (unsigned)origin >= (unsigned)MAP_COLS * (unsigned)MAP_ROWS)) return -1;
#ifndef SC64_DEPOT_BOUNDED
    (void)origin;
#endif
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    if (!sc64_route_configure()) return -1;
#endif
    key = (u16)(SC64_ROUTE_DEPOT_TAG | (unsigned)depot_id);
#ifdef SC64_ZP_CAMPAIGN_ACTORS
    /* Perimeter fields share the depot pool and its topology invalidation,
     * but must not satisfy a worker's deposit lookup for the same slot. */
    if (edges) key |= SC64_ROUTE_MELEE_ID_TAG;
#endif
    if (!path_grid_valid) build_path_grid();
#ifdef SC64_DEPOT_BOUNDED
    if (origin>=0 && !SC64_GRID_GET(path_walkable,origin)) origin=-1;
#endif
#ifdef SC64_ROUTE_DECAY_FREQ
    sc64_route_age_request();
#endif
    active_slots = SC64_ROUTE_ACTIVE_SLOTS;
    for (i = 0; i < active_slots; ++i) {
#ifdef SC64_RANGE_WORK
        if (i == sc64_range_route_copy_slot) continue;
        if ((sc64_route_valid[i] == 1 || sc64_route_valid[i] == 2) &&
            sc64_route_goal[i] == key) {
#else
        if (sc64_route_valid[i] && sc64_route_goal[i] == key) {
#endif
#ifdef SC64_DEPOT_BOUNDED
            if (sc64_route_valid[i] != 1 &&
                (origin < 0 || sc64_route_get(i,origin)==SC64_ROUTE_UNREACHABLE)) {
                partial_slot=i; continue;
            }
#else
            if (sc64_route_valid[i] != 1) continue;
#endif
#ifdef SC64_ROUTE_DECAY_FREQ
            sc64_route_age_touch(i, 1);
#else
            sc64_route_age[i] = ++sc64_route_clock;
#endif
            sc64_route_hits++;
            return i;
        }
#ifdef SC64_ROUTE_DECAY_FREQ
        if (slot < 0 || !sc64_route_valid[i] ||
            (sc64_route_valid[slot] &&
             (sc64_route_age_freq(sc64_route_age[i]) < sc64_route_age_freq(sc64_route_age[slot]) ||
              (sc64_route_age_freq(sc64_route_age[i]) == sc64_route_age_freq(sc64_route_age[slot]) &&
               sc64_route_age_older(sc64_route_age[i], sc64_route_age[slot]))))) slot = i;
#else
        if (slot < 0 || !sc64_route_valid[i] ||
            (sc64_route_valid[slot] && sc64_route_age[i] < sc64_route_age[slot])) slot = i;
#endif
    }
    if (partial_slot>=0) slot=partial_slot;
    if (slot < 0) return -1;
#if defined(SC64_ROUTE_ACTIVE_STRIDE) && !defined(SC64_FACILITY_FRONTIERS)
    sc64_route_take_scratch(slot);
#endif
#ifdef SC64_RANGE_WORK
    /* A depot flood may evict a completed range snapshot. Never leave a
     * range key pointing at the newly repurposed field. */
    if (slot == sc64_range_route_snapshot_slot) {
        sc64_range_route_snapshot_slot = -1;
        memset(&sc64_range_route_snapshot_key, 0,
               sizeof(sc64_range_route_snapshot_key));
    }
#endif
#ifdef SC64_ZP_CAMPAIGN_ACTORS
    if (edges) {
        x0 = edges[0] / 16 - 1; y0 = edges[1] / 16 - 1;
        x1 = edges[2] / 16;     y1 = edges[3] / 16;
    } else
#endif
    {
        x0 = center_x >= 32 ? (center_x - 32) / 16 : 0;
        y0 = center_y >= 32 ? (center_y - 32) / 16 : 0;
        x1 = (center_x + 32) / 16; if (x1 >= MAP_COLS) x1 = MAP_COLS - 1;
        y1 = (center_y + 32) / 16; if (y1 >= MAP_ROWS) y1 = MAP_ROWS - 1;
    }
#ifdef SC64_FACILITY_FRONTIERS
    if (sc64_facility_frontiers && MAP_COLS == SC64_FACILITY_FRONTIER_SIDE &&
        MAP_ROWS == SC64_FACILITY_FRONTIER_SIDE) {
        frontier = sc64_facility_frontier(slot, partial_slot, key, center_x, center_y, x0, x1, y0, y1);
        facility_walkable = frontier->available;
    }
    sc64_route_take_scratch(slot);
    origin_byte = facility_walkable + (origin < 0 ? 0 : (unsigned)origin / 8u);
    origin_mask = origin < 0 ? 0 : 1u << ((unsigned)origin % 8u);
    if (frontier) {
        if (frontier->count) {
            if (frontier->field != sc64_route_field[slot]) {
#ifdef SC64_RANGE_WORK
                sc64_range_copy_bytes(sc64_route_field[slot], frontier->field, sc64_route_active_bytes);
#else
                memcpy(sc64_route_field[slot], frontier->field, sc64_route_active_bytes);
#endif
            }
            tail = frontier->count;
            previous_pops = frontier->discovered - tail;
            memcpy(bfs_queue, frontier->pending, (size_t)tail * sizeof(*bfs_queue));
        } else {
#ifdef SC64_RANGE_WORK
            sc64_range_copy_bytes(facility_walkable, path_walkable, sizeof(frontier->available));
#else
            memcpy(facility_walkable, path_walkable, sizeof(frontier->available));
#endif
        }
    }
#endif
#ifdef SC64_ROUTE_FACILITY_FIFO_PROBE
#ifdef SC64_ZP_CAMPAIGN_ACTORS
    int perimeter = edges != 0;
#else
    const int perimeter = 0;
#endif
    if ((MAP_COLS == SC64_DENSE_SIDE || MAP_COLS == SC64_LINEAR_COLS ||
         MAP_COLS == SC64_LINEAR_WIDE_COLS) && MAP_ROWS <= SC64_LINEAR_MAX_ROWS
#ifdef SC64_ROUTE_FACILITY_FIFO_WIDE_ONLY
        && MAP_COLS == SC64_LINEAR_WIDE_COLS && MAP_ROWS == SC64_LINEAR_MAX_ROWS
#endif
       ) {
        tail = sc64_route_fill_facility_fifo(sc64_route_field[slot], center_x, center_y,
                                            x0, x1, y0, y1, perimeter, origin, &complete);
        if (tail >= 0) goto facility_finished;
        SC64_ROUTE_FACILITY_FIFO_FALLBACK();
        tail = 0;
    }
#endif
    SC64_ROUTE_POINT_TAIL_RELEASE();
#ifdef SC64_ROUTE_WIDE_DEPOT_FULL
    if (origin < 0 && MAP_COLS == SC64_LINEAR_WIDE_COLS &&
        MAP_ROWS == SC64_LINEAR_MAX_ROWS
#ifdef SC64_ZP_CAMPAIGN_ACTORS
        && !edges
#endif
       ) {
        tail = sc64_route_fill_wide_depot(sc64_route_field[slot], center_x, center_y,
                                         x0, x1, y0, y1);
        if (tail >= 0) goto facility_finished;
        tail = 0;
    }
#endif
#ifdef SC64_ROUTE_NEW_CELL
    u8 *new_field = sc64_route_field[slot];
#endif
#ifdef SC64_FACILITY_FRONTIERS
    if (tail) goto facility_expand;
#endif
#ifdef SC64_RACES
#ifdef SC64_ROUTE_WORD_CLEAR
    sc64_route_field_clear(sc64_route_field[slot]);
#else
    memset(sc64_route_field[slot], 255,
#ifdef SC64_ROUTE_ACTIVE_STRIDE
           sc64_route_active_bytes
#else
           SC64_ROUTE_BYTES
#endif
           );
#endif
#else
    field = sc64_route_field[slot];
    memset(field, 255, MAP_CELLS * sizeof(*field));
#endif
    for (row = y0; row <= y1; ++row) for (col = x0; col <= x1; ++col) {
        int cell, px, py;
#ifdef SC64_ZP_CAMPAIGN_ACTORS
        if (edges) {
            if (col < 0 || col >= MAP_COLS || row < 0 || row >= MAP_ROWS ||
                /* Only the four sides, not diagonal corner cells. */
                ((col == x0 || col == x1) == (row == y0 || row == y1))) continue;
        }
#endif
        cell = col + row * MAP_COLS;
        if (!SC64_GRID_GET(facility_walkable, cell)) continue;
        if (
#ifdef SC64_ZP_CAMPAIGN_ACTORS
            !edges &&
#endif
            !sc64_depot_cell_point(center_x, center_y, col, row, &px, &py)) continue;
#ifdef SC64_RACES
        sc64_route_put(slot, cell, 0);
#ifdef SC64_GRID_SET
        SC64_GRID_SET(facility_walkable, cell, 0);
#endif
#else
        field[cell] = 0;
#endif
        bfs_queue[tail++] = (u16)cell;
    }
#ifdef SC64_FACILITY_FRONTIERS
facility_expand:
#endif
#ifdef SC64_ROUTE_FACILITY_64_FUSED
    if (frontier) {
#ifdef SC64_ROUTE_DENSE_FLOOD
        /* A fresh distant destination is likely to exhaust the packed
         * prefix. Keep that prefix for nearby and previously parked work. */
        int dx = (origin & 63) - (center_x >> 4);
        int dy = (origin >> 6) - (center_y >> 4);
        if (origin >= 0 && !previous_pops &&
            (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) >= 48) {
            tail = sc64_route_expand_facility_dense(new_field, facility_walkable,
                                                   (unsigned)origin, &head, tail);
        } else
#endif
        tail = sc64_route_expand_facility_64(new_field, facility_walkable,
                                            origin_byte, origin_mask, &head, tail);
        complete = head == tail;
    } else
#endif
    while (head < tail) {
#ifdef SC64_DEPOT_BOUNDED
#ifdef SC64_FACILITY_FRONTIERS
        /* The origin was walkable at entry. A seed or discovery clears
         * its bit at the same point it assigns the first direction. */
        if ((*origin_byte & origin_mask) != origin_mask) {
#else
        if (origin>=0 && sc64_route_get(slot,origin)!=SC64_ROUTE_UNREACHABLE) {
#endif
            complete=0; break;
        }
#endif
        int cell = bfs_queue[head++], next;
#ifdef SC64_RACES
        int x = sc64_cell_col(cell), y = sc64_cell_row(cell);
#else
        int x = cell % MAP_COLS, y = cell / MAP_COLS;
#endif
#ifdef SC64_RACES
#ifdef SC64_GRID_SET
/* The game supplies paired accessors. Borrow its walkable bit as visited
 * during this synchronous flood, then restore every queued cell below.
 * Read-only custom accessors retain the field-based visited test. */
#ifdef SC64_ROUTE_NEW_CELL
#define SC64_ROUTE_DEPOT_PUT(next, direction) sc64_route_put_new(new_field, (next), (direction))
#else
#define SC64_ROUTE_DEPOT_PUT(next, direction) sc64_route_put(slot, (next), (direction))
#endif
#define SC64_DEPOT_FLOOD(condition, neighbour, direction) \
        if (condition) { next = (neighbour); \
            if (SC64_GRID_GET(facility_walkable, next)) { \
                SC64_ROUTE_DEPOT_PUT(next, direction); bfs_queue[tail++] = (u16)next; \
                SC64_GRID_SET(facility_walkable, next, 0); } }
#else
#define SC64_DEPOT_FLOOD(condition, neighbour, direction) \
        if (condition) { next = (neighbour); \
            if (SC64_GRID_GET(path_walkable, next) && sc64_route_get(slot, next) == SC64_ROUTE_UNREACHABLE) { \
                sc64_route_put(slot, next, (direction)); bfs_queue[tail++] = (u16)next; } }
#endif
#else
#define SC64_DEPOT_FLOOD(condition, neighbour, direction) \
        if (condition) { next = (neighbour); \
            if (SC64_GRID_GET(path_walkable, next) && field[next] == 0xFFFF) { \
                field[next] = (u16)(((field[cell] & ~7u) + 8u) | (direction)); bfs_queue[tail++] = (u16)next; } }
#endif
        SC64_DEPOT_FLOOD(x > 0, cell - 1, 1);
        SC64_DEPOT_FLOOD(x + 1 < MAP_COLS, cell + 1, 2);
        SC64_DEPOT_FLOOD(y > 0, cell - MAP_COLS, 3);
        SC64_DEPOT_FLOOD(y + 1 < MAP_ROWS, cell + MAP_COLS, 4);
#undef SC64_DEPOT_FLOOD
#ifdef SC64_ROUTE_DEPOT_PUT
#undef SC64_ROUTE_DEPOT_PUT
#endif
    }
#ifdef SC64_FACILITY_FRONTIERS
    if (frontier) {
        sc64_facility_frontier_park(frontier, sc64_route_field[slot], key, center_x, center_y,
                                    x0, x1, y0, y1, head, tail, previous_pops + tail);
        tail += previous_pops;
    } else
#endif
#if defined(SC64_RACES) && defined(SC64_GRID_SET)
    for (i=0;i<tail;++i) SC64_GRID_SET(path_walkable,bfs_queue[i],1);
#endif
#if defined(SC64_ROUTE_FACILITY_FIFO_PROBE) || defined(SC64_ROUTE_WIDE_DEPOT_FULL)
facility_finished:
#endif
    sc64_route_goal[slot] = key;
#ifdef SC64_ROUTE_DECAY_FREQ
    sc64_route_age[slot] = sc64_route_age_pack(1u, sc64_route_clock);
#else
    sc64_route_age[slot] = ++sc64_route_clock;
#endif
    sc64_route_valid[slot] = complete ? 1 : 2;
    sc64_route_builds++;
#ifdef SC64_ROUTE_MONOTONE_DIAG_ENABLED
    sc64_route_probe_host_flood((unsigned)tail);
#endif
#ifndef SC64_FACILITY_FRONTIERS
#undef facility_walkable
#endif
    return slot;
}

static inline int sc64_route_depot_slot_for_origin(int depot_id, int center_x,
                                                   int center_y, int origin)
{
    return sc64_route_facility_slot_for_origin(depot_id, center_x, center_y, origin
#ifdef SC64_ZP_CAMPAIGN_ACTORS
                                               , 0
#endif
                                               );
}

static int __attribute__((unused)) sc64_route_depot_slot(int depot_id,int center_x,int center_y)
{
    return sc64_route_depot_slot_for_origin(depot_id,center_x,center_y,-1);
}

static int
sc64_route_depot_direction(int slot, int cell)
{
#ifdef SC64_RACES
    int d = sc64_route_get(slot, cell);
    return d == SC64_ROUTE_UNREACHABLE ? -1 : d;
#else
    u16 d = sc64_route_field[slot][cell];
    return d == 0xFFFF ? -1 : d & 7;
#endif
}

static int __attribute__((noinline, unused))
sc64_route_facility_next(int x, int y, int depot_id, int center_x, int center_y,
                         int *next_x, int *next_y
#ifdef SC64_ZP_CAMPAIGN_ACTORS
                         , const int *edges
#endif
                         )
{
    static const signed char dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
    int slot, col, row, cell, direction;
    if (!next_x || !next_y || x < 0 || y < 0 ||
        MAP_COLS <= 0 || MAP_ROWS <= 0 || x / 16 >= MAP_COLS || y / 16 >= MAP_ROWS) return 0;
    col = x / 16; row = y / 16; cell = col + row * MAP_COLS;
#ifdef SC64_ZP_CAMPAIGN_ACTORS
    if (edges) slot = sc64_route_facility_slot_for_origin(depot_id, center_x,
                                                          center_y, -1, edges);
    else
#endif
#ifdef SC64_DEPOT_BOUNDED
    slot = sc64_route_depot_slot_for_origin(depot_id,center_x,center_y,cell);
#else
    slot = sc64_route_depot_slot(depot_id, center_x, center_y);
#endif
    if (slot < 0) return 0;
    direction = sc64_route_depot_direction(slot, cell);
    if (direction < 0 && !SC64_GRID_GET(path_walkable, cell)) {
        int i, best = -1, cost = MAP_CELLS + 1;
        for (i = 0; i < 4; ++i) {
            int nx = col + dx[i], ny = row + dy[i], current, distance = 0, d;
            if (nx < 0 || ny < 0 || nx >= MAP_COLS || ny >= MAP_ROWS) continue;
            current = nx + ny * MAP_COLS;
            d = sc64_route_depot_direction(slot, current);
            while (d > 0 && d <= 4 && distance < MAP_CELLS) {
                if (d == 1) ++current; else if (d == 2) --current;
                else if (d == 3) current += MAP_COLS; else current -= MAP_COLS;
                ++distance;
                d = sc64_route_depot_direction(slot, current);
            }
            if (d == 0 && distance < cost) { cost = distance; best = i; }
        }
        if (best < 0) return 0;
        col += dx[best]; row += dy[best];
    } else if (direction < 0) return 0;
    else if (direction == 0) {
#ifdef SC64_ZP_CAMPAIGN_ACTORS
        if (edges) {
            /* A seed tile touches an edge. Close within the tile, never
             * step back into a blocked footprint to reach the center. */
            *next_x = x < edges[0] ? edges[0]-1 : x >= edges[2] ? edges[2] : x;
            *next_y = y < edges[1] ? edges[1]-1 : y >= edges[3] ? edges[3] : y;
            return 1;
        }
#endif
        return sc64_depot_cell_point(center_x, center_y, col, row, next_x, next_y);
    }
    else if (direction == 1) ++col;
    else if (direction == 2) --col;
    else if (direction == 3) ++row;
    else if (direction == 4) --row;
    else return 0;
    *next_x = col * 16 + 8; *next_y = row * 16 + 8;
    return 1;
}

static inline int __attribute__((unused))
sc64_route_depot_next(int x, int y, int depot_id, int center_x, int center_y,
                      int *next_x, int *next_y)
{
    return sc64_route_facility_next(x, y, depot_id, center_x, center_y, next_x, next_y
#ifdef SC64_ZP_CAMPAIGN_ACTORS
                                    , 0
#endif
                                    );
}

/* Group formation only needs a reachability decision, not a next step. On
 * complete imported-race fields, any walkable-rooted reverse field is an exact
 * connected-component label: membership in the same field is equivalent to
 * four-neighbour reachability. Blocked starts/targets expand to the same
 * cardinal/diagonal open-cell sets as sc64_route_next. Partial floods retain
 * the path-query implementation as their oracle; visit-grid floods restore all
 * borrowed walkability bits before exposing a complete field (valid == 1). */
#ifdef SC64_REACHABLE_FORMATION
#if defined(SC64_RACES) && defined(SC64_IMPORTED_MISSION) && \
    !defined(SC64_ROUTE_PARTIAL_FLOOD)
#define SC64_ROUTE_COMPONENT_HINTS 4
static int __attribute__((noinline))
sc64_route_cells_connected(const int *starts, int start_count,
                           const int *goals, int goal_count,
                           const int *other_goals, int other_goal_count,
                           int *hint_slots, int *hint_roots, int *hint_next,
                           int stop_if_slot_reachable)
{
    int i, j, k, reached = 0;
    if (start_count <= 0) return 0;
    if (goal_count <= 0 && other_goal_count <= 0) return 0;
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    if (!sc64_route_configure()) return -1;
#endif
    if (SC64_ROUTE_ACTIVE_SLOTS <= 0) return -1;
    if (!path_grid_valid) build_path_grid();
    for (i = 0; i < start_count; ++i) {
        int slot = -1;
        int source = starts[i];
#ifdef SC64_ROUTE_DECAY_FREQ
        sc64_route_age_request();
#endif
        if (hint_slots && hint_roots) for (j = 0; j < SC64_ROUTE_COMPONENT_HINTS; ++j) {
            int hs = hint_slots[j], hr = hint_roots[j];
            if (hs >= 0 && hs < SC64_ROUTE_ACTIVE_SLOTS &&
                sc64_route_valid[hs] == 1 && sc64_route_goal[hs] == (u16)hr &&
                hr >= 0 && hr < MAP_CELLS && SC64_GRID_GET(path_walkable, hr) &&
                SC64_ROUTE_REACHES(hs, source)) {
                slot = hs;
#ifdef SC64_ROUTE_DECAY_FREQ
                sc64_route_age_touch(hs, 1);
#else
                sc64_route_age[hs] = ++sc64_route_clock;
#endif
                sc64_route_hits++;
                break;
            }
        }
        /* Reuse a complete field rooted at any walkable point in this
         * component; field goals seeded from blocked cells are not labels. */
        for (k = 0; slot < 0 && k < SC64_ROUTE_ACTIVE_SLOTS; ++k) {
            int root;
            if (sc64_route_valid[k] != 1) continue;
            root = (int)sc64_route_goal[k];
            if (root < 0 || root >= MAP_CELLS ||
                !SC64_GRID_GET(path_walkable, root) ||
                !SC64_ROUTE_REACHES(k, source))
                continue;
            slot = k;
#ifdef SC64_ROUTE_DECAY_FREQ
            sc64_route_age_touch(k, 1);
#else
            sc64_route_age[k] = ++sc64_route_clock;
#endif
            sc64_route_hits++;
            break;
        }
        /* No cached field covers this component: build one from this open
         * source and inspect every requested destination before any further
         * allocation can evict it. */
        if (slot < 0) slot = sc64_route_slot(source);
        if (slot < 0) return -1;
        if (hint_slots && hint_roots && hint_next) {
            int h = (*hint_next)++ % SC64_ROUTE_COMPONENT_HINTS;
            hint_slots[h] = slot;
            hint_roots[h] = (int)sc64_route_goal[slot];
        }
        for (j = 0; j < goal_count; ++j)
            if (SC64_ROUTE_REACHES(slot, goals[j])) {
                reached |= 1;
                break;
            }
        if (stop_if_slot_reachable && (reached & 1)) return 0;
        for (j = 0; j < other_goal_count; ++j)
            if (SC64_ROUTE_REACHES(slot, other_goals[j])) {
                reached |= 2;
                break;
            }
        if (!stop_if_slot_reachable && reached == 3) return reached;
    }
    if (stop_if_slot_reachable) return (reached & 2) != 0;
    return reached;
}

static int __attribute__((noinline))
sc64_route_reachable_pair_with_hint(int sx, int sy,
                                    int tx1, int ty1, int tx2, int ty2,
                                    int *hint_slots, int *hint_roots, int *hint_next,
                                    int stop_if_slot_reachable)
{
    static const s8 start_dx[4] = {1, -1, 0, 0};
    static const s8 start_dy[4] = {0, 0, 1, -1};
    static const s8 goal_dx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    static const s8 goal_dy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
    int start_col, start_row, goal1_col, goal1_row, goal2_col, goal2_row, start;
    int starts[4], goals1[8], goals2[8], start_count = 0, goal1_count = 0, goal2_count = 0;
    int i, result;
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    if (!sc64_route_configure()) return -1;
#endif
    if (!path_grid_valid) build_path_grid();
    start_col = limit(sx / 16, 0, MAP_COLS - 1);
    start_row = limit(sy / 16, 0, MAP_ROWS - 1);
    goal1_col = limit(tx1 / 16, 0, MAP_COLS - 1);
    goal1_row = limit(ty1 / 16, 0, MAP_ROWS - 1);
    goal2_col = limit(tx2 / 16, 0, MAP_COLS - 1);
    goal2_row = limit(ty2 / 16, 0, MAP_ROWS - 1);
    start = start_col + start_row * MAP_COLS;
    if (SC64_GRID_GET(path_walkable, start)) starts[start_count++] = start;
    else for (i = 0; i < 4; ++i) {
        int col = start_col + start_dx[i], row = start_row + start_dy[i];
        int cell;
        if (col < 0 || row < 0 || col >= MAP_COLS || row >= MAP_ROWS) continue;
        cell = col + row * MAP_COLS;
        if (SC64_GRID_GET(path_walkable, cell)) starts[start_count++] = cell;
    }
    {
        int goal = goal1_col + goal1_row * MAP_COLS;
        if (SC64_GRID_GET(path_walkable, goal)) goals1[goal1_count++] = goal;
        else for (i = 0; i < 8; ++i) {
            int col = goal1_col + goal_dx[i], row = goal1_row + goal_dy[i];
            int cell;
            if (col < 0 || row < 0 || col >= MAP_COLS || row >= MAP_ROWS) continue;
            cell = col + row * MAP_COLS;
            if (SC64_GRID_GET(path_walkable, cell)) goals1[goal1_count++] = cell;
        }
    }
    {
        int goal = goal2_col + goal2_row * MAP_COLS;
        if (SC64_GRID_GET(path_walkable, goal)) goals2[goal2_count++] = goal;
        else for (i = 0; i < 8; ++i) {
            int col = goal2_col + goal_dx[i], row = goal2_row + goal_dy[i];
            int cell;
            if (col < 0 || row < 0 || col >= MAP_COLS || row >= MAP_ROWS) continue;
            cell = col + row * MAP_COLS;
            if (SC64_GRID_GET(path_walkable, cell)) goals2[goal2_count++] = cell;
        }
    }
    result = sc64_route_cells_connected(starts, start_count,
                                        goals1, goal1_count, goals2, goal2_count,
                                        hint_slots, hint_roots, hint_next,
                                        stop_if_slot_reachable);
    return result;
}

static int __attribute__((noinline))
sc64_route_reachable_with_hint(int sx, int sy, int tx, int ty,
                               int *hint_slots, int *hint_roots, int *hint_next)
{
    int result = sc64_route_reachable_pair_with_hint(sx, sy, tx, ty, tx, ty,
                                                     hint_slots, hint_roots, hint_next, 0);
    return result < 0 ? -1 : (result & 1) != 0;
}

static int __attribute__((noinline))
sc64_route_reachable_pair(int sx, int sy, int tx1, int ty1, int tx2, int ty2)
{
    return sc64_route_reachable_pair_with_hint(sx, sy, tx1, ty1, tx2, ty2, 0, 0, 0, 0);
}
static int __attribute__((noinline))
sc64_route_formation_fallback_with_hint(int sx, int sy,
                                        int slot_x, int slot_y, int tx, int ty,
                                        int *hint_slots, int *hint_roots, int *hint_next)
{
    return sc64_route_reachable_pair_with_hint(sx, sy, slot_x, slot_y, tx, ty,
                                               hint_slots, hint_roots, hint_next, 1);
}
static int __attribute__((noinline))
sc64_route_reachable(int sx, int sy, int tx, int ty)
{
    return sc64_route_reachable_with_hint(sx, sy, tx, ty, 0, 0, 0);
}
#else
static int __attribute__((noinline))
sc64_route_reachable_pair_with_hint(int sx, int sy,
                                    int tx1, int ty1, int tx2, int ty2,
                                    int *hint_slots, int *hint_roots, int *hint_next,
                                    int stop_if_slot_reachable)
{
    (void)sx; (void)sy; (void)tx1; (void)ty1; (void)tx2; (void)ty2;
    (void)hint_slots; (void)hint_roots; (void)hint_next;
    (void)stop_if_slot_reachable;
    return -1;
}
static int __attribute__((noinline))
sc64_route_reachable_with_hint(int sx, int sy, int tx, int ty,
                               int *hint_slots, int *hint_roots, int *hint_next)
{
    int result = sc64_route_reachable_pair_with_hint(sx, sy, tx, ty, tx, ty,
                                                     hint_slots, hint_roots, hint_next, 0);
    return result < 0 ? -1 : (result & 1) != 0;
}
static int __attribute__((noinline))
sc64_route_reachable(int sx, int sy, int tx, int ty)
{
    return sc64_route_reachable_with_hint(sx, sy, tx, ty, 0, 0, 0);
}
static int __attribute__((noinline))
sc64_route_reachable_pair(int sx, int sy, int tx1, int ty1, int tx2, int ty2)
{
    return sc64_route_reachable_pair_with_hint(sx, sy, tx1, ty1, tx2, ty2, 0, 0, 0, 0);
}
static int __attribute__((noinline))
sc64_route_formation_fallback_with_hint(int sx, int sy,
                                        int slot_x, int slot_y, int tx, int ty,
                                        int *hint_slots, int *hint_roots, int *hint_next)
{
    return sc64_route_reachable_pair_with_hint(sx, sy, slot_x, slot_y, tx, ty,
                                               hint_slots, hint_roots, hint_next, 1);
}
#endif
#endif /* SC64_REACHABLE_FORMATION */
#ifdef SC64_ROUTES_LOCAL_GRID_GET
#undef SC64_GRID_GET
#undef SC64_ROUTES_LOCAL_GRID_GET
#endif
#ifdef SC64_ROUTES_LOCAL_GRID_SET
#undef SC64_GRID_SET
#undef SC64_ROUTES_LOCAL_GRID_SET
#endif
#endif
