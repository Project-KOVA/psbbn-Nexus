"""Generate the NetLink ring textures and render their motion at 4:3."""

import argparse
from hashlib import sha256
import json
from pathlib import Path
import struct
import subprocess

import numpy as np
from PIL import Image


WIDTH, HEIGHT = 640, 480
TEXTURE_SIZE = 512
LOOP_SECONDS = 36
FPS = 24
RINGS = (
    dict(name='outer', center=(423, 255), size=674, turns=1, phase=24,
         color=(26, 68, 167), intensity=.82, ticks=60),
    dict(name='middle', center=(425, 249), size=532, turns=-2, phase=125,
         color=(34, 105, 204), intensity=.78, ticks=48),
    dict(name='inner', center=(453, 264), size=393, turns=3, phase=218,
         color=(22, 77, 144), intensity=.64, ticks=36),
)


def radial_band(radius, center, width):
    return np.exp(-.5 * ((radius - center) / width)**2)


def ring_texture(color, intensity, ticks, **_placement):
    y, x = np.ogrid[:TEXTURE_SIZE, :TEXTURE_SIZE]
    x, y = x - (TEXTURE_SIZE - 1) / 2, y - (TEXTURE_SIZE - 1) / 2
    radius, angle = np.hypot(x, y), np.arctan2(y, x)
    sweep = np.maximum(0., np.cos(angle - .6))**7
    trail = np.maximum(0., np.cos(angle + 1.4))**11
    tick = np.clip((np.cos(ticks * angle) - .78) / .22, 0., 1.)
    track = (radial_band(radius, 224, 4.8) * (.09 + .15 * sweep)
             + radial_band(radius, 216.5, .9) * (.14 + .24 * sweep)
             + radial_band(radius, 232.5, 1.15) * (.16 + .29 * sweep)
             + radial_band(radius, 224, 13) * (.032 + .062 * sweep))
    divisions = tick * radial_band(radius, 223, 3.2) * (.11 + .28 * sweep + .13 * trail)
    light = radial_band(radius, 233, 1.9) * (.34 * sweep + .09 * trail)
    alpha = intensity * np.clip(track + divisions + light, 0., 1.)
    shine = (.64 * sweep + .19 * trail) * radial_band(radius, 231, 10)
    art = np.empty((TEXTURE_SIZE, TEXTURE_SIZE, 4), dtype=np.uint8)
    art[:, :, :3] = np.rint(np.clip(np.asarray(color) + shine[:, :, None] * (48, 95, 68), 0, 255))
    art[:, :, 3] = np.rint(255 * alpha)
    art[art[:, :, 3] == 0] = 0
    return Image.fromarray(art)


def channel_ring_texture():
    """Paint the channel's translucent blue orbit with two moving highlights."""
    y, x = np.ogrid[:TEXTURE_SIZE, :TEXTURE_SIZE]
    x, y = x - (TEXTURE_SIZE - 1) / 2, y - (TEXTURE_SIZE - 1) / 2
    radius, angle = np.hypot(x, y), np.arctan2(y, x)
    cyan = np.maximum(0., np.cos(angle - .72))**9
    violet = np.maximum(0., np.cos(angle + 1.91))**5
    highlight = cyan + .61 * violet
    body = radial_band(radius, 218, 9.75)
    halo = radial_band(radius, 218, 15.)
    core = radial_band(radius, 218, 3.2)
    # The original controller supplies the plane fades. Give its low-opacity
    # rings a stronger source texture with enough color variation to show spin.
    alpha = halo * (.15 + .23 * highlight) + body * (.63 + .33 * highlight)
    alpha += core * (.33 + .17 * highlight)
    colors = np.array((94., 174., 255.)) + cyan[..., None] * (101., 74., 0.)
    colors += violet[..., None] * (112., 9., 0.)
    art = np.empty((TEXTURE_SIZE, TEXTURE_SIZE, 4), dtype=np.uint8)
    art[:, :, :3] = np.rint(colors)
    art[:, :, 3] = np.rint(255. * np.minimum(1., alpha))
    art[art[:, :, 3] == 0] = 0
    return Image.fromarray(art)


