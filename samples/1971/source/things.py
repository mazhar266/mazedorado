"""Boats, jetty, railway and the things of daily life in the village. Tools and units are those of houses.py."""
import math

import numpy as np

from geometry import Mesh, ball, bake, lathe, rot, save, split
from houses import Build, TAU, bench, finish, pot, sheets, thatch
from plants import tube, unit


def basket(m, x, y, z, r=.24, h=.14, shade=(255, 250, 236), flat=False):
    """A round basket of split bamboo with a thick rim."""
    k = Mesh()
    lathe([(r * .62, 0), (r * .86, h * .45), (r, h), (r * .94, h + .006), (r * .8, h * .45), (r * .55, .012), (0, .012)] if not flat else
          [(r * .5, 0), (r * .92, h * .5), (r, h), (r * .95, h), (r * .86, h * .55), (0, .01)], 16, material="mat", color=shade, mesh=k, uv=(r * TAU, 1), angle=60, caps=False)
    m.merge(k, (x, y, z), (0, m.rng.uniform(0, 360), 0))
    ring = [(x + math.cos(a) * r, y + h, z + math.sin(a) * r) for a in np.linspace(0, TAU, 17)]
    tube(m, "straw", ring, np.full(17, .012), 5, np.asarray(shade, float) * .84, (.1, 1))


