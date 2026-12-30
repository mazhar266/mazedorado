"""Motions of the cast: takes the CC0 motions of Mesh2Motion over to our skeleton and cleans them.

Rotations are carried over in the room of the figure, bone by bone; then the feet are put back to where the motion had
them and slide backwards at exactly the wanted speed while they stand.
"""
import numpy as np
from people_human import SOURCE
from people_mesh import read_glb, unit

CLIPS = SOURCE / "m2m" / "static" / "assets" / "human" / "animations"
FPS = 30
PAIRS = {"hips": "pelvis", "spine": "spine_01", "torso": "spine_02", "chest": "spine_03", "neck": "neck_01", "head": "head"}
for _s in "lr":
    PAIRS.update({f"clavicle_{_s}": f"clavicle_{_s}", f"upperarm_{_s}": f"upperarm_{_s}", f"forearm_{_s}": f"lowerarm_{_s}",
                  f"hand_{_s}": f"hand_{_s}", f"thigh_{_s}": f"thigh_{_s}", f"shin_{_s}": f"calf_{_s}", f"foot_{_s}": f"foot_{_s}",
                  f"toes_{_s}": f"ball_{_s}"})
    for _f in ("thumb", "index", "middle", "ring", "pinky"):
        for _k in (1, 2, 3): PAIRS[f"{_f}{_k}_{_s}"] = f"{_f}_0{_k}_{_s}"


# --- Rotations -------------------------------------------------------------------------------------------------------

def matrix(q):
    x, y, z, w = np.moveaxis(np.asarray(q, float), -1, 0)
    m = [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z),
         2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]
    return np.stack(m, -1).reshape(np.shape(q)[:-1] + (3, 3))


def quaternion(m):
    m = np.asarray(m, float)
    s = m.reshape(-1, 3, 3)
    t = np.stack([1 + s[:, 0, 0] - s[:, 1, 1] - s[:, 2, 2], 1 - s[:, 0, 0] + s[:, 1, 1] - s[:, 2, 2],
                  1 - s[:, 0, 0] - s[:, 1, 1] + s[:, 2, 2], 1 + s[:, 0, 0] + s[:, 1, 1] + s[:, 2, 2]], 1)
    k = t.argmax(1)
    a, b, c = s[:, 2, 1] - s[:, 1, 2], s[:, 0, 2] - s[:, 2, 0], s[:, 1, 0] - s[:, 0, 1]
    d, e, f = s[:, 0, 1] + s[:, 1, 0], s[:, 0, 2] + s[:, 2, 0], s[:, 1, 2] + s[:, 2, 1]
    all_ = np.stack([np.stack([t[:, 0], d, e, a], 1), np.stack([d, t[:, 1], f, b], 1), np.stack([e, f, t[:, 2], c], 1), np.stack([a, b, c, t[:, 3]], 1)], 1)
    return unit(all_[np.arange(len(s)), k]).reshape(m.shape[:-2] + (4,))


def turn(axis, degrees):
    """Matrix of a turn; both arguments can be lists."""
    a = unit(np.asarray(axis, float))
    h = np.radians(np.asarray(degrees, float)) / 2
    return matrix(np.concatenate([a * np.sin(h)[..., None], np.broadcast_to(np.cos(h)[..., None], a.shape[:-1] + (1,)) if np.ndim(h) == a.ndim - 1 else np.cos(h)[..., None]], -1))


def euler(x=0, y=0, z=0):
    return turn([0, 1, 0], y) @ turn([1, 0, 0], x) @ turn([0, 0, 1], z)


def between(a, b):
    """The shortest turn from direction a to b."""
    a, b = unit(np.asarray(a, float)), unit(np.asarray(b, float))
    c = np.cross(a, b)
    q = np.concatenate([c, 1 + (a * b).sum(-1, keepdims=True)], -1)
    return matrix(unit(q))


def slerp(a, b, t):
    qa, qb = quaternion(a), quaternion(b)
    qb = np.where((qa * qb).sum(-1, keepdims=True) < 0, -qb, qb)
    d = np.clip((qa * qb).sum(-1, keepdims=True), -1, 1)
    w = np.arccos(d)
    s = np.maximum(np.sin(w), 1e-6)
    t = np.asarray(t, float)[..., None] if np.ndim(t) else t
    near = w < 1e-3
    return matrix(unit(np.where(near, qa * (1 - t) + qb * t, (np.sin((1 - t) * w) * qa + np.sin(t * w) * qb) / s)))


