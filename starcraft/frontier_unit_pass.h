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

static int FRONTIER_PASS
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

/* A meter frontier_draw_unit_meter() refuses only because the scene clip
 * cuts its rows: the same band and fill, drawn row by row. In the field the
 * fallback draw_actor_vitals() paints the same rows for a unit without
 * shield or energy bars and clips them the same way. */
static int __attribute__((noinline))
frontier_unit_meter_rows(int x, int top, int hp, int maxhp)
{
    if (x < 6 || x >= 234 || maxhp <= 0 || (u32)maxhp > UINT32_MAX / 100u ||
        (hp > 0 && (u32)hp > UINT32_MAX / 100u) || top < -4 || top > 160)
        return 0;
    u32 scaled = hp > 0 ? (u32)hp * 100u : 0;
    u32 maximum = (u32)maxhp;
    unsigned band = scaled >= 66 * maximum ? 2 : scaled >= 33 * maximum;
    unsigned fill = scaled >= 85 * maximum ? 4 : scaled >= 62 * maximum ? 3 :
                    scaled >= 39 * maximum ? 2 : scaled > 0;
    gfx_frontier_unit_vitals_rows(x - 6, top, band, fill);
    return 1;
}

/* The meter of a selected unit that the fast meter refused: rows cut by
 * the field, or shield and energy bars. Rare, so it stays out of IWRAM. */
static void __attribute__((noinline))
frontier_unit_vitals_cut(const Unit *q, int x, int y)
{
    int maxenergy, energy = sc64_unit_energy(q, &maxenergy);
    if (maxenergy <= 0 && sc64_actor_max_shields(q->type, 0) <= 0 &&
        frontier_unit_meter_rows(x, y + 7, q->hp, q->maxhp)) return;
    draw_actor_vitals(x, y + 7, 12, q->hp, q->maxhp, 0, sc64_actor_max_shields(q->type, 0),
                      energy, maxenergy);
}

/* Units other than fighters and workers, through the general painter. */
static void __attribute__((noinline))
frontier_draw_other_unit(Unit *q)
{
    draw_unit_with_images(q, 0, 0, 0, 0);
}

static void FRONTIER_PASS
frontier_draw_unit_spot(Unit *q, int x, int y)
{
    int hostile = q->owner != SIDE;
    if (!IS_WORKER(q->type) && q->type != U_MARINE) {
        frontier_draw_other_unit(q);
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
    frontier_unit_vitals_cut(q, x, y);
}

static void FRONTIER_PASS
frontier_draw_units(void)
{
    /* Static, in EWRAM: the IWRAM stack keeps its reserve. */
    static FrontierUnitSpot spot[MAX_UNITS];
    int n = frontier_unit_gather(spot);
    for (int k = 0; k < n; k++) {
        const Unit *q = &u[spot[k].slot];
        if (!q->selected) continue;
        int x = spot[k].x, y = spot[k].y + 2;
        /* The fast ring declines rows cut by the field; draw those rows only. */
        if (y - 3 < 12 || y + 3 >= 120) gfx_frontier_unit_ring_rows(x, y, selection_color(q->owner));
        else gfx_frontier_unit_ring(x, y, selection_color(q->owner));
    }
    for (int k = 0; k < n; k++) {
#ifdef FRONTIER_FIELD_MARKING
        /* Ring, body, legs, cargo mark and meter of one unit. */
        frontier_field_mark(spot[k].x - 9, spot[k].y - 9, spot[k].x + 10, spot[k].y + 16);
#endif
        frontier_draw_unit_spot(&u[spot[k].slot], spot[k].x, spot[k].y);
    }
}
