"""The network of VeloxSR, and its text for the app (gui/src/veloxsr.cpp draws it).

It works on blocks of 2x2 pixels, so that the graphics card reads and writes a quarter of what a network on
single pixels does: 3x3 layers from the block to the maps and between maps, and one more to the 4x4 pixels that
the block becomes. Most of the maps are only used at the block itself, which costs far less than around it.
"""
import torch
from torch import nn
from torch.nn import functional as F


class Conv(nn.Module):
    """A 3x3 layer that learns as the product of two larger ones, which helps, and is used as a single one.

    around: the inputs that it sees in the 3x3 blocks. The rest, only in the one at the centre.
    """

    def __init__(self, before, maps, around, keep=False, wide=96):
        super().__init__()
        mask = torch.zeros(1, before, 3, 3)
        mask[:, :, 1, 1] = 1
        mask[:, list(around)] = 1
        self.register_buffer('mask', mask, persistent=False)
        self.a = nn.Parameter(torch.empty(wide, before, 3, 3))
        self.b = nn.Parameter(torch.empty(maps, wide))
        self.direct = nn.Parameter(torch.zeros(maps, before, 3, 3))
        self.bias = nn.Parameter(torch.zeros(maps))
        nn.init.kaiming_uniform_(self.a, a=5 ** .5)
        nn.init.kaiming_uniform_(self.b, a=5 ** .5)
        if keep:  # Starts by adding to the maps before it
            with torch.no_grad():
                for i in range(min(before, maps)):
                    self.direct[i, i, 1, 1] = 1

    def weight(self):
        return (torch.einsum('ow,wixy->oixy', self.b, self.a) + self.direct) * self.mask

    def forward(self, x):
        return F.conv2d(x, self.weight(), self.bias)


class Net(nn.Module):
    def __init__(self, maps=12, layers=2, near=8):
        super().__init__()
        self.maps, self.layers, self.near = maps, layers, near
        self.first = Conv(4, maps, range(4))
        self.between = nn.ModuleList(Conv(maps, maps, range(near), keep=True) for _ in range(layers))
        self.last = Conv(maps + 4, 16, range(maps, maps + 4))
        self.slopes = nn.ParameterList(nn.Parameter(torch.full((1, maps, 1, 1), 0.2)) for _ in range(layers + 1))
        with torch.no_grad():  # Starts by repeating each pixel
            for i in range(16):
                self.last.direct[i, maps + (i // 8) * 2 + (i % 4) // 2, 1, 1] = 1

    @property
    def border(self):
        """Pixels that it loses at each side of the small picture"""
        return 2 * (self.layers + 2)

    def activation(self, x, i):
        zero = torch.zeros(())
        return torch.max(x, zero) + self.slopes[i] * torch.min(x, zero)

    def forward(self, luma):
        blocks = F.pixel_unshuffle(luma, 2)
        x = self.activation(self.first(blocks), 0)
        for i, layer in enumerate(self.between):
            x = self.activation(layer(x), i + 1)
        edge = self.layers + 1
        return F.pixel_shuffle(self.last(torch.cat([x, blocks[:, :, edge:-edge, edge:-edge]], 1)), 4)

    def whole(self, luma):
        """A whole picture, with its edges repeated"""
        height, width = luma.shape[-2:]
        b = self.border
        return self(F.pad(luma, (b, b + width % 2, b, b + height % 2), mode='replicate'))[..., :2 * height, :2 * width]


@torch.no_grad()
def text(net):
    """The weights as the app reads them. The network learns with a luma from 0 to 1, and there black is 16/255
    and white 235/255. A map with a slope over 1 is the same upside down with its inverse, and then the card
    needs one operation less."""
    def line(values):
        return ' '.join('0' if v == 0 else f'{v:.6g}' for v in values.flatten().tolist())
    black, span = 16 / 255, 219 / 255
    layers = [net.first, *net.between, net.last]
    out, turned = [f'maps {net.maps} layers {net.layers}'], None
    for i, layer in enumerate(layers):
        weight, bias = layer.weight().clone(), layer.bias.clone()
        if i == 0:
            bias -= black / span * weight.sum((1, 2, 3))
            weight /= span
        else:
            weight[:, :net.maps] *= turned[None, :, None, None]
        if layer is net.last:
            bias = bias * span + black - black * weight[:, net.maps:].sum((1, 2, 3))
            weight[:, :net.maps] *= span
        else:
            slope = net.slopes[i].flatten()
            steep = slope > 1
            by = torch.where(steep, -slope, torch.ones_like(slope))
            weight, bias = weight * by[:, None, None, None], bias * by
            turned = torch.where(steep, -1., 1.)
        out += [f'layer {weight.shape[1]} {weight.shape[0]}', line(bias)]
        out += [line(weight[a, b]) for a in range(weight.shape[0]) for b in range(weight.shape[1])]
        if layer is not net.last:
            out.append(line(torch.where(steep, 1 / slope, slope)))
    return '\n'.join(out) + '\n'
