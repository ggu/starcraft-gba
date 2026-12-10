# Frontier global code-generation levers (2026-12-09)

Seven earlier rounds optimised single passes by hand. This round looks at
the levers that act on all code at once: compiler and linker options,
interworking veneers, library routines and memory timing. It covers the
Frontier cartridges only. The default build and the ROM-derived `SC64_*`
profiles keep their flags and stay byte-identical.

All cycle figures come from mGBA 0.10.5 through a local profiling runner
built from `tools/sc64_headless_replay.c` with `-DSC64_HEADLESS_PROFILE`.
None was measured on a physical GBA. Section "What the emulator models"
says what the counts do and do not include.

The base is `claude/perf-integration` at `8d7a56f`.

## What ships

`mk/frontier/Makefile` now passes `FRONTIER_CODEGEN_FLAGS` to the Frontier
links (the three faction cartridges, Frontier Skirmish and the pacing
probe):

```make
FRONTIER_CODEGEN_FLAGS ?= -flto -flto-partition=one -DGBA_IWRAM_NOINLINE -DGBA_WORD_MEMORY
```

* **`-flto -flto-partition=one`.** Whole-program optimisation over
  `common/` and `starcraft/` in one partition. One partition keeps every
  static object's ELF name (no `.lto_priv.N` suffixes), so the replay,
  state-digest and frame tools read the same 178 objects as before.
* **`GBA_IWRAM_NOINLINE`.** Adds `noinline` to the `HOT` and
  `FRONTIER_OPTIONAL_HOT` macros of `common/gba.c`. Without it, LTO inlined
  the IWRAM ARM function `gfx_frontier_unit_ring` into its ROM Thumb caller,
  which cost 9.6k cycles at the units p95. With it, the IWRAM function set
  is unchanged. `GBA_HOT`, used by engine code inside `game.c`, is not
  touched: IWRAM-to-IWRAM inlining there stays as it was.
* **`GBA_WORD_MEMORY`.** `memcpy` and `memcmp` in `common/memory.c` use
  word loops when both pointers are word-aligned, the length is at least 8
  and the whole range lies in EWRAM or IWRAM (or ROM, for a `memcpy`
  source). Every other case, including SRAM, takes the old byte loop.
  `memcmp` compares words until two differ and then finds the first
  differing byte with the byte loop, so its result is exactly the byte
  version's.

Two more source annotations:

* `common/gba.h` marks `gba_keys`, `gfx_begin`, `gfx_begin_preserve`,
  `gfx_end`, `audio_update`, `game_update` and `game_render` with
  `GBA_FRAME_ENTRY` (`noinline, noclone` on GCC, `noinline` on clang). LTO
  otherwise inlines these called-once functions into `main`. The replay
  tools set their input breakpoint on `gba_keys`, and the frame accounting
  anchors on the others. No caller of these functions is in the same
  translation unit as the definition, so without LTO the attribute changes
  nothing.
* `common/gba.c` has an off-by-default `GBA_EWRAM_ONE_WAIT` flag for the
  proposal below. No build enables it.

The default ROM (`8c63b200…`) and the Terran Transport1 ROM (`97733b74…`)
are byte-identical to the base.

## Results, base `8d7a56f` against this branch, Foundry

Busy cycles per update, mean / p95 / max. Busy is all main-loop work
except the VBlank wait. The deadline is two VBlanks, 561,792 cycles.

