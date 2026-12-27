"""Makes all models of the game except the land. Run: python3 make_models.py  (needs numpy)"""
import math
import os

import numpy as np

from shapes import Mesh, Node, ball, box, cylinder, lathe, write_glb

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "models")

IRON, IRON_DARK, IRON_LIGHT = (84, 96, 120), (46, 50, 66), (120, 132, 154)
COPPER, BRASS = (204, 122, 74), (222, 172, 84)
RED, RED_DARK, MUSTARD, CREAM = (212, 62, 52), (160, 40, 44), (238, 172, 62), (246, 236, 214)
SNOW, SNOW_BLUE = (238, 243, 252), (196, 212, 236)
WOOD, WOOD_DARK, WOOD_LIGHT = (140, 94, 62), (88, 62, 50), (186, 134, 88)
STONE, STONE_DARK, STONE_LIGHT = (118, 120, 138), (82, 84, 102), (156, 160, 178)
PINE, PINE_DARK = (52, 104, 92), (34, 74, 74)
ICE = (150, 206, 240)
GLASS = (120, 140, 170)
TAU = 2 * math.pi


def save(name, roots, animations=None):
    write_glb(os.path.join(OUT, name + ".glb"), roots if isinstance(roots, list) else [roots], animations)


def cycle(length, count, fn):
    """Keys of a movement that repeats: fn gets 0..1 and returns three numbers."""
    return [(length * i / count, tuple(fn(i / count))) for i in range(count + 1)]


def wave(t, shift=0.0):
    return math.sin(TAU * (t + shift))


# --- Fenn, the smallest stove -------------------------------------------------

def fenn_nodes():
    torso = Mesh()
    lathe([(0.20, 0.0), (0.30, 0.06), (0.355, 0.22), (0.355, 0.40), (0.30, 0.56), (0.22, 0.62)], IRON, 12, mesh=torso)
    lathe([(0.362, 0.085), (0.372, 0.10), (0.372, 0.135), (0.362, 0.15)], COPPER, 12, material="metal", mesh=torso)
    lathe([(0.24, 0.60), (0.265, 0.615), (0.265, 0.645), (0.20, 0.665)], COPPER, 12, material="metal", mesh=torso)
    # The fire door: a frame, the glow behind it and three bars.
    box((0.36, 0.23, 0.06), IRON_DARK, (0, 0.245, -0.335), mesh=torso)
    box((0.28, 0.16, 0.02), (255, 170, 60), (0, 0.245, -0.362), material="fire", mesh=torso)
    for x in (-0.085, 0, 0.085):
        box((0.022, 0.17, 0.02), IRON_DARK, (x, 0.245, -0.378), mesh=torso)
    box((0.33, 0.028, 0.03), COPPER, (0, 0.34, -0.372), material="metal", mesh=torso)
    box((0.33, 0.028, 0.03), COPPER, (0, 0.15, -0.372), material="metal", mesh=torso)
    for a in range(0, 360, 45):  # rivets
        r = math.radians(a + 22.5)
        ball(0.018, BRASS, (0.356 * math.sin(r), 0.45, 0.356 * math.cos(r)), "metal", torso, 0)
    # The chimney with its bent cap.
    cylinder(0.075, 0.30, IRON, 8, (0.09, 0.60, 0.10), mesh=torso)
    lathe([(0.085, 0.0), (0.095, 0.02), (0.095, 0.05), (0.08, 0.07)], COPPER, 8, (0.09, 0.80, 0.10), material="metal", mesh=torso)
    torso.shade(-0.1, 0.35, 0.62)

    eyes = []
    for name, x in (("eye_left", -0.115), ("eye_right", 0.115)):
        eye = Mesh()
        cylinder(0.082, 0.05, BRASS, 12, (0, 0, 0.02), (-90, 0, 0), "metal", eye)
        cylinder(0.068, 0.03, CREAM, 12, (0, 0, -0.02), (-90, 0, 0), "gloss", eye)
        cylinder(0.036, 0.012, (34, 30, 44), 10, (-x * 0.10, 0.0, -0.048), (-90, 0, 0), "gloss", eye)
        ball(0.012, (255, 255, 255), (-x * 0.10 + 0.014, 0.018, -0.062), "gloss", eye, 0)
        eyes.append(Node(name, eye, (x, 0.475, -0.285)))

    lid = Mesh()
    lathe([(0.125, 0.0), (0.12, 0.02), (0.03, 0.075), (0.0, 0.08)], RED_DARK, 8, mesh=lid)
    ball(0.03, BRASS, (0, 0.10, 0), "metal", lid, 0)

    scarf = lathe([(0.285, 0.0), (0.345, 0.02), (0.355, 0.055), (0.335, 0.095), (0.26, 0.11)], RED, 12).tint(0.08, 4)
    tail = Mesh()
    for i in range(3):
        box((0.11, 0.15, 0.035), RED if i % 2 == 0 else CREAM, (0, -0.07 - i * 0.135, 0.012 * i), (6, 0, 0), mesh=tail)

    def arm(side):
        upper = Mesh()
        for i in range(3):  # a spring
            cylinder(0.042, 0.03, IRON_LIGHT, 8, (0, -0.045 - i * 0.05, 0), material="metal", mesh=upper)
        cylinder(0.026, 0.17, IRON_DARK, 6, (0, -0.17, 0), mesh=upper)
        hand = Mesh()
        ball(0.082, MUSTARD, (0, -0.03, 0), mesh=hand, scale=(0.9, 1.05, 1.0))
        ball(0.038, MUSTARD, (-side * 0.062, -0.01, -0.05), mesh=hand, detail=0)
        cylinder(0.066, 0.05, CREAM, 8, (0, 0.02, 0), mesh=hand)
        name = "left" if side < 0 else "right"
        return Node("arm_" + name, upper, (side * 0.355, 0.40, -0.01), (0, 0, side * 14),
                    [Node("hand_" + name, hand, (0, -0.19, 0))])

    def leg(side):
        upper = cylinder(0.045, 0.24, IRON_DARK, 6, (0, -0.24, 0))
        boot = Mesh()
        box((0.15, 0.09, 0.24), WOOD_DARK, (0, 0.045, -0.035), mesh=boot, taper=0.85)
        box((0.16, 0.03, 0.26), (52, 40, 44), (0, 0.012, -0.035), mesh=boot)
        cylinder(0.07, 0.06, CREAM, 8, (0, 0.08, 0.02), mesh=boot)
        name = "left" if side < 0 else "right"
        return Node("leg_" + name, upper, (side * 0.13, 0.03, 0), children=[Node("boot_" + name, boot, (0, -0.32, 0))])

    hips = Node("hips", torso, (0, 0.29, 0), children=[
        *eyes, Node("lid", lid, (0.09, 0.90, 0.10)), Node("scarf", scarf, (0, 0.535, 0)),
        Node("tail", tail, (0.17, 0.57, 0.26), (12, 20, 0)), arm(-1), arm(1), leg(-1), leg(1)])
    return Node("fenn", None, children=[hips])


