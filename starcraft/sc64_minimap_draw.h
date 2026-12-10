/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The minimap pass of the shared renderer. Included by game.c. */
static void FRONTIER_HOT
sc64_minimap_dot(int x, int y, u8 color)
{
#ifdef SC_ORIGINAL_SKIRMISH
    if (frontier_minimap_raster_dot(x, y, color)) return;
#endif
    gfx_pixel(x, y, color);
#ifdef SC_FRONTIER_COMMAND_REUSE
    frontier_minimap_panel_note(x, y);
#endif
#ifdef SC64_MINIMAP_RASTER_ACTIVE
    /* A mark outside the 24x24 map lands on the cached panel, which only a
     * band restore clears; the per-frame panel fill used to do that. */
    if ((unsigned)(x - 197) >= 24u || (unsigned)(y - 129) >= 24u)
        sc64_hud_bottom_band_invalidate();
#endif
}

#if defined(SC_ORIGINAL_SKIRMISH) && defined(SC64_SKIRMISH) && !defined(SC64_IMPORTED_MISSION) && \
    !defined(SC64_RACES) && \
    !defined(SC64_T4_RUNTIME) && !defined(SC64_ZP_CAMPAIGN_ACTORS) && !defined(SC64_P7_OBSERVER_ENABLED) && \
    !defined(SC64_Z8_RUNTIME) && !defined(SC64_T6_RUNTIME) && !defined(SC64_P6_COMBAT_ENABLED)
#define FRONTIER_MINIMAP_DOTS 1
#if defined(SC_FRONTIER_MINIMAP_HALF_RATE) && defined(SC_FRONTIER_FACTION)
#define FRONTIER_MINIMAP_HALF_RATE 1
#endif
_Static_assert(WORLD_W == 1024 && WORLD_H == 1024, "Frontier minimap dots scale by 3/128");
/* An in-world position lands inside the 24-pixel map: x * 24 / 1024 is
 * x * 3 >> 7 for 0 <= x < 1024. Other positions take the general dot. */
static inline void
frontier_minimap_mark(u8 *raster, int x, int y, u8 color)
{
    if ((unsigned)x < WORLD_W && (unsigned)y < WORLD_H) {
        raster[((unsigned)y * 3u >> 7) * 24u + ((unsigned)x * 3u >> 7)] = color;
        return;
    }
    sc64_minimap_dot(197 + x * 24 / WORLD_W, 129 + y * 24 / WORLD_H, color);
}

/* The buildings, then the units, of the general dot loops below, with the
 * same filters in the same order, written straight into the raster. */
/* The minimap's per-frame work on the Frontier cartridges, so it runs from
 * IWRAM; draw_minimap() itself is now only dispatch and stays in ROM. */
static void FRONTIER_HOT __attribute__((noinline))
frontier_minimap_dots(void)
{
    u8 *raster = (u8 *)frontier_minimap_raster;
    const Building *q = b;
    for (int i = 0; i < MAX_BUILDINGS; ++i, ++q) {
        if (!q->alive) continue;
        int x = q->x, y = q->y;
        if (q->owner != SIDE &&
            ((unsigned)x >= WORLD_W || (unsigned)y >= WORLD_H ||
             !visible_cell((unsigned)x >> 4, (unsigned)y >> 4))) continue;
        frontier_minimap_mark(raster, x, y, owner_color(q->owner));
    }
    const Unit *p = u;
    for (int i = 0; i < MAX_UNITS; ++i, ++p) {
        if (!p->alive || SC64_TRANSPORT_LOADED(p) || SC64_SCARAB_HIDDEN(p)) continue;
        int x = p->x, y = p->y;
        if (p->owner != SIDE &&
            ((unsigned)x >= WORLD_W || (unsigned)y >= WORLD_H ||
             !visible_cell((unsigned)x >> 4, (unsigned)y >> 4))) continue;
        frontier_minimap_mark(raster, x, y, owner_color(p->owner));
    }
}
#endif

