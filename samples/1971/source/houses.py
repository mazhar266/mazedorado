"""The buildings of Shalukdia, made the way they are built: posts and rafters, walls with thickness, woven mats, thatch in
layers, sheets of iron that do not lie quite straight. UVs are metres. Shadow in rooms and under eaves is baked at the end.

Floors are FLOOR metres above the ground of the yard, with a step in front. build.py makes the same forms for physics.
"""
import math

import numpy as np

from geometry import Mesh, ball, bake, lathe, rot, save, split
from plants import tube, unit

FLOOR = .3
TAU = math.tau


class Build(Mesh):
    """A mesh with tools for carpenters. `rng` gives every part its own piece of the picture and a little crookedness."""

    def __init__(self, seed=1):
        super().__init__()
        self.rng = np.random.default_rng(seed)

    def bar(self, size, at, turn=(0, 0, 0), mat="wood", shade=(255, 255, 255), jitter=.004, vary=.1, taper=1.):
        """A box whose grain runs along its longest side."""
        w, h, d = size
        x, y, z = w / 2, h / 2, d / 2
        t = taper
        v = np.array([(-x, -y, z), (x, -y, z), (x, -y, -z), (-x, -y, -z), (-x * t, y, z * t), (x * t, y, z * t), (x * t, y, -z * t), (-x * t, y, -z * t)], float)
        v += self.rng.uniform(-jitter, jitter, v.shape)
        v = v @ rot(*turn).T + np.asarray(at, float)
        off = self.rng.uniform(0, 4, 2)
        tone = np.clip(np.asarray(shade, float) * self.rng.uniform(1 - vary, 1 + vary * .3), 0, 255)
        long = int(np.argmax(size))
        for f, (a, b) in zip(((0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7), (3, 2, 1, 0)), ((0, 1), (2, 1), (0, 1), (2, 1), (0, 2), (0, 2))):
            p = v[list(f)]
            uv = np.array([(0, 0), (size[a], 0), (size[a], size[b]), (0, size[b])], float)
            if a == long:
                uv = uv[:, ::-1]
            uv = uv + off
            self.add(mat, p[[0, 1, 2, 0, 2, 3]], None, uv[[0, 1, 2, 0, 2, 3]], tone)
            off = off + .37
        return self

    def round(self, a, b, r=.045, mat="pole", shade=(255, 255, 255), taper=.85, sides=7, bend=.012, pieces=4, vary=.16):
        """A pole of bamboo or wood, never quite straight."""
        a, b = np.asarray(a, float), np.asarray(b, float)
        t = np.linspace(0, 1, pieces)
        length = np.linalg.norm(b - a)
        side = unit(np.cross(b - a, self.rng.normal(size=3)))
        p = a + (b - a) * t[:, None] + side * (np.sin(t * math.pi) * bend * length * self.rng.uniform(-1, 1))[:, None]
        tone = np.clip(np.asarray(shade, float) * self.rng.uniform(1 - vary, 1), 0, 255)
        k = Mesh()
        tube(k, mat, p, r * (1 + (taper - 1) * t), sides, tone, (1, 1), None, .02, int(self.rng.integers(1 << 30)))
        for part in k.parts.values():
            part[2][0] = part[2][0] * (1 if mat == "pole" else r * TAU, 1) + (0, self.rng.uniform(0, 3))
        self.merge(k)
        for end, way in ((a, a - b), (b, b - a)):                    # closed ends
            n = unit(way)
            s = unit(np.cross(n, (0, 1, 0) if abs(n[1]) < .9 else (1, 0, 0)))
            o = np.cross(n, s)
            q = [end + (s * math.cos(i / sides * TAU) + o * math.sin(i / sides * TAU)) * r * (1 if way @ (a - b) > 0 else taper) for i in range(sides)]
            for i in range(sides):
                self.add(mat, [end, q[i], q[(i + 1) % sides]] if np.cross(q[i] - end, q[(i + 1) % sides] - end) @ n > 0 else [end, q[(i + 1) % sides], q[i]], None,
                         np.full((3, 2), .3), tone * .8)
        return self

    def lash(self, at, r=.055, along=(0, 1, 0), turns=3):
        """Rope around a joint."""
        along = unit(along)
        s = unit(np.cross(along, (1, 0, .3)))
        for k in range(turns):
            c = np.asarray(at, float) + along * (k - turns / 2) * .016
            tilt = unit(along + s * self.rng.uniform(-.3, .3))
            q = unit(np.cross(tilt, (1, .2, .3)))
            o = np.cross(tilt, q)
            ring = [c + (q * math.cos(a) + o * math.sin(a)) * r for a in np.linspace(0, TAU, 9)]
            tube(self, "sack", ring, np.full(9, .008), 4, (196, 170, 120), (.05, 1))

    def wall(self, mat, a, b, y0, y1, thick, holes=(), shade=(255, 255, 255), lean=0., reveal=None):
        """From a to b (x, z), seen from its left side when walking. holes: (from, to, bottom, top) along the wall."""
        a, b = np.asarray(a, float), np.asarray(b, float)
        length = np.linalg.norm(b - a)
        along = (b - a) / length
        out = np.array([-along[1], along[0]])                       # to the right hand, outside for walls built from left to right
        xs = sorted({0, length, *(v for h in holes for v in h[:2])})
        ys = sorted({y0, y1, *(v for h in holes for v in h[2:])})
        off = self.rng.uniform(0, 3, 2)
        point = lambda s, y, k: np.array([a[0] + along[0] * s + out[0] * (k * thick / 2 - lean * (y - y0)), y, a[1] + along[1] * s + out[1] * (k * thick / 2 - lean * (y - y0))])

        def quad(p, uv, tone=1.):
            self.add(mat, np.array(p)[[0, 1, 2, 0, 2, 3]], None, (np.array(uv) + off)[[0, 1, 2, 0, 2, 3]], np.asarray(shade, float) * tone)
        for s0, s1 in zip(xs, xs[1:]):
            for h0, h1 in zip(ys, ys[1:]):
                if any(u0 <= s0 + 1e-6 and s1 <= u1 + 1e-6 and v0 <= h0 + 1e-6 and h1 <= v1 + 1e-6 for u0, u1, v0, v1 in holes):
                    continue
                uv = [(s0, -h0), (s1, -h0), (s1, -h1), (s0, -h1)]
                quad([point(s0, h0, -1), point(s0, h1, -1), point(s1, h1, -1), point(s1, h0, -1)], [uv[0], uv[3], uv[2], uv[1]])
                quad([point(s0, h0, 1), point(s1, h0, 1), point(s1, h1, 1), point(s0, h1, 1)], uv)
        quad([point(0, y1, -1), point(0, y1, 1), point(length, y1, 1), point(length, y1, -1)], [(0, 0), (0, thick), (length, thick), (length, 0)])
        for s, turn in ((0, 1), (length, -1)):
            p = [point(s, y0, -1), point(s, y0, 1), point(s, y1, 1), point(s, y1, -1)]
            quad(p if turn > 0 else p[::-1], [(0, -y0), (thick, -y0), (thick, -y1), (0, -y1)] if turn > 0 else [(0, -y1), (thick, -y1), (thick, -y0), (0, -y0)])
        for s0, s1, h0, h1 in holes:
            quad([point(s0, h0, -1), point(s0, h1, -1), point(s0, h1, 1), point(s0, h0, 1)][::-1], [(0, -h0), (0, -h1), (thick, -h1), (thick, -h0)][::-1], .9)
            quad([point(s1, h0, -1), point(s1, h1, -1), point(s1, h1, 1), point(s1, h0, 1)], [(0, -h0), (0, -h1), (thick, -h1), (thick, -h0)], .9)
            quad([point(s0, h1, -1), point(s1, h1, -1), point(s1, h1, 1), point(s0, h1, 1)][::-1], [(s0, 0), (s1, 0), (s1, thick), (s0, thick)][::-1], .8)
            if h0 > y0:
                quad([point(s0, h0, -1), point(s1, h0, -1), point(s1, h0, 1), point(s0, h0, 1)], [(s0, 0), (s1, 0), (s1, thick), (s0, thick)])
        return self

    def rough(self, mats, amount, size=.45, lift=0.):
        """Hands made these surfaces: soft bumps that fit together at every edge."""
        from land import noise
        for name in mats:
            if name in self.parts:
                k = Mesh()
                k.parts[name] = self.parts[name]
                split(k, size)
                p = np.concatenate(self.parts[name][0])
                for axis in range(3):
                    n = noise(p[:, 0] + p[:, 1] * 1.7 + axis * 17, p[:, 2] - p[:, 1] * 1.3 + axis * 5, .9, 60 + axis, 2) - .5
                    p[:, axis] += n * amount * (2 if axis != 1 else .8)
                self.parts[name][0][:] = [p]
                t = p.reshape(-1, 3, 3)
                face = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
                self.parts[name][1][:] = [smooth_faces(p, face)]
        return self

    def plinth(self, x0, x1, z0, z1, y=FLOOR, slope=.12, mat="plinth", steps=(), floor="floor"):
        """Rammed earth, wider below, with a worn edge."""
        m = Mesh()
        rim = .05
        outer = lambda k: [(x0 - k, z0 - k), (x1 + k, z0 - k), (x1 + k, z1 + k), (x0 - k, z1 + k)]
        rings = [(slope + .06, -.25), (slope, .02), (slope * .35, y * .72), (0, y - rim * .4), (-rim, y)]
        for (k0, h0), (k1, h1) in zip(rings, rings[1:]):
            low, high = outer(k0), outer(k1)
            for i in range(4):
                p, q, r, s = low[i], low[(i + 1) % 4], high[(i + 1) % 4], high[i]
                n = max(2, round(math.dist(p, q) / .5))
                t = np.linspace(0, 1, n + 1)
                a = np.stack([p[0] + (q[0] - p[0]) * t, np.full(n + 1, h0), p[1] + (q[1] - p[1]) * t], 1)
                b = np.stack([s[0] + (r[0] - s[0]) * t, np.full(n + 1, h1), s[1] + (r[1] - s[1]) * t], 1)
                along = t * math.dist(p, q)
                m.grid(mat, np.stack([a, b]), np.stack([np.stack([along, np.full(n + 1, -h0)], 1), np.stack([along, np.full(n + 1, -h1)], 1)]), (235, 230, 224), flip=True)
        nx, nz = max(2, round((x1 - x0) / .6)), max(2, round((z1 - z0) / .6))
        gx, gz = np.meshgrid(np.linspace(x0 + rim, x1 - rim, nx), np.linspace(z0 + rim, z1 - rim, nz))
        m.grid(floor, np.stack([gx, np.full(gx.shape, y), gz], -1), np.stack([gx, gz], -1), (245, 240, 234), flip=True)
        self.merge(m)
        for x, z, w, d, h in steps:
            self.merge(ball(1, 0), scale=0) if False else None
            self.bar((w, h + .2, d), (x, h / 2 - .1, z), mat=mat, shade=(225, 220, 212), jitter=.02, taper=.94)
        return self


