#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Self-running Frontier window probes for handheld pacing measurements.

Each probe ROM plays one window of tests/frontier_dense_benchmarks.json on the
original-art Foundry cartridge code, with no imported data, and then shows its
pacing on screen. A cold probe plays the match from power-on. A warm probe
loads a save made through the ordinary pause menu shortly before the window;
the save is embedded in the ROM and loaded from EWRAM, so only the ROM is
needed on a flashcart.

  data   write the C inputs of one probe (used by mk/frontier-probes/Makefile)
  save   make a window's warm save headlessly on the normal Foundry cartridge
  run    run one probe ROM headlessly to its result screen and read the result
  pack   build the probe set for this tree and, optionally, a second tree or
         commit, check them in mGBA against frontier_dense_bench.py, and write
         one folder with the ROMs, a manifest and result-screen pictures

The headless commands need a runner built from tools/sc64_headless_replay.c
(with -DSC64_HEADLESS_PROFILE for the benchmark cross-check).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time

import frontier_win_replay as win

ROOT = win.ROOT
SPEC = ROOT / "tests/frontier_window_probes.json"
BENCH = ROOT / "tests/frontier_dense_benchmarks.json"
DOC = ROOT / "docs/FRONTIER-HANDHELD-PACING.md"
KEY_A, KEY_B, KEY_SELECT, KEY_START = 1, 2, 4, 8
KEY_UP, KEY_DOWN = 64, 128
MENU_TAP_LIMIT = 3
CLOCK_HZ = 16777216
VBLANK_CYCLES = 280896
DEADLINE_LINES = 456
FONT = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:/-+.,!?=[]()%><*_' ")
RESULT_FIELDS = ("ready", "samples", "intervals", "vblanks", "at2", "at3", "at4", "longest",
                 "slack_min", "position_sum", "fault", "first_tick", "last_tick")
SIGNED_FIELDS = {"slack_min", "first_tick", "last_tick"}
FAULTS = {1: "first tick differs from the tape", 2: "last tick differs from the tape",
          4: "an update was shown after fewer than two VBlanks", 8: "update count differs"}
# State saved by the pause menu (starcraft/sc64_game_save.h) plus the AI and
# the RNG: equal values mean the world played out identically.
WORLD_SYMBOLS = ("frame", "u", "b", "m", "tracers", "explored", "minerals", "gas", "supply_used",
                 "supply_cap", "cx", "cy", "seed", "skirmish_ai", "enemy_timer", "wave",
                 "weapons_level", "armor_level", "weapons_research", "armor_research")
# Files a probe build needs beyond the game sources; copied into a second tree.
OVERLAY = ("common/frontier_window_probe.c", "common/frontier_pacing_probe.h",
           "mk/frontier-probes/Makefile", "tools/frontier_window_probe.py",
           "tests/frontier_window_probes.json", "tests/frontier_dense_benchmarks.json")


# ---- Inputs (no emulator) -------------------------------------------------

def load_spec(spec=SPEC, bench=BENCH, root=ROOT):
    probes = json.loads(Path(spec).read_text())
    benches = {b["name"]: b for b in json.loads(Path(bench).read_text())}
    out = {}
    for name, entry in probes["windows"].items():
        if name not in benches:
            raise ValueError(f"{name} is not a benchmark in {bench}")
        b = benches[name]
        tape = json.loads((Path(root) / b["tape"]).read_text())
        if b.get("cartridge", "foundry") != "foundry":
            raise ValueError(f"{name}: probes use the Foundry cartridge code")
        out[name] = {**entry, "name": name, "bench": b, "tape": tape, "tape_path": b["tape"]}
    return probes, out


def held_at(edges, index):
    return next((keys for tick, keys in reversed(edges) if tick <= index), 0)


def window_range(window):
    """0-based inputs [first, end): the updates frontier_dense_bench.py observes."""
    bench = window["bench"]
    if not win.SETUP_UPDATE < bench["from_update"] < bench["end"] <= window["tape"]["end"]:
        raise ValueError(f"{window['name']}: window must lie after setup and within the tape")
    return bench["from_update"] - 1, bench["end"]


