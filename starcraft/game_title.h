/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Title rendering for the active cartridge profile. */
static void
draw_title(void)
{
#ifdef SC_FRONTIER_FACTION
    if (frontier_campaign_selected >= 0)
        frontier_campaign_menu_draw(frontier_campaign_selected, frontier_campaign_completed);
    else
        frontier_title_draw();
    return;
#elif defined(SC_ORIGINAL_SKIRMISH)
    gfx_fill_rows(0, 160, C_BLACK);
    gfx_rect(16, 16, 208, 128, C_PANEL);
    gfx_frame(16, 16, 208, 128, C_CYAN);
    gfx_text(38, 28, "FRONTIER SKIRMISH", C_GOLD);
    gfx_text(30, 54, "MAP", C_WHITE);
    gfx_text(78, 54, original_skirmish_maps[original_skirmish_map].title, C_HIGHLIGHT);
    gfx_text(30, 75, "COMPUTER OPPONENTS", C_WHITE);
    gfx_num(160, 75, skirmish_bots, C_HIGHLIGHT);
    gfx_text(30, 96, "LEFT/RIGHT MAP  UP/DOWN AI", C_CYAN);
    gfx_text(30, 113, "A START   B LOAD SAVE", C_CYAN);
    if (title_notice) gfx_text(30, 127, "NO SAVED MATCH", C_RED);
    return;
#endif
#ifdef SC64_RACES
    sc64_frontend_draw();return;
#endif
#ifdef SC_DEFAULT_UI
    field_ui_draw_title();
    return;
#endif
    gfx_fill_rows(0, 160, C_BLACK);
    gfx_rect(15, 18, 210, 124, C_PANEL);
    gfx_frame(15, 18, 210, 124, C_CYAN);
    gfx_text(45, 32, "STARCRAFT", C_GOLD);
#ifdef SC64_RACES
    gfx_text(45,45,race_mode?"THREE RACE SKIRMISH":"ZERG / PROTOSS",C_WHITE);
#elif defined(SC64_TERRAN_CAMPAIGN)
    gfx_text(45, 45, "TERRAN CAMPAIGN", C_WHITE);
#elif defined(SC64_BACKWATER)
    gfx_text(30, 45, "BACKWATER STATION", C_WHITE);
#elif defined(SC64_SKIRMISH)
    gfx_text(48, 45, "TERRAN SKIRMISH", C_WHITE);
#elif defined(SC64_IMPORTED_MISSION)
	 gfx_text(39, 45, "THE WASTELAND", C_WHITE);
#else
    gfx_text(39, 45, "TERRAN OUTPOST", C_WHITE);
#endif
    gfx_rect(54, 59, 132, 28, C_DIRT);
    gfx_diamond(83, 72, 14, 8, C_ZERG);
    gfx_rect(135, 67, 16, 12, C_TERRAN);
    gfx_line(95, 73, 133, 73, C_GOLD);
#ifdef SC64_RACES
    if(race_mode) {
        gfx_text(28,94,sc64_race_names[race_human],C_GOLD);gfx_num(159,94,race_bots,C_WHITE);
        gfx_text(28,105,"LEFT/RIGHT RACE UP/DN AI",C_CYAN);
    } else {gfx_text(28,94,sc64_race_maps[race_selected_mission].title,C_WHITE);gfx_text(28,105,"UP/DOWN SELECT MISSION",C_CYAN);}
    gfx_text(28,116,"SELECT MODE  A START B LOAD",C_CYAN);
#elif defined(SC64_TERRAN_CAMPAIGN)
    gfx_text(28, 94, sc64_campaign_maps[campaign_mission].title, C_WHITE);
    gfx_text(28, 105, campaign_mission ? "DESTROY INFESTED BASE" : "FIND JIM RAYNOR", C_GOLD);
    gfx_text(28, 116, "UP/DN SELECT A START B LOAD", C_CYAN);
#elif defined(SC64_BACKWATER)
    gfx_text(28, 94, "DESTROY THE INFESTED BASE", C_WHITE);
    gfx_text(28, 105, "JIM RAYNOR MUST SURVIVE", C_GOLD);
    gfx_text(28, 116, "A START  B LOAD", C_CYAN);
#elif defined(SC64_SKIRMISH)
    gfx_text(28, 94, "COMPUTER OPPONENTS", C_WHITE);
    gfx_num(148, 94, skirmish_bots, C_GOLD);
    gfx_text(28, 105, "UP/DOWN CHOOSE 1 TO 3", C_CYAN);
    gfx_text(28, 116, "A START  B LOAD", C_CYAN);
#elif defined(SC64_IMPORTED_MISSION)
	 gfx_text(35, 101, "FIND JIM RAYNOR", C_WHITE);
	 gfx_text(35, 112, "BUILD UP THE OUTPOST", C_CYAN);
#else
	 gfx_text(35, 101, "A NEW MISSION", C_WHITE);
    gfx_text(35, 112, "B LOAD SAVE", C_CYAN);
#endif
    gfx_text(35, 126, "GBA RTS PROTOTYPE", C_DIM);
}
