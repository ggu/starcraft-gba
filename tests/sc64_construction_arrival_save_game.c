/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Save/load and malicious-candidate checks for persistent build intents. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../starcraft/game.c"
#include "sc64_save_candidate_fixture.h"

#if !defined(SC64_RACES) || !defined(SC64_UNIFIED) || \
    !defined(SC64_IMPORTED_SKIRMISH) || !defined(SC64_CAMPAIGN_RACE)
#error "Build with one canonical full race host profile"
#endif

static Unit before_units[MAX_UNITS];
static Building before_buildings[MAX_BUILDINGS];

static void candidate_unit_encode(RaceSave *save, int slot, const Unit *unit)
{
#if defined(SC64_LATE_TERRAN_STORAGE) || defined(SC64_ZP_CAMPAIGN_STORAGE)
#ifdef SC64_ZP_FULL_STORAGE
#ifdef SC64_P7_TYPED_COMPACT_ENABLED
    assert(sc64_p7_typed_unit_encode(&save->units[slot], unit,
                                     (unsigned)(race_cols * 16),
                                     (unsigned)(race_rows * 16)));
#elif defined(SC64_Z7_DERIVED_SAVE)
    assert(sc64_derived_unit_encode(&save->units[slot], unit,
                                   (unsigned)(race_cols * 16),
                                   (unsigned)(race_rows * 16)));
#else
    assert(sc64_zp_unit_save_encode(&save->units[slot], unit,
                                    (unsigned)(race_cols * 16),
                                    (unsigned)(race_rows * 16)));
#endif
#else
    assert(sc64_unit_save_encode(&save->units[slot], unit,
                                 (unsigned)(race_cols * 16),
                                 (unsigned)(race_rows * 16)));
#endif
#else
    for (unsigned i = 0; i < RACE_UNIT_WORDS; ++i) {
        int value;
        memcpy(&value, (const u8 *)unit + i * sizeof(int), sizeof(value));
        save->units[slot][i] = (s16)value;
    }
#endif
}

static void set_candidate_worker(RaceSave *save, int worker, int mutation,
                                 int human_race)
{
    Unit unit;
    assert(race_save_decode_unit(save, (unsigned)worker,
                                 (unsigned)(race_cols * 16),
                                 (unsigned)(race_rows * 16), &unit));
    switch (mutation) {
    case 0: /* A valid non-worker unit keeps the pending order. */
        unit.type = human_race == R_TER ? U_MARINE :
                    human_race == R_ZERG ? U_ZERGLING : U_ZEALOT;
        unit.maxhp = sc64_race_unit_rule(unit.type)->hp;
        unit.armor = sc64_race_unit_armor(unit.type);
        if (unit.hp > unit.maxhp) unit.hp = unit.maxhp;
        break;
    case 1: /* The other player's race does not match this building. */
        unit.owner = ENEMY;
        break;
    case 2: /* A valid building enum from another race is not this intent. */
        unit.target = human_race == R_TER ? B_PYLON : B_DEPOT;
        break;
    case 3: /* Destination is outside the saved world geometry. */
        unit.tx = race_cols * 16;
        break;
    default: assert(0); return;
    }
    candidate_unit_encode(save, worker, &unit);
}

static int worker_and_building(int race, int *worker_type, int *building_type)
{
    if (race == R_TER) {
        *worker_type = U_SCV; *building_type = B_DEPOT;
    } else if (race == R_ZERG) {
        *worker_type = U_DRONE; *building_type = B_SPAWNING_POOL;
    } else {
        *worker_type = U_PROBE; *building_type = B_PYLON;
    }
    return 1;
}

static int new_game(int race, int *worker_type, int *building_type,
                    int *worker, int *site_x, int *site_y)
{
    game_init();
    race_mode = 1;
    race_human = race;
    race_bots = 1;
    race_skirmish_map = 0;
    race_bot_races[0] = (race + 1) % 3;
    race_skirmish_init();
    screen = SCREEN_PLAY;
    worker_and_building(race, worker_type, building_type);
    *worker = -1;
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == SIDE && u[i].type == *worker_type) {
            *worker = i; break;
        }
    if (*worker < 0 || !race_skirmish_site_for(SIDE, *building_type,
                                               site_x, site_y)) return 0;
    /* Keep the intent pending for a short, deterministic travel interval. */
    u[*worker].x = *site_x - 52;
    u[*worker].y = *site_y;
    u[*worker].order = ORDER_IDLE;
    u[*worker].target = -1;
    minerals = 5000;
    gas = 1000;
    return 1;
}

