#ifndef SC64_CONTACT_H
#define SC64_CONTACT_H
#include "sc64_scarab_presence.h"

/* SC64_CONTACT_CACHE: cached collision facts and one-pass blocked steering.
 *
 * The bucket collision query repeats the same type-derived fact lookups
 * (collision radius, flight, collidable flags, burrow eligibility) for every
 * nearby candidate, and a blocked mover repeats the whole query for each of
 * its eight steering offsets. This header caches the facts of each unit
 * type in one byte, indexed by type, and evaluates all eight offsets in a
 * single pass over the bucket candidates.
 *
 * The predicate is unchanged: every candidate is accepted or rejected by the
 * same alive, loaded, burrowed, chrysalis, flight, collidable, radius and
 * "do not move closer" tests as sc64_unit_bucket_step_clear(). The facts are
 * pure functions of the unit type within a build, so a type-indexed table
 * needs no invalidation on slot reuse, morphs or loads. Anything the byte
 * cannot describe falls back to the original lookups for that actor.
 *
 * Included by the collision headers after the bucket arrays are declared. */

#if !defined(SC64_RACES)
#error "SC64_CONTACT_CACHE requires the race collision predicate"
#endif
#if defined(SC64_COLLISION_CLASS_CACHE) || defined(SC64_COLLISION_STEER_LIST)
#error "SC64_CONTACT_CACHE supersedes the collision class cache and steering list"
#endif

#define SC64_CONTACT_RADIUS_MASK 0x1fu
#define SC64_CONTACT_IGNORE 0x1fu /* chrysalis or non-collidable candidate */
#define SC64_CONTACT_BURROWABLE 0x20u
#define SC64_CONTACT_FLYING 0x40u
#define SC64_CONTACT_VALID 0x80u

#ifdef SC64_CONTACT_MASK_TABLE
#if !defined(SC64_CONTACT_CACHE) || !defined(SC64_ZP_CAMPAIGN_ACTORS)
#error "SC64_CONTACT_MASK_TABLE requires CONTACT_CACHE and Z/P actor facts"
#endif
#include "sc64_contact_mask_table_generated.h"
_Static_assert(sizeof(sc64_contact_mask_table_data) ==
               14u * 15u * 65u * 65u, "contact mask table dimensions changed");
#endif

#define SC64_CONTACT_TYPES 256
static u8 sc64_contact_class[SC64_CONTACT_TYPES];

/* Placement: SC64_CONTACT_STEER_ROM keeps the one-pass steering mask in ROM
 * and SC64_CONTACT_STOCK_ROM keeps the stock step out of line in ROM. Both
 * are size choices only; the answers do not depend on them. The late Terran
 * profile has no IWRAM left for the steering pass, so it always keeps it in
 * ROM, where it still replaces eight full queries with one. The Z6 and P6
 * canonical products select both ROM placements in the Makefile. */
#if defined(SC64_T5_RUNTIME) && !defined(GBA_HOST) && !defined(SC64_CONTACT_STEER_ROM)
#define SC64_CONTACT_STEER_ROM 1
#endif

/* The fast-memory kernel and the optional ROM trial share the proven bound. */
#if defined(SC64_CONTACT_EARLY_AXIS_IWRAM_PROBE) && \
    !defined(SC64_CONTACT_STEER_ROM) && !defined(SC64_CONTACT_EARLY_AXIS_PROBE)
#define SC64_CONTACT_EARLY_AXIS_PROBE 1
#endif
#if defined(SC64_CONTACT_EARLY_AXIS_ROM_PROBE) && \
    defined(SC64_CONTACT_STEER_ROM) && defined(SC64_CONTACT_COINCIDENT_PROBE) && \
    (defined(SC64_LATE_TERRAN_STORAGE) || defined(SC64_ZP_CAMPAIGN_STORAGE)) && \
    !defined(__OPTIMIZE_SIZE__) && !defined(SC64_CONTACT_EARLY_AXIS_PROBE)
#define SC64_CONTACT_EARLY_AXIS_PROBE 1
#endif
#if defined(SC64_CONTACT_EARLY_DIRECT) && \
    (defined(SC64_LATE_TERRAN_STORAGE) || defined(SC64_ZP_CAMPAIGN_STORAGE))
#define SC64_CONTACT_EARLY_DIRECT_ENABLED 1
#endif

static int GBA_HOT unit_step_clear(const Unit *q, int nx, int ny);
static int sc64_unit_bucket_step_clear_reference(const Unit *q, int nx, int ny, int strict);

#ifdef SC64_P6_COMBAT_ENABLED
static int race_p6_active(void);
static int (race_p6_combat_unit_burrowed)(int slot);
#endif

/* Type-derived facts only; raw_type-specific burrow eligibility is resolved
 * per candidate from the unit record. Returns 0 when the byte cannot
 * describe the type exactly, which makes the caller use the reference path. */
