"""Fetches the free (CC0) data that the people are made from into build/people-source. Only needed to build them again.

- MakeHuman: base mesh, shape targets, skeleton and weights (makehuman/data, CC0, see LICENSE.ASSETS.md there). None of its
  program code is used here.
- MakeHuman's asset pack "makehuman_system_assets_cc0": photographs of skin, eyes, lashes, brows, some clothes.
- Mesh2Motion: motions of the human figure (static/assets/human/animations, CC0, see LICENSE-CC0.MD there).
"""
import hashlib
import subprocess
import urllib.request
import zipfile
from people_human import SOURCE

REPOSITORIES = {
    "mh": ("https://github.com/makehumancommunity/makehuman", "a8bc2d54ff0ac92e78ff71431b1023eda42bf482"),
    "m2m": ("https://github.com/scottpetrovic/mesh2motion-app", "342da14956893dab0d2a4687588c2ce09f423e01")}
PACK = ("https://files.makehumancommunity.org/asset_packs/makehuman_system_assets/makehuman_system_assets_cc0.zip",
        "b542127a8e25547c7c29c19f2d1d2adb9a664c80396ecd694095dbc8028a0107")


def main():
    SOURCE.mkdir(parents=True, exist_ok=True)
    for name, (url, commit) in REPOSITORIES.items():
        place = SOURCE / name
        if place.exists(): continue
        for step in (["init", "-q", str(place)], ["-C", str(place), "fetch", "-q", "--depth", "1", url, commit], ["-C", str(place), "checkout", "-q", "FETCH_HEAD"]):
            subprocess.run(["git", *step], check=True)
        print(name, commit)
    place = SOURCE / "pack"
    if not place.exists():
        url, wanted = PACK
        file = SOURCE / "pack.zip"
        urllib.request.urlretrieve(url, file)
        if hashlib.sha256(file.read_bytes()).hexdigest() != wanted: raise SystemExit(f"{file} is not the expected file")
        with zipfile.ZipFile(file) as z:
            for n in z.namelist():
                if n.startswith("/") or ".." in n.split("/"): raise SystemExit(f"strange name in the pack: {n}")
            z.extractall(place)
        file.unlink()
        print("pack", wanted)


if __name__ == "__main__":
    main()
