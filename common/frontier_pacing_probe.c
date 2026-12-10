/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "frontier_pacing_probe.h"

#if !defined(SC_ORIGINAL_SKIRMISH) || !defined(SC_FRONTIER_FACTION) || !defined(GBA_PRESENT_VBLANK_EPOCH)
#error "The Frontier pacing probe requires a faction cartridge with VBlank epochs"
#endif

extern const u16 frontier_pacing_events[][2];
extern const u32 frontier_pacing_event_count, frontier_pacing_first;
extern const int frontier_pacing_first_tick, frontier_pacing_last_tick;
extern const u8 frontier_pacing_resume;
extern u32 frontier_pacing_flip_epoch(void);
extern int frontier_pacing_game_tick(void);

/* The witness records flip-to-flip intervals. No text is drawn during the
 * sample and the counter never performs division inside the match. */
static u32 frontier_pacing_previous_epoch;
volatile u32 frontier_pacing_samples, frontier_pacing_vblanks;
volatile u32 frontier_pacing_late, frontier_pacing_longest;
volatile u32 frontier_pacing_fault, frontier_pacing_result_ready;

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
    u32 epoch = frontier_pacing_flip_epoch();
    if (input >= frontier_pacing_first) {
        u32 interval = epoch - frontier_pacing_previous_epoch;
        int game_tick = frontier_pacing_game_tick();
        if (interval < 2 || game_tick < 0 ||
            (input == frontier_pacing_first && game_tick != frontier_pacing_first_tick) ||
            (input + 1 == frontier_pacing_end && game_tick != frontier_pacing_last_tick))
            frontier_pacing_fault = 1;
        ++frontier_pacing_samples;
        frontier_pacing_vblanks += interval;
        frontier_pacing_late += interval > 2;
        if (interval > frontier_pacing_longest)
            frontier_pacing_longest = interval;
    }
    frontier_pacing_previous_epoch = epoch;
}

void frontier_pacing_render_result(void)
{
    gfx_begin(C_BLACK);
    gfx_rect(8, 8, 224, 144, C_PANEL);
    gfx_frame(8, 8, 224, 144, C_CYAN);
    gfx_text(17, 18, "FRONTIER PACING PROBE", C_GOLD);
    gfx_text(17, 33, frontier_pacing_resume ? "STONE GARDENS FFA SAVE" : "STONE GARDENS FFA", C_WHITE);
    u32 samples = frontier_pacing_samples;
    u32 blanks = frontier_pacing_vblanks;
    if (frontier_pacing_fault || samples != frontier_pacing_end - frontier_pacing_first || !blanks) {
        gfx_text(17, 62, "REPLAY DID NOT MATCH", C_RED);
    } else {
        /* Round to hundredths using the GBA clock and cycles per VBlank. */
        uint64_t elapsed_cycles = (uint64_t)blanks * 280896u;
        int rate = (int)(((uint64_t)samples * 1677721600u +
                          elapsed_cycles / 2) / elapsed_cycles);
        gfx_text(17, 51, "UPDATES PER SECOND", C_WHITE);
        gfx_num(153, 51, rate / 100, C_HIGHLIGHT);
        gfx_text(165, 51, ".", C_HIGHLIGHT);
        gfx_num(171, 51, rate % 100 / 10, C_HIGHLIGHT);
        gfx_num(177, 51, rate % 10, C_HIGHLIGHT);
        gfx_text(17, 67, "MEASURED UPDATES", C_WHITE);
        gfx_num(153, 67, (int)samples, C_CYAN);
        gfx_text(17, 83, "LATE UPDATES", C_WHITE);
        gfx_num(153, 83, (int)frontier_pacing_late, C_CYAN);
        gfx_text(17, 99, "LONGEST IN VBLANKS", C_WHITE);
        gfx_num(153, 99, (int)frontier_pacing_longest, C_CYAN);
        gfx_text(17, 115, "TOTAL VBLANKS", C_WHITE);
        gfx_num(153, 115, (int)blanks, C_CYAN);
    }
    gfx_text(17, 135, "RESET TO REPEAT", C_DIM);
    gfx_end();
    frontier_pacing_result_ready = 1;
}
