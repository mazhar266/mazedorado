"""Hair as cards: strips with painted strands that grow from the scalp, follow a direction and lie on the head."""
import numpy as np
from people_human import SCALE, base
from people_mesh import Part, Surface, blur, height_to_normal, normals, save_image, save_normals, spread, triangles, unit

COLUMNS, ALL = 8, 9  # the last column has no strands: dull, for the layer below the strips
# Lowest hair by direction, on the plain mesh in decimetres: 0 degrees is the forehead, 180 the neck.
MAN = [(0, 7.97), (14, 7.98), (27, 8.0), (38, 7.86), (50, 7.55), (60, 7.2), (70, 7.05), (77, 7.12), (83, 7.48), (88, 7.48), (91, 7.2), (95, 6.96), (103, 6.80), (110, 6.72), (120, 6.68), (145, 6.58), (180, 6.52)]
WOMAN = [(0, 7.93), (15, 7.95), (30, 7.9), (42, 7.76), (55, 7.56), (66, 7.44), (76, 7.44), (83, 7.50), (88, 7.46), (91, 7.2), (95, 6.96), (103, 6.80), (110, 6.72), (120, 6.70), (150, 6.6), (180, 6.55)]
OLD = [(0, 8.32), (14, 8.3), (28, 8.22), (38, 7.95), (50, 7.6), (60, 7.25), (70, 7.05), (77, 7.12), (83, 7.48), (88, 7.48), (91, 7.2), (95, 6.96), (103, 6.80), (110, 6.72), (120, 6.68), (145, 6.58), (180, 6.52)]
LINES = dict(man=MAN, woman=WOMAN, old=OLD)


def line(x, y, z, kind):
    """How far (decimetres) a place on the plain head lies above the hairline."""
    a = np.degrees(np.arctan2(np.abs(x), z - .15))
    t = np.array(LINES[kind], float)
    return y - np.interp(a, t[:, 0], t[:, 1])


def paint(path):
    """Strands from the root (top) to the tip (bottom): full locks, looser and single ones next to each other. Hairs stick
    together in bundles, so the picture also has their heights, for the normals, and the shadow between them."""
    rng = np.random.default_rng(12)
    w, h = 1024, 1024
    c = w // COLUMNS
    light, cover, high = (np.zeros((h, w), np.float32) for _ in range(3))
    v = np.arange(h) / h
    for k in range(COLUMNS):
        bundles = [17, 16, 15, 14, 10, 8, 5, 3][k]
        spread_ = [.40, .40, .41, .40, .42, .43, .44, .45][k]
        for i in range(bundles):
            u0 = (((i + rng.uniform(.2, .8)) / bundles) * 2 - 1) * spread_
            end0 = rng.uniform(.70, 1.) * (1 - .22 * abs(u0 / spread_) ** 2)
            lean, swing, turn = rng.normal(0, .035), rng.uniform(2, 6), rng.uniform(0, 6)
            wide = spread_ / bundles * rng.uniform(1.1, 1.7) * (1.15 if k < 4 else .8)
            level, tone = rng.uniform(.35, 1.), rng.uniform(.78, 1.18)
            hairs = int([58, 58, 56, 54, 40, 28, 15, 10][k] * rng.uniform(.8, 1.2))
            for j in range(hairs):
                u = float(np.clip(rng.normal(0, .42), -1, 1)) if j else 0.
                end = end0 * rng.uniform(.80, 1.02)
                close = 1 - .72 * np.clip(v / end0, 0, 1) ** 1.6  # the bundle ends in a point
                x = u0 * (1 - .15 * v) + u * wide * close + lean * v + .014 * np.sin(v * swing + turn) + rng.normal(0, .004) * np.sin(v * 9 + j)
                x = (x + .5) * c
                begin = rng.uniform(0, .15) if k < 6 else 0.  # no straight edge at the roots
                thick = rng.uniform(.9, 1.7) * np.clip((end - v) / .35, 0, 1) ** .7 * (v >= begin)
                shade = tone * rng.uniform(.55, 1.4)
                top = level * (1 - .75 * u * u) + rng.uniform(-.06, .06)
                for d in range(-2, 3):
                    p = np.floor(x + d).astype(int)
                    a = np.clip(thick / 2 + .5 - np.abs(p + .5 - x), 0, 1) * (v < end)
                    ok = (p >= 2) & (p < c - 2) & (a > 0)
                    r, p, a = np.nonzero(ok)[0], p[ok] + k * c, a[ok]
                    a = a * (high[r, p] <= top + .05)  # what lies deeper is covered
                    light[r, p] = light[r, p] * (1 - a) + shade * a
                    high[r, p] = high[r, p] * (1 - a) + top * a
                    cover[r, p] = np.maximum(cover[r, p], a)
        root = np.clip(v / rng.uniform(.06, .12), 0, 1)
        cover[:, k * c:(k + 1) * c] *= root[:, None]
    full = cover > .02
    rgb = spread(np.repeat(np.where(full, light, 0)[..., None], 3, 2), full, 10)
    rgb[rgb.sum(-1) == 0] = .8
    deep = np.clip(1 - 2.2 * np.maximum(blur(high, 7) - high, 0), .15, 1) * np.clip(.35 + .9 * v / .5, .35, 1)[:, None]
    wider = lambda a, value: np.concatenate([a, np.broadcast_to(np.float32(value), (h, c) + a.shape[2:])], 1)
    save_normals(path / "people_hair_normal", height_to_normal(wider(blur(high, 1), 0), 4.), 88)
    # One smooth surface shines like a bald head, so the layer below is dull.
    save_image(path / "people_hair_packed", wider(np.stack([deep, .34 + .22 * (1 - high), 0 * deep], -1), [.75, .74, 0]), 86)
    out = np.clip(rgb * np.array([.51, .44, .37]), 0, 1)  # grey hair; the material makes it black
    save_image(path / "people_hair", wider(np.concatenate([out ** (1 / 2.2), cover[..., None]], -1), [.86, .81, .76, 1]))


