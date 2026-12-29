"""Lay out Sunbell Ridge. Running this replaces the scene, pilot prefab and manifest."""
from pathlib import Path
import json

root = Path(__file__).resolve().parents[1]
entities = []


def write(path, fields, key, items):
    header = json.dumps(fields, indent=2)[:-2]
    entries = ",\n".join("    " + json.dumps(item) for item in items)
    (root / path).write_text(f'{header},\n  "{key}": [\n{entries}\n  ]\n}}\n', encoding="utf-8")


def item(name, pos, model=None, turn=None, scale=None, parent=None, tags=None, **components):
    transform = {"position": pos}
    if turn:
        transform["rotation"] = turn
    if scale:
        transform["scale"] = [scale]*3 if isinstance(scale, (float, int)) else scale
    if model:
        mesh = {"model": "models/" + model}
        if model in ("coin", "bell"):
            mesh["materials"] = ["materials/gold"]
        components["MeshRenderer"] = mesh
    entry = {"name": name, "components": {"Transform": transform, **components}}
    if parent:
        entry["parent"] = parent
    if tags:
        entry["tags"] = tags
    entities.append(entry)
    return entry


def pilot():
    item("body", [0, 0, 0], "jacket")
    item("head", [0, 1.102, .024], "head", parent="body")
    item("scarf", [.209, .762, -.15], "scarf", parent="body")
    for side, sign in [("left", -1), ("right", 1)]:
        item(side+" ear", [sign*.195, .31, -.064], "ear", [-13, 0, -sign*13], parent="head")
        item(side+" paw", [sign*.29, .64, .02], "paw", [0, 0, sign*18], parent="body")
        item(side+" boot", [sign*.162, .312, 0], "boot", parent="body")
    for part in entities:
        part["id"] = part["name"].replace(" ", "_")
    write("prefabs/pilot.json", {"version": 2, "name": "pilot", "components": {
        "Transform": {}, "CharacterController3D": {"radius": .33, "height": 1.49, "step_height": .16},
        "Script": {"script": "scripts/pilot"}}}, "children", entities)
    entities.clear()


def garden(name, x, y, z, size, moving=False):
    model = {10: "garden", 6: "meadow", 4.5: "step"}[size]
    obj = item(name, [x, y, z], model, Collider3D={"size": [size-.24, 1.44, size-.24], "offset": [0, -.72, 0]})
    obj["id"] = name
    if moving:
        obj["components"]["RigidBody3D"] = {"type": "kinematic"}
    for side in (-1, 1):
        for i in range(3 if size == 10 else 1):
            item("wildflowers", [side*(size/2-.73), 0, (i-1)*2.5 if size == 10 else .77*side],
                 "flowers", [0, 24*side, 0], .82 if size < 6 else 1, name)
    if size == 10:
        for side in (-1, 1):
            for dz in (-2.4, 0, 2.4):
                item("rail", [side*4.68, 0, dz], "fence", [0, 90, 0], parent=name)
            item("rail", [side*2.88, 0, -4.58], "fence", parent=name)


def tree(parent, x, z, scale):
    item("orange tree", [x, 0, z], "tree", scale=scale, parent=parent, tags=["canopy"],
         Collider3D={"shape": "cylinder", "size": [.51, 2, .51], "offset": [0, 1, 0]})


