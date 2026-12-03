# Frontier split-front defense

Foundry's **Two Crossings**, Rovers' **Divide the Watch** and Bulwark's
**Twin Sentinels** open after the fourth victory. Hold L and drag a box
around the western squad. Use Attack Move to send it to the north marker.
Box the other squad and send it to the south marker. Holding R while
moving the cursor covers ground faster.

Enemies attack the north at 11 seconds and the south at 13 seconds. From
the second attack, keep a combat unit on each marker for 14 continuous
seconds. Losing either position resets the hold. The headquarters must
survive, and both positions must be held by the 46-second deadline.
The overlay shows which position is held and the time remaining.

Start pauses the game. A resumes, R restarts and B returns to missions.
A fifth victory returns to the selector and persists across a cold boot.
The campaign still uses the two progress records in the tails of the
existing skirmish slots.

```sh
make frontier-factions original-skirmish test-frontier-factions
python3 tools/frontier_campaign_replay.py /path/to/sc64-headless-replay \
  --output /path/to/new-receipt --idle-loss
```

The ordinary-input replay checks both actor sets and their Attack Move
destinations before arrival. It samples the north orders again after
the south order, then observes distinct enemy groups and the common
hold. The same opening with only the north order reaches the deadline
and retries the fifth mission. The final victory SRAM is cold loaded
through the standard cartridge title.

All 15 campaign victories replayed from blank SRAM. Each fifth mission
recorded both orders at tick 96, won at tick 809, and presented every
one of its 816 measured active updates within two VBlanks in mGBA.
The displayed HUD alternated between white and green independently
for both labels in the empty, north-only and both-held samples. The
north-only tapes lost at tick 1,381 on all three cartridges.

All 12 SRAM images from the first four victories match those produced
by the previous build. Each previous fourth-win save cold boots into
the fifth mission on the new build. Each previous cartridge cold
loads the corresponding new final save as four complete and can still
deploy chapter four. Two normal prior skirmish saves per faction held
both match records byte for byte through the fifth win, and Continue
restored the later skirmish on a fresh boot. The standalone skirmish
ROM remains byte-identical to the expansion release.

The separate [native split-force replay](2026-12-04-native-split-force.md)
motivated the disjoint selection and simultaneous-order checks.
[Forward expansion](2026-12-04-frontier-expansion.md) describes the fourth
mission and the shared resource delivery behavior.
