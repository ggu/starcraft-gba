#ifndef SC64_SKIRMISH_ADAPTER_H
#define SC64_SKIRMISH_ADAPTER_H

/* Adapter between the deterministic, engine-independent planner and the
 * actual fixed-pool game simulation. Include at the end of game.c, after the
 * engine's unit/building/economy helpers have been defined. */

static const int skirmish_owner_ids[3] = { ENEMY, RESCUABLE, 4 };
#ifdef SC_ORIGINAL_SKIRMISH
#define skirmish_base_x (original_skirmish_maps[original_skirmish_map].start_x)
#define skirmish_base_y (original_skirmish_maps[original_skirmish_map].start_y)
#else
static const int skirmish_base_x[4] = { 160, 864, 864, 160 };
static const int skirmish_base_y[4] = { 160, 864, 160, 864 };
#endif

static int
skirmish_base_index(int owner)
{
    if (owner == SIDE) return 0;
    if (owner == ENEMY) return 1;
    if (owner == RESCUABLE) return 2;
    if (owner == 4) return 3;
    return -1;
}

static int GBA_HOT
skirmish_bot_index(int owner)
{
    int i;
    for (i = 0; i < skirmish_bots && i < 3; ++i)
        if (skirmish_owner_ids[i] == owner) return i;
    return -1;
}

static inline unsigned char
skirmish_team_for_owner(int owner)
{
#ifdef SC_FRONTIER_FACTION
    if (frontier_cpu_team && owner != SIDE) return ENEMY;
#endif
    return (unsigned char)owner;
}

static int
owner_minerals(int owner)
{
    int bot = skirmish_bot_index(owner);
    return owner == SIDE ? minerals : bot >= 0 ? skirmish_ai[bot].minerals : 0;
}

static int
owner_gas(int owner)
{
    int bot = skirmish_bot_index(owner);
    return owner == SIDE ? gas : bot >= 0 ? skirmish_ai[bot].gas : 0;
}

#ifdef SC_ORIGINAL_SKIRMISH
/* Within one planning pulse no unit spawns, dies or changes type, and a
 * structure placed by the pulse starts under construction with an empty
 * queue. Each owner's supply capacity is therefore fixed, and its queued
 * supply changes only when owner_queue_unit() accepts a unit. */
typedef struct {
    unsigned cap_known, queued_known;
    int cap[5], queued[5];
} FrontierAiPulse;
static FrontierAiPulse *frontier_ai_pulse;
#endif

static int
owner_supply_cap(int owner)
{
    int i, cap = 0;
    if (owner == SIDE) return sc64_supply_limit(supply_cap);
    if (skirmish_bot_index(owner) < 0) return 0;
#ifdef SC_ORIGINAL_SKIRMISH
    unsigned bit = (unsigned)owner < 5 ? 1u << (unsigned)owner : 0;
    if (frontier_ai_pulse && (frontier_ai_pulse->cap_known & bit)) return frontier_ai_pulse->cap[owner];
#endif
    for (i = 0; i < MAX_BUILDINGS; ++i) {
        if (!b[i].alive || b[i].owner != owner || b[i].under_construction) continue;
        if (b[i].type == B_COMMAND) cap += 20;
        else if (b[i].type == B_DEPOT) cap += 16;
    }
#ifdef SC_ORIGINAL_SKIRMISH
    if (frontier_ai_pulse && bit) {
        frontier_ai_pulse->cap_known |= bit;
        frontier_ai_pulse->cap[owner] = sc64_supply_limit(cap);
    }
#endif
    return sc64_supply_limit(cap);
}

static void
add_owner_resources(int owner, int ore, int vespene)
{
    int bot = skirmish_bot_index(owner);
    if (owner == SIDE) {
        minerals += ore;
        gas += vespene;
    } else if (bot >= 0) {
        int value = (int)skirmish_ai[bot].minerals + ore;
        skirmish_ai[bot].minerals = value > 65535 ? 65535 : value < 0 ? 0 : value;
        value = (int)skirmish_ai[bot].gas + vespene;
        skirmish_ai[bot].gas = value > 65535 ? 65535 : value < 0 ? 0 : value;
    }
}

#ifdef SC_ORIGINAL_SKIRMISH
/* Frontier caches relations in its target grid; a few calls per update
 * do not earn this function's fast-RAM footprint. */
