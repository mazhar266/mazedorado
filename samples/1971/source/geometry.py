"""Geometry and surface definitions shared by the character and village builders."""
from pathlib import Path
import math
import sys
import json
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent / "kadamati" / "source"))
from kit import Mesh, ball, box, cylinder, lathe, rot, write_glb

surfaces = {}


def material(name, texture=None, color=(255, 255, 255), roughness=.87, **kwargs):
    data = {"version": 1, "base_color": color, "roughness": roughness, **kwargs}
    if texture:
        data["base_color_image"] = "images/" + texture
    surfaces[name] = data
    (ROOT / "materials" / (name + ".json")).write_text(json.dumps(data, indent=2) + "\n")


def materials():
    material("mud", "brown_mud", roughness=.57, normal_image="images/brown_mud_normal", normal_scale=.55)
    material("field", "grass_ground", (161, 197, 138))
    material("bark", "bark_willow", (176, 173, 150))
    material("wall", "clay_plaster")
    material("wood", "dark_planks")
    material("tin", "worn_corrugated_iron", roughness=.53, metallic=.35,
             normal_image="images/worn_corrugated_iron_normal", normal_scale=.68)
    material("straw", "reed_roof_03")
    material("paint")
    material("weave", "weave", roughness=.82)
    material("scarf", "gamcha", roughness=.79)
    for name in ("foliage", "grass", "paddy", "palm"):
        material(name, name, alpha_mode="mask", alpha_cutoff=.44, double_sided=True)
    material("water", None, (76, 97, 96), .19, metallic=.44, normal_image="images/ripple", normal_scale=.23)
    material("puddle", None, (98, 91, 67, 155), .105, metallic=.46, normal_image="images/ripple",
             normal_scale=.19, alpha_mode="blend")
    material("lamp", None, (255, 187, 80), emissive=[255, 141, 37], emissive_strength=4)
    for name in ("school", "clinic", "market", "station"):
        material(name, "sign_" + name)
    material("paper", "page")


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


def card(m, mat, points, color=(255, 255, 255), normal=None, repeat=(1, 1)):
    w, h = repeat
    a, b, c, d = points
    m.add(mat, [a,b,c,a,c,d], None if normal is None else [normal]*6,
          [(0,h),(w,h),(w,0),(0,h),(w,0),(0,0)], color)
