#ifndef SC64_RACE_ADAPTER_H
#define SC64_RACE_ADAPTER_H

#include "race_skirmish.h"
#include "sc64_p7_power_geometry.h"
#ifdef SC64_P3_PRODUCTION_EXIT
#ifndef SC64_P3_RUNTIME
#error "SC64_P3_PRODUCTION_EXIT requires the P3 campaign runtime"
#endif
#include "sc64_production_exit.h"
#endif
#ifdef SC64_Z5_RUNTIME
#include "sc64_z5_hp_regen.h"
#endif
#ifdef SC64_P7_BATTERY_ENABLED
#include "sc64_p7_battery_rules.h"
#endif

#ifdef SC64_T5_RUNTIME
static int race_t5_active(void);
static int race_t5_starport_has_control_tower(int producer);
#endif

/* Existing imported actors retain origin raw_owner on some rescue paths. Only
 * assign a new actor after authenticating the creator against the active map.
 * Generic/custom owners already use compact identities, so leave raw unset. */
static int race_campaign_owner(const Sc64RaceMap *map, int raw_owner);
#ifdef SC64_SHARED_EGG_Z4_HOST_STAGE
static int race_z4_source_owner(unsigned source_slot);
#endif
#ifdef SC64_SHARED_EGG_Z6_HOST_STAGE
static int race_z6_source_owner(unsigned source_slot);
static unsigned race_z6_ai_pending_source_creates(void);
#endif
static int race_creation_source_owner(int owner, int creator_raw)
{
    const Sc64RaceMap *map;
    int candidate = -1;
    if (race_mode || owner < SIDE || owner > 4 || race_selected_mission < 0 ||
        race_selected_mission >= SC64_RACE_MAP_COUNT) return -1;
    map = &sc64_race_maps[race_selected_mission];
    if (!map->owner_modes || map->human_slot >= 8u) return -1;
    if (creator_raw >= 0 && creator_raw < 8 &&
        race_campaign_owner(map, creator_raw) == owner) return creator_raw;
    /* A rescued human-controlled actor may retain its original raw slot.
     * Claim the descriptor human slot only when it is the unique SIDE mapping. */
    if (owner != SIDE || race_campaign_owner(map, map->human_slot) != SIDE) return -1;
    for (int i = 0; i < 8; ++i) if (race_campaign_owner(map, i) == SIDE) {
        if (candidate >= 0) return -1;
        candidate = i;
    }
    return candidate == map->human_slot ? candidate : -1;
}

static int race_spawn_product(int owner, int type, int x, int y, int source_owner)
{
    int slot = spawn_unit(owner, type, x, y);
    /* Mission-specific spawn hooks have priority over this shared fallback. */
    if (slot >= 0 && source_owner >= 0 && u[slot].raw_owner < 0)
        u[slot].raw_owner = source_owner;
#ifdef SC64_PAID_SCARAB
    if (slot >= 0 && type == U_REAVER) race_paid_scarab_trained(slot);
#endif
    return slot;
}
#ifdef SC64_CAMPAIGN_CONTROLLER_HOST_STAGE
static int race_spawn_product_from(int owner, int type, int x, int y, int source_owner, int producer)
{
    int slot = race_spawn_product(owner,type,x,y,source_owner);
    int controller = sc64_controller_building(producer);
    if (slot >= 0 && sc64_controller_valid(controller,owner)) sc64_current_unit[slot] = (u8)controller;
    return slot;
}
#else
#define race_spawn_product_from(owner,type,x,y,source_owner,producer) \
    race_spawn_product((owner),(type),(x),(y),(source_owner))
#endif

/* Live owner-independent race adapter. Include from game.c after engine
 * helpers and before the frame/update hooks that call these functions. */
static int race_base_x[4] = { 160, 864, 864, 160 };
static int race_base_y[4] = { 160, 864, 160, 864 };

static void race_skirmish_geometry(void)
{
    static const int original_x[4]={160,864,864,160};
    static const int original_y[4]={160,864,160,864};
    race_cols=race_rows=64;
    for(int i=0;i<4;i++){race_base_x[i]=original_x[i];race_base_y[i]=original_y[i];}
#ifdef SC64_IMPORTED_SKIRMISH
    race_skirmish_map=limit(race_skirmish_map,0,SC64_SKIRMISH_IMPORTED_COUNT);
    if(race_skirmish_map>0){
        const Sc64SkirmishMap *map=&sc64_skirmish_maps[race_skirmish_map-1];
        race_cols=map->width;race_rows=map->height;
        for(int i=0;i<4;i++){race_base_x[i]=map->start_x[i];race_base_y[i]=map->start_y[i];}
    }
#else
    race_skirmish_map=0;
#endif
}

static int race_bot_index(int owner)
{
    int i;
    for (i = 0; i < race_bots && i < 3; ++i)
        if (race_bot_owner_ids[i] == owner) return i;
    return -1;
}

#ifdef SC64_NATIVE_SKIRMISH_ELIMINATION
static int race_skirmish_retired_owner(unsigned mask, int owner)
{
    for (int rank = 0; rank < 3; ++rank)
        if (owner == race_bot_owner_ids[rank]) return !!(mask & (1u << rank));
    return 0;
}
#endif

static int race_skirmish_owner_base(int owner)
{
    int base = owner == SIDE ? 0 : owner == ENEMY ? 1 : owner == RESCUABLE ? 2 : owner == 4 ? 3 : -1;
#ifdef SC64_IMPORTED_SKIRMISH
    if (race_skirmish_start_order && base >= 0)
        return base <= race_bots ? sc64_skirmish_start_base(race_skirmish_start_order,base) : -1;
    if (base > 0 && race_skirmish_slots) {
        int seat = sc64_skirmish_bot_seat(race_skirmish_slots, base - 1);
        return seat >= 0 ? seat + 1 : -1;
    }
#endif
    return base;
}

static int race_owner_identity(int owner)
{ return owner >= 0 && owner < 5 ? race_player[owner] : -1; }

/* P10's human also commands Raynor's Terran base. */
#ifdef SC64_P10_RUNTIME
static int race_owner_fields_race(int owner, int race)
{
    return race == race_owner_identity(owner) ||
           (owner == SIDE && race == R_TER && race_p10_active());
}
#define SC64_P10_TERRAN_BUILDER(worker) (u[(worker)].type == U_SCV)
#else
#define SC64_P10_TERRAN_BUILDER(worker) 0
#endif

static int race_owner_minerals(int owner)
{
    return owner == SIDE ? minerals : owner >= 0 && owner < 5 ? race_minerals[owner] : 0;
}

static int race_owner_gas(int owner)
{
    return owner == SIDE ? gas : owner >= 0 && owner < 5 ? race_gas[owner] : 0;
}

static void race_add_owner_resources(int owner, int ore, int vespene)
{
    int value;
    if (owner == SIDE) {
        minerals += ore; gas += vespene;
        if (minerals < 0) minerals = 0;
        if (gas < 0) gas = 0;
    } else if (owner >= 0 && owner < 5) {
        value = race_minerals[owner] + ore;
        race_minerals[owner] = value < 0 ? 0 : value > 65535 ? 65535 : value;
        value = race_gas[owner] + vespene;
        race_gas[owner] = value < 0 ? 0 : value > 65535 ? 65535 : value;
    }
}

static int race_owner_supply(int owner)
{
    int i, total = 0;
    for (i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == owner) {
            const Sc64RaceUnitRule *r = sc64_race_unit_rule(u[i].type);
#ifdef SC64_EGG_RUNTIME
            if (r) total += unit_slot_supply(&u[i]);
#else
            if (r) total += r->supply;
#endif
        }
    return total;
}

static int race_owner_supply_capacity(int owner)
{
    int i, total = 0;
    for (i = 0; i < MAX_BUILDINGS; ++i) if ((building_complete(i) ||
        (race_mode && b[i].alive && (b[i].type == B_LAIR || b[i].type == B_HIVE))) && b[i].owner == owner) {
        const Sc64RaceBuildingRule *r = sc64_race_building_rule(b[i].type);
        if (r) total += r->supply_provided;
    }
    for (i = 0; i < MAX_UNITS; ++i) if (u[i].alive && u[i].owner == owner)
        total += sc64_race_unit_supply_provided(u[i].type);
    return total;
}

static int race_owner_supply_cap(int owner)
{
    return sc64_supply_limit(race_owner_supply_capacity(owner));
}

static int race_owner_queued_supply(int owner)
{
    int i, j, total = 0;
#ifdef SC64_SHARED_NUKE_PROBE
    total += race_nuke_reserved_supply(owner);
#endif
    for (i = 0; i < MAX_BUILDINGS; ++i) if (b[i].alive && b[i].owner == owner)
        for (j = 0; j < b[i].queue_count; ++j) {
            const Sc64RaceUnitRule *r = sc64_race_unit_rule(b[i].queue[(b[i].queue_head + j) % 5]);
            if (r) total += r->supply * sc64_race_product_count(b[i].queue[(b[i].queue_head + j) % 5]);
        }
    return total;
}

static int race_owner_reserved_supply(int owner)
{
    return race_owner_supply(owner) + race_owner_queued_supply(owner);
}

#ifdef SC64_EGG_RUNTIME
#ifdef SC64_SHARED_EGG_HOST_STAGE
/* Z7 keeps its existing source policy; this staging gate adds only Z8/Z9
 * and custom games. No menu or guest capability is enabled here. */
static int race_shared_egg_context(void)
{
    return race_mode || race_z8_active() || race_zl_active()
#ifdef SC64_SHARED_EGG_Z1_HOST_STAGE
        || (!race_mode && race_selected_mission==0) /* Z1 */
#endif
#ifdef SC64_SHARED_EGG_Z2_HOST_STAGE
        || (!race_mode && race_selected_mission==1) /* Z2 */
#endif
#ifdef SC64_SHARED_EGG_Z3_HOST_STAGE
        || (!race_mode && race_selected_mission==14) /* Z3 */
#endif
#ifdef SC64_SHARED_EGG_Z4_HOST_STAGE
        || (!race_mode && race_selected_mission==15) /* Z4 */
#endif
#ifdef SC64_SHARED_EGG_Z6_HOST_STAGE
        || (!race_mode && race_selected_mission==17) /* Z6 */
#endif
        ;
}
#define SC64_EGG_CONTEXT() (SC64_EGG_IS_Z7() || race_shared_egg_context())
#elif defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE)
static int race_shared_egg_context(void) { return race_mode; }
#define SC64_EGG_CONTEXT() (SC64_EGG_IS_Z7() || race_shared_egg_context())
#else
#define SC64_EGG_CONTEXT() SC64_EGG_IS_Z7()
#endif
/* Zerg production is attributed to the town hall in this adapter, while
 * Brood War applies products to individual larvae. Larvae persist through a
 * Lair/Hive morph; unfinished new Hatcheries still have no usable larvae. */
static int race_z7_morphing_egg_hall(int owner, int producer)
{
    return SC64_EGG_CONTEXT() && owner >= 0 && owner < 5 &&
           race_owner_identity(owner) == R_ZERG &&
           producer >= 0 && producer < MAX_BUILDINGS &&
           b[producer].alive && b[producer].owner == owner &&
           b[producer].under_construction &&
           (b[producer].type == B_LAIR || b[producer].type == B_HIVE);
}

#ifdef SC64_SHARED_EGG_PRODUCER_HOST_STAGE
static int __attribute__((noinline)) race_product_slots_available(unsigned wanted);
#endif
static int race_egg_exit_open(int x, int y);
#ifdef SC64_RACES
/* A pair's second unit is born inside the order loop, after the target index
 * and the owner lists were built, and spawn_unit reconciles only the
 * collision buckets. If its slot comes later in the loop and it moves, the
 * index would unlink it through the stale links of the slot's previous
 * occupant and corrupt that cell's list. An unlinked slot is linked now. A
 * slot whose occupant died earlier in this update is still linked, possibly
 * in another owner's list: then the index and the owner lists stop for the
 * rest of this update, as for a Scarab birth. Bounded: five cell lists. */
static void race_egg_link_birth(int slot)
{
    unsigned cell = sc64_target_cell[slot], steps = 0;
    if (!sc64_target_index_active) return;
    if (cell < SC64_TARGET_CELL_COUNT)
        for (int p = 0; p < 5; ++p)
            for (int e = sc64_target_head[p][cell]; e != SC64_TARGET_NONE &&
                 steps++ < SC64_TARGET_ENTITY_COUNT; e = sc64_target_next[e])
                if (e == slot) {
                    sc64_target_index_end();
                    target_lists_valid = 0;
                    return;
                }
    if (steps >= SC64_TARGET_ENTITY_COUNT ||
        !sc64_target_insert(slot, u[slot].owner, u[slot].x, u[slot].y)) sc64_target_index_active = 0;
}
#endif

/* Egg rows are independent timers. The product and remaining clock live in
 * fields already serialized for every Unit, so no producer link or extra
 * mission state is needed. Morphing keeps the Egg slot and its HP fraction. */
