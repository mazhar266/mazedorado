"""Makes the scene of Shalukdia and the manifest. Run it after the models, pictures and sounds exist."""
from functools import lru_cache
import json
import math
import random
import struct

import numpy as np

from geometry import ROOT
import land
import surfaces
from land import at, height
from layout import BOATS, BUILDINGS, CARTS, FIELDS, LAMPS, LILY, LINES, PALMS, POND, ROADS, SANDBAGS, SHADE, STALLS, WATER, WRECKS, YARDS

FLOOR = .3                                                          # as in houses.py
rng = random.Random(197108)
f = rng.uniform
entities = []


def add(name, xyz=None, yaw=0, scale=1, tags=None, tilt=(0, 0), **components):
    obj = {"name": name, "components": components}
    if xyz is not None:
        transform = {"position": [round(float(a), 3) for a in xyz]}
        if yaw or any(tilt):
            transform["rotation"] = [round(tilt[0], 2), round(yaw, 2), round(tilt[1], 2)]
        if scale != 1:
            transform["scale"] = [round(float(a), 3) for a in (scale if isinstance(scale, (list, tuple)) else [scale] * 3)]
        components["Transform"] = transform
    if tags:
        obj["tags"] = tags
    entities.append(obj)
    return obj


@lru_cache(None)
def slots(model):
    raw = (ROOT / "models" / (model + ".glb")).read_bytes()
    meta = json.loads(raw[20:20 + struct.unpack_from("<I", raw, 12)[0]])
    return ["materials/" + m["name"] for m in meta["materials"]]


# Things so small or so deep in a room that nobody misses their shadow, but each would be drawn into every shadow map
SMALL = {"brass_pot", "basket_lid", "bowl", "hen", "hen_legs", "duck", "jars", "chopping"}


def prop(model, x, z, y=None, yaw=0, scale=1, name=None, tags=None, distance=110, shadow=True, tint=None, levels=None, lift=0., tilt=(0, 0), fade=0, **more):
    """A model on the ground (or at height y). levels: metres from which its _mid and its _far form are drawn."""
    renderer = {"model": "models/" + model, "materials": slots(model)}
    if distance:
        renderer["draw_distance"] = distance
    if not shadow or model in SMALL:
        renderer["cast_shadows"] = False
    if levels:
        renderer["lod_models"] = [f"models/{model}_mid", f"models/{model}_far"][:len(levels)]
        renderer["lod_distances"] = [*levels, 0, 0, 0][:3]
    if fade:
        renderer["fade_distance"] = fade
    if tint:
        renderer["color"] = [round(c) for c in tint]
    y = float(height(x, z)) if y is None else y
    return add(name or model, (x, y + lift, z), yaw, scale, tags, tilt, MeshRenderer=renderer, **more)


def seat(x, z, yaw, w, d, tilted=True):
    """How a thing with a foot of w by d metres stands on the land: its height and how it leans."""
    p = np.array([[(dx, dz, float(height(*turned(x, z, yaw, dx, dz)))) for dx in (-w / 2, 0, w / 2)] for dz in (-d / 2, 0, d / 2)]).reshape(-1, 3)
    if not tilted:
        return float(p[:, 2].min()) + .01, (0, 0)
    a, b, c = np.linalg.lstsq(np.stack([p[:, 0], p[:, 1], np.ones(9)], 1), p[:, 2], rcond=None)[0]
    return float(c) - .015, (-math.degrees(math.atan(b)), math.degrees(math.atan(a)))


def block(x, z, w, d, h, y=0., name="wall", yaw=0, layer=None):
    """A box for physics from height y on. Boxes on the layer "ground" carry people who are moved by scripts."""
    collider = {"size": [round(v, 3) for v in (w, h, d)]}
    if layer:
        collider["layer"] = layer
    add(name, (x, y + h / 2, z), yaw, Collider3D=collider)


def turned(x, z, yaw, dx, dz):
    a = math.radians(yaw)
    return x + dx * math.cos(a) + dz * math.sin(a), z - dx * math.sin(a) + dz * math.cos(a)


def water():
    """One level everywhere; the land decides where water is seen."""
    def surface(name, x, z, w, d, **fields):
        add(name, (x, WATER, z), Water=dict(size=[w, d], **fields))
    # Only the river has waves that are more than ripples: each wave form costs up to 50,000 triangles.
    surface("river", 0, 147, 560, 202, color=[92, 98, 78], clearness=.55, wave_height=.05, wave_length=5.5, wave_direction=70, ripples=.5, flow=[.35, 0], foam=.35, shore=.22, refraction=.5, roughness=.09)
    px, pz, pr, ps = POND
    surface("pond", px, pz, pr * 2 + 5, ps * 2 + 5, color=[66, 82, 56], clearness=.6, wave_height=0., ripples=.24, foam=.0, shore=.2, refraction=.5, roughness=.04)
    surface("canal", 4, -128, 38, 122, color=[84, 90, 66], clearness=.55, wave_height=0., ripples=.32, flow=[0, .12], foam=.1, shore=.2, refraction=.5, roughness=.05)
    lx, lz, lr, ls = LILY
    surface("lily pond", lx - 3, lz - 2, lr * 2 + 12, ls * 2 + 12, color=[70, 84, 56], clearness=.6, wave_height=0., ripples=.16, foam=0., shore=.2, refraction=.5, roughness=.04)
    for i, (kind, x0, x1, z0, z1, _) in enumerate(FIELDS):
        if kind == "rice":
            surface(f"field {i}", (x0 + x1) / 2, (z0 + z1) / 2, x1 - x0 + 2, z1 - z0 + 2, color=[104, 100, 74], clearness=.4, wave_height=.0, wave_length=1.2, ripples=.12, foam=0., shore=.06, refraction=.3, roughness=.04)
    for x, z, w, d in ((-3.4, 30, 3, 38), (3.4, 30, 3, 38)):         # ditches along the way to the landing
        surface("ditch", x, z, w, d, color=[92, 90, 66], clearness=.35, wave_height=0., ripples=.1, foam=0., shore=.08, refraction=.3, roughness=.05)


