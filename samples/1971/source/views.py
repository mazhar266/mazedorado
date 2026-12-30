"""Pictures of whole trees for the far level: each model is drawn from the front and from the side without light."""
import json
import math

import numpy as np
from PIL import Image

from geometry import ROOT

names = ["mango", "jackfruit", "raintree", "sapling", "coconut", "coconut_b", "date", "betel", "banana", "bamboo", "mango_b"]
SIDE, COLUMNS, ROWS = 256, 8, 4
store = ROOT.parents[1] / "build" / "1971-cache"


def texture(material):
    data = json.loads((ROOT / "materials" / (material + ".json")).read_text())
    stem = data["base_color_image"].split("/")[1]
    path = next(p for p in (ROOT / "images").glob(stem + ".*"))
    im = np.asarray(Image.open(path).convert("RGBA"), np.float32) / 255
    tint = np.array((data.get("base_color", [255, 255, 255]) + [255])[:3], np.float32) / 255
    return im * np.append(tint, 1), np.array(data.get("uv_scale", [1, 1]), float)


def draw(mesh, turn, reach, top, size):
    """Orthographic picture: colour, normal as seen from here, and coverage."""
    colour, normal = np.zeros((size, size, 3), np.float32), np.zeros((size, size, 3), np.float32)
    depth, cover = np.full((size, size), -1e9, np.float32), np.zeros((size, size), np.float32)
    s, c = math.sin(turn), math.cos(turn)
    for material, part in mesh.parts.items():
        image, scale = texture(material)
        h, w = image.shape[:2]
        p, n, uv, tint = (np.concatenate(v) for v in part)
        x, z = p[:, 0] * c + p[:, 2] * s, -p[:, 0] * s + p[:, 2] * c
        nx, nz = n[:, 0] * c + n[:, 2] * s, -n[:, 0] * s + n[:, 2] * c
        sx, sy = (x / reach * .5 + .5) * size, (1 - (p[:, 1] + .1) / (top + .1)) * size
        a = np.stack([sx, sy, z], 1).reshape(-1, 3, 3)
        uv = (uv * scale).reshape(-1, 3, 2)
        nn = np.stack([nx, n[:, 1], nz], 1).reshape(-1, 3, 3)
        tint = tint[:, :3].reshape(-1, 3, 3) / 255
        for q, t, m, k in zip(a, uv, nn, tint):
            x0, y0 = np.maximum(np.floor(q[:, :2].min(0)), 0).astype(int)
            x1, y1 = np.minimum(np.ceil(q[:, :2].max(0)) + 1, size).astype(int)
            area = (q[1, 0] - q[0, 0]) * (q[2, 1] - q[0, 1]) - (q[2, 0] - q[0, 0]) * (q[1, 1] - q[0, 1])
            if x0 >= x1 or y0 >= y1 or abs(area) < 1e-6:
                continue
            yy, xx = np.mgrid[y0:y1, x0:x1] + .5
            b = ((xx - q[0, 0]) * (q[2, 1] - q[0, 1]) - (q[2, 0] - q[0, 0]) * (yy - q[0, 1])) / area
            g = ((q[1, 0] - q[0, 0]) * (yy - q[0, 1]) - (xx - q[0, 0]) * (q[1, 1] - q[0, 1])) / area
            inside = (b >= 0) & (g >= 0) & (b + g <= 1)
            if not inside.any():
                continue
            w0 = np.stack([1 - b - g, b, g], -1)[inside]
            d = w0 @ q[:, 2]
            rows, cols = yy[inside].astype(int), xx[inside].astype(int)
            place = w0 @ t
            texel = image[np.floor((place[:, 1] % 1) * h).astype(int) % h, np.floor((place[:, 0] % 1) * w).astype(int) % w]
            ok = (d > depth[rows, cols]) & (texel[:, 3] > .45)
            rows, cols = rows[ok], cols[ok]
            depth[rows, cols] = d[ok]
            colour[rows, cols] = texel[ok, :3] * (w0[ok] @ k)
            v = w0[ok] @ m
            normal[rows, cols] = np.where(v[:, 2:] < 0, v * (1, 1, -1), v)
            cover[rows, cols] = 1
    return colour, normal, cover


def square(name, mesh):
    """Draws two sides of a model, puts them into the atlas, and gives (half width, height) and the places in the picture."""
    store.mkdir(parents=True, exist_ok=True)
    every = np.concatenate([np.concatenate(part[0]) for part in mesh.parts.values()])
    reach, top = float(np.abs(every[:, [0, 2]]).max()) * 1.02, float(every[:, 1].max()) * 1.02
    uv = []
    for k in range(2):
        colour, normal, cover = draw(mesh, k * math.pi / 2, reach, top, SIDE * 2)
        np.savez_compressed(store / f"{name}_{k}.npz", colour=colour, normal=normal, cover=cover)
        slot = names.index(name) * 2 + k
        x, y = slot % COLUMNS, slot // COLUMNS
        uv.append(((x + .004) / COLUMNS, (y + .004) / ROWS, (x + .996) / COLUMNS, (y + .996) / ROWS))
    return reach, top, uv


def atlas():
    from leaves import write
    tiles = []
    for slot in range(COLUMNS * ROWS):
        name, k = names[slot // 2] if slot // 2 < len(names) else None, slot % 2
        path = store / f"{name}_{k}.npz"
        if name is None or not path.exists():
            tiles.append((np.zeros((SIDE, SIDE, 3)), np.zeros((SIDE, SIDE, 3)), np.zeros((SIDE, SIDE))))
            continue
        d = np.load(path)
        mean = lambda a: a.reshape(SIDE, 2, SIDE, 2, -1).mean((1, 3))
        a = mean(d["cover"])[..., 0]
        s = np.maximum(a, 1e-4)[..., None]
        n = mean(d["normal"]) / s
        tiles.append((mean(d["colour"]) / s, n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-4), a))
    write("trees_far", tiles, COLUMNS, 1024)
