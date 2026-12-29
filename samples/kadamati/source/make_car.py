"""The car, its wheel, and its four liveries. An own design: a short, high three-door car with a snub nose and round lamps.

It is named Shalik, after the myna bird. The liveries are named after birds too.
"""
import math

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from kit import Mesh, Node, ball, box, cylinder, lathe, smooth, write_glb

ARCH, AXLE_FRONT, AXLE_REAR, HUB = 0.425, -1.34, 1.26, 0.35


def lerp_table(z, table):
    zs, vs = zip(*table)
    return np.interp(z, zs, vs)


def ease(z, table):
    """Like lerp_table, but round at the points."""
    k = np.linspace(-0.09, 0.09, 9)
    return np.mean([lerp_table(z + d, table) for d in k], 0)


HALF_WIDTH = [(-1.98, 0.44), (-1.93, 0.60), (-1.82, 0.735), (-1.60, 0.82), (-1.2, 0.86), (-0.7, 0.845), (0.5, 0.845), (1.2, 0.875), (1.55, 0.85), (1.76, 0.76), (1.88, 0.60)]
BELT = [(-1.98, 0.56), (-1.90, 0.68), (-1.72, 0.79), (-1.35, 0.875), (-0.75, 0.895), (0.2, 0.90), (0.9, 0.93), (1.3, 0.96), (1.7, 0.93), (1.88, 0.84)]
SILL = [(-1.98, 0.34), (-1.80, 0.27), (-0.8, 0.24), (0.8, 0.24), (1.7, 0.30), (1.88, 0.40)]


def lower_edge(z):
    y = lerp_table(z, SILL)
    for axle in (AXLE_FRONT, AXLE_REAR):
        d = np.abs(z - axle)
        y = np.where(d < ARCH, np.maximum(y, HUB + np.sqrt(np.maximum(ARCH ** 2 - d ** 2, 0))), y)
    return y


def body():
    m = Mesh()
    z = np.unique(np.round(np.concatenate([np.linspace(-1.98, 1.88, 58)]
                                          + [axle + ARCH * np.sin(np.linspace(-1, 1, 19) * math.pi / 2) for axle in (AXLE_FRONT, AXLE_REAR)]), 4))
    w, belt, low = ease(z, HALF_WIDTH), ease(z, BELT), lower_edge(z)
    # From the lower edge up the side, round the shoulder, and over the top to the middle.
    side = np.array([0, 0.16, 0.34, 0.5, 0.66, 0.82, 0.93])
    bulge = np.array([0.965, 0.985, 0.998, 1.0, 0.992, 0.972, 0.945])
    top_x, top_y = np.array([0.895, 0.80, 0.55, 0.28, 0.0]), np.array([0.0, 0.012, 0.026, 0.034, 0.037])
    rows = []
    for zz, ww, bb, ll in zip(z, w, belt, low):
        edge = bb - 0.05
        hood = 1.0 if zz < -0.7 else 0.6
        row = [(ww * k, ll + (edge - ll) * t, zz) for t, k in zip(side, bulge)] + [(ww * 0.925, bb - 0.018, zz)]
        row += [(ww * x, bb + y * hood, zz) for x, y in zip(top_x, top_y)]
        rows.append(row)
    p = np.array(rows)
    full = np.concatenate([p, (p * np.array([-1, 1, 1]))[:, -2::-1]], 1)
    m.grid("above", full[:, 7:-7])
    m.grid("side", full[:, :8])
    m.grid("side", full[:, -8:])
    # Nose and tail: closed with a slightly round panel.
    for k, out in ((0, -0.035), (-1, 0.03)):
        ring = full[k]
        centre = ring.mean(0) + np.array([0, 0, out])
        inner = centre + (ring - centre) * np.array([0.5, 0.5, 1]) + np.array([0, 0, out * 0.8])
        inner[:, 2] = centre[2]
        for i in range(len(ring) - 1):
            a, b, c, d = ring[i], ring[i + 1], inner[i + 1], inner[i]
            quads = [a, b, c, a, c, d, d, c, centre]
            m.add("above", quads if out > 0 else [quads[j] for j in (0, 2, 1, 3, 5, 4, 6, 8, 7)])
        a, b = ring[-1], ring[0]
        quads = [a, b, centre]
        m.add("above", quads if out > 0 else quads[::-1])
    return m