def save_point_ok(edges, c):
    """The save is made after c updates with no button held, and the tape's
    keys at update c must not need B (the title Continue holds B before it)."""
    return held_at(edges, c - 1) == 0 and not held_at(edges, c) & KEY_B and \
        all(tick != c - 1 for tick, _ in edges)


def choose_save_update(edges, first, lead):
    for c in range(first - lead, win.SETUP_UPDATE, -1):
        if save_point_ok(edges, c):
            return c
    raise ValueError("no idle input for a warm save before the window")


def edges_to_held(edges, start, stop):
    return [held_at(edges, i) for i in range(start, stop)]


def held_to_edges(held, start, before):
    out, previous = [], before
    for i, keys in enumerate(held):
        if keys != previous:
            out.append((start + i, keys))
            previous = keys
    return out


def correct_menu_row(edges, c, end, menu_last):
    """Continue does not restore the command menu's last row (menu_last), and
    B opens the menu on that row. Rewrite the Up/Down taps of the first menu
    visit after the save so A chooses the same row as the cold run. After that
    choice menu_last agrees again. The rest of the tape is unchanged."""
    if not menu_last:
        return edges
    held = edges_to_held(edges, 0, end)
    opened = next((t for t in range(c, end) if held[t] & KEY_B and not held[t - 1] & KEY_B), None)
    if opened is None:
        return edges
    chosen = next((t for t in range(opened + 1, end) if held[t] & KEY_A and not held[t - 1] & KEY_A), None)
    if chosen is None or any(held[t] & KEY_B and not held[t - 1] & KEY_B for t in range(opened + 1, chosen)):
        raise ValueError("the first menu visit after the save does not end with A")
    net, slots, run = 0, [], 0
    for t in range(opened + 1, chosen):
        keys = held[t]
        if keys & ~(KEY_UP | KEY_DOWN | KEY_B):
            raise ValueError("other buttons are held during the first menu visit")
        for bit, step in ((KEY_DOWN, 1), (KEY_UP, -1)):
            if keys & bit and not held[t - 1] & bit:
                net += step
                slots.append(t)
        run = run + 1 if keys & (KEY_UP | KEY_DOWN) else 0
        if run > MENU_TAP_LIMIT:
            raise ValueError("a held direction would repeat in the menu")
    want = menu_last + net
    bit = KEY_DOWN if want >= 0 else KEY_UP
    stripped = [k & ~(KEY_UP | KEY_DOWN) for k in held]
    free = [t for t in range(opened + 1, chosen) if not stripped[t] and t not in slots]
    taps = []
    for t in slots + free:
        if len(taps) == abs(want):
            break
        if all(abs(t - u) >= 2 for u in taps):
            taps.append(t)
    if len(taps) != abs(want):
        raise ValueError("not enough idle inputs to correct the menu row")
    for t in taps:
        stripped[t] |= bit
    window = held_to_edges(stripped[opened:chosen], opened, held[opened - 1])
    return [e for e in edges if e[0] < opened] + window + [e for e in edges if e[0] >= chosen]


def probe_events(window, save_update=None, menu_last=0):
    edges, setup, _ = win.case_inputs(window["tape"], "foundry")
    if setup != win.SETUP_UPDATE:
        raise ValueError("the Foundry cartridge replays the tape without title taps")
    first, end = window_range(window)
    if save_update is None:
        return [(t, k) for t, k in edges if t < end], first, end
    c = save_update
    if not win.SETUP_UPDATE < c < first or not save_point_ok(edges, c):
        raise ValueError(f"{window['name']}: save update {c} is not an idle input before the window")
    edges = correct_menu_row(edges, c, end, menu_last)
    # Input 0 continues from the title with B; input j then plays tape input c - 1 + j.
    events = [(0, KEY_B), (1, held_at(edges, c))]
    events.extend((1 + t - c, k) for t, k in edges if c < t < end)
    return events, first - c + 1, end - c + 1


def tag_text(tag):
    tag = tag.upper()
    if not 0 < len(tag) <= 12 or set(tag) - FONT:
        raise ValueError("build tag must be 1-12 characters the result font can draw")
    return tag


