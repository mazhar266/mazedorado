"""All motions of the game, made from the motions of the source: carriage, hands, rifles, speeds. Writes the library."""
import numpy as np
import people_motion as pm
from people_mesh import Glb, unit
from people_motion import Motion, axes, between, carry_over, euler, pace, settle, slerp, soles, turn


def ease(t): return t * t * (3 - 2 * t)


def keys(count, length, table):
    """Values between keys [(seconds, values...)], with soft changes. Gives (count, n)."""
    t = np.linspace(0, length, count)
    a = np.array([[k[0], *k[1:]] for k in table], float)
    i = np.clip(np.searchsorted(a[:, 0], t, side="right") - 1, 0, len(a) - 2) if len(a) > 1 else np.zeros(count, int)
    if len(a) == 1: return np.repeat(a[:, 1:], count, 0)
    f = ease(np.clip((t - a[i, 0]) / np.maximum(a[i + 1, 0] - a[i, 0], 1e-6), 0, 1))[:, None]
    return a[i, 1:] * (1 - f) + a[i + 1, 1:] * f


class Hands:
    """Shapes of the hands, from the resting hand of the skeleton."""

    def __init__(self, figure):
        self.f = figure
        self.hinge, self.palm, self.way = {}, {}, {}
        for s in "lr":
            h = figure.head
            d = unit(h[f"middle1_{s}"] - h[f"hand_{s}"])
            k = h[f"pinky1_{s}"] - h[f"index1_{s}"]
            k = unit(k - d * (k @ d))
            n = np.cross(d, k)
            n = n * np.sign((h[f"thumb3_{s}"] - h[f"hand_{s}"]) @ n)
            self.way[s], self.hinge[s], self.palm[s] = d, k, n

    def curl(self, motion, side, finger=(18, 24, 16), index=None, thumb=(8, 10, 12), spread=0., amount=None):
        """Bends the fingers from the straight hand; angles in degrees for the three joints."""
        s = side
        axis = np.cross(self.way[s], self.palm[s])  # turns the way of the fingers towards the palm
        new = {}
        for f in ("index", "middle", "ring", "pinky", "thumb"):
            a = thumb if f == "thumb" else index if f == "index" and index is not None else finger
            add = dict(index=-2, middle=0, ring=3, pinky=6).get(f, 0) if a is finger else 0
            fan = dict(index=-1, middle=-.2, ring=.6, pinky=1.3).get(f, 0) * spread
            parent = motion.turns[f"hand_{s}"]
            for k in (1, 2, 3):
                j = f"{f}{k}_{s}"
                if f == "thumb":
                    d = unit(self.f.head[f"thumb3_{s}"] - self.f.head[f"thumb1_{s}"])
                    ax = unit(np.cross(d, self.palm[s] + (self.hinge[s] * .9 if k > 1 else 0 * d)))
                    m = turn(ax, a[k - 1])
                else:
                    m = turn(axis, a[k - 1] + add)
                    if k == 1 and fan: m = turn(self.palm[s], fan * (1 if s == "l" else -1)) @ m
                world = parent @ m
                new[j] = world
                parent = world
        for j, m in new.items(): motion.turns[j] = m if amount is None else slerp(motion.turns[j], m, np.broadcast_to(amount, motion.count))
        return motion


# Grip of the rifle in its own axes: x right, y up, -z to the muzzle. The origin lies in the neck of the stock.
GRIP = dict(
    r=dict(at=(.0, -.012, .01), way=(-.30, -.52, -.80), row=(.12, -.84, .50)),
    l=dict(at=(.0, -.030, -.285), way=(.62, .16, -.77), row=(.78, .02, .62)))


