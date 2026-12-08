# SPDX-License-Identifier: GPL-3.0-or-later
"""Emulator-free checks of the Frontier pacing gate's decisions."""
import contextlib
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import frontier_pace_gate as gate  # noqa: E402
from frontier_win_replay import SCREEN_PLAY  # noqa: E402

DEADLINE = gate.DEADLINE


def frame(update, busy, epoch, *, units=None, screen=SCREEN_PLAY):
    cycles = {name: 0 for name in gate.BUSY_CATEGORIES}
    cycles["update"] = busy // 2
    cycles["units"] = busy - busy // 2 if units is None else units
    cycles["update"] = busy - cycles["units"]
    cycles["idle"] = max(0, DEADLINE - busy)
    cycles["busy"] = busy
    return {"update": update, "frame": update - 600, "screen": screen, "flip_epoch": epoch, "cycles": cycles}


def window(busy_values, step=2, start_epoch=0xfffffffa):
    """Frames presented every ``step`` VBlanks, with an epoch that wraps."""
    return [frame(1000 + i, b, (start_epoch + step * i) & 0xffffffff) for i, b in enumerate(busy_values)]


def budget(p95, maximum):
    return {"busy_p95": {"measured": p95, "budget": p95}, "busy_max": {"measured": maximum, "budget": maximum}}


class PaceGateDecisionTests(unittest.TestCase):
    def test_steady_two_vblank_window_passes(self):
        frames = window([300_000 + 1000 * i for i in range(40)])
        s = gate.summarize_frames(frames)
        self.assertEqual(s["vblanks_per_update"], {"2": 39})
        self.assertEqual(s["updates_per_second"], 29.86)
        self.assertEqual(s["busy"]["max"], 339_000)
        self.assertEqual(s["min_slack"], DEADLINE - 339_000)
        self.assertEqual(s["over_deadline"], 0)
        self.assertEqual(s["worst_update"]["update"], 1039)
        self.assertEqual(gate.check_run("w", "foundry", frames, s, budget(400_000, 400_000)), [])

    def test_late_presentation_names_update_tick_and_category(self):
        frames = window([300_000] * 10)
        for f in frames[6:]:
            f["flip_epoch"] = (f["flip_epoch"] + 1) & 0xffffffff
        frames[6]["cycles"]["units"] = 290_000
        frames[6]["cycles"]["update"] = 10_000
        s = gate.summarize_frames(frames)
        self.assertEqual(s["vblanks_per_update"], {"2": 8, "3": 1})
        failures = gate.check_run("w", "foundry", frames, s, budget(400_000, 400_000))
        self.assertEqual(len(failures), 1)
        f = failures[0]
        self.assertEqual((f["check"], f["vblanks"], f["update"], f["index"], f["game_tick"], f["top_category"]),
                         ("late_presentation", 3, 1006, 6, 406, "units"))
        self.assertIn("update 1006 (index 6 in window), game tick 406", gate.failure_line(f))

    def test_busy_over_deadline_fails_even_when_presented_on_time(self):
        frames = window([300_000, DEADLINE + 1, 300_000])
        s = gate.summarize_frames(frames)
        failures = gate.check_run("w", "rovers", frames, s, budget(DEADLINE * 2, DEADLINE * 2))
        self.assertEqual([f["check"] for f in failures], ["over_deadline"])
        self.assertEqual(failures[0]["update"], 1001)
        self.assertEqual(s["min_slack"], -1)

    def test_exactly_at_deadline_and_budget_pass(self):
        frames = window([DEADLINE] * 20)
        s = gate.summarize_frames(frames)
        self.assertEqual(gate.check_run("w", "foundry", frames, s, budget(DEADLINE, DEADLINE)), [])

    def test_p95_and_max_budgets(self):
        frames = window([100_000] * 19 + [200_000])
        s = gate.summarize_frames(frames)
        checks = [f["check"] for f in gate.check_run("w", "foundry", frames, s, budget(99_999, 199_999))]
        self.assertEqual(checks, ["budget_busy_p95", "budget_busy_max"])
        checks = [f["check"] for f in gate.check_run("w", "foundry", frames, s, budget(100_000, 199_999))]
        self.assertEqual(checks, ["budget_busy_max"])

    def test_missing_budget_fails(self):
        frames = window([100_000] * 5)
        s = gate.summarize_frames(frames)
        self.assertEqual([f["check"] for f in gate.check_run("w", "foundry", frames, s, None)],
                         ["missing_budget"])

    def test_memory_budget(self):
        mem = {k: 1000 for k in gate.MEMORY_KEYS}
        ok = {k: {"measured": 1000, "budget": 1000} for k in gate.MEMORY_KEYS}
        self.assertEqual(gate.check_memory("foundry", mem, ok), [])
        mem["iwram_code_and_data_bytes"] = 1001
        failures = gate.check_memory("foundry", mem, ok)
        self.assertEqual([f["check"] for f in failures], ["memory_iwram_code_and_data_bytes"])
        self.assertEqual(gate.check_memory("bulwark", mem, None)[0]["check"], "missing_budget")

    def test_worst_category_ignores_idle_and_totals(self):
        f = frame(1, 100_000, 0, units=70_000)
        self.assertEqual(gate.worst_category(f["cycles"]), ("units", 70_000))

    def test_updated_budgets_apply_margin_take_max_and_keep_other_entries(self):
        old = {"cycle_margin_percent": 3, "memory_margin_percent": {"iwram_code_and_data_bytes": 0},
               "cycles": {"kept": budget(1, 2)}, "memory": {}}
        mem = {k: 1000 for k in gate.MEMORY_KEYS}
        runs = [("w", "foundry", {"busy": {"p95": 100_000, "max": 150_000}}, mem, "aa"),
                ("w", "rovers", {"busy": {"p95": 100_001, "max": 149_000}}, mem, "bb")]
        doc = gate.updated_budgets(old, runs, "abc", "mGBA")
        self.assertEqual(doc["cycles"]["w"]["busy_p95"], {"measured": 100_001, "budget": 103_002})
        self.assertEqual(doc["cycles"]["w"]["busy_max"], {"measured": 150_000, "budget": 154_500})
        self.assertEqual(doc["cycles"]["kept"], budget(1, 2))
        self.assertEqual(doc["memory"]["foundry"]["iwram_code_and_data_bytes"]["budget"], 1000)
        self.assertEqual(doc["memory"]["foundry"]["rom_text_bytes"]["budget"], 1010)
        self.assertEqual(doc["rom_sha256"], {"foundry": "aa", "rovers": "bb"})
        text = gate.dump_budgets(doc)
        self.assertEqual(json.loads(text), doc)
        # A change of one measured value is a one-line change of the file.
        runs[0][2]["busy"]["max"] = 151_000
        changed = gate.dump_budgets(gate.updated_budgets(old, runs, "abc", "mGBA")).splitlines()
        self.assertEqual(sum(a != b for a, b in zip(text.splitlines(), changed)), 1)

    def test_in_tree_budget_file_is_complete(self):
        doc = json.loads(gate.BUDGETS.read_text())
        self.assertEqual(gate.dump_budgets(doc), gate.BUDGETS.read_text())
        names = [b["name"] for b in json.loads(gate.SPEC.read_text())]
        self.assertEqual(sorted(doc["cycles"]), sorted(names))
        for entries in doc["cycles"].values():
            for entry in entries.values():
                self.assertEqual(entry["budget"], gate.budget_from(entry["measured"], doc["cycle_margin_percent"]))
                self.assertLessEqual(entry["budget"], DEADLINE)
        self.assertIn("foundry", doc["memory"])