def smooth_faces(p, face, angle=58.):
    """Normals that are round where faces meet flatly."""
    _, index = np.unique(np.round(p, 3), axis=0, return_inverse=True)
    index = index.reshape(-1)
    big = np.repeat(face, 3, 0)
    total = np.zeros((index.max() + 1, 3))
    np.add.at(total, index, big)
    mean, own = unit(total[index]), unit(big)
    near = (mean * own).sum(1, keepdims=True) > math.cos(math.radians(angle))
    return np.where(near, mean, own)


def slopes(a, b, ridge):
    """The four planes of a hipped roof over a rectangle with half sizes a and b; ridge: half its length. Each gives points
    for u from -1 to 1 along the eave and v from 0 at the ridge to 1 at the eave: x, z, and the half length there."""
    def long(side):
        return lambda u, v: ((ridge + (a - ridge) * v) * u * side, b * v * side, ridge + (a - ridge) * v)

    def short(side):
        return lambda u, v: ((ridge + (a - ridge) * v) * side, -b * v * u * side, b * v)
    return [(long(1), 1.), (long(-1), 1.), (short(1), 0.), (short(-1), 0.)]


def thatch(m, a, b, ridge, y0, rise, thick=.24, sag=.16, layers=5, seed=3, shade=(255, 255, 255), fringe=1.):
    """Straw in layers over a hipped roof with a bent ridge, as in Bengal, loose ends along every edge. y0 is the height of
    the lower side at the eave."""
    rng = np.random.default_rng(seed)
    from land import noise

    def height(x, z, v):
        bow = sag * (1 - (x / a) ** 2) - sag * .45 * (abs(z) / b) ** 2 * 0
        return y0 + rise * (1 - v) ** .92 + bow * (1 - v * .55) - .05 * np.sin(v * math.pi)
    for plane, wide in slopes(a, b, ridge):
        length = math.hypot(b if wide else a - ridge, rise)
        for k in range(layers):
            v0, v1 = max(0, k / layers - .04), (k + 1) / layers + (.02 if k + 1 < layers else 0)
            nu, nv = max(6, round((a if wide else b) * 2 / .28)), 4
            u, v = np.meshgrid(np.linspace(-1, 1, nu + 1), np.linspace(v0, v1, nv))
            x, z, half = plane(u, v)
            lump = (noise(x * 1.0 + 31 * k, z + 7 * k, .55, 70 + k, 2) - .5) * .07 + (noise(x, z, 2.2, 90) - .5) * .09
            step = (v - v0) / (v1 - v0)
            ragged = np.where(step > .99, rng.uniform(-.012, .02, u.shape), 0) / max(length, .1) * 2
            x, z, half = plane(u, v + ragged)
            y = height(x, z, v) + thick * (.72 + .28 * step) + lump
            uv = np.stack([u * half + 3.1 * k, v * length], -1)
            tone = np.clip(np.asarray(shade, float) * (.78 + .24 * step[..., None]) * (.86 + .3 * noise(x + 9 * k, z, 1.3, 95, 2)[..., None]), 0, 255)
            m.grid("thatch", np.stack([x, y, z], -1), uv, tone, flip=True)
            low = np.stack([x[-1], y[-1], z[-1]], -1)               # the cut face of this layer
            deep = thick if k + 1 == layers else .055
            under = low - (0, deep, 0)
            if k + 1 == layers:
                x2, z2, _ = plane(u[-1], np.full(nu + 1, v1 - .035))
                under = np.stack([x2, low[:, 1] - deep, z2], -1)
            m.grid("thatch", np.stack([low, under]), np.stack([np.stack([u[-1] * half[-1], np.zeros(nu + 1)], -1), np.stack([u[-1] * half[-1], np.full(nu + 1, deep)], -1)]), tone[-1:].repeat(2, 0) * np.array([1, .62])[:, None, None], flip=True)
            count = int((a if wide else b) * 2 * (30 if k + 1 == layers else 9) * fringe)
            for _ in range(count):                                  # loose straws
                s = rng.uniform(-.985, .985)
                i = (s + 1) / 2 * nu
                j = min(int(i), nu - 1)
                p = low[j] + (low[j + 1] - low[j]) * (i - j) - (0, rng.uniform(0, deep * .9), 0)
                out = unit((plane(s, 1.)[0] - plane(s, .9)[0], 0, plane(s, 1.)[1] - plane(s, .9)[1]))
                way = unit(out * rng.uniform(.5, 1.1) + (0, -rng.uniform(.35, 1.2), 0) + rng.normal(0, .22, 3))
                side = unit(np.cross(way, out + rng.normal(0, .4, 3))) * rng.uniform(.004, .009)
                long = rng.uniform(.06, .2) * (1 if k + 1 == layers else .6)
                p = p - way * .04
                c = np.clip(np.array([214, 190, 140]) * rng.uniform(.55, 1.05), 0, 255)
                tip = p + way * long
                w = rng.uniform(0, 2)
                m.add("straw", [p - side, p + side, tip], None, [(w, 0), (w + .02, 0), (w + .01, long)], c)
                m.add("straw", [p + side, p - side, tip], None, [(w, 0), (w + .02, 0), (w + .01, long)], c * .8)
        # The lower side, seen from the veranda: battens and straw
        nu = max(4, round((a if wide else b) * 2 / .5))
        u, v = np.meshgrid(np.linspace(-1, 1, nu + 1), np.linspace(0, .965, 6))
        x, z, half = plane(u, v)
        m.grid("thatch", np.stack([x, height(x, z, v), z], -1), np.stack([u * half, v * length], -1), np.asarray(shade, float) * .8)
    # The ridge: a thick roll, held by crossed sticks
    t = np.linspace(-1, 1, 14)
    top = np.stack([t * (ridge + .16), height(t * ridge, 0, 0) + thick * .86 + .03, 0 * t], -1)
    tube(m, "thatch", top, .17 * (1 - .25 * t ** 8), 9, np.asarray(shade, float) * .95, (.9, 1), None, .12, seed)
    for i in range(max(2, round(ridge * 2 / .8)) + 1):
        x = -ridge + i * 2 * ridge / max(2, round(ridge * 2 / .8))
        y = float(height(x, 0, 0)) + thick + .06
        for s in (-1, 1):
            m.round((x + .06 * s, y + .22, -.2 * s), (x - .04 * s, y - .3, .52 * s), .017, sides=5, pieces=2)
    return height


def frame(m, a, b, ridge, height, y_wall, inside_a, inside_b, spacing=.75, r=.036):
    """Rafters, battens and the beams on which they lie."""
    for plane, wide in slopes(a, b, ridge):
        n = max(2, round((a if wide else b) * 2 * .8 / spacing))
        for i in range(n + 1):
            u = (-1 + 2 * i / n) * .9
            p = [plane(u, v) for v in (.02, .5, .985)]
            q = [(x, float(height(x, z, v)) - r * 1.1, z) for (x, z, _), v in zip(p, (.02, .5, .985))]
            m.round(q[0], q[2], r, sides=6, bend=.004)
        for v in (.3, .56, .8, .95):
            p = [plane(u, v) for u in (-.95, .95)]
            q = [(x, float(height(x, z, v)) - .012, z) for x, z, _ in p]
            m.round(q[0], q[1], .016, sides=5, pieces=3, bend=.003)
    for z in (-inside_b, inside_b):
        m.round((-a * .97, y_wall, z), (a * .97, y_wall, z), .055, bend=.003)
    for x in np.linspace(-inside_a, inside_a, 4):
        m.round((x, y_wall + .06, -b * .8), (x, y_wall + .06, b * .8), .05, bend=.003)


def sheets(m, x0, x1, eave, ridge, seed=5, rust=.2, wave=.0775, cols=10, sunk=.0, tint=(255, 255, 255)):
    """Corrugated iron from the ridge down to the eave (both y, z), in overlapping sheets, each a little crooked."""
    rng = np.random.default_rng(seed)
    (y0, z0), (y1, z1) = ridge, eave
    length = math.hypot(y1 - y0, z1 - z0)
    down = np.array([0, (y1 - y0) / length, (z1 - z0) / length])
    facing = 1 if z1 > z0 else -1
    across = np.array([facing, 0, 0.])
    normal = unit(np.cross(down, across))
    normal = normal if normal[1] > 0 else -normal
    wide = wave * cols
    n = math.ceil((x1 - x0 + .02) / (wide - wave))
    pitch = (x1 - x0 - wide) / max(n - 1, 1)
    rows = max(1, round(length / 1.9))
    for r in range(rows - 1, -1, -1):
        for i in range(n):
            s0, s1 = r * length / rows - (.1 if r else 0), (r + 1) * length / rows + (.03 if r == rows - 1 else .02) + rng.uniform(-.015, .025)
            turn, high = rng.normal(0, .006), .004 + .006 * (i % 2) + .008 * (rows - 1 - r) + rng.uniform(0, .004)
            x = np.linspace(0, wide, cols * 4 + 1)
            s = np.array([s0, (s0 + s1) / 2, s1])
            curl = np.array([0, 0, 1.]) * max(0, rng.normal(.002, .012)) - np.array([0, 1., 0]) * sunk * rng.random()
            left = x0 + i * pitch if facing > 0 else x1 - i * pitch
            p = np.zeros((3, len(x), 3))
            for k in range(3):
                bump = np.cos(x / wave * TAU) * .0088
                p[k] = np.array([left, y0, z0]) + across * (x + (s[k] - s0) * turn)[:, None] + down * (s[k] - x * turn)[:, None] + normal * (bump + high + curl[k])[:, None]
            old = rng.random() < rust
            off = (rng.integers(0, 12) + (.907 if old else .163)) * wave, rng.uniform(0, 4)    # waves of the picture and of the sheet agree
            uv = np.stack([np.broadcast_to(x + off[0], (3, len(x))), np.broadcast_to((s + off[1])[:, None], (3, len(x)))], -1)
            tone = np.clip(np.asarray(tint, float) * rng.uniform(.78, 1.0) * (np.array([1, .95, .9]) if rng.random() < .4 else 1), 0, 255)
            n3 = np.zeros((3, len(x), 3)) + normal
            slope = np.sin(x / wave * TAU) * .0088 * TAU / wave
            n3 = unit(n3 + across * (slope * .55)[None, :, None])
            m.grid("rust_tin" if old else "tin", p, uv, tone, n3, flip=True)
    return m


