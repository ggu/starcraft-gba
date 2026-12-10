/* Default-profile menus and controller feedback (SC_DEFAULT_UI).
 *
 * Included by game.c for the original-art skirmish only. Everything here is
 * presentation or input routing: it calls the same order, placement,
 * training, save and research functions as before and adds no saved state.
 * Imported SC64 profiles keep their own menus, so their replays are
 * unaffected. */
#ifndef SC_DEFAULT_UI
#error "field_ui.h is the default-profile UI"
#endif

static int currently_visible(int x, int y);
static int nearest_refinery(int x, int y);
static const char *unit_name(int type);

/* What A does at the cursor right now. The HUD hint, the cursor and
 * interact() all read this so the prompt never disagrees with the action. */
enum {
    UI_A_NONE, UI_A_SELECT, UI_A_DESELECT, UI_A_TRAIN, UI_A_ASSIGN_GAS,
    UI_A_GATHER_GAS, UI_A_ATTACK, UI_A_MOVE_HERE, UI_A_ATTACK_HERE,
    UI_A_PLACE, UI_A_GROUP, UI_A_MOVE, UI_A_MINE, UI_A_RESUME
};

/* Facts the cursor, list and HUD all need, gathered in one pass per drawn
 * frame (field_ui_refresh) instead of a pool scan per row. */
static int ui_selected, ui_worker, ui_builder, ui_action, ui_site, ui_site_x, ui_site_y, ui_site_blocked;
static unsigned ui_built; /* completed friendly structure types, as bits */

static const char *const ui_command_label[MENU_COUNT] = {
    "MOVE", "ATTACK MOVE", "BARRACKS", "SUPPLY DEPOT", "REFINERY",
    "ACADEMY", "ENG BAY", "WEAPONS", "ARMOR", "STOP"
#ifdef SC_ORIGINAL_SKIRMISH
    , "COMMAND CENTER"
#endif
};
static const char *const ui_command_note[MENU_COUNT] = {
    "WALK TO A POINT", "FIGHT ALONG THE WAY", "TRAINS INFANTRY",
    "+8 SUPPLY", "HARVESTS GEYSER GAS", "UNLOCKS FIREBAT MEDIC",
    "UNLOCKS UPGRADES", "+1 INFANTRY DAMAGE", "+1 INFANTRY ARMOR",
    "HALT AND HOLD"
#ifdef SC_ORIGINAL_SKIRMISH
    , "TRAINS WORKERS / +10 SUPPLY"
#endif
};
static const u8 ui_command_building[MENU_COUNT] = {
    0, 0, B_BARRACKS, B_DEPOT, B_REFINERY, B_ACADEMY, B_ENG_BAY, 0, 0, 0
#ifdef SC_ORIGINAL_SKIRMISH
    , B_COMMAND
#endif
};

#include "ui_widgets.h"

#ifdef SC_FRONTIER_FACTION
static void
frontier_fighter_glyph(int faction, int x, int y, u8 col)
{
    if (faction == FRONTIER_ROVERS) {
        gfx_rect(x - 4, y - 1, 9, 3, col);
        gfx_rect(x - 2, y - 3, 6, 2, C_CYAN);
        gfx_rect(x - 5, y + 2, 7, 1, C_SILVER);
        gfx_pixel(x + 5, y, C_WHITE);
    } else if (faction == FRONTIER_BULWARK) {
        gfx_rect(x - 4, y - 3, 9, 7, col);
        gfx_rect(x - 3, y - 5, 7, 2, C_GOLD);
        gfx_rect(x - 3, y + 1, 7, 2, C_SHADOW);
        gfx_rect(x + 4, y - 2, 2, 4, C_SILVER);
    } else {
        gfx_rect(x - 2, y - 4, 5, 8, col);
        gfx_rect(x - 3, y - 5, 6, 2, C_SILVER);
        gfx_line(x + 1, y, x + 5, y - 2, C_SILVER);
    }
}
#endif

static void
ui_unit_glyph(int type, int x, int y, u8 col)
{
    if (type == U_SCV) {
        gfx_rect(x - 3, y - 2, 7, 5, col);
        gfx_pixel(x + 2, y - 3, C_SILVER);
        gfx_pixel(x - 3, y + 3, C_GOLD);
    } else if (type == U_MARINE) {
#ifdef SC_FRONTIER_FACTION
        frontier_fighter_glyph(frontier_owner_faction(SIDE), x, y, col);
#else
        gfx_rect(x - 2, y - 4, 5, 8, col);
        gfx_rect(x - 3, y - 5, 6, 2, C_SILVER);
        gfx_line(x + 1, y, x + 5, y - 2, C_SILVER);
#endif
    } else if (type == U_FIREBAT) {
        gfx_rect(x - 3, y - 4, 7, 8, col);
        gfx_rect(x - 4, y - 5, 8, 2, C_ORANGE);
        gfx_pixel(x + 5, y, C_ORANGE);
    } else if (type == U_MEDIC) {
        gfx_rect(x - 3, y - 4, 7, 8, C_WHITE);
        gfx_rect(x, y - 2, 1, 5, C_RED);
        gfx_rect(x - 2, y, 5, 1, C_RED);
    } else if (type == U_ZERGLING) {
        gfx_diamond(x, y, 5, 3, col);
        gfx_line(x - 3, y - 1, x - 6, y - 4, C_BLOOD);
        gfx_line(x + 3, y - 1, x + 6, y - 4, C_BLOOD);
    } else {
        gfx_diamond(x, y, 5, 4, col);
        gfx_pixel(x - 4, y - 3, C_PURPLE);
        gfx_pixel(x + 4, y - 3, C_PURPLE);
    }
}

