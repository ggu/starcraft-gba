/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Host render trace for Frontier: replays a controller tape through the
 * same game_update()/game_render() loop as common/main.c and prints one
 * line per update with a hash of the presented page's palette indices and
 * of its displayed RGB frame. Two builds of the renderer produce identical
 * traces when every presented frame is pixel-identical.
 *
 * Input (stdin): "END" then lines of "TICK MASK", the held-key mask from
 * that update on, in increasing tick order. Output: "update screen frame
 * page_hash rgb_hash" and the menu, mode, box,
 * selected building, selected units and camera per update, after the update's frame is presented,
 * then the live buildings, those under construction, the minerals left,
 * the static objects shown, the page drawn, and whether a toast, a death
 * effect over a building, or an effect at the field's edge was shown,
 * and the map.
 * tools/frontier_render_trace.py builds tapes and compares two traces. */
#include <stdio.h>
#include <stdlib.h>
#ifdef FRONTIER_TRACE_GAME
#include FRONTIER_TRACE_GAME /* another tree's game, for base comparisons */
#else
#include "../starcraft/game.c"
#endif

static u32 trace_hash(const void *data, size_t bytes, u32 h)
{
    const u8 *p = data;
    while (bytes--) {
        h ^= *p++;
        h *= 16777619u;
    }
    return h;
}

/* Static-object state behind the frame, for the coverage summary: live
 * buildings, those under construction, minerals left, and the buildings
 * and minerals the static pass would draw (in view and seen). */
static void trace_static_state(int *alive, int *building, int *minerals, int *shown)
{
    *alive = *building = *minerals = *shown = 0;
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        if (!b[i].alive) continue;
        ++*alive;
        *building += b[i].under_construction != 0;
        int x = b[i].x - camx, y = b[i].y - camy + 12;
        if (building_art_in_view(&b[i], x, y) &&
            (b[i].owner == SIDE || currently_visible(b[i].x, b[i].y))) ++*shown;
    }
    for (int i = 0; i < MAX_MINERALS; ++i) {
        if (m[i].amount <= 0) continue;
        ++*minerals;
        int x = m[i].x - camx, y = m[i].y - camy + 12;
        if (mineral_in_view(&m[i], x, y) && currently_visible(m[i].x, m[i].y)) ++*shown;
    }
}

/* Effects the field cache marks, for the coverage summary: a toast
 * shown, a death effect over a building's art, and a weapon or death
 * effect within twelve rows of the field's top or bottom edge. */
static void trace_effect_state(int *toast, int *on_building, int *at_edge)
{
    u32 now = death_vfx_now();
    *toast = toast_timer && toast_id >= 0;
    *on_building = *at_edge = 0;
    for (int i = 0; i < SC64_DEATH_VFX_POOL; ++i) {
        const Sc64DeathVfx *e = &death_vfx[i];
        if (!e->style || sc64_death_vfx_age_su(e->birth, now) >= e->total_su) continue;
        int x = e->x - camx, y = e->y - camy + 12;
        if (x < -16 || x > 256) continue;
        if ((y > -8 && y < 24) || (y > 108 && y < 140)) *at_edge = 1;
        for (int k = 0; k < MAX_BUILDINGS; ++k)
            if (b[k].alive && e->x >= b[k].x - 17 && e->x <= b[k].x + 17 &&
                e->y >= b[k].y - 14 && e->y <= b[k].y + 11) *on_building = 1;
    }
    for (int i = 0; i < MAX_TRACERS; ++i) {
        if (!tracers[i].life) continue;
        int y0 = tracers[i].y0 - camy + 12, y1 = tracers[i].y1 - camy + 12;
        int x0 = tracers[i].x0 - camx, x1 = tracers[i].x1 - camx;
        if ((x0 > -16 && x0 < 256 && ((y0 > -8 && y0 < 24) || (y0 > 108 && y0 < 140))) ||
            (x1 > -16 && x1 < 256 && ((y1 > -8 && y1 < 24) || (y1 > 108 && y1 < 140)))) *at_edge = 1;
    }
}

int main(void)
{
    static u16 rgb[240 * 160];
    static u8 page[240 * 160];
    long end, tick, mask, next_tick = -1, next_mask = 0;
    if (scanf("%ld", &end) != 1 || end < 0) return 2;
    if (scanf("%ld %ld", &next_tick, &next_mask) != 2) next_tick = -1;
    gba_init();
    game_init();
    u16 held = 0, previous = 0;
    for (tick = 0; tick <= end; ++tick) {
        while (next_tick == tick) {
            held = (u16)next_mask;
            if (scanf("%ld %ld", &next_tick, &mask) != 2) next_tick = -1;
            else next_mask = mask;
        }
        game_update(held, (u16)(held & ~previous));
        previous = held;
        audio_update();
        game_render();
        for (int y = 0; y < 160; ++y)
            for (int x = 0; x < 240; ++x) page[y * 240 + x] = gfx_test_pixel(x, y);
        gfx_host_frame_rgb(rgb);
        int alive, building, minerals, shown;
        trace_static_state(&alive, &building, &minerals, &shown);
        int toast, on_building, at_edge;
        trace_effect_state(&toast, &on_building, &at_edge);
        printf("%ld %d %d %08x %08x %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", tick, screen, frame,
               trace_hash(page, sizeof page, 2166136261u), trace_hash(rgb, sizeof rgb, 2166136261u),
               menu_open, mode, box_state, selected_building, selected_count(), camx, camy,
               alive, building, minerals, shown, gfx_backbuffer_index(), toast, on_building, at_edge,
               (int)original_skirmish_map);
    }
#ifdef FRONTIER_COMMAND_PATCH_COUNTS
    fprintf(stderr, "command band: %u patched, %u full redraws\n",
            frontier_command_patch_count, frontier_command_redraw_count);
#endif
#ifdef FRONTIER_FIELD_MARKING
    fprintf(stderr, "field background: %u full (%u over the cell limit), %u restored, %lu cells restored\n",
            frontier_field_full_count, frontier_field_limit_count, frontier_field_still_count,
            frontier_field_restored_cells);
#endif
    return 0;
}
