# Proposal: Frontier unit bodies as OBJ sprites (2026-12-08)

This is a measured prototype, not a change in behaviour. It is built only
when `FRONTIER_OBJ_BODIES` is set for `make frontier-factions`. With the
flag off (the default), every Frontier ROM and the default ROM are
byte-identical to the base `52378f8`. Adopting it needs the owner's
approval. All figures come from mGBA 0.10.5 through the headless
profiling runner. None was measured on a physical GBA.

## How the frame is drawn today

Frontier draws the whole field in Mode 4, an 8bpp bitmap, double-buffered
at `0x06000000` and `0x0600A000`. `draw_map` draws, in order:

1. terrain, static objects and buildings,
2. the under pass of death effects,
3. selection rings,
4. units in slot order (body, legs or treads or exhaust, cargo badge, meter),
5. death bursts and tracers,
6. the cursor, ping, build site, box frame and command menu.

`game_render` then draws the HUD; its toast overlaps the field. The OBJ
layer, OAM and the 16 KiB of bitmap-mode OBJ tile VRAM
(`0x06014000`–`0x06017FFF`, tiles 512 and up) are unused.

## Design

`starcraft/frontier_obj_units.h` holds all new code. Two hooks in
`sc64_draw_map.h` and one call in `gfx_end` (`common/gba.c`) are guarded
by `SC_FRONTIER_OBJ_BODIES`.

* **Pre-rendered frames.** 14,464 bytes of 8bpp OBJ tiles are written
  once, on the first presented frame:
  - 40 frames of 16x16 fighters: 5 kinds × 2 sides × 4 walk states,
    including the breacher and patcher shapes;
  - 18 frames of 16x8 workers: 2 sides × 3 strides × 3 cargo states;
  - 15 frames of 16x8 meters: 3 colour bands × 5 fill levels.

  The frames copy the software shapes, legs, treads, Rovers exhaust and
  cargo badges pixel for pixel. Black maps to OBJ palette entry 255,
  because entry 0 is transparent.
* **Per-frame plan.** After the selection rings, a plan walks unit
  slots 95 to 0. It repeats the software visibility tests, and it
  advances the walk state exactly once for each unit it takes. It then
  writes OAM words into an EWRAM shadow, highest slot first, with each
  meter just before its body, so OAM priority reproduces the software
  body order. The draw loop skips the planned units.
* **Present.** `frontier_obj_present()` runs right after the page flip
  in `gfx_end`. It copies the shadow to OAM with DMA3, hides stale
  entries and sets `DISPCNT |= 0x3040` (OBJ on, WIN0 on, 1D mapping).
  WIN0 clips OBJ to the field interior (x 1–238, y 13–118). The HUD,
  the frame and the minimap stay above the sprites.
* **Overlay mask.** A mask of 8x4-pixel cells marks what software draws
  after the units: the cursor, ping, build site, box, menu and toast.
  Mode 1 also marks death bursts and tracers. A unit that touches the
  mask is drawn in software.
  - Mode 1 (exact): a software unit also marks its own footprint, so
    lower-slot units under it fall back too.
  - Mode 2: there is no such cascade.

### Limits and overflow behaviour

