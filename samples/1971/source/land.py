"""The land: height, what covers it, and its meshes. Fields, dykes, ditches, banks, paths and yards from layout.py.

One picture of heights (about 14 cm for each pixel) is made first; everything else reads it: the mesh, the mask of the
material, the mesh for physics, and the places of plants and houses.
"""
from functools import lru_cache
from pathlib import Path
import hashlib
import math

import numpy as np
from PIL import Image

from geometry import ROOT, Mesh, Node, write_glb
from layout import BOUNDS, BUILDINGS, CANAL, FIELDS, LAMPS, LILY, POND, ROADS, SANDBAGS, WALK, WATER, YARDS

N = 2048
X0, X1, Z0, Z1 = BOUNDS
xs = X0 + (np.arange(N) + .5) / N * (X1 - X0)
zs = Z0 + (np.arange(N) + .5) / N * (Z1 - Z0)


def step(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return a + (b - a) * t


@lru_cache(None)
def lattice(seed):
    return np.random.default_rng(seed).random((256, 256))


def noise(x, z, size, seed=0, octaves=1):
    """Smooth random numbers from 0 to 1 with hills about `size` metres wide."""
    total, weight = 0, 0
    for o in range(octaves):
        table = lattice(seed * 31 + o)
        u, v = x / size * 2 ** o + 37.7 * o + 500, z / size * 2 ** o + 11.3 * o + 500
        i, j = np.floor(u).astype(int), np.floor(v).astype(int)
        s, t = u - i, v - j
        s, t = s * s * (3 - 2 * s), t * t * (3 - 2 * t)
        a = mix(table[i & 255, j & 255], table[i + 1 & 255, j & 255], s)
        b = mix(table[i & 255, j + 1 & 255], table[i + 1 & 255, j + 1 & 255], s)
        total, weight = total + mix(a, b, t) * .5 ** o, weight + .5 ** o
    return total / weight


def to_line(x, z, points):
    """Distance to a line of points, and the way along it."""
    best, along, way = np.full(np.broadcast(x, z).shape, 1e9), np.zeros(np.broadcast(x, z).shape), 0.
    for (ax, az), (bx, bz) in zip(points, points[1:]):
        length = math.hypot(bx - ax, bz - az)
        dx, dz = (bx - ax) / length, (bz - az) / length
        t = np.clip((x - ax) * dx + (z - az) * dz, 0, length)
        d = np.hypot(x - ax - dx * t, z - az - dz * t)
        closer = d < best
        best, along = np.where(closer, d, best), np.where(closer, way + t, along)
        way += length
    return best, along


def to_box(x, z, box, turn=0):
    """Distance to a rectangle (x, z, width, depth); negative inside."""
    cx, cz, w, d = box
    a = math.radians(turn)
    u, v = (x - cx) * math.cos(a) - (z - cz) * math.sin(a), (x - cx) * math.sin(a) + (z - cz) * math.cos(a)
    p, q = np.abs(u) - w / 2, np.abs(v) - d / 2
    return np.hypot(np.maximum(p, 0), np.maximum(q, 0)) + np.minimum(np.maximum(p, q), 0)


@lru_cache(None)
def ground():
    """The pictures of the land, from the cache when neither this file nor the plan has changed."""
    code = hashlib.sha256(Path(__file__).read_bytes() + Path(__file__).with_name("layout.py").read_bytes()).hexdigest()[:16]
    path = ROOT.parents[1] / "build" / "1971-cache" / f"land-{code}.npz"
    if path.exists():
        return dict(np.load(path))
    result = survey()
    path.parent.mkdir(parents=True, exist_ok=True)
    for old in path.parent.glob("land-*.npz"):
        old.unlink()
    np.savez(path, **result)
    return result


def survey():
    """Pictures over the land: height, the four kinds of ground, puddles, and what grows where."""
    x, z = np.meshgrid(xs, zs)
    wide, fine = noise(x, z, 23, 1, 3), noise(x, z, 3.1, 2, 3)
    wobble = (noise(x, z, 9, 3, 2) - .5) * 1.7 + (noise(x, z, 1.3, 4, 2) - .5) * .7        # edges that no ruler drew

    houses = np.full(x.shape, 1e9)
    for name, bx, bz, turn, w, d in BUILDINGS:
        houses = np.minimum(houses, to_box(x, z, (bx, bz, w, d), turn))
    yards = np.full(x.shape, 1e9)
    for box in YARDS:
        yards = np.minimum(yards, to_box(x, z, box))
    for name, bx, bz, turn, w, d in BUILDINGS:
        if name in ("hut", "home"):                                  # the yard is in front of the door
            a = math.radians(turn)
            yards = np.minimum(yards, to_box(x, z, (bx + math.sin(a) * (d / 2 + 1.9), bz + math.cos(a) * (d / 2 + 1.9), w + 1.4, 4.6), turn))

    carts, along, feet, rail = np.full(x.shape, 1e9), np.zeros(x.shape), np.full(x.shape, 1e9), np.full(x.shape, 1e9)
    for kind, points, width in ROADS:
        d, way = to_line(x, z, points)
        if kind == "cart":
            closer = d - width / 2 < carts
            carts, along = np.where(closer, d - width / 2, carts), np.where(closer, way, along)
        elif kind == "foot":
            feet = np.minimum(feet, d - width / 2)
        else:
            rail = np.minimum(rail, d - width / 2)
    road = np.minimum(carts, rail)

    # Wild ground: low hummocks, a little below the paths; the places of houses are heaped up.
    h = -.17 + .2 * (wide - .5) + .07 * (fine - .5)
    h = mix(h, .015 + .03 * (fine - .5), step(3.6, .4, houses + wobble * .4))
    h = mix(h, .0 + .02 * (fine - .5), step(1.2, -.3, yards + wobble * .3))

    # Flooded plots with dykes between them.
    rice, jute, dyke = np.zeros(x.shape), np.zeros(x.shape), np.zeros(x.shape)
    keep = np.minimum.reduce([houses - 4.2, yards - 1.2, road - 1.3, feet - .5])
    lx, lz, lr, ls = LILY
    keep = np.minimum(keep, (np.hypot((x - lx) / lr, (z - lz) / ls) - 1) * 8 - 2.2)
    for i, (kind, x0, x1, z0, z1, size) in enumerate(FIELDS):
        u = x + (noise(x, z, 31, 40 + i) - .5) * 7
        v = z + (noise(x, z, 31, 60 + i) - .5) * 7
        inside = np.minimum(-to_box(x, z, ((x0 + x1) / 2, (z0 + z1) / 2, x1 - x0, z1 - z0)), keep) + wobble * .25
        columns = max(1, round((x1 - x0) / size))
        column = np.floor((u - x0) / (x1 - x0) * columns)
        shift = np.sin(column * 12.9898 + i) * .5 * size * .8
        rows = max(1, round((z1 - z0) / (size * .8)))
        a = np.abs((((u - x0) / (x1 - x0) * columns + .5) % 1) - .5) * (x1 - x0) / columns
        b = np.abs((((v - z0 + shift) / (z1 - z0) * rows + .5) % 1) - .5) * (z1 - z0) / rows
        line = np.minimum(np.minimum(a, b), inside) + wobble * .07                    # from the middle of the nearest dyke
        plot = step(.28, .95, line)
        if kind == "rice":
            h = np.where(inside > 0, mix(-.13 + .05 * (fine - .5), WATER - .15 + .05 * (fine - .5), plot), h)
            rice = np.maximum(rice, np.where(inside > 0, step(.75, 1.15, line), 0))
            dyke = np.maximum(dyke, np.where(inside > 0, 1 - plot, 0))
        else:
            h = np.where(inside > 0, mix(h, -.2 + .05 * (fine - .5), plot), h)
            jute = np.maximum(jute, np.where(inside > 0, step(.7, 1.1, line), 0))

    # Ditches along the cart roads, where there is no house, no crossing and no other path.
    side = np.exp(-((carts - 1.55) / .62) ** 2) * step(.38, .62, noise(x, z, 27, 9)) * step(1.5, 4, np.minimum(houses - 1.5, yards)) \
        * step(.6, 2, np.minimum(feet, rail - 1.5))
    h = np.minimum(h, mix(h, WATER - .16, np.clip(side * 1.5, 0, 1)))

    # Firm ground below lamps and sandbags that stand beside the way.
    for u, v, *_ in LAMPS + SANDBAGS:
        h = mix(h, np.maximum(h, -.04), step(1.9, .9, np.hypot(x - u, z - v)))

    # The paths: slightly raised, hollow in the middle, two ruts, and places where water stands.
    centre = carts + 2.2
    ruts = np.exp(-((centre + .16 * np.sin(along * .21) - .74 - .1 * np.sin(along * .13 + 2)) / .13) ** 2) * step(.3, .7, noise(x, z, 14, 21) + .1)
    hollows = step(.56, .8, noise(x, z, 2.7, 22, 2)) * step(-.2, -1.0, carts)
    surface = .012 + .03 * (noise(x, z, 6, 23, 2) - .5) - .035 * ruts - .055 * hollows + .012 * (noise(x, z, .5, 24) - .5)
    # Bare mud is narrower than the raised way: grass comes in from both sides, and stands between the ruts in places.
    ridge = step(.42, .12, np.abs(centre)) * step(.5, .68, noise(x, z, 12, 25)) * step(.3, .55, noise(x, z, .9, 26, 2)) * step(.5, 3, yards)
    worn = step(.1, -.95, carts + wobble * .8) * (1 - .85 * ridge)
    h = mix(h, np.where(yards < 0, np.maximum(surface, -.012), surface), step(1.5, -.1, carts + wobble * .3))
    trodden = step(.35, -.25, feet + wobble * .3)
    h = mix(h, np.maximum(h, -.05) - .02 * trodden, step(.8, 0, feet))
    bed = step(1.7, -.2, rail)
    h = mix(h, .05, bed)

    # Water that is deep: the canal under the bridge, its shallow arm with the lilies, the pond, and the river.
    canal = np.full(x.shape, 1e9)
    for (p, pw), (q, qw) in zip(CANAL, CANAL[1:]):
        length = math.hypot(q[0] - p[0], q[1] - p[1])
        t = np.clip(((x - p[0]) * (q[0] - p[0]) + (z - p[1]) * (q[1] - p[1])) / length ** 2, 0, 1)
        canal = np.minimum(canal, np.hypot(x - mix(p[0], q[0], t), z - mix(p[1], q[1], t)) - mix(pw, qw, t))
    canal = np.minimum(canal, (np.hypot((x - lx) / lr, (z - lz) / ls) - 1) * min(lr, ls)) + wobble * .55
    deep = mix(WATER - .42, -2.1, step(-101, -112, z))
    h = np.minimum(h, mix(deep, .1, step(-3.4, 1.0, canal)))
    px, pz, pr, ps = POND
    pond = (np.hypot((x - px) / pr, (z - pz) / ps) - 1) * min(pr, ps) + wobble * .5
    h = np.minimum(h, mix(-2.0, .1, step(-4.6, 1.0, pond)))
    river = z - 49.2 - .8 * np.sin(x * .17) - 1.3 * np.sin(x * .053 + 1) - wobble * .8
    river = np.where(np.abs(x) < 7, mix(z - 49.6 - wobble * .3, river, step(3, 7, np.abs(x))), river)
    h = np.minimum(h, mix(.1, -2.6, np.clip((river + 1.6) / 8, 0, 1) ** .8))
    shore = np.minimum.reduce([canal, pond, -river])                 # small or negative near deep water
    shore = np.minimum(shore, np.minimum(canal, pond))

    wet = step(WATER + .17, WATER + .02, h)
    # Weights: 1 mud (the rest), 2 swept clay, 3 grass, 4 fallen leaves on damp soil.
    clay = step(.5, -.5, yards + wobble * .6)
    crown = step(.46, .7, noise(x, z, 17, 31, 2)) * (1 - rice) * (1 - jute)
    bare = np.clip(np.maximum.reduce([worn, trodden * .9, bed, wet, clay]), 0, 1)
    patches = step(.3, .52, noise(x, z, 2.1, 33, 3) + .25 * (1 - step(0, 2.5, carts)))
    grass = (1 - bare) * mix(.45, 1, patches) * (1 - rice) * (1 - .75 * jute) * (1 - .8 * crown)
    leaves = (1 - bare) * (1 - rice) * np.clip(crown + .5 * jute, 0, 1)
    clay = clay * (1 - .75 * worn * (yards > -.6)) * (1 - wet)
    puddle = np.clip(.25 * step(1, -.2, carts) + hollows + .7 * ruts, 0, 1) * (1 - .85 * step(.6, -.6, yards)) + .15 * step(-.12, -.2, h)
    puddle = np.clip(puddle * step(.9, 2, houses), 0, 1) * step(-.02, .15, h - WATER)

    keys = dict(h=h, clay=clay, grass=grass, leaves=leaves, puddle=puddle, rice=rice, jute=jute, dyke=dyke, houses=houses, yards=yards,
                road=road, feet=feet, shore=shore, crown=crown, wet=wet, rail=rail, carts=carts, wide=wide, river=river)
    return {k: v.astype(np.float32) for k, v in keys.items()}


def at(name, x, z):
    """Value of one of the pictures at a place, between its pixels."""
    a = ground()[name]
    u = np.clip((np.asarray(x, float) - X0) / (X1 - X0) * N - .5, 0, N - 1.001)
    v = np.clip((np.asarray(z, float) - Z0) / (Z1 - Z0) * N - .5, 0, N - 1.001)
    i, j = np.floor(u).astype(int), np.floor(v).astype(int)
    s, t = u - i, v - j
    return mix(mix(a[j, i], a[j, i + 1], s), mix(a[j + 1, i], a[j + 1, i + 1], s), t)


def height(x, z):
    return at("h", x, z)


def shade(x, z):
    """Darker below trees and along walls, damp near water, and a slow change of colour over the whole land."""
    g = {k: at(k, x, z) for k in ("houses", "crown", "wide", "h")}
    light = 1 - .3 * step(1.1, 0, g["houses"]) - .24 * g["crown"] - .2 * step(WATER + .3, WATER, g["h"]) + .22 * (g["wide"] - .5)
    warm = 1 + .08 * (noise(x, z, 37, 77, 2) - .5)
    return np.clip(np.stack([light * warm, light, light * (2 - warm) * .985], -1) * 236, 0, 255)


def tile(m, x0, z0, size, cell, sides):
    """A square of the land. sides (west, east, north, south): where the neighbour has other cells, the edge hangs down a
    little, which hides the gaps between them."""
    n = round(size / cell)
    west, east, north, south = sides
    a = np.concatenate([[0] * west, np.arange(n + 1), [n] * east]) * cell
    b = np.concatenate([[0] * north, np.arange(n + 1), [n] * south]) * cell
    x, z = np.meshgrid(x0 + a, z0 + b)
    h = height(x, z)
    e = .12
    normal = np.stack([height(x - e, z) - height(x + e, z), np.full(x.shape, 2 * e), height(x, z - e) - height(x, z + e)], -1)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
    rim = np.zeros(x.shape, bool)
    rim[:, :1] |= west
    rim[:, -1:] |= east
    rim[:1] |= north
    rim[-1:] |= south
    p = np.stack([x, h - rim * .09, z], -1)
    uv = np.stack([(x - X0) / (X1 - X0), (z - Z0) / (Z1 - Z0)], -1)
    m.grid("land", p, uv, color=shade(x, z), n=normal, flip=True)


def near(x, z):
    """Close enough to a path that people see it from the ground."""
    return at("carts", x, z) < 34 or at("rail", x, z) < 30


def cell_of(x0, z0, size):
    """Small triangles where people walk and at every edge of water, large ones elsewhere."""
    x, z = np.meshgrid(np.linspace(x0, x0 + size, 9), np.linspace(z0, z0 + size, 9))
    if not (WALK[0] <= x0 < WALK[1] and WALK[2] - 4 <= z0):
        return 2
    h = height(x, z)
    if at("carts", x, z).min() < .5 and at("carts", x, z).max() > -1.9:
        return .25
    if at("yards", x, z).min() < .3 or at("feet", x, z).min() < .3 or np.ptp(h) > .16 and near(x0, z0):
        return .5
    return 1


def meshes():
    nodes = []
    block, size = 32, 4
    cells = {(x, z): cell_of(x, z, size) for x in range(X0, X1, size) for z in range(Z0, Z1, size)
             if height(*np.meshgrid(np.linspace(x, x + size, 5), np.linspace(z, z + size, 5))).max() > -1.9}
    for bx in range(X0, X1, block):
        for bz in range(Z0, Z1, block):
            m = Mesh()
            for x in range(bx, min(bx + block, X1), size):
                for z in range(bz, min(bz + block, Z1), size):
                    if (x, z) in cells:
                        c = cells[x, z]
                        # Blocks change their level of detail by themselves, so their outer edges always hang down.
                        sides = [cells.get(k, c) != c or edge for k, edge in (((x - size, z), x == bx), ((x + size, z), x + size == bx + block),
                                                                               ((x, z - size), z == bz), ((x, z + size), z + size == bz + block))]
                        tile(m, x, z, size, c, sides)
            if m.parts:
                nodes.append(Node(f"land_{bx}_{bz}", m))
    write_glb(ROOT / "models" / "land.glb", nodes)
    # The same form in cells of 1 metre for physics.
    x, z = np.meshgrid(np.arange(WALK[0] - 4, WALK[1] + 5.), np.arange(WALK[2] - 4, WALK[3] + 3.))
    m = Mesh()
    m.grid("land", np.stack([x, height(x, z), z], -1), flip=True)
    write_glb(ROOT / "models" / "floor.glb", m)
    return nodes


def mask():
    g = ground()
    a = np.stack([g["clay"], g["grass"], g["leaves"], g["puddle"]], -1)
    a = np.uint8(np.round(np.clip(a, 0, 1) * 15) * 17)               # 16 steps are enough, the layers mix by their height
    Image.fromarray(a, "RGBA").save(ROOT / "images" / "land_mask.png", optimize=True)


def preview(path):
    """A map of the land for the eye: heights shaded from the west, water, and the kinds of ground."""
    g = ground()
    c = np.full(g["h"].shape + (3,), (104., 88, 66))
    for name, colour in (("clay", (176, 148, 108)), ("grass", (92, 118, 52)), ("leaves", (92, 78, 40)), ("rice", (120, 160, 60)), ("jute", (60, 92, 40))):
        c = mix(c, np.array(colour, float), g[name][..., None])
    c = mix(c, np.array((60., 90, 110)), (g["h"] < WATER)[..., None] * .7)
    c = mix(c, np.array((190., 210, 230)), g["puddle"][..., None] * .6)
    slope = np.gradient(g["h"], axis=1) * 260 / 14
    c = c * np.clip(1 + slope, .5, 1.6)[..., None]
    c[g["houses"] < 0] = (150, 60, 40)
    Image.fromarray(np.uint8(np.clip(c, 0, 255))).save(path)


if __name__ == "__main__":
    import sys
    if len(sys.argv) > 1:
        preview(sys.argv[1])
    else:
        mask()
        print(sum(n.mesh.triangles() for n in meshes()), "triangles")