def goods(m, x, y, z, r, kind):
    """Heaps of what the fields give in the rains: gourds, bananas, aubergines, onions, limes, chillies, potatoes, pumpkins."""
    forms = [((214, 128, 44), (.075, .055, .075), 9), ((138, 164, 58), (.028, .03, .1), 14), ((92, 48, 104), (.038, .038, .085), 13),
             ((196, 88, 82), (.034, .032, .034), 26), ((158, 186, 62), (.03, .03, .032), 28), ((206, 44, 30), (.009, .009, .038), 60),
             ((190, 150, 96), (.04, .034, .046), 20), ((176, 200, 132), (.05, .05, .14), 8)]
    colour, size, count = forms[kind % len(forms)]
    for i in range(count):
        a, d = i * 2.4, r * math.sqrt((i % 12) / 12)
        ball(1, 1, material="paint", smooth_angle=100, color=np.clip(np.array(colour) * m.rng.uniform(.78, 1.16), 0, 255), mesh=m.pile if hasattr(m, "pile") else m,
             at=(x + math.cos(a) * d, y + size[1] * (1 + 1.5 * (i // 12)), z + math.sin(a) * d), scale=np.array(size) * m.rng.uniform(.85, 1.15))


def sack(m, x, y, z, seed=0, open_=False, turn=None, lie=False, size=1.):
    """A full jute sack that stands, open or tied, or lies on its side."""
    rng = np.random.default_rng(seed + 100)
    k = Mesh()
    n, rows = 14, 10
    u, v = np.meshgrid(np.linspace(0, TAU, n + 1), np.linspace(0, 1, rows))
    body = np.interp(v, [0, .06, .3, .7, .9, 1], [.72, .96, 1.06, .98, .8, .66 if open_ else .2])
    fold = 1 + .035 * np.sin(u * 5 + v * 4 + seed) * (.4 + v) + .02 * np.sin(u * 9 - v * 7)
    p = np.stack([np.cos(u) * .25 * body * fold, v * .66 + .012 * np.sin(u * 4), np.sin(u) * .19 * body * fold], -1)
    k.grid("sack", p, np.stack([u / TAU * 1.4, -v * .66], -1), np.array([255, 246, 228.]) * rng.uniform(.8, 1), flip=True)
    if open_:
        top = p[-1]
        for i in range(n):
            k.add("straw", [(0, .6, 0), top[i + 1] * (.96, .985, .96), top[i] * (.96, .985, .96)], None, [(0, 0), (.2, .1), (.2, 0)], (236, 214, 160))
    else:
        for i in range(7):
            a = i / 7 * TAU
            k.add("sack", [(0, .64, 0), (math.cos(a) * .09, .76, math.sin(a) * .08), (math.cos(a + .8) * .09, .75, math.sin(a + .8) * .08)], None, [(0, 0), (.1, .1), (.2, .1)], (236, 224, 200))
    k.smooth(75)
    m.merge(k, (x, y + (.2 if lie else 0), z), (90 if lie else rng.uniform(-3, 3), rng.uniform(0, 360) if turn is None else turn, 0), size)


COTTON = [(176, 44, 40), (58, 84, 132), (214, 170, 70), (62, 118, 84), (226, 220, 204), (128, 52, 96), (196, 104, 48), (92, 128, 150)]


def stand(m, seed, rust=.4):
    """The stand itself: bamboo, a crooked roof of iron, a table of split bamboo."""
    for x in (-2, 2):
        m.round((x, -.2, -1.12), (x, 2.3, -1.12), .05)
        m.round((x, -.2, 1.12), (x, 2.68, 1.12), .05)
        m.round((x, 2.27, -1.3), (x, 2.7, 1.45), .04, bend=.004)
    m.round((-2.3, 2.7, 1.2), (2.3, 2.66, 1.2), .045, bend=.006)
    m.round((-2.3, 2.32, -1.15), (2.3, 2.3, -1.15), .045, bend=.006)
    sheets(m, -2.35, 2.35, (2.27, -1.55), (2.8, 1.6), seed, rust, sunk=.02)
    for i in range(16):
        m.bar((4.0, .022, .07), (0, .83 + .002 * (i % 2), -.58 + i * .078), mat="pole", shade=(236, 222, 196), jitter=.006)
    for z in (-.6, 0, .6):
        m.round((-2.02, .79, z), (2.02, .79, z), .032, bend=.003)
    for x in (-1.9, 0, 1.9):
        for z in (-.55, .55):
            m.round((x, -.15, z), (x, .8, z), .04)


def scales(m, x, z):
    for s in (-1, 1):
        m.round((x + s * .21, 2.02, z), (x + s * .21, 1.63, z), .003, "iron", sides=4, pieces=2, bend=0)
        lathe([(0, 0), (.1, .012), (.13, .04), (.125, .04), (.09, .016)], 12, (x + s * .21, 1.6, z), material="brass", mesh=m)
    m.round((x - .24, 2.03, z), (x + .24, 2.03, z), .011, "wood", sides=5, pieces=2, bend=0)
    m.round((x, 2.03, z), (x, 2.66, z + .3), .004, "iron", sides=4, pieces=2, bend=0)


def bananas(m, x, y, z, green=1.):
    for i in range(30):
        a, h = i * 2.4, i // 6 * .085
        q = [(x + math.cos(a) * (.045 + .07 * t), y + h + .1 * t * t, z + math.sin(a) * (.045 + .07 * t)) for t in np.linspace(0, 1, 4)]
        tube(m, "paint", q, [.012, .021, .02, .006], 5, np.clip(np.array([222 - 60 * green, 182, 66]) * m.rng.uniform(.8, 1.12), 0, 255))
    m.round((x, y - .05, z), (x, 2.66, z + .23), .014, "straw", sides=5)


def cloth(m, x, y, z, wide, long, colour, stripe=None, check=False):
    """A length of cotton over a pole, with a border: hangs in folds in front and a little behind."""
    u, v = np.meshgrid(np.linspace(0, 1, 13), np.linspace(-.35, 1, 16))
    fold = .028 * np.sin(u * 15 + x * 7) * np.clip(np.abs(v), .15, 1)
    p = np.stack([x + (u - .5) * wide * (1 - .06 * np.abs(v)), y - np.abs(v) * long, z + np.where(v > 0, .03, -.03) + fold], -1)
    c = np.zeros((*u.shape, 3)) + np.asarray(colour, float)
    if stripe is not None:
        c[(u < .1) | (u > .9)] = stripe
    if check:
        c *= np.where((np.arange(13) % 3 == 0)[None, :, None] | (np.arange(16) % 3 == 0)[:, None, None], .62, 1.)
    for flip in (False, True):
        m.grid("cloth_line", p, np.stack([u * wide, v * long], -1), c, flip=flip)


def stall():
    """Three stands of the bazaar: vegetables and fruit; cloth; spices, pots and things of the house."""
    m = Build(101)
    stand(m, 7)
    m.wall("mat", (2.0, .62), (-2.0, .62), .1, .78, .02, (), (226, 206, 170))
    for i, kind in enumerate((2, 0, 5, 7, 3)):
        x = i * .77 - 1.54
        basket(m, x, .85, .16, .32, .16)
        goods(m, x, .95, .16, .26, kind)
        basket(m, x + .1, .85, -.36, .24, .1, flat=True)
        goods(m, x + .1, .88, -.36, .17, (4, 6, 1, 3, 4)[i])
    scales(m, .9, .86)
    bananas(m, -1.35, 1.75, .95)
    bananas(m, -.75, 1.86, 1.0, .1)
    sack(m, -1.55, 0, -.85, 3)
    sack(m, -1.0, 0, -.95, 4, True)
    basket(m, 1.4, 0, 1.05, .3, .22)
    goods(m, 1.4, .1, 1.05, .22, 0)
    finish("stall", m, cell=.09)

    m = Build(104)
    stand(m, 17, .7)
    cloth(m, -1.0, .87, .66, 1.9, .55, (70, 94, 128), (206, 196, 170))
    cloth(m, 1.0, .87, .66, 1.9, .5, (150, 60, 48), (222, 190, 90))
    for i in range(7):                                              # bolts and folded lengths
        c = np.array(COTTON[i % 8], float)
        x = -1.68 + i * .56
        for k in range(2 + i % 3):
            t = np.array(COTTON[(i * 3 + k * 2) % 8], float)
            m.bar((.46, .055, .34), (x, .875 + k * .058, -.1 + .02 * (k % 2)), (0, m.rng.uniform(-4, 4), 0), "weave_dry", t, .008, .12)
        if i % 2:
            m.round((x, .9, -.56), (x, 1.5, -.7), .055, "weave_dry", c, 1, 10, 0, 2)
    m.round((-1.98, 2.12, .98), (1.98, 2.1, .98), .02, bend=.004)
    for i, (colour, stripe, check) in enumerate((((170, 38, 34), None, True), ((232, 226, 208), (176, 40, 40), False), ((60, 122, 92), (220, 186, 80), False),
                                                 ((66, 90, 140), None, True), ((214, 160, 62), (128, 40, 60), False), ((128, 52, 96), (222, 196, 120), False))):
        cloth(m, -1.62 + i * .64, 2.11, .98, .5, (.62, .86, .92, .6, .84, .9)[i], colour, stripe, check)
    m.bar((.62, .42, .42), (1.35, .2, -.9), mat="wood", shade=(196, 170, 140))
    finish("stall_cloth", m, cell=.09)

    m = Build(105)
    stand(m, 27, .15)
    m.wall("sticks", (2.0, .62), (-2.0, .62), .1, .78, .02, (), (226, 206, 170))
    for i, colour in enumerate(((226, 150, 30), (168, 34, 22), (120, 86, 46), (222, 206, 160), (70, 50, 38), (196, 178, 90))):    # turmeric, chilli, coriander, rice, pepper, lentils
        x = -1.7 + i * .5
        basket(m, x, .85, .22, .2, .09)
        lathe([(.18, .0), (.17, .03), (.05, .13), (.0, .16)], 14, (x, .88, .22), material="grain", color=colour, mesh=m, uv=(3, 1), angle=70, caps=False)
    for i in range(4):
        pot(m, -1.6 + i * .42, .85, -.32, .13 + .02 * (i % 2), ("clay", "dark_clay")[i % 2], "hari")
    for i in range(3):
        pot(m, .7 + i * .5, .85, -.3, .15, "clay", shade=(255, 240, 226))
    for i, x in enumerate((-1.5, -1.05, .4, .85)):                  # brooms, rope, a winnowing tray, from the pole
        m.round((x, 2.6, 1.14), (x, 2.2, 1.1), .004, "straw", sides=4, pieces=2, bend=0)
        if i == 2:
            basket(m, x, 1.86, 1.1, .2, .05, (240, 214, 160), True)
        else:
            for k in range(3):
                a = np.linspace(0, TAU, 15)
                tube(m, "straw", np.stack([x + np.sin(a) * .1, 2.1 - k * .02 + np.cos(a) * .13, np.full(15, 1.09 + k * .02)], 1), np.full(15, .016), 5, (236, 214, 168), (.1, 1))
    scales(m, 1.5, .86)
    for i in range(3):
        sack(m, -1.5 + i * .55, 0, -.92, 10 + i, i == 1)
    for x, z, r in ((1.5, 1.05, .3), (.95, 1.12, .24)):
        pot(m, x, 0, z, r, "clay", "motka")
    finish("stall_spice", m, cell=.09)

    m = Build(106)                                                   # pumpkins and gourds on a mat on the ground
    m.bar((1.5, .012, 1.05), (0, .012, 0), (0, 3, 0), "mat", (240, 224, 186), .004)
    for i in range(15):
        a, d = i * 2.4, .4 * math.sqrt(i / 15)
        r = m.rng.uniform(.085, .15)
        k = Mesh()
        u, v = np.meshgrid(np.linspace(0, TAU, 21), np.linspace(.02, .98, 9))
        rib = r * np.sin(v * math.pi) ** .75 * (1 + .06 * np.cos(u * 10))
        c = np.array(((214, 122, 40), (150, 142, 56), (196, 150, 70))[i % 3]) * m.rng.uniform(.8, 1.12)
        k.grid("paint", np.stack([np.cos(u) * rib, r * .72 - np.cos(v * math.pi) * r * .7, np.sin(u) * rib], -1), np.stack([u, v], -1), np.clip(c, 0, 255), flip=True)
        k.smooth(100)
        m.merge(k, (math.cos(a) * d * 1.4, .01, math.sin(a) * d), (0, m.rng.uniform(0, 360), 0))
        m.round((math.cos(a) * d * 1.4, r * 1.32, math.sin(a) * d), (math.cos(a) * d * 1.4 + .02, r * 1.32 + .05, math.sin(a) * d), .011, "wood", (120, 130, 80), sides=5, pieces=2)
    basket(m, .95, 0, .1, .28, .2)
    goods(m, .95, .1, .1, .2, 2)
    finish("pumpkins", m, cell=.05)


def pillow(rng, w, h, d, tone, tied):
    """One full jute sack, lying: flat above and below, bulging at the sides, its corners hanging. Its tied end points to `tied` (+1: +z)."""
    power = lambda c, e: np.sign(c) * np.abs(c) ** e
    u, v = np.meshgrid(np.linspace(0, TAU, 17), np.linspace(-math.pi / 2, math.pi / 2, 8))
    x, y, z = power(np.cos(v), .46) * power(np.cos(u), .5), power(np.sin(v), .72), power(np.cos(v), .46) * power(np.sin(u), .42)
    a, b = rng.uniform(0, 6, 2)
    lump = 1 + .05 * np.sin(x * 4 + a) * np.cos(z * 3 + b) + .025 * np.sin(x * 9 + z * 7 + b)
    p = np.stack([x * w * lump, y * h * lump - .03 * np.abs(x) ** 3 - .02 * np.abs(z) ** 3, z * d * lump], -1)
    p[..., 1] += .006 * np.sin(x * 15 + a) * np.abs(np.cos(v)) ** 6                               # creases where it bulges
    shade = np.clip(tone * (.8 + .2 * (y * .5 + .5))[..., None], 0, 255)
    q = Mesh().grid("sack", p, np.stack([u / TAU * 2 * (w + d) * 1.1, v * .2], -1), shade, flip=True)
    q.smooth(80)
    for e in ({-tied} if tied else (-1, 1)):                                                     # the closed end: a flat hem, sewn twice
        g = np.linspace(-1, 1, 7)
        hem = np.array([[(w * .92 * t, -.03 + .008 * math.sin(t * 7 + a) - .012 * k, e * (d * (.95 - .05 * t ** 4) + k * .045)) for t in g] for k in (0, 1)])
        for flip in (False, True):
            q.grid("sack", hem + [0, .004 * (1 if flip else -1), 0], np.stack([hem[..., 0], hem[..., 2]], -1), np.clip(tone * .86, 0, 255), flip=(e > 0) == flip)
        tube(q, "straw", hem.mean(0) + [0, .006, 0], np.full(7, .005), 4, (236, 226, 200), (.1, 1))
    if tied:                                                                                     # the neck, gathered and bound with cord
        r = np.array([.085, .036, .03, .05, .07]); g = np.linspace(0, TAU, 12)
        along = np.array([.9, 1.05, 1.13, 1.24, 1.33]) * d
        fold = 1 + .22 * np.cos(g * 5)
        neck = np.stack([np.outer(r, np.cos(g) * fold), np.outer(r * .8, np.sin(g) * fold) - (.02 + .25 * np.clip(along - d, 0, 1) ** 1.2)[:, None], tied * np.repeat(along[:, None], 12, 1)], -1)
        for flip in (False, True):
            q.grid("sack", neck if not flip else neck * [.94, .97, 1], np.stack([np.tile(g / TAU * .3, (5, 1)), np.repeat(along[:, None], 12, 1)], -1), np.clip(tone * (.9 if not flip else .6), 0, 255), flip=(tied > 0) == flip)
        ring = np.stack([.034 * np.cos(g), .028 * np.sin(g) - .035, np.full(12, tied * 1.1 * d)], 1)
        tube(q, "straw", ring, np.full(12, .008), 4, (150, 136, 110), (.1, 1))
    return q


def bags():
    """Sandbags of old jute sacks in five layers, laid like bricks. The body it stands in for (build.py, "sandbags") is 2.26 x 1.16 x .81 m."""
    m = Build(102)
    for i in range(5):
        n = 5 if i % 2 == 0 else 4
        for k in range(n):
            x = (k - (n - 1) / 2) * .445
            tone = np.array([255, 250, 236.]) * m.rng.uniform(.7, 1.) * np.array([1, m.rng.uniform(.97, 1.02), m.rng.uniform(.92, 1.04)])
            q = pillow(m.rng, m.rng.uniform(.225, .24), m.rng.uniform(.118, .128), m.rng.uniform(.33, .36), np.clip(tone, 0, 255), int(m.rng.choice([-1, 0, 1])))
            m.merge(q, (x + m.rng.uniform(-.015, .015), .115 + i * .212, m.rng.uniform(-.03, .03)), (m.rng.uniform(-3, 3), m.rng.uniform(-8, 8), m.rng.uniform(-4, 4)))
    finish("bags", m, cell=.06)


def fence():
    """Split bamboo, woven between stakes: 3.4 metres."""
    m = Build(103)
    for i in range(6):
        m.round((i * .66, -.2, 0), (i * .66 + m.rng.uniform(-.03, .03), 1.22, .0), .024, sides=6)
    for i in range(33):
        h = m.rng.uniform(.88, 1.14)
        m.bar((.038, h, .007), (.04 + i * .1, h / 2 - .02, .018 * (-1) ** i), (m.rng.uniform(-1, 1), m.rng.uniform(-9, 9), m.rng.uniform(-2.5, 2.5)), "pole", (222, 208, 184), .003)
    for y in (.24, .62, .95):
        m.round((-.08, y, .032), (3.38, y + m.rng.uniform(-.02, .02), .032), .013, sides=5)
        m.round((-.08, y, -.032), (3.38, y + m.rng.uniform(-.02, .02), -.032), .013, sides=5)
    finish("fence", m, cell=.06)


def crate():
    """A box of rough boards with a little of everything beside it."""
    m = Build(104)
    for y in (.09, .245, .4, .555, .7):
        for s in (-1, 1):
            m.bar((.86, .14, .02), (0, y, s * .33), shade=(214, 196, 172), jitter=.006)
            m.bar((.02, .14, .64), (s * .43, y, 0), shade=(206, 188, 166), jitter=.006)
    for i in range(5):
        m.bar((.86, .02, .125), (0, .775, -.27 + i * .135), shade=(216, 200, 178), jitter=.006)
    for x in (-.4, .4):
        for s in (-1, 1):
            m.bar((.07, .77, .024), (x, .385, s * .352), shade=(196, 178, 156))
    finish("crate", m, cell=.06)


def papers():
    m = Build(105)                                                   # the register: a ledger with a cloth back, open
    m.bar((.5, .012, .35), (0, .008, 0), mat="sack", shade=(150, 70, 60), jitter=.001, vary=0)
    n = 13
    u = np.linspace(-1, 1, n)
    h = .014 + .026 * np.exp(-((np.abs(u) - .22) / .26) ** 2) * (np.abs(u) > 1e-6)
    p = np.stack([np.stack([u * .235, h, np.full(n, s * .162)], -1) for s in (1, -1)])
    m.grid("ledger", p, np.stack([np.stack([u / 2 + .5, np.full(n, v)], -1) for v in (1., 0.)]), (255, 255, 255))
    for s in (1, -1):
        rim = np.stack([np.stack([u * .235, h, np.full(n, s * .162)], -1), np.stack([u * .235, np.full(n, .012), np.full(n, s * .162)], -1)])
        m.grid("paint", rim, None, (206, 190, 156), flip=s > 0)
    m.round((.05, .046, -.05), (.17, .043, .07), .0045, "wood", (120, 60, 50), sides=5, pieces=2, bend=0)
    save("book", m)
    m = Build(106)                                                   # a letter that was folded, held by a stone
    u, v = np.meshgrid(np.linspace(-1, 1, 7), np.linspace(-1, 1, 7))
    p = np.stack([u * .075, .006 + .016 * np.abs(np.sin(v * math.pi)) * .4 + .01 * u * u, v * .105], -1)
    m.grid("paper", p, np.stack([u / 2 + .5, v / 2 + .5], -1), (255, 250, 240), flip=True)
    ball(.03, 1, .12, 4, "ballast", (190, 180, 170), 90, (1.3, .8, 1), (.02, .03, -.04), m)
    save("letter", m)
    m = Build(107)                                                   # tin box of the clinic with a red cross, bottles beside
    m.bar((.52, .3, .28), (0, .155, 0), mat="enamel", shade=(206, 200, 184), jitter=.002)
    m.bar((.535, .05, .295), (0, .325, 0), mat="enamel", shade=(214, 208, 192), jitter=.002)
    for w, h in ((.18, .055), (.055, .18)):
        m.bar((w, h, .004), (0, .17, .143), mat="enamel", shade=(150, 36, 30), jitter=0, vary=0)
    m.round((-.09, .37, 0), (.09, .37, 0), .008, "iron", sides=5)
    for i in range(3):
        lathe([(.028, 0), (.028, .1), (.011, .125), (.011, .145)], 8, (.36, 0, -.08 + i * .08), material="enamel", color=[(96, 62, 34), (76, 100, 80), (200, 200, 186)][i], mesh=m)
    finish("medicine", m, cell=.05, floor=False)


# ---------------------------------------------------------------------------------------------------- water

def hull(m, length, width, depth, seed, shade=(150, 130, 112), sheer=.72, inside=True):
    """A country boat: planked, pointed at both ends, which rise high above the water. y = 0 is the water line."""
    t = np.linspace(-1, 1, 41)
    beam = np.clip(1 - np.abs(t) ** 2.35, 0, 1) ** .82
    rise = sheer * np.abs(t) ** 3.6
    rows = [(-1, .0, .22), (-.8, .62, .1), (-.35, .9, .02), (.25, 1.02, 0), (.8, 1.06, 0), (1., 1.09, 0)]
    for s in (-1, 1):
        for skin in ((0, .035) if inside else (0,)):
            pts, uv = [], []
            for k, (v, w, keel) in enumerate(rows):
                y = depth * (v * .5) + rise * (1 if v > -.9 else .92) + keel * np.abs(t) ** 2
                pts.append(np.stack([t * length / 2, y + skin * .7 * (v < .9), s * np.maximum(beam * w * width / 2 - skin, 0)], -1))
                uv.append(np.stack([np.full(41, (v + 1) * .42), t * length / 2], -1))
            tone = np.asarray(shade, float) * (.72 if skin else 1)
            m.grid("wood", np.array(pts), np.array(uv), tone, flip=(s < 0) != bool(skin))
        rim = np.stack([t * length / 2, depth * .5 + rise + .012, s * beam * 1.075 * width / 2], -1)
        tube(m, "wood", rim, np.full(41, .03), 6, np.asarray(shade, float) * .86, (.2, 1))
    for e in (-1, 1):
        m.round((e * length * .47, depth * .1 + sheer * .72, 0), (e * length * .505, depth * .5 + sheer + .1, 0), .05, "wood", np.asarray(shade) * .85)
    return lambda x: float(np.interp(abs(2 * x / length), np.abs(t[20:]), beam[20:])) * width / 2, lambda x: depth * .5 + sheer * abs(2 * x / length) ** 3.6


def canopy(m, x0, x1, width, high, y, seed):
    """The bent roof of mats over the middle of a boat."""
    a = np.linspace(0, math.pi, 15)
    x = np.linspace(x0, x1, 9)
    for flip in (False, True):
        k = .0 if not flip else .02
        p = np.array([[(u, y + math.sin(b) * (high - k) + .012 * math.sin(u * 7 + b * 3), -math.cos(b) * (width / 2 - k)) for b in a] for u in x])
        q = np.array([[(b * high, u) for b in a] for u in x])
        m.grid("bera" if not flip else "mat", p, q, (222, 204, 170) if not flip else (176, 156, 124), flip=flip)
    for u in np.linspace(x0, x1, 7):                                 # hoops outside, battens along
        tube(m, "pole", [(u, y + math.sin(b) * (high + .012), -math.cos(b) * (width / 2 + .012)) for b in a], np.full(15, .014), 5, (240, 226, 200))
    for b in (.35, .9, math.pi / 2, math.pi - .9, math.pi - .35):
        m.round((x0 - .05, y + math.sin(b) * (high + .025), -math.cos(b) * (width / 2 + .025)), (x1 + .05, y + math.sin(b) * (high + .025), -math.cos(b) * (width / 2 + .025)), .014, sides=5, bend=.002)


def boats():
    m = Build(111)                                                   # the ferry
    half, edge = hull(m, 10.9, 2.3, .78, 3, (150, 124, 104), .74)
    for i in range(-10, 11):                                         # deck of loose boards
        x = i * .43
        w = half(x) * 2 * .93
        if w > .3:
            m.bar((.4, .032, w), (x, .17 + .62 * abs(x / 5.45) ** 3.6, 0), (0, 0, math.degrees(math.atan(2.45 * .62 * (x / 5.45) * abs(x / 5.45) ** 1.6 / 5.45 * 1.4))), "deck", (214, 196, 176), .008)
    for x in np.linspace(-4.2, 4.2, 9):
        m.bar((.07, .09, half(x) * 2.02), (x, edge(x) - .1, 0), shade=(156, 134, 116))
    canopy(m, -1.95, 1.95, 2.02, 1.32, .4, 5)
    m.round((4.1, .5, .75), (6.4, -.5, 1.5), .035, "wood", (190, 166, 140))        # the steering oar
    m.bar((.9, .3, .03), (6.15, -.38, 1.42), (0, 18, -23), shade=(186, 162, 138))
    m.round((-4.6, .62, -.2), (3.2, 1.98, .42), .03, bend=.006)                     # the long pole lies on the roof
    for x, z in ((-2.9, .45), (-2.75, -.4)):
        basket(m, x, .24, z, .26, .24)
    sack(m, 2.75, .2, -.4, 5)
    pot(m, 2.65, .2, .45, .17)
    tube(m, "sack", [(-5.1, 1.0, 0), (-5.3, .8, .1), (-5.2, .62, .25), (-4.7, .6, .2)], np.full(4, .016), 5, (200, 180, 140), (.1, 1))
    finish("boat", m, cell=.09, floor=False)
    m = Build(112)                                                   # a small open dinghy
    half, edge = hull(m, 6.2, 1.25, .5, 4, (132, 116, 104), .46)
    for x in np.linspace(-2.2, 2.2, 7):
        m.bar((.3, .025, half(x) * 1.9), (x, .1 + .4 * abs(x / 3.1) ** 3.6, 0), mat="deck", shade=(200, 186, 170), jitter=.008)
    for x in (-1.5, 0, 1.5):
        m.bar((.16, .03, half(x) * 2.04), (x, edge(x) - .05, 0), shade=(170, 150, 132))
    m.round((-1.9, .3, .1), (2.6, .52, -.25), .022, bend=.004)
    m.bar((.5, .02, .2), (1.2, .22, .22), (0, 30, 4), shade=(190, 170, 148))
    basket(m, -.75, .13, 0, .22, .2)
    finish("dinghy", m, cell=.08, floor=False)


def jetty():
    """Bamboo piles, cross pieces with rope, and boards of uneven length. The deck is at y = 0."""
    m = Build(113)
    z = -3.95
    while z < 3.95:
        w = m.rng.uniform(.17, .27)
        long = 3.8 + m.rng.uniform(-.14, .2)
        m.bar((long, .045, w - .016), (m.rng.uniform(-.05, .05), -.03 + m.rng.uniform(-.006, .008), z + w / 2), (m.rng.uniform(-.4, .4), m.rng.uniform(-1.2, 1.2), m.rng.uniform(-.35, .35)), "deck",
              (226, 214, 200), .008, .22)
        z += w
    for x in (-1.5, 0, 1.5):
        m.round((x, -.12, -4), (x, -.12, 4), .065, bend=.003)
    for i, k in enumerate((-3.7, -1.25, 1.25, 3.75)):
        m.round((-2.05, -.23, k), (2.05, -.23, k), .06, bend=.003)
        for s in (-1, 1):
            m.round((s * 1.82, -2.9, k), (s * 1.86, .92 if i % 3 == 0 else .42, k + .02), .075, sides=9, bend=.004)
            m.lash((s * 1.84, -.2, k), .1, turns=5)
            m.round((s * 1.8, -1.8, k), (-s * .4, -.28, k), .035)
        m.round((-.1, -2.9, k), (0, -.25, k), .06)
    for s in (-1, 1):                                               # a rail for the hand on one half
        m.round((s * 1.88, .86, 3.8), (s * 1.88, .3, 1.2), .03, bend=.004) if s < 0 else None
    tube(m, "sack", [(1.9, .3, 3.76), (2.3, .06, 3.9), (3.0, -.2, 4.4), (3.7, -.12, 5.0)], np.full(4, .018), 6, (210, 190, 150), (.1, 1))
    for a in np.linspace(0, TAU * 2, 25):                           # coil of rope
        pass
    ring = [(-1.45 + math.cos(a) * (.2 - .004 * a), .012 + .012 * a / TAU, 3.2 + math.sin(a) * (.2 - .004 * a)) for a in np.linspace(0, TAU * 3, 40)]
    tube(m, "sack", ring, np.full(40, .016), 5, (206, 186, 146), (.1, 1))
    basket(m, 1.35, 0, -2.9, .26, .24)
    finish("jetty", m, cell=.1, floor=False)


def nets():
    """A net dries on poles; a trap of split bamboo; floats of gourd."""
    m = Build(114)
    for x, z in ((-1.7, 0), (0, .1), (1.7, -.05)):
        m.round((x, -.3, z), (x + .05, 2.0, z), .035)
    m.round((-1.9, 1.92, .02), (1.9, 1.88, .02), .025, bend=.008)
    u, v = np.meshgrid(np.linspace(-1.65, 1.65, 23), np.linspace(0, 1, 8))
    p = np.stack([u + .04 * np.sin(v * 5 + u * 3), 1.88 - v * (1.25 + .2 * np.sin(u * 2.3)), .05 + .12 * np.sin(u * 4.2) * v + .06 * np.sin(u * 11) * v], -1)
    m.grid("net", p, np.stack([u * 1.1, v * 1.4], -1), (255, 255, 255))
    for i in range(12):
        lathe([(0, 0), (.035, .02), (.04, .05), (0, .08)], 7, (-1.6 + i * .29, p[-1, min(22, i * 2), 1] - .06, p[-1, min(22, i * 2), 2]), material="clay", mesh=m)
    for k in range(22):                                             # polo, the bell-shaped trap
        a = k / 22 * TAU
        m.round((2.55 + math.cos(a) * .3, 0, .4 + math.sin(a) * .3), (2.55 + math.cos(a) * .08, .55, .4 + math.sin(a) * .08), .006, sides=4, pieces=3, bend=.03)
    for h, r in ((.03, .29), (.25, .21), (.52, .09)):
        tube(m, "pole", [(2.55 + math.cos(a) * r, h, .4 + math.sin(a) * r) for a in np.linspace(0, TAU, 15)], np.full(15, .007), 4, (230, 214, 186))
    split(m, .9)
    bake(m, .08, keep=("net",))
    save("nets", m)
    print("nets", m.triangles())


# ---------------------------------------------------------------------------------------------------- railway

def rail_profile(m, x0, x1, z, y, bend=0):
    """Flat-bottomed rail of about 40 kg for each metre."""
    form = [(-.056, 0), (.056, 0), (.056, .009), (.012, .024), (.0075, .04), (.0075, .092), (.031, .102), (.0315, .124), (.026, .13), (-.026, .13), (-.0315, .124), (-.031, .102), (-.0075, .092), (-.0075, .04), (-.012, .024), (-.056, .009), (-.056, 0)]
    n = len(form)
    p = np.array([[(x, y + b, z + a) for a, b in form] for x in (x0, x1)])
    way = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(np.array(form), axis=0).T))])
    k = Mesh().grid("rail", p, np.array([[(w, x) for w in way] for x in (x0, x1)]), (206, 190, 178), flip=True)
    k.smooth(35)
    m.merge(k)
    top = np.array([[(x, y + .1306, z + a) for a in (-.024, .02)] for x in (x0, x1)])
    m.grid("rail_top", top, None, (255, 255, 255), flip=False)


