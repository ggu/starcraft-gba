# Reusing shaded terrain tiles

The soft-fog renderer shades whole explored terrain tiles with the
current 256-entry palette map. Tiles at different addresses can share a
slot and displace each other on alternate calls. In one 500-input Z7
census, the direct-mapped cache missed 3,488 of 6,140 lookups. A measured
miss took 4,044 guest cycles at the median. Four-way replacement reduced
the modeled misses to 3,017 with the same number of pixel slots. The
replacement cursor advances only on a miss. The aligned ROM shading
loop also unrolls the existing word lookup.

Terrain identity and palette invalidation still guard every reuse. The
asset-free raster test checks that colliding tiles retain separate
copies, including an unaligned source. The scalar comparison checks
every output byte. Existing terrain, clipping and palette tests cover
compositing and cache invalidation.

## Paired release checks

The mGBA comparisons use release tree `659f8032adb4`. In the 4,901-input
Z7 battle the 4,901 route and frame counters and 72 sampled worlds,
bitmap pairs, palettes and displayed pages match. Average drawing cost
falls from 412,796 to 404,094 guest cycles. Mean input cost decreases
from 1,560,279 to 1,551,601 and p95 falls from 2,556,825 to 2,548,527.
The sampled advancing rate rises from 10.676 to 10.736 updates per
second.

On the retained Z9 flank and diversion saves, both builds win at
frame 57,399 and cold-load the same victory. The 115 world and bitmap
pair checks match, as do both 32 KiB SRAM exports and the Z10 handoff.
At flank input 4,600 the builds show different pixels because they
select different completed pages. The displayed pixels match at the
neighboring inputs in an 18-input check. Flank guest cycles decrease
0.26% and diversion cycles are effectively unchanged.

Active Terran, Z10 and P10 neutral battle means are flat. Their
recorded-input checks match the rendered frames and save state. One
neutral P10 sample and one recorded-input sample per cartridge select
the other completed page at an input boundary. The normal Terran, Z10,
P10 and Showcase products use the shared cache. Z10 adds four bytes
of EWRAM, and the other three add eight. IWRAM endpoints stay the
same. Unified remains byte-identical.

The five prepared ROM guard checks pass. Ordinary inputs verify eight
Showcase scenes and three defeats, 54 Custom Game launch/save/reload
cases, 72 named-seat continuations and 30 earned campaign result
reloads. The result reloads cover chapter handoff and retained SRAM.
Physical GBA pacing remains to be measured.
