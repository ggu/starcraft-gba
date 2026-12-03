# Frontier handheld pacing probe

The pacing probe runs the Stone Gardens full-pool free-for-all on the
Bulwark cartridge. Start it like a normal GBA ROM. It plays the match
automatically and shows results after 604 measured input updates. Read
the updates per second, late updates, longest interval, and total
VBlanks. Reset the cartridge to repeat the test.

```sh
make frontier-pacing-probe
```

The resulting `build/Frontier-Pacing-Probe.gba` builds the match from
the title screen and reaches the result after about 14 minutes at
30 updates per second. The shorter project-provided build starts from a
prepared save and reports after about 20 seconds. It does its save work
in EWRAM and needs only the ROM on the flashcart.

To rebuild the shorter ROM with the exact benchmark snapshot included in
the test bundle, pass its path at build time.

```sh
make frontier-pacing-probe FRONTIER_PACING_SAVE=/path/to/benchmark.sav
```

The warm snapshot was created through the regular pause menu. The warm
tape uses Down on one existing menu input to reselect Attack after
Continue clears the last command. All 604 tracked world samples match
the cold run. The earlier menu page and the first draw after
Continue can have different timing. Compare results from the same
probe build and start mode.

The counter samples the display's flip-to-flip VBlank epoch. Two
VBlanks per update correspond to about 29.86 updates per second at
the GBA's nominal clock. Late updates take more than two VBlanks. The
screen reports the measured input updates, including short menu pauses
where the battlefield's simulation tick holds. The regular play ROMs
and the self-timing probe have separate build targets.

The release's cold-boot free-for-all improved from five to two late
updates on each faction cartridge in mGBA. Stone Gardens Team and
Transit Yard Team held at zero. Paired game and AI state, both bitmap
pages, palette, and display control matched at 5,457 input boundaries.
The probe was checked in mGBA. Physical GBA SP timing remains open.

[Free-for-all replay](audits/2026-12-04-frontier-stone-gardens-ffa.md) ·
[Prior pacing measurements](audits/2026-12-04-frontier-full-pool-pacing.md)
