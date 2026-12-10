# Frontier dense-battle `game_update` (2026-12-10)

> **Status: unfinished (stopped 2026-12-10).** The cycle tables below were measured. The equality checks were still running: the five benchmark frame runs had finished, the win-tape replays had reached 11 of 21 without a recorded result, and the census had not started. `./dev test` printed no failure but was not confirmed complete; the Terran profile test was interrupted. Treat every "identical" statement here as unverified until the checks are re-run.

This round tries to lower `game_update` cost in the dense battles on the
Frontier cartridges, without changing any game state. The target was a
p95 at least 25% lower on `combat-effects` and `full-melee` (Foundry),
with no benchmark's worst update slower. **The target is not met.** The
changes below lower the full-melee p95 by 6.7% and the combat-effects
p95 by 2.7%. Section "Why 25% is out of reach" explains the gap.

All cycle figures come from mGBA 0.10.5 through local runners built from
`tools/sc64_headless_replay.c` (the profiling build adds
`-DSC64_HEADLESS_PROFILE`). None was measured on a physical GBA. No
parity with any other game is claimed.

The base is `claude/perf-integration` at `79f23a2`.

## What ships

Five commits on top of the base. Each keeps every presented frame and
every named RAM object identical, update by update (section "Equality").

1. **Cheaper entry test in `nearest_enemy_typed`** (`54567e1`,
   `starcraft/sc64_nearest_enemy.h`). The grid path's range checks become
   one unsigned compare per range: `(unsigned)max_distance - 1u < 128u`
   and `(unsigned)(x | y) < WORLD_W`. The second form relies on
   `WORLD_W == WORLD_H == 1024`, which `frontier_target_grid.h` already
   asserts. Under LTO this shortens the function by 8 bytes (644 → 636).
   I did not find the ~950-cycle per-call slowdown reported in #1070 at
   this base: in combat-effects the whole function costs about 450
   cycles per call (26.1k cycles over 58 calls per update), and the
   entry change saves about 0.1k per update, within run-to-run noise.
   The cause of the #1070 figure stays open.
   That commit also contained a two-pass candidate filter, which commit 3
   removes again (see "Negative results").
2. **Patch the target grid instead of rebuilding it** (`75ee061`,
   `starcraft/frontier_target_query.h`). When the target generation
   changes, `frontier_target_grid_begin()` used to rebuild every sector
   bitset and owner list. It now first tries
   `frontier_target_grid_patch()` (ROM): it re-keys every unit and
   building, and if at most 16 actors changed sector, owner or presence,
   it clears their old bits, sets the new ones, moves list entries
   (lists stay in ascending slot order), invalidates the rectangle caches
   once and recomputes the hostile masks. Otherwise it rebuilds as
   before. The host fixture (`tests/frontier_target_grid_fixture.c`,
   `check_patch_matches_rebuild`) compares the patched grid bit for bit
   with a forced rebuild after each of 6,000 random refreshes, 3,345 of
   which took the patch path.
3. **Return to the single candidate pass** (`e3705cc`). The lookup body is
   again exactly the base's.
4. **Inline the first rectangle-cache hit** (`0a568be`). The key, hash and
   first-cache test of `frontier_target_rect()` now inline into
   `nearest_enemy_typed()` (IWRAM). Only a miss calls the IWRAM function
   `frontier_target_rect_fill()`, which replaces `frontier_target_rect()`
   as the same resident and is 8 bytes smaller. No IWRAM resident is
   added or removed, so this is not a placement change.
5. **Pulse folds in the Frontier AI** (`cf3f82a`, `0d6614f`,
   `starcraft/skirmish_adapter.h`). `skirmish_recover_idle_miners()`
   builds a depot's filtered patch list once per owner instead of once
   per idle worker. `frontier_ai_collect_units()`, which already walks the
   units at the start of the CPU pulse, now also counts workers and gas
   workers and makes one pass over the buildings. `skirmish_sync_ai()`
   reads these counts instead of rescanning units and buildings for each
   bot, and the pulse seeds its supply-capacity and queued-supply caches
   from the same pass. Within one pulse an owner's units and buildings
   change only through its own intents, which run after its own sync, so
   the start-of-pulse counts are the ones each sync would find.

New storage, none of it game state:

| Object | Where | Why it is not state |
| --- | --- | --- |
| `u8 patches[MAX_MINERALS]` | stack, `skirmish_recover_idle_miners` | rebuilt every pulse from minerals and the depot; never outlives the call |
| `FrontierAiUnits` new fields (`workers`, `gas_workers`, `buildings`, `townhall`, `barracks`, `cap`, `queued_*`) | stack, `skirmish_update` | filled at the start of each pulse; the pointer is cleared at its end |
| `FrontierAiPulse` seeded at pulse start | stack, `skirmish_update` | was already a per-pulse cache; it is now filled earlier with the values the first call would compute |

No new global object, so the state digest's object list (188 objects) is
unchanged.

## Results, base `79f23a2` against this branch, Foundry

Cycles per update from the profiling runner's `frame` mode, mean / p95 /
max. Busy is all main-loop work except the VBlank wait. The deadline is
two VBlanks, 561,792 cycles; minimum slack is the deadline minus the
busy maximum.

| Benchmark (updates) | Build | `game_update` mean / p95 / max | Busy mean / p95 / max | Min slack |
| --- | --- | ---: | ---: | ---: |
| combat-effects (604) | base | 145,338 / 165,310 / 228,212 | 322,810 / 366,872 / 422,992 | 138,800 |
| | this branch | 142,397 / 160,919 / 219,664 | 319,870 / 363,846 / 420,104 | 141,688 |
| | change | −2.0% / −2.7% / −3.7% | −0.9% / −0.8% / −0.7% | +2,888 |
| full-melee (201) | base | 138,395 / 181,735 / 213,690 | 317,821 / 380,935 / 400,584 | 161,208 |
| | this branch | 135,039 / 169,515 / 195,613 | 314,465 / 370,616 / 398,459 | 163,333 |
| | change | −2.4% / −6.7% / −8.5% | −1.1% / −2.7% / −0.5% | +2,125 |
| crowded-routes (615) | base | 103,909 / 130,920 / 167,552 | 291,054 / 322,636 / 361,884 | 199,908 |
| | this branch | 100,887 / 127,923 / 157,439 | 288,032 / 319,581 / 359,186 | 202,606 |
| | change | −2.9% / −2.3% / −6.0% | −1.0% / −0.9% / −0.7% | +2,698 |
| mass-move (601) | base | 112,398 / 127,027 / 287,999 | 200,686 / 221,277 / 388,327 | 173,465 |
| | this branch | 111,592 / 124,300 / 287,413 | 199,880 / 220,236 / 387,741 | 174,051 |
| | change | −0.7% / −2.1% / −0.2% | −0.4% / −0.5% / −0.2% | +586 |
| worker-economy (601) | base | 47,393 / 57,143 / 92,669 | 159,563 / 177,717 / 229,035 | 332,757 |
| | this branch | 46,992 / 56,701 / 85,385 | 159,162 / 177,262 / 228,679 | 333,113 |
| | change | −0.8% / −0.8% / −7.9% | −0.3% / −0.3% / −0.2% | +356 |

No benchmark's worst update is slower. The profiling runner is
deterministic: two runs of the same build give the same counts.

### Where the cycles went (self cycles per update)

| Function | combat-effects base → branch | full-melee base → branch |
| --- | ---: | ---: |
| `frontier_target_rect` (now `frontier_target_rect_fill`, misses only) | 10,494 → 5,067 | 13,523 → 9,426 |
| `nearest_enemy_typed` (now holds the inlined cache hit) | 26,061 → 28,617 | 22,089 → 23,341 |
| `frontier_target_grid_rebuild` + `_begin` → `_patch` | 577 → 227 | 2,846 → 1,674 |
| `frontier_combat_held` (also inlines the hit) | 565 → 696 | 3,610 → 4,430 |
| `skirmish_update` | 513 → 454 | 655 → 459 |

`frontier_hold_range` (+204, combat-effects) and `sc64_unit_bucket_move`
(+440, full-melee) now appear as separate functions: LTO stopped
inlining them after the code above changed size. They do the same work.

The patch matters most on the spikes: a full rebuild costs about 8–10k
cycles plus about 3k for re-keying in `frontier_target_grid_begin`. In
full-melee the patch path averages 1.7k cycles per update, against
2.8k for rebuild and begin in the base.

## Why 25% is out of reach

