# Reusing an exact field after route-slot rotation

A complete wide route can leave its logical slot but remain in the
existing parked backing. Keep checking the live source slot first.
An exact singleton-seed field can also come from the parked backing
when the recorded goal and pointer still identify that backing and
the output pointer differs. The loan leaves the parked key and bytes
alone. It uses the existing exact field copy and memo admission path.

The sanitizer fixture recreates a same-slot rotation between two
goals with the same singleton seed. It compares all packed directions
against the scalar flood. A changed grid, incorrect retained key or
backing, output alias, and released tail cannot satisfy the loan.

## Dense battle timing

The exact release comparison uses source tree `3031c0c4`. At Z7 input
136795, goal 10839 borrows the parked field for goal 10711. Both
single-seed routes reach 9,774 cells and return the same 6,144-byte
field. The wide helper drops from 776,209 to 80,626 guest cycles.
All 23 wide results and the primary memo before and after every
helper call match. The whole input drops from 7,870,554 to 7,171,723
cycles, or 8.88%. This removes one of six full floods at that input.

Across 4,901 inputs, total cycles fall from 7,272,508,096 to
7,271,657,920. p95 falls from 2,364,605 to 2,364,379 cycles. All frame
and route counters, 72 world and view samples, and displayed pages
match. The 115-sample Z9 victory continuation and fresh handoff retain
the same clocks, pixels and SRAM bytes. Terran, P10, Showcase and
Unified match the baseline ROM bytes. The measured peak shrinks
while the dense battle still advances at about 11.23 updates per
second in mGBA.
