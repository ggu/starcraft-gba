# Frontier handheld pacing probes

These ROMs measure whether the Frontier cartridges hold 30 updates per
second on a real GBA. Each one is a self-running copy of the Foundry
cartridge. It plays one recorded benchmark window by itself and then
shows its timing on screen. They are original-art Frontier ROMs built
from this repository and contain no imported game data. Every number
on this page so far comes from the mGBA 0.10.5 emulator. None has been
measured on a physical GBA.

## What to flash

The probe pack folder holds `MANIFEST.md`, a picture of each emulator
result screen, and ROMs named `<commit>-<OPT|REL|EW1>-<window>-<cold|warm>.gba`.
`OPT` is the optimised build under test. `REL` is the release build
`7b7bdb0`, run through the same windows for comparison. `EW1` is the
`OPT` build with one EWRAM wait state; see "EW1 probes" below before
running one. Copy the ROMs to the flashcart. No save file is needed: a
warm probe carries its save inside the ROM.

`MANIFEST.md` begins with a short owner procedure: which ROMs to run
first, how long each takes and the values mGBA showed for each.

Times are from power-on to the result screen (mGBA, `OPT` build of the
pack at `1f76225`; `MANIFEST.md` lists the times of the current pack):

| Window | What it loads | Warm | Cold |
| --- | --- | --- | --- |
| `full-melee` | 88 to 66 units in one melee on Stone Gardens | 20 s | 13.7 min |
| `combat-effects` | 88 to 96 units fighting, with effects | 31 s | 14.1 min |
| `mass-move` | 45 fighters ordered through one gap on Transit Yard | 31 s | 24.3 min |
| `crowded-routes` | 87 to 88 units of four armies moving on Transit Yard | 31 s | 23.8 min |
| `worker-economy` | about 29 workers mining and building | (cold only) | 1.7 min |

A cold probe plays the whole match from the title screen, so it takes as
long as the match did. Its results equal `tools/frontier_dense_bench.py`
for the same window and build in every count.

A warm probe continues from a save made through the ordinary pause menu
300 or more updates before the window. Its world state (units,
buildings, resources, AI, fog and random seed) matches the cold probe at
every measured update in mGBA. In `mass-move` and `crowded-routes` every
drawn page matches too, and the results agree with the cold probe within
one scanline of slack. In `full-melee` and `combat-effects` they do not:
the save does not keep the death effects and remnants already on the
battlefield. A warm probe draws fewer of them for the first part of the
window, so it has more slack than the cold probe. The release build's
late updates in these two windows appear only in the cold probes.

Suggested order (about 1 hour in all, then the optional EW1 probes):

1. `OPT full-melee cold` and `REL full-melee cold` (about 14 minutes each).
2. `OPT combat-effects cold` and `REL combat-effects cold` (about 14 minutes each).
3. The four `OPT` warm probes and `OPT worker-economy cold` (3 minutes).
4. Optionally `OPT mass-move cold` (24 minutes) to confirm its warm result.
5. Optionally, on a GBA or GBA SP only, the `EW1` probes (below).

## What to press

Nothing. Power on and leave the console alone until the result screen
appears. The probe ignores the buttons. Reset to run it again.

## How to read the result screen

| Line | Meaning |
| --- | --- |
| `WINDOW` | The benchmark window from `tests/frontier_dense_benchmarks.json`. |
| `BUILD` | The first 7 digits of the commit, `OPT` or `REL`, and `COLD` or `WARM`. |
| `CHECK` | `PASS` when the first and last game tick of the window match the recording and the number of updates is right, so the match played out as recorded. `FAULT n` otherwise: 1 first tick, 2 last tick, 4 a page shown after fewer than two VBlanks, 8 wrong update count. A faulted result does not measure the window. |
| `UPDATES` | Updates measured in the window. |
| `VBLANKS` | VBlanks between the first and the last page of the window. |
| `PER SECOND` | Updates per second: 59.7275 × (updates − 1) ÷ VBlanks. Two VBlanks per update is 29.86. |
| `AT 2/3/4+` | How many pages came 2, 3, and 4 or more VBlanks after the previous page. Any number after the first `/` is a late update. |
| `LONGEST` | The longest gap between two pages, in VBlanks. |
| `SLACK MIN` | The least spare time of any update, in scanlines. A frame is 228 lines, so 456 lines is two VBlanks. Negative means the page was finished after the two-VBlank point; down to −66 it is still shown on time in the same VBlank, below that it is late. |
| `SLACK MEAN` | The average spare time, in scanlines. |
| `TICKS` | The game ticks of the first and last measured update. |
| `STATE` | Eight hex digits: a checksum of the world at the end of the window (units, buildings, minerals, tracers, explored map, resources, supply, camera, random seed, AI, upgrades). It must equal the value in `MANIFEST.md`. Every cold and warm probe of the same window and commit, and its `EW1` probe, ends on the same world, so they show the same value. A different value means the match played out differently, for example after a memory fault. |
| `LOOPS / SAME` | Soak probe only: loops completed, and loops whose `STATE` equalled the first loop's; `OK` in green when all match, `DIFF` in red otherwise. |
| `ALL: LATE/MIN` | Soak probe only: late updates summed over all loops, and the smallest `SLACK MIN` of any loop. `CHECK` on a soak probe combines the faults of every loop. |

