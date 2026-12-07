/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Frontier construction with more than one worker, saved mid-case.
 *
 *   frontier_multi_builder write DIR       run every case to its save point,
 *                                          save with the pause menu, export
 *                                          SRAM and the uninterrupted control
 *   frontier_multi_builder resume DIR N    boot with only case N's SRAM, load
 *                                          from the title and repeat checks
 *
 * Frontier's construction rule: a foundation is paid once when placed and
 * has at most one builder. Each update a builder in range adds one unit of
 * progress. Progress stays with the foundation while it stands, whoever
 * leaves; any worker may resume an unattended player foundation without a
 * further charge (a CPU does not do this yet; see case 6). A destroyed
 * foundation is lost without refund. Only a
 * player Refinery foundation can be cancelled, for 75% of its cost. Every
 * worker assigned to a foundation that disappears returns to idle. */
#include "../common/gba.c"
#include "../starcraft/game.c"
#include <stdio.h>
#include <stdlib.h>

enum { CONTINUE_UPDATES = 60, CASE_COUNT = 6 };

static const char *case_name = "setup";
static void check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Frontier multi-builder %s: %s (frame %d)\n", case_name, message, frame);
        exit(1);
    }
}

static void press(u16 key)
{
    game_update(key, key);
    game_update(0, 0);
}

/* The persisted match state used for the save, control and cold-load checks. */
typedef struct {
    Unit u[MAX_UNITS];
    Building b[MAX_BUILDINGS];
    Mineral m[MAX_MINERALS];
    Sc64AiState ai[3];
    int minerals, gas, supply_used, supply_cap, frame;
    u32 seed;
} State;

static void capture(State *s)
{
    memset(s, 0, sizeof *s);
    memcpy(s->u, u, sizeof u);
    memcpy(s->b, b, sizeof b);
    memcpy(s->m, m, sizeof m);
    memcpy(s->ai, skirmish_ai, sizeof skirmish_ai);
    s->minerals = minerals; s->gas = gas; s->supply_used = supply_used;
    s->supply_cap = supply_cap; s->frame = frame; s->seed = seed;
}

static void expect_state(const State *want, const char *label)
{
    State got;
    capture(&got);
    if (!memcmp(want, &got, sizeof got)) return;
    for (int i = 0; i < MAX_UNITS; ++i)
        if (memcmp(&want->u[i], &got.u[i], sizeof got.u[i]))
            fprintf(stderr, "  unit %d: order %d/%d target %d/%d x %d/%d y %d/%d hp %d/%d\n", i,
                    want->u[i].order, got.u[i].order, want->u[i].target, got.u[i].target,
                    want->u[i].x, got.u[i].x, want->u[i].y, got.u[i].y, want->u[i].hp, got.u[i].hp);
    for (int i = 0; i < MAX_BUILDINGS; ++i)
        if (memcmp(&want->b[i], &got.b[i], sizeof got.b[i]))
            fprintf(stderr, "  building %d: alive %d/%d progress %d/%d\n", i, want->b[i].alive,
                    got.b[i].alive, want->b[i].build_progress, got.b[i].build_progress);
    fprintf(stderr, "  minerals %d/%d frame %d/%d\n", want->minerals, got.minerals, want->frame, got.frame);
    check(0, label);
}

/* Slots named by a case, kept beside its SRAM so both processes agree. */
typedef struct {
    int foundation, builder, helper, cpu_foundation, minerals_paid, progress;
} Roles;
static Roles roles;

static void select_only(int unit)
{
    for (int i = 0; i < MAX_UNITS; ++i) u[i].selected = i == unit;
    selected_building = -1;
    field_ui_refresh();
}

static void cursor_on(int x, int y)
{
    cx = x; cy = y;
}

static int player_worker(int nth)
{
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == SIDE && u[i].type == U_SCV && !nth--) return i;
    return -1;
}

static int builders_of(int slot)
{
    int n = 0;
    for (int i = 0; i < MAX_UNITS; ++i) n += u[i].alive && u[i].order == ORDER_BUILD && u[i].target == slot;
    return n;
}

