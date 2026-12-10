# Frontier synchronized signals

Foundry's **Twin Frequency**, Rovers' **Open Channel**, and Bulwark's
**Beacon Line** open after shelter relief. Move an engineer to each marked
outpost and leave both idle within the signal radius. Each paired pulse costs
four minerals. The sequence pauses if either engineer leaves or the bank is
short. Complete twelve pulses and defeat the counterattack. Losing either
outpost or the headquarters, or reaching the 90-second deadline, is defeat.

```sh
make frontier-factions original-skirmish test-frontier-factions
python3 tools/frontier_signal_replay.py /path/to/sc64-headless-replay \
  --inputs /path/to/chapter-nine-inputs --output /path/to/new-receipt
```

The input directory contains the chapter-eight SRAM witnesses for each
faction under `sram/<faction>/mission-8.sav`. The ordinary-button replay
loads each witness on a cold boot, moves both engineers and the assault group,
then checks victory, cold reload, idle defeat and retry. Each faction won at
tick 510; all 519 measured live updates took two VBlanks in mGBA. Separate
runs started from SRAM containing two skirmish records: both record regions
remained byte-identical after the win, and the latest and fallback records
loaded after a cold boot. Previous cartridges read the new completion as eight.

Host checks cover the paid pulse, insufficient minerals, a moving engineer,
post loss, retry and the counterattack gate. See [shelter relief](2026-12-04-frontier-relief.md)
for the previous chapter.