/* Miniature of the in-game structure art, centered on x,y (about 11x10). */
static void
ui_building_glyph(int type, int x, int y, u8 col)
{
    if (type == B_HATCHERY) {
        gfx_diamond(x, y, 7, 4, C_ZERG);
        gfx_diamond(x, y, 4, 2, C_PURPLE);
        return;
    }
    gfx_rect(x - 5, y - 3, 11, 8, C_STONE);
    gfx_rect(x - 5, y - 3, 11, 1, C_SILVER);
    gfx_rect(x - 3, y - 5, 7, 2, col);
    if (type == B_COMMAND) gfx_rect(x - 2, y - 1, 5, 3, C_GOLD);
    else if (type == B_BARRACKS) gfx_rect(x - 1, y - 1, 3, 3, C_ORANGE);
    else if (type == B_DEPOT) gfx_rect(x - 3, y - 1, 7, 3, C_BLUE_DARK);
    else if (type == B_REFINERY) gfx_rect(x - 1, y - 2, 3, 6, C_GREEN_DARK);
    else {
        gfx_rect(x - 2, y - 1, 5, 4, C_PURPLE);
        gfx_pixel(x, y, type == B_ACADEMY ? C_CYAN : C_GOLD);
    }
}

static void
ui_command_icon(int command, int x, int y)
{
    if (!ui_order_icon(command, x, y)) ui_building_glyph(ui_command_building[command], x, y, C_TERRAN);
}

static const char *
ui_building_name(int type)
{
    return type == B_COMMAND ? "COMMAND CENTER" : type == B_BARRACKS ? "BARRACKS" :
        type == B_DEPOT ? "SUPPLY DEPOT" : type == B_REFINERY ? "REFINERY" :
        type == B_ACADEMY ? "ACADEMY" : type == B_ENG_BAY ? "ENGINEERING BAY" :
        type == B_HATCHERY ? "HATCHERY" : "STRUCTURE";
}

/* Why a structure cannot be placed at x,y right now, or 0 when it can.
 * Mirrors start_build()'s checks and order. */
enum {
    UI_SITE_OK, UI_SITE_WORKER, UI_SITE_TECH, UI_SITE_MINERALS,
    UI_SITE_BLOCKED, UI_SITE_FULL, UI_SITE_GAS
};

/* has_tech_for() over the cached structure bits. */
static int
ui_has_tech(int type)
{
    int needs = type == B_BARRACKS ? B_DEPOT : type == B_ACADEMY ? B_BARRACKS :
        type == B_ENG_BAY ? B_COMMAND : -1;
    return needs < 0 || (ui_built >> needs & 1);
}

static int
ui_site_problem(int type, int x, int y)
{
    if (!ui_has_tech(type)) return UI_SITE_TECH;
    if (minerals < building_cost(type)) return UI_SITE_MINERALS;
    if (gas < building_gas_cost(type)) return UI_SITE_GAS;
    if (!can_place(type, x, y)) return UI_SITE_BLOCKED;
    if (ui_builder < 0) return UI_SITE_WORKER;
    if (find_build_slot() < 0) return UI_SITE_FULL;
    return UI_SITE_OK;
}

/* Structures snap to an 8-pixel grid so rows line up; a Refinery snaps to
 * the geyser it covers. Preview and placement share this point. */
static void
field_ui_site(int type, int *x, int *y)
{
    if (type == B_REFINERY) {
        int geyser = geyser_at(*x, *y);
        if (geyser >= 0) { *x = field_geysers[geyser].x; *y = field_geysers[geyser].y; }
        return;
    }
    *x = limit((*x + 4) & ~7, 8, WORLD_W - 8);
    *y = limit((*y + 4) & ~7, 8, WORLD_H - 8);
}

static inline int
ui_hostile_unit(int i, int x, int y)
{
    return u[i].alive &&
#ifndef SC64_FIELD_CURSOR_QUERY_REFERENCE
        field_cursor_near(x, y, u[i].x, u[i].y, 9) &&
#endif
        u[i].owner == ENEMY &&
#ifdef SC64_FIELD_CURSOR_QUERY_REFERENCE
        dist2(x, y, u[i].x, u[i].y) < 9 * 9 &&
#endif
        currently_visible(u[i].x, u[i].y);
}

static inline int
ui_hostile_building(int i, int x, int y)
{
    return b[i].alive &&
#ifndef SC64_FIELD_CURSOR_QUERY_REFERENCE
        field_cursor_near(x, y, b[i].x, b[i].y, 16) &&
#endif
        b[i].owner == ENEMY &&
#ifdef SC64_FIELD_CURSOR_QUERY_REFERENCE
        dist2(x, y, b[i].x, b[i].y) < 16 * 16 &&
#endif
        currently_visible(b[i].x, b[i].y);
}

static int
ui_hostile_at(int x, int y, int *tx, int *ty)
{
    int i;
    for (i = 0; i < MAX_UNITS; i++)
        if (ui_hostile_unit(i, x, y)) {
            *tx = u[i].x; *ty = u[i].y;
            return 1;
        }
    for (i = 0; i < MAX_BUILDINGS; i++)
        if (ui_hostile_building(i, x, y)) {
            *tx = b[i].x; *ty = b[i].y;
            return 1;
        }
    return 0;
}

#ifndef SC64_FIELD_CURSOR_QUERY_REFERENCE
#ifdef SC64_FOREGROUND_PICK_ENABLED
#error "the cursor walk below answers selection_target() by proximity only"
#endif
/* field_ui_refresh() walks the roster once and keeps, in roster order, the
 * live actors inside the widest cursor box any query of field_ui_a_action()
 * tests: 31 pixels for units (selection_target()) and 26 for buildings.
 * The hostile test's 9- and 16-pixel circles lie inside those boxes. The
 * queries below then test only those actors with the same predicates and in
 * the same order, so they give the full scans' answers. Nothing changes the
 * roster or the cursor between the walk and field_ui_a_action(). */
static u8 ui_near_unit[MAX_UNITS], ui_near_building[MAX_BUILDINGS];
static int ui_near_units, ui_near_buildings;

static int
ui_near_selection_target(void)
{
    int best_unit = -1, best_building = -1;
    int unit_distance = 31 * 31, building_distance = 26 * 26;
    for (int k = 0; k < ui_near_units; k++) {
        int i = ui_near_unit[k];
        if (!selection_unit_candidate(i)) continue;
        int distance = dist2(cx, cy, u[i].x, u[i].y);
        if (distance < unit_distance) {
            unit_distance = distance;
            best_unit = i;
        }
    }
    for (int k = 0; k < ui_near_buildings; k++) {
        int i = ui_near_building[k];
        if (!selection_building_candidate(i)) continue;
        int distance = dist2(cx, cy, b[i].x, b[i].y);
        if (distance < building_distance) {
            building_distance = distance;
            best_building = i;
        }
    }
    return best_building >= 0 && (best_unit < 0 || building_distance <= unit_distance)
        ? MAX_UNITS + best_building : best_unit;
}

