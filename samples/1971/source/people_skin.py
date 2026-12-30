"""Skin of the cast: colours, fine normals and roughness, painted in the UVs of the head and of the visible body."""
import numpy as np
from people_hair import line
from people_human import PACK, base
from people_mesh import (Paint, blur, height_to_normal, islands, load_image, noise, pack, sample, save_image, save_normals,
                         spread, triangles, unit)

HEAD = (.6375, 1 - .8225, .9985, 1 - .1455)  # part of the pictures of the pack: left, top, right, bottom
SKINS = {
    "young_man": "young_caucasian_male2/young_lightskinned_male_diffuse2", "young_man_dark": "young_african_male/young_darkskinned_male_diffuse",
    "young_man_b": "young_caucasian_male/young_lightskinned_male_diffuse", "young_man_c": "young_asian_male/young_lightskinned_male_diffuse3",
    "man": "middleage_caucasian_male/middleage_lightskinned_male_diffuse", "man_dark": "middleage_african_male/middleage_darkskinned_male_diffuse",
    "man_c": "middleage_asian_male/middleage_lightskinned_male_diffuse2",
    "old_man": "old_caucasian_male/old_lightskinned_male_diffuse", "old_man_dark": "old_african_male/old_darkskinned_male_diffuse",
    "young_woman": "young_caucasian_female/young_lightskinned_female_diffuse", "young_woman_dark": "young_african_female/young_darkskinned_female_diffuse",
    "young_woman_c": "young_asian_female/young_lightskinned_female_diffuse3",
    "woman": "middleage_caucasian_female/middleage_lightskinned_female_diffuse", "woman_dark": "middleage_african_female/middleage_darkskinned_female_diffuse",
    "old_woman": "old_caucasian_female/old_lightskinned_female_diffuse", "old_woman_dark": "old_african_female/old_darkskinned_female_diffuse",
}
_cache = {}


def linear(c): return np.where(np.asarray(c) <= .04045, np.asarray(c) / 12.92, ((np.asarray(c) + .055) / 1.055) ** 2.4)
def srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= .0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - .055)


def source(light, dark, share):
    """A brown skin between two photographs, linear. It keeps the darker folds, lips and lighter palms of both."""
    key = (light, dark, share)
    if key not in _cache:
        a, b = (linear(load_image(PACK / "skins" / (SKINS[n] + ".png"))) for n in (light, dark))
        _cache.clear()
        _cache[key] = np.exp((1 - share) * np.log(a + .004) + share * np.log(b + .004)).astype(np.float32) - .004
    return _cache[key]


def crop(img, box, width, height):
    y, x = np.mgrid[0:height, 0:width]
    u = box[0] + (x.reshape(-1) + .5) / width * (box[2] - box[0])
    v = box[1] + (y.reshape(-1) + .5) / height * (box[3] - box[1])
    return sample(img, np.stack([u, v], 1)).reshape(height, width, -1).astype(np.float32)


