/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Parity demonstration runner: launches a mission or a skirmish through the
 * ordinary menus, injects a short scripted scenario through
 * tests/sc64_parity_inject.h and, when built with SC64_PARITY_TRACE, writes a
 * trace with tests/sc64_parity_trace.h. tools/sc64_parity_selfgate.py runs it
 * for the four harness self-gates.
 *
 *   sc64_parity_run --scenario t1|skirmish [--steps N] [--trace PATH]
 *                   [--no-render] [--no-chain] [--no-route-checks] [--profile NAME]
 *   sc64_parity_run --scenario move --unit X,Y [--unit X,Y ...] --target X,Y --at STEP ...
 *   sc64_parity_run --scenario income ...
 *   sc64_parity_run --scenario lab-t1|lab-bb --subject X,Y|--subject-raw ID
 *                   --cmd STEP,KIND,X,Y [--cmd ...] ...
 *   sc64_parity_run --scenario lab-mission --mission ID --subject ... --cmd ...
 *   sc64_parity_run --scenario match --human t|z|p --bot t|z|p [--bot ...] [--seed MS]
 *                   [--frame-offset K] ...
 *
 * move and income are the N64 parity scenarios (tools/sc64_parity.py passes
 * their parameters from a golden file). move launches T1 and gives the
 * human Marines standing exactly at the --unit points one group move order
 * to --target at step --at. income launches Blood Bath, human Zerg against
 * one Terran computer, and gives no command: the skirmish starts the human's
 * Drones mining, as the cartridge does. match launches Blood Bath Free for
 * All with the human race and one to three computer seats in seat order,
 * sets the host launch clock to --seed first (native Blood Bath draws the
 * start corners from the milliseconds since power-on, as the cartridge does
 * from 0x800EFF20), and gives no command until the match ends; its report
 * adds each owner's race and start, and the supply a queued unit reserves.
 * --frame-offset K (0-4) advances the engine's frame counter by K right after
 * the launch (whose release update takes step 1): the same seed and corners
 * with every task phased on that counter (the 5:4 source cadence among them)
 * K frames out of phase from step 2 on. The step count, and so the
 * source-frame clock, is unchanged. tools/sc64_parity.py runs each skirmish scenario at a few fixed
 * offsets to measure the GBA's own one-frame noise.
 *
 * lab-t1 (T1), lab-bb (Blood Bath, human Zerg against one Terran computer)
 * and lab-mission (catalog mission ID, single-race campaign products) are
 * the unit-class labs: one human subject, joined by its exact
 * position (--subject) or as the only human unit of a cartridge unit id
 * (--subject-raw), gets each --cmd order before step STEP. KIND is 0 move,
 * 1 attack-move (what the cartridge makes of B at a fogged point) or 2 stop,
 * plus 16 when X,Y is an offset from the subject's starting point.
 *
 *   sc64_parity_run --scenario census --mission ID|skirmish --trace PATH [--steps N]
 *                   [--profile NAME]
 *
 * census launches one catalog mission (ID 0-29, as campaign_catalog.h numbers
 * them) or the Blood Bath skirmish lobby through the ordinary menus and writes
 * a trace holding exactly one record set: the world the launch produced,
 * before the first update a player could give input to (tools/
 * sc64_parity_content.py compares it with the ROM CHK's placements). A
 * mission's census is taken on the START update itself, so its S line reads
 * step 0; the skirmish census follows the lobby's launch press and its
 * release, and its S line gives the steps those took. With --steps N the
 * census then runs up to N more steps with no input (a modal text box stops
 * it early), recorded as ordinary deltas, so start-of-game triggers such as
 * SetResources show in the last bank rows. "G index x y" lines, one per
 * geyser, follow the launch record set.
 *
 * It prints one JSON line: steps taken, host updates, the world hash and the
 * per-step world-hash chain, the route-purity checks made and the setup
 * failures (any failure exits 3). A step is an update in which the simulation
 * advanced: a text box or a menu takes none. Host only.
 */
#if defined(__linux__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L /* clock_gettime under -std=c11 on glibc */
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef SC64_PARITY_TRACE
static void sc64_pt_hit(int target, int damage, int source_type, int source_owner);
static void sc64_pt_sound(int kind, int raw, int slot, int x, int y);
static int sc64_pt_text_box(unsigned trigger, unsigned action, unsigned long string_id, int opened);
#define SC64_TEST_HIT_OBSERVER(t, d, st, so) sc64_pt_hit((t), (d), (st), (so))
/* What a hit applied: a guard declared after the observer snapshots the target, and its
 * cleanup runs on every return from the damage path, invincible and burrowed targets included. */
typedef struct { int target, source_type, source_owner, hp, shield, alive; } Sc64PtApplied;
static Sc64PtApplied sc64_pt_applied_begin(int target, int source_type, int source_owner);
static void sc64_pt_applied_done(Sc64PtApplied *hit);
#define SC64_TEST_HIT_APPLIED(t, st, so) \
    Sc64PtApplied sc64_pt_applied_guard __attribute__((cleanup(sc64_pt_applied_done))) = \
        sc64_pt_applied_begin((t), (st), (so))
#define GAME_AUDIO_REQUEST(kind, raw, slot, x, y) sc64_pt_sound((kind), (raw), (slot), (x), (y))
#define SC64_TEXT_BOX_POSTED(row, pushed) \
    sc64_pt_text_box((row)->trigger, (row)->action, (row)->string_id, (pushed))
#endif

/* Worker deliveries per owner: the cartridge's cumulative gathered arrays
 * (0x800B1D44 + 0x90 and + 0x60) have no engine counterpart, so the match
 * scenario counts them here and writes them to its --gather file. */
static long pr_gathered[5][2];
static int pr_gather_changed;
static void pr_gather(int owner, int ore, int vespene)
{
    if (owner < 0 || owner >= 5 || (ore <= 0 && vespene <= 0)) return;
    pr_gathered[owner][0] += ore > 0 ? ore : 0;
    pr_gathered[owner][1] += vespene > 0 ? vespene : 0;
    pr_gather_changed = 1;
}
#define SC64_TEST_GATHER_OBSERVER(owner, ore, vespene) pr_gather((owner), (ore), (vespene))

#include "../starcraft/game.c"
#define ROUTE_PURE_DISABLE 1
#include "sc64_route_purity.h"
#include "sc64_parity_inject.h"
#ifdef SC64_PARITY_TRACE
#include "sc64_parity_trace.h"
#endif

#ifndef SC64_RACES
#error "the parity runner scenarios need a race profile"
#endif

/* ---- World hash ------------------------------------------------------- */

static uint64_t pr_mix(uint64_t h, const void *ptr, size_t n)
{
    const unsigned char *p = (const unsigned char *)ptr;
    while (n--) { h ^= *p++; h *= 1099511628211ull; }
    return h;
}
#define PR_FIELD(v) do { long long x_ = (long long)(v); h = pr_mix(h, &x_, sizeof(x_)); } while (0)

/* Route state as route_purity_hash() covers it, but comparable across
 * processes: route statics hold pointers into route state (the field table,
 * the spare point plane, facility frontiers, and the pointer FIFO the linear
 * flood keeps in bfs_queue), and their values change with each process load.
 * Every 8-byte-aligned word that points into a route region is hashed as that
 * region's index and the offset instead. No other value can fall in that
 * address range by accident on a 64-bit host. */
static int pr_route_pointer(uint64_t value, long long where[2])
{
    for (size_t r = 0; r < ROUTE_PURE_REGION_COUNT; ++r) {
        uintptr_t a = (uintptr_t)route_pure_regions[r].addr;
        if (value >= a && value <= a + route_pure_regions[r].size) {
            where[0] = (long long)r;
            where[1] = (long long)(value - a);
            return 1;
        }
    }
    return 0;
}

static uint64_t pr_route_hash(void)
{
    uint64_t h = 1469598103934665603ull;
    _Static_assert(sizeof(void *) == sizeof(uint64_t), "the route hash scans 64-bit pointers");
    for (size_t r = 0; r < ROUTE_PURE_REGION_COUNT; ++r) {
        const unsigned char *p = (const unsigned char *)route_pure_regions[r].addr;
        size_t n = route_pure_regions[r].size, i = 0;
        while (i < n) {
            uint64_t word;
            long long where[2];
            if (((uintptr_t)(p + i) & 7u) == 0 && i + 8 <= n) {
                memcpy(&word, p + i, 8);
                if (pr_route_pointer(word, where)) h = pr_mix(h, where, sizeof(where));
                else h = pr_mix(h, &word, 8);
                i += 8;
            } else {
                h = pr_mix(h, p + i, 1);
                ++i;
            }
        }
    }
    return h;
}

/* Simulation state only, by named field so struct padding never counts.
 * Route state is included: residency changes game results. Presentation state
 * (facing, walk bits, the death pool, audio snapshot) is not. */
static uint64_t pr_world_hash(void)
{
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < MAX_UNITS; ++i) {
        const Unit *q = &u[i];
        PR_FIELD(q->alive); PR_FIELD(q->x); PR_FIELD(q->y); PR_FIELD(q->hp); PR_FIELD(q->maxhp);
        PR_FIELD(q->owner); PR_FIELD(q->type); PR_FIELD(q->selected); PR_FIELD(q->cd); PR_FIELD(q->order);
        PR_FIELD(q->tx); PR_FIELD(q->ty); PR_FIELD(q->carry); PR_FIELD(q->build); PR_FIELD(q->work_timer);
        PR_FIELD(q->armor); PR_FIELD(q->weapon); PR_FIELD(q->target); PR_FIELD(q->path_timer);
        PR_FIELD(q->path_retry); PR_FIELD(q->path_x); PR_FIELD(q->path_y);
        PR_FIELD(q->shield); PR_FIELD(q->raw_type); PR_FIELD(q->raw_owner); PR_FIELD(q->flags);
        PR_FIELD(q->shield_remainder);
    }
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        const Building *q = &b[i];
        PR_FIELD(q->alive); PR_FIELD(q->x); PR_FIELD(q->y); PR_FIELD(q->hp); PR_FIELD(q->maxhp);
        PR_FIELD(q->owner); PR_FIELD(q->type);
        for (int k = 0; k < 5; ++k) PR_FIELD(q->queue[k]);
        PR_FIELD(q->queue_head); PR_FIELD(q->queue_count); PR_FIELD(q->queue_progress);
        PR_FIELD(q->build_progress); PR_FIELD(q->under_construction); PR_FIELD(q->level);
        PR_FIELD(q->shield); PR_FIELD(q->raw_type); PR_FIELD(q->raw_owner); PR_FIELD(q->flags);
        PR_FIELD(q->larva); PR_FIELD(q->larva_timer); PR_FIELD(q->shield_remainder);
    }
    for (int i = 0; i < MAX_MINERALS; ++i) { PR_FIELD(m[i].x); PR_FIELD(m[i].y); PR_FIELD(m[i].amount); }
