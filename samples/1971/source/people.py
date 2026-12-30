"""Makes the people of the game: python3 people.py [names]. See ARCHITECTURE.md."""
import json
import sys
import time
from pathlib import Path
import numpy as np
import people_far
import people_hair as hair
import people_human as human
import people_skin as skin
import people_surface as surface
import people_wear as wear
from people_cloth import Cloth
from people_mesh import (Glb, Part, Surface, islands, load_image, noise, normals, pack, sample, save_image, save_normals,
                         smooth, triangles, unit)
from people_motion import axes, between, euler
from people_wear import Garment, color, merge

ROOT = Path(__file__).resolve().parents[1]
IMAGES, MODELS, MATERIALS = ROOT / "images", ROOT / "models", ROOT / "materials"

MAN, OLDER, OLD = ("young_man", "young_man_dark"), ("man", "man_dark"), ("old_man", "old_man_dark")
GIRL, WOMAN = ("young_woman", "young_woman_dark"), ("woman", "woman_dark")
guard = dict(sex=1, age=29, muscle=.60, weight=.52, height=.52, proportions=.55)
khaki = dict(shirt=(122, 112, 74), trousers=(92, 86, 60), wear="soldier", armed=True)


def tint(kind, share, tone, **more): return dict({"from": (*kind, share)}, tone=tone, **more)


people = {
    "rafiq": dict(
        body=dict(sex=1, age=24, muscle=.56, weight=.42, height=.52, proportions=.62, race=(.13, .20, .67), detail={
            "nose/nose-hump-incr": .12, "nose/nose-width3-incr": .30, "nose/nose-point-width-incr": .2, "head/head-oval": .7, "chin/chin-width-decr": .25,
            "mouth/mouth-upperlip-volume-decr": .45, "mouth/mouth-lowerlip-volume-decr": .4, "mouth/mouth-scale-horiz-incr": .25, "mouth/mouth-angles-up": .28, "eyes/*-eye-scale-incr": .12, "eyes/*-eye-eyefold-down": .3, "eyes/*-eye-bag-incr": .25,
            "cheek/*-cheek-bones-incr": .35, "cheek/*-cheek-volume-decr": .6, "eyebrows/eyebrows-angle-up": .42, "eyebrows/eyebrows-trans-up": .22, "head/head-scale-horiz-decr": .25, "ears/*-ear-wing-incr": .25}),
        skin=tint(MAN, .46, (140, 92, 63), lips=(108, 66, 52), beard=.5, wrinkles=.35, tired=.32, seed=3, cap=(26, 21, 19)),
        brows="eyebrow004", size=2048, face=1536, wear="fighter", armed=True, hair=("short", dict()), calm=5),
    "hasan": dict(
        body=dict(sex=1, age=31, muscle=.50, weight=.33, height=.49, proportions=.55, race=(.10, .06, .84), detail={
            "nose/nose-hump-incr": .55, "nose/nose-scale-vert-incr": .3, "nose/nose-point-down": .25, "head/head-rectangular": .55, "chin/chin-height-incr": .3,
            "cheek/*-cheek-bones-incr": .55, "cheek/*-cheek-volume-decr": .5, "eyes/*-eye-push1-in": .3, "forehead/forehead-scale-vert-incr": .25, "mouth/mouth-scale-vert-decr": .15,
            "eyebrows/eyebrows-trans-down": .25, "ears/*-ear-wing-incr": .4}),
        skin=tint(("young_man_b", "man_dark"), .56, (124, 80, 53), beard=.62, wrinkles=.6, tired=.34, seed=8, cap=(28, 24, 22)),
        brows="eyebrow009", size=1024, face=1024, wear="comrade", armed=True, shirt=(130, 114, 82), trousers=(48, 64, 58),
        hair=("short", dict(seed=14, part_at=-.36, top=.075, sides=.040, back=.15)), whiskers=dict(lip=.014)),
    "patrol": dict(khaki, body=dict(guard, race=(.05, .05, .9), detail={
            "nose/nose-scale-depth-incr": .3, "head/head-square": .5, "chin/chin-width-incr": .3, "head/head-fat-incr": .1, "eyes/*-eye-push2-in": .2}),
        skin=tint(MAN, .34, (156, 108, 78), beard=.5, seed=15, cap=(34, 28, 25)), brows="eyebrow004", hair=("short", dict(below=7.75, seed=3)), whiskers=dict(lip=.0095, count=110)),
    "patrol2": dict(khaki, body=dict(sex=1, age=23, muscle=.48, weight=.34, height=.47, proportions=.5, race=(.10, .16, .74), detail={
            "nose/nose-hump-incr": .3, "nose/nose-scale-horiz-incr": .2, "head/head-oval": .8, "chin/chin-prominent-incr": .2, "cheek/*-cheek-volume-decr": .5, "mouth/mouth-scale-horiz-decr": .2, "ears/*-ear-wing-incr": .5}),
        skin=tint(("young_man_b", "young_man_dark"), .50, (128, 84, 58), beard=.2, seed=16, cap=(30, 25, 23)), brows="eyebrow001", hair=("short", dict(below=7.75, seed=5)), shirt=(130, 116, 78), trousers=(98, 90, 62)),
    "patrol3": dict(khaki, body=dict(sex=1, age=44, muscle=.55, weight=.70, height=.49, proportions=.45, race=(.05, .05, .9), detail={
            "nose/nose-width2-incr": .4, "nose/nose-flaring-incr": .4, "head/head-round": .6, "head/head-fat-incr": .5, "chin/chin-jaw-drop-incr": .3, "eyes/*-eye-bag-incr": .5, "mouth/mouth-upperlip-volume-decr": .3, "neck/neck-double-incr": .3}),
        skin=tint(OLDER, .38, (152, 104, 76), beard=.6, wrinkles=.9, tired=.32, seed=17, cap=(46, 40, 37)), brows="eyebrow009", hair=("short", dict(below=7.75, seed=7)), whiskers=dict(lip=.010, count=120), shirt=(112, 104, 70), trousers=(88, 82, 58)),
    "amina": dict(
        body=dict(sex=0, age=35, muscle=.45, weight=.50, height=.50, proportions=.60, race=(.08, .14, .78), cup=.45, detail={
            "head/head-oval": .5, "nose/nose-hump-incr": .15, "nose/nose-point-width-decr": .2, "eyes/*-eye-scale-incr": .45, "cheek/*-cheek-bones-incr": .25, "mouth/mouth-lowerlip-volume-incr": .25,
            "chin/chin-width-decr": .2, "eyes/*-eye-corner1-up": .15}),
        skin=tint(GIRL, .46, (152, 103, 73), wrinkles=.35, tired=.18, red=.7, seed=21, lips=(128, 66, 54), cap=(28, 24, 22), hairline="woman"),
        brows="eyebrow001", size=1024, face=2048, wear="sari", shirt=(92, 36, 36), cloth=(48, 94, 90), edge=(186, 150, 84), stripe=(34, 74, 72),
        hair=("long", dict(seed=4)), holds="book"),
    "medic": dict(
        body=dict(sex=0, age=27, muscle=.42, weight=.42, height=.46, proportions=.55, race=(.16, .10, .74), cup=.4, detail={
            "head/head-round": .35, "nose/nose-scale-vert-decr": .3, "nose/nose-width3-incr": .3, "mouth/mouth-scale-horiz-incr": .25, "eyes/*-eye-scale-incr": .3, "cheek/*-cheek-volume-incr": .25}),
        skin=tint(GIRL, .56, (124, 78, 52), wrinkles=.15, tired=.2, red=.7, seed=33, lips=(112, 60, 50), cap=(26, 22, 20), hairline="woman"),
        brows="eyebrow010", wear="sari", shirt=(206, 200, 184), cloth=(212, 206, 188), edge=(62, 96, 124), stripe=(188, 186, 172), hair=("long", dict(seed=6))),
    "weaver": dict(
        body=dict(sex=0, age=46, muscle=.42, weight=.56, height=.40, proportions=.45, race=(.12, .20, .68), cup=.55, firm=.3, detail={
            "head/head-square": .3, "nose/nose-scale-horiz-incr": .35, "cheek/*-cheek-volume-decr": .2, "chin/chin-jaw-drop-incr": .25, "mouth/mouth-angles-down": .2, "eyes/*-eye-bag-incr": .35}),
        skin=tint(WOMAN, .50, (140, 91, 62), wrinkles=.9, tired=.32, red=.6, seed=35, lips=(108, 60, 50), cap=(40, 35, 32), hairline="woman"),
        brows="eyebrow011", wear="sari", shirt=(118, 48, 34), cloth=(166, 92, 44), edge=(118, 40, 30), stripe=(142, 66, 36), veil=True, hair=("long", dict(seed=8, knot=(0., 6.88, -1.0), size=.036))),
    "mother": dict(
        body=dict(sex=0, age=26, muscle=.40, weight=.40, height=.42, proportions=.5, race=(.10, .22, .68), cup=.5, detail={
            "head/head-oval": .7, "nose/nose-point-up": .25, "eyes/*-eye-scale-incr": .4, "mouth/mouth-lowerlip-volume-incr": .3, "chin/chin-triangle": .3}),
        skin=tint(GIRL, .50, (164, 114, 82), wrinkles=.15, tired=.26, red=.7, seed=37, lips=(118, 60, 52), cap=(26, 22, 20), hairline="woman"),
        brows="eyebrow011", wear="sari", shirt=(62, 38, 58), cloth=(112, 42, 54), edge=(196, 170, 120), stripe=(70, 28, 42), veil=True, hair=("long", dict(seed=10, knot=(0., 6.88, -1.0), size=.036))),
    "farmer": dict(
        body=dict(sex=1, age=52, muscle=.58, weight=.36, height=.44, proportions=.45, race=(.16, .12, .72), detail={
            "nose/nose-width3-incr": .4, "nose/nose-hump-incr": .3, "cheek/*-cheek-volume-decr": .5, "cheek/*-cheek-bones-incr": .4, "head/head-rectangular": .3, "chin/chin-prominent-incr": .2, "eyes/*-eye-bag-incr": .4}),
        skin=tint(OLDER, .62, (110, 69, 46), beard=.6, wrinkles=1.1, tired=.32, seed=41, cap=(44, 39, 36)),
        brows="eyebrow009", wear="farmer", shirt=(196, 184, 156), trousers=(48, 74, 86), scarf=True, hair=("short", dict(seed=21, sides=.026, top=.045)), whiskers=dict(lip=.015)),
    "porter": dict(
        body=dict(sex=1, age=33, muscle=.62, weight=.30, height=.47, proportions=.5, race=(.24, .10, .66), detail={
            "nose/nose-flaring-incr": .4, "nose/nose-scale-horiz-incr": .3, "mouth/mouth-upperlip-volume-incr": .3, "head/head-diamond": .4, "cheek/*-cheek-bones-incr": .4, "chin/chin-width-incr": .15}),
        skin=tint(MAN, .72, (98, 60, 40), beard=.5, wrinkles=.5, tired=.25, seed=43, cap=(26, 22, 20)),
        brows="eyebrow008", wear="porter", shirt=(78, 100, 76), trousers=(112, 74, 50), hair=("short", dict(seed=23, part_at=-.3, top=.055))),
    "elder": dict(
        body=dict(sex=1, age=74, muscle=.38, weight=.36, height=.42, proportions=.4, race=(.08, .10, .82), detail={
            "nose/nose-hump-incr": .4, "nose/nose-scale-vert-incr": .3, "cheek/*-cheek-volume-decr": .4, "ears/*-ear-scale-incr": .4, "eyes/*-eye-bag-incr": .5}),
        skin=tint(OLD, .46, (150, 103, 74), beard=.2, beard_color=(150, 146, 140), wrinkles=1.3, tired=.3, seed=47, cap=(120, 112, 104), hairline="old"),
        brows="eyebrow009", wear="elder", shirt=(216, 212, 200), trousers=(92, 104, 122), holds="stick", hair=("short", dict(material="people_hair_grey", kind="old", seed=31, sides=.022, top=.030, count=520)),
        whiskers=dict(material="people_hair_grey", lip=.016, chin=.055)),
    "boy": dict(
        body=dict(sex=1, age=9, muscle=.48, weight=.40, height=.5, proportions=.5, race=(.14, .16, .70), detail={"eyes/*-eye-scale-incr": .3, "ears/*-ear-wing-incr": .4}),
        skin=tint(MAN, .52, (134, 88, 60), wrinkles=.0, tired=.12, seed=51, lips=(122, 70, 58), cap=(28, 24, 22)),
        brows="eyebrow001", wear="child", shirt=(176, 150, 96), trousers=(70, 66, 58), hair=("short", dict(seed=33, top=.05, back=.0, part_at=.3))),
}
for _p in people.values(): _p.update(dict(size=768, face=1024) | _p)


