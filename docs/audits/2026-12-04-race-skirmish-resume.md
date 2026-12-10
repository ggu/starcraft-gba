# Current race cartridge skirmish saves and result checks

The prepared source tree `15830cf71386174edc54f8c30503ffe51e22c03a`
was published in [#1036](https://github.com/ggu/starcraft-gba/pull/1036).
Tests used the Terran, Z10 and P10 cartridges with their normal flags.

## Three CPU skirmish continuation

Six ordinary-button matches opened Outpost and Blood Bath with three
independently chosen CPU races. The human player remained idle during
the match. At frame 9,001, Start and B wrote a normal pause save.
Loading from HOME in a new mGBA process reproduced the sampled entity
and economy state, lobby settings and game mode. Sampled state also
matched on the next update and at frame 9,061. The load left the 32 KiB
SRAM file byte-identical.

| Cartridge | Map | Live units | Live buildings | Cycles/update, uninterrupted | Cycles/update, restored |
| --- | --- | ---: | ---: | ---: | ---: |
| Terran | Outpost | 80 | 45 | 567,787 | 585,448 |
| Terran | Blood Bath | 110 | 32 | 615,123 | 618,374 |
| Z10 | Outpost | 78 | 50 | 648,589 | 646,616 |
| Z10 | Blood Bath | 122 | 38 | 625,518 | 618,047 |
| P10 | Outpost | 85 | 46 | 738,964 | 737,322 |
| P10 | Blood Bath | 130 | 32 | 732,572 | 726,348 |

The timing columns are means over 60 updates and include presentation
waits. The two-VBlank budget is roughly 562,000 guest cycles. These
samples leave dense skirmish pacing open. The test hashes selected
persisted actor and economy fields. Fog, pending impacts, path caches,
audio and the displayed page remain outside this comparison.

The local supplement `current-race-skirmish-save-15830cf` retains the
physical-button harness, reproduction commands and per-case ROM, ELF,
runner and SRAM digests. Its checksum manifest has SHA-256
`65b0f185fd92db79c35262ed5699c69bb51101f37aec73d98b3a04f27e165d4b`.

## Pending impact saves

Z10 and P10 already enable expanded queues in their normal builds.
The current Z10 ASan/UBSan packed-journal check round-trips 9–32
pending impacts. The earlier ordinary-input and cold-load cases are
recorded in [the impact journal audit](../IMPACT-EVENTS.md).
[#818](https://github.com/ggu/starcraft-gba/pull/818) overlaps that
shipped work. The original live Z10 chapter-three tape still needs
recovery for a new current-revision replay.

## Blood Bath result boundary

A fresh Z10 cold start on Blood Bath Melee used Zerg against Protoss,
Terran and Terran. Ordinary inputs started the match and the human
remained idle. At frame 11,535 the only human Hatchery had 19 HP.
At 11,536 the building was gone and defeat was published. Four Drones
and an Overlord remained alive under human ownership in both observed
frames. The published outcome agrees with the final-building rule.

In an earlier ordinary-input N64 Free for All, a withdrawn SCV changed
to neutral at the same step that the last Terran building left the
census and defeat published. An independent N64 Zerg defeat showed
neutral larvae after defeat. The GBA Melee run uses a different
starting layout and surviving roster. Compare ownership across the
same survivor categories before broadening the transfer rules.
[Native human survivor transfer](2026-11-21-blood-bath-live-results.md#ordinary-human-survivor-transfer)

An archived one-CPU N64 Zerg win also records the opposing census at
zero and CPU defeat at tick 16,804, then human victory at tick 16,835.
Those watches omit the actor bank. Both archived machine states are
already beyond the CPU retirement boundary and show no living mobile
opponent or neutral mobile survivor. Recover the earlier authenticated
input chain or record a new ordinary route with a surviving CPU actor.

The local GBA observation in `frontier-outcome-zerg-pair` has SHA-256
`3f2c6840e14302f043716f2497eac334ff90541ed0910aa4ef5b495fa5cf9131`.

## Frontier checkpoint rollback

The optional checkpoint build saves one active position in each of the
30 authored Frontier chapters and reloads every position into a fresh
mGBA process. Both logical skirmish records survive. In a separate
rollback test, two actual checkpoint writes fill both banks for each
faction. A conversion tool reconstructs the legacy match layout on a
new SRAM copy. Both reconstructed match headers and bodies and both
progress records match the originals. The exact released Foundry,
Rovers and Bulwark builds cold-load the latest record at frame 93 and
fall back to frame 42 after corruption. Sampled state then matches
each original journal over 60 updates. Extend live late-combat coverage
and verify actual GBA SP SRAM before enabling checkpoints by default.

The local checkpoint and rollback supplements retain the opt-in patch,
converter, button tapes and receipts. The rollback archive has SHA-256
`7f98d706ee977b8d4debea05eaa6264f23f5da6e8b820839f3bceda1046482ee`.

## Dense Z7 routing follow-up

Four inputs from the recovered wide battle replay report zero new
route builds but spend time resuming existing route prefixes. The
sampled mean exclusive cost is 182,569 cycles for the resume and
141,613 cycles for uncached contact-mask queries. For the same
400-input battle window, keeping contact coordinates and row bases
in locals increases total cycles by 0.049 percent.

A prefix unpacking trial cuts total cycles by 0.13 percent and p95
from 2,630,105 to 2,619,798 over 4,901 inputs. Peak remains 17,409,140
cycles. Advancing frames and new-build counters match on every input.
All 72 sampled semantic and display observations match. The small
unpacking gain leaves dense pacing open. Look for expensive prefix
resumes and full route work that can be avoided.

## Outpost walkability after loading

Per-update guest timing exposed a cold-load stall in Terran Outpost.
The first frame after loading cost 1,491,280 cycles, against 607,952 in
the uninterrupted run. An instruction trace attributes 854,658 cycles
to the full walkability rebuild on the first resource-worker move.
The 4,096 calls to the scalar terrain predicate account for 529,438
cycles. The paired input traces reproduce the prior timing arrays and
the saved, restored and continuing sampled worlds.

Outpost's procedural terrain contains two orthogonal barriers. Fill
the active 64 by 64 grid as walkable, clear those barriers using the
same coordinate predicate as scalar terrain, then apply the existing
building footprints. Keep inactive storage and the imported-map and
Showcase scene paths intact. Use `SC64_OUTPOST_GRID_SEED=0` for a
scalar comparison build.

The prepared Terran comparison lowered the first cold interval to
728,266 cycles and the 60-interval cold peak to 795,262. Per-cell
walkability, raw actor banks, both display pages, palette and SRAM match
at the sampled cuts. The byte and packed oracle compares all 4,096
cells and inactive storage. Four randomized variants exercise changes to
terrain identity and structure footprints under sanitizers. The result
measures guest main-loop intervals in mGBA. Physical pacing and the
remaining regular skirmish cost still need work.

On Protoss Blood Bath, the recorded high-cost interval occurs at the
same frame after warm and cold loads and reaches about 1.07 million
cycles. The instruction trace attributes about 345,000 inclusive
cycles to AI, 336,000 to orders and 271,000 to rendering. That peak
calls for different work than the first Outpost grid rebuild.

The local Outpost comparison and test archive has SHA-256
`30c4b4ce1514e3fb22084b69f4832801c6ef227035fce18364c300c8ecc0b701`.
