/* SPDX-License-Identifier: GPL-3.0-or-later */
#if !defined(SC_ORIGINAL_SKIRMISH) || !defined(SC_FRONTIER_PACKED_ACTORS) || defined(SC64_RACES) || \
    defined(SC64_HAS_SPRITES) || defined(SC64_IMPORTED_MISSION) || defined(SC64_WORLD_DEPTH) || \
    defined(SC64_PROJECTILE_DEPTH) || defined(SC64_SHIELD_FLASH_ENABLED) || defined(SC64_UNIT_FACING)
#error "The Frontier unit pass draws only the original Mode 4 unit shapes"
#endif
/* The two unit passes of draw_map() in one walk over the roster. A unit is
 * drawn when draw_unit_with_images() would draw it: alive, not carried,
 * its anchor near the view and, for other owners, in a visible cell. The
 * gather keeps roster order, so every selection ring is still drawn before
 * every body, and bodies, cargo marks and meters in roster order. Fighters
 * and workers are painted here exactly as draw_unit_with_images() paints
 * them; other types go through it unchanged. */
typedef struct {
    u8 slot;
    s16 x, y;
} FrontierUnitSpot;

static int
frontier_unit_gather(FrontierUnitSpot *spot)
{
    int n = 0;
    const int left = camx, top = camy - 12;
    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *q = &u[i];
        if (!q->alive || SC64_TRANSPORT_LOADED(q) || SC64_SCARAB_DRAW_HIDDEN(q)) continue;
        int x = q->x - left, y = q->y - top;
        if (x < -8 || x > 247 || y < 10 || y > 125) continue;
        if (q->owner != SIDE && !currently_visible(q->x, q->y)) continue;
        spot[n].slot = (u8)i;
        spot[n].x = (s16)x;
        spot[n].y = (s16)y;
        ++n;
    }
    return n;
}

static void
frontier_draw_unit_spot(Unit *q, int x, int y)
{
    int hostile = q->owner != SIDE;
    if (!IS_WORKER(q->type) && q->type != U_MARINE) {
        draw_unit_with_images(q, 0, 0, 0, 0);
        return;
    }
    int walk = sc64_walk_track(q);
    int body_y = y - SC64_WALK_LIFT(walk);
    if (IS_WORKER(q->type)) {
        frontier_draw_body(3, x, body_y, hostile);
        if (walk) sc64_walk_treads(x, y + 3, walk, C_SHADOW);
    } else {
#ifdef SC_FRONTIER_FACTION
        int fighter = frontier_owner_faction(q->owner);
        frontier_draw_body(fighter, x, body_y, hostile);
        if (walk && fighter == FRONTIER_ROVERS)
            gfx_pixel(x - 5, body_y + 1, (walk & 1) ? C_ORANGE : C_CYAN);
        else if (walk) sc64_walk_legs(x, y + 4, walk, C_SILVER);
#else
        frontier_draw_body(0, x, body_y, hostile);
        if (walk) sc64_walk_legs(x, y + 4, walk, C_SILVER);
#endif
    }
#ifdef SC64_WORKER_CARGO_KIND
    if (sc64_worker_cargo_badge_kind(q) > 0)
        draw_worker_cargo_badge(x + 6, y, sc64_worker_cargo_badge_kind(q) == 2);
#else
    if (q->carry > 0 && IS_WORKER(q->type) &&
        (q->order == ORDER_MINE || q->order == ORDER_GAS))
        draw_worker_cargo_badge(x + 6, y, q->order == ORDER_GAS);
#endif
    if (!q->selected) return;
    if (frontier_draw_unit_meter(x, y + 7, q->hp, q->maxhp)) return;
    int maxenergy, energy = sc64_unit_energy(q, &maxenergy);
    draw_actor_vitals(x, y + 7, 12, q->hp, q->maxhp, 0, sc64_actor_max_shields(q->type, 0),
                      energy, maxenergy);
}

static void
frontier_draw_units(void)
{
    /* Static, in EWRAM: the IWRAM stack keeps its reserve. */
    static FrontierUnitSpot spot[MAX_UNITS];
    int n = frontier_unit_gather(spot);
    for (int k = 0; k < n; k++) {
        const Unit *q = &u[spot[k].slot];
        if (q->selected) gfx_frontier_unit_ring(spot[k].x, spot[k].y + 2, selection_color(q->owner));
    }
    for (int k = 0; k < n; k++)
        frontier_draw_unit_spot(&u[spot[k].slot], spot[k].x, spot[k].y);
}
