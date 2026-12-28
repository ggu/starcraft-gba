# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline campaign navigation against the staged native launch inventory.

The inventory identifies missions and maps. It contains no native pixels.
The host independently checks the presented RGB555 samples against local art.
"""
import hashlib
import json
import subprocess

from sc64_parity_content import MISSIONS, PROFILE_BY_RACE


def check_launches(data):
    records = json.loads(data)
    expected = {label: chk for _, label, chk in MISSIONS}
    if not isinstance(records, list) or len(records) != len(expected):
        raise ValueError('expected all 30 N64 campaign captures')
    for record in records:
        label = record['mission']
        census = record['census']
        if label not in expected:
            raise ValueError(f'unexpected or duplicate mission {label}')
        if (record['capture_ok'] is not True or census['capture_ok'] is not True or
                census['verification_problems'] or census['mission'] != label or
                census['chk'] != expected.pop(label) or census['n64_rows'] <= 0):
            raise ValueError(f'{label}: invalid N64 launch evidence')


def run(path, binaries, broken, require_full=False):
    result = {'id': 'menu', 'status': 'ERROR', 'rows': [], 'launches': []}
    try:
        data = path.read_bytes()
        result['launch_sha256'] = hashlib.sha256(data).hexdigest()
        check_launches(data)
        for mission, label, chk in MISSIONS:
            profile = PROFILE_BY_RACE[label[0]]
            if profile in broken:
                raise ValueError(f'{profile}: {broken[profile]}')
            # Each selection starts with a cold HOME and the ordinary button path.
            cmd = [str(binaries / f'{profile}-fast-trace'), '--menu', label[1:]]
            proc = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
            if proc.returncode:
                raise ValueError(f'{label}: exit {proc.returncode} {proc.stderr[-300:].strip()}')
            fields = proc.stdout.split()
            if len(fields) != 2 or fields[0] != str(mission) or fields[1] not in ('animated', 'still'):
                raise ValueError(f'{label}: expected catalog id {mission}, got {proc.stdout[:100]!r}')
            if require_full and fields[1] != 'animated':
                raise ValueError(f'{label}: full menu art required, got {fields[1]}')
            result['launches'].append({'mission': label, 'chk': chk, 'profile': profile, 'art': fields[1]})
    except (ValueError, KeyError, TypeError, OSError, subprocess.TimeoutExpired) as error:
        result['why'] = str(error)
    else:
        result['status'] = 'RUN'
    return result
