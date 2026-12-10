/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Match rules include the live AI relation overrides, which saved games
 * can restore independently of the team setup. */
static u32 frontier_target_side_rules;
static u32 frontier_target_ai_rules[3];

static inline u32 frontier_target_ai_rule(int i)
{
    const Sc64AiState *ai = &skirmish_ai[i];
    u32 rule = (ai->active != 0) | (u32)(ai->player < 5 ? ai->player : 7) << 1 |
               (u32)(ai->team < 5 ? ai->team : 7) << 4;
    for (int j = 0; j < 5; ++j) {
        unsigned relation = ai->relation[j];
        if (relation == SC64_AI_REL_HOSTILE) rule |= 1u << (7 + 2 * j);
        if (relation == SC64_AI_REL_ALLY || relation == SC64_AI_REL_NEUTRAL)
            rule |= 2u << (7 + 2 * j);
    }
    return rule;
}

static inline u32 frontier_target_side_rule(void)
{
    u32 rule = (u32)limit(skirmish_bots, 0, 3);
#ifdef SC_FRONTIER_FACTION
    if (frontier_cpu_team) rule |= 0x100u;
#endif
    return rule;
}

static void __attribute__((noinline))
frontier_target_remember_rules(void)
{
    frontier_target_side_rules = frontier_target_side_rule();
    for (int i = 0; i < 3; ++i) frontier_target_ai_rules[i] = frontier_target_ai_rule(i);
}

static int FRONTIER_HOT __attribute__((noinline))
frontier_target_membership_same(void)
{
    if (frontier_target_side_rule() != frontier_target_side_rules) return 0;
    for (int i = 0; i < 3; ++i)
        if (frontier_target_ai_rule(i) != frontier_target_ai_rules[i]) return 0;
    /* The collision bucket refresh just compared every unit's key. */
    if (!frontier_unit_keys_same) return 0;
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        const Building *q = &b[i];
        unsigned key = 0;
        if (q->alive) {
            unsigned owner = (unsigned)q->owner, x = (unsigned)q->x, y = (unsigned)q->y;
            if (owner >= 5 || (x | y) >= WORLD_W) return 0;
            key = frontier_target_key((int)owner, x, y);
            frontier_actor_xy[MAX_UNITS + i] = FRONTIER_ACTOR_XY(x, y);
        }
        if (key != frontier_target_keys[MAX_UNITS + i]) return 0;
    }
    return 1;
}

/* Rare: rebuilds follow membership changes, not movement. */
static void __attribute__((noinline))
frontier_target_grid_rebuild(void)
{
    frontier_target_grid_active = 0;
    frontier_target_invalidate_rects();
    for (int row = 0; row < FRONTIER_TARGET_BINS; ++row) {
        for (int word = 0; word < FRONTIER_TARGET_WORDS; ++word) {
            frontier_target_cols[row][word] = 0;
            frontier_target_rows[row][word] = 0;
        }
    }
    for (int p = 0; p < 5; ++p) {
        target_unit_head[p] = target_building_head[p] = -1;
        for (int word = 0; word < FRONTIER_TARGET_WORDS; ++word)
            frontier_target_owners[p][word] = 0;
    }

    int usable = 1;
    target_lists_valid = 0;
    for (int i = MAX_UNITS - 1; i >= 0; --i) {
        if (!u[i].alive || SC64_TRANSPORT_LOADED(&u[i]) || SC64_SCARAB_HIDDEN(&u[i])) continue;
        int owner = u[i].owner;
        if ((unsigned)owner >= 5u) return;
        target_unit_next[i] = target_unit_head[owner];
        target_unit_head[owner] = i;
        int x = u[i].x, y = u[i].y;
        if ((unsigned)x < WORLD_W && (unsigned)y < WORLD_H) frontier_target_place(i, owner, x, y);
        else usable = 0;
    }
    for (int i = MAX_BUILDINGS - 1; i >= 0; --i) {
        if (!b[i].alive) continue;
        int owner = b[i].owner;
        if ((unsigned)owner >= 5u) return;
        target_building_next[i] = target_building_head[owner];
        target_building_head[owner] = i;
        int x = b[i].x, y = b[i].y;
        if ((unsigned)x < WORLD_W && (unsigned)y < WORLD_H)
            frontier_target_place(MAX_UNITS + i, owner, x, y);
        else usable = 0;
    }
    target_lists_valid = 1;
    if (!usable) return;
    for (int p = 0; p < 5; ++p) {
        for (int word = 0; word < FRONTIER_TARGET_WORDS; ++word)
            frontier_target_hostile[p][word] = 0;
        for (int other = 0; other < 5; ++other) {
            if (!owners_hostile(p, other)) continue;
            for (int word = 0; word < FRONTIER_TARGET_WORDS; ++word)
                frontier_target_hostile[p][word] |= frontier_target_owners[other][word];
        }
    }
    frontier_target_grid_active = 1;
}

