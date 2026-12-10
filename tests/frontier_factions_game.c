/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
/* Trap on any mirror read that differs from the actor record. */
#define SC_FRONTIER_ACTOR_XY_VERIFY
#include "../starcraft/game.c"

static void check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Frontier factions: %s (cartridge %d, map %d, bots %d, row %d, frame %d)\n",
                message, SC_FRONTIER_FACTION, original_skirmish_map, skirmish_bots,
                frontier_setup_row, frame);
        exit(1);
    }
}

static void press(u16 key)
{
    game_update(key, key);
    game_update(0, 0);
}

static void row(int target)
{
    int steps = 0;
    while (frontier_setup_row != target && steps++ < 8) press(KEY_DOWN);
    check(frontier_setup_row == target, "setup row reachable with D-pad");
}

static void set_cpu(int seat, unsigned faction)
{
    int steps = 0;
    row(seat + 3);
    while (frontier_cpu_faction[seat] != faction && steps++ < 3) press(KEY_RIGHT);
    check(frontier_cpu_faction[seat] == faction, "CPU faction cycles with D-pad");
}

static void check_mapping(const unsigned expected[3], int bots, int human)
{
    check(frontier_owner_faction(SIDE) == human, "selected player faction");
    for (int i = 0; i < 3; ++i) {
        check(frontier_cpu_faction[i] == expected[i], "CPU configuration retained");
        if (i < bots)
            check(frontier_owner_faction(skirmish_owner_ids[i]) == (int)expected[i],
                  "active CPU owner has selected faction");
    }
}

static void play_match(int map, int bots, int human)
{
    unsigned expected[3] = {1, 2, 0};
    game_init();
    check(screen == SCREEN_TITLE && original_skirmish_map == 0 && skirmish_bots == 2 &&
          frontier_setup_row == 0 && frontier_human_faction == SC_FRONTIER_FACTION, "default title setup");
    for (int i = 0; i < 3; ++i)
        check(frontier_cpu_faction[i] == expected[i], "default CPU factions");
    if (map) press(KEY_RIGHT);
    row(1);
    if (bots == 1) press(KEY_LEFT);
    if (bots == 3) press(KEY_RIGHT);
    check(original_skirmish_map == map && skirmish_bots == bots, "map and bot count selected");
    row(2);
    for (int steps = 0; frontier_human_faction != human && steps < 3; ++steps) press(KEY_RIGHT);
    check(frontier_human_faction == human, "player faction cycles with D-pad");
    for (int i = 0; i < bots; ++i) {
        expected[i] = (unsigned)((map + bots + i / 2) % 3);
        set_cpu(i, expected[i]);
    }
    /* Reducing and restoring the count must not erase an inactive choice. */
    if (bots == 3) {
        row(1); press(KEY_LEFT); press(KEY_RIGHT);
        check(skirmish_bots == 3 && frontier_cpu_faction[2] == expected[2],
              "inactive CPU faction survives bot count changes");
    }
    press(KEY_A);
    check(screen == SCREEN_PLAY && geyser_count == 4, "ordinary A starts match");
    check_mapping(expected, bots, human);
    for (int seat = 0; seat < 4; ++seat) {
        int owner = seat ? skirmish_owner_ids[seat - 1] : SIDE;
        int hall = owner_command_center(owner);
        if (seat > bots) {
            check(!skirmish_owner_alive(owner), "inactive seat empty");
            continue;
        }
        check(hall >= 0 && b[hall].x == original_skirmish_maps[map].start_x[seat] &&
              b[hall].y == original_skirmish_maps[map].start_y[seat], "correct starting hall");
        check(skirmish_unit_supply_for_owner(owner) == 8, "four starting workers");
    }
    /* Exercise every setup above; reserve the longer economy and persistence run
       for one non-default faction per map and bot count. */
    if (human != (SC_FRONTIER_FACTION + 1) % 3) return;
    /* Observe each CPU actually gathering, constructing and training its fighter. */
    int trained[3] = {0, 0, 0};
    for (int tick = 0; tick < 12000 && screen == SCREEN_PLAY; ++tick) {
        game_update(0, 0);
        for (int i = 0; i < MAX_UNITS; ++i)
            if (u[i].alive && u[i].type == U_MARINE)
                for (int seat = 0; seat < bots; ++seat)
                    if (u[i].owner == skirmish_owner_ids[seat]) {
                        static const int hp[] = {40, 32, 85};
                        check(u[i].maxhp == hp[expected[seat]], "trained fighter uses owner HP");
                        trained[seat] = 1;
                    }
        int all = 1;
        for (int seat = 0; seat < bots; ++seat) all &= trained[seat];
        if (all && frame >= 900) break;
    }
    for (int seat = 0; seat < bots; ++seat) {
        int spent = 0;
        for (int i = (seat + 1) * 4; i < (seat + 2) * 4; ++i)
            spent |= m[i].amount < 1200;
        check(skirmish_ai[seat].active && spent, "CPU economy gathers minerals");
        check(trained[seat], "CPU economy trains a fighter");
    }
    check(screen == SCREEN_PLAY, "match remains playable for save");
    press(KEY_START);
    check(screen == SCREEN_PAUSE, "pause with Start");
    int paused_frame = frame, paused_minerals = minerals;
    for (int tick = 0; tick < 800; ++tick) game_update(0, 0);
    check(screen == SCREEN_PAUSE && frame == paused_frame && minerals == paused_minerals,
          "paused match holds the game clock and minerals");
    press(KEY_B);
    int saved_frame = frame;
    check(pause_notice == 1, "save with B");
    game_init();
    game_update(KEY_B, KEY_B);
    check(screen == SCREEN_PLAY && original_skirmish_map == map && skirmish_bots == bots &&
          frame == saved_frame, "title B loads exact match");
    check_mapping(expected, bots, human);
    game_update(0, 0);
    check(frame == saved_frame + 1, "loaded match advances");
    press(KEY_START); press(KEY_R);
    check(screen == SCREEN_PLAY && original_skirmish_map == map && skirmish_bots == bots &&
          frame < saved_frame, "restart retains setup");
    check_mapping(expected, bots, human);
}