static u8 __attribute__((noinline))
sc64_contact_class_compute(int type)
{
    unsigned radius = 6, flags = 0;
    int flying, collidable = 1, ignore;
    if (type < 0 || type > 255) return 0;
    flying = sc64_race_unit_flying(type) != 0;
#if defined(SC64_T4_RUNTIME) || defined(SC64_ZP_CAMPAIGN_ACTORS)
    {
        unsigned actor = sc64_game_unit_actor_flags(type);
        collidable = !actor || (actor & SC64_GAME_ACTOR_COLLIDABLE) != 0;
    }
#endif
#if defined(SC64_ZP_CAMPAIGN_ACTORS) || defined(SC64_EGG_COLLISION_RADIUS) || defined(SC64_GUARDIAN_DISTINCT_STAGE)
    {
        int r = sc64_game_unit_collision_radius(type);
        if (r < 0 || r >= (int)SC64_CONTACT_IGNORE) return 0;
        radius = (unsigned)r;
    }
#endif
    ignore = type == U_CHRYSALIS || !collidable;
#ifdef SC64_P6_COMBAT_ENABLED
    {
        int raw = sc64_race_raw_unit(type);
        if (raw == 37 || raw == 38 || raw == SC64_P6_RAW_INFESTED_TERRAN)
            flags |= SC64_CONTACT_BURROWABLE;
    }
#endif
    if (flying) flags |= SC64_CONTACT_FLYING;
    return (u8)(SC64_CONTACT_VALID | flags |
                (ignore ? SC64_CONTACT_IGNORE : radius));
}

/* Returns 0 (no VALID bit) for undescribable types, which are never cached. */
static inline __attribute__((always_inline)) u8
sc64_contact_class_for(int type)
{
    u8 c;
    if ((unsigned)type >= SC64_CONTACT_TYPES) return 0;
    c = sc64_contact_class[type];
    if (c & SC64_CONTACT_VALID) return c;
    c = sc64_contact_class_compute(type);
    sc64_contact_class[type] = c;
    return c;
}

/* Exactly race_p6_combat_unit_burrowed(i) for an alive candidate: the raw
 * identity comes from the record when one is pinned, else from its type. */
static inline __attribute__((always_inline)) int
sc64_contact_burrowed(const Unit *c, u8 cc, int p6)
{
#ifdef SC64_P6_COMBAT_ENABLED
    int raw;
    if (!p6) return 0;
    raw = c->raw_type;
    if (raw >= 0) {
        if (raw != 37 && raw != 38 && raw != SC64_P6_RAW_INFESTED_TERRAN) return 0;
    } else if (!(cc & SC64_CONTACT_BURROWABLE)) return 0;
    return (c->flags & 2u) != 0;
#else
    (void)c; (void)cc; (void)p6;
    return 0;
#endif
}

static inline __attribute__((always_inline)) int
sc64_contact_p6_active(void)
{
#ifdef SC64_P6_COMBAT_ENABLED
    return race_p6_active();
#else
    return 0;
#endif
}

/* Reference per-candidate predicate with the original fact lookups, used
 * when a candidate's facts cannot be cached. Returns 1 when it blocks. */
static int __attribute__((noinline))
sc64_contact_candidate_reference(const Unit *q, int i, int nx, int ny,
                                 int mover_radius, int mover_flying, int strict)
{
    const Unit *c = &u[i];
    int radius = 6, dx, dy, ox, oy;
    (void)mover_radius;
    if (SC64_SCARAB_NONCOLLIDING_IN_CHAIN(c)) return 0;
#ifdef SC64_P6_COMBAT_ENABLED
    if (race_p6_combat_unit_burrowed(i)) return 0;
#endif
#if defined(SC64_ZP_CAMPAIGN_ACTORS) || defined(SC64_EGG_COLLISION_RADIUS) || defined(SC64_GUARDIAN_DISTINCT_STAGE)
    {
        int candidate_radius = sc64_game_unit_collision_radius(c->type);
        radius = mover_radius > candidate_radius ? mover_radius : candidate_radius;
    }
#endif
    if (c->type == U_CHRYSALIS || (sc64_race_unit_flying(c->type) != 0) != mover_flying)
        return 0;
#if defined(SC64_T4_RUNTIME) || defined(SC64_ZP_CAMPAIGN_ACTORS)
    {
        unsigned candidate_flags = sc64_game_unit_actor_flags(c->type);
        if (candidate_flags && !(candidate_flags & SC64_GAME_ACTOR_COLLIDABLE)) return 0;
    }
#endif
    dx = c->x - nx; dy = c->y - ny;
    if (dx <= -radius || dx >= radius || dy <= -radius || dy >= radius) return 0;
    dx *= dx; dy *= dy;
    if (dx + dy >= radius * radius) return 0;
    ox = c->x - q->x; oy = c->y - q->y;
    return strict || dx + dy <= ox * ox + oy * oy;
}

/* Mover facts shared by the step query and the steering mask. Returns 0
 * when the caller must use the reference query (undescribable mover type),
 * 1 when the mover collides with nothing (non-collidable actor), and 2 for
 * an ordinary collidable mover. */
static inline __attribute__((always_inline)) int
sc64_contact_mover(const Unit *q, int *radius, int *flying)
{
    if (SC64_SCARAB_NONCOLLIDING_MOVER(q)) return 1;
    u8 mc = sc64_contact_class_for(q->type);
    if (!(mc & SC64_CONTACT_VALID) || q->type == U_CHRYSALIS) return 0;
    *radius = (int)(mc & SC64_CONTACT_RADIUS_MASK);
    *flying = (mc & SC64_CONTACT_FLYING) != 0;
    return *radius == (int)SC64_CONTACT_IGNORE ? 1 : 2;
}

/* Cells that can hold a candidate strictly inside the largest radius pair:
 * authored Z/P facts bound ground radii at 10 and flying radii at 19; the
 * plain race predicate uses radius 6. */
#ifdef SC64_ZP_CAMPAIGN_ACTORS
#define SC64_CONTACT_REACH(flying) ((flying) ? 18 : 9)
#elif defined(SC64_GUARDIAN_DISTINCT_STAGE)
#define SC64_CONTACT_REACH(flying) 10 /* staged Guardian radius 11 */
#elif defined(SC64_EGG_COLLISION_RADIUS)
#define SC64_CONTACT_REACH(flying) 7 /* raw36 radius 8, strict inequality */
#else
#define SC64_CONTACT_REACH(flying) 5
#endif

