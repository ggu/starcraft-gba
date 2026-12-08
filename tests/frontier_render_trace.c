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
 * the static objects shown and the page drawn.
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
        printf("%ld %d %d %08x %08x %d %d %d %d %d %d %d %d %d %d %d %d\n", tick, screen, frame,
               trace_hash(page, sizeof page, 2166136261u), trace_hash(rgb, sizeof rgb, 2166136261u),
               menu_open, mode, box_state, selected_building, selected_count(), camx, camy,
               alive, building, minerals, shown, gfx_backbuffer_index());
    }
#ifdef FRONTIER_COMMAND_PATCH_COUNTS
    fprintf(stderr, "command band: %u patched, %u full redraws\n",
            frontier_command_patch_count, frontier_command_redraw_count);
#endif
    return 0;
}