def gable(m, w, d, y_eave, y_ridge, over_x, front, back, seed, rust, beams=5, tint=(255, 255, 255)):
    """A roof of iron over a house w x d with a frame of wood. front and back: how far it reaches beyond the walls."""
    x0, x1 = -w / 2 - over_x, w / 2 + over_x
    fall = (y_ridge - y_eave) / (d / 2)
    for sign, reach in ((1, front), (-1, back)):
        z = sign * (d / 2 + reach)
        low = y_ridge - fall * (d / 2 + reach) * (1 if reach < .9 else .94)
        sheets(m, x0, x1, (low, z), (y_ridge, sign * .04), seed + (sign > 0), rust, tint=tint)
        turn = math.degrees(math.atan2(y_ridge - low, abs(z)))
        length = math.hypot(z, y_ridge - low)
        for i in range(beams + 1):
            x = x0 + .12 + (x1 - x0 - .24) * i / beams
            m.bar((.07, .11, length - .08), (x, (y_ridge + low) / 2 - .1, z / 2), (sign * turn, 0, 0), shade=(196, 180, 166))
        for k in range(4):
            t = (k + .6) / 4.2
            m.bar((x1 - x0 - .1, .05, .06), (0, y_ridge + (low - y_ridge) * t - .032, z * t), (sign * turn, 0, 0), shade=(190, 176, 160))
        m.bar((x1 - x0 - .06, .13, .028), (0, low - .055, z - sign * .02), shade=(178, 164, 150))
    ridge = np.linspace(x0 - .02, x1 + .02, 12)
    for sign in (1, -1):                                             # the bent sheet over the ridge
        p = np.stack([np.stack([ridge, np.full(12, y_ridge + .045), 0 * ridge], -1), np.stack([ridge, np.full(12, y_ridge - .07 + .012), np.full(12, sign * .19)], -1)])
        m.grid("rust_tin", p, np.stack([np.stack([ridge, 0 * ridge], -1), np.stack([ridge, 0 * ridge + .2], -1)]), (226, 214, 206), flip=sign < 0)
    return x0, x1


def window(m, x, y, z, w, h, side=1, bars=5, open_=(64, 58), shutter="painted", tint=(255, 255, 255), frame_shade=(190, 178, 160)):
    """In a wall that faces +z (side 1) or -z, at the outer face z: frame, iron bars, two shutters that stand open."""
    for s in (-1, 1):
        m.bar((.07, h + .1, .13), (x + s * w / 2, y, z - side * .03), shade=frame_shade)
        m.bar((w + .2, .07, .15), (x, y + s * h / 2, z - side * .02), shade=frame_shade)
    for i in range(bars):
        a = x - w / 2 + (i + 1) * w / (bars + 1)
        m.round((a, y - h / 2, z - side * .06), (a, y + h / 2, z - side * .06), .009, "iron", sides=5, pieces=2, bend=0, taper=1)
    for s, turn in ((-1, open_[0]), (1, open_[1])):
        half = w / 2
        a = math.radians(turn)
        cx, cz = x + s * (half + half / 2 * math.cos(a) * -1 + 0), z + side * (half / 2 * math.sin(a) + .03)
        cx = x + s * half - s * half / 2 * math.cos(a) if turn < 90 else x + s * half + s * half / 2 * abs(math.cos(a))
        yaw = -s * turn * side
        for k in range(3):
            o = (k - 1) * half / 3
            dx, dz = o * math.cos(math.radians(yaw)), -o * math.sin(math.radians(yaw))
            m.bar((half / 3 - .004, h - .02, .024), (cx + dx, y, cz + dz), (0, yaw, 0), shutter, tint)
        for v in (-.34, .34):
            m.bar((half - .03, .075, .02), (cx + side * math.sin(math.radians(yaw)) * .022, y + v * h, cz + side * math.cos(math.radians(yaw)) * .022), (0, yaw, 0), shutter, np.asarray(tint) * .86)


def door(m, x, z, y0, w, h, side=1, open_=(96, 104), mat="door", tint=(255, 255, 255), frame_shade=(176, 160, 140)):
    """Two leaves of planks that stand open to the inside, frame and threshold."""
    for s in (-1, 1):
        m.bar((.1, h + .06, .2), (x + s * (w / 2 + .03), y0 + h / 2, z), shade=frame_shade)
    m.bar((w + .32, .11, .21), (x, y0 + h + .04, z), shade=frame_shade)
    m.bar((w + .1, .035, .2), (x, y0 + .012, z), shade=np.asarray(frame_shade) * .9)
    for s, turn in ((-1, open_[0]), (1, open_[1])):
        half = w / 2 - .02
        a = math.radians(turn)
        for k in range(4):
            o = half * (k + .5) / 4
            px, pz = x + s * (w / 2 - .02) - s * o * math.cos(a), z - side * (o * math.sin(a) + .09)
            m.bar((half / 4 - .004, h - .03, .03), (px, y0 + h / 2, pz), (0, s * turn * side, 0), mat, tint)
        for v in (.2, .52, .84):
            o = half / 2
            m.bar((half - .04, .09, .028), (x + s * (w / 2 - .02) - s * o * math.cos(a) + s * .03 * math.sin(a), y0 + h * v, z - side * (o * math.sin(a) + .09) + side * .0), (0, s * turn * side, 0), mat, np.asarray(tint) * .84)


def paper(m, mat, at, w, h, turn=0, part=(0, 1)):
    """A sheet pinned to a wall that looks along +z. `part`: which piece of the picture, from the left."""
    x, y, z = at
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    p = np.array([(x + (a * c - b * s), y + (a * s + b * c), z + e) for a, b, e in ((-w / 2, -h / 2, .012), (w / 2, -h / 2, .02), (w / 2, h / 2, .004), (-w / 2, h / 2, .004))])
    u, v = part
    m.add(mat, p[[0, 1, 2, 0, 2, 3]], None, [(u, 1), (v, 1), (v, 0), (u, 1), (v, 0), (u, 0)], (255, 255, 255))


def damp(m, mats=("old_lime", "station_wall", "plaster"), low=FLOOR, high=.55):
    """Walls of clay and plaster draw water from the ground: darker and browner at the foot, with an uneven edge."""
    for mat in mats:
        if mat in m.parts:
            p, _, _, c = (np.concatenate(v) for v in m.parts[mat])
            edge = high * (.62 + .38 * np.sin(p[:, 0] * 2.3 + p[:, 2] * 1.7) * np.sin(p[:, 0] * .9 - p[:, 2] * 3.1 + 1))
            k = np.clip(1 - (p[:, 1] - low) / edge, 0, 1)[:, None] ** .7
            c[:, :3] = np.clip(c[:, :3] * (1 - k * np.array([.34, .4, .48])), 0, 255)
            m.parts[mat][3][:] = [c]


def finish(name, m, rough=(("mud_wall", .022), ("plinth", .03), ("plaster", .006), ("limewash", .007), ("old_lime", .007), ("station_wall", .006)), cell=.11, **more):
    for mat, amount in rough:
        m.rough((mat,), amount, .42)
    split(m, .85, ("tin", "rust_tin", "iron", "pole"))
    damp(m)
    bake(m, cell, **more)
    save(name, m)
    print(name, m.triangles(), flush=True)


# ---------------------------------------------------------------------------------------------------- things inside

def bench(m, x, z, w, y=FLOOR, h=.42, d=.26, turn=0, shade=(255, 246, 232)):
    r = rot(y=turn)
    at = lambda a, b, c: tuple(np.array([x, y, z]) + r @ np.array([a, b, c]))
    m.bar((w, .038, d), at(0, h, 0), (0, turn, 0), shade=shade)
    for s in (-1, 1):
        m.bar((.045, h, d * .85), at(s * (w / 2 - .16), h / 2, 0), (0, turn, 0), shade=np.asarray(shade) * .85)
    m.bar((w - .3, .05, .03), at(0, h * .45, 0), (0, turn, 0), shade=np.asarray(shade) * .85)


def desk(m, x, z, w, y=FLOOR, h=.68, d=.36, shade=(252, 240, 224)):
    m.bar((w, .04, d), (x, y + h, z), (4, 0, 0), shade=shade)
    for s in (-1, 1):
        m.bar((.05, h, d * .8), (x + s * (w / 2 - .12), y + h / 2, z), shade=np.asarray(shade) * .85)
    m.bar((w - .2, .16, .022), (x, y + h - .13, z - d * .38), shade=np.asarray(shade) * .9)


def slate(m, x, y, z, turn=0., tilt=0.):
    m.bar((.2, .008, .15), (x, y, z), (tilt, turn, 0), "ink", (255, 255, 255), .001)
    r = rot(tilt, turn, 0)
    for a, b, w, d in ((0, .083, .232, .018), (0, -.083, .232, .018), (.107, 0, .018, .15), (-.107, 0, .018, .15)):
        m.bar((w, .014, d), tuple(np.array([x, y, z]) + r @ np.array([a, .001, b])), (tilt, turn, 0), shade=(222, 196, 156), jitter=.001)


