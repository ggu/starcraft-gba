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