def roots(person, kind, count, rng, low=.0, high=9., where=None):
    """Even random places on the hairy part of the head: triangle, shares, and the place on the plain mesh."""
    t = triangles(person.faces[person.is_head & person.keep])
    b = base().v
    q = b[t]
    mid = q.mean(1)
    above = line(mid[:, 0], mid[:, 1], mid[:, 2], kind)
    ok = (above > low - .1) & (above < high + .1)
    t, q = t[ok], person.p[t[ok]]
    area = np.linalg.norm(np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]), axis=1)
    n = count * 14
    k = rng.choice(len(t), n, p=area / area.sum())
    s = rng.dirichlet((1, 1, 1), n)
    plain = (b[t[k]] * s[:, :, None]).sum(1)
    above = line(plain[:, 0], plain[:, 1], plain[:, 2], kind)
    ear = (np.abs(plain[:, 0]) > .72) & (plain[:, 2] > .08) & (plain[:, 2] < .66) & (plain[:, 1] > 6.8) & (plain[:, 1] < 7.6)
    ok = (above > low) & (above < high) & ~ear
    if where is not None: ok &= where(plain)
    k, s, plain = k[ok], s[ok], plain[ok]
    p = (person.p[t[k]] * s[:, :, None]).sum(1)
    # Takes the place that is farthest from all chosen ones, among a few.
    chosen = [0]
    d = np.linalg.norm(p - p[0], axis=1)
    while len(chosen) < min(count, len(p)):
        i = int(np.argmax(d * rng.uniform(.75, 1, len(d))))
        chosen.append(i)
        d = np.minimum(d, np.linalg.norm(p - p[i], axis=1))
    return p[chosen], plain[chosen]