| Limit | Rule | Fallback |
| --- | --- | --- |
| 128 OAM entries | one entry per body, one per meter | the unit is drawn in software (`sw_oam_full`) |
| OBJ pixels per scanline | ≤954 cycles per line, tracked in 8-line bands (mGBA's limit with HBlank-free OBJ off is 1210) | the unit is drawn in software (`sw_line`) |
| Overlays and draw order | mask hit | the unit is drawn in software (`sw_order`) |
| Meter the frames cannot show (generic vitals bar) | the meter conditions are repeated | the unit is drawn in software (`sw_meter`) |
| OBJ VRAM | 14,464 of 16,384 bytes | fixed at compile time |

Every fallback is a function of game state and the UI only, so it is
deterministic. The benchmark tool reads the counters
(`frontier_obj_stats`) per update.

## Commands

```sh
make frontier-factions FRONTIER_OBJ_BODIES=2 BUILD_DIR=DIR -B   # 1 = exact
python3 tools/frontier_dense_bench.py frame RUNNER BENCH --cartridge CART --build DIR --output OUT
python3 tools/frontier_dense_bench.py frame-compare OFF_OUT ON_OUT
python3 tools/frontier_dense_bench.py compare OFF_OUT ON_OUT
```

The profiling runner now profiles a 256 KiB cartridge, because the
flag-on ROM no longer fits in 128 KiB. The pixel comparison used a
local-only runner command that dumps each presented frame's RGB. mGBA
stores layer flags in the top byte of its output buffer, so the
runner's own displayed-frame hash differs whenever OBJ is enabled, even
for identical RGB.

## Results: mode 2 against flag off

Cycles per update. Busy = all non-idle cycles. Non-update busy = busy
minus `game_update`. The deadline is 561,792 cycles (two VBlanks).

| Benchmark | Units mean | Units p95 | Non-update busy mean / p95 / max | Busy mean / p95 / max | Worst slack | Over deadline |
| --- | --- | --- | --- | --- | --- | --- |
| Foundry combat-effects | 82,749 → 68,543 (−17.2%) | 136,775 → 121,048 (−11.5%) | −4.4% / −4.1% / +8.3% | 452,674 → 441,881 / 504,947 → 493,573 / 564,574 → 578,693 | −2,782 → −16,901 | 2 → 1 |
| Foundry crowded-routes | 91,585 → 88,134 (−3.8%) | 118,222 → 115,078 (−2.7%) | −0.1% / +2.4% / +6.8% | 387,439 → 387,112 / 429,268 → 430,207 / 451,096 → 459,131 | 110,696 → 102,661 | 0 → 0 |
| Foundry worker-economy | 14,675 → 15,529 (+5.8%) | 19,764 → 20,815 (+5.3%) | +1.4% / +1.4% / +3.4% | 226,298 → 228,493 / 268,587 → 273,226 / 292,853 → 296,970 | 268,939 → 264,822 | 0 → 0 |
| Rovers crowded-routes | same as Foundry to the cycle | | | | | |
| Bulwark combat-effects | same as Foundry to the cycle | | | | | |

Other costs:

* `render_other` (plan, mask and present glue) adds 1.1k–2.7k cycles per update.
* `present` adds 0.3k–0.8k cycles per update.
* Every presented update still takes two VBlanks.

## Results: mode 1 (exact) against flag off

Mode 1 is pixel-identical: 0 differing frames in all three benchmarks.
It is slower everywhere:

| Benchmark | Units mean | Busy mean / p95 / max | Worst slack | Over deadline |
| --- | --- | --- | --- | --- |
| combat-effects | +8.5% | +2.2% / +4.5% / +8.0% | −2,782 → −47,785 | 2 → 5 |
| crowded-routes | +24.4% | +6.4% / +8.4% / +8.5% | 110,696 → 72,367 | 0 → 0 |
| worker-economy | +16.0% | +1.6% / +2.2% / +1.8% | 268,939 → 263,522 | 0 → 0 |

Tracers, death bursts and the cursor cascade most units back to
software (combat-effects: 12,538 order fallbacks against 13,534 OBJ
units), so the software path and the plan's cost are paid together.

## OBJ counters (totals per benchmark window)

| Run | Updates | OBJ units | sw_order | sw_meter | sw_oam_full | sw_line | Max entries | Max line cycles | Tile errors |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| mode 2 combat-effects | 604 | 20,544 | 5,528 | 1,166 | 0 | 0 | 103 | 624 | 0 |
| mode 2 crowded-routes | 615 | 11,944 | 6,346 | 5,095 | 0 | 0 | 96 | 640 | 0 |
| mode 2 worker-economy | 601 | 2,719 | 1,097 | 17 | 0 | 0 | 9 | 80 | 0 |
| mode 1 combat-effects | 604 | 13,534 | 12,538 | 1,166 | 0 | 0 | 103 | 592 | 0 |
| mode 1 crowded-routes | 615 | 3,741 | 14,549 | 5,095 | 0 | 0 | 96 | 576 | 0 |
| mode 1 worker-economy | 601 | 2,611 | 1,205 | 17 | 0 | 0 | 9 | 80 | 0 |

There were no OAM or scanline overflow events in any benchmark. The
peak was 103 of 128 entries and 640 of 954 line cycles.

## Visual differences (mode 2)

These are RGB comparisons of every presented frame.

| Benchmark | Frames differing | Pixels in total | Median per differing frame | Max in a frame | Regions | Largest region |
| --- | --- | --- | --- | --- | --- | --- |
| combat-effects | 515 / 604 | 33,649 | 45 | 433 | 2,757 | 201 px, box 32x12 at (3,107) |
| crowded-routes | 507 / 615 | 85,668 | 172 | 249 | 5,150 | 188 px, box 30x15 at (88,104) |
| worker-economy | 45 / 601 | 239 | 3 | 16 | 59 | 16 px, box 5x4 at (102,69) |

Rovers and Bulwark produce the same frames as Foundry in these windows.

Every difference comes from software pixels that now sit under OBJ
pixels:

1. **Tracers and impact sparks under bodies.** Muzzle flashes and
   sparks that overlapped a body are now hidden by it.
2. **Death bursts under bodies.** The burst ring is hidden where a body
   overlaps it.
3. **Draw-order inversions with software units.** A unit drawn in
   software (near the cursor or toast, or one whose meter the frames
   cannot show) used to cover lower-slot neighbours. Now any OBJ
   neighbour covers it. This is the largest kind: meters over dense
   groups at the lower field edge in crowded-routes, and bodies near
   the cursor in combat-effects.

## Game state

Mode 1 and mode 2 leave game state unchanged in every run: the
per-update digests of all 174 state objects match flag off for every
update, and the SRAM hashes are equal. The Foundry win tapes with
mode 2 are reported in the PR.

## Memory (Foundry; Rovers and Bulwark are within a few bytes)

| Region | Flag off | Mode 1 | Mode 2 |
| --- | --- | --- | --- |
| ROM text | 109,780 | 115,644 (+5,864) | 115,204 (+5,424) |
| Cartridge image | 128 KiB | 256 KiB | 256 KiB |
| EWRAM bss | 80,668 | 81,764 (+1,096) | 81,764 (+1,096) |
| IWRAM | — | unchanged (56 bytes free) | unchanged |
| Stack reserve, linker limits | — | unchanged | unchanged |
| VRAM | — | +14,464 OBJ tiles, OAM, OBJ palette | same |

## Is there a cheaper pixel-identical variant?

No useful one was found:

* Mode 1 is the exact variant, and it is slower.
* Moving only selection rings (~2.8k cycles) or meters (~1.0k) to OBJ
  saves at most a few thousand cycles. Rings are drawn under bodies, so
  they would need the same order cascade.
* The plan runs as Thumb code from ROM (about 3 cycles per
  instruction), and it costs about 36k cycles per update in
  combat-effects. Making it cheap would need IWRAM ARM code, and
  IWRAM has no room.
* Drawing the cursor as an OBJ would remove most cursor fallbacks, but
  it changes the cursor's layering, so it is not pixel-identical either.

## Recommendation

Do not adopt as it stands:

* In the heaviest benchmark, mode 2 saves 2.4% of busy cycles on
  average, but its worst frame is 14k cycles slower.
* It changes 85% of presented frames in combat-effects and
  crowded-routes.
* It doubles the cartridge.

Mode 1 keeps the picture but costs time everywhere.