def axes(first, second):
    a = unit(np.asarray(first, float))
    b = unit(np.asarray(second, float) - a * (a @ np.asarray(second, float)))
    return np.stack([a, b, np.cross(a, b)], 1)


def twist(m, axis):
    """Angle in radians of the turn about `axis` that is a part of m."""
    q = quaternion(m)
    d = q[..., :3] @ unit(np.asarray(axis, float))
    a = 2 * np.arctan2(d, q[..., 3])
    return (a + np.pi) % (2 * np.pi) - np.pi


# --- Source ------------------------------------------------------------------------------------------------------------

class Clip:
    """World places and turns of the source at even times, with the front at -z."""
    rest = None

    def __init__(self, name, start=0., end=None):
        doc, value = read_glb(CLIPS / (name + ".glb"))
        nodes = doc["nodes"]
        parent = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
        a = doc["animations"][0]
        tracks, last = {}, 0.
        for c in a["channels"]:
            s = a["samplers"][c["sampler"]]
            t, v = value(s["input"])[:, 0], value(s["output"])
            tracks[c["target"]["node"], c["target"]["path"]] = t, v
            last = max(last, t[-1])
        end = last if end is None else min(end, last)
        self.count = max(int(round((end - start) * FPS)), 1) + 1
        self.times = np.linspace(start, end, self.count)
        self.length = end - start
        self.names = [n["name"] for n in nodes]
        flip = np.diag([-1., 1., -1.])

        def pose(times):
            m, p = {}, {}

            def world(i):
                if i in m: return
                n = nodes[i]
                q = np.tile(np.array(n.get("rotation", [0, 0, 0, 1]), float), (len(times), 1))
                o = np.tile(np.array(n.get("translation", [0, 0, 0]), float), (len(times), 1))
                if times[0] is not None:
                    for path, out in (("rotation", q), ("translation", o)):
                        if (i, path) in tracks:
                            t, v = tracks[i, path]
                            if path == "rotation":
                                v = v.copy()
                                for k in range(1, len(v)):
                                    if v[k] @ v[k - 1] < 0: v[k] = -v[k]
                            out[:] = np.stack([np.interp(times, t, v[:, k]) for k in range(v.shape[1])], 1)
                r = matrix(unit(q))
                if i in parent:
                    k = parent[i]
                    world(k)
                    m[i], p[i] = m[k] @ r, p[k] + np.einsum("tij,tj->ti", m[k], o)
                else: m[i], p[i] = r, o
            for i in range(len(nodes)): world(i)
            return {self.names[i]: flip @ m[i] @ flip for i in m}, {self.names[i]: p[i] @ flip for i in p}
        self.turns, self.places = pose(self.times)
        still = pose([None])
        self.rest = {k: v[0] for k, v in still[0].items()}, {k: v[0] for k, v in still[1].items()}


# --- Our figure --------------------------------------------------------------------------------------------------------

