/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Differential oracle for the Frontier terrain-only painter. */
#include <stdio.h>
#include <stdlib.h>
#include "../starcraft/game.c"

static u8 expected[240 * 160];
static unsigned rng = 1;
static unsigned next_random(void) { rng = rng * 1664525u + 1013904223u; return rng; }

static void scalar(int col0, int row0, int col1, int row1)
{
    for (int row = row0; row < row1; ++row)
        for (int col = col0; col < col1; ++col) {
            int idx = col + row * MAP_COLS;
            if (!SC64_GRID_GET(visible, idx) && !SC64_GRID_GET(explored, idx)) continue;
            int x = col * 16 - camx, y = 12 + row * 16 - camy;
            if (x >= 240 || x + 16 <= 0 || y >= 120 || y + 16 <= 12) continue;
            if (!SC64_GRID_GET(visible, idx)) gfx_rect(x, y, 16, 16, C_FOG);
            else if (terrain_blocked(col, row)) {
                gfx_rect(x, y, 16, 16, C_STONE);
                gfx_line(x + 2, y + 11, x + 7, y + 5, C_SILVER);
                gfx_line(x + 7, y + 5, x + 13, y + 10, C_DIRT);
            } else gfx_rect(x, y, 16, 16, C_GRASS);
        }
}

/* Render with the former full clear as the reference. Poison the candidate
 * backbuffer to catch any uncovered row, even on an already used page. */
static int check_render_coverage(void)
{
    const int scenes[] = {
        SCREEN_TITLE, SCREEN_PLAY, SCREEN_PAUSE, SCREEN_PLAY,
        SCREEN_RESULT, SCREEN_PLAY, SCREEN_TITLE, SCREEN_PLAY
    };
    const int views[][2] = {{120, 54}, {WORLD_W - 120, WORLD_H - 54}, {187, 193}};
    for (int map = 0; map < ORIGINAL_MAP_COUNT; ++map) {
        game_init();
        original_skirmish_map = map;
        game_update(KEY_A, KEY_A);
        for (unsigned scene = 0; scene < sizeof(scenes) / sizeof(scenes[0]); ++scene) {
            screen = scenes[scene];
            for (unsigned view = 0; view < sizeof(views) / sizeof(views[0]); ++view) {
                minerals += (int)view;
                gas += 1;
                supply_used += 1;
                supply_cap += 2;
#ifndef SC64_DEATH_VFX_DISABLED
                if (screen == SCREEN_RESULT) {
                    result_outro_end_set(SC64_RESULT_OUTRO_MAX);
                    result_outro_set(SC64_RESULT_OUTRO_MAX +
                                     (view ? SC64_RESULT_PANEL_OPEN : 0));
                }
#endif
                cx = views[view][0];
                cy = views[view][1];
                gfx_begin(C_BLACK);
                if (screen == SCREEN_TITLE) draw_title();
                else {
                    draw_map();
                    draw_hud_resources();
                    draw_hud_commands();
                    draw_minimap();
                    if (screen == SCREEN_PAUSE) draw_pause();
                    if (screen == SCREEN_RESULT) draw_result_screen();
                }
                for (int y = 0; y < 160; ++y)
                    for (int x = 0; x < 240; ++x)
                        expected[y * 240 + x] = gfx_test_pixel(x, y);
                gfx_begin(C_PURPLE);
                for (int pass = 0; pass < 4; ++pass) {
                    game_render();
                    for (int y = 0; y < 160; ++y)
                        for (int x = 0; x < 240; ++x)
                            if (gfx_test_pixel(x, y) != expected[y * 240 + x]) {
                                fprintf(stderr, "frame mismatch map=%d scene=%u view=%u pixel=%d,%d\n",
                                        map, scene, view, x, y);
                                return 0;
                            }
                }
            }
        }
    }
    return 1;
}

int main(void)
{
    gba_init();
    for (int map = 0; map < ORIGINAL_MAP_COUNT; ++map) {
        original_skirmish_map = map;
        for (int sample = 0; sample < 256; ++sample) {
            for (int i = 0; i < MAP_COLS * MAP_ROWS; ++i) {
                unsigned state = next_random() >> 30;
                SC64_GRID_SET(visible, i, state == 2 || state == 3);
                SC64_GRID_SET(explored, i, state != 0);
            }
            /* Exercise both edges, interior positions and every pixel phase. */
            int phase = sample & 15;
            camx = sample & 16 ? MAP_COLS * 16 - 240 - phase : phase + ((sample & 32) ? 160 : 0);
            camy = sample & 64 ? MAP_ROWS * 16 - 108 - phase : phase + ((sample & 128) ? 160 : 0);
            int col0 = limit(camx / 16, 0, MAP_COLS - 1);
            int col1 = limit((camx + 240) / 16 + 1, 0, MAP_COLS);
            int row0 = limit(camy / 16, 0, MAP_ROWS - 1);
            int row1 = limit((camy + 108) / 16 + 1, 0, MAP_ROWS);
            gfx_begin(37);
#ifdef SC_FRONTIER_TERRAIN_BANDS
            gfx_fill_rows(12, 108, C_BLACK);
#endif
            scalar(col0, row0, col1, row1);
            for (int y = 0; y < 160; ++y) for (int x = 0; x < 240; ++x) {
#ifdef SC_FRONTIER_TERRAIN_BANDS
                expected[y * 240 + x] = y >= 12 && y < 120 ? gfx_test_pixel(x, y) : 37;
#else
                expected[y * 240 + x] = gfx_test_pixel(x, y);
#endif
            }
            gfx_begin(37);
            frontier_draw_terrain(col0, row0, col1, row1);
            for (int y = 0; y < 160; ++y) for (int x = 0; x < 240; ++x)
                if (gfx_test_pixel(x, y) != expected[y * 240 + x]) {
                    fprintf(stderr, "terrain mismatch map=%d sample=%d pixel=%d,%d\n", map, sample, x, y);
                    return 1;
                }
        }
    }
    if (!check_render_coverage()) return 1;
    puts("Frontier terrain spans and whole-frame coverage match their references");
    return 0;
}
