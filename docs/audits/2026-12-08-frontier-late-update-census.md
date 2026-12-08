# Frontier late-update census

This note counts every late update in every in-tree Frontier tape, finds
what causes the most expensive updates, and removes the largest causes
that belong to routing, sight and the CPU planner. All figures come from
the headless mGBA runner. They say nothing about physical GBA hardware.

## What is measured

`tools/frontier_late_census.py run` replays each tape end to end from the
title screen with ordinary buttons: the 21 win cases in
`tests/frontier_win_inputs.json` and the three battle tapes in
`tests/frontier_battle_inputs/`, on the Foundry, Rovers and Bulwark
cartridges. After every input update it records:

* **Cycles**: the cartridge's own `demo_update_cycles`, which times
  `game_update()` with interrupts and without audio or drawing.
* **Loop cycles**: `demo_last_cycles`, the whole main loop.
* **VBlanks to present**: the change in `last_flip_epoch` since the
  previous update. The loop presents at most every second VBlank, so 2
  is on time and 3 or more is late.
* The game tick, the screen and the number of live units.

With `--digest-every N` it also stores, every N updates and after the
last, a 4-byte hash of each named RAM data object, using the object list
and hash of `tools/frontier_dense_bench.py`. At the end it exports SRAM
and checks the recorded result: each win case must reach the result
screen, won, on its recorded tick; each battle tape must still be in
play on its recorded tick.

```sh
make frontier-factions
python3 tools/frontier_late_census.py run RUNNER --output DIR [--cartridge C ...] [--digest-every N]
python3 tools/frontier_late_census.py report DIR --top 20 --json REPORT.json
python3 tools/frontier_late_census.py profile PROFILE_RUNNER REPORT.json --output PDIR --top 20
python3 tools/frontier_late_census.py compare BEFORE_DIR AFTER_DIR --require-digest --scratch OBJECT ...
```

`RUNNER` is the physical-button runner built from
`tools/sc64_headless_replay.c`; `PROFILE_RUNNER` is the same runner
built with `-DSC64_HEADLESS_PROFILE`. `profile` replays the tapes of the
most expensive updates once more and credits the cycles of each spike
update to ELF functions (self time). `compare` checks two runs update by
update: the tick, screen and live-unit sequences, the result, the
exported SRAM and each object's hash. Objects that exist in only one
build are listed, and named scratch objects may differ.

## Census, base `9872372` and this branch

The base is `claude/dense-battle-benchmarks` at `9872372`. The branch
was measured at `f99c4a7`. Later commits change only this note. All 72 runs
(24 tapes on three cartridges) reach their recorded result in both
builds. Each tape chooses its factions in match setup, so the three
cartridges replay the same game: every tape gives the same cycles,
ticks and results on Foundry, Rovers and Bulwark. The tables show
Foundry.

**No update presents late.** In both builds every one of the 1,346,451
play updates presents after exactly two VBlanks; none takes three or
more. Most loops end inside the two-VBlank budget of 561,792 cycles: the
main loop waits for the second VBlank, so a heavier update shortens the
wait instead of delaying the frame. A few battle loops report more than
the budget, up to 607,183 cycles before and 581,955 after, yet the page
flip still comes two VBlanks after the previous one.

`game_update` cycles per tape, play-screen updates only:

| Tape | Play updates | Mean before | Mean after | Max before | Max after | Max change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `stone-gardens-bulwark-mixed-three-cpu-team` | 21,626 | 101,602 | 98,926 | 395,823 | 276,727 | -30.1% |
| `transit-yard-foundry-dense-team-window` | 42,678 | 127,289 | 123,481 | 327,522 | 270,266 | -17.5% |
| `stone-gardens-rovers-mixed-three-cpu-team` | 24,037 | 93,078 | 90,758 | 321,342 | 225,433 | -29.8% |
| `stone-gardens-bulwark-three-foundry-ffa` | 25,192 | 127,190 | 123,892 | 317,364 | 287,148 | -9.5% |
| `transit-yard-three-cpus` | 14,899 | 67,721 | 66,036 | 314,559 | 221,406 | -29.6% |
| `stone-gardens-bulwark-repeat-foundry-cpu-team` | 20,586 | 98,567 | 95,984 | 282,705 | 219,467 | -22.4% |
| `stone-gardens-bulwark-near-capacity` | 24,304 | 122,238 | 119,030 | 276,278 | 256,508 | -7.2% |
| `stone-gardens-mixed-three-cpu-team` | 23,560 | 97,171 | 94,460 | 268,695 | 215,817 | -19.7% |
| `stone-gardens-cpu-team` | 13,139 | 65,553 | 63,997 | 231,646 | 153,029 | -33.9% |
| `transit-yard-bulwark-mixed-three-cpu-team` | 31,239 | 85,678 | 83,414 | 226,711 | 204,050 | -10.0% |
| `transit-yard-rovers-mixed-three-cpu-team` | 26,493 | 82,790 | 80,806 | 216,727 | 193,336 | -10.8% |
| `transit-yard-mixed-three-cpu-team` | 28,109 | 89,660 | 87,405 | 208,878 | 205,507 | -1.6% |
| `transit-yard-two-cpus` | 11,218 | 66,860 | 65,166 | 195,953 | 192,730 | -1.6% |
| `transit-yard-three-cpu-team` | 22,531 | 80,200 | 77,869 | 189,639 | 186,230 | -1.8% |
| `stone-gardens-three-cpus` | 14,048 | 68,177 | 66,634 | 182,976 | 145,085 | -20.7% |
| `stone-gardens-three-cpu-team` | 15,726 | 78,657 | 76,807 | 169,096 | 157,362 | -6.9% |
| `transit-yard-cpu-team` | 14,814 | 64,150 | 62,666 | 159,889 | 157,438 | -1.5% |
| `stone-gardens-two-cpus` | 16,155 | 61,270 | 59,825 | 153,791 | 110,631 | -28.1% |
| `stone-gardens-bulwark` | 7,823 | 49,103 | 47,671 | 130,987 | 93,792 | -28.4% |
| `stone-gardens-rovers` | 8,048 | 45,128 | 43,765 | 127,368 | 96,179 | -24.5% |
| `transit-yard-foundry` | 12,390 | 43,978 | 42,836 | 121,255 | 119,671 | -1.3% |
| `stone-gardens-foundry` | 13,711 | 45,568 | 44,292 | 114,851 | 91,065 | -20.7% |
| `transit-yard-rovers` | 8,012 | 45,333 | 44,060 | 97,795 | 96,495 | -1.3% |
| `transit-yard-bulwark` | 8,458 | 49,402 | 48,027 | 97,755 | 104,349 | +6.7% |

Over all 448,796 Foundry play updates the mean falls from 86,923 to
84,629 cycles (−2.6%). Updates above 200,000 cycles fall from 1,552 to
1,050; above 229,000 from 121 to 60; above 250,000 from 31 to 8; above
280,000 from 11 to 1.

The worst tape is `stone-gardens-bulwark-mixed-three-cpu-team`. Its
largest update falls from 395,823 to 276,727 cycles (−30.1%), which
meets the 30% target. The largest update in any tape falls from 395,823
to 287,148 (−27.5%). That update is a CPU planning pulse in the
free-for-all battle, and most of its remaining cost lies in areas this
branch leaves to other owners (below).

One tape is slower at its maximum: `transit-yard-bulwark` rises from
97,755 to 104,349. See "Known cost" below.

## The 20 most expensive updates

Self cycles of each spike update, grouped by area. Drawing and audio
are left out. *Starred* areas belong to other owners. The profile runs
the same input update in both builds, so each row's game state is the
same before and after.

Columns: **route** is point routing and walk-grid builds. **cpu** is
the skirmish planner pulse. **sight** is visibility and exploration.
**ui** is cursor hints and selection. **target\*** is target lookup.
**steer\*** is steering, movement and collision buckets. **other** is
the remaining game code, mostly `game_update` and `update_orders`.

Base:

| # | Tape | Update | Tick | Cycles | Live | route | cpu | sight | ui | target* | steer* | other |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | `stone-gardens-bulwark-mixed-three-cpu-team` | 13,639 | 13,212 | 395,823 | 62 | 250k | 0k | 25k | 15k | 23k | 48k | 53k |
| 2 | `transit-yard-foundry-dense-team-window` | 23,701 | 23,045 | 327,522 | 71 | 148k | 0k | 29k | 16k | 37k | 56k | 54k |
| 3 | `stone-gardens-rovers-mixed-three-cpu-team` | 12,231 | 11,879 | 321,342 | 54 | 185k | 0k | 21k | 14k | 23k | 42k | 50k |
| 4 | `stone-gardens-bulwark-three-foundry-ffa` | 20,079 | 19,620 | 317,364 | 85 | 23k | 54k | 31k | 16k | 62k | 84k | 62k |
| 5 | `transit-yard-three-cpus` | 9,403 | 9,266 | 314,559 | 18 | 251k | 3k | 15k | 13k | 11k | 10k | 26k |
| 6 | `stone-gardens-bulwark-three-foundry-ffa` | 20,071 | 19,612 | 296,416 | 82 | 86k | 0k | 31k | 16k | 36k | 84k | 65k |
| 7 | `stone-gardens-bulwark-three-foundry-ffa` | 24,850 | 24,301 | 284,937 | 92 | 0k | 0k | 34k | 41k | 84k | 74k | 74k |
| 8 | `transit-yard-three-cpus` | 9,418 | 9,281 | 284,696 | 18 | 219k | 3k | 15k | 13k | 10k | 10k | 30k |
| 9 | `stone-gardens-bulwark-repeat-foundry-cpu-team` | 14,944 | 14,536 | 282,705 | 64 | 139k | 0k | 25k | 14k | 25k | 44k | 53k |
| 10 | `stone-gardens-bulwark-three-foundry-ffa` | 24,729 | 24,180 | 280,377 | 94 | 0k | 40k | 34k | 9k | 85k | 66k | 68k |
| 11 | `stone-gardens-bulwark-three-foundry-ffa` | 24,669 | 24,120 | 280,155 | 96 | 0k | 39k | 34k | 9k | 81k | 67k | 72k |
| 12 | `transit-yard-foundry-dense-team-window` | 25,574 | 24,888 | 276,360 | 73 | 99k | 0k | 31k | 16k | 30k | 63k | 52k |
| 13 | `stone-gardens-bulwark-near-capacity` | 20,424 | 19,882 | 276,278 | 77 | 94k | 0k | 32k | 16k | 30k | 68k | 51k |
| 14 | `stone-gardens-bulwark-mixed-three-cpu-team` | 13,407 | 12,994 | 271,168 | 63 | 108k | 0k | 25k | 15k | 28k | 60k | 45k |
| 15 | `transit-yard-three-cpus` | 6,304 | 6,201 | 270,759 | 38 | 180k | 1k | 15k | 13k | 15k | 23k | 40k |
| 16 | `stone-gardens-mixed-three-cpu-team` | 11,490 | 11,256 | 268,695 | 59 | 126k | 0k | 22k | 14k | 26k | 46k | 50k |
| 17 | `transit-yard-foundry-dense-team-window` | 25,246 | 24,566 | 264,542 | 76 | 83k | 0k | 31k | 16k | 32k | 66k | 49k |
| 18 | `stone-gardens-bulwark-near-capacity` | 21,182 | 20,625 | 263,592 | 81 | 67k | 0k | 33k | 16k | 31k | 76k | 65k |
| 19 | `stone-gardens-bulwark-repeat-foundry-cpu-team` | 18,918 | 18,474 | 262,657 | 32 | 161k | 6k | 21k | 14k | 15k | 26k | 37k |
| 20 | `stone-gardens-bulwark-near-capacity` | 19,234 | 18,720 | 262,399 | 75 | 3k | 56k | 29k | 16k | 57k | 60k | 53k |

This branch:

| # | Tape | Update | Tick | Cycles | Live | route | cpu | sight | ui | target* | steer* | other |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | `stone-gardens-bulwark-three-foundry-ffa` | 20,079 | 19,620 | 287,148 | 85 | 6k | 43k | 26k | 16k | 62k | 84k | 62k |
| 2 | `stone-gardens-bulwark-three-foundry-ffa` | 24,850 | 24,301 | 279,568 | 92 | 0k | 0k | 28k | 41k | 84k | 74k | 74k |
| 3 | `stone-gardens-bulwark-mixed-three-cpu-team` | 13,639 | 13,212 | 276,727 | 62 | 140k | 0k | 21k | 15k | 23k | 48k | 49k |
| 4 | `stone-gardens-bulwark-three-foundry-ffa` | 24,669 | 24,120 | 273,609 | 96 | 0k | 38k | 28k | 9k | 81k | 67k | 73k |
| 5 | `transit-yard-foundry-dense-team-window` | 23,701 | 23,045 | 270,266 | 71 | 99k | 0k | 24k | 16k | 37k | 56k | 52k |
| 6 | `stone-gardens-bulwark-three-foundry-ffa` | 24,729 | 24,180 | 269,497 | 94 | 0k | 35k | 28k | 9k | 85k | 66k | 68k |
| 7 | `stone-gardens-bulwark-near-capacity` | 23,976 | 23,400 | 256,508 | 94 | 2k | 40k | 26k | 20k | 73k | 58k | 63k |
| 8 | `stone-gardens-bulwark-near-capacity` | 24,336 | 23,760 | 252,449 | 93 | 0k | 43k | 25k | 19k | 74k | 41k | 104k |
| 9 | `stone-gardens-bulwark-three-foundry-ffa` | 23,756 | 23,220 | 248,736 | 92 | 1k | 34k | 28k | 20k | 58k | 68k | 62k |
| 10 | `stone-gardens-bulwark-three-foundry-ffa` | 24,972 | 24,419 | 247,301 | 91 | 0k | 2k | 28k | 19k | 86k | 79k | 66k |
| 11 | `stone-gardens-bulwark-near-capacity` | 19,234 | 18,720 | 246,958 | 75 | 3k | 45k | 24k | 16k | 57k | 60k | 53k |
| 12 | `stone-gardens-bulwark-three-foundry-ffa` | 24,489 | 23,940 | 246,947 | 93 | 0k | 34k | 28k | 19k | 61k | 66k | 76k |
| 13 | `stone-gardens-bulwark-near-capacity` | 24,303 | 23,727 | 245,977 | 94 | 0k | 0k | 26k | 45k | 76k | 45k | 105k |
| 14 | `stone-gardens-bulwark-three-foundry-ffa` | 24,728 | 24,179 | 244,938 | 94 | 0k | 0k | 28k | 43k | 58k | 66k | 72k |
| 15 | `stone-gardens-bulwark-three-foundry-ffa` | 24,528 | 23,979 | 244,839 | 93 | 0k | 0k | 28k | 41k | 60k | 66k | 80k |
| 16 | `stone-gardens-bulwark-three-foundry-ffa` | 20,139 | 19,680 | 243,766 | 83 | 3k | 32k | 26k | 18k | 61k | 69k | 59k |
| 17 | `stone-gardens-bulwark-near-capacity` | 23,796 | 23,220 | 243,604 | 94 | 0k | 40k | 26k | 17k | 65k | 55k | 61k |
| 18 | `stone-gardens-bulwark-three-foundry-ffa` | 24,609 | 24,060 | 242,748 | 94 | 0k | 31k | 28k | 16k | 60k | 66k | 89k |
| 19 | `stone-gardens-bulwark-three-foundry-ffa` | 24,788 | 24,239 | 242,137 | 94 | 0k | 0k | 28k | 43k | 57k | 65k | 75k |
| 20 | `stone-gardens-bulwark-three-foundry-ffa` | 25,024 | 24,471 | 241,523 | 90 | 0k | 0k | 28k | 42k | 56k | 67k | 67k |

### Causes in the base build

* **Route floods after a group order (13 of the top 20).** One order
  gives up to 20 units new goals in the same update. Each query that
  missed the route cache ran a span or detour step. Those steps read
  each walk-grid row as a 64-bit mask through
  `frontier_route_open_row()`, a long call from the IWRAM route search
  into ROM. After every grid change it also repacked the row from 64
  bytes. That call alone cost 46,000–97,000 cycles in the largest
  floods. Detour layers were cleared and swept in EWRAM. Queries
  shorter than eight steps went to the scalar BFS, at roughly 120
  cycles per visited cell. The 395,823-cycle update ran 16 queries
  with 10 detours and packed 39 rows. In `transit-yard-three-cpus`,
  three queries with 18 live units, one of them a long detour, cost
  251,000 cycles.
