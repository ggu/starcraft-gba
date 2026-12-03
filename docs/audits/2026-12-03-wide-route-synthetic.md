# Synthetic wide route cache benchmark

Run `make bench-sc64-wide-point-memo`. It generates four 128×128 grids and
makes 384 route field requests on each. The first three layouts request
goals in groups with occasional repeats. The winding lane repeatedly
visits nine close goals. The benchmark rebuilds the grid every 64
requests, and it moves the gates on the third layout at each rebuild.

The benchmark compares every packed direction and reachable-cell count
with an independent scalar breadth-first search before collecting process
CPU time in separate uncached and cached passes. The packed-result check
also verifies the guard bytes and the obstacle grid. The normal test
now checks that reconstructing a resident packet leaves the memo
bookkeeping and packet storage intact for all four destination alignments.

| Layout | Released cache hits | 12 descriptors, same memory | 16 descriptors, larger pool |
| --- | ---: | ---: | ---: |
| Open | 36 | 72 | 72 |
| Corridors | 36 | 72 | 72 |
| Moving gates | 36 | 60 | 72 |
| Winding lane | 330 | 330 | 330 |

The released layout has eight descriptors, a 1,536-byte pool and a
384-byte limit per packet. Twelve descriptors with a 1,504-byte pool
keep the total allocation at 7,756 bytes. Sixteen descriptors with a
4,096-byte pool use 10,380 bytes. A trial that increased just the pool
to 4,096 bytes kept the released hit counts. A 1,024-byte packet limit
and 7,680-byte pool with 16 descriptors kept the larger-pool hit counts
and used 13,964 bytes.

The timings measure the route kernel and regularly scheduled rebuilds
on a host. The synthetic fixtures ship with the existing cache limits.

## ARM7TDMI result

A target probe compiled both layouts with arm-none-eabi-gcc at `-O2`.
It used the GBA cascaded timers in mGBA 0.10.5 to sum the cycles spent
inside each of the 384 cache lookups and their dependent route fills.
Grid rebuild, hit bookkeeping and result verification took place outside
the timed sections. After every lookup it independently ran the uncached
linear flood on the same grid and compared all 6,144 packed direction
bytes and the reachable-cell count. All 3,072 comparisons matched.

| Layout | Eight descriptors | Twelve descriptors | Cycle reduction |
| --- | ---: | ---: | ---: |
| Open | 407,412,796 | 366,644,848 | 10.01% |
| Corridors | 371,368,728 | 334,075,572 | 10.04% |
| Moving gates | 389,045,515 | 362,993,688 | 6.70% |
| Winding lane | 59,428,864 | 59,428,864 | 0.00% |

Both probes allocated 7,756 bytes to the cache and had the same EWRAM
end address. The comparison measures a synthetic kernel workload.
A second probe alternated four destination alignments and added an
all-distinct goal stream and a grid rebuilt every four requests. All
4,608 additional route comparisons matched. In the two new layouts,
the capacity change tied cycle for cycle. In the original layouts the
unaligned probe saved 6.93–10.22% on three and tied on the winding
lane. A mixed workload through the gameplay dispatcher would establish
how much this change saves in real play.

The local qualification archives `wide-route-synthetic-arm-holdout.tar.gz`
and `wide-route-synthetic-arm.tar.gz`
record the probe source, build and observer commands, hashes and results.
