"""The people as entities of the scene: models, motions, feet, eyes, faces and loose cloth. build.py calls `entities`."""
import json
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WHO = dict(hero="rafiq", ally="hasan", teacher="amina", guest1="farmer", guest2="weaver", guest3="medic", guest4="porter", guest5="mother", guest6="elder",
           guard1="patrol", guard2="patrol2", guard3="patrol3", child="boy")
ARMED = {"rafiq": "people_rifle", "hasan": "people_rifle", "patrol": "people_rifle", "patrol2": "people_rifle", "patrol3": "people_carbine"}


def read(model):
    raw = (ROOT / "models" / (model + ".glb")).read_bytes()
    return json.loads(raw[20:20 + struct.unpack_from("<I", raw, 12)[0]])


# Everybody stands in an own way.
IDLES = dict(patrol2="idle_rest", patrol3="idle_sling", mother="idle_sari", weaver="idle3", farmer="idle2", porter="idle3", medic="idle_sari")


def renderer(model, **more):
    return dict(model="models/" + model, materials=["materials/" + m["name"] for m in read(model)["materials"]], **more)


def moves(*names):
    """Clips with their speed and direction; without a speed it is measured from the feet."""
    out = []
    for n in names:
        n = n if isinstance(n, tuple) else (n,)
        m = dict(animation=n[0])
        if len(n) > 1: m.update(speed=n[1], direction=n[2] if len(n) > 2 else 0)
        out.append(m)
    return out


def stances(kind):
    if kind == "rifle":
        return [
            dict(name="stand", idle="idle", moves=moves("walk", "run", "jog", "sprint"), turn_left="turn_left", turn_right="turn_right"),
            dict(name="aim", idle="aim", moves=moves("aim_walk", "aim_back", "aim_left", "aim_right")),
            dict(name="low", idle="crouch", moves=moves("sneak")),
            dict(name="low_aim", idle="crouch_aim", moves=moves("aim_walk", "aim_back", "aim_left", "aim_right")),
            dict(name="cover", idle="cover", moves=moves("sneak")),
            dict(name="prone", idle="prone", moves=moves(("crawl", 1.1)))]
    if kind == "elder":
        return [dict(name="stand", idle="old_idle", moves=moves("old_walk", "old_walk_fast"))]
    return [dict(name="stand", idle="idle", moves=moves("walk_slow", "walk", "walk_fast", "run"), turn_left="turn_left", turn_right="turn_right")]


def chains(names):
    """Swinging ends, and what they must not go through."""
    out = []
    for n, stiff, angle in (("scarf_l", .10, 60), ("scarf_r", .10, 60), ("sari_end", .16, 45)):
        if n + "1" in names: out.append(dict(root=n + "1", stiffness=stiff, damping=.18, max_angle=angle, radius=.018))
    if "bag" in names: out.append(dict(root="bag", stiffness=.35, damping=.25, max_angle=16, radius=.05, wind=.2, tip=.2))
    skirt = [n for n in names if n.startswith("skirt_") and n.endswith("_1")]
    for i, n in enumerate(sorted(skirt)):
        c = dict(root=n, stiffness=.30, damping=.25, max_angle=22, radius=.012, linked=i > 0)
        if i == len(skirt) - 1: c["loop"] = True
        out.append(c)
    if not out: return None
    body = [dict(node="torso", **{"from": [0, -.10, 0], "to": [0, .10, 0]}, radius=.125), dict(node="chest", **{"from": [0, 0, 0], "to": [0, .10, 0]}, radius=.125)]
    for s in "lr":
        body += [dict(node=f"thigh_{s}", to_node=f"shin_{s}", radius=.078), dict(node=f"shin_{s}", to_node=f"foot_{s}", radius=.052)]
    return dict(chains=out, colliders=body)


def person(name, distance=80):
    """All components of one person except the place."""
    doc = read("people_" + name)
    names = [n["name"] for n in doc["nodes"]]
    armed = name in ARMED
    kind = "rifle" if armed else "elder" if name == "elder" else "sari" if "sari_end1" in names else "plain"
    library = dict(rifle=["models/people_motion_rifle", "models/people_motion"], sari=["models/people_motion_sari", "models/people_motion"]).get(kind, ["models/people_motion"])
    ways = stances(kind)
    ways[0]["idle"] = IDLES.get(name, ways[0]["idle"])
    c = dict(
        MeshRenderer=renderer("people_" + name, draw_distance=distance, lod_models=[f"models/people_{name}_mid", f"models/people_{name}_far"], lod_distances=[8, 22, 0]),
        Animator=dict(animation="", animations_from=library, inertial=True, blend_seconds=.28, overlay_node="torso"),
        Locomotion=dict(stance="stand", feet=["foot_l", "foot_r"], stances=ways, response=.16, blend_seconds=.30, min_rate=.6, max_rate=1.5),
        FootIK=dict(feet=["foot_l", "foot_r"], toes=["toes_l", "toes_r"], pelvis="hips", layers=["ground"], reach=.45),
        LookAt=dict(chain=[dict(node="chest", share=.12, max_yaw=12, max_pitch=6), dict(node="neck", share=.4, max_yaw=32, max_pitch=18), dict(node="head", share=1, max_yaw=42, max_pitch=26)],
                    eyes=["eye_l", "eye_r"], weight=0),
        Face=dict(shapes=[dict(name=n, animation="face_" + n) for n in ("blink", "open", "narrow", "brows", "smile", "worry", "stern", "fear")],
                  blink="blink", mouth="open", mouth_narrow="narrow", brows="brows", eyes=["eye_l", "eye_r"]))
    pace = .85 + sum(map(ord, name)) % 7 * .045  # nobody breathes in step
    c["AnimationLayers"] = dict(layers=[dict(name="breath", animation="breathe", additive=True, weight=.75, speed=round(pace, 3))])
    if armed:
        c["Aim"] = dict(chain=[dict(node="spine", share=.25), dict(node="torso", share=.35), dict(node="chest", share=1)], node="weapon", axis=[0, 0, -1], weight=0)
    loose = chains(names)
    if loose: c["SpringBones"] = loose
    return c


def entities(add, key, x, z, yaw):
    """Adds the person with this name of the game, and what belongs to it. `add` is that of build.py."""
    name = WHO[key]
    add(key, (x, .01, z), yaw, **person(name))["id"] = key
    if name in ARMED:
        add(key + "_rifle", (0, 0, 0), MeshRenderer=renderer(ARMED[name], draw_distance=60), Animator=dict(animation=""), NodeAttachment=dict(node="weapon"))["parent"] = key
    held = {"elder": ("people_umbrella", "stick"), "amina": ("people_register", "book")}.get(name)
    if held:
        add(key + "_holds", (0, 0, 0), MeshRenderer=renderer(held[0], draw_distance=40), NodeAttachment=dict(node=held[1]))["parent"] = key
    if key == "hero":  # what he hands over, for a moment; body.lua shows it
        add("hero_holds", (0, 0, 0), MeshRenderer=renderer("people_register", draw_distance=40, visible=False), NodeAttachment=dict(node="hand_r", position=[0.044, -0.091, -0.13], rotation=[-28.1, -29.3, 122.8]))["parent"] = key
    if key == "guest5": entities(add, "child", x + .5, z + .3, yaw)


MODELS = ["people_motion", "people_motion_rifle", "people_motion_sari", "people_rifle", "people_carbine"]  # what scripts need from the start
