# Frontier minimap and resource band

The original Frontier minimap still samples the 24 center coordinates
on each axis of the 64-tile map. Two half-rows have matching sample
offsets. Read each half-row at fixed offsets, apply the same
visible, explored, and hidden palette indices, then store four
pixels per word. The gather runs in IWRAM and calls the existing
opaque blitter for clipping and the odd screen origin.

During ordinary play, each video page records the four displayed
resource and supply values and its full-clear generation. When the
displayed page has a current band for the same values, copy its
first 12 rows to the backbuffer after drawing the world. Otherwise,
draw the resource band normally. Title clears advance the page
generation. Pause and result invalidate the band for future reuse.

The three faction cartridges and standalone Frontier skirmish share
the resource-band change. The faction cartridges use the fast minimap
gather. The Foundry build uses 560 more bytes of IWRAM and 48 more
bytes of BSS, with 2,056 bytes before the IWRAM linker guard. The
three faction ROM images remain 128 KiB.

## Paired replay timing

The same ordinary Foundry button tapes ran on release `9ee26f89`
and the candidate. Every one of the 66,924 gameplay updates presented
within two VBlanks in the candidate.

| Three-CPU skirmish | Previous mean draw cycles | Candidate mean draw cycles |
| --- | ---: | ---: |
| Transit Yard free-for-all | 254,393 | 224,724 |
| Stone Gardens free-for-all | 236,510 | 206,870 |
| Stone Gardens Team | 246,704 | 217,052 |
| Transit Yard Team | 273,982 | 244,303 |

World state, both framebuffer pages, display selection and palette
matched across 249 checkpoints. The sanitizer oracle compares
visible and explored sample colors across clipped and aligned
origins. The whole-frame test compares four repeated frames per
camera and screen transition with a full redraw, including
poisoned pages, changing resources, title, pause, and result.

Saves on both maps match byte-for-byte on all three cartridges.
Twelve fresh cross-build loads reproduce 726 simulation boundaries
and 42 visible frame checkpoints. Physical GBA SP pacing remains
open.
