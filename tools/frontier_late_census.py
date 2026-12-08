#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Late-update census: every update of every in-tree Frontier tape.

``run`` replays whole controller tapes from the title screen with ordinary
buttons on the original Frontier cartridges. After every input update it
records the cartridge's own ``game_update`` cycle count
(``demo_update_cycles``), the whole main loop's count with audio and
drawing (``demo_last_cycles``), the VBlanks since the previous page flip
(``last_flip_epoch``), the game tick, the screen and the live units. With
``--digest-every N`` it also stores the state hash of
``frontier_dense_bench`` (every named RAM data object except timing
counters) every N updates and after the last one. At the end it exports
SRAM and checks the recorded result.

``report`` counts updates by VBlanks per tape and cartridge and lists the
most expensive updates. ``profile`` replays the tapes of the most
expensive updates once more with a runner built with
``-DSC64_HEADLESS_PROFILE`` and attributes the cycles of a short window
around each spike to ELF functions. ``compare`` checks two runs update by
update. The emulator is never written to.
"""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import time

import frontier_dense_bench as bench
import frontier_win_replay as win
from sc64_races_profile import dwarf_struct_layout

ROOT = win.ROOT
WIN_TAPES = ROOT / "tests/frontier_win_inputs.json"
BATTLE_TAPES = sorted((ROOT / "tests/frontier_battle_inputs").glob("*.json"))
FIELDS = ("update", "frame", "screen", "cycles", "vblanks", "live", "loop_cycles")


def tapes():
    """(kind, case) for every in-tree tape, win cases first."""
    out = [("win", case) for case in json.loads(WIN_TAPES.read_text())]
    out += [("battle", json.loads(path.read_text())) for path in BATTLE_TAPES]
    names = [case["name"] for _, case in out]
    if len(set(names)) != len(names):
        raise ValueError("tape names must be unique")
    return out


class UpdateCache:
    """Serves reads from the spans the digest fetched for the current update."""

    def __init__(self, replay):
        self.replay, self.spans = replay, []

    def clear(self):
        self.spans = []

    def read(self, address, length):
        for start, data in self.spans:
            if start <= address and address + length <= start + len(data):
                return data[address - start:address - start + length]
        data = pipelined_read(self.replay, address, length)
        self.spans.append((address, data))
        return data


def pipelined_read(replay, address, length, chunk=512):
    """The transport's read, with every chunk request sent before the replies are read."""
    proc = replay.proc
    starts = range(address, address + length, chunk)
    proc.stdin.write("".join(f"m{a:x},{min(chunk, address + length - a)}\n" for a in starts))
    proc.stdin.flush()
    parts = []
    for a in starts:
        line = proc.stdout.readline().rstrip("\n")
        if not line or line.startswith("ERR"):
            raise RuntimeError(f"headless backend rejected read at {a:x}: {line or 'closed pipe'}")
        parts.append(bytes.fromhex(line))
    data = b"".join(parts)
    if len(data) != length:
        raise RuntimeError("headless backend returned an incomplete memory read")
    return data


class Cartridge:
    def __init__(self, build, cartridge):
        self.name = cartridge
        self.rom = build / f"Frontier-{cartridge.title()}-GBA.gba"
        self.elf = build / f"frontier-{cartridge}.elf"
        self.sym, self.sizes = win.symbols(self.elf), win.symbol_sizes(self.elf)
        self.stride, layout = dwarf_struct_layout(self.elf, "Unit")
        self.alive, self.alive_width = layout["alive"], layout.widths["alive"]
        if self.sizes["u"] % self.stride:
            raise ValueError("unexpected Unit layout")
        self.unit_bytes = self.sizes["u"]
        for name in ("frame", "screen", "demo_update_cycles", "demo_last_cycles", "last_flip_epoch", "won", "lost"):
            if self.sizes.get(name) != 4:
                raise ValueError(f"missing or unexpected symbol {name}")


def u32(data):
    return int.from_bytes(data, "little")


