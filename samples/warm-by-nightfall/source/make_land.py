"""Makes the land of the level. The other scripts ask `ground(x, z)` for its height.

The way is a chain of flat places: circles, and strips between them that can go up. Around them the mountain rises
(or falls) with a steep slope that nobody can climb.
"""
import math
import os

import numpy as np

from shapes import Mesh, Node, write_glb

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "models")

CIRCLES = [  # x, z, radius, height
    (0, 0, 13.5, 0),          # the yard of the stove house
    (0, -23, 5.0, 0),         # the brook, near side
    (1, -49, 8.5, 0),         # and far side
    (25, -68, 15.0, 3),       # the saw mill
    (-10, -103, 10.8, 15),    # the terrace with the mirrors
    (-10, -135, 16.0, 19),    # the square of the clock tower
]
STRIPS = [  # x, z, height, x, z, height, radius
    (0, -11, 0, 0, -22, 0, 3.6),
    (-7, -24, 0, 9.5, -24.5, 0, 3.6),
    (-4, -44, 0, 8.5, -44, 0, 3.6),
    (5, -53, 0, 15.5, -61.5, 3, 3.1),
    (35, -62, 3, 41.5, -57.5, 3, 2.7),
    (35, -82.8, 13, 28.5, -86, 13, 2.3),
    (21.6, -88.6, 13, 10, -91, 13, 2.2),
    (3.2, -92.2, 13, -3, -93.8, 14, 2.4),
    (-3, -93.8, 14, -7, -98, 15, 2.7),
    (-18, -98, 15, -22.5, -95.5, 15, 2.3),
    (-10, -113.2, 15, -10, -119.2, 19, 3.6),
    (3.5, -141, 19, 9, -144, 19, 2.6),
]
GAPS = [((28.5, -86), (21.6, -88.6)), ((10, -91), (3.2, -92.2))]

BROOK = -1.7  # height of the water


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def noise(x, z, size, seed):
    rng = np.random.default_rng(seed)
    table = rng.uniform(-1, 1, (256, 256))
    x, z = np.asarray(x) / size + 128, np.asarray(z) / size + 128
    ix, iz = np.floor(x).astype(int), np.floor(z).astype(int)
    fx, fz = x - ix, z - iz
    fx, fz = fx * fx * (3 - 2 * fx), fz * fz * (3 - 2 * fz)
    at = lambda i, k: table[(ix + i) % 256, (iz + k) % 256]
    return (at(0, 0) * (1 - fx) + at(1, 0) * fx) * (1 - fz) + (at(0, 1) * (1 - fx) + at(1, 1) * fx) * fz


def brook_line(x):
    return -34 + 2.5 * np.sin(np.asarray(x) * 0.06)


def mountain(x, z):
    """The land without the way."""
    x, z = np.asarray(x, float), np.asarray(z, float)
    south = np.interp(-z, [-420, -160, -80, -35, -16, 20, 50, 80, 110, 420], [-60, -48, -26, -4, 3.0, 3.6, 6.2, 6.8, 9, 40])
    north = np.interp(-z, [70, 100, 125, 155, 200, 300, 420], [25, 23.5, 27, 36, 58, 120, 170])
    ledge = np.interp(x, [-60, -30, -21, -3, 10, 21.6, 28.5, 35, 60], [-84, -91, -92.5, -94, -91.2, -88.8, -86.2, -83, -76])
    h = south + (north - south) * smooth(-1.2, 1.6, ledge - z)
    centre = np.interp(-z, [0, 50, 68, 90, 105, 135], [0, 2, 22, 12, -10, -10])
    away = np.abs(x - centre)
    side = np.clip(away - 24, 0, None)
    rise = np.interp(-z, [-200, -40, 0, 420], [0.05, 0.22, 0.45, 0.45])
    h = h + side * rise * (1 + 0.3 * noise(x, z, 60, 3))
    far = smooth(20, 90, away)
    h = h + noise(x, z, 9, 1) * 1.3 + noise(x, z, 4, 2) * 0.5 + noise(x, z, 34, 4) * (1.5 + 10 * far) + noise(x, z, 90, 5) * 26 * smooth(60, 200, away + np.abs(z + 60) * 0.4)
    return h


def places(x, z):
    """Signed distance to each flat place, and its height there."""
    for cx, cz, r, h in CIRCLES:
        yield np.hypot(x - cx, z - cz) - r, np.full_like(x, h, dtype=float)
    for ax, az, ah, bx, bz, bh, r in STRIPS:
        dx, dz = bx - ax, bz - az
        t = np.clip(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz), 0, 1)
        yield np.hypot(x - ax - t * dx, z - az - t * dz) - r, ah + (bh - ah) * t


def way_distance(x, z):
    x, z = np.asarray(x, float), np.asarray(z, float)
    return np.min([d for d, _ in places(x, z)], axis=0)


def ground(x, z):
    x, z = np.asarray(x, float), np.asarray(z, float)
    m = mountain(x, z)
    total, weights = np.zeros_like(m), np.zeros_like(m)
    for d, h in places(x, z):
        out = np.clip(d, 0, None)
        steep = 3.2
        value = h + np.clip(m - h, -steep * out, steep * out)
        w = 1.0 / (out ** 4 + 1e-5)
        total += value * w
        weights += w
    h = total / weights
    # Far from the way only the mountain counts.
    near = smooth(10, 22, way_distance(x, z))
    h = h * (1 - near) + m * near
    d = np.abs(z - brook_line(x))
    # No edge between the way and the brook.
    h = np.where((d < 9) & (np.abs(x - 1) < 11), np.minimum(h, 0), h)
    h = np.minimum(h, -4.6 + np.clip(d - 5.1, 0, None) * 3.6 + np.clip(np.abs(x) - 60, 0, None) * 2)
    for (ax, az), (bx, bz) in GAPS:
        dx, dz = bx - ax, bz - az
        n = math.hypot(dx, dz)
        along = ((x - ax) * dx + (z - az) * dz) / n
        across = (x - ax) * dz / n - (z - az) * dx / n  # positive to the north
        inside = (along > 1.7) & (along < n - 1.7) & (across > -5) & (across < 3.0)
        h = np.where(inside, np.minimum(h, 5.0), h)
    return h