def soft(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Marks:
    """Where the parts of a face lie, measured on the plain base mesh, so the same for everybody."""

    def __init__(self, uv, tris, at, width, height):
        b = base()
        self.paint = Paint(uv, tris, width, height)
        self.at = at
        self.p = b.v
        self.lips = self.owner("oris")
        self.eyes = self.owner("orbicularis")

    def owner(self, start):
        b, w = base(), np.zeros(len(base().v))
        for bone, pairs in b.weights.items():
            if bone.startswith(start):
                a = np.array(pairs)
                w[a[:, 0].astype(int)] += a[:, 1]
        return w


def tone(color, target, box):
    """Moves the mean colour of a part of the picture to `target` (sRGB 0..255) and keeps all variation."""
    y0, y1, x0, x1 = box
    mean = np.exp(np.log(color[y0:y1, x0:x1] + 1e-3).mean((0, 1)))
    return color * (linear(np.array(target) / 255) / mean)


def head(who, path, uv, tris, at, size, light):
    """Paints the head. `uv` in 0..1 of the crop. `at`: point of the base mesh of each vertex.
    `light`: share of the sky that each vertex sees."""
    w, h = size // 2, size
    s = who["skin"]
    rng = np.random.default_rng(s.get("seed", 1))
    col = crop(source(*s["from"]), HEAD, w, h)
    k = size / 2048
    m = Marks(uv, tris, at, w, h)
    inner = m.paint.tri.reshape(h, w) >= 0
    for axis in (0, 1): inner = inner & np.roll(inner, 3, axis) & np.roll(inner, -3, axis)
    col = spread(np.where(inner[..., None], col, 0), inner, int(40 * k))
    col[col.sum(-1) == 0] = col[inner].mean(0)
    b = m.p  # decimetres of the plain mesh, front +z
    pic = lambda v, around=0.: m.paint.picture(m.paint.value(np.asarray(v, np.float32)[at]), around, 8)[..., 0]
    X, Y, Z = pic(b[:, 0]), pic(b[:, 1]), pic(b[:, 2])
    col = tone(col, s["tone"], (int(h * .44), int(h * .56), int(w * .42), int(w * .5)))
    lum = col @ np.array([.3, .59, .11], np.float32)
    # Heights: dark thin places are folds and pores.
    fine = np.log(lum + .01) - np.log(blur(lum, 9 * k) + .01)
    wide = np.log(blur(lum, 3 * k) + .01) - np.log(blur(lum, 26 * k) + .01)
    hairy = soft(blur(lum, 12 * k), .30 * lum[int(h * .5), int(w * .45)], .62 * lum[int(h * .5), int(w * .45)])  # 0 on the scalp
    front = soft(Z, .15, .75)
    lips = soft(pic(m.lips), .45, .8) * front * soft(-np.abs(X), -.31, -.25) * soft(Y, 6.44, 6.5) * soft(-Y, -6.84, -6.78)
    # Patches of colour: redder nose, cheeks and ears, yellower forehead, darker around the eyes.
    spots = noise((h, w), 190 * k, rng, 5)
    nose = np.exp(-((X / .22) ** 2 + ((Y - 6.95) / .2) ** 2)) * front
    cheek = np.exp(-(((np.abs(X) - .48) / .26) ** 2 + ((Y - 6.88) / .25) ** 2)) * front
    ears = soft(np.abs(X), .74, .84) * soft(Z, .02, .16) * soft(Y, 6.8, 6.95) * soft(-Y, -7.65, -7.5)
    red = (.8 * nose + .55 * cheek + .9 * ears) * s.get("red", 1) + .16 * spots
    col = col * (1 + red[..., None] * np.array([.15, -.05, -.07], np.float32))
    eye = np.exp(-(((np.abs(X) - .32) / .2) ** 2 + ((Y - 7.27) / .16) ** 2)) * front
    col = col * (1 - eye[..., None] * s.get("tired", .22) * np.array([.88, 1, .95], np.float32))
    col = col * (1 + .1 * noise((h, w), 34 * k, rng, 4)[..., None] * hairy[..., None] * np.array([.7, 1, 1.1], np.float32))
    # Sun on the nose and forehead, a darker neck.
    sun = np.clip(nose * .6 + np.exp(-((X / .6) ** 2 + ((Y - 7.75) / .3) ** 2)) * front * .4, 0, 1)
    col = col * (1 - .13 * sun[..., None] * np.array([.55, 1, 1.05], np.float32))
    neck = soft(-Y, -6.35, -5.9) * soft(-Z, -1.0, -.4)
    col = col * (1 - .20 * neck[..., None] * np.array([.9, 1, 1.05], np.float32))
    # Lips: brown and rose of the region instead of the pink of the photographs.
    want = linear(np.array(s.get("lips", (116, 66, 52))) / 255).astype(np.float32)
    flat = col / np.maximum(blur(col, 22 * k), 1e-4)
    col = col * (1 - lips[..., None] * .8) + want * np.clip(flat, .5, 1.5) * lips[..., None] * .8
    # Beard: short dark hairs under and on the skin.
    lower = soft(-(Y - .6 * np.maximum(np.abs(X) - .3, 0)), -6.76, -6.52) * soft(Z, -.2, .2) * soft(Y, 5.85, 6.15)
    lip = np.exp(-(((Y - 6.785) / .05) ** 2)) * soft(-np.abs(X), -.34, -.22) * front
    side = soft(np.abs(X), .58, .68) * soft(-Y, -7.3, -7.05) * soft(Y, 6.3, 6.6) * soft(Z, .3, .45) * soft(-Z, -.95, -.75)
    zone = np.clip(np.maximum.reduce([lower * s.get("chin", 1), lip * 1.05, side * .8]), 0, 1) * (1 - lips)
    zone = blur(zone, 6 * k) * (.8 + .3 * spots)
    grain = np.clip(rng.normal(0, 1, (h, w)).astype(np.float32), -2, 3)
    grain = .5 * blur(grain, 1) * 3 + .5 * grain
    amount = np.clip(zone, 0, 1) * s.get("beard", 0)
    dots = soft(grain, .9 - 1.1 * amount, 1.6 - .8 * amount) * soft(amount, .02, .2)
    shade = linear(np.array(s.get("beard_color", (42, 36, 36))) / 255).astype(np.float32)
    col = col * (1 - amount[..., None] * .34 * np.array([1.1, .95, .85], np.float32))
    col = col * (1 - dots[..., None] * .55) + shade * dots[..., None] * .55
    above = line(X, Y, Z, s.get("hairline", "man")) + .05 * noise((h, w), 26 * k, rng, 3)
    side = soft(np.abs(np.degrees(np.arctan2(np.abs(X), Z - .15))), 44, 62)  # short sides go over into the skin
    scalp = np.where(np.abs(X) < 1.2, soft(above, -.10 - .10 * side, .16 + .30 * side), 0) if s.get("cap") else 0 * X
    if s.get("hairline") == "woman": scalp = scalp * soft(above, .0, .16) * (1 - .92 * np.exp(-(X / .030) ** 4) * (Z > -.35))  # a line of skin at the parting
    behind = soft(above, -.45, -.1)  # single hairs of the photographs below our hairline fade out
    even = blur(np.where(hairy[..., None] > .8, col, 0), 14 * k) / np.maximum(blur((hairy > .8).astype(np.float32), 14 * k), .02)[..., None]
    fill = (1 - hairy) * (1 - scalp) * (blur((hairy > .8).astype(np.float32), 14 * k) > .03)
    col = col * (1 - fill[..., None] * .85) + even * fill[..., None] * .85
    if s.get("cap"):  # colour of the scalp under the hair
        cap = linear(np.array(s["cap"]) / 255).astype(np.float32)
        col = col * (1 - scalp[..., None] * .86) + cap * np.clip(flat, .4, 1.8) * scalp[..., None] * .86
    # Fine normals: folds of the photographs, soft wrinkles and pores.
    pores = noise((h, w), 7 * k, rng, 3, .8)
    age = s.get("wrinkles", .5)
    height = np.clip(fine, -.5, .35) * (1.6 + 1.2 * age) + np.clip(wide, -.6, .4) * (2 + 4 * age) + .10 * pores * hairy + .22 * dots
    height = height * (1 - .85 * np.maximum(1 - hairy, behind) * (1 - ears))
    height = height * (1 - .55 * lips) + lips * noise((h, w), 16 * k, rng, 3) * .18
    n = height_to_normal(blur(height, .8 * k) if k > .7 else height, 2.6 * k)
    # Roughness: oily forehead, nose and lips; dry cheeks.
    oil = np.clip(nose * 1.1 + np.exp(-((X / .5) ** 2 + ((Y - 7.75) / .25) ** 2)) * front * .7 - lip * .8 + eye * .35, 0, 1)
    rough = .58 - .13 * oil - .14 * lips + .1 * (1 - hairy) + .06 * spots + .10 * np.clip(-fine, 0, .6)
    drops = soft(noise((h, w), 9 * k, rng, 2), .55, .8) * np.clip(front * soft(Y, 6.9, 7.4) + .5 * nose, 0, 1) * s.get("sweat", .5)
    rough = rough - .10 * drops
    occ = np.clip(1 + 1.6 * np.clip(wide, -.5, 0), .4, 1) * m.paint.picture(m.paint.value(light.astype(np.float32)), 1, 8)[..., 0]
    save_image(path / f"people_{who['name']}_head", srgb(col), 91)
    save_normals(path / f"people_{who['name']}_head_normal", n)
    save_image(path / f"people_{who['name']}_head_packed", np.stack([occ, np.clip(rough, .2, .9), 0 * rough], -1), 86, True)
    glow = np.clip(ears * 1.0 + .5 * np.exp(-((X / .16) ** 2 + ((Y - 6.87) / .09) ** 2)) * front + .1, 0, 1)
    if who["name"] == "rafiq": save_image(path / "people_glow_data", blur(glow, 3 * k)[::4, ::4, None].repeat(3, 2), 85)
    return dict(glow=glow, mean=srgb(col[int(h * .44):int(h * .56), int(w * .42):int(w * .5)].mean((0, 1))))


def body_uv(uv, uvfaces, faces, points, size=1.):
    """New places for the islands of the visible body: hands and feet larger than arms and legs."""
    t = triangles(uvfaces)
    used, at = np.unique(t, return_inverse=True)
    t = at.reshape(-1, 3)
    label = islands(t, len(used))
    p = points[triangles(faces)]
    area = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1)
    q = uv[used][t]
    a, b = q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]
    flat = np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0])
    n = label.max() + 1
    real, drawn = np.bincount(label[t[:, 0]], area, n), np.bincount(label[t[:, 0]], flat, n)
    scale = np.sqrt(real / np.maximum(drawn, 1e-12))
    centre = np.array([uv[used][label == i].mean(0) for i in range(n)])
    hands = (centre[:, 1] > .8) & (centre[:, 0] > .35)
    feet = (centre[:, 1] > .8) & (centre[:, 0] < .37)
    mouth = (centre[:, 0] > .755) & (centre[:, 1] > .85)
    scale *= np.where(hands & ~mouth, 1.5, np.where(feet, 1.15, np.where(mouth, .6, 1)))
    return used, t, pack(uv[used], label, scale, gap=.012)


