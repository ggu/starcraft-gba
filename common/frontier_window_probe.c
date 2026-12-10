/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Self-running Frontier window probe for handheld pacing measurements.
 *
 * It replaces the Stone Gardens probe's observer in builds made by
 * mk/frontier-probes/Makefile and implements the same three main-loop hooks. The
 * normal cartridges and the existing pacing probe never link this file.
 *
 * Each measured update is one presented page. Intervals are counted between
 * consecutive presented pages of the window, so a window of N updates has
 * N - 1 intervals, the same count tools/frontier_dense_bench.py reports.
 *
 * Slack is measured in scanlines, without the cycle timer. Two linker wraps
 * observe the page flip request: gba_init chains a counter in front of the
 * existing VBlank handler, and gfx_end samples that counter and VCOUNT when
 * a finished page asks to be shown. Position 0 is the start of the VBlank in
 * which the previous page was flipped; 456 lines (two frames of 228 lines)
 * is the two-VBlank deadline, and a request past line 522 (the last safe
 * VBlank line of that blank) is shown a VBlank later. Slack = 456 - position.
 * The wraps add a few dozen cycles per VBlank and per page; they read only
 * hardware registers and their own counters.
 *
 * Link-time optimization ignores --wrap. A tree that links its Frontier
 * cartridges with it builds the probe with GBA_PROBE_HOOKS, and common/gba.h
 * then routes every gba_init and gfx_end call to the __wrap_ functions below.
 *
 * After the window the probe hashes the world state the pause menu saves,
 * plus the AI and the RNG, and shows it as STATE. The objects are static in
 * starcraft/game.c, so the build links twice: the first link gives their
 * addresses, which tools/frontier_window_probe.py writes into
 * frontier_probe_world_ranges for the second, identical link. The table is
 * volatile so that both links compile the same code, and the game code is
 * untouched. The tool computes the same hash from memory and lists it in the
 * manifest. Equal values on two builds or two machines mean the window
 * played out to the same world; a memory fault would show up as a
 * different value.
 *
 * A soak probe (frontier_probe_loops > 1) restarts the cartridge after
 * each window and plays it again (probe_restart). Its loop record lives in a
 * fixed block at the top of EWRAM, above the linker's working-RAM limit
 * (0x0203e000, common/gba.ld), which no build places data in and which the
 * start-up code neither copies nor clears. */
#define GBA_PROBE_HOOK_DEFINER
#include "frontier_pacing_probe.h"

#define REG16(a) (*(volatile u16 *)(a))

#if !defined(SC_ORIGINAL_SKIRMISH) || !defined(SC_FRONTIER_FACTION) || \
    !defined(GBA_PRESENT_VBLANK_EPOCH) || !defined(SC_FRONTIER_WINDOW_PROBE)
#error "The Frontier window probe requires a faction cartridge with VBlank epochs"
#endif

extern const u16 frontier_pacing_events[][2];
extern const u32 frontier_pacing_event_count, frontier_pacing_first;
extern const int frontier_pacing_first_tick, frontier_pacing_last_tick;
extern const u8 frontier_pacing_resume;
extern const char frontier_probe_window[], frontier_probe_tag[];
extern const u32 frontier_probe_loops;
extern u32 frontier_pacing_flip_epoch(void);
extern int frontier_pacing_game_tick(void);
extern const volatile u32 frontier_probe_world_ranges[][2];
extern const volatile u32 frontier_probe_world_count;
#ifdef GBA_PROBE_HOOKS
#define __real_gba_init gba_init
#define __real_gfx_end gfx_end
#else
extern void __real_gba_init(void);
extern void __real_gfx_end(void);
#endif
void __wrap_gba_init(void);
void __wrap_gfx_end(void);

enum {
    PROBE_LINES_PER_FRAME = 228,
    PROBE_DEADLINE_LINES = 2 * PROBE_LINES_PER_FRAME,
    PROBE_FAULT_FIRST_TICK = 1,
    PROBE_FAULT_LAST_TICK = 2,
    PROBE_FAULT_SHORT = 4,
    PROBE_FAULT_COUNT = 8,
};

/* Read by the emulator check through the ELF; the layout is part of the
 * contract with tools/frontier_window_probe.py (15 little-endian words). */
