"""Stage the native Linux release with Mazedorado's license bundle and run a launch check."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

repo = Path(__file__).resolve().parents[3]
build = repo / "build"
target = build / "1971-linux"


def package():
    if not sys.platform.startswith("linux"):
        raise SystemExit("Use the native packaging instructions for your platform.")
    # cmake --install stages all four executables, even for a player-only archive.
    subprocess.run(["cmake","--build",build/"release","--target","maze_player",
                    "maze_editor","maze_gpu_demo","maze_model_info","-j3"],check=True)
    with tempfile.TemporaryDirectory(dir=build) as temp:
        staging = Path(temp)
        subprocess.run(["cmake","--install",build/"release","--prefix",staging],
                       check=True,stdout=subprocess.DEVNULL)
        folder = staging / target.name
        folder.mkdir()
        for name in ("maze_player","licenses","LICENSE"):
            shutil.move(staging/name,folder/name)
        shutil.move(staging/"samples/1971",folder/"game")
        shutil.copy2(staging/"samples/kadamati/source/kit.py",folder/"game/source/kit.py")
        shutil.copy2(repo/"samples/1971/smoke.json",folder/"game/smoke.json")
        for path in (folder/"game").glob("*.md"):
            content = path.read_text().replace("(../../LICENSE)", "(../LICENSE)")
            content = content.replace("(../kadamati/source/kit.py)", "(source/kit.py)")
            path.write_text(content)
        (folder/"PLAY.txt").write_text(
            "Launch maze_player from this folder. Press L for English, then Enter to begin.\n"
            "Move with WASD. Hold F to focus. Press E to interact and Tab for the map.\n"
            "See game/README.md for the other controls. Build instructions refer to the source repository.\n")
        env = dict(os.environ, MAZE_PREF_DIR=str(staging/"preferences"),
                   SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        subprocess.run([folder/"maze_player","--hidden","--fixed","--strict","--no-hot-reload",
                        "--frames","900","--draw-every","0","--input",folder/"game/smoke.json",
                        "--screenshot",build/"1971-launch.png"],cwd=staging,env=env,check=True)
        shutil.make_archive(str(target),"zip",root_dir=staging,base_dir=target.name)
        shutil.copytree(folder,target,dirs_exist_ok=True)
    print(target.with_suffix(".zip"))


if __name__=="__main__":
    package()
