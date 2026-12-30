"""Material files of the people, and the small repeating pictures: pores of the skin, threads of the cloth."""
import json
import os
import numpy as np
from people_mesh import height_to_normal, noise, save_image, save_normals, triangles

PLAIN = os.environ.get("PEOPLE_PLAIN") == "1"  # without the fields that older engines do not know


def tiles(path):
    n = 512
    rng = np.random.default_rng(3)
    # Pores: small pits between fine lines, a cell for each.
    g = 44
    y, x = np.mgrid[0:n, 0:n] / n * g
    jitter = rng.uniform(.1, .9, (g, g, 2))
    d1, d2 = np.full((n, n), 9.), np.full((n, n), 9.)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            i, j = (y.astype(int) + dy), (x.astype(int) + dx)
            p = jitter[i % g, j % g]
            d = np.hypot(y - i - p[..., 0], x - j - p[..., 1])
            d2 = np.minimum(d2, np.maximum(d1, d))
            d1 = np.minimum(d1, d)
    h = -.9 * np.exp(-(d1 / .20) ** 2) - .55 * np.exp(-((d2 - d1) / .10) ** 2) + .15 * noise((n, n), 60, rng, 3)
    save_normals(path / "people_pores_normal", height_to_normal(h.astype(np.float32), 2.2), 90)
    # Threads: over and under each other.
    n, t = 512, 64
    y, x = np.mgrid[0:n, 0:n] / n * t
    over = (np.floor(x) + np.floor(y)) % 2
    a, b = np.abs(np.sin(np.pi * x)), np.abs(np.sin(np.pi * y))
    thick = 1 + .25 * rng.normal(0, 1, t)[np.floor(x).astype(int)], 1 + .25 * rng.normal(0, 1, t)[np.floor(y).astype(int)]
    h = np.where(over > 0, a ** .5 * thick[0] * (.55 + .45 * b), b ** .5 * thick[1] * (.55 + .45 * a))
    save_normals(path / "people_threads_normal", height_to_normal(h.astype(np.float32), 1.6), 90)
    c = .5 + .10 * (h - h.mean())
    save_image(path / "people_threads", np.repeat(np.clip(c, 0, 1)[..., None], 3, 2).astype(np.float32), 88)


def scale_of(part):
    """Metres for one unit of the UVs."""
    p, q = part.p[part.tris], part.uv[part.tris]
    real = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum()
    a, b = q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]
    return float(np.sqrt(real / np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum()))


NEW = {"kind", "scatter", "translucency", "translucency_image", "scatter_color", "detail_normal_image", "detail_normal_scale", "detail_image",
       "detail_uv_scale", "iris_center", "iris_radius", "iris_depth", "iris_rim", "strand_shift", "sheen_color", "sheen_roughness", "porosity"}


def write(path, name, **data):
    out = dict(version=1, **data)
    if PLAIN:
        out = {k: v for k, v in out.items() if k not in NEW}
        if out.get("alpha_mode") == "hashed": out.update(alpha_mode="mask", alpha_cutoff=.4)
    (path / (name + ".json")).write_text(json.dumps(out, indent=2) + "\n")


def maps(name):
    i = "images/" + name
    return dict(base_color_image=i, normal_image=i + "_normal", metallic_roughness_image=i + "_packed", occlusion_image=i + "_packed")


def person(path, name, parts):
    """The materials of one person."""
    s = {q.material.split("_")[-1]: scale_of(q) for q in parts}
    pores = lambda k, size: dict(detail_normal_image="images/people_pores_normal", detail_uv_scale=[round(s[k] / size * (1 if k != "head" else .74), 1), round(s[k] / size * (1 if k != "head" else 1.36), 1)])
    write(path, f"people_{name}_head", kind="skin", **maps(f"people_{name}_head"), roughness=1, normal_scale=.8, translucency=.3, translucency_image="images/people_glow_data", **pores("head", .036), detail_normal_scale=.45)
    if f"people_{name}_skin" not in [q.material for q in parts]: return
    write(path, f"people_{name}_skin", kind="skin", scatter=.6, **maps(f"people_{name}_skin"), roughness=1, **pores("skin", .045), detail_normal_scale=.4)
    write(path, f"people_{name}_clothes", kind="cloth", **maps(f"people_{name}_clothes"), roughness=1, double_sided=True, sheen_color=[44, 44, 44], sheen_roughness=.6,
          detail_normal_image="images/people_threads_normal", detail_image="images/people_threads", detail_uv_scale=[round(s["clothes"] / .020, 1)] * 2, detail_normal_scale=.45)


HAIR = dict(roughness=1, normal_image="images/people_hair_normal", metallic_roughness_image="images/people_hair_packed", occlusion_image="images/people_hair_packed")


def shared(path, brows):
    write(path, "people_eyes", kind="eye", base_color_image="images/people_eyes", roughness=.12, iris_center=[.5, .5], iris_radius=.186, iris_depth=.3, iris_rim=.5)
    write(path, "people_teeth", base_color_image="images/people_teeth", metallic_roughness_image="images/people_teeth_packed", occlusion_image="images/people_teeth_packed", roughness=1)
    write(path, "people_lashes", kind="hair", base_color_image="images/people_lashes", roughness=.6, alpha_mode="hashed", double_sided=True)
    for b in brows: write(path, f"people_brows_{b}", kind="hair", base_color_image=f"images/people_brows_{b}", roughness=.6, alpha_mode="hashed", double_sided=True)
    write(path, "people_hair", kind="hair", base_color=[27, 22, 19], base_color_image="images/people_hair", **HAIR, scatter_color=[96, 66, 46], translucency=0, alpha_mode="hashed", double_sided=True)
    write(path, "people_hair_grey", kind="hair", base_color_image="images/people_hair", **HAIR, translucency=.08, alpha_mode="hashed", double_sided=True)
    write(path, "people_arms_wood", **maps("people_arms_wood"), roughness=1, metallic=0)
