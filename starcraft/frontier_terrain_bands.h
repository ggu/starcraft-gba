/* SPDX-License-Identifier: GPL-3.0-or-later */

_Static_assert(C_BLACK == 0, "Frontier ground words use palette index zero for black");

/* Intersect each original map rectangle with this row of the viewport. */
static unsigned
frontier_terrain_stone_mask(int col, int row)
{
    if ((unsigned)original_skirmish_map >= ORIGINAL_MAP_COUNT)
        return 0xffffu;
    const OriginalSkirmishMap *map = &original_skirmish_maps[original_skirmish_map];
    unsigned mask = 0;
    for (unsigned i = 0; i < map->obstacle_count; ++i) {
        const OriginalMapObstacle *o = &map->obstacles[i];
        if (row < o->top || row > o->bottom) continue;
        int left = o->left - col, right = o->right - col;
        if (left >= 16 || right < 0) continue;
        if (left < 0) left = 0;
        if (right > 15) right = 15;
        mask |= (2u << right) - (1u << left);
    }
    return mask;
}

static void GBA_HOT __attribute__((noinline))
frontier_terrain_mixed_band(int y, int height, const u8 colors[16], int phase)
{
    u32 scanline[64];
    unsigned shift = (unsigned)(phase & 3) * 8;
    u32 color = colors[0] * 0x01010101u;
    for (int i = 0; i < 15; ++i) {
        u32 next = colors[i + 1] * 0x01010101u;
        scanline[4 * i] = color;
        scanline[4 * i + 1] = color;
        scanline[4 * i + 2] = color;
        scanline[4 * i + 3] = shift ? (color >> shift) | (next << (32 - shift)) : color;
        color = next;
    }
    scanline[60] = scanline[61] = scanline[62] = scanline[63] = color;
    gfx_repeat_scanline(y, height, scanline + (phase >> 2));
}

static void FRONTIER_PASS
frontier_draw_terrain(int col0, int row0, int col1, int row1)
{
    int phase = camx & 15;
    int flat_y = 12, flat_color = -1;
    for (int row = row0; row < row1; ++row) {
        int y = 12 + row * 16 - camy;
        if (y >= 120) break;
        int top = y < 12 ? 12 : y;
        int bottom = y + 16 > 120 ? 120 : y + 16;
        unsigned stones = frontier_terrain_stone_mask(col0, row);
        int cells = phase ? 16 : 15;
        u8 colors[16] = {0};
        unsigned visible_stones = 0;
        unsigned different = 0;
        for (int i = 0; i < cells && col0 + i < col1; ++i) {
            int cell = row * MAP_COLS + col0 + i;
            unsigned bit = 1u << i;
            if (SC64_GRID_GET(visible, cell)) {
                if (stones & bit) {
                    visible_stones |= bit;
                    colors[i] = C_STONE;
                } else colors[i] = C_GRASS;
            } else if (SC64_GRID_GET(explored, cell)) colors[i] = C_FOG;
            different |= colors[i] ^ colors[0];
        }
        if (!visible_stones && !different && col1 - col0 >= cells && colors[0] == flat_color)
            continue;
        if (flat_color >= 0) gfx_fill_rows(flat_y, top - flat_y, (u8)flat_color);
        flat_color = -1;
        if (!visible_stones && !different && col1 - col0 >= cells) {
            flat_y = top;
            flat_color = colors[0];
            continue;
        }
        frontier_terrain_mixed_band(top, bottom - top, colors, phase);
        for (int i = 0; visible_stones; ++i, visible_stones >>= 1) {
            if (!(visible_stones & 1u)) continue;
            int x = i * 16 - phase;
            /* The two original Bresenham segments, in row order. */
            static const u8 silver_x[] = {6, 5, 5, 4, 3, 2};
            static const u8 dirt_x[] = {7, 8, 9, 10, 12, 13};
            for (int dy = 5; dy <= 11; ++dy) {
                if (y + dy < top || y + dy >= bottom) continue;
                if (dy >= 6) gfx_pixel(x + silver_x[dy - 6], y + dy, C_SILVER);
                if (dy <= 10) gfx_pixel(x + dirt_x[dy - 5], y + dy, C_DIRT);
                if (dy == 8) gfx_pixel(x + 11, y + dy, C_DIRT);
            }
        }
    }
    if (flat_color >= 0) gfx_fill_rows(flat_y, 120 - flat_y, (u8)flat_color);
}
