"""Writes the manifest, the prefabs, the materials and the scene. Run make_models.py and make_land.py before.

Afterwards the scene can also be changed in the editor; running this again replaces it.
"""
import json
import math
import os
import struct

import numpy as np

from make_land import BROOK, CIRCLES, STRIPS, ground, places, way_distance

GAME = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


class Compact(json.JSONEncoder):
    """Indented, but short lists and objects stay in one line."""

    def encode(self, o, level=0):
        flat = json.dumps(o, ensure_ascii=False)
        if len(flat) + level * 2 <= 118 or not isinstance(o, (dict, list)) or not o:
            return flat
        pad, end = "  " * (level + 1), "  " * level
        if isinstance(o, dict):
            items = [json.dumps(k) + ": " + self.encode(v, level + 1) for k, v in o.items()]
            return "{\n" + ",\n".join(pad + i for i in items) + "\n" + end + "}"
        return "[\n" + ",\n".join(pad + self.encode(v, level + 1) for v in o) + "\n" + end + "]"


def write(path, data):
    with open(os.path.join(GAME, path), "w", encoding="utf-8") as f:
        f.write(Compact().encode(data) + "\n")


def materials_of(model):
    with open(os.path.join(GAME, "models", model + ".glb"), "rb") as f:
        head = f.read(20)
        text = f.read(struct.unpack("<I", head[12:16])[0])
    return [m["name"] for m in json.loads(text)["materials"]]


def replace(model, **new):
    """The list for MeshRenderer.materials that replaces some materials of a model."""
    return ["materials/" + new[m] if m in new else "" for m in materials_of(model)]


# --- Materials --------------------------------------------------------------------

def make_materials():
    def material(name, **fields):
        write("materials/%s.json" % name, {"version": 1, **fields})
    material("window_lit", base_color=[90, 60, 30, 255], roughness=0.6, emissive=[255, 178, 84], emissive_strength=3.2)
    material("lamp_warm", base_color=[90, 60, 30, 255], roughness=0.6, emissive=[255, 178, 84], emissive_strength=5)
    material("lamp_alert", base_color=[90, 20, 20, 255], roughness=0.6, emissive=[255, 70, 50], emissive_strength=6)
    material("water", base_color=[52, 112, 142, 255], roughness=0.7)
    material("iron", base_color=[84, 96, 120, 255], metallic=0.6, roughness=0.5)
    material("fire_out", base_color=[58, 44, 50, 255], roughness=1, emissive=[120, 30, 12], emissive_strength=0.4)
    material("furnace_lit", base_color=[90, 40, 20, 255], roughness=1, emissive=[255, 120, 36], emissive_strength=7)


# --- Prefabs ----------------------------------------------------------------------

def mesh(model, **more):
    return {"model": "models/" + model, **more}


def box(size, offset=(0, 0, 0), **more):
    return {"size": list(size), "offset": list(offset), **more}


def tube(d, h, **more):
    return {"shape": "cylinder", "size": [d, h, d], "offset": [0, h / 2, 0], **more}


def smoke(rate, size, **more):
    return {"rate": rate, "max_particles": 120, "spread": 14, "speed": 1.4, "speed_random": 0.4, "lifetime": 3.2, "lifetime_random": 0.4, "gravity": -0.25,
            "drag": 0.7, "wind": [0.7, 0, 0.35], "size_start": size * 0.45, "size_end": size * 2.2, "size_random": 0.3, "color_start": [188, 190, 206, 120],
            "color_end": [200, 204, 222, 0], "fade_in": 0.2, "lit": True, "intensity": 1.2, "softness": 0.4, **more}


def rising_sparks(rate, **more):
    return {"rate": rate, "max_particles": 80, "spread": 22, "speed": 2.6, "speed_random": 0.6, "lifetime": 1.8, "lifetime_random": 0.5, "gravity": -0.4, "drag": 0.8,
            "wind": [0.6, 0.6, 0.3], "size_start": 0.06, "size_end": 0.02, "size_random": 0.5, "stretch": 0.03, "color_start": [255, 206, 120, 255],
            "color_end": [255, 80, 20, 40], "blend": "additive", "intensity": 5, "softness": 0, **more}


def script(name, **properties):
    return {"script": "scripts/" + name, **({"properties": properties} if properties else {})}


