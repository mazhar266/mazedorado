"""Pictures of twigs, fronds, grass and big leaves, arranged from single scanned leaves (ambientCG, CC0).

Each leaf is cut out of its atlas and laid on a twig with its own angle, size, shade and tilt; its normal map turns along.
A picture of twigs has four squares: two twigs for the branches near by, two whole boughs for the tree further away.
The foot of each twig is in the middle of the lower edge of its square.
"""
from collections import deque
from functools import lru_cache
import argparse
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

from geometry import ROOT

cache = ROOT.parents[1] / "build" / "1971-originals"
files = {"LeafSet022": "2K", "LeafSet013": "2K", "Foliage001": "2K", "Foliage006": "2K"}


def load(name, channel, mode="RGB"):
    return Image.open(cache / f"{name}_{files.get(name, '1K')}-JPG_{channel}.jpg").convert(mode)


@lru_cache(None)
def cut(name, turned=False):
    """Every leaf of an atlas as (colour, normal, alpha), its stalk at the bottom; numbers from 0 to 1."""
    colour, normal, alpha = load(name, "Color"), load(name, "NormalGL"), load(name, "Opacity", "L")
    small = np.asarray(alpha.resize((256, 256), Image.BOX)) > 90
    label, found = np.zeros(small.shape, int), []
    for start in zip(*np.nonzero(small)):
        if label[start]:
            continue
        queue, pixels = deque([start]), []
        label[start] = 1
        while queue:
            r, c = queue.popleft()
            pixels.append((r, c))
            for a, b in ((r + 1, c), (r - 1, c), (r, c + 1), (r, c - 1), (r + 1, c + 1), (r - 1, c - 1), (r + 1, c - 1), (r - 1, c + 1)):
                if 0 <= a < 256 and 0 <= b < 256 and small[a, b] and not label[a, b]:
                    label[a, b] = 1
                    queue.append((a, b))
        if len(pixels) > 60:
            rows, cols = zip(*pixels)
            found.append((min(cols) - 1, min(rows) - 1, max(cols) + 2, max(rows) + 2))
    k = colour.width / 256
    leaves = []
    for box in found:
        box = [round(max(0, min(256, v)) * k) for v in box]
        c, n, a = (np.asarray(im.crop(box), dtype=np.float32) / 255 for im in (colour, normal, alpha))
        n = n * 2 - 1
        if turned:                                                  # the stalk is on the left: turn it down
            c, n, a = np.rot90(c), np.rot90(n), np.rot90(a)
            n = np.stack([-n[..., 1], n[..., 0], n[..., 2]], -1)
        leaves.append((c, n, a))
    return leaves


def tinted(leaves, target, keep=.55):
    """Moves the mean colour of a leaf to `target` (sRGB), and keeps a part of the differences between the leaves."""
    out = []
    target = np.array(target) / 255
    for c, n, a in leaves:
        mean = (c * a[..., None]).sum((0, 1)) / a.sum()
        goal = target * (1 - keep * .4) + mean / max(mean.mean(), .01) * target.mean() * keep * .4
        light = (c / np.maximum(mean, .02) - 1) * .8 + 1
        out.append((np.clip(goal * light, 0, 1), n, a))
    return out


