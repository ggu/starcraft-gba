/* SPDX-License-Identifier: GPL-3.0-or-later */
#if !defined(SC_ORIGINAL_SKIRMISH) || !defined(SC_DEFAULT_UI) || \
    defined(SC64_IMPORTED_MISSION) || defined(SC_COMMAND_RING)
#error "Frontier command-band reuse requires the original field UI"
#endif

enum { FRONTIER_COMMAND_KEY_WORDS = 18 };

static void
frontier_command_key(int key[FRONTIER_COMMAND_KEY_WORDS])
{
#ifdef SC_FRONTIER_FACTION
    key[0] = frontier_owner_faction(SIDE);
#endif
    if (box_state == 2) {
        key[1] = 1;
        return;
    }
    if (menu_open) {
        key[1] = 2;
        key[2] = menu_cursor;
        key[3] = ui_command_state(menu_cursor, &key[4]);
        if (key[3] == UI_SITE_MINERALS) {
            key[5] = minerals;
            key[6] = gas < 100;
        } else if (key[3] == UI_SITE_TECH) {
            key[5] = (ui_built >> B_ENG_BAY) & 1;
            key[6] = menu_cursor == MENU_WEAPONS ? weapons_research != 0 : armor_research != 0;
        }
        return;
    }
    key[2] = ui_action;
    key[3] = mode;
    if (mode == MODE_BUILD) {
        key[1] = 3;
        key[4] = menu;
        key[5] = ui_site;
        if (ui_site == UI_SITE_MINERALS) key[6] = minerals;
    } else if (mode == MODE_MOVE || mode == MODE_ATTACK) {
        key[1] = 4;
        key[4] = ui_selected;
    } else if (selected_building >= 0 && b[selected_building].alive) {
        const Building *q = &b[selected_building];
        key[1] = 5;
        key[4] = q->type;
        key[5] = q->hp;
        key[6] = q->maxhp;
        key[7] = q->under_construction != 0;
        if (q->under_construction) key[8] = q->build_progress;
        else if (q->type == B_COMMAND || q->type == B_BARRACKS) {
            int next = ui_next_product(q->type);
            key[8] = next;
            key[9] = minerals < unit_cost(next);
            key[10] = gas < unit_gas_cost(next);
            key[11] = q->queue_progress;
            key[12] = q->queue_count;
            for (int i = 0; i < q->queue_count; ++i)
                key[13 + i] = q->queue[(q->queue_head + i) % 5];
        } else if (q->type == B_ENG_BAY) {
            key[8] = weapons_level;
            key[9] = weapons_research;
            key[10] = armor_level;
            key[11] = armor_research;
        }
    } else if (ui_selected) {
        key[1] = 6;
        key[4] = ui_selected;
        int first = -1;
#ifndef SC64_FIELD_CURSOR_QUERY_REFERENCE
        if (ui_group_valid) {
            /* field_ui_refresh() summed the same units this frame. */
            first = ui_group_first;
            for (int t = 0; t <= U_MEDIC; ++t) key[5 + t] = ui_group_types[t];
            key[9] = ui_group_hp;
            key[10] = ui_group_maxhp;
        } else
#endif
        for (int i = 0; i < MAX_UNITS; ++i)
            if (u[i].alive && u[i].selected) {
                if (first < 0) first = i;
                if ((unsigned)u[i].type <= U_MEDIC) key[5 + u[i].type]++;
                key[9] += u[i].hp;
                key[10] += u[i].maxhp;
            }
        if (first < 0) return;
        key[11] = u[first].type;
        if (ui_selected == 1) {
            key[12] = weapons_level;
            key[13] = armor_level;
            key[14] = u[first].order;
        }
    } else {
        key[1] = 7;
        key[4] = frame / 30;
    }
}

static struct {
    int key[FRONTIER_COMMAND_KEY_WORDS];
    u32 generation;
    int valid;
} frontier_command_pages[2];

/* Group composition is stable across the order menu and targeting modes.
 * Keep the band if a temporary pane would replace the last copy. */
enum { FRONTIER_GROUP_TOP = 120, FRONTIER_GROUP_ROWS = 40 };
static _Alignas(u32) u8 frontier_group_band[240 * FRONTIER_GROUP_ROWS];
static int frontier_group_key[FRONTIER_COMMAND_KEY_WORDS];
static u8 frontier_group_panel_clean;

static int
frontier_group_matches(const int *key, const int *prior)
{
    return key[1] == 6 && key[4] > 1 && prior[1] == 6 &&
           key[0] == prior[0] && key[3] == prior[3] &&
           memcmp(key + 4, prior + 4, 5 * sizeof(*key)) == 0 &&
           key[11] == prior[11];
}

/* Characters gfx_num() and ui_num_right() draw for a value. */
static int
frontier_command_digits(int value)
{
    int n = value < 0;
    unsigned v = value < 0 ? 0u - (unsigned)value : (unsigned)value;
    do { ++n; v /= 10; } while (v);
    return n;
}