Slack is read from the display's line counter when the finished page asks
to be shown, counted from the VBlank in which the previous page was
shown. It does not use the cycle timer. One scanline is 1,232 CPU
cycles, so it is a coarse but direct measure of how close each update
came to three VBlanks.

## What the results mean

Compare each line with the expected mGBA values in `MANIFEST.md`.

* **Holds 30 on hardware:** every `OPT` probe shows `PASS`, `0` after
  both slashes in `AT 2/3/4+`, `LONGEST 2`, `PER SECOND 29.86` and the
  `STATE` in `MANIFEST.md`. The minimum slack mGBA showed for each window is
  in `MANIFEST.md`; the smallest margins are in `full-melee`,
  `combat-effects` and `mass-move`.
* **Slower than the emulator:** an `OPT` probe shows a smaller
  `SLACK MIN` or `SLACK MEAN` than the manifest, or late updates where
  the manifest has none. A difference of a line or two is reading
  noise; tens of lines is a real difference.
* **Faster than the emulator:** larger slack than the manifest. A `REL`
  probe that shows fewer late updates than the manifest is also faster.
* The `REL` cold probes are the control. In mGBA the release build is
  late in `full-melee` (`196 / 4 / 0`, 29.57 per second) and
  `combat-effects` (`602 / 1 / 0`, 29.84), while the optimised build is
  `200 / 0 / 0` and `603 / 0 / 0` (29.86). If hardware shows the release
  late and the optimised build on time, the emulator ranks the two builds
  as the console does.
* `FAULT` means the run did not replay the recording; the timing lines
  then do not describe the window. Report it with a photo.

## EW1 probes (GBA and GBA SP only)

The `EW1` ROMs are the `OPT` build with `GBA_EWRAM_ONE_WAIT`: at start-up
they set the undocumented memory control register `0x04000800` so that
the 256 KiB work RAM uses one wait state instead of two. In mGBA that
makes updates 3 to 4 per cent faster with identical world state and
pages. GBATEK documents the setting as working on the GBA and GBA SP
only. **Do not run an `EW1` ROM on a Game Boy Micro (it locks up), on any
DS-family console in GBA mode, or on a Game Boy Player.** No product
build uses this setting, and none will unless these probes pass on real
hardware. The title line of an `EW1` result screen shows `EW1` in orange.

* `EW1 full-melee cold` and `EW1 combat-effects cold` play the same
  cold windows as the `OPT` probes. `STATE` must equal the `OPT` value
  for that window; `SLACK MIN` and `SLACK MEAN` show the gain.
* `EW1 full-melee warm soak` plays the warm `full-melee` window many
  times in a row (about 10 minutes), restarting the cartridge between
  loops, and then shows one result screen. `LOOPS / SAME` must show all
  loops completed and all equal, with `OK` in green, and `STATE` must
  equal the `OPT full-melee` value. A lock-up, a blank screen, `DIFF` or
  a different `STATE` means the faster setting is not safe on that
  console. The loop count lives in work RAM: power off before running it
  again, and note that a reset by hand starts a new count.

## Expected mGBA results

`MANIFEST.md` in the probe pack lists, for every ROM, the values mGBA
showed on its result screen (including `STATE`), the check against
`tools/frontier_dense_bench.py`, the warm-to-cold comparison, the
`EW1`-to-`OPT` comparison and the file's SHA-256. A picture of each result screen sits next to it. A warm row
whose timing differs from the cold benchmark is marked "warm timing
differs from the cold benchmark"; that is the effect described under
"What to flash", not a fault.

## Results to fill in

Write down the lines for each ROM you run. A photo of the screen is just
as good.