def cards(person, surface, start, flow, length, width, columns, rng, lift=.5, lie=.004, steps=4, droop=0., bend=None, roll=14, dark=.55, tone=.12, clear=1., root=1.):
    """Grows strips. flow(place, way, step) gives the direction; `lie` is the least distance from the head."""
    n = len(start)
    lie = np.broadcast_to(lie, n)
    lift = np.broadcast_to(lift, n)
    _, _, place, normal, _ = surface.find(start)
    p = start - normal * .0015
    P, N, D = [p], [normal], []
    d = None
    for i in range(steps):
        f = flow(p, d, i)
        f = f - normal * (f * normal).sum(1, keepdims=True) * .85
        up = lift * (1 - i / steps) ** 1.6
        d = unit(unit(f) + normal * up[:, None] + np.array([0, -droop, 0]))
        p = p + d * (length / steps)[:, None]
        _, _, place, normal, far = surface.find(p)
        m = far < lie * min(1, (i + 1) / 2)
        p = np.where(m[:, None], place + normal * (lie * min(1, (i + 1) / 2))[:, None], p)
        high = far - (lie * 1.35 + .002 + lift * .008)  # hair falls back onto the head
        p = np.where((high > 0)[:, None], p - normal * (high * .75)[:, None], p)
        P.append(p)
        N.append(normal)
        D.append(d)
    P, N = np.array(P), np.array(N)
    way = unit(np.gradient(P, axis=0))
    side = unit(np.cross(N, way))
    a = np.radians(rng.normal(0, roll, n))[None, :, None]
    side = side * np.cos(a) + unit(np.cross(way, side)) * np.sin(a)
    front = unit(np.cross(way, side))
    w = np.linspace(1, .8, steps + 1)[:, None, None] * width[None, :, None] / 2
    out, uv, nn, col, faces = [], [], [], [], []
    v = np.linspace(0, 1, steps + 1)
    bright = rng.uniform(1 - tone, 1 + tone, n)
    root = np.broadcast_to(root, n)  # 0: the strip begins out of nothing
    clear = np.broadcast_to(clear, n)  # thin hair at the hair line, thinnest at its roots
    for i in range(steps + 1):
        for s in (-1, 1):
            out.append(P[i] + side[i] * w[i] * s)
            nn.append(unit(N[i] * .8 + front[i] * .3 * np.sign((front[i] * N[i]).sum(1, keepdims=True)) + side[i] * s * .42))
            uv.append(np.stack([(columns + .5 + s * .47) / ALL, np.full(n, v[i])], 1))
            c = (dark + (1 - dark) * min(1, v[i] * 1.7)) * bright
            col.append(np.stack([c, c, c, clear * (1 - (1 - clear) * .7 * (1 - v[i])) * (root if i == 0 else .45 + .55 * root if i == 1 else 1)], 1))
    q = lambda x: np.array(x).transpose(1, 0, 2).reshape(n * 2 * (steps + 1), -1)
    out, uv, nn, col = q(out), q(uv), q(nn), q(col)
    for i in range(steps):
        a = 2 * i
        faces.append(np.array([a, a + 2, a + 3, a + 1]))
    f = (np.array(faces)[None] + np.arange(n)[:, None, None] * 2 * (steps + 1)).reshape(-1, 4)
    t = out[f]
    g = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    if (g * nn[f[:, 0]]).sum(1).mean() < 0: f = f[:, ::-1]
    return out, f, uv, nn, np.clip(col, 0, 1)


def shell(person, kind, thick=.0025, top=.0045):
    """A closed layer just above the skin, so that no light shines through between the strips."""
    b = base().v
    f = person.faces[person.is_head & person.keep]
    above = line(b[:, 0], b[:, 1], b[:, 2], kind)
    ear = (np.abs(b[:, 0]) > .74) & (b[:, 2] > .1) & (b[:, 2] < .66) & (b[:, 1] < 7.62)
    f = f[((above > np.where(b[:, 2] > .55, .17, .05)) & ~ear)[f].all(1)]
    used, at = np.unique(f, return_inverse=True)
    high = np.clip((b[used, 1] - 7.6) / .5, 0, 1)
    p = person.p[used] + person.normal[used] * (thick + (top - thick) * high)[:, None]
    uv = np.stack([(COLUMNS + .5 + .12 * np.clip(b[used, 0], -1, 1)) / ALL, .15 + .4 * np.clip((8.4 - b[used, 1]) / 2, 0, 1)], 1)
    c = np.full((len(used), 4), .62)
    c[:, 3] = np.clip((above[used] - .05) / (.16 if kind == "woman" else .28), .0, 1)
    if kind == "woman": c[:, 3] *= np.where(b[used, 2] > -.35, np.clip((np.abs(b[used, 0]) - .02) / .10, 0, 1), 1)  # the parting
    return p, at.reshape(f.shape), uv, person.normal[used], c


