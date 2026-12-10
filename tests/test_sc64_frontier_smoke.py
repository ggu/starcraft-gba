# SPDX-License-Identifier: GPL-3.0-or-later
"""Host checks for the Frontier headless smoke tool; no emulator is started."""
import contextlib
import io
import os
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest import mock
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import frontier_smoke as smoke  # noqa: E402


def executable(path, text):
    path.write_text(text)
    path.chmod(0o755)
    return path


class FrontierSmokeTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_runner_order_is_flag_then_environment_then_defaults(self):
        flag = executable(self.dir / "flag", "#!/bin/sh\n")
        env_runner = executable(self.dir / "env", "#!/bin/sh\n")
        data = self.dir / "data"
        default = executable((data / "starcraft-playtest").mkdir(parents=True) or
                             data / "starcraft-playtest/sc64-headless-replay", "#!/bin/sh\n")
        env = {"SC64_HEADLESS_RUNNER": str(env_runner), "XDG_DATA_HOME": str(data)}
        self.assertEqual(smoke.find_runner(str(flag), env), (flag, "--runner"))
        self.assertEqual(smoke.find_runner(None, env), (env_runner, "SC64_HEADLESS_RUNNER"))
        with mock.patch.object(smoke, "ROOT", self.dir):
            self.assertEqual(smoke.find_runner(None, {"XDG_DATA_HOME": str(data)}),
                             (default, "default location"))
            runner, reason = smoke.find_runner(None, {"XDG_DATA_HOME": str(self.dir / "none")})
        self.assertIsNone(runner)
        self.assertIn("SC64_HEADLESS_RUNNER", reason)

    def test_named_runner_that_is_missing_is_not_replaced_by_a_default(self):
        runner, reason = smoke.find_runner(None, {"SC64_HEADLESS_RUNNER": str(self.dir / "missing")})
        self.assertIsNone(runner)
        self.assertIn("does not name an executable", reason)

    def test_skips_quickly_without_a_runner(self):
        out = io.StringIO()
        with mock.patch.dict(os.environ, {"SC64_HEADLESS_RUNNER": ""}), \
                mock.patch.object(smoke, "default_runners", return_value=[]), \
                contextlib.redirect_stdout(out):
            self.assertEqual(smoke.main(["--no-build"]), 0)
            self.assertEqual(smoke.main(["--no-build", "--require-runner"]), 2)
        self.assertTrue(out.getvalue().startswith("SKIP frontier smoke: no headless runner"))

    def test_button_names_and_last_inputs(self):
        self.assertEqual(smoke.buttons(0), "none")
        self.assertEqual(smoke.buttons(1 | 32 | 256), "A+LEFT+R")
        edges = [(12, 128), (13, 0), (18, 1), (19, 0), (40, 352)]
        self.assertEqual(smoke.last_inputs(edges, 19), [(12, 128), (13, 0), (18, 1)])
        self.assertEqual(smoke.last_inputs(edges, 100, 2), [(19, 0), (40, 352)])

    def test_ppm_frame_becomes_a_readable_png(self):
        pixels = bytearray(240 * 160 * 3)
        pixels[0:3] = b"\x10\x20\x30"
        ppm = self.dir / "frame.ppm"
        ppm.write_bytes(b"P6\n240 160\n255\n" + bytes(pixels))
        data = smoke.ppm_to_png(ppm, self.dir / "frame.png").read_bytes()
        self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack(">II", data[16:24]), (240, 160))
        idat = data.index(b"IDAT")
        size = struct.unpack(">I", data[idat - 4:idat])[0]
        raw = zlib.decompress(data[idat + 4:idat + 4 + size])
        self.assertEqual(raw[:4], b"\x00\x10\x20\x30")
        ppm.write_bytes(b"P6\n256 160\n255\n" + bytes(pixels))
        with self.assertRaisesRegex(ValueError, "240x160"):
            smoke.ppm_to_png(ppm, self.dir / "bad.png")

    def test_probe_tells_old_runners_from_framebuffer_runners(self):
        rom = self.dir / "rom.gba"
        rom.write_bytes(b"\0" * 192)
        old = executable(self.dir / "old", "#!/bin/sh\nexit 2\n")
        new = executable(self.dir / "new", '#!/bin/sh\n[ "$3" = --frame-output ] || exit 2\n'
                         'echo READY\nread line\n[ "$line" = q ]\n')
        self.assertFalse(smoke.probe_frame_support(old, rom, self.dir / "a"))
        self.assertTrue(smoke.probe_frame_support(new, rom, self.dir / "b"))
        self.assertFalse((self.dir / "b/probe-frame.ppm").exists())


if __name__ == "__main__":
    unittest.main()
