"""Check runtime data offline. Optionally compare 1080p launches and preserve full engine reports."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
repo = root.parents[1]


def verify():
    sources = json.loads((root / "source/sources.json").read_text())
    for name, info in sources.items():
        data = (root / "images" / name).read_bytes()
        if len(data) != info["size"] or hashlib.md5(data).hexdigest() != info["md5"]:
            raise ValueError(f"{name} differs from source metadata")
    assets = json.loads((root / "assets.json").read_text())["assets"]
    ids = set()
    for entry in assets:
        path = root / entry["path"]
        if not path.is_file() or entry["id"] in ids:
            raise ValueError(f"Missing or duplicate entry {entry}")
        ids.add(entry["id"])
        if entry["type"]=="sound":
            subprocess.run(["ffmpeg","-v","error","-xerror","-i",path,"-f","null","-"],check=True)
    for voice in ["rafiq","amina"]:
        for line in range(1,7):
            clip = f"sounds/{voice}{line}"
            if clip not in ids: raise ValueError(clip)
            duration = float(subprocess.check_output(["ffprobe","-v","error","-show_entries","format=duration",
                "-of","csv=p=0",root/(clip+".ogg")]))
            if abs(duration-8)>.025: raise ValueError(f"Unexpected duration for {clip}")
    print(f"Verified {len(assets)} assets including {len(sources)} Poly Haven files")


def measure(player,out):
    out.mkdir(exist_ok=True,parents=True)
    for preset in range(1,6):
        with tempfile.TemporaryDirectory() as pref:
            folder = Path(pref)/"mazedorado/liberation-1971/saves"
            folder.mkdir(parents=True)
            (folder/"options.json").write_text(json.dumps({"quality":preset}))
            report = out / f"quality-{preset}.json"
            env = dict(os.environ, MAZE_PREF_DIR=pref, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
            subprocess.run([player,root,"--hidden","--strict","--no-hot-reload","--window","1920x1080",
                            "--frames","900","--input",root/"smoke.json","--benchmark",report],env=env,check=True)
            data = json.loads(report.read_text())
            print(preset,data["frames_per_second"],data["frame_ms"],flush=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--benchmark",type=Path,help="Directory for raw JSON frame timing files")
    parser.add_argument("--player",type=Path,default=repo/"build/release/bin/maze_player")
    args=parser.parse_args()
    verify()
    if args.benchmark: measure(args.player,args.benchmark)
