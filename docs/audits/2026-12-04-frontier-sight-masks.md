# Frontier sight masks and full-pool pacing

The Frontier engine samples distance at tile centers for the current
visibility map. The renderer and targeting paths read the resulting byte grid. The update now looks up a row mask for each of the 256 pixel
positions within a tile and merges the rows into the packed visibility
union. Map-edge clipping occurs once per footprint. A footprint crossing
the 32-column boundary writes both words of each affected row. The explored
grid still uses the existing tile-centered shapes and remembers prior
exploration.

Building a cartridge generates the masks for radii 56, 72, and 112 from
the same inclusive squared-distance rule. The tables use 16,896 ROM bytes.
All four Frontier play ROMs fit in 128 KiB. The faction builds end IWRAM at
`0x03005158`, 168 bytes below the link guard. The new stamp grows IWRAM
by 112 bytes and the linked EWRAM endpoints match the previous build.
The asset-free default demo reproduces its previous ROM hash.

The committed visibility test covers 49,152 single-circle cases and 65
successive unions. A separate ASan and UBSan oracle matched the previous
tile and radius clipping equations in 4,915,200 integer-position cases,
including seeded overlapping visibility.

## Dense ordinary-input replays

The Stone Gardens free-for-all reaches the 96-unit limit. The replay uses
the same ordinary button tape on each faction cartridge. All 5,457 sampled
updates across the nine paired windows present within two VBlanks in
mGBA. Gameplay state, AI state, both framebuffer pages, palette, and
display control match the previous release at every sampled input.

| Scenario | Inputs per cartridge | Prior mean simulation cycles | New mean simulation cycles | Prior late updates | New late updates |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stone Gardens free-for-all | 604 | 268,081 | 249,762 | 2 | 0 |
| Stone Gardens Team | 600 | 236,454 | 219,666 | 0 | 0 |
| Transit Yard Team | 615 | 172,986 | 154,964 | 0 | 0 |

Mean draw time changes by at most four cycles across these windows.

The prior free-for-all misses were at ticks 24,081 and 24,357. On the exact
previous ROM, the presentation gate was about 7,500 cycles late at the end
of the first four-update sequence. At the second miss, the preceding
update had already used most of the available VBlank window and the
following update arrived about 34,100 cycles late. Reducing recurring
visibility work removes both crossings.

## Handheld probe

The cold probe completes 604 sampled inputs in 1,208 VBlanks. The short
warm probe takes 1,209 VBlanks, with a single longer interval on the first
update after loading the dense snapshot. That update spent 751,128 cycles
in simulation and drawing with a fresh VBlank phase. All 604 world-state
digests match between the cold and warm probes.

Both probes were verified in mGBA. Physical GBA SP timing remains open.
[Handheld pacing guide](../FRONTIER-HANDHELD-PACING.md)

The campaign and skirmish modes use the same Frontier sight code. The
separate imported-profile comparison uses the project's existing N64
reference fixtures. [Cold-boot N64 defeat observation](2026-12-04-native-blood-bath-cold-defeat.md)