class Canvas:
    def __init__(self, width, height, scale=2):
        self.k, self.w, self.h = scale, width * scale, height * scale
        self.c, self.n, self.a = np.zeros((self.h, self.w, 3), np.float32), np.zeros((self.h, self.w, 3), np.float32), np.zeros((self.h, self.w), np.float32)

    def stamp(self, leaf, x, y, angle, length, narrow=1., light=1., tilt=(0, 0), bend=0.):
        """Lays a leaf with its stalk at x, y (pixels, y down). Angle 0 points up, positive to the right."""
        c, n, a = leaf
        x, y, length = x * self.k, y * self.k, length * self.k
        s = length / a.shape[0]
        half = max(a.shape[1] * s * narrow / 2, .8)
        reach = length + half * 2 + abs(bend) * length
        x0, x1 = max(0, int(x - reach)), min(self.w, int(x + reach) + 1)
        y0, y1 = max(0, int(y - reach)), min(self.h, int(y + reach) + 1)
        if x0 >= x1 or y0 >= y1:
            return
        yy, xx = np.mgrid[y0:y1, x0:x1].astype(np.float32)
        dx, dy = xx - x, y - yy
        sin, cos = math.sin(angle), math.cos(angle)
        along, across = dx * sin + dy * cos, dx * cos - dy * sin
        t = along / length
        across = across - bend * length * t * t
        u, v = (across / (half * 2) + .5) * a.shape[1] - .5, (1 - t) * a.shape[0] - .5
        ok = (u > 0) & (v > 0) & (u < a.shape[1] - 1.01) & (v < a.shape[0] - 1.01)
        if not ok.any():
            return
        u, v = u[ok], v[ok]
        # Averages over the pixels that fall together, so that thin leaves do not break up.
        i, j = u.astype(int), v.astype(int)
        fu, fv = (u - i)[..., None], (v - j)[..., None]

        def read(p):
            p = p if p.ndim == 3 else p[..., None]
            return (p[j, i] * (1 - fu) + p[j, i + 1] * fu) * (1 - fv) + (p[j + 1, i] * (1 - fu) + p[j + 1, i + 1] * fu) * fv
        alpha = read(a)[..., 0]
        m = read(n)
        nx, ny = m[:, 0] * cos + m[:, 1] * sin + tilt[0], -m[:, 0] * sin + m[:, 1] * cos + tilt[1]
        normal = np.stack([nx, ny, m[:, 2]], -1)
        rows, cols = np.nonzero(ok)
        rows, cols = rows + y0, cols + x0
        keep = 1 - alpha[:, None]
        self.c[rows, cols] = self.c[rows, cols] * keep + np.clip(read(c) * light, 0, 1) * alpha[:, None]
        self.n[rows, cols] = self.n[rows, cols] * keep + normal * alpha[:, None]
        self.a[rows, cols] = self.a[rows, cols] * keep[:, 0] + alpha

    def stem(self, points, r0, r1, colour):
        """A thin round branch through points in pixels."""
        points = np.array(points, float)
        for i, (p, q) in enumerate(zip(points, points[1:])):
            t = i / (len(points) - 1)
            r = (r0 + (r1 - r0) * t) * self.k
            p, q = p * self.k, q * self.k
            x0, y0 = np.maximum(np.minimum(p, q) - r - 1, 0).astype(int)
            x1, y1 = (np.maximum(p, q) + r + 2).astype(int)
            yy, xx = np.mgrid[y0:min(y1, self.h), x0:min(x1, self.w)]
            if not yy.size:
                continue
            d = q - p
            w = np.clip(((xx - p[0]) * d[0] + (yy - p[1]) * d[1]) / max(d @ d, 1e-6), 0, 1)
            ox, oy = xx - p[0] - d[0] * w, yy - p[1] - d[1] * w
            e = np.hypot(ox, oy)
            alpha = np.clip(r + .5 - e, 0, 1)[..., None]
            dome = np.stack([ox / max(r, .5), -oy / max(r, .5), np.sqrt(np.clip(1 - (e / max(r, .5)) ** 2, .05, 1))], -1)
            part = np.s_[y0:min(y1, self.h), x0:min(x1, self.w)]
            self.c[part] = self.c[part] * (1 - alpha) + np.array(colour) / 255 * (.7 + .4 * dome[..., 2:]) * alpha
            self.n[part] = self.n[part] * (1 - alpha) + dome * alpha
            self.a[part] = self.a[part] * (1 - alpha[..., 0]) + alpha[..., 0]

    def leaf(self):
        """The finished picture as something that can be laid again."""
        s = np.maximum(self.a, 1e-4)[..., None]
        return self.c / s, self.n / s, self.a

    def shrink(self):
        k = self.k
        mean = lambda p: p.reshape(self.h // k, k, self.w // k, k, -1).mean((1, 3))
        a = mean(self.a)[..., 0]
        s = np.maximum(a, 1e-4)[..., None]
        n = mean(self.n) / s
        return mean(self.c) / s, n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-4), a


