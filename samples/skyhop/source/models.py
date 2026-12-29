"""Make Skyhop's meshes in metres, with each character facing +z."""
from math import cos, sin, tau
from pathlib import Path
import random
import sys

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent / "kadamati" / "source"))
from kit import Mesh, ball, box, cylinder, lathe, rot, write_glb

rng = random.Random(484)
cream = (255, 239, 195)
fur = (255, 247, 220)
cocoa = (62, 33, 38)
leather = (144, 64, 32)
teal = (16, 171, 168)
red = (229, 61, 43)
gold = (255, 174, 28)
wood = (179, 91, 48)
leaf = (69, 149, 49)


def save(name, mesh):
    write_glb(ROOT / "models" / (name + ".glb"), mesh)


def oval(mesh, at, size, color, turn=(0, 0, 0), detail=2):
    mesh.merge(spheres[detail], at, turn, scale=size, tint=np.array(color) / 255)


spheres = [ball(detail=i, smooth_angle=100) for i in range(4)]


def beam(mesh, a, b, width, color, sides=8, taper=1):
    x, y, z = np.subtract(b, a)
    length = np.linalg.norm([x, y, z])
    turn = (np.degrees(np.arccos(y / length)), np.degrees(np.arctan2(x, z)), 0)
    cylinder(width, length, sides, a, turn, top=width * taper, color=color, mesh=mesh)


def pilot():
    # The ears, limbs and scarf have local pivots for the run and jump cycles.
    body = Mesh()
    oval(body, (0, .45, 0), (.315, .34, .265), red)
    oval(body, (0, .34, 0), (.32, .16, .264), (32, 63, 88))
    oval(body, (0, .49, .21), (.19, .23, .06), (255, 140, 50))
    box((.025, .32, .025), (0, .49, .27), color=cream, mesh=body)
    oval(body, (0, .72, 0), (.365, .145, .335), teal)
    oval(body, (.015, .674, .3), (.092, .086, .041), gold)
    oval(body, (0, .66, .34), (.045, .045, .018), (255, 248, 135))
    # A little leather mailbag with a sealed letter.
    oval(body, (0, .49, -.256), (.254, .239, .124), leather)
    oval(body, (0, .545, -.285), (.255, .153, .119), (200, 104, 49))
    box((.285, .18, .018), (0, .494, -.407), color=cream, mesh=body)
    for s in (-1, 1):
        beam(body, (.138*s, .58, -.42), (0, .485, -.42), .009, leather)
    oval(body, (0, .486, -.43), (.045, .043, .016), red)
    oval(body, (0, .245, -.295), (.115, .115, .105), fur)
    save("jacket", body)

    head = Mesh()
    oval(head, (0, 0, 0), (.475, .436, .405), fur, detail=3)
    for s in (-1, 1):
        oval(head, (s*.19, -.022, .371), (.056, .078, .032), cocoa, (0, s*22, 0))
        oval(head, (s*.19-.011, .006, .401), (.019, .025, .012), (255, 254, 245))
        oval(head, (s*.278, -.115, .311), (.078, .037, .017), (255, 135, 120), (12, s*33, 0))
        oval(head, (s*.059, -.109, .39), (.089, .063, .028), (255, 253, 240))
        beam(head, (0, -.125, .42), (s*.033, -.151, .415), .009, cocoa)
        beam(head, (s*.033, -.151, .415), (s*.064, -.136, .411), .009, cocoa)
    oval(head, (0, -.092, .42), (.045, .03, .025), cocoa)
    # Flying goggles sit above the eyes.
    oval(head, (0, .207, 0), (.447, .128, .368), leather, (-8, 0, 0))
    for s in (-1, 1):
        for depth, radius, color in [(0, .16, cocoa), (.022, .15, gold), (.044, .118, (28, 74, 97))]:
            oval(head, (s*.174, .267, .274+depth), (radius, radius, .05), color, (-30, s*18, 0))
        oval(head, (s*.171-.025, .318, .353), (.063, .02, .014), (122, 224, 240), (-24, 0, 32))
        oval(head, (s*.451, .139, .009), (.044, .087, .083), gold)
    save("head", head)
    ear = Mesh()
    oval(ear, (0, .202, 0), (.111, .357, .093), fur)
    oval(ear, (0, .242, .061), (.067, .263, .042), (255, 163, 147))
    save("ear", ear)
    paw = Mesh()
    oval(paw, (0, -.089, 0), (.119, .181, .125), red)
    oval(paw, (0, -.213, 0), (.126, .125, .13), fur)
    save("paw", paw)
    boot = Mesh()
    oval(boot, (0, -.081, 0), (.112, .14, .108), (36, 61, 80))
    oval(boot, (0, -.192, .048), (.147, .118, .177), leather)
    oval(boot, (0, -.263, .046), (.148, .049, .18), (249, 167, 63))
    save("boot", boot)
    scarf = Mesh()
    oval(scarf, (0, 0, -.275), (.101, .046, .38), teal)
    oval(scarf, (0, .002, -.52), (.08, .036, .038), (133, 239, 201))
    save("scarf", scarf)