def indexed_texture(image):
    """Pack alpha and color in the linear indexed TIM2 layout used by PSBBN."""
    width, height = image.size
    indexed = image.quantize(colors=256, method=Image.Quantize.FASTOCTREE)
    palette = indexed.getpalette('RGBA')
    table = bytearray(1024)
    for index in range(len(palette) // 4):
        slot = (index & ~24) | ((index & 8) << 1) | ((index & 16) >> 1)
        red, green, blue, alpha = palette[index * 4:index * 4 + 4]
        table[slot * 4:slot * 4 + 4] = bytes((red, green, blue, (alpha + 1) // 2))

    # GS TEX0 uses the indexed-8 format with 32-bit CLUT entries.
    # Width and height exponents match the square power-of-two source.
    exponent = width.bit_length() - 1
    assert width == height == 2**exponent
    tex0 = (width // 64) << 14 | 0x13 << 20 | exponent << 26 | exponent << 30
    image_bytes = indexed.tobytes()
    header = struct.pack('<IIIHHBBBBHHQQII', 48 + len(image_bytes) + len(table),
                         len(table), len(image_bytes), 48, 256, 0, 1, 3, 5,
                         width, height, tex0, 0x260, 0, 0)
    file_header = b'TIM2\x04\0\x01\0' + bytes(8)
    return file_header + header + image_bytes + table


def backdrop():
    y, x = np.ogrid[:HEIGHT, :WIDTH]
    haze = .74 * np.exp(-((x - 520) / 295)**2 - ((y - 255) / 220)**2)
    haze += .26 * np.exp(-((x - 59) / 280)**2 - ((y - 321) / 155)**2)
    colors = np.asarray((3, 5, 15)) + haze[:, :, None] * (3, 11, 30)
    return Image.fromarray(np.rint(colors).astype(np.uint8)).convert('RGBA')


def compose(background, sprites, seconds):
    image = background.copy()
    for ring, sprite in zip(RINGS, sprites, strict=True):
        # Reduce modulo the loop duration so the loop endpoint equals its start.
        angle = ring['phase'] + 360 * ring['turns'] * (seconds % LOOP_SECONDS) / LOOP_SECONDS
        rotated = sprite.rotate(angle, resample=Image.Resampling.BICUBIC)
        x, y = ring['center']
        image.alpha_composite(rotated, (x - sprite.width // 2, y - sprite.height // 2))
    return image.convert('RGB')


def build(output):
    output.mkdir(parents=True, exist_ok=True)
    sprites, textures = [], {}
    for ring in RINGS:
        texture = ring_texture(**ring)
        tim2 = indexed_texture(texture)
        name = f'ring-{ring["name"]}'
        (output / f'{name}.tm2').write_bytes(tim2)
        texture.save(output / f'{name}.png')
        textures[f'{name}.tm2'] = sha256(tim2).hexdigest()
        sprites.append(texture.resize((ring['size'], ring['size']), Image.Resampling.LANCZOS))

    background = backdrop()
    first = compose(background, sprites, 0)
    first.save(output / 'netlink-rings.png')
    video = output / 'netlink-rings.mp4'
    with subprocess.Popen(['ffmpeg', '-loglevel', 'error', '-y', '-f', 'rawvideo',
                           '-pixel_format', 'rgb24', '-video_size', f'{WIDTH}x{HEIGHT}',
                           '-framerate', str(FPS), '-i', 'pipe:0', '-c:v', 'libx264',
                           '-preset', 'fast', '-crf', '19', '-pix_fmt', 'yuv420p',
                           '-movflags', '+faststart', str(video)], stdin=subprocess.PIPE,
                          creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0)) as encoder:
        for frame in range(LOOP_SECONDS * FPS):
            encoder.stdin.write(compose(background, sprites, frame / FPS).tobytes())
        encoder.stdin.close()
        if encoder.wait():
            raise RuntimeError('Could not encode the NetLink ring loop')

    receipt = dict(viewport=[WIDTH, HEIGHT], seconds=LOOP_SECONDS, fps=FPS,
                   rings=RINGS, tim2_sha256=textures)
    (output / 'rings.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    build(parser.parse_args().output)