def level():
    entities.append({"name": "daylight", "components": {"Environment": {
        "sky_color": [134, 200, 255], "horizon_color": [255, 242, 228], "ground_color": [220, 180, 191],
        "ambient_intensity": .78, "tone_mapping": "none"}}})
    item("sun", [0, 9, 0], turn=[-51, -54, 0], DirectionalLight={"intensity": 2.92, "color": [255, 236, 206]})
    item("camera", [0, 3.29, 8.9], turn=[-11.5, 0, 0], Camera3D={"fov": 49})["id"] = "camera"
    item("clouds", [0, 0, -150], turn=[90, 0, 0], scale=[246, 1, 139], parent="camera",
         MeshRenderer={"shape": "plane", "materials": ["materials/clouds"], "cast_shadows": False, "receive_shadows": False})
    garden("orchard", 0, 0, 0, 10)
    item("trail", [0, 0, 0], "trail")
    tree("orchard", -3.76, -.77, .87)
    tree("orchard", 4.12, -2.86, .77)
    item("sign", [1.96, 0, -2.03], "sign", [0, -12, -6])
    for s in (-1, 1):
        for i in range(3):
            item("daisies", [s*(1.99+.46*(i%2)), 0, 3-i*1.86], "flowers", [0, 57*i*s, 0], 1.19-i*.16)
    garden("brook", 0, .52, -10.7, 6)
    garden("bend", 3.25, 1.19, -19.8, 6)
    garden("flour", 5.2, 1.89, -30.8, 10)
    item("mill", [8.62, 1.89, -32], "mill", scale=.83, Collider3D={"shape": "cylinder", "size": [2.92, 5, 2.92], "offset": [0, 2.5, 0]})
    item("sails", [8.62, 5.26, -30.63], "sails", [0, 0, 31], .83)
    item("beetle", [4.23, 1.89, -30.3], "bug", tags=["bug"])
    garden("terrace", 1.42, 2.63, -41, 4.5)
    garden("post", -2, 3.33, -51.6, 10)
    tree("post", -3.72, -.85, .91)
    item("checkpoint", [-.28, 3.33, -51], "pole")
    item("flag", [-.28, 5.16, -51], "flag")
    garden("drift", -4, 4.2, -63.24, 4.5, True)
    garden("high", -.53, 5.17, -72.5, 6)
    item("beetle", [-.53, 5.17, -72.5], "bug", tags=["bug"])
    garden("leap", 3.38, 6.11, -82.8, 4.5)
    garden("belfry", 1.34, 7.24, -95.63, 10)
    item("arch", [1.34, 7.24, -97], "arch")
    item("bell", [1.34, 10.96, -97], "bell")
    for s in (-1, 1):
        tree("belfry", s*3.47, -2.41, .83)
    for i, (x, y, z) in enumerate([(-12.4, 3.44, -15), (13.81, 3.9, -18), (-25, 2, -42), (27, 4, -61),
                                   (-20, 7, -84), (17, -2, -98), (-12, 7, -111)]):
        item("balloon", [x, y, z], "melon" if i%2 == 0 else "mint", scale=.86+i%3*.17, tags=["balloon"])

    # Coins above gaps mark the arc to aim for. The middle of each island is safe to land on.
    coins = [(-.81, .93, .6), (-.63, .93, -1.63), (.13, .93, -3.91), (.51, 2.51, -6.48),
             (0, 1.47, -10.3), (.72, 1.48, -12.56), (1.98, 3.17, -15.24),
             (3.25, 2.14, -19.76), (3.61, 2.14, -21.87), (4.11, 3.9, -24.23),
             (4.3, 2.84, -27.8), (3.71, 2.84, -33.29), (2.45, 4.4, -37.13),
             (1.42, 3.58, -41), (-.34, 5.18, -44.86), (-2, 4.28, -50.46),
             (-2.39, 4.28, -55.32), (-3.13, 6.34, -58.85), (-2.24, 6.9, -66.99),
             (-.45, 6.12, -70.54), (.11, 6.12, -74.41), (1.47, 8.44, -77.94),
             (3.38, 7.06, -82.79), (2.34, 9.67, -87.98)]
    for i, position in enumerate(coins):
        item("sun " + str(i+1), position, "coin", tags=["coin"],
             ParticleEmitter3D={"texture": "images/spark", "rate": 3, "box": [.63, .49, .19],
                                "speed": .45, "size_start": .116, "size_end": 0, "lifetime": .54,
                                "color_start": [255, 242, 122], "intensity": 2, "blend": "additive"})
    entities.append({"prefab": "prefabs/pilot", "components": {"Transform": {"position": [0, .03, 2.8]}}})
    item("landing shadow", [0, .05, 2.8], scale=[.84, .016, .63],
         MeshRenderer={"shape": "sphere", "color": [46, 26, 38, 92], "cast_shadows": False})
    entities.append({"name": "stage", "components": {"Script": {"script": "scripts/stage"}}})


def manifest():
    assets = []
    types = {"scenes": "scene", "prefabs": "prefab", "scripts": "script", "models": "model",
             "images": "texture", "fonts": "font", "materials": "material", "sounds": "sound"}
    for folder, kind in types.items():
        paths = [root / "scenes/ridge.json"] if kind == "scene" else sorted((root / folder).iterdir())
        for path in paths:
            if path.name.startswith(".") or path.suffix == ".txt":
                continue
            asset = {"id": folder + "/" + path.stem, "type": kind, "path": path.relative_to(root).as_posix()}
            if kind == "font":
                asset["id"] = "fonts/lilita"
            elif path.stem in ("sky", "spark"):
                asset.update(type="image", options={"wrap": "clamp"})
            elif kind == "texture":
                asset["options"] = {"filter": "linear"}
            assets.append(asset)
    write("assets.json", {"version": 1}, "assets", assets)
    return [asset["id"] for asset in assets if asset["type"] in ("sound", "texture", "font", "image")]


if __name__ == "__main__":
    pilot()
    level()
    write("scenes/ridge.json", {"version": 2, "dimension": "3d", "preload": manifest()}, "entities", entities)