def beetle():
    m = Mesh()
    plum, pink = (84, 36, 127), (228, 126, 255)
    oval(m, (0, .411, 0), (.52, .43, .47), plum)
    for s in (-1, 1):
        oval(m, (s*.218, .56, -.112), (.316, .343, .425), (157, 71, 204))
        for z in (-.22, .04):
            oval(m, (s*.465, .684, z), (.086, .07, .083), pink, detail=1)
        for z in (-.22, .19):
            oval(m, (s*.323, .112, z), (.161, .111, .158), cocoa)
        oval(m, (s*.179, .46, .426), (.121, .16, .066), cream)
        oval(m, (s*.148, .44, .475), (.06, .096, .039), cocoa)
        beam(m, (s*.111, .78, .09), (s*.267, 1.05, .204), .031, plum)
        oval(m, (s*.267, 1.05, .204), (.084,)*3, gold)
    save("bug", m)


def token():
    m = Mesh()
    lathe([(.28, -.057), (.315, -.036), (.315, .036), (.28, .057)], 32, turn=(90, 0, 0), color=gold, mesh=m)
    for s in (-1, 1):
        lathe([(.299, .046), (.277, .076), (.252, .076), (.238, .056)], 32,
              turn=(90*s, 0, 0), color=(255, 250, 133), mesh=m, caps=False)
        for i in range(8):
            a = i*tau/8
            radius = .211 if i%2 == 0 else .094
            r = .094 if i%2 == 0 else .211
            p = (sin(a)*radius, cos(a)*radius, .059*s)
            q = (sin(a+tau/8)*r, cos(a+tau/8)*r, .059*s)
            m.add("paint", [(0, 0, .121*s), q, p] if s > 0 else [(0, 0, .121*s), p, q],
                  color=(255, 252, 170))
    save("coin", m)