static int __attribute__((noinline))
#else
static int GBA_HOT
#endif
skirmish_hostile(int a, int other)
{
    int bot;
    Sc64AiTarget target;
    if (a == other || a == NEUTRAL || other == NEUTRAL) return 0;
    if ((a != SIDE && skirmish_bot_index(a) < 0) ||
        (other != SIDE && skirmish_bot_index(other) < 0)) return 0;
    bot = skirmish_bot_index(a);
    if (bot < 0) return 1; /* Human is hostile to every other live skirmish slot. */
    target.player = (unsigned char)other;
    target.team = skirmish_team_for_owner(other);
    target.alive = 1;
    target.neutral = 0;
    target.army = 0;
    target.distance = 0;
    return sc64_ai_hostile(&skirmish_ai[bot], &target);
}

#ifdef SC_ORIGINAL_SKIRMISH
/* Membership, type and positions stay fixed through the planning pulse.
 * Read mutable worker orders and building/queue records when needed. */
typedef struct {
    u8 head[5], next[MAX_UNITS];
    int army[5], x[5], y[5];
    int supply[5];  /* unit_supply() of each owner's live units */
    int workers[5], gas_workers[5];
    int free_slot;  /* find_unit_slot() */
    /* Each owner's live buildings, as skirmish_sync_ai() counts them. */
    u8 buildings[5], townhall[5], barracks[5];
    int cap[5], queued_buildings[5], queued_workers[5], queued_army[5];
    int queued_supply[5];  /* owner_reserved_supply()'s queue part */
} FrontierAiUnits;
static const FrontierAiUnits *frontier_ai_units;

static void
frontier_ai_collect_units(FrontierAiUnits *units)
{
    memset(units->head, MAX_UNITS, sizeof(units->head));
    memset(units->army, 0, sizeof(units->army));
    memset(units->x, 0, sizeof(units->x));
    memset(units->y, 0, sizeof(units->y));
    memset(units->supply, 0, sizeof(units->supply));
    memset(units->workers, 0, sizeof(units->workers));
    memset(units->gas_workers, 0, sizeof(units->gas_workers));
    units->free_slot = -1;
    for (int slot = MAX_UNITS - 1; slot >= 0; --slot) {
        const Unit *actor = &u[slot];
        unsigned owner = (unsigned)actor->owner;
        if (sc64_unit_slot_available(slot)) units->free_slot = slot;
        if (!actor->alive || owner >= 5) continue;
        units->next[slot] = units->head[owner];
        units->head[owner] = (u8)slot;
        units->supply[owner] += unit_supply(actor->type);
        if (actor->type == U_SCV) {
            ++units->workers[owner];
            if (actor->order == ORDER_GAS) ++units->gas_workers[owner];
        } else if (actor->type != U_MEDIC) {
            ++units->army[owner];
            units->x[owner] += actor->x;
            units->y[owner] += actor->y;
        }
    }
    memset(units->buildings, 0, sizeof(units->buildings));
    memset(units->townhall, 0, sizeof(units->townhall));
    memset(units->barracks, 0, sizeof(units->barracks));
    memset(units->cap, 0, sizeof(units->cap));
    memset(units->queued_buildings, 0, sizeof(units->queued_buildings));
    memset(units->queued_workers, 0, sizeof(units->queued_workers));
    memset(units->queued_army, 0, sizeof(units->queued_army));
    memset(units->queued_supply, 0, sizeof(units->queued_supply));
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        const Building *q = &b[i];
        unsigned owner = (unsigned)q->owner;
        if (!q->alive || owner >= 5) continue;
        units->buildings[owner] = 1;
        if (!q->under_construction) {
            if (q->type == B_COMMAND) {
                units->townhall[owner] = 1;
                units->cap[owner] += 20;
            } else if (q->type == B_DEPOT) units->cap[owner] += 16;
        }
        if (q->type == B_BARRACKS) {
            if (!q->under_construction) units->barracks[owner] = 1;
            else ++units->queued_buildings[owner];
        }
        for (int k = 0; k < q->queue_count; ++k) {
            int type = q->queue[(q->queue_head + k) % 5];
            if (type == U_SCV) ++units->queued_workers[owner];
            else ++units->queued_army[owner];
            units->queued_supply[owner] += unit_supply(type);
        }
    }
}

#define SKIRMISH_PLANNER_SLOTS(slot, owner) \
    for ((slot) = frontier_ai_units ? frontier_ai_units->head[(owner)] : 0; \
         (slot) < MAX_UNITS; \
         (slot) = frontier_ai_units ? frontier_ai_units->next[(slot)] : (slot) + 1)
