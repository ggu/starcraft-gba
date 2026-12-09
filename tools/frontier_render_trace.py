#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare every presented Frontier frame of two host renderer builds.

The host driver tests/frontier_render_trace.c replays a controller tape
through game_update()/game_render() and prints a hash of each presented
page and of its displayed RGB frame. ``build`` compiles the driver from a
source tree (for example a base commit checked out in a scratch worktree),
``compare`` replays the same tapes through two drivers and reports the
first update whose frame differs. Tapes are the in-tree win cases, the
dense-benchmark tapes, or ``transitions``: a win-case prefix followed by
scripted pauses, saves, loads, restarts, menu and list use, selection
changes, box selection and cursor scrolling to every map edge; or
``transitions-maps``: a won match, the title, the next map and play on it.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import frontier_win_replay as win  # noqa: E402

KEY = dict(A=1, B=2, SELECT=4, START=8, RIGHT=16, LEFT=32, UP=64, DOWN=128, R=256, L=512)
FACTION = {"foundry": 0, "rovers": 1, "bulwark": 2}
SOURCES = ["common/gba.c", "starcraft/sc64_bc_body_art.c", "starcraft/sc64_interceptor_motion.c",
           "starcraft/sc64_interceptor_pool_codec.c"]


def flags(tree):
    out = subprocess.run(["make", "-s", "-p", "-n"], cwd=tree, capture_output=True, text=True).stdout
    for line in out.splitlines():
        if line.startswith("ORIGINAL_SKIRMISH_FLAGS"):
            return line.split("=", 1)[1].split()
    raise RuntimeError("ORIGINAL_SKIRMISH_FLAGS not found")


def build(tree, cartridge, output, defines=()):
    tree = Path(tree).resolve()
    subprocess.run(["make", "-s", "build/frontier_sight_masks.h"], cwd=tree, check=True)
    driver = ROOT / "tests" / "frontier_render_trace.c"
    command = [os.environ.get("CLANG", "clang"), "-std=c11", "-O2", "-w", "-DGBA_HOST", f"-I{tree}/common",
               f"-I{tree}/starcraft", *[f.replace("-Ibuild", f"-I{tree}/build") for f in flags(tree)],
               f"-DSC_FRONTIER_FACTION={FACTION[cartridge]}", *[f"-D{d}" for d in defines],
               f"-DFRONTIER_TRACE_GAME=\"{tree}/starcraft/game.c\"",
               str(driver), *[str(tree / s) for s in SOURCES], "-o", str(output)]
    subprocess.run(command, check=True)


def case(name):
    for path in (ROOT / "tests" / "frontier_win_inputs.json",):
        for entry in json.loads(path.read_text()):
            if entry["name"] == name:
                return entry
    for path in (ROOT / "tests" / "frontier_battle_inputs").glob("*.json"):
        entry = json.loads(path.read_text())
        if entry["name"] == name:
            return entry
    raise KeyError(name)


def tape_edges(name, cartridge, end=None):
    entry = case(name)
    edges, _, last = win.case_inputs(entry, cartridge)
    return list(edges), end if end is not None else last


def transitions(cartridge, prefix_case="stone-gardens-two-cpus", at=6000):
    """A played prefix with units and buildings, then scripted transitions."""
    edges, _ = tape_edges(prefix_case, cartridge)
    edges = [(t, m) for t, m in edges if t < at]
    t = at
    script = []

    def hold(keys, n, gap=2):
        nonlocal t
        mask = 0
        for k in keys.split("+"):
            mask |= KEY[k]
        script.append((t, mask))
        t += n
        script.append((t, 0))
        t += gap

    def tap(keys, gap=3):
        hold(keys, 1, gap)

    tap("START", 6)                      # pause
    for k in ("DOWN", "DOWN", "UP", "DOWN", "DOWN", "UP"): tap(k)
    tap("B", 20)                         # save
    tap("A", 6)                          # resume (cursor reset)
    for _ in range(3):                   # cycle units, then the army
        tap("L", 4)
    tap("R", 4)
    tap("B", 6)                          # order list
    for _ in range(12): tap("DOWN")
    for _ in range(4): tap("UP")
    tap("B", 6)                          # close
    tap("B", 6)
    tap("A", 6)                          # pick the first order (move)
    hold("RIGHT", 30)
    tap("B", 6)                          # cancel the order mode
    tap("SELECT", 6)                     # drop the selection
    for keys, n in (("LEFT+R", 240), ("UP+R", 240), ("RIGHT+R", 480), ("DOWN+R", 480),
                    ("LEFT+R", 480), ("UP+R", 120), ("RIGHT", 40), ("DOWN", 40)):
        hold(keys, n, 4)                 # every map edge and corner
    hold("L", 4, 0)                      # box selection: hold L and drag
    script.append((t, KEY["L"] | KEY["RIGHT"])); t += 25
    script.append((t, KEY["L"] | KEY["RIGHT"] | KEY["DOWN"])); t += 25
    script.append((t, 0)); t += 4
    tap("A", 6)
    for _ in range(4): tap("L", 4)
    tap("A", 8)
    tap("B", 6); tap("DOWN"); tap("DOWN"); tap("A", 8)   # build placement mode
    hold("UP", 20); tap("B", 6)
    tap("START", 6); tap("DOWN"); tap("DOWN"); tap("A", 30)  # load the save
    tap("START", 6)
    tap("A", 8)
    tap("START", 6); tap("L", 30)        # load via its key
    tap("START", 6)
    for _ in range(60):                  # play on with the selection
        tap("A", 2); tap("RIGHT", 2)
    tap("START", 6); tap("R", 30)        # restart
    tap("A", 40)
    return edges + script, t + 120


