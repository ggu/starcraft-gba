/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_CAMPAIGN_MISSIONS_H
#define FRONTIER_CAMPAIGN_MISSIONS_H

typedef struct {
    const char *title, *objective;
    u8 map, opponent, fighters, guards;
} FrontierCampaignMission;

/* Mission marks drawn over the field. With the field cache they record
 * the pixels they cover: a frame its four edges, a status panel its box
 * (its text stays inside). */
static void
frontier_mission_frame(int x, int y, int w, int h, u8 color)
{
    FRONTIER_FIELD_MARK_RECT(x, y, w, 1);
    FRONTIER_FIELD_MARK_RECT(x, y + h - 1, w, 1);
    FRONTIER_FIELD_MARK_RECT(x, y, 1, h);
    FRONTIER_FIELD_MARK_RECT(x + w - 1, y, 1, h);
    gfx_frame(x, y, w, h, color);
}

static void
frontier_mission_panel(int x, int y, int w, int h, u8 color)
{
    FRONTIER_FIELD_MARK_RECT(x, y, w, h);
    gfx_rect(x, y, w, h, color);
}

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
            {"FURNACE LIFT", "EVACUATE THE SEALED CORE", 1, FRONTIER_BULWARK, 9, 3},
            {"COLD FOUNDRIES", "SHUT DOWN BOTH WORKS", 0, FRONTIER_ROVERS, 12, 2},
            {"SHELTER WATCH", "RESTORE BOTH SHELTERS", 1, FRONTIER_ROVERS, 12, 3},
            {"TWIN FREQUENCY", "SYNC BOTH SIGNALS", 1, FRONTIER_ROVERS, 12, 4},
            {"THE LONG RETURN", "SECURE THE RELAY", 1, FRONTIER_ROVERS, 12, 4}
        },
        {
            {"FUEL THE RUN", "FIELD 8 SKIMMERS", 1, FRONTIER_FOUNDRY, 8, 0},
            {"DUST RUN", "RAZE EAST BARRACKS", 0, FRONTIER_FOUNDRY, 9, 4},
            {"KEEP THE FREQUENCY", "BUILD AND HOLD A DEPOT", 1, FRONTIER_BULWARK, 10, 5},
            {"NEW GROUND", "SUPPLY A SECOND BASE", 0, FRONTIER_BULWARK, 9, 3},
            {"DIVIDE THE WATCH", "HOLD NORTH AND SOUTH", 0, FRONTIER_BULWARK, 6, 2},
            {"LAST LOAD OUT", "EVACUATE THE SEALED CORE", 1, FRONTIER_FOUNDRY, 10, 3},
            {"CUT THE SUPPLY", "SHUT DOWN BOTH WORKS", 1, FRONTIER_FOUNDRY, 12, 2},
            {"RELIEF CORRIDOR", "RESTORE BOTH SHELTERS", 0, FRONTIER_FOUNDRY, 12, 3},
            {"OPEN CHANNEL", "SYNC BOTH SIGNALS", 0, FRONTIER_FOUNDRY, 12, 4},
            {"HOMEWARD SIGNAL", "SECURE THE RELAY", 0, FRONTIER_FOUNDRY, 18, 4}
        },
        {
            {"GATE WATCH", "FIELD 5 WARDENS", 0, FRONTIER_FOUNDRY, 5, 0},
            {"STONE BREACH", "RAZE EAST BARRACKS", 1, FRONTIER_ROVERS, 6, 4},
            {"LAST LIGHT", "BUILD AND HOLD A DEPOT", 1, FRONTIER_FOUNDRY, 10, 3},
            {"THE EAST GATE", "SUPPLY A SECOND BASE", 1, FRONTIER_FOUNDRY, 9, 2},
            {"TWIN SENTINELS", "HOLD NORTH AND SOUTH", 1, FRONTIER_FOUNDRY, 5, 3},
            {"LIFT SIGNAL", "EVACUATE THE SEALED CORE", 1, FRONTIER_ROVERS, 9, 4},
            {"SILENCE THE WORKS", "SHUT DOWN BOTH WORKS", 0, FRONTIER_ROVERS, 11, 3},
            {"LIGHTS IN THE RIDGE", "RESTORE BOTH SHELTERS", 1, FRONTIER_ROVERS, 12, 4},
            {"BEACON LINE", "SYNC BOTH SIGNALS", 1, FRONTIER_ROVERS, 12, 4},
            {"A LIGHT FOR ALL", "SECURE THE RELAY", 1, FRONTIER_ROVERS, 12, 4}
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
    FRONTIER_EVAC_DEADLINE = 75 * 30,
    FRONTIER_WORKS_MISSION = 6,
    FRONTIER_WORKS_X = 416,
    FRONTIER_WORKS_HULL = 520,
    FRONTIER_WORKS_NORTH = 104,
    FRONTIER_WORKS_SOUTH = 300,
    FRONTIER_WORKS_REBUILD_DELAY = 9 * 30,
    FRONTIER_WORKS_REBUILD_WORK = 12 * 30,
    FRONTIER_WORKS_DEADLINE = 110 * 30,
    FRONTIER_RELIEF_MISSION = 7,
    FRONTIER_RELIEF_X = 392, FRONTIER_RELIEF_NORTH = 128, FRONTIER_RELIEF_SOUTH = 288,
    FRONTIER_RELIEF_ENGINEER_X = 276, FRONTIER_RELIEF_ENGINEER_Y = 200,
    FRONTIER_RELIEF_HULL = 380,
    FRONTIER_RELIEF_RANGE = 36, FRONTIER_RELIEF_HOSTILE_RANGE = 69,
    FRONTIER_RELIEF_COST = 2, FRONTIER_RELIEF_RATE = 12, FRONTIER_RELIEF_PERIOD = 15,
    FRONTIER_RELIEF_FIRST = 300, FRONTIER_RELIEF_SECOND = 750, FRONTIER_RELIEF_LAST = 1140,
    FRONTIER_RELIEF_DEADLINE = 95 * 30,
    FRONTIER_FINALE_MISSION = 9, FRONTIER_FINALE_X = 392, FRONTIER_FINALE_Y = 200,
    FRONTIER_FINALE_RADIUS = 36, FRONTIER_FINALE_HOLD = 30 * 30,
    FRONTIER_FINALE_DEADLINE = 100 * 30,
    FRONTIER_SIGNAL_MISSION = 8, FRONTIER_SIGNAL_X = 360,
    FRONTIER_SIGNAL_NORTH = 128, FRONTIER_SIGNAL_SOUTH = 288,
    FRONTIER_SIGNAL_RANGE = 36, FRONTIER_SIGNAL_COST = 4,
    FRONTIER_SIGNAL_PERIOD = 30, FRONTIER_SIGNAL_PULSES = 12,
    FRONTIER_SIGNAL_WAVE = 450, FRONTIER_SIGNAL_DEADLINE = 90 * 30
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
        frontier_mission_frame(x - 15, y - 15, 31, 31, C_CYAN);
    int ticks = frontier_relay_started
        ? FRONTIER_RELAY_HOLD_TICKS - (frame - frontier_relay_started)
        : FRONTIER_RELAY_BUILD_LIMIT - frame;
    frontier_mission_panel(4, 15, 118, 12, C_PANEL);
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
        frontier_mission_frame(x - 19, y - 19, 39, 39, C_CYAN);
    frontier_mission_panel(4, 15, 100, 12, C_PANEL);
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
            frontier_mission_frame(x - radius, y - radius, 2 * radius + 1, 2 * radius + 1,
                      occupied ? C_GREEN : C_CYAN);
    }
    frontier_mission_panel(4, 15, 148, 12, C_PANEL);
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
        frontier_mission_frame(x - radius, y - radius, 2 * radius + 1, 2 * radius + 1, C_CYAN);
    if (frontier_evac_courier_alive()) {
        const Unit *courier = &u[frontier_evac_courier];
        int sx = courier->x - camx;
        int sy = 12 + courier->y - camy;
        if (sx >= -7 && sx < 247 && sy >= 4 && sy < 132)
        {
            FRONTIER_FIELD_MARK_RECT(sx - 7, sy - 7, 15, 15);
            gfx_diamond(sx, sy, 7, 7, C_GOLD);
        }
    }
    frontier_mission_panel(4, 15, 142, 12, C_PANEL);
    gfx_text(8, 17, frontier_evac_loaded ? "CORE TO LIFT" : "RECOVER CORE", C_CYAN);
    int ticks = limit(FRONTIER_EVAC_DEADLINE - frame, 0, FRONTIER_EVAC_DEADLINE);
    gfx_num(105, 17, (ticks + 29) / 30, C_WHITE);
}

