"""Bodies for the cast: reads MakeHuman's CC0 data files, shapes a person and gives a skeleton with few joints.

Only data is used (base mesh, shape targets, joint weights, fitted clothes). Lengths become metres, y is up and the
front is -z, as in the engine.
"""
from pathlib import Path
import json
import os
import numpy as np

# The folders come from people_fetch.py.
SOURCE = Path(os.environ.get("PEOPLE_SOURCE", Path(__file__).resolve().parents[3] / "build" / "people-source"))
DATA = SOURCE / "mh" / "makehuman" / "data"
PACK = SOURCE / "pack"
SCALE = np.array([-.1, .1, -.1])  # the files have decimetres and the front at +z


def read_obj(path):
    """Points, UVs, and faces by group: corners (n, 4) of points and UVs. A triangle repeats its last corner."""
    v, vt, groups, group = [], [], {}, "body"
    for line in open(path, errors="replace"):
        k = line.split()
        if not k: continue
        if k[0] == "v": v.append([float(a) for a in k[1:4]])
        elif k[0] == "vt": vt.append([float(a) for a in k[1:3]])
        elif k[0] == "g": group = k[1] if len(k) > 1 else "body"
        elif k[0] == "f":
            c = [a.split("/") for a in k[1:]]
            for i in range(1, len(c) - 1, 2):
                q = [c[0], c[i], c[i + 1], c[min(i + 2, len(c) - 1)]]
                groups.setdefault(group, []).append([[int(a[0]) - 1, int(a[1]) - 1 if len(a) > 1 and a[1] else 0] for a in q])
    out = {}
    for g, f in groups.items():
        f = np.array(f)
        out[g] = (f[:, :, 0], f[:, :, 1])
    return np.array(v), np.array(vt) if vt else np.zeros((1, 2)), out


class Base:
    def __init__(self):
        self.v, self.vt, self.groups = read_obj(DATA / "3dobjs" / "base.obj")
        self.rig = json.load(open(DATA / "rigs" / "default.mhskel"))
        self.weights = json.load(open(DATA / "rigs" / "default_weights.mhw"))["weights"]
        self.targets = {}

    def target(self, name):
        if name not in self.targets:
            path = DATA / "targets" / (name + ".target")
            if not path.exists(): raise KeyError(name)
            rows = np.array([l.split() for l in open(path) if l.strip() and l[0] != "#"], float)
            self.targets[name] = (rows[:, 0].astype(int), rows[:, 1:4]) if len(rows) else (np.zeros(0, int), np.zeros((0, 3)))
        return self.targets[name]


BASE = None


def base():
    global BASE
    if BASE is None: BASE = Base()
    return BASE


def mix(value, names, at):
    """Shares of the two neighbours of `value`, for example of an age between young and old."""
    value = float(np.clip(value, at[0], at[-1]))
    out = {}
    for i in range(len(at) - 1):
        if at[i] <= value <= at[i + 1]:
            t = (value - at[i]) / (at[i + 1] - at[i])
            out[names[i]], out[names[i + 1]] = 1 - t, t
            break
    return {k: s for k, s in out.items() if s > 1e-4}


def shape(sex=0., age=25., muscle=.5, weight=.5, height=.5, proportions=.5, race=(.12, .18, .7), cup=.5, firm=.5, detail=None):
    """All points of the base mesh for one person, still in decimetres. sex: 0 woman, 1 man. race: african, asian, caucasian."""
    b = base()
    p = b.v.copy()

    def add(name, s):
        if s:
            i, d = b.target(name)
            p[i] += d * s

    sexes = {k: s for k, s in (("female", 1 - sex), ("male", sex)) if s > 0}
    ages = mix(age, ["baby", "child", "young", "old"], [1, 11, 25, 85])
    muscles = mix(muscle, ["minmuscle", "averagemuscle", "maxmuscle"], [0, .5, 1])
    weights = mix(weight, ["minweight", "averageweight", "maxweight"], [0, .5, 1])
    for g, a in sexes.items():
        for y, c in ages.items():
            for r, s in zip(("african", "asian", "caucasian"), race): add(f"macrodetails/{r}-{g}-{y}", a * c * s)
            for m, e in muscles.items():
                for w, f in weights.items():
                    s = a * c * e * f
                    tail = f"{g}-{y}-{m}-{w}"
                    add(f"macrodetails/universal-{tail}", s)
                    if height != .5:
                        add(f"macrodetails/height/{tail}-" + ("max" if height > .5 else "min") + "height", s * abs(height - .5) * 2)
                    if proportions != .5:
                        add(f"macrodetails/proportions/{tail}-" + ("ideal" if proportions > .5 else "uncommon") + "proportions",
                            s * abs(proportions - .5) * 2)
                    if g == "female" and y != "baby":
                        for u, h in mix(cup, ["mincup", "averagecup", "maxcup"], [0, .5, 1]).items():
                            for q, k in mix(firm, ["minfirmness", "averagefirmness", "maxfirmness"], [0, .5, 1]).items():
                                try: add(f"breast/{tail}-{u}-{q}", s * h * k)
                                except KeyError: pass
    for name, s in (detail or {}).items():
        both = "/*-" in name  # left and right
        for n in ([name.replace("*", "l"), name.replace("*", "r")] if both else [name]): add(n, s)
    return p


