"""Pictures of the ground: grass, the dry road and the muddy road, each with its bumps.

    python3 make_ground.py <folder of the project Sega-Rally-Demo>

The blades of grass and the grain of the gravel are pictures from that project (assets/textures).
Everything repeats without a seam: the noise is made of waves that fit into the picture.
"""
import os
import sys

import numpy as np
from PIL import Image

OUT = "../images/"
rng = np.random.default_rng(7)
source = os.path.join(sys.argv[1], "assets/textures/") if len(sys.argv) > 1 else None


def load(name, size):
    return np.asarray(Image.open(source + name).convert("RGB").resize(size, Image.LANCZOS), dtype=float)


def noise(h, w, low, high, slope=1.0):
    """-1 to 1; waves between `low` and `high` pixels long."""
    f = np.hypot(np.fft.fftfreq(h)[:, None], np.fft.rfftfreq(w)[None])
    band = ((f > 1 / high) & (f < 1 / low)) / np.maximum(f, 1e-9) ** slope
    n = np.fft.irfft2(np.fft.rfft2(rng.normal(size=(h, w))) * band, (h, w))
    return n / (np.abs(n).max() + 1e-9)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def pebbles(h, w, count, low, high):
    """Height and number of round stones."""
    height, which = np.zeros((h, w)), np.zeros((h, w))
    for i in range(count):
        r = low + (high - low) * rng.random() ** 3
        cx, cy = rng.random() * w, rng.random() * h
        k = int(r * 1.5) + 2
        ys, xs = np.arange(int(cy) - k, int(cy) + k + 1), np.arange(int(cx) - k, int(cx) + k + 1)
        a, e = rng.random() * 3.14, rng.uniform(0.65, 1)
        dx, dy = np.meshgrid(xs - cx, ys - cy)
        u, v = dx * np.cos(a) + dy * np.sin(a), (dy * np.cos(a) - dx * np.sin(a)) / e
        dome = np.sqrt(np.clip(1 - (u * u + v * v) / (r * r), 0, 1)) * r
        ix = np.ix_(ys % h, xs % w)
        higher = dome > height[ix]
        height[ix] = np.where(higher, dome, height[ix])
        which[ix] = np.where(higher, i % 97 + 1, which[ix])
    return height, which


def bumps(height, strength):
    gx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    gy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    n = np.stack([-gx, gy, np.ones_like(height)], 2)       # green points up, as in glTF
    return n / np.linalg.norm(n, axis=2, keepdims=True)


def save(name, rgb, quality=88):
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(OUT + name + ".jpg", quality=quality, subsampling=0 if "bumps" in name else 2)


def save_bumps(name, n):
    save(name, n * 127.5 + 127.5, 82)


# One repeat of the road is 15 x 30 metres: 68 pixels for each metre. The grass has the same scale and 7.5 x 7.5 metres.
W, H = 1024, 2048


