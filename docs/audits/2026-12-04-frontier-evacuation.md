# Frontier courier evacuation

Foundry's **Furnace Lift**, Rovers' **Last Load Out** and Bulwark's
**Lift Signal** open after the split-front victory. The gold-marked
engineer starts just west of the sealed core. Select the engineer and use
the Move command from the B menu to reach the cyan marker. The objective
then moves to the lift across the Stone Gardens hedge.

Clear the lift with the escort before sending the courier. Press R to select
the fighters and use Attack Move along the southern approach. Move the escort
aside after defeating the guards so the courier can reach the lift. An ordinary
Move order takes the courier around the hedge. Reach the
lift with the core within 75 seconds. Losing the courier or the Command Center
ends the mission, and A retries it.

```sh
make frontier-factions original-skirmish test-frontier-factions
python3 tools/frontier_campaign_replay.py /path/to/sc64-headless-replay \
  --output /path/to/new-receipt --idle-loss
```

Only the tagged live engineer can pick up the core. A replacement engineer
can reuse a fallen courier's actor slot during the same update. The death
path clears the mission's courier reference before later spawning can reuse
the slot. Tests cover the pickup boundary, a defended lift, slot reuse and
a fresh retry.

With the ordinary-button replay, Foundry reached the lift at tick 1,173,
Rovers at 873 and Bulwark at 953. The courier was sampled outside the
blocked hedge tiles along the detour. A separate Bulwark attempt stalled
just west of the lift when its own fighters filled the approach. Moving
them aside let the courier through. All measured live updates across
the three winning runs presented within two VBlanks in mGBA.

Sending the loaded courier without the escort lost the courier at ticks
383, 387 and 371 respectively. Each result allowed a fresh retry with
the core returned to its marker. All 15 prior victory images match the
five-mission release byte for byte. Every sixth victory survives a cold
boot, and the previous ROMs can still read five victories from the new
images and start chapter five. Both ordinary skirmish records per
faction remain byte-identical through the sixth win, and Continue
restores the later match on a fresh boot. The standalone skirmish ROM
matches the previous release byte for byte.

The campaign stores completed missions in the existing progress journal. The
pause menu resumes the current live run, restarts it or returns to the
campaign selector. See the [split-front chapter](2026-12-04-frontier-split-front.md)
for the previous mission.