def generate(window, tag, resume=None, pinned=True):
    save_update = None
    if resume is not None:
        warm = window.get("warm")
        if not warm:
            raise ValueError(f"{window['name']} has no warm start; build its cold probe")
        if len(resume) != 32768:
            raise ValueError("the resume save must be a 32768-byte SRAM image")
        if pinned and hashlib.sha256(resume).hexdigest() != warm["save_sha256"]:
            raise ValueError("the resume save differs from the checked save in tests/frontier_window_probes.json")
        save_update = warm["save_update"]
    events, first, end = probe_events(window, save_update, (window.get("warm") or {}).get("menu_last", 0))
    if (not events or not 0 < first < end <= 65535 or
            any(not 0 <= t < end or not 0 <= k < 1024 for t, k in events) or
            any(a[0] >= b[0] for a, b in zip(events, events[1:]))):
        raise ValueError("the probe requires a bounded, strictly ordered controller tape")
    name = window["name"].upper()
    lines = [
        '#include "gba.h"',
        f"const u32 frontier_pacing_end = {end};",
        f"const u32 frontier_pacing_first = {first};",
        f"const u32 frontier_pacing_event_count = {len(events)};",
        f"const int frontier_pacing_first_tick = {window['first_game_tick']};",
        f"const int frontier_pacing_last_tick = {window['last_game_tick']};",
        f"const u8 frontier_pacing_resume = {int(resume is not None)};",
        f'const char frontier_probe_window[] = "{name}";',
        f'const char frontier_probe_tag[] = "{tag_text(tag)}";',
        "const u16 frontier_pacing_events[][2] = {",
        *(f"    {{{t}, {k}}}," for t, k in events),
        "};",
    ]
    if resume is None:
        lines.append("u8 frontier_pacing_save[32768];")
    else:
        lines.append("u8 frontier_pacing_save[32768] = {")
        lines.extend("    " + ", ".join(f"0x{v:02x}" for v in resume[i:i + 16]) + ","
                     for i in range(0, len(resume), 16))
        lines.append("};")
    return "\n".join(lines) + "\n"


def decode_result(words):
    out = {}
    for name, word in zip(RESULT_FIELDS, words):
        out[name] = word - (1 << 32) if name in SIGNED_FIELDS and word >= 1 << 31 else word
    n = out["intervals"]
    out["updates_per_second"] = (round(n * CLOCK_HZ * 100 / (out["vblanks"] * VBLANK_CYCLES)) / 100
                                 if out["vblanks"] else None)
    out["slack_mean"] = (round(DEADLINE_LINES - out["position_sum"] / n, 2) if n else None)
    out["faults"] = [text for bit, text in FAULTS.items() if out["fault"] & bit]
    return out


def bench_expectation(bench_result):
    """The numbers a probe must show, from a frontier_dense_bench.py frame run."""
    frame, summary = bench_result["frame"], bench_result["summary"]
    hist = {int(k): v for k, v in frame["vblanks_per_presented_update"].items()}
    return {"updates": summary["updates"], "intervals": sum(hist.values()),
            "vblanks": sum(k * v for k, v in hist.items()),
            "at2": hist.get(2, 0), "at3": hist.get(3, 0), "at4": sum(v for k, v in hist.items() if k >= 4),
            "longest": max(hist), "histogram": hist,
            "first_tick": summary["game_frames"][0], "last_tick": summary["game_frames"][1]}


# ---- Emulator (headless runner) -------------------------------------------

class Session:
    def __init__(self, runner, rom, elf, out, **kwargs):
        self.sym, self.sizes = win.symbols(elf), win.symbol_sizes(elf)
        out.mkdir(parents=True, exist_ok=True)
        log = out / "headless.log"
        if not log.exists():
            log.symlink_to(os.devnull)  # mGBA logs every DMA
        self.proc, self.replay, self.log = win.physical.start(runner, rom, out, self.sym, self.sizes, **kwargs)

    def word(self, name):
        return win.read_value(self.replay, self.sym, self.sizes, name, 4)

    def world(self):
        """A short hash of each saved world object; equal dicts mean equal worlds."""
        return {name: hashlib.sha256(self.replay.read(self.sym[name], self.sizes[name])).hexdigest()[:12]
                for name in WORLD_SYMBOLS if name in self.sym and self.sizes.get(name)}

    def close(self):
        self.proc.terminate()
        try:
            self.proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()
        self.log.close()