def pot(m, x, y, z, r=.2, mat="clay", kind="kolshi", shade=(255, 255, 255), tilt=(0, 0, 0)):
    """Kolshi with a round body and a narrow neck; motka, wide and high; a flat cooking pot."""
    forms = {"kolshi": [(.28, .0), (.62, .1), (.94, .42), (1., .72), (.86, 1.06), (.5, 1.3), (.42, 1.4), (.44, 1.5), (.62, 1.58), (.6, 1.62), (.4, 1.52), (.38, 1.3)],
             "motka": [(.4, 0), (.72, .22), (.98, .8), (1., 1.25), (.86, 1.62), (.7, 1.76), (.78, 1.86), (.76, 1.9), (.64, 1.8), (.6, 1.5), (.7, .9), (.3, .3)],
             "hari": [(.3, 0), (.7, .1), (1., .42), (.96, .7), (.8, .84), (.96, .94), (.94, .98), (.76, .9), (.8, .6), (.4, .2)]}
    k = Mesh()
    lathe([(a * r, b * r) for a, b in forms[kind]], 16, material=mat, color=shade, mesh=k, angle=62, uv=(r * TAU, 1), caps=False)
    m.merge(k, (x, y, z), tilt)


def lamp(m, x, y, z, hook=0., turn=0.):
    """The hurricane lamp of the scan (scans.py), or nothing when it is missing."""
    from scans import part
    k = part("Lantern_01", "lantern")
    if k:
        m.merge(k, (x, y, z), (0, turn, 0))
    if hook:
        m.round((x, y + .36, z), (x, y + .36 + hook, z), .004, "iron", sides=4, pieces=2, bend=0)


# ---------------------------------------------------------------------------------------------------- the buildings

def school():
    m = Build(71)
    w, d, y = 13, 7, FLOOR
    top = 3.05
    m.plinth(-6.75, 6.75, -3.75, 4.95, y, steps=((0, 5.22, 2.6, .62, .15),))
    wall, tint = "plaster", (255, 250, 240)
    windows = [(1.95, 3.35), (4.35, 5.75)]
    front = [(f, t, y + .95, y + 2.12) for a, b in windows for f, t in ((6.5 - b, 6.5 - a), (6.5 + a, 6.5 + b))]
    m.wall(wall, (-6.5, 3.5), (6.5, 3.5), y, top, .2, [(5.52, 7.48, y, y + 2.18)] + front, tint)
    m.wall(wall, (6.5, 3.5), (6.5, -3.5), y, top, .2, [(2.6, 4.4, y + .95, y + 2.1)], tint)
    m.wall(wall, (6.5, -3.5), (-6.5, -3.5), y, top, .2, [(a, a + 1.3, y + 1.1, y + 2.1) for a in (1.3, 10.4)], tint)
    m.wall(wall, (-6.5, -3.5), (-6.5, 3.5), y, top, .2, [(2.6, 4.4, y + .95, y + 2.1)], tint)
    for s in (-1, 1):                                               # gables of planks
        for k in range(10):
            z = -3.2 + k * .71
            h = 1.62 * (1 - abs(z) / 3.7) - .02
            if h > .1:
                m.bar((.03, h, .69), (s * 6.46, top + h / 2, z), mat="wood", shade=(196, 182, 168))
    # A band of dark red paint around the foot of the walls, as schools have it
    for a, b in ((-6.61, -1.12), (1.12, 6.61)):
        m.bar((b - a, .62, .012), ((a + b) / 2, y + .31, 3.607), mat="plaster", shade=(150, 78, 62), jitter=.001, vary=0)
    for s in (-1, 1):
        m.bar((.012, .62, 7.2), (s * 6.607, y + .31, 0), mat="plaster", shade=(150, 78, 62), jitter=.001, vary=0)
    m.bar((13.2, .62, .012), (0, y + .31, -3.607), mat="plaster", shade=(150, 78, 62), jitter=.001, vary=0)
    m.bar((12.8, .7, .01), (0, y + .35, -3.394), mat="plaster", shade=(158, 170, 150), jitter=.001, vary=0)
    for x in (-5.05, -2.65, 2.65, 5.05):
        window(m, x, y + 1.535, 3.6, 1.4, 1.17, 1, open_=(118 + 9 * math.sin(x), 124 - 8 * math.cos(x * 2)))
    door(m, 0, 3.5, y, 1.96, 2.16, 1, (97, 92))
    for x in np.linspace(-6.35, 6.35, 7):                           # posts of the veranda, on stones
        m.bar((.125, 2.34, .125), (x, y + 1.17, 4.72), shade=(186, 172, 156))
        m.bar((.26, .1, .26), (x, y + .03, 4.72), mat="plinth", taper=.85)
        for s in (-1, 1):
            if abs(x + s * .3) < 6.4:
                m.bar((.055, .52, .055), (x + s * .19, y + 2.16, 4.72), (0, 0, -s * 45), shade=(180, 166, 150))
    m.bar((13.1, .14, .11), (0, y + 2.41, 4.72), shade=(184, 170, 152))
    gable(m, w, d, top + .02, 4.72, .52, 1.62, .55, 7, .16, 8)
    for x in np.linspace(-6.4, 6.4, 5)[1:-1]:                       # trusses in the open room
        m.bar((.09, .15, 7), (x, top + .06, 0), shade=(176, 162, 146))
        m.bar((.08, 1.5, .08), (x, top + .82, 0), shade=(176, 162, 146))
        for s in (-1, 1):
            m.bar((.06, 1.6, .06), (x, top + .62, s * .95), (s * 52, 0, 0), shade=(172, 158, 142))
    m.bar((3.75, .78, .05), (0, 3.02, 5.36), (-7, 0, 0), "wood", (150, 132, 118))
    r = rot(-7)
    c = np.array([0, 3.02, 5.36])
    p = [c + r @ np.array(q) for q in ((-1.86, -.38, .028), (1.86, -.38, .028), (1.86, .38, .028), (-1.86, .38, .028))]
    m.add("school", np.array(p)[[0, 1, 2, 0, 2, 3]], None, [(0, 1), (1, 1), (1, 0), (0, 1), (1, 0), (0, 0)], (255, 255, 255))
    for s in (-1, 1):
        m.round((s * 1.6, 3.34, 5.34), (s * 1.6, 3.62, 4.9), .008, "iron", sides=4, pieces=2, bend=0)
    # The room: teacher's table with the register near the door, benches, blackboard, cupboard with the slates
    m.bar((.98, .045, .66), (0, y + .72, 1.72), shade=(206, 180, 150))
    for a in (-1, 1):
        for b in (-1, 1):
            m.bar((.06, .7, .06), (a * .42, y + .35, 1.72 + b * .26), shade=(180, 156, 130))
    m.bar((.84, .14, .025), (0, y + .62, 1.42), shade=(190, 164, 138))
    m.bar((.84, .14, .025), (0, y + .62, 2.02), shade=(190, 164, 138))
    for x in (-2.4, 2.4):
        for z in (-1.6, .64):
            desk(m, x, z - .12, 1.96)
            bench(m, x, z + .32, 1.9)
            slate(m, x - .4 + .1 * z, y + .72, z - .12, 12 * z)
            slate(m, x + .5, y + .72, z - .1, -9)
    m.bar((2.86, 1.3, .035), (0, y + 1.62, -3.36), shade=(150, 130, 112))
    m.add("board", np.array([(-1.36, y + 1.03, -3.337), (1.36, y + 1.03, -3.337), (1.36, y + 2.21, -3.337), (-1.36, y + 2.21, -3.337)])[[0, 1, 2, 0, 2, 3]], None,
          [(0, 1), (1, 1), (1, 0), (0, 1), (1, 0), (0, 0)], (255, 255, 255))
    m.bar((2.5, .03, .07), (0, y + .95, -3.32), shade=(196, 176, 150))
    for i in range(4):
        m.round((-.5 + i * .23, y + .975, -3.31), (-.44 + i * .23, y + .975, -3.3), .007, "enamel", sides=5, pieces=2, bend=0)
    for k, (x, h, t) in enumerate(((2.05, 1.78, 2), (2.72, 1.62, -3), (3.36, 1.8, 1.5))):            # what the children drew
        paper(m, "drawings", (x, y + h, -3.345), .46, .46, t, (k / 3, (k + 1) / 3))
    cx, cz = -5.55, -2.95                                           # the cupboard, its doors ajar
    m.bar((1.15, 1.75, .03), (cx, y + .9, cz - .24), shade=(150, 128, 106))
    for s in (-1, 1):
        m.bar((.035, 1.78, .5), (cx + s * .575, y + .89, cz), shade=(168, 144, 120))
    for h in (.04, .5, .95, 1.38, 1.78):
        m.bar((1.15, .03, .5), (cx, y + h, cz), shade=(166, 142, 118))
    for s, t in ((-1, 74), (1, 112)):
        a = math.radians(t)
        m.bar((.56, 1.68, .026), (cx + s * (.575 - .28 * math.cos(a)), y + .9, cz + .25 + .28 * math.sin(a)), (0, -s * t, 0), "painted", (206, 214, 206))
    for h in (.52, .97):
        for i in range(11):
            m.bar((.022, .16, .22), (cx - .42 + i * .055, y + h + .09, cz + .03), (0, 0, m.rng.uniform(-9, 9)), "ink", (255, 255, 255), .001)
    for i in range(9):
        m.bar((m.rng.uniform(.025, .05), .23, .17), (cx - .4 + i * .075, y + 1.52, cz), (0, 0, m.rng.uniform(-6, 6)), "sack", [(170, 90, 70), (90, 120, 120), (190, 170, 120)][i % 3], .002)
    for i in range(3):                                              # rolled mats
        m.round((5.9 - i * .19, y + .02, -3.1), (5.95 - i * .2, y + 1.35, -3.24), .085, "mat", sides=10, taper=1, bend=0)
    pot(m, 5.9, y, 2.9, .19)
    pot(m, 5.5, y, 3.05, .12, "clay", "hari")
    m.round((-6.1, y + .1, 3.0), (-6.3, y + 1.4, 3.2), .012, "wood", sides=6, bend=0)
    # Veranda: a length of rail as the bell, a bench, a broom, wet slates to dry
    m.round((3.45, 2.66, 4.72), (3.45, 2.28, 4.72), .006, "sack", sides=4, pieces=2, bend=0)
    m.bar((.075, .42, .07), (3.45, 2.06, 4.72), mat="rail", shade=(210, 196, 186))
    m.round((3.45, 1.95, 4.8), (3.52, 1.66, 4.86), .009, "iron", sides=5, pieces=2)
    bench(m, -4.3, 3.98, 1.9)
    bench(m, 4.75, 3.98, 1.5)
    finish("school", m, cell=.12)


