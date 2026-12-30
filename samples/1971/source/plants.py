"""Trees, palms, bamboo, crops, grass and water plants, each near, further away (_mid) and far (_far).

Trees grow towards points in the room of their crown (space colonisation), so that no two boughs look alike. Leaves are cards
with the pictures of leaves.py; their normals point out of the crown, which gives the soft light of a real tree. Alpha of the
vertex colour is how much the wind moves a place: 0 at the ground, 255 at the tip of a leaf.
"""
import math
import pickle

import numpy as np

from geometry import ROOT, Mesh, rot, write_glb

TAU = math.tau
store = ROOT.parents[1] / "build" / "1971-cache"
COVER = ("bush", "scrub", "grass", "turf", "tall", "reeds", "rice", "jute", "hyacinth", "lilies", "taro", "fern", "weed", "nettle", "arum")


class Plant(Mesh):
    """A mesh whose colours have a fourth number, the weight of the wind."""

    def add(self, material, p, n=None, uv=None, color=(255, 255, 255, 0)):
        p = np.asarray(p, dtype=float).reshape(-1, 3)
        color = np.asarray(color, dtype=float)
        if color.ndim == 1:
            color = np.repeat(color[None], len(p), 0)
        if color.shape[1] == 3:
            color = np.concatenate([color, np.zeros((len(color), 1))], 1)
        if n is None:
            t = p.reshape(-1, 3, 3)
            n = np.repeat(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), 3, 0)
            n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        uv = np.zeros((len(p), 2)) if uv is None else np.asarray(uv, dtype=float).reshape(-1, 2)
        for target, value in zip(self.parts.setdefault(material, ([], [], [], [])), (p, np.asarray(n, float).reshape(-1, 3), uv, color)):
            target.append(value)
        return self


    def grid(self, material, p, uv=None, color=(255, 255, 255, 0), n=None, flip=False):
        p, color = np.asarray(p, dtype=float), np.asarray(color, dtype=float)
        rows, cols = p.shape[:2]
        if n is None:
            n = np.cross(np.gradient(p, axis=1), np.gradient(p, axis=0)) * (-1 if flip else 1)
            n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-12)
        i = np.arange(rows * cols).reshape(rows, cols)
        a, b, c, d = i[:-1, :-1].ravel(), i[:-1, 1:].ravel(), i[1:, 1:].ravel(), i[1:, :-1].ravel()
        k = np.stack([a, b, c, a, c, d] if not flip else [a, c, b, a, d, c], 1).ravel()
        return self.add(material, p.reshape(-1, 3)[k], np.asarray(n, float).reshape(-1, 3)[k], None if uv is None else np.asarray(uv, float).reshape(-1, 2)[k],
                        color if color.ndim == 1 else color.reshape(rows * cols, -1)[k])


waiting = []                                                        # the levels of one plant, written together


def save(name, m):
    waiting.append((name, m))
    return m.triangles()


def finish(cover):
    """Trees are models of their own. Ground cover waits in the cache until build.py knows its places."""
    slots = list(dict.fromkeys(material for _, m in waiting for material in m.parts))
    for name, m in waiting:
        if cover:
            store.mkdir(parents=True, exist_ok=True)
            with open(store / (name + ".pickle"), "wb") as f:
                pickle.dump((slots, m.parts), f)
        else:
            write_glb(ROOT / "models" / (name + ".glb"), m, slots)
            if name.endswith("_far"):                                # also for the woods across the river
                store.mkdir(parents=True, exist_ok=True)
                with open(store / (name + ".pickle"), "wb") as f:
                    pickle.dump((list(m.parts), m.parts), f)
    waiting.clear()


def scatter(name, plant, places, levels=("", "_mid", "_far")):
    """Writes the levels of a plant with all their places: models/<name>.glb, _mid and _far."""
    for level in levels:
        with open(store / (plant + level + ".pickle"), "rb") as f:  # our own file, written by finish()
            slots, parts = pickle.load(f)
        m = Plant()
        m.parts = parts
        write_glb(ROOT / "models" / (name + level + ".glb"), m, slots, places)


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def tube(m, material, points, radii, sides, colours, uv=(1., 1.), wind=None, bumps=0., seed=0):
    """A round, bent form through points. The picture goes uv[0] times around and once for each uv[1] metres."""
    p, r = np.asarray(points, float), np.asarray(radii, float)
    along = unit(np.gradient(p, axis=0))
    side = unit(np.cross(along[0], (0, 0, 1) if abs(along[0][2]) < .9 else (1, 0, 0)))
    rings, normals, way = [], [], np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
    a = np.linspace(0, TAU, sides + 1)
    table = np.random.default_rng(seed).uniform(-1, 1, (len(p), sides))
    table = np.concatenate([table, table[:, :1]], 1)
    for i in range(len(p)):
        side = unit(side - along[i] * (side @ along[i]))
        other = np.cross(along[i], side)
        n = np.cos(a)[:, None] * side + np.sin(a)[:, None] * other
        rings.append(p[i] + n * (r[i] * (1 + bumps * table[i]))[:, None])
        normals.append(n)
    t = np.stack([np.repeat((a / TAU * uv[0])[None], len(p), 0), np.repeat((-way / uv[1])[:, None], sides + 1, 1)], -1)
    c = np.zeros((len(p), sides + 1, 4))
    c[..., :3] = np.asarray(colours, float)[:, None] if np.ndim(colours) == 2 else colours
    c[..., 3] = 0 if wind is None else np.asarray(wind, float)[:, None]
    m.grid(material, np.array(rings), t, c if isinstance(m, Plant) else c[..., :3], np.array(normals), flip=False)


