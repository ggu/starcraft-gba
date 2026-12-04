/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC64_OUTPOST_GRID_H
#define SC64_OUTPOST_GRID_H

/* Shared scalar rule for the procedural Outpost barrier lines. */
static inline int sc64_outpost_barrier_coordinate(int p)
{
    return p > 3 && p < 60 && !(p >= 14 && p <= 18) &&
           !(p >= 45 && p <= 49);
}
static inline int sc64_outpost_blocked(int col, int row)
{
    return (col == 31 && sc64_outpost_barrier_coordinate(row)) ||
           (row == 31 && sc64_outpost_barrier_coordinate(col));
}
static void sc64_outpost_grid_seed(u8 *grid)
{
#if defined(SC64_ROUTE_GRID_CELLS_PER_BYTE) && SC64_ROUTE_GRID_CELLS_PER_BYTE == 8
    memset(grid, 0xff, 4096 / 8);
#else
    memset(grid, 1, 4096);
#endif
    for (int p = 4; p < 60; ++p) {
        if (!sc64_outpost_barrier_coordinate(p)) continue;
        SC64_GRID_SET(grid, 31 + p * 64, 0);
        SC64_GRID_SET(grid, p + 31 * 64, 0);
    }
}
#endif