| ROM | CHECK | UPDATES | VBLANKS | PER SECOND | AT 2/3/4+ | LONGEST | SLACK MIN | SLACK MEAN | STATE |
| --- | --- | ---: | ---: | ---: | --- | ---: | ---: | ---: | --- |
| OPT full-melee cold | | | | | | | | | |
| REL full-melee cold | | | | | | | | | |
| OPT combat-effects cold | | | | | | | | | |
| REL combat-effects cold | | | | | | | | | |
| OPT full-melee warm | | | | | | | | | |
| OPT combat-effects warm | | | | | | | | | |
| OPT mass-move warm | | | | | | | | | |
| OPT crowded-routes warm | | | | | | | | | |
| OPT worker-economy cold | | | | | | | | | |
| EW1 full-melee cold (GBA/SP only) | | | | | | | | | |
| EW1 combat-effects cold (GBA/SP only) | | | | | | | | | |

EW1 soak (GBA/SP only): LOOPS / SAME ______ · ALL: LATE/MIN ______ · STATE ______

Console model and flashcart: ________________

## Rebuilding the pack

```sh
make frontier-factions
./dev probes --output DIR --runner RUNNER --compare-ref 7b7bdb0c
# or: make frontier-probe-pack FRONTIER_PROBE_PACK=DIR FRONTIER_PROBE_RUNNER=RUNNER
```

`RUNNER` is the headless mGBA runner built from
`tools/sc64_headless_replay.c` with `-DSC64_HEADLESS_PROFILE`, as in
[the whole-frame audit](audits/2026-12-08-frontier-whole-frame.md).
The command builds each window's cold probe and, where the window
starts late, a warm probe. It makes each warm save on the normal Foundry
cartridge by playing the tape to a quiet input before the window and
saving with Start then B through the ordinary pause menu, and checks the
save against `tests/frontier_window_probes.json`. It exports the second
commit with `git archive`, copies in only the probe files and missing
tapes, and builds the same set. It then runs every ROM in mGBA to its
result screen, checks the result against
`tools/frontier_dense_bench.py frame` for the same window and build,
checks that each warm probe's world state matches its cold probe at
every measured update, and writes the manifest and result pictures.
Without `--runner` it only builds the cold probes.

For this tree it also builds the `EW1` cold probes of `full-melee` and
`combat-effects` and the `EW1` warm `full-melee` soak (30 loops), unless
`--no-ew1` is given. Each `EW1` cold probe must match the `OPT` cold probe
of its window in world state at every measured update, in every drawn
page and in `STATE`. The soak is run through all its loops; each loop's
`STATE` must equal the value computed from memory and the `OPT` cold
value. Every probe's `STATE` is checked against the same hash computed
from memory by the tool.

One probe can be built directly:

```sh
make frontier-window-probe FRONTIER_PROBE_WINDOW=full-melee [FRONTIER_PROBE_SAVE=warm.sav] \
     [FRONTIER_PROBE_EWRAM_ONE_WAIT=1] [FRONTIER_PROBE_LOOPS=30]
```

The probe code is `common/frontier_window_probe.c`, compiled only by
`mk/frontier-probes/Makefile`, with the same code generation flags and
link script as the Frontier cartridges of the same tree. Two hooks watch
the page flip: a counter runs in front of the existing VBlank handler and
the flip request reads it and the line counter. They add a few dozen
cycles per VBlank and per page. Link-time optimization ignores the
linker's `--wrap`, so in a tree that uses it the probe build defines
`GBA_PROBE_HOOKS` and `common/gba.h` routes the `gba_init` and `gfx_end`
calls to the hooks; an older tree such as the release uses `--wrap`.

`STATE` hashes objects that are static in `starcraft/game.c`, without any
game-code change: the probe links twice. The first link, with a zero
table, gives the objects' addresses; the tool writes them into a volatile
table and the second link compiles the same code, which the tool checks
by comparing every symbol address of the two links. The soak record lives
at `0x0203ff00`, above the work-RAM limit of `common/gba.ld`, which no
build places data in and start-up neither copies nor clears. The normal
cartridges are byte for byte unchanged.

## The Stone Gardens pacing probe

The older probe still builds with `make frontier-pacing-probe`. It plays
the Stone Gardens full-pool free-for-all on the Bulwark cartridge from
the title screen and shows updates per second, late updates, the
longest interval and total VBlanks after 604 measured updates, about
14 minutes after power-on. It counts the interval before the first
measured update too, so its figures are one interval longer than the
window probes'. A shorter build starts from a prepared save:

```sh
make -B frontier-pacing-probe FRONTIER_PACING_SAVE=/path/to/benchmark.sav
```

Both recorded 604 two-VBlank updates in mGBA (29.86 per second), and
all 604 tracked world samples agree between the cold and warm builds.

[Free-for-all replay](audits/2026-12-04-frontier-stone-gardens-ffa.md) ·
[Warm resume measurements](audits/2026-12-04-ram-fills-and-warm-resume.md) ·
[Dense benchmarks](audits/2026-12-07-frontier-dense-benchmarks.md)