#else
#define SKIRMISH_PLANNER_SLOTS(slot, owner) for ((slot) = 0; (slot) < MAX_UNITS; ++(slot))
#endif

static int
skirmish_owner_alive(int owner)
{
    int i;
    for (i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == owner) return 1;
    for (i = 0; i < MAX_BUILDINGS; ++i)
        if (b[i].alive && b[i].owner == owner) return 1;
    return 0;
}

static int
skirmish_unit_supply_for_owner(int owner)
{
    int i, result = 0;
#ifdef SC_ORIGINAL_SKIRMISH
    if (frontier_ai_units && (unsigned)owner < 5) return frontier_ai_units->supply[owner];
#endif
    for (i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == owner) result += unit_supply(u[i].type);
    return result;
}

static int
owner_reserved_supply(int owner)
{
    int i, j, result = skirmish_unit_supply_for_owner(owner);
#ifdef SC_ORIGINAL_SKIRMISH
    unsigned bit = (unsigned)owner < 5 ? 1u << (unsigned)owner : 0;
    if (frontier_ai_pulse && (frontier_ai_pulse->queued_known & bit))
        return result + frontier_ai_pulse->queued[owner];
    int queued = 0;
    for (i = 0; i < MAX_BUILDINGS; ++i) if (b[i].alive && b[i].owner == owner)
        for (j = 0; j < b[i].queue_count; ++j)
            queued += unit_supply(b[i].queue[(b[i].queue_head + j) % 5]);
    if (frontier_ai_pulse && bit) {
        frontier_ai_pulse->queued_known |= bit;
        frontier_ai_pulse->queued[owner] = queued;
    }
    return result + queued;
#else
    for (i = 0; i < MAX_BUILDINGS; ++i) if (b[i].alive && b[i].owner == owner)
        for (j = 0; j < b[i].queue_count; ++j)
            result += unit_supply(b[i].queue[(b[i].queue_head + j) % 5]);
    return result;
#endif
}

/* These two action wrappers only enqueue/assign work. The planner commit is
 * the one authoritative debit, and happens after the engine accepts it. */
static int
owner_queue_unit(int owner, int building, int type)
{
    int tail;
    if (skirmish_bot_index(owner) < 0 || !building_complete(building) ||
        b[building].owner != owner || b[building].queue_count >= 5 ||
#ifdef SC_ORIGINAL_SKIRMISH
        (frontier_ai_units ? frontier_ai_units->free_slot : find_unit_slot())
#else
        find_unit_slot()
#endif
        < 0) return 0;
    if (type == U_SCV) {
        if (b[building].type != B_COMMAND) return 0;
    } else if (type == U_MARINE || type == U_FIREBAT) {
        if (b[building].type != B_BARRACKS) return 0;
        if (type == U_FIREBAT && !has_building(owner, B_ACADEMY)) return 0;
    } else return 0;
    if (owner_minerals(owner) < unit_cost(type) || owner_gas(owner) < unit_gas_cost(type) ||
        !sc64_supply_allows(owner_reserved_supply(owner), unit_supply(type), owner_supply_cap(owner))) return 0;
    tail = (b[building].queue_head + b[building].queue_count) % 5;
    b[building].queue[tail] = type;
    ++b[building].queue_count;
#ifdef SC_ORIGINAL_SKIRMISH
    if (frontier_ai_pulse && (unsigned)owner < 5 && (frontier_ai_pulse->queued_known & (1u << (unsigned)owner)))
        frontier_ai_pulse->queued[owner] += unit_supply(type);
#endif
    return 1;
}

static int
owner_start_build(int owner, int worker, int type, int x, int y)
{
    int i, slot;
    if (skirmish_bot_index(owner) < 0 || worker < 0 || worker >= MAX_UNITS ||
        !u[worker].alive || u[worker].owner != owner || u[worker].type != U_SCV ||
        type != B_BARRACKS || !has_building(owner, B_DEPOT) || !can_place(type, x, y))
        return 0;
    for (i = 0; i < MAX_BUILDINGS; ++i)
        if (b[i].alive && b[i].owner == owner && b[i].type == type) return 0;
    if (owner_minerals(owner) < building_cost(type) ||
        owner_gas(owner) < building_gas_cost(type)) return 0;
    slot = find_build_slot();
    if (slot < 0) return 0;
    if (u[worker].carry > 0) {
        add_owner_resources(owner, u[worker].order == ORDER_GAS ? 0 : u[worker].carry,
                            u[worker].order == ORDER_GAS ? u[worker].carry : 0);
        u[worker].carry = 0;
    }
    slot = spawn_build(owner, type, x, y, 1);
    if (slot < 0) return 0;
    u[worker].order = ORDER_BUILD;
    u[worker].target = slot;
    u[worker].tx = x;
    u[worker].ty = y;
    u[worker].path_timer = 0;
    u[worker].path_retry = 0;
    return 1;
}

