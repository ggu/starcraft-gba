#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Complete all Frontier missions with normal buttons and reload their SRAM."""
import argparse
from contextlib import contextmanager
import hashlib
import json
from pathlib import Path
import subprocess

import frontier_win_replay as win
from sc64_races_profile import dwarf_struct_layout
from sc64_skirmish_sram_continuation import entity_rows

A, B, SELECT, START, RIGHT, LEFT = 1, 2, 4, 8, 16, 32
UP, DOWN, R, L = 64, 128, 256, 512
FIGHTERS = {"foundry": 6, "rovers": 8, "bulwark": 5}
RAID_END = {"foundry": 1669, "rovers": 659, "bulwark": 715}
FIGHTER_PRODUCTION_TICKS = 450
RELAY_X, RELAY_Y = 256, 176
RELAY_BUILT, RELAY_REINFORCE, RELAY_HOLD = 752, 360, 900
RELAY_FIRST_WAVE = {"foundry": 5, "rovers": 5, "bulwark": 3}
EXPANSION_X, EXPANSION_Y = 320, 240
EXPANSION_VICTORY = 2538
SPLIT_X, SPLIT_NORTH, SPLIT_SOUTH = 416, 120, 248
SPLIT_FIRST_WAVE, SPLIT_SECOND_WAVE, SPLIT_HOLD, SPLIT_DEADLINE = 330, 390, 420, 1380
SPLIT_ROSTERS = {"foundry": (5, 3), "rovers": (6, 2), "bulwark": (5, 3)}


class CampaignReplay:
    def __init__(self, replay, elf, symbols, sizes):
        self.replay = replay
        self.elf = elf
        self.symbols = symbols
        self.sizes = sizes
        self.edges = []
        self.on_update = None

    def advance(self, updates, buttons=0):
        if buttons != self.replay.held:
            self.edges.append((self.replay.completed, buttons))
        self.replay.play_to(self.replay.completed + updates, self.edges, on_update=self.on_update)

    def tap(self, *buttons):
        for button in buttons:
            self.advance(1, button)
            self.advance(1)

    def expect(self, label, **expected):
        actual = {name: self.read(name) for name in expected}
        if actual != expected:
            raise RuntimeError(f"{label} at update {self.replay.completed}: {actual} != {expected}")
        return {"label": label, "update": self.replay.completed, **actual}

    def start_pacing(self, label):
        timing = win.ReplayPacing(label, self.replay.completed)

        def observe(update):
            epoch = win.read_value(self.replay, self.symbols, self.sizes, "last_flip_epoch", 4)
            timing.observe(update, self.read("screen"), self.read("frame"), epoch)

        observe(self.replay.completed)
        self.on_update = observe
        return timing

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