static void ticks(int n)
{
    for (int i = 0; i < n; ++i) game_update(0, 0);
    check(screen == SCREEN_PLAY, "match continues");
}

/* No worker may keep a construction order whose foundation is gone or done. */
static void check_no_dead_orders(void)
{
    for (int i = 0; i < MAX_UNITS; ++i) {
        if (!u[i].alive || u[i].order != ORDER_BUILD) continue;
        int t = u[i].target;
        check(t >= 0 && t < MAX_BUILDINGS && b[t].alive && b[t].under_construction &&
              b[t].owner == u[i].owner, "every builder holds a live foundation of its own");
    }
}

static void start_match(void)
{
    game_init();
    press(KEY_DOWN); press(KEY_LEFT);  /* Transit Yard against one CPU */
    press(KEY_A);
    check(screen == SCREEN_PLAY && skirmish_bots == 1, "match starts");
    /* Hold the player's economy still so mineral totals are exact. */
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == SIDE) { u[i].order = ORDER_IDLE; u[i].carry = 0; u[i].target = -1; }
    minerals = 1000;
    ticks(2);
}

/* Place a player foundation with a selected worker, as the menu does. */
static int place(int worker, int type)
{
    int hall = owner_command_center(SIDE);
    int before = minerals;
    select_only(worker);
    for (int r = 56; r < 200; r += 8)
        for (int dx = -r; dx <= r; dx += 8) {
            int x = b[hall].x + dx, y = b[hall].y + r;
            if (type == B_REFINERY) {
                int g = -1;
                for (int k = 0; k < geyser_count; ++k)
                    if (can_place(B_REFINERY, geysers[k].x, geysers[k].y)) { g = k; break; }
                if (g < 0) return -1;
                x = geysers[g].x; y = geysers[g].y;
            } else if (!can_place(type, x, y)) continue;
            cursor_on(x, y);
            start_build(type);
            check(u[worker].order == ORDER_BUILD, "worker accepts the build");
            check(minerals == before - building_cost(type), "placement charges the cost once");
            return u[worker].target;
        }
    return -1;
}

static int try_join(int worker, int slot)
{
    select_only(worker);
    cursor_on(b[slot].x, b[slot].y);
    int offered = field_ui_a_action() == UI_A_RESUME;
    int joined = construction_resume_selected(worker);
    check(offered == joined, "the A prompt matches what A does");
    return joined;
}

/* Walk the builder into range and measure progress per update. */
static void build_until_in_range(int slot)
{
    for (int guard = 0; guard < 900 && b[slot].build_progress == roles.progress; ++guard) game_update(0, 0);
    check(b[slot].build_progress > roles.progress, "builder reaches the foundation");
}

/* ---- Case 1: a second worker cannot join an attended foundation. ------ */
static void join_setup(void)
{
    roles.builder = player_worker(0);
    roles.helper = player_worker(1);
    roles.foundation = place(roles.builder, B_BARRACKS);
    roles.minerals_paid = minerals;
    roles.progress = 0;
    build_until_in_range(roles.foundation);
    int order = u[roles.helper].order;
    check(!try_join(roles.helper, roles.foundation), "second worker is refused");
    check(u[roles.helper].order == order && minerals == roles.minerals_paid && builders_of(roles.foundation) == 1,
          "a refused join changes no order or balance");
    roles.progress = b[roles.foundation].build_progress;
}

static void join_after(void)
{
    int start = b[roles.foundation].build_progress;
    ticks(30);
    check(b[roles.foundation].build_progress == start + 30, "one builder adds one unit per update");
    check(!try_join(roles.helper, roles.foundation), "the join stays refused after loading");
    for (int guard = 0; guard < 2000 && b[roles.foundation].under_construction; ++guard) game_update(0, 0);
    check(!b[roles.foundation].under_construction && u[roles.builder].order == ORDER_IDLE &&
          minerals == roles.minerals_paid, "completes once with no further charge");
}