def fenn():
    def stride(length, swing, lift, lean, bounce, arms):
        n = 12

        def leg_up(side, shift):
            return lambda t: (side * 0.13, 0.03 + 0.10 * lift / 30 * max(0, math.cos(TAU * (t + shift))), 0)

        def boot(shift):  # the toe goes down behind
            return lambda t: (-swing * 0.35 * wave(t, shift) - lift * 0.5 * max(0, wave(t, shift + 0.25)), 0, 0)
        return {
            "hips": {"translation": cycle(length, n, lambda t: (0, 0.29 + bounce * abs(wave(t)), 0)),
                     "rotation": cycle(length, n, lambda t: (-lean, 4 * wave(t), 3.5 * wave(t, 0.25)))},
            "leg_left": {"rotation": cycle(length, n, lambda t: (swing * wave(t), 0, 0)), "translation": cycle(length, n, leg_up(-1, 0))},
            "leg_right": {"rotation": cycle(length, n, lambda t: (-swing * wave(t), 0, 0)), "translation": cycle(length, n, leg_up(1, 0.5))},
            "boot_left": {"rotation": cycle(length, n, boot(0))}, "boot_right": {"rotation": cycle(length, n, boot(0.5))},
            "arm_left": {"rotation": cycle(length, n, lambda t: (-arms * wave(t), 0, -14 - arms * 0.2))},
            "arm_right": {"rotation": cycle(length, n, lambda t: (arms * wave(t), 0, 14 + arms * 0.2))},
            "lid": {"translation": cycle(length, n, lambda t: (0.09, 0.90 + bounce * 0.8 * abs(wave(t, 0.1)), 0.10)),
                    "rotation": cycle(length, n, lambda t: (0, 0, 5 * wave(t, 0.1)))},
            "tail": {"rotation": cycle(length, n, lambda t: (12 + lean * 2.4 + 8 * wave(t * 2), 20 + 6 * wave(t), 0))}}

    def eyes(keys):
        return {"eye_left": {"scale": keys}, "eye_right": {"scale": keys}}

    still = {n: {"rotation": [(0, (0, 0, 0))]} for n in ("leg_left", "leg_right", "boot_left", "boot_right")}
    up = lambda y: (0.09, 0.90 + y, 0.10)  # the lid
    clips = {
        "idle": {
            "hips": {"translation": cycle(2.4, 12, lambda t: (0, 0.29 + 0.008 * wave(t), 0)), "rotation": cycle(2.4, 12, lambda t: (0, 0, 1.2 * wave(t)))},
            "arm_left": {"rotation": cycle(2.4, 12, lambda t: (3 * wave(t), 0, -16 - 3 * wave(t, 0.2)))},
            "arm_right": {"rotation": cycle(2.4, 12, lambda t: (3 * wave(t, 0.1), 0, 16 + 3 * wave(t, 0.2)))},
            "lid": {"translation": cycle(2.4, 12, lambda t: up(0.012 * max(0, wave(t * 3))))},
            "tail": {"rotation": cycle(2.4, 12, lambda t: (12 + 5 * wave(t), 20 + 5 * wave(t, 0.3), 0))},
            **eyes([(0, (1, 1, 1)), (1.55, (1, 1, 1)), (1.62, (1, 0.08, 1)), (1.70, (1, 1, 1)), (2.4, (1, 1, 1))]), **still},
        "walk": stride(0.72, 30, 22, 4, 0.03, 26),
        "run": stride(0.50, 46, 36, 11, 0.055, 48),
        "jump": {
            "hips": {"rotation": [(0, (6, 0, 0)), (0.15, (-8, 0, 0)), (0.4, (0, 0, 0))], "translation": [(0, (0, 0.22, 0)), (0.1, (0, 0.31, 0)), (0.4, (0, 0.29, 0))]},
            "leg_left": {"rotation": [(0, (0, 0, 0)), (0.15, (34, 0, 0)), (0.4, (22, 0, 0))]},
            "leg_right": {"rotation": [(0, (0, 0, 0)), (0.15, (-30, 0, 0)), (0.4, (-14, 0, 0))]},
            "boot_left": {"rotation": [(0, (0, 0, 0)), (0.2, (-18, 0, 0))]}, "boot_right": {"rotation": [(0, (0, 0, 0)), (0.2, (-22, 0, 0))]},
            "arm_left": {"rotation": [(0, (0, 0, -14)), (0.15, (0, 0, -120)), (0.4, (0, 0, -95))]},
            "arm_right": {"rotation": [(0, (0, 0, 14)), (0.15, (0, 0, 120)), (0.4, (0, 0, 95))]},
            "lid": {"translation": [(0, up(0)), (0.18, up(0.07)), (0.4, up(0.03))]},
            "tail": {"rotation": [(0, (12, 20, 0)), (0.2, (-10, 20, 0)), (0.4, (4, 20, 0))]}},
        "fall": {
            "hips": {"rotation": cycle(0.6, 6, lambda t: (4, 0, 3 * wave(t)))},
            "leg_left": {"rotation": cycle(0.6, 6, lambda t: (16 * wave(t), 0, -8))}, "leg_right": {"rotation": cycle(0.6, 6, lambda t: (-16 * wave(t), 0, 8))},
            "arm_left": {"rotation": cycle(0.6, 6, lambda t: (0, 0, -125 + 16 * wave(t * 2)))}, "arm_right": {"rotation": cycle(0.6, 6, lambda t: (0, 0, 125 - 16 * wave(t * 2)))},
            "lid": {"translation": cycle(0.6, 6, lambda t: up(0.09 + 0.02 * wave(t)))}, "tail": {"rotation": cycle(0.6, 6, lambda t: (150 + 10 * wave(t), 20, 0))}},
        # Overlays move only some parts; the rest goes on.
        "carry": {"arm_left": {"rotation": [(0, (78, 0, 14))]}, "arm_right": {"rotation": [(0, (78, 0, -14))]}},
        "breath": {
            "arm_left": {"rotation": [(0, (0, 0, -14)), (0.1, (-40, 0, -50)), (0.35, (-55, 0, -40)), (0.5, (0, 0, -14))]},
            "arm_right": {"rotation": [(0, (0, 0, 14)), (0.1, (-40, 0, 50)), (0.35, (-55, 0, 40)), (0.5, (0, 0, 14))]},
            "scarf": {"scale": [(0, (1, 1, 1)), (0.1, (1.12, 1.1, 1.12)), (0.3, (0.94, 1, 0.94)), (0.5, (1, 1, 1))]},
            "lid": {"translation": [(0, up(0)), (0.12, up(0.16)), (0.3, up(0.08)), (0.5, up(0))]},
            **eyes([(0, (1, 1, 1)), (0.1, (1.05, 0.35, 1)), (0.35, (1.05, 0.35, 1)), (0.5, (1, 1, 1))])},
        "hurt": {
            "hips": {"rotation": [(0, (0, 0, 0)), (0.12, (26, 0, 14)), (0.35, (10, 0, -8)), (0.6, (0, 0, 0))]},
            "arm_left": {"rotation": [(0, (0, 0, -14)), (0.12, (0, 0, -110)), (0.6, (0, 0, -14))]}, "arm_right": {"rotation": [(0, (0, 0, 14)), (0.12, (0, 0, 110)), (0.6, (0, 0, 14))]},
            "leg_left": {"rotation": [(0, (0, 0, 0)), (0.12, (30, 0, 0)), (0.6, (0, 0, 0))]}, "leg_right": {"rotation": [(0, (0, 0, 0)), (0.12, (10, 0, 0)), (0.6, (0, 0, 0))]},
            "lid": {"translation": [(0, up(0)), (0.15, up(0.22)), (0.45, up(0))]}, **eyes([(0, (1, 0.2, 1)), (0.45, (1, 0.2, 1)), (0.6, (1, 1, 1))])},
        # The fire is out: sits down and closes the eyes.
        "cold": {
            "hips": {"translation": [(0, (0, 0.29, 0)), (0.5, (0, 0.27, 0)), (0.9, (0, 0.05, 0)), (1.0, (0, 0.08, 0)), (1.1, (0, 0.05, 0))], "rotation": [(0, (0, 0, 0)), (0.5, (-6, 0, 5)), (0.9, (-10, 0, 0)), (1.6, (-14, 0, 3))]},
            "leg_left": {"rotation": [(0.5, (0, 0, 0)), (0.9, (84, 0, -12))]}, "leg_right": {"rotation": [(0.5, (0, 0, 0)), (0.9, (84, 0, 12))]},
            "arm_left": {"rotation": [(0, (0, 0, -14)), (0.9, (20, 0, -8))]}, "arm_right": {"rotation": [(0, (0, 0, 14)), (0.9, (20, 0, 8))]},
            **eyes([(0, (1, 1, 1)), (0.6, (1, 0.6, 1)), (1.2, (1, 0.06, 1))])},
        "turn": {  # turns a wheel
            "hips": {"rotation": cycle(1.0, 10, lambda t: (-8 + 3 * wave(t), 0, 6 * wave(t))), "translation": cycle(1.0, 10, lambda t: (0, 0.28 + 0.015 * wave(t, 0.2), 0))},
            "arm_left": {"rotation": cycle(1.0, 10, lambda t: (85 + 35 * wave(t), 0, 6))}, "arm_right": {"rotation": cycle(1.0, 10, lambda t: (85 - 35 * wave(t), 0, -6))}, **still},
        "joy": {
            "hips": {"translation": cycle(0.8, 12, lambda t: (0, 0.29 + 0.22 * max(0, wave(t)), 0)), "rotation": cycle(0.8, 12, lambda t: (0, 0, 9 * wave(t, 0.25)))},
            "leg_left": {"rotation": cycle(0.8, 12, lambda t: (0, 0, -26 * max(0, wave(t))))}, "leg_right": {"rotation": cycle(0.8, 12, lambda t: (0, 0, 26 * max(0, wave(t))))},
            "arm_left": {"rotation": cycle(0.8, 12, lambda t: (0, 0, -140 + 22 * wave(t * 2)))}, "arm_right": {"rotation": cycle(0.8, 12, lambda t: (0, 0, 140 - 22 * wave(t * 2)))},
            "lid": {"translation": cycle(0.8, 12, lambda t: up(0.10 * max(0, wave(t, -0.1))))}, "tail": {"rotation": cycle(0.8, 12, lambda t: (40 + 30 * wave(t, 0.3), 20, 0))}},
    }
    save("fenn", fenn_nodes(), clips)