static int __attribute__((noinline)) race_z7_egg_tick_unit(int slot)
{
#ifdef SC64_CONTACT_MEMO_ENABLED
    SC64_CONTACT_MEMO_INVALIDATE();
#endif

    Unit *q;
    const Sc64RaceUnitRule *product;
    int old_hp, new_hp, old_supply, owner, x, y, second;
#if defined(SC64_SHARED_EGG_HOST_STAGE) || defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE)
    int source_owner;
#endif
    if (slot < 0 || slot >= MAX_UNITS) return 1;
    q = &u[slot];
    if (!q->alive || q->type != SC64_EGG_ACTOR) return 1;
    if (!SC64_EGG_CONTEXT() || !sc64_z7_egg_product_valid(q->target) ||
        q->work_timer > sc64_z7_egg_duration(q->target)) {
        /* Invalid transient data is never allowed to turn into a free unit. */
        if (q->owner == SIDE) supply_used -= unit_slot_supply(q);
        q->alive = 0;
        q->selected = 0;
        return 1;
    }
#if defined(SC64_SHARED_EGG_JOURNAL_HOST_STAGE) || defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE)
    /* A paid paired birth waits until the reserved second slot is available. */
    if (!SC64_EGG_IS_Z7() && q->work_timer==1 &&
        sc64_z7_egg_product_count(q->target)==2 && find_unit_slot()<0) return 1;
#ifdef SC64_SHARED_EGG_PRODUCER_HOST_STAGE
    if (!SC64_EGG_IS_Z7() && q->work_timer==1 &&
        sc64_z7_egg_product_count(q->target)==2) {
#ifdef SC64_SHARED_EGG_Z6_HOST_STAGE
        if (!race_mode && race_selected_mission==17) {
            if (!race_product_slots_available(race_z6_ai_pending_source_creates())) return 1;
        } else
#endif
        if (!race_product_slots_available(0)) return 1;
#ifdef SC64_P7_CARRIER_TRAINING_ENABLED
        if (race_protoss_services_active() && !race_p7_carrier_training_slots_available(0)) return 1;
#endif
    }
#endif
#endif
    if (q->work_timer > 0) --q->work_timer;
    if (q->work_timer > 0) return 1;

    product = sc64_race_unit_rule(q->target);
    owner = q->owner;
#if defined(SC64_SHARED_EGG_HOST_STAGE) || defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE)
    source_owner = q->raw_owner;
#endif
    x = q->x;
    y = q->y;
#ifdef SC64_SHARED_EGG_PRODUCER_HOST_STAGE
    /* A Custom Game newborn steps up from the Egg row (race_egg_place), when
     * it can walk away from there. The collision buckets and the target index
     * follow the move at once, as for every relocated unit; a loaded game
     * rebuilds both from positions. */
    if (race_mode && y >= SC64_EGG_ROW_DROP + 8 && race_egg_exit_open(x, y - SC64_EGG_ROW_DROP)) {
        y -= SC64_EGG_ROW_DROP; q->y = y;
        sc64_unit_bucket_move(q);
        sc64_target_index_move(q);
    }
#endif
    old_hp = q->hp;
    old_supply = unit_slot_supply(q);
    new_hp = product->hp > 0 ? (old_hp * product->hp) / 200 : 1;
    if (new_hp < 1) new_hp = 1;

    q->type = q->target;
#ifdef SC64_COLLISION_CLASS_CACHE
    /* The cached class is keyed by unit slot, while this Egg keeps its slot
     * and changes type at birth. */
    sc64_unit_collision_class_invalidate(slot);
#endif
    q->maxhp = product->hp;
    q->hp = new_hp > q->maxhp ? q->maxhp : new_hp;
    q->shield = product->shields;
    q->shield_remainder = 0;
    q->armor = sc64_race_unit_armor(q->type);
#if !defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE) || !defined(SC64_P7_ARBITER_CLOAK_CACHE_ENABLED)
    q->weapon = owner == SIDE ? weapons_level : 0;
#endif
    q->raw_type = sc64_race_raw_unit(q->type);
#ifdef SC64_Z7_RUNTIME
#if defined(SC64_SHARED_EGG_HOST_STAGE) || defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE)
    q->raw_owner = SC64_EGG_IS_Z7() ? race_z7_product_source_owner(owner) : source_owner;
#else
    q->raw_owner = race_z7_product_source_owner(owner);
#endif
#else
    q->raw_owner = source_owner;
#endif
    q->order = ORDER_IDLE;
    q->target = -1;
    q->tx = x;
    q->ty = y;
    q->carry = 0;
    q->build = -1;
    q->work_timer = 0;
    q->path_timer = 0;
    q->path_retry = 0;
    q->path_x = x;
    q->path_y = y;
    q->flags = 0;
    if (owner == SIDE) supply_used += unit_supply(q->type) - old_supply;
#ifdef SC64_SHARED_EGG_PRODUCER_HOST_STAGE
    /* A Custom Game worker goes to the nearest field when it appears, as a
     * trained worker of any race does (race_tick_buildings). */
    if (race_mode && sc64_race_is_worker(q->type)) {
        int patch = nearest_mineral(x, y);
        if (patch >= 0 && patch < MAX_MINERALS && m[patch].amount > 0) {
            q->order = ORDER_MINE; q->target = patch;
        }
    }
#endif

    /* Brood War attempts the paired Ling as one birth event. If the unit pool
     * is full, it still completes the first Ling and does not retry later. */
    if (sc64_z7_egg_product_count(q->type) == 2) {
        {
            int sx = x + 8 < WORLD_W - 8 ? x + 8 : x - 8;
#ifdef SC64_SHARED_EGG_PRODUCER_HOST_STAGE
            /* A Custom Game pair's second unit takes the open side. */
            if (race_mode && !sc64_race_unit_flying(q->type) && !race_egg_exit_open(sx, y) &&
                x - 8 >= 8 && race_egg_exit_open(x - 8, y)) sx = x - 8;
#endif
            second = spawn_unit(owner, q->type, sx, y);
        }
#if defined(SC64_SHARED_EGG_HOST_STAGE) || defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE)
        if (!SC64_EGG_IS_Z7() && second>=0) {
            u[second].raw_type=sc64_race_raw_unit(q->type);
            u[second].raw_owner=source_owner;
#ifdef SC64_RACES
            race_egg_link_birth(second);
#endif
        }
#endif
        (void)second;
    }
    return 1;
}

#if defined(SC64_SHARED_EGG_HOST_STAGE) || defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE)
/* Owner-generic service for HOST proof. No ordinary menu binding yet. */
static int race_shared_egg_cancel(int owner,int slot)
{
    if ((unsigned)owner>=5u || (unsigned)slot>=MAX_UNITS || SC64_EGG_IS_Z7() ||
        !race_shared_egg_context()) return 0;
    Unit *q=&u[slot];
    if (!q->alive || q->owner!=owner || q->type!=SC64_EGG_ACTOR || q->raw_type!=36 ||
        !sc64_z7_egg_product_valid(q->target)) return 0;
#ifdef SC64_CONTACT_MEMO_ENABLED
    SC64_CONTACT_MEMO_INVALIDATE();
#endif
    const Sc64RaceUnitRule *product=sc64_race_unit_rule(q->target);
    race_add_owner_resources(owner,product->minerals,product->gas);
    if (owner==SIDE) supply_used-=unit_slot_supply(q);
    q->alive=0;q->selected=0;
    return 1;
}
#endif

static int race_z7_egg_cancel_available(void)
{
#if defined(SC64_SHARED_EGG_HOST_STAGE) && !defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE)
    if (!SC64_EGG_IS_Z7()) return 0; /* no new menu binding in this slice */
#endif
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].selected && u[i].owner == SIDE &&
            u[i].type == SC64_EGG_ACTOR && sc64_z7_egg_product_valid(u[i].target))
            return 1;
    return 0;
}

static int race_z7_egg_cancel_selected(void)
{
#if defined(SC64_SHARED_EGG_HOST_STAGE) && !defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE)
    if (!SC64_EGG_IS_Z7()) return 0;
#endif
    int canceled = 0;
    for (int i = 0; i < MAX_UNITS; ++i) {
        Unit *q = &u[i];
        const Sc64RaceUnitRule *product;
        if (!q->alive || !q->selected || q->owner != SIDE ||
            q->type != SC64_EGG_ACTOR || !sc64_z7_egg_product_valid(q->target))
            continue;
#ifdef SC64_SHARED_EGG_PRODUCER_HOST_STAGE
        if (!SC64_EGG_IS_Z7()) {
            canceled += race_shared_egg_cancel(SIDE,i);
            continue;
        }
#endif
        product = sc64_race_unit_rule(q->target);
        race_add_owner_resources(q->owner, product->minerals, product->gas);
        supply_used -= unit_slot_supply(q);
        q->alive = 0;
        q->selected = 0;
        ++canceled;
    }
    return canceled;
}
#endif

static int race_owner_has_prereq(int owner, unsigned short prereq)
{
    int i;
    if (!prereq) return 1;
#ifdef SC64_EGG_RUNTIME
    for (i = 0; i < MAX_BUILDINGS; ++i) if (
        (building_complete(i) || race_z7_morphing_egg_hall(owner, i)) &&
        b[i].owner == owner) {
#else
    for (i = 0; i < MAX_BUILDINGS; ++i) if (building_complete(i) && b[i].owner == owner) {
#endif
        switch (b[i].type) {
        case B_HATCHERY: case B_LAIR: case B_HIVE:
            if (prereq & SC_PR_HATCHERY) prereq &= (unsigned short)~SC_PR_HATCHERY;
#ifdef SC64_ZP_CAMPAIGN_STORAGE
            /* A morphing Lair still has the Hatchery source tier; a Hive
             * morph still has the completed Lair source tier. */
#ifdef SC64_Z7_EGG_PRODUCTION
            if (b[i].type != B_HATCHERY &&
                (!b[i].under_construction || b[i].type == B_HIVE))
                prereq &= (unsigned short)~SC_PR_LAIR;
#else
            if (b[i].type != B_HATCHERY) prereq &= (unsigned short)~SC_PR_LAIR;
#endif
#endif
            break;
#if defined(SC64_ZP_CAMPAIGN_STORAGE) || defined(SC64_SHARED_SCOURGE_COMBAT)
        case B_SPIRE: case B_GREATER_SPIRE: prereq &= (unsigned short)~SC_PR_SPIRE; break;
#endif
        case B_SPAWNING_POOL: if (prereq & SC_PR_SPAWNING_POOL) prereq &= (unsigned short)~SC_PR_SPAWNING_POOL; break;
        case B_HYDRALISK_DEN: if (prereq & SC_PR_HYDRALISK_DEN) prereq &= (unsigned short)~SC_PR_HYDRALISK_DEN; break;
        case B_NEXUS: if (prereq & SC_PR_NEXUS) prereq &= (unsigned short)~SC_PR_NEXUS; break;
        case B_GATEWAY: if (prereq & SC_PR_GATEWAY) prereq &= (unsigned short)~SC_PR_GATEWAY; break;
        case B_CYBERNETICS_CORE: if (prereq & SC_PR_CYBERNETICS_CORE) prereq &= (unsigned short)~SC_PR_CYBERNETICS_CORE; break;
        case B_PYLON: if (prereq & SC_PR_PYLON) prereq &= (unsigned short)~SC_PR_PYLON; break;
        case B_FORGE: if (prereq & SC_PR_FORGE) prereq &= (unsigned short)~SC_PR_FORGE; break;
        case B_DEPOT: if (prereq & SC_PR_DEPOT) prereq &= (unsigned short)~SC_PR_DEPOT; break;
        case B_BARRACKS: if (prereq & SC_PR_BARRACKS) prereq &= (unsigned short)~SC_PR_BARRACKS; break;
#ifdef SC64_T5_RUNTIME
        case B_FACTORY: if (prereq & SC_PR_FACTORY) prereq &= (unsigned short)~SC_PR_FACTORY; break;
        case B_CONTROL_TOWER: if (prereq & SC_PR_CONTROL_TOWER) prereq &= (unsigned short)~SC_PR_CONTROL_TOWER; break;
#endif
        }
    }
    return prereq == 0;
}

static int race_owner_has_type(int owner, int type)
{
    int i;
    for (i = 0; i < MAX_BUILDINGS; ++i)
        if (b[i].alive && b[i].owner == owner && b[i].type == type) return 1;
    return 0;
}

/* AI planning must not queue the same tech/gas structure on every cadence
 * while the builder walks. This is not an actor or completed-tech query. */
static int race_owner_build_planned(int owner, int type)
{
    if (race_owner_has_type(owner, type)) return 1;
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == owner &&
            u[i].order == ORDER_BUILD_PENDING && u[i].target == type) return 1;
    return 0;
}

static void race_pending_build_cost(int owner, int *mineral_cost, int *gas_cost)
{
    int minerals_total=0, gas_total=0;
    for(int i=0;i<MAX_UNITS;i++)if(u[i].alive&&u[i].owner==owner&&
        u[i].order==ORDER_BUILD_PENDING) {
        const Sc64RaceBuildingRule *plan=sc64_race_building_rule(u[i].target);
        if(plan){minerals_total+=plan->minerals;gas_total+=plan->gas;}
    }
    *mineral_cost=minerals_total; *gas_cost=gas_total;
}

static int race_owner_refinery(int owner)
{
    int i;
    for (i = 0; i < MAX_BUILDINGS; ++i)
        if (building_complete(i) && b[i].owner == owner &&
            (b[i].type == B_REFINERY || b[i].type == B_EXTRACTOR || b[i].type == B_ASSIMILATOR)) return i;
    return -1;
}

static int race_site_powered(int owner, int x, int y)
{
    int i;
    for (i = 0; i < MAX_BUILDINGS; ++i)
        if (b[i].type == B_PYLON && b[i].owner == owner && building_complete(i) &&
            sc64_p7_in_psi_range(x - b[i].x, y - b[i].y)) return 1;
    return 0;
}

#ifdef SC64_P7_BATTERY_ENABLED
/* Native psi geometry from the owner's own complete Pylons. In custom games
 * every owner may build; mission bindings keep their human-slot rule. */
static int race_p7_battery_site_powered(int owner,int x,int y)
{
    int generic=race_protoss_service_binding()==SC64_PROTOSS_BIND_GENERIC;
    if (!race_protoss_services_active() || (!generic && owner!=SIDE)) return 0;
    for (int i=0;i<MAX_BUILDINGS;++i)
        if (building_complete(i) && b[i].type==B_PYLON &&
            RACE_PROTOSS_RAW(&b[i])==156 && b[i].owner==owner &&
            (generic || RACE_PROTOSS_SLOT(&b[i])==SC64_PROTOSS_HUMAN_SLOT) &&
            sc64_p7_in_psi_range(x-b[i].x,y-b[i].y)) return 1;
    return 0;
}
#endif

