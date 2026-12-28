# SPDX-License-Identifier: GPL-3.0-or-later
"""Pack campaign screens and keyed console sprites into one private Mode 4 palette."""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import sc64_chrome_assets as chrome, sc64_menu_assets as menu, sc64_font_assets as fonts


def console_pixels(name, pixels, width, height):
    """Retain the keyed silhouette and shade the flat green glass for the LCD."""
    if len(pixels) != 4 * width * height:
        raise ValueError('Bad console sprite length')
    data = bytearray(pixels)
    for i in range(0, len(data), 4):
        rgb = tuple(pixels[i:i+3])
        if not pixels[i+3] or rgb == chrome.GREEN_KEY:
            continue
        if name in ('panel', 'key') and rgb == (41, 82, 41):
            y = i // (width * 4)
            light = (height-y) * 22 // height
            data[i:i+3] = bytes((5+light//2, 10+light, 20+light))
        elif name == 'logo':
            bright = min(255, max(rgb)*2)
            data[i:i+3] = bytes((bright*9//10, bright*19//20, bright))
    return bytes(data)


def keyed(rgba, colors):
    rgb = bytes(c for i, c in enumerate(rgba) if i % 4 != 3)
    indices = chrome.nearest_indices(rgb, colors)
    return bytes(index if rgba[i+3] and rgba[i:i+3] != bytes(chrome.GREEN_KEY) else 0
                 for i, index in zip(range(0, len(rgba), 4), indices))


def decode_frame(data, index):
    """BOLT type 19/20 has a relative frame table and self-relative row offsets."""
    if len(data) < 20:
        raise ValueError('Truncated title header')
    count, = struct.unpack_from('>I', data, 16)
    if data[:4] != b'\x10\x03\0\x08' or not 0 <= index < count <= 64 or len(data) < 22+12*count:
        raise ValueError('Invalid title sequence')
    w, h, start = struct.unpack_from('>HHI', data, 24 + 12*index)
    end = 18 + struct.unpack_from('>I', data, 28 + 12*(index+1))[0] if index+1 < count else len(data)
    base = 18 + start
    if not (0 < w <= 640 and 0 < h <= 480 and 22+12*count <= base < base+4*h <= end <= len(data)):
        raise ValueError('Invalid title frame')
    offsets = [i + struct.unpack_from('>I', data, i)[0] for i in range(base, base+4*h, 4)] + [end]
    out = bytearray(w*h)
    for y, (pos, stop) in enumerate(zip(offsets, offsets[1:])):
        if not base+4*h <= pos < stop <= end:
            raise ValueError('Bad row offset')
        x = 0
        while pos < stop:
            code = data[pos]
            pos += 1
            if code == 0x80:
                break
            if code < 128:
                n = code + 1
                ink = data[pos:pos+n]
                pos += n
            elif code >= 192:
                n = code & 63
                ink = data[pos:pos+1] * n
                pos += 1
            else:
                n = code & 63
                ink = bytes(n)
            if not n or x+n > w or pos >= stop:
                raise ValueError('Invalid title run')
            out[y*w+x:y*w+x+n] = ink
            x += n
        else:
            raise ValueError('Missing title row terminator')
    return w, h, out


def apply_delta(previous, delta):
    if len(delta) != len(previous):
        raise ValueError('Inconsistent title frame size')
    return bytes(0 if new == 255 else new or old for old, new in zip(previous, delta))


def sequence(data, palette, height, stride, brightness):
    if len(data) < 20 or not data[19] or len(palette) != 256 or stride <= 0:
        raise ValueError('Invalid animation inputs')
    frames = bytearray()
    table = [bytes(min(255, c*brightness//100) for c in entry[:3]) + b'\xff'
             for entry in palette]
    table[0] = table[255] = bytes(4)
    previous = None
    for i in range(data[19]):
        w, h, delta = decode_frame(data, i)
        width = round(height*w/h)
        if previous is None:
            shape = w, h
            previous = bytes(w*h)
        if (w, h) != shape:
            raise ValueError('Variable title frame dimensions')
        # The first pose is complete. Zero keeps the previous texel, 255
        # erases it. Reconstruct even the frames we omit from the GBA bank.
        previous = apply_delta(previous, delta)
        if i % stride:
            continue
        rgba = b''.join(table[value] for value in previous)
        frames.extend(chrome.resize_nearest(rgba, w, h, width, height))
        if stride >= data[19]:
            break
    return bytes(frames), (width, height), len(frames)//(width*height*4)


def engraved(glyph, shadow):
    """Two transparent glyphs, one extra column and row for the drop shadow."""
    w, h = glyph.width+1, glyph.height+1
    result = bytearray()
    for base in (248, 252):
        pixels = bytearray(w*h)
        for index, value in enumerate(glyph.pixels):
            if value in (0, 7):
                continue
            y, x = divmod(index, glyph.width)
            shade = (int(y >= glyph.height//2) if value == 1 else
                     3 if value == 4 else 2)
            pixels[(y+1)*w+x+1] = shadow
            pixels[y*w+x] = base+shade
        result.extend(pixels)
    return bytes(result)


def title_font(data, shadow):
    """Keep only printable glyphs, including their source shading."""
    font = fonts.decode_font(data)
    header = []
    rows = []
    for code in range(33, 127):
        g = font.glyphs[code-font.first_char]
        if not g:
            rows.append('{0}')
            continue
        name = f'sc64_menu_char_{code}'
        header.append(chrome.indexed_array(name, engraved(g, shadow), g.width+1, 2*(g.height+1)))
        rows.append(f'{{{g.width},{g.height},{g.x_offset},{g.y_offset},{name},{g.advance}}}')
    header.append('static const Sc64FontGlyph sc64_menu_chars[] = {\n' + ',\n'.join(rows) + '};\n')
    header.append('static const Sc64Font sc64_menu_font = {33,94,12,12,4,13,sc64_menu_chars};\n')
    return ''.join(header)


def title_assets(archive, decode_art, image):
    entries = {e.path: e for e in archive.entries()}

    def read(path):
        return archive.read(entries[path])

    starfield = bytearray(240*160*3)
    for path, rect in [('006/000', (0, 0, 240, 160)), ('006/012', (0, 0, 168, 76)),
                       ('006/013', (72, 0, 168, 70)), ('006/016', (0, 126, 240, 26))]:
        w, h, rgba = image(path)
        chrome.over_rgb(starfield, rgba, (w, h), rect)
    # Clear the extra button sockets behind the three functional choices.
    for y in range(54, 76):
        starfield[(y*240+70)*3:(y*240+172)*3] = bytes(102*3)
    # A short title loop fits beside the campaign bank. Downsample in time
    # before packing. The smaller, unlit figures only need one pose.
    anim = {}
    pal = decode_art.decode_palette(read('006/004'))
    for i, name in enumerate(('terran', 'zerg', 'protoss')):
        data = read(f'006/{5+i:03X}')
        anim[name] = sequence(data, pal, 87, 2, 145)
        pose, size, _ = sequence(data, pal, 55, 64, 75)
        anim[name+'_dim'] = pose, size, 1
        anim[name+'_scan'] = sequence(read(f'006/{12+i:03X}'), pal, 68, 2, 115)
    anim['ring'] = sequence(read('006/00B'), decode_art.decode_palette(read('006/001')), 22, 1, 165)
    anim['ember'] = sequence(read('006/00B'), decode_art.decode_palette(read('006/001')), 15, 64, 88)
    return starfield, anim, read('013/002')


def title_bands(stage, anim, sprites, colors):
    """Bake overlapping transparent layers so the GBA needs just two DMA copies."""
    base = bytearray(chrome.nearest_indices(stage, colors))
    strips = {name: (keyed(pixels, colors), size, count)
              for name, (pixels, size, count) in anim.items()}

    def stamp(dst, x, y, w, h, pixels):
        if x < 0 or y < 0 or x+w > 240 or y+h > 160 or len(pixels) != w*h:
            raise ValueError('Title sprite out of bounds')
        for i, value in enumerate(pixels):
            if value:
                dst[(y+i//w)*240+x+i%w] = value

    def pose(dst, name, center, bottom, phase):
        pixels, (w, h), n = strips[name]
        start = phase*w*h
        if not 0 <= phase < n or bottom-h < 62:
            raise ValueError('Invalid animation phase or position')
        stamp(dst, center-w//2, bottom-h, w, h, pixels[start:start+w*h])

    for y in (1, 19, 37):
        pixels, (w, h) = sprites['key']
        stamp(base, 76, y, w, h, keyed(pixels, colors))
    # Keep the wordmark separate for the host's keyed-sprite check.
    header = chrome.indexed_array('sc64_menu_stage', base[:62*240], 240, 62)
    names = ('terran', 'zerg', 'protoss')
    for faction, name in enumerate(names):
        stage = base.copy()
        for side, center in ((-1, 39), (1, 201)):
            other = names[(faction+side) % 3]
            pose(stage, 'ember', center, 128, 0)
            pose(stage, other+'_dim', max(31, center-13) if other == 'terran' else center, 122, 0)
        frames = bytearray()
        count = strips[name][2]
        for i in range(count):
            frame = stage.copy()
            # Phase-lock the platform and scanner to one loop of the actor.
            pose(frame, 'ring', 120, 156, i*strips['ring'][2]//count)
            pose(frame, name+'_scan', 128, 134, i*strips[name+'_scan'][2]//count)
            pose(frame, name, (100, 124, 120)[faction], 149, i)
            frames.extend(frame[62*240:])
        header += f'#if !defined(SC64_CAMPAIGN_RACE) || SC64_CAMPAIGN_RACE == {faction}\n'
        header += chrome.indexed_array('sc64_stage_'+name, frames, 240, 98*count)
        header += '#endif\n'
    return header


def generate(rom_path):
    ref = chrome.ROOT / 'references/sc64-maps'
    if subprocess.check_output(['git', '-C', ref, 'rev-parse', 'HEAD'],
                               text=True).strip() != chrome.REFERENCE_COMMIT:
        raise ValueError('Expected the pinned sc64-maps decoder')
    sys.path.insert(0, str(ref))
    from extract_sc64_maps import BoltArchive, load_rom
    import decode_art

    rom = load_rom(str(rom_path))
    if hashlib.sha1(rom).hexdigest() != chrome.ROM_SHA1:
        raise ValueError('Expected the verified StarCraft 64 USA ROM')
    archive = BoltArchive(rom)
    images, palettes = decode_art.collect(archive)
    pairs = decode_art.pair_palettes(images, palettes)
    scenes, _ = chrome.parse_base_art(
        chrome.ROOT / '.local/sc64/races/generated/sc64_menu_generated.h')

    def image(path):
        return decode_art.decode_image(
            images[path], decode_art.decode_palette(palettes[pairs[path]]))

    stage, anim, lettering = title_assets(archive, decode_art, image)
    sprites = {}
    for name, path, size, dest in (
        ('logo', '006/017', (128, 25), (66, 13)),
        ('key', '006/02F', (224, 55), (119, 19)),
        ('panel', '006/023', (368, 131), (166, 43)),
        ('pointer', '006/028', (208, 18), (208, 18)),
    ):
        w, h, pixels = image(path)
        if (w, h) != size:
            raise ValueError(f'Unexpected dimensions for {path}')
        if name == 'pointer':
            pixels = chrome.crop_rgba(pixels, w, h, (0, 0, 12, 18))
            w, h = 12, 18
            dest = 8, 12
        scaled = chrome.resize_nearest(pixels, w, h, *dest)
        sprites[name] = (console_pixels(name, scaled, *dest), dest)

    # Lift shadow detail before quantization without changing index zero.
    lift = bytes(min(255, c + min(c, 255-c) // 2) for c in range(256))
    scenes = {name: bytearray(rgb.translate(lift)) for name, rgb in scenes.items()}
    # Keep text over the bright crescent legible.
    for rgb in scenes.values():
        for y in range(136):
            for x in range(85, 240):
                i = (y*240+x)*3
                shade = max(22, 100-2*(x-85))
                for j in range(i, i+3):
                    rgb[j] = rgb[j]*shade//100
    samples = [chrome.keyed_sprite(pixels, size, size) for pixels, size in sprites.values()]
    for pixels, (w, h), _ in anim.values():
        samples.append(chrome.keyed_sprite(pixels[:w*h*4], (w, h), (w, h)))
    colors = menu.median_palette(list(scenes.values()) + [stage] + samples*3, 216)
    # Gold and lavender ramps for the raised button labels, outside UI colors.
    colors += [(255,247,165), (255,188,41), (183,84,9), (95,49,15),
               (246,239,255), (193,179,228), (118,96,153), (59,43,81)]
    packed = [chrome.nearest_indices(scenes[name], colors) for name, *_ in menu.SCENES]
    palette = [0] * 32 + [(r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) for r, g, b in colors]
    # Sprite zero is transparent. Use the closest nonzero match to UI black.
    shadow = palette.index(2081) if 2081 in palette else chrome.nearest_indices(bytes((8, 8, 16)), colors)[0]
    result = menu.build_header(packed, palette) + title_font(lettering, shadow)
    result += title_bands(stage, anim, sprites, colors)
    for name, (pixels, size) in sprites.items():
        if name != 'key':
            result += chrome.indexed_array('sc64_menu_' + name, keyed(pixels, colors), *size)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rom', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    allowed = chrome.ROOT / 'build/generated/sc64_campaign_menu_generated.h'
    if args.out.resolve() != allowed:
        parser.error('Campaign art must stay in the local build/generated directory')
    chrome.atomic_write(allowed, generate(args.rom).encode())
