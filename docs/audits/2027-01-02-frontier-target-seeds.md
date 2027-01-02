# Frontier target seeds

At release `6e036bf9`, the nearest-target scan is the largest function in
the Frontier battle updates. In the full melee it takes 69,933 of 210,611
`game_update` cycles per update. It visits about 555 candidates across 46
queries. In the free-for-all, 94% of the visited candidates fail the
horizontal test because they stand in a sector at the edge of the range.

## Change

Only `frontier_target_grid_find` in `starcraft/frontier_target_query.h`
changes.

- Each query first tests the winner of an earlier query by the same owner
  from a nearby 32-pixel sector. This seed gives the scan a close distance
  bound. In the melee it holds for 38 of the 39 queries per update that find
  a target.
- A seed must be in the current candidate mask and pass the same range, life
  and visibility tests as any other candidate. Any actor slot, 0 to 127,
  therefore gives the same answer. Entries start at zero and only winning
  slots are stored. The scan does not check for larger values, which would
  index past the mask. Grid changes, loads and resets do not clear seeds,
  and saves do not hold them.
- The bound is inclusive and a tie needs a lower slot, so the lowest slot
  still wins equal distances.
- One squared axis can reject a candidate before its other fields are read.
- The scan steps through mask bits without a multiply and a ROM table, and
  returns at once when no hostile actor is in the rectangle.

## Emulated ARM cycles

The dense benchmark tool and tapes from the open Frontier performance stack
(#1063, `ad799fd1`) ran both Foundry cartridges in mGBA 0.10.5 from the title
screen. Busy is all main-loop work except the VBlank wait. The deadline is
two VBlanks, 561,792 cycles. p95 uses nearest rank.

| Window (updates) | Measure | Mean | p95 | Max | Over deadline |
| --- | --- | ---: | ---: | ---: | ---: |
| Full melee (201) | update | 210,611 → 194,597 | 259,408 → 236,727 | 301,190 → 280,587 | |
| | busy | 465,976 → 449,962 | 548,612 → 524,845 | 594,018 → 570,881 | 6 → 1 |
| Free-for-all (604) | update | 211,476 → 200,902 | 232,378 → 221,572 | 282,884 → 272,298 | |
| | busy | 463,663 → 453,089 | 513,054 → 502,227 | 576,268 → 565,688 | 2 → 1 |
| Crowded routes (615) | update | 138,521 → 135,784 | 171,876 → 169,102 | 202,661 → 199,871 | |
| | busy | 391,047 → 388,310 | 434,881 → 431,951 | 455,798 → 452,960 | 0 → 0 |
| Mass move (601) | update | 152,115 → 151,418 | 168,038 → 167,348 | 395,686 → 395,048 | |
| | busy | 281,466 → 280,768 | 307,505 → 306,807 | 544,596 → 543,958 | 0 → 0 |
| Worker economy (601) | update | 64,687 → 64,298 | 76,376 → 75,996 | 111,766 → 111,440 | |
| | busy | 229,281 → 228,892 | 273,673 → 273,293 | 298,757 → 298,757 | 0 → 0 |

No update is slower in four of the windows. In crowded routes 13 of 615 are
slower, by at most 2,005 cycles (1.1% of that update), when a few isolated
candidates gain nothing from the seed.

Both builds already present every page of these windows at two VBlanks,
because the flip can still finish inside the VBlank. The change adds margin.
It does not raise the measured frame rate. Rovers and Bulwark give the same
figures in the full melee and the free-for-all.

## Equality and memory

All 2,622 updates match in each of 174 shared RAM objects, in the presented
page, in the displayed frame and in the exported SRAM. The Rovers and Bulwark
runs match too. The default ROM is byte-identical to the release.

Foundry IWRAM grows by 344 bytes and ends 112 bytes before the link guard.
EWRAM grows by 64 bytes. ROM text shrinks by 32 bytes. The lowest stack
pointer in each window is unchanged.

`test-frontier-target-grid` now repeats 1,024 crowded queries with each of
the 128 valid seeds and compares every answer with the original scan.

## Limits

These are emulator cycles. No physical GBA was timed. #1063 rewrites the
same function around a position mirror in IWRAM, so the two need a merge by
hand and a new measurement.