| Benchmark (updates) | Base busy | This branch busy | Change | `game_update` mean | Slack (561,792 − max) |
| --- | ---: | ---: | --- | --- | --- |
| combat-effects (604) | 390,301 / 442,478 / 498,049 | 381,651 / 430,458 / 484,229 | −2.2% / −2.7% / −2.8% | 150,495 → 151,447 | 63,743 → 77,563 |
| full-melee (201) | 400,556 / 468,870 / 500,497 | 391,395 / 459,025 / 491,574 | −2.3% / −2.1% / −1.8% | 150,044 → 150,818 | 61,295 → 70,218 |
| mass-move (601) | 242,080 / 266,841 / 509,408 | 237,803 / 261,489 / 504,547 | −1.8% / −2.0% / −1.0% | 120,241 → 120,391 | 52,384 → 57,245 |
| crowded-routes (615) | 350,349 / 391,177 / 419,737 | 339,669 / 378,485 / 407,767 | −3.0% / −3.2% / −2.9% | 109,262 → 109,909 | 142,055 → 154,025 |
| worker-economy (601) | 198,204 / 217,959 / 268,201 | 191,590 / 211,174 / 261,933 | −3.3% / −3.1% / −2.3% | 51,461 → 51,550 | 293,591 → 299,859 |

Every presented interval in every window is two VBlanks in both builds; no
update exceeds the deadline.

### Where the cycles went (combat-effects, mean per update)

| Category | Base | This branch | Change |
| --- | ---: | ---: | ---: |
| game_update | 150,495 | 151,447 | +952 |
| terrain | 40,102 | 37,239 | −2,863 |
| units | 85,481 | 83,332 | −2,149 |
| audio | 15,392 | 13,347 | −2,045 |
| HUD | 13,857 | 13,122 | −735 |
| other (glue, cursor, selection) | 20,260 | 19,845 | −415 |
| main loop | 636 | 519 | −117 |

The drawing side gains from cross-file inlining. For example,
`gfx_repeat_scanline` (ROM) now sits inside its only caller, the IWRAM
band painter `frontier_terrain_mixed_band`, which is most of the terrain
gain. The audio category (the `game_audio_*` code inlined in
`game_render`) is 2.0k cycles lower: it is the same source compiled in a
different context. I did not trace that further. The largest single
effect is on calls from ROM
Thumb code into IWRAM ARM code. Without LTO, `game.c` sees the `gba.h`
declarations, which lack `long_call`, so it emits a plain `bl`. The linker
then routes the call through a ROM `__x_from_thumb` veneer (`bx pc`, then
an ARM `ldr pc` fetched from the 16-bit ROM bus). With LTO the compiler
sees the definition's `long_call`. It loads the address (`ldr rN, =f`)
and calls a local `bx rN` stub inside the calling function. Measured over the whole frame
(per-PC profile, combat-effects):

| Self cycles per update | Base | LTO + kept IWRAM |
| --- | ---: | ---: |
| Interworking veneers (`_from_thumb`, `_from_arm`, `_veneer`) | 5,754 | 753 |
| `memcpy` + `memcmp` + `memset` (before word loops) | 4,474 | 1,937 |
| libgcc division (`__udivsi3`, `__divsi3`, wrappers) | 7,351 | 7,331 |

Veneer symbols fall from 46 to 35. Of the 35 that remain, 26 are for
IWRAM code calling ROM Thumb functions, and 9 are for Thumb code calling
the ARM-mode libgcc division routines, or for those routines calling each
other. Together they cost 753 cycles per update.

`game_update` is 0.5–0.6% slower in the battles. Nearly all of it is
`nearest_enemy_typed` (IWRAM ARM, +947 cycles per update). It makes the
same calls in both builds, but LTO allocates its registers differently and
evaluates its entry range checks into flags instead of branching. Turning
off IPA value ranges (`-fno-ipa-vrp`) or IPA constant propagation
(`-fno-ipa-cp`) does not change that function's code (644 bytes in all
three builds) and makes IWRAM 104–136 bytes larger, so neither was kept.
The net effect is still a gain in every window.

### Memory (bytes)