class Figure:
    """Skeleton in the rest pose, all joints without a turn, feet on y = 0."""

    def __init__(self, skeleton, floor):
        self.names, self.parent = list(skeleton.names), dict(skeleton.parent)
        up = np.array([0, -floor, 0])
        self.head = {k: v + up for k, v in skeleton.head.items()}
        self.tail = {k: v + up for k, v in skeleton.tail.items()}
        self.fit = {}

    @staticmethod
    def of(path):
        """The skeleton in a finished model."""
        doc, _ = read_glb(path)
        nodes = doc["nodes"]

        class Bones: names, parent, head, tail = [], {}, {}, {}
        up = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
        for i in doc["skins"][0]["joints"]:
            n = nodes[i]
            Bones.names.append(n["name"])
            p = nodes[up[i]]["name"] if i in up else None
            Bones.parent[n["name"]] = p
            Bones.head[n["name"]] = np.array(n["translation"], float) + (Bones.head[p] if p else 0)
            if "extras" in n: Bones.tail[n["name"]] = np.array(n["extras"]["tail"], float)
        return Figure(Bones, 0.)

    def align(self, rest):
        """How each of our bones is turned so that it lies like that of the source in its rest pose."""
        turns, at = rest
        fit = {n: np.eye(3) for n in PAIRS}
        head, tail = self.head, self.tail
        for s in "lr":
            up, fore = head[f"forearm_{s}"] - head[f"upperarm_{s}"], head[f"hand_{s}"] - head[f"forearm_{s}"]
            hinge = np.cross(unit(up), unit(fore))
            bend = np.array([0, -1., 0]) if s == "l" else np.array([0, 1., 0])  # the source stands with straight arms to the sides
            a, b, c = at[f"upperarm_{s}"], at[f"lowerarm_{s}"], at[f"hand_{s}"]
            fit[f"upperarm_{s}"] = axes(b - a, bend) @ axes(up, hinge).T
            fit[f"forearm_{s}"] = axes(c - b, bend) @ axes(fore, hinge).T
            mine = axes(head[f"middle1_{s}"] - head[f"hand_{s}"], head[f"pinky1_{s}"] - head[f"index1_{s}"])
            their = axes(at[f"middle_01_{s}"] - c, at[f"pinky_01_{s}"] - at[f"index_01_{s}"])
            fit[f"hand_{s}"] = their @ mine.T
            for f in ("thumb", "index", "middle", "ring", "pinky"):
                for k in (1, 2, 3):
                    n, m = f"{f}{k}_{s}", f"{f}_0{k}_{s}"
                    end = head[f"{f}{k+1}_{s}"] if k < 3 else tail[n]
                    far = at[f"{f}_0{k+1}_{s}"] if k < 3 else at[f"{f}_04_leaf_{s}"]
                    d = fit[f"hand_{s}"] @ (end - head[n])
                    fit[n] = between(d, far - at[m]) @ fit[f"hand_{s}"]
            toe = lambda p, q: (q - p) * [1, 0, 1]
            f = axes(toe(at[f"foot_{s}"], at[f"ball_{s}"]), [0, 1, 0]) @ axes(toe(head[f"foot_{s}"], head[f"toes_{s}"]), [0, 1, 0]).T
            fit[f"foot_{s}"] = fit[f"toes_{s}"] = f
            for n, end, m, far in ((f"thigh_{s}", f"shin_{s}", f"thigh_{s}", f"calf_{s}"), (f"shin_{s}", f"foot_{s}", f"calf_{s}", f"foot_{s}")):
                fit[n] = axes(at[far] - at[m], at[f"ball_{s}"] - at[f"foot_{s}"]) @ axes(head[end] - head[n], head[f"toes_{s}"] - head[f"foot_{s}"]).T
        self.fit = fit
        leg = lambda p, a, b, c: np.linalg.norm(p[a] - p[b]) + np.linalg.norm(p[b] - p[c])
        self.scale = leg(head, "thigh_l", "shin_l", "foot_l") / leg(at, "thigh_l", "calf_l", "foot_l")

    def solve(self, motion):
        """World places of all joints of a Motion."""
        n = motion.count
        at = {}
        for j in self.names:
            p = self.parent[j]
            if p is None: at[j] = motion.hips
            else: at[j] = at[p] + np.einsum("tij,j->ti", motion.turns[self.owner(p, motion)], self.head[j] - self.head[p])
        return at

    def owner(self, j, motion):
        while j not in motion.turns: j = self.parent[j]
        return j


