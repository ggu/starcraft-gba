/* SPDX-License-Identifier: GPL-3.0-or-later */
static void frontier_command_invalidate(void);
static u8 frontier_panel_clean[2], frontier_panel_reused;

static void frontier_minimap_panel_note(int x, int y)
{
    if ((unsigned)(x - 197) >= 24u || (unsigned)(y - 129) >= 24u) {
        frontier_panel_clean[gfx_backbuffer_index()] = 0;
        if ((unsigned)(x - 181) >= 56u || (unsigned)(y - 124) >= 34u)
            frontier_command_invalidate();
    }
}

static void frontier_minimap_panel_draw(void)
{
    /* Standalone Skirmish still uses a partially transparent scalar
     * terrain overlay, so it always needs the original panel reset. */
#ifdef SC_FRONTIER_FACTION
    if (!frontier_panel_reused)
#endif
    {
        gfx_rect(181, 124, 56, 34, C_BLACK);
        gfx_frame(181, 124, 56, 34, C_EDGE);
    }
    frontier_panel_reused = 0;
    frontier_panel_clean[gfx_backbuffer_index()] = 1;
}
