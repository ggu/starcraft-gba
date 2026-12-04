/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t u8;
#ifdef TEST_PACKED
#define SC64_ROUTE_GRID_CELLS_PER_BYTE 8
#define SC64_GRID_SET(g,c,v) do { unsigned m=1u<<((c)&7); if (v) (g)[(c)>>3] |= m; else (g)[(c)>>3] &= ~m; } while(0)
#define SC64_GRID_GET(g,c) (((g)[(c)>>3] >> ((c)&7)) & 1)
#define ACTIVE (4096/8)
#else
#define SC64_GRID_SET(g,c,v) ((g)[c]=(v)!=0)
#define SC64_GRID_GET(g,c) ((g)[c]!=0)
#define ACTIVE 4096
#endif
#include "../starcraft/sc64_outpost_grid.h"
int main(void)
{
    u8 grid[ACTIVE + 128];
    memset(grid, 0xa5, sizeof grid);
    sc64_outpost_grid_seed(grid);
    for (int row=0; row<64; row++) for (int col=0; col<64; col++) {
        int original = (col==31 && row>3 && row<60 && !(row>=14 && row<=18) && !(row>=45 && row<=49)) ||
                       (row==31 && col>3 && col<60 && !(col>=14 && col<=18) && !(col>=45 && col<=49));
        assert(sc64_outpost_blocked(col,row) == original);
        assert(SC64_GRID_GET(grid,col+row*64) == !original);
    }
    for (int i=ACTIVE;i<(int)sizeof grid;i++) assert(grid[i]==0xa5);
    puts("Outpost all 4096 cells and inactive storage: PASS");
}
