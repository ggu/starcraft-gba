/* SPDX-License-Identifier: GPL-3.0-or-later */
#if !defined(SC_ORIGINAL_SKIRMISH) || !defined(SC_DEFAULT_UI) || defined(SC64_IMPORTED_MISSION) || \
    defined(SC64_TILE_RENDERER)
#error "Frontier command-list reuse requires the original field UI in Mode 4"
#endif
/* The open command list is an opaque panel drawn over the map on every
 * frame. Its pixels depend only on the row count, the cursor and each
 * row's state and cost, so the first drawing of a key is copied into the
 * OBJ tile VRAM, which Frontier leaves unused, and later frames with the
 * same key copy it back in its place in the drawing order. */
enum { FRONTIER_MENU_TOP = 14 };
#define FRONTIER_MENU_CACHE ((u16 *)(void *)GBA_VRAM_SCRATCH)
_Static_assert(130 * (6 + MENU_COUNT * 9) <= GBA_VRAM_SCRATCH_BYTES,
               "the command list does not fit the OBJ tile VRAM");

static struct {
    u8 valid, count, cursor;
    u8 state[MENU_COUNT];
    u16 cost[MENU_COUNT];
} frontier_menu_cache;

static void
frontier_draw_command_menu(void)
{
    int count = frontier_menu_count(ui_worker), same;
    /* field_ui_draw_command_menu() widens the panel for the build rows. */
    int wide = count > MENU_STOP + 1;
    int x = wide ? 108 : 118, w = wide ? 130 : 120, h = 6 + count * 9;
    u8 state[MENU_COUNT];
    u16 cost[MENU_COUNT];
    for (int i = 0; i < count; i++) {
        int value;
        state[i] = (u8)ui_command_state(i, &value);
        cost[i] = (u16)value;
    }
    same = frontier_menu_cache.valid && frontier_menu_cache.count == count &&
           frontier_menu_cache.cursor == menu_cursor &&
           memcmp(frontier_menu_cache.state, state, (size_t)count) == 0 &&
           memcmp(frontier_menu_cache.cost, cost, (size_t)count * sizeof(*cost)) == 0;
    if (same && gfx_blit_rect16(x, FRONTIER_MENU_TOP, w, h, FRONTIER_MENU_CACHE)) return;
    field_ui_draw_command_menu();
    frontier_menu_cache.valid = (u8)gfx_read_rect16(x, FRONTIER_MENU_TOP, w, h, FRONTIER_MENU_CACHE);
    frontier_menu_cache.count = (u8)count;
    frontier_menu_cache.cursor = (u8)menu_cursor;
    memcpy(frontier_menu_cache.state, state, (size_t)count);
    memcpy(frontier_menu_cache.cost, cost, (size_t)count * sizeof(*cost));
}