#ifdef SC64_IMPACT_EVENTS
    /* Delayed impacts: live rows only, in queue order, so a projectile whose
     * target or timer differs shows up before it lands. (RACE_IMPACT_CAPACITY
     * is an enum constant, so it cannot guard this.) */
    PR_FIELD(race_impact_count); PR_FIELD(race_impact_deferred);
    for (int i = 0; i < race_impact_count && i < RACE_IMPACT_CAPACITY; ++i)
        h = pr_mix(h, &race_impact_rows[i], sizeof(race_impact_rows[i]));
#endif
#if defined(SC64_BACKWATER) || defined(SC64_UNIFIED)
    h = pr_mix(h, invincible_units, sizeof(invincible_units));
    h = pr_mix(h, invincible_buildings, sizeof(invincible_buildings));
    PR_FIELD(backwater.executed); PR_FIELD(backwater.switches);
    for (int i = 0; i < 15; ++i) { PR_FIELD(backwater.timer[i]); PR_FIELD(backwater.phase[i]); }
    PR_FIELD(backwater.outcome); PR_FIELD(backwater.objective);
    PR_FIELD(backwater.spawn_trigger); PR_FIELD(backwater.spawn_remaining);
#endif
    h = pr_mix(h, visible, sizeof(visible));
    h = pr_mix(h, explored, sizeof(explored));
    for (int o = 0; o < 5; ++o) { PR_FIELD(race_player[o]); PR_FIELD(race_minerals[o]); PR_FIELD(race_gas[o]); }
    PR_FIELD(weapons_level); PR_FIELD(armor_level);
    PR_FIELD(weapons_research); PR_FIELD(armor_research);
    PR_FIELD(minerals); PR_FIELD(gas); PR_FIELD(supply_used); PR_FIELD(supply_cap);
    PR_FIELD(frame); PR_FIELD(screen); PR_FIELD(won); PR_FIELD(lost); PR_FIELD(seed);
    PR_FIELD(selected_building);
    PR_FIELD(race_campaign.elapsed_frames); PR_FIELD(race_campaign.objective_flags);
    PR_FIELD(race_campaign.phase); PR_FIELD(race_campaign.mission);
    PR_FIELD(race_campaign.objective_stage); PR_FIELD(race_campaign.rescue_unit);
    PR_FIELD(race_campaign.chrysalis_unit); PR_FIELD(race_campaign.carrier_unit);
    PR_FIELD(race_campaign.enemy_units_sent); PR_FIELD(race_campaign.enemy_wave);
    PR_FIELD(race_selected_mission); PR_FIELD(race_mode);
    PR_FIELD(pr_route_hash());
    return h;
}

/* A regression run in every gate process: both world and immediate chain
 * must change for either invincibility array, and restoring the bit restores
 * the hash. The test runs after launch, before any scripted command. */
static int pr_hash_selftest(void)
{
#if defined(SC64_BACKWATER) || defined(SC64_UNIFIED)
    uint64_t before = pr_world_hash(), old_chain = pr_mix(1469598103934665603ull, &before, sizeof(before));
    u8 *flags[] = { &invincible_units[0], &invincible_buildings[0] };
    for (unsigned i = 0; i < sizeof(flags) / sizeof(flags[0]); ++i) {
        *flags[i] ^= 1;
        uint64_t changed = pr_world_hash();
        uint64_t chain = pr_mix(1469598103934665603ull, &changed, sizeof(changed));
        *flags[i] ^= 1;
        if (changed == before || chain == old_chain || pr_world_hash() != before) return 0;
    }
#endif
    return 1;
}

/* ---- Runner state ----------------------------------------------------- */

/* pr_checks_on: route-purity hashing around every update and dispatch. The
 * gates always run with it; --no-route-checks is for throughput only, since
 * the hashing (byte-wise over every route region) costs more than a step. */
static int pr_render = 1, pr_chain_on = 1, pr_checks_on = 1;
static FILE *pr_gather_out;
static int pr_gather_errors;
static unsigned long pr_host_ticks, pr_steps;
static u16 pr_prev_held;
static uint64_t pr_chain = 1469598103934665603ull, pr_route_after;
static int pr_route_valid;
static unsigned long pr_route_checks;
#ifdef SC64_PARITY_TRACE
static FILE *pr_trace;
#endif

static void pr_route_check(const char *where)
{
    if (!pr_route_valid || !pr_checks_on) return;
    ++pr_route_checks;
    if (route_purity_hash() != pr_route_after) {
        fprintf(stderr, "parity runner: route state changed %s (host tick %lu)\n", where, pr_host_ticks);
        abort();
    }
}

/* One game_update() as common/main.c runs it, then one draw. */
static void pr_update(u16 held)
{
    int gate_open = 1, playing = screen == SCREEN_PLAY, frame_before = (int)frame;
#ifdef SC64_TEXT_BOXES
    gate_open = !sc64_text_box_count() && !sc64_text_box_outcome.result;
#endif
    pr_route_check("between updates");
    game_audio_host_held = held; /* the observer's input edges, as main.c gives them */
    game_update(held, (u16)(held & (u16)~pr_prev_held));
    if (pr_render) game_render();
    pr_prev_held = held;
    ++pr_host_ticks;
    if (gate_open && playing && (int)frame != frame_before) {
        ++pr_steps;
        if (pr_chain_on) {
            uint64_t w = pr_world_hash();
            pr_chain = pr_mix(pr_chain, &w, sizeof(w));
        }
        if (pr_checks_on) pr_route_after = route_purity_hash();
        pr_route_valid = 1;
#ifdef SC64_PARITY_TRACE
        sc64_pt_step(pr_steps, pr_host_ticks);
#endif
        /* --gather: "step owner minerals gas" when an owner's totals change. */
        if (pr_gather_out && pr_gather_changed) {
            static long written[5][2];
            for (int o = 0; o < 5; ++o)
                if (pr_gathered[o][0] != written[o][0] || pr_gathered[o][1] != written[o][1]) {
                    if (fprintf(pr_gather_out, "%lu %d %ld %ld\n", pr_steps, o, pr_gathered[o][0], pr_gathered[o][1]) < 0)
                        pr_gather_errors = 1;
                    written[o][0] = pr_gathered[o][0];
                    written[o][1] = pr_gathered[o][1];
                }
            pr_gather_changed = 0;
        }
    } else {
        if (pr_checks_on) pr_route_after = route_purity_hash();
        pr_route_valid = 1;
#ifdef SC64_PARITY_TRACE
        sc64_pt_wait(pr_host_ticks);
#endif
    }
    pr_route_check("after the trace");
}

static void pr_press(u16 key) { pr_update(key); pr_update(0); }

/* ---- Queries scenarios use (read-only) -------------------------------- */

static int pr_nth_unit(int owner, int type, int n)
{
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == owner && u[i].type == type && !n--) return i;
    return -1;
}

static int pr_first_building(int owner, int type)
{
    for (int i = 0; i < MAX_BUILDINGS; ++i)
        if (b[i].alive && b[i].owner == owner && b[i].type == type) return i;
    return -1;
}

static int pr_nearest_unit(int x, int y, int owner_not, int type)
{
    int best = -1, best_d = 0x7fffffff;
    for (int i = 0; i < MAX_UNITS; ++i) {
        int d;
        if (!u[i].alive || u[i].owner == owner_not || (type >= 0 && u[i].type != type)) continue;
        d = dist2(x, y, u[i].x, u[i].y);
        if (d < best_d) { best = i; best_d = d; }
    }
    return best;
}

static int pr_nearest_patch(int x, int y)
{
    int best = -1, best_d = 0x7fffffff;
    for (int i = 0; i < MAX_MINERALS; ++i) {
        int d;
        if (m[i].amount <= 0) continue;
        d = dist2(x, y, m[i].x, m[i].y);
        if (d < best_d) { best = i; best_d = d; }
    }
    return best;
}

static int pr_clamp_x(int x) { return x < 8 ? 8 : x >= WORLD_W - 8 ? WORLD_W - 8 : x; }
static int pr_clamp_y(int y) { return y < 8 ? 8 : y >= WORLD_H - 8 ? WORLD_H - 8 : y; }

/* A site the product's own admission accepts, on rings around a point. Pure:
 * race_build_request_valid() only checks; the route gate holds it to that. */
static int pr_find_site(int owner, int worker, int type, int cx0, int cy0, int *sx, int *sy)
{
    uint64_t route = route_purity_hash();
    for (int ring = 2; ring <= 12; ++ring)
        for (int k = 0; k < 8 * ring; ++k) {
            int side = k / (2 * ring), t = k % (2 * ring) - ring;
            int dx = side == 0 ? t : side == 1 ? ring : side == 2 ? -t : -ring;
            int dy = side == 0 ? -ring : side == 1 ? t : side == 2 ? ring : -t;
            int x = pr_clamp_x(cx0 + dx * 16), y = pr_clamp_y(cy0 + dy * 16);
            if (race_build_request_valid(owner, worker, type, &x, &y, 0)) {
                if (route_purity_hash() != route) { fputs("parity runner: site search changed routes\n", stderr); abort(); }
                *sx = x; *sy = y;
                return 1;
            }
        }
    if (route_purity_hash() != route) { fputs("parity runner: site search changed routes\n", stderr); abort(); }
    return 0;
}

