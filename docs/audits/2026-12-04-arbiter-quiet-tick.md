# Skip Arbiter aura work when cloak state is already clear

The P7 source service runs on four of five gameplay updates. It first
clears a temporary aura plane, searches for aura sources and checks
each actor's detection word. The final untracked value retains its
valid countdown. When every living actor already has exactly that
untracked value and the roster has neither an Arbiter nor an
intrinsically cloaked unit, aura and detector traversal cannot
change a live actor.

The quiet pass verifies those conditions on every due tick. Dead
rows use the same normalization as the full path, including the
empty-slot exception. That normalization is idempotent even when
the check later declines. First initialization, stagger reset,
presence of a source, any cloak membership, and any unusual
cache word use the existing full service. There is no saved
state or retained roster from the check.

## P10 Blood Bath

The release control is `02d4cee5`. Ordinary play runs 9,000 inputs
against three named CPUs, followed by paired 1,200-input continuations
from the pause menu and a fresh HOME reload. All 80 world, camera,
completed page, palette and display cuts agree. The pause and
re-exported journals match byte for byte.

| Guest cycles | Release control | Quiet pass |
| --- | ---: | ---: |
| Warm continuation mean | 769,554 | 749,960 |
| Cold continuation mean | 769,090 | 749,486 |
| Cold continuation p95 | 961,071 | 940,976 |
| Cold continuation peak | 1,611,551 | 1,587,373 |
| Arbiter service per cold input | 45,000 | 25,656 |

The full source service handles three stagger resets in 960 due
ticks in this measured window. The mean cycle savings are 2.55%
in both continuations. The P10 cartridge adds 216 bytes of
linked text, has unchanged EWRAM and IWRAM endpoints, and keeps
364 bytes before its stack-aware IWRAM guard. The change is
compiled into P10 and Showcase. Terran, Z10 and Unified produce
the same ROM bytes as the control.

## Active cloak and save checks

A guarded 57,311-input P7 replay has between 48 and 154 live aura
memberships at its 224 sampled cuts. World and unit bytes, both pages,
palette, the displayed page, and the terminal SRAM all match.
Both runs reach the same still-running end state. Measured guest
cycles rise 0.062% in this active campaign. A separate pause at
48 aura and 63 tracked actors writes identical SRAM. Fresh loads and
13 sampled continuation cuts match.

The independent ASan and UBSan differential exercises 131,089
old and guarded source ticks. It covers every cache word at
ordinary and stagger-reset clocks, dead-row normalization before
a late decline, both target lookup paths, changing source owners,
death, reused slots and the real due-tick boundary. Expected
diagnostic counters remain clear when the detailed aura phases are
skipped. The aggregate service timer still counts the quiet pass.

The older single-pass trial spends 0.494% more cycles in the same
feature-active P7 run. Keep that trial out of release. The shortcut
preserves the existing targeting and cloak behavior. Hardware
cadence and a complete current P7 victory remain open.
