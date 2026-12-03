/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_PACING_PROBE_H
#define FRONTIER_PACING_PROBE_H
#include "gba.h"

extern const u32 frontier_pacing_end;

u16 frontier_pacing_keys(u32 input);
void frontier_pacing_observe(u32 input);
void frontier_pacing_render_result(void);

#endif
