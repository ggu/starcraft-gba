# Frontier drawing, HUD and audio, round 4 (2026-12-10)

> **Status: unfinished (stopped 2026-12-10).** The headline figures in "Target" were measured. The generated tables marked "Not filled in" were not written, a first `./dev test` run failed in `test-starcraft` and its re-run was not confirmed complete, and the Terran profile test was interrupted. Treat every "identical" statement here as unverified until the checks are re-run.

This round has two parts. The first corrects the whole-frame cycle
attribution of `tools/frontier_dense_bench.py` for the link-time-optimised
build with its IWRAM set. The second cuts the work outside `game_update`
(drawing, HUD, audio and glue) without changing any state, save, frame or
sound.

It covers the Frontier cartridges (Foundry, Rovers, Bulwark) and shared
engine code. The base is `claude/perf-integration` at `79f23a2`.

All cycle figures come from mGBA 0.10.5 through a local profiling runner
built from `tools/sc64_headless_replay.c` with `-DSC64_HEADLESS_PROFILE`.
None was measured on a physical GBA. No parity with any other game is
claimed.

## Part 1: whole-frame attribution

### What was wrong

`frame --by-category` gives each instruction the category of the last
anchor executed. Anchors are the inlined passes of `game_render` and the
out-of-line functions named like a draw pass whose callers are all drawing
code. The caller test read only direct `bl` edges. Under LTO, a call from
ROM Thumb code into IWRAM ARM code is a long call: the caller loads the
address from its literal pool (`ldr rN, =f`) and branches to a local
`bx rN` stub. Such a callee had no callers, so it was never anchored, and
its cycles went to whatever anchor ran before it, usually `render_other`.
Five whole passes were affected: `frontier_draw_terrain`,
`frontier_draw_units`, `frontier_minimap_dots`, `draw_death_vfx` and
`game_audio_observe`. Audio-named functions were also excluded from
anchoring outright.

### The fix (commit "Attribute LTO and IWRAM frame cycles to their passes")

* `direct_callers` also counts a literal-pool word equal to a function's
  start address as a call edge. Pool words inside interworking veneers are
  skipped: a veneer is not a caller.
* Audio functions are anchored like the others.
* A new `field_ui` category holds the field cursor, the selection and
  hostile queries, the command menu and ring and the controls strip.
  These were in `render_other`. The pause screen stays in `hud`.
* The runner's per-category per-PC profile covers the whole 256 KiB ROM
  and 31 categories plus IRQ (it covered 128 KiB and 15).

The categories still sum to the busy total of every update (to within
rounding), and busy totals are unchanged: only the split moves.

### Corrected categories, base `79f23a2`, Foundry, mean cycles per update

_Not filled in. The run was stopped on 2026-12-10, when work moved to another machine, before this part was generated. Re-run the checks before relying on this branch._

### Corrected categories for all five benchmarks (base)

_Not filled in. The run was stopped on 2026-12-10, when work moved to another machine, before this part was generated. Re-run the checks before relying on this branch._

### Check on a non-LTO all-ROM build

A build with no IWRAM code (`GBA_HOT` empty) and no LTO, otherwise
identical, gives a consistent split. Every pass costs more there, as ROM
Thumb code should, and `render_other` is again only glue
(`gfx_frame_sides`, the `draw_map` glue, one `gfx_rect`, clip and
viewport). That build is pixel- and state-identical to the base.

| mean per update | full-melee base | full-melee all-ROM | combat-effects base | combat-effects all-ROM |
| --- | ---: | ---: | ---: | ---: |
| game_update | 138,300 | 237,595 | 145,135 | 268,473 |
| terrain | 30,736 | 42,263 | 30,430 | 42,368 |
| static | 11,041 | 12,069 | 21,924 | 24,119 |
| units | 58,636 | 76,034 | 68,254 | 85,537 |
| effects | 23,028 | 27,715 | 4,333 | 5,222 |
| hud | 13,442 | 13,758 | 8,697 | 8,937 |
| minimap | 12,521 | 15,577 | 12,087 | 15,334 |
| field_ui | 14,969 | 15,355 | 17,238 | 17,589 |
| render_other | 5,107 | 6,552 | 5,178 | 6,627 |
| audio | 9,095 | 15,342 | 8,592 | 14,722 |
| busy | 317,821 | 463,302 | 322,810 | 489,971 |

