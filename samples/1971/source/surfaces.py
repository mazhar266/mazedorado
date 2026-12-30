"""All materials of the village. UVs of buildings and props are metres; `size` is how many metres a picture covers."""
import json

from geometry import ROOT
from layout import BOUNDS

folder = ROOT / "materials"
WIDE, DEEP = BOUNDS[1] - BOUNDS[0], BOUNDS[3] - BOUNDS[2]


def material(name, picture=None, size=None, color=(255, 255, 255), roughness=1., metallic=0., packed=True, normal=1., **more):
    """`picture` brings its normal map and its packed picture with it, when these files exist."""
    data = {"version": 1, "base_color": list(color), "roughness": roughness, "metallic": metallic}
    if picture:
        data["base_color_image"] = "images/" + picture
        if any((ROOT / "images").glob(picture + "_normal.*")):
            data["normal_image"], data["normal_scale"] = f"images/{picture}_normal", normal
        if packed and any((ROOT / "images").glob(picture + "_packed.*")):
            data["metallic_roughness_image"] = data["occlusion_image"] = f"images/{picture}_packed"
    if size:
        data["uv_scale"] = [round(1 / v, 5) for v in (size if isinstance(size, (tuple, list)) else (size, size))]
    data.update(more)
    (folder / (name + ".json")).write_text(json.dumps(data, indent=2) + "\n")


def layer(picture, size, color=(255, 255, 255), roughness=1., normal=1.):
    return {"image": "images/" + picture, "normal_image": f"images/{picture}_normal", "packed_image": f"images/{picture}_packed",
            "uv_scale": [WIDE / size, DEEP / size], "color": list(color), "roughness": roughness, "normal_scale": normal}


def leaves(name, picture, translucency, wind, height=1., strength=1., cutoff=.4, scatter=(196, 226, 96), roughness=.62, **more):
    material(name, picture, None, roughness=roughness, kind="foliage", alpha_mode="mask", alpha_cutoff=cutoff, double_sided=True, translucency=translucency,
             scatter_color=list(scatter), porosity=0, wind=wind, wind_data="alpha", wind_height=height, wind_strength=strength, **more)


