/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Persistent Frontier field background, one per display page.
 *
 * The background is the terrain with its fog and the static art: minerals,
 * geysers and building art, in draw_map() order. While the camera holds
 * still, each page keeps it between frames. Everything drawn over the field
 * afterwards (selection arcs and overlays, effects, units, cursor, box,
 * order list, mission marks, toast) records an 8-by-8 cell mask of what it
 * may cover on that page. The next frame on the same page repaints only
 * those cells, plus the cells whose background changed: fog changes from
 * the fog signal, and static objects whose drawn state differs from what
 * the page shows.
 *
 * Everything else repaints the whole field as before: a moved camera, the
 * first frames after it stops, pause and result panels, a reset fog,
 * another map, a page cleared by a full-screen draw, or more marked cells
 * than FRONTIER_FIELD_CELL_LIMIT. A mask has a fixed size: marks are
 * clipped to the field, so the worst case is a full field of cells.
 *
 * Exactness: every static draw writes fixed colors to fixed pixels. Static
 * art is replayed in its draw order wherever it meets the repainted cells
 * or an object replayed before it, so each pixel ends with the same last
 * writer as a full repaint. */
#if !defined(FRONTIER_FIELD_MARKING) || !defined(SC_FRONTIER_FOG_SIGNAL) || \
    !defined(FRONTIER_STATIC_BUILDINGS) || !defined(GBA_SCENE_CLIP) || \
    !defined(SC_FRONTIER_TERRAIN_BANDS)
#error "The Frontier field cache needs the fog signal and the Frontier static painters"
#endif

enum {
    FRONTIER_FIELD_STATICS = MAX_MINERALS + SC64_FIELD_GEYSER_LIMIT + MAX_BUILDINGS,
    FRONTIER_FIELD_GEYSER0 = MAX_MINERALS,
    FRONTIER_FIELD_BUILDING0 = MAX_MINERALS + SC64_FIELD_GEYSER_LIMIT,
};
typedef struct {
    u32 dirty[FRONTIER_FIELD_BANDS];          /* drawn over on this page */
    u32 pos[FRONTIER_FIELD_STATICS];          /* world x | y << 16 */
    u8 kind[FRONTIER_FIELD_STATICS];          /* 0: not drawn */
    u32 clear_generation, fog_epoch;
    s16 camx, camy;
    u8 valid, map;
} FrontierFieldPage;

static FrontierFieldPage frontier_field_pages[2];

#ifdef GBA_HOST
/* Host counters for the trace driver: full and restored frames, full
 * frames over the cell limit, and restored cells. */
static unsigned frontier_field_full_count, frontier_field_still_count, frontier_field_limit_count;
static unsigned long frontier_field_restored_cells;
#endif

/* ---- Static objects ---------------------------------------------------- */

/* The drawn state of every static object, exactly as the painters test it:
 * 0 when not drawn, otherwise its art kind. Positions are world pixels. */
static void
frontier_field_statics(u32 *pos, u8 *kind)
{
    for (int i = 0; i < MAX_MINERALS; ++i) {
        const Mineral *q = &m[i];
        int x = q->x - camx, y = q->y - camy + 12;
        pos[i] = (u16)q->x | (u32)(u16)q->y << 16;
        kind[i] = q->amount > 0 && mineral_in_view(q, x, y) && currently_visible(q->x, q->y);
    }
    for (int i = 0; i < SC64_FIELD_GEYSER_LIMIT; ++i) {
        int gx = field_geysers[i].x, gy = field_geysers[i].y;
        pos[FRONTIER_FIELD_GEYSER0 + i] = (u16)gx | (u32)(u16)gy << 16;
        kind[FRONTIER_FIELD_GEYSER0 + i] = i < field_geyser_count &&
            geyser_in_view(gx - camx, gy - camy + 12) && currently_visible(gx, gy);
    }
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        Building *q = &b[i];
        int k = FRONTIER_FIELD_BUILDING0 + i;
        pos[k] = (u16)q->x | (u32)(u16)q->y << 16;
        kind[k] = 0;
        if (!q->alive || !building_art_in_view(q, q->x - camx, q->y - camy + 12)) continue;
        int side = q->owner == SIDE;
        if (!side && !currently_visible(q->x, q->y)) continue;
        kind[k] = (u8)(1 + ((q->type & 127) << 1 | side));
    }
}