| | ROM text (Foundry / Rovers / Bulwark) | IWRAM used | Before IWRAM guard | EWRAM `.data` + `.bss` | Stack reserve |
| --- | --- | ---: | ---: | ---: | ---: |
| base `8d7a56f` | 116,520 / 116,536 / 116,560 | 18,744 | 2,248 | 72 + 82,404 | 13,512 |
| this branch | 115,916 / 115,932 / 115,964 | 18,768 | 2,224 | 72 + 82,432 | 13,488 |
| change | −604 / −604 / −596 | +24 | −24 | +28 | −24 |

* The IWRAM change is compiler-driven only. The IWRAM function set is the
  same: no function enters or leaves IWRAM. `frontier_terrain_mixed_band`
  grows by 152 bytes because it now holds the inlined
  `gfx_repeat_scanline`, and the linker drops two `_from_*` veneers.
  Smaller differences in several IWRAM functions offset part of that. The
  guard, linker limits and stack top are unchanged.
* EWRAM `.bss` grows 28 bytes: LTO lays out and keeps static objects
  differently. The state digest still lists the same 178 objects in both
  builds.
* Stack low point in the windows (System mode, bytes below the top):
  combat-effects and full-melee 864 → 880, worker-economy 796 → 812,
  crowded-routes and mass-move 2,212 → 2,244. IRQ mode
  uses 24 bytes in both. More than 11 KiB of the reserve stays unused.

## Configurations tried

One variable at a time against the base, Foundry. Busy mean / p95 / max
change; ROM text and IWRAM in bytes. combat-effects unless noted.

| Configuration | Busy change | ROM text | IWRAM (before guard) | Verdict |
| --- | --- | ---: | --- | --- |
| base `-O2` | — | 116,520 | 18,744 (2,248) | |
| `-flto` (several partitions) | not measurable | 117,308 | 18,184 | 199 static objects renamed `*.lto_priv.N`; the replay tools cannot find `u` |
| `-flto -flto-partition=one` | −0.9% / **+0.8%** / +0.6%; full-melee −0.2% / −0.5% / −0.6% | 116,476 | 18,184 (2,808) | lost: `gfx_frontier_unit_ring` inlined from IWRAM into ROM (units p95 +9.6k) |
| … + `GBA_IWRAM_NOINLINE` | −1.9% / −2.6% / −2.8%; full-melee −2.1% / −1.9% / −1.8% | 115,636 | 18,768 (2,224) | kept |
| … + `GBA_WORD_MEMORY` (**shipped**) | −2.2% / −2.7% / −2.8%; full-melee −2.3% / −2.1% / −1.8% | 115,916 | 18,768 (2,224) | **shipped** |
| … + `-falign-functions=4 -falign-loops=4 -falign-jumps=4` | −2.2% / −2.7% / −2.7% | 116,716 | 18,768 | lost to the shipped set by 0.05% and costs 800 bytes |
| … + `-falign-loops=4` | −2.2% / −2.7% / −2.7% | 116,148 | 18,768 | same |
| … + `-fno-ipa-vrp` or `-fno-ipa-cp` | not run | 116,108 / 116,296 | 18,872 / 18,904 | `nearest_enemy_typed` unchanged; IWRAM grows |
| `-flto -flto-partition=one -Os` | — | — | — | GCC 13.2 emits ARM instructions into a Thumb function (`Thumb does not support conditional execution`); does not build |
| `GBA_WORD_MEMORY` alone | −0.40% / −0.37% / −0.16% | 116,952 | 18,744 | kept as part of the shipped set |
| `-fbuiltin` (after `-ffreestanding`) | emulator hangs | 115,728 | 18,616 | **bug**: GCC turns the byte loops in `memset` and `strlen` into calls to themselves (infinite recursion) |
| `-fbuiltin -fno-tree-loop-distribute-patterns` | −0.01% / −0.00% / −0.00%; full-melee −0.01% / −0.02% / −0.02% | 115,704 | 18,752 | no gain |
| `GBA_WORD_MEMORY -fbuiltin -fno-tree-loop-distribute-patterns` | −0.41% / −0.38% / −0.16% | 116,136 | 18,752 | no gain over word loops alone |
| `-falign-functions=4 -falign-loops=4 -falign-jumps=4` | −0.21% / −0.18% / −0.13% | 117,320 | 18,744 | small; does not add to LTO |
| `-O3` | −2.5% / −2.5% / −2.1% | 140,608 | 22,880 (**−1,888**) | rejected: IWRAM exceeds the guard (measured with `--noinhibit-exec`) |
| `-O2` + `-fipa-cp-clone -funswitch-loops -fpeel-loops -fpredictive-commoning -fgcse-after-reload -fsplit-paths` | not run | 124,760 | 21,224 (**−232**) | rejected: does not fit |
| `-finline-limit=200` | −1.5% / −1.0% / −0.9% | 147,212 | 20,864 (128) | lost: smaller gain than the shipped set, +30 KiB ROM, and it leaves 128 bytes of IWRAM |
| `-Os` | **+21.1% / +23.3% / +20.2%**; 12 updates over the deadline | 96,988 | 15,832 (5,160) | lost |
| `-O2 -fno-reorder-blocks-and-partition -fno-schedule-insns2` | identical ROM | 116,520 | 18,744 | no effect |