/* A queued action that waits for the bank, with a deadline. */
typedef struct { int armed, done; unsigned long from, until; int minerals; } PrPending;

static int pr_due(PrPending *p, unsigned long step, int owner)
{
    if (!p->armed || p->done || step < p->from) return 0;
    if (race_owner_minerals(owner) >= p->minerals) return 1;
    if (step >= p->until) {
        sc64_pi_fail("scenario", "bank never reached %d minerals by step %lu", p->minerals, p->until);
        p->done = 1;
    }
    return 0;
}

/* ---- Scenarios -------------------------------------------------------- */

enum { PR_GROUP_CAP = 12 };
static int pr_group_n, pr_group_x[PR_GROUP_CAP], pr_group_y[PR_GROUP_CAP], pr_group_slot[PR_GROUP_CAP];
static int pr_target_x = -1, pr_target_y = -1;
static unsigned long pr_at_step = 5, pr_command_step;

static struct {
    int a, b2, spawned, enemy, worker0, worker1, worker2, producer;
    PrPending train, build;
    int gas_builder, gas_worker, gas_started, gas_assigned, gas_picked_up, gas_delivered, gas_bank;
} sc;

static int pr_launch_t1(void)
{
    game_init();
    pr_press(KEY_A);
#ifndef SC64_CAMPAIGN_RACE
    if (race_front.page != SC_FRONT_CAMPAIGN) return 0;
    pr_press(KEY_A);
#endif
    if (race_front.page != SC_FRONT_MISSION) return 0;
    pr_press(KEY_A);
    if (race_front.page != SC_FRONT_BRIEFING || race_front.mission != 4) return 0;
    pr_press(KEY_START);
    return screen == SCREEN_PLAY && race_selected_mission == 4;
}

/* The ordinary menu launch of one catalog mission, as
 * tests/sc64_campaign_progression.h does it, ending on the START update. */
static int pr_launch_mission(int mission)
{
#ifdef SC64_CAMPAIGN_RACE
    int ordinal = sc64_catalog_playable_ordinal(sc64_catalog_mission_faction(mission), mission);
    if (ordinal < 0) return 0;
    game_init();
    if (race_front.page != SC_FRONT_HOME) return 0;
    pr_press(KEY_A);
    if (race_front.page != SC_FRONT_MISSION) return 0;
    for (int page = 0; page < ordinal / 2; ++page) pr_press(KEY_RIGHT);
    if (ordinal & 1) pr_press(KEY_DOWN);
    pr_press(KEY_A);
    if (race_front.page != SC_FRONT_BRIEFING || race_front.mission != mission) return 0;
    pr_update(KEY_START);
    return screen == SCREEN_PLAY && race_selected_mission == mission;
#else
    (void)mission;
    return 0; /* the census launches single-race campaign products only */
#endif
}

static int pr_launch_skirmish(int human, int bot_race)
{
    game_init();
    pr_press(KEY_DOWN);
    pr_press(KEY_A);
    if (screen != SCREEN_TITLE || race_front.page != SC_FRONT_SKIRMISH) return 0;
    while (race_front.row > 0) pr_press(KEY_UP);
    for (int n = 0; race_front.map != 1 && n <= SC64_SKIRMISH_IMPORTED_COUNT; ++n) pr_press(KEY_RIGHT);
    if (race_front.map != 1) return 0;
    pr_press(KEY_DOWN);
    for (int n = 0; race_front.race != human && n < 3; ++n) pr_press(KEY_RIGHT);
    if (race_front.race != human) return 0;
    pr_press(KEY_DOWN);
    for (int n = 0; race_front.bots != 1 && n < 3; ++n) pr_press(KEY_RIGHT);
    if (race_front.bots != 1) return 0;
    pr_press(KEY_DOWN);
    for (int n = 0; race_front.bot_races[0] != bot_race && n < 5; ++n) pr_press(KEY_RIGHT);
    if (race_front.bot_races[0] != bot_race) return 0;
    while (race_front.row < SC_FRONT_SKIRMISH_LAUNCH_ROW) pr_press(KEY_DOWN);
    pr_press(KEY_A);
    return screen == SCREEN_PLAY && race_mode && race_human == human && race_bots == 1;
}

/* T1: Marines, SCVs and the Command Center the mission hands the player. */
static int pr_setup_t1(void)
{
    sc.a = pr_nth_unit(SIDE, U_MARINE, 0);
    sc.b2 = pr_nth_unit(SIDE, U_MARINE, 1);
    sc.producer = pr_first_building(SIDE, B_COMMAND);
    if (sc.a < 0 || sc.b2 < 0 || pr_nth_unit(SIDE, U_SCV, 0) < 0 || sc.producer < 0) {
        fprintf(stderr, "t1: opening lacks the expected Marines, SCVs or Command Center\n");
        return 0;
    }
    /* T1 starts the SCVs far from the Command Center and grants 40 minerals,
     * so the scenario spawns its own miners at the base (step 2). */
    sc.worker0 = sc.worker1 = sc.worker2 = -1;
    sc.train = (PrPending){ 1, 0, 45, 2800, 50 };
    sc.build = (PrPending){ 1, 0, 60, 2800, 100 };
    return 1;
}

/* Scenarios run before each step; the first they see is step 2, because the
 * update that releases the launch key is already step 1. */
static void pr_scenario_t1(unsigned long step)
{
    int z;
    switch (step) {
    case 2: {
        const Building *cc = &b[sc.producer];
        sc.worker0 = sc64_pi_spawn(SIDE, U_SCV, pr_clamp_x(cc->x - 16), pr_clamp_y(cc->y + 40));
        sc.worker1 = sc64_pi_spawn(SIDE, U_SCV, cc->x, pr_clamp_y(cc->y + 40));
        sc.worker2 = sc64_pi_spawn(SIDE, U_SCV, pr_clamp_x(cc->x + 16), pr_clamp_y(cc->y + 40));
        break;
    }
    case 5:
        sc.spawned = sc64_pi_spawn(SIDE, U_MARINE, pr_clamp_x(u[sc.a].x + 12), u[sc.a].y);
        break;
    case 15:
        z = pr_nearest_unit(u[sc.a].x, u[sc.a].y, SIDE, U_ZERGLING);
        sc64_pi_move(sc.a, pr_clamp_x(u[sc.a].x + (z >= 0 && u[z].x < u[sc.a].x ? -32 : 32)), u[sc.a].y);
        break;
    case 20: sc64_pi_move(sc.b2, pr_clamp_x(u[sc.b2].x + 16), pr_clamp_y(u[sc.b2].y + 16)); break;
    case 30:
        sc64_pi_harvest_minerals(sc.worker0, pr_nearest_patch(u[sc.worker0].x, u[sc.worker0].y));
        sc64_pi_harvest_minerals(sc.worker1, pr_nearest_patch(u[sc.worker1].x, u[sc.worker1].y));
        sc64_pi_harvest_minerals(sc.worker2, pr_nearest_patch(u[sc.worker2].x, u[sc.worker2].y));
        break;
    case 40: sc64_pi_stop(sc.b2); break;
    case 120:
        z = pr_nearest_unit(u[sc.spawned].x, u[sc.spawned].y, SIDE, U_ZERGLING);
        if (z < 0) sc64_pi_fail("scenario", "no Zergling to attack");
        else sc64_pi_attack(sc.spawned, z);
        break;
    case 150:
        z = pr_nearest_unit(u[sc.a].x, u[sc.a].y, SIDE, U_ZERGLING);
        if (z < 0) sc64_pi_fail("scenario", "no Zergling to attack-move toward");
        else sc64_pi_attack_move(sc.a, u[z].x, u[z].y);
        break;
    default: break;
    }
    if (pr_due(&sc.train, step, SIDE)) { sc64_pi_train(SIDE, sc.producer, U_SCV); sc.train.done = 1; }
    if (pr_due(&sc.build, step, SIDE)) {
        int x, y;
        if (pr_find_site(SIDE, sc.worker2, B_DEPOT, b[sc.producer].x, b[sc.producer].y, &x, &y))
            sc64_pi_build(SIDE, sc.worker2, B_DEPOT, x, y);
        else sc64_pi_fail("scenario", "no Supply Depot site near the Command Center");
        sc.build.done = 1;
    }
}

/* Blood Bath, human Zerg against one Terran computer. */
static int pr_setup_skirmish(void)
{
    int hall = pr_first_building(SIDE, B_HATCHERY);
    sc.worker0 = pr_nth_unit(SIDE, U_DRONE, 0);
    sc.worker1 = pr_nth_unit(SIDE, U_DRONE, 1);
    sc.worker2 = pr_nth_unit(SIDE, U_DRONE, 2);
    sc.producer = hall;
    if (hall < 0 || sc.worker2 < 0) {
        fprintf(stderr, "skirmish: opening lacks the Hatchery or three Drones\n");
        return 0;
    }
    sc.train = (PrPending){ 1, 0, 30, 2400, 50 };
    sc.build = (PrPending){ 1, 0, 60, 2800, 200 };
    return 1;
}

