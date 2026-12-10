# Frontier worst updates: the mass-move route spike

This note follows the late-update census of 2026-12-08. It cuts the cost
of the most expensive update in any Frontier tape: the update in which
45 selected units receive one move order across Transit Yard. All
figures come from the headless mGBA runner. They say nothing about
physical GBA hardware.

Base: `claude/perf-integration` at `8d7a56f`. Branch head: `9e30714`
(`claude/perf-worst-updates`). Every change is in
`starcraft/frontier_route_separator.h`, which only the Frontier
cartridges compile (`SC_FRONTIER_ROUTE_SEPARATOR`). The default ROM is
byte-identical to the base (SHA-256 `8c63b200…`).

## What the order update spends

At input update 42,855 of `transit-yard-foundry-mass-move`, 38 route
queries run in one update. The route cache, the axis step and the bit
spans miss them all, because a long wall separates the units from their
goals. Of 38 queries, 27 are distinct (start, goal) pairs. The center-cut
separator answers 25; the other two fall through to the detour search.
Self cycles in the base, from the census profiler:

| Function | Base |
| --- | ---: |
| `frontier_separator_axis_step` | 86,003 |
| `frontier_separator_leg` | 71,616 |
| `move_toward` | 29,052 |
| `frontier_steer_mask_at` | 23,064 |
| `direct_path_clear` | 19,814 |
| `update_orders` | 17,025 |
| `path_next_tile` | 16,114 |
| `frontier_detour_step` | 16,068 |
| `frontier_route_fill_row` | 6,246 |
| `frontier_separator_same_cut` | 5,909 |

The separator runs in ROM (Thumb, through an ARM veneer); at about
3 cycles per instruction its leg walks dominated.

Unit formations do not share goals: `issue_order` spreads a group over
about 15 goal cells, so a per-goal shared search cannot win. A shared
bit-parallel flood from each goal was tried and measured, exact against
the route tests, at 4.19 million cycles for this update; it was dropped.

## Changes

Each change keeps the answer of every route query: the separator is an
exact tier, and a leg only proves that a path of the lower-bound length
exists. Gains are self cycles at update 42,855.

1. **Count each portal run once per cut** (`c3df565`). A leg walked the
   portal column from the cut toward its row for every query. The open
   run of each portal column and direction is now counted once and kept
   until the cut is prepared again. Leg cycles 71,616 → 35,920.
2. **Remember legs until the cut changes** (`c3213ba`). Many queries
   share a crossing and terminal. A 64-entry direct-mapped table of leg
   answers, tagged with an epoch that advances whenever a cut is
   prepared, answers repeats. Leg cycles 35,920 → 26,043.
3. **Answer open goals in closed form** (`e8ea338`). An open goal is
   its own and only terminal, so its lower bound through a crossing is
   a sum of distances. The general terminal loop stays for blocked
   goals. Axis-step cycles 86,003 → 62,139.
4. **Settle legs exactly when the walk misses** (`d5572bd`). The walk
   tries a few vertical-horizontal-vertical shapes. When none fits, the
   rows between the ends are swept with the existing route row fill: a
   monotone path exists exactly when the far end is reached. Both
   remaining queries are now answered by the separator, and the detour
   search (16,068) no longer runs in this update.
5. **Find the transposed band in one row pass** (`9e30714`). The band
   lips of the transposed cut compared map columns cell by cell
   (5,909). One pass over the route rows marks every nearby column that
   differs from the central one.

A sixth change, pricing each start column's crossing once per query,
was slower on the emulator (axis step 64,767 against 62,139) and was
dropped before review.

Each change has a host test in `tests/frontier_route_cache.c`:

* every portal run against the original walk, on 24 random grids, half
  with walled cuts and a few gaps;
* the open-goal path against the general loop on 4,000 random queries
  per grid (at least 500 answered);
* each leg, the remembered leg and the walk against dynamic programming
  over the rectangle between the ends (at least 2,000 paths, at least
  100 found only by the sweep);
* the one-pass band test and the prepared band lips against the column
  comparison.

Each check was mutated and the test failed; mutations that it did not
catch changed nothing (the sweep needs no horizon mask, which was then
removed).

## Results

### Benchmarks, Foundry, `frame` accounting (cycles per update)

