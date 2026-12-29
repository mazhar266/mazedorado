"""Pictures of the screen elements, the signs of the co-driver, the skies, the tyre track, and the icon."""
import math
import os

import numpy as np
from PIL import Image, ImageDraw

from make_ground import noise, step

UI, I = "../ui/", "../images/"
S = 4


def panel():
    im = Image.new("RGBA", (660 * 2, 610 * 2), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([4, 4, 1315, 1215], 44, fill=(34, 25, 19, 226), outline=(228, 176, 92, 255), width=5)
    d.rounded_rectangle([20, 20, 1299, 1199], 34, outline=(228, 176, 92, 90), width=2)
    im.resize((660, 610), Image.LANCZOS).save(UI + "panel.png", optimize=True)


def shades():
    im = Image.new("RGBA", (420, 68), (0, 0, 0, 0))              # behind the words of the co-driver
    ImageDraw.Draw(im).rounded_rectangle([0, 0, 419, 67], 30, fill=(26, 19, 14, 178))
    im.resize((210, 34), Image.LANCZOS).save(UI + "plate.png", optimize=True)
    x, y = np.meshgrid(np.linspace(-1, 1, 256), np.linspace(-1, 1, 128))
    a = np.clip(1 - np.hypot(x, y), 0, 1) ** 0.8 * 150
    Image.fromarray(np.stack([a * 0 + 16, a * 0 + 11, a * 0 + 8, a], 2).astype(np.uint8)).save(UI + "shade.png", optimize=True)
    a = step(1.0, 0.25, np.linspace(0, 1, 256))[None].repeat(8, 0) * 205
    Image.fromarray(np.stack([a * 0 + 18, a * 0 + 12, a * 0 + 9, a], 2).astype(np.uint8)).save(UI + "side.png", optimize=True)
    x, y = np.meshgrid(np.linspace(-1, 1, 256), np.linspace(-1, 1, 144))
    a = step(0.75, 1.5, np.hypot(x, y)) * 72
    Image.fromarray(np.stack([a * 0 + 8, a * 0 + 6, a * 0 + 5, a], 2).astype(np.uint8)).save(UI + "vignette.png", optimize=True)


def signs():
    """Bends to the left; the game mirrors them for the right. 1 is a sharp bend, 6 a soft one."""
    colours = {1: (214, 54, 42), 2: (226, 92, 40), 3: (234, 142, 40), 4: (222, 176, 52), 5: (120, 164, 68), 6: (62, 146, 92)}
    n = 128 * S

    def plate(color):
        im = Image.new("RGBA", (n, n), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle([3 * S, 3 * S, n - 3 * S, n - 3 * S], 22 * S, fill=color + (255,), outline=(255, 246, 226, 255), width=5 * S)
        return im, d

    def arrow(d, points, width=15):
        """A line with a round start and a point at the end."""
        w = width * S
        points = [(x * S, y * S) for x, y in points]
        for (xa, ya), (xb, yb) in zip(points[:-1], points[1:]):
            for q in np.linspace(0, 1, 24):
                x, y = xa + (xb - xa) * q, ya + (yb - ya) * q
                d.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=(255, 250, 236, 255))
        x, y = points[0]
        d.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=(255, 250, 236, 255))
        (x0, y0), (x1, y1) = points[-3], points[-1]
        a = math.atan2(y1 - y0, x1 - x0)
        tip = 27 * S
        d.polygon([(x1 + math.cos(a) * tip, y1 + math.sin(a) * tip)] + [(x1 + math.cos(a + q) * tip * 0.86, y1 + math.sin(a + q) * tip * 0.86) for q in (2.0, -2.0)], fill=(255, 250, 236, 255))

    def bend(angle, radius, up):
        """Straight up, then an arc of this angle to the left; moved to the middle."""
        p = [(0, 0), (0, -up)]
        for t in np.linspace(0, math.radians(angle), 24)[1:]:
            p.append((-radius * (1 - math.cos(t)), -up - radius * math.sin(t)))
        p = np.array(p)
        a = math.radians(angle)
        tip = p[-1] + np.array([-math.sin(a), -math.cos(a)]) * 22
        everything = np.vstack([p, tip])
        return [tuple(v) for v in p - (everything.min(0) + everything.max(0)) / 2 + 64]
    for grade, (angle, radius, up) in {1: (100, 22, 34), 2: (84, 30, 30), 3: (66, 40, 28), 4: (48, 56, 26), 5: (32, 84, 22), 6: (18, 140, 20)}.items():
        im, d = plate(colours[grade])
        arrow(d, bend(angle, radius, up))
        im.resize((128, 128), Image.LANCZOS).save(UI + f"call_{grade}.png", optimize=True)
    im, d = plate(colours[1])
    arrow(d, bend(178, 21, 40), 14)
    im.resize((128, 128), Image.LANCZOS).save(UI + "call_hairpin.png", optimize=True)
    im, d = plate((60, 98, 150))                                 # jump
    d.polygon([(q * S, w * S) for q, w in ((18, 98), (62, 74), (62, 98))], fill=(255, 250, 236, 255))
    d.polygon([(q * S, w * S) for q, w in ((82, 98), (112, 98), (112, 90), (90, 90))], fill=(255, 250, 236, 255))
    arrow(d, [(40, 62), (56, 46), (72, 38), (84, 40)], 12)
    im.resize((128, 128), Image.LANCZOS).save(UI + "call_jump.png", optimize=True)
    im, d = plate((40, 126, 146))                                # water
    for k in range(3):
        p = [((20 + t * 88) * S, (44 + 21 * k + 7 * math.sin(t * 4 * math.pi)) * S) for t in np.linspace(0, 1, 60)]
        d.line(p, fill=(255, 250, 236, 255), width=9 * S, joint="curve")
    im.resize((128, 128), Image.LANCZOS).save(UI + "call_ford.png", optimize=True)
    im, d = plate((60, 52, 46))                                  # finish
    for a in range(6):
        for b in range(5):
            if (a + b) % 2 == 0:
                d.rectangle([(28 + a * 12) * S, (34 + b * 12) * S, (40 + a * 12) * S - 1, (46 + b * 12) * S - 1], fill=(255, 250, 236, 255))
    im.resize((128, 128), Image.LANCZOS).save(UI + "call_finish.png", optimize=True)


