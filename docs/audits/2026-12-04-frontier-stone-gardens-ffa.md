# Stone Gardens near-capacity free-for-all

Human Bulwark plays against three independent Foundry CPUs on Stone
Gardens. The controller tape starts from the title screen and samples
game ticks 24,078–24,677. The match is still in progress at the end
of the sample.

On release `b938fa2e`, the sample holds 88–96 live units out of 96 slots,
with a mean of 91.950. The pool is full for 57 of the 600 game frames.
Up to 45 units are selected, with 99 weapon cooldown increases and
137 distinct camera positions. In mGBA, each cartridge presents 560
sampled updates in two VBlanks and 44 in three. Physical GBA timing
remains unmeasured.

## Reproduce the window

```sh
make frontier-factions
python3 tools/frontier_battle_replay.py /absolute/path/to/sc64-headless-replay \
  tests/frontier_battle_inputs/stone-gardens-bulwark-three-foundry-ffa.json \
  --cartridge foundry --output /tmp/frontier-stone-gardens-ffa
```

Use a fresh output directory for each cartridge. The same tape runs
with `--cartridge rovers` and `--cartridge bulwark`. See the
[Stone Gardens CPU Team replay](2026-12-03-frontier-near-capacity.md)
for the report fields.