def cabin():
    """Roof, pillars and windows. The windows are dark: nobody sees that the car is empty."""
    m = Mesh()
    t = np.array([0, 0.09, 0.3, 0.5, 0.7, 0.88, 1.0])                       # from the shoulder to the roof
    half = lambda k, z: (0.79 - 0.10 * k - 0.115 * k * k) * (1 - 0.16 * np.clip((z - 0.1) / 1.5, 0, 1) ** 1.6)
    height = lambda k: 0.88 + 0.50 * k
    front, back = lambda k: -0.92 + 0.72 * k ** 1.15, lambda k: 1.72 - 0.62 * k ** 2.2
    marks = [0.0, 0.045, 0.16, 0.30, 0.42, 0.535, 0.575, 0.68, 0.80, 0.87, 0.94, 1.0]
    glass = {(i, j) for i in range(1, 5) for j in range(1, 9) if j != 5}
    grid = np.array([[(half(k, front(k) + (back(k) - front(k)) * u), height(k), front(k) + (back(k) - front(k)) * u) for u in marks] for k in t])
    for mirror in (1, -1):
        g = grid * np.array([mirror, 1, 1])
        for i in range(len(t) - 1):
            for j in range(len(marks) - 1):
                if i == 0 or (i, j) not in glass:
                    name = "side"
                else:
                    name = "glass"
                q = g[i:i + 2, j:j + 2]
                m.grid(name, q, flip=mirror > 0, n=None)
    # Windscreen and rear window: bent outwards in the middle.
    x = np.array([-1, -0.93, -0.6, -0.2, 0.2, 0.6, 0.93, 1.0])
    for edge, sign in ((front, -1), (back, 1)):
        g = np.array([[(half(k, edge(k)) * u, height(k) + 0.02 * k * (1 - u * u), edge(k) + sign * 0.16 * (1 - u * u)) for u in x] for k in t])
        for i in range(len(t) - 1):
            for j in range(len(x) - 1):
                inside = 0 < j < len(x) - 2 and 0 < i < len(t) - 1
                m.grid("glass" if inside else "above", g[i:i + 2, j:j + 2], flip=sign < 0)
    # Roof
    z = np.linspace(0, 1, 9)
    g = np.array([[(half(1, 0) * u * (1 - 0.05 * np.clip(q, 0, 1)), 0, 0) for u in x] for q in z])
    for a, q in enumerate(z):
        for b, u in enumerate(x):
            f, r = front(1) - 0.16 * (1 - u * u), back(1) + 0.16 * (1 - u * u)
            zz = f + (r - f) * q
            g[a, b] = (half(1, zz) * u, height(1) + 0.02 * (1 - u * u) + 0.05 * math.sin(math.pi * min(1, q * 1.08 + 0.02)) * (1 - 0.5 * u * u), zz)
    m.grid("above", g, flip=True)
    return m


def merge_normals(m, angle=38):
    """One smooth surface out of many small pieces."""
    all_points = [np.concatenate(part[0]) for part in m.parts.values()]
    n = smooth(np.concatenate(all_points), angle)
    for part, p in zip(m.parts.values(), all_points):
        part[1][:] = [n[:len(p)]]
        n = n[len(p):]
    return m


def arch_trim():
    """Black flares around the wheels."""
    m = Mesh()
    a = np.linspace(-0.12, math.pi + 0.12, 22)
    for axle in (AXLE_FRONT, AXLE_REAR):
        for mirror in (1, -1):
            rows = []
            for r, x in ((ARCH - 0.012, 0.79), (ARCH - 0.004, 0.888), (ARCH + 0.028, 0.90), (ARCH + 0.06, 0.875), (ARCH + 0.066, 0.835)):
                rows.append([(x * mirror, max(0.26, HUB + r * math.sin(q)), axle + r * math.cos(q)) for q in a])
            m.grid("trim", rows, flip=mirror > 0)
            # The inside of the arch
            rows = [[(x * mirror, HUB + (ARCH + 0.004) * math.sin(q), axle + (ARCH + 0.004) * math.cos(q)) for q in a] for x in (0.86, 0.42)]
            m.grid("dark", rows, flip=mirror > 0)
    return m


