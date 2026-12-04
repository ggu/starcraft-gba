# Recovered dense wide-route benchmark

The retained November 25 archive contains the original SRAM and the
ordinary button trace. On the December 4 source, both tested Zerg builds
cold-load that SRAM at the same observed world tick and take the same
4,901 inputs. The current baseline and trial share prepared local inputs,
the build recipe and the emulation runner.

## Admission and anchor experiment

The historical observer recorded 3,024 full linear floods for 32 goals on
one 2,048-byte walk plane. Actual route fields take 5,008–5,092 bytes each
with the independent row codec. They share 3,307 identical byte offsets
across every goal, and several neighboring goals have small differences.
This favors bounded deltas against an anchor for this scene.

In a trace-driven ARM probe, adaptive anchor retention and smaller relative
packets retain 2,264 of 3,024 requests while the shipped policy retains
1,568. Both use 7,756 bytes. Every output field, reach count and buffer
canary matches across the two. Combining measured cache handling with the
historical costs of the remaining floods gives a 47.8% saving for that
routing component on that stream.

## Complete guest replay

| Measurement | Current route memo | Adaptive trial |
| --- | ---: | ---: |
| Guest cycles | 8,474,173,462 | 8,208,665,284 |
| Advancing world updates/s | 9.63 | 9.95 |
| Worst input interval (cycles) | 18,680,849 | 20,188,197 |

The 72 sampled worlds, palettes and both bitmap pages match. One sample
selects a different presented page. The worst interval takes 8.1% longer
in the trial. Read-only breakpoints confirm identical field bytes and
walkability for all 23 full-route requests at that update. The trial misses
two fields that the release serves from its cache. Those two misses
account for most of the regression. The production build keeps the
current route memo.

The 23 field requests take 16.56 million cycles in the baseline's worst
interval. The remaining order work still takes about 1.39 million cycles,
so route reuse alone leaves that sample above the roughly 0.56-million-cycle
budget. Prioritize peak latency as well as mean throughput. Keep identical
world, presented page, save and ordinary victory checks for any rollout.

Two narrower trials preserve the release anchor and packet choices. One
memoizes rejected admissions, and the other borrows a live field when two
logical goals have the same single seed. Together they reduce the peak
from 18,680,849 to 17,725,061 cycles (5.12%) and the complete replay by
0.39%, with 40 extra bytes of EWRAM. All 23 route fields at the peak match.
The one display difference is a pending page flip. At the next input both
versions present the same page, and the rendered pages match at every
sample around the flip. All three exported SRAM images are byte-identical
and four reciprocal fresh loads match. Test other real workloads before
using the trial in production.

## Two additional active wide windows

The same narrow candidate was replayed on two distinct 5,000-input Z9
windows with 128×128 terrain and an active wide memo. All 59 route-build
requests and advancing ticks match stock. The 316 sampled worlds,
palettes, raw pages and presented pages also match. The worst intervals
change by −18 and +64 guest cycles, with effectively flat averages.

Both windows write a new save through Start and B. The paired SRAM images
are byte-identical. Eight fresh boots, including four reciprocal loads,
match all 121 sampled continuation states and seven video observations per
boot. These checks cover the two windows and their saves.

A later paired run resumed a previously earned Z9 campaign journal on
both current ARM ROMs. Each run wrote its own pause save, won at tick
57,399, then cold-loaded the same victory record and advanced normally
to the same Z10 opening. All 115 sampled world, camera and display states
match across 11,214 inputs. Both maps were 128×128 and the intervals
included 75 route requests. The two 32 KiB victory records and reciprocal
cold-load exports were byte-identical. Continuous current play from the
Z8 result and physical GBA SP pacing remain open.

The candidate keeps the existing anchor rotation and packet layout. A
rejection tag skips repeating a known unsuccessful comparison against the
same anchor. A complete live field can serve a different goal only when
both floods start at the same single walkable seed. Its slot, logical goal,
storage address and non-lazy status must still agree. Grid invalidation
clears the loan. The sanitizer oracle exercises the scalar baseline,
changing the walk grid, stale ownership, repeated rejection and rotation.

## Cold requests in the worst burst

A source-only ARM7 probe accelerated exact open-board floods 36×.
The geometry proof rejects all 3,024 historical dense Z7 requests, so this
fast path has no measured benefit on the bottleneck. An exact three-layer
packet decoder costs roughly 22,000–34,000 cycles on the tested synthetic
geometries. An offline model predicts 1,051 extra warm hits with a second
anchor and packet pool.

That model finds no extra hit in the worst historical burst. Fifteen
byte-distinct fields appear for the first time in its retained request
window, with 11.10 million cycles of stock full-flood work. This cost is
conditional on those fields taking the existing flood path. Qualify
first-demand work separately from reuse, and measure the admission, decode
and RAM costs on a real workload before changing the cache again.

The older long Z7 tape was also resumed over 133,888 physical inputs on
both current ARM builds. Their terminal frame and world fingerprint match
at tick 267,585, with six hostile buildings still standing. The older
victory does not reproduce on either current build. Retain a fresh current
victory recording as a separate qualification task.

## Bounded single-cell exits

A complete live 128×128 field can supply the directions beyond a
single-cell exit. The existing wide memo tries the nearest eligible
completed point field within eight cells. A bounded FIFO walk expands
the new goal's exact seeds and limits discovery to 64 cells. It reuses
the donor only if one cell is left at a breadth boundary and the donor's
entire seed set is on the explored side, including that cell. Every path
to the exterior passes through the same cell. Both floods enter that
exterior in the same order, so the packed directions and their ties
are identical there. The splice writes the new directions for every
discovered cell, including the exit. The donor stays immutable.

Declines use the normal flood. A goal change, grid rebuild, incomplete
field, slot reassignment or cache reset can disqualify the donor. In the
paired replay, 140 accepted attempts average 34,708 guest cycles. The
274 bounded declines average 16,990 cycles, with a 23,037-cycle maximum.
Declines and no-donor lookups account for 0.069% of replay cycles. The
splice uses 2,240 bytes in the existing work queue without touching the
retained tail. It adds 112 bytes of EWRAM and 1,568 bytes of linked text
on Z10. The IWRAM guard retains 352 bytes of headroom and the stack guards
are unchanged. Terran, Protoss, Showcase and Unified produce identical
ROM bytes to the preceding release. The ordinary route target verifies
scalar tie order, multi-seed goals, an open-grid decline, invalidation,
and untouched input and output guards under ASan and UBSan.

The control is release `eeee08dc`. The same 4,901 ordinary inputs in the
dense Z7 continuation reproduce these mGBA guest-cycle measurements.

| Metric | Release control | Single-cell exit |
| --- | ---: | ---: |
| Total cycles | 7,741,109,590 | 7,650,935,982 |
| p95 input cycles | 2,614,197 | 2,556,582 |
| Peak input cycles | 17,396,477 | 8,038,173 |
| Peak full linear floods | 20 | 6 |

All 23 peak route-field and walkability hashes match. All 72 sampled
world, indexed pages, palette and displayed-page observations match.
The pause journals match byte for byte and reciprocal cold loads
reproduce the continuation. One non-advancing input adds 222,667 cycles
with zero route calls. The input before it adds 32,579 cycles in orders.
The largest remaining update still exceeds the GBA frame budget.

A separate continuation from an earned Z9 save wins at tick 57,399 on
both builds. The 115 sampled world, camera, palette and display cuts
agree. The candidate's pause and result records match the control,
including reciprocal cold loads and the ordinary handoff to Z10.
Current continuous Z7 victory and hardware pacing remain open.
