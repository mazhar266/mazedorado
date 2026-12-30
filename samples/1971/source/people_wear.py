"""Clothes and things that people wear: shapes over the body, joints for loose ends, and one picture for all of it."""
import numpy as np
import people_human as human
from people_cloth import Cloth, borders, grid_faces, grid_uv, push_out
from people_mesh import (Paint, Part, Surface, add_normals, blur, height_to_normal, islands, load_image, noise, normals, pack,
                         sample, save_image, save_normals, smooth, triangles, unit)
from people_skin import linear, soft, srgb


class Garment:
    """points (n, 3) in metres; uv in a square measure, so that pictures keep their shape; `shade` paints pixels."""

    def __init__(self, points, faces, uv, uvfaces, weights, shade, scale=1., bias=None):
        self.p, self.faces, self.uv, self.uvfaces, self.w, self.shade, self.scale = points, faces, uv, uvfaces, weights, shade, scale
        self.bias = bias

    def keep(self, which):
        self.faces, self.uvfaces = self.faces[which], self.uvfaces[which]
        return self.compact()

    def compact(self):
        used, at = np.unique(self.faces, return_inverse=True)
        self.p, self.w, self.faces = self.p[used], self.w[used], at.reshape(self.faces.shape)
        used, at = np.unique(self.uvfaces, return_inverse=True)
        self.uv, self.uvfaces = self.uv[used], at.reshape(self.uvfaces.shape)
        return self


def merge(items):
    """Several garments as points and triangles, for things that lie on top of them."""
    p, t, n = [], [], 0
    for q in items:
        p.append(q.p)
        t.append(triangles(q.faces) + n)
        n += len(q.p)
    return np.concatenate(p), np.concatenate(t)


def color(c): return linear(np.array(c, float) / 255).astype(np.float32)


# --- Clothes of the asset pack -------------------------------------------------------------------------------------

def pictures(folder):
    path = human.PACK / "clothes" / folder
    get = lambda kind, mode: load_image(path / f"{folder}_{kind}.png", mode)
    d = get("diffuse", "RGB") @ np.array([.3, .59, .11], np.float32)
    return dict(light=d, normal=get("normal", "RGB") * 2 - 1, shadow=get("ao", "L"))


def is_top(person): return lambda lo, hi: (hi[1] - person.floor) / person.height > .74 and hi[1] - lo[1] > .02
def is_legs(person): return lambda lo, hi: (hi[1] - person.floor) / person.height < .70 and hi[1] - lo[1] > .3 * person.height


def from_pack(person, folder, choose, shade, scale=1.):
    """Parts of a suit. `choose(box)` gets the borders of an island in decimetres (low, high) and says whether it stays."""
    f = human.Fitted("clothes/" + folder)
    dm = f.points(person.dm)
    p = dm * human.SCALE
    uv = np.stack([f.vt[:, 0], 1 - f.vt[:, 1]], 1)
    faces, uvfaces = f.faces
    label = islands(triangles(uvfaces), len(uv))[uvfaces[:, 0]]
    good = np.zeros(len(faces), bool)
    for i in np.unique(label):
        m = label == i
        q = p[np.unique(faces[m])]
        good |= m & choose(q.min(0), q.max(0))
    g = Garment(p, faces, uv, uvfaces, f.weights(person.w), None, scale).keep(good)
    maps = pictures(folder)
    detail = np.log(maps["light"] + .03) - np.log(blur(maps["light"], 24) + .03)

    def paint(q):
        old = q.uv
        n = sample(maps["normal"], old)
        ao = sample(maps["shadow"][..., None], old)[:, 0]
        return shade(q, unit(n), ao, sample(detail[..., None], old)[:, 0])
    g.shade = paint
    return g


# --- Shapes ----------------------------------------------------------------------------------------------------------

def frame(axis, side):
    a = unit(np.asarray(axis, float))
    s = unit(np.asarray(side, float) - a * (np.asarray(side, float) @ a))
    return a, s, np.cross(a, s)


def outline(points, origin, axis, side, half=.012, count=32, extra=0.):
    """Largest distance of points in a slab from its axis, by angle: the shape of a ring that goes around them."""
    a, s, t = frame(axis, side)
    q = points - origin
    h = q @ a
    q = q[np.abs(h) < half]
    x, y = q @ s, q @ t
    ang = np.linspace(0, 2 * np.pi, count, endpoint=False)
    d = np.stack([np.cos(ang), np.sin(ang)], 1)
    support = (np.stack([x, y], 1) @ d.T).max(0) + extra  # tight string around the points
    # Corners of the string: where the lines of neighbouring directions meet.
    n = np.roll(support, -1)
    step = ang[1]
    r = (n - support * np.cos(step)) / np.sin(step)
    place = support[:, None] * d + r[:, None] * np.stack([-d[:, 1], d[:, 0]], 1)
    return origin + place[:, :1] * s + place[:, 1:] * t, a


def band(person, cloud, origin, axis, side, width, thick, body, count=40, shade=None, scale=1., rolls=0, offset=.002, rows=None, half=0.):
    """A belt or a rolled cuff around a part of the body: front side, both edges and a little of the inside."""
    rings = []
    profile = rows or ([(-.5, -.35), (-.5, .7), (-.36, 1.), (.36, 1.), (.5, .7), (.5, -.35)] if not rolls else
                       [(-.5, -.8), (-.52, .5), (-.4, 1.), (-.12, .82), (.12, 1.05), (.36, .92), (.5, .35), (.44, -.8)])
    a = unit(np.asarray(axis, float))
    for h, r in profile:
        o = np.asarray(origin) + a * h * width
        ring, _ = outline(cloud, o, axis, side, max(width * .4, .012, half), count, offset + thick * r)
        rings.append(ring)
    p = np.array(rings)
    for _ in range(2): p = p * .5 + (np.roll(p, 1, 1) + np.roll(p, -1, 1)) * .25
    length = np.linalg.norm(p - np.roll(p, -1, 1), axis=2).sum(1).mean()
    uv, uvfaces = grid_uv(len(profile), count, True)
    tall = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(np.array(profile) * [width, thick], axis=0), axis=1))])
    uv[:, 0] *= length
    uv[:, 1] = np.interp(uv[:, 1], np.linspace(0, 1, len(profile)), tall)
    q = p.reshape(-1, 3)
    faces = grid_faces(len(profile), count, True)
    n = normals(q, triangles(faces))
    if ((q - np.asarray(origin)) * n).sum(1).mean() < 0: faces, uvfaces = faces[:, ::-1], uvfaces[:, ::-1]
    return Garment(q, faces, uv, uvfaces, carry(q, body, person.w), shade, scale)


def carry(points, body, weights, tris=None, soften=4):
    """Weights of the closest places of the body, made smooth over the cloth."""
    tri, share, *_ = body.find(points)
    w = body.take(weights, tri, share)
    if tris is not None: w = smooth(w, tris, soften, .5)
    return w / np.maximum(w.sum(1, keepdims=True), 1e-9)


def weights_of(items):
    n = max(g.w.shape[1] for g in items)
    return np.concatenate([np.pad(g.w, ((0, 0), (0, n - g.w.shape[1]))) for g in items])


def armpits(person, shirt, reach=.085):
    """Cloth does not go into the armpit: it hangs in a soft bow from the sleeve to the side."""
    s, t = person.skeleton, triangles(shirt.faces)
    near = np.zeros(len(shirt.p))
    for side, sgn in (("l", -1), ("r", 1)):
        a = s.head[f"upperarm_{side}"]
        b = s.head[f"forearm_{side}"]
        at = a + (b - a) * .22 + np.array([-sgn * .012, -.055, 0])
        near = np.maximum(near, np.exp(-(np.linalg.norm(shirt.p - at, axis=1) / reach) ** 4))
    shirt.p = smooth(shirt.p, t, 14, .5, 1 - near)
    shirt.w = smooth(shirt.w, t, 26, .5, 1 - near)
    shirt.w /= shirt.w.sum(1, keepdims=True)
    return shirt


