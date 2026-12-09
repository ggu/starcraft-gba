/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include "../starcraft/game.c"

static u8 expected[240 * 160];

static int body_check(void)
{
    static const int x_positions[] = {-5,-3,0,1,2,3,4,7,101,102,103,104,232,235,236,237,238,239,240,244};
    static const int y_positions[] = {-3,0,12,48,118,119,120,156,159,162};
    for (int group=0; group<4; ++group)
        for (int hostile=0; hostile<2; ++hostile)
            for (unsigned i=0; i<sizeof x_positions/sizeof *x_positions; ++i)
                for (unsigned j=0; j<sizeof y_positions/sizeof *y_positions; ++j) {
                    int x=x_positions[i], y=y_positions[j], col=hostile?C_ZERG:C_TERRAN;
                    gfx_begin(C_PURPLE);
                    if (i & 1u) gfx_set_clip_y(12, 120);
                    if (group < 3) frontier_fighter_glyph(group,x,y,col);
                    else {
                        gfx_rect(x-3,y-2,7,5,col);
                        gfx_pixel(x+2,y-3,C_SILVER);
                        gfx_pixel(x-3,y+3,C_GOLD);
                    }
                    for (int row=0; row<160; ++row)
                        for (int px=0; px<240; ++px) expected[row*240+px]=gfx_test_pixel(px,row);
                    gfx_begin(C_PURPLE);
                    if (i & 1u) gfx_set_clip_y(12, 120);
                    frontier_draw_body(group,x,y,hostile);
                    for (int row=0; row<160; ++row)
                        for (int px=0; px<240; ++px)
                            if (expected[row*240+px]!=gfx_test_pixel(px,row)) return 0;
                    gfx_end();
                }
    return 1;
}

static int vital_check(void)
{
    int palette[3][2]={{C_RED,C_RED_DARK},{C_GOLD,C_GOLD_DARK},{C_GREEN,C_GREEN_DARK}};
    for (int band=0;band<3;++band)
        for (int fill=0;fill<5;++fill)
            for (int x=36;x<40;++x) {
                gfx_begin(C_PURPLE);
                vital_rect(x,16,13,4,C_BLACK);
                vital_strip(x,17,13,fill*3,palette[band][0],palette[band][1]);
                for (int row=15;row<21;++row)
                    for (int px=x-4;px<x+17;++px) expected[row*240+px]=gfx_test_pixel(px,row);
                gfx_begin(C_PURPLE);
                gfx_frontier_unit_vitals(x,16,band,fill);
                for (int row=15;row<21;++row)
                    for (int px=x-4;px<x+17;++px)
                        if (expected[row*240+px]!=gfx_test_pixel(px,row)) return 0;
            }
    return 1;
}

static int meter_check(void)
{
    static const int maximums[] = {32, 40, 60, 85, 100, 115};
    for (unsigned index = 0; index < sizeof maximums / sizeof *maximums; ++index) {
        int maximum = maximums[index];
        for (int hp = -1; hp <= maximum + 1; ++hp) {
            for (int x = 36; x < 40; ++x) {
                gfx_begin(C_PURPLE);
                draw_actor_vitals(x, 16, 12, hp, maximum, 0, 0, 0, 0);
                for (int row = 15; row < 21; ++row)
                    for (int px = x - 8; px < x + 9; ++px)
                        expected[row * 240 + px] = gfx_test_pixel(px, row);
                gfx_begin(C_PURPLE);
                if (!frontier_draw_unit_meter(x, 16, hp, maximum)) return 0;
                for (int row = 15; row < 21; ++row)
                    for (int px = x - 8; px < x + 9; ++px)
                        if (expected[row * 240 + px] != gfx_test_pixel(px, row)) return 0;
                gfx_end();
            }
        }
    }
    gfx_set_clip_y(16, 19);
    if (frontier_draw_unit_meter(36, 16, 35, 85)) return 0;
    gfx_set_clip_y(0, 160);
    return !frontier_draw_unit_meter(5, 16, 35, 85) &&
           !frontier_draw_unit_meter(234, 16, 35, 85) &&
           !frontier_draw_unit_meter(36, 11, 35, 85) &&
           !frontier_draw_unit_meter(36, 117, 35, 85) &&
           !frontier_draw_unit_meter(36, 16, INT32_MAX, 85) &&
           !frontier_draw_unit_meter(36, 16, 35, 0);
}

/* Meters the field clip cuts, against draw_actor_vitals() under the same clip. */
static int clipped_meter_check(void)
{
    static const int maximums[] = {40, 85};
    for (unsigned index = 0; index < 2; ++index)
        for (int hp = -1; hp <= maximums[index] + 1; hp += 3)
            for (int x = 6; x < 234; x += 7)
                for (int top = 4; top < 126; ++top) {
                    if (top > 12 && top < 114) top = 114;
                    gfx_begin(C_PURPLE);
                    gfx_set_clip_y(12, 120);
                    draw_actor_vitals(x, top, 12, hp, maximums[index], 0, 0, 0, 0);
                    for (int row = 0; row < 160; ++row)
                        for (int px = 0; px < 240; ++px) expected[row * 240 + px] = gfx_test_pixel(px, row);
                    gfx_begin(C_PURPLE);
                    gfx_set_clip_y(12, 120);
                    if (!frontier_draw_unit_meter(x, top, hp, maximums[index]) &&
                        !frontier_unit_meter_rows(x, top, hp, maximums[index])) return 0;
                    for (int row = 0; row < 160; ++row)
                        for (int px = 0; px < 240; ++px)
                            if (expected[row * 240 + px] != gfx_test_pixel(px, row)) {
                                fprintf(stderr, "clipped meter x=%d top=%d hp=%d pixel %d,%d\n",
                                        x, top, hp, px, row);
                                return 0;
                            }
                    gfx_set_clip_y(0, 160);
                    gfx_end();
                }
    return !frontier_unit_meter_rows(5, 116, 35, 85) && !frontier_unit_meter_rows(234, 116, 35, 85);
}

int main(void)
{
    gba_init();
    if (!body_check() || !vital_check() || !meter_check() || !clipped_meter_check()) return 1;
    puts("Packed Frontier bodies and vital bars match independent primitive raster");
    return 0;
}