def make_prefabs():
    def prefab(name, components, children=(), tags=()):
        data = {"version": 2 if children or any("3D" in c or c in NEW for c in components) else 1, "name": name.split("/")[-1]}
        if tags:
            data["tags"] = list(tags)
        data["components"] = {"Transform": {}, **components}
        if children:
            data["children"] = [{"id": i, "name": i, **({"parent": p} if p else {}), "components": {"Transform": {}, **c}} for i, p, c in children]
        write("prefabs/%s.json" % name, data)

    NEW = ("MeshRenderer", "PointLight", "Animator", "SpatialSound", "NodeAttachment", "ParticleEmitter3D", "Environment", "DirectionalLight")

    prefab("fenn", {"CharacterController3D": {"radius": 0.36, "height": 1.2, "max_slope": 48, "step_height": 0.28, "push_force": 260, "layer": "hero"},
                    "Script": script("hero")},
           [("body", None, {"MeshRenderer": mesh("fenn"), "Animator": {"animation": "idle", "blend_with": ["walk", "run"]}, "Script": script("hero_body")}),
            ("glow", "body", {"Transform": {"position": [0, 0.62, -0.75]}, "PointLight": {"color": [255, 150, 70], "intensity": 3.2, "range": 7}}),
            ("hold", "body", {"Transform": {"position": [0, 0.62, -0.62]}})], ["hero"])

    solid = {"friction": 0.8, "layer": "prop"}
    body = {"mass": 45, "lock_rotation_x": True, "lock_rotation_y": True, "lock_rotation_z": True, "linear_damping": 0.4}
    prefab("firewood", {"MeshRenderer": mesh("firewood"), "RigidBody3D": body, "Collider3D": box((0.56, 0.5, 0.9), (0, 0.25, 0), **solid), "Script": script("carry", kind="wood")}, tags=["carry"])
    prefab("crate", {"MeshRenderer": mesh("crate"), "RigidBody3D": body, "Collider3D": box((0.96, 0.94, 0.96), (0, 0.47, 0), **solid), "Script": script("carry", kind="crate")}, tags=["carry"])
    prefab("coal", {"MeshRenderer": mesh("coal_basket"), "RigidBody3D": body, "Collider3D": tube(0.7, 0.6, **solid), "Script": script("carry", kind="coal")}, tags=["carry"])

    fire = {"Transform": {"scale": [0.01, 0.01, 0.01]}, "MeshRenderer": mesh("flame", visible=False, cast_shadows=False)}
    prefab("brazier", {"MeshRenderer": mesh("brazier"), "Collider3D": tube(1.5, 1.25), "Script": script("brazier")},
           [("wood", None, {"Transform": {"position": [0, 0.86, 0], "scale": [0.8, 0.8, 0.8]}, "MeshRenderer": mesh("firewood", visible=False)}),
            ("flame_1", None, {**fire, "Transform": {"position": [0, 0.95, 0], "scale": [0.01, 0.01, 0.01]}}),
            ("flame_2", None, {**fire, "Transform": {"position": [0.22, 0.95, 0.14], "scale": [0.01, 0.01, 0.01]}}),
            ("flame_3", None, {**fire, "Transform": {"position": [-0.2, 0.95, 0.16], "scale": [0.01, 0.01, 0.01]}}),
            ("light", None, {"Transform": {"position": [0, 2.0, 0]}, "PointLight": {"color": [255, 156, 74], "intensity": 0, "range": 17}}),
            ("blaze", None, {"Transform": {"position": [0, 1.15, 0]}, "ParticleEmitter3D": {
                "active": False, "rate": 46, "max_particles": 60, "box": [0.62, 0.1, 0.62], "spread": 10, "speed": 1.5, "speed_random": 0.4, "lifetime": 0.85, "lifetime_random": 0.4,
                "gravity": -1.2, "size_start": 0.8, "size_end": 0.15, "size_random": 0.4, "color_start": [255, 130, 40, 110], "color_end": [255, 80, 16, 0], "fade_in": 0.35,
                "blend": "additive", "intensity": 1.6, "softness": 0.25}}),
            ("smoke", None, {"Transform": {"position": [0, 2.3, 0]}, "ParticleEmitter3D": smoke(5, 0.7, active=False)}),
            ("sparks", None, {"Transform": {"position": [0, 1.4, 0]}, "ParticleEmitter3D": rising_sparks(9, active=False, box=[0.6, 0.1, 0.6])}),
            ("sound", None, {"Transform": {"position": [0, 1, 0]}, "AudioSource": {"sound": "sounds/fire", "volume": 0, "loop": True}, "SpatialSound": {"min_distance": 2.5, "max_distance": 26}})],
           ["warm", "use", "brazier"])

    prefab("lantern", {"MeshRenderer": mesh("lantern"), "Collider3D": tube(0.6, 0.95, layer="thin"), "Script": script("lantern")},
           [("light", None, {"Transform": {"position": [0, 1.15, 0]}, "PointLight": {"color": [255, 178, 92], "intensity": 0, "range": 6}})], ["warm", "lantern"])
    prefab("lamp_post", {"MeshRenderer": mesh("lamp_post"), "Collider3D": tube(0.24, 2.6, layer="thin")},
           [("light", None, {"Transform": {"position": [-0.48, 1.9, 0]}, "PointLight": {"color": [255, 182, 98], "intensity": 0, "range": 9}})], ["lamp"])
    prefab("ember", {"MeshRenderer": mesh("ember", cast_shadows=False), "PointLight": {"color": [255, 130, 50], "intensity": 1.2, "range": 3}, "Script": script("ember")})
    prefab("ice_block", {"MeshRenderer": mesh("ice_block"), "Collider3D": {"shape": "cylinder", "size": [1.9, 1.75, 1.9], "offset": [0, 0.87, 0]}, "Script": script("ice")}, tags=["warm"])
    prefab("shoveler", {"CharacterController3D": {"radius": 0.56, "height": 1.15, "step_height": 0.2, "push_force": 0, "layer": "machine"}, "Script": script("shoveler")},
           [("body", None, {"MeshRenderer": mesh("shoveler"), "Animator": {"animation": "drive"}}),
            ("lamp", "body", {"Transform": {"position": [0, 0.8, -0.7]}, "PointLight": {"color": [150, 200, 255], "intensity": 1.6, "range": 4.5}}),
            ("sound", None, {"AudioSource": {"sound": "sounds/machine", "volume": 0.5, "loop": True}, "SpatialSound": {"min_distance": 1.5, "max_distance": 16}})], ["warm", "shoveler"])
    prefab("wheel", {"MeshRenderer": mesh("wheel_stand"), "Collider3D": box((0.9, 1.6, 0.6), (0, 0.8, 0.25)), "Script": script("wheel")},
           [("wheel", None, {"Transform": {"position": [0, 1.05, -0.02]}, "MeshRenderer": mesh("wheel")})], ["use"])
    prefab("plate", {"MeshRenderer": mesh("plate_ring"), "Script": script("plate")}, [("plate", None, {"MeshRenderer": mesh("plate")})], ["plate"])
    prefab("mirror", {"MeshRenderer": mesh("mirror_foot"), "Collider3D": tube(1.0, 1.9), "Script": script("mirror")},
           [("head", None, {"Transform": {"position": [0, 1.3, 0]}, "MeshRenderer": mesh("mirror")})], ["use", "mirror"])
    prefab("sign", {"MeshRenderer": mesh("sign"), "Collider3D": box((1.1, 1.5, 0.25), (0, 0.75, 0), layer="thin"), "Script": script("sign")}, tags=["use", "sign"])
    prefab("floe", {"MeshRenderer": mesh("floe"), "RigidBody3D": {"type": "kinematic"}, "Collider3D": {"shape": "cylinder", "size": [2.7, 0.4, 2.7], "offset": [0, -0.2, 0], "friction": 0.9}, "Script": script("floe")}, tags=["moving"])
    prefab("step_stone", {"MeshRenderer": mesh("step_stone"), "Collider3D": {"shape": "cylinder", "size": [1.96, 3, 1.96], "offset": [0, -1.5, 0]}})
    prefab("shard", {"MeshRenderer": mesh("shard", cast_shadows=False)})


