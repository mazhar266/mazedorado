"""Height and colour of the land at any place, made from the road: near it the land is as high as the road, further
away hills rise, except where the rice grows. A stream crosses at the ford."""
import numpy as np

import road

P = road.points()                          # s, x, y, z, yaw, curvature
S, X, Y, Z = P[:, 0], P[:, 1], P[:, 2], P[:, 3]
YAW = np.radians(P[:, 4])
MINUS_X, PLUS_X, MINUS_Z, PLUS_Z = -300.0, 300.0, -1164.0, 1164.0
WATER = 2.44                               # height of the stream; the road at the ford lies at 2.2
RICE_WATER = 10.12            # and of the rice fields; the road lies at 11
WET_FIELDS = 9.95


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


_lattice = np.random.default_rng(3).random((256, 256))


def value_noise(x, y):
    ix, iy = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = x - ix, y - iy
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a, b = _lattice[ix % 256, iy % 256], _lattice[(ix + 1) % 256, iy % 256]
    c, d = _lattice[ix % 256, (iy + 1) % 256], _lattice[(ix + 1) % 256, (iy + 1) % 256]
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy


def fbm(x, y, octaves=4):
    """About 0 to 1."""
    total, amount = np.zeros(np.shape(x)), 0.5
    for _ in range(octaves):
        total = total + amount * value_noise(x, y)
        x, y, amount = x * 2.03 + 17.1, y * 2.03 + 9.3, amount / 2
    return total / 0.94


def nearest(x, z):
    """Distance to the middle of the road (positive on the left side) and the metre there."""
    shape = np.shape(x)
    x, z = np.ravel(x), np.ravel(z)
    index = np.zeros(len(x), dtype=int)
    for a in range(0, len(x), 4000):
        d = (x[a:a + 4000, None] - X[None, ::4]) ** 2 + (z[a:a + 4000, None] - Z[None, ::4]) ** 2
        index[a:a + 4000] = d.argmin(1) * 4
    best, at = np.full(len(x), 1e18), index.copy()
    for k in range(-4, 5):
        j = np.clip(index + k, 0, len(P) - 1)
        d = (x - X[j]) ** 2 + (z - Z[j]) ** 2
        better = d < best
        best, at = np.where(better, d, best), np.where(better, j, at)
    dx, dz = x - X[at], z - Z[at]
    left = -np.cos(YAW[at]) * dx + np.sin(YAW[at]) * dz
    along = -np.sin(YAW[at]) * dx - np.cos(YAW[at]) * dz
    side = np.where(np.abs(along) < 0.6, left, np.sign(left) * np.sqrt(best))
    return side.reshape(shape), (S[at] + np.clip(along, -0.25, 0.25)).reshape(shape)


# The stream: through the ford, across the way of the road.
_k = int((road.FORD[0] + road.FORD[1]) / 2 / road.STEP)
_ax, _az = -np.cos(YAW[_k]), np.sin(YAW[_k])           # to the left of the road
_t = np.arange(-420, 421, 2.0)
_bend = step(14, 90, np.abs(_t)) * (26 * np.sin(_t * 0.021) + 9 * np.sin(_t * 0.057 + 1))
STREAM = np.stack([X[_k] + _ax * _t - _az * _bend, Z[_k] + _az * _t + _ax * _bend], 1)


def stream_distance(x, z):
    shape = np.shape(x)
    x, z = np.ravel(x), np.ravel(z)
    best = np.full(len(x), 1e9)
    for a in range(0, len(x), 20000):
        d = (x[a:a + 20000, None] - STREAM[None, :, 0]) ** 2 + (z[a:a + 20000, None] - STREAM[None, :, 1]) ** 2
        best[a:a + 20000] = np.sqrt(d.min(1))
    return best.reshape(shape)


def rice(x, z, side, s):
    """1 in the rice fields."""
    return step(road.RICE[0] - 12, road.RICE[0] + 14, s) * step(road.RICE[1] + 12, road.RICE[1] - 14, s) * step(135, 118, np.abs(side))


def height(x, z, side=None, s=None):
    if side is None:
        side, s = nearest(x, z)
    d = np.abs(side)
    shape = np.shape(x)
    fx, fz, fd = np.ravel(x), np.ravel(z), np.ravel(d)
    ky, kx, kz = Y[::16], X[::16], Z[::16]
    around = np.zeros(len(fx))
    for a in range(0, len(fx), 8000):
        q = (fx[a:a + 8000, None] - kx) ** 2 + (fz[a:a + 8000, None] - kz) ** 2 + 30
        w = 1 / q ** 1.7
        around[a:a + 8000] = (w * ky).sum(1) / w.sum(1)
    around = around.reshape(shape)
    here = np.interp(np.ravel(s), S, Y).reshape(shape)
    base = here + (around - here) * step(6, 40, d)
    wide = fbm(x * 0.0115 + 5, z * 0.0115 + 8, 4)
    forest = step(700, 800, s) * step(1500, 1400, s)
    open_part = step(road.VILLAGE - 60, road.VILLAGE + 40, s)
    hills = (wide - 0.36) * (30 + 26 * forest - 18 * open_part) * step(8, 90, d) + step(60, 150, d) * (6 + 8 * forest)
    small = (fbm(x * 0.09, z * 0.09, 3) - 0.5) * 1.5 * step(6, 22, d) + (fbm(x * 0.35 + 3, z * 0.35, 2) - 0.5) * 0.3 * step(5.5, 9, d)
    h = base + hills + small
    fields = rice(x, z, side, s)
    h = h * (1 - fields) + fields * (WET_FIELDS + (here - WET_FIELDS) * step(8.2, 5.6, d))
    w = stream_distance(x, z)
    bed = WATER - 0.75 + 0.5 * step(2, 7, w) * fbm(x * 0.2, z * 0.2, 2) + np.maximum(w - 6.5, 0) * 0.32
    cut = np.minimum(h, bed)
    return h + (cut - h) * step(5.5, 10, d)


def surface(x, z, side, s, h, slope):
    """Colour relative to the picture of the grass."""
    patch, fine = fbm(x * 0.02 + 40, z * 0.02, 4)[..., None], fbm(x * 0.13, z * 0.13 + 70, 3)[..., None]
    c = np.array([176, 206, 150]) * (1 - patch) + np.array([232, 226, 170]) * patch
    c = c * (0.72 + 0.5 * fine)
    forest = (step(745, 800, s) * step(1450, 1390, s) * step(5, 14, np.abs(side)))[..., None]
    c = c * (1 - forest) + np.array([150, 134, 96]) * (0.7 + 0.5 * fine) * forest
    yard = (step(road.VILLAGE + 5, road.VILLAGE + 40, s) * step(38, 16, np.abs(side)) * step(0.35, 0.6, fine[..., 0]))[..., None]
    c = c * (1 - yard) + np.array([255, 214, 170]) * 0.9 * yard
    soil = np.maximum(step(0.55, 0.9, slope), step(9.5, 7.0, stream_distance(x, z)) * step(5, 8, np.abs(side)))[..., None]
    c = c * (1 - soil) + np.array([214, 146, 112]) * (0.75 + 0.4 * fine) * soil
    fields = (rice(x, z, side, s) * step(5.8, 8, np.abs(side)))[..., None]
    c = c * (1 - fields) + np.array([150, 128, 104]) * fields
    return np.clip(c, 0, 255)