def details():
    m = Mesh()
    box((1.5, 0.10, 3.5), (0, 0.27, 0.0), material="dark", mesh=m)                 # floor
    box((0.92, 0.42, 3.4), (0, 0.50, -0.05), material="dark", mesh=m)
    for mirror in (1, -1):
        box((0.07, 0.09, 1.72), (0.845 * mirror, 0.245, -0.04), material="trim", mesh=m)   # sills
        box((0.03, 0.26, 0.30), (0.74 * mirror, 0.215, -0.86), (8, 0, 0), material="trim", mesh=m)   # mud flaps
        box((0.03, 0.28, 0.32), (0.74 * mirror, 0.225, 1.77), (10, 0, 0), material="trim", mesh=m)
        # Mirrors
        box((0.05, 0.03, 0.05), (0.79 * mirror, 0.975, -0.50), material="trim", mesh=m)
        ball(0.085, 2, material="paint", smooth_angle=60, scale=(1.05, 0.78, 0.7), at=(0.885 * mirror, 1.03, -0.50), mesh=m)
        # Round head lamps in a black ring
        lathe([(0.0, 0.0), (0.135, 0.0), (0.145, 0.03), (0.135, 0.075), (0.112, 0.08), (0.108, 0.055)], 20, (0.545 * mirror, 0.60, -1.835), (-78, -20 * mirror, 0),
              "trim", mesh=m, caps=False)
        lathe([(0.108, 0.0), (0.09, 0.022), (0.05, 0.036), (0.0, 0.040)], 20, (0.565 * mirror, 0.612, -1.892), (-78, -20 * mirror, 0), "lamp", mesh=m, caps=False)
        # Rear lamps: two upright ovals, like the marks on a wing
        for k, name in ((0, "brake"), (1, "tail")):
            lathe([(0.075, 0.0), (0.07, 0.02), (0.04, 0.032), (0.0, 0.036)], 14, ((0.585 - 0.0 * k) * mirror, 0.78 - 0.155 * k, 1.862 + 0.006 * k), (84, 18 * mirror, 0), name, mesh=m, caps=False)
    # Lower front: bumper with an opening, skid plate
    box((1.16, 0.15, 0.20), (0, 0.385, -1.935), (0, 0, 0), "trim", taper=0.96, mesh=m)
    box((0.62, 0.10, 0.05), (0, 0.545, -2.005), (6, 0, 0), "dark", mesh=m)
    for k in range(5):
        box((0.025, 0.115, 0.06), (-0.24 + 0.12 * k, 0.545, -2.008), (6, 0, 0), "trim", mesh=m)
    box((1.1, 0.03, 0.55), (0, 0.27, -1.76), (-14, 0, 0), "metal", mesh=m)
    box((1.36, 0.17, 0.12), (0, 0.44, 1.865), material="trim", mesh=m)
    # Three extra lamps on the nose: a large one, like a third eye, and two small ones
    box((0.60, 0.035, 0.05), (0, 0.72, -1.88), material="trim", mesh=m)
    for x, r in ((-0.27, 0.8), (0.0, 1.25), (0.27, 0.8)):
        lathe([(0.0, 0.0), (0.07 * r, 0.0), (0.102 * r, 0.05), (0.106 * r, 0.10), (0.095 * r, 0.10)], 20, (x, 0.75 + 0.075 * r, -1.87), (-90, 0, 0), "trim", mesh=m, caps=False)
        lathe([(0.097 * r, 0.0), (0.075 * r, 0.018), (0.0, 0.03)], 20, (x, 0.75 + 0.075 * r, -1.955), (-90, 0, 0), "lamp", mesh=m, caps=False)
    # Air intake on the roof, vents on the hood, spoiler
    g = []
    for q in np.linspace(0, 1, 6):
        h = 0.105 * (1 - q) ** 0.7
        g.append([(x, 1.425 + h * (1 - (abs(x) / 0.27) ** 4) + 0.004, 0.05 + 0.55 * q) for x in np.linspace(-0.26, 0.26, 9)])
    m.grid("paint", g, flip=True)
    box((0.44, 0.07, 0.02), (0, 1.468, 0.065), material="dark", mesh=m)
    for mirror in (1, -1):
        for k in range(3):
            box((0.26, 0.012, 0.055), (0.30 * mirror, 0.913 + 0.004 * k, -1.30 + 0.12 * k), (3, 0, 0), "dark", mesh=m)
    # A short tail at the end of the roof
    g = [[(x * (1 + 0.10 * q), 1.385 - 0.012 * q + 0.055 * q * q - 0.02 * (x / 0.6) ** 2, 1.12 + 0.36 * q + 0.10 * (1 - (x / 0.55) ** 2)) for x in np.linspace(-0.55, 0.55, 11)] for q in np.linspace(0, 1, 5)]
    m.grid("paint", g, flip=True)
    m.grid("trim", np.array(g) - np.array([0, 0.022, 0]), flip=False)
    cylinder(0.045, 0.16, 14, (-0.42, 0.33, 1.86), (90, 0, 0), material="metal", mesh=m)
    cylinder(0.036, 0.005, 14, (-0.42, 0.33, 2.021), (90, 0, 0), material="dark", mesh=m)
    cylinder(0.006, 0.55, 5, (0.18, 1.40, 0.95), (28, 0, 0), top=0.002, material="dark", mesh=m)
    # Door handles and the edge of the windows
    for mirror in (1, -1):
        box((0.02, 0.028, 0.13), (0.842 * mirror, 0.80, 0.36), material="trim", mesh=m)
    return m