static void
owner_issue_order(int owner, int order, int x, int y)
{
    int i, tx, ty;
    if (skirmish_bot_index(owner) < 0) return;
    SKIRMISH_PLANNER_SLOTS(i, owner) {
        if (!u[i].alive || u[i].owner != owner || u[i].type == U_SCV || u[i].type == U_MEDIC)
            continue;
        tx = x;
        ty = y;
        if (u[i].order == order && u[i].tx == tx && u[i].ty == ty) continue;
        u[i].order = order;
        u[i].tx = tx;
        u[i].ty = ty;
        u[i].target = -1;
        u[i].path_timer = 0;
        u[i].path_retry = 0;
    }
}

static int
skirmish_find_worker(int owner, int x, int y)
{
    int i, best = -1, best_d = 0x7fffffff, d;
    SKIRMISH_PLANNER_SLOTS(i, owner) {
        if (!u[i].alive || u[i].owner != owner || u[i].type != U_SCV) continue;
        if (u[i].order == ORDER_BUILD) continue;
        d = dist2(x, y, u[i].x, u[i].y);
        if (d < best_d) { best = i; best_d = d; }
    }
    return best;
}

static int
skirmish_barracks_site(int owner, int *x, int *y)
{
    int base = skirmish_base_index(owner);
    static const int dx[6] = {-48, 48, 0, 0, -48, 48};
    static const int dy[6] = {0, 0, -48, 48, -48, -48};
    int i;
    if (base < 0) return 0;
    for (i = 0; i < 6; ++i) {
        int px = skirmish_base_x[base] + dx[i];
        int py = skirmish_base_y[base] + dy[i];
        if (can_place(B_BARRACKS, px, py)) { *x = px; *y = py; return 1; }
    }
    return 0;
}

static int
skirmish_find_target_point(int owner, int *x, int *y)
{
    int i, best = 0x7fffffff, d, sx, sy, found = 0;
    int base = skirmish_base_index(owner);
    int cc = owner_command_center(owner);
    if (base < 0) return 0;
    /* The completed command center is an owned building at the origin
     * of the search, so no other actor can improve its distance. */
    if (cc >= 0) {
        *x = b[cc].x;
        *y = b[cc].y;
        return 1;
    }
    sx = skirmish_base_x[base];
    sy = skirmish_base_y[base];
    SKIRMISH_PLANNER_SLOTS(i, owner) if (u[i].alive && u[i].owner == owner) {
        d = dist2(sx, sy, u[i].x, u[i].y);
        if (d < best) { best = d; *x = u[i].x; *y = u[i].y; found = 1; }
    }
    for (i = 0; i < MAX_BUILDINGS; ++i) if (b[i].alive && b[i].owner == owner) {
        d = dist2(sx, sy, b[i].x, b[i].y);
        if (d < best) { best = d; *x = b[i].x; *y = b[i].y; found = 1; }
    }
    return found;
}

#ifdef SC_ORIGINAL_SKIRMISH
/* Orders and queues cannot move actors during a planning pulse. An accepted
 * construction is the only new target and invalidates that owner's entry. */
typedef struct {
    int x[5], y[5];
    unsigned known, found;
} FrontierAiTargetPoints;
static FrontierAiTargetPoints *frontier_ai_target_points;
#endif

static int
skirmish_target_point(int owner, int *x, int *y)
{
#ifdef SC_ORIGINAL_SKIRMISH
    if (frontier_ai_target_points && (unsigned)owner < 5) {
        unsigned bit = 1u << (unsigned)owner;
        if (!(frontier_ai_target_points->known & bit)) {
            frontier_ai_target_points->known |= bit;
            frontier_ai_target_points->found &= ~bit;
            if (skirmish_find_target_point(owner, &frontier_ai_target_points->x[owner],
                                          &frontier_ai_target_points->y[owner]))
                frontier_ai_target_points->found |= bit;
        }
        if (!(frontier_ai_target_points->found & bit)) return 0;
        *x = frontier_ai_target_points->x[owner];
        *y = frontier_ai_target_points->y[owner];
        return 1;
    }
#endif
    return skirmish_find_target_point(owner, x, y);
}

