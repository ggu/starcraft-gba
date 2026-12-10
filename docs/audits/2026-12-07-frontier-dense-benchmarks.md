# Frontier dense-battle benchmarks and single-scan steering

Three asset-free benchmarks time every game update in a fixed window of
an in-tree controller tape. They run on the original Frontier
cartridges and need no ROM or imported data. Each run starts from the
title screen with ordinary buttons.

| Benchmark | Tape and window (input updates) | Load |
| --- | --- | --- |
| `crowded-routes` | Transit Yard dense team, 42,098–42,712 | 87–88 units of four allied armies moving |
| `combat-effects` | Stone Gardens free-for-all, 24,627–25,230 | 88–96 units fighting, mean 39 movers |
| `worker-economy` | Stone Gardens free-for-all, 2,501–3,101 | about 29 of 37 live units mining or building |

```sh
make frontier-factions
python3 tools/frontier_dense_bench.py run RUNNER combat-effects --output DIR
python3 tools/frontier_dense_bench.py compare BEFORE_DIR AFTER_DIR
```

`RUNNER` is the physical-button runner built from
`tools/sc64_headless_replay.c`. `--cartridge rovers` or `bulwark`
replays the same buttons on another faction cartridge. `--build DIR`
reads the ROM and ELF from another folder.

## How the numbers are measured

* **Cycles per update** is the cartridge's own `demo_update_cycles`.
  The main loop reads the timer 2/3 cascade before and after
  `game_update()`. The value includes interrupts and excludes audio
  and drawing. The tool reads it at each input sample. The tables
  give the mean, the 95th percentile (nearest rank), the mean of the
  slowest 5% and the maximum over all updates in the window.
* **Static RAM** comes from the linked ELF's section symbols
  (`frontier_dense_bench.py memory ELF`).
* **Stack high-water** comes from a local runner built with
  `-DSC64_HEADLESS_PROFILE`. It records the lowest stack pointer in
  System and IRQ mode after each emulated instruction in the window.
  It never writes to the guest. Startup and the title screen are not
  covered.
* **Profile.** The same runner credits the cycles of each emulated
  instruction to its address. The tool maps the addresses to ELF
  functions. Self time only; callees are not included.
* **State.** After every update, the tool hashes each named RAM data
  object in the ELF. This includes units, buildings, minerals, the
  RNG seed, projectiles, effects, AI state, fog and caches. It excludes
  nine timing and presentation counters. At the end of the window the
  tool exports SRAM. `compare` reports every object whose hash differs
  at any update.

## Profile of the release build

Self cycles as a share of `game_update` cycles, Foundry cartridge,
release `7b7bdb0c`:

| Function | `combat-effects` | `crowded-routes` | `worker-economy` |
| --- | ---: | ---: | ---: |
| Steering: `move_toward`, `unit_step_clear`, `frontier_steer_mask`, `frontier_steer_best` | 39.5% | 33.4% | 30.6% |
| `frontier_target_grid_find` | 22.4% | 11.3% | 3.2% |
| `mark_visible_circle` | 7.3% | 11.6% | 3.5% |

Steering for moving units is the largest cost in all three loads. In
`combat-effects`, 96% of `move_toward()` steps find the intended step
blocked. `unit_step_clear()` scanned the neighbor buckets for that step.
`frontier_steer_mask()` then scanned the same buckets again to build the
detour mask. The mask bit of the intended heading uses the same
predicate.

Route searches (`path_next_tile`) take 0.04% in `combat-effects`. In
the other two windows they are not among the 60 most expensive
functions; each of those takes at least 0.3%. The route cache absorbs
most searches.

## Change

* `move_toward()` builds the steering mask once. The intended step reads
  its heading bit. When the step is blocked, `frontier_steer_pick()`
  chooses the detour from the same mask. It applies the same filters
  in the same order, with the mover's coordinates in registers.
  Steps without a mask use the general query, as before. That
  covers inactive buckets, speeds other than one or two, motionless
  steps and out-of-world steps. The previous picker remains in ROM
  for those cases.
* The mask scan tests the offset window before reading a neighbor's
  alive flag.
* `frontier_target_grid_find()` tests the horizontal range before the
  alive flag and y. In `combat-effects`, 98% of sector candidates fail
  that test.

All three changes reorder or merge pure tests. Only Frontier builds
compile them. The prepared Terran build and the default build produce
byte-identical ROMs before and after.

## Results, Foundry cartridge

| Benchmark | Build | Mean | p95 | Slowest 5% mean | Max |
| --- | --- | ---: | ---: | ---: | ---: |
| `combat-effects` | release | 253,340 | 271,900 | 286,900 | 324,581 |
| `combat-effects` | candidate | 208,943 | 228,009 | 242,653 | 284,937 |
| | change | −17.5% | −16.1% | −15.4% | −12.2% |
| `crowded-routes` | release | 157,104 | 189,639 | 196,921 | 226,528 |
| `crowded-routes` | candidate | 141,232 | 173,031 | 179,002 | 203,826 |
| | change | −10.1% | −8.8% | −9.1% | −10.0% |
| `worker-economy` | release | 75,058 | 90,318 | 97,388 | 123,310 |
| `worker-economy` | candidate | 68,911 | 81,593 | 88,385 | 116,854 |
| | change | −8.2% | −9.7% | −9.2% | −5.2% |

The target was a 20% cut in p95 for the steering benchmark. The
candidate reaches 16.1%. What remains is mostly loads of 88-byte unit
records from EWRAM: x, y and alive cost about 8 cycles each. Each
mover still needs a neighbor scan and its own field updates. Going
further would need a compact position copy that every writer keeps in
step. The faction builds have 56 bytes left before the IWRAM guard,
so more of this code cannot move to IWRAM either.

The main loop still averages two VBlanks per update in all three
windows. The loop waits for its second VBlank, so the spare cycles do
not raise the frame rate here. The single release update in
`combat-effects` that took more than 2.5 VBlanks no longer does.

## Memory

| Faction build | ROM text | IWRAM used | Before IWRAM guard | EWRAM `.data` + `.bss` |
| --- | ---: | ---: | ---: | ---: |
| release | 109,396 | 20,872 | 120 | 72 + 80,668 |
| candidate | 109,692 | 20,936 | 56 | 72 + 80,668 |

Foundry figures are shown. Rovers and Bulwark text is 24 and 48 bytes
larger in both builds. The change uses 64 bytes of IWRAM and no EWRAM.
The lowest stack pointers in the windows are the same in both builds.
They are 784 bytes below the System stack top in the battles, 716 in
`worker-economy`, and 24 bytes below the IRQ stack top. This leaves
more than 10 KiB of the stack reserve unused.

## State equality

Every update of every window has identical hashes for all 174 objects
in both builds. This covers 604, 615 and 601 updates. The exported SRAM
is identical. The same check passes on the Bulwark cartridge for
`combat-effects` and on the Rovers cartridge for `crowded-routes`.
The Foundry win tapes still end on their recorded winning tick (see
the pull request for the run). These are mGBA results. Physical GBA
timing is unmeasured.