static void pr_scenario_skirmish(unsigned long step)
{
    const Building *hall = &b[sc.producer];
    switch (step) {
    case 2: /* step 1 is the launch's own key release */
        sc.a = sc64_pi_spawn(SIDE, U_ZERGLING, pr_clamp_x(hall->x + 40), pr_clamp_y(hall->y + 40));
        sc.b2 = sc64_pi_spawn(SIDE, U_ZERGLING, pr_clamp_x(hall->x + 48), pr_clamp_y(hall->y + 40));
        sc.enemy = sc64_pi_spawn(race_bot_owner_ids[0], U_MARINE, pr_clamp_x(hall->x + 120), pr_clamp_y(hall->y + 40));
        sc.gas_builder = sc64_pi_spawn(SIDE, U_DRONE, pr_clamp_x(hall->x - 32), pr_clamp_y(hall->y + 40));
        sc.gas_worker = sc64_pi_spawn(SIDE, U_DRONE, pr_clamp_x(hall->x - 48), pr_clamp_y(hall->y + 40));
        break;
    case 10: sc64_pi_move(sc.a, pr_clamp_x(u[sc.a].x + 24), u[sc.a].y); break;
    case 20: sc64_pi_harvest_minerals(sc.worker0, pr_nearest_patch(u[sc.worker0].x, u[sc.worker0].y)); break;
    case 40: sc64_pi_attack(sc.b2, sc.enemy); break;
    case 45: sc64_pi_move(sc.worker1, pr_clamp_x(u[sc.worker1].x + 16), u[sc.worker1].y); break;
    case 50: sc64_pi_stop(sc.worker1); break;
    case 60:
        if (u[sc.enemy].alive) sc64_pi_attack_move(sc.a, u[sc.enemy].x, u[sc.enemy].y);
        else sc64_pi_attack_move(sc.a, pr_clamp_x(hall->x + 120), pr_clamp_y(hall->y + 40));
        break;
    default: break;
    }
    if (step >= 70 && !sc.gas_started && race_owner_minerals(SIDE) >= 50) {
        int best = -1, distance = 0x7fffffff;
        for (int i = 0; i < geyser_count; ++i) {
            int x = geysers[i].x, y = geysers[i].y;
            int d = dist2(hall->x, hall->y, x, y);
            if (d < distance && race_build_request_valid(SIDE, sc.gas_builder, B_EXTRACTOR, &x, &y, 0)) {
                best = i; distance = d;
            }
        }
        if (best < 0) sc64_pi_fail("gas", "no usable geyser near the Hatchery");
        else sc64_pi_build(SIDE, sc.gas_builder, B_EXTRACTOR, geysers[best].x, geysers[best].y);
        sc.gas_started = 1;
    }
    if (sc.gas_started && !sc.gas_assigned) {
        int refinery = pr_first_building(SIDE, B_EXTRACTOR);
        if (refinery >= 0 && building_complete(refinery)) {
            sc.gas_bank = race_owner_gas(SIDE);
            if (sc64_pi_harvest_gas(sc.gas_worker, refinery) == 0) sc.gas_assigned = 1;
        }
    }
    if (sc.gas_assigned && u[sc.gas_worker].alive && u[sc.gas_worker].order == ORDER_GAS) {
        if (u[sc.gas_worker].carry > 0) sc.gas_picked_up = 1;
        if (sc.gas_picked_up && !u[sc.gas_worker].carry && race_owner_gas(SIDE) > sc.gas_bank)
            sc.gas_delivered = 1;
    }
    if (pr_due(&sc.train, step, SIDE)) { sc64_pi_train(SIDE, sc.producer, U_DRONE); sc.train.done = 1; }
    if (pr_due(&sc.build, step, SIDE)) {
        int x, y;
        if (pr_find_site(SIDE, sc.worker2, B_SPAWNING_POOL, hall->x, hall->y, &x, &y))
            sc64_pi_build(SIDE, sc.worker2, B_SPAWNING_POOL, x, y);
        else sc64_pi_fail("scenario", "no Spawning Pool site near the Hatchery");
        sc.build.done = 1;
    }
}

/* move: join each --unit point to the one human Marine standing exactly there
 * (the N64 position halved), then one group order at --at. */
static int pr_setup_move(void)
{
    for (int k = 0; k < pr_group_n; ++k) {
        int found = -1;
        if (pr_group_x[k] >= WORLD_W || pr_group_y[k] >= WORLD_H) {
            fprintf(stderr, "move: point %d,%d is off the map\n", pr_group_x[k], pr_group_y[k]);
            return 0;
        }
        for (int i = 0; i < MAX_UNITS; ++i)
            if (u[i].alive && u[i].owner == SIDE && u[i].type == U_MARINE &&
                u[i].x == pr_group_x[k] && u[i].y == pr_group_y[k]) {
                if (found >= 0) { fprintf(stderr, "move: two Marines at %d,%d\n", pr_group_x[k], pr_group_y[k]); return 0; }
                found = i;
            }
        if (found < 0) {
            int near = pr_nearest_unit(pr_group_x[k], pr_group_y[k], -1, U_MARINE);
            fprintf(stderr, "move: no human Marine at %d,%d (nearest: slot %d at %d,%d)\n", pr_group_x[k], pr_group_y[k],
                    near, near >= 0 ? u[near].x : -1, near >= 0 ? u[near].y : -1);
            return 0;
        }
        pr_group_slot[k] = found;
    }
    return pr_group_n > 0 && pr_target_x >= 0;
}

static void pr_scenario_move(unsigned long step)
{
    if (step != pr_at_step) return;
    pr_command_step = step;
    sc64_pi_group_move(pr_group_slot, pr_group_n, pr_target_x, pr_target_y);
}

/* income: the human's Drones as the skirmish starts them. */
static int pr_setup_income(void)
{
    pr_group_n = 0;
    for (int i = 0; i < MAX_UNITS && pr_group_n < PR_GROUP_CAP; ++i)
        if (u[i].alive && u[i].owner == SIDE && u[i].type == U_DRONE) pr_group_slot[pr_group_n++] = i;
    if (pr_group_n != 4) { fprintf(stderr, "income: the human starts with %d Drones, not 4\n", pr_group_n); return 0; }
    return 1;
}

static void pr_scenario_income(unsigned long step)
{
    (void)step; /* the human stays passive */
}

/* lab: one subject and up to PR_LAB_CAP timed orders. */
enum { PR_LAB_CAP = 8, PR_LAB_MOVE = 0, PR_LAB_ATTACK = 1, PR_LAB_STOP = 2, PR_LAB_RELATIVE = 16 };
static struct {
    int by_raw, raw, x, y, slot, start_x, start_y, n;
    unsigned long step[PR_LAB_CAP];
    int kind[PR_LAB_CAP], tx[PR_LAB_CAP], ty[PR_LAB_CAP], target[PR_LAB_CAP], done[PR_LAB_CAP];
    int ix[PR_LAB_CAP], iy[PR_LAB_CAP]; /* the point each order was issued at, after clamping */
} lab = { .slot = -1, .x = -1 };

static int pr_setup_lab(void)
{
    int found = -1;
    for (int i = 0; i < MAX_UNITS; ++i) {
        if (!u[i].alive || u[i].owner != SIDE) continue;
        if (lab.by_raw ? sc64_unit_art_raw(&u[i]) != lab.raw : (u[i].x != lab.x || u[i].y != lab.y)) continue;
        if (found >= 0) {
            fprintf(stderr, "lab: two human units match the subject (slots %d and %d)\n", found, i);
            return 0;
        }
        found = i;
    }
    if (found < 0) {
        int near = lab.by_raw ? -1 : pr_nearest_unit(lab.x, lab.y, -1, -1);
        fprintf(stderr, "lab: no human subject %s %d,%d (nearest unit: slot %d at %d,%d)\n", lab.by_raw ? "of raw id" : "at",
                lab.by_raw ? lab.raw : lab.x, lab.y, near, near >= 0 ? u[near].x : -1, near >= 0 ? u[near].y : -1);
        return 0;
    }
    lab.slot = found;
    lab.start_x = u[found].x;
    lab.start_y = u[found].y;
    for (int k = 0; k < lab.n; ++k) lab.target[k] = -1;
    return lab.n > 0;
}

static void pr_scenario_lab(unsigned long step)
{
    for (int k = 0; k < lab.n; ++k) {
        int x, y, kind = lab.kind[k] & ~PR_LAB_RELATIVE;
        if (lab.step[k] != step || lab.done[k]) continue;
        lab.done[k] = 1;
        if (!pr_command_step) pr_command_step = step;
        x = lab.tx[k] + (lab.kind[k] & PR_LAB_RELATIVE ? lab.start_x : 0);
        y = lab.ty[k] + (lab.kind[k] & PR_LAB_RELATIVE ? lab.start_y : 0);
        x = pr_clamp_x(x);
        y = pr_clamp_y(y);
        lab.ix[k] = x;
        lab.iy[k] = y;
        if (!u[lab.slot].alive) { sc64_pi_fail("lab", "the subject died before command %d", k); continue; }
        if (kind == PR_LAB_MOVE) sc64_pi_move(lab.slot, x, y);
        else if (kind == PR_LAB_STOP) sc64_pi_stop(lab.slot);
        else {
            /* The N64 lab presses B at a point under fog, which the cartridge turns into an
             * attack-move (order 14): the same order here, to the same point. */
            lab.target[k] = pr_nearest_unit(x, y, SIDE, -1);
            sc64_pi_attack_move(lab.slot, x, y);
        }
    }
}

static int pr_parse_cmd(const char *text)
{
    long v[4];
    const char *at = text;
    char *end;
    if (lab.n >= PR_LAB_CAP) return 0;
    for (int k = 0; k < 4; ++k) {
        v[k] = strtol(at, &end, 10);
        if (end == at || (k < 3 ? *end != ',' : *end != 0)) return 0;
        at = end + 1;
    }
    if (v[0] < 2 || v[0] > 1000000 || (v[1] & ~PR_LAB_RELATIVE) > PR_LAB_STOP || v[1] < 0 ||
        v[2] < -65535 || v[2] > 65535 || v[3] < -65535 || v[3] > 65535)
        return 0;
    if (lab.n && (unsigned long)v[0] <= lab.step[lab.n - 1]) return 0; /* increasing steps, one order each */
    lab.step[lab.n] = (unsigned long)v[0];
    lab.kind[lab.n] = (int)v[1];
    lab.tx[lab.n] = (int)v[2];
    lab.ty[lab.n] = (int)v[3];
    ++lab.n;
    return 1;
}

