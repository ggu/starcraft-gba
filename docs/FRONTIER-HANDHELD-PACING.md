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
result screen, and ROMs named `<commit>-<OPT|REL>-<window>-<cold|warm>.gba`.
`OPT` is the optimised build under test. `REL` is the release build
`7b7bdb0`, run through the same windows for comparison. Copy the ROMs
to the flashcart. No save file is needed: a warm probe carries its save
inside the ROM.

Times are from power-on to the result screen:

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

Suggested order (about 1 hour 40 minutes in all):

1. The four `OPT` warm probes and `OPT worker-economy cold` (3 minutes).
2. `OPT full-melee cold` and `REL full-melee cold` (14 minutes each).
3. `OPT combat-effects cold` and `REL combat-effects cold` (14 minutes each).
4. Optionally `OPT mass-move cold` (24 minutes) to confirm its warm result.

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

Slack is read from the display's line counter when the finished page asks
to be shown, counted from the VBlank in which the previous page was
shown. It does not use the cycle timer. One scanline is 1,232 CPU
cycles, so it is a coarse but direct measure of how close each update
came to three VBlanks.

## What the results mean

Compare each line with the expected mGBA values in `MANIFEST.md`.

* **Holds 30 on hardware:** every `OPT` probe shows `PASS`, `0` after
  both slashes in `AT 2/3/4+`, `LONGEST 2` and `PER SECOND 29.86`. The
  smallest margin in mGBA is `mass-move` (minimum slack 42 lines cold), then
  `full-melee` (50) and `combat-effects` (52).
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

## Expected mGBA results

`MANIFEST.md` in the probe pack lists, for every ROM, the values mGBA
showed on its result screen, the check against
`tools/frontier_dense_bench.py`, the warm-to-cold comparison and the file's
SHA-256. A picture of each result screen sits next to it. A warm row
whose timing differs from the cold benchmark is marked "warm timing
differs from the cold benchmark"; that is the effect described under
"What to flash", not a fault.

## Results to fill in

Write down the lines for each ROM you run. A photo of the screen is just
as good.

| ROM | CHECK | UPDATES | VBLANKS | PER SECOND | AT 2/3/4+ | LONGEST | SLACK MIN | SLACK MEAN |
| --- | --- | ---: | ---: | ---: | --- | ---: | ---: | ---: |
| OPT full-melee warm | | | | | | | | |
| OPT combat-effects warm | | | | | | | | |
| OPT mass-move warm | | | | | | | | |
| OPT crowded-routes warm | | | | | | | | |
| OPT worker-economy cold | | | | | | | | |
| OPT full-melee cold | | | | | | | | |
| REL full-melee cold | | | | | | | | |
| OPT combat-effects cold | | | | | | | | |
| REL combat-effects cold | | | | | | | | |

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

One probe can be built directly:

```sh
make frontier-window-probe FRONTIER_PROBE_WINDOW=full-melee [FRONTIER_PROBE_SAVE=warm.sav]
```

The probe code is `common/frontier_window_probe.c`, compiled only by
`mk/frontier-probes/Makefile`. Two linker wraps watch the page flip: a counter
runs in front of the existing VBlank handler and the flip request reads
it and the line counter. They add a few dozen cycles per VBlank and per
page. The normal cartridges are unchanged.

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