def hut(name="hut", seed=11, roof=(255, 250, 236), extra=0):
    """Woven mats in a frame of bamboo on a mud plinth, under thatch. 6 x 4 metres with a veranda."""
    m = Build(seed)
    w, d, y = 6, 4, FLOOR
    top = 2.3
    m.plinth(-3.22, 3.22, -2.2, 3.35, y, steps=((0, 3.6, 1.3, .5, .15),))
    door_x = (-.55, .55)
    m.wall("bera", (-3, 2), (3, 2), y, top, .05, [(3 + door_x[0], 3 + door_x[1], y, y + 1.78), (.62, 1.42, y + .82, y + 1.5)])
    m.wall("bera", (3, 2), (3, -2), y, top + .1, .05, [(1.55, 2.35, y + .85, y + 1.5)])
    m.wall("bera", (3, -2), (-3, -2), y, top, .05)
    m.wall("bera", (-3, -2), (-3, 2), y, top + .1, .05)
    for x in (-3, -1.45, 1.45, 3):                                  # posts and rails outside of the mats
        for z in (-2.06, 2.06):
            m.round((x, y - .1, z), (x, top + .12, z), .05)
    for z in (-.7, .7):
        for s in (-1, 1):
            m.round((3.06 * s, y - .1, z), (3.06 * s, top + .2, z), .045)
    for h in (.32, 1.05, 1.75):
        m.round((-3.08, y + h, -2.09), (3.08, y + h, -2.09), .02, sides=6)
        for s in (-1, 1):
            m.round((3.09 * s, y + h, -2.05), (3.09 * s, y + h, 2.05), .02, sides=6)
        for a, b in ((-3.08, -.62), (.62, 3.08)):
            if h != 1.05:
                m.round((a, y + h, 2.09), (b, y + h, 2.09), .02, sides=6)
    door(m, 0, 2, y, 1.1, 1.76, 1, (100, 86), "wood", (196, 184, 168))
    m.bar((.86, .74, .02), (-1.98, y + 1.62, 2.3), (-62, 0, 0), "mat", (226, 214, 190))   # a mat as shutter, propped up
    m.round((-1.98, y + .84, 2.08), (-1.98, y + 1.46, 2.56), .012, sides=5, pieces=2)
    for s in (-1, 1):
        m.bar((.86, .05, .06), (-1.98, y + 1.16 + s * .36, 2.05), shade=(190, 174, 150))
    a, b = 3.75, 3.35
    height = thatch(m, a, b, 1.5, 1.98, 1.95, .25, .2, 5, seed, roof)
    frame(m, a, b, 1.5, height, top + .1, 3, 2)
    for x in (-3.05, -1.05, 1.05, 3.05):                             # veranda
        m.round((x, y - .1, 3.08), (x, 2.12, 3.08), .046)
        m.lash((x, 2.06, 3.08), .058)
    m.round((-3.4, 2.12, 3.08), (3.4, 2.12, 3.08), .048, bend=.004)
    # What people use every day
    pot(m, 2.6, y, 2.55, .2)
    pot(m, 2.2, y, 2.72, .17, "dark_clay", shade=(255, 240, 230))
    pot(m, 2.52, y, 2.95, .12, "clay", "hari")
    m.round((-2.75, y, 2.3), (-2.95, y + 1.25, 2.12), .016, "wood", sides=6)
    m.bar((1.7, .02, .85), (-1.75, y + .012, 2.66), (0, 4, 0), "mat", (240, 224, 186), .002)
    if extra:
        for i in range(24):                                         # jute sticks lean on the wall
            x = -2.9 + i * .06 + m.rng.uniform(-.02, .02)
            m.round((x, y - .25, -2.72 + m.rng.uniform(-.06, .06)), (x + m.rng.uniform(-.08, .08), y + 1.75, -2.14), .014, "straw", (226, 208, 170), sides=4, pieces=2)
        pot(m, -2.55, y, 2.62, .27, "clay", "motka", (220, 208, 200))
    else:
        for i in range(3):
            m.round((3.4 + i * .06, .02, -1.2 + .1 * i), (3.28, 1.9, -1.0 + .16 * i), .02)
        m.bar((.62, .03, .5), (1.75, y + 1.35, 2.09), (78, 0, 0), "mat", (226, 200, 160), .003)
    # Inside: a low bed, a shelf that hangs from the roof, a chest
    m.bar((1.9, .05, 1.15), (-1.75, y + .42, -1.15), mat="mat", shade=(230, 212, 170))
    for a in (-1, 1):
        m.round((-2.7, y + .4, -1.15 + a * .55), (-.8, y + .4, -1.15 + a * .55), .035)
        for b in (-1, 1):
            m.round((-1.75 + b * .85, y, -1.15 + a * .5), (-1.75 + b * .85, y + .45, -1.15 + a * .5), .035)
    m.bar((.8, .46, .48), (2.1, y + .23, -1.5), shade=(170, 140, 112))
    for i in range(3):
        pot(m, .9 + i * .42, y, -1.6, .17 - .02 * i, "clay" if i else "dark_clay")
    finish(name, m, keep=("straw",))                               # thin sticks would turn black


def home(name="home", seed=21, extra=0, rust=.35):
    """Walls of mud under a roof of iron, 7 x 5 metres."""
    m = Build(seed)
    y, top = FLOOR, 2.62
    m.plinth(-3.75, 3.75, -2.75, 3.95, y, .16, steps=((0, 4.2, 1.5, .5, .15),))
    m.wall("mud_wall", (-3.5, 2.5), (3.5, 2.5), y, top, .3, [(2.95, 4.05, y, y + 1.86), (.85, 1.75, y + .8, y + 1.62), (5.25, 6.15, y + .8, y + 1.62)])
    m.wall("mud_wall", (3.5, 2.5), (3.5, -2.5), y, top, .3, [(2.1, 2.9, y + .9, y + 1.6)])
    m.wall("mud_wall", (3.5, -2.5), (-3.5, -2.5), y, top, .3)
    m.wall("mud_wall", (-3.5, -2.5), (-3.5, 2.5), y, top, .3, [(2.1, 2.9, y + .9, y + 1.6)])
    for s in (-1, 1):                                               # gables of woven mat
        z = np.linspace(-2.6, 2.6, 9)
        h = top + 1.32 * (1 - np.abs(z) / 2.75)
        p = np.stack([np.stack([np.full(9, s * 3.52), np.full(9, top - .02), z], -1), np.stack([np.full(9, s * 3.52), h, z], -1)])
        for flip in (False, True):
            m.grid("bera", p, np.stack([np.stack([z, 0 * z], -1), np.stack([z, -(h - top)], -1)]), (226, 220, 208), flip=flip)
    door(m, 0, 2.5, y, 1.1, 1.84, 1, (94, 108), "door", (216, 220, 210))
    for x in (-2.2, 2.2):
        window(m, x, y + 1.21, 2.65, .9, .82, 1, 4, (112 + 6 * x, 121 - 4 * x), "painted", (196, 214, 206) if extra else (226, 206, 170))
    gable(m, 7, 5, top + .03, 4.0, .55, 1.45, .5, seed, rust, 6, (236, 226, 216) if extra else (255, 255, 255))
    for x in (-3.45, -1.2, 1.2, 3.45):
        m.round((x, y - .1, 3.68), (x, 2.42, 3.68), .055)
        m.lash((x, 2.3, 3.68), .066)
    m.round((-3.9, 2.42, 3.68), (3.9, 2.42, 3.68), .052, bend=.004)
    for s in (-1, 1):
        m.round((s * 3.2, top + .05, -2.9), (s * 3.2, top + .05, 2.6), .05, bend=.003)
        m.round((s * 1.2, top + .05, -2.9), (s * 1.2, top + .05, 2.6), .05, bend=.003)
    # Veranda and room
    m.bar((1.75, .045, .62), (2.35, y + .4, 3.0), shade=(206, 188, 166))
    for a in (-1, 1):
        for b in (-1, 1):
            m.bar((.06, .4, .06), (2.35 + a * .8, y + .2, 3.0 + b * .25), shade=(186, 168, 146))
    pot(m, -3.1, y, 2.98, .22)
    pot(m, -2.62, y, 3.05, .19, "clay", "kolshi", (235, 220, 210))
    pot(m, -3.05, y, 3.42, .13, "dark_clay", "hari")
    m.round((3.3, y, 2.8), (3.42, y + 1.5, 2.68), .014, "wood", sides=6)
    m.bar((1.95, .06, 1.35), (-2.15, y + .44, -1.45), mat="mat", shade=(226, 206, 166))
    for a in (-1, 1):
        for b in (-1, 1):
            m.bar((.07, .46, .07), (-2.15 + a * .92, y + .23, -1.45 + b * .6), shade=(170, 150, 128))
    m.bar((1.0, .55, .52), (2.6, y + .27, -1.9), shade=(150, 120, 96))
    m.bar((1.5, .03, .28), (.7, y + 1.45, -2.24), shade=(180, 160, 138))
    for i in range(5):
        pot(m, .15 + i * .28, y + 1.47, -2.24, .085 + .012 * (i % 3), ["clay", "dark_clay", "enamel"][i % 3], "hari")
    if extra:
        pot(m, 3.2, y, 3.35, .3, "clay", "motka", (226, 212, 200))
        for i in range(4):                                          # washing on a line under the eave
            c = [(182, 84, 64), (214, 206, 180), (84, 122, 124), (196, 160, 90)][i]
            u, v = np.meshgrid(np.linspace(0, .62, 7), np.linspace(0, .78, 5))
            p = np.stack([-1.05 + i * .64 - 1.7 + u, 2.12 - v - .02 * np.cos(u * 8), 3.72 + .03 * np.sin(u * 14 + i) * v], -1)
            m.grid("cloth_line", p, np.stack([u, v], -1), c, flip=True)
    finish(name, m)