typedef struct {
    int building, rebuild_tick, spare;
} FrontierWorks;

static FrontierWorks frontier_works[2];
static const int frontier_works_y[2] = {FRONTIER_WORKS_NORTH, FRONTIER_WORKS_SOUTH};

static int
frontier_works_alive(int lane)
{
    int index = frontier_works[lane].building;
    return index >= 0 && b[index].alive && b[index].owner == ENEMY &&
        b[index].type == B_BARRACKS && b[index].x == FRONTIER_WORKS_X &&
        b[index].y == frontier_works_y[lane];
}

static void
frontier_works_supply(int slot, int progress)
{
    if (!building_complete(slot) || b[slot].queue_count) return;
    b[slot].queue_head = 0;
    b[slot].queue[0] = U_MARINE;
    b[slot].queue_count = 1;
    b[slot].queue_progress = progress;
}

static void
frontier_works_dispatch(int producer, int fighter)
{
    if (!(producer == frontier_works[0].building && frontier_works_alive(0)) &&
        !(producer == frontier_works[1].building && frontier_works_alive(1))) return;
    u[fighter].order = ORDER_ATTACK_MOVE;
    u[fighter].tx = 160;
    u[fighter].ty = 160;
}

static void
frontier_works_spawn(const FrontierCampaignMission *setup)
{
    cx = 304;
    cy = 182;
    for (int lane = 0; lane < 2; ++lane) {
        int y = frontier_works_y[lane];
        int slot = spawn_build(ENEMY, B_BARRACKS, FRONTIER_WORKS_X, y, 0);
        frontier_works[lane] = (FrontierWorks){slot, 0, 1};
        if (slot >= 0) b[slot].hp = b[slot].maxhp = FRONTIER_WORKS_HULL;
        frontier_works_supply(slot, unit_build_time(U_MARINE) - (100 + lane * 60));
        for (int i = 0; i < setup->guards; ++i)
            spawn_unit(ENEMY, U_MARINE, 390 + 12 * (i % 2), y - 12 + i * 12);
    }
    for (int i = 0; i < setup->fighters; ++i)
        spawn_unit(SIDE, U_MARINE, 318 + i % 4 * 12, 166 + i / 4 * 14);
    for (int i = 0; i < 3; ++i) {
        spawn_unit(SIDE, U_MARINE, 184 + i * 12, 126);
        spawn_unit(SIDE, U_MARINE, 160 + i * 12, 212);
    }
}