| Benchmark | Build | update mean | p95 | max | busy mean | p95 | max | min slack |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| crowded-routes (615) | base | 109,262 | 137,055 | 173,286 | 350,349 | 391,177 | 419,737 | 142,055 |
| | branch | 109,187 | 136,947 | 173,286 | 350,274 | 391,177 | 419,737 | 142,055 |
| combat-effects (604) | base | 150,495 | 171,368 | 233,791 | 390,301 | 442,478 | 498,049 | 63,743 |
| | branch | 150,495 | 171,368 | 233,791 | 390,301 | 442,486 | 498,045 | 63,747 |
| worker-economy (601) | base | 51,461 | 61,929 | 97,709 | 198,204 | 217,959 | 268,201 | 293,591 |
| | branch | 51,461 | 61,929 | 97,709 | 198,204 | 217,959 | 268,201 | 293,591 |
| full-melee (201) | base | 150,044 | 191,202 | 227,744 | 400,556 | 468,870 | 500,497 | 61,295 |
| | branch | 150,044 | 191,202 | 227,744 | 400,556 | 468,870 | 500,497 | 61,295 |
| mass-move (601) | base | 120,241 | 138,598 | 376,597 | 242,080 | 266,841 | 509,408 | 52,384 |
| | branch | 116,925 | 130,589 | 280,902 | 238,764 | 263,452 | 413,717 | 148,075 |

Mass-move: the order update falls by 95,695 cycles (−25.4%), its p95
by 5.8% (re-plans every 24 updates use the same separator), and the
worst margin to two VBlanks rises from 9.3% to 26.4%. The other four
benchmarks route little across the central cut; their changes are
within a few hundred cycles. Every update of every benchmark presents
after two VBlanks in both builds.

### Census, all 26 Foundry tapes

`frontier_late_census.py run --digest-every 60` on both builds. All 26
tapes reach their recorded result in both: the 21 win tapes win on
their recorded tick and the five battle tapes are in play on theirs.
Every one of the 516,767 play updates presents after two VBlanks in
both builds.

| | Base | Branch |
| --- | ---: | ---: |
| Mean `game_update`, all play updates | 70,632 | 70,472 |
| Updates above 200,000 | 53 | 48 |
| Updates above 229,000 | 7 | 7 |
| Updates above 250,000 | 3 | 3 |
| Updates above 280,000 | 1 | 1 |
| Largest update | 376,842 | 281,151 |

Tape maxima that changed:

| Tape | Base max | Branch max |
| --- | ---: | ---: |
| `transit-yard-foundry-mass-move` | 376,842 | 281,151 |
| `transit-yard-three-cpus` | 221,914 | 170,687 |
| `transit-yard-mixed-three-cpu-team` | 196,016 | 173,792 |
| `transit-yard-rovers-mixed-three-cpu-team` | 189,854 | 164,391 |
| `transit-yard-three-cpu-team` | 185,279 | 162,493 |
| `transit-yard-two-cpus` | 179,980 | 156,948 |
| `transit-yard-cpu-team` | 143,928 | 131,976 |
| `transit-yard-foundry` | 123,818 | 100,712 |
| `transit-yard-rovers` | 87,445 | 81,435 |
| `transit-yard-foundry-dense-team-window` | 242,484 | 242,408 |
| `transit-yard-bulwark-mixed-three-cpu-team` | 181,232 | 181,228 |
| `stone-gardens-bulwark-three-foundry-ffa` | 252,053 | 252,041 |
| `stone-gardens-bulwark-mixed-three-cpu-team` | 255,021 | 255,491 |
| `stone-gardens-rovers-mixed-three-cpu-team` | 201,763 | 202,209 |
| `stone-gardens-mixed-three-cpu-team` | 199,582 | 199,726 |
| `stone-gardens-bulwark-repeat-foundry-cpu-team` | 199,033 | 199,209 |
| `stone-gardens-cpu-team` | 143,545 | 143,997 |
| `stone-gardens-foundry` | 78,494 | 78,558 |

**Known cost.** Six Stone Gardens maxima rise by 64–470 cycles. At the
worst one (update 13,639 of `stone-gardens-bulwark-mixed-three-cpu-team`)
the profile shows `memset` +324 and `frontier_separator_axis_step` +146:
the 128-byte reset of the run memo when a cut is prepared, in an update
that prepares a cut and asks it few questions. Tracking known runs in a
bit mask instead of a reset would remove it; it was not done.

Top 20, base:

| # | Cartridge | Tape | Input update | Tick | Cycles | VBlanks | Live |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | foundry | transit-yard-foundry-mass-move | 42,855 | 41,793 | 376,842 | 2 | 88 |
| 2 | foundry | stone-gardens-bulwark-mixed-three-cpu-team | 13,639 | 13,212 | 255,021 | 2 | 62 |
| 3 | foundry | stone-gardens-bulwark-three-foundry-ffa | 20,079 | 19,620 | 252,053 | 2 | 85 |
| 4 | foundry | transit-yard-foundry-dense-team-window | 23,701 | 23,045 | 242,484 | 2 | 71 |
| 5 | foundry | transit-yard-foundry-mass-move | 23,701 | 23,045 | 242,484 | 2 | 71 |
| 6 | foundry | stone-gardens-bulwark-three-foundry-ffa | 24,850 | 24,301 | 233,926 | 2 | 92 |
| 7 | foundry | stone-gardens-bulwark-three-foundry-ffa | 24,669 | 24,120 | 233,082 | 2 | 96 |
| 8 | foundry | stone-gardens-bulwark-full-melee | 24,466 | 23,880 | 227,879 | 2 | 80 |
| 9 | foundry | stone-gardens-bulwark-three-foundry-ffa | 24,729 | 24,180 | 225,826 | 2 | 94 |
| 10 | foundry | stone-gardens-bulwark-full-melee | 23,976 | 23,400 | 224,069 | 2 | 94 |
| 11 | foundry | stone-gardens-bulwark-near-capacity | 23,976 | 23,400 | 224,069 | 2 | 94 |
| 12 | foundry | stone-gardens-bulwark-full-melee | 24,406 | 23,820 | 222,197 | 2 | 88 |
| 13 | foundry | transit-yard-three-cpus | 11,993 | 11,832 | 221,914 | 2 | 18 |
| 14 | foundry | transit-yard-foundry-mass-move | 42,999 | 41,937 | 219,244 | 2 | 88 |
| 15 | foundry | stone-gardens-bulwark-three-foundry-ffa | 23,756 | 23,220 | 217,236 | 2 | 92 |
| 16 | foundry | stone-gardens-bulwark-full-melee | 23,796 | 23,220 | 216,311 | 2 | 94 |
| 17 | foundry | stone-gardens-bulwark-near-capacity | 23,796 | 23,220 | 216,311 | 2 | 94 |
| 18 | foundry | stone-gardens-bulwark-full-melee | 19,234 | 18,720 | 213,424 | 2 | 75 |
| 19 | foundry | stone-gardens-bulwark-near-capacity | 19,234 | 18,720 | 213,424 | 2 | 75 |
| 20 | foundry | stone-gardens-bulwark-full-melee | 22,293 | 21,717 | 211,497 | 2 | 83 |

Top 20, branch:

| # | Cartridge | Tape | Input update | Tick | Cycles | VBlanks | Live |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | foundry | transit-yard-foundry-mass-move | 42,855 | 41,793 | 281,151 | 2 | 88 |
| 2 | foundry | stone-gardens-bulwark-mixed-three-cpu-team | 13,639 | 13,212 | 255,491 | 2 | 62 |
| 3 | foundry | stone-gardens-bulwark-three-foundry-ffa | 20,079 | 19,620 | 252,041 | 2 | 85 |
| 4 | foundry | transit-yard-foundry-dense-team-window | 23,701 | 23,045 | 242,408 | 2 | 71 |
| 5 | foundry | transit-yard-foundry-mass-move | 23,701 | 23,045 | 242,408 | 2 | 71 |
| 6 | foundry | stone-gardens-bulwark-three-foundry-ffa | 24,850 | 24,301 | 233,926 | 2 | 92 |
| 7 | foundry | stone-gardens-bulwark-three-foundry-ffa | 24,669 | 24,120 | 233,082 | 2 | 96 |
| 8 | foundry | stone-gardens-bulwark-full-melee | 24,466 | 23,880 | 227,879 | 2 | 80 |
| 9 | foundry | stone-gardens-bulwark-three-foundry-ffa | 24,729 | 24,180 | 225,826 | 2 | 94 |
| 10 | foundry | stone-gardens-bulwark-full-melee | 23,976 | 23,400 | 224,069 | 2 | 94 |
| 11 | foundry | stone-gardens-bulwark-near-capacity | 23,976 | 23,400 | 224,069 | 2 | 94 |
| 12 | foundry | stone-gardens-bulwark-full-melee | 24,406 | 23,820 | 222,197 | 2 | 88 |
| 13 | foundry | stone-gardens-bulwark-three-foundry-ffa | 23,756 | 23,220 | 217,236 | 2 | 92 |
| 14 | foundry | stone-gardens-bulwark-full-melee | 23,796 | 23,220 | 216,311 | 2 | 94 |
| 15 | foundry | stone-gardens-bulwark-near-capacity | 23,796 | 23,220 | 216,311 | 2 | 94 |
| 16 | foundry | stone-gardens-bulwark-full-melee | 19,234 | 18,720 | 213,424 | 2 | 75 |
| 17 | foundry | stone-gardens-bulwark-near-capacity | 19,234 | 18,720 | 213,424 | 2 | 75 |
| 18 | foundry | stone-gardens-bulwark-full-melee | 22,293 | 21,717 | 211,497 | 2 | 83 |
| 19 | foundry | stone-gardens-bulwark-near-capacity | 22,293 | 21,717 | 211,497 | 2 | 83 |
| 20 | foundry | stone-gardens-bulwark-full-melee | 24,418 | 23,832 | 210,715 | 2 | 86 |