# --- Skeleton ------------------------------------------------------------------------------------------------------
# Our joint: parent, the bone of the file whose head is its place, and the bones whose weights it takes over.
JOINTS = {
    "hips": (None, "spine05", ["root", "pelvis.L", "pelvis.R", "spine05"]),
    "spine": ("hips", "spine04", ["spine04"]),
    "torso": ("spine", "spine03", ["spine03", "breast.L", "breast.R", "spine02"]),
    "chest": ("torso", "spine02", ["spine01"]),
    "neck": ("chest", "neck01", ["neck01", "neck02"]),
    "head": ("neck", "neck03", ["neck03", "head"]),
}
for _s, _t in (("l", "L"), ("r", "R")):
    _j = lambda n, s=_s: f"{n}_{s}"
    JOINTS.update({
        _j("clavicle"): ("chest", f"clavicle.{_t}", [f"clavicle.{_t}", f"shoulder01.{_t}"]),
        _j("upperarm"): (_j("clavicle"), f"upperarm01.{_t}", [f"upperarm02.{_t}"]),
        _j("uparmtwist"): (_j("upperarm"), f"upperarm01.{_t}", [f"upperarm01.{_t}"]),  # turns back a part of the twist
        _j("forearm"): (_j("upperarm"), f"lowerarm01.{_t}", [f"lowerarm01.{_t}"]),
        _j("foretwist"): (_j("forearm"), f"lowerarm02.{_t}", [f"lowerarm02.{_t}"]),
        _j("hand"): (_j("forearm"), f"wrist.{_t}", [f"wrist.{_t}"] + [f"metacarpal{i}.{_t}" for i in range(1, 5)]),
    })
    for _i, _n in enumerate(("thumb", "index", "middle", "ring", "pinky"), 1):
        for _k in (1, 2, 3):
            JOINTS[_j(f"{_n}{_k}")] = (_j("hand") if _k == 1 else _j(f"{_n}{_k-1}"), f"finger{_i}-{_k}.{_t}", [f"finger{_i}-{_k}.{_t}"])
    JOINTS.update({
        _j("thigh"): ("hips", f"upperleg01.{_t}", [f"upperleg02.{_t}"]),
        _j("thightwist"): (_j("thigh"), f"upperleg01.{_t}", [f"upperleg01.{_t}"]),
        _j("shin"): (_j("thigh"), f"lowerleg01.{_t}", [f"lowerleg01.{_t}", f"lowerleg02.{_t}"]),
        _j("foot"): (_j("shin"), f"foot.{_t}", [f"foot.{_t}"]),
        _j("toes"): (_j("foot"), f"toe3-1.{_t}", [f"toe{i}-{k}.{_t}" for i in range(1, 6) for k in (1, 2, 3) if (i, k) != (1, 3)]),
        _j("eye"): ("head", f"eye.{_t}", [f"eye.{_t}"]),
        _j("lidup"): ("head", f"eye.{_t}", [f"orbicularis03.{_t}"]),
        _j("liddown"): ("head", f"eye.{_t}", [f"orbicularis04.{_t}"]),
        _j("browin"): ("head", f"oculi01.{_t}", [f"oculi01.{_t}"]),
        _j("browout"): ("head", f"oculi02.{_t}", [f"oculi02.{_t}", f"temporalis01.{_t}"]),
        _j("cheek"): ("head", f"levator05.{_t}", [f"levator0{i}.{_t}" for i in (2, 3, 4, 5)] +
                      [f"temporalis02.{_t}", f"special06.{_t}", f"special05.{_t}"]),
        _j("mouth"): ("head", f"risorius03.{_t}", [f"risorius03.{_t}", f"risorius02.{_t}"] + [f"oris0{i}.{_t}" for i in (3, 4, 7)]),
    })
