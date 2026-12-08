/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "frontier_sight_masks.h"

_Static_assert((-1 >> 4) == -1, "Sight bounds require arithmetic right shift");

/* A precomputed tile-center footprint for each sub-tile position. Shift
 * and merge the clipped row masks directly into the current sight union. */
static void GBA_HOT __attribute__((noinline))
mark_visible_circle(int x, int y, int radius, int tile_extent)
{
    /* For the three Frontier radii the table fits inside the legacy extent. */
    (void)tile_extent;
    unsigned phase = (unsigned)(y & 15) * 16u + (unsigned)(x & 15);
    const u16 *mask;
    int before, width;
    if (radius == 56) {
        mask = frontier_sight_56[phase];
        before = frontier_sight_56_before;
        width = frontier_sight_56_size;
    } else if (radius == 72) {
        mask = frontier_sight_72[phase];
        before = frontier_sight_72_before;
        width = frontier_sight_72_size;
    } else {
        mask = frontier_sight_112[phase];
        before = frontier_sight_112_before;
        width = frontier_sight_112_size;
    }

    int row = (y >> 4) - before, left = (x >> 4) - before;
    int end = row + width;
    if (end <= 0 || row >= MAP_ROWS || left <= -width || left >= MAP_COLS)
        return;
    if (row < 0) {
        mask -= row;
        row = 0;
    }
    if (end > MAP_ROWS) end = MAP_ROWS;
    u32 *out = frontier_visible_union + 2 * row;
    u32 *const limit = frontier_visible_union + 2 * end;
    if (left < 0) {
        unsigned clip = (unsigned)-left;
        for (; out < limit; out += 2) out[0] |= (u32)*mask++ >> clip;
    } else if (left >= 32) {
        unsigned shift = (unsigned)left - 32u;
        for (; out < limit; out += 2) out[1] |= (u32)*mask++ << shift;
    } else if (left + width <= 32) {
        for (; out < limit; out += 2) out[0] |= (u32)*mask++ << (unsigned)left;
    } else {
        unsigned carry = 32u - (unsigned)left;
        for (; out < limit; out += 2) {
            u32 row_mask = *mask++;
            out[0] |= row_mask << (unsigned)left;
            out[1] |= row_mask >> carry;
        }
    }
}