/* Screen bounds of a drawn static object's art, half-open. */
static void
frontier_field_static_box(int index, u32 pos, int *x0, int *y0, int *x1, int *y1)
{
    int x = (s16)(u16)pos - camx, y = (s16)(u16)(pos >> 16) - camy + 12;
    int rx = 17, top = 14, bottom = 11;       /* building art */
    if (index < FRONTIER_FIELD_GEYSER0) rx = 8, top = 5, bottom = 6;   /* diamond 7 x 4 */
    else if (index < FRONTIER_FIELD_BUILDING0) rx = 7, top = 5, bottom = 6;  /* 6 x 4 */
    *x0 = x - rx; *x1 = x + rx + 1;
    *y0 = y - top; *y1 = y + bottom;
}

static void
frontier_field_draw_static(int index)
{
    if (index < FRONTIER_FIELD_GEYSER0) {
        draw_map_mineral_art(index, m[index].x - camx, m[index].y - camy + 12);
    } else if (index < FRONTIER_FIELD_BUILDING0) {
        int g = index - FRONTIER_FIELD_GEYSER0;
        draw_map_geyser_art(field_geysers[g].x - camx, field_geysers[g].y - camy + 12);
    } else draw_building_art(&b[index - FRONTIER_FIELD_BUILDING0]);
}

/* Replay drawn static art, in draw order, wherever it meets the touched
 * cells; each replayed object's box joins them. */
static void
frontier_field_replay(u32 *touched, const u32 *pos, const u8 *kind, int first)
{
    for (int i = first; i < FRONTIER_FIELD_STATICS; ++i) {
        if (!kind[i]) continue;
        int x0, y0, x1, y1;
        frontier_field_static_box(i, pos[i], &x0, &y0, &x1, &y1);
        if (!frontier_field_mask_meets(touched, x0, y0, x1, y1)) continue;
        frontier_field_draw_static(i);
        frontier_field_mask_rect(touched, x0, y0, x1, y1);
    }
}

/* ---- Terrain ----------------------------------------------------------- */

/* frontier_draw_terrain()'s stone strokes for the tile at x, y, limited to
 * one rectangle. */
static void
frontier_field_stone_pixels(int x, int y, int left, int top, int right, int bottom)
{
    static const u8 silver_x[] = {6, 5, 5, 4, 3, 2};
    static const u8 dirt_x[] = {7, 8, 9, 10, 12, 13};
    for (int dy = 5; dy <= 11; ++dy) {
        int py = y + dy;
        if (py < top || py >= bottom) continue;
        int px;
        if (dy >= 6 && (px = x + silver_x[dy - 6]) >= left && px < right) gfx_pixel(px, py, C_SILVER);
        if (dy <= 10 && (px = x + dirt_x[dy - 5]) >= left && px < right) gfx_pixel(px, py, C_DIRT);
        if (dy == 8 && (px = x + 11) >= left && px < right) gfx_pixel(px, py, C_DIRT);
    }
}

/* Repaint the terrain under the marked cells. Tile colors and stone
 * strokes are frontier_draw_terrain()'s; each map row of tiles is looked
 * up once, then every band it crosses fills its marked runs. */