def ground():
    prop("land", 0, 0, 0, distance=0, shadow=False)
    add("plain", (0, 0, 0), Collider3D={"shape": "mesh", "model": "models/floor", "layer": "ground", "friction": .7})
    for x in (-128, 128):
        block(x, -56, 1, 242, 6, -1)
    for z in (-170, 62):
        block(0, z, 260, 1, 6, -1)
    water()


def tracks():
    """Ruts, hoof prints and bare feet in the mud: decals, not where water stands."""
    def decal(material, x, z, yaw, size, far, order=0):
        k = f(.8, 1.06)
        if math.hypot(x - .7, z - 10) < size[2] / 2 + 2.6:           # where people stand and talk many feet have trodden it smooth
            return
        add("track", (x, float(height(x, z)), z), yaw, Decal=dict(material="materials/" + material, size=size, order=order, draw_distance=far, color=[round(255 * min(1, k)), round(250 * min(1, k)), round(242 * min(1, k)), 255]))
    for kind, points, width in ROADS:
        if kind == "rail":
            continue
        for (ax, az), (bx, bz) in zip(points, points[1:]):
            length = math.hypot(bx - ax, bz - az)
            dx, dz = (bx - ax) / length, (bz - az) / length
            yaw = math.degrees(math.atan2(-dx, -dz))
            if kind == "cart":
                for i in range(round(length / 4.1)):
                    t = 2 + i * 4.1
                    if t < length - 1.2 and land.noise(ax + dx * t, az + dz * t, 26, 301) > .34:
                        side = .32 * math.sin(t * .11 + ax)
                        decal("track_cart", ax + dx * t - dz * side, az + dz * t + dx * side, yaw + math.degrees(.035 * math.cos(t * .11 + ax)), [2.4, .4, 4.8], 34)
            step_ = 3.3 if kind == "cart" else 3.1
            for i in range(round(length / step_)):
                t = 1.4 + i * step_ + f(-.4, .4)
                if rng.random() < .8:
                    side = f(-1.45, 1.45) if kind == "cart" else f(-.12, .12)
                    x, z = ax + dx * t - dz * side, az + dz * t + dx * side
                    if at("puddle", x, z) < .62 and at("houses", x, z) > .4:
                        decal("track_feet", x, z, yaw + rng.choice((0, 180)) + f(-7, 7), [.9, .3, 3.6], 20, 1)


def far_bank():
    """The other side of the river: low land with woods in the mist, which nobody reaches."""
    from geometry import Mesh, Node, write_glb
    from plants import scatter
    line = lambda x: 178 + 26 * (land.noise(x, 0, 70, 401, 2) - .5)
    x = np.arange(-330, 331, 6.)
    across = np.array([-7, -2, 0, 3, 9, 20, 44.])
    rise = np.array([-1.4, -.5, -.05, .5, 1.1, 1.5, 1.8])
    u, v = np.meshgrid(x, np.arange(len(across)))
    z = line(u) + across[v]
    y = WATER + rise[v] + .5 * (land.noise(u, z, 9, 402, 2) - .5) * (v > 1)
    m = Mesh()
    m.grid("far_bank", np.stack([u, y, z], -1), np.stack([u, z], -1), color=np.where((v < 4)[..., None], (150., 128, 104), (214., 220, 196)), flip=True)
    write_glb(ROOT / "models" / "bank.glb", [Node("bank", m)])
    prop("bank", 0, 0, 0, distance=0, shadow=False)
    places = {}
    for _ in range(420):
        a = f(-320, 320)
        if land.noise(a, 9, 34, 403, 2) < .4 and rng.random() < .8:       # gaps, so that the line of the wood is not a wall
            continue
        b, s = line(a) + 5 + 34 * rng.random() ** 1.5, f(.75, 1.3)
        model = rng.choice(["mango", "mango_b", "raintree", "coconut", "coconut", "coconut_b", "bamboo", "jackfruit", "betel", "banana"])
        places.setdefault(model, []).append((a, WATER + .7 + .02 * (b - line(a)), b, f(-180, 180), s, s))
    for model, rows in places.items():
        q = np.array(rows)
        turn = np.radians(q[:, 3]) / 2
        scatter("bank_" + model, model, (q[:, :3], np.stack([0 * turn, np.sin(turn), 0 * turn, np.cos(turn)], 1), q[:, [4, 5, 4]]), ("_far",))
        prop(f"bank_{model}_far", 0, 0, 0, distance=0, shadow=False, tint=(206, 214, 206))


def house(model, x, z, turn, w, d):
    variant = model
    if model in ("hut", "home") and (round(x * 7 + z * 3) % 5) < 2:
        variant += "_b"
    prop(variant, x, z, 0, turn, distance=0 if model in ("school", "mosque", "station") else 170)

    def part(dx, dz, bw, bd, bh, y=0., name="wall", layer=None):
        a, b = turned(x, z, turn, dx, dz)
        block(a, b, bw, bd, bh, y, name, turn, layer)
    if model == "mosque":
        part(0, 0, w + .8, d + .8, 3.6)
        return
    if model != "mosque":                                            # rain runs from the eaves; weather.lua says how much
        a, b = turned(x, z, turn, 0, d / 2 + 2.0)
        add("drops", (a, 2.25, b), turn, tags=["drops"], ParticleEmitter3D=dict(rate=0, max_particles=60, box=[w + 1, .06, .1], direction=[0, -1, 0], speed=.4, spread=2, gravity=9.8, lifetime=.62, lifetime_random=.1,
            size_start=.016, size_end=.02, color_start=[214, 226, 232, 170], color_end=[206, 220, 228, 120], fade_in=.02, stretch=.03, lit=True, softness=.02))
    part(0, .6, w + .4, d + 1.6, FLOOR + .3, -.3, layer="ground")
    part(0, d / 2 + 1.72, 1.4 if model in ("hut", "home") else 2.8, .56, .45, -.3, layer="ground")
    part(0, -d / 2, w, .2, 3, FLOOR)
    part(0, .3, w + .8, d + 1.8, .18, 3.05, "roof")
    if model in ("school", "clinic", "station", "market"):           # daylight from the yard, which door and windows let in
        a, b = turned(x, z, turn, .5, d / 2 - 1.1)
        add("daylight", (a, 1.95, b), PointLight={"color": [222, 230, 236], "range": 6, "intensity": 2.5}, tags=["daylight"])
    for s in (-1, 1):
        part(s * w / 2, 0, .2, d, 3, FLOOR)
        door = .98 if model not in ("hut", "home") else .55
        part(s * (w / 4 + door / 2), d / 2, w / 2 - door, .2, 3, FLOOR)
        if model in ("school", "clinic", "station", "market"):
            for t in (-1.6, .64):
                part(s * 2.4, t, 2, .56, .75, FLOOR)


