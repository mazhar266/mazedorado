"""Procedural alpha cutouts, cloth, signs and water normals."""
import math
import random

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from geometry import ROOT

rng = random.Random(71)


def write(im, name):
    im.save(ROOT / "images" / (name + ".png"))


def greenery():
    for name, count in (("paddy", 95), ("grass", 69), ("foliage", 320), ("palm", 90)):
        im = Image.new("RGBA", (512, 512), (63, 85, 33, 0))
        draw = ImageDraw.Draw(im)
        for i in range(count):
            if name in ("grass", "paddy"):
                x = rng.uniform(65,447)
                top = rng.uniform(17,250)
                lean = rng.uniform(-100,100)
                light = rng.uniform(.49,1.3)
                for j in range(9):
                    a, b = j/9, (j+1)/9
                    def point(s):
                        return (x+lean*s**1.65, 512-(512-top)*s)
                    color = (119,137,53) if name=="paddy" else (87,105,47)
                    draw.line([point(a),point(b)], fill=tuple(int(c*light*(.43+.75*a)) for c in color), width=9-j)
            elif name == "palm":
                x = i*5+19
                length = 190*math.sin(math.pi*i/count)**.44+27
                for s in (-1,1):
                    end = 255+s*length*rng.uniform(.61,1.09)
                    draw.polygon([(x,255),(x+50,end),(x+14,255)], (rng.randrange(43,75),rng.randrange(69,116),31))
                draw.line((0,258,512,258),(103,110,56),6)
            else:
                radius, a = 212*math.sqrt(rng.random()), rng.random()*math.tau
                x, y = 256+radius*math.cos(a), 256+radius*math.sin(a)
                turn = a+rng.uniform(-1.1,1.1)
                def point(u,v):
                    return (x+u*math.cos(turn)-v*math.sin(turn), y+u*math.sin(turn)+v*math.cos(turn))
                tint = rng.uniform(.61,1.2)
                for s in (-1,1):
                    draw.polygon([point(-24,0),point(-6,s*12),point(14,s*9),point(38,0)],
                                 tuple(int(c*tint*(1+.11*s)) for c in (62,91,36)))
        write(im, name)


def textiles():
    rng = np.random.default_rng(1971)
    y,x = np.indices((256,256))
    grain = rng.normal(0,8,(256,256)) + 6*np.cos(x*math.pi)+4*np.cos(y*math.pi)
    write(Image.fromarray(np.uint8(np.clip(220+grain,0,255))).convert("RGB"), "weave")
    a = np.where((x%64<21)|(y%64<21),.55,1)
    a[(x%64<5)|(y%64<5)] = 1.5
    pattern = a[...,None]*np.array([153,35,27])+grain[...,None]
    pattern[(x%32==25)|(y%32==25)] += 69
    write(Image.fromarray(np.uint8(np.clip(pattern,0,255))), "gamcha")
    height = sum(np.sin(math.tau*(x*rng.integers(-10,10)+y*rng.integers(-42,42))/256+rng.random()) for _ in range(18))
    u,v = np.gradient(height)
    n = np.stack([v,u,np.full_like(v,6)],2)
    write(Image.fromarray(np.uint8(127.5+127*n/np.linalg.norm(n,axis=2,keepdims=True))), "ripple")


def signs():
    font = str(ROOT / "fonts/NotoSansBengali-Bold.ttf")
    for name,label in [("school","শালুকদিয়া প্রাথমিক বিদ্যালয়"),("clinic","সেবাকেন্দ্র"),
                       ("market","শালুকদিয়া বাজার"),("station","শালুকদিয়া")]:
        im = Image.new("RGB",(768,160),(30,63,59))
        d = ImageDraw.Draw(im)
        d.rectangle((6,6,761,153), outline="#d9c9a0",width=4)
        d.text((384,76),label,font=ImageFont.truetype(font,51 if name=="school" else 71),anchor="mm",fill="#e8ddbd")
        write(im,"sign_"+name)
    page = Image.new("RGB",(256,340),(216,193,145))
    d = ImageDraw.Draw(page)
    for i in range(15):
        d.line((10,20+i*20,238,20+i*20),fill="#9a7851")
        d.line([(x,17+i*20+rng.randrange(-7,1)) for x in range(19,rng.randrange(135,226),3)],fill="#452a1e",width=2)
    write(page,"page")


