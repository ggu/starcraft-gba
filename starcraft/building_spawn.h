/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifdef SC_ORIGINAL_SKIRMISH
/* Current friendly drop-off sites, derived from the building table after
 * construction, destruction or loading. Never serialized. */
static u8 frontier_depot_slots[MAX_BUILDINGS];
static s8 frontier_first_depot[5];
static int frontier_depot_count = -1;
#endif

static int
spawn_build(int owner, int type, int x, int y, int constructing)
{
#ifdef SC_FRONTIER_TARGET_GRID
    frontier_target_grid_active = 0;
#endif
    int i = find_build_slot();
    if (i < 0)
	return -1;
#ifdef SC64_EXPERIMENTAL_RESEARCH_JOBS
    /* Skip an unresolved dead slot without starving other free slots. */
    while (i<MAX_BUILDINGS && (b[i].alive || sc64_pr_stage_job_marked(&b[i]))) ++i;
    if (i>=MAX_BUILDINGS) return -1;
#endif
#ifdef SC64_SHARED_NUKE_PROBE
    race_nuke_forget_building(i);
#endif
#ifdef SC64_RANGE_WORK
    sc64_range_route_forget_target(MAX_UNITS+i);
#endif
#if SC64_PSC_TARGET_HOOK
    race_scarab_probe_target_invalidate(MAX_UNITS+i);
#endif
#ifdef SC64_BATTLECRUISER_YAMATO_EXPERIMENT
    race_bc_yamato_target_removed((unsigned)(MAX_UNITS+i));
#endif
#ifdef SC64_CAMPAIGN_CONTROLLER_HOST_STAGE
    sc64_current_building[i] = 255;
#endif
    /* A reused slot must never inherit an old worker order. */
    for (int j = 0; j < MAX_UNITS; ++j)
        if (u[j].alive && u[j].order == ORDER_BUILD && u[j].target == i) {
            u[j].order = ORDER_IDLE; u[j].target = -1;
        }
    /* Destruction leaves the selection index on the dead slot; a new
       structure there must not inherit it (and its selected vital bar). */
    if (selected_building == i)
        selected_building = -1;
#ifdef SC64_P7_PROJECTILES_ENABLED
    race_p7_projectile_clear_references(MAX_UNITS+i);
#endif
#ifdef SC64_IMPACT_EVENTS
    race_impact_clear_target(MAX_UNITS + i);
#endif
#ifdef SC64_SHIELD_FLASH_ENABLED
    sc64_shield_flash_clear_actor(MAX_UNITS + i);
#endif
#ifdef SC64_PROJECTILE_DEPTH
    sc64_trace_forget_ref(MAX_UNITS + i);
#endif
#ifdef SC64_DIRECT_ATTACK
    sc64_direct_attack_clear_references(MAX_UNITS + i);
#endif
#ifdef SC64_BATTERY_SERVICE_ENABLED
    race_battery_clear_building_references(i);
#endif
#ifdef SC64_SHARED_BUNKER
    race_bunker_clear_slot(i);
#endif
#ifdef SC64_NYDUS_ENABLED
    race_nydus_note_building_lost(i);
#endif
    b[i].x = x;
#if defined(SC64_BACKWATER) || defined(SC64_UNIFIED)
#if defined(SC64_T4_RUNTIME) || defined(SC64_ZP_CAMPAIGN_ACTORS)
    invincible_buildings[i] = (u8)(
#ifdef SC64_ZP_CAMPAIGN_ACTORS
        (sc64_zp_building_flags(type) & SC64_ZP_ACTOR_INVINCIBLE) != 0 ||
#endif
#ifdef SC64_T4_RUNTIME
        sc64_race_t4_building_intrinsically_invincible(type)
#else
        0
#endif
        );
#else
    invincible_buildings[i] = 0;
#endif
#endif
    b[i].y = y;
    b[i].owner = owner;
    b[i].type = type;
    b[i].alive = 1;
    b[i].queue_head = 0;
    b[i].queue_count = 0;
    b[i].queue_progress = 0;
    b[i].build_progress = 0;
    b[i].under_construction = constructing;
    b[i].level = 0;
    b[i].maxhp = type == B_COMMAND ? 1500 : type == B_HATCHERY ? 1250 :
	type == B_BUNKER ? 350 : type == B_INFESTED_COMMAND ? 1500 : type == B_CREEP_COLONY ? 400 :
	type == B_BARRACKS ? 1000 : type == B_ACADEMY ? 600 : type == B_ENG_BAY ? 850 :
	type == B_REFINERY ? 750 : 500;
#ifdef SC64_RACES
    b[i].maxhp=sc64_race_building_max_hp(type);
#ifdef SC64_ZP_CAMPAIGN_ACTORS
    { int hp = sc64_zp_building_default_hp(type); if (hp) b[i].maxhp = hp; }
#endif
#ifdef SC64_EXPERIMENTAL_RESEARCH_Q8_COMBAT
    sc64_pr_hp_debt[MAX_UNITS+i]=0;
#endif
    b[i].shield=sc64_race_building_shields(type);
    b[i].raw_type=b[i].raw_owner=-1;b[i].flags=b[i].shield_remainder=0;
    if (race_building_can_burn(&b[i])) b[i].shield_remainder=NEUTRAL*256;
#ifdef SC64_ZP_CAMPAIGN_ACTORS
    { const Sc64ZpBuildingFact *zp = sc64_zp_building_fact(type);
      if (zp) { b[i].shield = zp->shields;
        b[i].raw_type = sc64_race_raw_building(type); } }
#endif
#ifdef SC64_CONSTRUCTION_HP
    if (constructing)
        b[i].shield = (unsigned short)sc64_construction_shield_start(b[i].shield);
#endif
#ifdef SC64_P5_SHUTTLE_ENABLED
    if (race_p5_active()) {
        b[i].raw_type = sc64_race_raw_building(type);
        b[i].raw_owner = race_p5_product_source_owner(owner);
    }
#endif
#ifdef SC64_Z6_RUNTIME
    if (race_z6_active()) {
        b[i].raw_type = sc64_race_raw_building(type);
        b[i].raw_owner = race_z6_product_source_owner(owner);
    }
#endif
#ifdef SC64_Z7_RUNTIME
    if (race_z7_active()) {
        b[i].raw_type = sc64_race_raw_building(type);
        b[i].raw_owner = race_z7_product_source_owner(owner);
    }
#endif
#ifdef SC64_Z8_RUNTIME
    race_z8_note_building_spawn(i, owner, type);
#endif
#ifdef SC64_Z9_RUNTIME
    race_zl_note_building_spawn(i, owner, type);
#endif
#if defined(SC64_P7_OBSERVER_ENABLED) || defined(SC64_P7_BATTERY_ENABLED)
    if (race_p7_active() && owner == SIDE) {
        b[i].raw_type = sc64_race_raw_building(type);
        b[i].raw_owner = 7;
    }
#endif
#ifdef SC64_P8_RUNTIME
    race_p8_note_building_spawn(i, owner, type);
#endif
#ifdef SC64_P9_RUNTIME
    race_p9_note_building_spawn(i, owner, type);
#endif
#ifdef SC64_P10_RUNTIME
    race_p10_note_building_spawn(i, owner, type);
#endif
#ifdef SC64_BATTERY_SERVICE_ENABLED
    if (race_battery_active() && sc64_race_raw_building(type) == 172) {
        b[i].queue_progress = 100 * 256;
        b[i].level = 0;
        for (int q=0;q<5;++q) b[i].queue[q]=0;
    }
#endif
#ifdef SC64_T5_RUNTIME
    if (race_t5_active()) {
        b[i].raw_type = sc64_race_raw_building(type);
        b[i].raw_owner = owner == SIDE ? 0 : owner == ENEMY ? 6 :
                         owner == RESCUABLE ? 3 : -1;
    }
#endif
#ifdef SC64_T6_RUNTIME
    if (race_t6_active()) {
        b[i].raw_type = sc64_race_raw_building(type);
        b[i].raw_owner = owner == SIDE ? 0 : owner == ENEMY ? 1 :
                         owner == 4 ? 4 : -1;
    }
#endif
#ifdef SC64_TERRAN_LATE_RUNTIME
    if (race_late_active()) {
        b[i].raw_type = sc64_race_raw_building(type);
        b[i].raw_owner = sc64_terran_late_product_source_owner(owner);
    }
#endif
    b[i].larva=3;b[i].larva_timer=0;
#endif
#ifdef SC64_CONSTRUCTION_HP
    b[i].hp = constructing ? sc64_construction_hp_start(b[i].maxhp) : b[i].maxhp;
#else
    b[i].hp = constructing ? 1 : b[i].maxhp;
#endif
#if defined(SC64_BACKWATER) || defined(SC64_SKIRMISH) || defined(SC64_RACES)
    if (owner == SIDE && type == B_COMMAND && !constructing) supply_cap += 20;
#endif
#if defined(SC_ORIGINAL_SKIRMISH) && !defined(SC64_RACES)
    if (type == B_COMMAND && !constructing) frontier_depot_count = -1;
    frontier_path_grid_building_added(i);
#else
    invalidate_path_grid();
#endif
    if (constructing) game_audio_foundation(&b[i]);
    return i;
}

