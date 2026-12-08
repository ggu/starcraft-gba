#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Frontier pacing gate: the dense benchmarks must keep two-VBlank pacing.

Builds the Frontier cartridges, runs every benchmark of
tests/frontier_dense_benchmarks.json through ``frontier_dense_bench.py frame``
on a headless profiling runner, prints one table per run and fails when, for
any benchmark:

* an update is presented later than two VBlanks after the previous one;
* an update's busy time (all main-loop work except the VBlank wait) exceeds
  the two-VBlank deadline of 561,792 cycles;
* total busy p95 or max exceeds its budget in tests/frontier_pace_budgets.json;
* static ROM text, IWRAM or EWRAM use exceeds its budget in the same file;
* with --compare, any state digest, the exported SRAM or any presented page
  differs from the base.

All numbers are emulated cycles from mGBA 0.10.5, not timings of a physical
GBA. They are deterministic: the same ROM and tape give the same counts.

Without a usable runner the gate prints why and exits 0 (a skip), unless
--require-runner is given. The runner is the first of --runner,
$SC64_HEADLESS_RUNNER, build/, then ~/.local/share/starcraft-playtest/ (in
each folder sc64-headless-profile, then sc64-headless-replay). A runner
without the profiling commands is reported and skipped. Build one with
``make frontier-pace-runner``.