def chain(person, name, parent, places):
    """Joints one after the other, for ends that swing."""
    s = person.skeleton
    for i, p in enumerate(places, 1): s.add(f"{name}{i}", parent if i == 1 else f"{name}{i-1}", np.asarray(p, float))
    return [s.index[f"{name}{i}"] for i in range(1, len(places) + 1)]


def hang(w, joints, at, places, count):
    """Gives points to the joints of a chain by their way `at` along it; `places` are the ways of the joints. The change from
    one joint to the next takes the length of a bone, so that the cloth bends softly."""
    n = len(places)
    step = (places[-1] - places[0]) / (n - 1)
    x = np.interp(at, [places[0] - step, *places, places[-1] + step], np.arange(-1, n + 1, dtype=float), left=-9) - .5
    x = np.where(x < 0, x / .7, x)  # what lies on the shoulder stays there
    lo = np.floor(np.clip(x, -1, n - 1)).astype(int)
    f = soft(np.clip(x - lo, 0, 1), 0., 1.)
    out = np.zeros((len(w), count), np.float32)
    out[:, :w.shape[1]] = w
    share = np.stack([np.where(lo == k, 1 - f, 0) + np.where(lo == k - 1, f, 0) for k in range(n)], 1)
    share[lo == n - 1] = np.eye(n)[-1]
    out *= (1 - share.sum(1))[:, None]
    for k, j in enumerate(joints): out[:, j] += share[:, k]
    return out


def soft_line(points, count):
    """An even line through points (Catmull-Rom). Gives places and the way along."""
    q = np.array(points, float)
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))])
    way = np.linspace(0, d[-1], 400)
    i = np.clip(np.searchsorted(d, way, side="right") - 1, 0, len(d) - 2)
    t = ((way - d[i]) / (d[i + 1] - d[i]))[:, None]
    p0, p1, p2, p3 = q[np.maximum(i - 1, 0)], q[i], q[i + 1], q[np.minimum(i + 2, len(q) - 1)]
    c = .5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3)
    l = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(c, axis=0), axis=1))])
    even = np.linspace(0, l[-1], count)
    return np.stack([np.interp(even, l, c[:, k]) for k in range(3)], 1), even


def gamcha(person, below, shade, style="wrapped", width=.68, rows=84, cols=50, seed=7, longer=0.):
    """A thin checked cotton cloth in many fine folds. wrapped: once around the neck, one end in front, one on the back;
    neck: both ends in front; shoulder: only over the left shoulder. Small fringes at both ends. below: what is worn under it."""
    s = person.skeleton
    under = Surface(*merge(below))
    n0, ch = s.head["neck"], s.head["chest"]
    k = (n0[1] - person.floor) / 1.42
    at = lambda x, y, z: n0 + np.array([x, y, z]) * k
    ways = dict(
        wrapped=[at(-.055, -.36 - longer, -.21), at(-.062, -.22, -.185), at(-.078, -.06, -.125), at(-.088, .045, -.03), at(-.055, .075, .055), at(.02, .080, .075), at(.080, .060, .02), at(.082, .005, -.07),
                 at(.030, -.055, -.150), at(-.045, -.035, -.150), at(-.108, .030, -.075), at(-.128, .055, .01), at(-.128, .0, .105), at(-.120, -.13, .150), at(-.110, -.30 - longer, .165)],
        neck=[at(-.085, -.42 - longer, -.21), at(-.085, -.25, -.195), at(-.088, -.07, -.130), at(-.092, .040, -.03), at(-.055, .075, .055), at(.0, .080, .072), at(.055, .075, .055), at(.092, .040, -.03), at(.088, -.07, -.130),
              at(.085, -.25, -.195), at(.085, -.34 - longer, -.205)],
        shoulder=[at(-.10, -.36 - longer, -.21), at(-.105, -.20, -.19), at(-.112, -.03, -.125), at(-.118, .058, -.02), at(-.120, .035, .075), at(-.115, -.12, .150), at(-.110, -.34 - longer, .165)])
    centre, along = soft_line(ways[style], rows)
    length = along[-1]
    axis = np.array([n0[0], 0, n0[2] - .01])
    way = unit(np.gradient(centre, axis=0))
    out = centre - axis
    out[:, 1] = 0
    up = np.clip((centre[:, 1] - n0[1] + .01) / .06, 0, 1)[:, None]
    if style == "wrapped":  # across the breast it lies on the slope below the throat, not upright like a wall
        up = np.maximum(up, (.95 * np.exp(-((along / length - .56) / .11) ** 4))[:, None])
    out = unit(unit(out) * (1 - .55 * up) + np.array([0, 1., 0]) * .75 * up)
    out = unit(out - way * (out * way).sum(1, keepdims=True))
    across = np.cross(way, out)
    thin = 7
    t = np.linspace(-.5, .5, thin)
    flat = np.interp(along / length, [0, .16, .3, .7, .84, 1], [.150, .115, .080, .080, .115, .150]) * k
    p = centre[:, None] + across[:, None] * (t[None] * flat[:, None])[..., None] + out[:, None] * .014
    faces = grid_faces(rows, thin)
    lie = np.stack(np.broadcast_arrays(along[:, None], t[None] * flat[:, None], 0.), -1).reshape(-1, 3)
    cloth = Cloth(p.reshape(-1, 3), faces, lie, bend=.12, shear=.3)
    # What lies on top keeps more distance.
    over = np.interp(along / length, [0, .52, .60, 1], [0, 0, 1, 1]) if style == "wrapped" else 0 * along
    thick = np.repeat(.007 + .013 * over, thin)
    cloth.hold(np.nonzero(np.abs(np.repeat(centre[:, 1], thin) - centre[:, 1].max()) < .012)[0])
    cloth.run(110, under, thick, damping=.06, inner=6, friction=.45)
    cloth.pin[:] = False
    cloth.run(40, under, thick, damping=.25, inner=6, friction=.9)
    cloth.smooth(3, .4)
    cloth.p = push_out(cloth.p, under, thick)
    q = cloth.p.reshape(rows, thin, 3)
    n = normals(cloth.p, cloth.tris).reshape(rows, thin, 3)
    if (n * out[:, None]).sum() < 0: n = -n
    # Many folds along the cloth: ridges that wander, open towards the ends and lie close at the neck.
    rng = np.random.default_rng(seed)
    u = np.linspace(0, 1, cols)
    ridges = 6
    wander = lambda size, count: np.stack([np.interp(along, np.linspace(0, length, count), rng.normal(0, size, count)) for _ in range(ridges + 1)], 1)
    phase = wander(.16, 9)
    high = np.clip(.75 + wander(.35, 12), .15, 1.6)
    x = u[None] * ridges
    i0 = np.minimum(x.astype(int), ridges - 1)
    f = x - i0
    r = np.arange(rows)[:, None]
    shift = phase[r, i0] * (1 - f) + phase[r, i0 + 1] * f
    size = high[r, i0] * (1 - f) + high[r, i0 + 1] * f
    y = x + shift
    fold = np.abs((y % 1) - .5) * 2  # 1 at the valleys
    ridge = .5 + .5 * np.cos(np.pi * fold ** 1.15)  # round above and below
    lean = .13 * np.sin(2 * np.pi * y) / ridges
    A = np.clip(u[None] + lean, 0, 1)
    A = A + .015 * np.sin(along[:, None] * 23 + u * 5)
    tall = np.interp(along / length, [0, .12, .3, .7, .88, 1], [.55, .70, .46, .46, .70, .55]) * .0125 * k
    H = ridge * size * tall[:, None] + .0012 * np.sin(u[None] * 90 + along[:, None] * 40)
    H = H + np.sin(np.pi * np.clip(A, 0, 1)) * .010 * np.interp(along / length, [0, .3, .7, 1], [.2, 1, 1, .2])[:, None]
    # Loosely hanging ends are never level.
    f = np.clip(A, 0, 1) * (thin - 1)
    i0 = np.clip(f.astype(int), 0, thin - 2)
    f = (f - i0)[..., None]
    p = q[r, i0] * (1 - f) + q[r, i0 + 1] * f + unit(n[r, i0] * (1 - f) + n[r, i0 + 1] * f) * H[..., None]
    # Folds stay in front of the shirt, and what lies on top in front of what is below.
    g_ = grid_faces(rows, cols)
    q_ = push_out(p.reshape(-1, 3), under, .0045, .04, 3).reshape(p.shape)
    if style == "wrapped":
        first = int(np.searchsorted(along, length * .50))
        lower = Surface(q_[:first].reshape(-1, 3), triangles(grid_faces(first, cols)))
        if (normals(lower.p, lower.tris).reshape(first, cols, 3) * out[:first, None]).sum() < 0: lower = Surface(lower.p, lower.tris[:, ::-1])
        last = slice(first + 6, rows)
        q_[last] = push_out(q_[last].reshape(-1, 3), lower, .008, .06, 3).reshape(-1, cols, 3)
    move = smooth((q_ - p).reshape(-1, 3), triangles(g_), 2, .5).reshape(p.shape)
    p = p + move
    p = smooth(p.reshape(-1, 3), triangles(g_), 2, .4, np.repeat((np.arange(rows) < 3) | (np.arange(rows) > rows - 4), cols) * 1.)
    p = push_out(p, under, .0035, .04, 2).reshape(rows, cols, 3)
    p[:, :, 1] += (.022 * np.sin(u * 5 + 1) * np.interp(along, [0, .10, length - .10, length], [1, 0, 0, -1])[:, None]) * k
    p = p.reshape(-1, 3)
    faces = grid_faces(rows, cols)
    uv, uvfaces = grid_uv(rows, cols)
    uv = uv * [width, length * 1.12]
    long_ = length * 1.12
    if (normals(p, triangles(faces)).reshape(rows, cols, 3) * out[:, None]).sum() < 0: faces, uvfaces = faces[:, ::-1], uvfaces[:, ::-1]
    # Fringes: small bundles of threads.
    P, F, U, UF, a = [p], [faces], [uv], [uvfaces], len(p)
    b = len(uv)
    grid = p.reshape(rows, cols, 3)
    for row, inner, v in ((0, 1, 0.), (rows - 1, rows - 2, long_)):
        end, before = grid[row], grid[inner]
        d = unit(end - before)
        for m in range(0, cols - 1):
            for g in (.25, .75):
                e = end[m] * (1 - g) + end[m + 1] * g
                side = unit(end[m + 1] - end[m]) * .0014
                w0 = unit(d[m] + np.array([rng.normal(0, .12), -1.1, rng.normal(0, .12)]))
                tip = e + w0 * rng.uniform(.016, .026) * k
                P.append(np.array([e - side, e + side, tip + side * .5, tip - side * .5]))
                F.append(np.array([[a, a + 1, a + 2, a + 3]]))
                uu = (m + g) / (cols - 1) * width
                U.append(np.array([[uu, v], [uu + .002, v], [uu + .002, v + .004], [uu, v + .004]]))
                UF.append(np.array([[b, b + 1, b + 2, b + 3]]))
                a, b = a + 4, b + 4
    p, faces, uv, uvfaces = np.concatenate(P), np.concatenate(F), np.concatenate(U), np.concatenate(UF)
    line = cloth.p.reshape(rows, thin, 3).mean(1)
    w = carry(p, under, weights_of(below), triangles(faces[:(rows - 1) * (cols - 1)]), 10)  # it moves with the shirt below
    w = np.pad(w, ((0, 0), (0, len(s.names) - w.shape[1])))
    on = np.concatenate([np.repeat(along, cols), np.repeat([0., length], (cols - 1) * 8)])
    hang_at = ch[1] + .035 * k
    ends = [("scarf_l", along, on, 0)] if style != "neck" else [("scarf_l", along, on, 0)]
    ends.append(("scarf_r", along[::-1], length - on, rows - 1))
    for name, _, way_, last in ends:
        mine = np.arange(rows) if last == 0 else np.arange(rows)[::-1]  # from the end inwards
        k0 = int(np.argmax(line[mine, 1] > hang_at))
        start = along[mine[k0]] if last == 0 else length - along[mine[k0]]
        if start < .06: continue
        places = np.linspace(start, 0, 5)  # way from the end
        rows_ = [int(mine[np.argmin(np.abs((along[mine] if last == 0 else length - along[mine]) - v))]) for v in places]
        j = chain(person, name, "chest", line[rows_[:4]])
        s.tail[f"{name}4"] = line[rows_[4]]
        free = np.where(way_ <= start * 1.35, start - way_, -9.)  # grows towards the end
        w = hang(w, j, free, start - places[:4], len(s.names))
    g = Garment(p, faces, uv, uvfaces, w, shade, 1.)
    g.size = (width, long_)
    return g