def track():
    """Two rows of blocks, dark and thin at the edges."""
    w, h = 64, 256
    a = np.zeros((h, w))
    yy, xx = np.mgrid[0:h, 0:w]
    for side in (1, -1):
        u = (xx - w / 2) * side
        block = ((yy + u * 0.5 * side) % 21 < 13) & (u > 2) & (u < 25)
        a += block * 1.0
    a = 0.55 * step(30, 24, np.abs(xx - w / 2 + 0.5)) + 0.45 * np.clip(a, 0, 1)
    a = a * (0.7 + 0.5 * noise(h, w, 6, 60)) * step(0, 10, yy) * step(h, h - 10, yy)
    rgb = np.full((h, w, 3), (62, 40, 28), dtype=float)
    Image.fromarray(np.concatenate([rgb, np.clip(a * 190, 0, 255)[..., None]], 2).astype(np.uint8)).save(I + "track.png", optimize=True)


def skies():
    """360 by 180 degrees. The middle of the picture is forward (-z), the sun stands where scripts/sky.lua puts it."""
    w, h = 2048, 1024
    u, v = (np.arange(w) + 0.5) / w, (np.arange(h) + 0.5) / h
    lon, lat = np.meshgrid((u - 0.5) * 2 * math.pi, (0.5 - v) * math.pi)
    d = np.stack([np.cos(lat) * np.sin(lon), np.sin(lat), -np.cos(lat) * np.cos(lon)], 2)

    def clouds(seed, scale, cover, soft):
        """Noise on a high plane, so that clouds get smaller towards the horizon. Repeats around the circle."""
        n = 1024
        r = np.random.default_rng(seed)
        f = np.hypot(np.fft.fftfreq(n)[:, None], np.fft.rfftfreq(n)[None])
        spectrum = np.fft.rfft2(r.normal(size=(n, n))) * (f > 1 / 700) / np.maximum(f, 1e-6) ** 1.75
        big = np.fft.irfft2(spectrum, (n, n))
        big = (big - big.mean()) / big.std()
        height = np.maximum(d[..., 1], 0.012) + 0.10
        px, pz = d[..., 0] / height * scale + n / 2, d[..., 2] / height * scale + n / 2
        ix, iz = np.floor(px).astype(int), np.floor(pz).astype(int)
        fx, fz = px - ix, pz - iz
        at = lambda a, b: big[b % n, a % n]
        c = (at(ix, iz) * (1 - fx) + at(ix + 1, iz) * fx) * (1 - fz) + (at(ix, iz + 1) * (1 - fx) + at(ix + 1, iz + 1) * fx) * fz
        return step(cover, cover + soft, c), c

    def sun(pitch, yaw):
        p, y = math.radians(pitch), math.radians(yaw)
        f = np.array([-math.sin(y) * math.cos(p), math.sin(p), -math.cos(y) * math.cos(p)])     # where the light goes to
        return np.clip((d * -f).sum(2), -1, 1)

    up = np.clip(d[..., 1], 0, 1)[..., None]
    haze = np.exp(-np.abs(d[..., 1]) * 9)[..., None]
    for name, pitch, yaw, zenith, low, glow, cover, soft, light, shade in (
            ("day", -38, 62, (66, 120, 182), (190, 212, 222), (255, 244, 220), 0.15, 1.1, (252, 252, 250), (150, 164, 180)),
            ("dusk", -9.5, -38, (52, 66, 118), (238, 158, 116), (255, 206, 130), 0.05, 1.3, (255, 184, 132), (112, 82, 112)),
            ("mist", -24, 118, (176, 190, 198), (214, 220, 218), (255, 250, 238), -0.4, 2.2, (226, 230, 228), (186, 194, 198))):
        base = np.array(zenith) * up ** 0.55 + np.array(low) * (1 - up ** 0.55)
        base = base * (1 - haze * 0.55) + np.array(low) * haze * 0.55
        c = sun(pitch, yaw)[..., None]
        base = base + (np.array(glow) - base) * np.clip(0.55 * np.clip(c, 0, 1) ** 9 + 0.7 * np.clip(c, 0, 1) ** 120, 0, 1)
        mask, value = clouds({"day": 5, "dusk": 9, "mist": 13}[name], 74, cover, soft)
        thick = step(cover + 0.4, cover + 2.0, value)[..., None]
        body = np.array(light) * (1 - thick * 0.75) + np.array(shade) * thick * 0.75
        body = body + (np.array(glow) - body) * np.clip(c, 0, 1) ** 6 * 0.55 * (1 - thick)
        mask = (mask * step(0.0, 0.10, d[..., 1]))[..., None] * 0.92
        rgb = base * (1 - mask) + body * mask
        disc = step(0.99945, 0.99975, c[..., 0])[..., None] * (1 - mask * 0.9)
        rgb = rgb * (1 - disc) + 255 * disc
        below = step(0.0, -0.12, d[..., 1])[..., None]
        ground = {"day": (112, 118, 92), "dusk": (92, 72, 66), "mist": (150, 154, 146)}[name]
        rgb = rgb * (1 - below) + np.array(ground) * below
        Image.fromarray(np.clip(rgb + dither(h, w), 0, 255).astype(np.uint8)).save(I + f"sky_{name}.jpg", quality=92)


