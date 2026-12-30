"""Procedural alpha cutouts, cloth, signs, limewash, and tracks in the mud."""
import math
import random

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
from geometry import ROOT
from pictures import save_jpg, save_png

cache = ROOT.parents[1] / "build" / "1971-originals"

rng = random.Random(71)


def write(im, name):
    (save_png if im.mode == "RGBA" else save_jpg)(im, name)


def textiles():
    rng = np.random.default_rng(1971)
    y,x = np.indices((256,256))
    grain = rng.normal(0,8,(256,256)) + 6*np.cos(x*math.pi)+4*np.cos(y*math.pi)
    write(Image.fromarray(np.uint8(np.clip(220+grain,0,255))).convert("RGB"), "weave")


def culm():
    """One stem of bamboo as a strip, cut from a scan of many (ambientCG Bamboo001A), green and dry."""
    colour = np.asarray(Image.open(cache / "Bamboo001A_1K-JPG_Color.jpg").convert("RGB"), float)
    bump = np.asarray(Image.open(cache / "Bamboo001A_1K-JPG_NormalGL.jpg").convert("RGB"), float)
    level = bump[..., 0].mean(0)                                    # left sides look to the left, right sides to the right
    edges = [x for x in range(8, 1000) if level[x - 3] > 140 > level[x + 3] and level[x-8:x].mean() - level[x:x+8].mean() > 30]
    cuts = [x for i, x in enumerate(edges) if i == 0 or x - edges[i - 1] > 6]
    widest = max(zip(cuts, cuts[1:]), key=lambda c: c[1] - c[0])
    strip = lambda im: im.crop((widest[0] + 2, 0, widest[1] - 2, 1024)).resize((128, 1024), Image.LANCZOS)
    green = np.asarray(strip(Image.fromarray(np.uint8(colour))), float)
    half = np.concatenate([green, green[:, ::-1]], 1)               # goes around the stem without a seam
    # Seven joints in 2.6 metres: a dark scar, a swollen ring above it, white bloom below it that rain washes off.
    roll = np.random.default_rng(7)
    y, height = np.arange(1024.)[:, None], np.zeros((1024, 1))
    shade, bloom, wash = np.ones((1024, 1)), np.zeros((1024, 1)), roll.random((1, 256))
    wash = (np.roll(wash, 3, 1) + wash + np.roll(wash, -3, 1) + np.roll(wash, 9, 1)) / 4
    for i in range(7):
        d = (y - (i + .5) * 1024 / 7 - roll.uniform(-16, 16) + 512) % 1024 - 512          # positive: below the joint
        height += 5.5 * np.exp(-((d + 7) / 6.5) ** 2) - 3.5 * np.exp(-(d / 2.2) ** 2) + 2.4 * np.exp(-((d - 6) / 7.) ** 2)
        shade *= 1 - .62 * np.exp(-(d / 2.6) ** 2)
        bloom += np.where(d > 2, np.exp(-np.maximum(d - 2, 0) / 26), 0) * .75 + .3 * np.exp(-((d + 8) / 5) ** 2)
    fibres = 1 + .1 * (roll.random((1, 256)) - .5) + .05 * (roll.random((1024, 256)) - .5)
    bloom = np.clip(bloom * (.45 + .75 * wash), 0, .72)[..., None]
    grey = half.mean(2, keepdims=True)
    for name, colour in (("bamboo_culm", half * np.array([1.04, .98, .9])), ("bamboo_dry", np.clip(grey * np.array([1.32, 1.08, .74]) * .92 + 14, 0, 255))):
        colour = colour * (shade * fibres)[..., None]
        k = bloom * (1 if name == "bamboo_culm" else .3)
        colour = colour * (1 - k) + np.array([206, 212, 196.]) * k
        save_jpg(Image.fromarray(np.uint8(np.clip(colour, 0, 255))), name)
    slope = np.gradient(np.repeat(height, 256, 1) + 1.2 * fibres, axis=0)
    n = np.stack([np.zeros_like(slope), slope, np.full_like(slope, 1.6)], -1)
    save_jpg(Image.fromarray(np.uint8(127.5 + 127 * n / np.linalg.norm(n, axis=-1, keepdims=True))).resize((64, 1024)), "bamboo_culm_normal")