class Motion:
    """World turns of joints over time, the place of the hips, and whether the clip is a loop."""

    def __init__(self, figure, turns, hips, length, loop=True):
        self.figure, self.turns, self.hips, self.length, self.loop = figure, turns, hips, length, loop
        self.count = len(hips)
        self.places = {}  # joints that also move: places relative to the parent

    @property
    def times(self): return np.linspace(0, self.length, self.count)

    def copy(self):
        return Motion(self.figure, {k: v.copy() for k, v in self.turns.items()}, self.hips.copy(), self.length, self.loop)

    def local(self):
        """Turns relative to the parent, for the file; also of the joints that share a twist."""
        f, out = self.figure, {}
        for j in f.names:
            if j not in self.turns: continue
            p = f.parent[j]
            while p is not None and p not in self.turns: p = f.parent[p]
            out[j] = self.turns[j] if p is None else np.swapaxes(self.turns[p], -1, -2) @ self.turns[j]
        for s in "lr":
            d = unit(f.head[f"hand_{s}"] - f.head[f"forearm_{s}"])
            out[f"foretwist_{s}"] = turn(np.tile(d, (self.count, 1)), np.degrees(twist(out[f"hand_{s}"], d)) * .55)
            for n, q, end, share in (("upperarm", "uparmtwist", "forearm", -.6), ("thigh", "thightwist", "shin", -.5)):
                d = unit(f.head[f"{end}_{s}"] - f.head[f"{n}_{s}"])
                out[f"{q}_{s}"] = turn(np.tile(d, (self.count, 1)), np.degrees(twist(out[f"{n}_{s}"], d)) * share)
        return out

    # Changes of a pose. `amount` is a number or one per moment.
    def bend(self, joint, m, below=True, amount=None):
        """Turns a joint in the room of the figure; everything below it moves along."""
        f = self.figure
        m = np.broadcast_to(np.asarray(m, float), (self.count, 3, 3))
        if amount is not None: m = slerp(np.broadcast_to(np.eye(3), m.shape), m, np.broadcast_to(amount, self.count))
        for j in self.turns:
            k = j
            while k is not None and k != joint: k = f.parent[k]
            if k == joint and (below or j == joint): self.turns[j] = m @ self.turns[j]
        return self

    def reach(self, side, target, limb="leg", hold=True, amount=1., pole=None):
        """Puts the ankle or the wrist to `target` (t, 3): turns the two bones above it and keeps the foot or hand as it is."""
        f = self.figure
        a, b, c = ("thigh", "shin", "foot") if limb == "leg" else ("upperarm", "forearm", "hand")
        a, b, c = f"{a}_{side}", f"{b}_{side}", f"{c}_{side}"
        at = f.solve(self)
        A, B, C = at[a], at[b], at[c]
        T = C + (np.asarray(target, float) - C) * np.reshape(np.broadcast_to(amount, self.count), (-1, 1))
        l1, l2 = np.linalg.norm(f.head[b] - f.head[a]), np.linalg.norm(f.head[c] - f.head[b])
        d = T - A
        l = np.linalg.norm(d, axis=1)
        far = np.clip(l, abs(l1 - l2) + .01, (l1 + l2) * .9995)
        n = unit(d)
        T = A + n * far[:, None]
        was = B - A if pole is None else np.broadcast_to(np.asarray(pole, float), A.shape)
        pole = unit(was - n * (was * n).sum(1, keepdims=True))
        x = (far * far + l1 * l1 - l2 * l2) / (2 * far)
        y = np.sqrt(np.maximum(l1 * l1 - x * x, 0))
        K = A + n * x[:, None] + pole * y[:, None]
        keep = {j: self.turns[j].copy() for j in self.turns if self.under(j, c)}
        self.turns[a] = between(B - A, K - A) @ self.turns[a]
        self.turns[b] = between(C - B, T - K) @ self.turns[b]
        if hold: self.turns.update(keep)
        return self

    def under(self, j, top):
        while j is not None and j != top: j = self.figure.parent[j]
        return j == top

    def replace(self, other, joints):
        """Takes the turns of these joints and all below them from another motion, relative to their parents."""
        f = self.figure
        o = other.sample(self.count)
        for j in f.names:
            if j in self.turns and any(self.under(j, t) for t in joints):
                p = f.parent[j]
                while p not in self.turns: p = f.parent[p]
                self.turns[j] = self.turns[p] @ np.swapaxes(o.turns[p], -1, -2) @ o.turns[j]
        return self

    def sample(self, count, length=None):
        if count == self.count and length is None: return self
        x = np.linspace(0, self.count - 1, count)
        i = np.minimum(x.astype(int), max(self.count - 2, 0))
        t = x - i
        k = np.minimum(i + 1, self.count - 1)
        hips = self.hips[i] * (1 - t[:, None]) + self.hips[k] * t[:, None]
        return Motion(self.figure, {j: slerp(v[i], v[k], t) for j, v in self.turns.items()}, hips, length or self.length, self.loop)

    def cut(self, a, b):
        """The part between two moments in seconds."""
        i, k = int(round(a / self.length * (self.count - 1))), int(round(b / self.length * (self.count - 1)))
        return Motion(self.figure, {j: v[i:k + 1] for j, v in self.turns.items()}, self.hips[i:k + 1], self.length * (k - i) / (self.count - 1), False)

    def still(self, at=0., count=2, length=1.):
        i = int(round(at / max(self.length, 1e-9) * (self.count - 1)))
        return Motion(self.figure, {j: np.repeat(v[i:i + 1], count, 0) for j, v in self.turns.items()}, np.repeat(self.hips[i:i + 1], count, 0), length, True)

    def mix(self, other, share):
        """Goes over to another motion of the same number of moments; share 0..1 for each moment."""
        o = other.sample(self.count)
        s = np.broadcast_to(np.asarray(share, float), self.count)
        for j in self.turns: self.turns[j] = slerp(self.turns[j], o.turns[j], s)
        self.hips = self.hips * (1 - s[:, None]) + o.hips * s[:, None]
        return self

    def then(self, other, overlap=.2):
        """Another motion after this one, with a soft change."""
        n = max(int(overlap * FPS), 1)
        n = min(n, self.count - 1, other.count - 1)
        s = np.linspace(0, 1, n + 1)
        s = s * s * (3 - 2 * s)
        a, b = self.cut_rows(self.count - 1 - n, self.count), other.cut_rows(0, n + 1)
        a.mix(b, s)
        turns = {j: np.concatenate([self.turns[j][:self.count - 1 - n], a.turns[j], other.turns[j][n + 1:]]) for j in self.turns}
        hips = np.concatenate([self.hips[:self.count - 1 - n], a.hips, other.hips[n + 1:]])
        return Motion(self.figure, turns, hips, (len(hips) - 1) / FPS, False)

    def cut_rows(self, a, b):
        return Motion(self.figure, {j: v[a:b].copy() for j, v in self.turns.items()}, self.hips[a:b].copy(), max(b - a - 1, 1) / FPS, False)

    def close(self):
        """Lets the last moment of a loop equal the first."""
        n = self.count
        s = np.linspace(0, 1, n)
        s = np.clip((s - .6) / .4, 0, 1)
        s = s * s * (3 - 2 * s)
        for j, v in self.turns.items():
            gap = v[0] @ v[-1].T
            self.turns[j] = slerp(np.broadcast_to(np.eye(3), v.shape), np.broadcast_to(gap, v.shape), s) @ v
        self.hips = self.hips + (self.hips[0] - self.hips[-1])[None] * s[:, None]
        self.loop = True
        return self