/* ---- Case 2: the builder walks away; another worker resumes. ---------- */
static void moved_setup(void)
{
    roles.builder = player_worker(0);
    roles.helper = player_worker(1);
    roles.foundation = place(roles.builder, B_DEPOT);
    roles.minerals_paid = minerals;
    roles.progress = 0;
    build_until_in_range(roles.foundation);
    ticks(40);
    select_only(roles.builder);
    issue_order(ORDER_MOVE, u[roles.builder].x - 96, u[roles.builder].y - 64);
    roles.progress = b[roles.foundation].build_progress;
    check(builders_of(roles.foundation) == 0, "moving the builder leaves the foundation unattended");
}

static void moved_after(void)
{
    ticks(30);
    check(b[roles.foundation].build_progress == roles.progress && b[roles.foundation].under_construction,
          "unattended progress is kept, not lost or advanced");
    u[roles.helper].carry = 8;
    check(try_join(roles.helper, roles.foundation), "another worker can resume");
    check(u[roles.helper].carry == 8, "a resuming worker keeps its cargo");
    check(!try_join(roles.builder, roles.foundation), "the first builder cannot then double up");
    int cap = supply_cap;
    for (int guard = 0; guard < 2000 && b[roles.foundation].under_construction; ++guard) game_update(0, 0);
    check(!b[roles.foundation].under_construction && supply_cap == cap + 16 &&
          minerals == roles.minerals_paid && u[roles.helper].order == ORDER_IDLE,
          "resumed depot completes once, adds supply once and charges nothing");
    /* The kept cargo is delivered on the next mining trip. */
    int patch = -1;
    for (int i = 0; i < MAX_MINERALS && patch < 0; ++i)
        if (m[i].amount > 0 && dist2(m[i].x, m[i].y, b[owner_command_center(SIDE)].x, b[owner_command_center(SIDE)].y) < 160 * 160) patch = i;
    check(patch >= 0, "home mineral patch");
    u[roles.helper].order = ORDER_MINE; u[roles.helper].target = patch;
    for (int guard = 0; guard < 900 && minerals == roles.minerals_paid; ++guard) game_update(0, 0);
    check(minerals == roles.minerals_paid + 8, "the cargo carried through construction is delivered");
}

/* ---- Case 3: the builder is killed; nobody takes over, then one does. - */
static void killed_setup(void)
{
    roles.builder = player_worker(0);
    roles.helper = player_worker(1);
    roles.foundation = place(roles.builder, B_DEPOT);
    roles.minerals_paid = minerals;
    roles.progress = 0;
    build_until_in_range(roles.foundation);
    ticks(25);
    hit_target(roles.builder, 1000, U_MARINE, ENEMY);
    check(!u[roles.builder].alive, "builder killed");
    roles.progress = b[roles.foundation].build_progress;
}

static void killed_after(void)
{
    ticks(300);
    check(b[roles.foundation].alive && b[roles.foundation].build_progress == roles.progress,
          "an abandoned foundation keeps its progress");
    check(try_join(roles.helper, roles.foundation), "a new worker resumes it");
    for (int guard = 0; guard < 2000 && b[roles.foundation].under_construction; ++guard) game_update(0, 0);
    check(!b[roles.foundation].under_construction && minerals == roles.minerals_paid,
          "completes with no further charge");
}

/* ---- Case 4: Refinery cancelled while its builder is still walking. --- */
static void cancel_setup(void)
{
    roles.builder = player_worker(0);
    roles.foundation = place(roles.builder, B_REFINERY);
    check(roles.foundation >= 0, "player refinery site");
    roles.minerals_paid = minerals;
    roles.progress = b[roles.foundation].build_progress;
    ticks(3);
    check(b[roles.foundation].build_progress == 0 && builders_of(roles.foundation) == 1,
          "builder still en route at the save");
}