def moored(x, z, yaw, big):
    """The body of a boat for swimmers and for the camera: the hull, its high ends, the bent roof."""
    if not big:
        return block(x, z, 5.4, 1.1, .85, WATER - .5, yaw=yaw, name="hull")
    block(x, z, 8.8, 1.95, 1., WATER - .55, yaw=yaw, name="hull")
    block(x, z, 3.9, 1.9, 1.3, WATER + .42, yaw=yaw, name="hull")
    for s in (-1, 1):
        block(*turned(x, z, yaw, s * 4.75, 0), 1.3, .5, .85, WATER + .2, yaw=yaw, name="hull")


def lamp(x, z, y=None, strong=1.):
    y = float(height(x, z)) + .79 if y is None else y
    prop("lantern", x, z, y, f(-180, 180), distance=60)
    add("light", (x, y + .2, z), PointLight={"color": [255, 164, 86], "range": 6, "intensity": round(4.5 * strong, 2)}, tags=["lamp"])


def village():
    for entry in BUILDINGS:
        house(*entry)
    for name, x, z, turn, w, d in BUILDINGS:                        # what stands around a homestead
        if name not in ("hut", "home"):
            continue
        place = lambda dx, dz: turned(x, z, turn, dx, dz)
        k = round(abs(x * 3 + z * 5)) % 6
        a, b = place(-w / 2 - 1.7, 1.2 + d / 2)
        prop("fence", a, b, yaw=turn + 90 + f(-6, 6), distance=75)
        a, b = place(w / 2 + .75, d / 2 - .2)
        y, lean = seat(a, b, 0, 1, 1)
        prop("jars" if k % 2 else "chopping", a, b, y, yaw=0, tilt=lean, distance=60)
        block(a, b, .8, .8, .6, -.1)
        if at("houses", *place(w / 2 + 3.4, -1.2)) > 1.9 and at("carts", *place(w / 2 + 3.4, -1.2)) > 1.5:
            a, b = place(w / 2 + 3.4, -1.2)
            model, bw, bd = (("shed", 4, 2.6), ("kitchen", 3, 2.2))[k % 2]
            prop(model, a, b, seat(a, b, turn - 90 * (k % 3 == 0), bw, bd, False)[0], yaw=turn - 90 * (k % 3 == 0), distance=110)
            block(a, b, bw * .92, bd * .9, 1.6, -.1, yaw=turn - 90 * (k % 3 == 0))
            if model == "kitchen":
                add("smoke", (a, float(height(a, b)) + 1.75, b), tags=["smoke"], ParticleEmitter3D=dict(rate=5, max_particles=90, box=[1.2, .2, .8], direction=[.1, 1, 0], speed=.45, speed_random=.4, spread=16,
                    lifetime=8.5, lifetime_random=.3, size_start=.35, size_end=2.6, size_random=.4, drag=.35, wind=[.8, .22, .25], color_start=[206, 206, 202, 46], color_end=[206, 208, 206, 0], fade_in=.12, spin=14, lit=True, softness=.8))
        if k in (0, 3, 4):
            a, b = place(-w / 2 - 3.6, -1.4)
            if at("houses", a, b) > 2.2 and at("rice", a, b) < .1 and at("carts", a, b) > 2.2 and at("feet", a, b) > 1:
                prop("haystack", a, b, yaw=f(-180, 180), scale=f(.8, 1.05), distance=130)
                block(a, b, 2.6, 2.6, 2.4, -.1)
        if k in (1, 5):
            a, b = place(-1.2, d / 2 + 4.6)
            if at("carts", a, b) > .8 and at("houses", a, b) > 2:
                prop("trellis", a, b, yaw=turn, distance=80)
                for s in (-1, 1):
                    for t in (-1, 1):
                        block(*turned(a, b, turn, s * 1.5, t), .12, .12, 1.9, -.1)
    for x, z in STALLS:
        a = f(-4, 4)
        y, _ = seat(x, z, a, 4, 1.4, False)
        prop(("stall", "stall_cloth", "stall_spice")[STALLS.index((x, z)) % 3], x, z, y, yaw=a, distance=100)
        block(x, z, 4, 1.26, .95, -.05)
    for x, z in LAMPS:
        y, lean = seat(x, z, 0, .9, .7)
        prop("crate", x, z, y, tilt=lean, distance=70)
        block(x, z, .89, .7, .79)
        lamp(x, z)
    for x, z, a in ((-99, -142.9, 6), (-86.9, -146.0, -20), (-80.6, -143.2, 12), (70, -142.9, -8), (-93.4, -146.2, 30)):
        prop("pumpkins", x, z, yaw=a, distance=60)
    prop("crate", -9, 6, yaw=8, distance=70)
    block(-9, 6, .89, .7, .79)
    for x, z, angle in SANDBAGS:
        prop("bags", x, z, yaw=angle, distance=85)
        block(x, z, .81 if angle else 2.26, 2.26 if angle else .81, 1.16, -.15, name="sandbags")
    for x, z in LINES:
        prop("line", x, z, yaw=13, distance=70)
    for x, z, a in CARTS:
        y, lean = seat(x, z, a, 1.7, 1.2)
        prop("cart", x, z, y, yaw=a, tilt=lean, distance=85)
        block(x, z, 2, 2.6, 1.23, yaw=a)
    for x, z in WRECKS:
        y, lean = seat(x, z, 0, 3.4, 2)
        prop("wreck", x, z, y, tilt=lean, distance=80)
        block(x, z, 4, 2.4, 1.36, -.1)
    prop("book", 0, 1.72, FLOOR + .745, yaw=-6, scale=1.2, name="register")
    block(0, 1.72, .98, .68, .72, FLOOR)
    prop("medicine", -87, -58, .785)
    prop("letter", -9, 6, .785, yaw=24, name="letter")
    prop("jetty", 0, 52, 0, distance=0)
    block(0, 52.05, 3.8, 8.1, .2, -.19, layer="ground")
    prop("boat", 0, 57, WATER - .04, name="ferry", distance=0, WaterDisturber={"radius": 3, "strength": .4})
    moored(0, 57, 0, True)
    prop("lantern", 0, 55, .01, name="signal")
    for i in range(-13, 14):
        prop("track", i * 12, -140, .0, distance=130)
    block(0, -140, 320, 2.7, .33, -.1, layer="ground")
    prop("truss", 0, -140, .0, distance=0)
    for s in (-1, 1):
        block(0, -140 + 2.6 * s, 15, .22, 2.9, -.1)
        block(0, -140 + 1.75 * s, 15, 1.4, .4, -.2, layer="ground")
        block(s * 8, -140, 1.6, 6.6, .3, -.25, layer="ground")
    for i, (x, z, a) in enumerate(BOATS):
        prop("boat" if i in (0, 2, 5, 7) else "dinghy", x, z, WATER - (.04 if i in (0, 2, 5, 7) else .02), yaw=a, distance=170, tags=["afloat"])
        moored(x, z, a, i in (0, 2, 5, 7))
    for x in (-24, 58, 118):
        prop("signal", x, -136.8, 0, yaw=0, distance=150)
        block(x, -136.8, .3, .3, 5, -.1)
    for x, z in ((-7, 44), (7.5, 41), (-3.5, 33), (5, 24), (-20, 47), (18, 46), (-8, 20), (30, -46), (-62, -70), (-9, 50)):
        add("firefly", (x, float(height(x, z)) + .9, z), tags=["firefly"], ParticleEmitter3D=dict(rate=0, max_particles=40, box=[9, 1.5, 7], direction=[0, 1, 0], speed=.22, speed_random=.6, spread=180, lifetime=4.2, lifetime_random=.5,
            size_start=.03, size_end=.03, color_start=[206, 255, 110, 255], color_end=[190, 240, 90, 0], fade_in=.45, intensity=7, blend="additive", drag=.4, wind=[.12, .05, .1], softness=.05))
    # Work by the water and in the yards
    prop("ghat", -76.5, -70.6, -.05, yaw=-46, distance=80)
    for x, z, a in ((-9.5, 44.5, 12), (-24, 46.2, -8), (19, 45.5, 20), (-58, -92, 70)):
        prop("nets", x, z, yaw=a, distance=80)
    for x, z, a in ((-7.6, 8.9, 0), (90, -3.2, 180), (-86, -60.2, 150), (-79.5, -146.8, 90)):
        prop("tubewell", x, z, yaw=a, distance=70)
        block(x, z, .6, .8, 1.1, -.1)
    for x, z, a, lean in ((-6.9, 3.25, 90, 0), (93.6, -154.9, 90, 0), (-94.6, -61.6, 90, 0), (-85.6, -147.8, 4, 0), (-73.6, -144.9, 78, 0), (-98.9, -145.0, 98, 0)):
        prop("bicycle", x, z, 0, yaw=a, distance=60)
    for x, z, a in ((1.9, 4.35, 90),):
        prop("drying", x, z, FLOOR, yaw=a, scale=.62, distance=50)


