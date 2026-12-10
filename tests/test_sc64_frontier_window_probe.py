# SPDX-License-Identifier: GPL-3.0-or-later
"""Emulator-free checks of the Frontier window probe generator."""
import hashlib
import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import frontier_window_probe as probe  # noqa: E402


def window(edges, first=500, end=520, warm=None):
    tape = {"name": "synthetic", "map": 0, "player": 0, "cpu": [1, 2], "button_edges": edges,
            "from_update": first, "end": end, "first_game_tick": 400, "game_tick": 419,
            "minimum_live": 1}
    entry = {"name": "synthetic", "first_game_tick": 401, "last_game_tick": 420,
             "bench": {"name": "synthetic", "from_update": first, "end": end, "load": "test"},
             "tape": tape, "tape_path": "tests/x.json"}
    if warm:
        entry["warm"] = warm
    return entry


EDGES = [[3, 1], [4, 0], [300, 64], [302, 0], [430, 2], [431, 0], [505, 16], [507, 0], [600, 1]]


class WindowProbeTest(unittest.TestCase):
    def test_spec_names_existing_benchmarks(self):
        spec, windows = probe.load_spec()
        self.assertTrue({"full-melee", "combat-effects", "mass-move"} <= set(windows))
        for name, w in windows.items():
            first, end = probe.window_range(w)
            self.assertLess(first, end, name)
            self.assertLessEqual(w["first_game_tick"], w["last_game_tick"])
            if "warm" in w:
                edges, _, _ = probe.win.case_inputs(w["tape"], "foundry")
                self.assertTrue(probe.save_point_ok(edges, w["warm"]["save_update"]), name)
                self.assertLess(w["warm"]["save_update"], first)

    def test_window_range_matches_benchmark_observations(self):
        # frontier_dense_bench.py observes completed updates from_update..end,
        # that is 0-based inputs from_update - 1 .. end - 1.
        self.assertEqual(probe.window_range(window(EDGES)), (499, 520))

    def test_cold_events_stop_at_window_end(self):
        events, first, end = probe.probe_events(window(EDGES))
        self.assertEqual((first, end), (499, 520))
        self.assertEqual(events[-1], (507, 0))
        self.assertTrue(all(t < 520 for t, _ in events))

    def test_save_point_skips_held_buttons_and_b(self):
        edges = [tuple(e) for e in EDGES]
        self.assertFalse(probe.save_point_ok(edges, 301))   # a button is held
        self.assertFalse(probe.save_point_ok(edges, 430))   # B pressed on the first warm input
        self.assertFalse(probe.save_point_ok(edges, 432))   # an edge on the last saved input
        self.assertTrue(probe.save_point_ok(edges, 433))
        self.assertEqual(probe.choose_save_update(edges, 499, 60), 439)

    def test_warm_events_replay_the_same_inputs(self):
        w = window(EDGES)
        edges = [tuple(e) for e in EDGES]
        events, first, end = probe.probe_events(w, save_update=433)
        self.assertEqual(events[:2], [(0, probe.KEY_B), (1, 0)])
        self.assertEqual((first, end), (499 - 433 + 1, 520 - 433 + 1))
        # Warm input j plays cold input 433 - 1 + j.
        for j in range(1, end):
            held = next(k for t, k in reversed(events) if t <= j)
            self.assertEqual(held, probe.held_at(edges, 433 - 1 + j), j)
        with self.assertRaises(ValueError):
            probe.probe_events(w, save_update=301)

    def test_menu_row_correction(self):
        # The full-melee pattern: B opens the menu on its last row (3 cold, 0
        # after Continue), Up twice, then A. The warm tape needs one Down.
        edges = [(200, 0), (350, 256), (351, 0), (353, 2), (354, 0), (356, 64), (357, 0),
                 (359, 64), (360, 0), (362, 1), (363, 0), (370, 2), (371, 0), (373, 1), (374, 0)]
        fixed = probe.correct_menu_row(edges, 300, 400, 3)
        held = lambda e, t: probe.held_at(e, t)
        self.assertEqual([t for t in range(353, 362) if held(fixed, t) & probe.KEY_DOWN], [356])
        self.assertFalse(any(held(fixed, t) & probe.KEY_UP for t in range(300, 400)))
        for t in list(range(300, 353)) + list(range(362, 400)):
            self.assertEqual(held(fixed, t), held(edges, t), t)
        self.assertEqual(probe.correct_menu_row(edges, 300, 400, 0), edges)
        # Row 2 is the cold result of 3 - 1: three Downs would be needed from 0 with
        # one Up in the tape, so (3 + -2) = 1 Down; with menu_last 7, five Downs.
        with self.assertRaises(ValueError):
            probe.correct_menu_row(edges, 300, 400, 7)
        two = probe.correct_menu_row(edges, 300, 400, 4)
        self.assertEqual([t for t in range(353, 362) if held(two, t) & probe.KEY_DOWN and
                          not held(two, t - 1) & probe.KEY_DOWN], [356, 359])

    def test_generate_pins_save_and_tag(self):
        save = bytes(range(256)) * 128
        w = window(EDGES, warm={"save_update": 433, "save_sha256": hashlib.sha256(save).hexdigest()})
        text = probe.generate(w, "abc1234 opt", save)
        self.assertIn('frontier_probe_tag[] = "ABC1234 OPT";', text)
        self.assertIn('frontier_probe_window[] = "SYNTHETIC";', text)
        self.assertIn("frontier_pacing_resume = 1;", text)
        self.assertIn("frontier_pacing_first_tick = 401;", text)
        self.assertIn("0xfe, 0xff,", text)
        with self.assertRaises(ValueError):
            probe.generate(w, "abc1234 opt", b"\0" * 32768)
        with self.assertRaises(ValueError):
            probe.generate(w, "lower~case", None)
        cold = probe.generate(w, "abc1234 OPT")
        self.assertIn("u8 frontier_pacing_save[32768];", cold)
        self.assertIn("frontier_pacing_end = 520;", cold)
        self.assertIn("frontier_probe_loops = 1;", cold)
        self.assertIn("frontier_probe_loops = 30;", probe.generate(w, "abc1234 EW1", loops=30))
        with self.assertRaises(ValueError):
            probe.generate(w, "abc1234 EW1", loops=0)

    def test_world_table_and_hash(self):
        zero = probe.world_source()
        self.assertEqual(zero.count("{0x00000000u, 0u}"), len(probe.WORLD_SYMBOLS))
        filled = probe.world_source([(0x02000000 + 16 * i, 4) for i in range(len(probe.WORLD_SYMBOLS))])
        self.assertIn("{0x02000010u, 4u}, /* u */", filled)
        with self.assertRaises(ValueError):
            probe.world_source([(0, 0)])
        # FNV-1a reference values.
        self.assertEqual(probe.world_hash([b""]), "811C9DC5")
        self.assertEqual(probe.world_hash([b"a"]), "E40C292C")
        self.assertEqual(probe.world_hash([b"fo", b"obar"]), "BF9CF968")

    def test_decode_soak(self):
        words = [probe.SOAK_MAGIC, 30, 30, 0x184CC828, 0x184CC828, 0, 0, 2, (1 << 32) - 5, 7, 0]
        h = 2166136261
        for w in words:
            h = ((h ^ w) * 16777619) & 0xffffffff
        raw = b"".join(w.to_bytes(4, "little") for w in words + [h])
        s = probe.decode_soak(raw)
        self.assertTrue(s["valid"])
        self.assertEqual((s["loops"], s["same"], s["slack_min"], s["first_state"]), (30, 30, -5, "184CC828"))
        self.assertFalse(probe.decode_soak(raw[:-4] + b"\0\0\0\0")["valid"])

    def test_decode_result(self):
        words = [1, 201, 200, 404, 196, 4, 0, 3, (1 << 32) - 40, 200 * 400, 0, 23794, 23994, 0x184CC828, 1]
        r = probe.decode_result(words)
        self.assertEqual(r["state"], "184CC828")
        self.assertIsNone(probe.decode_result(words[:14] + [0])["state"])
        self.assertEqual(r["slack_min"], -40)
        self.assertEqual(r["updates_per_second"], 29.57)
        self.assertEqual(r["slack_mean"], 56.0)
        self.assertEqual(r["faults"], [])
        self.assertEqual(probe.decode_result(words[:10] + [6] + words[11:])["faults"],
                         [probe.FAULTS[2], probe.FAULTS[4]])

    def test_bench_expectation(self):
        result = {"summary": {"updates": 201, "game_frames": [23794, 23994]},
                  "frame": {"vblanks_per_presented_update": {"2": 196, "3": 4}}}
        e = probe.bench_expectation(result)
        self.assertEqual((e["intervals"], e["vblanks"], e["at2"], e["at3"], e["at4"], e["longest"]),
                         (200, 404, 196, 4, 0, 3))

    def test_overlay_lists_tracked_files(self):
        for rel in probe.OVERLAY:
            self.assertTrue((ROOT / rel).is_file(), rel)
        json.loads((ROOT / "tests/frontier_window_probes.json").read_text())


if __name__ == "__main__":
    unittest.main()
