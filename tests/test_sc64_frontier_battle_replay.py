# SPDX-License-Identifier: GPL-3.0-or-later
import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from frontier_battle_replay import summarize, validate_window


class FrontierBattleReplayTests(unittest.TestCase):
    def test_rejects_inverted_windows_and_impossible_density(self):
        fixture = ROOT / "tests/frontier_battle_inputs/stone-gardens-bulwark-near-capacity.json"
        case = json.loads(fixture.read_text())
        validate_window(case, 96)
        self.assertEqual(case["game_tick"] - case["first_game_tick"] + 1, 600)
        for override in ({"from_update": case["end"] + 1}, {"first_game_tick": 0}, {"minimum_live": 97}):
            with self.subTest(override=override), self.assertRaises(ValueError):
                validate_window({**case, **override}, 96)

    def test_counts_presentations_separately_from_distinct_game_ticks(self):
        samples = [
            {"frame": 18, "live": 92, "selected": 3, "cooldown_increases": 0, "camx": 1, "camy": 2, "vblanks": 2},
            {"frame": 18, "live": 92, "selected": 3, "cooldown_increases": 0, "camx": 2, "camy": 2, "vblanks": 3},
            {"frame": 19, "live": 95, "selected": 4, "cooldown_increases": 2, "camx": 2, "camy": 2, "vblanks": 2},
        ]
        self.assertEqual(summarize(samples), {
            "input_updates": 3, "game_frames": 2, "minimum_live": 92, "maximum_live": 95,
            "mean_live": 93, "maximum_selected": 4, "cooldown_increases": 2,
            "camera_positions": 2, "vblank_histogram": {2: 2, 3: 1}, "late_updates": 1,
        })