Options that do not apply here, and why:

* `-mtune`: `-mcpu=arm7tdmi` already tunes for the ARM7TDMI.
  `-fomit-frame-pointer` is already on at `-O2`.
* `-fno-plt`, `-fno-semantic-interposition` and visibility options do
  nothing for a static bare-metal link. LTO with one partition already
  makes every function local.
* `-mno-thumb-interwork` would break the ARM/Thumb calls the engine relies
  on.
* **Section ordering in ROM.** The cartridge bus has no cache, and the
  prefetch buffer restarts at every branch target. Whether two hot
  functions sit next to each other does not change a fetch's
  sequential or non-sequential timing. Only crossing a 128 KiB ROM page
  turns a sequential fetch into a non-sequential one, and the hot Thumb
  code is all in the first 128 KiB. Nothing to gain.
* **Thumb switch helpers** (`__gnu_thumb1_case_*`) and `__call_via_rN`:
  neither appears in the ELF.
* **libgcc division.** The `thumb/nofp` multilib's `__udivsi3` and
  `__divsi3` are ARM code in ROM, reached through `_from_thumb` veneers.
  They cost 7.3k cycles per update in combat-effects, 5.2k of it in the
  death-effect drawing. A BIOS `SWI 6` call adds the SWI entry and exit
  to a division loop, and it was not measured here. An IWRAM copy of the
  routine would be a source-level IWRAM placement, which this round does
  not add. The cheapest
  exact fix is to remove those divisions at the call sites in the drawing
  code. That is a code change for a drawing round, not a build lever.
* **`const` tables in ROM or EWRAM.** With WAITCNT 3,1, a non-sequential
  16-bit ROM read costs 4 cycles, against 3 in EWRAM. A 32-bit read costs
  6 in both. Moving a table means placing it by hand in source or in the
  linker script. That is outside this build-only round, and the gain is at
  most one cycle per halfword read. Not pursued.

## Equality

For each benchmark below, the base and this branch were run with the same
buttons. Then `frontier_dense_bench.py compare` (state digest of every
named RAM object after every update, and the exported SRAM) and the
presented-page and displayed-frame hashes of `frame-compare` were checked:

| Cartridge | Benchmark | Updates | Objects compared | Mismatched | Objects in one build only | SRAM equal | Page / displayed-frame mismatches |
| --- | --- | ---: | ---: | ---: | ---: | --- | --- |
| Foundry | combat-effects | 604 | 178 | 0 | 0 | yes | 0 / 0 |
| Foundry | full-melee | 201 | 178 | 0 | 0 | yes | 0 / 0 |
| Foundry | mass-move | 601 | 178 | 0 | 0 | yes | 0 / 0 |
| Foundry | crowded-routes | 615 | 178 | 0 | 0 | yes | 0 / 0 |
| Foundry | worker-economy | 601 | 178 | 0 | 0 | yes | 0 / 0 |
| Rovers | crowded-routes | 615 | 178 | 0 | 0 | yes | 0 / 0 |
| Bulwark | combat-effects | 604 | 178 | 0 | 0 | yes | 0 / 0 |