def spread(c, a):
    """Continues colours into the empty parts, so that no rim shows in the smaller levels."""
    levels = [(c * a[..., None], a)]
    while min(levels[-1][1].shape) > 1:
        p, q = levels[-1]
        h, w = q.shape[0] // 2, q.shape[1] // 2
        levels.append((p.reshape(h, 2, w, 2, 3).mean((1, 3)), q.reshape(h, 2, w, 2).mean((1, 3))))
    fill = levels[-1][0] / np.maximum(levels[-1][1], 1e-4)[..., None]
    for p, q in reversed(levels[:-1]):
        fill = np.repeat(np.repeat(fill, 2, 0), 2, 1)[:q.shape[0], :q.shape[1]]
        q = q[..., None]
        fill = np.where(q > .004, p / np.maximum(q, .004), fill) * np.clip(q * 4, 0, 1) + fill * (1 - np.clip(q * 4, 0, 1))
    return fill


def write(name, tiles, columns=2, normal=512):
    """Joins squares of pictures to one, and writes colour with alpha, and the normal map."""
    done = [t.shrink() if isinstance(t, Canvas) else t for t in tiles]
    rows = [np.concatenate(r, 1) for r in
            ([np.concatenate([spread(c, a), a[..., None], (n if n.shape[-1] == 3 else n[..., :3]) * np.where(a > .02, 1, 0)[..., None]], -1)
              for c, n, a in done[i:i + columns]] for i in range(0, len(done), columns))]
    whole = np.concatenate(rows, 0)
    colour = Image.fromarray(np.uint8(np.clip(whole[..., :4], 0, 1) * 255 + .5), "RGBA")
    colour.save(ROOT / "images" / (name + ".png"), optimize=True)
    flat = whole[..., 4:7]
    bare = np.abs(flat).sum(-1, keepdims=True) < .05
    flat = np.where(bare, np.array([0, 0, 1.]), flat)
    im = Image.fromarray(np.uint8(np.clip(flat * .5 + .5, 0, 1) * 255 + .5))
    k = normal / max(im.size)
    im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS).save(ROOT / "images" / (name + "_normal.jpg"), quality=90, subsampling=0)


def twig(rng, leaves, count, size, length, spreading, whorl=0., hang=0., side=3, narrow=(.75, 1.05), stalk=(74, 66, 42), canvas=512):
    """A twig with `count` leaves of `size` pixels. whorl: how many of them sit at the ends of its branches."""
    c = Canvas(canvas, canvas)
    branches = []
    lean = rng.uniform(-.2, .2)
    main = [(canvas / 2 + lean * canvas * .3 * t * t + math.sin(t * 5 + lean * 9) * 5, canvas - 2 - length * t) for t in np.linspace(0, 1, 12)]
    branches.append(main)
    for i in range(side):
        t = rng.uniform(.18, .82)
        x, y = main[int(t * 11)]
        way = (1 if i % 2 else -1) * rng.uniform(.5, 1.05)
        reach = length * rng.uniform(.3, .55) * (1.1 - t * .5)
        branches.append([(x + math.sin(way) * reach * s, y - math.cos(way) * reach * s - reach * .12 * s * s) for s in np.linspace(0, 1, 7)])
    for b in branches:
        c.stem(b, 3.2 if b is main else 2.1, 1, stalk)
    marks = []
    for i in range(count):
        b = branches[rng.integers(len(branches))] if rng.random() > .38 else main
        t = 1 - rng.random() * .12 if rng.random() < whorl else rng.uniform(.2, 1)
        p = np.array(b)
        k = t * (len(b) - 1)
        j = min(int(k), len(b) - 2)
        x, y = p[j] + (p[j + 1] - p[j]) * (k - j)
        way = math.atan2(p[j + 1][0] - p[j][0], p[j][1] - p[j + 1][1])
        marks.append((x, y, way + rng.normal(0, spreading) * (1.25 if t > .85 else 1), t))
    order = rng.permutation(len(marks))
    for k, i in enumerate(order):                                   # the last ones lie on top and get more light
        x, y, way, t = marks[i]
        top = k / len(marks)
        way = way + hang * math.sin(way) * .8
        x, y = x - math.sin(way) * size * .07, y + math.cos(way) * size * .07              # the stalk reaches into the twig
        c.stamp(leaves[rng.integers(len(leaves))], x, y, way, size * rng.uniform(.72, 1.15), rng.uniform(*narrow),
                (.62 + .42 * top) * rng.uniform(.86, 1.12), rng.normal(0, .34, 2), rng.uniform(-.14, .14))
    return c