# --- The scene --------------------------------------------------------------------

entities = []


def add(name=None, prefab=None, at=None, turn=0, scale=None, tags=None, **components):
    e = {}
    if name:
        e["name"] = name
    if prefab:
        e["prefab"] = "prefabs/" + prefab
    if tags:
        e["tags"] = tags
    c = {}
    if at is not None:
        t = {"position": [round(float(v), 3) + 0.0 for v in at]}
        if turn:
            t["rotation"] = [0, turn, 0] if not isinstance(turn, (list, tuple)) else list(turn)
        if scale:
            t["scale"] = [scale] * 3 if not isinstance(scale, (list, tuple)) else list(scale)
        c["Transform"] = t
    c.update({k: v for k, v in components.items()})
    if c:
        e["components"] = c
    entities.append(e)
    return e


def setting(**properties):
    return {"Script": {"properties": properties}}


def building(model, at, turn, size, stage):
    add(model, at=at, turn=turn, tags=["window", "stage_%d" % stage], MeshRenderer=mesh(model),
        Collider3D=box((size[0], size[1], size[2]), (0, size[1] / 2, 0)))
    # Smoke from the chimney; make_models.py puts it at these places. It begins when the windows light up.
    width, depth, top = {"house_a": (5.0, 5.4, 5.1), "house_b": (4.2, 4.6, 6.4), "house_c": (6.4, 4.6, 4.7)}[model]
    x, z, a = width * 0.27, depth * 0.2, math.radians(turn)
    add("chimney", at=(at[0] + x * math.cos(a) + z * math.sin(a), at[1] + top + 1.1, at[2] - x * math.sin(a) + z * math.cos(a)), tags=["stage_%d" % stage],
        ParticleEmitter3D=smoke(5, 0.6, active=False, max_particles=40, lifetime=4.5))


def fence(ax, az, bx, bz, y):
    n = max(1, round(math.hypot(bx - ax, bz - az) / 2.5))
    turn = round(math.degrees(math.atan2(-(bz - az), bx - ax)), 1)
    for i in range(n):
        t = (i + 0.5) / n
        x, z = ax + (bx - ax) * t, az + (bz - az) * t
        add("fence", at=(x, y, z), turn=turn, MeshRenderer=mesh("fence"), Collider3D=box((2.6, 1.6, 0.2), (0, 0.8, 0), layer="thin"))


