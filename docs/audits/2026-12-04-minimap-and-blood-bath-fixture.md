# Minimap visibility and the Blood Bath resource fixture

A cold ares boot opened Blood Bath using ordinary controller inputs. The
first complete gameplay actor sample was native tick 1, at frontend step
5,644. It contains 56 neutral mineral fields and four geysers. The 56
fields use source types 176, 177 and 178, with counts of 19, 17 and 20.
The mineral amounts are 1,500 for 32 fields and 3,000 for 24. Each geyser
contains 10,000 gas.

After applying the existing half-scale coordinate conversion, the mineral
rows match the two prepared Blood Bath headers by coordinate, amount and
style. The capture completed with zero guest writes, valid artifact
digests and no actor link faults. The manifest digest is
`d0ca49018217bfc3c88b779cda4d4738ea68abbbe1c706891bab6f4c2484cf15`.

The split-cartridge fixture previously required the obsolete 32-patch
pack. It now checks the 56-patch source distribution and every mineral
row at launch, then rechecks coordinates and amounts after an ordinary
pause save and HOME reload. The test covers both maps, all three human
races and one to three AI seats on each race cartridge.

## Minimap visibility

Both minimap actor passes already reject enemy coordinates outside the
active world. The world dimensions are exactly the map tile counts
times 16. After the bounds check, read visibility through the same
tile accessor as the general visibility query. Other callers retain
their existing bounds behavior, including the signed behavior near
the left and top edges.

An initial physical-button mGBA trial on the prior release compared
Protoss against three CPUs, starting from the same opening and saving
after 9,000 updates. Across 60 continuation updates on each map,
uninterrupted mean guest cycles fell from 732,572 to 721,372 on Blood
Bath, and from 738,962 to 729,689 on Outpost. Separate cold continuations
showed similar reductions. Both complete display pages, the palette,
display control, sampled game state and SRAM matched.

The Blood Bath interval-39 instruction profile attributed 270,561 cycles
to rendering on the control and 259,480 on the trial. The number of
calls to the general visibility query fell from 174 to 17. This measures
guest loop timing in an emulator. Crowded matches still miss two
nominal frame periods, and physical GBA SP pacing remains open.

The initial local trial archive has SHA-256
`1b36bb75ce4c0bba457952cafdd39731bab68347a089549cc55b4a2c90fdaf33`.