class Person:
    def __init__(self, name):
        self.who = who = dict(people[name], name=name)
        self.name = name
        self.like = who.get("same", name)  # shares the pictures of skin and clothes with this person
        calm = {f"expression/units/caucasian/eye-{side}-closure": who.get("lids", .11) for side in ("left", "right")}
        self.dm = human.shape(**dict(who["body"], detail=dict(who["body"].get("detail", {}), **calm)))
        b = human.base()
        self.skeleton = human.Skeleton(self.dm)
        self.p = self.dm * human.SCALE
        self.w = self.skeleton.weights()
        if who["body"]["sex"] < .5: self.p = self.plain(self.p, b)
        self.parts = []
        self.faces, self.uvfaces = b.groups["body"]
        self.uv = np.stack([b.vt[:, 0], 1 - b.vt[:, 1]], 1)
        used = np.unique(self.faces)
        self.floor = self.p[used, 1].min()
        self.height = float(np.ptp(self.p[used, 1]))
        box = skin.HEAD
        c = self.uv[self.uvfaces].mean(1)
        self.is_head = (c[:, 0] > box[0]) & (c[:, 1] > box[1]) & (c[:, 1] < box[3])
        self.keep = ~((c[:, 0] < .16) & (c[:, 1] > .36) & (c[:, 1] < .46))  # behind the eyes
        self.normal = normals(self.p, triangles(self.faces))
        self.body = Surface(self.p, triangles(self.faces[self.keep]))
        self.garments = []
        if who.get("armed"):  # both hands hold the rifle, so it hangs on the chest
            at = self.skeleton.head["chest"] + [.115, -.175, -.225]
            self.skeleton.add("weapon", "chest", at)
            self.skeleton.add("muzzle", "weapon", at + [0, .024, -.70])
        for thing, side in (("stick", "r"), ("book", "l")):  # joints for what somebody holds
            if who.get("holds") == thing:
                h = self.skeleton.head
                self.skeleton.add(thing, f"hand_{side}", h[f"hand_{side}"] * .35 + h[f"middle1_{side}"] * .65)
        # From the plain head to this one, roughly: for places such as the crown.
        e = human.base().rig["joints"]["eye.L____head"]
        self.head_shift = self.p[e].mean(0) * [0, 1, 1] - (b.v[e].mean(0) * human.SCALE) * [0, 1, 1]

    def plain(self, p, b):
        """Smooths the breast, as cloth does that lies on it."""
        f = triangles(b.groups["body"][0])
        n = normals(p, f)
        h = self.skeleton.head
        front = (np.abs(p[:, 0]) > .03) & (np.abs(p[:, 0]) < .16) & (p[:, 1] > h["torso"][1]) & (p[:, 1] < h["upperarm_l"][1] - .04) & (n[:, 2] < -.3)
        hold = np.ones(len(p))
        for side in (p[:, 0] < 0, p[:, 0] > 0):
            i = np.nonzero(front & side)[0]
            top = p[i[np.argmin(p[i, 2])]]
            hold = np.minimum(hold, 1 - np.exp(-(np.linalg.norm(p - top, axis=1) / .050) ** 2))
        return smooth(p, f, 90, .5, hold)

    def small(self, folder, material, name=None, fix=None):
        """Eyes, lashes, brows and teeth of the pack."""
        f = human.Fitted(folder, name)
        p = f.points(self.dm) * human.SCALE
        uv = np.stack([f.vt[:, 0], 1 - f.vt[:, 1]], 1)
        w = f.weights(self.w)
        none = w.sum(1) < .5
        if none.any(): w[none] = wear.carry(p[none], self.body, self.w)
        faces, uvfaces = f.faces
        if fix: p, uv, w, faces, uvfaces = fix(p, uv, w, faces, uvfaces)
        if "brow" in material:  # they follow every change of the forehead
            a = np.radians(self.who.get("calm", 6))
            for side in (p[:, 0] < 0, p[:, 0] > 0):  # nearly level: a frown would look hostile
                m, x = p[side].mean(0), (p[side] - p[side].mean(0)) * [1, 1, 1]
                k = a * np.sign(-m[0])
                p[side, 0], p[side, 1] = m[0] + x[:, 0] * np.cos(k) - x[:, 1] * np.sin(k), m[1] + x[:, 0] * np.sin(k) + x[:, 1] * np.cos(k)
            _, _, place_, n, d = self.body.find(p)
            p = place_ + n * np.clip(d, .0009, .0022)[:, None]
        self.parts.append(Part(material, p, faces, uv, uvfaces, w))
        return self.parts[-1]

    def face(self):
        def eyes(p, uv, w, faces, uvfaces):
            label = islands(triangles(uvfaces), len(uv))
            keep = np.zeros(len(faces), bool)
            uv, w = uv.copy(), np.zeros_like(w)
            for i in np.unique(label[uvfaces]):
                m = label[uvfaces[:, 0]] == i
                q = p[np.unique(faces[m])]
                if np.ptp(q[:, 0]) > .06: continue  # the clear layer, which the material brings along
                keep |= m
                on = label == i
                iris = np.array([.7045, .2965]) if uv[on, 0].mean() > .5 else np.array([.291, .711])
                uv[on] = (uv[on] - iris) * 1.62 + .5
                # The ball is turned so that the iris looks straight ahead.
                ball = np.unique(faces[m])
                mid = (p[ball].min(0) + p[ball].max(0)) / 2
                near = uvfaces[m].ravel()[np.argsort(np.linalg.norm(uv[uvfaces[m].ravel()] - .5, axis=1))[:12]]
                at = {u: f for u, f in zip(uvfaces[m].ravel(), faces[m].ravel())}
                look = unit(np.mean([p[at[u]] for u in near], 0) - mid)
                p[ball] = mid + (p[ball] - mid) @ between(look, np.array([0, 0, -1.])).T
                w[np.unique(faces[m]), self.skeleton.index["eye_l" if q[:, 0].mean() < 0 else "eye_r"]] = 1
            return p, uv, w, faces[keep], uvfaces[keep]
        self.small("eyes/high-poly", "people_eyes", fix=eyes)
        self.small("eyelashes/eyelashes01", "people_lashes")
        self.mouth()
        kind, how = self.who["hair"]
        if self.who["size"] < 2048 and kind == "short": how = dict(dict(count=560), **how)
        self.parts.append(getattr(hair, kind)(self, **how))
        if self.who.get("veil"):  # hair that lies close to the cloth over it would come through
            d, _, covered = lies_below(self.parts[-1].p, self.garments[-1])
            self.parts[-1].tris = self.parts[-1].tris[~((d > -.009) & covered)[self.parts[-1].tris].any(1)]
        if "whiskers" in self.who: self.parts.append(hair.whiskers(self, **self.who["whiskers"]))
        self.small("eyebrows/" + self.who["brows"], "people_brows_" + self.who["brows"][-3:])

    def mouth(self):
        """Two rows of teeth and the tongue, from the plain shapes in the base mesh."""
        b = human.base()
        P, F, U, W, n = [], [], [], [], 0
        for group, row in (("helper-upper-teeth", 0), ("helper-lower-teeth", 1), ("helper-tongue", 2)):
            f = b.groups[group][0]
            used, at = np.unique(f, return_inverse=True)
            p = self.p[used] + [0, 0, .0028]
            p = p * [.88, 1, 1] + [0, -.0022 * (row == 0), 0]  # the upper row shows a little below the lip
            if row == 2: p = (p - p.min(0) * [0, 1, 0]) * [.92, .72, 1] + p.min(0) * [0, 1, 0] + [0, 0, .007]  # the tongue rests low and behind
            mid = p.mean(0)
            a = np.arctan2(p[:, 0] - mid[0], -(p[:, 2] - p[:, 2].max()))
            u = .5 + a / 2.6
            v = (p[:, 1].max() - p[:, 1]) / np.ptp(p[:, 1])
            v = v if row != 1 else 1 - v  # gums first
            uv = np.stack([u, (row + .04 + .92 * v) / 3], 1) if row < 2 else np.stack([u, (2.1 + .8 * v) / 3], 1)
            w = np.zeros((len(p), self.w.shape[1]), np.float32)
            w[:, self.skeleton.index["head" if row == 0 else "jaw"]] = 1
            P, F, U, W, n = P + [p], F + [at.reshape(f.shape) + n], U + [uv], W + [w], n + len(p)
        F = np.concatenate(F)
        self.parts.append(Part("people_teeth", np.concatenate(P), F, np.concatenate(U), F, np.concatenate(W)))

    def skin(self, hidden=None):
        who = self.who
        box = skin.HEAD
        keep = self.keep if hidden is None else self.keep & ~hidden[self.faces].all(1)
        head = self.is_head & keep
        uv = (self.uv - box[:2]) / [box[2] - box[0], box[3] - box[1]]
        f, u = self.faces[head], self.uvfaces[head]
        q = Part(f"people_{self.name}_head", self.p, f, uv, u, self.w, self.normal)
        self.parts.append(q)
        self.look = skin.head(who, IMAGES, q.uv, q.tris, q.at, who["face"], self.shade[q.at])
        rest = ~self.is_head & keep
        f, u = self.faces[rest], self.uvfaces[rest]
        used, t, new = skin.body_uv(self.uv, u, f, self.p)
        place = np.zeros(len(self.uv), int)
        place[used] = np.arange(len(used))
        q = Part(f"people_{self.like}_skin", self.p, f, new, place[u], self.w, self.normal)
        self.parts.append(q)
        if self.like == self.name: skin.body(who, IMAGES, new, self.uv[used], t, 512, q, self.shade[q.at], self.worn()[q.at])

    def worn(self):
        """Darker skin on knuckles, elbows and knees, for each point of the body."""
        s, out = self.skeleton, np.zeros(len(self.p))
        spot = lambda at, r: np.exp(-(np.linalg.norm(self.p - at, axis=1) / r) ** 2)
        for side in "lr":
            hand = s.head[f"middle1_{side}"] - s.head[f"hand_{side}"]
            back = np.cross(hand, s.head[f"pinky1_{side}"] - s.head[f"index1_{side}"])
            back = unit(back * -np.sign((s.head[f"thumb3_{side}"] - s.head[f"hand_{side}"]) @ back))
            outer = np.clip(self.normal @ back + .2, 0, 1)
            for f in ("thumb", "index", "middle", "ring", "pinky"):
                for k in (1, 2, 3): out = np.maximum(out, spot(s.head[f"{f}{k}_{side}"], .011) * outer * (1. if k > 1 else .7))
            out = np.maximum(out, spot(s.head[f"forearm_{side}"] + [0, 0, .03], .045) * np.clip(self.normal[:, 2] + .3, 0, 1))
            out = np.maximum(out, spot(s.head[f"shin_{side}"] + [0, 0, -.05], .05))
            out = np.maximum(out, .8 * spot(s.head[f"foot_{side}"] + [0, 0, .04], .04))
        return out

    def dress(self):
        """Clothes, the hidden parts of the body, and the light that reaches everything."""
        outfits[self.who["wear"]](self)
        hidden = np.zeros(len(self.p), bool)
        used = np.unique(self.faces)
        p, t = merge(self.garments)
        k = len(self.p)
        seen = wear.light_of(np.concatenate([self.p, p]), None, np.concatenate([triangles(self.faces[self.keep]), t + k]), 110, 300, sphere=True)[:k]
        for g in self.garments:
            if getattr(g, "hides", False):
                a, b = (wear.covered(self.p[used], self.normal[used], g, rim=r) for r in (getattr(g, "rim", .045), .008))
                hidden[used] |= a | b & (seen[used] == 0)
        hidden |= self.under(seen)
        for g in self.garments: hidden[getattr(g, "under", [])] = True
        if self.who["wear"] != "soldier":  # bare feet stay whole below the hem
            of_foot = self.w[:, [i for n, i in self.skeleton.index.items() if n.startswith(("foot_", "toes_"))]].sum(1) > .5
            hidden &= ~(of_foot & (self.p[:, 1] < self.floor + .07))
        light = wear.light_of(np.concatenate([self.p, p]), np.concatenate([self.normal, normals(p, t)]),
                              np.concatenate([triangles(self.faces[self.keep & ~hidden[self.faces].all(1)]), t + k]))
        self.shade = light[:k]
        cut = np.cumsum([0] + [len(g.p) for g in self.garments]) + k
        self.parts.append(wear.dress(self, self.garments, IMAGES, "clothes", self.who["size"], [light[a:b] for a, b in zip(cut, cut[1:])]))
        return hidden

    def under(self, seen):
        """Skin that no movement shows. The outfit says in `cover`: legs down to a height (metres above the ground),
        arms: down to a part of the forearm (0 elbow, 1 wrist), torso: whether trunk and upper arms are dressed."""
        c, s = getattr(self, "cover", {}), self.skeleton
        share = lambda *names: self.w[:, [i for n, i in s.index.items() if i < self.w.shape[1] and n.split("_")[0] in names]].sum(1)
        out = np.zeros(len(self.p), bool)
        y = self.p[:, 1] - self.floor
        if "legs" in c: out |= (share("thigh", "thightwist", "shin", "hips") > .5) & (y > c["legs"]) & (y < s.head["hips"][1] - self.floor + (.05 if c.get("torso") else -.02))
        if c.get("torso"):
            trunk = share("hips", "spine", "torso", "chest", "clavicle") > .6
            out |= trunk & (self.p[:, 1] < s.head["chest"][1] - .05) | trunk & (seen == 0)
        if "arms" in c:
            for side in "lr":
                a, b = s.head[f"forearm_{side}"], s.head[f"hand_{side}"]
                h = (self.p - a) @ (b - a) / ((b - a) @ (b - a))
                mine = self.w[:, [s.index[f"{n}_{side}"] for n in ("upperarm", "uparmtwist", "forearm", "foretwist")]].sum(1) > .6
                out |= mine & (h < c["arms"] - .14)
        return out

    def write(self):
        g = Glb()
        s = self.skeleton
        up = np.array([0, -self.floor, 0])
        g.skeleton(s.names, s.parent, {k: v + up for k, v in s.head.items()}, {k: v + up for k, v in s.tail.items()})
        for q in self.parts: q.p = q.p + up
        people_far.tuck([q for q in self.parts if q.material.endswith(("_skin", "_head"))], [q for q in self.parts if q.material.endswith("_clothes")], self.skeleton.index["head"])
        g.mesh(self.name, self.parts, skin=0)
        g.write(MODELS / f"people_{self.name}.glb")
        surface.person(MATERIALS, self.name, self.parts)
        print(self.name, len(s.names), "joints", sum(len(q.tris) for q in self.parts), "triangles", {q.material[7:]: len(q.tris) for q in self.parts})


