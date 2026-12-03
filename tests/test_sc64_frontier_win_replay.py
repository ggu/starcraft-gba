# SPDX-License-Identifier: GPL-3.0-or-later
import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from frontier_win_replay import (
    CARTRIDGES, KEY_A, SCREEN_PAUSE, SCREEN_PLAY, SCREEN_RESULT, SCREEN_TITLE,
    SETUP_UPDATE, ReplayPacing, case_inputs,
)


class FrontierWinReplayTests(unittest.TestCase):
    def test_pacing_counts_play_only_and_wraps_unsigned_epochs(self):
        pacing = ReplayPacing("win", 15)
        for observation in (
            (12, SCREEN_TITLE, 0, 0xfffffff8),
            (13, SCREEN_TITLE, 0, 0xfffffffa),
            (14, SCREEN_PLAY, 1, 0xfffffffc),
            (15, SCREEN_PLAY, 2, 0xfffffffe),
            (16, SCREEN_PLAY, 3, 0),
            (17, SCREEN_PAUSE, 3, 2),
            (18, SCREEN_PLAY, 3, 4),
            (19, SCREEN_PLAY, 4, 7),
            (20, SCREEN_RESULT, 5, 9),
            (21, SCREEN_RESULT, 5, 11),
        ):
            pacing.observe(*observation)
        self.assertEqual(pacing.summary(), {
            "checked_from_update": 12, "after_update": 15, "live_updates": 3,
            "vblank_histogram": {2: 2, 3: 1}, "late_updates": 1, "no_restarts": True,
        })

    def test_pacing_rejects_restarts_even_before_setup(self):
        for before, after, frame, error in (
            (SCREEN_PLAY, SCREEN_TITLE, 40, "returned to title"),
            (SCREEN_PLAY, SCREEN_PLAY, 0, "world frame decreased"),
            (SCREEN_PAUSE, SCREEN_PLAY, 0, "world frame decreased"),
            (SCREEN_RESULT, SCREEN_PLAY, 40, "left the result screen"),
            (SCREEN_RESULT, SCREEN_PAUSE, 40, "left the result screen"),
        ):
            with self.subTest(before=before, after=after):
                pacing = ReplayPacing("win", 100)
                pacing.observe(58, before, 40, 114)
                with self.assertRaisesRegex(RuntimeError, error + ".*input 59"):
                    pacing.observe(59, after, frame, 116)

    @classmethod
    def setUpClass(cls):
        cls.cases = json.loads((ROOT / "tests/frontier_win_inputs.json").read_text())

    def test_foundry_keeps_original_tapes_and_checkpoints(self):
        for case in self.cases:
            with self.subTest(case=case["name"]):
                self.assertEqual(case_inputs(case, "foundry"), (
                    [tuple(edge) for edge in case["button_edges"]], SETUP_UPDATE, case["end"]
                ))

    def test_translated_title_keeps_field_edges_and_checkpoints_aligned(self):
        for case in self.cases:
            original = case["button_edges"]
            start = next(i for i, (_, mask) in enumerate(original) if mask == KEY_A)
            old_launch = original[start][0]
            for cart in CARTRIDGES[1:]:
                with self.subTest(case=case["name"], cartridge=cart):
                    edges, setup, end = case_inputs(case, cart)
                    launch = next(i for i, (_, mask) in enumerate(edges) if mask == KEY_A)
                    shift = edges[launch][0] - old_launch
                    self.assertEqual(edges[launch - 1], (edges[launch][0] - 1, 0))
                    self.assertEqual([(tick - shift, mask) for tick, mask in edges[launch:]],
                                     [tuple(edge) for edge in original[start:]])
                    self.assertEqual((setup - shift, end - shift), (SETUP_UPDATE, case["end"]))