class Armed:
    def __init__(self, figure, hands):
        self.f, self.hands = figure, hands
        self.fix, self.wrist = {}, {}
        for s in "lr":
            g = GRIP[s]
            d, k = unit(np.array(g["way"], float)), np.array(g["row"], float)
            self.fix[s] = axes(d, k) @ axes(hands.way[s], hands.hinge[s]).T
            palm = self.fix[s] @ hands.palm[s]
            self.wrist[s] = np.array(g["at"]) - d * (.088 if s == "r" else .082) - palm * (.030 if s == "r" else .036)

    def hold(self, m, table, follow=.75, left=None, right=None, lead="chest"):
        """Moves the rifle by keys (seconds, x, y, z, yaw, pitch, roll) relative to the chest; both hands go with it.

        left, right: keys (seconds, share) when a hand is on the rifle."""
        f, n = self.f, m.count
        k = keys(n, m.length, table)
        at = f.solve(m)
        base = f.head["chest"]
        c = slerp(np.broadcast_to(np.eye(3), (n, 3, 3)), m.turns[lead], follow)
        aim = turn(np.tile([0, 1., 0], (n, 1)), k[:, 3]) @ turn(np.tile([1., 0, 0], (n, 1)), k[:, 4]) @ turn(np.tile([0, 0, 1.], (n, 1)), k[:, 5])
        r = c @ aim
        p = at["chest"] + np.einsum("tij,tj->ti", c, k[:, :3])
        share = {"l": np.ones(n) if left is None else keys(n, m.length, left)[:, 0], "r": np.ones(n) if right is None else keys(n, m.length, right)[:, 0]}
        # Where an arm is too short, the rifle comes closer.
        for _ in range(3):
            for s in "lr":
                long_ = np.linalg.norm(f.head[f"forearm_{s}"] - f.head[f"upperarm_{s}"]) + np.linalg.norm(f.head[f"hand_{s}"] - f.head[f"forearm_{s}"])
                d = at[f"upperarm_{s}"] - (p + np.einsum("tij,j->ti", r, self.wrist[s]))
                l = np.linalg.norm(d, axis=1)
                far = np.maximum(l - long_ * .975, 0) * share[s]
                p = p + unit(d) * far[:, None]
        for s, pole in (("r", (.40, -.90, .35)), ("l", (-.45, -.90, .15))):
            goal = p + np.einsum("tij,j->ti", r, self.wrist[s])
            hand = r @ self.fix[s]
            pole = np.einsum("tij,j->ti", c, np.array(pole))
            old = m.turns[f"hand_{s}"]
            m.reach(s, goal, "arm", amount=share[s], pole=pole)
            new = slerp(old, hand, share[s])
            m.bend(f"hand_{s}", new @ np.swapaxes(old, -1, -2))
        now = f.solve(m)
        for s in "lr":
            off = np.linalg.norm(p + np.einsum("tij,j->ti", r, self.wrist[s]) - now[f"hand_{s}"], axis=1) * (share[s] > .99)
            if off.max() > .02: print("hand", s, "misses the rifle by", round(float(off.max()), 3))
        self.hands.curl(m, "r", (58, 62, 40), index=(24, 30, 18), thumb=(18, 22, 26), amount=share["r"])
        self.hands.curl(m, "l", (46, 48, 30), thumb=(-6, 6, 14), amount=share["l"])
        chest = m.turns["chest"]
        m.turns["weapon"] = r
        m.places["weapon"] = np.einsum("tji,tj->ti", chest, p - at["chest"])
        return m


# Carriages of the rifle relative to the chest.
LOW = (.155, -.185, -.175, 50, -17, 10)
PORT = (.150, -.215, -.215, 58, 36, 10)
AIM = (.082, .245, -.325, 0, 0, 0)  # in the room of the figure
CROUCH = (.115, -.10, -.25, 28, 6, 8)


def sway(m, joint, table):
    """Small slow turns (degrees about x, y, z) that repeat with the clip: [(axis, size, times per loop, phase)]."""
    t = np.linspace(0, 2 * np.pi, m.count)
    for axis, size, times, phase in table:
        a = np.zeros(3)
        a["xyz".index(axis)] = 1
        m.bend(joint, turn(np.tile(a, (m.count, 1)), size * np.sin(t * times + phase)))
    return m


def upright(m, spine=0., chest=0., head=0.):
    """Straightens the back (degrees, positive leans back)."""
    if spine: m.bend("spine", euler(spine))
    if chest: m.bend("chest", euler(chest))
    if head: m.bend("neck", euler(head * .5)).bend("head", euler(head * .5))
    return m


def over_head(m, hands, table=((.105, .035, .05), (-.105, .025, .06)), pole=(.8, -.5, -.4)):
    """Both hands protect the head."""
    at = m.figure.solve(m)
    for s, o in zip("rl", table):
        goal = at["head"] + np.einsum("tij,j->ti", m.turns["head"], np.array(o) + [0, .065, 0])
        m.reach(s, goal, "arm", pole=[pole[0] * (1 if s == "r" else -1), *pole[1:]])
        d = np.einsum("tij,j->ti", m.turns["head"], unit(np.array([-.55 if s == "r" else .55, .35, .55])))
        k = np.einsum("tij,j->ti", m.turns["head"], np.array([0, -.6, .7]))
        for t in range(m.count):
            new = axes(d[t], k[t]) @ axes(hands.way[s], hands.hinge[s]).T
            step = new @ m.turns[f"hand_{s}"][t].T
            for j in m.turns:
                if m.under(j, f"hand_{s}"): m.turns[j][t] = step @ m.turns[j][t]
        hands.curl(m, s, (14, 20, 12))
    return m


