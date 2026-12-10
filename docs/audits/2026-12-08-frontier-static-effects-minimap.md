# Frontier static objects, effects and minimap (2026-12-08)

This round works on three drawing passes of the Frontier cartridges:
static objects (buildings, minerals, geysers), effects (death effects
and weapon strokes) and the minimap. It continues
`2026-12-08-frontier-whole-frame.md` and
`2026-12-08-frontier-draw-round2.md` and uses their tools:
`frontier_dense_bench.py frame`, `frame-compare`, `--by-category` and
the host frame trace. No presented pixel, game state or SRAM byte
changes. All cycle figures come from mGBA 0.10.5 through the headless
profiling runner. None was measured on a physical GBA.

The base is `6c415fa`, the head of `claude/perf-integration`.

## Where the three passes spend their time (base)

Mean cycles per update, Foundry, `--by-category`:

| Pass | full-melee | combat-effects | Main costs |
| --- | ---: | ---: | --- |
| static objects | 11,706 | 24,420 | `gfx_rect` 5.6k / 10.6k, `gfx_diamond` 0 / 4.7k, frame sides 1.9k / 3.3k, building loop 2.5k / 3.2k |
| effects | 41,030 | 10,027 | library division 16.1k / 5.8k, `gfx_rect` 4.5k, fog lookups 3.4k, muzzle pixels 3.1k, death-effect loops 7k |
| minimap | 27,861 | 29,108 | fog gather 10.7k, dot loops 9.6k / 10.5k, dots 3.2k / 3.8k, blit 3.3k |

## Composition order, and why static pixels are not cached

`draw_map()` paints, in this order, on the back page that
`gfx_begin_preserve()` selects:

1. Terrain and fog: `frontier_draw_terrain()` rewrites every field pixel
   (rows 12–119) each frame, by DMA fills and repeated scanlines.
2. Minerals, then geysers.
3. For each building in slot order: the far half of its selection ring,
   its art, then its overlay (near ring, meter, construction mark).
4. Death-effect remnants, units, death-effect bursts, weapon strokes.
5. Cursor, box, order list, field border; then the HUD and minimap.

Frontier has no cached terrain layer. Unlike the imported-mission
renderer, it repaints the terrain on every frame, and the back page holds
the frame from two updates earlier, with units and effects drawn over its
static objects. Static pixels could only survive between frames if:

* the terrain painter left holes for them, or composed them into its
  scanlines, or
* every unit, effect and overlay recorded what it covered on each page,
  so that only those areas were repainted.

The first changes the terrain painter, which another branch owns (terrain
row copy). It would also save little. Rows with static pixels would need
their own scanline, and copying a 60-word scanline per row costs about as
much as the overdraw it replaces. The second is a dirty-rectangle
renderer for the whole field. In the dense windows, units cover much of
the field, so it would also save little there.

The pass itself is close to its floor. The host trace counts 3 buildings
and no minerals on screen per update in `full-melee`, and 5.2 buildings
and 1.9 minerals in `combat-effects`. Each building is 4–5 overlapping
rectangles, a frame and a detail. Pixel writes are already word fills
in fast RAM, so the cost is per primitive and per row, not per pixel.
This round therefore removes only the work that draws nothing: the far
arc and overlay calls for buildings that are neither selected nor under
construction.

## Changes

1. **Minimap pass moved to `starcraft/sc64_minimap_draw.h`.** The code is
   unchanged and every ROM is byte-identical. This frees 7,755 bytes in
   `starcraft/game.c` under the 512 KiB source limit.
2. **Minimap dots straight into the raster.** Frontier walks buildings,
   then units, with the same filters in the same order. It writes the
   raster byte at `x * 3 >> 7`, which equals `x * 24 / 1024` for
   in-world positions. Other positions take the general dot as before.