def rooms():
    """Things of the house, lamps in some rooms, and the egrets."""
    for i, (name, x, z, turn, w, d) in enumerate(BUILDINGS):
        def put(model, dx, dz, y=0.):
            a, b = turned(x, z, turn, dx, dz)
            if model == "lamp":
                lamp(a, b, FLOOR + y)
            else:
                prop(model, a, b, FLOOR + y, yaw=f(-180, 180), distance=24)
        if name in ("hut", "home"):
            u, v = w / 2 - .55, d / 2 - .55
            put("basket_wide", -u, -v)
            put(("stool", "basket_lid")[i % 2], u - .2, -v + .9)
            put("brass_pot", u, -v)
            put("bowl", u - .45, -v + .1)
            if i in (6, 10, 13, 17, 26):
                put("lamp", -u + .9, -v)
        elif name == "clinic":
            put("lamp", .8, -.35, .865)
            put("stool", 0, .5)
            put("brass_pot", -2.1, -2.4)
        elif name == "school":
            put("lamp", -5.3, -2.7)
            put("basket_lid", 5.6, -2.8)
        elif name in ("market", "station"):
            put("lamp", -w / 2 + .7, -d / 2 + .8)
            put("stool", 1.2, .3)
    for i in range(1, 7):                                           # a flock in the air, moved by scripts/life.lua
        for part in ("body", "left", "right"):
            prop("egret_" + part, 0, 30, -60, distance=0, shadow=False, name=f"egret_{part}{i}")
    for x, z, a in ((27, -20, 40), (29.5, -23, 110), (33, 30, -60), (48, -12, 10), (62, 24, 150), (-60.5, -73, -120), (-28, -92, 80), (103, -40, 30), (24, -44, 200), (-9.5, 48.6, 70), (57, -78, 0)):
        prop("egret", x, z, yaw=a, distance=60, scale=f(.92, 1.1))
    # Belongings of the people who wait: before the school, at the landing, in the station, before three houses
    for x, z, a, y in ((3.9, 3.95, 8, FLOOR), (-2.9, 4.1, -20, FLOOR), (-5.2, 7.4, 60, None), (-1.15, 50.5, 84, .12), (80.2, -152.6, 95, FLOOR), (87.6, -147.3, 172, FLOOR), (81.6, -147.2, 10, FLOOR), (-86.6, -148.4, 30, FLOOR)):
        prop("luggage", x, z, y, yaw=a, distance=60, scale=f(.92, 1.04), tint=[(255, 255, 255), (255, 214, 190), (214, 226, 255)][round(abs(x)) % 3])
    # The market was left in a hurry, only a dog stayed.
    for model, x, z, a, y in (("spilled", -87.2, -142.7, 35, None), ("umbrella_left", -93.2, -143.1, -140, None), ("stove", -87.8, -145.4, 200, None), ("dog", -92.5, -146.75, 78, FLOOR),
                              ("spilled", -73.4, -142.6, -60, None), ("dog", -30.3, 13.6, -40, None), ("dog", 82.4, -147.2, 100, FLOOR)):
        level, lean = (y, (0, 0)) if y is not None else seat(x, z, a, .9, .9)
        prop(model, x, z, level, yaw=a, tilt=lean, distance=55)
    add("smoke", (-87.8, float(height(-87.8, -145.4)) + .5, -145.4), tags=["smoke"], ParticleEmitter3D=dict(rate=6, max_particles=60, box=[.1, .05, .1], direction=[.1, 1, 0], speed=.5, speed_random=.4, spread=12,
        lifetime=5, lifetime_random=.3, size_start=.1, size_end=1.1, size_random=.4, drag=.3, wind=[.6, .2, .2], color_start=[212, 212, 208, 70], color_end=[206, 208, 206, 0], fade_in=.1, spin=14, lit=True, softness=.5))
    for x, z in ((-94.6, -143.8), (-82.6, -143.8), (-71.4, -143.8)):    # lamps that still burn on the tables of the stalls
        lamp(x, z, float(height(x, z)) + .86, .62)
    n = 0                                                           # hens in the yards, ducks on the pond, moved by scripts/life.lua
    brown, white, dark = (214, 138, 84), (255, 250, 240), (112, 92, 84)
    for x, z in ((-13.2, 3.9), (15.2, 12.9), (13.3, 4.6), (-54.8, 4.4), (72.4, 4.8), (-86.4, -146.2), (-97.5, -146.4), (-98.4, -90.8), (81.5, -146), (-32.6, 16.4)):
        for k in range(2 if z > -140 else 1):
            n += 1
            shade = (brown, white, dark, brown)[n % 4]
            prop("hen", x + k * 1.3, z + k * .7, float(height(x + k * 1.3, z + k * .7)) + .15, yaw=f(-180, 180), distance=42, name=f"hen{n}", tint=shade, tags=["hen"])
            prop("hen_legs", x + k * 1.3, z + k * .7, distance=42, name=f"hen_legs{n}")
    for i in range(6):
        prop("duck", POND[0] + 6 + i % 2 * .7, POND[1] + 5 - i * .8, WATER, distance=60, name=f"duck{i + 1}", tint=((255, 255, 255), (196, 170, 140), (255, 246, 230))[i % 3])


