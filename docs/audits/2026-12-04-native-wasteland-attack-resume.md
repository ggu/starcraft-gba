# Native Wasteland Attack Move and cold reload

Five fresh ares v148 processes used the same pinned capture binary and owned
USA cartridge as the [ordinary Move reload](2026-12-04-native-wasteland-cold-resume.md).
All input came through the controller. The reloads used only a FlashRAM
file written by the in-game Load / Save screen.

With the five opening Marines selected, B on an open point assigned Attack
Move (order 14). C-Right at the same point assigned Move (order 6). Both
commands assigned identical destinations. Each target was the Marine's own
starting position plus (103, 74) pixels, and all five reached their targets.

The writer paused during Attack Move and saved in the first slot. Both cold
loads restored all five positions, HP and Attack Move orders before the
simulation resumed. The six observed selection pointers cleared, and R
reselected the squad. The readers left the FlashRAM bytes intact.

The first observation after each load showed four of the five target-word
pairs rounded down to four-pixel boundaries. The sampled trajectories then
differed from the live continuation, while final positions, HP and idle
orders matched. These are observations of unit-table fields at offsets
`+0x58` and `+0x5A`. The format of the FlashRAM record and other order kinds
remain unverified.

In a side-by-side replay, compare preserved orders, formation offsets and
endpoints separately from the route after a cold load. This matters for
A/B checks of pathfinding and save changes that otherwise treat all
intermediate samples as equivalent.

The compact local receipt includes the command, write and reload tapes and
an independent repetition of the load. Its observation JSON hashes to
`3779775f219f16ab143639d0236edb72d64a7f83f5151b182e0e5c72c872f698`.
