# Frontier near-capacity battle pacing

Bulwark defends against allied Foundry, Rovers, and Bulwark CPUs on
Stone Gardens. The controller tape builds the battle from the title
screen and observes game ticks 23,175–23,774. The match is in progress
at the end of the sample.

The same 600 consecutive battle frames on each `e105f807` cartridge
hold 90–95 live units out of 96 slots, with a mean of 93.745. The
sample includes up to 39 selected units, 190 weapon cooldown increases,
and 115 camera positions. Each cartridge records 458 two-VBlank
updates and 142 three-VBlank updates in mGBA. Physical GBA SP timing
remains open.

## Targeting and display changes

Frontier builds its owner lists and targeting masks in a single pass.
The masks use 32-pixel sectors. A small cache reuses the same candidate
sets until the next snapshot or sector crossing. Exact distance, the
human player's fog, and target liveness are still checked at query time.
An equal-distance target keeps the original slot priority.

The renderer trims transparent margins from the packed unit bodies.
A multi-unit command panel can redraw just its health bar when its
other contents match the displayed page. The minimap reuses its clean
surround and copies the opaque 24×24 raster with aligned word writes.
The outer pixels and scene clip retain their previous behavior.

| Foundry cartridge | Mean update cycles | Mean draw cycles | Three-VBlank updates |
| --- | ---: | ---: | ---: |
| `e105f807` | 296,935 | 288,398 | 142 |
| Candidate | 273,440 | 283,297 | 54 |

Every faction cartridge records 54 three-VBlank updates in this window.
All 600 paired Foundry simulation and display checkpoints match,
including both bitmap pages. The faster build recovers 114 formerly
late inputs and adds 26 at other input boundaries as presentation
timing shifts. The faction ROMs stay at 128 KiB and retain 1,024 bytes
before the IWRAM guard.

The Bulwark cartridge also reloads the prior near-capacity SRAM and
replays these 600 ticks with identical sampled actor and camera state.
After a fresh load, three-VBlank updates drop from 146 to 57.

## Reproduce the window

```sh
make frontier-factions
python3 tools/frontier_battle_replay.py /absolute/path/to/sc64-headless-replay \
  tests/frontier_battle_inputs/stone-gardens-bulwark-near-capacity.json \
  --cartridge bulwark --output /tmp/frontier-near-capacity
```

Use a fresh output directory. `result.json` includes each sampled
game tick, live and selected counts, camera position, elapsed VBlanks,
and guest update and draw cycles. The report records SHA-256 hashes of
the ROM, ELF, runner, and input tape. The tool derives the unit layout
from the matching ELF and checks the lobby settings, sample bounds,
and minimum live count. It reads guest memory and supplies ordinary
button inputs. Victory replays still use `tools/frontier_win_replay.py`.
