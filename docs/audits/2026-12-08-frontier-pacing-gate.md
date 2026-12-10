# Frontier pacing gate (2026-12-08)

The Frontier optimisation work in `claude/perf-integration` presents every
update of the five dense benchmarks at two VBlanks, with no update over
the busy deadline. This note adds a gate that fails if a later change
gives that back. It is tooling only. No game code changed.

All figures are emulated cycles from mGBA 0.10.5 through the headless
profiling runner (`tools/sc64_headless_replay.c` built with
`-DSC64_HEADLESS_PROFILE`). They do not measure a physical GBA.

## Command

```sh
make frontier-pace-runner     # once
./dev pace                    # make frontier-pace; --quick, --cartridge all, --compare BASE
./dev pace --update-budgets   # after a deliberate change; commit the printed diff
```

See "Frontier pacing gate" in `docs/DEVELOPMENT.md` for the options and the
runner search order.

## What fails it

For each benchmark in `tests/frontier_dense_benchmarks.json`:

* an update presented more than two VBlanks after the previous one;
* an update whose busy cycles exceed 561,792 (two VBlanks);
* total busy p95 or max above its budget in `tests/frontier_pace_budgets.json`;
* ROM text, IWRAM, EWRAM `.data` or `.bss` above its budget;
* with `--compare BASE`, any state digest, the exported SRAM or any
  presented page that differs from `BASE`.

A failure names the benchmark, the update, its index in the window, the
game tick and the frame category that used the most cycles in that update.
`pace-result.json` in the output folder holds every run's figures and
failures.

## Budgets

They were generated at `a383fe1` (the integration head) with
`./dev pace --update-budgets`. The file records that commit and the three
cartridge ROM hashes.

| Benchmark | busy p95 measured → budget | busy max measured → budget |
| --- | ---: | ---: |
| combat-effects | 452,434 → 466,008 | 519,187 → 534,763 |
| crowded-routes | 399,127 → 411,101 | 428,043 → 440,885 |
| full-melee | 476,878 → 491,185 | 509,032 → 524,303 |
| mass-move | 279,646 → 288,036 | 536,562 → 552,659 |
| worker-economy | 252,254 → 259,822 | 278,068 → 286,411 |

Memory, Foundry (Rovers and Bulwark have 24 and 48 more bytes of ROM text):
ROM text 111,448 → 112,563, IWRAM 20,952 → 20,952, EWRAM `.data`
72 → 73, `.bss` 83,836 → 84,675.

The margins are 3% for cycles, 1% for ROM text and EWRAM, and 0 for IWRAM.
The cycle counts are deterministic: the same ROM gives the same count on
every run and host. So the margin does not absorb noise. It absorbs layout
drift that is not worth a review, for example a function moving in ROM. The
largest such drift in the integration notes is under 1,000 cycles per
update, about 0.2% of the p95. 3% (about 12–16k cycles) is far above that,
and still well below the 11–18% the optimisations won. Every budgeted max
stays below the deadline. IWRAM has 40 bytes before its linker guard, so
any growth there is a reviewed change.

Cycle budgets are per benchmark and shared by the three cartridges. The
integration PR found the Rovers and Bulwark windows equal to Foundry in
every column.

## Evidence

| Run | Result |
| --- | --- |
| `./dev pace --update-budgets` at `a383fe1` | PASS; wrote the budgets; 5 runs, 28 min 37 s wall |
| `./dev pace --build <release 7b7bdb0c build>` | FAIL, exit 1, 69 failures (below) |
| `./dev pace --compare <release gate output>` at `06c38dd` | PASS, exit 0, 29 min 35 s wall; all five runs pixel-, state- and SRAM-identical to the release run |
| `./dev pace --bench full-melee --budgets <copy with busy_max 509,031>` | FAIL, exit 1: `budget_busy_max` 509,032 > 509,031 at update 24417 (index 37), game tick 23831, most cycles in `update` (182,006); 4 min 51 s |
| no runner (`HOME` without one, no `build/` runner) | SKIP, exit 0; `--require-runner` exit 2 |
| shared non-profiling `sc64-headless-replay` | reported as lacking PG, PX and PH; skip (auto-found) or exit 2 (`--runner`) |

The release build fails on every check the integration fixed:

| Benchmark | Busy p95 / max | Over deadline | VBlanks/update | Updates/s |
| --- | ---: | ---: | --- | ---: |
| crowded-routes | 452,362 / 480,830 | 0 | 2×614 | 29.86 |
| combat-effects | 553,951 / 625,198 | 22 | 2×602, 3×1 | 29.84 |
| worker-economy | 282,807 / 304,037 | 0 | 2×600 | 29.86 |
| full-melee | 577,473 / 622,146 | 31 | 2×196, 3×4 | 29.57 |
| mass-move | 332,174 / 584,978 | 1 | 2×600 | 29.86 |

In `full-melee` the first late page is update 24418 (index 38, game tick 23832).
It was busy for 595,320 cycles, and `game_update` used the most of them
(301,767). Busy p95 and max are over budget in all five windows. These
figures equal the release row of the integration PR.

## Run time

A full Foundry run takes about 30 minutes on one core: crowded-routes
8.7 min, combat-effects 5.3–6.2, worker-economy 1, full-melee 4.9 and
mass-move 8.6–8.9. Most of it is replaying the tape to the window. `--quick` runs
`full-melee` and `combat-effects`, about 11 minutes. `--cartridge all`
takes three times as long as a Foundry run.

## Not covered

* Physical GBA timing. Only the emulator is measured.
* Boot, menus and anything outside the five windows.
* The gate is not part of `./dev test`, which needs no emulator. Its
  decision logic is tested there by `tests/test_sc64_frontier_pace_gate.py`.
