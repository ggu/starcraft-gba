/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Frontier skirmish save at full population, resumed in a fresh process.
 *
 *   frontier_dense_save write DIR   build a full match, save it with the pause
 *                                   menu, export SRAM and the uninterrupted
 *                                   control states, then probe the limits
 *   frontier_dense_save resume DIR  boot with only DIR/sram.bin, load from the
 *                                   title and compare with the control
 *
 * The match fills all MAX_UNITS unit slots and all MAX_BUILDINGS building
 * slots of a three-CPU Stone Gardens game. Player units carry move,
 * attack-move, attack-target, mining and construction orders with targets,
 * three player foundations sit at known progress and every bank holds a
 * non-trivial balance. Campaign progress shares the cartridge and must
 * survive every write. */
#include "../common/gba.c"
#include "../starcraft/game.c"
#include <stdio.h>
#include <stdlib.h>

#define SRAM_FILE "sram.bin"
#define SAVED_FILE "saved.state"
#define NEXT_FILE "next1.state"
#define LATER_FILE "next60.state"
enum { CONTINUE_UPDATES = 60, CAMPAIGN_DONE = 7 };

static void check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Frontier dense save: %s (frame %d)\n", message, frame);
        exit(1);
    }
}

static void press(u16 key)
{
    game_update(key, key);
    game_update(0, 0);
}

/* Everything the match record persists, in comparable form. */
typedef struct {
    Unit u[MAX_UNITS];
    Building b[MAX_BUILDINGS];
    Mineral m[MAX_MINERALS];
    Tracer tracers[MAX_TRACERS];
    u8 explored[sizeof explored];
    Sc64AiState ai[3];
    int minerals, gas, supply_used, supply_cap, frame;
    int enemy_timer, wave, weapons_level, armor_level, weapons_research, armor_research, train_type;
    int bots, map, human, team, geyser_count, geyser_x[MAX_RACE_GEYSERS], geyser_y[MAX_RACE_GEYSERS];
    u8 cpu[3];
    u32 seed;
} State;

static void capture(State *s)
{
    memset(s, 0, sizeof *s);
    memcpy(s->u, u, sizeof u);
    memcpy(s->b, b, sizeof b);
    memcpy(s->m, m, sizeof m);
    memcpy(s->tracers, tracers, sizeof tracers);
    memcpy(s->explored, explored, sizeof explored);
    memcpy(s->ai, skirmish_ai, sizeof skirmish_ai);
    s->minerals = minerals; s->gas = gas; s->supply_used = supply_used;
    s->supply_cap = supply_cap; s->frame = frame; s->enemy_timer = enemy_timer;
    s->wave = wave; s->weapons_level = weapons_level; s->armor_level = armor_level;
    s->weapons_research = weapons_research; s->armor_research = armor_research;
    s->train_type = train_type; s->bots = skirmish_bots; s->map = original_skirmish_map;
    s->human = frontier_human_faction; s->team = frontier_cpu_team;
    memcpy(s->cpu, frontier_cpu_faction, sizeof s->cpu);
    s->geyser_count = geyser_count;
    for (int i = 0; i < MAX_RACE_GEYSERS; ++i) { s->geyser_x[i] = geysers[i].x; s->geyser_y[i] = geysers[i].y; }
    s->seed = seed;
}

#define UNIT_FIELDS(X) X(x) X(y) X(hp) X(maxhp) X(owner) X(type) X(alive) X(selected) \
    X(cd) X(order) X(tx) X(ty) X(carry) X(build) X(work_timer) X(armor) X(weapon) \
    X(target) X(path_timer) X(path_retry) X(path_x) X(path_y)
#define BUILDING_FIELDS(X) X(x) X(y) X(hp) X(maxhp) X(owner) X(type) X(alive) \
    X(queue_head) X(queue_count) X(queue_progress) X(build_progress) X(under_construction) X(level)

