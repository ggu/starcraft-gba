# Frontier whole-frame accounting (2026-12-08)

This audit measures where every cycle of a Frontier frame goes in the
three dense benchmarks. It covers `combat-effects`, `crowded-routes`
and `worker-economy` from `tests/frontier_dense_benchmarks.json` on the
Foundry, Rovers and Bulwark cartridges. It then trims the drawing side
without changing a presented pixel or any game state. All figures come
from mGBA 0.10.5 through the headless runner. None was measured on a
physical GBA.

The base is `9872372`, the head of the dense-benchmark branch. The
candidate is this branch: `2b21cc7` and `6bc6472` on top of the
accounting tool in `ce592f1`.

## Commands

```sh
make frontier-factions
cc -std=gnu11 -O2 -DM_CORE_GBA -DUSE_DEBUGGERS -DBUILD_STATIC \
   -DSC64_HEADLESS_PROFILE -I$MGBA/include -I$MGBA_BUILD/include \
   tools/sc64_headless_replay.c $MGBA_BUILD/libmgba.a -lm -lpthread -o RUNNER
python3 tools/frontier_dense_bench.py frame RUNNER combat-effects \
   --cartridge foundry --build BUILD_DIR --output DIR [--by-category]
python3 tools/frontier_dense_bench.py frame-table DIR
python3 tools/frontier_dense_bench.py frame-compare BEFORE_DIR AFTER_DIR
```

`frame` replays the same buttons as `run`. The existing `run` and
`compare` output is unchanged.

## How a frame is split

The main loop runs `game_update()`, `audio_update()`, then
`game_render()`. `game_render()` ends in `gfx_end()`, which busy-waits
for the second VBlank after the last flip. The profiling runner steps
each instruction and credits its cycles to a category:

* `frame` marks anchor PCs in the cartridge ELF. Each instruction
  belongs to the category of the last anchor executed, and interrupts
  are counted on their own.
* `game_render` is one 10 KB function with the draw passes inlined. Its
  instructions are classified by their `addr2line -i` inline chain:
  terrain, static objects (buildings, minerals, frames), units,
  effects (death effects, tracers), HUD, minimap, and other
  (`draw_map` glue, cursor, selection and field UI). The call stubs and
  literal pools are not anchors.
* The VBlank busy-wait in `gfx_end` is "idle". Every other cycle is
  "busy". The deadline is two VBlanks, 561,792 cycles.

The runner also hashes the presented Mode 4 page and the displayed
frame after every update. The per-update RAM digest of the 174 state
objects is unchanged from `run`.

The three cartridges run the same code in these windows, only shifted
in ROM. The setup taps differ, so the runs reach the window at
different flip epochs. Inside the window, the Rovers and Bulwark
cycle counts match Foundry for every category within 16 cycles, so the
tables below show Foundry.

## Whole-frame breakdown, base

Cycles per update: mean / p95 / mean of the slowest 5% / max.

| Part | combat-effects (604 updates) | crowded-routes (615) | worker-economy (601) |
| --- | ---: | ---: | ---: |
| busy (all work) | 461,960 / 511,285 / 527,267 / 572,297 | 395,094 / 436,630 / 443,433 / 458,128 | 233,097 / 276,420 / 282,508 / 298,628 |
| game_update | 208,808 / 227,874 / 242,510 / 284,688 | 141,097 / 172,896 / 178,867 / 203,691 | 68,776 / 81,458 / 88,250 / 116,719 |
| non-update busy | 253,152 / 297,876 / 318,906 / 408,878 | 253,997 / 278,209 / 305,649 / 378,903 | 164,320 / 205,444 / 224,866 / 281,347 |
| drawing, total | 236,891 / 280,624 / 301,545 / 407,784 | 235,946 / 259,936 / 292,501 / 377,811 | 153,184 / 194,129 / 216,251 / 280,253 |
| · terrain | 39,566 / 41,028 | 39,769 / 41,681 | 39,399 / 40,884 |
| · static objects | 25,992 / 35,373 | 23,875 / 28,877 | 22,519 / 24,140 |
| · units | 82,749 / 136,775 / 148,847 / 181,074 | 91,585 / 118,222 / 125,514 / 165,077 | 14,675 / 19,764 |
| · effects | 9,953 / 16,594 | 2,325 / 6,847 | 1,065 / 1,065 |
| · HUD | 16,729 / 61,125 / 68,642 / 136,327 | 19,187 / 27,042 / 66,556 / 137,418 | 27,131 / 64,897 / 85,359 / 146,619 |
| · minimap | 30,047 / 36,192 | 28,672 / 28,688 | 22,915 / 28,320 |
| · other (glue, cursor, selection, field UI) | 31,558 / 34,509 | 30,234 / 30,999 | 25,182 / 28,113 |
| · page clear + flip | 156 + 142 | 156 + 142 | 156 + 142 |
| audio | 15,398 / 17,881 | 17,189 / 17,638 | 10,273 / 10,937 |
| main loop | 636 | 636 | 636 |
| interrupts | 227 | 226 | 228 |
| idle (VBlank wait) | 99,832 / 138,200 / 176,271 / 320,077 | 166,698 / 254,040 / 273,579 / 384,733 | 328,695 / 352,589 / 363,126 / 404,317 |
| minimum idle | 83 | 103,656 | 263,176 |