3. **Death effects without library divisions** (shared painter
   `sc64_death_vfx_render.h`, also used by the ROM-derived profiles).
   Thumb code on the ARM7TDMI has no long multiply, so even a division by
   a constant becomes a library call. The painter now uses
   `starcraft/sc64_small_div.h`:
   * Constant divisors use a 32-bit reciprocal multiply when the
     numerator is below 32,768 in magnitude. Otherwise the division
     itself runs, so the result is C's quotient for every int.
   * The burst fraction `256 * age / burst` takes eight restoring steps.
   * The ellipse step for the clamped radii 1–48 comes from a table.
   * The remnant stage `min(3 * age / total, 2)` uses two comparisons.

   `test-sc64-small-div` checks every helper against C division. It
   covers every numerator in ±70,000 for each constant divisor used,
   every numerator in ±40,000 for every divisor 1–1024, every
   `a < b < 4096` pair for the fraction, every pair below 4,096 and 9,000
   for the stage and clamp, and 5 million random 32-bit pairs for each.
4. **Remembered hash remainders** (Frontier and the original skirmish
   only). Rubble places up to ten pieces with two 32-bit remainders each,
   every frame for 30 seconds. Building bursts add six per frame. A
   256-entry table keyed by the full numerator and divisor returns the
   remainder the division would give.
5. **Muzzle pixels from the ROM dispatcher.** The per-pixel writer was a
   fast-RAM function that called back into ROM for the fog lookup.
   Inlining it keeps the same tests in the same order and frees 128 bytes
   of IWRAM. The cycle count is about the same: 5.4k instead of 5.1k in
   `full-melee`.
6. **Building overlay calls only when they can draw.** See the section
   above.
7. **Half-rate minimap flag, off by default.** `SC_FRONTIER_MINIMAP_HALF_RATE`
   refreshes the gather and the dots every other frame. It exists only to
   measure the proposal below. No build enables it.
8. **Static-object coverage in the host frame trace.** Each traced update
   now also records the live buildings, those under construction, the
   minerals left, the static objects drawn and the page drawn. The summary
   counts the transitions that the minimap dots, the overlay test and the
   remainder table depend on.

## Results

Mean cycles per update by category; busy is mean / p95 / max; margin is 561,792 minus the largest busy update.

| Benchmark | Build | update | units | terrain | effects | minimap | static | other | audio | HUD | busy mean / p95 / max | margin | over |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| foundry full-melee (201) | base | 153,895 | 75,792 | 40,141 | 41,030 | 27,861 | 11,706 | 17,809 | 16,017 | 18,994 | 404,406 / 472,676 / 504,587 | 57,205 | 0 |
|  | head | 153,895 | 75,792 | 39,657 | 28,421 | 23,329 | 11,147 | 18,180 | 16,017 | 18,975 | 386,573 / 452,418 / 474,645 | 87,147 | 0 |
|  | change | | | | | | | | | | -17,833 / -20,258 / -29,942 | | |
| foundry combat-effects (604) | base | 155,703 | 85,481 | 40,102 | 10,027 | 29,108 | 24,420 | 20,260 | 15,392 | 13,857 | 395,510 / 447,737 / 511,185 | 50,607 | 0 |
|  | head | 155,703 | 85,481 | 39,665 | 6,116 | 23,778 | 23,623 | 20,707 | 15,392 | 13,834 | 385,458 / 439,020 / 500,915 | 60,877 | 0 |
|  | change | | | | | | | | | | -10,052 / -8,717 / -10,270 | | |
| foundry crowded-routes (615) | base | 114,372 | 91,448 | 40,323 | 2,373 | 28,197 | 22,321 | 20,845 | 17,183 | 17,237 | 355,460 / 395,920 / 424,003 | 137,789 | 0 |
|  | head | 114,372 | 91,448 | 39,868 | 2,209 | 23,357 | 21,432 | 21,368 | 17,183 | 17,214 | 349,613 / 390,257 / 418,283 | 143,509 | 0 |
|  | change | | | | | | | | | | -5,847 / -5,663 / -5,720 | | |
| foundry mass-move (601) | base | 126,929 | 6,034 | 31,135 | 1,410 | 28,066 | 2,969 | 22,444 | 17,610 | 11,009 | 248,768 / 275,411 / 531,882 | 29,910 | 0 |
|  | head | 126,929 | 6,034 | 31,071 | 1,410 | 23,212 | 2,163 | 22,967 | 17,610 | 10,985 | 243,544 / 270,021 / 526,710 | 35,082 | 0 |
|  | change | | | | | | | | | | -5,224 / -5,390 / -5,172 | | |
| foundry worker-economy (601) | base | 52,692 | 16,898 | 39,895 | 1,065 | 21,284 | 21,576 | 16,269 | 10,267 | 18,328 | 199,435 / 219,295 / 269,447 | 292,345 | 0 |
|  | head | 52,692 | 16,898 | 39,500 | 1,065 | 20,015 | 21,116 | 16,560 | 10,267 | 18,306 | 197,581 / 217,314 / 267,537 | 294,255 | 0 |
|  | change | | | | | | | | | | -1,854 / -1,981 / -1,910 | | |
| rovers combat-effects (604) | base | 155,703 | 85,481 | 40,102 | 10,027 | 29,108 | 24,420 | 20,260 | 15,392 | 13,857 | 395,510 / 447,737 / 511,185 | 50,607 | 0 |
|  | head | 155,703 | 85,481 | 39,665 | 6,116 | 23,778 | 23,623 | 20,707 | 15,392 | 13,834 | 385,458 / 439,020 / 500,915 | 60,877 | 0 |
|  | change | | | | | | | | | | -10,052 / -8,717 / -10,270 | | |
| bulwark full-melee (201) | base | 153,895 | 75,792 | 40,141 | 41,030 | 27,861 | 11,706 | 17,809 | 16,017 | 18,994 | 404,406 / 472,676 / 504,587 | 57,205 | 0 |
|  | head | 153,895 | 75,792 | 39,657 | 28,421 | 23,329 | 11,147 | 18,180 | 16,017 | 18,975 | 386,573 / 452,418 / 474,645 | 87,147 | 0 |
|  | change | | | | | | | | | | -17,833 / -20,258 / -29,942 | | |