def strap(person, under, start, end, over, width=.034, shade=None, rows=110, thick=.004):
    """A strap from `start` around the body through the places `over` to `end`, pulled tight."""
    key = np.array([start, *over, end], float)
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(key, axis=0), axis=1))])
    c = np.stack([np.interp(np.linspace(0, d[-1], rows), d, key[:, i]) for i in range(3)], 1)
    for _ in range(12): c[1:-1] = c[1:-1] * .5 + (c[2:] + c[:-2]) * .25
    middle = np.array([under.p[:, 0].mean() * 0, 0, under.p[:, 2].mean()])
    way = unit(np.gradient(c, axis=0))
    out = c - middle
    out[:, 1] = 0
    top = np.exp(-((c[:, 1] - c[:, 1].max()) / .06) ** 2)
    out = unit(out) * (1 - top)[:, None] + np.array([0, 1, 0]) * top[:, None]
    out = unit(out - way * (out * way).sum(1, keepdims=True))
    across = np.cross(way, out)
    cols = 4
    t = np.linspace(-.5, .5, cols) * width
    p = (c[:, None] + across[:, None] * t[None, :, None]).reshape(-1, 3)
    cloth = Cloth(p, grid_faces(rows, cols), bend=.5, shear=.8)
    highest = int(np.argmax(c[:, 1]))
    q = push_out(p, under, thick, .1, 3)
    lies = np.arange((highest - 2) * cols, (highest + 3) * cols)
    cloth.p[lies] = q[lies]
    cloth.hold(np.r_[0:cols, len(p) - cols:len(p), lies], None)
    cloth.goal = cloth.p.copy()
    # Along the strap it gets shorter until it lies tight; across it keeps its width.
    wide = np.abs(cloth.edges[:, 1] - cloth.edges[:, 0]) < cols

    def pull(q, f):
        length = np.linalg.norm(np.diff(q.p.reshape(rows, cols, 3).mean(1), axis=0), axis=1).sum()
        if f < .7 and length < 1.03 * q.rest[~wide].sum() * (d[-1] / first): q.rest[~wide] *= .996
    first = cloth.rest[~wide].sum()
    cloth.run(170, under, thick, damping=.15, inner=8, friction=0, reach=.2, look=3, move=pull, gravity=2)
    cloth.p = push_out(cloth.p, under, thick)
    uv, uvfaces = grid_uv(rows, cols)
    length = np.linalg.norm(np.diff(cloth.p.reshape(rows, cols, 3).mean(1), axis=0), axis=1).sum()
    uv = uv * [width, length]
    return Garment(cloth.p, cloth.faces, uv, uvfaces, carry(cloth.p, person.body, person.w), shade)


