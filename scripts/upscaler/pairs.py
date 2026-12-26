#!/usr/bin/env python3
"""pairs.py <folder>: from the pictures of material.py, what VeloxSR learns from.

Each pair is the luma of a picture, and the same at half the size after H.265 with no more delay than the
console's: that is what arrives, and what it should look like. Four out of ten pictures of the films and the
photos have something written or drawn over them, as in a game, and one third of all are menus.

It leaves in the folder hr.bin and lr.bin, with all the pictures one after another, and index.npy: where each
one starts in both files, its height and width, its QP (0 without compression) and whether it is a menu.
"""
import colorsys
import concurrent.futures as cf
import random
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

Image.MAX_IMAGE_PIXELS = None
MENUS = 190
SIZE = (1920, 1080)
# Nobody says which filter the console makes the picture smaller with. All of these leave it sharp: with a soft
# one in between, the network learns to leave it softer than it should.
SMALLER = [Image.BICUBIC, Image.BICUBIC, Image.BICUBIC, Image.LANCZOS, Image.BOX, Image.HAMMING]
# The game scenes measured at 1080p60 needed from 15 to 41 between 8 and 20 Mbps, most of them from 22 to 36
QPS = [18, 20, 21, 22, 23, 24, 25, 26, 27, 28, 30, 32, 34, 36]
WORDS = ('START MENU Options health 100% AMMO 24/120 Mission complete Objective: reach the tower Press X to continue '
         'Level 7 +350 XP Inventory Map Quest DRIVE THRU 12:45 km/h 183 N NE E Lap 2/3 Position 4th Score 98,250 '
         'Checkpoint reached Loading Save game Player One wood stone iron $4,500').split()
ICONS = '★☆♥♦♣♠☀☂☎☑☒☰☷♫♪⚑⚐⚙⚔⚓⚡✂✈✉✎✓✔✖✚✦✪✿❄❤❯➜➤▲▼◀▶◆◇○●◐◑□■▣△▽◎⌂⌘⏏☠☢☣☯✱✳❖⬆⬇⬢⬡'
ICON_FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
NOT_TEXT = ('math', 'symbol', 'emoji', 'dingbat', 'bengali', 'arab')
FONTS = sorted(f for f in subprocess.run(['fc-list', ':scalable=true', 'file'], capture_output=True, text=True)
               .stdout.replace(': ', '').split('\n')
               if f.endswith(('.ttf', '.otf')) and not any(word in f.lower() for word in NOT_TEXT))


def film_or_photo(path, rng):
    """Five frames with their own movement"""
    if path.suffix == '.jpg':
        photo = Image.open(path).convert('RGB')
        width, height = photo.size
        scale = rng.choice([1.0, 1.5, 2.0, 2.0])
        w, h = int(SIZE[0] * scale), int(SIZE[1] * scale)
        x = rng.uniform(80, width - w - 80)
        y = min(max(rng.uniform(height * 0.28, height * 0.62), 80), height - h - 80)
        dx, dy = (0, 0) if rng.random() < 0.25 else (rng.uniform(-9, 9) * scale, rng.uniform(-4, 4) * scale)
        return [photo.resize(SIZE, Image.BICUBIC if scale > 1 else Image.BILINEAR,
                             box=(x + dx * i, y + dy * i, x + dx * i + w, y + dy * i + h)) for i in range(5)]
    frames = [Image.open(path.with_name(path.name[:-5] + f'{i}.png')).convert('RGB') for i in range(5)]
    width, height = frames[0].size
    if width > 2000 and rng.random() < 0.5:  # 4K: also at half its size, which is sharper
        width, height = width // 2, height // 2
        frames = [f.resize((width, height), Image.LANCZOS) for f in frames]
    w, h = min(width, SIZE[0]) // 16 * 16, min(height, SIZE[1]) // 8 * 8
    x, y = rng.randrange(0, width - w + 1), rng.randrange(0, height - h + 1)
    return [f.crop((x, y, x + w, y + h)) for f in frames]


