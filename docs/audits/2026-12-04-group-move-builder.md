# Group Move during Refinery construction

In a native Blood Bath match, the ordinary group selection includes four
workers and the original Refinery builder. The command wheel offers Move,
Repair and Attack. It leaves the game running. After Move, the other
three SCVs enter observed move order 6. The builder retains order 33
through the last sampled tick. The Refinery's remaining build counter
falls from 512 at tick 843 to 405 at tick 950. Two earlier shortcut
attempts alone could not establish whether the worker received a command.
The successful group command distinguishes active construction from a
menu pause. It leaves cancellation and deliberately interrupted
construction as separate test cases.

The shared GBA group Move now skips an SCV in work range of its own live
foundation. It also omits that worker from the translated formation. The
check runs when the Move is applied, including the delayed command path
where a prior selection is restored temporarily. A builder still walking
to the site accepts Move. Single-worker orders keep their existing rules.

The Terran command-delay fixture failed on the base when the active
builder lost its order. It now verifies that the Refinery continues to
advance while the Marine and en-route SCV move. It also verifies that
changing selection before the order applies preserves the new selection.
A separate paired HOST controller pays for the Refinery using normal
field controls. All 99 held-key transitions match. An L-drag selects the
builder and three other SCVs. During the 30 updates after Move, setup
and timing match through the input and command delay. Build progress
moves from 161 to 165 on the base and from 161 to 193 with the change.
The other three SCVs receive Move in both runs.

A separate Terran ARM replay uses physical key input from a fresh HOME
launch. It chooses Blood Bath, pays for the Refinery, selects the four
workers with an L-drag, and uses the field menu's Move command. The same
input tape runs on the previous and candidate cartridges. Both have
progress 134 before the command. After the same 32 updates, the previous
cartridge has progress 138 and the candidate has 166. All three other
workers take Move on both cartridges. A normal START/B save followed by
a fresh HOME/L load restores the candidate's exact gameplay fingerprint,
construction order and target. SRAM re-exports byte for byte. Thirty
more updates increase progress from 166 to 196.

The previous 30 campaign result files still load into the same
handoffs. All 54 custom-game launch and cold-load cases preserve their
save bytes. The paired release builds match all 1,542 completed frames
in the three existing neutral and input-recorded battle continuations.
These battles retain their roughly 12–16 emulated updates per second.

## Separate performance experiments

On the P10 neutral window a direct aligned scan of unused compact actor
rows saves 0.25% of guest cycles, with the complete unit storage and
completed frames matching at each update. Per-row target occupancy raises
Terran and P10 means by 0.50% and 0.18%. Combining the two contact gathers
raises the Z10 mean by 3.49%. The release leaves those trials out. Preserve
state, both control paths, and per-frame presentation in larger trials.