static int race_site_creep(int owner, int x, int y)
{
    int i;
    for (i = 0; i < MAX_BUILDINGS; ++i)
#ifdef SC64_EGG_RUNTIME
        if ((building_complete(i) || race_z7_morphing_egg_hall(owner, i) ||
#else
        if ((building_complete(i) ||
#endif
            (race_mode && b[i].alive && (b[i].type == B_LAIR || b[i].type == B_HIVE))) &&
            b[i].owner == owner &&
            sc64_race_is_zerg_townhall(b[i].type) &&
            dist2(x, y, b[i].x, b[i].y) <= 160 * 160) return 1;
    return 0;
}

/* An incomplete custom-game Sunken morph keeps the Creep Colony type and
 * armor. The saved raw_type identifies the morph target until completion.
 * Both colony types have the same maximum HP on StarCraft 64. */
static int race_construction_deferred_morph(const Building *q)
{
    return race_mode && q->under_construction && q->type == B_CREEP_COLONY &&
        q->raw_type == sc64_race_raw_building(B_SUNKEN_COLONY) ? B_SUNKEN_COLONY : -1;
}

/* Common paid in-place colony admission. Existing custom-game saves encode
 * the target in raw_type; the staged campaign codec retains source raw type
 * and uses its reserved morph marker. Both forms remain readable. */
static int race_colony_begin(int owner, int building, int target_type)
{
    Building *q;
    Sc64RaceBank bank;
    if (owner<0 || owner>4 || building<0 || building>=MAX_BUILDINGS ||
        (target_type!=B_SUNKEN_COLONY && target_type!=B_SPORE_COLONY)) return 0;
    q=&b[building];
    if (!q->alive || q->owner!=owner || q->type!=B_CREEP_COLONY ||
        q->under_construction || q->queue_count) return 0;
    if (sc64_race_building_rule(B_CREEP_COLONY)->build_frames !=
        sc64_race_building_rule(target_type)->build_frames) return 0;
    bank.minerals=(unsigned short)race_owner_minerals(owner);
    bank.gas=(unsigned short)race_owner_gas(owner);
    if (!sc64_race_pay_building(&bank,target_type)) return 0;
    if (race_mode) {
        q->raw_type=sc64_race_raw_building(target_type);
        q->under_construction=1; q->build_progress=0;
        if (race_construction_deferred_morph(q)<0) {
            q->type=target_type; q->maxhp=sc64_race_building_max_hp(target_type);
        }
    } else {
#ifdef SC64_Z7_COLONY_DEFENSE_ENABLED
        q->under_construction=1; q->build_progress=0; q->queue_progress=q->hp;
        q->flags |= target_type==B_SPORE_COLONY ?
            SC64_Z7_SPORE_MORPH_FLAG : SC64_Z7_SUNKEN_MORPH_FLAG;
#else
        return 0;
#endif
    }
    if (owner==SIDE) { minerals=bank.minerals; gas=bank.gas; }
    else { race_minerals[owner]=bank.minerals; race_gas[owner]=bank.gas; }
    invalidate_path_grid();
    return 1;
}

#include "sc64_skirmish_adapter.h"
#ifdef SC64_BATTLECRUISER_RESEARCH_EXPERIMENT
#ifndef SC64_BATTLECRUISER_ENERGY_EXPERIMENT
#error "BC research experiment requires experimental persisted energy"
#endif
/* The Lab's otherwise unused level and queue_progress hold its one job.
 * No global per-building research pool is allocated. */
static int race_bc_research_live_valid(void)
{
    unsigned pending=0;
    for (int i=0;i<MAX_BUILDINGS;++i) {
        Sc64BattlecruiserResearch r;
        int key;
        if (!b[i].alive || sc64_race_raw_building(b[i].type)!=118) continue;
        if ((b[i].raw_type!=-1 && b[i].raw_type!=118) || b[i].queue_count ||
            b[i].level<0 || b[i].queue_progress<0) return 0;
        r.kind=(unsigned)b[i].level; r.remaining=(unsigned)b[i].queue_progress;
        if (!sc64_battlecruiser_research_valid(&r)) return 0;
        if (!r.kind) continue;
        key=sc64_battlecruiser_owner_key(race_mode, race_selected_mission,b[i].owner,b[i].raw_owner);
        if (key<0 || b[i].under_construction ||
            sc64_battlecruiser_tech_has(sc64_battlecruiser_tech_bits,(unsigned)key,r.kind) ||
            sc64_battlecruiser_tech_has(pending,(unsigned)key,r.kind)) return 0;
        (void)sc64_battlecruiser_tech_complete(&pending,(unsigned)key,r.kind);
    }
    return 1;
}
static int race_bc_lab_start(int slot, unsigned kind)
{
    int key, owner, ore, vespene, busy = 0;
    Sc64BattlecruiserResearch r;
    if (slot < 0 || slot >= MAX_BUILDINGS || !b[slot].alive ||
        !building_complete(slot) || sc64_race_raw_building(b[slot].type) != 118 ||
        b[slot].queue_count || b[slot].level || b[slot].queue_progress) return 0;
    owner = b[slot].owner;
    key = sc64_battlecruiser_owner_key(race_mode, race_selected_mission, owner, b[slot].raw_owner);
    if (key < 0 || owner < 0 || owner >= 5) return 0;
    for (int i=0; i<MAX_BUILDINGS; ++i)
        if (i != slot && b[i].alive && sc64_race_raw_building(b[i].type) == 118 &&
            sc64_battlecruiser_owner_key(race_mode, race_selected_mission,b[i].owner,b[i].raw_owner) == key &&
            b[i].level == (int)kind) busy = 1;
    ore = race_owner_minerals(owner); vespene = race_owner_gas(owner);
    r.kind=0; r.remaining=0;
    if (!sc64_battlecruiser_research_start(&r,kind,(unsigned)key,
            sc64_battlecruiser_tech_bits,1,busy,&ore,&vespene)) return 0;
    if (owner == SIDE) { minerals=ore; gas=vespene; } else { race_minerals[owner]=ore; race_gas[owner]=vespene; }
    b[slot].level=(int)r.kind; b[slot].queue_progress=(int)r.remaining;
    return 1;
}
static int race_bc_lab_cancel(int slot, int destroyed)
{
    Sc64BattlecruiserResearch r;
    unsigned refund;
    int owner;
    if (slot < 0 || slot >= MAX_BUILDINGS || !b[slot].alive ||
        sc64_race_raw_building(b[slot].type) != 118 ||
        (destroyed != 0 && destroyed != 1)) return 0;
    owner=b[slot].owner;
    if (owner < 0 || owner >= 5) return 0;
    r.kind=(unsigned)b[slot].level; r.remaining=(unsigned)b[slot].queue_progress;
    if (!sc64_battlecruiser_research_valid(&r) || !r.kind) return 0;
    refund=sc64_battlecruiser_research_cost(r.kind);
    if (destroyed) refund=refund*3u/4u;
    b[slot].level=0; b[slot].queue_progress=0;
    race_add_owner_resources(owner,(int)refund,(int)refund);
    return 1;
}
static int race_bc_parent_addon_constructing(int slot)
{
    if (slot<0 || slot>=MAX_BUILDINGS || !b[slot].alive ||
        sc64_race_raw_building(b[slot].type)!=116) return 0;
    for (int i=0;i<MAX_BUILDINGS;++i)
        if (b[i].alive && b[i].owner==b[slot].owner && b[i].under_construction &&
            sc64_race_raw_building(b[i].type)==118 &&
            b[i].x==b[slot].x+48 && b[i].y==b[slot].y+8) return 1;
    return 0;
}
/* Cancel before changing a Lab's owner, so refunds go to the old bank.
 * A transferred parent brings its attached Lab with it. */
static int race_bc_before_building_transfer(int slot,int new_owner)
{
    int raw,old_owner;
    if (slot<0 || slot>=MAX_BUILDINGS || !b[slot].alive || new_owner<0 || new_owner>=5) return 0;
    old_owner=b[slot].owner; raw=sc64_race_raw_building(b[slot].type);
    if (old_owner==new_owner) return 1;
    if (raw==118 && b[slot].level && !race_bc_lab_cancel(slot,0)) return 0;
    if (raw==116) {
        int attached=-1;
        for (int i=0;i<MAX_BUILDINGS;++i) {
            Sc64BattlecruiserResearch r;
            if (!b[i].alive || b[i].owner!=old_owner ||
                sc64_race_raw_building(b[i].type)!=118 ||
                b[i].x!=b[slot].x+48 || b[i].y!=b[slot].y+8) continue;
            if (attached>=0 || b[i].under_construction ||
                b[i].level<0 || b[i].queue_progress<0) return 0;
            r.kind=(unsigned)b[i].level; r.remaining=(unsigned)b[i].queue_progress;
            if (!sc64_battlecruiser_research_valid(&r)) return 0;
            attached=i;
        }
        if (attached>=0) {
            if (b[attached].level && !race_bc_lab_cancel(attached,0)) return 0;
            b[attached].owner=new_owner;
        }
    }
    return 1;
}
static void race_bc_parent_detach(int slot)
{
    if (slot < 0 || slot >= MAX_BUILDINGS || !b[slot].alive ||
        sc64_race_raw_building(b[slot].type) != 116) return;
    for (int i=0;i<MAX_BUILDINGS;++i) {
        if (!b[i].alive || b[i].owner != b[slot].owner ||
            sc64_race_raw_building(b[i].type) != 118 ||
            b[i].x != b[slot].x+48 || b[i].y != b[slot].y+8) continue;
        if (b[i].under_construction) {
            const Sc64RaceBuildingRule *r=sc64_race_building_rule(b[i].type);
            if (r) race_add_owner_resources(b[i].owner,(int)r->minerals*3/4,(int)r->gas*3/4);
            destroy_building(i,b[i].owner);
            continue;
        }
        if (b[i].level) (void)race_bc_lab_cancel(i,0);
        b[i].owner=NEUTRAL; b[i].raw_owner=11;
    }
}
static void race_bc_parent_relink(int slot)
{
    if (slot<0 || slot>=MAX_BUILDINGS || !b[slot].alive ||
        sc64_race_raw_building(b[slot].type)!=116) return;
    for (int i=0;i<MAX_BUILDINGS;++i)
        if (b[i].alive && b[i].owner==NEUTRAL &&
            sc64_race_raw_building(b[i].type)==118 &&
            b[i].x==b[slot].x+48 && b[i].y==b[slot].y+8) {
            b[i].owner=b[slot].owner; b[i].raw_owner=b[slot].raw_owner;
            return;
        }
}
static void race_bc_building_destroyed(int slot)
{
    if (sc64_race_raw_building(b[slot].type)==118 && b[slot].level)
        (void)race_bc_lab_cancel(slot,1);
    if (sc64_race_raw_building(b[slot].type)==116)
        race_bc_parent_detach(slot);
}
static void race_bc_lab_tick(int slot)
{
    Sc64BattlecruiserResearch r;
    unsigned bits=sc64_battlecruiser_tech_bits;
    int key=sc64_battlecruiser_owner_key(race_mode, race_selected_mission,b[slot].owner,b[slot].raw_owner);
    if (key < 0 || !b[slot].level || !building_complete(slot)) return;
    r.kind=(unsigned)b[slot].level; r.remaining=(unsigned)b[slot].queue_progress;
    if (!sc64_battlecruiser_research_tick(&r,(unsigned)key,&bits,
                                           sc64_battlecruiser_source_tick_due())) return;
    b[slot].level=(int)r.kind; b[slot].queue_progress=(int)r.remaining;
    if (b[slot].owner==SIDE && bits!=sc64_battlecruiser_tech_bits) game_audio_cue(GAME_AUDIO_CUE_RESEARCH);
    sc64_battlecruiser_tech_bits=(u16)bits;
}
#endif


static int race_can_site(int owner, int type, int x, int y)
{
    const Sc64RaceBuildingRule *r = sc64_race_building_rule(type);
    int race = race_owner_identity(owner);
#ifdef SC64_Z7_EGG_PRODUCTION
    unsigned short prereq = r ? r->prereq : 0;
    if (race_z7_active() && race == R_ZERG && type == B_EXTRACTOR)
        prereq &= (unsigned short)~SC_PR_HATCHERY;
#endif
    if (race_mode) {
        const Sc64SkirmishRecord *record = race_skirmish_build_record(owner, sc64_race_raw_building(type));
        if (!r || !record || record->kind != SC64_SK_WORKER_BUILD ||
            !race_skirmish_requirements(owner, record)) return 0;
#ifdef SC64_P10_RUNTIME
    } else if (!r || !race_owner_fields_race(owner, r->race) ||
#else
    } else if (!r || r->race != race ||
#endif
#ifdef SC64_Z7_EGG_PRODUCTION
        !race_owner_has_prereq(owner, prereq)) return 0;
#else
        !race_owner_has_prereq(owner, r->prereq)) return 0;
#endif
    /* Imported Lairs/Hives and Greater Spires are recognized structures,
       but this adapter does not implement their morph/build operations. */
    if (type == B_LAIR || type == B_HIVE || type == B_GREATER_SPIRE) return 0;
#ifdef SC64_BATTERY_SERVICE_ENABLED
    if (sc64_race_raw_building(type)==172 && race_battery_active()) {
        if (!race_battery_site_powered(owner,x,y)) return 0;
    } else
#endif
    if (((r->flags & SC_RACE_F_REQUIRES_POWER) ||
         (race_mode && race_skirmish_power_required(type))) && !race_site_powered(owner, x, y)) return 0;
    if (race == R_ZERG && type != B_HATCHERY && type != B_EXTRACTOR && !race_site_creep(owner, x, y)) return 0;
    if (type == B_EXTRACTOR || type == B_ASSIMILATOR) {
        if (geyser_at(x, y) < 0) return 0;
    }
    return 1;
}

static int race_owner_worker(int owner, int type, int x, int y)
{
    int i, best = -1, d, best_d = 0x7fffffff;
    for (i = 0; i < MAX_UNITS; ++i) {
        if (!build_worker_available(i, owner, type)) continue;
        d = dist2(x, y, u[i].x, u[i].y);
        if (d < best_d) { best_d = d; best = i; }
    }
    return best;
}

#ifdef SC64_SHARED_SCOURGE_COMBAT
/* Pending products reserve their eventual bodies across all owners. Eggs
 * already occupy one live slot, so only their extra paired body is reserved. */
static int __attribute__((noinline)) race_product_slots_available(unsigned wanted)
{
    unsigned free_slots = 0, committed = wanted;
    for (int i = 0; i < MAX_UNITS; ++i) {
        if (sc64_unit_slot_available(i)) ++free_slots;
#ifdef SC64_EGG_RUNTIME
        else if (u[i].type == SC64_EGG_ACTOR) {
            if (!sc64_z7_egg_product_valid(u[i].target)) return 0;
            committed += (unsigned)(sc64_z7_egg_product_count(u[i].target) - 1);
        }
#endif
    }
    for (int i = 0; i < MAX_BUILDINGS; ++i) if (b[i].alive) {
        if (b[i].queue_count < 0 || b[i].queue_count > 5 ||
            b[i].queue_head < 0 || b[i].queue_head >= 5) return 0;
        for (int q = 0; q < b[i].queue_count; ++q) {
            int queued = b[i].queue[(b[i].queue_head + q) % 5];
            if (!sc64_race_unit_rule(queued)) return 0;
            committed += (unsigned)sc64_race_product_count(queued);
        }
    }
    return committed <= free_slots;
}
#endif

#ifdef SC64_EGG_RUNTIME
/* Whether a unit standing at (x,y) can walk away: one of the four path tiles
 * next to its own is open. Its own tile does not decide it: is_traversable
 * lets an actor leave the tile it was placed in, as trained units are placed
 * inside their producer, and an open tile with no open neighbour is a trap. */
static int race_egg_exit_open(int x, int y)
{
    int col = x / 16, row = y / 16;
    for (int k = 0; k < 4; ++k)
        if (is_traversable(col + (k == 0) - (k == 1), row + (k == 2) - (k == 3), -1)) return 1;
    return 0;
}

/* Where the next Egg of this hall stands. Custom Game Eggs take the first
 * free place of a row of SC64_EGG_PLACES places that starts at the point a
 * trained unit appears at and runs away from the hall, so Eggs that morph
 * together can each be seen and selected. The row lies SC64_EGG_ROW_DROP
 * below that point and a unit born from an Egg steps up to it, so newborns do
 * not cover the Eggs. A place is used only if a ground unit born there can
 * walk away; with none, the Egg takes the first place, below the
 * trained-unit point, and its unit is born where a queued unit was. Missions
 * keep that single point. Bounded: one pass over the unit
 * table and at most SC64_EGG_PLACES path checks per order. */
static void race_egg_place(int producer, int *x, int *y)
{
    int step = 9, px = b[producer].x + 20, py = b[producer].y + 4, ey;
    unsigned taken = 0;
    if (px >= WORLD_W - 8) { px = b[producer].x - 20; step = -9; }
    *x = px; *y = py;
    if (!race_mode) return;
    ey = py + SC64_EGG_ROW_DROP;
    if (ey > WORLD_H - 9) ey = WORLD_H - 9;
    *y = ey;
    for (int i = 0; i < MAX_UNITS; ++i) {
        int d;
        if (!u[i].alive || u[i].type != SC64_EGG_ACTOR || u[i].y != ey) continue;
        d = (u[i].x - px) / step;
        if (d < 0 || d >= SC64_EGG_PLACES || px + d * step != u[i].x) continue;
        taken |= 1u << d;
    }
    for (int k = 0; k < SC64_EGG_PLACES; ++k) {
        int cx = px + k * step;
        if ((taken & (1u << k)) || cx < 8 || cx > WORLD_W - 9 || !race_egg_exit_open(cx, py)) continue;
        *x = cx; *y = ey;
        return;
    }
}
#endif

static int race_queue_unit(int owner, int producer, int type)
{
    int tail, count;
#ifdef SC64_EGG_RUNTIME
    int egg_job = 0;
#endif
    const Sc64RaceUnitRule *r = sc64_race_unit_rule(type);
    Sc64RaceBank bank;
    if (race_mode) {
        const Sc64SkirmishRecord *product = 0;
        for (unsigned p = 0; p < SC64_SKIRMISH_UNIT_COUNT; ++p) {
            const Sc64SkirmishRecord *candidate = &sc64_skirmish_unit_catalog[p];
            if (candidate->raw_id == sc64_race_raw_unit(type) && candidate->kind == SC64_SK_TRAIN)
                product = candidate;
        }
        if (!race_skirmish_product_admitted(owner, producer, product)) return 0;
    }
#if defined(SC64_Z7_SCOURGE_COMBAT) && !defined(SC64_SHARED_SCOURGE_COMBAT)
    /* This staged producer uses Z7's paired Eggs. Other modes retain their
       existing product list until independent production is qualified there. */
    if (type == U_SCOURGE && !SC64_EGG_IS_Z7()) return 0;
#endif
#ifdef SC64_ZP_CAMPAIGN_STORAGE
    if (!race_zerg_campaign_product_available(owner, sc64_race_raw_unit(type))) return 0;
#endif
#ifdef SC64_TERRAN_LATE_RUNTIME
    if (race_late_airborne(producer)) return 0;
#endif
#ifdef SC64_EGG_RUNTIME
    egg_job = SC64_EGG_CONTEXT() && owner >= 0 && owner < 5 &&
        race_owner_identity(owner) == R_ZERG && sc64_z7_egg_product_valid(type) &&
#if defined(SC64_SHARED_EGG_HOST_STAGE) || defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE)
        (!SC64_EGG_IS_Z7() || owner != ENEMY || type == U_ZERGLING);
#else
        (owner != ENEMY || type == U_ZERGLING);
#endif
    if (!r || producer < 0 || producer >= MAX_BUILDINGS || !race_owner_fields_race(owner, r->race) ||
        (!building_complete(producer) && !(egg_job && race_z7_morphing_egg_hall(owner, producer)) &&
            !(race_mode && b[producer].alive && (b[producer].type == B_LAIR || b[producer].type == B_HIVE))) ||
        b[producer].owner != owner || !sc64_race_producer_compatible(b[producer].type,
            race_skirmish_product_producer(type)
        ) ||
        (!race_mode && !race_owner_has_prereq(owner, r->prereq))) return 0;
    if (!egg_job && b[producer].queue_count >= 5) return 0;
#ifdef SC64_SHARED_EGG_HOST_STAGE
    if (egg_job && !SC64_EGG_IS_Z7() && !race_mode) {
        int source=b[producer].raw_owner;
#ifdef SC64_SHARED_EGG_Z1_HOST_STAGE
        if (race_selected_mission==0) {
            /* Retain only the descriptor-authenticated producer source;
             * transfer admission requires a separate saved-control proof. */
            const Sc64RaceMap *map=&sc64_race_maps[0];
            if ((unsigned)source>=8u || map->owner_races[source]!=R_ZERG ||
                ((unsigned)source==map->human_slot ? SIDE : map->owner_modes[source])!=owner)
                return 0;
        } else
#endif
#ifdef SC64_SHARED_EGG_Z2_HOST_STAGE
        if (race_selected_mission==1) {
            const Sc64RaceMap *map=&sc64_race_maps[1];
            int raw_product=sc64_race_raw_unit(type);
            if ((unsigned)source>=8u || map->owner_races[source]!=R_ZERG ||
                ((unsigned)source==map->human_slot ? SIDE : map->owner_modes[source])!=owner ||
                raw_product<0 || !sc64_early_zerg_permission_available(1u,(unsigned)source,(unsigned)raw_product))
                return 0;
        } else
#endif
#ifdef SC64_SHARED_EGG_Z3_HOST_STAGE
        if (race_selected_mission==14) {
            const Sc64RaceMap *map=&sc64_race_maps[14];
            int raw_product=sc64_race_raw_unit(type);
            if ((unsigned)source>=8u || map->owner_races[source]!=R_ZERG ||
                ((unsigned)source==map->human_slot ? SIDE : map->owner_modes[source])!=owner ||
                raw_product<0 || !sc64_early_zerg_permission_available(14u,(unsigned)source,(unsigned)raw_product))
                return 0;
        } else
#endif
#ifdef SC64_SHARED_EGG_Z4_HOST_STAGE
        if (race_selected_mission==15) {
            const Sc64RaceMap *map=&sc64_race_maps[15];
            int raw_product=sc64_race_raw_unit(type);
            if ((unsigned)source>=8u || map->owner_races[source]!=R_ZERG ||
                race_z4_source_owner((unsigned)source)!=owner || raw_product<0 ||
                !sc64_early_zerg_permission_available(15u,(unsigned)source,(unsigned)raw_product))
                return 0;
        } else
#endif
#ifdef SC64_SHARED_EGG_Z6_HOST_STAGE
        if (race_selected_mission==17) {
            const Sc64RaceMap *map=&sc64_race_maps[17];
            int raw_product=sc64_race_raw_unit(type);
            if ((unsigned)source>=8u || map->owner_races[source]!=R_ZERG ||
                race_z6_source_owner((unsigned)source)!=owner || raw_product<0 ||
                !sc64_mid_zerg_permission_available(17u,(unsigned)source,(unsigned)raw_product))
                return 0;
        } else
#endif
        if ((unsigned)source>=8u ||
            (race_z8_active() ? race_z8_source_owner((unsigned)source) :
                                race_zl_source_owner((unsigned)source)) != owner) return 0;
    }
#endif
#else
    if (!r || producer < 0 || producer >= MAX_BUILDINGS || !race_owner_fields_race(owner, r->race) ||
        (!building_complete(producer) && !(race_mode && b[producer].alive &&
            (b[producer].type == B_LAIR || b[producer].type == B_HIVE))) ||
        b[producer].owner != owner || !sc64_race_producer_compatible(b[producer].type,
            race_skirmish_product_producer(type)
        ) ||
        b[producer].queue_count >= 5 || (!race_mode && !race_owner_has_prereq(owner, r->prereq))) return 0;
#endif
#ifdef SC64_P8_RUNTIME
    if (!race_p8_unit_product_available(owner,b[producer].raw_owner,type)) return 0;
#endif
#ifdef SC64_T5_RUNTIME
    if (!race_t5_unit_product_available(owner, b[producer].raw_owner, type)) return 0;
    if (type == U_DROPSHIP && race_t5_active() &&
        !race_t5_starport_has_control_tower(producer)) return 0;
#endif
#ifdef SC64_T6_RUNTIME
    if (!race_t6_unit_product_available(owner, b[producer].raw_owner, type)) return 0;
    if (type == U_DROPSHIP && race_t6_active() &&
        !race_t6_can_train_dropship(producer)) return 0;
#endif
#ifdef SC64_TERRAN_LATE_RUNTIME
    if (!race_late_unit_product_available(owner, b[producer].raw_owner, type)) return 0;
    if (type == U_DROPSHIP && race_late_active() &&
        !race_t6_can_train_dropship(producer)) return 0;
#endif
    {
        const Sc64RaceBuildingRule *br = sc64_race_building_rule(b[producer].type);
        if (br && ((br->flags & SC_RACE_F_REQUIRES_POWER) ||
            (race_mode && race_skirmish_power_required(b[producer].type))) &&
            !race_site_powered(owner, b[producer].x, b[producer].y)) return 0;
    }
    if ((r->flags & SC_RACE_F_LARVA) && b[producer].larva < 1) return 0;
    count = sc64_race_product_count(type);
#ifdef SC64_SHARED_SCOURGE_COMBAT
#ifdef SC64_SHARED_EGG_JOURNAL_HOST_STAGE
#ifdef SC64_SHARED_EGG_Z6_HOST_STAGE
    if (!race_mode && race_selected_mission==17) {
        unsigned pending=race_z6_ai_pending_source_creates();
        if (pending>MAX_UNITS || !race_product_slots_available((unsigned)count+pending)) return 0;
    } else
#endif
    if (!race_mode && !SC64_EGG_IS_Z7() && (race_z8_active() || race_zl_active())) {
        unsigned pending=race_shared_trigger_obligations();
        if (pending>MAX_UNITS || !race_product_slots_available((unsigned)count+pending)) return 0;
    } else
#endif
    if (!race_product_slots_available((unsigned)count)) return 0;
#endif
#ifdef SC64_P7_CARRIER_TRAINING_ENABLED
    if (race_protoss_services_active() && !race_p7_carrier_training_slots_available((unsigned)count)) return 0;
#endif
#ifdef SC64_P4_RUNTIME
    if (!race_mode && race_selected_mission == SC64_P4_GLOBAL_ID) {
        unsigned committed = race_p4_reserved_units();
        unsigned free_slots = 0;
        for (int slot = 0; slot < MAX_UNITS; ++slot) free_slots += sc64_unit_slot_available(slot);
        for (int slot = 0; slot < MAX_BUILDINGS; ++slot) if (b[slot].alive)
            for (int q = 0; q < b[slot].queue_count; ++q) {
                int queued = b[slot].queue[(b[slot].queue_head + q) % 5];
                committed += (unsigned)sc64_race_product_count(queued);
            }
        if (committed + (unsigned)count > free_slots) return 0;
    }
#endif
#ifdef SC64_P5_RUNTIME
    if (!race_mode && race_selected_mission == SC64_P5_GLOBAL_ID) {
        unsigned committed = race_p5_reserved_units();
        unsigned free_slots = 0;
        for (int slot = 0; slot < MAX_UNITS; ++slot) free_slots += sc64_unit_slot_available(slot);
        for (int slot = 0; slot < MAX_BUILDINGS; ++slot) if (b[slot].alive)
            for (int q = 0; q < b[slot].queue_count; ++q) {
                int queued = b[slot].queue[(b[slot].queue_head + q) % 5];
                committed += (unsigned)sc64_race_product_count(queued);
            }
        if (committed + (unsigned)count > free_slots) return 0;
    }
#endif
    Sc64RaceSupplyLedger supply = race_owner_supply_ledger(owner, r->race);
    /* Zero-supply units (notably Overlords) must remain producible while
       over the current cap so the player can restore supply. */
#ifdef SC64_EGG_RUNTIME
    if (egg_job) count = sc64_z7_egg_product_count(type);
#endif
    /* A facility may take payment for a waiting job at the local limit.
     * Immediate Zerg production still requires local supply at admission.
     * Keep the separate global reservation ceiling for all production. */
    int deferred = race_supply_deferred_facility(r->race);
    int required = r->supply * count;
    int committed = race_supply_ledger_reserved(supply);
    if (!sc64_supply_allows(committed, required,
                            deferred ? SC64_SUPPLY_LIMIT : supply.provided)) {
        race_refusal = 2;
        return 0;
    }
    /* An idle facility must have room to begin its first order. Other
     * facilities' waiting orders do not consume its current supply. */
    if (deferred && !b[producer].queue_count &&
        !sc64_supply_allows(committed, required, supply.provided)) {
        Sc64RaceSupplyLedger active = race_owner_supply_ledger_for_queue(owner, r->race, 0);
        if (!sc64_supply_allows(race_supply_ledger_reserved(active), required,
                                active.provided)) {
            race_refusal = 2;
            return 0;
        }
    }
#ifdef SC64_EGG_RUNTIME
    if (egg_job) {
        int free_slots = 0;
        for (int slot = 0; slot < MAX_UNITS; ++slot) free_slots += sc64_unit_slot_available(slot);
        if (!free_slots) return 0;
    }
#endif
    bank.minerals = (unsigned short)race_owner_minerals(owner);
    bank.gas = (unsigned short)race_owner_gas(owner);
    if (!sc64_race_pay_unit(&bank, type)) {
        race_refusal = bank.minerals < r->minerals ? 1 : 12;
        return 0;
    }
    if (owner == SIDE) { minerals = bank.minerals; gas = bank.gas; }
    else { race_minerals[owner] = bank.minerals; race_gas[owner] = bank.gas; }
    if (r->flags & SC_RACE_F_LARVA) --b[producer].larva;
#ifdef SC64_EGG_RUNTIME
    if (egg_job) {
        int x, y, slot;
        race_egg_place(producer, &x, &y);
        slot = spawn_unit(owner, SC64_EGG_ACTOR, x, y);
        if (slot < 0) {
            /* Admission checked for a slot before debiting the bank. This is
             * defensive against a future synchronous spawn side effect. */
            race_add_owner_resources(owner, r->minerals, r->gas);
            ++b[producer].larva;
            return 0;
        }
        u[slot].target = type;
        u[slot].work_timer = (u16)sc64_z7_egg_duration(type);
        u[slot].raw_type = 36;
#if defined(SC64_SHARED_EGG_HOST_STAGE) || defined(SC64_SHARED_EGG_PRODUCER_HOST_STAGE)
        if (!SC64_EGG_IS_Z7()) u[slot].raw_owner = race_mode ? -1 : b[producer].raw_owner;
#endif
        u[slot].maxhp = 200;
        u[slot].hp = 200;
        u[slot].armor = 10;
        if (owner == SIDE) supply_used += sc64_z7_egg_reserved_supply(type);
        return 1;
    }
#endif
    tail = (b[producer].queue_head + b[producer].queue_count) % 5;
    b[producer].queue[tail] = type;
    if (deferred && required && !b[producer].queue_count)
        b[producer].queue_progress = SC64_QUEUE_ADMITTED;
    ++b[producer].queue_count;
    return 1;
}

/* A travel order is not a foundation. In particular it must not pay, block
 * terrain, satisfy source actor counts, or leave an immortal progress=-1
 * Extractor if its Drone is interrupted. Recheck the same admission at arrival. */
static int race_build_request_valid(int owner, int worker, int type,
                                    int *x, int *y, int arriving)
{
    const Sc64RaceBuildingRule *r = sc64_race_building_rule(type);
    if (owner < 0 || owner > 4 || !x || !y) return 0;
#ifdef SC64_ZP_CAMPAIGN_STORAGE
    if (!race_zerg_campaign_product_available(owner, sc64_race_raw_building(type))) return 0;
#endif
#ifdef SC64_Z7_COLONY_DEFENSE_ENABLED
    if (type==B_CREEP_COLONY && race_colony_profile_allowed() &&
        !race_colony_product_allowed(owner,worker>=0 && worker<MAX_UNITS ? u[worker].raw_owner : -1,type)) return 0;
#endif
#ifdef SC64_P8_RUNTIME
    if (!race_p8_building_product_available(owner,worker>=0 && worker<MAX_UNITS ? u[worker].raw_owner : -1,type)) return 0;
#endif
#ifdef SC64_TERRAN_LATE_RUNTIME
    if (!race_late_building_product_available(owner,
            worker >= 0 && worker < MAX_UNITS ? u[worker].raw_owner : -1,
            type)) return 0;
#endif
#ifdef SC64_T5_RUNTIME
    if (type == B_CONTROL_TOWER) return 0; /* Starport-only add-on path. */
    if (!race_t5_building_product_available(owner,
            worker >= 0 && worker < MAX_UNITS ? u[worker].raw_owner : -1,
            type)) return 0;
#endif
#ifdef SC64_T6_RUNTIME
    if (!race_t6_building_product_available(owner,
            worker >= 0 && worker < MAX_UNITS ? u[worker].raw_owner : -1,
            type)) return 0;
#endif
    if (type == B_REFINERY || type == B_EXTRACTOR || type == B_ASSIMILATOR) {
        int geyser = geyser_at(*x, *y);
        if (geyser < 0) return 0;
        *x = field_geysers[geyser].x;
        *y = field_geysers[geyser].y;
    }
    if (!r || !race_owner_fields_race(owner, r->race) || worker < 0 || worker >= MAX_UNITS ||
        !u[worker].alive || u[worker].owner != owner ||
        (race_mode ? (!sc64_race_is_worker(u[worker].type) ||
            sc64_race_unit_rule(u[worker].type)->race != r->race) : u[worker].type != r->worker) ||
        !race_can_site(owner, type, *x, *y) ||
        !can_place_except_worker(type, *x, *y, arriving ? worker : -1)) return 0;
    return find_build_slot() >= 0;
}

static int race_start_build(int owner, int worker, int type, int x, int y)
{
    Sc64RaceBank bank;
    if (!build_worker_available(worker, owner, -1) ||
        !race_build_request_valid(owner, worker, type, &x, &y, 0)) return 0;
    bank.minerals = (unsigned short)race_owner_minerals(owner);
    bank.gas = (unsigned short)race_owner_gas(owner);
    if (!sc64_race_pay_building(&bank, type)) return 0;
#ifdef SC64_T6_RUNTIME
    if (u[worker].order == ORDER_REPAIR) {
        u[worker].carry = 0; u[worker].work_timer = 0;
#ifdef SC64_WORKER_CARGO_KIND
        sc64_worker_cargo_clear(&u[worker]);
#endif
    }
#endif
    if (u[worker].order == ORDER_MINE || u[worker].order == ORDER_GAS)
        u[worker].work_timer = 0;
#ifdef SC64_WORKER_CARGO_KIND
    sc64_worker_gather_pending_set(&u[worker], 0);
#endif
    u[worker].order = ORDER_BUILD_PENDING;
    SC64_CMD_FORGET(worker);
    u[worker].target = type;
    u[worker].tx = x;
    u[worker].ty = y;
    u[worker].path_timer = 0;
    u[worker].path_retry = 0;
    return 1;
}

/* Rare construction travel/commit work stays in ROM, outside the hot combat
 * loop and its very small IWRAM reserve. No extra per-worker storage is used. */
static void __attribute__((noinline)) race_pending_build_tick(int worker)
{
    Unit *q = &u[worker];
    int x = q->tx, y = q->ty, type = q->target, slot;
    Sc64RaceBank bank;
    if (dist2(q->x, q->y, x, y) > BUILD_WORK_RANGE * BUILD_WORK_RANGE) {
        move_toward(q, x, y);
        return;
    }
    if (!race_build_request_valid(q->owner, worker, type, &x, &y, 1)) goto cancel;
    bank.minerals = (unsigned short)race_owner_minerals(q->owner);
    bank.gas = (unsigned short)race_owner_gas(q->owner);
    if (!sc64_race_pay_building(&bank, type)) goto cancel;
    {
        int source_owner = race_creation_source_owner(q->owner, q->raw_owner);
        slot = spawn_build(q->owner, type, x, y, 1);
        if (slot < 0) goto cancel;
#ifdef SC64_CAMPAIGN_CONTROLLER_HOST_STAGE
        { int controller=sc64_controller_unit(worker);
          if (sc64_controller_valid(controller,q->owner)) sc64_current_building[slot]=(u8)controller; }
#endif
        if (source_owner >= 0 && b[slot].raw_owner < 0)
            b[slot].raw_owner = source_owner;
    }
    /* No yield or callback can spend the wallet between validation and this
     * commit. A failed slot allocation leaves the real wallet untouched. */
    if (q->owner == SIDE) {
        minerals = bank.minerals; gas = bank.gas;
        if (type == B_REFINERY) b[slot].level = PAID_REFINERY;
    } else { race_minerals[q->owner] = bank.minerals; race_gas[q->owner] = bank.gas; }
    q->order = ORDER_BUILD;
    q->target = slot;
    q->tx = x; q->ty = y;
    q->path_timer = q->path_retry = 0;
    (void)race_builder_arrived(worker);
    return;
cancel:
    q->order = ORDER_IDLE;
    q->target = -1;
    q->path_timer = q->path_retry = 0;
}

#ifdef SC64_ZP_CAMPAIGN_STORAGE
/* In-place Lair upgrade: keep source provenance, position and larva slots.
 * The existing bounded construction clock supplies the authored 30 Hz timing.
 * An empty queue avoids silently discarding a paid larva product. */
static int race_start_lair_morph(int building)
{
    const Sc64RaceBuildingRule *r = sc64_race_building_rule(B_LAIR);
    Sc64RaceBank bank;
    if (race_human != R_ZERG || building < 0 || building >= MAX_BUILDINGS ||
        !building_complete(building) || b[building].owner != SIDE ||
        b[building].type != B_HATCHERY || b[building].queue_count ||
        !race_owner_has_prereq(SIDE, r->prereq)) return 0;
    bank.minerals = (unsigned short)minerals;
    bank.gas = (unsigned short)gas;
    if (!sc64_race_pay_building(&bank, B_LAIR)) return 0;
    minerals = bank.minerals; gas = bank.gas;
    b[building].type = B_LAIR;
    b[building].raw_type = sc64_race_raw_building(B_LAIR);
    b[building].maxhp = r->hp;
    b[building].under_construction = 1;
    b[building].build_progress = 0;
    invalidate_path_grid();
    return 1;
}
#endif

/* Called by the worker's build-arrival branch. Protoss warp-in returns the
 * Probe immediately. Zerg construction consumes the Drone and its supply. */
#ifdef SC64_Z6_RUNTIME
static int __attribute__((noinline)) race_builder_arrived(int worker)
#else
static int race_builder_arrived(int worker)
#endif
{
    int building;
    if (worker < 0 || worker >= MAX_UNITS || !u[worker].alive || u[worker].order != ORDER_BUILD) return 0;
    building = u[worker].target;
    if (building < 0 || building >= MAX_BUILDINGS || !b[building].alive) return 0;
    if (race_owner_identity(u[worker].owner) == R_TER || SC64_P10_TERRAN_BUILDER(worker)) return 0;
    if (dist2(u[worker].x, u[worker].y, b[building].x, b[building].y) >
        BUILD_WORK_RANGE * BUILD_WORK_RANGE) return 0;
    if (b[building].build_progress < 0) b[building].build_progress = 0;
    if (race_owner_identity(u[worker].owner) == R_ZERG) {
        int supply = unit_supply(u[worker].type);
        u[worker].carry = 0;
#ifdef SC64_WORKER_CARGO_KIND
        sc64_worker_cargo_clear(&u[worker]);
        sc64_worker_gather_pending_set(&u[worker], 0);
#endif
#ifdef SC64_Z6_RUNTIME
        if (race_z6_active() && u[worker].owner==SIDE &&
            u[worker].raw_type==41 && u[worker].raw_owner==3 &&
            race_z6.human_drone_morphs<4u) ++race_z6.human_drone_morphs;
#endif
        if (u[worker].owner == SIDE) supply_used -= supply;
#ifdef SC64_CONTACT_MEMO_ENABLED
        /* Build arrival can consume a Drone inside the active bucket pass,
         * without going through hit_target or the bucket move hook. */
        SC64_CONTACT_MEMO_INVALIDATE();
#endif
        u[worker].alive = 0;
    } else {
        u[worker].order = ORDER_IDLE;
#ifdef SC64_WORKER_CARGO_KIND
        sc64_worker_gather_pending_set(&u[worker], 0);
#endif
        u[worker].target = -1;
    }
    return 1;
}

/* Terran buildings have no shields. Their serialized remainder word stores
 * a Q8 HP deficit in bits 0..7 and last damage owner 0..4 above it. This uses
 * the existing 0..1279 codec range, without growing GBA actor storage. */
static int __attribute__((noinline)) race_building_can_burn(const Building *q)
{
    const Sc64RaceBuildingRule *rule=sc64_race_building_rule(q->type);
    int raw=q->raw_type>=0?q->raw_type:sc64_race_raw_building(q->type);
    const Sc64StockUnitProfile *stock=sc64_stock_unit_profile(raw);
    return rule && rule->race==R_TER && raw>=106 && raw<=129 && stock &&
           (stock->flags&SC64_STOCK_F_BUILDING) && !stock->shields;
}

static void __attribute__((noinline)) race_tick_building_damage(int slot)
{
    Building *q=&b[slot];
    unsigned before,after,hp,packed;
    if (q->under_construction || q->hp<=0 || q->maxhp<=0 ||
        (unsigned)q->hp*100u >= (unsigned)q->maxhp*34u ||
        !sc64_building_burn_source_frame((unsigned)frame) ||
        !race_building_can_burn(q)) return;
    packed=(unsigned)q->shield_remainder;
    before=sc64_building_burn_hp_q8((unsigned)q->hp,packed);
    after=sc64_building_burn_tick(before,(unsigned)q->maxhp,1,1,1,0,(unsigned)frame);
    if (before==after) return;
    sc64_building_burn_store_hp(after,&hp,&packed);
    q->hp=(int)hp; q->shield_remainder=(int)packed;
    if (!after) destroy_building(slot,(int)sc64_building_burn_owner(packed));
}

static void race_tick_state(void)
{
    int i,used=0,cap=0;
#ifdef SC64_Z5_RUNTIME
    int z5_regeneration_active = race_z5_active();
#endif
    for (i = 0; i < MAX_BUILDINGS; ++i) if (b[i].alive &&
        (!b[i].under_construction ||
         (race_mode && (b[i].type == B_LAIR || b[i].type == B_HIVE)) ||
#ifdef SC64_Z7_EGG_PRODUCTION
         race_z7_morphing_egg_hall(b[i].owner, i) ||
#endif
         0) &&
        b[i].owner >= 0 && b[i].owner < 5 && race_owner_identity(b[i].owner) == R_ZERG &&
        sc64_race_is_zerg_townhall(b[i].type)) {
        if (b[i].larva < SC64_LARVA_CAP && ++b[i].larva_timer >= SC64_LARVA_PERIOD) {
            b[i].larva_timer = 0;
            if (b[i].larva < SC64_LARVA_CAP) ++b[i].larva;
        }
    }
    for (i = 0; i < MAX_UNITS; ++i) if (u[i].alive && u[i].type >= 0 && u[i].type < SC_RU_COUNT) {
        const Sc64RaceUnitRule *r = sc64_race_unit_rule(u[i].type);
#ifdef SC64_BATTLECRUISER_ENERGY_EXPERIMENT
        if (sc64_race_is_battlecruiser(u[i].type)) {
            int key = sc64_battlecruiser_owner_key(race_mode, race_selected_mission, u[i].owner, u[i].raw_owner);
            int reactor = key >= 0 && sc64_battlecruiser_tech_has(
                sc64_battlecruiser_tech_bits, (unsigned)key, SC64_BC_TECH_REACTOR);
            (void)sc64_battlecruiser_energy_tick(
                &u[i].carry, reactor, sc64_battlecruiser_source_tick_due());
        }
#endif
#ifdef SC64_Z5_RUNTIME
        if (z5_regeneration_active) {
            int raw_type = -1;
            if (u[i].type == U_ZERGLING)
                raw_type = SC64_Z5_HP_REGEN_RAW_ZERGLING;
#ifdef SC64_ZP_CAMPAIGN_ACTORS
            else if (u[i].type == U_ZP_INFESTED_KERRIGAN)
                raw_type = SC64_Z5_HP_REGEN_RAW_INFESTED_KERRIGAN;
#endif
            if (raw_type >= 0)
#ifdef SC64_EXPERIMENTAL_RESEARCH_Q8_COMBAT
            {
                unsigned hp,maximum=(unsigned)u[i].maxhp*256u;
                /* Four Q8/source update at 24 Hz becomes 16/5 Q8 per
                 * 30 Hz update. The non-shield alias now stores residue 0..4. */
                if (u[i].maxhp>0 && u[i].shield_remainder<5 &&
                    sc64_pr_q8_actor_hp(i,&hp) && hp>0 && hp<=maximum) {
                    if (hp==maximum) u[i].shield_remainder=0;
                    else {
                        unsigned phase=(unsigned)u[i].shield_remainder+16u;
                        unsigned gain=phase/5u;
                        hp=maximum-hp<gain ? maximum : hp+gain;
                        if (sc64_pr_q8_commit_hp(i,hp))
                            u[i].shield_remainder=(u16)(hp==maximum ? 0u : phase%5u);
                    }
                }
            }
#else
                (void)sc64_z5_hp_regen_tick(raw_type, &u[i].hp, u[i].maxhp,
                                             &u[i].shield_remainder, 0);
#endif
        }
#endif
        if(u[i].owner==SIDE){used+=unit_slot_supply(&u[i]);cap+=sc64_race_unit_supply_provided(u[i].type);}
        if (r->shields && u[i].shield < r->shields) {
            unsigned short value = (unsigned short)u[i].shield;
            unsigned short rem = (unsigned short)u[i].shield_remainder;
#ifdef SC64_EXPERIMENTAL_RESEARCH_Q8_COMBAT
            sc64_pr_q8_regen(&value,r->shields,&rem);
#else
#ifdef SC64_BATTERY_SERVICE_ENABLED
            if (race_battery_active()) {
                unsigned shield_value=value, shield_rem=rem;
                sc64_p7_battery_passive_shield_tick(&shield_value,r->shields,
                                                     &shield_rem);
                value=(unsigned short)shield_value;
                rem=(unsigned short)shield_rem;
            } else
#endif
                sc64_race_shield_tick_30fps(&value, r->shields, &rem);
#endif
            u[i].shield = value;
            u[i].shield_remainder = rem;
        }
    }
    for (i = 0; i < MAX_BUILDINGS; ++i) if (b[i].alive) {
        race_tick_building_damage(i);
        if (!b[i].alive) continue;
        if(b[i].owner==SIDE&&(!b[i].under_construction ||
            (race_mode && (b[i].type == B_LAIR || b[i].type == B_HIVE))))
            cap+=sc64_race_building_rules[b[i].type].supply_provided;
        unsigned short max = sc64_race_building_shields(b[i].type);
        if (max && b[i].shield < max) {
            unsigned short value = (unsigned short)b[i].shield;
            unsigned short rem = (unsigned short)b[i].shield_remainder;
#ifdef SC64_EXPERIMENTAL_RESEARCH_Q8_COMBAT
            sc64_pr_q8_regen(&value,max,&rem);
#else
            sc64_race_shield_tick_30fps(&value, max, &rem);
#endif
            b[i].shield = value;
            b[i].shield_remainder = rem;
        }
#ifdef SC64_BATTERY_SERVICE_ENABLED
        if (race_battery_active() && sc64_race_raw_building(b[i].type)==172 &&
            !b[i].under_construction && b[i].queue_count==0) {
            unsigned energy=(unsigned)b[i].queue_progress;
            unsigned phase=(unsigned)b[i].level;
            sc64_p7_battery_regenerate(&energy,&phase);
            b[i].queue_progress=(int)energy;
            b[i].level=(int)phase;
        }
#endif
    }
    supply_used=used;supply_cap=cap;
}

#ifdef SC64_CONSTRUCTION_HP
static int race_construction_growth_is_morph(const Building *building)
{
    if (race_construction_deferred_morph(building) >= 0) return 1;
    if (race_mode && (building->type == B_SUNKEN_COLONY || building->type == B_SPORE_COLONY)) return 1;
    if (building->type == B_LAIR || building->type == B_HIVE ||
        building->type == B_GREATER_SPIRE) return 1;
#ifdef SC64_Z7_COLONY_DEFENSE_ENABLED
    if (building->flags & (SC64_Z7_SUNKEN_MORPH_FLAG |
                           SC64_Z7_SPORE_MORPH_FLAG)) return 1;
#endif
    return 0;
}

static int race_construction_morph_source_max(int type)
{
    int source = -1;
    if (type == B_LAIR) source = B_HATCHERY;
    else if (type == B_HIVE) source = B_LAIR;
    else if (type == B_GREATER_SPIRE) source = B_SPIRE;
    else if (race_mode && (type == B_SUNKEN_COLONY || type == B_SPORE_COLONY)) source = B_CREEP_COLONY;
    return source >= 0 ? sc64_race_building_rule(source)->hp : 0;
}

/* Keep optional integer construction math out of ARM hot-path inlining. */
static void __attribute__((noinline))
race_construction_hp_progress(int i, int progress, int total)
{
    Building *building;
    int gain, shield_max;
    if (i < 0 || i >= MAX_BUILDINGS || progress <= 0 || total <= 0) return;
    building = &b[i];
    if (!building->alive || !building->under_construction ||
        building->hp <= 0 || race_construction_growth_is_morph(building)) return;
#ifdef SC64_EXPERIMENTAL_RESEARCH_Q8_COMBAT
    const int fractional = 1;
#else
    const int fractional = 0;
#endif
    const Sc64RaceBuildingRule *rule = sc64_race_building_rule(building->type);
    if (!(building->flags & SC64_CHP1_SITE) &&
        sc64_construction_has_work_clock(building->type, rule))
        gain = (int)sc64_construction_work_gain(building->maxhp, progress,
                  rule->build_frames, rule->race == R_TER, fractional);
    else
        gain = sc64_construction_hp_gain(building->maxhp, progress, total) *
               (fractional ? 256 : 1);
    if (gain > 0) {
#ifdef SC64_EXPERIMENTAL_RESEARCH_Q8_COMBAT
        unsigned hp, maximum=(unsigned)building->maxhp*256u, added=(unsigned)gain;
        if (!sc64_pr_q8_actor_hp(MAX_UNITS+i,&hp) || hp>maximum) return;
        hp=maximum-hp<added ? maximum : hp+added;
        if (!sc64_pr_q8_commit_hp(MAX_UNITS+i,hp)) return;
#else
        building->hp += gain;
        if (building->hp > building->maxhp) building->hp = building->maxhp;
#endif
    }
    shield_max = sc64_race_building_shields(building->type);
#ifdef SC64_ZP_CAMPAIGN_ACTORS
    {
        const Sc64ZpBuildingFact *fact = sc64_zp_building_fact(building->type);
        if (fact) shield_max = fact->shields;
    }
#endif
    if (shield_max > building->shield && shield_max > 0) {
        gain = sc64_construction_shield_gain(shield_max, progress, total);
#ifdef SC64_EXPERIMENTAL_RESEARCH_Q8_COMBAT
        unsigned shield, maximum=(unsigned)shield_max*256u, added=(unsigned)gain*256u;
        if (!sc64_pr_q8_actor_shield(MAX_UNITS+i,&shield) || shield>maximum) return;
        shield=maximum-shield<added ? maximum : shield+added;
        (void)sc64_pr_q8_commit_shield(MAX_UNITS+i,shield);
#else
        building->shield += gain;
        if (building->shield > shield_max) building->shield = shield_max;
#endif
    }
}
#endif

static void race_complete_building(int i)
{
    const Sc64RaceBuildingRule *r;
    int deferred;
    if (i < 0 || i >= MAX_BUILDINGS || !b[i].alive || !b[i].under_construction) return;
    deferred = race_construction_deferred_morph(&b[i]);
    if (deferred >= 0) {
        b[i].type = deferred;
        b[i].maxhp = sc64_race_building_max_hp(deferred);
    }
    r = sc64_race_building_rule(b[i].type);
    b[i].under_construction = 0;
#ifdef SC64_CONSTRUCTION_HP
    b[i].flags &= ~SC64_CHP1_SITE;
    {
        int old_max = race_construction_morph_source_max(b[i].type);
        if (old_max > 0) {
#ifdef SC64_EXPERIMENTAL_RESEARCH_Q8_COMBAT
            unsigned hp; int64_t next;
            if (!sc64_pr_q8_actor_hp(MAX_UNITS+i,&hp)) return;
            next=(int64_t)hp+((int64_t)b[i].maxhp-old_max)*256;
            /* Native Sunken completion retains positive fractional HP. */
            if (next<256 && (next<=0 || b[i].type!=B_SUNKEN_COLONY)) next=256;
            if (next>(int64_t)b[i].maxhp*256) next=(int64_t)b[i].maxhp*256;
            if (!sc64_pr_q8_commit_hp(MAX_UNITS+i,(unsigned)next)) return;
#else
            b[i].hp = sc64_construction_morph_hp(b[i].hp, old_max, b[i].maxhp);
#endif
        }
        else if (!race_construction_growth_is_morph(&b[i]) &&
                 b[i].hp > b[i].maxhp)
            b[i].hp = b[i].maxhp;
    }
#else
    b[i].hp = b[i].maxhp;
#endif
    b[i].build_progress = 0;
    if (b[i].type == B_REFINERY) b[i].level = 0;
#ifdef SC64_NEAREST_RESOURCE_DEPOT
    if (race_resource_depot_type(b[i].type)) race_depot_cache_clear_no_home();
#endif
    if (r && r->supply_provided && b[i].owner == SIDE) supply_cap += r->supply_provided;
    if (sc64_race_is_zerg_townhall(b[i].type) &&
        (!race_mode || b[i].type == B_HATCHERY)) b[i].larva = 3;
#ifdef SC64_CUSTOM_EGGS_ACTIVE
    /* A Hatchery finished during a Custom Game starts as the reference's
     * does: its timer is zero, so one Larva appears at once and the others
     * follow at the spawn rate (OpenBW bwgame.h 15896, 8284-8289). Only the
     * match's starting hall begins with three (21171-21172). */
    if (race_mode && b[i].type == B_HATCHERY) { b[i].larva = 1; b[i].larva_timer = 0; }
#endif
}

#ifdef SC64_CONSTRUCTION_HP
/* Construction is uncommon beside movement/combat. Keep its full progression
 * in ROM so sharing the mechanic does not consume the tight hot-code reserve. */
static void __attribute__((noinline)) race_construction_worker_tick(int worker)
{
    Unit *q = &u[worker];
    int slot = q->target;
    int total = building_construction_time(&b[slot]);
    int progress = ++b[slot].build_progress;
    race_construction_hp_progress(slot, progress, total);
    if (progress >= total) {
        race_complete_building(slot);
        q->order = ORDER_IDLE;
        q->target = -1;
    }
}
#endif

#ifdef SC64_P3_PRODUCTION_EXIT
typedef struct {
    int producer_type;
    int reserved;
    int reserved_x, reserved_y, reserved_type;
} Sc64P3ProductionExitContext;

static int sc64_p3_exit_in_bounds(void *opaque, int x, int y)
{
    (void)opaque;
    return x >= 0 && y >= 0 && x < WORLD_W && y < WORLD_H;
}

static int sc64_p3_exit_terrain_fits(void *opaque, int x, int y)
{
    (void)opaque;
    return !terrain_blocked(x / 16, y / 16);
}

static int sc64_p3_exit_radius(int type)
{
#ifdef SC64_ZP_CAMPAIGN_ACTORS
    return sc64_game_unit_collision_radius(type);
#else
    (void)type;
    return 6;
#endif
}

static int sc64_p3_exit_building_blocked(void *opaque, int x, int y, int flying)
{
    int radius = sc64_p3_exit_radius(((Sc64P3ProductionExitContext *)opaque)->producer_type);
    /* Ground structures block ground exits, but a flying producer can emerge
     * over them. Unit collision remains flight-class-aware below. */
    if (flying) return 0;
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        if (!b[i].alive) continue;
#ifdef SC64_BATTLECRUISER_FLIGHT_EXPERIMENT
        if (race_bc_facility_airborne(i)) continue;
#endif
        if (b[i].type == B_ZERG_BEACON) continue;
#if defined(SC64_T4_RUNTIME) || defined(SC64_ZP_CAMPAIGN_ACTORS)
        if (!sc64_t4_building_collidable(i)) continue;
#endif
        if (dist2(x, y, b[i].x, b[i].y) < (radius + 14) * (radius + 14)) return 1;
    }
    return 0;
}

