/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_CAMPAIGN_MENU_H
#define FRONTIER_CAMPAIGN_MENU_H

static int
frontier_campaign_menu_unlocked(int mission, unsigned completed)
{
    return (unsigned)mission < FRONTIER_CAMPAIGN_MISSION_COUNT &&
        (unsigned)mission <= completed;
}

static int
frontier_campaign_menu_move(int mission, u16 pressed)
{
    if (!(pressed & (KEY_UP | KEY_DOWN))) return mission;
    int direction = (pressed & KEY_DOWN) ? 1 : FRONTIER_CAMPAIGN_MISSION_COUNT - 1;
    return (mission + direction) % FRONTIER_CAMPAIGN_MISSION_COUNT;
}

static void
frontier_campaign_menu_draw(int selected, unsigned completed)
{
    gfx_fill_rows(0, 160, C_BLACK);
    gfx_rect(12, 8, 216, 144, C_PANEL);
    gfx_frame(12, 8, 216, 144, C_CYAN);
    gfx_text(25, 17, "FRONTIER CAMPAIGN", C_GOLD);
    gfx_text(25, 31, frontier_faction_profiles[SC_FRONTIER_FACTION].name, C_CYAN);

    enum { visible = 3 };
    int first = limit(selected - 1, 0, FRONTIER_CAMPAIGN_MISSION_COUNT - visible);
    for (int row = 0; row < visible; ++row) {
        int mission = first + row;
        const FrontierCampaignMission *entry = frontier_campaign_mission(mission);
        int y = 46 + row * 26;
        int focused = selected == mission;
        int unlocked = frontier_campaign_menu_unlocked(mission, completed);
        int complete = (unsigned)mission < completed;
        int title_color = unlocked ? C_WHITE : C_DIM;
        int status_color = complete ? C_GREEN : unlocked ? C_CYAN : C_DIM;

        if (focused) {
            gfx_frame(19, y - 3, 202, 24, C_CYAN);
            gfx_text(24, y, ">", C_HIGHLIGHT);
            if (unlocked) title_color = C_HIGHLIGHT;
        }
        gfx_text(35, y, entry->title, title_color);
        gfx_text(161, y, complete ? "COMPLETE" : unlocked ? "READY" : "LOCKED",
                 status_color);
        gfx_text(35, y + 10, entry->objective, unlocked ? C_WHITE : C_DIM);
    }

    gfx_text(25, 122, "UP/DOWN MISSION", C_CYAN);
    gfx_text(25, 136, frontier_campaign_menu_unlocked(selected, completed)
             ? "A DEPLOY  B BACK" : "FINISH PRIOR MISSION  B BACK", C_CYAN);
}

static void
frontier_campaign_pause_draw(int mission)
{
    const FrontierCampaignMission *entry = frontier_campaign_mission(mission);
    gfx_rect(20, 25, 200, 103, C_PANEL);
    gfx_frame(20, 25, 200, 103, C_CYAN);
    gfx_text(32, 35, entry->title, C_GOLD);
    gfx_text(32, 49, entry->objective, C_WHITE);
    if (mission == FRONTIER_RELAY_MISSION)
        gfx_text(32, 60, "MARKED SITE / HOLD 30 SEC", C_DIM);
    else if (mission == FRONTIER_EXPANSION_MISSION)
        gfx_text(32, 60, "DELIVER 32 ORE AT EAST BASE", C_DIM);
    else if (mission == FRONTIER_SPLIT_MISSION)
        gfx_text(32, 60, "GUARD BOTH MARKERS / 14 SEC", C_DIM);
    else if (mission == FRONTIER_EVAC_MISSION)
        gfx_text(32, 60, "TAGGED ENGINEER TO EAST LIFT", C_DIM);
    else if (mission == FRONTIER_WORKS_MISSION)
        gfx_text(32, 60, "BOTH WORKS DOWN / STOP REBUILD", C_DIM);
    else if (mission == FRONTIER_RELIEF_MISSION)
        gfx_text(32, 60, "IDLE ENGINEER / 2 ORE PER FIX", C_DIM);
    else if (mission == FRONTIER_SIGNAL_MISSION)
        gfx_text(32, 60, "2 IDLE WORKERS / 4 ORE", C_DIM);
    else if (mission == FRONTIER_FINALE_MISSION)
        gfx_text(32, 60, "CLEAR MARK / HOLD / DEFEAT ALL", C_DIM);
    gfx_text(32, 72, "A RESUME      R RESTART", C_CYAN);
    gfx_text(32, 81, "B MISSIONS", C_CYAN);
    gfx_text(32, 104, "D-PAD CURSOR   B COMMAND", C_DIM);
    gfx_text(32, 115, "R ARMY   L HOLD SELECT BOX", C_DIM);
}

static void
frontier_campaign_result_draw(int won, int has_next)
{
    gfx_rect(20, 40, 200, 72, C_PANEL);
    gfx_frame(20, 40, 200, 72, won ? C_GOLD : C_RED);
    gfx_text(32, 51, won ? "MISSION COMPLETE" : "OUTPOST LOST",
             won ? C_GOLD : C_RED);
    const char *status = "DEFEND YOUR COMMAND CENTER";
    if (won) status = has_next ? "NEXT MISSION READY" : "CAMPAIGN COMPLETE";
    else if (frontier_campaign_selected == FRONTIER_RELAY_MISSION &&
             has_building(SIDE, B_COMMAND))
        status = frontier_relay_started ? "RELAY DEPOT DESTROYED" : "RELAY DEADLINE MISSED";
    else if (frontier_campaign_selected == FRONTIER_EXPANSION_MISSION)
        status = "ORIGINAL COMMAND CENTER LOST";
    else if (frontier_campaign_selected == FRONTIER_SPLIT_MISSION &&
             has_building(SIDE, B_COMMAND))
        status = "TWO-FRONT DEADLINE MISSED";
    else if (frontier_campaign_selected == FRONTIER_EVAC_MISSION &&
             has_building(SIDE, B_COMMAND))
        status = frontier_evac_courier_alive() ? "EXTRACTION WINDOW CLOSED" : "COURIER LOST";
    else if (frontier_campaign_selected == FRONTIER_WORKS_MISSION &&
             has_building(SIDE, B_COMMAND))
        status = "WORKS DEADLINE MISSED";
    else if (frontier_campaign_selected == FRONTIER_RELIEF_MISSION &&
             has_building(SIDE, B_COMMAND))
        status = frontier_relief_alive(0) && frontier_relief_alive(1)
            ? "RELIEF WINDOW CLOSED" : "SHELTER LOST";
    else if (frontier_campaign_selected == FRONTIER_SIGNAL_MISSION &&
             has_building(SIDE, B_COMMAND))
        status = frontier_signal_alive(0) && frontier_signal_alive(1)
            ? "SIGNAL WINDOW CLOSED" : "SIGNAL POST LOST";
    else if (frontier_campaign_selected == FRONTIER_FINALE_MISSION &&
             has_building(SIDE, B_COMMAND))
        status = frontier_finale_alive() ? "RELAY WINDOW CLOSED" : "RELAY LOST";
    gfx_text(32, 67, status, C_WHITE);
    gfx_text(32, 88, won ? (has_next ? "A NEXT    B MISSIONS" : "A/B MISSIONS")
                        : "A RETRY   B MISSIONS", C_CYAN);
}

#endif