#ifndef FRONTIER_TARGET_PATCHED
#define FRONTIER_TARGET_PATCHED() ((void)0) /* a test hook */
#endif
/* Owner lists hold their slots in ascending order, as the rebuild links
 * them. Removal returns 0 if the slot is missing. */
static int
frontier_target_list_remove(int *head, s16 *next, int slot)
{
    if (*head == slot) {
        *head = next[slot];
        return 1;
    }
    for (int i = *head; i >= 0; i = next[i]) {
        if (next[i] == slot) {
            next[i] = next[slot];
            return 1;
        }
    }
    return 0;
}

static void
frontier_target_list_insert(int *head, s16 *next, int slot)
{
    int i = *head;
    if (i < 0 || i > slot) {
        next[slot] = (s16)i;
        *head = slot;
        return;
    }
    while (next[i] >= 0 && next[i] < slot) i = next[i];
    next[slot] = next[i];
    next[i] = (s16)slot;
}

/* Rare (deaths, spawns, captures, construction): bring an active grid up
 * to date by moving only the slots whose key changed, instead of the
 * rebuild. The rebuild's result is a function of the listed actors'
 * owners and sectors, which the keys hold. A slot whose key is unchanged
 * keeps its bits and list links; a changed slot leaves its old sector,
 * owner bits and list (keys record what the grid holds: the rebuild, the
 * sector crossings and this patch write them with the bits) and joins
 * its new ones, in slot order. The hostile masks are recomputed as the
 * rebuild does, and the snapshot generation advances once, as there.
 * So every index array, list, key and the generation end equal to the
 * rebuild's. Cases the rebuild would end in an unusable grid, changed
 * match rules and more than FRONTIER_TARGET_PATCH_UNITS changed units
 * return 0 before writing anything, and the caller rebuilds. It compares
 * every unit's key itself, so it does not depend on the bucket refresh. */
enum { FRONTIER_TARGET_PATCH_UNITS = 16 };
static int __attribute__((noinline))
frontier_target_grid_patch(void)
{
    if (frontier_target_side_rule() != frontier_target_side_rules) return 0;
    for (int i = 0; i < 3; ++i)
        if (frontier_target_ai_rule(i) != frontier_target_ai_rules[i]) return 0;
    u8 slots[FRONTIER_TARGET_PATCH_UNITS + MAX_BUILDINGS];
    u16 keys[FRONTIER_TARGET_PATCH_UNITS + MAX_BUILDINGS];
    int count = 0;
    for (int i = 0; i < MAX_UNITS; ++i) {
        const Unit *q = &u[i];
        unsigned key = 0;
        if (q->alive && !SC64_TRANSPORT_LOADED(q) && !SC64_SCARAB_HIDDEN(q)) {
            unsigned owner = (unsigned)q->owner, x = (unsigned)q->x, y = (unsigned)q->y;
            if (owner >= 5 || (x | y) >= WORLD_W) return 0;
            key = frontier_target_key((int)owner, x, y);
        }
        if (key == frontier_target_keys[i]) continue;
        /* Many changes at once: the rebuild is cheaper. */
        if (count == FRONTIER_TARGET_PATCH_UNITS) return 0;
        slots[count] = (u8)i;
        keys[count++] = (u16)key;
    }
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        const Building *q = &b[i];
        unsigned key = 0;
        if (q->alive) {
            unsigned owner = (unsigned)q->owner, x = (unsigned)q->x, y = (unsigned)q->y;
            if (owner >= 5 || (x | y) >= WORLD_W) return 0;
            key = frontier_target_key((int)owner, x, y);
        }
        if (key != frontier_target_keys[MAX_UNITS + i]) {
            slots[count] = (u8)(MAX_UNITS + i);
            keys[count++] = (u16)key;
        }
    }
    for (int c = 0; c < count; ++c) {
        unsigned slot = slots[c], old = frontier_target_keys[slot], key = keys[c];
        unsigned word = slot >> 5;
        u32 bit = 1u << (slot & 31);
        int *head = slot < MAX_UNITS ? target_unit_head : target_building_head;
        s16 *next = slot < MAX_UNITS ? target_unit_next : target_building_next;
        int index = slot < MAX_UNITS ? (int)slot : (int)slot - MAX_UNITS;
        int moved_owner = ((old ^ key) >> 10) != 0;
        if (old) {
            frontier_target_cols[old & 31u][word] &= ~bit;
            frontier_target_rows[(old >> 5) & 31u][word] &= ~bit;
            frontier_target_owners[(old >> 10) & 7u][word] &= ~bit;
            if (moved_owner && !frontier_target_list_remove(&head[(old >> 10) & 7u], next, index)) {
                /* Not listed after all: rebuild from scratch. */
                frontier_target_grid_active = 0;
                return 0;
            }
        }
        if (key) {
            frontier_target_cols[key & 31u][word] |= bit;
            frontier_target_rows[(key >> 5) & 31u][word] |= bit;
            frontier_target_owners[(key >> 10) & 7u][word] |= bit;
            if (moved_owner) frontier_target_list_insert(&head[(key >> 10) & 7u], next, index);
        }
        frontier_target_keys[slot] = (u16)key;
    }
    for (int i = 0; i < MAX_BUILDINGS; ++i)
        frontier_actor_xy[MAX_UNITS + i] = FRONTIER_ACTOR_XY(b[i].x, b[i].y);
    frontier_target_invalidate_rects();
    for (int p = 0; p < 5; ++p) {
        for (int word = 0; word < FRONTIER_TARGET_WORDS; ++word)
            frontier_target_hostile[p][word] = 0;
        for (int other = 0; other < 5; ++other) {
            if (!owners_hostile(p, other)) continue;
            for (int word = 0; word < FRONTIER_TARGET_WORDS; ++word)
                frontier_target_hostile[p][word] |= frontier_target_owners[other][word];
        }
    }
    target_lists_valid = 1;
    FRONTIER_TARGET_PATCHED();
    return 1;
}

