#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Complete both Frontier missions with normal buttons and reload their SRAM."""
import argparse
from contextlib import contextmanager
import hashlib
import json
from pathlib import Path
import subprocess

import frontier_win_replay as win
from sc64_races_profile import dwarf_struct_layout
from sc64_skirmish_sram_continuation import entity_rows

A, B, SELECT, START, RIGHT = 1, 2, 4, 8, 16
UP, DOWN, R = 64, 128, 256
FIGHTERS = {"foundry": 6, "rovers": 8, "bulwark": 5}
RAID_END = {"foundry": 1669, "rovers": 659, "bulwark": 715}
FIGHTER_PRODUCTION_TICKS = 450


class CampaignReplay:
    def __init__(self, replay, elf, symbols, sizes):
        self.replay = replay
        self.elf = elf
        self.symbols = symbols
        self.sizes = sizes
        self.edges = []

    def advance(self, updates, buttons=0):
        if buttons != self.replay.held:
            self.edges.append((self.replay.completed, buttons))
        self.replay.play_to(self.replay.completed + updates, self.edges)

    def tap(self, *buttons):
        for button in buttons:
            self.advance(1, button)
            self.advance(1)

    def expect(self, label, **expected):
        actual = {name: self.read(name) for name in expected}
        if actual != expected:
            raise RuntimeError(f"{label} at update {self.replay.completed}: {actual} != {expected}")
        return {"label": label, "update": self.replay.completed, **actual}

    def read(self, name):
        return int.from_bytes(self.replay.read(self.symbols[name], self.sizes[name]),
                              "little", signed=True)

    def rows(self, bank, struct, *fields):
        stride, layout = dwarf_struct_layout(self.elf, struct)
        data = self.replay.read(self.symbols[bank], self.sizes[bank])
        return entity_rows(data, stride, layout, fields)


@contextmanager
def boot(runner, rom, elf, output, **save):
    output.mkdir()
    symbols, sizes = win.symbols(elf), win.symbol_sizes(elf)
    proc, replay, log = win.physical.start(runner, rom, output, symbols, sizes, **save)
    passed = False
    try:
        play = CampaignReplay(replay, elf, symbols, sizes)
        play.advance(12)
        yield play
        (output / "button_edges.json").write_text(json.dumps({
            "end": replay.completed, "button_edges": play.edges,
        }, indent=2) + "\n")
        passed = True
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
        log.close()
        if passed:
            (output / "headless.log").unlink()