static int
building_complete(int i)
{
    return i >= 0 && i < MAX_BUILDINGS && b[i].alive && !b[i].under_construction;
}

#ifdef SC_ORIGINAL_SKIRMISH
static void __attribute__((noinline))
frontier_refresh_depots(void)
{
    frontier_depot_count = 0;
    memset(frontier_first_depot, -1, sizeof(frontier_first_depot));
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        unsigned owner = b[i].owner;
        if (!building_complete(i) || b[i].type != B_COMMAND || owner >= 5) continue;
        if (frontier_first_depot[owner] < 0) frontier_first_depot[owner] = i;
        if (owner == SIDE) frontier_depot_slots[frontier_depot_count++] = i;
    }
}

static int
frontier_player_depot(int x, int y)
{
    if (frontier_depot_count < 0) frontier_refresh_depots();
    if (!frontier_depot_count) return -1;
    int nearest = frontier_depot_slots[0];
    if (frontier_depot_count == 1) return nearest;
    int best = dist2(x, y, b[nearest].x, b[nearest].y);
    for (int i = 1; i < frontier_depot_count; ++i) {
        int slot = frontier_depot_slots[i];
        int distance = dist2(x, y, b[slot].x, b[slot].y);
        if (distance < best) { best = distance; nearest = slot; }
    }
    return nearest;
}
#endif