def school():
    """The black board with a lesson in chalk, and two open pages of the register with names that nobody can read."""
    roll = np.random.default_rng(8)
    y, x = np.mgrid[:512, :1024]
    cloud = lambda k: np.asarray(Image.fromarray(np.uint8(roll.random((512 >> k, 1024 >> k)) * 255)).resize((1024, 512), Image.BICUBIC), float) / 255 - .5
    dust = (cloud(3) * .4 + cloud(6) + cloud(7) * 1.3) * 17
    board = Image.fromarray(np.uint8(np.clip(np.array([38, 46, 42.]) + (dust + roll.normal(0, 2, x.shape))[..., None], 0, 255)))
    d = ImageDraw.Draw(board, "RGBA")
    face = lambda size: ImageFont.truetype(str(ROOT / "fonts/NotoSansBengali-Regular.ttf"), size)
    chalk = (226, 226, 214, 205)
    d.text((512, 74), "আজকের পাঠ", font=face(58), anchor="mm", fill=chalk)
    d.line((370, 118, 654, 116), fill=(226, 226, 214, 150), width=3)
    for i, line in enumerate(("অ   আ   ই   ঈ   উ   ঊ", "ক   খ   গ   ঘ   ঙ", "নদী      নৌকা      মাটি")):
        d.text((90, 178 + i * 84), line, font=face(52), anchor="lm", fill=chalk)
    hull = [(700 + 270 * t, 372 + 58 * math.sin(math.pi * t) ** .8 - 26 * (abs(t - .5) * 2) ** 4) for t in np.linspace(0, 1, 24)]
    d.line(hull, fill=chalk, width=4)
    d.line([(712, 384), (836, 398), (958, 384)], fill=chalk, width=3)
    d.arc((780, 340, 890, 440), 188, 352, fill=chalk, width=4)
    for k in range(4):
        d.arc((790 + k * 24, 344 + abs(k - 1.5) * 5, 806 + k * 24, 430), 190, 350, fill=(226, 226, 214, 120), width=2)
    d.line([(930, 330), (900, 470)], fill=chalk, width=4)
    for k in range(3):
        d.line([(690 + k * 90 + 12 * j, 462 + 4 * (j % 2)) for j in range(6)], fill=(226, 226, 214, 130), width=2)
    for _ in range(26):
        a, b = roll.uniform(60, 960), roll.uniform(330, 490)
        d.line((a, b, a + roll.uniform(20, 90), b + roll.uniform(-8, 8)), fill=(220, 220, 208, 24), width=int(roll.uniform(6, 16)))
    write(board.filter(ImageFilter.GaussianBlur(.6)), "board")
    page = Image.fromarray(np.uint8(np.clip(np.array([222, 204, 164.]) + (roll.normal(0, 3, (512, 768)) - 30 * np.exp(-np.abs(np.mgrid[:512, :768][1] - 384) / 22))[..., None], 0, 255)))
    d = ImageDraw.Draw(page, "RGBA")
    for side in (24, 408):
        for i in range(17):
            d.line((side, 60 + i * 26, side + 336, 60 + i * 26), fill=(120, 84, 66, 120))
        for c in (150, 196, 242, 288):
            d.line((side + c, 40, side + c, 480), fill=(150, 60, 50, 120))
        for i in range(16):
            points = [(side + 6 + k * 3, 78 + i * 26 + roll.uniform(-7, 3)) for k in range(roll.integers(22, 44))]
            d.line(points, fill=(44, 40, 66, 205), width=2)
            for c in (160, 206, 252, 298):
                if roll.random() < .74:
                    d.line((side + c + 6, 82 + i * 26, side + c + 11, 87 + i * 26, side + c + 22, 72 + i * 26), fill=(40, 46, 84, 190), width=2)
    write(page, "ledger")