static void check_fighter_combat(int human)
{
    static const int hp[] = {40, 32, 85};
    static const int range[] = {64, 48, 32};
    static const int damage[] = {6, 5, 11};
    static const int cooldown[] = {19, 12, 25};
    static const int speed[] = {1, 2, 1};
    game_init();
    row(2);
    for (int steps = 0; frontier_human_faction != human && steps < 3; ++steps) press(KEY_RIGHT);
    check(frontier_human_faction == human, "combat player faction selected");
    press(KEY_A);
    int fighter = spawn_unit(SIDE, U_MARINE, 420, 440);
    int target = spawn_unit(ENEMY, U_SCV, 420 + range[human], 440);
    check(fighter >= 0 && target >= 0, "fighter and attack target spawned");
    check(u[fighter].maxhp == hp[human], "player fighter HP");
    check(frontier_actor_range(&u[fighter]) == range[human], "target acquisition range");
    tick_combat(&u[fighter], target);
    check(u[target].hp == u[target].maxhp - damage[human] &&
          u[fighter].cd == cooldown[human], "fighter hits at its own range and cadence");
    move_toward(&u[fighter], 390, 440);
    check(u[fighter].x == 420 - speed[human] && u[fighter].y == 440,
          "fighter moves at its own speed");
}

static void check_team_world(int bots, int allied)
{
    for (int i = 0; i < bots; ++i) {
        Sc64AiWorld world;
        int owner = skirmish_owner_ids[i], seen_human = 0, seen_cpu = 0;
        check(skirmish_ai[i].active && skirmish_ai[i].team == (allied ? ENEMY : owner),
              "CPU team initialized");
        check(skirmish_hostile(SIDE, owner) && skirmish_hostile(owner, SIDE),
              "human and CPU are mutually hostile");
        for (int j = 0; j < bots; ++j) if (i != j) {
            int other = skirmish_owner_ids[j];
            check(!!skirmish_hostile(owner, other) == !allied &&
                  !!skirmish_hostile(other, owner) == !allied,
                  "CPU relations match setup in both directions");
        }
        skirmish_make_world(i, &world);
        for (int j = 0; j < world.count; ++j) {
            if (world.targets[j].player == SIDE) ++seen_human;
            for (int k = 0; k < bots; ++k)
                if (k != i && world.targets[j].player == skirmish_owner_ids[k]) ++seen_cpu;
        }
        check(seen_human == 1 && seen_cpu == (allied ? 0 : bots - 1) &&
              world.count == 1 + (allied ? 0 : bots - 1),
              "AI world contains exactly the living hostile owners");
    }
}

static void check_team_match(int map, int bots, int allied)
{
    game_init();
    check(frontier_cpu_team == 0 && frontier_setup_row == FRONTIER_SETUP_MAP,
          "team defaults to free for all");
    if (map) press(KEY_RIGHT);
    row(FRONTIER_SETUP_BOTS);
    if (bots == 1) press(KEY_LEFT);
    if (bots == 3) press(KEY_RIGHT);
    row(FRONTIER_SETUP_MAP);
    press(KEY_UP);
    check(frontier_setup_row == FRONTIER_SETUP_CPU_FIRST + bots,
          "up from map reaches appended team row");
    press(KEY_RIGHT);
    check(frontier_cpu_team == 1, "right enables CPU team");
    press(KEY_LEFT);
    check(frontier_cpu_team == 0, "left disables CPU team");
    if (allied) press(KEY_LEFT);
    check(frontier_cpu_team == allied, "team choice selected through title");
    press(KEY_A);
    check(screen == SCREEN_PLAY && original_skirmish_map == map && skirmish_bots == bots,
          "team setup starts ordinary match");
    check_team_world(bots, allied);
    press(KEY_START);
    check(screen == SCREEN_PAUSE, "team match pauses");
    press(KEY_B);
    check(pause_notice == 1, "team match saves");
    game_init();
    check(frontier_cpu_team == 0, "fresh title resets team choice");
    press(KEY_B);
    check(screen == SCREEN_PLAY && original_skirmish_map == map && skirmish_bots == bots &&
          frontier_cpu_team == allied, "load restores team choice");
    check_team_world(bots, allied);
    press(KEY_START); press(KEY_R);
    check(screen == SCREEN_PLAY && original_skirmish_map == map && skirmish_bots == bots &&
          frontier_cpu_team == allied, "restart retains team choice");
    check_team_world(bots, allied);
}