static void __attribute__((noinline))
frontier_target_grid_begin(void)
{
    int same = frontier_target_grid_active && frontier_target_membership_same();
    /* One comparison per bucket refresh: a later call without one rebuilds. */
    frontier_unit_keys_same = 0;
    if (same) {
        target_lists_valid = 1;
        return;
    }
    if (frontier_target_grid_active && frontier_target_grid_patch()) return;
    frontier_target_grid_rebuild();
    if (!frontier_target_grid_active) return;
    frontier_target_remember_rules();
    for (int i = 0; i < MAX_UNITS; ++i) {
        const Unit *q = &u[i];
        frontier_target_keys[i] = q->alive && !SC64_TRANSPORT_LOADED(q) && !SC64_SCARAB_HIDDEN(q)
            ? frontier_target_key(q->owner, (unsigned)q->x, (unsigned)q->y) : 0;
    }
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        const Building *q = &b[i];
        frontier_target_keys[MAX_UNITS + i] = q->alive
            ? frontier_target_key(q->owner, (unsigned)q->x, (unsigned)q->y) : 0;
        frontier_actor_xy[MAX_UNITS + i] = FRONTIER_ACTOR_XY(q->x, q->y);
    }
}

/* The multiplier maps each one-bit word to a distinct five-bit index. The
 * table sits beside the position mirror in fast RAM. */
static u8 frontier_target_bit_shift[32]
#ifndef GBA_HOST
    __attribute__((section(".iwram.frontier_target_bit_shift")))
#endif
    = {
    0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8,
    31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9,
};

static inline unsigned frontier_target_bit_index(u32 bit)
{
    return frontier_target_bit_shift[(bit * 0x077cb531u) >> 27];
}

static const u32 *GBA_HOT __attribute__((noinline))
frontier_target_rect(int owner, int min_x, int max_x, int min_y, int max_y)
{
    /* Each of the four sector indices occupies five bits. */
    u32 key = (u32)min_x | (u32)max_x << 5 | (u32)min_y << 10 |
              (u32)max_y << 15 | (u32)owner << 20;
    u32 generation = frontier_target_generation;
    struct FrontierTargetRect *rect = &frontier_target_rects[(key * 0x9e3779b9u) >> 27];
    if (rect->generation == generation && rect->key == key)
        return rect->words;
    rect->generation = generation;
    rect->key = key;
    struct FrontierTargetRect *spare = &frontier_target_spare_rects[(key * 0x85ebca6bu) >> 25];
    _Static_assert(FRONTIER_TARGET_SPARE_RECTS == 1 << 7, "seven hash bits index the spare cache");
    if (spare->generation == generation && spare->key == key) {
        for (int word = 0; word < FRONTIER_TARGET_WORDS; ++word) rect->words[word] = spare->words[word];
        return rect->words;
    }
    /* Gather the four words of every column and row at once, in the
     * order the tables store them. A word's rows matter only where its
     * columns hold a hostile slot, and the result is masked by both. */
    _Static_assert(FRONTIER_TARGET_WORDS == 4, "the rectangle is gathered as four words");
    const u32 *hostile = frontier_target_hostile[owner];
    u32 h0 = hostile[0], h1 = hostile[1], h2 = hostile[2], h3 = hostile[3];
    u32 c0 = 0, c1 = 0, c2 = 0, c3 = 0;
    if (h0 | h1 | h2 | h3) {
        for (const u32 *col = frontier_target_cols[min_x], *end = frontier_target_cols[max_x]; col <= end; col += 4) {
            c0 |= col[0]; c1 |= col[1]; c2 |= col[2]; c3 |= col[3];
        }
        c0 &= h0; c1 &= h1; c2 &= h2; c3 &= h3;
        if (c0 | c1 | c2 | c3) {
            u32 r0 = 0, r1 = 0, r2 = 0, r3 = 0;
            for (const u32 *row = frontier_target_rows[min_y], *end = frontier_target_rows[max_y]; row <= end; row += 4) {
                r0 |= row[0]; r1 |= row[1]; r2 |= row[2]; r3 |= row[3];
            }
            c0 &= r0; c1 &= r1; c2 &= r2; c3 &= r3;
        }
    }
    rect->words[0] = spare->words[0] = c0;
    rect->words[1] = spare->words[1] = c1;
    rect->words[2] = spare->words[2] = c2;
    rect->words[3] = spare->words[3] = c3;
    spare->generation = generation;
    spare->key = key;
    return rect->words;
}