def net_and_grain():
    """A fishing net with square meshes, and rice in the husk spread out to dry."""
    y, x = np.mgrid[:256, :256].astype(float)
    cell = 256 / 8
    wave = lambda a, b: np.abs(((a + 1.6 * np.sin(b / 41 * math.tau / 2)) / cell + .5) % 1 - .5) * cell
    d = np.minimum(wave(x + y, x), wave(x - y, y))
    knot = np.hypot(wave(x + y, x), wave(x - y, y))
    alpha = np.clip(1.9 - d, 0, 1) + np.clip(3.2 - knot, 0, 1)
    grain = np.random.default_rng(3).normal(0, 12, x.shape)
    c = np.stack([150 + grain, 134 + grain, 96 + grain, np.clip(alpha, 0, 1) * 255], -1)
    write(Image.fromarray(np.uint8(np.clip(c, 0, 255)), "RGBA"), "net")
    roll = np.random.default_rng(6)
    im = Image.new("RGB", (512, 512), (132, 104, 56))
    d = ImageDraw.Draw(im)
    for _ in range(14000):
        a, b, t = roll.uniform(-6, 518), roll.uniform(-6, 518), roll.uniform(0, math.pi)
        light = roll.uniform(.62, 1.12)
        d.line((a, b, a + math.cos(t) * 7, b + math.sin(t) * 7), fill=tuple(int(v * light) for v in (222, 184, 104)), width=3)
    write(im.filter(ImageFilter.GaussianBlur(.5)), "grain")


def signs():
    font = str(ROOT / "fonts/NotoSansBengali-Bold.ttf")
    for name,label in [("school","শালুকদিয়া প্রাথমিক বিদ্যালয়"),("clinic","সেবাকেন্দ্র"),
                       ("market","শালুকদিয়া বাজার"),("station","শালুকদিয়া")]:
        roll = np.random.default_rng(len(label))
        im = Image.new("RGB",(768,160),(34,68,62) if name!="station" else (214,196,150))
        d = ImageDraw.Draw(im)
        ink = "#e8ddbd" if name!="station" else "#1f2320"
        d.rectangle((8,8,759,151), outline=ink,width=3)
        d.text((384,76),label,font=ImageFont.truetype(font,51 if name=="school" else 71),anchor="mm",fill=ink)
        # Years of rain: runs of dirt, flaked paint, rust around the nails
        a = np.asarray(im,float)
        y,x = np.mgrid[:160,:768]
        runs = np.repeat(roll.random((1,192)),4,1)**5*np.linspace(.2,1,160)[:,None]
        grain = np.asarray(Image.fromarray(np.uint8(roll.random((20,96))*255)).resize((768,160),Image.BICUBIC),float)/255
        a = a*(1-.38*runs-.2*(grain-.4))[...,None]
        flakes = np.clip((np.asarray(Image.fromarray(np.uint8(roll.random((54,256))*255)).resize((768,160),Image.BICUBIC),float)/255-.86)*14,0,1)
        a = a*(1-flakes[...,None])+np.array([126,96,72.])*flakes[...,None]
        for u in (22,746):
            for v in (20,140):
                ring = np.exp(-(np.hypot(x-u,(y-v)*np.where(y>v,.45,1))/9)**2)[...,None]
                a = a*(1-ring*.8)+np.array([96,48,24.])*ring*.8
        im = Image.fromarray(np.uint8(np.clip(a,0,255)))
        write(im,"sign_"+name)
    page = Image.new("RGB",(256,340),(216,193,145))
    d = ImageDraw.Draw(page)
    for i in range(15):
        d.line((10,20+i*20,238,20+i*20),fill="#9a7851")
        d.line([(x,17+i*20+rng.randrange(-7,1)) for x in range(19,rng.randrange(135,226),3)],fill="#452a1e",width=2)
    write(page,"page")


def limewash():
    """Many thin coats of lime over a scanned wall: white, a little blue from the washing blue in it, with faint stains."""
    a = np.asarray(Image.open(ROOT / "images/worn_mossy_plasterwall.jpg").convert("RGB"), float)
    grey = a @ np.array([.3, .59, .11])
    soft = np.asarray(Image.fromarray(np.uint8(grey)).filter(ImageFilter.GaussianBlur(26)), float)
    tone = (grey / np.median(grey)) ** .3 * .55 + (soft / np.median(soft)) ** .8 * .45
    green = np.clip((a[..., 1] - a[..., 0]) / 40, 0, 1) * .05
    out = np.clip(tone, .72, 1.05)[..., None] * np.array([228, 231, 229.]) * (1 - green[..., None] * np.array([1.2, .4, 1.4]))
    save_jpg(Image.fromarray(np.uint8(np.clip(out, 0, 255))), "limewash")