static int sc64_p3_exit_unit_blocked(void *opaque, int x, int y, int flying)
{
    Sc64P3ProductionExitContext *ctx = (Sc64P3ProductionExitContext *)opaque;
    int radius = sc64_p3_exit_radius(ctx->producer_type);
    if (ctx->reserved &&
        sc64_race_unit_flying(ctx->reserved_type) == flying &&
        dist2(x, y, ctx->reserved_x, ctx->reserved_y) < radius * radius)
        return 1;
    for (int i = 0; i < MAX_UNITS; ++i) {
        if (!u[i].alive || SC64_TRANSPORT_LOADED(&u[i]) || SC64_SCARAB_NONCOLLIDING(&u[i])) continue;
        if (sc64_race_unit_flying(u[i].type) != flying) continue;
#if defined(SC64_T4_RUNTIME) || defined(SC64_ZP_CAMPAIGN_ACTORS)
        if (!sc64_game_unit_collidable(u[i].type)) continue;
#endif
        int other_radius = sc64_p3_exit_radius(u[i].type);
        int required = other_radius > radius ? other_radius : radius;
        if (dist2(x, y, u[i].x, u[i].y) < required * required) return 1;
    }
    return 0;
}

static int sc64_p3_exit_reachable(void *opaque, int from_x, int from_y, int x, int y)
{
    Sc64P3ProductionExitContext *ctx = (Sc64P3ProductionExitContext *)opaque;
    int next_x, next_y;
    if (sc64_race_unit_flying(ctx->producer_type)) return 1;
    /* path_next_tile treats blocked goals as approach targets. A production
     * point must be open itself, or it could teleport into a sealed tile. */
    if (!is_traversable(x / 16, y / 16, -1)) return 0;
    return path_next_tile(from_x, from_y, x, y, &next_x, &next_y);
}