class Moves:
    def __init__(self, figure):
        self.f, self.hands = figure, Hands(figure)
        self.armed = Armed(figure, self.hands)

    # Clips of people who stand or walk upright, and how far their straightest knee is bent.
    UPRIGHT = dict(idle=5, walk=5, jog=14, rifle_run=14, run=14, sprint=16, rifle_idle=12, rifle_walk=9, strafe=9, turn=6, hit=8, greeting=5, help=5, pickup=6)

    def take(self, name, *a, **k):
        m = carry_over(self.f, name, *a, **k)
        for n, knee in self.UPRIGHT.items():
            if name.replace("-", "_").startswith(n): return pm.tall(m, knee)
        return m

    def relaxed(self, m):
        self.hands.curl(m, "l", (15, 24, 14), thumb=(4, 8, 10))
        return self.hands.curl(m, "r", (18, 26, 15), thumb=(4, 8, 10))

    def hand_path(self, m, side, table, way, row, amount):
        """Moves one hand along keys (seconds, x, y, z) in the axes of the rifle; `amount`: keys (seconds, share)."""
        n = m.count
        r = m.turns["weapon"]
        p = m.figure.solve(m)["chest"] + np.einsum("tij,tj->ti", m.turns["chest"], m.places["weapon"])
        goal = p + np.einsum("tij,tj->ti", r, keys(n, m.length, table))
        share = keys(n, m.length, amount)[:, 0]
        old = m.turns[f"hand_{side}"].copy()
        hand = r @ (axes(way, row) @ axes(self.hands.way[side], self.hands.hinge[side]).T)
        m.reach(side, goal, "arm", amount=share, pole=(.8, -.6, .2) if side == "r" else (-.6, -.8, .2))
        m.bend(f"hand_{side}", slerp(old, hand, share) @ np.swapaxes(old, -1, -2))
        return m

    def rifle(self):
        """Clips of people with a rifle, by their names in the game."""
        T, hold, out = self.take, self.armed.hold, {}
        low = lambda m, f=.75: hold(m, [(0, *LOW)], f)
        out["idle"] = low(sway(upright(T("idle-subtle").close(), 1, 2), "head", [("y", 5, 1, 0), ("x", 1.5, 1, 1)]), .8)
        m = pm.narrow(T("idle-a").close(), .6)
        out["idle2"] = low(sway(sway(upright(m, 1, 2), "neck", [("y", 14, 1, 0), ("x", 3, 2, .5)]), "head", [("y", 16, 1, .3)]), .8)
        # Other ways to stand: the butt on the ground, or the rifle on the shoulder.
        m = self.hands.curl(sway(upright(pm.narrow(T("idle-a").close(), .5), 1, 1), "neck", [("y", 10, 1, 0)]), "l", (15, 24, 14), thumb=(4, 8, 10))
        at = self.f.solve(m)["chest"]
        low_ = (.385 - at[0, 1])
        hold(m, [(0, .262, low_, -.165, 4, 84, 6)], 0, left=[(0, 0)], right=[(0, 0)])
        self.hand_path(m, "r", [(0, .045, -.075, -.395)], (-.55, -.62, .20), (.12, .10, .95), [(0, 1)])
        self.hands.curl(m, "r", (50, 54, 34), thumb=(16, 20, 22))
        out["idle_rest"] = m
        m = self.hands.curl(sway(upright(pm.narrow(T("idle-listening").close(), .6), 1, 2), "head", [("y", 8, 1, 0)]), "l", (15, 24, 14), thumb=(4, 8, 10))
        hold(m, [(0, .205, -.12, .115, 12, 78, 0)], .9, left=[(0, 0)], right=[(0, 0)])
        at = self.f.solve(m)
        self.grasp(m, "r", at["chest"] + np.einsum("tij,j->ti", m.turns["chest"], np.array([.125, .015, -.185])), (-.30, .88, .18), (-.62, -.18, .70), "none", np.eye(3), (52, 56, 36), (14, 18, 20), (.25, -.95, .15))
        out["idle_sling"] = m
        out["walk"] = low(upright(pace(T("walk").close(), 1.22, knee=6, time=1.08), 2, 1), .7)
        # The speed between walking and running: long quick steps, no jogging with high knees.
        out["run"] = hold(upright(pace(T("walk-formal").close(), 2.06, knee=9, time=.75), 3, 6, -3), [(0, *PORT)], .7)
        out["jog"] = hold(pace(T("run-female").close(), 3.2, knee=20, time=.74), [(0, *PORT)], .7)
        out["sprint"] = hold(upright(pace(T("sprint").close(), 4.38, knee=22, time=.69), 7, 4, -8), [(0, *PORT)], .7)

        def shoulder(m, spine=0.):
            """The left side goes forward, the cheek to the stock."""
            upright(m, spine, -2, 0)
            m.bend("spine", euler(0, -13)).bend("torso", euler(0, -13)).bend("chest", euler(0, -13)).bend("clavicle_l", euler(0, -12))
            return m.bend("neck", euler(-13, 15, -6)).bend("head", euler(-4, 19, -12))

        def aim(m, spine=0.):
            shoulder(m, spine)
            return hold(m, [(0, *AIM)], 0)
        out["aim"] = aim(T("rifle-idle").close())
        out["aim_walk"] = aim(pace(T("walk").close(), 1.4, knee=11, time=1.02))
        out["aim_back"] = aim(self.back(pace(T("walk").close(), 1.4, knee=11, time=1.02)))
        out["aim_left"] = aim(pace_side(T("strafe-right").close(), 1.4))
        out["aim_right"] = aim(pace_side(T("strafe-left").close(), 1.4))
        # Low: on one knee, back upright enough to look over a wall.
        def low_body(m, back=30, head=-24):
            return m.bend("spine", euler(back * .5)).bend("torso", euler(back * .5)).bend("neck", euler(head * .3)).bend("head", euler(head * .5))
        def knee(back=6, look=0.):
            m = T("kneel").still(1.9, 91, 3.)
            sway(m, "torso", [("x", 1.1, 1, 0)])
            return sway(low_body(m, back, 0), "head", [("y", look, 1, 0)] if look else [])
        out["crouch"] = hold(knee(6, 6), [(0, .115, -.13, -.235, 34, -10, 10)], .75)
        out["crouch_aim"] = aim(knee(2))
        out["cover"] = hold(knee(-10, 14), [(0, .10, -.10, -.17, 60, 46, 10)], .8)
        out["sneak"] = hold(low_body(pace(T("crouch-walk").close(), 1.17, time=1.10), 46, -34), [(0, .150, -.10, -.225, 52, 24, 10)], .75)
        out.update(self.lying())
        # On top of the others: from the shoulders up.
        n = 1.
        still = T("rifle-idle").still(0, 19, .6)
        still.loop = False
        x, y, z, a, b, c = AIM
        m = shoulder(still.copy())
        kick = keys(m.count, m.length, [(0, 0), (.05, 1), (.18, .25), (.34, 0), (.6, 0)])[:, 0]
        m.bend("chest", euler(4), amount=kick).bend("clavicle_r", euler(0, -7), amount=kick)
        out["fire"] = hold(m, [(0, *AIM), (.05, x, y + .014, z + .040, a, b + 4.5, c - 2), (.2, x, y + .004, z + .008, a, b + 1, c), (.36, *AIM), (.6, *AIM)], 0)
        out["reload"] = self.reload(still)
        m = upright(still.sample(18, .56), 0, 2)
        out["switch"] = hold(m, [(0, *LOW), (.2, .22, -.33, -.05, 10, -62, 30), (.32, .22, -.33, -.05, 10, -62, 30), (.56, *LOW)], .8)
        m = T("hit-chest")
        out["hit"] = low(m)
        # Reaches forward for something while the left hand keeps the rifle.
        m = T("idle-subtle").still(0, 34, 1.1)
        out["interact"] = self.reach_out(hold(m, [(0, *LOW), (.3, .02, -.24, -.16, 62, -48, 20), (.8, .02, -.24, -.16, 62, -48, 20), (1.1, *LOW)], .8, right=[(0, 1), (.2, 0), (.85, 0), (1.1, 1)]))
        m = T("jump-start", .16, .82)
        out["jump"] = hold(m, [(0, *LOW), (.2, *PORT)], .7)
        out["fall"] = hold(T("jump-air").close(), [(0, *PORT)], .7)
        out["land"] = hold(T("jump-land", .22, 1.1), [(0, *PORT), (.5, *LOW)], .7)
        out["vault"] = self.vault()
        m = T("help-one-arm").close()
        out["wave"] = hold(m, [(0, .02, -.22, -.18, 60, -48, 16)], .8, right=[(0, 0)])
        out["talk"] = hold(self.relaxed(T("idle-talking").close()), [(0, .02, -.24, -.17, 62, -50, 16)], .8, right=[(0, 0)])
        out["swim"] = self.swim()
        for s in ("left", "right"):
            out[f"turn_{s}"] = low(T(f"turn-{s}-90"))
        m = T("death-c") if False else T("tired-kneeling").close()
        out["down"] = hold(m, [(0, .05, -.30, -.16, 60, -30, 12)], .8)
        out["sit"] = hold(T("sit-ground-idle").close(), [(0, .06, -.16, -.24, 66, 40, 10)], .8)
        for name in ("run", "jog", "sprint", "walk", "sneak", "aim_walk"): out[name].loop = True
        return out

    def back(self, m):
        """The same steps the other way."""
        q = Motion(m.figure, {j: v[::-1].copy() for j, v in m.turns.items()}, m.hips[::-1].copy(), m.length, True)
        q.places = {j: v[::-1].copy() for j, v in m.places.items()}
        return q

    def lying(self):
        """Prone: on the elbows, the rifle in front."""
        out = {}
        for name, source in (("prone", "pistol-prone"), ("crawl", "crawl")):
            m = self.take(source).close()
            at = m.figure.solve(m)
            if name == "crawl":
                v = np.median(np.abs(np.gradient(at["toes_l"][:, 2], m.length / (m.count - 1))))
                m.length = 1.55
                m.bend("chest", euler(10)).bend("neck", euler(16)).bend("head", euler(14))
                # Elbow by elbow; the rifle lies across the arms.
                k = np.linspace(0, m.length, 9)
                table = [(t, .05 + .03 * np.sin(2 * np.pi * i / 8), .17 + .008 * np.cos(4 * np.pi * i / 8), -.285 - .05 * np.sin(2 * np.pi * i / 8), 74 + 8 * np.sin(2 * np.pi * i / 8), 2, 0) for i, t in enumerate(k)]
                q = self.flat_hold(m, table)
            else:
                m.bend("chest", euler(8)).bend("neck", euler(4)).bend("head", euler(-2, 0, -6))
                q = self.flat_hold(m, [(0, .09, .235, -.42, 1, 0, 0)])
            out[name] = q
        return out

    def flat_hold(self, m, table):
        """The rifle in the room of the figure: x and height above the ground, z from the chest."""
        n = m.count
        k = keys(n, m.length, table)
        at = m.figure.solve(m)["chest"]
        r = turn(np.tile([0, 1., 0], (n, 1)), k[:, 3]) @ turn(np.tile([1., 0, 0], (n, 1)), k[:, 4]) @ turn(np.tile([0, 0, 1.], (n, 1)), k[:, 5])
        p = np.stack([k[:, 0], k[:, 1], at[:, 2] + k[:, 2]], 1)
        for s, pole in (("r", (.8, -.9, .1)), ("l", (-.6, -.9, .1))):
            goal = p + np.einsum("tij,j->ti", r, self.armed.wrist[s])
            old = m.turns[f"hand_{s}"].copy()
            m.reach(s, goal, "arm", pole=pole)
            m.bend(f"hand_{s}", (r @ self.armed.fix[s]) @ np.swapaxes(old, -1, -2))
        self.hands.curl(m, "r", (58, 62, 40), index=(24, 30, 18), thumb=(18, 22, 26))
        self.hands.curl(m, "l", (46, 48, 30), thumb=(-6, 6, 14))
        m.turns["weapon"] = r
        m.places["weapon"] = np.einsum("tji,tj->ti", m.turns["chest"], p - at)
        return m

    def reload(self, still):
        """Bolt up and back, five rounds from the pouch, down into the magazine, bolt forward."""
        m = still.sample(52, 1.7)
        look = keys(m.count, m.length, [(0, 0), (.3, 1), (1.35, 1), (1.7, 0)])[:, 0]
        m.bend("neck", euler(-12, 6), amount=look).bend("head", euler(-14, 8, 4), amount=look)
        w = (.055, .02, -.315, 26, 14, 18)
        self.armed.hold(m, [(0, *LOW), (.28, *w), (.62, w[0], w[1] - .02, w[2], 30, 18, 22), (.95, *w), (1.08, w[0], w[1] - .022, w[2], 26, 12, 18), (1.4, *w), (1.7, *LOW)], .6, right=[(0, 1), (.12, 0), (1.5, 0), (1.7, 1)])
        knob = (.075, -.045, .021)
        path = [(0, .06, -.05, .08), (.24, *knob), (.33, .070, .015, .021), (.45, .070, .015, .116), (.68, .20, -.30, .10), (.80, .20, -.31, .09), (1.0, .045, .125, -.015), (1.10, .040, .085, -.015), (1.22, .070, .015, .116),
                (1.33, .070, .015, .021), (1.42, *knob), (1.7, .06, -.05, .08)]
        self.hand_path(m, "r", path, (-.42, -.30, -.85), (.25, -.90, .35), [(0, 0), (.14, 1), (1.45, 1), (1.6, 0)])
        self.hands.curl(m, "r", (40, 46, 28), thumb=(20, 20, 16), amount=keys(m.count, m.length, [(0, 0), (.14, 1), (1.45, 1), (1.6, 0)])[:, 0])
        return m

    def vault(self):
        """A leap over the wall: the right leg goes first, the left one follows bent, the free hand keeps the balance."""
        a = self.take("jump-start", .1, .60)
        b = self.take("jump-air").still(0, 6, .15)
        m = a.then(b, .12).sample(21, .66)
        t = np.linspace(0, 1, m.count)
        first, second = np.sin(np.pi * np.clip(t / .86, 0, 1)), np.sin(np.pi * np.clip((t - .06) / .94, 0, 1))
        m.bend("hips", euler(-15, 10, 0), amount=first).bend("chest", euler(-5, -16, 0), amount=first).bend("head", euler(12, 6, 0), amount=first)
        for s, o, amount, pole in (("r", (.02, -.50, -.40), first, (.12, .5, -1)), ("l", (-.13, -.36, .30), second, (-.55, -.45, -1))):
            m.reach(s, m.figure.solve(m)[f"thigh_{s}"] + np.array(o), amount=np.clip(amount * 1.1, 0, 1), pole=pole)
        q = self.armed.hold(m, [(0, *PORT)], .7, left=[(0, 1), (.12, 0), (.45, 0), (.66, 1)])
        side = q.figure.solve(q)["chest"] + [-.46, -.20, -.10]
        q.reach("l", side, "arm", amount=second, pole=(-.6, -.6, .6))
        return q

    def swim(self):
        m = self.take("swim-fwd").close()
        m.length = 1.9
        # The rifle hangs on the back.
        n = m.count
        c = m.turns["chest"]
        m.turns["weapon"] = c @ (turn([0, 0, 1.], 32) @ turn([1., 0, 0], 90) @ turn([0, 0, 1.], 90))
        m.places["weapon"] = np.tile([.10, -.16, .175], (n, 1))
        m.bend("hips", euler(9)).bend("neck", euler(7)).bend("head", euler(8))  # the legs lie deeper, the face looks over the water
        # The game puts the origin .24 m below the surface: water up to the chin.
        m.hips = m.hips - [0, m.figure.solve(m)["head"][:, 1].mean() - .28, 0]
        return m

    def people(self, woman=False):
        """Clips of people without a rifle. A sari asks for shorter and quicker steps."""
        T, out, R = self.take, {}, self.relaxed
        short = .92 if woman else 1

        def joined(m, low=-.36):
            """The hands lie in each other in front."""
            for s, o in (("l", (-.035, low, -.205)), ("r", (.030, low + .015, -.225))):
                at = m.figure.solve(m)
                m.reach(s, at["chest"] + np.einsum("tij,j->ti", m.turns["chest"], np.array(o)), "arm", pole=(-.7 if s == "l" else .7, -.8, .3))
                x = 1 if s == "l" else -1
                hand = axes((.75 * x, -.45, -.35), (.10 * x, -.62, .78)) @ axes(self.hands.way[s], self.hands.hinge[s]).T
                m.bend(f"hand_{s}", m.turns["chest"] @ hand @ np.swapaxes(m.turns[f"hand_{s}"], -1, -2))
            return R(m)
        calm = [("y", 6, 1, 0), ("x", 1.5, 1, 1)]
        still = lambda: sway(upright(pm.narrow(T("idle-subtle").close(), .6), 1, 2), "head", calm)
        out["idle"] = joined(still()) if woman else R(still())
        out["idle2"] = R(sway(upright(pm.narrow(T("idle-a").close()), 1, 2), "neck", [("y", 16, 1, 0), ("x", 3, 2, .4)]))
        out["idle3"] = sway(pm.narrow(T("idle-foldarms").close()), "head", [("y", 9, 1, 1), ("x", 2, 1, 0)])
        out["listen"] = joined(self.listen()) if woman else self.listen()
        out["walk"] = R(upright(pace(T("walk-female" if woman else "walk-formal").close(), 1.2 if woman else 1.35, knee=5, time=.98 * short), 3, 3, -1))
        out["walk_fast"] = R(upright(pace(T("walk-formal").close(), 2.15, knee=6, time=.77 * short), 4, 4, -2))
        out["walk_slow"] = R(upright(pace(T("walk-female" if woman else "walk-formal").close(), .9, knee=4, time=1.28 * short), 1, 1))
        out["run"] = R(upright(pace(T("run-female").close(), 3.22, knee=20, time=.74 * short), 6, 4, -7))
        out["crouch"] = over_head(T("crouch-idle").close(), self.hands)
        m = T("tired-hunched").close()
        m.length = 2.4
        out["crouch2"] = over_head(m, self.hands, ((.085, .045, .06), (-.09, .02, .07)))
        out["crouch3"] = T("sit-ground-crying").close()
        out["sit"] = R(T("sitting-idle").close())
        out["sit_ground"] = R(T("sit-ground-idle").close())
        out["sit_talk"] = T("sitting-talking").close()
        out["talk"] = pm.narrow(T("idle-talking").close())
        out["wave"] = T("help-one-arm").close()
        out["greet"] = T("greeting")
        out["interact"] = self.reach_out(R(T("idle-subtle").still(0, 34, 1.1)))
        out["receive"] = self.receive(out["interact"].copy())
        out["pick_up"] = T("pick-up")
        out["kneel"] = T("kneel")
        out["carry_walk"] = pace(T("walk-carry").close(), 1.35, knee=6, time=1.02 * short)
        out["hit"] = T("hit-chest")
        out["shiver"] = self.shiver()
        for s in ("left", "right"): out[f"turn_{s}"] = R(T(f"turn-{s}-90"))
        out["swim"] = T("swim-fwd").close()
        if woman:
            out["read"] = self.read()
            # A hand at the end of the sari on the shoulder.
            m = R(sway(upright(pm.narrow(T("idle-a").close()), 1, 1), "head", [("y", 7, 1, 0)]))
            at = m.figure.solve(m)
            self.grasp(m, "r", at["chest"] + np.einsum("tij,j->ti", m.turns["chest"], np.array([-.035, .020, -.205])), (-.80, .42, .25), (-.25, -.85, .35), "none", np.eye(3), (40, 44, 26), (14, 16, 14), (.55, -.85, .1))
            out["idle_sari"] = m
        else: out.update(self.old())
        return out

    def grasp(self, m, side, goal, way, row, joint, turn_, curl=(58, 60, 38), thumb=(16, 20, 24), pole=None):
        """A hand goes to a place of the figure and holds a thing whose turn is given in the room of the figure."""
        n = m.count
        m.reach(side, np.broadcast_to(goal, (n, 3)), "arm", pole=pole)
        hand = axes(way, row) @ axes(self.hands.way[side], self.hands.hinge[side]).T
        old = m.turns[f"hand_{side}"].copy()
        m.bend(f"hand_{side}", np.broadcast_to(hand, (n, 3, 3)) @ np.swapaxes(old, -1, -2))
        self.hands.curl(m, side, curl, thumb=thumb)
        if joint in self.f.names: m.turns[joint] = np.broadcast_to(turn_, (n, 3, 3)).copy()
        return m

    def reach_out(self, m):
        """Gives or takes a thing: the right hand goes forward at the height of the belt, palm up, and comes back."""
        m.loop = False
        share = keys(m.count, m.length, [(0, 0), (.12, .06), (.38, 1), (.56, 1), (.70, .62), (.94, .05), (1.1, 0)])[:, 0]
        hold = keys(m.count, m.length, [(0, 0), (.12, .06), (.38, 1), (.52, 1), (.68, 0), (1.1, 0)])[:, 0]  # the fingers let go first
        for joint, angle in (("spine", -3), ("chest", -4)): m.bend(joint, euler(angle), amount=share)
        goal = m.figure.solve(m)["chest"] + [.075, -.170, -.400]
        hand = axes((-.14, .02, -1), (-.98, -.16, .12)) @ axes(self.hands.way["r"], self.hands.hinge["r"]).T
        old = m.turns["hand_r"].copy()
        m.reach("r", goal, "arm", amount=share, pole=(.45, -.88, .15))
        m.bend("hand_r", slerp(old, np.broadcast_to(hand, old.shape), np.minimum(share, .35 + .65 * hold)) @ np.swapaxes(old, -1, -2))
        return self.hands.curl(m, "r", (-3, 2, 2), thumb=(48, 34, 22), amount=hold)

    def receive(self, m):
        """Takes the register with both hands; it lies on the left one from then on."""
        share = keys(m.count, m.length, [(0, 0), (.38, 1), (1.1, 1)])[:, 0]
        goal = m.figure.solve(m)["chest"] + [-.030, -.175, -.360]
        hand = axes((.46, .02, -.88), (.87, .10, .46)) @ axes(self.hands.way["l"], self.hands.hinge["l"]).T
        old = m.turns["hand_l"].copy()
        m.reach("l", goal, "arm", amount=share, pole=(-.30, -.94, .25))
        m.bend("hand_l", slerp(old, np.broadcast_to(hand, old.shape), share) @ np.swapaxes(old, -1, -2))
        self.hands.curl(m, "l", (-2, 3, 2), thumb=(-4, 4, 6), amount=share)
        low = m.figure.solve(m)["hand_r"] + share[:, None] * [.025, -.082, .015]
        m.reach("r", low, "arm", pole=(.45, -.88, .15))
        if "book" in self.f.names:  # it lies on both palms
            m.turns["book"] = np.broadcast_to(euler(8, 4, 0), (m.count, 3, 3)).copy()
            at = m.figure.solve(m)
            over = at["middle1_l"] - at["hand_l"] + [.050, .034, -.035]
            m.places["book"] = np.einsum("tji,tj->ti", m.turns["hand_l"], over)
        return m

    def read(self):
        """Amina with the register: the open book on the left hand, the right one goes down the page."""
        m = sway(upright(pm.narrow(self.take("idle-subtle").close(), .5).sample(121, 4.), 0, 1), "head", [("y", 2.5, 2, 0)])
        m.bend("neck", euler(-13, 5)).bend("head", euler(-13, 6))
        at = m.figure.solve(m)["chest"]
        self.grasp(m, "l", at + [-.035, -.115, -.265], (.80, .22, -.56), (.52, .10, .85), "book", euler(31, 6, 0), (22, 26, 16), (-10, 4, 8), (-.30, -.94, .25))
        t = np.linspace(0, 2 * np.pi, m.count)
        down = np.interp(t / (2 * np.pi), [0, .12, .75, .85, 1], [0, 0, 1, 0, 0])
        self.grasp(m, "r", at + np.stack([.098 + .012 * np.sin(t * 5), .030 - .045 * down, -.330 + .055 * down], 1), (-.62, -.35, -.70), (.05, -.88, .45), "none", np.eye(3), (44, 50, 30), (20, 22, 16), (.35, -.90, .30))
        self.hands.curl(m, "r", (52, 56, 34), index=(16, 18, 10), thumb=(18, 20, 14))
        return m

    def listen(self):
        m = self.relaxed(upright(pm.narrow(self.take("idle-subtle").close(), .6), 0, 0))
        m.bend("neck", euler(-3, 0, 5)).bend("head", euler(-4, 0, 7))
        return sway(m, "head", [("x", 3.2, 2, 0), ("z", 1.5, 1, 1)])

    def shiver(self):
        m = self.take("shiver").still(0, 75, 2.5)
        return sway(sway(m, "chest", [("x", 1.2, 9, 0), ("y", .8, 7, 1)]), "head", [("x", 1.5, 8, 0)])

    def old(self):
        """Bent back, short steps, one hand on a stick in front."""
        out = {}
        for name, source, speed in (("old_idle", "idle-subtle", 0), ("old_walk", "walk-cautious", 1.0), ("old_walk_fast", "walk-injured", 1.9)):
            m = self.take(source).close()
            if speed: pace(m, speed, knee=16, time=1.24 if speed < 1.5 else .96)
            m.bend("spine", euler(-9)).bend("torso", euler(-8)).bend("chest", euler(-7)).bend("neck", euler(9)).bend("head", euler(10))
            at = m.figure.solve(m)
            phase = np.linspace(0, 2 * np.pi, m.count)
            walks = 1. if speed else 0.
            goal = np.stack([.255 + 0 * phase, .815 + .018 * walks * np.sin(phase), at["hips"][:, 2] - .30 - .10 * walks * np.cos(phase)], 1)
            lean = turn(np.tile([1., 0, 0], (m.count, 1)), 3 + walks * 11 * np.cos(phase))
            self.grasp(m, "r", goal, (-.1, -.45, -.9), (.1, -.85, .5), "stick", lean, pole=(.6, -.7, .5))
            self.hands.curl(m, "l", (24, 34, 20), thumb=(6, 10, 12))
            out[name] = m
        return out


