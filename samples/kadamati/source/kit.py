"""Geometry kit: triangles with normals, UVs and colours, sorted by material, and a writer for .glb files.

Axes of the engine: metres, y up, forward is -z. Colours are sRGB from 0 to 255; the file has them linear.
"""
import json
import math
import struct

import numpy as np


def rot(x=0.0, y=0.0, z=0.0):
    """R = Ry * Rx * Rz in degrees, as in the engine."""
    x, y, z = (math.radians(v) for v in (x, y, z))
    cx, sx, cy, sy, cz, sz = math.cos(x), math.sin(x), math.cos(y), math.sin(y), math.cos(z), math.sin(z)
    return (np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]) @ np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
            @ np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]))


def linear(c):
    c = np.asarray(c, dtype=float) / 255
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def flat(p):
    """One normal for each triangle."""
    t = p.reshape(-1, 3, 3)
    n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    return np.repeat(n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12), 3, 0)


def smooth(p, angle=40.0):
    """Rounds the edges that are not sharper than `angle`."""
    t = p.reshape(-1, 3, 3)
    face = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])          # as long as twice the area
    unit = face / np.maximum(np.linalg.norm(face, axis=1, keepdims=True), 1e-12)
    _, index = np.unique(np.round(p, 4), axis=0, return_inverse=True)
    index = index.reshape(-1)
    order = np.argsort(index, kind="stable")
    ends = np.append(np.flatnonzero(np.diff(index[order], prepend=-1)), len(order))
    limit = math.cos(math.radians(angle))
    out = np.zeros_like(p)
    for a, b in zip(ends[:-1], ends[1:]):
        corners = order[a:b]
        u, f = unit[corners // 3], face[corners // 3]
        out[corners] = ((u @ u.T) >= limit).astype(float) @ f
    return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-12)


class Mesh:
    """material: lists of points, normals, UVs, colours. Three rows are a triangle."""

    def __init__(self):
        self.parts = {}

    def add(self, material, p, n=None, uv=None, color=(255, 255, 255)):
        p = np.asarray(p, dtype=float).reshape(-1, 3)
        n = flat(p) if n is None else np.asarray(n, dtype=float).reshape(-1, 3)
        uv = np.zeros((len(p), 2)) if uv is None else np.asarray(uv, dtype=float).reshape(-1, 2)
        color = np.asarray(color, dtype=float)
        if color.ndim == 1:
            color = np.repeat(color[None, :3], len(p), 0)
        for target, value in zip(self.parts.setdefault(material, ([], [], [], [])), (p, n, uv, color)):
            target.append(value)
        return self

    def grid(self, material, p, uv=None, color=(255, 255, 255), n=None, flip=False):
        """p: rows x columns x 3. The front is where (next column) x (next row) points to."""
        p = np.asarray(p, dtype=float)
        rows, cols = p.shape[:2]
        if n is None:
            du, dv = np.gradient(p, axis=1), np.gradient(p, axis=0)
            n = np.cross(du, dv)
            n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-12)
            if flip:
                n = -n
        i = np.arange(rows * cols).reshape(rows, cols)
        a, b, c, d = i[:-1, :-1].ravel(), i[:-1, 1:].ravel(), i[1:, 1:].ravel(), i[1:, :-1].ravel()
        k = np.stack([a, b, c, a, c, d] if not flip else [a, c, b, a, d, c], 1).ravel()
        color = np.asarray(color, dtype=float)
        self.add(material, p.reshape(-1, 3)[k], n.reshape(-1, 3)[k], None if uv is None else np.asarray(uv).reshape(-1, 2)[k],
                 color if color.ndim == 1 else color.reshape(-1, 3)[k])
        return self

    def merge(self, other, at=(0, 0, 0), turn=(0, 0, 0), scale=1.0, tint=1.0):
        r, s = rot(*turn), np.broadcast_to(np.asarray(scale, dtype=float), 3)
        turned = np.prod(s) < 0
        for material, (p, n, uv, c) in other.parts.items():
            p, n, uv, c = (np.concatenate(v) for v in (p, n, uv, c))
            n = (n / s)
            n = (n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)) @ r.T
            p = (p * s) @ r.T + np.asarray(at, dtype=float)
            if turned:
                p, n, uv, c = (v.reshape(-1, 3, v.shape[1])[:, ::-1].reshape(-1, v.shape[1]) for v in (p, n, uv, c))
            self.add(material, p, n, uv, np.clip(c * np.asarray(tint), 0, 255))
        return self

    def smooth(self, angle=40.0):
        for part in self.parts.values():
            p = np.concatenate(part[0])
            part[1][:] = [smooth(p, angle)]
        return self

    def triangles(self):
        return sum(len(p) for part in self.parts.values() for p in part[0]) // 3


