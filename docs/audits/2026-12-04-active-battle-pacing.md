# Active Blood Bath pacing

The passive three-CPU test gives a sustained simulation workload.
A separate active battle test measures combat and the cost of drawing
visible enemies. It uses the cartridge's normal inputs and the save
written through START and B.

`capture-battle` exports a checkpoint from a validated full-match trace
even when that trace ends in a defeat. It replays the input prefix in
mGBA, verifies the lobby, world checks and battle viewport, and exports
the game's SRAM. A fresh HOME load must restore the same gameplay
fingerprint and SRAM. The continued controls must reach the recorded
resume check.

```sh
python3 tools/sc64_custom_full_match.py capture-battle \
  --trace "$TRACE" --rom "$ROM" --elf "$ELF" --runner "$RUNNER" --output battle
python3 tools/sc64_custom_full_match.py pace \
  --trace "$TRACE" --save battle/pause.sav --rom "$ROM" --elf "$ELF" \
  --runner "$RUNNER" --updates 256 --video --output pacing
```

Use a new output directory for each command. The ROM and ELF must come
from the same build. Use the same trace and saved checkpoint for a paired
timing comparison. The capture viewport count uses unit positions in the
field rectangle. Confirm fog visibility separately before attributing
raster costs to hostile units.

## Current cartridge baselines

Source tree `85786749` on commit `a5ff7d80`. The table measures 256
recorded-control updates after each fresh HOME load. The rate is guest
loop updates per second in mGBA. Bitmap changes count changes in the
displayed Mode 4 colors at update boundaries.

| Cartridge and opponents | Saved game frame | Prefix checks | Mean guest cycles | Loop updates/s | Bitmap changes/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| Terran vs Zerg, Protoss, Terran | 11,320 | 106 | 1,155,449 | 14.52 | 14.24 |
| Z10 vs three Zerg | 16,992 | 175 | 1,390,452 | 12.07 | 11.50 |
| P10 vs Terran and Zerg | 8,969 | 77 | 1,065,814 | 15.74 | 15.43 |

All three pause journals re-export byte for byte through a cold load.
The timed windows match five, six and three subsequent world checks,
respectively. The input traces eventually end in defeats. Separate
Terran Blood Bath runs versus Zerg and versus Protoss and Zerg reach
victory with matching uninterrupted and fresh-load world checks and
victory saves.

A separate neutral continuation of the P10 checkpoint averages
1,210,434 cycles across 256 updates with 13–15 hostile unit centers on
fog-visible terrain in the viewport at the sampled cuts. Eight spaced
profiles match the unprofiled intervals and all 17 sampled state and
display cuts. Mean inclusive drawing costs are 680,163 cycles in
`game_render` and 459,350 in depth-ordered actor drawing. The largest
measured self costs include the byte-sprite blitter at 132,377 cycles,
the mapped blitter at 52,759 and tracer drawing at 51,888. The P10
trace, SRAM and compact profile are retained locally in
`visible-hostile-p10-85786749.tar.gz`.

A read-only breakpoint census records 236 byte-sprite calls and 3,682
clipped rows at the eight profiled cuts. Every source pointer is in
cartridge ROM. Forty-two source, dimensions and horizontal-phase
combinations recur across sampled updates and account for 149 of the
236 calls. About half the clipped rows start with matching source and
destination parity. Use the census to bound the cost and memory of
reusing packed rows, then measure the effect with the same gameplay and
display checks. The counts describe submitted extents including
transparent pixels. The local receipt is
`visible-p10-byte-sprite-census-85786749.tar.gz`.

## Experimental changes

A per-orders Bunker live-slot roster raises the passive continuation
mean by 1.22% and is effectively flat in the visible battle. Compiling
the mapped blitter for ARM in ROM raises the visible-battle mean by
2.07%. An inline odd-source byte-sprite quad loop saves 0.99% in the
visible P10 battle but exceeds Terran's IWRAM guard. The ROM helper
passes those memory guards and raises the same P10 mean by 8.17%.
These measurements leave sprite and effect rendering as the priority.
Use the active checkpoints for further changes. GBA SP timing remains
open.