def clinic():
    """The dispensary: boards below, limewashed mats above, a counter, shelves with bottles, two beds."""
    m = Build(31)
    y, top = FLOOR, 2.9
    m.plinth(-4.72, 4.72, -3.25, 4.45, y, steps=((0, 4.7, 2.2, .55, .15),), floor="cement")
    m.wall("old_lime", (-4.5, 3), (4.5, 3), y, top, .12, [(3.55, 5.45, y, y + 2.12), (.8, 2.3, y + .9, y + 2.0), (6.7, 8.2, y + .9, y + 2.0)], (226, 236, 226))
    m.wall("old_lime", (4.5, 3), (4.5, -3), y, top, .12, [(2.2, 3.7, y + .95, y + 1.95)], (226, 236, 226))
    m.wall("old_lime", (4.5, -3), (-4.5, -3), y, top, .12, [(1.0, 2.2, y + 1.1, y + 1.95)], (226, 236, 226))
    m.wall("old_lime", (-4.5, -3), (-4.5, 3), y, top, .12, [(2.2, 3.7, y + .95, y + 1.95)], (226, 236, 226))
    for a, b in (((-4.57, 3.07), (-1.0, 3.07)), ((1.0, 3.07), (4.57, 3.07)), ((4.57, 3.07), (4.57, -3.07)), ((4.57, -3.07), (-4.57, -3.07)), ((-4.57, -3.07), (-4.57, 3.07))):
        a, b = np.array(a), np.array(b)                             # boards up to the windows
        n = round(np.linalg.norm(b - a) / .19)
        turn = math.degrees(math.atan2(-(b - a)[1], (b - a)[0]))
        for i in range(n):
            c = a + (b - a) * (i + .5) / n
            m.bar((.186, .86, .025), (c[0], y + .43, c[1]), (0, turn, 0), "painted", (176, 204, 196))
    for x, z in [(x, z) for x in (-4.55, -1.02, 1.02, 4.55) for z in (3.05, -3.05)] + [(-4.55, 0), (4.55, 0)]:
        m.bar((.12, top - y, .12), (x, (top + y) / 2, z), shade=(190, 178, 164))
    for x in (-2.95, 2.95):
        window(m, x, y + 1.45, 3.06, 1.5, 1.1, 1, 6, (116, 122), "painted", (190, 214, 206))
    door(m, 0, 3, y, 1.9, 2.1, 1, (98, 95), "painted", (176, 206, 198))
    gable(m, 9, 6, top + .02, 4.42, .5, 1.6, .5, 33, .26, 7)
    for s in (-1, 1):
        for k in range(9):
            z = -2.75 + k * .69
            h = 1.45 * (1 - abs(z) / 3.15) - .02
            if h > .1:
                m.bar((.03, h, .66), (s * 4.47, top + h / 2, z), shade=(196, 182, 168))
    for x in (-4.4, -1.5, 1.5, 4.4):
        m.bar((.11, 2.2, .11), (x, y + 1.1, 4.2), shade=(188, 176, 160))
    m.bar((9.1, .12, .1), (0, y + 2.26, 4.2), shade=(186, 172, 156))
    c, r = np.array([0, 2.92, 4.66]), rot(-7)
    m.bar((2.9, .62, .045), tuple(c), (-7, 0, 0), "wood", (150, 132, 118))
    p = [c + r @ np.array(q) for q in ((-1.42, -.3, .026), (1.42, -.3, .026), (1.42, .3, .026), (-1.42, .3, .026))]
    m.add("clinic", np.array(p)[[0, 1, 2, 0, 2, 3]], None, [(0, 1), (1, 1), (1, 0), (0, 1), (1, 0), (0, 0)], (255, 255, 255))
    # Room
    for x in (-3.2, 3.3):
        m.bar((.95, .06, 1.95), (x, y + .5, -1.7), mat="linen", shade=(214, 210, 196))
        for a in (-1, 1):
            m.round((x + a * .46, y + .48, -2.7), (x + a * .46, y + .48, -.7), .02, "iron", sides=6, bend=0)
            for b in (-1, 1):
                m.round((x + a * .46, y, -1.7 + b * .98), (x + a * .46, y + (.95 if b < 0 else .75), -1.7 + b * .98), .018, "iron", sides=6, bend=0)
        m.bar((.6, .1, .32), (x, y + .58, -2.42), mat="linen", shade=(236, 232, 220), taper=.8, jitter=.02)
    m.bar((2.3, .05, .55), (0, y + .84, -.35), shade=(206, 190, 170))
    m.bar((2.2, .8, .04), (0, y + .42, -.12), mat="painted", shade=(190, 212, 204))
    for s in (-1, 1):
        m.bar((.05, .82, .5), (s * 1.1, y + .41, -.35), shade=(180, 164, 146))
    for h in (.35, .8, 1.25, 1.7):
        m.bar((2.2, .03, .27), (0, y + h, -2.78), shade=(190, 174, 154))
    for s in (-1, 0, 1):
        m.bar((.04, 1.75, .27), (s * 1.1, y + .88, -2.78), shade=(176, 160, 142))
    for h in (.35, .8, 1.25):
        for i in range(15):
            q = m.rng.uniform(.03, .045)
            tone = [(96, 62, 34), (70, 96, 72), (206, 206, 190), (120, 84, 44)][int(m.rng.integers(4))]
            lathe([(q, 0), (q, .12), (q * .4, .15), (q * .4, .18)], 7, (-1.0 + i * .142, y + h + .016, -2.76 + m.rng.uniform(-.05, .05)), material="enamel", color=tone, mesh=m)
    lathe([(.09, 0), (.17, .07), (.19, .075)], 14, (-.75, y + .865, -.35), material="enamel", color=(236, 238, 232), mesh=m)
    bench(m, -3.3, 3.62, 1.8)
    bench(m, 3.3, 3.62, 1.8)
    pot(m, 1.65, y, 3.5, .2)
    # A folding screen of cloth before the bed, a stand to wash hands, a scale and folded bandages on the counter
    for i, (a, b) in enumerate((((-2.3, -.75), (-2.12, -1.38)), ((-2.12, -1.38), (-2.34, -2.0)), ((-2.34, -2.0), (-2.16, -2.62)))):
        a, b = np.array(a), np.array(b)
        turn, c = math.degrees(math.atan2(-(b - a)[1], (b - a)[0])), (a + b) / 2
        for q in (a, b):
            m.round((q[0], y, q[1]), (q[0], y + 1.62, q[1]), .016, "pole", sides=6, bend=0, pieces=2)
        for h in (.3, 1.56):
            m.round((a[0], y + h, a[1]), (b[0], y + h, b[1]), .011, "pole", sides=5, bend=0, pieces=2)
        for half in range(4):                                       # cloth in soft folds
            q = a + (b - a) * (half + .5) / 4
            m.bar((.165, 1.24, .012), (q[0], y + .93, q[1]), (0, turn + (14 if half % 2 else -14), 0), "linen", (222, 226, 214), .003)
    for k in range(3):
        a = k * TAU / 3
        m.round((2.1 + .17 * math.cos(a), y, -2.55 + .17 * math.sin(a)), (2.1 + .13 * math.cos(a), y + .78, -2.55 + .13 * math.sin(a)), .01, "iron", sides=5, bend=0, pieces=2)
    lathe([(.08, 0), (.17, .06), (.205, .1), (.21, .105)], 18, (2.1, y + .77, -2.55), material="enamel", color=(240, 242, 236), mesh=m)
    lathe([(.07, 0), (.09, .05), (.085, .15), (.06, .22), (.075, .27)], 14, (2.1, y + .2, -2.55), material="enamel", color=(236, 238, 232), mesh=m, caps=False)
    m.bar((.34, .5, .012), (2.36, y + .86, -2.5), (0, 80, 0), "linen", (196, 208, 204), .006)
    for i in range(4):
        m.bar((.2, .035, .13), (.5 + .012 * i, y + .885 + i * .036, -.42), (0, 5 * i - 8, 0), "linen", (240, 236, 224), .004)
    paper(m, "notice_clinic", (1.72, y + 1.62, -2.925), .46, .61)
    m.bar((.24, .03, .9), (4.3, y + 1.5, -2.05), shade=(196, 180, 158))                         # a small shelf with jars
    for i in range(5):
        lathe([(.045, 0), (.05, .02), (.05, .11), (.035, .13), (.04, .14), (.04, .155), (.0, .16)], 10, (4.31, y + 1.516, -2.4 + i * .17), material="enamel", color=[(214, 206, 184), (150, 104, 60), (206, 212, 200)][i % 3], mesh=m)
    m.round((4.42, y + 1.72, -.95), (4.33, y + 1.74, -.95), .008, "iron", sides=5, bend=0, pieces=2)       # a cloth on a nail
    for i in range(5):
        m.bar((.012, .78 - .05 * abs(i - 2), .07), (4.385 - .012 * (i % 2), y + 1.34, -1.07 + i * .06), (0, 12 if i % 2 else -12, 0), "linen", (198, 120, 104) if i % 2 else (208, 132, 114), .006)
    finish("clinic", m, cell=.12)