### Per-function ranking outside `game_update`

The runner takes code ranges (`PR`) and reports their cycles since the
last read (`PF`), under the same `game_update` exclusion as the per-PC
profile. With `--by-category`, the bench maps every function, and every
inlined pass of `game_render` (named `game_render:<function>`), to a
range and reads it after each update. `result.json` stores mean, p95 and
max self cycles per update for the 60 largest. `gfx_end` is mostly the
VBlank wait, which is idle, not busy.

_Not filled in. The run was stopped on 2026-12-10, when work moved to another machine, before this part was generated. Re-run the checks before relying on this branch._

## Part 2: reductions

Each change is its own commit.

1. **Terrain band copy** (`gfx_repeat_scanline`, Frontier only). The band
   painter repeated one 240-pixel scanline down a band with a DMA per row.
   It now loads eight words into registers and stores them down every row,
   column by column, then the last four. Each VRAM word is written once,
   as before; the copy drops the DMA's source reads and per-row setup.
2. **Body blit entry** (`gfx_blit_body_words`, Frontier only). Frontier
   body frames are compile-time constants. A static assertion proves the
   size limits `gfx_blit_sprite_words` checked on every call, and bodies
   enter past those checks. The narrow-frame row loop takes its entry
   address once per sprite instead of re-dispatching per row. Builds
   without packed actors compile `gfx_blit_sprite_words` exactly as before
   (the Terran ROM's copy is byte-identical).
3. **Audio observer** (shared). `game_audio_observe` wrote each unit's
   snapshot (a volatile store) before its remaining checks, which forced
   every later `alive` test to reload the 88-byte record from EWRAM. It
   now reads `alive` once and writes the snapshot last. The same events
   are emitted in the same order.
4. **Field cursor and command card** (shared UI). `field_ui_refresh`
   already walks every unit and building. That walk now also records the
   units and buildings within cursor reach and the selected group's type
   counts and hit points. The selection and hostile queries scan only the
   near lists, in slot order with the same strict tests, and the command
   card key reads the group sums instead of walking every unit again. The
   reference build (`SC64_FIELD_CURSOR_QUERY_REFERENCE`) keeps the
   original scans, and `tests.test_sc64_field_cursor_query` checks the two
   against each other.

### Before and after, Foundry, all five benchmarks

Busy is all main-loop work except the VBlank wait. The deadline is two
VBlanks, 561,792 cycles; slack is 561,792 − busy, and minimum slack is its
smallest value in the window.

_Not filled in. The run was stopped on 2026-12-10, when work moved to another machine, before this part was generated. Re-run the checks before relying on this branch._

Rovers `crowded-routes` and Bulwark `combat-effects` give exactly the
Foundry figures in both builds. The three ROMs differ, but these windows do
not reach the code where the cartridges differ.

### Per-category change

_Not filled in. The run was stopped on 2026-12-10, when work moved to another machine, before this part was generated. Re-run the checks before relying on this branch._

`game_update` is unchanged except on combat-effects (+100 cycles mean,
over the same instructions); the runs show the same update path, so this is
code placement (the IWRAM and ROM addresses below the changed functions
moved).

### Target

The goal was a mean non-update busy at least 20% lower on combat-effects
and full-melee. It was not met: the cut is 7.4% on combat-effects and 6.5%
on full-melee (13,146 and 11,722 cycles per update). No benchmark's worst
frame is slower: every maximum is 2.4–3.3% lower.

### Memory (bytes, Foundry; Rovers and Bulwark move the same way)

| | ROM text | IWRAM code and data | Before IWRAM guard | EWRAM `.data` + `.bss` | Stack reserve |
| --- | ---: | ---: | ---: | ---: | ---: |
| base `79f23a2` | 117,856 | 20,720 | 272 | 72 + 86,104 | 11,536 |
| this branch | 119,016 | 20,624 | 368 | 72 + 86,272 | 11,632 |
| change | +1,160 | −96 | +96 | +168 | +96 |

No function entered or left IWRAM; the guard, linker limits and stack top
are unchanged. IWRAM shrinks because the terrain copy grows 8 bytes, the
blit 88 bytes smaller and the observer 16 bytes smaller. EWRAM grows by
the near lists (`ui_near_unit`, `ui_near_building` and their counts) and
the group sums. The deepest System-mode stack in the windows is unchanged
(880 bytes).

### What stayed identical, and how it was checked

* **Game state and save.** `frontier_dense_bench.py run` and `compare` on
  all five benchmarks, base against this branch: every named RAM object
  identical after every update, and the exported SRAM identical. The new
  `ui_near_*` and `ui_group_*` objects exist only in this branch and are
  listed as such.
* **Frames.** `frame` and `frame-compare` on all five benchmarks and on
  Rovers and Bulwark: every presented page and every displayed frame hash
  identical, and the per-update state digest identical.
* **Sound.** The mixer is not touched. The observer emits the same events
  in the same order; it reads the same fields and writes the same snapshot
  word after the same checks.
* **Win tapes.** WINS
* **Other ROMs.** The default ROM changes, intentionally, through the two
  shared changes (field UI and observer). With the field UI commit left
  out, only `game_render` differs. The Terran Transport1 ROM differs from
  the base only through the observer: with `game_audio.h` reverted it is
  byte-identical to the base (`b6d648cb…`).

## Negative results

* **`gfx_fill_rows` as an `stm` loop.** The flat terrain fill is a DMA
  with a fixed source, which already writes VRAM at about two cycles a
  word, the bus limit. A register store loop cannot beat it. The terrain
  gain came only from the band copy, which also had to read its source.
* **A compact roster in VRAM** for the unit passes. Building it costs
  about as much as one consumer saves.
* **A fused painter for building frames** (`gfx_rect`, `gfx_frame`,
  `gfx_diamond`). It would need IWRAM it cannot win under the placement
  rule, or a ROM path slower than today's IWRAM primitives.
* **`memcmp`, `memcpy`, minimap blit.** Already word-based.
* **Unrolling the terrain inner loop further.** Marginal.
* **Folding the blit's four phase-pointer tests** into one OR. The
  compiler produced the same code.
* **The first two observer variants** grew IWRAM by 20 and 12 bytes; the
  committed one shrinks it.
* **A `mov pc` jump table** in the blit failed the inline-assembly lint
  (`tests/test_sc64_iwram_hot.py` forbids `pc` and `bx` other than
  `bx lr`). The committed loop keeps the entry in `lr` and uses `bx lr`.

## Proposals that need the owner's approval

These would be visible or audible, so none is implemented:

* Run the audio observer every other update. It costs 7.6–9.1k cycles per
  update; halving it delays some unit sounds by one update.
* Refresh the field cursor's hover query every other update. The hover
  highlight and the A-button label could lag the cursor by one update.

## Reproduce

```sh
python3 tools/frontier_dense_bench.py frame RUNNER BENCH --cartridge foundry \
    --build BUILD --output OUT --by-category
python3 tools/frontier_dense_bench.py frame-compare BASE_OUT OUT
python3 tools/frontier_dense_bench.py run RUNNER BENCH --cartridge foundry --build BUILD --output OUT
python3 tools/frontier_dense_bench.py compare BASE_OUT OUT
python3 tools/frontier_win_replay.py RUNNER --output OUT
```
