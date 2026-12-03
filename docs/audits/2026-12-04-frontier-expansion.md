# Frontier forward expansion

Foundry's **Eastern Works**, Rovers' **New Ground** and Bulwark's
**The East Gate** follow the relay defense. Press Select on the lobby
screen to open the campaign. The fourth mission opens when the third is
complete.

Send the escort east with Attack Move, then select the engineer. Open the
B menu and choose **Command Center**. Wait for the troops to clear the cyan
marker, then press A at its center. It costs 400 minerals. Once the center
finishes, assign a worker to the eastern seam and deliver 32 minerals to the
new base. The original headquarters must survive. If the forward center
falls, rebuild it and begin those deliveries again.

The worker's Command Center row also appears in the skirmish command menu.
A foundation receives no resources and adds no supply. Completed friendly
centers accept nearby mineral and gas deliveries. Their selection is
recomputed from the ordinary building table after a center is completed,
destroyed or loaded. The placement, resource and progress records use the
existing save format.

```sh
make frontier-factions original-skirmish
python3 tools/frontier_campaign_replay.py /path/to/sc64-headless-replay \
  --output /path/to/new-receipt --idle-loss
```

All twelve campaign wins were replayed with ordinary buttons. Each fourth
mission finishes at tick 2,538. The 7,644 measured active input boundaries
in the expansion missions take two VBlanks each in mGBA. All nine earlier
victories produce their byte-identical 32 KiB records. Older three-mission
ROMs still read the third completion after the new final win.

An ordinary Transit Yard skirmish placed a second center with 400 minerals,
then completed it and reached 28 displayed supply. Workers delivered to the
new center while outside the first center's delivery circle. A fresh
Continue restored both centers and the same delivery locations and ticks.

The dense free-for-all initially gained a late update while the engine
still scanned for CPU depots on each trip. Keeping the first completed
center per owner in the derived lookup restored the two-VBlank pacing.
The authored skirmish and campaign use the same lookup and price.