# --- The picture of the paint: the left side, the right side and the view from above ------------------

SIZE, METRE = 1024, 238.0
LEFT, RIGHT, ABOVE = 0, 298, 596                         # first rows


def paint_uv(m):
    groups = [k for k in ("paint", "side", "above") if k in m.parts]
    kind = np.concatenate([np.full(sum(len(p) for p in m.parts[k][0]), i) for i, k in enumerate(groups)])
    joined = [np.concatenate([np.concatenate(m.parts[k][i]) for k in groups]) for i in range(4)]
    for k in groups:
        del m.parts[k]
    m.parts["paint"] = tuple([v] for v in joined)
    p, n = joined[:2]
    t = np.repeat(n.reshape(-1, 3, 3).mean(1), 3, 0)
    column = (p[:, 2] + 2.1) * METRE
    column_right = SIZE - column
    row = (1.42 - p[:, 1]) * METRE * 0.98
    over = (0.88 - p[:, 0]) * METRE                       # seen from above, nose to the left
    is_side = (np.abs(t[:, 0]) > np.abs(t[:, 1]) * 0.9) & (np.abs(t[:, 0]) > np.abs(t[:, 2]) * 0.8)
    is_side = np.where(kind == 0, is_side, kind == groups.index("side"))
    right = t[:, 0] > 0
    u = np.where(is_side & right, column_right, column)
    v = np.where(is_side, np.where(right, RIGHT, LEFT) + np.clip(row, 2, 296), ABOVE + np.clip(over, 2, 424))
    m.parts["paint"][2][:] = [np.stack([u, v], 1) / SIZE]
    return m


