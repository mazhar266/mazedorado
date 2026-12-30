"""Simpler models of the people for the distance, made from the finished ones: same skeleton, same materials.

people_<name>_mid.glb is drawn from about 8 metres, people_<name>_far.glb from about 22. Edges are joined where that changes
the shape least (quadric error); a point always moves onto a neighbour, so picture, normals and weights stay exact.
`people_far.py rafiq amina` makes them again; people.py does it by itself."""
import heapq
import sys
from pathlib import Path

import numpy as np

from people_mesh import Glb, read_glb

LEVELS = dict(mid=(6000, 1700, .42), far=(1700, 420, .16))  # triangles of the body and clothes, of the hair, share of its cards
MATTERS = dict(head=16., skin=2., clothes=1., eyes=6., brows=3.)  # how much an error counts


class Shape:
    """One part with its corners, as Glb.mesh wants it."""

    def __init__(self, material, p, n, t, uv, w, color, tris):
        self.material, self.p, self.n, self.t, self.uv, self.w, self.color, self.tris = material, p, n, t, uv, w, color, tris


def shapes(doc, value):
    out = []
    names = [m["name"] for m in doc["materials"]]
    for q in doc["meshes"][0]["primitives"]:
        a = q["attributes"]
        p, joints = value(a["POSITION"]).astype(float), value(a["JOINTS_0"]).astype(int)
        w = np.zeros((len(p), len(doc["skins"][0]["joints"])))
        np.add.at(w, (np.arange(len(p))[:, None], joints), value(a["WEIGHTS_0"]).astype(float))
        out.append(Shape(names[q["material"]], p, value(a["NORMAL"])[:, :3].astype(float), value(a["TANGENT"]).astype(float), value(a["TEXCOORD_0"]).astype(float), w,
                         value(a["COLOR_0"]).astype(float) if "COLOR_0" in a else None, value(q["indices"]).astype(int).reshape(-1, 3)))
    return out


def pieces(tris, count):
    """The number of the connected piece of every vertex."""
    label = np.arange(count)
    while True:
        low = label[tris].min(1)
        new = label.copy()
        for k in range(3): np.minimum.at(new, tris[:, k], low)
        new = new[new]
        if (new == label).all(): return np.unique(label, return_inverse=True)[1].reshape(-1)
        label = new


def fewer_cards(s, share):
    """Leaves out cards of hair and makes the others wider, so that the head stays covered."""
    card = pieces(s.tris, len(s.p))
    count = card.max() + 1
    row = np.unique(np.stack([card, np.round(s.uv[:, 1] * 4096).astype(int)], 1), axis=0, return_inverse=True)[1].reshape(-1)
    middle = np.stack([np.bincount(row, s.p[:, i]) for i in range(3)], 1) / np.bincount(row)[:, None]
    half = np.zeros(count)
    np.maximum.at(half, card, np.linalg.norm(s.p - middle[row], axis=1))
    broad = half > .012  # as those of a bun: they stay
    turn = np.cumsum(~broad)
    keep = broad | (np.floor(turn * share) > np.floor((turn - 1) * share))
    wide = np.where(broad, 1., np.minimum(min(share ** -.62, 2.6), .016 / np.maximum(half, 1e-6)))
    p = middle[row] + (s.p - middle[row]) * np.maximum(wide, 1)[card][:, None]
    return Shape(s.material, p, s.n, s.t, s.uv, s.w, s.color, s.tris[keep[card[s.tris[:, 0]]]])