static void
draw_minimap(void)
{
#if defined(SC64_IMPORTED_MISSION) || defined(SC_ORIGINAL_SKIRMISH)
    int x, y, i;
    enum { map_size = 24 };
    const int map_x = 197, map_y = 129;
#else
    int row, col, x, y, i;
#endif
#ifndef SC64_MINIMAP_RASTER_ACTIVE
#ifdef SC_FRONTIER_COMMAND_REUSE
    frontier_minimap_panel_draw();
#else
    gfx_rect(181, 124, 56, 34, C_BLACK);
    gfx_frame(181, 124, 56, 34, C_EDGE);
#endif
#endif
#ifdef SC64_IMPORTED_MISSION
#ifdef SC64_MINIMAP_RASTER_ACTIVE
    /* Every map pixel is replaced, including marks left on this page. */
    gfx_blit_opaque(map_x, map_y, 24, 24, sc64_minimap_raster);
#else
#ifdef SC64_TILE_RENDERER
    if (gfx_tile_active()) {
        /* The panel fill above already marked these tiles; store the same
         * colors straight into the linear software layer. */
        u8 *panel = gfx_tile_buffer_pixels() + map_y * 240 + map_x;
        for (int row = 0; row < 24; row++, panel += 240)
            for (int col = 0; col < 24; col++) {
                int cell = row * 24 + col;
                if (sc64_minimap_visible[cell]) panel[col] = C_GRASS;
                else if (sc64_minimap_explored[cell]) panel[col] = C_FOG;
            }
    } else
#endif
    sc64_minimap_draw_terrain(map_x, map_y,
                              sc64_minimap_visible, sc64_minimap_explored);
#endif
#elif defined(SC_ORIGINAL_SKIRMISH)
#ifdef FRONTIER_MINIMAP_HALF_RATE
    /* Measurement only, off by default: the map and its dots refresh on
     * every other frame, so the picture lags by up to one update. */
    static u8 minimap_phase;
    int minimap_refresh = (minimap_phase ^= 1u) != 0;
    if (minimap_refresh)
#endif
#if defined(SC_FRONTIER_FOG_SIGNAL) && !defined(FRONTIER_MINIMAP_HALF_RATE)
    frontier_minimap_fog_gather();
#else
    frontier_minimap_gather();
#endif
#else
    /* Neighboring tiles of the same shade can be painted together.
     * Unexplored tiles leave the panel's background and frame intact. */
    for (row = 0; row < MAP_ROWS; row++) {
        int start = 0, shade = -1;
        for (col = 0; col <= MAP_COLS; col++) {
            int next = -1;
            if (col < MAP_COLS && cell_explored(col, row))
                next = SC64_GRID_GET(visible, col + row * MAP_COLS) ? C_GRASS : C_FOG;
            if (next == shade)
                continue;
            if (shade >= 0)
                gfx_rect(185 + start * 2, 126 + row * 2, (col - start) * 2, 2, (u8)shade);
            start = col;
            shade = next;
        }
    }
#endif
#ifdef FRONTIER_MINIMAP_DOTS
    (void)i; (void)x; (void)y;
#ifdef FRONTIER_MINIMAP_HALF_RATE
    if (minimap_refresh)
#endif
    frontier_minimap_dots();
#else
    /* The minimap rejects off-map enemies before reading the visibility grid. */
    for (i = 0; i < MAX_BUILDINGS; i++) {
	if (!b[i].alive) continue;
	if (b[i].owner != SIDE &&
	    (b[i].x < 0 || b[i].y < 0 || b[i].x >= WORLD_W || b[i].y >= WORLD_H ||
	     !visible_cell((unsigned)b[i].x >> 4, (unsigned)b[i].y >> 4))) continue;
#if defined(SC64_T4_RUNTIME) || defined(SC64_ZP_CAMPAIGN_ACTORS)
        if (sc64_game_building_actor_flags(b[i].type) &&
            !(sc64_game_building_actor_flags(b[i].type) & SC64_GAME_ACTOR_DRAWABLE)) continue;
#endif
#if defined(SC64_IMPORTED_MISSION) || defined(SC_ORIGINAL_SKIRMISH)
	    x = map_x +
#ifdef SC64_RACES
        sc64_minimap_pixel(b[i].x,MAP_COLS)
#else
        b[i].x * map_size / WORLD_W
#endif
        ;
	    y = map_y +
#ifdef SC64_RACES
        sc64_minimap_pixel(b[i].y,MAP_ROWS)
#else
        b[i].y * map_size / WORLD_H
#endif
        ;
#else
	    x = 185 + b[i].x / 8;
	    y = 126 + b[i].y / 8;
#endif
	    sc64_minimap_dot(x, y,
#if defined(SC64_SKIRMISH) || defined(SC64_RACES)
                owner_color(b[i].owner)
#else
                b[i].owner == SIDE ? C_TERRAN : C_RED
#endif
                );
	}
    for (i = 0; i < MAX_UNITS; i++)
	{
	if (!u[i].alive || SC64_TRANSPORT_LOADED(&u[i]) || SC64_SCARAB_HIDDEN(&u[i])) continue;
	if (u[i].owner != SIDE &&
	    (u[i].x < 0 || u[i].y < 0 || u[i].x >= WORLD_W || u[i].y >= WORLD_H ||
	     !visible_cell((unsigned)u[i].x >> 4, (unsigned)u[i].y >> 4))) continue;
#ifdef SC64_P7_OBSERVER_ENABLED
#ifdef SC64_P7_ARBITER_CLOAK_CACHE_ENABLED
        if (u[i].owner != SIDE &&
            !sc64_p7_observer_target_revealed_to(i,7,SIDE)) continue;
#else
        if (race_p7_active() && u[i].owner != SIDE && u[i].raw_type == 84 &&
            !sc64_p7_observer_detector_sees(i,7,SIDE)) continue;
#endif
#endif
#ifdef SC64_Z8_RUNTIME
        if (u[i].owner != SIDE && race_z8_unit_hidden_from_side(i)) continue;
#endif
        /* Ungated calls (sc64_custom_game_gates.h): an inline race_mode test
         * in this per-unit loop slows the frame in campaign missions. */
#ifdef SC64_T6_RUNTIME
        if ((race_t6_unit_burrowed)(i)) continue;
#endif
#ifdef SC64_P6_COMBAT_ENABLED
        if ((race_p6_combat_unit_burrowed)(i)) continue;
#endif
#if defined(SC64_T4_RUNTIME) || defined(SC64_ZP_CAMPAIGN_ACTORS)
        if (sc64_game_unit_has_flag(u[i].type, SC64_GAME_ACTOR_HIDDEN) ||
            SC64_CARRIER_STATE_HIDDEN(&u[i]) ||
            (sc64_game_unit_actor_flags(u[i].type) &&
             !(sc64_game_unit_actor_flags(u[i].type) & SC64_GAME_ACTOR_DRAWABLE))) continue;
#endif
#if defined(SC64_IMPORTED_MISSION) || defined(SC_ORIGINAL_SKIRMISH)
	    x = map_x +
#ifdef SC64_RACES
        sc64_minimap_pixel(u[i].x,MAP_COLS)
#else
        u[i].x * map_size / WORLD_W
#endif
        ;
	    y = map_y +
#ifdef SC64_RACES
        sc64_minimap_pixel(u[i].y,MAP_ROWS)
#else
        u[i].y * map_size / WORLD_H
#endif
        ;
#else
	    x = 185 + u[i].x / 8;
	    y = 126 + u[i].y / 8;
#endif
	    sc64_minimap_dot(x, y,
#if defined(SC64_SKIRMISH) || defined(SC64_RACES)
                owner_color(u[i].owner)
#else
                u[i].owner == SIDE ? C_WHITE : C_RED
#endif
                );
	}
#endif
#if defined(SC64_IMPORTED_MISSION) || defined(SC_ORIGINAL_SKIRMISH)
	{
#ifdef SC_ORIGINAL_SKIRMISH
            frontier_minimap_transfer(map_x, map_y);
#endif
	    int vx = map_x +
#ifdef SC64_RACES
        sc64_minimap_pixel(camx,MAP_COLS)
#else
        camx * map_size / WORLD_W
#endif
        ;
	    int vy = map_y +
#ifdef SC64_RACES
        sc64_minimap_pixel(camy,MAP_ROWS)
#else
        camy * map_size / WORLD_H
#endif
        ;
	    int vw = (240 * map_size + WORLD_W - 1) / WORLD_W;
	    int vh = (108 * map_size + WORLD_H - 1) / WORLD_H;
	    gfx_frame(vx, vy, vw, vh, C_HIGHLIGHT);
#ifdef SC64_MINIMAP_RASTER_ACTIVE
	    if (vx < map_x || vy < map_y || vx + vw > map_x + map_size ||
	        vy + vh > map_y + map_size)
	        sc64_hud_bottom_band_invalidate();
#endif
	}
#else
	gfx_frame(185 + camx / 8, 126 + camy / 8, 30, 14, C_HIGHLIGHT);
#endif
#ifdef SC64_T4_SCENARIO_RUNTIME
    if (race_t4_active() && screen == SCREEN_PLAY && !won && !lost &&
        race_t4.ping_ticks) {
        int px = sc64_minimap_pixel(race_t4.ping_x, MAP_COLS);
        int py = sc64_minimap_pixel(race_t4.ping_y, MAP_ROWS);
        unsigned radius = (race_t4.ping_ticks & 8u) ? 1u : 2u;
        if (px >= 0 && px < map_size && py >= 0 && py < map_size) {
            /* The cross pulses between two radii. Clip to the 24x24 map, not
             * merely the containing panel, so edge pings cannot paint its
             * frame or neighboring HUD. */
            for (int offset = -(int)radius; offset <= (int)radius; ++offset) {
                int ax = px + offset, ay = py + offset;
                if (ax >= 0 && ax < map_size)
                    gfx_pixel(map_x + ax, map_y + py, C_GOLD);
                if (ay >= 0 && ay < map_size)
                    gfx_pixel(map_x + px, map_y + ay, C_GOLD);
            }
            gfx_pixel(map_x + px, map_y + py, C_WHITE);
        }
    }
#endif
}