def boxy(size, segments=(8, 6, 4), round_=.3, bulge=.25):
    """A soft box, such as a bag or a pouch: a cube pushed towards a ball. uv in metres, six islands."""
    P, F, U, UF, n, un = [], [], [], [], 0, 0
    size = np.asarray(size, float)
    place = 0.
    for axis in range(3):
        for sign in (-1, 1):
            i, j = [(2, 1), (0, 2), (0, 1)][axis]
            a, b = segments[i], segments[j]
            y, x = np.mgrid[0:b + 1, 0:a + 1]
            q = np.zeros(((a + 1) * (b + 1), 3))
            q[:, i], q[:, j], q[:, axis] = x.ravel() / a * 2 - 1, y.ravel() / b * 2 - 1, sign
            P.append(q)
            f = grid_faces(b + 1, a + 1)
            uv, uf = grid_uv(b + 1, a + 1)
            t = q[f[0]]
            if np.cross(t[1] - t[0], t[2] - t[0])[axis] * sign < 0: f, uf = f[:, ::-1], uf[:, ::-1]
            F.append(f + n)
            U.append(uv * [size[i], size[j]] + [place, 0])
            place += size[i] + 1
            UF.append(uf + un)
            n += len(q)
            un += len(uv)
    p = np.concatenate(P)
    ball = p / np.maximum(np.linalg.norm(p, axis=1, keepdims=True), 1e-9)
    edge = np.abs(p) ** 6
    p = p * (1 - round_ * (np.sort(np.abs(p), 1)[:, 1:2] ** 8) * .28) + ball * 0
    fat = (1 - p[:, 0:1] ** 2 * .9) * (1 - p[:, 1:2] ** 2 * .9)
    p[:, 2:3] *= 1 + bulge * fat
    # One point for equal places, so that the light is smooth over the corners.
    key, first, at = np.unique(np.round(p, 5), axis=0, return_index=True, return_inverse=True)
    return p[first] * size / 2, at.reshape(-1)[np.concatenate(F)], np.concatenate(U), np.concatenate(UF)


def rigid(person, points, faces, uv, uvfaces, joint, shade, scale=1.):
    w = np.zeros((len(points), len(person.skeleton.names)), np.float32)
    w[:, person.skeleton.index[joint]] = 1
    return Garment(points, faces, uv, uvfaces, w, shade, scale)


# --- Hiding the body under the clothes -------------------------------------------------------------------------------

def covered(points, normal, garment, reach=.12, rim=.008):
    """Points of the body with cloth in front of them that are not close to the rim of the cloth."""
    tris = triangles(garment.faces)
    s = Surface(garment.p, tris)
    tri, share, place, n, d = s.find(points)
    ahead = ((place - points) * normal).sum(1)
    near = np.linalg.norm(place - points, axis=1)
    inside = (d < .004) & (near < reach) & (ahead > -.5 * near)
    out = np.concatenate([garment.p[c] for c in borders(tris)] or [np.zeros((1, 3)) + 9])
    from people_mesh import nearest
    # Skin that comes out of a sleeve is closest to its rim, however far away it is.
    return inside & (nearest(points, out)[1] > rim) & (nearest(place, out)[1] > .006)


# --- One picture for all clothes of a person ---------------------------------------------------------------------------

class Pixels:
    """What a painter gets: places in the own uv of the garment, on the body, and random numbers."""

    def __init__(self, uv, p, n, rng, step):
        self.uv, self.p, self.n, self.rng, self.step = uv, p, n, rng, step

    def noise(self, cell, seed=0, octaves=4):
        """Smooth noise over the body, cell in metres."""
        out, a, total = 0, 1., 0
        for k in range(octaves):
            f = self.p / (cell / 2 ** k) + seed * 17.3 + k * 5.1
            i = np.floor(f).astype(int)
            t = f - i
            t = t * t * (3 - 2 * t)
            v = 0
            for dx in (0, 1):
                for dy in (0, 1):
                    for dz in (0, 1):
                        h = ((i[:, 0] + dx) * 73856093 ^ (i[:, 1] + dy) * 19349663 ^ (i[:, 2] + dz) * 83492791 ^ seed * 2654435) & 0xffffff
                        h = ((h * 1103515245 + 12345) >> 8 & 0xffff) / 32767.5 - 1
                        v = v + h * (t[:, 0] if dx else 1 - t[:, 0]) * (t[:, 1] if dy else 1 - t[:, 1]) * (t[:, 2] if dz else 1 - t[:, 2])
            out, total, a = out + a * v, total + a, a * .5
        return (out / total * 1.6).astype(np.float32)


