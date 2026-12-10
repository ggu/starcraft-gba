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
 * hardware registers and their own counters. */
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
extern u32 frontier_pacing_flip_epoch(void);
extern int frontier_pacing_game_tick(void);
extern void __real_gba_init(void);
extern void __real_gfx_end(void);

enum {
    PROBE_LINES_PER_FRAME = 228,
    PROBE_DEADLINE_LINES = 2 * PROBE_LINES_PER_FRAME,
    PROBE_FAULT_FIRST_TICK = 1,
    PROBE_FAULT_LAST_TICK = 2,
    PROBE_FAULT_SHORT = 4,
    PROBE_FAULT_COUNT = 8,
};

/* Read by the emulator check through the ELF; the layout is part of the
 * contract with tools/frontier_window_probe.py (13 little-endian words). */
struct frontier_probe_result {
    u32 ready, samples, intervals, vblanks;
    u32 at2, at3, at4, longest;
    s32 slack_min;
    u32 position_sum, fault;
    s32 first_tick, last_tick;
};
volatile struct frontier_probe_result frontier_probe_result;

static void (*frontier_probe_vblank_next)(void);
static volatile u32 frontier_probe_vblanks;
static u32 frontier_probe_flip_vblank, frontier_probe_position;
static u32 frontier_probe_previous_epoch;

__attribute__((target("arm"), noinline)) static void frontier_probe_irq(void)
{
    ++frontier_probe_vblanks;
    frontier_probe_vblank_next();
}

void __wrap_gba_init(void)
{
    __real_gba_init();
    REG16(0x04000208) = 0;
    frontier_probe_vblank_next = *(void (*volatile *)(void))0x03007ffc;
    *(volatile u32 *)0x03007ffc = (u32)frontier_probe_irq;
    REG16(0x04000208) = 1;
}

void __wrap_gfx_end(void)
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

void frontier_pacing_render_result(void)
{
    enum { LABEL = 16, VALUE = 112, TOP = 12, ROW = 11 };
    volatile struct frontier_probe_result *r = &frontier_probe_result;
    u32 intervals = r->intervals, blanks = r->vblanks;
    if (r->samples != frontier_pacing_end - frontier_pacing_first || !intervals ||
        r->samples != intervals + 1)
        r->fault |= PROBE_FAULT_COUNT;
    u32 fault = r->fault;
    gfx_begin(C_BLACK);
    gfx_rect(6, 4, 228, 152, C_PANEL);
    gfx_frame(6, 4, 228, 152, C_CYAN);
    gfx_text(LABEL, TOP, "FRONTIER WINDOW PROBE", C_GOLD);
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
    gfx_text(LABEL, TOP + 12 * ROW + 2, "SLACK IN SCANLINES OF 456", C_DIM);
    gfx_end();
    r->ready = 1;
}
