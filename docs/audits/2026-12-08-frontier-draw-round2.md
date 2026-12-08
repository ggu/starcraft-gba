# Frontier drawing, second round (2026-12-08)

This round continues `2026-12-08-frontier-whole-frame.md`. It works on
the cycles spent outside `game_update()` in the three dense benchmarks
of `tests/frontier_dense_benchmarks.json`, worst updates first. It does
not change a presented pixel or any game state. All figures come from
mGBA 0.10.5 through the headless runner. None was measured on a
physical GBA.

The base is `52378f8`, the head of the whole-frame branch. The
candidate code is `6901126`. Commands are those of the whole-frame audit:
`frontier_dense_bench.py frame`, `frame-compare` and `--by-category`.

The goal was 30% off the p95 of non-update busy cycles in
`combat-effects`, and no update with more than 20k cycles of HUD
drawing. Neither was reached. The sections below say what was reached
and why the rest is out of reach without a visible change.

## Changes

1. **Command panel patching** (`frontier_command_hud.h`). The panel
   was redrawn whole whenever its key changed: every clock tick of a
   building's queue, every hit point of a selected unit, every
   placement status. When the new key differs from a page's cached key
   only in values that sit in fixed cells, the panel now repaints just
   those cells, on the page itself or after copying the shown page's
   band. These are the clock, hit points and their bars, order counts,
   construction and training progress, the queue slots, prices and the
   hint line. Every other change still takes the full redraw.
2. **Order list in OBJ VRAM** (`frontier_command_menu.h`). The open
   order list is an opaque 130 × up to 105 panel drawn over the map on
   every frame. Its pixels depend only on the row count, the cursor and
   each row's state and cost. The first drawing of a key is read into
   the OBJ tile VRAM, which Frontier leaves unused, and later frames
   with the same key copy it back with one 16-bit DMA per row.
3. **One unit gather** (`frontier_unit_pass.h`). `draw_map()` walked
   the roster twice and ran the full `draw_unit_with_images()` prologue
   for every live unit in both walks. The Frontier pass gathers the
   drawn units once, in roster order, then draws every ring and then
   every body. Workers and fighters are painted inline, with exactly
   one walk-track update per drawn unit as before.
4. **Row-clipped rings and meters** (`common/gba.c`). The fast ring
   and meter painters refuse a shape whose rows cross the field's top
   or bottom edge. Those units fell back to the generic ellipse and to
   `draw_actor_vitals()` with its divisions. Row variants now paint the
   same pixels and skip only the clipped rows.
5. **Host frame trace** (`tests/frontier_render_trace.c`,
   `tools/frontier_render_trace.py`). This replays a tape through two
   builds' `game_update()`/`game_render()` loops. It compares a hash of
   every presented page and displayed RGB frame. A `transitions` tape
   scripts pause, save, load, restart, unit cycling, the order list,
   order modes, placement, box selection and scrolling into every map
   edge and corner.

## Results, Foundry, base → candidate

Cycles per update, mean / p95 / max, base → candidate.