def island(width, depth, name):
    """Rounded turf rim, faceted layers of stone, clumps of grass and trailing vines."""
    m = Mesh()
    x, z = width/2, depth/2
    angles = np.linspace(0, tau, 49)
    def rounded(a):
        return np.sign(a)*np.abs(a)**.31
    outline = np.stack([rounded(np.sin(angles)), rounded(np.cos(angles))], 1)
    rows, colors = [], []
    for scale, y, noise, color in [
        (.18, -3.2, .42, (108, 61, 65)), (.65, -2.32, .34, (158, 82, 61)),
        (.87, -1.65, .25, (193, 113, 74)), (.93, -.95, .19, (168, 85, 57)),
        (.94, -.42, .11, (120, 67, 45)), (.99, -.4, .14, (48, 109, 46)),
        (1, -.22, .08, (109, 162, 46)), (.99, -.07, .02, (165, 201, 49)),
        (.954, 0, 0, (161, 206, 54))]:
        row, c = [], []
        for u, v in outline:
            k = scale + noise*rng.uniform(-.13, .13)
            row.append((u*k*x, y+rng.uniform(-noise, noise), v*k*z))
            c.append(np.multiply(color, rng.uniform(.92, 1.06)))
        row[-1], c[-1] = row[0], c[0]
        rows.append(row)
        colors.append(c)
    m.grid("paint", rows, color=colors)
    # Subdivide the top for patches of colour under the grass.
    turf = [(138, 191, 55), (149, 198, 60), (128, 183, 52), (156, 204, 67)]
    for radius in np.linspace(.90, .001, 15):
        rows.append([(u*x*radius, 0, v*z*radius) for u, v in outline])
        colors.append([rng.choice(turf) for _ in outline])
    m.grid("paint", rows[8:], color=colors[8:], n=np.broadcast_to([0, 1, 0], np.shape(rows[8:])))
    for i, (u, v) in enumerate(outline[:-1]):
        if i%3 == 1:
            oval(m, (u*x*.78, -1.63, v*z*.78), (.48, .93, .53), (160, 88, 65), detail=0)
        if rng.random() < .66:
            for j in range(rng.randint(2, 8)):
                oval(m, (u*x*.991+.05*sin(j*2), -.3-j*.14, v*z*.991), (.157, .2, .134),
                     rng.choice([leaf, (109, 173, 46), (86, 126, 42)]), detail=0)
    blades, tones = [], []
    for _ in range(int(width*depth*31)):
        a, b = rng.uniform(-x, x), rng.uniform(-z, z)
        if (a/x)**6 + (b/z)**6 > .74 or (abs(a)<1.5 and rng.random()<.79):
            continue
        base = rng.choice(turf)
        for j in range(3):
            h = rng.uniform(.05, .215) if abs(a)>1.5 else rng.uniform(.035, .074)
            dx = (j-1)*.059
            blades.extend([(a+dx-.023, 0, b), (a+dx+.023, 0, b), (a+dx*2, h, b+.025)])
            tones.extend([(75, 141, 38), base, (206, 225, 75)])
    m.add("paint", blades, n=np.tile([0, 1, 0], (len(blades), 1)), color=tones)
    save(name, m)


def plants():
    m = Mesh()
    beam(m, (0, -.12, 0), (.06, 1.9, 0), .26, wood, taper=.59)
    crowns = []
    for i in range(7):
        a = i*tau/7
        end = (.87*sin(a), rng.uniform(1.7, 2.45), .87*cos(a))
        beam(m, (0, .91, 0), end, .119, wood, taper=.5)
        oval(m, end, (.91, .884, .866), rng.choice([leaf, (104, 167, 40), (127, 187, 45)]), detail=1)
        crowns.append((end, (.86, .83, .81)))
    oval(m, (0, 2.76, 0), (1.31, .976, 1.29), (140, 187, 42))
    crowns.append(((0, 2.76, 0), (1.28, .96, 1.27)))
    # Folded leaves catch the light at different angles around the crown.
    for center, size in crowns:
        for i in range(224):
            turn = rot(rng.uniform(-36, 36), i*137.5, rng.uniform(-20, 20))
            direction = turn[:, 2]
            base = center + direction * size
            tip = base + direction * rng.uniform(.165, .356)
            middle = (base + tip)*.5
            edge = turn[:, 0]*.099
            ridge = middle + turn[:, 1]*.047
            shade = rng.choice([leaf, (134, 184, 44), (173, 204, 48), (103, 164, 47)])
            for side in (-1, 1):
                corner = middle + side*edge
                p = [base, ridge, corner, corner, ridge, tip]
                m.add("paint", p if side > 0 else p[::-1], color=shade)
    for i in range(42):
        a, b = i*2.4, rng.uniform(-.47, 1)
        x, y, z = 1.63*cos(b)*sin(a), 2.27+1.54*sin(b), 1.63*cos(b)*cos(a)
        if i%3:
            oval(m, (x, y, z), (.285, .276, .286), rng.choice([leaf, (140, 190, 53), (85, 159, 44)]), detail=1)
        else:
            oval(m, (x, y, z), (.186, .202, .184), (255, 111, 17))
            oval(m, (x+.06, y+.194, z), (.125, .044, .066), (58, 122, 31), (0, 0, 32), 1)
    save("tree", m)

    m = Mesh()
    for i in range(15):
        a = rng.uniform(0, tau)
        x, z, h = .46*sin(a), .56*cos(a), rng.uniform(.2, .58)
        oval(m, (x, h*.29, z), (.139, h*.53, .096), rng.choice([leaf, (83, 169, 67)]), (19, 0, x*83), 1)
        if i%2:
            continue
        beam(m, (x, .01, z), (x, h, z), .017, leaf, 5)
        color = rng.choice([cream, (255, 88, 89), (255, 177, 14), (242, 122, 178)])
        for j in range(5):
            angle = j*tau/5
            oval(m, (x+.098*sin(angle), h+.09*cos(angle), z-.043*cos(angle)), (.075, .081, .06), color, detail=1)
        oval(m, (x, h+.02, z+.052), (.075,)*3, gold, detail=1)
    save("flowers", m)


