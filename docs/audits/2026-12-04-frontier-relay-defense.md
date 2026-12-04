# Frontier relay defense

Foundry's **Far Signal**, Rovers' **Keep the Frequency** and Bulwark's
**Last Light** each follow the cartridge's first two missions. On the lobby
screen, press Select to open the campaign. The relay unlocks after the raid.

Build a Supply Depot on the cyan marker before the 45-second deadline. Use
B, highlight Supply Depot and press A to arm placement, then A at the center
of the marker. The mission uses the ordinary 100-mineral price, a worker and
normal construction time. A foundation or a depot elsewhere does not start
the hold. Once the marked depot finishes, protect it for 30 seconds. The
first group approaches from the north and a second approaches from the
south twelve seconds into the hold. Losing the depot or headquarters ends
the mission. Start pauses the countdown. A resumes and R restarts from the
briefing setup.

R selects the army. From B's command list, choose Attack and set a waypoint
on the approach to the relay. Foundry and Rovers can cover both approaches
from east of the depot. Bulwark's shorter-range Wardens can intercept the
first wave closer to its entry point, then move south for the second.

## Ordinary-input qualification

```sh
make frontier-factions original-skirmish
python3 tools/frontier_campaign_replay.py /path/to/sc64-headless-replay \
  --output /path/to/new-receipt --idle-loss
```

| Cartridge | Mobilization victory tick | Raid victory tick | Relay victory tick | Relay HP | Live inputs within two VBlanks |
| --- | ---: | ---: | ---: | ---: | ---: |
| Foundry | 2703 | 1669 | 1652 | 500 | 1667 / 1667 |
| Rovers | 3603 | 659 | 1652 | 240 | 1667 / 1667 |
| Bulwark | 2253 | 715 | 1652 | 490 | 1670 / 1670 |

The nine wins use normal buttons with read-only mGBA observations. Each
relay capture checks the paid foundation, both waves, frozen pause timer,
last required tick, surviving depot and a fresh reload of the final win.
The Bulwark follow-up also reaches the missed construction deadline at
tick 1351 and restarts successfully. The hold scenes average about 29.86
advancing updates per second in mGBA. Physical GBA SP pacing remains open.

The first six victories keep their prior ticks and exact 32 KiB save
contents. The progress journal uses the same two records and increments
its accepted mission count. After a third win, the previous two-mission
ROM still reads the second completion. The host sanitizer tests also
exercise an off-site depot, an unfinished foundation, loss on the last
hold tick and preservation of both skirmish saves.