/* match: Blood Bath Free for All, a passive human against computer seats. */
enum { PR_MATCH_SEATS = 3 };
static int pr_match_human = -1, pr_match_bots[PR_MATCH_SEATS], pr_match_nbots, pr_match_seed_given;
static int pr_match_frame_offset; /* --frame-offset: engine frames skipped after the launch */
static unsigned long pr_match_seed;

static int pr_race_arg(const char *text)
{
    return !strcmp(text, "t") ? R_TER : !strcmp(text, "z") ? R_ZERG : !strcmp(text, "p") ? R_PROTOSS : -1;
}

static int pr_launch_match(void)
{
    game_init();
    pr_press(KEY_DOWN);
    pr_press(KEY_A);
    if (screen != SCREEN_TITLE || race_front.page != SC_FRONT_SKIRMISH) return 0;
    while (race_front.row > 0) pr_press(KEY_UP);
    for (int n = 0; race_front.map != SC64_MAP_BLOOD_BATH && n <= SC64_SKIRMISH_IMPORTED_COUNT; ++n) pr_press(KEY_RIGHT);
    if (race_front.map != SC64_MAP_BLOOD_BATH) return 0;
    pr_press(KEY_DOWN);
    for (int n = 0; race_front.race != pr_match_human && n < 4; ++n) pr_press(KEY_RIGHT);
    if (race_front.race != pr_match_human) return 0;
    pr_press(KEY_DOWN);
    for (int n = 0; race_front.bots != pr_match_nbots && n < 3; ++n) pr_press(KEY_RIGHT);
    if (race_front.bots != pr_match_nbots) return 0;
    for (int k = 0; k < pr_match_nbots; ++k) {
        pr_press(KEY_DOWN);
        if (race_front.row != SC_FRONT_BOT_FIRST_ROW + k) return 0;
        for (int n = 0; race_front.bot_races[k] != pr_match_bots[k] && n < 5; ++n) pr_press(KEY_RIGHT);
        if (race_front.bot_races[k] != pr_match_bots[k]) return 0;
    }
#ifdef SC64_NATIVE_MELEE_STARTS
    if (race_front.skirmish_melee) return 0; /* Free for All, as the N64 lobby is set */
#endif
    while (race_front.row < SC_FRONT_SKIRMISH_LAUNCH_ROW) pr_press(KEY_DOWN);
    if (pr_match_seed_given) {
#if defined(SC64_NATIVE_MELEE_STARTS) && defined(SC64_IMPORTED_SKIRMISH)
        gba_test_set_elapsed_milliseconds((u32)pr_match_seed);
#else
        fputs("match: --seed needs a build with native Blood Bath starts\n", stderr);
        return 0;
#endif
    }
    pr_press(KEY_A);
    if (screen != SCREEN_PLAY || !race_mode || race_human != pr_match_human || race_bots != pr_match_nbots) return 0;
    for (int k = 0; k < pr_match_nbots; ++k)
        if (race_bot_races[k] != pr_match_bots[k]) return 0;
    /* Outside pr_update, so no step is counted: only the phase moves. */
    frame += pr_match_frame_offset;
    return 1;
}

/* tech (the match runner with --tcmd): the N64 production chain replayed on a
 * passive-AI lobby. Each command names a source-frame step and a cartridge id:
 *   kind 0  set the human bank to x minerals, y gas (the N64 tape's guest edit)
 *   kind 1  build raw at the halved site x,y with any live human worker
 *   kind 2  train raw at the human building nearest x,y
 *   kind 3  add-on or in-place building morph (Lair, Hive, Greater Spire,
 *           Sunken and Spore Colony) raw at the human building nearest x,y
 *   kind 4  unit morph raw (Guardian, Devourer, Lurker) of the human unit
 *           nearest x,y: the engine has no unit morph, so it reads absent
 * A command waits until the engine accepts it (prerequisites can finish later
 * here than on the N64), up to PR_TECH_PATIENCE steps; a cartridge id with no
 * engine identity, or with no production path, is reported absent and never
 * retried, and so is every later command that names it. A command the engine
 * still refuses PR_TECH_PATIENCE steps later, or when the run ends, is reported
 * refused: a defect, never an absence. A worker's build counts as taken only when
 * its foundation appears (the engine pays then, and can cancel on arrival): while
 * the worker travels the command is TRAVEL, and a cancelled one is given again.
 * A command whose wait the run's end cut short is reported incomplete (its checks
 * go unmeasured), never refused. --starve FROM,TO holds
 * every computer bank at zero over those steps, as the N64 tape's guest edits
 * did. Test code only: it calls the same race_* entry points the menus use. */
enum { PR_TECH_CAP = 64, PR_TECH_PATIENCE = 6000, PR_TECH_PENDING = 0, PR_TECH_ISSUED = 1, PR_TECH_ABSENT = 2,
       PR_TECH_REFUSED = 3, PR_TECH_INCOMPLETE = 4, PR_TECH_TRAVEL = 5 };
static struct {
    int n;
    unsigned long step[PR_TECH_CAP], issued[PR_TECH_CAP];
    int kind[PR_TECH_CAP], raw[PR_TECH_CAP], x[PR_TECH_CAP], y[PR_TECH_CAP], state[PR_TECH_CAP], slot[PR_TECH_CAP];
    int tx[PR_TECH_CAP], ty[PR_TECH_CAP];   /* a travelling build's site as the engine stored it */
    int found[PR_TECH_CAP];                 /* a consumed Drone's foundation (building slot), or -1 */
} tech;
static unsigned long pr_tech_last_step;
static unsigned long pr_starve_from, pr_starve_to;

static int pr_parse_tcmd(const char *text)
{
    long step;
    int kind, raw, x, y;
    char tail;
    if (tech.n >= PR_TECH_CAP || sscanf(text, "%ld,%d,%d,%d,%d%c", &step, &kind, &raw, &x, &y, &tail) != 5 ||
        kind < 0 || kind > 4 || raw < 0 || raw > 65535 || step < 2 || step > 100000000L ||
        (kind && (x < 0 || x > 4095 || y < 0 || y > 4095)) || (!kind && (x < 0 || x > 65535 || y < 0 || y > 65535)))
        return 0;
    tech.step[tech.n] = step; tech.kind[tech.n] = kind; tech.raw[tech.n] = raw;
    tech.x[tech.n] = x; tech.y[tech.n] = y; tech.slot[tech.n] = -1; tech.found[tech.n] = -1; ++tech.n;
    return 1;
}

#ifdef SC64_RACES
/* A travelling build is placed when its own worker commits a foundation of its
 * type (the worker's order turns to BUILD on that building): 1 placed, 0 still
 * travelling, -1 cancelled (the worker gave the build up or died). */
/* A Zerg Drone is consumed by the building it starts (race_builder_arrived), and
 * its slot can be reused in the same update, so its foundation is found by
 * owner, type and site instead: an unfinished human building of the command's
 * type at exactly the site the engine stored (race_start_build places the
 * foundation there; only an Extractor's site moves, to its geyser, before it is
 * stored) that no other command has claimed. */
static int pr_tech_site_foundation(int k)
{
    int type = sc64_race_building_from_raw(tech.raw[k]);
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        int claimed = 0;
        if (!b[i].alive || b[i].owner != SIDE || b[i].type != type || !b[i].under_construction ||
            b[i].x != tech.tx[k] || b[i].y != tech.ty[k]) continue;
        for (int j = 0; j < tech.n; ++j) claimed |= j != k && tech.found[j] == i;
        if (!claimed) return i;
    }
    return -1;
}

static int pr_tech_placed(int k)
{
    int w = tech.slot[k], type = sc64_race_building_from_raw(tech.raw[k]), t;
    if (w < 0 || w >= MAX_UNITS) return -1;
    if (race_owner_identity(SIDE) == R_ZERG &&
        (!u[w].alive || (u[w].order != ORDER_BUILD_PENDING && u[w].order != ORDER_BUILD))) {
        tech.found[k] = pr_tech_site_foundation(k);
        return tech.found[k] >= 0 ? 1 : -1;
    }
    if (!u[w].alive) return -1;
    /* Still this command's own pending build (the worker may since have taken another). */
    if (u[w].order == ORDER_BUILD_PENDING)
        return u[w].target == type && u[w].tx == tech.tx[k] && u[w].ty == tech.ty[k] ? 0 : -1;
    t = u[w].target;
    if (u[w].order == ORDER_BUILD && t >= 0 && t < MAX_BUILDINGS && b[t].alive && b[t].owner == SIDE &&
        b[t].type == type) return 1;
    return -1;
}

/* The human building nearest x,y. which: 0 finished ones only; 1 also a Hatchery
 * morphing into a Lair or Hive, which still makes Larva products (as
 * race_site_creep counts it); 2 any live one, finished or not. */
static int pr_tech_building_near(int x, int y, int which)
{
    int best = -1;
    long best_d = 0;
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        long dx, dy, d;
        int hall = which == 1 && race_mode && (b[i].type == B_LAIR || b[i].type == B_HIVE);
        if (!b[i].alive || b[i].owner != SIDE || (!building_complete(i) && !hall && which != 2)) continue;
        dx = b[i].x - x; dy = b[i].y - y; d = dx * dx + dy * dy;
        if (best < 0 || d < best_d) { best = i; best_d = d; }
    }
    return best;
}