# --- Cloth ---------------------------------------------------------------------------------------------------------------

def mud(q, c, r, height=.32, amount=1.):
    """Wet earth on the lowest parts."""
    y = q.p[:, 1] - q.floor
    m = np.clip(1.15 - y / height + .5 * q.noise(.07, 3), 0, 1) * amount
    m = m * m * (3 - 2 * m)
    return c * (1 - m[:, None] * .75) + color((88, 71, 52)) * m[:, None] * .75, r * (1 - m) + .72 * m


def cotton(tint, fade=.12, rough=.86, folds=.6, hem=0., bump=1.):
    """Plain woven cloth for the parts of the pack: worn at the folds, darker in them."""
    def shade(q, n, ao, line):
        c = color(tint) * (np.exp(np.clip(line, -.8, .5) * folds) * (.45 + .55 * ao))[:, None]
        worn = np.clip(.5 + .5 * q.noise(.16, 1), 0, 1) * fade
        c = c * (1 - worn[:, None]) + (c.mean(1, keepdims=True) * .8 + c * .2 + .035) * worn[:, None]
        c = c * (1 + .10 * q.noise(.02, 2, 3))[:, None]
        r = np.full(len(c), rough, np.float32) + .04 * q.noise(.05, 4)
        if hem: c, r = mud(q, c, r, hem)
        if bump != 1: n = unit(n * [bump, bump, 1])
        fine = np.stack([q.noise(.010, 21, 3), q.noise(.010, 22, 3), 0 * r], 1) * .10
        return c, unit(n + fine), r
    return shade


