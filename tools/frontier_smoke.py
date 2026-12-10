#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Frontier headless smoke test: build, boot, start a match with buttons, win.

Builds the asset-free Frontier cartridge, boots it in the port-free headless
mGBA runner (tools/sc64_headless_replay.c) in its read-only --physical mode,
starts a match from the title screen and issues orders with ordinary button
input only (a checked-in tape from tests/frontier_win_inputs.json), then
asserts the outcome from guest game state: the result screen, the won and lost
flags and the exact game tick. It never writes guest memory.

On failure it exits 1 and writes the last rendered frame (last-frame.png) and
a short state dump (state.txt) into the output folder it prints. Without a
runner it prints SKIP and exits 0 (or 2 with --require-runner).

The runner is found in this order: --runner PATH, $SC64_HEADLESS_RUNNER,
build/sc64-headless-replay (built by `make headless-runner MGBA_SRC=...
MGBA_BUILD=...`), then $XDG_DATA_HOME/starcraft-playtest/sc64-headless-replay
(default ~/.local/share/...). A runner built before the framebuffer command
("f", --frame-output) still runs the test; its failures report that the runner
is too old for a screenshot. Results are emulator results, not hardware ones.
"""
from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import select
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_win_replay as win  # noqa: E402
from emulator_smoke import png  # noqa: E402

ROOT = win.ROOT
DEFAULT_CASE = "stone-gardens-bulwark"
DEFAULT_TIMEOUT = 600
UPDATE_LIMIT = 40_000
CHUNK = 256
KEY_NAMES = ("A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L")
SCREEN_NAMES = ("TITLE", "PLAY", "PAUSE", "RESULT")
EXPECTED = {"win": {"screen": win.SCREEN_RESULT, "won": 1, "lost": 0},
            "loss": {"screen": win.SCREEN_RESULT, "won": 0, "lost": 1}}
TOO_OLD = ("runner too old for screenshots: it lacks the framebuffer command; rebuild it "
           "from tools/sc64_headless_replay.c (make headless-runner)")


class SmokeFailure(RuntimeError):
    pass


def default_runners(env=os.environ):
    data = Path(env.get("XDG_DATA_HOME") or Path.home() / ".local/share")
    return [ROOT / "build/sc64-headless-replay", data / "starcraft-playtest/sc64-headless-replay"]


def find_runner(explicit=None, env=os.environ):
    """Return (path, source), or (None, reason). An explicit choice must exist."""
    for source, value in (("--runner", explicit), ("SC64_HEADLESS_RUNNER", env.get("SC64_HEADLESS_RUNNER"))):
        if value:
            path = Path(value).expanduser()
            if path.is_file() and os.access(path, os.X_OK):
                return path, source
            return None, f"{source} does not name an executable: {value}"
    for path in default_runners(env):
        if path.is_file() and os.access(path, os.X_OK):
            return path, "default location"
    return None, ("no headless runner: set SC64_HEADLESS_RUNNER or build one with "
                  "`make headless-runner MGBA_SRC=... MGBA_BUILD=...` (looked in "
                  + ", ".join(str(p) for p in default_runners(env)) + ")")


def buttons(mask):
    return "+".join(name for bit, name in enumerate(KEY_NAMES) if mask >> bit & 1) or "none"


def last_inputs(edges, completed, count=8):
    """The last button transitions applied before the given completed update."""
    return [(tick, mask) for tick, mask in edges if tick < completed][-count:]


def ppm_to_png(ppm, out):
    parts = ppm.read_bytes().split(b"\n", 3)
    if len(parts) != 4:
        raise ValueError(f"{ppm} is not a 240x160 binary PPM")
    *header, rest = parts
    if header[0] != b"P6" or header[1] != b"240 160" or header[2] != b"255" or len(rest) != 240 * 160 * 3:
        raise ValueError(f"{ppm} is not a 240x160 binary PPM")
    png(out, rest, 240, 160)
    return out


def probe_frame_support(runner, rom, workdir):
    """True if the runner accepts --frame-output; old runners exit before READY."""
    home = workdir / "probe-home"
    home.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(home / ".config"), TMPDIR=str(home))
    proc = subprocess.Popen([str(runner.resolve()), str(rom.resolve()), "--physical",
                             "--frame-output", str((workdir / "probe-frame.ppm").resolve())],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                            text=True, env=env)
    try:
        ready = bool(select.select([proc.stdout], [], [], 30)[0]) and proc.stdout.readline().strip() == "READY"
        if ready:
            proc.stdin.write("q\n")
            proc.stdin.flush()
        proc.wait(timeout=10)
        return ready
    except (subprocess.TimeoutExpired, OSError):
        return False
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        proc.stdin.close()
        proc.stdout.close()


class Observer:
    def __init__(self, elf, replay, sym, sizes):
        self.replay, self.sym, self.sizes = replay, sym, sizes
        self.banks = {}
        try:
            from sc64_races_profile import dwarf_struct_layout
            for struct, bank in (("Unit", "u"), ("Building", "b")):
                stride, layout = dwarf_struct_layout(elf, struct)
                if stride and sizes.get(bank, 0) % stride == 0:
                    self.banks[struct] = (bank, stride, layout)
        except Exception as error:  # Counts are diagnostic only.
            self.banks_error = str(error)

    def value(self, name):
        return win.read_value(self.replay, self.sym, self.sizes, name, 4)

    def outcome(self):
        return {name: self.value(name) for name in ("screen", "won", "lost", "frame")}

    def live_counts(self):
        from sc64_skirmish_sram_continuation import entity_rows
        counts = {}
        for struct, (bank, stride, layout) in self.banks.items():
            rows = entity_rows(self.replay.read(self.sym[bank], self.sizes[bank]), stride, layout, ("owner",))
            counts[struct.lower() + "s"] = dict(sorted(Counter(row[1] for row in rows).items()))
        return counts


def write_state(path, lines):
    path.write_text("\n".join(lines) + "\n")


def run(args, runner, source, output):
    cartridge = args.cartridge
    rom = ROOT / f"build/Frontier-{cartridge.title()}-GBA.gba"
    elf = ROOT / f"build/frontier-{cartridge}.elf"
    if not args.no_build:
        # Drop an enclosing make's jobserver so `make frontier-smoke` builds cleanly.
        env = {k: v for k, v in os.environ.items() if k not in ("MAKEFLAGS", "MFLAGS", "MAKELEVEL")}
        subprocess.run(["make", "-j2", f"frontier-{cartridge}"], cwd=ROOT, check=True, env=env,
                       stdout=subprocess.DEVNULL if args.quiet_build else None)
    cases = [c for c in json.loads((ROOT / "tests/frontier_win_inputs.json").read_text())
             if c.get("name") == args.case]
    if len(cases) != 1:
        raise SmokeFailure(f"--case must name exactly one case in tests/frontier_win_inputs.json: {args.case}")
    case = cases[0]
    expected_setup = win.match_setup(case)
    edges, setup_update, end = win.case_inputs(case, cartridge)
    if end > args.max_updates:
        raise SmokeFailure(f"case needs {end} updates, above the {args.max_updates}-update limit")
    sym, sizes = win.symbols(elf), win.symbol_sizes(elf)

    # mGBA logs tens of MB per match on stderr; keep the folder small.
    (output / "headless.log").symlink_to(os.devnull)
    frame_supported = probe_frame_support(runner, rom, output)
    ppm = output / "last-frame.ppm"
    started = time.monotonic()
    proc, replay, log = win.physical.start(runner, rom, output, sym, sizes,
                                           frame_output=ppm if frame_supported else None)
    observer = Observer(elf, replay, sym, sizes)
    stage = "boot"
    try:
        def advance(stop):
            while replay.completed < stop:
                if time.monotonic() - started > args.timeout:
                    raise SmokeFailure(f"wall-clock timeout of {args.timeout} s at update {replay.completed}")
                replay.play_to(min(stop, replay.completed + CHUNK), edges)

        stage = "title"
        advance(win.TITLE_UPDATE)
        win.check_title(replay, sym, sizes, case["name"], cartridge)
        stage = "match setup"
        advance(setup_update)
        setup = win.check_match_setup(replay, sym, sizes, case["name"], expected_setup)
        setup_counts = observer.live_counts()
        stage = "orders"
        advance(end)
        stage = "outcome"
        result = observer.outcome()
        expected = dict(EXPECTED[args.expect], frame=case["game_tick"])
        if result != expected:
            raise SmokeFailure(f"outcome {result} != expected {expected}")
        report = {"status": "pass", "case": case["name"], "cartridge": cartridge, "setup": setup,
                  "updates": replay.completed, "result": result,
                  "live_at_setup": setup_counts, "live_at_end": observer.live_counts(),
                  "wall_seconds": round(time.monotonic() - started, 1),
                  "runner": str(runner), "runner_source": source,
                  "screenshot_support": frame_supported,
                  "rom_sha256": hashlib.sha256(rom.read_bytes()).hexdigest()}
        (output / "result.json").write_text(json.dumps(report, indent=2) + "\n")
        return report
    except (SmokeFailure, RuntimeError, ValueError, OSError) as error:
        lines = [f"FAIL at stage: {stage}", f"reason: {error}", f"case: {case['name']} on {cartridge}",
                 f"expected outcome: {args.expect} at game tick {case['game_tick']} after update {end}",
                 f"wall seconds: {time.monotonic() - started:.1f}", f"runner: {runner} ({source})"]
        alive = proc.poll() is None
        lines.append(f"update count (completed main loops): {replay.completed}")
        if alive:
            try:
                state = observer.outcome()
                screen = state["screen"]
                lines += [f"game tick: {state['frame']}",
                          f"screen: {SCREEN_NAMES[screen] if screen < 4 else screen}",
                          f"won: {state['won']}  lost: {state['lost']}"]
                for kind, counts in observer.live_counts().items():
                    lines.append(f"live {kind} by owner: {counts or 'none'}  total {sum(counts.values())}")
            except Exception as read_error:
                lines.append(f"state read failed: {read_error}")
        else:
            lines.append(f"runner exited with status {proc.returncode}; no guest state")
        lines.append(f"held buttons: {buttons(replay.held)}")
        lines.append("last inputs (update: buttons):")
        lines += [f"  {tick}: {buttons(mask)}" for tick, mask in last_inputs(edges, replay.completed)]
        if not frame_supported:
            lines.append(f"screenshot: {TOO_OLD}")
        elif not alive:
            lines.append("screenshot: unavailable, the runner exited")
        else:
            try:
                replay.export_frame()
                ppm_to_png(ppm, output / "last-frame.png")
                ppm.unlink()
                lines.append(f"screenshot: {output / 'last-frame.png'}")
            except (RuntimeError, ValueError, OSError) as shot_error:
                lines.append(f"screenshot failed: {shot_error}")
        write_state(output / "state.txt", lines)
        raise SmokeFailure(str(error)) from error
    finally:
        if proc.poll() is None:
            proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
        log.close()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--runner", help="headless runner executable (overrides SC64_HEADLESS_RUNNER)")
    parser.add_argument("--cartridge", type=str.lower, choices=win.CARTRIDGES, default="foundry")
    parser.add_argument("--case", default=DEFAULT_CASE, help=f"win tape to play (default: {DEFAULT_CASE})")
    parser.add_argument("--expect", choices=tuple(EXPECTED), default="win",
                        help="outcome to assert; 'loss' deliberately fails to show the failure artefacts")
    parser.add_argument("--output", type=Path, help="new folder for logs and failure artefacts "
                        "(default: build/frontier-smoke/<time>)")
    parser.add_argument("--timeout", type=int, default=DEFAULT_TIMEOUT, help="wall-clock limit in seconds")
    parser.add_argument("--max-updates", type=int, default=UPDATE_LIMIT, help="refuse tapes longer than this")
    parser.add_argument("--no-build", action="store_true", help="use the already built cartridge")
    parser.add_argument("--quiet-build", action="store_true", help="hide make output")
    parser.add_argument("--require-runner", action="store_true", help="exit 2 instead of skipping without a runner")
    args = parser.parse_args(argv)

    runner, source = find_runner(args.runner)
    if runner is None:
        print(f"SKIP frontier smoke: {source}")
        return 2 if args.require_runner or args.runner else 0
    output = args.output or ROOT / "build/frontier-smoke" / time.strftime("%Y%m%d-%H%M%S")
    try:
        output.mkdir(parents=True, exist_ok=False)
    except FileExistsError:
        print(f"FAIL frontier smoke: output folder already exists: {output}")
        return 1
    print(f"frontier smoke: runner {runner} ({source}); output {output}", flush=True)
    try:
        report = run(args, runner, source, output)
    except (SmokeFailure, subprocess.CalledProcessError, RuntimeError, ValueError, OSError) as error:
        print(f"FAIL frontier smoke: {error}")
        if (output / "state.txt").exists():
            print((output / "state.txt").read_text(), end="")
        print(f"artefacts: {output}")
        return 1
    print(f"PASS frontier smoke: {report['case']} on {report['cartridge']}: won at game tick "
          f"{report['result']['frame']} after {report['updates']} updates in {report['wall_seconds']} s "
          f"(live at end: {report['live_at_end']})")
    if not report["screenshot_support"]:
        print(f"note: {TOO_OLD}")
    print(f"output: {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