def bough(rng, twigs, count, size, canvas=512):
    """Many twigs together: a whole branch for a tree that is further away."""
    c = Canvas(canvas, canvas)
    pictures = [t.leaf() for t in twigs]
    main = [(canvas / 2 + math.sin(t * 3 + 1) * 14, canvas - 2 - canvas * .72 * t) for t in np.linspace(0, 1, 9)]
    c.stem(main, 5, 2, (66, 58, 42))
    for k in range(count):
        t = .12 + .88 * ((k * .618) % 1)
        x, y = main[min(8, int(t * 8))]
        way = rng.uniform(-1.45, 1.45) * (1.12 - .5 * t)
        c.stamp(pictures[rng.integers(len(pictures))], x, y, way, size * rng.uniform(.75, 1.1) * (1.05 - .25 * t), rng.uniform(.7, 1) * (1 if rng.random() < .5 else 1),
                (.66 + .38 * k / count) * rng.uniform(.9, 1.1), rng.normal(0, .25, 2))
    return c


def feather(rng, leaflet, pairs, canvas=512):
    """A leaf made of many small ones, as on tamarind, rain tree or flame tree; three of them on a twig."""
    c = Canvas(canvas, canvas)
    c.stem([(canvas / 2, canvas - 2), (canvas / 2 + 6, canvas * .5), (canvas / 2 - 8, canvas * .14)], 3, 1, (80, 74, 46))
    for f in range(9):
        t = f / 9
        side = 1 if f % 2 else -1
        x, y = canvas / 2 + 6 * math.sin(t * 3), canvas * (.9 - .74 * t)
        way = side * rng.uniform(.75, 1.25) * (1 - .55 * t)
        reach = canvas * rng.uniform(.36, .46) * (1 - .25 * t)
        rib = [(x + math.sin(way) * reach * s, y - math.cos(way) * reach * s + reach * .22 * s * s) for s in np.linspace(0, 1, 14)]
        c.stem(rib, 1.3, .6, (104, 112, 58))
        shade = rng.uniform(.72, 1.1)
        for i in range(pairs):
            s = .08 + .9 * i / pairs
            k = min(int(s * 13), 12)
            bx, by = rib[k][0] + (rib[k + 1][0] - rib[k][0]) * (s * 13 - k), rib[k][1] + (rib[k + 1][1] - rib[k][1]) * (s * 13 - k)
            along = math.atan2(rib[k + 1][0] - rib[k][0], rib[k][1] - rib[k + 1][1])
            for q in (-1, 1):
                c.stamp(leaflet[rng.integers(len(leaflet))], bx, by, along + q * 1.12, canvas * .062 * (1 - .5 * abs(s - .45)), .62,
                        shade * rng.uniform(.85, 1.12), (q * .22, rng.normal(0, .15)))
    return c


