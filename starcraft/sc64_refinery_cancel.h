/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC64_REFINERY_CANCEL_H
#define SC64_REFINERY_CANCEL_H

static int __attribute__((noinline))
cancel_paid_refinery(int slot)
{
    if (slot < 0 || slot >= MAX_BUILDINGS || !paid_refinery_cancel_available(&b[slot])) return 0;

    /* The source stock belongs to the geyser. Its account and position survive
     * removal of the foundation. Avoid the combat kill/mission-death path. */
    Building *q = &b[slot];
    minerals += building_cost(B_REFINERY) * 3 / 4;
    q->level = 0;
    q->alive = 0;
    selected_building = -1;
    mode = MODE_NORMAL;
    invalidate_path_grid();
#ifdef SC64_IMPACT_EVENTS
    race_impact_clear_target(MAX_UNITS + slot);
#endif
#ifdef SC64_BATTLECRUISER_YAMATO_EXPERIMENT
    race_bc_yamato_target_removed((unsigned)(MAX_UNITS + slot));
#endif
#ifdef SC64_DIRECT_ATTACK
    sc64_direct_attack_clear_references(MAX_UNITS + slot);
#endif
#ifdef SC64_PROJECTILE_DEPTH
    sc64_trace_forget_ref(MAX_UNITS + slot);
#endif
    for (int i = 0; i < MAX_UNITS; ++i) {
        Unit *worker = &u[i];
        if (!worker->alive || worker->type != U_SCV || worker->order != ORDER_BUILD ||
            worker->target != slot) continue;
        worker->order = ORDER_IDLE;
        worker->target = -1;
        worker->path_timer = worker->path_retry = 0;
        SC64_CMD_FORGET(i);
    }
    toast(0);
    return 1;
}

#endif