def flat(tint, rough=.86, vary=.1, bump=.05, cell=.012, dirt=0.):
    def shade(q):
        k = q.noise(cell, 5, 3)
        c = color(tint) * (1 + vary * q.noise(.05, 2) + vary * .5 * k)[:, None]
        if dirt: c = c * (1 - dirt * np.clip(q.noise(.1, 6) + .2, 0, 1))[:, None]
        n = np.tile(np.float32([0, 0, 1]), (len(c), 1))
        n[:, 0], n[:, 1] = q.noise(cell, 7, 2) * bump, q.noise(cell, 8, 2) * bump
        return c, unit(n), np.full(len(c), rough, np.float32)
    return shade


def checks(ground, line, width, length, step=.025, border=.026):
    """The small red and white checks of a gamcha, plain stripes at the sides, bands at the ends."""
    def shade(q):
        u, v = q.uv[:, 0], q.uv[:, 1]
        bar = lambda x: skin.soft(np.abs((x / step) % 1 - .5), .17, .20)
        a, b = bar(u), bar(v)
        end = np.minimum(v, length - v)
        side = np.minimum(u, width - u)
        b = np.where(end < .07, skin.soft(np.abs((end / .0175) % 1 - .5), .2, .24), b)
        a = np.where(side < border, 1 - skin.soft(np.abs(side - border * .5), .0035, .0045) * .0 - (np.abs(side - border * .62) < .0025) * 1., a)
        red, white = color(line), color(ground)
        c = white * np.ones((len(u), 1), np.float32)
        c = c * (1 - .64 * a[:, None]) + red * .64 * a[:, None]
        c = c * (1 - .64 * b[:, None]) + red * .64 * b[:, None]
        c = c * (1 + .12 * q.noise(.10, 1) + .06 * q.noise(.008, 2, 2))[:, None]
        faded = np.clip(.5 + .5 * q.noise(.18, 5), 0, 1)[:, None] * .16
        c = c * (1 - faded) + (c * .5 + .5 * white * .8) * faded
        n = np.tile(np.float32([0, 0, 1]), (len(c), 1))
        n[:, 0], n[:, 1] = q.noise(.012, 3, 3) * .16, q.noise(.012, 4, 3) * .16
        return c, unit(n), np.full(len(c), .90, np.float32)
    return shade


# --- What each kind of person wears --------------------------------------------------------------------------------------

def rolled(p, shirt, side, at, shade, width=.045):
    """Cuts a sleeve below the elbow and lays a rolled cuff around its end. `at`: 0 elbow, 1 wrist."""
    s = p.skeleton
    a, b = s.head[f"forearm_{side}"], s.head[f"hand_{side}"]
    way = b - a
    long = np.linalg.norm(way)
    h = (shirt.p - a) @ way / long / long
    sgn = -1 if side == "l" else 1
    arm = (shirt.p[:, 0] * sgn > .17) & (np.linalg.norm(shirt.p - a - np.clip(h, -3, 1)[:, None] * way, axis=1) < .16)
    cut = arm & (h > at)
    sleeve = shirt.p[arm & (np.abs(h - at) < .12)]
    ring = wear.band(p, sleeve, a + way * (at - .02), way, [0, 1, 0], width, .0075, p.body, 28, shade, rolls=1, offset=.001)
    # The end of the sleeve lies level in the roll, and both are stiff together, however far the elbow bends.
    stiff = ring.w.mean(0)
    ring.w = np.tile(stiff, (len(ring.p), 1))
    share = (skin.soft(h, at - .34, at - .06) * arm)[:, None]
    shirt.w = shirt.w * (1 - share) + stiff[:shirt.w.shape[1]] * share
    keep = ~cut[shirt.faces].all(1)
    shirt.p = shirt.p - (np.maximum(h - at, 0) * cut)[:, None] * way
    shirt.keep(keep)
    return ring


