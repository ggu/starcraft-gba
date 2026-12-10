/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Center samples for the fixed 64-by-64 Frontier map and 24-pixel minimap. */
_Static_assert(MAP_COLS == 64 && MAP_ROWS == 64, "Frontier minimap requires a 64-by-64 map");
static const u8 frontier_minimap_sample[24] = {
    1, 4, 6, 9, 12, 14, 17, 20, 22, 25, 28, 30,
    33, 36, 38, 41, 44, 46, 49, 52, 54, 57, 60, 62
};

static inline u32
frontier_minimap_color(int cell)
{
    return SC64_GRID_GET(visible, cell) ? C_GRASS :
           SC64_GRID_GET(explored, cell) ? C_FOG : C_BLACK;
}

/* Store the four palette indices in Mode 4 pixel order. */
static inline u32 frontier_minimap_order(u32 pixels)
{
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return __builtin_bswap32(pixels);
#else
    return pixels;
#endif
}

static u32 frontier_minimap_raster[24 * 6];

static void
/* With the fog change signal the gather runs only after a restart or load,
 * so the Frontier cartridges keep it in ROM. */
#if defined(SC_FRONTIER_FACTION) && !defined(SC_FRONTIER_FOG_SIGNAL)
GBA_HOT
#endif
__attribute__((noinline)) frontier_minimap_gather(void)
{
    u32 *dst = frontier_minimap_raster;
    for (int row = 0; row < 24; ++row) {
        int base = frontier_minimap_sample[row] * MAP_COLS;
        /* The second set of twelve center samples repeats 32 cells later. */
        for (int end = base + MAP_COLS; base < end; base += 32) {
            *dst++ = frontier_minimap_order(frontier_minimap_color(base + 1) |
                     frontier_minimap_color(base + 4) << 8 |
                     frontier_minimap_color(base + 6) << 16 |
                     frontier_minimap_color(base + 9) << 24);
            *dst++ = frontier_minimap_order(frontier_minimap_color(base + 12) |
                     frontier_minimap_color(base + 14) << 8 |
                     frontier_minimap_color(base + 17) << 16 |
                     frontier_minimap_color(base + 20) << 24);
            *dst++ = frontier_minimap_order(frontier_minimap_color(base + 22) |
                     frontier_minimap_color(base + 25) << 8 |
                     frontier_minimap_color(base + 28) << 16 |
                     frontier_minimap_color(base + 30) << 24);
        }
    }
}

#ifdef SC_FRONTIER_FOG_SIGNAL
/* The minimap's fog layer, kept between frames. Only sample rows whose
 * sampled tiles changed are read again; the raster then starts from this
 * layer and receives the dots. */
static u32 frontier_minimap_fog[24 * 6];
static u32 frontier_minimap_fog_epoch;
static u8 frontier_minimap_fog_valid;
#define FRONTIER_MINIMAP_SAMPLE_BIT(c) (1u << (c))
/* Columns 1, 4, 6, ..., 30 of each 32-tile half row, as sampled above. */
static const u32 frontier_minimap_sample_mask =
    FRONTIER_MINIMAP_SAMPLE_BIT(1) | FRONTIER_MINIMAP_SAMPLE_BIT(4) | FRONTIER_MINIMAP_SAMPLE_BIT(6) |
    FRONTIER_MINIMAP_SAMPLE_BIT(9) | FRONTIER_MINIMAP_SAMPLE_BIT(12) | FRONTIER_MINIMAP_SAMPLE_BIT(14) |
    FRONTIER_MINIMAP_SAMPLE_BIT(17) | FRONTIER_MINIMAP_SAMPLE_BIT(20) | FRONTIER_MINIMAP_SAMPLE_BIT(22) |
    FRONTIER_MINIMAP_SAMPLE_BIT(25) | FRONTIER_MINIMAP_SAMPLE_BIT(28) | FRONTIER_MINIMAP_SAMPLE_BIT(30);
#undef FRONTIER_MINIMAP_SAMPLE_BIT

/* One half of a sample row: the three words frontier_minimap_gather() writes. */
static void
frontier_minimap_fog_half(u32 *dst, int base)
{
    dst[0] = frontier_minimap_order(frontier_minimap_color(base + 1) |
             frontier_minimap_color(base + 4) << 8 |
             frontier_minimap_color(base + 6) << 16 |
             frontier_minimap_color(base + 9) << 24);
    dst[1] = frontier_minimap_order(frontier_minimap_color(base + 12) |
             frontier_minimap_color(base + 14) << 8 |
             frontier_minimap_color(base + 17) << 16 |
             frontier_minimap_color(base + 20) << 24);
    dst[2] = frontier_minimap_order(frontier_minimap_color(base + 22) |
             frontier_minimap_color(base + 25) << 8 |
             frontier_minimap_color(base + 28) << 16 |
             frontier_minimap_color(base + 30) << 24);
}

static void __attribute__((noinline))
frontier_minimap_fog_gather(void)
{
    if (!frontier_minimap_fog_valid || frontier_minimap_fog_epoch != frontier_fog_epoch) {
        frontier_minimap_gather();
        for (int i = 0; i < 24 * 6; ++i) frontier_minimap_fog[i] = frontier_minimap_raster[i];
        frontier_minimap_fog_valid = 1;
        frontier_minimap_fog_epoch = frontier_fog_epoch;
        frontier_fog_consume(FRONTIER_FOG_MINIMAP);
        return;
    }
    const u32 *rows = frontier_fog_rows[FRONTIER_FOG_MINIMAP];
    if (rows[0] | rows[1]) {
        const u32 *cells = frontier_fog_cells[FRONTIER_FOG_MINIMAP];
        for (int row = 0; row < 24; ++row) {
            unsigned sample = frontier_minimap_sample[row];
            if (!((rows[sample >> 5] >> (sample & 31u)) & 1u)) continue;
            for (unsigned half = 0; half < 2; ++half)
                if (cells[2 * sample + half] & frontier_minimap_sample_mask)
                    frontier_minimap_fog_half(frontier_minimap_fog + row * 6 + half * 3,
                                              (int)(sample * MAP_COLS + half * 32));
        }
        frontier_fog_consume(FRONTIER_FOG_MINIMAP);
    }
    /* A word loop: the library copy moves bytes. */
    for (int i = 0; i < 24 * 6; ++i) frontier_minimap_raster[i] = frontier_minimap_fog[i];
}
#endif

#if defined(SC_ORIGINAL_SKIRMISH) || defined(SC_FRONTIER_FACTION)
static inline int frontier_minimap_raster_dot(int x, int y, u8 color)
{
    unsigned col = (unsigned)x - 197u, row = (unsigned)y - 129u;
    if (col >= 24 || row >= 24) return 0;
    ((u8 *)frontier_minimap_raster)[24 * row + col] = color;
    return 1;
}
#endif

static inline void frontier_minimap_transfer(int x, int y)
{
#ifdef SC_FRONTIER_FACTION
    if (x == 197 && y == 129) {
        gfx_frontier_minimap_blit(frontier_minimap_raster);
        return;
    }
#endif
    gfx_blit_opaque(x, y, 24, 24, (const u8 *)frontier_minimap_raster);
}

static inline void frontier_minimap_draw_terrain(int x, int y)
{
    frontier_minimap_gather();
    frontier_minimap_transfer(x, y);
}
