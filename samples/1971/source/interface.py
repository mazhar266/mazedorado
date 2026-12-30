"""Pictures of the interface: soft shades behind text, keys, mouse and pad, the mark of the way, an ornament, and the map.

Everything is drawn four times as large and made smaller. The map is ink and water colour on paper that was folded in a
pocket; its scale is shared with hud.lua (MAP).
"""
import math

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

from geometry import ROOT
from layout import BUILDINGS, CANAL, FIELDS, LILY, POND, ROADS

MAP = dict(size=(1000, 640), scale=2.2, x=661, z=411.6)              # units of the screen; x, z: place of 0, 0 on the paper
INK = (52, 44, 34)
roll = np.random.default_rng(1971)


def write(im, name):
    im.save(ROOT / "images" / (name + ".png"), optimize=True)


def alpha_only(a):
    """White with this alpha: the game gives the colour."""
    a = np.uint8(np.clip(a, 0, 1) * 255 + .5)
    return Image.fromarray(np.dstack([np.full(a.shape + (3,), 255, np.uint8), a]), "RGBA")


def shades():
    y, x = np.mgrid[:64, :256]
    u, v = (x + .5) / 128 - 1, (y + .5) / 32 - 1
    write(alpha_only(np.clip(1 - np.abs(u) ** 2.6, 0, 1) ** 1.3 * np.clip(1 - np.abs(v) ** 2.2, 0, 1) ** 1.2), "ui_shade")
    write(alpha_only(np.clip(1 - (x + .5) / 256, 0, 1) ** 1.25 * np.clip(1 - np.abs(v) ** 2.4, 0, 1) ** 1.2), "ui_side")
    y, x = np.mgrid[:180, :320]
    u, v = (x + .5) / 160 - 1, (y + .5) / 90 - 1
    write(alpha_only(np.clip(np.hypot(u, v * .92) - .62, 0, 1) ** 1.7 * 1.9), "ui_edge")


def drawn(w, h, function, blur=.6):
    k = 4
    im = Image.new("L", (w * k, h * k), 0)
    function(ImageDraw.Draw(im), k)
    im = im.filter(ImageFilter.GaussianBlur(blur * k / 2)).resize((w, h), Image.LANCZOS)
    return np.asarray(im, float) / 255


def keys():
    def cap(w):
        def draw(d, k):
            d.rounded_rectangle((3 * k, 3 * k, (w - 3) * k, 61 * k), 13 * k, outline=255, width=int(3 * k))
            d.rounded_rectangle((5 * k, 5 * k, (w - 5) * k, 59 * k), 11 * k, fill=46)
        return drawn(w, 64, draw, .4)
    write(alpha_only(cap(64)), "ui_key")
    write(alpha_only(cap(132)), "ui_key_wide")
    for name, side in (("left", 0), ("right", 1)):
        def draw(d, k):
            d.rounded_rectangle((13 * k, 4 * k, 51 * k, 60 * k), 19 * k, outline=255, width=int(3 * k))
            d.line((32 * k, 5 * k, 32 * k, 29 * k), fill=255, width=int(2.4 * k))
            d.line((14 * k, 29 * k, 50 * k, 29 * k), fill=255, width=int(2.4 * k))
            box = (13 * k + side * 19 * k, 4 * k, 32 * k + side * 19 * k, 42 * k)
            d.pieslice((box[0] - (19 * k if side else 0), box[1], box[2] + (0 if side else 19 * k), box[3]), 270 if side else 180, 360 if side else 270, fill=255)
            d.rectangle((box[0], 23 * k, box[2], 29 * k), fill=255)
        write(alpha_only(drawn(64, 64, draw, .4)), "ui_mouse_" + name)
    for i, name in enumerate(("north", "east", "south", "west")):    # the four buttons of a pad, whatever is printed on them
        def draw(d, k):
            for j in range(4):
                a = math.pi / 2 * j
                x, y = 32 + 17 * math.sin(a), 32 - 17 * math.cos(a)
                r = 9.5 if j == i else 7
                d.ellipse(((x - r) * k, (y - r) * k, (x + r) * k, (y + r) * k), fill=255 if j == i else 0, outline=255 if j == i else 150, width=int(2.4 * k))
        write(alpha_only(drawn(64, 64, draw, .4)), "ui_pad_" + name)


