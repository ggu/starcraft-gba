# Exact bounded detours in Frontier

The monotone route release still runs a forward breadth-first search
when a unit must step away from the destination. A reverse search from
a terminal at Manhattan distance D has length D plus twice the number
of steps away from the start. The bounded solver visits those completed
lengths in order. Within a length layer, a bit-parallel row sweep closes
the moves toward the start. Any step away from the start seeds the layer
two moves later. The first matching neighbor follows the original
right, left, down, up preference.

An open goal has one terminal. A blocked goal admits its walkable 3×3
approach cells at their own Manhattan distance, including both parities.
The bound starts at the closest eligible terminal. The working rectangle
extends by up to eight tiles in each direction. A qualifying path can
make at most eight steps away from the start, so clipping cannot remove
it. Nearby misses and routes beyond the 16-extra-step budget use the full
forward search. The solver uses 1,536 bytes of working RAM and adds
3,992 bytes of Foundry program text.

| Complete mGBA replay | Late updates, baseline → bounded | Worst VBlanks | Updates/s |
| --- | ---: | ---: | ---: |
| Transit Yard, three independent CPUs | 186 → 36 | 9 → 7 | 29.632 → 29.816 |
| Stone Gardens, three independent CPUs | 35 → 0 | 4 → 2 | 29.821 → 29.864 |
| Stone Gardens, three allied CPUs | 5 → 2 | 4 → 3 | 29.858 → 29.862 |

The profiles use the original controller inputs and report gameplay
updates after input 100. A late update spans more than two VBlanks.
Setup and result ticks match the previous release. A two-step bound
already removes the late updates in Stone Gardens free-for-all.
Transit Yard improves from 162 late updates at that bound to 75 at
12 steps and 36 at 16. The eight-step trial had 128 late updates but
raised the worst Transit Yard stall to 11 VBlanks. Extra visited masks
for pruning a 12-step search used 512 more bytes and did not improve
the complete replay.

In separate mGBA diagnostics, all 327 sampled route inputs, results and
walkability generations matched. Sampled point-route work improved
3.15× on Transit Yard, 13.78× in Stone Gardens free-for-all and 5.26×
in Stone Gardens Team. Forty-nine calls improved by at least 10×. The
fastest individual call fell from 166,481 to 4,080 cycles. These are
samples from expensive updates and measure the route function.

ASan/UBSan point and depot comparisons cover blocked starts, equal
detours in opposite directions, a blocked goal with an inaccessible
projection, and the full-search fallback past the bound. The existing
row-closure oracle and 124,416 exhaustive small-grid cases also pass.
Physical hardware pacing remains open.
