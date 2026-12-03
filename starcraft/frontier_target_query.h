/* SPDX-License-Identifier: GPL-3.0-or-later */
static void GBA_HOT __attribute__((noinline))
frontier_target_grid_begin(void)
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

/* The multiplier maps each one-bit word to a distinct five-bit index. */
static inline unsigned frontier_target_bit_index(u32 bit)
{
    static const u8 shift[32] = {
        0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8,
        31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9,
    };
    return shift[(bit * 0x077cb531u) >> 27];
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

static int GBA_HOT __attribute__((noinline))
frontier_target_grid_find(int x, int y, int owner, int radius)
{
    int min_x = limit(x - radius + 1, 0, WORLD_W - 1) >> 5;
    int max_x = limit(x + radius - 1, 0, WORLD_W - 1) >> 5;
    int min_y = limit(y - radius + 1, 0, WORLD_H - 1) >> 5;
    int max_y = limit(y + radius - 1, 0, WORLD_H - 1) >> 5;
    int best = -1, best_distance = radius * radius;
    const u32 *rectangle = frontier_target_rect(owner, min_x, max_x, min_y, max_y);
    /* Visit bits in slot order to retain the original distance tie rule. */
    for (unsigned word = 0; word < FRONTIER_TARGET_WORDS; ++word) {
        u32 candidates = rectangle[word];
        while (candidates) {
            u32 bit = candidates & (0u - candidates);
            candidates ^= bit;
            int slot = (int)(word * 32 + frontier_target_bit_index(bit));
            int dx, dy;
            if (slot < MAX_UNITS) {
                if (!u[slot].alive) continue;
                dx = u[slot].x - x;
                dy = u[slot].y - y;
            } else {
                int i = slot - MAX_UNITS;
                if (!b[i].alive) continue;
                dx = b[i].x - x;
                dy = b[i].y - y;
            }
            if (FAST_ABS(dx) >= radius || FAST_ABS(dy) >= radius) continue;
            int d = dx * dx + dy * dy;
            if (d < best_distance && (owner != SIDE || sc64_auto_target_visible(slot, owner))) {
                if (d == 0) return slot;
                best_distance = d;
                best = slot;
            }
        }
    }
    return best;
}