static void
skirmish_sync_ai(int index)
{
    Sc64AiState *ai = &skirmish_ai[index];
    int owner = skirmish_owner_ids[index], i, q, army = 0, workers = 0;
    int queued_workers = 0, queued_army = 0, gas_workers = 0;
    int used = 0, cap = 0;
    ai->active = 0;
    ai->has_townhall = 0;
    ai->barracks = 0;
    ai->queued_buildings = 0;
#ifdef SC_ORIGINAL_SKIRMISH
    /* Within the pulse an owner's units and buildings change only through
     * its own intents (frontier_ai_collect_units()), which run after its
     * sync, and no worker joins or leaves gas, so the counts of the pulse's
     * start are this owner's counts now. */
    if (frontier_ai_units && (unsigned)owner < 5) {
        const FrontierAiUnits *units = frontier_ai_units;
        ai->active = units->head[owner] < MAX_UNITS || units->buildings[owner];
        used = units->supply[owner];
        workers = units->workers[owner];
        gas_workers = units->gas_workers[owner];
        army = units->army[owner];
        ai->has_townhall = units->townhall[owner];
        cap = units->cap[owner];
        ai->barracks = units->barracks[owner];
        ai->queued_buildings = (unsigned short)units->queued_buildings[owner];
        queued_workers = units->queued_workers[owner];
        queued_army = units->queued_army[owner];
        goto counted;
    }
#endif
    SKIRMISH_PLANNER_SLOTS(i, owner) if (u[i].alive && u[i].owner == owner) {
        ai->active = 1;
        used += unit_supply(u[i].type);
        if (u[i].type == U_SCV) {
            ++workers;
            if (u[i].order == ORDER_GAS) ++gas_workers;
        } else if (u[i].type != U_MEDIC) ++army;
    }
    for (i = 0; i < MAX_BUILDINGS; ++i) if (b[i].alive && b[i].owner == owner) {
        ai->active = 1;
        if (!b[i].under_construction) {
            if (b[i].type == B_COMMAND) {
                ai->has_townhall = 1;
                cap += 20;
            } else if (b[i].type == B_DEPOT) cap += 16;
        }
        if (b[i].type == B_BARRACKS) {
            if (!b[i].under_construction) ai->barracks = 1;
            else ++ai->queued_buildings;
        }
        for (q = 0; q < b[i].queue_count; ++q) {
            int type = b[i].queue[(b[i].queue_head + q) % 5];
            if (type == U_SCV) ++queued_workers;
            else ++queued_army;
        }
    }
#ifdef SC_ORIGINAL_SKIRMISH
counted:
#endif
    ai->workers = workers;
    ai->army = army;
    ai->supply_used = used;
    ai->supply_cap = sc64_supply_limit(cap);
    ai->queued_workers = queued_workers;
    ai->queued_army = queued_army;
    ai->workers_mining = workers - gas_workers;
    ai->workers_gas = gas_workers;
#ifdef SC_FRONTIER_FACTION
    const FrontierFactionProfile *faction = frontier_owner_profile(owner);
    ai->desired_workers = faction->desired_workers;
    ai->desired_gas_workers = 0;
    ai->attack_threshold = faction->attack_threshold;
#else
    ai->desired_workers = 8;
    ai->desired_gas_workers = 0;
    ai->attack_threshold = 8;
#endif
}

static void
skirmish_make_world(int index, Sc64AiWorld *world)
{
    int i, owner, self = skirmish_owner_ids[index];
    int sx = 0, sy = 0, army_count = 0, cc;
#ifdef SC_ORIGINAL_SKIRMISH
    if (frontier_ai_units) {
        sx = frontier_ai_units->x[self];
        sy = frontier_ai_units->y[self];
        army_count = frontier_ai_units->army[self];
    } else
#endif
    for (i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == self && u[i].type != U_SCV && u[i].type != U_MEDIC) {
            sx += u[i].x;
            sy += u[i].y;
            ++army_count;
        }
    if (army_count) {
        sx /= army_count;
        sy /= army_count;
    } else {
        cc = owner_command_center(self);
        if (cc >= 0) { sx = b[cc].x; sy = b[cc].y; }
        else {
            int base = skirmish_base_index(self);
            if (base < 0) base = 0;
            sx = skirmish_base_x[base];
            sy = skirmish_base_y[base];
        }
    }
    world->count = 0;
    for (i = 0; i <= 4; ++i) {
        int x = 0, y = 0, army = 0, j;
        if (i != SIDE && i != ENEMY && i != RESCUABLE && i != 4) continue;
        owner = i;
        if (!skirmish_hostile(skirmish_owner_ids[index], owner) ||
            !skirmish_target_point(owner, &x, &y))
            continue;
#ifdef SC_ORIGINAL_SKIRMISH
        if (frontier_ai_units) army = frontier_ai_units->army[owner];
        else
#endif
        for (j = 0; j < MAX_UNITS; ++j)
            if (u[j].alive && u[j].owner == owner && u[j].type != U_SCV && u[j].type != U_MEDIC) ++army;
        world->targets[world->count].player = (unsigned char)owner;
        world->targets[world->count].team = skirmish_team_for_owner(owner);
        world->targets[world->count].alive = 1;
        world->targets[world->count].neutral = 0;
        world->targets[world->count].army = (unsigned short)army;
        world->targets[world->count].distance = (unsigned short)(FAST_ABS(x - sx) / 16 + FAST_ABS(y - sy) / 16);
        ++world->count;
    }
}

