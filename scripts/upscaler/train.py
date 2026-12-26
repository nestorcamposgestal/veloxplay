#!/usr/bin/env python3
"""train.py <folder> <weights.txt> [--steps N] [--threads N] …: teaches VeloxSR with the pairs of pairs.py.

It writes the weights as the app reads them, in gui/res/shaders/VeloxSR.txt, below the lines with # that the
file had, and leaves <name>.pt in the folder, to go on from it with --start.
"""
import argparse
import math
import multiprocessing
import time
from pathlib import Path

import numpy as np
import torch
from torch.nn import functional as F

from network import Net, text

MARGIN = 8  # Pixels around the large part, for its sharpening


def batches(queue, seed, folder, batch, patch, border):
    """Random parts of the pictures, turned in the eight ways. Of two places it often takes the one with more detail."""
    rng = np.random.default_rng(seed)
    index = np.load(folder / 'index.npy')
    large, small = np.memmap(folder / 'hr.bin', np.uint8, 'r'), np.memmap(folder / 'lr.bin', np.uint8, 'r')
    kinds = np.flatnonzero(index[:, 5] == 0), np.flatnonzero(index[:, 5] == 1)
    side, wide = patch + 2 * border, 2 * patch + 2 * MARGIN

    def part():
        at_large, at_small, height, width = index[rng.choice(kinds[rng.random() < 0.28])][:4]
        h, w = height // 2, width // 2
        picture = small[at_small:at_small + h * w].reshape(h, w)
        places = [(2 * rng.integers(0, (h - side) // 2 + 1), 2 * rng.integers(0, (w - side) // 2 + 1))
                  for _ in range(2 if rng.random() < 0.7 else 1)]
        y, x = max(places, key=lambda p: picture[p[0]:p[0] + side:3, p[1]:p[1] + side:3].std())
        a = picture[y:y + side, x:x + side]
        y, x = 2 * (y + border) - MARGIN, 2 * (x + border) - MARGIN
        b = large[at_large:at_large + height * width].reshape(height, width)[y:y + wide, x:x + wide]
        turn, mirror = rng.integers(4), rng.random() < 0.5
        return [np.rot90(p[:, ::-1] if mirror else p, turn) for p in (a, b)]
    while True:
        a, b = zip(*(part() for _ in range(batch)))
        queue.put((np.stack(a), np.stack(b)))


def blurred(x, sigma):
    r = MARGIN
    line = torch.exp(-(torch.arange(-r, r + 1) / sigma) ** 2 / 2)
    line = line / line.sum()
    return F.conv2d(F.conv2d(x, line[None, None, None]), line[None, None, :, None])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('folder', type=Path)
    parser.add_argument('weights', type=Path)
    parser.add_argument('--maps', type=int, default=12)
    parser.add_argument('--layers', type=int, default=2)
    parser.add_argument('--near', type=int, default=8, help='maps that each layer sees around the block')
    parser.add_argument('--steps', type=int, default=50000)
    parser.add_argument('--batch', type=int, default=16)
    parser.add_argument('--patch', type=int, default=64, help='side of each part of the small picture')
    parser.add_argument('--rate', type=float, default=2e-3)
    parser.add_argument('--sharpen', type=float, default=0.7, help='how much more detail to aim at than the original has')
    parser.add_argument('--sigma', type=float, default=2.0, help='size of that detail, in large pixels')
    parser.add_argument('--limit', type=float, default=0.05, help='the most that it can add, so that edges have no halo')
    parser.add_argument('--start', type=Path, help='another .pt to go on from')
    parser.add_argument('--seed', type=int, default=1)
    parser.add_argument('--threads', type=int, default=2)
    o = parser.parse_args()

    notes = ''.join(line for line in o.weights.read_text().splitlines(True) if line.startswith('#')) if o.weights.exists() else ''
    torch.set_num_threads(o.threads)
    torch.manual_seed(o.seed)
    net = Net(o.maps, o.layers, o.near)
    if o.start:
        net.load_state_dict(torch.load(o.start)['state'])
    average = {k: v.detach().clone() for k, v in net.state_dict().items()}
    queue = multiprocessing.Queue(12)
    multiprocessing.Process(target=batches, args=(queue, o.seed, o.folder, o.batch, o.patch, net.border), daemon=True).start()

    optimizer = torch.optim.Adam(net.parameters(), o.rate, betas=(.9, .99))
    schedule = torch.optim.lr_scheduler.LambdaLR(optimizer, lambda i: min(1, (i + 1) / 1000) * (
        .01 + .99 * (1 + math.cos(math.pi * min(1, i / o.steps))) / 2))
    start, total, m = time.time(), 0., MARGIN
    for step in range(1, o.steps + 1):
        small, large = queue.get()
        small = (torch.from_numpy(small.copy()).float()[:, None] - 16) / 219
        large = (torch.from_numpy(large.copy()).float()[:, None] - 16) / 219
        small = small + (torch.rand_like(small) - .5) / 219  # In the app, debanding leaves values between levels
        aim = large[..., m:-m, m:-m]
        if o.sharpen:
            aim = aim + o.limit * torch.tanh(o.sharpen / o.limit * (aim - blurred(large, o.sigma)))
        loss = ((net(small) - aim) ** 2 + 1e-6).sqrt().mean()
        optimizer.zero_grad()
        loss.backward()
        torch.nn.utils.clip_grad_norm_(net.parameters(), .5)
        optimizer.step()
        schedule.step()
        total += loss.item()
        with torch.no_grad():
            for k, v in net.state_dict().items():
                average[k].lerp_(v, 1 - min(.999, step / (step + 10)))
        if step % 1000 == 0 or step == o.steps:
            print(f'{step} loss {total / (step % 1000 or 1000):.5f} {time.time() - start:.0f} s', flush=True)
            total = 0.
        if step % 5000 == 0 or step == o.steps:
            result = Net(o.maps, o.layers, o.near)
            result.load_state_dict(average)
            torch.save(dict(state=average, maps=o.maps, layers=o.layers, near=o.near), o.folder / (o.weights.stem + '.pt'))
            o.weights.write_text(notes + text(result))


if __name__ == '__main__':
    main()