def dress(person, garments, path, name, size, shadow):
    """Packs all garments into one picture and paints it. `shadow` gives the light that reaches each point (0..1)."""
    material = f"people_{getattr(person, 'like', person.name)}_{name}"
    uv, label, scale, n = [], [], [], 0
    for g in garments:
        t = triangles(g.uvfaces)
        l = islands(t, len(g.uv))
        q, c = g.uv[t], g.p[triangles(g.faces)]
        a, b = q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]
        drawn = np.bincount(l[t[:, 0]], np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]), l.max() + 1)
        real = np.bincount(l[t[:, 0]], np.linalg.norm(np.cross(c[:, 1] - c[:, 0], c[:, 2] - c[:, 0]), axis=1), l.max() + 1)
        uv.append(g.uv)
        label.append(l + n)
        scale.append(np.sqrt(real / np.maximum(drawn, 1e-12)) * g.scale)
        n += l.max() + 1
    old, label, scale = np.concatenate(uv), np.concatenate(label), np.concatenate(scale)
    new = pack(old, label, scale, gap=.008)
    # Islands may lie on their side: normals turn with them.
    first = np.full(n, 0)
    lo, hi = np.full((n, 2), 9e9), np.full((n, 2), -9e9)
    np.minimum.at(lo, label, old)
    np.maximum.at(hi, label, old)
    turned = ((hi - lo)[:, 0] > (hi - lo)[:, 1])[label]
    colour, bump = np.zeros((size * size, 3), np.float32), np.tile(np.float32([0, 0, 1]), (size * size, 1))
    rough, occ, full = np.full(size * size, .85, np.float32), np.ones(size * size, np.float32), np.zeros(size * size, bool)
    parts, at = [], 0
    rng = np.random.default_rng(sum(map(ord, person.name)))
    for g, light in zip(garments, shadow):
        m = slice(at, at + len(g.uv))
        q = Part(material, g.p, g.faces, new[m], g.uvfaces, g.w)
        parts.append(q)
        corner = Part("old", g.p, g.faces, np.stack([np.arange(len(g.uv)), turned[m]], 1).astype(float), g.uvfaces, g.w)
        ids = corner.uv[:, 0].astype(int)
        # The same corners in the same order: both parts have equal keys.
        paint = Paint(q.uv, q.tris, size)
        px = Pixels(paint.value(g.uv[ids].astype(np.float32)), paint.value(q.p.astype(np.float32)), unit(paint.value(q.n.astype(np.float32))), rng, 1 / size)
        c, nn, r = g.shade(px)
        t = paint.value(corner.uv[:, 1].astype(np.float32)) > .5
        nn = np.where(t[:, None], np.stack([nn[:, 1], -nn[:, 0], nn[:, 2]], 1), nn)
        colour[paint.at], bump[paint.at], rough[paint.at], full[paint.at] = c, nn, r, True
        occ[paint.at] = .22 + .78 * paint.value(light[q.at].astype(np.float32))  # thin cloth is never black inside
        at += len(g.uv)
    from people_mesh import spread
    f = full.reshape(size, size)
    grow = max(size // 128, 6)
    if getattr(person, "like", person.name) != person.name: return join(parts)
    save_image(path / material, srgb(spread(colour.reshape(size, size, 3), f, grow)), 90)
    save_normals(path / (material + "_normal"), unit(spread(bump.reshape(size, size, 3), f, grow)), 90)
    save_image(path / (material + "_packed"), spread(np.stack([occ, rough, 0 * rough], -1).reshape(size, size, 3), f, grow), 86, True)
    return join(parts)


def join(parts):
    out = parts[0]
    for q in parts[1:]:
        k = len(out.p)
        out.p, out.n, out.uv = np.concatenate([out.p, q.p]), np.concatenate([out.n, q.n]), np.concatenate([out.uv, q.uv])
        j = max(out.w.shape[1], q.w.shape[1])
        out.w = np.concatenate([np.pad(w, ((0, 0), (0, j - w.shape[1]))) for w in (out.w, q.w)])
        out.tris = np.concatenate([out.tris, q.tris + k])
        out.at = np.concatenate([out.at, q.at])
    return out


def light_of(points, normal, tris, directions=64, size=384, sphere=False):
    """Share of the sky that each point sees, 0 to 1: depth pictures of the whole person from many sides."""
    i = np.arange(directions) + .5
    y = 1 - (2 if sphere else 1.25) * i / directions  # mostly from above, some from the side and below
    r, a = np.sqrt(np.maximum(1 - y * y, 0)), i * 2.399963
    dirs = np.stack([r * np.cos(a), y, r * np.sin(a)], 1)
    seen, total = np.zeros(len(points)), np.zeros(len(points))
    centre = points.mean(0)
    reach = np.linalg.norm(points - centre, axis=1).max() * 1.02
    for d in dirs:
        a, s, t = frame(d, [.31, .2, .93] if abs(d[2]) < .9 else [1, 0, 0])
        q = points - centre
        uv = np.stack([q @ s, q @ t], 1) / reach / 2 + .5
        h = (q @ a).astype(np.float32)
        order = np.argsort(h[tris].mean(1))  # the closest last, so that they stay
        paint = Paint(uv, tris[order], size)
        depth = np.full(size * size, -9e9, np.float32)
        depth[paint.at] = paint.value(h)
        xy = np.clip((uv * size).astype(int), 0, size - 1)
        free = depth[xy[:, 1] * size + xy[:, 0]] < h + .012
        w = np.maximum(normal @ d, 0) if normal is not None else 1.
        seen += free * w
        total += w
    return seen / np.maximum(total, 1e-6)


# --- Skirts: lungi, sari, the lower part of a long shirt ------------------------------------------------------------

WAYS, LEVELS = 8, 3  # chains of joints around the hips, joints in each


def around(cloud, y, t, offset, centre):
    """The tight string around everything at a height, from the back over the left side (-x) to the front."""
    ring, _ = outline(cloud, np.array([centre[0], y, centre[1]]), [0, 1, 0], [0, 0, 1], .036, 72, offset)
    a = np.arctan2(-(ring[:, 0] - centre[0]), ring[:, 2] - centre[1]) % (2 * np.pi)
    o = np.argsort(a)
    r = np.hypot(ring[:, 0] - centre[0], ring[:, 2] - centre[1])
    return np.interp(np.asarray(t) % (2 * np.pi), np.concatenate([a[o] - 2 * np.pi, a[o], a[o] + 2 * np.pi]), np.tile(r[o], 3))


def skirt_joints(person, points, rows, t, hem):
    """Adds the chains to the skeleton, on the cloth: skirt_1_1 at the back, then over the left side."""
    s = person.skeleton
    cols = len(t)
    q = points.reshape(rows, cols, 3)
    y = q[:, :, 1].mean(1)
    names = []
    start = s.head["hips"][1] - .03
    for w in range(WAYS):
        away = np.abs((t - w / WAYS * 2 * np.pi + np.pi) % (2 * np.pi) - np.pi)
        k = [int(np.argmin(np.abs(y - v))) for v in np.linspace(start, hem, LEVELS + 1)]
        near = away < np.pi / WAYS * .8
        chain(person, f"skirt_{w+1}_", "hips", [q[i, near].mean(0) for i in k[:LEVELS]])
        names.append([s.index[f"skirt_{w+1}_{i}"] for i in range(1, LEVELS + 1)])
        s.tail[f"skirt_{w+1}_{LEVELS}"] = q[k[LEVELS], near].mean(0)
    return names


def skirt_weights(person, points, turn_, names, hem, base_weights):
    s = person.skeleton
    out = np.zeros((len(points), len(s.names)), np.float32)
    start = s.head["hips"][1] - .03
    step = (start - hem) / LEVELS
    f = np.clip((start + step * .25 - points[:, 1]) / step, 0, LEVELS - .001)  # 0: the hips, 1: the first joint ...
    a = turn_ / (2 * np.pi) * WAYS
    a0 = np.floor(a).astype(int) % WAYS
    fa = soft(a - np.floor(a), 0, 1)
    k = np.floor(f).astype(int)
    fk = soft(f - k, .1, .9)
    r = np.arange(len(points))
    names = np.array(names)
    for w, share in ((a0, 1 - fa), ((a0 + 1) % WAYS, fa)):
        low = np.where(k > 0, names[w, np.maximum(k - 1, 0)], -1)
        high = names[w, np.minimum(k, LEVELS - 1)]
        on = low >= 0
        np.add.at(out, (r[on], low[on]), (share * (1 - fk))[on])
        np.add.at(out, (r, high), share * fk)
    left = 1 - out.sum(1)
    out[:, :base_weights.shape[1]] += base_weights * left[:, None]
    return out


def skirt(person, under, waist, hem, wide, shade, folds, rows=46, cols=112, gap=.012, steps=110, thick=.006, joints=True, scale=1., slit=None, dense=None, pinned=2):
    """A tube of cloth from the waist (metres above the lowest point of the body) to the hem, `wide` around at the hem.

    folds(t, d): inwards and outwards waves, -1..1, for the angle t (0 back, pi front) and the way down d (0..1)."""
    floor = person.floor
    s = person.skeleton
    top, low = waist + floor, hem + floor
    c = np.array([0., s.head["hips"][2] + .005])
    legs = np.concatenate([under.p, person.p[np.unique(person.faces)]])
    ok = np.abs(legs[:, 0]) < np.where(legs[:, 1] > s.head["hips"][1] - .02, .215, .34)  # without the arms
    legs = legs[ok]
    t = np.linspace(0, 2 * np.pi, cols, endpoint=False)
    if dense:  # (angle, half width, how many times more columns)
        fine = np.linspace(0, 2 * np.pi, 4001)
        many = np.cumsum(1 + (dense[2] - 1) * np.exp(-np.abs((fine - dense[0]) / dense[1]) ** 6))
        t = np.interp(np.arange(cols) / cols, (many - many[0]) / (many[-1] - many[0]), fine)
    d = np.linspace(0, 1, rows)
    y = top + (low - top) * d
    r = np.array([around(legs, v, t, gap * (.35 if i == 0 else 1), c) for i, v in enumerate(y)])
    # Cloth does not go in again below the widest place.
    for i in range(1, rows): r[i] = np.maximum(r[i], r[i - 1] * (1 - .10 / rows))
    for _ in range(3): r = (np.roll(r, 1, 1) + 2 * r + np.roll(r, -1, 1)) / 4
    way = np.stack([-np.sin(t), 0 * t, np.cos(t)], 1)
    ring = lambda q: np.linalg.norm(np.diff(np.concatenate([q, q[:, :1]], 1), axis=1), axis=2).sum(1)
    wave = folds(t[None], d[:, None]) * np.ones((rows, cols))
    size = np.full(rows, .004)
    want = np.interp(d, [0, .12, 1], [0, wide * .72, wide])
    want[0] = 0
    p = None
    for _ in range(12):  # waves as high as the width of the cloth asks for
        rr = r + wave * size[:, None]
        p = np.stack([c[0] + way[None, :, 0] * rr, np.repeat(y[:, None], cols, 1), c[1] + way[None, :, 2] * rr], 2)
        size = np.clip(size * np.where(ring(p) < want, 1.35, .8), .0012, .06)
        size[0] = .001
        size = np.convolve(np.pad(size, 2, mode="edge"), np.ones(5) / 5, "valid")
    flat = p.reshape(-1, 3)
    faces = grid_faces(rows, cols, True)
    faces = faces[:, ::-1]  # the ring goes the other way round
    cloth = Cloth(flat, faces, bend=.30, shear=.35)
    cloth.hold(np.arange(cols * pinned))
    body = under
    if steps:
        cloth.run(steps, body, thick, damping=.05, inner=6, friction=.25, reach=.10)
        cloth.run(25, body, thick, damping=.3, inner=6, friction=.8, reach=.10)
        cloth.smooth(1, .25)
        cloth.p = push_out(cloth.p, body, thick)
    q = cloth.p
    ang = np.arctan2(-(q[:, 0] - c[0]), q[:, 2] - c[1]) % (2 * np.pi)
    flat_angle = np.tile(t, rows)
    base_w = carry(q, person.body, person.w, cloth.tris, 6)
    if joints:  # True: new chains; or those of the cloth below, with the height of their ends
        if joints is True: joints = skirt_joints(person, q, rows, t, low + .01), low + .01
        w = skirt_weights(person, q, flat_angle, *joints, base_w)
    else: w = base_w
    uv, uvfaces = grid_uv(rows, cols, True)
    uvfaces = uvfaces[:, ::-1]
    uv = uv * [wide, np.linalg.norm(np.diff(q.reshape(rows, cols, 3), axis=0), axis=2).sum(0).mean()]
    if slit is not None:
        keep = ~slit(flat_angle[faces[:, 0]], (faces[:, 0] // cols) / rows)
        faces, uvfaces = faces[keep], uvfaces[keep]
    g = Garment(q, faces, uv, uvfaces, w, shade, scale)
    g.rows, g.cols, g.top, g.joints = rows, cols, top, joints
    g.length = uv[:, 1].max()
    return g


def body_of(person):
    f = person.faces[person.keep]
    return Garment(person.p, f, person.uv, person.uvfaces[person.keep], person.w, None).compact()


def gathers(seed, places=None, sharp=2.2):
    """Waves for `skirt`: soft folds of different width; `places`: more of them around these angles."""
    rng = np.random.default_rng(seed)
    centre = np.cumsum(rng.uniform(.16, .46, 40))
    centre = centre[centre < 2 * np.pi - .1] if places is None else np.sort(np.concatenate([centre[centre < 2 * np.pi - .1], places]))
    w = rng.uniform(.06, .15, len(centre))
    start = rng.uniform(-.25, .35, len(centre))
    lean = rng.normal(0, .10, len(centre))
    size = rng.uniform(.5, 1.1, len(centre))

    def f(t, d):
        out = 0
        for c, b, s, l, k in zip(centre, w, start, lean, size):
            x = (t - c - l * d + np.pi) % (2 * np.pi) - np.pi
            b = b * (.7 + .8 * d)
            grow = np.clip((d - s) / .3, 0, 1)
            out = out + k * grow * (np.exp(-np.abs(x / b) ** sharp) - .35 * np.exp(-np.abs(x / b / 2.2) ** 2))
        return out
    return f


def pleats(seed, count=7, at=np.pi, half=.42, depth=1.):
    """Flat folds side by side in front, as in a sari, with soft gathers elsewhere."""
    soft_ = gathers(seed)

    def f(t, d):
        x = (t - at) / half
        on = soft(-np.abs(x), -1.08, -.92)
        k = (x + 1) / 2 * count
        saw = k - np.floor(k)
        fold = np.where(saw < .74, saw / .74, (1 - saw) / .26)
        open_ = .25 + .75 * np.clip(d * 1.6, 0, 1)
        return on * (fold * 1.5 - .45) * depth * open_ + (1 - on) * soft_(t, d) * 1.0
    return f


def fitted(person, choose, shade, offset=.004, steps=10, scale=1., loosen=0.):
    """Close clothes made from the body itself: blouse, vest. choose(points): which points belong to it."""
    b = person.keep & ~person.is_head
    f, u = person.faces[b], person.uvfaces[b]
    ok = choose(person.p, person.w)[f].all(1)
    f, u = f[ok], u[ok]
    piece = islands(triangles(f), len(person.p))[f[:, 0]]
    f, u = f[piece == np.bincount(piece).argmax()], u[piece == np.bincount(piece).argmax()]  # only the largest piece
    used, at = np.unique(f, return_inverse=True)
    g = Garment(person.p[used] + person.normal[used] * offset, at.reshape(f.shape), person.uv, u, person.w[used], shade, scale).compact()
    t = triangles(g.faces)
    rim = np.zeros(len(g.p))
    q = g.p.copy()
    for c in borders(t):  # a hem runs in an even line, not along the corners of the body's mesh
        rim[c] = 1
        c = c[:-1] if c[0] == c[-1] else c
        for _ in range(14): q[c] = q[c] * .4 + (q[np.roll(c, 1)] + q[np.roll(c, -1)]) * .3
    q = smooth(q, t, steps, .5, rim)
    if loosen: q = q + normals(q, t) * loosen * (1 - rim)[:, None]
    g.p = push_out(q, person.body, offset, .06, 3)
    e = np.nonzero(rim)[0]  # the hem lies on the skin, so that nobody looks in
    _, _, place, n, _ = person.body.find(g.p[e])
    g.p[e] = place + n * .0035
    g.p = push_out(smooth(g.p, t, 2, .5, rim), person.body, .0035, .06, 2)
    g.w = person.body.take(person.w, *person.body.find(g.p)[:2])  # it follows exactly what lies below it
    inner = rim.copy()
    for _ in range(3): np.maximum.at(inner, t.ravel(), np.repeat(inner[t].max(1), 3))
    g.under = used[inner == 0]  # points of the body that nobody sees
    return g


def sari_end(person, below, shade, length_back=.62, rows=80, cols=38, wide=(.34, .56), size=None, veiled=False):
    """The end of a sari: from the right hip over the breast and the left shoulder, hanging down at the back.
    `veiled`: it stops behind the shoulder, below the veil, which is the rest of it."""
    f, s = person.floor, person.skeleton
    under = Surface(*merge(below))
    k = size or (s.head["neck"][1] - f) / 1.33
    c = np.array([0., s.head["hips"][2] + .005])
    cloud = under.p[np.abs(under.p[:, 0]) < .185 * k]
    # Way of the upper and of the lower edge: angle (0 back, 1 front, going over the left side) and height for a woman of 1.6 m.
    table = [(2.24, .985, 2.24, .86), (2.0, .99, 2.0, .80), (1.74, 1.00, 1.74, .765), (1.50, 1.075, 1.44, .81), (1.26, 1.185, 1.12, .885), (1.04, 1.262, .86, .99), (.79, 1.318, .66, 1.12)]
    up, low, off = [], [], []
    for a1, y1, a2, y2 in table:
        for out, a, y in ((up, a1, y1), (low, a2, y2)):
            y = f + y * k
            r = around(cloud, y, [a * np.pi], .016, c)[0]
            out.append([c[0] - np.sin(a * np.pi) * r, y, c[1] + np.cos(a * np.pi) * r])
    neck, arm = s.head["neck"], s.head["upperarm_l"]
    top = max(arm[1] + .065, neck[1] - .01)
    for x1, x2, dy, z in ((.42, .86, -.055, -.075), (.46, .92, .018, .0), (.44, .92, -.045, .085)):
        up.append([arm[0] * x1, top + dy + .012, arm[2] * .5 + neck[2] * .5 + z])
        low.append([arm[0] * x2, top + dy - .012, arm[2] * .5 + neck[2] * .5 + z])
    last = np.array(up[-1]), np.array(low[-1])
    for i, (a1, a2, y) in enumerate(((.03, .34, 1.17), (-.02, .37, 1.0), (-.03, .38, .84), (-.03, .38, 1.17 - length_back))):
        for out, a in ((up, a1), (low, a2)):
            yy = f + y * k
            r = around(cloud, max(yy, f + .83 * k), [a * np.pi], .024, c)[0] + .006
            out.append([c[0] - np.sin(a * np.pi) * r, yy, c[1] + np.cos(a * np.pi) * r])
    up, low = np.array(up), np.array(low)
    mid = (up + low) / 2
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(mid, axis=0), axis=1))])
    way = np.linspace(0, d[-1], rows)

    def curve(q):
        # Soft through all points (Catmull-Rom).
        i = np.clip(np.searchsorted(d, way, side="right") - 1, 0, len(d) - 2)
        t = ((way - d[i]) / (d[i + 1] - d[i]))[:, None]
        p1, p2 = q[i], q[i + 1]
        p0, p3 = q[np.maximum(i - 1, 0)], q[np.minimum(i + 2, len(q) - 1)]
        return .5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3)
    U, L = curve(up), curve(low)
    t = np.linspace(0, 1, cols)
    base_ = U[:, None] * (1 - t[None, :, None]) + L[:, None] * t[None, :, None]
    p = push_out(base_.reshape(-1, 3), under, .014, .2, 3).reshape(rows, cols, 3)
    along = np.gradient(p, axis=0)
    across = np.gradient(p, axis=1)
    n = unit(np.cross(across, along))
    if (n * (p - np.array([c[0], 0, c[1]])) * [1, 0, 1]).sum() < 0: n = -n
    at = way / way[-1]
    flat = np.interp(at, [0, .35, .55, 1], [wide[0], wide[0] * 1.25, wide[1] * .95, wide[1]])
    rng = np.random.default_rng(11)
    count = 8
    slip = np.stack([np.interp(way, np.linspace(0, way[-1], 7), rng.normal(0, .02, 7)) for _ in range(count + 1)], 1)
    x = t[None] * count + np.array([np.interp(t * count, np.arange(count + 1), slip[i] * count) for i in range(rows)])
    saw = x - np.floor(x)
    fold = np.where(saw < .7, saw / .7, (1 - saw) / .3) - .4
    size_ = np.full(rows, .003)
    shoulder = d[len(table) + 1] / d[-1]
    for _ in range(16):
        q = p + n * (fold * size_[:, None])[..., None]
        l = np.linalg.norm(np.diff(q, axis=1), axis=2).sum(1)
        size_ = np.clip(size_ * np.where(l < flat, 1.25, .8), .0006, np.interp(at, [0, .12, .4, shoulder - .08, shoulder, shoulder + .08, 1], [.006, .012, .02, .015, .009, .015, .02]))
        size_ = np.convolve(np.pad(size_, 3, mode="edge"), np.ones(7) / 7, "valid")
    q = p + n * ((fold + .4) * size_[:, None])[..., None]
    faces = grid_faces(rows, cols)
    cloth = Cloth(q.reshape(-1, 3), faces, bend=.25, shear=.3)
    row = np.repeat(np.arange(rows), cols)
    shoulder = d[len(table) + 1] / d[-1]
    on = np.abs(at[row] - shoulder) < .035
    # The upper edge is fastened to the blouse, so that the cloth covers the whole front.
    edge = (np.tile(np.arange(cols), rows) < 2) & (at[row] < shoulder)
    cloth.hold(on | (row < 3) | edge)
    cloth.run(70, under, .008, damping=.08, inner=6, friction=.5)
    cloth.run(20, under, .008, damping=.4, inner=6, friction=.9)
    cloth.smooth(1, .3)
    p = cloth.p = push_out(cloth.p, under, .013, .05, 3)
    if ((p - [c[0], 0, c[1]]) * normals(p, cloth.tris) * [1, 0, 1]).sum() < 0: faces = faces[:, ::-1]
    w = carry(p, under, weights_of(below), cloth.tris, 10)
    w = np.pad(w, ((0, 0), (0, len(s.names) - w.shape[1])))
    line = p.reshape(rows, cols, 3).mean(1)
    if veiled:
        rows = int(np.nonzero((at > shoulder) & (line[:, 1] < top - .13))[0][0])
        p, w = p[:rows * cols], w[:rows * cols]
        faces = faces[(faces < rows * cols).all(1)]
        uv, uvfaces = grid_uv(rows, cols)
        g = Garment(p, faces, uv * [wide[1], way[rows - 1] * 1.02], uvfaces[:, ::-1] if faces[0, 0] != 0 else uvfaces, w, shade)
        g.size = (wide[1], way[-1] * 1.02)
        return g
    down = np.nonzero((at > shoulder) & (line[:, 1] < s.head["chest"][1] + .08))[0]
    ways = np.linspace(at[down[0]], 1, 5)
    j = chain(person, "sari_end", "chest", [line[int(np.argmin(np.abs(at - v)))] for v in ways[:4]])
    s.tail["sari_end4"] = line[-1]
    w = hang(w, j, at[row], ways[:4], len(s.names))
    uv, uvfaces = grid_uv(rows, cols)
    uv = uv * [wide[1], way[-1] * 1.02]
    if faces[0, 0] != 0: uvfaces = uvfaces[:, ::-1]
    g = Garment(p, faces, uv, uvfaces, w, shade)
    g.size = (wide[1], way[-1] * 1.02)
    return g