static int sc64_p3_find_production_exit(int producer, int type,
                                        int preferred_x, int preferred_y,
                                        int *out_x, int *out_y,
                                        Sc64P3ProductionExitContext *ctx)
{
    Sc64ProductionExitOps ops;
    ctx->producer_type = type;
    ops.context = ctx;
    ops.in_bounds = sc64_p3_exit_in_bounds;
    ops.terrain_fits = sc64_p3_exit_terrain_fits;
    ops.building_blocked = sc64_p3_exit_building_blocked;
    ops.unit_blocked = sc64_p3_exit_unit_blocked;
    ops.reachable = sc64_p3_exit_reachable;
    return sc64_production_exit_find(&ops, b[producer].x, b[producer].y,
                                     preferred_x, preferred_y,
                                     sc64_race_unit_flying(type), out_x, out_y);
}
#endif

static void race_tick_buildings(void)
{
    int available_supply[5][2];
    unsigned known_supply = 0;
    int i;
    for (i = 0; i < MAX_BUILDINGS; ++i) if (b[i].alive) {
#ifdef SC64_BATTLECRUISER_FLIGHT_EXPERIMENT
        if (race_bc_facility_airborne(i)) continue;
#endif
#ifdef SC64_TERRAN_LATE_RUNTIME
        if (race_late_airborne(i)) continue;
#endif
        int type, frames, x, y, supply, owner;
        const Sc64RaceBuildingRule *br;
#ifdef SC64_BATTLECRUISER_RESEARCH_EXPERIMENT
        if (b[i].level && sc64_race_raw_building(b[i].type) == 118) {
            race_bc_lab_tick(i);
            continue;
        }
#endif
        if (b[i].under_construction) {
            br = sc64_race_building_rule(b[i].type);
            if (race_mode && br && br->race == R_TER) {
                const Sc64SkirmishRecord *addon = race_skirmish_build_record(b[i].owner,
                    sc64_race_raw_building(b[i].type));
                if (addon && addon->kind == SC64_SK_ADDON) {
                    int total = building_build_time(b[i].type);
                    int progress = ++b[i].build_progress;
#ifdef SC64_CONSTRUCTION_HP
                    race_construction_hp_progress(i, progress, total);
#endif
                    if (progress >= total) race_complete_building(i);
                    continue;
                }
            }
#ifdef SC64_CONSTRUCTION_HP
            if (br && (br->race == R_ZERG || br->race == R_PROTOSS) &&
                b[i].build_progress >= 0) {
                int total = building_construction_time(&b[i]);
                int progress = ++b[i].build_progress;
                race_construction_hp_progress(i, progress, total);
                if (progress >= total) race_complete_building(i);
            }
#else
            if (br && (br->race == R_ZERG || br->race == R_PROTOSS) && b[i].build_progress >= 0 && ++b[i].build_progress >= building_build_time(b[i].type))
                race_complete_building(i);
#endif
            if (!b[i].under_construction) known_supply = 0;
            if (!(race_mode && sc64_race_is_zerg_townhall(b[i].type) &&
                  b[i].type != B_HATCHERY)) continue;
        }
        if (!b[i].queue_count) continue;
        owner = b[i].owner;
        type = b[i].queue[b[i].queue_head];
#ifdef SC64_Z8_RUNTIME
        race_z8_note_product_building(i);
#endif
#ifdef SC64_Z9_RUNTIME
        race_zl_note_product_building(i);
#endif
#ifdef SC64_P8_RUNTIME
        race_p8_note_product_building(i);
#endif
#ifdef SC64_P9_RUNTIME
        race_p9_note_product_building(i);
#endif
#ifdef SC64_P10_RUNTIME
        race_p10_note_product_building(i);
#endif
        {
            const Sc64RaceUnitRule *ur = sc64_race_unit_rule(type);
            if (!ur) continue;
            const Sc64RaceBuildingRule *pr = sc64_race_building_rule(b[i].type);
            int admitted = b[i].queue_progress == SC64_QUEUE_ADMITTED;
            frames = (ur->build_frames * 5 + 3) / 4;
            if (pr && ((pr->flags & SC_RACE_F_REQUIRES_POWER) ||
                (race_mode && race_skirmish_power_required(b[i].type))) &&
                !race_site_powered(owner, b[i].x, b[i].y)) {
                if (admitted) {
                    /* Without power the job has not begun. Release today's
                     * admission reservation and retry from the paid queue. */
                    b[i].queue_progress = 0;
                    known_supply = 0;
                }
                continue;
            }
            if (admitted) b[i].queue_progress = 0;
            else if (!b[i].queue_progress && ur->supply &&
                race_supply_deferred_facility(ur->race)) {
                unsigned seat = (unsigned)owner;
                if (seat >= 5) continue;
                unsigned race_index = ur->race == R_PROTOSS;
                unsigned bit = 1u << (seat * 2 + race_index);
                int *available = &available_supply[seat][race_index];
                if (!(known_supply & bit)) {
                    Sc64RaceSupplyLedger live =
                        race_owner_supply_ledger_for_queue(owner, ur->race, 0);
                    *available = sc64_supply_limit(live.provided) -
                                 race_supply_ledger_reserved(live);
                    known_supply |= bit;
                }
                int required = ur->supply * sc64_race_product_count(type);
                if (required > *available) {
                    if (owner == SIDE && selected_building == i &&
                        (!toast_timer || toast_id == 4)) toast(2);
                    continue;
                }
                /* Completion replaces the active order's supply with its
                 * unit. Reserve a starting order before checking the next. */
                *available -= required;
            }
        }
        if (++b[i].queue_progress < frames) continue;
#ifdef SC64_P4_RUNTIME
        if (!race_mode && race_selected_mission == SC64_P4_GLOBAL_ID) {
            unsigned free_slots = 0;
            for (int slot = 0; slot < MAX_UNITS; ++slot) free_slots += sc64_unit_slot_available(slot);
            if (free_slots < race_p4_reserved_units() + (unsigned)sc64_race_product_count(type)) {
                b[i].queue_progress = frames - 1;
                continue;
            }
        }
#endif
        x = b[i].x + 20; y = b[i].y + 4;
        if (x >= WORLD_W - 8) x = b[i].x - 20;
#ifdef SC64_P3_PRODUCTION_EXIT
        if (!race_mode && race_selected_mission == SC64_P3_GLOBAL_ID) {
            Sc64P3ProductionExitContext ctx;
            int first_x = x, first_y = y;
            if (sc64_race_product_count(type) == 2) {
                int second_x, second_y, free_slots = 0;
                ctx.reserved = 0;
                for (int slot = 0; slot < MAX_UNITS; ++slot) free_slots += sc64_unit_slot_available(slot);
                if (free_slots < 2 ||
                    !sc64_p3_find_production_exit(i, type, x, y, &first_x, &first_y, &ctx)) {
                    b[i].queue_progress = frames > 8 ? frames - 8 : 0;
                    continue;
                }
                ctx.reserved = 1;
                ctx.reserved_x = first_x; ctx.reserved_y = first_y; ctx.reserved_type = type;
                if (!sc64_p3_find_production_exit(i, type, first_x + 8, first_y,
                                                  &second_x, &second_y, &ctx)) {
                    b[i].queue_progress = frames > 8 ? frames - 8 : 0;
                    continue;
                }
                int source_owner = race_creation_source_owner(owner, b[i].raw_owner);
                int first_slot = race_spawn_product_from(owner, type, first_x, first_y, source_owner, i);
                if (first_slot < 0 || race_spawn_product_from(owner, type, second_x, second_y, source_owner, i) < 0) {
                    /* Capacity was checked before planning and no world state
                     * changes between the paired spawns; this is defensive. */
                    if (first_slot >= 0) u[first_slot].alive = 0;
                    b[i].queue_progress = frames > 8 ? frames - 8 : 0;
                    continue;
                }
            } else {
                int spawned;
                ctx.reserved = 0;
                if (!sc64_p3_find_production_exit(i, type, x, y, &first_x, &first_y, &ctx)) {
                    b[i].queue_progress = frames > 8 ? frames - 8 : 0;
                    continue;
                }
                spawned = race_spawn_product_from(owner, type, first_x, first_y,
                                             race_creation_source_owner(owner, b[i].raw_owner), i);
                if (spawned < 0) {
                    b[i].queue_progress = frames > 8 ? frames - 8 : 0;
                    continue;
                }
                if (sc64_race_is_worker(type)) {
                    int patch = nearest_mineral(first_x, first_y);
                    if (patch >= 0 && patch < MAX_MINERALS && m[patch].amount > 0) {
                        u[spawned].order = ORDER_MINE; u[spawned].target = patch; u[spawned].work_timer = 0;
                    }
                }
            }
            supply = sc64_race_unit_supply_provided(type);
            if (supply && owner == SIDE) supply_cap += supply;
            b[i].queue_head = (b[i].queue_head + 1) % 5;
            --b[i].queue_count;
            b[i].queue_progress = 0;
            continue;
        }
#endif
        if (sc64_race_product_count(type) == 2) {
            int free_slots=0;
            for(int slot=0;slot<MAX_UNITS;slot++)if(sc64_unit_slot_available(slot))free_slots++;
            if(free_slots<2){b[i].queue_progress=frames-1;continue;}
            int source_owner = race_creation_source_owner(owner, b[i].raw_owner);
            if (race_spawn_product_from(owner, type, x, y, source_owner, i) < 0 ||
                race_spawn_product_from(owner, type, x + 8, y, source_owner, i) < 0) {
                b[i].queue_progress = frames - 1;
                continue;
            }
        } else {
            int spawned = race_spawn_product_from(owner, type, x, y,
                                             race_creation_source_owner(owner, b[i].raw_owner), i);
            if (spawned >= 0 && sc64_race_is_worker(type)) {
                int patch = nearest_mineral(x,y);
#ifndef SC64_IMPORTED_SKIRMISH
                if(race_mode){int base=owner==SIDE?0:owner==ENEMY?1:owner==RESCUABLE?2:3;
                    patch=base*4+((owner+frame/600)&3);}
#endif
                if (patch >= 0 && patch < MAX_MINERALS && m[patch].amount > 0) {
                    u[spawned].order = ORDER_MINE; u[spawned].target = patch; u[spawned].work_timer = 0;
                }
            }
            if (spawned < 0) {
            b[i].queue_progress = frames - 1;
            continue;
            }
        }
        supply = sc64_race_unit_supply_provided(type);
        if (supply && owner == SIDE) supply_cap += supply;
        b[i].queue_head = (b[i].queue_head + 1) % 5;
        --b[i].queue_count;
        b[i].queue_progress = 0;
    }
}