def pace_side(m, speed):
    """Sideways steps at the right speed: the time of the clip alone, their slides are small."""
    v = []
    dt = m.length / (m.count - 1)
    for heel, ball, _ in soles(m).values():
        low = np.minimum(heel[:, 1], ball[:, 1])
        x = np.gradient((heel + ball)[:, 0] / 2, dt)
        v.append(np.abs(x[low < low.min() + .03]))
    v = np.median(np.concatenate(v))
    m.length *= np.clip(v / speed, .6, 1.5)
    return m


def faces(figure):
    """Shapes of the face, one moment each: turns and places of a few joints."""
    f = figure
    names = [n for n in f.names if n.split("_")[0] in ("eye", "lidup", "liddown", "browin", "browout", "cheek", "mouth") or n in ("lipup", "lipdown", "jaw")]
    out = {}

    def shape(name, turns=None, places=None):
        t, p = {n: np.eye(3) for n in names}, {n: np.zeros(3) for n in names}
        for table, store, make in ((turns, t, lambda v: euler(*v)), (places, p, lambda v: np.array(v, float) / 1000)):
            for n, v in (table or {}).items():
                both = [(n, v)] if n in f.names else [(f"{n}_l", (-v[0], *v[1:]) if store is p else v), (f"{n}_r", v)]
                for k, w in both: store[k] = make(w)
        out[name] = t, p
    # Lengths in millimetres: x outwards for both sides, y up, z back. Angles: x is the turn that lowers or lifts.
    shape("face_blink", dict(lidup=(-27, 0, 0), liddown=(5, 0, 0)), dict(browin=(0, -.6, 0), browout=(0, -.6, 0)))
    shape("face_open", dict(jaw=(-13, 0, 0)), dict(mouth=(-1.2, -.6, .4), lipup=(0, .8, 0)))
    shape("face_narrow", dict(jaw=(-5, 0, 0)), dict(mouth=(-5.5, 0, -3), lipup=(0, -.4, -3.2), lipdown=(0, .4, -3.2), cheek=(-1.2, 0, 0)))
    shape("face_wide", dict(jaw=(-4, 0, 0)), dict(mouth=(3.2, .4, 1.8), lipup=(0, .6, .5), cheek=(.8, .8, 0)))
    shape("face_smile", dict(lidup=(-2, 0, 0), liddown=(4, 0, 0), jaw=(2.4, 0, 0)), dict(mouth=(3.0, 4.0, 1.0), cheek=(1.4, 3.4, -1.2), lipup=(0, -.7, .5), lipdown=(0, .7, .4), browout=(0, .4, 0)))
    shape("face_brows", None, dict(browin=(0, 3.2, 0), browout=(0, 2.6, 0)))
    shape("face_worry", dict(lidup=(-3, 0, 0)), dict(browin=(-1.4, 3.6, -.3), browout=(0, -1.4, 0), mouth=(.4, -1.8, .4), lipdown=(0, .6, 0)))
    shape("face_stern", dict(lidup=(-5, 0, 0), liddown=(3, 0, 0)), dict(browin=(-1.8, -2.8, -.6), browout=(0, -.6, 0), mouth=(-.6, -.8, 0), lipup=(0, -.6, 0), lipdown=(0, .8, 0)))
    shape("face_fear", dict(lidup=(7, 0, 0), liddown=(-2, 0, 0), jaw=(-4, 0, 0)), dict(browin=(-1., 4., 0), browout=(0, 1.8, 0), mouth=(1.8, -1.0, .8)))
    return out