def qualify(runner, output, cartridge, idle_loss):
    rom = win.ROOT / f"build/Frontier-{cartridge.title()}-GBA.gba"
    elf = win.ROOT / f"build/frontier-{cartridge}.elf"
    output.mkdir()
    first_save, final_save = output / "mission-1.sav", output / "mission-2.sav"
    fighters = FIGHTERS[cartridge]
    checks = []
    with boot(runner, rom, elf, output / "mobilization", save_output=first_save) as play:
        checks.append(play.expect("blank cartridge", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=-1, frontier_campaign_completed=0))
        play.tap(SELECT, DOWN, A)
        checks.append(play.expect("locked raid", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=1, frontier_campaign_completed=0))
        play.tap(B)
        checks.append(play.expect("skirmish title", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=-1))
        play.tap(SELECT, UP, DOWN, A)
        checks.append(play.expect("mobilization deployed", screen=win.SCREEN_PLAY,
                                  frontier_campaign_selected=0, cx=160, cy=112))
        play.tap(START)
        checks.append(play.expect("paused", screen=win.SCREEN_PAUSE))
        play.tap(R)
        checks.append(play.expect("restarted", screen=win.SCREEN_PLAY, frame=1,
                                  frontier_campaign_selected=0, frontier_campaign_completed=0))
        play.tap(A, A, A, A, A, A)  # Select the barracks and fill its five queue slots.
        if fighters > 5:
            play.advance(FIGHTER_PRODUCTION_TICKS * (fighters - 5))
            play.tap(*([A] * (fighters - 5)))
        play.advance(FIGHTER_PRODUCTION_TICKS * 5)
        checks.append(play.expect("mobilization won", screen=win.SCREEN_RESULT,
                                  won=1, lost=0, frontier_campaign_completed=1,
                                  frame=FIGHTER_PRODUCTION_TICKS * fighters + 3))
        units = play.rows("u", "Unit", "owner", "type")
        trained = sum((owner, unit_type) == (0, 1) for _, owner, unit_type in units)
        if trained != fighters:
            raise RuntimeError(f"{cartridge}: wrong number of trained fighters at victory")
        checks[-1]["fighters"] = trained
        play.replay.export_sram()
        play.tap(A)
        checks.append(play.expect("next mission from result", screen=win.SCREEN_PLAY,
                                  frontier_campaign_selected=1, frame=1, cx=264, cy=160))

    raid_end = RAID_END[cartridge]
    with boot(runner, rom, elf, output / "raid", save_input=first_save,
              save_output=final_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("fresh unlock", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=1, frontier_campaign_completed=1))
        play.tap(A, R, B, DOWN, A)
        checks.append(play.expect("attack order armed", screen=win.SCREEN_PLAY,
                                  mode=2, cx=264, cy=160))
        buildings = play.rows("b", "Building", "owner", "x", "y")
        if not any((owner, x, y) == (1, 384, 160) for _, owner, x, y in buildings):
            raise RuntimeError(f"{cartridge}: deployed without an enemy raid objective")
        play.advance(60, RIGHT)
        play.tap(A)
        checks.append(play.expect("raid order issued", screen=win.SCREEN_PLAY, mode=0, cx=384, cy=160))
        play.advance(raid_end)
        checks.append(play.expect("raid won", screen=win.SCREEN_RESULT, frame=raid_end,
                                  won=1, lost=0, frontier_campaign_completed=2))
        buildings = play.rows("b", "Building", "owner", "x", "y")
        if any((owner, x, y) == (1, 384, 160) for _, owner, x, y in buildings):
            raise RuntimeError(f"{cartridge}: enemy raid objective survived victory")
        play.replay.export_sram()
        play.tap(A)
        checks.append(play.expect("campaign returned to selector", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=1, frontier_campaign_completed=2))

    with boot(runner, rom, elf, output / "completed", save_input=final_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("fresh campaign completion", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=1, frontier_campaign_completed=2))

    if idle_loss:
        with boot(runner, rom, elf, output / "idle-loss") as play:
            play.tap(SELECT, A)
            play.advance(11264)
            checks.append(play.expect("idle loss", screen=win.SCREEN_RESULT,
                                      won=0, lost=1, frontier_campaign_completed=0))
            checks[-1]["frame"] = play.read("frame")
            play.tap(A)
            checks.append(play.expect("retried lost mission", screen=win.SCREEN_PLAY, frame=1,
                                      won=0, lost=0, frontier_campaign_completed=0,
                                      frontier_campaign_selected=0, cx=160, cy=112))

    return {
        "cartridge": cartridge,
        "sha256": {path.name: hashlib.sha256(path.read_bytes()).hexdigest()
                   for path in (runner, rom, elf, first_save, final_save)},
        "checks": checks,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runner", type=Path, help="headless mGBA physical-button runner")
    parser.add_argument("--output", type=Path, required=True, help="new evidence directory")
    parser.add_argument("--cartridge", choices=win.CARTRIDGES, help="default is all three")
    parser.add_argument("--idle-loss", action="store_true",
                        help="also idle until loss on Bulwark and retry via A")
    args = parser.parse_args()
    if args.idle_loss and args.cartridge not in (None, "bulwark"):
        parser.error("--idle-loss requires Bulwark")
    args.output.mkdir(parents=True)
    cartridges = (args.cartridge,) if args.cartridge else win.CARTRIDGES
    results = []
    for cartridge in cartridges:
        results.append(qualify(args.runner, args.output / cartridge, cartridge,
                               args.idle_loss and cartridge == "bulwark"))
        print(f"{cartridge}: both missions, next mission, restart and fresh SRAM passed", flush=True)
        if args.idle_loss and cartridge == "bulwark":
            print("bulwark: idle loss and retry passed", flush=True)
    (args.output / "result.json").write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    main()