static void cancel_after(void)
{
    selected_building = roles.foundation;
    check(paid_refinery_cancel_available(&b[roles.foundation]), "player refinery foundation offers cancel");
    check(cancel_paid_refinery(roles.foundation), "cancel");
    check(minerals == roles.minerals_paid + building_cost(B_REFINERY) * 3 / 4,
          "cancel refunds 75% once");
    check(u[roles.builder].order == ORDER_IDLE && u[roles.builder].target == -1 && !b[roles.foundation].alive,
          "the en-route builder is released at once");
    check(!cancel_paid_refinery(roles.foundation) && minerals == roles.minerals_paid + 75, "no second refund");
    ticks(30);
    check_no_dead_orders();
}

/* ---- Case 5: an attended foundation is destroyed. --------------------- */
static void destroyed_setup(void)
{
    roles.builder = player_worker(0);
    roles.helper = player_worker(1);
    roles.foundation = place(roles.builder, B_BARRACKS);
    roles.minerals_paid = minerals;
    roles.progress = 0;
    build_until_in_range(roles.foundation);
    ticks(10);
    /* Destroyed after its builder's update: the save holds the dead target. */
    hit_target(MAX_UNITS + roles.foundation, 5000, U_MARINE, ENEMY);
    check(!b[roles.foundation].alive && u[roles.builder].order == ORDER_BUILD,
          "the builder's order still names the dead foundation at the save");
}

static void destroyed_after(void)
{
    ticks(1);
    check(u[roles.builder].order == ORDER_IDLE && u[roles.builder].target == -1,
          "the builder is released on its next update");
    check(minerals == roles.minerals_paid, "a destroyed foundation is not refunded");
    /* A foundation that takes a freed slot before the dead one's builder
     * has updated must not adopt that builder. */
    int slot = place(roles.helper, B_DEPOT);
    check(slot >= 0 && builders_of(slot) == 1, "a new foundation has one builder");
    hit_target(MAX_UNITS + slot, 5000, U_MARINE, ENEMY);
    check(!b[slot].alive && u[roles.helper].order == ORDER_BUILD, "destroyed before its builder updates");
    int third = player_worker(2);
    check(place(third, B_DEPOT) == slot, "the next foundation reuses the freed slot");
    check(builders_of(slot) == 1 && u[third].target == slot && u[roles.helper].order == ORDER_IDLE &&
          u[roles.helper].target == -1, "slot reuse does not revive the old order");
    check(minerals == roles.minerals_paid - 2 * building_cost(B_DEPOT), "each placement charged once, no refunds");
    ticks(30);
    check_no_dead_orders();
}

/* ---- Case 6: the CPU's barracks builder is killed. --------------------- */
static void cpu_setup(void)
{
    int owner = skirmish_owner_ids[0];
    roles.cpu_foundation = -1;
    for (int guard = 0; guard < 6000 && roles.cpu_foundation < 0; ++guard) {
        game_update(0, 0);
        for (int i = 0; i < MAX_BUILDINGS; ++i)
            if (b[i].alive && b[i].owner == owner && b[i].type == B_BARRACKS && b[i].under_construction &&
                builders_of(i) && b[i].build_progress > 30) roles.cpu_foundation = i;
    }
    check(roles.cpu_foundation >= 0, "CPU starts a barracks");
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].order == ORDER_BUILD && u[i].target == roles.cpu_foundation) roles.builder = i;
    hit_target(roles.builder, 1000, U_MARINE, SIDE);
    check(!u[roles.builder].alive, "CPU builder killed");
    roles.progress = b[roles.cpu_foundation].build_progress;
}

/* Current rule, pending an owner decision: a CPU never resumes a foundation
 * whose builder died. It keeps its progress, no worker holds a dead order,
 * and the CPU does not pay for a second barracks while it stands. */
static void cpu_after(void)
{
    int slot = roles.cpu_foundation, owner = skirmish_owner_ids[0];
    ticks(1200);
    check(b[slot].alive && b[slot].under_construction && b[slot].build_progress == roles.progress &&
          !builders_of(slot), "the orphaned CPU foundation keeps its progress without a builder");
    int barracks = 0;
    for (int i = 0; i < MAX_BUILDINGS; ++i) barracks += b[i].alive && b[i].owner == owner && b[i].type == B_BARRACKS;
    check(barracks == 1, "the CPU does not pay for a second barracks");
    check_no_dead_orders();
}