def written_over(size, rng):
    """Texts, lines and marks such as those that games have over the picture"""
    layer = Image.new('RGBA', size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    colours = [(255, 255, 255), (230, 230, 230), (255, 220, 80), (255, 90, 80), (110, 230, 150), (120, 190, 255), (20, 20, 20)]
    for _ in range(rng.randint(10, 28)):
        x, y, colour, kind = rng.randint(0, size[0] - 200), rng.randint(0, size[1] - 60), rng.choice(colours), rng.random()
        if kind < 0.62:
            font = ImageFont.truetype(rng.choice(FONTS), rng.choice([16, 18, 20, 22, 24, 28, 32, 40, 56, 80]))
            text = ' '.join(rng.sample(WORDS, rng.randint(1, 6)))
            box = draw.textbbox((x, y), text, font=font)
            if rng.random() < 0.45:
                draw.rounded_rectangle((box[0] - 12, box[1] - 8, box[2] + 12, box[3] + 8), 8,
                                       fill=(10, 12, 20, rng.choice([110, 160, 210])))
            draw.text((x, y), text, font=font, fill=colour + (rng.choice([255, 255, 200]),),
                      stroke_width=rng.choice([0, 0, 0, 1, 2]), stroke_fill=(0, 0, 0, 255))
        elif kind < 0.8:
            draw.line((x, y, x + rng.randint(-300, 300), y + rng.randint(-200, 200)), fill=colour + (255,), width=rng.randint(1, 4))
        elif kind < 0.9:
            side = rng.randint(12, 70)
            draw.ellipse((x, y, x + side, y + side), outline=colour + (255,), width=rng.randint(1, 5))
        else:
            draw.rectangle((x, y, x + rng.randint(20, 260), y + rng.randint(4, 40)), outline=colour + (255,), width=rng.randint(1, 3))
    return layer


def palette(rng):
    hue = rng.random()

    def colour(saturation, value):
        return tuple(int(255 * v) for v in colorsys.hsv_to_rgb(hue, saturation, value))
    return dict(back=colour(rng.uniform(.1, .8), rng.uniform(.03, .35)), panel=colour(rng.uniform(.1, .7), rng.uniform(.1, .55)),
                line=colour(rng.uniform(.1, .9), rng.uniform(.5, 1)), hot=colour(rng.uniform(.6, 1), 1),
                text=rng.choice([(255, 255, 255), (235, 235, 235), (20, 20, 24), colour(.15, .95)]))


def behind_menu(sources, rng):
    if rng.random() < 0.45:
        picture = Image.open(rng.choice(sources)).convert('RGB')
        if picture.size[0] > 4500:
            x, y = rng.randrange(0, picture.size[0] - SIZE[0]), rng.randrange(1200, 2300)
            picture = picture.crop((x, y, x + SIZE[0], y + SIZE[1]))
        else:
            picture = picture.resize(SIZE, Image.LANCZOS)
        if rng.random() < 0.5:
            picture = picture.filter(ImageFilter.GaussianBlur(rng.choice([4, 8, 16])))
        return Image.blend(picture, Image.new('RGB', SIZE, palette(rng)['back']), rng.uniform(0, .75))
    a, b = np.array(palette(rng)['back'], float), np.array(palette(rng)['panel'], float)
    t = np.linspace(0, 1, SIZE[0])[None, :, None] * rng.uniform(-1, 1) + np.linspace(0, 1, SIZE[1])[:, None, None] * rng.uniform(-1, 1)
    t = (t - t.min()) / (np.ptp(t) + 1e-6)
    return Image.fromarray((a * (1 - t) + b * t).round().astype(np.uint8))


def panel(rng):
    """A window with lines of text, bars and icons"""
    layer = Image.new('RGBA', SIZE, (0, 0, 0, 0))
    draw, colours = ImageDraw.Draw(layer), palette(rng)
    x, y, w, h = rng.randint(-60, SIZE[0] - 260), rng.randint(-40, SIZE[1] - 160), rng.randint(180, 1000), rng.randint(60, 640)
    if rng.random() < .85:
        draw.rounded_rectangle((x, y, x + w, y + h), rng.choice([0, 0, 4, 10, 24]), fill=colours['panel'] + (rng.choice([90, 150, 200, 235, 255]),),
                               outline=colours['line'] + (255,) if rng.random() < .6 else None, width=rng.choice([1, 2, 3, 4]))
    size = rng.choice([14, 16, 18, 20, 22, 26, 30, 36, 48, 72])
    font, icons = ImageFont.truetype(rng.choice(FONTS), size), ImageFont.truetype(ICON_FONT, int(size * 1.4))
    line = y + 10
    while line < y + h - size and line < SIZE[1]:
        kind = rng.random()
        if kind < .75:
            words = ' '.join(rng.choice(WORDS) for _ in range(max(1, min(9, int(w / size / 6)))))
            draw.text((x + 14, line), words, font=font, fill=colours['text'] + (255,),
                      stroke_width=rng.choice([0, 0, 0, 0, 1, 2]) if size > 20 else 0, stroke_fill=(0, 0, 0, 255))
        elif kind < .85:
            draw.rectangle((x + 14, line, x + w - 14, line + size * .6), fill=(30, 30, 30, 200))
            draw.rectangle((x + 14, line, x + 14 + (w - 28) * rng.random(), line + size * .6), fill=colours['hot'] + (255,))
        else:
            for i in range(int(w / size / 2)):
                draw.text((x + 14 + i * size * 1.9, line - 4), rng.choice(ICONS), font=icons,
                          fill=(colours['hot'] if rng.random() < .4 else colours['line']) + (255,))
        line += int(size * rng.uniform(1.25, 2.2))
    return layer


def map_of_streets(rng):
    layer = Image.new('RGBA', SIZE, (0, 0, 0, 0))
    draw, colours = ImageDraw.Draw(layer), palette(rng)
    x, y, side = rng.randint(20, 1500), rng.randint(20, 700), rng.randint(120, 340)
    draw.rectangle((x, y, x + side, y + side), fill=colours['back'] + (230,), outline=colours['line'] + (255,), width=3)
    for _ in range(rng.randint(8, 40)):
        points = [(x + rng.randint(0, side), y + rng.randint(0, side)) for _ in range(rng.randint(2, 4))]
        draw.line(points, fill=palette(rng)['line'] + (255,), width=rng.randint(1, 5))
    for _ in range(rng.randint(4, 30)):
        a, b, dot = x + rng.randint(0, side), y + rng.randint(0, side), rng.randint(2, 8)
        draw.ellipse((a, b, a + dot, b + dot), fill=palette(rng)['hot'] + (255,))
    return layer


def menu(sources, rng):
    picture = behind_menu(sources, rng).convert('RGBA')
    for _ in range(rng.randint(3, 9)):
        picture = Image.alpha_composite(picture, panel(rng))
    if rng.random() < .5:
        picture = Image.alpha_composite(picture, map_of_streets(rng))
    if rng.random() < .35:  # Pixel art
        count, side = rng.randint(12, 40), rng.choice([3, 4, 6, 8, 10, 16])
        cells = np.random.default_rng(rng.randrange(1 << 30)).integers(0, 5, (count, count))
        art = Image.fromarray(np.array([palette(rng)['line'] for _ in range(5)], np.uint8)[cells])
        picture.paste(art.resize((count * side, count * side), Image.NEAREST), (rng.randint(0, 1500), rng.randint(0, 800)))
    picture = picture.convert('RGB')
    if rng.random() < .24:  # It moves
        by = rng.randint(-3, 3) * 2, rng.randint(-6, 6) * 2
        return [picture, Image.fromarray(np.roll(np.asarray(picture), by, (0, 1)))] * 2 + [picture]
    return [picture] * 5


def planes(picture):
    """BT.709 with a luma from 16 to 235, and the colours at half the size"""
    r, g, b = np.moveaxis(np.asarray(picture).astype(np.float32), 2, 0)
    y = .2126 * r + .7152 * g + .0722 * b

    def level(plane, zero, span):
        return np.clip(np.round(zero + plane * span / 255), 0, 255).astype(np.uint8)

    def half(plane):
        return (plane[::2, ::2] + plane[1::2, ::2] + plane[::2, 1::2] + plane[1::2, 1::2]) / 4
    return level(y, 16, 219), level(half((b - y) / 1.8556), 128, 224), level(half((r - y) / 1.5748), 128, 224)


def compressed(frames, qp):
    """The luma of the frames after H.265"""
    h, w = frames[0][0].shape
    options = f'bframes=0:qp={qp}:ipratio=1.0:keyint=-1:log-level=none:pools=1:frame-threads=1'
    video = ['-f', 'rawvideo', '-pix_fmt', 'yuv420p']
    bits = subprocess.run(['ffmpeg', '-loglevel', 'error', *video, '-s', f'{w}x{h}', '-r', '60', '-i', '-', '-c:v', 'libx265', '-preset',
                           'superfast', '-tune', 'zerolatency', '-x265-params', options, '-f', 'hevc', '-'],
                          input=b''.join(p.tobytes() for f in frames for p in f), capture_output=True, check=True).stdout
    raw = subprocess.run(['ffmpeg', '-loglevel', 'error', '-f', 'hevc', '-i', '-', *video, '-'], input=bits, capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(-1, w * h * 3 // 2)[:, :w * h].reshape(-1, h, w)


def make(job):
    """Two pairs of the same scene: the third and the fifth frame, that already have the marks of the ones before"""
    number, path, sources = job
    rng = random.Random(number)
    if path:
        frames = film_or_photo(path, rng)
        if np.asarray(frames[2]).mean() < 6:
            return None
        if rng.random() < 0.4:
            layer = written_over(frames[0].size, rng)
            frames = [Image.alpha_composite(f.convert('RGBA'), layer).convert('RGB') for f in frames]
    else:
        frames = menu(sources, rng)
    w, h = frames[0].size
    how = rng.choice(SMALLER)
    small = [planes(f.resize((w // 2, h // 2), how)) for f in frames]
    qp = 0 if rng.random() < 0.08 else rng.choice(QPS)
    lumas = compressed(small, qp) if qp else [p[0] for p in small]
    return [(planes(frames[i])[0], np.asarray(lumas[i]), qp, path is None) for i in (2, 4)]


def main():
    folder = Path(sys.argv[1])
    films, photos = sorted(folder.glob('films/*_0.png')), sorted(folder.glob('photos/*.jpg'))
    paths = films + photos * 3 + [f for f in films if 'sintel' in f.name] + [None] * MENUS
    jobs = [(i, path, films + photos) for i, path in enumerate(paths)]
    index, at = [], [0, 0]
    with open(folder / 'hr.bin', 'wb') as large, open(folder / 'lr.bin', 'wb') as small, cf.ProcessPoolExecutor(4) as pool:
        for made in pool.map(make, jobs):
            for hr, lr, qp, is_menu in made or []:
                index.append((*at, *hr.shape, qp, int(is_menu)))
                large.write(hr.tobytes())
                small.write(lr.tobytes())
                at = [at[0] + hr.size, at[1] + lr.size]
    np.save(folder / 'index.npy', np.array(index, np.int64))
    print(len(index), 'pairs,', sum(row[5] for row in index), 'of them menus')


if __name__ == '__main__':
    main()