static void
frontier_works_rebuild(int lane)
{
    FrontierWorks *site = &frontier_works[lane];
    int x = FRONTIER_WORKS_X;
    int y = frontier_works_y[lane];
    if (find_build_slot() < 0 || !can_place(B_BARRACKS, x, y)) return;
    int builder = spawn_unit(ENEMY, U_SCV, x + 28, y);
    if (builder < 0) return;

    /* The replacement shell is prefabricated. A living engineer must finish
     * it through the ordinary construction order before it trains troops. */
    int slot = spawn_build(ENEMY, B_BARRACKS, x, y, 1);
    site->building = slot;
    site->spare = 0;
    b[slot].maxhp = FRONTIER_WORKS_HULL;
    b[slot].build_progress = building_build_time(B_BARRACKS) - FRONTIER_WORKS_REBUILD_WORK;
    u[builder].order = ORDER_BUILD;
    u[builder].target = slot;
    u[builder].tx = x;
    u[builder].ty = y;
}

static void
frontier_works_check(void)
{
    if (frame > FRONTIER_WORKS_DEADLINE) {
        lost = 1;
        return;
    }
    int north = frontier_works_alive(0);
    int south = frontier_works_alive(1);
    if (!north && !south) {
        won = 1;
        return;
    }
    for (int lane = 0; lane < 2; ++lane) {
        FrontierWorks *site = &frontier_works[lane];
        if (lane ? south : north) {
            frontier_works_supply(site->building, 0);
        } else if (site->spare) {
            if (!site->rebuild_tick) site->rebuild_tick = frame + FRONTIER_WORKS_REBUILD_DELAY;
            if (frame >= site->rebuild_tick) frontier_works_rebuild(lane);
        }
    }
}

