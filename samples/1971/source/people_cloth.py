"""A small solver for cloth: points with edges that keep their length, over a body that they cannot enter."""
import numpy as np
from people_mesh import Surface, edges_of, neighbours, normals, triangles, unit


def colours(edges, count):
    """Groups of edges in which no point appears twice, so that each group can be solved at once."""
    used = np.zeros((count, 64), bool)
    group = np.empty(len(edges), int)
    for i, (a, b) in enumerate(edges):
        k = int(np.argmin(used[a] | used[b]))
        group[i] = k
        used[a, k] = used[b, k] = True
    return [np.nonzero(group == k)[0] for k in range(group.max() + 1)]


def grid_faces(rows, cols, around=False, first=0):
    """Quads of a grid whose points lie row by row, front side counter-clockwise for u to the right and rows downwards."""
    c = cols if around else cols - 1
    r, q = np.mgrid[0:rows - 1, 0:c]
    r, q = r.ravel(), q.ravel()
    n = (q + 1) % cols
    return np.stack([r * cols + q, (r + 1) * cols + q, (r + 1) * cols + n, r * cols + n], 1) + first


def grid_uv(rows, cols, around=False):
    """UVs of a grid; a closed one gets one more column. Gives uv and the corners for its faces."""
    c = cols + 1 if around else cols
    v, u = np.mgrid[0:rows, 0:c]
    uv = np.stack([u.ravel() / (c - 1), v.ravel() / (rows - 1)], 1)
    r, q = np.mgrid[0:rows - 1, 0:c - 1]
    r, q = r.ravel(), q.ravel()
    return uv, np.stack([r * c + q, (r + 1) * c + q, (r + 1) * c + q + 1, r * c + q + 1], 1)


class Cloth:
    """`flat` is the cloth before sewing (n, 2) or (n, 3), in metres; edges take their lengths from it."""

    def __init__(self, points, faces, flat=None, bend=.2, shear=.35, stretch=1., lengths=None):
        self.p = points.astype(float).copy()
        self.prev = self.p.copy()
        self.faces = faces
        self.tris = triangles(faces)
        n = len(points)
        e = [np.sort(np.stack([faces[:, i], faces[:, (i + 1) % 4]], 1), 1) for i in range(4)]
        sides = np.unique(np.concatenate(e), axis=0)
        sides = sides[sides[:, 0] != sides[:, 1]]
        cross = np.concatenate([np.sort(faces[:, [0, 2]], 1), np.sort(faces[:, [1, 3]], 1)])
        # Opposite corners of neighbouring faces along a row: they keep the cloth from folding sharply.
        around = [[] for _ in range(n)]
        for a, b in sides:
            around[a].append(b)
            around[b].append(a)
        flat = points if flat is None else flat
        far = []
        for k in range(n):
            ns = around[k]
            for i in range(len(ns)):
                for j in range(i + 1, len(ns)):
                    a, b = flat[ns[i]] - flat[k], flat[ns[j]] - flat[k]
                    if a @ b < -.8 * np.linalg.norm(a) * np.linalg.norm(b): far.append((min(ns[i], ns[j]), max(ns[i], ns[j])))
        far = np.unique(np.array(far), axis=0) if far else np.zeros((0, 2), int)
        self.edges = np.concatenate([sides, cross, far])
        self.rest = np.linalg.norm(flat[self.edges[:, 0]] - flat[self.edges[:, 1]], axis=1) if lengths is None else lengths(self.edges)
        self.stiff = np.concatenate([np.full(len(sides), stretch), np.full(len(cross), shear), np.full(len(far), bend)])
        self.push_only = np.concatenate([np.zeros(len(sides) + len(cross), bool), np.zeros(len(far), bool)])
        self.groups = colours(self.edges, n)
        self.pin = np.zeros(n, bool)
        self.goal = self.p.copy()
        self.mass = np.ones(n)

    def hold(self, which, goal=None):
        self.pin[which] = True
        if goal is not None: self.goal[which] = goal

    def run(self, steps, body=None, thickness=.004, gravity=9.8, damping=.03, dt=1 / 60, inner=6, friction=.4, look=6, wind=None, move=None, reach=.06):
        w = np.where(self.pin, 0., 1.)
        find = None
        for s in range(steps):
            if move is not None: move(self, s / max(steps - 1, 1))
            v = (self.p - self.prev) * (1 - damping)
            limit = .02
            l = np.linalg.norm(v, axis=1, keepdims=True)
            v *= np.minimum(1, limit / np.maximum(l, 1e-9))
            self.prev = self.p.copy()
            self.p = self.p + v * w[:, None]
            self.p[:, 1] -= gravity * dt * dt * w
            if wind is not None: self.p += wind(self) * dt * dt * w[:, None]
            self.p[self.pin] = self.goal[self.pin]
            if body is not None and s % look == 0:
                _, _, place, n, d = body.find(self.p)
                find = (place, n, np.linalg.norm(self.p - place, axis=1) < reach)
            for _ in range(inner):
                for g in self.groups:
                    a, b = self.edges[g, 0], self.edges[g, 1]
                    d = self.p[b] - self.p[a]
                    l = np.maximum(np.linalg.norm(d, axis=1), 1e-9)
                    ww = w[a] + w[b]
                    c = np.where(ww > 0, (l - self.rest[g]) / l / np.maximum(ww, 1e-9), 0) * self.stiff[g]
                    self.p[a] += d * (c * w[a])[:, None]
                    self.p[b] -= d * (c * w[b])[:, None]
                if find is not None:
                    place, n, near = find
                    deep = thickness - ((self.p - place) * n).sum(1)
                    m = near & (deep > 0) & ~self.pin
                    self.p[m] += n[m] * deep[m, None]
                    slide = self.p[m] - self.prev[m]
                    slide -= n[m] * (slide * n[m]).sum(1, keepdims=True)
                    self.p[m] -= slide * friction
        return self

    def smooth(self, steps=1, amount=.4, hold=None):
        e, n = neighbours(self.tris, len(self.p))
        keep = np.zeros(len(self.p)) if hold is None else hold
        for _ in range(steps):
            s = np.zeros_like(self.p)
            np.add.at(s, e[:, 0], self.p[e[:, 1]])
            self.p += (s / n[:, None] - self.p) * (amount * (1 - keep))[:, None]
        return self


def push_out(points, body, distance, reach=.05, steps=2):
    """Moves points that lie in the body, or too close to it, to `distance` in front of it."""
    p = points.copy()
    distance = np.broadcast_to(distance, len(p))
    for _ in range(steps):
        _, _, place, n, d = body.find(p)
        m = (d < distance) & (np.linalg.norm(p - place, axis=1) < reach)
        p[m] += n[m] * (distance[m] - d[m])[:, None]
    return p


def borders(tris):
    """Closed or open chains of points along the rim of a mesh, in the direction of its triangles."""
    e = np.concatenate([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]])
    k = {(a, b) for a, b in e.tolist()}
    follow = {}
    for a, b in k:
        if (b, a) not in k: follow.setdefault(a, []).append(b)
    out = []
    while follow:
        a = next(iter(follow))
        chain = [a]
        while a in follow:
            b = follow[a].pop()
            if not follow[a]: del follow[a]
            chain.append(b)
            a = b
            if a == chain[0]: break
        out.append(np.array(chain))
    return sorted(out, key=len, reverse=True)
