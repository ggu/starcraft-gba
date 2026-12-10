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

static void
frontier_group_patch(const int *key, const int *prior)
{
    if (key[9] != prior[9] || key[10] != prior[10])
        gfx_bar(50, 127, 60, 3, key[9], key[10], C_GREEN, C_RED_DARK);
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
    } else if (page_valid && frontier_group_matches(key, back)) {
        frontier_panel_reused = frontier_panel_clean[page];
        frontier_group_patch(key, back);
        if (key[2] != back[2]) {
            gfx_rect(0, 148, 180, 12, C_PANEL);
            ui_hint_line(key[2]);
        }
        copied = 1;
    } else if (front_valid && (memcmp(key, front, sizeof(key)) == 0 ||
                               frontier_group_matches(key, front))) {
        gfx_copy_band_from_front(120, 40);
        frontier_panel_reused = frontier_panel_clean[other];
        if (frontier_group_matches(key, front)) {
            frontier_group_patch(key, front);
            if (key[2] != front[2]) {
                gfx_rect(0, 148, 180, 12, C_PANEL);
                ui_hint_line(key[2]);
            }
        }
        copied = 1;
    } else if (frontier_group_matches(key, frontier_group_key)) {
        gfx_blit_band(FRONTIER_GROUP_TOP, FRONTIER_GROUP_ROWS, frontier_group_band);
        frontier_group_patch(key, frontier_group_key);
        if (key[2] != frontier_group_key[2]) {
            gfx_rect(0, 148, 180, 12, C_PANEL);
            ui_hint_line(key[2]);
        }
        frontier_panel_reused = frontier_group_panel_clean;
        copied = 1;
    }
    if (!copied) draw_hud_commands();
    memcpy(frontier_command_pages[page].key, key, sizeof(key));
    frontier_command_pages[page].generation = gfx_clear_generation(page);
    frontier_command_pages[page].valid = 1;
}
