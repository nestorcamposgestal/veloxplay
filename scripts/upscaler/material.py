#!/usr/bin/env python3
"""material.py <folder>: downloads the free pictures that VeloxSR learns from (about 7 GB).

Runs of five frames of three films of the Blender Foundation (CC BY) and panoramas of Poly Haven (CC0).
"""
import concurrent.futures as cf
import json
import random
import subprocess
import sys
from pathlib import Path

FILMS = (  # name, address, first and last frame with a picture, runs
    ('bbb', 'https://media.xiph.org/BBB/BBB-1080-png/big_buck_bunny_%05d.png', 500, 13800, 44),
    ('sintel', 'https://media.xiph.org/sintel/sintel-4k-png/%08d.png', 2700, 18800, 56),
    ('ed', 'https://media.xiph.org/ED/ED-1080-png/%05d.png', 900, 14500, 34),
)
PHOTOS = (('urban', 34), ('nature', 22), ('indoor', 20))


def curl(url, *options):
    return subprocess.run(['curl', '-sS', '-f', '-m', '120', '--retry', '3', '-A', 'image-fetch/1.0', *options, url],
                          capture_output=True)


def download(job):
    url, out = job
    if out.exists():
        return 0
    part = out.with_name(out.name + '.part')
    if curl(url, '-o', str(part)).returncode:
        print('failed', url)
        return 1
    part.rename(out)
    return 0


def panorama(job):
    name, out = job
    return download((json.loads(curl(f'https://api.polyhaven.com/files/{name}').stdout)['tonemapped']['url'], out))


def main():
    folder = Path(sys.argv[1])
    films, photos = folder / 'films', folder / 'photos'
    films.mkdir(parents=True, exist_ok=True)
    photos.mkdir(exist_ok=True)

    random.seed(5)
    jobs = []
    for name, url, first, last, runs in FILMS:
        step = (last - first) / runs
        for run in range(runs):
            start = int(first + step * (run + random.random() * 0.7))
            jobs += [(url % (start + i), films / f'{name}_{run:02d}_{i}.png') for i in range(5)]
    with cf.ThreadPoolExecutor(10) as pool:
        failed = sum(pool.map(download, jobs))
    print(len(jobs), 'frames, failed', failed)

    random.seed(3)
    assets = json.loads(curl('https://api.polyhaven.com/assets?t=hdris').stdout)
    names = [k for k, v in assets.items() if set(v.get('categories', [])) & {'urban', 'nature', 'indoor', 'outdoor'}]
    random.shuffle(names)
    chosen = []
    for category, count in PHOTOS:
        chosen += [k for k in names if category in assets[k]['categories'] and k not in chosen][:count]
    with cf.ThreadPoolExecutor(6) as pool:
        failed = sum(pool.map(panorama, [(k, photos / f'{k}.jpg') for k in chosen]))
    print(len(chosen), 'panoramas, failed', failed)


if __name__ == '__main__':
    main()