QUIET = ("menu_open", "mode", "help", "box_state")


DEATH_VFX_ROW, DEATH_VFX_STYLE = 20, 16


def death_effects(s):
    """Death effects still drawn; the save does not keep them, so a warm start
    draws different frames until they expire."""
    raw = s.replay.read(s.sym["death_vfx"], s.sizes["death_vfx"])
    return sum(raw[i + DEATH_VFX_STYLE] != 0 for i in range(0, len(raw), DEATH_VFX_ROW))


def quiet_save_points(runner, build, window, work, span=900):
    """Idle inputs before the window where no menu, command mode, help or
    text box is open, with the command menu's last row at each."""
    warm = window.get("warm") or {}
    edges, _, _ = win.case_inputs(window["tape"], "foundry")
    last = window_range(window)[0] - warm.get("lead", 90)
    candidates = [c for c in range(last - span, last + 1) if save_point_ok(edges, c)]
    s = Session(runner, build / "Frontier-Foundry-GBA.gba", build / "frontier-foundry.elf", work)
    found = []
    try:
        for c in candidates:
            s.replay.play_to(c, edges)
            if s.word("screen") == win.SCREEN_PLAY and not any(s.word(n) for n in QUIET):
                found.append((c, s.replay.read(s.sym["menu_last"], 1)[0], death_effects(s)))
    finally:
        s.close()
    if not found:
        raise RuntimeError(f"{window['name']}: no quiet input for a warm save")
    return found


def make_save(runner, build, window, output, work, save_update=None):
    """Play the tape on the normal Foundry cartridge to a quiet input before
    the window, then save through the ordinary pause menu: Start, then B."""
    edges, _, _ = win.case_inputs(window["tape"], "foundry")
    c = save_update
    if c is None:
        points = quiet_save_points(runner, build, window, work / "scan")
        c = ([p for p in points if not p[2]] or points)[-1][0]
    s = Session(runner, build / "Frontier-Foundry-GBA.gba", build / "frontier-foundry.elf", work / "save",
                save_output=output)
    try:
        s.replay.play_to(c, edges)
        if s.word("screen") != win.SCREEN_PLAY or any(s.word(n) for n in QUIET):
            raise RuntimeError("the save point is not a quiet moment of play")
        tick = s.word("frame")
        menu_last = s.replay.read(s.sym["menu_last"], 1)[0]
        menu = [(c, KEY_START), (c + 1, 0), (c + 2, KEY_B), (c + 3, 0)]
        s.replay.play_to(c + 4, [(t, k) for t, k in edges if t < c] + menu)
        if s.word("screen") != win.SCREEN_PAUSE or s.word("frame") != tick:
            raise RuntimeError("the pause menu did not hold the world for the save")
        s.replay.export_sram()
    finally:
        s.close()
    return {"save_update": c, "menu_last": menu_last, "game_tick": tick,
            "sha256": hashlib.sha256(output.read_bytes()).hexdigest()}


