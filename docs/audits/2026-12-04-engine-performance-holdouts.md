# Engine performance holdouts

Three local trials used release tree `659f8032adb4`. Their outputs inform
the backlog. The release keeps its existing code for all three paths.
Cycle measurements come from mGBA.

## Contact mask repeated positions

The dense Z7 continuation, 4,901 ordinary inputs, drops from 1,560,279
to 1,548,279 mean guest cycles. All 4,901 frame and route counters and
72 sampled worlds and displayed pages match. The active Z10 Blood Bath
holdout instead costs 0.66% more over 256 neutral inputs. Across 8,468
matched mask calls, the measured kernel cost increases 15.61%. Of
45,059 active eligible descriptors, none repeat the same position and
unit type. The sampled dense Z7 cuts have 16,419 repeats.

A two-node probe in the mover's bucket identifies 56.7% of the sampled
dense repeats and admits none of the active calls. Measure the probe's
own cost and verify both scenarios before enabling it. The first
unrestricted reuse experiment exceeded the Terran IWRAM guard. The
Z10-scoped experiment leaves 232 bytes beyond the existing stack margin.

## Transport cleanup roster

With quiet Bunker cargo, a small temporary roster cuts the after-orders
helper by 22.9% and the full sampled window by 0.55%. In the active
Norad II flying-cargo holdout, the helper costs 8.52% more across 946
calls. The 919-input run through disembarking increases mean guest
cycles by 0.21%. The 48 sampled worlds, cargo assignments, both bitmap
pages, palette and display match. Paused and reloaded saves are
byte-identical. The existing activity flag does not distinguish a
grounded Bunker from flying cargo. Qualify any cheaper existing
eligibility check at both calls before trying this roster again.

## Halfword terrain DMA

The halfword path reproduces reference pixels at two-byte offsets in
synthetic and prepared tests. Three 320-input active camera sweeps
have zero eligible partial transfers because horizontal offsets already
align to four pixels. The P10 Blood Bath warm and cold means change by
about +0.003% and dense Z7 is flat. Reconsider this only if the camera
alignment changes as part of a separately measured input or display
improvement.

The local `qualification-20261204` evidence folders preserve compact
scripts, source patches, timing and outcome summaries for these trials.

## Single ready defense query

A separate trial on release tree `3031c0c4` runs the scalar target
query when at most one defense is ready. The 4,901-input Z7 mean
saves 0.096%. The sampled gameplay world and both stored pages match.
Two samples select the other completed page. The Z9 victory and save
continuation match, while mean flank and diversion time increase
0.044% and 0.056%. The trial stays out.

An exact entry breakpoint finds nine ready queries at each sampled
Z7 update. The order-phase collision index is invalidated before
mission and production writes and excludes actors that the defense
index considers. A subsequent reuse proposal needs to account for
both the latest mutations and those different eligibility rules.