/* Inlined into its only caller, nearest_enemy_typed().
 *
 * Two passes over the rectangle's candidates, both in slot order. The
 * first keeps the slots whose mirror entry lies in the query's square,
 * with nothing else live, so its loop stays in registers; in the dense
 * battles most candidates fail there. The second applies the remaining
 * tests of the single-pass scan, in the same order, to those slots. Each
 * test is pure, so the answer, the fog reads that decide it and the
 * distance tie rule (the lowest slot wins) are those of one pass. */
static inline __attribute__((always_inline)) int
frontier_target_grid_find(int x, int y, int owner, int radius)
{
    int min_x = limit(x - radius + 1, 0, WORLD_W - 1) >> 5;
    int max_x = limit(x + radius - 1, 0, WORLD_W - 1) >> 5;
    int min_y = limit(y - radius + 1, 0, WORLD_H - 1) >> 5;
    int max_y = limit(y + radius - 1, 0, WORLD_H - 1) >> 5;
    const u32 *rectangle = frontier_target_rect(owner, min_x, max_x, min_y, max_y);
    /* |cx - x| < radius exactly when cx - (x - radius + 1), as an unsigned
     * value, is below 2 radius - 1 (radius is positive); the same holds for
     * y. Coordinates and the dead entry's 32768 differ from x and y by less
     * than 32768 - 128, so each test holds in the high half of a word,
     * where it needs no mask. For y the entry's low half (x, at most 32768)
     * cannot carry into the high half, and span's low half is zero, so the
     * whole entry minus top compares the same way. */
    u32 left = (u32)(x - radius + 1) << 16, top = (u32)(y - radius + 1) << 16;
    u32 span = (u32)(2 * radius - 1) << 16;
    u32 kept[FRONTIER_TARGET_WORDS], any = 0;
    _Static_assert(FRONTIER_TARGET_WORDS == 4, "the square test keeps four words");
    for (unsigned word = 0; word < FRONTIER_TARGET_WORDS; ++word) {
        u32 candidates = rectangle[word], keep = 0;
        const u32 *mirror = &frontier_actor_xy[32 * word];
        while (candidates) {
            u32 bit = candidates & (0u - candidates);
            candidates ^= bit;
            /* A unit killed this update has the dead entry, which fails
             * both tests (frontier_actor_xy.h). */
            u32 xy = mirror[frontier_target_bit_index(bit)];
            if ((xy << 16) - left < span && xy - top < span) keep |= bit;
        }
        kept[word] = keep;
        any |= keep;
    }
    if (!any) return -1;
    int best = -1, best_distance = radius * radius;
    for (unsigned base = 0; base < 32 * FRONTIER_TARGET_WORDS; base += 32) {
        u32 candidates = kept[base >> 5];
        while (candidates) {
            u32 bit = candidates & (0u - candidates);
            candidates ^= bit;
            unsigned slot = base + frontier_target_bit_index(bit);
            u32 xy = frontier_actor_xy[slot];
            int dx = (int)(xy & 0xffffu) - x;
            int dy = (int)(xy >> 16) - y;
            if (slot < MAX_UNITS) {
                FRONTIER_ACTOR_ALIVE_CHECK(slot);
                FRONTIER_ACTOR_XY_CHECK(slot, u[slot].x, u[slot].y);
            } else {
                if (!b[slot - MAX_UNITS].alive) continue;
                FRONTIER_ACTOR_XY_CHECK(slot, b[slot - MAX_UNITS].x, b[slot - MAX_UNITS].y);
            }
            int d = dx * dx + dy * dy;
            if (d < best_distance && (owner != SIDE || sc64_auto_target_visible((int)slot, owner))) {
                if (d == 0) return (int)slot;
                best_distance = d;
                best = (int)slot;
            }
        }
    }
    return best;
}