def marks():
    def way(d, k):
        for r, f in ((22, 0), (11, 255)):
            p = [(48 * k, (48 - r) * k), ((48 + r) * k, 48 * k), (48 * k, (48 + r) * k), ((48 - r) * k, 48 * k)]
            d.polygon(p, fill=f) if f else d.line(p + p[:2], fill=255, width=int(2.6 * k), joint="curve")
    sharp = drawn(96, 96, way, .4)
    glow = np.asarray(Image.fromarray(np.uint8(sharp * 255)).filter(ImageFilter.GaussianBlur(9)), float) / 255
    write(alpha_only(np.maximum(sharp, np.clip(glow * 1.2, 0, .5))), "ui_way")

    def arrow(d, k):
        d.line([(20 * k, 10 * k), (44 * k, 32 * k), (20 * k, 54 * k)], fill=255, width=int(5 * k), joint="curve")
    write(alpha_only(drawn(64, 64, arrow, .5)), "ui_arrow")

    def ring(d, k):
        d.ellipse((5 * k, 5 * k, 59 * k, 59 * k), outline=255, width=int(2.6 * k))
        d.ellipse((29.5 * k, 29.5 * k, 34.5 * k, 34.5 * k), fill=255)
    write(alpha_only(drawn(64, 64, ring, .4)), "ui_sight")

    def ornament(d, k):
        """A border as women paint it with rice paste on the floor for a feast: waves, drops and dots."""
        for side in (-1, 1):
            last = None
            for t in np.linspace(0, 1, 160):
                x, y = 256 + side * (26 + 214 * t), 32 + math.sin(t * math.pi * 5) * 9 * (1 - t * .55)
                r = 1.7 * (1 - t * .6)
                if last:
                    d.line((last[0] * k, last[1] * k, x * k, y * k), fill=255, width=int(r * 2 * k))
                last = x, y
            for i in range(5):
                t = (i + .5) / 5
                x, y = 256 + side * (26 + 214 * t), 32 - math.sin(t * math.pi * 5) * 9 * (1 - t * .55) * 1.15
                s = 5.2 * (1 - t * .5)
                a = -math.sin(t * math.pi * 5)
                d.polygon([((x + u * s) * k, (y + v * s * (1 if a < 0 else -1)) * k) for u, v in ((0, 1.5), (.75, 0), (.45, -.8), (0, -1.05), (-.45, -.8), (-.75, 0))], fill=255)
                d.ellipse(((x - 1.5 + side * 21) * k, (32 - 1.5) * k, (x + 1.5 + side * 21) * k, (32 + 1.5) * k), fill=230)
        for i in range(8):
            a = i / 8 * math.tau
            x, y = 256 + math.sin(a) * 10, 32 - math.cos(a) * 10
            d.polygon([((x + math.sin(a + b) * r) * k, (y - math.cos(a + b) * r) * k) for b, r in ((0, 7), (1.3, 2.6), (math.pi, 4), (-1.3, 2.6))], fill=255)
        d.ellipse((253 * k, 29 * k, 259 * k, 35 * k), fill=255)
    write(alpha_only(drawn(512, 64, ornament, .35)), "ui_ornament")


