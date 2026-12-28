# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic title strips and launch inventories, no private inputs."""
import contextlib
import io
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import sc64_campaign_menu as art
import sc64_parity as parity
import sc64_parity_menu as menu


def strip(rows):
    # One six-pixel scanline per frame. The row address is self-relative.
    header = bytearray(b'\x10\x03\0\x08' + bytes(12) + struct.pack('>I', len(rows)))
    body = bytearray()
    for row in rows:
        header += struct.pack('>IHHI', 0, 6, 1, 4+12*len(rows)+len(body))
        body += struct.pack('>I', 4) + row
    return header + b'\0\x16' + body


class TitleArtTests(unittest.TestCase):
    def test_keeps_omitted_deltas_and_erases(self):
        bank = strip([bytes([0xc3, 1, 0x81, 1, 2, 3, 128]),
                      bytes([0x81, 0, 255, 0x81, 0, 5, 128]), bytes([0, 6, 128])])
        rgba, size, count = art.sequence(bank, [(i, 0, 0, 255) for i in range(256)], 1, 2, 100)
        self.assertEqual((size, count), ((6, 1), 2))
        self.assertEqual(list(rgba[::4]), [1, 1, 1, 0, 2, 3, 6, 0, 1, 5, 2, 3])
        self.assertEqual(rgba[7*4+3], 0)

    def test_invalid_strip(self):
        for row in [b'\x87\x80', b'\xc7\x01\x80', b'\x02\x01\x80', b'\x81', b'']:
            with self.subTest(row=row), self.assertRaises(ValueError):
                art.decode_frame(strip([row]), 0)
        for bad in [b'', bytes(45), strip([b'\x80'])[:32]]:
            with self.assertRaises(ValueError):
                art.decode_frame(bad, 0)

    def test_shaded_font_keeps_clear_pixels_and_shadow(self):
        glyph = art.fonts.FontGlyph(2, 2, 0, 0, bytes([1, 7, 4, 1]), 3)
        pixels = art.engraved(glyph, 37)
        self.assertEqual(list(pixels[:9]), [248, 0, 0, 251, 249, 0, 0, 37, 37])
        self.assertEqual(list(pixels[9:]), [252, 0, 0, 255, 253, 0, 0, 37, 37])

    def test_green_key_and_transparent_pixels(self):
        rgba = bytes([0, 255, 0, 255, 11, 12, 13, 0, 11, 12, 13, 255])
        self.assertEqual(art.keyed(rgba, [(11, 12, 13)]*224), bytes([0, 0, 32]))


class MenuLaunchTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.home = Path(self.tmp.name)
        self.path = self.home / 'fieldmap' / 'launches.json'
        self.path.parent.mkdir()
        self.rows = [dict(mission=label, capture_ok=True, census=dict(
            mission=label, capture_ok=True, verification_problems=[], n64_rows=1, chk=chk))
            for _, label, chk in menu.MISSIONS]
        self.path.write_text(json.dumps(self.rows[::-1]))

    def test_bad_evidence(self):
        for rows in [self.rows[:-1], self.rows[:-1]+self.rows[:1]]:
            with self.assertRaises(ValueError):
                menu.check_launches(json.dumps(rows))
        for key, value in [('verification_problems', ['bad']), ('n64_rows', 0),
                           ('capture_ok', False), ('mission', 'T3'), ('chk', '008/FFF')]:
            altered = json.loads(self.path.read_text())
            altered[4]['census'][key] = value
            with self.assertRaises(ValueError):
                menu.check_launches(json.dumps(altered))

    def test_offline_cold_routes(self):
        commands = {(profile+'-fast-trace', label[1:]): mission
                    for mission, label, _ in menu.MISSIONS
                    for profile in [menu.PROFILE_BY_RACE[label[0]]]}

        def cold(cmd, **kwargs):
            self.assertEqual(cmd[1], '--menu')
            return subprocess.CompletedProcess(cmd, 0, f'{commands.pop((Path(cmd[0]).name, cmd[2]))} animated')

        with mock.patch.object(subprocess, 'run', side_effect=cold):
            result = menu.run(self.path, self.home, {})
        self.assertFalse(commands)
        self.assertEqual(result['status'], 'RUN')
        self.assertEqual(parity.scorecard([result], self.home, [])[1], {'MENU': 30})

    def test_full_menu_rejects_still_fallback(self):
        first = menu.MISSIONS[0][0]
        with mock.patch.object(subprocess, 'run', return_value=subprocess.CompletedProcess([], 0, f'{first} still')):
            bad = menu.run(self.path, self.home, {}, require_full=True)
        self.assertEqual(bad['status'], 'ERROR')
        self.assertIn('full menu art required', bad['why'])

    def test_wrong_launch_and_missing_captures_fail_closed(self):
        with mock.patch.object(subprocess, 'run', return_value=subprocess.CompletedProcess([], 0, '99 animated')):
            bad = menu.run(self.path, self.home, {})
        self.assertEqual(parity.exit_code([bad], {}, True, accept=True), 1)
        self.path.unlink()
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(parity.main(['--home', str(self.home), '--only', 'menu', '--no-build']), 1)