/* Name the first differences before failing, so a regression is actionable. */
static int report_differences(const State *want, const State *got, const char *label)
{
    int shown = 0;
#define UNIT_DIFF(f) if (want->u[i].f != got->u[i].f && shown++ < 12) \
        fprintf(stderr, "  %s unit %d .%s: %d != %d\n", label, i, #f, (int)want->u[i].f, (int)got->u[i].f);
#define BUILDING_DIFF(f) if (want->b[i].f != got->b[i].f && shown++ < 12) \
        fprintf(stderr, "  %s building %d .%s: %d != %d\n", label, i, #f, (int)want->b[i].f, (int)got->b[i].f);
    for (int i = 0; i < MAX_UNITS; ++i) { UNIT_FIELDS(UNIT_DIFF) }
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        BUILDING_FIELDS(BUILDING_DIFF)
        if (memcmp(want->b[i].queue, got->b[i].queue, sizeof want->b[i].queue) && shown++ < 12)
            fprintf(stderr, "  %s building %d queue differs\n", label, i);
    }
#define SCALAR_DIFF(f) if (want->f != got->f && shown++ < 24) \
        fprintf(stderr, "  %s %s: %d != %d\n", label, #f, (int)want->f, (int)got->f);
    SCALAR_DIFF(minerals) SCALAR_DIFF(gas) SCALAR_DIFF(supply_used) SCALAR_DIFF(supply_cap)
    SCALAR_DIFF(frame) SCALAR_DIFF(seed) SCALAR_DIFF(bots) SCALAR_DIFF(map) SCALAR_DIFF(human)
    if (memcmp(want->m, got->m, sizeof want->m) && shown++ < 24) fprintf(stderr, "  %s minerals fields differ\n", label);
    if (memcmp(want->ai, got->ai, sizeof want->ai) && shown++ < 24) fprintf(stderr, "  %s CPU banks differ\n", label);
    if (memcmp(want->explored, got->explored, sizeof want->explored) && shown++ < 24)
        fprintf(stderr, "  %s exploration differs\n", label);
    if (memcmp(want->tracers, got->tracers, sizeof want->tracers) && shown++ < 24)
        fprintf(stderr, "  %s tracers differ\n", label);
    if (!shown && memcmp(want, got, sizeof *want)) { fprintf(stderr, "  %s other state differs\n", label); shown = 1; }
    return shown;
}

static void expect_state(const State *want, const char *label)
{
    State got;
    capture(&got);
    if (report_differences(want, &got, label)) {
        fprintf(stderr, "Frontier dense save: %s differs from the uninterrupted control\n", label);
        exit(1);
    }
}

static void write_file(const char *dir, const char *name, const void *data, size_t size)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    check(f && fwrite(data, 1, size, f) == size && !fclose(f), "write fixture file");
}

static void read_file(const char *dir, const char *name, void *data, size_t size)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    check(f && fread(data, 1, size, f) == size && fgetc(f) == EOF && !fclose(f),
          "read fixture file written by the write phase");
}

/* Advance neutral updates until the world clock reaches the given frame. */
static void run_to_frame(int target)
{
    for (int guard = 0; frame < target && guard < 4 * CONTINUE_UPDATES; ++guard) game_update(0, 0);
    check(frame == target && screen == SCREEN_PLAY, "continued play reaches the sampled frame");
}

static int walkable_point(int x, int y)
{
    if (x < 16 || y < 16 || x >= WORLD_W - 16 || y >= WORLD_H - 16) return 0;
    return !terrain_blocked(x / 16, y / 16);
}

/* Open ground in a growing ring around a centre. */
static int open_point(int cx0, int cy0, int *cursor, int *x, int *y)
{
    static const int dx[16] = {16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6, 0, 6, 11, 15};
    static const int dy[16] = {0, 6, 11, 15, 16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6};
    for (; *cursor < 4096; ++*cursor) {
        int ring = 3 + *cursor / 16, step = *cursor % 16;
        *x = cx0 + dx[step] * ring / 2;
        *y = cy0 + dy[step] * ring / 2;
        if (!walkable_point(*x, *y)) continue;
        ++*cursor;
        return 1;
    }
    return 0;
}

