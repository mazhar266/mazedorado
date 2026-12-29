"""Writes the project's data: assets.json, materials, prefabs, the scene and `scripts/stage.lua`. Run make_land.py before."""
import json
import math
import os

import numpy as np

import land
import road

ROOT = "../"
result = json.load(open("land.json"))


def save(path, data):
    os.makedirs(os.path.dirname(ROOT + path), exist_ok=True)
    with open(ROOT + path, "w") as f:
        json.dump(data, f, indent=1)
        f.write("\n")


# --- Materials ------------------------------------------------------------------------------------

def material(name, color=(255, 255, 255), image="", rough=0.8, metal=0.0, bumps="", bump_scale=1.0, **more):
    m = dict(version=1, base_color=list(color) + ([255] if len(color) == 3 else []), roughness=rough, metallic=metal)
    if image:
        m["base_color_image"] = "images/" + image
    if bumps:
        m["normal_image"], m["normal_scale"] = "images/" + bumps, bump_scale
    m.update(more)
    save(f"materials/{name}.json", m)


material("land", image="grass_ground", bumps="grass_ground_bumps", rough=0.95, bump_scale=0.8)
material("road_dry", image="road_dry", bumps="road_dry_bumps", rough=0.92)
material("road_mud", image="road_mud", bumps="road_mud_bumps", rough=1.0, metallic_roughness_image="images/road_mud_gloss")
material("far", image="grass_ground", rough=1.0)
for bird in ("doyel", "tiya", "machranga", "shalik"):
    material("paint_" + bird, image="livery_" + bird, rough=0.32, metal=0.0)
material("trim", (30, 30, 33), rough=0.55)
material("dark", (12, 12, 13), rough=0.85)
material("glass", (14, 20, 24), rough=0.06)
material("metal", (150, 150, 155), rough=0.4, metal=0.85)
material("lamp", (245, 245, 238), rough=0.12, emissive=[255, 240, 205], emissive_strength=0.25)
material("lamp_lit", (245, 245, 238), rough=0.12, emissive=[255, 236, 190], emissive_strength=9)
material("brake", (150, 16, 14), rough=0.25, emissive=[255, 14, 8], emissive_strength=0.25)
material("brake_lit", (190, 16, 14), rough=0.25, emissive=[255, 18, 8], emissive_strength=6)
material("tail", (190, 96, 20), rough=0.25, emissive=[255, 110, 12], emissive_strength=0.2)
material("tyre", (34, 32, 31), rough=0.9)
material("rim", (226, 220, 206), rough=0.35, metal=0.3)
material("ghost", (150, 220, 255, 90), rough=0.4, alpha_mode="blend", emissive=[90, 170, 255], emissive_strength=0.35)
material("track", image="track", rough=0.75, alpha_mode="blend")
material("water", (88, 96, 74, 168), rough=0.05, bumps="water_bumps", bump_scale=0.5, alpha_mode="blend")

# --- What the scripts must know ---------------------------------------------------------------------

P_ALL, P = land.P, land.P[::4]                     # each two metres
CELL = 8


def number(v, digits=3):
    text = f"{v:.{digits}f}".rstrip("0").rstrip(".")
    return "0" if text in ("-0", "") else text


circles, walls = [], []             # x, z, radius, soft / x1, z1, radius, x2, z2, soft


def write_stage():
    cells = {}
    for o in circles:
        x, z, r = o[:3]
        for cx in range(math.floor((x - r - 1.2) / CELL), math.floor((x + r + 1.2) / CELL) + 1):
            for cz in range(math.floor((z - r - 1.2) / CELL), math.floor((z + r + 1.2) / CELL) + 1):
                cells.setdefault(cx * 1000 + cz, []).append(o)
    for o in walls:
        x1, z1, r, x2, z2 = o[:5]
        n = int(math.hypot(x2 - x1, z2 - z1) / 1.5) + 1
        seen = set()
        for k in range(n + 1):
            x, z = x1 + (x2 - x1) * k / n, z1 + (z2 - z1) * k / n
            for cx in range(math.floor((x - r - 1.2) / CELL), math.floor((x + r + 1.2) / CELL) + 1):
                for cz in range(math.floor((z - r - 1.2) / CELL), math.floor((z + r + 1.2) / CELL) + 1):
                    seen.add(cx * 1000 + cz)
        for key in sorted(seen):
            cells.setdefault(key, []).append(o)

    def thing(o):
        if len(o) == 4:
            return "{" + ",".join(number(v, 2) for v in o[:3]) + ("" if o[3] == 1 else ",nil,nil," + number(o[3], 2)) + "}"
        return "{" + ",".join(number(v, 2) for v in o[:5]) + ("" if o[5] == 1 else "," + number(o[5], 2)) + "}"
    lines = ["-- Written by source/make_level.py: what the scripts must know about the road and the things beside it.",
             "local Stage = {", f"    start = {number(road.START)}, finish = {number(road.FINISH)}, length = {number(land.S[-1])},",
             f"    water = {number(land.WATER)}, rice_water = {number(land.RICE_WATER)}, rice = {{ {road.RICE[0]}, {road.RICE[1]} }}, mud = {{ {road.MUD[0]}, {road.MUD[1]} }}, ford = {{ {road.FORD[0]}, {road.FORD[1]} }},",
             "    checkpoints = { 640, 1262, 1840 },", f"    cell = {CELL},", "    calls = {"]
    for n in road.calls(P_ALL):
        lines.append("        { s = %s, kind = \"%s\"%s%s%s }," % (number(n["s"], 1), n["kind"], f', grade = {n["grade"]}' if "grade" in n else "",
                                                               ", hairpin = true" if n.get("hairpin") else "", ", long = true" if n.get("long") else ""))
    lines += ["    },", "    -- x, y, z, yaw, curvature; two metres apart", "    road = {"]
    for r in P:
        lines.append("        {" + ",".join((number(r[1]), number(r[2]), number(r[3]), number(r[4], 2), number(r[5], 5))) + "},")
    lines += ["    },", "    -- Things that stop a car, sorted by squares of the land", "    cells = {"]
    for key in sorted(cells):
        lines.append(f"        [{key}] = {{" + ",".join(thing(o) for o in cells[key]) + "},")
    lines += ["    },", "}", "", "return Stage", ""]
    with open(ROOT + "scripts/stage.lua", "w") as f:
        f.write("\n".join(lines))