def triangles(x, z, h):
    p = np.stack([x, h, z], -1)
    a, b, c, d = p[:-1, :-1], p[1:, :-1], p[1:, 1:], p[:-1, 1:]
    # The shorter diagonal gives fewer spikes.
    first = np.linalg.norm(a - c, axis=-1) <= np.linalg.norm(b - d, axis=-1)
    one = np.where(first[..., None, None], np.stack([a, d, c], -2), np.stack([a, d, b], -2))
    two = np.where(first[..., None, None], np.stack([a, c, b], -2), np.stack([b, d, c], -2))
    return np.concatenate([one.reshape(-1, 3, 3), two.reshape(-1, 3, 3)])


def paint(tri, seed, near):
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    n /= np.linalg.norm(n, axis=1, keepdims=True)
    c = tri.mean(1)
    rng = np.random.default_rng(seed)
    snow = np.array((234, 240, 252.0)) + np.outer(noise(c[:, 0], c[:, 2], 7, 8), (8, 6, 3))
    if near:
        way = smooth(1.5, -1.5, way_distance(c[:, 0], c[:, 2]) + 1.6 * noise(c[:, 0], c[:, 2], 3, 9))
        snow = snow + way[:, None] * (np.array((206, 208, 222.0)) - snow)
    layer = 0.5 + 0.5 * np.sin(c[:, 1] * 1.7 + 2 * noise(c[:, 0], c[:, 2], 12, 7))
    rock = np.array((92, 94, 114.0)) + layer[:, None] * np.array((34, 30, 28.0))
    # Darker in the gorge.
    rock = rock * (0.6 + 0.4 * smooth(-5, 1, c[:, 1]))[:, None]
    white = smooth(0.66, 0.78, n[:, 1] + rng.uniform(-0.05, 0.05, len(n)))
    if near:  # small steps on the way are snow too
        white = np.maximum(white, smooth(0.0, -0.8, way_distance(c[:, 0], c[:, 2])) * smooth(0.45, 0.65, n[:, 1]))
    color = rock + white[:, None] * (snow - rock)
    color = color * (1 + rng.uniform(-0.022, 0.022, len(n)))[:, None]
    return np.clip(np.repeat(color, 3, 0), 0, 255), white


X0, X1, Z0, Z1 = -62, 76, -178, 34


def land():
    x, z = np.meshgrid(np.arange(X0, X1 + 1.0), np.arange(Z0, Z1 + 1.0), indexing="ij")
    rng = np.random.default_rng(1)
    h = ground(x, z)
    # Loosen the grid where nobody walks.
    loose = smooth(0.8, 3, way_distance(x, z))
    x2, z2 = x + rng.uniform(-0.28, 0.28, x.shape) * loose, z + rng.uniform(-0.28, 0.28, x.shape) * loose
    h = np.where(loose > 0, ground(x2, z2), h)
    tri = triangles(x2, z2, h)
    colors, _ = paint(tri, 2, True)
    # In tiles, so that only those in the picture, or near a light with shadows, are drawn.
    colors, tile, nodes = colors.reshape(-1, 3, 3), 27.0, []
    where = np.floor((tri.mean(1)[:, (0, 2)] - (X0, Z0)) / tile).astype(int)
    for i, k in np.unique(where, axis=0):
        here = (where == (i, k)).all(1)
        nodes.append(Node("land_%d_%d" % (i, k), Mesh().add("snow", tri[here].reshape(-1, 3), colors[here].reshape(-1, 3))))
    write_glb(os.path.join(OUT, "land.glb"), nodes)

    step = 9.0
    x, z = np.meshgrid(np.arange(-420, 421, step), np.arange(-430, 330, step), indexing="ij")
    x2, z2 = x + rng.uniform(-2.5, 2.5, x.shape), z + rng.uniform(-2.5, 2.5, x.shape)
    h = mountain(x2, z2)
    inner = (x2 > X0 + 4) & (x2 < X1 - 4) & (z2 > Z0 + 4) & (z2 < Z1 - 4)
    edge = (x2 > X0 - 9) & (x2 < X1 + 9) & (z2 > Z0 - 9) & (z2 < Z1 + 9)
    h = np.where(inner, h - 40, np.where(edge, h - 0.6, h))
    # Peaks around everything.
    away = np.hypot(x2 - 5, z2 + 60)
    h = h + smooth(190, 380, away) * (12 + 50 * np.abs(noise(x2, z2, 70, 11))) * smooth(230, 60, z2)
    tri = triangles(x2, z2, h)
    keep = ~((tri[:, :, 0] > X0 + 12) & (tri[:, :, 0] < X1 - 12) & (tri[:, :, 2] > Z0 + 12) & (tri[:, :, 2] < Z1 - 12)).all(1)
    tri = tri[keep]
    m = Mesh()
    colors, _ = paint(tri, 3, False)
    m.add("snow", tri.reshape(-1, 3), colors)
    write_glb(os.path.join(OUT, "far_land.glb"), [Node("far_land", m)])


if __name__ == "__main__":
    land()
    for name in ("land", "far_land"):
        print(name, "%.2f MB" % (os.path.getsize(os.path.join(OUT, name + ".glb")) / 1e6))
