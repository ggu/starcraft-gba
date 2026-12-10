# Frontier persistent field background and fog change signal (2026-12-08)

This round tried two things on the Frontier cartridges:

1. Keep each display page's field background between frames and restore
   only what changed (a dirty-rectangle renderer for the field).
2. Signal fog changes at the lowest-level fog writes, so consumers can
   skip work while the fog is unchanged.

It continues `2026-12-08-frontier-static-effects-minimap.md`, which
predicted that the first idea would save little in the dense windows.
The measurements below confirm that prediction. The persistent background
is exact but slower, so no build enables it. The fog signal is enabled
and saves 7.1k–8.5k cycles per update on the minimap.

All cycle figures come from mGBA 0.10.5 through the headless profiling
runner (`frontier_dense_bench.py frame --by-category`). None was measured
on a physical GBA. The base is `1a943cb`, the head of
`claude/perf-static-effects`.

## What ships

* **Fog change signal** (`SC_FRONTIER_FOG_SIGNAL`, on for Frontier).
  * **Lowest-level writes.** The two places where visible or explored
    tiles change note the changed bits of each two-word map row:
    * `frontier_finish_visible()`, where the visibility union is
      compared with the previous one.
    * A new ROM stamp for the explored-circle miss path in
      `mark_explored_circle()`.
  * **Grid replacement.** Restart and load replace the grids, so they
    advance an epoch instead of noting bits.
  * **Consumers.** Each consumer has a cell bitmap and a row summary,
    and clears them when it reads. Default builds have one consumer, the
    minimap.
  * **Minimap fog layer.** The minimap keeps its fog layer. It regathers
    only the sample half-rows whose cells changed, and gathers in full
    after an epoch change.
  * **Survives PR #1066.** The hook does not depend on where the union
    lives, so it survives #1066's move of the union onto the stack.
* **Word copies.** The library `memcpy` copies byte by byte on this
  target. The minimap layer now copies with word loops.
* **Host render-trace coverage.** The trace counts more of the
  transitions that a background cache depends on. A new
  `transitions-maps` tape wins a match, returns to the title, takes the
  next map and plays on it.

## Whole-frame results of the shipped change

Mean and worst cycles per update over the benchmark window. *Still* means
the camera matched the camera two updates earlier (the same display page);
*scrolling* means it did not.

| Benchmark | Busy mean | Busy worst | Minimap mean | Still (n) busy mean | Scrolling (n) busy mean | game_update mean |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Foundry combat-effects | 385,458 → 375,279 (−10,179) | 500,915 → 493,272 (−7,643) | 23,778 → 15,281 | (95) −10,119 | (509) −10,191 | −1,682 |
| Foundry crowded-routes | 349,613 → 340,708 (−8,905) | 418,283 → 410,194 (−8,089) | 23,357 → 16,100 | (468) −8,764 | (147) −9,355 | −1,649 |
| Foundry worker-economy | 197,581 → 189,198 (−8,383) | 267,537 → 259,118 (−8,419) | 20,015 → 11,480 | (430) −8,369 | (171) −8,419 | +152 |
| Foundry full-melee | 386,573 → 377,785 (−8,788) | 474,645 → 467,537 (−7,108) | 23,329 → 15,521 | (200) −8,782 | (1) −9,907 | −981 |
| Foundry mass-move | 243,544 → 234,980 (−8,564) | 526,710 → 518,743 (−7,967) | 23,212 → 16,077 | (598) −8,555 | (3) −10,283 | −1,429 |
| Rovers combat-effects | 385,458 → 375,279 (−10,179) | 500,915 → 493,272 (−7,643) | 23,778 → 15,281 | (99) −10,201 | (505) −10,175 | −1,682 |
| Bulwark full-melee | 386,573 → 377,785 (−8,788) | 474,645 → 467,537 (−7,108) | 23,329 → 15,521 | (201) −8,788 | (0) — | −981 |