static void
skirmish_execute_intent(int index, const Sc64AiIntent *intent)
{
    Sc64AiState *ai = &skirmish_ai[index];
    int owner = skirmish_owner_ids[index];
    if (intent->kind == SC64_AI_INTENT_MINE) {
        int accepted = 1, i, seen_gas = 0;
        if ((int)intent->amount + intent->workers_gas != ai->workers) return;
        SKIRMISH_PLANNER_SLOTS(i, owner) if (u[i].alive && u[i].owner == owner && u[i].type == U_SCV) {
            if (seen_gas < intent->workers_gas) {
                int refinery = -1, j;
                for (j = 0; j < MAX_BUILDINGS; ++j)
                    if (building_complete(j) && b[j].owner == owner && b[j].type == B_REFINERY) { refinery = j; break; }
                if (refinery >= 0) { u[i].order = ORDER_GAS; u[i].target = refinery; ++seen_gas; }
                else accepted = 0;
            } else if (u[i].order == ORDER_GAS) {
                u[i].order = ORDER_IDLE;
                u[i].target = -1;
            }
        }
        if (accepted) sc64_ai_commit(ai, intent);
    } else if (intent->kind == SC64_AI_INTENT_BUILD && intent->type == SC64_AI_BUILD_BARRACKS) {
        int x, y, worker;
        if (!skirmish_barracks_site(owner, &x, &y)) return;
        worker = skirmish_find_worker(owner, x, y);
        if (worker >= 0 && owner_start_build(owner, worker, B_BARRACKS, x, y)) {
#ifdef SC_ORIGINAL_SKIRMISH
            if (frontier_ai_target_points)
                frontier_ai_target_points->known &= ~(1u << (unsigned)owner);
#endif
            sc64_ai_commit(ai, intent);
        }
    } else if (intent->kind == SC64_AI_INTENT_TRAIN) {
        int building = owner_command_center(owner), type = U_SCV;
        if (intent->type == SC64_AI_TRAIN_SOLDIER || intent->type == SC64_AI_TRAIN_HEAVY) {
            building = -1;
            type = intent->type == SC64_AI_TRAIN_HEAVY ? U_FIREBAT : U_MARINE;
            for (int i = 0; i < MAX_BUILDINGS; ++i)
                if (building_complete(i) && b[i].owner == owner && b[i].type == B_BARRACKS) { building = i; break; }
        }
        if (building >= 0 && owner_queue_unit(owner, building, type))
            sc64_ai_commit(ai, intent);
    } else if (intent->kind == SC64_AI_INTENT_ATTACK) {
        int x, y;
        if (skirmish_target_point(intent->target_player, &x, &y))
            owner_issue_order(owner, ORDER_ATTACK_MOVE, x, y);
    }
}