def transitions_maps(cartridge, win_case="stone-gardens-bulwark"):
    """A won match, then the title, the next map and play on it."""
    edges, last = tape_edges(win_case, cartridge)
    t = last + 30
    script = []
    for keys, gap in (("B", 30), ("RIGHT", 10), ("A", 20)):
        script += [(t, KEY[keys]), (t + 1, 0)]
        t += 1 + gap
    for keys, n in (("RIGHT+R", 160), ("DOWN+R", 160), ("LEFT", 30), ("UP+R", 90)):
        mask = 0
        for k in keys.split("+"):
            mask |= KEY[k]
        script += [(t, mask), (t + n, 0)]
        t += n + 6
    return edges + script, t + 60


def edges_text(edges, end):
    return f"{end}\n" + "".join(f"{t} {m}\n" for t, m in sorted(edges, key=lambda e: e[0]))


def run(driver, edges, end, notes=None):
    out = subprocess.run([str(driver)], input=edges_text(edges, end), capture_output=True, text=True, check=True)
    if notes is not None:
        notes.extend(out.stderr.splitlines())
    return out.stdout.splitlines()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    b = sub.add_parser("build", help="compile the host driver against a source tree")
    b.add_argument("tree")
    b.add_argument("output")
    b.add_argument("--cartridge", choices=FACTION, default="foundry")
    b.add_argument("-D", dest="defines", action="append", default=[],
                   help="extra macro, e.g. SC_FRONTIER_FIELD_CACHE_VERIFY")
    c = sub.add_parser("compare", help="compare the frames of two drivers on tapes")
    c.add_argument("base")
    c.add_argument("candidate")
    c.add_argument("tapes", nargs="+", help="win or battle case names, 'transitions' or 'transitions-maps'")
    c.add_argument("--cartridge", choices=FACTION, default="foundry")
    c.add_argument("--end", type=int, help="stop each tape at this update")
    args = parser.parse_args()
    if args.command == "build":
        build(args.tree, args.cartridge, Path(args.output).resolve(), args.defines)
        return 0
    failed = 0
    for name in args.tapes:
        if name == "transitions":
            edges, end = transitions(args.cartridge)
        elif name == "transitions-maps":
            edges, end = transitions_maps(args.cartridge)
        else:
            edges, end = tape_edges(name, args.cartridge, args.end)
        notes = []
        a, b = run(args.base, edges, end), run(args.candidate, edges, end, notes)
        screens = sorted({line.split()[1] for line in a})
        rows = [line.split() for line in a]
        seen = {"menu": sum(r[5] == "1" for r in rows), "order modes": sum(r[6] != "0" for r in rows),
                "box": sum(r[7] == "2" for r in rows), "building selected": sum(r[8] != "-1" for r in rows),
                "selection changes": sum(x[9] != y[9] or x[8] != y[8] for x, y in zip(rows, rows[1:])),
                "camera moves": sum(x[10:12] != y[10:12] for x, y in zip(rows, rows[1:]))}
        if rows and len(rows[0]) > 16:
            # Static-object transitions the renderer's caches depend on.
            pairs = [(x, y) for x, y in zip(rows, rows[1:]) if x[1] == y[1] == "1"]
            n = lambda r, k: int(r[k])
            seen.update({
                "construction starts": sum(n(y, 13) > n(x, 13) for x, y in pairs),
                "constructions finished": sum(n(y, 13) < n(x, 13) and n(y, 12) == n(x, 12) for x, y in pairs),
                "buildings destroyed": sum(n(y, 12) < n(x, 12) for x, y in pairs),
                "minerals depleted": sum(n(y, 14) < n(x, 14) for x, y in pairs),
                "statics revealed in place": sum(n(y, 15) > n(x, 15) and x[10:12] == y[10:12] for x, y in pairs),
                "statics covered in place": sum(n(y, 15) < n(x, 15) and x[10:12] == y[10:12] and
                                                n(y, 12) == n(x, 12) and n(y, 14) == n(x, 14) for x, y in pairs),
                "statics changed by scrolling": sum(n(y, 15) != n(x, 15) and x[10:12] != y[10:12] for x, y in pairs),
                "page flips": sum(x[16] != y[16] for x, y in zip(rows, rows[1:]))})
        if rows and len(rows[0]) > 19:
            # What the persistent field background marks and restores.
            seen.update({
                "toast frames": sum(r[17] == "1" for r in rows),
                "deaths over buildings": sum(r[18] == "1" for r in rows),
                "effects at the field edge": sum(r[19] == "1" for r in rows),
                "returns to play": sum(x[1] != "1" and y[1] == "1" for x, y in zip(rows, rows[1:])),
                "map changes": sum(x[20] != y[20] for x, y in zip(rows, rows[1:]))})
        coverage = ", ".join(f"{k} {v}" for k, v in seen.items())
        diff = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), None)
        if diff is None and len(a) != len(b):
            diff = min(len(a), len(b))
        if diff is None:
            print(f"{name}: {len(a)} updates identical (screens {','.join(screens)}; {coverage})"
                  + "".join(f"; {note}" for note in notes))
        else:
            failed = 1
            print(f"{name}: first difference at update {diff}: {a[diff] if diff < len(a) else '-'} | "
                  f"{b[diff] if diff < len(b) else '-'}")
    return failed


if __name__ == "__main__":
    sys.exit(main())
