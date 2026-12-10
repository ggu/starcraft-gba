# Cold-boot Blood Bath defeat on N64

A pinned headless ares run booted an owned USA cartridge from reset, entered
Custom Game, and reached defeat with neutral gameplay input. The live roster
put the Zerg human in slot 2, using zero-based numbering. Slots 0, 1, and 3
were Protoss, Terran, and Terran CPUs. Each slot began with one registered
structure. The opening script's intended two-player setup resolved to four
occupied slots.

| Frontend step | Simulation tick | Observation |
| ---: | ---: | --- |
| 5,647 | 2 | Stable player kinds were `[1, 1, 2, 1]`, with kind 2 indicating the human. |
| 5,838 | 59 | The first full roster sample identified the factions by their starting structures. |
| 35,962 | | The preceding per-step census still counted one human structure. |
| 35,963 | 8,992 | The human's registered structure count fell to zero. The CPUs retained 13, 11, and 11 structures. The pending and published human result bytes were zero. |
| 35,964 | 8,992 | The human kind changed from 2 to 10. Both human result bytes became 2, indicating defeat. |
| 36,084 | | The battlefield displayed the defeat prompt. |
| 36,454 | | The first A press had opened a defeat overview with all four players and the Zerg row marked as the local player. |

The per-step watch resolved the census and result changes on consecutive
frontend steps within simulation tick 8,992. The observed boundary
covers this recorded defeat.

## Surviving actors

The actor pool was sampled every 60 tick changes. At tick 8,939, the
human-owned rows contained one living Hatchery and three living larvae.
At tick 8,999, the same three larva rows still had positive HP and unchanged
main orders, with neutral ownership. The Hatchery row still held a dying
Hatchery with zero HP and retained its human owner. Its registered building
count was already zero. These samples bracket the ownership changes
without resolving their exact frontend step. No other human-owned actor
appeared in either sample.

## Frontier outcome check

A separate asset-free ASan and UBSan fixture exercised the original Frontier
outcome function using the normal skirmish build flags. Removing all
structures while leaving owned units kept both the human side and the CPU
sides eligible. Removing the last human actor then produced defeat. In a
separate match, removing the last opposing actor produced victory. This
exercises Frontier's own whole-roster condition.

## Reproduction

The run used JIT mode with no cartridge save input, machine state input,
or memory writes. See the [capture harness](../../experiments/ares-headless/CAPTURE.md).
The tape launches the match through the menus, holds neutral input
until the published human defeat byte changes, then presses A to inspect
the overview. The exact tape and compact metadata are retained privately.
The run ID is `b1e162d9-d5e5-4b64-99eb-9f5fb00a02a4`.

```sh
python3 experiments/ares-headless/capture.py \
  --binary "$PINNED_CAPTURE" --source "$PINNED_ARES_SOURCE" \
  --rom "$OWNED_USA_ROM" --tape "$PRIVATE_CONTROLLER_TAPE" \
  --output "$NEW_PRIVATE_RUN_DIRECTORY" --mode jit --output-budget-gib 1
```

| Input | Pin |
| --- | --- |
| ares commit | `0aafd85789215e84e1e43415c07d4c88461b7899` |
| Capture binary SHA-256 | `d8175bff8c507dd141b234fc60cc92e5c4fffd34a1a4124f6b44b40e173799b5` |
| Capture wrapper SHA-256 | `a9715e1c5ecf46410ff63aca178ff81bc958c9390212343b06ad9f27efe41215` |
| MoltenVK SHA-256 | `432e8880bc83e068f26e47928d01cb34c501694769e8527f34118c93946e6f99` |
| Cartridge SHA-256 | `e7d21880c13953b45b8f8db6b2b6cfa02daa29d35b23799a967e96f21001b020` |
| Private tape SHA-256 | `eb82406c77e79be3ea5907c5047092b0549c1d624134e629c76426165903fbc5` |