def replay_tape(kind, case, cart, runner, output, *, digest, digest_every=1, profile=None):
    """Replay one tape end to end. Returns (summary, samples, digests)."""
    edges, setup_update, end = win.case_inputs(case, cart.name)
    expected = win.match_setup(case)
    output.mkdir(parents=True, exist_ok=False)
    (output / "headless.log").symlink_to(os.devnull)  # mGBA logs every DMA
    save = output / "sram-end.sav"
    proc, replay, log = win.physical.start(runner, cart.rom, output, cart.sym, cart.sizes, save_output=save)
    cache = UpdateCache(replay)
    objects = bench.ram_objects(cart.elf)
    take_digest = bench.Digest(cache, objects) if digest else None
    names = [key for key, _, _ in objects]
    if digest:
        (output / "objects.json").write_text(json.dumps(names) + "\n")
        per_object = (output / "objects.bin").open("wb")
    sym = cart.sym
    samples, digests = [], []
    previous_epoch = [None]

    def value(name):
        return u32(cache.read(sym[name], 4))

    def observe(update):
        cache.clear()
        if take_digest is not None and (update % digest_every == 0 or update == end):
            whole, parts = take_digest()
            digests.append(f"{update} {whole}")
            # Four bytes of each object's hash, in objects.json order.
            per_object.write(struct.pack("<I", update) + bytes.fromhex("".join(parts[n][:8] for n in names)))
        units = cache.read(sym["u"], cart.unit_bytes)
        a, w = cart.alive, cart.alive_width
        live = sum(any(units[i + a:i + a + w]) for i in range(0, cart.unit_bytes, cart.stride))
        epoch = value("last_flip_epoch")
        vblanks = 0 if previous_epoch[0] is None else (epoch - previous_epoch[0]) & 0xffffffff
        previous_epoch[0] = epoch
        sample = (update, value("frame"), value("screen"), value("demo_update_cycles"), vblanks, live,
                  value("demo_last_cycles"))
        samples.append(sample)
        if profile is not None:
            profile(replay, update)

    started = time.time()
    try:
        replay.play_to(win.TITLE_UPDATE, edges, on_update=observe)
        win.check_title(replay, sym, cart.sizes, case["name"], cart.name)
        replay.play_to(setup_update, edges, on_update=observe)
        setup = win.check_match_setup(replay, sym, cart.sizes, case["name"], expected)
        replay.play_to(end, edges, on_update=observe)
        result = {name: win.read_value(replay, sym, cart.sizes, name, 4)
                  for name in ("screen", "won", "lost", "frame")}
        replay.export_sram()
    finally:
        if digest:
            per_object.close()
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
        log.close()
    if kind == "win":
        wanted = {"screen": win.SCREEN_RESULT, "won": 1, "lost": 0, "frame": case["game_tick"]}
    else:
        wanted = {"screen": win.SCREEN_PLAY, "frame": case["game_tick"]}
    reached = all(result[k] == v for k, v in wanted.items())
    summary = {"tape": case["name"], "kind": kind, "cartridge": cart.name, "setup": setup,
               "input_shift": setup_update - win.SETUP_UPDATE, "updates": len(samples),
               "result": result, "expected": wanted, "reached_expected_result": reached,
               "sram_sha256": hashlib.sha256(save.read_bytes()).hexdigest(),
               "wall_seconds": round(time.time() - started, 1)}
    return summary, samples, digests


def histogram(samples):
    """VBlank intervals of updates that start or end on the battlefield.

    This includes the update that starts the match from the title and the
    one that ends it on the result screen (and saves)."""
    play = [s for p, s in zip(samples, samples[1:]) if win.SCREEN_PLAY in (p[2], s[2])]
    return Counter(s[4] for s in play), play