/* A panel whose key differs from the prior one only in values drawn in
 * their own cells can be patched: each cell is cleared to the band fill
 * and redrawn exactly as field_ui_draw_hud() draws it. Every other field
 * of the key fixes the layout and must match. Cells never overlap
 * another element of the same layout, and all lie left of x = 180, away
 * from the minimap panel. Kinds: 3 placement, 4 order target, 5 structure,
 * 6 units, 7 idle; menus and box selection always redraw. */
static int
frontier_command_patchable(const int *key, const int *prior)
{
    if (frontier_group_matches(key, prior)) return 1;
    if (key[0] != prior[0] || key[1] != prior[1] || key[3] != prior[3]) return 0;
    switch (key[1]) {
    case 3:
        return key[4] == prior[4];
    case 4:
        return key[4] >= 0 && prior[4] >= 0 && frontier_command_digits(key[4]) <= 3 &&
               frontier_command_digits(prior[4]) <= 3;
    case 5:
        if (key[4] != prior[4] || key[7] != prior[7] ||
            frontier_command_digits(key[5]) > 4 || frontier_command_digits(prior[5]) > 4 ||
            key[5] < 0 || prior[5] < 0)
            return 0;
        if (key[7]) return 1;
        if (key[4] == B_COMMAND || key[4] == B_BARRACKS)
            return key[8] == prior[8];
        /* Research and levels redraw; depots and refineries show no values. */
        return memcmp(key + 8, prior + 8, 4 * sizeof(*key)) == 0;
    case 6:
        return key[4] == 1 && prior[4] == 1 && key[11] == prior[11] &&
               memcmp(key + 5, prior + 5, 4 * sizeof(*key)) == 0 &&
               memcmp(key + 12, prior + 12, 3 * sizeof(*key)) == 0 &&
               key[9] >= 0 && prior[9] >= 0 &&
               frontier_command_digits(key[9]) <= 3 && frontier_command_digits(prior[9]) <= 3;
    case 7:
        return 1;
    }
    return 0;
}

static void
frontier_command_clear(int x, int y, int w)
{
    gfx_rect(x, y, w, 7, C_PANEL);
}

#ifdef GBA_HOST
#define FRONTIER_COMMAND_PATCH_COUNTS 1
static unsigned frontier_command_patch_count, frontier_command_redraw_count;
#endif

static void
frontier_command_patch(const int *key, const int *prior)
{
    int hint = key[2] != prior[2];
#ifdef GBA_HOST
    frontier_command_patch_count += memcmp(key, prior, FRONTIER_COMMAND_KEY_WORDS * sizeof(*key)) != 0;
#endif
    if (key[1] == 6 && key[4] > 1) {
        if (key[9] != prior[9] || key[10] != prior[10])
            gfx_bar(50, 127, 60, 3, key[9], key[10], C_GREEN, C_RED_DARK);
    } else if (key[1] == 6) {
        if (key[9] != prior[9] || key[10] != prior[10]) {
            int wide = frontier_command_digits(key[9]);
            if (frontier_command_digits(prior[9]) > wide) wide = frontier_command_digits(prior[9]);
            gfx_bar(30, 136, 50, 3, key[9], key[10], C_GREEN, C_RED_DARK);
            frontier_command_clear(84, 134, wide * 6 - 1);
            gfx_num(84, 134, key[9], C_GREEN);
        }
    } else if (key[1] == 7) {
        if (key[4] != prior[4]) {
            int seconds = frame / 30;
            char clock[6] = {(char)('0' + seconds / 600 % 10), (char)('0' + seconds / 60 % 10), ':',
                             (char)('0' + seconds / 10 % 6), (char)('0' + seconds % 10), 0};
            frontier_command_clear(30, 136, 29);
            gfx_text(30, 136, clock, C_WHITE);
        }
    } else if (key[1] == 4) {
        if (key[4] != prior[4]) {
            int wide = frontier_command_digits(key[4]);
            if (frontier_command_digits(prior[4]) > wide) wide = frontier_command_digits(prior[4]);
            frontier_command_clear(30, 136, wide * 6 - 1);
            gfx_num(30, 136, key[4], C_WHITE);
        }
    } else if (key[1] == 3) {
        if (key[5] != prior[5] || key[6] != prior[6]) {
            frontier_command_clear(30, 136, 150);
            ui_status(30, 136, ui_site, menu);
        }
    } else if (key[1] == 5) {
        const Building *q = &b[selected_building];
        if (key[5] != prior[5] || key[6] != prior[6]) {
            int wide = frontier_command_digits(key[5]);
            if (frontier_command_digits(prior[5]) > wide) wide = frontier_command_digits(prior[5]);
            gfx_bar(124, 127, 54, 3, q->hp, q->maxhp, C_GREEN, C_RED_DARK);
            frontier_command_clear(179 - wide * 6, 134, wide * 6 - 1);
            ui_num_right(178, 134, q->hp, C_GREEN);
        }
        if (key[7]) {
            /* The cancel offer is not part of the key: redraw it as a full
             * redraw would. */
            frontier_command_clear(98, 136, 47);
            if (paid_refinery_cancel_available(q))
                gfx_text(98, 136, "L CANCEL", C_GOLD);
            if (key[8] != prior[8])
                gfx_bar(30, 145, 148, 2, q->build_progress, building_build_time(q->type), C_GOLD, C_SHADOW);
        } else if (key[4] == B_COMMAND || key[4] == B_BARRACKS) {
            enum { SLOT = 11, PITCH = 12, SLOTS_X = 30, SLOTS_Y = 134, BAR_Y = 145 };
            int next = key[8];
            if (memcmp(key + 12, prior + 12, 6 * sizeof(*key)) != 0) {
                gfx_rect(SLOTS_X, SLOTS_Y, 5 * PITCH - 1, BAR_Y + 2 - SLOTS_Y, C_PANEL);
                for (int i = 0; i < 5; i++) {
                    int x = SLOTS_X + i * PITCH;
                    gfx_rect(x, SLOTS_Y, SLOT, SLOT, i < q->queue_count ? C_FOG : C_SHADOW);
                    if (i < q->queue_count)
                        ui_unit_glyph(q->queue[(q->queue_head + i) % 5], x + 5, SLOTS_Y + 5, C_TERRAN);
                }
                if (q->queue_count) gfx_frame(SLOTS_X, SLOTS_Y, SLOT, SLOT, C_GOLD);
                if ((key[12] != 0) != (prior[12] != 0) && key[2] == UI_A_TRAIN) hint = 1;
            }
            if (q->queue_count && (key[11] != prior[11] || memcmp(key + 12, prior + 12, 6 * sizeof(*key)) != 0))
                gfx_bar(SLOTS_X, BAR_Y, 5 * PITCH - 1, 2, q->queue_progress,
                        unit_build_time(q->queue[q->queue_head]), C_GOLD, C_SHADOW);
            if (key[9] != prior[9] || key[10] != prior[10]) {
                frontier_command_clear(107, SLOTS_Y, 47);
                gfx_num(107, SLOTS_Y, unit_cost(next), minerals < unit_cost(next) ? C_RED : C_GOLD);
                if (unit_gas_cost(next))
                    gfx_num(107 + ui_num_width(unit_cost(next)) + 4, SLOTS_Y, unit_gas_cost(next),
                            gas < unit_gas_cost(next) ? C_RED : C_CYAN);
            }
        }
    }
    if (hint) {
        gfx_rect(0, 148, 180, 12, C_PANEL);
        ui_hint_line(key[2]);
    }
}