#ifdef SC64_IMPORTED_SKIRMISH
enum { RACE_OPENING_WORKER_SPACING = 12, RACE_OPENING_WORKER_DEPTH = 28 };

static void race_skirmish_opening_fields(int hall_x, int hall_y, int fields[4])
{
    for (int worker = 0; worker < 4; ++worker) {
        int best = 0x7fffffff;
        fields[worker] = -1;
        for (int patch = 0; patch < MAX_MINERALS; ++patch) {
            if (m[patch].amount <= 0) continue;
            int used = 0;
            for (int prior = 0; prior < worker; ++prior)
                used |= fields[prior] == patch;
            if (used) continue;
            int distance = dist2(m[patch].x, m[patch].y, hall_x, hall_y);
            if (distance >= best) continue;
            fields[worker] = patch;
            best = distance;
        }
    }
}

/* Start the whole crew beside its hall when the row can reach its jobs.
 * Use a standing worker for the collision check before assigning mining,
 * whose movement ignores collisions with other workers. */
static int race_skirmish_opening_row(int hall_x, int y, const int fields[4])
{
    Unit worker = {.type = U_SCV, .y = y};
    for (int i = 0; i < 4; ++i) {
        int x = hall_x + RACE_OPENING_WORKER_SPACING * (i - 2);
        int patch = fields[i], nx, ny;
        worker.x = x;
        if (patch < 0 || x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H ||
            !is_traversable(x / 16, y / 16, -1) ||
            !unit_step_clear_race_fallback(&worker, x, y) ||
            !path_next_tile(x, y, m[patch].x, m[patch].y, &nx, &ny)) return 0;
    }
    return 1;
}
#endif

