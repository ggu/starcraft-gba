# RAM fills and dense Frontier save resumes

The first simulation update after continuing a full-pool Stone Gardens
free-for-all rebuilt collision buckets, target lists, and the walkability
grid. The existing byte-at-a-time fills were a large part of that work.
The shared `memset` now aligns the destination and fills words when the
entire range is inside EWRAM or IWRAM. Prefixes, tails, SRAM, and other
regions use byte stores. The larger routine executes from ROM so the
late Terran cartridge can retain its IWRAM stack margin.

The Frontier walkability rebuild also tests a 3×3 neighborhood of tiles
for each building's 18-pixel collision footprint. A tile center two tiles
away on either axis lies at least 24 pixels away. The squared-distance
test and blocked cells are unchanged. An exhaustive sub-tile check
compared all 256 position phases against the previous larger scan.

## ARM memory check

A standalone ARM witness used the freestanding routines in mGBA. It
verified 5,632 cases across EWRAM, IWRAM, and emulated SRAM with multiple
fill values, alignments, lengths, edge canaries, and returned pointers.

| Destination | Bytes | Prior cycles | New cycles |
| --- | ---: | ---: | ---: |
| EWRAM | 4,096 | 57,432 | 6,101 |
| IWRAM | 4,096 | 57,551 | 3,837 |
| SRAM | 256 | 6,488 | 6,572 |

The previous 4 KiB fills took 9.4 times as many EWRAM cycles and 15.0
times as many IWRAM cycles.

## Dense resume

The ordinary Bulwark title Continue path loaded the same existing SRAM.
The first advancing update saved 112,299 combined simulation and draw
cycles. The Continue loop itself still took seven VBlanks and finished
with less measured work. The 604 paired world and display observations
matched the old cartridge, including the restored first tick.

| Warm benchmark | Prior | Current |
| --- | ---: | ---: |
| First advancing tick update and draw cycles | 751,128 | 638,829 |
| Late updates over 604 inputs | 1 | 0 |
| VBlanks over 604 inputs | 1,209 | 1,208 |

The short probe embeds its prepared save. Both the cold-boot and warm-save
probes sustain two VBlanks per update through the measured window in
mGBA. [Handheld pacing guide](../FRONTIER-HANDHELD-PACING.md)

## Existing campaign profiles

The four prepared Terran, Zerg, Protoss, and Showcase releases linked
within their existing RAM guards. The Terran IWRAM endpoint remains
`0x03005d68` against its `0x03005d80` limit.

Ordinary-input ARM comparisons entered the three existing race campaign
openings. Each replay included 1,200 inputs after entry. All 39 gameplay,
displayed-page, paired bitmap and palette checkpoints matched. The
briefing-to-field entry consumed fewer guest cycles.

| Campaign opening | Prior entry cycles | New entry cycles | Reduction |
| --- | ---: | ---: | ---: |
| Terran first mission | 6,884,463 | 6,034,488 | 12.35% |
| Zerg first mission | 8,553,672 | 7,705,774 | 9.91% |
| Protoss first mission | 8,093,189 | 7,263,226 | 10.26% |

Post-entry running time changed by less than 0.05% across those three
openings. Dense legacy campaign pacing and physical GBA SP timing remain
open. [Dense movement profile](2026-11-26-post-facility-z7-profile.md)

The owned N64 cartridge independently reached a cold FlashRAM reload
with movement still active. [Native Wasteland save and resume](2026-12-04-native-wasteland-cold-resume.md)