#if defined(SC64_CONTACT_EARLY_AXIS_PROBE) && \
    (!defined(SC64_CONTACT_COINCIDENT_PROBE) || \
     (!defined(SC64_LATE_TERRAN_STORAGE) && !defined(SC64_ZP_CAMPAIGN_STORAGE)))
#error "early contact axis rejection requires packed actor coordinates"
#endif
#if defined(SC64_CONTACT_EARLY_AXIS_PROBE) || defined(SC64_CONTACT_EARLY_DIRECT_ENABLED)
_Static_assert(sizeof(((Unit *)0)->type) == 1, "contact reach proof covers byte actor types");
enum { SC64_CONTACT_REACH_CHECKED = 4 };
static u8 sc64_contact_reach_layers;

/* The normal scan includes whole edge buckets. Reject individual pixels
 * outside its envelope only after proving that the layer's search reach
 * covers all collidable types, including the scalar fallback. */
static unsigned __attribute__((noinline))
sc64_contact_check_reach_layers(void)
{
    unsigned layers = 3;
#if defined(SC64_ZP_CAMPAIGN_ACTORS) || defined(SC64_EGG_COLLISION_RADIUS) || defined(SC64_GUARDIAN_DISTINCT_STAGE)
    for (int type = -128; type < SC64_CONTACT_TYPES; ++type) {
        if (type == U_CHRYSALIS) continue;
#if defined(SC64_T4_RUNTIME) || defined(SC64_ZP_CAMPAIGN_ACTORS)
        unsigned facts = sc64_game_unit_actor_flags(type);
        if (facts && !(facts & SC64_GAME_ACTOR_COLLIDABLE)) continue;
#endif
        int flying = sc64_race_unit_flying(type) != 0;
        if (sc64_game_unit_collision_radius(type) > SC64_CONTACT_REACH(flying) + 1)
            layers &= ~(1u << flying);
    }
#endif
    sc64_contact_reach_layers = (u8)(layers | SC64_CONTACT_REACH_CHECKED);
    return sc64_contact_reach_layers;
}
#endif

/* Same answer as the reference bucket query for an unloaded alive mover
 * whose worker/immovable early returns the caller has already applied. */
static inline __attribute__((always_inline)) int
sc64_contact_step_clear(const Unit *q, int nx, int ny, int strict)
{
    int mover_radius, mover_flying, mover_slot = (int)(q - u), p6, reach;
    int minx, maxx, miny, maxy, row, col;
    int mover = sc64_contact_mover(q, &mover_radius, &mover_flying);
    if (mover == 1) return 1;
    if (mover == 0) return sc64_unit_bucket_step_clear_reference(q, nx, ny, strict);
    p6 = sc64_contact_p6_active();
    reach = SC64_CONTACT_REACH(mover_flying);
#ifdef SC64_CONTACT_EARLY_DIRECT_ENABLED
    unsigned layers = sc64_contact_reach_layers;
    if (!layers) layers = sc64_contact_check_reach_layers();
    unsigned axis_span = (layers & (1u << mover_flying)) && mover_radius <= reach + 1
        ? 2u * (unsigned)reach : ~0u;
#endif
    minx = (nx - reach) >> 4; maxx = (nx + reach) >> 4;
    miny = (ny - reach) >> 4; maxy = (ny + reach) >> 4;
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= MAP_COLS) maxx = MAP_COLS - 1;
    if (maxy >= MAP_ROWS) maxy = MAP_ROWS - 1;
    for (row = miny; row <= maxy; ++row)
        for (col = minx; col <= maxx; ++col) {
            int i;
            for (i = sc64_unit_bucket_head[col + row * MAP_COLS]; i != 0xff;
                 i = sc64_unit_bucket_next[i]) {
                const Unit *c = &u[i];
                u8 cc;
                int radius, dx, dy, ox, oy;
#ifdef SC64_CONTACT_EARLY_DIRECT_ENABLED
                if (i == mover_slot) continue;
                dx = c->x - nx; dy = c->y - ny;
                if ((unsigned)dx + (unsigned)reach > axis_span ||
                    (unsigned)dy + (unsigned)reach > axis_span) continue;
                if (!c->alive || (SC64_TRANSPORT_LOADED(c) || SC64_SCARAB_NONCOLLIDING_IN_CHAIN(c))) continue;
#else
                if (i == mover_slot || !c->alive || (SC64_TRANSPORT_LOADED(c) || SC64_SCARAB_NONCOLLIDING_IN_CHAIN(c))) continue;
#endif
                cc = sc64_contact_class_for(c->type);
                if (!(cc & SC64_CONTACT_VALID)) {
                    if (sc64_contact_candidate_reference(q, i, nx, ny, mover_radius,
                                                         mover_flying, strict))
                        return 0;
                    continue;
                }
                radius = (int)(cc & SC64_CONTACT_RADIUS_MASK);
                if (radius == (int)SC64_CONTACT_IGNORE) continue;
                if (((cc & SC64_CONTACT_FLYING) != 0) != mover_flying) continue;
                if (sc64_contact_burrowed(c, cc, p6)) continue;
                if (radius < mover_radius) radius = mover_radius;
#ifndef SC64_CONTACT_EARLY_DIRECT_ENABLED
                dx = c->x - nx; dy = c->y - ny;
#endif
                if (dx <= -radius || dx >= radius || dy <= -radius || dy >= radius) continue;
                dx *= dx; dy *= dy;
                if (dx + dy >= radius * radius) continue;
                ox = c->x - q->x; oy = c->y - q->y;
                if (strict || dx + dy <= ox * ox + oy * oy) return 0;
            }
        }
    return 1;
}