def tint(low=.86, warm=.06):
    """Every plant has a slightly different green."""
    k, w = f(low, 1), f(-warm, warm)
    return [min(255, 255 * k * (1 + w)), min(255, 255 * k), min(255, 255 * k * (1 - w * 1.4))]


def greens(low, warm, k):
    """Three fixed shades for the sets: fresh, dark, and yellowish."""
    light, w = ((1, -warm * .3), (low, -warm), ((1 + low) / 2, warm))[k % 3]
    return [min(255, 255 * light * (1 + w)), min(255, 255 * light), min(255, 255 * light * (1 - w * 1.4))]


TREES = {  # model: distances of the levels, size of the trunk for physics, scale from and to
    "mango": ((26, 62), .7, .82, 1.18), "mango_b": ((24, 58), .6, .8, 1.25), "jackfruit": ((24, 60), .5, .8, 1.2), "raintree": ((34, 80), .85, .85, 1.15),
    "sapling": ((15, 40), .2, .7, 1.35), "coconut": ((26, 66), .4, .8, 1.15), "coconut_b": ((24, 60), .4, .8, 1.2), "date": ((18, 48), .45, .75, 1.2),
    "betel": ((22, 60), .2, .8, 1.15), "banana": ((15, 42), .5, .75, 1.25), "bamboo": ((22, 60), 1.4, .8, 1.15)}


def way(x, z):
    """Metres to the nearest path, yard or building."""
    best = 1e9
    for _, points, width in ROADS:
        for (ax, az), (bx, bz) in zip(points, points[1:]):
            t = max(0, min(1, ((x - ax) * (bx - ax) + (z - az) * (bz - az)) / max((bx - ax) ** 2 + (bz - az) ** 2, 1e-6)))
            best = min(best, math.hypot(x - ax - t * (bx - ax), z - az - t * (bz - az)) - width / 2)
    for cx, cz, w, d in [*YARDS, *((b[1], b[2], b[4], b[5]) for b in BUILDINGS)]:
        best = min(best, math.hypot(max(abs(x - cx) - w / 2, 0), max(abs(z - cz) - d / 2, 0)))
    return best


