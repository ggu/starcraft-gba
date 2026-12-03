# Frontier dense battle frame pacing

The Foundry, Rovers, Bulwark and standalone Frontier ROMs share the
visibility and rendering changes. In each game update, the existing
circle spans form a packed union, with two 32-bit words per map row.
The engine updates four byte-grid cells together only when one of them
changes. Match initialization and save loading invalidate the previous
union. Fog queries and save data still use their existing formats.

The bitmap renderer handles up to four visible sprite words through
an ARM unroll. Wider draws use the word loop. Frontier muzzle and
impact strokes use their known directions and keep the viewport, fog
and surface clip checks for every pixel.

## Stone Gardens

The [Stone Gardens controller tape](2026-12-03-frontier-near-capacity.md)
plays Bulwark against three allied CPUs. It observes 600 game updates
while 90–95 of the 96 unit slots are occupied. The table uses the
Foundry cartridge from cold boot in mGBA.

| Build | Mean update cycles | Mean draw cycles | Three-VBlank updates | Updates/s |
| --- | ---: | ---: | ---: | ---: |
| `6a4f7895` | 273,440 | 283,297 | 54 | 28.58 |
| Renderer-only experiment | 273,440 | 276,739 | 36 | 28.99 |
| Sprite, muzzle and visibility changes | 257,154 | 277,170 | 11 | 29.59 |

Each faction cartridge records 589 two-VBlank and 11 three-VBlank
updates. A fresh Bulwark SRAM reload reproduces the same 600 sampled
actor and camera states and drops from 57 to 11 late updates.

The visibility change adds 1,032 bytes of EWRAM. The combined faction
builds stay at 128 KiB and have 280 bytes before the existing IWRAM
guard. The sanitizer fixture checks 49,152 circle cases and 65
successive unions, including a poisoned grid after reset and an empty
union after every source of vision leaves the map.

## Transit Yard

A [second controller tape](2026-12-04-frontier-transit-yard-battle.md)
plays Foundry against three allied CPUs and sustains 87–88 live units
across 600 Transit Yard frames. It includes projectile cooldown and
camera motion witnesses. Both maps use normal controller input from
the title screen. These runs measure emulated pacing. Physical GBA SP
timing remains open.