def veil(person, below, shade, rows=50, cols=52, wide=.82, hem=.80):
    """The end of the sari over the head: from the hair line back over the knot, open at the face, on both shoulders,
    and in one piece down to the hip, where it ends in a straight hem. `below`: what it lies on; `hem`: its height for a woman of 1.6 m."""
    s, under = person.skeleton, Surface(*merge(below))
    k = (s.head["hips"][1] - person.floor) / .90
    eye = (s.head["eye_l"] + s.head["eye_r"]) / 2
    a = np.linspace(-1, 1, cols)
    across = a * wide / 2
    c = np.array([0, s.head["head"][1] + .075, eye[2] + .105])  # middle of the skull
    crown = .125 * (np.pi / 2 + .2)
    long_ = crown + c[1] + .012 + .125 * np.cos(np.pi / 2 + .2) - (person.floor + hem * k)
    way = np.linspace(0, long_, rows)
    # Over the head an arch that opens downwards, each row further back; on the back a sheet with soft folds, whose
    # borders keep their width.
    inner = np.minimum(np.abs(across), wide / 2 - .07) / (wide / 2 - .07)
    half = .205 * k
    sheet = np.sign(across) * np.where(inner < 1, inner * (half - .07), half - .07 + np.abs(across) - (wide / 2 - .07))
    p = np.zeros((rows, cols, 3))
    for i, w in enumerate(way):
        ang = min(w / .125, np.pi / 2 + .2)  # over the crown, then down the back
        r = np.interp(w, [0, .12, .3, .8], [.098, .108, .125, .15])
        bow = np.clip(across / r, -np.pi / 2, np.pi / 2)
        side = r * (np.cos(bow) - 1) - np.maximum(np.abs(across) - r * np.pi / 2, 0)
        b, low = soft(w, .18, .55), 1 - soft(w, .18, long_ - .16)
        p[i, :, 0] = r * np.sin(bow) * (1 - b) + sheet * b
        p[i, :, 1] = c[1] + .125 * np.cos(ang) + .012 + side * (1 - .25 * min(w / .3, 1)) * low - max(w - crown, 0)
        p[i, :, 2] = c[2] - .03 + .125 * np.sin(ang) + .02 * a ** 2 * (1 - b) - .05 * b * a ** 2 + b * .012 * np.cos(np.pi * 5 * a) * (inner < 1)
    flat = p.reshape(-1, 3).copy()
    p = push_out(flat.copy(), under, .008, .15, 3)
    first = np.arange(2 * cols)[np.abs(np.tile(across, 2)) < .09]  # the edge lies on the hair
    _, _, place, n, _ = under.find(p[first])
    p[first] = place + n * .006
    faces = grid_faces(rows, cols)
    cloth = Cloth(p, faces, flat, bend=.10, shear=.25)
    row, col = np.repeat(np.arange(rows), cols), np.tile(np.arange(cols), rows)
    cloth.hold((row < 2) & (np.abs(across[col]) < .09))
    thick = np.interp(way[row], [.3, long_], [.009, .022])  # further from the hip, which moves by itself
    # Little weight: the whole cloth hangs on a few points and must not grow longer.
    cloth.run(150, under, thick, gravity=2.5, damping=.06, inner=10, friction=.3, reach=.12)
    cloth.run(30, under, thick, gravity=2.5, damping=.35, inner=10, friction=.9, reach=.12)
    cloth.smooth(3, .35)
    # The hem lies at one height; what is missing or too much is shared by the cloth above it.
    last = cloth.p[-cols:, 1]
    cloth.p[:, 1] += (person.floor + hem * k - last)[col] * soft(way[row], .30, long_)
    p, tris = push_out(cloth.p, under, thick), cloth.tris
    line = p.reshape(rows, cols, 3)[:, cols // 2 - 6:cols // 2 + 6].mean(1)
    n = normals(p, tris)
    uv, uvfaces = grid_uv(rows, cols)
    if ((p - c) * n).sum() < 0: faces, uvfaces = faces[:, ::-1], uvfaces[:, ::-1]
    w = smooth(carry(p, under, weights_of(below)), tris, 12, .5)
    # Around the head it follows the head, not the jaw or the ears.
    near = soft(p[:, 1], s.head["neck"][1] + .02, s.head["head"][1] + .03)[:, None]
    only = np.zeros_like(w)
    only[:, s.index["head"]] = 1
    w = w * (1 - near) + only * near
    # Below the shoulder blades it swings a little: on the joints that the free end of a sari has without a veil.
    free = way[np.nonzero(line[:, 1] < s.head["chest"][1] + .06)[0][0]]
    ways = np.linspace(free, long_, 5)
    j = chain(person, "sari_end", "chest", [line[int(np.argmin(np.abs(way - v)))] for v in ways[:4]])
    s.tail["sari_end4"] = line[-1]
    w = np.pad(w / w.sum(1, keepdims=True), ((0, 0), (0, len(s.names) - w.shape[1])))
    w = w * .78 + hang(w, j, way[row], ways[:4], len(s.names)) * .22
    g = Garment(p, faces, uv * [wide, long_], uvfaces, w, shade)
    g.size = (wide, long_)
    return g


def cap(person, shade, visor_shade, lift=.050, tilt=9):
    """A soft field cap with a short peak."""
    s = person.skeleton
    face = np.unique(person.faces[person.is_head & person.keep])
    q = person.p[face]
    eye = (s.head["eye_l"] + s.head["eye_r"]) / 2
    a = np.radians(tilt)
    axis = np.array([0, np.cos(a), np.sin(a)])
    middle = np.array([0, eye[1] + lift, eye[2] + .085])
    cols = 48
    rings = []
    for h, extra, small in ((-.004, .0045, 1), (0, .0080, 1), (.014, .0085, 1), (.030, .0085, 1), (.050, .0080, .985), (.066, .0060, .93), (.078, .0, .80), (.085, .0, .54), (.087, .0, .22)):
        o = middle + axis * h
        ring, _ = outline(q, middle + axis * min(h, .045), axis, [1, 0, 0], .012, cols, extra)
        ring = ring - (middle + axis * min(h, .045))
        rings.append(o + ring * small)
    p = np.array(rings)
    rng = np.random.default_rng(2)
    t = np.linspace(0, 2 * np.pi, cols, endpoint=False)
    for i in range(4, 9): p[i] += axis * ((.004 * np.sin(t * 3 + i) + .003 * np.sin(t * 7 + 2 * i)) * (1 if i < 8 else .4))[:, None]
    p = p.reshape(-1, 3)
    n = len(rings)
    faces = grid_faces(n, cols, True)
    uv, uvfaces = grid_uv(n, cols, True)
    uv = uv * [.60, .20]
    top = len(p)
    p = np.concatenate([p, [middle + axis * .088]])
    i = np.arange(cols)
    last = (n - 1) * cols
    faces = np.concatenate([faces, np.stack([last + i, np.full(cols, top), last + (i + 1) % cols, last + (i + 1) % cols], 1)])
    k = len(uv)
    disc = np.stack([.05 + .045 * np.cos(t), .30 + .045 * np.sin(t)], 1)
    uv = np.concatenate([uv, disc, [[.05, .30]]])
    uvfaces = np.concatenate([uvfaces, np.stack([k + i, np.full(cols, k + cols), k + (i + 1) % cols, k + (i + 1) % cols], 1)])
    nn = normals(p, triangles(faces))
    if ((p - middle) * nn).sum() < 0:
        flip = lambda x: np.where((x[:, 2] == x[:, 3])[:, None], x[:, [0, 2, 1, 1]], x[:, ::-1])
        faces, uvfaces = flip(faces), flip(uvfaces)
    crown = rigid(person, p, faces, uv, uvfaces, "head", shade)
    # Peak: from the front of the lowest ring forward and down.
    ring = np.array(rings)[1]
    front = np.argsort(np.arctan2(ring[:, 0], -(ring[:, 2] - middle[2])))
    ang = np.arctan2(ring[front, 0], -(ring[front, 2] - middle[2]))
    want = np.linspace(-1.12, 1.12, 21)
    edge = np.stack([np.interp(want, ang, ring[front, i]) for i in range(3)], 1)
    rows = []
    for f, down in ((0, 0), (.33, .004), (.7, .011), (1., .020)):
        reach = .046 * np.cos(want / 1.12 * np.pi / 2) ** .7 * f
        rows.append(edge + np.stack([np.sin(want) * reach * .45, -down * np.cos(want / 1.12 * np.pi / 2) - .002 * 0 * reach, -reach], 1))
    top_ = np.array(rows)
    low_ = top_ - [0, .0035, 0]
    both = np.concatenate([top_, low_[::-1]])
    v, uvf = grid_uv(8, 21)
    g = rigid(person, both.reshape(-1, 3), grid_faces(8, 21), v * [.24, .13], uvf, "head", visor_shade)
    nn = normals(g.p, triangles(g.faces))
    if nn[21 * 1 + 10][1] < 0: g.faces, g.uvfaces = g.faces[:, ::-1], g.uvfaces[:, ::-1]
    return [crown, g]


def worn_shoes(person, folder, shade, scale=1.):
    """Shoes of the pack; the person stands on their soles."""
    f = human.Fitted("clothes/" + folder)
    p = f.points(person.dm) * human.SCALE
    uv = np.stack([f.vt[:, 0], 1 - f.vt[:, 1]], 1)
    light = load_image(human.PACK / "clothes" / folder / f"{folder}_diffuse.png") @ np.array([.3, .59, .11], np.float32)
    detail = np.log(light + .03) - np.log(blur(light, 30) + .03)
    g = Garment(p, f.faces[0], uv, f.faces[1], f.weights(person.w), lambda q: shade(q, sample(detail[..., None], q.uv)[:, 0]), scale)
    g.hides = True
    used = np.unique(person.faces)
    feet = person.w[:, [person.skeleton.index[n] for n in ("foot_l", "foot_r", "toes_l", "toes_r")]].sum(1) > .3
    person.keep = person.keep & ~feet[person.faces].all(1)
    person.floor = min(person.floor, p[:, 1].min())
    return g
