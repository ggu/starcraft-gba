#!/usr/bin/env python3
"""Qualify the ninth Frontier mission using ordinary buttons and chapter-eight SRAM."""
import argparse
import json
from pathlib import Path
from frontier_campaign_replay import (boot, move_cursor, command_move, relief_attack,
                                      relief_wait, A, SELECT, win)

def qualify(runner, inputs, output, cartridge):
    rom = win.ROOT / f'build/Frontier-{cartridge.title()}-GBA.gba'
    elf = win.ROOT / f'build/frontier-{cartridge}.elf'
    source = inputs / 'sram' / cartridge / 'mission-8.sav'
    ninth = output / 'mission-9.sav'
    output.mkdir(parents=True)
    checks = []
    with boot(runner, rom, elf, output / 'win', save_input=source, save_output=ninth) as play:
        play.tap(SELECT)
        checks.append(play.expect('chapter nine unlocked on cold boot', frontier_campaign_completed=8,
                                  frontier_campaign_selected=8))
        play.tap(A)
        timing = play.start_pacing(cartridge + '-signal')
        workers = [slot for slot, owner, kind, x in play.rows('u', 'Unit', 'owner', 'type', 'x')
                   if (owner, kind, x) == (0, 0, 290)]
        if len(workers) != 2: raise RuntimeError(f'expected two engineers: {workers}')
        for worker in workers:
            positions = {slot: (x, y) for slot, x, y in play.rows('u', 'Unit', 'x', 'y')}
            x, y = positions[worker]
            move_cursor(play, x & ~1, y & ~1)
            play.tap(A)
            if (worker, 1) not in play.rows('u', 'Unit', 'selected'):
                raise RuntimeError('engineer selection failed')
            command_move(play, (338, y & ~1))
        relief_attack(play, 200)
        relief_wait(play, lambda: play.read('screen') == win.SCREEN_RESULT, 2701)
        checks.append(play.expect('signals synchronized and counterattack stopped', won=1, lost=0,
                                  frontier_campaign_completed=9, frontier_signal_pulses=12))
        checks[-1]['pacing'] = timing.summary()
        checks[-1]['frame'] = play.read('frame')
        play.on_update = None
        play.replay.export_sram()
    with boot(runner, rom, elf, output / 'cold-win', save_input=ninth) as play:
        play.tap(SELECT)
        checks.append(play.expect('ninth victory survives cold boot', frontier_campaign_completed=9,
                                  frontier_campaign_selected=9))
    with boot(runner, rom, elf, output / 'loss', save_input=source) as play:
        play.tap(SELECT, A)
        play.advance(2701 - play.read('frame'))
        checks.append(play.expect('idle operation lost', screen=win.SCREEN_RESULT, won=0, lost=1,
                                  frontier_campaign_completed=8))
        play.tap(A)
        checks.append(play.expect('retry starts fresh', screen=win.SCREEN_PLAY, frame=1, won=0, lost=0,
                                  frontier_campaign_selected=8, frontier_signal_pulses=0))
    return checks

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runner', type=Path)
    parser.add_argument('--inputs', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--cartridge', choices=win.CARTRIDGES)
    args = parser.parse_args()
    args.output.mkdir(parents=True)
    results = {c: qualify(args.runner, args.inputs, args.output / c, c)
               for c in ([args.cartridge] if args.cartridge else win.CARTRIDGES)}
    (args.output / 'result.json').write_text(json.dumps(results, indent=2) + '\n')

if __name__ == '__main__': main()