`compare` gives `identical: true` and `frame-compare` gives equal page
sequences for all seven. Rovers `crowded-routes` and Bulwark
`combat-effects` give exactly the Foundry figures in every column, in
both builds. Every configuration in the matrix above that ran in the
emulator (30 runs) also gave `identical: true` state, equal SRAM and equal
pages against the base. That includes `-O3`, `-Os` and
`-finline-limit=200`. No configuration exposed a state or pixel
difference.
The one defect found is the `-fbuiltin` self-recursion, which hangs at
boot rather than changing output.

* **Late-update census and win tapes.** `tools/frontier_late_census.py run`
  replayed all 26 in-tree tapes on the shipped Foundry cartridge with the
  plain runner. Every one of the 516,767 play updates presents after
  exactly two VBlanks; none takes three or more. Every tape reaches its
  recorded result. The census checks that each of the 21 win tapes
  reaches the result screen, won, on its recorded `game_tick`, and that
  each of the 5 battle tapes is still in play on its recorded tick. The
  largest `game_update` is the known mass-order spike in
  `transit-yard-foundry-mass-move`: 376,505 cycles, against 376,842 on the
  base (from the `claude/perf-integration` census comment). Next come
  `stone-gardens-bulwark-mixed-three-cpu-team` at 255,360 (base 255,021),
  the FFA at 249,586 (base 252,053) and the dense team window at 242,953
  (base 242,484).
* **Host checks.** `test-frontier-{command-band,factions,minimap,packed-actors,ring,route-cache,steering,target-grid,terrain-spans,visibility-spans}`
  and `test-original-skirmish` pass, including the actor-mirror check
  (`SC_FRONTIER_ACTOR_XY_VERIFY`) and the route-equivalence test
  (`test-frontier-route-cache`).
* **Host frame trace.** `tools/frontier_render_trace.py compare`, with the
  driver built from the base tree and from this tree, finds every presented
  page and RGB frame identical on `transitions` and all 26 tapes: 526,899
  updates. The host build does not use the cartridge flags, so this
  checks the source annotations. The emulator equality above checks the
  LTO code.

## Proposal: one EWRAM wait state (not enabled)

The engine reads 88-byte unit records, the terrain source and many tables
from the 256 KiB on-board work RAM (EWRAM). By default EWRAM has two wait
states: 3 / 3 / 6 cycles for 8 / 16 / 32-bit accesses. The undocumented
Internal Memory Control register at `0x04000800` can select one wait
state (2 / 2 / 4 cycles).

### How the emulator models it

mGBA 0.10.5 models the register:

* `src/gba/io.c` keeps `0x800`/`0x802` in spare I/O slots
  (`REG_INTERNAL_EXWAITCNT_LO/HI`). It resets them to `0x0020`/`0x0D00`,
  which is the hardware value `0x0D000020`.
* A write to `0x04000802` (a 32-bit write to `0x04000800` is split into
  both halves by `GBAIOWrite32`) calls `GBAAdjustEWRAMWaitstates`
  (`src/gba/memory.c`). That sets the EWRAM wait to `15 − bits 24–27`: 1 for
  `0x0E`. 16-bit accesses then take `wait` extra cycles and 32-bit
  accesses `2 × wait + 1`. A value of 15 (0 waits) is refused with a log
  message, where hardware locks up.
* The headless runner uses the stock GBA core and memory model, so it
  exercises this path. It does not model the register's 64 KiB mirrors or
  any lock-up.

