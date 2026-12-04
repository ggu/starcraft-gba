# Frontier world and HUD rendering

Frontier draws the world in rows 12–119. The resource band fills rows
0–11, and the divider and command panel fill rows 120–159. Each gameplay
frame selects its backbuffer and clears the world with one DMA fill.
The HUD paints the other rows during its normal draw. Title screens
use a full clear, and pause and result panels draw over the completed
field and HUD. The divider uses a single row fill. The minimap raster
has word alignment for the existing framebuffer blitter.

This applies to Foundry, Rovers, Bulwark, and the standalone Frontier
skirmish cartridge. The three faction cartridge images are 128 KiB.
They retain at least 2,616 bytes before the linker's IWRAM reserve
limit and 186,148 bytes before its EWRAM limit.

## Emulator outcomes

Paired Foundry runs used the same controller inputs on release
`43fdc01c` and the render candidate. A late gameplay update takes more
than two VBlanks to present.

| Skirmish | Measured gameplay updates | Mean draw cycles | Late updates |
| --- | ---: | ---: | ---: |
| Transit Yard, three CPUs | 14,823 | 270,151 → 254,393 | 0 → 0 |
| Stone Gardens, three CPUs | 13,974 | 252,266 → 236,510 | 0 → 0 |
| Stone Gardens Team, three CPUs | 15,662 | 262,459 → 246,704 | 0 → 0 |
| Transit Yard Team, three CPUs | 22,465 | 289,735 → 273,982 | 2 → 0 |

The two late updates in the Transit Yard Team replay previously took
three VBlanks each. They now fit within the two-VBlank budget, as do
all 66,924 gameplay updates in these four runs. The published replay
suite runs all 14 matches against each of the three faction cartridges.
Physical GBA SP pacing remains open.

## Pixel and save checks

The host test fills the next backbuffer with a contrasting color and
compares every pixel with the original full-clear draw. It checks 24
frames across both maps, all four screens, and three camera locations.
It also passes with viewport clipping enabled. The minimap and terrain
tests retain their scalar comparisons.

Three-CPU Team saves on both maps are byte-identical before and after
the change on each faction cartridge. Twelve fresh emulator launches
load a save from the opposite build. The 726 continuation samples and
42 visible display checkpoints match.