static void
frontier_works_draw(void)
{
    for (int lane = 0; lane < 2; ++lane) {
        int alive = frontier_works_alive(lane);
        int x = FRONTIER_WORKS_X - camx;
        int y = 12 + frontier_works_y[lane] - camy;
        if (x >= -18 && x < 258 && y >= -6 && y < 138)
            frontier_mission_frame(x - 18, y - 18, 37, 37, alive ? C_CYAN : C_GREEN);
    }
    frontier_mission_panel(4, 15, 214, 12, C_PANEL);
    for (int lane = 0; lane < 2; ++lane) {
        int alive = frontier_works_alive(lane);
        const char *status = alive ? (building_complete(frontier_works[lane].building) ? "ON" : "BUILD")
                                   : (frontier_works[lane].spare ? "REBUILD" : "OFF");
        int color = alive ? C_WHITE : C_GREEN;
        gfx_text(8 + lane * 83, 17, lane ? "S" : "N", C_CYAN);
        gfx_text(20 + lane * 83, 17, status, color);
    }
    int ticks = limit(FRONTIER_WORKS_DEADLINE - frame, 0, FRONTIER_WORKS_DEADLINE);
    gfx_num(181, 17, (ticks + 29) / 30, C_WHITE);
}

static int frontier_relief_shelter[2];
static const int frontier_relief_y[2] = {FRONTIER_RELIEF_NORTH, FRONTIER_RELIEF_SOUTH};

static void
frontier_relief_spawn(const FrontierCampaignMission *setup)
{
    cx = FRONTIER_RELIEF_ENGINEER_X;
    cy = FRONTIER_RELIEF_ENGINEER_Y;
    spawn_unit(SIDE, U_SCV, cx, cy);
    for (int i = 0; i < setup->fighters; ++i)
        spawn_unit(SIDE, U_MARINE, 296 + i % 4 * 12, 176 + i / 4 * 14);
    for (int site = 0; site < 2; ++site) {
        int slot = spawn_build(SIDE, B_DEPOT, FRONTIER_RELIEF_X, frontier_relief_y[site], 0);
        frontier_relief_shelter[site] = slot;
        if (slot >= 0) {
            b[slot].maxhp = FRONTIER_RELIEF_HULL;
            b[slot].hp = 250 + site * 20;
            supply_cap += 16;
        }
    }
}

static int
frontier_relief_alive(int site)
{
    int slot = frontier_relief_shelter[site];
    return building_complete(slot) && b[slot].owner == SIDE && b[slot].type == B_DEPOT &&
        b[slot].x == FRONTIER_RELIEF_X && b[slot].y == frontier_relief_y[site];
}

static void
frontier_relief_raid(int site, int fighters)
{
    int y = frontier_relief_y[site];
    for (int i = 0; i < fighters; ++i) {
        int slot = spawn_unit(ENEMY, U_MARINE, 454 + (i / 3) * 14, y - 16 + (i % 3) * 16);
        if (slot < 0) break;
        u[slot].order = ORDER_ATTACK_MOVE;
        u[slot].tx = FRONTIER_RELIEF_X;
        u[slot].ty = y;
    }
}