class PaceGateRunnerTests(unittest.TestCase):
    def test_runner_search_order(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            root, playtest = tmp / "root", tmp / "playtest"
            (root / "build").mkdir(parents=True)
            playtest.mkdir()

            def exe(path):
                path.write_text("#!/bin/sh\n")
                path.chmod(0o755)
                return path
            self.assertEqual(gate.find_runner(None, {}, root, playtest)[0], None)
            plain = exe(playtest / "sc64-headless-replay")
            self.assertEqual(gate.find_runner(None, {}, root, playtest), (plain, str(playtest)))
            local = exe(root / "build" / gate.RUNNER_NAME)
            self.assertEqual(gate.find_runner(None, {}, root, playtest)[0], local)
            env_runner = exe(tmp / "env-runner")
            self.assertEqual(gate.find_runner(None, {gate.RUNNER_ENV: str(env_runner)}, root, playtest)[0],
                             env_runner)
            option = exe(tmp / "option-runner")
            self.assertEqual(gate.find_runner(str(option), {gate.RUNNER_ENV: str(env_runner)}, root, playtest)[0],
                             option)
            with self.assertRaises(gate.RunnerError):
                gate.find_runner(str(tmp / "missing"), {}, root, playtest)

    def test_probe_reports_a_runner_without_profiling_commands(self):
        with tempfile.TemporaryDirectory() as tmp:
            fake = Path(tmp) / "runner"
            fake.write_text("#!/bin/sh\necho READY\nwhile read l; do echo 'ERR command'; done\n")
            fake.chmod(0o755)
            with self.assertRaisesRegex(gate.RunnerError, "SC64_HEADLESS_PROFILE"):
                gate.probe_runner(fake, Path(tmp) / "rom.gba")

    def test_no_runner_skips_with_exit_zero_and_require_runner_fails(self):
        with tempfile.TemporaryDirectory() as tmp, \
                mock.patch.object(gate, "PLAYTEST_HOME", Path(tmp)), \
                mock.patch.object(gate, "ROOT", Path(tmp)), \
                mock.patch.dict(os.environ, {gate.RUNNER_ENV: ""}):
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(gate.main(["--no-build"]), 0)
            self.assertIn("SKIP", out.getvalue())
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(gate.main(["--no-build", "--require-runner"]), 2)


if __name__ == "__main__":
    unittest.main()