Fewer than 30 cycles per update fall outside an anchor (the runner's
own entry). Every presented interval in every window is two VBlanks.

The HUD p95 and maximum are the command panel's full redraws. They
happen when the selection changes, and in pairs every 60 updates when
the clock text changes. They reach 62k–147k cycles. Unit drawing
dominates the slowest 5% of the battle updates.

### Self cycles outside game_update, Foundry combat-effects, base

Per update. `gfx_end` is the VBlank wait, and `game_render` is the
inlined draw code.

| Function | Cycles | Where it runs |
| --- | ---: | --- |
| `gfx_end` (idle wait) | 99,973 | ROM |
| `game_render` (inlined passes) | 74,089 | ROM |
| `gfx_blit_sprite_words` (unit bodies) | 34,526 | IWRAM ARM |
| `gfx_repeat_scanline` (terrain rows, DMA) | 23,972 | ROM + DMA |
| `gfx_rect` | 19,004 | IWRAM ARM |
| `gfx_frame_sides` (field border, frames) | 12,672 | ROM |
| `frontier_minimap_gather` | 10,580 | IWRAM ARM |
| `selection_target` | 8,368 | ROM |
| `sc64_walk_track` | 5,375 | ROM |
| `__udivsi3` (mostly death effects) | 5,241 | ROM |
| `gfx_diamond` | 4,774 | IWRAM ARM |
| `field_ui_refresh` | 4,207 | ROM |
| `gfx_pixel` + veneer | 5,716 | IWRAM ARM |
| `ui_hostile_at` | 3,856 | ROM |
| `sc64_minimap_dot` | 3,795 | ROM |
| `gfx_frontier_minimap_blit` | 3,324 | ROM |
| `find_selected_worker` | 1,509 | ROM |

Inside the categories (`--by-category`):

* Units: blits 34.5k, `draw_unit_with_images` 11.2k, walk track 5.4k,
  `frontier_draw_body` 4.1k, leg pixels 5.5k.
* Terrain: row DMA 24.0k, band logic 9.3k, mixed bands 2.9k.
* Minimap: gather 10.6k, dot loop 10.6k, dots 3.8k, blit 3.3k.
* Other: `selection_target` 8.4k, border sides 6.1k, `draw_map` glue
  5.3k, `field_ui_refresh` 4.2k, `ui_hostile_at` 3.9k.
* Audio: `game_audio_observe` 15.2k of 15.4k.

## The drawing change

Most of the work is already in IWRAM ARM code, or is DMA and VRAM
read-modify-write. The costs that are left in ROM and safe to change
without IWRAM are small:

1. `field_ui_a_action` scanned for a selection target twice per frame.
   Its second call through `selected_worker_mineral_target()` gave the
   same answer as the first. It now reuses the first answer.
2. `gfx_frame_sides` tested both edges on every row. It is now a
   counted loop with one pointer per edge: 12 Thumb instructions per
   row for both edges instead of 16.

Results, base → candidate:

| Window | non-update busy mean | non-update busy p95 | busy max | worst margin |
| --- | ---: | ---: | ---: | ---: |
| combat-effects | 253,152 → 243,866 (−3.7%) | 297,876 → 291,845 (−2.0%) | 572,297 → 564,574 | −10,505 → −2,782 |
| crowded-routes | 253,997 → 246,342 (−3.0%) | 278,209 → 270,491 (−2.8%) | 458,128 → 451,096 | 103,664 → 110,696 |
| worker-economy | 164,320 → 157,522 (−4.1%) | 205,444 → 197,825 (−3.7%) | 298,628 → 292,853 | 263,164 → 268,939 |

In the battle, "other" drops 23% (31,558 → 24,291 mean), static
objects drop 6%, and the HUD and minimap drop 2%. Units, terrain,
effects, audio and `game_update` are unchanged. The goal was 30% off
the p95 of non-update busy cycles. This change reaches 2.0% on the
densest window.

A third change was measured and dropped: unit body words copied into
the unused OBJ VRAM. It saved about 2.3k cycles per update and cost
6,064 bytes of VRAM. It also needed 153 bytes in `starcraft/game.c`,
which has 9 bytes left under the source-tree size limit.

### Output equality

* For each of the nine cartridge × benchmark pairs, `frame-compare`
  finds 0 presented-page and 0 displayed-frame hash mismatches. The
  page sequences are equal.
* All 174 state objects match on every update (604, 615 and 601
  updates), and the exported SRAM is identical.
* Every interval is still presented at two VBlanks.
* The Foundry win tapes reach their recorded winning ticks. See the PR
  for the run.

### Memory

| Region | Change |
| --- | --- |
| ROM text | +88 bytes on each cartridge (Foundry 109,692 → 109,780) |
| IWRAM | 0 (20,936 used, 56 bytes before the guard) |
| EWRAM | 0 (72 `.data` + 80,668 `.bss`) |
| VRAM | 0 |
| Stack reserve, linker limits | unchanged (11,320 bytes) |

## Distance to the deadline

The deadline is two VBlanks, or 561,792 cycles.

* The worst sampled update is in `combat-effects`. It is busy for
  572,297 cycles in the base (10,505 over, −1.9%) and 564,574 in the
  candidate (2,782 over, −0.5%). Two updates in the window exceed the
  deadline in both builds.
* They are still presented on time. `gfx_end` flips while vcount is
  160–226, so a page that finishes up to about 82,000 cycles after
  VBlank starts still shows at the second VBlank. The overrun is taken
  from the next update's budget, and the minimum idle is 83 cycles.
* In that battle, the mean busy time is 81% of the budget, p95 is 90%
  and the slowest 5% average 93%. The slowest 5% have about 41,000
  cycles of headroom.
* In the battle, `game_update` plus unit drawing cost about
  3,200 cycles per unit (291k for 88–96 units). At that rate, about a
  dozen more units would use up the slowest 5%'s headroom, and frames
  would start to slip to three VBlanks. The 136k HUD redraw is the
  largest single spike. When it lands on a heavy battle update, it
  alone is enough to miss the deadline.

## Proposals not shipped

* **OBJ sprites for unit bodies.** The units pass costs 83k mean and
  137k p95. Moving bodies to hardware sprites would remove most of
  that. Tracers, death effects and health meters drawn over bodies
  would then appear under them, so the frames would differ. This needs
  owner approval.
* **IWRAM terrain rows.** The terrain rows are 24k cycles of DMA at
  about 3.7 cycles per word. An ARM `ldmia`/`stmia` loop that loads a
  repeated row once and stores it to each repeat would run at about
  2–2.5 cycles per word. That would save an estimated 7–10k cycles per
  update. It needs about 100 bytes of IWRAM, and 56 are free. This is
  an estimate, not a measurement.
* **IWRAM `gfx_frame_sides`.** It costs 8k after this change and runs
  from ROM in 320 bytes. In IWRAM it would cost an estimated 3–4k less.
* **HUD panel patching.** When only progress or HP change, redraw that
  part instead of the whole command panel. This would remove most
  62k–147k spikes.
* **Minimap gather caching.** Skip the 10.6k gather when no cell
  changed. This needs a fog-change signal from the visibility code,
  which another agent owns.
* **Death-effect division.** `__udivsi3` costs 4.7k cycles per update,
  mostly in `sc64_death_vfx_render.h`. Reciprocals would remove it, but
  that code is shared with SC64 and needs exactness checks there.