def grass(h, w):
    light = np.tile(blade_light, (h // 256, w // 256))
    light = 0.45 + 0.55 * np.clip(light, 0, 1.9)
    light = light * (1 + 0.16 * noise(h, w, 24, 200))
    dry = step(0.05, 0.6, noise(h, w, 40, 260))[..., None]
    base = np.array([128, 146, 78]) * (1 - dry) + np.array([164, 156, 96]) * dry
    hue = np.tile(blade_hue, (h // 256, w // 256, 1))
    rgb = base * light[..., None] * (0.55 + 0.45 * hue / hue.mean((0, 1)))
    n = np.tile(blade_bumps, (h // 256, w // 256, 1)) * np.array([0.55, 0.55, 1])
    return rgb, n / np.linalg.norm(n, axis=2, keepdims=True)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    blades = load("grass_albedo.png", (256, 256))
    blade_light = blades.mean(2) / blades.mean()
    blade_hue = blades / np.maximum(blades.mean(2, keepdims=True), 1)
    blade_bumps = load("grass_normal.png", (256, 256)) / 127.5 - 1
    rgb, n = grass(512, 512)
    save("grass_ground", rgb)
    save_bumps("grass_ground_bumps", n)

    across = np.abs((np.arange(W) + 0.5) / W - 0.5)[None] * 15              # metres from the middle
    grain = load("ground_albedo.png", (512, 512)).mean(2)
    grain = np.tile(grain / grain.mean(), (H // 512, W // 512))
    turf, turf_bumps = grass(H, W)
    edge = across + 0.55 * noise(H, W, 30, 160) + 0.35 * noise(H, W, 5, 24)
    green = step(4.35, 4.95, edge)                                           # where the grass begins
    tufts = step(0.42, 0.6, noise(H, W, 14, 70)) * step(3.3, 4.6, edge)
    middle = step(0.62, 0.15, across + 0.3 * noise(H, W, 10, 60)) * 0.55     # grass between the wheels
    green = np.clip(np.maximum(green, np.maximum(tufts, middle * step(0.0, 0.3, noise(H, W, 8, 50)))), 0, 1)
    track = np.exp(-((across - 1.55 + 0.25 * noise(H, W, 120, 700)) / 0.62) ** 2)   # where everybody drives
    waves = noise(H, W, 60, 500)
    stones, which = pebbles(H, W, 13000, 1.3, 6.5)
    loose = np.clip(1 - 0.8 * track + 0.35 * noise(H, W, 20, 120), 0, 1)     # stones lie beside the tracks
    stones = stones * (loose > 0.36)
    fine = noise(H, W, 2, 9, 0.4)
    height = stones * 0.5 + fine * 1.4 + noise(H, W, 10, 60) * 5 - track * 6

    clay = np.array([176, 112, 74]) * (1 - track[..., None]) + np.array([198, 138, 96]) * track[..., None]
    dry = clay * (0.62 + 0.38 * grain)[..., None] * (1 + 0.13 * waves + 0.16 * fine)[..., None]
    lit = 0.72 + 0.42 * (which * 37 % 97) / 97
    stone = np.array([182, 134, 102]) * lit[..., None]
    dry = np.where((stones > 0.8)[..., None], stone * (0.7 + 0.3 * np.clip(stones / 3, 0, 1))[..., None], dry)
    save("road_dry", dry * (1 - green[..., None]) + turf * green[..., None])
    n = bumps(height, 0.3) * (1 - green[..., None]) + turf_bumps * green[..., None]
    save_bumps("road_dry_bumps", n / np.linalg.norm(n, axis=2, keepdims=True))

    # The forest road: ruts full of water, trampled clay, leaves.
    rut = np.exp(-((across - 1.35 + 0.35 * noise(H, W, 120, 700)) / 0.42) ** 2)
    wet = step(0.42, 0.9, 0.85 * rut + 1.1 * noise(H, W, 70, 420)) * step(4.2, 3.2, across)
    lumps = noise(H, W, 8, 46, 0.8)
    clay = np.array([116, 76, 52]) * (0.6 + 0.4 * grain)[..., None] * (1 + 0.24 * waves + 0.22 * lumps + 0.12 * fine)[..., None]
    pool = np.array([52, 38, 30])
    mud = clay * (1 - wet[..., None]) + pool * wet[..., None]
    leaves, leaf = pebbles(H, W, 5200, 3.5, 6.5)
    hue = np.array([[150, 96, 44], [170, 124, 52], [104, 112, 48], [128, 74, 40]])[(leaf % 4).astype(int)]
    shown = (leaves > 0.5) & (step(1.6, 3.6, across + 1.5 * noise(H, W, 40, 300)) > rng.random((1, 1)) * 0.5 + 0.2)
    mud = np.where(shown[..., None], hue * (0.75 + 0.3 * grain)[..., None], mud)
    green = np.clip(step(4.2, 5.3, edge), 0, 1)
    save("road_mud", mud * (1 - green[..., None]) + turf * green[..., None] * 0.92)
    height = lumps * 9 * (1 - wet) + fine * 1.2 * (1 - wet) - rut * 9 + leaves * 0.25 * shown
    n = bumps(height, 0.3) * (1 - green[..., None]) + turf_bumps * green[..., None]
    save_bumps("road_mud_bumps", n / np.linalg.norm(n, axis=2, keepdims=True))
    rough = 0.62 - 0.56 * wet
    rough = np.where(shown, 0.7, rough) * (1 - green) + 0.95 * green
    rough = Image.fromarray((np.clip(rough, 0, 1) * 255).astype(np.uint8)).resize((W // 2, H // 2), Image.BOX)
    Image.merge("RGB", (Image.new("L", rough.size, 255), rough, Image.new("L", rough.size, 0))).save(OUT + "road_mud_gloss.jpg", quality=88)