def box(size, at=(0, 0, 0), turn=(0, 0, 0), material="paint", color=(255, 255, 255), taper=1.0, mesh=None, uv=None):
    """`uv`: metres for one repeat of the picture, or None for 0 to 1 on each side. `taper`: size of the top."""
    x, y, z = (v / 2 for v in size)
    t = taper
    v = [(-x, -y, z), (x, -y, z), (x, -y, -z), (-x, -y, -z), (-x * t, y, z * t), (x * t, y, z * t), (x * t, y, -z * t), (-x * t, y, -z * t)]
    m = Mesh()
    for f, (w, h) in zip(((0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7), (3, 2, 1, 0)),
                         ((size[0], size[1]), (size[2], size[1]), (size[0], size[1]), (size[2], size[1]), (size[0], size[2]), (size[0], size[2]))):
        a, b, c, d = (v[i] for i in f)
        w, h = (w / uv, h / uv) if uv else (1, 1)
        m.add(material, [a, b, c, a, c, d], None, [(0, h), (w, h), (w, 0), (0, h), (w, 0), (0, 0)], color)
    return (mesh if mesh is not None else Mesh()).merge(m, at, turn)


def lathe(profile, sides=12, at=(0, 0, 0), turn=(0, 0, 0), material="paint", color=(255, 255, 255), mesh=None, angle=40.0, uv=(1, 1), caps=True):
    """Turns (radius, height) from the bottom to the top about the y axis."""
    a = np.linspace(0, 2 * math.pi, sides + 1)
    pr = np.array([q[:2] for q in profile], dtype=float)
    p = np.stack([pr[:, :1] * np.sin(a), np.repeat(pr[:, 1:], sides + 1, 1), pr[:, :1] * np.cos(a)], 2)
    way = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pr, axis=0), axis=1))])
    q = np.stack([np.repeat((a / (2 * math.pi) * uv[0])[None], len(pr), 0), np.repeat((way * uv[1])[:, None], sides + 1, 1)], 2)
    m = Mesh().grid(material, p, q, color)
    for part in m.parts.values():                                      # nothing where the radius is 0
        pts = np.concatenate(part[0])
        t = pts.reshape(-1, 3, 3)
        keep = np.repeat(np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) > 1e-10, 3)
        for k in range(4):
            part[k][:] = [np.concatenate(part[k])[keep]]
    if caps:
        for k, up in ((0, False), (len(pr) - 1, True)):
            if pr[k, 0] > 1e-6:
                ring, centre = p[k], (0, pr[k, 1], 0)
                for i in range(sides):
                    m.add(material, [centre, ring[i], ring[i + 1]] if up else [centre, ring[i + 1], ring[i]], None, None, color)
    m.smooth(angle)
    return (mesh if mesh is not None else Mesh()).merge(m, at, turn)


def cylinder(radius, height, sides=10, at=(0, 0, 0), turn=(0, 0, 0), top=None, **more):
    return lathe([(radius, 0), (radius if top is None else top, height)], sides, at, turn, **more)