static int spawn_near(int owner, int type, int cx0, int cy0, int *cursor)
{
    int x, y;
    return open_point(cx0, cy0, cursor, &x, &y) ? spawn_unit(owner, type, x, y) : -1;
}

static int place_near(int owner, int type, int cx0, int cy0, int constructing)
{
    for (int r = 48; r < 480; r += 8)
        for (int a = 0; a < 32; ++a) {
            static const int c[32] = {64, 63, 59, 53, 45, 36, 24, 12, 0, -12, -24, -36, -45, -53, -59, -63,
                                      -64, -63, -59, -53, -45, -36, -24, -12, 0, 12, 24, 36, 45, 53, 59, 63};
            int x = cx0 + c[a] * r / 64, y = cy0 + c[(a + 8) & 31] * r / 64;
            if (x < 24 || y < 24 || x >= WORLD_W - 24 || y >= WORLD_H - 24 || !can_place(type, x, y)) continue;
            return spawn_build(owner, type, x, y, constructing);
        }
    return -1;
}

static int live_units(void)
{
    int n = 0;
    for (int i = 0; i < MAX_UNITS; ++i) n += u[i].alive != 0;
    return n;
}

static int live_buildings(void)
{
    int n = 0;
    for (int i = 0; i < MAX_BUILDINGS; ++i) n += b[i].alive != 0;
    return n;
}

static int count_orders(int owner, int order)
{
    int n = 0;
    for (int i = 0; i < MAX_UNITS; ++i)
        n += u[i].alive && u[i].owner == owner && u[i].order == order;
    return n;
}

static void start_dense_match(void)
{
    game_init();
    press(KEY_RIGHT);                          /* Stone Gardens */
    press(KEY_DOWN); press(KEY_RIGHT);         /* three CPUs */
    check(original_skirmish_map == 1 && skirmish_bots == 3, "three-CPU Stone Gardens setup");
    press(KEY_A);
    check(screen == SCREEN_PLAY, "match starts");
    for (int tick = 0; tick < 900; ++tick) game_update(0, 0);
    check(screen == SCREEN_PLAY, "match still running before the fill");
}

