#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Save a near-capacity Frontier battle on ARM and resume it in a fresh process.

Process 1 boots with blank SRAM holding seven completed campaign chapters for
the cartridge, plays an in-tree battle tape with physical buttons into its
dense window, releases the buttons, pauses with START and saves with B. Only
one match record may change; both campaign tails must survive. It resumes with START and records the
uninterrupted control one and 60 world updates after the saved frame.

Process 2 boots the same ROM with only the exported SRAM, loads with B on the
title, and must reproduce the saved state and both control states. The state
compared is the raw bytes of every persisted bank (units, buildings, mineral
fields, tracers, exploration, CPU banks) plus the scalar counters. Guest
memory is read, never written. Without a runner the check prints SKIP and
exits successfully.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

import frontier_win_replay as win

DEFAULT_RUNNER = Path.home() / ".local/share/starcraft-playtest/sc64-headless-replay"
DEFAULT_CASE = win.ROOT / "tests/frontier_battle_inputs/stone-gardens-bulwark-near-capacity.json"
A, B, START = 1, 2, 8
SLOT_BYTES, SRAM_BYTES, PROGRESS_BYTES = 16384, 32768, 16
PROGRESS_TAG = 0x31435046  # FPC1 plus the faction, common/frontier_campaign_save.h
CAMPAIGN_DONE = 7
CONTINUE = 60
BANKS = ("u", "b", "m", "tracers", "explored", "skirmish_ai")
SCALARS = ("minerals", "gas", "supply_used", "supply_cap", "frame", "seed",
           "enemy_timer", "wave", "skirmish_bots", "original_skirmish_map")


class Play:
    def __init__(self, replay, sym, sizes):
        self.replay, self.sym, self.sizes = replay, sym, sizes
        self.edges = []

    def advance(self, updates, buttons=0):
        if buttons != self.replay.held:
            self.edges.append((self.replay.completed, buttons))
        self.replay.play_to(self.replay.completed + updates, self.edges)

    def tap(self, button):
        self.advance(1, button)
        self.advance(1)

    def value(self, name):
        return win.read_value(self.replay, self.sym, self.sizes, name, self.sizes.get(name))

    def state(self):
        missing = [n for n in BANKS + SCALARS if n not in self.sym or not self.sizes.get(n)]
        if missing:
            raise RuntimeError(f"ELF lacks persisted symbols {missing}")
        banks = {n: hashlib.sha256(self.replay.read(self.sym[n], self.sizes[n])).hexdigest() for n in BANKS}
        return {**banks, **{n: self.value(n) for n in SCALARS}}

    def run_to_frame(self, target):
        for _ in range(4 * CONTINUE):
            if self.value("frame") >= target:
                break
            self.advance(1)
        if self.value("frame") != target or self.value("screen") != win.SCREEN_PLAY:
            raise RuntimeError(f"world did not reach frame {target}")


def stop(proc, log):
    proc.terminate()
    try:
        proc.wait(timeout=3)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait()
    log.close()


def differences(want, got):
    return {k: (want[k], got.get(k)) for k in want if want[k] != got.get(k)}


def live_count(play, elf):
    from sc64_races_profile import dwarf_struct_layout
    stride, layout = dwarf_struct_layout(elf, "Unit")
    data = play.replay.read(play.sym["u"], play.sizes["u"])
    alive, width = layout["alive"], layout.widths["alive"]
    return sum(int.from_bytes(data[i + alive:i + alive + width], "little") != 0
               for i in range(0, len(data), stride)), len(data) // stride


def progress_image(faction):
    """Blank SRAM whose two progress tails record six, then seven, chapters."""
    image = bytearray(b"\xff" * SRAM_BYTES)
    tag = PROGRESS_TAG + faction
    for slot, (generation, done) in enumerate(((1, CAMPAIGN_DONE - 1), (2, CAMPAIGN_DONE))):
        check = (((tag ^ generation) * 16777619) & 0xffffffff ^ done) * 16777619 & 0xffffffff
        record = b"".join(v.to_bytes(4, "little") for v in (tag, generation, done, check))
        start = (slot + 1) * SLOT_BYTES - PROGRESS_BYTES
        image[start:start + PROGRESS_BYTES] = record
    return bytes(image)