static void
frontier_field_terrain(const u32 *mask, int col0, int col1)
{
    int phase = camx & 15;
    int cells = phase ? 16 : 15;
    for (int row = camy >> 4, y = FRONTIER_FIELD_TOP + (row << 4) - camy;
         y < FRONTIER_FIELD_BOTTOM; y += 16, ++row) {
        int tile_top = y < FRONTIER_FIELD_TOP ? FRONTIER_FIELD_TOP : y;
        int tile_bottom = y + 16 > FRONTIER_FIELD_BOTTOM ? FRONTIER_FIELD_BOTTOM : y + 16;
        int band0 = (tile_top - FRONTIER_FIELD_TOP) >> 3, band1 = (tile_bottom - 1 - FRONTIER_FIELD_TOP) >> 3;
        u32 any = 0;
        for (int band = band0; band <= band1; ++band) any |= mask[band];
        if (!any) continue;
        u8 colors[16];
        unsigned stones = (unsigned)row < MAP_ROWS ? frontier_terrain_stone_mask(col0, row) : 0;
        unsigned visible_stones = 0;
        for (int i = 0; i < 16; ++i) {
            u8 color = 0;
            if (i < cells && col0 + i < col1 && (unsigned)row < MAP_ROWS) {
                int cell = row * MAP_COLS + col0 + i;
                if (SC64_GRID_GET(visible, cell)) {
                    if ((stones >> i) & 1u) {
                        visible_stones |= 1u << i;
                        color = C_STONE;
                    } else color = C_GRASS;
                } else if (SC64_GRID_GET(explored, cell)) color = C_FOG;
            }
            colors[i] = color;
        }
        for (int band = band0; band <= band1; ++band) {
            u32 columns = mask[band];
            int top = FRONTIER_FIELD_TOP + 8 * band, bottom = top + 8;
            if (top < tile_top) top = tile_top;
            if (bottom > tile_bottom) bottom = tile_bottom;
            while (columns) {
                int first = frontier_ctz(columns);
                int count = frontier_ctz(~(columns >> first));
                columns &= ~(((1u << count) - 1u) << first);
                int x = first * 8, left = x, right = (first + count) * 8;
                if (right > 240) right = 240;
                while (x < right) {
                    int i = (x + phase) >> 4;
                    u8 color = colors[i];
                    int end = ((i + 1) << 4) - phase;
                    while (end < right && colors[(end + phase) >> 4] == color) end += 16;
                    if (end > right) end = right;
                    gfx_rect(x, top, end - x, bottom - top, color);
                    x = end;
                }
                for (unsigned bits = visible_stones; bits; bits &= bits - 1u) {
                    int i = frontier_ctz(bits), tile = i * 16 - phase;
                    if (tile < right && tile + 16 > left)
                        frontier_field_stone_pixels(tile, y, left, top, right, bottom);
                }
            }
        }
    }
}

/* ---- Frame ------------------------------------------------------------- */

#ifdef SC_FRONTIER_FIELD_CACHE_VERIFY
/* Host check: after the repaint, the page's field interior must equal a
 * whole repaint of the background. The border lines are drawn over every
 * frame and are not part of it. */
#include <stdio.h>
#include <stdlib.h>
static void
frontier_field_verify(int col0, int row0, int col1, int row1, const char *mode)
{
    static u16 scratch[120 * 160];
    static u8 page[240 * 160];
    for (int y = 0; y < 160; ++y)
        for (int x = 0; x < 240; ++x) page[y * 240 + x] = gfx_test_pixel(x, y);
    volatile u16 *saved = gfx_host_redirect(scratch);
    frontier_draw_terrain(col0, row0, col1, row1);
    draw_map_static_objects();
    for (int i = 0; i < MAX_BUILDINGS; ++i)
        if (b[i].alive) draw_building_art(&b[i]);
    for (int y = FRONTIER_FIELD_TOP + 1; y < FRONTIER_FIELD_BOTTOM - 1; ++y)
        for (int x = 1; x < 239; ++x) {
            u8 want = gfx_test_pixel(x, y);
            if (want == page[y * 240 + x]) continue;
            fprintf(stderr, "field cache (%s) frame %d page %d: pixel %d,%d is %d, background %d\n",
                    mode, frame, gfx_backbuffer_index(), x, y, page[y * 240 + x], want);
            abort();
        }
    gfx_host_redirect(saved);
}
#endif

/* Fog changes over the view since this page was drawn. */
static void
frontier_field_fog_marks(u32 *mask, unsigned consumer, int col0, int row0, int col1, int row1)
{
    const u32 *rows = frontier_fog_rows[consumer];
    if (!(rows[0] | rows[1])) return;
    const u32 *cells = frontier_fog_cells[consumer];
    for (int row = row0; row < row1; ++row) {
        if (!((rows[row >> 5] >> (row & 31)) & 1u)) continue;
        u32 lo = cells[2 * row], hi = cells[2 * row + 1];
        for (int col = col0; col < col1; ++col) {
            u32 bit = col < 32 ? (lo >> col) & 1u : (hi >> (col - 32)) & 1u;
            if (!bit) continue;
            int x = col * 16 - camx, y = 12 + row * 16 - camy;
            frontier_field_mask_rect(mask, x, y, x + 16, y + 16);
        }
    }
}

