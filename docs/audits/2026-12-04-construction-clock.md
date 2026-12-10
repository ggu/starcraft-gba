# Construction timeline cache

The retained construction header used an older wait compiler. For the
Refinery's first construction program, the seven gas-overlay requests
started at source updates 34 through 202. The current compiler produces
32 through 194 because it already uses the corrected duration for each
wait. The selector order is unchanged.

The optional construction bank now records which clock compiled its
timelines. Make refreshes a bank with no matching version even if its
file timestamp is newer. A compile that pins an old header fails at
the include with the regeneration command. The generator replaces the
header and manifest through local temporary files, preserving any
prepared input that was linked at the output path.

The private verification rebuilt all 136 timeline records from the
authenticated script and data tables using the existing prepared frame
catalog. The image bytes, modifier pixels, and catalog were preserved
byte for byte. The construction fixture passed the complete stage,
live builder, pause, and save/reload checks for all three races. This
check covers request metadata and construction playback. The timing of
gas effects created on a live geyser needs a separate runtime witness.

## Native paid Refinery attachment

Two fresh ares processes ran the same ordinary-input Blood Bath route
from empty storage. A third run watched the parent image link every
step. All runs used read-only observations. The Refinery appeared at
native game tick 754. Following the building sprite's links and checking
each image's parent pointer excludes the nearby geyser's ambient images.

| Image | First observed game tick | Attachment age after placement | Retired at tick |
| --- | ---: | ---: | ---: |
| 430 | 792 | 38 | 808 |
| 432 | 817 | 63 | 833 |

Matching records by native tick and observing the parent link resolves
an earlier gap that made image 430 look as if it first appeared at tick
805. The link watch catches it at 792 and while it remains attached at
tick 804. The parent script position advances past the selector-0 gas
request in the same sampled game tick. This establishes linked-image
presence and brackets the first request. Execution order within the
tick, visual scanout and the full sequence of request-to-image mappings
remain open. The tapes, decoder, and capture manifests are retained in
the local qualification folder `native-gas-attachment-sample`.

The GBA loads the generated gas request metadata. Its construction
renderer consumes the root frame and ordinary image layers. To see the
clock issue with directly adding gas requests to the ordinary layer draw,
the Terran stage-zero source clock advances as `floor(4 * progress / 5)`.
It reaches request ticks 32, 59, 86 and 113 at build progress 40, 74, 108
and 142. The stage changes at progress 151, before the final three
request ticks. Resolving the separate lifetime and stage transition
requires a live opcode trace and a GBA playback check.

## Overlapping gas images

An extended neutral continuation repeated the first two attachments
with the same pinned ares source and zero guest-memory writes. Image 430
linked at tick 878 and unlinked at 894. Image 432 linked at 885 and
unlinked at 901. Both remained linked on ticks 885 through 893. The two
images therefore need independent lifetimes in a playback implementation.
Later samples show image 431 and another image 430 after construction
parent layers change. Keep the full simulation and overlay clocks distinct
when comparing construction progress, attachment appearance and pause.

An ordinary-controller branch opens Game Paused while both images are
linked and selects Resume with three Down presses and A. The pause flag
sets at global tick 887 and clears at 935. The linked list and sampled
parent and child frame, script position and wait values stay fixed from
tick 886 through 935. The next animation advance occurs at 936. Images
430 and 432 unlink at global ticks 943 and 950, each 49 ticks later than
in the neutral continuation. The menu pause preserves the remaining
animation time for both images. A stopped or reassigned SCV remains a
separate playback case.

## Native child pose and cancellation

Another read-only ares capture observed 57 active-child samples. Each
frame advances after two native ticks. Active children 430–434 use
script 281 and its eight frames. Child 432 keeps the offset selected
at attachment. The observed offsets are (41, −3) and (2, 3) on two
attachments where the parent is on frame 1 and frame 2 at entry. During the
tick-885 overlap the parent precedes the newer child 432 and then the
older child 430. The extracted depleted branch identifies images
435–439 and five frames. Its runtime lifetime has yet to be captured.

A paired ordinary-input capture selected a paid, unfinished Refinery
with A. The native HUD offered C-Down Cancel. When C-Down took effect
at tick 889, the mineral bank rose from 70 to 145 on the 100-mineral
foundation. The control remained at 70. The same building row became
a neutral geyser with its original 10,000 gas. Both active children
left the draw list immediately, the SCV lost its target, and its order
returned to idle on tick 890. The control's children retired separately
at ticks 894 and 901. Both runs used zero guest-memory writes.
This provides a fixture for distinguishing voluntary cancellation
from building destruction and preserving the resource and refund through
a GBA pause-save and fresh load.

## GBA paid Refinery cancellation

Tap L with the paid, unfinished Refinery selected. Holding L and
dragging still draws the selection box. A normal paid placement marks
its foundation in the Refinery row. The tap refunds three quarters
of its mineral cost, reopens the footprint, clears the working SCV's
build target and preserves the existing geyser balance. An ordinary
combat loss does not follow the voluntary-cancel path.