static int
ui_near_hostile(void)
{
    for (int k = 0; k < ui_near_units; k++)
        if (ui_hostile_unit(ui_near_unit[k], cx, cy)) return 1;
    for (int k = 0; k < ui_near_buildings; k++)
        if (ui_hostile_building(ui_near_building[k], cx, cy)) return 1;
    return 0;
}
#ifdef SC_FRONTIER_COMMAND_REUSE
/* The live selected units' type counts and hit point sums, and the first of
 * them, for frontier_command_key(). The walk sets them every drawn frame
 * before the HUD reads them, and nothing in between changes the roster;
 * the HUD clears ui_group_valid once it has read them. */
static int ui_group_types[U_MEDIC + 1], ui_group_hp, ui_group_maxhp, ui_group_first;
static u8 ui_group_valid;
#endif
#define UI_SELECTION_TARGET() ui_near_selection_target()
#define UI_HOSTILE_AT_CURSOR() ui_near_hostile()
#else
#define UI_SELECTION_TARGET() selection_target()
#define UI_HOSTILE_AT_CURSOR() ui_hostile_at(cx, cy, &hx, &hy)
#endif

static int
field_ui_on_selected_building(void)
{
    return selected_building >= 0 &&
        dist2(cx, cy, b[selected_building].x, b[selected_building].y) < 26 * 26;
}

static int
field_ui_a_action(void)
{
    int tx, n;
#ifdef SC64_FIELD_CURSOR_QUERY_REFERENCE
    int hx, hy;
#endif
    if (mode == MODE_MOVE) return UI_A_MOVE_HERE;
    if (mode == MODE_ATTACK) return UI_A_ATTACK_HERE;
    if (mode == MODE_BUILD) return UI_A_PLACE;
    n = ui_selected;
    tx = UI_SELECTION_TARGET();
    /* Same order as interact(): double tap, gas, building, attack, select. */
    if (selected_building < 0 && unit_tap >= 0 && tx == unit_tap &&
        (u32)frame - unit_tap_frame <= UNIT_DOUBLE_TAP_TICKS &&
        dist2(cx, cy, unit_tap_x, unit_tap_y) <= UNIT_DOUBLE_TAP_RADIUS * UNIT_DOUBLE_TAP_RADIUS)
        return UI_A_GROUP;
    if (construction_resume_target(ui_worker, tx) >= 0) return UI_A_RESUME;
    if (n && ui_worker >= 0) {
        int refinery = nearest_refinery(cx, cy);
        if (refinery >= 0 && dist2(cx, cy, b[refinery].x, b[refinery].y) < 24 * 24)
            return UI_A_GATHER_GAS;
    }
    if (selected_building >= 0 && b[selected_building].alive && field_ui_on_selected_building()) {
        int type = b[selected_building].type;
        if (type == B_COMMAND || type == B_BARRACKS)
            return b[selected_building].under_construction ? UI_A_NONE : UI_A_TRAIN;
        return type == B_REFINERY ? UI_A_ASSIGN_GAS : UI_A_NONE;
    }
    if (n && UI_HOSTILE_AT_CURSOR()) return UI_A_ATTACK;
    /* selected_worker_mineral_target(), reusing the selection_target()
     * answer above: nothing between the two scans changes its inputs.
     * find_selected_worker() is field_ui_refresh()'s ui_worker: the first
     * live, selected, unloaded friendly worker (a scarab is no worker). */
    if (tx < 0 && ui_worker >= 0 && field_cursor_mineral_at() >= 0) return UI_A_MINE;
    if (tx >= 0) return UI_A_SELECT;
    if (selected_building >= 0) return UI_A_DESELECT;
    return n ? UI_A_MOVE : UI_A_NONE;
}

/* The SCV that builds: the selected one, else the free one nearest the
 * cursor, so placing needs no SCV selected first. */
static int
field_ui_build_worker(void)
{
    int i, best = -1, d, best_d = 0x7fffffff;
    for (i = 0; i < MAX_UNITS; i++) {
        if (!build_worker_available(i, SIDE, -1)) continue;
        if (u[i].selected) return i;
        d = dist2(cx, cy, u[i].x, u[i].y);
        if (d < best_d) { best_d = d; best = i; }
    }
    return best;
}

static void
field_ui_refresh(void)
{
    int i;
    ui_selected = 0; ui_worker = -1; ui_built = 0;
#ifndef SC64_FIELD_CURSOR_QUERY_REFERENCE
    ui_near_units = ui_near_buildings = 0;
#ifdef SC_FRONTIER_COMMAND_REUSE
    memset(ui_group_types, 0, sizeof ui_group_types);
    ui_group_hp = ui_group_maxhp = 0;
    ui_group_first = -1;
    ui_group_valid = 1;
#endif
    for (i = 0; i < MAX_UNITS; i++) {
        const Unit *q = &u[i];
        if (!q->alive) continue;
        if (q->selected) {
#ifdef SC_FRONTIER_COMMAND_REUSE
            int type = q->type;
            if (ui_group_first < 0) ui_group_first = i;
            if ((unsigned)type <= U_MEDIC) ui_group_types[type]++;
            ui_group_hp += q->hp;
            ui_group_maxhp += q->maxhp;
#endif
            if (!SC64_TRANSPORT_LOADED(q)) {
                ui_selected++;
                if (ui_worker < 0 && q->owner == SIDE && IS_WORKER(q->type)) ui_worker = i;
            }
        }
        if (field_cursor_in_box(cx, cy, q->x, q->y, 31)) ui_near_unit[ui_near_units++] = (u8)i;
    }
    for (i = 0; i < MAX_BUILDINGS; i++) {
        const Building *q = &b[i];
        if (!q->alive) continue;
        if (q->owner == SIDE && !q->under_construction) ui_built |= 1u << q->type;
        if (field_cursor_in_box(cx, cy, q->x, q->y, 26)) ui_near_building[ui_near_buildings++] = (u8)i;
    }
#else
    for (i = 0; i < MAX_UNITS; i++)
        if (u[i].alive && u[i].selected && !SC64_TRANSPORT_LOADED(&u[i])) {
            ui_selected++;
            if (ui_worker < 0 && u[i].owner == SIDE && IS_WORKER(u[i].type)) ui_worker = i;
        }
    for (i = 0; i < MAX_BUILDINGS; i++)
        if (b[i].alive && b[i].owner == SIDE && !b[i].under_construction) ui_built |= 1u << b[i].type;
#endif
    ui_action = box_state == 2 ? UI_A_NONE : field_ui_a_action();
    ui_builder = mode == MODE_BUILD || menu_open ? field_ui_build_worker() : ui_worker;
    if (mode == MODE_BUILD) {
        ui_site_x = cx; ui_site_y = cy;
        field_ui_site(menu, &ui_site_x, &ui_site_y);
        ui_site = ui_site_problem(menu, ui_site_x, ui_site_y);
        ui_site_blocked = ui_site == UI_SITE_BLOCKED || !can_place(menu, ui_site_x, ui_site_y);
    }
}

