"""Meshes, painting over UVs and the writer of .glb files for the cast."""
import json
import struct
import numpy as np
from PIL import Image


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def triangles(quads):
    """Two triangles for each quad (n, 4); a quad that repeats its last corner gives one."""
    a, b = quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]
    return np.concatenate([a, b[quads[:, 2] != quads[:, 3]]])


def normals(points, tris):
    p = points[tris]
    n = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    out = np.zeros_like(points)
    for i in range(3): np.add.at(out, tris[:, i], n)
    return unit(out)


def edges_of(tris):
    e = np.sort(np.concatenate([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]]), axis=1)
    return np.unique(e, axis=0)


def neighbours(tris, count):
    """Pairs in both directions, for smoothing with np.add.at."""
    e = edges_of(tris)
    e = np.concatenate([e, e[:, ::-1]])
    return e, np.maximum(np.bincount(e[:, 0], minlength=count), 1)


def smooth(values, tris, steps=1, amount=.5, hold=None):
    e, n = neighbours(tris, len(values))
    v = values.astype(float).copy()
    shape = (-1,) + (1,) * (v.ndim - 1)
    for _ in range(steps):
        s = np.zeros_like(v)
        np.add.at(s, e[:, 0], v[e[:, 1]])
        w = amount if hold is None else amount * (1 - hold).reshape(shape)
        v += (s / n.reshape(shape) - v) * w
    return v


class Part:
    """Triangles with one material. `at` says which point of the welded mesh each vertex came from."""

    def __init__(self, material, points, faces, uv, uvfaces, weights, normal=None, color=None, groups=None):
        t, u = triangles(faces), triangles(uvfaces)
        self.material = material
        n = normals(points, t) if normal is None else normal
        key = t.astype(np.int64) * (len(uv) + 1) + u
        keys, inverse = np.unique(key, return_inverse=True)
        self.at, uvat = (keys // (len(uv) + 1)).astype(int), (keys % (len(uv) + 1)).astype(int)
        self.tris = inverse.reshape(-1, 3)
        self.p, self.n, self.uv, self.w = points[self.at].astype(float), n[self.at], uv[uvat].astype(float), weights[self.at]
        self.color = None if color is None else color[self.at]
        self.t = None

    def tangents(self):
        """One tangent for each vertex; w is the side of the bitangent, which points to the top of the picture."""
        p, uv = self.p[self.tris], self.uv[self.tris]
        a, b = p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]
        s, t = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
        det = s[:, 0] * t[:, 1] - s[:, 1] * t[:, 0]
        r = np.where(np.abs(det) > 1e-14, 1 / np.where(np.abs(det) > 1e-14, det, 1), 0)[:, None]
        tx = unit((a * t[:, 1:2] - b * s[:, 1:2]) * r)
        up = -unit((b * s[:, 0:1] - a * t[:, 0:1]) * r)
        area = np.linalg.norm(np.cross(a, b), axis=1, keepdims=True)
        T, B = np.zeros_like(self.p), np.zeros_like(self.p)
        for i in range(3):
            np.add.at(T, self.tris[:, i], tx * area)
            np.add.at(B, self.tris[:, i], up * area)
        T = unit(T - self.n * (T * self.n).sum(1, keepdims=True))
        side = np.where((np.cross(self.n, T) * B).sum(1) < 0, -1., 1.)
        bad = np.linalg.norm(T, axis=1) < .5
        if bad.any(): T[bad] = unit(np.cross(self.n[bad], np.array([.3, .9, .2])))
        self.t = np.concatenate([T, side[:, None]], axis=1)
        return self.t


# --- Painting over UVs: rows from top to bottom, uv (0, 0) is the top left corner ----------------------------------

