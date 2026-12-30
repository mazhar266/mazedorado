#!/usr/bin/env python3
"""Measures the game on this computer and writes one report. It needs Python 3.9 or newer and the release player:
in the repository that of `cmake --preset release`, in an unpacked package the one beside the game.

    python3 samples/1971/source/benchmark.py            Low, Medium and High at 1920 x 1080
    python3 samples/1971/source/benchmark.py --all      also Ultra and Cinematic

Close other programs and plug in a laptop first. No window opens; the graphics card draws every picture all the same.
Pictures are compressed as in a normal game. A short run before each quality prepares them and is not counted.
The report is written again after every line, so a run that was stopped keeps what it has measured.
"""
import argparse
import json
import os
import platform
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROGRAM = "maze_player" + (".exe" if os.name == "nt" else "")
NAMES = ["Low", "Medium", "High", "Ultra", "Cinematic"]
FIRST = {1: 6.59, 2: 12.76, 3: 20.09, 4: 26.13, 5: 38.61}     # mean ms of the first version, see BENCHMARK.md


def keys(*steps):
    return [dict(frame=f, binding="key:" + k, value=v) for f, k, v in steps]


# The opening: path to the school and the first talk. The road: from the school to the market in the rain, many trees.
PLACES = [
    ("Opening", {}, json.loads((ROOT / "source/benchmark_opening.json").read_text())),
    ("Market road", {"chapter": 4, "unlocked": 4},
     keys((8, "return", 1), (10, "return", 0), (40, "w", 1), (40, "f", 1), (45, "left_shift", 1), (890, "left_shift", 0), (890, "w", 0), (890, "f", 0))),
]


def find_player():
    # The repository, the package with all samples, the package with this game alone
    places = [ROOT.parents[1] / "build/release/bin" / PROGRAM, ROOT.parents[1] / PROGRAM, ROOT.parent / PROGRAM]
    return next((p for p in places if p.is_file()), places[0])


