# Frontier frame pacing and packed route queue

The mGBA physical-button runner replayed the winning three-CPU matches
from the December 3 Frontier package. It read the last presented VBlank
epoch at each input boundary. The table uses gameplay updates from
input 100 through the final gameplay frame and includes each update
whose ending screen is gameplay.

The stock Transit Yard match peaked at 16 VBlanks (267.9 ms) at input
12,196, world tick 12,031. Simulation took 4,321,200 cycles and drawing
took 200,278. A separate diagnostic replay attributed 4,203,618 cycles
to eleven point-route calls at the same input. The diagnostic replays
matched the base screen and simulation frame at every input and ended
on the same victory ticks. Depot queries and map rebuilds contributed
little to the mean cost of slow updates.

Pack each 64×64 Frontier queue entry as a cell, the first-step direction,
and a root bit. The search still visits neighbors right, left, down and
up. Point and depot routing use the same encoding. The linker reports
8,192 bytes less BSS and 240 bytes more ROM text for Foundry.

| Match | Updates | More than two VBlanks, stock → packed | Worst VBlanks, stock → packed | Updates/s, stock → packed |
| --- | ---: | ---: | ---: | ---: |
| Transit Yard, three independent CPUs | 14,823 | 439 → 323 | 16 → 14 | 29.276 → 29.418 |
| Stone Gardens, three independent CPUs | 13,974 | 45 → 36 | 5 → 4 | 29.807 → 29.820 |
| Stone Gardens, three allied CPUs | 15,662 | 358 → 341 | 8 → 8 | 29.446 → 29.483 |

Both versions reached the same result ticks and matched every input's
screen and simulation tick. All 174 sampled world states, palettes and
both framebuffer pages matched. At Transit Yard input 9,363, the two
builds exported identical SRAM. Each loaded the other's journal in a
fresh process and matched the initial world and the next 120 updates.
The independent sanitizer oracle exercises
point and depot routing on authored and randomized grids, with blocked
starts, bounded edges, pixel placement, topology changes and generation
rollover. The separate cartridge and legacy host tests also passed.

A single reverse-distance field admitted after a costly forward
query improved the Stone Gardens profiles, but increased late updates
on Transit Yard from 439 to 961 and increased the longest interval
from 16 to 17 VBlanks. It remains outside the release source. Future
reuse work should account for how frequently closely spaced but distinct
goals evict one another. Physical GBA SP timing remains open.
