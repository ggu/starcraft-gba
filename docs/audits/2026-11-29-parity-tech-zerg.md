# N64 parity tech-tree lab: `tech-zerg` (phase 2)

Date: 2026-11-29, on top of the enemy-labs branch (`claude/parity-enemy-labs`). This round adds
the Zerg production spike and the `tech-zerg` lab: the build and train time and the cost of
every Zerg product the cartridge lets the human make in Blood Bath, except the Infested Terran.
It follows the [`tech-terran` lab](2026-11-27-parity-tech-labs.md). Each GBA-vs-N64 difference
below is a GBA defect to fix (owner decision, 2026-11-26). The baseline holds them only so that
`./dev parity` reports them as KNOWN. Captures, scenario files, tapes and goldens stay in the
private fixture home; this page keeps the controls found, the verdicts and the measured numbers.

## Production input on the N64 (spike)

The spike used exploration captures from a Blood Bath lobby state: human Zerg against one
Terran computer, the other rows closed. Each control below showed in recorded guest RAM, not
only on screen.

| Control | Finding |
| --- | --- |
| Hatchery wheel | C-Left Select Larva, C-Right Tech (Burrow), C-Up Lair (Hive on a Lair). Select Larva selects every Larva of that Hatchery; a single Larva is selected only when it is the only one |
| Larva grid | A Larva's C-Left opens a 3 × 3 grid: n Drone, nw Overlord, w Zergling, e Hydralisk, ne Mutalisk, sw Scourge, se Queen, s Ultralisk, c Defiler. A takes the cell for every selected Larva, with one debit |
| Drone grids | C-Left: c Hatchery, n Evolution Chamber, e Hydralisk Den, s Creep Colony, sw Extractor, w Spawning Pool. C-Down: c Queen's Nest, s Spire, n Nydus Canal, e Defiler Mound, w Ultralisk Cavern |
| Morph buttons | Creep Colony C-Up Spore, C-Down Sunken; Spire C-Down Greater Spire; Mutalisk C-Up Guardian, C-Down Devourer; Hydralisk C-Down Lurker. The Hydralisk Den's C-Right grid has Lurker Aspect at e (its centre is empty) |
| Evidence | A Larva's row turns into an Egg (36) with the product in queue slot 0, and the same row turns into the product. A Drone placing a building reads order 70 with the building in its queue slot 0, and its row becomes the building on arrival. A building morph clears the building's status bit with the target in queue slot 0, and the type changes at completion. A Mutalisk's row turns into a Cocoon (59), a Hydralisk's into a Lurker Egg (97) |
| Placement | A building's footprint starts at the 32-px tile under the cursor (its top-left corner) |
| Selection | Nothing clears a selection: B with units selected is an attack, and A on open ground keeps the selection. A on a unit already in the selected group keeps the group. Air units take A over the building under them |

