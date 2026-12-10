# Frontier routes across a blocked band

The 64×64 Frontier router can prove a shortest path by crossing a sparse
center row. It reads the current walkability grid and records up to three
open column runs covering at most half the row. Any walkability
invalidation clears that summary along with the existing point memo.

For a start and goal on opposite sides, every path must cross the row.
For each walkable first neighbor and every eligible goal tile, the
Manhattan lengths from that neighbor to an open crossing and from that
crossing to the goal give a lower bound. Within one contiguous opening,
clamping the neighbor's column to that opening minimizes the sum of the
two horizontal distances. The query considers all openings and all
eligible goal tiles in right, left, down, up first-neighbor order.
All four directions have the same cost for the first step, so it can be
left out of the comparison.

The best bound becomes an answer only after finding two walkable
vertical–horizontal–vertical legs that attain it. The short band check
only helps choose a turn row for those legs. The lower bound depends on the
center row alone. A blocked starting tile can still be exited. A blocked
goal uses its reachable approaches in the clipped 3×3 neighborhood.
An open goal with no witness, a cut with no useful opening, or a query
that stays on one side falls through to the existing router.

## Verification

The scalar BFS differential now includes equal-cost crossings in both
directions, a blocked start and blocked goal, and invalidation when one
or both openings close. A separate sanitized fixture checked 31 captured
expensive calls across four Transit Yard updates. Every call was
certified and matched scalar BFS. A randomized diagnostic checked
32,000 requests over 400 grids and matched BFS on all 649 certificates.

Paired mGBA runs replayed the same ordinary controller input on
`b59835b1` and the Foundry candidate. A late update is an advancing
gameplay update that takes more than two VBlanks to present.

| Skirmish | Late updates | Worst VBlanks | Mean simulation cycles |
| --- | ---: | ---: | ---: |
| Transit Yard, three CPUs | 12 → 0 | 6 → 2 | 108,518 → 106,985 |
| Stone Gardens, three CPUs | 0 → 0 | 2 → 2 | 106,535 → 106,537 |
| Stone Gardens Team, three CPUs | 1 → 1 | 3 → 3 | 127,735 → 127,749 |

Two route-heavy Transit Yard updates dropped from 1,316,295 to 220,072
simulation cycles and from 1,233,103 to 138,769. Across the three matches,
174 sampled actor and world states, framebuffer pages, palette and
display selection matched. The candidate added 16 bytes of BSS. All
three cartridge images remain 128 KiB.

A native 32-bit bounded-detour experiment shortened the late Transit Yard
count to four with 1,552 more bytes of BSS. The crossing proof removed
all 12 late updates with less RAM, so the released change uses that
proof alone. The one Stone Gardens Team update still needs separate
draw and simulation attribution. GBA SP pacing remains unverified.