def split_orders(play, cartridge, *, both=True):
    fighters, _ = SPLIT_ROSTERS[cartridge]

    def selected():
        return {slot for slot, owner, kind, marked in play.rows("u", "Unit", "owner", "type", "selected")
                if (owner, kind, marked) == (0, 1, 1)}

    def orders():
        return {slot: (order, tx, ty) for slot, owner, order, tx, ty
                in play.rows("u", "Unit", "owner", "order", "tx", "ty") if owner == 0}

    play.expect("split garrison deployed", cx=226, cy=102, frontier_split_hold_ticks=0)
    play.advance(8, L | R | RIGHT | DOWN)
    play.advance(4, L | R | RIGHT)
    play.advance(1)
    north = selected()
    if len(north) != fighters:
        raise RuntimeError(f"{cartridge}: north selection has {len(north)} fighters")
    play.tap(B, DOWN, A)
    play.expect("north Attack Move armed", mode=2)
    play.advance(35, R | RIGHT)
    play.advance(1, RIGHT)
    play.advance(7, UP)
    play.expect("north marker targeted", cx=SPLIT_X, cy=SPLIT_NORTH)
    play.tap(A)
    north_orders = {slot: order for slot, order in orders().items() if slot in north}
    if len(north_orders) != len(north) or not all(
            order == 2 and abs(tx - SPLIT_X) <= 16 and abs(ty - SPLIT_NORTH) <= 8
               for order, tx, ty in north_orders.values()):
        raise RuntimeError(f"{cartridge}: wrong north orders {north_orders}")
    if not both:
        return {}

    play.advance(4, R | LEFT | DOWN)
    play.advance(5, R | DOWN)
    play.advance(9, L | R | RIGHT | DOWN)
    play.advance(1)
    south = selected()
    if len(south) != fighters or north & south:
        raise RuntimeError(f"{cartridge}: expected disjoint squads, got {north} and {south}")
    play.tap(B, A)
    play.expect("south Attack Move armed", mode=2)
    play.advance(5, R | LEFT | DOWN)
    play.advance(9, R | DOWN)
    play.expect("south marker targeted", cx=SPLIT_X, cy=SPLIT_SOUTH)
    play.tap(A)
    after = orders()
    if any(after.get(slot) != order for slot, order in north_orders.items()):
        raise RuntimeError(f"{cartridge}: second command disturbed the first squad")
    if not all(after[slot][0] == 2 and abs(after[slot][1] - SPLIT_X) <= 16 and
               abs(after[slot][2] - SPLIT_SOUTH) <= 8 for slot in south):
        raise RuntimeError(f"{cartridge}: wrong south orders {after}")
    return {"label": "simultaneous disjoint Attack Moves", "frame": play.read("frame"),
            "north_orders": north_orders, "south_orders": {slot: after[slot] for slot in south}}


def split_hud(play, occupied):
    # Read the displayed Mode 4 page. The two labels use white (1) for
    # an open front and green (7) for a front held by a combat unit.
    display = int.from_bytes(play.replay.read(0x04000000, 2), "little")
    page = 0x0600A000 if display & 0x10 else 0x06000000
    band = play.replay.read(page + 15 * 240, 240 * 12)
    counts = {}
    for side, left, mask in (("north", 8, 1), ("south", 45, 2)):
        label = bytes(value for y in range(12) for value in band[y * 240 + left:y * 240 + left + 30])
        green, white = label.count(7), label.count(1)
        if not (green and not white if occupied & mask else white and not green):
            raise RuntimeError(f"{side} HUD at update {play.replay.completed}: green={green}, white={white}")
        counts[side] = {"green": green, "white": white}
    return {"label": "displayed split-front HUD", "occupied": occupied, **counts}


