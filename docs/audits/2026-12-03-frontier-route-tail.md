# Frontier route tail after bounded detours

The bounded detour release still spent most of its 36 late Transit Yard
updates resolving valid routes. A physical-input replay in mGBA traced
122 point-route calls on those updates. Eighty detour hits consumed 98.8%
of the sampled point-route cycles. Three fallback calls were short
queries skipped by the detour gate. No query exhausted the length bound.

At inputs 5,728 and 9,363, the two seven-VBlank stalls, the detour
searches consumed 1,486,035 and 1,423,417 cycles respectively.

The new solver scans only the rows the current length layer can reach.
A layer at offset k can take at most k divided by two, rounded down, in moves
away from the start. Propagating one additional away move can extend the
next layer by one row. The horizontal pass exits as soon as the reachable
set has no new walkable neighbor, since no later shift can discover an
additional tile. The existing neighbor order and full search fallback
still determine exact results.

| Complete mGBA replay | Late updates, prior → new | Worst VBlanks | Updates/s |
| --- | ---: | ---: | ---: |
| Transit Yard, three independent CPUs | 36 → 14 | 7 → 6 | 29.816 → 29.842 |
| Stone Gardens, three independent CPUs | 0 → 0 | 2 → 2 | 29.864 → 29.864 |
| Stone Gardens, three allied CPUs | 2 → 2 | 3 → 3 | 29.862 → 29.862 |

A late update spans more than two VBlanks. The comparisons include
gameplay after the first 100 controller updates and kept the expected
result ticks. Transit Yard peak simulation fell from 1,654,337 to
1,321,808 cycles. The changes add 384 bytes of Foundry program text and
keep the same working RAM. Using precomputed run masks consumed 6 KiB
of additional working RAM and increased late updates from 36 to 40 in
Transit Yard, so that trial stayed experimental.

The independent scalar row, point and depot oracles passed under
ASan/UBSan. Physical GBA SP pacing remains open.