def straight(leaf, width, height):
    """A blade that fills its strip from edge to edge: for blades whose outline is geometry."""
    c, n, a = leaf
    out, bump = np.zeros((height, width, 3), np.float32), np.zeros((height, width, 3), np.float32)
    rows = np.nonzero((a > .5).sum(1) > 2)[0]
    for r in range(height):
        k = rows[int(r / height * (len(rows) - 1))]
        inside = np.nonzero(a[k] > .5)[0]
        x = np.linspace(inside[0] + 1.5, max(inside[-1] - 1.5, inside[0] + 1.6), width)
        i = np.clip(x.astype(int), 0, c.shape[1] - 1)
        out[r], bump[r] = c[k, i], n[k, i]
    return out, bump


def blades():
    """Eight strips side by side: five blades of grass and rice, a leaflet of a palm, a reed, and a dry one."""
    grass = tinted(cut("Foliage001"), (122, 156, 66), .5)
    broad = tinted(cut("Foliage006"), (136, 172, 70), .5)
    usable = sorted((l for l in grass if l[2].shape[0] > l[2].shape[1] * 3.2), key=lambda l: -l[2].sum())
    wide = sorted((l for l in broad if l[2].shape[0] > l[2].shape[1] * 4), key=lambda l: -l[2].sum())
    chosen = [usable[0], usable[1], wide[0], wide[1 % len(wide)], usable[2]]
    chosen += [tinted([usable[3]], (104, 130, 62))[0], tinted([usable[1]], (128, 146, 80))[0], tinted([usable[0]], (176, 154, 98))[0]]
    parts = [straight(l, 64, 512) for l in chosen]
    c, n = np.concatenate([p[0] for p in parts], 1), np.concatenate([p[1] for p in parts], 1)
    Image.fromarray(np.uint8(np.clip(c, 0, 1) * 255)).save(ROOT / "images" / "blades.jpg", quality=92, subsampling=0)
    Image.fromarray(np.uint8(np.clip(n * .5 + .5, 0, 1) * 255)).save(ROOT / "images" / "blades_normal.jpg", quality=90, subsampling=0)


def tufts(rng):
    """Whole tufts for the distance: grass, rice in rows, reeds, and grass with ears."""
    grass, broad = cut("Foliage001"), cut("Foliage006")
    ears = tinted([l for l in cut("Foliage002") if l[2].shape[0] > l[2].shape[1] * 5], (150, 138, 92))
    long = [l for l in grass if l[2].shape[0] > l[2].shape[1] * 3.2] + [l for l in broad if l[2].shape[0] > l[2].shape[1] * 4]
    tiles = []
    for colour, count, size, lean in (((122, 156, 66), 190, 400, .36), ((140, 176, 72), 200, 455, .17), ((124, 148, 78), 110, 500, .12), ((132, 152, 72), 160, 380, .36)):
        c = Canvas(512, 512)
        leaves = tinted(long, colour, .4)
        for k in range(count):
            x = 256 + rng.normal(0, 92)
            c.stamp(leaves[rng.integers(len(leaves))], x, 516, (x - 256) / 256 * lean * 1.6 + rng.normal(0, lean * .5), size * rng.uniform(.45, 1.0),
                    rng.uniform(.4, .8), (.6 + .46 * k / count) * rng.uniform(.8, 1.16), rng.normal(0, .3, 2), rng.uniform(-.3, .3))
        if colour[0] == 132:
            for k in range(9):
                x = 256 + rng.normal(0, 80)
                c.stamp(ears[rng.integers(len(ears))], x, 516, (x - 256) / 500 + rng.normal(0, .1), 480 * rng.uniform(.8, 1), 1.2, rng.uniform(.8, 1.1))
        tiles.append(c)
    write("tufts", tiles)


