"""Fetches the CC0 scans of Poly Haven and ambientCG and makes the files of the game from them.

The originals stay in a cache outside the sample (--cache, default build/1971-originals). Each download is checked against
the size and MD5 that Poly Haven publishes; ambientCG publishes none, so the first download is recorded in sources.json and
later ones are compared with it. What the game uses is smaller: colours and normal maps as JPG, and one "packed" picture
with occlusion in red, roughness in green, and metal or, for the layers of the ground, height in blue.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from urllib.request import Request, urlopen
import argparse
import hashlib
import io
import json
import zipfile

import numpy as np
from PIL import Image, ImageFile

root = Path(__file__).resolve().parents[1]
record = root / "source" / "sources.json"
ImageFile.MAXBLOCK = 1 << 25                                          # large pictures are written in one go

# Poly Haven: (resolution of the original, side of colour, normal and packed picture, blue channel of the packed one)
surfaces = {
    "clay_floor_001": ("2k", 1024, 1024, 1024, "height"),
    "brown_mud_leaves_01": ("2k", 1024, 1024, 1024, "height"),
    "clay_plaster": ("1k", 1024, 1024, 512, "metal"),
    "worn_mossy_plasterwall": ("2k", 1024, 1024, 512, "metal"),
    "rough_plaster_broken": ("2k", 1024, 1024, 512, "metal"),
    "bamboo_wall_02": ("2k", 1024, 1024, 512, "metal"),
    "bamboo_wall_03": ("1k", 512, 512, 256, "metal"),
    "bamboo_wall": ("1k", 1024, 1024, 512, "metal"),
    "thatch_roof_angled": ("2k", 1024, 1024, 512, "metal"),
    "worn_corrugated_iron": ("1k", 1024, 1024, 512, "metal"),
    "rusty_corrugated_iron": ("1k", 1024, 1024, 512, "metal"),
    "weathered_planks": ("2k", 1024, 1024, 512, "metal"),
    "distressed_painted_planks": ("1k", 1024, 1024, 512, "metal"),
    "wood_peeling_paint_weathered": ("1k", 512, 512, 512, "metal"),
    "rusty_metal_04": ("1k", 1024, 1024, 512, "metal"),
    "rust_coarse_01": ("1k", 512, 512, 256, "metal"),
    "rocky_gravel": ("1k", 1024, 1024, 512, "metal"),
    "palm_bark": ("1k", 512, 512, 256, "metal"),
    "bark_brown_02": ("1k", 1024, 1024, 512, "metal"),
    "bark_willow": ("1k", 1024, 1024, 512, "metal"),
    "hessian_230": ("1k", 512, 512, 256, "metal"),
}
# Scans of dark old surfaces, made lighter and less brown: (light, colourfulness, and how much of the stains stays)
tones = {"worn_mossy_plasterwall": (1.7, .75, .5), "weathered_planks": (2.5, .7), "distressed_painted_planks": (1.3, 1), "worn_corrugated_iron": (1.35, 1),
         "wood_peeling_paint_weathered": (2.2, 1, .8), "clay_plaster": (1.25, .72), "thatch_roof_angled": (1.55, 1), "rough_plaster_broken": (1.2, .85),
         "bark_brown_02": (1.4, 1), "bark_willow": (1.3, .9), "palm_bark": (1.5, .8), "rusty_metal_04": (1.35, .9),
         "Ground051": (1.35, .72), "Grass004": (1.3, .92), "brown_mud_leaves_01": (1.25, .9), "hessian_230": (1.2, 1), "rocky_gravel": (1.15, 1)}
# ambientCG, used as a surface: resolution, side of colour, normal and packed picture
grounds = {"Ground051": ("2K", 2048, 2048, 1024), "Grass004": ("2K", 1024, 1024, 1024)}
skies = {"overcast_soil_puresky": "1k"}
# Models: side of their pictures in the game. source/scans.py makes the meshes.
models = {
    "Lantern_01": 512, "wicker_basket_01": 512, "wicker_basket_02": 512, "wooden_stool_01": 512, "wooden_bowl_01": 256, "brass_pot_02": 256,
    "fern_02": 1024, "weed_plant_02": 1024, "nettle_plant": 1024, "anthurium_botany_01": 1024,
}
# ambientCG: raw material for the drawings of source/leaves.py and source/patterns.py, not used directly
leaves = {"LeafSet022": "2K", "LeafSet013": "2K", "LeafSet018": "1K", "LeafSet023": "1K", "LeafSet024": "1K", "LeafSet009": "1K",
          "LeafSet014": "1K", "Foliage001": "2K", "Foliage006": "2K", "Foliage002": "1K", "Bamboo001A": "1K"}


def get(url):
    with urlopen(Request(url, headers={"User-Agent": "Mazedorado/1971 sample game importer"}), timeout=90) as f:
        return f.read()


def original(cache, name, entry):
    """One file of the cache, downloaded when it is missing or damaged."""
    path = cache / name
    data = path.read_bytes() if path.exists() else b""
    if len(data) != entry["size"] or hashlib.md5(data).hexdigest() != entry["md5"]:
        data = get(entry["url"])
        if len(data) != entry["size"] or hashlib.md5(data).hexdigest() != entry["md5"]:
            raise ValueError(f"{name} does not match the data of its provider")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    return data


def picture(data, side, grey=False):
    im = Image.open(io.BytesIO(data))
    if grey:
        a = np.asarray(im, dtype=float)
        a = a[..., 0] if a.ndim == 3 else a
        im = Image.fromarray(np.uint8(np.clip(a / max(a.max(), 1) * 255 if a.max() > 255 else a, 0, 255)))
    else:
        im = im.convert("RGB")
    return im if im.width == side else im.resize((side, side), Image.LANCZOS)


def save(im, name, quality=90):
    im.save(root / "images" / name, quality=quality, subsampling=0 if "_normal" in name or "_packed" in name else 2, optimize=True)
    return name


def toned(im, slug):
    """Brightens in linear light with a soft shoulder, so that light places keep their structure."""
    if slug not in tones:
        return im
    light, colourful, stains = (*tones[slug], 1)[:3]
    a = (np.asarray(im, float) / 255) ** 2.2 * light
    a = np.quantile(a, .7, axis=(0, 1)) ** (1 - stains) * a ** stains
    a = a / (1 + np.maximum(a - .5, 0) * .7)
    grey = a @ np.array([.3, .59, .11])
    a = grey[..., None] + (a - grey[..., None]) * colourful
    return Image.fromarray(np.uint8(np.clip(a, 0, 1) ** (1 / 2.2) * 255 + .5))


def packed(arm, height, side):
    a = np.asarray(picture(arm, side)).copy()
    if height is not None:                                          # the whole range, whatever the scan has
        h = np.asarray(picture(height, side, True), dtype=float)
        low, high = np.percentile(h, (1, 99))
        a[..., 2] = np.uint8(np.clip((h - low) / max(high - low, 1) * 255, 0, 255))
    return Image.fromarray(a)


def haven(slug):
    api = "https://api.polyhaven.com/"
    return json.loads(get(api + "info/" + slug)), json.loads(get(api + "files/" + slug))


def about(slug, info, originals, files):
    return slug, {"provider": "Poly Haven", "page": "https://polyhaven.com/a/" + slug, "license": "CC0", "asset": info["name"],
                  "authors": info["authors"], "originals": originals, "files": files}


def surface(slug, cache):
    size, color, normal, small, blue = surfaces[slug]
    info, maps = haven(slug)
    wanted = {"Diffuse": "jpg", "nor_gl": "jpg", "arm": "jpg"} | ({"Displacement": "jpg"} if blue == "height" else {})
    entries = {channel: maps[channel][size][kind] for channel, kind in wanted.items()}
    data = {channel: original(cache, Path(e["url"]).name, e) for channel, e in entries.items()}
    files = [save(toned(picture(data["Diffuse"], color), slug), slug + ".jpg"),
             save(picture(data["nor_gl"], normal), slug + "_normal.jpg"),
             save(packed(data["arm"], data.get("Displacement"), small), slug + "_packed.jpg", 92)]
    print(slug, flush=True)
    return about(slug, info, list(entries.values()), files)


def sky(slug, cache):
    info, maps = haven(slug)
    entry = maps["hdri"][skies[slug]]["hdr"]
    (root / "images" / (slug + ".hdr")).write_bytes(original(cache, slug + ".hdr", entry))
    return about(slug, info, [entry], [slug + ".hdr"])


def model(slug, cache):
    info, maps = haven(slug)
    file = maps["gltf"]["1k"]["gltf"]
    entries = {slug + ".gltf": {k: file[k] for k in ("url", "size", "md5")}} | file["include"]
    for channel, sizes in maps.items():                              # the holes of leaves are not in the glTF file with JPG
        if channel.lower().endswith("alpha"):
            entries["alpha.png"] = sizes["1k"]["png"]
    for name, entry in entries.items():
        if ".." in name or name.startswith("/"):
            raise ValueError(f"{slug} names a file outside its folder")
        original(cache / slug, name, entry)
    print(slug, flush=True)
    return about(slug, info, list(entries.values()), [])               # source/scans.py adds the files


def atlas(name, cache, known):
    """The pictures of an atlas are cut and arranged by source/leaves.py; those of `grounds` become a surface here."""
    size = leaves[name] if name in leaves else grounds[name][0]
    url = f"https://ambientcg.com/get?file={name}_{size}-JPG.zip"
    path = cache / (name + ".zip")
    data = path.read_bytes() if path.exists() else get(url)
    entry = {"url": url, "size": len(data), "md5": hashlib.md5(data).hexdigest()}
    if name in known and known[name]["originals"][0]["md5"] != entry["md5"]:
        raise ValueError(f"{name} is not the file of the last time")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        for member in z.namelist():                                 # only pictures, and only by their plain names
            if member.endswith(".jpg") and "/" not in member and "\\" not in member:
                (cache / member).write_bytes(z.read(member))
    files = []
    if name in grounds:
        _, color, normal, small = grounds[name]
        part = lambda channel: (cache / f"{name}_{size}-JPG_{channel}.jpg").read_bytes()
        grey = [np.asarray(picture(part(channel), small, True)) for channel in ("AmbientOcclusion", "Roughness", "Displacement")]
        low, high = np.percentile(grey[2], (1, 99))
        grey[2] = np.uint8(np.clip((grey[2].astype(float) - low) / max(high - low, 1) * 255, 0, 255))
        files = [save(toned(picture(part("Color"), color), name), name.lower() + ".jpg"), save(picture(part("NormalGL"), normal), name.lower() + "_normal.jpg"),
                 save(Image.fromarray(np.dstack(grey)), name.lower() + "_packed.jpg", 92)]
    print(name, flush=True)
    return name, {"provider": "ambientCG", "page": "https://ambientcg.com/a/" + name, "license": "CC0", "asset": name,
                  "authors": {"Lennart Demes": "All"}, "originals": [entry], "files": files}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cache", type=Path, default=root.parents[1] / "build" / "1971-originals")
    parser.add_argument("only", nargs="*", help="names; without any, everything")
    args = parser.parse_args()
    args.cache.mkdir(parents=True, exist_ok=True)
    known = json.loads(record.read_text()) if record.exists() else {}
    known = {k: v for k, v in known.items() if "originals" in v and k in {*surfaces, *skies, *models, *leaves, *grounds}}
    jobs = [(surface, n) for n in surfaces] + [(sky, n) for n in skies] + [(model, n) for n in models] + \
           [((lambda n, c: atlas(n, c, known)), n) for n in [*leaves, *grounds]]
    jobs = [j for j in jobs if not args.only or j[1] in args.only]
    with ThreadPoolExecutor(3) as executor:
        for slug, entry in executor.map(lambda j: j[0](j[1], args.cache), jobs):
            entry["files"] = entry["files"] or known.get(slug, {}).get("files", [])
            known[slug] = entry
    record.write_text(json.dumps(dict(sorted(known.items())), indent=2) + "\n")
    print(len(known), "sources")