def part(person, material, pieces, joint="head"):
    k, P, F, U, N, C = 0, [], [], [], [], []
    for p, f, u, n, c in pieces:
        P, U, N, C, F, k = P + [p], U + [u], N + [n], C + [c], F + [f + k], k + len(p)
    P, U, N, C, F = (np.concatenate(a) for a in (P, U, N, C, F))
    w = np.zeros((len(P), len(person.skeleton.names)), np.float32)
    w[:, person.skeleton.index[joint]] = 1
    q = Part(material, P, F, U, F, w, N, np.clip(C / [1.3, 1.3, 1.3, 1], 0, 1))
    return q


def head_surface(person):
    """The head without its ears, which would push hair away."""
    b = base().v
    ear = (np.abs(b[:, 0]) > .60) & (b[:, 2] > -.02) & (b[:, 2] < .72) & (b[:, 1] > 6.8) & (b[:, 1] < 7.62)
    f = person.faces[person.is_head & person.keep]
    return Surface(person.p, triangles(f[~ear[f].any(1)]))


def short(person, material="people_hair", kind="man", seed=4, top=.066, sides=.034, part_at=.36, back=.35, volume=1., count=800, below=None, strands=9):
    """Short hair of a man, combed to one side from a parting."""
    rng = np.random.default_rng(seed)
    surface = head_surface(person)
    pieces = [shell(person, kind)] if below is None else []
    crown = np.array([.12, 8.25, -.62]) * SCALE + person.head_shift

    def grow(p, plain, longer, wide, columns, lie, lift):
        high = np.clip((plain[:, 1] - 7.62) / .5, 0, 1)
        high = high * high * (3 - 2 * high)
        front = np.clip((plain[:, 2] - .2) / .9, 0, 1)
        length = (sides + (top - sides) * high) * rng.uniform(.85, 1.15, len(p)) * longer
        above = line(plain[:, 0], plain[:, 1], plain[:, 2], kind)
        length = length * np.where(front > .3, 1, np.clip(.30 + above / .45, .30, 1))  # shorter towards the neck and the ears
        x = plain[:, 0] - part_at
        away = np.where(x > 0, 1., -1.) * np.clip(np.abs(x) / .12, .35, 1)
        jitter = rng.normal(0, .11, (len(p), 3))

        def flow(q, d, i):
            # +x of the plain mesh is -x here: hair goes away from the parting, a little back, and down at the sides.
            comb = np.stack([-away, -.35 + .75 * front * (i < 2) - .5 * front * (i > 2), back + .55 * front], 1)
            whorl = unit(q - crown) + np.array([0, -.5, 0])
            down = np.stack([0 * away, -np.ones(len(p)), .40 * np.ones(len(p))], 1)
            return comb * high[:, None] + down * (1 - high)[:, None] + whorl * (.3 - .3 * front)[:, None] + jitter
        pieces.append(cards(person, surface, p, flow, length, (.005 + .145 * length) * rng.uniform(.8, 1.15, len(p)) * wide, columns(len(p)), rng,
                            lift=(lift + .30 * front * high) * volume, lie=lie(high), droop=.0, roll=9, clear=np.clip(.38 + .62 * (above + .10) / .34, .38, 1)))
    if below:  # only what a cap leaves free
        p, plain = roots(person, kind, count // 2, rng, .0, where=lambda q: q[:, 1] < below + .28 * (q[:, 2] > 0) * 0)
        grow(p, plain, .9, 1.1, lambda n: rng.integers(0, 5, n), lambda h: .0012 + 0 * h, .10)
        return part(person, material, pieces)
    p, plain = roots(person, kind, count, rng, .0)
    grow(p, plain, 1., 1.1, lambda n: rng.integers(0, 4, n), lambda h: (.0012 + .0026 * h) * volume, .12)
    p, plain = roots(person, kind, int(count * .6), rng, .02, where=lambda q: q[:, 1] > 7.35)
    grow(p, plain, 1.05, .95, lambda n: rng.integers(1, 6, n), lambda h: (.0025 + .0062 * h) * volume, .26)
    p, plain = roots(person, kind, count // 3, rng, -.07, .10)
    grow(p, plain, .75, .55, lambda n: rng.integers(4, 7, n), lambda h: .0012 + .003 * h, .12)
    p, plain = roots(person, kind, count // 3, rng, -.12, .06, where=lambda q: q[:, 2] > .1)  # short fine hairs along the hair line
    grow(p, plain, .45, .40, lambda n: rng.integers(5, 8, n), lambda h: .0008 + .0015 * h, .12)
    if strands:  # a few wet ones fall over the forehead
        p, plain = roots(person, kind, strands, rng, .0, .30, where=lambda q: (q[:, 2] > .75) & (np.abs(q[:, 0]) < .55))
        jitter = rng.normal(0, .25, (len(p), 3))
        lean = np.where(plain[:, 0] > part_at, .4, -.35)[:, None] * np.array([-1., 0, 0])
        pieces.append(cards(person, surface, p, lambda q, d, i: np.array([0, -1., -.25]) + lean + jitter * (i > 0), rng.uniform(.035, .062, len(p)), rng.uniform(.006, .011, len(p)),
                            rng.integers(5, 8, len(p)), rng, lift=.38, lie=.0025, steps=6, roll=10, dark=.8))
    return part(person, material, pieces)


KNOT = dict(knot=(0., 7.02, -1.02), size=.043)


class Mass:
    """The room that the hair takes, for cloth that lies on it."""

    def __init__(self, person, thick=.017, knot=KNOT["knot"], size=KNOT["size"]):
        f = triangles(person.faces[person.is_head & person.keep])
        n = normals(person.p, f)
        grow = thick * np.clip((base().v[:, 1] - 7.0) / .5, 0, 1) + .004
        e = np.array(knot) * SCALE + person.head_shift
        a, b = np.meshgrid(np.linspace(0, 2 * np.pi, 20, endpoint=False), np.linspace(.15, np.pi - .15, 10))
        ball = e + (size * 1.05) * np.stack([np.cos(a) * np.sin(b), np.cos(b), np.sin(a) * np.sin(b)], -1).reshape(-1, 3)
        i = np.arange(20)
        g = np.concatenate([np.stack([k * 20 + i, k * 20 + (i + 1) % 20, k * 20 + 20 + (i + 1) % 20, k * 20 + 20 + i], 1) for k in range(9)])
        if (np.cross(ball[g[0, 1]] - ball[g[0, 0]], ball[g[0, 2]] - ball[g[0, 0]]) @ (ball[g[0, 0]] - e)) < 0: g = g[:, ::-1]
        self.p = np.concatenate([person.p + n * grow[:, None], ball])
        self.faces = np.concatenate([f[:, [0, 1, 2, 2]], g + len(person.p)])


def long(person, material="people_hair", kind="woman", seed=4, knot=KNOT["knot"], size=KNOT["size"], count=400, loose=1.):
    """Long hair of a woman: parted in the middle, combed back into a knot above the neck."""
    rng = np.random.default_rng(seed)
    surface = head_surface(person)
    e = np.array(knot) * SCALE + person.head_shift
    _, _, place, n, _ = surface.find(e[None])
    e = place[0] + n[0] * size * .62
    pieces = [shell(person, kind, .002, .003)]

    def grow(p, plain, columns, lie, wide, thin, lift=.03):
        away = np.linalg.norm(p - e, axis=1)
        length = away * rng.uniform(1.02, 1.12, len(p))
        side = np.sign(plain[:, 0]) * np.exp(-np.abs(plain[:, 0]) / .25)
        wave = rng.normal(0, .05, (len(p), 3)) * loose

        def flow(q, d, i):
            f = unit(e - q)
            f[:, 0] += -side * (.55 if i < 1 else .3 if i < 3 else 0)  # from the parting to the side first
            f[:, 1] += -.25 * (np.abs(plain[:, 0]) > .3) * (i < 4)  # low over the ears
            return f + wave
        above = line(plain[:, 0], plain[:, 1], plain[:, 2], kind)
        pieces.append(cards(person, surface, p, flow, length, wide * rng.uniform(.8, 1.2, len(p)), columns(len(p)), rng, lift=lift, lie=lie, steps=8, roll=5, dark=.6, tone=.14,
                            clear=np.clip(.5 + .5 * (above + .10) / .30, .5, 1), root=np.clip(above / .22, 0, 1)))
    p, plain = roots(person, kind, count, rng, .0)
    grow(p, plain, lambda n: rng.integers(0, 4, n), .0028, .020, 1)
    p, plain = roots(person, kind, count // 2, rng, .0, where=lambda q: q[:, 2] > -.5)
    grow(p, plain, lambda n: rng.integers(3, 7, n), .0045, .015, 1, .05)
    p, plain = roots(person, kind, count // 5, rng, -.06, .12)
    grow(p, plain, lambda n: rng.integers(4, 8, n), .0022, .011, 1, .08)
    p, plain = roots(person, kind, count // 6, rng, .0, where=lambda q: (np.abs(q[:, 0]) < .16) & (q[:, 2] > -.4))
    grow(p, plain, lambda n: rng.integers(1, 6, n), .002, .012, 1, .05)
    # Fine hair along the hair line, in front above all.
    p, plain = roots(person, kind, count // 2, rng, -.03, .16, where=lambda q: q[:, 2] > .1)
    grow(p, plain, lambda n: rng.integers(3, 8, n), .0024, .010, 1, .04)
    # The knot: a ball, with strips wound around it.
    a, b = np.meshgrid(np.linspace(0, 2 * np.pi, 21), np.linspace(.12, np.pi - .12, 11))
    out = unit(n[0] * [1, .6, 1])
    x = unit(np.cross([0, 1, 0], out))
    y = np.cross(out, x)
    ball = lambda a, b, r: e + r * (np.cos(a) * np.sin(b))[..., None] * x * 1.08 + r * (np.sin(a) * np.sin(b))[..., None] * y + r * .78 * np.cos(b)[..., None] * out
    q = ball(a, b, size * .985).reshape(-1, 3)
    from people_cloth import grid_faces
    f = grid_faces(11, 21)
    nn = unit(q - e)
    uv = np.stack([(COLUMNS + .5 + .25 * np.sin(a.ravel())) / ALL, .15 + .5 * b.ravel() / np.pi], 1)
    if (np.cross(q[f[:, 1]] - q[f[:, 0]], q[f[:, 2]] - q[f[:, 0]]) * nn[f[:, 0]]).sum() < 0: f = f[:, ::-1]
    pieces.append((q, f, uv, nn, np.tile([.6, .6, .6, 1.], (len(q), 1))))
    m = 90
    start, tilt, reach = rng.uniform(0, 2 * np.pi, m), rng.uniform(.35, 1.75, m), rng.uniform(.9, 1.7, m)
    steps = 6
    P, U, N, C = [], [], [], []
    col = rng.integers(0, 4, m)
    high = rng.uniform(.012, .034, m)
    for i in range(steps + 1):
        for s in (-1, 1):
            aa = start + reach * i / steps
            bb = tilt + .25 * np.sin(aa * 1.) + s * .23
            r = (size * (.985 + high * np.sin(np.pi * i / steps)))[:, None]
            P.append(ball(aa, bb, r))
            N.append(unit(P[-1] - e))
            U.append(np.stack([(col + .5 + s * .46) / ALL, np.full(m, .06 + .7 * i / steps)], 1))
            c = rng.uniform(.90, 1.08, m) if i == 0 and s < 0 else c
            C.append(np.stack([c, c, c, 0 * c + 1], 1))
    q = lambda v: np.array(v).transpose(1, 0, 2).reshape(m * 2 * (steps + 1), -1)
    P, U, N, C = q(P), q(U), q(N), q(C)
    f = np.array([[2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1] for i in range(steps)])
    f = (f[None] + np.arange(m)[:, None, None] * 2 * (steps + 1)).reshape(-1, 4)
    if (np.cross(P[f[:, 1]] - P[f[:, 0]], P[f[:, 2]] - P[f[:, 0]]) * N[f[:, 0]]).sum() < 0: f = f[:, ::-1]
    pieces.append((P, f, U, N, C))
    return part(person, material, pieces)


def whiskers(person, material="people_hair", seed=9, lip=.011, chin=0., count=150):
    """Moustache, and a full beard when `chin` (length in metres) is more than 0."""
    rng = np.random.default_rng(seed)
    surface = head_surface(person)
    pieces = []
    t = triangles(person.faces[person.is_head & person.keep])
    b = base().v

    def grow(where, n, flow, length, wide, columns, lift, lie, steps):
        mid = b[t].mean(1)
        f = t[where(mid)]
        q = person.p[f]
        area = np.linalg.norm(np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]), axis=1)
        k = rng.choice(len(f), n, p=area / area.sum())
        s = rng.dirichlet((1, 1, 1), n)
        p, plain = (q[k] * s[:, :, None]).sum(1), (b[f[k]] * s[:, :, None]).sum(1)
        jitter = rng.normal(0, .16, (n, 3))
        pieces.append(cards(person, surface, p, lambda x, d, i: flow(plain, x) + jitter, length(plain) * rng.uniform(.75, 1.15, n), wide * rng.uniform(.8, 1.2, n),
                            columns(n), rng, lift=lift, lie=lie, steps=steps, roll=14, dark=.6, clear=rng.uniform(.45, .9, n)))
    grow(lambda m: (np.abs(m[:, 0]) < .30) & (m[:, 1] > 6.725 + .12 * np.abs(m[:, 0]) * 0) & (m[:, 1] < 6.835 - .16 * np.abs(m[:, 0])) & (m[:, 2] > 1.25), count,
         lambda q, x: np.stack([-np.sign(q[:, 0]) * (.25 + .8 * np.abs(q[:, 0]) / .3), -np.ones(len(q)), 0 * q[:, 0] - .1], 1), lambda q: np.full(len(q), lip), .0062, lambda n: rng.integers(4, 7, n), .22, .0010, 3)
    if chin:
        def zone(m):
            side = .62 * np.maximum(np.abs(m[:, 0]) - .28, 0)
            low = (m[:, 1] < 6.50 + side) & (m[:, 1] > 5.98) & (m[:, 2] > .35)
            burn = (np.abs(m[:, 0]) > .6) & (m[:, 1] < 7.2) & (m[:, 1] > 6.4) & (m[:, 2] > .38) & (m[:, 2] < .80)
            return low | burn
        def flow(q, x):
            return np.stack([-np.sign(q[:, 0]) * .15 + q[:, 0] * .25, -np.ones(len(q)), -.35 * (q[:, 2] > 1) - .1], 1)
        long_ = lambda q: chin * (.35 + .65 * np.exp(-(q[:, 0] / .38) ** 2) * np.clip((q[:, 2] - .4) / .7, 0, 1))
        grow(zone, count * 4, flow, long_, .013, lambda n: rng.integers(0, 6, n), .22, .0018, 4)
        grow(zone, count * 2, flow, lambda q: long_(q) * 1.1, .010, lambda n: rng.integers(3, 7, n), .45, .004, 4)
    return part(person, material, pieces)