The Terran controller replay earns a Refinery in Blood Bath and saves
while the SCV is working. An ordinary fresh load restores the active
foundation with its payment. The paired run holds and releases L on
the selected building, while the control advances two neutral updates.
The refund is 75 minerals. Both runs have the same gas balance and site
stock. The cancelled foundation disappears, and its former worker is
idle with no build target. Tapping L again leaves the mineral total
unchanged. Both the old release and the new binary load the cancelled
save successfully.

The payment uses the existing type-local Refinery level field. A first
purchase is marked after its mineral payment commits. Valid recognized
markers on completed, dead or changed-owner Refineries are cleared
during load. An old binary can load an active paid save, complete the
Refinery and write the same marker back. A fresh new binary loads that
journal and clears the stale marker. An older live foundation with
zero stays valid and in progress through an L tap. Separate-process
classic, Terran, Z10 and P10 readers verified the old zero case.

Only the player-paid Refinery is covered. Source gas overlay playback
and cancellation for other buildings remain separate work.

## Native commands while two gas children are attached

With the working SCV as the sole selected unit, three fresh input
branches sent B and A, C-Right and A, or C-Down during the overlap.
Each matched 46 paired neutral ticks for worker position, build
order and target, foundation HP and timer, bank and mining counters,
and the two active links. Images 430 and 432 unlinked at ticks 894
and 901 on each branch. C-Down was a physical-input probe since the
SCV HUD offered no Stop action in this state.

The same SCV accepted C-Right as Move by tick 1360 after the foundation
finished at tick 1356. The command cleared the construction target.
All five emulator runs used zero guest-memory writes. The test leaves
a genuinely abandoned foundation and its resumption unobserved.

## Native resource and waypoint commands at an occupied foundation

B directly over a mineral patch leaves the active builder on its
assigned Refinery. The paired neutral comparison matches 667 ticks
through completion. On the same actor after completion, B changes
the order to gather from that patch. A queued waypoint using Z+B
also preserves construction and matches 774 neutral ticks. It
executes after construction when issued to the freed SCV.

The second SCV can target the occupied foundation with C-Up Repair.
Confirming with A leaves both orders and targets unchanged in the
58-tick comparison. All ten runs use zero guest-memory writes.

## Replacing a lost builder

A separate two-controller Challenger capture used only ordinary
inputs. The second Terran trained a Marine and aimed at the first
Terran's SCV, which was building a paid Depot. An ordinary B command
sent the Marine to attack that exact SCV. Ten hits of six HP killed
the SCV at tick 4357. The same Depot then held at 238.25 HP and 349
build ticks. In the matched control, omitting that B input left the
builder alive and the Depot continued construction.

After the Marine withdrew, group C-Up Repair and confirmation left
the Depot at the same HP and time. The single-worker comparison
started from the same state with one spare SCV selected and the
vacant Depot under the cursor. B assigned that worker to the original
foundation at tick 4524. The same Depot began advancing again at
4654 and finished at tick 5003 with 500 HP. A selected the Depot
instead. Both A and neutral input left its progress unchanged.
Bank and cumulative income maintained the same 100-mineral
placement difference throughout the compared runs.

The private `native-pad2-receipt/builder-loss` bundle retains
the controller tapes, paired cuts and manifest checksums. All
runs recorded zero guest-memory writes.

### GBA contextual build order

Use A with a spare SCV selected and the unfinished structure under
the cursor. This uses the current game's contextual action. A second
worker cannot take over while an active builder already holds the slot.
The command uses the existing build order, target, and progress fields.
It does not allocate a new row or debit resources. Scripted unfinished
sites use the same eligibility where they share an ordinary worker-built
type and owner. Existing saves carry no general origin marker.

In the ordinary-input GBA test, Stop leaves a paid Refinery unfinished.
A different SCV takes it over. The neutral comparison holds its
progress, and the same A input on the previous release selects the
structure without restarting work. The resumed journal cold-loads
both on the current build and on the previous reader. The earlier
reader retains the order and target bytes.

The paired Terran, Z10, P10 and Showcase cases keep the mineral and gas
balances unchanged at the command. All four finish the original
Refinery at 750 HP after a fresh load. The sampled completion checks
are at 630, 750, 840 and 840 updates after loading, respectively.

On the P10 and Showcase input routes, the idle original SCV occupied
the replacement's next step at the edge of the footprint. The previous
reader stalls there. Letting a builder use the existing bounded
idle-ally yield allows it past that point without choosing a new
route. The contact test confirms that idle enemy units keep their
positions and the replacement keeps its construction order.

The active neutral skirmish samples cost 0.07% more in Terran and P10
and 0.13% more in Z10. Stored frame pixels and the sampled saved
worlds match in these unrelated battles.

### Native worker groups

Two replays begin with three spare SCVs selected and the cursor over
the same vacant Depot, before opening any special Repair command.
They differ in one eight-step ordinary B input. At tick 4457 all
three selected SCVs acquire build order 0x21 and target that Depot.
The same foundation first advances at tick 4516. Two SCVs clear
their targets at 4551 and 4571. The third retains its target until
completion at 4865. The foundation reaches 500 HP, and the mineral
bank never incurs a second charge. Neutral input leaves the same
foundation at 238.25 HP with 349 ticks remaining through tick 5048.
Both runs use zero guest-memory writes.

The GBA contextual action currently dispatches one selected worker.
Group travel, choice of the worker who stays, and persistence of the
group's outstanding orders need separate GBA checks.