/* One try of command k; 1 when the engine took it. */
static int pr_tech_try(int k)
{
    int raw = tech.raw[k], producer;
    switch (tech.kind[k]) {
    case 0:
        minerals = (unsigned short)tech.x[k]; gas = (unsigned short)tech.y[k];
        return 1;
    case 1: {
        int type = sc64_race_building_from_raw(raw);
        if (type < 0) { tech.state[k] = PR_TECH_ABSENT; return 0; }
        for (int i = 0; i < MAX_UNITS; ++i)
            if (u[i].alive && u[i].owner == SIDE && sc64_race_is_worker(u[i].type) &&
                race_start_build(SIDE, i, type, tech.x[k], tech.y[k])) {
                tech.slot[k] = i;
                tech.tx[k] = u[i].tx; tech.ty[k] = u[i].ty;
                tech.state[k] = PR_TECH_TRAVEL;
                return 0;   /* taken only when the foundation appears */
            }
        return 0;
    }
    case 2: {
        int type = sc64_race_unit_from_raw(raw);
        if (type < 0) { tech.state[k] = PR_TECH_ABSENT; return 0; }
        producer = pr_tech_building_near(tech.x[k], tech.y[k], 1);
        if (producer < 0 || !race_queue_unit(SIDE, producer, type)) return 0;
        tech.slot[k] = producer;
        return 1;
    }
    case 4:
        /* The catalog lists Guardian, Devourer and Lurker as unit morphs, but the
           engine has no entry point that starts one: no production path. */
        tech.state[k] = PR_TECH_ABSENT;
        return 0;
    default: {
        const Sc64SkirmishRecord *r = race_skirmish_build_record(SIDE, raw);
        if (!r || (r->kind != SC64_SK_ADDON && r->kind != SC64_SK_BUILDING_MORPH) ||
            sc64_race_building_from_raw(raw) < 0) {
            tech.state[k] = PR_TECH_ABSENT;
            return 0;
        }
        /* A morph changes the building at the command's own site: that one, finished
           or not (race_skirmish_start_record refuses it until it is ready, and the
           command is retried), never a neighbour. The replay places buildings at the
           halved N64 sites, so the parent stands within 8 px of the command (no two
           buildings stand that close); an empty site waits for its parent. */
        producer = pr_tech_building_near(tech.x[k], tech.y[k], r->kind == SC64_SK_BUILDING_MORPH ? 2 : 0);
        if (producer >= 0 && r->kind == SC64_SK_BUILDING_MORPH &&
            (abs(b[producer].x - tech.x[k]) > 8 || abs(b[producer].y - tech.y[k]) > 8)) producer = -1;
        if (producer < 0 || !race_skirmish_start_record(SIDE, producer, r)) return 0;
        tech.slot[k] = producer;
        return 1;
    }
    }
}
#endif

static void pr_scenario_tech(unsigned long step)
{
    if (step >= pr_starve_from && step < pr_starve_to)
        for (int k = 0; k < pr_match_nbots; ++k) {
            int owner = race_bot_owner_ids[k];
            if (owner >= 0 && owner < 5) { race_minerals[owner] = 0; race_gas[owner] = 0; }
        }
#ifdef SC64_RACES
    pr_tech_last_step = step;
    /* Travelling builds are settled first, before any command gives a worker a new order. */
    for (int k = 0; k < tech.n; ++k) {
        int placed;
        if (tech.state[k] != PR_TECH_TRAVEL) continue;
        placed = pr_tech_placed(k);
        if (placed > 0) { tech.state[k] = PR_TECH_ISSUED; tech.issued[k] = step; }   /* in the last update */
        else if (placed < 0)   /* cancelled on arrival: give it again, unless its time is up */
            tech.state[k] = step >= tech.step[k] + PR_TECH_PATIENCE ? PR_TECH_REFUSED : PR_TECH_PENDING;
        else if (step >= tech.step[k] + PR_TECH_PATIENCE) {
            /* The same deadline as a refusal: the worker drops this command's own pending build,
               so nothing is placed or paid for after the command is reported refused. */
            u[tech.slot[k]].order = ORDER_IDLE; u[tech.slot[k]].target = -1;
            tech.state[k] = PR_TECH_REFUSED;
        }
    }
    for (int k = 0; k < tech.n; ++k) {
        if (tech.state[k] || step < tech.step[k]) continue;
        for (int j = 0; j < k; ++j)   /* a product of an absent one is absent too */
            if (tech.state[j] == PR_TECH_ABSENT && tech.raw[j] == tech.raw[k]) tech.state[k] = PR_TECH_ABSENT;
        if (tech.state[k]) continue;
        if (pr_tech_try(k)) { tech.state[k] = PR_TECH_ISSUED; tech.issued[k] = step; }
        else if (tech.state[k] == PR_TECH_PENDING && step >= tech.step[k] + PR_TECH_PATIENCE)
            tech.state[k] = PR_TECH_REFUSED;   /* reported, never retried: its checks go unmeasured */
    }
#else
    (void)step;
#endif
}

static void pr_tech_json(char *out, size_t size)
{
    size_t n = 0;
    if (!tech.n) { out[0] = 0; return; }
    for (int k = 0; k < tech.n; ++k) {
#ifdef SC64_RACES
        /* A foundation the run's last update committed. */
        if (tech.state[k] == PR_TECH_TRAVEL && pr_tech_placed(k) > 0) {
            tech.state[k] = PR_TECH_ISSUED; tech.issued[k] = pr_tech_last_step + 1;
            continue;
        }
#endif
        /* Still waiting when the run ended: refused only after its whole patience. */
        if (tech.state[k] == PR_TECH_PENDING || tech.state[k] == PR_TECH_TRAVEL)
            tech.state[k] = pr_tech_last_step >= tech.step[k] + PR_TECH_PATIENCE ? PR_TECH_REFUSED : PR_TECH_INCOMPLETE;
    }
    n += (size_t)snprintf(out + n, size - n, ",\"tech\":[");
    for (int k = 0; k < tech.n && n < size; ++k)
        n += (size_t)snprintf(out + n, size - n, "%s{\"step\":%lu,\"kind\":%d,\"raw\":%d,\"state\":%d,\"issued\":%lu,\"slot\":%d}",
                              k ? "," : "", tech.step[k], tech.kind[k], tech.raw[k], tech.state[k], tech.issued[k], tech.slot[k]);
    if (n < size) n += (size_t)snprintf(out + n, size - n, "]");
    if (n >= size) out[0] = 0;
}

/* The match report: owners with race and start, and the supply a queued unit
 * reserves (every report carries the type id maps). */
static void pr_match_json(char *out, size_t size)
{
    size_t n = 0;
#define PR_PUT(...) do { if (n < size) n += (size_t)snprintf(out + n, size - n, __VA_ARGS__); } while (0)
    PR_PUT(",\"match\":{\"seed\":%lu,\"seed_given\":%d,\"frame_offset\":%d,\"start_order\":%u,\"owners\":[",
           pr_match_seed, pr_match_seed_given, pr_match_frame_offset, (unsigned)race_skirmish_start_order);
    for (int k = -1; k < pr_match_nbots; ++k) {
        int owner = k < 0 ? SIDE : race_bot_owner_ids[k], base = race_skirmish_owner_base(owner);
        PR_PUT("%s{\"owner\":%d,\"human\":%d,\"race\":%d,\"base\":%d,\"x\":%d,\"y\":%d}", k < 0 ? "" : ",", owner, k < 0,
               race_owner_identity(owner), base, base >= 0 ? race_base_x[base] : -1, base >= 0 ? race_base_y[base] : -1);
    }
    /* Supply a queued unit reserves, as race_owner_queued_supply() counts it. */
    PR_PUT("],\"unit_supply\":[");
    for (int t = 0; t < SC_RU_COUNT; ++t) {
        const Sc64RaceUnitRule *r = sc64_race_unit_rule(t);
        PR_PUT("%s%d", t ? "," : "", r ? r->supply * sc64_race_product_count(t) : 0);
    }
    PR_PUT("]}");
#undef PR_PUT
    if (n >= size) out[0] = 0;
}

static int pr_parse_point(const char *text, int *x, int *y)
{
    char *end;
    const char *second;
    long a = strtol(text, &end, 10), c;
    if (end == text || *end != ',') return 0;
    second = end + 1;
    c = strtol(second, &end, 10);
    if (end == second || *end || a < 0 || c < 0 || a >= 65536 || c >= 65536) return 0;
    *x = (int)a; *y = (int)c;
    return 1;
}