static void
frontier_command_invalidate(void)
{
    frontier_command_pages[gfx_backbuffer_index()].valid = 0;
}

static void
frontier_draw_hud_commands(void)
{
    u8 page = gfx_backbuffer_index();
    u8 other = (u8)(page ^ 1);
    if (screen != SCREEN_PLAY) {
        draw_hud_commands();
        frontier_command_invalidate();
        return;
    }
    int key[FRONTIER_COMMAND_KEY_WORDS] = {0};
    frontier_command_key(key);
#ifndef SC64_FIELD_CURSOR_QUERY_REFERENCE
    ui_group_valid = 0;
#endif
    int copied = 0;
    int page_valid = frontier_command_pages[page].valid &&
                     frontier_command_pages[page].generation == gfx_clear_generation(page);
    int front_valid = frontier_command_pages[other].valid &&
                      frontier_command_pages[other].generation == gfx_clear_generation(other);
    const int *back = frontier_command_pages[page].key;
    const int *front = frontier_command_pages[other].key;
    if (key[1] >= 1 && key[1] <= 4 && page_valid &&
        frontier_group_matches(back, back) && !frontier_group_matches(back, frontier_group_key) &&
        !(front_valid && frontier_group_matches(back, front))) {
        gfx_read_band(FRONTIER_GROUP_TOP, FRONTIER_GROUP_ROWS, frontier_group_band);
        memcpy(frontier_group_key, back, sizeof(frontier_group_key));
        frontier_group_panel_clean = frontier_panel_clean[page];
    }
    if (page_valid && memcmp(key, back, sizeof(key)) == 0) {
        frontier_panel_reused = frontier_panel_clean[page];
        copied = 1;
    } else if (page_valid && frontier_command_patchable(key, back)) {
        frontier_panel_reused = frontier_panel_clean[page];
        frontier_command_patch(key, back);
        copied = 1;
    } else if (front_valid && (memcmp(key, front, sizeof(key)) == 0 ||
                               frontier_command_patchable(key, front))) {
        gfx_copy_band_from_front(120, 40);
        frontier_panel_reused = frontier_panel_clean[other];
        frontier_command_patch(key, front);
        copied = 1;
    } else if (frontier_group_matches(key, frontier_group_key)) {
        gfx_blit_band(FRONTIER_GROUP_TOP, FRONTIER_GROUP_ROWS, frontier_group_band);
        frontier_command_patch(key, frontier_group_key);
        frontier_panel_reused = frontier_group_panel_clean;
        copied = 1;
    }
    if (!copied) {
        draw_hud_commands();
#ifdef GBA_HOST
        ++frontier_command_redraw_count;
#endif
    }
    memcpy(frontier_command_pages[page].key, key, sizeof(key));
    frontier_command_pages[page].generation = gfx_clear_generation(page);
    frontier_command_pages[page].valid = 1;
}