# --- Shoveler: a small wind-up snow plough -------------------------------------

def shoveler():
    body = Mesh()
    box((0.86, 0.34, 1.0), (78, 126, 150), (0, 0.42, 0.06), mesh=body, taper=0.92)
    box((0.90, 0.07, 1.04), IRON_DARK, (0, 0.27, 0.06), mesh=body)
    box((0.60, 0.30, 0.50), (92, 146, 168), (0, 0.73, 0.18), mesh=body, taper=0.8, top=SNOW)
    box((0.64, 0.05, 0.12), BRASS, (0, 0.57, -0.40), material="metal", mesh=body)
    cylinder(0.06, 0.28, IRON, 8, (0.24, 0.85, 0.30), mesh=body)
    lathe([(0.07, 0), (0.09, 0.03), (0.09, 0.07)], COPPER, 8, (0.24, 1.10, 0.30), material="metal", mesh=body)
    for x in (-0.30, 0.30):
        box((0.10, 0.05, 0.16), IRON_DARK, (x, 0.62, -0.42), mesh=body)
    body.shade(0.2, 0.6, 0.62)
    plough = Mesh()
    for side in (-1, 1):
        blade = box((0.74, 0.36, 0.06), (226, 96, 58))
        box((0.76, 0.06, 0.08), IRON_LIGHT, (0, -0.17, 0), material="metal", mesh=blade)
        for k in (-0.18, 0.14):  # stripes
            box((0.11, 0.30, 0.07), CREAM, (k, 0.03, 0), mesh=blade)
        plough.merge(blade, (side * 0.32, 0.21, 0.02), (-14, side * -24, 0))
    eye = Mesh()
    cylinder(0.165, 0.12, IRON_DARK, 12, (0, 0, 0.05), (-90, 0, 0), mesh=eye)
    cylinder(0.175, 0.03, BRASS, 12, (0, 0, -0.06), (-90, 0, 0), "metal", eye)
    cylinder(0.135, 0.03, (190, 220, 255), 12, (0, 0, -0.075), (-90, 0, 0), "lamp", eye)
    brow = box((0.36, 0.06, 0.13), IRON_DARK, (0, 0, -0.06))
    key = cylinder(0.03, 0.22, BRASS, 6, (0, 0, 0), (90, 0, 0), "metal")
    for x in (-1, 1):
        lathe([(0.055, 0), (0.125, 0.01), (0.125, 0.04), (0.055, 0.05)], BRASS, 8, (x * 0.12, 0, 0.18), (90, 0, 0), "metal", key)
    nodes = [Node("eye", eye, (0, 0.74, -0.14), children=[Node("brow", brow, (0, 0.17, 0))]), Node("plough", plough, (0, 0.03, -0.62)), Node("key", key, (0, 0.55, 0.52))]
    for name, x, z in (("wheel_1", -0.44, -0.26), ("wheel_2", 0.44, -0.26), ("wheel_3", -0.44, 0.38), ("wheel_4", 0.44, 0.38)):
        tyre = cylinder(0.20, 0.13, (46, 44, 54), 10, (0.065, 0, 0), (0, 0, 90))
        cylinder(0.10, 0.15, COPPER, 6, (0.075, 0, 0), (0, 0, 90), "metal", tyre)
        nodes.append(Node(name, tyre, (x, 0.20, z)))

    def wheels(length):
        return {"wheel_%d" % i: {"rotation": cycle(length, 16, lambda t: (-360 * t, 0, 0))} for i in range(1, 5)}

    def key_turn(length):
        return {"key": {"rotation": cycle(length, 12, lambda t: (0, 0, 360 * t))}}

    def look(angle, y):
        return {"brow": {"rotation": [(0, (angle, 0, 0))], "translation": [(0, (0, y, -0.01))]}}
    save("shoveler", Node("shoveler", None, children=[Node("chassis", body, children=nodes)]), {
        "drive": {**wheels(0.8), **key_turn(0.8), **look(18, 0.15), "chassis": {"rotation": cycle(0.8, 8, lambda t: (0.8 * wave(t * 2), 0, 1.4 * wave(t)))}},
        "ready": {**look(26, 0.12), **key_turn(0.48), "chassis": {"rotation": cycle(0.24, 6, lambda t: (5, 0, 2.6 * wave(t))), "translation": cycle(0.24, 6, lambda t: (0.014 * wave(t), 0, 0.10))},
                  "plough": {"translation": cycle(0.24, 6, lambda t: (0, 0.10 + 0.03 * wave(t, 0.3), -0.62))}},
        "charge": {**wheels(0.36), **key_turn(0.36), **look(26, 0.12), "chassis": {"rotation": cycle(0.36, 6, lambda t: (-5, 0, 1.5 * wave(t)))}},
        "tired": {**look(0, 0.13), "chassis": {"rotation": cycle(0.9, 8, lambda t: (3 + 2.2 * wave(t), 0, 0)), "translation": cycle(0.9, 8, lambda t: (0, -0.02 + 0.015 * wave(t), 0))},
                  "eye": {"rotation": cycle(0.9, 8, lambda t: (10, 14 * wave(t), 0))}},
        "happy": {**wheels(0.8), **key_turn(0.8), **look(-14, 0.21), "chassis": {"rotation": cycle(0.8, 10, lambda t: (0, 0, 5 * wave(t))), "translation": cycle(0.8, 10, lambda t: (0, 0.05 * abs(wave(t)), 0))},
                  "plough": {"translation": cycle(0.8, 8, lambda t: (0, 0.07 + 0.04 * wave(t), -0.62))}},
    })