def run_probe(runner, rom, elf, out, picture=None):
    """Run a probe to its result screen; per-update world samples and the result."""
    ppm = out / "result.ppm"
    s = Session(runner, rom, elf, out, frame_output=ppm if picture else None)
    try:
        try:
            profile_runner = s.replay.cmd("PH").startswith("HASH")
        except RuntimeError:
            profile_runner = False
        first, end = s.word("frontier_pacing_first"), s.word("frontier_pacing_end")
        s.replay.play_to(first, [])
        samples, epochs = [], []
        for update in range(first, end):
            s.replay.play_to(update + 1, [])
            epochs.append(s.word("last_flip_epoch"))
            sample = {"tick": s.word("frame"), "world": s.world()}
            if profile_runner:
                # Hash of the presented Mode 4 page and palette (profiling runner only).
                sample["page"] = s.replay.cmd("PH").split()[2]
            samples.append(sample)
        s.replay.play_to(end + 4, [])
        address, size = s.sym["frontier_probe_result"], s.sizes["frontier_probe_result"]
        raw = s.replay.read(address, size)
        result = decode_result([int.from_bytes(raw[i:i + 4], "little") for i in range(0, size, 4)])
        result["seconds_to_result"] = round(s.replay.clock() / CLOCK_HZ, 1)
        hist = {}
        for a, b in zip(epochs, epochs[1:]):
            hist[(b - a) & 0xffffffff] = hist.get((b - a) & 0xffffffff, 0) + 1
        result["histogram"] = dict(sorted(hist.items()))
        if picture:
            s.replay.export_frame()
    finally:
        s.close()
    if not result["ready"]:
        raise RuntimeError(f"{rom.name} did not reach its result screen")
    if picture:
        data = ppm.read_bytes()
        win_pixels = data[data.index(b"255\n") + 4:]
        from emulator_smoke import png
        png(picture, win_pixels)
        ppm.unlink()
    return result, samples


# ---- Pack -----------------------------------------------------------------

def git(*args, cwd=ROOT):
    return subprocess.run(["git", *args], cwd=cwd, check=True, capture_output=True, text=True).stdout.strip()


def export_tree(ref, dest):
    dest.mkdir(parents=True)
    archive = dest.parent / "tree.tar"
    with archive.open("wb") as f:
        subprocess.run(["git", "archive", ref], cwd=ROOT, check=True, stdout=f)
    with tarfile.open(archive) as t:
        t.extractall(dest, filter="data")
    archive.unlink()


def overlay(src, windows):
    """Copy the probe-only files (and any tape they need) into a second tree."""
    files = list(OVERLAY) + sorted({w["tape_path"] for w in windows.values()})
    copied = {}
    for rel in files:
        a, b = ROOT / rel, src / rel
        if b.exists() and b.read_bytes() == a.read_bytes():
            continue
        b.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(a, b)
        copied[rel] = hashlib.sha256(a.read_bytes()).hexdigest()
    return copied


def make(src, *targets, variables=(), jobs=2):
    extra = []
    if "include mk/frontier-probes/Makefile" not in (src / "mk/frontier/Makefile").read_text():
        extra = ["-f", "Makefile", "-f", "mk/frontier-probes/Makefile"]
    subprocess.run(["make", "-C", str(src), *extra, f"-j{jobs}", *targets, *variables],
                   check=True, stdout=subprocess.DEVNULL)


def build_set(src, kind, sha, windows, runner, work, out):
    """Build cold (and warm) probes of one tree; return manifest rows."""
    tag = f"{sha} {kind}"
    make(src, "build/Frontier-Foundry-GBA.gba")
    rows = []
    for name, window in windows.items():
        modes = [("cold", None)]
        if window.get("warm") and runner:
            sav = work / f"{kind.lower()}-{name}.sav"
            if not sav.exists():
                made = make_save(runner, src / "build", window, sav, work / f"{kind.lower()}-{name}-save",
                                 window["warm"]["save_update"])
                if made["sha256"] != window["warm"]["save_sha256"] or \
                        made["menu_last"] != window["warm"]["menu_last"]:
                    raise RuntimeError(f"{kind} {name}: the pause-menu save differs from the checked save "
                                       f"({made['sha256']})")
            modes.append(("warm", sav))
        for mode, sav in modes:
            variables = [f"FRONTIER_PROBE_WINDOW={name}", f"FRONTIER_PROBE_TAG={tag}"]
            if sav:
                variables.append(f"FRONTIER_PROBE_SAVE={sav}")
            make(src, "frontier-window-probe", variables=variables)
            built = src / f"build/probes/Frontier-Probe-{name}-{mode}.gba"
            elf = src / f"build/probes/frontier-probe-{name}-{mode}.elf"
            rom_name = f"{sha}-{kind}-{name}-{mode}.gba"
            shutil.copyfile(built, out / rom_name)
            shutil.copyfile(elf, work / rom_name.replace(".gba", ".elf"))
            rows.append({"file": rom_name, "window": name, "mode": mode, "build": tag,
                         "sha256": hashlib.sha256(built.read_bytes()).hexdigest(),
                         "load": window["bench"]["load"]})
    return rows


