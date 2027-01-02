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

static int __attribute__((noinline))
frontier_target_membership_same(void)
{
    if (frontier_target_side_rule() != frontier_target_side_rules) return 0;
    for (int i = 0; i < 3; ++i)
        if (frontier_target_ai_rule(i) != frontier_target_ai_rules[i]) return 0;
    for (int i = 0; i < MAX_UNITS; ++i) {
        const Unit *q = &u[i];
        unsigned key = 0;
        if (q->alive && !SC64_TRANSPORT_LOADED(q) && !SC64_SCARAB_HIDDEN(q)) {
            unsigned owner = (unsigned)q->owner, x = (unsigned)q->x, y = (unsigned)q->y;
            if (owner >= 5 || (x | y) >= WORLD_W) return 0;
            key = frontier_target_key((int)owner, x, y);
        }
        if (key != frontier_target_keys[i]) return 0;
    }
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        const Building *q = &b[i];
        unsigned key = 0;
        if (q->alive) {
            unsigned owner = (unsigned)q->owner, x = (unsigned)q->x, y = (unsigned)q->y;
            if (owner >= 5 || (x | y) >= WORLD_W) return 0;
            key = frontier_target_key((int)owner, x, y);
        }
        if (key != frontier_target_keys[MAX_UNITS + i]) return 0;
    }
    return 1;
}

static void GBA_HOT __attribute__((noinline))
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

static void __attribute__((noinline))
frontier_target_grid_begin(void)
{
    if (frontier_target_grid_active && frontier_target_membership_same()) {
        target_lists_valid = 1;
        return;
    }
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
    }
}

static const u32 *GBA_HOT
frontier_target_rect(int owner, int min_x, int max_x, int min_y, int max_y)
{
    /* Each of the four sector indices occupies five bits. */
    u32 key = (u32)min_x | (u32)max_x << 5 | (u32)min_y << 10 |
              (u32)max_y << 15 | (u32)owner << 20;
    struct FrontierTargetRect *rect = &frontier_target_rects[(key * 0x9e3779b9u) >> 27];
    if (rect->generation == frontier_target_generation && rect->key == key)
        return rect->words;
    for (int word = 0; word < FRONTIER_TARGET_WORDS; ++word) {
        u32 hostile = frontier_target_hostile[owner][word];
        u32 cols = 0, rows = 0;
        if (hostile) {
            for (int col = min_x; col <= max_x; ++col) cols |= frontier_target_cols[col][word];
            if (cols & hostile)
                for (int row = min_y; row <= max_y; ++row) rows |= frontier_target_rows[row][word];
        }
        rect->words[word] = cols & rows & hostile;
    }
    rect->generation = frontier_target_generation;
    rect->key = key;
    return rect->words;
}

/* The winner of an earlier query near the same place usually wins again.
 * Testing it first gives the scan a close bound, so most other candidates
 * fail on one coordinate. A seed is always an actor slot, 0 to 127: entries
 * start at zero and only a winning slot is stored. A larger value would
 * index past the four mask words. Any slot is safe as a hint, because it
 * counts only after passing every test of an ordinary candidate. So each
 * slot gives the same answer and no grid change has to clear it. */
enum { FRONTIER_TARGET_SEEDS = 64, FRONTIER_TARGET_NONE = MAX_UNITS + MAX_BUILDINGS };
static u8 frontier_target_seeds[FRONTIER_TARGET_SEEDS];

/* Units fill whole mask words, and both records keep these fields at the
 * same offsets, so one loop body serves either kind of word. Coordinates
 * are read as halfwords, a shorter access than a word in external RAM. */
typedef s16 __attribute__((may_alias)) FrontierTargetCoord;
#define FRONTIER_TARGET_COORD(row, axis) \
    ((int)*(const FrontierTargetCoord *)(const void *)((row) + __builtin_offsetof(Unit, axis)))
#define FRONTIER_TARGET_ALIVE(row) \
    (*(const int *)(const void *)((row) + __builtin_offsetof(Unit, alive)))
_Static_assert(MAX_UNITS % 32 == 0 && FRONTIER_TARGET_NONE <= 255 && FRONTIER_TARGET_WORDS == 4,
               "Each of the four target words holds one kind of actor");
