#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Replay Frontier win cases with physical buttons and read-only witnesses."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess

from emulator_smoke import symbol_sizes, symbols
import sc64_headless_physical as physical

ROOT = Path(__file__).resolve().parents[1]
GBA_CLOCK_HZ = 16_777_216
CARTRIDGES = ("foundry", "rovers", "bulwark")
CPU_DEFAULTS = (1, 2, 0)
TITLE_UPDATE = 12
SETUP_UPDATE = 100
KEY_A, KEY_RIGHT, KEY_LEFT, KEY_DOWN = 1, 16, 32, 128
SCREEN_TITLE, SCREEN_PLAY, SCREEN_PAUSE, SCREEN_RESULT = range(4)


def case_inputs(case, cartridge):
    edges = [tuple(edge) for edge in case["button_edges"]]
    if cartridge == "foundry":
        return edges, SETUP_UPDATE, case["end"]

    launch = next((i for i, (_, mask) in enumerate(edges) if mask & KEY_A), None)
    if launch is None or edges[launch][1] != KEY_A or edges[launch][0] >= SETUP_UPDATE:
        raise ValueError("case must launch from the title with A before the setup checkpoint")

    taps = [KEY_RIGHT] if case["map"] else []
    taps.append(KEY_DOWN)  # Opponent count starts at two.
    bots = len(case["cpu"])
    if bots != 2:
        taps.append(KEY_LEFT if bots == 1 else KEY_RIGHT)
    taps.append(KEY_DOWN)  # Human faction starts at the cartridge's faction.
    taps.extend([KEY_RIGHT] * ((case["player"] - CARTRIDGES.index(cartridge)) % len(CARTRIDGES)))
    for default, wanted in zip(CPU_DEFAULTS, case["cpu"]):
        taps.append(KEY_DOWN)
        taps.extend([KEY_RIGHT] * ((wanted - default) % len(CARTRIDGES)))
    if case.get("cpu_team", False):
        taps.extend([KEY_DOWN, KEY_RIGHT])

    title_edges = []
    for i, tap in enumerate(taps):
        tick = TITLE_UPDATE + 2 * i
        title_edges.extend(((tick, tap), (tick + 1, 0)))
    shift = TITLE_UPDATE + 2 * len(taps) - edges[launch][0]
    field_edges = [(tick + shift, mask) for tick, mask in edges[launch:]]
    return title_edges + field_edges, SETUP_UPDATE + shift, case["end"] + shift


def read_value(replay, sym, sizes, name, size):
    if name not in sym or sizes.get(name) != size:
        raise ValueError(f"missing or unexpected symbol {name}")
    return int.from_bytes(replay.read(sym[name], size), "little", signed=False)


class ReplayPacing:
    """Measure play after setup while watching for resets from the title checkpoint."""

    def __init__(self, case_name, setup_update):
        self.case_name = case_name
        self.setup_update = setup_update
        self.screen = SCREEN_TITLE
        self.frame = None
        self.epoch = None
        self.intervals = Counter()

    def observe(self, update, screen, frame, epoch):
        if screen not in (SCREEN_TITLE, SCREEN_PLAY, SCREEN_PAUSE, SCREEN_RESULT):
            raise RuntimeError(f"{self.case_name}: invalid screen {screen} at input {update}")
        if self.screen != SCREEN_TITLE and screen == SCREEN_TITLE:
            raise RuntimeError(f"{self.case_name}: returned to title at input {update}")
        if self.screen == SCREEN_RESULT and screen != SCREEN_RESULT:
            raise RuntimeError(f"{self.case_name}: left the result screen at input {update}")
        if self.screen != SCREEN_TITLE and frame < self.frame:
            raise RuntimeError(
                f"{self.case_name}: world frame decreased from {self.frame} to {frame} at input {update}"
            )
        if update > self.setup_update and screen == SCREEN_PLAY:
            self.intervals[(epoch - self.epoch) & 0xffffffff] += 1
        self.screen, self.frame, self.epoch = screen, frame, epoch

    def summary(self):
        return {
            "checked_from_update": TITLE_UPDATE,
            "after_update": self.setup_update,
            "live_updates": sum(self.intervals.values()),
            "vblank_histogram": dict(sorted(self.intervals.items())),
            "late_updates": sum(count for interval, count in self.intervals.items() if interval > 2),
            "no_restarts": True,
        }


def match_setup(case):
    cpu = case["cpu"]
    map_id, player = case["map"], case["player"]
    if type(map_id) is not int or map_id not in (0, 1):
        raise ValueError("map must be a Frontier map ID")
    if type(player) is not int or not 0 <= player < len(CARTRIDGES):
        raise ValueError("player must be a Frontier faction ID")
    if (not isinstance(cpu, list) or not 1 <= len(cpu) <= 3 or
            any(type(faction) is not int or not 0 <= faction < len(CARTRIDGES) for faction in cpu)):
        raise ValueError("cpu must contain one to three faction IDs")
    cpu_team = case.get("cpu_team", False)
    if type(cpu_team) is not bool:
        raise ValueError("cpu_team must be a boolean")
    setup = {"screen": SCREEN_PLAY, "map": map_id, "player": player,
             "bots": len(cpu), "cpu": cpu}
    if "cpu_team" in case:
        setup["cpu_team"] = cpu_team
    return setup