static void race_skirmish_init(void)
{
    static const int mdx[4] = { 56, 42, 56, 42 };
    static const int mdy[4] = { 24, 40, 8, 20 };
    int i, j, owner, worker_type, townhall;
#ifdef SC64_P7_PROJECTILES_ENABLED
    race_p7_projectile_reset();
#endif
#ifdef SC64_ZP_FULL_STORAGE
    if (race_skirmish_map > 0) {
        const Sc64SkirmishMap *map;
        race_skirmish_geometry();
        map = &sc64_skirmish_maps[race_skirmish_map - 1];
        if (map->geyser_count > MAX_RACE_GEYSERS) {
            screen = SCREEN_PAUSE;
            toast(14);
            return;
        }
        for (unsigned g = 0; g < map->geyser_count; ++g)
            if (map->geysers[g].x >= race_cols * 16 ||
                map->geysers[g].y >= race_rows * 16) {
                screen = SCREEN_PAUSE;
                toast(14);
                return;
            }
    }
#endif
    memset(u, 0, sizeof(u)); memset(b, 0, sizeof(b)); memset(m, 0, sizeof(m));
    memset(race_player, 0xff, sizeof(race_player));
    memset(race_minerals, 0, sizeof(race_minerals)); memset(race_gas, 0, sizeof(race_gas));
    race_skirmish_geometry();
    race_skirmish_reset_elimination();
    frame = 0; won = lost = 0; supply_used = 0; supply_cap = 0;
    sc64_command_delay_reset();
    death_vfx_reset();
    memset(geysers, 0, sizeof(geysers));
    /* Native Melee opens with 50 minerals; give every active player the
     * same starting bank. This is independent of mining/AI difficulty. */
    minerals = 50; gas = 0; geyser_count = 4;
    for (i = 0; i < 4; ++i) {
        int sx = (i == 0 || i == 3) ? -1 : 1;
        int sy = (i == 0 || i == 2) ? 1 : -1;
        for (j = 0; j < 4; ++j) {
            int idx = i * 4 + j;
            m[idx].x = race_base_x[i] + sx * mdx[j];
            m[idx].y = race_base_y[i] + sy * mdy[j];
            m[idx].amount = 1500;
            m[idx].style = SC64_RAW_MINERAL_FIELD_1 + j % 3;
        }
        geysers[i].x = race_base_x[i] + (sx < 0 ? 64 : -64);
        geysers[i].y = race_base_y[i] + (sy < 0 ? 56 : -56);
    }
#ifdef SC64_IMPORTED_SKIRMISH
    if(race_skirmish_map>0){
        const Sc64SkirmishMap *map=&sc64_skirmish_maps[race_skirmish_map-1];
        memset(m,0,sizeof(m));
        for(i=0;i<map->minerals_count&&i<MAX_MINERALS;i++){
            m[i].x=map->minerals[i].x;m[i].y=map->minerals[i].y;
            m[i].amount=map->minerals[i].amount;
#ifdef SC64_SKIRMISH_MINERAL_TYPES
            m[i].style=map->minerals[i].style;
#else
            m[i].style=SC64_RAW_MINERAL_FIELD_1;
#endif
        }
        memset(geysers, 0, sizeof(geysers));
        geyser_count=map->geyser_count;
        for(i=0;i<geyser_count;i++){geysers[i].x=map->geysers[i].x;geysers[i].y=map->geysers[i].y;}
    }
#endif
#ifdef SC64_SOURCE_GAS
    sc64_gas_start();
#endif
    for (i = 0; i < race_bots && i < 3; ++i)
        race_player[race_bot_owner_ids[i]] =
#ifdef SC64_IMPORTED_SKIRMISH
            limit(race_bot_races[i],0,2);
#else
            (race_human + i + 1) % 3;
#endif
    race_player[SIDE] = race_human;
    for (i = 0; i < 1 + race_bots && i < 4; ++i) {
        owner = i == 0 ? SIDE : race_bot_owner_ids[i - 1];
        int base = race_skirmish_owner_base(owner);
        if (base < 0) continue;
        if (owner != SIDE) race_minerals[owner] = 50;
        switch (race_owner_identity(owner)) {
        case R_ZERG: townhall = B_HATCHERY; worker_type = U_DRONE; break;
        case R_PROTOSS: townhall = B_NEXUS; worker_type = U_PROBE; break;
        default: townhall = B_COMMAND; worker_type = U_SCV; break;
        }
        spawn_build(owner, townhall, race_base_x[base], race_base_y[base], 0);
        if (race_owner_identity(owner) == R_ZERG)
            spawn_unit(owner, U_OVERLORD, race_base_x[base] - 24, race_base_y[base] - 18);
#ifdef SC64_IMPORTED_SKIRMISH
        int fields[4], start_at_hall = 0;
        int hall_x = race_base_x[base], row_y = race_base_y[base] + RACE_OPENING_WORKER_DEPTH;
        if (race_skirmish_map > 0) {
            race_skirmish_opening_fields(hall_x, race_base_y[base], fields);
            start_at_hall = race_skirmish_map == SC64_MAP_BLOOD_BATH && worker_type == U_SCV &&
                            race_skirmish_opening_row(hall_x, row_y, fields);
        }
#endif
        for (j = 0; j < 4; ++j) {
            int idx = base * 4 + j;
#ifdef SC64_IMPORTED_SKIRMISH
            if (race_skirmish_map > 0) idx = fields[j];
            if (idx < 0) break;
#endif
            int x = m[idx].x + 4, y = m[idx].y + 4;
#ifdef SC64_IMPORTED_SKIRMISH
            if (start_at_hall) {
                x = hall_x + RACE_OPENING_WORKER_SPACING * (j - 2);
                y = row_y;
            }
#endif
            int wi = spawn_unit(owner, worker_type, x, y);
            if (wi >= 0) {
                u[wi].order = ORDER_MINE;
                u[wi].target = idx;
                u[wi].work_timer = 0;
            }
        }
    }
    supply_cap = race_owner_supply_capacity(SIDE);
    int human_base = race_skirmish_owner_base(SIDE);
    cx = race_base_x[human_base]; cy = race_base_y[human_base]; camx = camy = 0;
    selected_building = -1; mode = MODE_NORMAL; menu_open = 0;
    enemy_timer = 0; wave = 0; invalidate_path_grid(); update_exploration();
}