static const s8 sc64_contact_dx[8] = {1,1,0,-1,-1,-1,0,1};
static const s8 sc64_contact_dy[8] = {0,1,1,1,0,-1,-1,-1};

/* Offsets that leave the world are blocked before any candidate is read. */
static unsigned __attribute__((noinline))
sc64_contact_bounds_mask(const Unit *q, int speed)
{
    unsigned x = (unsigned)q->x, y = (unsigned)q->y;
    unsigned step = (unsigned)speed;
    unsigned width = (unsigned)WORLD_W, height = (unsigned)WORLD_H;
    unsigned mask = 0;

    /* Each axis has three endpoints shared by the directions above.
     * An unsigned range check excludes negative endpoints as well. */
    if (x + step >= width) mask |= 0x83u;
    if (x >= width)        mask |= 0x44u;
    if (x - step >= width) mask |= 0x38u;
    if (y + step >= height) mask |= 0x0eu;
    if (y >= height)        mask |= 0x11u;
    if (y - step >= height) mask |= 0xe0u;
    return mask;
}

/* Cold mask setup: early returns, mover facts and the reference fallback.
 * Returns 1 when *mask is final, 0 when the hot candidate pass must run. */
static int __attribute__((noinline))
sc64_contact_mask_prepare(const Unit *q, int speed, unsigned *mask,
                          int *mover_radius, int *mover_flying)
{
    int k, mover;
    *mask = sc64_contact_bounds_mask(q, speed);
    if (IS_WORKER(q->type) && (q->order == ORDER_MINE || q->order == ORDER_GAS)) return 1;
#if defined(SC64_T4_RUNTIME) || defined(SC64_ZP_CAMPAIGN_ACTORS)
    if (sc64_game_unit_actor_flags(q->type) &&
        !(sc64_game_unit_actor_flags(q->type) & SC64_GAME_ACTOR_MOVABLE)) return 1;
#endif
    mover = sc64_unit_bucket_active ? sc64_contact_mover(q, mover_radius, mover_flying) : 0;
    if (mover == 2) return 0;
    if (mover == 0) {
        /* Inactive index or undescribable mover: the unchanged query decides. */
        for (k = 0; k < 8; ++k)
            if (!(*mask & (1u << k)) &&
                !unit_step_clear(q, q->x + sc64_contact_dx[k] * speed,
                                 q->y + sc64_contact_dy[k] * speed))
                *mask |= 1u << k;
    }
    return 1;
}

/* Reference predicate for one undescribable candidate over all offsets. */
static unsigned __attribute__((noinline))
sc64_contact_mask_reference(const Unit *q, int i, int speed, unsigned mask,
                            int mover_radius, int mover_flying)
{
    int k;
    for (k = 0; k < 8; ++k)
        if (!(mask & (1u << k)) &&
            sc64_contact_candidate_reference(
                q, i, q->x + sc64_contact_dx[k] * speed,
                q->y + sc64_contact_dy[k] * speed, mover_radius, mover_flying, 0))
            mask |= 1u << k;
    return mask;
}

/* Bit k is set when unit_step_clear(q, q->x + dx[k]*speed, q->y + dy[k]*speed)
 * would return 0. One pass over the union of the eight candidate windows
 * replaces eight queries; the any-blocker predicate makes order irrelevant. */
#ifdef SC64_CONTACT_MASK_TABLE
static unsigned
sc64_contact_mask_math_reference(unsigned mask, int radius, int speed,
                                 int ox, int oy)
{
    unsigned pending = ~mask & 0xffu;
    int od2 = ox * ox + oy * oy;
    int k;
    for (k = 0; pending; ++k, pending >>= 1) {
        int dx, dy, d2;
        if (!(pending & 1u)) continue;
        dx = ox - sc64_contact_dx[k] * speed;
        dy = oy - sc64_contact_dy[k] * speed;
        if (dx <= -radius || dx >= radius || dy <= -radius || dy >= radius) continue;
        d2 = dx * dx + dy * dy;
        if (d2 < radius * radius && d2 <= od2) mask |= 1u << k;
    }
    return mask;
}

static inline int
sc64_contact_mask_table_domain(int radius, int speed, int ox, int oy)
{
    return radius >= 6 && radius <= 19 && speed >= 0 && speed <= 14 &&
           ox >= -32 && ox <= 32 && oy >= -32 && oy <= 32;
}

static inline u8
sc64_contact_mask_table_lookup(int radius, int speed, int ox, int oy)
{
    unsigned ri = (unsigned)(radius - 6);
    unsigned oi = (unsigned)(oy + 32);
    unsigned xi = (unsigned)(ox + 32);
    unsigned index = (((ri * 15u + (unsigned)speed) * 65u + oi) * 65u + xi);
    return sc64_contact_mask_table_data[index];
}

static inline unsigned
sc64_contact_mask_apply_geometry(unsigned mask, int radius, int speed,
                                 int ox, int oy)
{
    if (sc64_contact_mask_table_domain(radius, speed, ox, oy))
        return mask | sc64_contact_mask_table_lookup(radius, speed, ox, oy);
    return sc64_contact_mask_math_reference(mask, radius, speed, ox, oy);
}
#endif