# --- Things to use --------------------------------------------------------------

def things():
    log = Mesh()
    for i, (x, y) in enumerate(((-0.14, 0.13), (0.14, 0.13), (0, 0.36))):
        lathe([(0.13, -0.45, WOOD_LIGHT), (0.13, 0.45, WOOD if i % 2 else WOOD_DARK)], WOOD_LIGHT, 8, (x, y, 0), (90, 0, 0), mesh=log)
    for z in (-0.25, 0.25):
        lathe([(0.30, 0.0), (0.30, 0.04)], (214, 186, 128), 3, (0, 0.21, z), (90, 60, 0), mesh=log)
    save("firewood", Node("firewood", log.tint(0.06)))

    crate = box((0.9, 0.9, 0.9), WOOD, (0, 0.45, 0))
    for x in (-1, 1):
        for z in (-1, 1):
            box((0.12, 0.96, 0.12), WOOD_LIGHT, (x * 0.42, 0.48, z * 0.42), mesh=crate)
    for y in (0.06, 0.90):
        for s in (-1, 1):
            box((0.90, 0.12, 0.08), WOOD_LIGHT, (0, y, s * 0.44), mesh=crate)
            box((0.08, 0.12, 0.90), WOOD_LIGHT, (s * 0.44, y, 0), mesh=crate)
    for s in (-1, 1):
        box((1.02, 0.10, 0.05), WOOD_DARK, (0, 0.48, s * 0.452), (0, 0, 40), mesh=crate)
        box((0.05, 0.10, 1.02), WOOD_DARK, (s * 0.452, 0.48, 0), (40, 0, 0), mesh=crate)
    save("crate", Node("crate", crate.shade(0, 0.7, 0.72).tint(0.05)))

    coal = lathe([(0.26, 0.0, WOOD_DARK), (0.32, 0.18, WOOD_LIGHT), (0.34, 0.34, WOOD), (0.36, 0.42, WOOD_LIGHT)], WOOD_DARK, 10)
    for i in range(7):
        a = i * 2.4
        ball(0.12 + 0.03 * (i % 3), (52, 46, 58), (0.15 * math.sin(a), 0.42 + 0.03 * (i % 4), 0.15 * math.cos(a)), "paint", coal, 0, seed=i, wobble=0.15)
        if i % 2 == 0:
            ball(0.05, (255, 150, 60), (0.13 * math.sin(a + 1), 0.52, 0.13 * math.cos(a + 1)), "fire", coal, 0)
    save("coal_basket", Node("coal_basket", coal))

    ember = ball(0.17, (60, 48, 56), wobble=0.18, detail=0, seed=3)
    ball(0.15, (255, 140, 60), (0, 0.03, 0), "fire", ember, 0, wobble=0.12, seed=8)
    save("ember", Node("ember", ember))

    brazier = Mesh()
    lathe([(0.75, 0.0, STONE_DARK), (0.70, 0.14, STONE), (0.55, 0.22, STONE_LIGHT)], STONE_DARK, 10, mesh=brazier, wobble=0.04, seed=2)
    lathe([(0.17, 0.20), (0.12, 0.40), (0.16, 0.72)], IRON_DARK, 8, mesh=brazier)
    lathe([(0.20, 0.70), (0.48, 0.80), (0.68, 1.05), (0.74, 1.12), (0.66, 1.12), (0.42, 0.90), (0.0, 0.86)], IRON, 12, mesh=brazier)
    lathe([(0.70, 1.02), (0.76, 1.04), (0.76, 1.10), (0.72, 1.13)], COPPER, 12, material="metal", mesh=brazier)
    for i in range(4):
        a = TAU * (i + 0.5) / 4
        box((0.07, 0.44, 0.07), COPPER, (0.72 * math.sin(a), 1.22, 0.72 * math.cos(a)), (0, math.degrees(a), 0), "metal", mesh=brazier, taper=0.6)
    for i in range(6):
        ball(0.15, (70, 66, 78), (0.28 * math.sin(i * 2.1), 0.94, 0.28 * math.cos(i * 2.1)), "paint", brazier, 0, seed=i, wobble=0.2)
    save("brazier", Node("brazier", brazier.shade(0, 0.8, 0.75)))

    # Dark colours: the light of the fire itself would make them pale. A yellow heart between orange tongues.
    flame = lathe([(0.0, 0.0), (0.20, 0.14), (0.23, 0.32), (0.13, 0.66), (0.0, 1.0)], (40, 24, 8), 6, material="heart", wobble=0.10, seed=5)
    for i in range(5):
        a, h = 72 * i + 20, (0.62, 0.80, 0.54, 0.74, 0.66)[i]
        lathe([(0.0, 0.0), (0.13, 0.10), (0.15, h * 0.36), (0.07, h * 0.72), (0.0, h)], (30, 9, 3), 5, (0.21 * math.sin(math.radians(a)), 0.0, 0.21 * math.cos(math.radians(a))),
              (9, a, 0), "tongue", flame, wobble=0.12, seed=i)
    save("flame", Node("flame", flame))

    wheel = Mesh()
    for i in range(12):
        m = TAU * (i + 0.5) / 12
        box((0.36, 0.09, 0.10), RED, (0.62 * math.cos(m), 0.62 * math.sin(m), 0), (0, 0, math.degrees(m) + 90), mesh=wheel)
    for i in range(6):
        a = TAU * i / 6
        box((0.62, 0.06, 0.06), WOOD_LIGHT, (0.31 * math.cos(a), 0.31 * math.sin(a), 0), (0, 0, math.degrees(a)), mesh=wheel)
        cylinder(0.035, 0.20, BRASS, 6, (0.62 * math.cos(a), 0.62 * math.sin(a), 0), (-90, 0, 0), "metal", wheel)
    cylinder(0.12, 0.18, BRASS, 8, (0, 0, 0.09), (-90, 0, 0), "metal", wheel)
    stand = box((0.9, 0.12, 0.5), WOOD_DARK, (0, 0.06, 0.28))
    for x in (-0.26, 0.26):
        box((0.12, 1.1, 0.16), WOOD_DARK, (x, 0.55, 0.26), (0, 0, x * -30), mesh=stand)
    cylinder(0.06, 0.5, IRON, 6, (0, 1.05, 0.40), (-90, 0, 0), mesh=stand)
    cylinder(0.24, 0.16, IRON_LIGHT, 10, (0, 1.05, 0.36), (-90, 0, 0), mesh=stand)
    save("wheel_stand", Node("stand", stand))
    save("wheel", Node("wheel", wheel))

    plate = lathe([(0.98, 0.0), (0.92, 0.10)], STONE_LIGHT, 8, start=0.5)
    lathe([(0.80, 0.10), (0.76, 0.13)], BRASS, 8, mesh=plate, start=0.5, material="metal")
    save("plate", Node("plate", plate))
    save("plate_ring", Node("ring", lathe([(1.22, -0.2), (1.18, 0.07), (1.02, 0.07), (1.0, -0.15)], STONE_DARK, 8, start=0.5)))

    block = ball(1.0, ICE, (0, 0.75, 0), "ice", detail=1, wobble=0.10, seed=11, scale=(0.95, 0.92, 0.95))
    ball(0.6, SNOW, (0.1, 1.42, 0), "snow", block, 1, (1.1, 0.34, 1.1), 0.08, 3)
    save("ice_block", Node("ice", block.tint(0.05)))

    wall = Mesh()
    rng = np.random.default_rng(4)
    for i in range(17):
        x = -4.0 + i * 0.5
        h = 4.6 - 0.07 * x * x + rng.uniform(-0.5, 0.7)
        lathe([(0.62, 0, (112, 172, 220)), (0.58, h * 0.5, (150, 206, 240)), (0.36, h * 0.85, (182, 224, 248)), (0, h, (214, 238, 252))], ICE, 5,
              (x, -0.3, rng.uniform(-0.45, 0.45)), (rng.uniform(-6, 6), rng.uniform(0, 70), rng.uniform(-7, 7)), "ice", wall)
    save("ice_wall", Node("wall", wall.tint(0.05)))

    foot = lathe([(0.55, 0.0, STONE_DARK), (0.50, 0.14, STONE), (0.16, 0.24, STONE_LIGHT), (0.10, 0.62, BRASS)], STONE_DARK, 10)
    save("mirror_foot", Node("foot", foot))
    head = box((1.24, 1.24, 0.08), BRASS, (0, 0, 0.05), material="metal")
    for s in (-1, 1):
        box((1.36, 0.10, 0.18), COPPER, (0, s * 0.64, 0.03), mesh=head)
        box((0.10, 1.36, 0.18), COPPER, (s * 0.66, 0, 0.03), mesh=head)
    box((1.18, 1.18, 0.02), (214, 236, 250), (0, 0, -0.005), material="mirror", mesh=head)
    save("mirror", Node("mirror", head))

    sign = box((0.12, 1.3, 0.12), WOOD_DARK, (0, 0.65, 0.05))
    box((1.1, 0.62, 0.08), WOOD_LIGHT, (0, 1.18, 0), (0, 0, -2), mesh=sign)
    box((1.2, 0.10, 0.22), SNOW, (0, 1.52, 0.0), (0, 0, -2), "snow", mesh=sign, taper=0.8)
    for y, w in ((1.32, 0.8), (1.19, 0.9), (1.06, 0.6)):
        box((w, 0.05, 0.02), WOOD_DARK, (0.0, y, -0.045), (0, 0, -2), mesh=sign)
    save("sign", Node("sign", sign))


