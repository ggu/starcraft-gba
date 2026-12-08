# Frontier update hot path: position mirror, IWRAM placement, steering and target queries

This note follows
[the dense-battle benchmarks](2026-12-07-frontier-dense-benchmarks.md).
It cuts the cost of `game_update()` in the three Frontier benchmarks.
Every update of every window keeps the same game state.
Drawing, audio, fog, visibility and route searches are unchanged.

## Method

The benchmarks, cycle counts, profile, stack high-water and state
hashes are the ones the earlier note describes. The base is the
candidate from that note (`9872372`). Each run uses a local runner
built from `tools/sc64_headless_replay.c` with
`-DSC64_HEADLESS_PROFILE`:

```sh
make frontier-factions
python3 tools/frontier_dense_bench.py run RUNNER BENCH --profile --build DIR --output OUT
python3 tools/frontier_dense_bench.py compare BASE_OUT OUT
python3 tools/frontier_dense_bench.py memory build/frontier-foundry.elf
```

## Where the base spent its update cycles

Self cycles per update in `combat-effects`, Foundry, base build:

| Work | Functions | Cycles per update |
| --- | --- | ---: |
| Steering | `move_toward`, `frontier_steer_mask`, `frontier_steer_pick`, `frontier_step_clear`, `unit_step_clear`, `sc64_unit_bucket_move` | 70,400 |
| Target queries | `frontier_target_grid_find`, `nearest_enemy_typed`, `frontier_target_membership_same` | 60,900 |
| Actor loop | `update_orders`, inlined into `game_update` | 32,200 |
| Fog | `mark_visible_circle` and others (not changed here) | about 24,000 |

Most of the steering and query time went to loads from the 88-byte
unit records in EWRAM. The faction builds had 56 bytes left before the
IWRAM guard, so no more code could move to IWRAM.

## Changes

One commit per idea, in order. Gains are `combat-effects` means on
Foundry, measured after each step.

| Commit | Change | Mean | Step |
| --- | --- | ---: | ---: |
| base | | 208,943 | |
| `101c756` | Move three cold functions out of IWRAM: the owner-list target scan (used only when the grid is inactive), `skirmish_hostile()` and the muzzle-stroke dispatcher. Frees 2,000 bytes of IWRAM. | | |
| `019e96f` | Mirror each actor's coordinates in a 512-byte IWRAM table. Steering and target candidates read it before the unit record. Move `unit_step_clear()` and `direct_path_clear()` to ROM (Frontier reaches them a few times per update). | 196,594 | −12,349 |
| `cb49c4d` | Run `update_orders()` from IWRAM instead of inlining it into the ROM Thumb body of `game_update()`. | 188,919 | −7,675 |
| `2b2e50e` | Walk the up-to-four bucket chains of the steering window in one loop, with the mover's coordinates in registers. | 178,704 | −10,215 |
| `c008113` | Compare every unit's target-grid membership key in the collision bucket refresh, which already visits each unit, instead of in a second loop. | 174,484 | −4,220 |
| `9543205` | Keep the mover's coordinates and waypoint in registers for the whole step. A mover that stays in its 16-pixel cell only rewrites its mirror entry instead of calling the bucket move. | 170,708 | −3,776 |
| `f6eb4ed`, `95ef0f8` | Move `gfx_bar()` and bucket removal out of Frontier IWRAM (184 bytes). Pick the detour from eight linear costs instead of eight squared distances. | 166,579 | −4,129 |
| `55e97d6` | Back the 32-entry target rectangle cache with a 128-entry EWRAM cache. The first cache is filled exactly as before. Move the rare grid rebuild to ROM. | 162,574 | −4,005 |
| `a35c7f5` | Keep the default build's nearest-enemy scan inside its caller (restores a byte-identical default ROM; Frontier ROMs unchanged). | | |
| `a26b3dc` | Inline the target-grid query into `nearest_enemy_typed()`. | 159,865 | −2,709 |
| `15d6cb6` | Move the Frontier move step from `game.c` into `frontier_steering.h`. `game.c` is 9 bytes under the source checker's 512 KiB limit at the base. | 159,360 | −505 |

The first two commits were measured together.

### Why the state stays the same

* The mirror is exact wherever it is read. A query reads a unit's
  entry only while the unit is linked in the collision buckets or is a
  target-grid member. Both indexes are rebuilt or revalidated at the
  start of `update_orders()`, which rewrites the entry of every unit it
  links and of every building the grid holds. Within `update_orders()`
  unit coordinates change only in `move_toward()` and `spawn_unit()`;
  both rewrite the entry. Buildings do not move. Builds with
  `SC_FRONTIER_ACTOR_XY_VERIFY`, which all four Frontier host tests
  use, trap on any read that differs from the record.
* The other changes reorder or merge pure tests, or move code between
  ROM and IWRAM. The linear detour costs differ from the squared
  distances by a term common to all eight headings, so they order the
  headings the same way, with the same tie rule.
* The second rectangle cache only supplies words the first cache would
  compute. `frontier_target_rects` holds the same contents after every
  update.

## Results, Foundry cartridge