#ifdef SC64_CONTACT_MEMO_ENABLED
#if !defined(SC64_CONTACT_CACHE)
#error "contact memo requires the contact-mask implementation"
#endif
#define SC64_CONTACT_MEMO_INVALIDATE() sc64_contact_memo_invalidate()
typedef struct {
    s16 x, y, raw_type;
    u8 type, order, speed, p6, mask, valid;
#ifdef SC64_CONTACT_LOCAL_MEMO_PROBE
    u16 first_cell, last_cell;
#endif
} Sc64ContactMemoEntry;
_Static_assert(sizeof(Sc64ContactMemoEntry) <= 16, "contact memo entry exceeds bound");
static Sc64ContactMemoEntry sc64_contact_memo_entries[4];
static u8 sc64_contact_memo_count;
#ifdef SC64_CONTACT_MEMO_ORACLE
static u32 sc64_contact_memo_generation;
#endif

static void __attribute__((noinline))
sc64_contact_memo_invalidate(void)
{
    sc64_contact_memo_count = 0;
#ifdef SC64_CONTACT_MEMO_ORACLE
    ++sc64_contact_memo_generation;
#endif
}

#ifdef SC64_CONTACT_LOCAL_MEMO_PROBE
/* Movement can affect an earlier query only if a bucket the scan can
 * read contains the actor before or after. Whole rows conservatively
 * include every consulted column. Other transitions still clear all. */
static void __attribute__((noinline))
sc64_contact_memo_move_cells(unsigned from, unsigned to)
{
#ifdef SC64_CONTACT_MEMO_ORACLE
    ++sc64_contact_memo_generation;
#endif
    unsigned kept = 0;
    for (unsigned i = 0; i < sc64_contact_memo_count; ++i) {
        const Sc64ContactMemoEntry *e = &sc64_contact_memo_entries[i];
        unsigned first = e->first_cell, span = e->last_cell - first;
        if (from - first <= span || to - first <= span) continue;
        if (kept != i) sc64_contact_memo_entries[kept] = *e;
        ++kept;
    }
    sc64_contact_memo_count = (u8)kept;
}
#endif

static int __attribute__((noinline))
sc64_contact_memo_key_equal(const Sc64ContactMemoEntry *e, const Unit *q,
                            int speed, int p6)
{
    return e->valid && e->x == q->x && e->y == q->y &&
           e->type == q->type && e->raw_type == q->raw_type &&
           e->order == q->order && e->speed == speed && e->p6 == p6;
}

static int __attribute__((noinline))
sc64_contact_memo_lookup(const Unit *q, int speed, int p6, unsigned *mask)
{
    unsigned i, j;
    for (i = 0; i < sc64_contact_memo_count; ++i)
        if (sc64_contact_memo_key_equal(&sc64_contact_memo_entries[i], q, speed, p6))
            break;
    if (i == sc64_contact_memo_count) return 0;
    {
        Sc64ContactMemoEntry hit = sc64_contact_memo_entries[i];
        for (j = i; j; --j) sc64_contact_memo_entries[j] = sc64_contact_memo_entries[j - 1u];
        sc64_contact_memo_entries[0] = hit;
    }
    *mask = sc64_contact_memo_entries[0].mask;
    return 1;
}

static void __attribute__((noinline))
sc64_contact_memo_remember(const Unit *q, int speed, int p6, unsigned mask)
{
    unsigned i, j;
    for (i = 0; i < sc64_contact_memo_count; ++i)
        if (sc64_contact_memo_key_equal(&sc64_contact_memo_entries[i], q, speed, p6))
            break;
    if (i < sc64_contact_memo_count) {
        for (j = i; j; --j) sc64_contact_memo_entries[j] = sc64_contact_memo_entries[j - 1u];
    } else {
        if (sc64_contact_memo_count < 4u) ++sc64_contact_memo_count;
        for (j = sc64_contact_memo_count - 1u; j; --j)
            sc64_contact_memo_entries[j] = sc64_contact_memo_entries[j - 1u];
    }
    sc64_contact_memo_entries[0].x = (s16)q->x;
    sc64_contact_memo_entries[0].y = (s16)q->y;
    sc64_contact_memo_entries[0].raw_type = (s16)q->raw_type;
    sc64_contact_memo_entries[0].type = (u8)q->type;
    sc64_contact_memo_entries[0].order = (u8)q->order;
    sc64_contact_memo_entries[0].speed = (u8)speed;
    sc64_contact_memo_entries[0].p6 = (u8)p6;
    sc64_contact_memo_entries[0].mask = (u8)mask;
    sc64_contact_memo_entries[0].valid = 1;
#ifdef SC64_CONTACT_LOCAL_MEMO_PROBE
    /* Use the broadest reach across both layers without another fact
     * lookup; the first and last rows are clamped to the current map. */
    int pad = SC64_CONTACT_REACH(1) + speed;
    int first = (q->y - pad) >> 4, last = (q->y + pad) >> 4;
    int rows = MAP_ROWS, cols = MAP_COLS;
    sc64_contact_memo_entries[0].first_cell = (u16)((first < 0 ? 0 : first) * cols);
    sc64_contact_memo_entries[0].last_cell = (u16)((last + 1 > rows ? rows : last + 1) * cols - 1);
#endif
}