def lamps():
    post = cylinder(0.10, 0.12, IRON_DARK, 8)
    cylinder(0.05, 2.5, IRON_DARK, 6, mesh=post, top=0.04)
    box((0.62, 0.06, 0.06), IRON_DARK, (-0.24, 2.44, 0), mesh=post)
    box((0.05, 0.30, 0.05), IRON_DARK, (-0.18, 2.30, 0), (0, 0, 50), mesh=post)
    lathe([(0.23, 0.36), (0.05, 0.54), (0.0, 0.56)], IRON, 6, (-0.48, 1.93, 0), mesh=post)
    lathe([(0.15, 0.0), (0.15, 0.04)], IRON, 6, (-0.48, 1.93, 0), mesh=post)
    lathe([(0.24, 0.0), (0.16, 0.10), (0.0, 0.16)], SNOW, 6, (-0.48, 2.38, 0), material="snow", mesh=post)
    lathe([(0.13, 0.0), (0.19, 0.33)], GLASS, 6, (-0.48, 1.965, 0), material="window", mesh=post)
    save("lamp_post", Node("lamp_post", post))

    # Small ones on a stone, to light on the way.
    lantern = lathe([(0.30, 0.0, STONE_DARK), (0.26, 0.45, STONE), (0.32, 0.50, STONE_LIGHT), (0.30, 0.56, STONE_LIGHT)], STONE_DARK, 6, wobble=0.05, seed=9)
    lathe([(0.15, 0.56), (0.15, 0.60)], IRON, 6, mesh=lantern)
    for i in range(3):
        a = TAU * i / 3
        box((0.03, 0.34, 0.03), IRON_DARK, (0.14 * math.sin(a), 0.76, 0.14 * math.cos(a)), mesh=lantern)
    lathe([(0.22, 0.92, IRON), (0.05, 1.05, COPPER), (0.0, 1.10, COPPER)], IRON, 6, mesh=lantern)
    lathe([(0.10, 0.60), (0.12, 0.76), (0.09, 0.92)], GLASS, 6, material="window", mesh=lantern)
    save("lantern", Node("lantern", lantern))


# --- Buildings -------------------------------------------------------------------

def window(mesh, at, turn=0, size=(0.62, 0.74)):
    """Looks to -z; `turn` 90 looks to -x."""
    w, h = size
    part = box((w + 0.16, h + 0.16, 0.10), WOOD_LIGHT)
    box((w, h, 0.03), (96, 112, 144), (0, 0, -0.055), material="window", mesh=part)
    box((0.05, h, 0.05), WOOD_LIGHT, (0, 0, -0.06), mesh=part)
    box((w, 0.05, 0.05), WOOD_LIGHT, (0, 0, -0.06), mesh=part)
    box((w + 0.26, 0.07, 0.20), SNOW, (0, -h / 2 - 0.05, -0.07), material="snow", mesh=part)
    mesh.merge(part, at, (0, turn, 0))


def roof(mesh, width, depth, height, y, color, thick=0.22, over=0.45):
    """Two slopes that meet above x = 0, with snow on them. The gables look to -z and +z."""
    half, slope = width / 2 + over, height / (width / 2)
    angle, length = math.degrees(math.atan(slope)), math.hypot(half, half * slope)
    for s in (-1, 1):
        centre = (s * half / 2, y + height - half / 2 * slope, 0)
        box((length, thick, depth + 2 * over), color, centre, (0, 0, -s * angle), mesh=mesh)
        up = (s * math.sin(math.radians(angle)) * 0.22, math.cos(math.radians(angle)) * 0.22, 0)
        box((length + 0.04, 0.26, depth + 2 * over + 0.12), SNOW_BLUE, tuple(a + b for a, b in zip(centre, up)), (0, 0, -s * angle),
            material="snow", top=SNOW, taper=0.95, mesh=mesh)
    for z in (-depth / 2, depth / 2):
        tri = [(-width / 2, y, z), (width / 2, y, z), (0, y + height, z)]
        mesh.add("paint", tri if z > 0 else tri[::-1], WOOD)