def old_lime():
    """Lime wash that nobody has renewed for years: yellowed, with runs of damp, patches where clay shows, dirt of hands."""
    a = np.asarray(Image.open(ROOT / "images/worn_mossy_plasterwall.jpg").convert("RGB"), float)
    h, w = a.shape[:2]
    roll = np.random.default_rng(31)

    def cloud(cells, power=1.):                                      # soft noise that repeats at the edges
        q = roll.random((cells, cells))
        q = np.asarray(Image.fromarray(np.uint8(np.pad(q, 2, mode="wrap") * 255)).resize((w * (cells + 4) // cells, h * (cells + 4) // cells), Image.BICUBIC), float) / 255
        k, j = 2 * h // cells, 2 * w // cells
        return q[k:k + h, j:j + w] ** power
    grey = a @ np.array([.3, .59, .11])
    fine = (grey / np.median(grey)) ** .55
    big, mid, small = cloud(3), cloud(8), cloud(26)
    out = np.array([214, 209, 194.]) * np.clip(fine * .42 + .58, .62, 1.06)[..., None]
    out *= (1 - .26 * np.clip(big * .6 + mid * .4 - .38, 0, 1)[..., None] * np.array([.6, .9, 1.5]))
    runs = np.asarray(Image.fromarray(np.uint8(np.repeat(roll.random((1, 90)), 4, 0) * 255)).resize((w, h), Image.BICUBIC), float) / 255
    out *= (1 - .22 * np.clip(runs - .62, 0, 1) * 2.4 * np.clip(mid * 1.6 - .3, 0, 1))[..., None]
    bare = np.clip((mid * .55 + small * .45 + (1 - np.clip(fine, .6, 1.2)) * .35 - .74) * 12, 0, .62)[..., None]
    out = out * (1 - bare) + np.array([158, 132, 104.]) * np.clip(fine, .7, 1.15)[..., None] * bare
    save_jpg(Image.fromarray(np.uint8(np.clip(out, 0, 255))), "limewash_old")


def papers():
    """Notices written by hand, and drawings of the school's children."""
    bold, plain = (str(ROOT / f"fonts/NotoSansBengali-{k}.ttf") for k in ("Bold", "Regular"))

    def sheet(size, tint, seed):
        roll = np.random.default_rng(seed)
        q = np.asarray(Image.fromarray(np.uint8(roll.random((12, 12)) * 255)).resize(size, Image.BICUBIC), float) / 255
        x, y = np.meshgrid(np.linspace(-1, 1, size[0]), np.linspace(-1, 1, size[1]))
        edge = np.clip(np.maximum(np.abs(x), np.abs(y)) - .8, 0, 1) * 1.2
        c = np.array(tint, float) * (1 - .14 * q - .5 * edge)[..., None] * np.array([1, .97, .9]) ** (q + edge * 3)[..., None]
        im = Image.fromarray(np.uint8(np.clip(c, 0, 255)))
        return im, ImageDraw.Draw(im), roll
    for name, title, lines in (("clinic", "মনে রাখুন", ("পানি ফুটিয়ে পান করুন", "খাওয়ার আগে হাত ধোন", "ঘা ঢেকে রাখুন", "শিশুদের আগে দেখা হবে")),
                               ("station", "টিকিট ঘর", ("সকাল ও বিকাল", "লাইনে দাঁড়ান", "ট্রেনের খবর নাই"))):
        im, d, roll = sheet((384, 512), (226, 212, 176), len(title))
        d.text((192, 74), title, font=ImageFont.truetype(bold, 50), anchor="mm", fill=(124, 40, 30))
        d.line((60, 116, 324, 112), fill=(124, 40, 30), width=4)
        for i, line in enumerate(lines):
            t = Image.new("L", (360, 70), 0)
            ImageDraw.Draw(t).text((180, 35), line, font=ImageFont.truetype(plain, 29), anchor="mm", fill=235)
            t = t.rotate(roll.uniform(-1.6, 1.6), Image.BICUBIC)
            im.paste((40, 44, 78), (12, 150 + i * 80), t)
        write(im, "notice_" + name)
    whole = Image.new("RGB", (768, 256))
    for k in range(3):
        im, d, roll = sheet((256, 256), (232, 222, 194), 40 + k)

        def crayon(points, colour, width=5):
            for _ in range(3):
                d.line([(x + roll.normal(0, 1.6), y + roll.normal(0, 1.6)) for x, y in points], fill=colour, width=width - 2)

        def fill(box, colour):
            x0, y0, x1, y1 = box
            crayon([(x0 + (x1 - x0) * (i % 2), y0 + (y1 - y0) * i / 22) for i in range(23)], colour, 5)
        if k == 0:                                                   # a boat on the river, the sun
            fill((20, 176, 236, 236), (74, 122, 170))
            crayon([(50, 150), (80, 178), (180, 178), (212, 148), (50, 150)], (120, 70, 40))
            crayon([(100, 150), (110, 116), (152, 116), (162, 150)], (150, 100, 50))
            crayon([(196 + 24 * math.cos(t), 60 + 24 * math.sin(t)) for t in np.linspace(0, 6.3, 16)], (214, 84, 40))
            fill((180, 46, 212, 74), (226, 130, 50))
        elif k == 1:                                                 # a house below a tree
            crayon([(60, 210), (60, 140), (150, 140), (150, 210), (60, 210)], (120, 70, 40))
            crayon([(44, 142), (104, 88), (166, 142), (44, 142)], (176, 120, 50))
            crayon([(92, 210), (92, 166), (118, 166), (118, 210)], (70, 60, 110))
            crayon([(200, 212), (200, 120)], (110, 70, 44), 8)
            fill((172, 60, 230, 124), (60, 130, 66))
            crayon([(16, 214), (240, 214)], (70, 140, 70))
        else:                                                        # a water lily
            for a in np.linspace(-1.2, 1.2, 7):
                tip = (128 + 84 * math.sin(a), 150 - 84 * math.cos(a))
                crayon([(120, 156), ((120 + tip[0]) / 2 - 12 * math.cos(a), (156 + tip[1]) / 2 - 12 * math.sin(a)), tip, ((136 + tip[0]) / 2 + 12 * math.cos(a), (156 + tip[1]) / 2 + 12 * math.sin(a)), (136, 156)], (196, 80, 120))
            crayon([(128, 158), (124, 236)], (60, 130, 66))
            fill((40, 206, 104, 226), (60, 130, 66))
        whole.paste(im, (256 * k, 0))
    write(whole, "drawings")


def pressed(name, height, wet, alpha, colours, metre):
    """A decal of something pressed into mud: colour with alpha, normal map, and its roughness (wet at the bottom)."""
    def soft(a, reach):                                             # rain has washed the edges round; reach in metres
        r = max(1, round(reach / metre)) * 3
        k = np.exp(-.5 * (np.arange(-r, r + 1) / (reach / metre)) ** 2); k /= k.sum()
        for axis in (0, 1):
            a = np.apply_along_axis(lambda row: np.convolve(np.pad(row, r, mode="edge"), k, "valid"), axis, a)
        return a
    height, wet, alpha = soft(height, .011) * .5, soft(np.clip(wet, 0, 1), .008), soft(np.clip(alpha, 0, 1), .008) * .78
    dy, dx = np.gradient(height)
    n = np.stack([-dx / metre, dy / metre, np.ones_like(dx)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    dry, damp = (np.array(c, float) for c in colours)
    colour = dry + (damp - dry) * np.clip(wet, 0, 1)[..., None]
    fade = np.clip(np.minimum(np.arange(len(height)), np.arange(len(height))[::-1]) / (len(height) * .14), 0, 1)
    alpha = np.clip(alpha, 0, 1) * (fade * fade * (3 - 2 * fade))[:, None]
    save_png(Image.fromarray(np.uint8(np.clip(np.dstack([colour, alpha * 255]), 0, 255)), "RGBA"), name)
    save_jpg(Image.fromarray(np.uint8(127.5 + 127 * n)), name + "_normal")
    rough = np.clip(.88 - .26 * np.clip(wet, 0, 1), 0, 1) * 255
    save_jpg(Image.fromarray(np.uint8(np.dstack([np.full_like(rough, 255), rough, np.zeros_like(rough)]))), name + "_packed")


def tracks():
    """Ruts of a bullock cart with the hoofs of its two bullocks between them, and the prints of bare feet."""
    roll = np.random.default_rng(12)

    def rough(h, w, *sizes):
        total = np.zeros((h, w))
        for size, k in sizes:
            low = Image.fromarray(np.float32(roll.random((max(2, h // size + 2), max(2, w // size + 2))) - .5))
            total += np.asarray(low.resize((w, h), Image.BICUBIC)) * k
        return total
    # Wheels: 2.4 m by 4.8 m, 4.7 mm for each pixel.
    h, w, m = 1024, 512, 4.8 / 1024
    z, x = np.mgrid[:h, :w] * m
    x = x - 1.2 + .035 * np.sin(z * 1.31 * math.tau / 4.8) * 0 + rough(h, w, (190, .09))
    side = np.abs(x) - .72 + rough(h, w, (24, .02), (9, .012))
    deep = np.exp(-(side / .036) ** 4)
    lip = np.exp(-((np.abs(side) - .066) / .022) ** 2) * (.6 + rough(h, w, (14, 1.4)))
    height = -.03 * deep + .013 * lip
    wet, alpha = deep * 1.1 + .12, np.maximum(deep, lip * .8) * (.86 + rough(h, w, (120, .9)))

    def stamp(px, pz, turn, form, depth, reach):
        nonlocal height, wet, alpha
        i, j, k = round(pz / m), round((px + (w * m) / 2) / m), round(reach / m)
        a, b, c, d = max(0, i - k), min(h, i + k), max(0, j - k), min(w, j + k)
        v, u = (np.mgrid[a:b, c:d] * m)
        u, v = u - (px + (w * m) / 2), v - pz
        u, v = u * math.cos(turn) + v * math.sin(turn), -u * math.sin(turn) + v * math.cos(turn)
        q = form(u, v)                                              # below 1: inside
        hole, rim = np.clip((1.12 - q) / .22, 0, 1), np.exp(-((q - 1.32) / .2) ** 2)
        height[a:b, c:d] = np.minimum(height[a:b, c:d], -depth * hole) + .3 * depth * rim
        wet[a:b, c:d] = np.maximum(wet[a:b, c:d], hole)
        alpha[a:b, c:d] = np.maximum(alpha[a:b, c:d], np.maximum(hole * .92, rim * .4))

    def hoof(u, v):                                                 # two halves, pointed to the front
        return np.sqrt(((np.abs(u) - .026) / (.021 * (1 - np.clip(-v, 0, .06) * 6))) ** 2 + (v / .055) ** 2)
    for lane in (-.36, .36):
        for i in range(8):
            for foot in (-.09, .09):
                stamp(lane + foot + roll.normal(0, .02), .3 + i * .56 + (.28 if foot > 0 else 0) + roll.normal(0, .04), roll.normal(0, .14), hoof, .026 * roll.uniform(.5, 1), .13)
    pressed("track_cart", height, wet, alpha, ((112, 91, 68), (80, 63, 46)), m)
    # Feet: 0.9 m by 3.6 m
    h, w, m = 1024, 256, 3.6 / 1024
    height, wet, alpha = np.zeros((h, w)), np.zeros((h, w)), np.zeros((h, w))

    def foot(s):
        def form(u, v):
            u = u * s
            q = np.minimum(np.hypot(u / .03, (v - .085) / .036), np.hypot((u + .006) / .041, (v + .045) / .044))      # heel, ball
            q = np.minimum(q, np.hypot((u - .012) / .024, (v - .02) / .075))                                         # the outer side
            for t, (a, b, r) in enumerate(((-.03, -.113, .0135), (-.006, -.119, .0095), (.013, -.113, .0085), (.029, -.103, .008), (.042, -.089, .0075))):
                q = np.minimum(q, np.hypot(u - a, v - b) / r)
            return q
        return form
    for i in range(6):
        s = 1 if i % 2 else -1
        stamp(s * .09 + roll.normal(0, .018), .36 + i * .56 + roll.normal(0, .03), s * .13 + roll.normal(0, .06), foot(s), .016 * roll.uniform(.6, 1), .19)
        if i % 3 != 1:                                              # somebody smaller went the same way
            stamp(s * .06 + .24 + roll.normal(0, .02), .2 + i * .52, s * .12, lambda u, v, s=s: foot(s)(u * 1.35, v * 1.35), .011, .16)
    pressed("track_feet", height, wet, alpha, ((112, 91, 68), (82, 65, 48)), m)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("--cache", default=str(cache))
    cache = type(ROOT)(parser.parse_args().cache)
    culm()
    school()
    net_and_grain()
    textiles()
    signs()
    limewash()
    old_lime()
    papers()
    tracks()