JOINTS.update({
    "jaw": ("head", "jaw", ["jaw", "special04"] + [f"tongue0{i}" for i in range(5)] + [f"tongue0{i}.{t}" for i in (5, 6, 7) for t in "LR"]),
    "lipup": ("head", "oris05", ["oris05", "oris06", "special01", "special03", "levator06.L", "levator06.R"]),
    "lipdown": ("jaw", "oris01", ["oris01", "oris02", "oris06.L", "oris06.R"]),
})


def order():
    out = []

    def visit(p):
        for n, (q, *_) in JOINTS.items():
            if q == p:
                out.append(n)
                visit(n)
    visit(None)
    return out


class Skeleton:
    """Places of the joints for one shaped body, and the weights of all points of the base mesh."""

    def __init__(self, points):
        rig = base().rig
        place = lambda key: points[rig["joints"][key]].mean(0) * SCALE
        self.names = order()
        self.parent = {n: JOINTS[n][0] for n in self.names}
        self.head = {n: place(rig["bones"][JOINTS[n][1]]["head"]) for n in self.names}
        self.tail = {n: place(rig["bones"][JOINTS[n][1]]["tail"]) for n in self.names}
        for s, t in (("l", "L"), ("r", "R")):
            for n, last in (("upperarm", "upperarm02"), ("forearm", "lowerarm02"), ("thigh", "upperleg02"), ("shin", "lowerleg02")):
                self.tail[f"{n}_{s}"] = place(rig["bones"][f"{last}.{t}"]["tail"])
            self.tail[f"hand_{s}"] = self.head[f"middle1_{s}"]
        self.index = {n: i for i, n in enumerate(self.names)}

    def add(self, name, parent, place):
        """One more joint, for a loose end of the clothes."""
        self.names.append(name)
        self.index[name] = len(self.names) - 1
        self.parent[name], self.head[name] = parent, np.asarray(place, float)

    def weights(self):
        b = base()
        w = np.zeros((len(b.v), len(self.names)), np.float32)
        owner = {m: n for n in self.names for m in JOINTS[n][2]}
        for bone, pairs in b.weights.items():
            a = np.array(pairs)
            w[a[:, 0].astype(int), self.index[owner[bone]]] += a[:, 1]
        return w / np.maximum(w.sum(1, keepdims=True), 1e-6)


class Fitted:
    """A thing from the asset pack (clothes, hair, teeth) that follows the shape of the body."""

    def __init__(self, folder, name=None):
        path = PACK / folder
        name = name or next(path.glob("*.mhclo")).stem
        rows, reading, self.scales, obj, self.hidden = [], None, {}, None, []
        for line in open(path / (name + ".mhclo"), errors="replace"):
            k = line.split()
            if not k or k[0].startswith("#"): continue
            if k[0] == "obj_file": obj = k[1]
            elif k[0] in ("x_scale", "y_scale", "z_scale"): self.scales["xyz".index(k[0][0])] = (int(k[1]), int(k[2]), float(k[3]))
            elif k[0] == "verts": reading = "verts"
            elif k[0] == "delete_verts": reading = "delete"
            elif reading == "verts" and k[0].lstrip("-").isdigit():
                rows.append(([int(k[0])] * 3 + [1, 0, 0, 0, 0, 0]) if len(k) == 1 else [float(a) for a in k[:9]])
            elif reading == "delete" and k[0].isdigit():
                i = 0
                while i < len(k):
                    a = int(k[i])
                    if i + 2 < len(k) and k[i + 1] == "-":
                        self.hidden += range(a, int(k[i + 2]) + 1)
                        i += 3
                    else:
                        self.hidden.append(a)
                        i += 1
            elif rows and not k[0].lstrip("-").isdigit(): reading = None
        r = np.array(rows, float)
        self.at, self.share, self.offset = r[:, :3].astype(int), r[:, 3:6], r[:, 6:9]
        _, self.vt, self.groups = read_obj(path / obj)
        self.faces = tuple(np.concatenate([g[i] for g in self.groups.values()]) for i in (0, 1))

    def points(self, body):
        s = np.ones(3)
        for i, (a, b, d) in self.scales.items(): s[i] = abs(body[a, i] - body[b, i]) / d
        return (body[self.at] * self.share[:, :, None]).sum(1) + self.offset * s

    def weights(self, w):
        out = (w[self.at] * np.maximum(self.share, 0)[:, :, None]).sum(1)
        return out / np.maximum(out.sum(1, keepdims=True), 1e-6)