class Paint:
    """For each pixel of a picture: the triangle that covers it and where in that triangle it lies."""

    def __init__(self, uv, tris, width, height=None):
        height = height or width
        self.size = (height, width)
        c = uv[tris] * [width, height] - .5
        lo = np.maximum(np.ceil(c.min(1) - .01), 0).astype(int)
        hi = np.minimum(np.floor(c.max(1) + .01), [width - 1, height - 1]).astype(int)
        wh = np.maximum(hi - lo + 1, 0)
        count = wh[:, 0] * wh[:, 1]
        self.tri = np.full(height * width, -1, np.int32)
        self.bary = np.zeros((height * width, 3), np.float32)
        first = 0
        ends = np.cumsum(count)
        while first < len(tris):
            last = max(np.searchsorted(ends, (ends[first - 1] if first else 0) + 4_000_000), first + 1)
            n = count[first:last]
            t = np.repeat(np.arange(first, last), n)
            k = np.arange(n.sum()) - np.repeat(np.cumsum(n) - n, n)
            x, y = lo[t, 0] + k % np.maximum(wh[t, 0], 1), lo[t, 1] + k // np.maximum(wh[t, 0], 1)
            a, b, q = c[t, 0], c[t, 1], c[t, 2]
            det = (b[:, 0] - a[:, 0]) * (q[:, 1] - a[:, 1]) - (b[:, 1] - a[:, 1]) * (q[:, 0] - a[:, 0])
            det = np.where(np.abs(det) < 1e-12, 1e-12, det)
            v = ((x - a[:, 0]) * (q[:, 1] - a[:, 1]) - (y - a[:, 1]) * (q[:, 0] - a[:, 0])) / det
            w = ((b[:, 0] - a[:, 0]) * (y - a[:, 1]) - (b[:, 1] - a[:, 1]) * (x - a[:, 0])) / det
            inside = (v >= -1e-4) & (w >= -1e-4) & (v + w <= 1.0001)
            at = (y * width + x)[inside]
            self.tri[at] = t[inside]
            self.bary[at] = np.stack([1 - v - w, v, w], 1)[inside]
            first = last
        self.at = np.nonzero(self.tri >= 0)[0]
        self.corners = tris[self.tri[self.at]]
        self.share = self.bary[self.at]
        del self.bary

    def value(self, per_vertex):
        """Values of the covered pixels, mixed from the corners."""
        v = per_vertex[self.corners]
        return np.einsum("ij,ij...->i...", self.share, v)

    def picture(self, values, around=0., grow=16):
        """Values of covered pixels as a picture (h, w, channels), spread over the borders."""
        values = values if values.ndim > 1 else values[:, None]
        h, w = self.size
        out = np.full((h * w, values.shape[1]), around, np.float32)
        out[self.at] = values
        full = np.zeros(h * w, bool)
        full[self.at] = True
        return spread(out.reshape(h, w, -1), full.reshape(h, w), grow)


def spread(img, full, steps):
    img, full = img.copy(), full.copy()
    for _ in range(steps):
        if full.all(): break
        s, n = np.zeros_like(img), np.zeros(full.shape, np.float32)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (-1, -1), (1, -1), (-1, 1)):
            f = np.roll(full, (dy, dx), (0, 1))
            s += np.roll(img, (dy, dx), (0, 1)) * f[..., None]
            n += f
        new = ~full & (n > 0)
        img[new] = s[new] / n[new][:, None]
        full |= new
    return img


def sample(img, uv):
    """Bilinear, with repeat. uv (0, 0) is the top left corner."""
    h, w = img.shape[:2]
    x, y = uv[:, 0] * w - .5, uv[:, 1] * h - .5
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = (x - x0)[:, None], (y - y0)[:, None]
    g = lambda a, b: img[b % h, a % w].reshape(len(x), -1)
    return (g(x0, y0) * (1 - fx) + g(x0 + 1, y0) * fx) * (1 - fy) + (g(x0, y0 + 1) * (1 - fx) + g(x0 + 1, y0 + 1) * fx) * fy