#ifdef SC64_CONTACT_MEMO_ORACLE
#include <assert.h>
#include <stdio.h>
typedef struct { s16 x, y, type, raw_type; u16 flags; u8 present; } Sc64ContactMemoActorSnapshot;
typedef struct {
    u8 p6, buckets_active;
    Sc64ContactMemoActorSnapshot actors[MAX_UNITS];
} Sc64ContactMemoWorldSnapshot;
static Sc64ContactMemoWorldSnapshot sc64_contact_memo_last_world;
static u32 sc64_contact_memo_last_generation;
static u8 sc64_contact_memo_have_last_world, sc64_contact_memo_failed;
static u32 sc64_contact_memo_window;
static u32 sc64_contact_memo_counts[3][5];
static void __attribute__((noinline))
sc64_contact_memo_oracle_observe(void)
{
    Sc64ContactMemoWorldSnapshot world;
    unsigned i;
    memset(&world, 0, sizeof(world));
    world.p6 = (u8)!!sc64_contact_p6_active();
    world.buckets_active = (u8)!!sc64_unit_bucket_active;
    for (i = 0; i < MAX_UNITS; ++i) {
        const Unit *c = &u[i];
        Sc64ContactMemoActorSnapshot *a = &world.actors[i];
        if (!c->alive || (SC64_TRANSPORT_LOADED(c) || SC64_SCARAB_NONCOLLIDING(c))) continue;
                a->present = 1; a->x = (s16)c->x; a->y = (s16)c->y;
                a->type = (s16)c->type; a->raw_type = (s16)c->raw_type;
                a->flags = (u16)c->flags;
    }
    if (sc64_contact_memo_have_last_world &&
        memcmp(&world, &sc64_contact_memo_last_world, sizeof(world)) != 0 &&
        sc64_contact_memo_generation == sc64_contact_memo_last_generation) {
        ++sc64_contact_memo_counts[sc64_contact_memo_window][4];
        sc64_contact_memo_failed = 1;
        fprintf(stderr, "CONTACT_MEMO_UNHOOKED window=%u generation=%lu\n",
                (unsigned)sc64_contact_memo_window,
                (unsigned long)sc64_contact_memo_generation);
    }
    sc64_contact_memo_last_world = world;
    sc64_contact_memo_last_generation = sc64_contact_memo_generation;
    sc64_contact_memo_have_last_world = 1;
}
static void sc64_contact_memo_set_window(unsigned w)
{ sc64_contact_memo_window = w < 3u ? w : 2u; }
static void sc64_contact_memo_report(unsigned w)
{
    if (w >= 3u) return;
    fprintf(stderr, "CONTACT_MEMO window=%u calls=%lu eligible=%lu hits=%lu misses=%lu unhooked=%lu\n",
        w, (unsigned long)sc64_contact_memo_counts[w][0],
        (unsigned long)sc64_contact_memo_counts[w][1],
        (unsigned long)sc64_contact_memo_counts[w][2],
        (unsigned long)sc64_contact_memo_counts[w][3],
        (unsigned long)sc64_contact_memo_counts[w][4]);
}
static int sc64_contact_memo_oracle_passed(void)
{ return !sc64_contact_memo_failed; }
#define SC64_CONTACT_MEMO_ORACLE_CALL() do { \
    sc64_contact_memo_oracle_observe(); \
    ++sc64_contact_memo_counts[sc64_contact_memo_window][0]; \
} while (0)
#else
#define SC64_CONTACT_MEMO_ORACLE_CALL() ((void)0)
#endif

static int __attribute__((noinline))
sc64_contact_memo_eligible(const Unit *q, int speed)
{
    int radius, flying;
    if (!q || speed <= 0 || speed > 255 || !sc64_unit_bucket_active ||
        q->x < 0 || q->x >= WORLD_W || q->y < 0 || q->y >= WORLD_H ||
        q->raw_type < -32768 || q->raw_type > 32767 ||
        q->order < 0 || q->order > 255) return 0;
#ifdef SC64_CONTACT_LOCAL_MEMO_PROBE
    if ((unsigned)MAP_COLS * (unsigned)MAP_ROWS >= 0xffffu) return 0;
#endif
    if (IS_WORKER(q->type) && (q->order == ORDER_MINE || q->order == ORDER_GAS)) return 0;
#if defined(SC64_T4_RUNTIME) || defined(SC64_ZP_CAMPAIGN_ACTORS)
    { unsigned flags = sc64_game_unit_actor_flags(q->type);
      if (flags && !(flags & SC64_GAME_ACTOR_MOVABLE)) return 0; }
#endif
    return sc64_contact_mover(q, &radius, &flying) == 2;
}

static unsigned __attribute__((noinline))
sc64_contact_blocked_mask_uncached(const Unit *q, int speed);
static unsigned __attribute__((noinline))
sc64_contact_blocked_mask_memo(const Unit *q, int speed)
{
    unsigned mask;
    int eligible = sc64_contact_memo_eligible(q, speed);
    int p6 = !!sc64_contact_p6_active();
#ifdef SC64_CONTACT_MEMO_ORACLE
    SC64_CONTACT_MEMO_ORACLE_CALL();
#endif
    if (eligible) {
#ifdef SC64_CONTACT_MEMO_ORACLE
        ++sc64_contact_memo_counts[sc64_contact_memo_window][1];
#endif
        if (sc64_contact_memo_lookup(q, speed, p6, &mask)) {
#ifdef SC64_CONTACT_MEMO_ORACLE
            unsigned oracle = sc64_contact_blocked_mask_uncached(q, speed);
            ++sc64_contact_memo_counts[sc64_contact_memo_window][2];
            assert(mask == oracle);
#endif
            return mask;
        }
#ifdef SC64_CONTACT_MEMO_ORACLE
        ++sc64_contact_memo_counts[sc64_contact_memo_window][3];
#endif
    }
    mask = sc64_contact_blocked_mask_uncached(q, speed);
    if (eligible) sc64_contact_memo_remember(q, speed, p6, mask);
    return mask;
}
#endif

static unsigned
#if defined(SC64_CONTACT_STEER_ARM_IWRAM) && defined(SC64_CONTACT_STEER_ROM) && \
    !defined(GBA_HOST) && defined(__GNUC__) && !defined(__clang__) && defined(__arm__)