def track():
    """Twelve metres: ballast of broken brick and stone, sleepers with tie plates and spikes, joints of the rails."""
    from land import noise
    m = Build(121)
    x, z = np.meshgrid(np.linspace(-6, 6, 61), np.linspace(-2.7, 2.7, 37))
    edge = np.clip((2.45 - np.abs(z)) / 1.05, -.2, 1)
    lump = (noise(x % 12, z, .21, 71) + noise((x + 6) % 12, z, .09, 72) * .6 - .8) * .05 * np.cos(x / 6 * math.pi / 2) ** .15
    y = -.06 + .2 * np.clip(edge, 0, 1) ** .8 + lump * np.clip(edge * 3, 0, 1)
    y = np.where(edge <= 0, -.12, y)
    for s in (-.72, .72):                                           # clean below the rails
        y = np.where(np.abs(z - s) < .1, np.minimum(y, .12), y)
    k = Mesh().grid("ballast", np.stack([x, y, z], -1), np.stack([x, z], -1), np.clip(236 + lump[..., None] * 1500, 120, 255) * np.ones(3), flip=True)
    m.merge(k)
    for i in range(19):
        a = -5.7 + i * .6335
        m.bar((.235, .13, 2.5 + m.rng.uniform(-.08, .08)), (a, .125, m.rng.uniform(-.04, .04)), (0, m.rng.uniform(-1.4, 1.4), 0), "deck", (150, 128, 112), .012, .25)
        for s in (-1, 1):
            m.bar((.17, .012, .24), (a, .196, s * .72), mat="rail", shade=(180, 160, 146), jitter=.001)
            for b in (-1, 1):
                m.bar((.03, .03, .03), (a + b * .05, .212, s * .72 + b * .085), mat="rail", shade=(170, 150, 136), jitter=.002)
    for s in (-.72, .72):
        rail_profile(m, -6, 6, s, .2)
        m.bar((.56, .06, .014), (-5.95 + .28, .27, s + .02), mat="rail", shade=(190, 170, 156), jitter=.001)
        m.bar((.56, .06, .014), (-5.95 + .28, .27, s - .02), mat="rail", shade=(190, 170, 156), jitter=.001)
    stones = Build(122)
    for i in range(150):
        a, b = stones.rng.uniform(-5.9, 5.9), stones.rng.uniform(-2.7, 2.7)
        if min(abs(b - .72), abs(b + .72)) < .12:
            continue
        s = stones.rng.uniform(.022, .05)
        e = min(1, max(0, (2.45 - abs(b)) / 1.05))
        ball(s, 0, .25, i, "ballast", np.clip(np.array([1, .93, .88]) * stones.rng.uniform(130, 235), 0, 255), 0, (1.2, .8, 1), (a, -.03 + .2 * e ** .8, b), stones)
    m.merge(stones)
    finish("track", m, cell=.09)