def house(name, width, depth, walls, height, plaster, roof_color, windows):
    m = box((width + 0.2, 0.5, depth + 0.2), STONE_DARK, (0, 0.25, 0))
    top = walls + 0.2
    box((width, walls, depth), plaster, (0, walls / 2 + 0.2, 0), mesh=m)
    for x in (-1, 1):
        box((0.2, 0.2, depth), WOOD_DARK, (x * width / 2, top - 0.1, 0), mesh=m)
        box((width, 0.2, 0.2), WOOD_DARK, (0, top - 0.1, x * depth / 2), mesh=m)
        for z in (-1, 1):
            box((0.2, walls, 0.2), WOOD_DARK, (x * width / 2, walls / 2 + 0.2, z * depth / 2), mesh=m)
    roof(m, width, depth, height, top, roof_color)
    places = {"front": lambda u, y: ((u, y, -depth / 2 - 0.02), 0), "back": lambda u, y: ((u, y, depth / 2 + 0.02), 180),
              "left": lambda u, y: ((-width / 2 - 0.02, y, u), 90), "right": lambda u, y: ((width / 2 + 0.02, y, u), -90)}
    for u, y, side in windows:
        window(m, *places[side](u, y))
    box((1.1, 1.9, 0.12), WOOD_DARK, (0, 1.2, -depth / 2 - 0.03), mesh=m)
    box((0.9, 1.75, 0.14), roof_color, (0, 1.12, -depth / 2 - 0.05), mesh=m)
    ball(0.05, BRASS, (0.32, 1.1, -depth / 2 - 0.15), "metal", m, 0)
    box((1.4, 0.22, 0.7), STONE, (0, 0.11, -depth / 2 - 0.4), mesh=m)
    x = width * 0.27
    box((0.6, height + 1.0, 0.6), STONE, (x, top + height * 0.5 + 0.35, depth * 0.2), mesh=m)
    box((0.72, 0.16, 0.72), STONE_DARK, (x, top + height + 0.80, depth * 0.2), mesh=m)
    box((0.66, 0.16, 0.66), SNOW, (x, top + height + 0.95, depth * 0.2), material="snow", mesh=m, taper=0.8)
    save(name, Node(name, m.shade(0.2, 1.8, 0.78).tint(0.03)))


def houses():
    house("house_a", 5.0, 5.4, 2.6, 2.3, (196, 170, 150), (156, 66, 60),
          [(-1.5, 1.6, "front"), (1.5, 1.6, "front"), (0, 3.5, "front"), (-1.2, 1.6, "left"), (1.2, 1.6, "left"), (0, 1.6, "right"), (0, 1.6, "back")])
    house("house_b", 4.2, 4.6, 3.6, 2.6, (168, 178, 190), (72, 92, 124),
          [(-1.3, 1.6, "front"), (1.3, 1.6, "front"), (-1.0, 3.0, "front"), (1.0, 3.0, "front"), (0, 4.7, "front"), (0, 1.6, "left"), (0, 3.0, "right"), (0, 1.6, "back")])
    house("house_c", 6.4, 4.6, 2.3, 2.2, (152, 116, 92), (96, 72, 66),
          [(-2.1, 1.5, "front"), (2.1, 1.5, "front"), (0, 3.2, "front"), (0, 1.5, "left"), (0, 1.5, "right")])


def saw_mill():
    """A shed whose doorway looks to -z; the door is a model of its own."""
    m = Mesh()
    w, d, h = 7.0, 6.0, 3.4
    boards = lambda i: WOOD if i % 2 else (124, 82, 56)
    for i in range(14):
        box((0.48, h, 0.16), boards(i), (-w / 2 + 0.25 + i * 0.5, h / 2, d / 2), mesh=m)
    for s in (-1, 1):
        for i in range(12):
            box((0.16, h, 0.48), boards(i), (s * w / 2, h / 2, -d / 2 + 0.25 + i * 0.5), mesh=m)
        for i in range(5):
            box((0.46, h, 0.16), boards(i), (s * (1.42 + i * 0.47), h / 2, -d / 2), mesh=m)
        for z in (-d / 2, d / 2):
            box((0.26, h + 0.1, 0.26), WOOD_DARK, (s * w / 2, h / 2, z), mesh=m)
        box((0.24, h, 0.28), WOOD_DARK, (s * 1.18, h / 2, -d / 2), mesh=m)
    box((w, 0.5, 0.28), WOOD_DARK, (0, h - 0.2, -d / 2), mesh=m)
    roof(m, w, d, 2.0, h, (112, 78, 66))
    window(m, (-w / 2 - 0.08, 1.8, 0.8), 90)
    window(m, (w / 2 + 0.08, 1.8, -0.8), -90)
    window(m, (0, 4.2, -d / 2 - 0.02))
    save("saw_mill", Node("saw_mill", m.shade(0, 2, 0.7).tint(0.05)))

    door = Mesh()
    for i in range(4):
        box((0.52, 2.9, 0.14), (176, 78, 62) if i % 2 else (190, 90, 70), (-0.81 + i * 0.54, 1.45, 0), mesh=door)
    for y in (0.5, 2.4):
        box((2.16, 0.18, 0.22), IRON_DARK, (0, y, 0), mesh=door)
    save("shed_door", Node("door", door))

    saw = box((2.6, 0.7, 1.0), WOOD_DARK, (0, 0.35, 0), top=WOOD_LIGHT)
    for i in range(24):
        a, b = TAU * i / 24, TAU * (i + 1) / 24
        for s, order in ((0.03, 1), (-0.03, -1)):
            tri = [(0, 0.75, s), (0.62 * math.cos(a), 0.75 + 0.62 * math.sin(a), s), (0.70 * math.cos(b), 0.75 + 0.70 * math.sin(b), s)]
            saw.add("metal", tri[::order], (176, 186, 200))
    save("saw", Node("saw", saw))


def gate():
    frame = box((5.0, 0.35, 0.4), WOOD_DARK, (0, 3.85, 0))
    box((5.0, 0.16, 0.5), SNOW, (0, 4.1, 0), material="snow", mesh=frame, taper=0.95)
    for s in (-1, 1):
        box((0.9, 4.0, 0.9), STONE, (s * 2.55, 2.0, 0), mesh=frame, taper=0.9)
        box((1.1, 0.3, 1.1), STONE_DARK, (s * 2.55, 4.1, 0), mesh=frame)
        box((1.0, 0.24, 1.0), SNOW, (s * 2.55, 4.35, 0), material="snow", mesh=frame, taper=0.7)
        box((1.1, 0.4, 1.1), STONE_DARK, (s * 2.55, 0.2, 0), mesh=frame)
    save("gate_frame", Node("frame", frame.shade(0, 2, 0.75).tint(0.04)))
    bars = Mesh()
    for i in range(8):
        x = -1.89 + i * 0.54
        box((0.12, 3.3, 0.12), IRON, (x, 1.7, 0), mesh=bars)
        lathe([(0.10, 0), (0.0, 0.26)], COPPER, 4, (x, 3.34, 0), material="metal", mesh=bars)
    for y in (0.5, 1.9, 3.1):
        box((4.1, 0.14, 0.18), IRON_DARK, (0, y, 0), mesh=bars)
    save("gate_bars", Node("bars", bars))


def bridge():
    """Has its hinge at the origin and lies along -z, 13.4 m long."""
    m = Mesh()
    for i in range(22):
        box((2.5, 0.16, 0.56), WOOD if i % 2 else (152, 104, 70), (0, -0.08, -0.32 - i * 0.61), (0, (i * 37 % 5) - 2, 0), mesh=m)
    for x in (-1.0, 1.0):
        box((0.22, 0.26, 13.4), WOOD_DARK, (x, -0.28, -6.7), mesh=m)
    for x in (-1.2, 1.2):
        for i in range(8):
            box((0.10, 0.9, 0.10), WOOD_DARK, (x, 0.42, -0.3 - i * 1.82), mesh=m)
        box((0.08, 0.10, 13.2), WOOD_LIGHT, (x, 0.88, -6.7), mesh=m)
    save("bridge", Node("bridge", m.tint(0.05)))
    posts = box((3.6, 0.24, 0.3), WOOD_DARK, (0, 3.1, 0))
    for x in (-1.6, 1.6):
        box((0.4, 3.6, 0.4), WOOD_DARK, (x, 1.6, 0), mesh=posts, taper=0.85)
        box((0.5, 0.2, 0.5), SNOW, (x, 3.48, 0), material="snow", mesh=posts, taper=0.7)
    save("bridge_posts", Node("posts", posts))