def plant(model, x, z, solid=True, **more):
    levels, trunk, low, high = TREES[model]
    scale = more.pop("scale", f(low, high))
    prop(model, x, z, yaw=f(-180, 180), scale=[scale * f(.94, 1.06), scale, scale * f(.94, 1.06)], levels=levels, distance=220, lift=-.04, tilt=(f(-3.5, 3.5), f(-3.5, 3.5)), tint=tint(),
         shadow=way(x, z) < 12, **more)             # the shadow of the others falls where nobody walks
    if solid:
        block(x, z, trunk, trunk, 3, -.4)


def grow():
    """Trees around houses, along the banks and in groves; crops in the fields; grass everywhere that nobody walks."""
    rng.seed(1971)                                                  # the trees stay where they are when something else changes
    taken = []

    def free(x, z, r):
        return all((x - u) ** 2 + (z - v) ** 2 > (r + s) ** 2 for u, v, s in taken)

    def open_ground(x, z, house_, road, water=.12):
        return at("houses", x, z) > house_ and at("yards", x, z) > min(1.2, house_) and at("road", x, z) > road and at("feet", x, z) > road * .5 and height(x, z) > WATER + water \
            and at("rice", x, z) < .02 and at("jute", x, z) < .1
    for x, z in PALMS:
        plant(rng.choice(["coconut", "coconut_b"]), x, z)
        taken.append((x, z, 1.4))
    for model, x, z in SHADE:
        plant(model, x, z)
        taken.append((x, z, 2.2))
    for x, z, a in CARTS:
        taken.append((x, z, 2.2))
    for x, z, *_ in SANDBAGS + STALLS + WRECKS + LAMPS + LINES:
        taken.append((x, z, 2.4))
    # Homesteads stand in shade: fruit trees behind the house, bananas and betel palms beside it.
    for name, x, z, turn, w, d in BUILDINGS:
        if name in ("mosque", "station"):
            continue
        spots = [(-w / 2 - 3.5, -d / 2 - 2.6), (w / 2 + 2.5, -d / 2 - 4.2), (0, -d / 2 - 5), (-w / 2 - 5.5, 2.5), (w / 2 + 6.4, 1.5), (-w / 2 - 2, -d / 2 - 6.5), (w / 2 + 6, -d / 2 - 1)]
        for k, (dx, dz) in enumerate(spots):
            a, b = turned(x, z, turn, dx + f(-1, 1), dz + f(-1, 1))
            model = rng.choice([["mango", "jackfruit", "mango_b"], ["banana"], ["mango", "jackfruit", "bamboo"], ["betel", "date"], ["coconut", "sapling"], ["bamboo", "mango_b"], ["banana", "betel"]][k])
            if open_ground(a, b, 1.7 if model in ("banana", "betel") else 2.4, 1.6) and free(a, b, 1.1):
                plant(model, a, b)
                taken.append((a, b, 1.6 if model in ("banana", "betel", "sapling", "date") else 2.8))
                if model == "betel":
                    for _ in range(3):
                        u, v = a + f(-1.8, 1.8), b + f(-1.8, 1.8)
                        if open_ground(u, v, 1.2, 1) and free(u, v, -.6):
                            plant("betel", u, v)
    # Groves where the ground is covered by leaves, thinner elsewhere, thick beyond the fence of the map.
    tries = 0
    count = {"in": 0, "out": 0}
    while tries < 9000:
        tries += 1
        x, z = f(-158, 158), f(-198, 47)
        outside = abs(x) > 128 or z < -168
        if count["out" if outside else "in"] >= (150 if outside else 330):
            continue
        shade = float(at("crown", x, z))
        if not outside and rng.random() > .12 + .88 * shade:
            continue
        if not open_ground(x, z, 3.2, 2.0):
            continue
        wet = height(x, z) < WATER + .25 or at("shore", x, z) < 4
        model = rng.choice(["date", "coconut", "coconut_b", "bamboo"] if wet else ["mango", "mango_b", "jackfruit", "raintree", "bamboo", "sapling", "sapling", "coconut", "betel", "banana", "date"])
        if outside and model in ("sapling", "banana", "betel", "date"):
            model = rng.choice(["mango", "raintree", "bamboo", "jackfruit"])
        r = {"mango": 2.7, "raintree": 3.8, "jackfruit": 2.1, "mango_b": 2.4, "bamboo": 1.9}.get(model, 1.2)
        if free(x, z, r):
            plant(model, x, z)
            taken.append((x, z, r))
            count["out" if outside else "in"] += 1

    sets = {}

    def carpet(model, step_, chance, levels, distance, scale=(.85, 1.2), jitter=.45, lift=0., green=(.8, .1), area=(-127, 127, -168, 49), shades=1):
        n = 0
        for i in range(round((area[1] - area[0]) / step_)):
            for j in range(round((area[3] - area[2]) / step_)):
                x, z = area[0] + (i + .5 + f(-jitter, jitter)) * step_, area[2] + (j + .5 + f(-jitter, jitter)) * step_
                p = chance(x, z)
                if p > 0 and rng.random() < p:
                    s = f(*scale)
                    # Three greens. A plot of rice has one of them, single tufts any.
                    shade = (int(land.noise(x, z, 14, 221) * 3.6) % shades) if model == "rice" else rng.randrange(shades)
                    group = sets.setdefault((model, shade), dict(levels=levels, distance=distance, green=green, places=[]))
                    group["places"].append((x, float(height(x, z)) + lift, z, f(-180, 180), s, s * f(.8, 1.15)))
                    n += 1
        print(model, n)

    def plant_sets():
        """All tufts of one kind and green are one model with many places, and one entity."""
        from plants import scatter
        for old in (ROOT / "models").glob("set_*.glb"):
            old.unlink()
        for (model, shade), group in sorted(sets.items()):
            a = np.array(group["places"])
            turn = np.radians(a[:, 3]) / 2
            scatter(f"set_{model}{shade}", model, (a[:, :3], np.stack([0 * turn, np.sin(turn), 0 * turn, np.cos(turn)], 1), a[:, [4, 5, 4]]))
            prop(f"set_{model}{shade}", 0, 0, 0, levels=group["levels"], distance=group["distance"], fade=group["distance"] * .16, shadow=False, tint=greens(*group["green"], shade))
    # Everything is read once for a grid of points, which is much faster than asking for each place.
    names = ("grass", "leaves", "clay", "rice", "jute", "dyke", "road", "feet", "yards", "houses", "shore", "h", "crown", "carts", "river")

    def near_route(x, z):
        return min(abs(z - 10), abs(x), abs(x + 45), abs(z + 55), abs(x + 90), abs(x - 94), abs(z + 140))

    def info(x, z):
        return {k: float(at(k, x, z)) for k in names}

    def grass(x, z):
        k = info(x, z)
        if k["h"] < WATER + .06 or k["road"] < .15 or k["houses"] < .5 or k["yards"] < .1 or k["rice"] > .2:
            return 0
        edge = 1.0 if k["road"] < 2.4 or k["dyke"] > .4 else .0
        return min(1, k["grass"] * 1.1 + .5 * edge) * (1 - .6 * k["jute"])

    def turf(x, z):
        k = info(x, z)
        if k["h"] < WATER + .06 or k["houses"] < .3 or k["rice"] > .3 or near_route(x, z) > 32:
            return 0
        return min(1, max(0, k["grass"] - .2) * 2.2)                # where the ground is painted green, thinner at its edge

    def tall(x, z):
        k = info(x, z)
        if k["h"] < WATER - .06 or k["road"] < .9 or k["feet"] < .6 or k["houses"] < 1.2 or k["yards"] < 1 or k["rice"] > .1:
            return 0
        return .5 if k["shore"] < 2.2 else .16 * k["grass"] + .2 * (k["road"] < 2.2)

    def reeds(x, z):
        k = info(x, z)
        return (.75 if -.75 < k["h"] - WATER < .08 and k["shore"] < 1.6 and k["rice"] < .1 and not (abs(x) < 5.5 and z > 44) and not (abs(x) < 9 and abs(z + 140) < 5) else 0) * (.35 + .65 * (land.noise(x, z, 7, 201) > .45))

    def bushes(x, z):
        k = info(x, z)
        if k["h"] < WATER + .1 or k["road"] < 1.5 or k["feet"] < 1 or k["houses"] < 1.4 or k["yards"] < 1.4 or k["rice"] > .02 or k["jute"] > .1:
            return 0
        return .16 + .55 * k["crown"]
    carpet("grass", 1.3, grass, (9, 20), 60, (.6, 1.3), green=(.82, .08), shades=3)
    carpet("turf", .86, turf, (6, 13), 30, (.8, 1.35), green=(.84, .08), shades=3)
    carpet("tall", 3.1, tall, (11, 26), 60, (.7, 1.25), green=(.74, .14))
    carpet("reeds", 1.9, reeds, (13, 30), 75, (.75, 1.25), lift=-.12, green=(.8, .12))
    carpet("bush", 5.2, bushes, (18, 34), 80, (.7, 1.5), green=(.74, .1))
    carpet("scrub", 6.1, bushes, (18, 34), 75, (.7, 1.35), green=(.74, .1))
    carpet("taro", 3.4, lambda x, z: 0 if (k := info(x, z))["h"] < WATER - .05 or k["road"] < .7 or k["rice"] > .1 or k["clay"] > .3 or k["houses"] < .35 or k["feet"] < .4
           else (.4 if k["shore"] < 2.4 or 0.35 < k["houses"] < 1.3 else .16 * k["crown"]), (10, 24), 46, (.8, 1.5), green=(.8, .08))
    def under(x, z):
        k = info(x, z)
        if k["h"] < WATER + .08 or k["road"] < 1 or k["feet"] < .5 or k["houses"] < .5 or k["rice"] > .05 or k["clay"] > .2 or near_route(x, z) > 36:
            return 0
        return .1 + .5 * k["crown"] + .3 * (.5 < k["houses"] < 1.5)
    carpet("fern", 3.7, under, (7, 15), 34, (.8, 1.5), green=(.8, .08))
    carpet("weed", 3.5, under, (7, 15), 34, (.8, 1.5), green=(.8, .08))
    carpet("nettle", 4.1, under, (7, 15), 34, (.7, 1.3), green=(.8, .08))
    carpet("arum", 4.3, under, (7, 15), 34, (.8, 1.5), green=(.8, .08))
    carpet("rice", 2.0, lambda x, z: 1 if at("rice", x, z) > .55 else 0, (12, 28), 140, (1.0, 1.0), .02, lift=.04, green=(.84, .12), shades=3, area=(-128, 128, -136, 46))
    carpet("jute", 1.8, lambda x, z: .97 if at("jute", x, z) > .55 else 0, (13, 30), 95, (.85, 1.12), .25, green=(.82, .1), shades=2, area=(-90, -44, -134, 46))
    # On the water: drifts of hyacinth in the pond, the canal and along the river; lilies in the shallow end.
    for x0, x1, z0, z1, step_, limit in ((-85, -53, -101, -65, 1.35, .56), (-8, 20, -166, -60, 1.35, .6), (-60, 80, 50, 60, 1.5, .64)):
        for i in range(round((x1 - x0) / step_)):
            for j in range(round((z1 - z0) / step_)):
                x, z = x0 + (i + f(0, 1)) * step_, z0 + (j + f(0, 1)) * step_
                if height(x, z) < WATER - .1 and land.noise(x, z, 8, 211, 2) > limit and not (abs(x) < 7 and z > 48) and abs(z + 140) > 4:
                    s = f(.8, 1.25)
                    sets.setdefault(("hyacinth", 0), dict(levels=(10, 24), distance=75, green=(.9, .05), places=[]))["places"].append((x, WATER, z, f(-180, 180), s, s))
    lx, lz, lr, ls = LILY
    for _ in range(90):
        x, z = lx + f(-lr, lr), lz + f(-ls, ls)
        if height(x, z) < WATER - .12:
            s = f(.8, 1.3)
            sets.setdefault(("lilies", 0), dict(levels=(12, 28), distance=70, green=(.9, .05), places=[]))["places"].append((x, WATER + .004, z, f(-180, 180), s, s))
    plant_sets()