static void
field_ui_ping(int x, int y, u8 color)
{
    ping_x = (s16)x; ping_y = (s16)y; ping_color = color; ping_life = 18;
}

/* A on a visible enemy with units selected attacks it, as a right-click
 * would. Selection keeps priority everywhere else. */
static int
field_ui_smart_attack(void)
{
    int tx, ty;
    if (!selected_count() || !ui_hostile_at(cx, cy, &tx, &ty)) return 0;
    if (SC64_PLAYER_ORDER(ORDER_ATTACK_MOVE, tx, ty)) field_ui_ping(tx, ty, C_RED);
    return 1;
}

/* A on open ground moves the selected units there, as a right-click would;
 * interact() has already tried every target under the cursor. SELECT drops
 * the selection instead. */
static int
field_ui_smart_move(void)
{
    if (selected_building >= 0 || !selected_count() || selection_target() >= 0) return 0;
    if (SC64_PLAYER_ORDER(ORDER_MOVE, cx, cy)) field_ui_ping(cx, cy, C_GREEN);
    return 1;
}

/* R's army/type action fires on a clean release, so holding R to speed the
 * cursor no longer replaces the current selection. */
static int
field_ui_r_tap(u16 held, u16 pressed)
{
    if (pressed & KEY_R) r_tap_state = 1;
    if (!(held & KEY_R)) {
        int fire = r_tap_state == 1;
        r_tap_state = 0;
        return fire;
    }
    if ((held & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN)) || box_state) r_tap_state = 2;
    return 0;
}

static void
field_ui_title_input(u16 pressed)
{
    if (title_notice) title_notice--;
    if (pressed & (KEY_UP | KEY_DOWN)) title_cursor ^= 1;
    if ((pressed & KEY_A) && !title_cursor) {
        init_state();
        return;
    }
    if (pressed & (KEY_A | KEY_B | KEY_L)) {
        if (load_game()) title_cursor = 0;
        else { title_cursor = 1; title_notice = 90; }
    }
}

static void
field_ui_pause_input(u16 pressed)
{
    int choice = -1;
    if (pause_notice_ticks && !--pause_notice_ticks) pause_notice = 0;
    if (pressed & KEY_UP) pause_cursor = (u8)((pause_cursor + 3) % 4);
    if (pressed & KEY_DOWN) pause_cursor = (u8)((pause_cursor + 1) % 4);
    if (pressed & (KEY_A)) choice = pause_cursor;
    else if (pressed & (KEY_START | KEY_SELECT)) choice = 0;
    else if (pressed & KEY_B) choice = 1;
    else if (pressed & KEY_L) choice = 2;
    else if (pressed & KEY_R) choice = 3;
    if (choice < 0) return;
    pause_cursor = (u8)choice;
    if (choice == 0) screen = SCREEN_PLAY;
    else if (choice == 1) { save_game(); pause_notice = 1; pause_notice_ticks = 90; }
    else if (choice == 2) {
        if (!load_game()) { pause_notice = 2; pause_notice_ticks = 90; return; }
    } else init_state();
    if (screen != SCREEN_PAUSE) { pause_cursor = 0; pause_notice = pause_notice_ticks = 0; }
}

/* ---- Drawing ---------------------------------------------------------- */

static void
field_ui_draw_cursor(int x, int y)
{
    int action = ui_action;
    u8 color = mode == MODE_MOVE || action == UI_A_MOVE ? C_GREEN : mode == MODE_ATTACK || action == UI_A_ATTACK ? C_RED :
        mode == MODE_BUILD ? C_GOLD : C_HIGHLIGHT;
    if (ping_life) {
        int r = 3 + ping_life / 2, px = ping_x - camx, py = ping_y - camy + 12;
        gfx_diamond(px, py, r, r / 2 + 1, ping_color);
        if (ping_life > 9) gfx_diamond(px, py, r - 3, (r - 3) / 2 + 1, ping_color);
    }
    if (mode == MODE_BUILD && box_state != 2) {
        int sx = ui_site_x - camx, sy = ui_site_y - camy + 12, big = menu == B_COMMAND;
        /* Colour describes the ground: red whenever the site itself is
         * blocked, even if A would first fail for another reason; gold for a
         * clear site that still lacks tech, resources or an SCV; green when
         * A places it. The HUD text names start_build()'s first failure. */
        u8 site = ui_site_blocked ? C_RED : ui_site == UI_SITE_OK ? C_GREEN : C_GOLD;
        /* Ghost of the structure footprint plus a clearance outline. */
        gfx_frame(sx - (big ? 12 : 8), sy - (big ? 8 : 7), big ? 25 : 17, big ? 18 : 15, site);
        gfx_frame(sx - (big ? 13 : 9), sy - (big ? 9 : 8), big ? 27 : 19, big ? 20 : 17, site);
        gfx_rect(sx - 6, sy - 10, 13, 3, site);
        if (sx != x || sy != y) gfx_line(x, y, sx, sy, C_DIM);
    }
    if (mode == MODE_ATTACK) {
        gfx_frame(x - 5, y - 5, 11, 11, C_RED);
        gfx_rect(x - 9, y, 7, 1, C_RED); gfx_rect(x + 3, y, 7, 1, C_RED);
        gfx_rect(x, y - 9, 1, 7, C_RED); gfx_rect(x, y + 3, 1, 7, C_RED);
        gfx_pixel(x, y, C_WHITE);
        return;
    }
    if (mode == MODE_MOVE) {
        gfx_rect(x - 7, y, 15, 1, C_GREEN);
        gfx_rect(x, y - 7, 1, 15, C_GREEN);
        gfx_line(x - 6, y - 3, x - 3, y, C_GREEN); gfx_line(x - 6, y + 3, x - 3, y, C_GREEN);
        gfx_line(x + 6, y - 3, x + 3, y, C_GREEN); gfx_line(x + 6, y + 3, x + 3, y, C_GREEN);
        return;
    }
    if (action == UI_A_ATTACK) {
        gfx_frame(x - 6, y - 6, 13, 13, C_RED);
        gfx_rect(x - 2, y - 7, 5, 1, C_PANEL); gfx_rect(x - 2, y + 6, 5, 1, C_PANEL);
        gfx_rect(x - 7, y - 2, 1, 5, C_PANEL); gfx_rect(x + 6, y - 2, 1, 5, C_PANEL);
    } else if (action == UI_A_SELECT || action == UI_A_GROUP || action == UI_A_TRAIN ||
               action == UI_A_ASSIGN_GAS || action == UI_A_GATHER_GAS || action == UI_A_MINE) {
        gfx_frame(x - 5, y - 5, 11, 11, color);
        gfx_rect(x - 1, y - 6, 3, 1, C_PANEL); gfx_rect(x - 1, y + 5, 3, 1, C_PANEL);
        gfx_rect(x - 6, y - 1, 1, 3, C_PANEL); gfx_rect(x + 5, y - 1, 1, 3, C_PANEL);
    } else if (mode == MODE_BUILD) gfx_frame(x - 4, y - 4, 9, 9, C_GOLD);
    gfx_rect(x - 7, y, 15, 1, color);
    gfx_rect(x, y - 7, 1, 15, color);
}

