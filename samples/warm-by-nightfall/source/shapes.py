"""Small geometry kit: coloured, faceted shapes, a tree of nodes, and a writer for .glb files.

Everything is in the axes of the engine: metres, y up, forward is -z. Colours are sRGB from 0 to 255.
"""
import json
import math
import struct

import numpy as np


def rot(x=0.0, y=0.0, z=0.0):
    """R = Ry * Rx * Rz in degrees, as in the engine."""
    x, y, z = (math.radians(v) for v in (x, y, z))
    cx, sx, cy, sy, cz, sz = math.cos(x), math.sin(x), math.cos(y), math.sin(y), math.cos(z), math.sin(z)
    rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return ry @ rx @ rz


def quat(x=0.0, y=0.0, z=0.0):
    def one(axis, degrees):
        a = math.radians(degrees) / 2
        q = [0.0, 0.0, 0.0, math.cos(a)]
        q[axis] = math.sin(a)
        return q

    def mul(a, b):
        ax, ay, az, aw = a
        bx, by, bz, bw = b
        return [aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
                aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz]

    return mul(mul(one(1, y), one(0, x)), one(2, z))


def linear(c):
    c = np.asarray(c, dtype=float) / 255
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


class Mesh:
    """Triangles with one colour for each corner, sorted by material."""

    def __init__(self):
        self.parts = {}

    def add(self, material, points, colors):
        p, c = self.parts.setdefault(material, ([], []))
        points = np.asarray(points, dtype=float).reshape(-1, 3)
        colors = np.asarray(colors, dtype=float)
        if colors.ndim == 1:
            colors = np.repeat(colors[None, :], len(points), 0)
        p.append(points)
        c.append(colors)
        return self

    def merge(self, other, at=(0, 0, 0), turn=(0, 0, 0), scale=1.0):
        r, s = rot(*turn), np.asarray(scale, dtype=float)
        flip = np.prod(np.broadcast_to(s, 3)) < 0
        for material, (p, c) in other.parts.items():
            points = (np.concatenate(p) * s) @ r.T + np.asarray(at, dtype=float)
            colors = np.concatenate(c)
            if flip:
                points = points.reshape(-1, 3, 3)[:, ::-1].reshape(-1, 3)
                colors = colors.reshape(-1, 3, 3)[:, ::-1].reshape(-1, 3)
            self.add(material, points, colors)
        return self

    def shade(self, low, high, dark=0.6):
        """Darker towards the bottom, as if less sky reached it."""
        for p, c in self.parts.values():
            for i in range(len(p)):
                t = np.clip((p[i][:, 1] - low) / (high - low), 0, 1)
                c[i] = c[i] * (dark + (1 - dark) * t)[:, None]
        return self

    def tint(self, amount, seed=1):
        """A slightly different brightness for each triangle, so that large faces look alive."""
        rng = np.random.default_rng(seed)
        for p, c in self.parts.values():
            for i in range(len(p)):
                f = 1 + rng.uniform(-amount, amount, len(p[i]) // 3)
                c[i] = np.clip(c[i] * np.repeat(f, 3)[:, None], 0, 255)
        return self


def quad(a, b, c, d):
    return [a, b, c, a, c, d]


def box(size, color, at=(0, 0, 0), turn=(0, 0, 0), material="paint", top=None, taper=1.0, mesh=None):
    """`top` is another colour for the upper face, `taper` the size of the upper face relative to the lower one."""
    x, y, z = (v / 2 for v in size)
    t = taper
    v = [(-x, -y, z), (x, -y, z), (x, -y, -z), (-x, -y, -z),
         (-x * t, y, z * t), (x * t, y, z * t), (x * t, y, -z * t), (-x * t, y, -z * t)]
    faces = [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (3, 2, 1, 0)]
    m = Mesh()
    for f in faces:
        m.add(material, quad(*[v[i] for i in f]), color)
    m.add(material, quad(v[4], v[5], v[6], v[7]), top or color)
    return (mesh if mesh is not None else Mesh()).merge(m, at, turn)


def lathe(profile, color, sides=10, at=(0, 0, 0), turn=(0, 0, 0), material="paint", mesh=None, start=0.0, wobble=0, seed=0,
          stretch=(1, 1)):
    """Turns a list of (radius, height[, colour]) from the bottom to the top about the y axis."""
    rng = np.random.default_rng(seed)
    rings = []
    for entry in profile:
        r, y = entry[0], entry[1]
        ring = []
        for i in range(sides):
            a = 2 * math.pi * (i + start) / sides
            rr = r * (1 + (rng.uniform(-wobble, wobble) if wobble else 0))
            ring.append((rr * math.sin(a) * stretch[0], y, rr * math.cos(a) * stretch[1]))
        rings.append(ring)
    m = Mesh()
    for k in range(len(rings) - 1):
        lo, hi = rings[k], rings[k + 1]
        c = profile[k + 1][2] if len(profile[k + 1]) > 2 else color
        for i in range(sides):
            j = (i + 1) % sides
            if profile[k + 1][0] <= 1e-6:
                m.add(material, [lo[i], lo[j], hi[i]], c)
            elif profile[k][0] <= 1e-6:
                m.add(material, [lo[i], hi[j], hi[i]], c)
            else:
                m.add(material, quad(lo[i], lo[j], hi[j], hi[i]), c)
    for k, up in ((0, False), (len(rings) - 1, True)):
        if profile[k][0] > 1e-6:
            centre = (0, profile[k][1], 0)
            c = profile[k][2] if len(profile[k]) > 2 else color
            for i in range(sides):
                j = (i + 1) % sides
                m.add(material, [centre, rings[k][i], rings[k][j]] if up else [centre, rings[k][j], rings[k][i]], c)
    return (mesh if mesh is not None else Mesh()).merge(m, at, turn)


def cylinder(radius, height, color, sides=10, at=(0, 0, 0), turn=(0, 0, 0), material="paint", mesh=None, top=None, start=0.0):
    """Stands on `at`."""
    return lathe([(radius, 0), (top if top is not None else radius, height)], color, sides, at, turn, material, mesh, start)


def ball(radius, color, at=(0, 0, 0), material="paint", mesh=None, detail=1, scale=(1, 1, 1), wobble=0.0, seed=0, turn=(0, 0, 0)):
    """An icosahedron, divided `detail` times."""
    g = (1 + 5 ** 0.5) / 2
    v = np.array([(-1, g, 0), (1, g, 0), (-1, -g, 0), (1, -g, 0), (0, -1, g), (0, 1, g), (0, -1, -g), (0, 1, -g),
                  (g, 0, -1), (g, 0, 1), (-g, 0, -1), (-g, 0, 1)], dtype=float)
    f = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8),
         (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    tri = v[np.array(f)]
    tri /= np.linalg.norm(tri, axis=2, keepdims=True)
    for _ in range(detail):
        a, b, c = tri[:, 0], tri[:, 1], tri[:, 2]
        ab, bc, ca = a + b, b + c, c + a
        tri = np.concatenate([np.stack(t, 1) for t in ((a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca))])
        tri /= np.linalg.norm(tri, axis=2, keepdims=True)
    points = tri.reshape(-1, 3)
    if wobble:
        keys = np.round(points, 4)
        unique, index = np.unique(keys, axis=0, return_inverse=True)
        rng = np.random.default_rng(seed)
        points = points * (1 + rng.uniform(-wobble, wobble, len(unique)))[index.reshape(-1)][:, None]
    m = Mesh().add(material, points * radius * np.asarray(scale), color)
    return (mesh if mesh is not None else Mesh()).merge(m, at, turn)


class Node:
    def __init__(self, name, mesh=None, at=(0, 0, 0), turn=(0, 0, 0), children=()):
        self.name, self.mesh, self.at, self.turn, self.children = name, mesh, at, turn, list(children)

    def add(self, *children):
        self.children += children
        return self


# How each material reflects light. Colours come from the corners.
MATERIALS = {
    "paint": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 0.85}},
    "snow": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 0.7}},
    "metal": {"pbrMetallicRoughness": {"metallicFactor": 0.75, "roughnessFactor": 0.42}},
    "foam": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 0.6}},
    "ice": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 0.12}},
    "gloss": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 0.2}},
    "fire": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 1.0}, "emissiveFactor": [1.0, 0.26, 0.03],
             "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 3.0}}},
    "flame": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 1.0}, "emissiveFactor": [1.0, 0.50, 0.10],
              "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 4.5}}},
    "tongue": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 1.0}, "emissiveFactor": [1.0, 0.17, 0.015],
               "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 1.3}}},
    "heart": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 1.0}, "emissiveFactor": [1.0, 0.44, 0.07],
              "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 2.4}}},
    "lamp": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 0.5}, "emissiveFactor": [0.35, 0.7, 1.0],
             "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 4.0}}},
    "window": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 0.15}},
    "mirror": {"pbrMetallicRoughness": {"metallicFactor": 1.0, "roughnessFactor": 0.08}},
    **{"aurora_" + name: {"pbrMetallicRoughness": {"baseColorFactor": [0, 0, 0, 1], "metallicFactor": 0.0, "roughnessFactor": 1.0},
                          "emissiveFactor": color, "alphaMode": "BLEND", "doubleSided": True,
                          "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 3.2}}}
       for name, color in (("green", [0.05, 1.0, 0.42]), ("blue", [0.06, 0.5, 1.0]), ("violet", [0.30, 0.16, 1.0]))},
    "star": {"pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 1.0}, "emissiveFactor": [0.8, 0.88, 1.0],
             "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 5.0}}},
}


def write_glb(path, roots, animations=None):
    """animations: {name: {node: {"rotation" | "translation" | "scale": [(time, (x, y, z)), ...]}}}; rotations in degrees."""
    binary, views, accessors, meshes, nodes, used = bytearray(), [], [], [], [], []

    def accessor(array, component, kind, normalized=False, bounds=False, target=None):
        while len(binary) % 4:
            binary.append(0)
        view = {"buffer": 0, "byteOffset": len(binary), "byteLength": array.nbytes}
        if target:
            view["target"] = target
        views.append(view)
        binary.extend(array.tobytes())
        entry = {"bufferView": len(views) - 1, "componentType": component, "count": len(array), "type": kind}
        if normalized:
            entry["normalized"] = True
        if bounds:
            entry["min"] = np.atleast_1d(array.min(0)).tolist()
            entry["max"] = np.atleast_1d(array.max(0)).tolist()
        accessors.append(entry)
        return len(accessors) - 1

    def mesh_index(mesh, name):
        primitives = []
        for material, (p, c) in mesh.parts.items():
            if material not in used:
                used.append(material)
            points = np.concatenate(p).astype("<f4")
            tri = points.reshape(-1, 3, 3)
            size = np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1)
            keep = np.repeat(size > 1e-9, 3)
            points = points[keep]
            colors = np.clip(np.concatenate(c)[keep], 0, 255)
            alpha = colors[:, 3:] / 255 if colors.shape[1] == 4 else np.ones((len(colors), 1))
            rgba = np.concatenate([linear(colors[:, :3]), alpha], 1)
            rgba = np.round(rgba * 65535).astype("<u2")
            primitives.append({"attributes": {"POSITION": accessor(points, 5126, "VEC3", bounds=True, target=34962),
                                              "COLOR_0": accessor(rgba, 5123, "VEC4", True, target=34962)},
                               "material": used.index(material)})
        meshes.append({"name": name, "primitives": primitives})
        return len(meshes) - 1

    names = {}

    def visit(node):
        index = len(nodes)
        entry = {"name": node.name}
        nodes.append(entry)
        names[node.name] = index
        if any(node.at):
            entry["translation"] = [float(v) for v in node.at]
        if any(node.turn):
            entry["rotation"] = quat(*node.turn)
        if node.mesh is not None and node.mesh.parts:
            entry["mesh"] = mesh_index(node.mesh, node.name)
        children = [visit(child) for child in node.children]
        if children:
            entry["children"] = children
        return index

    scene = [visit(node) for node in roots]
    result = {"asset": {"version": "2.0", "generator": "warm-by-nightfall/source"}, "scene": 0, "scenes": [{"nodes": scene}]}

    clips = []
    for name, tracks in (animations or {}).items():
        samplers, channels = [], []
        for node, paths in tracks.items():
            for kind, keys in paths.items():
                times = np.array([k[0] for k in keys], dtype="<f4")
                values = [quat(*k[1]) if kind == "rotation" else k[1] for k in keys]
                if kind == "rotation":
                    for i in range(1, len(values)):
                        if sum(a * b for a, b in zip(values[i], values[i - 1])) < 0:
                            values[i] = [-v for v in values[i]]
                samplers.append({"input": accessor(times, 5126, "SCALAR", bounds=True),
                                 "output": accessor(np.array(values, dtype="<f4"), 5126, "VEC4" if kind == "rotation" else "VEC3"),
                                 "interpolation": "LINEAR"})
                channels.append({"sampler": len(samplers) - 1, "target": {"node": names[node], "path": kind}})
        clips.append({"name": name, "samplers": samplers, "channels": channels})

    while len(binary) % 4:
        binary.append(0)
    result["nodes"] = nodes
    result["meshes"] = meshes
    result["materials"] = [{"name": m, **MATERIALS[m]} for m in used]
    if any("extensions" in MATERIALS[m] for m in used):
        result["extensionsUsed"] = ["KHR_materials_emissive_strength"]
    if clips:
        result["animations"] = clips
    result["accessors"], result["bufferViews"] = accessors, views
    result["buffers"] = [{"byteLength": len(binary)}]
    text = json.dumps(result, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(text) + 8 + len(binary)))
        f.write(struct.pack("<II", len(text), 0x4E4F534A) + text)
        f.write(struct.pack("<II", len(binary), 0x004E4942) + bytes(binary))