/* The guarded hot link puts this function in IWRAM, where ARM mode reduces
 * register spills in the contact scan. Keep the ordinary profile otherwise. */
__attribute__((noinline, target("arm"), optimize("Os")))
#elif defined(SC64_CONTACT_STEER_ROM)
__attribute__((noinline))
#else
GBA_HOT
#endif
sc64_contact_blocked_mask_uncached(const Unit *q, int speed)
{
    unsigned mask;
    int mover_radius, mover_flying, mover_slot = (int)(q - u), p6;
    int minx, maxx, miny, maxy, row, col, reach;
#if defined(SC64_CONTACT_COINCIDENT_PROBE) && (defined(SC64_LATE_TERRAN_STORAGE) || defined(SC64_ZP_CAMPAIGN_STORAGE))
    _Static_assert(__builtin_offsetof(Unit, y) == __builtin_offsetof(Unit, x) + 2 &&
                   (__builtin_offsetof(Unit, x) & 3u) == 0 && (_Alignof(Unit) & 3u) == 0,
                   "contact coordinate pair must be adjacent and word aligned");
    u32 origin;
    __builtin_memcpy(&origin, __builtin_assume_aligned(&q->x, 4), 4);
    int can_skip_coincident = speed > 0 && speed <= 255;
#endif
    if (sc64_contact_mask_prepare(q, speed, &mask, &mover_radius, &mover_flying))
        return mask;
    p6 = sc64_contact_p6_active();
    reach = SC64_CONTACT_REACH(mover_flying) + speed;
#ifdef SC64_CONTACT_EARLY_AXIS_PROBE
    /* An all-ones span disables the test on an unproven layer or speed. */
    unsigned axis_span = ~0u;
    if (can_skip_coincident && mover_radius <= SC64_CONTACT_REACH(mover_flying) + 1) {
        unsigned layers = sc64_contact_reach_layers;
        if (!layers) layers = sc64_contact_check_reach_layers();
        if (layers & (1u << mover_flying)) axis_span = 2u * (unsigned)reach;
    }
#endif
    minx = (q->x - reach) >> 4; maxx = (q->x + reach) >> 4;
    miny = (q->y - reach) >> 4; maxy = (q->y + reach) >> 4;
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= MAP_COLS) maxx = MAP_COLS - 1;
    if (maxy >= MAP_ROWS) maxy = MAP_ROWS - 1;
    for (row = miny; row <= maxy; ++row)
        for (col = minx; col <= maxx; ++col) {
            int i;
            for (i = sc64_unit_bucket_head[col + row * MAP_COLS]; i != 0xff;
                 i = sc64_unit_bucket_next[i]) {
                const Unit *c = &u[i];
                u8 cc;
                int radius, ox, oy, limit_axis;
                if (i == mover_slot) continue;
#if defined(SC64_CONTACT_COINCIDENT_PROBE) && (defined(SC64_LATE_TERRAN_STORAGE) || defined(SC64_ZP_CAMPAIGN_STORAGE))
                /* Every nonzero steering offset is farther from an actor
                 * at the exact origin. The scalar fallback also uses the
                 * non-strict query, so no actor type can block here. */
                u32 xy;
                __builtin_memcpy(&xy, __builtin_assume_aligned(&c->x, 4), 4);
                if (xy == origin && can_skip_coincident) continue;
#ifdef SC64_CONTACT_EARLY_AXIS_PROBE
                s16 coordinates[2];
                __builtin_memcpy(coordinates, &xy, sizeof(xy));
                ox = coordinates[0] - q->x; oy = coordinates[1] - q->y;
                if ((unsigned)ox + (unsigned)reach > axis_span ||
                    (unsigned)oy + (unsigned)reach > axis_span) continue;
#endif
#endif
                if (!c->alive || (SC64_TRANSPORT_LOADED(c) || SC64_SCARAB_NONCOLLIDING_IN_CHAIN(c))) continue;
                cc = sc64_contact_class_for(c->type);
                if (!(cc & SC64_CONTACT_VALID)) {
                    mask = sc64_contact_mask_reference(q, i, speed, mask,
                                                       mover_radius, mover_flying);
                    continue;
                }
                radius = (int)(cc & SC64_CONTACT_RADIUS_MASK);
                if (radius == (int)SC64_CONTACT_IGNORE) continue;
                if (((cc & SC64_CONTACT_FLYING) != 0) != mover_flying) continue;
                if (sc64_contact_burrowed(c, cc, p6)) continue;
                if (radius < mover_radius) radius = mover_radius;
#ifndef SC64_CONTACT_EARLY_AXIS_PROBE
#if defined(SC64_CONTACT_COINCIDENT_PROBE) && (defined(SC64_LATE_TERRAN_STORAGE) || defined(SC64_ZP_CAMPAIGN_STORAGE))
                /* The word from the coincident test already contains both
                 * coordinates. Extract them in native halfword order. */
                s16 coordinates[2];
                __builtin_memcpy(coordinates, &xy, sizeof(xy));
                ox = coordinates[0] - q->x; oy = coordinates[1] - q->y;
#else
                ox = c->x - q->x; oy = c->y - q->y;
#endif
#endif
                /* For nonzero speed every step is farther than the current
                 * zero distance. Keep speed zero and invalid-class fallback. */
                if (speed != 0 && ox == 0 && oy == 0) continue;
                /* No offset moves the mover closer than |o| - speed. */
                limit_axis = radius + speed;
#if defined(SC64_CONTACT_STEER_ROM) && !defined(__OPTIMIZE_SIZE__)
                if (limit_axis <= 0) continue;
                /* Bias the open interval (-limit_axis, limit_axis) to start at zero.
                 * Unsigned wrap rejects offsets below its lower end. The ROM
                 * speed build benefits from the paired unsigned comparisons. */
                unsigned axis_bias = (unsigned)limit_axis - 1u;
                unsigned axis_span = 2u * axis_bias + 1u;
                if ((unsigned)ox + axis_bias >= axis_span ||
                    (unsigned)oy + axis_bias >= axis_span) continue;
#else
                if (ox <= -limit_axis || ox >= limit_axis ||
                    oy <= -limit_axis || oy >= limit_axis) continue;
#endif
#ifdef SC64_CONTACT_MASK_TABLE
                mask = sc64_contact_mask_apply_geometry(mask, radius, speed, ox, oy);
#else
                /* For step v and offset o, the new squared distance is
                 * |o|^2 + |v|^2 - 2 o.v. Require both strict overlap and
                 * no increase in distance. Diagonals add a second speed^2.
                 * The axis filter bounds each offset by radius + speed
                 * (radius <= 30, stock speed <= 14). */
                int excess = ox * ox + oy * oy - radius * radius + 1;
                int step2 = speed * speed;
                int axis = step2 + (excess > 0 ? excess : 0);
                int diagonal = axis + step2;
                int x = 2 * speed * ox, y = 2 * speed * oy;
                if (x      >= axis)     mask |= 0x01u;
                if (x + y  >= diagonal) mask |= 0x02u;
                if (y      >= axis)     mask |= 0x04u;
                if (y - x  >= diagonal) mask |= 0x08u;
                if (-x     >= axis)     mask |= 0x10u;
                if (-x - y >= diagonal) mask |= 0x20u;
                if (-y     >= axis)     mask |= 0x40u;
                if (x - y  >= diagonal) mask |= 0x80u;
#endif
                if (mask == 0xffu) return mask;
            }
        }
    return mask;
}

