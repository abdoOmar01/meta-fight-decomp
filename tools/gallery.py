"""One picture of every room, as a contact sheet.  gallery.py OUT.png [--areas 0,8] [--width N] [--frames N] [--per N] [more options for the game]

--per: so many screens of each room (default 1). Needs build/play/stage.state, see the README.
"""
import argparse
import concurrent.futures
import os
import random
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rooms  # noqa: E402
from explore import START  # noqa: E402
from rom import ROOT, Rom  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--areas", default="")
    ap.add_argument("--width", type=int, default=256)
    ap.add_argument("--frames", type=int, default=220)
    ap.add_argument("--per", type=int, default=1)
    ap.add_argument("--cols", default="6")
    a, extra = ap.parse_known_args()
    exe = os.path.join(ROOT, "build", "cmake", "meta-fight.exe")
    rng = random.Random(1)
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(os.cpu_count() - 1) as pool:
        files = []
        for n, (area, screens) in enumerate(rooms.used_rooms()):
            if a.areas and str(area) not in a.areas.split(","):
                continue
            for sx, sy in rng.sample(screens, min(a.per, len(screens))):
                x, y = rng.choice(rooms.standing(rooms.Area(Rom(), area), sx, sy) or [(sx * 16 + 10, sy * 16 + 10)])
                f = os.path.join(folder, "%02d-%d-%d.%d.bmp" % (n, area, sx, sy))
                cmd = [exe, "--headless", "--load", os.path.join(ROOT, "build", "play", "stage.state"), "--width", str(a.width)]
                cmd += rooms.warp(area, x, y, START + 5).split() + ["--frames", str(START + a.frames + 1), "--shot", str(START + a.frames), f] + extra
                pool.submit(subprocess.run, cmd, capture_output=True)
                files.append(f)
        pool.shutdown()
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "sheet.py"), a.out, "--cols", a.cols] + [f for f in files if os.path.exists(f)], check=True)


if __name__ == "__main__":
    main()
