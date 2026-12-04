/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_CAMPAIGN_SESSION_H
#define FRONTIER_CAMPAIGN_SESSION_H

#include "frontier_campaign_menu.h"

static struct {
    int map, bots, team;
    u8 human, cpu[3];
} frontier_campaign_lobby;

static void
frontier_campaign_open(void)
{
    frontier_campaign_lobby.map = original_skirmish_map;
    frontier_campaign_lobby.bots = skirmish_bots;
    frontier_campaign_lobby.team = frontier_cpu_team;
    frontier_campaign_lobby.human = frontier_human_faction;
    memcpy(frontier_campaign_lobby.cpu, frontier_cpu_faction, sizeof(frontier_cpu_faction));
    frontier_campaign_selected = frontier_campaign_completed < FRONTIER_CAMPAIGN_MISSION_COUNT
        ? (int)frontier_campaign_completed : FRONTIER_CAMPAIGN_MISSION_COUNT - 1;
}

static void
frontier_campaign_close(void)
{
    original_skirmish_map = frontier_campaign_lobby.map;
    skirmish_bots = frontier_campaign_lobby.bots;
    frontier_cpu_team = frontier_campaign_lobby.team;
    frontier_human_faction = frontier_campaign_lobby.human;
    memcpy(frontier_cpu_faction, frontier_campaign_lobby.cpu, sizeof(frontier_cpu_faction));
    frontier_campaign_selected = -1;
}

static void
frontier_campaign_title_input(u16 pressed)
{
    if (pressed & KEY_B) frontier_campaign_close();
    else if (pressed & KEY_A) {
        if (frontier_campaign_menu_unlocked(frontier_campaign_selected, frontier_campaign_completed))
            init_state();
    } else {
        frontier_campaign_selected = frontier_campaign_menu_move(frontier_campaign_selected, pressed);
    }
}

static void
frontier_campaign_return(void)
{
    screen = SCREEN_TITLE;
    won = lost = 0;
}

static void
frontier_campaign_pause_input(u16 pressed)
{
    if (pressed & KEY_A) screen = SCREEN_PLAY;
    else if (pressed & KEY_R) init_state();
    else if (pressed & KEY_B) frontier_campaign_return();
}

static int
frontier_campaign_has_next(void)
{
    return frontier_campaign_selected + 1 < (int)FRONTIER_CAMPAIGN_MISSION_COUNT;
}

static void
frontier_campaign_result_input(u16 pressed)
{
    if (pressed & KEY_A) {
        if (!won) init_state();
        else if (frontier_campaign_has_next()) {
            ++frontier_campaign_selected;
            init_state();
        } else {
            frontier_campaign_return();
        }
    } else if (pressed & KEY_B) {
        frontier_campaign_return();
    }
}

static void
frontier_campaign_record_result(void)
{
    if (won && !lost && frontier_campaign_selected >= 0 &&
        (unsigned)frontier_campaign_selected == frontier_campaign_completed) {
        ++frontier_campaign_completed;
        frontier_campaign_progress_save(SC_FRONTIER_FACTION, frontier_campaign_completed);
    }
}

#endif