def run(args):
    args.output.mkdir(parents=True, exist_ok=True)
    selected = [(k, c) for k, c in tapes() if not args.tape or c["name"] in args.tape]
    if args.tape and len(selected) != len(set(args.tape)):
        raise ValueError("--tape names an unknown tape")
    for cartridge in args.cartridge:
        cart = Cartridge(args.build, cartridge)
        for kind, case in selected:
            folder = args.output / cartridge / case["name"]
            if (folder / "summary.json").exists():
                continue
            if folder.exists():
                raise ValueError(f"{folder} holds an unfinished run; remove it first")
            summary, samples, digests = replay_tape(kind, case, cart, args.runner, folder,
                                                    digest=args.digest_every > 0, digest_every=max(1, args.digest_every))
            summary["digest_every"] = args.digest_every
            counts, play = histogram(samples)
            summary["vblank_histogram"] = {str(k): v for k, v in sorted(counts.items())}
            summary["max_cycles"] = max((s[3] for s in play), default=0)
            with (folder / "samples.tsv").open("w") as f:
                f.write("\t".join(FIELDS) + "\n")
                for s in samples:
                    f.write("\t".join(map(str, s)) + "\n")
            if digests:
                (folder / "digests.txt").write_text("\n".join(digests) + "\n")
                summary["final_digest"] = digests[-1].split()[1]
            summary["sha256"] = {"rom": hashlib.sha256(cart.rom.read_bytes()).hexdigest(),
                                 "elf": hashlib.sha256(cart.elf.read_bytes()).hexdigest(),
                                 "runner": hashlib.sha256(args.runner.read_bytes()).hexdigest()}
            (folder / "home").exists() and subprocess.run(["rm", "-rf", str(folder / "home")], check=True)
            (folder / "summary.json").write_text(json.dumps(summary, indent=1) + "\n")
            print(f"{cartridge} {case['name']}: {summary['updates']} updates, "
                  f"vblanks {summary['vblank_histogram']}, max {summary['max_cycles']}, "
                  f"result {'ok' if summary['reached_expected_result'] else 'WRONG'}, "
                  f"{summary['wall_seconds']} s", flush=True)


def load_run(directory):
    for summary_path in sorted(directory.glob("*/*/summary.json")):
        summary = json.loads(summary_path.read_text())
        rows = summary_path.with_name("samples.tsv").read_text().splitlines()[1:]
        samples = [tuple(map(int, r.split("\t"))) for r in rows]
        yield summary, samples


def report(args):
    table, spikes, total = [], [], Counter()
    for summary, samples in load_run(args.run):
        counts, play = histogram(samples)
        total.update(counts)
        late3 = counts[3]
        late4 = sum(n for k, n in counts.items() if k >= 4)
        table.append({"cartridge": summary["cartridge"], "tape": summary["tape"],
                      "play_updates": len(play), "2": counts[2], "3": late3, "4+": late4,
                      "other": sum(n for k, n in counts.items() if k not in (2, 3) and k < 4),
                      "max_cycles": max((s[3] for s in play), default=0),
                      "max_loop_cycles": max((s[6] for s in play if len(s) > 6), default=None),
                      "result_ok": summary["reached_expected_result"]})
        shift = summary["input_shift"]
        for s in play:
            spikes.append({"cartridge": summary["cartridge"], "tape": summary["tape"],
                           "update": s[0] - shift, "tick": s[1], "cycles": s[3],
                           "vblanks": s[4], "live": s[5]})
    spikes.sort(key=lambda s: -s["cycles"])
    out = {"totals": {str(k): v for k, v in sorted(total.items())}, "tapes": table,
           "top": spikes[:args.top]}
    if args.json:
        args.json.write_text(json.dumps(out, indent=1) + "\n")
    print("| Cartridge | Tape | Play updates | 2 VBlanks | 3 | 4+ | Max update cycles | Max loop cycles | Result |")
    print("| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |")
    for row in table:
        print(f"| {row['cartridge']} | {row['tape']} | {row['play_updates']:,} | {row['2']:,} | "
              f"{row['3']} | {row['4+']} | {row['max_cycles']:,} | "
              f"{'-' if row['max_loop_cycles'] is None else format(row['max_loop_cycles'], ',')} | "
              f"{'ok' if row['result_ok'] else 'WRONG'} |")
    print(f"\nTotals by VBlanks: {out['totals']}\n")
    print("| # | Cartridge | Tape | Input update | Tick | Cycles | VBlanks | Live |")
    print("| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: |")
    for i, s in enumerate(out["top"], 1):
        print(f"| {i} | {s['cartridge']} | {s['tape']} | {s['update']:,} | {s['tick']:,} | "
              f"{s['cycles']:,} | {s['vblanks']} | {s['live']} |")