The detour search (`frontier_detour_step` 75,620 and
`frontier_route_fill_row` 37,763 self cycles at update 13,639) dominates
the second update, and target lookup, steering and the CPU pulse
dominate the free-for-all and full-melee updates below it.

## State equality

* `frame-compare` on all five Foundry benchmarks: every presented page
  identical, and every one of 178 RAM objects identical on every update
  (615, 604, 601, 201 and 601 updates).
* `compare` on mass-move on Rovers and Bulwark: 601 updates, 178 objects
  identical on every update, same exported SRAM.
* The three new objects (`frontier_separator_runs`,
  `frontier_separator_legs`, `frontier_separator_epoch`) exist only in
  the branch. They are search memos: each entry is checked against the
  cut epoch or reset when a cut is prepared, and only decides how fast
  a leg is answered.
* Detour and BFS scratch objects stayed identical in the benchmark
  comparisons.
* Census: `frontier_late_census.py compare --require-digest` over all
  26 tapes (8,639 digest updates, per-update tick, screen and live
  sequences, results and SRAM) passes with four scratch objects: the
  three memos and `frontier_separators`. The latter is the lazily
  prepared cut summary; while `valid` is set its contents follow from
  the walk grid, and it is prepared again before any read when it is
  clear. It differs in seven Transit Yard tapes only in the `valid` flag
  of the transposed cut: a query whose leg on the first cut used to fail,
  and so prepared the second cut, is now answered on the first cut
  (checked at update 4,620 of `transit-yard-two-cpus`, where the two
  builds' walk grids and summaries are otherwise equal).

## Memory and stack

| Area | Base | Branch | Change |
| --- | ---: | ---: | ---: |
| ROM text (Foundry) | 116,520 | 117,368 | +848 |
| IWRAM code and data | 18,744 | 18,744 | 0 |
| EWRAM data | 72 | 72 | 0 |
| EWRAM bss | 82,404 | 82,916 | +512 |

IWRAM holds the same functions at the same addresses; the linker only
reorders the ARM-to-Thumb veneers. The lowest stack point stays 2,212
bytes below the top in every benchmark.

## Goals not met

* Mass-move order update: 280,902, not under 250,000.
* No census update above 200,000: not met (see the census).
* 20% off `game_update` p95 in combat-effects and full-melee: not met
  (0%). Their spikes come from target lookup, steering, sight and the
  CPU pulse. The hot parts of steering and target lookup
  (`move_toward`, `frontier_steer_mask_at`, `frontier_target_rect`,
  `nearest_enemy_typed`, `update_orders`) and of detour routing
  (`frontier_detour_step`, `frontier_route_fill_row`) are in IWRAM,
  which this branch does not change.
* The CPU pulse (`skirmish_update`, 33,000–39,000 self cycles in the
  free-for-all and full-melee spikes) is spread over a dozen short
  scans, none above 2,300 cycles. Folding the building scans of
  `skirmish_sync_ai`, `owner_supply_cap` and `owner_reserved_supply`
  into one pass at the start of the pulse would save an estimated
  4,000–6,000 cycles; it was not done.

## Proposals, not shipped

* **IWRAM.** `frontier_separator_axis_step` (1,656 bytes) and
  `frontier_separator_leg` (810 bytes) run as Thumb from ROM. As ARM in
  IWRAM they would take an estimated 40–55% fewer cycles: about
  35,000–48,000 fewer at the mass-move order update, which would bring
  it near 235,000–245,000. This needs about 2.5 KB of IWRAM, more than
  the 2,248 bytes free today, so it belongs to the IWRAM budget work.
* **Spread group re-plans** (a rule change). The order puts every unit's
  route timer at zero in the same update; offsetting each unit's first
  plan by its formation index would move route work to later updates
  and change paths. Not measured; it needs the owner's approval.

## Commands

```sh
make frontier-factions
python3 tools/frontier_dense_bench.py frame RUNNER_PROFILE BENCH --build DIR --output OUT
python3 tools/frontier_dense_bench.py frame-compare BASE_OUT BRANCH_OUT
python3 tools/frontier_dense_bench.py run RUNNER mass-move --cartridge {rovers,bulwark} --build DIR --output OUT
python3 tools/frontier_dense_bench.py compare BASE_OUT BRANCH_OUT
python3 tools/frontier_late_census.py run RUNNER --cartridge foundry --digest-every 60 --build DIR --output OUT
python3 tools/frontier_late_census.py compare BASE_OUT BRANCH_OUT --require-digest
python3 tools/frontier_late_census.py profile RUNNER_PROFILE REPORT.json --build DIR --output OUT
```