def make_scene():
    add("world", Script=script("world"))
    add("environment", Environment={"sky": "gradient", "sky_color": [86, 122, 186], "horizon_color": [238, 196, 170], "ground_color": [120, 126, 150],
                                    "fog_color": [206, 190, 200], "fog_density": 0.006, "fog_start": 14, "ambient_intensity": 1.0, "exposure": 0.45})
    add("sun", at=(0, 40, 0), turn=(-30, 236, 0), DirectionalLight={"color": [255, 206, 158], "intensity": 3.4})
    add("camera", at=(0, 12, 26), Camera3D={"fov": 58, "near": 0.12}, Script=script("camera"))
    add("fenn", "fenn", (0, 0.02, 6.5))
    add("hud", Script=script("hud"))
    add("menu", Script=script("menu"))
    add("land", at=(0, 0, 0), MeshRenderer=mesh("land"), Collider3D={"shape": "mesh", "model": "models/land", "friction": 0.8})
    add("far_land", at=(0, 0, 0), MeshRenderer=mesh("far_land", cast_shadows=False))
    add("water", at=(0, BROOK, -34), scale=(130, 1, 22), MeshRenderer={"shape": "plane", "materials": ["materials/water"], "cast_shadows": False})
    add("ripples", at=(0, BROOK + 0.02, -34), MeshRenderer=mesh("ripples", cast_shadows=False), Script=script("brook"))
    add("stars", at=(0, 0, 0), MeshRenderer=mesh("stars", visible=False, cast_shadows=False))
    add("aurora", at=(-10, 62, -40), MeshRenderer=mesh("aurora", visible=False, cast_shadows=False))

    # 1: the yard of the stove house. Fire, wood and breath.
    building("house_c", (0, 0, 11.6), 0, (6.4, 4.6, 4.6), 1)
    building("house_a", (10.2, 0, 3.5), 82, (5.0, 4.6, 5.4), 1)
    building("house_b", (-10.4, 0, 5.2), -96, (4.2, 5.6, 4.6), 1)
    add("brazier_1", "brazier", (0, 0, -4), **setting(stage=1))
    add("wood_pile", at=(-8.6, 0, -3.2), turn=18, MeshRenderer=mesh("wood_pile"), Collider3D=box((2.0, 1.4, 2.4), (0, 0.7, 0)))
    add("firewood_1", "firewood", (-6.0, 0.02, -2.4), 30)
    add("gate", at=(0, 0, -13.6), MeshRenderer=mesh("gate_frame"))
    for x in (-2.55, 2.55):
        add("gate_post", at=(x, 0, -13.6), Collider3D=box((1.0, 4.2, 1.0), (0, 2.1, 0)))
    for x, turn in ((-4.4, 0), (4.4, 0)):
        add("gate_wall", at=(x, 0, -13.6), turn=turn, scale=(1.5, 1.7, 1.2), MeshRenderer=mesh("rock_b"), Collider3D={"shape": "convex", "model": "models/rock_b"})
    add("gate_bars", at=(0, 0, -13.6), MeshRenderer=mesh("gate_bars"), RigidBody3D={"type": "kinematic"}, Collider3D=box((4.2, 3.6, 0.3), (0, 1.8, 0)),
        Script=script("door", stage=1, y=-3.75, speed=1.6))
    add("sign_1", "sign", (4.2, 0, 0.6), 215, **setting(text="Fires need two things: wood, and a warm breath.\nCarry the wood to the bowl, then breathe on it."))
    add("lantern_1", "lantern", (-7.4, 0, 9.3))
    for x, z, turn in ((3.4, -10.6, 200), (-3.4, -10.6, -20), (5.6, 9.4, 90)):
        add("lamp_post", "lamp_post", (x, 0, z), turn, tags=["lamp", "stage_1"])

    # 2: the brook. Jumps, a wheel and a bridge.
    add("firewood_2", "firewood", (9.6, 0.02, -24.2), 80)
    add("sign_2", "sign", (2.4, 0, -20.4), 205, **setting(text="Bridge up? The wheel is on the other side.\nThe stones are dry, the brook is not."))
    for x, z in ((-5.2, -29.4), (-7.2, -32.5), (-2.6, -38.7)):
        add("step_stone", "step_stone", (x, -0.15, z), int(x * 40) % 360)
        add("foam", at=(x, BROOK + 0.03, z), turn=int(x * 90) % 360, tags=["foam"], MeshRenderer=mesh("foam_ring", cast_shadows=False))
    add("floe_1", "floe", (-5.0, -0.25, -35.6), 0, (1.2, 1, 1.12), **setting(dx=2.3, seconds=7))
    add("ember_1", "ember", (-7.2, 0.75, -32.5))
    add("water_sound", at=(0, BROOK, -34), AudioSource={"sound": "sounds/water", "loop": True, "volume": 0.8}, SpatialSound={"min_distance": 4, "max_distance": 34})
    add("bridge_posts", at=(5.0, 0, -41.0), MeshRenderer=mesh("bridge_posts"))
    for x in (3.4, 6.6):
        add("bridge_post", at=(x, 0, -41.0), Collider3D=box((0.45, 3.5, 0.45), (0, 1.75, 0)))
    add("bridge", at=(5.0, 0.04, -41.0), turn=(80, 180, 0), scale=(1, 1, 1.08), MeshRenderer=mesh("bridge"), RigidBody3D={"type": "kinematic"},
        Collider3D=box((2.5, 0.2, 13.5), (0, -0.1, -6.75), friction=0.8), Script=script("bridge", wheel="wheel_1"), tags=["wood"])
    add("wheel_1", "wheel", (8.8, 0, -43.2), 200, **setting(text="Turn the wheel"))
    add("brazier_2", "brazier", (0.5, 0, -49.5), **setting(stage=2))
    building("house_c", (-6.4, 0, -52.4), 230, (6.4, 4.6, 4.6), 2)
    add("lantern_2", "lantern", (-6.6, 0, -45.2))
    for x, z, turn in ((10.9, -45.6, 180), (-2.6, -44.4, 0)):
        add("lamp_post", "lamp_post", (x, 0, z), turn, tags=["lamp", "stage_2"])
    # Ice on the ramp; the second fire melts it.
    for i, (dx, dz) in enumerate(((-1.5, 1.6), (0, 0.2), (1.5, -1.4))):
        add("ramp_ice", "ice_block", (7.4 + dx, float(ground(7.4, -55.0)) - 0.1, -55.0 + dz * 1.15), i * 70, 1.25, **setting(stage=2))

    # 3: the saw mill. Plates, crates and the first shovelers.
    y = 3
    add("saw_mill", at=(22, y, -77.6), turn=180, MeshRenderer=mesh("saw_mill"), tags=["window", "stage_3"])
    for at, size in (((22, y, -80.6), (7.2, 3.5, 0.3)), ((18.5, y, -77.6), (0.3, 3.5, 6.2)), ((25.5, y, -77.6), (0.3, 3.5, 6.2)),
                     ((19.75, y, -74.6), (2.6, 3.5, 0.3)), ((24.25, y, -74.6), (2.6, 3.5, 0.3)), ((22, y + 3.3, -77.6), (8.0, 0.3, 7.0))):
        add("mill_wall", at=at, Collider3D=box(size, (0, size[1] / 2, 0)))
    add("shed_door", at=(22, y, -74.45), MeshRenderer=mesh("shed_door"), RigidBody3D={"type": "kinematic"}, Collider3D=box((2.16, 2.9, 0.2), (0, 1.45, 0)),
        Script=script("door", plates=True, stage=3, x=-2.3, speed=1.4))
    add("saw", at=(24.0, y, -78.6), turn=90, MeshRenderer=mesh("saw"), Collider3D=box((2.6, 0.9, 1.0), (0, 0.45, 0)))
    add("firewood_3", "firewood", (21.2, y + 0.02, -78.4), 15)
    add("plate_1", "plate", (17.4, y, -70.4))
    add("plate_2", "plate", (27.4, y, -71.6))
    add("crate_1", "crate", (14.6, y + 0.02, -66.4), 12)
    add("crate_2", "crate", (41.7, y + 0.02, -58.8), 40)
    for dx, dz in ((-1.15, -1.35), (0.95, 1.15)):
        add("cave_ice", "ice_block", (37.0 + dx, y - 0.1, -60.8 + dz), 40, 1.2)
    add("sign_3", "sign", (17.2, y, -59.8), 230, **setting(text="The shovelers are not bad. They are only cold.\nThree warm breaths, and they purr."))
    add("sign_4", "sign", (20.0, y, -72.6), 180, **setting(text="Both plates down, and the mill door opens."))
    add("brazier_3", "brazier", (29.5, y, -64.0), **setting(stage=3))
    add("shoveler_1", "shoveler", (21, y + 0.02, -64), 90, **setting(points=[[20, -63.5], [26, -60.5], [27, -67], [21, -68]]))
    add("shoveler_2", "shoveler", (33, y + 0.02, -70), 180, **setting(points=[[33.5, -72], [36, -66], [31, -68.5]]))
    building("house_a", (14.0, y, -74.8), 146, (5.0, 4.6, 5.4), 3)
    add("lantern_3", "lantern", (38.4, y, -69.6))
    add("lantern_4", "lantern", (40.3, y, -56.0))
    for x, z, turn in ((24.0, -57.0, 0), (30.4, -76.6, 180), (12.6, -63.5, 200)):
        add("lamp_post", "lamp_post", (x, y, z), turn, tags=["lamp", "stage_3"])

    # The lift, and the ledge with the wind.
    add("lift_tower", at=(35, y, -76.4), MeshRenderer=mesh("lift_tower"))
    for x in (33.15, 36.85):
        add("lift_leg", at=(x, y, -76.4), Collider3D=box((0.25, 14.5, 2.2), (0, 7.25, 0)))
    add("lift", at=(35, y + 0.14, -76.4), MeshRenderer=mesh("lift"), RigidBody3D={"type": "kinematic"}, Collider3D=box((3.0, 0.24, 3.0), (0, -0.12, 0), friction=0.9),
        Script=script("lift", stage=3, height=9.9, speed=2.6), tags=["moving", "wood"])
    add("rope_1", at=(34.0, y + 1, -76.4), MeshRenderer=mesh("rope"))
    add("rope_2", at=(36.0, y + 1, -76.4), MeshRenderer=mesh("rope"))
    dock = {"MeshRenderer": mesh("dock"), "Collider3D": box((3.2, 0.2, 3.0), (0, -0.1, -1.5), friction=0.8)}
    add("dock", at=(35, 13.03, -78.0), tags=["wood"], **dock)
    # Planks mark the edges of the gaps.
    for (ax, az), (bx, bz), length in (((28.5, -86), (21.6, -88.6), 2.95), ((10, -91), (3.2, -92.2), 2.75)):
        n = math.hypot(bx - ax, bz - az)
        dx, dz = (bx - ax) / n, (bz - az) / n
        mx, mz = (ax + bx) / 2, (az + bz) / 2
        turn = math.degrees(math.atan2(-dx, -dz))
        # A dock runs along its -z, away from the gap.
        add("dock", at=(mx - dx * length / 2, 13.05, mz - dz * length / 2), turn=round(turn + 180, 2), tags=["wood"], **dock)
        add("dock", at=(mx + dx * length / 2, 13.05, mz + dz * length / 2), turn=round(turn, 2), tags=["wood"], **dock)
    add("sign_5", "sign", (37.0, 13, -83.2), 130, **setting(text="Wind from the mountain! Stand behind a rock\nwhen it howls, and go when it is quiet."))
    for x, z, s in ((31.6, -86.4, 1.0), (17.6, -91.5, 1.15), (12.2, -92.5, 1.05)):
        add("wind_rock", at=(x, 12.9, z), turn=int(x * 31) % 360, scale=s, MeshRenderer=mesh("rock_b"), Collider3D={"shape": "convex", "model": "models/rock_b"}, tags=["shelter"])
    add("wind", at=(16, 13, -89), Script=script("wind", x0=5, x1=33.5, z0=-93.5, z1=-81, y0=11, y1=19))
    add("ember_2", "ember", (14.8, 13.8, -89.6))
    add("ledge_ice", "ice_block", (0.4, 12.9, -93.0), 20, 1.2)
    add("ledge_ice", "ice_block", (0.0, 12.9, -91.2), 80, 0.9)
    add("lantern_5", "lantern", (-4.7, 14.0, -92.0))

    # 4: the terrace of mirrors.
    y = 15
    fence(-19.5, -96.6, -19.0, -94.1, y)
    fence(-16.8, -94.8, -9.4, -93.0, y)
    add("brazier_4", "brazier", (-3.0, y, -100.0), **setting(stage=4))
    add("firewood_4", "firewood", (-22.0, y + 0.02, -95.8), 50)
    add("nook_ice", "ice_block", (-18.4, y - 0.1, -98.3), 0, 1.25)
    add("nook_ice", "ice_block", (-19.7, y - 0.1, -96.6), 90, 1.0)
    add("sign_6", "sign", (-6.2, y, -96.8), 160, **setting(text="The big ice laughs at a small breath.\nLead the light of the fire to it, mirror by mirror."))
    add("mirror_1", "mirror", (-17.0, y, -100.0), **setting(turns=5))
    add("mirror_2", "mirror", (-17.0, y, -108.0), **setting(turns=2))
    add("mirror_3", "mirror", (-10.0, y, -108.0), **setting(turns=6))
    add("ice_wall", at=(-10, y, -113.4), MeshRenderer=mesh("ice_wall"), Collider3D=box((8.6, 5, 1.6), (0, 2.5, 0)), Script=script("ice_wall"))
    add("beam", at=(-3.0, y + 1.3, -100.0), Script=script("beam"))
    add("shoveler_3", "shoveler", (-12, y + 0.02, -104), 0, **setting(points=[[-12, -104], [-6, -106], [-5, -103], [-11, -101.5]]))
    add("ember_3", "ember", (-1.6, y + 0.7, -106.0))
    add("lantern_6", "lantern", (-18.8, y, -105.8))
    for x, z, turn in ((-6.6, -111.4, 0), (-13.4, -111.4, 180)):
        add("lamp_post", "lamp_post", (x, y, z), turn, tags=["lamp", "stage_4"])

    # 5: the square of the clock tower.
    y = 19
    add("clock_tower", at=(-10, y - 0.2, -149.5), turn=180, MeshRenderer=mesh("clock_tower"), Collider3D=tube(8.6, 16), tags=["window", "stage_5"])
    add("furnace", at=(-10, y, -141.0), turn=180, MeshRenderer=mesh("furnace"), Collider3D=tube(4.6, 4), Script=script("furnace"), tags=["warm", "use", "furnace"])
    add("furnace_front", at=(-10, y, -138.9), Collider3D=box((2.1, 2.2, 0.7), (0, 1.1, 0)))
    add("furnace_smoke", at=(-10, y + 7.2, -141.0), ParticleEmitter3D=smoke(16, 2.0, active=False, max_particles=200, speed=3.4, lifetime=4.5))
    add("furnace_sparks", at=(-10, y + 7.2, -141.0), ParticleEmitter3D=rising_sparks(22, active=False, speed=5, size_start=0.12, box=[0.6, 0.1, 0.6], max_particles=120))
    add("furnace_light", at=(-10, y + 1.8, -137.2), PointLight={"color": [255, 140, 60], "intensity": 0, "range": 26})
    building("house_b", (-22.2, y, -141.4), 236, (4.2, 5.6, 4.6), 5)
    building("house_a", (1.6, y, -128.6), 60, (5.0, 4.6, 5.4), 5)
    building("house_c", (-22.6, y, -128.4), 290, (6.4, 4.6, 4.6), 5)
    add("coal_1", "coal", (7.6, y + 0.02, -143.4), 0)
    add("alcove_ice", "ice_block", (4.4, y - 0.1, -140.6), 10, 1.2)
    add("alcove_ice", "ice_block", (3.4, y - 0.1, -142.8), 100, 1.2)
    add("coal_2", "coal", (-2.0, y + 1.84, -147.0), 0)
    add("scaffold", at=(-2.0, y + 1.82, -145.4), MeshRenderer=mesh("dock"), Collider3D=box((3.2, 0.2, 3.0), (0, -0.1, -1.5), friction=0.8), tags=["wood"])
    add("crate_3", "crate", (-5.8, y + 0.02, -128.0), 25)
    add("coal_3", "coal", (-23.6, y + 0.02, -135.2), 0)
    add("shoveler_4", "shoveler", (-21, y + 0.02, -134), 0, **setting(points=[[-21, -133.5], [-17, -131], [-16.5, -136.5], [-20.5, -137]]))
    add("shoveler_5", "shoveler", (-3, y + 0.02, -134), 0, **setting(points=[[-2, -137], [-5, -131.5], [0.5, -133.5]]))
    add("shoveler_6", "shoveler", (-12, y + 0.02, -129), 0, **setting(points=[[-13, -127.5], [-9.5, -131.5], [-14, -133]]))
    add("sign_7", "sign", (-7.0, y, -122.8), 160, **setting(text="The great furnace is hungry: three baskets of coal.\nThen one brave breath, and the whole village wakes up."))
    add("ember_4", "ember", (-10, y + 0.7, -125.4))
    add("ember_5", "ember", (0.6, y + 0.7, -145.2))
    add("lantern_7", "lantern", (-17.4, y, -121.6))
    add("lantern_8", "lantern", (-17.6, y, -146.4))
    for x, z, turn in ((-14.6, -124.6, 180), (-5.4, -124.6, 0), (-15.0, -143.0, 180), (-1.0, -140.0, 0)):
        add("lamp_post", "lamp_post", (x, y, z), turn, tags=["lamp", "stage_5"])

    nature()
    village()
    write("scenes/mountain.json", {"version": 2, "dimension": "3d",
                                   "preload": ["prefabs/shard", "models/beam", "models/bird", "models/bell",
                                               "materials/window_lit", "materials/lamp_warm", "materials/lamp_alert", "materials/furnace_lit", "materials/fire_out"] + SOUNDS + IMAGES + ["fonts/title", "fonts/text"],
                                   "entities": entities})


