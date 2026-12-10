# Frontier terrain and command-panel rendering

The terrain pass paints the 240×108 world band before drawing units and
other map objects. Adjacent bands with one color share a single fill.
For a band with multiple colors, the renderer packs one scanline and
copies it to every row of that band. Visible obstacle tiles keep their
two original line segments. Each world pixel receives its background
without a separate clearing pass.

The command panel can reuse the displayed page when the values it
shows and the page's full-clear generation match. The renderer copies
all 40 command rows into the backbuffer, then repaints the minimap.
The original draw handles a changed command, selection, production
queue, or other displayed value. Title clears, pause and result
overlays, and minimap markers outside the panel prevent stale reuse.

The four original Frontier builds share these changes. The faction
cartridges remain 128 KiB each. Foundry adds 176 bytes of IWRAM and
160 bytes of BSS, leaving 1,880 bytes before the IWRAM reserve guard.
The packed terrain helper uses a 288-byte stack frame.

## Stress replays

The two new mixed Team tapes use ordinary buttons and all three allied
CPU factions at once. The player chooses Foundry in each case.

| Map | Allied CPU seat order | Winning tick |
| --- | --- | ---: |
| Stone Gardens | Bulwark, Rovers, Foundry | 23,321 |
| Transit Yard | Bulwark, Foundry, Rovers | 27,735 |

Two fresh-boot checks per faction cartridge use the complete mixed
tapes and verify each match continues without a restart. The checked-in
suite includes 16 complete matches and checks the setup and terminal
tick on Foundry, Rovers, and Bulwark.

## Paired pacing

The Foundry candidate and release `6dbb8c72` use the same button input.
A late gameplay update takes more than two VBlanks to present.

| Three-CPU skirmish | Previous mean draw cycles | Candidate mean draw cycles | Late updates |
| --- | ---: | ---: | ---: |
| Stone Gardens mixed Team | 266,151 | 207,080 | 416 → 24 |
| Transit Yard mixed Team | 259,730 | 195,668 | 435 → 7 |
| Stone Gardens free-for-all | 206,870 | 155,178 | 0 → 0 |
| Transit Yard free-for-all | 224,724 | 169,839 | 0 → 0 |
| Stone Gardens Team | 217,052 | 163,194 | 0 → 0 |
| Transit Yard Team | 244,303 | 181,166 | 0 → 0 |

The mixed matches average 29.85 and 29.86 updates per second in mGBA.
The remaining late updates present in three VBlanks.

## Pixel coverage

The terrain oracle compares the packed pass with the scalar painter
at every horizontal pixel phase across both maps with varying fog.
The whole-frame check compares against a full redraw over poisoned
video pages. The command oracle exercises branch-dependent inputs,
including a wrapped production queue, affordability, construction,
research, and a minimap marker outside its nominal panel.

Physical GBA SP pacing remains open.