static int
ui_command_state(int command, int *cost)
{
    int type = ui_command_building[command];
    *cost = 0;
    if (command <= MENU_ATTACK || command == MENU_STOP)
        return ui_selected ? UI_SITE_OK : UI_SITE_WORKER;
    if (command == MENU_WEAPONS || command == MENU_ARMOR) {
        int level = command == MENU_WEAPONS ? weapons_level : armor_level;
        int busy = command == MENU_WEAPONS ? weapons_research : armor_research;
        *cost = 100;
        if (!(ui_built >> B_ENG_BAY & 1) || level >= 2 || busy) return UI_SITE_TECH;
        return minerals < 100 || gas < 100 ? UI_SITE_MINERALS : UI_SITE_OK;
    }
    /* start_build() order, without the site checks made at placement. */
    *cost = building_cost(type);
    if (!ui_has_tech(type)) return UI_SITE_TECH;
    if (minerals < *cost) return UI_SITE_MINERALS;
    if (gas < building_gas_cost(type)) return UI_SITE_GAS;
    return ui_builder < 0 ? UI_SITE_WORKER : UI_SITE_OK;
}

static void
field_ui_draw_command_menu(void)
{
    int x = 118, y = 14, w = 120;
#ifdef SC_ORIGINAL_SKIRMISH
    int count = frontier_menu_count(ui_worker);
    if (count > MENU_STOP + 1) {
        x -= 10;
        w += 10;
    }
#else
    int count = MENU_COUNT;
#endif
    ui_panel(x, y, w, 6 + count * 9, C_GOLD, 0);
    for (int i = 0; i < count; i++) {
        int row = y + 4 + i * 9, cost, state = ui_command_state(i, &cost);
        int short_funds = state == UI_SITE_MINERALS || state == UI_SITE_GAS;
        u8 label = state == UI_SITE_OK || short_funds ? C_SILVER : C_DIM;
        if (i == menu_cursor) {
            ui_highlight(x + 2, row - 1, w - 4);
            if (label == C_SILVER) label = C_WHITE;
        }
        ui_command_icon(i, x + 9, row + 3);
        gfx_text(x + 17, row, ui_command_label[i], label);
        if (cost && label != C_DIM) /* the footer explains disabled rows */
            ui_num_right(x + w - 5, row, cost, short_funds ? C_RED : C_GOLD);
    }
}

static void
ui_portrait(int kind, int type)
{
    gfx_rect(3, 124, 22, 22, C_FOG);
    gfx_frame(3, 124, 22, 22, C_EDGE);
    if (kind == 0) ui_unit_glyph(type, 14, 135, C_TERRAN);
    else if (kind == 1) ui_building_glyph(type, 14, 136, C_TERRAN);
    else ui_command_icon(type, 14, 135);
}

/* A key cap and a mark in the hint row; returns the x after it. */
static int
ui_hint(int x, const char *key, int glyph)
{
    x = ui_key(x, 150, key, 0, C_DIM);
    ui_glyph(glyph, x + 3, 153);
    return x + 10;
}

static int
ui_next_product(int type)
{
    return type == B_COMMAND ? U_SCV : type == B_BARRACKS ? train_type : -1;
}

