/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Compare the actual nearest-depot selector with the derived list and fallback. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define SC64_OWNER_LIST_TEST 1
static void sc64_owner_lists_test_probe(void);
#include "../starcraft/game.c"
static int phase_probe, phase_hooks, phase_spawn;
static void sc64_owner_lists_test_probe(void)
{
    if (!phase_probe) return;
    assert(target_lists_valid && sc64_depot_owner_lists_valid);
    ++phase_hooks;
    if (phase_hooks == 2) {
        int found=0;
        for (int i=target_building_head[SIDE];i>=0;i=target_building_next[i])
            if (i==phase_spawn) found=1;
        assert(found);
    }
}
#if !defined(SC64_DEPOT_OWNER_LIST_PROBE) || !defined(SC64_NEAREST_RESOURCE_DEPOT)
#error "fixture requires the owner-list probe, nearest depots"
#endif
static void list_snapshot(void)
{
    for (int j=0;j<5;j++) target_building_head[j]=-1;
    for (int i=MAX_BUILDINGS-1;i>=0;i--) if (b[i].alive) {
        assert(b[i].owner>=0 && b[i].owner<5);
        target_building_next[i]=target_building_head[b[i].owner];
        target_building_head[b[i].owner]=i;
    }
    target_lists_valid=sc64_depot_owner_lists_valid=1;
}
static void compare_nearby_depots(Unit *worker)
{
    int cached = worker->build;
    int owner_list_valid = sc64_depot_owner_lists_valid;
    int scan_count = sc64_depot_scan_count;
    unsigned list_hits = sc64_depot_owner_list_test_hits;
    u32 clock = sc64_route_clock, hits = sc64_route_hits, builds = sc64_route_builds;

    sc64_depot_owner_lists_valid = 0;
    sc64_depot_scan_count = SC64_DEPOT_SCAN_INACTIVE;
    int scalar = race_nearest_resource_depot(worker);
    assert(sc64_route_clock == clock && sc64_route_hits == hits && sc64_route_builds == builds);

    worker->build = cached;
    sc64_depot_owner_lists_valid = owner_list_valid;
    sc64_depot_scan_count = scan_count;
    assert(race_nearest_resource_depot(worker) == scalar);
    assert(worker->build == (scalar < 0 ? -2 : scalar));
    assert(sc64_depot_owner_list_test_hits == list_hits +
        (unsigned)(owner_list_valid && target_lists_valid && worker->owner >= 0 && worker->owner < 5));
    assert(sc64_route_clock == clock && sc64_route_hits == hits && sc64_route_builds == builds);
}

/* Route fields must match from identical cold caches, including active-stride
 * pool bytes and pointer aliases. The first reachable depot wins a tie. */
