#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Asset-free dense-load benchmarks on the original Frontier cartridges.

Each benchmark plays an in-tree controller tape from the title screen with
ordinary buttons, then observes every input update of a fixed window. It
records the cartridge's own timer-cascade cycle counts for game_update
(``demo_update_cycles``) and the whole main loop, and a per-update digest of
every RAM data object named in the ELF except timing counters. The emulator
is never written to. ``compare`` checks two runs update by update.
"""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import select
import subprocess

import frontier_win_replay as win
from sc64_races_profile import dwarf_struct_layout
from sc64_skirmish_sram_continuation import entity_rows

ROOT = win.ROOT
SPEC = ROOT / "tests/frontier_dense_benchmarks.json"
# Main-loop timing and presentation counters: they measure the build, not the game.
# The RNG ("seed"), units, buildings, minerals, projectiles, effects, AI and fog
# are all named objects and stay in the digest.
TIMING_SYMBOLS = {
    "demo_update_cycles", "demo_last_cycles", "demo_total_cycles", "demo_peak_cycles",
    "demo_tick_buckets", "gfx_draw_cycles", "draw_start", "last_flip_epoch", "vblank_epoch",
}
UNIT_FIELDS = ("owner", "type", "order", "cd")
ORDER_MOVE, ORDER_ATTACK_MOVE, ORDER_ATTACK_TARGET, ORDER_MINE, ORDER_BUILD, ORDER_GAS = range(1, 7)
WORKER_ORDERS = (ORDER_MINE, ORDER_BUILD, ORDER_GAS)


def load_spec(name, spec=SPEC):
    benches = json.loads(spec.read_text())
    match = [b for b in benches if b["name"] == name]
    if len(match) != 1:
        raise ValueError(f"unknown benchmark {name}; choose from {[b['name'] for b in benches]}")
    bench = match[0]
    tape = json.loads((ROOT / bench["tape"]).read_text())
    if isinstance(tape, list):
        tape = next(case for case in tape if case["name"] == bench["case"])
    first, end = bench["from_update"], bench["end"]
    if not win.SETUP_UPDATE < first < end <= tape["end"]:
        raise ValueError(f"{name}: window must lie after setup and within the tape")
    return bench, tape


def ram_objects(elf):
    """Every sized RAM data object in the ELF, keyed by name plus occurrence."""
    out = subprocess.run([os.environ.get("PREFIX", "arm-none-eabi-") + "nm", "-S", "-n", str(elf)],
                         check=True, capture_output=True, text=True).stdout
    seen, objects = Counter(), []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) != 4 or parts[2] not in "bBdD":
            continue
        address, size, name = int(parts[0], 16), int(parts[1], 16), parts[3]
        if not size or not (0x02000000 <= address < 0x02040000 or 0x03000000 <= address < 0x03008000):
            continue
        if name in TIMING_SYMBOLS:
            continue
        seen[name] += 1
        key = name if seen[name] == 1 else f"{name}#{seen[name]}"
        objects.append((key, address, size))
    return objects


def spans(objects, gap=256):
    merged = []
    for _, address, size in sorted(objects, key=lambda o: o[1]):
        if merged and address <= merged[-1][1] + gap:
            merged[-1][1] = max(merged[-1][1], address + size)
        else:
            merged.append([address, address + size])
    return merged


class Digest:
    def __init__(self, replay, objects):
        self.replay, self.objects, self.spans = replay, objects, spans(objects)

    def __call__(self):
        memory = {}
        for start, end in self.spans:
            memory[start] = self.replay.read(start, end - start)
        result = {}
        for key, address, size in self.objects:
            base = max(s for s in memory if s <= address)
            data = memory[base][address - base:address - base + size]
            result[key] = hashlib.sha256(data).hexdigest()[:16]
        whole = hashlib.sha256("".join(f"{k}={result[k]};" for k in sorted(result)).encode()).hexdigest()[:16]
        return whole, result


def profile_command(replay, command):
    proc = replay.proc
    proc.stdin.write(command + "\n")
    proc.stdin.flush()
    lines = []
    if not select.select([proc.stdout], [], [], 120)[0]:
        raise RuntimeError("profiling runner timed out")
    while True:
        # Later lines may already sit in the reader's buffer, so block on readline.
        line = proc.stdout.readline().rstrip("\n")
        if line.startswith("ERR") or not line:
            raise RuntimeError(f"profiling runner rejected {command}: {line}")
        if command != "PD":
            return line
        if line == "END":
            return lines
        lines.append(line)


def functions(elf):
    out = subprocess.run(["arm-none-eabi-nm", "-S", "-n", "-C", str(elf)],
                         check=True, capture_output=True, text=True).stdout
    funcs = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[2] in "tTwW":
            funcs.append((int(parts[0], 16) & ~1, int(parts[1], 16), parts[3]))
    return sorted(funcs)


def attribute(dump, elf):
    funcs = functions(elf)
    by_func, other, sp = Counter(), 0, None
    for line in dump:
        a, b = line.split()[:2]
        if a == "other":
            other = int(b)
        elif a == "sp":
            sp = [int(x, 16) for x in line.split()[1:]]
        else:
            pc, cycles = int(a, 16), int(b)
            name = "?"
            for start, size, fname in funcs:  # small list; linear is fine
                if start <= pc < start + size:
                    name = fname
                    break
            by_func[name] += cycles
    by_func["<bios/other>"] += other
    return by_func, sp


def capture(bench, tape, runner, output, cartridge, *, profile=False, digest=True, build=ROOT / "build"):
    rom = build / f"Frontier-{cartridge.title()}-GBA.gba"
    elf = build / f"frontier-{cartridge}.elf"
    sym, sizes = win.symbols(elf), win.symbol_sizes(elf)
    stride, layout = dwarf_struct_layout(elf, "Unit")
    unit_bytes = sizes["u"]
    expected = win.match_setup(tape)
    edges, setup_update, _ = win.case_inputs(tape, cartridge)
    shift = setup_update - win.SETUP_UPDATE
    first, end = bench["from_update"] + shift, bench["end"] + shift

    output.mkdir(parents=True, exist_ok=False)
    (output / "headless.log").symlink_to(os.devnull)  # mGBA logs every DMA
    proc, replay, log = win.physical.start(runner, rom, output, sym, sizes,
                                           save_output=output / "sram-end.sav")
    objects = ram_objects(elf)
    take_digest = Digest(replay, objects)
    samples, digests = [], []

    def read(name):
        return win.read_value(replay, sym, sizes, name, 4)

    try:
        replay.play_to(win.TITLE_UPDATE, edges)
        win.check_title(replay, sym, sizes, tape["name"], cartridge)
        replay.play_to(setup_update, edges)
        setup = win.check_match_setup(replay, sym, sizes, tape["name"], expected)
        replay.play_to(first - 1, edges)
        if profile:
            profile_command(replay, "PS")
            profile_command(replay, "P1")
        start_clock = replay.clock()

        def observe(update):
            frame = read("frame")
            units = entity_rows(replay.read(sym["u"], unit_bytes), stride, layout, UNIT_FIELDS)
            orders = Counter(order for _, _, _, order, _ in units)
            samples.append({
                "update": update - shift, "frame": frame, "screen": read("screen"),
                "update_cycles": read("demo_update_cycles"),
                "loop_cycles": read("demo_last_cycles"),
                "draw_cycles": read("gfx_draw_cycles"),
                "live": len(units),
                "workers": sum(t == 0 for _, _, t, _, _ in units),
                "working": sum(orders[o] for o in WORKER_ORDERS),
                "moving": orders[ORDER_MOVE] + orders[ORDER_ATTACK_MOVE],
                "attacking": orders[ORDER_ATTACK_TARGET],
            })
            if digest:
                whole, parts = take_digest()
                digests.append({"update": update - shift, "frame": frame, "digest": whole, "objects": parts})

        replay.play_to(end, edges, on_update=observe)
        elapsed = replay.clock() - start_clock
        prof = None
        if profile:
            profile_command(replay, "P0")
            dump = profile_command(replay, "PD")
            (output / "profile-pcs.txt").write_text("\n".join(dump) + "\n")
            prof = attribute(dump, elf)
        replay.export_sram()
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
        log.close()
    result = {"bench": bench["name"], "load": bench["load"], "cartridge": cartridge, "setup": setup,
              "window": [bench["from_update"], bench["end"]], "emulated_cycles": elapsed,
              "summary": summarize(samples), "samples": samples}
    if prof is not None:
        by_func, sp = prof
        total = sum(by_func.values())
        result["profile"] = {"total_cycles": total,
                             "functions": [[name, cycles] for name, cycles in by_func.most_common(60)]}
        if sp:
            result["stack"] = {"system_sp_min": f"{sp[0]:08x}", "irq_sp_min": f"{sp[1]:08x}",
                               "system_bytes": SYSTEM_STACK_TOP - sp[0], "irq_bytes": IRQ_STACK_TOP - sp[1]}
    if digest:
        with (output / "digests.jsonl").open("w") as f:
            for d in digests:
                f.write(json.dumps(d, separators=(",", ":")) + "\n")
        result["digest_objects"] = len(objects)
        result["digest_bytes"] = sum(size for _, _, size in objects)
        result["final_digest"] = digests[-1]["digest"] if digests else None
    result["memory"] = memory(elf)
    result["sram_sha256"] = hashlib.sha256((output / "sram-end.sav").read_bytes()).hexdigest()
    result["sha256"] = {key: hashlib.sha256(path.read_bytes()).hexdigest()
                        for key, path in {"rom": rom, "elf": elf, "runner": runner}.items()}
    return result


def stats(values):
    values = sorted(values)
    n = len(values)
    tail = values[n - max(1, n // 20):]
    return {"mean": round(sum(values) / n), "p95": values[min(n - 1, (95 * n + 99) // 100 - 1)],
            "slowest5_mean": round(sum(tail) / len(tail)), "max": values[-1]}


def summarize(samples):
    play = [s for s in samples if s["screen"] == win.SCREEN_PLAY]
    out = {"updates": len(samples), "play_updates": len(play),
           "game_frames": [samples[0]["frame"], samples[-1]["frame"]]}
    if play:
        out["update_cycles"] = stats([s["update_cycles"] for s in play])
        out["loop_cycles"] = stats([s["loop_cycles"] for s in play])
        for key in ("live", "workers", "working", "moving", "attacking"):
            out[f"mean_{key}"] = round(sum(s[key] for s in play) / len(play), 2)
    return out


def compare(a, b):
    ra, rb = (json.loads((d / "result.json").read_text()) for d in (a, b))
    problems = []
    if ra["sram_sha256"] != rb["sram_sha256"]:
        problems.append("exported SRAM differs")
    da = [json.loads(line) for line in (a / "digests.jsonl").read_text().splitlines()]
    db = [json.loads(line) for line in (b / "digests.jsonl").read_text().splitlines()]
    if len(da) != len(db):
        problems.append(f"update counts differ: {len(da)} != {len(db)}")
    common = sorted(set(da[0]["objects"]) & set(db[0]["objects"])) if da and db else []
    only = sorted(set(da[0]["objects"]) ^ set(db[0]["objects"])) if da and db else []
    mismatched = Counter()
    first_bad = None
    for x, y in zip(da, db):
        if (x["update"], x["frame"]) != (y["update"], y["frame"]):
            problems.append(f"update/frame mismatch at {x['update']}")
            break
        bad = [k for k in common if x["objects"][k] != y["objects"][k]]
        for k in bad:
            mismatched[k] += 1
        if bad and first_bad is None:
            first_bad = (x["update"], bad[:8])
    return {"updates_compared": min(len(da), len(db)), "objects_compared": len(common),
            "objects_only_in_one_build": only, "mismatched_objects": dict(mismatched),
            "first_mismatch": first_bad, "problems": problems,
            "identical": not problems and not mismatched}


# Linker guards in common/gba.ld and stack tops set in common/start.s.
IWRAM_GUARD, EWRAM_GUARD = 0x03005200, 0x0203E000
SYSTEM_STACK_TOP, IRQ_STACK_TOP = 0x03007E00, 0x03007FA0


def memory(elf):
    """Static RAM use from the linked ELF's section symbols."""
    sym = win.symbols(elf)
    rom = subprocess.run([os.environ.get("PREFIX", "arm-none-eabi-") + "size", "-A", str(elf)],
                         check=True, capture_output=True, text=True).stdout
    sections = {p[0]: int(p[1]) for p in (l.split() for l in rom.splitlines()) if len(p) >= 3 and p[0].startswith(".")}
    return {
        "rom_text_bytes": sections.get(".text", 0),
        "iwram_code_and_data_bytes": sym["__iwram_end"] - sym["__iwram_start"],
        "iwram_bytes_before_guard": IWRAM_GUARD - sym["__iwram_end"],
        "ewram_data_bytes": sym["__data_end"] - 0x02000000,
        "ewram_bss_bytes": sym["__bss_end"] - sym["__bss_start"],
        "ewram_bytes_before_guard": EWRAM_GUARD - sym["__bss_end"],
        "stack_reserve_bytes": SYSTEM_STACK_TOP - sym["__iwram_end"],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    run = sub.add_parser("run", help="measure one benchmark window")
    run.add_argument("runner", type=Path, help="headless mGBA physical-button runner")
    run.add_argument("bench", help="benchmark name from tests/frontier_dense_benchmarks.json")
    run.add_argument("--cartridge", type=str.lower, choices=win.CARTRIDGES, default=None)
    run.add_argument("--output", type=Path, required=True, help="new directory for the report")
    run.add_argument("--profile", action="store_true",
                     help="runner built with -DSC64_HEADLESS_PROFILE: per-PC cycles and stack minimum")
    run.add_argument("--spec", type=Path, default=SPEC, help="benchmark list (default: the in-tree list)")
    run.add_argument("--build", type=Path, default=ROOT / "build",
                     help="directory holding the cartridge ROM and ELF (default: build)")
    run.add_argument("--no-digest", action="store_true", help="skip the per-update RAM digest")
    mem = sub.add_parser("memory", help="static RAM use of a cartridge ELF")
    mem.add_argument("elf", type=Path)
    cmp = sub.add_parser("compare", help="compare per-update digests and SRAM of two runs")
    cmp.add_argument("before", type=Path)
    cmp.add_argument("after", type=Path)
    args = parser.parse_args()
    if args.command == "memory":
        print(json.dumps(memory(args.elf), indent=1))
        return
    if args.command == "compare":
        report = compare(args.before, args.after)
        print(json.dumps(report, indent=2))
        raise SystemExit(0 if report["identical"] else 1)
    bench, tape = load_spec(args.bench, args.spec)
    cartridge = args.cartridge or bench.get("cartridge", "foundry")
    result = capture(bench, tape, args.runner, args.output, cartridge,
                     profile=args.profile, digest=not args.no_digest, build=args.build)
    (args.output / "result.json").write_text(json.dumps(result, indent=1) + "\n")
    shown = {k: result[k] for k in ("bench", "cartridge", "summary")}
    if "stack" in result:
        shown["stack"] = result["stack"]
    if "profile" in result:
        shown["top_functions"] = result["profile"]["functions"][:15]
    print(json.dumps(shown, indent=1))


if __name__ == "__main__":
    main()