def nature():
    rng = np.random.default_rng(77)
    taken = [e["components"]["Transform"]["position"] for e in entities if "Transform" in e.get("components", {}) and e.get("name") != "chimney"]
    taken += [(-6.5, 0, -121), (-3, 0, -121), (-13, 0, -121)]  # the camera of the ending
    trees = []
    for _ in range(9000):
        x, z = rng.uniform(-52, 66), rng.uniform(-168, 26)
        d = float(way_distance(x, z))
        if d < 1.6 or d > 30:
            continue
        y = float(ground(x, z))
        slope = max(abs(float(ground(x + 0.9, z)) - y), abs(float(ground(x, z + 0.9)) - y))
        if slope > 1.0 or y < -1:
            continue
        if any((x - a) ** 2 + (z - b) ** 2 < 2.9 ** 2 for a, b in trees):
            continue
        if any(math.hypot(x - a, z - b) < r for a, b, r in ((-13, -118, 8), (-3, -118, 8))):  # the camera of the ending
            continue
        # The view from the terrace to the valley and to the tower stays open.
        if -20 < x < 0 and -92 < z < -56 and rng.random() < 0.75:
            continue
        if rng.random() > 0.25 + 0.75 * math.exp(-d / 14):
            continue
        trees.append((x, z))
        kind = "abc"[rng.choice(3, p=(0.45, 0.35, 0.2))]
        add("pine", at=(x, y - 0.25, z), turn=int(rng.integers(0, 360)), scale=round(float(rng.uniform(0.8, 1.25)), 2), MeshRenderer=mesh("pine_" + kind))
        if len(trees) >= 230:
            break
    # Rocks and small trees at the edge of the way, away from everything that matters.
    count = 0
    for _ in range(6000):
        x, z = rng.uniform(-26, 44), rng.uniform(-150, 13)
        d = float(way_distance(x, z))
        if not -0.9 < d < -0.15 or -42 < z < -26:
            continue
        near = min((math.hypot(x - p[0], z - p[2]) for p in taken), default=9)
        narrow = sum(1 for q, _ in places(np.array(x), np.array(z)) if q < 0) > 1
        if near < 3.2 or narrow or (-94 < z < -80) or (-122 < z < -111) or (z < -52 and z > -62 and x < 18):
            continue
        taken.append((x, 0, z))
        y = float(min((float(h) for q, h in places(np.array(x), np.array(z)) if q < 0)))
        if rng.random() < 0.6:
            k = "abc"[rng.integers(0, 3)]
            add("rock", at=(x, y - 0.1, z), turn=int(rng.integers(0, 360)), scale=round(float(rng.uniform(0.45, 0.85)), 2), MeshRenderer=mesh("rock_" + k), Collider3D={"shape": "convex", "model": "models/rock_" + k})
        else:
            add("pine", at=(x, y - 0.1, z), turn=int(rng.integers(0, 360)), scale=round(float(rng.uniform(0.6, 0.9)), 2), MeshRenderer=mesh("pine_c"), Collider3D=tube(0.6, 3, layer="thin"))
        count += 1
        if count >= 40:
            break
    print(len(trees), "trees,", count, "things at the edge")