static void
skirmish_init(void)
{
    static const int mineral_dx[4] = {56, 42, 56, 42};
    static const int mineral_dy[4] = {24, 40, 8, 20};
    int i, j, owner;
    memset(skirmish_ai, 0, sizeof(skirmish_ai));
    skirmish_bots = skirmish_bots < 1 ? 1 : skirmish_bots > 3 ? 3 : skirmish_bots;
    geyser_count = 4;
#ifdef SC_ORIGINAL_SKIRMISH
    for (int seat = 0; seat < 4; seat++) {
        int x = skirmish_base_x[seat];
        geysers[seat].x = x + (x < WORLD_W / 2 ? 64 : -64);
        geysers[seat].y = skirmish_base_y[seat];
    }
#else
    geysers[0].x = 224; geysers[0].y = 160;
    geysers[1].x = 800; geysers[1].y = 864;
    geysers[2].x = 864; geysers[2].y = 224;
    geysers[3].x = 160; geysers[3].y = 800;
#endif
    for (i = 0; i < MAX_MINERALS; ++i) {
        int base = i / 4, patch = i % 4;
        int sx = base % 2 == 0 ? -1 : 1;
        int sy = base == 0 || base == 2 ? 1 : -1;
        m[i].x = skirmish_base_x[base] + sx * mineral_dx[patch];
        m[i].y = skirmish_base_y[base] + sy * mineral_dy[patch];
        m[i].amount = 1200;
#ifdef SC64_IMPORTED_MISSION
        m[i].style = SC64_RAW_MINERAL_FIELD_1 + patch % 3;
#endif
    }
#ifdef SC64_IMPORTED_MISSION
    skirmish_ground_tile = 0;
    for (i = 0; i < MAP_CELLS; ++i)
        if (!(sc64_terrain_blocked[i] & 1)) {
            skirmish_ground_tile = sc64_terrain_tile_ids[i];
            break;
        }
#endif
    minerals = 200;
    gas = 0;
    supply_used = 0;
    supply_cap = 36;
    won = lost = 0;
    screen = SCREEN_PLAY;
    selected_building = -1;
    cx = skirmish_base_x[0]; cy = skirmish_base_y[0];
    camx = camy = 0;
    for (i = 0; i < 1 + skirmish_bots; ++i) {
        owner = i == 0 ? SIDE : i == 1 ? ENEMY : i == 2 ? RESCUABLE : 4;
        spawn_build(owner, B_COMMAND, skirmish_base_x[i], skirmish_base_y[i], 0);
        spawn_build(owner, B_DEPOT, skirmish_base_x[i] + (i % 2 ? -48 : 48), skirmish_base_y[i], 0);
        if (owner == SIDE) supply_cap = 36;
        for (j = 0; j < 4; ++j) {
            int x = skirmish_base_x[i] + (i % 2 == 0 ? -1 : 1) * mineral_dx[j];
            int y = skirmish_base_y[i] + (i == 0 || i == 2 ? 1 : -1) * mineral_dy[j];
            /* Mineral records are installed above; each worker begins nearby. */
            int slot = spawn_unit(owner, U_SCV, x + 10, y + 10);
#ifdef SC_ORIGINAL_SKIRMISH
            if (slot >= 0) {
                u[slot].order = ORDER_MINE;
                u[slot].target = i * 4 + j;
            }
#else
            (void)slot;
#endif
        }
    }
    for (i = 0; i < skirmish_bots; ++i) {
        owner = skirmish_owner_ids[i];
        sc64_ai_init(&skirmish_ai[i], (unsigned char)owner, skirmish_team_for_owner(owner),
                     200, 0, 4, 36);
#ifdef SC_FRONTIER_FACTION
        const FrontierFactionProfile *faction = frontier_owner_profile(owner);
        skirmish_ai[i].desired_workers = faction->desired_workers;
        skirmish_ai[i].attack_threshold = faction->attack_threshold;
#else
        skirmish_ai[i].desired_workers = 8;
        skirmish_ai[i].attack_threshold = 8;
#endif
    }
    frame = 0;
#ifdef SC64_IMPORTED_MISSION
    sc64_command_delay_reset();
#endif
    death_vfx_reset();
    enemy_timer = 0;
    wave = 0;
    invalidate_path_grid();
    update_exploration();
}

#ifdef SC_ORIGINAL_SKIRMISH
/* The live, in-world patches within the search radius of a depot, in
 * patch order. */
static int
skirmish_home_patches(int depot, u8 *patches)
{
    _Static_assert(MAX_MINERALS <= 256, "patch numbers fit a byte");
    int count = 0;
    for (int patch = 0; patch < MAX_MINERALS; ++patch) {
        int x = m[patch].x, y = m[patch].y;
        if (m[patch].amount <= 0 || x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H ||
            dist2(b[depot].x, b[depot].y, x, y) >
                SC64_MINERAL_SEARCH_RADIUS * SC64_MINERAL_SEARCH_RADIUS) continue;
        patches[count++] = (u8)patch;
    }
    return count;
}

/* The nearest of those patches with a route from the worker; the lowest
 * patch on ties. */