| Part | combat-effects (604 updates) | crowded-routes (615 updates) | worker-economy (601 updates) |
| --- | ---: | ---: | ---: |
| busy (all work) | 452,673 / 504,947 / 564,574 → 448,402 / 501,659 / 561,823 | 387,439 / 429,268 / 451,096 → 382,005 / 426,057 / 447,142 | 226,297 / 268,587 / 292,853 → 215,373 / 235,794 / 285,871 |
| non-update busy | 243,866 / 291,845 / 397,288 → 239,595 / 288,123 / 325,100 | 246,341 / 270,491 / 366,739 → 240,908 / 264,613 / 302,255 | 157,521 / 197,825 / 270,600 → 146,597 / 164,374 / 195,688 |
| drawing, total | 227,606 / 273,744 / 396,194 → 223,341 / 270,905 / 318,793 | 228,290 / 252,103 / 365,647 → 222,862 / 246,989 / 285,998 | 146,385 / 186,510 / 269,502 → 135,466 / 153,914 / 191,677 |
| · terrain | 39,565 / 41,028 / 41,410 → 39,994 / 41,464 / 41,902 | 39,769 / 41,681 / 41,747 → 40,215 / 42,185 / 42,251 | 39,399 / 40,884 / 41,172 → 39,786 / 41,276 / 41,612 |
| · static objects | 24,425 / 32,921 / 33,502 → 24,422 / 32,918 / 33,499 | 22,323 / 26,947 / 26,952 → 22,320 / 26,944 / 26,949 | 21,579 / 23,180 / 24,080 → 21,576 / 23,177 / 24,077 |
| · units | 82,749 / 136,775 / 181,074 → 85,476 / 138,436 / 182,884 | 91,585 / 118,222 / 165,077 → 91,448 / 118,159 / 166,163 | 14,675 / 19,764 / 24,294 → 16,897 / 21,880 / 26,616 |
| · effects | 9,952 / 16,594 / 22,135 → 9,952 / 16,594 / 22,135 | 2,325 / 6,847 / 21,094 → 2,325 / 6,847 / 21,094 | 1,065 / 1,065 / 1,065 → 1,065 / 1,065 / 1,065 |
| · HUD | 16,395 / 60,097 / 133,342 → 13,852 / 27,181 / 58,083 | 18,795 / 26,522 / 133,930 → 17,237 / 26,499 / 46,625 | 26,546 / 63,625 / 142,850 → 18,314 / 35,222 / 60,370 |
| · minimap | 29,928 / 35,344 / 35,573 → 29,084 / 29,242 / 35,135 | 28,606 / 28,636 / 34,533 → 28,172 / 28,202 / 34,095 | 22,704 / 27,464 / 27,763 → 21,259 / 21,432 / 27,325 |
| · other | 24,291 / 26,512 / 28,152 → 20,260 / 22,495 / 42,706 | 24,587 / 26,572 / 28,018 → 20,845 / 22,509 / 42,602 | 20,117 / 21,590 / 23,392 → 16,268 / 17,493 / 37,952 |
| · HUD + other | 40,687 / 79,704 / 161,494 → 34,112 / 46,509 / 81,505 | 43,382 / 51,217 / 161,948 → 38,082 / 47,111 / 81,935 | 46,663 / 80,791 / 166,045 → 34,583 / 51,772 / 86,028 |
| · units + other | 107,040 / 162,031 / 207,734 → 105,736 / 159,727 / 205,407 | 116,172 / 143,173 / 188,482 → 112,293 / 139,147 / 185,459 | 34,792 / 39,765 / 41,533 → 33,166 / 38,586 / 57,976 |
| audio | 15,397 / 17,881 / 18,451 → 15,391 / 17,875 / 18,445 | 17,189 / 17,638 / 18,744 → 17,183 / 17,632 / 18,738 | 10,272 / 10,937 / 11,579 → 10,266 / 10,931 / 11,573 |
| idle (VBlank wait) | 109,118 / 149,288 / 329,693 → 113,389 / 156,936 / 331,469 | 174,352 / 262,008 / 391,133 → 179,786 / 267,672 / 395,277 | 335,494 / 359,037 / 409,741 → 346,418 / 362,205 / 411,629 |

The Rovers and Bulwark cartridges were measured on `combat-effects`.
Their figures match Foundry's to within a few cycles per category, as
in the whole-frame audit.

* **Non-update p95:** −1.3% in `combat-effects`, −2.2% in
  `crowded-routes` and −16.9% in `worker-economy`.
* **Worst non-update update:** 397k → 325k, 367k → 302k and 271k →
  196k. The command panel no longer redraws whole on clock and
  hit-point changes, and the order list is no longer drawn row by row
  on every frame.
* **Deadline:** in `combat-effects`, one update instead of two
  exceeds two VBlanks, by 31 cycles instead of 2,782. It is still
  presented on time, as the whole-frame audit explains.
* **HUD drawing:** updates above 20k fall from 107 to 97, from 272 to
  267 and from 379 to 323. The largest remaining ones (about 50k) are
  selection changes, which need a new panel layout, and the first frame
  of a new order-list key. Pairs of 25–29k updates recur every 60
  updates; this round did not isolate their cause.
* **The order list's first frame on a new key** now also reads the
  drawn list back into VRAM. That is why `other` has a higher maximum
  (28k → 43k). Later frames with the same key cost a copy instead of a
  redraw.
* **Units + other in `worker-economy`:** the max rises from 41.5k to
  58.0k for the same reason. That update opens the order list.

### Per idea, combat-effects

Measured by stacking the commits:

| Step | non-update mean | non-update p95 | non-update max | HUD + other p95 | HUD + other max | units + other mean |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| base | 243,866 | 291,845 | 397,288 | 79,704 | 161,494 | 107,040 |
| + panel patching, order list (1, 2) | 240,948 | 291,814 | 326,574 | 50,566 | 85,605 | 107,122 |
| + unit gather, row clipping (3, 4) | 238,968 | 287,316 | 324,010 | 46,139 | 81,130 | 105,033 |
| candidate (gather list moved to EWRAM) | 239,595 | 288,123 | 325,100 | 46,509 | 81,505 | 105,736 |

The order list draws inside `draw_map()` and its function name falls
outside the bench tool's HUD rule. Its cost moved from `hud` to `other`
in the per-category table. HUD and other are therefore reported
together here.

## Why the unit p95 is far above its mean

In `combat-effects` the units category averages 83k but reaches 137k at
p95 and 181k at worst. The slow updates are not a different kind of
work. They are the same per-unit work on more units, and more of those
units are selected:

* In the heaviest sub-window (updates 25100–25170), about 46 unit
  bodies are drawn per update and 44 of them are selected. Units cost
  117k per update there, about 2,550 cycles per drawn unit.
