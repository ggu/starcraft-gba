/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A completed fixed-size direction field and small exact byte differences
 * against it. The private copies never alias live route slots. */
#if !defined(SC64_ROUTE_KEEP_FIELDS) || !defined(SC64_ROUTE_LINEAR_FLOOD_PROBE) || !defined(SC64_ROUTE_PACK3)
#error "Wide point reuse requires grid rebuild notifications and packed linear floods"
#endif
enum { SC64_MEMO_SIDE = 128, SC64_MEMO_BYTES = 6144,
       SC64_MEMO_GOALS = 8, SC64_MEMO_PACKET_BYTES = 384, SC64_MEMO_POOL_BYTES = 1536,
       SC64_MEMO_REJECT_TAGS = 16, SC64_MEMO_ROTATE_AFTER = 16, SC64_MEMO_SMALL_FILL = 384 };
typedef struct {
    u16 goal, reached, offset, count;
} Sc64WideDifference;
_Static_assert(sizeof(bfs_queue) >= SC64_MEMO_PACKET_BYTES, "wide route packet scratch");
static struct {
    _Alignas(4) u8 field[SC64_MEMO_BYTES];
    Sc64WideDifference diff[SC64_MEMO_GOALS];
    u8 packets[SC64_MEMO_POOL_BYTES];
    u16 rejected[SC64_MEMO_REJECT_TAGS];
    u16 goal, reached, write_at;
    u8 used, next, misses;
} sc64_wide_memo;

/* One borrowed point field. Logical ownership and physical storage are
 * checked again at every reuse. The wide memo owns no extra field bytes. */
static struct {
    const u8 *field;
    u16 seed, goal, reached;
    u8 slot;
} sc64_wide_last_seed;

typedef struct {
    const u8 *field;
    u16 goal, reached;
} Sc64WidePortalDonor;
static Sc64WidePortalDonor sc64_wide_portal_donors[SC64_ROUTE_SLOTS];

static void sc64_wide_memo_reset(void)
{
    sc64_wide_memo.reached = 0;
    sc64_wide_last_seed.reached = 0;
    memset(sc64_wide_portal_donors, 0, sizeof(sc64_wide_portal_donors));
}

/* Packed fields occupy normal RAM. A route slot can begin at any byte. */
static void sc64_wide_copy_field(u8 *dst, const u8 *src)
{
    typedef u32 CopyWord __attribute__((__may_alias__));
    if (((uintptr_t)dst | (uintptr_t)src) & 3u) {
        memcpy(dst, src, SC64_MEMO_BYTES);
        return;
    }
    CopyWord *out = (CopyWord *)(void *)dst;
    const CopyWord *in = (const CopyWord *)(const void *)src;
#pragma GCC unroll 4
    for (unsigned i = 0; i < SC64_MEMO_BYTES / sizeof(*in); ++i)
        out[i] = in[i];
}

#include "sc64_route_portal_local.h"
_Static_assert(SC64_ROUTE_GRID_CELLS_PER_BYTE == 8, "portal proof needs a packed walk grid");
_Static_assert(PORTAL_CAP * (sizeof(u16) + sizeof(u8)) + PORTAL_MARK_BYTES +
               SC64_MEMO_BYTES <= sizeof(bfs_queue), "portal proof overlaps retained field");

/* A completed field rooted beyond a single-cell separator has the same
 * FIFO tree outside the pocket for every seed set confined to that pocket.
 * Borrow only the nearest same-grid, completed live donor. */
static int __attribute__((noinline))
sc64_wide_try_portal(u8 *field, int goal)
{
    int donor_slot = -1, best = 9;
    const int x = goal & 127, y = goal >> 7;
    for (int i = 0; i < SC64_ROUTE_ACTIVE_SLOTS; ++i) {
        const Sc64WidePortalDonor *d = &sc64_wide_portal_donors[i];
        if (!d->reached || d->field == field || d->goal == (u16)goal ||
            sc64_route_valid[i] != 1 || sc64_route_goal[i] != d->goal ||
            sc64_route_field[i] != d->field || SC64_ROUTE_LAZY(i)) continue;
#ifdef SC64_RANGE_WORK
        if (sc64_range_route_copy_slot == i) continue;
#endif
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
        if (sc64_point_prefix_find(i)) continue;
#endif
        int dx = (d->goal & 127) - x, dy = (d->goal >> 7) - y;
        int distance = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
        if (distance >= best) continue;
        best = distance;
        donor_slot = i;
    }
    if (donor_slot < 0) return -1;
    const Sc64WidePortalDonor *d = &sc64_wide_portal_donors[donor_slot];
    u8 *seen = (u8 *)(void *)(bfs_queue + PORTAL_CAP);
    PortalQueue work = {bfs_queue, seen + PORTAL_MARK_BYTES};
    int count = portal_probe(&work, seen, path_walkable, (unsigned)goal, d->goal, d->field);
    if (!count) return -1;
    return portal_apply(field, d->field, d->reached, &work, (unsigned)count);
}

