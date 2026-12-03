/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_CAMPAIGN_MISSIONS_H
#define FRONTIER_CAMPAIGN_MISSIONS_H

typedef struct {
    const char *title, *objective;
    u8 map, opponent, fighters, guards;
} FrontierCampaignMission;

static const FrontierCampaignMission *
frontier_campaign_mission(unsigned mission)
{
    /* Each cartridge fields its own roster. Guards distinguish a raid
     * from a mobilization and give the forward post a starting garrison. */
    static const FrontierCampaignMission missions[FRONTIER_FACTION_COUNT][FRONTIER_CAMPAIGN_MISSION_COUNT] = {
        {
            {"SHIFT CHANGE", "FIELD 6 RIFLERS", 0, FRONTIER_ROVERS, 6, 0},
            {"BREAK THE LINE", "RAZE EAST BARRACKS", 1, FRONTIER_BULWARK, 9, 2}
        },
        {
            {"FUEL THE RUN", "FIELD 8 SKIMMERS", 1, FRONTIER_FOUNDRY, 8, 0},
            {"DUST RUN", "RAZE EAST BARRACKS", 0, FRONTIER_FOUNDRY, 9, 4}
        },
        {
            {"GATE WATCH", "FIELD 5 WARDENS", 0, FRONTIER_FOUNDRY, 5, 0},
            {"STONE BREACH", "RAZE EAST BARRACKS", 1, FRONTIER_ROVERS, 6, 4}
        }
    };
    return &missions[SC_FRONTIER_FACTION][mission];
}

static void
frontier_campaign_configure(int mission)
{
    const FrontierCampaignMission *setup = frontier_campaign_mission((unsigned)mission);
    original_skirmish_map = setup->map;
    frontier_human_faction = SC_FRONTIER_FACTION;
    skirmish_bots = 1;
    frontier_cpu_team = 0;
    frontier_cpu_faction[0] = setup->opponent;
}

enum { FRONTIER_CAMPAIGN_POST_X = 384, FRONTIER_CAMPAIGN_POST_Y = 160 };

static void
frontier_campaign_spawn(int mission)
{
    const FrontierCampaignMission *setup = frontier_campaign_mission((unsigned)mission);
    spawn_build(SIDE, B_BARRACKS, 160, 112, 0);
    if (!setup->guards) {
        cx = 160;
        cy = 112;
        minerals = setup->fighters * unit_cost(U_MARINE);
    } else {
        spawn_build(ENEMY, B_BARRACKS, FRONTIER_CAMPAIGN_POST_X, FRONTIER_CAMPAIGN_POST_Y, 0);
        for (int i = 0; i < setup->guards; ++i)
            spawn_unit(ENEMY, U_MARINE, FRONTIER_CAMPAIGN_POST_X - 32,
                       FRONTIER_CAMPAIGN_POST_Y - 24 + i * 16);
        cx = 264;
        cy = 160;
        for (int i = 0; i < setup->fighters; ++i)
            spawn_unit(SIDE, U_MARINE, cx - (i % 3) * 16, cy + (i / 3) * 16);
    }
    update_exploration();
}

static void
frontier_campaign_check(int mission)
{
    const FrontierCampaignMission *setup = frontier_campaign_mission((unsigned)mission);
    if (!has_building(SIDE, B_COMMAND)) {
        lost = 1;
        return;
    }
    if (setup->guards) {
        for (int i = 0; i < MAX_BUILDINGS; ++i)
            if (b[i].alive && b[i].owner == ENEMY && b[i].type == B_BARRACKS &&
                b[i].x == FRONTIER_CAMPAIGN_POST_X && b[i].y == FRONTIER_CAMPAIGN_POST_Y)
                return;
        won = 1;
    } else {
        int fighters = 0;
        for (int i = 0; i < MAX_UNITS; ++i)
            if (u[i].alive && u[i].owner == SIDE && u[i].type == U_MARINE &&
                ++fighters == setup->fighters) {
                won = 1;
                return;
            }
    }
}

#endif