static double pr_clock(clockid_t id)
{
    struct timespec t;
    clock_gettime(id, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
/* Throughput is reported against process CPU time: wall time on a shared,
 * loaded host mostly measures the other processes. */
static double pr_now(void) { return pr_clock(CLOCK_MONOTONIC); }
static double pr_cpu(void) { return pr_clock(CLOCK_PROCESS_CPUTIME_ID); }

/* The opening census: launch, then one record set at the launch state. */
static int pr_census(const char *mission_arg, const char *trace_path, const char *profile, unsigned long after)
{
    char name[32], tmp[4096];
    int mission = -1, ok, fd = -1;
    char *end = 0;
    if (strcmp(mission_arg, "skirmish")) {
        long v = strtol(mission_arg, &end, 10);
        if (!*mission_arg || *end || v < 0 || v >= SC64_BASE_MISSION_COUNT) {
            fprintf(stderr, "census: --mission takes 0-%d or skirmish\n", SC64_BASE_MISSION_COUNT - 1);
            return 64;
        }
        mission = (int)v;
    }
#ifdef SC64_PARITY_TRACE
    if (!trace_path) { fputs("census: --trace PATH is required\n", stderr); return 64; }
    ok = mission < 0 ? pr_launch_skirmish(R_ZERG, R_TER) : pr_launch_mission(mission);
    if (!ok) {
        fprintf(stderr, "census %s: menu launch failed (screen=%d page=%d)\n", mission_arg, screen, race_front.page);
        return 66;
    }
    if (mission < 0) snprintf(name, sizeof(name), "census-skirmish");
    else snprintf(name, sizeof(name), "census-m%d", mission);
    {
        /* The census holds ROM-derived positions: never write it through a
         * link (a symlink or a second hard link) into another file. Whether
         * git tracks the path is the caller's to check (docs/PARITY-TRACE.md). */
        struct stat st;
        if (lstat(trace_path, &st) == 0 && (S_ISLNK(st.st_mode) || !S_ISREG(st.st_mode) || st.st_nlink > 1)) {
            fprintf(stderr, "census: %s is a link or not a regular file; refusing to write it\n", trace_path);
            return 66;
        }
    }
    /* Written to a fresh file beside the destination and renamed over it
     * once complete: rename replaces a link put there meanwhile instead of
     * writing through it. */
    if (snprintf(tmp, sizeof(tmp), "%s.XXXXXX", trace_path) >= (int)sizeof(tmp)) {
        fputs("census: --trace path too long\n", stderr);
        return 64;
    }
    fd = mkstemp(tmp);
    pr_trace = fd < 0 ? 0 : fdopen(fd, "w");
    if (!pr_trace) { perror(tmp); if (fd >= 0) { close(fd); unlink(tmp); } return 66; }
    /* Opened after the launch, so the trace's first record set is the whole
     * launch state rather than deltas from the menus. */
    sc64_pt_open(pr_trace, profile, name, sc64_pi_attack_mode());
    sc64_pt_step(pr_steps, pr_host_ticks);
    /* Geysers have no record in the step schema; a census lists them once. */
    for (int i = 0; i < geyser_count; ++i) sc64_pt_write("G %d %d %d\n", i, geysers[i].x, geysers[i].y);
    {
        unsigned long until = pr_steps + after, bound = pr_host_ticks + 4ul * after + 600ul;
        while (pr_steps < until && screen == SCREEN_PLAY && pr_host_ticks < bound) pr_update(0);
    }
    if (sc64_pt_close(pr_steps, pr_host_ticks, pr_world_hash(), 0) != 0 || fclose(pr_trace) ||
        rename(tmp, trace_path)) {
        fprintf(stderr, "%s: trace write failed\n", trace_path);
        unlink(tmp);
        return 74;
    }
    printf("{\"profile\":\"%s\",\"scenario\":\"%s\",\"mission\":%d,\"steps\":%lu,\"host_ticks\":%lu,"
           "\"frame\":%d,\"screen\":%d}\n", profile, name, mission, pr_steps, pr_host_ticks, (int)frame, screen);
    return 0;
#else
    (void)mission; (void)ok; (void)name; (void)tmp; (void)fd; (void)trace_path; (void)profile; (void)after;
    fputs("census needs a build with the trace emitter (SC64_PARITY_TRACE)\n", stderr);
    return 64;
#endif
}

#ifdef SC64_CAMPAIGN_RACE
#include "sc64_parity_menu.h"
#endif

int main(int argc, char **argv)
{
#ifdef SC64_CAMPAIGN_RACE
    if (argc == 3 && !strcmp(argv[1], "--menu")) {
        char *end;
        long chapter = strtol(argv[2], &end, 10);
        if (*end || chapter < 1 || chapter > 10) return 2;
        return pr_check_menu((int)chapter);
    }
#endif
    const char *scenario = 0, *trace_path = 0, *profile = "unnamed", *mission_arg = 0, *gather_path = 0;
    unsigned long limit = 3000;
    int skirmish, kind, steps_given = 0, steps_ok = 1, move_args = 0, lab_args = 0, lab_mission = -1, match_args = 0;
    double t0, t1, c0, c1;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--scenario") && i + 1 < argc) scenario = argv[++i];
        else if (!strcmp(argv[i], "--steps") && i + 1 < argc) {
            char *end = 0;
            const char *text = argv[++i];
            limit = strtoul(text, &end, 10);
            steps_given = 1;
            steps_ok = *text >= '0' && *text <= '9' && !*end && limit <= 1000000ul;
        }
        else if (!strcmp(argv[i], "--trace") && i + 1 < argc) trace_path = argv[++i];
        else if (!strcmp(argv[i], "--gather") && i + 1 < argc) gather_path = argv[++i];
        else if (!strcmp(argv[i], "--profile") && i + 1 < argc) profile = argv[++i];
        else if (!strcmp(argv[i], "--mission") && i + 1 < argc) mission_arg = argv[++i];
        else if (!strcmp(argv[i], "--no-render")) pr_render = 0;
        else if (!strcmp(argv[i], "--no-chain")) pr_chain_on = 0;
        else if (!strcmp(argv[i], "--no-route-checks")) pr_checks_on = 0;
        else if (!strcmp(argv[i], "--unit") && i + 1 < argc && pr_group_n < PR_GROUP_CAP &&
                 pr_parse_point(argv[i + 1], &pr_group_x[pr_group_n], &pr_group_y[pr_group_n])) { ++pr_group_n; ++i; move_args = 1; }
        else if (!strcmp(argv[i], "--target") && i + 1 < argc && pr_parse_point(argv[i + 1], &pr_target_x, &pr_target_y)) { ++i; move_args = 1; }
        else if (!strcmp(argv[i], "--at") && i + 1 < argc && (pr_at_step = strtoul(argv[++i], 0, 10)) >= 2) move_args = 1;
        else if (!strcmp(argv[i], "--subject") && i + 1 < argc && pr_parse_point(argv[i + 1], &lab.x, &lab.y)) { ++i; lab_args = 1; }
        else if (!strcmp(argv[i], "--subject-raw") && i + 1 < argc) {
            char *end = 0;
            long raw = strtol(argv[++i], &end, 10);
            if (!*argv[i] || *end || raw < 0 || raw > 255) { scenario = 0; break; }
            lab.by_raw = 1; lab.raw = (int)raw; lab_args = 1;
        }
        else if (!strcmp(argv[i], "--cmd") && i + 1 < argc && pr_parse_cmd(argv[i + 1])) { ++i; lab_args = 1; }
        else if (!strcmp(argv[i], "--human") && i + 1 < argc && (pr_match_human = pr_race_arg(argv[i + 1])) >= 0) { ++i; match_args = 1; }
        else if (!strcmp(argv[i], "--bot") && i + 1 < argc && pr_match_nbots < PR_MATCH_SEATS &&
                 (pr_match_bots[pr_match_nbots] = pr_race_arg(argv[i + 1])) >= 0) { ++pr_match_nbots; ++i; match_args = 1; }
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) {
            char *end = 0;
            const char *text = argv[++i];
            pr_match_seed = strtoul(text, &end, 10);
            if (*text < '0' || *text > '9' || *end || pr_match_seed > 0xfffffffful) { scenario = 0; break; }
            pr_match_seed_given = 1; match_args = 1;
        }
        else if (!strcmp(argv[i], "--tcmd") && i + 1 < argc && pr_parse_tcmd(argv[i + 1])) { ++i; match_args = 1; }
        else if (!strcmp(argv[i], "--starve") && i + 1 < argc &&
                 sscanf(argv[i + 1], "%lu,%lu", &pr_starve_from, &pr_starve_to) == 2) { ++i; match_args = 1; }
        else if (!strcmp(argv[i], "--frame-offset") && i + 1 < argc) {
            const char *text = argv[++i];
            if (text[0] < '0' || text[0] > '4' || text[1]) { scenario = 0; break; }
            pr_match_frame_offset = text[0] - '0'; match_args = 1;
        }
        else { scenario = 0; break; }
    }
    for (const char *c = profile; *c; ++c)
        if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || (*c == '-' && c != profile))) {
            scenario = 0; /* the name goes into JSON and the trace header unescaped */
            break;
        }
    if (scenario && !strcmp(scenario, "census") && mission_arg && steps_ok && !move_args && !lab_args && !match_args &&
        !gather_path)
        return pr_census(mission_arg, trace_path, profile, steps_given ? limit : 0ul);
    /* kind: 0 t1, 1 skirmish, 2 move, 3 income, 4 lab-t1, 5 lab-bb, 6 lab-mission, 7 match */
    kind = !scenario ? -1 : !strcmp(scenario, "t1") ? 0 : !strcmp(scenario, "skirmish") ? 1 :
           !strcmp(scenario, "move") ? 2 : !strcmp(scenario, "income") ? 3 :
           !strcmp(scenario, "lab-t1") ? 4 : !strcmp(scenario, "lab-bb") ? 5 :
           !strcmp(scenario, "lab-mission") ? 6 : !strcmp(scenario, "match") ? 7 : -1;
    if (kind == 6) {
        char *end = 0;
        long v = mission_arg ? strtol(mission_arg, &end, 10) : -1;
        if (!mission_arg || !*mission_arg || *end || v < 0 || v >= SC64_BASE_MISSION_COUNT) kind = -1;
        else lab_mission = (int)v;
    }
    if (kind < 0 || !limit || !steps_ok || (mission_arg && kind != 6) || (kind == 2 && (!pr_group_n || pr_target_x < 0)) ||
        (lab_args && (kind < 4 || kind > 6)) ||
        (kind >= 4 && kind <= 6 && (pr_group_n || pr_target_x >= 0 || !lab.n || (!lab.by_raw) == (lab.x < 0))) ||
        (kind == 7) != (match_args != 0) || (kind == 7 && (pr_match_human < 0 || !pr_match_nbots)) ||
        (tech.n && pr_checks_on)) {   /* add-ons rebuild the path grid: tech runs without route checks */
        fprintf(stderr, "usage: %s --scenario t1|skirmish [--steps N] [--trace PATH] [--no-render] [--no-chain]\n"
                "       [--no-route-checks] [--profile NAME]\n"
                "       %s --scenario move --unit X,Y [--unit X,Y ...] --target X,Y [--at STEP] ...\n"
                "       %s --scenario income [--at STEP] ...\n"
                "       %s --scenario lab-t1|lab-bb --subject X,Y|--subject-raw ID --cmd STEP,KIND,X,Y ...\n"
                "       %s --scenario lab-mission --mission ID --subject X,Y|--subject-raw ID --cmd ...\n"
                "       %s --scenario match --human t|z|p --bot t|z|p [--bot ...] [--seed MS] [--frame-offset K]\n"
                "       [--gather PATH] ...\n"
                "       %s --scenario census --mission ID|skirmish --trace PATH [--steps N] [--profile NAME]\n",
                argv[0], argv[0], argv[0], argv[0], argv[0], argv[0], argv[0]);
        return 64;
    }
    skirmish = kind == 1 || kind == 3 || kind == 5 || kind == 7;
#ifdef SC64_PARITY_TRACE
    sc64_pt_route_checks = pr_checks_on;
    if (trace_path) {
        pr_trace = fopen(trace_path, "w");
        if (!pr_trace) { perror(trace_path); return 66; }
        sc64_pt_open(pr_trace, profile, scenario, sc64_pi_attack_mode());
        sc64_pi_on_verb = sc64_pt_verb;
    }
