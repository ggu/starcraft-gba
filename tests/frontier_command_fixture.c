/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include "../starcraft/game.c"

static u8 expected[40 * 240];

static void fixture_compare(int state)
{
    camx = viewport_left();
    camy = viewport_top();
    field_ui_refresh();
    gfx_begin(C_BLACK);
    draw_hud_commands();
    draw_minimap();
    for (int y = 120; y < 160; ++y)
        for (int x = 0; x < 240; ++x)
            expected[(y - 120) * 240 + x] = gfx_test_pixel(x, y);

    gfx_begin(C_PURPLE);
    for (int pass = 0; pass < 4; ++pass) {
        game_render();
        for (int y = 120; y < 160; ++y)
            for (int x = 0; x < 240; ++x)
                if (gfx_test_pixel(x, y) != expected[(y - 120) * 240 + x]) {
                    fprintf(stderr, "command mismatch state=%d pass=%d pixel=%d,%d\n", state, pass, x, y);
                    exit(1);
                }
    }
}

/* Populate both pages with the selected group, evict both through temporary
 * panes, then compare both restored pages with independent full rendering. */
static void fixture_group_restore(int worker, int fighter)
{
    clear_selection();
    selected_building = -1;
    u[worker].selected = u[fighter].selected = 1;
    int prior_hp = u[worker].hp;
    u[worker].hp -= 9;
    field_ui_refresh();
    gfx_begin(C_BLACK);
    draw_hud_commands();
    draw_minimap();
    for (int y = 120; y < 160; ++y)
        for (int x = 0; x < 240; ++x)
            expected[(y - 120) * 240 + x] = gfx_test_pixel(x, y);
    u[worker].hp = prior_hp;
    frontier_group_key[1] = 0;

    game_render();
    game_render();
    menu_cursor = MENU_MOVE;
    menu_open = 1;
    game_render();
    game_render();
    if (frontier_group_key[1] != 6 || frontier_group_key[4] != 2) exit(1);
    menu_open = 0;
    mode = MODE_MOVE;
    game_render();
    game_render();
    u[worker].hp -= 9;
    mode = MODE_NORMAL;
    for (int page = 0; page < 2; ++page) {
        game_render();
        for (int y = 120; y < 160; ++y)
            for (int x = 0; x < 240; ++x)
                if (gfx_test_pixel(x, y) != expected[(y - 120) * 240 + x]) {
                    fprintf(stderr, "group restore mismatch page=%d pixel=%d,%d\n", page, x, y);
                    exit(1);
                }
    }
}

int main(void)
{
    gba_init();
    game_init();
    game_update(KEY_A, KEY_A);
    int worker = spawn_unit(SIDE, U_SCV, 500, 500);
    int fighter = spawn_unit(SIDE, U_MARINE, 510, 510);
    int building = spawn_build(SIDE, B_BARRACKS, 550, 550, 0);
    int lab = spawn_build(SIDE, B_ENG_BAY, 580, 580, 0);
    if (worker < 0 || fighter < 0 || building < 0 || lab < 0) return 1;
    cx = 555;
    cy = 555;
    clear_selection();
    fixture_compare(0);
    frame += 30;
    fixture_compare(1);
    u[worker].selected = 1;
    u[worker].order = ORDER_GAS;
    fixture_compare(2);
    u[worker].order = ORDER_MINE;
    u[worker].hp -= 5;
    armor_level = 1;
    fixture_compare(3);
    u[fighter].selected = 1;
    fixture_compare(4);
    u[fighter].hp -= 10;
    fixture_compare(5);
    mode = MODE_MOVE;
    fixture_compare(6);
    mode = MODE_ATTACK;
    fixture_compare(7);
    mode = MODE_BUILD;
    menu = B_BARRACKS;
    minerals = 0;
    fixture_compare(8);
    minerals = 150;
    fixture_compare(9);
    box_state = 2;
    fixture_compare(10);
    box_state = 0;
    mode = MODE_NORMAL;
    menu_open = 1;
    for (menu_cursor = 0; menu_cursor < MENU_COUNT; ++menu_cursor) {
        fixture_compare(11 + menu_cursor);
        minerals = 0;
        gas = 0;
        fixture_compare(21 + menu_cursor);
        minerals = 150;
        gas = 150;
        fixture_compare(31 + menu_cursor);
    }
    menu_open = 0;
    clear_selection();
    selected_building = building;
    b[building].queue_count = 5;
    b[building].queue_head = 3;
    for (int i = 0; i < 5; ++i) b[building].queue[i] = i % 2 ? U_FIREBAT : U_MARINE;
    b[building].queue_progress = 5;
    fixture_compare(41);
    b[building].queue_progress = 50;
    b[building].queue_head = 4;
    b[building].queue_count = 4;
    train_type = U_FIREBAT;
    fixture_compare(42);
    b[building].under_construction = 1;
    b[building].build_progress = 20;
    fixture_compare(43);
    b[building].build_progress = 100;
    fixture_compare(44);
    selected_building = lab;
    armor_research = 100;
    fixture_compare(45);
    weapons_research = 590;
    fixture_compare(46);
    u[worker].x = -900;
    fixture_compare(47);
    u[worker].x = 500;
    fixture_compare(48);
    fixture_group_restore(worker, fighter);
    return 0;
}
