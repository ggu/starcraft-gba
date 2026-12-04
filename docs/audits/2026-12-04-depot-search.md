# Worker depot search after path-grid invalidation

The controller-driven three-CPU Protoss Blood Bath replay reproduces an
expensive depot search at continuation update 784. One path-grid
invalidation clears 70 worker depot caches during the orders pass. The
64 workers that then need a fresh depot each scan 160 building slots.
The index normally used for owner lookups is invalid for that part of
the orders pass.

The fallback builds an ascending list of live depot-type slots on its
first lookup during orders. The selector still tests each candidate's
current owner, completion, flight state, distance and reachability.
Ascending building-slot order preserves equal-distance selection and
the order of route-cache requests. Topology changes discard the list
and the orders pass closes its lifetime. Lookups outside orders use
the full scan.

The repeated diagnostic found one 160-slot build and six listed
depots. The 64 searches inspected those six slots each. Together the
544 visits are 94.7% fewer than the original 10,240. The selector made
the same 102 eligible-depot visits and 64 reachability checks.

## Paired qualification

Control tree `84458bd6` at commit `6118dd10`. Start a Protoss P10 Blood
Bath game as Protoss with Terran, Zerg and Terran CPUs. Play 9,000
updates and save through the pause menu. Continue for 1,200 updates,
holding left and right alternately for 120 updates. Repeat the
continuation from a cold load of the same save.

| Continuation | Update 784 | Mean guest cycles | 95th percentile | Overall peak |
| --- | ---: | ---: | ---: | ---: |
| Uninterrupted | 1,857,386 → 1,344,357 | 774,528 → 773,888 | 961,114 → 964,319 | 1,880,435 → 1,880,891 |
| Cold load | 1,857,868 → 1,340,773 | 774,067 → 773,426 | 960,821 → 964,696 | 1,878,423 → 1,878,713 |

The 28% saving is specific to the depot-heavy update. The mean changes
by about 0.08%, and the worst update still occurs elsewhere in the
replay. These are guest-cycle measurements in mGBA. The continuation
averages about 21.7 emulated updates per second.

The six three-CPU replays cover both maps and the three race
cartridges. Each matches the control's sampled gameplay, camera,
ending state and SRAM before and after cold load. Both framebuffer
pages and the palette match in the sampled cuts. Four Outpost cuts
select a different displayed page. Z10 Blood Bath mean guest cycles
fall by 0.23%, and Z10 and P10 Outpost means rise by 0.05–0.07%.

The prepared depot test runs both selectors from identical cold
route state in a 60-pixel equal-distance case that requires a flood.
It compares the active-stride pool, field pointers, route goals,
validity, ages, clock and counters. Additional cases cover slot
creation, destruction, reuse, live ownership, completion, town hall
morphs and unrelated unit events. The real in-orders construction
case invalidates the owner list before the later worker selects its
depot. All five prepared ROMs pass the memory guards.