### Measured gain

`-DGBA_EWRAM_ONE_WAIT` makes `gba_init` write `0x0E000020` to
`0x04000800`. It runs on top of the shipped configuration. Busy mean / p95 /
max, Foundry:

| Benchmark | Shipped build | + `GBA_EWRAM_ONE_WAIT` | Change | `game_update` mean | Slack |
| --- | ---: | ---: | --- | --- | --- |
| combat-effects | 381,651 / 430,458 / 484,229 | 369,300 / 416,756 / 465,517 | −3.2% / −3.2% / −3.9% | 151,447 → 142,554 | 77,563 → 96,275 |
| full-melee | 391,396 / 459,025 / 491,574 | 379,477 / 444,835 / 477,594 | −3.0% / −3.1% / −2.8% | 150,818 → 142,513 | 70,218 → 84,198 |
| mass-move | 237,803 / 261,489 / 504,547 | 228,225 / 250,857 / 492,306 | −4.0% / −4.1% / −2.4% | 120,391 → 113,584 | 57,245 → 69,486 |
| crowded-routes | 339,669 / 378,485 / 407,767 | 328,750 / 365,526 / 392,665 | −3.2% / −3.4% / −3.7% | 109,909 → 102,687 | 154,025 → 169,127 |
| worker-economy | 191,590 / 211,174 / 261,933 | 185,739 / 204,621 / 255,818 | −3.1% / −3.1% / −2.3% | 51,550 → 48,261 | 299,859 → 305,974 |

`compare` and `frame-compare` against the shipped build give identical
state (178 objects, every update), SRAM and presented pages in all five
windows. Wait states change timing only. On its own on the
`-O2` base, the flag gives −3.2% / −2.9% / −3.7% on combat-effects and
−2.9% / −3.0% / −2.8% on full-melee. Most of the gain is in `game_update`
(−8.9k cycles per update in combat-effects, −5.9%). The unit records,
buckets and fog all live in EWRAM.

### Hardware compatibility

From GBATEK, "GBA System Control", section "4000800h - 32bit - Undocumented
- Internal Memory Control (R/W)"
(<https://problemkaputt.de/gbatek.htm>):

* "Supported by GBA and GBA SP only - NOT supported by DS (even in GBA
  mode)."
* "Also supported by GBA Micro - but crashes on "overclocked" WRAM
  setting."
* "Initialized to 0D000020h (by hardware)."
* Bits 24–27: "Wait Control WRAM 256K (0-14 = 15..1 Waitstates,
  15=Lockup)".
* "The default value 0Dh in Bits 24-27 selects 2 waitstates for 256K WRAM
  (ie. 3/3/6 cycles 8/16/32bit accesses)."
* "The fastest possible setting would be 0Eh (1 waitstate, 2/2/4 cycles
  for 8/16/32bit), that works on GBA and GBA SP only, the GBA Micro locks
  up with that setting (it's on-chip RAM is too slow, and works only with
  2 or more waitstates)."
* The register "is mirrored across the whole I/O area (in increments of
  64K)".

What this means for the owner:

* **GBA and GBA SP:** GBATEK says `0x0E` works. The owner's GBA SP is in
  this group. GBATEK gives no source for that claim, and individual units
  may vary, so a long soak test on the owner's own hardware would be the
  real evidence.
* **Game Boy Micro:** locks up. A cartridge that writes `0x0E`
  unconditionally would not run on it.
* **Nintendo DS / DS Lite in GBA mode:** the register does not exist.
  GBATEK says it is not supported. The write should have no effect, so the
  game runs at the default two waits, but the DS behaviour is not
  documented beyond that line.
* **Game Boy Player and flash carts:** GBATEK says nothing.
* Detecting a Micro at run time has no documented, reliable method. So the
  setting should stay behind an explicit user option (default off), not a
  silent default, if the owner wants it at all.