struct frontier_probe_result {
    u32 ready, samples, intervals, vblanks;
    u32 at2, at3, at4, longest;
    s32 slack_min;
    u32 position_sum, fault;
    s32 first_tick, last_tick;
    u32 state, has_state;
};
volatile struct frontier_probe_result frontier_probe_result;

/* The soak record (12 words, also read by tools/frontier_window_probe.py).
 * check is a hash of the other words, so a power-on pattern fails it.
 * restarting is set only just before the probe's own restart; any other
 * start (power-on, a reset by hand) clears the record. */
#define FRONTIER_PROBE_SOAK_ADDRESS 0x0203ff00u
#define FRONTIER_PROBE_SOAK_MAGIC 0x4b414f53u /* "SOAK" */
#define FRONTIER_PROBE_SOAK_RESTART 0x54525352u /* "RSRT" */
struct frontier_probe_soak {
    u32 magic, loops, same, first_state, last_state;
    u32 fault, late, longest;
    s32 slack_min;
    u32 rom_check, restarting, check;
};
#define SOAK (*(volatile struct frontier_probe_soak *)FRONTIER_PROBE_SOAK_ADDRESS)
_Static_assert(sizeof(struct frontier_probe_soak) == 48, "soak record layout");

static void (*frontier_probe_vblank_next)(void);
static volatile u32 frontier_probe_vblanks;
static u32 frontier_probe_flip_vblank, frontier_probe_position;
static u32 frontier_probe_previous_epoch;

__attribute__((target("arm"), noinline)) static void frontier_probe_irq(void)
{
    ++frontier_probe_vblanks;
    frontier_probe_vblank_next();
}

static void probe_soak_start(void);

__attribute__((noinline)) void __wrap_gba_init(void)
{
    if (frontier_probe_loops > 1) probe_soak_start();
    __real_gba_init();
    REG16(0x04000208) = 0;
    frontier_probe_vblank_next = *(void (*volatile *)(void))0x03007ffc;
    *(volatile u32 *)0x03007ffc = (u32)frontier_probe_irq;
    REG16(0x04000208) = 1;
}

__attribute__((noinline)) void __wrap_gfx_end(void)
{
    u32 count, line;
    for (;;) {
        count = frontier_probe_vblanks;
        line = REG16(0x04000006);
        /* A blank that has begun but whose interrupt is still pending has
         * not been counted yet; read again once it has. */
        if (count == frontier_probe_vblanks &&
            !(line >= 160 && (REG16(0x04000202) & 1)))
            break;
    }
    u32 since = line >= 160 ? line - 160 : line + PROBE_LINES_PER_FRAME - 160;
    frontier_probe_position = (count - frontier_probe_flip_vblank) * PROBE_LINES_PER_FRAME + since;
    __real_gfx_end();
    frontier_probe_flip_vblank = frontier_probe_vblanks;
}

u16 frontier_pacing_keys(u32 input)
{
    static u32 next;
    static u16 keys;
    if (next < frontier_pacing_event_count && input == frontier_pacing_events[next][0])
        keys = frontier_pacing_events[next++][1];
    return keys;
}

void frontier_pacing_observe(u32 input)
{
    volatile struct frontier_probe_result *r = &frontier_probe_result;
    u32 epoch = frontier_pacing_flip_epoch();
    if (input >= frontier_pacing_first) {
        int game_tick = frontier_pacing_game_tick();
        if (input == frontier_pacing_first) {
            r->first_tick = game_tick;
            if (game_tick != frontier_pacing_first_tick) r->fault |= PROBE_FAULT_FIRST_TICK;
        } else {
            u32 interval = epoch - frontier_probe_previous_epoch;
            s32 slack = PROBE_DEADLINE_LINES - (s32)frontier_probe_position;
            if (interval < 2) r->fault |= PROBE_FAULT_SHORT;
            if (!r->intervals || slack < r->slack_min) r->slack_min = slack;
            ++r->intervals;
            r->vblanks += interval;
            r->position_sum += frontier_probe_position;
            if (interval == 2) ++r->at2;
            else if (interval == 3) ++r->at3;
            else if (interval > 3) ++r->at4;
            if (interval > r->longest) r->longest = interval;
        }
        if (input + 1 == frontier_pacing_end) {
            r->last_tick = game_tick;
            if (game_tick != frontier_pacing_last_tick) r->fault |= PROBE_FAULT_LAST_TICK;
        }
        ++r->samples;
    }
    frontier_probe_previous_epoch = epoch;
}

