"""Writes the models of the land and of the road, and `scripts/stage.lua` with what the game must know about them."""
import json
import os

import numpy as np

import land
import road
from kit import Mesh, write_glb

MODELS = "../models/"
TILE, CELL = 60.0, 3.0


def tiles():
    """The land in squares of 60 metres. Under the road it lies a little lower: there the road has its own surface."""
    nx, nz = int((land.PLUS_X - land.MINUS_X) / CELL) + 1, int((land.PLUS_Z - land.MINUS_Z) / CELL) + 1
    x, z = np.meshgrid(land.MINUS_X + np.arange(nx) * CELL, land.MINUS_Z + np.arange(nz) * CELL)
    side, s = land.nearest(x, z)
    h = land.height(x, z, side, s)
    gz, gx = np.gradient(h, CELL)
    n = np.stack([-gx, np.ones_like(h), -gz], 2)
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    c = land.surface(x, z, side, s, h, np.hypot(gx, gz))
    d = np.abs(side)
    h = h - 0.3 * land.step(6.4, 4.2, d)
    k = int(TILE / CELL)
    out = []
    for j in range(0, nz - 1, k):
        for i in range(0, nx - 1, k):
            part = np.s_[j:j + k + 1, i:i + k + 1]
            near = d[part].min()
            if near > 135:
                continue
            by = np.s_[::2, ::2] if near > 85 else np.s_[:, :]
            px, pz, ph, pn, pc = x[part][by], z[part][by], h[part][by], n[part][by], c[part][by]
            cx, cz = x[j, i] + TILE / 2, z[j, i] + TILE / 2
            p = np.stack([px - cx, ph, pz - cz], 2)
            # A skirt around the tile, so that no gap shows between two of them.
            def framed(a, down=0.0):
                a = np.pad(a, ((1, 1), (1, 1), (0, 0)), mode="edge")
                if down:
                    a[[0, -1], :, 1] -= down
                    a[1:-1, [0, -1], 1] -= down
                return a
            p, pn, pc = framed(p, 0.8), framed(pn), framed(pc)
            uv = (p[..., [0, 2]] + 30) / 7.5
            m = Mesh().grid("land", p, uv, pc, pn, flip=True)
            name = f"land_{len(out):03d}"
            write_glb(MODELS + name + ".glb", m)
            out.append(dict(name=name, x=cx, z=cz, near=float(near), triangles=m.triangles()))
    return out


ACROSS = np.array([-7.6, -6.3, -5.1, -4.3, -3.1, -2.0, -1.0, 0, 1.0, 2.0, 3.1, 4.3, 5.1, 6.3, 7.6])


def road_surface(s):
    """Points across the road at the metres `s`: rows x 15 x 3, and the colour."""
    i = np.interp(s, land.S, np.arange(len(land.S)))
    def at(column):
        return np.interp(i, np.arange(len(land.S)), column)
    x, y, z, yaw = at(land.X), at(land.Y), at(land.Z), np.interp(i, np.arange(len(land.S)), land.YAW)
    q = np.broadcast_to(ACROSS, (len(s), len(ACROSS)))              # positive: to the right
    px, pz = x[:, None] + np.cos(yaw)[:, None] * q, z[:, None] - np.sin(yaw)[:, None] * q
    d = np.abs(q)
    curve = at(land.P[:, 5])[:, None]
    bank = np.clip(curve * 1.6, -0.05, 0.05) * q * land.step(6, 3, d)  # bends lean inwards a little
    rough = (land.fbm(px * 0.33 + 9, pz * 0.33, 3) - 0.5) * 0.16 + (land.fbm(px * 0.95, pz * 0.95 + 4, 2) - 0.5) * 0.06
    muddy = land.step(road.MUD[0] - 6, road.MUD[0] + 12, s) * land.step(road.MUD[1] + 10, road.MUD[1] - 10, s)
    rough = rough * (0.75 + 0.75 * muddy)[:, None]
    h = y[:, None] + 0.05 * (1 - (d / 4.3) ** 2) * (d < 4.3) + bank + rough * land.step(7, 5, d)
    h = h - (0.03 + 0.05 * muddy)[:, None] * np.exp(-((d - 1.5) / 0.7) ** 2)
    side = d > 4.4
    h[side] = (land.height(px, pz)[side] + 0.05 * (d[side] < 6.4) - 0.45 * (d[side] > 7))
    return np.stack([px, h, pz], 2), muddy