def lift():
    m = box((3.0, 0.24, 3.0), WOOD, (0, -0.12, 0), top=WOOD_LIGHT)
    for s in (-1, 1):
        box((3.1, 0.18, 0.18), IRON, (0, -0.13, s * 1.5), material="metal", mesh=m)
        box((0.18, 0.18, 3.1), IRON, (s * 1.5, -0.13, 0), material="metal", mesh=m)
        for z in (-1.4, 1.4):
            box((0.12, 1.0, 0.12), IRON_DARK, (s * 1.4, 0.5, z), mesh=m)
        box((0.08, 0.08, 2.8), COPPER, (s * 1.4, 1.0, 0), material="metal", mesh=m)
    save("lift", Node("lift", m))
    tower = box((4.2, 0.3, 0.4), WOOD_DARK, (0, 14.4, 0))
    for x in (-1.85, 1.85):
        for z in (-1.0, 1.0):
            box((0.22, 14.5, 0.22), WOOD_DARK, (x, 7.25, z), mesh=tower)
        for i in range(7):
            box((0.12, 0.12, 2.7), WOOD, (x, 1.0 + i * 2.0, 0), (38 if i % 2 else -38, 0, 0), mesh=tower)
    box((4.3, 0.22, 2.7), WOOD_DARK, (0, 14.62, 0), mesh=tower)
    box((4.5, 0.26, 2.9), SNOW, (0, 14.85, 0), material="snow", mesh=tower, taper=0.93)
    save("lift_tower", Node("lift_tower", tower.tint(0.05)))
    save("rope", Node("rope", cylinder(0.035, 1.0, (92, 80, 74), 5)))


def tower():
    blue = (72, 92, 124)
    m = lathe([(4.6, 0.0, STONE_DARK), (4.3, 1.2, STONE_DARK), (3.7, 1.4, STONE_LIGHT), (3.4, 15.0, STONE), (3.9, 15.5, STONE_LIGHT), (3.9, 16.2, STONE_LIGHT)], STONE, 8, start=0.5)
    lathe([(3.5, 16.2, CREAM), (3.4, 20.4, (214, 196, 172)), (4.1, 20.7, WOOD_DARK), (4.1, 21.0, WOOD_DARK)], STONE, 8, mesh=m, start=0.5)
    lathe([(4.35, 21.0, blue), (1.9, 25.0, blue), (0.35, 29.0, (84, 106, 140)), (0.0, 29.4, (84, 106, 140))], STONE, 8, mesh=m, start=0.5)
    lathe([(4.5, 21.05), (3.05, 23.4), (0, 23.3)], SNOW, 8, material="snow", mesh=m, start=0.5)
    cylinder(0.06, 2.4, IRON_DARK, 5, (0, 28, 0), mesh=m)
    ball(0.3, BRASS, (0, 30.3, 0), "metal", m, 1)
    apothem = math.cos(math.pi / 8)
    face = cylinder(1.45, 0.14, BRASS, 20, (0, 0, 0.07), (-90, 0, 0), "metal")
    cylinder(1.28, 0.10, (150, 160, 182), 20, (0, 0, -0.03), (-90, 0, 0), "window", face)
    for h in range(12):
        b = TAU * h / 12
        box((0.08, 0.24, 0.05), IRON_DARK, (1.05 * math.sin(b), 1.05 * math.cos(b), -0.14), (0, 0, -math.degrees(b)), mesh=face)
    box((0.12, 0.72, 0.05), IRON_DARK, (-0.22, 0.27, -0.16), (0, 0, 40), mesh=face)
    box((0.08, 1.0, 0.05), IRON_DARK, (0.0, 0.5, -0.18), mesh=face)
    for k in range(0, 8, 2):
        a = k * 45
        s, c = math.sin(math.radians(a)), math.cos(math.radians(a))
        r = 3.45 * apothem + 0.05
        m.merge(face, (-s * r, 18.3, -c * r), (0, a, 0))
        for y in (5.4, 9.4, 13.0):
            r = (3.68 - 0.022 * (y - 1.4)) * apothem + 0.02
            window(m, (-s * r, y, -c * r), a, (0.8, 1.3))
    save("clock_tower", Node("clock_tower", m.tint(0.045)))

    f = lathe([(2.6, 0.0, STONE_DARK), (2.5, 0.4, STONE_LIGHT), (2.1, 0.45, STONE_LIGHT)], STONE_DARK, 12, start=0.5)
    lathe([(1.7, 0.4), (2.0, 1.0), (2.05, 2.4), (1.7, 3.3), (0.8, 3.8), (0.62, 3.9)], IRON, 12, mesh=f, start=0.5)
    for y in (1.0, 2.4):
        lathe([(2.02, y - 0.1), (2.12, y - 0.07), (2.12, y + 0.07), (2.02, y + 0.1)], COPPER, 12, material="metal", mesh=f, start=0.5)
    cylinder(0.55, 3.2, IRON, 10, (0, 3.8, 0), mesh=f)
    lathe([(0.58, 0), (0.72, 0.1), (0.72, 0.3), (0.58, 0.4)], COPPER, 10, (0, 6.6, 0), material="metal", mesh=f)
    box((2.1, 1.4, 0.4), IRON_DARK, (0, 1.55, -1.9), mesh=f)
    box((1.7, 1.05, 0.1), (34, 28, 34), (0, 1.55, -2.1), material="window", mesh=f)
    for x in (-0.6, -0.2, 0.2, 0.6):
        box((0.09, 1.1, 0.1), IRON, (x, 1.55, -2.18), mesh=f)
    for y in (0.95, 2.18):
        box((2.0, 0.14, 0.14), COPPER, (0, y, -2.16), material="metal", mesh=f)
    save("furnace", Node("furnace", f.shade(0, 2.2, 0.75).tint(0.03)))
    save("bell", Node("bell", lathe([(0.85, 0.0), (0.72, 0.18), (0.50, 0.85), (0.34, 1.15), (0.0, 1.25)], BRASS, 12, material="metal")))


# --- Nature ----------------------------------------------------------------------

