#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate ROM inputs for the original Frontier handheld pacing probe."""
import argparse
import hashlib
import json
from pathlib import Path

from frontier_battle_replay import validate_window
from frontier_win_replay import SETUP_UPDATE, case_inputs, match_setup


WARM_SAVE_SHA256 = "211dfc672d7c0ec8ae0018a050e880666de923539e2680949b45b86db7b5cc16"
FFA_TAPE_SHA256 = "72360a9846643cbb483270acac834f272ab3532682296c62c113b148a1a273d5"
KEY_B = 2
KEY_DOWN = 128


def held_keys_at(edges, index):
    return next((keys for tick, keys in reversed(edges) if tick <= index), 0)


def generate(tape, resume):
    case = json.loads(tape)
    match_setup(case)
    validate_window(case, 96)
    edges, setup, end = case_inputs(case, "bulwark")
    shift = setup - SETUP_UPDATE
    first = case["from_update"] + shift - 1
    if resume is not None:
        if (hashlib.sha256(tape).hexdigest() != FFA_TAPE_SHA256 or
                hashlib.sha256(resume).hexdigest() != WARM_SAVE_SHA256):
            raise ValueError("the resume snapshot and input case must match the pinned full-pool pair")
        # Continue clears the last command. Restore Attack through the normal
        # command menu on this existing idle input before confirmation.
        menu_edit = 24904 + shift
        if dict(edges).get(menu_edit) != 0:
            raise ValueError("expected a neutral input before the Attack menu confirmation")
        initial = held_keys_at(edges, first - 1)
        events = [(0, KEY_B | initial), (1, held_keys_at(edges, first))]
        events.extend((1 + tick - first, KEY_DOWN if tick == menu_edit else keys)
                      for tick, keys in edges if first < tick < end)
        end = 1 + end - first
        first = 1
    else:
        events = [(tick, keys) for tick, keys in edges if tick < end]
    if (not events or not 0 < first < end <= 65535 or
            any(not 0 <= tick < end or not 0 <= keys < 1024 for tick, keys in events) or
            any(a[0] >= b[0] for a, b in zip(events, events[1:]))):
        raise ValueError("the pacing probe requires a bounded, strictly ordered controller tape")
    lines = [
        '#include "gba.h"',
        f"const u32 frontier_pacing_end = {end};",
        f"const u32 frontier_pacing_first = {first};",
        f"const u32 frontier_pacing_event_count = {len(events)};",
        f"const int frontier_pacing_first_tick = {case['first_game_tick']};",
        f"const int frontier_pacing_last_tick = {case['game_tick']};",
        f"const u8 frontier_pacing_resume = {int(resume is not None)};",
        "const u16 frontier_pacing_events[][2] = {",
        *(f"    {{{tick}, {keys}}}," for tick, keys in events),
        "};",
    ]
    if resume is None:
        lines.append("u8 frontier_pacing_save[32768];")
    else:
        lines.append("u8 frontier_pacing_save[32768] = {")
        for offset in range(0, len(resume), 16):
            lines.append("    " + ", ".join(f"0x{v:02x}" for v in resume[offset:offset + 16]) + ",")
        lines.append("};")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tape", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--resume-save", type=Path)
    args = parser.parse_args()
    try:
        resume = args.resume_save.read_bytes() if args.resume_save else None
        contents = generate(args.tape.read_bytes(), resume).encode()
    except (OSError, ValueError, KeyError, TypeError, StopIteration) as error:
        parser.error(str(error))
    if not args.output.exists() or args.output.read_bytes() != contents:
        args.output.write_bytes(contents)


if __name__ == "__main__":
    main()