* That is split as follows: body blits 34.2k (about 744 cycles each,
  from ROM words through the IWRAM painter), and selection rings 9.3k
  plus 7.9k in the generic ellipse for rings cut by a screen edge.
  Meters are 11k, plus about 9k in `draw_actor_vitals()` and its
  divisions for meters cut by an edge. The walk track is 5.4k,
  `draw_unit_with_images()` itself 13.3k, faction lookup 2.2k, and the
  legs and treads 5.5k.
* The window's camera sits on the selected army. Units only pass
  through it in the mean. A selected unit costs about 500 cycles
  more than an unselected one: its ring and meter. At a screen edge it
  costs about 2,500 more, through the generic fallbacks.

Changes 3 and 4 remove the prologue and the row-clipped fallbacks.
They cut units + other by about 2k mean and 3.5k p95. The body blit is
already the IWRAM ARM painter. Its cost is VRAM read-modify-write for
partly transparent words plus ROM word loads. What is left per unit is
spread over a dozen helpers of 200–900 cycles each.

## Measured and dropped

* **Patching the resource band** (minerals, gas, supply). Repainting
  only the changed number cells, then counting digits by comparison
  instead of division, was pixel-identical. It was 1.3k cycles per
  update slower on average in `combat-effects`. The band is cheap to
  redraw (a DMA fill and about 20 glyphs), and the patch did not pay
  for its checks.
* **Rings and meters cut by the left or right screen edge, pixel by
  pixel.** This was exact, but ran from ROM. It was up to 26k cycles
  slower on updates with a selected army at the screen edge (updates
  25104–25126) than the IWRAM ellipse and meter fallbacks it replaced.

## Not reached, and proposals

The candidate's non-update p95 in `combat-effects` is 288,123
(−1.3%). The 30% target is 204,292, 84k lower. The per-category p95s
are 41k for terrain rows, 29k for the minimap and 18k for audio
observation; those are out of scope or owned by other work. Static
objects are 33k, HUD and other 47k, and units 138k. Reaching the
target from drawing alone would need the unit pass at about half its
cost in its heavy updates. Exact software changes in the allowed areas
do not get near that.

* **Hardware sprites for unit bodies** (needs owner approval: visible).
  This would remove the 34k of body blits and most leg pixels, about
  a third of the unit pass in its heavy updates. Tracers, death effects and meters drawn over
  bodies would then appear under them.
* **Body words in VRAM.** This was measured in the whole-frame round at
  about 2.3k per update. It now competes with the order-list cache for
  the 16 KiB of OBJ tile VRAM (6,064 + 13,650 bytes).
* **Edge-clipped ring and meter painters in IWRAM.** These would cut
  the edge fallbacks, about 30k in a benchmark update with the selected
  army at the left edge, to a few thousand cycles. They
  need about 300 bytes of IWRAM, and 56 are free.
* **Selection changes and the first frame of a new order-list key**
  still redraw the panel or the list whole. They are the remaining HUD
  spikes (about 50k). They are inherent to a new layout.
* **`game_audio_observe`** walks every unit and building each update
  (15–18k). It belongs to the audio path and was not touched.

## Equality evidence

* **Emulator, `frame-compare`:** 0 presented-page and 0
  displayed-frame hash mismatches, and equal page sequences. This holds
  for all three Foundry benchmarks (604, 615 and 601 updates) and for
  `combat-effects` on Rovers and Bulwark. All 174 state objects match
  on every update, and the exported SRAM is identical.
* **Host frame traces** (`tools/frontier_render_trace.py compare`,
  base tree vs candidate): 33 tapes, 601,420 updates, every presented
  page and RGB frame identical.
  * Foundry: `transitions`, all 21 win cases and the three battle tapes.
  * Rovers and Bulwark: `transitions`, two win cases and the
    `combat-effects` battle each.
  * `transitions` covers pause, save, load (menu and key), restart,
    unit and army cycling, and the order list with cursor moves. It
    also covers the move, attack and placement modes, box selection,
    and holding the cursor into each map edge and corner.
  * Over the tapes, the command panel took the patch path 112,592
    times and the full redraw 10,190 times.
* **Host fixtures:**
  * `test-frontier-command-band` compares the panel with an independent
    full drawing through 20 extra patch transitions.
  * `test-frontier-ring` and `test-frontier-packed-actors` compare the
    row painters with the ellipse and with `draw_actor_vitals()` under
    the field clip.
  * Deliberately broken painters fail them.
* **Win tapes:** `tools/frontier_win_replay.py` with a plain runner on the candidate Foundry ROM (`ca3a26b3…`): all 21 Foundry win cases end won on their recorded end update, exit 0.

## Memory, each cartridge

| Region | Change |
| --- | --- |
| ROM text | +4,648 bytes (Foundry 109,780 → 114,428). The ROM image stays 262,144 bytes. |
| IWRAM | 0 (20,936 used; no new stack use: the gather list is static) |
| EWRAM `.bss` | +616 (80,668 → 81,284): gather list 576, order-list key 36, alignment 4 |
| VRAM | up to 13,650 bytes of OBJ tile VRAM (0x06014000–), otherwise unused in Frontier |
| Linker limits, stack reserve | unchanged |
