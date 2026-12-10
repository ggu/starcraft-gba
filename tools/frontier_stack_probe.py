#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Stack high-water marks of a whole Frontier session, from IWRAM contents.

The emulator starts with IWRAM cleared and nothing but the two stacks
writes between the end of the IWRAM code (__iwram_end) and the IRQ stack
top. After a session, the lowest nonzero byte below each stack top is that
stack's high-water mark. A frame whose lowest bytes were only ever written
with zeros reads a few bytes shallower, so this is a measurement, not a
bound; tools/gba_iwram_hot.py check gives the static bound. The runner is
any build of tools/sc64_headless_replay.c, and it is only read from.

A session is ``transitions`` (the scripted pause, save, load, restart,
order list, order modes, build placement, box selection and edge scrolling
of tools/frontier_render_trace.py, after a played prefix) or a win case
played to its result screen, then A and START to leave it. Marks are
recorded after the title, after match setup, every --every updates and at
the end, so the update that first deepens a stack is bracketed.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import frontier_render_trace as trace  # noqa: E402
import frontier_win_replay as win  # noqa: E402

SYSTEM_STACK_TOP = 0x03007E00  # common/start.s
IRQ_STACK_TOP = 0x03007FA0


def read_block(replay, start, end):
    data = bytearray()
    for address in range(start, end, 512):
        data += replay.read(address, min(512, end - address))
    return bytes(data)


def marks(replay, iwram_end):
    """Bytes in use below each stack top, from the lowest nonzero byte."""
    low = read_block(replay, iwram_end, IRQ_STACK_TOP)
    system = low[:SYSTEM_STACK_TOP - iwram_end]
    irq = low[SYSTEM_STACK_TOP - iwram_end:]

    def depth(block, top):
        for i, byte in enumerate(block):
            if byte:
                return top - (top - len(block) + i)
        return 0
    return {"system_bytes": depth(system, SYSTEM_STACK_TOP), "irq_bytes": depth(irq, IRQ_STACK_TOP)}


def session(runner, build, cartridge, name, output, every):
    rom = build / f"Frontier-{cartridge.title()}-GBA.gba"
    elf = build / f"frontier-{cartridge}.elf"
    sym, sizes = win.symbols(elf), win.symbol_sizes(elf)
    iwram_end = sym["__iwram_end"]
    if name == "transitions":
        edges, end = trace.transitions(cartridge)
        # The script can put two edges on one update; the later one is what
        # the host driver holds for that update, and buttons need one edge.
        last = {}
        for tick, mask in sorted(edges, key=lambda e: e[0]):
            last[tick] = mask
        edges = sorted(last.items())
        result_update = None
    else:
        edges, _, result_update = win.case_inputs(trace.case(name), cartridge)
        edges = list(edges)
        t = max(result_update, max(tick for tick, _ in edges) + 1)
        edges += [(t, win.KEY_A), (t + 2, 0), (t + 40, 8), (t + 42, 0)]
        end = t + 120
    output.mkdir(parents=True)
    proc, replay, log = win.physical.start(runner, rom, output, sym, sizes)
    record, screens = [], set()
    try:
        def checkpoint(label):
            screen = win.read_value(replay, sym, sizes, "screen", 4)
            screens.add(screen)
            record.append({"after_update": replay.completed, "label": label, "screen": screen,
                           **marks(replay, iwram_end)})
        replay.play_to(win.TITLE_UPDATE, edges)
        checkpoint("title")
        replay.play_to(win.SETUP_UPDATE, edges)
        checkpoint("setup")
        stops = list(range(win.SETUP_UPDATE + every, end, every)) + [end]
        if result_update is not None:
            stops = sorted(set(stops) | {result_update})
        for stop in stops:
            replay.play_to(stop, edges)
            checkpoint("result" if stop == result_update else "play")
            if stop == result_update:
                won = win.read_value(replay, sym, sizes, "won", 4)
                if record[-1]["screen"] != win.SCREEN_RESULT or won != 1:
                    raise RuntimeError(f"{name}: not won on the result screen at update {stop}")
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
        log.close()
    deepest = max(record, key=lambda r: r["system_bytes"])
    first = next(r for r in record if r["system_bytes"] == deepest["system_bytes"])
    return {"cartridge": cartridge, "session": name, "updates": end, "result_update": result_update,
            "iwram_end": f"{iwram_end:08x}", "screens_seen": sorted(screens),
            "system_bytes": deepest["system_bytes"], "system_first_seen_by_update": first["after_update"],
            "irq_bytes": max(r["irq_bytes"] for r in record), "checkpoints": record}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("runner", type=Path, help="headless runner (plain or profiling build)")
    parser.add_argument("session", help="'transitions' or a win case name")
    parser.add_argument("--cartridge", choices=win.CARTRIDGES, default="foundry")
    parser.add_argument("--build", type=Path, default=ROOT / "build")
    parser.add_argument("--every", type=int, default=500, help="updates between checkpoints")
    parser.add_argument("--output", type=Path, required=True, help="new directory for the report")
    args = parser.parse_args()
    result = session(args.runner, args.build, args.cartridge, args.session, args.output, args.every)
    (args.output / "result.json").write_text(json.dumps(result, indent=1) + "\n")
    summary = {k: v for k, v in result.items() if k != "checkpoints"}
    print(json.dumps(summary, indent=1))


if __name__ == "__main__":
    main()
