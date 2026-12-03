# Frontier full-pool frame pacing

The engine keeps collision buckets between updates and reconciles live
actor slots before querying. Target masks and owner lists can also
carry over when each live actor's owner and sector still match and
the players' hostility rules agree. The exact range, visibility and
tie-break calculations still use the current actor records.

During a CPU planning pulse, the bots share one census of the current
units. They reuse a target point until a foundation changes that
owner's candidate buildings. Workers, build queues and other mutable
order data are read when needed.

The renderer clips the world to the playfield. It reuses a valid HUD
band on the page being drawn and adds building and unit markers to the
minimap raster before transferring it. The viewport outline is drawn
last. The improvements apply to all four original Frontier cartridges.

## Emulator measurements

Each tape uses ordinary controller input from the title. The mean
cycle counts below use the Foundry cartridge. The three faction
cartridges recorded the same late-update counts.

| Scenario | Sampled inputs | Build | Mean update cycles | Mean draw cycles | Late updates | Updates/s |
| --- | ---: | --- | ---: | ---: | ---: | ---: |
| Stone Gardens Team | 600 | `b938fa2e` | 257,154 | 277,170 | 11 | 29.59 |
| Stone Gardens Team | 600 | Candidate | 236,437 | 263,469 | 0 | 29.86 |
| Stone Gardens Free-for-All | 604 | `b938fa2e` | 290,713 | 268,817 | 44 | 28.81 |
| Stone Gardens Free-for-All | 604 | Candidate | 268,103 | 254,331 | 5 | 29.74 |
| Transit Yard Team | 615 | `b938fa2e` | 191,136 | 267,943 | 0 | 29.86 |
| Transit Yard Team | 615 | Candidate | 173,146 | 255,062 | 0 | 29.86 |

The paired runs compare the tracked game and AI state, both bitmap
pages, palette and display control register at 5,457 input boundaries.
The Bulwark cartridge also reproduces the same 600 sampled actor and
camera states after a fresh SRAM load, with zero late updates.
Physical GBA SP timing remains open.

The remaining free-for-all misses occur at game ticks 24,080, 24,090,
24,356, 24,360 and 24,524. The longest sample combines 326,804 update
cycles and 355,922 draw cycles at tick 24,356. The paired replay
measures the total at that input. Stage profiling is the next step
toward identifying its cause.

Use a fresh output directory for each tape and faction cartridge.
[Stone Gardens Free-for-All](2026-12-04-frontier-stone-gardens-ffa.md) ·
[Stone Gardens Team](2026-12-03-frontier-near-capacity.md) ·
[Transit Yard Team](2026-12-04-frontier-transit-yard-battle.md)