def profile(args):
    """Profile a window of updates around each of the most expensive updates."""
    spikes = json.loads(args.report.read_text())["top"][:args.top]
    if args.only:
        spikes = [s for s in spikes if s["update"] in args.only]
    by_tape = {}
    for s in spikes:
        by_tape.setdefault((s["cartridge"], s["tape"]), []).append(s)
    cases = {c["name"]: (k, c) for k, c in tapes()}
    args.output.mkdir(parents=True, exist_ok=False)
    results = []
    for (cartridge, tape), group in sorted(by_tape.items()):
        cart = Cartridge(args.build, cartridge)
        kind, case = cases[tape]
        shift = win.case_inputs(case, cartridge)[1] - win.SETUP_UPDATE
        # Profile [update - before, update]: the spike plus the updates leading to it.
        windows = sorted({(s["update"] + shift - args.before, s["update"] + shift) for s in group})
        state = {"open": None}
        found = {}

        def hook(replay, update):
            if state["open"] is not None and update == state["open"][1]:
                bench.profile_command(replay, "P0")
                dump = bench.profile_command(replay, "PD")
                if args.keep_pcs:
                    w = state["open"]
                    (args.output / f"pcs-{cartridge}-{tape}-{w[1] - shift}.txt").write_text("\n".join(dump) + "\n")
                found[state["open"]] = bench.attribute(dump, cart.elf)
                state["open"] = None
            for w in windows:
                if update == w[0] - 1 and w not in found:
                    bench.profile_command(replay, "P1")
                    state["open"] = w

        replay_tape(kind, case, cart, args.runner, args.output / f"{cartridge}-{tape}", digest=False, profile=hook)
        for s in group:
            w = (s["update"] + shift - args.before, s["update"] + shift)
            if w not in found:
                continue
            funcs, sp = found[w]
            total = sum(funcs.values())
            entry = {**s, "window": [w[0] - shift, w[1] - shift], "profile_total": total,
                     "functions": [[n, c, round(100 * c / total, 2)] for n, c in funcs.most_common(args.functions)]}
            if sp:
                entry["stack"] = {"system_bytes": bench.SYSTEM_STACK_TOP - sp[0],
                                  "irq_bytes": bench.IRQ_STACK_TOP - sp[1]}
            results.append(entry)
        subprocess.run(["rm", "-rf", str(args.output / f"{cartridge}-{tape}")], check=True)
    results.sort(key=lambda s: -s["cycles"])
    (args.output / "profiles.json").write_text(json.dumps(results, indent=1) + "\n")
    for s in results:
        stack = f" stack {s['stack']['system_bytes']}/{s['stack']['irq_bytes']} B" if "stack" in s else ""
        print(f"{s['cartridge']} {s['tape']} update {s['update']} tick {s['tick']} "
              f"cycles {s['cycles']:,} live {s['live']}{stack}")
        for name, cycles, share in s["functions"]:
            print(f"    {share:6.2f}% {cycles:>10,} {name}")


def object_digests(directory):
    names = json.loads((directory / "objects.json").read_text())
    size = 4 + 4 * len(names)
    data = (directory / "objects.bin").read_bytes()
    if len(data) % size:
        raise ValueError(f"{directory}: truncated objects.bin")
    return names, size, data


