# Frontier visibility row spans

For each row intersecting a unit or base's sight circle, a small ROM
table gives the largest horizontal pixel offset inside the circle.
Tile centers in that interval are consecutive. Compute the inclusive
tile bounds once, clip them to the existing sight extent and mark the
row with byte stores at the edges and aligned word stores in the middle.
The existing 64-column grid is a byte array. The assembly uses an
arithmetic shift for the floor of signed tile coordinates.

The sanitizer oracle compares the actual circle painter with scalar
squared distances across 49,152 cases. It covers all sub-tile phases,
three sight radii, edges and slightly off-map coordinates. The oracle
begins with sentinel tiles to exercise preservation outside the circle.

| Complete mGBA replay | Mean simulation cycles, prior → new | Late updates | Worst VBlanks |
| --- | ---: | ---: | ---: |
| Transit Yard, three independent CPUs | 113,276 → 108,518 | 14 → 12 | 6 → 6 |
| Stone Gardens, three independent CPUs | 111,300 → 106,535 | 0 → 0 | 2 → 2 |
| Stone Gardens, three allied CPUs | 133,156 → 127,735 | 2 → 1 | 3 → 3 |

The measurement starts at input 100 on release b9187590 and the
visibility build. The recorded setup and terminal ticks match. A late
update spans more than two VBlanks. The Foundry build adds 476 bytes
of program text. Both ELF links use 67,724 bytes of BSS.

A separate four-entry cache for evicted exact detour results shortened
Transit Yard inputs 6,464 and 6,525, but moved other updates beyond the
presentation window. Its 14-to-15 increase in late updates leaves it
experimental. The two longest stalls still occur in Transit Yard.
Physical GBA SP timing remains open.
