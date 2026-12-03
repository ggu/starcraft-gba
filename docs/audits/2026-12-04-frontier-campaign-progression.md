# Frontier campaign progression on the three faction cartridges

The independent Frontier campaign uses the same engine, maps, orders and AI
as Frontier skirmish. Select opens the cartridge's mission list. The first
mission asks you to field a battalion of the cartridge's fighter. The second
asks you to destroy a defended forward Barracks while keeping your headquarters
alive. The full skirmish lobby retains its map, player and AI setup when you
return.

## Controls and saves

| Screen | Controls |
| --- | --- |
| Skirmish title | Select opens Campaign. A starts skirmish. B loads a skirmish save. |
| Mission list | Up/Down chooses a mission. A deploys. B returns to skirmish. |
| Campaign pause | A resumes. R restarts. B returns to missions. |
| Victory | A starts the next mission or returns to the list after the final mission. B returns to missions. |
| Defeat | A retries. B returns to missions. |

A victory records the number of consecutively completed missions. Fresh boots
open the first unfinished mission, and previous missions remain playable.
Campaign attempts start from their authored opening. The three faction ROMs
keep separate progress.

The two existing 16 KiB match records retain their format and tags. Each
slot reserves its last 16 bytes for a separately validated campaign record.
The progress writer commits its tag last and alternates slots. The compiled
match payload is 15,572 bytes and remains below the reserved region. Host
tests exercise incomplete writes, corrupted records, generation wrap and
forward and backward skirmish compatibility.

## GBA replay

```sh
make frontier-factions test-frontier-factions
python3 tools/frontier_campaign_replay.py /absolute/path/to/sc64-headless-replay \
  --output /tmp/frontier-campaign-check --idle-loss
```

The verifier starts the three normal ARM ROMs with ordinary button inputs.
It checks the locked mission, restart, next mission, newly unlocked mission
after loading the exported SRAM in a fresh process, and the completed
campaign after another fresh boot. It inspects fighter counts and the actual
destruction of the raid objective at the result boundary.

| Cartridge | Mobilization victory tick | Raid victory tick |
| --- | ---: | ---: |
| Foundry | 2,703 | 1,669 |
| Rovers | 3,603 | 659 |
| Bulwark | 2,253 | 715 |

Leaving Bulwark's first mission idle reached defeat at tick 10,567. Progress
stayed at zero and pressing A returned to the same mission at tick 1.
Across all three raids, ticks 66–546 presented all 480 updates per cartridge
in two VBlanks, or 29.864 updates/s in mGBA. Physical GBA SP timing remains open.

A paused Stone Gardens team skirmish with 91 units and 39 selected was loaded
from an older Bulwark save. Winning the first campaign mission changed
exactly 16 SRAM bytes in the reserved tail. The saved skirmish still matched
the previous release at all three sampled updates after cold-loading.

## Skirmish and link checks

The three cartridges matched the previous release at 5,457 skirmish update
boundaries across both maps and opponent modes. The paired samples included
gameplay state, both framebuffer pages, palette and VBlank intervals.
The two Team replays had zero late updates. Each Stone Gardens free-for-all
had the same two late updates as the previous release and averaged 29.81
updates/s. The optional warm-save pacing probe matched its existing 604-row
reference, including all world-state hashes and both late updates.

Each faction ROM is 128 KiB. Each reaches the same IWRAM endpoint
(`0x030050e8`), 280 bytes below the link guard. The demo and standalone
skirmish ROMs are byte-identical to the previous release.

## N64 reference observations

Separate cold boots of the user-provided USA ROM used the pinned ares v148
core and normal N64 controller inputs. Wasteland's opening paused twice for
briefing messages. Start dismissed both and the observer then recorded 36
live ticks. The opening human roster included five Marines, five SCVs and
a Command Center. A Blood Bath boot reached live play with four occupied
sides. Its opening confirmed one Protoss, two Terran and one Zerg starting
groups across all sides.

These are opening observations. The native captures leave win and defeat
behavior, the human slot assignment in the recorded Blood Bath lobby, and
full campaign and skirmish parity open. Private reference data stays out
of the source checkout.
