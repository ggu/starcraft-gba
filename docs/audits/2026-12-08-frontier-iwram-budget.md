# Frontier IWRAM budget (2026-12-08)

This audit ranks what the Frontier cartridges run from IWRAM by cycles
saved per byte, over the whole frame in the five Foundry dense
benchmarks. It then re-packs IWRAM inside the existing guard. Every
presented frame, every per-update state digest and the SRAM stay
identical. The IWRAM guard, the linker limits and the stack reserve
do not move. The last section measures the stack and states, as a
proposal only, what moving the guard would buy.

All figures come from mGBA 0.10.5 through the headless runner. None
was measured on a physical GBA.

The base is `6c415fa`, the head of `claude/perf-integration` after the
second drawing round (#1062). The release reference is `7b7bdb0c`. The
candidate is `2428bd1`: `40fcf54`, `8156b6e`, `174290b` and `2428bd1`
place code. `c18cc90` adds the measurement tools, and `9f1b76c` keeps
another tool's ARM shape build as it was; the Frontier cartridges are
byte-identical across both.

## Result

Busy cycles per update (all work but the VBlank wait), p95 and worst,
base → candidate:

| Benchmark | busy p95 | worst update |
| --- | ---: | ---: |
| `full-melee` | 472,676 → 415,367 (−12.1%) | 504,587 → 434,509 (−13.9%) |
| `combat-effects` | 447,737 → 394,186 (−12.0%) | 511,185 → 456,449 (−10.7%) |
| `crowded-routes` | 395,920 → 349,285 (−11.8%) | 424,003 → 383,080 (−9.7%) |
| `mass-move` | 275,411 → 245,284 (−10.9%) | 531,882 → 462,361 (−13.1%) |
| `worker-economy` | 219,295 → 194,624 (−11.3%) | 269,447 → 243,951 (−9.5%) |

No benchmark's worst update is slower. The deadline is two VBlanks,
561,792 cycles; the smallest slack is now 99,431 (`mass-move`),
against 29,910 at the base.

The IWRAM image shrinks by 32 bytes (20,952 → 20,920; 72 bytes free
before the guard).

## Commands

```sh
make frontier-factions
cc -std=gnu11 -O2 -DM_CORE_GBA -DUSE_DEBUGGERS -DBUILD_STATIC \
   -DSC64_HEADLESS_PROFILE -I$MGBA/include -I$MGBA_BUILD/include \
   tools/sc64_headless_replay.c $MGBA_BUILD/libmgba.a -lm -lpthread -o RUNNER
python3 tools/frontier_dense_bench.py frame RUNNER BENCH --cartridge foundry \
   --build BUILD_DIR --output DIR --by-category
python3 tools/frontier_dense_bench.py compare BEFORE/RUN AFTER/RUN
python3 tools/frontier_dense_bench.py frame-compare BEFORE/RUN AFTER/RUN
python3 tools/frontier_stack_probe.py RUNNER transitions --cartridge CART \
   --build BUILD_DIR --output DIR
python3 tools/frontier_stack_probe.py RUNNER WIN_CASE --cartridge CART \
   --build BUILD_DIR --output DIR
```

`frame --by-category` now also writes `profile-category-pcs.txt`: the
cycles of every executed PC, by category. Mapping those PCs to the
ELF's symbols gives each function's cycles per update. A function's
figure below is the sum, over the five benchmarks, of its mean cycles
per update. "Per byte" divides that by the IWRAM bytes it needs.

The runner's PC profile covers 128 KB of ROM. For the all-ROM build,
whose text is 131 KB, a scratch copy of the runner with the range
doubled was used. It counts the same cycles.

The categories of `frame` follow anchor functions and the inline
chains of `game_render()`. A pass that leaves `game_render()` for
its own function is counted under `other`, so the category columns are
not comparable across this change. Busy and update totals are.

## Ranking

Three kinds of experiment measured every IWRAM resident and the
candidates. All were state-identical to the base:

* **All-ROM:** every resident compiled as Thumb in ROM. The hand-written
  ARM blitters (`gfx_blit_sprite_words`, `gfx_blit_sprite`) stay ARM,
  because their assembly is ARM. Comparing it with the base gives what
  each resident saves as ARM in IWRAM over Thumb in ROM.
* **Relaxed guard (experiments only):** the base plus a candidate set in
  IWRAM, linked with the guard at 0x03007400. E2a held the draw passes
  and their helpers (26,856 bytes), E2b update-side code (28,632) and
  E2c the death effects, the command band and the route kernels
  (26,272).
* **The steps of this branch,** each measured on its own build.

### Residents the candidate keeps (ARM in IWRAM against Thumb in ROM)

| Function | bytes | saved | per byte |
| --- | ---: | ---: | ---: |
| `frontier_steer_mask_at` | 448 | 83,463 | 186.3 |
| `gfx_rect` | 520 | 67,416 | 129.7 |
| `nearest_enemy_typed` | 628 | 70,453 | 112.2 |
| `gfx_pixel` | 116 | 10,597 | 91.4 |
| `frontier_terrain_mixed_band` | 148 | 11,756 | 79.4 |
| `move_toward` | 1,668 | 113,495 | 68.0 |
| `mark_visible_circle` | 496 | 33,662 | 67.9 |
| `frontier_minimap_gather` | 504 | 21,411 | 42.5 |
| `gfx_frontier_unit_ring` | 672 | 22,446 | 33.4 |
| `gfx_text` | 588 | 16,708 | 28.4 |
| `frontier_target_rect` | 740 | 17,677 | 23.9 |
| `update_orders` | 2,472 | 49,387 | 20.0 |
| `gfx_diamond` | 468 | 9,345 | 20.0 |
| `gfx_frontier_unit_vitals` | 296 | 5,150 | 17.4 |
| `frontier_combat_held` | 524 | 5,648 | 10.8 |
| `update_exploration` + `mark_explored_circle` | 600 | 4,135 | 6.9 |
| `gfx_blit_sprite_words` | 640 | ARM assembly | — |
| `frontier_actor_xy`, `frontier_target_bit_shift` | 544 | data | — |

`mark_explored_circle` alone reads negative (−11,940): as Thumb in ROM,
GCC lays the pair out differently, and the pair is the honest unit.

### What this branch places, removes and evicts (base → candidate)

| Item | IWRAM bytes | saved | per byte |
| --- | ---: | ---: | ---: |
| `currently_visible` | +84 | 8,153 | 97.1 |
| `gfx_repeat_scanline` | +184 | 9,262 | 50.3 |
| `frontier_finish_visible` | +228 | 10,512 | 46.1 |
| `sc64_walk_track` | +168 | 7,607 | 45.3 |
| `__udivsi3`, `__aeabi_uidivmod` (ARM: ROM → IWRAM) | +284 | 12,100 | 42.6 |
| `gfx_frame_sides` | +388 | 15,319 | 39.5 |
| `gfx_get_clip_y` | +32 | 1,025 | 32.0 |
| unit pass: gather, ring loop, fighter and worker spot | +1,184 | 31,036 | 26.2 |
| terrain pass | +1,144 | 28,142 | 24.6 |
| audio observer, without its event paths | +1,392 | 33,496 | 24.1 |
| `__divsi3`, `__aeabi_idivmod` (ARM: ROM → IWRAM) | +336 | 7,875 | 23.4 |
| minimap pass and dots | +928 | 19,807 | 21.3 |
| separator axis step and legs | +1,932 | 3,759 | 1.9 |
| `path_next_tile` (and the span and detour steps it inlines) to ROM | −7,844 | −1,564 | 0.2 |
| `gfx_frame` to ROM | −104 | −2,303 | 22.1 |
| `gfx_line` to ROM | −268 | −5,260 | 19.6 |
| `frontier_muzzle_pixel` to ROM | −112 | −1,619 | 14.5 |
| `is_traversable` to ROM | −108 | −480 | 4.4 |

Interworking veneers for calls between IWRAM and ROM take 8 or 12
bytes each: 37 of them and 436 bytes in all, against 28 and 332 at the
base. They are counted in the IWRAM totals, not in these
rows. For the passes, "saved" includes the part of `game_render()` they
leave: before, they ran inlined as Thumb from ROM.

The separator kernels earn little on average but carry the worst
update. In `mass-move` update 42855, they took 157,624 cycles from ROM
and 77,722 from IWRAM, while `path_next_tile()` from ROM took 31,000
more. That update falls from 531,882 to 462,361 busy cycles.

`gfx_line` and `gfx_frame` cost more from ROM than the all-ROM build
predicted (7.4 and 7.9 per byte there). With every shape in ROM, their
callers were slower too, so less of the difference showed in them.

### Candidates left out

| Function | IWRAM bytes | saved | per byte |
| --- | ---: | ---: | ---: |
| `sc64_auto_target_visible` (E2b) | 152 | 2,430 | 16.0 |
| `sc64_death_vfx_band` (E2a) | 124 | 1,600 | 12.9 |
| `sc64_walk_legs` (E2a) | 152 | 1,775 | 11.7 |
| `frontier_target_membership_same` (E2b) | 416 | 4,436 | 10.7 |
| `death_vfx_scan` (E2b) | 472 | 4,316 | 9.1 |
| `ui_hostile_at` (E2a) | 372 | 2,776 | 7.5 |
| `draw_death_vfx` (E2a) | 340 | 2,457 | 7.2 |
| `worker_return_to_depot` (E2b) | 164 | 1,120 | 6.8 |
| `gfx_frontier_unit_ring_rows` (E2a) | 756 | 4,121 | 5.5 |
| `direct_path_clear` (E2b) | 424 | 2,313 | 5.5 |
| `selection_target` (E2a) | 372 | 1,951 | 5.2 |
| `draw_worker_cargo_badge` (E2a) | 280 | 1,350 | 4.8 |
| `tick_combat_from` (E2b; 4,730 of it in `full-melee`) | 1,012 | 4,811 | 4.8 |
| `find_selected_worker` (E2c) | 84 | 345 | 4.1 |
| `frontier_hold_range` (E2b) | 188 | 740 | 3.9 |
| `sc64_death_vfx_ellipse` (E2c) | 296 | 944 | 3.2 |
| `skirmish_hostile` (E2b) | 500 | 1,150 | 2.3 |
| `frontier_muzzle_draw` (E2a) | 480 | 1,021 | 2.1 |
| `sc64_death_vfx_draw_remnant` (E2c) | 1,008 | 1,821 | 1.8 |
| `worker_depot_next` (E2b) | 1,236 | 1,837 | 1.5 |
| `unit_step_clear`, `skirmish_owner_alive` (E2b) | 760 | 768 | 1.0 |
| `field_ui_refresh` (E2a) | 1,640 | 1,524 | 0.9 |
| `gfx_fill_rows` (E2c) | 164 | 151 | 0.9 |
| `frontier_route_open_row` (E2b) | 276 | 162 | 0.6 |
| `sc64_death_vfx_draw_burst` (E2c) | 1,224 | 767 | 0.6 |
| `gfx_meter_row` (E2c) | 892 | 484 | 0.5 |
| `frontier_target_grid_begin`, `_rebuild` (E2b) | 1,196 | 465 | 0.4 |
| `draw_actor_vitals` (E2a) | 616 | 211 | 0.3 |
| `frontier_command_patchable`, `frontier_command_patch` (E2c) | 3,260 | 158 | 0.05 |

E2c also put `sc64_death_vfx_band` at 14.0 and `sc64_walk_legs` at 10.4
per byte, close to E2a's figures. The death-effect fireball and gibs
saved under 50 cycles in all.

Three placements were measured and reverted:

* Evicting `frontier_combat_held` (524 bytes) as well added 5,100
  cycles to every `full-melee` update.
* `sc64_death_vfx_band` (124 bytes, 12.9 per byte) fitted only without
  it.
* `gfx_frontier_minimap_blit` (264 bytes) saved 5,045, 19.1 per byte,
  in `174290b`. `2428bd1` returns it to ROM to make room for the two
  visibility functions, which E2b ranked at 100 and 46 per byte.

## What moved, per commit

| Commit | IWRAM | free before guard | EWRAM bss | ROM text |
| --- | ---: | ---: | ---: | ---: |
| base `6c415fa` | 20,952 | 40 | 84,452 | 116,104 |
| `40fcf54` route kernels in, `path_next_tile` out | 15,040 (−5,912) | 5,952 | 84,452 | 120,824 (+4,720) |
| `8156b6e` libgcc division in IWRAM | 15,664 (+624) | 5,328 | 84,452 | 120,216 (−608) |
| `174290b` draw and audio passes in, four residents out | 20,904 (+5,240) | 88 | 84,452 | 116,508 (−3,708) |
| `2428bd1` visibility in, minimap blit out | 20,920 (+16) | 72 | 84,452 | 116,548 (+40) |

Figures are for Foundry. Rovers and Bulwark have the same IWRAM and
EWRAM figures at every step, and 24 and 40–48 more bytes of ROM text.
The ROM image stays 256 KiB. No EWRAM, VRAM or SRAM byte is added, moved or freed. IWRAM
code also occupies its load copy in ROM, which the ROM text column
leaves out.

1. **Route kernels.** On Frontier, `path_next_tile()` answers queries
   from its memo and the axis, separator, span and detour steps, and
   rarely reaches the breadth-first fallback. Its 7,844 bytes now run
   from ROM. The separator axis step and its legs, where route planning
   spends its time, run from IWRAM. Other profiles keep
   `path_next_tile()` in IWRAM. Route search and caching are unchanged.
2. **Division.** libgcc's `__aeabi_uidiv` and `__aeabi_idiv` are ARM
   code. From ROM each instruction takes two 16-bit fetches.
   `tools/frontier_link_script.py` writes `build/frontier-gba.ld` from
   `common/gba.ld` with only those two archive members moved into the
   `.iwram` output section. The regions, the guard and the stack
   reserve come from `gba.ld` unchanged.
3. **Draw and audio passes.** The terrain, unit, minimap and audio
   passes run as separate ARM functions from IWRAM (`FRONTIER_PASS`).
   Their rare branches stay in ROM as out-of-line calls: other unit
   types, cut or shielded meters, and the audio observer's event,
   advisor and alert paths. Four residents return to ROM on Frontier
   only (`GBA_HOT_NOT_FRONTIER`, `SHAPE_RARE`).
4. **Visibility.** `currently_visible()` and `frontier_finish_visible()`
   run from IWRAM, and the minimap blit returns to ROM.

## Whole frame, release → base → candidate

Mean cycles per update by category, then busy mean / p95 / max, the
smallest slack against the two-VBlank deadline, the updates over it,
and VBlanks per presented update. The change row compares the
candidate with the release. As noted above, passes that left
`game_render()` are counted under `other`, and the audio observer under
`other` too; compare the busy column.

| Benchmark | Build | update mean | terrain | static | units | effects | hud | minimap | other | audio | busy mean / p95 / max | min slack | over | VBlanks |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| foundry-full-melee (201) | release | 238,964 | 39,561 | 12,562 | 75,073 | 40,080 | 19,252 | 28,376 | 24,862 | 16,024 | 495,917 / 577,473 / 622,146 | -60,354 | 31 | 2×196, 3×4 |
|  | base | 153,895 | 40,141 | 11,706 | 75,792 | 41,030 | 18,994 | 27,861 | 17,809 | 16,017 | 404,406 / 472,676 / 504,587 | 57,205 | 0 | 2×200 |
|  | candidate | 148,536 | 30,043 | 12,218 | 46,130 | 30,201 | 18,717 | 23,011 | 40,656 | 72 | 350,625 / 415,367 / 434,509 | 127,283 | 0 | 2×200 |
| | release → candidate | -37.8% | -24.1% | -2.7% | -38.6% | -24.6% | -2.8% | -18.9% | +63.5% | -99.6% | -29.3% / -28.1% / -30.2% | | | |
| foundry-combat-effects (604) | release | 253,200 | 39,564 | 25,990 | 82,749 | 9,953 | 16,729 | 30,047 | 31,561 | 15,398 | 506,354 / 553,951 / 625,198 | -63,406 | 22 | 2×602, 3×1 |
|  | base | 155,703 | 40,102 | 24,420 | 85,481 | 10,027 | 13,857 | 29,108 | 20,260 | 15,392 | 395,510 / 447,737 / 511,185 | 50,607 | 0 | 2×603 |
|  | candidate | 153,141 | 29,224 | 23,738 | 60,269 | 6,016 | 13,625 | 23,975 | 38,815 | 56 | 349,899 / 394,186 / 456,449 | 105,343 | 0 | 2×603 |
| | release → candidate | -39.5% | -26.1% | -8.7% | -27.2% | -39.6% | -18.6% | -20.2% | +23.0% | -99.6% | -30.9% / -28.8% / -27.0% | | | |
| foundry-crowded-routes (615) | release | 156,969 | 39,769 | 23,876 | 91,584 | 2,325 | 19,187 | 28,672 | 30,234 | 17,189 | 410,966 / 452,362 / 480,830 | 80,962 | 0 | 2×614 |
|  | base | 114,372 | 40,323 | 22,321 | 91,448 | 2,373 | 17,237 | 28,197 | 20,845 | 17,183 | 355,460 / 395,920 / 424,003 | 137,789 | 0 | 2×614 |
|  | candidate | 111,841 | 29,914 | 23,324 | 56,486 | 2,344 | 17,023 | 23,513 | 48,969 | 55 | 314,511 / 349,285 / 383,080 | 178,712 | 0 | 2×614 |
| | release → candidate | -28.7% | -24.8% | -2.3% | -38.3% | +0.8% | -11.3% | -18.0% | +62.0% | -99.7% | -23.5% / -22.8% / -20.3% | | | |
| foundry-mass-move (601) | release | 177,468 | 31,055 | 2,972 | 6,438 | 1,408 | 11,062 | 28,540 | 28,927 | 17,616 | 306,647 / 332,174 / 584,978 | -23,186 | 1 | 2×600 |
|  | base | 126,929 | 31,135 | 2,969 | 6,034 | 1,410 | 11,009 | 28,066 | 22,444 | 17,610 | 248,768 / 275,411 / 531,882 | 29,910 | 0 | 2×600 |
|  | candidate | 121,914 | 8,043 | 2,813 | 1,224 | 1,512 | 10,966 | 23,457 | 52,584 | 54 | 223,610 / 245,284 / 462,361 | 99,431 | 0 | 2×600 |
| | release → candidate | -31.3% | -74.1% | -5.3% | -81.0% | +7.4% | -0.9% | -17.8% | +81.8% | -99.7% | -27.1% / -26.2% / -21.0% | | | |
| foundry-worker-economy (601) | release | 74,923 | 39,399 | 22,519 | 14,675 | 1,065 | 27,131 | 22,915 | 25,182 | 10,273 | 239,243 / 282,807 / 304,037 | 257,755 | 0 | 2×600 |
|  | base | 52,692 | 39,895 | 21,576 | 16,898 | 1,065 | 18,328 | 21,284 | 16,269 | 10,267 | 199,435 / 219,295 / 269,447 | 292,345 | 0 | 2×600 |
|  | candidate | 50,162 | 29,804 | 22,068 | 10,424 | 1,079 | 17,823 | 19,193 | 23,782 | 55 | 175,433 / 194,624 / 243,951 | 317,841 | 0 | 2×600 |
| | release → candidate | -33.0% | -24.4% | -2.0% | -29.0% | +1.3% | -34.3% | -16.2% | -5.6% | -99.5% | -26.7% / -31.2% / -19.8% | | | |

The Rovers (`crowded-routes`) and Bulwark (`combat-effects`) cartridges
run the same code, shifted in ROM. Their busy figures:

| Run | release | base | candidate |
| --- | ---: | ---: | ---: |
| Rovers `crowded-routes`, busy mean / p95 / max | 410,966 / 452,362 / 480,830 | 355,460 / 395,920 / 424,003 | 314,511 / 349,285 / 383,080 |
| Bulwark `combat-effects`, busy mean / p95 / max | 506,354 / 553,951 / 625,198 | 395,510 / 447,737 / 511,185 | 349,901 / 394,188 / 456,451 |

In the candidate, no update in any run misses the deadline or takes a
third VBlank.

## Equality

Against the release `7b7bdb0c`, with `frontier_dense_bench.py compare`
(per-update digests of 174 state objects and the exported SRAM) and
`frame-compare` (the presented Mode 4 page and the displayed RGB frame
after every update):

| Run | updates | state and SRAM | presented pages | displayed frames |
| --- | ---: | --- | ---: | ---: |
| Foundry `full-melee` | 201 | identical | 0 differ | 0 differ |
| Foundry `combat-effects` | 604 | identical | 0 differ | 0 differ |
| Foundry `crowded-routes` | 615 | identical | 0 differ | 0 differ |
| Foundry `mass-move` | 601 | identical | 0 differ | 0 differ |
| Foundry `worker-economy` | 601 | identical | 0 differ | 0 differ |
| Rovers `crowded-routes` | 615 | identical | 0 differ | 0 differ |
| Bulwark `combat-effects` | 604 | identical | 0 differ | 0 differ |

The experiment builds measured for the ranking (all-ROM, E2a, E2b,
E2c, the draw-pass step `b3`, the five-eviction step `b4` and
`174290b`) were also identical to the base in state, SRAM and every
presented frame on the five Foundry benchmarks. `174290b` was also
identical to the release on all seven runs. The first two placement
commits were built and sized but not replayed on their own.

`tools/frontier_win_replay.py` replayed all 21 Foundry win tapes with
physical buttons on the candidate ROM (`2428bd1`), and before that on
`174290b`. Each reached the result screen as a win, with no loss, on
its recorded game tick (355,268 updates in all).

The host frame trace of #1062 (`tools/frontier_render_trace.py
compare`, base `6c415fa` against `174290b` and again against
`2428bd1`) reports every update
identical:

* Foundry: `transitions` (9,183 updates of pause, save, load,
  restart, menus, order modes, box selection and edge scrolling), the
  21 win cases and the five battle tapes.
* Rovers and Bulwark: `transitions` and their two mixed three-CPU win
  cases each.

The host builds compile the placement macros away, so this checks
that the split-out helpers draw exactly what the inlined code drew.

## Rings and meters

Span painters with whole-halfword writes were considered for rings
and meters. The interior ring and meter painters
(`gfx_frontier_unit_ring`, `gfx_frontier_unit_vitals`) already write
whole halfwords from IWRAM, about 200 cycles a ring. Most of that is
VRAM read-modify-write of the halfwords that hold one ring pixel and
one background pixel. A ring cut by the field edge falls back to
`gfx_frontier_unit_ring_rows`, which costs 5.5 cycles per byte of
IWRAM across the five benchmarks. That is below what the passes
above save, so it stays in ROM. An order of magnitude here needs hardware
sprites for rings, which would change draw order and is a separate
proposal, not a different painter.

## Stack, and what a larger IWRAM budget would buy (proposal)

Nothing in this section is applied. The guard
(`ASSERT(__iwram_end < 0x03005200)` in `common/gba.ld`), the linker
regions and the stack reserve are unchanged.

IWRAM holds the resident code from 0x03000000, the System stack below
0x03007E00 and the IRQ stack below 0x03007FA0 (416 bytes). The guard
leaves 11 KiB for the System stack. It was never derived from the
program.

**Static bound.** `tools/gba_iwram_hot.py check` bounds the System
stack by the deepest call chain in GCC's call graph, checked against
the ELF's frames and branches. It was run on each cartridge built with
the same code and flags, linked with `common/gba_hot.ld` and an empty
hot list, which the tool requires. The libgcc placement is the only
difference, and it changes no frame.

| | base `6c415fa` | candidate `2428bd1` |
| --- | ---: | ---: |
| System stack bound, all three cartridges | 1,216 | 1,240 |
| deepest chain | `main` 88, `game_update` 112, `skirmish_update` 488, `path_next_tile` 256, `frontier_separator_axis_step` 200, `frontier_separator_leg` 64 | 88, 112, 480, 304, 192, 56 |
| IRQ stack bound | 32 of 416 | 32 of 416 |

The candidate's deepest chain is 24 bytes deeper because
`path_next_tile()` keeps a larger frame as Thumb.

**Measured high-water marks.** IWRAM starts cleared, and only the two
stacks write between `__iwram_end` and 0x03007FA0. After a session,
the lowest nonzero byte under each stack top is its high-water mark.
`tools/frontier_stack_probe.py` reads it at the title, after match
setup, every 500 updates and at the end. Two sessions per cartridge,
at full emulated speed:

* `transitions` (9,182 updates): a played prefix, then the scripted
  pause, save, load, restart, menu and order-list use, order modes,
  building placement, box selection and edge scrolling of
  `frontier_render_trace.py`.
* A full win: boot, title, menus and match setup, the mixed three-CPU
  team case of that cartridge played to its result screen, then A and
  START to leave it.

| Cartridge | session | updates | System, base → candidate | IRQ | deepest by update |
| --- | --- | ---: | ---: | ---: | ---: |
| Foundry | `transitions` | 9,182 | 1,128 → 1,164 | 24 | 600 |
| Foundry | win `transit-yard-mixed-three-cpu-team` (result at 28,147) | 28,267 | 1,128 → 1,164 | 24 | 600 |
| Rovers | `transitions` | 9,182 | 1,128 → 1,164 | 24 | 600 |
| Rovers | win `transit-yard-rovers-mixed-three-cpu-team` (result at 26,532) | 26,652 | 1,128 → 1,164 | 24 | 600 |
| Bulwark | `transitions` | 9,182 | 1,128 → 1,164 | 24 | 600 |
| Bulwark | win `transit-yard-bulwark-mixed-three-cpu-team` (result at 31,274) | 31,394 | 1,128 → 1,164 | 24 | 600 |

The win sessions pass through the title, play, pause and result
screens. In every session the deepest System mark is reached in the
first 600 updates of play and never grows after, so the menus, pause,
save, load, restart and result screens stay shallower than play. The
probe does not say which call chain set the mark. The IRQ mark stays
24 bytes, under its 32-byte bound.

A frame whose deepest bytes were written with zeros reads shallower,
so the marks are measurements, not bounds. They sit below the static
bound, as they should.

**What moving the guard would buy.** With the candidate's bound and
the tool's 512-byte margin, `__iwram_end` could reach 0x03007728. The
candidate ends at 0x030051B8. That is 9,584 bytes more than today, or
9,512 more than the current guard allows.

Measured points, busy p95 / worst update. E2a, E2b and E2c are the
base plus a candidate set, linked under a relaxed guard:

| Build | IWRAM | `full-melee` | `combat-effects` | `crowded-routes` | `mass-move` | `worker-economy` |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| base | 20,952 | 472,676 / 504,587 | 447,737 / 511,185 | 395,920 / 424,003 | 275,411 / 531,882 | 219,295 / 269,447 |
| candidate | 20,920 | 415,367 / 434,509 | 394,186 / 456,449 | 349,285 / 383,080 | 245,284 / 462,361 | 194,624 / 243,951 |
| E2a: draw set, `path_next_tile` in ROM, no route kernels | 26,856 | 408,173 / 428,952 | 387,547 / 448,239 | 340,100 / 372,935 | 250,004 / 540,131 | 191,090 / 238,170 |
| E2b: update set | 28,632 | 435,325 / 458,870 | 435,313 / 490,594 | 389,918 / 415,205 | 267,579 / 506,382 | 211,981 / 260,794 |
| E2c: death effects, command band, route kernels | 26,272 | 443,036 / 468,175 | 435,658 / 490,223 | 389,134 / 417,374 | 269,201 / 464,204 | 217,236 / 263,538 |

E2a holds the passes whole, with `draw_unit_with_images()` and the
cut-meter path inlined, plus the E2a candidates in the table above. It
was built before the route kernels moved, which is why its `mass-move`
worst update is slower. On the four other benchmarks it is 1.7–2.6%
below the candidate at p95 with 5,936 more bytes. E2b and E2c show
that the update-side and death-effect sets are worth far less than the
draw passes: with 5.3–7.7 KB more than the base, they reach 0.9–7.9%
below it at p95, where the candidate reaches 10.9–12.1% within today's
guard.

Proposal, for the owner to decide:

1. Move the guard to 0x03005A00 (+2,048 bytes). That brings back what
   this branch moved to ROM, `gfx_line`, `gfx_frame`,
   `frontier_muzzle_pixel`, `is_traversable` and the minimap blit (856
   bytes, 14,707 cycles summed over the five benchmarks). It also adds
   the death band, legs, hostile test, death-effect draw and
   `sc64_auto_target_visible` (1,140 bytes, 11,038 cycles). In
   `full-melee` these add up to about 9,900 cycles an update, 2.4% of
   its p95. The System stack would keep 9,216 bytes.
2. Move it to 0x03007200 (+8,192 bytes): the E2a set on top of the
   candidate's route kernels and visibility functions, about 29.1 KB.
   By the E2a row, expect about 2% more at p95 on four of the five
   benchmarks. The System stack keeps 3,072 bytes, 2.5 times the static
   bound.
3. Do not go past 0x03007728. Past that the 512-byte margin over the
   static bound is gone.

Before any of these, `tools/gba_iwram_hot.py check` should become a
build step for the Frontier cartridges, so that a deeper call chain
fails the build instead of relying on the reserve.

## Checks

On `2428bd1` and later commits of this branch:

* `python3 tools/check_source_tree.py`: pass.
* `./dev build`: the default ROM is unchanged (SHA-256 `8c63b200…`).
* `make frontier-factions`: all three cartridges build within the
  unchanged guard and pass `tools/verify_roms.py`.
* The Frontier host tests (`test-original-skirmish`,
  `test-frontier-factions`, terrain spans, route cache, minimap,
  visibility spans, command band, target grid, ring, steering and
  packed actors): pass. The placement macros compile away on the host,
  so these check the out-of-line helpers.
* `./dev parity`: `REPORT 3, SKIP 1`; this machine has no private
  goldens.

The ROM-derived `SC64_*` profiles get no new placement: every macro
added here expands to the old attribute or to nothing outside the
Frontier cartridges. The full `./dev test` and the Terran campaign
build and tests were run on the branch head; see its pull request.