def woodwork():
    m = Mesh()
    for x in (-1, 0, 1):
        box((.153, .85, .153), (x, .395, 0), color=wood, mesh=m)
        box((.194, .072, .194), (x, .8, 0), color=(229, 138, 63), mesh=m)
    for y in (.22, .59):
        box((2.19, .145, .083), (0, y, .062), color=(198, 115, 55), mesh=m)
    save("fence", m)
    m = Mesh()
    box((.14, 1.46, .138), (0, .695, 0), color=leather, mesh=m)
    box((1.41, .83, .123), (0, 1.106, .089), color=wood, mesh=m)
    for y in (.744, 1.47):
        box((1.45, .083, .143), (0, y, .11), color=(221, 130, 58), mesh=m)
    box((.128, .5, .033), (0, 1.076, .17), color=cream, mesh=m)
    for s in (-1, 1):
        box((.135, .405, .036), (.136*s, 1.213, .17), turn=(0, 0, s*47), color=cream, mesh=m)
        oval(m, (.569*s, 1.113, .16), (.042,)*3, cocoa, detail=1)
    save("sign", m)
    m = Mesh()
    for i in range(18):
        x, z = .17*sin(i*.46), 4.65-i*.55
        oval(m, (x, -.014, z), (1.23+.14*sin(i), .042, .777), (230, 160+int(9*cos(i)), 81), detail=1)
        for _ in range(11):
            a = x+rng.uniform(-1.39, 1.39)
            oval(m, (a, .022 if abs(a)<1.14 else .003, z+rng.uniform(-.41, .41)),
                 (rng.uniform(.024, .106), .011, .05), rng.choice([cream, (198, 119, 56), (247, 189, 96)]), detail=0)
    save("trail", m)