def truss():
    """A through truss of riveted steel, 15 metres, between abutments of brick; boards for walking beside the rails."""
    m = Build(123)
    tone = (206, 196, 186)
    rivet = lambda x, y, z, s: ball(.017, 0, material="steel", color=(196, 184, 172), smooth_angle=90, mesh=m, at=(x, y, z + s * .012), scale=(1, 1, .6))
    for s in (-1, 1):
        z = s * 2.6
        for y, k in ((.02, .3), (2.72, .24)):                       # chords: two angles and a plate
            m.bar((15, k, .016), (0, y, z), mat="steel", shade=tone, jitter=0, vary=.04)
            for e in (-1, 1):
                m.bar((15, .02, .17), (0, y + e * k / 2, z), mat="steel", shade=tone, jitter=0, vary=.04)
        for i in range(6):
            x = i * 3 - 7.5
            for e in (-1, 1):
                m.bar((.018, 2.64, .15), (x + e * .07, 1.37, z), mat="steel", shade=tone, jitter=0, vary=.06)
            m.bar((.15, 2.6, .012), (x, 1.37, z), mat="steel", shade=tone, jitter=0, vary=.06)
            for y in (.12, 2.6):                                    # gusset plates with rivets
                m.bar((.66, .46, .014), (x if 0 < i < 5 else x + (.22 if i == 0 else -.22), y, z - s * .03), mat="steel", shade=(198, 188, 178), jitter=0, vary=.05)
                for a in range(4):
                    for b in range(3):
                        rivet((x if 0 < i < 5 else x + (.22 if i == 0 else -.22)) - .24 + a * .16, y - .15 + b * .15, z - s * .04, -s)
            if i < 5:
                turn = 41.5 * (-1) ** i
                for e in (-1, 1):
                    m.bar((3.95, .018, .11), (x + 1.5 - e * .05 * math.sin(math.radians(turn)), 1.37 + e * .05 * math.cos(math.radians(turn)), z), (0, 0, turn), "steel", tone, 0, .06)
                m.bar((3.95, .1, .01), (x + 1.5, 1.37, z), (0, 0, turn), "steel", tone, 0, .06)
        for i in range(24):
            rivet(-7.2 + i * .63, .02, z - s * .012, -s)
            rivet(-7.2 + i * .63, 2.72, z - s * .012, -s)
        m.bar((15, .035, .05), (0, 1.05, z - s * .16), mat="steel", shade=tone, jitter=0)     # a rail for the hand
    for i in range(6):                                              # cross beams below, bracing between
        x = i * 3 - 7.5
        m.bar((.02, .42, 5.2), (x, -.2, 0), mat="steel", shade=tone, jitter=0, vary=.06)
        for e in (-.41, .01):
            m.bar((.2, .02, 5.2), (x, e, 0), mat="steel", shade=tone, jitter=0, vary=.06)
    for z in (-.72, .72):
        m.bar((15, .3, .02), (0, -.12, z), mat="steel", shade=tone, jitter=0, vary=.04)
        m.bar((15, .02, .2), (0, .03, z), mat="steel", shade=tone, jitter=0, vary=.04)
    for i in range(25):
        x = -7.35 + i * .6125
        m.bar((.23, .13, 2.6), (x, .1, 0), (0, m.rng.uniform(-1, 1), 0), "deck", (150, 128, 112), .012, .25)
        for s in (-1, 1):
            m.bar((.17, .012, .24), (x, .172, s * .72), mat="rail", shade=(180, 160, 146), jitter=.001)
    for z in (-.72, .72):
        rail_profile(m, -7.6, 7.6, z, .175)
    for z in (-1.7, -1.45, -.32, 0, .32, 1.45, 1.7):                 # walking boards
        for i in range(5):
            m.bar((3.0, .035, .23), (-6 + i * 3 + m.rng.uniform(-.03, .03), .182 + m.rng.uniform(-.004, .006), z), (0, m.rng.uniform(-.4, .4), 0), "deck", (214, 202, 188), .008, .2)
    for s in (-1, 1):                                               # abutments
        m.bar((1.5, 3.2, 6.6), (s * 8.05, -1.75, 0), mat="station_wall", shade=(196, 178, 160), jitter=.01, vary=0, taper=.96)
        m.bar((1.7, .22, 6.8), (s * 8.05, -.16, 0), mat="station_wall", shade=(214, 200, 184), jitter=.006, vary=0)
    split(m, 1.1)
    bake(m, .12, floor=False, keep=("rail_top",))
    save("truss", m)
    print("truss", m.triangles())


