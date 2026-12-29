"""Draw the HUD sprites at twice their screen size and synthesize the short sound effects."""
import math
from pathlib import Path
import wave

import numpy as np
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parents[1]
ink = "#20334c"
paper = "#fff8de"


def canvas(w, h):
    image = Image.new("RGBA", (w*2, h*2))
    return image, ImageDraw.Draw(image)


def save(image, name):
    image.save(root / "images" / (name + ".png"))


def lettering(draw, x, y, label, size, fill, stroke=0):
    font = ImageFont.truetype(str(root / "fonts/LilitaOne-Regular.ttf"), size*2)
    draw.text((x*2, y*2), label, font=font, anchor="mm", fill=fill, stroke_width=stroke*2, stroke_fill=ink)


def star(draw, x, y, radius, color):
    points = []
    for i in range(8):
        r = radius if i%2 == 0 else radius*.426
        points.append((x+r*math.cos(i*math.pi/4), y+r*math.sin(i*math.pi/4)))
    draw.polygon(points, fill=color)


def hud():
    for name in ("heart", "empty"):
        image, d = canvas(44, 44)
        for size, dy, color in [(1.18, 5, ink), (1.14, 1, paper), (.93, 1, "#fa4357" if name=="heart" else "#8c7c75")]:
            points = []
            for t in np.linspace(0, math.tau, 100):
                x = 16*math.sin(t)**3
                y = 13*math.cos(t)-5*math.cos(2*t)-2*math.cos(3*t)-math.cos(4*t)
                points.append((44+size*2*x, 38+dy-size*2*y))
            d.polygon(points, fill=color)
        if name == "heart":
            d.ellipse((22, 21, 33, 30), fill="#ffb6ac")
        save(image, name)
    image, d = canvas(140, 56)
    d.rounded_rectangle((24, 11, 279, 105), 49, fill=ink, outline=paper, width=4)
    for r, color in [(54, paper), (49, "#ff9912"), (44, "#ffe374"), (37, "#ffb622")]:
        d.ellipse((56-r, 56-r, 56+r, 56+r), fill=color)
    star(d, 56, 56, 34, "#fff8b6")
    save(image, "counter")

    for name in ("pause", "sound", "mute", "play"):
        image, d = canvas(54, 56)
        d.ellipse((1, 5, 107, 111), fill=ink)
        d.ellipse((1, 0, 107, 105), fill=paper, outline=ink, width=4)
        if name == "pause":
            for x in (34, 59):
                d.rounded_rectangle((x, 30, x+14, 74), 6, fill=ink)
        elif name == "play":
            d.polygon([(39, 26), (39, 78), (79, 52)], fill=ink)
        else:
            d.polygon([(21, 43), (34, 43), (51, 29), (51, 75), (34, 61), (21, 61)], fill=ink)
            if name == "sound":
                for r in (21, 35):
                    d.arc((48-r, 52-r, 48+r, 52+r), -47, 47, fill=ink, width=6)
            else:
                d.line((62, 42, 82, 62), fill=ink, width=7)
                d.line((62, 62, 82, 42), fill=ink, width=7)
        save(image, name)
    image, d = canvas(400, 70)
    for y in (36, 32):
        lettering(d, 200, y, "Sunbell Ridge", 43, paper, 4)
    for x in (96, 704):
        star(d, x, 67, 29, ink)
        star(d, x, 67, 20, "#ffcf3d")
    save(image, "title")

    image, d = canvas(580, 63)
    d.rounded_rectangle((0, 0, 1159, 125), 61, fill=(26, 43, 67, 234), outline=paper, width=4)
    def key(x, w, text):
        d.rounded_rectangle((2*x, 31, 2*(x+w), 97), 13, fill="#e1bb88")
        d.rounded_rectangle((2*x, 28, 2*(x+w), 91), 13, fill=paper)
        lettering(d, x+w/2, 29, text, 18, ink)
    for i, letter in enumerate("WASD"):
        key(21+33*i, 29, letter)
    key(237, 68, "Space")
    key(387, 68, "Space")
    for x, text in [(188, "Move"), (343, "Jump"), (509, "Midair hop")]:
        lettering(d, x, 31, text, 20, paper)
    save(image, "guide")
    for name, w, h, color in [("panel", 420, 374, paper), ("button", 310, 54, "#fffefd")]:
        image, d = canvas(w, h)
        d.rounded_rectangle((0, 7, w*2-1, h*2-1), 53, fill=ink)
        d.rounded_rectangle((0, 0, w*2-1, h*2-9), 53, fill=color, outline=ink, width=5)
        save(image, name)
    image, d = canvas(32, 32)
    star(d, 32, 32, 31, "white")
    save(image, "spark")


def sound(name, frequency, duration, decay, sweep=0, ratios=((1, 1), (2, .23), (3, .07))):
    rate = 32000
    t = np.arange(int(rate * duration)) / rate
    phase = math.tau * (frequency*t + sweep*t*t/2)
    samples = sum(volume*np.sin(k*phase) for k, volume in ratios)
    samples *= np.exp(-decay*t) * np.minimum(1, t*300) * np.minimum(1, (duration-t)*32)
    with wave.open(str(root / "sounds" / (name + ".wav")), "wb") as out:
        out.setparams((1, 2, rate, 0, "NONE", ""))
        out.writeframes((samples*23000/np.max(np.abs(samples))).astype("<i2").tobytes())


if __name__ == "__main__":
    hud()
    sound("hop", 316, .19, 10, 2300)
    sound("coin", 1150, .39, 12, 86, ((1, 1), (1.5, .37), (2.01, .22)))
    sound("land", 132, .12, 28, -676)
    sound("fall", 522, .5, 4, -902)
    sound("bell", 438, 3.5, 1.65, ratios=((.5, .3), (1, 1), (1.51, .42), (2.008, .22), (2.67, .1)))