_Static_assert(__builtin_offsetof(Unit, x) == __builtin_offsetof(Building, x) &&
               __builtin_offsetof(Unit, y) == __builtin_offsetof(Building, y) &&
               __builtin_offsetof(Unit, alive) == __builtin_offsetof(Building, alive),
               "Target scans read units and buildings alike");

static int GBA_HOT __attribute__((noinline))
frontier_target_grid_find(int x, int y, int owner, int radius)
{
    int min_x = limit(x - radius + 1, 0, WORLD_W - 1) >> 5;
    int max_x = limit(x + radius - 1, 0, WORLD_W - 1) >> 5;
    int min_y = limit(y - radius + 1, 0, WORLD_H - 1) >> 5;
    int max_y = limit(y + radius - 1, 0, WORLD_H - 1) >> 5;
    const u32 *rectangle = frontier_target_rect(owner, min_x, max_x, min_y, max_y);
    u32 words[FRONTIER_TARGET_WORDS];
    u32 w0 = rectangle[0], w1 = rectangle[1], w2 = rectangle[2], w3 = rectangle[3];
    if (!(w0 | w1 | w2 | w3)) return -1;
    words[0] = w0; words[1] = w1; words[2] = w2; words[3] = w3;

    /* The bound is inclusive. A candidate at the bound wins only with a
     * lower slot, which keeps the original tie rule after a seed. */
    int best = FRONTIER_TARGET_NONE, bound = radius * radius - 1;
    u8 *seed = &frontier_target_seeds[((x >> 5) + (y >> 5) * 5 + owner * 19) & (FRONTIER_TARGET_SEEDS - 1)];
    int hint = *seed;
    if (words[hint >> 5] >> (hint & 31) & 1u) {
        const u8 *row = hint < MAX_UNITS ? (const u8 *)&u[hint] : (const u8 *)&b[hint - MAX_UNITS];
        int dx = FRONTIER_TARGET_COORD(row, x) - x, dy = FRONTIER_TARGET_COORD(row, y) - y;
        int d = dx * dx + dy * dy;
        if (d <= bound && FRONTIER_TARGET_ALIVE(row) &&
            (owner != SIDE || sc64_auto_target_visible(hint, owner))) {
            best = hint;
            bound = d;
        }
    }
    for (int word = 0; word < FRONTIER_TARGET_WORDS; ++word) {
        u32 candidates = words[word];
        if (!candidates) continue;
        int units = word < MAX_UNITS / 32;
        const u8 *row = units ? (const u8 *)&u[word * 32] : (const u8 *)b;
        unsigned stride = units ? sizeof(Unit) : sizeof(Building);
        do {
            /* Step the row to the lowest candidate left in this word. The
             * barrier keeps each scaled stride in the add's own shift, where
             * it is free, so the coordinates stay in registers. */
            __asm__("" : "+r"(stride));
            if (!(candidates & 0xffffu)) { candidates >>= 16; row += stride << 4; }
            if (!(candidates & 0xffu)) { candidates >>= 8; row += stride << 3; }
            if (!(candidates & 0xfu)) { candidates >>= 4; row += stride << 2; }
            if (!(candidates & 3u)) { candidates >>= 2; row += stride << 1; }
            if (!(candidates & 1u)) { candidates >>= 1; row += stride; }
            candidates &= ~1u;
            /* Either axis alone can rule a candidate out. */
            int dx = FRONTIER_TARGET_COORD(row, x) - x;
            int d = dx * dx;
            if (d > bound) continue;
            int dy = FRONTIER_TARGET_COORD(row, y) - y;
            d += dy * dy;
            if (d > bound) continue;
            int slot = units ? (int)((const Unit *)(const void *)row - u)
                             : MAX_UNITS + (int)((const Building *)(const void *)row - b);
            if ((d == bound && slot >= best) || !FRONTIER_TARGET_ALIVE(row) ||
                (owner == SIDE && !sc64_auto_target_visible(slot, owner))) continue;
            best = slot;
            bound = d;
        } while (candidates);
    }
    if (best == FRONTIER_TARGET_NONE) return -1;
    *seed = (u8)best;
    return best;
}
#undef FRONTIER_TARGET_COORD
#undef FRONTIER_TARGET_ALIVE