static void route_fallback_compare(Unit *q, int a, int d)
{
#ifdef SC64_ROUTE_ACTIVE_STRIDE
    static u8 scalar_pool[sizeof(sc64_route_pool)];
    u8 *scalar_fields[SC64_ROUTE_SLOTS];
    u8 scalar_valid[sizeof(sc64_route_valid)];
    u16 scalar_goal[SC64_ROUTE_SLOTS];
    u32 scalar_age[SC64_ROUTE_SLOTS], scalar_clock, scalar_hits, scalar_builds;
    int scalar, fast;
    b[a].x=340; b[d].x=460;
    invalidate_path_grid(); build_path_grid();
    for (int pass=0; pass<2; ++pass) {
        sc64_route_config_cols=-1; sc64_routes_reset();
        memset(sc64_route_pool,0,sizeof(sc64_route_pool));
        memset(sc64_route_age,0,sizeof(sc64_route_age));
        sc64_route_clock=sc64_route_hits=sc64_route_builds=0;
        q->build=-1; target_lists_valid=sc64_depot_owner_lists_valid=0;
        sc64_depot_scan_count=pass ? SC64_DEPOT_SCAN_DIRTY : SC64_DEPOT_SCAN_INACTIVE;
        int result=race_nearest_resource_depot(q);
        if (!pass) {
            scalar=result; assert(sc64_route_builds>0 && sc64_route_clock>0);
            memcpy(scalar_pool,sc64_route_pool,sizeof(scalar_pool));
            memcpy(scalar_fields,sc64_route_field,sizeof(scalar_fields));
            memcpy(scalar_valid,sc64_route_valid,sizeof(scalar_valid));
            memcpy(scalar_goal,sc64_route_goal,sizeof(scalar_goal));
            memcpy(scalar_age,sc64_route_age,sizeof(scalar_age));
            scalar_clock=sc64_route_clock; scalar_hits=sc64_route_hits; scalar_builds=sc64_route_builds;
        } else {
            fast=result; assert(fast==scalar && q->build==scalar);
            assert(!memcmp(scalar_pool,sc64_route_pool,sizeof(scalar_pool)));
            assert(!memcmp(scalar_fields,sc64_route_field,sizeof(scalar_fields)));
            assert(!memcmp(scalar_valid,sc64_route_valid,sizeof(scalar_valid)));
            assert(!memcmp(scalar_goal,sc64_route_goal,sizeof(scalar_goal)));
            assert(!memcmp(scalar_age,sc64_route_age,sizeof(scalar_age)));
            assert(scalar_clock==sc64_route_clock && scalar_hits==sc64_route_hits && scalar_builds==sc64_route_builds);
        }
    }
#endif
}
static void actual_orders_phase(void)
{
    game_init();memset(u,0,sizeof(u));memset(b,0,sizeof(b));memset(m,0,sizeof(m));
    race_mode=1;race_human=R_PROTOSS;race_bots=0;race_player[SIDE]=R_PROTOSS;race_player[ENEMY]=R_TER;race_player[RESCUABLE]=R_ZERG;race_player[4]=R_PROTOSS;
    race_selected_mission=-1;screen=SCREEN_PLAY;race_skirmish_init();
    memset(u,0,sizeof(u));memset(b,0,sizeof(b));memset(m,0,sizeof(m));
    race_mode=1;race_human=R_PROTOSS;race_bots=0;race_player[SIDE]=R_PROTOSS;race_player[ENEMY]=R_TER;race_player[RESCUABLE]=R_ZERG;race_player[4]=R_PROTOSS;
    race_selected_mission=-1;screen=SCREEN_PLAY;minerals=500;gas=0;supply_used=0;supply_cap=200;
    int home=spawn_build(SIDE,B_NEXUS,160,160,0);assert(home>=0);
    int builder=spawn_unit(SIDE,U_PROBE,80,80);int worker=spawn_unit(SIDE,U_PROBE,320,320);assert(builder>=0 && worker>builder);
    assert(race_start_build(SIDE,builder,B_PYLON,240,240));u[builder].x=240;u[builder].y=240;
    m[0].x=350;m[0].y=320;m[0].amount=500;u[worker].order=ORDER_MINE;u[worker].target=0;u[worker].carry=6;u[worker].build=-1;
    phase_hooks=0;phase_spawn=-1;phase_probe=1;sc64_depot_owner_list_test_hits=0;
    update_orders();assert(phase_hooks==1 && !sc64_depot_owner_lists_valid && !target_lists_valid);
    for (int i=0;i<MAX_BUILDINGS;i++) if (b[i].alive && b[i].type==B_PYLON && b[i].x==240 && b[i].y==240) phase_spawn=i;
    assert(phase_spawn>=0 && path_grid_valid && u[worker].build==home);
    assert(sc64_depot_owner_list_test_hits==0); /* spawn forced fallback, even after grid rebuild */
    u[worker].build=-1;update_orders();assert(phase_hooks==2 && sc64_depot_owner_list_test_hits>0);
    assert(!sc64_depot_owner_lists_valid && !target_lists_valid);
    assert(sc64_depot_scan_count == SC64_DEPOT_SCAN_INACTIVE);
    phase_probe=0;
}
int main(void)
{
    gba_init();game_init();memset(u,0,sizeof(u));memset(b,0,sizeof(b));
    race_mode=1;race_human=R_PROTOSS;race_bots=0;memset(race_player,0xff,sizeof(race_player));race_player[SIDE]=R_PROTOSS;
    supply_used=0;supply_cap=200;int w=spawn_unit(SIDE,U_PROBE,400,400);assert(w>=0);
    u[w].order=ORDER_MINE;u[w].build=-1;
    int a=spawn_build(SIDE,B_NEXUS,384,400,0),d=spawn_build(SIDE,B_NEXUS,416,400,0);assert(a>=0 && d>a);
    list_snapshot();assert(!path_grid_valid);build_path_grid();u[w].build=-1;compare_nearby_depots(&u[w]);assert(u[w].build==a); /* equal distance */
    /* A newly spawned depot invalidates the derived snapshot and scalar sees it. */
    int n=spawn_build(SIDE,B_NEXUS,408,400,0);assert(n>=0 && !sc64_depot_owner_lists_valid);build_path_grid();u[w].build=-1;compare_nearby_depots(&u[w]);assert(u[w].build==n);
    list_snapshot();destroy_building(n,ENEMY);assert(!sc64_depot_owner_lists_valid);build_path_grid();u[w].build=-1;compare_nearby_depots(&u[w]);assert(u[w].build==a);
    /* Completion and morph change live eligibility but do not omit existing rows. */
    b[a].under_construction=1;list_snapshot();u[w].build=-1;compare_nearby_depots(&u[w]);assert(u[w].build==d);
    b[a].under_construction=0;u[w].build=-1;compare_nearby_depots(&u[w]);assert(u[w].build==a);
    b[a].type=B_LAIR;b[a].under_construction=1;u[w].build=-1;compare_nearby_depots(&u[w]);assert(u[w].build==a);
    /* Ownership transfer is modeled after its production invalidation hook. */
    b[a].owner=ENEMY;invalidate_path_grid();assert(!sc64_depot_owner_lists_valid);build_path_grid();u[w].build=-1;compare_nearby_depots(&u[w]);assert(u[w].build==d);
    list_snapshot();b[a].owner=SIDE;invalidate_path_grid();assert(!sc64_depot_owner_lists_valid);build_path_grid();u[w].build=-1;compare_nearby_depots(&u[w]);assert(u[w].build==a);
    /* Mission transfers run after the orders scope has closed: no topology
     * invalidation is needed for this already-disabled per-pass snapshot. */
    list_snapshot();target_lists_valid=0;sc64_depot_owner_lists_valid=0;b[a].owner=ENEMY;u[w].build=-1;compare_nearby_depots(&u[w]);assert(u[w].build==d);
    target_lists_valid=0;sc64_depot_owner_lists_valid=1;u[w].build=-1;compare_nearby_depots(&u[w]);assert(u[w].build==d);
    list_snapshot();u[w].owner=-1;u[w].build=-1;compare_nearby_depots(&u[w]);assert(u[w].build==-2);
    /* Repeat after invalidation: a non-depot row must not mask the next
     * same-owner depot; turning it back into a depot restores the tie. */
    u[w].owner=SIDE; b[a].owner=SIDE; b[a].type=B_PYLON; b[a].under_construction=0;
    sc64_depot_scan_count=SC64_DEPOT_SCAN_DIRTY; target_lists_valid=0;
    invalidate_path_grid(); build_path_grid(); u[w].build=-1;
    compare_nearby_depots(&u[w]); assert(u[w].build==d);
    b[a].type=B_NEXUS; invalidate_path_grid(); build_path_grid(); u[w].build=-1;
    compare_nearby_depots(&u[w]); assert(u[w].build==a);
    /* Reusing the destroyed near depot slot must be visible immediately. */
    n=spawn_build(SIDE,B_NEXUS,408,400,0); assert(n>=0);
    build_path_grid(); u[w].build=-1; compare_nearby_depots(&u[w]); assert(u[w].build==n);
    destroy_building(n,ENEMY); build_path_grid(); u[w].build=-1;
    compare_nearby_depots(&u[w]); assert(u[w].build==a);
    n=spawn_build(ENEMY,B_NEXUS,408,400,0); assert(n>=0);
    build_path_grid(); u[w].build=-1; compare_nearby_depots(&u[w]); assert(u[w].build==a);
    /* The cached list is ascending and covers only live depot types. */
    assert(sc64_depot_scan_count >= 0);
    for (int i=0; i<sc64_depot_scan_count; ++i) {
        int slot=sc64_depot_scan_slots[i];
        assert(b[slot].alive && race_resource_depot_type(b[slot].type));
        if (i) assert(sc64_depot_scan_slots[i-1] < slot);
    }
    /* Owner and completion are live facts, not roster membership. */
    int roster_count=sc64_depot_scan_count;
    b[a].owner=ENEMY; u[w].build=-1; compare_nearby_depots(&u[w]); assert(u[w].build==d);
    assert(sc64_depot_scan_count==roster_count);
    b[a].owner=SIDE; b[a].under_construction=1; u[w].build=-1;
    compare_nearby_depots(&u[w]); assert(u[w].build==d && sc64_depot_scan_count==roster_count);
    b[a].type=B_LAIR; u[w].build=-1; compare_nearby_depots(&u[w]);
    assert(u[w].build==a && sc64_depot_scan_count==roster_count);
    b[a].type=B_NEXUS; b[a].under_construction=0;
    /* Unit creation and death do not change depot eligibility. */
    int other=spawn_unit(SIDE,U_PROBE,420,420); assert(other>=0);
    u[w].build=-1; compare_nearby_depots(&u[w]); assert(u[w].build==a);
    assert(sc64_depot_scan_count==roster_count);
    u[other].alive=0; u[w].build=-1; compare_nearby_depots(&u[w]); assert(u[w].build==a);
    assert(sc64_depot_scan_count==roster_count);
    route_fallback_compare(&u[w],a,d);
    actual_orders_phase();
    puts("owner-list nearest depot parity: tie, spawn, death, completion, morph, transfer, fallback");return 0;
}
