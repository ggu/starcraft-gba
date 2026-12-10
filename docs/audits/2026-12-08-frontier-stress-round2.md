# Frontier stress benchmarks and a second pass on the update path

This note follows
[the update hot-path note](2026-12-08-frontier-update-hot-path.md).
It adds two stress benchmarks: a full melee and a mass move. Then it
cuts more of the cost of `game_update()` without changing any game
state. Drawing, audio, fog, visibility, route floods and path-grid
rebuilds are unchanged.

## New benchmarks

Both run on the original Frontier cartridges, start from the title
screen with ordinary buttons and need no ROM or imported data. They
are appended to `tests/frontier_dense_benchmarks.json`.

| Benchmark | Tape and window (input updates) | Load |
| --- | --- | --- |
| `full-melee` | `stone-gardens-bulwark-full-melee.json`, 24,380–24,580 | The human army (44 units) attack-moves into three allied CPU armies. Live units fall from 90 to 66 (mean 78.5); mean 46 movers. |
| `mass-move` | `transit-yard-foundry-mass-move.json`, 42,850–43,450 | All 45 human fighters are ordered across Transit Yard through the 64-pixel top gap. 87–88 units alive; mean 46 movers. |

`full-melee` extends the near-capacity Stone Gardens tape (map 1,
three CPUs on one team). It taps R to select the army, opens the
command menu with B, picks ATTACK and targets the CPU base at
(172, 272). The window covers the first 200 updates of the fight, while
all four armies are engaged and all three CPUs still plan. Later the
fight thins out quickly. `mass-move` extends the Transit Yard
dense-team tape. It selects the human fighters with R and gives one
plain move order to (700, 120). The order is issued at update 42,854.
The slowest update of the window is the one that plans all 45 routes.

The 96 unit slots cannot all be alive in one battle. Each army keeps
workers at home, and the CPUs replace their losses. These two windows
are the closest the tapes reach, with 88–90 units alive at the start.

```sh
make frontier-factions
python3 tools/frontier_dense_bench.py run RUNNER full-melee --profile --output DIR
python3 tools/frontier_dense_bench.py run RUNNER mass-move --profile --output DIR
```

## Baselines

Base is `0016748`, the head of `claude/perf-update-hot-path`. Foundry
cartridge, cycles per `game_update()`:

| Benchmark | Updates | Live (first, last, mean) | Mean movers | Mean | p95 | Slowest 5% mean | Max |
| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: |
| `full-melee` | 201 | 90, 66, 78.5 | 46.3 | 183,315 | 232,126 | 245,387 | 265,731 |
| `mass-move` | 601 | 88, 87, 88.0 | 45.8 | 130,930 | 148,253 | 179,948 | 403,163 |

In VBlanks of 280,896 cycles, `full-melee` uses 0.65 per update on
average, 0.83 at p95 and 0.95 at most. `mass-move` uses 0.47 on
average, 0.53 at p95, and 1.44 for the route-planning update.

No update in any of the five windows takes more than two VBlanks
(561,792 cycles). The main loop keeps its two-VBlank pace throughout:
the longest loop period is 561,394 cycles. The closest call is in
base `full-melee`: at update 24,417, the update (224,405) plus drawing
(331,478) reach 555,883 cycles, 1.98 VBlanks. `mass-move` reaches 1.93
VBlanks at the order update (403,163 + 139,293). Base `combat-effects`
reaches 1.89.

In base `full-melee`, `nearest_enemy_typed()` took 62,100 cycles per
update. That is a third of the update. The next costs are
`move_toward()` (18,100), the steering masks (16,000), the actor loop
(15,900) and fog (12,900, not changed here).

## Changes

One idea per commit, in order. Foundry, mean / p95. Each build was
measured after its commit and the ones before it.

| Commit | Change | `combat-effects` | `full-melee` |
| --- | --- | --- | --- |
| base | | 159,360 / 181,430 | 183,315 / 232,126 |
| `1531d71` | Run the Frontier collision bucket move from ROM. Since the previous round, a mover that stays in its cell no longer calls it, so calls are rare. Frees 272 bytes of IWRAM. | | |
| `907d928` | Combat hold, described below. | 159,775 / 181,137 | 161,661 / 206,576 |
| `7c53701` | Skip `is_traversable()` for a step that stays inside the mover's 16-pixel cell, which was already traversable. The call is kept whenever the path grid is invalid, because then it rebuilds the grid. | 158,833 / 180,172 | |
| `e3fe347` | Write a dead marker (`0x80008000`) to a unit's mirror entry when the actor loop kills it. Target and steering scans no longer read the `alive` flag of linked units from EWRAM. | 157,433 / 178,924 | 156,070 / 201,666 |
| `8b55fd1` | Test the target's x range in the high half of the mirror word, with no mask. | 155,793 / 177,248 | 155,503 / 201,216 |
| `aa709c1` | Call a ROM function for the held unit's weapon range, after every other test has passed. Frees 184 bytes of IWRAM for the next commit. | | |
| `ff4e663` | On a target-rectangle cache miss, read the four words of each column and row together. | 155,839 / 176,753 | 154,029 / 195,950 |

