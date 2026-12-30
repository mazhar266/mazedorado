"""Small models of Poly Haven (CC0): fewer triangles, smaller pictures, our materials. fetch.py must have run before."""
import json
from pathlib import Path

import numpy as np
from PIL import Image

from fetch import models as sizes, record, save as save_picture, toned
from geometry import ROOT, Mesh, lathe, meshoptimizer, write_glb

cache = ROOT.parents[1] / "build" / "1971-originals"
KIND = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def read(slug):
    """Every node with a mesh: name, and for each of its parts the number of the material, points, normals, UVs, triangles."""
    folder = cache / slug
    doc = json.loads((folder / (slug + ".gltf")).read_text())
    data = [(folder / b["uri"]).read_bytes() for b in doc["buffers"]]

    def values(index):
        a = doc["accessors"][index]
        v = doc["bufferViews"][a["bufferView"]]
        n = WIDTH[a["type"]]
        dtype = np.dtype(KIND[a["componentType"]])
        start, step = v.get("byteOffset", 0) + a.get("byteOffset", 0), v.get("byteStride", dtype.itemsize * n)
        raw = np.frombuffer(data[v["buffer"]], np.uint8)[start:start + step * (a["count"] - 1) + dtype.itemsize * n]
        rows = np.lib.stride_tricks.as_strided(raw, (a["count"], dtype.itemsize * n), (step, 1))
        return np.ascontiguousarray(rows).view(dtype).reshape(a["count"], n)
    nodes = []
    for node in doc["nodes"]:
        if "mesh" not in node:
            continue
        x, y, z, w = node.get("rotation", (0, 0, 0, 1))
        r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                      [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        parts = []
        for p in doc["meshes"][node["mesh"]]["primitives"]:
            a = p["attributes"]
            points = (values(a["POSITION"]) * np.array(node.get("scale", (1, 1, 1)))) @ r.T + np.array(node.get("translation", (0, 0, 0)))
            parts.append((p["material"], points, values(a["NORMAL"]) @ r.T, values(a["TEXCOORD_0"]).astype(float), values(p["indices"]).reshape(-1).astype(np.uint32)))
        nodes.append((node["name"], parts))
    return doc, nodes


def fewer(points, triangles, target):
    if meshoptimizer is None or len(triangles) <= target * 3:
        return triangles
    out = np.empty_like(triangles)
    spots = points.astype(np.float32).copy(order="C")
    n = meshoptimizer.simplify(out, triangles, spots, len(triangles), len(points), 12, target * 3, .05)
    if n > target * 4:                                              # single leaves: without regard for what hangs together
        n = meshoptimizer.simplify_sloppy(out, triangles, spots, len(triangles), len(points), 12, target * 3, .2)
    return out[:n]


def pictures(slug, doc, name, index, light=1.):
    """Colour (with holes, if it has any), normal and packed picture of one material of the scan."""
    folder, side = cache / slug, sizes[slug]
    m = doc["materials"][index]
    path = lambda t: folder / doc["images"][doc["textures"][t["index"]]["source"]]["uri"]
    surface = m["pbrMetallicRoughness"]
    colour = Image.open(path(surface["baseColorTexture"])).convert("RGB").resize((side, side), Image.LANCZOS)
    colour = Image.fromarray(np.uint8(np.clip((np.asarray(colour, float) / 255) ** 2.2 * light, 0, 1) ** (1 / 2.2) * 255))
    files = []
    if (folder / "alpha.png").exists():
        from leaves import spread
        alpha = np.asarray(Image.open(folder / "alpha.png").convert("L").resize((side, side), Image.LANCZOS), float) / 255
        c = spread(np.asarray(colour, float) / 255, alpha)
        Image.fromarray(np.uint8(np.clip(np.concatenate([c, alpha[..., None]], 2), 0, 1) * 255), "RGBA").save(ROOT / "images" / (name + ".png"), optimize=True)
        files.append(name + ".png")
    else:
        files.append(save_picture(colour, name + ".jpg"))
    files.append(save_picture(Image.open(path(m["normalTexture"])).convert("RGB").resize((side, side), Image.LANCZOS), name + "_normal.jpg"))
    if "metallicRoughnessTexture" in surface:
        half = side // 2 if side > 512 else side
        files.append(save_picture(Image.open(path(surface["metallicRoughnessTexture"])).convert("RGB").resize((half, half), Image.LANCZOS), name + "_packed.jpg"))
    known = json.loads(record.read_text())
    known[slug]["files"] = sorted(set(known[slug]["files"]) | set(files))
    record.write_text(json.dumps(known, indent=2) + "\n")


def thing(slug, name, target, light=1., only=None, scale=1., glass=None):
    """One model that stands on y = 0, its middle at x = z = 0."""
    doc, nodes = read(slug)
    pictures(slug, doc, "scan_" + name, 0, light)
    m = Mesh()
    total = sum(len(p[4]) // 3 for _, parts in nodes for p in parts)
    every = np.concatenate([p[1] for _, parts in nodes for p in parts])
    low, high = every.min(0), every.max(0)
    centre = np.array([(low[0] + high[0]) / 2, low[1], (low[2] + high[2]) / 2])
    for node, parts in nodes:
        for index, p, n, uv, t in parts:
            t = fewer(p, t, max(60, round(target * len(t) / 3 / total)))
            see_through = doc["materials"][index].get("alphaMode") == "BLEND"
            m.add("glass" if see_through and glass else "scan_" + name, ((p - centre) * scale)[t], n[t], uv[t], (255, 255, 255))
    if glass:                                                       # the flame in the globe
        lathe([(0, 0), (.011, .012), (.013, .024), (.008, .042), (0, .062)], 8, (0, .118 * scale, 0), material="lamp", mesh=m, angle=80)
    write_glb(ROOT / "models" / (name + ".glb"), m)
    print(name, m.triangles(), np.round((high - low) * scale, 2))


def undergrowth(slug, name, target, height, light=1.):
    """The plants of a scan, side by side, as ground cover: near, and with fewer triangles for further away."""
    from plants import Plant, finish, save
    doc, nodes = read(slug)
    pictures(slug, doc, "scan_" + name, 0, light)
    rng = np.random.default_rng(len(name))
    for level, share in (("", 1), ("_mid", .3), ("_far", .1)):
        m = Plant()
        for i, (node, parts) in enumerate(nodes[:5]):
            for index, p, n, uv, t in parts:
                t = fewer(p, t, max(24, round(target * share / min(5, len(nodes)))))
                foot = p[p[:, 1] < p[:, 1].min() + .05].mean(0)
                q = p - np.array([foot[0], p[:, 1].min(), foot[2]])
                q = q * (height / max(q[:, 1].max(), .01) * (1 - .1 * i))
                a, d = i * 2.4 + .3, .16 * i ** .5
                q = q + (np.cos(a) * d, -.01, np.sin(a) * d)
                c = np.full((len(q), 4), 255.)
                c[:, :3] = 255 * (.72 + .28 * np.clip(q[:, 1:2] / height, 0, 1))
                c[:, 3] = 230 * np.clip(q[:, 1] / height, 0, 1) ** 1.4
                m.add("scan_" + name, q[t], n[t], uv[t], c[t])
        print(name + level, save(name + level, m))
    finish(True)


def build():
    thing("Lantern_01", "lantern", 5200, 1.5, scale=1.22, glass=True)
    thing("wicker_basket_01", "basket_wide", 3600, 1.4)
    thing("wicker_basket_02", "basket_lid", 3600, 1.2)
    thing("wooden_stool_01", "stool", 1800, 1.2)
    thing("wooden_bowl_01", "bowl", 900, 1.2)
    thing("brass_pot_02", "brass_pot", 1200, 1.2)
    undergrowth("fern_02", "fern", 2600, .48, 1.5)
    undergrowth("weed_plant_02", "weed", 3000, .5, 1.5)
    undergrowth("nettle_plant", "nettle", 3000, .75, 1.5)
    undergrowth("anthurium_botany_01", "arum", 2600, .55, 1.5)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("--cache", type=Path, default=cache)
    cache = parser.parse_args().cache
    build()