def actor(model, key, x, z, yaw=180):
    """A person with everything that belongs to it; `key` is the name in the game and decides who it is."""
    from people_scene import entities as people
    people(add, key, x, z, yaw)


def scene():
    surfaces.build()
    add("sky", Environment=dict(sky="gradient", sky_color=[104, 138, 170], horizon_color=[206, 212, 208], ground_color=[176, 188, 190], sky_intensity=1, clouds=.74, cloud_darkness=.5, cloud_color=[226, 226, 222], cloud_size=1500, cloud_speed=9, ambient_intensity=.95, exposure=.14, tone_mapping="aces",
                                fog_start=4, fog_density=.0085, fog_color=[176, 188, 190], fog_height=WATER, fog_fade_height=11, fog_light=1.3, fog_forward=.7, fog_noise=.35, fog_noise_size=14,
                                reflections=1, contact_shadows=.25, bounce_light=1, contrast=1.08, saturation=1.05, vignette=.18, grain=.08))
    add("weather", Weather=dict(rain=.5, wetness=.8, puddles=.8, wind_direction=250, wind_speed=3, wind_gusts=.55, gust_size=14))
    sun = add("sun", (0, 20, 0), DirectionalLight=dict(intensity=2.1, color=[255, 228, 190]))
    sun["components"]["Transform"]["rotation"] = [-40, -132, 0]
    flash = add("flash", (0, 20, 0), DirectionalLight=dict(intensity=0, color=[206, 220, 255], cast_shadows=False))
    flash["components"]["Transform"]["rotation"] = [-52, 40, 0]
    add("camera", (0, 2, 39), Camera3D=dict(fov=54, motion_blur=.5))
    ground()
    tracks()
    far_bank()
    village()
    rooms()
    grow()
    for x, z, w, d, dense in ((POND[0], POND[1], 34, 38, .05), (0, -138, 22, 60, .045), (LILY[0], LILY[1], 32, 24, .05), (0, 58, 190, 22, .03)):
        add("mist", (x, WATER + .9, z), FogVolume=dict(size=[w, 2.6, d], density=dense, color=[206, 214, 214], softness=3))
    add("player", (0, .05, 36), CharacterController3D=dict(height=1.78, radius=.278))
    actor("rafiq", "hero", 0, 36, 0)
    actor("hasan", "ally", -2, 14)
    actor("amina", "teacher", .7, 10)
    for i, model in enumerate(["farmer", "weaver", "medic", "porter", "weaver", "farmer"]):
        x, z = [(94, 10), (-90, -55), (84, -140)][i // 2]
        actor(model, "guest" + str(i + 1), x + 1.32 * (i % 2), z - 1)
    for i in range(3):
        actor("patrol", "guard" + str(i + 1), i, -178)
    add("rain", (0, 6, 36), ParticleEmitter3D=dict(rate=1800, max_particles=3000, box=[19, 2, 19], direction=[.16, -1, .026], speed=10, spread=3, lifetime=.72, size_start=.012, size_end=.011,
        color_start=[206, 222, 230, 92], color_end=[196, 214, 226, 40], stretch=.045, lit=True))
    add("stage", Script={"script": "scripts/stage"})


def manifest():
    assets, preload = [], ["models/people_motion", "models/people_motion_rifle", "models/people_motion_sari", "models/people_carbine"]
    fonts = {"NotoSans-Regular": "ui", "NotoSans-Bold": "bold", "NotoSerif-Bold": "serif", "NotoSansBengali-Regular": "bn", "NotoSansBengali-Bold": "heavy"}
    for kind in ("scene", "script", "model", "material", "image", "font", "sound"):
        for path in sorted((ROOT / (kind + "s")).glob("*")):
            if path.suffix == ".txt":
                continue
            key, options, typ = path.stem, {}, kind
            if kind == "font":
                key = fonts[key]
                if key in ("ui", "bold"):
                    options["fallbacks"] = ["fonts/" + ("bn" if key == "ui" else "heavy")]
            if kind == "image":
                if key in ("landing", "chart") or key.startswith("ui_"):
                    typ = "texture"
                    options["filter"] = "linear"
                elif path.suffix == ".hdr":
                    options["usage"] = "hdr"
                elif key.endswith("_normal"):
                    options["usage"] = "normal"
                elif key.endswith(("_packed", "_mask", "_data")):
                    options["usage"] = "data"
            if key == "crossing":
                options["stream"] = True
            entry = dict(id=kind + "s/" + key, type=typ, path=str(path.relative_to(ROOT)))
            if kind == "model" and (key.startswith(("set_", "bank_")) or key.split("_")[0] in ("mango", "jackfruit", "raintree", "sapling", "coconut", "date", "betel", "banana", "bamboo")):
                options["simplify"] = False                          # plants bring their own levels
            if options:
                entry["options"] = options
            if typ in ("font", "texture", "sound") and not options.get("stream"):
                preload.append(entry["id"])
            assets.append(entry)
    (ROOT / "assets.json").write_text(json.dumps(dict(version=1, assets=assets), indent=2) + "\n")
    return preload


if __name__ == "__main__":
    scene()
    path = ROOT / "scenes" / "shalukdia.json"
    path.touch()
    header = dict(version=2, dimension="3d", preload=manifest())
    path.write_text(json.dumps(header)[:-1] + ',\n"entities": [\n' + ",\n".join(json.dumps(obj, separators=(",", ":")) for obj in entities) + "\n]}\n")
    print(len(entities), "entities")