enum {
    FRONTIER_FIELD_FULL,
    FRONTIER_FIELD_STILL,
    /* Above this many marked cells of the 14 x 30, a full repaint costs
     * less than restoring them. */
    FRONTIER_FIELD_CELL_LIMIT = 200,
};

static int
frontier_field_cell_count(const u32 *mask)
{
    int cells = 0;
    for (int band = 0; band < FRONTIER_FIELD_BANDS; ++band)
        for (u32 bits = mask[band]; bits; bits &= bits - 1u) ++cells;
    return cells;
}

/* Paint or restore the field background of the page being drawn and start
 * recording its overlays. Returns FRONTIER_FIELD_FULL when the caller must
 * paint the whole background itself.
 *
 * A page is restored only when it was recorded at the same camera. While
 * the camera moves every frame repaints in full, and nothing is recorded:
 * a page is recorded only when the camera has not moved since the other
 * page's frame, so the overlays are marked only when a restore is likely. */
static int
frontier_field_background(int col0, int row0, int col1, int row1)
{
    unsigned index = gfx_backbuffer_index() & 1u;
    FrontierFieldPage *page = &frontier_field_pages[index];
    const FrontierFieldPage *other = &frontier_field_pages[index ^ 1u];
    /* The current drawn state; in EWRAM, to keep the IWRAM stack small. */
    static u32 pos[FRONTIER_FIELD_STATICS];
    static u8 kind[FRONTIER_FIELD_STATICS];
    u32 mask[FRONTIER_FIELD_BANDS];
    int mode = FRONTIER_FIELD_FULL;
    u8 map = (u8)original_skirmish_map;
    int clipped = gfx_get_clip_y() == (u16)(FRONTIER_FIELD_TOP | FRONTIER_FIELD_BOTTOM << 8);
    int record = clipped && other->camx == camx && other->camy == camy;

    if (clipped && page->valid && page->camx == camx && page->camy == camy && page->map == map &&
        page->fog_epoch == frontier_fog_epoch &&
        page->clear_generation == gfx_clear_generation((u8)index))
        mode = FRONTIER_FIELD_STILL;
    if (mode == FRONTIER_FIELD_STILL || record) frontier_field_statics(pos, kind);
    if (mode == FRONTIER_FIELD_STILL) {
        for (int band = 0; band < FRONTIER_FIELD_BANDS; ++band) mask[band] = page->dirty[band];
        frontier_field_fog_marks(mask, index, col0, row0, col1, row1);
        for (int i = 0; i < FRONTIER_FIELD_STATICS; ++i) {
            if (page->kind[i] == kind[i] && (!kind[i] || page->pos[i] == pos[i])) continue;
            int x0, y0, x1, y1;
            if (page->kind[i]) {
                frontier_field_static_box(i, page->pos[i], &x0, &y0, &x1, &y1);
                frontier_field_mask_rect(mask, x0, y0, x1, y1);
            }
            if (kind[i]) {
                frontier_field_static_box(i, pos[i], &x0, &y0, &x1, &y1);
                frontier_field_mask_rect(mask, x0, y0, x1, y1);
            }
        }
        if (frontier_field_cell_count(mask) > FRONTIER_FIELD_CELL_LIMIT) {
            mode = FRONTIER_FIELD_FULL;
#ifdef GBA_HOST
            ++frontier_field_limit_count;
#endif
        }
    }
    frontier_fog_consume(index);
    if (mode == FRONTIER_FIELD_STILL) {
#ifdef GBA_HOST
        ++frontier_field_still_count;
        frontier_field_restored_cells += (unsigned long)frontier_field_cell_count(mask);
#endif
        frontier_field_terrain(mask, col0, col1);
        frontier_field_replay(mask, pos, kind, 0);
#ifdef SC_FRONTIER_FIELD_CACHE_VERIFY
        frontier_field_verify(col0, row0, col1, row1, "still");
#endif
    }
#ifdef GBA_HOST
    else ++frontier_field_full_count;
#endif

    page->camx = (s16)camx;
    page->camy = (s16)camy;
    page->valid = (u8)record;
    frontier_field_marks = 0;
    if (!record) return mode;
    for (int band = 0; band < FRONTIER_FIELD_BANDS; ++band) page->dirty[band] = 0;
    /* Word and byte loops: the library copy moves bytes one at a time. */
    for (int i = 0; i < FRONTIER_FIELD_STATICS; ++i) {
        page->pos[i] = pos[i];
        page->kind[i] = kind[i];
    }
    page->map = map;
    page->fog_epoch = frontier_fog_epoch;
    page->clear_generation = gfx_clear_generation((u8)index);
    frontier_field_marks = page->dirty;
    return mode;
}

