#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Asset-free dense-load benchmarks on the original Frontier cartridges.

Each benchmark plays an in-tree controller tape from the title screen with
ordinary buttons, then observes every input update of a fixed window. It
records the cartridge's own timer-cascade cycle counts for game_update
(``demo_update_cycles``) and the whole main loop, and a per-update digest of
every RAM data object named in the ELF except timing counters. The emulator
is never written to. ``compare`` checks two runs update by update.

``frame`` (profiling runner only) accounts for the whole main loop of each
update: game_update, each drawing pass, audio, interrupts and the idle wait
for the presenting VBlank, plus a hash of the presented Mode 4 page and of
the displayed frame. ``frame-compare`` checks two frame runs for identical
presented pages and state, and ``frame-table`` prints a run's table.
"""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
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
        if command not in ("PD", "PDC"):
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


def capture(bench, tape, runner, output, cartridge, *, profile=False, digest=True, build=ROOT / "build",
            frame=False, by_category=False):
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
    samples, digests, frames = [], [], []
    anchor_report = None

    def read(name):
        return win.read_value(replay, sym, sizes, name, 4)

    try:
        replay.play_to(win.TITLE_UPDATE, edges)
        win.check_title(replay, sym, sizes, tape["name"], cartridge)
        replay.play_to(setup_update, edges)
        setup = win.check_match_setup(replay, sym, sizes, tape["name"], expected)
        replay.play_to(first - 1, edges)
        if frame:
            anchors, anchor_report = frame_anchors(elf)
            for lo, hi, category in anchors:
                profile_command(replay, f"PA{lo:x},{hi:x},{category}")
            # Per-PC profile of everything except game_update.
            profile_command(replay, f"PX0,{1 << CAT['update']:x}")
        if by_category:
            profile_command(replay, "PC1")
            fn_names, fn_ranges = function_ranges(elf)
            for lo, hi, ident in fn_ranges:
                profile_command(replay, f"PR{lo:x},{hi:x},{ident}")
            fn_updates = []
        if profile or frame:
            profile_command(replay, "PS")
            profile_command(replay, "P1")
            profile_command(replay, "PG")
            if by_category:
                profile_command(replay, "PF")
        start_clock = replay.clock()

        def observe(update):
            frame_no = read("frame")
            units = entity_rows(replay.read(sym["u"], unit_bytes), stride, layout, UNIT_FIELDS)
            orders = Counter(order for _, _, _, order, _ in units)
            samples.append({
                "update": update - shift, "frame": frame_no, "screen": read("screen"),
                "update_cycles": read("demo_update_cycles"),
                "loop_cycles": read("demo_last_cycles"),
                "draw_cycles": read("gfx_draw_cycles"),
                "live": len(units),
                "workers": sum(t == 0 for _, _, t, _, _ in units),
                "working": sum(orders[o] for o in WORKER_ORDERS),
                "moving": orders[ORDER_MOVE] + orders[ORDER_ATTACK_MOVE],
                "attacking": orders[ORDER_ATTACK_TARGET],
            })
            if frame:
                counts = [int(x) for x in profile_command(replay, "PG").split()[1:]]
                cycles = frame_cycles(counts)
                fields = profile_command(replay, "PH").split()
                if by_category:
                    fn_updates.append([int(x) for x in profile_command(replay, "PF").split()[1:]])
                frames.append({"update": update - shift, "frame": frame_no, "screen": samples[-1]["screen"],
                               "shown_hash": fields[1], "page_hash": fields[2], "dispcnt": fields[3],
                               "flip_epoch": read("last_flip_epoch"), "cycles": cycles})
            if digest:
                whole, parts = take_digest()
                digests.append({"update": update - shift, "frame": frame_no, "digest": whole, "objects": parts})

        replay.play_to(end, edges, on_update=observe)
        elapsed = replay.clock() - start_clock
        prof = None
        if profile or frame:
            profile_command(replay, "P0")
            dump = profile_command(replay, "PD")
            (output / "profile-pcs.txt").write_text("\n".join(dump) + "\n")
            prof = attribute(dump, elf)
            if by_category:
                category_dump = profile_command(replay, "PDC")
                (output / "profile-category-pcs.txt").write_text("\n".join(category_dump) + "\n")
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
    if frame:
        with (output / "frames.jsonl").open("w") as f:
            for row in frames:
                f.write(json.dumps(row, separators=(",", ":")) + "\n")
        result["frame"] = frame_summary(frames)
        result["frame_anchors"] = anchor_report
        if by_category:
            result["category_profile"] = category_profile(category_dump, elf, len(frames))
            result["function_profile"] = function_profile(fn_names, fn_updates)
    if prof is not None:
        by_func, sp = prof
        if frame:
            result["nonupdate_profile_note"] = "self cycles outside game_update (and its callees)"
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


# Whole-frame accounting (``frame``). A runner built with -DSC64_HEADLESS_PROFILE
# credits every stepped instruction to the category of the last "anchor" PC it
# executed, so a shared helper such as gfx_rect counts toward the pass that
# called it. Anchors are game_update, audio_update, main, the presentation
# entry points, every instruction of game_render (classified by its DWARF
# inline chain) and out-of-line functions named like a pass that only draw
# code calls. A call counts whether it is a bl or a long call through the
# literal pool: the IWRAM passes of the Frontier cartridges are reached only
# the second way, and LTO moves helpers in and out of game_render. The
# audio observer that game_render runs first counts as audio, and the field
# UI (cursor, selection box, command menu and the cursor queries of
# field_ui_refresh) as field_ui, so render_other is draw_map's own glue.
FRAME_CATEGORIES = {
    0: "unanchored", 1: "update", 2: "audio", 3: "loop", 4: "clear",
    5: "terrain", 6: "static", 7: "units", 8: "effects", 9: "hud",
    10: "minimap", 11: "overlay", 12: "render_other", 13: "present", 14: "idle",
    15: "field_ui", 64: "irq",
}
CAT = {name: number for number, name in FRAME_CATEGORIES.items()}
DRAW_CATEGORIES = ("clear", "terrain", "static", "units", "effects", "hud", "minimap",
                   "field_ui", "overlay", "render_other", "present")
TWO_VBLANKS = 2 * 280896
# Innermost matching function of an inline chain wins.
DRAW_RULES = [
    (re.compile(r"^(draw_minimap|frontier_minimap|sc64_minimap|gfx_frontier_minimap)"), "minimap"),
    (re.compile(r"^(frontier_draw_terrain|frontier_terrain)"), "terrain"),
    (re.compile(r"^(draw_tracer|draw_death_vfx|sc64_death_vfx|sc64_weapon_vfx|frontier_muzzle|"
                r"draw_projectile|draw_effect|draw_impact|draw_yamato)"), "effects"),
    (re.compile(r"^(draw_unit|frontier_draw_unit|frontier_draw_body|draw_worker_cargo|draw_selection|"
                r"draw_actor_vitals|sc64_walk_treads|sc64_unit_body)"), "units"),
    (re.compile(r"^(draw_building|draw_map_static|draw_map_mineral|draw_map_geyser|"
                r"building_art_in_view|mineral_in_view|geyser_in_view)"), "static"),
    (re.compile(r"^(draw_hud|frontier_draw_hud|frontier_command|draw_pause|draw_result|"
                r"frontier_group_patch|field_ui_draw_pause)"), "hud"),
    # The field's cursor, selection box, command menu and the selection and
    # target queries that field_ui_refresh() runs before the map is drawn.
    (re.compile(r"^(field_ui_(?!draw_pause)|selection_target|ui_hostile_at|find_selected_worker|ui_site_problem|"
                r"construction_resume_target|frontier_draw_command_menu|frontier_menu_count|"
                r"frontier_field_mark_ui|command_ring_draw|field_controls_draw)"), "field_ui"),
    (re.compile(r"^game_audio"), "audio"),
    (re.compile(r"^(frontier_\w+_draw|draw_title|frontier_title_draw)$"), "overlay"),
]
WAIT_FUNCTIONS = {"present_wait_epoch", "gba_present_epoch_ready"}


def classify_chain(chain):
    for name in chain:  # innermost first
        for rule, category in DRAW_RULES:
            if rule.match(name):
                return category
    return None


def instruction_addresses(elf, start, size):
    """[(address, end)] of the instructions in a function, without its literal
    pool and without the ``bx rN`` call-via stubs that long calls go through:
    those stubs belong to whichever pass made the call."""
    out = subprocess.run(["arm-none-eabi-objdump", "-d", f"--start-address={start:#x}",
                          f"--stop-address={start + size:#x}", str(elf)],
                         check=True, capture_output=True, text=True).stdout
    result = []
    for m in re.finditer(r"^ +([0-9a-f]+):\t((?:[0-9a-f]{4,8} ?)+)\s*\t(\S+)\t?(.*)$", out, re.M):
        address, raw, op, args = int(m.group(1), 16), m.group(2).split(), m.group(3), m.group(4)
        if op.startswith(".") or (op == "bx" and args.strip() not in ("lr",)):
            continue
        width = sum(len(h) for h in raw) // 2
        result.append((address, address + width))
    return result


def inline_chains(elf, addresses):
    query = "".join(f"{a:#x}\n" for a in addresses)
    out = subprocess.run(["arm-none-eabi-addr2line", "-e", str(elf), "-f", "-i", "-a"], input=query,
                         check=True, capture_output=True, text=True).stdout.splitlines()
    chains, current = {}, None
    for i, line in enumerate(out):
        if line.startswith("0x") and (i + 1 < len(out)):
            current = int(line, 16)
            chains[current] = []
        elif current is not None and not re.search(r":(\d+|\?)( \(discriminator \d+\))?$", line):
            chains[current].append(line)
    return chains


def direct_callers(elf, funcs):
    """Map each function name to the set of functions that call it: a bl/b to it
    (veneers resolved), or its address in their literal pool. Calls between ROM
    and IWRAM, and every call under -mlong-calls, load the target from the pool
    and branch through a ``bx rN`` stub, so a bl alone misses them."""
    out = subprocess.run(["arm-none-eabi-objdump", "-d", str(elf)], check=True,
                         capture_output=True, text=True).stdout
    by_address = {start: name for name, (start, size) in funcs.items() if size}
    callers, current = {}, None
    for line in out.splitlines():
        m = re.match(r"^[0-9a-f]+ <([^>]+)>:$", line)
        if m:
            current = m.group(1)
            continue
        m = re.search(r"\tbl?x?\t[0-9a-f]+ <([^>+]+)>", line)
        if m and current:
            callers.setdefault(m.group(1), set()).add(current)
            continue
        m = re.search(r"\t\.word\t0x([0-9a-f]{8})$", line)
        if m and current:
            target = by_address.get(int(m.group(1), 16) & ~1)
            # A veneer's own pool word is resolved from its name below.
            if target and target != current and not re.match(r"^__\w+_(from_thumb|from_arm|veneer)$", current):
                callers.setdefault(target, set()).add(current)
    veneer = re.compile(r"^__(\w+?)(_from_thumb|_from_arm|_veneer)$")
    resolved = {}
    for callee, who in callers.items():
        target = veneer.match(callee).group(1) if veneer.match(callee) else callee
        for caller in who:
            vm = veneer.match(caller)
            resolved.setdefault(target, set()).add(caller)
            if vm:  # the veneer's own callers call the target
                resolved.setdefault(target, set()).update(callers.get(caller, ()))
    return resolved


def frame_anchors(elf):
    """Return [(start, end, category number)] and a report of the classification."""
    funcs = {name: (start, size) for start, size, name in functions(elf)}
    anchors, report = [], {}
    for name, category in (("game_update", "update"), ("audio_update", "audio"), ("main", "loop"),
                           ("gfx_begin", "clear"), ("gfx_begin_preserve", "clear")):
        start, size = funcs[name]
        anchors.extend((lo, hi, CAT[category]) for lo, hi in instruction_addresses(elf, start, size))
        report[name] = category
    # game_render, instruction by instruction.
    start, size = funcs["game_render"]
    spans_ = instruction_addresses(elf, start, size)
    chains = inline_chains(elf, [a for a, _ in spans_])
    counts = Counter()
    for address, end in spans_:
        category = classify_chain(chains.get(address, [])) or "render_other"
        counts[category] += 1
        anchors.append((address, end, CAT[category]))
    report["game_render_instructions"] = dict(counts)
    # gfx_end: the inlined VBlank-epoch wait is idle; the rest presents the page.
    start, size = funcs["gfx_end"]
    spans_ = instruction_addresses(elf, start, size)
    chains = inline_chains(elf, [a for a, _ in spans_])
    for address, end in spans_:
        wait = any(name in WAIT_FUNCTIONS for name in chains.get(address, []))
        anchors.append((address, end, CAT["idle" if wait else "present"]))
    # Out-of-line helpers named like a draw pass, called only from draw code.
    callers = direct_callers(elf, funcs)
    drawing = {"game_render"}
    candidates = {}
    for name in funcs:
        category = classify_chain([name])
        if category and name not in ("game_render",):
            candidates[name] = category
    changed = True
    while changed:
        changed = False
        for name in list(candidates):
            who = callers.get(name, set())
            if who and who <= drawing | set(candidates) and name not in drawing:
                drawing.add(name)
                changed = True
    skipped = []
    for name, category in sorted(candidates.items()):
        if name in drawing:
            start, size = funcs[name]
            anchors.extend((lo, hi, CAT[category]) for lo, hi in instruction_addresses(elf, start, size))
            report[name] = category
        else:
            skipped.append(name)
    report["unanchored_draw_named"] = skipped
    merged = []
    for lo, hi, category in sorted(anchors):
        if merged and merged[-1][1] == lo and merged[-1][2] == category:
            merged[-1][1] = hi
        else:
            merged.append([lo, hi, category])
    return [tuple(m) for m in merged], report


def function_ranges(elf):
    """Names and [(start, end, id)] code ranges for the per-update function
    profile: every function, and game_render split by the innermost
    function inlined at each instruction (named game_render:<function>)."""
    names, ranges, render = [], [], None
    for start, size, name in functions(elf):
        if size < 2 or not (0x08000000 <= start < 0x08040000 or 0x03000000 <= start < 0x03008000):
            continue
        if name == "game_render":
            render = (start, size)
            continue
        names.append(name)
        ranges.append([start, start + size, len(names)])
    ids = {}
    spans_ = instruction_addresses(elf, *render)
    chains = inline_chains(elf, [a for a, _ in spans_])
    for address, end in spans_:
        name = "game_render:" + (chains.get(address) or ["game_render"])[0]
        if name not in ids:
            names.append(name)
            ids[name] = len(names)
        if ranges and ranges[-1][1] == address and ranges[-1][2] == ids[name]:
            ranges[-1][1] = end
        else:
            ranges.append([address, end, ids[name]])
    if len(names) >= 4096:
        raise RuntimeError("too many functions for the runner's range table")
    return ["(outside)"] + names, [tuple(r) for r in ranges]


def function_profile(names, updates, top=60):
    """Self cycles outside game_update per update for each function: mean,
    p95 and max over the window, largest mean first."""
    rows = []
    for i, name in enumerate(names):
        values = sorted(row[i] if i < len(row) else 0 for row in updates)
        if not values or not values[-1]:
            continue
        mean = sum(values) / len(values)
        rows.append([name, round(mean), values[min(len(values) - 1, (len(values) * 95 + 99) // 100 - 1)],
                     values[-1]])
    rows.sort(key=lambda r: -r[1])
    return {"columns": ["function", "mean", "p95", "max"], "rows": rows[:top]}


def category_profile(dump, elf, updates):
    """Self cycles per update by category, then by function (top 25 each)."""
    funcs = functions(elf)
    starts = [f[0] for f in funcs]
    import bisect
    out, rows = {}, []
    for line in dump:
        c, pc, cycles = line.split()
        pc, name = int(pc, 16), "?"
        i = bisect.bisect_right(starts, pc) - 1
        if i >= 0 and funcs[i][0] <= pc < funcs[i][0] + max(funcs[i][1], 2):
            name = funcs[i][2]
        rows.append((c, pc, cycles, name))
    # Name inlined code in game_render after its innermost inlined function.
    chains = inline_chains(elf, sorted({pc for _, pc, _, name in rows if name == "game_render"}))
    for c, pc, cycles, name in rows:
        if name == "game_render" and chains.get(pc):
            name = "game_render:" + chains[pc][0]
        cat = FRAME_CATEGORIES.get(int(c), "irq") if int(c) < 31 else "irq"
        out.setdefault(cat, Counter())[name] += int(cycles)
    return {cat: [[n, round(v / max(updates, 1))] for n, v in counter.most_common(25)]
            for cat, counter in out.items()}


def frame_summary(frames):
    play = [f for f in frames if f["screen"] == win.SCREEN_PLAY]
    if not play:
        return {"play_updates": 0}
    def column(key):
        return [f["cycles"][key] for f in play]
    out = {"play_updates": len(play), "deadline_cycles": TWO_VBLANKS}
    for key in ["total", "busy", "nonupdate_busy", "draw"] + list(FRAME_CATEGORIES.values()):
        out[key] = stats(column(key))
    out["min_idle"] = min(column("idle"))
    out["min_margin"] = TWO_VBLANKS - max(column("busy"))
    out["over_deadline"] = sum(b > TWO_VBLANKS for b in column("busy"))
    epochs = [f["flip_epoch"] for f in frames]
    out["vblanks_per_presented_update"] = dict(sorted(Counter(
        (b - a) & 0xffffffff for a, b in zip(epochs, epochs[1:])).items()))
    worst = max(play, key=lambda f: f["cycles"]["busy"])
    out["worst_update"] = {"update": worst["update"], "cycles": worst["cycles"]}
    return out


def frame_cycles(counts):
    named = {FRAME_CATEGORIES[i]: counts[i] for i in FRAME_CATEGORIES}
    named["total"] = sum(counts)
    named["busy"] = named["total"] - named["idle"]
    named["draw"] = sum(named[k] for k in DRAW_CATEGORIES)
    named["nonupdate_busy"] = named["busy"] - named["update"]
    return named


def frame_compare(a, b):
    fa = [json.loads(line) for line in (a / "frames.jsonl").read_text().splitlines()]
    fb = [json.loads(line) for line in (b / "frames.jsonl").read_text().splitlines()]
    problems = []
    if len(fa) != len(fb):
        problems.append(f"update counts differ: {len(fa)} != {len(fb)}")
    page_diff = [x["update"] for x, y in zip(fa, fb) if x["page_hash"] != y["page_hash"]]
    shown_diff = [x["update"] for x, y in zip(fa, fb) if x["shown_hash"] != y["shown_hash"]]
    # A frame shown at another time is not a pixel difference: compare the sequences of distinct pages.
    def distinct(frames):
        out = []
        for f in frames:
            if not out or out[-1] != f["page_hash"]:
                out.append(f["page_hash"])
        return out
    ra, rb = (json.loads((d / "result.json").read_text()) for d in (a, b))
    report = {"updates_compared": min(len(fa), len(fb)),
              "presented_page_mismatches": len(page_diff), "first_page_mismatch": page_diff[:5],
              "displayed_frame_mismatches": len(shown_diff), "first_displayed_mismatch": shown_diff[:5],
              "distinct_page_sequence_equal": distinct(fa) == distinct(fb),
              "problems": problems}
    keys = ("busy", "nonupdate_busy", "draw", "update") + DRAW_CATEGORIES
    sa, sb = ra["frame"], rb["frame"]
    report["change"] = {k: {stat: [sa[k][stat], sb[k][stat],
                                    f"{100.0 * (sb[k][stat] - sa[k][stat]) / sa[k][stat]:+.1f}%" if sa[k][stat] else None]
                             for stat in ("mean", "p95", "slowest5_mean", "max")} for k in keys}
    report["min_margin"] = [sa["min_margin"], sb["min_margin"]]
    report["pixel_identical"] = not problems and not page_diff
    return report


def frame_table(result):
    s = result["frame"]
    rows = [("busy (all work)", "busy"), ("game_update", "update"), ("non-update busy", "nonupdate_busy"),
            ("drawing, total", "draw")] + [(f"  {k}", k) for k in DRAW_CATEGORIES] + [
            ("audio", "audio"), ("main loop", "loop"), ("interrupts", "irq"), ("unanchored", "unanchored"),
            ("idle (VBlank wait)", "idle")]
    lines = [f"{result['bench']} on {result['cartridge']}: {s['play_updates']} updates, "
             f"deadline {s['deadline_cycles']:,} cycles",
             f"{'':24}{'mean':>10}{'p95':>10}{'slow5%':>10}{'max':>10}"]
    for label, key in rows:
        st = s[key]
        lines.append(f"{label:24}{st['mean']:>10,}{st['p95']:>10,}{st['slowest5_mean']:>10,}{st['max']:>10,}")
    lines.append(f"VBlanks between presented pages: {s['vblanks_per_presented_update']}")
    lines.append(f"minimum idle {s['min_idle']:,}; worst-update margin to two VBlanks {s['min_margin']:,} "
                 f"({100.0 * s['min_margin'] / TWO_VBLANKS:.1f}%); updates over deadline {s['over_deadline']}")
    return "\n".join(lines)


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
    fr = sub.add_parser("frame", help="whole-frame accounting of one window (profiling runner only)")
    fr.add_argument("runner", type=Path, help="runner built with -DSC64_HEADLESS_PROFILE")
    fr.add_argument("bench", help="benchmark name from tests/frontier_dense_benchmarks.json")
    fr.add_argument("--cartridge", type=str.lower, choices=win.CARTRIDGES, default=None)
    fr.add_argument("--output", type=Path, required=True, help="new directory for the report")
    fr.add_argument("--spec", type=Path, default=SPEC, help="benchmark list (default: the in-tree list)")
    fr.add_argument("--build", type=Path, default=ROOT / "build",
                    help="directory holding the cartridge ROM and ELF (default: build)")
    fr.add_argument("--no-digest", action="store_true", help="skip the per-update RAM digest")
    fr.add_argument("--by-category", action="store_true",
                    help="also report self cycles per function within each category")
    frc = sub.add_parser("frame-compare",
                         help="compare presented frames, state digests and frame cycles of two frame runs")
    frc.add_argument("before", type=Path)
    frc.add_argument("after", type=Path)
    frt = sub.add_parser("frame-table", help="print the whole-frame table of a frame run")
    frt.add_argument("run", type=Path)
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
    if args.command == "frame-table":
        print(frame_table(json.loads((args.run / "result.json").read_text())))
        return
    if args.command == "frame-compare":
        report = frame_compare(args.before, args.after)
        state = compare(args.before, args.after) if (args.before / "digests.jsonl").exists() else None
        if state is not None:
            report["state"] = {k: state[k] for k in ("updates_compared", "objects_compared",
                                                      "mismatched_objects", "problems", "identical")}
        print(json.dumps(report, indent=1))
        ok = report["pixel_identical"] and (state is None or state["identical"])
        raise SystemExit(0 if ok else 1)
    bench, tape = load_spec(args.bench, args.spec)
    cartridge = args.cartridge or bench.get("cartridge", "foundry")
    frame = args.command == "frame"
    result = capture(bench, tape, args.runner, args.output, cartridge,
                     profile=getattr(args, "profile", False), digest=not args.no_digest, build=args.build,
                     frame=frame, by_category=getattr(args, "by_category", False))
    (args.output / "result.json").write_text(json.dumps(result, indent=1) + "\n")
    shown = {k: result[k] for k in ("bench", "cartridge", "summary")}
    if "stack" in result:
        shown["stack"] = result["stack"]
    if "profile" in result:
        shown["top_functions"] = result["profile"]["functions"][:15]
    if frame:
        print(frame_table(result))
        print("top non-update self cycles:")
        for name, cycles in result["profile"]["functions"][:25]:
            print(f"  {cycles:>12,}  {name}")
        return
    print(json.dumps(shown, indent=1))


if __name__ == "__main__":
    main()