def carry_over(figure, name, start=0., end=None, loop=True):
    """A clip of the source on our skeleton, with its feet where they belong."""
    c = Clip(name, start, end)
    figure.align(c.rest)
    turns, at = c.rest
    out = {j: c.turns[s] @ turns[s].T @ figure.fit[j] for j, s in PAIRS.items()}
    k = figure.scale
    rest = figure.head
    middle = (rest["thigh_l"] + rest["thigh_r"]) / 2 - rest["hips"]
    their = (at["thigh_l"] + at["thigh_r"]) / 2
    # The middle between the hip joints follows that of the source.
    hub = (c.places["thigh_l"] + c.places["thigh_r"]) / 2 * k
    low = rest["foot_l"][1] - at["foot_l"][1] * k
    hub = hub + [0, low, 0]
    hips = hub - np.einsum("tij,j->ti", out["hips"], middle)
    m = Motion(figure, out, hips, c.length, loop)
    for s in "lr":
        lift = rest[f"foot_{s}"][1] - at[f"foot_{s}"][1] * k
        m.reach(s, c.places[f"foot_{s}"] * k + [0, lift, 0])
    return m


# --- Feet --------------------------------------------------------------------------------------------------------------

def soles(motion):
    """Places of heel, ball and ankle of both feet."""
    f = motion.figure
    at = f.solve(motion)
    out = {}
    for s in "lr":
        ankle, toes = f.head[f"foot_{s}"], f.head[f"toes_{s}"]
        heel = np.array([ankle[0], 0, ankle[2] + .045])
        ball = np.array([toes[0], 0, toes[2]])
        put = lambda p: at[f"foot_{s}"] + np.einsum("tij,j->ti", motion.turns[f"foot_{s}"], p - ankle)
        out[s] = put(heel), put(ball), at[f"foot_{s}"]
    return out


def standing(motion, height=.035):
    """Which moments each foot stands, and how fast it goes backwards then (metres per second)."""
    out = {}
    dt = motion.length / (motion.count - 1)
    for s, (heel, ball, ankle) in soles(motion).items():
        low = np.minimum(heel[:, 1], ball[:, 1])
        point = np.where((heel[:, 1] < ball[:, 1])[:, None], heel, ball)
        both = (heel + ball) / 2
        v = np.gradient(both[:, 2], dt)
        on = low < low.min() + height
        out[s] = on, v, low
    return out