def mill():
    m = Mesh()
    lathe([(1.45, 0), (1.41, .64), (1, 4.54)], 16, color=cream, mesh=m)
    for r, y in [(1.48, .15), (1.18, 3.21), (1.31, 4.43)]:
        cylinder(r, .181, 16, (0, y, 0), color=wood, mesh=m)
    lathe([(1.43, 4.62), (1.4, 4.8), (.21, 6.01)], 16, color=red, mesh=m)
    oval(m, (0, 6.09, 0), (.218,)*3, gold)
    for angle in range(0, 360, 60):
        for y, r, w, h in [(1, 1.355, .8, 1.96), (2.65, 1.19, .42, .85)]:
            box((w, h, .155), rot(y=angle)@[0, y, r], (0, angle, 0), color=(36, 101, 109), mesh=m)
            box((w+.16, .094, .231), rot(y=angle)@[0, y+h*.5, r], (0, angle, 0), color=wood, mesh=m)
    save("mill", m)
    m = Mesh()
    for angle in range(0, 360, 90):
        blade = Mesh()
        box((.143, 3.36, .144), (0, 1.68, 0), color=wood, mesh=blade)
        box((.55, 2.47, .075), (.302, 2.073, 0), color=cream, mesh=blade)
        for y in (.83, 1.41, 2, 2.58, 3.31):
            box((.679, .066, .111), (.24, y, 0), color=wood, mesh=blade)
        box((.52, .245, .089), (.304, 3.174, 0), color=red, mesh=blade)
        m.merge(blade, turn=(0, 0, angle))
    cylinder(.336, .41, 16, (0, 0, -.162), (90, 0, 0), color=leather, mesh=m)
    oval(m, (0, 0, .24), (.236, .236, .132), gold)
    save("sails", m)


def balloon():
    for name, color in [("melon", red), ("mint", teal)]:
        m = Mesh()
        # Striped, scalloped envelope tapering to a brass burner.
        for i in range(12):
            a = np.linspace(i*tau/12, (i+1)*tau/12, 9)
            rings = []
            for r, y in [(.42, -2.96), (1, -2.15), (1.86, -1.1), (2.18, 0), (2.13, .86), (1.6, 1.72), (.86, 2.24), (.1, 2.42)]:
                radius = r*(1+.064*np.sin(a*6)**2)
                rings.append(np.stack([radius*np.sin(a), a*0+y, radius*np.cos(a)], 1))
            m.grid("paint", rings, color=color if i%2 else cream)
        cylinder(.48, .248, 16, (0, -3.08, 0), color=gold, mesh=m)
        box((.97, .68, .97), (0, -4.25, 0), color=wood, taper=1.15, mesh=m)
        for x in (-.47, .47):
            for z in (-.47, .47):
                beam(m, (x, -4, z), (x*1.52, -2.2, z*1.52), .034, cocoa)
        save(name, m)


def summit():
    m = Mesh()
    for s in (-1, 1):
        box((.356, 3.88, .356), (s*1.56, 1.94, 0), color=red, mesh=m)
        for y in (.19, .57, 3.23, 3.68):
            box((.437, .186, .437), (s*1.56, y, 0), color=gold, mesh=m)
        beam(m, (s*1.56, 2.73, 0), (s*.76, 3.66, 0), .124, leather)
    box((4.12, .361, .59), (0, 3.83, 0), color=leather, mesh=m)
    box((4.43, .29, .89), (0, 4.08, 0), color=teal, taper=.85, mesh=m)
    save("arch", m)
    m = Mesh()
    lathe([(1.025, -2), (1.025, -1.87), (.817, -1.685), (.724, -.794), (.593, -.51),
           (.34, -.381), (.203, -.278), (.153, 0)], 32, color=gold, mesh=m)
    for y, r in [(-1.906, 1.034), (-1.59, .827), (-.804, .753)]:
        cylinder(r, .092, 32, (0, y, 0), color=(255, 228, 71), mesh=m)
    oval(m, (0, -2.053, 0), (.25, .31, .25), (217, 96, 22))
    save("bell", m)
    m = Mesh()
    cylinder(.064, 3.1, 10, color=wood, mesh=m)
    oval(m, (0, 3.15, 0), (.156,)*3, gold)
    save("pole", m)
    m = Mesh()
    box((1.29, .883, .072), (.65, 0, 0), color=red, mesh=m)
    box((.371, .371, .106), (.596, 0, 0), (0, 0, 45), color=cream, mesh=m)
    save("flag", m)


if __name__ == "__main__":
    pilot()
    beetle()
    token()
    island(10, 10, "garden")
    island(6, 6, "meadow")
    island(4.5, 4.5, "step")
    plants()
    woodwork()
    mill()
    balloon()
    summit()
