"""Lets the computer drive the stage and writes what it pressed as an input file for maze_player.

    python3 record.py <maze_player> run ../tests/run.json 7200
    python3 record.py <maze_player> lost ../tests/lost.json 12000

The game itself is not changed: a copy of it gets the driver, and the file is then played with the real one.
`lost` drives badly on purpose: backwards, into trees and houses, into the stream, and off the land. `random1`,
`random2` and so on press anything for a while. Nobody may get stuck: the log must say "finish" each time.
"""
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PLANS = {
    "run": (1.0, []),
    "quick": (1.22, []),
    # from step, to step, keys. In between the driver tries to find the way again.
    "lost": (0.8, [
        (0, 200, "down"), (200, 330, "up left"), (330, 460, "down right"), (460, 900, "up right"),               # backwards, in circles, into the tea
        (900, 910, "reset"), (1500, 1800, "up left hand"), (1800, 2200, "down left"), (2200, 2500, "up"),       # into fences and trees
        (3100, 3700, "up right"), (3700, 3710, "reset"),                                                       # leaves the road at speed
        (4300, 5200, "up left"), (5900, 6500, "up"), (6500, 6900, "down"), (7300, 8200, "up right"), (8900, 9600, "up left hand"), (9600, 9900, "down right"),
    ]),
}


def main():
    player, name, target, frames = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
    if name.startswith("random"):                         # random7: presses anything for 100 seconds, then drives on
        dice = random.Random(int(name[6:]))
        plan, now = [], 0
        while now < 6000:
            until = now + dice.randint(20, 420)
            keys = [k for k, p in (("up", 0.7), ("down", 0.3), ("left", 0.35), ("right", 0.35), ("hand", 0.15)) if dice.random() < p]
            plan.append((now, until, " ".join(keys)))
            now = until + dice.choice((0, 0, 200, 500))
        courage = 0.9
    else:
        courage, plan = PLANS[name]
    keys = [(40, "return", 1), (44, "return", 0)]
    with tempfile.TemporaryDirectory() as folder:
        game = os.path.join(folder, "game")
        shutil.copytree(os.path.dirname(HERE), game, ignore=shutil.ignore_patterns("source", "tests"))
        text = open(os.path.join(game, "scripts/controls.lua")).read()
        extra = open(os.path.join(HERE, "record.lua")).read()
        lua = "{" + ",".join('{%d,%d,"%s"}' % p for p in plan) + "}"
        extra = extra.replace("plan = PLAN", "plan = " + lua).replace("COURAGE", str(courage))
        open(os.path.join(game, "scripts/controls.lua"), "w").write(text.replace("return Controls\n", extra + "return Controls\n"))
        start = os.path.join(folder, "start.json")
        json.dump([{"frame": f, "binding": "key:" + k, "value": v} for f, k, v in keys], open(start, "w"))
        env = {**os.environ, "SDL_VIDEODRIVER": "dummy", "SDL_AUDIODRIVER": "dummy", "XDG_DATA_HOME": os.path.join(folder, "data")}
        out = subprocess.run([player, game, "--hidden", "--fixed", "--strict", "--no-hot-reload", "--draw-every", "0", "--frames", frames, "--input", start],
                             env=env, capture_output=True, text=True)
    log = out.stdout + out.stderr
    for line in log.splitlines():
        found = re.search(r"KEY (\d+) (\w+) (\d)", line)
        if found:
            keys.append((int(found[1]), found[2], int(found[3])))
        elif "graphics" not in line:
            print(line)
    keys.sort(key=lambda k: k[0])
    with open(target, "w") as f:
        f.write("[\n" + ",\n".join('  {"frame": %d, "binding": "key:%s", "value": %d}' % k for k in keys) + "\n]\n")
    print(len(keys), "changes of keys")


main()
