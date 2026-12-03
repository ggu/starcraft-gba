# Frontier walkability after construction

The Frontier RTS uses one walkability grid for movement around terrain
and buildings. A newly spawned structure can only close cells. If the
grid is current, apply the same clipped circle used by a full rebuild
to the new structure. The shared invalidator still discards the
first-step memo, packed row masks and cached crossings. Additions to
an already-invalid grid, deaths, restarts, map changes and load continue
to use the full rebuild.

Cold route rows group four adjacent bytes into a bit mask. Each nonzero
byte sets the corresponding bit. The four-byte groups combine into a
64-bit row in left-to-right tile order. The scalar conversion remains
for packed-grid or big-endian builds.

## Performance and qualification

The Foundry A/B used ordinary controller tapes with a read-only mGBA
observer. A late update took more than two VBlanks to present.

| Skirmish | Gameplay updates | Previous late updates | Candidate late updates |
| --- | ---: | ---: | ---: |
| Transit Yard, three CPUs | 14,823 | 0 | 0 |
| Stone Gardens, three CPUs | 13,974 | 0 | 0 |
| Stone Gardens Team, three CPUs | 15,662 | 1 | 0 |

Stone Gardens Team input 7,274 drops from 256,678 to 182,280
simulation cycles. Its previous 74,252-cycle walkability rebuild
followed CPU construction one input earlier. At input 7,276, the
first cold route packed 39 rows in 86,724 cycles on the previous build.
The combined change drops that update's simulation cost from 273,112
to 219,994 cycles. The three stress tapes averaged 29.864 updates/s
during gameplay in mGBA. Physical GBA SP pacing remains open.

Host tests compare the applied footprint with terrain and live
buildings and check it byte-for-byte against a rebuild. They cover an
invalid grid, overlap, unfinished structures, clipped positions,
destruction, and memo invalidation. The route test checks every tile
position as a one-hot row and all 256 byte values in cold and warm rows.

## Transit Yard Team replay

The checked-in `transit-yard-three-cpu-team` tape selects Foundry
against three allied Rovers from a fresh boot. It protects the
starting miners with one early barracks and sends a box-selected
squad out while other fighters defend the base. All construction,
training, selection, and movement use normal button input. The
three cartridges finish at game tick 22,321. A read-only continuity
check confirms a single uninterrupted match at 313 input checkpoints.

```sh
make frontier-foundry
python3 tools/frontier_win_replay.py /absolute/path/to/sc64-headless-replay \
  --case transit-yard-three-cpu-team --output /tmp/frontier-transit-team
```