def blur(img, radius):
    """Three box filters, close to a Gauss filter. Borders repeat."""
    r = max(int(round(radius)), 0)
    if r == 0: return img
    out = img.astype(np.float32)
    for axis in (0, 1):
        r = max(min(int(round(radius)), out.shape[axis] // 2 - 1), 1)
        for _ in range(3):
            pad = [(0, 0)] * out.ndim
            pad[axis] = (r + 1, r)
            c = np.cumsum(np.pad(out, pad, mode="edge"), axis=axis, dtype=np.float64)
            n = c.shape[axis]
            out = ((np.take(c, np.arange(2 * r + 1, n), axis) - np.take(c, np.arange(0, n - 2 * r - 1), axis)) / (2 * r + 1)).astype(np.float32)
    return out


def noise(shape, cell, rng, octaves=4, fall=.5):
    """Smooth noise from about -1 to 1 that repeats at the borders; `cell` is the size of the largest spots in pixels."""
    h, w = shape
    out, total, a = np.zeros(shape, np.float32), 0, 1.
    for _ in range(octaves):
        gh, gw = max(int(round(h / cell)), 2), max(int(round(w / cell)), 2)
        g = rng.uniform(-1, 1, (gh, gw)).astype(np.float32)
        y, x = np.arange(h) * gh / h, np.arange(w) * gw / w
        y0, x0 = y.astype(int), x.astype(int)
        s = lambda t: t * t * (3 - 2 * t)
        fy, fx = s(y - y0)[:, None], s(x - x0)[None, :]
        y1, x1 = (y0 + 1) % gh, (x0 + 1) % gw
        out += a * ((g[y0][:, x0] * (1 - fx) + g[y0][:, x1] * fx) * (1 - fy) + (g[y1][:, x0] * (1 - fx) + g[y1][:, x1] * fx) * fy)
        total += a
        a *= fall
        cell /= 2
        if cell < 1.5: break
    return out / total * 1.6


def height_to_normal(h, strength):
    """Tangent space normals, green up. `strength` is the height of 1 in pixels."""
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * .5 * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * .5 * strength
    return unit(np.stack([-dx, dy, np.ones_like(h)], -1))


def add_normals(a, b):
    """Puts the fine normals b on top of a."""
    return unit(np.concatenate([a[..., :2] / np.maximum(a[..., 2:], .2) + b[..., :2] / np.maximum(b[..., 2:], .2), np.ones_like(a[..., 2:])], -1))


def save_image(path, img, quality=90, half=False):
    """Colours or data from 0 to 1. A fourth channel makes it a PNG. `half`: shadow and roughness need no fine picture."""
    if half: img = (img[::2, ::2] + img[1::2, ::2] + img[::2, 1::2] + img[1::2, 1::2]) / 4
    a = (np.clip(img, 0, 1) * 255 + .5).astype(np.uint8)
    if a.ndim == 3 and a.shape[2] == 1: a = a[..., 0]
    path.parent.mkdir(exist_ok=True)
    if a.ndim == 3 and a.shape[2] == 4: Image.fromarray(a).save(path.with_suffix(".png"), optimize=True)
    else: Image.fromarray(a).save(path.with_suffix(".jpg"), quality=quality, subsampling=0, optimize=True)


def save_normals(path, n, quality=92):
    save_image(path, n * .5 + .5, quality)


def load_image(path, mode="RGB"):
    return np.asarray(Image.open(path).convert(mode)).astype(np.float32) / 255


# --- UV islands ----------------------------------------------------------------------------------------------------

def islands(tris, count):
    """A number for each vertex: the connected piece that it belongs to."""
    label = np.arange(count)
    e = edges_of(tris)
    while True:
        low = np.minimum(label[e[:, 0]], label[e[:, 1]])
        new = label.copy()
        np.minimum.at(new, e[:, 0], low)
        np.minimum.at(new, e[:, 1], low)
        new = new[new]
        if (new == label).all(): break
        label = new
    return np.unique(label, return_inverse=True)[1]


def pack(uv, label, scale, width=1., height=1., gap=.006, turn=True):
    """Puts the islands next to each other in rows. `scale`: size of each island relative to the others."""
    n = label.max() + 1
    lo, hi = np.full((n, 2), 9e9), np.full((n, 2), -9e9)
    np.minimum.at(lo, label, uv)
    np.maximum.at(hi, label, uv)
    size = (hi - lo) * np.asarray(scale)[:, None]
    turned = (size[:, 0] > size[:, 1]) & turn  # upright islands fill rows better
    size[turned] = size[turned][:, ::-1]
    order = np.argsort(-size[:, 1])

    def place(k):
        x = y = row = gap
        row = 0
        at = np.zeros((n, 2))
        for i in order:
            w, h = size[i] * k
            if x + w + gap > width: x, y, row = gap, y + row + gap, 0
            at[i] = x, y
            x += w + gap
            row = max(row, h)
        return at, y + row + gap <= height and (size[:, 0] * k + 2 * gap).max() <= width

    low, high = 0., 50.
    for _ in range(40):
        mid = (low + high) / 2
        if place(mid)[1]: low = mid
        else: high = mid
    at, _ = place(low)
    q = (uv - lo[label]) * np.asarray(scale)[label][:, None] * low
    t = turned[label]
    full = (hi - lo) * np.asarray(scale)[:, None] * low
    q[t] = np.stack([full[label][t][:, 1] - q[t][:, 1], q[t][:, 0]], 1)
    return (at[label] + q) / [width, height]


# --- Closest points ------------------------------------------------------------------------------------------------

def nearest(points, cloud, chunk=2048):
    """Index of the closest point of the cloud, and the distance."""
    c = cloud.astype(np.float32)
    cc = (c * c).sum(1)
    at, d = np.zeros(len(points), int), np.zeros(len(points))
    for i in range(0, len(points), chunk):
        p = points[i:i + chunk].astype(np.float32)
        s = cc[None] - 2 * p @ c.T
        k = s.argmin(1)
        at[i:i + chunk] = k
        d[i:i + chunk] = np.linalg.norm(points[i:i + chunk] - cloud[k], axis=1)
    return at, d


def closest_on_triangles(p, a, b, c):
    """Shares of the corners of the closest place on each triangle; all arrays have equal length."""
    ab, ac, ap = b - a, c - a, p - a
    dot = lambda x, y: (x * y).sum(-1)
    d1, d2 = dot(ab, ap), dot(ac, ap)
    bp, cp = p - b, p - c
    d3, d4, d5, d6 = dot(ab, bp), dot(ac, bp), dot(ab, cp), dot(ac, cp)
    va, vb, vc = d3 * d6 - d5 * d4, d5 * d2 - d1 * d6, d1 * d4 - d3 * d2
    safe = lambda x: np.where(np.abs(x) < 1e-18, 1e-18, x)
    den = safe(va + vb + vc)
    out = np.stack([va / den, vb / den, vc / den], -1)
    e = np.clip((d4 - d3) / safe((d4 - d3) + (d5 - d6)), 0, 1)
    put = lambda m, x, y, z: out.__setitem__(m, np.stack(np.broadcast_arrays(x, y, z), -1)[m])
    put((va <= 0) & (d4 - d3 >= 0) & (d5 - d6 >= 0), 0 * e, 1 - e, e)
    e = np.clip(d2 / safe(d2 - d6), 0, 1)
    put((vb <= 0) & (d2 >= 0) & (d6 <= 0), 1 - e, 0 * e, e)
    e = np.clip(d1 / safe(d1 - d3), 0, 1)
    put((vc <= 0) & (d1 >= 0) & (d3 <= 0), 1 - e, e, 0 * e)
    put((d6 >= 0) & (d5 <= d6), 0 * e, 0 * e, 1 + 0 * e)
    put((d3 >= 0) & (d4 <= d3), 0 * e, 1 + 0 * e, 0 * e)
    put((d1 <= 0) & (d2 <= 0), 1 + 0 * e, 0 * e, 0 * e)
    return out


class Surface:
    """Closest places on a mesh, found through its closest points."""

    def __init__(self, points, tris):
        self.p, self.tris = points, tris
        self.n = normals(points, tris)
        self.used = np.unique(tris)
        around = [[] for _ in range(len(points))]
        for i, t in enumerate(tris):
            for k in t: around[k].append(i)
        m = max(len(a) for a in around)
        self.around = np.array([(a + [a[0]] * (m - len(a))) if a else [0] * m for a in around])

    def find(self, q):
        """Triangle, shares of its corners, place, and the distance along the smooth normal (below 0: inside)."""
        k = self.used[nearest(q, self.p[self.used])[0]]
        best, tri, share = np.full(len(q), 9e9), np.zeros(len(q), int), np.zeros((len(q), 3))
        for j in range(self.around.shape[1]):
            t = self.around[k, j]
            c = self.tris[t]
            s = closest_on_triangles(q, self.p[c[:, 0]], self.p[c[:, 1]], self.p[c[:, 2]])
            d = np.linalg.norm((self.p[c] * s[:, :, None]).sum(1) - q, axis=1)
            m = d < best
            best[m], tri[m], share[m] = d[m], t[m], s[m]
        c = self.tris[tri]
        place = (self.p[c] * share[:, :, None]).sum(1)
        n = unit((self.n[c] * share[:, :, None]).sum(1))
        return tri, share, place, n, ((q - place) * n).sum(1)

    def take(self, values, tri, share):
        return np.einsum("ij,ij...->i...", share, values[self.tris[tri]])


# --- Files ---------------------------------------------------------------------------------------------------------

def strongest(w, count=4):
    """The strongest joints of each vertex and their shares."""
    w = np.maximum(w, 0)
    j = np.argsort(-w, axis=1)[:, :count]
    s = np.take_along_axis(w, j, 1)
    s[s < .004] = 0
    s[:, 0] = np.maximum(s[:, 0], 1e-6)
    s = s / np.maximum(s.sum(1, keepdims=True), 1e-9)
    j[s == 0] = 0
    return j, s


# --- Compression: the published format of EXT_meshopt_compression, version 0 for values and 1 for triangles ------------

def pack_rows(a):
    """Differences from row to row, byte by byte, in groups of 16 with as few bits as possible."""
    rows = np.ascontiguousarray(a).view("u1").reshape(len(a), -1)
    count, stride = rows.shape
    block = min(8192 // stride, 256) & ~15
    before = np.concatenate([rows[:1], rows[:-1]])
    d = (rows - before).astype("i1").astype(int)
    z = ((d << 1) ^ (d >> 7)).astype("u1")
    out = bytearray(b"\xa0")
    for first in range(0, count, block):
        part = z[first:first + block]
        groups = (len(part) + 15) // 16
        part = np.concatenate([part, np.zeros((groups * 16 - len(part), stride), "u1")]).reshape(groups, 16, stride)
        size = np.stack([np.where((part == 0).all(1), 0, 99), 4 + (part >= 3).sum(1), 8 + (part >= 15).sum(1), np.full((groups, stride), 16)])
        mode = size.argmin(0)
        for k in range(stride):
            m = np.append(mode[:, k], np.zeros(-groups % 4, int)).reshape(-1, 4)
            out += (m[:, 0] | m[:, 1] << 2 | m[:, 2] << 4 | m[:, 3] << 6).astype("u1").tobytes()
            for g in range(groups):
                way, v = mode[g, k], part[g, :, k]
                if way == 0: continue
                if way == 3: out += v.tobytes()
                elif way == 1:
                    q = np.minimum(v, 3).reshape(4, 4)
                    out += (q[:, 0] << 6 | q[:, 1] << 4 | q[:, 2] << 2 | q[:, 3]).astype("u1").tobytes() + v[v >= 3].tobytes()
                else:
                    q = np.minimum(v, 15).reshape(8, 2)
                    out += (q[:, 0] << 4 | q[:, 1]).astype("u1").tobytes() + v[v >= 15].tobytes()
    return bytes(out) + b"\0" * max(32 - stride, 0) + rows[0].tobytes()


PAIRS = [0x00, 0x76, 0x87, 0x56, 0x67, 0x78, 0xa9, 0x86, 0x65, 0x89, 0x68, 0x98, 0x01, 0x69, 0, 0]


def pack_triangles(tris):
    """Triangles as a neighbour of one of the last edges and one of the last corners. Vertices are numbered by first use."""
    codes, data = bytearray(), bytearray()
    edges, points, last, next_ = [(-1, -1)] * 16, [-1] * 16, 0, 0  # newest first

    def number(v):
        nonlocal last
        d = v - last
        d = (d << 1) ^ (d >> 63)
        while d > 127: data.append(d & 127 | 128); d >>= 7
        data.append(d)
        last = v
    for a, b, c in tris.tolist():
        found = None
        for i in range(15):
            e = edges[i]
            if e == (a, b): found = i
            elif e == (b, c): found, a, b, c = i, b, c, a
            elif e == (c, a): found, a, b, c = i, c, a, b
            if found is not None: break
        if found is not None:
            k = points.index(c) if c in points else -1
            if 1 <= k < 13: third = k
            elif c == next_: third, next_ = 0, next_ + 1
            elif c == last - 1: third, last = 13, c
            elif c == last + 1: third, last = 14, c
            else: third = 15
            codes.append(found << 4 | third)
            if third == 15: number(c)
            if third == 0 or third >= 13: points = [c] + points[:15]
            edges = [(a, c), (c, b)] + edges[:14]
            continue
        if b == next_: a, b, c = b, c, a
        elif c == next_: a, b, c = c, a, b
        kb, kc = (points[:14].index(v) + 1 if v in points[:14] else -1 for v in (b, c))
        fa = 0 if a == next_ else 15
        next_ += fa == 0
        if kb > 0: fb = kb
        else:
            fb = 0 if b == next_ else 15
            next_ += fb == 0
        if kc > 0: fc = kc
        else:
            fc = 0 if c == next_ else 15
            next_ += fc == 0
        both = fb << 4 | fc
        if fa == 0 and both in PAIRS[:14]: codes.append(0xf0 | PAIRS.index(both))
        else:
            codes.append(0xfe if fa == 0 else 0xff)
            data.append(both)
        for f, v in ((fa, a), (fb, b), (fc, c)):
            if f == 15: number(v)
        for f, v in ((fa, a), (fb, b), (fc, c)):
            if f in (0, 15): points = [v] + points[:15]
        edges = [(a, c), (c, b), (b, a)] + edges[:13]
    return b"\xe1" + bytes(codes) + bytes(data) + bytes(PAIRS)


def unpack_triangles(raw, count, size):
    n = count // 3
    at, last, next_ = 1 + n, 0, 0
    pairs = raw[-16:]
    edges, points, out = [(-1, -1)] * 16, [-1] * 16, []

    def number():
        nonlocal at, last
        d = shift = 0
        while True:
            v = raw[at]
            at += 1
            d |= (v & 127) << shift
            shift += 7
            if v < 128: break
        last += (d >> 1) ^ -(d & 1)
        return last
    for code in raw[1:1 + n]:
        if code < 0xf0:
            (a, b), k = edges[code >> 4], code & 15
            if k == 0: c, next_ = next_, next_ + 1
            elif k < 13: c = points[k]
            elif k < 15: c = last = last + (1 if k == 14 else -1)
            else: c = number()
            if k == 0 or k >= 13: points = [c] + points[:15]
            edges = [(a, c), (c, b)] + edges[:14]
        else:
            if code < 0xfe: both = pairs[code & 15]
            else: both, at = raw[at], at + 1
            if code >= 0xfe and both == 0: next_ = 0
            ways, tri = (15 if code == 0xff else 0, both >> 4, both & 15), []
            for w in ways:
                if w == 0: tri.append(next_); next_ += 1
                else: tri.append(None if w == 15 else points[w - 1])
            tri = [number() if v is None else v for v in tri]
            for w, v in zip(ways, tri):
                if w in (0, 15): points = [v] + points[:15]
            a, b, c = tri
            edges = [(a, c), (c, b), (b, a)] + edges[:13]
        out += [a, b, c]
    return np.array(out, "<u2" if size == 2 else "<u4").tobytes()


def in_strips(tris, count):
    """Puts triangles next to their neighbours, and numbers the vertices by first use. Gives the triangles and the vertices."""
    side = {}
    rows = tris.tolist()
    for i, t in enumerate(rows):
        for k in range(3): side.setdefault((t[k], t[(k + 1) % 3]), []).append(i)
    done, order = np.zeros(len(rows), bool).tolist(), []
    for start in range(len(rows)):
        wait = [start]
        while wait:
            i = wait.pop()
            if done[i]: continue
            done[i] = True
            order.append(i)
            t = rows[i]
            for k in range(3): wait += [j for j in side.get((t[(k + 1) % 3], t[k]), ()) if not done[j]]
    tris = tris[order]
    used, first = np.unique(tris, return_index=True)
    used = used[np.argsort(first)]
    new = np.zeros(count, int)
    new[used] = np.arange(len(used))
    return new[tris], used


class Glb:
    def __init__(self):
        self.doc = dict(asset=dict(version="2.0"), scene=0, scenes=[dict(nodes=[])], nodes=[], buffers=[{}, {}], bufferViews=[], accessors=[],
                        extensionsUsed=["EXT_meshopt_compression", "KHR_mesh_quantization"], extensionsRequired=["EXT_meshopt_compression", "KHR_mesh_quantization"])
        self.data = bytearray()
        self.long = 0  # length without compression

    def add(self, a, kind, normalized=False, target=None, bounds=False):
        a = np.ascontiguousarray(a)
        code = {"f4": 5126, "u2": 5123, "u4": 5125, "u1": 5121, "i2": 5122}[a.dtype.str[1:]]
        self.data += b"\0" * (-len(self.data) % 4)
        small, stride = None, a.dtype.itemsize * (a.shape[1] if a.ndim > 1 else 1)
        if target == 34963: small, mode = pack_triangles(a.reshape(-1, 3)), "TRIANGLES"
        elif stride % 4 == 0 and len(a) > 15: small, mode = pack_rows(a), "ATTRIBUTES"
        if small and len(small) < a.nbytes * .95:
            self.long += -self.long % 4
            view = dict(buffer=1, byteOffset=self.long, byteLength=a.nbytes)
            self.long += a.nbytes
            view["extensions"] = dict(EXT_meshopt_compression=dict(buffer=0, byteOffset=len(self.data), byteLength=len(small), byteStride=stride, count=len(a), mode=mode))
        else:
            view, small = dict(buffer=0, byteOffset=len(self.data), byteLength=a.nbytes), a.tobytes()
        if target: view["target"] = target
        self.doc["bufferViews"].append(view)
        self.data += small
        info = dict(bufferView=len(self.doc["bufferViews"]) - 1, componentType=code, count=len(a), type=kind)
        if normalized: info["normalized"] = True
        if bounds:
            b = a.reshape(len(a), -1)
            info.update(min=b.min(0).astype(float).tolist(), max=b.max(0).astype(float).tolist())
        self.doc["accessors"].append(info)
        return len(self.doc["accessors"]) - 1

    def skeleton(self, names, parent, head, tail=None):
        """Joints without a turn in the rest pose. `tail`: the ends of the last joints, kept for the builder of the motions."""
        first = len(self.doc["nodes"])
        at = {n: first + i for i, n in enumerate(names)}
        for n in names:
            p = parent[n]
            local = head[n] - (head[p] if p else 0)
            node = dict(name=n, translation=[round(float(a), 6) for a in local])
            if tail and n in tail: node["extras"] = dict(tail=[round(float(a), 5) for a in tail[n]])
            self.doc["nodes"].append(node)
            if p: self.doc["nodes"][at[p]].setdefault("children", []).append(at[n])
            else: self.doc["scenes"][0]["nodes"].append(at[n])
        inverse = np.tile(np.eye(4, dtype=np.float32), (len(names), 1, 1))
        for i, n in enumerate(names): inverse[i, 3, :3] = -head[n]
        self.doc.setdefault("skins", []).append(dict(joints=[at[n] for n in names], skeleton=first,
                                                     inverseBindMatrices=self.add(inverse.reshape(-1, 16), "MAT4")))
        self.joints = at
        return at

    def mesh(self, name, parts, skin=None, node=None):
        prims = []
        for q in parts:
            if q.t is None: q.tangents()
            tris, used = in_strips(q.tris, len(q.p))
            fine = lambda v: np.round(v * 16384) / 16384
            mats = self.doc.setdefault("materials", [])
            if q.material not in [m["name"] for m in mats]: mats.append(dict(name=q.material))
            attributes = dict(POSITION=self.add(fine(q.p[used]).astype("<f4"), "VEC3", bounds=True, target=34962))
            n8 = lambda v: np.concatenate([(np.round(np.clip(v, -1, 1) * 1023) * 32).astype("<i2"), np.zeros((len(v), 4 - v.shape[1]), "<i2")], 1)
            attributes["NORMAL"] = self.stride(n8(q.n[used]), "VEC3")
            attributes["TANGENT"] = self.add((np.round(np.clip(q.t[used], -1, 1) * 1023) * 32).astype("<i2"), "VEC4", True, 34962)
            attributes["TEXCOORD_0"] = self.add(fine(q.uv[used]).astype("<f4"), "VEC2", target=34962)
            if q.color is not None:
                attributes["COLOR_0"] = self.add(np.round(np.clip(q.color[used], 0, 1) * 255).astype("u1"), "VEC4", True, 34962)
            if skin is not None:
                j, s = strongest(q.w[used])
                attributes["JOINTS_0"] = self.add(j.astype("u1"), "VEC4", target=34962)
                s = np.round(s * 255).astype(int) * 257  # fine enough, and short in the file
                s[:, 0] += 65535 - s.sum(1)
                attributes["WEIGHTS_0"] = self.add(s.astype("<u2"), "VEC4", True, 34962)
            index = tris.reshape(-1).astype("<u2" if len(used) < 65536 else "<u4")
            prims.append(dict(attributes=attributes, indices=self.add(index, "SCALAR", target=34963), material=[m["name"] for m in mats].index(q.material)))
        self.doc.setdefault("meshes", []).append(dict(name=name, primitives=prims))
        i = len(self.doc["meshes"]) - 1
        if node is None:
            node = dict(name=name, mesh=i)
            if skin is not None: node["skin"] = skin
            self.doc["nodes"].append(node)
            self.doc["scenes"][0]["nodes"].append(len(self.doc["nodes"]) - 1)
        else: self.doc["nodes"][node]["mesh"] = i
        return i

    def stride(self, a, kind):
        """Three short numbers in eight bytes."""
        i = self.add(a, kind, True, 34962)
        self.doc["bufferViews"][self.doc["accessors"][i]["bufferView"]]["byteStride"] = 8
        return i

    def animation(self, name, times, channels):
        """channels: list of (node, "rotation" or "translation", values), or with own times as a fourth entry."""
        out, samplers, clocks = [], [], {}
        for node, path, values, *own in channels:
            t = np.asarray(own[0] if own else times, "<f4")
            key = t.tobytes()
            if key not in clocks: clocks[key] = self.add(t, "SCALAR", bounds=True)
            v = np.asarray(values)
            if path == "rotation": o = self.add(np.round(np.clip(v, -1, 1) * 32767).astype("<i2"), "VEC4", True)
            else: o = self.add(v.astype("<f4"), "VEC3")
            out.append(dict(sampler=len(samplers), target=dict(node=node, path=path)))
            samplers.append(dict(input=clocks[key], output=o))
        self.doc.setdefault("animations", []).append(dict(name=name, channels=out, samplers=samplers))

    def write(self, path):
        self.data += b"\0" * (-len(self.data) % 4)
        self.doc["buffers"] = [dict(byteLength=len(self.data)), dict(byteLength=max(self.long, 1), extensions=dict(EXT_meshopt_compression=dict(fallback=True)))]
        meta = json.dumps(self.doc, separators=(",", ":")).encode()
        meta += b" " * (-len(meta) % 4)
        new = path.with_suffix(".new")  # a game that runs never sees half a file
        new.write_bytes(struct.pack("<4sIII4s", b"glTF", 2, 28 + len(meta) + len(self.data), len(meta), b"JSON") + meta +
                         struct.pack("<I4s", len(self.data), b"BIN\0") + self.data)
        new.replace(path)


def unpack(data, count, stride, kind):
    """Decodes a buffer view of the extension EXT_meshopt_compression (attributes, format 0)."""
    if data[0] != 0xa0: raise ValueError("unknown format")
    at, block = 1, min(8192 // stride, 256) & ~15
    last = np.frombuffer(data, "u1", stride, len(data) - stride).copy()
    out = np.zeros((count, stride), "u1")
    for first in range(0, count, block):
        n = min(block, count - first)
        groups = (n + 15) // 16
        part = np.zeros((groups * 16, stride), "u1")
        for k in range(stride):
            heads = data[at:at + (groups + 3) // 4]
            at += len(heads)
            for g in range(groups):
                mode = heads[g // 4] >> (g % 4 * 2) & 3
                if mode == 0: continue
                if mode == 3:
                    part[g * 16:g * 16 + 16, k] = np.frombuffer(data, "u1", 16, at)
                    at += 16
                    continue
                bits, size = (2, 4) if mode == 1 else (4, 8)
                more, limit = at + size, (1 << bits) - 1
                for j in range(16):
                    v = data[at + j * bits // 8] >> (8 - bits - j * bits % 8) & limit
                    if v == limit:
                        v = data[more]
                        more += 1
                    part[g * 16 + j, k] = v
                at = more
        d = (part >> 1) ^ (0 - (part & 1)).astype("u1")
        rows = (np.cumsum(d.astype(int), axis=0) + last).astype("u1")[:n]
        out[first:first + n] = rows
        last = rows[-1]
    raw = out.tobytes()
    if kind == "QUATERNION":
        q = np.frombuffer(raw, "<i2").reshape(-1, 4).astype(float)
        scale, large = q[:, 3].astype(int) | 3, q[:, 3].astype(int) & 3
        xyz = q[:, :3] / scale[:, None] / np.sqrt(2)
        w = np.sqrt(np.maximum(1 - (xyz ** 2).sum(1), 0))
        r, i = np.zeros((len(q), 4)), np.arange(len(q))
        for j in range(3): r[i, (large + 1 + j) & 3] = xyz[:, j]
        r[i, large] = w
        raw = np.round(r * 32767).astype("<i2").tobytes()
    elif kind == "EXPONENTIAL":
        a = np.frombuffer(raw, "<i4")
        raw = np.ldexp(((a << 8) >> 8).astype(float), a >> 24).astype("<f4").tobytes()
    elif kind not in (None, "NONE"): raise ValueError(kind)
    return raw


def read_glb(path):
    """The JSON part and a function that gives the values of an accessor."""
    raw = path.read_bytes()
    n = struct.unpack_from("<I", raw, 12)[0]
    doc = json.loads(raw[20:20 + n])
    data, views = raw[28 + n:], {}

    def view(i):
        if i not in views:
            v = doc["bufferViews"][i]
            e = v.get("extensions", {}).get("EXT_meshopt_compression")
            if e:
                o = e.get("byteOffset", 0)
                raw = data[o:o + e["byteLength"]]
                views[i] = unpack_triangles(raw, e["count"], e["byteStride"]) if e["mode"] == "TRIANGLES" else unpack(raw, e["count"], e["byteStride"], e.get("filter"))
            else: views[i] = data[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]
        return views[i]

    def value(i):
        a = doc["accessors"][i]
        kind = {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1", 5122: "<i2", 5120: "i1"}[a["componentType"]]
        c = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
        raw, size = view(a["bufferView"]), np.dtype(kind).itemsize * c
        step = doc["bufferViews"][a["bufferView"]].get("byteStride", size)
        rows = np.lib.stride_tricks.as_strided(np.frombuffer(raw, "u1", offset=a.get("byteOffset", 0)), (a["count"], size), (step, 1))
        out = np.frombuffer(rows.tobytes(), kind).reshape(-1, c)
        if a.get("normalized"): out = out / np.iinfo(out.dtype).max
        return out.astype(float)
    return doc, value