/* What A does here, as a mark, and the other keys that matter. */
static void
ui_hint_line(int a_action)
{
    int x = 3;
    if (a_action == UI_A_TRAIN) {
        const Building *q = &b[selected_building];
        x = ui_key(x, 150, "A", 0, C_DIM);
        ui_unit_glyph(ui_next_product(q->type), x + 5, 154, C_TERRAN);
        x += 13;
        if (q->type == B_BARRACKS) {
            x = ui_hint(x, "R", UI_GLYPH_CYCLE);
            if (q->queue_count) x = ui_hint(x, "L", UI_GLYPH_CROSS);
        }
        return;
    }
    if (a_action == UI_A_ATTACK || a_action == UI_A_ATTACK_HERE || a_action == UI_A_MOVE ||
        a_action == UI_A_MOVE_HERE) {
        x = ui_key(x, 150, "A", 0, C_DIM);
        ui_order_icon(a_action == UI_A_ATTACK || a_action == UI_A_ATTACK_HERE ? MENU_ATTACK : MENU_MOVE,
                      x + 4, 153);
        x += 12;
    } else if (a_action == UI_A_SELECT || a_action == UI_A_PLACE)
        x = ui_hint(x, "A", UI_GLYPH_SELECT);
    else if (a_action == UI_A_GROUP) {
        x = ui_hint(x, "A", UI_GLYPH_SELECT);
        x = ui_hint(x - 3, "A", UI_GLYPH_SELECT);
    } else if (a_action == UI_A_DESELECT) x = ui_hint(x, "A", UI_GLYPH_CROSS);
    else if (a_action == UI_A_RESUME) x = ui_hint(x, "A", UI_GLYPH_ORDERS);
    else if (a_action == UI_A_MINE) x = ui_hint(x, "A", UI_GLYPH_CRYSTAL);
    else if (a_action == UI_A_ASSIGN_GAS || a_action == UI_A_GATHER_GAS) x = ui_hint(x, "A", UI_GLYPH_GAS);
    if (mode != MODE_NORMAL) { ui_hint(x, "B", UI_GLYPH_CROSS); return; }
    x = ui_hint(x, "B", UI_GLYPH_ORDERS);
    x = ui_key(x, 150, "R", 0, C_DIM);
    ui_unit_glyph(U_MARINE, x + 4, 154, C_TERRAN);
}

static void
ui_status(int x, int y, int problem, int type)
{
    static const char *const text[] = {
        "READY", "NO FREE SCV", "NEEDS ", "NEED MINERALS", "SITE BLOCKED", "NO FREE SLOT",
        "NEED GAS"
    };
    if (problem == UI_SITE_TECH) {
        gfx_text(x, y, "NEEDS", C_RED);
        gfx_text(x + 36, y, type == B_BARRACKS ? "SUPPLY DEPOT" : type == B_ACADEMY ?
                 "BARRACKS" : "COMMAND CENTER", C_RED);
        return;
    }
    if (problem == UI_SITE_MINERALS) {
        gfx_text(x, y, "NEED", C_RED);
        gfx_num(x + 30, y, building_cost(type) - minerals, C_RED);
        gfx_text(x + 36 + ui_num_width(building_cost(type) - minerals), y, "MORE MINERALS", C_RED);
        return;
    }
    gfx_text(x, y, text[problem], problem ? C_RED : C_GREEN);
}

/* An upgrade's mark and its level. */
static void
ui_upgrade(int x, int y, int command, int level)
{
    ui_order_icon(command, x, y);
    gfx_num(x + 7, y - 3, level, C_WHITE);
}

/* A selected structure: its name and health, then what it is doing as marks
 * and numbers. Five queue slots hold production in order; the first fills as
 * it trains and is framed in gold. */
static void
ui_draw_building(const Building *q)
{
    enum { SLOT = 11, PITCH = 12, SLOTS_X = 30, SLOTS_Y = 134, BAR_Y = 145 };
    int i, next = ui_next_product(q->type);
    ui_portrait(1, q->type);
    gfx_text(30, 125, ui_building_name(q->type), C_WHITE);
    gfx_bar(124, 127, 54, 3, q->hp, q->maxhp, C_GREEN, C_RED_DARK);
    ui_num_right(178, 134, q->hp, C_GREEN);
    if (q->under_construction) {
        if (paid_refinery_cancel_available(q))
            gfx_text(98, 136, "L CANCEL", C_GOLD);
        gfx_bar(SLOTS_X, BAR_Y, 148, 2, q->build_progress, building_build_time(q->type), C_GOLD, C_SHADOW);
        return;
    }
    if (next >= 0) {
        for (i = 0; i < 5; i++) {
            int x = SLOTS_X + i * PITCH;
            gfx_rect(x, SLOTS_Y, SLOT, SLOT, i < q->queue_count ? C_FOG : C_SHADOW);
            if (i < q->queue_count)
                ui_unit_glyph(q->queue[(q->queue_head + i) % 5], x + 5, SLOTS_Y + 5, C_TERRAN);
        }
        if (q->queue_count) {
            gfx_frame(SLOTS_X, SLOTS_Y, SLOT, SLOT, C_GOLD);
            gfx_bar(SLOTS_X, BAR_Y, 5 * PITCH - 1, 2, q->queue_progress,
                    unit_build_time(q->queue[q->queue_head]), C_GOLD, C_SHADOW);
        }
        /* The next unit and its price. */
        gfx_rect(94, SLOTS_Y, SLOT, SLOT, C_FOG);
        ui_unit_glyph(next, 99, SLOTS_Y + 5, C_TERRAN);
        gfx_num(107, SLOTS_Y, unit_cost(next), minerals < unit_cost(next) ? C_RED : C_GOLD);
        if (unit_gas_cost(next))
            gfx_num(107 + ui_num_width(unit_cost(next)) + 4, SLOTS_Y, unit_gas_cost(next),
                    gas < unit_gas_cost(next) ? C_RED : C_CYAN);
    } else if (q->type == B_ENG_BAY) {
        for (i = 0; i < 2; i++) {
            int x = SLOTS_X + i * 24, busy = i ? armor_research : weapons_research;
            gfx_rect(x, SLOTS_Y, SLOT, SLOT, C_FOG);
            ui_order_icon(i ? MENU_ARMOR : MENU_WEAPONS, x + 5, SLOTS_Y + 5);
            gfx_num(x + SLOT + 2, SLOTS_Y + 2, i ? armor_level : weapons_level, C_WHITE);
            if (busy) {
                gfx_frame(x, SLOTS_Y, SLOT, SLOT, C_GOLD);
                gfx_bar(x, BAR_Y, SLOT, 2, busy, 600, C_GOLD, C_SHADOW);
            }
        }
    } else if (q->type == B_DEPOT) {
        ui_unit_glyph(U_MARINE, 36, SLOTS_Y + 5, C_TERRAN);
        gfx_text(44, SLOTS_Y + 2, "+8", C_WHITE);
    } else if (q->type == B_REFINERY) ui_glyph(UI_GLYPH_GAS, 36, SLOTS_Y + 5);
}