static void check_team_combat(int allied)
{
    game_init();
    if (allied) { press(KEY_UP); press(KEY_RIGHT); }
    press(KEY_A);
    int attacker = spawn_unit(ENEMY, U_MARINE, 490, 492);
    int cpu = spawn_unit(RESCUABLE, U_MARINE, 498, 492);
    int human = spawn_unit(SIDE, U_MARINE, 514, 492);
    check(attacker >= 0 && cpu >= 0 && human >= 0, "combat units spawned");
    check(nearest_enemy_typed(490, 492, ENEMY, 64, U_MARINE) == (allied ? human : cpu),
          "attack-move acquisition respects team even when another CPU is closer");
}

static void check_setup_codec(void)
{
    const unsigned char choices[3] = {2, 1, 2};
    unsigned char decoded[3];
    int map, human, allied;
    for (int selected = 0; selected < 3; ++selected)
        for (int team = 0; team <= 1; ++team) {
            int packed = frontier_pack_setup(1, SC_FRONTIER_FACTION, selected, choices, team);
            check(packed == (1 | (2 << 1) | (1 << 3) | (2 << 5) |
                             (selected << 7) | ((SC_FRONTIER_FACTION + 1) << 9) | (team << 11)),
                  "stable setup encoding and team bit");
            map = human = allied = -1;
            decoded[0] = decoded[1] = decoded[2] = 9;
            check(frontier_unpack_setup(packed, SC_FRONTIER_FACTION, &map, &human, decoded, &allied) &&
                  map == 1 && human == selected && allied == team && decoded[0] == 2 &&
                  decoded[1] == 1 && decoded[2] == 2, "setup codec round trip");
            const int invalid[] = {packed | (1 << 12), (packed & ~(3 << 1)) | (3 << 1),
                                   (packed & ~(3 << 3)) | (3 << 3),
                                   (packed & ~(3 << 5)) | (3 << 5),
                                   (packed & ~(3 << 7)) | (3 << 7),
                                   (packed & ~(3 << 9)) | (1 << 11), -1};
            for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
                map = human = allied = 17; decoded[0] = decoded[1] = decoded[2] = 9;
                check(!frontier_unpack_setup(invalid[i], SC_FRONTIER_FACTION, &map, &human, decoded, &allied) &&
                      map == 17 && human == 17 && allied == 17 &&
                      decoded[0] == 9 && decoded[1] == 9 && decoded[2] == 9,
                      "corrupt setup rejected without mutating outputs");
            }
            map = human = allied = 17; decoded[0] = decoded[1] = decoded[2] = 9;
            check(!frontier_unpack_setup(packed, (SC_FRONTIER_FACTION + 1) % 3,
                                         &map, &human, decoded, &allied) &&
                  map == 17 && human == 17 && allied == 17 &&
                  decoded[0] == 9 && decoded[1] == 9 && decoded[2] == 9,
                  "other cartridge setup rejected without mutating outputs");
        }
    for (int old_map = 0; old_map < 2; ++old_map) {
        int legacy = old_map | (2 << 1) | (1 << 3) | (2 << 5) | (SC_FRONTIER_FACTION << 7);
        map = human = allied = 17; decoded[0] = decoded[1] = decoded[2] = 9;
        check(frontier_unpack_setup(legacy, SC_FRONTIER_FACTION, &map, &human, decoded, &allied) &&
              map == old_map && human == SC_FRONTIER_FACTION && allied == 0 && decoded[0] == 2 &&
              decoded[1] == 1 && decoded[2] == 2, "legacy cartridge setup defaults to FFA");
        map = human = allied = 17; decoded[0] = decoded[1] = decoded[2] = 9;
        int ok = frontier_unpack_setup(old_map, SC_FRONTIER_FACTION, &map, &human, decoded, &allied);
        if (SC_FRONTIER_FACTION == 0)
            check(ok && map == old_map && human == 0 && allied == 0 &&
                  decoded[0] == 0 && decoded[1] == 0 && decoded[2] == 0,
                  "earliest setup defaults to Foundry and FFA");
        else
            check(!ok && map == 17 && human == 17 && allied == 17 &&
                  decoded[0] == 9 && decoded[1] == 9 && decoded[2] == 9,
                  "other cartridges reject earliest setup without mutating outputs");
    }
}