def leather(tint=(74, 46, 28)):
    def shade(q):
        k, big = q.noise(.006, 5, 2), q.noise(.05, 6, 3)
        crack = np.abs(q.noise(.011, 9, 2))
        worn = np.clip(q.noise(.03, 12) * 1.5 - .75, 0, 1)
        c = color(tint) * (1 + .14 * k + .18 * big)[:, None]
        c = c * (1 - worn[:, None] * .55) + color((142, 104, 72)) * worn[:, None] * .55
        n = np.stack([.12 * k + .1 * q.noise(.004, 3, 1), .12 * q.noise(.006, 8, 2), np.ones(len(k))], 1)
        return c * (.75 + .5 * np.clip(crack * 3, 0, 1))[:, None], unit(n), np.clip(.55 + .15 * worn + .1 * big, .3, 1)
    return shade


def canvas(tint, seam=0.):
    """Coarse cloth of bags and belts."""
    def shade(q):
        a, b = np.sin(q.uv[:, 0] * 2 * np.pi / .0024), np.sin(q.uv[:, 1] * 2 * np.pi / .0024)
        c = color(tint) * (1 + .05 * (a + b) + .14 * q.noise(.06, 2) + .07 * q.noise(.012, 3, 2))[:, None]
        dirt = np.clip(q.noise(.08, 7) * 1.2 - .25, 0, 1)[:, None]
        c = c * (1 - .45 * dirt) + color((84, 66, 46)) * .45 * dirt
        n = np.stack([.22 * a + .12 * q.noise(.03, 5), .22 * b + .12 * q.noise(.03, 6), np.ones(len(a))], 1)
        return c, unit(n), np.full(len(a), .92, np.float32)
    return shade


def place(points, at, turn_=np.eye(3)): return points @ turn_.T + np.asarray(at)


def satchel(p, below, tint=(122, 98, 62), side=-1):
    """A cloth bag at the hip; its strap goes over the other shoulder. side: -1 left hip."""
    f = p.floor
    under = Surface(*merge(below))
    waist = p.skeleton.head["hips"][1]
    top = waist + .075
    ring, _ = wear.outline(under.p[np.abs(under.p[:, 0]) < .30], [0, top - .09, p.skeleton.head["hips"][2]], [0, 1, 0], [1, 0, 0], .08, 48, .006)
    out = unit(np.array([side * .92, 0, .40]))
    reach = ring[np.argmax((ring - ring.mean(0)) @ out)]
    middle = reach + out * .040
    t = axes([0, 1, 0], out)  # first column up, second outwards
    turned = np.stack([np.cross([0, 1, 0], out), [0, 1, 0], out], 1) @ euler(-4, 0, 3)
    p.skeleton.add("bag", "hips", middle + [0, .11, 0])
    parts = []
    q, fa, uv, uf = wear.boxy((.29, .235, .075), (9, 8, 4), .5, .28)
    q[:, 1] -= .012 * np.exp(-(q[:, 0] / .08) ** 2) * (q[:, 1] < -.08)
    parts.append(wear.rigid(p, place(q, middle, turned), fa, uv, uf, "bag", canvas(tint)))
    q, fa, uv, uf = wear.boxy((.297, .150, .012), (9, 7, 1), .3, .1)
    drop = np.clip(.075 - q[:, 1], 0, 1)
    q[:, 2] += .040 + .010 * np.cos(q[:, 0] * 9) - .10 * np.clip(q[:, 1] - .05, 0, 1)
    q[:, 1] += .046
    parts.append(wear.rigid(p, place(q, middle, turned), fa, uv, uf, "bag", canvas(np.array(tint) * 1.12)))
    for x in (-.072, .072):
        q, fa, uv, uf = wear.boxy((.020, .118, .006), (2, 6, 1), .2, .1)
        q += [x, -.020, .0535 + .010 * np.cos(x * 9)]
        parts.append(wear.rigid(p, place(q, middle, turned), fa, uv, uf, "bag", leather()))
        q, fa, uv, uf = wear.boxy((.030, .024, .010), (2, 2, 1), .5, .2)
        q += [x, -.052, .0565 + .010 * np.cos(x * 9)]
        parts.append(wear.rigid(p, place(q, middle, turned), fa, uv, uf, "bag", flat((132, 112, 70), .42, .2)))
    s = p.skeleton
    shoulder = s.head["upperarm_r" if side < 0 else "upperarm_l"]
    neck = s.head["neck"]
    peak = np.array([(shoulder[0] * .60), shoulder[1] + .085, shoulder[2] + .01])
    a, b = place(np.array([[-.135, .10, 0.], [.135, .10, 0.]]), middle, turned)
    front, rear = (a, b) if a[2] < b[2] else (b, a)
    chest = [(0.02 * -side, s.head["chest"][1] - .10, neck[2] - .19), (peak[0] * .72, peak[1] - .07, neck[2] - .13)]
    spine = [(peak[0] * .8, peak[1] - .06, neck[2] + .12), (0.02 * -side, s.head["chest"][1] - .10, neck[2] + .17)]
    band = wear.strap(p, under, front, rear, [*chest, peak, *spine], .042, canvas(np.array(tint) * 1.05))
    worn = below[:-1]  # without the skin: the strap moves like the shirt
    band.w = wear.carry(band.p, Surface(*merge(worn)), wear.weights_of(worn), None)
    band.w = np.pad(band.w, ((0, 0), (0, len(s.names) - band.w.shape[1])))
    n = normals(band.p, triangles(band.faces))
    if (n * (band.p - band.p.mean(0)) * [1, 0, 1]).sum() < 0: band.faces, band.uvfaces, n = band.faces[:, ::-1], band.uvfaces[:, ::-1], -n
    band.p = band.p + n * .0045
    # On the shoulder it lies above every fold of shirt and collar.
    cloud = np.concatenate([g.p for g in worn])
    for i in np.nonzero(n[:, 1] > .35)[0]:
        near = np.linalg.norm((cloud - band.p[i])[:, [0, 2]], axis=1) < .016
        near &= np.abs(cloud[:, 1] - band.p[i, 1]) < .05
        if near.any(): band.p[i, 1] = max(band.p[i, 1], cloud[near, 1].max() + .005)
    rows = band.p.reshape(-1, 4, 3)
    for _ in range(3): rows[1:-1] = rows[1:-1] * .5 + (rows[2:] + rows[:-2]) * .25
    near = np.minimum(np.linalg.norm(band.p - front, axis=1), np.linalg.norm(band.p - rear, axis=1))
    share = np.clip(1 - near / .16, 0, 1)[:, None]
    w = np.zeros((len(band.p), len(s.names)), np.float32)
    w[:, :band.w.shape[1]] = band.w * (1 - share)
    w[:, s.index["bag"]] += share[:, 0]
    band.w = w
    parts.append(band)
    return parts


def fighter(p):
    who = p.who
    p.cover = dict(legs=.20, arms=.16, torso=True)
    tone = who.get("shirt", (38, 58, 86))
    lower = who.get("trousers", (74, 64, 50))
    shirt = wear.armpits(p, wear.from_pack(p, "male_casualsuit01", wear.is_top(p), cotton(tone, fade=.34)))
    legs = wear.from_pack(p, "male_casualsuit01", wear.is_legs(p), cotton(lower, hem=.44, folds=.12, bump=.55))
    shirt.hides = legs.hides = True
    loose(p, legs)
    ends = cut_legs(p, legs, .84, flat(np.array(lower) * .92, dirt=.3))
    cuffs = [rolled(p, shirt, s, .20, flat(np.array(tone) * .96)) for s in "lr"]
    p.garments += [shirt, legs, *cuffs, *ends, *buttons(p, shirt)]
    bag = satchel(p, [shirt, legs, body_garment(p)])
    p.garments += bag
    wrap(p, [shirt, legs, body_garment(p), bag[-1]], "wrapped", (196, 180, 156), (142, 20, 22))


def wrap(p, below, style, ground, line, longer=0.):
    g = wear.gamcha(p, below, None, style, longer=longer)
    g.shade = checks(ground, line, *g.size)
    p.garments.append(g)