def paper_map():
    """Seen from above, north up, as somebody of the village would draw it."""
    k = 2
    w, h = MAP["size"][0] * k, MAP["size"][1] * k
    y, x = np.mgrid[:h, :w].astype(float)

    def cloud(size, seed):
        r = np.random.default_rng(seed)
        small = Image.fromarray(np.uint8(r.random((h // size + 2, w // size + 2)) * 255))
        return np.asarray(small.resize((w, h), Image.BICUBIC), float) / 255 - .5
    tone = np.array([226, 208, 170.])[None, None] + (cloud(150, 1) * 26 + cloud(38, 2) * 11 + cloud(5, 3) * 9 + roll.normal(0, 2.2, (h, w)))[..., None] * np.array([1, 1.05, 1.2])
    for fold, along in ((w * .335, x), (w * .67, x), (h * .5, y)):   # it was folded for a long time
        d = along - fold
        tone += (-20 * np.exp(-np.abs(d) / 3) + 9 * np.exp(-((d - 7) / 6) ** 2) - 7 * np.exp(-((d + 12) / 16) ** 2))[..., None]
    stain = np.hypot((x - w * .9) / 1.05, y - h * .14) - 78                        # a glass of tea stood here
    tone += (-26 * np.exp(-(stain / 5) ** 2) - 7 * (stain < 0) - 10 * np.exp(-((stain + 9) / 9) ** 2))[..., None] * np.array([.7, 1, 1.4])
    edge = np.minimum.reduce([x, y, w - 1 - x, h - 1 - y]) + cloud(26, 5) * 22 + cloud(7, 6) * 11
    tone -= (34 * np.exp(-np.clip(edge - 14, 0, None) / 22))[..., None] * np.array([.8, 1, 1.3])
    sheet = Image.fromarray(np.uint8(np.clip(tone, 0, 255)))
    cover = Image.fromarray(np.uint8(np.clip((edge - 9) / 2.5, 0, 1) * 255))

    def point(u, v):
        return (MAP["x"] + u * MAP["scale"]) * k, (MAP["z"] + v * MAP["scale"]) * k
    # Water colour: soft fields with a darker rim, multiplied with the paper
    wash = Image.new("RGB", (w, h), (255, 255, 255))

    def paint(shape, colour, grow=0):
        area = Image.new("L", (w, h), 0)
        shape(ImageDraw.Draw(area))
        a = np.asarray(area.filter(ImageFilter.GaussianBlur(5)), float) / 255 + cloud(12, len(colour) + int(sum(colour))) * .5 * (np.asarray(area.filter(ImageFilter.GaussianBlur(9)), float) > 20)
        inside = np.clip((a - .42) * 6, 0, 1)
        rim = np.exp(-((a - .5) / .12) ** 2) * inside
        strong = (inside * (.62 + cloud(60, 9) * .6) + rim * .3)[..., None]
        nonlocal wash
        layer = 255 - (255 - np.array(colour, float)) * np.clip(strong, 0, 1)
        wash = ImageChops.multiply(wash, Image.fromarray(np.uint8(np.clip(layer, 0, 255))))

    def river(d):
        d.polygon([point(u, 50 + 2 * math.sin(u * .053 + 1) + math.sin(u * .17)) for u in range(-150, 151, 3)] + [point(150, 74), point(-150, 74)], fill=255)

    def canal(d):
        for ((a, b), r), ((c, e), s) in zip(CANAL, CANAL[1:]):
            if b > -178:
                d.line((*point(a, max(b, -176)), *point(c, e)), fill=255, width=int((r + s) * MAP["scale"] * k * .55))
                q = point(c, e)
                t = s * MAP["scale"] * k * .5
                d.ellipse((q[0] - t, q[1] - t, q[0] + t, q[1] + t), fill=255)
        for a, b, r, s in (POND, LILY):
            d.ellipse((*point(a - r, b - s), *point(a + r, b + s)), fill=255)
    paint(river, (104, 150, 156))
    paint(canal, (104, 150, 156))
    for kind in ("rice", "jute"):
        paint(lambda d: [d.rectangle((*point(x0 + 1, z0 + 1), *point(x1 - 1, z1 - 1)), fill=255) for t, x0, x1, z0, z1, _ in FIELDS if t == kind], (176, 194, 116) if kind == "rice" else (142, 168, 112))
    im = ImageChops.multiply(sheet, wash)
    d = ImageDraw.Draw(im, "RGBA")

    def ink(points, width=2.2, strength=215, colour=INK, wobble=1.1):
        """A line of the pen: it trembles and gets thinner and thicker."""
        p = np.array(points, float)
        length = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
        s = np.arange(0, length[-1] + 1e-6, 7) if length[-1] > 14 else np.array([0, length[-1]])
        q = np.stack([np.interp(s, length, p[:, 0]), np.interp(s, length, p[:, 1])], 1)
        if len(q) > 2:
            q += np.cumsum(roll.normal(0, wobble * .35, q.shape), 0) * .35 + roll.normal(0, wobble * .22, q.shape)
        for i in range(len(q) - 1):
            r = width * (.8 + .35 * math.sin(i * .7 + p[0, 0]))
            d.line((*q[i], *q[i + 1]), fill=(*colour, strength), width=max(1, round(r)))
    ink([point(u, 50 + 2 * math.sin(u * .053 + 1) + math.sin(u * .17)) for u in range(-150, 151, 4)], 3)
    for i in range(30):                                             # small waves
        a, b = roll.uniform(-140, 140), roll.uniform(55, 70)
        q = point(a, b)
        ink([(q[0] + 9 * j, q[1] + (3 if j % 2 else -2)) for j in range(5)], 1.8, 130, (40, 76, 86))
    for a, b, r, s in (POND, LILY):
        ink([point(a + math.cos(t) * r, b + math.sin(t) * s) for t in np.linspace(0, math.tau, 30)], 2.4)
    for side in (-1, 1):
        q = [(a + side * r * (1 if i < 3 else .8), max(b, -177)) for i, ((a, b), r) in enumerate(CANAL[:-1])]
        ink([point(*v) for v in q], 2.3)
    for kind, x0, x1, z0, z1, size in FIELDS:                       # plots, with strokes for rice or dots for jute
        ink([point(x0, z0), point(x1, z0), point(x1, z1), point(x0, z1), point(x0, z0)], 1.7, 150)
        for c in range(1, max(1, round((x1 - x0) / size))):
            u = x0 + (x1 - x0) * c / round((x1 - x0) / size)
            ink([point(u, z0), point(u + 1, z1)], 1.4, 115)
        for c in range(1, max(1, round((z1 - z0) / size / .8))):
            v = z0 + (z1 - z0) * c / round((z1 - z0) / size / .8)
            ink([point(x0, v), point(x1, v)], 1.4, 115)
        for _ in range(int((x1 - x0) * (z1 - z0) / 85)):
            q = point(roll.uniform(x0 + 2, x1 - 2), roll.uniform(z0 + 3, z1 - 1))
            for a in (-4, 0, 4):
                d.line((q[0], q[1], q[0] + a, q[1] - (9 if kind == "rice" else 14)), fill=(66, 92, 44, 150), width=2)
    for kind, points, width in ROADS:                               # paths: the paper stays light between two lines
        if kind == "cart":
            p = [point(*v) for v in points]
            d.line(p, fill=(236, 222, 188, 255), width=13, joint="curve")
            for side in (-1, 1):
                q = []
                for i, v in enumerate(p):
                    a, b = np.array(p[max(0, i - 1)]), np.array(p[min(len(p) - 1, i + 1)])
                    n = (b - a) / max(np.linalg.norm(b - a), 1e-6)
                    q.append((v[0] - n[1] * 7 * side, v[1] + n[0] * 7 * side))
                ink(q, 2.2, 190)
        elif kind == "foot":
            p = np.array([point(*v) for v in points])
            for t in np.linspace(0, 1, max(3, int(np.linalg.norm(p[-1] - p[0]) / 11))):
                a = p[0] + (p[-1] - p[0]) * t
                d.line((*a, *(a + (p[-1] - p[0]) / np.linalg.norm(p[-1] - p[0]) * 5)), fill=(*INK, 170), width=2)
    for side in (-1.3, 1.3):
        ink([point(-146, -140 + side), point(146, -140 + side)], 2.6)
    for i in range(-145, 146, 4):
        ink([point(i, -142.6), point(i + .4, -137.4)], 2.4, 190)
    for s in (-1, 1):                                               # the bridge
        ink([point(-8, -140 + 3.4 * s), point(8, -140 + 3.4 * s)], 4)
        ink([point(-8 + i * 2.67, -140 + (3.4 + (i % 2) * 2.6) * s) for i in range(7)], 2)

    def hut(a, b, size=1., roof=(150, 92, 58)):
        x_, y_ = point(a, b)
        s = 11 * size * k / 2
        d.polygon([(x_ - s, y_), (x_ + s, y_), (x_ + s, y_ - s * .9), (x_ - s, y_ - s * .9)], fill=(238, 222, 186, 255))
        d.polygon([(x_ - s * 1.45, y_ - s * .8), (x_ - s * .75, y_ - s * 1.9), (x_ + s * .75, y_ - s * 1.9), (x_ + s * 1.45, y_ - s * .8)], fill=(*roof, 175))
        ink([(x_ - s, y_), (x_ + s, y_), (x_ + s, y_ - s * .8), (x_ - s, y_ - s * .8), (x_ - s, y_)], 2)
        ink([(x_ - s * 1.45, y_ - s * .8), (x_ - s * .75, y_ - s * 1.9), (x_ + s * .75, y_ - s * 1.9), (x_ + s * 1.45, y_ - s * .8), (x_ - s * 1.45, y_ - s * .8)], 2.3)
        d.rectangle((x_ - s * .22, y_ - s * .62, x_ + s * .22, y_), fill=(*INK, 190))

    def tree(a, b, size=1.):
        x_, y_ = point(a, b)
        s = 10 * size
        d.ellipse((x_ - s, y_ - s * 2.6, x_ + s, y_ - s * .8), fill=(112, 134, 74, 110))
        for t in np.linspace(0, math.tau, 8)[:-1]:
            ink([(x_ + math.cos(t + u) * s * (1 + .18 * math.sin(u * 9)), y_ - s * 1.7 + math.sin(t + u) * s * .9) for u in np.linspace(0, .8, 4)], 1.7, 170)
        ink([(x_, y_), (x_ + 1, y_ - s * .9)], 2.4)

    def palm(a, b):
        x_, y_ = point(a, b)
        ink([(x_, y_), (x_ + 3, y_ - 13), (x_ + 7, y_ - 25)], 2.2)
        for t in (-2.7, -2.1, -1.5, -.9, -.3, .2, 3.0):
            ink([(x_ + 7, y_ - 25), (x_ + 7 + math.cos(t) * 8, y_ - 26 + math.sin(t) * 6), (x_ + 7 + math.cos(t) * 14, y_ - 22 + math.sin(t) * 7)], 1.8, 190, (52, 70, 34))
    from land import at
    spots = []
    tries = 0
    while len(spots) < 95 and tries < 6000:
        tries += 1
        a, b = roll.uniform(-126, 126), roll.uniform(-166, 44)
        if min(at("houses", a, b), at("road", a, b), at("shore", a, b)) > 5 and not any(x0 - 2 < a < x1 + 2 and z0 - 1 < b < z1 + 4 for _, x0, x1, z0, z1, _ in FIELDS) and all(math.hypot(a - u, b - v) > 8 for u, v in spots):
            spots.append((a, b))
    for a, b in sorted(spots, key=lambda q: q[1]):
        palm(a, b) if roll.random() < .3 else tree(a, b, roll.uniform(.8, 1.15))
    for name, a, b, *_ in sorted(BUILDINGS, key=lambda q: q[2]):
        hut(a, b + 2, 1.75 if name in ("school", "station", "clinic", "market") else 1.05, (132, 116, 104) if name in ("school", "station", "clinic", "home") else (166, 118, 64))
    q = point(-27, -2)                                              # the mosque
    ink([(q[0] - 14, q[1]), (q[0] + 14, q[1]), (q[0] + 14, q[1] - 13), (q[0] - 14, q[1] - 13), (q[0] - 14, q[1])], 2)
    ink([(q[0] + math.cos(t) * 10, q[1] - 13 - math.sin(t) * 13) for t in np.linspace(0, math.pi, 12)], 2.3)
    q = point(0, 57)                                                # the ferry
    ink([(q[0] - 26, q[1] - 7), (q[0] - 12, q[1] + 4), (q[0] + 12, q[1] + 4), (q[0] + 26, q[1] - 7)], 3)
    ink([(q[0] + math.cos(t) * 11, q[1] - math.sin(t) * 13) for t in np.linspace(0, math.pi, 9)], 2.3)
    cx, cy = 956 * k, 70 * k                                        # north
    for i in range(4):
        a = i * math.pi / 2
        tip = 30 * k if i == 0 else 19 * k
        ink([(cx + math.sin(a - .5) * 6 * k, cy - math.cos(a - .5) * 6 * k), (cx + math.sin(a) * tip, cy - math.cos(a) * tip), (cx + math.sin(a + .5) * 6 * k, cy - math.cos(a + .5) * 6 * k)], 2.6)
    ink([(cx + math.cos(t) * 11 * k, cy + math.sin(t) * 11 * k) for t in np.linspace(0, math.tau, 18)], 1.8, 150)
    ink([(352 * k, 34 * k), (350 * k, 606 * k)], 1.8, 110)           # the left part is for notes, written by hud.lua
    out = im.convert("RGB").resize((1500, 960), Image.LANCZOS)
    cover = cover.resize((1500, 960), Image.LANCZOS)
    a = np.dstack([np.asarray(out), np.asarray(cover)])
    a[..., :3] = np.round(a[..., :3] / 6.) * 6                       # fewer colours make the file much smaller
    Image.fromarray(a, "RGBA").save(ROOT / "images" / "chart.png", optimize=True)


if __name__ == "__main__":
    shades()
    keys()
    marks()
    paper_map()