static const struct {
    const char *name;
    void (*setup)(void), (*after)(void);
} cases[CASE_COUNT] = {
    {"second-worker-join", join_setup, join_after},
    {"builder-moved-away", moved_setup, moved_after},
    {"builder-killed", killed_setup, killed_after},
    {"refinery-cancel-en-route", cancel_setup, cancel_after},
    {"foundation-destroyed", destroyed_setup, destroyed_after},
    {"cpu-builder-killed", cpu_setup, cpu_after},
};

static void path_of(char *out, size_t size, const char *dir, int n, const char *what)
{
    snprintf(out, size, "%s/case-%d.%s", dir, n, what);
}

static void write_file(const char *dir, int n, const char *what, const void *data, size_t size)
{
    char path[512];
    path_of(path, sizeof path, dir, n, what);
    FILE *f = fopen(path, "wb");
    check(f && fwrite(data, 1, size, f) == size && !fclose(f), "write fixture file");
}

static void read_file(const char *dir, int n, const char *what, void *data, size_t size)
{
    char path[512];
    path_of(path, sizeof path, dir, n, what);
    FILE *f = fopen(path, "rb");
    check(f && fread(data, 1, size, f) == size && fgetc(f) == EOF && !fclose(f), "read fixture file");
}

static void run_to_frame(int target)
{
    for (int guard = 0; frame < target && guard < 4 * CONTINUE_UPDATES; ++guard) game_update(0, 0);
    check(frame == target && screen == SCREEN_PLAY, "continued play reaches the sampled frame");
}

static void write_phase(const char *dir)
{
    gba_init();
    for (int n = 0; n < CASE_COUNT; ++n) {
        static State saved, next, later;
        case_name = cases[n].name;
        memset(&roles, -1, sizeof roles);
        start_match();
        cases[n].setup();
        press(KEY_START);
        check(screen == SCREEN_PAUSE, "pause");
        press(KEY_B);
        check(pause_notice == 1, "pause B saves mid-case");
        capture(&saved);
        write_file(dir, n, "sram", host_save, sizeof host_save);
        write_file(dir, n, "roles", &roles, sizeof roles);
        game_update(KEY_START, KEY_START);
        check(screen == SCREEN_PLAY && frame == saved.frame, "resume");
        run_to_frame(saved.frame + 1);
        capture(&next);
        run_to_frame(saved.frame + CONTINUE_UPDATES);
        capture(&later);
        write_file(dir, n, "saved", &saved, sizeof saved);
        write_file(dir, n, "next", &next, sizeof next);
        write_file(dir, n, "later", &later, sizeof later);
        cases[n].after();
        printf("Frontier multi-builder %s: control passed\n", case_name);
    }
}

static void resume_phase(const char *dir, int n)
{
    static State saved, next, later;
    check(n >= 0 && n < CASE_COUNT, "case index");
    case_name = cases[n].name;
    read_file(dir, n, "sram", host_save, sizeof host_save);
    read_file(dir, n, "roles", &roles, sizeof roles);
    read_file(dir, n, "saved", &saved, sizeof saved);
    read_file(dir, n, "next", &next, sizeof next);
    read_file(dir, n, "later", &later, sizeof later);
    gba_init();
    game_init();
    game_update(KEY_B, KEY_B);
    check(screen == SCREEN_PLAY && frame == saved.frame, "title B loads the mid-case save");
    expect_state(&saved, "cold load matches the save");
    run_to_frame(saved.frame + 1);
    expect_state(&next, "next update matches the control");
    run_to_frame(saved.frame + CONTINUE_UPDATES);
    expect_state(&later, "60 updates later matches the control");
    cases[n].after();
    printf("Frontier multi-builder %s: cold load matches the control and passes\n", case_name);
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "write")) write_phase(argv[2]);
    else if (argc == 4 && !strcmp(argv[1], "resume")) resume_phase(argv[2], atoi(argv[3]));
    else {
        fprintf(stderr, "usage: %s write DIR | resume DIR CASE\n", argv[0]);
        return 2;
    }
    return 0;
}