def signal():
    """An arm signal beside the track, ladder and lamp."""
    m = Build(124)
    m.bar((.2, 6.2, .2), (0, 3.0, 0), mat="steel", shade=(206, 200, 190), jitter=0, taper=.6)
    m.bar((1.25, .2, .02), (.62, 5.5, .12), (0, 0, 2), "enamel", (156, 44, 34), 0)
    m.bar((.12, .2, .024), (1.05, 5.51, .12), (0, 0, 2), "enamel", (226, 220, 206), 0)
    for s in (-1, 1):
        m.round((s * .15, 0, -.5), (s * .15, 5.1, -.12), .014, "iron", sides=5, bend=0)
    for i in range(16):
        m.round((-.15, .25 + i * .31, -.48 + i * .023), (.15, .25 + i * .31, -.48 + i * .023), .009, "iron", sides=4, pieces=2, bend=0)
    m.bar((.18, .24, .18), (0, 5.75, .14), mat="iron")
    finish("signal", m, cell=.12)


# ---------------------------------------------------------------------------------------------------- life in the village

def cart():
    """A two-wheeled ox cart with a load of sacks."""
    m = Build(131)
    for s in (-1, 1):
        x = s * .98
        for i in range(12):                                         # rim of six bent pieces, twelve spokes
            a, b = i * TAU / 12, (i + 1) * TAU / 12
            q = [(x, .73 + .68 * math.cos(t), .68 * math.sin(t)) for t in np.linspace(a, b, 4)]
            tube(m, "wood", q, np.full(4, .055), 6, np.array([176, 150, 128.]) * m.rng.uniform(.85, 1), (.25, 1))
            c = (a + b) / 2
            m.round((x, .73, 0), (x, .73 + .64 * math.cos(c), .64 * math.sin(c)), .026, "wood", (186, 160, 136), sides=6, pieces=2)
        m.round((x - .11, .73, 0), (x + .11, .73, 0), .1, "wood", (166, 140, 118), sides=10, pieces=2, bend=0)
        ring = [(x, .73 + .735 * math.cos(t), .735 * math.sin(t)) for t in np.linspace(0, TAU, 33)]
        tube(m, "rail", ring, np.full(33, .014), 4, (200, 180, 166), (.1, 1))
        for y in (.92, 1.08, 1.24):
            m.bar((.028, .1, 2.35), (s * .79, y, 0), shade=(196, 172, 146), jitter=.008)
        for z in (-1.1, 0, 1.1):
            m.round((s * .8, .76, z), (s * .8, 1.4, z), .03)
        m.round((s * .66, .76, -1.2), (s * .24, .5, 3.6), .055, "wood", (186, 162, 138), bend=.004)
    m.round((-1.0, .73, 0), (1.0, .73, 0), .06, "wood", (160, 136, 114), bend=0)
    m.round((-.8, .56, 3.5), (.8, .56, 3.5), .05, "wood", (176, 150, 126))
    for i in range(8):
        m.bar((.185, .03, 2.45), (-.66 + i * .19, .83, 0), shade=(206, 186, 162), jitter=.008)
    for i, (x, z) in enumerate(((-.4, -.75), (.35, -.7), (-.35, .05), (.4, .1), (-.38, .8), (.33, .78))):
        sack(m, x, .85, z, 10 + i, lie=True, turn=90 * (i % 2) + 8 * i, size=.95)
    finish("cart", m, cell=.08)


def washing():
    """Saris and lungis dry on a line between two bamboo poles. They sway: alpha is the weight of the wind."""
    from plants import Plant
    m = Build(132)
    for x in (-2.85, 2.85):
        m.round((x, -.3, 0), (x * 1.01, 2.45, 0), .04)
        m.round((x * 1.01, 2.35, 0), (x * 1.28, 0, .3), .008, "sack", sides=4)
    line = [(x, 2.3 - .2 * (1 - (x / 2.85) ** 2), 0) for x in np.linspace(-2.85, 2.85, 21)]
    tube(m, "sack", line, np.full(21, .007), 4, (190, 176, 140), (.05, 1))
    bake(m, .1)
    c = Plant()
    for part, (p, n, uv, col) in m.parts.items():
        c.add(part, np.concatenate(p), np.concatenate(n), np.concatenate(uv), np.concatenate(col))
    for i, (colour, rim, wide, long) in enumerate((((150, 60, 44), (214, 176, 96), 1.25, 1.35), ((214, 196, 150), (140, 50, 44), 1.1, 1.05), ((62, 116, 118), (206, 190, 150), 1.3, 1.45), ((196, 186, 162), (90, 100, 110), .8, .82))):
        x0 = -2.45 + i * 1.32
        u, v = np.meshgrid(np.linspace(0, 1, 23), np.linspace(0, 1, 13))
        x = x0 + u * wide * (1 - .06 * v)
        top = 2.3 - .2 * (1 - (x / 2.85) ** 2)
        z = (.035 + .05 * v) * np.sin(u * 17 + i * 2 + v * 1.4) + .03 * np.sin(u * 7 + i) * v
        p = np.stack([x, top + .01 - v * long - .03 * np.sin(u * 5 + i) * v, z], -1)
        band = (v > .9) | (u < .05) | (u > .95)
        col = np.where(band[..., None], np.array(rim, float), np.array(colour, float)) * (.84 + .16 * np.cos(u * 17 + i * 2 + v * 1.4))[..., None]
        col = np.concatenate([np.clip(col, 0, 255), (v * 235)[..., None]], -1)
        c.grid("cloth_line", p, np.stack([u * wide, v * long], -1), col, flip=True)
    save("line", c)
    print("line", c.triangles())