/* Bottom command band for the default profile. */
static void
field_ui_draw_hud(void)
{
    int i, n = ui_selected, action = ui_action;
    /* draw_hud_commands() has already filled the band. */
    gfx_rect(0, 147, 179, 1, C_SHADOW);
    if (box_state == 2) {
        ui_portrait(2, MENU_MOVE);
        gfx_text(30, 126, "BOX SELECT", C_CYAN);
        ui_hint(ui_hint(3, "L", UI_GLYPH_SELECT), "B", UI_GLYPH_CROSS);
        return;
    }
    if (menu_open) {
        int cost, state = ui_command_state(menu_cursor, &cost);
        int type = ui_command_building[menu_cursor];
        ui_portrait(2, menu_cursor);
        gfx_text(30, 125, ui_command_label[menu_cursor], C_WHITE);
        if (cost) {
            int x = 30 + ui_text_width(ui_command_label[menu_cursor]) + 7;
            gfx_num(x, 125, cost, C_GOLD);
            if (menu_cursor == MENU_WEAPONS || menu_cursor == MENU_ARMOR)
                gfx_num(x + ui_num_width(cost) + 6, 125, 100, C_CYAN);
        }
        if (state == UI_SITE_OK)
            gfx_text(30, 136, ui_command_note[menu_cursor], C_DIM);
        else if (state == UI_SITE_WORKER)
            gfx_text(30, 136, type ? "NO FREE SCV" : "SELECT UNITS FIRST", C_RED);
        else if (type) ui_status(30, 136, state, type);
        else if (state == UI_SITE_MINERALS)
            gfx_text(30, 136, gas < 100 ? "NEED 100 GAS" : "NEED 100 MINERALS", C_RED);
        else if (!(ui_built >> B_ENG_BAY & 1)) gfx_text(30, 136, "NEEDS ENGINEERING BAY", C_RED);
        else gfx_text(30, 136, (menu_cursor == MENU_WEAPONS ? weapons_research : armor_research) ?
                      "RESEARCHING" : "FULLY UPGRADED", C_GOLD);
        ui_hint(ui_hint(3, "A", UI_GLYPH_SELECT), "B", UI_GLYPH_CROSS);
        return;
    }
    if (mode == MODE_BUILD) {
        ui_portrait(1, menu);
        gfx_text(30, 125, ui_building_name(menu), C_WHITE);
        gfx_num(130, 125, building_cost(menu), C_GOLD);
        ui_status(30, 136, ui_site, menu);
    } else if (mode == MODE_MOVE || mode == MODE_ATTACK) {
        ui_portrait(2, mode == MODE_MOVE ? MENU_MOVE : MENU_ATTACK);
        gfx_text(30, 125, mode == MODE_MOVE ? "MOVE ORDER" : "ATTACK MOVE",
                 mode == MODE_MOVE ? C_GREEN : C_RED);
        gfx_num(30, 136, n, C_WHITE);
    } else if (selected_building >= 0 && b[selected_building].alive) {
        ui_draw_building(&b[selected_building]);
    } else if (n) {
        int counts[4] = {0, 0, 0, 0}, first = -1, hp = 0, maxhp = 0;
        for (i = 0; i < MAX_UNITS; i++)
            if (u[i].alive && u[i].selected) {
                if (first < 0) first = i;
                if (u[i].type <= U_MEDIC) counts[u[i].type]++;
                hp += u[i].hp; maxhp += u[i].maxhp;
            }
        ui_portrait(0, u[first].type);
        if (n == 1) {
            gfx_text(30, 125, unit_name(u[first].type), C_WHITE);
            gfx_bar(30, 136, 50, 3, hp, maxhp, C_GREEN, C_RED_DARK);
            gfx_num(84, 134, hp, C_GREEN);
            if (u[first].type != U_MEDIC) ui_upgrade(110, 137, MENU_WEAPONS, weapons_level);
            ui_upgrade(132, 137, MENU_ARMOR, armor_level);
            if (IS_WORKER(u[first].type)) {
                if (u[first].order == ORDER_GAS) ui_glyph(UI_GLYPH_GAS, 160, 137);
                else if (u[first].order == ORDER_MINE) ui_glyph(UI_GLYPH_CRYSTAL, 160, 137);
                else if (SC64_BUILD_WORKER_ORDER(u[first].order)) ui_building_glyph(B_DEPOT, 160, 137, C_TERRAN);
            }
        } else {
            int x = 30;
            gfx_num(30, 125, n, C_GOLD);
            gfx_bar(50, 127, 60, 3, hp, maxhp, C_GREEN, C_RED_DARK);
            for (i = 0; i < 4; i++) if (counts[i]) {
                ui_unit_glyph(i, x + 4, 139, C_TERRAN);
                gfx_num(x + 11, 136, counts[i], C_WHITE);
                x += 17 + ui_num_width(counts[i]);
            }
        }
    } else {
        int seconds = frame / 30;
        char clock[6] = {(char)('0' + seconds / 600 % 10), (char)('0' + seconds / 60 % 10), ':',
                         (char)('0' + seconds / 10 % 6), (char)('0' + seconds % 10), 0};
#ifdef SC_ORIGINAL_SKIRMISH
        ui_portrait(1, B_COMMAND);
        gfx_text(30, 125,
#ifdef SC_FRONTIER_FACTION
                 frontier_campaign_selected >= 0
                     ? frontier_campaign_mission((unsigned)frontier_campaign_selected)->objective :
#endif
                 "ELIMINATE OPPONENTS", C_GOLD);
#else
        ui_portrait(1, B_HATCHERY);
        gfx_text(30, 125, "DESTROY THE HATCHERY", C_GOLD);
#endif
        gfx_text(30, 136, clock, C_WHITE);
    }
    ui_hint_line(action);
}

static void
ui_title_scene(void)
{
    int i;
    gfx_rect(26, 62, 188, 34, C_DIRT);
    gfx_rect(26, 62, 188, 1, C_BROWN);
    for (i = 0; i < 8; i++) gfx_pixel(36 + i * 23, 70 + (i * 7) % 20, C_SAND);
    /* Terran outpost on the left, the Hatchery on the right. */
    gfx_rect(42, 70, 25, 18, C_STONE);
    gfx_rect(45, 67, 18, 5, C_TERRAN);
    gfx_frame(42, 70, 25, 18, C_SILVER);
    gfx_rect(50, 65, 8, 3, C_GOLD);
    for (i = 0; i < 4; i++) ui_unit_glyph(U_MARINE, 82 + i * 9, 80 + (i & 1) * 4, C_TERRAN);
    ui_unit_glyph(U_FIREBAT, 120, 78, C_TERRAN);
    for (i = 0; i < 3; i++) ui_unit_glyph(U_ZERGLING, 146 + i * 10, 82 - (i & 1) * 6, C_ZERG);
    gfx_diamond(190, 79, 16, 9, C_ZERG);
    gfx_diamond(190, 78, 10, 6, C_PURPLE);
    gfx_rect(113, 80, 28, 1, C_GOLD);
    gfx_pixel(141, 80, C_WHITE);
}

