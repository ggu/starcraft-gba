# Transit Yard near-capacity battle pacing

Foundry defends against allied Rovers, Foundry, and Bulwark CPUs on
Transit Yard. The controller tape starts at the title screen and
samples game ticks 41,051–41,650. The match is still in progress at
the end of the sample.

On release `6a4f7895`, each faction cartridge holds 87–88 live units
out of 96 slots across all 600 game frames, with a mean of 87.628.
The sample includes up to 45 selected units, 30 weapon cooldown
increases, and 135 distinct camera positions. All 615 sampled
presentation intervals take two VBlanks on each cartridge in mGBA.
Physical GBA timing remains unmeasured.

## Reproduce the window

```sh
make frontier-factions
python3 tools/frontier_battle_replay.py /absolute/path/to/sc64-headless-replay \
  tests/frontier_battle_inputs/transit-yard-foundry-dense-team-window.json \
  --cartridge foundry --output /tmp/frontier-transit-yard
```

Use a fresh output directory for each cartridge. The same tape runs
with `--cartridge rovers` and `--cartridge bulwark`. See the
[Stone Gardens replay](2026-12-03-frontier-near-capacity.md) for the
report fields.