| Benchmark | Build | Mean | p95 | Slowest 5% mean | Max |
| --- | --- | ---: | ---: | ---: | ---: |
| `combat-effects` | base | 208,943 | 228,009 | 242,653 | 284,937 |
| `combat-effects` | this change | 159,360 | 181,430 | 197,149 | 246,729 |
| | change | −23.7% | −20.4% | −18.8% | −13.4% |
| `crowded-routes` | base | 141,232 | 173,031 | 179,002 | 203,826 |
| `crowded-routes` | this change | 114,890 | 145,275 | 153,016 | 178,690 |
| | change | −18.7% | −16.0% | −14.5% | −12.3% |
| `worker-economy` | base | 68,911 | 81,593 | 88,385 | 116,854 |
| `worker-economy` | this change | 53,616 | 64,482 | 72,526 | 109,228 |
| | change | −22.2% | −21.0% | −17.9% | −6.5% |

The target was a further 30% cut in p95 for `combat-effects` and
`crowded-routes`. This change reaches 20.4% and 16.0%.

Self cycles per update in `combat-effects` after the change: steering
51,400 (−19,000), target queries 38,300 (−22,600), actor loop 23,200
(−9,000). Fog is unchanged.

The main loop still takes two VBlanks per update in all three windows.
The one base update in `combat-effects` that overran two VBlanks no
longer does.

Other cartridges, same windows:

| Cartridge, benchmark | Build | Mean | p95 | Slowest 5% mean | Max |
| --- | --- | ---: | ---: | ---: | ---: |
| Bulwark, `combat-effects` | base | 208,943 | 228,009 | 242,653 | 284,937 |
| Bulwark, `combat-effects` | this change | 159,360 | 181,430 | 197,148 | 246,725 |
| Rovers, `crowded-routes` | base | 141,232 | 173,031 | 179,002 | 203,826 |
| Rovers, `crowded-routes` | this change | 114,890 | 145,275 | 153,016 | 178,690 |

Both cartridges keep identical state at every update against their own
base. Their timings match Foundry within a few cycles: these windows
exercise the same rules on all three cartridges.

## Memory

Foundry build, bytes:

| Build | ROM text | IWRAM used | Before IWRAM guard | EWRAM `.data` + `.bss` |
| --- | ---: | ---: | ---: | ---: |
| base | 109,692 | 20,936 | 56 | 72 + 80,668 |
| this change | 110,920 | 20,216 | 776 | 72 + 83,740 |
| change | +1,228 | −720 | +720 | +3,072 |

IWRAM now also holds 544 bytes of data: the 512-byte position mirror
and a 32-byte bit-index table. The second rectangle cache takes the
3,072 new EWRAM bytes. The target-grid membership keys, a 256-byte
array, moved between headers but did not change size. The IWRAM guard,
linker limits and stack reserve are unchanged.

Per commit (IWRAM used / before guard / ROM text): `101c756` 18,936 /
2,056 / 111,060; `019e96f` 20,032 / 960 / 110,860; `cb49c4d` 20,840 /
152 / 110,152; `2b2e50e` 20,664 / 328 / 110,168; `c008113` 20,752 /
240 / 110,096; `9543205` 20,856 / 136 / 110,096; `f6eb4ed` 20,672 /
320 / 110,312; `95ef0f8` 20,904 / 88 / 110,312; `55e97d6` 20,272 / 720
/ 110,936; `a26b3dc` 20,232 / 760 / 110,920; `15d6cb6` 20,216 / 776 /
110,920.

The lowest System stack pointer in the windows is 792 bytes below the
stack top in `combat-effects` (base 784), 856 in `crowded-routes` (784)
and 792 in `worker-economy` (716). The IRQ stack reaches 24 bytes in
every run. More than 10 KiB of the stack reserve remains unused.

## State equality

Every update of every window has identical hashes for all 174 objects
the two builds share. This covers 604, 615 and 601 updates on Foundry.
The exported SRAM is identical. The new objects,
`frontier_target_spare_rects` and `frontier_unit_keys_same`, exist only
in the new build; the position mirror lives in IWRAM, which the digest
does not cover.

All 21 win tapes in `tests/frontier_win_inputs.json`, replayed on the
Foundry cartridge with `tools/frontier_win_replay.py`, still win on
their recorded game tick and end on their recorded input update.

The default ROM is byte-identical to the base
(`7c42083849798162a6881a747a65e912a5befae7dc42e37b57159dbcceb680cc`).
The ROM-derived profiles compile none of the changed code; only
Frontier builds define `SC_ORIGINAL_SKIRMISH` and the steering and
target-grid flags.

These are mGBA results. Physical GBA timing is unmeasured.

## Not shipped

* `path_next_tile()` occupies 7,864 bytes of IWRAM and averages about
  108 cycles per update in `combat-effects`. Moving it to ROM would make
  room for more of the actor loop, but route searches belong to other
  work and their worst-case updates were not measured here.
* Dead units stay linked in the collision buckets until the next
  refresh, so the steering and target loops still read each
  candidate's `alive` flag from EWRAM (about 1,700 cycles per update in
  `combat-effects`). Writing an out-of-window value to the mirror entry
  at every death site would remove those loads without changing state.
  It needs an audit of every site that clears `alive`; not measured.
* Copying the steering mask table (480 bytes) and
  `sc64_unit_bucket_next` (96 bytes) into IWRAM would save roughly
  1,500 to 2,500 cycles per update. The mask table would use most of
  the room this change freed, and moving the bucket links would take
  them out of the state digest.
* No rule change was measured; none is proposed.