def livery(name, number, base, second, accent, ink, drawing):
    s = 2
    im = Image.new("RGB", (SIZE * s, SIZE * s), base)
    d = ImageDraw.Draw(im)
    font = lambda size: ImageFont.truetype("../fonts/jupiteroid-bold.ttf", int(size * s))

    def side(row, turned):
        """Points in metres: z from the nose (-2) to the tail (1.9), y from the ground up."""
        def at(z, y):
            c = (z + 2.1) * METRE
            return ((SIZE - c if turned else c) * s, (row + (1.42 - y) * METRE * 0.98) * s)

        def shape(points, color):
            d.polygon([at(*q) for q in points], fill=color)
        d.rectangle([0, row * s, SIZE * s, (row + 298) * s - 1], fill=base)
        drawing(shape, second, accent, ink)
        # Gaps of the doors
        for line in ([(-0.58, 0.90), (-0.60, 0.50), (-0.52, 0.28)], [(0.52, 0.93), (0.56, 0.55), (0.46, 0.28)], [(-0.52, 0.285), (0.46, 0.285)], [(1.70, 0.92), (1.72, 0.45)]):
            d.line([at(*q) for q in line], fill=tuple(int(v * 0.35) for v in base), width=3 * s)
        # Number on the door
        c = at(-0.02, 0.655)
        r = 0.205 * METRE * s
        d.ellipse([c[0] - r, c[1] - r, c[0] + r, c[1] + r], fill=(248, 244, 234), outline=ink, width=3 * s)
        d.text(c, number, font=font(66), fill=(24, 24, 28), anchor="mm")
        c = at(0.97, 0.845)
        d.text(c, name, font=font(24), fill=ink, anchor="mm")
    side(LEFT, False)
    side(RIGHT, True)

    def above(z, x):
        return ((z + 2.1) * METRE * s, (ABOVE + (x + 0.88) * METRE) * s)
    d.rectangle([0, ABOVE * s, SIZE * s, SIZE * s], fill=base)
    # A long feather from the nose over the roof
    for sign in (1, -1):
        d.polygon([above(-2.1, 0.10 * sign), above(-2.1, 0.46 * sign), above(-0.8, 0.30 * sign), above(0.9, 0.42 * sign), above(2.1, 0.62 * sign), above(2.1, 0.20 * sign), above(0.2, 0.12 * sign)], fill=second)
        d.polygon([above(-2.1, 0.46 * sign), above(-2.1, 0.53 * sign), above(-0.8, 0.335 * sign), above(0.9, 0.455 * sign), above(2.1, 0.68 * sign), above(2.1, 0.62 * sign), above(0.9, 0.42 * sign), above(-0.8, 0.30 * sign)], fill=accent)
        d.line([above(-1.86, 0.70 * sign), above(-0.80, 0.70 * sign), above(-0.80, 0)], fill=tuple(int(v * 0.4) for v in base), width=3 * s)
    c = above(0.80, 0)
    r = 0.20 * METRE * s
    d.ellipse([c[0] - r, c[1] - r, c[0] + r, c[1] + r], fill=(248, 244, 234), outline=ink, width=3 * s)
    word = Image.new("L", (int(120 * s), int(120 * s)), 0)
    ImageDraw.Draw(word).text((60 * s, 60 * s), number, font=font(64), fill=255, anchor="mm")
    word = word.rotate(90)
    im.paste(Image.new("RGB", word.size, (24, 24, 28)), (int(c[0] - 60 * s), int(c[1] - 60 * s)), word)
    im = im.resize((SIZE, SIZE), Image.LANCZOS)
    im.save(f"../images/livery_{name.lower()}.jpg", quality=90, subsampling=0)


def wing(shape, second, accent, ink):
    """A wing over the back wheel."""
    shape([(1.95, 1.0), (1.95, 0.42), (1.2, 0.40), (0.35, 0.24), (-0.45, 0.24), (0.55, 0.62), (0.95, 1.0)], second)
    shape([(0.95, 1.0), (0.55, 0.62), (-0.45, 0.24), (-0.62, 0.24), (0.45, 0.66), (0.80, 1.0)], accent)
    shape([(-2.1, 0.62), (-1.2, 0.64), (-0.62, 0.55), (-1.2, 0.58), (-2.1, 0.54)], accent)


def belly(shape, second, accent, ink):
    """A light belly, a dark back."""
    shape([(-2.1, 0.55), (-1.4, 0.62), (-0.4, 0.50), (0.6, 0.46), (1.95, 0.70), (1.95, 0.0), (-2.1, 0.0)], second)
    shape([(-2.1, 0.60), (-1.4, 0.67), (-0.4, 0.55), (0.6, 0.51), (1.95, 0.76), (1.95, 0.70), (0.6, 0.46), (-0.4, 0.50), (-1.4, 0.62), (-2.1, 0.55)], accent)


def bars(shape, second, accent, ink):
    """Tail feathers."""
    for k in range(4):
        z = 0.62 + 0.34 * k
        shape([(z, 1.0), (z + 0.20, 1.0), (z - 0.16, 0.2), (z - 0.36, 0.2)], second if k % 2 == 0 else accent)
    shape([(-2.1, 0.50), (-0.62, 0.36), (-0.62, 0.24), (-2.1, 0.24)], second)


