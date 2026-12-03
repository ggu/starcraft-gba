/* SPDX-License-Identifier: GPL-3.0-or-later */
static void __attribute__((noinline))
frontier_target_grid_begin(void)
{
    frontier_target_grid_active = 0;
    for (int row = 0; row < FRONTIER_TARGET_BINS; ++row) {
        for (int word = 0; word < FRONTIER_TARGET_WORDS; ++word) {
            frontier_target_cols[row][word] = 0;
            frontier_target_rows[row][word] = 0;
        }
    }
    for (int p = 0; p < 5; ++p) {
        for (int word = 0; word < FRONTIER_TARGET_WORDS; ++word)
            frontier_target_owners[p][word] = 0;
        for (int i = target_unit_head[p]; i >= 0; i = target_unit_next[i]) {
            if ((unsigned)u[i].x >= WORLD_W || (unsigned)u[i].y >= WORLD_H) return;
            frontier_target_place(i, p, u[i].x, u[i].y);
        }
        for (int i = target_building_head[p]; i >= 0; i = target_building_next[i]) {
            if ((unsigned)b[i].x >= WORLD_W || (unsigned)b[i].y >= WORLD_H) return;
            frontier_target_place(MAX_UNITS + i, p, b[i].x, b[i].y);
        }
    }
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

static int GBA_HOT __attribute__((noinline))
frontier_target_grid_find(int x, int y, int owner, int radius)
{
    int min_x = limit(x - radius + 1, 0, WORLD_W - 1) >> 6;
    int max_x = limit(x + radius - 1, 0, WORLD_W - 1) >> 6;
    int min_y = limit(y - radius + 1, 0, WORLD_H - 1) >> 6;
    int max_y = limit(y + radius - 1, 0, WORLD_H - 1) >> 6;
    int best = -1, best_distance = radius * radius;
    /* Visit bits in slot order to retain the original distance tie rule. */
    for (unsigned word = 0; word < FRONTIER_TARGET_WORDS; ++word) {
        u32 hostile = frontier_target_hostile[owner][word];
        if (!hostile) continue;
        u32 cols = 0, rows = 0;
        for (int col = min_x; col <= max_x; ++col) cols |= frontier_target_cols[col][word];
        if (!(cols & hostile)) continue;
        for (int row = min_y; row <= max_y; ++row) rows |= frontier_target_rows[row][word];
        u32 candidates = cols & rows & hostile;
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
            if (d < best_distance && sc64_auto_target_visible(slot, owner)) {
                best_distance = d;
                best = slot;
            }
        }
    }
    return best;
}