def road_parts():
    out = []
    length = 45.0
    total = land.S[-1]
    s0 = 0.0
    while s0 < total - 1:
        s1 = min(s0 + length, total)
        if total - s1 < 12:
            s1 = total
        # The picture changes from dry to muddy exactly between two parts.
        for border in road.MUD:
            if s0 + 5 < border < s1:
                s1 = border
        s = np.linspace(s0, s1, int(round((s1 - s0) / 1.25)) + 1)
        p, muddy = road_surface(s)
        more, _ = road_surface(np.array([s[0] - 1.25, s[-1] + 1.25]).clip(0, total))
        around = np.concatenate([more[:1], p, more[1:]])
        n = np.cross(np.gradient(around, axis=1), np.gradient(around, axis=0))
        n = n / np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
        n = -n if n[..., 1].mean() < 0 else n
        n = n[1:-1]
        gx, gz = -n[..., 0] / n[..., 1], -n[..., 2] / n[..., 1]
        side, along = land.nearest(p[..., 0], p[..., 2])
        grass = land.surface(p[..., 0], p[..., 2], side, along, p[..., 1], np.zeros_like(gx))
        d = np.abs(ACROSS)
        wet = land.step(road.FORD[0] - 16, road.FORD[0] - 4, s) * land.step(road.FORD[1] + 16, road.FORD[1] + 4, s)
        patch = land.fbm(p[..., 0] * 0.03, p[..., 2] * 0.03 + 11, 3)[..., None]
        is_mud = road.MUD[0] <= (s0 + s1) / 2 < road.MUD[1]
        if is_mud:
            tint = np.array([250, 246, 240]) * (0.8 + 0.3 * patch)
        else:                                                        # dry; darker where the mud begins
            tint = (np.array([255, 238, 214]) * (1 - patch) + np.array([236, 214, 200]) * patch) * (1 - 0.42 * muddy - 0.35 * wet)[:, None, None]
        edge = land.step(4.2, 5.2, np.broadcast_to(d, gx.shape))[..., None]
        color = np.clip(tint * (1 - edge) + grass * edge, 0, 255)
        cx, cy, cz = p[..., 0].mean(), 0.0, p[..., 2].mean()
        uv = np.stack([np.broadcast_to(ACROSS / 15 + 0.5, gx.shape), np.broadcast_to(-(s[:, None] - s0 + s0 % 30) / 30, gx.shape)], 2)
        name = f"road_{len(out):03d}"
        m = Mesh().grid("road_mud" if is_mud else "road_dry", p - np.array([cx, cy, cz]), uv, color, n)
        write_glb(MODELS + name + ".glb", m)
        out.append(dict(name=name, x=float(cx), z=float(cz), mud=bool(is_mud), s=(s0 + s1) / 2, triangles=m.triangles()))
        s0 = s1
    return out


def water():
    """The stream and the rice fields, and the far hills."""
    way = land.STREAM
    d = np.gradient(way, axis=0)
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    across = np.array([-26, -9, 0, 9, 26.0])                     # the land covers its edges, also where the road goes through
    p = np.stack([way[:, None, 0] - d[:, None, 1] * across, np.full((len(way), 5), land.WATER), way[:, None, 1] + d[:, None, 0] * across], 2)
    uv = np.stack([np.broadcast_to(across / 6, p.shape[:2]), np.broadcast_to(np.arange(len(way))[:, None] * 2 / 6.0, p.shape[:2])], 2)
    write_glb(MODELS + "stream.glb", Mesh().grid("water", p, uv, n=np.broadcast_to([0, 1.0, 0], p.shape), flip=False))


def far_hills():
    """What the player sees behind the land: a wide ring with hills that rise to the sides."""
    x = np.arange(-1500, 1501, 50.0)
    z = np.arange(-2400, 2401, 50.0)
    gx, gz = np.meshgrid(x, z)
    side, s = land.nearest(gx, gz)
    d = np.abs(side)
    middle = np.interp(s, land.S, land.Y)
    ridge = land.fbm(gx * 0.0030 + 3, gz * 0.0030 + 5, 5)
    h = middle * land.step(500, 100, d) + land.step(110, 700, d) * (ridge ** 1.6) * 330 + land.step(60, 160, d) * 7
    h = h - 16 * land.step(190, 120, d)
    gy, gxx = np.gradient(h, 50.0)
    n = np.stack([-gxx, np.ones_like(h), -gy], 2)
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    patch = land.fbm(gx * 0.012, gz * 0.012, 4)[..., None]
    c = np.array([92, 122, 74]) * (1 - patch) + np.array([150, 160, 104]) * patch
    m = Mesh().grid("far", np.stack([gx, h, gz], 2), np.stack([gx, gz], 2) / 40, c, n, flip=True)
    write_glb(MODELS + "far_hills.glb", m)
    return m.triangles()


if __name__ == "__main__":
    for f in os.listdir(MODELS):
        if f.startswith(("land_", "road_")):
            os.remove(MODELS + f)
    result = dict(land=tiles(), road=road_parts())
    water()
    result["far"] = far_hills()
    with open("land.json", "w") as f:
        json.dump(result, f)
    print(len(result["land"]), "tiles", sum(t["triangles"] for t in result["land"]), "triangles;", len(result["road"]), "parts of the road",
          sum(t["triangles"] for t in result["road"]))