def knees(motion):
    """How far each knee is bent, in degrees."""
    at = motion.figure.solve(motion)
    out = {}
    for s in "lr":
        a, b = unit(at[f"shin_{s}"] - at[f"thigh_{s}"]), unit(at[f"foot_{s}"] - at[f"shin_{s}"])
        out[s] = np.degrees(np.arccos(np.clip((a * b).sum(1), -1, 1)))
    return out


def tall(motion, knee=6., sway=.65):
    """Raises the hips until the straightest standing knee is bent by `knee` degrees; the feet stay where they are.
    `sway`: how much the hips also rise over each standing leg, as they do in walking."""
    f = motion.figure
    at, st = f.solve(motion), standing(motion, .02)
    free = np.full(motion.count, 9.)
    for s in "lr":
        l1, l2 = (np.linalg.norm(f.head[f"{b}_{s}"] - f.head[f"{a}_{s}"]) for a, b in (("thigh", "shin"), ("shin", "foot")))
        d = at[f"thigh_{s}"] - at[f"foot_{s}"]
        bent = np.where(st[s][0], knee, min(knee, 3.))
        long_ = l1 * l1 + l2 * l2 + 2 * l1 * l2 * np.cos(np.radians(bent))
        free = np.minimum(free, np.sqrt(np.maximum(long_ - d[:, 0] ** 2 - d[:, 2] ** 2, 0)) - d[:, 1])
    n = motion.count - 1 if motion.loop else motion.count
    q = free[:n]
    get = (lambda k: np.roll(q, k)) if motion.loop else (lambda k: q[np.clip(np.arange(n) - k, 0, n - 1)])
    q = np.min([get(k) for k in range(-3, 4)], 0)
    q = sum(get(k) * w for k, w in zip(range(-3, 4), np.array([1, 3, 6, 7, 6, 3, 1]) / 27))
    q = q.min() + (q - q.min()) * sway
    if motion.loop: q = np.append(q, q[0])
    motion.hips = motion.hips + np.clip(q, -.05, .30)[:, None] * [0, 1, 0]
    for s in "lr": motion.reach(s, at[f"foot_{s}"])
    return motion


def narrow(motion, share=.35):
    """Brings the feet of somebody who stands closer together, from front to back."""
    at = motion.figure.solve(motion)
    a, b = at["foot_l"], at["foot_r"]
    mid = (a + b) / 2
    for s, p in (("l", a), ("r", b)):
        motion.reach(s, np.stack([p[:, 0], p[:, 1], mid[:, 2] + (p[:, 2] - mid[:, 2]) * share], 1))
    return tall(motion, 5)


def pace(motion, speed, slack=1.12, lift=True, knee=None, time=None):
    """Lets the standing feet slide back at exactly `speed`: first by the time that the clip takes, then by longer steps.

    time: seconds for two steps. Without it both share the change, up to `slack`."""
    st = standing(motion)
    v = np.median(np.concatenate([v[on & (v > .3 * np.percentile(v, 90))] for on, v, _ in st.values()]))
    want = speed / v
    tempo = motion.length / time if time else np.clip(want ** .5, 1 / slack, slack)
    motion.length /= tempo
    stride = want / tempo
    f = motion.figure
    at = f.solve(motion)
    dt = motion.length / (motion.count - 1)
    st = standing(motion)
    goal = {}
    for s in "lr":
        ankle = at[f"foot_{s}"].copy()
        mid = np.zeros(motion.count) + (at["hips"][:, 2]).mean()
        ankle[:, 2] = mid + (ankle[:, 2] - mid) * stride
        heel, ball, was = soles(motion)[s]
        contact = (heel + ball) / 2
        contact = contact[:, 2] - was[:, 2] + ankle[:, 2]
        low = st[s][2]
        on = low < low.min() + .028
        n = motion.count - 1  # the last moment equals the first
        on, z = on[:n], contact[:n]
        fix, weight = np.zeros(n), np.zeros(n)
        if 2 < on.sum() < n:
            first = next(i for i in range(n) if on[i] and not on[i - 1])
            runs, i = [], 0
            while i < n:
                k = (first + i) % n
                if on[k]:
                    j = i
                    while j < n and on[(first + j) % n]: j += 1
                    runs.append(np.arange(i, j) + first)
                    i = j
                else: i += 1
            for r in runs:
                if len(r) < 3: continue
                idx = r % n
                line = speed * dt * (r - r.mean())
                fix[idx] = z[idx].mean() + line - z[idx]
                weight[idx] = 1
            # In the air the correction goes over from one step to the next.
            known = np.nonzero(weight)[0]
            grid = np.concatenate([known - n, known, known + n])
            vals = np.tile(fix[known], 3)
            fix = np.interp(np.arange(n), grid, vals)
        ankle[:n, 2] += fix
        ankle[n] = ankle[0]
        if lift:  # nobody walks below the ground
            under = np.minimum(low, 0)
            ankle[:, 1] -= under
        goal[s] = ankle
    for s in "lr": motion.reach(s, goal[s])
    if knee is not None: tall(motion, knee)
    return motion


