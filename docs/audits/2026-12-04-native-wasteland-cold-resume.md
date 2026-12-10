# Native Wasteland save and fresh title resume

Two isolated headless ares processes booted the owned USA cartridge from
reset. The writer started with empty FlashRAM. The reader received only
the cartridge FlashRAM that the writer produced through the in-game save
menu. Both runs used ordinary controller inputs and recorded zero
guest-memory pokes.

R selected the five opening Marines. After C-Right issued Move, all five
had native order 6 at sampled tick 234. Start paused at tick 239. The
paused actor sample at frontend step 6616, tick 240, recorded each Marine's
position and active Move order. Options → Load / Save → Save This Game
wrote the first empty slot. The five selection rings were still visible
when the live game returned to the field.

In the fresh process, Load Saved and A opened the first slot. The first
valid actor sample at frontend step 4311, tick 413, showed the same five
positions, 40 HP per Marine and active Move order 6 on all five. The six
watched selection pointers were zero. The five Marines moved to the same
destinations as in the live continuation. All were idle by sampled tick
453 in the reader and tick 454 in the writer. R filled five selection
slots again at frontend step 4943. The restored HUD showed 40 minerals
and 10/18 supply. The reader left FlashRAM byte-identical.

The comparison covers the five actor records, the inspected selection
slots, and the observed HUD. Arrival ticks are sampled observations on
each run's clock. The earlier [Command Center save test](2026-11-13-n64-t1-save-selection.md)
covers building reselection. The [native campaign victory](2026-11-21-wasteland-opening-cross-platform.md#native-base-approach)
is separate ordinary-play evidence.

## Replay and receipt

Set `CAPTURE` to the pinned frontend's `capture.py`, `BIN` to the
capture binary, `ARES` to its clean ares source checkout, and `ROM` to the
owned USA image. Set `RECEIPT` to the local directory containing the
verified tapes and `OUT` to a private directory with space for both new
captures. The frontend requires a working Metal renderer on macOS.

```sh
python3 "$CAPTURE" --binary "$BIN" --source "$ARES" --rom "$ROM" \
  --tape "$RECEIPT/cold-save-corrected.tape" --output "$OUT/save" \
  --output-budget-gib 1
python3 "$CAPTURE" --binary "$BIN" --source "$ARES" --rom "$ROM" \
  --tape "$RECEIPT/title-load.tape" --output "$OUT/load" \
  --flash-input "$OUT/save/saves/Nintendo 64/game.flash" --output-budget-gib 1
```

| Evidence | Identifier |
| --- | --- |
| ares revision | `0aafd85789215e84e1e43415c07d4c88461b7899` |
| Capture binary SHA-256 | `d8175bff8c507dd141b234fc60cc92e5c4fffd34a1a4124f6b44b40e173799b5` |
| USA ROM SHA-256 | `e7d21880c13953b45b8f8db6b2b6cfa02daa29d35b23799a967e96f21001b020` |
| Writer tape SHA-256 | `fafe4693755360c30999aaee1d23bc6184eb99e4eb660484f3052764a5f9ee67` |
| Reader tape SHA-256 | `53c8716334bc4a1aceb3294984a300279a6870f14f3e4dddb3dbf5a5d20504ff` |
| Written and reloaded FlashRAM SHA-256 | `d49d39bfab86951775a639b2264c05025eb791afbba8d3a31e2ff9edb0cea2c4` |
| Decoded observation JSON SHA-256 | `77ea013266d9d297a34bd4a6815de16c8cddad91f34b02c15000566ea9ed0285` |

The retained private receipt consists of controller tapes, decoded
observations, logs, and hashes.