def library(figure, path, clips, face=None):
    g = Glb()
    j = g.skeleton(figure.names, figure.parent, figure.head)
    print(path.name)
    ends = {n[:-1] for n in figure.names if n.startswith(("scarf_", "sari_end"))}
    for name, m in clips.items():
        pm.write(g, name, pm.skirts(pm.dangle(m, sorted(ends))), j)
    for name, (turns, places) in (face or {}).items():
        out = [(j[n], "rotation", pm.quaternion(m[None])) for n, m in turns.items() if n in j]
        rest = lambda n: figure.head[n] - figure.head[figure.parent[n]]
        out += [(j[n], "translation", (rest(n) + p)[None]) for n, p in places.items() if n in j]
        g.animation(name, [0.], out)
    if face:  # goes on top of everything: the chest rises, the shoulders with it
        t = np.linspace(0, 4.2, 29)
        up = np.clip(np.sin(t / 4.2 * 2 * np.pi - .5 * np.pi) * .5 + .5, 0, 1) ** 1.3
        size = dict(torso=(.9, 0, 0), chest=(1.7, 0, 0), neck=(-1.6, 0, 0), head=(-.6, 0, 0), clavicle_l=(0, 0, -1.7), clavicle_r=(0, 0, 1.7))
        g.animation("breathe", t, [(j[n], "rotation", pm.quaternion(np.array([euler(*(np.array(v) * u)) for u in up]))) for n, v in size.items()])
    g.write(path)
    print(path.name, len(clips), "clips", len(g.data) // 1024, "kB")


def libraries(models):
    """One file of motions for each way to be dressed; the names of the clips are the same in all of them."""
    f = pm.Figure.of(models / "people_rafiq.glb")
    library(f, models / "people_motion_rifle.glb", Moves(f).rifle())
    f = pm.Figure.of(models / "people_farmer.glb")
    f.names.append("stick")  # of the old man
    f.parent["stick"], f.head["stick"] = "hand_r", f.head["hand_r"] * .35 + f.head["middle1_r"] * .65
    library(f, models / "people_motion.glb", Moves(f).people(), faces(f))
    f = pm.Figure.of(models / "people_amina.glb")
    library(f, models / "people_motion_sari.glb", Moves(f).people(True))


if __name__ == "__main__":
    from pathlib import Path
    libraries(Path(__file__).resolve().parents[1] / "models")
