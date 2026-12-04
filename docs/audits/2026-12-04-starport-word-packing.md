# Packed completed Starport

The completed Starport now uses the existing four-phase Mode 4 word
compositor on Terran, Z10, P10 and Showcase. Each bank uses the same
Terran building list. The byte fallback remains available for unselected
frames and renderers without word packing. The 32 MiB ROM sizes and RAM
use are unchanged. Linked text grows by 24,656–26,832 bytes per profile.
Unified is byte-identical.

## Paired active Blood Bath replays

Both builds used identical ordinary-input battle saves. The baseline is
source tree `25a5d194` from `e957d877`. Each neutral run measures 256
updates after a fresh HOME load.

| Cartridge | Before, mean guest cycles | After, mean guest cycles | Change | p95 before | p95 after |
| --- | ---: | ---: | ---: | ---: | ---: |
| Terran | 1,511,487 | 1,511,485 | effectively flat | 1,726,960 | 1,726,965 |
| P10 | 1,203,763 | 1,184,519 | −1.60% | 1,381,834 | 1,363,082 |
| Z10 | 1,549,075 | 1,549,075 | 0.00% | 1,814,950 | 1,814,950 |

All three neutral runs re-export identical SRAM. They match world state,
camera, visible hostile counts, both framebuffer pages and palette at
17 sampled updates each. Across neutral and recorded-control runs, all
1,542 completed backbuffer frames match. The P10 neutral run has one
input boundary on opposite sides of a pending VBlank flip. The Terran
recorded-control run has two such boundaries. The completed frames and
flip counts match. In the recorded-control P10 run, the overall rate
moves from 15.74 to 15.77 updates per second. Busy battles still exceed
two VBlanks, and physical GBA SP timing remains open.

## Coverage and next experiments

Seven building pixel runs compare the packed blitter to the byte blitter
at four horizontal phases and multiple screen and scene clip edges. They
cover 6,960 comparisons across the current and retained bank choices,
plus a byte fallback check in each run. Ordinary Showcase input passes
all eight scenes and three timed defeats. Thirty previously earned
campaign victories restore the same handoffs or ending on a fresh load.

A prototype that bounds each byte sprite row by its first and last color
reduces the visited span by 38.1% for the trial Marine and Zealot frames,
but raises total P10 replay cycles by 3.75% with the extra compositor in
ROM. It stays off. Exact visibility and drawing work in wider battles
remain the priority.