static void probe_hundredths(int x, int y, int value, u8 color)
{
    if (value < 0) {
        gfx_text(x, y, "-", color);
        x += 6;
        value = -value;
    }
    gfx_num(x, y, value / 100, color);
    x += value >= 100000 ? 24 : value >= 10000 ? 18 : value >= 1000 ? 12 : 6;
    gfx_text(x, y, ".", color);
    gfx_num(x + 6, y, value % 100 / 10, color);
    gfx_num(x + 12, y, value % 10, color);
}

/* FNV-1a over each listed object, in order. */
static u32 probe_world_hash(void)
{
    u32 h = 2166136261u;
    for (u32 i = 0; i < frontier_probe_world_count; ++i) {
        const volatile u8 *p = (const volatile u8 *)frontier_probe_world_ranges[i][0];
        for (u32 n = frontier_probe_world_ranges[i][1]; n; --n) h = (h ^ *p++) * 16777619u;
    }
    return h;
}

static void probe_hex(int x, int y, u32 value, u8 color)
{
    char text[9];
    for (int i = 0; i < 8; ++i) {
        u32 nibble = (value >> (28 - 4 * i)) & 15;
        text[i] = (char)(nibble < 10 ? '0' + nibble : 'A' + nibble - 10);
    }
    text[8] = 0;
    gfx_text(x, y, text, color);
}

static u32 soak_check(volatile const struct frontier_probe_soak *s)
{
    const volatile u32 *w = (const volatile u32 *)s;
    u32 h = 2166136261u;
    for (u32 i = 0; i < sizeof(*s) / 4 - 1; ++i) h = (h ^ w[i]) * 16777619u;
    return h;
}

/* A fingerprint of this ROM, so a record left by another soak build (or
 * another flash of this one with a different tape) is not continued. */
static u32 probe_rom_check(void)
{
    return (u32)frontier_pacing_end * 2654435761u ^ frontier_pacing_event_count ^
           (u32)frontier_probe_loops << 16 ^ *(const volatile u32 *)0x080000a0;
}

/* Breakpoint for tools/frontier_window_probe.py: one call per soak loop,
 * with the record already updated. */
__attribute__((noinline, used)) void frontier_probe_soak_loop_done(void)
{
    __asm__ volatile("" ::: "memory");
}

static void probe_soak_start(void)
{
    volatile struct frontier_probe_soak *s = &SOAK;
    if (s->magic != FRONTIER_PROBE_SOAK_MAGIC || s->check != soak_check(s) ||
        s->rom_check != probe_rom_check() || s->restarting != FRONTIER_PROBE_SOAK_RESTART ||
        s->loops >= frontier_probe_loops) {
        s->magic = FRONTIER_PROBE_SOAK_MAGIC;
        s->loops = s->same = s->fault = s->late = s->longest = 0;
        s->first_state = s->last_state = 0;
        s->slack_min = 0;
        s->rom_check = probe_rom_check();
    }
    s->restarting = 0;
    s->check = soak_check(s);
}

static void probe_record_loop(volatile struct frontier_probe_result *r)
{
    volatile struct frontier_probe_soak *s = &SOAK;
    if (!s->loops) {
        s->first_state = r->state;
        s->slack_min = r->slack_min;
    }
    ++s->loops;
    if (r->state == s->first_state) ++s->same;
    s->last_state = r->state;
    s->fault |= r->fault;
    s->late += r->at3 + r->at4;
    if (r->longest > s->longest) s->longest = r->longest;
    if (r->slack_min < s->slack_min) s->slack_min = r->slack_min;
    s->check = soak_check(s);
    frontier_probe_soak_loop_done();
}

/* Restart the cartridge as from power-on, as the BIOS soft reset would but
 * without a BIOS call: stop interrupts, DMA, timers and sound, blank the
 * screen, clear the top 512 bytes of IWRAM (interrupt stack and BIOS
 * words), and enter the ROM at its first instruction. start.s then resets
 * both stacks, reloads .data and the IWRAM code and clears .bss, and
 * gba_init sets the hardware up again. Nothing returns here. */
