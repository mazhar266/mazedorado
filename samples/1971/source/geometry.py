"""Geometry shared by the builders of the village and of the people: forms, baked shadow, and the writer for .glb files."""
from pathlib import Path
import json
import math
import struct
import sys

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.append(str(ROOT.parent / "kadamati" / "source"))
from kit import Mesh, Node, ball, box, cylinder, lathe, linear, rot

try:                                                                # makes the files about three times smaller; the game does not need it
    import meshoptimizer
    meshoptimizer.encode_vertex_version(0)
    meshoptimizer.encode_index_version(1)
except ImportError:
    meshoptimizer = None


def compress(binary, views):
    """EXT_meshopt_compression: each part of the buffer packed by itself. Gives the new buffer; the views name both forms."""
    packed, whole = bytearray(), 0
    for view in views:
        data = bytes(binary[view["byteOffset"]:view["byteOffset"] + view["byteLength"]])
        indices = view["target"] == 34963
        size = view.pop("size")
        count = len(data) // size
        if indices:
            code = meshoptimizer.encode_index_buffer(np.frombuffer(data, "<u2" if size == 2 else "<u4").astype(np.uint32), count, view.pop("vertices"))
        else:
            code = meshoptimizer.encode_vertex_buffer(np.frombuffer(data, np.uint8).reshape(count, size), count, size)
        while len(packed) % 4:
            packed.append(0)
        view["extensions"] = {"EXT_meshopt_compression": {"buffer": 0, "byteOffset": len(packed), "byteLength": len(code), "byteStride": size, "count": count,
                                                          "mode": "TRIANGLES" if indices else "ATTRIBUTES"}}
        view["buffer"], view["byteOffset"] = 1, whole
        whole += len(data) + (-len(data) % 4)
        packed.extend(bytes(code))
    return packed, whole


