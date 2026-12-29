"""Fetch the CC0 environment maps and textures from Poly Haven, checking each file before use."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from urllib.request import Request, urlopen
import json
import hashlib
import io
from PIL import Image

root = Path(__file__).resolve().parents[1]
specs = {
    "brown_mud": ["Diffuse", "nor_gl"], "grass_ground": ["Diffuse"],
    "dark_planks": ["Diffuse"], "clay_plaster": ["Diffuse"], "reed_roof_03": ["Diffuse"],
    "worn_corrugated_iron": ["Diffuse", "nor_gl"], "bark_willow": ["Diffuse"],
    "overcast_soil_puresky": ["hdri"]
}


def get(url):
    with urlopen(Request(url, headers={"User-Agent": "Mazedorado/1971 sample game importer"}), timeout=45) as f:
        return f.read()


def fetch(slug):
    records = {}
    api = "https://api.polyhaven.com/"
    info = json.loads(get(api + "info/" + slug))
    maps = json.loads(get(api + "files/" + slug))
    for channel in specs[slug]:
        ext = "hdr" if channel == "hdri" else "jpg"
        entry = maps[channel]["1k"][ext]
        file = slug + ("_normal" if channel == "nor_gl" else "") + "." + ext
        path = root / "images" / file
        data = path.read_bytes() if path.exists() else get(entry["url"])
        if len(data) != entry["size"] or hashlib.md5(data).hexdigest() != entry["md5"]:
            raise ValueError(f"{file} does not match Poly Haven metadata")
        if ext == "hdr":
            if not data.startswith(b"#?"): raise ValueError("Invalid HDR")
        else:
            Image.open(io.BytesIO(data)).verify()
        if not path.exists():
            path.write_bytes(data)
        records[file] = {**entry, "authors": info["authors"], "asset": info["name"]}
        print(file, info["authors"], flush=True)
    return records


if __name__ == "__main__":
    with ThreadPoolExecutor(4) as executor:
        files = {k: v for group in executor.map(fetch, specs) for k, v in group.items()}
    (root / "source" / "sources.json").write_text(json.dumps(files, indent=2) + "\n")