* **CPU planning pulses** (every 60 ticks, 4 of the top 20). `skirmish_update()` rescanned all 96 unit slots
  for each owner's supply and for a free slot, and all 64 structures
  for queued supply and capacity, once per accepted training intent.
* **Sight** costs 21,000–34,000 cycles in every update of a large
  battle, so it raises every spike by the same amount.
* **Cursor hints** (`selection_target()`, `selected_count()`,
  `ui_hostile_at()`) cost 9,000–41,000 cycles in the base top 20, most on updates with
  input.
* **Target lookup and steering**\* together cost 65,000–160,000
  cycles in each spike with 50 or more live units. They are the largest remaining
  costs once routing is fixed.

## Changes

Each commit holds one idea:

1. `Add a whole-tape late-update census for the Frontier cartridges`:
   the tool described above.
2. `Share one IWRAM copy of the Frontier route row closure`:
   `frontier_route_fill_row()` was inlined at every span and detour
   call site in `path_next_tile()`. It is now one out-of-line IWRAM
   function. Over the branch, `path_next_tile` shrinks from 7,864 to
   2,384 bytes. The detour step (2,676 bytes) and the closure (528)
   become separate IWRAM functions. Net IWRAM code: −2,248 bytes.
3. `Keep Frontier route rows in step with the walk grid`: the two
   Frontier grid writers maintain the 64-bit rows themselves. The full
   build seeds them from the map's obstacle rectangles, and the
   building stamp clears the same cells it clears in the byte grid. A
   row lookup is now an inline load. Grid changes no longer discard
   the rows.
4. `Accumulate Frontier sight in a stack buffer`: the per-update
   visibility union lives in a zeroed local array on the IWRAM stack
   instead of a 512-byte EWRAM array. Visibility is published exactly
   as before. Sight costs 25,700–28,100 cycles instead of
   31,100–34,000 in the free-for-all spikes (−17%).
5. `Reuse per-owner supply and the free unit slot within a CPU pulse`:
   no unit spawns, dies or changes type during a pulse, and a
   structure placed by the pulse starts under construction with an
   empty queue. The per-owner pass that already lists units also sums
   their supply and finds the first free slot. Capacity and queued
   supply are computed once per owner, and queued supply advances
   exactly when a unit is queued. The self time of `skirmish_update()`
   falls from 51,423 to 39,652 cycles in the largest pulse.
6. `Keep the Frontier detour layers on the stack`: the three 64-row
   detour layers move from a 1,536-byte EWRAM array to the IWRAM
   stack.
7. `Certify short Frontier detours before the scalar search`: every
   scalar BFS fallback in the in-tree tapes was a query under eight
   steps, which the detour step declined. Its short tier gives the
   same first step. Only queries within two steps now stay on the
   scalar search, because there the start can be a terminal of a
   blocked goal. A new differential test compares every goal within
   nine steps on dense random grids with the forward BFS. Lowering the
   bound to one step makes it fail.

Route cost in the two largest route spikes falls from 250,000 to
140,000 and from 148,000 to 99,000 cycles. The other two base route
spikes, in `stone-gardens-rovers-mixed-three-cpu-team` and
`transit-yard-three-cpus`, fall from 321,342 to 225,433 and from 314,559
to 221,406 cycles overall, and leave the top 20.

## Known cost

A full walk-grid rebuild now also builds the 64 route rows. This adds
about 6,500–9,000 cycles to `build_path_grid()` and 2,000–3,000 to the
building stamp. Rebuilds happen at match start and whenever the walk grid
is rebuilt in full: 290 of 448,796 Foundry updates are 3,000–9,000 cycles slower.
The slowest of them takes 235,727 cycles, below the new maximum. This
causes the `transit-yard-bulwark` rise; its total over the tape still
falls by 11.6 million cycles. See the first proposal below.

## State equality