static void assert_world_unchanged(void)
{
    assert(memcmp(before_units, u, sizeof(u)) == 0);
    assert(memcmp(before_buildings, b, sizeof(b)) == 0);
}

static void run_race(int race)
{
    RaceSave good, bad;
    int worker_type, building_type, worker, x, y, old_minerals, old_gas;
    assert(new_game(race, &worker_type, &building_type, &worker, &x, &y));
    old_minerals = minerals; old_gas = gas;
    assert(race_start_build(SIDE, worker, building_type, x, y));
    assert(u[worker].order == ORDER_BUILD_PENDING &&
           u[worker].target == building_type && u[worker].tx == x &&
           u[worker].ty == y);
    assert(minerals == old_minerals && gas == old_gas);
    for (int i = 0; i < MAX_BUILDINGS; ++i)
        assert(!b[i].alive || b[i].owner != SIDE || b[i].type != building_type ||
               b[i].x != x || b[i].y != y);

    /* Pending intent survives the real profile-selected SRAM codec. */
    assert(race_save_game());
    fixture_capture_save(&good);
    u[worker].order = ORDER_IDLE; u[worker].target = -1;
    assert(race_load_game());
    assert(u[worker].alive && u[worker].order == ORDER_BUILD_PENDING &&
           u[worker].target == building_type && u[worker].tx == x &&
           u[worker].ty == y);
    assert(minerals == old_minerals && gas == old_gas);

    /* Dead slots can retain historical order bits; save/load ignores them. */
    u[worker].alive = 0;
    assert(race_save_game());
    assert(race_load_game());
    assert(!u[worker].alive && u[worker].order == ORDER_BUILD_PENDING);

    /* Build four corrupt but structurally encodable candidates. Each must be
       rejected before it can mutate live actors, buildings, or the wallet. */
    for (int mutation = 0; mutation < 4; ++mutation) {
        bad = good;
        set_candidate_worker(&bad, worker, mutation, race);
        write_candidate_record(&bad);
        memcpy(before_units, u, sizeof(u));
        memcpy(before_buildings, b, sizeof(b));
        int minerals_before = minerals, gas_before = gas;
        assert(!race_load_game());
        assert_world_unchanged();
        assert(minerals == minerals_before && gas == gas_before);
    }

    /* Restore the valid pending save, then let the real update loop commit. */
    write_candidate_record(&good);
    assert(race_load_game());
    old_minerals = minerals; old_gas = gas;
    for (int tick = 0; tick < 256 && u[worker].order == ORDER_BUILD_PENDING &&
         u[worker].alive; ++tick) game_update(0, 0);
    int building = -1;
    for (int i = 0; i < MAX_BUILDINGS; ++i)
        if (b[i].alive && b[i].owner == SIDE && b[i].type == building_type &&
            b[i].x == x && b[i].y == y) { assert(building < 0); building = i; }
    assert(building >= 0 && b[building].under_construction &&
           b[building].build_progress >= 0);
    assert(minerals < old_minerals || gas < old_gas);
    if (race == R_TER)
        assert(u[worker].alive && u[worker].order == ORDER_BUILD &&
               u[worker].target == building);
    else if (race == R_PROTOSS)
        assert(u[worker].alive && u[worker].order == ORDER_IDLE);
    else
        assert(!u[worker].alive);
#ifdef SC64_CONSTRUCTION_HP
    /* The release clock belongs to the paid site, not the player or
     * worker. A new save may contain both old and new foundations. */
    if (race == R_TER) {
        Building *site = &b[building];
        assert(building_construction_time(site) == 753);
        site->build_progress = 401;
        site->hp = 273; /* CHP1 Depot at 401, minus 17 damage. */
        assert(race_save_game());
        fixture_capture_save(&good);
        assert(good.state[SC64_CONSTRUCTION_SAVE_MARKER_INDEX] == SC64_CONSTRUCTION_SAVE_MARKER);
        good.state[SC64_CONSTRUCTION_SAVE_MARKER_INDEX] = SC64_CONSTRUCTION_SAVE_CHP1;
        write_candidate_record(&good);
        assert(race_load_game() && site->hp == 273 && site->build_progress == 401);
        assert(building_construction_time(site) == 750);
        int fresh = spawn_build(SIDE, B_DEPOT, x + 80, y, 1);
        assert(fresh >= 0 && building_construction_time(&b[fresh]) == 753);
        assert(race_save_game() && race_load_game());
        assert(building_construction_time(site) == 750 &&
               building_construction_time(&b[fresh]) == 753);
        for (int p = 401; p < 750; ++p) {
            assert(site->under_construction && site->build_progress == p);
            assert(site->hp == 50 + 450 * p / 750 - 17);
            race_construction_worker_tick(worker);
        }
        assert(!site->under_construction && site->hp == 483);
        assert(!(site->flags & SC64_CHP1_SITE) && u[worker].order == ORDER_IDLE);
    }
#endif
    printf("construction intent save/load/validation/commit race=%d building=%d\n",
           race, building);
}

