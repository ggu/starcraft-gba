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
            {"BREAK THE LINE", "RAZE EAST BARRACKS", 1, FRONTIER_BULWARK, 9, 2},
            {"FAR SIGNAL", "BUILD AND HOLD A DEPOT", 0, FRONTIER_ROVERS, 8, 5},
            {"EASTERN WORKS", "SUPPLY A SECOND BASE", 1, FRONTIER_ROVERS, 8, 3},
            {"TWO CROSSINGS", "HOLD NORTH AND SOUTH", 1, FRONTIER_ROVERS, 5, 3},
            {"FURNACE LIFT", "EVACUATE THE SEALED CORE", 1, FRONTIER_BULWARK, 9, 3}
        },
        {
            {"FUEL THE RUN", "FIELD 8 SKIMMERS", 1, FRONTIER_FOUNDRY, 8, 0},
            {"DUST RUN", "RAZE EAST BARRACKS", 0, FRONTIER_FOUNDRY, 9, 4},
            {"KEEP THE FREQUENCY", "BUILD AND HOLD A DEPOT", 1, FRONTIER_BULWARK, 10, 5},
            {"NEW GROUND", "SUPPLY A SECOND BASE", 0, FRONTIER_BULWARK, 9, 3},
            {"DIVIDE THE WATCH", "HOLD NORTH AND SOUTH", 0, FRONTIER_BULWARK, 6, 2},
            {"LAST LOAD OUT", "EVACUATE THE SEALED CORE", 1, FRONTIER_FOUNDRY, 10, 3}
        },
        {
            {"GATE WATCH", "FIELD 5 WARDENS", 0, FRONTIER_FOUNDRY, 5, 0},
            {"STONE BREACH", "RAZE EAST BARRACKS", 1, FRONTIER_ROVERS, 6, 4},
            {"LAST LIGHT", "BUILD AND HOLD A DEPOT", 1, FRONTIER_FOUNDRY, 10, 3},
            {"THE EAST GATE", "SUPPLY A SECOND BASE", 1, FRONTIER_FOUNDRY, 9, 2},
            {"TWIN SENTINELS", "HOLD NORTH AND SOUTH", 1, FRONTIER_FOUNDRY, 5, 3},
            {"LIFT SIGNAL", "EVACUATE THE SEALED CORE", 1, FRONTIER_ROVERS, 9, 4}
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

enum {
    FRONTIER_CAMPAIGN_POST_X = 384, FRONTIER_CAMPAIGN_POST_Y = 160,
    FRONTIER_RELAY_MISSION = 2,
    FRONTIER_RELAY_X = 256, FRONTIER_RELAY_Y = 176,
    FRONTIER_RELAY_BUILD_LIMIT = 45 * 30,
    FRONTIER_RELAY_HOLD_TICKS = 30 * 30,
    FRONTIER_RELAY_REINFORCE = 12 * 30,
    FRONTIER_EXPANSION_MISSION = 3,
    FRONTIER_EXPANSION_X = 320, FRONTIER_EXPANSION_Y = 240,
    FRONTIER_EXPANSION_ORE = 32,
    FRONTIER_EXPANSION_PATCH_FIRST = MAX_MINERALS - 4,
    FRONTIER_SPLIT_MISSION = 4,
    FRONTIER_SPLIT_X = 416,
    FRONTIER_SPLIT_NORTH = 120, FRONTIER_SPLIT_SOUTH = 248,
    FRONTIER_SPLIT_RADIUS = 28,
    FRONTIER_SPLIT_FIRST_WAVE = 11 * 30,
    FRONTIER_SPLIT_SECOND_WAVE = 13 * 30,
    FRONTIER_SPLIT_WAVE_X = 448,
    FRONTIER_SPLIT_HOLD_TICKS = 14 * 30,
    FRONTIER_SPLIT_DEADLINE = 46 * 30,
    FRONTIER_EVAC_MISSION = 5,
    FRONTIER_EVAC_START_X = 304, FRONTIER_EVAC_START_Y = 384,
    FRONTIER_EVAC_CORE_X = 328, FRONTIER_EVAC_CORE_Y = 416,
    FRONTIER_EVAC_LIFT_X = 512, FRONTIER_EVAC_LIFT_Y = 416,
    FRONTIER_EVAC_CORE_RADIUS = 10,
    FRONTIER_EVAC_LIFT_RADIUS = 18,
    FRONTIER_EVAC_GUARD_RADIUS = 48,
    FRONTIER_EVAC_DEADLINE = 75 * 30
};

/* The relay uses an ordinary paid supply depot. The mission tracks when it
 * finishes, so a foundation cannot start the defense timer. */
static int frontier_relay_started;
static int frontier_relay_depot;

static void
frontier_relay_wave(int fighters, int north)
{
    for (int i = 0; i < fighters; ++i) {
        int x = 352 + 16 * (i % 3);
        int y = (north ? 96 : 248) + 16 * (i / 3);
        int slot = spawn_unit(ENEMY, U_MARINE, x, y);
        if (slot < 0) break;
        u[slot].order = ORDER_ATTACK_MOVE;
        u[slot].tx = FRONTIER_RELAY_X;
        u[slot].ty = FRONTIER_RELAY_Y;
    }
}

static int
frontier_relay_depot_ready(int i)
{
    return building_complete(i) && b[i].owner == SIDE && b[i].type == B_DEPOT &&
        b[i].x == FRONTIER_RELAY_X && b[i].y == FRONTIER_RELAY_Y;
}

static void
frontier_relay_check(const FrontierCampaignMission *setup)
{
    if (!frontier_relay_started) {
        if (frame > FRONTIER_RELAY_BUILD_LIMIT) {
            lost = 1;
            return;
        }
        for (int i = 0; i < MAX_BUILDINGS; ++i) {
            if (frontier_relay_depot_ready(i)) {
                frontier_relay_depot = i;
                frontier_relay_started = frame;
                frontier_relay_wave(setup->guards, 1);
                break;
            }
        }
        return;
    }
    if (!frontier_relay_depot_ready(frontier_relay_depot)) {
        lost = 1;
        return;
    }
    int elapsed = frame - frontier_relay_started;
    if (elapsed == FRONTIER_RELAY_REINFORCE) frontier_relay_wave(setup->guards + 2, 0);
    if (elapsed >= FRONTIER_RELAY_HOLD_TICKS) won = 1;
}

static void
frontier_relay_draw(void)
{
    int x = FRONTIER_RELAY_X - camx, y = 12 + FRONTIER_RELAY_Y - camy;
    if (!frontier_relay_started && x > -15 && x < 255 && y > -3 && y < 135)
        gfx_frame(x - 15, y - 15, 31, 31, C_CYAN);
    int ticks = frontier_relay_started
        ? FRONTIER_RELAY_HOLD_TICKS - (frame - frontier_relay_started)
        : FRONTIER_RELAY_BUILD_LIMIT - frame;
    gfx_rect(4, 15, 118, 12, C_PANEL);
    gfx_text(8, 17, frontier_relay_started ? "HOLD RELAY" : "DEPOT ON MARK", C_CYAN);
    gfx_num(99, 17, (limit(ticks, 0, FRONTIER_RELAY_BUILD_LIMIT) + 29) / 30, C_WHITE);
}

static int frontier_expansion_ore;
static int frontier_expansion_online;
static int frontier_expansion_home;

static int
frontier_expansion_site(int building)
{
    return b[building].x == FRONTIER_EXPANSION_X && b[building].y == FRONTIER_EXPANSION_Y;
}

static void
frontier_expansion_delivered(const Unit *worker, int depot)
{
    if (worker->owner == SIDE && worker->order == ORDER_MINE &&
        worker->target >= FRONTIER_EXPANSION_PATCH_FIRST && frontier_expansion_site(depot))
        frontier_expansion_ore += worker->carry;
}

static void
frontier_expansion_spawn(const FrontierCampaignMission *setup)
{
    frontier_expansion_ore = frontier_expansion_online = 0;
    frontier_expansion_home = frontier_player_depot(160, 160);
    minerals = building_cost(B_COMMAND);
    cx = FRONTIER_EXPANSION_X - 28;
    cy = FRONTIER_EXPANSION_Y - 18;
    spawn_unit(SIDE, U_SCV, cx, cy);
    spawn_unit(SIDE, U_SCV, cx, cy + 14);
    for (int i = 0; i < setup->fighters; ++i)
        spawn_unit(SIDE, U_MARINE, cx - 24 - (i % 3) * 16, cy - 26 + (i / 3) * 16);
    for (int i = 0; i < 4; ++i) {
        Mineral *patch = &m[FRONTIER_EXPANSION_PATCH_FIRST + i];
        patch->x = 372 + (i % 2) * 20;
        patch->y = 248 + (i / 2) * 22;
        patch->amount = 240;
    }
    spawn_build(ENEMY, B_BARRACKS, 416, 200, 0);
    for (int i = 0; i < setup->guards; ++i) {
        int x = 377 + (i % 2) * 16, y = 184 + i * 12;
        int slot = spawn_unit(ENEMY, U_MARINE, x, y);
        if (slot < 0) break;
        u[slot].order = ORDER_ATTACK_MOVE;
        u[slot].tx = x;
        u[slot].ty = y;
    }
}

static void
frontier_expansion_check(void)
{
    int home = frontier_expansion_home;
    if (!building_complete(home) || b[home].owner != SIDE || b[home].type != B_COMMAND ||
        b[home].x != 160 || b[home].y != 160) {
        lost = 1;
        return;
    }
    int depot = frontier_player_depot(FRONTIER_EXPANSION_X, FRONTIER_EXPANSION_Y);
    frontier_expansion_online = depot >= 0 && frontier_expansion_site(depot);
    if (!frontier_expansion_online) frontier_expansion_ore = 0;
    if (frontier_expansion_ore >= FRONTIER_EXPANSION_ORE) won = 1;
}

static void
frontier_expansion_draw(void)
{
    int x = FRONTIER_EXPANSION_X - camx, y = 12 + FRONTIER_EXPANSION_Y - camy;
    if (!frontier_expansion_online && x > -19 && x < 259 && y > -7 && y < 139)
        gfx_frame(x - 19, y - 19, 39, 39, C_CYAN);
    gfx_rect(4, 15, 100, 12, C_PANEL);
    gfx_text(8, 17, frontier_expansion_online ? "EAST ORE" : "BUILD ON MARK", C_CYAN);
    if (frontier_expansion_online) {
        gfx_num(62, 17, limit(frontier_expansion_ore, 0, FRONTIER_EXPANSION_ORE), C_WHITE);
        gfx_text(80, 17, "/32", C_WHITE);
    }
}

static int frontier_split_occupied;
static int frontier_split_hold_ticks;

static void
frontier_split_spawn(const FrontierCampaignMission *setup)
{
    frontier_split_occupied = frontier_split_hold_ticks = 0;
    cx = 226;
    cy = 102;
    for (int i = 0; i < setup->fighters; ++i) {
        spawn_unit(SIDE, U_MARINE, 236 + i % 3 * 12, 112 + i / 3 * 14);
        spawn_unit(SIDE, U_MARINE, 404 + i % 3 * 12, 164 + i / 3 * 14);
    }
}

static void
frontier_split_wave(int y, int fighters)
{
    for (int i = 0; i < fighters; ++i) {
        int slot = spawn_unit(ENEMY, U_MARINE, FRONTIER_SPLIT_WAVE_X, y - 16 + i * 16);
        if (slot < 0) break;
        u[slot].order = ORDER_ATTACK_MOVE;
        u[slot].tx = FRONTIER_SPLIT_X;
        u[slot].ty = y;
    }
}

static void
frontier_split_check(const FrontierCampaignMission *setup)
{
    if (frame > FRONTIER_SPLIT_DEADLINE) {
        lost = 1;
        return;
    }
    if (frame == FRONTIER_SPLIT_FIRST_WAVE)
        frontier_split_wave(FRONTIER_SPLIT_NORTH, setup->guards);
    if (frame == FRONTIER_SPLIT_SECOND_WAVE)
        frontier_split_wave(FRONTIER_SPLIT_SOUTH, setup->guards + (setup->opponent != FRONTIER_BULWARK));

    int occupied = 0;
    for (int i = 0; i < MAX_UNITS; ++i) {
        const Unit *fighter = &u[i];
        if (!fighter->alive || fighter->owner != SIDE || IS_WORKER(fighter->type)) continue;
        if (dist2(fighter->x, fighter->y, FRONTIER_SPLIT_X, FRONTIER_SPLIT_NORTH)
            <= FRONTIER_SPLIT_RADIUS * FRONTIER_SPLIT_RADIUS) occupied |= 1;
        if (dist2(fighter->x, fighter->y, FRONTIER_SPLIT_X, FRONTIER_SPLIT_SOUTH)
            <= FRONTIER_SPLIT_RADIUS * FRONTIER_SPLIT_RADIUS) occupied |= 2;
    }
    frontier_split_occupied = occupied;
    if (occupied != 3) frontier_split_hold_ticks = 0;
    else if (frame >= FRONTIER_SPLIT_SECOND_WAVE &&
             ++frontier_split_hold_ticks >= FRONTIER_SPLIT_HOLD_TICKS)
        won = 1;
}

static void
frontier_split_draw(void)
{
    for (int front = 0; front < 2; ++front) {
        int occupied = frontier_split_occupied & (1 << front);
        int radius = FRONTIER_SPLIT_RADIUS;
        int x = FRONTIER_SPLIT_X - camx;
        int y = 12 + (front ? FRONTIER_SPLIT_SOUTH : FRONTIER_SPLIT_NORTH) - camy;
        if (x >= -radius && x < 240 + radius && y >= 12 - radius && y < 120 + radius)
            gfx_frame(x - radius, y - radius, 2 * radius + 1, 2 * radius + 1,
                      occupied ? C_GREEN : C_CYAN);
    }
    gfx_rect(4, 15, 148, 12, C_PANEL);
    gfx_text(8, 17, "NORTH", (frontier_split_occupied & 1) ? C_GREEN : C_WHITE);
    gfx_text(45, 17, "SOUTH", (frontier_split_occupied & 2) ? C_GREEN : C_WHITE);
    gfx_text(82, 17, frontier_split_occupied == 3 ? "HOLD" : "LIMIT", C_CYAN);
    int ticks = frontier_split_occupied == 3 ? FRONTIER_SPLIT_HOLD_TICKS - frontier_split_hold_ticks
                                           : FRONTIER_SPLIT_DEADLINE - frame;
    gfx_num(119, 17, (limit(ticks, 0, FRONTIER_SPLIT_DEADLINE) + 29) / 30, C_WHITE);
}

static int frontier_evac_loaded;

static int
frontier_evac_courier_alive(void)
{
    return frontier_evac_courier >= 0 && u[frontier_evac_courier].alive;
}

static void
frontier_evac_spawn(const FrontierCampaignMission *setup)
{
    frontier_evac_courier = -1;
    frontier_evac_loaded = 0;
    cx = FRONTIER_EVAC_START_X;
    cy = FRONTIER_EVAC_START_Y;
    frontier_evac_courier = spawn_unit(SIDE, U_SCV, cx, cy);
    for (int i = 0; i < setup->fighters; ++i)
        spawn_unit(SIDE, U_MARINE, 286 + i % 4 * 12, 444 + i / 4 * 14);
    for (int i = 0; i < setup->guards; ++i) {
        int x = 480 + i % 2 * 14;
        int y = 398 + i / 2 * 18;
        int slot = spawn_unit(ENEMY, U_MARINE, x, y);
        if (slot < 0) break;
        u[slot].order = ORDER_ATTACK_MOVE;
        u[slot].tx = x;
        u[slot].ty = y;
    }
}

static void
frontier_evac_check(void)
{
    if (frame > FRONTIER_EVAC_DEADLINE || !frontier_evac_courier_alive()) {
        lost = 1;
        return;
    }
    const Unit *courier = &u[frontier_evac_courier];
    if (!frontier_evac_loaded) {
        if (dist2(courier->x, courier->y, FRONTIER_EVAC_CORE_X, FRONTIER_EVAC_CORE_Y)
            <= FRONTIER_EVAC_CORE_RADIUS * FRONTIER_EVAC_CORE_RADIUS)
            frontier_evac_loaded = 1;
    } else if (dist2(courier->x, courier->y, FRONTIER_EVAC_LIFT_X, FRONTIER_EVAC_LIFT_Y)
               <= FRONTIER_EVAC_LIFT_RADIUS * FRONTIER_EVAC_LIFT_RADIUS) {
        for (int i = 0; i < MAX_UNITS; ++i)
            if (u[i].alive && u[i].owner == ENEMY && !IS_WORKER(u[i].type) &&
                dist2(u[i].x, u[i].y, FRONTIER_EVAC_LIFT_X, FRONTIER_EVAC_LIFT_Y)
                    <= FRONTIER_EVAC_GUARD_RADIUS * FRONTIER_EVAC_GUARD_RADIUS)
                return;
        won = 1;
    }
}

static void
frontier_evac_draw(void)
{
    int radius = frontier_evac_loaded ? FRONTIER_EVAC_LIFT_RADIUS : FRONTIER_EVAC_CORE_RADIUS;
    int x = (frontier_evac_loaded ? FRONTIER_EVAC_LIFT_X : FRONTIER_EVAC_CORE_X) - camx;
    int y = 12 + (frontier_evac_loaded ? FRONTIER_EVAC_LIFT_Y : FRONTIER_EVAC_CORE_Y) - camy;
    if (x >= -radius && x < 240 + radius && y >= 12 - radius && y < 120 + radius)
        gfx_frame(x - radius, y - radius, 2 * radius + 1, 2 * radius + 1, C_CYAN);
    if (frontier_evac_courier_alive()) {
        const Unit *courier = &u[frontier_evac_courier];
        int sx = courier->x - camx;
        int sy = 12 + courier->y - camy;
        if (sx >= -7 && sx < 247 && sy >= 4 && sy < 132)
            gfx_diamond(sx, sy, 7, 7, C_GOLD);
    }
    gfx_rect(4, 15, 142, 12, C_PANEL);
    gfx_text(8, 17, frontier_evac_loaded ? "CORE TO LIFT" : "RECOVER CORE", C_CYAN);
    int ticks = limit(FRONTIER_EVAC_DEADLINE - frame, 0, FRONTIER_EVAC_DEADLINE);
    gfx_num(105, 17, (ticks + 29) / 30, C_WHITE);
}

static void
frontier_campaign_spawn(int mission)
{
    const FrontierCampaignMission *setup = frontier_campaign_mission((unsigned)mission);
    spawn_build(SIDE, B_BARRACKS, 160, 112, 0);
    if (mission == FRONTIER_EVAC_MISSION) {
        frontier_evac_spawn(setup);
    } else if (mission == FRONTIER_SPLIT_MISSION) {
        frontier_split_spawn(setup);
    } else if (mission == FRONTIER_EXPANSION_MISSION) {
        frontier_expansion_spawn(setup);
    } else if (mission == FRONTIER_RELAY_MISSION) {
        frontier_relay_started = 0;
        frontier_relay_depot = -1;
        cx = FRONTIER_RELAY_X;
        cy = FRONTIER_RELAY_Y;
        spawn_unit(SIDE, U_SCV, cx - 20, cy - 24);
        for (int i = 0; i < setup->fighters; ++i)
            spawn_unit(SIDE, U_MARINE, cx - 24 - (i % 3) * 16, cy + 16 + (i / 3) * 14);
    } else if (!setup->guards) {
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
    if (mission == FRONTIER_EXPANSION_MISSION) {
        frontier_expansion_check();
        return;
    }
    if (!has_building(SIDE, B_COMMAND)) {
        lost = 1;
        return;
    }
    if (mission == FRONTIER_EVAC_MISSION) {
        frontier_evac_check();
    } else if (mission == FRONTIER_SPLIT_MISSION) {
        frontier_split_check(setup);
    } else if (mission == FRONTIER_RELAY_MISSION) {
        frontier_relay_check(setup);
    } else if (setup->guards) {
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