def wreck():
    """What a storm left of a tea stall."""
    m = Build(133)
    for i in range(9):
        m.bar((.19, .035, 2.6 + m.rng.uniform(-.7, .4)), (i * .42 - 1.7, .06 + .03 * (i % 3), .3 + m.rng.uniform(-.3, .3)), (m.rng.uniform(-3, 5), i * 13 - 45, m.rng.uniform(-6, 6)), "wood", (206, 192, 176), .01, .25)
    m.round((-1.7, -.1, -1.0), (-1.55, 1.9, -1.1), .06)
    m.round((1.7, -.1, -1.0), (1.95, 1.35, -1.35), .06)
    m.round((-1.9, 1.62, -1.15), (2.1, 1.05, -1.2), .05)
    k = Build(134)
    sheets(k, -2.05, 2.05, (0, 1.75), (1.32, -1.4), 9, .7, sunk=.12)
    m.merge(k, (.05, .1, .1), (0, 3, -2))
    bench(m, 1.3, 1.55, 1.3, 0, turn=24)
    pot(m, -1.2, .0, 1.5, .16, "dark_clay", "hari", tilt=(0, 0, 74))
    pot(m, .2, .02, 1.75, .13, tilt=(80, 0, 20))
    basket(m, -1.9, .02, 1.1, .25, .2)
    finish("wreck", m, cell=.09)


def tubewell():
    """A hand pump of cast iron on a small slab."""
    m = Build(135)
    m.bar((1.5, .14, 1.3), (0, .03, .25), mat="station_wall", shade=(186, 180, 168), jitter=.012, vary=0, taper=.96)
    lathe([(.11, 0), (.11, .04), (.06, .07), (.055, .62), (.09, .64), (.095, .92), (.075, .95), (.03, .99)], 14, (0, .1, 0), material="steel", color=(150, 180, 166), mesh=m, angle=40)
    tube(m, "steel", [(0, .82, .07), (0, .84, .2), (0, .8, .29), (0, .7, .33)], [.035, .034, .032, .03], 9, (150, 180, 166), (.2, 1))
    m.bar((.045, .22, .05), (0, 1.14, -.09), mat="steel", shade=(150, 180, 166), jitter=0)
    tube(m, "steel", [(0, 1.09, .06), (0, 1.22, -.09), (0, 1.12, -.42), (0, .86, -.7), (0, .8, -.76)], [.014, .022, .02, .018, .02], 7, (160, 170, 160), (.1, 1))
    pot(m, .02, .1, .36, .17, "brass", "kolshi")
    pot(m, .48, .1, .3, .18, "clay")
    m.bar((.5, .09, .34), (-.5, .13, .5), mat="ballast", shade=(190, 184, 176), jitter=.03)
    finish("tubewell", m, cell=.06)


def haystack():
    """Straw around a pole, combed down by the rain."""
    from land import noise
    m = Build(136)
    form = [(1.35, 0), (1.62, .35), (1.74, .8), (1.66, 1.3), (1.38, 1.85), (.98, 2.35), (.52, 2.75), (.16, 3.0), (.06, 3.1)]
    y = np.linspace(0, 1, 26) ** .9 * 3.1
    r = np.interp(y, [b for _, b in form], [a for a, _ in form])
    a = np.linspace(0, TAU, 41)
    aa, yy = np.meshgrid(a, y)
    rr = np.repeat(r[:, None], 41, 1) * (1 + .09 * (noise(np.cos(aa) * 3, np.sin(aa) * 3 + yy, 1.1, 91, 2) - .5) * 2) + .03 * (noise(aa * 9 % 60, yy * 2, .5, 92) - .5)
    rr[:, -1] = rr[:, 0]
    p = np.stack([np.cos(aa) * rr, yy - .05, np.sin(aa) * rr], -1)
    tone = np.array([255, 240, 206.]) * (.72 + .3 * noise(np.cos(aa) * 3, np.sin(aa) * 3 + yy, .7, 93, 2))[..., None]
    k = Mesh().grid("straw", p, np.stack([aa * 1.5, -yy], -1), np.clip(tone, 0, 255), flip=True)
    k.smooth(80)
    m.merge(k)
    for i in range(900):
        b, h = m.rng.uniform(0, TAU), 3.0 * m.rng.random() ** 1.3
        q = float(np.interp(h, y, r))
        out = np.array([math.cos(b), 0, math.sin(b)])
        s = out * q * 1.0 + (0, h - .05, 0)
        way = unit(out * m.rng.uniform(.3, 1) + (0, -m.rng.uniform(.4, 1.4), 0) + m.rng.normal(0, .25, 3))
        side = unit(np.cross(way, out)) * m.rng.uniform(.005, .011)
        tip = s + way * m.rng.uniform(.12, .36)
        c = np.clip(np.array([230, 206, 150]) * m.rng.uniform(.55, 1.08), 0, 255)
        w = m.rng.uniform(0, 2)
        for f in (1, -1):
            m.add("straw", [s - side * f, s + side * f, tip], None, [(w, 0), (w + .02, 0), (w + .01, .3)], c)
    m.round((0, 2.8, 0), (.05, 3.9, 0), .035)
    pot(m, .03, 3.72, 0, .13, "dark_clay", "hari", tilt=(180, 0, 0))
    finish("haystack", m, cell=.12)


def bicycle():
    """A roadster leans on its stand."""
    m = Build(137)
    black = (120, 116, 112)
    for x in (-.55, .55):
        ring = lambda r, t, mat, c, n=33: tube(m, mat, [(x + math.cos(a) * r, .355 + math.sin(a) * r, 0) for a in np.linspace(0, TAU, n)], np.full(n, t), 6, c, (.05, 1))
        ring(.335, .02, "ink", (190, 186, 180))
        ring(.312, .009, "iron", (230, 226, 220))
        for i in range(16):
            a = i / 16 * TAU
            m.round((x, .355, .018 * (-1) ** i), (x + math.cos(a) * .31, .355 + math.sin(a) * .31, 0), .0016, "iron", (240, 240, 236), sides=3, pieces=2, bend=0)
        m.round((x, .355, -.04), (x, .355, .04), .016, "iron", sides=6, pieces=2, bend=0)
        q = [(x + math.cos(a) * .375, .355 + math.sin(a) * .375, 0) for a in np.linspace(.35, 2.5, 12)]
        tube(m, "iron", q, np.full(12, .02), 5, black, (.1, 1))
    tube_ = lambda a, b, r=.014: m.round((*a, 0), (*b, 0), r, "iron", black, sides=7, pieces=2, bend=0, taper=1)
    head, seat, pedal = (.38, .84), (-.2, .84), (-.03, .33)
    for a, b in ((head, seat), (head, pedal), (seat, pedal), (seat, (-.55, .355)), (pedal, (-.55, .355)), ((.36, .95), (.55, .355)), (seat, (-.23, .93))):
        tube_(a, b)
    tube(m, "iron", [(.2, .98, -.27), (.33, 1.0, -.2), (.37, .99, 0), (.33, 1.0, .2), (.2, .98, .27)], np.full(5, .011), 6, (200, 196, 188), (.05, 1))
    m.bar((.24, .05, .15), (-.24, .95, 0), (0, 0, 4), "sack", (110, 76, 56), .006, taper=.8)
    m.bar((.42, .012, .13), (-.52, .75, 0), mat="iron", shade=black, jitter=0)
    ring = [(-.03 + math.cos(a) * .09, .33 + math.sin(a) * .09, .04) for a in np.linspace(0, TAU, 17)]
    tube(m, "iron", ring, np.full(17, .008), 4, (190, 184, 176), (.05, 1))
    for s in (-1, 1):
        m.round((-.03, .33, s * .05), (-.03 + s * .12, .33 - s * .11, s * .07), .009, "iron", sides=4, pieces=2, bend=0)
        m.bar((.09, .02, .07), (-.03 + s * .12, .33 - s * .11, s * .11), mat="ink", jitter=0)
    m.round((-.05, .33, .04), (-.2, -.01, .2), .011, "iron", black, sides=5, pieces=2, bend=0)
    k = Mesh().merge(m, (0, 0, 0), (0, 0, 0))
    r = Build(138)
    r.merge(k, (0, .012, 0), (7, 0, 0))
    finish("bicycle", r, cell=.05)


def trellis():
    """Macha: a frame of bamboo with gourds hanging through it. The leaves are plants placed by build.py."""
    from plants import Plant, card
    m = Build(139)
    for x in (-1.5, 0, 1.5):
        for z in (-1, 1):
            m.round((x, -.2, z), (x + .04, 1.82, z), .035)
    for i in range(9):
        m.round((-1.75, 1.8, -1.1 + i * .275), (1.75, 1.8, -1.1 + i * .275), .015, sides=5)
    for i in range(11):
        m.round((-1.65 + i * .33, 1.83, -1.2), (-1.65 + i * .33, 1.83, 1.2), .012, sides=4)
    for i in range(7):
        x, z, k = m.rng.uniform(-1.4, 1.4), m.rng.uniform(-.9, .9), m.rng.uniform(.8, 1.25)
        lathe([(0, 0), (.06, .02), (.085, .1), (.07, .2), (.04, .3), (.02, .4), (0, .42)], 12, (x, 1.76 - .42 * k, z), material="paint", color=(150, 176, 112), mesh=m, angle=70)
    bake(m, .09)
    c = Plant()
    for part, (p, n, uv, col) in m.parts.items():
        c.add(part, np.concatenate(p), np.concatenate(n), np.concatenate(uv), np.concatenate(col))
    rng = np.random.default_rng(14)
    for i in range(110):
        x, z = rng.uniform(-1.7, 1.7), rng.uniform(-1.15, 1.15)
        edge = rng.random() < .25
        up = unit((rng.normal(0, 1), rng.uniform(-.5, .2) if edge else rng.uniform(.05, .5), rng.normal(0, 1)))
        s = rng.uniform(.34, .56)
        card(c, "twig_bush", (x, 1.8, z), up * s, unit(np.cross(up, (0, 1, .1))) * s * .5, int(rng.integers(2)), np.clip(np.array([226, 240, 190]) * rng.uniform(.75, 1.08), 0, 255), 90, np.array([0, .8, 0]), soft=.6)
    save("trellis", c)
    print("trellis", c.triangles())