def write_glb(path, roots, slots=(), places=None):
    """As in the kit of Kadamati, but colours may have a fourth number, which goes into alpha (weight of the wind).
    slots: names of materials that come first, also when this mesh does not use them; levels of one plant share their list.
    places: (positions, quaternions, scales): the mesh of the only node stands at all of them (EXT_mesh_gpu_instancing)."""
    binary, views, accessors, meshes, nodes, used = bytearray(), [], [], [], [], list(slots)

    def accessor(array, component, kind, normalized=False, bounds=False, target=34962, stride=None):
        while len(binary) % 4:
            binary.append(0)
        view = {"buffer": 0, "byteOffset": len(binary), "byteLength": array.nbytes, "target": target, "size": array.nbytes // max(len(array), 1)}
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
            keep = np.repeat(np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) > 1e-9, 3)
            record = np.zeros(int(keep.sum()), dtype=[("p", "<f4", 3), ("uv", "<f4", 2), ("n", "i1", 4), ("c", "u1", 4)])
            # Steps of 0.5 mm and of 1/4096 leave many bits at 0, which packs well.
            record["p"], record["uv"] = np.round(p[keep] * 2048) / 2048, np.round(uv[keep] * (65536 if material == "land" else 4096)) / (65536 if material == "land" else 4096)
            record["n"][:, :3] = np.round(np.clip(n[keep], -1, 1) * 127)
            c = np.clip(c[keep], 0, 255)
            record["c"][:, :3] = np.round(linear(c[:, :3]) * 255)
            record["c"][:, 3] = np.round(c[:, 3]) if c.shape[1] == 4 else 255
            _, first, index = np.unique(record.view("V28").reshape(-1), return_index=True, return_inverse=True)
            order = np.argsort(first)                                # vertices in the order in which they were made
            place = np.empty(len(order), int)
            place[order] = np.arange(len(order))
            record, index = record[first[order]], place[index.reshape(-1)]
            if meshoptimizer:                                        # the order in which a graphics card likes to read
                index = index.astype(np.uint32)
                better = np.empty_like(index)
                meshoptimizer.optimize_vertex_cache(better, index, len(index), len(record))
                seen, first = np.unique(better, return_index=True)
                order = np.argsort(first)
                place = np.empty(len(record), np.uint32)
                place[seen[order]] = np.arange(len(seen))
                record, index = record[seen[order]], place[better]
            attributes = {"POSITION": accessor(np.ascontiguousarray(record["p"]), 5126, "VEC3", bounds=True),
                          "NORMAL": accessor(np.ascontiguousarray(record["n"]), 5120, "VEC3", True, stride=4),
                          "COLOR_0": accessor(np.ascontiguousarray(record["c"]), 5121, "VEC4", True)}
            if np.ptp(record["uv"], axis=0).max() > 1e-6:
                attributes["TEXCOORD_0"] = accessor(np.ascontiguousarray(record["uv"]), 5126, "VEC2")
            small = len(record) < 65535
            primitives.append({"attributes": attributes, "material": used.index(material),
                               "indices": accessor(index.astype("<u2" if small else "<u4"), 5123 if small else 5125, "SCALAR", target=34963)})
            views[-1]["vertices"] = len(record)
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
    result = {"asset": {"version": "2.0", "generator": "samples/1971/source"}, "extensionsUsed": ["KHR_mesh_quantization"],
              "extensionsRequired": ["KHR_mesh_quantization"], "scene": 0, "scenes": [{"nodes": [visit(node) for node in roots]}]}
    if places:
        spots = {name: accessor(np.ascontiguousarray(np.asarray(v, float).astype("<f4")), 5126, kind) for name, v, kind in zip(("TRANSLATION", "ROTATION", "SCALE"), places, ("VEC3", "VEC4", "VEC3"))}
        next(n for n in nodes if "mesh" in n)["extensions"] = {"EXT_mesh_gpu_instancing": {"attributes": spots}}
        result["extensionsUsed"].append("EXT_mesh_gpu_instancing")
    while len(binary) % 4:
        binary.append(0)
    result["buffers"] = [{"byteLength": len(binary)}]
    if meshoptimizer:
        binary, whole = compress(binary, views)
        while len(binary) % 4:
            binary.append(0)
        result["buffers"] = [{"byteLength": len(binary)}, {"byteLength": whole, "extensions": {"EXT_meshopt_compression": {"fallback": True}}}]
        for key in ("extensionsUsed", "extensionsRequired"):
            result[key].append("EXT_meshopt_compression")
    for view in views:
        view.pop("size", 0), view.pop("vertices", 0)
    result["nodes"], result["meshes"] = nodes, meshes
    result["materials"] = [{"name": m, "pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 0.8}} for m in used]
    result["accessors"], result["bufferViews"] = accessors, views
    text = json.dumps(result, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    Path(path).write_bytes(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(text) + 8 + len(binary)) + struct.pack("<II", len(text), 0x4E4F534A) + text +
                           struct.pack("<II", len(binary), 0x004E4942) + bytes(binary))
    return used


def save(name, m):
    write_glb(ROOT / "models" / (name + ".glb"), m)


def plank(m, size, pos, mat="wood", turn=(0, 0, 0), shade=(255, 255, 255), uv=2):
    box(size, pos, turn, material=mat, color=shade, mesh=m, uv=uv)


def pole(m, a, b, r=.043, shade=(120, 97, 60), mat="paint", taper=1, sides=8):
    x, y, z = np.subtract(b, a)
    length = math.sqrt(x*x+y*y+z*z)
    turn = (math.degrees(math.acos(y/length)), math.degrees(math.atan2(x, z)), 0)
    cylinder(r, length, sides, a, turn, top=r*taper, mesh=m, material=mat, color=shade)


def oval(m, center, radii, color, detail=1, turn=(0, 0, 0), mat="paint"):
    sphere = ball(detail=detail, smooth_angle=100, material=mat, color=color)
    m.merge(sphere, at=center, turn=turn, scale=radii)


def split(m, size, skip=()):
    """Cuts triangles with edges longer than `size` metres, so that baked shadow has places to be stored."""
    for name, part in m.parts.items():
        if name in skip:
            continue
        p, n, uv, c = (np.concatenate(v).reshape(-1, 3, v[0].shape[1]) for v in part)
        for _ in range(7):
            edge = np.linalg.norm(p - np.roll(p, -1, 1), axis=2)
            long = edge.max(1) > size
            if not long.any():
                break
            first = edge[long].argmax(1)
            rows = np.arange(len(first))
            halves = []
            for v in (p, n, uv, c):
                a, b, d = v[long][rows, first], v[long][rows, (first + 1) % 3], v[long][rows, (first + 2) % 3]
                middle = (a + b) / 2
                halves.append(np.concatenate([v[~long], np.stack([a, middle, d], 1), np.stack([middle, b, d], 1)]))
            p, n, uv, c = halves
        for k, v in enumerate((p, n, uv, c)):
            part[k][:] = [v.reshape(-1, v.shape[2])]
    return m


def bake(m, cell=.11, rays=56, reach=5.5, floor=True, strength=1., bounce=.3, keep=()):
    """Darkens places that see little of the sky: rooms, eaves, corners. The model becomes a room of small cubes, and rays
    from each corner of its triangles are followed through it. The ground is a surface at y = 0 that gives light back."""
    solid = [np.concatenate(part[0]) for name, part in m.parts.items() if name not in keep]
    every = np.concatenate(solid)
    low, high = every.min(0) - 2 * cell, every.max(0) + 2 * cell
    shape = np.ceil((high - low) / cell).astype(int) + 1
    room = np.zeros(shape, bool)
    for p in solid:                                                 # fill cubes along each triangle
        t = p.reshape(-1, 3, 3)
        longest = np.linalg.norm(t - np.roll(t, -1, 1), axis=2).max(1)
        for steps in np.unique(np.ceil(longest / cell * 1.4).astype(int)):
            use = t[np.ceil(longest / cell * 1.4).astype(int) == steps]
            i, j = np.meshgrid(np.arange(steps + 1), np.arange(steps + 1))
            i, j = i[i + j <= steps] / max(steps, 1), j[i + j <= steps] / max(steps, 1)
            q = use[:, None, 0] * (1 - i - j)[None, :, None] + use[:, None, 1] * i[None, :, None] + use[:, None, 2] * j[None, :, None]
            k = ((q.reshape(-1, 3) - low) / cell).astype(int)
            room[k[:, 0], k[:, 1], k[:, 2]] = True
    golden = np.arange(rays) + .5
    up = 1 - 2 * golden / rays
    around = golden * math.pi * (1 + 5 ** .5)
    ball_ = np.stack([np.cos(around) * np.sqrt(1 - up * up), up, np.sin(around) * np.sqrt(1 - up * up)], 1)
    for name, part in m.parts.items():
        if name in keep:
            continue
        p, n, _, c = (np.concatenate(v) for v in part)
        spot, back = np.unique(np.round(np.concatenate([p, n], 1), 2), axis=0, return_inverse=True)
        light = np.zeros(len(spot))
        for a in range(0, len(spot), 12000):
            q, g = spot[a:a + 12000, :3], spot[a:a + 12000, 3:]
            weight = np.clip(g @ ball_.T, 0, 1)
            sky = np.where(ball_[:, 1] > 0, .35 + .65 * ball_[:, 1], bounce)[None]
            free = np.ones((len(q), rays), bool)
            for s in np.arange(1.7, reach / cell, 1.3):
                k = (q[:, None] + g[:, None] * cell * .9 + ball_[None] * s * cell - low) / cell
                inside = ((k >= 0) & (k < np.array(shape) - 1)).all(2)
                k = np.where(inside[..., None], k, 0).astype(int)
                free &= ~(room[k[..., 0], k[..., 1], k[..., 2]] & inside)
            light[a:a + 12000] = (weight * sky * free).sum(1) / np.maximum((weight * sky).sum(1), 1e-6)
        light = .22 + .78 * light ** .85                             # walls give light to each other
        c[:, :3] = np.clip(c[:, :3] * ((1 - strength + strength * light[back.reshape(-1)]) ** (1 / 2.2))[:, None], 0, 255)    # light, not sRGB
        part[3][:] = [c]
    return m


# The first cast still uses these three definitions.
def card(m, mat, points, color=(255, 255, 255), normal=None, repeat=(1, 1)):
    w, h = repeat
    a, b, c, d = points
    m.add(mat, [a,b,c,a,c,d], None if normal is None else [normal]*6,
          [(0,h),(w,h),(w,0),(0,h),(w,0),(0,0)], color)