def village():
    """Houses far below, only to look at. They light up at the end."""
    rng = np.random.default_rng(5)
    done = 0
    while done < 16:
        x, z = rng.uniform(-60, 60), rng.uniform(70, 150)
        y = float(ground(x, z))
        add("far_house", at=(x, y - 0.4, z), turn=int(rng.integers(0, 360)), scale=1.3, MeshRenderer=mesh("house_" + "abc"[done % 3], cast_shadows=False), tags=["window", "stage_5"])
        done += 1


# --- The manifest ------------------------------------------------------------------

def names(folder, end):
    return sorted(f[:-len(end)] for f in os.listdir(os.path.join(GAME, folder)) if f.endswith(end))


SOUNDS = ["sounds/" + n for n in names("sounds", ".ogg")]
IMAGES = ["images/" + n for n in names("images", ".png")]


def make_manifest():
    assets = [{"id": "scenes/mountain", "type": "scene", "path": "scenes/mountain.json"}]
    assets += [{"id": "prefabs/" + n, "type": "prefab", "path": "prefabs/%s.json" % n} for n in names("prefabs", ".json")]
    steps = {"walk": [{"time": 0.18, "name": "step"}, {"time": 0.54, "name": "step"}], "run": [{"time": 0.125, "name": "step"}, {"time": 0.375, "name": "step"}],
             "turn": [{"time": 0.25, "name": "creak"}, {"time": 0.75, "name": "creak"}]}
    for n in names("models", ".glb"):
        assets.append({"id": "models/" + n, "type": "model", "path": "models/%s.glb" % n, **({"options": {"events": steps}} if n == "fenn" else {})})
    assets += [{"id": "materials/" + n, "type": "material", "path": "materials/%s.json" % n} for n in names("materials", ".json")]
    assets += [{"id": i, "type": "texture", "path": i + ".png", "options": {"filter": "linear"}} for i in IMAGES]
    assets += [{"id": i, "type": "sound", "path": i + ".ogg"} for i in SOUNDS]
    assets += [{"id": "music/" + n, "type": "sound", "path": "music/%s.ogg" % n, "options": {"stream": True}} for n in names("music", ".ogg")]
    assets += [{"id": "fonts/title", "type": "font", "path": "fonts/scabber.ttf"}, {"id": "fonts/text", "type": "font", "path": "fonts/jupiteroid-bold.ttf"}]
    assets += [{"id": "scripts/" + n, "type": "script", "path": "scripts/%s.lua" % n} for n in names("scripts", ".lua")]
    write("assets.json", {"version": 1, "assets": assets})