def beak(shape, second, accent, ink):
    """Everything comes from the nose."""
    shape([(-2.1, 0.85), (-1.2, 0.80), (-0.3, 0.42), (-0.9, 0.24), (-2.1, 0.24)], second)
    shape([(-1.2, 0.86), (-1.05, 0.86), (-0.12, 0.42), (-0.75, 0.24), (-0.9, 0.24), (-0.3, 0.42)], accent)
    shape([(1.95, 0.95), (1.0, 0.24), (1.25, 0.24), (1.95, 0.76)], accent)


def wheel():
    """The axle points along x; the side with x > 0 is outside."""
    m = Mesh()
    turn = (0, 0, -90)
    lathe([(0.215, -0.105), (0.26, -0.118), (0.31, -0.112), (0.334, -0.092), (0.338, 0.0), (0.334, 0.092), (0.31, 0.112), (0.26, 0.118), (0.215, 0.105)], 26,
          turn=turn, material="tyre", mesh=m, caps=False)
    for k in range(26):
        a = 2 * math.pi * k / 26
        for x, shift, lean in ((-0.075, 0.0, 14), (0.0, 0.5, 0), (0.075, 0.0, -14)):
            b = a + shift * 2 * math.pi / 26
            box((0.062, 0.022, 0.048), (x, 0.343 * math.cos(b), 0.343 * math.sin(b)), (math.degrees(b), 0, 0), "tyre", mesh=m)
    lathe([(0.217, -0.10), (0.205, -0.085), (0.198, 0.0), (0.206, 0.075), (0.222, 0.092), (0.215, 0.098), (0.200, 0.080)], 26, turn=turn, material="rim", mesh=m, caps=False)
    lathe([(0.196, -0.03), (0.0, -0.03)], 26, turn=turn, material="dark", mesh=m, caps=False)
    lathe([(0.15, -0.02), (0.15, 0.0), (0.05, 0.0)], 24, turn=turn, material="metal", mesh=m, caps=False)
    for k in range(5):
        spoke = Mesh()
        box((0.028, 0.155, 0.062), (0.062, 0.125, 0), (0, 0, 6), "rim", taper=0.72, mesh=spoke)
        m.merge(spoke, turn=(72 * k, 0, 0))
        a = 2 * math.pi * (k + 0.5) / 5
        cylinder(0.011, 0.02, 6, (0.066, 0.033 * math.cos(a), 0.033 * math.sin(a)), turn, material="metal", mesh=m)
    lathe([(0.058, 0.035), (0.055, 0.075), (0.03, 0.084), (0.0, 0.086)], 16, turn=turn, material="rim", mesh=m, caps=False)
    return m


if __name__ == "__main__":
    car = merge_normals(body())
    car.merge(merge_normals(cabin(), 30))
    car.merge(details())
    car.merge(arch_trim())
    paint_uv(car)
    order = ["paint", "trim", "dark", "glass", "metal", "lamp", "brake", "tail"]
    car.parts = {k: car.parts[k] for k in order}
    w = wheel()
    w.parts = {k: w.parts[k] for k in ("tyre", "rim", "metal", "dark")}
    print("car", car.triangles(), "wheel", w.triangles())
    write_glb("../models/car.glb", car)
    write_glb("../models/wheel.glb", w)
    # The car of the best run is one piece with standing wheels.
    ghost = Mesh().merge(car)
    for x in (0.80, -0.80):
        for z in (AXLE_FRONT, AXLE_REAR):
            ghost.merge(w, (x, HUB, z), (0, 0 if x > 0 else 180, 0))
    one = Mesh()
    for name, part in ghost.parts.items():
        if name in ("paint", "glass", "tyre", "rim", "trim", "lamp"):
            one.add("ghost", np.concatenate(part[0]), np.concatenate(part[1]))
    write_glb("../models/ghost.glb", one)
    livery("DOYEL", "27", (34, 36, 44), (240, 234, 220), (214, 150, 60), (240, 234, 220), belly)
    livery("TIYA", "38", (62, 132, 66), (236, 226, 150), (206, 62, 56), (24, 62, 34), wing)
    livery("MACHRANGA", "12", (22, 108, 128), (212, 112, 58), (244, 236, 220), (250, 246, 232), beak)
    livery("SHALIK", "44", (118, 72, 52), (238, 190, 74), (44, 34, 34), (252, 240, 214), bars)