`tools/sc64_tape_compile.py`'s `box` gains `"replace": true` for the selection rule above (see
[`PARITY-HARNESS.md`](../PARITY-HARNESS.md#tape-compiler)).

## Stopping the computer

`tech-terran` zeroed the computer's bank every 200 steps. That kept the computer from
attacking, but it still made a Drone, a Spawning Pool and four Zerglings in the gaps between
edits. In the Zerg spike the starved Terran computer trained SCVs, a Marine and a Medic the
same way. `tech-zerg` therefore also empties every mineral field outside the human's own
mineral line once, at the start (resource amount `+0xCC`, a guest edit like the bank), so the
computer never earns again. In the golden no computer unit is born after the start, and the
computer's bank never leaves 0. The GBA run holds the
computer's bank at zero for the whole replay, as for `tech-terran`.

## `tech-zerg`

Three Drones come from the starting Larvae, and later Drones from single or grouped Larvae.
Each Drone is parked beside the Hatchery and selected from there to build. The run lasts
13,159 source frames, about 44,000 frontend steps, and each capture took about 4 minutes.
Both captures have identical hash chains (the golden requires it). The golden is `n64-staged`
(bank and field edits).

The tape makes every Zerg building:

- Drone-built: Hatchery, Spawning Pool, Evolution Chamber, Extractor, Creep Colony ×2,
  Hydralisk Den, Queen's Nest, Spire, Defiler Mound, Ultralisk Cavern, Nydus Canal.
- Morphs: Lair, Hive, Greater Spire, Sunken Colony, Spore Colony.

It also makes every Zerg unit but the Infested Terran:

- From Larvae: Drone, Overlord, Zergling, Hydralisk, Mutalisk, Scourge, Queen, Ultralisk,
  Defiler.
- Morphs: Guardian, Devourer, Lurker.

The 30 products the tape marks have one cost each. A unit's cost is measured on a single-Larva
morph: a group shares one debit, so its products carry no mark. Lurker Aspect is researched
only as the Lurker's prerequisite and is not measured (research is phase 3).

Not covered by this lab:

- **Infested Terran** and the Infested Command Center: these need an enemy Command Center
  infested by a Queen.
- **Nydus exit placement.**
- **Research and upgrades:** phase 3.

### Results

`./dev parity --only tech-zerg`: 20 PASS, 36 KNOWN (each line below, accepted in its own
commit), 28 REPORT.

| Check | Result |
| --- | --- |
| Mineral cost, 30 products | PASS for all 20 the GBA makes (Drone 50, Hatchery 300, Hive 200, Greater Spire 100, Sunken Colony 50, Scourge 25 …) |
| Gas cost | REPORT; equal wherever both engines made the product |
| Train time | KNOWN (below) for every unit the GBA makes |
| Build time | KNOWN (below) for every building the GBA makes |

### GBA defects (accepted as KNOWN)

1. **Buildings finish 8 ticks early (13 lines).** On the N64 a Zerg building's build timer
   (`+0xA8`) runs from its table time to 0, and the row finishes 8 ticks later: the Spawning
   Pool's timer reads 1,200 at birth and 0 at 1,200 ticks, and it finishes at 1,208. Morphs
   take the same 8 ticks: Lair 1,508, Hive 1,808, Sunken Colony 308. The GBA finishes when
   its timer ends (1,199, 1,499, 299.2 …).
2. **Larva products hatch 18 ticks early (7 lines).** On the N64 an Egg's timer runs from the
   unit's table time to 0, and the row turns into the unit 18 ticks later: Drone 318,
   Zergling and Hydralisk 438, Scourge 468, Overlord and Mutalisk 618, Queen 768. The GBA
   hatches when the timer ends (299.2, 419.2 …).
3. **No Defiler Mound or Defiler (4 lines).** The engine has no identity for either: `absent`.
4. **No unit morph (6 lines).** The skirmish catalog lists the Guardian, Devourer and Lurker,
   but the engine has no unit morph: `absent`. On the N64 each Cocoon or Lurker Egg takes 602
   ticks.
5. **Refused at the N64 site (6 lines).** The GBA never places the second Creep Colony at its
   halved N64 site, or the Ultralisk Cavern at its site, in the 6,000 steps a command waits:
   `refused`. The Spore Colony (on that Creep Colony) and the Ultralisk (needing that Cavern)
   are refused with them. The sites are on the GBA's creep, which reaches 160 GBA px from a
   finished Hatchery, Lair or Hive. Moving either site by 16 GBA px lets the GBA place it, so
   the refusal depends on the exact site. Its cause in the GBA placement rule is not yet
   found.

### Wall time

`tech-zerg` adds one GBA run of about 11 s of one core (20,532 steps) to `./dev parity`, in the
worker pool. The full runs are in the PR.

## Developing a long tape

Two facts for later labs:

- A tape cut at a saved state and resumed with `load` does not replay exactly like the
  continuous tape. In stage 5 a cursor approach took 9 more steps in the continuous run, and
  the rows and positions differed from then on. Probes from saved states help, but every row,
  spot and count in the final tape was read from full runs of the whole tape.
- Each `poke` line takes time. Adding the 48 field edits shifted every later step, so they
  were added before the rest of the tape was fixed.

## Next

`tech-protoss` needs its own spike: Probe warp-in and Pylon power. Then the GBA defects above
can be fixed toward the N64, and the refused sites diagnosed in the GBA placement rule.