def buttons(p, shirt, count=5, tint=(176, 160, 130), x=.004):
    """Small horn buttons down the front of a shirt."""
    s = p.skeleton
    front = Surface(shirt.p, triangles(shirt.faces))
    top, low = s.head["neck"][1] - .115, s.head["hips"][1] + .13
    out = []
    a = np.linspace(0, 2 * np.pi, 10, endpoint=False)
    for y in np.linspace(top, low, count):
        _, _, place_, n, _ = front.find(np.array([[x, y, s.head["neck"][2] - .30]]))
        o, n = place_[0], n[0]
        t = np.stack([unit(np.cross([0, 1, 0], n)), unit(np.cross(n, np.cross([0, 1, 0], n))), n], 1)
        rings = [np.stack([np.cos(a) * r, np.sin(a) * r, 0 * a + h], 1) for h, r in ((-.001, .0058), (.0018, .0058), (.0024, .0050), (.0016, .0034))]
        q = np.concatenate(rings + [np.array([[0, 0, .0016]])]) @ t.T + o
        f = wear.grid_faces(4, 10, True)[:, ::-1]
        i = np.arange(10)
        f = np.concatenate([f, np.stack([30 + i, 30 + (i + 1) % 10, np.full(10, 40), np.full(10, 40)], 1)])
        nn = normals(q, triangles(f))
        if (nn[40] * n).sum() < 0: f = np.where((f[:, 2] == f[:, 3])[:, None], f[:, [1, 0, 2, 2]], f[:, ::-1])
        uv = np.concatenate([(q - o) @ t[:, :2]])
        w = wear.carry(q, p.body, p.w)
        out.append(Garment(q, f, uv, f, np.tile(w.mean(0), (len(q), 1)), flat(tint, .40, .12, .02)))
    return out


def loose(p, legs, extra=(.006, .017), steps=70, longer=1.055):
    """Lets trousers fall wider: blown up from the hip to the ankle, then the cloth settles on the legs."""
    s = p.skeleton
    q = legs.p.copy()
    hip = s.head["hips"][1]
    for side, sgn in (("l", -1), ("r", 1)):
        a, b, c = s.head[f"thigh_{side}"], s.head[f"shin_{side}"], s.head[f"foot_{side}"]
        mine = legs.p[:, 0] * sgn > .012
        y = legs.p[mine, 1]
        axis = np.stack([np.interp(-y, [-a[1], -b[1], -c[1]], [a[i], b[i], c[i]]) for i in range(3)], 1)
        d = (legs.p[mine] - axis) * [1, 0, 1]
        share = np.clip((hip + .02 - y) / (hip - c[1]), 0, 1)
        q[mine] += unit(d) * (extra[0] + (extra[1] - extra[0]) * share ** .8)[:, None] * np.clip((hip + .05 - y) / .12, 0, 1)[:, None]
    tris = triangles(legs.faces)
    flat_ = q * [1, longer, 1]
    cloth = Cloth(q, legs.faces, flat_, bend=.12, shear=.35)
    cloth.hold(np.nonzero(q[:, 1] > hip + .02)[0])
    body = Surface(*merge([body_garment(p)]))
    cloth.run(steps, body, .008, damping=.05, inner=6, friction=.35)
    cloth.run(20, body, .008, damping=.3, inner=6, friction=.8)
    cloth.smooth(1, .3)
    from people_cloth import push_out
    legs.p = push_out(cloth.p, body, .006)
    return legs


def gun_belt(p, cloud, tint=(122, 108, 72), pouches=2, height=.075):
    """A web belt around the waist with pouches for cartridges."""
    s = p.skeleton
    at = np.array([0, s.head["hips"][1] + height, s.head["hips"][2]])
    near = cloud[(np.abs(cloud[:, 0]) < .30) & (np.abs(cloud[:, 1] - at[1]) < .06)]
    belt = wear.band(p, near, at, [0, 1, .04], [1, 0, 0], .048, .006, p.body, 48, canvas(tint), offset=.013)
    out = [belt]
    buckle, fa, uv, uf = wear.boxy((.056, .046, .008), (3, 3, 1), .4, .1)
    ring = belt.p.reshape(6, 48, 3)[2:4].mean(0)
    front = ring[np.argmin(ring[:, 2])]
    out.append(wear.rigid(p, buckle + front + [0, 0, -.005], fa, uv, uf, "hips", flat((134, 116, 72), .38, .15)))
    for x in ((-.105, .105) if pouches == 2 else (-.12, -.055, .055, .12)):
        k = np.argmin(np.abs(ring[:, 0] - x) + (ring[:, 2] > at[2]) * 9)
        n = unit((ring[k] - at) * [1, 0, 1])
        t = np.stack([np.cross([0, 1, 0], n), [0, 1, 0], n], 1)
        for size, lift, off in (((.072, .098, .036), -.012, .021), ((.076, .050, .012), .016, .040)):
            q, fa, uv, uf = wear.boxy(size, (5, 5, 3), .5, .25)
            out.append(wear.rigid(p, place(q, ring[k] + n * off + [0, lift, 0], t), fa, uv, uf, "hips", canvas(np.array(tint) * (1.08 if off > .03 else .95))))
        q, fa, uv, uf = wear.boxy((.012, .012, .006), (2, 2, 1), .6, .3)
        out.append(wear.rigid(p, place(q, ring[k] + n * .049 + [0, -.002, 0], t), fa, uv, uf, "hips", flat((120, 104, 66), .4, .1)))
    return out


def cut_legs(p, legs, at, shade, roll=True):
    """Trousers rolled up. at: 0 knee, 1 ankle."""
    out = []
    for side, sgn in (("l", -1), ("r", 1)):
        a, b = p.skeleton.head[f"shin_{side}"], p.skeleton.head[f"foot_{side}"]
        way = b - a
        h = (legs.p - a) @ way / (way @ way)
        mine = legs.p[:, 0] * sgn > 0
        near = legs.p[mine & (np.abs(h - at) < .16)]
        cut = mine & (h > at)
        if roll: out.append(wear.band(p, near, a + way * (at - .02), way, [1, 0, 0], .052, .008, p.body, 32, shade, rolls=1, offset=.001))
        legs.faces, legs.uvfaces = legs.faces[~cut[legs.faces].any(1)], legs.uvfaces[~cut[legs.faces].any(1)]
    legs.compact()
    return out


def comrade(p):
    """Hasan: a loose shirt over trousers that are rolled up, a belt with pouches."""
    who = p.who
    p.cover = dict(legs=.32, arms=.10, torso=True)
    tone, lower = who["shirt"], who["trousers"]
    shirt = wear.armpits(p, wear.from_pack(p, "male_casualsuit03", wear.is_top(p), cotton(tone, fade=.2, folds=.25)))
    legs = wear.from_pack(p, "male_casualsuit03", wear.is_legs(p), cotton(lower, folds=.12, hem=.55, bump=.6))
    shirt.hides = legs.hides = True
    loose(p, legs)
    cuffs = [rolled(p, shirt, s, .10, flat(np.array(tone) * .95)) for s in "lr"]
    ends = cut_legs(p, legs, .52, flat(np.array(lower) * .95))
    p.garments += [shirt, legs, *cuffs, *ends, *buttons(p, shirt)]
    cloud = np.concatenate([shirt.p, legs.p])
    p.garments += gun_belt(p, cloud, (104, 74, 46), 4)
    wrap(p, [shirt, legs, body_garment(p)], "neck", (198, 184, 158), (126, 28, 24), .02)


def soldier(p):
    who = p.who
    p.cover = dict(legs=.10, arms=.95, torso=True)
    shirt = wear.armpits(p, wear.from_pack(p, "male_casualsuit01", wear.is_top(p), cotton(who["shirt"], fade=.16)))
    legs = wear.from_pack(p, "male_casualsuit01", wear.is_legs(p), cotton(who["trousers"], folds=.12, hem=.3, bump=.6))
    def polish(q, line):
        c = color((40, 30, 24)) * (1 + .5 * np.clip(line, -.8, .8))[:, None]
        r = np.full(len(c), .48, np.float32)
        c, r = mud(q, c, r, .09)
        return c, np.tile(np.float32([0, 0, 1]), (len(c), 1)), r
    loose(p, legs, (.004, .012), 60, 1.045)
    shoes = wear.worn_shoes(p, "shoes03", polish, .8)
    shirt.hides = legs.hides = True
    p.garments += [shirt, legs, shoes]
    p.garments += gun_belt(p, np.concatenate([shirt.p, legs.p]))
    p.garments += wear.cap(p, canvas(np.array(who["shirt"]) * .92), canvas(np.array(who["trousers"]) * .95))


