#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Measure a live Frontier battle window with ordinary controller inputs."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
from statistics import mean
import subprocess

import frontier_win_replay as win
from sc64_races_profile import dwarf_struct_layout
from sc64_skirmish_sram_continuation import entity_rows


UNIT_FIELDS = ("owner", "selected", "cd")


def validate_window(case, capacity):
    first, end = case["from_update"], case["end"]
    if type(first) is not int or type(end) is not int or not win.SETUP_UPDATE < first <= end:
        raise ValueError("battle window must start after setup and include at least one update")
    first_frame, last_frame = case["first_game_tick"], case["game_tick"]
    if (type(first_frame) is not int or type(last_frame) is not int or
            not 0 < first_frame <= last_frame or last_frame - first_frame > end - first):
        raise ValueError("invalid battle frame bounds")
    minimum = case["minimum_live"]
    if type(minimum) is not int or not 1 <= minimum <= capacity:
        raise ValueError("minimum live units must fit the cartridge's unit pool")


def summarize(samples):
    histogram = Counter(s["vblanks"] for s in samples)
    return {
        "input_updates": len(samples),
        "game_frames": samples[-1]["frame"] - samples[0]["frame"] + 1,
        "minimum_live": min(s["live"] for s in samples),
        "maximum_live": max(s["live"] for s in samples),
        "mean_live": round(mean(s["live"] for s in samples), 3),
        "maximum_selected": max(s["selected"] for s in samples),
        "cooldown_increases": sum(s["cooldown_increases"] for s in samples),
        "camera_positions": len({(s["camx"], s["camy"]) for s in samples}),
        "vblank_histogram": dict(sorted(histogram.items())),
        "late_updates": sum(n for interval, n in histogram.items() if interval > 2),
    }


def capture(case, runner, output, cartridge, rom, elf):
    sym, sizes = win.symbols(elf), win.symbol_sizes(elf)
    stride, layout = dwarf_struct_layout(elf, "Unit")
    unit_bytes = sizes.get("u", 0)
    if stride <= 0 or not unit_bytes or unit_bytes % stride:
        raise ValueError("unit pool size does not match the cartridge's DWARF layout")
    capacity = unit_bytes // stride
    validate_window(case, capacity)
    expected = win.match_setup(case)
    edges, setup_update, end = win.case_inputs(case, cartridge)
    first = case["from_update"] + setup_update - win.SETUP_UPDATE

    output.mkdir(parents=True, exist_ok=False)
    (output / "headless.log").symlink_to(os.devnull)
    proc, replay, log = win.physical.start(runner, rom, output, sym, sizes)
    samples = []

    def read(name):
        return win.read_value(replay, sym, sizes, name, 4)

    def live_units():
        return entity_rows(replay.read(sym["u"], unit_bytes), stride, layout, UNIT_FIELDS)

    try:
        replay.play_to(win.TITLE_UPDATE, edges)
        win.check_title(replay, sym, sizes, case["name"], cartridge)
        replay.play_to(setup_update, edges)
        setup = win.check_match_setup(replay, sym, sizes, case["name"], expected)
        replay.play_to(first - 1, edges)
        win.check_match_setup(replay, sym, sizes, case["name"], expected)
        previous_frame = read("frame")
        previous_epoch = read("last_flip_epoch")
        previous_cooldown = {unit[0]: unit[-1] for unit in live_units()}

        def observe(update):
            nonlocal previous_frame, previous_epoch, previous_cooldown
            frame, epoch = read("frame"), read("last_flip_epoch")
            if read("screen") != win.SCREEN_PLAY or not previous_frame <= frame <= previous_frame + 1:
                raise RuntimeError(f"{case['name']}: interrupted battle at input {update}")
            units = live_units()
            if len(units) < case["minimum_live"]:
                raise RuntimeError(f"{case['name']}: only {len(units)} units at input {update}")
            samples.append({
                "update": update, "frame": frame, "live": len(units),
                "human": sum(owner == 0 for _, owner, _, _ in units),
                "selected": sum(bool(selected) for _, _, selected, _ in units),
                "cooldown_increases": sum(cd > previous_cooldown.get(slot, 0)
                                          for slot, _, _, cd in units),
                "camx": read("camx"), "camy": read("camy"),
                "vblanks": (epoch - previous_epoch) & 0xffffffff,
                "update_cycles": read("demo_update_cycles"), "draw_cycles": read("gfx_draw_cycles"),
            })
            previous_frame, previous_epoch = frame, epoch
            previous_cooldown = {unit[0]: unit[-1] for unit in units}

        replay.play_to(end, edges, on_update=observe)
        actual = (samples[0]["frame"], samples[-1]["frame"])
        if actual != (case["first_game_tick"], case["game_tick"]):
            raise RuntimeError(f"{case['name']}: unexpected game frames {actual}")
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
        log.close()
    return {"name": case["name"], "cartridge": cartridge, "setup": setup,
            "unit_capacity": capacity, "summary": summarize(samples), "samples": samples}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runner", type=Path, help="headless mGBA physical-button runner")
    parser.add_argument("case", type=Path, help="battle window and controller inputs as JSON")
    parser.add_argument("--cartridge", type=str.lower, choices=win.CARTRIDGES, default="foundry")
    parser.add_argument("--output", type=Path, required=True, help="new directory for the report")
    args = parser.parse_args()
    rom = win.ROOT / f"build/Frontier-{args.cartridge.title()}-GBA.gba"
    elf = win.ROOT / f"build/frontier-{args.cartridge}.elf"
    result = capture(json.loads(args.case.read_text()), args.runner, args.output, args.cartridge, rom, elf)
    result["sha256"] = {key: hashlib.sha256(path.read_bytes()).hexdigest()
                        for key, path in {"case": args.case, "rom": rom, "elf": elf, "runner": args.runner}.items()}
    (args.output / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result["summary"], indent=2))


if __name__ == "__main__":
    main()