def dither(h, w):
    return np.random.default_rng(1).uniform(-0.8, 0.8, (h, w, 1))


def icon():
    """A red road between green hills, and the sun."""
    n = 1024
    im = Image.new("RGB", (n, n), (104, 168, 200))
    d = ImageDraw.Draw(im)
    d.ellipse([610, 130, 850, 370], fill=(255, 214, 110))
    d.polygon([(0, 470), (260, 330), (520, 470), (760, 360), (1024, 480), (1024, 1024), (0, 1024)], fill=(62, 118, 70))
    d.polygon([(0, 560), (400, 500), (1024, 580), (1024, 1024), (0, 1024)], fill=(88, 148, 74))
    d.polygon([(470, 520), (520, 520), (640, 640), (520, 760), (900, 1024), (180, 1024), (330, 780), (520, 650)], fill=(188, 96, 58))
    d.polygon([(480, 700), (430, 760), (560, 1024), (520, 1024), (400, 770), (460, 700)], fill=(222, 150, 104))
    mask = Image.new("L", (n, n), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, n - 1, n - 1], 210, fill=255)
    im.putalpha(mask)
    im.resize((256, 256), Image.LANCZOS).save(I + "icon.png", optimize=True)


if __name__ == "__main__":
    os.makedirs(UI, exist_ok=True)
    panel()
    shades()
    signs()
    track()
    skies()
    icon()