def settle(motion, amount=1.):
    """Moves the hips so that the lowest point of the feet touches the ground at every moment."""
    low = np.min([np.minimum(h[:, 1], b[:, 1]) for h, b, _ in soles(motion).values()], axis=0)
    motion.hips[:, 1] -= low * amount
    return motion


# --- Files -------------------------------------------------------------------------------------------------------------

def thin(times, values, limit):
    """Leaves out moments that lie on the line between their neighbours."""
    n = len(times)
    if np.abs(values - values[0]).max() < limit * .7: return times[:1], values[:1]
    keep, first = [0], 0
    while first < n - 1:
        last = min(first + 12, n - 1)
        while last > first + 1:
            t = (times[first:last + 1] - times[first]) / (times[last] - times[first])
            line = values[first] * (1 - t[:, None]) + values[last] * t[:, None]
            if np.abs(line - values[first:last + 1]).max() < limit: break
            last -= 1
        keep.append(last)
        first = last
    return times[keep], values[keep]


def write(glb, name, motion, joints, extra=None):
    """Adds a clip to a file. `extra`: turns of more joints relative to their parents, such as of the face."""
    local = motion.local()
    if extra: local.update({k: np.broadcast_to(v, (motion.count, 3, 3)) for k, v in extra.items()})
    t = motion.times
    out = []
    for j, m in local.items():
        if j not in joints: continue
        q = quaternion(m)
        for i in range(1, len(q)):
            if q[i] @ q[i - 1] < 0: q[i] = -q[i]
        a, v = thin(t, q, .0006 if j in ("hips", "spine", "thigh_l", "thigh_r", "shin_l", "shin_r") else .0012)
        out.append((joints[j], "rotation", v, a))
    a, v = thin(t, motion.hips, .0008)
    if a[-1] != t[-1]: a, v = np.r_[a, t[-1]], np.r_[v, v[-1:]]  # the clip keeps its length
    out.append((joints["hips"], "translation", v, a))
    for j, v in motion.places.items():
        if j in joints:
            a, v = thin(t, v, .0008)
            out.append((joints[j], "translation", v, a))
    glb.animation(name, t, out)


# --- Loose cloth ---------------------------------------------------------------------------------------------------------

def leg_point(places, side, u):
    """A place on the leg: u = 0 the hip, 1 the knee, 2 the ankle. Also the direction of that bone."""
    a, b, c = places[f"thigh_{side}"], places[f"shin_{side}"], places[f"foot_{side}"]
    if u <= 1: return a + (b - a) * u, unit(b - a)
    # A foot that is lifted far back comes out of the cloth, which hangs down from the calf.
    d, down = unit(c - b), np.array([0, -1., 0])
    steep = np.degrees(np.arccos(np.clip(d @ down, -1, 1)))
    if np.ndim(steep) and steep.max() > 48:
        side = unit(d - (d @ down)[:, None] * down)
        t = np.radians(np.minimum(steep, 48 + (steep - 48) * .25))
        d = np.where((steep > 48)[:, None], down * np.cos(t)[:, None] + side * np.sin(t)[:, None], d)
    return b + d * np.linalg.norm(c - b, axis=1, keepdims=True) * (u - 1), d


