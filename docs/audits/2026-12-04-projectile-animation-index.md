# Projectile animation lookup in active battles

Indexed source VFX banks already record each image's animation span.
The projectile renderer now starts its Init, Death, and Flight scan
inside that span, avoiding a second binary search over the full bank.
Banks without the index retain the full-table search. The indexed path
reuses the existing tables and adds no runtime storage.

Three 256-update neutral continuations loaded the same earned Blood Bath
saves in fresh mGBA processes. The baseline uses source tree `6a6333cf`.

| Cartridge | Baseline mean cycles | Indexed mean cycles | Change | Baseline p95 | Indexed p95 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Terran | 1,520,234 | 1,511,487 | −0.58% | 1,736,881 | 1,726,960 |
| P10 | 1,210,434 | 1,203,763 | −0.55% | 1,384,662 | 1,381,834 |
| Z10 | 1,550,907 | 1,549,075 | −0.12% | 1,816,283 | 1,814,950 |

All 257 rendered backbuffer hashes per case match. Every 16 updates the
world, camera, visibility counts, both bitmap pages and palette also
match. On Z10, two observations catch a pending flip on one build and the
completed flip on the other. The flip orders agree again by the next
update. All three export unchanged SRAM. These measurements establish a
small emulator gain. Busy fights still exceed the two-VBlank budget.

Two other isolated trials stayed experimental. Reusing the small unrolled
ARM word compositor improves the P10 mean by 0.14% and leaves 172 bytes
of stack-safe IWRAM. Building the actor heap bottom-up has near-flat Z10
pacing and slows Terran from 14.52 to 14.45 updates/s, despite matching
sampled rendered pages, gameplay and SRAM.
