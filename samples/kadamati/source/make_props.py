"""Plants, houses and everything else beside the road, with their pictures.

    python3 make_props.py <folder of the project Sega-Rally-Demo>

From that project: the pictures of leaves, palm leaf, bark, barrier, arrows and checkers, and the shape of the rock,
the palm trunk and the palm leaf.
"""
import json
import math
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from kit import Mesh, ball, box, cylinder, lathe, smooth, write_glb
from make_ground import bumps, noise, step

FROM = sys.argv[1].rstrip("/") + "/assets/"
M, I = "../models/", "../images/"
rng = np.random.default_rng(11)


def theirs(name):
    """Points, normals and UVs of a small model of the other project."""
    data = open(FROM + f"meshes/{name}.glb", "rb").read()
    n = struct.unpack("<I", data[12:16])[0]
    j, b = json.loads(data[20:20 + n]), data[20 + n + 8:]

    def read(i):
        a = j["accessors"][i]
        v = j["bufferViews"][a["bufferView"]]
        kind = {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1"}[a["componentType"]]
        w = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        return np.frombuffer(b, kind, a["count"] * w, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, w)
    p = j["meshes"][0]["primitives"][0]
    k = read(p["indices"]).ravel() if "indices" in p else np.arange(j["accessors"][p["attributes"]["POSITION"]]["count"])
    return [read(p["attributes"][name])[k].astype(float) for name in ("POSITION", "NORMAL", "TEXCOORD_0")]


# --- Pictures -------------------------------------------------------------------------------------

def spread_colour(im):
    """Gives the empty places the colour of the leaves beside them, so that small copies have no dark edges."""
    a = np.asarray(im.convert("RGBA"), dtype=float)
    rgb, alpha = a[..., :3].copy(), a[..., 3:] / 255
    weight = alpha.copy()
    rgb *= alpha
    for _ in range(40):
        rgb = sum(np.roll(rgb, (y, x), (0, 1)) for y in (-1, 0, 1) for x in (-1, 0, 1)) / 9
        weight = sum(np.roll(weight, (y, x), (0, 1)) for y in (-1, 0, 1) for x in (-1, 0, 1)) / 9
        rgb = np.where(alpha > 0.5, a[..., :3] * alpha, rgb)
        weight = np.where(alpha > 0.5, alpha, weight)
    out = np.where(alpha > 0.5, a[..., :3], rgb / np.maximum(weight, 1e-6))
    return Image.fromarray(np.concatenate([np.clip(out, 0, 255), a[..., 3:]], 2).astype(np.uint8))


def pictures():
    for name, target, light in (("bush", "leaves", 1.75), ("frond", "palm_leaf", 1.6)):
        im = Image.open(FROM + f"textures/{name}.png").convert("RGBA")
        im = im.crop(im.getchannel("A").getbbox()).resize((256, 256) if name == "bush" else (128, 512), Image.LANCZOS)
        a = np.asarray(im, dtype=float).copy()
        grey = a[..., :3].mean(2, keepdims=True) * np.array([1.12, 1.1, 0.72])
        a[..., :3] = np.clip((a[..., :3] * 0.62 + grey * 0.38) * light + 10, 0, 255)
        spread_colour(Image.fromarray(a.astype(np.uint8))).save(I + target + ".png", optimize=True)
    for name in ("bark_map", "barrier", "chevron", "checker"):
        im = Image.open(FROM + f"textures/{name}.png").convert("RGB")
        if name == "bark_map":
            im = im.point(lambda v: min(255, int(v * 1.55 + 12)))
        im.save(I + name.replace("_map", "") + ".png", optimize=True)
    # The bark of the forest trees: grey, with furrows along the trunk
    bark = np.asarray(Image.open(FROM + "textures/bark_map.png").convert("L").resize((256, 256), Image.LANCZOS).rotate(90), dtype=float)
    bark = bark / bark.mean()
    bark = np.array([150, 130, 112]) * (0.62 + 0.38 * bark + 0.16 * noise(256, 256, 4, 60))[..., None]
    Image.fromarray(np.clip(bark, 0, 255).astype(np.uint8)).save(I + "bark_grey.jpg", quality=86)
    for name in ("smoke", "splash"):
        Image.open(FROM + f"textures/{name}.png").convert("RGBA").save(I + name + ".png", optimize=True)
    # Small waves on water
    waves = noise(256, 256, 10, 90, 1.4)
    Image.fromarray(np.clip(bumps(waves, 5.0) * 127.5 + 127.5, 0, 255).astype(np.uint8)).save(I + "water_bumps.jpg", quality=86)
    # Blades of grass, and rice
    for target, count, colours, width in (("blades", 46, [(150, 168, 82), (120, 146, 62), (176, 172, 98), (134, 156, 70)], 9), ("rice", 60, [(160, 196, 74), (138, 182, 62), (182, 206, 96)], 6)):
        im = Image.new("RGBA", (512, 512), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for _ in range(count):
            x, lean, h = rng.uniform(110, 402), rng.uniform(-150, 150), rng.uniform(230, 490)
            c = np.array(colours[rng.integers(len(colours))]) * rng.uniform(0.75, 1.1)
            w = width * rng.uniform(0.7, 1.3)
            pts = [(x + lean * t ** 1.8, 512 - h * (t - 0.18 * abs(lean) / 150 * t * t)) for t in np.linspace(0, 1, 9)]
            for k in range(8):
                t = k / 8
                shade = 0.78 + 0.34 * t
                w0, w1 = w * (1 - t ** 1.6), w * (1 - ((k + 1) / 8) ** 1.6)
                (x0, y0), (x1, y1) = pts[k], pts[k + 1]
                d.polygon([(x0 - w0, y0), (x0 + w0, y0), (x1 + w1, y1), (x1 - w1, y1)], fill=tuple(int(v) for v in np.clip(c * shade, 0, 255)) + (255,))
        spread_colour(im.resize((256, 256), Image.LANCZOS)).save(I + target + ".png", optimize=True)
    # Corrugated iron: light, so that the colours of the corners can change it
    n = 256
    x = np.arange(n)[None] / n
    wave = 0.5 + 0.5 * np.sin(x * 2 * math.pi * 12)
    rust = step(0.15, 0.6, noise(n, n, 14, 120) + 0.35 * noise(n, n, 3, 10))[..., None]
    tin = np.array([206, 212, 214]) * (0.62 + 0.38 * wave)[..., None] * (1 + 0.08 * noise(n, n, 3, 40))[..., None]
    tin = tin * (1 - 0.75 * rust) + np.array([150, 88, 52]) * (0.6 + 0.4 * wave)[..., None] * 0.75 * rust
    Image.fromarray(np.clip(tin, 0, 255).astype(np.uint8)).save(I + "tin.jpg", quality=88)
    # Mud wall, bamboo mat, tea leaves from above
    wall = np.array([224, 192, 158]) * (1 + 0.10 * noise(n, n, 20, 200) + 0.07 * noise(n, n, 2, 8))[..., None]
    wall[-46:] = wall[-46:] * 0.72
    Image.fromarray(np.clip(wall, 0, 255).astype(np.uint8)).save(I + "wall.jpg", quality=88)
    leaf = Image.open(I + "leaves.png")
    tea = Image.new("RGB", (512, 512), (44, 66, 26))
    for k in range(260):
        s = int(rng.uniform(70, 120))
        one = leaf.resize((s, s), Image.LANCZOS).rotate(rng.uniform(0, 360))
        shade = 0.45 + 0.75 * k / 260
        one = Image.merge("RGBA", [c.point(lambda v: min(255, int(v * shade))) for c in one.split()[:3]] + [one.split()[3]])
        px, py = int(rng.integers(512)), int(rng.integers(512))
        for ox in (0, -512):
            for oy in (0, -512):
                tea.paste(one, (px + ox, py + oy), one)
    tea.save(I + "tea.jpg", quality=88)
    straw = np.array([214, 178, 104]) * (1 + 0.28 * noise(n, n, 2, 6, 0.2) + 0.12 * noise(n, n, 20, 90))[..., None]
    Image.fromarray(np.clip(straw, 0, 255).astype(np.uint8)).save(I + "straw.jpg", quality=86)
    banners()


def banners():
    """Cloth over the road and boards beside it. All names are made up."""
    font = lambda s: ImageFont.truetype("../fonts/jupiteroid-bold.ttf", s)
    im = Image.new("RGB", (1024, 512), (0, 0, 0))
    d = ImageDraw.Draw(im)
    rows = [("START", (196, 74, 44), (252, 238, 206)), ("FINISH", (30, 104, 96), (252, 238, 206)), ("KADAMATI RALLY", (240, 190, 70), (70, 34, 24)), ("TEA  *  MUD  *  RICE", (62, 116, 62), (250, 240, 214))]
    for k, (text, back, ink) in enumerate(rows):
        d.rectangle([0, k * 128, 1024, k * 128 + 127], fill=back)
        for x in range(0, 1024, 32):                          # a hem of small triangles, as on painted boards
            d.polygon([(x, k * 128), (x + 32, k * 128), (x + 16, k * 128 + 14)], fill=ink)
            d.polygon([(x, k * 128 + 127), (x + 32, k * 128 + 127), (x + 16, k * 128 + 113)], fill=ink)
        d.text((512, k * 128 + 66), text.replace("*", "·"), font=font(78), fill=ink, anchor="mm")
    im.save(I + "banner.png", optimize=True)


# --- Plants ---------------------------------------------------------------------------------------

def card(m, material, centre, right, up, normal, uv=((0, 0), (1, 1)), color=(255, 255, 255)):
    c, r, u = (np.asarray(v, dtype=float) for v in (centre, right, up))
    (u0, v0), (u1, v1) = uv
    p = [c - r - u, c + r - u, c + r + u, c - r - u, c + r + u, c - r + u]
    n = np.asarray(normal, dtype=float)
    n = np.repeat((n / np.linalg.norm(n))[None], 6, 0) if n.ndim == 1 else n
    q = [(u0, v1), (u1, v1), (u1, v0), (u0, v1), (u1, v0), (u0, v0)]
    m.add(material, p, n, q, color)
    if material in ("blades", "rice"):                         # both sides, with the light from above on both
        m.add(material, p[::-1], n, q[::-1], color)


def crown(m, centre, size, count, card_size, r, dark=0.55, warm=0.0):
    """Leaves as pictures on a cloud. Their light is that of a round ball: soft and full."""
    centre, size = np.array(centre), np.array(size)
    golden = math.pi * (3 - math.sqrt(5))
    for k in range(count):
        y = 1 - 1.75 * (k + 0.5) / count
        q = math.sqrt(max(0, 1 - y * y))
        n = np.array([q * math.cos(golden * k), y, q * math.sin(golden * k)])
        at = centre + n * size * r.uniform(0.62, 0.95)
        look = n + r.normal(size=3) * 0.35
        look /= np.linalg.norm(look)
        right = np.cross([0, 1, 0.01], look)
        right /= np.linalg.norm(right)
        up = np.cross(look, right)
        a = r.uniform(-0.6, 0.6)
        right, up = right * math.cos(a) + up * math.sin(a), up * math.cos(a) - right * math.sin(a)
        s = card_size * r.uniform(0.8, 1.25)
        light = dark + (1 - dark) * np.clip((y + 0.8) / 1.6, 0, 1)
        c = np.array([255, 255, 255]) * light * r.uniform(0.86, 1.0)
        c = c * np.array([1, 1 - 0.22 * warm, 1 - 0.4 * warm]) if warm else c
        card(m, "leaves", at, right * s, up * s * 0.9, n + np.array([0, 0.35, 0]), color=c)


def branch(m, a, b, r0, r1, sides=7, color=(255, 255, 255)):
    a, b = np.array(a, dtype=float), np.array(b, dtype=float)
    d = b - a
    length = np.linalg.norm(d)
    pitch, yaw = math.degrees(math.acos(d[1] / length)), math.degrees(math.atan2(d[0], d[2]))
    lathe([(r0, 0), (r1, length)], sides, a, (pitch, yaw, 0), "bark", color, m, 80, (2, 0.5), caps=False)


def trees():
    """Sal trees of the forest: straight and tall. Rain trees of the open land: wide."""
    for name, seed, height, crown_size, bare in (("sal_a", 1, 11.5, (2.7, 3.4, 2.7), 0.45), ("sal_b", 2, 14.0, (2.9, 4.2, 2.9), 0.5), ("sal_c", 3, 8.5, (2.2, 2.7, 2.2), 0.4)):
        r, m = np.random.default_rng(seed), Mesh()
        x, z = r.uniform(-0.5, 0.5, 2)
        top = np.array([x, height * 0.86, z])
        middle = top * 0.5 + np.array([r.uniform(-0.25, 0.25), 0, 0])
        branch(m, (0, -0.4, 0), middle, 0.27, 0.19, 8)
        branch(m, middle, top, 0.19, 0.06, 7)
        for k in range(4):
            y = height * (bare + 0.09 * k)
            a = r.uniform(0, 6.28)
            branch(m, top * (y / top[1]), (math.cos(a) * 1.7, y + 1.3, math.sin(a) * 1.7), 0.07, 0.03, 5)
        crown(m, (x * 0.8, height - crown_size[1] * 0.85, z * 0.8), crown_size, 58, 1.05, r)
        write_glb(M + name + ".glb", m)
        print(name, m.triangles())
    r, m = np.random.default_rng(5), Mesh()
    branch(m, (0, -0.4, 0), (0.3, 3.2, 0), 0.52, 0.40, 10)
    for k in range(6):
        a = k * 1.05 + 0.3
        tip = (math.cos(a) * 4.4, 6.2 + r.uniform(-0.5, 0.8), math.sin(a) * 4.4)
        branch(m, (0.3, 3.1, 0), tip, 0.24, 0.07, 6)
        crown(m, (tip[0] * 0.95, tip[1] + 0.7, tip[2] * 0.95), (2.5, 1.25, 2.5), 22, 1.15, r, 0.6)
    crown(m, (0.2, 7.9, 0), (3.2, 1.3, 3.2), 26, 1.2, r, 0.7)
    write_glb(M + "rain_tree.glb", m)
    print("rain_tree", m.triangles())
    # Far away a tree is only two pictures of it
    r = np.random.default_rng(8)
    for name, count, size, s in (("bush_a", 15, (0.85, 0.65, 0.85), 0.55), ("bush_b", 22, (1.4, 0.95, 1.2), 0.68)):
        m = Mesh()
        crown(m, (0, size[1] * 0.75, 0), size, count, s, r, 0.45)
        write_glb(M + name + ".glb", m)


def palms():
    trunk, leaf = theirs("palm_trunk"), theirs("palm_frond")
    for name, seed, height, lean, leaves, long, thick in (("palm_a", 1, 8.5, 0.9, 15, 2.9, 3.0), ("palm_b", 2, 6.5, 1.5, 14, 2.8, 3.2), ("betel", 3, 10.5, 0.15, 10, 1.7, 1.9)):
        r, m = np.random.default_rng(seed), Mesh()
        p, n, uv = trunk
        q = p * np.array([thick, height, thick])
        q[:, 0] += (lean - 0.22 * thick * 0) * p[:, 1] ** 2 - 0.17 * thick * p[:, 1] ** 2
        q[:, 1] -= 0.3
        keep = np.zeros(len(p), bool)
        m.add("bark", q, smooth(q, 80), uv * np.array([1, 0.5]), (228, 222, 214))
        top = q[p[:, 1] > 0.98].mean(0)
        for k in range(leaves):
            a = 360 * k / leaves + r.uniform(-9, 9)
            down = -34 + 66 * (k % 3) / 2 + r.uniform(-8, 8)
            one = Mesh()
            lp, ln, luv = (v.copy() for v in leaf)
            lp = lp * np.array([1.15, 1, 1])
            lp[:, 1] -= 0.22 * lp[:, 2] ** 2                       # hangs a little
            up, light = np.repeat([[0, 1.0, 0]], len(lp), 0), np.array([255, 255, 255]) * r.uniform(0.75, 1)
            one.add("palm_leaf", lp, up, luv, light)
            one.add("palm_leaf", lp.reshape(-1, 3, 3)[:, ::-1].reshape(-1, 3), up, luv.reshape(-1, 3, 2)[:, ::-1].reshape(-1, 2), light * 0.8)
            m.merge(one, top + np.array([0, 0.05, 0]), (down, a, 0), long)
        if name != "betel":
            for k in range(6):
                a = k * 1.05
                ball(0.15, 1, material="bark", color=(120, 150, 70), smooth_angle=60, at=top + np.array([math.cos(a) * 0.24, -0.18, math.sin(a) * 0.24]), mesh=m)
        write_glb(M + name + ".glb", m)
        print(name, m.triangles())


def bamboo():
    r, m = np.random.default_rng(4), Mesh()
    for k in range(15):
        a, d = r.uniform(0, 6.28), r.uniform(0.1, 0.8)
        base = np.array([math.cos(a) * d, -0.2, math.sin(a) * d])
        out = np.array([math.cos(a), 0, math.sin(a)]) * r.uniform(0.8, 2.6)
        h = r.uniform(5.5, 8.5)
        way = [base + out * t ** 2 + np.array([0, h * (t - 0.12 * t * t), 0]) for t in (0, 0.33, 0.66, 1.0)]
        c = np.array([176, 186, 84]) * r.uniform(0.75, 1.05)
        for i in range(3):
            branch(m, way[i], way[i + 1], 0.055 - 0.012 * i, 0.043 - 0.012 * i, 5, c)
        for t in (0.55, 0.72, 0.86, 1.0):
            at = base + out * t ** 2 + np.array([0, h * (t - 0.12 * t * t), 0])
            n = np.array([out[0], 1.2, out[2]]) + r.normal(size=3) * 0.4
            n /= np.linalg.norm(n)
            right = np.cross(n, r.normal(size=3))
            right /= np.linalg.norm(right)
            card(m, "leaves", at, right * 0.95, np.cross(n, right) * 0.8, n + [0, 0.5, 0], color=np.array([240, 250, 200]) * r.uniform(0.7, 1))
    write_glb(M + "bamboo.glb", m)
    print("bamboo", m.triangles())


def tea():
    """Four rows of six metres: cut flat on top."""
    r, whole = np.random.default_rng(6), Mesh()
    for k in range(4):
        whole.merge(tea_row(r), (-3.3 + 2.2 * k, 0, 0))
    write_glb(M + "tea.glb", whole)
    print("tea", whole.triangles())


def tea_row(r):
    m = Mesh()
    z = np.linspace(-3, 3, 11)
    profile = [(-0.56, -0.12), (-0.60, 0.28), (-0.52, 0.60), (-0.30, 0.72), (0.0, 0.75), (0.30, 0.72), (0.52, 0.60), (0.60, 0.28), (0.56, -0.12)]
    g = np.array([[(x * (1 + 0.10 * math.sin(q * 5.2 + x)), y + (0.06 * math.sin(q * 5.2 + 1) + r.uniform(-0.035, 0.035)) * (y > 0.3), q) for x, y in profile] for q in z])
    way = np.array([0, 0.4, 0.73, 0.98, 1.28, 1.58, 1.83, 2.16, 2.56])
    uv = np.stack([np.broadcast_to(way / 2.2, g.shape[:2]), np.broadcast_to(z[:, None] / 2.2, g.shape[:2])], 2)
    light = np.clip(0.42 + 0.75 * g[..., 1:2], 0.35, 1) * np.array([236, 255, 200])
    m.grid("tea", g, uv, light, flip=True)
    for k, s in ((0, 1), (-1, -1)):                              # ends
        ring = g[k]
        c = ring.mean(0)
        for i in range(8):
            q = [ring[i], ring[i + 1], c]
            m.add("tea", q if s < 0 else q[::-1], None, [(0, 0), (0.2, 0), (0.1, 0.2)], (110, 130, 80))
    return m


def tufts():
    """Patches of grass: pictures of blades on crossed pairs. Rice stands in rows."""
    for name, count, size, h, seed in (("grass_a", 26, 1.9, 0.52, 1), ("grass_b", 20, 1.9, 0.78, 2)):
        r, m = np.random.default_rng(seed), Mesh()
        for k in range(count):
            x, z = r.uniform(-size, size, 2)
            hh = h * r.uniform(0.65, 1.2)
            a = r.uniform(0, 3.14)
            tint = np.array([255, 250 + r.uniform(-20, 5), 235]) * r.uniform(0.72, 1.0)
            for turn in (0, 1.57):
                right = np.array([math.cos(a + turn), 0, math.sin(a + turn)]) * hh * 0.72
                card(m, "blades", (x, hh / 2 - 0.05, z), right, (0, hh / 2, 0), (0, 1, 0), color=tint)
        write_glb(M + name + ".glb", m)
        print(name, m.triangles())
    r, m = np.random.default_rng(3), Mesh()
    for k in range(8):
        for along in (0, 1):
            if along and k % 2:
                continue
            q, hh, u = (k - 3.5) * 0.75 + r.uniform(-0.06, 0.06), 0.62 * r.uniform(0.9, 1.1), r.uniform(0, 1)
            right = (0, 0, 2.95) if along else (2.95, 0, 0)
            card(m, "rice", (q, hh / 2 - 0.05, 0) if along else (0, hh / 2 - 0.05, q), right, (0, hh / 2, 0), (0, 1, 0), ((u, 0), (u + 8, 1)), np.array([255, 255, 255]) * r.uniform(0.8, 1.0))
    write_glb(M + "rice_plants.glb", m)
    print("rice", m.triangles())


def rocks():
    p, n, uv = theirs("rock")
    r = np.random.default_rng(3)
    for name, s in (("rock_a", (1, 0.85, 1)), ("rock_b", (0.75, 1.25, 0.8))):
        q = p * np.array(s)
        u, index = np.unique(np.round(q, 3), axis=0, return_inverse=True)
        q = q + r.normal(size=(len(u), 3))[index.reshape(-1)] * 0.05
        m = Mesh().add("rock", q, smooth(q, 28), q[:, [0, 1]] * 0.4 + q[:, [2, 2]] * 0.3, np.clip(170 + 60 * q[:, 1:2], 110, 235) * np.array([1.0, 0.95, 0.88]))
        write_glb(M + name + ".glb", m)


# --- Built things ----------------------------------------------------------------------------------

def built():
    # Barrier: a red and white plank on two posts, 3 metres
    m = Mesh()
    box((2.9, 0.34, 0.05), (0, 0.62, 0), material="barrier", mesh=m)
    for x in (-1.1, 1.1):
        cylinder(0.055, 1.05, 8, (x, -0.2, -0.06), material="wood", color=(200, 180, 150), mesh=m)
    write_glb(M + "barrier.glb", m)
    # Arrow board for a sharp bend. The arrows point to the right; turned over they point to the left
    for name, u in (("arrows_right", (0, 1)), ("arrows_left", (1, 0))):
        m = Mesh()
        card(m, "chevron", (0, 1.25, 0.03), (0.85, 0, 0), (0, 0.40, 0), (0, 0, 1), ((u[0], 0), (u[1], 1)))
        box((1.76, 0.86, 0.04), (0, 1.25, 0), material="wood", color=(70, 60, 50), mesh=m)
        for x in (-0.6, 0.6):
            cylinder(0.04, 1.5, 7, (x, -0.3, -0.04), material="wood", color=(170, 150, 124), mesh=m)
        write_glb(M + name + ".glb", m)
    # Gate over the road, two rows of the picture `banner` on it
    for name, row in (("gate_start", 0), ("gate_finish", 1), ("gate_check", 3)):
        m = Mesh()
        for x in (-5.6, 5.6):
            for z in (-0.35, 0.35):
                cylinder(0.075, 6.3, 8, (x, -0.4, z), material="wood", color=(196, 176, 112), mesh=m)
                cylinder(0.075, 6.3, 8, (x * 1.09, -0.4, z), material="wood", color=(184, 164, 104), mesh=m)
            for y in (1.2, 2.6, 4.0, 5.4):
                box((0.62, 0.06, 0.85), (x * 1.045, y, 0), material="wood", color=(160, 136, 84), mesh=m)
        for z, turn in ((0.42, 0), (-0.42, 180)):
            one = Mesh()
            top = 1.25 if row < 2 else 1.0
            card(one, "banner", (0, 4.95, 0), (5.6, 0, 0), (0, top / 2 + 0.1, 0), (0, 0, 1), ((0, row / 4 + 0.002), (1, row / 4 + 0.248)))
            if row < 2:
                card(one, "banner", (0, 5.95, 0), (2.9, 0, 0), (0, 0.33, 0), (0, 0, 1), ((0, 0.502), (1, 0.748)))
            m.merge(one, (0, 0, z), (0, turn, 0))
        for y in (4.25, 5.62):
            for z in (-0.35, 0.35):
                cylinder(0.05, 11.6, 7, (-5.8, y, z), (0, 0, -90), material="wood", color=(196, 176, 112), mesh=m)
        write_glb(M + name + ".glb", m)
    # Coloured flags on a string between two bamboo poles, 8 metres
    m = Mesh()
    colours = [(226, 74, 56), (244, 196, 72), (56, 136, 100), (244, 238, 224), (52, 116, 158), (232, 126, 52)]
    for x in (-4, 4):
        cylinder(0.04, 3.4, 6, (x, -0.3, 0), material="wood", color=(196, 176, 112), mesh=m)
    line = lambda x: 3.0 - 0.55 * (1 - (x / 4) ** 2)
    for k in range(22):
        x = -3.85 + 0.367 * k
        p = [(x - 0.13, line(x - 0.13), 0), (x, line(x) - 0.34, 0.03 * math.sin(k)), (x + 0.13, line(x + 0.13), 0)]
        m.add("cloth", p, None, None, colours[k % 6])
    write_glb(M + "flags.glb", m)
    # Checkpoint flag
    m = Mesh()
    cylinder(0.035, 2.9, 7, (0, -0.3, 0), material="wood", color=(230, 226, 214), mesh=m)
    g = [[(0.85 * u, 2.5 - 0.62 * v, 0.07 * math.sin(u * 5)) for u in np.linspace(0, 1, 7)] for v in (0, 1)]
    m.grid("cloth", g, None, (236, 120, 44), flip=True)
    write_glb(M + "flag.glb", m)
    # Straw: a bale, and the tall round stack of the farms
    m = Mesh()
    lathe([(0.0, -0.6), (0.62, -0.58), (0.66, -0.5), (0.66, 0.5), (0.62, 0.58), (0.0, 0.6)], 16, (0, 0.62, 0), (0, 0, 90), "straw", mesh=m, uv=(3, 0.8), caps=False)
    write_glb(M + "bale.glb", m)
    m = Mesh()
    lathe([(1.5, -0.2), (1.75, 0.6), (1.8, 1.5), (1.35, 2.5), (0.6, 3.4), (0.05, 3.9)], 14, material="straw", mesh=m, uv=(4, 0.5), caps=False)
    cylinder(0.05, 4.4, 6, material="wood", color=(180, 160, 110), mesh=m)
    write_glb(M + "haystack.glb", m)
    houses()
    tyre_track()
    people()
    # White wall of the small bridge, 7 metres
    m = Mesh()
    box((0.32, 0.85, 7.0), (0, 0.25, 0), material="wall", color=(255, 250, 240), uv=2, mesh=m)
    box((0.42, 0.10, 7.2), (0, 0.72, 0), material="wall", color=(236, 226, 214), uv=2, mesh=m)
    write_glb(M + "parapet.glb", m)
    # Fence of split bamboo, 4 metres
    m = Mesh()
    for k in range(13):
        box((0.045, 1.0 + 0.12 * math.sin(k * 2.1), 0.025), (-1.95 + 0.325 * k, 0.42, 0), (0, 0, 3 * math.sin(k * 5)), "wood", (196, 172, 112), mesh=m)
    for y in (0.35, 0.72):
        box((4.0, 0.05, 0.03), (0, y, 0.03), material="wood", color=(176, 150, 96), mesh=m)
    write_glb(M + "fence.glb", m)
    # A white bird: egrets stand in the rice and fly up. Wings as two nodes would need an animation; three shapes do it
    m = Mesh()
    ball(0.12, 1, material="cloth", color=(250, 250, 246), smooth_angle=60, scale=(0.8, 0.75, 2.1), mesh=m)
    m.add("cloth", [(0, 0.02, -0.14), (0.62, 0.16, 0.05), (0.05, 0.02, 0.14), (0, 0.02, -0.14), (-0.05, 0.02, 0.14), (-0.62, 0.16, 0.05)], None, None, (250, 250, 246))
    write_glb(M + "egret.glb", m)


def tyre_track():
    """One metre of it, bent a little at the ends so that it lies on the ground."""
    m = Mesh()
    z = np.array([-0.5, 0.0, 0.5])
    m.grid("track", [[(x, 0, q) for x in (-0.13, 0.13)] for q in z], [[(u, 0.5 - q) for u in (0, 1)] for q in z], n=np.broadcast_to([0, 1.0, 0], (3, 2, 3)), flip=True)
    write_glb(M + "track.glb", m)


def houses():
    """Mud walls, a roof of corrugated iron, a veranda on bamboo."""
    for name, wall, roof, w, d in (("house_a", (255, 236, 214), (150, 172, 190), 7.0, 4.4), ("house_b", (176, 214, 206), (232, 226, 220), 5.6, 4.2), ("house_c", (248, 206, 130), (204, 134, 112), 8.4, 4.6)):
        m = Mesh()
        box((w + 0.9, 0.45, d + 2.2), (0, 0.02, 0.5), material="wall", color=(196, 160, 130), uv=3, mesh=m)
        box((w, 2.5, d), (0, 1.45, 0), material="wall", color=wall, uv=2.6, mesh=m)
        ridge, eave, over = 4.3, 2.45, 0.55
        for x in (-w / 2, w / 2):                                 # gables
            p = [(x, 2.69, d / 2), (x, 2.69, -d / 2), (x, ridge - 0.1, 0)]
            m.add("wall", p if x > 0 else p[::-1], None, [(0, 0), (1.6, 0), (0.8, -0.6)], wall)
        half = w / 2 + over
        for z0, y0, side in ((d / 2 + 1.55, eave - 0.35, 1), (-d / 2 - 0.55, eave, -1)):
            p = np.array([(-half, ridge, 0), (half, ridge, 0), (half, y0, z0), (-half, y0, z0)])
            length = np.linalg.norm(p[2] - p[1])
            uv = [(0, 0), (half / 1.1, 0), (half / 1.1, length / 2.4), (0, length / 2.4)]
            k = [0, 3, 2, 0, 2, 1] if side > 0 else [0, 1, 2, 0, 2, 3]
            m.add("tin", p[k], None, np.array(uv)[k], roof)
            k = k[::-1]
            m.add("tin", p[k] - np.array([0, 0.05, 0]), None, np.array(uv)[k], np.array(roof) * 0.45)
        for x in np.linspace(-half + 0.35, half - 0.35, 4):
            cylinder(0.06, 2.1, 7, (x, 0.2, d / 2 + 1.35), material="wood", color=(190, 170, 112), mesh=m)
        z = d / 2 + 0.02
        box((0.95, 1.95, 0.06), (0, 1.22, z), material="wood", color=(92, 60, 40), mesh=m)
        for x in (-w * 0.32, w * 0.32):
            box((0.95, 0.85, 0.06), (x, 1.62, z), material="wood", color=(60, 104, 96), mesh=m)
            box((0.80, 0.70, 0.02), (x, 1.62, z + 0.03), material="dark", mesh=m)
        write_glb(M + name + ".glb", m)
        print(name, m.triangles())
    # Tea stall beside the finish
    m = Mesh()
    box((3.2, 0.9, 0.9), (0, 0.45, 0.4), material="wood", color=(150, 104, 66), mesh=m)
    for x in (-1.6, 1.6):
        for z in (-1.0, 1.0):
            cylinder(0.05, 2.5, 6, (x, 0, z), material="wood", color=(190, 170, 112), mesh=m)
    p = np.array([(-1.9, 2.75, -1.3), (1.9, 2.75, -1.3), (1.9, 2.25, 1.5), (-1.9, 2.25, 1.5)])
    m.add("tin", p[[0, 3, 2, 0, 2, 1]], None, [(0, 0), (0, 1.2), (3.4, 1.2), (0, 0), (3.4, 1.2), (3.4, 0)], (210, 90, 70))
    m.add("tin", (p - [0, 0.04, 0])[[0, 2, 3, 0, 1, 2]], None, [(0, 0), (3.4, 1.2), (0, 1.2), (0, 0), (3.4, 0), (3.4, 1.2)], (90, 60, 50))
    for k, c in enumerate(((210, 60, 50), (240, 190, 70), (60, 130, 90), (230, 226, 214))):
        cylinder(0.09, 0.24, 10, (-1.2 + 0.4 * k, 0.9, 0.55), material="cloth", color=c, mesh=m)
    cylinder(0.17, 0.28, 12, (0.9, 0.9, 0.4), top=0.12, material="metal", mesh=m)
    write_glb(M + "tea_stall.glb", m)


def people():
    """Those who watch: simple figures, some with an umbrella. They stand behind trees and barriers."""
    skin = [(140, 94, 66), (166, 114, 82), (118, 78, 56)]
    looks = [((206, 66, 60), (60, 60, 70), None), ((236, 232, 222), (70, 110, 150), None), ((52, 128, 104), (52, 128, 104), (220, 170, 60)), ((232, 170, 60), (150, 60, 110), None),
             ((90, 100, 170), (220, 214, 200), (30, 32, 40)), ((214, 100, 140), (214, 100, 140), None)]
    for k, (shirt, lower, umbrella) in enumerate(looks):
        m = Mesh()
        c, arm = skin[k % 3], (k % 2) * 1.0
        lathe([(0.17, 0.0), (0.20, 0.45), (0.16, 0.86)], 9, material="cloth", color=lower, mesh=m, caps=False, uv=(0, 0))      # a lungi or a sari
        lathe([(0.17, 0.82), (0.20, 1.08), (0.21, 1.30), (0.10, 1.44), (0.06, 1.47)], 9, material="cloth", color=shirt, mesh=m, caps=False, uv=(0, 0))
        cylinder(0.055, 0.12, 7, (0, 1.42, 0), material="cloth", color=c, mesh=m, uv=(0, 0))
        ball(0.115, 2, material="cloth", color=c, smooth_angle=60, scale=(0.9, 1.12, 1), at=(0, 1.62, 0), mesh=m)
        ball(0.122, 2, material="cloth", color=(28, 22, 20), smooth_angle=60, scale=(0.95, 0.9, 1), at=(0, 1.665, -0.025), mesh=m)
        for side in (1, -1):
            up = arm if side > 0 else 0
            lathe([(0.055, 0), (0.045, 0.30)], 6, (0.22 * side, 1.33, 0), (0, 0, (-155 if up == 0 else -25) * side), "cloth", shirt, m, caps=False, uv=(0, 0))
            bottom = (0.22 + 0.127) * side, 1.33 + (-0.272 if up == 0 else 0.272), 0
            lathe([(0.042, 0), (0.035, 0.30)], 6, bottom, (0, 0, (-178 if up == 0 else -5) * side), "cloth", c, m, caps=False, uv=(0, 0))
            box((0.09, 0.05, 0.2), (0.085 * side, 0.02, 0.04), material="cloth", color=c, mesh=m)
        if umbrella:
            cylinder(0.012, 1.0, 5, (0.37, 1.25, 0.02), material="cloth", color=(60, 60, 64), mesh=m, uv=(0, 0))
            lathe([(0.62, 2.0), (0.5, 2.12), (0.28, 2.22), (0.0, 2.27)], 10, (0.37, 0, 0), material="cloth", color=umbrella, mesh=m, caps=False, uv=(0, 0))
            lathe([(0.0, 2.25), (0.28, 2.20), (0.5, 2.10), (0.62, 1.98)], 10, (0.37, 0, 0), material="cloth", color=np.array(umbrella) * 0.5, mesh=m, caps=False, uv=(0, 0))
        write_glb(M + f"person_{k + 1}.glb", m)


if __name__ == "__main__":
    pictures()
    trees()
    palms()
    bamboo()
    tea()
    tufts()
    rocks()
    built()