def ghat():
    """Steps of palm trunks and brick down to the pond, with a washing stone."""
    m = Build(141)
    for i in range(7):
        y, z = .02 - i * .17, i * .36
        m.round((-1.3 + m.rng.uniform(-.1, .1), y, z), (1.3 + m.rng.uniform(-.1, .1), y + m.rng.uniform(-.02, .02), z), .1, "palm_bark", (236, 226, 210), .95, 10, .006)
        for s in (-1, 1):
            m.round((s * 1.1, y - .5, z + .12), (s * 1.12, y + .14, z + .13), .035)
    m.bar((.75, .16, .55), (1.85, -.1, 1.0), (0, 18, 3), "ballast", (190, 184, 176), .05, taper=.85)
    pot(m, -1.7, -.02, .2, .2, "brass")
    finish("ghat", m, cell=.1)


def small():
    """Things that stand around a yard: water jars, baskets, a winnowing tray, an axe in a block."""
    m = Build(142)
    pot(m, 0, 0, 0, .33, "clay", "motka")
    pot(m, .62, 0, .12, .26, "clay", "motka", (230, 214, 200))
    pot(m, .25, 0, .52, .18)
    basket(m, -.62, 0, .3, .32, .2)
    basket(m, -.6, .02, .32, .3, .18, (226, 206, 170))
    m.bar((.55, .02, .48), (.95, .28, .1), (70, 12, 0), "mat", (240, 224, 190), .006)
    finish("jars", m, cell=.07)
    m = Build(143)
    m.round((0, -.05, 0), (.02, .4, 0), .23, "bark_brown_02", (220, 206, 190), .97, 12, 0, 2)
    m.bar((.03, .5, .035), (.1, .62, .02), (0, 0, -28), shade=(206, 180, 146))
    m.bar((.16, .1, .03), (-.02, .43, .02), (0, 0, -28), mat="iron")
    for i in range(16):
        a = m.rng.uniform(0, TAU)
        d = m.rng.uniform(.3, .85)
        m.bar((.07, .06, .42), (math.cos(a) * d, .03 + .05 * (i % 3), math.sin(a) * d), (m.rng.uniform(-6, 6), m.rng.uniform(0, 180), m.rng.uniform(0, 60)), "wood", (226, 200, 164), .012, .2)
    finish("chopping", m, cell=.06)
    m = Build(144)                                                   # chatai with rice to dry and a tray, below a roof
    m.bar((2.0, .012, 1.35), (0, .01, 0), mat="mat", shade=(244, 230, 196), jitter=.004)
    u, v = np.meshgrid(np.linspace(-1, 1, 17), np.linspace(-1, 1, 13))
    h = .03 * np.clip(1 - np.maximum(np.abs(u), np.abs(v)) ** 6, 0, 1) + .006 * np.sin(v * 38)
    m.grid("grain", np.stack([u * .85, .012 + h, v * .55], -1), np.stack([u, v], -1), (255, 255, 255), flip=True)
    basket(m, .75, .03, -.35, .3, .06, flat=True)
    finish("drying", m, cell=.05)


def egrets():
    """The white egrets of the wet fields: one that stands and looks for food, and body and wings of one that flies."""
    white, bill, leg = (244, 246, 240), (222, 176, 62), (44, 46, 42)
    m = Build(151)
    k = ball(1, 2, material="paint", color=white, smooth_angle=100, scale=(.085, .1, .2))
    m.merge(k, (0, .44, 0), (-24, 0, 0))
    tube(m, "paint", [(0, .5, -.15), (0, .62, -.2), (0, .7, -.15), (0, .8, -.13), (0, .88, -.18)], [.045, .026, .02, .018, .022], 7, white, (.1, 1))
    tube(m, "paint", [(0, .885, -.19), (0, .87, -.33)], [.012, .002], 5, bill, (.1, 1))
    for s in (-1, 1):
        tube(m, "paint", [(s * .035, .36, .02), (s * .035, .2, .05), (s * .035, -.12, 0)], np.full(3, .0065), 5, leg, (.1, 1))
    finish("egret", m, cell=.05, floor=False)
    m = Build(152)
    m.merge(ball(1, 2, material="paint", color=white, smooth_angle=100, scale=(.075, .075, .22)), (0, 0, .02))
    tube(m, "paint", [(0, 0, -.14), (0, -.05, -.24), (0, .02, -.3)], [.05, .034, .026], 7, white, (.1, 1))
    tube(m, "paint", [(0, .02, -.3), (0, 0, -.45)], [.012, .002], 5, bill, (.1, 1))
    tube(m, "paint", [(0, -.03, .2), (0, -.03, .52)], np.full(2, .01), 5, leg, (.1, 1))
    finish("egret_body", m, cell=.05, floor=False)
    for side, name in ((1, "egret_right"), (-1, "egret_left")):
        m = Build(153)
        u, v = np.meshgrid(np.linspace(0, 1, 8), np.linspace(0, 1, 4))
        chord = np.interp(u, [0, .35, .7, 1], [.26, .25, .19, .05])
        p = np.stack([side * (u * .66), .05 * np.sin(u * math.pi) + .02 * np.sin(v * math.pi), -.08 + .08 * u ** 2 + v * chord], -1)
        for flip in (False, True):
            m.grid("paint", p, np.stack([u, v], -1), white, flip=flip)
        finish(name, m, cell=.06, floor=False)


def luggage():
    """What a family can carry: a painted tin trunk, a cloth bundle with its corners tied, a rolled mat, an umbrella."""
    m = Build(161)
    m.bar((.74, .3, .42), (0, .15, 0), (0, 4, 0), "paint", (62, 96, 92), .002, .05)
    m.bar((.76, .085, .44), (0, .335, 0), (0, 4, 0), "paint", (70, 108, 102), .002, .05, taper=.97)
    for x in (-.24, .24):
        m.bar((.045, .39, .45), (x, .192, -x * .07), (0, 4, 0), "paint", (120, 96, 60), .001, .05)
    m.bar((.07, .08, .012), (.015, .28, .222), (0, 4, 0), "brass", (255, 240, 200), 0, 0)
    for x in (-.375, .375):
        tube(m, "iron", [(x, .22, -.07), (x * 1.09, .19, -.05), (x * 1.09, .19, .05), (x, .22, .07)], np.full(4, .007), 5, (120, 116, 110), (.1, 1))
    m.merge(pillow(m.rng, .25, .15, .2, np.array([236, 214, 190.]), 0), (-.08, .51, 0), (0, 24, 4))
    for a in range(4):                                               # the four corners of the cloth, knotted
        t = a * TAU / 4 + .5
        tube(m, "sack", [(-.08, .645, 0), (-.08 + .06 * math.cos(t), .7, .06 * math.sin(t)), (-.08 + .15 * math.cos(t), .665 - .02 * (a % 2), .15 * math.sin(t))], [.03, .026, .004], 6, (226, 200, 176), (.2, 1))
    m.round((.26, .1, .36), (-.62, .1, .4), .085, "mat", (240, 226, 200), sides=12, taper=1, bend=0)
    for x in (.06, -.42):
        tube(m, "sack", [(x + .0, .1 + .092 * math.cos(t), .37 + .012 * (x < 0) * 2 + .092 * math.sin(t)) for t in np.linspace(0, TAU, 11)], np.full(11, .006), 4, (190, 170, 130), (.1, 1))
    tube(m, "cloth_line", [(.44, .02, .16), (.41, .4, .2), (.4, .62, .21)], [.012, .036, .014], 8, (52, 50, 54), (.2, 1))
    tube(m, "pole", [(.4, .6, .21), (.395, .72, .215), (.41, .78, .2), (.45, .77, .17)], np.full(4, .011), 6, (190, 150, 110), (.1, 1))
    finish("luggage", m, cell=.06)