Exit status: 0 pass or skip, 1 gate failure, 2 runner or usage error.
"""
import argparse
from collections import Counter
import difflib
import hashlib
import json
import math
import os
from pathlib import Path
import select
import shutil
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_dense_bench as bench_tool  # noqa: E402
import frontier_win_replay as win  # noqa: E402

ROOT = bench_tool.ROOT
SPEC = bench_tool.SPEC
BUDGETS = ROOT / "tests/frontier_pace_budgets.json"
DEADLINE = bench_tool.TWO_VBLANKS
MAX_VBLANKS = 2
VBLANK_HZ = 59.7275
RUNNER_ENV = "SC64_HEADLESS_RUNNER"
RUNNER_NAME = "sc64-headless-profile"
# The profiling build first; a plain replay runner is found too, and the probe explains what it lacks.
RUNNER_NAMES = (RUNNER_NAME, "sc64-headless-replay")
PLAYTEST_HOME = Path.home() / ".local/share/starcraft-playtest"
DEFAULT_OUTPUT = ROOT / "build/frontier-pace"
MARKER = "pace-result.json"
# Benchmarks for --quick: the two densest battle windows, about a third of the full run.
QUICK = ("full-melee", "combat-effects")
MEMORY_KEYS = ("rom_text_bytes", "iwram_code_and_data_bytes", "ewram_data_bytes", "ewram_bss_bytes")
DEFAULT_CYCLE_MARGIN = 3.0
DEFAULT_MEMORY_MARGIN = {"rom_text_bytes": 1.0, "iwram_code_and_data_bytes": 0.0,
                         "ewram_data_bytes": 1.0, "ewram_bss_bytes": 1.0}
# Leaf categories of a frame that do work; the rest are idle or sums of these.
BUSY_CATEGORIES = tuple(name for name in bench_tool.FRAME_CATEGORIES.values() if name != "idle")


class RunnerError(RuntimeError):
    """The runner is missing a feature the gate needs, or failed."""


# ---------------------------------------------------------------- decisions

def stats3(values):
    s = bench_tool.stats(values)
    return {"mean": s["mean"], "p95": s["p95"], "max": s["max"]}


def worst_category(cycles):
    """The busy category that used the most cycles in one update."""
    name = max(BUSY_CATEGORIES, key=lambda k: (cycles.get(k, 0), k))
    return name, cycles.get(name, 0)


def describe(frame, index):
    category, spent = worst_category(frame["cycles"])
    return {"update": frame["update"], "index": index, "game_tick": frame["frame"],
            "busy": frame["cycles"]["busy"], "top_category": category, "top_category_cycles": spent}


def summarize_frames(frames):
    """Per-run figures from frontier_dense_bench frame rows (frames.jsonl)."""
    play = [(i, f) for i, f in enumerate(frames) if f["screen"] == win.SCREEN_PLAY]
    busy = [f["cycles"]["busy"] for _, f in play]
    deltas = [(b["flip_epoch"] - a["flip_epoch"]) & 0xffffffff for a, b in zip(frames, frames[1:])]
    out = {"updates": len(frames), "play_updates": len(play), "deadline_cycles": DEADLINE,
           "vblanks_per_update": {str(k): v for k, v in sorted(Counter(deltas).items())},
           "updates_per_second": round(VBLANK_HZ * len(deltas) / sum(deltas), 2) if sum(deltas) else None}
    if play:
        out["game_update"] = stats3([f["cycles"]["update"] for _, f in play])
        out["busy"] = stats3(busy)
        out["min_slack"] = DEADLINE - max(busy)
        out["over_deadline"] = sum(b > DEADLINE for b in busy)
        worst_i, worst = max(play, key=lambda p: (p[1]["cycles"]["busy"], -p[0]))
        out["worst_update"] = describe(worst, worst_i)
    return out


def check_run(name, cartridge, frames, summary, cycle_budget):
    """Failures of one benchmark run: pacing, deadline and cycle budgets."""
    failures = []
    base = {"benchmark": name, "cartridge": cartridge}
    for i in range(1, len(frames)):
        delta = (frames[i]["flip_epoch"] - frames[i - 1]["flip_epoch"]) & 0xffffffff
        if delta > MAX_VBLANKS:
            failures.append({**base, "check": "late_presentation", "vblanks": delta,
                             "limit": MAX_VBLANKS, **describe(frames[i], i)})
    for i, f in enumerate(frames):
        if f["screen"] == win.SCREEN_PLAY and f["cycles"]["busy"] > DEADLINE:
            failures.append({**base, "check": "over_deadline", "limit": DEADLINE, **describe(f, i)})
    if not summary.get("play_updates"):
        failures.append({**base, "check": "no_play_updates"})
        return failures
    if cycle_budget is None:
        failures.append({**base, "check": "missing_budget",
                         "detail": f"no cycle budget for {name}; run with --update-budgets"})
        return failures
    for stat in ("p95", "max"):
        key = f"busy_{stat}"
        entry = cycle_budget.get(key)
        value = summary["busy"][stat]
        if entry is None:
            failures.append({**base, "check": "missing_budget", "detail": f"{key} for {name}"})
        elif value > entry["budget"]:
            failures.append({**base, "check": f"budget_{key}", "value": value, "limit": entry["budget"],
                             "measured_for_budget": entry["measured"], **summary["worst_update"]})
    return failures


def check_memory(cartridge, memory, memory_budget):
    failures = []
    if memory_budget is None:
        return [{"cartridge": cartridge, "check": "missing_budget",
                 "detail": f"no memory budget for {cartridge}; run with --update-budgets"}]
    for key in MEMORY_KEYS:
        entry = memory_budget.get(key)
        if entry is None:
            failures.append({"cartridge": cartridge, "check": "missing_budget", "detail": key})
        elif memory[key] > entry["budget"]:
            failures.append({"cartridge": cartridge, "check": f"memory_{key}", "value": memory[key],
                             "limit": entry["budget"], "measured_for_budget": entry["measured"]})
    return failures


def budget_from(measured, margin_percent):
    return measured + math.ceil(measured * margin_percent / 100.0)


def updated_budgets(old, runs, commit, emulator):
    """A new budget document: measured values of this run, the file's margins kept.

    ``runs`` is a list of (benchmark, cartridge, summary, memory, ROM SHA-256); a summary of
    None records only the cartridge's memory. Cycle budgets
    are per benchmark and take the largest value over the cartridges that ran;
    entries this run did not measure are kept."""
    cycle_margin = old.get("cycle_margin_percent", DEFAULT_CYCLE_MARGIN)
    memory_margin = {**DEFAULT_MEMORY_MARGIN, **old.get("memory_margin_percent", {})}
    cycles = {k: dict(v) for k, v in old.get("cycles", {}).items()}
    memory = {k: dict(v) for k, v in old.get("memory", {}).items()}
    measured = {}
    roms = dict(old.get("rom_sha256", {}))
    for name, _, summary, _, _ in runs:
        if summary is None:  # memory only
            continue
        for stat in ("p95", "max"):
            key = f"busy_{stat}"
            measured.setdefault(name, {})[key] = max(measured.get(name, {}).get(key, 0), summary["busy"][stat])
    for name, values in measured.items():
        cycles[name] = {k: {"measured": v, "budget": budget_from(v, cycle_margin)} for k, v in sorted(values.items())}
    for _, cartridge, _, mem, rom in runs:
        roms[cartridge] = rom
        memory[cartridge] = {k: {"measured": mem[k], "budget": budget_from(mem[k], memory_margin[k])}
                             for k in MEMORY_KEYS}
    return {
        "about": old.get("about", ABOUT),
        "source_commit": commit,
        "measured_with": emulator,
        "deadline_cycles": DEADLINE,
        "cycle_margin_percent": cycle_margin,
        "memory_margin_percent": memory_margin,
        "cycles": dict(sorted(cycles.items())),
        "memory": dict(sorted(memory.items())),
        "rom_sha256": dict(sorted(roms.items())),
    }


ABOUT = ("Budgets for tools/frontier_pace_gate.py (make frontier-pace). Cycle budgets are emulated "
         "mGBA cycles per update of total busy time over the benchmark window (all cartridges share one "
         "budget); memory budgets are bytes from the linked ELF. budget = measured + ceil(measured * "
         "margin / 100). Refresh with ./dev pace --update-budgets and review the diff.")


def dump_budgets(doc):
    """JSON with one line per measured/budget pair, so a change is a one-line diff."""
    def pair(v):
        return json.dumps(v, separators=(", ", ": "))
    lines = ["{"]
    head = [k for k in doc if k not in ("cycles", "memory", "rom_sha256")]
    for k in head:
        lines.append(f"  {json.dumps(k)}: {json.dumps(doc[k])},")
    for section in ("cycles", "memory"):
        lines.append(f"  {json.dumps(section)}: {{")
        groups = list(doc[section].items())
        for gi, (group, entries) in enumerate(groups):
            lines.append(f"    {json.dumps(group)}: {{")
            items = list(entries.items())
            for ii, (k, v) in enumerate(items):
                lines.append(f"      {json.dumps(k)}: {pair(v)}{',' if ii + 1 < len(items) else ''}")
            lines.append("    }" + ("," if gi + 1 < len(groups) else ""))
        lines.append("  },")
    lines.append(f'  "rom_sha256": {json.dumps(doc.get("rom_sha256", {}), separators=(", ", ": "))}')
    lines.append("}")
    return "\n".join(lines) + "\n"


def failure_line(f):
    where = f.get("benchmark", "memory") + " on " + f["cartridge"]
    text = f"FAIL {f['check']}: {where}"
    if "value" in f:
        text += f": {f['value']:,} > budget {f['limit']:,} (budget measured {f['measured_for_budget']:,})"
    if f["check"] == "late_presentation":
        text += f": presented after {f['vblanks']} VBlanks (limit {f['limit']})"
    if f["check"] == "over_deadline":
        text += f": busy {f['busy']:,} > deadline {f['limit']:,}"
    if "update" in f:
        text += (f"; update {f['update']} (index {f['index']} in window), game tick {f['game_tick']}, "
                 f"busy {f['busy']:,}, most cycles in {f['top_category']} ({f['top_category_cycles']:,})")
    if "detail" in f:
        text += f": {f['detail']}"
    return text


def table(name, cartridge, s, cycle_budget):
    b = (cycle_budget or {})
    lines = [f"{name} on {cartridge}: {s['updates']} updates, deadline {DEADLINE:,} cycles",
             f"{'':16}{'mean':>10}{'p95':>10}{'max':>10}{'p95 budget':>12}{'max budget':>12}"]
    lines.append(f"{'game_update':16}{s['game_update']['mean']:>10,}{s['game_update']['p95']:>10,}"
                 f"{s['game_update']['max']:>10,}")
    bp = b.get("busy_p95", {}).get("budget")
    bm = b.get("busy_max", {}).get("budget")
    lines.append(f"{'total busy':16}{s['busy']['mean']:>10,}{s['busy']['p95']:>10,}{s['busy']['max']:>10,}"
                 f"{(f'{bp:,}' if bp else '-'):>12}{(f'{bm:,}' if bm else '-'):>12}")
    hist = ", ".join(f"{k}x{v}" for k, v in s["vblanks_per_update"].items())
    lines.append(f"min slack {s['min_slack']:,}; over deadline {s['over_deadline']}; "
                 f"VBlanks/update {hist}; updates/s {s['updates_per_second']}")
    return "\n".join(lines)


# ---------------------------------------------------------------- runner

def find_runner(option, env=os.environ, root=ROOT, playtest=PLAYTEST_HOME):
    """(path, how found) of the first candidate that exists, or (None, tried)."""
    candidates = []
    if option:
        candidates.append((Path(option), "--runner"))
    if env.get(RUNNER_ENV):
        candidates.append((Path(env[RUNNER_ENV]), f"${RUNNER_ENV}"))
    for folder, how in ((root / "build", "build/"), (playtest, str(playtest))):
        candidates += [(folder / name, how) for name in RUNNER_NAMES]
    for path, how in candidates:
        if path.is_file() and os.access(path, os.X_OK):
            return path, how
        if how in ("--runner", f"${RUNNER_ENV}"):
            raise RunnerError(f"runner given by {how} is not an executable file: {path}")
    return None, [str(p) for p, _ in candidates]


def probe_runner(runner, rom):
    """Start the runner on a ROM and check the profiling commands the gate uses."""
    with tempfile.TemporaryDirectory(prefix="frontier-pace-probe-") as home:
        env = {**os.environ, "HOME": home, "XDG_CONFIG_HOME": home}
        try:
            proc = subprocess.Popen([str(runner), str(rom), "--physical"], stdin=subprocess.PIPE,
                                    stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, env=env)
        except OSError as error:
            raise RunnerError(f"cannot start {runner}: {error}") from error
        try:
            def ask(command):
                if command:
                    proc.stdin.write(command + "\n")
                    proc.stdin.flush()
                if not select.select([proc.stdout], [], [], 30)[0]:
                    raise RunnerError(f"{runner} did not answer {command or 'start-up'}")
                return proc.stdout.readline().rstrip("\n")
            if ask(None) != "READY":
                raise RunnerError(f"{runner} is not a headless replay runner (no READY line)")
            missing = []
            reply = ask("PG")
            if not (reply.startswith("CATS ") and len(reply.split()) == 66):
                missing.append("PG frame-category counters")
            if ask("PX0,0") != "OK":
                missing.append("PX profile exclusion")
            if not ask("PH").startswith("HASH "):
                missing.append("PH presented-frame hashes")
            if missing:
                raise RunnerError(f"{runner} lacks {', '.join(missing)}: it is not built with "
                                  "-DSC64_HEADLESS_PROFILE from this checkout's tools/sc64_headless_replay.c "
                                  "(make frontier-pace-runner)")
        except (BrokenPipeError, OSError) as error:
            raise RunnerError(f"{runner} failed during the feature probe: {error}") from error
        finally:
            proc.kill()
            proc.wait()


# ---------------------------------------------------------------- running

def git_commit():
    try:
        head = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, check=True,
                              capture_output=True, text=True).stdout.strip()
        dirty = subprocess.run(["git", "status", "--porcelain", "--untracked-files=no", "--",
                                "starcraft", "common"], cwd=ROOT, check=True,
                               capture_output=True, text=True).stdout.strip()
        return head + ("-dirty" if dirty else "")
    except (OSError, subprocess.CalledProcessError):
        return "unknown"


def prepare_output(path):
    if path.exists():
        if any(path.iterdir()) and not (path / MARKER).exists() and not (path / "pace-running").exists():
            raise SystemExit(f"ERROR: {path} exists and is not a pace-gate output; choose another --output")
        shutil.rmtree(path)
    path.mkdir(parents=True)
    (path / "pace-running").write_text("")


def run_one(runner, build, name, cartridge, output):
    bench, tape = bench_tool.load_spec(name)
    started = time.monotonic()
    try:
        result = bench_tool.capture(bench, tape, runner, output, cartridge, digest=True, build=build, frame=True)
    except RuntimeError as error:
        if "rejected" in str(error) or "timed out" in str(error) or "backend" in str(error):
            raise RunnerError(f"{name} on {cartridge}: {error}") from error
        raise
    (output / "result.json").write_text(json.dumps(result, indent=1) + "\n")
    frames = [json.loads(line) for line in (output / "frames.jsonl").read_text().splitlines()]
    return result, frames, round(time.monotonic() - started, 1)


def equality(base_run, run):
    frames = bench_tool.frame_compare(base_run, run)
    state = bench_tool.compare(base_run, run)
    return {"pixel_identical": frames["pixel_identical"],
            "presented_page_mismatches": frames["presented_page_mismatches"],
            "first_page_mismatch": frames["first_page_mismatch"],
            "state_identical": state["identical"], "mismatched_objects": state["mismatched_objects"],
            "first_state_mismatch": state["first_mismatch"], "problems": frames["problems"] + state["problems"],
            "sram_equal": "exported SRAM differs" not in state["problems"]}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--runner", help=f"profiling runner (default: ${RUNNER_ENV}, build/{RUNNER_NAME}, "
                                         f"then {PLAYTEST_HOME}/{RUNNER_NAME})")
    parser.add_argument("--require-runner", action="store_true", help="fail instead of skipping without a runner")
    parser.add_argument("--cartridge", choices=win.CARTRIDGES + ("all",), default="foundry")
    parser.add_argument("--bench", action="append", help="run only this benchmark (repeatable)")
    parser.add_argument("--quick", action="store_true", help=f"run only {', '.join(QUICK)}")
    parser.add_argument("--build", type=Path, help="use the ROMs and ELFs in this folder; do not build")
    parser.add_argument("--no-build", action="store_true", help="use build/ as it is; do not run make")
    parser.add_argument("--jobs", type=int, default=2, help="make -j for the cartridge build (default 2)")
    parser.add_argument("--budgets", type=Path, default=BUDGETS)
    parser.add_argument("--update-budgets", action="store_true",
                        help="rewrite the budget file from this run and print the diff (pacing still gates)")
    parser.add_argument("--compare", type=Path, metavar="BASE",
                        help="also require equal state, SRAM and pages: BASE is an earlier gate output "
                             "folder, or a build folder to run first")
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args(argv)

    names = [b["name"] for b in json.loads(SPEC.read_text())]
    if args.bench:
        unknown = sorted(set(args.bench) - set(names))
        if unknown:
            parser.error(f"unknown benchmark {unknown}; choose from {names}")
        names = [n for n in names if n in args.bench]
    elif args.quick:
        names = [n for n in names if n in QUICK]
    cartridges = win.CARTRIDGES if args.cartridge == "all" else (args.cartridge,)

    try:
        runner, how = find_runner(args.runner, os.environ, ROOT, PLAYTEST_HOME)
    except RunnerError as error:
        print(f"frontier pace: ERROR: {error}", file=sys.stderr)
        return 2
    if runner is None:
        message = ("frontier pace: no headless profiling runner; looked at " + ", ".join(how) +
                   f". Build one with `make frontier-pace-runner` or set ${RUNNER_ENV}.")
        if args.require_runner:
            print(message.replace("frontier pace:", "frontier pace: ERROR:"), file=sys.stderr)
            return 2
        print(message + " SKIP (exit 0).")
        return 0

    build = args.build.resolve() if args.build else ROOT / "build"
    if not args.build and not args.no_build:
        print(f"frontier pace: make -j{args.jobs} frontier-factions", flush=True)
        made = subprocess.run(["make", f"-j{args.jobs}", "frontier-factions"], cwd=ROOT,
                              stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
        if made.returncode:
            print(made.stderr[-4000:], file=sys.stderr)
            print("frontier pace: ERROR: make frontier-factions failed", file=sys.stderr)
            return 2
    for cartridge in cartridges:
        for path in (build / f"Frontier-{cartridge.title()}-GBA.gba", build / f"frontier-{cartridge}.elf"):
            if not path.is_file():
                print(f"frontier pace: ERROR: missing {path}", file=sys.stderr)
                return 2
    try:
        probe_runner(runner.resolve(), build / f"Frontier-{cartridges[0].title()}-GBA.gba")
    except RunnerError as error:
        if how in ("--runner", f"${RUNNER_ENV}") or args.require_runner:
            print(f"frontier pace: ERROR: {error}", file=sys.stderr)
            return 2
        print(f"frontier pace: {error}. SKIP (exit 0); --require-runner makes this a failure.")
        return 0

    budgets = json.loads(args.budgets.read_text()) if args.budgets.exists() else {}
    output = args.output.resolve()
    prepare_output(output)
    compare_base = args.compare.resolve() if args.compare else None
    base_runs = None
    if compare_base and (compare_base / MARKER).exists():
        base_runs = compare_base
    elif compare_base:
        for cartridge in cartridges:
            if not (compare_base / f"Frontier-{cartridge.title()}-GBA.gba").is_file():
                print(f"frontier pace: ERROR: --compare {compare_base} is neither a gate output nor a "
                      f"build folder with the {cartridge} cartridge", file=sys.stderr)
                return 2

    print(f"frontier pace: runner {runner} ({how}); build {build}; output {output}")
    print("frontier pace: emulated mGBA cycles, not a physical GBA")
    started = time.monotonic()
    runs, failures, records = [], [], []
    try:
        for cartridge in cartridges:
            memory = bench_tool.memory(build / f"frontier-{cartridge}.elf")
            if not args.update_budgets:
                failures += check_memory(cartridge, memory, budgets.get("memory", {}).get(cartridge))
            for name in names:
                key = f"{cartridge}-{name}"
                result, frames, seconds = run_one(runner, build, name, cartridge, output / key)
                summary = summarize_frames(frames)
                cycle_budget = budgets.get("cycles", {}).get(name)
                found = check_run(name, cartridge, frames, summary, cycle_budget)
                if args.update_budgets:
                    found = [f for f in found if f["check"] in ("late_presentation", "over_deadline",
                                                                 "no_play_updates")]
                record = {"benchmark": name, "cartridge": cartridge, "run": key, "seconds": seconds,
                          "summary": summary, "memory": memory,
                          "rom_sha256": result["sha256"]["rom"], "failures": found}
                if compare_base:
                    if base_runs:
                        base_run = base_runs / key
                        if not (base_run / "frames.jsonl").exists():
                            raise SystemExit(f"ERROR: {base_run} has no frame run for {key}")
                    else:
                        base_run = output / "base" / key
                        print(f"  base run of {key} from {compare_base}", flush=True)
                        run_one(runner, compare_base, name, cartridge, base_run)
                    eq = equality(base_run, output / key)
                    record["compare"] = eq
                    if not (eq["pixel_identical"] and eq["state_identical"]):
                        update = None
                        if eq["first_state_mismatch"]:
                            update = eq["first_state_mismatch"][0]
                        elif eq["first_page_mismatch"]:
                            update = eq["first_page_mismatch"][0]
                        f = {"benchmark": name, "cartridge": cartridge, "check": "not_equal_to_base",
                             "detail": f"pages equal {eq['pixel_identical']}, state equal {eq['state_identical']}, "
                                       f"SRAM equal {eq['sram_equal']}, first differing update {update}, "
                                       f"objects {sorted(eq['mismatched_objects'])[:8]}"}
                        found.append(f)
                failures += found
                runs.append((name, cartridge, summary, memory, result["sha256"]["rom"]))
                records.append(record)
                print(table(name, cartridge, summary, cycle_budget) + f"\n({seconds:.0f} s)", flush=True)
                for f in found:
                    print("  " + failure_line(f), flush=True)
    except RunnerError as error:
        print(f"frontier pace: ERROR: {error}", file=sys.stderr)
        return 2
    finally:
        (output / "pace-running").unlink(missing_ok=True)

    elapsed = round(time.monotonic() - started, 1)
    commit = git_commit()
    doc = {"passed": not failures, "commit": commit, "build": str(build), "runner": str(runner),
           "runner_found_by": how, "budgets_file": str(args.budgets), "budgets_commit": budgets.get("source_commit"),
           "benchmarks": names, "cartridges": list(cartridges), "compare_base": str(compare_base) if compare_base else None,
           "seconds": elapsed, "deadline_cycles": DEADLINE, "measures": "mGBA 0.10.5 emulated cycles, not a physical GBA",
           "runs": records, "failures": failures}
    (output / MARKER).write_text(json.dumps(doc, indent=1) + "\n")

    if args.update_budgets:
        emulator = "mGBA 0.10.5 headless profiling runner (tools/sc64_headless_replay.c, -DSC64_HEADLESS_PROFILE)"
        # Memory needs no emulator: record every built cartridge, not only those that ran.
        for cartridge in win.CARTRIDGES:
            elf, rom = build / f"frontier-{cartridge}.elf", build / f"Frontier-{cartridge.title()}-GBA.gba"
            if cartridge not in cartridges and elf.is_file() and rom.is_file():
                runs.append((None, cartridge, None, bench_tool.memory(elf), hashlib.sha256(rom.read_bytes()).hexdigest()))
        new = dump_budgets(updated_budgets(budgets, runs, commit, emulator))
        old = args.budgets.read_text() if args.budgets.exists() else ""
        diff = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
                                            str(args.budgets), str(args.budgets)))
        args.budgets.write_text(new)
        print(diff or f"frontier pace: {args.budgets} unchanged")

    print(f"frontier pace: {len(records)} runs in {elapsed:.0f} s; result {output / MARKER}")
    if failures:
        print(f"frontier pace: FAIL ({len(failures)} failures)")
        for f in failures[:20]:
            print("  " + failure_line(f))
        return 1
    print("frontier pace: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