static void
field_ui_draw_title(void)
{
    int i;
    for (i = 0; i < 40; i++)
        gfx_pixel((i * 97 + 13) % 240, (i * 53 + 7) % 160, i % 5 ? C_DIM : C_WHITE);
    ui_panel(16, 10, 208, 140, C_CYAN, 0);
    gfx_text(85, 19, "STARCRAFT", C_GOLD_DARK);
    gfx_text(84, 18, "STARCRAFT", C_GOLD);
    gfx_rect(40, 29, 160, 1, C_EDGE);
    gfx_text(78, 33, "TERRAN OUTPOST", C_WHITE);
    gfx_text(45, 47, "DESTROY THE ZERG HATCHERY", C_DIM);
    ui_title_scene();
    for (i = 0; i < 2; i++) {
        int y = 103 + i * 11;
        if (i == title_cursor) ui_highlight(60, y - 1, 120);
        if (i) { /* a save cartridge */
            gfx_rect(66, y, 9, 7, C_SILVER);
            gfx_rect(68, y + 1, 5, 3, C_BLUE_DARK);
        } else ui_command_icon(MENU_MOVE, 70, y + 3);
        gfx_text(80, y, i ? "LOAD SAVED GAME" : "NEW MISSION", i == title_cursor ? C_WHITE : C_SILVER);
    }
    if (title_notice) gfx_text(84, 127, "NO SAVE FOUND", C_RED);
    else gfx_text(60, 127, "ORIGINAL-ART GBA RTS", C_DIM);
    ui_key(ui_key(ui_key(40, 139, "A", "SELECT", C_WHITE), 139, "B", "LOAD", C_DIM), 139, "+", "CHOOSE", C_DIM);
}

static void
field_ui_draw_pause(void)
{
    static const char *const items[4] = { "RESUME", "SAVE GAME", "LOAD SAVE", "RESTART" };
    static const char *const keys[4] = { "A", "B", "L", "R" };
    int i, seconds = frame / 30;
    char clock[6] = {(char)('0' + seconds / 600 % 10), (char)('0' + seconds / 60 % 10), ':',
                     (char)('0' + seconds / 10 % 6), (char)('0' + seconds % 10), 0};
    ui_panel(24, 14, 192, 132, C_CYAN, "PAUSED");
    gfx_text(178, 18, clock, C_WHITE);
    for (i = 0; i < 4; i++) {
        int y = 33 + i * 11;
        if (i == pause_cursor) ui_highlight(30, y - 1, 92);
        gfx_text(36, y, items[i], i == pause_cursor ? C_WHITE : C_SILVER);
        ui_key(110, y, keys[i], 0, C_DIM);
    }
    gfx_text(130, 33, "OBJECTIVE", C_GOLD);
#ifdef SC_ORIGINAL_SKIRMISH
    gfx_text(130, 43, "ELIMINATE", C_DIM);
    gfx_text(130, 52, "ALL ENEMIES", C_DIM);
#else
    gfx_text(130, 43, "DESTROY THE", C_DIM);
    gfx_text(130, 52, "HATCHERY", C_DIM);
#endif
    if (pause_notice) gfx_text(130, 66, pause_notice == 1 ? "GAME SAVED" : "NO SAVE FOUND",
                               pause_notice == 1 ? C_GREEN : C_RED);
    gfx_rect(30, 78, 180, 1, C_EDGE);
    gfx_text(30, 81, "CONTROLS", C_GOLD);
    ui_key(30, 92, "A", "SELECT, MOVE, ATTACK", C_SILVER);
    ui_key(30, 102, "B", "ORDER LIST / BACK", C_SILVER);
    ui_key(30, 112, "L", "NEXT UNIT  HOLD: BOX SELECT", C_SILVER);
    ui_key(30, 122, "R", "ARMY  HOLD: FAST CURSOR", C_SILVER);
    ui_key(30, 132, "SEL", "DROP SELECTION", C_SILVER);
}

static void
field_ui_draw_result(void)
{
    int i, units = 0, buildings = 0, seconds = frame / 30;
    char clock[6] = {(char)('0' + seconds / 600 % 10), (char)('0' + seconds / 60 % 10), ':',
                     (char)('0' + seconds / 10 % 6), (char)('0' + seconds % 10), 0};
    u8 accent = won ? C_GOLD : C_RED;
    for (i = 0; i < MAX_UNITS; i++) units += u[i].alive && u[i].owner == SIDE;
    for (i = 0; i < MAX_BUILDINGS; i++) buildings += b[i].alive && b[i].owner == SIDE;
    ui_panel(28, 30, 184, 86, accent, 0);
    gfx_rect(30, 32, 180, 13, accent == C_GOLD ? C_GOLD_DARK : C_RED_DARK);
    gfx_text(won ? 81 : 84, 35, won ? "MISSION CLEAR" : "OUTPOST LOST", accent == C_GOLD ? C_HIGHLIGHT : C_WHITE);
    gfx_text(won ? 60 : 48, 51, won ? "ZERG BASE ELIMINATED" : "COMMAND CENTER DESTROYED", C_WHITE);
    gfx_rect(40, 62, 160, 1, C_EDGE);
    gfx_text(44, 68, "TIME", C_DIM); gfx_text(44, 78, clock, C_WHITE);
    gfx_text(98, 68, "UNITS", C_DIM); gfx_num(98, 78, units, C_WHITE);
    gfx_text(146, 68, "BUILDINGS", C_DIM); gfx_num(146, 78, buildings, C_WHITE);
    ui_key(ui_key(58, 99, "A", "RETRY", C_WHITE), 99, "B", "TITLE SCREEN", C_DIM);
}