def poultry():
    """Hens of the yards and ducks of the pond. The body of a hen turns about its hip, so that scripts/life.lua can let it peck."""
    m = Build(171)
    plain, comb, bill = (236, 226, 210), (214, 52, 40), (224, 180, 96)
    m.merge(ball(1, 2, .03, 3, material="paint", color=plain, smooth_angle=100, scale=(.078, .085, .125)), (0, .045, -.005), (12, 0, 0))
    for i in range(5):                                               # tail feathers
        a = (i - 2) * .2
        tube(m, "paint", [(a * .06, .08, .09), (a * .14, .17, .15), (a * .2, .2 - .02 * abs(i - 2), .2)], [.026, .02, .004], 5, tuple(np.array(plain) * (.62 + .06 * (i % 2))), (.1, 1))
    for s in (-1, 1):
        m.merge(ball(1, 1, material="paint", color=tuple(np.array(plain) * .84), smooth_angle=100, scale=(.02, .052, .095)), (s * .068, .05, .012), (8, 0, 0))
    tube(m, "paint", [(0, .07, -.08), (0, .13, -.125), (0, .185, -.135)], [.056, .036, .025], 8, tuple(np.array(plain) * .94), (.1, 1))
    m.merge(ball(1, 1, material="paint", color=plain, smooth_angle=100, scale=(.024, .025, .03)), (0, .2, -.142))
    tube(m, "paint", [(0, .197, -.165), (0, .19, -.198)], [.01, .002], 5, bill, (.1, 1))
    m.bar((.006, .03, .045), (0, .23, -.145), mat="paint", shade=comb, jitter=.003, vary=0, taper=.6)
    m.bar((.008, .026, .012), (0, .17, -.166), mat="paint", shade=comb, jitter=.001, vary=0)
    for s in (-1, 1):
        m.merge(ball(1, 0, material="ink", color=(30, 24, 20), smooth_angle=90, scale=(.003, .005, .005)), (s * .023, .205, -.15))
    finish("hen", m, cell=.04, floor=False)
    m = Build(172)
    for s in (-1, 1):
        tube(m, "paint", [(s * .035, .15, .01), (s * .036, .08, .02), (s * .036, .008, 0)], [.018, .008, .007], 5, bill, (.1, 1))
        for a in (-.5, 0, .5):
            tube(m, "paint", [(s * .036, .008, 0), (s * .036 + .035 * math.sin(a), .004, -.045 * math.cos(a))], [.006, .002], 4, bill, (.1, 1))
    finish("hen_legs", m, cell=.04, floor=False)
    m = Build(173)
    body, head = (214, 196, 166), (232, 222, 200)
    m.merge(ball(1, 2, .02, 5, material="paint", color=body, smooth_angle=100, scale=(.09, .07, .165)), (0, .035, 0), (-4, 0, 0))
    tube(m, "paint", [(0, .06, .13), (0, .09, .19), (0, .115, .215)], [.045, .022, .004], 6, tuple(np.array(body) * .8), (.1, 1))
    for s in (-1, 1):
        m.merge(ball(1, 1, material="paint", color=tuple(np.array(body) * .8), smooth_angle=100, scale=(.022, .045, .12)), (s * .076, .055, .025), (-6, 0, 0))
    tube(m, "paint", [(0, .05, -.12), (0, .12, -.17), (0, .19, -.165)], [.046, .026, .023], 8, head, (.1, 1))
    m.merge(ball(1, 1, material="paint", color=head, smooth_angle=100, scale=(.027, .027, .036)), (0, .21, -.178))
    m.bar((.03, .01, .06), (0, .2, -.232), (6, 0, 0), "paint", (222, 160, 60), .001, 0)
    for s in (-1, 1):
        m.merge(ball(1, 0, material="ink", color=(26, 22, 20), smooth_angle=90, scale=(.003, .005, .005)), (s * .026, .217, -.186))
    finish("duck", m, cell=.04, floor=False)


def haste():
    """The market was left in a hurry: a basket that fell over, an open umbrella, a stove still warm. And a dog that stayed."""
    m = Build(181)
    k = Mesh()
    k.rng = m.rng
    basket(k, 0, 0, 0, .33, .24, (244, 226, 190))
    m.merge(k, (-.2, .3, -.1), (74, 0, 8))
    for i in range(16):                                              # the aubergines and limes roll away from it
        a, d = m.rng.normal(0, .5), m.rng.uniform(.18, 1.25)
        long = i % 3 > 0
        ball(1, 1, material="paint", smooth_angle=100, color=np.array((98, 50, 110) if long else (166, 190, 66)) * m.rng.uniform(.85, 1.12), mesh=m,
             at=(-.2 + math.sin(a) * d, .036 if long else .03, .02 + math.cos(a) * d), scale=(.095, .036, .036) if long else (.032, .03, .032))
    m.merge(pillow(m.rng, .34, .035, .26, np.array([206, 96, 74.]), 0), (.62, .02, .1), (0, 34, 0))
    finish("spilled", m, cell=.05)
    m = Build(182)
    k, n = Mesh(), 8
    rim = [(.52 * math.cos(a), 0, .52 * math.sin(a)) for a in np.linspace(0, TAU, n + 1)]
    for a, b in zip(rim, rim[1:]):                                   # eight cloths, hollow between their ribs
        u, v = np.meshgrid(np.linspace(0, 1, 5), np.linspace(0, 1, 7))
        flat = np.asarray(a) * (1 - u[..., None]) + np.asarray(b) * u[..., None]
        q = flat * v[..., None]
        q[..., 1] = .21 * (1 - v ** 2.1) - .035 * np.sin(u * math.pi) * v
        for flip in (False, True):
            k.grid("cloth_line", q, np.stack([u * .4, v * .52], -1), np.zeros((*u.shape, 3)) + (62, 60, 66), flip=flip)
        k.merge(_rib(a), (0, 0, 0))
    k.merge(_shaft(), (0, 0, 0))
    m.merge(k, (0, .335, 0), (62, 0, 0))
    finish("umbrella_left", m, cell=.05)
    m = Build(183)
    lathe([(.34, 0), (.33, .14), (.25, .24), (.17, .26), (.14, .2), (.13, .02)], 18, (0, 0, 0), material="plinth", color=(206, 178, 156), mesh=m, caps=False, uv=(2, 1), angle=60)
    pot(m, 0, .235, 0, .2, "dark_clay", "hari")
    for i in range(4):
        m.round((-.03 + .03 * i, .05 + .02 * (i % 2), .22), (-.12 + .1 * i, .035, .72 + .05 * (i % 2)), .02, "wood", (176, 148, 120), sides=5, pieces=3)
    m.bar((.12, .03, .07), (0, .06, .25), mat="lamp", shade=(210, 104, 48), jitter=.01)
    m.bar((.3, .035, .22), (.62, .1, .1), (0, 20, 82), shade=(206, 176, 140), jitter=.004)      # a low stool on its side
    for z in (-.07, .07):
        m.bar((.02, .1, .2), (.68, .1, .1 + z), (0, 20, 82), shade=(190, 160, 126), jitter=.003)
    finish("stove", m, cell=.05)
    m = Build(184)                                                   # asleep, the head on its paws
    coat, dark = np.array([204, 156, 102.]), np.array([120, 86, 62.])
    tube(m, "paint", [(0, .1, .36), (0, .125, .26), (0, .135, .08), (0, .135, -.1), (0, .13, -.2), (0, .115, -.29)], [.03, .1, .112, .118, .092, .05], 14, coat, (.1, 1))
    for q in (-1, 1):
        m.merge(ball(1, 2, material="paint", color=coat * .96, smooth_angle=100, scale=(.05, .088, .125)), (q * .088, .09, .22), (-14, 0, q * 8))
        tube(m, "paint", [(q * .125, .035, .3), (q * .14, .028, .2), (q * .142, .022, .06), (q * .14, .016, .02)], [.026, .024, .022, .012], 7, coat * .92, (.1, 1))
        tube(m, "paint", [(q * .07, .12, -.13), (q * .078, .045, -.16), (q * .075, .028, -.3), (q * .062, .024, -.43), (q * .06, .018, -.47)], [.045, .032, .022, .024, .012], 8, coat * .97, (.1, 1))
        m.merge(ball(1, 1, material="paint", color=dark, smooth_angle=90, scale=(.024, .045, .012)), (q * .052, .135, -.335), (-34, q * 22, q * 38))
    m.merge(ball(1, 2, material="paint", color=coat, smooth_angle=100, scale=(.056, .052, .078)), (0, .096, -.38))
    tube(m, "paint", [(0, .09, -.41), (0, .076, -.48), (0, .068, -.535)], [.04, .029, .02], 9, np.array([coat, coat * .8, dark]), (.1, 1))
    m.merge(ball(1, 1, material="ink", color=(26, 22, 22), smooth_angle=90, scale=(.012, .01, .009)), (0, .078, -.553))
    for q in (-1, 1):
        m.bar((.004, .004, .024), (q * .041, .112, -.43), (0, q * 24, 0), "ink", (30, 24, 22), 0, 0)
    tube(m, "paint", [(0, .1, .35), (.05, .05, .44), (.15, .026, .44), (.23, .024, .34), (.25, .024, .22)], [.026, .024, .024, .02, .008], 7, coat * .9, (.1, 1))
    finish("dog", m, cell=.04)


def _rib(end):
    k = Mesh()
    a = np.asarray(end, float)
    tube(k, "iron", [(0, .208, 0), a * .5 + (0, .155, 0), a * 1.02 + (0, -.004, 0)], np.full(3, .0035), 4, (150, 146, 140), (.1, 1))
    tube(k, "iron", [(0, -.03, 0), a * .5 + (0, .15, 0)], np.full(2, .003), 4, (150, 146, 140), (.1, 1))
    return k


def _shaft():
    k = Mesh()
    tube(k, "pole", [(0, .27, 0), (0, 0, 0), (0, -.44, 0), (.02, -.5, 0), (.07, -.505, 0), (.085, -.45, 0)], np.full(6, .009), 6, (206, 166, 120), (.1, 1))
    return k


def build(only=()):
    jobs = dict(stall=stall, bags=bags, fence=fence, crate=crate, papers=papers, boats=boats, jetty=jetty, nets=nets, track=track, truss=truss, signal=signal,
                cart=cart, line=washing, wreck=wreck, tubewell=tubewell, haystack=haystack, bicycle=bicycle, trellis=trellis, ghat=ghat, small=small, egrets=egrets,
                luggage=luggage, poultry=poultry, haste=haste)
    for name, job in jobs.items():
        if not only or name in only:
            job()


if __name__ == "__main__":
    import sys
    build(sys.argv[1:])
