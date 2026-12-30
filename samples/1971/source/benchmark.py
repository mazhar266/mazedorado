#!/usr/bin/env python3
"""Measures the game on this computer and writes one report. It needs Python 3 and a release build, nothing else.

    python3 samples/1971/source/benchmark.py            Low, Medium and High at 1920 x 1080
    python3 samples/1971/source/benchmark.py --all      also Ultra and Cinematic

Close other programs and plug in a laptop first. No window opens; the graphics card draws every picture all the same.
"""
import argparse
import json
import os
import platform
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REPO = ROOT.parents[1]
NAMES = ["Low", "Medium", "High", "Ultra", "Cinematic"]
FIRST = {1: 6.59, 2: 12.76, 3: 20.09, 4: 26.13, 5: 38.61}     # mean ms of the first version, see BENCHMARK.md


def keys(*steps):
    return [dict(frame=f, binding="key:" + k, value=v) for f, k, v in steps]


# The opening: path to the school and the first talk. The road: from the school to the market in the rain, many trees.
PLACES = [
    ("Opening", {}, json.loads((ROOT / "smoke.json").read_text())),
    ("Market road", {"chapter": 4, "unlocked": 4},
     keys((8, "return", 1), (10, "return", 0), (40, "w", 1), (40, "f", 1), (45, "left_shift", 1), (890, "left_shift", 0), (890, "w", 0), (890, "f", 0))),
]


def run(player, preset, progress, inputs, size, frames):
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        saves = folder / "mazedorado/liberation-1971/saves"
        saves.mkdir(parents=True)
        (saves / "options.json").write_text(json.dumps({"quality": preset}))
        if progress:
            (saves / "ferry.json").write_text(json.dumps(progress))
        (folder / "input.json").write_text(json.dumps(inputs))
        env = dict(os.environ, MAZE_PREF_DIR=str(folder), SDL_AUDIODRIVER="dummy")
        subprocess.run([str(player), str(ROOT), "--hidden", "--no-hot-reload", "--window", size, "--frames", str(frames),
                        "--input", str(folder / "input.json"), "--benchmark", str(folder / "report.json")],
                       env=env, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return json.loads((folder / "report.json").read_text())


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    windows = ".exe" if os.name == "nt" else ""
    parser.add_argument("--player", type=Path, default=REPO / f"build/release/bin/maze_player{windows}")
    parser.add_argument("--out", type=Path, default=REPO / "build/1971-benchmark")
    parser.add_argument("--window", default="1920x1080")
    parser.add_argument("--frames", type=int, default=900)
    parser.add_argument("--all", action="store_true", help="also Ultra and Cinematic")
    args = parser.parse_args()
    if not args.player.is_file():
        raise SystemExit(f"{args.player} is missing. Build the release first, or name the player with --player.")
    args.out.mkdir(parents=True, exist_ok=True)
    lines, data = [], {}
    for place, progress, inputs in PLACES:
        for preset in range(1, 6 if args.all else 4):
            report = run(args.player.resolve(), preset, progress, inputs, args.window, args.frames)
            data[f"{place}, {NAMES[preset - 1]}"] = report
            t = report["frame_ms"]
            passes = {k.removeprefix("frame/3D/"): v["average"] for k, v in report.get("gpu_ms", {}).items() if k.startswith("frame/3D/")}
            slow = ", ".join(f"{k} {v:.1f}" for k, v in sorted(passes.items(), key=lambda q: -q[1])[:5])
            before = FIRST[preset] if place == "Opening" and args.window == "1920x1080" else None
            lines.append(f"| {place} | {NAMES[preset - 1]} | {1000 / t['average']:.0f} | {t['average']:.1f} | {t['median']:.1f} | {t['p95']:.1f} | {t['p99']:.1f} | "
                         f"{before or ''} | {slow} |")
            print(place, NAMES[preset - 1], f"{1000 / t['average']:.0f} pictures per second, {t['average']:.1f} ms", flush=True)
    any_ = next(iter(data.values()))
    head = [f"# 1971 on {any_.get('adapter', 'an unknown graphics card')}", "",
            f"{platform.system()} {platform.machine()}, {any_.get('backend', '')}, {args.window}, {args.frames} pictures for each line, the first 60 not counted.", ""]
    if any_.get("software"):
        head += ["**The processor drew these pictures, not a graphics card. The numbers say nothing about the game on a graphics card.**", ""]
    head += ["The first version was measured on an integrated AMD Radeon of a Ryzen 7 7730U; compare only on that computer.", "",
             "| Place | Preset | Pictures per second | Mean ms | Median | p95 | p99 | First version, mean ms | Slowest passes on the graphics card, ms |",
             "|---|---|---:|---:|---:|---:|---:|---:|---|"]
    (args.out / "report.md").write_text("\n".join(head + lines) + "\n", encoding="utf-8")
    (args.out / "report.json").write_text(json.dumps(data, indent=1), encoding="utf-8")
    print("Written:", args.out / "report.md")


if __name__ == "__main__":
    main()