def pack(args):
    probes, windows = load_spec()
    every = windows  # the second tree's generator reads every listed tape
    if args.windows:
        windows = {k: windows[k] for k in args.windows}
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="frontier-probe-pack-", dir=args.work)) if args.work else \
        Path(tempfile.mkdtemp(prefix="frontier-probe-pack-"))
    runner = args.runner.resolve() if args.runner else None
    dirty = bool(git("status", "--porcelain", "--untracked-files=no"))
    sha = git("rev-parse", "--short=7", "HEAD") + ("+" if dirty else "")
    trees = [(ROOT, args.kind, sha, {})]
    if args.compare_ref or args.compare_tree:
        src = work / "compare-src"
        if args.compare_ref:
            export_tree(args.compare_ref, src)
            other = git("rev-parse", "--short=7", args.compare_ref)
        else:
            files = git("ls-files", cwd=args.compare_tree).splitlines()
            for rel in files:
                if (args.compare_tree / rel).is_file():
                    (src / rel).parent.mkdir(parents=True, exist_ok=True)
                    shutil.copyfile(args.compare_tree / rel, src / rel)
            other = git("rev-parse", "--short=7", "HEAD", cwd=args.compare_tree)
        trees.append((src, args.compare_kind, other, overlay(src, every)))
    rows = []
    for src, kind, tree_sha, copied in trees:
        started = time.time()
        built = build_set(src, kind, tree_sha, windows, runner, work, out)
        for row in built:
            row["source"] = str(src) if src != ROOT else "this tree"
            row["overlay"] = copied
        rows += built
        print(f"built {len(built)} {kind} probes in {time.time() - started:.0f} s", file=sys.stderr)
    if runner and not args.no_verify:
        verify(rows, trees, windows, runner, work, out, bench=not args.no_bench)
    manifest = {"generated_by": "tools/frontier_window_probe.py pack",
                "note": "Original-art Frontier ROMs built from this repository; no imported game data.",
                "emulator": "mGBA 0.10.5 headless runner (tools/sc64_headless_replay.c)" if runner else None,
                "builds": [{"tag": f"{t[2]} {t[1]}", "source": "this tree" if t[0] == ROOT else str(t[0]),
                            "overlay": t[3]} for t in trees],
                "roms": rows}
    (out / "manifest.json").write_text(json.dumps(manifest, indent=1) + "\n")
    (out / "MANIFEST.md").write_text(manifest_table(rows))
    shutil.copyfile(DOC, out / DOC.name)
    if not args.keep_work:
        shutil.rmtree(work)
    print((out / "MANIFEST.md").read_text())


