/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What each frame draws over the Frontier field background, recorded per
 * display page as a mask of 8-by-8 cells (see frontier_field_cache.h). The
 * painters of units, effects and mission marks call these. */
#ifndef FRONTIER_FIELD_MARKS_H
#define FRONTIER_FIELD_MARKS_H
#if defined(SC_FRONTIER_FIELD_CACHE) && defined(SC_ORIGINAL_SKIRMISH) && !defined(SC64_IMPORTED_MISSION)
#define FRONTIER_FIELD_MARKING 1
enum {
    FRONTIER_FIELD_TOP = 12,
    FRONTIER_FIELD_BOTTOM = 120,
    FRONTIER_FIELD_BANDS = 14,      /* rows 12..119 in bands of 8 */
};
_Static_assert(FRONTIER_FIELD_TOP + 8 * FRONTIER_FIELD_BANDS >= FRONTIER_FIELD_BOTTOM,
               "Field bands cover the playfield");

/* The mask of the page being drawn, or none outside a recorded frame. */
static u32 *frontier_field_marks;

/* Mark the clipped half-open rectangle [x0, x1) x [y0, y1) in a mask. */
static void
frontier_field_mask_rect(u32 *mask, int x0, int y0, int x1, int y1)
{
    if (x0 < 0) x0 = 0;
    if (x1 > 240) x1 = 240;
    if (y0 < FRONTIER_FIELD_TOP) y0 = FRONTIER_FIELD_TOP;
    if (y1 > FRONTIER_FIELD_BOTTOM) y1 = FRONTIER_FIELD_BOTTOM;
    if (x0 >= x1 || y0 >= y1) return;
    u32 bits = (2u << ((unsigned)(x1 - 1) >> 3)) - (1u << ((unsigned)x0 >> 3));
    int last = (y1 - 1 - FRONTIER_FIELD_TOP) >> 3;
    for (int band = (y0 - FRONTIER_FIELD_TOP) >> 3; band <= last; ++band) mask[band] |= bits;
}

static int
frontier_field_mask_meets(const u32 *mask, int x0, int y0, int x1, int y1)
{
    if (x0 < 0) x0 = 0;
    if (x1 > 240) x1 = 240;
    if (y0 < FRONTIER_FIELD_TOP) y0 = FRONTIER_FIELD_TOP;
    if (y1 > FRONTIER_FIELD_BOTTOM) y1 = FRONTIER_FIELD_BOTTOM;
    if (x0 >= x1 || y0 >= y1) return 0;
    u32 bits = (2u << ((unsigned)(x1 - 1) >> 3)) - (1u << ((unsigned)x0 >> 3));
    int last = (y1 - 1 - FRONTIER_FIELD_TOP) >> 3;
    for (int band = (y0 - FRONTIER_FIELD_TOP) >> 3; band <= last; ++band)
        if (mask[band] & bits) return 1;
    return 0;
}

/* Overlays call this with what they may cover, in screen pixels. */
static void
frontier_field_mark(int x0, int y0, int x1, int y1)
{
    if (frontier_field_marks) frontier_field_mask_rect(frontier_field_marks, x0, y0, x1, y1);
}
#define FRONTIER_FIELD_MARK_RECT(x, y, w, h) \
    frontier_field_mark((x), (y), (x) + (w), (y) + (h))

#else
#define FRONTIER_FIELD_MARK_RECT(x, y, w, h) ((void)0)
#endif
#endif
