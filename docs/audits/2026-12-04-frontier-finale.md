# Frontier relay finale

The synchronized signals lead to a central relay. Clear its defenders and move
a fighter into the marked area to activate it; hold the relay against two
counterattacks and defeat the remaining attackers. Losing the relay or command
center, or exceeding 100 seconds, ends the mission. The relay hold lasts at
least 30 seconds after activation. Rovers receive a larger starting squad to
balance their lighter fighters against the garrison. The ordinary attack-move
command is sufficient to reach and hold the objective.

The three faction cartridges were built from this source and exercised in
mGBA from verified chapter-nine SRAM using physical-button inputs. Foundry,
Rovers and Bulwark won at ticks 1059, 1014 and 1083 respectively. All 1062,
1017 and 1086 measured live updates respectively took two VBlanks in those
runs. Victory persisted after a cold boot; idle defeat and retry also passed.
Starting from saves containing two skirmish records, both match record regions
were byte-identical after each victory; the latest and corrupted-newest fallback
records loaded on cold boot. The previous nine-chapter cartridges read the
prior completion from the same SRAM. For each faction, withdrawing the army
after activation led to relay loss. These measurements do not establish
performance on physical hardware or for every possible play style.

```sh
make frontier-factions original-skirmish test-frontier-factions
python3 tools/frontier_finale_replay.py /path/to/sc64-headless-replay \
  --inputs /path/to/chapter-ten-inputs --output /path/to/new-receipt
```

The private input directory contains ordinary-play chapter-nine SRAM under
`sram/<faction>/mission-9.sav`. Use `--with-skirmish` for witnesses with two
match records. The previous campaign replay suite and the chapter-nine replay
also passed on the three cartridges. See [synchronized signals](2026-12-04-frontier-signals.md)
for the preceding operation.

## Dense skirmish after chapter ten

Stock Bulwark from release tree `6593e00e` cold-boots the chapter-ten
SRAM and launches an ordinary Stone Gardens match against three allied
CPUs. The retained 600-input battle reaches 90–95 of the 96 unit slots.
Pausing and saving at frame 23,775 preserves both 16-byte chapter
completion records and the preceding match bank byte for byte.
Fresh Continue restores the fight with 90 live units and chapter ten
complete. After 120 neutral updates, the uninterrupted and cold runs
agree on the observed unit slots, owners, types, positions, HP and orders
at frame 23,896.

Invalidating the newest match header in a copy loads the older match
at frame 93 with chapter ten still complete. The paused and first fresh
observations occur on successive frames. Campaign progress and the
later unit comparison are verified. Optional active chapter checkpoint
capacity in late combat remains open.
