# Frontier saves at full population

A Frontier skirmish save is one fixed-size record. It holds every slot of
the 96-unit, 32-building and 16-field pools, all tracers, the exploration
grid and each CPU bank, whatever the population. The compiled payload is
15,572 bytes. The space available is 16,352 bytes, ahead of the 16-byte
campaign progress tail in each slot. A larger population cannot overflow
the record, and no state is truncated. The game cannot create a 97th unit
or 33rd building to save.

The only capacity limits are the loader's value bounds. Of these, play can
exceed only the player's gas bank. Geysers never run dry, and the loader
rejects a bank above 100,000 gas. Before this change, such a save showed
GAME SAVED. Loading it then showed NO SAVE FOUND, and the older record was
never tried. The next save replaced that older record.

The pause menu now runs the loader's checks before writing. A record that
would not load is not written, and the pause menu shows SAVE FAILED in red.
SRAM is unchanged, so L or a fresh boot still loads the previous save.
Spending gas down to 100,000 or less allows saving again. The record format
and its tag are unchanged, so existing saves still load.

The check is shared by every profile that does not use the race save
format. These are the default game, Frontier and the non-race StarCraft 64
profiles. Only the default pause menu (`field_ui.h`) displays the new
message. The other profiles' menus already ignored the result and show
their saved toast only on success.

## Host check

```sh
make test-frontier-dense-save   # also part of make test / ./dev test
```

`tests/frontier_dense_save.c` builds the Bulwark cartridge's engine under
ASan and UBSan. It starts a three-CPU Stone Gardens match and plays 900
updates. It then fills all 96 unit slots and all 32 building slots. Player
units get move, attack-move, mining and gas orders, with targets. Three
player foundations have progress 137, 412 and 689. Two of their builders
are in range, and one is still walking. Banks are set to 4,321 minerals and
765 gas, and the CPU banks are not zero. Four player fighters engage a CPU
hall. Seven completed campaign chapters are already recorded on the
cartridge.

The fixture saves with START and B. Saving leaves both campaign tails
byte-identical. The control then resumes for 60 updates. In that window, 67
units move, 6 take damage, 8 worker loads change and 2 foundations
advance. A second process boots from only the exported 32 KiB SRAM. Pressing
B on the title loads the match. It must match the saved state byte for byte
in each persisted bank and counter. It must also match the control one
update and 60 updates later. Campaign progress still reads seven.

The fixture also saves at 100,000 gas, which reloads exactly. At 100,001
gas, it checks for SAVE FAILED, unchanged SRAM and a working reload of the
previous record.

## ARM check (headless mGBA)

```sh
make check-frontier-dense-save-arm
# or: python3 tools/frontier_dense_save_replay.py --runner RUNNER --output NEW_DIR
```

Without a runner, the check prints `SKIP:` and succeeds. The first process
boots the Bulwark ROM with an SRAM image holding seven campaign chapters.
It replays `tests/frontier_battle_inputs/stone-gardens-bulwark-near-capacity.json`
with physical buttons into its dense window. Then it releases the buttons
and saves with START and B. It records the control after one and 60 world
updates, and exports SRAM. Only one match record may differ from the input
image, and both progress tails must be unchanged. The second process boots
with that SRAM, checks campaign progress and loads with B on the title. It
compares SHA-256 digests of `u`, `b`, `m`, `tracers`, `explored` and
`skirmish_ai`, as well as the scalar counters.

The measured run is emulator evidence, not physical GBA evidence. It saved
91 of 96 units at frame 23,176 and changed 14,973 bytes in slot 0. The cold
load, +1 and +60 comparisons all matched. The ROM SHA-256 starts with
`7e90a02e6c3ab642`, and the runner SHA-256 starts with `ac74ee76bc6c6f15`.
Each process replays roughly 24,000 updates, so the check takes about five
minutes per run on a shared four-core host.

## Campaign checkpoints

The mid-mission campaign checkpoint measured in the
[finale audit](2026-12-04-frontier-finale.md) was an optional build of an
archived patch. That code is not in this source tree. A campaign mission's
pause menu has no save, and campaign mission state is not part of the match
record. The checkpoint's 4,080-byte capacity therefore cannot be tested
here. The campaign path covered here is the 16-byte progress tail, which
survives full-population skirmish saves on host and ARM.

## Observation

On Stone Gardens, the starting depots of the north-west (player) and
south-east bases are 16 pixels from their own geysers. The refinery
clearance is 20 pixels, so those geysers cannot take a refinery. The
fixture places its player refinery on a free geyser. This was not changed.