/* Fill both pools and give the player's units mixed live orders. */
static void fill_match(int foundation[3])
{
    static const int progress[3] = {137, 412, 689};
    int hall = owner_command_center(SIDE);
    check(hall >= 0, "player hall");
    int hx = b[hall].x, hy = b[hall].y;

    /* Three player foundations at fixed progress, two with a builder in
     * range and one with its builder still walking there. */
    static const int types[3] = {B_DEPOT, B_BARRACKS, B_DEPOT};
    for (int k = 0; k < 3; ++k) {
        foundation[k] = place_near(SIDE, types[k], hx, hy, 1);
        check(foundation[k] >= 0, "player foundation placed");
        b[foundation[k]].build_progress = progress[k];
    }
    /* A completed player refinery on the first free geyser. (The starting
     * depot of this map's north-west base sits within the refinery
     * clearance of its own geyser.) */
    int refinery = -1;
    for (int g = 0; g < geyser_count && refinery < 0; ++g)
        if (can_place(B_REFINERY, geysers[g].x, geysers[g].y))
            refinery = spawn_build(SIDE, B_REFINERY, geysers[g].x, geysers[g].y, 0);
    check(refinery >= 0, "player refinery on a nearby geyser");
    /* Remaining building slots: completed depots and CPU foundations. */
    for (int owner_index = 0; live_buildings() < MAX_BUILDINGS; owner_index = (owner_index + 1) & 3) {
        int owner = owner_index ? skirmish_owner_ids[owner_index - 1] : SIDE;
        int base = owner_command_center(owner);
        if (base < 0) continue;
        int slot = place_near(owner, B_DEPOT, b[base].x, b[base].y, owner != SIDE && (live_buildings() & 1));
        check(slot >= 0, "building pool fills");
        if (owner == SIDE && !b[slot].under_construction) supply_cap += 16;
        if (b[slot].under_construction) b[slot].build_progress = 50 + slot;
    }

    int cursor[4] = {0, 0, 0, 0};
    int builders[3], mineral = -1, best = 1 << 30;
    for (int k = 0; k < 3; ++k) {
        int c = 0;
        builders[k] = spawn_near(SIDE, U_SCV, b[foundation[k]].x, b[foundation[k]].y, &c);
        check(builders[k] >= 0, "builder spawned");
    }
    /* Builder 2 starts away from its foundation and must walk. */
    {
        int c = 64;
        int far = spawn_near(SIDE, U_SCV, hx, hy, &c);
        check(far >= 0, "far builder spawned");
        u[builders[2]].alive = 0;
        builders[2] = far;
    }
    for (int k = 0; k < 3; ++k) {
        Unit *q = &u[builders[k]];
        q->order = ORDER_BUILD; q->target = foundation[k];
        q->tx = b[foundation[k]].x; q->ty = b[foundation[k]].y;
    }
    for (int i = 0; i < MAX_MINERALS; ++i) {
        int d = dist2(m[i].x, m[i].y, hx, hy);
        if (m[i].amount > 0 && d < best) { best = d; mineral = i; }
    }
    check(mineral >= 0, "player mineral field");

    /* Fill the unit pool, alternating owners. */
    for (int owner_index = 0; live_units() < MAX_UNITS; owner_index = (owner_index + 1) & 3) {
        int owner = owner_index ? skirmish_owner_ids[owner_index - 1] : SIDE;
        int base = owner_command_center(owner);
        if (base < 0) continue;
        int type = owner == SIDE && (cursor[owner_index] % 3 == 0) ? U_SCV : U_MARINE;
        int slot = spawn_near(owner, type, b[base].x, b[base].y, &cursor[owner_index]);
        check(slot >= 0, "unit pool fills");
    }
    check(live_units() == MAX_UNITS && live_buildings() == MAX_BUILDINGS, "both pools are full");

    /* Player orders: every other player unit gets a mixed order. Four
     * fighters engage a CPU hall so combat runs during the comparison. */
    int target_hall = owner_command_center(skirmish_owner_ids[0]);
    int n = 0, engaged = 0, gas_workers = 0;
    for (int i = 0; i < MAX_UNITS; ++i) {
        Unit *q = &u[i];
        if (!q->alive || q->owner != SIDE || q->order == ORDER_BUILD) continue;
        q->selected = (n % 4) == 0;
        if (IS_WORKER(q->type) && gas_workers < 3) {
            q->order = ORDER_GAS; q->target = refinery; q->carry = gas_workers ? 4 : 0;
            ++gas_workers;
        } else if (IS_WORKER(q->type)) {
            q->order = ORDER_MINE; q->target = mineral; q->carry = (n & 1) ? 8 : 0;
            q->work_timer = n % 5;
        } else if (engaged < 4) {
            int c = 48 + 4 * engaged;
            check(open_point(b[target_hall].x, b[target_hall].y, &c, &q->x, &q->y), "open ground near a CPU hall");
            q->order = ORDER_ATTACK_MOVE; q->tx = b[target_hall].x; q->ty = b[target_hall].y;
            ++engaged;
        } else if (n % 2 == 0) {
            q->order = ORDER_MOVE; q->tx = WORLD_W / 2 + (n % 7) * 8; q->ty = WORLD_H / 2;
        } else {
            int base = owner_command_center(skirmish_owner_ids[n % 3]);
            q->order = ORDER_ATTACK_MOVE; q->tx = b[base].x; q->ty = b[base].y;
        }
        ++n;
    }
    minerals = 4321;
    gas = 765;
    for (int k = 0; k < skirmish_bots; ++k) {
        skirmish_ai[k].minerals = (unsigned short)(900 + 111 * k);
        skirmish_ai[k].gas = (unsigned short)(40 + 7 * k);
    }
    /* Normal provider accounting from the filled table. */
    supply_cap = 0;
    for (int i = 0; i < MAX_BUILDINGS; ++i)
        if (b[i].alive && b[i].owner == SIDE && !b[i].under_construction)
            supply_cap += b[i].type == B_COMMAND ? 20 : b[i].type == B_DEPOT ? 16 : 0;
    supply_used = 0;
    for (int i = 0; i < MAX_UNITS; ++i)
        if (u[i].alive && u[i].owner == SIDE) supply_used += unit_supply(u[i].type);
}