def nature():
    for index, (h, r, tiers) in enumerate(((5.2, 1.6, 4), (7.0, 1.9, 5), (3.6, 1.25, 3))):
        m = cylinder(0.20, h * 0.35, WOOD_DARK, 5, top=0.14)
        for t in range(tiers):
            f = t / tiers
            y, rr, th = h * (0.16 + 0.70 * f), r * (1 - 0.72 * f), h * 0.36 * (1 - 0.35 * f)
            seed = index * 10 + t
            lathe([(rr * 0.25, y + 0.12 * rr, PINE_DARK), (rr, y, PINE_DARK), (rr * 0.42, y + th * 0.55, PINE), (0.0, y + th, PINE)], PINE, 7, mesh=m, wobble=0.10, seed=seed, start=t * 0.37)
            lathe([(rr * 0.80, y + th * 0.21), (rr * 0.42, y + th * 0.62), (0.0, y + th * 1.05)], SNOW, 7, material="snow", mesh=m, wobble=0.12, seed=seed, start=t * 0.37)
        save("pine_" + "abc"[index], Node("pine", m.tint(0.06, index)))
    for index, scale in enumerate(((1.0, 0.8, 0.9), (1.2, 1.35, 0.95), (1.5, 0.6, 1.2))):
        m = ball(1.0, STONE, (0, 0.35, 0), detail=1, wobble=0.16, seed=20 + index, scale=scale)
        ball(0.82, SNOW, (0.05, 0.35 + scale[1] * 0.42, 0), "snow", m, 1, (scale[0], scale[1] * 0.68, scale[2]), 0.10, 30 + index)
        save("rock_" + "abc"[index], Node("rock", m.shade(-0.4, 0.8, 0.6).tint(0.07, index)))
    save("step_stone", Node("stone", lathe([(0.95, -3.0, STONE_DARK), (1.05, -0.6, STONE_DARK), (1.0, -0.12, STONE), (0.9, 0.0, SNOW)], STONE_DARK, 8, wobble=0.05, seed=5)))
    save("floe", Node("floe", lathe([(1.25, -0.42, (112, 172, 220)), (1.45, -0.05, (160, 212, 242)), (1.35, 0.0, SNOW)], ICE, 7, wobble=0.07, seed=6, material="snow")))
    fence = Mesh()
    for x in (-1.2, 1.2):
        box((0.14, 1.1, 0.14), WOOD_DARK, (x, 0.5, 0), mesh=fence)
        box((0.2, 0.1, 0.2), SNOW, (x, 1.08, 0), material="snow", mesh=fence, taper=0.7)
    for y in (0.4, 0.8):
        box((2.5, 0.12, 0.07), WOOD, (0, y, -0.03), (0, 0, 1.5 if y < 0.6 else -1), mesh=fence)
    save("fence", Node("fence", fence.tint(0.08)))
    pile = box((1.0, 0.12, 2.2), SNOW, (0, 1.36, 0), material="snow", taper=0.8)
    for row in range(3):
        for i in range(4 - row):
            lathe([(0.24, -1.2, WOOD_LIGHT), (0.24, 1.2, WOOD if (i + row) % 2 else WOOD_DARK)], WOOD_LIGHT, 8, (-0.75 + i * 0.5 + row * 0.25, 0.24 + row * 0.42, 0), (90, 0, 0), mesh=pile)
    save("wood_pile", Node("pile", pile.tint(0.06)))
    dock = Mesh()
    for i in range(6):
        box((3.2, 0.14, 0.46), WOOD if i % 2 else WOOD_LIGHT, (0, -0.07, -0.25 - i * 0.5), mesh=dock)
    for x in (-1.3, 1.3):
        box((0.2, 0.22, 3.0), WOOD_DARK, (x, -0.25, -1.5), mesh=dock)
        box((0.18, 3.0, 0.18), WOOD_DARK, (x, -1.6, -0.6), (18, 0, 0), mesh=dock)
    save("dock", Node("dock", dock.tint(0.05)))
    wing = [(0, 0, 0.2), (0.9, 0.18, 0.1), (0, 0, -0.2), (0, 0, 0.2), (0, 0, -0.2), (-0.9, 0.18, 0.1)]
    save("bird", Node("bird", Mesh().add("paint", wing, (54, 58, 76)).add("paint", wing[::-1], (54, 58, 76))))


# --- Air: splinters, light, stars, northern light -------------------------------

def air():
    # The brook: lines of foam that repeat after 12 m, and a ring around a stone. Both lie flat.
    rng = np.random.default_rng(31)
    lines = [(rng.uniform(0, 12), rng.uniform(-6.5, 6.5), rng.uniform(0.5, 2.1), rng.uniform(0.03, 0.075)) for _ in range(34)]
    m = Mesh()
    for tile in range(-3, 3):
        for x, z, long, wide in lines:
            a, b, c, d = (x + tile * 12 - long / 2, 0, z), (x + tile * 12, 0, z - wide), (x + tile * 12 + long / 2, 0, z + wide * 0.4), (x + tile * 12, 0, z + wide)
            m.add("foam", [a, d, c, a, c, b], (176, 208, 232))
    save("ripples", Node("ripples", m))
    ring, n = Mesh(), 14
    inner, outer = rng.uniform(0.92, 1.0, n), rng.uniform(1.14, 1.34, n)
    at = lambda r, i: (r[i % n] * math.cos(TAU * i / n), 0, r[i % n] * math.sin(TAU * i / n))
    for i in range(n):
        a, b, c, d = at(inner, i), at(outer, i), at(outer, i + 1), at(inner, i + 1)
        ring.add("foam", [a, c, b, a, d, c], (214, 232, 246))
    save("foam_ring", Node("foam_ring", ring))
    save("shard", Node("shard", lathe([(0.0, -0.2), (0.12, 0.0), (0.0, 0.26)], ICE, 4, material="ice")))
    save("beam", Node("beam", box((0.16, 0.16, 1.0), (255, 214, 140), (0, 0, -0.5), material="flame")))

    rng = np.random.default_rng(9)
    m = Mesh()
    for _ in range(520):
        d = rng.normal(size=3)
        d[1] = abs(d[1]) + 0.08
        d /= np.linalg.norm(d)
        s = rng.uniform(0.25, 0.7) * (1.7 if rng.random() < 0.08 else 1)
        side = np.cross(d, (0, 1, 0.01))
        side /= np.linalg.norm(side)
        up, c = np.cross(side, d), d * 300.0
        q = [c - side * s, c - up * s, c + side * s, c + up * s]
        m.add("star", [q[0], q[1], q[2], q[0], q[2], q[3], q[0], q[2], q[1], q[0], q[3], q[2]], (255, 255, 255))
    save("stars", Node("stars", m))

    m = Mesh()  # curtains of light, brighter at the lower edge
    for band, (z, y, amp, name) in enumerate(((-250, 95, 20, "green"), (-285, 120, 26, "blue"), (-230, 78, 16, "violet"))):
        n = 72
        xs = np.linspace(-230, 230, n)
        zs = z + amp * np.sin(xs * 0.028 + band * 1.7) + 6 * np.sin(xs * 0.11 + band)
        ys = y + 10 * np.sin(xs * 0.017 + band)
        ray = 0.7 + 0.3 * np.sin(np.arange(n) * 1.9 + band)
        fade = np.sin(np.pi * np.arange(n) / (n - 1))
        levels = ((0.0, 0.0), (0.10, 0.75), (0.45, 0.32), (1.0, 0.0))
        for i in range(n - 1):
            for (h0, b0), (h1, b1) in zip(levels, levels[1:]):
                corner = lambda k, h, b: ((xs[k], ys[k] + h * 62 * ray[k], zs[k]), (255, 255, 255, 255 * b * fade[k] * ray[k]))
                q = [corner(i, h0, b0), corner(i + 1, h0, b0), corner(i + 1, h1, b1), corner(i, h1, b1)]
                order = [q[k] for k in (0, 1, 2, 0, 2, 3)]
                m.add("aurora_" + name, [p for p, _ in order], [c for _, c in order])
    save("aurora", Node("aurora", m))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for make in (fenn, shoveler, things, lamps, houses, saw_mill, gate, bridge, lift, tower, nature, air):
        make()
    files = os.listdir(OUT)
    print("%d models, %.2f MB" % (len(files), sum(os.path.getsize(os.path.join(OUT, f)) for f in files) / 1e6))