static void check_campaign_session(void)
{
    game_init();
    press(KEY_RIGHT);
    row(FRONTIER_SETUP_BOTS);
    press(KEY_RIGHT);
    row(FRONTIER_SETUP_PLAYER);
    press(KEY_RIGHT);
    row(FRONTIER_SETUP_CPU_FIRST);
    press(KEY_RIGHT);
    row(FRONTIER_SETUP_CPU_FIRST + 3);
    press(KEY_RIGHT);
    int player = frontier_human_faction;
    int first_cpu = frontier_cpu_faction[0];
    press(KEY_A);
    press(KEY_START);
    press(KEY_B);
    int saved_frame = frame;

    game_init();
    press(KEY_RIGHT);
    row(FRONTIER_SETUP_BOTS);
    press(KEY_RIGHT);
    press(KEY_SELECT);
    check(frontier_campaign_selected == 0 && frontier_campaign_completed == 0,
          "blank progress selects the first mission");
    press(KEY_DOWN);
    press(KEY_A);
    check(screen == SCREEN_TITLE && frontier_campaign_selected == 1,
          "locked mission cannot launch");
    press(KEY_UP);
    press(KEY_A);
    check(screen == SCREEN_PLAY && skirmish_bots == 1 &&
          frontier_human_faction == SC_FRONTIER_FACTION, "campaign uses cartridge faction and mission setup");
    press(KEY_START);
    press(KEY_R);
    check(screen == SCREEN_PLAY && frame == 1, "pause restart restarts the current mission");
    press(KEY_START);
    press(KEY_B);
    check(screen == SCREEN_TITLE && frontier_campaign_selected == 0,
          "campaign pause B returns to missions");
    press(KEY_B);
    check(frontier_campaign_selected < 0 && original_skirmish_map == 1 &&
          skirmish_bots == 3 && frontier_setup_row == FRONTIER_SETUP_BOTS,
          "leaving campaign restores the skirmish lobby");

    press(KEY_SELECT);
    press(KEY_A);
    destroy_building(owner_command_center(SIDE), ENEMY);
    press(0);
    check(screen == SCREEN_RESULT && lost && !won && !frontier_campaign_completed,
          "losing the headquarters reports defeat and does not unlock a mission");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frame == 1 && frontier_campaign_selected == 0,
          "defeat retries the same mission");

    int required = frontier_campaign_mission(0)->fighters;
    for (int i = 0; i < required - 1; ++i)
        check(spawn_unit(SIDE, U_MARINE, 160, 160) >= 0, "stage trained fighter");
    press(0);
    check(screen == SCREEN_PLAY && !won, "one fighter short does not complete the objective");
    check(spawn_unit(SIDE, U_MARINE, 160, 160) >= 0, "stage last fighter");
    press(0);
    check(screen == SCREEN_RESULT && won && frontier_campaign_completed == 1,
          "first mission records its completion");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_campaign_selected == 1,
          "result A advances to the second mission");

    int forward_post = -1;
    for (int i = 0; i < MAX_BUILDINGS; ++i)
        if (b[i].alive && b[i].owner == ENEMY && b[i].type == B_BARRACKS &&
            b[i].x == FRONTIER_CAMPAIGN_POST_X && b[i].y == FRONTIER_CAMPAIGN_POST_Y)
            forward_post = i;
    check(forward_post >= 0, "raid target present");
    destroy_building(forward_post, SIDE);
    press(0);
    check(screen == SCREEN_RESULT && won && frontier_campaign_completed == 2 &&
          owner_command_center(ENEMY) >= 0, "raid finishes at the forward post");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_campaign_selected == FRONTIER_RELAY_MISSION,
          "raid victory deploys the relay mission");
    check(spawn_build(SIDE, B_DEPOT, FRONTIER_RELAY_X + 40, FRONTIER_RELAY_Y, 0) >= 0,
          "stage a depot outside the relay site");
    int relay = spawn_build(SIDE, B_DEPOT, FRONTIER_RELAY_X, FRONTIER_RELAY_Y, 1);
    check(relay >= 0, "stage an incomplete relay depot");
    press(0);
    check(!frontier_relay_started, "only a completed depot on the marker starts the hold");
    frame = FRONTIER_RELAY_BUILD_LIMIT;
    press(0);
    check(screen == SCREEN_RESULT && lost && frontier_campaign_completed == 2,
          "a missed build deadline reports defeat without awarding progress");

    press(KEY_A);
    relay = spawn_build(SIDE, B_DEPOT, FRONTIER_RELAY_X, FRONTIER_RELAY_Y, 0);
    game_update(0, 0);
    check(relay >= 0 && frontier_relay_depot == relay && frontier_relay_started == frame,
          "a completed depot starts the hold");
    destroy_building(relay, ENEMY);
    frame = frontier_relay_started + FRONTIER_RELAY_HOLD_TICKS - 1;
    press(0);
    check(screen == SCREEN_RESULT && lost && frontier_campaign_completed == 2,
          "relay loss wins precedence over the last hold tick");

    press(KEY_A);
    check(spawn_build(SIDE, B_DEPOT, FRONTIER_RELAY_X, FRONTIER_RELAY_Y, 0) >= 0,
          "stage a new relay after retry");
    press(0);
    frame = frontier_relay_started + FRONTIER_RELAY_HOLD_TICKS - 2;
    game_update(0, 0);
    check(!won, "the hold requires the last live update");
    press(0);
    check(screen == SCREEN_RESULT && won && !lost && frontier_campaign_completed == 3,
          "holding the relay records the third win");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_campaign_selected == FRONTIER_EXPANSION_MISSION,
          "relay victory deploys the expansion mission");
    int home = owner_command_center(SIDE);
    int patch = FRONTIER_EXPANSION_PATCH_FIRST;
    int builder = -1;
    for (int i = 0; i < MAX_UNITS; ++i) {
        if (u[i].alive && u[i].type == U_SCV && u[i].owner == SIDE &&
            u[i].x == cx && u[i].y == cy) { builder = i; break; }
    }
    check(builder >= 0 && home >= 0, "the expansion starts with an engineer and a home depot");
    int forward = spawn_build(SIDE, B_COMMAND, FRONTIER_EXPANSION_X, FRONTIER_EXPANSION_Y, 1);
    check(forward >= 0 && frontier_player_depot(m[patch].x, m[patch].y) == home && supply_cap == 36,
          "a foundation neither receives ore nor provides supply");
    b[forward].build_progress = building_build_time(B_COMMAND) - 1;
    u[builder].order = ORDER_BUILD;
    u[builder].target = forward;
    game_update(0, 0);
    check(frontier_expansion_online && frontier_player_depot(m[patch].x, m[patch].y) == forward &&
          frontier_player_depot(m[0].x, m[0].y) == home && supply_cap == 56,
          "a completed expansion gains supply and attracts only nearby resource trips");
    u[builder].order = ORDER_MINE;
    u[builder].target = patch;
    u[builder].carry = 8;
    u[builder].x = b[forward].x + 24;
    u[builder].y = b[forward].y;
    game_update(0, 0);
    check(frontier_expansion_ore == 8 && !u[builder].carry && !won,
          "one real ore delivery goes to the second command center");
    destroy_building(forward, ENEMY);
    game_update(0, 0);
    check(!frontier_expansion_online && !frontier_expansion_ore && supply_cap == 36 &&
          frontier_player_depot(m[patch].x, m[patch].y) == home,
          "a destroyed expansion loses its staged deliveries and falls back to the home depot");
    forward = spawn_build(SIDE, B_COMMAND, FRONTIER_EXPANSION_X, FRONTIER_EXPANSION_Y, 0);
    check(forward >= 0, "stage a rebuilt expansion");
    frontier_expansion_ore = FRONTIER_EXPANSION_ORE - 8;
    u[builder].carry = 8;
    game_update(0, 0);
    check(screen == SCREEN_RESULT && won && !lost && frontier_campaign_completed == 4,
          "the final delivery records the fourth win");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_campaign_selected == FRONTIER_SPLIT_MISSION,
          "the fourth result deploys the split-front mission");
    int guard = spawn_unit(SIDE, U_MARINE, FRONTIER_SPLIT_X, FRONTIER_SPLIT_NORTH);
    int south = spawn_unit(SIDE, U_MARINE, FRONTIER_SPLIT_X, FRONTIER_SPLIT_SOUTH);
    int worker = spawn_unit(SIDE, U_SCV, FRONTIER_SPLIT_X + 16, FRONTIER_SPLIT_SOUTH);
    check(guard >= 0 && south >= 0 && worker >= 0, "stage two combatants and a worker");
    frame = FRONTIER_SPLIT_SECOND_WAVE + 1;
    frontier_split_check(frontier_campaign_mission(FRONTIER_SPLIT_MISSION));
    check(frontier_split_occupied == 3 && frontier_split_hold_ticks == 1,
          "simultaneous occupation starts the hold");

    u[south].x -= FRONTIER_SPLIT_RADIUS + 1;
    frontier_split_check(frontier_campaign_mission(FRONTIER_SPLIT_MISSION));
    check(frontier_split_occupied == 1 && !frontier_split_hold_ticks && !won,
          "vacating the south front clears the hold even with a worker there");

    frame = FRONTIER_SPLIT_DEADLINE;
    press(0);
    check(screen == SCREEN_RESULT && lost && !won && frontier_campaign_completed == 4,
          "missing the split-front deadline preserves the prior unlock");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frame == 1 && !frontier_split_hold_ticks,
          "split-front retry clears the timer and result");

    for (int i = 0; i < MAX_UNITS; ++i) {
        if (!u[i].alive || u[i].owner != SIDE || u[i].type != U_MARINE) continue;
        u[i].x = FRONTIER_SPLIT_X + i % 4 * 5;
        u[i].y = (u[i].y < 150 ? FRONTIER_SPLIT_NORTH : FRONTIER_SPLIT_SOUTH) + i % 3 * 5;
    }
    frame = FRONTIER_SPLIT_SECOND_WAVE;
    frontier_split_hold_ticks = FRONTIER_SPLIT_HOLD_TICKS - 2;
    game_update(0, 0);
    check(!won, "split-front victory requires the last live update");
    game_update(0, 0);
    check(screen == SCREEN_RESULT && won && !lost && frontier_campaign_completed == 5,
          "split-front win records the fifth completion");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_campaign_selected == FRONTIER_EVAC_MISSION,
          "the fifth result deploys evacuation");
    int courier = frontier_evac_courier;
    int other = spawn_unit(SIDE, U_SCV, FRONTIER_EVAC_CORE_X, FRONTIER_EVAC_CORE_Y);
    check(courier >= 0 && other >= 0, "both a tagged courier and an ordinary worker exist");
    u[courier].x = FRONTIER_EVAC_LIFT_X;
    u[courier].y = FRONTIER_EVAC_LIFT_Y;
    frontier_evac_check();
    check(!frontier_evac_loaded && !won, "only the tagged courier can collect the core");

    u[courier].x = FRONTIER_EVAC_CORE_X + FRONTIER_EVAC_CORE_RADIUS + 1;
    u[courier].y = FRONTIER_EVAC_CORE_Y;
    frontier_evac_check();
    check(!frontier_evac_loaded, "a near miss leaves the core on its marker");
    --u[courier].x;
    frontier_evac_check();
    check(frontier_evac_loaded && !won, "entering the pickup radius loads the core");
    u[courier].x = FRONTIER_EVAC_LIFT_X;
    u[courier].y = FRONTIER_EVAC_LIFT_Y;
    frontier_evac_check();
    check(!won, "hostile fighters can contest the lift");

    hit_target_impl_ex(courier, 200, U_MARINE, ENEMY, -1, 0);
    check(!frontier_evac_courier_alive(), "lethal combat invalidates the courier identity");
    check(spawn_unit(SIDE, U_SCV, FRONTIER_EVAC_LIFT_X, FRONTIER_EVAC_LIFT_Y) == courier,
          "a trained engineer can reuse the dead courier slot before the outcome check");
    press(0);
    check(screen == SCREEN_RESULT && lost && !won && frontier_campaign_completed == 5,
          "another engineer cannot extract a fallen courier's core");

    press(KEY_A);
    courier = frontier_evac_courier;
    check(courier >= 0 && !frontier_evac_loaded && frame == 1, "retry resets the courier and core");
    u[courier].x = FRONTIER_EVAC_CORE_X;
    u[courier].y = FRONTIER_EVAC_CORE_Y;
    frontier_evac_check();
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == ENEMY && u[i].type == U_MARINE)
            hit_target_impl_ex(i, 200, U_MARINE, SIDE, -1, 0);
    u[courier].x = FRONTIER_EVAC_LIFT_X;
    u[courier].y = FRONTIER_EVAC_LIFT_Y;
    game_update(0, 0);
    check(screen == SCREEN_RESULT && won && !lost && frontier_campaign_completed == 6,
          "a live loaded courier extracts after the lift is clear");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_campaign_selected == FRONTIER_WORKS_MISSION,
          "the sixth result deploys production interdiction");
    int north_works = frontier_works[0].building;
    int south_works = frontier_works[1].building;
    check(frontier_works_alive(0) && frontier_works_alive(1) &&
          b[north_works].queue_count == 1 && b[south_works].queue_count == 1,
          "both works begin with real production queues");
    int raider = find_unit_slot();
    b[north_works].queue_progress = unit_build_time(U_MARINE) - 1;
    update_production();
    check(u[raider].alive && u[raider].owner == ENEMY && u[raider].order == ORDER_ATTACK_MOVE &&
          !b[north_works].queue_count, "normal production sends a freshly trained raider toward home");

    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == ENEMY &&
            dist2(u[i].x, u[i].y, FRONTIER_WORKS_X, FRONTIER_WORKS_NORTH) < 15 * 15)
            hit_target_impl_ex(i, 200, U_MARINE, SIDE, -1, 0);
    destroy_building(north_works, SIDE);
    frontier_works_check();
    int blocker = spawn_unit(SIDE, U_SCV, FRONTIER_WORKS_X, FRONTIER_WORKS_NORTH);
    check(blocker >= 0 && frontier_works[0].spare, "an intact lane can support one replacement");
    frame = frontier_works[0].rebuild_tick;
    frontier_works_check();
    check(!frontier_works_alive(0) && frontier_works[0].spare && !won,
          "occupied ruin cannot receive a new foundation");
    u[blocker].x -= 32;
    int rebuild_worker = find_unit_slot();
    frontier_works_check();
    north_works = frontier_works[0].building;
    check(frontier_works_alive(0) && b[north_works].under_construction &&
          !b[north_works].queue_count && u[rebuild_worker].order == ORDER_BUILD &&
          u[rebuild_worker].target == north_works, "a clear ruin receives a shell and a real builder");
    b[north_works].build_progress = building_build_time(B_BARRACKS) - 1;
    game_update(0, 0);
    check(building_complete(north_works) && b[north_works].queue_count && !frontier_works[0].spare,
          "the builder restores production and uses the only replacement");
    destroy_building(north_works, SIDE);
    int replacement = spawn_build(SIDE, B_BARRACKS, 196, 112, 0);
    int friendly = spawn_unit(SIDE, U_MARINE, 200, 90);
    check(replacement == north_works && friendly >= 0, "a player building can reuse the old works slot");
    frontier_works_dispatch(replacement, friendly);
    check(u[friendly].order == ORDER_IDLE && !frontier_works_alive(0),
          "a recycled player building neither counts nor launches a raid");
    destroy_building(south_works, SIDE);
    press(0);
    check(screen == SCREEN_RESULT && won && !lost && frontier_campaign_completed == 7,
          "simultaneous shutdown awards the seventh victory");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_campaign_selected == FRONTIER_RELIEF_MISSION,
          "the seventh result deploys the relief operation");
    int north_shelter = frontier_relief_shelter[0], south_shelter = frontier_relief_shelter[1];
    int relief_worker = -1;
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == SIDE && u[i].type == U_SCV &&
            u[i].x == FRONTIER_RELIEF_ENGINEER_X && u[i].y == FRONTIER_RELIEF_ENGINEER_Y)
            relief_worker = i;
    check(relief_worker >= 0 && frontier_relief_alive(0) && frontier_relief_alive(1),
          "both damaged shelters and the relief engineer deploy");

    int initial_hp = b[north_shelter].hp;
    u[relief_worker].x = FRONTIER_RELIEF_X - FRONTIER_RELIEF_RANGE - 1;
    u[relief_worker].y = FRONTIER_RELIEF_NORTH;
    frontier_relief_repair(0);
    check(b[north_shelter].hp == initial_hp, "worker beyond the service radius cannot repair");
    ++u[relief_worker].x;
    u[relief_worker].order = ORDER_MOVE;
    frontier_relief_repair(0);
    check(b[north_shelter].hp == initial_hp, "a passing engineer does not repair on the move");
    u[relief_worker].order = ORDER_IDLE;
    int contest = spawn_unit(ENEMY, U_MARINE, FRONTIER_RELIEF_X + FRONTIER_RELIEF_HOSTILE_RANGE,
                             FRONTIER_RELIEF_NORTH);
    check(contest >= 0, "stage a raider at the contest radius");
    frontier_relief_repair(0);
    check(b[north_shelter].hp == initial_hp, "an adjacent raider blocks relief even with an idle engineer");
    hit_target_impl_ex(contest, 200, U_MARINE, SIDE, -1, 0);

    minerals = FRONTIER_RELIEF_COST - 1;
    frontier_relief_repair(0);
    check(b[north_shelter].hp == initial_hp && minerals == FRONTIER_RELIEF_COST - 1,
          "repair cannot overdraw the mineral bank");
    minerals = FRONTIER_RELIEF_COST;
    frontier_relief_repair(0);
    check(b[north_shelter].hp == initial_hp + FRONTIER_RELIEF_RATE && minerals == 0,
          "one repair pulse spends the agreed ore and changes only the attended shelter");
    check(b[south_shelter].hp == 270, "the other shelter is untouched");

    destroy_building(north_shelter, ENEMY);
    press(0);
    check(screen == SCREEN_RESULT && lost && !won && frontier_campaign_completed == 7,
          "destruction of either shelter defeats the mission");
    press(KEY_A);
    north_shelter = frontier_relief_shelter[0];
    south_shelter = frontier_relief_shelter[1];
    check(screen == SCREEN_PLAY && b[north_shelter].hp == 250 && b[south_shelter].hp == 270,
          "retry restores the original damaged shelters");
    b[north_shelter].hp = b[north_shelter].maxhp;
    b[south_shelter].hp = b[south_shelter].maxhp;
    frame = FRONTIER_RELIEF_LAST - FRONTIER_RELIEF_PERIOD;
    frontier_relief_check(frontier_campaign_mission(FRONTIER_RELIEF_MISSION));
    check(!won, "full shelters still await the last raid");
    contest = spawn_unit(ENEMY, U_MARINE, 480, 220);
    frame = FRONTIER_RELIEF_LAST + FRONTIER_RELIEF_PERIOD;
    frontier_relief_check(frontier_campaign_mission(FRONTIER_RELIEF_MISSION));
    check(!won, "a surviving raider prevents the repaired shelters from reopening");
    hit_target_impl_ex(contest, 200, U_MARINE, SIDE, -1, 0);
    frame += FRONTIER_RELIEF_PERIOD - 1;
    press(0);
    check(screen == SCREEN_RESULT && won && !lost && frontier_campaign_completed == 8,
          "the final cleared raid and both restored shelters award the eighth victory");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_campaign_selected == FRONTIER_SIGNAL_MISSION,
          "eighth victory deploys the signal operation");
    const FrontierCampaignMission *signal = frontier_campaign_mission(FRONTIER_SIGNAL_MISSION);
    int workers[2] = {-1, -1};
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == SIDE && IS_WORKER(u[i].type) && u[i].x == 290)
            workers[u[i].y == FRONTIER_SIGNAL_SOUTH] = i;
    check(workers[0] >= 0 && workers[1] >= 0 && frontier_signal_alive(0) && frontier_signal_alive(1),
          "two engineers and posts deploy");
    for (int site = 0; site < 2; ++site) {
        u[workers[site]].x = FRONTIER_SIGNAL_X - FRONTIER_SIGNAL_RANGE;
        u[workers[site]].y = frontier_signal_y[site];
        u[workers[site]].order = ORDER_IDLE;
    }
    frame = FRONTIER_SIGNAL_PERIOD;
    minerals = FRONTIER_SIGNAL_COST - 1;
    frontier_signal_check(signal);
    check(!frontier_signal_pulses, "paired signal requires sufficient ore");
    minerals = FRONTIER_SIGNAL_COST;
    u[workers[1]].order = ORDER_MOVE;
    frontier_signal_check(signal);
    check(!frontier_signal_pulses && minerals == FRONTIER_SIGNAL_COST, "both engineers must be idle");
    u[workers[1]].order = ORDER_IDLE;
    frontier_signal_check(signal);
    check(frontier_signal_pulses == 1 && !minerals, "paired pulse spends ore");
    b[frontier_signal_post[0]].alive = 0;
    press(0);
    check(screen == SCREEN_RESULT && lost && !won, "losing a post defeats the operation");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_signal_pulses == 0 && frontier_signal_alive(0),
          "retry restores signal stations and progress");
    frontier_signal_pulses = FRONTIER_SIGNAL_PULSES;
    frame = FRONTIER_SIGNAL_WAVE;
    frontier_signal_check(signal);
    check(!won, "counterattack must be defeated after synchronization");
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == ENEMY) u[i].alive = 0;
    press(0);
    check(screen == SCREEN_RESULT && won && !lost && frontier_campaign_completed == 9,
          "synchronized posts and defeated counterattack award the ninth victory");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_campaign_selected == FRONTIER_FINALE_MISSION,
          "ninth victory deploys finale");
    const FrontierCampaignMission *finale = frontier_campaign_mission(FRONTIER_FINALE_MISSION);
    b[frontier_finale_relay].alive = 0;
    press(0);
    check(screen == SCREEN_RESULT && lost && !won && frontier_campaign_completed == 9,
          "destroyed relay loses the finale");
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_finale_alive() && !frontier_finale_started,
          "finale retry restores the relay");
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == ENEMY) u[i].alive = 0;
    int fighter = -1;
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == SIDE && !IS_WORKER(u[i].type)) { fighter = i; break; }
    check(fighter >= 0 && frontier_finale_alive(), "finale fields fighters and relay");
    u[fighter].x = FRONTIER_FINALE_X; u[fighter].y = FRONTIER_FINALE_Y;
    frame = 10; frontier_finale_check(finale);
    check(frontier_finale_started == 10 && !won, "fighter activates cleared relay");
    frame = 10 + 12 * 30; frontier_finale_check(finale);
    frame = 10 + FRONTIER_FINALE_HOLD; frontier_finale_check(finale);
    check(!won, "surviving counterattack prevents victory");
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == ENEMY) u[i].alive = 0;
    press(0);
    check(screen == SCREEN_RESULT && won && frontier_campaign_completed == 10, "finale victory recorded");
    press(KEY_A);
    check(screen == SCREEN_TITLE && frontier_campaign_selected == FRONTIER_FINALE_MISSION,
          "final result returns to missions");
    press(KEY_DOWN);
    press(KEY_A);
    check(screen == SCREEN_PLAY && frontier_campaign_selected == 0, "completed missions can be replayed");

    game_init();
    check(frontier_campaign_completed == 10, "fresh boot reads campaign completion");
    game_update(KEY_B, KEY_B);
    check(screen == SCREEN_PLAY && frame == saved_frame && frontier_campaign_selected < 0 &&
          original_skirmish_map == 1 && skirmish_bots == 3 && frontier_cpu_team &&
          frontier_human_faction == player && frontier_cpu_faction[0] == first_cpu,
          "campaign progression and quitting preserve the saved skirmish");
}

int main(void)
{
    gba_init();
    check_setup_codec();
    check_team_combat(0);
    check_team_combat(1);
    for (int human = 0; human < 3; ++human)
        check_fighter_combat(human);
    for (int map = 0; map < ORIGINAL_MAP_COUNT; ++map)
        for (int bots = 1; bots <= 3; ++bots)
            for (int allied = 0; allied <= 1; ++allied)
                check_team_match(map, bots, allied);
    for (int map = 0; map < ORIGINAL_MAP_COUNT; ++map)
        for (int bots = 1; bots <= 3; ++bots)
            for (int human = 0; human < 3; ++human)
                play_match(map, bots, human);
    check_campaign_session();
    printf("Frontier faction cartridge %d: skirmish, campaign, saves and retry passed.\n",
           SC_FRONTIER_FACTION);
    return 0;
}
