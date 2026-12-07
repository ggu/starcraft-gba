# Frontier construction with several workers

Frontier construction follows one rule. A foundation is paid in full once,
when it is placed, and it has at most one builder. Each update, a builder
within working range adds one unit of progress. Progress belongs to the
foundation while it stands. When its builder walks away or dies, the
progress stays where it is. Another of the player's workers can resume it
without paying again. A destroyed foundation is lost and is not refunded.
Only a player's Refinery foundation can be cancelled, which refunds 75% of
its cost. A worker assigned to a foundation that is cancelled, destroyed
or completed becomes idle with no target.

| Case | Behaviour |
| --- | --- |
| A second worker targets an attended foundation | Refused. The A prompt does not offer RESUME, and pressing A changes no order or balance. Progress still advances by one per update. |
| The builder is moved away | The foundation keeps its progress and does not advance. Any player worker, including the first one, can resume it. Only one can hold it at a time. |
| The builder is killed and nobody takes over | The foundation keeps its progress indefinitely. A later worker can resume and finish it with no new charge. A finished depot adds supply once. |
| A CPU builder is killed | **Unchanged; owner decision.** No CPU worker ever resumes the foundation. It keeps its progress with no builder, and no worker holds a dead order. The CPU cannot place a second barracks while it stands, so it never trains fighters again in that match. |
| A Refinery is cancelled with its builder en route | Refunds 75 minerals once. The builder becomes idle at once, and a second cancel does nothing. |
| An attended foundation is destroyed | No refund. The builder keeps its order until its next update, then becomes idle. A save taken between the destruction and that update loads with the same result. A new foundation in the freed slot never adopts the old builder. |
| A worker resumes a foundation while carrying cargo | **Changed.** The worker now keeps its cargo and delivers it on its next mining trip. Previously, resuming deleted up to eight carried minerals, while placing a foundation did not. |

## Decisions for the owner

1. **One builder per foundation.** This is the existing rule. Builders do
   not stack, so adding workers never speeds construction.
2. **No refund for destroyed foundations. Refinery-only cancel at 75%.**
   Depots, Barracks and other foundations cannot be cancelled. Extending
   cancel to them would need a paid-foundation marker in the building row,
   so campaign-scripted foundations are not refunded. That marker is not
   small, so it was not added here.
3. **CPU resumption, not implemented.** The proposed rule is that a CPU in
   skirmish sends its nearest free worker to an unattended foundation of
   its own, one per 60-update planning round. The fix adds 27 lines to
   `skirmish_adapter.h`, and it was tried. It changes the recorded
   `transit-yard-two-cpus` win tape in mGBA, which now wins at frame 11,097
   instead of 11,158. Adopting it means re-recording or re-baselining the
   affected Frontier win and battle tapes, so it is left for the owner.
4. **Resume keeps cargo.** This applies to Frontier builds only. The
   default non-Frontier profile still clears cargo on resume. The
   ROM-derived profiles are unchanged.

## Checks

```sh
make test-frontier-multi-builder   # also part of make test / ./dev test
```

`tests/frontier_multi_builder.c` runs each case on Foundry's Transit Yard
against one CPU, under ASan and UBSan. It takes each case to a mid-case
point, such as an attended foundation, an abandoned one, a builder en
route, a dead target or an orphaned CPU foundation. There it saves with
START and B, then plays the uninterrupted control for 60 updates and
checks the case's rules. A fresh process boots from only that case's SRAM
and loads with B on the title. It must match the save, the control at +1
and the control at +60, and pass the same rule checks.

These are host results. No ARM replay covers these cases yet.