/* The building pass. On a full repaint it is draw_map()'s loop: every
 * building in slot order, with the far arc of the selected building before
 * its art and the overlay after it. Over a restored background only the
 * selected and unfinished buildings are drawn; later building art that
 * meets them, or meets art replayed for them, is drawn again so it stays on
 * top, as in the full loop. Their arcs and overlays are marks. */
static void
frontier_field_buildings(int full)
{
    const FrontierFieldPage *page = &frontier_field_pages[gfx_backbuffer_index() & 1u];
    for (int i = 0; i < MAX_BUILDINGS; i++) {
        if (!b[i].alive) continue;
        int selected = i == selected_building;
        int special = selected || b[i].under_construction;
        if (!special && !full) continue;
        if (selected) draw_building_far_arc(&b[i]);
        draw_building_art(&b[i]);
        if (!special) continue;
        draw_building_overlay(&b[i]);
        /* The ring, meter, mark and frame of draw_building_overlay(). */
        int x = b[i].x - camx, y = b[i].y - camy + 12;
        int x0 = x - 16, y0 = y - 16, x1 = x + 17, y1 = y + 24;
        frontier_field_mark(x0, y0, x1, y1);
        if (full) continue;
        u32 touched[FRONTIER_FIELD_BANDS];
        for (int band = 0; band < FRONTIER_FIELD_BANDS; ++band) touched[band] = 0;
        int k = FRONTIER_FIELD_BUILDING0 + i;
        frontier_field_mask_rect(touched, x0, y0, x1, y1);
        if (page->kind[k]) {
            int a0, b0, a1, b1;
            frontier_field_static_box(k, page->pos[k], &a0, &b0, &a1, &b1);
            frontier_field_mask_rect(touched, a0, b0, a1, b1);
        }
        frontier_field_replay(touched, page->pos, page->kind, k + 1);
    }
}

/* Marks for draw_map()'s interface layer: the order ping and cursor of
 * field_ui_draw_cursor(), the build-site ghost and its line, the box
 * selection frame and the command menu panel. */
static void
frontier_field_mark_ui(int x, int y)
{
    frontier_field_mark(x - 10, y - 10, x + 11, y + 11);
    if (ping_life) {
        int r = 3 + ping_life / 2, px = ping_x - camx, py = ping_y - camy + 12;
        frontier_field_mark(px - r - 1, py - r / 2 - 2, px + r + 2, py + r / 2 + 3);
    }
    if (mode == MODE_BUILD && box_state != 2) {
        int sx = ui_site_x - camx, sy = ui_site_y - camy + 12;
        frontier_field_mark(sx - 14, sy - 11, sx + 15, sy + 12);
        frontier_field_mark(x < sx ? x : sx, y < sy ? y : sy, (x < sx ? sx : x) + 1, (y < sy ? sy : y) + 1);
    }
    if (box_state == 2) {
        int left = (box_anchor_x < box_end_x ? box_anchor_x : box_end_x) - camx;
        int top = (box_anchor_y < box_end_y ? box_anchor_y : box_end_y) - camy + 12;
        int right = left + FAST_ABS(box_anchor_x - box_end_x) + 1;
        int bottom = top + FAST_ABS(box_anchor_y - box_end_y) + 1;
        frontier_field_mark(left, top, right, top + 1);
        frontier_field_mark(left, bottom - 1, right, bottom);
        frontier_field_mark(left, top, left + 1, bottom);
        frontier_field_mark(right - 1, top, right, bottom);
    }
    if (menu_open) {
        int count = frontier_menu_count(ui_worker), wide = count > MENU_STOP + 1;
        frontier_field_mark(wide ? 108 : 118, 14, 238, 14 + 6 + count * 9);
    }
}

/* Pause and result panels and full-screen pages are not recorded. */
static inline void
frontier_field_frame_end(int tracked)
{
    if (!tracked) frontier_field_pages[gfx_backbuffer_index() & 1u].valid = 0;
    frontier_field_marks = 0;
}
