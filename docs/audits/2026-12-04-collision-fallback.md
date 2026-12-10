# Collision fallback during Bunker boarding

In a three-CPU Protoss Blood Bath replay, the largest stall was the 573rd
continuation update. An instrumented replay counted one successful spatial
bucket build, then a Bunker boarding transition that disabled the bucket.
Seventy-two full collision scans followed. The instruction profile counted
1,799,593 self cycles in the scan out of 3,050,560 guest cycles for that
update. The diagnostic archive's SHA-256 is
`a190e6f06cbd3973e1d86ccf2fba8619492033b125ee137008964003e9527782`.

The full scan now rejects actors outside the largest possible overlap
before looking up their collision facts. The bound comes from immutable
type facts, including the generated fact table when the profile uses one.
For closer units, the query still checks flight, actor flags, transported
and Scarab state, P6 burrow state, the exact radius of each actor and
whether the move approaches or separates the pair. The scan uses live
unit slots after an index invalidation and handles actors outside the map.

## Paired mGBA run

The control is source tree `df0402eb` on commit `ede6d4a8`. Use the
Protoss P10 cartridge, Blood Bath, a Protoss player and Terran, Zerg and
Terran CPU seats. Play 9,000 updates, save with ordinary controller
inputs and continue for 1,200 updates. Hold left and right alternately
for 120 updates at a time. Repeat the continuation from a cold load.

| Continuation | Mean guest cycles per update | 95th percentile | Peak |
| --- | ---: | ---: | ---: |
| Uninterrupted | 777,291 → 774,528 | 961,384 → 961,114 | 3,050,560 → 1,880,435 |
| Cold load | 776,827 → 774,067 | 961,794 → 960,821 | 3,049,514 → 1,878,423 |

The worst update drops by 38.4% and the mean by 0.36%. At each of 40
sampled updates per continuation, game state, camera, both framebuffer
pages, palette and display control match. SRAM and the ending state
also match. Six shorter three-CPU continuations across the Terran, Z10
and P10 cartridges and both skirmish maps match in sampled gameplay
and SRAM. Their mean timing ranges from identical to 0.16% faster.
These emulator measurements leave dense play around 21.7 updates per
second. Physical GBA SP cadence remains open.

The contact regression compares the fallback with its original full
scan for every legal pair of unit types near overlap boundaries and in
randomly populated worlds. It includes outside-map positions, cargo
and burrow state. ASan/UBSan runs on the Races, Terran, Zerg and Protoss
host fixtures and the exact P10 actor configuration passed 1,264,268
fallback comparisons, in addition to the existing contact checks.

A separate prototype keeps the persistent collision index live when a
passenger enters a Bunker. With the bounded fallback, that cuts update
573 to 1.21 million cycles, shifting the peak to 1.86 million. The run's
95th percentile rises slightly. Moving that prototype into release
builds requires comparing subsequent indexed queries against the full
scan across all actor types and transport transitions.

## Check the nearest Bunker approach before live occupancy

A Bunker has 24 candidate approach positions in the existing 8-pixel
annulus. The boarding pass keeps all terrain-valid positions in a local
mask and checks the nearest one against live actors first. When that
point is blocked, the fallback visits the other terrain-valid points in
the original order and skips a point whose distance cannot beat the best
clear point. Exact distance ties keep the first row-major position.

In the P10 Blood Bath control, the first Marine to board invalidates the
collision index. The next two boarders each issue 13 full collision scans.
The nearest terrain-valid point is clear for both, so the candidate issues
one scan for each Marine. The other 46 full scans and both ordinary
movement calls match. There is no persistent cache or change to Bunker
capacity, boarding, arrival or retry rules.

Against the prepared route release tree `3dec3cb5`, the sampled cold input
falls from 1,878,672 to 1,611,536 guest cycles. Bunker boarding itself
falls from 341,031 to 74,440 inclusive cycles. Both 1,200-input warm and
cold continuations improve 0.56% in the mean. All 80 world, camera,
palette and display observations match, and pause and re-exported SRAM
agree byte for byte. The focused production check covers map edges,
active and inactive actor buckets, a blocked nearest point, no clear
point and distance ties. Physical hardware pacing remains open.

The same replay on release `45f7481d` and the combined patch reproduces
the reduction. The cold peak is 1,878,706 to 1,611,551 cycles. The
three boarding calls use 341,047 to 74,415 inclusive cycles. The save
bytes, all sampled worlds and the paired rendered pages agree. The
presented page differs at input 870 during a pending flip and agrees
at 871. The raw bitmap pages and palette match throughout that cut.