The Rovers and Bulwark windows give exactly the Foundry figures in every
column, on both builds, as in the earlier audits.

* **Goal.** The goal was 40k off the mean busy cycles of `full-melee`
  and 30k off `combat-effects`. This round reaches 17.8k and 10.1k. No
  benchmark's worst update is slower. The worst updates are 29.9k,
  10.3k, 5.7k, 5.2k and 1.9k faster.
* **Effects** fall by 31% in `full-melee` (41.0k → 28.4k) and by 39% in
  `combat-effects` (10.0k → 6.1k). Library division in the pass falls
  from 16.1k to 1.0k.
* **Minimap** falls by 4.5k–5.3k in every battle window. Most of what is
  left is the fog gather (10.7k) and the record loads of the dot loop
  (8.1k).
* **Static objects** fall by 0.4k–0.9k. As explained above, the pass
  stays per-frame.
* **Terrain** reads about 0.4k–0.5k lower. Its code did not change, so
  this is a code-placement effect in ROM, not a gain from this work.
  Likewise, "other" is 0.4k–0.5k higher because the building loop's
  control flow is now counted as `draw_map()` glue.

### Per idea, Foundry `full-melee`

Measured by stacking the commits (mean cycles per update):

| Step | effects | minimap | static | busy mean | busy max |
| --- | ---: | ---: | ---: | ---: | ---: |
| base `6c415fa` | 41,030 | 27,861 | 11,706 | 404,406 | 504,587 |
| + minimap dots (2) | 41,030 | 23,331 | 12,230 | 400,004 | 499,587 |
| + division-free death effects (3) | 34,213 | 23,331 | 12,230 | 393,187 | 493,871 |
| + remainder table, muzzle pixels (4, 5) | 28,421 | 23,331 | 12,230 | 387,395 | 475,455 |
| + overlay test (6) = head | 28,421 | 23,329 | 11,147 | 386,573 | 474,645 |

The static figure rises by 0.5k after change 2 although no static code
changed. That is ROM placement again. The overlay test then removes
1.1k.

## Equality evidence