static void write_phase(const char *dir)
{
    int foundation[3];
    printf("Frontier dense save: match record %u bytes of %u (progress tail at %u); "
           "pools %d units, %d buildings, %d mineral fields\n",
           (unsigned)sizeof(SaveData), (unsigned)FRONTIER_CAMPAIGN_MATCH_PAYLOAD_MAX,
           (unsigned)(SAVE_SLOT_SIZE - FRONTIER_CAMPAIGN_SAVE_BYTES), MAX_UNITS, MAX_BUILDINGS, MAX_MINERALS);
    gba_init();
    frontier_campaign_progress_save(SC_FRONTIER_FACTION, CAMPAIGN_DONE);
    start_dense_match();
    check(frontier_campaign_completed == CAMPAIGN_DONE, "campaign progress loaded at boot");
    fill_match(foundation);
    /* One live update so every order has been processed once. */
    game_update(0, 0);
    check(screen == SCREEN_PLAY && live_units() == MAX_UNITS && live_buildings() == MAX_BUILDINGS,
          "full pools survive a live update");
    check(count_orders(SIDE, ORDER_MOVE) && count_orders(SIDE, ORDER_GAS) == 3 &&
          count_orders(SIDE, ORDER_ATTACK_MOVE) && count_orders(SIDE, ORDER_MINE) &&
          count_orders(SIDE, ORDER_BUILD) == 3, "player units hold mixed orders");
    check(b[foundation[0]].build_progress == 138 && b[foundation[1]].build_progress == 413 &&
          b[foundation[2]].build_progress == 689, "in-range builders advance, the walking one does not");

    u8 progress_tail[2][FRONTIER_CAMPAIGN_SAVE_BYTES];
    for (int s = 0; s < 2; ++s) memcpy(progress_tail[s], host_save + s * SAVE_SLOT_SIZE + FRONTIER_CAMPAIGN_SAVE_OFFSET, FRONTIER_CAMPAIGN_SAVE_BYTES);

    press(KEY_START);
    check(screen == SCREEN_PAUSE, "pause");
    State saved, next, later;
    capture(&saved);
    press(KEY_B);
    check(screen == SCREEN_PAUSE && pause_notice == 1, "pause B reports GAME SAVED");
    for (int s = 0; s < 2; ++s)
        check(!memcmp(progress_tail[s], host_save + s * SAVE_SLOT_SIZE + FRONTIER_CAMPAIGN_SAVE_OFFSET,
                      FRONTIER_CAMPAIGN_SAVE_BYTES), "full-population save leaves campaign progress intact");
    expect_state(&saved, "saving");
    write_file(dir, SRAM_FILE, host_save, sizeof host_save);
    write_file(dir, SAVED_FILE, &saved, sizeof saved);

    /* Uninterrupted control: resume and play on with no input. */
    game_update(KEY_START, KEY_START);
    check(screen == SCREEN_PLAY && frame == saved.frame, "resume without advancing");
    run_to_frame(saved.frame + 1);
    capture(&next);
    run_to_frame(saved.frame + CONTINUE_UPDATES);
    capture(&later);
    {
        int moved = 0, damaged = 0, gathered = 0;
        for (int i = 0; i < MAX_UNITS; ++i) {
            const Unit *a = &saved.u[i], *z = &later.u[i];
            moved += a->alive && z->alive && (a->x != z->x || a->y != z->y);
            damaged += a->alive && (!z->alive || z->hp < a->hp);
            gathered += a->alive && z->alive && IS_WORKER(a->type) && a->carry != z->carry;
        }
        int built = 0;
        for (int k = 0; k < 3; ++k)
            built += later.b[foundation[k]].build_progress > saved.b[foundation[k]].build_progress;
        printf("Frontier dense save: control window moved %d units, damaged %d, changed %d worker loads, "
               "advanced %d foundations\n", moved, damaged, gathered, built);
        check(moved >= 20 && damaged > 0 && gathered > 0 && built >= 2,
              "the compared window exercises movement, combat, gathering and construction");
    }
    write_file(dir, NEXT_FILE, &next, sizeof next);
    write_file(dir, LATER_FILE, &later, sizeof later);

    /* Limit: player gas has no in-game ceiling (geysers never run dry) but
     * a record above the loader's bound cannot be read back. Such a save
     * must be refused visibly and leave the previous record loadable. */
    u8 before[sizeof host_save];
    memcpy(before, host_save, sizeof before);
    gas = 100000;
    press(KEY_START);
    press(KEY_B);
    check(pause_notice == 1, "a record at the gas bound saves");
    State boundary;
    capture(&boundary);
    game_update(KEY_L, KEY_L);
    expect_state(&boundary, "boundary reload");
    memcpy(before, host_save, sizeof before);
    gas = 100001;
    press(KEY_START);
    press(KEY_B);
    check(screen == SCREEN_PAUSE && pause_notice == 3, "an unloadable record reports SAVE FAILED");
    check(!memcmp(before, host_save, sizeof before), "a refused save leaves SRAM untouched");
    game_update(KEY_L, KEY_L);
    check(screen == SCREEN_PLAY && gas == 100000, "the previous record still loads");
    printf("Frontier dense save: wrote %d units, %d buildings at frame %d; gas above 100000 is refused\n",
           MAX_UNITS, MAX_BUILDINGS, saved.frame);
}

