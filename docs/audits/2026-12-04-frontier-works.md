# Frontier production interdiction

Foundry's **Cold Foundries**, Rovers' **Cut the Supply** and Bulwark's
**Silence the Works** open after the courier evacuation. Box the eastern assault
group with L and the D-pad. Leave the six guards near headquarters to intercept
raids. Use Attack Move from the B menu toward the marked northern and southern
works. Destroy both before the 110-second deadline.

Each works trains fighters through the regular queue and sends them toward
headquarters. Destroying it stops that lane. If one works remains, an enemy
engineer can put up a spare shell at the other site after nine seconds. Troops
and buildings can block the replacement footprint. Each site has one shell.
The engineer must finish building before the replacement trains fighters.
Both sites must be down together, including any shells under construction.

```sh
make frontier-factions original-skirmish test-frontier-factions
python3 tools/frontier_campaign_replay.py /path/to/sc64-headless-replay \
  --output /path/to/new-receipt --idle-loss
```

The tests check real production, two independent queues, obstruction of a
rebuild, a builder completing the replacement, and a friendly building reusing
a former works slot. Reusing that slot outside the enemy site leaves normal
friendly production and orders intact.

The ordinary-input seventh missions won at tick 3,073 on Foundry,
2,016 on Rovers and 2,807 on Bulwark. The replay verifies both initial
deployments, the builder's completed replacement, and a new Attack Move
order to each works. Bulwark diverts its assault to intercept raiders
near headquarters before striking the southern works. Each measured
live update took two VBlanks in mGBA. Leaving production online
loses at the deadline on Foundry and Rovers, and at tick 2,398 on
Bulwark. Defeat preserves the sixth completion and A restarts both queues.

A separate Foundry replay parks six fighters on the north ruin past the
rebuild delay. Moving them away allows a foundation to appear. The
previous cartridge builds independently cold-load the seventh win as six
complete and can start chapter six. The standalone skirmish ROM remains
byte-identical to the previous release.

The mission selector and existing result journal handle the seventh victory.
See the [courier evacuation chapter](2026-12-04-frontier-evacuation.md) for the
previous mission.