# --- The scene ------------------------------------------------------------------------------------

entities = []


def entity(name, x=0.0, y=0.0, z=0.0, turn=(0, 0, 0), scale=None, tags=None, prefab=None, **components):
    t = {}
    if x or y or z:
        t["position"] = [round(float(v), 3) for v in (x, y, z)]
    if any(turn):
        t["rotation"] = [round(float(v), 2) for v in turn]
    if scale is not None:
        t["scale"] = [round(float(v), 3) for v in (scale if np.ndim(scale) else (scale,) * 3)]
    e = {}
    if prefab:
        e["prefab"] = "prefabs/" + prefab
        if name != prefab:
            e["name"] = name
    else:
        e["name"] = name
    if tags:
        e["tags"] = tags
    e["components"] = {"Transform": t, **components}
    entities.append(e)
    return e


def model(name, materials, shadows=True, distance=0, **more):
    return dict(model="models/" + name, materials=["materials/" + m for m in materials], **({} if shadows else {"cast_shadows": False}),
                **({"draw_distance": distance} if distance else {}), **more)


GROUND = dict(shape="mesh", layer="ground")
entity("world", Script=dict(script="scripts/main"))
entity("environment", Environment=dict(sky="texture", sky_texture="images/sky_day"))
entity("sun", turn=(-40, 60, 0), DirectionalLight=dict(intensity=3))
entity("camera", 0, 30, 990, Camera3D=dict(fov=58, near=0.15))
for t in result["land"]:
    entity(t["name"], t["x"], 0, t["z"], MeshRenderer=model(t["name"], ["land"], shadows=t["near"] < 60), **({"Collider3D": dict(GROUND, model="models/" + t["name"])} if t["near"] < 110 else {}))
for t in result["road"]:
    entity(t["name"], t["x"], 0, t["z"], MeshRenderer=model(t["name"], ["road_mud" if t["mud"] else "road_dry"], shadows=False), Collider3D=dict(GROUND, model="models/" + t["name"]))
entity("far_hills", MeshRenderer=model("far_hills", ["far"], shadows=False))
entity("stream", MeshRenderer=model("stream", ["water"], shadows=False))

CAR = ["paint_doyel", "trim", "dark", "glass", "metal", "lamp", "brake", "tail"]
entity("car", 0, 21, 984, MeshRenderer=model("car", CAR))
for k in range(4):
    entity(f"wheel_{k + 1}", MeshRenderer=model("wheel", ["tyre", "rim", "metal", "dark"]))
entity("ghost", MeshRenderer=dict(model("ghost", ["ghost"], shadows=False), visible=False))

import dress  # noqa: E402  plants, houses and signs; it adds to `entities`, `circles` and `walls`

dress.dress(entity, model, material, save, circles, walls)
write_stage()

# --- Files ------------------------------------------------------------------------------------------

assets = []
kinds = [("scenes", ".json", "scene"), ("prefabs", ".json", "prefab"), ("models", ".glb", "model"), ("materials", ".json", "material"), ("scripts", ".lua", "script"),
         ("sounds", ".ogg", "sound"), ("sounds", ".wav", "sound"), ("music", ".ogg", "sound"), ("fonts", ".ttf", "font"), ("images", ".png", "image"), ("images", ".jpg", "image"), ("ui", ".png", "texture")]
os.makedirs(ROOT + "scenes", exist_ok=True)
open(ROOT + "scenes/stage.json", "a").close()
for folder, end, kind in kinds:
    if not os.path.isdir(ROOT + folder):
        continue
    for name in sorted(os.listdir(ROOT + folder)):
        if not name.endswith(end):
            continue
        a = dict(id=f"{folder}/{name[:-len(end)]}", type=kind, path=f"{folder}/{name}")
        if kind == "font":
            a["id"] = "fonts/main"
        if kind == "image" and "bumps" in name:
            a["options"] = {"usage": "normal"}
        if kind == "image" and "gloss" in name:
            a["options"] = {"usage": "data"}
        if kind == "texture":
            a["options"] = {"filter": "linear"}
        if folder == "music":
            a["options"] = {"stream": True}
        assets.append(a)
with open(ROOT + "assets.json", "w") as f:
    f.write('{\n  "version": 1,\n  "assets": [\n' + ",\n".join("    " + json.dumps(a) for a in assets) + "\n  ]\n}\n")
used = json.dumps(entities)
preload = [a["id"] for a in assets if a["type"] in ("sound", "font", "texture") or (a["type"] in ("material", "model", "image", "prefab") and a["id"] in dress.PRELOAD)]
with open(ROOT + "scenes/stage.json", "w") as f:
    f.write('{\n  "version": 2,\n  "dimension": "3d",\n  "preload": ' + json.dumps(preload) + ',\n  "entities": [\n'
            + ",\n".join("    " + json.dumps(e) for e in entities) + "\n  ]\n}\n")
print(len(entities), "entities,", len(circles), "round and", len(walls), "long things to bump into")
