"""Plants, houses, signs and people along the road. Everything has its fixed place: the same numbers give the same stage."""
import math

import numpy as np

import land
import road
from kit import Mesh, write_glb

MASK = dict(alpha_mode="mask", alpha_cutoff=0.4, double_sided=True)
MASK_BOTH = dict(alpha_mode="mask", alpha_cutoff=0.35)          # these models have a front on both sides
PRELOAD = {"models/egret", "images/smoke", "images/splash", "images/sky_day", "images/sky_dusk", "images/sky_mist", "models/track", "materials/track", "materials/lamp", "materials/brake", "materials/lamp_lit", "materials/brake_lit", "materials/paint_doyel", "materials/paint_tiya", "materials/paint_machranga", "materials/paint_shalik"}
# Material names in the order of the model file, metres of sight, shadow
KINDS = {
    "sal_a": (["bark_grey", "leaves_dark"], 330, True), "sal_b": (["bark_grey", "leaves"], 330, True), "sal_c": (["bark_grey", "leaves_dark"], 280, True),
    "rain_tree": (["bark_grey", "leaves"], 420, True), "palm_a": (["bark", "palm_leaf"], 380, True), "palm_b": (["bark", "palm_leaf"], 380, True),
    "betel": (["bark", "palm_leaf"], 330, True), "bamboo": (["bark", "leaves_light"], 300, True), "bush_a": (["leaves"], 130, True), "bush_b": (["leaves_dark"], 160, True),
    "tea": (["tea"], 260, True), "grass_a": (["blades"], 80, False), "grass_b": (["blades"], 95, False), "rice_plants": (["rice"], 120, False),
    "rock_a": (["rock"], 220, True), "rock_b": (["rock"], 220, True), "barrier": (["barrier", "wood"], 220, True), "arrows_right": (["chevron", "wood"], 260, True),
    "arrows_left": (["chevron", "wood"], 260, True), "gate_start": (["wood", "banner"], 0, True), "gate_finish": (["wood", "banner"], 0, True), "gate_check": (["wood", "banner"], 0, True),
    "flags": (["wood", "cloth"], 180, True), "flag": (["wood", "cloth"], 180, True), "bale": (["straw"], 200, True), "haystack": (["straw", "wood"], 300, True),
    "house_a": (["wall", "tin", "wood", "dark"], 0, True), "house_b": (["wall", "tin", "wood", "dark"], 0, True), "house_c": (["wall", "tin", "wood", "dark"], 0, True),
    "tea_stall": (["wood", "tin", "cloth", "metal"], 250, True), "fence": (["wood"], 170, True), "parapet": (["wall"], 300, True),
    **{f"person_{k}": (["cloth"], 150, True) for k in range(1, 7)},
}


def materials(material):
    material("leaves", (214, 222, 176), image="leaves", rough=0.8, **MASK)
    material("leaves_dark", (178, 200, 150), image="leaves", rough=0.8, **MASK)
    material("leaves_light", (236, 232, 160), image="leaves", rough=0.8, **MASK)
    material("palm_leaf", (232, 234, 188), image="palm_leaf", rough=0.6, **MASK_BOTH)
    material("blades", (255, 250, 226), image="blades", rough=0.85, **MASK_BOTH)
    material("rice", (240, 250, 220), image="rice", rough=0.8, **MASK_BOTH)
    material("bark", (226, 206, 186), image="bark", rough=0.95)
    material("bark_grey", image="bark_grey", rough=0.95)
    material("tea", (214, 226, 180), image="tea", rough=0.8)
    material("rock", (196, 186, 176), image="wall", rough=0.9)
    material("barrier", image="barrier", rough=0.6)
    material("chevron", image="chevron", rough=0.5)
    material("banner", image="banner", rough=0.85, double_sided=True)
    material("wood", rough=0.85)
    material("cloth", rough=0.9, double_sided=True)
    material("wall", image="wall", rough=0.95)
    material("tin", image="tin", rough=0.5, metal=0.25)
    material("straw", image="straw", rough=1.0)
    material("rice_water", (74, 88, 84), rough=0.05)