static int race_skirmish_site_for(int owner, int type, int *x, int *y)
{
    int base = race_skirmish_owner_base(owner);
    static const int dx[8] = { 48,-48,0,0,48,-48,48,-48 };
    static const int dy[8] = { 0,0,48,-48,48,48,-48,-48 };
    int i;
    if (base < 0) return 0;
    for (int ring=0;ring<3;ring++) for (i = 0; i < 8; ++i) {
        int px = race_base_x[base] + dx[i]*(48+ring*32)/48;
        int py = race_base_y[base] + dy[i]*(48+ring*32)/48;
        int reserved_gas=0;
        for(int g=0;g<geyser_count;g++)if(dist2(px,py,geysers[g].x,geysers[g].y)<48*48)reserved_gas=1;
        if(!reserved_gas&&race_can_site(owner, type, px, py) && can_place(type, px, py)) { *x = px; *y = py; return 1; }
    }
    return 0;
}

#include "race_skirmish_ai.h"

/* Canonical custom-game opponents; the planner lives in race_skirmish_ai.h. */
static void race_tick_ai(void)
{
#ifdef SC64_WORKER_CARGO_KIND
    /* Resume cargo-bearing bot workers without overriding human orders. */
    if (!(frame % RACE_AI_PHASE)) {
        for (int i = 0; i < MAX_UNITS; ++i) {
            Unit *worker = &u[i];
            int target;
            if (!worker->alive || worker->owner == SIDE ||
                race_bot_index(worker->owner) < 0 || SC64_TRANSPORT_LOADED(worker) ||
                !sc64_race_is_worker(worker->type) || worker->order != ORDER_IDLE ||
                worker->carry <= 0) continue;
            if (sc64_worker_cargo_is_gas(worker)) {
                target = race_owner_refinery(worker->owner);
                if (target < 0) continue;
                worker->order = ORDER_GAS;
                worker->tx = b[target].x; worker->ty = b[target].y;
            } else {
                target = nearest_mineral(worker->x, worker->y);
                if (target < 0) continue;
                worker->order = ORDER_MINE;
                worker->tx = m[target].x; worker->ty = m[target].y;
            }
            worker->target = target;
            sc64_worker_gather_pending_set(worker, 1);
            worker->build = -1;
            worker->work_timer = worker->path_timer = worker->path_retry = 0;
        }
    }
#endif
    race_ai_tick();
}

#ifdef SC64_NATIVE_SKIRMISH_ELIMINATION
#ifdef SC64_P7_CARRIER_TRAINING_ENABLED
static int sc64_p7_carrier_child_docked(int type, unsigned flags);
static int race_p7_carrier_training_candidate_valid(const Unit *actors, int count);
static void race_p7_carrier_refund_queue(Unit *parent);
#endif

/* These actors are coupled to separately stored service records. Hold the
 * entire owner transition until the linked case is supported; do not
 * expose overlapping loaded passengers or publish half a transfer. */
static int race_skirmish_neutral_transfer_ready(const Unit *q)
{
#ifdef SC64_TRANSPORT_RUNTIME
    if (SC64_TRANSPORT_LOADED(q)) {
        int carrier = q->target;
        if (!race_transport_carrier_valid(carrier) || u[carrier].owner != q->owner ||
            !race_transport_retirement_carrier_type(&u[carrier]) ||
            q->x != u[carrier].x || q->y != u[carrier].y) return 0;
    }
#endif
    if (SC64_SCARAB_CHILD(q)) return 0;
#ifdef SC64_EGG_RUNTIME
    if (q->type == SC64_EGG_ACTOR) return 0;
#endif
#ifdef SC64_P7_CARRIER_TRAINING_ENABLED
    if (SC64_CARRIER_CHILD_SCRIPTED(q) &&
        !sc64_p7_carrier_child_docked(q->type, (unsigned)q->flags)) return 0;
#endif
#ifdef SC64_SCARAB_AUTONOMOUS_PROBE
    if (sc64_race_raw_unit(q->type) == 83) return 0;
#endif
#ifdef SC64_SHARED_NUKE_PROBE
    if (sc64_race_ordinary_ghost(q->type)) return 0;
#endif
    return 1;
}

static int race_skirmish_transfer_survivors(int owner)
{
#ifdef SC64_SHARED_TRANSPORT
    int research = sc64_sk_transport_owner_index(owner);
    int ventral = 0;
#endif
#ifdef SC64_TRANSPORT_RUNTIME
    u8 cargo[MAX_UNITS] = {0};
#endif
#ifdef SC64_BATTLECRUISER_ENERGY_EXPERIMENT
    unsigned battlecruiser_tech = sc64_battlecruiser_tech_bits;
#endif
#ifdef SC64_P7_CARRIER_TRAINING_ENABLED
    int has_carrier_group = 0;
#endif
    /* Validate every survivor and stage shared capabilities before mutating
     * any actor or sidecar. Retirement publishes only after this commit. */
    for (int i = 0; i < MAX_UNITS; ++i) {
        const Unit *q = &u[i];
        if (!q->alive || q->owner != owner) continue;
        if (!race_skirmish_neutral_transfer_ready(q)) return 0;
#ifdef SC64_P7_CARRIER_TRAINING_ENABLED
        has_carrier_group |= SC64_P7_CARRIER_PARENT_TYPE(q->type) || SC64_CARRIER_CHILD_SCRIPTED(q);
#endif
#ifdef SC64_SHARED_TRANSPORT
        if (research >= 0 && race_skirmish_transport_tech.owner[research].researched &&
            race_transport_overlord_identity(q)) ventral = 1;
#endif
#ifdef SC64_TRANSPORT_RUNTIME
        if (SC64_TRANSPORT_LOADED(q)) {
            int space = race_transport_passenger_space(q);
            if (space < 0 || cargo[q->target] + space > SC64_TRANSPORT_DROPSHIP_SPACE)
                return 0;
            cargo[q->target] += (u8)space;
        }
#endif
#ifdef SC64_BATTLECRUISER_ENERGY_EXPERIMENT
        if (sc64_race_is_battlecruiser(q->type)) {
            int key = sc64_battlecruiser_owner_key(race_mode, race_selected_mission, owner, q->raw_owner);
            if (key < 0 || (q->raw_type != -1 && q->raw_type != 12)) return 0;
            int reactor = sc64_battlecruiser_tech_has(sc64_battlecruiser_tech_bits,
                                                     (unsigned)key, SC64_BC_TECH_REACTOR);
            if (q->carry < 0 || q->carry > sc64_battlecruiser_energy_cap(reactor)) return 0;
            /* Keep saved energy legal in the preview's neutral tech slot. */
            if (reactor)
                (void)sc64_battlecruiser_tech_complete(&battlecruiser_tech, NEUTRAL, SC64_BC_TECH_REACTOR);
        }
#endif
    }
#ifdef SC64_P7_CARRIER_TRAINING_ENABLED
    /* Validate ranks and links, including children owned by other players. */
    if (has_carrier_group && !race_p7_carrier_training_candidate_valid(u, MAX_UNITS)) return 0;
#endif

#ifdef SC64_SHARED_TRANSPORT
    race_skirmish_neutral_ventral |= (u8)ventral;
#endif
#ifdef SC64_BATTLECRUISER_ENERGY_EXPERIMENT
    sc64_battlecruiser_tech_bits = (u16)battlecruiser_tech;
#endif
    for (int i = 0; i < MAX_UNITS; ++i) {
        Unit *q = &u[i];
        if (!q->alive || q->owner != owner) continue;
#ifdef SC64_P7_CARRIER_TRAINING_ENABLED
        if (SC64_P7_CARRIER_PARENT_TYPE(q->type) && q->carry)
            race_p7_carrier_refund_queue(q);
#endif
#ifdef SC64_BATTLECRUISER_YAMATO_EXPERIMENT
        /* Drop the former owner's unreleased cast. An existing projectile
         * keeps its launch owner, target and motion independently. */
        if (sc64_race_is_battlecruiser(q->type))
            sc64_bc_shot_caster_gone(sc64_bc_shots, (unsigned)i);
#endif
        q->owner = NEUTRAL;
        q->raw_owner = 11;
        q->selected = 0;
        if (!SC64_TRANSPORT_LOADED(q)) {
            q->order = ORDER_IDLE;
            q->target = -1;
        }
        if (!SC64_CARRIER_CHILD_SCRIPTED(q)) q->build = -1;
        q->tx = q->path_x = q->x;
        q->ty = q->path_y = q->y;
        q->work_timer = q->path_timer = q->path_retry = 0;
        if (sc64_race_is_worker(q->type)) {
            q->carry = 0;
#ifdef SC64_WORKER_CARGO_KIND
            sc64_worker_cargo_clear(q);
            sc64_worker_gather_pending_set(q, 0);
#endif
        }
#ifdef SC64_IMPACT_EVENTS
        race_impact_clear_target(i);
#endif
#ifdef SC64_P7_PROJECTILES_ENABLED
        race_p7_projectile_clear_references(i);
#endif
#ifdef SC64_DIRECT_ATTACK
        sc64_direct_attack_clear_references(i);
#endif
    }
#ifdef SC64_TRANSPORT_RUNTIME
    race_transport_changed();
#endif
    return 1;
}
#endif

static void race_skirmish_outcome(void)
{
    int i, human_buildings = 0, enemy_buildings = 0;
#ifdef SC64_NATIVE_SKIRMISH_ELIMINATION
    unsigned enemy_with_buildings = 0;
#endif
    if (!race_mode || won || lost) return;
    for (i = 0; i < MAX_BUILDINGS; ++i) if (b[i].alive) {
        if (b[i].owner == SIDE) ++human_buildings;
#ifdef SC64_NATIVE_SKIRMISH_ELIMINATION
        else {
            int rank = race_bot_index(b[i].owner);
            if (rank < 0) continue;
            ++enemy_buildings;
            enemy_with_buildings |= 1u << rank;
        }
#else
        else if (race_bot_index(b[i].owner) >= 0) ++enemy_buildings;
#endif
    }
#ifdef SC64_NATIVE_SKIRMISH_ELIMINATION
    if (race_skirmish_map == SC64_MAP_BLOOD_BATH && race_skirmish_start_order) {
        if (!human_buildings) {
            /* The result screen stops play even if a linked actor makes
             * transferring this entire owner impossible in the preview. */
            (void)race_skirmish_transfer_survivors(SIDE);
        } else {
            const unsigned previously_eliminated = race_skirmish_eliminated;
            unsigned occupied = 0;
            for (int rank = 0; rank < race_bots && rank < 3; ++rank) {
                const unsigned bit = 1u << rank;
                occupied |= bit;
                if (!((enemy_with_buildings | race_skirmish_eliminated) & bit) &&
                    race_skirmish_transfer_survivors(race_bot_owner_ids[rank]))
                    race_skirmish_eliminated |= (u8)bit;
            }
            /* Victory evaluates the owners published before this pass. A
             * newly retired opponent still counts for the current pass. */
            if ((previously_eliminated & occupied) != occupied) return;
        }
    }
#endif
    if (!human_buildings) { lost = 1; screen = SCREEN_RESULT; result_timer = 0; }
    else if (!enemy_buildings) { won = 1; screen = SCREEN_RESULT; result_timer = 0; }
}

#endif