def verify(rows, trees, windows, runner, work, out, bench=True):
    benches = {}
    for src, kind, tree_sha, _ in trees:
        for name in windows:
            if not bench:
                continue
            run_dir = work / f"bench-{kind.lower()}-{name}"
            subprocess.run([sys.executable, str(ROOT / "tools/frontier_dense_bench.py"), "frame", str(runner),
                            name, "--cartridge", "foundry", "--build", str(src / "build"),
                            "--output", str(run_dir), "--no-digest"], check=True, stdout=subprocess.DEVNULL)
            benches[(f"{tree_sha} {kind}", name)] = bench_expectation(
                json.loads((run_dir / "result.json").read_text()))
    worlds = {}
    for row in rows:
        stem = row["file"][:-4]
        started = time.time()
        result, samples = run_probe(runner, out / row["file"], work / f"{stem}.elf", work / f"run-{stem}",
                                    picture=out / f"{stem}.png")
        row["emulator_seconds_host"] = round(time.time() - started)
        row["expected"] = {k: result[k] for k in (
            "samples", "intervals", "vblanks", "updates_per_second", "at2", "at3", "at4", "longest",
            "slack_min", "slack_mean", "first_tick", "last_tick", "fault", "faults", "histogram",
            "seconds_to_result")}
        row["picture"] = f"{stem}.png"
        checks = []
        if result["fault"]:
            checks.append(f"probe fault {result['fault']}")
        hist = result["histogram"]
        if (hist.get(2, 0), hist.get(3, 0), sum(v for k, v in hist.items() if k >= 4),
                sum(hist.values()), sum(k * v for k, v in hist.items())) != \
                (result["at2"], result["at3"], result["at4"], result["intervals"], result["vblanks"]):
            checks.append("on-screen counts differ from the flip epochs read in memory")
        ref = benches.get((row["build"], row["window"]))
        if ref is not None:
            row["bench"] = ref
            timing = [f"{key} {result[key]} != {ref[key]}" for key in
                      ("intervals", "vblanks", "at2", "at3", "at4", "longest") if result[key] != ref[key]]
            for key in ("first_tick", "last_tick"):
                if result[key] != ref[key]:
                    checks.append(f"{key} {result[key]} != benchmark {ref[key]}")
            if result["samples"] != ref["updates"]:
                checks.append(f"updates {result['samples']} != benchmark {ref['updates']}")
            if timing and row["mode"] == "warm":
                # The save does not keep death effects already on the field.
                row["notes"] = ["warm timing differs from the cold benchmark: " + ", ".join(timing)]
            else:
                checks += [f"{t} (benchmark)" for t in timing]
        worlds[(row["build"], row["window"], row["mode"])] = samples
        row["checks"] = checks or ["ok"]
    for row in rows:
        if row["mode"] == "warm":
            cold = worlds[(row["build"], row["window"], "cold")]
            warm = worlds[(row["build"], row["window"], "warm")]
            same = sum(a["tick"] == b["tick"] and a["world"] == b["world"] for a, b in zip(cold, warm))
            pages = sum(a.get("page") == b.get("page") for a, b in zip(cold, warm)) \
                if cold and "page" in cold[0] else None
            row["warm_vs_cold"] = {"samples": len(warm), "identical_world_samples": same,
                                   "identical_pages": pages, "identical": same == len(cold) == len(warm)}
            if not row["warm_vs_cold"]["identical"]:
                row["checks"] = [c for c in row["checks"] if c != "ok"] + [
                    f"world samples differ from cold: {same}/{len(cold)} equal"]
    builds = sorted({r["build"] for r in rows})
    for name in windows:
        a = [worlds.get((b, name, "cold")) for b in builds]
        if len(a) == 2 and a[0] is not None and a[1] is not None and \
                [(x["tick"], x["world"]) for x in a[0]] != [(x["tick"], x["world"]) for x in a[1]]:
            for r in rows:
                if r["window"] == name:
                    r["checks"].append("cold world samples differ between builds")