def market():
    """The hall of the market: posts, low walls and thatch, open to the front, full of goods."""
    m = Build(41)
    y, top = FLOOR, 2.55
    m.plinth(-4.2, 4.2, -2.75, 3.9, y, steps=((0, 4.15, 3.2, .5, .15),))
    m.wall("bera", (-4, 2.5), (4, 2.5), y, top, .05, [(2.5, 5.5, y, y + 2.05), (.4, 2.1, y + .85, y + 1.95), (5.9, 7.6, y + .85, y + 1.95)])
    m.wall("bera", (4, 2.5), (4, -2.5), y, top, .05)
    m.wall("bera", (4, -2.5), (-4, -2.5), y, top, .05)
    m.wall("bera", (-4, -2.5), (-4, 2.5), y, top, .05)
    for x in (-4.03, -1.5, 1.5, 4.03):
        for z in (-2.56, 2.56, 3.6):
            m.round((x, y - .1, z), (x, top + (.1 if z < 3 else -.24), z), .06)
    height = thatch(m, 4.9, 3.95, 2.1, 2.12, 2.3, .27, .22, 6, 43, (246, 238, 226))
    frame(m, 4.9, 3.95, 2.1, height, top + .1, 4, 2.5)
    m.round((-4.6, 2.3, 3.6), (4.6, 2.3, 3.6), .055, bend=.003)
    c, r = np.array([0, 2.2, 3.98]), rot(-6)
    m.bar((3.2, .68, .045), tuple(c), (-6, 0, 0), "wood", (150, 132, 118))
    p = [c + r @ np.array(q) for q in ((-1.56, -.33, .026), (1.56, -.33, .026), (1.56, .33, .026), (-1.56, .33, .026))]
    m.add("market", np.array(p)[[0, 1, 2, 0, 2, 3]], None, [(0, 1), (1, 1), (1, 0), (0, 1), (1, 0), (0, 0)], (255, 255, 255))
    from things import basket, goods, sack
    for x in (-2.4, 2.4):
        for z in (-1.6, .64):
            m.bar((2, .05, .6), (x, y + .5, z), shade=(196, 178, 154))
            for s in (-1, 1):
                m.bar((.06, .5, .5), (x + s * .88, y + .25, z), shade=(176, 158, 136))
            for i in range(3):
                basket(m, x - .62 + i * .62, y + .53, z, .24, .13)
                goods(m, x - .62 + i * .62, y + .6, z, .2, int(m.rng.integers(5)))
    for i, (x, z) in enumerate(((-3.4, -2.0), (-2.9, -2.15), (-3.35, -1.5), (3.35, -2.0), (2.85, -2.1), (.4, -2.15))):
        sack(m, x, y, z, i, open_=i % 2 == 0)
    finish("market", m, cell=.12)


def station():
    """A small brick station with ochre plaster, arches and a deep iron roof over the platform."""
    m = Build(51)
    y, top = FLOOR, 3.3
    m.plinth(-6.1, 6.1, -3.3, 4.55, y, .05, "station_wall", steps=((0, 4.85, 3.2, .6, .15),))
    tint = (255, 246, 226)
    m.wall("station_wall", (-5.5, 3), (5.5, 3), y, top, .3, [(4.52, 6.48, y, y + 2.45), (.9, 2.3, y + .85, y + 2.2), (2.9, 3.75, y + 1.0, y + 1.9), (8.6, 10.0, y + .85, y + 2.2)], tint)
    m.wall("station_wall", (5.5, 3), (5.5, -3), y, top, .3, [(2.2, 3.7, y + .95, y + 2.1)], tint)
    m.wall("station_wall", (5.5, -3), (-5.5, -3), y, top, .3, [(1.4, 2.6, y + 1.2, y + 2.1), (8.4, 9.6, y + 1.2, y + 2.1)], tint)
    m.wall("station_wall", (-5.5, -3), (-5.5, 3), y, top, .3, [(2.2, 3.7, y + .95, y + 2.1)], tint)
    for h, k, out in ((y + .55, .1, .05), (top - .12, .16, .08), (y + 2.62, .07, .035)):   # ledges of brick
        m.bar((11.3 + out * 2, k, .3 + out * 2), (0, h, 3), mat="station_wall", shade=(255, 238, 210), jitter=.001, vary=0)if h > y + 2.5 else None
        for s in (-1, 1):
            m.bar((.3 + out * 2, k, 6.3 + out * 2), (s * 5.5, h, 0), mat="station_wall", shade=(255, 238, 210), jitter=.001, vary=0)
    for x, w, h in ((0, 1.96, y + 2.45), (-3.9, 1.4, y + 2.2), (3.8, 1.4, y + 2.2)):       # arches over the openings
        for i in range(11):
            a = math.pi * (i + .5) / 11
            m.bar((.13, .26, .36), (x - math.cos(a) * (w / 2 + .1), h + math.sin(a) * .3 - .06, 3), (0, 0, 90 - math.degrees(a)), "station_wall", (236, 196, 160), .003)
    for x in (-3.9, 3.8):
        window(m, x, y + 1.52, 3.16, 1.4, 1.34, 1, 7, (110, 116), "painted", (120, 160, 150))
    door(m, 0, 3, y, 1.96, 2.42, 1, (95, 97), "painted", (126, 166, 154))
    gable(m, 11, 6, top + .02, 4.95, .6, 1.75, .6, 53, .22, 8, (226, 222, 216))
    for s in (-1, 1):
        for k in range(9):
            z = -2.75 + k * .69
            h = 1.6 * (1 - abs(z) / 3.2)
            if h > .1:
                m.bar((.2, h, .69), (s * 5.48, top + h / 2, z), mat="station_wall", shade=(246, 232, 206), jitter=.001, vary=.02)
    for x in np.linspace(-5.6, 5.6, 5):                             # iron columns with brackets
        m.round((x, y, 4.3), (x, y + 2.42, 4.3), .06, "steel", (150, 176, 166), 1, 10, 0, 2)
        lathe([(.12, 0), (.12, .06), (.075, .16)], 10, (x, y, 4.3), material="steel", color=(150, 176, 166), mesh=m)
        for s in (-1, 1):
            if abs(x + s * .4) < 5.7:
                q = [(x + s * .52 * math.sin(t), y + 2.42 - .52 * (1 - math.cos(t)) - .0, 4.3) for t in np.linspace(0, math.pi / 2, 7)]
                q = [(x + s * (.05 + .5 * (1 - math.cos(t))), y + 1.9 + .5 * math.sin(t), 4.3) for t in np.linspace(0, math.pi / 2, 7)]
                tube(m, "steel", q, np.full(7, .018), 5, (150, 176, 166), (.1, 1))
    m.bar((11.9, .13, .1), (0, y + 2.48, 4.3), shade=(180, 170, 156))
    c, r = np.array([0, 3.0, 4.86]), rot(-6)
    m.bar((3.6, .75, .045), tuple(c), (-6, 0, 0), "wood", (150, 132, 118))
    p = [c + r @ np.array(q) for q in ((-1.76, -.36, .026), (1.76, -.36, .026), (1.76, .36, .026), (-1.76, .36, .026))]
    m.add("station", np.array(p)[[0, 1, 2, 0, 2, 3]], None, [(0, 1), (1, 1), (1, 0), (0, 1), (1, 0), (0, 0)], (255, 255, 255))
    for x, z in ((-2.4, .64), (2.4, .64), (-2.4, -1.6), (2.4, -1.6)):   # waiting room: long benches with backs
        bench(m, x, z, 1.95, h=.46, d=.42)
        m.bar((1.95, .3, .03), (x, y + .82, z - .22), (-9, 0, 0), shade=(196, 180, 160))
        for s in (-1, 1):
            m.bar((.05, .55, .05), (x + s * .85, y + .68, z - .2), (-9, 0, 0), shade=(180, 164, 146))
    bench(m, -3.7, 3.7, 2.0, h=.46, d=.4)
    bench(m, 3.7, 3.7, 2.0, h=.46, d=.4)
    m.bar((1.0, .8, .03), (-2.35, y + 1.6, 3.18), mat="board", shade=(255, 255, 255), vary=0)
    # The ticket window in the corner: a counter with iron bars, pigeonholes behind it, a clock that stopped
    for a, b, size in (((-4.5, -1.2), 0, 1.66), ((-3.67, -2.02), 90, 1.64)):
        m.bar((size, .98, .05), (a[0], y + .49, a[1]), (0, b, 0), "painted", (160, 190, 178))
        m.bar((size + .1, .045, .34 if not b else .1), (a[0], y + 1.0, a[1]), (0, b, 0), shade=(214, 194, 166))
        for h in (1.95, 1.48):
            m.bar((size, .04 if h < 1.9 else .08, .05), (a[0], y + h, a[1]), (0, b, 0), shade=(190, 170, 146))
        for i in range(13):
            t = (i / 12 - .5) * (size - .06)
            if b or abs(t) > .2:                                    # an opening for hands and money
                x, z = (a[0], a[1] + t) if b else (a[0] + t, a[1])
                m.round((x, y + 1.0, z), (x, y + 1.93, z), .008, "iron", sides=5, bend=0, pieces=2)
    m.bar((1.3, .95, .16), (-4.55, y + 1.62, -2.76), shade=(150, 130, 110))
    for i in range(7):
        for j in range(5):
            m.bar((.14, .13, .05), (-5.09 + i * .18, y + 1.28 + j * .17, -2.68), mat="ink", shade=(120, 110, 96), jitter=.001, vary=0)
            if m.rng.random() < .55:
                m.bar((.09, .07, .05), (-5.09 + i * .18, y + 1.25 + j * .17, -2.665), mat="paper", shade=[(226, 206, 160), (196, 150, 130), (170, 190, 170)][(i + j) % 3], jitter=.002)
    paper(m, "notice_station", (1.9, y + 1.62, -2.845), .5, .66, -1.5)
    dial = Mesh()
    lathe([(.235, 0), (.24, .05), (.21, .065), (.2, .045)], 28, material="wood", color=(150, 116, 84), mesh=dial, caps=False)
    lathe([(.205, .03), (.2, .042), (.0, .043)], 28, material="paint", color=(238, 232, 212), mesh=dial, caps=False)
    m.merge(dial, (0, y + 2.32, -2.85), (90, 0, 0))
    for i in range(12):
        a = i * TAU / 12
        m.bar((.012, .034 if i % 3 else .05, .004), (.165 * math.sin(a), y + 2.32 + .165 * math.cos(a), -2.803), (0, 0, -math.degrees(a)), "ink", (40, 36, 32), 0, 0)
    for a, long in ((131, .1), (258, .15)):
        t = math.radians(a)
        m.bar((.012, long, .004), (long / 2 * math.sin(t), y + 2.32 + long / 2 * math.cos(t), -2.8), (0, 0, -a), "ink", (30, 26, 24), 0, 0)
    lathe([(.0, 0), (.14, 0), (.15, .03), (.12, .16), (.05, .24), (.0, .25)], 14, (1.5, y + 2.0, 4.3), material="brass", mesh=m)   # the bell of the station
    m.round((1.5, y + 2.42, 4.3), (1.5, y + 2.24, 4.3), .006, "iron", sides=4, pieces=2, bend=0)
    finish("station", m, cell=.13)


