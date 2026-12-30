"""Checks how everybody stands and moves in a whole recorded run, without pictures.

    python3 samples/1971/source/people_postures.py build/release/bin/maze_player ferry     # or: retry, letter

Plays the run on a copy of the game, notes the joints of every visible person three times per second, and lists what a
body does not do: a knee up while it stands, a bent neck or back, feet below the ground or above the hips, arms that
stay up after a gesture. The exit code is 1 if there is anything. Who sits has feet and hips at one height, and who is
frightened bends far: neither is listed.
"""
import collections
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

GAME = Path(__file__).resolve().parents[1]
RUNS = GAME.parents[1] / "tests/smoke/replays.json"

# Goes into the copy of scripts/stage.lua. Heights are above the place of the person.
NOTES = '''
local update_of_the_game = Stage.on_update
local count,held,last = 0,{},{}
function Stage:on_update(dt)
    update_of_the_game(self,dt)
    count = count+1
    if count%20~=0 or not self.everybody or self.menu then return end
    for i,a in ipairs(self.everybody) do
        local b = a.body
        local hx,hy,hz = b:node_position("hips")
        if hx and b:get("MeshRenderer","visible") then
            local nx,ny,nz = b:node_position("neck")
            local ex,ey,ez = b:node_position("head")
            local x,y,z = b:position()
            local high = {}
            for k,name in ipairs({"foot_l","foot_r","shin_l","shin_r"}) do high[k] = select(2,b:node_position(name))-y end
            local before = last[i] or {x,z}
            last[i] = {x,z}
            held[i] = b:get("Animator","overlay")~="" and (held[i] or 0)+20 or 0
            maze.log.info(string.format("POSTURE %d %s %s %s %.1f %.2f %.2f %.2f %.2f %.2f %.0f %.0f %d %.0f %.0f",
                count,b:name(),tostring(a.clip),tostring(a.shown),math.sqrt((x-before[1])^2+(z-before[2])^2)*3,hy-y,
                high[1],high[2],high[3],high[4],math.deg(math.atan(math.sqrt((ex-nx)^2+(ez-nz)^2),ey-ny)),
                math.deg(math.atan(math.sqrt((nx-hx)^2+(nz-hz)^2),ny-hy)),held[i],x,z))
        end
    end
end
return Stage
'''
Posture = collections.namedtuple("Posture", "frame name clip shown speed hips foot_l foot_r knee_l knee_r neck back held x z")
LOW = ("prone", "crawl", "swim", "down")  # lies or swims


def play(player, run, folder):
    game = Path(folder) / "game"
    shutil.copytree(GAME, game, ignore=shutil.ignore_patterns("source"))
    stage = game / "scripts/stage.lua"
    text = stage.read_text()
    stage.write_text(text[:text.rindex("return Stage")] + NOTES)
    frames = next(r["frames"] for r in json.loads(RUNS.read_text()) if r["game"] == "1971" and r["name"] == run)
    done = subprocess.run([player, game, "--hidden", "--fixed", "--strict", "--draw-every", "0", "--frames", str(frames), "--input", game / f"tests/{run}.json"],
                          capture_output=True, text=True, env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", XDG_DATA_HOME=str(Path(folder) / "saved")))
    lines = (done.stdout + done.stderr).splitlines()
    out = []
    for words in (line.split("POSTURE ")[1].split() for line in lines if "POSTURE " in line):
        out.append(Posture(int(words[0]), *words[1:4], *map(float, words[4:])))
    if done.returncode: sys.exit("\n".join(line for line in lines[-12:] if "POSTURE" not in line) + f"\nThe game ended with {done.returncode}")
    return out


def odd(postures):
    found, since = collections.defaultdict(list), {}
    for p in postures:
        state, times = since.get(p.name, (None, 0))
        since[p.name] = times = (p.clip, p.shown), times + 1 if state == (p.clip, p.shown) else 0
        if times[1] < 2: continue  # is just changing
        stands = p.clip in ("idle", "talk") and p.shown in ("nil", "talk", "read") and p.speed < .1
        if stands and max(p.knee_l, p.knee_r) > .68: found["knee up while standing"].append(p)
        if stands and p.hips < .72: found["low hips while standing"].append(p)
        if min(p.foot_l, p.foot_r) < -.12: found["foot below the ground"].append(p)
        if p.clip not in LOW and p.hips > .45 and max(p.foot_l, p.foot_r) > p.hips: found["foot above the hips"].append(p)
        if p.clip not in LOW and p.neck > (80 if p.clip == "crouch" else 52): found["neck bent"].append(p)
        if p.clip not in LOW + ("boat", "crouch") and p.back > 50: found["back bent"].append(p)
        if p.held > 200: found["arms stay up"].append(p)
    return found


if __name__ == "__main__":
    if len(sys.argv) != 3: sys.exit(__doc__)
    with tempfile.TemporaryDirectory() as folder: postures = play(Path(sys.argv[1]).resolve(), sys.argv[2], folder)
    found = odd(postures)
    print(len(postures), "postures of", len({p.name for p in postures}), "persons")
    for what, some in found.items():
        print(f"{what}: {len(some)}")
        for (name, clip), n in collections.Counter((p.name, p.clip) for p in some).most_common(8):
            first = next(p for p in some if (p.name, p.clip) == (name, clip))
            print(f"    {name} ({clip}) {n} times, first in frame {first.frame} at {first.x:.0f}, {first.z:.0f}")
    sys.exit(bool(found) or not postures)