static void resume_phase(const char *dir)
{
    static State saved, next, later;
    read_file(dir, SAVED_FILE, &saved, sizeof saved);
    read_file(dir, NEXT_FILE, &next, sizeof next);
    read_file(dir, LATER_FILE, &later, sizeof later);
    read_file(dir, SRAM_FILE, host_save, sizeof host_save);
    gba_init();
    game_init();
    check(screen == SCREEN_TITLE && frontier_campaign_completed == CAMPAIGN_DONE,
          "cold boot reads campaign progress beside the full match");
    game_update(KEY_B, KEY_B);
    check(screen == SCREEN_PLAY && frame == saved.frame, "title B loads the full match");
    expect_state(&saved, "cold load");
    int full = 0, constructing = 0;
    for (int i = 0; i < MAX_UNITS; ++i) full += u[i].alive != 0;
    for (int i = 0; i < MAX_BUILDINGS; ++i) constructing += b[i].alive && b[i].owner == SIDE && b[i].under_construction;
    check(full == MAX_UNITS && constructing == 3, "every unit and player foundation restored");
    run_to_frame(saved.frame + 1);
    expect_state(&next, "next update");
    run_to_frame(saved.frame + CONTINUE_UPDATES);
    expect_state(&later, "60 updates later");
    printf("Frontier dense save: cold load of %d units and %d buildings matches the control at +1 and +%d\n",
           MAX_UNITS, MAX_BUILDINGS, CONTINUE_UPDATES);
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: %s write|resume DIR\n", argv[0]);
        return 2;
    }
    if (!strcmp(argv[1], "write")) write_phase(argv[2]);
    else if (!strcmp(argv[1], "resume")) resume_phase(argv[2]);
    else return 2;
    return 0;
}
