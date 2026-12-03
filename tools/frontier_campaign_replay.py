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
EVAC_START = (304, 384)
EVAC_CORE = (328, 416)
EVAC_LIFT = (512, 416)
EVAC_DEADLINE = 2250
WORKS_X, WORKS_NORTH, WORKS_SOUTH = 416, 104, 300
WORKS_DEADLINE = 3300
RELIEF_X, RELIEF_NORTH, RELIEF_SOUTH = 392, 128, 288
RELIEF_ENGINEER = (276, 200)
RELIEF_HULL, RELIEF_DEADLINE = 380, 2850
RELIEF_RAIDS = {300: RELIEF_NORTH, 750: RELIEF_SOUTH, 1140: RELIEF_NORTH}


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
        checks.append(play.expect("evacuation from result", screen=win.SCREEN_PLAY, frame=1,
                                  frontier_campaign_selected=5, frontier_campaign_completed=5))

    with boot(runner, rom, elf, output / "split-complete", save_input=fifth_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("fifth completion persists and unlocks evacuation", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=5, frontier_campaign_completed=5))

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


def move_cursor(play, x, y):
    for axis, dest, reverse, forward in (("cx", x, LEFT, RIGHT), ("cy", y, UP, DOWN)):
        delta = dest - play.read(axis)
        if delta % 2:
            raise RuntimeError(f"cannot reach cursor coordinate {dest} from {axis} with two-pixel steps")
        fast, slow = divmod(abs(delta), 4)
        direction = forward if delta > 0 else reverse
        if fast:
            play.advance(fast, direction | R)
        if slow:
            play.advance(slow // 2, direction)
    play.expect("field cursor positioned", cx=x, cy=y)


def escort_to_lift(play):
    play.tap(R, B, DOWN, A)
    play.expect("escort Attack Move armed", mode=2)
    move_cursor(play, 494, 414)
    play.tap(A)
    while play.read("frame") < 1100:
        if not any(owner == 1 and kind == 1 for _, owner, kind
                   in play.rows("u", "Unit", "owner", "type")):
            # Move the assault group off the lift approach before bringing
            # the smaller courier through the same exit.
            play.tap(R)
            command_move(play, (530, 346))
            play.advance(175)
            return
        play.advance(20)
    raise RuntimeError("escort did not clear the east lift")


def command_move(play, target):
    move_cursor(play, *target)
    play.tap(B)
    for _ in range(play.read("menu_cursor")):
        play.tap(UP)
    play.tap(A)
    play.expect("Move armed", mode=1)
    play.tap(A)


def collect_core(play):
    move_cursor(play, *EVAC_START)
    play.tap(A)
    slot = play.read("frontier_evac_courier")
    if (slot, 1) not in play.rows("u", "Unit", "selected"):
        raise RuntimeError("the tagged courier is not selected")
    command_move(play, EVAC_CORE)
    play.advance(100)
    return play.expect("tagged engineer picks up the core", frontier_evac_loaded=1, won=0, lost=0)


def qualify_evacuate(runner, rom, elf, output, cartridge, fifth_save, sixth_save):
    checks = []
    with boot(runner, rom, elf, output / "evacuation", save_input=fifth_save,
              save_output=sixth_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("sixth unlocked on cold boot", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=5, frontier_campaign_completed=5))
        play.tap(A)
        timing = play.start_pacing(f"{cartridge}-evacuation")
        escort_to_lift(play)
        checks.append(play.expect("cleared lift still needs its core", frontier_evac_loaded=0, won=0, lost=0))
        checks.append(collect_core(play))
        command_move(play, EVAC_LIFT)
        slot = play.read("frontier_evac_courier")
        orders = play.rows("u", "Unit", "order", "tx", "ty")
        if (slot, 1, *EVAC_LIFT) not in orders:
            raise RuntimeError(f"{cartridge}: the courier lacks its Move order to the lift")
        samples = []
        while play.read("screen") == win.SCREEN_PLAY:
            row = next(row for row in play.rows("u", "Unit", "x", "y") if row[0] == slot)
            _, x, y = row
            if 352 <= x < 448 and 352 <= y < 448:
                raise RuntimeError(f"{cartridge}: courier entered a blocked garden tile at {(x, y)}")
            samples.append([play.read("frame"), x, y])
            play.advance(8)
        if not any(352 <= x < 448 and (y < 352 or y >= 448) for _, x, y in samples):
            raise RuntimeError(f"{cartridge}: no ordinary detour around the garden was observed")
        checks.append(play.expect("core delivered by courier", won=1, lost=0, frontier_campaign_completed=6))
        checks[-1]["pacing"] = timing.summary()
        checks[-1]["courier_path"] = samples
        checks[-1]["victory_tick"] = play.read("frame")
        play.on_update = None
        play.replay.export_sram()
        play.tap(A)
        checks.append(play.expect("works mission from result", screen=win.SCREEN_PLAY, frame=1,
                                  frontier_campaign_selected=6, frontier_campaign_completed=6))

    with boot(runner, rom, elf, output / "evac-complete", save_input=sixth_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("sixth completion persists", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=6, frontier_campaign_completed=6))

    with boot(runner, rom, elf, output / "evac-defeat", save_input=fifth_save) as play:
        play.tap(SELECT, A)
        checks.append(collect_core(play))
        command_move(play, EVAC_LIFT)
        play.advance(EVAC_DEADLINE + 1 - play.read("frame"))
        checks.append(play.expect("unescorted courier was lost", screen=win.SCREEN_RESULT,
                                  won=0, lost=1, frontier_campaign_completed=5, frontier_evac_courier=-1))
        checks[-1]["defeat_tick"] = play.read("frame")
        play.tap(A)
        checks.append(play.expect("retry replaces courier and restores the core", screen=win.SCREEN_PLAY,
                                  frame=1, frontier_campaign_completed=5, frontier_campaign_selected=5,
                                  frontier_evac_loaded=0, won=0, lost=0))
    return checks


def works_site(play, y):
    return next((row for row in play.rows("b", "Building", "owner", "type", "x", "y",
                                           "under_construction", "queue_count", "queue_progress")
                 if row[1:5] == (1, 1, WORKS_X, y)), None)


def check_works_birth(play, tick, y):
    play.advance(tick - play.read("frame"))
    rows = play.rows("u", "Unit", "owner", "type", "x", "y", "order", "tx", "ty")
    born = next((row for row in rows if row[1:] == (1, 1, 436, y + 4, 2, 160, 160)), None)
    if born is None:
        raise RuntimeError(f"no works reinforcement at y={y} on tick {tick}")
    return {"label": "ordinary queue launches a raid", "frame": tick, "unit": born}


def strike_works(play, y, *, first=False):
    if first:
        play.tap(B, DOWN, A)
    else:
        play.tap(B, A)
    play.expect("Attack Move armed for works", mode=2)
    move_cursor(play, WORKS_X, y)
    play.tap(A)
    orders = play.rows("u", "Unit", "owner", "type", "selected", "order", "tx", "ty")
    chosen = [row for row in orders if row[1:4] == (0, 1, 1)]
    if not chosen or not all(order == 2 and abs(x - WORKS_X) <= 16 and abs(ty - y) <= 16
                             for _, _, _, _, order, x, ty in chosen):
        raise RuntimeError(f"faction fighters have no targeted Attack Move at {y}")
    return {"label": "Attack Move issued at works", "frame": play.read("frame"),
            "site_y": y, "selected_fighters": chosen}


def wait_for_works(play, y, predicate, timeout):
    while play.read("screen") == win.SCREEN_PLAY and play.read("frame") < timeout:
        row = works_site(play, y)
        if predicate(row):
            return row
        play.advance(8)
    raise RuntimeError(f"works y={y} did not change as expected by update {play.read('frame')}")


def qualify_works(runner, rom, elf, output, cartridge, sixth_save, seventh_save):
    checks = []
    with boot(runner, rom, elf, output / "works", save_input=sixth_save,
              save_output=seventh_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("seventh unlocked on cold boot", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=6, frontier_campaign_completed=6))
        play.tap(A)
        timing = play.start_pacing(f"{cartridge}-works")
        checks.append(check_works_birth(play, 100, WORKS_NORTH))
        checks.append(check_works_birth(play, 160, WORKS_SOUTH))
        move_cursor(play, 304, 150)
        play.advance(13, L | R | DOWN | RIGHT)
        play.advance(2, L | R | RIGHT)
        play.advance(1)
        reserves = [row for row in play.rows("u", "Unit", "owner", "type", "x", "selected")
                    if row[1:3] == (0, 1) and row[3] < 240]
        if len(reserves) != 6 or any(row[-1] for row in reserves):
            raise RuntimeError(f"{cartridge}: assault selection must leave the six base guards at home")
        checks.append(strike_works(play, WORKS_NORTH, first=True))
        wait_for_works(play, WORKS_NORTH, lambda site: site is None, 1100)
        checks.append(play.expect("first works down, second still active", won=0, lost=0))
        checks[-1]["frame"] = play.read("frame")
        if not works_site(play, WORKS_SOUTH):
            raise RuntimeError("south works was inadvertently destroyed")
        command_move(play, (302, 180))
        if play.read("frame") < 610:
            checks.append(check_works_birth(play, 610, WORKS_SOUTH))
        foundation = wait_for_works(play, WORKS_NORTH,
                                    lambda site: site is not None and site[5:] == (1, 0, 0), 1650)
        builder = next((row for row in play.rows("u", "Unit", "owner", "type", "order", "target")
                        if row[1:] == (1, 0, 5, foundation[0])), None)
        if builder is None:
            raise RuntimeError("replacement shell lacks its enemy construction worker")
        checks.append({"label": "clear site receives a replacement shell", "frame": play.read("frame"),
                       "foundation": foundation, "builder": builder})
        if cartridge == "bulwark":
            # The shorter-ranged Wardens must close on the raiders already
            # shooting headquarters before committing to the next works.
            play.tap(B, DOWN, A)
            play.expect("home interception Attack Move armed", mode=2)
            move_cursor(play, 168, 218)
            play.tap(A)
            checks.append(play.expect("assault detours to defend headquarters", won=0, lost=0))
        complete = wait_for_works(play, WORKS_NORTH,
                                  lambda site: site is not None and site[5:7] == (0, 1), 2250)
        checks.append({"label": "engineer completes replacement and production resumes",
                       "frame": play.read("frame"), "works": complete})

        checks.append(strike_works(play, WORKS_SOUTH, first=cartridge != "bulwark"))
        wait_for_works(play, WORKS_SOUTH, lambda site: site is None, 2700)
        checks.append(play.expect("south works destroyed", won=0, lost=0))
        checks.append(strike_works(play, WORKS_NORTH))
        while play.read("screen") == win.SCREEN_PLAY:
            # Destroy an attempted south replacement as well if the first
            # surviving army cannot reach the north before it is begun.
            play.advance(12)
            north_down = works_site(play, WORKS_NORTH) is None
            if north_down and play.read("screen") == win.SCREEN_PLAY:
                checks.append(strike_works(play, WORKS_SOUTH))
                break
        while play.read("screen") == win.SCREEN_PLAY:
            play.advance(12)
        checks.append(play.expect("both works shut down", screen=win.SCREEN_RESULT,
                                  won=1, lost=0, frontier_campaign_completed=7))
        checks[-1]["victory_tick"] = play.read("frame")
        checks[-1]["pacing"] = timing.summary()
        play.on_update = None
        play.replay.export_sram()
        play.tap(A)
        checks.append(play.expect("relief mission from result", screen=win.SCREEN_PLAY, frame=1,
                                  frontier_campaign_selected=7, frontier_campaign_completed=7))

    with boot(runner, rom, elf, output / "works-complete", save_input=seventh_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("seventh completion persists", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=7, frontier_campaign_completed=7))

    with boot(runner, rom, elf, output / "works-defeat", save_input=sixth_save) as play:
        play.tap(SELECT, A)
        play.advance(WORKS_DEADLINE + 1 - play.read("frame"))
        checks.append(play.expect("production left online leads to defeat", screen=win.SCREEN_RESULT,
                                  won=0, lost=1, frontier_campaign_completed=6))
        checks[-1]["defeat_tick"] = play.read("frame")
        play.tap(A)
        checks.append(play.expect("retry reinstates the two works", screen=win.SCREEN_PLAY,
                                  frame=1, frontier_campaign_selected=6,
                                  frontier_campaign_completed=6, won=0, lost=0))
        for y in (WORKS_NORTH, WORKS_SOUTH):
            site = works_site(play, y)
            if site is None or site[5:7] != (0, 1):
                raise RuntimeError(f"replacement retry does not contain a ready queue at {y}")
    return checks


def relief_hp(play):
    depots = {y: hp for _, owner, kind, x, y, hp
              in play.rows("b", "Building", "owner", "type", "x", "y", "hp")
              if (owner, kind, x) == (0, 2, RELIEF_X)}
    return [depots.get(RELIEF_NORTH, 0), depots.get(RELIEF_SOUTH, 0)]


def relief_attack(play, y):
    play.tap(R, B)
    option = play.read("menu_cursor")
    if option < 1:
        play.tap(DOWN)
    else:
        for _ in range(option - 1):
            play.tap(UP)
    play.tap(A)
    play.expect("escort Attack Move armed", mode=2)
    move_cursor(play, 438, y)
    play.tap(A)


def relief_engineer_move(play, engineer, y):
    positions = {slot: (x, py) for slot, x, py in play.rows("u", "Unit", "x", "y")}
    x, py = positions[engineer]
    move_cursor(play, x & ~1, py & ~1)
    play.tap(A)
    if (engineer, 1) not in play.rows("u", "Unit", "selected"):
        raise RuntimeError(f"engineer {engineer} was not selected")
    command_move(play, (364, y))


def relief_wait(play, predicate, deadline):
    while not predicate():
        frame = play.read("frame")
        if play.read("screen") != win.SCREEN_PLAY or frame >= deadline:
            raise RuntimeError(f"relief stage did not complete by tick {frame}; shelter HP {relief_hp(play)}")
        play.advance(min(12, deadline - frame))


def qualify_relief(runner, rom, elf, output, cartridge, seventh_save, eighth_save):
    checks = []
    with boot(runner, rom, elf, output / "relief", save_input=seventh_save,
              save_output=eighth_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("eighth unlocked on cold boot", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=7, frontier_campaign_completed=7))
        play.tap(A)
        engineer = next(slot for slot, owner, kind, x, y
                        in play.rows("u", "Unit", "owner", "type", "x", "y")
                        if (owner, kind, x, y) == (0, 0, *RELIEF_ENGINEER))
        timing = play.start_pacing(f"{cartridge}-relief")
        pace_sample = play.on_update
        raids = {}

        def observe(update):
            pace_sample(update)
            frame = play.read("frame")
            if frame not in RELIEF_RAIDS or frame in raids:
                return
            y = RELIEF_RAIDS[frame]
            attackers = [row for row in play.rows("u", "Unit", "owner", "type", "x", "order", "tx", "ty")
                         if row[1:3] == (1, 1) and row[3] >= 454 and row[4:] == (2, RELIEF_X, y)]
            expected = (4 if cartridge == "bulwark" else 3) + (frame != 300)
            if len(attackers) != expected:
                raise RuntimeError(f"raid {frame} should target y={y} with {expected} troops, got {attackers}")
            raids[frame] = attackers

        play.on_update = observe

        def no_raiders():
            return not any(owner == 1 and kind == 1 for _, owner, kind
                           in play.rows("u", "Unit", "owner", "type"))

        relief_attack(play, RELIEF_NORTH)
        relief_engineer_move(play, engineer, RELIEF_NORTH)
        relief_wait(play, lambda: relief_hp(play)[0] == RELIEF_HULL, 950)
        checks.append({"label": "north shelter restored under guard", "frame": play.read("frame"),
                       "hp": relief_hp(play)})

        relief_attack(play, RELIEF_SOUTH)
        relief_engineer_move(play, engineer, RELIEF_SOUTH)
        relief_wait(play, lambda: play.read("frame") >= 750 and no_raiders(), 1500)
        relief_wait(play, lambda: relief_hp(play)[1] == RELIEF_HULL, 1740)
        checks.append({"label": "south shelter restored under guard", "frame": play.read("frame"),
                       "hp": relief_hp(play)})
        # Move the escort back first to cover the engineer's slower return.
        relief_attack(play, RELIEF_NORTH)
        relief_engineer_move(play, engineer, RELIEF_NORTH)
        relief_wait(play, lambda: play.read("screen") == win.SCREEN_RESULT, RELIEF_DEADLINE + 1)
        checks.append(play.expect("both shelters reopened", won=1, lost=0, frontier_campaign_completed=8))
        checks[-1]["pacing"] = timing.summary()
        checks[-1]["raids"] = raids
        checks[-1]["victory_tick"] = play.read("frame")
        if set(raids) != set(RELIEF_RAIDS) or relief_hp(play) != [RELIEF_HULL, RELIEF_HULL]:
            raise RuntimeError("victory must resolve all three raids and fully restore both shelters")
        play.on_update = None
        play.replay.export_sram()
        play.tap(A)
        checks.append(play.expect("final result returns to selector", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=7, frontier_campaign_completed=8))

    with boot(runner, rom, elf, output / "relief-complete", save_input=eighth_save) as play:
        play.tap(SELECT)
        checks.append(play.expect("eighth completion persists", screen=win.SCREEN_TITLE,
                                  frontier_campaign_selected=7, frontier_campaign_completed=8))

    with boot(runner, rom, elf, output / "relief-defeat", save_input=seventh_save) as play:
        play.tap(SELECT, A)
        play.advance(RELIEF_DEADLINE + 1 - play.read("frame"))
        checks.append(play.expect("undefended shelter is destroyed", screen=win.SCREEN_RESULT,
                                  won=0, lost=1, frontier_campaign_completed=7))
        checks[-1]["defeat_tick"] = play.read("frame")
        if relief_hp(play)[0]:
            raise RuntimeError("expected the undefended north shelter to be lost to enemy fire")
        play.tap(A)
        checks.append(play.expect("retry redeploys relief engineer", screen=win.SCREEN_PLAY, frame=1,
                                  frontier_campaign_selected=7, frontier_campaign_completed=7,
                                  cx=RELIEF_ENGINEER[0], cy=RELIEF_ENGINEER[1], won=0, lost=0))
        if relief_hp(play) != [250, 270]:
            raise RuntimeError("retry must restore the shelters' initial condition")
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
    sixth_save = output / "mission-6.sav"
    seventh_save = output / "mission-7.sav"
    eighth_save = output / "mission-8.sav"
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
    checks.extend(qualify_evacuate(runner, rom, elf, output, cartridge, fifth_save, sixth_save))
    checks.extend(qualify_works(runner, rom, elf, output, cartridge, sixth_save, seventh_save))
    checks.extend(qualify_relief(runner, rom, elf, output, cartridge, seventh_save, eighth_save))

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
                   for path in (runner, rom, elf, first_save, raid_save, relay_save, fourth_save, fifth_save, sixth_save, seventh_save, eighth_save)},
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
