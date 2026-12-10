# Reusing complete movement fields

For an open-origin point route on a 128×128 map, the engine tries its
short-route certificate first. If that declines, the existing wide-map
memo may already hold the exact complete field for the requested goal.
Materialize that field through the normal route builder instead of
parking a duplicate partial search. Cache misses retain the current
prefix path. Logical route slots and map invalidation still belong to
the normal route builder.

A read-only 4,901-input Z7 capture saw 757 valid complete-field matches
among 4,269 cold requests. The certificate answers 448 of the matches
cheaply and retains priority. The other 309 matches cover 13 goals and
used 162 million cycles in the observed old path. The sanitizer oracle
compares every packed direction against the ordinary scalar flood and
covers anchor and delta hits, certificate priority and grid reset.

## Paired ARM replays

The paired construction-resume builds use release tree `63760f28`.
Only the Z10 cartridge changes. It adds eight linked ROM bytes, retains
the same EWRAM usage and keeps 352 spare IWRAM bytes after the existing
512-byte stack margin.

| Dense Z7 metric | Release | Candidate |
| --- | ---: | ---: |
| Mean guest cycles per input | 1,553,733 | 1,483,882 |
| p95 guest cycles | 2,551,122 | 2,364,605 |
| Peak guest cycles | 8,032,872 | 7,870,554 |
| Advancing updates per second | 10.721 | 11.226 |

All 4,901 advance and route counters and 72 whole-world and display
observations match. Both Z7 pause saves are byte-identical, and all
four self and cross-version fresh loads match at entry and after
30 updates. The active Blood Bath neutral and control samples
keep the same cycles, rendered pages and saved state. The two Z9
stages have identical elapsed cycles and all 115 observations match
through victory at frame 57,399 and a fresh Z10 handoff. The flank,
victory and readback journals are byte-identical.

One Z7 input takes about 802,000 more cycles. In an earlier paired
build the same exact field had been evicted in both lanes. The old
lane rebuilt it sooner. The candidate still held a full live copy
at that earlier input and had to materialize it again at the later
input. The complete direction hash and reached count match when both
lanes finally rebuild. Across those two earlier input stops the
candidate saved 7,585 cycles. The busiest sampled frame in the
combined tape is 2.02% cheaper. This is an emulator result.
