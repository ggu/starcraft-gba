/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC64_PARITY_MENU_H
#define SC64_PARITY_MENU_H

/* Host only. Inspect the presented colors, not the back page or the draw
 * calls. Nothing leaves the process except the selected catalog id. */
static u16 menu_rgb[240*160];

static int menu_pixels(int x, int y, int w, int h, const u8 *art, int stride, const u16 *palette)
{
    int visible = 0;
    gfx_host_frame_rgb(menu_rgb);
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            int index = art[j*stride+i];
            if (!index) continue;
            if (index < 32 || menu_rgb[(y+j)*240+x+i] != palette[index-32]) return 0;
            if (palette[index-32]) ++visible;
        }
    }
    return visible > 10;
}

#ifdef SC64_MENU_CONSOLE
/* Check both the highlight and the shaded face, away from the button rails. */
static int menu_lettering(int row, int selected)
{
    int bright = 0, shaded = 0;
    int index = (selected ? 248 : 252) - 32;
    for (int y = 6+18*row; y < 14+18*row; ++y) {
        for (int x = 83; x < 156; ++x) {
            u16 color = menu_rgb[y*240+x];
            bright += color == sc64_menu_palette[index];
            shaded += color == sc64_menu_palette[index+1];
        }
    }
    return bright >= 10 && shaded >= 10;
}

static int menu_actor(void)
{
#if SC64_CAMPAIGN_RACE == 0
    const u8 *frames = sc64_stage_terran;
#elif SC64_CAMPAIGN_RACE == 1
    const u8 *frames = sc64_stage_zerg;
#else
    const u8 *frames = sc64_stage_protoss;
#endif
    /* HOME updates 1 and 3 must show different complete poses, including
     * the dim pilots. The control hints begin at row 149. */
    const u8 *next = frames+98*240;
    return memcmp(frames, next, 87*240) != 0 &&
           menu_pixels(0,62,240,87,race_front.ticks == 1 ? frames : next,240,sc64_menu_palette);
}
#endif

static int pr_check_menu(int chapter)
{
#define MENU_CHECK(condition, message) do { if (!(condition)) { \
    fprintf(stderr, "chapter %d: %s\n", chapter, message); return 1; } } while (0)
    static const u8 *const scenes[] = { sc64_menu_terran, sc64_menu_zerg, sc64_menu_protoss };
    const u8 *scene = scenes[SC64_CAMPAIGN_RACE];
    MENU_CHECK(chapter >= 1 && chapter <= 10, "chapter out of bounds");
    gba_init();
    game_init();
    pr_update(0);
    MENU_CHECK(screen == SCREEN_TITLE && race_front.page == SC_FRONT_HOME && !race_front.row, "HOME");
#ifdef SC64_MENU_CONSOLE
    MENU_CHECK(menu_actor(), "title actor");
    MENU_CHECK(menu_lettering(0, 1) && menu_lettering(1, 0), "Campaign lettering");
    MENU_CHECK(menu_pixels(5,47,66,13,sc64_menu_logo,66,sc64_menu_palette), "wordmark");
    MENU_CHECK(menu_pixels(67,5,8,12,sc64_menu_pointer,8,sc64_menu_palette), "Campaign pointer");
#else
    MENU_CHECK(menu_pixels(0,32,64,100,scene+32*240,240,sc64_menu_palette), "HOME backdrop");
#endif
    pr_press(KEY_DOWN);
    MENU_CHECK(race_front.row == 1, "Custom Game");
#ifdef SC64_MENU_CONSOLE
    MENU_CHECK(menu_actor(), "animated pose");
    MENU_CHECK(menu_lettering(1, 1) && menu_lettering(0, 0), "Custom Game lettering");
    MENU_CHECK(menu_pixels(67,23,8,12,sc64_menu_pointer,8,sc64_menu_palette), "Custom Game pointer");
#endif
    pr_press(KEY_UP);
    pr_press(KEY_A);
    int page = (chapter-1)/2, row = (chapter-1)%2;
    for (int i = 0; i < page; ++i) pr_press(KEY_RIGHT);
    if (row) pr_press(KEY_DOWN);
    MENU_CHECK(race_front.page == SC_FRONT_MISSION && race_front.row == row &&
               race_front.mission_page == page, "mission selection");
    MENU_CHECK(menu_pixels(0,32,64,100,scene+32*240,240,sc64_menu_palette), "faction backdrop");
#ifdef SC64_MENU_CONSOLE
    MENU_CHECK(menu_pixels(93,55+46*row,8,12,sc64_menu_pointer,8,sc64_menu_palette), "mission pointer");
#endif
    pr_press(KEY_A);
    int mission = race_front.mission;
    const Sc64MissionInfo *info = sc64_catalog_get(mission);
    MENU_CHECK(race_front.page == SC_FRONT_BRIEFING && info && info->chapter == chapter, "briefing");
    for (int i = 0; i < 12; ++i) pr_update(0);
    MENU_CHECK(menu_pixels(0,130,240,11,sc64_briefing_background+130*240,240,
                           sc64_briefing_palette), "briefing fade");
    const Sc64BriefingPage *first = race_front_briefing_page();
    MENU_CHECK(first && first->portrait < SC64_BRIEFING_PORTRAIT_COUNT, "briefing page");
    if (first->portrait >= 0)
        MENU_CHECK(menu_pixels(12,23,40,38,sc64_briefing_portraits[first->portrait],40,
                               sc64_briefing_palette), "portrait");
    pr_press(KEY_B);
    MENU_CHECK(race_front.page == SC_FRONT_MISSION && race_front.row == row &&
               race_front.mission_page == page, "Back lost selection");
    MENU_CHECK(menu_pixels(0,32,64,100,scene+32*240,240,sc64_menu_palette), "restored palette");
    pr_press(KEY_A);
    pr_update(KEY_START);
    MENU_CHECK(screen == SCREEN_PLAY && !race_mode && race_selected_mission == mission, "deployment");
#ifdef SC64_MENU_CONSOLE
    printf("%d animated\n", mission);
#else
    printf("%d still\n", mission);
#endif
    return 0;
#undef MENU_CHECK
}
#endif