def build():
    material("land", None, None, (255, 255, 255), .95, kind="ground", mask_image="images/land_mask", puddles=1, height_scale=.03, porosity=.4, layer_sharpness=.75, layer_variation=.6, layers=[
        layer("ground051", 2.8, (255, 240, 216), 1., .8), layer("clay_floor_001", 2.4, (246, 230, 206), 1., 1.),
        layer("grass004", 1.3, (138, 150, 104), 1., 1.2), layer("brown_mud_leaves_01", 2.2, (255, 250, 226), 1., 1.)])
    for name in ("track_cart", "track_feet"):                        # decals
        material(name, name, normal=.8, alpha_mode="blend")
    material("far_bank", "grass004", 5, (176, 178, 146))
    # Walls and roofs
    material("plaster", "worn_mossy_plasterwall", 2.6, (246, 232, 200))
    material("limewash", "limewash", 2.6, (250, 250, 246), normal_image="images/worn_mossy_plasterwall_normal", normal_scale=.7)
    material("old_lime", "limewash_old", 2.4, (244, 246, 238), normal_image="images/worn_mossy_plasterwall_normal", normal_scale=.9)
    material("cement", "clay_plaster", 2.3, (196, 192, 184), normal=.45, wind="none")
    material("station_wall", "rough_plaster_broken", 2.7, (236, 214, 178))
    material("mud_wall", "clay_plaster", 2.2, (226, 208, 184), normal=1.3)
    material("plinth", "clay_plaster", 1.7, (188, 180, 170), normal=1.4)
    material("floor", "clay_floor_001", 2.4, (238, 222, 198), wind="none")
    material("bera", "bamboo_wall_02", 1.9, (232, 220, 194))
    material("mat", "bamboo_wall_03", 1.1, (232, 214, 172))
    material("sticks", "bamboo_wall", 1.5, (206, 194, 170))
    material("thatch", "thatch_roof_angled", 1.7, (226, 206, 172), normal=1.3)
    material("straw", "thatch_roof_angled", 1.3, (255, 226, 160), alpha_mode="opaque")
    material("tin", "worn_corrugated_iron", 1.24, (232, 232, 226), metallic=1., normal=.55, double_sided=True)
    material("rust_tin", "rusty_corrugated_iron", 4.65, (226, 200, 184), metallic=1., double_sided=True)
    material("wood", "weathered_planks", 1.5, (232, 220, 206))
    material("deck", "weathered_planks", 1.4, (206, 198, 186), normal=1.2)
    material("painted", "distressed_painted_planks", 1.3, (164, 196, 184))
    material("door", "distressed_painted_planks", 1.2, (190, 214, 200))
    material("pole", "bamboo_dry", (.32, 2.6), (255, 255, 255), .7, normal_image="images/bamboo_culm_normal")
    # Steel of the railway
    material("steel", "rusty_metal_04", 1.6, (196, 180, 168), metallic=1.)
    material("rail", "rust_coarse_01", .9, (176, 150, 134))
    material("rail_top", None, None, (150, 146, 142), .28, 1.)
    material("ballast", "rocky_gravel", 1.5, (255, 250, 242), porosity=.25)
    # Bark, sacks, cloth and small things
    material("bark_brown_02", "bark_brown_02")
    material("bark_willow", "bark_willow")
    material("palm_bark", "palm_bark")
    material("bamboo", "bamboo_culm", None, roughness=.62)
    material("net", "net", .5, roughness=.9, alpha_mode="mask", alpha_cutoff=.4, double_sided=True)
    material("grain", "grain", .5, roughness=.9)
    material("sack", "hessian_230", .34, (212, 200, 176), normal=1.6, porosity=.2)
    material("clay", "clay_plaster", .7, (206, 128, 88), .9, normal=.5)
    material("dark_clay", "clay_plaster", .7, (96, 82, 74), .85, normal=.5)
    material("cloth_line", "weave", .5, roughness=.9, kind="cloth", double_sided=True, translucency=.45, sheen_color=[70, 70, 70], wind="cloth", wind_data="alpha", wind_strength=1.)
    material("weave_dry", "weave", .5, roughness=.95, kind="cloth")
    material("linen", "weave", .4, roughness=.95, kind="cloth", sheen_color=[70, 70, 70])
    material("enamel", None, None, (230, 230, 222), .25, clear_coat=.6)
    material("brass", None, None, (186, 142, 70), .36, 1.)
    material("iron", None, None, (74, 66, 60), .62, .8)
    material("ink", None, None, (30, 32, 30), .8)
    material("still", None, None, (36, 34, 26), .06)
    material("lamp", None, None, (255, 187, 80), emissive=[255, 150, 52], emissive_strength=9)
    material("glass", None, None, (220, 214, 196, 60), .08, alpha_mode="blend")
    for name, metal in (("lantern", 1), ("basket_wide", 0), ("basket_lid", 0), ("stool", 0), ("bowl", 0), ("brass_pot", 1)):
        material("scan_" + name, "scan_" + name, metallic=metal)
    material("paint")
    material("paper", "page", roughness=.9)
    material("board", "board", roughness=.93)
    material("ledger", "ledger", roughness=.86)
    for name in ("school", "clinic", "market", "station"):
        material(name, "sign_" + name, roughness=.72)
    for name in ("notice_clinic", "notice_station", "drawings"):
        material(name, name, roughness=.92)
    # Plants
    leaves("twig_mango", "twig_mango", .5, "tree", 8.5, roughness=.5)
    leaves("twig_jack", "twig_jack", .45, "tree", 9, roughness=.42)
    leaves("twig_fine", "twig_fine", .65, "tree", 11)
    leaves("twig_bush", "twig_bush", .75, "tree", 3)
    leaves("twig_jute", "twig_jute", .75, "grass", strength=.7)
    leaves("twig_bamboo", "twig_bamboo", .65, "tree", 9, 1.3)
    leaves("fronds", "fronds", .5, "tree", 10, roughness=.5)
    leaves("trees_far", "trees_far", .4, "tree", 9, .6, cutoff=.45)
    for name in ("fern", "weed", "nettle", "arum"):
        leaves("scan_" + name, "scan_" + name, .7, "grass", strength=.6, roughness=1., normal_up=.3)
    leaves("tufts", "tufts", .6, "grass", normal_up=.75, scatter=(190, 222, 104))
    leaves("grass_blades", None, .6, "grass", normal_up=.6, scatter=(190, 222, 104), roughness=.5)
    leaves("pads", "pads", .4, "grass", strength=.4, roughness=.4)
    leaves("blades", "blades", .75, "grass", roughness=.6, normal_up=.7)
    leaves("banana", "banana", .75, "tree", 4.4, roughness=.42)
    for path in folder.glob("*.json"):                              # blades and banana leaves have no holes
        if path.stem in ("blades", "banana", "grass_blades"):
            data = json.loads(path.read_text())
            data["alpha_mode"] = "opaque"
            del data["alpha_cutoff"]
            path.write_text(json.dumps(data, indent=2) + "\n")


if __name__ == "__main__":
    build()
