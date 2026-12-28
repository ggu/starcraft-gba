#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""N64 parity comparator and developer loop (`./dev parity`).

Runs the ROM-table differ (tools/sc64_parity_tables.py) and every scenario
that has a golden file under $SC64_PARITY_HOME/golden, in parallel. Each
scenario runs its GBA host binary (build/parity/<profile>-fast-trace, from
mk/parity/Makefile) with the parameters its golden file gives, measures the
trace with the same code that measured the N64 capture
(tools/sc64_parity_metrics.py), and judges every observation:

  PASS        inside the N64 band
  KNOWN       outside the band, listed in the baseline, and not further out
              than the baseline recorded
  REGRESSION  outside the band and not in the baseline, or further out than
              the baseline recorded; fails the run
  STALE-GOLDEN  the golden was decoded against other definitions of the
              layout fields it reads (offsets, types, names; evidence and
              status edits do not count); fails the run until the golden is
              regenerated with tools/parity_decode.py golden, or reports with
              --allow-stale (recording work only)
  IMPROVED    in the baseline but now inside the band (notice)
  STALE       a baseline line whose observation no longer exists (notice)
  REPORT      a non-gating observation (never fails)
  SKIP        a scenario that could not run because private inputs are absent

`--accept` rewrites the baseline (tools/parity/baseline.json) from this run:
every gating observation outside its band becomes a KNOWN line with its GBA
value; IMPROVED and STALE lines are dropped. The baseline holds only GBA
values and verdict keys; N64 numbers stay in the private fixture home.

Frame offsets: a scenario whose spec lists frame_offsets (the skirmish
matches, whose outcomes the GBA's own one-frame noise moves) runs once per
offset, the engine's frame counter advanced that far after the launch (the
runner's --frame-offset), and is judged on the spread of its values. A line
is PASS (or IMPROVED) only when every offset is inside the band, and a
REGRESSION only when every offset is further out than every value the
baseline recorded (by more than the slack), or, with no baseline line, when
every offset is outside the band. Anything between is KNOWN: within the
GBA's noise of the baseline (a line with no baseline line yet gets one on
--accept). A new finite time where the baseline recorded another outcome at
that offset (a defeat where the human survived) is judged on its own: beyond
the band, every recorded value and the GBA's frame noise for checks of its
kind (the scenario's frame_noise), it is a REGRESSION whatever the other offsets kept. NEVER
compares as the frame after the run's reach (the scenario's never_time). Baseline lines of such scenarios keep the value at each offset
(gba_offsets, one finite number per offset); gba is offset 0's.