#ifdef SC64_CONTACT_MEMO_ENABLED
static unsigned __attribute__((noinline))
sc64_contact_blocked_mask(const Unit *q, int speed)
{ return sc64_contact_blocked_mask_memo(q, speed); }
#else
#define sc64_contact_blocked_mask sc64_contact_blocked_mask_uncached
#endif

#if defined(SC64_CONTACT_DEFER_STEERING_MEMO) && defined(SC64_CONTACT_MEMO_ENABLED)
/* Terrain checks run between the lookup and the final choice. A successful
 * move immediately invalidates an answer for the mover's old position.
 * Defer admission until the caller knows that the mover will stay put. */
static unsigned __attribute__((noinline))
sc64_contact_steering_query(const Unit *q, int speed, int *fresh)
{
    unsigned mask;
#ifdef SC64_CONTACT_MEMO_ORACLE
    int eligible = sc64_contact_memo_eligible(q, speed);
    SC64_CONTACT_MEMO_ORACLE_CALL();
    if (eligible) ++sc64_contact_memo_counts[sc64_contact_memo_window][1];
#endif
    if (sc64_contact_memo_count && sc64_contact_memo_eligible(q, speed) &&
        sc64_contact_memo_lookup(q, speed, !!sc64_contact_p6_active(), &mask)) {
#ifdef SC64_CONTACT_MEMO_ORACLE
        ++sc64_contact_memo_counts[sc64_contact_memo_window][2];
        assert(mask == sc64_contact_blocked_mask_uncached(q, speed));
#endif
        *fresh = 0;
        return mask;
    }
#ifdef SC64_CONTACT_MEMO_ORACLE
    if (eligible) ++sc64_contact_memo_counts[sc64_contact_memo_window][3];
#endif
    *fresh = 1;
    return sc64_contact_blocked_mask_uncached(q, speed);
}

static void __attribute__((noinline))
sc64_contact_steering_remember(const Unit *q, int speed, unsigned mask)
{
    if (sc64_contact_memo_eligible(q, speed))
        sc64_contact_memo_remember(q, speed, !!sc64_contact_p6_active(), mask);
}

#define SC64_STEER_MASK(q, speed, fresh) sc64_contact_steering_query(q, speed, fresh)
#define SC64_STEER_REMEMBER(q, speed, blocked, best, fresh) do { \
    if ((best) < 0 && (fresh)) sc64_contact_steering_remember(q, speed, blocked); \
} while (0)
#else
#define SC64_STEER_MASK(q, speed, fresh) ((void)(fresh), sc64_contact_blocked_mask(q, speed))
#define SC64_STEER_REMEMBER(q, speed, blocked, best, fresh) ((void)0)
#endif

/* Stock motion rate without the software division: (N * 52429) >> 18 equals
 * N / 5 for every N below 81920, which covers the whole profile table
 * (largest top speed 34130, so N = 68262). Larger values keep the division. */
static inline __attribute__((always_inline)) unsigned
sc64_contact_stock_rate(int raw)
{
    const Sc64StockUnitProfile *p = sc64_stock_unit_profile(raw);
    unsigned n;
    if (!p) return 0u;
    n = p->top_speed_q10 * 2u + 2u;
    return n < 81920u ? (n * 52429u) >> 18 : n / 5u;
}

/* Identical to sc64_stock_motion_step(raw, tick, slot, diagonal). */
static inline __attribute__((always_inline)) unsigned
sc64_contact_stock_step(int raw, unsigned tick, unsigned slot, int diagonal)
{
    unsigned rate = sc64_contact_stock_rate(raw);
    unsigned phase = (tick + slot * 67u) & 1023u;
    if (diagonal) rate = (rate * 724u + 512u) >> 10;
    return ((phase + 1u) * rate >> 10) - (phase * rate >> 10);
}

#endif