def plaid(ground, lines, step=.085, second=None):
    """The checks of a lungi: thin and thick lines in two directions. lines: (colour, place in the step, half width)."""
    def shade(q):
        u, v = q.uv[:, 0], q.uv[:, 1]
        c = color(ground) * np.ones((len(u), 1), np.float32)
        for tint, at, w in lines:
            for x in (u, v):
                a = skin.soft(-np.abs((x - at * step + step / 2) % step - step / 2), -w - .0012, -w + .0012) * .62
                c = c * (1 - a[:, None]) + color(tint) * a[:, None]
        c = c * (1 + .10 * q.noise(.12, 1) + .06 * q.noise(.012, 2, 2))[:, None]
        r = np.full(len(c), .87, np.float32)
        c, r = mud(q, c, r, .34, .8)
        n = np.tile(np.float32([0, 0, 1]), (len(c), 1))
        n[:, 0], n[:, 1] = q.noise(.03, 3) * .13, q.noise(.03, 4) * .13
        return c, unit(n), r
    return shade


def lungi(p, under, shade, hem=.15, seed=3, knot=True, rows=36, cols=104):
    k = (p.skeleton.head["hips"][1] - p.floor) / .93
    g = wear.skirt(p, under, 1.005 * k, hem * k, 1.95 * k, shade, wear.gathers(seed, [np.pi - .32, np.pi - .08, np.pi + .16, np.pi + .4]), rows, cols, dense=(np.pi, .7, 1.7))
    g.hides, g.rim = True, .09
    if not knot: return [g]
    # Rolled over at the waist, with a knot in front.
    y = p.floor + 1.0 * k
    ring = g.p.reshape(g.rows, g.cols, 3)[:4].reshape(-1, 3)
    at = np.array([0, y, p.skeleton.head["hips"][2]])
    roll = wear.band(p, ring, at, [0, 1, 0], [1, 0, 0], .034, .010, p.body, 56, shade, rolls=1, offset=.002, half=.03)
    q = roll.p.reshape(-1, 56, 3)[3]
    front = q[np.argmin(q[:, 2])]
    bow, fa, uv, uf = wear.boxy((.062, .050, .034), (5, 5, 3), .8, .5)
    bow[:, 0] += .008 * np.sin(bow[:, 1] * 90)
    parts = [g, roll, wear.rigid(p, bow + front + [.012, -.004, -.008], fa, uv, uf, "hips", shade)]
    flap, fa, uv, uf = wear.boxy((.050, .115, .010), (4, 7, 1), .5, .3)
    flap[:, 0] *= 1 + flap[:, 1] * -3.
    parts.append(wear.rigid(p, flap + front + [.014, -.060, -.014], fa, uv, uf, "hips", shade))
    return parts


def farmer(p):
    who = p.who
    p.cover = dict(legs=.26, torso=True)
    vest = wear.from_pack(p, "male_casualsuit06", lambda lo, hi: wear.is_top(p)(lo, hi) and abs(lo[0] + hi[0]) < .12, cotton(who["shirt"], fade=.1, folds=.3))
    vest.hides = True
    p.garments.append(vest)
    under = Surface(*merge([vest, body_garment(p)]))
    p.garments += lungi(p, under, plaid(who["trousers"], [((186, 190, 178), 0, .0020), ((24, 34, 44), .5, .011), ((186, 190, 178), .5, .0012)]), .17, 3)
    if who.get("scarf"):
        wrap(p, [vest, body_garment(p)], "shoulder", (188, 176, 150), (44, 80, 58))


def porter(p):
    who = p.who
    p.cover = dict(legs=.38, arms=-.02, torso=True)
    shirt = wear.armpits(p, wear.from_pack(p, "male_casualsuit03", wear.is_top(p), cotton(who["shirt"], fade=.24, folds=.3)))
    shirt.hides = True
    cuffs = [rolled(p, shirt, s, -.02, flat(np.array(who["shirt"]) * .95)) for s in "lr"]
    under = Surface(*merge([body_garment(p)]))
    low = lungi(p, under, plaid(who["trousers"], [((60, 34, 26), 0, .010), ((198, 170, 120), .0, .0014), ((198, 170, 120), .5, .0022)], .07), .30, 8, False)
    p.garments += [shirt, *cuffs, *low]
    lift(p, shirt, low)


def lift(p, top, below, distance=.007):
    """Puts a loose garment in front of what is under it."""
    from people_cloth import push_out
    s = Surface(*merge(below))
    q = push_out(top.p, s, distance, .06, 3)
    e = np.abs(q - top.p).sum(1) > 0
    top.p = np.where(e[:, None], q, top.p)


def sari_shade(tint, edge, stripe, width=None, length=None, band_=.046, end=.17, hem=False):
    """Cotton with a woven border; `width`: borders at both sides, `length`: stripes at the end, too; `hem`: or the border."""
    def shade(q):
        u, v = q.uv[:, 0], q.uv[:, 1]
        c = color(tint) * np.ones((len(u), 1), np.float32)
        c = c * (1 + .09 * q.noise(.14, 1) + .05 * q.noise(.012, 2, 2) + .03 * np.sin(u * 2 * np.pi / .004))[:, None]
        far = np.minimum(u, width - u) if width else length - v
        below = (length - v < far) if hem else False
        if hem: far = np.minimum(far, length - v)
        b = skin.soft(-far, -band_, -band_ + .002)
        line = skin.soft(-np.abs(far - band_ - .008), -.0032, -.0018) + skin.soft(-np.abs(far - band_ - .017), -.0022, -.0010)
        other = np.where(below, u, v) if width else u
        # Small temples in the border.
        k = (other / .022) % 1
        teeth = skin.soft(band_ - .016 - far - .012 * (1 - 2 * np.abs(k - .5)), -.0012, .0012)
        gold = np.clip(b * (.45 + .55 * teeth) + line, 0, 1)
        c = c * (1 - b[:, None]) + color(stripe) * b[:, None]
        c = c * (1 - gold[:, None] * .85) + color(edge) * gold[:, None] * .85
        r = np.full(len(c), .84, np.float32) - .26 * gold
        if width and end:
            e = skin.soft(v, length - end, length - end + .004)
            k = (v - length) / .026
            bars = skin.soft(np.abs((k % 1) - .5), .18, .22)
            m = e * (1 - b) * bars
            c = c * (1 - m[:, None] * .8) + color(edge) * m[:, None] * .8
            r = r - .2 * m
        if not width: c, r = mud(q, c, r, .16, .7)
        n = np.tile(np.float32([0, 0, 1]), (len(c), 1))
        n[:, 0], n[:, 1] = q.noise(.025, 3) * .12, q.noise(.025, 4) * .12
        return c, unit(n), r
    return shade


def blouse_shade(tint):
    """Thin cotton with small folds that run round the body."""
    def shade(q):
        c = color(tint) * (1 + .10 * q.noise(.09, 1) + .05 * q.noise(.010, 2, 2))[:, None]
        long = q.noise(np.array([.075, .016, .075]), 5, 2)
        n = np.zeros((len(c), 3), np.float32) + np.float32([0, 0, 1])
        n[:, 0], n[:, 1] = q.noise(.02, 3) * .10, long * .34
        c = c * (1 + .10 * long)[:, None]
        return c, unit(n), np.full(len(c), .86, np.float32)
    return shade


def lies_below(points, cloth, reach=.035):
    """How far points lie in front of a cloth (below 0: behind it), its direction there, and whether it covers them at all."""
    _, _, place, n, d = Surface(cloth.p, triangles(cloth.faces)).find(points)
    return d, n, (np.abs(d) < reach) & (np.linalg.norm(points - place - n * d[:, None], axis=1) < .004)