def compare_objects(a_dir, b_dir, scratch):
    """Per-object comparison over the objects both builds name."""
    na, sa, da = object_digests(a_dir)
    nb, sb, db = object_digests(b_dir)
    if len(da) // sa != len(db) // sb:
        return {"error": f"update counts differ: {len(da) // sa} != {len(db) // sb}"}
    common = sorted(set(na) & set(nb))
    ia = {n: 4 + 4 * i for i, n in enumerate(na)}
    ib = {n: 4 + 4 * i for i, n in enumerate(nb)}
    mismatched, first = Counter(), {}
    for r in range(len(da) // sa):
        ra, rb = da[r * sa:(r + 1) * sa], db[r * sb:(r + 1) * sb]
        if ra[:4] != rb[:4]:
            return {"error": f"update numbers differ at record {r}"}
        if ra[4:] == rb[4:] and na == nb:
            continue
        update = struct.unpack("<I", ra[:4])[0]
        for n in common:
            if ra[ia[n]:ia[n] + 4] != rb[ib[n]:ib[n] + 4]:
                mismatched[n] += 1
                first.setdefault(n, update)
    return {"updates": len(da) // sa, "objects_compared": len(common),
            "only_before": sorted(set(na) - set(nb)), "only_after": sorted(set(nb) - set(na)),
            "mismatched": {n: {"updates": c, "first_update": first[n], "accepted_scratch": n in scratch}
                           for n, c in sorted(mismatched.items())}}


def compare(args):
    problems, checked, details = [], 0, {}
    scratch = set(args.scratch or ())
    before = {(s["cartridge"], s["tape"]): s for s, _ in load_run(args.before)}
    for summary, samples in load_run(args.after):
        key = (summary["cartridge"], summary["tape"])
        if key not in before:
            continue
        old = before[key]
        a_dir = args.before / key[0] / key[1]
        b_dir = args.after / key[0] / key[1]
        if old["sram_sha256"] != summary["sram_sha256"]:
            problems.append(f"{key}: exported SRAM differs")
        if old["result"] != summary["result"] or not summary["reached_expected_result"]:
            problems.append(f"{key}: result {summary['result']} vs {old['result']}")
        sa = [r.split("\t")[:3] + r.split("\t")[5:6] for r in (a_dir / "samples.tsv").read_text().splitlines()[1:]]
        sb = [r.split("\t")[:3] + r.split("\t")[5:6] for r in (b_dir / "samples.tsv").read_text().splitlines()[1:]]
        if sa != sb:
            problems.append(f"{key}: update, tick, screen or live-unit sequence differs")
        if (a_dir / "objects.bin").exists() and (b_dir / "objects.bin").exists():
            report = compare_objects(a_dir, b_dir, scratch)
            details["/".join(key)] = report
            if "error" in report:
                problems.append(f"{key}: {report['error']}")
            else:
                checked += report["updates"]
                bad = [n for n, v in report["mismatched"].items() if not v["accepted_scratch"]]
                if bad:
                    problems.append(f"{key}: state objects differ: {bad}")
        elif args.require_digest:
            problems.append(f"{key}: no per-object digests")
    out = {"digest_updates_compared": checked, "accepted_scratch_objects": sorted(scratch),
           "problems": problems, "tapes": details}
    if args.json:
        args.json.write_text(json.dumps(out, indent=1) + "\n")
    print(json.dumps({k: out[k] for k in ("digest_updates_compared", "accepted_scratch_objects", "problems")}, indent=1))
    raise SystemExit(1 if problems else 0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    r = sub.add_parser("run", help="replay tapes end to end and record every update")
    r.add_argument("runner", type=Path)
    r.add_argument("--output", type=Path, required=True, help="run directory; finished tapes are kept")
    r.add_argument("--cartridge", type=str.lower, nargs="+", choices=win.CARTRIDGES, default=list(win.CARTRIDGES))
    r.add_argument("--tape", nargs="+", help="only these tape names")
    r.add_argument("--build", type=Path, default=ROOT / "build")
    r.add_argument("--digest-every", type=int, default=0, metavar="N",
                   help="store the state hash of frontier_dense_bench every N updates and at the end (0: none)")
    p = sub.add_parser("report", help="VBlank counts and the most expensive updates")
    p.add_argument("run", type=Path)
    p.add_argument("--top", type=int, default=20)
    p.add_argument("--json", type=Path)
    f = sub.add_parser("profile", help="profile windows around the most expensive updates")
    f.add_argument("runner", type=Path, help="runner built with -DSC64_HEADLESS_PROFILE")
    f.add_argument("report", type=Path, help="JSON written by report --json")
    f.add_argument("--output", type=Path, required=True)
    f.add_argument("--build", type=Path, default=ROOT / "build")
    f.add_argument("--top", type=int, default=20)
    f.add_argument("--before", type=int, default=0, help="updates before the spike to include")
    f.add_argument("--functions", type=int, default=12)
    f.add_argument("--keep-pcs", action="store_true", help="also keep each window's per-PC cycle dump")
    f.add_argument("--only", nargs="*", type=int, metavar="UPDATE",
                   help="only spikes at these input updates (from the report)")
    c = sub.add_parser("compare", help="per-update tick, screen, digest, SRAM and result")
    c.add_argument("before", type=Path)
    c.add_argument("after", type=Path)
    c.add_argument("--require-digest", action="store_true")
    c.add_argument("--scratch", nargs="*", metavar="OBJECT",
                   help="objects that may differ: scratch storage rewritten before every read")
    c.add_argument("--json", type=Path, help="write the full per-object report here")
    args = parser.parse_args()
    {"run": run, "report": report, "profile": profile, "compare": compare}[args.command](args)


if __name__ == "__main__":
    sys.exit(main())