def covered(parts, reach, over=None, unlike=.8, start=.0012):
    """For the corners of all parts: whether another surface that moves in the same way lies close above them, and how that
    one follows the joints."""
    over = parts if over is None else over
    wide = max(s.w.shape[1] for s in [*parts, *over])
    p, n = (np.concatenate([getattr(s, k) for s in parts]) for k in "pn")
    q = np.concatenate([s.p for s in over])
    w, v = (np.concatenate([np.pad(s.w, ((0, 0), (0, wide - s.w.shape[1]))) for s in some]) for some in (parts, over))
    tris = np.concatenate([s.tris + f for s, f in zip(over, np.cumsum([0] + [len(s.p) for s in over]))])
    a, e, f = q[tris[:, 0]], q[tris[:, 1]] - q[tris[:, 0]], q[tris[:, 2]] - q[tris[:, 0]]
    face, middle = np.cross(e, f), v[tris].mean(1)
    low, high = q[tris].min(1) - reach, q[tris].max(1) + reach
    under, follow = np.zeros(len(p), bool), w.copy()
    for some in np.array_split(np.argsort(p[:, 1]), max(len(p) // 60, 1)):
        o, d = p[some] + n[some] * start, n[some] * reach
        near = np.flatnonzero((high >= o.min(0)).all(1) & (low <= o.max(0)).all(1))
        if not len(near): continue
        E, F, A = e[near][None], f[near][None], a[near][None]
        h = np.cross(d[:, None], F)
        det = (E * h).sum(-1)
        det = np.where(np.abs(det) < 1e-14, 1e-14, det)
        s = o[:, None] - A
        u = (s * h).sum(-1) / det
        c = np.cross(s, E)
        g, t = (d[:, None] * c).sum(-1) / det, (F * c).sum(-1) / det
        hit = (u >= -.01) & (g >= -.01) & (u + g <= 1.01) & (t > 0) & (t < 1) & ((face[near][None] * d[:, None]).sum(-1) > 0)
        i, k = np.nonzero(hit)
        alike = np.abs(w[some[i]] - middle[near[k]]).sum(1) < unlike
        i, k = i[alike], k[alike]
        i, k = (x[np.argsort(-t[i, k])] for x in (i, k))  # the closest one last, so that it stays
        under[some[i]] = True
        share = np.stack([1 - u[i, k] - g[i, k], u[i, k], g[i, k]], 1).clip(0, 1)
        follow[some[i]] = np.einsum("ij,ijk->ik", share / share.sum(1, keepdims=True), v[tris[near[k]]])
    return under, follow


def rings(parts, under, most):
    """How many rows of points each corner is away from the next one that is not `under`."""
    p, first = np.concatenate([s.p for s in parts]), np.cumsum([0] + [len(s.p) for s in parts])
    place = np.unique(np.round(p * 1e5), axis=0, return_inverse=True)[1].reshape(-1)
    tris = place[np.concatenate([s.tris + f for s, f in zip(parts, first)])]
    row = np.full(place.max() + 1, most)
    row[place[~under]] = 0
    for _ in range(most):
        least = row[tris].min(1) + 1
        for k in range(3): np.minimum.at(row, tris[:, k], least)
    return row[place]


def uncovered(parts):
    """Leaves out what lies below another layer, as the blouse under the sari. When both have fewer points, the lower one
    would come through. One row of points stays below the edge of the upper layer."""
    row, first = rings(parts, covered(parts, .035)[0], 2), np.cumsum([0] + [len(s.p) for s in parts])
    return [Shape(s.material, s.p, s.n, s.t, s.uv, s.w, s.color, s.tris[~(row[s.tris + f] > 1).all(1)]) for s, f in zip(parts, first)]


def tuck(skin, clothes, head, depth=(0, .0025, .005, .0075, .009, .010)):
    """Skin below close cloth lies deeper the further it is from the hem, so that it stays inside in every pose, and
    moves with the cloth. What is deeper than five rows goes, as nobody sees it. `head`: number of the joint of the head, where skin only sinks."""
    under, follow = covered(skin, .032, clothes, 1.2, -.004)
    row, first = rings(skin, under, len(depth) - 1), 0
    for s in skin:
        r, w = row[first:first + len(s.p)], follow[first:first + len(s.p)]
        first += len(s.p)
        face = s.w[:, head] > .5
        part = np.where(face, 0, np.clip(r / 2, 0, 1))[:, None]
        s.w = np.pad(s.w, ((0, 0), (0, w.shape[1] - s.w.shape[1]))) * (1 - part) + w * part
        s.p = s.p - s.n * np.where(face, 0, np.array(depth)[r])[:, None]
        s.tris = s.tris[~((r == len(depth) - 1) & ~face)[s.tris].all(1)]


def simpler(parts, target, matters):
    """Joins edges in all parts together until `target` triangles are left."""
    P, tris, factor, first = [], [], [], 0
    for s, m in zip(parts, matters):
        P.append(s.p)
        tris.append(s.tris + first)
        factor.append(np.full(len(s.p), 1.) * m)
        first += len(s.p)
    wp, tris, factor = np.concatenate(P), np.concatenate(tris), np.concatenate(factor)
    owner = np.concatenate([np.full(len(s.p), i) for i, s in enumerate(parts)])
    normal, weights = np.concatenate([s.n for s in parts]), np.concatenate([s.w for s in parts])
    _, point = np.unique(np.concatenate([np.round(wp * 1e5), owner[:, None]], 1), axis=0, return_inverse=True)
    point = point.reshape(-1)
    n = point.max() + 1
    place, look, weight, fac = np.zeros((n, 3)), np.zeros((n, 3)), np.zeros((n, weights.shape[1])), np.zeros(n)
    place[point], weight[point], fac[point] = wp, weights, factor
    np.add.at(look, point, normal)
    look /= np.maximum(np.linalg.norm(look, axis=1, keepdims=True), 1e-9)
    corner = point[tris]
    tris = tris[(corner[:, 0] != corner[:, 1]) & (corner[:, 1] != corner[:, 2]) & (corner[:, 0] != corner[:, 2])]
    corner = point[tris]
    # The planes around each point; at the edge of a cloth and at seams also a plane upright on the edge.
    a, b, c = place[corner[:, 0]], place[corner[:, 1]], place[corner[:, 2]]
    cross = np.cross(b - a, c - a)
    area = np.linalg.norm(cross, axis=1)
    unit = cross / np.maximum(area, 1e-18)[:, None]
    row, column = np.triu_indices(4)

    def plane(up, at, size):
        v = np.concatenate([up, -(up * at).sum(1)[:, None]], 1)
        return v[:, row] * v[:, column] * size[:, None]
    Q = np.zeros((n, 10))
    flat = plane(unit, a, area / 6)
    for k in range(3): np.add.at(Q, corner[:, k], flat)
    side = {}
    for i, (t, w) in enumerate(zip(corner.tolist(), tris.tolist())):
        for k in range(3):
            u, v = t[k], t[(k + 1) % 3]
            side.setdefault((min(u, v), max(u, v)), []).append((i, w[k], w[(k + 1) % 3]))
    border, ends, near, much = set(), [], [], []
    for (u, v), at in side.items():
        seam = len(at) == 2 and {at[0][1], at[0][2]} != {at[1][1], at[1][2]}
        if len(at) == 1: border |= {u, v}
        if len(at) == 1 or seam:
            ends.append((u, v))
            near.append(at[0][0])
            much.append(1. if len(at) == 1 else .15)
    if ends:
        ends, near, much = np.array(ends), np.array(near), np.array(much)
        up = np.cross(place[ends[:, 1]] - place[ends[:, 0]], unit[near])
        size = np.linalg.norm(up, axis=1)
        extra = plane(up / np.maximum(size, 1e-12)[:, None], place[ends[:, 0]], size * size * much)
        for k in range(2): np.add.at(Q, ends[:, k], extra)
    Q *= fac[:, None]
    total = np.bincount(corner.ravel(), np.repeat(area / 6, 3), n) * fac

    # From here on with plain lists, one join after the other.
    Q, place, look, total = Q.tolist(), place.tolist(), look.tolist(), total.tolist()
    T, C = tris.tolist(), corner.tolist()
    around = [set() for _ in range(n)]
    for i, t in enumerate(C):
        for u in t: around[u].add(i)
    alive, stamp, dead, left = [True] * n, [0] * n, [False] * len(T), len(T)
    turns = {}

    def bend(u, v):
        """How differently two points follow the joints."""
        key = (u, v) if u < v else (v, u)
        if key not in turns: turns[key] = float(np.abs(weight[u] - weight[v]).sum())
        return turns[key]

    def cost(u, v):
        q, r, p, a, b = Q[u], place[u], place[v], look[u], look[v]
        x, y, z = p
        e = q[0] * x * x + q[4] * y * y + q[7] * z * z + q[9] + 2 * (q[1] * x * y + q[2] * x * z + q[3] * x + q[5] * y * z + q[6] * y + q[8] * z)
        way = (r[0] - x) ** 2 + (r[1] - y) ** 2 + (r[2] - z) ** 2
        return max(e, 0) + total[u] * way * (.004 + .05 * (1 - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]) + .02 * bend(u, v))

    def allowed(u, v):
        """The new corner for each corner of u, or None if this join would tear or fold the surface."""
        both = around[u] & around[v]
        if not both or (u in border and len(both) != 1): return None
        if len({x for i in around[u] for x in C[i]} & {x for i in around[v] for x in C[i]} - {u, v}) != len(both): return None
        new = {}
        for i in both:
            wu, wv = T[i][C[i].index(u)], T[i][C[i].index(v)]
            if new.setdefault(wu, wv) != wv: return None
        x, y, z = place[v]
        r = place[u]
        for i in around[u]:
            k = C[i].index(u)
            if T[i][k] not in new: return None
            if i in both: continue
            b, c = C[i][(k + 1) % 3], C[i][(k + 2) % 3]
            pb, pc = place[b], place[c]
            ax, ay, az, bx, by, bz = pb[0] - x, pb[1] - y, pb[2] - z, pc[0] - x, pc[1] - y, pc[2] - z
            nx, ny, nz = ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx
            ax, ay, az, bx, by, bz = pb[0] - r[0], pb[1] - r[1], pb[2] - r[2], pc[0] - r[0], pc[1] - r[1], pc[2] - r[2]
            ox, oy, oz = ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx
            size, old = (nx * nx + ny * ny + nz * nz) ** .5, (ox * ox + oy * oy + oz * oz) ** .5
            if size < 1e-12 or nx * ox + ny * oy + nz * oz < .35 * size * old: return None
            sx, sy, sz = (look[b][j] + look[c][j] for j in range(3))
            a, d = look[u], look[v]
            if nx * (sx + d[0]) + ny * (sy + d[1]) + nz * (sz + d[2]) <= 0 < ox * (sx + a[0]) + oy * (sy + a[1]) + oz * (sz + a[2]): return None
        return new
    heap = [(cost(x, y), x, y, 0, 0) for u, v in side for x, y in ((u, v), (v, u))]
    heapq.heapify(heap)
    while heap and left > target:
        e, u, v, su, sv = heapq.heappop(heap)
        if not (alive[u] and alive[v]) or stamp[u] != su or stamp[v] != sv: continue
        new = allowed(u, v)
        if new is None: continue
        for i in list(around[u]):
            k = C[i].index(u)
            if v in C[i]:
                dead[i] = True
                left -= 1
                for x in C[i]: around[x].discard(i)
            else:
                C[i][k], T[i][k] = v, new[T[i][k]]
                around[v].add(i)
        alive[u] = False
        Q[v] = [a + b for a, b in zip(Q[u], Q[v])]
        total[v] += total[u]
        stamp[v] += 1
        for x in {x for i in around[v] for x in C[i]} - {v}:
            heapq.heappush(heap, (cost(x, v), x, v, stamp[x], stamp[v]))
            heapq.heappush(heap, (cost(v, x), v, x, stamp[v], stamp[x]))
    T = np.array([t for i, t in enumerate(T) if not dead[i]], int).reshape(-1, 3)
    out, first = [], 0
    for i, s in enumerate(parts):
        out.append(Shape(s.material, s.p, s.n, s.t, s.uv, s.w, s.color, T[owner[T[:, 0]] == i] - first))
        first += len(s.p)
    return out


def kind(s):
    for k in ("hair", "brows", "eyes", "lashes", "teeth"):
        if s.material.startswith("people_" + k): return k
    return s.material.rsplit("_", 1)[1]


def make(models, name):
    doc, value = read_glb(models / f"people_{name}.glb")
    parts, text = shapes(doc, value), []
    mouth = next(s.p.mean(0) for s in parts if kind(s) == "teeth")
    outer = uncovered([s for s in parts if kind(s) not in ("hair", "lashes", "teeth")])
    for level, (body, hair, share) in LEVELS.items():
        solid = [s for s in outer if level == "mid" or kind(s) != "brows"]
        cards = [fewer_cards(s, share) for s in parts if kind(s) == "hair"]
        a = simpler(solid, body, [MATTERS[kind(s)] * np.where(np.linalg.norm(s.p - mouth, axis=1) < .055, 6, 1) for s in solid])
        b = simpler(cards, max(hair, int(hair / 11000 * sum(len(s.tris) for s in parts if kind(s) == "hair"))), [1.] * len(cards)) if cards else []
        g = Glb()
        g.doc["materials"] = [dict(name=m["name"]) for m in doc["materials"]]
        g.doc["nodes"] = [{k: v for k, v in q.items() if k != "extras"} for q in doc["nodes"] if "mesh" not in q]
        g.doc["scenes"][0]["nodes"] = [i for i in doc["scenes"][0]["nodes"] if "mesh" not in doc["nodes"][i]]
        old = doc["skins"][0]
        g.doc["skins"] = [dict(old, inverseBindMatrices=g.add(value(old["inverseBindMatrices"]).astype("<f4").reshape(-1, 16), "MAT4"))]
        good = [s for s in a + b if len(s.tris)]
        g.mesh(name, good, skin=0)
        path = models / f"people_{name}_{level}.glb"
        g.write(path)
        text.append(f"{level} {sum(len(s.tris) for s in good)} triangles, {path.stat().st_size // 1024} kB")
    print(name, ", ".join(text), flush=True)


if __name__ == "__main__":
    from people import people
    for name in sys.argv[1:] or people: make(Path(__file__).resolve().parents[1] / "models", name)