def run(player, preset, progress, inputs, size, frames, pictures):
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        saves = folder / "mazedorado/liberation-1971/saves"
        saves.mkdir(parents=True)
        (saves / "options.json").write_text(json.dumps({"quality": preset}))
        if progress:
            (saves / "ferry.json").write_text(json.dumps(progress))
        (folder / "input.json").write_text(json.dumps(inputs))
        env = dict(os.environ, MAZE_PREF_DIR=str(folder), MAZE_TEXTURE_CACHE=str(pictures), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        done = subprocess.run([str(player), str(ROOT), "--hidden", "--no-hot-reload", "--window", size, "--frames", str(frames),
                               "--input", str(folder / "input.json"), "--benchmark", str(folder / "report.json")],
                              env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
        if done.returncode != 0 or not (folder / "report.json").is_file():
            raise SystemExit(f"The game stopped, exit code {done.returncode}:\n" + "\n".join(done.stdout.splitlines()[-12:]))
        return json.loads((folder / "report.json").read_text())


def driver(card):
    """Name and version of the driver, if the system tells."""
    try:
        if os.name == "nt":
            text = subprocess.run(["powershell", "-NoProfile", "-Command", "Get-CimInstance Win32_VideoController | ForEach-Object { $_.Name + '=' + $_.DriverVersion }"],
                                  capture_output=True, text=True, timeout=60).stdout
            return next((line.split("=")[1] for line in text.splitlines() if "=" in line and line.split("=")[0] in card), "not known")
        text = subprocess.run(["vulkaninfo", "--summary"], capture_output=True, text=True, timeout=60).stdout
        for block in re.split(r"^GPU\d+:", text, flags=re.M)[1:]:
            found = dict(re.findall(r"(\w+)\s*=\s*(.+)", block))
            if found.get("deviceName", "").strip() == card:
                return f"{found.get('driverName', '')} {found.get('driverInfo', '')}".strip()
    except (OSError, subprocess.SubprocessError):
        pass
    return "not known"


def write(out, data, lines, size, frames, wanted):
    head = [f"# 1971 on {data['card']}", "",
            f"- Graphics card: {data['card']}, through {data['backend']}", f"- Driver: {data['driver']}",
            f"- System: {data['system']}", f"- {size}, {frames} pictures for each line" + (", the first 60 not counted" if frames >= 120 else ""), ""]
    if data["software"]:
        head += ["**The processor drew these pictures, not a graphics card. The numbers say nothing about the game on a graphics card.**", ""]
    if len(lines) < wanted:
        head += [f"**Not finished: {len(lines)} of {wanted} lines.**", ""]
    head += ["The first version was measured on an integrated AMD Radeon of a Ryzen 7 7730U; compare only on that computer.", "",
             "| Place | Quality | Pictures per second | Mean ms | Median | p95 | p99 | First version, mean ms | Slowest passes on the graphics card, ms |",
             "|---|---|---:|---:|---:|---:|---:|---:|---|"]
    (out / "report.md").write_text("\n".join(head + lines) + "\n", encoding="utf-8")
    (out / "report.json").write_text(json.dumps(data, indent=1), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--player", type=Path, default=find_player())
    parser.add_argument("--out", type=Path, help="folder for the report; without it build/1971-benchmark, in a package 1971-benchmark beside the player")
    parser.add_argument("--window", default="1920x1080")
    parser.add_argument("--frames", type=int, default=900)
    parser.add_argument("--all", action="store_true", help="also Ultra and Cinematic")
    parser.add_argument("--software", action="store_true", help="go on without a graphics card, to try this script")
    args = parser.parse_args()
    if not args.player.is_file():
        raise SystemExit(f"{args.player} is missing. Build the release first, or name the player with --player.")
    player = args.player.resolve()
    build = ROOT.parents[1] / "build"
    out = args.out or (build if build.is_dir() else player.parent) / "1971-benchmark"
    out.mkdir(parents=True, exist_ok=True)
    pictures = (out / "pictures").resolve()     # without it a hidden game keeps its pictures uncompressed, four times as large

    print("Looking for the graphics card", flush=True)
    card = run(player, 1, {}, [], "320x180", 3, pictures)
    if card.get("software") and not args.software:
        raise SystemExit(f"No graphics card with a driver for 3D was found; the processor would draw ({card['adapter']}).\n"
                         "Its times say nothing about the game, so nothing was measured. Install the driver of the graphics card first.")
    data = dict(card=card.get("adapter", "an unknown graphics card"), backend=card.get("backend", ""), software=bool(card.get("software")),
                driver=driver(card.get("adapter", "")), system=f"{platform.system()} {platform.machine()}", window=args.window, runs=[])
    print(f"{data['card']}, {data['backend']}, driver {data['driver']}", flush=True)
    presets = range(1, 6 if args.all else 4)
    lines, wanted = [], len(PLACES) * len(presets)
    try:
        for preset in presets:
            print("Preparing", NAMES[preset - 1], flush=True)
            run(player, preset, {}, [], args.window, 30, pictures)
        for place, progress, inputs in PLACES:
            for preset in presets:
                report = run(player, preset, progress, inputs, args.window, args.frames, pictures)
                data["runs"].append(dict(place=place, quality=NAMES[preset - 1], report=report))
                t = report["frame_ms"]
                passes = {p["name"].removeprefix("frame/3D/"): p["average"] for p in report.get("gpu_ms", []) if p["name"].startswith("frame/3D/")}
                slow = ", ".join(f"{k} {v:.1f}" for k, v in sorted(passes.items(), key=lambda q: -q[1])[:5])
                before = FIRST[preset] if place == "Opening" and args.window == "1920x1080" else ""
                lines.append(f"| {place} | {NAMES[preset - 1]} | {1000 / t['average']:.0f} | {t['average']:.1f} | {t['median']:.1f} | {t['p95']:.1f} | {t['p99']:.1f} | "
                             f"{before} | {slow} |")
                write(out, data, lines, args.window, args.frames, wanted)
                print(f"{place}, {NAMES[preset - 1]}: {1000 / t['average']:.0f} pictures per second, {t['average']:.1f} ms", flush=True)
    except KeyboardInterrupt:
        print("Stopped." if not lines else f"Stopped after {len(lines)} of {wanted} lines.")
    if lines:
        print("Written:", out / "report.md")


if __name__ == "__main__":
    main()