/* Zero selects the anchor. A positive result selects a delta entry. */
static int __attribute__((noinline))
sc64_wide_memo_find(int goal)
{
    if (!sc64_wide_memo.reached) return -1;
    if (sc64_wide_memo.goal == goal) return 0;
    for (unsigned i = 0; i < sc64_wide_memo.used; ++i) {
        const Sc64WideDifference *entry = &sc64_wide_memo.diff[i];
        if (entry->reached && entry->goal == goal) return (int)i + 1;
    }
    return -1;
}

static int __attribute__((noinline))
sc64_route_fill_wide_cached(u8 *field, int goal, const u8 *exact, int exact_reached)
{
    if (MAP_COLS != SC64_MEMO_SIDE || MAP_ROWS != SC64_MEMO_SIDE)
        return sc64_route_fill_linear(field, goal);
    int index = sc64_wide_memo_find(goal);
    if (index >= 0) {
        sc64_wide_copy_field(field, sc64_wide_memo.field);
        if (!index) return sc64_wide_memo.reached;
        const Sc64WideDifference *entry = &sc64_wide_memo.diff[index - 1];
        const u8 *bytes = sc64_wide_memo.packets + entry->offset;
        for (unsigned e = 0; e < entry->count;) {
            unsigned at = bytes[e] | (unsigned)bytes[e + 1] << 8;
            unsigned size = bytes[e + 2];
            e += 3;
            for (unsigned j = 0; j < size; ++j) field[at + j] = bytes[e + j];
            e += size;
        }
        return entry->reached;
    }
    int reached = exact_reached;
    if (exact) sc64_wide_copy_field(field, exact);
    else {
        reached = sc64_wide_try_portal(field, goal);
        if (reached < 0) reached = sc64_route_fill_linear(field, goal);
    }
    if (reached <= SC64_MEMO_SMALL_FILL) return reached;
    /* A large flood supplies the anchor. Rotate when repeatedly queried
     * destinations are too different for a bounded packet. */
    if (!sc64_wide_memo.reached || sc64_wide_memo.misses >= SC64_MEMO_ROTATE_AFTER) {
        sc64_wide_copy_field(sc64_wide_memo.field, field);
        sc64_wide_memo.goal = goal;
        sc64_wide_memo.reached = reached;
        sc64_wide_memo.used = sc64_wide_memo.next = sc64_wide_memo.misses = 0;
        sc64_wide_memo.write_at = 0;
        memset(sc64_wide_memo.rejected, 0, sizeof(sc64_wide_memo.rejected));
        return reached;
    }
    const unsigned key = (unsigned)goal;
    const unsigned hash = (key ^ (key >> 5) ^ (key >> 10)) & (SC64_MEMO_REJECT_TAGS - 1);
    /* An identical completed field cannot fit this anchor on a repeat
     * request. Preserve the original rejection count and replacement policy. */
    if (sc64_wide_memo.rejected[hash] == key + 1) goto reject;

    /* Write the pending entry in already-consumed flood workspace, so a
     * rejected admission preserves the existing cache and uses no stack. */
    u8 *packet = (u8 *)(void *)bfs_queue;
    unsigned size = 0, end = 0, last_header = 0;
    for (unsigned i = 0; i < SC64_MEMO_BYTES; ++i) {
        if (((i | (uintptr_t)field) & 3u) == 0) {
            typedef u32 MemoWord __attribute__((__may_alias__));
            while (i < SC64_MEMO_BYTES &&
                   *(const MemoWord *)(const void *)(field + i) ==
                   *(const MemoWord *)(const void *)(sc64_wide_memo.field + i))
                i += 4;
            if (i == SC64_MEMO_BYTES) break;
        }
        if (field[i] == sc64_wide_memo.field[i]) continue;
        if (!size || i - end > 2 || packet[last_header] + i - end + 1 > 255) {
            if (size + 4 > SC64_MEMO_PACKET_BYTES) goto reject;
            packet[size++] = (u8)i;
            packet[size++] = (u8)(i >> 8);
            last_header = size++;
            packet[last_header] = 0;
            end = i;
        }
        if (size + i - end + 1 > SC64_MEMO_PACKET_BYTES) goto reject;
        packet[last_header] += i - end + 1;
        while (end <= i) packet[size++] = field[end++];
    }
    Sc64WideDifference *entry = &sc64_wide_memo.diff[sc64_wide_memo.next];
    /* Store a complete packet contiguously. Wrapping or reusing space
     * invalidates every descriptor that still points into those bytes. */
    unsigned start = sc64_wide_memo.write_at;
    if (start + size > sizeof(sc64_wide_memo.packets)) start = 0;
    for (unsigned i = 0; i < sc64_wide_memo.used; ++i) {
        Sc64WideDifference *old = &sc64_wide_memo.diff[i];
        if (start < old->offset + old->count && old->offset < start + size)
            old->reached = 0;
    }
    entry->offset = start;
    sc64_wide_memo.write_at = start + size;
    entry->goal = goal;
    entry->reached = reached;
    entry->count = size;
    memcpy(sc64_wide_memo.packets + start, packet, size);
    if (++sc64_wide_memo.next == SC64_MEMO_GOALS) sc64_wide_memo.next = 0;
    if (sc64_wide_memo.used < SC64_MEMO_GOALS) ++sc64_wide_memo.used;
    sc64_wide_memo.misses = 0;
    return reached;
reject:
    sc64_wide_memo.rejected[hash] = (u16)(key + 1);
    ++sc64_wide_memo.misses;
    return reached;
}