#else
    if (trace_path) { fprintf(stderr, "this build has no trace emitter (SC64_PARITY_TRACE)\n"); return 64; }
#endif
    if (gather_path) {
        pr_gather_out = fopen(gather_path, "w");
        if (!pr_gather_out) { perror(gather_path); return 66; }
        fputs("# sc64-parity-gather 1: step owner minerals_gathered gas_gathered (worker deliveries)\n", pr_gather_out);
    }
    t0 = pr_now(); c0 = pr_cpu();
    if (!(kind == 7 ? pr_launch_match() : skirmish ? pr_launch_skirmish(R_ZERG, R_TER) :
          kind == 6 ? pr_launch_mission(lab_mission) : pr_launch_t1())) {
        fprintf(stderr, "%s: menu launch failed (screen=%d page=%d)\n", scenario, screen, race_front.page);
        return 66;
    }
    if (!pr_hash_selftest()) { fputs("parity world-hash mutation regression failed\n", stderr); return 67; }
    {
        uint64_t route = route_purity_hash();
        if (!(kind == 0 ? pr_setup_t1() : kind == 1 ? pr_setup_skirmish() : kind == 2 ? pr_setup_move() :
              kind == 3 ? pr_setup_income() : kind == 7 ? 1 : pr_setup_lab()))
            return 66;
        ++pr_route_checks;
        if (route_purity_hash() != route) { fputs("parity runner: scenario setup changed route state\n", stderr); abort(); }
    }
    unsigned long dispatched = 0;
    /* A modal text box (SC64_TEXT_BOX_HOST_MODAL builds) takes no step and the
     * runner presses nothing, so bound host updates as well as steps. */
    while (pr_steps < limit && screen == SCREEN_PLAY && !sc64_pi_status.failures) {
        if (pr_host_ticks > 4ul * limit + 10000ul) {
            fprintf(stderr, "%s: no simulation step for too long (host tick %lu, step %lu)\n",
                    scenario, pr_host_ticks, pr_steps);
            return 4;
        }
        /* Once per step: an update that takes no step must not repeat it.
         * Route state must be exactly what the dispatch's verbs left:
         * unchanged, or advanced by a verified retirement. */
        if (dispatched != pr_steps + 1) {
            dispatched = pr_steps + 1;
            if (pr_checks_on) sc64_pi_route_expect_begin();
            if (kind == 0) pr_scenario_t1(dispatched);
            else if (kind == 1) pr_scenario_skirmish(dispatched);
            else if (kind == 2) pr_scenario_move(dispatched);
            else if (kind == 3) pr_scenario_income(dispatched);
            else if (kind == 7) pr_scenario_tech(dispatched);   /* passive unless --tcmd/--starve */
            else pr_scenario_lab(dispatched);
            if (pr_checks_on) {
                ++pr_route_checks;
                sc64_pi_route_expect_end("during the scenario");
                pr_route_after = route_purity_hash();
            }
        }
        pr_route_valid = 1;
        pr_update(0);
    }
    t1 = pr_now(); c1 = pr_cpu();
    if (getenv("SC64_PARITY_REGION_HASHES"))
        for (size_t r = 0; r < ROUTE_PURE_REGION_COUNT; ++r)
            fprintf(stderr, "route region %zu size %zu hash %016llx\n", r, route_pure_regions[r].size,
                    (unsigned long long)pr_mix(1469598103934665603ull, route_pure_regions[r].addr,
                                               route_pure_regions[r].size));
    if (kind == 1 && !sc64_pi_status.failures && !sc.gas_delivered)
        sc64_pi_fail("gas", "no gas delivery by step %lu (started=%d assigned=%d)", pr_steps, sc.gas_started, sc.gas_assigned);
    /* Every scripted command must have been issued, not left waiting. */
    if (kind == 2 && !sc64_pi_status.failures && !pr_command_step)
        sc64_pi_fail("scenario", "run ended at step %lu before the command step %lu", pr_steps, pr_at_step);
    for (int k = 0; kind >= 4 && kind <= 6 && k < lab.n && !sc64_pi_status.failures; ++k)
        if (!lab.done[k]) sc64_pi_fail("lab", "run ended at step %lu before command %d (step %lu)", pr_steps, k, lab.step[k]);
    if (!sc64_pi_status.failures && ((sc.train.armed && !sc.train.done) || (sc.build.armed && !sc.build.done)))
        sc64_pi_fail("scenario", "run ended at step %lu before the train or build command was issued", pr_steps);
    {
        uint64_t world = pr_world_hash();
        char movers[PR_GROUP_CAP * 8 + 1] = "", lab_json[4096] = "", match[12288] = "";
        /* The command goes in before step pr_command_step, so the last state
         * without it is that of the step before. */
        unsigned long command_sf = pr_command_step ? (pr_command_step - 1) * 4ul / 5ul : 0;
        if (kind == 7) {
            char tech_json[8192];
            pr_match_json(match, sizeof(match));
            pr_tech_json(tech_json, sizeof(tech_json));
            if (strlen(match) + strlen(tech_json) < sizeof(match)) strcat(match, tech_json);
        }
        if (kind >= 4 && kind <= 6) {
            /* Each order's last state without it: the step before its own. */
            snprintf(lab_json, sizeof(lab_json), ",\"subject\":%d,\"subject_start\":[%d,%d],\"lab\":[", lab.slot,
                     lab.start_x, lab.start_y);
            for (int k = 0; k < lab.n; ++k)
                snprintf(lab_json + strlen(lab_json), sizeof(lab_json) - strlen(lab_json), "%s[%lu,%lu,%d,%d,%d,%d]",
                         k ? "," : "", lab.step[k], (lab.step[k] - 1) * 4ul / 5ul, lab.kind[k], lab.target[k],
                         lab.ix[k], lab.iy[k]);
            snprintf(lab_json + strlen(lab_json), sizeof(lab_json) - strlen(lab_json), "]");
        }
        /* Engine type -> cartridge unit id, so traces whose rows carry no raw ids
         * (zerg-z10) can still be measured by cartridge id. */
        snprintf(lab_json + strlen(lab_json), sizeof(lab_json) - strlen(lab_json), ",\"unit_raw\":[");
        for (int t = 0; t < SC_RU_COUNT; ++t)
            snprintf(lab_json + strlen(lab_json), sizeof(lab_json) - strlen(lab_json), "%s%d", t ? "," : "",
                     sc64_race_raw_unit(t));
        snprintf(lab_json + strlen(lab_json), sizeof(lab_json) - strlen(lab_json), "],\"building_raw\":[");
        for (int t = 0; t < SC_RB_COUNT; ++t)
            snprintf(lab_json + strlen(lab_json), sizeof(lab_json) - strlen(lab_json), "%s%d", t ? "," : "",
                     sc64_race_raw_building(t));
        snprintf(lab_json + strlen(lab_json), sizeof(lab_json) - strlen(lab_json), "]");
        if (strlen(lab_json) + 1 >= sizeof(lab_json)) { fputs("parity runner: report buffer too small\n", stderr); return 74; }
        for (int k = 0; (kind == 2 || kind == 3) && k < pr_group_n; ++k)
            snprintf(movers + strlen(movers), sizeof(movers) - strlen(movers), "%s%d", k ? "," : "", pr_group_slot[k]);
        if (pr_gather_out && (fprintf(pr_gather_out, "# end %lu\n", pr_steps) < 0 || fclose(pr_gather_out) || pr_gather_errors)) {
            fprintf(stderr, "%s: gather write failed\n", gather_path);
            return 74;
        }
#ifdef SC64_PARITY_TRACE
        if (pr_trace) {
            int bad = sc64_pt_close(pr_steps, pr_host_ticks, world, pr_chain) != 0;
            if (fclose(pr_trace) || bad) { fprintf(stderr, "%s: trace write failed\n", trace_path); return 74; }
        }
#endif
        printf("{\"profile\":\"%s\",\"scenario\":\"%s\",\"trace_compiled\":%d,\"render\":%d,"
               "\"steps\":%lu,\"source_frames\":%lu,\"host_ticks\":%lu,\"frame\":%d,\"screen\":%d,"
               "\"won\":%d,\"lost\":%d,\"world\":\"%016llx\",\"world_chain\":\"%016llx\","
               "\"route_checks_on\":%d,\"route_checks\":%lu,\"verb_route_checks\":%u,\"dispatch_route_checks\":%u,"
               "\"spawn_route_retirements\":%u,"
               "\"gas_assigned\":%d,\"gas_pickup\":%d,\"gas_delivered\":%d,"
               "\"verbs\":%u,\"setup_failures\":%u,\"command_step\":%lu,\"command_sf\":%lu,\"human_owner\":%d,\"movers\":[%s],"
               "\"first_failure\":\"%s\",\"attack_mode\":\"%s\",\"wall_seconds\":%.6f,\"cpu_seconds\":%.6f,"
               "\"updates_per_cpu_second\":%.1f%s%s}\n",
               profile, scenario,
#ifdef SC64_PARITY_TRACE
               1,
#else
               0,
#endif
               pr_render, pr_steps, pr_steps * 4ul / 5ul, pr_host_ticks, (int)frame, screen, won, lost,
               (unsigned long long)world, (unsigned long long)pr_chain,
               pr_checks_on, pr_route_checks, sc64_pi_status.route_checks, sc64_pi_status.dispatch_checks,
               sc64_pi_status.route_retirements,
               sc.gas_assigned, sc.gas_picked_up, sc.gas_delivered,
               sc64_pi_status.issued,
               sc64_pi_status.failures, pr_command_step, command_sf, SIDE, movers,
               sc64_pi_status.first_failure, sc64_pi_attack_mode(),
               t1 - t0, c1 - c0, c1 > c0 ? (double)pr_host_ticks / (c1 - c0) : 0.0, lab_json, match);
    }
    return sc64_pi_status.failures ? 3 : 0;
}