`1531d71` was measured together with `907d928`, and `aa709c1` together
with `ff4e663`. `7c53701` was also measured on `mass-move`: 130,930 /
148,253 became 130,334 / 147,769.

### Combat hold

While a unit's weapon is cooling down (`cd > 0`), `tick_combat_from()`
does nothing if the target is within weapon range. It does not fire or
move, and it changes no state. If any enemy that the query would accept
is within weapon range, the nearest one is too. The hold tests one
candidate: the unit's last target, which `tick_combat_from()` records
in a 96-byte EWRAM array. It applies the query's own acceptance test to
that slot:

* the hostility, column and row words of the same rectangle;
* the mirror's range tests;
* the alive flag;
* the player's fog;
* the strict radius bound.

It then checks that the target is within weapon range. If every test
passes, the unit skips its scan and the empty combat tick.

The hold also looks up the rectangle the query would have used. Both
rectangle caches then hold the same words as before, so a later query
for the same key still hits. The remembered slot is only a hint: any
value yields the same state. The four Frontier host tests build with
`SC_FRONTIER_ACTOR_XY_VERIFY`. In those builds every hold also runs the
full query and traps unless its answer is within weapon range.

In `full-melee` the hold alone cut query cycles from 62,100 to about
46,000 per update. In
`combat-effects` it rarely applies: about three holds per update. Most
fighters there are moving or out of range.

### The dead marker

