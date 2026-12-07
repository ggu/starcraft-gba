/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Contextual continuation of a worker-built foundation. */
static int construction_resume_target(int worker, int picked)
{
    int slot = picked - MAX_UNITS;
    if (worker < 0 || worker >= MAX_UNITS || !u[worker].alive ||
        !u[worker].selected || u[worker].owner != SIDE || u[worker].type != U_SCV ||
        SC64_TRANSPORT_LOADED(&u[worker]) || SC64_BUILD_WORKER_ORDER(u[worker].order) ||
        slot < 0 || slot >= MAX_BUILDINGS || !b[slot].alive ||
        b[slot].owner != SIDE || !b[slot].under_construction) return -1;
#ifdef SC64_RACES
    {
        const Sc64RaceBuildingRule *r = sc64_race_building_rule(b[slot].type);
        if (!r || r->race != R_TER || r->worker != U_SCV ||
            !(r->flags & SC_RACE_F_BUILDING) || !r->build_frames) return -1;
    }
#else
    switch (b[slot].type) {
    case B_COMMAND: case B_BARRACKS: case B_DEPOT: case B_REFINERY:
    case B_ACADEMY: case B_ENG_BAY: case B_BUNKER: break;
    default: return -1;
    }
#endif
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].order == ORDER_BUILD && u[i].target == slot)
            return -1;
    return slot;
}

static int construction_resume_selected(int worker)
{
    int slot;
    if (worker < 0) return 0;
    slot = construction_resume_target(worker, selection_target());
    if (slot < 0) return 0;
    sc64_worker_reset_repair_for_gather(&u[worker]);
    u[worker].order = ORDER_BUILD;
    SC64_CMD_FORGET(worker);
    u[worker].target = slot;
    u[worker].work_timer = 0;
    u[worker].path_timer = u[worker].path_retry = 0;
#ifdef SC64_WORKER_CARGO_KIND
    sc64_worker_gather_pending_set(&u[worker], 0);
#elif !defined(SC_ORIGINAL_SKIRMISH)
    u[worker].carry = 0;
#endif
    /* Frontier keeps carried cargo, as when placing a foundation; the
     * worker delivers it on its next gathering trip. */
    toast(0);
    return 1;
}