The flag stays off. No Makefile enables it.

## What the emulator models

From the mGBA 0.10.5 source in the local playtest tree, and the runner's
configuration:

* **Wait states: modelled.** Each memory region has 16 and 32-bit,
  sequential and non-sequential wait counts (`src/gba/memory.c`).
  `GBAAdjustWaitstates` applies WAITCNT. The cartridge's `0x4317`
  (WS0 3,1, SRAM 8, prefetch on) is used as written. EWRAM waits follow
  `0x04000800`, as above.
* **Prefetch: modelled, simplified.** The older note
  (`2026-11-10-busy-combat-profile`) says mGBA does not model the
  cartridge prefetch buffer. For 0.10.5 that is not right.
  `GBAMemoryStall` runs when code executes from ROM with WAITCNT bit 14
  set. On every non-ROM data access, and on the internal cycles of
  multiplies, it assumes the buffer fetches sequential halfwords during
  the stall, up to eight. It then removes those fetches' wait cycles from
  the following opcode fetches. What it leaves out:
  * idle (I) cycles of other instructions, such as register-specified
    shifts and the internal cycle of a load, beyond what the load's
    `wait += 2` covers;
  * ROM data reads (literal pools, `const` tables) that interrupt a fetch
    in progress, and the exact penalty when a branch discards a
    partly-fetched halfword;
  * the "prefetch disable bug" GBATEK describes.
* **DMA: modelled with region wait states.** The DMA engine charges
  source and destination waits per unit. CPU stalls while DMA runs are
  counted in the busy cycles. The page clear and terrain row copies use
  DMA.
* **IRQ latency: modelled as a fixed 7-cycle delay** (`GBA_IRQ_DELAY`).
  The handler's cycles are counted as `irq`.
* **VRAM, palette and OAM contention: not modelled in Mode 4.**
  `GBAMemoryStallVRAM` adds stalls only in Mode 2 with both backgrounds on.
  In Mode 4 the CPU's VRAM accesses during HDraw cost only their base wait.
* **Cycle counting itself** comes from the emulator's per-instruction
  timing. The runner steps one instruction at a time and reads the global
  clock. That does not change the emulated timing.

Which way hardware is likely to differ: prefetch credit for I cycles would
make ROM Thumb code faster on hardware than here. ROM data reads breaking
a prefetch, and VRAM contention while the display is drawing, would make
it slower. The counts above cannot say which effect is larger. Relative
comparisons between builds are what this note relies on. Absolute margins
to the deadline are emulator figures.

## Commands

```sh
make frontier-factions
cc -std=gnu11 -O2 -DM_CORE_GBA -DUSE_DEBUGGERS -DBUILD_STATIC -DSC64_HEADLESS_PROFILE \
   -I$MGBA/include -I$MGBA_BUILD/include tools/sc64_headless_replay.c \
   $MGBA_BUILD/libmgba.a -lm -lpthread -o RUNNER
python3 tools/frontier_dense_bench.py frame RUNNER BENCH --cartridge C --build DIR --output OUT
python3 tools/frontier_dense_bench.py frame-compare BASE_OUT OUT
python3 tools/frontier_dense_bench.py compare BASE_OUT OUT
python3 tools/frontier_dense_bench.py run RUNNER combat-effects --profile --no-digest --build DIR --output OUT
python3 tools/frontier_late_census.py run PLAIN_RUNNER --output DIR --cartridge foundry --build DIR
make FRONTIER_CODEGEN_FLAGS='…' build/frontier-foundry.elf   # one configuration
```

The local runner copy that measured these figures also widens the
profiler's ROM window from 128 to 256 KiB (`0x08020000` → `0x08040000`),
so that the `-O3` and `-finline-limit` builds, whose code passes 128 KiB,
could be anchored. The window affects only the profiling counters. The
emulation is the same, and the base figures reproduce the
`claude/perf-integration` comment exactly.