static void tap_cancel(int slot)
{
    selected_building = slot;
    assert(box_state == 0);
    game_update(KEY_L, KEY_L);
    game_update(0, 0);
}

static void run_paid_refinery(void)
{
    int worker_type, building_type, worker, x, y;
    assert(new_game(R_TER, &worker_type, &building_type, &worker, &x, &y));
    assert(field_geyser_count > 0);
    x = field_geysers[0].x;
    y = field_geysers[0].y;
    /* Use a player build order and the normal paid commit at arrival. */
    u[worker].x = x;
    u[worker].y = y;
    minerals = 154;
    const int gas_before = gas;
#ifdef SC64_SOURCE_GAS
    sc64_geyser_consumed[0] = 40;
#endif
    assert(race_start_build(SIDE, worker, B_REFINERY, x, y));
    assert(minerals == 154);
    race_pending_build_tick(worker);
    const int slot = u[worker].target;
    assert(slot >= 0 && slot < MAX_BUILDINGS && u[worker].order == ORDER_BUILD);
    assert(b[slot].alive && b[slot].under_construction && b[slot].type == B_REFINERY);
    assert(b[slot].level == PAID_REFINERY && minerals == 54 && gas == gas_before);
    assert(!can_place_except_worker(B_REFINERY, x, y, worker));

    /* Restore the real journal before dispatching the ordinary L gesture. */
    assert(race_save_game());
    b[slot].level = 0;
    assert(race_load_game());
    assert(b[slot].level == PAID_REFINERY && u[worker].target == slot);

    /* A checksum-valid newer record with an unknown receipt value must
       recover the valid earlier foundation and its original payment. */
    b[slot].level = PAID_REFINERY + 1;
    assert(race_save_game() && race_load_game());
    assert(b[slot].level == PAID_REFINERY && minerals == 54);

    selected_building = slot;
    cx = x; cy = y;
    game_update(KEY_L, KEY_L);
    game_update(KEY_L | KEY_RIGHT, KEY_RIGHT);
    game_update(0, 0);
    assert(b[slot].alive && minerals == 54);

    b[slot].owner = ENEMY;
    tap_cancel(slot);
    assert(b[slot].alive && minerals == 54);
    b[slot].owner = SIDE;
    b[slot].level = 0;
    tap_cancel(slot);
    assert(b[slot].alive && minerals == 54); /* legacy or scripted */
    b[slot].level = PAID_REFINERY;
    b[slot].under_construction = 0;
    tap_cancel(slot);
    assert(b[slot].alive && minerals == 54);
    b[slot].under_construction = 1;

    tap_cancel(slot);
    assert(!b[slot].alive && !b[slot].level && selected_building < 0);
    assert(minerals == 129 && gas == gas_before);
    assert(u[worker].alive && u[worker].order == ORDER_IDLE && u[worker].target == -1);
    assert(can_place_except_worker(B_REFINERY, x, y, worker));
#ifdef SC64_SOURCE_GAS
    assert(sc64_geyser_consumed[0] == 40);
#endif
    tap_cancel(slot);
    assert(minerals == 129);
    assert(race_save_game() && race_load_game());
    assert(!b[slot].alive && !b[slot].level && minerals == 129);

    /* A direct authored removal, or an older reader that retires the source
       building, leaves the historical receipt in the existing wire row. */
    b[slot].level = PAID_REFINERY;
    assert(race_save_game() && race_load_game());
    assert(!b[slot].alive && !b[slot].level && minerals == 129);
    b[slot].alive = 1;
    b[slot].under_construction = 0;
    b[slot].build_progress = 0;
    b[slot].hp = b[slot].maxhp;
    b[slot].level = PAID_REFINERY;
    assert(race_save_game() && race_load_game());
    assert(b[slot].alive && !b[slot].under_construction && !b[slot].level);
    tap_cancel(slot);
    assert(b[slot].alive && minerals == 129);
    puts("paid refinery L cancel, gas account, and SRAM checks passed");
}

int main(void)
{
    gba_init();
    run_paid_refinery();
    run_race(R_TER);
    run_race(R_ZERG);
    run_race(R_PROTOSS);
    puts("canonical construction intent save qualification passed");
    return 0;
}