The scorecard prints, per observation, the first divergent source frame (for
checks with an N64 curve), the band, the GBA value and the provenance, then the
fixture-set hash: a SHA-256 over the golden files it judged against. A run
that skips everything while .local/sc64 exists exits non-zero, so a broken
private setup never reads as a pass.
"""
import argparse
import concurrent.futures
import concurrent.futures.process
import hashlib
import json
import math
import multiprocessing
import os
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'tools'))
import parity_decode  # noqa: E402
import sc64_parity_menu as menu  # noqa: E402
import sc64_parity_metrics as metrics  # noqa: E402

BASELINE = ROOT / 'tools' / 'parity' / 'baseline.json'
PARITY_DIR = ROOT / 'build' / 'parity'
FAILING = {'REGRESSION', 'STALE-GOLDEN'}
STALE_WHY = ('golden decoded against other definitions of the layout fields it reads; '
             'regenerate it with tools/parity_decode.py golden')


def default_home():
    env = os.environ.get('SC64_PARITY_HOME')
    if env:
        return pathlib.Path(env)
    out = subprocess.run(['git', '-C', str(ROOT), 'rev-parse', '--path-format=absolute', '--git-common-dir'],
                         capture_output=True, text=True)
    base = pathlib.Path(out.stdout.strip()).parent if out.returncode == 0 and out.stdout.strip() else ROOT
    return base / '.local' / 'parity'


# ---- GBA trace --------------------------------------------------------------

def gba_series(trace_path):
    """Normalise a sc64-parity-trace/1 file: last row per source frame, N64 pixels.

    Also kept, for the field-map checks: each unit slot's order changes
    (series['orders'][slot] = [(sf, engine order)]), stride phase and animation kind
    changes (series['walks'][slot] = [(sf, walk, anim)]) and the human fog sets
    (series['fog'] = {'cols', 'rows', 'keyframe': (sf, visible, explored), 'changes':
    [(sf, cell, visible, explored)]}, cells col + row * cols)."""
    units, hp, shield, etype, banks, frames = {}, {}, {}, {}, {}, []
    live = {}        # slot -> live engine owner: a unit that changed sides keeps its cartridge owner
    buildings = {}   # slot -> (owner, x, y in N64 px, hp, shields, max hp, engine type, cartridge type
    #                  or -1, under construction, live engine owner), for the labs' enemy checks
    # Every removal with the actor's last owner, position and hit points, read before its row is
    # dropped: a unit or building born and removed inside one source frame never shows in frames.
    hits = []        # (step, target, damage, source engine type, source owner): weapon hits as the damage
    #                  path saw them; target is a unit slot or max_units + a building slot
    max_units = None
    neutral = None   # the engine's NEUTRAL owner: named by traces whose emitter writes DA records
    applied = []     # (step, target, hp lost, shields lost, hp after, source engine type, source owner):
    #                  what each accepted hit applied (a rejected hit writes no DA record)
    removals = []    # (kind 'U' or 'B', step, slot, owner, x, y, hp at removal, max hp or None, last row's hp,
    #                  cartridge type (-1 when the row has none), engine type, step of the last row or None,
    #                  under construction at the last row or None)
    building_step = {}   # slot -> step of its last building row
    orders, walks, fog = {}, {}, {'cols': None, 'rows': None, 'keyframe': None, 'changes': []}
    keyframe = {}
    # Births and building rows with engine type ids, for the passive train and build lab
    # (the runner reports each profile's engine -> cartridge id maps).
    events = []
    step, complete = None, False

    def flush():
        if step is None:
            return
        sf = step * 4 // 5
        frame = {'sf': sf, 'step': step, 'units': dict(units), 'hp': dict(hp), 'shield': dict(shield),
                 'etype': dict(etype), 'live': dict(live), 'buildings': dict(buildings),
                 'banks': {o: (v, None) for o, v in banks.items()}}
        if frames and frames[-1]['sf'] == sf:
            frames[-1] = frame
        else:
            frames.append(frame)

    with open(trace_path) as handle:
        first = handle.readline()
        if not first.startswith('#sc64-parity-trace 1'):
            raise ValueError(f'{trace_path}: not a sc64-parity-trace/1 file')
        for line in handle:
            words = line.split()
            if not words:
                continue
            tag = words[0]
            if tag == 'S':
                flush()
                step = int(words[1])
            elif tag == 'U':
                # The cartridge's ids: raw_type, and raw_owner where the profile has one.
                slot, raw_type, owner, raw_owner = int(words[1]), int(words[3]), int(words[4]), int(words[5])
                x, y = int(words[6]), int(words[7])
                # A row with no cartridge owner: the engine's neutral reads as the cartridge's (11).
                units[slot] = (raw_type, raw_owner if raw_owner >= 0 else (11 if owner == neutral else owner), 2 * x, 2 * y)
                order = int(words[12]) if len(words) > 12 else None
                history = orders.setdefault(slot, [])
                if order is not None and (not history or history[-1][1] != order):
                    history.append(((step or 0) * 4 // 5, order))
                if len(words) > 23:
                    walk = (int(words[22]), int(words[23]))   # stride phase, animation kind
                    strides = walks.setdefault(slot, [])
                    if not strides or strides[-1][1:] != walk:
                        strides.append(((step or 0) * 4 // 5,) + walk)
                hp[slot] = float(int(words[8]))
                shield[slot] = float(max(0, int(words[10])))
                etype[slot] = int(words[2])   # engine type: the runner's unit_raw map gives its cartridge id
                live[slot] = owner
            elif tag == '-U':
                gone = units.get(int(words[1]))
                if gone is not None:
                    removals.append(('U', step, int(words[1]), gone[1], gone[2], gone[3], int(words[4]), None,
                                     hp.get(int(words[1])), gone[0], int(words[2]), None, None))
                units.pop(int(words[1]), None)
                hp.pop(int(words[1]), None)
                shield.pop(int(words[1]), None)
                etype.pop(int(words[1]), None)
                live.pop(int(words[1]), None)
            elif tag in ('OU', 'TU', 'OB', 'TB') and len(words) == 4:
                # An owner or type change in place: a slot refilled inside one engine step shows so.
                events.append((tag, step, int(words[1]), int(words[2]), int(words[3])))
            elif tag in ('+U', '+B', '-B'):
                events.append((tag, step, int(words[1]), int(words[2]), int(words[3])))
                if tag == '-B':
                    gone = buildings.pop(int(words[1]), None)
                    if gone is not None:
                        removals.append(('B', step, int(words[1]), gone[0], gone[1], gone[2],
                                         int(words[4]) if len(words) > 4 else gone[3], gone[5], gone[3],
                                         gone[7], int(words[2]), building_step.get(int(words[1])), gone[8]))
            elif tag == 'B':
                raw_owner = int(words[5])
                building_step[int(words[1])] = step
                buildings[int(words[1])] = (raw_owner if raw_owner >= 0 else (11 if int(words[4]) == neutral else int(words[4])),
                                            2 * int(words[6]), 2 * int(words[7]),
                                            int(words[8]), max(0, int(words[10])), int(words[9]),
                                            int(words[2]), int(words[3]), int(words[11]), int(words[4]))
                # slot, engine type, owner, under construction, queue count, queue progress, queue head
                events.append(('B', step, int(words[1]), int(words[2]), int(words[4]), int(words[11]),
                               int(words[14]), int(words[15]), int(words[16])))
            elif tag == 'DA' and len(words) == 7:
                applied.append((step,) + tuple(int(w) for w in words[1:]))
            elif tag == 'D' and len(words) == 5:
                hits.append((step, int(words[1]), int(words[2]), int(words[3]), int(words[4])))
            elif tag == 'H':
                fields = dict(w.split('=', 1) for w in words[1:] if '=' in w)
                if 'max_units' in fields:
                    max_units = int(fields['max_units'])
                if 'neutral' in fields:
                    neutral = int(fields['neutral'])
            elif tag == 'P':
                banks[int(words[1])] = int(words[2])
            elif tag in ('FV', 'FE') and len(words) == 4:
                cols, rows, bits = int(words[1]), int(words[2]), bytes.fromhex(words[3])
                cells = {c for c in range(cols * rows) if bits[c >> 3] >> (c & 7) & 1}
                fog['cols'], fog['rows'] = cols, rows
                keyframe[tag] = (step, cells)
                if tag == 'FE' and keyframe.get('FV', (None,))[0] == step:
                    # A new keyframe (first step, or a new map size) restarts the change list.
                    fog['keyframe'] = ((step or 0) * 4 // 5, keyframe['FV'][1], cells)
                    fog['changes'] = []
            elif tag == 'F' and len(words) == 4:
                fog['changes'].append(((step or 0) * 4 // 5, int(words[1]), int(words[2]), int(words[3])))
            elif tag == 'Z':
                fields = dict(w.split('=', 1) for w in words[1:] if '=' in w)
                complete = fields.get('overflow') == '0' and fields.get('write_errors') == '0'
    flush()
    if not complete:
        raise ValueError(f'{trace_path}: incomplete trace (no clean Z line)')
    return {'source': 'gba', 'scale': 2, 'frames': frames, 'orders': orders, 'walks': walks, 'fog': fog,
            'events': events, 'removals': removals, 'hits': hits, 'max_units': max_units,
            'applied': applied if neutral is not None else None}


def gba_command(scenario_id, golden, trace, frame_offset=0):
    """The runner command. Binary and runner scenario come from SCENARIOS, never
    from the golden file; the golden supplies only integers. frame_offset (one of
    the spec's frame_offsets) is passed to the match runner only when it is not 0,
    so offset 0 runs exactly the command of a single-run scenario."""
    spec = metrics.SCENARIOS[scenario_id]
    if frame_offset and (spec['runner'] != 'match' or frame_offset not in spec.get('frame_offsets', ())):
        raise ValueError(f'{scenario_id}: no frame offset {frame_offset} for runner {spec["runner"]}')
    params = golden['gba']
    binary = PARITY_DIR / f'{spec["profile"]}-fast-trace'
    if spec['runner'] == 'census':
        # A campaign opening: menu launch of one catalog mission, then input-free steps.
        return binary, [str(binary), '--scenario', 'census', '--mission', str(int(params['mission'])),
                        '--steps', str(int(params['steps'])), '--trace', str(trace), '--no-route-checks',
                        '--profile', spec['profile']]
    ints = [int(params['steps']), int(params['at_step'])]
    cmd = [str(binary), '--scenario', spec['runner'], '--steps', str(ints[0]), '--trace', str(trace),
           '--no-route-checks', '--profile', spec['profile'], '--at', str(ints[1])]
    for x, y in params.get('units', []):
        cmd += ['--unit', f'{int(x)},{int(y)}']
    if 'target' in params:
        cmd += ['--target', f'{int(params["target"][0])},{int(params["target"][1])}']
    if 'gba_args' in spec:
        cmd += spec['gba_args'](scenario_id, params, trace)
    if frame_offset:
        cmd += ['--frame-offset', str(int(frame_offset))]
    # Unit-class labs: the subject (an exact point, or a cartridge unit id) and timed orders,
    # passed only to the lab runners that take them.
    if not spec['runner'].startswith('lab-'):
        return binary, cmd
    if 'subject' in params:
        cmd += ['--subject', f'{int(params["subject"][0])},{int(params["subject"][1])}']
    if spec['runner'] == 'lab-mission':
        cmd += ['--mission', str(int(params['mission']))]
    if 'subject_raw' in params:
        cmd += ['--subject-raw', str(int(params['subject_raw']))]
    for entry in params.get('cmds', []):
        cmd += ['--cmd', ','.join(str(int(v)) for v in entry[:4])]
    return binary, cmd


# ---- judging ------------------------------------------------------------------

def outside(value, lo, hi):
    """How far a value lies outside [lo, hi]; 0 inside."""
    return lo - value if value < lo else value - hi if value > hi else 0


def first_divergence(n64, gba, tolerance):
    for k, (a, b) in enumerate(zip(n64, gba)):
        if abs(a - b) > tolerance:
            return k
    if len(gba) < len(n64):
        return len(gba)
    return None


def stale(obs, golden, layout):
    """True when the layout no longer decodes this observation's fields as the golden did:
    its per-field digest differs, or (goldens from before per-field digests) the whole layout
    changed."""
    if layout is None:
        return False
    want = obs.get('layout_fields_sha256')
    if any(k.startswith('pool.') for k in obs.get('layout_reads', []) + obs.get('layout_fields', [])) and \
            golden.get('bundle', {}).get('chain_format') != 2:
        return True   # extra-region decoding needs the chain that binds regions and table offsets
    if want is None or 'layout_reads' not in obs or (obs.get('gating') and 'layout_proven' not in obs):
        # Before per-field digests, or before they covered every read: the whole layout must match.
        return golden.get('layout_sha256') != layout.sha256
    return want != layout.fields_digest(obs.get('layout_reads', obs.get('layout_fields', [])))


def offset_label(offsets):
    return ', '.join(f'+{k}' for k in offsets)


def check_family(check):
    """A check's kind across players, types and checkpoints: build.first.Factory -> build.first,
    econ.gathered@8000 -> econ.gathered."""
    return 'build.first' if check.startswith('build.first.') else check.split('@')[0]


def judge(scenario_id, golden, values, curves, baseline, layout=None, allow_stale=False, more=(), cutoffs=None):
    """Rows for every observation of one golden. values are the GBA's (offset 0); more lists
    (frame offset, values) for the scenario's other frame offsets, judged as one spread; cutoffs,
    if given, the last source frame each offset's GBA measurement saw (offset 0 first)."""
    rows = []
    offsets = [0] + [k for k, _ in more]
    # The GBA's own frame noise per check family, calibrated once by the scenario (fixed, so no
    # accept elsewhere in the baseline can tighten or loosen it).
    noise = metrics.SCENARIOS.get(scenario_id, {}).get('frame_noise', {}) if more else {}
    revision = metrics.SCENARIOS.get(scenario_id, {}).get('decoder_revision', 1)
    if not golden.get('observations'):
        # A golden that checks nothing never passes quietly.
        return [{'key': f'{scenario_id}:golden:-', 'check': 'golden', 'subject': '-', 'n64': None, 'gba': None,
                 'provenance': '-', 'gating': False, 'n_runs': 0, 'tolerance': '-',
                 'verdict': 'REPORT' if allow_stale else 'STALE-GOLDEN', 'stale': True,
                 'why': 'the golden has no observations; ' + STALE_WHY}]
    if metrics.SCENARIOS.get(scenario_id, {}).get('require_gating') and \
            not any(obs['gating'] for obs in golden['observations']):
        # A lab whose golden holds report-only rows would pass without checking parity.
        return [{'key': f'{scenario_id}:golden:-', 'check': 'golden', 'subject': '-', 'n64': None, 'gba': None,
                 'provenance': '-', 'gating': True, 'n_runs': 0, 'tolerance': '-', 'verdict': 'REGRESSION',
                 'why': 'the golden has no gating check; re-record the lab'}]
    for obs in golden['observations']:
        gating = obs['gating']
        # A scenario with several subjects per check keys its values by (check, subject).
        def lookup(got):
            return got.get((obs['check'], obs['subject']), got.get(obs['check']))
        value = lookup(values)
        spread = [value] + [lookup(got) for _, got in more]
        unproven = []
        if gating and layout is not None:
            unproven = [k for k in obs.get('layout_proven', obs.get('layout_fields', [])) if layout.status(k) != 'proven']
            if layout.doc['unit_table'].get('status') != 'proven':
                unproven.append('unit_table')
        # A golden measured by an older revision of its scenario's decoder is stale too.
        old_decoder = golden.get('decoder_revision', 1) != revision
        if stale(obs, golden, layout) or unproven or old_decoder:
            key = f'{scenario_id}:{obs["check"]}:{obs["subject"]}'
            row = {'key': key, 'check': obs['check'], 'subject': obs['subject'], 'lo': obs['lo'], 'hi': obs['hi'],
                   'n64': obs['value'], 'gba': value, 'provenance': provenance(obs, golden),
                   'gating': False, 'n_runs': obs['n_runs'], 'tolerance': obs['tolerance']}
            # A stale golden fails unless recording work asks for it (--allow-stale); either way it never gates.
            # So does a gating check whose fields the layout no longer proves.
            row['verdict'] = 'REPORT' if allow_stale else 'STALE-GOLDEN'
            row['stale'] = True   # --accept refuses any run with a stale row, --allow-stale or not
            row['why'] = STALE_WHY + (f'; the layout no longer proves {", ".join(unproven)}' if unproven else '') + \
                (f'; measured by decoder revision {golden.get("decoder_revision", 1)}, the scenario is at {revision}'
                 if old_decoder else '') + (' (--allow-stale)' if allow_stale else '')
            rows.append(row)
            continue
        key = f'{scenario_id}:{obs["check"]}:{obs["subject"]}'
        row = {'key': key, 'check': obs['check'], 'subject': obs['subject'], 'lo': obs['lo'], 'hi': obs['hi'],
               'n64': obs['value'], 'gba': value, 'provenance': provenance(obs, golden), 'gating': obs['gating'],
               'n_runs': obs['n_runs'], 'tolerance': obs['tolerance'], 'tags': golden_tags(obs, golden)}
        if isinstance(value, float):
            row['gba'] = round(value, 4)
        if len(spread) > 1:
            row['gba_offsets'] = [round(v, 4) if isinstance(v, float) else v for v in spread]
            row['frame_offsets'] = offsets
        if any(v is None for v in spread):
            # A row with any offset unmeasured keeps its incomplete spread, so --accept refuses it
            # rather than recording the offsets that were measured.
            row['verdict'] = 'REGRESSION' if gating else 'REPORT'
            if all(v is None for v in spread):
                row['why'] = 'not measured on the GBA' if obs['value'] is not None else 'recorded on neither engine'
            else:
                row['why'] = 'not measured on the GBA at frame offset ' + \
                    offset_label(k for k, v in zip(offsets, spread) if v is None)
            rows.append(row)
            continue
        if obs['value'] is None or obs['lo'] is None or obs['hi'] is None:
            # An event only the GBA recorded (a report-only observation the N64 never saw) has no band.
            row['verdict'] = 'REGRESSION' if gating else 'REPORT'
            row['why'] = 'recorded on the GBA only; the N64 capture has no such event'
            rows.append(row)
            continue
        if obs['value'] and value not in metrics.MARKERS:
            row['ratio'] = round(value / obs['value'], 3)
        also_ok = obs.get('also_ok', ())
        # A marker or sentinel (absent event, off-target fight, skirmish NEVER and ENDED) is an
        # outcome, not a number. Numbers are compared with numbers; an outcome with a time (a
        # skirmish NEVER: not before the run's reach) is compared by that time.
        specials = set(metrics.MARKERS) | set(obs.get('sentinels', ()))
        hook = metrics.SCENARIOS.get(scenario_id, {}).get('never_time')
        never = hook(golden, obs) if hook else None     # (sentinel, the earliest time it stands for)
        # Each offset's own NEVER: not before that GBA run's last measured frame, when its trace ended
        # before the run's reach (an early end is gated by the result check, not by every timing).
        # Recorded baseline values keep the run's reach, or their own recorded cutoff (gba_cutoffs).
        own = [hook(golden, obs, (cutoffs or [])[i] if i < len(cutoffs or []) else None) if hook else None
               for i in range(len(spread))]

        def kind(v):
            return v if v in specials else 'number'

        def gap(v):
            # 0 for an outcome outside the numeric band that the N64 also showed (skirmish NEVER).
            return 0 if v in also_ok else outside(v, obs['lo'], obs['hi'])

        def time_gap(v, at=None, recorded=None):
            # The distance of an outcome by its time; None for one with no time (ENDED, a marker).
            # at: the spread index whose own NEVER time applies; recorded: the baseline index whose
            # recorded cutoff applies (neither: the run's reach).
            if v in also_ok:
                return 0
            if kind(v) == 'number':
                return outside(v, obs['lo'], obs['hi'])
            nv = own[at] if at is not None else base_own[recorded] if recorded is not None else never
            if nv is not None and v == nv[0]:
                # A lower bound on the time: it is no further out than the bound's distance past the
                # band, and none at all while the bound lies below the band's upper edge (a run that
                # ended early might still have seen it in the band).
                return max(0, nv[1] - obs['hi'])
            return None
        known = baseline.get(key)
        # A recorded NEVER accepted from a run cut short keeps that run's cutoff (gba_cutoffs): it
        # means "not before the frame after it", not "never through the whole window". Lines without
        # one (all before, and every full-length run) keep the run's reach.
        recorded_cutoffs = known.get('gba_cutoffs') if known is not None else None
        recorded_values = (known.get('gba_offsets', [known['gba']]) if known is not None else [])
        base_own = [hook(golden, obs, recorded_cutoffs[j]) if hook and recorded_cutoffs and j < len(recorded_cutoffs)
                    and recorded_cutoffs[j] is not None else never for j in range(len(recorded_values))]

        def gap_at(i, v):
            # A NEVER the band admits (an also_ok NEVER, or a band that is NEVER itself) counts as
            # inside it, for a line with a baseline line, only from a run that went far enough to show
            # the absence: past the band's lower edge, or for a NEVER band to the run's reach. One
            # cut short by an early defeat is neither inside nor shown outside (its time distance is
            # 0), so the line stays KNOWN rather than IMPROVED, and --accept keeps it. On a line with
            # no baseline line an admitted NEVER still passes, as before: the result check gates the
            # early end (sk-pvz-w0's GBA human falls 2,000 frames before the N64's, which would
            # otherwise turn 64 never-built types from PASS to KNOWN).
            if known is not None and own[i] is not None and v == own[i][0] and gap(v) == 0:
                needed = obs['lo'] if obs['lo'] not in specials else (never[1] - 1 if never else None)
                if needed is not None and own[i][1] - 1 < needed:
                    return needed - (own[i][1] - 1)   # frames short: never 0
            return gap(v)
        gaps = [gap_at(i, v) for i, v in enumerate(spread)]
        # What --accept records: an offset whose NEVER an early end cut short before its recorded
        # time could be seen (the run's last frame before that time, or before the reach for a
        # recorded NEVER) is inconclusive and keeps its recorded value; one that ran past the recorded
        # time without the event showed the move and records it.
        def recorded_at(i):
            if known is None:
                return None
            if 'gba_offsets' in known:
                return known['gba_offsets'][i] if len(known['gba_offsets']) == len(spread) else None
            return known['gba'] if i == 0 else None
        def recorded_bound(i):
            # The frame from which the recorded value at offset i was shown: its time, or for a recorded
            # NEVER the bound it stands for (its own cutoff, or the run's reach).
            r = recorded_at(i)
            if kind(r) == 'number':
                return r
            j = i if known is not None and 'gba_offsets' in known else 0
            nv = base_own[j] if j < len(base_own) else never
            return nv[1] if nv is not None and r == nv[0] else None
        inconclusive = [i for i, v in enumerate(spread) if own[i] is not None and never is not None and
                        v == own[i][0] and own[i][1] < never[1] and recorded_at(i) is not None and
                        recorded_bound(i) is not None and own[i][1] <= recorded_bound(i)]
        if 'gba_offsets' in row:
            if inconclusive:
                row['accept_offsets'] = [recorded_at(i) if i in inconclusive else r
                                         for i, r in enumerate(row['gba_offsets'])]
            # The cutoff each accepted NEVER stands for: the recorded one where the recorded value is
            # kept, this run's where its NEVER was cut short, none where it ran the whole window.
            accepted = row.get('accept_offsets', row['gba_offsets'])
            keep = (recorded_cutoffs if recorded_cutoffs and len(recorded_cutoffs) == len(spread) else
                    [None] * len(spread))
            cut = [keep[i] if i in inconclusive else
                   (cutoffs[i] if own[i] is not None and never is not None and v == own[i][0] and
                    own[i][1] < never[1] else None)
                   for i, v in enumerate(accepted)]
            if any(c is not None for c in cut):
                row['accept_cutoffs'] = cut
        every = ' at every frame offset' if len(spread) > 1 else ''
        # The slack is the measurement's own tolerance: a seed envelope (skirmish) keeps each seed's
        # band as seed_lo/seed_hi, and the N64's spread over seeds is no licence to move further out.
        seed_lo, seed_hi = obs.get('seed_lo', obs['lo']), obs.get('seed_hi', obs['hi'])
        if seed_lo in specials and seed_hi in specials:
            # A seed that never reached the event, in an envelope other seeds made finite: its own
            # band has no width, so the measurement's own tolerance is the slack.
            tolerance = metrics.SCENARIOS.get(scenario_id, {}).get('sentinel_slack')
            slack = max(tolerance(obs) if tolerance else 0, 1e-9)
        else:
            slack = max((seed_hi - seed_lo) / 2, 1e-9)
        # A band that is itself an outcome (the N64 never built the type: [NEVER, NEVER]) puts every
        # GBA time at the same wrong outcome: a frame earlier is not further out.
        outcome_band = obs['lo'] == obs['hi'] and obs['lo'] in specials
        if known is not None:
            base = known.get('gba_offsets', [known['gba']])
            was_times = [g for g in (time_gap(b, recorded=j) for j, b in enumerate(base)) if g is not None]
        else:
            # No baseline line: the line passed, so the band's outcomes (its own value, the allowed
            # outcomes, and a time wherever the band is finite) are what it recorded, at no distance.
            base = [obs['value']] + list(also_ok) + ([obs['lo']] if obs['lo'] not in specials else [])
            was_times = [0]
        was_kinds = {kind(b) for b in base}

        def changed(i, v):
            # The offset's outcome differs from the baseline's at the same offset, or (a single run's
            # line) from every outcome the baseline recorded.
            if known is not None and len(base) == len(spread):
                return kind(v) != kind(base[i])
            return kind(v) not in was_kinds
        # A new finite time where the baseline had another outcome at that offset (a defeat where
        # the human survived) is judged on its own: beyond the band, every recorded value and the
        # GBA's own frame noise for checks of its kind (the scenario's frame_noise), it is a
        # regression whatever the other offsets kept. NEVER
        # where a time was recorded only bounds the time from below (the run's reach), so it is
        # judged with the whole spread below.
        # Timings only (the scenario's never_time names them): a checkpoint count that an offset
        # reaches again after its match ended there stays under the spread comparison.
        allowance = noise.get(check_family(obs['check']), 0)
        # Only offsets the baseline recorded are evidence: a single run's line speaks for offset 0.
        recorded = len(spread) if known is None or 'gba_offsets' in known else len(base)
        jumps = [(k, v) for i, (k, v) in enumerate(zip(offsets, spread))
                 if never is not None and kind(v) == 'number' and i < recorded and changed(i, v) and not outcome_band
                 and was_times and time_gap(v, i) > max(was_times) + slack + allowance]
        # Offsets whose new outcome has no time to compare (ENDED, a marker), or a baseline without one.
        untimed = [v for i, v in enumerate(spread)
                   if kind(v) not in was_kinds and (time_gap(v, i) is None or not was_times)]
        if not gating:
            row['verdict'] = 'REPORT'
        elif max(gaps) == 0 and known is not None and inconclusive:
            # Inside the band, but an early end stopped a run before its recorded time: not an
            # improvement --accept could drop the line for; it keeps the recorded value there.
            row['verdict'] = 'KNOWN'
            row['baseline'] = known['gba']
            row['why'] = 'inside the band, but cut short by the human\'s defeat at frame offset ' + \
                offset_label(offsets[i] for i in inconclusive)
        elif max(gaps) == 0:
            row['verdict'] = 'IMPROVED' if known else 'PASS'
        elif jumps:
            row['verdict'] = 'REGRESSION'
            row['why'] = ('a new outcome ' + ', '.join(f'{fmt(v)}' + (f' at frame offset +{k}' if every else '')
                                                       for k, v in jumps) +
                          ' lies beyond the band and every recorded value (' +
                          (fmt_spread(base) if known is not None else 'none: the line passed') + ')')
        elif known is None:
            # A NEVER cut short below the band (the run ended first in the human's defeat) may yet
            # have come in it: not shown outside, though not shown inside either (no PASS).
            shown = [g if time_gap(v, i) is None else time_gap(v, i) for i, (v, g) in enumerate(zip(spread, gaps))]
            if min(shown) > 0:
                row['verdict'] = 'REGRESSION'
                row['why'] = 'outside the band and not in the baseline' + every
            else:
                # Inside the band at some offsets (the GBA's own noise reaches it), or cut short
                # before it. --accept records the line, so its spread is tracked from then on.
                row['verdict'] = 'KNOWN'
                out = [k for k, s_ in zip(offsets, shown) if s_]
                short = [k for k, g, s_ in zip(offsets, gaps, shown) if g and not s_]
                inside = [k for k, g in zip(offsets, gaps) if not g]
                row['why'] = ((f'outside the band at frame offset {offset_label(out)}' if out else
                               'outside the band at no offset') +
                              (f', inside at {offset_label(inside)} (GBA frame noise)' if inside else '') +
                              (f'; cut short by the human\'s defeat before it could show the band at '
                               f'{offset_label(short)}' if short else '') + '; no baseline line yet')
        elif outcome_band and all(kind(v) == 'number' for v in spread) and 'number' not in was_kinds:
            # A band that is an outcome (the N64 never made it), a baseline that recorded only that
            # outcome (runs cut short before the reach), and now a time at every offset: changed.
            row['verdict'] = 'REGRESSION'
            row['why'] = f'the outcome changed from the baseline ({fmt_spread(base)})' + every
        elif untimed and not {kind(v) for v in spread} & was_kinds and min(gaps) > 0:
            # (An offset now inside the band, a checkpoint the match reaches again, is not this.)
            # Every offset changed to or from an outcome with no time: changed at any distance.
            now, was = value, base[0]
            row['verdict'] = 'REGRESSION'
            if now in metrics.MARKERS or was in metrics.MARKERS:
                # An event the GBA now produces, or no longer produces, is never the known gap,
                # and neither is a fight with other enemies where the baseline recorded none.
                held = {metrics.ABSENT: 'no event', metrics.OFF_TARGET: 'a fight with other enemies',
                        metrics.REFUSED: 'a refused product'}.get(was, 'a measurement')
                row['why'] = {metrics.ABSENT: 'the event is absent on the GBA; the baseline holds ' + held,
                              metrics.OFF_TARGET: 'the GBA subject fought only other enemies; the baseline holds ' + held,
                              metrics.REFUSED: 'the GBA refused the product; the baseline holds ' + held}.get(
                    now, 'the baseline records the event as ' +
                    {metrics.ABSENT: 'absent', metrics.OFF_TARGET: 'a fight with other enemies',
                     metrics.REFUSED: 'refused'}.get(was, 'a measurement') +
                    ' on the GBA; it is now measured outside the band')
            else:
                row['why'] = f'the outcome changed from the baseline ({fmt_spread(base)})'
            row['why'] += every
        else:
            # Whole spread against whole spread, by numbers alone and by time (NEVER as the frame
            # after the run's reach): every offset further out than every recorded value. For a
            # timing the numbers are those of offsets that recorded a number (a time newly finite at
            # its offset replaced another outcome and is compared with it, by time); a checkpoint
            # count keeps every reading. Any number inside the band keeps the numbers KNOWN: the
            # noise still reaches the N64's value. In the time comparison a newly finite time brings
            # no measured spread of its own, so it must also clear the family's frame noise, as a
            # jump does.
            def margin(i, v):
                return slack + (allowance if never is not None and kind(v) == 'number' and changed(i, v) else 0)

            def beyond(now, was):
                return bool(now) and bool(was) and all(g > max(was) + m for g, m in now)
            # A timing whose outcome itself differed between offsets (a time at some, NEVER at others)
            # is as unstable as the GBA gets: its few numbers do not measure its noise, so they too
            # must clear the family's.
            unstable = never is not None and len({kind(b) for b in base}) > 1
            compared = [i for i, v in enumerate(spread)
                        if kind(v) == 'number' and (never is None or not changed(i, v))]
            numbers = not any(g == 0 for v, g in zip(spread, gaps) if kind(v) == 'number') and \
                beyond([(gaps[i], slack + (allowance if unstable else 0)) for i in compared],
                       [gap(b) for b in base if kind(b) == 'number'])
            timed = None not in [time_gap(v, i) for i, v in enumerate(spread)] and \
                beyond([(time_gap(v, i), margin(i, v)) for i, v in enumerate(spread)],
                       [g for g in (time_gap(b, recorded=j) if known is not None else time_gap(b)
                                    for j, b in enumerate(base)) if g is not None])
            if not outcome_band and (numbers or timed):
                row['verdict'] = 'REGRESSION'
                at = every if timed or len(compared) == len(spread) else \
                    f' at frame offset {offset_label(offsets[i] for i in compared)}'
                row['why'] = f'further outside the band than the baseline ({fmt_spread(base)})' + at
            else:
                row['verdict'] = 'KNOWN'
                row['baseline'] = known['gba']
                if 'gba_offsets' in known:
                    row['baseline_offsets'] = base
        for name, curve in golden.get('curves', {}).items():
            # A curve belongs to the checks it explains: arrival for the move, rate for income.
            explains = {'move.remaining': ('move.arrival_first', 'move.arrival_last'),
                        'income.gathered': ('income.rate', 'income.first_delivery')}.get(name, ())
            if 'explains' in curve:  # [[check, subject], ...], written with the curve
                explains = [c for c, subject in curve['explains'] if subject == obs['subject']]
            if obs['check'] in explains and name in curves:
                k = first_divergence(curve['n64'], curves[name], curve['tolerance'])
                if k is not None:
                    k *= curve.get('step', 1)  # curves sampled every `step` source frames
                row['first_divergent_frame'] = k
                row['curve'] = name
        rows.append(row)
    return rows


def golden_tags(obs, golden):
    """Tags an observation carries: its own and its bundle's (n64-staged: the captures wrote
    guest memory, owner decision 2026-11-26)."""
    return sorted(set(obs.get('tags', [])) | set(golden.get('tags', [])))


def provenance(obs, golden):
    tags = golden_tags(obs, golden)
    return obs['provenance'] + ''.join(f' {t}' for t in tags)


# Worker processes for the GBA runs and their measurement (pure Python, so threads would share
# one core); main() sets it. Without it (tests, direct calls) runs happen in the calling thread.
RUN_POOL = None


def run_gba(scenario_id, golden, keep, frame_offset=0):
    """One GBA run of a scenario at one frame offset, measured: {'measured', 'report', 'cmd'} or
    {'status': 'ERROR', 'why'}. A top-level function, so a worker process can run it."""
    spec = metrics.SCENARIOS[scenario_id]
    with tempfile.TemporaryDirectory(prefix=f'sc64-parity-{scenario_id}-') as temp:
        name = scenario_id + (f'+{frame_offset}' if frame_offset else '')
        trace = pathlib.Path(keep or temp) / f'{name}.trace'
        binary, cmd = gba_command(scenario_id, golden, trace, frame_offset)
        if not binary.exists():
            return {'status': 'ERROR', 'why': f'{binary} is missing; build it with make (mk/parity/Makefile)'}
        run = subprocess.run(cmd, capture_output=True, text=True)
        if run.returncode != 0:
            return {'status': 'ERROR', 'why': f'GBA run exited {run.returncode}: {run.stderr.strip()[-400:]}',
                    'command': cmd}
        report = json.loads(run.stdout.strip().splitlines()[-1])
        if frame_offset and report.get('match', {}).get('frame_offset') != frame_offset:
            return {'status': 'ERROR', 'why': f'the runner did not apply frame offset {frame_offset}', 'command': cmd}
        if 'gba_series' in spec:
            # Scenarios that stream their own trace (skirmish): measured inside the temporary
            # directory, which holds the trace the series reads lazily.
            series = spec['gba_series'](trace, report)
            measured, err = spec['measure_gba'](series, golden, report)
            return {'measured': measured, 'err': err, 'report': report, 'cmd': cmd}
        series = gba_series(trace)
        if 'parse_gba' in spec:
            # Scenarios that read more of the trace than the series keeps (buildings, hits).
            report['parsed'] = spec['parse_gba'](trace)
    report['movers'] = [int(x) for x in report.get('movers', [])] if isinstance(report.get('movers'), list) else []
    measured, err = spec['measure_gba'](series, golden, report)
    return {'measured': measured, 'err': err, 'report': report, 'cmd': cmd}


def run_scenario(scenario_id, golden_path, baseline, keep, allow_stale=False):
    raw = golden_path.read_bytes()
    golden = json.loads(raw)
    spec = metrics.SCENARIOS.get(scenario_id)
    result = {'id': scenario_id, 'golden': str(golden_path), 'golden_sha256': hashlib.sha256(raw).hexdigest()}
    if spec is None:
        return {**result, 'status': 'SKIP', 'why': 'no measurement code for this scenario id'}
    if not all(metrics.gba_boundary_ok(int(step)) for step in
               [golden['gba']['at_step']] + [entry[0] for entry in golden['gba'].get('cmds', [])]):
        return {**result, 'status': 'ERROR', 'why': f'GBA command step {golden["gba"]["at_step"]} shares a source frame '
                'with its pre-command step'}
    offsets = list(spec.get('frame_offsets', (0,)))
    if offsets[0] != 0 or len(set(offsets)) != len(offsets):
        return {**result, 'status': 'ERROR', 'why': f'frame offsets {offsets} must start at 0 and not repeat'}
    if RUN_POOL is None:
        runs = [run_gba(scenario_id, golden, keep, k) for k in offsets]
    else:
        try:
            jobs = {k: RUN_POOL.submit(run_gba, scenario_id, golden, keep, k) for k in offsets}
        except concurrent.futures.process.BrokenProcessPool as error:
            return {**result, 'status': 'ERROR', 'why': f'the GBA worker pool broke while this scenario submitted its runs: {error!r}'}
        runs = []
        for k, job in jobs.items():
            try:
                runs.append(job.result())
            except concurrent.futures.process.BrokenProcessPool as error:
                # A worker died (killed, out of memory): every pending run fails with it, so the
                # offset is not the cause. The scenario is an ERROR and the run exits 1.
                return {**result, 'status': 'ERROR', 'why': f'the GBA worker pool broke during this scenario: {error!r}'}
            except Exception as error:   # this run raised in its worker
                runs.append({'status': 'ERROR', 'why': f'GBA run failed in its worker: {error!r}'})
    for k, run in zip(offsets, runs):
        if run.get('status') == 'ERROR':
            at = f' (frame offset +{k})' if k else ''
            return {**result, **{key: v for key, v in run.items() if key != 'why'}, 'why': run['why'] + at}
        if run['err']:
            return {**result, 'status': 'ERROR', 'why': 'GBA measurement' + (f' at frame offset +{k}' if k else '') +
                    ': ' + run['err']}
    first = runs[0]
    more = [(k, run['measured']['values']) for k, run in zip(offsets[1:], runs[1:])]
    out = finish_scenario(scenario_id, golden, result, first['measured'], first['err'], baseline, first['report'],
                          first['cmd'], allow_stale, more, [run['measured'].get('cutoff') for run in runs])
    if more and out['status'] == 'RUN':
        out['frame_offsets'] = offsets
        out['gba_cpu_seconds'] = sum(run['report'].get('cpu_seconds') or 0 for run in runs)
        # --explain and --json: each offset's command, CPU time, measurements and first divergences.
        # gba_cpu_seconds above is the sum over the offsets; offset 0's measurements also stay at
        # the top level (gba_measured, command), as for a single run.
        out['offset_runs'] = [{'frame_offset': k, 'command': run['cmd'],
                               'gba_cpu_seconds': run['report'].get('cpu_seconds'),
                               'gba_measured': run['measured'].get('measured'),
                               'first_divergent_frames': curve_divergence(golden, run['measured'].get('curves', {}))}
                              for k, run in zip(offsets, runs)]
    return out


def curve_divergence(golden, curves):
    """{curve name: first divergent source frame or None} for the golden's curves a run measured."""
    out = {}
    for name, curve in golden.get('curves', {}).items():
        if name in curves:
            k = first_divergence(curve['n64'], curves[name], curve['tolerance'])
            out[name] = None if k is None else k * curve.get('step', 1)
    return out


def finish_scenario(scenario_id, golden, result, measured, err, baseline, report, cmd, allow_stale=False, more=(),
                    cutoffs=None):
    if err:
        return {**result, 'status': 'ERROR', 'why': 'GBA measurement: ' + err}
    layout = parity_decode.Layout()
    rows = judge(scenario_id, golden, measured['values'], measured.get('curves', {}), baseline, layout, allow_stale,
                 more, cutoffs)
    return {**result, 'status': 'RUN', 'rows': rows, 'gba_measured': measured.get('measured'),
            'gba_cpu_seconds': report.get('cpu_seconds'), 'command': cmd}


def build_binaries(goldens, extra_profiles=(), require_full_menu=False):
    """Build the GBA parity binaries the goldens name; {profile: error text or None}."""
    profiles = sorted(set(extra_profiles) | {metrics.SCENARIOS[g.stem]['profile'] for g in goldens if g.stem in metrics.SCENARIOS})
    if not profiles:
        return {}
    cmd = ['make', '-s']
    if require_full_menu:
        cmd.append('SC64_REQUIRE_FULL_MENU=1')
    descriptor = ROOT / '.local' / 'build' / 'z9-inputs' / 'z8-descriptor.json'
    if descriptor.exists():
        cmd.append(f'Z8_DESCRIPTOR={descriptor.relative_to(ROOT)}')  # as the Zerg Z10 ROM is built
    cmd += [f'build/parity/{p}-fast-trace' for p in profiles]
    run = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    if run.returncode == 0:
        return {p: None for p in profiles}
    # Never fall back to an older binary: every profile of a failed build is an error.
    errors = [line for line in (run.stdout + run.stderr).splitlines() if ' error: ' in line or 'Error ' in line]
    text = ('make failed: ' + ' | '.join(errors[-3:] or [(run.stderr or run.stdout).strip()[-300:]]))[-400:]
    return {p: text for p in profiles}


def run_tables(home):
    """The ROM-table differ: report-only scorecard lines (counts by class)."""
    # A private directory per invocation, so concurrent runs never share a report.
    home.mkdir(parents=True, exist_ok=True)
    out = pathlib.Path(tempfile.mkdtemp(prefix='tables-', dir=home))
    cmd = [sys.executable, str(ROOT / 'tools' / 'sc64_parity_tables.py'), '--out', str(out)]
    run = subprocess.run(cmd, capture_output=True, text=True)
    try:
        return tables_result(run, out)
    finally:
        for f in out.iterdir():
            f.unlink()
        out.rmdir()


def tables_result(run, out):
    if run.returncode != 0:
        return {'id': 'tables', 'status': 'ERROR', 'why': run.stderr.strip()[-400:]}
    if 'SKIP' in run.stderr and not (out / 'rom-table-diff.json').exists():
        return {'id': 'tables', 'status': 'SKIP', 'why': 'private ROM inputs absent'}
    doc = json.loads((out / 'rom-table-diff.json').read_text())
    counts = doc['counts']
    return {'id': 'tables', 'status': 'RUN', 'rows': [
        {'key': 'tables:diff:gameplay', 'check': 'tables.diff', 'subject': 'gameplay cells', 'gba': counts['total gameplay'],
         'provenance': 'rom-table', 'verdict': 'REPORT', 'gating': False},
        {'key': 'tables:diff:all', 'check': 'tables.diff', 'subject': 'all cells', 'gba': counts['total'],
         'provenance': 'rom-table', 'verdict': 'REPORT', 'gating': False},
        {'key': 'tables:absent', 'check': 'tables.absent', 'subject': 'ROM rows the engine lacks', 'gba': counts['absent'],
         'provenance': 'rom-table', 'verdict': 'REPORT', 'gating': False}]}


BASELINE_LIMIT = 1e9   # every GBA value (frames, minerals, counts, rates; NEVER is 999999) is far below


def finite_number(v):
    """A number a baseline line may hold: finite and within BASELINE_LIMIT, so no spread of them
    overflows."""
    if not isinstance(v, (int, float)) or isinstance(v, bool):
        return False
    try:
        return math.isfinite(v) and abs(v) <= BASELINE_LIMIT
    except OverflowError:   # an integer past the float range
        return False


def load_baseline(path):
    if not path.exists():
        return {}
    doc = json.loads(path.read_text())
    for line in doc.get('known', []):
        if not isinstance(line.get('key'), str) or len(line['key'].split(':', 2)) != 3 or \
                not all(line['key'].split(':', 2)):
            raise SystemExit(f'{path}: baseline line {line.get("key")!r} is not scenario:check:subject')
        if not finite_number(line.get('gba')):
            raise SystemExit(f'{path}: baseline line {line.get("key")!r} has no finite numeric GBA value')
        if 'gba_offsets' in line:
            # One finite value per frame offset its scenario runs, offset 0 first and equal to gba.
            # A line without gba_offsets (a single run's) stays valid.
            spread = line['gba_offsets']
            scenario = str(line.get('key', '')).split(':')[0]
            # A scenario this checkout does not know keeps its line (write_baseline preserves the lines
            # of scenarios that did not run); its offset count cannot be checked here.
            want = metrics.SCENARIOS[scenario].get('frame_offsets') if scenario in metrics.SCENARIOS else \
                (spread if isinstance(spread, list) else None)
            if not want or not isinstance(spread, list) or len(spread) != len(want) or \
                    not all(finite_number(v) for v in spread) or spread[0] != line['gba']:
                raise SystemExit(f'{path}: baseline line {line.get("key")!r} has malformed gba_offsets: one finite '
                                 f'number per frame offset of its scenario ({list(want or ())}), offset 0 first '
                                 'and equal to gba')
        if 'gba_cutoffs' in line:
            cut = line['gba_cutoffs']
            # A cutoff stands only behind its scenario's NEVER (when this checkout knows the scenario).
            spec = metrics.SCENARIOS.get(line['key'].split(':', 1)[0])
            never_value = spec.get('never_value') if spec is not None else None
            if not isinstance(line.get('gba_offsets'), list) or not isinstance(cut, list) or \
                    len(cut) != len(line['gba_offsets']) or \
                    not all(c is None or (isinstance(c, int) and not isinstance(c, bool) and 0 <= c <= BASELINE_LIMIT)
                            for c in cut) or all(c is None for c in cut) or \
                    (spec is not None and any(c is not None and v != never_value
                                              for c, v in zip(cut, line['gba_offsets']))):
                raise SystemExit(f'{path}: baseline line {line.get("key")!r} has malformed gba_cutoffs: one source '
                                 'frame or null per gba_offsets entry, at least one frame, frames only behind NEVER')
    return {line['key']: line for line in doc.get('known', [])}


def write_baseline(path, results, old):
    known = []
    seen = set()
    for result in results:
        for row in result.get('rows', []):
            seen.add(row['key'])
            if row['gating'] and row['verdict'] in ('REGRESSION', 'KNOWN'):
                if not finite_number(row['gba']):
                    raise ValueError(f'{row["key"]}: no GBA value to accept')
                line = {'key': row['key'], 'gba': row['gba']}
                if 'gba_offsets' in row:
                    # Offsets an early defeat left inconclusive keep their recorded values.
                    spread = row.get('accept_offsets', row['gba_offsets'])
                    if not all(finite_number(v) for v in spread):
                        raise ValueError(f'{row["key"]}: no GBA value to accept at every frame offset')
                    line['gba'], line['gba_offsets'] = spread[0], spread
                    if row.get('accept_cutoffs'):
                        # The frame each cut-short NEVER was shown to, so it never reads as a whole window.
                        line['gba_cutoffs'] = row['accept_cutoffs']
                note = old.get(row['key'], {}).get('note')
                if note:
                    line['note'] = note
                known.append(line)
    # Lines of scenarios that did not run this time are kept as they were.
    ran = {r['id'] for r in results if r.get('status') == 'RUN'}
    for key, line in old.items():
        if key.split(':')[0] not in ran and key not in seen:
            known.append(line)
    known.sort(key=lambda line: line['key'])
    doc = {'format': 'sc64-parity-baseline/1',
           'about': 'Known GBA/N64 parity gaps: GBA values only (N64 bands stay in the private fixture home). '
                    'Rewritten by ./dev parity --accept.', 'known': known}
    # A line's frame offsets on one line, so a change reads as one line.
    text = re.sub(r'("gba_(?:offsets|cutoffs)": )\[\s+([-0-9.e+,\snul]*?)\s+\]',
                  lambda m: m.group(1) + '[' + ', '.join(v.strip() for v in m.group(2).split(',')) + ']',
                  json.dumps(doc, indent=1))
    path.write_text(text + '\n')


def fixture_hash(goldens):
    digest = hashlib.sha256()
    for path in sorted(goldens):
        digest.update(path.name.encode() + b'\0' + hashlib.sha256(path.read_bytes()).digest())
    return digest.hexdigest()


def fmt(v):
    if v is None:
        return '-'
    if v == metrics.ABSENT:
        return 'absent'
    if v == metrics.OFF_TARGET:
        return 'off-target'
    if v == metrics.REFUSED:
        return 'refused'
    if isinstance(v, float):
        return f'{v:.4g}'
    return str(v)


def fmt_spread(values):
    return '/'.join(fmt(v) for v in values)


def scorecard(results, home, goldens):
    lines = []
    counts = {}
    for result in results:
        if result['status'] != 'RUN':
            lines.append(f'{result["status"]:<10} {result["id"]}: {result.get("why", "")}')
            counts[result['status']] = counts.get(result['status'], 0) + 1
            continue
        if result['id'] == 'menu':
            launches = result['launches']
            counts['MENU'] = len(launches)
            art = ', '.join(sorted({item['art'] for item in launches}))
            lines.append(f"menu: {len(launches)}/30 staged N64 launch mappings, {art} GBA art and navigation OK "
                         f"(launches {result['launch_sha256'][:16]})")
        for row in result['rows']:
            counts[row['verdict']] = counts.get(row['verdict'], 0) + 1
            band = f'band [{fmt(row.get("lo"))}, {fmt(row.get("hi"))}]' if 'lo' in row else ''
            extra = []
            if row.get('ratio') is not None and row['verdict'] not in ('PASS',):
                extra.append(f'GBA/N64 {row["ratio"]}')
            if row.get('gba_offsets') and row['verdict'] != 'PASS':
                extra.append(f'frame offsets {offset_label(row["frame_offsets"])}: {fmt_spread(row["gba_offsets"])}')
            if row.get('first_divergent_frame') is not None:
                extra.append(f'first divergent source frame {row["first_divergent_frame"]}')
            if row.get('why'):
                extra.append(row['why'])
            lines.append(f'{row["verdict"]:<10} {row["key"]:<44} gba {fmt(row.get("gba")):>9} '
                         f'n64 {fmt(row.get("n64")):>9} {band:<27} {row["provenance"]}'
                         + (f'  ({"; ".join(extra)})' if extra else ''))
    summary = ', '.join(f'{k} {v}' for k, v in sorted(counts.items()))
    lines.append(f'parity: {summary or "nothing ran"}')
    if goldens or 'MENU' not in counts:
        lines.append(f'fixture set {fixture_hash(goldens)[:16]} ({len(goldens)} golden files in {home})')
    return lines, counts


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--home', type=pathlib.Path, default=None, help='fixture home (default $SC64_PARITY_HOME)')
    parser.add_argument('--baseline', type=pathlib.Path, default=BASELINE)
    parser.add_argument('--accept', action='store_true', help='rewrite the baseline from this run')
    parser.add_argument('--only', action='append', help='run only these scenario ids or menu (repeatable)')
    parser.add_argument('--require-full-menu', action='store_true',
                        help='require animated art on every menu launch and the full local art input kit')
    parser.add_argument('--no-tables', action='store_true', help='skip the ROM-table differ')
    parser.add_argument('--keep', type=pathlib.Path, help='keep GBA traces in this directory')
    parser.add_argument('--json', type=pathlib.Path, help='also write the full results here')
    parser.add_argument('--explain', metavar='ID', help='print the full measurements of one scenario')
    parser.add_argument('--jobs', type=int, default=os.cpu_count() or 4,
                        help='GBA runs at once (default: one per CPU)')
    parser.add_argument('--no-build', action='store_true', help='use the GBA binaries as they are')
    parser.add_argument('--allow-stale', action='store_true',
                        help='report goldens decoded against other layout field definitions instead of failing '
                             '(recording work only)')
    args = parser.parse_args(argv)
    home = args.home or default_home()
    baseline = load_baseline(args.baseline)
    goldens = sorted((home / 'golden').glob('*.json')) if (home / 'golden').is_dir() else []
    if args.only:
        goldens = [g for g in goldens if g.stem in args.only]
    if args.explain:
        goldens = [g for g in goldens if g.stem == args.explain]
    if args.keep:
        args.keep.mkdir(parents=True, exist_ok=True)
    launches = home / 'fieldmap' / 'launches.json'
    want_menu = (args.explain == 'menu' if args.explain else
                 'menu' in args.only if args.only else launches.is_file())
    if args.require_full_menu and not want_menu:
        parser.error('--require-full-menu requires the menu check')
    extra = menu.PROFILE_BY_RACE.values() if want_menu and launches.is_file() else ()
    built = {}
    if not args.no_build:
        built = build_binaries(goldens, extra, args.require_full_menu) if extra else build_binaries(goldens)
    broken = {p: why for p, why in built.items() if why}
    jobs = []
    global RUN_POOL
    # Scenario threads only wait (on the differ's process, or on their runs in RUN_POOL), so
    # every scenario gets one; --jobs bounds the GBA runs measured at once.
    # spawn: workers never fork a process whose scenario threads hold locks.
    with concurrent.futures.ProcessPoolExecutor(max_workers=max(1, args.jobs),
                                                mp_context=multiprocessing.get_context('spawn')) as RUN_POOL, \
            concurrent.futures.ThreadPoolExecutor(max_workers=len(goldens) + 1) as pool:
        if not args.no_tables and not args.explain and not args.only:
            jobs.append(pool.submit(run_tables, home))
        for path in goldens:
            profile = metrics.SCENARIOS.get(path.stem, {}).get('profile')
            if profile in broken:
                jobs.append(pool.submit(lambda p=path, why=broken[profile]: {'id': p.stem, 'status': 'ERROR', 'why': why}))
            else:
                jobs.append(pool.submit(run_scenario, path.stem, path, baseline, args.keep, args.allow_stale))
        results = [job.result() for job in jobs]
    RUN_POOL = None
    if want_menu:
        results.append(menu.run(launches, PARITY_DIR, broken, require_full=args.require_full_menu))
    ran_ids = {r['id'] for r in results if r['status'] == 'RUN'}
    seen = {row['key'] for r in results for row in r.get('rows', [])}
    stale = [{'key': key, 'check': key.split(':')[1], 'subject': key.split(':', 2)[2], 'gba': line.get('gba'),
              'provenance': '-', 'verdict': 'STALE', 'gating': False, 'why': 'baseline line with no observation'}
             for key, line in sorted(baseline.items()) if key.split(':')[0] in ran_ids and key not in seen]
    if stale:
        results.append({'id': 'baseline', 'status': 'RUN', 'rows': stale})
    if not goldens and not want_menu:
        results.append({'id': 'scenarios', 'status': 'SKIP',
                        'why': f'no golden files in {home / "golden"} (private N64 captures; see docs/PARITY-HARNESS.md)'})
    if args.explain:
        print(json.dumps(results, indent=1, default=str))
        counts = {}
        for r in results:
            for row in r.get('rows', []):
                counts[row['verdict']] = counts.get(row['verdict'], 0) + 1
        if not results or any(r['status'] != 'RUN' for r in results):
            return 1
        return 1 if any(counts.get(v) for v in FAILING) else 0
    lines, counts = scorecard(results, home, goldens)
    print('\n'.join(lines))
    if args.json:
        args.json.write_text(json.dumps({'results': results, 'fixture_set': fixture_hash(goldens)}, indent=1, default=str) + '\n')
    if args.accept:
        if any(row.get('stale') for r in results for row in r.get('rows', [])):
            print('parity: not accepting while a golden was decoded against other layout field definitions; '
                  'regenerate it first. The baseline is unchanged', file=sys.stderr)
            return 1
        if any(r['status'] == 'ERROR' for r in results):
            print('parity: not accepting a run with errors; the baseline is unchanged', file=sys.stderr)
            return 1
        try:
            write_baseline(args.baseline, results, baseline)
        except ValueError as error:
            print(f'parity: not accepting: {error}; the baseline is unchanged', file=sys.stderr)
            return 1
        print(f'baseline rewritten: {args.baseline}')
    code = exit_code(results, counts, (ROOT / '.local' / 'sc64').exists(), args.accept)
    if code and not any(r['status'] in ('RUN', 'ERROR') for r in results):
        print('parity: every check skipped while .local/sc64 exists; prepare the fixture home or fix the inputs',
              file=sys.stderr)
    return code


def exit_code(results, counts, private_inputs, accept=False):
    """1 on any ERROR, on a REGRESSION (unless accepting) or when everything
    skipped although private inputs exist; else 0."""
    if any(r['status'] == 'ERROR' for r in results):
        return 1
    if not any(r['status'] == 'RUN' for r in results):
        return 1 if private_inputs else 0
    if accept:
        return 0
    return 1 if any(counts.get(v) for v in FAILING) else 0


if __name__ == '__main__':
    sys.exit(main())