* In combat-effects the p95 is the 30th-slowest of 604 updates. The
  median update is already about 143k cycles and the p95 165k, so a 25%
  lower p95 (124k) needs nearly every update to fall by about a quarter,
  not just the spikes.
* Nearly three quarters of a dense update (106k of 145k cycles in
  combat-effects) is per-unit work that the existing indexes already
  bound: `move_toward` and the steer mask (48k in
  combat-effects), target lookup (37k) and `update_orders` (21k). What is
  left in them is mostly loads from the 88-byte unit records in EWRAM
  (about 8 cycles each). Moving those records or their hot fields to
  IWRAM needs space that does not exist: 272 bytes are free before the
  guard.
* The large items that remain exact (fog stamping in
  `mark_visible_circle`, 13.8k) do work proportional to visible units on
  every update; I found no exact way to skip it.

## Negative results

* **Two-pass candidate filter** (`54567e1`, removed in `e3705cc`). A
  first loop kept only the candidates whose mirror position lies in the
  query square, in registers, and a second applied the remaining tests.
  Measured with the grid patch (build "c2"): combat-effects +0.6k and
  full-melee +4.8k cycles of mean update against the base. The patch
  alone saves about 1.2k in full-melee, so the filter itself cost about
  6k there: in full-melee most candidates pass the x test (235 of 271),
  so the second walk repeats nearly all the work.
* **Inlining the steer mask into `move_toward`.** It fits in IWRAM on
  its own, but `move_toward` plus the mask measured about 1.1k cycles
  more per update in combat-effects. I did not trace why.
* **Recording changed slots in the collision-bucket refresh.** The
  refresh is inlined into the IWRAM `update_orders`, and the extra code
  overflowed IWRAM ("IWRAM code exhausts the 11 KiB stack reserve").
  Change detection moved into the ROM patch function instead.
* **Finer target sectors.** Counting candidates per query in
  combat-effects: 456 with 32px sectors, 144 with 16px, 23 with 8px. In
  full-melee: 271 with 32px, 219 with 16px. Finer sectors would raise the
  cost of filling rectangles and the number of rectangle-cache misses,
  and the full-melee gain is small. Not built.
* **Bucket links in IWRAM.** Moving `sc64_unit_bucket_next` to IWRAM
  would save an estimated 0.8k cycles per update in combat-effects but
  would take all of the free IWRAM, or the eviction of a current
  resident under the min-slack rule. Not attempted.

## Proposals that change state (not implemented)

* **Stagger the CPU pulse.** Each CPU player plans on `frame % 60 == 0`,
  so all of them plan in one update. Planning bot `i` on
  `frame % 60 == 20 * i` (or similar) would spread that work over three
  updates. It changes when each AI acts, so every state hash and win
  tape changes; it is a rule change for the owner to decide. Not
  measured.

## Equality

_Not filled in. The run was stopped on 2026-12-10, when work moved to another machine, before this part was generated. Re-run the checks before relying on this branch._

## Memory

| Cartridge | ROM text | IWRAM free before guard | EWRAM bss | EWRAM free |
| --- | ---: | ---: | ---: | ---: |
| Foundry | 117,856 → 119,968 (+2,112) | 272 → 280 (+8) | 86,104 (0) | 167,776 (0) |
| Rovers | 117,872 → 119,984 (+2,112) | 272 → 280 (+8) | 86,104 (0) | 167,776 (0) |
| Bulwark | 117,896 → 120,008 (+2,112) | 272 → 280 (+8) | 86,104 (0) | 167,776 (0) |

The guard, the stack reserve and the linker limits are unchanged. The
system stack low point in combat-effects and full-melee moves from
`0x03007a90` (880 bytes) to `0x030079e8` (1,048 bytes), from the
pulse's patch list and larger count struct; the IRQ stack stays at 24
bytes.

The default ROM (`81ebd2fc…`) and the Terran Transport1 ROM
(`b6d648cb…`) are byte-identical to the base: every change is under
`SC_FRONTIER_TARGET_GRID` or `SC_ORIGINAL_SKIRMISH`, which only the
Frontier builds define. The Frontier ROMs change: Foundry `2fdf4e17…` →
`ecba21c9…`, Rovers `e71cdeb4…` → `fd409303…`, Bulwark `99881aca…` →
`d6209714…`.

## Commands

_Not filled in. The run was stopped on 2026-12-10, when work moved to another machine, before this part was generated. Re-run the checks before relying on this branch._