__attribute__((noreturn)) static void probe_restart(void)
{
    REG16(0x04000208) = 0;
    REG16(0x04000200) = 0;
    REG16(0x04000202) = 0xffff;
    for (u32 i = 0; i < 4; ++i) {
        REG16(0x040000ba + 12 * i) = 0;
        REG16(0x04000102 + 4 * i) = 0;
    }
    REG16(0x04000084) = 0;
    REG16(0x04000000) = 0x0080;
    for (volatile u32 *w = (volatile u32 *)0x03007e00; w < (volatile u32 *)0x03008000; ++w) *w = 0;
    /* An even address: the call switches to ARM state for start.s. */
    typedef void __attribute__((noreturn)) (*probe_entry)(void);
    ((probe_entry)0x08000000u)();
}

void frontier_pacing_render_result(void)
{
    enum { LABEL = 16, VALUE = 112, TOP = 10 };
    static u8 finished;
    volatile struct frontier_probe_result *r = &frontier_probe_result;
    int soak = frontier_probe_loops > 1;
    int ROW = soak ? 9 : 10;
    u32 intervals = r->intervals, blanks = r->vblanks;
    if (!finished) {
        finished = 1;
        /* Keep the constants tools/frontier_window_probe.py reads through the
         * ELF; link-time optimization folds their uses and would drop them. */
        __asm__ volatile("" : : "r"(&frontier_pacing_first), "r"(&frontier_pacing_end),
                         "r"(&frontier_probe_loops));
        if (r->samples != frontier_pacing_end - frontier_pacing_first || !intervals ||
            r->samples != intervals + 1)
            r->fault |= PROBE_FAULT_COUNT;
        if (frontier_probe_world_count && frontier_probe_world_ranges[0][1]) {
            r->state = probe_world_hash();
            r->has_state = 1;
        }
        if (soak) {
            probe_record_loop(r);
            if (SOAK.loops < frontier_probe_loops) {
                SOAK.restarting = FRONTIER_PROBE_SOAK_RESTART;
                SOAK.check = soak_check(&SOAK);
                probe_restart();
            }
        }
    }
    u32 fault = soak ? SOAK.fault : r->fault;
    gfx_begin(C_BLACK);
    gfx_rect(6, 4, 228, 152, C_PANEL);
    gfx_frame(6, 4, 228, 152, C_CYAN);
    gfx_text(LABEL, TOP, "FRONTIER WINDOW PROBE", C_GOLD);
#ifdef GBA_EWRAM_ONE_WAIT
    /* One EWRAM wait state: GBA and GBA SP only. */
    gfx_text(LABEL + 138, TOP, "EW1", C_ORANGE);
#endif
    if (soak) gfx_text(LABEL + 162, TOP, "SOAK", C_ORANGE);
    gfx_text(LABEL, TOP + ROW, "WINDOW", C_WHITE);
    gfx_text(VALUE, TOP + ROW, frontier_probe_window, C_CYAN);
    gfx_text(LABEL, TOP + 2 * ROW, "BUILD", C_WHITE);
    gfx_text(VALUE, TOP + 2 * ROW, frontier_probe_tag, C_CYAN);
    gfx_text(VALUE + 78, TOP + 2 * ROW, frontier_pacing_resume ? "WARM" : "COLD", C_CYAN);
    gfx_text(LABEL, TOP + 3 * ROW, "CHECK", C_WHITE);
    if (fault) {
        gfx_text(VALUE, TOP + 3 * ROW, "FAULT", C_RED);
        gfx_num(VALUE + 36, TOP + 3 * ROW, (int)fault, C_RED);
    } else {
        gfx_text(VALUE, TOP + 3 * ROW, "PASS", C_GREEN);
    }
    gfx_text(LABEL, TOP + 4 * ROW, "UPDATES", C_WHITE);
    gfx_num(VALUE, TOP + 4 * ROW, (int)r->samples, C_HIGHLIGHT);
    gfx_text(LABEL, TOP + 5 * ROW, "VBLANKS", C_WHITE);
    gfx_num(VALUE, TOP + 5 * ROW, (int)blanks, C_HIGHLIGHT);
    gfx_text(LABEL, TOP + 6 * ROW, "PER SECOND", C_WHITE);
    if (blanks) {
        /* 16,777,216 cycles per second and 280,896 per VBlank, in hundredths. */
        uint64_t elapsed = (uint64_t)blanks * 280896u;
        int rate = (int)(((uint64_t)intervals * 1677721600u + elapsed / 2) / elapsed);
        probe_hundredths(VALUE, TOP + 6 * ROW, rate, C_HIGHLIGHT);
    }
    gfx_text(LABEL, TOP + 7 * ROW, "AT 2/3/4+", C_WHITE);
    gfx_num(VALUE, TOP + 7 * ROW, (int)r->at2, C_HIGHLIGHT);
    gfx_text(VALUE + 30, TOP + 7 * ROW, "/", C_DIM);
    gfx_num(VALUE + 42, TOP + 7 * ROW, (int)r->at3, r->at3 ? C_RED : C_HIGHLIGHT);
    gfx_text(VALUE + 66, TOP + 7 * ROW, "/", C_DIM);
    gfx_num(VALUE + 78, TOP + 7 * ROW, (int)r->at4, r->at4 ? C_RED : C_HIGHLIGHT);
    gfx_text(LABEL, TOP + 8 * ROW, "LONGEST", C_WHITE);
    gfx_num(VALUE, TOP + 8 * ROW, (int)r->longest, C_HIGHLIGHT);
    gfx_text(LABEL, TOP + 9 * ROW, "SLACK MIN", C_WHITE);
    gfx_num(VALUE, TOP + 9 * ROW, (int)r->slack_min, r->slack_min < 0 ? C_RED : C_HIGHLIGHT);
    gfx_text(LABEL, TOP + 10 * ROW, "SLACK MEAN", C_WHITE);
    if (intervals) {
        int mean = PROBE_DEADLINE_LINES * 100 -
                   (int)(((uint64_t)r->position_sum * 100u + intervals / 2) / intervals);
        probe_hundredths(VALUE, TOP + 10 * ROW, mean, mean < 0 ? C_RED : C_HIGHLIGHT);
    }
    gfx_text(LABEL, TOP + 11 * ROW, "TICKS", C_WHITE);
    gfx_num(VALUE, TOP + 11 * ROW, r->first_tick, C_DIM);
    gfx_text(VALUE + 36, TOP + 11 * ROW, "-", C_DIM);
    gfx_num(VALUE + 48, TOP + 11 * ROW, r->last_tick, C_DIM);
    gfx_text(LABEL, TOP + 12 * ROW, "STATE", C_WHITE);
    if (r->has_state)
        probe_hex(VALUE, TOP + 12 * ROW, r->state, C_HIGHLIGHT);
    else
        gfx_text(VALUE, TOP + 12 * ROW, "NONE", C_DIM);
    int footer = 13;
    if (soak) {
        volatile struct frontier_probe_soak *s = &SOAK;
        int all = s->loops == frontier_probe_loops && s->same == s->loops;
        gfx_text(LABEL, TOP + 13 * ROW, "LOOPS / SAME", C_WHITE);
        gfx_num(VALUE, TOP + 13 * ROW, (int)s->loops, all ? C_GREEN : C_RED);
        gfx_text(VALUE + 24, TOP + 13 * ROW, "/", C_DIM);
        gfx_num(VALUE + 36, TOP + 13 * ROW, (int)s->same, all ? C_GREEN : C_RED);
        gfx_text(VALUE + 60, TOP + 13 * ROW, all ? "OK" : "DIFF", all ? C_GREEN : C_RED);
        gfx_text(LABEL, TOP + 14 * ROW, "ALL: LATE/MIN", C_WHITE);
        gfx_num(VALUE, TOP + 14 * ROW, (int)s->late, s->late ? C_RED : C_HIGHLIGHT);
        gfx_text(VALUE + 30, TOP + 14 * ROW, "/", C_DIM);
        gfx_num(VALUE + 42, TOP + 14 * ROW, (int)s->slack_min, s->slack_min < 0 ? C_RED : C_HIGHLIGHT);
        footer = 15;
    }
    gfx_text(LABEL, TOP + footer * ROW + 1, "SLACK IN SCANLINES OF 456", C_DIM);
    gfx_end();
    r->ready = 1;
}