def ball(radius=1.0, detail=1, wobble=0.0, seed=0, material="paint", color=(255, 255, 255), smooth_angle=0.0, scale=(1, 1, 1), at=(0, 0, 0), mesh=None):
    """An icosahedron, divided `detail` times; UVs from the side."""
    g = (1 + 5 ** 0.5) / 2
    v = np.array([(-1, g, 0), (1, g, 0), (-1, -g, 0), (1, -g, 0), (0, -1, g), (0, 1, g), (0, -1, -g), (0, 1, -g), (g, 0, -1), (g, 0, 1), (-g, 0, -1), (-g, 0, 1)])
    f = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8),
         (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    t = v[np.array(f)]
    t /= np.linalg.norm(t, axis=2, keepdims=True)
    for _ in range(detail):
        a, b, c = t[:, 0], t[:, 1], t[:, 2]
        ab, bc, ca = a + b, b + c, c + a
        t = np.concatenate([np.stack(k, 1) for k in ((a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca))])
        t /= np.linalg.norm(t, axis=2, keepdims=True)
    p = t.reshape(-1, 3)
    if wobble:
        u, index = np.unique(np.round(p, 4), axis=0, return_inverse=True)
        p = p * (1 + np.random.default_rng(seed).uniform(-wobble, wobble, len(u)))[index.reshape(-1)][:, None]
    p = p * radius * np.asarray(scale)
    n = smooth(p, smooth_angle) if smooth_angle else None
    return (mesh if mesh is not None else Mesh()).merge(Mesh().add(material, p, n, p[:, [0, 1]] + p[:, [2, 2]] * 0.5, color), at)


class Node:
    def __init__(self, name, mesh=None, at=(0, 0, 0), children=()):
        self.name, self.mesh, self.at, self.children = name, mesh, at, list(children)


def write_glb(path, roots, materials=None):
    """Colours of the materials here are only for viewers: the game replaces them with those of its folder `materials`."""
    binary, views, accessors, meshes, nodes, used = bytearray(), [], [], [], [], []

    def accessor(array, component, kind, normalized=False, bounds=False, target=34962, stride=None):
        while len(binary) % 4:
            binary.append(0)
        view = {"buffer": 0, "byteOffset": len(binary), "byteLength": array.nbytes, "target": target}
        if stride:
            view["byteStride"] = stride
        views.append(view)
        binary.extend(array.tobytes())
        entry = {"bufferView": len(views) - 1, "componentType": component, "count": len(array), "type": kind}
        if normalized:
            entry["normalized"] = True
        if bounds:
            entry["min"], entry["max"] = array.min(0).tolist(), array.max(0).tolist()
        accessors.append(entry)
        return len(accessors) - 1

    def mesh_index(mesh, name):
        primitives = []
        for material, part in mesh.parts.items():
            if material not in used:
                used.append(material)
            p, n, uv, c = (np.concatenate(v) for v in part)
            t = p.reshape(-1, 3, 3)
            keep = np.repeat(np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) > 1e-10, 3)
            record = np.zeros(int(keep.sum()), dtype=[("p", "<f4", 3), ("uv", "<f4", 2), ("n", "i1", 4), ("c", "u1", 4)])
            record["p"], record["uv"] = p[keep], np.round(uv[keep], 5)
            record["n"][:, :3] = np.round(np.clip(n[keep], -1, 1) * 127)
            record["c"][:, :3], record["c"][:, 3] = np.round(linear(np.clip(c[keep], 0, 255)) * 255), 255
            _, first, index = np.unique(record.view("V28").reshape(-1), return_index=True, return_inverse=True)
            record, index = record[first], index.reshape(-1)
            attributes = {"POSITION": accessor(np.ascontiguousarray(record["p"]), 5126, "VEC3", bounds=True),
                          "NORMAL": accessor(np.ascontiguousarray(record["n"]), 5120, "VEC3", True, stride=4),
                          "COLOR_0": accessor(np.ascontiguousarray(record["c"]), 5121, "VEC4", True)}
            if np.ptp(record["uv"], axis=0).max() > 1e-6:
                attributes["TEXCOORD_0"] = accessor(np.ascontiguousarray(record["uv"]), 5126, "VEC2")
            small = len(record) < 65535
            primitives.append({"attributes": attributes, "material": used.index(material),
                               "indices": accessor(index.astype("<u2" if small else "<u4"), 5123 if small else 5125, "SCALAR", target=34963)})
        meshes.append({"name": name, "primitives": primitives})
        return len(meshes) - 1

    def visit(node):
        index = len(nodes)
        entry = {"name": node.name}
        nodes.append(entry)
        if any(node.at):
            entry["translation"] = [float(v) for v in node.at]
        if node.mesh is not None and node.mesh.parts:
            entry["mesh"] = mesh_index(node.mesh, node.name)
        children = [visit(child) for child in node.children]
        if children:
            entry["children"] = children
        return index

    roots = [Node("model", roots)] if isinstance(roots, Mesh) else roots
    result = {"asset": {"version": "2.0", "generator": "kadamati/source"}, "extensionsUsed": ["KHR_mesh_quantization"],
              "extensionsRequired": ["KHR_mesh_quantization"], "scene": 0, "scenes": [{"nodes": [visit(node) for node in roots]}]}
    while len(binary) % 4:
        binary.append(0)
    result["nodes"], result["meshes"] = nodes, meshes
    result["materials"] = [{"name": m, "pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 0.8}} for m in used]
    result["accessors"], result["bufferViews"], result["buffers"] = accessors, views, [{"byteLength": len(binary)}]
    text = json.dumps(result, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(text) + 8 + len(binary)))
        f.write(struct.pack("<II", len(text), 0x4E4F534A) + text)
        f.write(struct.pack("<II", len(binary), 0x004E4942) + bytes(binary))
    return used