* **Other categories.** Terrain, static, units, effects, HUD and
  `render_other` are unchanged to the cycle.
* **Rovers and Bulwark.** These cartridges give the same cycle counts as
  Foundry in these windows, in the base as well as the head. Their
  frames, and so their hashes, differ.
* **`game_update`.** It falls in four windows, because the explored stamp
  left IWRAM. In `worker-economy` it rises by 152 cycles on average (181
  worst), which is the cost of noting changes. Busy time still falls
  there by 8,383.

The target was 40k cycles off the mean on `combat-effects` and
`crowded-routes`. This round removes 10.2k and 8.9k. The persistent
background, which was meant to supply the rest, does not pay (next
section).

## The persistent field background, and why it is off

`SC_FRONTIER_FIELD_CACHE`, which no build sets, implements the design in
full.

### Design

* **Marks.** Every painter drawn after the background records the 8×8
  cells it may write, in one mask of 14 bands × 30 columns per page:
  * selection arcs and overlays;
  * death effects (under and over passes);
  * units;
  * weapon strokes;
  * the cursor, its ping and the build site;
  * the box;
  * the order list;
  * mission frames, panels and diamonds;
  * the toast.

  Each box bounds every pixel that its painter can write at any age.
* **Restore.** A page recorded at the same camera restores only these
  cells:
  * the cells that the previous frame on that page marked;
  * cells whose fog changed, from the page's own fog-signal consumer;
  * the old and new boxes of every static object whose drawn state
    changed.

  It repaints those cells with the terrain painter's colors and stone
  strokes. It then replays minerals, geysers and building art, in draw
  order, wherever they meet the restored cells or an object replayed
  before them. Every pixel therefore gets the same last writer as in a
  full repaint.
* **Buildings drawn every frame.** Selected and unfinished buildings are
  drawn each frame, followed by the later building art they meet.
* **Full-repaint fallbacks.** These cases repaint in full:
  * a moved camera, and the first frames after it stops;
  * pause and result panels, and full-screen pages (through the clear
    generation);
  * a fog epoch change;
  * a map change;
  * another clip;
  * more than 200 marked cells.
* **Recording.** A page records marks only while the camera has not moved
  since the other page's frame, so scrolling pays almost nothing.
* **Verify mode.** `SC_FRONTIER_FIELD_CACHE_VERIFY` (host only) paints a
  full background into a scratch page after every restore. It aborts on
  any difference inside the field border.

### Exactness

* **Host frame trace.** With verify mode on, every presented frame is
  identical to the base on 32 runs:
  * Foundry: all 21 win tapes, the 5 battle tapes, `transitions` and
    `transitions-maps`;
  * Rovers and Bulwark: `transitions` and `transitions-maps`.

  The verify check never fired.
* **Emulator.** Frames, all 180 shared state objects and end SRAM are
  identical to the base on `combat-effects`, `crowded-routes` and
  `full-melee`.

### Cost

The measured build used the final restore code, with three fog consumers.

| Foundry benchmark | Busy mean | Busy worst | Still frames | Scrolling frames |
| --- | ---: | ---: | ---: | ---: |
| combat-effects | −1,452 | +15,027 | +8,906 | −3,385 |
| crowded-routes | −10,346 | +26,744 | −12,231 | −4,346 |
| full-melee (all still) | +11,351 | +23,063 | +11,428 | — |

These deltas include the fog signal's minimap saving of about 8k. Without
it, the cache is slower than the base on every benchmark.

### Profile

Profile of `full-melee`, cycles per update, base → cache:

* **Removed:**
  * `gfx_repeat_scanline` 22.7k;
  * `frontier_terrain_mixed_band` 2.9k;
  * `gfx_fill_rows` 2.3k;
  * the static pass, about 11k.
* **Added:**
  * `gfx_rect` +13.4k, the restored terrain runs;
  * restore logic inlined into `game_render` +19k: static state,
    diffing, fog marks and tile colors;
  * `frontier_field_mask_rect` 8.0k, the marks;
  * `frontier_field_replay` 3.3k;
  * effect marks +1.6k.

