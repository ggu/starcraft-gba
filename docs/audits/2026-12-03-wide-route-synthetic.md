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
on a host. Before choosing a layout, measure target cycles for hits,
rejected packets and cold fills across goal streams with different reuse
and grid-change rates. The synthetic fixtures ship with the existing
cache limits.
