"""The stage: a road of straights and bends with a height for each metre. Everything else is placed along it.

Yaw 0 drives to -z, positive turns go to the left, as in the engine. `points()` gives one row for each half metre.
"""
import math

import numpy as np

STEP = 0.5
START = 40.0       # the start line, metres from the beginning of the road
HALF = 4.2         # from the middle to the edge of the gravel

# (length) is a straight, (angle, radius) a bend; positive angles go to the left.
WAY = [
    (125,),                                                   # tea garden
    (62, 85), (40,), (-96, 66), (58,), (58, 92), (-52, 78), (46,), (70, 60), (56,),   # and down to the ford
    (-70, 44), (16,),                                         # forest
    (74, 38), (-62, 34), (22,), (-88, 24), (24,), (70, 34), (30,), (44, 46), (-36, 60), (40,),
    (158, 16), (36,), (-120, 20), (30,), (-34, 60), (62,),    # up the hill, over the top
    (56, 96), (78,), (-84, 78), (110,), (62, 100), (-46, 120), (96,),                 # rice fields
    (84, 40), (22,), (-96, 36), (48,), (40, 70), (140,),      # village and finish
]

# Heights: (metre, height). Between them a smooth curve; jumps are added on top.
HEIGHTS = [(0, 21), (60, 21), (150, 22.5), (232, 24.5), (320, 24), (420, 21), (520, 16.5), (600, 11), (680, 5), (726, 2.2), (748, 2.2),
           (780, 3.5), (840, 6), (930, 9), (1000, 11), (1100, 14), (1180, 18), (1240, 21), (1320, 25), (1400, 27.5), (1440, 26),
           (1500, 20.5), (1570, 15), (1640, 11.8), (1700, 11), (1960, 11), (2040, 11.5), (2085, 12.8), (2130, 14.3), (2200, 15), (2520, 15)]

# A ramp of `rise` metres over `up` metres and down again over `down` metres. The top is at `at`.
JUMPS = [dict(at=234, rise=0.9, up=24, down=9), dict(at=1406, rise=1.4, up=28, down=10), dict(at=1566, rise=0.8, up=20, down=9),
         dict(at=1776, rise=1.1, up=22, down=9), dict(at=2082, rise=0.9, up=20, down=8)]
FORD = (728, 746)      # from and to
FINISH = 2420.0
MUD = (752, 1262)      # the wet road through the forest
RICE = (1600, 2050)
VILLAGE = 2120


def points():
    """Rows of s, x, y, z, yaw (degrees), curvature (1/m, positive to the left)."""
    curve = []
    for part in WAY:
        if len(part) == 1:
            curve += [0.0] * int(round(part[0] / STEP))
        else:
            angle, radius = part
            length = math.radians(abs(angle)) * radius
            curve += [math.copysign(1 / radius, angle)] * int(round(length / STEP))
    curve = np.array(curve)
    # Nobody turns the wheel at once: bends begin and end softly.
    n = int(22 / STEP)
    window = np.hanning(n + 2)[1:-1]
    curve = np.convolve(np.pad(curve, n, mode="edge"), window / window.sum(), "same")[n:-n]
    yaw = np.concatenate([[0], np.cumsum((curve[1:] + curve[:-1]) / 2 * STEP)])
    x = np.concatenate([[0], np.cumsum(-np.sin((yaw[1:] + yaw[:-1]) / 2) * STEP)])
    z = np.concatenate([[0], np.cumsum(-np.cos((yaw[1:] + yaw[:-1]) / 2) * STEP)])
    s = np.arange(len(curve)) * STEP
    y = smooth_heights(s)
    for j in JUMPS:
        t = s - j["at"]
        up = np.clip(1 + t / j["up"], 0, 1)
        up = up * up * (1.35 - 0.35 * up)          # gets steeper towards the top
        down = np.clip(1 - t / j["down"], 0, 1)
        down = down * down * (3 - 2 * down)
        y = y + j["rise"] * np.where(t <= 0, up, down)
    n = 7
    y = np.convolve(np.pad(y, n, mode="edge"), np.ones(n) / n, "same")[n:-n]
    middle = (x.min() + x.max()) / 2, (z.min() + z.max()) / 2
    return np.stack([s, x - middle[0], y, z - middle[1], np.degrees(yaw), curve], 1)


def smooth_heights(s):
    """Monotone cubic curve through HEIGHTS (no scipy here)."""
    hx, hy = np.array(HEIGHTS, dtype=float).T
    d = np.diff(hy) / np.diff(hx)
    m = np.zeros(len(hx))
    for i in range(1, len(hx) - 1):
        if d[i - 1] * d[i] > 0:
            w1, w2 = 2 * (hx[i + 1] - hx[i]) + hx[i] - hx[i - 1], hx[i + 1] - hx[i] + 2 * (hx[i] - hx[i - 1])
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])
    i = np.clip(np.searchsorted(hx, s, "right") - 1, 0, len(hx) - 2)
    h = hx[i + 1] - hx[i]
    t = np.clip((s - hx[i]) / h, 0, 1)
    return (2 * t**3 - 3 * t**2 + 1) * hy[i] + (t**3 - 2 * t**2 + t) * h * m[i] + (-2 * t**3 + 3 * t**2) * hy[i + 1] + (t**3 - t**2) * h * m[i + 1]


def calls(p):
    """What the co-driver says: from the bends of the road, joined with jumps, the ford and the finish."""
    c, s, yaw = p[:, 5], p[:, 0], p[:, 4]
    out, i = [], 0
    while i < len(c):
        j = i
        while j < len(c) and abs(c[j]) > 1 / 260 and np.sign(c[j]) == np.sign(c[i]):
            j += 1
        if j > i:
            radius, angle = 1 / np.abs(c[i:j]).max(), abs(yaw[j - 1] - yaw[i])
            grade = 1 if radius < 24 else 2 if radius < 36 else 3 if radius < 47 else 4 if radius < 65 else 5 if radius < 88 else 6
            out.append(dict(s=float(s[i]), kind="left" if c[i] > 0 else "right", grade=grade, hairpin=bool(grade == 1 and angle > 140), long=bool(angle > 80 and radius > 50)))
        i = max(j, i + 1)
    out += [dict(s=j["at"] - 6.0, kind="jump") for j in JUMPS] + [dict(s=float(FORD[0] - 4), kind="ford"), dict(s=FINISH, kind="finish")]
    out.sort(key=lambda n: n["s"])
    return out


if __name__ == "__main__":
    p = points()
    print("length", p[-1, 0], "x", p[:, 1].min(), p[:, 1].max(), "z", p[:, 3].min(), p[:, 3].max(), "steepest", np.abs(np.diff(p[:, 2]) / STEP).max())