def sari(p):
    who = p.who
    p.cover = dict(legs=.13, torso=True)
    s = p.skeleton
    k = (s.head["hips"][1] - p.floor) / .90
    blouse_low = s.head["hips"][1] + .02 * k  # covers the waist

    def choose(q, w):
        arm = np.minimum(np.linalg.norm(q - s.head["forearm_l"], axis=1), np.linalg.norm(q - s.head["forearm_r"], axis=1))
        body = w[:, [s.index[n] for n in ("torso", "chest", "spine", "clavicle_l", "clavicle_r", "upperarm_l", "upperarm_r", "uparmtwist_l", "uparmtwist_r", "neck", "hips")]].sum(1) > .3
        low = q[:, 1] > blouse_low
        neck = np.hypot(q[:, 0], q[:, 2] - s.head["neck"][2]) > .066 + .05 * np.clip((s.head["neck"][1] + .03 - q[:, 1]) / .1, 0, 1) * (q[:, 2] < s.head["neck"][2] - .02)
        return body & low & (arm > .10 * k) & (neck | (q[:, 1] < s.head["neck"][1] - .055))
    blouse = wear.fitted(p, choose, blouse_shade(who["shirt"]), .0045, 60, loosen=.004)
    blouse.hides = True
    body = body_garment(p)
    under = Surface(*merge([blouse, body]))
    wide = 2.25 * k
    colours = who["cloth"], who["edge"], who["stripe"]
    low = wear.skirt(p, under, 1.00 * k, .048 * k, wide, None, wear.pleats(who["skin"].get("seed", 1), 6, np.pi - .10, .27), 38, 128, gap=.010, dense=(np.pi - .10, .36, 3.6), steps=100)
    low.shade = sari_shade(*colours, length=low.length)
    low.hides, low.rim = True, .09
    end = wear.sari_end(p, [blouse, body, low], None, veiled=who.get("veil", False))
    end.shade = sari_shade(*colours, width=end.size[0], length=end.size[1])
    at = np.array([0, p.floor + .985 * k, s.head["hips"][2]])
    top = low.p.reshape(low.rows, low.cols, 3)[:4].reshape(-1, 3)
    tucked = wear.band(p, top, at, [0, 1, 0], [1, 0, 0], .036, .005, p.body, 56, None, rolls=1, offset=.001, half=.03)
    tucked.shade = sari_shade(*colours, length=9.)
    p.garments += [blouse, low, tucked, end]
    if who.get("veil"):  # the end is drawn over the head
        knot = hair.Mass(p, **{k: v for k, v in who["hair"][1].items() if k in ("knot", "size")})
        knot.w = np.eye(p.w.shape[1])[np.full(len(knot.p), p.skeleton.index["head"])]
        over = wear.veil(p, [body, blouse, low, tucked, end, knot], None)
        over.shade = sari_shade(*colours, width=over.size[0], length=over.size[1], end=0, hem=True)
        for g in (blouse, end):
            deep, n, below_ = lies_below(g.p, over)
            g.p = g.p - n * (np.clip(deep + .007, 0, .003) * below_)[:, None]
            # There it moves with the cloth above it.
            part = smooth(below_[:, None].astype(float), triangles(g.faces), 3, .5)
            of_veil = wear.carry(g.p, Surface(over.p, triangles(over.faces)), over.w)
            g.w = np.pad(g.w, ((0, 0), (0, of_veil.shape[1] - g.w.shape[1]))) * (1 - part) + of_veil * part
        p.garments.append(over)


def elder(p):
    """An old man in a long white shirt over a lungi."""
    who = p.who
    p.cover = dict(legs=.20, arms=.95, torso=True)
    k = (p.skeleton.head["hips"][1] - p.floor) / .93
    white = cotton(who["shirt"], fade=.1, folds=0)  # no stripes, as the lower part has none
    shirt = wear.armpits(p, wear.from_pack(p, "male_casualsuit03", wear.is_top(p), white))
    shirt.hides = True
    line = p.floor + 1.10 * k
    side = np.abs(shirt.p[:, 0]) < .23
    keep = ~((shirt.p[:, 1] < line - .02) & side)[shirt.faces].any(1)
    whole = Garment(shirt.p.copy(), shirt.faces, shirt.uv, shirt.uvfaces, shirt.w, None)
    under = Surface(*merge([body_garment(p)]))
    low = lungi(p, under, plaid(who["trousers"], [((214, 212, 200), 0, .0022), ((72, 84, 104), .5, .009)], .06), .10, 5, False)
    below = Surface(*merge([body_garment(p), low[0], whole]))

    def fall(q):
        n = np.tile(np.float32([0, 0, 1]), (len(q.uv), 1))
        n[:, 0], n[:, 1] = q.noise(.05, 3) * .16, q.noise(.05, 4) * .10
        return white(q, unit(n), np.ones(len(n), np.float32), .05 * q.noise(.02, 9))
    coat = wear.skirt(p, below, 1.21 * k, .50 * k, 1.42 * k, fall, wear.gathers(21), 34, 110, joints=low[0].joints, gap=.012, steps=90,
                      slit=lambda t, d: (np.minimum(np.abs(t - np.pi / 2), np.abs(t - np.pi * 1.5)) < .05) & (d > .47))
    coat.hides = True
    # Above the hips it is one piece with the shirt; the lungi goes on only a little way below it, so that nothing comes through.
    s = skin.soft(coat.p[:, 1], p.floor + 1.0 * k, p.floor + 1.10 * k)[:, None]
    of_shirt = np.pad(whole.w, ((0, 0), (0, coat.w.shape[1] - whole.w.shape[1])))
    coat.w = coat.w * (1 - s) + wear.carry(coat.p, Surface(whole.p, triangles(whole.faces)), of_shirt) * s
    q = low[0]
    turn_ = np.abs(np.arctan2(q.p[:, 2] - p.skeleton.head["hips"][2], np.abs(q.p[:, 0])))  # 0 at both sides
    q.keep(~((q.p[:, 1] > p.floor + .58 * k) & (turn_ > .20))[q.faces].all(1))
    # Where both lie on each other they move as one, the lower one a finger further in.
    near = skin.soft(q.p[:, 1], p.floor + .42 * k, p.floor + .50 * k)[:, None]
    q.w = q.w * (1 - near) + wear.carry(q.p, Surface(coat.p, triangles(coat.faces)), coat.w) * near
    middle = np.array([0., 0., p.skeleton.head["hips"][2]])
    q.p = q.p + unit(((middle - q.p) * [1, 0, 1])) * .020 * near
    shirt.keep(keep)
    p.garments += [shirt, *low, coat]


def child(p):
    who = p.who
    p.cover = dict(legs=.42 * p.height / 1.2, torso=True)
    shirt = wear.armpits(p, wear.from_pack(p, "male_casualsuit06", wear.is_top(p), cotton(who["shirt"], fade=.2, folds=.3)))
    legs = wear.from_pack(p, "male_casualsuit06", wear.is_legs(p), cotton(who["trousers"], folds=.3))
    shirt.hides = legs.hides = True
    ends = cut_legs(p, legs, -.12, flat(np.array(who["trousers"]) * .95))
    p.garments += [shirt, legs, *ends]


def body_garment(p):
    return Garment(p.p, p.faces[p.keep], p.uv, p.uvfaces[p.keep], p.w, None).compact()


outfits = dict(fighter=fighter, comrade=comrade, soldier=soldier, farmer=farmer, porter=porter, sari=sari, elder=elder, child=child)

def main(names):
    """`people.py` makes everything; `people.py rafiq amina` only these people again."""
    import people_arms
    import people_moves
    if not names or not (IMAGES / "people_hair.png").exists():  # what all share
        hair.paint(IMAGES)
        surface.tiles(IMAGES)
        surface.shared(MATERIALS, sorted({p["brows"][-3:] for p in people.values()}))
        skin.shared(IMAGES, sorted({p["brows"] for p in people.values()}))
        people_arms.make(IMAGES, MODELS)
    for name in names or people:
        t = time.time()
        p = Person(name)
        wear.Pixels.floor = p.floor
        hidden = p.dress()
        p.skin(hidden)
        p.face()
        p.write()
        people_far.make(MODELS, name)
        print(round(time.time() - t), "seconds", flush=True)
    if not names: people_moves.libraries(MODELS)


if __name__ == "__main__":
    main(sys.argv[1:])