def fronds(rng):
    """Flat pictures of whole palm fronds (coconut, date), foot on the left: for palms that are further away."""
    leaflets = tinted([l for l in cut("Foliage001") if l[2].shape[0] > l[2].shape[1] * 3.2], (106, 134, 62), .4)
    tiles = []
    for pairs, reach, width, sweep in ((92, 126, 2.7, .62), (74, 92, 2.2, .75)):
        c = Canvas(1024, 256)
        c.stem([(4 + 1000 * t, 128) for t in np.linspace(0, 1, 16)], 6, 1.2, (122, 118, 66))
        for i in range(pairs):
            t = .07 + .92 * i / pairs
            for side in (-1, 1):
                size = reach * math.sin(math.pi * min(1, t * .82 + .2)) ** .6 * rng.uniform(.88, 1.08)
                c.stamp(leaflets[rng.integers(len(leaflets))], 4 + 1000 * t, 128, math.pi / 2 - side * (1.35 - sweep * t) * rng.uniform(.94, 1.06), size, width,
                        rng.uniform(.72, 1.1), (0, side * .3), side * rng.uniform(-.05, .16))
        tiles.append(c)
    write("fronds", tiles, 1, 1024)


def banana():
    """A leaf of a banana from the foot (left) to the tip, half on each side of the rib. Drawn, no scan."""
    rng = np.random.default_rng(5)
    h, w = 256, 1024
    y, x = np.mgrid[0:h, 0:w].astype(float)
    v, u = (y + .5) / h * 2 - 1, (x + .5) / w
    vein = np.zeros((h, w))
    slant = u * w - np.abs(v) * 60                                  # veins leave the rib and bend to the tip
    for period, strength in ((7.3, .5), (17.1, .6), (3.1, .25)):
        vein += strength * np.sin(slant / period * math.tau + np.sin(slant / 61) * 2)
    blotch = np.asarray(Image.fromarray(np.uint8(rng.random((16, 48)) * 255)).resize((w, h), Image.BICUBIC), float) / 255
    base = np.array([122, 160, 66.])[None, None] * (1 + .055 * vein + .3 * (blotch - .5))[..., None]
    base = base * (1 + .14 * (1 - np.abs(v)) ** 4)[..., None]
    rim = np.clip((np.abs(v) - .9 + .07 * (blotch - .5) * 2) / .09, 0, 1)[..., None]
    base = base * (1 - rim * .55) + np.array([132, 104, 52.]) * rim * .55
    rib = np.exp(-(v / .035) ** 2)[..., None]
    base = base * (1 - rib) + np.array([186, 196, 124.]) * rib
    Image.fromarray(np.uint8(np.clip(base, 0, 255))).save(ROOT / "images" / "banana.jpg", quality=92, subsampling=0)
    height = vein * .35 + 5 * np.exp(-(v / .05) ** 2)
    gy, gx = np.gradient(height)
    n = np.stack([-gx, gy, np.full_like(gx, 1.5)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    Image.fromarray(np.uint8(n * 127.5 + 127.5)).save(ROOT / "images" / "banana_normal.jpg", quality=90, subsampling=0)


def pads():
    """Four squares, stalk below: leaf of the water hyacinth, pad of the lily, taro, and its flower (drawn)."""
    round_leaf = tinted(cut("LeafSet009")[:3], (96, 148, 64), .2)
    heart = tinted(cut("LeafSet023", True), (108, 150, 72), .3)
    tiles = []
    c = Canvas(256, 256)
    c.stamp(round_leaf[0], 128, 252, 0, 244, 1.18)
    tiles.append(c)
    c = Canvas(256, 256)
    big = tinted(cut("LeafSet009")[3:4], (100, 138, 74), .2)[0]
    c.stamp(big, 128, 254, 0, 250, 1.12, 1)
    tiles.append(c)
    c = Canvas(256, 256)
    c.stamp(max(heart, key=lambda l: l[2].sum()), 128, 252, 0, 246, 1.15, .95)
    tiles.append(c)
    c = Canvas(256, 256)
    yy, xx = np.mgrid[0:c.h, 0:c.w].astype(float)
    for k in range(9):                                              # petals, darker to the outside
        a = (k - 4) * .3
        cx, cy = c.w / 2 + math.sin(a) * c.w * .2, c.h * .96 - math.cos(a) * c.h * .42
        p, q = (xx - cx) * math.cos(a) + (yy - cy) * math.sin(a), -(xx - cx) * math.sin(a) + (yy - cy) * math.cos(a)
        inside = np.clip((1 - (p / (c.w * .085)) ** 2 - (q / (c.h * .43)) ** 2) * 12, 0, 1)[..., None]
        tone = np.array([232, 214, 232.]) / 255 * (.78 + .3 * np.clip(-q / (c.h * .43), -1, 1))[..., None] * (1 - .12 * (k % 2))
        c.c, c.n, c.a = c.c * (1 - inside) + tone * inside, c.n * (1 - inside) + np.array([math.sin(a) * .5, .3, .8]) * inside, c.a * (1 - inside[..., 0]) + inside[..., 0]
    tiles.append(c)
    write("pads", tiles)


def build(only=()):
    def wanted(name):
        return not only or name in only
    rng = np.random.default_rng
    mango = tinted(cut("LeafSet013"), (92, 122, 54), .45)
    jack = tinted(cut("LeafSet022"), (98, 134, 60), .5)
    round_leaf = tinted(cut("LeafSet024") + cut("LeafSet018"), (108, 146, 66), .5)
    young = tinted(cut("LeafSet013"), (150, 146, 74), .3)
    bamboo = tinted(cut("LeafSet013"), (134, 160, 76), .35)
    jute = tinted(cut("LeafSet014") + cut("LeafSet018"), (122, 156, 70), .4)
    for name, leaves, count, size, spec in (
            ("twig_mango", mango * 7 + young, 26, 250, dict(count=150, size=122, length=340, spreading=.85, whorl=.55, hang=.3, side=7, narrow=(.95, 1.4))),
            ("twig_jack", jack, 26, 250, dict(count=92, size=104, length=370, spreading=.85, whorl=.4, hang=.12, side=8, narrow=(.7, 1.0))),
            ("twig_bush", round_leaf, 26, 250, dict(count=120, size=70, length=410, spreading=1.0, whorl=.15, side=9, narrow=(.6, 1.0))),
            ("twig_jute", jute, 24, 260, dict(count=84, size=98, length=440, spreading=.8, whorl=.1, hang=.35, side=6, narrow=(.42, .62), stalk=(120, 126, 70))),
            ("twig_bamboo", bamboo, 22, 270, dict(count=190, size=92, length=440, spreading=.7, whorl=.3, hang=.5, side=11, narrow=(.55, .85), stalk=(120, 126, 62)))):
        if wanted(name):
            r = rng(len(name) * 97)
            twigs = [twig(r, leaves, **spec) for _ in range(2)]
            write(name, twigs + [bough(r, twigs, count, size) for _ in range(2)])
    if wanted("twig_fine"):
        r = rng(3)
        twigs = [feather(r, tinted(cut("LeafSet014"), (120, 154, 68), .4), 17) for _ in range(2)]
        write("twig_fine", twigs + [bough(r, twigs, 26, 260) for _ in range(2)])
    for name, function in (("fronds", lambda: fronds(rng(4))), ("tufts", lambda: tufts(rng(5))), ("pads", pads), ("blades", blades), ("banana", banana)):
        if wanted(name):
            function()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cache", type=Path, default=cache)
    parser.add_argument("only", nargs="*", help="names of pictures; without any, all")
    args = parser.parse_args()
    cache = args.cache
    build(args.only)