def body(who, path, uv, old, tris, size, part, light, worn):
    """Paints the visible rest of the skin: old pictures into new places."""
    s = who["skin"]
    rng = np.random.default_rng(s.get("seed", 1) + 50)
    src = source(*s["from"])
    hs = crop(src, HEAD, 512, 1024)
    mean = np.exp(np.log(hs[450:573, 215:256] + 1e-3).mean((0, 1)))
    ratio = linear(np.array(s["tone"]) / 255) / mean
    paint = Paint(uv, tris, size)
    col = paint.picture(sample(src, paint.value(old.astype(np.float32))) * ratio * s.get("limbs", .93), .2)
    k = size / 2048
    lum = col @ np.array([.3, .59, .11], np.float32)
    fine = np.log(lum + .01) - np.log(blur(lum, 7 * k) + .01)
    wide = np.log(blur(lum, 2 * k) + .01) - np.log(blur(lum, 18 * k) + .01)
    col = col * (1 + .09 * noise((size, size), 60 * k, rng, 5)[..., None] * np.array([.8, 1, 1.1], np.float32))
    dark = Paint(part.uv, part.tris, size)
    dark = dark.picture(dark.value(worn.astype(np.float32)), 0.) * .42
    col = col * (1 - dark * np.array([.85, 1.05, 1.1], np.float32))
    height = np.clip(fine, -.5, .4) * 2.2 + np.clip(wide, -.6, .5) * 3 + .1 * noise((size, size), 8 * k, rng, 3, .8)
    save_image(path / f"people_{who['name']}_skin", srgb(col), 89)
    save_normals(path / f"people_{who['name']}_skin_normal", height_to_normal(height, 2.2 * k), 90)
    paint = Paint(part.uv, part.tris, size // 2)
    occ = paint.picture(paint.value(light.astype(np.float32)), 1.)[..., 0]
    save_image(path / f"people_{who['name']}_skin_packed", np.stack([occ, .62 + .08 * noise(occ.shape, 40 * k, rng, 4), 0 * occ], -1), 86)


def brows_of(shape, seed, big=3):
    """Single hairs in the outline of a pair of brows: up at the nose, outwards along the arch, down at the end."""
    from PIL import Image, ImageDraw
    rng = np.random.default_rng(seed)
    n = len(shape)
    out = np.zeros((n, n), np.float32)
    full = np.r_[0, (blur(shape, 1.5) > .16).sum(1) > 6, 0].astype(int)
    for row, half in enumerate([slice(a, b) for a, b in zip(np.nonzero(np.diff(full) > 0)[0], np.nonzero(np.diff(full) < 0)[0]) if b - a > 14]):
        a = np.zeros_like(shape)
        a[half] = shape[half]
        a = blur(a, 1.5) > .16
        cols = np.nonzero(a.sum(0) > 3)[0]
        lo, hi = cols[0], cols[-1]
        high = a.sum(0).astype(float)
        first = row == 0  # the upper one has its end at the nose on the left
        y = np.array([np.nonzero(a[:, c])[0].mean() if high[c] else 0 for c in range(n)])
        smooth_ = lambda v: np.interp(np.arange(n), cols, np.convolve(np.pad(v[cols], 12, mode="edge"), np.ones(25) / 25, "valid"))
        y, high = smooth_(y), smooth_(high)
        im = Image.new("F", (n * big, n * big))
        d = ImageDraw.Draw(im)
        for _ in range(620):
            s = rng.uniform(0, 1) ** .9
            c = lo + (hi - lo) * (s if first else 1 - s)
            i = int(np.clip(c, 0, n - 1))
            across = np.clip(rng.normal(.10, .26), -.5, .55)  # 0 the middle, below it is denser
            out_ = 1 if first else -1
            slope = (y[min(i + 6, n - 1)] - y[max(i - 6, 0)]) / 12 * out_
            angle = np.interp(s, [0, .10, .3, .6, .85, 1], [78, 58, 34, 18, 0, -8]) * np.interp(across, [-.5, .5], [.2, 1.25]) + rng.normal(0, 7)
            angle = np.radians(angle) - np.arctan(slope)
            long_ = min(high[i], 42) * np.interp(s, [0, .3, 1], [.62, .95, 1.5]) * rng.uniform(.7, 1.15)
            p = np.array([c + rng.uniform(-3, 3), y[i] + across * high[i] * .92 + rng.uniform(-1, 1)])
            curl = rng.normal(-.25, .15)
            steps, w0 = 9, rng.uniform(.75, 1.35)
            ink = rng.uniform(.62, 1.) * np.interp(s, [0, .08, 1], [.6, 1, .9])
            for k in range(steps):
                t = k / steps
                q = p + np.array([np.cos(angle) * out_, -np.sin(angle)]) * long_ / steps
                w = max(w0 * (1 - t) ** .6 * big, 1)
                d.line([*(p * big), *(q * big)], fill=float(ink * (1 - .5 * t)), width=int(round(w)))
                p, angle = q, angle + curl / steps
        hairs = np.asarray(im.resize((n, n), Image.BOX), np.float32)
        under = blur(a.astype(np.float32), 7) * .20  # the skin below looks darker
        out = np.maximum(out, 1 - (1 - np.clip(hairs, 0, 1) * .95) * (1 - under))
    rgb = np.float32([.20, .155, .13]) * (.85 + .3 * noise((n, n), 60, rng, 2))[..., None]
    return np.concatenate([rgb, out[..., None]], -1)


def shared(path, brows):
    """Pictures that several people share: eyes, lashes, brows."""
    a = linear(load_image(PACK / "eyes" / "materials" / "brown_eye.png"))
    n, u0, v0 = 512, .7045, .2965  # the middle of the upper iris
    y, x = np.mgrid[0:n, 0:n]
    uv = np.stack([(x.ravel() + .5) / n - .5, (y.ravel() + .5) / n - .5], 1)
    e = sample(a, uv / 1.62 + [u0, v0]).reshape(n, n, 3)
    r = np.hypot(uv[:, 0], uv[:, 1]).reshape(n, n)
    lum = e @ np.array([.3, .59, .11])
    iris = soft(-r, -.192, -.178)
    brown = linear(np.array([88, 52, 28]) / 255) * np.clip(lum / np.maximum(lum[(r < .17) & (r > .1)].mean(), 1e-3), .1, 2.4)[..., None]
    white = e * linear(np.array([164, 145, 124]) / 255) / np.maximum(e[(r > .22) & (r < .3)].mean(0), 1e-3)
    white = white * (1 - .35 * soft(r, .27, .46))[..., None] * (1 - soft(r, .22, .42)[..., None] * np.array([.05, .24, .30]))
    c = white * (1 - iris[..., None]) + brown * iris[..., None]
    lid = 1 - .72 * soft(-uv[:, 1], .02, .17) - .12 * soft(uv[:, 1], .12, .24)  # shadow of the lids
    c = c * lid.reshape(n, n, 1)
    pupil = soft(-r, -.066, -.056)
    c = c * (1 - pupil[..., None]) + .002 * pupil[..., None]
    save_image(path / "people_eyes", srgb(c), 92)
    for name, file in [("people_lashes", "eyelashes/eyelashes01/eyelashes01")] + [(f"people_brows_{b[-3:]}", f"eyebrows/{b}/{b}") for b in brows]:
        q = load_image(PACK / (file + ".png"), "RGBA")
        if "brow" in name:
            save_image(path / name, brows_of(q[..., 3], int(name[-3:])))
            continue
        else: q[..., 3] = q[..., 3] ** 1.7 * .72
        full = q[..., 3] > .1
        rgb = spread(np.where(full[..., None], q[..., :3] * .55, 0), full, 24)
        rgb[rgb.sum(-1) == 0] = rgb[full].mean(0)
        save_image(path / name, np.concatenate([rgb, q[..., 3:]], -1))
    # Teeth: upper row, lower row, tongue below each other.
    rng = np.random.default_rng(6)
    n = 384
    y, x = np.mgrid[0:n, 0:n] / n
    c = np.zeros((n, n, 3), np.float32)
    for row, count in ((0, 14), (1, 16)):
        v = y * 3 - row
        m = (v >= 0) & (v < 1)
        wide = np.cumsum(np.r_[0, 1.25 - .45 * np.exp(-((np.arange(count) - (count - 1) / 2) / 4.) ** 2) * (1 if row else -.4)])
        wide = wide / wide[-1]
        i = np.clip(np.searchsorted(wide, x, side="right") - 1, 0, count - 1)
        f = (x - wide[i]) / (wide[i + 1] - wide[i])
        gap = np.exp(-(np.minimum(f, 1 - f) / .055) ** 2)
        tint_ = rng.uniform(.86, 1.06, count)[i]
        gum = soft(-(v - .30 - .10 * (2 * np.abs(f - .5)) ** 3), -.03, .03)
        tooth = linear(np.array([206, 188, 158]) / 255) * (tint_ * (1 - .75 * gap) * (.72 + .28 * np.clip(v * 1.3, 0, 1)))[..., None]
        t = tooth * (1 - gum[..., None]) + linear(np.array([138, 72, 66]) / 255) * gum[..., None] * (.8 + .2 * noise((n, n), 20, rng, 2))[..., None]
        c[m] = t[m]
    m = y * 3 >= 2
    c[m] = (linear(np.array([142, 78, 74]) / 255) * (1 + .22 * noise((n, n), 7, rng, 2))[..., None])[m]
    # The mouth shades them: dark towards the corners, the throat and the gums, never as bright as the skin.
    shade = .14 + .86 * np.exp(-(np.abs(x - .5) / .20) ** 3)
    tongue = y * 3 >= 2
    c *= np.where(tongue, .30, .50 * shade)[..., None]
    save_image(path / "people_teeth_packed", np.stack([np.where(tongue, .12, .10 + .30 * shade), np.where(tongue, .85, .55), 0 * x], -1), 88, True)
    save_image(path / "people_teeth", srgb(c), 90)