def dress(entity, model, material, save, circles, walls):
    materials(material)
    rng = np.random.default_rng(21)
    for name, (mats, far, shadow) in KINDS.items():
        save(f"prefabs/{name}.json", dict(version=2, name=name, components=dict(Transform={}, MeshRenderer=model(name, mats, shadow, far))))
    count = {}

    def frame(s):
        i = int(np.clip(round(s / road.STEP), 0, len(land.S) - 1))
        return land.X[i], land.Y[i], land.Z[i], land.YAW[i]

    def beside(s, d):
        """A place at the metre s, d metres to the right of the middle."""
        x, _, z, yaw = frame(s)
        return x + math.cos(yaw) * d, z - math.sin(yaw) * d

    def ground(x, z):
        return float(land.height(np.array([x]), np.array([z]))[0])

    def put(kind, x, z, yaw=0.0, scale=1.0, y=None, tilt=False, sink=0.0, stretch=1.0):
        turn = (0, yaw, 0)
        if tilt:                                               # lies on the slope
            e = 1.5
            gx, gz = (ground(x + e, z) - ground(x - e, z)) / (2 * e), (ground(x, z + e) - ground(x, z - e)) / (2 * e)
            c, q = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            along_x, along_z = gx * c - gz * q, gx * q + gz * c
            turn = (-math.degrees(math.atan(along_z)), yaw, math.degrees(math.atan(along_x)))
        y = ground(x, z) - sink if y is None else y
        entity(kind, x, y, z, turn, None if scale == 1.0 and stretch == 1.0 else (scale, scale * stretch, scale), prefab=kind)
        count[kind] = count.get(kind, 0) + 1

    taken = {}                                                 # squares of 4 metres with what stands there

    def free(x, z, r):
        cx, cz = int(x // 4), int(z // 4)
        for i in range(cx - 2, cx + 3):
            for j in range(cz - 2, cz + 3):
                for (ox, oz, o) in taken.get((i, j), ()):
                    if (ox - x) ** 2 + (oz - z) ** 2 < (r + o) ** 2:
                        return False
        return True

    def take(x, z, r):
        taken.setdefault((int(x // 4), int(z // 4)), []).append((x, z, r))

    def scatter(n, s0, s1, d0, d1, near, kinds, room, solid=0.0, sides=(1, -1), scale=(0.85, 1.2), sink=0.1, slope=0.9, tilt=False, tries=6, lean=1.0):
        done = 0
        for _ in range(n * tries):
            if done >= n:
                break
            s, side = rng.uniform(s0, s1), sides[rng.integers(len(sides))]
            d = d0 + (d1 - d0) * rng.random() ** lean
            x, z = beside(s, side * d)
            q, sq = land.nearest(np.array([x]), np.array([z]))
            if abs(q[0]) < near or land.stream_distance(np.array([x]), np.array([z]))[0] < 8 or not free(x, z, room):
                continue
            if abs(ground(x + 1, z) - ground(x - 1, z)) > 2 * slope or abs(ground(x, z + 1) - ground(x, z - 1)) > 2 * slope:
                continue
            kind = kinds[rng.integers(len(kinds))]
            f = rng.uniform(*scale)
            put(kind, x, z, rng.uniform(0, 360), round(f, 2), sink=sink, tilt=tilt, stretch=round(rng.uniform(0.9, 1.12), 2))
            take(x, z, room)
            if solid and abs(q[0]) < 45:
                circles.append((x, z, solid * f, 1))
            done += 1

    # --- Built things first, so that plants leave them room ---
    def gate(kind, s):
        x, y, z, yaw = frame(s)
        put(kind, x, z, math.degrees(yaw), y=y)
        for d in (-5.85, 5.85):
            px, pz = beside(s, d)
            circles.append((px, pz, 0.45, 1))
            take(px, pz, 1.5)
    # Lines of white and black squares on the road
    from make_land import road_surface
    m = Mesh()
    for s in (road.START + 2, road.FINISH):
        p, _ = road_surface(np.array([s - 0.7, s, s + 0.7]))
        p = p[:, 3:12] + np.array([0, 0.018, 0])
        across = np.linspace(0, 1.5, 9)
        m.grid("checker", p, [[(u, v) for u in across] for v in (0, 0.5, 1)], (236, 226, 214))
    write_glb("../models/lines.glb", m)
    entity("lines", MeshRenderer=model("lines", ["checker"], shadows=False, distance=150))
    gate("gate_start", road.START + 2)
    gate("gate_finish", road.FINISH)
    for s in (640, 1262, 1840):
        gate("gate_check", s)

    def barrier(s, d, kind="barrier", soft=1.0, turn=0.0):
        x, _, z, yaw = frame(s)
        px, pz = beside(s, d)
        out = 0 if d > 0 else 180
        # The front looks at the road.
        put(kind, px, pz, math.degrees(yaw) - 90 + out + turn, sink=0.05)
        a = yaw + math.radians(turn)
        dx, dz = -math.sin(a) * 1.4, -math.cos(a) * 1.4
        walls.append((px - dx, pz - dz, 0.12, px + dx, pz + dz, soft))
        take(px, pz, 1.8)

    # Bends: arrows at the outside, barriers where it is tight
    for c in road.calls(land.P):
        if c["kind"] not in ("left", "right"):
            continue
        side = 1 if c["kind"] == "left" else -1                 # the outside: to the right in a bend to the left
        s0 = c["s"]
        k = int(s0 / road.STEP)
        s1 = s0
        while k < len(land.S) - 1 and abs(land.P[k, 5]) > 1 / 260 and np.sign(land.P[k, 5]) == side:
            k += 1
            s1 = land.S[k]
        if c["grade"] <= 3:
            for t in np.linspace(0.30, 0.72, 4 if c["grade"] == 1 else 3):
                s = s0 + (s1 - s0) * t
                x, _, z, yaw = frame(s)
                px, pz = beside(s, side * 7.3)
                ex, ez = beside(s - 34, 0)                     # looks at the driver who comes
                face = math.degrees(math.atan2(ex - px, ez - pz))
                put("arrows_left" if side > 0 else "arrows_right", px, pz, face, sink=0.05)
                circles.append((px, pz, 0.7, 0.8))
                take(px, pz, 1.5)
        if c["grade"] == 1:
            for s in np.arange(s0 + (s1 - s0) * 0.25, s1 - 4, 3.6):
                barrier(s, side * 8.6)
        elif c["grade"] == 2:
            for s in np.arange(s0 + (s1 - s0) * 0.3, s0 + (s1 - s0) * 0.75, 3.0):
                px, pz = beside(s, side * 8.0)
                put("bale", px, pz, rng.uniform(-20, 20) + math.degrees(frame(s)[3]) + 90)
                circles.append((px, pz, 0.72, 0.55))
                take(px, pz, 1.3)
    # The wall of the small bridge under the jump in the rice fields, and tapes at the ford
    for d in (-5.1, 5.1):
        for s in (1767, 1774.5):
            x, y, z, yaw = frame(s + 0)
            px, pz = beside(s, d)
            dy = (frame(s + 3)[1] - frame(s - 3)[1]) / 6
            entity("parapet", px, y + 0.02, pz, (math.degrees(math.atan(dy)), math.degrees(yaw), 0), prefab="parapet")
            dx, dz = -math.sin(yaw) * 3.6, -math.cos(yaw) * 3.6
            walls.append((px - dx, pz - dz, 0.18, px + dx, pz + dz, 1))
            take(px, pz, 3)
    for s in (road.FORD[0] - 7, road.FORD[1] + 7):
        for d in (-5.6, 5.6):
            px, pz = beside(s, d)
            put("flag", px, pz, math.degrees(frame(s)[3]) + (180 if d < 0 else 0))
            take(px, pz, 1)

    # Village: houses look at the road
    for s, d, kind in ((2145, 19, "house_a"), (2172, 22, "house_c"), (2196, -17, "house_b"), (2224, -19, "house_a"), (2252, -20, "house_c"), (2282, 17, "house_b"),
                       (2312, 20, "house_a"), (2332, -17, "house_c"), (2362, -18, "house_b"), (2388, 16, "house_c"), (2406, -17, "house_a"), (2440, 17, "house_b"), (2462, -18, "house_a"), (20, 17, "house_c"), (4, -18, "house_b")):
        x, z = beside(s, d)
        q, _ = land.nearest(np.array([x]), np.array([z]))
        if abs(q[0]) < 11:
            continue
        yaw = math.degrees(frame(s)[3]) + (-90 if d > 0 else 90) + rng.uniform(-9, 9)
        put(kind, x, z, yaw, sink=0.15)
        take(x, z, 6.5)
        w, depth = {"house_a": (3.9, 3.3), "house_b": (3.2, 3.2), "house_c": (4.6, 3.3)}[kind]
        c, q = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        corner = [(x + a * c + b * q, z - a * q + b * c) for a, b in ((-w, -depth + 0.6), (w, -depth + 0.6), (w, depth + 0.4), (-w, depth + 0.4))]
        for k in range(4):
            (ax, az), (bx, bz) = corner[k], corner[(k + 1) % 4]
            walls.append((ax, az, 0.1, bx, bz, 1))
    for s, d in ((2424, 9.5), (30, -10)):
        x, z = beside(s, d)
        yaw = math.degrees(frame(s)[3]) + (-90 if d > 0 else 90)
        put("tea_stall", x, z, yaw)
        circles.append((x, z, 1.6, 1))
        take(x, z, 3)
    for s, d in ((2158, -11), (2180, 12), (2262, 13), (2300, -12), (2350, 12.5), (2376, -11.5), (1650, 14), (2030, 13)):
        x, z = beside(s, d)
        if abs(land.nearest(np.array([x]), np.array([z]))[0][0]) > 9.5 and free(x, z, 2.2):
            put("haystack", x, z, rng.uniform(0, 360), round(rng.uniform(0.8, 1.05), 2))
            circles.append((x, z, 1.75, 0.6))
            take(x, z, 2.6)
    for s0, s1, d in ((2286, 2318, 9.4), (2326, 2372, -9.4), (2380, 2416, 9.4), (2428, 2470, -9.4), (0, 36, 9.4), (0, 24, -9.4)):
        for s in np.arange(s0, s1, 4.05):
            x, z = beside(s, d)
            if free(x, z, 1.2):
                put("fence", x, z, math.degrees(frame(s)[3]) + 90)
                yaw = frame(s)[3]
                walls.append((x + math.sin(yaw) * 2, z + math.cos(yaw) * 2, 0.08, x - math.sin(yaw) * 2, z - math.cos(yaw) * 2, 0.5))
                take(x, z, 1.2)
    # Strings with flags at the start and at the finish
    for s, d in [(s, d) for s in (12, 20, 28) for d in (-7.2, 7.2)] + [(s, d) for s in (2392, 2400, 2408, 2430, 2438, 2446) for d in (-7.2, 7.2)]:
        x, z = beside(s, d)
        put("flags", x, z, math.degrees(frame(s)[3]) + 90)
        for e in (-4, 4):
            circles.append((*beside(s + e, d), 0.08, 0.7))
    # People. They stand in groups where something happens, never closer than 8 metres to the middle
    for s, d, n in ((24, 8.2, 5), (36, -8.6, 5), (240, 9, 4), (252, -9, 3), (722, -9, 3), (756, 9, 4), (1205, 10.6, 5), (1222, 10.8, 5), (1290, -10.4, 5), (1412, 9, 5), (1424, -9, 3),
                    (1574, 9, 3), (1790, 9, 4), (2090, -9, 4), (2170, 9.2, 3), (2245, -9.4, 4), (2396, 8.4, 5), (2404, -8.4, 5), (2424, -8.6, 6), (2436, 8.3, 5)):
        for k in range(n):
            x, z = beside(s + (k - n / 2) * 1.15 + rng.uniform(-0.3, 0.3), d + math.copysign(rng.uniform(0, 1.6), d))
            if abs(land.nearest(np.array([x]), np.array([z]))[0][0]) < 7.6 or not free(x, z, 0.35):
                continue
            put(f"person_{rng.integers(1, 7)}", x, z, math.degrees(frame(s)[3]) + (-90 if d > 0 else 90) + 180 * 0 + rng.uniform(-35, 35), round(rng.uniform(0.92, 1.06), 2))
            circles.append((x, z, 0.3, 0.25))
            take(x, z, 0.5)

    # --- The tea garden: blocks in straight rows, with ways between them ---
    turn = 24.0
    c, q = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    centre = beside(300, 0)
    for i in range(-46, 47):
        for j in range(-60, 61):
            a, b = i * 9.0 + 1.6 * (i // 3), j * 6.05 + 2.4 * (j // 5)
            x, z = centre[0] + a * c + b * q, centre[1] - a * q + b * c
            d, s = (v[0] for v in land.nearest(np.array([x]), np.array([z])))
            if not (44 < s < 575) or abs(d) < 14.2 or abs(d) > 88:
                continue
            if not free(x, z, 4.6) or land.fbm(np.array([x * 0.012]), np.array([z * 0.012 + 60]), 2)[0] < 0.30:
                continue
            put("tea", x, z, turn, tilt=True, sink=0.04)
            take(x, z, 4.6)
            if abs(d) < 34:
                for k in range(4):
                    r = -3.3 + 2.2 * k
                    ox, oz = x + r * c, z - r * q
                    walls.append((ox - q * 2.7, oz - c * 2.7, 0.5, ox + q * 2.7, oz + c * 2.7, 0.6))
    scatter(26, 60, 580, 16, 80, 12, ["rain_tree"], 3.4, 0.55, scale=(0.8, 1.15))      # shade for the tea
    scatter(70, 50, 700, 10, 60, 8.8, ["bush_a", "bush_b"], 1.6)

    # --- Forest ---
    scatter(26, 772, 1440, 9.5, 30, 8.6, ["bamboo"], 2.0, 0.85)
    scatter(560, 770, 1440, 8.8, 24, 8.4, ["sal_a", "sal_b", "sal_c"], 1.7, 0.34, scale=(0.8, 1.2), sink=0.2)
    scatter(900, 760, 1450, 22, 105, 14, ["sal_a", "sal_b", "sal_a", "sal_c"], 2.3, 0.34, scale=(0.85, 1.3), sink=0.2)
    scatter(380, 765, 1450, 8.0, 34, 7.6, ["bush_a", "bush_b"], 1.1)
    scatter(60, 700, 1450, 8.5, 26, 8.2, ["rock_a", "rock_b"], 1.3, 0.95, scale=(0.6, 1.4), sink=0.15)
    # --- Down to the ford and the hill after the forest ---
    scatter(90, 580, 765, 9, 90, 8.6, ["sal_a", "sal_c", "rain_tree", "bamboo"], 2.8, 0.45, sink=0.2)
    scatter(120, 580, 770, 8, 60, 7.8, ["bush_a", "bush_b"], 1.2)
    scatter(36, 600, 780, 8, 40, 7.8, ["rock_a", "rock_b"], 1.2, 0.95, scale=(0.5, 1.5), sink=0.15)
    scatter(120, 1440, 1600, 9.5, 100, 9, ["sal_a", "sal_c", "palm_a", "rain_tree"], 3.0, 0.45, sink=0.2)
    scatter(80, 1440, 1600, 8, 60, 7.8, ["bush_a", "bush_b"], 1.2)
    # --- Rice fields: palms along the road ---
    for s in np.arange(1612, 2050, 17.0):
        for side in (1, -1):
            if rng.random() < 0.72:
                x, z = beside(s + rng.uniform(-4, 4), side * rng.uniform(7.7, 8.4))
                if abs(land.nearest(np.array([x]), np.array([z]))[0][0]) > 7.5 and free(x, z, 1.0) and not 1755 < s < 1785:
                    f = round(rng.uniform(0.85, 1.15), 2)
                    put(["palm_a", "palm_b", "betel"][rng.integers(3)], x, z, rng.uniform(0, 360), f, sink=0.1)
                    circles.append((x, z, 0.24, 1))
                    take(x, z, 1.2)
    scatter(60, 1600, 2060, 112, 150, 108, ["rain_tree", "bamboo", "palm_a", "betel"], 3.0, 0, sink=0.2)
    fields(entity, model, put, beside, rng)
    # --- Village ---
    scatter(110, 2060, 2500, 10, 70, 9.2, ["betel", "palm_b", "palm_a", "betel", "bamboo", "rain_tree"], 2.0, 0.3, sink=0.15)
    scatter(110, 2060, 2500, 9, 60, 8.8, ["bush_a", "bush_b"], 1.4)
    scatter(60, 2000, 2512, 60, 120, 50, ["rain_tree", "sal_a", "palm_a"], 3.0, 0, sink=0.2)
    scatter(26, 0, 60, 14, 80, 12, ["rain_tree", "betel", "palm_a"], 2.5, 0.35, sink=0.15)
    # --- Grass at the edge of the road, everywhere but in water ---
    for d0, d1, stepping, s0, s1 in ((5.6, 7.4, 2.6, 0, 2512), (7.6, 9.4, 3.4, 0, 1600), (8.6, 12.0, 4.0, 0, 1600), (8.2, 12.0, 4.6, 2052, 2512), (12.5, 18, 5.5, 0, 1600)):
        for s in np.arange(s0 + 1, s1 - 1, stepping):
            for side in (1, -1):
                x, z = beside(s + rng.uniform(-1.4, 1.4), side * rng.uniform(d0, d1))
                d = abs(land.nearest(np.array([x]), np.array([z]))[0][0])
                if d < 5.5 or land.stream_distance(np.array([x]), np.array([z]))[0] < 9 or not free(x, z, 0.6):
                    continue
                if 772 < s < 1440 and rng.random() < 0.45:
                    continue
                put(["grass_a", "grass_a", "grass_b"][rng.integers(3)], x, z, rng.uniform(0, 360), round(rng.uniform(0.75, 1.1), 2), tilt=True)
    # The road ends after the finish
    for d in (-3.2, 0, 3.2):
        x, z = beside(2505, d)
        put("barrier", x, z, math.degrees(frame(2505)[3]))
        yaw = frame(2505)[3]
        walls.append((x - math.cos(yaw) * 1.6, z + math.sin(yaw) * 1.6, 0.2, x + math.cos(yaw) * 1.6, z - math.sin(yaw) * 1.6, 1))
    print(count)


def fields(entity, model, put, beside, rng):
    """Rice: squares of 24 x 18 metres between low walls of earth. Some are green, some are only water."""
    m, m_water = Mesh(), Mesh()
    A, B = 24.0, 18.0
    xs, zs = [], []
    for s in np.arange(road.RICE[0] - 10, road.RICE[1] + 10, 10):
        for d in (-120, 120):
            x, z = beside(s, d)
            xs.append(x), zs.append(z)
    x0, x1, z0, z1 = math.floor(min(xs) / A), math.ceil(max(xs) / A), math.floor(min(zs) / B), math.ceil(max(zs) / B)

    def inside(x, z):
        x, z = np.atleast_1d(x), np.atleast_1d(z)
        side, s = land.nearest(x, z)
        return (land.rice(x, z, side, s) > 0.97) & (np.abs(side) > 9.2), np.abs(side)

    def wall(p, q):
        """An earth wall along a line, only where the fields are."""
        n = int(math.hypot(q[0] - p[0], q[1] - p[1]) / 3)
        t = np.linspace(0, 1, n + 1)
        x, z = p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t
        ok, _ = inside(x, z)
        dx, dz = (q[0] - p[0]) / (n * 3), (q[1] - p[1]) / (n * 3)
        for k in range(n):
            if ok[k] and ok[k + 1]:
                rows = [[(x[i] - dz * w, land.WET_FIELDS + h, z[i] + dx * w) for w, h in ((-0.75, -0.1), (-0.32, 0.36), (0.32, 0.36), (0.75, -0.1))] for i in (k, k + 1)]
                uv = [[(i * 0.4, w * 0.1) for w in range(4)] for i in (k, k + 1)]
                m.grid("land", rows, uv, np.array([214, 214, 150]) * rng.uniform(0.75, 0.95), flip=dx * 0 + 1 > 2)
    for i in range(x0, x1 + 1):
        wall((i * A, z0 * B), (i * A, z1 * B))
    for j in range(z0, z1 + 1):
        wall((x0 * A, j * B), (x1 * A, j * B))
    for i in range(x0, x1):
        for j in range(z0, z1):
            kind = rng.random()
            for a in range(4):
                for b in range(3):
                    x, z = i * A + 3.0 + 6 * a, j * B + 3.0 + 6 * b
                    ok, d = inside(np.array([x - 2.6, x + 2.6, x - 2.6, x + 2.6]), np.array([z - 2.6, z - 2.6, z + 2.6, z + 2.6]))
                    if ok.all() and kind < 0.66 and d.min() < 112:
                        put("rice_plants", x, z, 90 * int(rng.integers(4)), round(float(0.9 + 0.12 * kind), 2), y=land.RICE_WATER - 0.09)
            corner, d = inside(np.array([i * A, i * A + A, i * A, i * A + A, i * A + A / 2]), np.array([j * B, j * B, j * B + B, j * B + B, j * B + B / 2]))
            if corner.any():
                y = land.RICE_WATER
                g = [[(i * A + A * u, y, j * B + B * v) for u in (0, 0.5, 1)] for v in (0, 0.5, 1)]
                m_water.grid("rice_water", g, None, n=np.broadcast_to([0, 1.0, 0], (3, 3, 3)), flip=True)
    write_glb("../models/field_walls.glb", m)
    write_glb("../models/field_water.glb", m_water)
    entity("field_walls", MeshRenderer=model("field_walls", ["land"], shadows=False))
    entity("field_water", MeshRenderer=model("field_water", ["rice_water"], shadows=False))