def skirts(motion, radius=(.088, .066, .058)):
    """Turns the chains of a skirt so that it lies tight around both legs and falls between them."""
    f = motion.figure
    ways = sorted({int(n.split("_")[1]) for n in f.names if n.startswith("skirt_")})
    if not ways: return motion
    levels = max(int(n.split("_")[2]) for n in f.names if n.startswith("skirt_"))
    place = lambda w, k: f.head[f"skirt_{w}_{k}"] if k <= levels else f.tail[f"skirt_{w}_{levels}"]
    rest = {k: v[None] for k, v in f.head.items()}
    now = f.solve(motion)
    n = motion.count
    H = motion.turns["hips"]
    legs = [f.head["thigh_l"][1], f.head["shin_l"][1], f.head["foot_l"][1]]
    fans = np.linspace(-1.35, 1.35, 23)

    def ring(at, turns_, u, way0):
        """Distance from the middle of both legs to the tight string around them, in the direction of a chain."""
        (l, dl), (r, dr) = leg_point(at, "l", u), leg_point(at, "r", u)
        down = unit(dl + dr + .4 * np.einsum("tij,j->ti", turns_, np.array([0, -1., 0])))
        base = np.einsum("tij,j->ti", turns_, np.array([0, -1., 0]))
        d = np.einsum("tij,tj->ti", between(base, down), np.einsum("tij,j->ti", turns_, way0))
        d = unit(d - down * (d * down).sum(1, keepdims=True))
        e = np.cross(down, d)
        mid = (l + r) / 2
        rr = np.interp(u, [0, 1, 2], radius)
        # The string is long and thin when one leg is in front: each chain goes to the farthest place of its part.
        place_, share = 0, 0
        for turn_ in np.radians([-24, -12, 0, 12, 24]):
            best = np.full(len(l), 9.)
            for a in fans:
                q = d * np.cos(a + turn_) + e * np.sin(a + turn_)
                h = np.maximum(((l - mid) * q).sum(1), ((r - mid) * q).sum(1)) + rr
                best = np.minimum(best, h / np.cos(a))
            weight = np.exp(best * 60)
            place_ = place_ + (d * np.cos(turn_) + e * np.sin(turn_)) * (best * weight)[:, None]
            share = share + weight
        place_ = place_ / share[:, None]
        far = np.linalg.norm(place_, axis=1)
        return mid, place_ / far[:, None], far
    eye = np.eye(3)[None]
    for w in ways:
        way0 = place(w, levels) - [0, place(w, levels)[1], f.head["hips"][2]]
        way0 = unit(way0 * [1, 0, 1])
        goals = []
        for k in range(2, levels + 2):
            p = place(w, k)
            u = float(np.interp(-p[1], [-legs[0], -legs[1], -legs[2]], [0, 1, 2]))
            mid0, _, r0 = ring(rest, eye, u, way0)
            flat = (p - mid0[0]) * [1, 0, 1]
            gap = max(float(np.linalg.norm(flat)) - float(r0[0]), .004)
            mid, d, r = ring(now, H, u, way0)
            wide = np.maximum(r - r0[0], 0)
            goals.append(mid + d * (r + wide * .07 + np.maximum(gap - wide * .5, .014))[:, None])
        turns_, p = H, now["hips"] + np.einsum("tij,j->ti", H, place(w, 1) - f.head["hips"])
        for k in range(1, levels + 1):
            bone = place(w, k + 1) - place(w, k)
            was = np.einsum("tij,j->ti", turns_, bone)
            turns_ = between(was, goals[k - 1] - p) @ turns_
            motion.turns[f"skirt_{w}_{k}"] = turns_
            p = p + np.einsum("tij,j->ti", turns_, bone)
    return motion


def dangle(motion, chains, loose=.8):
    """Loose ends hang down when the body leans forward."""
    f = motion.figure
    for name in chains:
        if f"{name}1" not in f.names: continue
        c = motion.turns["chest"]
        down = np.tile([0, -1., 0], (motion.count, 1))
        front = np.einsum("tij,j->ti", c, np.array([0, 0, -1.]))
        lean = np.clip(-front[:, 1] / .5, 0, 1) if not name.startswith("sari") else np.clip(front[:, 1] / .5, 0, 1)
        share = np.where(-front[:, 1] > .85, 0, lean) * loose
        if name.startswith("sari"):  # lies along the back, however it bends
            at = f.solve(motion)
            down = unit(at["hips"] - at["chest"] + np.einsum("tij,j->ti", motion.turns["hips"], np.array([0, 0, .10])))
            share = np.clip(-front[:, 1] / .35, 0, 1) * .95
        k = 1
        turns_ = c
        while f"{name}{k}" in f.names:
            bone = f.head[f"{name}{k+1}"] - f.head[f"{name}{k}"] if f"{name}{k+1}" in f.names else np.array([0, -1., 0])
            was = unit(np.einsum("tij,j->ti", c, bone))
            goal = unit(was * (1 - share[:, None]) + down * share[:, None])
            motion.turns[f"{name}{k}"] = between(was, goal) @ c
            k += 1
    return motion