def card(m, material, foot, up, side, tile, colour, wind, centre=None, fold=.22, soft=.7, tiles=(2, 2)):
    """A leaf picture that stands on `foot`, folded along its middle. up and side have the size of the card."""
    foot, up, side = (np.asarray(v, float) for v in (foot, up, side))
    face = unit(np.cross(side, up))
    size = np.linalg.norm(side)
    left, right = foot - side + face * size * fold, foot + side + face * size * fold
    p = np.array([[left, foot, right], [left + up, foot + up, right + up]])
    u0, v0 = (tile % tiles[0]) / tiles[0], (tile // tiles[0]) / tiles[1]
    w, h = 1 / tiles[0], 1 / tiles[1]
    e = .004
    uv = np.array([[[u0 + e, v0 + h - e], [u0 + w / 2, v0 + h - e], [u0 + w - e, v0 + h - e]], [[u0 + e, v0 + e], [u0 + w / 2, v0 + e], [u0 + w - e, v0 + e]]])
    n = np.repeat(np.repeat(face[None, None], 2, 0), 3, 1)
    n = unit(n + np.array([-.35, 0, .35])[None, :, None] * unit(side))
    if centre is not None:
        out = unit(p - centre)
        n = np.where((n * out).sum(-1, keepdims=True) < 0, -n, n)
        n = unit(n * (1 - soft) + out * soft)
    c = np.zeros((2, 3, 4))
    c[..., :3] = colour
    c[0, :, 3], c[1, :, 3] = wind * .45, wind
    c[0, 1, 3] = wind * .3
    m.grid(material, p, uv, c, n)


def skeleton(rng, trunk, clouds, step=.34, reach=2.6, kill=.62, points=620, lean=(0, 0), sag=.12):
    """Nodes (place, parent) of a tree. clouds: balls (x, y, z, radius, flatness) in which leaves want to be."""
    wanted = []
    weights = np.array([c[3] ** 3 for c in clouds])
    for cloud in rng.choice(len(clouds), points, p=weights / weights.sum()):
        x, y, z, r, flat = clouds[cloud]
        d = unit(rng.normal(size=3)) * r * rng.random() ** .42
        wanted.append((x + d[0], y + d[1] * flat, z + d[2]))
    wanted = np.array(wanted)
    nodes, parents = [np.array([0, -.25, 0.])], [-1]
    n = max(3, round(trunk / step))
    for i in range(1, n + 1):                                       # a bare trunk, slightly bent
        t = i / n
        nodes.append(np.array([lean[0] * t * t + .06 * math.sin(t * 6 + lean[0] * 9), -.25 + (trunk + .25) * t, lean[1] * t * t + .06 * math.cos(t * 5)]))
        parents.append(i - 1)
    for _ in range(150):
        if not len(wanted):
            break
        at = np.array(nodes)
        d = np.linalg.norm(wanted[:, None] - at[None], axis=2)
        nearest, close = d.argmin(1), d.min(1)
        pulls = {}
        for k in np.nonzero(close < reach if _ > 4 else close < 99)[0]:
            pulls.setdefault(int(nearest[k]), []).append(unit(wanted[k] - at[nearest[k]]))
        if not pulls:
            break
        for k, pull in pulls.items():
            way = unit(np.mean(pull, 0) + rng.normal(0, .13, 3) + (0, -sag * .3, 0))
            new = at[k] + way * step
            if min(np.linalg.norm(np.array(nodes) - new, axis=1)) > step * .45:
                nodes.append(new)
                parents.append(k)
        wanted = wanted[np.linalg.norm(wanted[:, None] - np.array(nodes)[None], axis=2).min(1) > kill]
    return np.array(nodes), np.array(parents)


def branches(nodes, parents, foot, tip=.011, power=2.3):
    """Radii by the rule that the parts of a branch are together as thick as itself, and chains of nodes to draw."""
    n = len(nodes)
    children = [[] for _ in range(n)]
    for i, p in enumerate(parents):
        if p >= 0:
            children[p].append(i)
    r = np.zeros(n)
    for i in range(n - 1, -1, -1):                                  # children always come after their parent
        r[i] = (sum(r[c] ** power for c in children[i])) ** (1 / power) if children[i] else tip
    r *= np.where(r > 0, 1, 1) * (foot / r[0] - 1) * np.clip((r - tip) / (r[0] - tip), 0, 1) + 1
    chains, start = [], [(0, -1)]
    while start:
        i, before = start.pop()
        chain = ([before] if before >= 0 else []) + [i]
        while children[i]:
            order = sorted(children[i], key=lambda c: -r[c])
            start += [(c, i) for c in order[1:]]
            i = order[0]
            chain.append(i)
        chains.append(chain)
    return r, chains, children


def tree(name, seed, trunk, clouds, foot, leaves, bark, near, mid, leaf, bark_colour=(226, 222, 210), points=620, lean=(0, 0), sag=.12, droop=.25,
         light=(1., 1.), climb=0):
    """near and mid: (size of the cards in metres, how many, sides of the trunk, thinnest branch that is drawn)."""
    rng = np.random.default_rng(seed)
    nodes, parents = skeleton(rng, trunk, clouds, points=points, lean=lean, sag=sag)
    r, chains, children = branches(nodes, parents, foot)
    height = nodes[:, 1].max()
    crown = np.average(nodes[len(nodes) // 6:], axis=0) - (0, height * .1, 0)
    spreadth = np.percentile(np.linalg.norm(nodes - crown, axis=1), 92)
    counts = []
    for level, (size, count, sides, thin) in (("", near), ("_mid", mid)):
        m = Plant()
        pick = np.random.default_rng(seed + 5)
        for chain in chains:
            use = [i for i in chain if r[i] >= thin * .55]
            if len(use) < 2 or r[use[1 if len(use) > 1 else 0]] < thin:
                continue
            if level:
                use = use[::2] + ([use[-1]] if len(use) % 2 == 0 else [])
            if len(use) < 2:
                continue
            p, q = nodes[use].copy(), r[use].copy()
            if len(use) < len(chain) or not children[use[-1]]:
                q[-1] *= .4
            k = max(3, round(sides * min(1, (q.max() / foot) ** .55)))
            if use[0] == 0:                                         # roots
                q[0] *= 1.75
                p, q = np.insert(p, 1, p[0] * .72 + p[1] * .28, 0), np.insert(q, 1, foot * 1.28)
            shade = np.clip(.62 + .38 * np.linalg.norm(p - crown, axis=1) / spreadth, .55, 1)
            shade = np.where(p[:, 1] < trunk * .8, .92, shade)
            tube(m, bark, p, q, k, np.array(bark_colour)[None] * shade[:, None], (max(1, round(q.max() * 9)), 1.25),
                 np.clip(p[:, 1] / height, 0, 1) * np.clip(1 - q / .06, 0, 1) * 70, .07 if use[0] == 0 else .04, seed)
        roots = 7 if not level else 0
        for k in range(roots):                                      # roots run out over the ground and dive into it
            a = k / roots * TAU + pick.uniform(-.3, .3)
            reach = foot * pick.uniform(3.2, 6.2)
            t = np.linspace(0, 1, 7)
            bend = pick.uniform(-.5, .5)
            q = np.stack([np.cos(a + bend * t) * (foot * .55 + reach * t), foot * 1.5 * np.exp(-t * 4.6) - .02 - .11 * t ** 2, np.sin(a + bend * t) * (foot * .55 + reach * t)], -1)
            tube(m, bark, q, foot * (.46 * np.exp(-t * 1.9) + .03), 7, np.array(bark_colour) * .86, (2, 1.25), None, .1, k)
        for part in ([bark] if not level else []):                  # moss on the side of the rain, damp and dark at the foot
            p_, n_, _, c_ = (np.concatenate(v) for v in m.parts[part])
            green = np.clip(n_[:, 0] * .6 + n_[:, 1] * .5 + .25, 0, 1) * np.clip(1.5 - p_[:, 1] / max(trunk * 1.6, 1), 0, 1) * (.55 + .45 * np.sin(p_[:, 1] * 9 + n_[:, 2] * 5))
            c_[:, :3] = np.clip(c_[:, :3] * (1 - .55 * green[:, None]) + np.array([150, 196, 92.]) * .55 * green[:, None], 0, 255)
            m.parts[part][3][:] = [c_]
        if climb and level != "_far":
            for k in range(climb if not level else climb // 4):
                h = pick.random() ** .8 * trunk * 1.35 + .05
                a = h * 1.7 + pick.normal(0, .9)
                axis = np.array([lean[0] * (h / trunk) ** 2, h, lean[1] * (h / trunk) ** 2]) if h < trunk else np.array([lean[0], h, lean[1]])
                r_ = foot * (1.02 if h > .4 else 1.3) + .02
                size_ = pick.uniform(.11, .2) * (1 if not level else 2)
                flat_leaf(m, axis + (np.cos(a) * r_, .05, np.sin(a) * r_), a, size_, 2, np.clip(np.array([214, 232, 176]) * pick.uniform(.62, 1.05), 0, 255), -pick.uniform(.7, 1.35), 90, 1, .2)
        # Leaves sit on the thin ends. The cards look out of the crown and hang a little.
        ends = [i for i in range(len(nodes)) if r[i] < .03 and i > 5]
        weight = np.array([1.6 if not children[i] else 1. for i in ends])
        chosen = pick.choice(ends, count, p=weight / weight.sum(), replace=count > len(ends))
        for i in chosen:
            p = nodes[i]
            along = unit(p - nodes[parents[i]])
            out = unit(p - crown)
            up = unit(along * .55 + out * .75 + pick.normal(0, .42, 3) + (0, .12 - droop, 0))
            face = unit(np.cross(up, unit(pick.normal(size=3))))
            s = size * pick.uniform(.78, 1.22)
            depth = np.clip(np.linalg.norm((p - crown) * (1, 1.25, 1)) / spreadth, 0, 1.1)
            tint = (light[0] + (light[1] - light[0]) * depth) * (.64 + .4 * depth ** 1.4) * (.9 + .14 * np.clip((p[1] - crown[1]) / spreadth, -1, 1)) * pick.uniform(.88, 1.1)
            warm = pick.uniform(-.05, .05)
            colour = np.clip(np.array([1 + warm, 1, 1 - warm]) * tint * 246, 0, 255)
            tile = pick.integers(2) + (2 if level else 0)
            card(m, leaf, p - up * s * .1, up * s, face * s * .5, tile, colour, 235, crown)
        counts.append(save(name + level, m))
    counts.append(far(name, m))
    return name, counts, round(float(height), 1)


def far(name, m):
    """The far level: two crossed pictures of the middle level, made by views.py, in one atlas for all trees."""
    from views import square
    reach, top, uv = square(name, m)
    f = Plant()
    for k in range(2):
        a = k * math.pi / 2
        side, face = np.array([math.cos(a), 0, math.sin(a)]), np.array([-math.sin(a), 0, math.cos(a)])
        u0, v0, u1, v1 = uv[k]
        low, high = np.array([0, -.1, 0]), np.array([0, top, 0])
        p = np.array([[-side * reach + low, side * reach + low], [-side * reach + high, side * reach + high]])
        c = np.full((2, 2, 4), 246.)
        c[0, :, 3], c[1, :, 3] = 0, 60
        f.grid("trees_far", p, np.array([[[u0, v1], [u1, v1]], [[u0, v0], [u1, v0]]]), c, np.zeros((2, 2, 3)) + face)
    return save(name + "_far", f)


def strip(m, foot, way, length, width, droop, column, colour, wind, segments=3, turn=0., start=.0, up=(0, 1, 0), taper=.12, soft=0., cup=0., material="blades"):
    """A blade: a narrow band that bends down. column: which of the eight pictures of blades.jpg."""
    foot, way = np.asarray(foot, float), unit(way)
    t = np.linspace(0, 1, segments + 1)
    side = unit(np.cross(way, up))
    side = side * math.cos(turn) + np.cross(way, side) * math.sin(turn)
    middle = foot + way * (t * length)[:, None] - np.array([0, 1, 0]) * (droop * length * t * t)[:, None]
    half = width / 2 * np.where(t < .35, .55 + 1.3 * t, 1.0) * (1 - np.clip((t - .45) / .55, 0, 1) ** 1.6 * (1 - taper))
    p = np.stack([middle - side * half[:, None], middle + side * half[:, None]], 1)
    if cup:
        p[:, :, 1] += cup * half[:, None]
    along = unit(np.gradient(middle, axis=0))
    n = np.cross(side, along)
    n = np.where((n * np.array(up)).sum(-1, keepdims=True) < 0, -n, n)
    n = unit(n * (1 - soft) + np.array(up) * soft)
    n = np.repeat(n[:, None], 2, 1) + np.stack([-side, side])[None] * .3
    e = .012
    uv = np.stack([np.stack([np.full(len(t), column / 8 + e), 1 - start - t * (.98 - start)], -1), np.stack([np.full(len(t), (column + 1) / 8 - e), 1 - start - t * (.98 - start)], -1)], 1)
    c = np.zeros((len(t), 2, 4))
    root = np.asarray(colour[0], float), np.asarray(colour[1], float)
    c[..., :3] = (root[0] + (root[1] - root[0]) * t[:, None])[:, None]
    c[..., 3] = (wind[0] + (wind[1] - wind[0]) * t ** 1.3)[:, None]
    m.grid(material, p, uv, c, unit(n), flip=True)


def palm(name, seed, height, lean, trunk, count, reach, pairs, leaflet, rise, colour, kind=0, nuts=False, bark="palm_bark"):
    """Coconut, date and betel palms: every leaflet is a blade of its own near by, whole fronds are pictures further away."""
    counts = []
    for level in ("", "_mid"):
        rng = np.random.default_rng(seed)
        m = Plant()
        t = np.linspace(0, 1, 13 if not level else 6)
        points = np.stack([lean * t ** 1.8, -.3 + (height + .3) * t, .25 * np.sin(t * 3.1) * lean * .3], -1)
        radii = trunk * (1.35 * np.exp(-t * 16) + 1 - .42 * t)
        tube(m, bark, points, radii, 10 if not level else 5, np.array([210, 200, 182.]) * (1 - .25 * t[:, None] ** 6), (2, .8), t ** 2 * 40, .03, seed)
        top = points[-1]
        for i in range(count):
            a = i * 2.39996 + rng.uniform(-.2, .2)
            age = i / count                                         # 0 young and upright, 1 old and hanging
            pitch = math.radians(rise[0] + (rise[1] - rise[0]) * age ** .85 + rng.uniform(-6, 6))
            size = reach * rng.uniform(.88, 1.08) * (.72 + .28 * min(1, age * 3))
            heading = np.array([math.cos(a), 0, math.sin(a)])
            fall = .16 + .5 * age ** .7
            s = np.linspace(0, 1, 9 if not level else 5)
            rib = top + (0, .1, 0) + heading * (np.cos(pitch) * s * size * (1 - .12 * s * s))[:, None] + np.array([0, 1, 0]) * ((np.sin(pitch) * s - fall * s ** 2.1) * size)[:, None]
            tint = np.array(colour[0]) * (1 - age) + np.array(colour[1]) * age
            dry = age > .9 and rng.random() < .8
            tint = np.array([170, 142, 92.]) if dry else tint * rng.uniform(.86, 1.1)
            ways = unit(np.gradient(rib, axis=0))
            across = unit(np.cross(heading, (0, 1, 0)))
            if not level:
                tube(m, "blades", rib, np.linspace(.034, .006, len(s)) * reach / 4.4, 4, np.array([222, 226, 150.]), (.1, 9), s * 150 + 30)
                for j in range(pairs):
                    q = .1 + .89 * (j + .5) / pairs
                    k = q * (len(s) - 1)
                    g = min(int(k), len(s) - 2)
                    p, way = rib[g] + (rib[g + 1] - rib[g]) * (k - g), ways[g]
                    long = leaflet[0] * math.sin(math.pi * min(1, q * .8 + .2)) ** .55 * (.9 + .2 * rng.random())
                    for e in (-1, 1):
                        lift = .28 - .55 * age if kind else .12 - .5 * age
                        out = unit(across * e * (1.0 - .55 * q) + way * (.42 + .8 * q) + (0, lift, 0) + rng.normal(0, .06, 3))
                        shade = .62 + .4 * q
                        strip(m, p, out, long * (.5 if dry else 1), leaflet[1], (.34 + .3 * age) * (1.6 if dry else 1), 7 if dry else 5, (tint * shade * .82, tint * shade), (60 + 90 * q, 150 + 105 * q),
                              2, .5 * e, .05, soft=.35)
            else:
                half = (.19 if kind else .245) * size * (.6 if dry else 1)
                p = np.stack([rib - across * half + (0, -.45 * half, 0), rib, rib + across * half + (0, -.45 * half, 0)], 1)
                v = (1 if kind else 0) * .5
                uv = np.stack([np.stack([s * .985, np.full(len(s), v + y)], -1) for y in (.02, .25, .48)], 1)
                n = np.repeat(unit(np.cross(across, ways))[:, None], 3, 1)
                n = unit(np.where(n[..., 1:2] < 0, -n, n) + np.stack([-across, across * 0, across])[None] * .4 + (0, .3, 0))
                c = np.zeros((len(s), 3, 4))
                c[..., :3], c[..., 3] = np.clip(tint * 1.12, 0, 255), (30 + 200 * s)[:, None]
                m.grid("fronds", p, uv, c, n)
        if nuts:
            for i in range(9 if not level else 4):
                a = i * 2.4
                from kit import ball
                b = ball(.14, 1, material="blades", smooth_angle=100, scale=(1, 1.15, 1))
                part = b.parts["blades"]
                pts = np.concatenate(part[0]) + top + (math.cos(a) * .3, -.28 - .1 * (i % 3), math.sin(a) * .3)
                m.add("blades", pts, np.concatenate(part[1]), np.full((len(pts), 2), (.56, .4)), (196, 190, 92, 30))
        counts.append(save(name + level, m))
    counts.append(far(name, m))
    return name, counts, height


def bananas(seed=11):
    """Three stems of different age. The leaves are torn by the wind along their veins."""
    counts = []
    for level in ("", "_mid"):
        rng = np.random.default_rng(seed)
        m = Plant()
        for ox, oz, h, count in ((0, 0, 2.5, 9), (.75, .4, 1.7, 7), (-.55, .62, 1.05, 5)):
            t = np.linspace(0, 1, 6 if not level else 3)
            tube(m, "palm_bark", np.stack([ox + .1 * t * h * .3, -.1 + h * t, oz + 0 * t], -1), .13 * h / 2.5 * (1.15 - .5 * t), 10 if not level else 5, np.array([164, 176, 104.]) * (.75 + .25 * t[:, None]), (1, .9), t * 30)
            for i in range(count):
                a = i * 2.4 + rng.uniform(-.3, .3)
                age = i / count
                size = h * rng.uniform(.82, 1.02) * (.75 if i == 0 else 1)
                pitch = math.radians(78 - 62 * age)
                heading, across = np.array([math.cos(a), 0, math.sin(a)]), np.array([-math.sin(a), 0, math.cos(a)])
                n = 11 if not level else 6
                s = np.linspace(0, 1, n)
                rib = np.array([ox + .03 * h, h * .97, oz]) + heading * (math.cos(pitch) * s * size)[:, None] + np.array([0, 1, 0]) * ((math.sin(pitch) * s - (.2 + .75 * age) * s ** 2.2) * size)[:, None]
                wide = .3 * h / 2.5 * np.sin(np.clip(.06 + .97 * s, 0, 1) * math.pi) ** .52 * np.clip(s * 9, .05, 1)
                tint = np.array([200, 214, 150.]) * rng.uniform(.82, 1.08) * (1 - .12 * age)
                if age > .8:
                    tint = np.array([206, 186, 120.])
                for e in (-1, 1):
                    cuts = {int(k) for k in rng.integers(2, n - 1, 3 if age > .3 else 1)} if not level else set()
                    start = 0
                    for end in sorted(cuts) + [n - 1]:              # each piece between two tears hangs in its own way
                        if end <= start:
                            continue
                        k = np.arange(start, end + 1)
                        hang = rng.uniform(.1, .55) + .3 * age
                        steps = np.linspace(0, 1, 4 if not level else 2)
                        p = np.stack([rib[k] + (across * e * (wide[k] * q * math.cos(hang * q))[:, None]) - np.array([0, 1, 0]) * (wide[k] * q * math.sin(hang * q + .12) * 1.0)[:, None] for q in steps], 1)
                        if end < n - 1:
                            p[-1, 1:] += (rib[end - 1] - rib[end]) * .16
                        uv = np.stack([np.stack([s[k], np.full(len(k), .5 + e * q * .485)], -1) for q in steps], 1)
                        c = np.zeros((len(k), len(steps), 4))
                        c[..., :3] = np.clip(tint, 0, 255)
                        c[..., 3] = 40 + 160 * s[k][:, None] * (.4 + .6 * steps[None])
                        normal = np.repeat(unit(np.cross(np.gradient(rib, axis=0)[k], across * e))[:, None], len(steps), 1)
                        normal = unit(np.where(normal[..., 1:2] < 0, -normal, normal) + across * e * steps[None, :, None] * .35)
                        m.grid("banana", p, uv, c, normal, flip=e > 0)
                        start = end
        for ox, oz, h, a in ((0, 0, 2.3, .6), (0, 0, 2.15, 2.9), (0, 0, 2.0, 4.6), (.75, .4, 1.5, 1.7), (.75, .4, 1.4, 5.3)):
            heading, across = np.array([math.cos(a), 0, math.sin(a)]), np.array([-math.sin(a), 0, math.cos(a)])
            s = np.linspace(0, 1, 7 if not level else 3)
            long = h * .8
            rib = np.array([ox, h, oz]) + heading * (.1 + .26 * np.sin(s * 2.0) * (1 - .55 * s))[:, None] + np.array([0, 1, 0]) * (.06 * np.sin(s * 3) - long * s ** 1.15)[:, None]
            q = np.linspace(-1, 1, 5 if not level else 3)
            wide = .15 * np.sin(np.clip(.1 + .85 * s, 0, 1) * math.pi) ** .7
            p = rib[:, None] + across * (q[None] * wide[:, None] * (1 + .25 * np.sin(s * 23 + a))[:, None])[..., None] - heading * (np.abs(q)[None] * wide[:, None] * .55)[..., None]
            uv = np.stack([np.repeat(s[:, None], len(q), 1), np.repeat((.5 + q * .48)[None], len(s), 0)], -1)
            c = np.zeros(p.shape[:2] + (4,))
            c[..., :3] = np.array([232, 176, 128.]) * rng.uniform(.62, .9)
            c[..., 3] = (60 + 150 * s)[:, None]
            n_ = unit(np.repeat(heading[None], len(s), 0))[:, None] + across * (q * .7)[None, :, None]
            m.grid("banana", p, uv, c, unit(n_), flip=False)
        counts.append(save("banana" + level, m))
    counts.append(far("banana", m))
    return "banana", counts, 4.4


def bamboo(name, seed, culms, high):
    counts = []
    for level in ("", "_mid"):
        rng = np.random.default_rng(seed)
        m = Plant()
        spots = []
        for i in range(culms):
            a, d = i * 2.4, .13 * math.sqrt(i) * 1.15
            x, z = math.cos(a) * d + rng.normal(0, .06), math.sin(a) * d + rng.normal(0, .06)
            h = high * rng.uniform(.62, 1.05)
            heading = a + rng.normal(0, .5)
            lean = h * (.1 + .3 * (d / 1.4) + rng.uniform(0, .13))
            t = np.linspace(0, 1, 12 if not level else 6)
            bow = lean * (t * .35 + t ** 3.4 * .95)
            p = np.stack([x + math.cos(heading) * bow, -.1 + h * (t - .1 * t ** 5), z + math.sin(heading) * bow], -1)
            r = .046 * rng.uniform(.75, 1.15) * (1 - .82 * t ** 1.5)
            old = rng.random()
            # A clump has fresh, ripe and old brown stems.
            tint = np.array([204, 226, 160.]) if old < .3 else np.array([222, 220, 140.]) if old < .72 else np.array([232, 178, 104.])
            tint = tint * rng.uniform(.82, 1.04)
            tube(m, "bamboo", p, r, 7 if not level else 3, np.clip(tint * (.55 + .45 * np.clip(t * 3, 0, 1)[:, None]), 0, 255), (1, 2.6), t ** 2 * 95)
            spots.append((p, h))
        crown = np.array([0, high * .74, 0])
        for p, h in spots:
            for j in range(13 if not level else 4):
                q = rng.uniform(.36, 1)
                k = q * (len(p) - 1)
                g = min(int(k), len(p) - 2)
                at = p[g] + (p[g + 1] - p[g]) * (k - g)
                a = rng.uniform(0, TAU)
                up = unit((math.cos(a), rng.uniform(-.1, .75), math.sin(a)))
                face = unit(np.cross(up, unit(rng.normal(size=3))))
                size = (rng.uniform(.85, 1.35) if not level else rng.uniform(1.8, 2.4)) * (1.1 - .3 * q)
                tint = np.clip(np.array([236, 240, 214]) * rng.uniform(.6, 1.02) * (.62 + .42 * q), 0, 255)
                card(m, "twig_bamboo", at, up * size, face * size * .5, rng.integers(2) + (2 if level else 0), tint, 235, crown, soft=.55)
        counts.append(save(name + level, m))
    counts.append(far(name, m))
    return name, counts, high


def shrubs(name, seed, leaf, size, count, colour, high):
    """A bush without a trunk: twigs in all directions out of the ground."""
    counts = []
    for level, share, scale in (("", 1, 1.), ("_mid", .28, 1.75), ("_far", .09, 2.5)):
        rng = np.random.default_rng(seed)
        m = Plant()
        for i in range(max(3, round(count * share))):
            a, d = i * 2.4 + rng.uniform(-.4, .4), rng.random() ** .5
            foot = np.array([math.cos(a) * d * high * .42, high * rng.uniform(-.08, .34) * (1 - d * .8), math.sin(a) * d * high * .42])
            up = unit((math.cos(a) * d * 1.1 + rng.normal(0, .25), rng.uniform(.45, 1.1), math.sin(a) * d * 1.1 + rng.normal(0, .25)))
            face = unit(np.cross(up, unit(rng.normal(size=3))))
            s = size * scale * rng.uniform(.75, 1.2)
            tint = np.clip(np.array(colour) * rng.uniform(.74, 1.1) * (.6 + .4 * np.clip((foot[1] + up[1] * s * .5) / high, 0, 1)), 0, 255)
            card(m, leaf, foot, up * s, face * s * .5, rng.integers(2) + (2 if level else 0), tint, 215, np.array([0, -.1 * high, 0]), soft=.55)
        counts.append(save(name + level, m))
    return name, counts, high


def patch(name, seed, width, hills, blades_each, length, wide, columns, colour, lean, droop, rows=False, far_tile=None, far_cards=8, segments=3, extra=None):
    """A square of grass or crop: single blades near by, crossed pictures of tufts further away."""
    counts = []
    for level, share in (("", 1), ("_mid", .3), ("_far", 0)):
        rng = np.random.default_rng(seed)
        m = Plant()
        if share:
            n = max(1, round(hills ** .5)) if rows else 0
            total = n * n if rows else round(hills * (1 if not level else .55))
            for i in range(total):
                if rows:
                    x, z = ((i % n + .5) / n - .5) * width + rng.normal(0, .018), ((i // n + .5) / n - .5) * width + rng.normal(0, .018)
                else:
                    a, d = rng.uniform(0, TAU), rng.random() ** .55 * width / 2
                    x, z = math.cos(a) * d, math.sin(a) * d
                tall = rng.uniform(.68, 1.12) * (1 if rows else 1 - .35 * math.hypot(x, z) / width * 2)
                for j in range(max(2, round(blades_each * (1 if not level else .42)))):
                    a = rng.uniform(0, TAU)
                    tilt = abs(rng.normal(0, lean)) + .04
                    way = (math.cos(a) * tilt, 1, math.sin(a) * tilt)
                    base = np.array(colour[0]) * rng.uniform(.8, 1.1), np.array(colour[1]) * rng.uniform(.82, 1.14)
                    column = int(rng.choice(columns))
                    shade_ = rng.random()
                    base = base[0], base[1] * (1 - .16 * shade_ * np.array([.1, .55, 1.])) * (.9 + .16 * rng.random())
                    if not rows and rng.random() < .09:              # dry ones, and ends that turn yellow
                        column, base = 7, (np.array([170, 160, 120.]), np.array([225, 205, 160.]))
                    elif rng.random() < .16:
                        base = base[0], np.array([246, 226, 150.]) * rng.uniform(.8, 1)
                    strip(m, (x + math.cos(a) * .02, -.03, z + math.sin(a) * .02), way, length * tall * rng.uniform(.6, 1.05), wide * (1 if not level else 2.1), droop * rng.uniform(.3, 1.5), column,
                          tuple(np.clip(c, 0, 255) for c in base), (0, 235), segments if not level else 2, a, up=(-math.sin(a), 0, math.cos(a)), soft=0)
            if extra and not level:
                extra(m, rng)
        else:
            for i in range(far_cards):
                a = i * math.pi * .618
                x, z = rng.uniform(-.38, .38) * width, rng.uniform(-.38, .38) * width
                side = np.array([math.cos(a), 0, math.sin(a)])
                s = width * .3
                card(m, "tufts", (x, -.04, z), np.array([0, length * 1.02, 0]), side * s, far_tile, np.array(colour[1]) * 1.02, 200, None, 0, tiles=(2, 2))
        # Blades of grass take the light of the sky, not that of their thin side.
        for part in m.parts.values():
            part[1][:] = [unit(np.concatenate(part[1]) * .45 + (0, .9, 0))]
        counts.append(save(name + level, m))
    return name, counts, length


# August: wet, young, bright. Root, middle, tip in sRGB; the last one is dry.
YOUNG = [((62, 78, 42), (96, 138, 56), (142, 178, 90)), ((68, 84, 44), (108, 146, 60), (158, 186, 98)), ((56, 76, 44), (82, 126, 56), (126, 164, 84))]
DRY = ((104, 92, 58), (156, 144, 84), (194, 178, 112))
PADDY = [((84, 104, 48), (124, 168, 54), (176, 206, 84)), ((78, 100, 46), (112, 160, 52), (164, 198, 80)), ((90, 108, 50), (136, 174, 60), (188, 210, 96))]


def blades(m, rng, places, height, wide, segments, lean, curl, greens, dry=.05, stiff=1.):
    """Many bent blades at once. places: x, z and a factor for the height of each one."""
    x, z, tall = np.asarray(places, float).T
    n = len(x)
    turn, angle = rng.uniform(0, TAU, n), rng.uniform(*lean, n)
    way, side = np.stack([np.sin(turn), 0 * turn, np.cos(turn)], 1), np.stack([np.cos(turn), 0 * turn, -np.sin(turn)], 1)
    bend = rng.uniform(*curl, n) / segments
    h, w = height * tall * rng.uniform(.55, 1.2, n), wide * rng.uniform(.7, 1.3, n)
    tones = np.array(greens + [DRY], float)[np.where(rng.random(n) < dry, len(greens), rng.integers(len(greens), size=n))] * rng.uniform(.86, 1.12, n)[:, None, None]
    p, rings = np.stack([x, 0 * x - .025, z], 1), []
    up = np.array([0, 1., 0])
    for k in range(segments + 1):
        t = k / segments
        normal = -way * np.cos(angle)[:, None] + up * np.sin(angle)[:, None]
        half = w * (1 - t ** 2.2) * .5
        tone = (tones[:, 0] * (1 - 2 * t) + tones[:, 1] * 2 * t) if t < .5 else (tones[:, 1] * (2 - 2 * t) + tones[:, 2] * (2 * t - 1))
        c = np.concatenate([np.clip(tone, 0, 255), np.full((n, 1), 255 * t ** stiff)], 1)
        rings.append([(p + side * (half * e)[:, None], unit(normal + side * e * .75), c) for e in (-1, 1)])
        p = p + (way * np.sin(angle)[:, None] + up * np.cos(angle)[:, None]) * (h / segments)[:, None]
        angle = angle + bend
    corners = []
    for k in range(segments):
        (a, b), (c, d) = rings[k], rings[k + 1]
        corners += [a, b, d] + ([a, d, c] if k + 1 < segments else [])
    m.add("grass_blades", *(np.stack([v[j] for v in corners], 1).reshape(-1, 3) for j in (0, 1)), None, np.stack([v[2] for v in corners], 1).reshape(-1, 4))


def sward(name, seed, width, hills, each, height, wide, segments, lean, curl, greens, tile, cards_=7, rows=False, spreading=.05, dry=.05):
    """A square of grass or crop as single blades, then fewer and wider ones, then cards with a picture."""
    counts = []
    for level, share, broad in (("", 1, 1), ("_mid", .4, 2.0), ("_far", 0, 0)):
        rng = np.random.default_rng(seed)
        m = Plant()
        if share:
            if rows:
                n = round(hills ** .5)
                i = np.arange(n * n)
                x, z = ((i % n + .5) / n - .5) * width + rng.normal(0, .015, n * n), ((i // n + .5) / n - .5) * width + rng.normal(0, .015, n * n)
                tall = rng.uniform(.8, 1.15, n * n)
            else:
                a, d = rng.uniform(0, TAU, hills), rng.random(hills) ** .52 * width / 2
                x, z = np.cos(a) * d, np.sin(a) * d
                tall = rng.uniform(.6, 1.15, hills) * (1.08 - .5 * d / width)
            k = max(2, round(each * share))
            a, d = rng.uniform(0, TAU, (k, len(x))), rng.random((k, len(x))) ** .5 * spreading
            spots = np.stack([(x + np.cos(a) * d).ravel(), (z + np.sin(a) * d).ravel(), np.repeat(tall[None], k, 0).ravel()], 1)
            blades(m, rng, spots, height, wide * broad, max(1, segments - (1 if level else 0)), lean, curl, greens, dry)
        else:
            for i in range(cards_):
                a = i * math.pi * .618
                x, z = rng.uniform(-.36, .36, 2) * width
                card(m, "tufts", (x, -.04, z), np.array([0, height * 1.12, 0]), np.array([math.cos(a), 0, math.sin(a)]) * width * .34, tile, (238, 246, 214), 210, None, 0, tiles=(2, 2))
            for part in m.parts.values():
                part[1][:] = [unit(np.concatenate(part[1]) * .45 + (0, .9, 0))]
        counts.append(save(name + level, m))
    return name, counts, height


def crop_jute(seed=31):
    """Jute stands close and as tall as a man and a half: thin stalks, leaves only above."""
    counts = []
    for level, stalks in (("", 26), ("_mid", 12), ("_far", 0)):
        rng = np.random.default_rng(seed)
        m = Plant()
        for i in range(stalks):
            x, z = rng.uniform(-.9, .9, 2)
            h = rng.uniform(1.9, 2.6)
            a = rng.uniform(0, TAU)
            t = np.linspace(0, 1, 5 if not level else 3)
            p = np.stack([x + math.cos(a) * .16 * t ** 2, -.05 + h * t, z + math.sin(a) * .16 * t ** 2], -1)
            tube(m, "blades", p, .0085 * (1.3 - t), 3, np.array([188, 196, 128.]) * (.5 + .5 * t[:, None]), (.1, 3), t ** 1.5 * 200)
            for j in range(5 if not level else 2):
                q = rng.uniform(.45, 1)
                at = np.array([x + math.cos(a) * .16 * q ** 2, h * q, z + math.sin(a) * .16 * q ** 2])
                b = rng.uniform(0, TAU)
                up = unit((math.cos(b) * .8, .55, math.sin(b) * .8))
                s = rng.uniform(.42, .62) * (1 if not level else 1.6)
                tint = np.array([206, 224, 160]) * rng.uniform(.6, 1.0) * (.45 + .55 * q)
                card(m, "twig_jute", at, up * s, unit(np.cross(up, unit(rng.normal(size=3)))) * s * .5, rng.integers(2) + (2 if level else 0), tint, 235, np.array([0, .9, 0]), soft=.5)
        if not stalks:
            for i in range(5):
                a = i * 1.94
                x, z = rng.uniform(-.6, .6, 2)
                card(m, "twig_jute", (x, .35, z), np.array([0, 2.0, 0]), np.array([math.cos(a), 0, math.sin(a)]) * .95, 2 + i % 2, (150, 172, 120), 200, np.array([0, .6, 0]), 0, soft=.5)
        counts.append(save("jute" + level, m))
    return "jute", counts, 2.6


def flat_leaf(m, centre, way, size, tile, colour, tilt, wind, rings=2, dish=0.):
    """A leaf of pads.png that lies or stands: foot at `centre`, pointing to `way` (angle), raised by `tilt`."""
    heading = np.array([math.cos(way) * math.cos(tilt), math.sin(tilt), math.sin(way) * math.cos(tilt)])
    across = np.array([-math.sin(way), 0, math.cos(way)])
    u, v = np.meshgrid(np.linspace(-1, 1, 3), np.linspace(0, 1, rings + 1))
    normal = unit(np.cross(across, heading))
    normal = normal if normal[1] >= 0 else -normal
    p = np.asarray(centre, float) + heading * (v * size)[..., None] + across * (u * size * .5)[..., None] + normal * (dish * size * (u ** 2 * .6 + (v - .5) ** 2))[..., None]
    u0, v0 = tile % 2 / 2, tile // 2 / 2
    uv = np.stack([u0 + .25 + u * .245, v0 + .497 - v * .494], -1)
    c = np.zeros(u.shape + (4,))
    c[..., :3], c[..., 3] = colour, wind * v
    n = unit(np.repeat(np.repeat(normal[None, None], v.shape[0], 0), 3, 1) - dish * across * u[..., None] * 1.5)
    m.grid("pads", p, uv, c, n, flip=True)


def hyacinth(seed=41):
    """Water hyacinth drifts in thick mats, with pale flowers."""
    counts = []
    for level, plants in (("", 15), ("_mid", 13), ("_far", 12)):
        rng = np.random.default_rng(seed)
        m = Plant()
        for i in range(plants):
            a, d = rng.uniform(0, TAU), rng.random() ** .6 * .85
            x, z = math.cos(a) * d, math.sin(a) * d
            leaves = 8 if not level else 4 if level == "_mid" else 2
            for j in range(leaves):
                b = j * 2.4 + rng.uniform(-.2, .2)
                size = rng.uniform(.1, .17) * (1 if not level else 1.5 if level == "_mid" else 2.4)
                out = .05 + .05 * rng.random()
                tint = np.clip(np.array([200, 226, 160]) * rng.uniform(.72, 1.12), 0, 255)
                foot = (x + math.cos(b) * out, .03 + .07 * rng.random(), z + math.sin(b) * out)
                if not level:
                    tube(m, "blades", [(x, -.02, z), (x + math.cos(b) * out * .6, .03, z + math.sin(b) * out * .6), foot], [.009, .013, .006], 3, np.array([190, 214, 130.]), (.1, 1), [0, 20, 40])
                flat_leaf(m, foot, b, size, 0, tint, rng.uniform(.15, .85), 40, 2, .22)
            if i % 4 == 0 and level != "_far":
                for j in range(5 if not level else 2):
                    flat_leaf(m, (x, .12 + .025 * j, z), j * 2.4, .055, 3, (214, 196, 250), .7, 60, 1, .1)
        counts.append(save("hyacinth" + level, m))
    return "hyacinth", counts, .3


def lilies(seed=43):
    counts = []
    for level, plants in (("", 9), ("_mid", 9), ("_far", 7)):
        rng = np.random.default_rng(seed)
        m = Plant()
        for i in range(plants):
            x, z = rng.uniform(-1.1, 1.1, 2)
            size = rng.uniform(.26, .46)
            b = rng.uniform(0, TAU)
            tint = np.clip(np.array([206, 220, 170]) * rng.uniform(.75, 1.08) * (1, .96 + .08 * rng.random(), 1), 0, 255)
            flat_leaf(m, (x - math.cos(b) * size / 2, .008 + .003 * i, z - math.sin(b) * size / 2), b, size, 1, tint, .01, 0, 2 if not level else 1, .05 if not level else 0)
            if i % 3 == 0 and level != "_far":
                h = rng.uniform(.06, .14)
                for j in range(9 if not level else 4):
                    flat_leaf(m, (x + .12, h, z), j * 2.4, .1, 3, (255, 232, 246), .35 + .5 * (j / 9), 30, 1, .2)
                tube(m, "blades", [(x + .12, -.05, z), (x + .12, h, z)], [.007, .006], 3, np.array([150, 160, 96.]), (.1, 1), [0, 30])
        counts.append(save("lilies" + level, m))
    return "lilies", counts, .15


def taro(seed=47):
    """Kochu, the taro of every damp corner: large hearts on long stalks."""
    counts = []
    for level, leaves in (("", 11), ("_mid", 8), ("_far", 6)):
        rng = np.random.default_rng(seed)
        m = Plant()
        for i in range(leaves):
            a = i * 2.4 + rng.uniform(-.2, .2)
            h, d = rng.uniform(.32, .78), rng.uniform(.12, .42)
            head = np.array([math.cos(a) * d, h, math.sin(a) * d])
            if not level:
                tube(m, "blades", [(math.cos(a) * .03, -.03, math.sin(a) * .03), head * (.55, .62, .55), head], [.013, .01, .006], 4, np.array([176, 200, 130.]), (.1, 1), [0, 60, 120])
            size = rng.uniform(.26, .44)
            tint = np.clip(np.array([200, 222, 172]) * rng.uniform(.7, 1.1), 0, 255)
            flat_leaf(m, head - np.array([math.cos(a), 0, math.sin(a)]) * size * .22, a, size, 2, tint, -rng.uniform(.3, .85), 200, 2 if not level else 1, .16)
        counts.append(save("taro" + level, m))
    return "taro", counts, .8


def build(only=()):
    def wanted(name):
        return not only or name in only
    jobs = {
        "mango": lambda: tree("mango", 7, 1.9, [(0, 5.2, 0, 3.0, .78), (1.9, 4.5, .9, 2.0, .8), (-1.8, 4.6, 1.0, 2.0, .8), (.2, 4.4, -2.1, 2.0, .8)], .31, None, "bark_brown_02",
                              (1.05, 760, 12, .012), (1.75, 230, 6, .035), "twig_mango", points=760, climb=90, bark_colour=(250, 244, 228)),
        "mango_b": lambda: tree("mango_b", 17, 1.6, [(-.5, 4.6, 0, 2.6, .85), (1.6, 4.0, -.9, 1.8, .85), (-1.9, 4.0, .9, 1.7, .85)], .26, None, "bark_brown_02",
                              (.95, 600, 11, .012), (1.6, 190, 6, .035), "twig_mango", points=620, lean=(.5, -.2), bark_colour=(250, 244, 228)),
        "jackfruit": lambda: tree("jackfruit", 12, 2.6, [(0, 6.3, 0, 2.5, 1.15), (1.3, 5.2, .5, 1.6, 1), (-1.1, 5.4, -.9, 1.6, 1)], .24, None, "bark_willow",
                                  (.95, 560, 11, .012), (1.6, 170, 6, .035), "twig_jack", points=560, bark_colour=(246, 240, 226)),
        "raintree": lambda: tree("raintree", 21, 3.1, [(0, 8.6, 0, 3.6, .5), (3.4, 7.9, 1.2, 2.6, .5), (-3.2, 8.0, 1.4, 2.7, .5), (.6, 8.0, -3.5, 2.7, .5), (-1.5, 7.6, 3.6, 2.3, .5)], .42, None, "bark_willow",
                                 (1.25, 820, 13, .014), (2.2, 240, 7, .045), "twig_fine", points=900, sag=0., droop=.05, bark_colour=(236, 230, 216), climb=120),
        "sapling": lambda: tree("sapling", 33, 1.1, [(0, 2.9, 0, 1.25, 1.1), (.5, 2.3, .4, .8, 1)], .075, None, "bark_willow",
                                (.72, 190, 7, .009), (1.15, 62, 4, .02), "twig_bush", points=240, bark_colour=(240, 234, 220)),
        "coconut": lambda: palm("coconut", 3, 9.4, 1.9, .17, 25, 4.5, 58, (.98, .062), (76, -46), ((214, 226, 150), (190, 204, 128)), nuts=True),
        "coconut_b": lambda: palm("coconut_b", 8, 7.2, -.7, .165, 23, 4.2, 56, (.94, .062), (78, -42), ((214, 226, 150), (196, 206, 128)), nuts=True),
        "date": lambda: palm("date", 5, 4.8, .5, .2, 34, 2.7, 46, (.44, .034), (82, -30), ((176, 196, 158), (168, 182, 140)), 1),
        "betel": lambda: palm("betel", 9, 10.6, .35, .075, 9, 2.0, 34, (.62, .07), (72, -8), ((206, 224, 150), (190, 206, 130))),
        "banana": bananas,
        "bamboo": lambda: bamboo("bamboo", 6, 34, 8.6),
        "bush": lambda: shrubs("bush", 61, "twig_bush", .74, 74, (244, 250, 226), 1.25),
        "scrub": lambda: shrubs("scrub", 62, "twig_mango", .62, 66, (250, 252, 222), 1.0),
        "grass": lambda: sward("grass", 71, 1.75, 30, 11, .4, .0092, 3, (.05, .32), (.15, .85), YOUNG, 0),
        "turf": lambda: sward("turf", 72, 1.25, 84, 5, .17, .0105, 2, (.1, .55), (.2, .9), YOUNG, 0, 7, dry=.1),
        "tall": lambda: sward("tall", 73, 1.5, 22, 12, 1.05, .0125, 4, (.03, .3), (.2, 1.0), YOUNG, 3, 6, spreading=.09, dry=.12),
        "reeds": lambda: patch("reeds", 74, 1.4, 24, 8, 1.7, .02, (2, 5, 6), ((140, 138, 98), (222, 232, 180)), .13, .2, far_tile=2, far_cards=6, segments=4),
        "rice": lambda: sward("rice", 75, 2.0, 64, 12, .56, .0085, 3, (.03, .24), (.12, .7), PADDY, 1, 9, True, .035, .02),
        "jute": crop_jute, "hyacinth": hyacinth, "lilies": lilies, "taro": taro,
    }
    for name, job in jobs.items():
        if wanted(name):
            print(*job(), flush=True)
            finish(name in COVER)
    from views import atlas
    atlas()


if __name__ == "__main__":
    import sys
    build(sys.argv[1:])