* **Emulator, `frame-compare` against the base:** 0 presented-page and
  0 displayed-frame mismatches and equal page sequences. All 179 shared
  state objects match at every update, and the exported SRAM is
  identical (`2d864c0b…`). This holds for all five Foundry benchmarks
  (201, 604, 615, 601 and 601 updates), Rovers `combat-effects` and
  Bulwark `full-melee`. The only object in one build is the remainder
  table `sc64_death_vfx_mods`.
* **Host frame traces** (`tools/frontier_render_trace.py compare`, base
  tree against head): 35 tapes, 628,166 updates, every presented page
  and RGB frame identical, and the new static-state columns identical.
  * Foundry: `transitions`, all 21 win cases and the five battle tapes.
  * Rovers and Bulwark: `transitions`, two win cases and the
    `combat-effects` battle each.
  * Over these tapes the trace crosses:
    * 296 construction starts and 204 completions;
    * 301 buildings destroyed and 150 minerals depleted;
    * 291 reveals and 37 re-coverings by fog of a static object with
      the camera still;
    * 32,155 changes of the static set by scrolling, including into
      every map edge and corner in `transitions`;
    * 628,131 page flips;
    * the earlier pause, save, load, restart, order list and box
      selection coverage.
* **Division helpers:** `test-sc64-small-div`, see change 3.
* **Win tapes:** all 21 Foundry cases of `tools/frontier_win_replay.py`
  win on their recorded tick with the head ROM (`0d41308d…`), in mGBA
  through the plain headless runner.

## Memory

| Region | Frontier cartridges (each) | Default ROM |
| --- | --- | --- |
| ROM text | +1,196 bytes (Foundry 116,104 → 117,300) | +676 bytes (64,660 → 65,336) |
| IWRAM | −128 bytes (20,952 → 20,824; 40 → 168 bytes before the guard) | 0 |
| EWRAM `.bss` | +2,048 bytes (84,452 → 86,500): the remainder table | 0 |
| VRAM | 0 | 0 |
| Stack reserve | +128 bytes (11,304 → 11,432) | unchanged |

`starcraft/game.c` shrinks from 524,215 to 516,460 bytes.

## Proposals not shipped

* **Minimap every other frame** (needs the owner's approval: the picture
  lags by up to one update). Measured with the flag on, against the head:

  | Benchmark | minimap mean | busy mean | busy p95 | busy max |
  | --- | ---: | ---: | ---: | ---: |
  | full-melee | 23,329 → 13,911 | 386,573 → 377,156 (−9,417) | 452,418 → 441,387 | 474,645 → 474,666 |
  | combat-effects | 23,778 → 14,058 | 385,458 → 375,739 (−9,719) | 439,020 → 431,624 | 500,915 → 481,452 |

  The mean drops by about 9.5k, but refresh updates still cost the full
  pass, so the worst update gains little or nothing.
* **Minimap background from a fog change signal.** The 10.7k fog gather
  reads 1,152 bytes of the visibility and exploration grids every frame.
  A generation counter, bumped by the visibility code whenever either
  grid changes, would let the minimap reuse its background and redraw
  only the dots. The visibility code has another owner and many writers
  (unions, clears, saves, loads, restarts), so a read-only detector would
  cost as much as the gather. Estimated gain: about 10k per update while
  the fog is still, less while it changes.
* **Minimap dots from the unit pass.** The unit pass already reads every
  unit's record. If it also noted each live unit's minimap byte, the dot
  loop would not have to reload 96 EWRAM records (about 8k). This touches
  `frontier_unit_pass.h`, which the selection-ring and health-meter
  branches are changing.
* **Static pixels in the terrain scanlines.** Composing buildings and
  minerals into the terrain painter's per-row scanlines would replace
  their vertical-RAM read-modify-writes with fast-RAM byte stores. It
  needs a scanline per affected row. The estimate is about half the
  static pass (6–12k), and it needs the terrain painter's owner.
* **IWRAM.** No code was added to IWRAM. A fast-RAM span painter for
  death-effect bands (about 300 bytes) would cut the per-call cost of
  their `gfx_rect` calls. That is an estimated 3–4k in `full-melee`.