static void
frontier_relief_repair(int site)
{
    Building *shelter = &b[frontier_relief_shelter[site]];
    if (shelter->hp == shelter->maxhp || minerals < FRONTIER_RELIEF_COST) return;
    int engineer_ready = 0;
    for (int i = 0; i < MAX_UNITS; ++i) {
        const Unit *unit = &u[i];
        if (!unit->alive) continue;
        int d2 = dist2(unit->x, unit->y, shelter->x, shelter->y);
        if (unit->owner == ENEMY && !IS_WORKER(unit->type) &&
            d2 <= FRONTIER_RELIEF_HOSTILE_RANGE * FRONTIER_RELIEF_HOSTILE_RANGE)
            return;
        if (unit->owner == SIDE && IS_WORKER(unit->type) && unit->order == ORDER_IDLE &&
            d2 <= FRONTIER_RELIEF_RANGE * FRONTIER_RELIEF_RANGE)
            engineer_ready = 1;
    }
    if (engineer_ready) {
        minerals -= FRONTIER_RELIEF_COST;
        shelter->hp = limit(shelter->hp + FRONTIER_RELIEF_RATE, 0, shelter->maxhp);
    }
}

static void
frontier_relief_check(const FrontierCampaignMission *setup)
{
    if (frame > FRONTIER_RELIEF_DEADLINE || !frontier_relief_alive(0) ||
        !frontier_relief_alive(1)) {
        lost = 1;
        return;
    }
    if (frame == FRONTIER_RELIEF_FIRST)
        frontier_relief_raid(0, setup->guards);
    if (frame == FRONTIER_RELIEF_SECOND)
        frontier_relief_raid(1, setup->guards + 1);
    if (frame == FRONTIER_RELIEF_LAST)
        frontier_relief_raid(0, setup->guards + 1);
    if (frame % FRONTIER_RELIEF_PERIOD) return;
    frontier_relief_repair(0);
    frontier_relief_repair(1);
    if (frame < FRONTIER_RELIEF_LAST ||
        b[frontier_relief_shelter[0]].hp < FRONTIER_RELIEF_HULL ||
        b[frontier_relief_shelter[1]].hp < FRONTIER_RELIEF_HULL)
        return;
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == ENEMY && !IS_WORKER(u[i].type)) return;
    won = 1;
}

static void
frontier_relief_draw(void)
{
    frontier_mission_panel(4, 15, 190, 12, C_PANEL);
    for (int site = 0; site < 2; ++site) {
        int hp = frontier_relief_alive(site) ? b[frontier_relief_shelter[site]].hp : 0;
        int color = hp == FRONTIER_RELIEF_HULL ? C_GREEN : hp ? C_CYAN : C_RED;
        gfx_text(8 + 66 * site, 17, site ? "S" : "N", color);
        gfx_num(21 + 66 * site, 17, hp, C_WHITE);
        int x = FRONTIER_RELIEF_X - camx;
        int y = 12 + frontier_relief_y[site] - camy;
        if (x >= -16 && x < 256 && y >= -4 && y < 136)
            frontier_mission_frame(x - 16, y - 16, 33, 33, color);
    }
    int ticks = limit(FRONTIER_RELIEF_DEADLINE - frame, 0, FRONTIER_RELIEF_DEADLINE);
    gfx_num(150, 17, (ticks + 29) / 30, C_WHITE);
}

/* Both stations must be staffed at once. Each paired pulse consumes ore;
 * leaving either station pauses the sequence without discarding progress. */
static int frontier_signal_post[2], frontier_signal_pulses;
static const int frontier_signal_y[2] = {FRONTIER_SIGNAL_NORTH, FRONTIER_SIGNAL_SOUTH};

static int
frontier_signal_alive(int site)
{
    int n = frontier_signal_post[site];
    return n >= 0 && b[n].alive && b[n].owner == SIDE && b[n].type == B_DEPOT &&
        b[n].x == FRONTIER_SIGNAL_X && b[n].y == frontier_signal_y[site];
}

static void
frontier_signal_spawn(const FrontierCampaignMission *setup)
{
    frontier_signal_pulses = 0;
    minerals = 100;
    cx = 270; cy = 200;
    for (int site = 0; site < 2; ++site) {
        frontier_signal_post[site] = spawn_build(SIDE, B_DEPOT, FRONTIER_SIGNAL_X,
                                                 frontier_signal_y[site], 0);
        spawn_unit(SIDE, U_SCV, 290, frontier_signal_y[site]);
    }
    for (int i = 0; i < setup->fighters; ++i)
        spawn_unit(SIDE, U_MARINE, 250 + (i % 4) * 12, 170 + (i / 4) * 14);
}