Why it cannot win in these windows:

1. **The base painter is fast.** Terrain costs about 95 cycles per 8×8
   cell, because one built scanline is copied into each row by DMA. A
   restore pays per cell for marking, per run for clipping and color
   lookup, and per object for replay. Units cover 28–41 % of the field
   cells in the dense windows. At that coverage, restoring part of the
   field costs more than repainting all of it.
2. **Marks cost money every frame.** About 100 units, plus effects, at
   roughly 100 cycles each in ROM Thumb code come to 8–13k per update.
3. **Scrolling dominates `combat-effects`.** The camera moves on 507 of
   604 page draws. A first version kept the background through scrolls,
   copying the other page shifted with one word DMA. The copy alone cost
   21.5k per update, and scrolled frames came out 52k slower than the
   base, so it was removed.

### IWRAM estimate (not taken)

* **Gain.** Moving the marks and the restore loop into IWRAM ARM code
  would roughly halve their ROM Thumb cost, saving about 12–15k on
  `full-melee`. The cache would then break even there, at best.
* **Cost.** About 1.5–2 KB of IWRAM, which has 280 bytes free.
* **Verdict.** It does not justify the space.

## Coverage

The host trace now counts, per tape, toast frames, deaths over buildings,
effects at the field edge, returns to play and map changes.

* **`transitions`** (Foundry):
  * 9,183 updates on screens 0, 1 and 2, with 964 toast frames and 26
    updates with effects at the field edge;
  * 7 returns to play from the pause or title, so it covers the first
    frames after each full-screen menu;
  * pause and resume, save, load at another camera, restart, box
    selection, and the cursor over buildings (1,664 selected-building
    frames);
  * 1,947 camera moves.
* **`transitions-maps`** (Foundry):
  * 8,472 updates on screens 0, 1 and 3;
  * a won match and a return to the title;
  * a map change, then play on the new map;
  * 39 deaths over buildings, 1,535 updates with effects at the field
    edge, and 886 toast frames.

## Memory, Foundry (Rovers and Bulwark alike)

| Region | Base | Head | Change |
| --- | ---: | ---: | ---: |
| ROM text | 117,300 | 118,628 | +1,328 |
| IWRAM code and data | 20,824 | 20,712 | −112 (280 bytes before the guard) |
| EWRAM bss | 86,500 | 87,612 | +1,112 |
| EWRAM data | 72 | 72 | 0 |
| Stack reserve | 11,432 | 11,544 | +112 |
| VRAM (BG and OBJ) | — | — | 0 |

* **IWRAM.** The explored stamp moved the explored-circle miss path out
  of IWRAM, which freed 112 bytes. Nothing was added there.
* **EWRAM.** The 1,112 added bytes are:
  * the minimap fog layer, 576;
  * the fog cell bitmap and row words, 520;
  * the epoch and flags.
* **VRAM.** No VRAM is used; the spare OBJ VRAM was left alone.
* **With the field cache.** The measured build adds about 6 KB of ROM and
  2 KB of EWRAM (two page records, the static snapshot and two more fog
  consumers), and nothing in IWRAM.
* **Default ROM.** The default original-art ROM (`build/StarCraft-GBA.gba`)
  is byte-identical to the base.

## Proposals not shipped

* **Field cache.** Enable it only if a later layout makes restoring
  cheaper than painting. One example is a terrain painter that can copy
  a column range of its built scanline into each row (DMA per row run).
  Even then the marks remain a fixed cost of 8–13k per update.
* **Shifted copy on scroll.** Not worth it while the field is repainted
  by DMA, as described above.
* **Hardware scrolling.** BG2 reference-point scrolling with per-scanline
  HDMA, so scrolled frames would not need a repaint. It would change how
  the HUD and field share one bitmap page; this needs the owner's
  decision.
