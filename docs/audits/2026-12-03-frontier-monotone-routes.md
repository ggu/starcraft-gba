# Frontier monotone route certificates

The packed-queue release still spent most of its slowest updates searching
the same open terrain from different starting tiles. The first check tests
the cheaper horizontal-then-vertical path. When that fails, the new check
walks rows backward from the target and computes which open tiles can
reach the next row using only steps toward the target. Six shift-and-mask
passes propagate through open runs of up to 64 tiles. A cell reachable
under those constraints has a route of exactly the Manhattan lower bound.
The first horizontal step retains its original priority when both first
steps meet that bound.

For a blocked target, the certificate considers the unique nearest tile
in its approach rectangle. A closed projection or an unresolved path
falls through to the existing breadth-first search. The row masks share
the existing walkability invalidation, including placement, removal and
world reload. Masks allocate 520 bytes. Foundry text increases by 1,944
bytes.

These complete physical-button mGBA replays compare the packed-queue
release with the new candidate. They include gameplay intervals after
the first 100 input updates. A late update spans more than two VBlanks.

| Match | Late updates, packed → bit spans | Worst VBlanks | Updates/s |
| --- | ---: | ---: | ---: |
| Transit Yard, three independent CPUs | 323 → 186 | 14 → 9 | 29.418 → 29.632 |
| Stone Gardens, three independent CPUs | 36 → 35 | 4 → 4 | 29.820 → 29.821 |
| Stone Gardens, three allied CPUs | 341 → 5 | 8 → 4 | 29.483 → 29.858 |

At the previous longest Transit Yard stall (input 12,196), simulation
drops from 3,792,685 to 940,702 cycles and presentation drops from 14
to four VBlanks. The candidate's longest stall is a different input.
The remaining Stone Gardens free-for-all spikes indicate where the
shortest-path certificate offers little relief.

A separate instrumented run timed 208 point-route calls from selected
expensive updates. All inputs, chosen steps, return statuses and grid
generations matched. Seventy-five calls ran at least 10× faster. At
Transit Yard input 12,219, three route calls together fell from 739,138
to 19,309 cycles (38.28×). The largest individual gain was 46.86× at
Stone Gardens Team input 9,213. Across the sampled calls, point-route
cost fell 1.62× on Transit Yard and 8.88× on Stone Gardens Team. These
ratios measure the route function and its callees.

The independent sanitizer tests verify 400,000 row-mask cases and
124,416 route queries across exhaustive three-by-three obstacle patterns
at three offsets, including the 32-bit boundary. The regular route oracle
adds both original maps, random larger grids, depot searches, and
walkability changes.

The same baseline also measured three alternate experiments. Root
seeding removed 17 late Transit Yard updates with 688 extra text bytes.
A two-way point cache removed 22 with 32 extra working bytes. The adaptive
reverse-distance field removed 15 and required 4,232 extra working bytes.
The release uses the bit-span certificate on its own. Future work should
target the queries that require actual detours.