static void
frontier_signal_check(const FrontierCampaignMission *setup)
{
    if (frame > FRONTIER_SIGNAL_DEADLINE || !frontier_signal_alive(0) ||
        !frontier_signal_alive(1)) { lost = 1; return; }
    if (frame == FRONTIER_SIGNAL_WAVE) {
        for (int i = 0; i < setup->guards; ++i) {
            int n = spawn_unit(ENEMY, U_MARINE, 448, 180 + i * 14);
            if (n < 0) break;
            u[n].order = ORDER_ATTACK_MOVE; u[n].tx = 160; u[n].ty = 160;
        }
    }
    if (!(frame % FRONTIER_SIGNAL_PERIOD) && frontier_signal_pulses < FRONTIER_SIGNAL_PULSES &&
        minerals >= FRONTIER_SIGNAL_COST) {
        int staffed = 0;
        for (int i = 0; i < MAX_UNITS; ++i) {
            const Unit *unit = &u[i];
            if (!unit->alive || unit->owner != SIDE || !IS_WORKER(unit->type) ||
                unit->order != ORDER_IDLE) continue;
            for (int site = 0; site < 2; ++site)
                if (dist2(unit->x, unit->y, FRONTIER_SIGNAL_X, frontier_signal_y[site]) <=
                    FRONTIER_SIGNAL_RANGE * FRONTIER_SIGNAL_RANGE) staffed |= 1 << site;
        }
        if (staffed == 3) { minerals -= FRONTIER_SIGNAL_COST; ++frontier_signal_pulses; }
    }
    if (frontier_signal_pulses < FRONTIER_SIGNAL_PULSES || frame < FRONTIER_SIGNAL_WAVE) return;
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == ENEMY && !IS_WORKER(u[i].type)) return;
    won = 1;
}

static void
frontier_signal_draw(void)
{
    for (int site = 0; site < 2; ++site) {
        int x = FRONTIER_SIGNAL_X - camx, y = 12 + frontier_signal_y[site] - camy;
        if (x >= -16 && x < 256 && y >= -4 && y < 136)
            frontier_mission_frame(x - 16, y - 16, 33, 33, frontier_signal_alive(site) ? C_CYAN : C_RED);
    }
    frontier_mission_panel(4, 15, 170, 12, C_PANEL);
    gfx_text(8, 17, "SYNC", C_CYAN);
    gfx_num(42, 17, frontier_signal_pulses, C_WHITE);
    gfx_text(58, 17, "/12", C_WHITE);
    gfx_num(135, 17, (limit(FRONTIER_SIGNAL_DEADLINE - frame, 0, FRONTIER_SIGNAL_DEADLINE) + 29) / 30, C_WHITE);
}

/* The synchronized signals permit a final push to the central relay. A fighter
 * activates it by approaching after the garrison is cleared; then hold against
 * two counterattacks. All movement and combat use the ordinary orders. */
