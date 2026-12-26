"""Makes the small pictures of the interface. Needs Pillow."""
import math
import os

from PIL import Image, ImageDraw, ImageFilter

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "images")
S = 4  # drawn larger and made smaller for smooth edges


def save(name, image, size):
    image.resize(size, Image.LANCZOS).save(os.path.join(OUT, name + ".png"), optimize=True)


def new(w, h):
    image = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
    return image, ImageDraw.Draw(image)


def drop(draw, cx, cy, r, color, lean=0.0):
    """A flame: round below, pointed above."""
    points = []
    for i in range(61):
        a = math.pi * 2 * i / 60
        x, y = math.sin(a), -math.cos(a)
        if y < 0:
            x *= (1 + y) ** 0.75
            y *= 1.75
        points.append((cx + (x + lean * max(0, -y)) * r, cy + y * r))
    draw.polygon(points, fill=color)


def ember(name, full):
    image, d = new(44, 52)
    if full:
        drop(d, 22 * S, 33 * S, 17 * S, (52, 26, 34, 255), 0.08)
        drop(d, 22 * S, 33 * S, 14.5 * S, (240, 96, 44, 255), 0.08)
        drop(d, 22 * S, 36 * S, 10 * S, (255, 172, 66, 255), 0.05)
        drop(d, 22 * S, 39 * S, 5.5 * S, (255, 238, 178, 255))
    else:
        drop(d, 22 * S, 33 * S, 17 * S, (24, 28, 44, 200), 0.08)
        drop(d, 22 * S, 33 * S, 14 * S, (58, 66, 90, 220), 0.08)
    save(name, image, (44, 52))


def rounded(name, w, h, r, fill, line=None, width=2):
    image, d = new(w, h)
    d.rounded_rectangle((0, 0, w * S - 1, h * S - 1), r * S, fill=line or fill)
    if line:
        d.rounded_rectangle((width * S, width * S, (w - width) * S - 1, (h - width) * S - 1), (r - width) * S, fill=fill)
    save(name, image, (w, h))


if __name__ == "__main__":
    ember("ember_full", True)
    ember("ember_empty", False)
    rounded("key", 40, 40, 9, (250, 240, 218, 255), (112, 78, 58, 255), 3)
    rounded("key_wide", 88, 40, 9, (250, 240, 218, 255), (112, 78, 58, 255), 3)
    image, d = new(40, 40)
    d.ellipse((0, 0, 40 * S - 1, 40 * S - 1), fill=(112, 78, 58, 255))
    d.ellipse((3 * S, 3 * S, 37 * S - 1, 37 * S - 1), fill=(250, 240, 218, 255))
    save("button", image, (40, 40))
    rounded("panel", 560, 420, 26, (18, 24, 44, 232), (222, 172, 84, 255), 3)
    rounded("bubble", 760, 96, 22, (18, 24, 44, 214))

    # A soft arrow that shows the way to the next goal.
    image, d = new(36, 32)
    d.polygon([(2 * S, 3 * S), (34 * S, 3 * S), (18 * S, 28 * S)], fill=(52, 26, 34, 255))
    d.polygon([(7 * S, 6 * S), (29 * S, 6 * S), (18 * S, 23 * S)], fill=(255, 186, 84, 255))
    save("marker", image, (36, 32))

    # A small lantern for the counter.
    image, d = new(40, 52)
    d.polygon([(20 * S, 2 * S), (36 * S, 16 * S), (4 * S, 16 * S)], fill=(204, 122, 74, 255))
    d.rounded_rectangle((8 * S, 16 * S, 32 * S, 44 * S), 4 * S, fill=(66, 58, 74, 255))
    d.rounded_rectangle((12 * S, 20 * S, 28 * S, 40 * S), 3 * S, fill=(255, 206, 110, 255))
    d.rectangle((4 * S, 44 * S, 36 * S, 49 * S), fill=(204, 122, 74, 255))
    save("lantern", image, (40, 52))

    # Dark edges, to keep letters readable on snow.
    image = Image.new("RGBA", (320, 180), (0, 0, 0, 0))
    px = image.load()
    for y in range(180):
        for x in range(320):
            u, v = abs(x / 159.5 - 1), abs(y / 89.5 - 1)
            px[x, y] = (10, 14, 34, int(150 * min(1, max(0, (u ** 4 + v ** 4) * 0.62)) ** 1.2))
    image.save(os.path.join(OUT, "vignette.png"), optimize=True)
    image = Image.new("RGBA", (256, 64), (0, 0, 0, 0))
    ImageDraw.Draw(image).ellipse((30, 14, 226, 50), fill=(10, 14, 34, 190))
    image.filter(ImageFilter.GaussianBlur(9)).save(os.path.join(OUT, "shade.png"), optimize=True)
