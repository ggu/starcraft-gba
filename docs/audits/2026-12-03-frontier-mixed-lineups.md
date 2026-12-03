# Frontier mixed-team wins with Rovers and Bulwark

Four additional tapes play Frontier using ordinary GBA button inputs
from a cold boot. Each player defeats three allied CPUs, one of each
faction, by eliminating their remaining buildings.

| Map | Human | Allied CPU seat order | Winning game tick | Live updates per cartridge |
| --- | --- | --- | ---: | ---: |
| Stone Gardens | Rovers | Foundry, Bulwark, Rovers | 23,534 | 23,975 |
| Transit Yard | Rovers | Bulwark, Foundry, Rovers | 25,581 | 26,429 |
| Stone Gardens | Bulwark | Foundry, Rovers, Bulwark | 21,139 | 21,572 |
| Transit Yard | Bulwark | Rovers, Foundry, Bulwark | 30,668 | 31,177 |

The Foundry, Rovers, and Bulwark cartridges replay all four matches.
The runner changes only the lobby inputs to account for each cartridge's
default player. Battlefield inputs and the winning ticks stay the same.
The 12 replays cover 309,459 live updates. The Stone Gardens Bulwark
tape averages 29.81 updates per second in mGBA, with 74 three-VBlank
updates on each cartridge. The other nine replays average 29.86, with
every live update presenting in two VBlanks. Stone Gardens Bulwark
also averages 29.81 on the previous `87177d83` release.
Together with the existing Foundry tapes, these cases cover all six
map and human-faction combinations against three distinct allied CPUs.

## Reproduce the pacing checks

```sh
make frontier-factions
python3 tools/frontier_win_replay.py /absolute/path/to/sc64-headless-replay \
  --cartridge bulwark --pacing \
  --case transit-yard-bulwark-mixed-three-cpu-team \
  --output /tmp/frontier-bulwark-pacing
```

Use a fresh output directory. `result.json` records the lobby settings,
winning tick, emulated rate, and VBlank histogram. The histogram counts
updates that finish in play after the setup checkpoint. The replay also
checks that the match does not restart between launch and victory. The
optional pacing mode reads state at every input boundary. Timing on a
physical GBA SP remains open.