def check_title(replay, sym, sizes, case_name, cartridge):
    if (read_value(replay, sym, sizes, "screen", 4) != SCREEN_TITLE or
            read_value(replay, sym, sizes, "frontier_human_faction", 1) != CARTRIDGES.index(cartridge)):
        raise RuntimeError(f"{case_name}: wrong title state for {cartridge}")


def check_match_setup(replay, sym, sizes, case_name, expected):
    setup = {
        "screen": read_value(replay, sym, sizes, "screen", 4),
        "map": read_value(replay, sym, sizes, "original_skirmish_map", 4),
        "player": read_value(replay, sym, sizes, "frontier_human_faction", 1),
        "bots": read_value(replay, sym, sizes, "skirmish_bots", 4),
    }
    if sizes.get("frontier_cpu_faction") != 3:
        raise ValueError("missing or unexpected symbol frontier_cpu_faction")
    setup["cpu"] = list(replay.read(sym["frontier_cpu_faction"], expected["bots"]))
    if "frontier_cpu_team" in sym or expected.get("cpu_team", False):
        team = read_value(replay, sym, sizes, "frontier_cpu_team", 4)
        if team != int(expected.get("cpu_team", False)):
            raise RuntimeError(f"{case_name}: wrong CPU team mode")
    if "cpu_team" in expected:
        setup["cpu_team"] = expected["cpu_team"]
    if setup != expected:
        raise RuntimeError(f"{case_name}: setup {setup} != {expected}")
    return setup


def run_case(case, runner, output, sym, sizes, cartridge="foundry", *, pacing=False):
    expected = match_setup(case)
    edges, setup_update, end = case_inputs(case, cartridge)
    if end <= setup_update:
        raise ValueError("case must continue beyond the setup checkpoint")

    rom = ROOT / f"build/Frontier-{cartridge.title()}-GBA.gba"
    proc, replay, log = physical.start(runner, rom, output, sym, sizes)
    try:
        replay.play_to(TITLE_UPDATE, edges)
        check_title(replay, sym, sizes, case["name"], cartridge)
        if pacing:
            timings = ReplayPacing(case["name"], setup_update)

            def observe(update):
                timings.observe(update, read_value(replay, sym, sizes, "screen", 4),
                                read_value(replay, sym, sizes, "frame", 4),
                                read_value(replay, sym, sizes, "last_flip_epoch", 4))

            observe(TITLE_UPDATE)
            replay.play_to(setup_update, edges, on_update=observe)
        else:
            replay.play_to(setup_update, edges)
        setup = check_match_setup(replay, sym, sizes, case["name"], expected)
        start_cycle = replay.clock()
        if pacing:
            replay.play_to(end, edges, on_update=observe)
        else:
            replay.play_to(end, edges)
        cycles = replay.clock() - start_cycle
        if cycles <= 0:
            raise RuntimeError(f"{case['name']}: emulator clock did not advance")
        result = {name: read_value(replay, sym, sizes, name, 4)
                  for name in ("screen", "won", "lost", "frame")}
        expected_result = {"screen": SCREEN_RESULT, "won": 1, "lost": 0,
                           "frame": case["game_tick"]}
        if result != expected_result:
            raise RuntimeError(f"{case['name']}: result {result} != {expected_result}")
        updates = end - setup_update
        timing = {"after_update": setup_update, "updates": updates,
                  "emulated_cycles": cycles,
                  "updates_per_second": round(GBA_CLOCK_HZ * updates / cycles, 2)}
        recorded = {"name": case["name"], "setup": setup, "end": end,
                    "result": result, "timing": timing}
        if pacing:
            recorded["pacing"] = timings.summary()
        return recorded
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
        log.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runner", type=Path, help="mGBA physical observer executable")
    parser.add_argument("--output", type=Path, required=True,
                        help="new directory for observer logs and results")
    parser.add_argument("--case", help="run only the case with this name")
    parser.add_argument("--cartridge", type=str.lower, choices=CARTRIDGES,
                        default="foundry", help="Frontier cartridge to replay (default: foundry)")
    parser.add_argument("--pacing", action="store_true",
                        help="record live VBlank intervals and reject match restarts")
    args = parser.parse_args()
    cases = json.loads((ROOT / "tests/frontier_win_inputs.json").read_text())
    if not isinstance(cases, list) or not cases:
        raise ValueError("input must be a nonempty list of cases")
    if args.case is not None:
        cases = [case for case in cases if case.get("name") == args.case]
        if len(cases) != 1:
            raise ValueError("--case must match exactly one case")
    elf = ROOT / f"build/frontier-{args.cartridge}.elf"
    sym, sizes = symbols(elf), symbol_sizes(elf)
    args.output.mkdir(parents=True, exist_ok=False)
    results = []
    pacing_options = {"pacing": True} if args.pacing else {}
    for index, case in enumerate(cases):
        case_dir = args.output / f"case-{index + 1}"
        case_dir.mkdir()
        results.append(run_case(case, args.runner, case_dir, sym, sizes, args.cartridge,
                                **pacing_options))
    (args.output / "result.json").write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    main()