def write_and_control(case, runner, out, cartridge, rom, elf, sym, sizes):
    edges, setup_update, _ = win.case_inputs(case, cartridge)
    dense = case["from_update"] + setup_update - win.SETUP_UPDATE
    before, after = out / "before-save.sram", out / "sram.bin"
    before.write_bytes(progress_image(win.CARTRIDGES.index(cartridge)))
    proc, replay, log = win.physical.start(runner, rom, out / "write", sym, sizes,
                                           save_input=before, save_output=after)
    try:
        replay.play_to(win.TITLE_UPDATE, edges)
        win.check_title(replay, sym, sizes, case["name"], cartridge)
        replay.play_to(setup_update, edges)
        win.check_match_setup(replay, sym, sizes, case["name"], win.match_setup(case))
        replay.play_to(dense, edges)
        play = Play(replay, sym, sizes)
        play.edges = [e for e in edges if e[0] < dense]
        play.advance(1)  # release every button
        live, capacity = live_count(play, elf)
        if live < case["minimum_live"] or play.value("screen") != win.SCREEN_PLAY:
            raise RuntimeError(f"dense window holds only {live} units")
        if play.value("frontier_campaign_completed") != CAMPAIGN_DONE:
            raise RuntimeError("boot did not read the prepared campaign progress")
        play.tap(START)
        if play.value("screen") != win.SCREEN_PAUSE:
            raise RuntimeError("START did not pause")
        saved = play.state()
        play.tap(B)
        if play.value("pause_notice") != 1:
            raise RuntimeError("pause B did not report GAME SAVED")
        if play.state() != saved:
            raise RuntimeError("saving changed the paused world")
        replay.export_sram()
        play.advance(1, START)
        if play.value("screen") != win.SCREEN_PLAY or play.value("frame") != saved["frame"]:
            raise RuntimeError("START did not resume")
        frame = saved["frame"]
        play.run_to_frame(frame + 1)
        next_state = play.state()
        play.run_to_frame(frame + CONTINUE)
        later = play.state()
    finally:
        stop(proc, log)
    a, z = before.read_bytes(), after.read_bytes()
    if len(a) != SRAM_BYTES or len(z) != SRAM_BYTES:
        raise RuntimeError("incomplete SRAM export")
    changed = [i for i in range(SRAM_BYTES) if a[i] != z[i]]
    slots = {i // SLOT_BYTES for i in changed}
    if len(slots) != 1 or any(i % SLOT_BYTES >= SLOT_BYTES - PROGRESS_BYTES for i in changed):
        raise RuntimeError("the save touched more than one match record or a progress tail")
    if a[SLOT_BYTES - PROGRESS_BYTES:SLOT_BYTES] != z[SLOT_BYTES - PROGRESS_BYTES:SLOT_BYTES] or a[-PROGRESS_BYTES:] != z[-PROGRESS_BYTES:]:
        raise RuntimeError("campaign progress changed")
    return {"live_units": live, "unit_capacity": capacity, "saved": saved, "next": next_state,
            "later": later, "sram_bytes_changed": len(changed), "record_slot": slots.pop()}


def resume(runner, out, rom, sym, sizes, expected):
    proc, replay, log = win.physical.start(runner, rom, out / "resume", sym, sizes, save_input=out / "sram.bin")
    try:
        play = Play(replay, sym, sizes)
        play.advance(win.TITLE_UPDATE)
        if play.value("screen") != win.SCREEN_TITLE or play.value("frontier_campaign_completed") != CAMPAIGN_DONE:
            raise RuntimeError("fresh boot did not reach the title with campaign progress")
        play.advance(1, B)
        if play.value("screen") != win.SCREEN_PLAY or play.value("frame") != expected["saved"]["frame"]:
            raise RuntimeError("title B did not load the save")
        result = {"cold_load": differences(expected["saved"], play.state())}
        play.run_to_frame(expected["saved"]["frame"] + 1)
        result["next"] = differences(expected["next"], play.state())
        play.run_to_frame(expected["saved"]["frame"] + CONTINUE)
        result["later"] = differences(expected["later"], play.state())
        return result
    finally:
        stop(proc, log)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runner", type=Path, default=Path(os.environ.get("FRONTIER_HEADLESS_RUNNER", DEFAULT_RUNNER)))
    parser.add_argument("--case", type=Path, default=DEFAULT_CASE)
    parser.add_argument("--cartridge", type=str.lower, choices=win.CARTRIDGES, default="bulwark")
    parser.add_argument("--output", type=Path, required=True, help="new directory for SRAM images and the report")
    args = parser.parse_args()
    if not args.runner.is_file() or not os.access(args.runner, os.X_OK):
        print(f"SKIP: Frontier dense ARM save check needs the headless mGBA runner at {args.runner} "
              "(build it from tools/sc64_headless_replay.c or set FRONTIER_HEADLESS_RUNNER)")
        return 0
    rom = win.ROOT / f"build/Frontier-{args.cartridge.title()}-GBA.gba"
    elf = win.ROOT / f"build/frontier-{args.cartridge}.elf"
    if not rom.is_file() or not elf.is_file():
        print(f"missing {rom.name} or {elf.name}: run make frontier-{args.cartridge}", file=sys.stderr)
        return 1
    case = json.loads(args.case.read_text())
    sym, sizes = win.symbols(elf), win.symbol_sizes(elf)
    args.output.mkdir(parents=True, exist_ok=False)
    control = write_and_control(case, args.runner, args.output, args.cartridge, rom, elf, sym, sizes)
    checked = resume(args.runner, args.output, rom, sym, sizes, control)
    report = {"case": case["name"], "cartridge": args.cartridge, **control, "resume": checked,
              "sha256": {k: hashlib.sha256(p.read_bytes()).hexdigest()
                         for k, p in {"rom": rom, "elf": elf, "case": args.case, "runner": args.runner}.items()}}
    (args.output / "result.json").write_text(json.dumps(report, indent=2) + "\n")
    failed = {k: v for k, v in checked.items() if v}
    print(f"Frontier dense ARM save: {control['live_units']}/{control['unit_capacity']} units at frame "
          f"{control['saved']['frame']}, {control['sram_bytes_changed']} SRAM bytes in slot {control['record_slot']}; "
          + ("cold load, +1 and +60 match" if not failed else f"MISMATCH {failed}"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
