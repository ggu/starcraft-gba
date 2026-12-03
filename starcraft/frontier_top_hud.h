/* SPDX-License-Identifier: GPL-3.0-or-later */
#if !defined(SC_ORIGINAL_SKIRMISH) || !defined(SC_FRONTIER_WORLD_CLEAR) || \
    defined(SC64_IMPORTED_MISSION) || defined(SC64_HUD_ICONS) || defined(SC64_RACES)
#error "Frontier resource-band reuse requires the standalone renderer"
#endif
/* Only ordinary play publishes a reusable band. A title clear changes
 * the page generation and transition overlays never publish a key. */
static struct {
    u32 generation;
    int minerals, gas, used, limit;
    int valid;
} frontier_top_hud_pages[2];

static void
frontier_draw_hud_resources(void)
{
    u8 page = gfx_backbuffer_index();
    u8 other = (u8)(page ^ 1);
    int used = supply_used / 2;
    int cap = sc64_supply_limit(supply_cap) / 2;
    if (screen == SCREEN_PLAY && frontier_top_hud_pages[page].valid &&
        frontier_top_hud_pages[page].generation == gfx_clear_generation(page) &&
        frontier_top_hud_pages[page].minerals == minerals &&
        frontier_top_hud_pages[page].gas == gas &&
        frontier_top_hud_pages[page].used == used &&
        frontier_top_hud_pages[page].limit == cap) {
        return;
    }
    if (screen == SCREEN_PLAY && frontier_top_hud_pages[other].valid &&
        frontier_top_hud_pages[other].generation == gfx_clear_generation(other) &&
        frontier_top_hud_pages[other].minerals == minerals &&
        frontier_top_hud_pages[other].gas == gas &&
        frontier_top_hud_pages[other].used == used &&
        frontier_top_hud_pages[other].limit == cap) {
        gfx_copy_band_from_front(0, 12);
    } else draw_hud_resources();
    frontier_top_hud_pages[page].generation = gfx_clear_generation(page);
    frontier_top_hud_pages[page].minerals = minerals;
    frontier_top_hud_pages[page].gas = gas;
    frontier_top_hud_pages[page].used = used;
    frontier_top_hud_pages[page].limit = cap;
    frontier_top_hud_pages[page].valid = screen == SCREEN_PLAY;
}