def mosque():
    """A small village mosque of one storey: white lime, three doors with pointed arches, one dome, four short towers."""
    m = Build(61)
    w, d, top = 4.1, 3.2, 3.05
    tint = (255, 255, 252)
    m.bar((9.4, .5, 7.6), (0, -.05, 0), mat="limewash", shade=(206, 200, 188), jitter=.01, taper=.97)
    m.bar((3.4, .22, .9), (0, -.02, d + .95), mat="limewash", shade=(196, 190, 178), jitter=.01)
    m.bar((2 * w - .9, top - .6, 2 * d - .9), (0, top / 2 - .1, 0), mat="ink", jitter=0, vary=0)                # dark behind the doors
    m.wall("limewash", (-w, d), (w, d), .2, top, .42, [(w + x - .5, w + x + .5, .2, 1.95) for x in (-2.45, 0, 2.45)], tint)
    m.wall("limewash", (w, d), (w, -d), .2, top, .42, [(1.3, 2.1, 1.1, 2.0), (4.3, 5.1, 1.1, 2.0)], tint)
    m.wall("limewash", (w, -d), (-w, -d), .2, top, .42, (), tint)
    m.wall("limewash", (-w, -d), (-w, d), .2, top, .42, [(1.3, 2.1, 1.1, 2.0), (4.3, 5.1, 1.1, 2.0)], tint)
    m.bar((2 * w - .2, .1, 2 * d - .2), (0, top - .12, 0), mat="limewash", shade=(236, 236, 228), vary=0)
    f = d + .24
    for x in (-2.45, 0, 2.45):                                      # pointed arches and panels
        for s in (-1, 1):
            q = [(x + s * .56 * math.cos(t) ** .8, 1.95 + .56 * math.sin(t) * 1.15, f) for t in np.linspace(0, math.pi / 2, 9)]
            tube(m, "limewash", q, np.full(9, .055), 6, tint, (.4, 1))
            m.bar((.12, 1.78, .1), (x + s * .56, 1.06, f - .02), mat="limewash", shade=tint, jitter=.002, vary=.02)
            m.bar((.05, 2.5, .07), (x + s * .93, 1.5, f - .02), mat="limewash", shade=tint, jitter=.002, vary=.02)
        m.bar((1.91, .05, .07), (x, 2.75, f - .02), mat="limewash", shade=tint, jitter=.002, vary=.02)
        for i in range(4):                                          # shutters in the green of the village
            m.bar((.235, 1.75, .04), (x - .37 + i * .247, 1.06, d + .02), mat="painted", shade=(222, 240, 230))
        for h in (.42, 1.06, 1.7):                                  # rails, and the bar where the leaves meet
            for s in (-1, 1):
                m.bar((.44, .09, .03), (x + s * .245, h, d + .05), mat="painted", shade=(206, 226, 214))
        m.bar((.05, 1.72, .035), (x, 1.06, d + .055), mat="painted", shade=(200, 220, 208))
        u, v = np.meshgrid(np.linspace(-1, 1, 10), np.linspace(0, 1, 5))
        up = np.sqrt(np.clip(1 - np.abs(u) ** 1.6, 0, 1)) * .62
        m.grid("limewash", np.stack([x + u * .52, 1.95 + v * up, np.full(u.shape, d + .1)], -1), np.stack([u * .6, v * up], -1), (214, 222, 216), flip=False)
    for z in (-d - .16, d + .16):                                   # a low parapet with a rounded coping
        m.bar((2 * w + .5, .3, .12), (0, top + .14, z), mat="limewash", shade=tint, jitter=.003, vary=.02)
        m.round((-w - .25, top + .3, z), (w + .25, top + .3, z), .07, "limewash", tint, 1, 8, 0, 2, .02)
    for x in (-w - .16, w + .16):
        m.bar((.12, .3, 2 * d + .5), (x, top + .14, 0), mat="limewash", shade=tint, jitter=.003, vary=.02)
        m.round((x, top + .3, -d - .16), (x, top + .3, d + .16), .07, "limewash", tint, 1, 8, 0, 2, .02)
    m.bar((2 * w + .6, .1, 2 * d + .6), (0, top - .03, 0), mat="limewash", shade=(248, 248, 242), jitter=.002, vary=0)
    r = 1.95
    lathe([(r + .06, 0), (r + .1, .1), (r, .18), (r, .55)], 28, (0, top, 0), material="limewash", color=tint, mesh=m, uv=(12, 1), caps=False)
    t = np.linspace(0, 1, 15)
    lathe([(r * math.sin(math.pi * (.5 + .5 * k)) ** .72 * (1 + .1 * math.sin(k * 3.1)), .55 + 2.05 * k ** .92) for k in t[:-1]] + [(.05, 2.62)], 32, (0, top, 0), material="limewash", color=tint, mesh=m, uv=(12, 1), angle=70)
    lathe([(.24, 0), (.27, .06), (.1, .16), (.16, .27), (.05, .4), (.07, .5), (.0, .76)], 12, (0, top + 2.55, 0), material="brass", mesh=m, angle=60)
    for x in (-w - .05, w + .05):
        for z in (-d - .05, d + .05):
            lathe([(.4, 0), (.4, .35), (.34, .43), (.32, top - .25), (.4, top - .15), (.4, top), (.29, top + .05), (.28, top + .75), (.37, top + .82), (.37, top + .92)], 12, (x, 0, z),
                  material="limewash", color=tint, mesh=m, uv=(3, 1), angle=30, caps=False)
            lathe([(.32 * math.sin(math.pi * (.5 + .5 * k)) ** .7, .6 * k) for k in np.linspace(0, .97, 9)], 12, (x, top + .92, z), material="limewash", color=tint, mesh=m, uv=(3, 1), angle=70)
            m.round((x, top + 1.48, z), (x, top + 1.76, z), .018, "brass", sides=5, pieces=2, bend=0)
    finish("mosque", m, cell=.16)


def shed():
    """Open shed for the cow and the dheki, the pedal for husking rice."""
    m = Build(81)
    for x in (-1.9, 0, 1.9):
        for z in (-1.15, 1.15):
            m.round((x, -.2, z), (x, 1.95 if z > 0 else 1.7, z), .055)
    height = thatch(m, 2.35, 1.75, 1.2, 1.72, .95, .18, .1, 4, 83, (236, 226, 210), .8)
    frame(m, 2.35, 1.75, 1.2, height, 1.8, 1.9, 1.15)
    m.wall("sticks", (1.95, -1.2), (-1.95, -1.2), 0, 1.35, .03)
    m.wall("sticks", (-1.95, -1.2), (-1.95, 1.0), 0, 1.2, .03)
    m.bar((2.2, .13, .16), (.35, .36, -.1), (0, 0, 4), shade=(176, 156, 134))            # dheki
    m.round((1.3, .1, -.1), (1.3, .52, -.1), .05, "wood")
    for s in (-1, 1):
        m.bar((.1, .55, .1), (-.1, .24, -.1 + s * .2), shade=(170, 150, 128))
    m.round((-.1, .4, -.38), (-.1, .4, .18), .03, "wood")
    pot(m, 1.32, -.06, -.1, .16, "wood", "hari", (190, 176, 160))
    for i in range(5):
        m.round((-1.7, .3 + .0 * i, .95), (-1.7, .9, .95), .03) if i == 0 else None
    lathe([(.3, 0), (.42, .3), (.44, .33), (.38, .31), (.26, .05)], 14, (-1.3, 0, .55), material="dark_clay", mesh=m, caps=False, uv=(2, 1))
    finish("shed", m, cell=.09)


def kitchen():
    """Cooking place under a small roof: a stove of clay with two mouths, fire wood, pots."""
    m = Build(91)
    m.plinth(-1.5, 1.5, -1.1, 1.1, .16, .1)
    for x in (-1.35, 1.35):
        for z in (-.95, .95):
            m.round((x, .05, z), (x, 1.75, z), .045)
    height = thatch(m, 1.85, 1.5, .9, 1.62, .85, .17, .08, 4, 93, (214, 204, 190), .8)
    frame(m, 1.85, 1.5, .9, height, 1.72, 1.35, .95)
    m.wall("sticks", (1.4, -1.0), (-1.4, -1.0), .16, 1.5, .03)
    m.wall("sticks", (-1.4, -1.0), (-1.4, .9), .16, 1.3, .03)
    lathe([(.42, 0), (.4, .16), (.3, .27), (.2, .29), (.17, .22), (.16, .02)], 16, (-.5, .16, -.45), material="plinth", color=(196, 170, 150), mesh=m, caps=False, uv=(2, 1), angle=60)
    lathe([(.36, 0), (.34, .14), (.26, .23), (.17, .25), (.14, .19), (.13, .02)], 16, (.22, .16, -.5), material="plinth", color=(196, 170, 150), mesh=m, caps=False, uv=(2, 1), angle=60)
    pot(m, -.5, .42, -.45, .2, "dark_clay", "hari")
    m.bar((.3, .05, .1), (-.5, .2, -.05), mat="lamp", shade=(180, 110, 60), jitter=.02)
    for i in range(14):
        m.round((.8 + m.rng.uniform(-.1, .1), .2 + .045 * (i // 5), -.6 + (i % 5) * .06), (1.32, .22 + .045 * (i // 5), -.5 + (i % 5) * .07), .02, "wood", (190, 160, 130), sides=5)
    pot(m, 1.0, .16, .5, .19)
    pot(m, .6, .16, .68, .14, "dark_clay")
    m.bar((.34, .05, .16), (-.85, .19, .55), (0, 30, 0), "ballast", (180, 176, 170), .01)
    m.round((-.98, .24, .62), (-.72, .24, .5), .028, "ballast", (180, 176, 170), sides=6, pieces=2)
    finish("kitchen", m, cell=.08)


def build(only=()):
    jobs = dict(school=school, hut=hut, hut_b=lambda: hut("hut_b", 12, (226, 214, 196), 1), home=home, home_b=lambda: home("home_b", 22, 1, .62),
                clinic=clinic, market=market, station=station, mosque=mosque, shed=shed, kitchen=kitchen)
    for name, job in jobs.items():
        if not only or name in only:
            job()


if __name__ == "__main__":
    import sys
    build(sys.argv[1:])