def chart():
    # Coordinates are shared with the live pins in hud.lua.
    roll = np.random.default_rng(39)
    y,x = np.mgrid[:572,:976]
    grain = roll.normal(0,4,x.shape) + np.sin(y*.052)*2 + np.sin(x*.17)*1.5
    grain -= 16*np.exp(-np.minimum.reduce([x,y,976-x,572-y])/11)
    grain -= 8*np.exp(-abs(x-488)/4) + 10*np.exp(-abs(y-286)/4)
    paper = Image.fromarray(np.uint8(np.clip([222,205,166]+grain[...,None],0,255)))
    d = ImageDraw.Draw(paper,"RGBA")
    def point(a,b):
        return (494+2.52*a,357+1.54*b)
    def line(nodes,shade,width):
        d.line([point(*p) for p in nodes],fill=shade,width=width,joint="curve")
    d.rectangle((19,18,956,553),outline=(66,63,46,124),width=2)
    d.rectangle((26,25,949,546),outline=(66,63,46,82))
    d.rectangle((44,87,932,462),outline=(66,63,46,95),width=2)
    for i in range(65,920,36): d.line((i,87,i,462),fill=(83,65,41,33))
    for j in range(105,462,36): d.line((44,j,932,j),fill=(83,65,41,33))
    water=(37,119,122,135)
    shore=[(i,426+7*math.sin(i*.029)+3*math.sin(i*.075)) for i in range(45,932,3)]
    d.polygon(shore+[(931,461),(45,461)],fill=water)
    d.line(shore,fill=(32,77,74,164),width=2)
    line([(0,-174),(-2,-129),(16,-112),(3,-82),(20,-62)],water,15)
    d.ellipse((288,202,350,251),fill=water)
    for u,v in [(-134,-36),(-75,-22),(54,-109),(-26,-98),(131,-77),(-128,-119),(19,27)]:
        for i in range(73):
            a,b=point(u+roll.normal(0,13),v+roll.normal(0,11))
            d.ellipse((a-4,b-4,a+4,b+4),fill=(74,99,51,46),outline=(74,99,51,70))
    for u,v in [(11,-29),(36,-66),(115,-115),(-121,-92),(-90,22)]:
        for i in range(13):
            line([(u+i*2,v),(u+i*2+9,v+24)],(123,109,66,100),1)
    for road in [[(-118,10),(94,10),(94,-140)],[(-45,10),(-45,-55),(-97,-55),(-97,-73),(-90,-81),(-90,-140)],[(0,1),(0,56)]]:
        line(road,(75,61,42,138),7)
        line(road,(233,216,180,255),3)
    line([(-124,-140),(125,-140)],(70,60,44,220),4)
    for i in range(-124,125,4): line([(i,-144),(i,-136)],(71,58,43,229),2)
    for u,v in [(0,0),(-90,-64),(85,-2),(84,-150),(-90,-150),(-30,-4)]:
        a,b=point(u,v)
        d.rectangle((a-12,b-5,a+12,b+5),fill=(99,64,43,167))
    for k in range(4):
        a=k*math.pi/2
        d.polygon([(865+math.cos(a+v)*r,176+math.sin(a+v)*r)
                   for v,r in [(0,32),(.78,8),(-.78,8)]],fill=(51,57,51,224))
    d.ellipse((845,156,885,196),outline=(51,57,51,151),width=2)
    write(paper,"chart")


if __name__ == "__main__":
    greenery()
    textiles()
    signs()
    chart()