The bucket refresh at the start of `update_orders()` rewrites the
mirror entry of every linked unit. Within the actor loop, Frontier
kills units only in `hit_target_impl_ex()`. That function now writes
the marker after it clears `alive`. Every other place that clears a
unit's `alive` flag is in an SC64 adapter or in an SC64-only block of
`game.c` (`spawn_unit()`'s scarab probe and the Scourge suicide). The
SC64 profiles keep the old `alive` loads. Buildings keep their `alive` test. In verify
builds, the steering and target loops trap if a dead unit passes the
range tests.

## Results

Foundry cartridge, base `0016748` against final `ff4e663`:

| Benchmark | Build | Mean | p95 | Slowest 5% mean | Max |
| --- | --- | ---: | ---: | ---: | ---: |
| `full-melee` | base | 183,315 | 232,126 | 245,387 | 265,731 |
| `full-melee` | final | 154,029 | 195,950 | 210,478 | 236,365 |
| | change | −16.0% | −15.6% | −14.2% | −11.1% |
| `combat-effects` | base | 159,360 | 181,430 | 197,149 | 246,729 |
| `combat-effects` | final | 155,839 | 176,753 | 192,499 | 239,582 |
| | change | −2.2% | −2.6% | −2.4% | −2.9% |
| `mass-move` | base | 130,930 | 148,253 | 179,948 | 403,163 |
| `mass-move` | final | 127,064 | 144,283 | 176,219 | 399,316 |
| | change | −3.0% | −2.7% | −2.1% | −1.0% |
| `crowded-routes` | base | 114,890 | 145,275 | 153,016 | 178,690 |
| `crowded-routes` | final | 114,507 | 142,436 | 150,769 | 178,667 |
| | change | −0.3% | −2.0% | −1.5% | 0.0% |
| `worker-economy` | base | 53,616 | 64,482 | 72,526 | 109,228 |
| `worker-economy` | final | 52,827 | 63,310 | 71,558 | 108,231 |
| | change | −1.5% | −1.8% | −1.3% | −0.9% |

The target was a further 30% off p95 on `combat-effects` and
`full-melee`. The exact changes reach 2.6% and 15.6%.

The worst frame of `full-melee`, update plus drawing, falls from 1.98 to
1.83 VBlanks. In `combat-effects` it falls from 1.89 to 1.86, and in
`mass-move` from 1.93 to 1.92. No update or loop period in any window
exceeds two VBlanks, before or after.

Cycles per update in `full-melee` for the target query:
`nearest_enemy_typed()` 22,400, the rectangle lookup 13,500, the hold
3,800 and its range call 1,200. That is 40,900 in all, down from
62,100. In `combat-effects` the rectangle lookup takes 10,500. Its
caches are in EWRAM, and a lookup averages about 160 cycles. The column-major gather saves 2,400 cycles in `full-melee`
but only 110 in `combat-effects`.

Other cartridges:

| Cartridge, benchmark | Build | Mean | p95 | Slowest 5% mean | Max |
| --- | --- | ---: | ---: | ---: | ---: |
| Bulwark, `combat-effects` | base | 159,360 | 181,430 | 197,148 | 246,725 |
| Bulwark, `combat-effects` | final | 155,839 | 176,753 | 192,499 | 239,582 |
| Rovers, `crowded-routes` | base | 114,890 | 145,275 | 153,016 | 178,690 |
| Rovers, `crowded-routes` | final | 114,507 | 142,436 | 150,769 | 178,667 |

Both keep identical state at every update against their own base, and
their timings match Foundry within a few cycles.

## Memory

Foundry build, bytes. Rovers and Bulwark change by the same amounts.

| Build | ROM text | IWRAM used | Before IWRAM guard | EWRAM `.data` + `.bss` |
| --- | ---: | ---: | ---: | ---: |
| base | 110,920 | 20,216 | 776 | 72 + 83,740 |
| final | 111,360 | 20,952 | 40 | 72 + 83,836 |
| change | +440 | +736 | −736 | +96 |

* The 96 EWRAM bytes are the hold's remembered targets.
* The hold check takes 524 bytes of IWRAM.
* The column-major gather adds 208 bytes to `frontier_target_rect()`,
  which now has its own IWRAM copy and is not inlined. That accounts
  for the rest of the IWRAM growth.
* Moving the bucket move and the range lookup to ROM frees 272 and 184
  bytes.

The IWRAM guard, linker limits and stack reserve check are unchanged.
The linker still enforces the 11 KiB stack reserve, and 11,304 bytes
remain above IWRAM code. The lowest System stack pointer in the windows
is 776 to 856 bytes below the stack top, as in the base. The IRQ stack
reaches 24 bytes.

## State equality

`frontier_dense_bench.py compare` reports identical hashes for every
shared object at every update, and identical exported SRAM, for these
pairs:

* Foundry: all five benchmarks, base against final. The intermediate
  builds were also checked on the windows they were measured on.
* Bulwark: `combat-effects`.
* Rovers: `crowded-routes`.

The only object in one build alone is the new `frontier_hold_target`.
Both rectangle caches compare equal.

All 21 win tapes in `tests/frontier_win_inputs.json`, replayed on the
final Foundry cartridge with `tools/frontier_win_replay.py`, still win
on their recorded game tick and end on their recorded input update.

The default ROM is byte-identical to the base
(`7c42083849798162a6881a747a65e912a5befae7dc42e37b57159dbcceb680cc`).

`./dev parity` printed `parity: REPORT 3, SKIP 1` (fixture set
`e3b0c44298fc1c14`, no golden files) both at the base and at the final
commit. The private N64 fixtures are absent on this machine.

These are mGBA results. Physical GBA timing is unmeasured.

## Proposals that change rules (not shipped)

Each changes state from the first battle on, so the windows diverge.
The numbers below are the same windows on a different game, not a
like-for-like comparison.

* **P1: idle units look for targets every other update.** Idle and
  holding units would scan for an enemy on alternate updates, by slot
  parity. `combat-effects`: 142,440 / 163,040 (mean / p95), with 89.2
  live units against 92.0 in the base. Query cycles fell by 21% at about
  the same unit count. `full-melee`: 95,765 / 128,793, but with a mean of
  only 53 live units, so this result is not comparable.
* **P2: keep firing at a remembered target while it stays in range.**
  A unit would skip the nearest-enemy search while its last target
  stays in weapon range, even after its weapon is ready. It would stop
  switching to a closer enemy. `combat-effects`: 122,804 / 140,164, but
  the battle runs differently (68.7 mean live units).
  `full-melee`: 75,870 / 95,877 with 42 live.

Either change needs the owner's approval as a rule change. P2 changes
targeting behaviour that players can see.

## Not shipped (exact, but not done here)

* **Collision bucket refresh.** The refresh at the start of
  `update_orders()` costs about 6,500 cycles per update in
  `combat-effects`. Most buckets do not change between updates.
  Revalidating only buckets with movers or deaths would be exact, but
  it needs an audit of every writer of unit coordinates and of the
  bucket links.
* **Building membership loop.** The target-grid membership comparison
  for buildings costs about 2,800 cycles. Buildings change only when
  they are placed or destroyed, so a dirty flag at those writers would
  remove most of it. Not measured.
* **Rectangle caches in IWRAM.** The caches (768 + 3,072 bytes) live
  in EWRAM, and that sets the cost of a lookup. The faction builds
  have 40 bytes of IWRAM left, so this needs room elsewhere first.
* **Steering mask table in IWRAM** (480 bytes). For the same reason,
  there is no room.
* **Finer cache invalidation.** Every update starts a new rectangle
  cache generation. Invalidating only the rectangles whose columns or
  rows changed would raise the hit rate. It would also change the
  cache objects that the state digest covers.