static int
skirmish_find_home_patch(const Unit *worker, const u8 *patches, int count)
{
    int best = -1, best_distance = 0x7fffffff;
    for (int k = 0; k < count; ++k) {
        int patch = patches[k], x = m[patch].x, y = m[patch].y;
        int distance = dist2(worker->x, worker->y, x, y), next_x, next_y;
        if (distance >= best_distance ||
            !path_next_tile(worker->x, worker->y, x, y, &next_x, &next_y)) continue;
        best = patch;
        best_distance = distance;
    }
    return best;
}

/* The patch filter does not depend on the worker, and within the pulse no
 * mineral or depot changes (assigning a worker writes only the worker),
 * so the first idle worker's filter serves the rest. */
static void
skirmish_recover_idle_miners(int owner)
{
    int depot = owner_command_center(owner);
    if (depot < 0) return;
    u8 patches[MAX_MINERALS];
    int count = -1, slot;
    SKIRMISH_PLANNER_SLOTS(slot, owner) {
        Unit *worker = &u[slot];
        if (!worker->alive || worker->owner != owner || worker->type != U_SCV ||
            worker->order != ORDER_IDLE) continue;
        if (count < 0) count = skirmish_home_patches(depot, patches);
        int patch = skirmish_find_home_patch(worker, patches, count);
        if (patch < 0) continue;
        worker->order = ORDER_MINE;
        worker->target = patch;
        worker->path_timer = worker->path_retry = 0;
        worker->work_timer = 0;
    }
}
#endif

static void
skirmish_update(void)
{
    int i;
    if (frame % 60) return;
#ifdef SC_ORIGINAL_SKIRMISH
    FrontierAiUnits units;
    frontier_ai_collect_units(&units);
    frontier_ai_units = &units;
    FrontierAiTargetPoints points;
    points.known = points.found = 0;
    frontier_ai_target_points = &points;
    /* The collection's building pass gives each owner's supply capacity
     * and queued supply as owner_supply_cap() and owner_reserved_supply()
     * would count them; both stay fixed through the pulse apart from the
     * queue additions owner_queue_unit() records. */
    FrontierAiPulse pulse;
    pulse.cap_known = pulse.queued_known = 0x1fu;
    for (i = 0; i < 5; ++i) {
        pulse.cap[i] = sc64_supply_limit(units.cap[i]);
        pulse.queued[i] = units.queued_supply[i];
    }
    frontier_ai_pulse = &pulse;
#endif
    for (i = 0; i < skirmish_bots; ++i) {
        Sc64AiWorld world;
        Sc64AiIntent intents[SC64_AI_MAX_INTENTS];
        unsigned char count, j;
#ifdef SC_ORIGINAL_SKIRMISH
        skirmish_recover_idle_miners(skirmish_owner_ids[i]);
#endif
        skirmish_sync_ai(i);
        if (!skirmish_ai[i].active) continue;
        /* The planner only consults targets once its army meets the
         * attack threshold, including units that are still in production. */
        if (skirmish_ai[i].army + skirmish_ai[i].queued_army >= skirmish_ai[i].attack_threshold)
            skirmish_make_world(i, &world);
        else
            world.count = 0;
#ifdef SC_ORIGINAL_SKIRMISH
        /* The authored starts are NW (human), SE, NE, SW. If all four
         * sides remain, prefer the next clockwise corner on exact ties. */
        static const unsigned char clockwise_rival[3] = {4, ENEMY, SIDE};
        int preferred = world.count == 3 ? clockwise_rival[i] : -1;
        count = sc64_ai_plan_prefer_target(&skirmish_ai[i], &world, intents, preferred);
#else
        count = sc64_ai_plan(&skirmish_ai[i], &world, intents);
#endif
        for (j = 0; j < count; ++j) skirmish_execute_intent(i, &intents[j]);
    }
#ifdef SC_ORIGINAL_SKIRMISH
    frontier_ai_target_points = 0;
    frontier_ai_units = 0;
    frontier_ai_pulse = 0;
#endif
}

static void
skirmish_outcome(void)
{
    int owner, found_enemy = 0;
    if (!skirmish_owner_alive(SIDE)) { lost = 1; return; }
    for (owner = 0; owner <= 4; ++owner)
        if (skirmish_hostile(SIDE, owner) && skirmish_owner_alive(owner)) found_enemy = 1;
    if (!found_enemy) won = 1;
}

#undef SKIRMISH_PLANNER_SLOTS

#endif /* SC64_SKIRMISH_ADAPTER_H */