* **Per update, per object.** `compare` checks base and branch over
  all 72 runs. It covers every update of the 24 Foundry tapes and every
  16th update on Rovers and Bulwark: 505,891 records with a hash for
  each named RAM object. The game tick, screen and live-unit count
  match on every update of every run. The exported SRAM and the
  result match in every run, and every win tape reaches its recorded
  win tick.
* Objects that differ are scratch only:
  * `frontier_route_rows` is now always current. The base filled it
    lazily.
  * `bfs_generation`, `bfs_queue` and `bfs_seen` belong to the scalar
    search, which now runs less often. Each search starts a new
    generation and writes its queue before reading it.
* Removed objects: `frontier_detour_rows`, `frontier_route_rows_valid`
  and `frontier_visible_next`. Added objects: the pointers
  `frontier_ai_pulse` and `frontier_visible_union`, which are null
  between updates.
* **Gameplay hash on the host.** A host replay hashes the gameplay
  state after every update: units, buildings, minerals, CPU state, the
  RNG, resources, explored and visible tiles, the walk grid, effects,
  the cursor, camera and UI state. It matches the base on all 24
  tapes, with each tape encoded for each of the three cartridges. A one-pixel change to sight makes
  this check fail.
* No work moves between updates.

## Memory

| Faction build | ROM text | IWRAM code | Before IWRAM guard | EWRAM `.data` + `.bss` |
| --- | ---: | ---: | ---: | ---: |
| base, Foundry | 109,692 | 20,936 | 56 | 72 + 80,668 |
| branch, Foundry | 110,108 | 18,688 | 2,304 | 72 + 78,620 |
| change | +416 | −2,248 | +2,248 | −2,048 |

Rovers and Bulwark text grows by 408 and 416 bytes. The other columns
change exactly as for Foundry. IWRAM gains no data. The linker guards and
the stack tops are unchanged. The stack carries the 1,536-byte
detour layers and the 512-byte sight union when those run. The lowest
stack pointer in the 20 spike windows moves from 784 to 2,124 bytes
below the System stack top. Because IWRAM code shrank, the space
between the end of IWRAM code and that top grows from 11,320 to 13,568
bytes. The default build and the prepared
Terran build are byte-identical to the base.

## Proposals not shipped

* **Precomputed obstacle rows.** A 512-byte ROM table of each map's
  obstacle rows would replace the per-rectangle row clearing in full
  grid rebuilds. It would remove the known cost above, for 1 KiB of
  ROM.
* **One cursor-hint scan per update.** `selection_target()` can run
  several times in an update with input (hint, interact, smart move),
  at up to about 23,000 cycles each in a 92-unit battle. Reusing the
  result needs proof that no unit, cursor or selection change happens
  between the calls in that update. It was not measured.
* **Bit-parallel scalar search.** The remaining scalar queries (within
  two steps, or past the detour bound) could use the same row masks.
  They are now rare in the tapes, so the gain is small.

## Spikes in other owners' areas

Of the 20 largest updates on this branch, 18 are not route floods. In
those 18, target lookup (`frontier_target_grid_find`,
`frontier_target_grid_rebuild`) costs 56,000–86,000 cycles. Steering
and movement (`frontier_steer_mask`, `frontier_steer_pick`,
`move_toward`, collision buckets) cost 41,000–84,000. Together they make
up 46–67% of each update's `game_update` cycles, so they decide whether
the free-for-all maximum can fall below 229,000. In the two route
floods they make up 26% and 35%. Drawing takes about 225,000–275,000
cycles of each loop in these updates. This branch does not change it.

## Checks

* `python3 tools/check_source_tree.py`, `./dev build`, `./dev test`,
  `make frontier-factions` and every Frontier host test pass. Each
  commit builds and passes the route, visibility and skirmish host
  tests on its own.
* `./dev sc64 build --profile terran` and
  `./dev sc64 test --profile terran` pass with a private copy of the
  prepared inputs. The Terran ROM is byte-identical to the base build.
* `./dev parity` prints `parity: REPORT 3, SKIP 1` before and after,
  fixture set `e3b0c44298fc1c14`. No golden files are present on this
  machine, so no scenario ran.
