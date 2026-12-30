"""Things in the hands: a long bolt rifle and a short carbine of a general old form, without marks. Origin: neck of the stock, muzzle at -z."""
import numpy as np
from people_cloth import grid_faces, grid_uv
from people_mesh import Glb, normals, smooth, triangles, unit
from people_skin import soft
from people_wear import Garment, color, dress, light_of, merge


class Plain:
    """Stands in for a person: one joint for everything."""
    name = "arms"

    class skeleton: names = ["all"]


def garment(p, faces, uv, uvfaces, shade, scale=1.):
    return Garment(np.asarray(p, float), faces, uv, uvfaces, np.ones((len(p), 1), np.float32), shade, scale)


def loft(rings, shade, closed=True, scale=1.):
    """A skin over rings of equal size (n, m, 3); the ends are closed with fans."""
    p = np.asarray(rings, float)
    n, m = p.shape[:2]
    way = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p.mean(1), axis=0), axis=1))])
    round_ = np.linalg.norm(p - np.roll(p, -1, 1), axis=2).sum(1).max()
    uv, uvf = grid_uv(n, m, True)
    uv = np.stack([uv[:, 0] * round_, np.repeat(way, m + 1)], 1)
    q, f = p.reshape(-1, 3), grid_faces(n, m, True)
    if closed:
        a, b = len(q), len(uv)
        q = np.concatenate([q, p[0].mean(0)[None], p[-1].mean(0)[None]])
        i = np.arange(m)
        k = (i + 1) % m
        f = np.concatenate([f, np.stack([np.full(m, a), i, k, k], 1), np.stack([np.full(m, a + 1), (n - 1) * m + k, (n - 1) * m + i, (n - 1) * m + i], 1)])
        cap = []
        for r, c in ((0, 0), (n - 1, 1)):
            e = p[r] - p[r].mean(0)
            ax = unit(p[r, 0] - p[r].mean(0))
            nn = unit(np.cross(p[r, 0] - p[r].mean(0), p[r, m // 4] - p[r].mean(0)))
            cap.append(np.stack([e @ ax, e @ np.cross(nn, ax)], 1) + [c * .2 + 1, -.5])
            cap.append(np.array([[c * .2 + 1, -.5]]))
        uv = np.concatenate([uv, cap[0], cap[1], cap[2], cap[3]])
        uvf = np.concatenate([uvf, np.stack([np.full(m, b + m), b + i, b + k, b + k], 1), np.stack([np.full(m, b + 2 * m + 1), b + m + 1 + k, b + m + 1 + i, b + m + 1 + i], 1)])
    t = q[triangles(f)]
    volume = (np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]) * (t[:, 0] - q.mean(0))).sum()
    if volume < 0:
        # The other way round, with the repeated corner of triangles still at the end.
        turn = lambda x: np.where((x[:, 2] == x[:, 3])[:, None], x[:, [0, 2, 1, 1]], x[:, ::-1])
        f, uvf = turn(f), turn(uvf)
    return garment(q, f, uv, uvf, shade, scale)


def oval(z, x, y, rx, ry, m=16, power=2.4):
    """A ring across the rifle: rounded box around (x, y)."""
    a = np.linspace(0, 2 * np.pi, m, endpoint=False)
    c, s = np.cos(a), np.sin(a)
    e = 2 / power
    return np.stack([x + rx * np.sign(c) * np.abs(c) ** e, y + ry * np.sign(s) * np.abs(s) ** e, np.full(m, z)], 1)


def tube(points, radius, shade, m=10, scale=1.):
    p = np.asarray(points, float)
    way = unit(np.gradient(p, axis=0))
    up = np.array([0, 1., 0]) if abs(way[0, 1]) < .9 else np.array([1., 0, 0])
    rings, r = [], np.broadcast_to(radius, len(p))
    s = unit(np.cross(way[0], up))
    a = np.linspace(0, 2 * np.pi, m, endpoint=False)
    for i in range(len(p)):
        s = unit(s - way[i] * (s @ way[i]))
        t = np.cross(way[i], s)
        rings.append(p[i] + r[i] * (np.cos(a)[:, None] * s + np.sin(a)[:, None] * t))
    return loft(rings, shade, True, scale)


def wood(q):
    v, u = q.uv[:, 1], q.uv[:, 0]
    p = q.p
    grain = np.sin((p[:, 0] * 34 + p[:, 1] * 22 + .35 * q.noise(.07, 3, 3) + .05 * np.sin(p[:, 2] * 21)) * 28)
    fine = q.noise(.004, 5, 2)
    long = np.sin(p[:, 1] * 900 + 7 * q.noise(.05, 9, 2)) * .5
    c = color((104, 62, 34)) * (1 + .16 * grain + .10 * long + .10 * fine)[:, None]
    dark = np.clip(q.noise(.09, 2) * .5 + .3, 0, 1)
    c = c * (1 - .35 * dark[:, None])
    worn = np.clip(q.noise(.03, 7) * 1.4 - .75, 0, 1)[:, None]
    c = c * (1 - worn * .5) + color((150, 108, 70)) * worn * .5
    n = np.stack([.10 * grain + .06 * fine, .02 * fine, np.ones(len(u))], 1)
    return c, unit(n), np.clip(.46 + .12 * dark + .2 * worn[:, 0], 0, 1)


def steel(q):
    s = q.noise(.012, 4, 3)
    scratch = np.clip(q.noise(.02, 8) * 1.5 - .7, 0, 1)
    c = color((62, 62, 64)) * (1 + .15 * s)[:, None]
    c = c * (1 - scratch[:, None] * .6) + color((136, 132, 124)) * scratch[:, None] * .6
    rust = np.clip(q.noise(.035, 11) * 1.5 - 1., 0, 1)[:, None]
    c = c * (1 - rust * .6) + color((92, 58, 38)) * rust * .6
    n = np.stack([.05 * s, .05 * q.noise(.012, 6, 3), np.ones(len(s))], 1)
    return c, unit(n), np.clip(.40 - .1 * scratch + .35 * rust[:, 0] + .06 * s, .2, 1)


def canvas(q):
    a = np.sin(q.uv[:, 0] * 2 * np.pi / .0021)
    b = np.sin(q.uv[:, 1] * 2 * np.pi / .0021)
    c = color((134, 118, 82)) * (1 + .06 * (a + b) + .16 * q.noise(.05, 2))[:, None]
    return c, unit(np.stack([.25 * a, .25 * b, np.ones(len(a))], 1)), np.full(len(a), .9, np.float32)


def rifle(length=1.12, short=False):
    """Total length in metres. Stock with neck and butt, bands, sights, bolt with its knob, magazine, guard, sling."""
    butt = .335
    muzzle = -(length - butt)
    fore = muzzle + (.19 if short else .085)
    items = []
    # Stock from the butt plate to the front: z, y of the middle, half width, half height.
    table = [(butt, -.086, .0195, .062), (butt - .012, -.085, .021, .063), (butt - .09, -.069, .0205, .053), (butt - .17, -.050, .0195, .041),
             (.115, -.036, .0185, .032), (.075, -.024, .0182, .026), (.04, -.016, .0180, .0215), (.0, -.012, .0182, .0205), (-.035, -.006, .0200, .0235), (-.07, -.004, .0225, .027),
             (-.12, -.006, .0235, .0285), (-.20, -.006, .0232, .0285), (-.27, -.004, .0215, .0255), (-.36, .000, .0205, .0225), (-.46, .003, .0195, .0205), (fore, .008, .0165, .0165), (fore - .006, .0085, .0145, .0145)]
    items.append(loft([oval(z, 0, y, x, h, 18, 2.6) for z, y, x, h in table if z >= fore - .01], wood, scale=1.1))
    guard = [(-.215, .024, .0165, .0135), (-.30, .024, .0165, .0135), (-.45, .023, .0155, .0125), (max(fore + .02, -.60), .022, .0140, .0115)]
    items.append(loft([oval(z, 0, y, x, h, 14, 2.2) for z, y, x, h in guard], wood))
    items.append(loft([oval(butt + d, 0, -.086, x, h, 18, 2.6) for d, x, h in ((-.004, .0205, .063), (.004, .0205, .063), (.0065, .018, .060))], steel))
    bore = .024
    # Receiver, barrel, bolt.
    items.append(loft([oval(z, 0, y, x, h, 14, 2.3) for z, y, x, h in ((.045, .018, .008, .008), (.035, .020, .0135, .014), (.0, .022, .0150, .0165), (-.05, .023, .0155, .0165),
                                                                   (-.055, .017, .0165, .012), (-.13, .017, .0165, .012), (-.135, .023, .0168, .0172), (-.20, .024, .0165, .0168), (-.215, .024, .0125, .0125))], steel))
    items.append(tube([(0, bore, z) for z in np.linspace(-.19, muzzle, 7)], [.0105, .0098, .0092, .0088, .0084, .0080, .0080], steel, 12))
    items.append(tube([(0, bore, muzzle + .002), (0, bore, muzzle + .010), (0, bore, muzzle + .012)], [.0040, .0040, .004], steel, 8))
    bolt = [tube([(0, bore, .062), (0, bore, .050), (0, bore, -.02), (0, bore, -.13)], [.007, .0095, .0092, .0092], steel, 12),
            tube([(.006, bore, -.040), (.026, bore - .008, -.038), (.040, bore - .028, -.035), (.044, bore - .040, -.034)], [.0052, .0048, .0044, .0044], steel, 8),
            loft([oval(0, 0, 0, 1, 1, 10, 2)[:, [0, 2, 1]] * [r, 1, r] + [.0455, bore - .046 + h, -.034] for h, r in ((.0095, .003), (.007, .0072), (0, .0098), (-.007, .0072), (-.0095, .003))], steel)]
    # Sights.
    items.append(loft([[(x, y, z) for x, y in ((-.0085, .035), (.0085, .035), (.0085, h), (-.0085, h))] for z, h in ((-.225, .038), (-.24, .047), (-.285, .041), (-.30, .037))], steel))
    items.append(loft([[(x * w, y, z) for x, y in ((-1, .030), (1, .030), (.35, h), (-.35, h))] for z, h, w in ((muzzle + .018, .036, .004), (muzzle + .024, .049, .004), (muzzle + .034, .046, .004), (muzzle + .042, .032, .004))], steel))
    # Bands around stock and barrel, magazine, trigger guard and trigger.
    for z in ((-.33, fore + .012) if short else (-.36, -.585, fore + .012)):
        items.append(loft([oval(z + d, 0, .0105, x, h, 18, 2.6) for d, x, h in ((.007, .0195, .0262), (.006, .0212, .0278), (-.006, .0212, .0278), (-.007, .0195, .0262))], steel))
    items.append(loft([[(x, y - .078 - d, z) for x, z in ((-.0125, -.052 - i), (.0125, -.052 - i), (.0125, -.112 + i), (-.0125, -.112 + i))] for y, d, i in ((.05, 0, 0), (.010, .0, .001), (.004, .0, .003))], steel))
    ring = [(0, -.032, -.048), (0, -.050, -.042), (0, -.060, -.024), (0, -.060, .0), (0, -.050, .018), (0, -.036, .030)]
    items.append(tube(np.array([np.interp(np.linspace(0, 5, 16), range(6), [r[i] for r in ring]) for i in range(3)]).T, .0032, steel, 6))
    items.append(tube([(0, -.030, -.016), (0, -.040, -.013), (0, -.050, -.018)], [.0032, .003, .002], steel, 6))
    # Sling: hangs below in a shallow bow.
    t = np.linspace(0, 1, 30)
    a, b = np.array([.0, -.127, .235]), np.array([.0, -.024, -.36 if not short else -.33])
    mid = a * (1 - t)[:, None] + b * t[:, None]
    mid[:, 1] -= .055 * np.sin(np.pi * t) ** .8
    mid[:, 0] = -.012 * np.sin(np.pi * t) + .008 * np.sin(2 * np.pi * t)
    w = np.linspace(-.5, .5, 4) * .028
    top = np.concatenate([mid[:, None] + np.stack([w, .003 * np.sin(w * 120 + t[:, None] * 5).mean(0) * 0 + 0 * w, 0 * w], 1)[None]]).reshape(-1, 3)
    uv, uvf = grid_uv(30, 4)
    strip = grid_faces(30, 4)
    n = normals(top, triangles(strip))
    items.append(garment(np.concatenate([top + n * .0008, top - n * .0008]), np.concatenate([strip, strip[:, ::-1] + len(top)]), np.tile(uv * [.028, .62], (2, 1)),
                         np.concatenate([uvf, uvf[:, ::-1] + len(uv)]), canvas))
    for p in (a + [0, .008, 0], b + [0, .004, 0]):
        items.append(tube([p + [-.017, 0, 0], p + [0, .004, 0], p + [.017, 0, 0]], .0024, steel, 6))
    return items, bolt


def black_cloth(q):
    c = color((26, 25, 27)) * (1 + .25 * q.noise(.03, 3))[:, None]
    faded = np.clip(q.noise(.08, 5) + .1, 0, 1)[:, None] * .4
    c = c * (1 - faded) + color((62, 58, 58)) * faded
    return c, unit(np.stack([.12 * q.noise(.008, 1, 2), .1 * q.noise(.008, 2, 2), np.ones(len(faded))], 1)), np.full(len(faded), .8, np.float32)


def umbrella():
    """Closed, used as a stick. Origin where the hand holds it, just below the bent handle; the tip is on the ground."""
    items = [tube([(0, .02, 0), (0, -.30, 0), (0, -.815, 0)], [.0065, .0065, .005], steel, 8)]
    a = np.linspace(-.15, np.pi * 1.08, 12)
    items.append(tube([(0, -.16, 0), (0, -.05, 0)] + [(0, .012 + .036 * np.sin(t), -.036 + .036 * np.cos(t)) for t in a], .0098, wood, 10))
    rings = []
    m = 32
    for y, r, deep in ((-.17, .010, .1), (-.19, .021, .25), (-.24, .030, .35), (-.36, .033, .42), (-.52, .026, .40), (-.66, .016, .30), (-.74, .009, .1)):
        t = np.linspace(0, 2 * np.pi, m, endpoint=False)
        rr = r * (1 - deep * (.5 + .5 * np.cos(t * 8 + y * 9)) ** 2)
        rings.append(np.stack([rr * np.cos(t), np.full(m, y), rr * np.sin(t)], 1))
    items.append(loft(rings, black_cloth))
    items.append(loft([np.stack([r * np.cos(t), np.full(m, y), r * np.sin(t)], 1) for y, r in ((-.30, .0325), (-.302, .0345), (-.312, .0345), (-.314, .0325))], leather_band))
    items.append(tube([(0, -.80, 0), (0, -.835, 0), (0, -.845, 0)], [.0065, .006, .003], steel, 8))
    return items, []


def leather_band(q): return color((52, 40, 32)) * np.ones((len(q.uv), 1), np.float32), np.tile(np.float32([0, 0, 1]), (len(q.uv), 1)), np.full(len(q.uv), .6, np.float32)


def paper(q):
    """Two pages of the register: ruled lines, names in ink, small marks beside them."""
    u, v = q.uv[:, 0], q.uv[:, 1]
    c = color((208, 192, 158)) * (1 + .06 * q.noise(.05, 2) + .03 * q.noise(.006, 3, 2))[:, None]
    row = (v / .0088) % 1
    rule = (np.abs(row - .95) < .05) * .35
    side = u % .16
    ink = (row > .25) & (row < .75) & (side > .02) & (side < .085) & (np.sin(u * 2900 + 9 * np.sin(np.floor(v / .0088) * 5) + 3 * np.sin(u * 700)) > -.15 + .7 * np.abs(row - .5))
    tick = (np.abs(side - .115) < .0025) & (row > .3) & (row < .7) & (np.sin(np.floor(v / .0088) * 7.7) > -.55)
    line = (np.abs(side - .10) < .0005) | (np.abs(side - .13) < .0005)
    c = c * (1 - rule[:, None] * np.array([.6, .4, .25]))
    dark = np.clip(ink * .8 + tick * .9 + line * .4, 0, 1)[:, None]
    c = c * (1 - dark) + color((38, 40, 74)) * dark
    return c.astype(np.float32), np.tile(np.float32([0, 0, 1]), (len(u), 1)), np.full(len(u), .85, np.float32)


def book():
    """The open register; it lies in x (two pages) and z (height of the page), the open side up, origin below the back."""
    cols, rows = 21, 7
    x = np.linspace(-1, 1, cols)
    z = np.linspace(-.115, .115, rows)
    lift = lambda s, h: .004 + h * (.020 * np.exp(-((np.abs(x) - .28) / .30) ** 2) - .012 * np.exp(-(x / .08) ** 2)) + .018 * np.abs(x) ** 2
    def sheet(h, wide, dy, shade, flip):
        y = lift(x, h) + dy
        p = np.stack([np.tile(x * wide, rows), np.tile(y, rows), np.repeat(z * (1 if h else 1.05), cols)], 1)
        f = grid_faces(rows, cols)
        uv, uf = grid_uv(rows, cols)
        n = normals(p, triangles(f))
        if (n[:, 1].mean() > 0) == flip: f, uf = f[:, ::-1], uf[:, ::-1]
        return garment(p, f, uv * [.32, .23], uf, shade)
    def edges(wide):
        """The pale edge of the many pages, all around, from the open page down to the cover."""
        around = [(i, 0) for i in range(cols)] + [(cols - 1, k) for k in range(1, rows)] + [(i, rows - 1) for i in range(cols - 2, -1, -1)] + [(0, k) for k in range(rows - 2, -1, -1)]
        i, k = np.array(around).T
        top = np.stack([x[i] * wide, lift(x, 1.)[i] + .010, z[k]], 1)
        low = np.stack([x[i] * wide, lift(x, 0.)[i] + .0035, z[k]], 1)
        p = np.concatenate([top, low])
        f = grid_faces(2, len(around))
        uv, uf = grid_uv(2, len(around))
        n = normals(p, triangles(f))
        if (n * (p - p.mean(0)))[:, [0, 2]].sum() < 0: f, uf = f[:, ::-1], uf[:, ::-1]
        return garment(p, f, uv * [.014, 1.1], uf, leaves)
    leaves = lambda q: (color((196, 178, 142)) * (.86 + .18 * np.sin(q.uv[:, 0] * 9000) + .10 * q.noise(.01, 5))[:, None], np.tile(np.float32([0, 0, 1]), (len(q.uv), 1)), np.full(len(q.uv), .9, np.float32))
    cover = lambda q: (color((86, 32, 30)) * (1 + .16 * q.noise(.02, 3))[:, None], np.tile(np.float32([0, 0, 1]), (len(q.uv), 1)), np.full(len(q.uv), .7, np.float32))
    return [sheet(1., .150, .010, paper, False), edges(.150), sheet(.0, .156, .0, cover, True), sheet(.0, .156, .003, cover, False)], []


def make(path_images, path_models):
    both = {"rifle": rifle(1.12), "carbine": rifle(.90, True), "umbrella": umbrella(), "register": book()}
    everything = [g for items, bolt in both.values() for g in items + bolt]
    shadow = []
    for items, bolt in both.values():
        p, t = merge(items + bolt)
        l = light_of(p, normals(p, t), t, 48, 256)
        k = np.cumsum([0] + [len(g.p) for g in items + bolt])
        shadow += [l[a:b] ** .8 for a, b in zip(k, k[1:])]
    whole = dress(Plain, everything, path_images, "wood", 1024, shadow)
    ends = np.cumsum([len(np.unique(np.stack([triangles(g.faces).ravel(), triangles(g.uvfaces).ravel()], 1), axis=0)) for g in everything])
    at, i = 0, 0
    from people_mesh import Part
    for name, (items, bolt) in both.items():
        g = Glb()
        for kind, things in ((name, items), ("bolt", bolt)):
            if not things: continue
            a, b = at, ends[i + len(things) - 1]
            i += len(things)
            at = b
            q = object.__new__(Part)
            q.material, q.color, q.t = "people_arms_wood", None, None
            q.p, q.n, q.uv, q.w = whole.p[a:b], whole.n[a:b], whole.uv[a:b], whole.w[a:b]
            t = whole.tris
            q.tris = t[(t[:, 0] >= a) & (t[:, 0] < b)] - a
            if kind == "bolt": q.p = q.p - [0, .024, 0]
            g.mesh(kind, [q])
        if not bolt:
            g.write(path_models / f"people_{name}.glb")
            continue
        end = -(1.12 - .335) if name == "rifle" else -(.90 - .335)
        g.doc["nodes"].append(dict(name="muzzle", translation=[0, .024, end]))
        g.doc["scenes"][0]["nodes"].append(len(g.doc["nodes"]) - 1)
        # The bolt goes up, back, and later forward and down again, as the hands do in the clip "reload" of the people.
        node = next(k for k, n in enumerate(g.doc["nodes"]) if n["name"] == "bolt")
        g.doc["nodes"][node]["translation"] = [0, .024, 0]
        t = [0, .24, .33, .45, 1.22, 1.33, 1.42, 1.7]
        turned, back = [0, 0, 62, 62, 62, 62, 0, 0], [0, 0, 0, .092, .092, 0, 0, 0]
        half = np.radians(turned) / 2
        g.animation("reload", t, [(node, "rotation", np.stack([0 * half, 0 * half, np.sin(half), np.cos(half)], 1)),
                                  (node, "translation", np.stack([0 * half, 0 * half + .024, back], 1))])
        g.write(path_models / f"people_{name}.glb")
        print(name, sum(len(p["attributes"]) and g.doc["accessors"][p["indices"]]["count"] // 3 for m in g.doc["meshes"] for p in m["primitives"]), "triangles")