def qualify_split(runner, rom, elf, output, cartridge, fourth_save, fifth_save):
    checks = []
    with boot(runner, rom, elf, output / "split-front", save_input=fourth_save,
              save_output=fifth_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("fifth unlocked from fourth result on cold boot",
                                  screen=win.SCREEN_TITLE, frontier_campaign_selected=4,
                                  frontier_campaign_completed=4))
        play.tap(A)
        checks.append(split_hud(play, 0))
        timing = play.start_pacing(f"{cartridge}-split-front")
        checks.append(split_orders(play, cartridge))
        _, guards = SPLIT_ROSTERS[cartridge]
        for tick, y, count in ((SPLIT_FIRST_WAVE, SPLIT_NORTH, guards),
                               (SPLIT_SECOND_WAVE, SPLIT_SOUTH, guards + (cartridge != "rovers"))):
            play.advance(tick - play.read("frame"))
            enemies = play.rows("u", "Unit", "owner", "type", "order", "tx", "ty")
            if sum(row[1:] == (1, 1, 2, SPLIT_X, y) for row in enemies) != count:
                raise RuntimeError(f"{cartridge}: wrong split-front wave at {tick}")
            checks.append(play.expect(f"authored attack targets y={y}", frame=tick,
                                      frontier_split_occupied=3))
        checks.append(split_hud(play, 3))
        play.advance(100)
        hold = play.read("frontier_split_hold_ticks")
        play.tap(START)
        paused_frame = play.read("frame")
        play.advance(50)
        checks.append(play.expect("active hold stays paused", screen=win.SCREEN_PAUSE,
                                  frame=paused_frame, frontier_split_hold_ticks=hold))
        play.tap(A)
        victory = SPLIT_SECOND_WAVE + SPLIT_HOLD - 1
        play.advance(victory - play.read("frame") - 1)
        checks.append(play.expect("one simultaneous hold tick remains", won=0, lost=0,
                                  frontier_split_occupied=3, frontier_split_hold_ticks=SPLIT_HOLD - 1))
        play.advance(1)
        checks.append(play.expect("both fronts held", screen=win.SCREEN_RESULT, won=1, lost=0,
                                  frontier_campaign_completed=5, frontier_split_hold_ticks=SPLIT_HOLD,
                                  frame=victory))
        checks[-1]["pacing"] = timing.summary()
        play.on_update = None
        play.replay.export_sram()
        play.tap(A)
        checks.append(play.expect("final result returns to selector", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=4, frontier_campaign_completed=5))

    with boot(runner, rom, elf, output / "split-complete", save_input=fifth_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("fifth completion persists", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=4, frontier_campaign_completed=5))

    with boot(runner, rom, elf, output / "split-defeat", save_input=fourth_save) as play:
        play.tap(SELECT, A)
        split_orders(play, cartridge, both=False)
        play.advance(SPLIT_DEADLINE - play.read("frame"))
        checks.append(play.expect("north held while south is ignored", won=0, lost=0,
                                  frontier_split_occupied=1, frontier_split_hold_ticks=0))
        checks.append(split_hud(play, 1))
        play.advance(1)
        checks.append(play.expect("one held front leads to defeat", screen=win.SCREEN_RESULT,
                                  won=0, lost=1, frontier_campaign_completed=4, frame=SPLIT_DEADLINE + 1))
        play.tap(A)
        checks.append(play.expect("result retries with fresh hold", screen=win.SCREEN_PLAY, frame=1,
                                  frontier_campaign_selected=4, frontier_split_occupied=0,
                                  frontier_split_hold_ticks=0, won=0, lost=0))
    return checks


