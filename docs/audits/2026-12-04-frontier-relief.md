# Frontier shelter relief

Foundry's **Shelter Watch**, Rovers' **Relief Corridor**, and Bulwark's
**Lights in the Ridge** open after the works shutdown. Send the fighters
east to cover the damaged north shelter. Select the engineer at the rally
point and use Move from the B menu to stop just west of the shelter.
Repeat at the southern shelter, then return north for the final raid.

An idle engineer inside the service radius restores 12 hull for two
minerals every half second. A nearby hostile combat unit blocks the repair.
The north, south and north raids begin at 10, 25 and 38 seconds respectively.
Both shelters must reach full hull and every raider must be cleared.
The mission ends in defeat if either shelter or headquarters falls or
if the 95-second deadline passes.

```sh
make frontier-factions original-skirmish test-frontier-factions
python3 tools/frontier_campaign_replay.py /path/to/sc64-headless-replay \
  --output /path/to/new-receipt --idle-loss
```

The ordinary-button replay opens chapter eight using the shipped
chapter-seven save. It witnesses each raid's destination and uses the
same engineer at both shelters. Wins register at tick 1,185 on Foundry
and tick 1,170 on Rovers and Bulwark. All measured live boundaries take
two VBlanks in mGBA. Leaving the shelters undefended causes the first
shelter to fall at tick 552 on Foundry and Bulwark and tick 606 on Rovers.
A retries with the initial damaged shelters. Victory survives a cold boot.

A separate Foundry controller replay records the actual bank decrease
and hull increase on repair pulses, then records the same idle engineer
unable to repair while raiders fire.

The host checks cover the repair radius, moving engineers, enemy
contestation, an empty mineral bank, the exact repair charge and amount,
and the last raid. Previous cartridges load the new victory count as
seven and can redeploy the previous mission. The standalone skirmish ROM
remains byte-identical to the previous release.

See the [production interdiction chapter](2026-12-04-frontier-works.md)
for the previous mission.