static int frontier_finale_relay, frontier_finale_started;
static int frontier_finale_alive(void)
{
    int n = frontier_finale_relay;
    return n >= 0 && b[n].alive && b[n].owner == SIDE && b[n].type == B_DEPOT &&
        b[n].x == FRONTIER_FINALE_X && b[n].y == FRONTIER_FINALE_Y;
}
static void frontier_finale_wave(int y, int count)
{
    for (int i = 0; i < count; ++i) {
        int n = spawn_unit(ENEMY, U_MARINE, 472 + 12 * (i % 2), y + 14 * (i / 2));
        if (n < 0) break;
        u[n].order = ORDER_ATTACK_MOVE;
        u[n].tx = FRONTIER_FINALE_X; u[n].ty = FRONTIER_FINALE_Y;
    }
}
static void frontier_finale_spawn(const FrontierCampaignMission *setup)
{
    frontier_finale_started = 0;
    cx = 270; cy = 200;
    frontier_finale_relay = spawn_build(SIDE, B_DEPOT, FRONTIER_FINALE_X, FRONTIER_FINALE_Y, 0);
    for (int i = 0; i < setup->fighters; ++i)
        spawn_unit(SIDE, U_MARINE, 250 + (i % 4) * 12, 170 + (i / 4) * 14);
    for (int i = 0; i < setup->guards; ++i)
        spawn_unit(ENEMY, U_MARINE, 416 + 12 * (i % 2), 174 + 14 * (i / 2));
}
static void frontier_finale_check(const FrontierCampaignMission *setup)
{
    if (frame > FRONTIER_FINALE_DEADLINE || !frontier_finale_alive()) { lost = 1; return; }
    if (!frontier_finale_started) {
        int friendly = 0, hostile = 0;
        for (int i = 0; i < MAX_UNITS; ++i) {
            const Unit *unit = &u[i];
            if (!unit->alive || IS_WORKER(unit->type) ||
                dist2(unit->x, unit->y, FRONTIER_FINALE_X, FRONTIER_FINALE_Y) >
                    FRONTIER_FINALE_RADIUS * FRONTIER_FINALE_RADIUS) continue;
            if (unit->owner == SIDE) friendly = 1;
            if (unit->owner == ENEMY) hostile = 1;
        }
        if (friendly && !hostile) {
            frontier_finale_started = frame;
            frontier_finale_wave(144, setup->guards - 1);
        }
    } else {
        int elapsed = frame - frontier_finale_started;
        if (elapsed == 12 * 30) frontier_finale_wave(240, setup->guards - 1);
        if (elapsed >= FRONTIER_FINALE_HOLD) {
            for (int i = 0; i < MAX_UNITS; ++i)
                if (u[i].alive && u[i].owner == ENEMY && !IS_WORKER(u[i].type)) return;
            won = 1;
        }
    }
}
static void frontier_finale_draw(void)
{
    int x = FRONTIER_FINALE_X - camx, y = 12 + FRONTIER_FINALE_Y - camy;
    if (x >= -36 && x < 276 && y >= -24 && y < 156)
        frontier_mission_frame(x - 36, y - 36, 73, 73, frontier_finale_started ? C_GREEN : C_CYAN);
    frontier_mission_panel(4, 15, 150, 12, C_PANEL);
    gfx_text(8, 17, frontier_finale_started ? "DEFEND RELAY" : "SECURE RELAY", C_CYAN);
    int ticks = frontier_finale_started ? FRONTIER_FINALE_HOLD - (frame - frontier_finale_started)
                                       : FRONTIER_FINALE_DEADLINE - frame;
    gfx_num(118, 17, (limit(ticks, 0, FRONTIER_FINALE_DEADLINE) + 29) / 30, C_WHITE);
}

static void
frontier_campaign_spawn(int mission)
{
    const FrontierCampaignMission *setup = frontier_campaign_mission((unsigned)mission);
    spawn_build(SIDE, B_BARRACKS, 160, 112, 0);
    if (mission == FRONTIER_FINALE_MISSION) {
        frontier_finale_spawn(setup);
    } else if (mission == FRONTIER_SIGNAL_MISSION) {
        frontier_signal_spawn(setup);
    } else if (mission == FRONTIER_RELIEF_MISSION) {
        frontier_relief_spawn(setup);
    } else if (mission == FRONTIER_WORKS_MISSION) {
        frontier_works_spawn(setup);
    } else if (mission == FRONTIER_EVAC_MISSION) {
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
    if (mission == FRONTIER_FINALE_MISSION) {
        frontier_finale_check(setup);
    } else if (mission == FRONTIER_SIGNAL_MISSION) {
        frontier_signal_check(setup);
    } else if (mission == FRONTIER_RELIEF_MISSION) {
        frontier_relief_check(setup);
    } else if (mission == FRONTIER_WORKS_MISSION) {
        frontier_works_check();
    } else if (mission == FRONTIER_EVAC_MISSION) {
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