if __name__ == "__main__":
    make_materials()
    make_prefabs()
    make_scene()
    make_manifest()
    lit = {m: replace(m, window="window_lit") for m in ("house_a", "house_b", "house_c", "saw_mill", "clock_tower", "lamp_post", "lantern")}
    lit["shoveler_warm"] = replace("shoveler", lamp="lamp_warm")
    lit["shoveler_alert"] = replace("shoveler", lamp="lamp_alert")
    lit["fenn_cold"] = replace("fenn", fire="fire_out")
    lit["furnace"] = replace("furnace", window="furnace_lit")
    lines = ["-- Made by source/make_level.py: lists for MeshRenderer.materials that switch a light on.", "return {"]
    lines += ["    %s = { %s }," % (k, ", ".join('"%s"' % m for m in v)) for k, v in lit.items()]
    with open(os.path.join(GAME, "scripts/lit.lua"), "w") as f:
        f.write("\n".join(lines + ["}"]) + "\n")
    way = ["-- Made by source/make_level.py from the land: the flat places of the way.", "return {",
           "    circles = { -- x, z, radius", *("        { %g, %g, %g }," % c[:3] for c in CIRCLES), "    },",
           "    strips = { -- from x, z to x, z, radius", *("        { %g, %g, %g, %g, %g }," % (s[0], s[1], s[3], s[4], s[6]) for s in STRIPS), "    },", "}"]
    with open(os.path.join(GAME, "scripts/land.lua"), "w") as f:
        f.write("\n".join(way) + "\n")
    make_manifest()
    print(len(entities), "entities")
