#!/usr/bin/env python3
"""Exercise the finale using ordinary buttons and chapter-nine SRAM."""
import argparse
import json
from pathlib import Path
from frontier_campaign_replay import boot, move_cursor, command_move, relief_wait, A, B, R, UP, DOWN, SELECT, win

def qualify(runner, inputs, output, cartridge, with_skirmish=False):
    rom = win.ROOT / f'build/Frontier-{cartridge.title()}-GBA.gba'
    elf = win.ROOT / f'build/frontier-{cartridge}.elf'
    source = inputs / 'sram' / cartridge / ('mission-9-with-skirmish.sav' if with_skirmish else 'mission-9.sav')
    tenth = output / 'mission-10.sav'
    output.mkdir(parents=True, exist_ok=True)
    checks = []
    with boot(runner, rom, elf, output / 'win', save_input=source, save_output=tenth) as play:
        play.tap(SELECT)
        checks.append(play.expect('tenth unlocked on cold boot', frontier_campaign_completed=9, frontier_campaign_selected=9))
        play.tap(A)
        timing = play.start_pacing(cartridge + '-finale')
        play.tap(R, B)
        option = play.read('menu_cursor')
        if option < 1: play.tap(DOWN)
        else:
            for _ in range(option - 1): play.tap(UP)
        play.tap(A)
        play.expect('attack move armed', mode=2)
        move_cursor(play, 390, 200)
        play.tap(A)
        relief_wait(play, lambda: play.read('screen') == win.SCREEN_RESULT, 3001)
        checks.append(play.expect('relay defended', won=1, lost=0, frontier_campaign_completed=10))
        checks[-1]['pacing'] = timing.summary()
        checks[-1]['frame'] = play.read('frame')
        play.on_update = None
        play.replay.export_sram()
    if with_skirmish:
        before, after = source.read_bytes(), tenth.read_bytes()
        for offset in (0, 16384):
            if before[offset:offset + 16368] != after[offset:offset + 16368]:
                raise RuntimeError('skirmish record changed after finale victory')
        checks.append({'label': 'both skirmish record regions preserved'})
    with boot(runner, rom, elf, output / 'cold-win', save_input=tenth) as play:
        play.tap(SELECT)
        checks.append(play.expect('tenth victory survives cold boot', frontier_campaign_completed=10, frontier_campaign_selected=9))
    with boot(runner, rom, elf, output / 'abandon', save_input=source) as play:
        play.tap(SELECT, A, R, B)
        option = play.read('menu_cursor')
        if option < 1: play.tap(DOWN)
        else:
            for _ in range(option - 1): play.tap(UP)
        play.tap(A)
        move_cursor(play, 390, 200)
        play.tap(A)
        relief_wait(play, lambda: play.read('frontier_finale_started') != 0, 1000)
        play.tap(R)
        command_move(play, (200, 200))
        relief_wait(play, lambda: play.read('screen') == win.SCREEN_RESULT, 3001)
        checks.append(play.expect('abandoned relay lost', won=0, lost=1, frontier_campaign_completed=9))
    with boot(runner, rom, elf, output / 'loss', save_input=source) as play:
        play.tap(SELECT, A)
        play.advance(3001 - play.read('frame'))
        checks.append(play.expect('idle operation lost', screen=win.SCREEN_RESULT, won=0, lost=1, frontier_campaign_completed=9))
        play.tap(A)
        checks.append(play.expect('retry starts fresh', screen=win.SCREEN_PLAY, frame=1, won=0, lost=0, frontier_campaign_selected=9, frontier_finale_started=0))
    return checks

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runner', type=Path)
    parser.add_argument('--inputs', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--cartridge', choices=win.CARTRIDGES)
    parser.add_argument('--with-skirmish', action='store_true')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    results = {c: qualify(args.runner, args.inputs, args.output / c, c, args.with_skirmish) for c in ([args.cartridge] if args.cartridge else win.CARTRIDGES)}
    (args.output / 'result.json').write_text(json.dumps(results, indent=2) + '\n')

if __name__ == '__main__': main()
