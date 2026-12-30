"""Checks licences, references, sizes and voices without a network. Needs ffprobe. Frame times: benchmark.py."""
from pathlib import Path
import json
import re
import subprocess

root = Path(__file__).resolve().parents[1]
repo = root.parents[1]


def words(value):
    """Every text in a JSON file."""
    if isinstance(value, dict):
        for v in value.values():
            yield from words(v)
    elif isinstance(value, list):
        for v in value:
            yield from words(v)
    elif isinstance(value, str):
        yield value


def verify():
    sources = json.loads((root / "source/sources.json").read_text())
    for name, info in sources.items():
        if info["license"] != "CC0" or not info["authors"] or not all(o["url"].startswith("https://") and len(o["md5"]) == 32 for o in info["originals"]):
            raise ValueError(f"{name}: licence, authors or originals are missing")
        for file in info["files"]:
            if not (root / "images" / file).is_file():
                raise ValueError(f"{name}: {file} is missing")
    assets = json.loads((root / "assets.json").read_text())["assets"]
    ids = {}
    for entry in assets:
        path = root / entry["path"]
        if not path.is_file() or entry["id"] in ids:
            raise ValueError(f"Missing or duplicate entry {entry}")
        ids[entry["id"]] = path
        if entry["type"]=="sound":
            subprocess.run(["ffmpeg","-v","error","-xerror","-i",path,"-f","null","-"],check=True)
    # What the scene, the materials and the scripts name must exist; what nobody names is left over.
    used = {"scenes/shalukdia"}
    for path in [p for i, p in ids.items() if i.startswith(("scenes/", "materials/"))]:
        used |= {w for w in words(json.loads(path.read_text())) if w.split("/")[0] in ("images", "materials", "models", "scripts", "sounds", "fonts")}
    lua = "\n".join(p.read_text() for i, p in ids.items() if i.startswith("scripts/"))
    missing = sorted(used - set(ids))
    left = [i for i in ids if i not in used and i.split("/")[0] in ("images", "materials", "models") and i.split("/")[1] not in lua
            and not re.search(r"ui_(key|mouse|pad)", i)]             # drawn by the name of a key
    for voice in ["rafiq","amina"]:
        for line in range(1,7):
            clip = f"sounds/{voice}{line}"
            if clip not in ids: raise ValueError(clip)
            duration = float(subprocess.check_output(["ffprobe","-v","error","-show_entries","format=duration",
                "-of","csv=p=0",root/(clip+".ogg")]))
            if abs(duration-8)>.025: raise ValueError(f"Unexpected duration for {clip}")
    files = [p for p in root.rglob("*") if p.is_file() and "__pycache__" not in p.parts]
    size, largest = sum(p.stat().st_size for p in files), max(files, key=lambda p: p.stat().st_size)
    if size > 110e6 or largest.stat().st_size > 40e6:
        raise ValueError(f"Too large: {size / 1e6:.0f} MB, {largest.name} {largest.stat().st_size / 1e6:.0f} MB")
    print(f"Verified {len(assets)} assets from {len(sources)} sources and our own generators, {size / 1e6:.0f} MB")
    print("Not named anywhere:", ", ".join(left) or "nothing")
    if missing:
        raise SystemExit(f"Named, but not in assets.json: {', '.join(missing)}")


if __name__ == "__main__":
    verify()