def manifest_table(rows):
    lines = ["# Frontier window probes", "",
             "Original-art Frontier ROMs built from this repository; no imported game data.",
             "Expected values are mGBA 0.10.5 results of these exact files.", "",
             "| File | Window | Start | Build | Updates | VBlanks | Per second | At 2 / 3 / 4+ | Longest "
             "| Slack min / mean | Ticks | Check | Minutes to result | SHA-256 |",
             "| --- | --- | --- | --- | ---: | ---: | ---: | --- | ---: | --- | --- | --- | ---: | --- |"]
    for r in rows:
        e = r.get("expected")
        wc = r.get("warm_vs_cold")
        if r.get("notes"):
            r = dict(r, checks=r["checks"] + r["notes"])
        if wc:
            r = dict(r, checks=r["checks"] + [f"world = cold {wc['identical_world_samples']}/{wc['samples']}"
                                              + (f", pages = cold {wc['identical_pages']}/{wc['samples']}"
                                                 if wc["identical_pages"] is not None else "")])
        if e:
            lines.append(
                f"| {r['file']} | {r['window']} | {r['mode']} | {r['build']} | {e['samples']} | {e['vblanks']} "
                f"| {e['updates_per_second']:.2f} | {e['at2']} / {e['at3']} / {e['at4']} | {e['longest']} "
                f"| {e['slack_min']} / {e['slack_mean']:.2f} | {e['first_tick']}-{e['last_tick']} "
                f"| {'PASS' if not e['fault'] else 'FAULT ' + str(e['fault'])}; {', '.join(r['checks'])} "
                f"| {e['seconds_to_result'] / 60:.1f} | `{r['sha256'][:16]}` |")
        else:
            lines.append(f"| {r['file']} | {r['window']} | {r['mode']} | {r['build']} | | | | | | | | "
                         f"not run in mGBA | | `{r['sha256'][:16]}` |")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    d = sub.add_parser("data", help="write the C inputs of one probe")
    d.add_argument("window")
    d.add_argument("output", type=Path)
    d.add_argument("--tag", required=True, help="build tag shown on the result screen")
    d.add_argument("--resume-save", type=Path, help="pause-menu save for a warm start")
    s = sub.add_parser("save", help="make a window's warm save headlessly")
    s.add_argument("runner", type=Path)
    s.add_argument("window")
    s.add_argument("output", type=Path, help="new .sav file")
    s.add_argument("--build", type=Path, default=ROOT / "build", help="folder with the Foundry ROM and ELF")
    s.add_argument("--save-update", type=int, help="save after this many inputs (default: the last quiet "
                   "input at least the window's lead before it)")
    t = sub.add_parser("table", help="rewrite a pack's MANIFEST.md from its manifest.json")
    t.add_argument("pack", type=Path)
    r = sub.add_parser("run", help="run one probe ROM headlessly to its result")
    r.add_argument("runner", type=Path)
    r.add_argument("rom", type=Path)
    r.add_argument("elf", type=Path)
    r.add_argument("--output", type=Path, required=True, help="new folder for the run")
    p = sub.add_parser("pack", help="build, check and collect a probe set")
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--runner", type=Path, help="headless runner; without it the ROMs are built but not checked "
                   "and warm probes are skipped")
    p.add_argument("--kind", default="OPT", help="tag for this tree (default OPT)")
    p.add_argument("--compare-ref", help="also build the probes from this commit (for example 7b7bdb0c)")
    p.add_argument("--compare-tree", type=Path, help="also build the probes from this source checkout")
    p.add_argument("--compare-kind", default="REL", help="tag for the second build (default REL)")
    p.add_argument("--windows", nargs="+", help="benchmark windows (default: all in the probe list)")
    p.add_argument("--no-verify", action="store_true", help="build only; do not run the ROMs in mGBA")
    p.add_argument("--no-bench", action="store_true", help="skip the frontier_dense_bench.py cross-check")
    p.add_argument("--work", type=Path, help="parent folder for scratch files (default: system temp)")
    p.add_argument("--keep-work", action="store_true")
    args = parser.parse_args()
    try:
        if args.command == "data":
            _, windows = load_spec()
            if args.window not in windows:
                raise ValueError(f"unknown window {args.window}; choose from {sorted(windows)}")
            resume = args.resume_save.read_bytes() if args.resume_save else None
            contents = generate(windows[args.window], args.tag, resume).encode()
            if not args.output.exists() or args.output.read_bytes() != contents:
                args.output.write_bytes(contents)
        elif args.command == "save":
            _, windows = load_spec()
            work = Path(tempfile.mkdtemp(prefix="frontier-probe-save-"))
            try:
                print(json.dumps(make_save(args.runner, args.build, windows[args.window], args.output, work,
                                           args.save_update)))
            finally:
                shutil.rmtree(work)
        elif args.command == "table":
            rows = json.loads((args.pack / "manifest.json").read_text())["roms"]
            (args.pack / "MANIFEST.md").write_text(manifest_table(rows))
        elif args.command == "run":
            args.output.mkdir(parents=True)
            result, samples = run_probe(args.runner, args.rom, args.elf, args.output,
                                        picture=args.output / "result.png")
            (args.output / "samples.json").write_text(json.dumps(samples) + "\n")
            print(json.dumps(result, indent=1))
        else:
            if args.compare_ref and args.compare_tree:
                raise ValueError("give --compare-ref or --compare-tree, not both")
            pack(args)
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.CalledProcessError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