/* Walkable goals seed only themselves. A blocked goal seeds its walkable
 * 3x3 neighbors in row-major order. One shared seed implies the same full
 * FIFO and the same tie order, regardless of the original goal. */
static int sc64_wide_one_seed(int goal)
{
    if (SC64_GRID_GET(path_walkable, goal)) return goal;
    const int col = goal & 127, row = goal >> 7;
    const int x0 = col > 0 ? col - 1 : col;
    const int x1 = col < 127 ? col + 1 : col;
    const int y0 = row > 0 ? row - 1 : row;
    const int y1 = row < 127 ? row + 1 : row;
    int seed = -1;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            int cell = y * 128 + x;
            if (!SC64_GRID_GET(path_walkable, cell)) continue;
            if (seed >= 0) return -1;
            seed = cell;
        }
    }
    return seed;
}

static int sc64_route_fill_wide_slot(int slot, int goal)
{
    u8 *field = sc64_route_field[slot];
    const int seed = sc64_wide_one_seed(goal);
    const int source = sc64_wide_last_seed.slot;
    const u8 *exact = 0;
    int exact_reached = 0;
    if (seed >= 0 && sc64_wide_last_seed.reached > SC64_MEMO_SMALL_FILL &&
        sc64_wide_last_seed.seed == seed && sc64_wide_last_seed.field != field) {
        int owned = source != slot && sc64_route_valid[source] == 1 &&
            !SC64_ROUTE_LAZY(source) &&
            sc64_route_goal[source] == sc64_wide_last_seed.goal &&
            sc64_route_field[source] == sc64_wide_last_seed.field
#ifdef SC64_ROUTE_POINT_PREFIX_PROBE
            && !sc64_point_prefix_find(source)
#endif
            ;
#ifdef SC64_ROUTE_POINT_TAIL_PROBE
        /* A complete victim can retain its bytes after its slot takes the
         * other backing. Borrow the parked field without swapping it. */
        owned = owned || (sc64_route_point_saved == sc64_wide_last_seed.goal &&
                        sc64_route_point_spare == sc64_wide_last_seed.field);
#endif
        if (owned) {
            exact = sc64_wide_last_seed.field;
            exact_reached = sc64_wide_last_seed.reached;
        }
    }

    int reached = sc64_route_fill_wide_cached(field, goal, exact, exact_reached);
    Sc64WidePortalDonor *d = &sc64_wide_portal_donors[slot];
    d->reached = reached > SC64_MEMO_SMALL_FILL ? (u16)reached : 0;
    d->goal = (u16)goal;
    d->field = field;
    if (seed >= 0 && reached > SC64_MEMO_SMALL_FILL) {
        sc64_wide_last_seed.field = field;
        sc64_wide_last_seed.seed = seed;
        sc64_wide_last_seed.goal = goal;
        sc64_wide_last_seed.reached = reached;
        sc64_wide_last_seed.slot = slot;
    }
    return reached;
}