def qualify(runner, output, cartridge, idle_loss):
    rom = win.ROOT / f"build/Frontier-{cartridge.title()}-GBA.gba"
    elf = win.ROOT / f"build/frontier-{cartridge}.elf"
    output.mkdir()
    first_save = output / "mission-1.sav"
    raid_save = output / "mission-2.sav"
    relay_save = output / "mission-3.sav"
    fourth_save = output / "mission-4.sav"
    fifth_save = output / "mission-5.sav"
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
              save_output=raid_save) as play:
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
        checks.append(play.expect("relay from result", screen=win.SCREEN_PLAY, frame=1,
                                  frontier_campaign_selected=2, frontier_campaign_completed=2))

    with boot(runner, rom, elf, output / "relay", save_input=raid_save,
              save_output=relay_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("fresh relay unlock", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=2, frontier_campaign_completed=2))
        play.tap(A)
        checks.append(play.expect("relay deployed", screen=win.SCREEN_PLAY,
                                  cx=RELAY_X, cy=RELAY_Y, minerals=200, frontier_relay_started=0))
        timing = play.start_pacing(f"{cartridge}-relay")
        play.tap(B, DOWN, DOWN, DOWN, A)
        checks.append(play.expect("depot placement armed", mode=3, menu=2))
        play.tap(A)
        checks.append(play.expect("paid foundation", minerals=100, frontier_relay_started=0))
        relay = (0, 2, RELAY_X, RELAY_Y)
        buildings = play.rows("b", "Building", "owner", "type", "x", "y", "under_construction")
        if not any(row[1:] == (*relay, 1) for row in buildings):
            raise RuntimeError(f"{cartridge}: the marked depot has no foundation")
        play.tap(R, B, UP, UP, A)
        checks.append(play.expect("relay defense attack armed", mode=2))
        if cartridge == "bulwark":
            # Short-range Wardens intercept the rifle teams where they enter.
            play.advance(24, RIGHT | UP)
            play.advance(16, RIGHT)
        else:
            play.advance(16, RIGHT)
        play.tap(A)
        checks.append(play.expect("army sent east", mode=0, cx=336 if cartridge == "bulwark" else 288,
                                  cy=128 if cartridge == "bulwark" else RELAY_Y))
        play.advance(RELAY_BUILT - play.read("frame"))
        checks.append(play.expect("hold starts at depot completion", frame=RELAY_BUILT,
                                  frontier_relay_started=RELAY_BUILT))
        enemies = play.rows("u", "Unit", "owner", "type", "order", "tx", "ty")
        if sum(row[1:] == (1, 1, 2, RELAY_X, RELAY_Y) for row in enemies) != RELAY_FIRST_WAVE[cartridge]:
            raise RuntimeError(f"{cartridge}: wrong opening wave or destination")
        play.tap(START)
        checks.append(play.expect("relay clock paused", screen=win.SCREEN_PAUSE, frame=RELAY_BUILT))
        play.advance(60)
        checks.append(play.expect("relay clock stays paused", frame=RELAY_BUILT))
        play.tap(A)
        play.advance(RELAY_BUILT + RELAY_REINFORCE - play.read("frame"))
        checks.append(play.expect("reinforcements due", frame=RELAY_BUILT + RELAY_REINFORCE))
        enemies = play.rows("u", "Unit", "owner", "type", "x", "y", "order", "tx", "ty")
        if sum(owner == 1 and kind == 1 and x >= 352 and y >= 248 and
               (order, tx, ty) == (2, RELAY_X, RELAY_Y)
               for _, owner, kind, x, y, order, tx, ty in enemies) != RELAY_FIRST_WAVE[cartridge] + 2:
            raise RuntimeError(f"{cartridge}: wrong reinforcement wave or destination")
        if cartridge == "bulwark":
            play.tap(B, A)
            play.advance(56, DOWN)
            play.tap(A)
            checks.append(play.expect("wardens sent to south approach", mode=0, cx=336, cy=240))
        play.advance(RELAY_BUILT + RELAY_HOLD - play.read("frame") - 1)
        checks.append(play.expect("one tick left to hold", won=0, lost=0, frontier_campaign_completed=2))
        play.advance(1)
        checks.append(play.expect("relay held", screen=win.SCREEN_RESULT, frame=RELAY_BUILT + RELAY_HOLD,
                                  won=1, lost=0, frontier_campaign_completed=3))
        hp = next((row[-1] for row in play.rows("b", "Building", "owner", "type", "x", "y", "hp")
                   if row[1:-1] == relay), None)
        enemies = play.rows("u", "Unit", "owner", "type")
        attackers_left = sum(row[1:] == (1, 1) for row in enemies)
        if not hp or attackers_left >= 2 * RELAY_FIRST_WAVE[cartridge] + 2:
            raise RuntimeError(f"{cartridge}: depot HP {hp}, attackers remaining {attackers_left}")
        checks[-1]["remaining_depot_hp"] = hp
        checks[-1]["attackers_left"] = attackers_left
        checks[-1]["pacing"] = timing.summary()
        play.on_update = None
        play.replay.export_sram()
        play.tap(A)
        checks.append(play.expect("expansion from result", screen=win.SCREEN_PLAY,
                                  frontier_campaign_selected=3, frontier_campaign_completed=3))

    with boot(runner, rom, elf, output / "expansion", save_input=relay_save,
              save_output=fourth_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("fresh expansion unlock", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=3, frontier_campaign_completed=3))
        play.tap(A)
        checks.append(play.expect("expansion deployed", screen=win.SCREEN_PLAY, minerals=400,
                                  cx=292, cy=222, supply_cap=36, frontier_expansion_ore=0))
        timing = play.start_pacing(f"{cartridge}-expansion")
        play.tap(R, B, DOWN, A)
        play.advance(54, RIGHT)
        play.advance(3, UP)
        play.tap(A)
        checks.append(play.expect("escort sent to east approach", mode=0, cx=400, cy=216))
        play.advance(54, LEFT)
        play.advance(3, DOWN)
        play.tap(A)
        units = play.rows("u", "Unit", "owner", "type", "order", "tx", "selected")
        if (sum(owner == 0 and kind == 0 and selected != 0 for _, owner, kind, _, _, selected in units) != 1 or
            not any(owner == 0 and kind == 1 and order == 2 and tx >= 384 and not selected
                    for _, owner, kind, order, tx, selected in units)):
            raise RuntimeError(f"{cartridge}: engineer selection lost the escort's eastbound order")
        play.tap(B, UP, UP, A)
        checks.append(play.expect("command center placement armed", mode=3, menu=0))
        play.advance(14, RIGHT)
        play.advance(9, DOWN)
        play.advance(150)  # Leave the footprint clear as the escorts reach the approach.
        wallet = play.read("minerals")
        play.tap(A)
        checks.append(play.expect("paid command center foundation", mode=0, minerals=wallet-400,
                                  cx=EXPANSION_X, cy=EXPANSION_Y, supply_cap=36,
                                  frontier_expansion_online=0))
        buildings = play.rows("b", "Building", "owner", "type", "x", "y", "under_construction")
        if not any(row[1:] == (0, 0, EXPANSION_X, EXPANSION_Y, 1) for row in buildings):
            raise RuntimeError(f"{cartridge}: new base foundation missing")
        play.advance(1810)
        checks.append(play.expect("new command center online", supply_cap=56, frontier_expansion_online=1,
                                  frontier_expansion_ore=0))
        play.advance(26, RIGHT)
        play.advance(4, DOWN)
        play.tap(A)
        checks.append(play.expect("east seam assigned", cx=372, cy=248, frontier_expansion_ore=0))
        if not any(row[1:] == (0, 0, 4, 12) for row in play.rows("u", "Unit", "owner", "type", "order", "target")):
            raise RuntimeError(f"{cartridge}: the engineer has no east-seam gather order")
        play.advance(EXPANSION_VICTORY - play.read("frame") - 1)
        checks.append(play.expect("one ore delivery left", won=0, lost=0, frontier_expansion_ore=24))
        play.advance(1)
        checks.append(play.expect("two bases supplied", screen=win.SCREEN_RESULT, frame=EXPANSION_VICTORY,
                                  won=1, lost=0, frontier_campaign_completed=4, frontier_expansion_ore=32))
        checks[-1]["pacing"] = timing.summary()
        play.on_update = None
        play.replay.export_sram()
        play.tap(A)
        checks.append(play.expect("split-front from result", screen=win.SCREEN_PLAY, frame=1,
                                  frontier_campaign_selected=4, frontier_campaign_completed=4))

    checks.extend(qualify_split(runner, rom, elf, output, cartridge, fourth_save, fifth_save))

    if idle_loss:
        with boot(runner, rom, elf, output / "relay-deadline", save_input=raid_save) as play:
            play.tap(SELECT, A)
            play.advance(1350)
            checks.append(play.expect("relay deadline loss", screen=win.SCREEN_RESULT,
                                      frame=1351, won=0, lost=1, frontier_campaign_completed=2))
            play.tap(A)
            checks.append(play.expect("relay loss retry", screen=win.SCREEN_PLAY,
                                      frame=1, frontier_relay_started=0, minerals=200))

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
                   for path in (runner, rom, elf, first_save, raid_save, relay_save, fourth_save, fifth_save)},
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
        print(f"{cartridge}: all missions, defense pacing, restart and fresh SRAM passed", flush=True)
        if args.idle_loss and cartridge == "bulwark":
            print("bulwark: idle loss and retry passed", flush=True)
    (args.output / "result.json").write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    main()
